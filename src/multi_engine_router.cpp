#include "../include/multi_engine_router.h"
#include "../include/protocol.h"
#include <algorithm>
#include <vector>

namespace kvstore {

MultiEngineRouter::MultiEngineRouter(const RouterConfig& config) : config_(config) {
    EngineConfig hashConfig;
    hashConfig.type = EngineType::HASHTABLE;
    hashConfig.initialCapacity = config.hashMaxEntries;
    hashConfig.maxMemory = 0;
    hashConfig.enablePersistence = false;
    engines_[EngineType::HASHTABLE] = EngineManager::getInstance().createEngine(EngineType::HASHTABLE, hashConfig);

    EngineConfig skiplistConfig;
    skiplistConfig.type = EngineType::SKIPLIST;
    skiplistConfig.initialCapacity = config.skiplistMaxEntries;
    skiplistConfig.maxMemory = 0;
    skiplistConfig.enablePersistence = false;
    engines_[EngineType::SKIPLIST] = EngineManager::getInstance().createEngine(EngineType::SKIPLIST, skiplistConfig);

    EngineConfig rbtreeConfig;
    rbtreeConfig.type = EngineType::RBTREE;
    rbtreeConfig.initialCapacity = 1024;
    rbtreeConfig.maxMemory = 0;
    rbtreeConfig.enablePersistence = false;
    engines_[EngineType::RBTREE] = EngineManager::getInstance().createEngine(EngineType::RBTREE, rbtreeConfig);
}

EngineType MultiEngineRouter::selectEngine(const std::string& key, const std::string& value) {
    auto it = keyToEngine_.find(key);
    if (it != keyToEngine_.end()) {
        return it->second;
    }

    size_t valueSize = value.size();
    bool isNumeric = !value.empty() && std::all_of(value.begin(), value.end(), ::isdigit);

    if (isNumeric && valueSize <= 21) {
        routerStats_.hashOperations++;
        return EngineType::HASHTABLE;
    }

    if (valueSize <= config_.smallDataThreshold) {
        routerStats_.hashOperations++;
        return EngineType::HASHTABLE;
    } else if (valueSize <= config_.mediumDataThreshold) {
        routerStats_.skiplistOperations++;
        return EngineType::SKIPLIST;
    } else {
        routerStats_.rbtreeOperations++;
        return EngineType::RBTREE;
    }
}

EngineType MultiEngineRouter::getEngineForKey(const std::string& key) {
    //std::lock_guard<std::mutex> lock(mutex_);
    auto it = keyToEngine_.find(key);
    if (it != keyToEngine_.end()) {
        return it->second;
    }
    return EngineType::HASHTABLE;
}

void MultiEngineRouter::updateKeyEngine(const std::string& key, EngineType type) {
    //std::lock_guard<std::mutex> lock(mutex_);
    keyToEngine_[key] = type;
}

void MultiEngineRouter::removeKeyMapping(const std::string& key) {
    //std::lock_guard<std::mutex> lock(mutex_);
    keyToEngine_.erase(key);
}

OperationResult MultiEngineRouter::put(const std::string& key, const std::string& value) {
    routerStats_.totalOperations++;
    EngineType engineType = selectEngine(key, value);
    updateKeyEngine(key, engineType);
    return engines_[engineType]->put(key, value);
}

OperationResult MultiEngineRouter::get(const std::string& key, std::string& value) {
    routerStats_.totalOperations++;
    EngineType engineType = getEngineForKey(key);
    return engines_[engineType]->get(key, value);
}

OperationResult MultiEngineRouter::remove(const std::string& key) {
    routerStats_.totalOperations++;
    EngineType engineType = getEngineForKey(key);
    removeKeyMapping(key);
    return engines_[engineType]->remove(key);
}

OperationResult MultiEngineRouter::update(const std::string& key, const std::string& value) {
    routerStats_.totalOperations++;
    EngineType currentEngine = getEngineForKey(key);
    EngineType newEngine = selectEngine(key, value);
    
    if (currentEngine != newEngine && config_.enableAutoSwitch) {
        std::string oldValue;
        engines_[currentEngine]->get(key, oldValue);
        engines_[currentEngine]->remove(key);
        updateKeyEngine(key, newEngine);
        routerStats_.autoSwitches++;
        return engines_[newEngine]->put(key, value);
    }
    
    return engines_[currentEngine]->update(key, value);
}

OperationResult MultiEngineRouter::upsert(const std::string& key, const std::string& value) {
    routerStats_.totalOperations++;
    EngineType currentEngine = getEngineForKey(key);
    EngineType newEngine = selectEngine(key, value);
    
    {
        //std::lock_guard<std::mutex> lock(mutex_);
        auto it = keyToEngine_.find(key);
        bool keyExists = (it != keyToEngine_.end());
        
        if (keyExists && currentEngine != newEngine && config_.enableAutoSwitch) {
            engines_[currentEngine]->remove(key);
            routerStats_.autoSwitches++;
        }
    }
    
    updateKeyEngine(key, newEngine);
    return engines_[newEngine]->upsert(key, value);
}

bool MultiEngineRouter::exists(const std::string& key) {
    routerStats_.totalOperations++;
    EngineType engineType = getEngineForKey(key);
    return engines_[engineType]->exists(key);
}

OperationResult MultiEngineRouter::batchPut(const std::vector<std::pair<std::string, std::string>>& keyValuePairs) {
    routerStats_.totalOperations += keyValuePairs.size();
    for (const auto& kv : keyValuePairs) {
        EngineType engineType = selectEngine(kv.first, kv.second);
        updateKeyEngine(kv.first, engineType);
        auto result = engines_[engineType]->put(kv.first, kv.second);
        if (!result.success) {
            return result;
        }
    }
    return OperationResult::Ok();
}

OperationResult MultiEngineRouter::batchGet(const std::vector<std::string>& keys,
                                             std::vector<std::pair<std::string, std::string>>& results) {
    routerStats_.totalOperations += keys.size();
    results.clear();
    for (const auto& key : keys) {
        EngineType engineType = getEngineForKey(key);
        std::string value;
        auto result = engines_[engineType]->get(key, value);
        if (result.success) {
            results.push_back({key, value});
        }
    }
    return OperationResult::Ok();
}

OperationResult MultiEngineRouter::batchRemove(const std::vector<std::string>& keys) {
    routerStats_.totalOperations += keys.size();
    for (const auto& key : keys) {
        EngineType engineType = getEngineForKey(key);
        removeKeyMapping(key);
        auto result = engines_[engineType]->remove(key);
        if (!result.success) {
            return result;
        }
    }
    return OperationResult::Ok();
}

OperationResult MultiEngineRouter::rangeGet(const std::string& startKey, const std::string& endKey,
                                             std::vector<std::pair<std::string, std::string>>& results) {
    //return engines_[EngineType::SKIPLIST]->rangeGet(startKey, endKey, results);
    std::vector<std::pair<std::string, std::string>> skiplistResults;
    std::vector<std::pair<std::string, std::string>> rbtreeResults;
    engines_[EngineType::SKIPLIST]->rangeGet(startKey, endKey, skiplistResults);
    engines_[EngineType::RBTREE]->rangeGet(startKey, endKey, rbtreeResults);
    results.insert(results.end(), skiplistResults.begin(), skiplistResults.end());
    results.insert(results.end(), rbtreeResults.begin(), rbtreeResults.end());
    std::sort(results.begin(), results.end(), [](const auto& a, const auto& b) {return a.first < b.first;});
    return OperationResult::Ok();
}

OperationResult MultiEngineRouter::topN(size_t n, std::vector<std::pair<std::string, std::string>>& results) {
    return engines_[EngineType::SKIPLIST]->topN(n, results);
}

OperationResult MultiEngineRouter::createIndex(const std::string& indexName, const std::string& keyPattern) {
    return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, "Index not supported in multi-engine router");
}

