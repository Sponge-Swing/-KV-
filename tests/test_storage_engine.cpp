#include "./../include/kvstore_engine.h"
#include <iostream>
#include <cassert>
#include <chrono>

// 测试辅助宏
#define TEST_ASSERT(condition, message) \
    do { \
        if (!(condition)) { \
            std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << " - " << message << std::endl; \
            return false; \
        } \
    } while(0)

#define TEST_ASSERT_EQ(expected, actual, message) \
    TEST_ASSERT((expected) == (actual), message)

#define TEST_ASSERT_TRUE(condition, message) \
    TEST_ASSERT(condition, message)

#define TEST_ASSERT_FALSE(condition, message) \
    TEST_ASSERT(!(condition), message)

// 测试基础CRUD操作
bool testBasicCRUD(KVStoreEngine* engine) {
    std::cout << "Testing Basic CRUD operations..." << std::endl;
    
    // 测试put和get
    OperationResult result = engine->put("key1", "value1");
    TEST_ASSERT_TRUE(result.success, "Put key1 should succeed");
    
    std::string value;
    result = engine->get("key1", value);
    TEST_ASSERT_TRUE(result.success, "Get key1 should succeed");
    TEST_ASSERT_EQ(std::string("value1"), value, "Value should be 'value1'");
    
    // 测试重复put
    result = engine->put("key1", "value2");
    TEST_ASSERT_FALSE(result.success, "Put duplicate key should fail");
    
    // 测试update
    result = engine->update("key1", "updated_value");
    TEST_ASSERT_TRUE(result.success, "Update key1 should succeed");
    
    result = engine->get("key1", value);
    TEST_ASSERT_TRUE(result.success, "Get updated key1 should succeed");
    TEST_ASSERT_EQ(std::string("updated_value"), value, "Value should be 'updated_value'");
    
    // 测试upsert（更新已存在的key）
    result = engine->upsert("key1", "upserted_value");
    TEST_ASSERT_TRUE(result.success, "Upsert existing key should succeed");
    
    result = engine->get("key1", value);
    TEST_ASSERT_EQ(std::string("upserted_value"), value, "Value should be 'upserted_value'");
    
    // 测试upsert（插入新key）
    result = engine->upsert("key2", "value2");
    TEST_ASSERT_TRUE(result.success, "Upsert new key should succeed");
    
    // 测试exists
    TEST_ASSERT_TRUE(engine->exists("key1"), "key1 should exist");
    TEST_ASSERT_TRUE(engine->exists("key2"), "key2 should exist");
    TEST_ASSERT_FALSE(engine->exists("nonexistent"), "nonexistent should not exist");
    
    // 测试remove
    result = engine->remove("key1");
    TEST_ASSERT_TRUE(result.success, "Remove key1 should succeed");
    TEST_ASSERT_FALSE(engine->exists("key1"), "key1 should not exist after removal");
    
    result = engine->get("key1", value);
    TEST_ASSERT_FALSE(result.success, "Get removed key should fail");
    
    // 清理
    engine->clear();
    
    std::cout << "[PASS] Basic CRUD operations" << std::endl;
    return true;
}

// 测试批量操作
bool testBatchOperations(KVStoreEngine* engine) {
    std::cout << "Testing Batch operations..." << std::endl;
    
    // 准备测试数据
    std::vector<std::pair<std::string, std::string>> data = {
        {"batch1", "value1"},
        {"batch2", "value2"},
        {"batch3", "value3"}
    };
    
    // 测试batchPut
    OperationResult result = engine->batchPut(data);
    TEST_ASSERT_TRUE(result.success, "Batch put should succeed");
    
    // 验证插入的数据
    for (const auto& pair : data) {
        TEST_ASSERT_TRUE(engine->exists(pair.first), "Key should exist after batch put");
    }
    
    // 测试batchGet
    std::vector<std::string> keys = {"batch1", "batch2", "batch3"};
    std::vector<std::pair<std::string, std::string>> results;
    result = engine->batchGet(keys, results);
    TEST_ASSERT_TRUE(result.success, "Batch get should succeed");
    TEST_ASSERT_EQ(data.size(), results.size(), "Should get all keys");
    
    // 测试batchRemove
    result = engine->batchRemove(keys);
    TEST_ASSERT_TRUE(result.success, "Batch remove should succeed");
    
    for (const auto& key : keys) {
        TEST_ASSERT_FALSE(engine->exists(key), "Key should not exist after batch remove");
    }
    
    // 清理
    engine->clear();
    
    std::cout << "[PASS] Batch operations" << std::endl;
    return true;
}

