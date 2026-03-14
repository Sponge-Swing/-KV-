#ifndef MULTI_ENGINE_ROUTER_H
#define MULTI_ENGINE_ROUTER_H

#include "kvstore_engine.h"
#include <memory>
#include <string>
#include <map>
#include <mutex>
#include <atomic>

namespace kvstore {

struct RouterConfig {
    size_t smallDataThreshold = 256;    // 小数据阈值
    size_t mediumDataThreshold = 4096;  // 中数据阈值
    size_t hashMaxEntries = 512;        // 哈希表最大条目数
    size_t skiplistMaxEntries = 128;    // 跳表最大条目数
    bool enableAutoSwitch = true;       // 是否启用自动切换
};

struct RouterStats {
    std::atomic<size_t> totalOperations{0}; // 总操作数
    std::atomic<size_t> hashOperations{0};  // 哈希表操作数
    std::atomic<size_t> skiplistOperations{0}; // 跳表操作数
    std::atomic<size_t> rbtreeOperations{0}; // 红黑树操作数
    std::atomic<size_t> autoSwitches{0}; // 自动切换次数    
};

class MultiEngineRouter : public KVStoreEngine {
public:
    MultiEngineRouter(const RouterConfig& config = RouterConfig());
    ~MultiEngineRouter() override = default;

    OperationResult put(const std::string& key, const std::string& value) override;
    OperationResult get(const std::string& key, std::string& value) override;
    OperationResult remove(const std::string& key) override;
    OperationResult update(const std::string& key, const std::string& value) override;
    OperationResult upsert(const std::string& key, const std::string& value) override;
    bool exists(const std::string& key) override;

    OperationResult batchPut(const std::vector<std::pair<std::string, std::string>>& keyValuePairs) override;
    OperationResult batchGet(const std::vector<std::string>& keys,
                             std::vector<std::pair<std::string, std::string>>& results) override;
    OperationResult batchRemove(const std::vector<std::string>& keys) override;
    OperationResult rangeGet(const std::string& startKey, const std::string& endKey,
                             std::vector<std::pair<std::string, std::string>>& results) override;
    OperationResult topN(size_t n, std::vector<std::pair<std::string, std::string>>& results) override;
    OperationResult createIndex(const std::string& indexName, const std::string& keyPattern) override;
    OperationResult dropIndex(const std::string& indexName) override;
    std::map<std::string, std::string> getMetadata() override;
    OperationResult setMetadata(const std::string& key, const std::string& value) override;
    OperationResult beginTransaction() override;
    OperationResult commitTransaction() override;
    OperationResult rollbackTransaction() override;
    bool isInTransaction() override;

    EngineStats getStats() override;
    size_t size() override;
    bool isEmpty() override;
    OperationResult clear() override;
    OperationResult save(const std::string& path) override;
    OperationResult load(const std::string& path) override;
    OperationResult backup(const std::string& backup_path) override;
    OperationResult restore(const std::string& backup_path) override;
    EngineType getType() override;
    std::string getName() override;
    std::string getVersion() override;
    bool isOrdered() override;
    bool supportsTransaction() override;
    OperationResult expire(const std::string& key, int seconds) override;
    OperationResult pexpire(const std::string& key, int milliseconds) override;
    int ttl(const std::string& key) override;
    int pttl(const std::string& key) override;

    EngineType selectEngine(const std::string& key, const std::string& value);
    EngineType getEngineForKey(const std::string& key);
    void updateKeyEngine(const std::string& key, EngineType type);
    void removeKeyMapping(const std::string& key);

    std::map<std::string, std::string> getRouterStats();
    void setConfig(const RouterConfig& config);
    RouterConfig getConfig() const;

private:
    RouterConfig config_;
    std::map<EngineType, std::shared_ptr<KVStoreEngine>> engines_;
    std::map<std::string, EngineType> keyToEngine_;
    RouterStats routerStats_;
    std::mutex mutex_;
    std::mutex statsMutex_;
};

} // namespace kvstore

#endif // MULTI_ENGINE_ROUTER_H
