#pragma once
#ifndef HIGH_PERFORMANCE_MEMORY_POOL_H
#define HIGH_PERFORMANCE_MEMORY_POOL_H

#include "memory_pool_common.h"
#include <atomic>
#include <memory>
#include <cstring>
#include <iostream>
#include <mutex>
#include <thread>
#include <vector>
#include <array>
#include <chrono>

namespace kvstore {

class LockFreeStack {
private:
    std::atomic<BlockHeader*> head_{nullptr};
    
public:
    void push(BlockHeader* block) {
        BlockHeader* old_head = head_.load(std::memory_order_relaxed);
        do {
            block->next.store(old_head, std::memory_order_relaxed);
        } while (!head_.compare_exchange_weak(old_head, block,
                                              std::memory_order_release,
                                              std::memory_order_relaxed));
    }
    
    BlockHeader* pop() {
        BlockHeader* old_head = head_.load(std::memory_order_relaxed);
        BlockHeader* new_head;
        do {
            if (!old_head) return nullptr;
            new_head = old_head->next.load(std::memory_order_relaxed);
        } while (!head_.compare_exchange_weak(old_head, new_head,
                                              std::memory_order_acquire,
                                              std::memory_order_relaxed));
        return old_head;
    }
    
    bool empty() const {
        return head_.load(std::memory_order_relaxed) == nullptr;
    }
    
    size_t size() const {
        size_t count = 0;
        BlockHeader* current = head_.load(std::memory_order_relaxed);
        while (current) {
            count++;
            current = current->next.load(std::memory_order_relaxed);
        }
        return count;
    }
};

struct alignas(CACHE_LINE_SIZE) ThreadLocalCache {
    static constexpr size_t MAX_CACHE_SIZE = 64;
    
    std::array<LockFreeStack, 16> caches;
    std::array<size_t, 16> cache_sizes;
    
    ThreadLocalCache() {
        cache_sizes.fill(0);
    }
    
    void* alloc(size_t size_class) {
        if (size_class >= caches.size()) return nullptr;
        
        BlockHeader* block = caches[size_class].pop();
        if (block) {
            cache_sizes[size_class]--;
            return reinterpret_cast<char*>(block) + sizeof(BlockHeader);
        }
        return nullptr;
    }
    
    bool dealloc(void* ptr, size_t size_class) {
        if (size_class >= caches.size()) return false;
        
        if (cache_sizes[size_class] >= MAX_CACHE_SIZE) {
            return false;
        }
        
        BlockHeader* block = reinterpret_cast<BlockHeader*>(
            reinterpret_cast<char*>(ptr) - sizeof(BlockHeader));
        caches[size_class].push(block);
        cache_sizes[size_class]++;
        return true;
    }
    
    void clear() {
        for (size_t i = 0; i < caches.size(); ++i) {
            while (BlockHeader* block = caches[i].pop()) {
                aligned_free(block);
            }
            cache_sizes[i] = 0;
        }
    }
};

class HighPerformanceMemoryPool {
private:
    static constexpr size_t BLOCK_SIZES[] = {
        32, 48, 64, 96, 128, 192, 256,
        384, 512, 768, 1024, 1536, 2048, 3072, 4096,
        6144, 8192, 12288, 16384, 24576, 32768, 49152, 65536,
        98304, 131072, 196608, 262144, 393216, 524288
    };
    
    static constexpr size_t NUM_SIZE_CLASSES = sizeof(BLOCK_SIZES) / sizeof(BLOCK_SIZES[0]);
    
    std::array<LockFreeStack, NUM_SIZE_CLASSES> global_free_lists_;
    std::array<std::mutex, NUM_SIZE_CLASSES> size_class_mutexes_;
    std::array<SizeClassStats, NUM_SIZE_CLASSES> stats_;
    
    std::atomic<size_t> total_memory_{0};
    std::atomic<size_t> peak_memory_{0};
    std::atomic<size_t> total_allocations_{0};
    std::atomic<size_t> total_deallocations_{0};
    
    static thread_local ThreadLocalCache tls_cache_;
    
    size_t getSizeClass(size_t size) const {
        for (size_t i = 0; i < NUM_SIZE_CLASSES; ++i) {
            if (size <= BLOCK_SIZES[i]) {
                return i;
            }
        }
        return NUM_SIZE_CLASSES - 1;
    }
    
