#include "./../include/eviction_policy.h"
#include <iostream>
#include <cassert>
#include <vector>
#include <string>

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

#define TEST_ASSERT_STR(expected, actual, message) \
    TEST_ASSERT((expected) == (actual), message)

using namespace kvstore;

// 测试 LRU 策略
bool testLRUEviction() {
    std::cout << "Testing LRUEvictionPolicy..." << std::endl;
    
    LRUEvictionPolicy lru;
    
    // 测试添加键
    lru.add("key1");
    lru.add("key2");
    lru.add("key3");
    
    // 测试访问键（应该更新访问顺序）
    lru.access("key1");
    
    // 测试获取淘汰键（应该淘汰最久未使用的 key2）
    std::string evictionKey = lru.getEvictionKey();
    TEST_ASSERT_STR("key2", evictionKey, "Should evict key2 (least recently used)");
    
    // 移除淘汰的键
    lru.remove("key2");
    
    // 再次获取淘汰键（应该淘汰 key3）
    evictionKey = lru.getEvictionKey();
    TEST_ASSERT_STR("key3", evictionKey, "Should evict key3 (least recently used)");
    
    // 测试移除不存在的键
    lru.remove("nonexistent");
    
    // 测试访问不存在的键
    lru.access("nonexistent");
    
    std::cout << "[PASS] LRUEvictionPolicy" << std::endl;
    return true;
}

// 测试 LRU 策略的访问顺序
bool testLRUAccessOrder() {
    std::cout << "Testing LRUEvictionPolicy access order..." << std::endl;
    
    LRUEvictionPolicy lru;
    
    // 添加键
    lru.add("key1");
    lru.add("key2");
    lru.add("key3");
    lru.add("key4");
    
    // 访问顺序：key1, key3, key2
    lru.access("key1");
    lru.access("key3");
    lru.access("key2");
    
    // 淘汰顺序应该是：key4, key1, key3, key2
    std::vector<std::string> expectedOrder = {"key4", "key1", "key3", "key2"};
    
    for (const auto& expected : expectedOrder) {
        std::string evictionKey = lru.getEvictionKey();
        TEST_ASSERT_STR(expected, evictionKey, "Eviction order mismatch");
        lru.remove(evictionKey);
    }
    
    std::cout << "[PASS] LRUEvictionPolicy access order" << std::endl;
    return true;
}

// 测试 LFU 策略
bool testLFUEviction() {
    std::cout << "Testing LFUEvictionPolicy..." << std::endl;
    
    LFUEvictionPolicy lfu;
    
    // 测试添加键
    lfu.add("key1");
    lfu.add("key2");
    lfu.add("key3");
    
    // 访问 key1 两次，key2 一次
    lfu.access("key1");
    lfu.access("key1");
    lfu.access("key2");
    
    // 测试获取淘汰键（应该淘汰频率最低的 key3）
    std::string evictionKey = lfu.getEvictionKey();
    TEST_ASSERT_STR("key3", evictionKey, "Should evict key3 (least frequently used)");
    
    // 移除淘汰的键
    lfu.remove("key3");
    
    // 再次获取淘汰键（应该淘汰 key2，频率为 2）
    evictionKey = lfu.getEvictionKey();
    TEST_ASSERT_STR("key2", evictionKey, "Should evict key2 (least frequently used)");
    
    // 测试移除不存在的键
    lfu.remove("nonexistent");
    
    // 测试访问不存在的键
    lfu.access("nonexistent");
    
    std::cout << "[PASS] LFUEvictionPolicy" << std::endl;
    return true;
}

// 测试 LFU 策略的频率统计
bool testLFUFrequency() {
    std::cout << "Testing LFUEvictionPolicy frequency..." << std::endl;
    
    LFUEvictionPolicy lfu;
    
    // 添加键
    lfu.add("key1");
    lfu.add("key2");
    lfu.add("key3");
    lfu.add("key4");
    
    // 设置访问频率：key1=5, key2=3, key3=2, key4=1
    for (int i = 0; i < 5; i++) lfu.access("key1");
    for (int i = 0; i < 3; i++) lfu.access("key2");
    for (int i = 0; i < 2; i++) lfu.access("key3");
    for (int i = 0; i < 1; i++) lfu.access("key4");
    
    // 淘汰顺序应该是：key4, key3, key2, key1
    std::vector<std::string> expectedOrder = {"key4", "key3", "key2", "key1"};
    
    for (const auto& expected : expectedOrder) {
        std::string evictionKey = lfu.getEvictionKey();
        TEST_ASSERT_STR(expected, evictionKey, "Eviction order mismatch");
        lfu.remove(evictionKey);
    }
    
    std::cout << "[PASS] LFUEvictionPolicy frequency" << std::endl;
    return true;
}