OperationResult MultiEngineRouter::dropIndex(const std::string& indexName) {
    return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, "Index not supported in multi-engine router");
}

std::map<std::string, std::string> MultiEngineRouter::getMetadata() {
    return std::map<std::string, std::string>();
}

OperationResult MultiEngineRouter::setMetadata(const std::string& key, const std::string& value) {
    return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, "Metadata not supported in multi-engine router");
}

OperationResult MultiEngineRouter::beginTransaction() {
    return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, "Transaction not supported in multi-engine router");
}

OperationResult MultiEngineRouter::commitTransaction() {
    return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, "Transaction not supported in multi-engine router");
}

OperationResult MultiEngineRouter::rollbackTransaction() {
    return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, "Transaction not supported in multi-engine router");
}

bool MultiEngineRouter::isInTransaction() {
    return false;
}

EngineStats MultiEngineRouter::getStats() {
    EngineStats stats;
    size_t totalSize = 0;
    for (auto& engine : engines_) {
        totalSize += engine.second->size();
    }
    stats.totalKeys = totalSize;
    return stats;
}

size_t MultiEngineRouter::size() {
    size_t totalSize = 0;
    for (auto& engine : engines_) {
        totalSize += engine.second->size();
    }
    return totalSize;
}

bool MultiEngineRouter::isEmpty() {
    return size() == 0;
}

