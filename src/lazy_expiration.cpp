#include "./../include/expiration.h"

namespace kvstore {
void LazyExpirationStrategy::setExpiration(const std::string& key, std::chrono::milliseconds ttl) {
    //std::lock_guard<std::mutex> lock(mutex_);
    ExpirationEntry entry;
    entry.key = key;
    entry.expireTime = std::chrono::steady_clock::now() + ttl;
    expirationMap_[key] = entry;
}

bool LazyExpirationStrategy::isExpired(const std::string& key) {
    //std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = expirationMap_.find(key);
    if (it == expirationMap_.end()) {
        return false; // 没有设置过期时间，不过期
    }
    
    if (it->second.isExpired()) {
        // 惰性删除：发现过期时立即删除
        expirationMap_.erase(it);
        return true;
    }
    
    return false;
}

void LazyExpirationStrategy::removeExpiration(const std::string& key) {
    //std::lock_guard<std::mutex> lock(mutex_);
    expirationMap_.erase(key);
}

size_t LazyExpirationStrategy::deleteExpiredKeys() {
    //std::lock_guard<std::mutex> lock(mutex_);
    size_t deleted = 0;
    
    auto it = expirationMap_.begin();
    while (it != expirationMap_.end()) {
        if (it->second.isExpired()) {
            it = expirationMap_.erase(it);
            deleted++;
        } else {
            ++it;
        }
    }
    
    return deleted;
}

}
