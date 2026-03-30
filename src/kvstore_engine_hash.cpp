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
#include <atomic>
#include <string>
#include <utility>
#include <vector>
#include <chrono>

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

typedef MyHash HashTable;

class HashTableEngine : public KVStoreEngine {
private:
    std::atomic<size_t> current_memory_{0};
    HashTable hash_table_;
    EngineConfig config_;
    bool in_transaction_;
    std::unique_ptr<kvstore::ExpirationManager> expiration_manager_;
    
#if USE_MEMORY_POOL
    std::shared_ptr<kvstore::MemoryPoolManager> memory_pool_;
#endif
    std::vector<std::pair<std::string, std::string>> transaction_backup_;
    mutable SpinLock spin_mutex_;

public:
    HashTableEngine(const EngineConfig& config)
        : config_(config), in_transaction_(false) {
#if USE_MEMORY_POOL
        memory_pool_ = kvstore::MemoryPoolManager::getInstance();
#endif
        auto hybrid_strategy = std::make_unique<kvstore::HybridExpirationStrategy>();
        expiration_manager_ = std::make_unique<kvstore::ExpirationManager>(hybrid_strategy.release());
        expiration_manager_->setDeleteCallback([this](const std::string& key) {
            this->remove(key);
        });
        dynamic_cast<kvstore::HybridExpirationStrategy*>(expiration_manager_->getStrategy())->start();
    }

    size_t calculateMemoryUsage() const {
        return current_memory_;
    }

