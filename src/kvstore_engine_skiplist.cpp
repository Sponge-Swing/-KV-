#include "./../include/kvstore_engine.h"
#include "./../include/skiplist.h"
#include <fstream>
#include <algorithm>
#include <atomic>
#include <thread>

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

class SkipListEngine : public KVStoreEngine {
private:
    SkipList skip_list_;
    EngineConfig config_;
    bool in_transaction_;
    std::vector<std::pair<std::string, std::string>> transaction_backup_;
    mutable SpinLock spin_mutex_;

public:
    SkipListEngine(const EngineConfig& config) 
        : config_(config), in_transaction_(false) {}

    size_t calculateMemoryUsage() const {
        size_t usage = 0;
        auto all_data = skip_list_.sl_getAll();
        for (const auto& pair : all_data) {
            usage += pair.first.size() + pair.second.size();
        }
        return usage;
    }

    OperationResult put(const std::string& key, const std::string& value) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
        std::string existing_value;
        if (skip_list_.sl_search(key, existing_value)) {
            return OperationResult::Error(EngineErrorCode::ERR_DUPLICATE_KEY, 
                                         "Key already exists: " + key);
        }

        if (config_.maxMemory > 0) {
            size_t currentUsage = calculateMemoryUsage();
            size_t newUsage = currentUsage + key.size() + value.size();
            if (newUsage > config_.maxMemory) {
                return OperationResult::Error(EngineErrorCode::ERR_MEMORY,
                                             "Memory limit exceeded");
            }
        }
        
        skip_list_.sl_insert(key, value);
        
        if (skip_list_.sl_search(key, existing_value) && existing_value == value) {
            return OperationResult::Ok();
        }
        
        return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, 
                                     "Failed to insert key: " + key);
    }

    OperationResult get(const std::string& key, std::string& value) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
        if (skip_list_.sl_search(key, value)) {
            return OperationResult::Ok();
        }
        
        return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, 
                                     "Key not found: " + key);
    }

    OperationResult remove(const std::string& key) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
        if (skip_list_.sl_remove(key)) {
            return OperationResult::Ok();
        }
        
        return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, 
                                     "Key not found: " + key);
    }

    OperationResult update(const std::string& key, const std::string& value) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
        std::string existing_value;
        if (!skip_list_.sl_search(key, existing_value)) {
            return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, 
                                         "Key not found: " + key);
        }

        if (config_.maxMemory > 0) {
            size_t currentUsage = calculateMemoryUsage();
            size_t newUsage = currentUsage - existing_value.size() + value.size();
            if (newUsage > config_.maxMemory) {
                return OperationResult::Error(EngineErrorCode::ERR_MEMORY,
                                             "Memory limit exceeded");
            }
        }
        
        skip_list_.sl_insert(key, value);
        
        if (skip_list_.sl_search(key, existing_value) && existing_value == value) {
            return OperationResult::Ok();
        }
        
        return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, 
                                     "Failed to update key: " + key);
    }

    OperationResult upsert(const std::string& key, const std::string& value) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);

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
        
        skip_list_.sl_insert(key, value);
        
        std::string existing_value;
        if (skip_list_.sl_search(key, existing_value) && existing_value == value) {
            return OperationResult::Ok();
        }
        
        return OperationResult::Error(EngineErrorCode::ERR_UNKNOWN, 
                                     "Failed to upsert key: " + key);
    }

    bool exists(const std::string& key) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        std::string value;
        return skip_list_.sl_search(key, value);
    }

    OperationResult batchPut(const std::vector<std::pair<std::string, std::string>>& keyValuePairs) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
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
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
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
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
        for (const auto& key : keys) {
            skip_list_.sl_remove(key);
        }
        
        return OperationResult::Ok();
    }

    OperationResult rangeGet(const std::string& startKey, const std::string& endKey,
                             std::vector<std::pair<std::string, std::string>>& results) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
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
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
        results.clear();
        auto all_data = skip_list_.sl_getAll();
        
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
        transaction_backup_ = skip_list_.sl_getAll();
        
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
        
        auto all_data = skip_list_.sl_getAll();
        for (const auto& pair : all_data) {
            skip_list_.sl_remove(pair.first);
        }
        for (const auto& pair : transaction_backup_) {
            skip_list_.sl_insert(pair.first, pair.second);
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
        stats.totalKeys = skip_list_.sl_size();
        stats.totalMemory = stats.totalKeys * 100;
        
        return stats;
    }

    size_t size() override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        return skip_list_.sl_size();
    }

    bool isEmpty() override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        return skip_list_.sl_size() == 0;
    }

    OperationResult clear() override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        skip_list_.sl_clear();
        return OperationResult::Ok();
    }

    OperationResult save(const std::string& path) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        
        std::ofstream file(path);
        if (!file.is_open()) {
            return OperationResult::Error(EngineErrorCode::ERR_IO, 
                                         "Failed to open file: " + path);
        }
        
        auto node = skip_list_.head_->forward[0];
        while (node != nullptr) {
            file << node->key << "\t" << node->value << "\n";
            node = node->forward[0];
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
        
        skip_list_.sl_clear();
        
        std::string line;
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
        return save(backup_path);
    }

    OperationResult restore(const std::string& backup_path) override {
        return load(backup_path);
    }

    EngineType getType() override { return EngineType::SKIPLIST; }
    std::string getName() override { return "SkipListEngine"; }
    std::string getVersion() override { return "1.0.0"; }
    bool isOrdered() override { return true; }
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
        if (!skip_list_.sl_search(key, value)) {
            return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, "Key not found: " + key);
        }
        return OperationResult::Ok();
    }
    
    OperationResult pexpire(const std::string& key, int milliseconds) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        std::string value;
        if (!skip_list_.sl_search(key, value)) {
            return OperationResult::Error(EngineErrorCode::ERR_NOT_FOUND, "Key not found: " + key);
        }
        return OperationResult::Ok();
    }
    
    int ttl(const std::string& key) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        std::string value;
        if (!skip_list_.sl_search(key, value)) {
            return -2;
        }
        return -1;
    }
    
    int pttl(const std::string& key) override {
        std::lock_guard<SpinLock> lock(spin_mutex_);
        std::string value;
        if (!skip_list_.sl_search(key, value)) {
            return -2;
        }
        return -1;
    }
};

class SkipListEngineFactory : public EngineFactory {
public:
    std::unique_ptr<KVStoreEngine> createEngine(const EngineConfig& config) override {
        return std::unique_ptr<KVStoreEngine>(new SkipListEngine(config));
    }
};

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

void EngineManager::registerFactory(EngineType type, std::unique_ptr<EngineFactory> factory) {
    factories_[type] = std::move(factory);
}

std::unique_ptr<KVStoreEngine> EngineManager::createEngine(EngineType type, const EngineConfig& config) {
    auto it = factories_.find(type);
    if (it == factories_.end()) {
        throw EngineException(EngineErrorCode::ERR_UNKNOWN, "Engine type not supported");
    }
    return it->second->createEngine(config);
}

std::vector<EngineType> EngineManager::getSupportedEngines() {
    std::vector<EngineType> engines;
    for (const auto& pair : factories_) {
        engines.push_back(pair.first);
    }
    return engines;
}

bool EngineManager::isEngineSupported(EngineType type) {
    return factories_.find(type) != factories_.end();
}
