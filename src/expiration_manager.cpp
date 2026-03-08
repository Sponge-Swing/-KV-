#include "./../include/expiration.h"
#include <chrono>

namespace kvstore {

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
