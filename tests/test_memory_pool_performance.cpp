#include "../include/high_performance_memory_pool.h"
#include <iostream>
#include <iomanip>
#include <vector>
#include <thread>
#include <chrono>
#include <random>
#include <algorithm>

using namespace kvstore;

class MemoryPoolBenchmark {
private:
    std::vector<size_t> allocation_sizes_;
    size_t iterations_;
    size_t thread_count_;
    
public:
    MemoryPoolBenchmark(size_t iterations = 100000, size_t threads = 4)
        : iterations_(iterations), thread_count_(threads) {
        std::random_device rd;
        std::mt19937 gen(rd());
        
        std::uniform_int_distribution<> small(16, 256);
        std::uniform_int_distribution<> medium(257, 4096);
        std::uniform_int_distribution<> large(4097, 65536);
        
        for (size_t i = 0; i < 1000; ++i) {
            int choice = gen() % 10;
            if (choice < 7) {
                allocation_sizes_.push_back(small(gen));
            } else if (choice < 9) {
                allocation_sizes_.push_back(medium(gen));
            } else {
                allocation_sizes_.push_back(large(gen));
            }
        }
    }
    
    double benchmarkSystemMalloc() {
        auto start = std::chrono::high_resolution_clock::now();
        
        std::vector<std::thread> threads;
        for (size_t t = 0; t < thread_count_; ++t) {
            threads.emplace_back([this]() {
                std::vector<void*> ptrs;
                ptrs.reserve(1000);
                
                for (size_t i = 0; i < iterations_; ++i) {
                    size_t size = allocation_sizes_[i % allocation_sizes_.size()];
                    void* ptr = malloc(size);
                    if (ptr) {
                        ptrs.push_back(ptr);
                    }
                    
                    if (ptrs.size() >= 1000) {
                        for (void* p : ptrs) {
                            free(p);
                        }
                        ptrs.clear();
                    }
                }
                
                for (void* p : ptrs) {
                    free(p);
                }
            });
        }
        
        for (auto& t : threads) {
            t.join();
        }
        
        auto end = std::chrono::high_resolution_clock::now();
        return std::chrono::duration<double, std::milli>(end - start).count();
    }
    
    double benchmarkHighPerformancePool() {
        auto pool = HPMemoryPoolManager::getInstance();
        
        auto start = std::chrono::high_resolution_clock::now();
        
        std::vector<std::thread> threads;
        for (size_t t = 0; t < thread_count_; ++t) {
            threads.emplace_back([this, pool]() {
                std::vector<void*> ptrs;
                ptrs.reserve(1000);
                
                for (size_t i = 0; i < iterations_; ++i) {
                    size_t size = allocation_sizes_[i % allocation_sizes_.size()];
                    void* ptr = pool->alloc(size);
                    if (ptr) {
                        ptrs.push_back(ptr);
                    }
                    
                    if (ptrs.size() >= 1000) {
                        for (void* p : ptrs) {
                            pool->free(p);
                        }
                        ptrs.clear();
                    }
                }
                
                for (void* p : ptrs) {
                    pool->free(p);
                }
            });
        }
        
        for (auto& t : threads) {
            t.join();
        }
        
        auto end = std::chrono::high_resolution_clock::now();
        return std::chrono::duration<double, std::milli>(end - start).count();
    }
    
    void runAllBenchmarks() {
        std::cout << "\n========================================" << std::endl;
        std::cout << "Memory Pool Performance Benchmark" << std::endl;
        std::cout << "========================================" << std::endl;
        std::cout << "Iterations: " << iterations_ << std::endl;
        std::cout << "Thread Count: " << thread_count_ << std::endl;
        std::cout << "Total Operations: " << iterations_ * thread_count_ * 2 << std::endl;
        std::cout << "========================================\n" << std::endl;
        
        std::cout << "1. Testing System Malloc/Free..." << std::endl;
        double sys_time = benchmarkSystemMalloc();
        std::cout << "   Time: " << sys_time << " ms" << std::endl;
        std::cout << "   Ops/sec: " << (iterations_ * thread_count_ * 2) / (sys_time / 1000.0) << "\n" << std::endl;
        
        std::cout << "2. Testing High Performance Memory Pool..." << std::endl;
        double hp_time = benchmarkHighPerformancePool();
        std::cout << "   Time: " << hp_time << " ms" << std::endl;
        std::cout << "   Ops/sec: " << (iterations_ * thread_count_ * 2) / (hp_time / 1000.0) << "\n" << std::endl;
        
        std::cout << "========================================" << std::endl;
        std::cout << "Performance Comparison:" << std::endl;
        std::cout << "========================================" << std::endl;
        std::cout << "System Malloc:          " << std::setw(10) << sys_time << " ms (baseline)" << std::endl;
        std::cout << "High Performance Pool:  " << std::setw(10) << hp_time << " ms (" 
                  << std::fixed << std::setprecision(2) << (sys_time / hp_time) << "x)" << std::endl;
        std::cout << "========================================\n" << std::endl;
        
        std::cout << "Memory Usage Statistics:" << std::endl;
        std::cout << "========================================" << std::endl;
        auto hp_pool = HPMemoryPoolManager::getInstance();
        hp_pool->printStats();
    }
};

int main() {
    std::cout << "\n╔════════════════════════════════════════════════════════════╗" << std::endl;
    std::cout << "║     High Performance Memory Pool Benchmark Test           ║" << std::endl;
    std::cout << "╚════════════════════════════════════════════════════════════╝" << std::endl;
    
    MemoryPoolBenchmark benchmark(100000, 4);
    benchmark.runAllBenchmarks();
    
    return 0;
}
