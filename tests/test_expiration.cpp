#include "./../include/expiration.h"
#include <iostream>
#include <cassert>
#include <chrono>
#include <thread>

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

using namespace kvstore;

// 测试惰性删除策略
bool testLazyExpiration() {
    std::cout << "Testing LazyExpirationStrategy..." << std::endl;
    
    LazyExpirationStrategy lazyStrategy;
    
    // 测试设置过期时间
    lazyStrategy.setExpiration("key1", std::chrono::milliseconds(100));
    lazyStrategy.setExpiration("key2", std::chrono::milliseconds(200));
    lazyStrategy.setExpiration("key3", std::chrono::milliseconds(300));
    
    // 立即检查，应该都未过期
    TEST_ASSERT(!lazyStrategy.isExpired("key1"), "key1 should not be expired immediately");
    TEST_ASSERT(!lazyStrategy.isExpired("key2"), "key2 should not be expired immediately");
    TEST_ASSERT(!lazyStrategy.isExpired("key3"), "key3 should not be expired immediately");
    
    // 等待100ms，key1应该过期
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    TEST_ASSERT(lazyStrategy.isExpired("key1"), "key1 should be expired after 100ms");
    TEST_ASSERT(!lazyStrategy.isExpired("key2"), "key2 should not be expired after 100ms");
    TEST_ASSERT(!lazyStrategy.isExpired("key3"), "key3 should not be expired after 100ms");
    
    // 再次检查key1，应该返回false（因为已经删除）
    TEST_ASSERT(!lazyStrategy.isExpired("key1"), "key1 should not be found after deletion");
    
    // 等待100ms，key2应该过期
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    TEST_ASSERT(lazyStrategy.isExpired("key2"), "key2 should be expired after 200ms");
    TEST_ASSERT(!lazyStrategy.isExpired("key3"), "key3 should not be expired after 200ms");
    
    // 测试移除过期设置
    lazyStrategy.removeExpiration("key3");
    TEST_ASSERT(!lazyStrategy.isExpired("key3"), "key3 should not be found after removal");
    
    // 测试不存在的键
    TEST_ASSERT(!lazyStrategy.isExpired("nonexistent"), "nonexistent key should return false");
    
    std::cout << "[PASS] LazyExpirationStrategy" << std::endl;
    return true;
}

// 测试定期删除策略
bool testPeriodicExpiration() {
    std::cout << "Testing PeriodicExpirationStrategy..." << std::endl;
    
    // 创建定期删除策略，检查间隔为50ms
    PeriodicExpirationStrategy periodicStrategy(std::chrono::milliseconds(50));
    
    // 设置过期时间
    periodicStrategy.setExpiration("key1", std::chrono::milliseconds(100));
    periodicStrategy.setExpiration("key2", std::chrono::milliseconds(200));
    periodicStrategy.setExpiration("key3", std::chrono::milliseconds(300));
    
    // 启动定期删除线程
    periodicStrategy.start();
    
    // 立即检查，应该都未过期
    TEST_ASSERT(!periodicStrategy.isExpired("key1"), "key1 should not be expired immediately");
    TEST_ASSERT(!periodicStrategy.isExpired("key2"), "key2 should not be expired immediately");
    TEST_ASSERT(!periodicStrategy.isExpired("key3"), "key3 should not be expired immediately");
    
    // 等待200ms，让定期删除线程工作
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    
    // 手动清理一次，确保过期键被删除
    size_t deleted = periodicStrategy.deleteExpiredKeys();
    std::cout << "  Deleted " << deleted << " expired keys" << std::endl;
    
    // 停止定期删除线程
    periodicStrategy.stop();
    
    // 测试移除过期设置
    periodicStrategy.setExpiration("key4", std::chrono::milliseconds(1000));
    periodicStrategy.removeExpiration("key4");
    TEST_ASSERT(!periodicStrategy.isExpired("key4"), "key4 should not be found after removal");
    
    std::cout << "[PASS] PeriodicExpirationStrategy" << std::endl;
    return true;
}

