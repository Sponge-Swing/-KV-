#include "./../include/kvstore_engine.h"
#include "./../include/rbtree.h"
#include <fstream>
#include <atomic>
#include <thread>
#include <vector>

class SpinLock {
private:
    std::atomic_flag flag_ = ATOMIC_FLAG_INIT;
    
public:
    void lock() {
        while (flag_.test_and_set(std::memory_order_acquire)) {
            std::this_thread::yield();
        }
    }
    
    void unlock() {
        flag_.clear(std::memory_order_release);
    }
};

class RBTreeEngine : public KVStoreEngine {
private:
    RBTree rb_tree_;
    EngineConfig config_;
    bool in_transaction_;
    std::vector<std::pair<std::string, std::string>> transaction_backup_;
    mutable SpinLock spin_mutex_;

public:
    RBTreeEngine(const EngineConfig& config) 
        : config_(config), in_transaction_(false) {}

    OperationResult put(const std::string& key, const std::string& value) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
        std::string existing_value;
        if (rb_tree_.rb_search(key, existing_value)) {
            return OperationResult::Error(EngineErrorCode::ERR_DUPLICATE_KEY, 
                                         "Key already exists: " + key);
        }
        
        rb_tree_.rb_insert(key, value);
        
        if (rb_tree_.rb_search(key, existing_value) && existing_value == value) {
            return OperationResult::Ok();
        }
        
