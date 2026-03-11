#include "./../include/memory_pool.h"
#include <iostream>
#include <vector>
#include <chrono>
#include <thread>

using namespace kvstore;

void test_basic_allocation() {
    std::cout << "\n=== Test 1: Basic Allocation ===" << std::endl;
    
    auto pool = MemoryPoolManager::getInstance();
    
    void* ptr1 = pool->alloc(100, MemoryPoolLevel::SMALL);
    std::cout << "Allocated 100 bytes (SMALL): " << ptr1 << std::endl;
    
    void* ptr2 = pool->alloc(1000, MemoryPoolLevel::MEDIUM);
    std::cout << "Allocated 1000 bytes (MEDIUM): " << ptr2 << std::endl;
    
    void* ptr3 = pool->alloc(10000, MemoryPoolLevel::LARGE);
    std::cout << "Allocated 10000 bytes (LARGE): " << ptr3 << std::endl;
    
    pool->free(ptr1, MemoryPoolLevel::SMALL);
    pool->free(ptr2, MemoryPoolLevel::MEDIUM);
    pool->free(ptr3, MemoryPoolLevel::LARGE);
    
    std::cout << "Freed all allocations" << std::endl;
}

void test_pool_reuse() {
    std::cout << "\n=== Test 2: Pool Reuse ===" << std::endl;
    
    auto pool = MemoryPoolManager::getInstance();
    
    void* ptr1 = pool->alloc(100, MemoryPoolLevel::SMALL);
    pool->free(ptr1, MemoryPoolLevel::SMALL);
    
    void* ptr2 = pool->alloc(100, MemoryPoolLevel::SMALL);
    
    if (ptr1 == ptr2) {
        std::cout << "✓ Memory reused from pool!" << std::endl;
    } else {
        std::cout << "✗ Different memory allocated" << std::endl;
    }
    
    pool->free(ptr2, MemoryPoolLevel::SMALL);
}

void test_performance() {
    std::cout << "\n=== Test 3: Performance Comparison ===" << std::endl;
    
    const int N = 100000;
    
    auto start = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < N; ++i) {
        void* ptr = malloc(128);
        free(ptr);
    }
    auto end = std::chrono::high_resolution_clock::now();
    auto malloc_time = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    
    auto pool = MemoryPoolManager::getInstance();
    start = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < N; ++i) {
        void* ptr = pool->alloc(128, MemoryPoolLevel::SMALL);
        pool->free(ptr, MemoryPoolLevel::SMALL);
    }
    end = std::chrono::high_resolution_clock::now();
    auto pool_time = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    
    std::cout << "malloc/free: " << malloc_time << " μs" << std::endl;
    std::cout << "Memory Pool: " << pool_time << " μs" << std::endl;
    std::cout << "Speedup: " << (double)malloc_time / pool_time << "x" << std::endl;
}

void test_concurrent() {
    std::cout << "\n=== Test 4: Concurrent Access ===" << std::endl;
    
    auto pool = MemoryPoolManager::getInstance();
    const int THREADS = 4;
    const int OPS_PER_THREAD = 10000;
    
    std::vector<std::thread> threads;
    
    auto start = std::chrono::high_resolution_clock::now();
    
    for (int t = 0; t < THREADS; ++t) {
        threads.emplace_back([&pool, OPS_PER_THREAD]() {
            for (int i = 0; i < OPS_PER_THREAD; ++i) {
                void* ptr = pool->alloc(128, MemoryPoolLevel::SMALL);
                pool->free(ptr, MemoryPoolLevel::SMALL);
            }
        });
    }
    
    for (auto& t : threads) {
        t.join();
    }
    
    auto end = std::chrono::high_resolution_clock::now();
    auto time = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();
    
    std::cout << "Total operations: " << THREADS * OPS_PER_THREAD << std::endl;
    std::cout << "Time: " << time << " ms" << std::endl;
    std::cout << "QPS: " << (THREADS * OPS_PER_THREAD * 1000.0 / time) << std::endl;
}

void test_allocator() {
    std::cout << "\n=== Test 5: STL Allocator ===" << std::endl;
    
    std::vector<int, PoolAllocator<int>> vec;
    
    for (int i = 0; i < 100; ++i) {
        vec.push_back(i);
    }
    
    std::cout << "Vector size: " << vec.size() << std::endl;
    std::cout << "First element: " << vec[0] << std::endl;
    std::cout << "Last element: " << vec[99] << std::endl;
}

int main() {
    std::cout << "=== Memory Pool Test Suite ===" << std::endl;
    
    test_basic_allocation();
    test_pool_reuse();
    test_performance();
    test_concurrent();
    test_allocator();
    
    auto pool = MemoryPoolManager::getInstance();
    pool->printAllStats();
    
    std::cout << "\n=== All Tests Completed ===" << std::endl;
    
    return 0;
}