// 测试过期策略管理器 - 惰性删除
bool testExpirationManagerLazy() {
    std::cout << "Testing ExpirationManager with Lazy strategy..." << std::endl;
    
    // 创建策略对象
    LazyExpirationStrategy* lazyStrategy = new LazyExpirationStrategy();
    
    // 创建管理器（在栈上）
    {
        ExpirationManager manager(lazyStrategy);
        
        int deletedCount = 0;
        manager.setDeleteCallback([&deletedCount](const std::string& key) {
            deletedCount++;
            std::cout << "  Deleted: " << key << std::endl;
        });
        
        // 设置过期时间
        manager.setExpiration("key1", std::chrono::milliseconds(100));
        manager.setExpiration("key2", std::chrono::milliseconds(200));
        
        // 立即检查，应该都未过期
        TEST_ASSERT(!manager.checkAndDeleteExpired("key1"), "key1 should not be expired immediately");
        TEST_ASSERT(!manager.checkAndDeleteExpired("key2"), "key2 should not be expired immediately");
        
        // 等待100ms，key1应该过期
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        TEST_ASSERT(manager.checkAndDeleteExpired("key1"), "key1 should be expired and deleted");
        TEST_ASSERT_EQ(1, deletedCount, "Deleted count should be 1");
        
        // 等待100ms，key2应该过期
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        TEST_ASSERT(manager.checkAndDeleteExpired("key2"), "key2 should be expired and deleted");
        TEST_ASSERT_EQ(2, deletedCount, "Deleted count should be 2");
        
        // 测试批量删除
        manager.setExpiration("key3", std::chrono::milliseconds(50));
        manager.setExpiration("key4", std::chrono::milliseconds(50));
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        size_t batchDeleted = manager.deleteExpiredKeys();
        std::cout << "  Batch deleted: " << batchDeleted << " keys" << std::endl;
        
        // 测试移除过期设置
        manager.setExpiration("key5", std::chrono::milliseconds(1000));
        manager.removeExpiration("key5");
        TEST_ASSERT(!manager.checkAndDeleteExpired("key5"), "key5 should not be found after removal");
        
        // manager 在这里析构
    }
    
    // 删除策略对象
    delete lazyStrategy;
    
    std::cout << "[PASS] ExpirationManager with Lazy strategy" << std::endl;
    return true;
}

// 测试过期策略管理器 - 定期删除
bool testExpirationManagerPeriodic() {
    std::cout << "Testing ExpirationManager with Periodic strategy..." << std::endl;
    
    // 创建策略对象
    PeriodicExpirationStrategy* periodicStrategy = new PeriodicExpirationStrategy(std::chrono::milliseconds(50));
    
    // 手动启动策略
    periodicStrategy->start();
    
    // 创建管理器（在栈上）
    {
        ExpirationManager manager(periodicStrategy);
        
        int deletedCount = 0;
        manager.setDeleteCallback([&deletedCount](const std::string& key) {
            deletedCount++;
            std::cout << "  Deleted: " << key << std::endl;
        });
        
        // 设置过期时间
        manager.setExpiration("key1", std::chrono::milliseconds(100));
        manager.setExpiration("key2", std::chrono::milliseconds(200));
        
        // 等待200ms，让定期删除线程工作
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        
        // 手动触发一次清理
        size_t deleted = manager.deleteExpiredKeys();
        std::cout << "  Batch deleted: " << deleted << " keys" << std::endl;
        
        // manager 在这里析构
    }
    
    // 停止策略
    periodicStrategy->stop();
    
    // 删除策略对象
    delete periodicStrategy;
    
    std::cout << "[PASS] ExpirationManager with Periodic strategy" << std::endl;
    return true;
}