    OperationResult put(const std::string& key, const std::string& value) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);

        std::string existing_value;
        if (hash_table_.hs_search(key, existing_value)) {
            return OperationResult::Error(EngineErrorCode::ERR_DUPLICATE_KEY,
                                         "Key already exists: " + key);
        }
        size_t currentUsage = calculateMemoryUsage();
        size_t newUsage = currentUsage + key.size() + value.size();
        if (config_.maxMemory > 0) {
            if (newUsage > config_.maxMemory) {
                return OperationResult::Error(EngineErrorCode::ERR_MEMORY,
                                             "Memory limit exceeded");
            }
        }

        hash_table_.hs_insert(key, value);
        
        if (hash_table_.hs_search(key, existing_value) && existing_value == value) {
            current_memory_ = newUsage;
            return OperationResult::Ok();
        }

        return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, 
                                     "Failed to insert key: " + key);
    }

    OperationResult get(const std::string& key, std::string& value) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);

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
        std::lock_guard<SpinLock> lock(spin_mutex_);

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
        std::lock_guard<SpinLock> lock(spin_mutex_);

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
        if (config_.maxMemory > 0) {
            if (newUsage > config_.maxMemory) {
                return OperationResult::Error(EngineErrorCode::ERR_MEMORY,
                                             "Memory limit exceeded");
            }
        }

        hash_table_.hs_insert(key, value);
        
        if (hash_table_.hs_search(key, existing_value) && existing_value == value) {
            current_memory_ = newUsage;
            return OperationResult::Ok();
        }
        return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, 
                                     "Failed to update key: " + key);
    }

    OperationResult upsert(const std::string& key, const std::string& value) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
        if (expiration_manager_->checkAndDeleteExpired(key)) {
        }
        
        size_t newUsage = 0;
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
        
        std::string existing_value;
        if (hash_table_.hs_search(key, existing_value) && existing_value == value) {
            current_memory_ = newUsage;
            return OperationResult::Ok();
        }
        return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, 
                                     "Failed to upsert key: " + key);
    }

    bool exists(const std::string& key) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
        if (expiration_manager_->checkAndDeleteExpired(key)) {
            return false;
        }
        
        std::string value;
        return hash_table_.hs_search(key, value);
    }

    OperationResult batchPut(const std::vector<std::pair<std::string, std::string>>& keyValuePairs) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);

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
                             std::vector<std::pair<std::string, std::string>>& results) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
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
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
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
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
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
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
        results.clear();
        auto all_data = hash_table_.hs_getall();
        size_t count = std::min(n, all_data.size());
        for (size_t i = 0; i < count; i++) {
            results.push_back(all_data[i]);
        }    
        return OperationResult::Ok();
    }

    OperationResult beginTransaction() override {
        std::lock_guard<SpinLock> lock(spin_mutex_);

        if (in_transaction_) {
            return OperationResult::Error(EngineErrorCode::ERR_TRANSACTION, 
                                         "Already in transaction");
        }

        in_transaction_ = true;
        transaction_backup_ = hash_table_.hs_getall();

        return OperationResult::Ok();
    }

    OperationResult commitTransaction() override {
        std::lock_guard<SpinLock> lock(spin_mutex_);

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
        hash_table_.hs_clear();
        for (const auto& pair : transaction_backup_) {
            hash_table_.hs_insert(pair.first, pair.second);
        }
        in_transaction_ = false;
        transaction_backup_.clear();
        return OperationResult::Ok();
    }

    bool isInTransaction() override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        return in_transaction_;
    }

    EngineStats getStats() override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
        EngineStats stats;
        stats.totalKeys = hash_table_.hs_size();
        stats.totalMemory = stats.totalKeys * 57;
        return stats;
    }

    size_t size() override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        return hash_table_.hs_size();
    }

    bool isEmpty() override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        return hash_table_.hs_size() == 0;
    }

    OperationResult clear() override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
        auto all_data = hash_table_.hs_getall();
        for (const auto& pair : all_data) {
            hash_table_.hs_remove(pair.first);
        }
        return OperationResult::Ok();
    }

    OperationResult save(const std::string& path) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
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
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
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

    EngineType getType() override { return EngineType::HASHTABLE; }
    std::string getName() override { return "HashTableEngine"; }
    std::string getVersion() override { return "1.0.0"; }
    bool isOrdered() override { return false; }
    bool supportsTransaction() override { return true; }

    OperationResult createIndex(const std::string& indexName, const std::string& keyPattern) override {
        return OperationResult::Ok();
    }

    OperationResult dropIndex(const std::string& indexName) override {
        return OperationResult::Ok();
    }

    std::map<std::string, std::string> getMetadata() override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        return config_.persistencePath.empty() ? 
               std::map<std::string, std::string>() : 
               std::map<std::string, std::string>{{"persistencePath", config_.persistencePath}};
    }

    OperationResult setMetadata(const std::string& key, const std::string& value) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        if (key == "persistencePath") {
            config_.persistencePath = value;
        }
        return OperationResult::Ok();
    }
    
    OperationResult expire(const std::string& key, int seconds) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        std::string value;
        if (!hash_table_.hs_search(key, value)) {
            return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, "Key not found: " + key);
        }
        expiration_manager_->setExpiration(key, std::chrono::seconds(seconds));
        return OperationResult::Ok();
    }
    
    OperationResult pexpire(const std::string& key, int milliseconds) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        std::string value;
        if (!hash_table_.hs_search(key, value)) {
            return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, "Key not found: " + key);
        }
        expiration_manager_->setExpiration(key, std::chrono::milliseconds(milliseconds));
        return OperationResult::Ok();
    }
    
    int ttl(const std::string& key) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        if (expiration_manager_->checkAndDeleteExpired(key)) {
            return -2;
        }
        std::string value;
        if (!hash_table_.hs_search(key, value)) {
            return -2;
        }
        return -1;
    }
    
    int pttl(const std::string& key) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        if (expiration_manager_->checkAndDeleteExpired(key)) {
            return -2;
        }
        std::string value;
        if (!hash_table_.hs_search(key, value)) {
            return -2;
        }
        return -1;
    }
};

class HashTableEngineFactory : public EngineFactory {
public:
    std::unique_ptr<KVStoreEngine> createEngine(const EngineConfig& config) override {
        return std::unique_ptr<KVStoreEngine>(new HashTableEngine(config));
    }
};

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
