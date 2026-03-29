#pragma once
#ifndef AOF_REWRITER_H
#define AOF_REWRITER_H

#include <string>
#include <memory>
#include <unordered_map>
#include <mutex>
#include <atomic>
#include <thread>
#include <condition_variable>
#include <functional>
#include <chrono>

namespace kvstore {

struct AOFConfig {
    size_t minSizeForRewrite = 1024 * 1024;
    double rewriteGrowthFactor = 1.5;
    size_t rewriteBufferSize = 32 * 1024;
    int rewriteCheckInterval = 30;
    
    static AOFConfig Default() {
        return AOFConfig{};
    }
};

class AOFRewriter {
public:
    using DataSnapshotCallback = std::function<std::unordered_map<std::string, std::string>()>;
    
    AOFRewriter(const std::string& filename, const AOFConfig& config = AOFConfig::Default());
    ~AOFRewriter();
    
    void setDataSnapshotCallback(DataSnapshotCallback callback);
    
    bool startRewrite();
    bool isRewriting() const;
    
    void appendToRewriteBuffer(const std::string& cmd);
    
    size_t getCurrentFileSize() const;
    size_t getRewriteCount() const;
    
    void setMinSizeForRewrite(size_t size);
    void setRewriteGrowthFactor(double factor);
    
    bool shouldRewrite() const;
    
    void startBackgroundRewriteCheck();
    void stopBackgroundRewriteCheck();
    
private:
    std::string filename_;
    AOFConfig config_;
    
    DataSnapshotCallback dataSnapshotCallback_;
    
    std::atomic<bool> rewriting_;
    std::atomic<bool> running_;
    std::thread rewriteThread_;
    std::thread checkThread_;
    
    std::mutex bufferMutex_;
    std::vector<std::string> rewriteBuffer_;
    
    std::atomic<size_t> rewriteCount_{0};
    std::atomic<size_t> lastRewriteSize_{0};
    
    std::condition_variable cv_;
    
    bool performRewrite();
    std::string generateSetCommand(const std::string& key, const std::string& value);
    bool writeDataSnapshot(const std::string& tempFile);
    bool applyRewriteBuffer(FILE* file);
    bool atomicSwapFiles(const std::string& tempFile);
    
    void backgroundRewriteCheck();
    
    std::string generateTempFilename() const;
};

class AOFStats {
public:
    std::atomic<size_t> totalWrites{0};
    std::atomic<size_t> totalRewrites{0};
    std::atomic<size_t> bytesWritten{0};
    std::atomic<size_t> bytesSaved{0};
    std::chrono::steady_clock::time_point lastRewriteTime;
    
    void recordWrite(size_t bytes);
    void recordRewrite(size_t originalSize, size_t newSize);
    
    double getRewriteSavingsRatio() const;
    std::string getStatsString() const;
};

}
#endif
