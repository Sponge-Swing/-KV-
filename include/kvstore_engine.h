#pragma once
#ifndef KVSTORE_ENGINE_H
#define KVSTORE_ENGINE_H

#include <string>
#include <vector>
#include <map>
#include <stdexcept>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <atomic>
// TODO: 尝试使用模板来完成各个引擎

// kvstore_engine.h - 完整的接口定义
// 错误码、异常类、操作结果、引擎类型、配置、统计信息
// 完整的 CRUD、批量操作、范围查询、事务管理、持久化等接口
// kvstore_engine_skiplist.cpp - 跳表引擎
// kvstore_engine_hash.cpp - 哈希表引擎
// kvstore_engine_rbtree.cpp - 红黑树引擎

// 存储引擎错误码
enum class EngineErrorCode {
    SUCCESS = 0,
    ERR_NOT_FOUND = 1,         // 键不存在
    ERR_DUPLICATE_KEY = 2,     // 键已存在
    ERR_INVALID_KEY = 3,       // 无效键
    ERR_INVALID_VALUE = 4,     // 无效值
    ERR_TRANSACTION = 5,       // 事务错误
    ERR_MEMORY = 6,            // 内存错误
    ERR_IO = 7,                // I/O错误
    ERR_UNKNOWN = 8            // 未知错误
};

// 存储引擎异常类
class EngineException : public std::runtime_error {
public:
    EngineException(EngineErrorCode code, const std::string& message)
        : std::runtime_error(message), code_(code) {}

    EngineErrorCode getCode() const { return code_; }
    const char* what() const noexcept override {
        return std::runtime_error::what();
    }

private:
    EngineErrorCode code_;
};

// 操作结果结构
struct OperationResult {
    bool success;
    EngineErrorCode errorCode;
    std::string message;

    OperationResult(bool s = true, EngineErrorCode e = EngineErrorCode::SUCCESS, const std::string& m = "")
        : success(s), errorCode(e), message(m) {}

    static OperationResult Ok() {
        return OperationResult(true, EngineErrorCode::SUCCESS, "Success");
    }

    static OperationResult Error(EngineErrorCode code, const std::string& msg) {
        return OperationResult(false, code, msg);
    }
};

// 存储引擎类型枚举
enum class EngineType {
    SKIPLIST,     // 跳表引擎
    RBTREE,       // 红黑树引擎
    HASHTABLE,    // 哈希表引擎
    UNKNOWN
};

// 存储引擎配置
struct EngineConfig {
    EngineType type = EngineType::UNKNOWN;
    size_t initialCapacity = 1024;      // 初始容量
    size_t maxMemory = 0;               // 最大内存限制（0表示无限制）
    bool enablePersistence = false;     // 是否启用持久化
    std::string persistencePath;        // 持久化路径
    bool enableTransaction = false;     // 是否启用事务
};

// 存储引擎统计信息
struct EngineStats {
    size_t totalKeys = 0;               // 总键数
    size_t totalMemory = 0;             // 总内存使用
    size_t totalOperations = 0;         // 总操作数
    size_t hitCount = 0;                // 命中次数
    size_t missCount = 0;               // 未命中次数
    double hitRate = 0.0;               // 命中率
};

// 存储引擎接口基类
class KVStoreEngine {
private:
    mutable std::shared_mutex rw_mutex_;
public:
    virtual ~KVStoreEngine() = default;

    // ==================== 基础CRUD操作 ====================
    // 插入键值对
    // 如果键已存在，返回错误
    virtual OperationResult put(const std::string& key, const std::string& value) = 0;

    // 获取键对应的值
    // 如果键不存在，返回错误
    virtual OperationResult get(const std::string& key, std::string& value) = 0;

    // 删除键值对
    // 如果键不存在，返回错误
    virtual OperationResult remove(const std::string& key) = 0;

    // 更新键值对
    // 如果键不存在，返回错误
    virtual OperationResult update(const std::string& key, const std::string& value) = 0;

    // 插入或更新键值对
    // 如果键存在则更新，不存在则插入
    virtual OperationResult upsert(const std::string& key, const std::string& value) = 0;

    // 检查键是否存在
    virtual bool exists(const std::string& key) = 0;

    // ==================== 过期时间操作 ====================
    // 设置键的过期时间（秒）
    virtual OperationResult expire(const std::string& key, int seconds) = 0;
    
    // 设置键的过期时间（毫秒）
    virtual OperationResult pexpire(const std::string& key, int milliseconds) = 0;
    
    // 获取键的剩余生存时间（秒）
    virtual int ttl(const std::string& key) = 0;
    
    // 获取键的剩余生存时间（毫秒）
    virtual int pttl(const std::string& key) = 0;

    // ==================== 批量操作 ====================

