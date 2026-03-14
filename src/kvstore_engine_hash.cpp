#include "./../include/kvstore_engine.h"
#include "./../include/myhash.h"
#include "./../include/expiration.h"

#define USE_MEMORY_POOL 1

#if USE_MEMORY_POOL
#include "./../include/memory_pool.h"
#endif

#include <cstddef>
#include <fstream>
#include <algorithm>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <utility>
#include <vector>
#include <chrono>

typedef MyHash HashTable;
// HashEngine 实现
class HashTableEngine : public KVStoreEngine {
private:
    std::atomic<size_t> current_memory_{0};
    HashTable hash_table_; // 哈希数据结构
    EngineConfig config_;   // 存储引擎配置
    bool in_transaction_;   // 是否在事务中
    std::unique_ptr<kvstore::ExpirationManager> expiration_manager_; // 过期时间管理器
    
#if USE_MEMORY_POOL
    std::shared_ptr<kvstore::MemoryPoolManager> memory_pool_;
#endif
    std::vector<std::pair<std::string, std::string>> transaction_backup_;   // 事务备份数据
    //mutable std::mutex mutex_;
    mutable std::shared_mutex rw_mutex_;
public:
    HashTableEngine(const EngineConfig& config)
        : config_(config), in_transaction_(false) {
#if USE_MEMORY_POOL
        memory_pool_ = kvstore::MemoryPoolManager::getInstance();
#endif
        // 初始化过期时间管理器，使用混合过期策略
        auto hybrid_strategy = std::make_unique<kvstore::HybridExpirationStrategy>();
        expiration_manager_ = std::make_unique<kvstore::ExpirationManager>(hybrid_strategy.release());
        // 设置删除回调函数
        expiration_manager_->setDeleteCallback([this](const std::string& key) {
            this->remove(key);
        });
        // 启动定期删除线程
        dynamic_cast<kvstore::HybridExpirationStrategy*>(expiration_manager_->getStrategy())->start();
    }

    // 计算当前内存使用量
    size_t calculateMemoryUsage() const {
        return current_memory_;
    }

