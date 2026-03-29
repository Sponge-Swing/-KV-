#include "../include/kvstore_engine.h"
#include <iostream>
#include <chrono>
#include <vector>
#include <string>
#include <random>
#include <iomanip>
#include <memory>

class PerformanceTest {
private:
    std::vector<std::string> keys_;
    std::vector<std::string> values_;
    std::mt19937 rng_;
    
public:
    PerformanceTest(size_t count, size_t valueSize = 64) : rng_(42) {
        keys_.reserve(count);
        values_.reserve(count);
        
        for (size_t i = 0; i < count; ++i) {
            keys_.push_back("key_" + std::to_string(i));
            values_.push_back(std::string(valueSize, 'v'));
        }
    }
    
    void testEngine(KVStoreEngine* engine, const std::string& engineName, size_t iterations) {
        std::cout << "\n========== " << engineName << " Engine Test ==========" << std::endl;
        
        auto start = std::chrono::high_resolution_clock::now();
        
        std::cout << "Testing SET (" << iterations << " operations)..." << std::endl;
        start = std::chrono::high_resolution_clock::now();
        for (size_t i = 0; i < iterations; ++i) {
            engine->put(keys_[i % keys_.size()], values_[i % values_.size()]);
        }
        auto end = std::chrono::high_resolution_clock::now();
        auto setDuration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
        double setOps = (double)iterations / setDuration.count() * 1000000;
        
        std::cout << "Testing GET (" << iterations << " operations)..." << std::endl;
        start = std::chrono::high_resolution_clock::now();
        size_t hitCount = 0;
        for (size_t i = 0; i < iterations; ++i) {
            std::string value;
            auto result = engine->get(keys_[i % keys_.size()], value);
            if (result.success) hitCount++;
        }
        end = std::chrono::high_resolution_clock::now();
        auto getDuration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
        double getOps = (double)iterations / getDuration.count() * 1000000;
        
        std::cout << "Testing DEL (" << iterations / 2 << " operations)..." << std::endl;
        start = std::chrono::high_resolution_clock::now();
        for (size_t i = 0; i < iterations / 2; ++i) {
            engine->remove(keys_[i % keys_.size()]);
        }
        end = std::chrono::high_resolution_clock::now();
        auto delDuration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
        double delOps = (double)(iterations / 2) / delDuration.count() * 1000000;
        
        std::cout << "Testing EXISTS (" << iterations << " operations)..." << std::endl;
        start = std::chrono::high_resolution_clock::now();
        for (size_t i = 0; i < iterations; ++i) {
            engine->exists(keys_[i % keys_.size()]);
        }
        end = std::chrono::high_resolution_clock::now();
        auto existsDuration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
        double existsOps = (double)iterations / existsDuration.count() * 1000000;
        
        std::cout << "\n--- " << engineName << " Results ---" << std::endl;
        std::cout << std::fixed << std::setprecision(2);
        std::cout << "SET:   " << std::setw(12) << setOps << " ops/sec  (" 
                  << std::setw(8) << setDuration.count() / 1000 << " ms)" << std::endl;
        std::cout << "GET:   " << std::setw(12) << getOps << " ops/sec  (" 
                  << std::setw(8) << getDuration.count() / 1000 << " ms)" << std::endl;
        std::cout << "DEL:   " << std::setw(12) << delOps << " ops/sec  (" 
                  << std::setw(8) << delDuration.count() / 1000 << " ms)" << std::endl;
        std::cout << "EXISTS:" << std::setw(12) << existsOps << " ops/sec  (" 
                  << std::setw(8) << existsDuration.count() / 1000 << " ms)" << std::endl;
        std::cout << "GET Hit Rate: " << (double)hitCount / iterations * 100 << "%" << std::endl;
    }
    
    void runAllTests(size_t iterations) {
        std::cout << "\n========================================" << std::endl;
        std::cout << "  Storage Engine Performance Comparison" << std::endl;
        std::cout << "  Operations: " << iterations << std::endl;
        std::cout << "  Key Count: " << keys_.size() << std::endl;
        std::cout << "  Value Size: " << values_[0].size() << " bytes" << std::endl;
        std::cout << "========================================" << std::endl;
        
        EngineConfig config;
        
        std::cout << "\nCreating HashTable engine..." << std::endl;
        auto hashEngine = EngineManager::getInstance().createEngine(EngineType::HASHTABLE, config);
        testEngine(hashEngine.get(), "HashTable", iterations);
        
        std::cout << "\nCreating SkipList engine..." << std::endl;
        auto skiplistEngine = EngineManager::getInstance().createEngine(EngineType::SKIPLIST, config);
        testEngine(skiplistEngine.get(), "SkipList", iterations);
        
        std::cout << "\nCreating RBTree engine..." << std::endl;
        auto rbtreeEngine = EngineManager::getInstance().createEngine(EngineType::RBTREE, config);
        testEngine(rbtreeEngine.get(), "RBTree", iterations);
    }
};

int main(int argc, char* argv[]) {
    size_t iterations = 100000;
    size_t keyCount = 10000;
    size_t valueSize = 64;
    
    if (argc > 1) {
        iterations = std::stoul(argv[1]);
    }
    if (argc > 2) {
        keyCount = std::stoul(argv[2]);
    }
    if (argc > 3) {
        valueSize = std::stoul(argv[3]);
    }
    
    PerformanceTest test(keyCount, valueSize);
    test.runAllTests(iterations);
    
    return 0;
}
