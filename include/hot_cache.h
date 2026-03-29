#pragma once
#ifndef HOT_CACHE_H
#define HOT_CACHE_H

#include <string>
#include <unordered_map>
#include <list>
#include <mutex>
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <thread>
#include <condition_variable>

namespace kvstore {

struct CacheEntry {
    std::string value;
    std::chrono::steady_clock::time_point lastAccess;
    std::chrono::steady_clock::time_point createdAt;
    uint64_t accessCount;
    uint32_t ttlSeconds;
};

struct CacheStats {
    uint64_t hits;
    uint64_t misses;
    uint64_t evictions;
    uint64_t updates;
    size_t currentSize;
    size_t maxSize;
    
    double hitRate() const {
        uint64_t total = hits + misses;
        return total > 0 ? static_cast<double>(hits) / total : 0.0;
    }
};

enum class CachePolicy {
    LRU,
    LFU,
    TTL
};

class HotCache {
public:
    HotCache(size_t maxSize = 10000, CachePolicy policy = CachePolicy::LRU);
    ~HotCache() = default;
    
    bool get(const std::string& key, std::string& value);
    void put(const std::string& key, const std::string& value, uint32_t ttlSeconds = 0);
    bool remove(const std::string& key);
    bool contains(const std::string& key);
    void clear();
    
    void setMaxSize(size_t maxSize);
    size_t getMaxSize() const;
    size_t size() const;
    bool empty() const;
    
    void setPolicy(CachePolicy policy);
    CachePolicy getPolicy() const;
    
    CacheStats getStats() const;
    void resetStats();
    
    void setTTL(uint32_t defaultTTLSeconds);
    uint32_t getDefaultTTL() const;
    
    void cleanup();
    
    void setOnEvictCallback(std::function<void(const std::string&, const std::string&)> callback);
    
    friend class CacheManager;

private:
    size_t maxSize_;
    CachePolicy policy_;
    uint32_t defaultTTL_;
    
    std::unordered_map<std::string, CacheEntry> cache_;
    mutable std::mutex mutex_;
    
    std::list<std::string> lruList_;
    std::unordered_map<std::string, std::list<std::string>::iterator> lruMap_;
    
    std::atomic<uint64_t> hits_{0};
    std::atomic<uint64_t> misses_{0};
    std::atomic<uint64_t> evictions_{0};
    std::atomic<uint64_t> updates_{0};
    
    std::function<void(const std::string&, const std::string&)> onEvictCallback_;
    
    void evict();
    void updateAccess(const std::string& key);
    bool isExpired(const CacheEntry& entry) const;
};

class CacheManager {
public:
    CacheManager(size_t maxSize = 10000, CachePolicy policy = CachePolicy::LRU);
    ~CacheManager() = default;
    
    std::string get(const std::string& key);
    void put(const std::string& key, const std::string& value, uint32_t ttl = 0);
    void invalidate(const std::string& key);
    void invalidatePattern(const std::string& pattern);
    void clear();
    
    void warmup(const std::vector<std::pair<std::string, std::string>>& data);
    
    CacheStats getStats() const;
    void resetStats();
    
    void setMaxSize(size_t maxSize);
    size_t getMaxSize() const;
    
    void enable();
    void disable();
    bool isEnabled() const;
    
    void startBackgroundCleanup(uint32_t intervalSeconds);
    void stopBackgroundCleanup();

private:
    HotCache cache_;
    std::atomic<bool> enabled_;
    std::atomic<bool> cleanupRunning_;
    std::thread cleanupThread_;
    std::mutex cleanupMutex_;
    std::condition_variable cleanupCv_;
};

class ReadThroughCache {
public:
    ReadThroughCache(std::shared_ptr<HotCache> cache,
                    std::function<std::string(const std::string&)> readFunc);
    ~ReadThroughCache() = default;
    
    std::string get(const std::string& key);
    void put(const std::string& key, const std::string& value);
    void invalidate(const std::string& key);
    
    CacheStats getStats() const;

private:
    std::shared_ptr<HotCache> cache_;
    std::function<std::string(const std::string&)> readFunc_;
};

class WriteBehindCache {
public:
    WriteBehindCache(std::shared_ptr<HotCache> cache,
                    std::function<void(const std::string&, const std::string&)> writeFunc,
                    std::chrono::milliseconds flushInterval = std::chrono::milliseconds(100));
    ~WriteBehindCache();
    
    void put(const std::string& key, const std::string& value);
    void flush();
    void flushAll();
    
    size_t getPendingCount() const;
    CacheStats getStats() const;

private:
    std::shared_ptr<HotCache> cache_;
    std::function<void(const std::string&, const std::string&)> writeFunc_;
    std::chrono::milliseconds flushInterval_;
    
    std::unordered_map<std::string, std::string> pendingWrites_;
    mutable std::mutex pendingMutex_;
    
    std::atomic<bool> running_;
    std::thread flushThread_;
    std::condition_variable flushCv_;
    
    void flushLoop();
};

}

#endif
