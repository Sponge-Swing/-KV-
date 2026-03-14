#include "./../include/kvstore_engine.h"
#include "./../include/skiplist.h"
#include <fstream>
#include <algorithm>
#include <shared_mutex>

// SkipListEngine 实现
class SkipListEngine : public KVStoreEngine {
private:
    SkipList skip_list_;    // 跳表数据结构
    EngineConfig config_;   // 存储引擎配置
    bool in_transaction_;   // 是否在事务中
    std::vector<std::pair<std::string, std::string>> transaction_backup_; // 事务备份数据
    //mutable std::mutex mutex_;  // 互斥锁，保护跳表数据结构
    mutable std::shared_mutex rw_mutex_;

public:
    SkipListEngine(const EngineConfig& config) 
        : config_(config), in_transaction_(false) {}

    // 计算当前内存使用量
    size_t calculateMemoryUsage() const {
        size_t usage = 0;
        auto all_data = skip_list_.sl_getAll();
        for (const auto& pair : all_data) {
            usage += pair.first.size() + pair.second.size();
        }
        return usage;
    }

    // 基础CRUD操作
    OperationResult put(const std::string& key, const std::string& value) override {
        //std::lock_guard<std::mutex> lock(mutex_);
        
        // 检查键是否已存在
        std::string existing_value;
        if (skip_list_.sl_search(key, existing_value)) {
            return OperationResult::Error(EngineErrorCode::ERR_DUPLICATE_KEY, 
                                         "Key already exists: " + key);
        }

        // 检查内存限制
        if (config_.maxMemory > 0) {
            size_t currentUsage = calculateMemoryUsage();
            size_t newUsage = currentUsage + key.size() + value.size();
            if (newUsage > config_.maxMemory) {
                return OperationResult::Error(EngineErrorCode::ERR_MEMORY,
                                             "Memory limit exceeded");
            }
        }
        
        // 插入键值对（跳表的insert会覆盖已存在的键，但我们已经检查过了）
        skip_list_.sl_insert(key, value);
        
        // 验证插入成功
        if (skip_list_.sl_search(key, existing_value) && existing_value == value) {
            return OperationResult::Ok();
        }
        
        return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, 
                                     "Failed to insert key: " + key);
    }

    OperationResult get(const std::string& key, std::string& value) override {
        //std::lock_guard<std::mutex> lock(mutex_);
        
        if (skip_list_.sl_search(key, value)) {
            return OperationResult::Ok();
        }
        
        return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, 
                                     "Key not found: " + key);
    }

    OperationResult remove(const std::string& key) override {
        //std::lock_guard<std::mutex> lock(mutex_);
        
        if (skip_list_.sl_remove(key)) {
            return OperationResult::Ok();
        }
        
        return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, 
                                     "Key not found: " + key);
    }

    OperationResult update(const std::string& key, const std::string& value) override {
        //std::lock_guard<std::mutex> lock(mutex_);
        
        // 检查键是否存在
        std::string existing_value;
        if (!skip_list_.sl_search(key, existing_value)) {
            return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, 
                                         "Key not found: " + key);
        }

        // 检查内存限制
        if (config_.maxMemory > 0) {
            size_t currentUsage = calculateMemoryUsage();
            size_t newUsage = currentUsage - existing_value.size() + value.size();
            if (newUsage > config_.maxMemory) {
                return OperationResult::Error(EngineErrorCode::ERR_MEMORY,
                                             "Memory limit exceeded");
            }
        }
        
        // 更新值（跳表的insert会覆盖已存在的键）
        skip_list_.sl_insert(key, value);
        
        // 验证更新成功
        if (skip_list_.sl_search(key, existing_value) && existing_value == value) {
            return OperationResult::Ok();
        }
        
        return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, 
                                     "Failed to update key: " + key);
    }

    OperationResult upsert(const std::string& key, const std::string& value) override {
        //std::lock_guard<std::mutex> lock(mutex_);

        // 检查内存限制
        if (config_.maxMemory > 0) {
            size_t currentUsage = calculateMemoryUsage();
            std::string existing_value;
            size_t existingSize = 0;
            if (skip_list_.sl_search(key, existing_value)) {
                existingSize = existing_value.size();
            }
            size_t newUsage = currentUsage - existingSize + key.size() + value.size();
            if (newUsage > config_.maxMemory) {
                return OperationResult::Error(EngineErrorCode::ERR_MEMORY,
                                             "Memory limit exceeded");
            }
        }
        
        // 跳表的insert会自动处理已存在的键
        skip_list_.sl_insert(key, value);
        
        // 验证操作成功
        std::string existing_value;
        if (skip_list_.sl_search(key, existing_value) && existing_value == value) {
            return OperationResult::Ok();
        }
        
        return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, 
                                     "Failed to upsert key: " + key);
    }

    bool exists(const std::string& key) override {
        //std::lock_guard<std::mutex> lock(mutex_);
        std::string value;
        return skip_list_.sl_search(key, value);
    }

    // 批量操作
    OperationResult batchPut(const std::vector<std::pair<std::string, std::string>>& keyValuePairs) override {
        //std::lock_guard<std::mutex> lock(mutex_);
        
        // 全部失败或者全部成功
        for (const auto& pair : keyValuePairs) {
            std::string existing_value;
            if (skip_list_.sl_search(pair.first, existing_value)) {
                return OperationResult::Error(EngineErrorCode::ERR_DUPLICATE_KEY, 
                                             "Key already exists: " + pair.first);
            }
        }
        
        for (const auto& pair : keyValuePairs) {
            skip_list_.sl_insert(pair.first, pair.second);
        }
        
        return OperationResult::Ok();
    }

    OperationResult batchGet(const std::vector<std::string>& keys,
                             std::vector<std::pair<std::string, std::string>>& results) override {
        //std::lock_guard<std::mutex> lock(mutex_);
        
        results.clear();
        for (const auto& key : keys) {
            std::string value;
            if (skip_list_.sl_search(key, value)) {
                results.emplace_back(key, value);
            }
        }
        
        return OperationResult::Ok();
    }

    OperationResult batchRemove(const std::vector<std::string>& keys) override {
        //std::lock_guard<std::mutex> lock(mutex_);
        
        for (const auto& key : keys) {
            skip_list_.sl_remove(key);
        }
        
        return OperationResult::Ok();
    }

    // 范围查询
    OperationResult rangeGet(const std::string& startKey, const std::string& endKey,
                             std::vector<std::pair<std::string, std::string>>& results) override {
        //std::lock_guard<std::mutex> lock(mutex_);
        
        results.clear();
        auto all_data = skip_list_.sl_getAll();
        
        for (const auto& pair : all_data) {
            if (pair.first >= startKey && pair.first < endKey) {
                results.push_back(pair);
            }
        }
        
        return OperationResult::Ok();
    }

    OperationResult topN(size_t n, std::vector<std::pair<std::string, std::string>>& results) override {
        //std::lock_guard<std::mutex> lock(mutex_);
        
        results.clear();
        auto all_data = skip_list_.sl_getAll();
        
        size_t count = std::min(n, all_data.size());
        for (size_t i = 0; i < count; i++) {
            results.push_back(all_data[i]);
        }
        
        return OperationResult::Ok();
    }

    // 事务管理
    OperationResult beginTransaction() override {
        //std::lock_guard<std::mutex> lock(mutex_);
        
        if (in_transaction_) {
            return OperationResult::Error(EngineErrorCode::ERR_TRANSACTION, 
                                         "Already in transaction");
        }
        
        in_transaction_ = true;
        // 将所有数据备份到事务备份数据中
        transaction_backup_ = skip_list_.sl_getAll();
        
        return OperationResult::Ok();
    }
    // 提交事务
    OperationResult commitTransaction() override {
        //std::lock_guard<std::mutex> lock(mutex_);
        
        if (!in_transaction_) {
            return OperationResult::Error(EngineErrorCode::ERR_TRANSACTION, 
                                         "Not in transaction");
        }
        
        in_transaction_ = false;
        transaction_backup_.clear();
        
        return OperationResult::Ok();
    }

    OperationResult rollbackTransaction() override {
        //std::lock_guard<std::mutex> lock(mutex_);
        
        if (!in_transaction_) {
            return OperationResult::Error(EngineErrorCode::ERR_TRANSACTION, 
                                         "Not in transaction");
        }
        
        // 恢复备份数据
        // 清空当前数据 - 通过删除所有键来实现
        auto all_data = skip_list_.sl_getAll();
        for (const auto& pair : all_data) {
            skip_list_.sl_remove(pair.first);
        }
        // 恢复备份数据
        for (const auto& pair : transaction_backup_) {
            skip_list_.sl_insert(pair.first, pair.second);
        }
        
        in_transaction_ = false;
        transaction_backup_.clear();
        
        return OperationResult::Ok();
    }

    bool isInTransaction() override {
        //std::lock_guard<std::mutex> lock(mutex_);
        return in_transaction_;
    }

    // 统计与监控
    EngineStats getStats() override {
        //std::lock_guard<std::mutex> lock(mutex_);
        
        EngineStats stats;
        stats.totalKeys = skip_list_.sl_size();
        // 跳表的内存计算较为复杂，这里简化为每个键值对大约100字节
        // TODO:细化内存计算逻辑
        stats.totalMemory = stats.totalKeys * 100;
        
        return stats;
    }

    size_t size() override {
        //std::lock_guard<std::mutex> lock(mutex_);
        return skip_list_.sl_size();
    }

    bool isEmpty() override {
        //std::lock_guard<std::mutex> lock(mutex_);
        return skip_list_.sl_size() == 0;
    }

    OperationResult clear() override {
        //std::lock_guard<std::mutex> lock(mutex_);
        
        // 清空所有数据
        skip_list_.sl_clear();
        
        return OperationResult::Ok();
    }

    // 持久化
    OperationResult save(const std::string& path) override {
        //std::lock_guard<std::mutex> lock(mutex_);
        //std::unique_lock<std::shared_mutex> lock(rw_mutex_);
        
        std::ofstream file(path);
        if (!file.is_open()) {
            return OperationResult::Error(EngineErrorCode::ERR_IO, 
                                         "Failed to open file: " + path);
        }
        
        // 直接遍历跳表，避免调用需要锁的方法
        auto node = skip_list_.head_->forward[0];
        while (node != nullptr) {
            file << node->key << "\t" << node->value << "\n";
            node = node->forward[0];
        }
        
        file.close();
        return OperationResult::Ok();
    }

    OperationResult load(const std::string& path) override {
        //std::shared_lock<std::shared_mutex> lock(rw_mutex_);
        
        std::ifstream file(path);
        if (!file.is_open()) {
            return OperationResult::Error(EngineErrorCode::ERR_IO, 
                                         "Failed to open file: " + path);
        }
        
        // 清空当前数据
        skip_list_.sl_clear();
        
        std::string line;
        // TODO: 尝试批量写入，对比逐个写入效率
        while (std::getline(file, line)) {
            size_t tab_pos = line.find('\t');
            if (tab_pos != std::string::npos) {
                std::string key = line.substr(0, tab_pos);
                std::string value = line.substr(tab_pos + 1);
                skip_list_.sl_insert(key, value);
            }
        }
        
        file.close();
        return OperationResult::Ok();
    }

    OperationResult backup(const std::string& backup_path) override {
        // 备份与保存相同
        return save(backup_path);
    }

    OperationResult restore(const std::string& backup_path) override {
        // 恢复与加载相同
        return load(backup_path);
    }

    // 引擎信息
    EngineType getType() override {
        return EngineType::SKIPLIST;
    }

    std::string getName() override {
        return "SkipListEngine";
    }

    std::string getVersion() override {
        return "1.0.0";
    }

    bool isOrdered() override {
        return true;
    }

    bool supportsTransaction() override {
        return true;
    }

    // 索引管理（跳表本身是有序结构，不需要额外索引）
    OperationResult createIndex(const std::string& indexName, const std::string& keyPattern) override {
        // 跳表本身是有序结构，不需要额外索引
        return OperationResult::Ok();
    }

    OperationResult dropIndex(const std::string& indexName) override {
        // 跳表本身是有序结构，不需要额外索引
        return OperationResult::Ok();
    }

    // 元数据处理
    // TODO: 可以扩展元数据来存储引擎的运行状态
    std::map<std::string, std::string> getMetadata() override {
        //std::shared_lock<std::shared_mutex> lock(rw_mutex_);
        return config_.persistencePath.empty() ? 
               std::map<std::string, std::string>() : 
               std::map<std::string, std::string>{{"persistencePath", config_.persistencePath}};
    }

    OperationResult setMetadata(const std::string& key, const std::string& value) override {
        //std::unique_lock<std::shared_mutex> lock(rw_mutex_);
        if (key == "persistencePath") {
            config_.persistencePath = value;
        }
        return OperationResult::Ok();
    }
    
    OperationResult expire(const std::string& key, int seconds) override {
        // 检查键是否存在
        std::string value;
        if (!skip_list_.sl_search(key, value)) {
            return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, "Key not found: " + key);
        }
        // 这里需要集成 ExpirationManager
        return OperationResult::Ok();
    }
    
    OperationResult pexpire(const std::string& key, int milliseconds) override {
        // 检查键是否存在
        std::string value;
        if (!skip_list_.sl_search(key, value)) {
            return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, "Key not found: " + key);
        }
        // 这里需要集成 ExpirationManager
        return OperationResult::Ok();
    }
    
    int ttl(const std::string& key) override {
        // 检查键是否存在
        std::string value;
        if (!skip_list_.sl_search(key, value)) {
            return -2; // 键不存在
        }
        // 这里需要集成 ExpirationManager
        return -1; // 键存在但没有过期时间
    }
    
    int pttl(const std::string& key) override {
        // 检查键是否存在
        std::string value;
        if (!skip_list_.sl_search(key, value)) {
            return -2; // 键不存在
        }
        // 这里需要集成 ExpirationManager
        return -1; // 键存在但没有过期时间
    }
};

