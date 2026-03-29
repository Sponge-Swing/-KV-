#include "../include/hot_cache.h"
#include <algorithm>
#include <regex>

namespace kvstore {

HotCache::HotCache(size_t maxSize, CachePolicy policy)
    : maxSize_(maxSize), policy_(policy), defaultTTL_(0) {}

bool HotCache::get(const std::string& key, std::string& value) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = cache_.find(key);
    if (it == cache_.end()) {
        misses_++;
        return false;
    }
    
    if (isExpired(it->second)) {
        cache_.erase(it);
        if (policy_ == CachePolicy::LRU) {
            lruMap_.erase(key);
            lruList_.remove(key);
        }
        misses_++;
        return false;
    }
    
    value = it->second.value;
    it->second.accessCount++;
    it->second.lastAccess = std::chrono::steady_clock::now();
    hits_++;
    
    updateAccess(key);
    
    return true;
}

void HotCache::put(const std::string& key, const std::string& value, uint32_t ttlSeconds) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = cache_.find(key);
    if (it != cache_.end()) {
        it->second.value = value;
        it->second.lastAccess = std::chrono::steady_clock::now();
        it->second.accessCount++;
        if (ttlSeconds > 0) {
            it->second.ttlSeconds = ttlSeconds;
        }
        updates_++;
        updateAccess(key);
        return;
    }
    
    while (cache_.size() >= maxSize_) {
        evict();
    }
    
    CacheEntry entry;
    entry.value = value;
    entry.lastAccess = std::chrono::steady_clock::now();
    entry.createdAt = std::chrono::steady_clock::now();
    entry.accessCount = 1;
    entry.ttlSeconds = ttlSeconds > 0 ? ttlSeconds : defaultTTL_;
    
    cache_[key] = entry;
    
    if (policy_ == CachePolicy::LRU) {
        lruList_.push_front(key);
        lruMap_[key] = lruList_.begin();
    }
}

bool HotCache::remove(const std::string& key) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = cache_.find(key);
    if (it == cache_.end()) {
        return false;
    }
    
    if (onEvictCallback_) {
        onEvictCallback_(key, it->second.value);
    }
    
    cache_.erase(it);
    
    if (policy_ == CachePolicy::LRU) {
        auto lruIt = lruMap_.find(key);
        if (lruIt != lruMap_.end()) {
            lruList_.erase(lruIt->second);
            lruMap_.erase(lruIt);
        }
    }
    
    return true;
}

bool HotCache::contains(const std::string& key) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = cache_.find(key);
    if (it == cache_.end()) {
        return false;
    }
    return !isExpired(it->second);
}

void HotCache::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    cache_.clear();
    lruList_.clear();
    lruMap_.clear();
}

void HotCache::setMaxSize(size_t maxSize) {
    std::lock_guard<std::mutex> lock(mutex_);
    maxSize_ = maxSize;
    while (cache_.size() > maxSize_) {
        evict();
    }
}

size_t HotCache::getMaxSize() const {
    return maxSize_;
}

size_t HotCache::size() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return cache_.size();
}

bool HotCache::empty() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return cache_.empty();
}

void HotCache::setPolicy(CachePolicy policy) {
    std::lock_guard<std::mutex> lock(mutex_);
    policy_ = policy;
    lruList_.clear();
    lruMap_.clear();
    if (policy == CachePolicy::LRU) {
        for (const auto& pair : cache_) {
            lruList_.push_front(pair.first);
            lruMap_[pair.first] = lruList_.begin();
        }
    }
}

CachePolicy HotCache::getPolicy() const {
    return policy_;
}

CacheStats HotCache::getStats() const {
    CacheStats stats;
    stats.hits = hits_;
    stats.misses = misses_;
    stats.evictions = evictions_;
    stats.updates = updates_;
    stats.currentSize = cache_.size();
    stats.maxSize = maxSize_;
    return stats;
}

void HotCache::resetStats() {
    hits_ = 0;
    misses_ = 0;
    evictions_ = 0;
    updates_ = 0;
}

void HotCache::setTTL(uint32_t defaultTTLSeconds) {
    defaultTTL_ = defaultTTLSeconds;
}

