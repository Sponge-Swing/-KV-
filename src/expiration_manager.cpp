#include "./../include/expiration.h"
#include <chrono>

namespace kvstore {

// 混合过期策略实现
void HybridExpirationStrategy::setExpiration(const std::string& key, std::chrono::milliseconds ttl) {
    // 同时设置两种策略
    lazy_.setExpiration(key, ttl);
    periodic_.setExpiration(key, ttl);
}

bool HybridExpirationStrategy::isExpired(const std::string& key) {
    // 优先使用惰性删除
    if (lazy_.isExpired(key)) {
        // 同时从定期删除中移除
        periodic_.removeExpiration(key);
        return true;
    }
    return false;
}

size_t HybridExpirationStrategy::deleteExpiredKeys() {
    // 同时执行两种策略的删除操作
    size_t lazyDeleted = lazy_.deleteExpiredKeys();
    size_t periodicDeleted = periodic_.deleteExpiredKeys();
    return lazyDeleted + periodicDeleted;
}

void HybridExpirationStrategy::removeExpiration(const std::string& key) {
    // 同时从两种策略中移除
    lazy_.removeExpiration(key);
    periodic_.removeExpiration(key);
}

void HybridExpirationStrategy::start() {
    // 启动定期删除线程
    periodic_.start();
}

void HybridExpirationStrategy::stop() {
    // 停止定期删除线程
    periodic_.stop();
}

// 过期策略管理器实现
ExpirationManager::ExpirationManager(IExpirationStrategy* strategy)
    : strategy_(strategy) {
    // 构造函数：初始化策略指针
    // 注意：ExpirationManager 不拥有策略对象的所有权
}

ExpirationManager::~ExpirationManager() {
    // 析构函数：不需要停止线程，因为策略对象的生命周期由调用者管理
}

void ExpirationManager::setExpiration(const std::string& key, std::chrono::milliseconds ttl) {
    strategy_->setExpiration(key, ttl);
}

bool ExpirationManager::checkAndDeleteExpired(const std::string& key) {
    if (strategy_->isExpired(key)) {
        if (deleteCallback_) {
            deleteCallback_(key);
        }
        strategy_->removeExpiration(key);
        return true;
    }
    return false;
}

size_t ExpirationManager::deleteExpiredKeys() {
    return strategy_->deleteExpiredKeys();
}

void ExpirationManager::removeExpiration(const std::string& key) {
    strategy_->removeExpiration(key);
}

void ExpirationManager::setDeleteCallback(std::function<void(const std::string&)> callback) {
    deleteCallback_ = callback;
}

} // namespace kvstore
