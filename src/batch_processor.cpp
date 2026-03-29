#include "../include/batch_processor.h"
#include "../include/multi_engine_router.h"
#include <algorithm>
#include <iostream>

namespace kvstore {

BatchProcessor::BatchProcessor(std::shared_ptr<KVStoreEngine> engine,
                               std::shared_ptr<AOFManager> aofManager,
                               const BatchConfig& config)
    : engine_(engine), aofManager_(aofManager), config_(config), running_(false) {
    protocolManager_ = std::unique_ptr<ProtocolManager>(new ProtocolManager(engine_, aofManager_));
}

BatchProcessor::~BatchProcessor() {
    stop();
}

void BatchProcessor::start() {
    if (running_) return;
    running_ = true;
    workerThread_ = std::thread(&BatchProcessor::workerLoop, this);
}

void BatchProcessor::stop() {
    if (!running_) return;
    running_ = false;
    queueCv_.notify_all();
    if (workerThread_.joinable()) {
        workerThread_.join();
    }
}

void BatchProcessor::addRequest(const std::string& rawData,
                                std::shared_ptr<void> connection,
                                std::function<void(const std::string&)> callback) {
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        BatchRequest request;
        request.rawData = rawData;
        request.connection = connection;
        request.callback = callback;
        requestQueue_.push(request);
        pendingCount_++;
    }
    queueCv_.notify_one();
}

void BatchProcessor::processImmediately() {
    std::vector<BatchRequest> batch;
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        while (!requestQueue_.empty() && batch.size() < config_.maxBatchSize) {
            batch.push_back(requestQueue_.front());
            requestQueue_.pop();
            pendingCount_--;
        }
    }
    if (!batch.empty()) {
        processBatch(batch);
    }
}

size_t BatchProcessor::getPendingCount() const {
    return pendingCount_;
}

size_t BatchProcessor::getProcessedCount() const {
    return processedCount_;
}

void BatchProcessor::setConfig(const BatchConfig& config) {
    config_ = config;
}

BatchConfig BatchProcessor::getConfig() const {
    return config_;
}

void BatchProcessor::workerLoop() {
    std::vector<BatchRequest> batch;
    batch.reserve(config_.maxBatchSize);
    
    while (running_) {
        batch.clear();
        
        {
            std::unique_lock<std::mutex> lock(queueMutex_);
            queueCv_.wait_for(lock, config_.maxWaitTime, [this] {
                return !requestQueue_.empty() || !running_;
            });
            
            if (!running_ && requestQueue_.empty()) {
                break;
            }
            
            while (!requestQueue_.empty() && batch.size() < config_.maxBatchSize) {
                batch.push_back(requestQueue_.front());
                requestQueue_.pop();
                pendingCount_--;
            }
        }
        
        if (!batch.empty()) {
            processBatch(batch);
        }
    }
    
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        while (!requestQueue_.empty()) {
            batch.push_back(requestQueue_.front());
            requestQueue_.pop();
            pendingCount_--;
        }
    }
    if (!batch.empty()) {
        processBatch(batch);
    }
}

void BatchProcessor::processBatch(std::vector<BatchRequest>& batch) {
    for (auto& request : batch) {
        std::string response = processSingleRequest(request.rawData);
        if (request.callback) {
            request.callback(response);
        }
        processedCount_++;
    }
}

std::string BatchProcessor::processSingleRequest(const std::string& rawData) {
    std::string data = rawData;
    return protocolManager_->processData(data);
}

RequestAggregator::RequestAggregator(size_t maxBatchSize, std::chrono::milliseconds timeout)
    : maxBatchSize_(maxBatchSize), timeout_(timeout), lastAddTime_(std::chrono::steady_clock::now()) {}

void RequestAggregator::addData(const std::string& data) {
    buffer_ += data;
    lastAddTime_ = std::chrono::steady_clock::now();
}

