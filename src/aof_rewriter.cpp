#include "../include/aof_rewriter.h"
#include <fstream>
#include <sstream>
#include <iostream>
#include <cstdio>
#include <sys/stat.h>

namespace kvstore {

AOFRewriter::AOFRewriter(const std::string& filename, const AOFConfig& config)
    : filename_(filename), config_(config), rewriting_(false), running_(false) {
}

AOFRewriter::~AOFRewriter() {
    stopBackgroundRewriteCheck();
    if (rewriteThread_.joinable()) {
        rewriteThread_.join();
    }
}

void AOFRewriter::setDataSnapshotCallback(DataSnapshotCallback callback) {
    dataSnapshotCallback_ = callback;
}

bool AOFRewriter::startRewrite() {
    if (rewriting_.exchange(true)) {
        return false;
    }
    
    if (rewriteThread_.joinable()) {
        rewriteThread_.join();
    }
    
    rewriteThread_ = std::thread([this]() {
        bool success = performRewrite();
        rewriting_ = false;
        if (success) {
            rewriteCount_++;
        }
    });
    
    return true;
}

bool AOFRewriter::isRewriting() const {
    return rewriting_;
}

void AOFRewriter::appendToRewriteBuffer(const std::string& cmd) {
    std::lock_guard<std::mutex> lock(bufferMutex_);
    rewriteBuffer_.push_back(cmd);
}

size_t AOFRewriter::getCurrentFileSize() const {
    struct stat st;
    if (stat(filename_.c_str(), &st) == 0) {
        return st.st_size;
    }
    return 0;
}

size_t AOFRewriter::getRewriteCount() const {
    return rewriteCount_;
}

void AOFRewriter::setMinSizeForRewrite(size_t size) {
    config_.minSizeForRewrite = size;
}

void AOFRewriter::setRewriteGrowthFactor(double factor) {
    config_.rewriteGrowthFactor = factor;
}

bool AOFRewriter::shouldRewrite() const {
    size_t currentSize = getCurrentFileSize();
    if (currentSize < config_.minSizeForRewrite) {
        return false;
    }
    
    if (lastRewriteSize_ == 0) {
        return true;
    }
    
    double growth = static_cast<double>(currentSize) / lastRewriteSize_;
    return growth >= config_.rewriteGrowthFactor;
}

void AOFRewriter::startBackgroundRewriteCheck() {
    if (running_.exchange(true)) {
        return;
    }
    
    checkThread_ = std::thread(&AOFRewriter::backgroundRewriteCheck, this);
}

void AOFRewriter::stopBackgroundRewriteCheck() {
    running_ = false;
    cv_.notify_all();
    if (checkThread_.joinable()) {
        checkThread_.join();
    }
}

bool AOFRewriter::performRewrite() {
    std::string tempFile = generateTempFilename();
    
    if (!writeDataSnapshot(tempFile)) {
        remove(tempFile.c_str());
        return false;
    }
    
    FILE* file = fopen(tempFile.c_str(), "a");
    if (!file) {
        return false;
    }
    
    if (!applyRewriteBuffer(file)) {
        fclose(file);
        remove(tempFile.c_str());
        return false;
    }
    
    fclose(file);
    
    if (!atomicSwapFiles(tempFile)) {
        remove(tempFile.c_str());
        return false;
    }
    
    lastRewriteSize_ = getCurrentFileSize();
    
    {
        std::lock_guard<std::mutex> lock(bufferMutex_);
        rewriteBuffer_.clear();
    }
    
    return true;
}

std::string AOFRewriter::generateSetCommand(const std::string& key, const std::string& value) {
    std::ostringstream oss;
    oss << "*3\r\n$3\r\nSET\r\n$" << key.size() << "\r\n" << key << "\r\n$" 
        << value.size() << "\r\n" << value << "\r\n";
    return oss.str();
}

bool AOFRewriter::writeDataSnapshot(const std::string& tempFile) {
    if (!dataSnapshotCallback_) {
        return false;
    }
    
    std::ofstream out(tempFile, std::ios::binary);
    if (!out.is_open()) {
        return false;
    }
    
    auto data = dataSnapshotCallback_();
    for (const auto& [key, value] : data) {
        std::string cmd = generateSetCommand(key, value);
        out.write(cmd.c_str(), cmd.size());
    }
    
    out.close();
    return true;
}

bool AOFRewriter::applyRewriteBuffer(FILE* file) {
    std::lock_guard<std::mutex> lock(bufferMutex_);
    
    for (const auto& cmd : rewriteBuffer_) {
        if (fprintf(file, "%s\n", cmd.c_str()) < 0) {
            return false;
        }
    }
    
    fflush(file);
    return true;
}

bool AOFRewriter::atomicSwapFiles(const std::string& tempFile) {
    std::string backupFile = filename_ + ".bak";
    
    remove(backupFile.c_str());
    
    if (rename(filename_.c_str(), backupFile.c_str()) != 0) {
        return false;
    }
    
    if (rename(tempFile.c_str(), filename_.c_str()) != 0) {
        rename(backupFile.c_str(), filename_.c_str());
        return false;
    }
    
    remove(backupFile.c_str());
    return true;
}

void AOFRewriter::backgroundRewriteCheck() {
    while (running_) {
        std::unique_lock<std::mutex> lock(bufferMutex_);
        cv_.wait_for(lock, std::chrono::seconds(config_.rewriteCheckInterval), [this] {
            return !running_;
        });
        
        if (!running_) break;
        
        if (shouldRewrite() && !rewriting_) {
            startRewrite();
        }
    }
}

std::string AOFRewriter::generateTempFilename() const {
    return filename_ + ".rewrite." + std::to_string(std::time(nullptr));
}

void AOFStats::recordWrite(size_t bytes) {
    totalWrites++;
    bytesWritten += bytes;
}

void AOFStats::recordRewrite(size_t originalSize, size_t newSize) {
    totalRewrites++;
    bytesSaved += (originalSize > newSize) ? (originalSize - newSize) : 0;
    lastRewriteTime = std::chrono::steady_clock::now();
}

double AOFStats::getRewriteSavingsRatio() const {
    if (bytesWritten == 0) return 0.0;
    return static_cast<double>(bytesSaved) / bytesWritten;
}

std::string AOFStats::getStatsString() const {
    std::ostringstream oss;
    oss << "total_writes:" << totalWrites 
        << " total_rewrites:" << totalRewrites
        << " bytes_written:" << bytesWritten
        << " bytes_saved:" << bytesSaved
        << " savings_ratio:" << getRewriteSavingsRatio();
    return oss.str();
}

}
