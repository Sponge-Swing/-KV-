#include "./../include/kvstore_engine.h"
#include "./../include/rbtree.h"
#include <fstream>
#include <mutex>
#include <shared_mutex>
#include <vector>

// RBTreeEngine 实现
class RBTreeEngine : public KVStoreEngine {
private:
    RBTree rb_tree_;        // 红黑树数据结构
    EngineConfig config_;   // 存储引擎配置
    bool in_transaction_;   // 是否在事务中
    std::vector<std::pair<std::string, std::string>> transaction_backup_; // 事务备份数据
    mutable std::mutex mutex_;  // 互斥锁
    mutable std::shared_mutex rw_mutex_;  // 读写互斥锁

public:
    RBTreeEngine(const EngineConfig& config) 
        : config_(config), in_transaction_(false) {}

    // 基础CRUD操作
    OperationResult put(const std::string& key, const std::string& value) override {
        //std::lock_guard<std::mutex> lock(mutex_);
        //std::unique_lock<std::shared_mutex> lock(rw_mutex_);
        
        // 检查键是否已存在
        std::string existing_value;
        if (rb_tree_.rb_search(key, existing_value)) {
            return OperationResult::Error(EngineErrorCode::ERR_DUPLICATE_KEY, 
                                         "Key already exists: " + key);
        }
        
        // 插入键值对
        rb_tree_.rb_insert(key, value);
        
        // 验证插入成功
        if (rb_tree_.rb_search(key, existing_value) && existing_value == value) {
            return OperationResult::Ok();
        }
        
        return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, 
                                     "Failed to insert key: " + key);
    }

    OperationResult get(const std::string& key, std::string& value) override {
        //std::lock_guard<std::mutex> lock(mutex_);
        //std::shared_lock<std::shared_mutex> lock(rw_mutex_);
        
        if (rb_tree_.rb_search(key, value)) {
            return OperationResult::Ok();
        }
        
        return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, 
                                     "Key not found: " + key);
    }

    OperationResult remove(const std::string& key) override {
        //std::lock_guard<std::mutex> lock(mutex_);
        //std::unique_lock<std::shared_mutex> lock(rw_mutex_);
        
        if (rb_tree_.rb_remove(key)) {
            return OperationResult::Ok();
        }
        
        return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, 
                                     "Key not found: " + key);
    }

    OperationResult update(const std::string& key, const std::string& value) override {
        //std::lock_guard<std::mutex> lock(mutex_);
        //std::unique_lock<std::shared_mutex> lock(rw_mutex_);
        
        // 检查键是否存在
        std::string existing_value;
        if (!rb_tree_.rb_search(key, existing_value)) {
            return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, 
                                         "Key not found: " + key);
        }
        
        // 删除旧键值对，插入新键值对
        rb_tree_.rb_remove(key);
        rb_tree_.rb_insert(key, value);
        
        // 验证更新成功
        if (rb_tree_.rb_search(key, existing_value) && existing_value == value) {
            return OperationResult::Ok();
        }
        
        return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, 
                                     "Failed to update key: " + key);
    }

    OperationResult upsert(const std::string& key, const std::string& value) override {
        //std::lock_guard<std::mutex> lock(mutex_);
        //std::unique_lock<std::shared_mutex> lock(rw_mutex_);
        
        // 检查键是否存在
        std::string existing_value;
        if (rb_tree_.rb_search(key, existing_value)) {
            // 存在则删除旧值
            rb_tree_.rb_remove(key);
        }
        
        // 插入新值
        rb_tree_.rb_insert(key, value);
        
        // 验证操作成功
        if (rb_tree_.rb_search(key, existing_value) && existing_value == value) {
            return OperationResult::Ok();
        }
        
        return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, 
                                     "Failed to upsert key: " + key);
    }

    bool exists(const std::string& key) override {
        //std::lock_guard<std::mutex> lock(mutex_);
        //std::shared_lock<std::shared_mutex> lock(rw_mutex_);
        std::string value;
        return rb_tree_.rb_search(key, value);
    }

    // 批量操作
    OperationResult batchPut(const std::vector<std::pair<std::string, std::string>>& keyValuePairs) override {
        //std::lock_guard<std::mutex> lock(mutex_);
        //std::unique_lock<std::shared_mutex> lock(rw_mutex_);
        
        // 全部失败或者全部成功
        for (const auto& pair : keyValuePairs) {
            std::string existing_value;
            if (rb_tree_.rb_search(pair.first, existing_value)) {
                return OperationResult::Error(EngineErrorCode::ERR_DUPLICATE_KEY, 
                                             "Key already exists: " + pair.first);
            }
        }
        
        for (const auto& pair : keyValuePairs) {
            rb_tree_.rb_insert(pair.first, pair.second);
        }
        
        return OperationResult::Ok();
    }

    OperationResult batchGet(const std::vector<std::string>& keys,
                             std::vector<std::pair<std::string, std::string>>& results) override {
        //std::lock_guard<std::mutex> lock(mutex_);
        //std::shared_lock<std::shared_mutex> lock(rw_mutex_);
        results.clear();
        
        for (const auto& key : keys) {
            std::string value;
            if (rb_tree_.rb_search(key, value)) {
                results.emplace_back(key, value);
            }
        }
        
        return OperationResult::Ok();
    }

    OperationResult batchRemove(const std::vector<std::string>& keys) override {
        //std::lock_guard<std::mutex> lock(mutex_);
        //std::unique_lock<std::shared_mutex> lock(rw_mutex_);
        
        for (const auto& key : keys) {
            rb_tree_.rb_remove(key);
        }
        
        return OperationResult::Ok();
    }

    // 范围查询（红黑树是有序的，支持范围查询）
    OperationResult rangeGet(const std::string& startKey, const std::string& endKey,
                             std::vector<std::pair<std::string, std::string>>& results) override {
        //std::lock_guard<std::mutex> lock(mutex_);
        //std::shared_lock<std::shared_mutex> lock(rw_mutex_);
        results.clear();
        rb_tree_.rangeGet(startKey, endKey, results);
        return OperationResult::Ok();
    }

    OperationResult topN(size_t n, std::vector<std::pair<std::string, std::string>>& results) override {
        //std::lock_guard<std::mutex> lock(mutex_);
        //std::shared_lock<std::shared_mutex> lock(rw_mutex_);
        results.clear();
        rb_tree_.getAll(results);
        if (results.size() > n) {
            results.resize(n);
        }
        return OperationResult::Ok();
    }

    // 事务管理
    OperationResult beginTransaction() override {
        //std::lock_guard<std::mutex> lock(mutex_);
        //std::unique_lock<std::shared_mutex> lock(rw_mutex_);
        
        if (in_transaction_) {
            return OperationResult::Error(EngineErrorCode::ERR_TRANSACTION, 
                                         "Already in transaction");
        }
        
        in_transaction_ = true;
        // 备份当前数据
        rb_tree_.getAll(transaction_backup_);
        
        return OperationResult::Ok();
    }

    OperationResult commitTransaction() override {
        //std::lock_guard<std::mutex> lock(mutex_);
        //std::unique_lock<std::shared_mutex> lock(rw_mutex_);
        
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
        //std::unique_lock<std::shared_mutex> lock(rw_mutex_);
        
        if (!in_transaction_) {
            return OperationResult::Error(EngineErrorCode::ERR_TRANSACTION, 
                                         "Not in transaction");
        }
        
        // 清空当前数据
        rb_tree_.clear();
        // 恢复备份数据
        for (const auto& pair : transaction_backup_) {
            rb_tree_.rb_insert(pair.first, pair.second);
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
        //std::shared_lock<std::shared_mutex> lock(rw_mutex_);
        EngineStats stats;
        stats.totalKeys = rb_tree_.size();
        stats.totalMemory = stats.totalKeys * 57;  // 估算每个节点大小
        return stats;
    }

    size_t size() override {
        //std::lock_guard<std::mutex> lock(mutex_);
        return rb_tree_.size();
    }

    bool isEmpty() override {
        //std::lock_guard<std::mutex> lock(mutex_);
        return rb_tree_.size() == 0;
    }

    OperationResult clear() override {
        //std::lock_guard<std::mutex> lock(mutex_);
        //std::unique_lock<std::shared_mutex> lock(rw_mutex_);
        rb_tree_.clear();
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
        
        std::vector<std::pair<std::string, std::string>> all_data;
        rb_tree_.getAll(all_data);
        for (const auto& pair : all_data) {
            file << pair.first << "\t" << pair.second << "\n";
        }
        
        file.close();
        return OperationResult::Ok();
    }

    OperationResult load(const std::string& path) override {
        //std::lock_guard<std::mutex> lock(mutex_);
        //std::shared_lock<std::shared_mutex> lock(rw_mutex_);
        std::ifstream file(path);
        if (!file.is_open()) {
            return OperationResult::Error(EngineErrorCode::ERR_IO, 
                                         "Failed to open file: " + path);
        }
        
        // 清空当前数据
        rb_tree_.clear();
        
        std::string line;
        while (std::getline(file, line)) {
            size_t tab_pos = line.find('\t');
            if (tab_pos != std::string::npos) {
                std::string key = line.substr(0, tab_pos);
                std::string value = line.substr(tab_pos + 1);
                rb_tree_.rb_insert(key, value);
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

    // 引擎信息
    EngineType getType() override {
        return EngineType::RBTREE;
    }

    std::string getName() override {
        return "RBTreeEngine";
    }

    std::string getVersion() override {
        return "1.0.0";
    }

    bool isOrdered() override {
        return true;  // 红黑树是有序的
    }

    bool supportsTransaction() override {
        return true;
    }

    // 索引管理（红黑树本身是有序结构，不需要额外索引）
    OperationResult createIndex(const std::string& indexName, const std::string& keyPattern) override {
        return OperationResult::Ok();
    }

    OperationResult dropIndex(const std::string& indexName) override {
        return OperationResult::Ok();
    }

    // 元数据处理
    std::map<std::string, std::string> getMetadata() override {
        //std::lock_guard<std::mutex> lock(mutex_);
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
        if (!rb_tree_.rb_search(key, value)) {
            return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, "Key not found: " + key);
        }
        // 这里需要集成 ExpirationManager
        return OperationResult::Ok();
    }
    
    OperationResult pexpire(const std::string& key, int milliseconds) override {
        // 检查键是否存在
        std::string value;
        if (!rb_tree_.rb_search(key, value)) {
            return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, "Key not found: " + key);
        }
        // 这里需要集成 ExpirationManager
        return OperationResult::Ok();
    }
    
    int ttl(const std::string& key) override {
        // 检查键是否存在
        std::string value;
        if (!rb_tree_.rb_search(key, value)) {
            return -2; // 键不存在
        }
        // 这里需要集成 ExpirationManager
        return -1; // 键存在但没有过期时间
    }
    
    int pttl(const std::string& key) override {
        // 检查键是否存在
        std::string value;
        if (!rb_tree_.rb_search(key, value)) {
            return -2; // 键不存在
        }
        // 这里需要集成 ExpirationManager
        return -1; // 键存在但没有过期时间
    }
};

// RBTreeEngine 工厂
class RBTreeEngineFactory : public EngineFactory {
public:
    std::unique_ptr<KVStoreEngine> createEngine(const EngineConfig& config) override {
        return std::unique_ptr<KVStoreEngine>(new RBTreeEngine(config));
    }
};

// 静态注册
class RBTreeEngineRegistrar {
public:
    RBTreeEngineRegistrar() {
        EngineManager::getInstance().registerFactory(
            EngineType::RBTREE,
            std::unique_ptr<EngineFactory>(new RBTreeEngineFactory())
        );
    }
};

static RBTreeEngineRegistrar rbTreeEngineRegistrar;