bool RequestAggregator::hasCompleteBatch() const {
    if (buffer_.empty()) return false;
    
    auto now = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastAddTime_);
    
    if (elapsed >= timeout_) return true;
    
    size_t cmdCount = 0;
    size_t pos = 0;
    while (pos < buffer_.size()) {
        if (buffer_[pos] == '*') {
            size_t crlf = buffer_.find("\r\n", pos);
            if (crlf == std::string::npos) break;
            int argCount = std::stoi(buffer_.substr(pos + 1, crlf - pos - 1));
            
            bool complete = true;
            size_t cmdEnd = crlf + 2;
            for (int i = 0; i < argCount && complete; ++i) {
                if (cmdEnd >= buffer_.size() || buffer_[cmdEnd] != '$') {
                    complete = false;
                    break;
                }
                size_t lenStart = cmdEnd + 1;
                size_t lenEnd = buffer_.find("\r\n", lenStart);
                if (lenEnd == std::string::npos) {
                    complete = false;
                    break;
                }
                int len = std::stoi(buffer_.substr(lenStart, lenEnd - lenStart));
                cmdEnd = lenEnd + 2 + len + 2;
                if (cmdEnd > buffer_.size()) {
                    complete = false;
                }
            }
            
            if (complete) {
                cmdCount++;
                pos = cmdEnd;
            } else {
                break;
            }
        } else {
            break;
        }
    }
    
    return cmdCount >= maxBatchSize_;
}

std::vector<std::string> RequestAggregator::extractBatch() {
    std::vector<std::string> commands;
    parseCommands(commands);
    
    if (!commands.empty()) {
        size_t processedSize = 0;
        for (const auto& cmd : commands) {
            processedSize += cmd.size();
        }
        if (processedSize <= buffer_.size()) {
            buffer_ = buffer_.substr(processedSize);
        }
    }
    
    return commands;
}

void RequestAggregator::clear() {
    buffer_.clear();
}

size_t RequestAggregator::size() const {
    return buffer_.size();
}

bool RequestAggregator::empty() const {
    return buffer_.empty();
}

size_t RequestAggregator::parseCommands(std::vector<std::string>& commands) {
    size_t pos = 0;
    size_t count = 0;
    
    while (pos < buffer_.size()) {
        if (buffer_[pos] != '*') break;
        
        size_t crlf = buffer_.find("\r\n", pos);
        if (crlf == std::string::npos) break;
        
        int argCount = 0;
        try {
            argCount = std::stoi(buffer_.substr(pos + 1, crlf - pos - 1));
        } catch (...) {
            break;
        }
        
        if (argCount <= 0) break;
        
        size_t cmdStart = crlf + 2;
        size_t cmdEnd = cmdStart;
        bool complete = true;
        
        for (int i = 0; i < argCount && complete; ++i) {
            if (cmdEnd >= buffer_.size() || buffer_[cmdEnd] != '$') {
                complete = false;
                break;
            }
            size_t lenStart = cmdEnd + 1;
            size_t lenEnd = buffer_.find("\r\n", lenStart);
            if (lenEnd == std::string::npos) {
                complete = false;
                break;
            }
            
            int len = 0;
            try {
                len = std::stoi(buffer_.substr(lenStart, lenEnd - lenStart));
            } catch (...) {
                complete = false;
                break;
            }
            
            cmdEnd = lenEnd + 2 + len + 2;
            if (cmdEnd > buffer_.size()) {
                complete = false;
            }
        }
        
        if (complete) {
            commands.push_back(buffer_.substr(pos, cmdEnd - pos));
            pos = cmdEnd;
            count++;
        } else {
            break;
        }
    }
    
    return count;
}

ResponseBuffer::ResponseBuffer(size_t maxSize)
    : maxSize_(maxSize), responseCount_(0) {}

void ResponseBuffer::append(const std::string& response) {
    buffer_ += response;
    responseCount_++;
}

std::string ResponseBuffer::flush() {
    std::string result = std::move(buffer_);
    buffer_.clear();
    responseCount_ = 0;
    return result;
}

void ResponseBuffer::clear() {
    buffer_.clear();
    responseCount_ = 0;
}

size_t ResponseBuffer::size() const {
    return buffer_.size();
}

bool ResponseBuffer::empty() const {
    return buffer_.empty();
}

bool ResponseBuffer::shouldFlush() const {
    return buffer_.size() >= maxSize_ || responseCount_ >= 100;
}

PipelineOptimizer::PipelineOptimizer()
    : inPipeline_(false), maxPipelineDepth_(1000) {}

void PipelineOptimizer::startPipeline() {
    inPipeline_ = true;
    commands_.clear();
}

void PipelineOptimizer::endPipeline() {
    inPipeline_ = false;
}

bool PipelineOptimizer::isInPipeline() const {
    return inPipeline_;
}

void PipelineOptimizer::addCommand(const std::string& cmd) {
    if (inPipeline_ && commands_.size() < maxPipelineDepth_) {
        commands_.push_back(cmd);
    }
}

std::vector<std::string> PipelineOptimizer::getCommands() {
    return commands_;
}

void PipelineOptimizer::clearCommands() {
    commands_.clear();
}

size_t PipelineOptimizer::getPipelineDepth() const {
    return commands_.size();
}

}
