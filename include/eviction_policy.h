#pragma once
#ifndef EVICTION_POLICY_H
#define EVICTION_POLICY_H

#include <string>
#include <list>
#include <unordered_map>
#include <mutex>
#include <functional>

namespace kvstore {

enum class EvictionPolicy {
    LRU,    // 最近最少使用
    LFU     // 最不经常使用
};

// 内存淘汰策略接口
class IEvictionPolicy {
public:
    virtual ~IEvictionPolicy() = default;
    // 访问键时调用（更新访问信息）
    virtual void access(const std::string& key) = 0;
    // 添加键
    virtual void add(const std::string& key) = 0;
    // 移除键
    virtual void remove(const std::string& key) = 0;
    // 获取要淘汰的键
    virtual std::string getEvictionKey() = 0;
    // 获取策略类型
    virtual EvictionPolicy getPolicy() const = 0;
    // 设置淘汰回调函数
    virtual void setEvictionCallback(std::function<void(const std::string&)> callback) = 0;
};

// LRU 策略实现（双向链表 + 哈希表）
class LRUEvictionPolicy : public IEvictionPolicy {
private:
    struct Node {
        std::string key;
        std::list<std::string>::iterator it;
    };
    
    std::list<std::string> lruList_;
    std::unordered_map<std::string, Node> keyMap_;
    //mutable std::mutex mutex_;
    std::function<void(const std::string&)> evictionCallback_;
    
public:
    LRUEvictionPolicy() = default;
    ~LRUEvictionPolicy() override = default;
    
    void access(const std::string& key) override;
    void add(const std::string& key) override;
    void remove(const std::string& key) override;
    std::string getEvictionKey() override;
    EvictionPolicy getPolicy() const override {
        return EvictionPolicy::LRU;
    }
    void setEvictionCallback(std::function<void(const std::string&)> callback) override {
        evictionCallback_ = callback;
    }
};

// LFU 策略实现（计数器 + 哈希表）
class LFUEvictionPolicy : public IEvictionPolicy {
private:
    struct LFUNode {
        std::string key;
        size_t frequency;
        std::chrono::steady_clock::time_point lastAccessTime;
    };
    
    std::unordered_map<std::string, LFUNode> keyMap_;
    //mutable std::mutex mutex_;
    std::function<void(const std::string&)> evictionCallback_;
    
public:
    LFUEvictionPolicy() = default;
    ~LFUEvictionPolicy() override = default;
    
    void access(const std::string& key) override;
    void add(const std::string& key) override;
    void remove(const std::string& key) override;
    std::string getEvictionKey() override;
    EvictionPolicy getPolicy() const override {
        return EvictionPolicy::LFU;
    }
    void setEvictionCallback(std::function<void(const std::string&)> callback) override {
        evictionCallback_ = callback;
    }
};

// 内存淘汰策略管理器
class EvictionManager {
private:
    IEvictionPolicy* policy_;
    
public:
    explicit EvictionManager(IEvictionPolicy* policy) : policy_(policy) {}
    ~EvictionManager() = default;
    
    void access(const std::string& key) {
        policy_->access(key);
    }
    
    void add(const std::string& key) {
        policy_->add(key);
    }
    
    void remove(const std::string& key) {
        policy_->remove(key);
    }
    
    std::string getEvictionKey() {
        return policy_->getEvictionKey();
    }
    
    void setEvictionCallback(std::function<void(const std::string&)> callback) {
        policy_->setEvictionCallback(callback);
    }
};

} // namespace kvstore

#endif // EVICTION_POLICY_H