// 测试策略类型
bool testExpirationPolicy() {
    std::cout << "Testing ExpirationPolicy enum..." << std::endl;
    
    LazyExpirationStrategy lazyStrategy;
    PeriodicExpirationStrategy periodicStrategy;
    HybridExpirationStrategy hybridStrategy;
    
    TEST_ASSERT(lazyStrategy.getPolicy() == ExpirationPolicy::LAZY, 
                "Lazy strategy should return LAZY policy");
    TEST_ASSERT(periodicStrategy.getPolicy() == ExpirationPolicy::PERIODIC, 
                "Periodic strategy should return PERIODIC policy");
    TEST_ASSERT(hybridStrategy.getPolicy() == ExpirationPolicy::HYBRID, 
                "Hybrid strategy should return HYBRID policy");
    
    std::cout << "[PASS] ExpirationPolicy enum" << std::endl;
    return true;
}

// 测试混合过期策略
bool testHybridExpiration() {
    std::cout << "Testing HybridExpirationStrategy..." << std::endl;
    
    // 创建混合策略，检查间隔为50ms
    HybridExpirationStrategy hybridStrategy(std::chrono::milliseconds(50));
    
    // 启动定期删除线程
    hybridStrategy.start();
    
    // 设置过期时间
    hybridStrategy.setExpiration("key1", std::chrono::milliseconds(100));
    hybridStrategy.setExpiration("key2", std::chrono::milliseconds(200));
    hybridStrategy.setExpiration("key3", std::chrono::milliseconds(300));
    
    // 立即检查，应该都未过期
    TEST_ASSERT(!hybridStrategy.isExpired("key1"), "key1 should not be expired immediately");
    TEST_ASSERT(!hybridStrategy.isExpired("key2"), "key2 should not be expired immediately");
    TEST_ASSERT(!hybridStrategy.isExpired("key3"), "key3 should not be expired immediately");
    
    // 等待100ms，key1应该过期（惰性删除）
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    TEST_ASSERT(hybridStrategy.isExpired("key1"), "key1 should be expired after 100ms");
    
    // 再次检查key1，应该返回false（因为已经删除）
    TEST_ASSERT(!hybridStrategy.isExpired("key1"), "key1 should not be found after deletion");
    
    // 等待100ms，key2应该过期
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    TEST_ASSERT(hybridStrategy.isExpired("key2"), "key2 should be expired after 200ms");
    
    // 手动清理一次，确保过期键被删除
    size_t deleted = hybridStrategy.deleteExpiredKeys();
    std::cout << "  Deleted " << deleted << " expired keys" << std::endl;
    
    // 停止定期删除线程
    hybridStrategy.stop();
    
    // 测试移除过期设置
    hybridStrategy.setExpiration("key4", std::chrono::milliseconds(1000));
    hybridStrategy.removeExpiration("key4");
    TEST_ASSERT(!hybridStrategy.isExpired("key4"), "key4 should not be found after removal");
    
    std::cout << "[PASS] HybridExpirationStrategy" << std::endl;
    return true;
}