uint32_t HotCache::getDefaultTTL() const {
    return defaultTTL_;
}

void HotCache::cleanup() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::string> expiredKeys;
    
    for (const auto& pair : cache_) {
        if (isExpired(pair.second)) {
            expiredKeys.push_back(pair.first);
        }
    }
    
    for (const auto& key : expiredKeys) {
        auto it = cache_.find(key);
        if (it != cache_.end()) {
            if (onEvictCallback_) {
                onEvictCallback_(key, it->second.value);
            }
            cache_.erase(it);
            if (policy_ == CachePolicy::LRU) {
                auto lruIt = lruMap_.find(key);
                if (lruIt != lruMap_.end()) {
                    lruList_.erase(lruIt->second);
                    lruMap_.erase(lruIt);
                }
            }
            evictions_++;
        }
    }
}

void HotCache::setOnEvictCallback(std::function<void(const std::string&, const std::string&)> callback) {
    onEvictCallback_ = callback;
}

void HotCache::evict() {
    if (cache_.empty()) return;
    
    std::string keyToEvict;
    
    switch (policy_) {
        case CachePolicy::LRU:
            if (!lruList_.empty()) {
                keyToEvict = lruList_.back();
            }
            break;
            
        case CachePolicy::LFU: {
            uint64_t minAccess = UINT64_MAX;
            for (const auto& pair : cache_) {
                if (pair.second.accessCount < minAccess) {
                    minAccess = pair.second.accessCount;
                    keyToEvict = pair.first;
                }
            }
            break;
        }
            
        case CachePolicy::TTL: {
            auto oldest = std::chrono::steady_clock::time_point::max();
            for (const auto& pair : cache_) {
                if (pair.second.createdAt < oldest) {
                    oldest = pair.second.createdAt;
                    keyToEvict = pair.first;
                }
            }
            break;
        }
    }
    
    if (!keyToEvict.empty()) {
        auto it = cache_.find(keyToEvict);
        if (it != cache_.end()) {
            if (onEvictCallback_) {
                onEvictCallback_(keyToEvict, it->second.value);
            }
            cache_.erase(it);
            if (policy_ == CachePolicy::LRU) {
                auto lruIt = lruMap_.find(keyToEvict);
                if (lruIt != lruMap_.end()) {
                    lruList_.erase(lruIt->second);
                    lruMap_.erase(lruIt);
                }
            }
            evictions_++;
        }
    }
}

void HotCache::updateAccess(const std::string& key) {
    if (policy_ == CachePolicy::LRU) {
        auto it = lruMap_.find(key);
        if (it != lruMap_.end()) {
            lruList_.erase(it->second);
            lruList_.push_front(key);
            lruMap_[key] = lruList_.begin();
        }
    }
}

bool HotCache::isExpired(const CacheEntry& entry) const {
    if (entry.ttlSeconds == 0) {
        return false;
    }
    auto now = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - entry.createdAt);
    return elapsed.count() >= entry.ttlSeconds;
}

CacheManager::CacheManager(size_t maxSize, CachePolicy policy)
    : cache_(maxSize, policy), enabled_(true), cleanupRunning_(false) {}

std::string CacheManager::get(const std::string& key) {
    if (!enabled_) {
        return "";
    }
    
    std::string value;
    if (cache_.get(key, value)) {
        return value;
    }
    return "";
}

void CacheManager::put(const std::string& key, const std::string& value, uint32_t ttl) {
    if (!enabled_) {
        return;
    }
    cache_.put(key, value, ttl);
}

void CacheManager::invalidate(const std::string& key) {
    cache_.remove(key);
}

void CacheManager::invalidatePattern(const std::string& pattern) {
    std::regex re(pattern);
    std::vector<std::string> keysToRemove;
    
    {
        std::lock_guard<std::mutex> lock(cache_.mutex_);
        for (const auto& pair : cache_.cache_) {
            if (std::regex_match(pair.first, re)) {
                keysToRemove.push_back(pair.first);
            }
        }
    }
    
    for (const auto& key : keysToRemove) {
        cache_.remove(key);
    }
}