// SkipListEngine 工厂，普通工厂，被注册到单例的EngineManager中
// 工厂模式 ： SkipListEngineFactory 负责创建 SkipListEngine 实例
class SkipListEngineFactory : public EngineFactory {
public:
    std::unique_ptr<KVStoreEngine> createEngine(const EngineConfig& config) override {
        return std::unique_ptr<KVStoreEngine>(new SkipListEngine(config));
    }
};

// 静态注册
class SkipListEngineRegistrar {
public:
    SkipListEngineRegistrar() {
        EngineManager::getInstance().registerFactory(
            EngineType::SKIPLIST,
            std::unique_ptr<EngineFactory>(new SkipListEngineFactory())
        );
    }
};

static SkipListEngineRegistrar skipListEngineRegistrar;

// EngineManager 实现
void EngineManager::registerFactory(EngineType type, std::unique_ptr<EngineFactory> factory) {
    //std::lock_guard<std::mutex> lock(mutex_);
    //std::unique_lock<std::shared_mutex> lock(rw_mutex_);
    factories_[type] = std::move(factory);
}

std::unique_ptr<KVStoreEngine> EngineManager::createEngine(EngineType type, const EngineConfig& config) {
    //std::lock_guard<std::mutex> lock(mutex_);
    //std::unique_lock<std::shared_mutex> lock(rw_mutex_);
    auto it = factories_.find(type);
    if (it == factories_.end()) {
        throw EngineException(EngineErrorCode::ERR_UNKNOWN, "Engine type not supported");
    }
    return it->second->createEngine(config);
}

std::vector<EngineType> EngineManager::getSupportedEngines() {
    //std::lock_guard<std::mutex> lock(mutex_);
    //std::shared_lock<std::shared_mutex> lock(rw_mutex_);
    std::vector<EngineType> engines;
    for (const auto& pair : factories_) {
        engines.push_back(pair.first);
    }
    return engines;
}

bool EngineManager::isEngineSupported(EngineType type) {
    //std::lock_guard<std::mutex> lock(mutex_);
    //std::shared_lock<std::shared_mutex> lock(rw_mutex_);
    return factories_.find(type) != factories_.end();
}