OperationResult MultiEngineRouter::clear() {
    for (auto& engine : engines_) {
        auto result = engine.second->clear();
        if (!result.success) {
            return result;
        }
    }
    //std::lock_guard<std::mutex> lock(mutex_);
    keyToEngine_.clear();
    return OperationResult::Ok();
}

OperationResult MultiEngineRouter::save(const std::string& path) {
    return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, "Save not supported in multi-engine router");
}

OperationResult MultiEngineRouter::load(const std::string& path) {
    return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, "Load not supported in multi-engine router");
}

OperationResult MultiEngineRouter::backup(const std::string& backup_path) {
    return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, "Backup not supported in multi-engine router");
}

OperationResult MultiEngineRouter::restore(const std::string& backup_path) {
    return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, "Restore not supported in multi-engine router");
}

EngineType MultiEngineRouter::getType() {
    return EngineType::HASHTABLE;
}

std::string MultiEngineRouter::getName() {
    return "MultiEngineRouter";
}

std::string MultiEngineRouter::getVersion() {
    return "1.0.0";
}

bool MultiEngineRouter::isOrdered() {
    return false;
}

bool MultiEngineRouter::supportsTransaction() {
    return false;
}

OperationResult MultiEngineRouter::expire(const std::string& key, int seconds) {
    routerStats_.totalOperations++;
    EngineType engineType = getEngineForKey(key);
    return engines_[engineType]->expire(key, seconds);
}

OperationResult MultiEngineRouter::pexpire(const std::string& key, int milliseconds) {
    routerStats_.totalOperations++;
    EngineType engineType = getEngineForKey(key);
    return engines_[engineType]->pexpire(key, milliseconds);
}

int MultiEngineRouter::ttl(const std::string& key) {
    routerStats_.totalOperations++;
    EngineType engineType = getEngineForKey(key);
    return engines_[engineType]->ttl(key);
}

int MultiEngineRouter::pttl(const std::string& key) {
    routerStats_.totalOperations++;
    EngineType engineType = getEngineForKey(key);
    return engines_[engineType]->pttl(key);
}

std::map<std::string, std::string> MultiEngineRouter::getRouterStats() {
    std::map<std::string, std::string> result;
    result["total_operations"] = std::to_string(routerStats_.totalOperations.load());
    result["hash_operations"] = std::to_string(routerStats_.hashOperations.load());
    result["skiplist_operations"] = std::to_string(routerStats_.skiplistOperations.load());
    result["rbtree_operations"] = std::to_string(routerStats_.rbtreeOperations.load());
    result["auto_switches"] = std::to_string(routerStats_.autoSwitches.load());
    result["key_mappings"] = std::to_string(keyToEngine_.size());
    return result;
}

void MultiEngineRouter::setConfig(const RouterConfig& config) {
    config_ = config;
}

RouterConfig MultiEngineRouter::getConfig() const {
    return config_;
}

} // namespace kvstore