// 测试 LFU 策略的相同频率处理
bool testLFUSameFrequency() {
    std::cout << "Testing LFUEvictionPolicy same frequency..." << std::endl;
    
    LFUEvictionPolicy lfu;
    
    // 添加键
    lfu.add("key1");
    lfu.add("key2");
    lfu.add("key3");
    
    // 所有键访问一次
    lfu.access("key1");
    lfu.access("key2");
    lfu.access("key3");
    
    // 应该淘汰最早访问的键（key1）
    std::string evictionKey = lfu.getEvictionKey();
    TEST_ASSERT_STR("key1", evictionKey, "Should evict key1 (earliest access time)");
    
    std::cout << "[PASS] LFUEvictionPolicy same frequency" << std::endl;
    return true;
}

// 测试淘汰回调函数
bool testEvictionCallback() {
    std::cout << "Testing eviction callback..." << std::endl;
    
    LRUEvictionPolicy lru;
    std::string evictedKey;
    
    lru.setEvictionCallback([&evictedKey](const std::string& key) {
        evictedKey = key;
    });
    
    lru.add("key1");
    lru.add("key2");
    
    std::string evictionKey = lru.getEvictionKey();
    TEST_ASSERT_STR("key1", evictionKey, "Should evict key1");
    TEST_ASSERT_STR("key1", evictedKey, "Callback should be called with key1");
    
    std::cout << "[PASS] Eviction callback" << std::endl;
    return true;
}

// 测试空策略
bool testEmptyPolicy() {
    std::cout << "Testing empty policy..." << std::endl;
    
    LRUEvictionPolicy lru;
    LFUEvictionPolicy lfu;
    
    // 测试空策略的 getEvictionKey
    std::string lruKey = lru.getEvictionKey();
    TEST_ASSERT_STR("", lruKey, "Empty LRU policy should return empty string");
    
    std::string lfuKey = lfu.getEvictionKey();
    TEST_ASSERT_STR("", lfuKey, "Empty LFU policy should return empty string");
    
    std::cout << "[PASS] Empty policy" << std::endl;
    return true;
}

// 测试策略类型
bool testEvictionPolicyType() {
    std::cout << "Testing EvictionPolicy type..." << std::endl;
    
    LRUEvictionPolicy lru;
    LFUEvictionPolicy lfu;
    
    TEST_ASSERT(lru.getPolicy() == EvictionPolicy::LRU, 
                "LRU policy should return LRU type");
    TEST_ASSERT(lfu.getPolicy() == EvictionPolicy::LFU, 
                "LFU policy should return LFU type");
    
    std::cout << "[PASS] EvictionPolicy type" << std::endl;
    return true;
}

// 测试 EvictionManager
bool testEvictionManager() {
    std::cout << "Testing EvictionManager..." << std::endl;
    
    LRUEvictionPolicy lru;
    EvictionManager manager(&lru);
    
    manager.add("key1");
    manager.add("key2");
    manager.add("key3");
    
    // 访问 key1
    manager.access("key1");
    
    // 获取淘汰键
    std::string evictionKey = manager.getEvictionKey();
    TEST_ASSERT_STR("key2", evictionKey, "Should evict key2");
    
    // 移除淘汰的键
    manager.remove("key2");
    
    // 再次获取淘汰键
    evictionKey = manager.getEvictionKey();
    TEST_ASSERT_STR("key3", evictionKey, "Should evict key3");
    
    std::cout << "[PASS] EvictionManager" << std::endl;
    return true;
}

// 运行所有测试
bool runAllTests() {
    std::cout << "========================================" << std::endl;
    std::cout << "Eviction Policy Test Suite" << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << std::endl;
    
    bool allPassed = true;
    
    allPassed &= testLRUEviction();
    allPassed &= testLRUAccessOrder();
    allPassed &= testLFUEviction();
    allPassed &= testLFUFrequency();
    allPassed &= testLFUSameFrequency();
    allPassed &= testEvictionCallback();
    allPassed &= testEmptyPolicy();
    allPassed &= testEvictionPolicyType();
    allPassed &= testEvictionManager();
    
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