    // 基础CRUD操作
    OperationResult put(const std::string& key, const std::string& value) override {
        ////std::lock_guard<std::mutex> lock(mutex_);

        // 检查键是否存在
        std::string existing_value;
        if (hash_table_.hs_search(key, existing_value)) {
            return OperationResult::Error(EngineErrorCode::ERR_DUPLICATE_KEY,
                                         "Key already exists: " + key);
        }
        size_t currentUsage = calculateMemoryUsage();
        size_t newUsage = currentUsage + key.size() + value.size();
        // 检查内存限制
        if (config_.maxMemory > 0) {

            if (newUsage > config_.maxMemory) {
                return OperationResult::Error(EngineErrorCode::ERR_MEMORY,
                                             "Memory limit exceeded");
            }
        }

        // 插入键值对（哈希表的insert会覆盖已存在的键，已经检查过了）
        hash_table_.hs_insert(key, value);
        
        // 验证插入成功
        if (hash_table_.hs_search(key, existing_value) && existing_value == value) {
            current_memory_ = newUsage;
            return OperationResult::Ok();
        }

        return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, 
                                     "Failed to insert key: " + key);
    }

    OperationResult get(const std::string& key, std::string& value) override {
        ////std::lock_guard<std::mutex> lock(mutex_);

        // 检查键是否已过期
        if (expiration_manager_->checkAndDeleteExpired(key)) {
            return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, 
                                         "Key not found: " + key);
        }

        if (hash_table_.hs_search(key, value)) {
            return OperationResult::Ok();
        }

        return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, 
                                     "Key not found: " + key);
    }

    OperationResult remove(const std::string& key) override {
        ////std::lock_guard<std::mutex> lock(mutex_);

        // 检查键是否已过期
        if (expiration_manager_->checkAndDeleteExpired(key)) {
            return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, 
                                         "Key not found: " + key);
        }

        if (hash_table_.hs_remove(key)) {
            std::string value;
            hash_table_.hs_search(key, value);
            current_memory_ -= (key.size() + value.size());
            expiration_manager_->removeExpiration(key);
            return OperationResult::Ok();
        }

        return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, 
                                     "Key not found: " + key);
    }

    OperationResult update(const std::string& key, const std::string& value) override {
        ////std::lock_guard<std::mutex> lock(mutex_);

        // 检查键是否已过期
        if (expiration_manager_->checkAndDeleteExpired(key)) {
            return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, 
                                         "Key not found: " + key);
        }

        std::string existing_value;
        if (!hash_table_.hs_search(key, existing_value)) {
            return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, 
                                         "Key not found: " + key);
        }

        size_t currentUsage = calculateMemoryUsage();
        size_t newUsage = currentUsage - existing_value.size() + value.size();
        // 检查内存限制
        if (config_.maxMemory > 0) {

            if (newUsage > config_.maxMemory) {
                return OperationResult::Error(EngineErrorCode::ERR_MEMORY,
                                             "Memory limit exceeded");
            }
        }

        hash_table_.hs_insert(key, value);
        
        // 验证更新成功
        if (hash_table_.hs_search(key, existing_value) && existing_value == value) {
            current_memory_ = newUsage;
            return OperationResult::Ok();
        }
        return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, 
                                     "Failed to update key: " + key);
    }

    OperationResult upsert(const std::string& key, const std::string& value) override {
        ////std::lock_guard<std::mutex> lock(mutex_);
        // 检查键是否已过期
        if (expiration_manager_->checkAndDeleteExpired(key)) {
            // 键已过期，视为不存在
        }
        
        size_t newUsage = 0;
        // 检查内存限制
        if (config_.maxMemory > 0) {
            size_t currentUsage = calculateMemoryUsage();
            std::string existing_value;
            size_t existingSize = 0;
            if (hash_table_.hs_search(key, existing_value)) {
                existingSize = existing_value.size();
            }
            newUsage = currentUsage - existingSize + key.size() + value.size();
            if (newUsage > config_.maxMemory) {
                return OperationResult::Error(EngineErrorCode::ERR_MEMORY,
                                             "Memory limit exceeded");
            }
        }

        hash_table_.hs_insert(key, value);
        
        // 验证操作成功
        std::string existing_value;
        if (hash_table_.hs_search(key, existing_value) && existing_value == value) {
            current_memory_ = newUsage;
            return OperationResult::Ok();
        }
        return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, 
                                     "Failed to upsert key: " + key);
    }

    bool exists(const std::string& key) override {
        ////std::lock_guard<std::mutex> lock(mutex_);
        // 检查键是否已过期
        if (expiration_manager_->checkAndDeleteExpired(key)) {
            return false;
        }
        
        std::string value;
        return hash_table_.hs_search(key, value);
    }

    OperationResult batchPut(const std::vector<std::pair<std::string, std::string>>& keyValuePairs) override {
        ////std::lock_guard<std::mutex> lock(mutex_);

        for (const auto& pair : keyValuePairs) {
            std::string existing_value;
            if (hash_table_.hs_search(pair.first, existing_value)) {
                return OperationResult::Error(EngineErrorCode::ERR_DUPLICATE_KEY, 
                                              "Key already exists: " + pair.first);
            }
        }
        for (const auto& pair : keyValuePairs) {
            hash_table_.hs_insert(pair.first, pair.second);
            current_memory_ += pair.first.size() + pair.second.size();
        }

        return OperationResult::Ok();
    }

    OperationResult batchGet(const std::vector<std::string>& keys,
                             std::vector<std::pair<std::string, std::string>>& results) override{
        ////std::lock_guard<std::mutex> lock(mutex_);
        results.clear();
        for (const auto& key : keys) {
            std::string value;
            if (hash_table_.hs_search(key, value)) {
                results.emplace_back(key, value);
            }
        }
        return OperationResult::Ok();
    }
    OperationResult batchRemove(const std::vector<std::string> & keys) override {
        ////std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& key : keys) {
            std::string value;
            hash_table_.hs_search(key, value);
            current_memory_ -= key.size() + value.size();
            hash_table_.hs_remove(key);
        }
        return OperationResult::Ok();
    }

    OperationResult rangeGet(const std::string& startKey, const std::string& endKey,
                             std::vector<std::pair<std::string, std::string>>& results) override {
        ////std::lock_guard<std::mutex> lock(mutex_);
        results.clear();
        auto all_data = hash_table_.hs_getall();
        for (const auto& pair : all_data) {
            if (pair.first >= startKey && pair.first < endKey) {
                results.push_back(pair);
            }
        }
        return OperationResult::Ok();
    }

    OperationResult topN(size_t n, std::vector<std::pair<std::string, std::string>>& results) override {
        ////std::lock_guard<std::mutex> lock(mutex_);
        results.clear();
        auto all_data = hash_table_.hs_getall();
        size_t count = std::min(n, all_data.size());
        for (size_t i = 0; i < count; i++) {
            results.push_back(all_data[i]);
        }    
        return OperationResult::Ok();
    }
    OperationResult beginTransaction() override {
        ////std::lock_guard<std::mutex> lock(mutex_);

        if (in_transaction_) {
            return OperationResult::Error(EngineErrorCode::ERR_TRANSACTION, 
                                         "Already in transaction");
        }

        in_transaction_ = true;
        transaction_backup_ = hash_table_.hs_getall();

        return OperationResult::Ok();
    }
    OperationResult commitTransaction() override {
        ////std::lock_guard<std::mutex> lock(mutex_);

        in_transaction_ = false;
        transaction_backup_.clear();
        
        return OperationResult::Ok();
    }
    OperationResult rollbackTransaction() override {
        ////std::lock_guard<std::mutex> lock(mutex_);
        if (!in_transaction_) {
            return OperationResult::Error(EngineErrorCode::ERR_TRANSACTION, 
                                         "Not in transaction");
        }
        // 清空当前数据
        hash_table_.hs_clear();
        // 恢复备份数据
        for (const auto& pair : transaction_backup_) {
            hash_table_.hs_insert(pair.first, pair.second);
        }
        in_transaction_ = false;
        transaction_backup_.clear();
        return OperationResult::Ok();
    }

    bool isInTransaction() override {
        //std::lock_guard<std::mutex> lock(mutex_);
        return in_transaction_;
    }
    EngineStats getStats() override {
        //std::lock_guard<std::mutex> lock(mutex_);
        EngineStats stats;
        stats.totalKeys = hash_table_.hs_size();
        stats.totalMemory = stats.totalKeys * 57;
        return stats;
    }

    size_t size() override {
        //std::lock_guard<std::mutex> lock(mutex_);
        return hash_table_.hs_size();
    }
     bool isEmpty() override {
        //std::lock_guard<std::mutex> lock(mutex_);
        return hash_table_.hs_size() == 0;
     }

     OperationResult clear() override {
        //std::lock_guard<std::mutex> lock(mutex_);
        auto all_data = hash_table_.hs_getall();
        for (const auto& pair : all_data) {
            hash_table_.hs_remove(pair.first);
        }
        return OperationResult::Ok();
     }

     OperationResult save(const std::string& path) override {
        //std::lock_guard<std::mutex> lock(mutex_);
        std::ofstream file(path);
        if (!file.is_open()) {
            return OperationResult::Error(EngineErrorCode::ERR_IO, 
                                         "Failed to open file: " + path);
        }
        auto all_data = hash_table_.hs_getall();
        for (const auto& pair : all_data) {
            file << pair.first << "\t" << pair.second << "\n";
        }
        file.close();
        return OperationResult::Ok();
     }

     OperationResult load(const std::string& path) override {
        //std::lock_guard<std::mutex> lock(mutex_);
        std::ifstream file(path);
        if (!file.is_open()) {
            return OperationResult::Error(EngineErrorCode::ERR_IO, 
                                         "Failed to open file: " + path);
        }
        auto all_data = hash_table_.hs_getall();
        for (const auto& pair : all_data) {
            hash_table_.hs_remove(pair.first);
        }
        std::string line;
        while (std::getline(file, line)) {
            size_t tab_pos = line.find('\t');
            if (tab_pos != std::string::npos) {
                std::string key = line.substr(0, tab_pos);
                std::string value = line.substr(tab_pos+1);
                hash_table_.hs_insert(key, value);
            }
        }
        file.close();
        return OperationResult::Ok();
     }

     OperationResult backup(const std::string& backup_path) override {
        return save(backup_path);
     }

     OperationResult restore(const std::string& backup_path) override {
        return load(backup_path);
     }

     EngineType getType() override {
        return EngineType::HASHTABLE;
     }

     std::string getName() override {
        return "HashTableEngine";
     }

     std::string getVersion() override {
        return "1.0.0";
     }

     bool isOrdered() override {
        return false;
     }

     bool supportsTransaction() override {
        return true;
     }
     OperationResult createIndex(const std::string& indexName, const std::string& keyPattern) override {
        // 哈希表本身不需要额外索引
        return OperationResult::Ok();
     }
     OperationResult dropIndex(const std::string& indexName) override {
        // 哈希表本身不需要额外索引
        return OperationResult::Ok();
     }
     std::map<std::string, std::string> getMetadata() override {
        //std::shared_lock<std::shared_mutex> lock(rw_mutex_);
        return config_.persistencePath.empty() ? 
               std::map<std::string, std::string>() : 
               std::map<std::string, std::string>{{"persistencePath", config_.persistencePath}};
     }
     OperationResult setMetadata(const std::string& key, const std::string& value) override {
        //std::lock_guard<std::mutex> lock(mutex_);
        //std::unique_lock<std::shared_mutex> lock(rw_mutex_);
        if (key == "persistencePath") {
            config_.persistencePath = value;
        }
        return OperationResult::Ok();
     }
     
     OperationResult expire(const std::string& key, int seconds) override {
        // 检查键是否存在
        std::string value;
        if (!hash_table_.hs_search(key, value)) {
            return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, "Key not found: " + key);
        }
        // 设置过期时间
        expiration_manager_->setExpiration(key, std::chrono::seconds(seconds));
        return OperationResult::Ok();
    }
    
    OperationResult pexpire(const std::string& key, int milliseconds) override {
        // 检查键是否存在
        std::string value;
        if (!hash_table_.hs_search(key, value)) {
            return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, "Key not found: " + key);
        }
        // 设置过期时间
        expiration_manager_->setExpiration(key, std::chrono::milliseconds(milliseconds));
        return OperationResult::Ok();
    }
    
    int ttl(const std::string& key) override {
        // 检查键是否已过期
        if (expiration_manager_->checkAndDeleteExpired(key)) {
            return -2; // 键不存在
        }
        // 检查键是否存在
        std::string value;
        if (!hash_table_.hs_search(key, value)) {
            return -2; // 键不存在
        }
        // 这里需要从 ExpirationManager 获取剩余时间
        // 暂时返回 -1 表示没有过期时间
        return -1;
    }
    
    int pttl(const std::string& key) override {
        // 检查键是否已过期
        if (expiration_manager_->checkAndDeleteExpired(key)) {
            return -2; // 键不存在
        }
        // 检查键是否存在
        std::string value;
        if (!hash_table_.hs_search(key, value)) {
            return -2; // 键不存在
        }
        // 这里需要从 ExpirationManager 获取剩余时间
        // 暂时返回 -1 表示没有过期时间
        return -1;
    }
};

// HashTableEngine 工厂
class HashTableEngineFactory : public EngineFactory {
public:
    std::unique_ptr<KVStoreEngine> createEngine(const EngineConfig& config) override {
        return std::unique_ptr<KVStoreEngine>(new HashTableEngine(config));
    }
};

// 静态注册
class HashTableEngineRegistrar {
public:
    HashTableEngineRegistrar() {
        EngineManager::getInstance().registerFactory(
            EngineType::HASHTABLE,
            std::unique_ptr<EngineFactory>(new HashTableEngineFactory())
        );
    }
};

static HashTableEngineRegistrar hashTableEngineRegistrar;