        return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, 
                                     "Failed to insert key: " + key);
    }

    OperationResult get(const std::string& key, std::string& value) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
        if (rb_tree_.rb_search(key, value)) {
            return OperationResult::Ok();
        }
        
        return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, 
                                     "Key not found: " + key);
    }

    OperationResult remove(const std::string& key) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
        if (rb_tree_.rb_remove(key)) {
            return OperationResult::Ok();
        }
        
        return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, 
                                     "Key not found: " + key);
    }

    OperationResult update(const std::string& key, const std::string& value) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
        std::string existing_value;
        if (!rb_tree_.rb_search(key, existing_value)) {
            return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, 
                                         "Key not found: " + key);
        }
        
        rb_tree_.rb_remove(key);
        rb_tree_.rb_insert(key, value);
        
        if (rb_tree_.rb_search(key, existing_value) && existing_value == value) {
            return OperationResult::Ok();
        }
        
        return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, 
                                     "Failed to update key: " + key);
    }

    OperationResult upsert(const std::string& key, const std::string& value) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
        std::string existing_value;
        if (rb_tree_.rb_search(key, existing_value)) {
            rb_tree_.rb_remove(key);
        }
        
        rb_tree_.rb_insert(key, value);
        
        if (rb_tree_.rb_search(key, existing_value) && existing_value == value) {
            return OperationResult::Ok();
        }
        
        return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, 
                                     "Failed to upsert key: " + key);
    }

    bool exists(const std::string& key) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        std::string value;
        return rb_tree_.rb_search(key, value);
    }

    OperationResult expire(const std::string& key, int seconds) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        std::string value;
        if (!rb_tree_.rb_search(key, value)) {
            return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, "Key not found: " + key);
        }
        return OperationResult::Ok();
    }
    
    OperationResult pexpire(const std::string& key, int milliseconds) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        std::string value;
        if (!rb_tree_.rb_search(key, value)) {
            return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, "Key not found: " + key);
        }
        return OperationResult::Ok();
    }
    
    int ttl(const std::string& key) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        std::string value;
        if (!rb_tree_.rb_search(key, value)) {
            return -2;
        }
        return -1;
    }
    
    int pttl(const std::string& key) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        std::string value;
        if (!rb_tree_.rb_search(key, value)) {
            return -2;
        }
        return -1;
    }

    OperationResult batchPut(const std::vector<std::pair<std::string, std::string>>& keyValuePairs) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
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
        std::lock_guard<SpinLock> lock(spin_mutex_);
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
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
        for (const auto& key : keys) {
            rb_tree_.rb_remove(key);
        }
        
        return OperationResult::Ok();
    }

    OperationResult rangeGet(const std::string& startKey, const std::string& endKey,
                             std::vector<std::pair<std::string, std::string>>& results) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        results.clear();
        rb_tree_.rangeGet(startKey, endKey, results);
        return OperationResult::Ok();
    }

    OperationResult topN(size_t n, std::vector<std::pair<std::string, std::string>>& results) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        results.clear();
        rb_tree_.getAll(results);
        if (results.size() > n) {
            results.resize(n);
        }
        return OperationResult::Ok();
    }

    OperationResult createIndex(const std::string& indexName, const std::string& keyPattern) override {
        return OperationResult::Ok();
    }

    OperationResult dropIndex(const std::string& indexName) override {
        return OperationResult::Ok();
    }

    OperationResult beginTransaction() override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
        if (in_transaction_) {
            return OperationResult::Error(EngineErrorCode::ERR_TRANSACTION, 
                                         "Already in transaction");
        }
        
        in_transaction_ = true;
        rb_tree_.getAll(transaction_backup_);
        
        return OperationResult::Ok();
    }

    OperationResult commitTransaction() override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
        if (!in_transaction_) {
            return OperationResult::Error(EngineErrorCode::ERR_TRANSACTION, 
                                         "Not in transaction");
        }
        
        in_transaction_ = false;
        transaction_backup_.clear();
        
        return OperationResult::Ok();
    }

    OperationResult rollbackTransaction() override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
        if (!in_transaction_) {
            return OperationResult::Error(EngineErrorCode::ERR_TRANSACTION, 
                                         "Not in transaction");
        }
        
        rb_tree_.clear();
        for (const auto& pair : transaction_backup_) {
            rb_tree_.rb_insert(pair.first, pair.second);
        }
        
        in_transaction_ = false;
        transaction_backup_.clear();
        
        return OperationResult::Ok();
    }

    bool isInTransaction() override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        return in_transaction_;
    }

    std::vector<std::string> getAllKeys() {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        std::vector<std::string> keys;
        std::vector<std::pair<std::string, std::string>> all_data;
        rb_tree_.getAll(all_data);
        for (const auto& pair : all_data) {
            keys.push_back(pair.first);
        }
        return keys;
    }

    size_t size() override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        std::vector<std::pair<std::string, std::string>> all_data;
        rb_tree_.getAll(all_data);
        return all_data.size();
    }

    bool isEmpty() override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        std::vector<std::pair<std::string, std::string>> all_data;
        rb_tree_.getAll(all_data);
        return all_data.empty();
    }

    OperationResult clear() override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        rb_tree_.clear();
        return OperationResult::Ok();
    }

    EngineStats getStats() override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        EngineStats stats;
        std::vector<std::pair<std::string, std::string>> all_data;
        rb_tree_.getAll(all_data);
        stats.totalKeys = all_data.size();
        stats.totalMemory = all_data.size() * 64;
        return stats;
    }

    OperationResult save(const std::string& path) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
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
        std::lock_guard<SpinLock> lock(spin_mutex_);
        std::ifstream file(path);
        if (!file.is_open()) {
            return OperationResult::Error(EngineErrorCode::ERR_IO, 
                                         "Failed to open file: " + path);
        }
        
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
        std::lock_guard<SpinLock> lock(spin_mutex_);
        std::ofstream file(backup_path, std::ios::binary);
        if (!file.is_open()) {
            return OperationResult::Error(EngineErrorCode::ERR_IO, 
                                         "Failed to open backup file: " + backup_path);
        }
        
        std::vector<std::pair<std::string, std::string>> all_data;
        rb_tree_.getAll(all_data);
        
        for (const auto& pair : all_data) {
            size_t key_size = pair.first.size();
            size_t value_size = pair.second.size();
            file.write(reinterpret_cast<const char*>(&key_size), sizeof(key_size));
            file.write(pair.first.c_str(), key_size);
            file.write(reinterpret_cast<const char*>(&value_size), sizeof(value_size));
            file.write(pair.second.c_str(), value_size);
        }
        
        return OperationResult::Ok();
    }

    OperationResult restore(const std::string& backup_path) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        std::ifstream file(backup_path, std::ios::binary);
        if (!file.is_open()) {
            return OperationResult::Error(EngineErrorCode::ERR_IO, 
                                         "Failed to open backup file: " + backup_path);
        }
        
        rb_tree_.clear();
        
        while (file) {
            size_t key_size, value_size;
            file.read(reinterpret_cast<char*>(&key_size), sizeof(key_size));
            if (!file) break;
            
            std::string key(key_size, '\0');
            file.read(&key[0], key_size);
            
            file.read(reinterpret_cast<char*>(&value_size), sizeof(value_size));
            if (!file) break;
            
            std::string value(value_size, '\0');
            file.read(&value[0], value_size);
            
            rb_tree_.rb_insert(key, value);
        }
        
        return OperationResult::Ok();
    }

    EngineType getType() override { return EngineType::RBTREE; }
    std::string getName() override { return "RBTreeEngine"; }
    std::string getVersion() override { return "1.0.0"; }
    bool isOrdered() override { return true; }
    bool supportsTransaction() override { return true; }

    std::map<std::string, std::string> getMetadata() override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        std::map<std::string, std::string> metadata;
        metadata["type"] = "rbtree";
        metadata["version"] = "1.0.0";
        std::vector<std::pair<std::string, std::string>> all_data;
        rb_tree_.getAll(all_data);
        metadata["size"] = std::to_string(all_data.size());
        return metadata;
    }

    OperationResult setMetadata(const std::string& key, const std::string& value) override {
        return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, 
                                     "Metadata not supported");
    }
};

std::unique_ptr<KVStoreEngine> createRBTreeEngine(const EngineConfig& config) {
    return std::make_unique<RBTreeEngine>(config);
}

class RBTreeEngineFactory : public EngineFactory {
public:
    std::unique_ptr<KVStoreEngine> createEngine(const EngineConfig& config) override {
        return std::unique_ptr<KVStoreEngine>(new RBTreeEngine(config));
    }
};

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