    BlockHeader* allocateNewBlock(size_t size_class) {
        size_t block_size = BLOCK_SIZES[size_class];
        size_t total_size = sizeof(BlockHeader) + block_size;
        
        void* memory = aligned_alloc(total_size);
        if (!memory) return nullptr;
        
        BlockHeader* header = new (memory) BlockHeader(block_size, size_class);
        
        total_memory_.fetch_add(total_size, std::memory_order_relaxed);
        
        size_t current = total_memory_.load(std::memory_order_relaxed);
        size_t peak = peak_memory_.load(std::memory_order_relaxed);
        while (current > peak && 
               !peak_memory_.compare_exchange_weak(peak, current,
                                                   std::memory_order_relaxed,
                                                   std::memory_order_relaxed)) {
        }
        
        stats_[size_class].current_blocks.fetch_add(1, std::memory_order_relaxed);
        
        return header;
    }
    
    void deallocateBlock(BlockHeader* block) {
        if (!block) return;
        
        size_t total_size = sizeof(BlockHeader) + block->size;
        total_memory_.fetch_sub(total_size, std::memory_order_relaxed);
        
        stats_[block->size_class].current_blocks.fetch_sub(1, std::memory_order_relaxed);
        
        aligned_free(block);
    }

public:
    HighPerformanceMemoryPool() = default;
    
    ~HighPerformanceMemoryPool() {
        for (size_t i = 0; i < NUM_SIZE_CLASSES; ++i) {
            while (BlockHeader* block = global_free_lists_[i].pop()) {
                deallocateBlock(block);
            }
        }
    }
    
    void* alloc(size_t size) {
        if (size == 0) return nullptr;
        
        size_t size_class = getSizeClass(size);
        
        void* ptr = tls_cache_.alloc(size_class);
        if (ptr) {
            total_allocations_.fetch_add(1, std::memory_order_relaxed);
            stats_[size_class].total_allocations.fetch_add(1, std::memory_order_relaxed);
            return ptr;
        }
        
        BlockHeader* block = global_free_lists_[size_class].pop();
        if (block) {
            stats_[size_class].free_blocks.fetch_sub(1, std::memory_order_relaxed);
            total_allocations_.fetch_add(1, std::memory_order_relaxed);
            stats_[size_class].total_allocations.fetch_add(1, std::memory_order_relaxed);
            return reinterpret_cast<char*>(block) + sizeof(BlockHeader);
        }
        
        block = allocateNewBlock(size_class);
        if (!block) return nullptr;
        
        total_allocations_.fetch_add(1, std::memory_order_relaxed);
        stats_[size_class].total_allocations.fetch_add(1, std::memory_order_relaxed);
        
        return reinterpret_cast<char*>(block) + sizeof(BlockHeader);
    }
    