void CacheManager::clear() {
    cache_.clear();
}

void CacheManager::warmup(const std::vector<std::pair<std::string, std::string>>& data) {
    for (const auto& pair : data) {
        put(pair.first, pair.second);
    }
}

CacheStats CacheManager::getStats() const {
    return cache_.getStats();
}

void CacheManager::resetStats() {
    cache_.resetStats();
}

void CacheManager::setMaxSize(size_t maxSize) {
    cache_.setMaxSize(maxSize);
}

size_t CacheManager::getMaxSize() const {
    return cache_.getMaxSize();
}

void CacheManager::enable() {
    enabled_ = true;
}

void CacheManager::disable() {
    enabled_ = false;
}

bool CacheManager::isEnabled() const {
    return enabled_;
}

void CacheManager::startBackgroundCleanup(uint32_t intervalSeconds) {
    if (cleanupRunning_) return;
    
    cleanupRunning_ = true;
    cleanupThread_ = std::thread([this, intervalSeconds]() {
        while (cleanupRunning_) {
            std::unique_lock<std::mutex> lock(cleanupMutex_);
            if (cleanupCv_.wait_for(lock, std::chrono::seconds(intervalSeconds), 
                                   [this] { return !cleanupRunning_; })) {
                break;
            }
            cache_.cleanup();
        }
    });
}

void CacheManager::stopBackgroundCleanup() {
    cleanupRunning_ = false;
    cleanupCv_.notify_all();
    if (cleanupThread_.joinable()) {
        cleanupThread_.join();
    }
}

ReadThroughCache::ReadThroughCache(std::shared_ptr<HotCache> cache,
                                   std::function<std::string(const std::string&)> readFunc)
    : cache_(cache), readFunc_(readFunc) {}

std::string ReadThroughCache::get(const std::string& key) {
    std::string value;
    if (cache_->get(key, value)) {
        return value;
    }
    
    value = readFunc_(key);
    if (!value.empty()) {
        cache_->put(key, value);
    }
    
    return value;
}

void ReadThroughCache::put(const std::string& key, const std::string& value) {
    cache_->put(key, value);
}

void ReadThroughCache::invalidate(const std::string& key) {
    cache_->remove(key);
}

CacheStats ReadThroughCache::getStats() const {
    return cache_->getStats();
}

WriteBehindCache::WriteBehindCache(std::shared_ptr<HotCache> cache,
                                   std::function<void(const std::string&, const std::string&)> writeFunc,
                                   std::chrono::milliseconds flushInterval)
    : cache_(cache), writeFunc_(writeFunc), flushInterval_(flushInterval), running_(true) {
    flushThread_ = std::thread(&WriteBehindCache::flushLoop, this);
}

WriteBehindCache::~WriteBehindCache() {
    running_ = false;
    flushCv_.notify_all();
    if (flushThread_.joinable()) {
        flushThread_.join();
    }
    flushAll();
}

void WriteBehindCache::put(const std::string& key, const std::string& value) {
    cache_->put(key, value);
    
    {
        std::lock_guard<std::mutex> lock(pendingMutex_);
        pendingWrites_[key] = value;
    }
}

void WriteBehindCache::flush() {
    std::unordered_map<std::string, std::string> toWrite;
    
    {
        std::lock_guard<std::mutex> lock(pendingMutex_);
        toWrite = std::move(pendingWrites_);
        pendingWrites_.clear();
    }
    
    for (const auto& pair : toWrite) {
        writeFunc_(pair.first, pair.second);
    }
}

void WriteBehindCache::flushAll() {
    flush();
}

size_t WriteBehindCache::getPendingCount() const {
    std::lock_guard<std::mutex> lock(pendingMutex_);
    return pendingWrites_.size();
}

CacheStats WriteBehindCache::getStats() const {
    return cache_->getStats();
}

void WriteBehindCache::flushLoop() {
    while (running_) {
        std::unique_lock<std::mutex> lock(pendingMutex_);
        flushCv_.wait_for(lock, flushInterval_, [this] { return !running_; });
        lock.unlock();
        
        flush();
    }
}

}