// 测试过期策略管理器 - 混合策略
bool testExpirationManagerHybrid() {
    std::cout << "Testing ExpirationManager with Hybrid strategy..." << std::endl;
    
    // 创建策略对象
    HybridExpirationStrategy* hybridStrategy = new HybridExpirationStrategy(std::chrono::milliseconds(50));
    
    // 手动启动策略
    hybridStrategy->start();
    
    // 创建管理器（在栈上）
    {
        ExpirationManager manager(hybridStrategy);
        
        int deletedCount = 0;
        manager.setDeleteCallback([&deletedCount](const std::string& key) {
            deletedCount++;
            std::cout << "  Deleted: " << key << std::endl;
        });
        
        // 设置过期时间
        manager.setExpiration("key1", std::chrono::milliseconds(100));
        manager.setExpiration("key2", std::chrono::milliseconds(200));
        
        // 立即检查，应该都未过期
        TEST_ASSERT(!manager.checkAndDeleteExpired("key1"), "key1 should not be expired immediately");
        TEST_ASSERT(!manager.checkAndDeleteExpired("key2"), "key2 should not be expired immediately");
        
        // 等待100ms，key1应该过期
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        TEST_ASSERT(manager.checkAndDeleteExpired("key1"), "key1 should be expired and deleted");
        TEST_ASSERT_EQ(1, deletedCount, "Deleted count should be 1");
        
        // 等待100ms，key2应该过期
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        TEST_ASSERT(manager.checkAndDeleteExpired("key2"), "key2 should be expired and deleted");
        TEST_ASSERT_EQ(2, deletedCount, "Deleted count should be 2");
        
        // 测试批量删除
        manager.setExpiration("key3", std::chrono::milliseconds(50));
        manager.setExpiration("key4", std::chrono::milliseconds(50));
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        size_t batchDeleted = manager.deleteExpiredKeys();
        std::cout << "  Batch deleted: " << batchDeleted << " keys" << std::endl;
        
        // 测试移除过期设置
        manager.setExpiration("key5", std::chrono::milliseconds(1000));
        manager.removeExpiration("key5");
        TEST_ASSERT(!manager.checkAndDeleteExpired("key5"), "key5 should not be found after removal");
        
        // manager 在这里析构
    }
    
    // 停止策略
    hybridStrategy->stop();
    
    // 删除策略对象
    delete hybridStrategy;
    
    std::cout << "[PASS] ExpirationManager with Hybrid strategy" << std::endl;
    return true;
}

// 测试边界条件
bool testEdgeCases() {
    std::cout << "Testing edge cases..." << std::endl;
    
    LazyExpirationStrategy lazyStrategy;
    
    // 测试空键
    lazyStrategy.setExpiration("", std::chrono::milliseconds(100));
    TEST_ASSERT(!lazyStrategy.isExpired(""), "Empty key should not be expired immediately");
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    TEST_ASSERT(lazyStrategy.isExpired(""), "Empty key should be expired after 100ms");
    
    // 测试长键
    std::string longKey(1000, 'a');
    lazyStrategy.setExpiration(longKey, std::chrono::milliseconds(100));
    TEST_ASSERT(!lazyStrategy.isExpired(longKey), "Long key should not be expired immediately");
    
    // 测试非常短的过期时间
    lazyStrategy.setExpiration("short", std::chrono::milliseconds(1));
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    TEST_ASSERT(lazyStrategy.isExpired("short"), "Key with 1ms TTL should be expired after 10ms");
    
    // 测试重复设置过期时间
    lazyStrategy.setExpiration("repeat", std::chrono::milliseconds(100));
    lazyStrategy.setExpiration("repeat", std::chrono::milliseconds(200));
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    TEST_ASSERT(!lazyStrategy.isExpired("repeat"), "Key should use the latest expiration time");
    
    std::cout << "[PASS] Edge cases" << std::endl;
    return true;
}

// 运行所有测试
bool runAllTests() {
    std::cout << "========================================" << std::endl;
    std::cout << "Expiration Strategy Test Suite" << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << std::endl;
    
    bool allPassed = true;
    
    allPassed &= testLazyExpiration();
    allPassed &= testPeriodicExpiration();
    allPassed &= testHybridExpiration();
    allPassed &= testExpirationManagerLazy();
    allPassed &= testExpirationManagerPeriodic();
    allPassed &= testExpirationManagerHybrid();
    allPassed &= testExpirationPolicy();
    allPassed &= testEdgeCases();
    
    std::cout << std::endl;
    std::cout << "========================================" << std::endl;
    if (allPassed) {
        std::cout << "[ALL TESTS PASSED]" << std::endl;
    } else {
        std::cout << "[SOME TESTS FAILED]" << std::endl;
    }
    std::cout << "========================================" << std::endl;
    
    return allPassed;
}

int main() {
    return runAllTests() ? 0 : 1;
}