    void free(void* ptr) {
        if (!ptr) return;
        
        BlockHeader* block = reinterpret_cast<BlockHeader*>(
            reinterpret_cast<char*>(ptr) - sizeof(BlockHeader));
        
        size_t size_class = block->size_class;
        
        if (tls_cache_.dealloc(ptr, size_class)) {
            total_deallocations_.fetch_add(1, std::memory_order_relaxed);
            stats_[size_class].total_deallocations.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        
        global_free_lists_[size_class].push(block);
        stats_[size_class].free_blocks.fetch_add(1, std::memory_order_relaxed);
        
        total_deallocations_.fetch_add(1, std::memory_order_relaxed);
        stats_[size_class].total_deallocations.fetch_add(1, std::memory_order_relaxed);
    }
    
    void* realloc(void* ptr, size_t new_size) {
        if (!ptr) return alloc(new_size);
        if (new_size == 0) {
            free(ptr);
            return nullptr;
        }
        
        BlockHeader* block = reinterpret_cast<BlockHeader*>(
            reinterpret_cast<char*>(ptr) - sizeof(BlockHeader));
        
        size_t old_size = block->size;
        size_t old_class = block->size_class;
        size_t new_class = getSizeClass(new_size);
        
        if (old_class == new_class) {
            return ptr;
        }
        
        void* new_ptr = alloc(new_size);
        if (new_ptr) {
            size_t copy_size = (old_size < new_size) ? old_size : new_size;
            std::memcpy(new_ptr, ptr, copy_size);
            free(ptr);
        }
        
        return new_ptr;
    }
    
    void printStats() const {
        std::cout << "\n=== High Performance Memory Pool Statistics ===" << std::endl;
        std::cout << "Total Allocations: " << total_allocations_.load() << std::endl;
        std::cout << "Total Deallocations: " << total_deallocations_.load() << std::endl;
        std::cout << "Current Memory Usage: " 
                  << total_memory_.load() / 1024.0 / 1024.0 << " MB" << std::endl;
        std::cout << "Peak Memory Usage: " 
                  << peak_memory_.load() / 1024.0 / 1024.0 << " MB" << std::endl;
        
        std::cout << "\nPer Size-Class Statistics:" << std::endl;
        for (size_t i = 0; i < NUM_SIZE_CLASSES; ++i) {
            const auto& stat = stats_[i];
            if (stat.total_allocations.load() > 0) {
                std::cout << "  Size " << BLOCK_SIZES[i] << ": "
                          << "Allocs=" << stat.total_allocations.load()
                          << ", Frees=" << stat.total_deallocations.load()
                          << ", Current=" << stat.current_blocks.load()
                          << ", Free=" << stat.free_blocks.load()
                          << std::endl;
            }
        }
    }
    
    size_t getTotalMemory() const {
        return total_memory_.load();
    }
    
    size_t getPeakMemory() const {
        return peak_memory_.load();
    }
    
    void shrink() {
        for (size_t i = 0; i < NUM_SIZE_CLASSES; ++i) {
            size_t free_count = stats_[i].free_blocks.load();
            size_t to_free = free_count / 2;
            
            for (size_t j = 0; j < to_free; ++j) {
                BlockHeader* block = global_free_lists_[i].pop();
                if (block) {
                    stats_[i].free_blocks.fetch_sub(1, std::memory_order_relaxed);
                    deallocateBlock(block);
                }
            }
        }
    }
};

class HPMemoryPoolManager {
private:
    std::shared_ptr<HighPerformanceMemoryPool> pool_;
    
    static std::shared_ptr<HPMemoryPoolManager> instance_;
    static std::mutex instance_mutex_;
    
    HPMemoryPoolManager() {
        pool_ = std::make_shared<HighPerformanceMemoryPool>();
    }

public:
    static std::shared_ptr<HPMemoryPoolManager> getInstance() {
        std::lock_guard<std::mutex> lock(instance_mutex_);
        if (!instance_) {
            instance_ = std::shared_ptr<HPMemoryPoolManager>(new HPMemoryPoolManager());
        }
        return instance_;
    }
    
    void* alloc(size_t size) {
        return pool_->alloc(size);
    }
    
    void free(void* ptr) {
        pool_->free(ptr);
    }
    
    void* realloc(void* ptr, size_t new_size) {
        return pool_->realloc(ptr, new_size);
    }
    
    void printStats() const {
        pool_->printStats();
    }
    
    void shrink() {
        pool_->shrink();
    }
    
    size_t getTotalMemory() const {
        return pool_->getTotalMemory();
    }
    
    size_t getPeakMemory() const {
        return pool_->getPeakMemory();
    }
};

template<typename T>
class HPAllocator {
public:
    using value_type = T;
    using pointer = T*;
    using const_pointer = const T*;
    using reference = T&;
    using const_reference = const T&;
    using size_type = size_t;
    using difference_type = ptrdiff_t;
    
    template<typename U>
    struct rebind {
        using other = HPAllocator<U>;
    };
    
    HPAllocator() noexcept = default;
    
    template<typename U>
    HPAllocator(const HPAllocator<U>&) noexcept {}
    
    pointer allocate(size_type n) {
        auto pool = HPMemoryPoolManager::getInstance();
        void* ptr = pool->alloc(n * sizeof(T));
        if (!ptr) {
            throw std::bad_alloc();
        }
        return static_cast<pointer>(ptr);
    }
    
    void deallocate(pointer p, size_type n) {
        auto pool = HPMemoryPoolManager::getInstance();
        pool->free(p);
    }
    
    template<typename U, typename... Args>
    void construct(U* p, Args&&... args) {
        new(p) U(std::forward<Args>(args)...);
    }
    
    template<typename U>
    void destroy(U* p) {
        p->~U();
    }
};

template<typename T, typename U>
bool operator==(const HPAllocator<T>&, const HPAllocator<U>&) noexcept {
    return true;
}

template<typename T, typename U>
bool operator!=(const HPAllocator<T>&, const HPAllocator<U>&) noexcept {
    return false;
}

}

#endif
