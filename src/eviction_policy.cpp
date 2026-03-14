#include "./../include/eviction_policy.h"
#include <chrono>

namespace kvstore {

// LRU 策略实现
void LRUEvictionPolicy::access(const std::string& key) {
    //std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = keyMap_.find(key);
    if (it != keyMap_.end()) {
        // 键已存在，移动到链表头部（最近使用）
        lruList_.erase(it->second.it);
        lruList_.push_front(key);
        it->second.it = lruList_.begin();
    }
}

void LRUEvictionPolicy::add(const std::string& key) {
    //std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = keyMap_.find(key);
    if (it == keyMap_.end()) {
        // 键不存在，添加到链表头部
        lruList_.push_front(key);
        keyMap_[key] = {key, lruList_.begin()};
    } else {
        // 键已存在，移动到链表头部
        lruList_.erase(it->second.it);
        lruList_.push_front(key);
        it->second.it = lruList_.begin();
    }
}

void LRUEvictionPolicy::remove(const std::string& key) {
    //std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = keyMap_.find(key);
    if (it != keyMap_.end()) {
        lruList_.erase(it->second.it);
        keyMap_.erase(it);
    }
}

std::string LRUEvictionPolicy::getEvictionKey() {
    //std::lock_guard<std::mutex> lock(mutex_);
    
    if (lruList_.empty()) {
        return "";
    }
    
    // 返回链表尾部（最久未使用）的键
    std::string key = lruList_.back();
    
    // 如果有回调函数，调用它
    if (evictionCallback_) {
        evictionCallback_(key);
    }
    
    return key;
}

// LFU 策略实现
void LFUEvictionPolicy::access(const std::string& key) {
    //std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = keyMap_.find(key);
    if (it != keyMap_.end()) {
        // 键已存在，增加访问频率
        it->second.frequency++;
        it->second.lastAccessTime = std::chrono::steady_clock::now();
    }
}

void LFUEvictionPolicy::add(const std::string& key) {
    //std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = keyMap_.find(key);
    if (it == keyMap_.end()) {
        // 键不存在，添加新键，初始频率为1
        keyMap_[key] = {key, 1, std::chrono::steady_clock::now()};
    } else {
        // 键已存在，增加访问频率
        it->second.frequency++;
        it->second.lastAccessTime = std::chrono::steady_clock::now();
    }
}

void LFUEvictionPolicy::remove(const std::string& key) {
    //std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = keyMap_.find(key);
    if (it != keyMap_.end()) {
        keyMap_.erase(it);
    }
}

std::string LFUEvictionPolicy::getEvictionKey() {
    //std::lock_guard<std::mutex> lock(mutex_);
    
    if (keyMap_.empty()) {
        return "";
    }
    
    // 找到频率最低的键
    auto minIt = keyMap_.begin();
    for (auto it = keyMap_.begin(); it != keyMap_.end(); ++it) {
        if (it->second.frequency < minIt->second.frequency) {
            minIt = it;
        } else if (it->second.frequency == minIt->second.frequency) {
            // 如果频率相同，选择更早访问的键
            if (it->second.lastAccessTime < minIt->second.lastAccessTime) {
                minIt = it;
            }
        }
    }
    
    std::string key = minIt->first;
    
    // 如果有回调函数，调用它
    if (evictionCallback_) {
        evictionCallback_(key);
    }
    
    return key;
}

} // namespace kvstore
