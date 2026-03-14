#include "./../include/expiration.h"
#include <chrono>
#include <mutex>
#include <thread>

namespace kvstore {

PeriodicExpirationStrategy::PeriodicExpirationStrategy(std::chrono::milliseconds interval)
    : checkInterval_(interval), running_(false) {
}

PeriodicExpirationStrategy::~PeriodicExpirationStrategy() {
    stop();
}

void PeriodicExpirationStrategy::setExpiration(const std::string& key, std::chrono::milliseconds ttl) {
    //std::lock_guard<std::mutex> lock(mutex_);
    ExpirationEntry entry;
    entry.key = key;
    entry.expireTime = std::chrono::steady_clock::now() + ttl;
    expirationMap_[key] = entry;
}

bool PeriodicExpirationStrategy::isExpired(const std::string& key) {
    //std::lock_guard<std::mutex> lock(mutex_);
    auto it = expirationMap_.find(key);
    if (it == expirationMap_.end()) {
        return false;
    }
    return it->second.isExpired();
}

size_t PeriodicExpirationStrategy::deleteExpiredKeys() {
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

void PeriodicExpirationStrategy::removeExpiration(const std::string& key) {
    //std::lock_guard<std::mutex> lock(mutex_);
    expirationMap_.erase(key);
}

void PeriodicExpirationStrategy::start() {
    if (!running_) {
        running_ = true;
        cleanupThread_ = std::thread(&PeriodicExpirationStrategy::cleanupLoop, this);
    }
}

void PeriodicExpirationStrategy::stop() {
    if (running_) {
        running_ = false;
        if (cleanupThread_.joinable()) {
            cleanupThread_.join();
        }
    }
}

void PeriodicExpirationStrategy::cleanupLoop() {
    while (running_) {
        std::this_thread::sleep_for(checkInterval_);
        deleteExpiredKeys();
    }
}

} // namespace kvstore