// 测试事务
bool testTransactions(KVStoreEngine* engine) {
    std::cout << "Testing Transactions..." << std::endl;
    
    // 插入初始数据
    engine->put("tx_key1", "tx_value1");
    
    // 测试beginTransaction
    OperationResult result = engine->beginTransaction();
    TEST_ASSERT_TRUE(result.success, "Begin transaction should succeed");
    TEST_ASSERT_TRUE(engine->isInTransaction(), "Should be in transaction");
    
    // 在事务中插入数据
    result = engine->put("tx_key2", "tx_value2");
    TEST_ASSERT_TRUE(result.success, "Put in transaction should succeed");
    
    // 验证数据存在
    TEST_ASSERT_TRUE(engine->exists("tx_key2"), "Key should exist in transaction");
    
    // 测试rollback
    result = engine->rollbackTransaction();
    TEST_ASSERT_TRUE(result.success, "Rollback should succeed");
    TEST_ASSERT_FALSE(engine->isInTransaction(), "Should not be in transaction after rollback");
    TEST_ASSERT_FALSE(engine->exists("tx_key2"), "Key should not exist after rollback");
    
    // 重新开启事务
    result = engine->beginTransaction();
    TEST_ASSERT_TRUE(result.success, "Begin transaction should succeed");
    
    // 在事务中插入数据
    result = engine->put("tx_key3", "tx_value3");
    TEST_ASSERT_TRUE(result.success, "Put in transaction should succeed");
    
    // 测试commit
    result = engine->commitTransaction();
    TEST_ASSERT_TRUE(result.success, "Commit should succeed");
    TEST_ASSERT_FALSE(engine->isInTransaction(), "Should not be in transaction after commit");
    TEST_ASSERT_TRUE(engine->exists("tx_key3"), "Key should exist after commit");
    
    // 清理
    engine->clear();
    
    std::cout << "[PASS] Transactions" << std::endl;
    return true;
}

// 测试持久化
bool testPersistence(KVStoreEngine* engine) {
    std::cout << "Testing Persistence..." << std::endl;
    
    // 插入测试数据
    engine->put("persist_key1", "persist_value1");
    engine->put("persist_key2", "persist_value2");
    
    // 测试save
    OperationResult result = engine->save("/tmp/test_data.txt");
    TEST_ASSERT_TRUE(result.success, "Save should succeed");
    
    // 清空数据
    result = engine->clear();
    TEST_ASSERT_TRUE(result.success, "Clear should succeed");
    TEST_ASSERT_TRUE(engine->isEmpty(), "Engine should be empty after clear");
    
    // 测试load
    result = engine->load("/tmp/test_data.txt");
    TEST_ASSERT_TRUE(result.success, "Load should succeed");
    
    // 验证数据
    std::string value;
    result = engine->get("persist_key1", value);
    TEST_ASSERT_TRUE(result.success, "Get persist_key1 should succeed");
    TEST_ASSERT_EQ(std::string("persist_value1"), value, "Value should be 'persist_value1'");
    
    result = engine->get("persist_key2", value);
    TEST_ASSERT_TRUE(result.success, "Get persist_key2 should succeed");
    TEST_ASSERT_EQ(std::string("persist_value2"), value, "Value should be 'persist_value2'");
    
    // 测试backup和restore
    result = engine->backup("/tmp/test_backup.txt");
    TEST_ASSERT_TRUE(result.success, "Backup should succeed");
    
    result = engine->clear();
    TEST_ASSERT_TRUE(result.success, "Clear should succeed");
    
    result = engine->restore("/tmp/test_backup.txt");
    TEST_ASSERT_TRUE(result.success, "Restore should succeed");
    
    result = engine->get("persist_key1", value);
    TEST_ASSERT_TRUE(result.success, "Get after restore should succeed");
    
    // 清理
    engine->clear();
    
    std::cout << "[PASS] Persistence" << std::endl;
    return true;
}

