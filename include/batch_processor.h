#pragma once
#ifndef BATCH_PROCESSOR_H
#define BATCH_PROCESSOR_H

#include "kvstore_engine.h"
#include "protocol.h"
#include <string>
#include <vector>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <thread>
#include <chrono>
#include <functional>
#include <memory>

namespace kvstore {

struct BatchRequest {
    std::string rawData;
    std::shared_ptr<void> connection;
    std::function<void(const std::string&)> callback;
};

struct BatchResponse {
    std::string data;
    std::shared_ptr<void> connection;
};

struct BatchConfig {
    size_t maxBatchSize = 100;
    std::chrono::milliseconds maxWaitTime{10};
    size_t maxBufferSize = 65536;
    bool enableBatching = true;
};

class BatchProcessor {
public:
    BatchProcessor(std::shared_ptr<KVStoreEngine> engine, 
                   std::shared_ptr<AOFManager> aofManager,
                   const BatchConfig& config = BatchConfig{});
    ~BatchProcessor();
    
    void start();
    void stop();
    
    void addRequest(const std::string& rawData, 
                   std::shared_ptr<void> connection,
                   std::function<void(const std::string&)> callback);
    
    void processImmediately();
    
    size_t getPendingCount() const;
    size_t getProcessedCount() const;
    
    void setConfig(const BatchConfig& config);
    BatchConfig getConfig() const;

private:
    std::shared_ptr<KVStoreEngine> engine_;
    std::shared_ptr<AOFManager> aofManager_;
    std::unique_ptr<ProtocolManager> protocolManager_;
    
    BatchConfig config_;
    std::atomic<bool> running_;
    std::thread workerThread_;
    
    std::queue<BatchRequest> requestQueue_;
    mutable std::mutex queueMutex_;
    std::condition_variable queueCv_;
    
    std::atomic<size_t> processedCount_{0};
    std::atomic<size_t> pendingCount_{0};
    
    void workerLoop();
    void processBatch(std::vector<BatchRequest>& batch);
    std::string processSingleRequest(const std::string& rawData);
};

class RequestAggregator {
public:
    RequestAggregator(size_t maxBatchSize = 100, 
                     std::chrono::milliseconds timeout = std::chrono::milliseconds(10));
    ~RequestAggregator() = default;
    
    void addData(const std::string& data);
    bool hasCompleteBatch() const;
    std::vector<std::string> extractBatch();
    void clear();
    
    size_t size() const;
    bool empty() const;

private:
    size_t maxBatchSize_;
    std::chrono::milliseconds timeout_;
    std::string buffer_;
    std::chrono::steady_clock::time_point lastAddTime_;
    
    size_t parseCommands(std::vector<std::string>& commands);
};

class ResponseBuffer {
public:
    ResponseBuffer(size_t maxSize = 65536);
    ~ResponseBuffer() = default;
    
    void append(const std::string& response);
    std::string flush();
    void clear();
    
    size_t size() const;
    bool empty() const;
    bool shouldFlush() const;

private:
    size_t maxSize_;
    std::string buffer_;
    size_t responseCount_;
};

class PipelineOptimizer {
public:
    PipelineOptimizer();
    ~PipelineOptimizer() = default;
    
    void startPipeline();
    void endPipeline();
    bool isInPipeline() const;
    
    void addCommand(const std::string& cmd);
    std::vector<std::string> getCommands();
    void clearCommands();
    
    size_t getPipelineDepth() const;

private:
    bool inPipeline_;
    std::vector<std::string> commands_;
    size_t maxPipelineDepth_;
};

}

#endif