    // 批量插入
    virtual OperationResult batchPut(const std::vector<std::pair<std::string, std::string>>& keyValuePairs) = 0;

    // 批量获取
    virtual OperationResult batchGet(const std::vector<std::string>& keys,
                                     std::vector<std::pair<std::string, std::string>>& results) = 0;

    // 批量删除
    virtual OperationResult batchRemove(const std::vector<std::string>& keys) = 0;

    // ==================== 范围查询（仅有序引擎支持） ====================

    // 获取范围内的键值对
    // startKey: 起始键（包含）
    // endKey: 结束键（不包含）
    virtual OperationResult rangeGet(const std::string& startKey, const std::string& endKey,
                                     std::vector<std::pair<std::string, std::string>>& results) = 0;

    // 获取前N个键值对
    virtual OperationResult topN(size_t n, std::vector<std::pair<std::string, std::string>>& results) = 0;

    // ==================== 索引管理 ====================

    // 创建索引
    virtual OperationResult createIndex(const std::string& indexName, const std::string& keyPattern) = 0;

    // 删除索引
    virtual OperationResult dropIndex(const std::string& indexName) = 0;

    // ==================== 元数据处理 ====================

    // 获取元数据
    virtual std::map<std::string, std::string> getMetadata() = 0;

    // 设置元数据
    virtual OperationResult setMetadata(const std::string& key, const std::string& value) = 0;

    // ==================== 事务管理 ====================

    // 开始事务
    virtual OperationResult beginTransaction() = 0;

    // 提交事务
    virtual OperationResult commitTransaction() = 0;

    // 回滚事务
    virtual OperationResult rollbackTransaction() = 0;

    // 检查是否在事务中
    virtual bool isInTransaction() = 0;

    // ==================== 统计与监控 ====================

    // 获取引擎统计信息
    virtual EngineStats getStats() = 0;

    // 获取键值对数量
    virtual size_t size() = 0;

    // 检查是否为空
    virtual bool isEmpty() = 0;

    // 清空所有数据
    virtual OperationResult clear() = 0;

    // ==================== 持久化 ====================

    // 保存数据到持久化存储
    virtual OperationResult save(const std::string& path) = 0;

    // 从持久化存储加载数据
    virtual OperationResult load(const std::string& path) = 0;

    // 备份数据
    virtual OperationResult backup(const std::string& backup_path) = 0;

    // 恢复数据
    virtual OperationResult restore(const std::string& backup_path) = 0;

    // ==================== 引擎信息 ====================

    // 获取引擎类型
    virtual EngineType getType() = 0;

    // 获取引擎名称
    virtual std::string getName() = 0;

    // 获取引擎版本
    virtual std::string getVersion() = 0;

    // 检查引擎是否支持有序性
    virtual bool isOrdered() = 0;

    // 检查引擎是否支持事务
    virtual bool supportsTransaction() = 0;
};

// 存储引擎工厂接口
class EngineFactory {
public:
    virtual ~EngineFactory() = default;
    virtual std::unique_ptr<KVStoreEngine> createEngine(const EngineConfig& config) = 0;
};

// 存储引擎管理器
// 单例模式 ： EngineManager 作为全局唯一的引擎管理器
class EngineManager {
public:
    static EngineManager& getInstance() {
        static EngineManager instance;
        return instance;
    }

    // 注册引擎工厂
    void registerFactory(EngineType type, std::unique_ptr<EngineFactory> factory);

    // 创建引擎
    std::unique_ptr<KVStoreEngine> createEngine(EngineType type, const EngineConfig& config);

    // 获取支持的引擎类型列表
    std::vector<EngineType> getSupportedEngines();

    // 检查引擎类型是否支持
    bool isEngineSupported(EngineType type);

private:
    EngineManager() = default;
    EngineManager(const EngineManager&) = delete;
    EngineManager& operator=(const EngineManager&) = delete;

    std::map<EngineType, std::unique_ptr<EngineFactory>> factories_;
    std::mutex mutex_;
    std::shared_mutex rw_mutex_;
};

// 引擎类型转换工具
class EngineTypeUtils {
public:
    static std::string toString(EngineType type) {
        switch (type) {
            case EngineType::SKIPLIST: return "SkipList";
            case EngineType::RBTREE: return "RBTree";
            case EngineType::HASHTABLE: return "HashTable";
            default: return "Unknown";
        }
    }

    static EngineType fromString(const std::string& str) {
        if (str == "SkipList" || str == "skiplist") return EngineType::SKIPLIST;
        if (str == "RBTree" || str == "rbtree") return EngineType::RBTREE;
        if (str == "HashTable" || str == "hashtable") return EngineType::HASHTABLE;
        return EngineType::UNKNOWN;
    }
};

#endif // KVSTORE_ENGINE_H