// 测试统计信息
bool testStats(KVStoreEngine* engine) {
    std::cout << "Testing Stats..." << std::endl;
    
    // 初始状态
    TEST_ASSERT_TRUE(engine->isEmpty(), "Engine should be empty initially");
    TEST_ASSERT_EQ(0, engine->size(), "Size should be 0 initially");
    
    // 插入数据
    engine->put("stat_key1", "value1");
    engine->put("stat_key2", "value2");
    
    // 验证统计
    TEST_ASSERT_EQ(2, engine->size(), "Size should be 2");
    TEST_ASSERT_FALSE(engine->isEmpty(), "Engine should not be empty");
    
    EngineStats stats = engine->getStats();
    TEST_ASSERT_EQ(2, stats.totalKeys, "Total keys should be 2");
    TEST_ASSERT_TRUE(stats.totalMemory > 0, "Total memory should be > 0");
    
    // 清理
    engine->clear();
    
    std::cout << "[PASS] Stats" << std::endl;
    return true;
}

// 测试引擎信息
bool testEngineInfo(KVStoreEngine* engine) {
    std::cout << "Testing Engine Info..." << std::endl;
    
    // 验证引擎信息
    std::string name = engine->getName();
    TEST_ASSERT_FALSE(name.empty(), "Engine name should not be empty");
    
    std::string version = engine->getVersion();
    TEST_ASSERT_FALSE(version.empty(), "Engine version should not be empty");
    
    EngineType type = engine->getType();
    TEST_ASSERT_TRUE(type != EngineType::UNKNOWN, "Engine type should not be UNKNOWN");
    
    bool ordered = engine->isOrdered();
    // 不验证具体值，因为不同引擎不同
    
    bool supportsTx = engine->supportsTransaction();
    TEST_ASSERT_TRUE(supportsTx, "Engine should support transactions");
    
    std::cout << "[PASS] Engine Info" << std::endl;
    return true;
}

// 运行所有测试
bool runAllTests(KVStoreEngine* engine) {
    std::cout << "========================================" << std::endl;
    std::cout << "Running tests for: " << engine->getName() << std::endl;
    std::cout << "========================================" << std::endl;
    
    bool allPassed = true;
    
    allPassed &= testBasicCRUD(engine);
    allPassed &= testBatchOperations(engine);
    allPassed &= testTransactions(engine);
    allPassed &= testPersistence(engine);
    allPassed &= testStats(engine);
    allPassed &= testEngineInfo(engine);
    
    std::cout << "========================================" << std::endl;
    if (allPassed) {
        std::cout << "[ALL PASSED] " << engine->getName() << std::endl;
    } else {
        std::cout << "[SOME FAILED] " << engine->getName() << std::endl;
    }
    std::cout << "========================================" << std::endl;
    std::cout << std::endl;
    
    return allPassed;
}

// 主函数
int main() {
    std::cout << "Storage Engine Test Suite" << std::endl;
    std::cout << "=========================" << std::endl << std::endl;
    
    bool allPassed = true;
    
    // 测试跳表引擎
    {
        EngineConfig config;
        config.type = EngineType::SKIPLIST;
        auto engine = EngineManager::getInstance().createEngine(EngineType::SKIPLIST, config);
        if (engine) {
            allPassed &= runAllTests(engine.get());
        } else {
            std::cerr << "[ERROR] Failed to create SkipListEngine" << std::endl;
            allPassed = false;
        }
    }
    
    // 测试哈希表引擎
    {
        EngineConfig config;
        config.type = EngineType::HASHTABLE;
        auto engine = EngineManager::getInstance().createEngine(EngineType::HASHTABLE, config);
        if (engine) {
            allPassed &= runAllTests(engine.get());
        } else {
            std::cerr << "[ERROR] Failed to create HashTableEngine" << std::endl;
            allPassed = false;
        }
    }
    
    // 测试红黑树引擎
    {
        EngineConfig config;
        config.type = EngineType::RBTREE;
        auto engine = EngineManager::getInstance().createEngine(EngineType::RBTREE, config);
        if (engine) {
            allPassed &= runAllTests(engine.get());
        } else {
            std::cerr << "[ERROR] Failed to create RBTreeEngine" << std::endl;
            allPassed = false;
        }
    }
    
    std::cout << "=========================" << std::endl;
    if (allPassed) {
        std::cout << "[ALL TESTS PASSED]" << std::endl;
        return 0;
    } else {
        std::cout << "[SOME TESTS FAILED]" << std::endl;
        return 1;
    }
}
