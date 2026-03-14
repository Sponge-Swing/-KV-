#pragma once
#ifndef EXPIRATION_H
#define EXPIRATION_H

#include <string>
#include <chrono>
#include <mutex>
#include <unordered_map>
#include <thread>
#include <atomic>
#include <functional>

namespace kvstore {

enum class ExpirationPolicy {
    LAZY,       // 惰性删除
    PERIODIC,   // 定期删除
    HYBRID      // 混合策略
};

// 过期条目信息
struct ExpirationEntry {
    std::string key;
    std::chrono::steady_clock::time_point expireTime;
    bool isExpired() const {
        return std::chrono::steady_clock::now() >= expireTime;
    }
};

// 过期策略接口
class IExpirationStrategy {
public:
    virtual ~IExpirationStrategy() = default;
    // 设置键的过期时间
    virtual void setExpiration(const std::string& key, std::chrono::milliseconds ttl) = 0;
    // 检查键是否过期
    virtual bool isExpired(const std::string& key) = 0;
    // 删除过期键
    virtual size_t deleteExpiredKeys() = 0;
    // 移除键的过期设置
    virtual void removeExpiration(const std::string& key) = 0;
    // 获取过期策略类型
    virtual ExpirationPolicy getPolicy() const = 0;
};

class LazyExpirationStrategy : public IExpirationStrategy {
public:
    LazyExpirationStrategy() = default;
    ~LazyExpirationStrategy() override = default;
    void setExpiration(const std::string& key,
                       std::chrono::milliseconds ttl) override;
    bool isExpired(const std::string& key) override;
    size_t deleteExpiredKeys() override;
    void removeExpiration(const std::string& key) override;
    ExpirationPolicy getPolicy() const override {
        return ExpirationPolicy::LAZY;
    }
private:
    std::unordered_map<std::string, ExpirationEntry> expirationMap_;
    //mutable std::mutex mutex_;
};

// 定期删除策略
class PeriodicExpirationStrategy : public IExpirationStrategy {
public:
    explicit PeriodicExpirationStrategy(
        std::chrono::milliseconds interval = std::chrono::milliseconds(100)
    );
    ~PeriodicExpirationStrategy() override;
    void setExpiration(const std::string& key,
                       std::chrono::milliseconds ttl) override;
    bool isExpired(const std::string& key) override;
    size_t deleteExpiredKeys() override;
    void removeExpiration(const std::string& key) override;
    ExpirationPolicy getPolicy() const override {
        return ExpirationPolicy::PERIODIC;
    }
    // 启动/停止定期删除线程
    void start();
    void stop();
private:
    std::unordered_map<std::string, ExpirationEntry> expirationMap_;
    //mutable std::mutex mutex_;
    std::chrono::milliseconds checkInterval_;
    std::thread cleanupThread_;
    std::atomic<bool> running_{false};

    void cleanupLoop();
};

// 过期策略管理器
class ExpirationManager {
public:
    explicit ExpirationManager(IExpirationStrategy* strategy);
    ~ExpirationManager();
    void setExpiration(const std::string& key,
                       std::chrono::milliseconds ttl);
    bool checkAndDeleteExpired(const std::string& key);
    size_t deleteExpiredKeys();
    void removeExpiration(const std::string& key);
    // 设置删除回调函数
    void setDeleteCallback(std::function<void(const std::string&)> callback);
    // 获取策略指针（用于启动/停止线程）
    IExpirationStrategy* getStrategy() const {
        return strategy_;
    }

private:
    IExpirationStrategy* strategy_;
    std::function<void(const std::string&)> deleteCallback_;
};

class HybridExpirationStrategy : public IExpirationStrategy {
private:
    LazyExpirationStrategy lazy_;
    PeriodicExpirationStrategy periodic_;
public:
    explicit HybridExpirationStrategy(
        std::chrono::milliseconds interval = std::chrono::milliseconds(100)
    ) : periodic_(interval) {}
    ~HybridExpirationStrategy() override = default;
    void setExpiration(const std::string& key, 
                       std::chrono::milliseconds ttl) override;
    bool isExpired(const std::string& key) override;
    size_t deleteExpiredKeys() override;
    void removeExpiration(const std::string& key) override;
    ExpirationPolicy getPolicy() const override {
        return ExpirationPolicy::HYBRID;
    }
    // 启动/停止定期删除线程
    void start();
    void stop();
};

} // namespace kvstore

#endif // EXPIRATION_H
