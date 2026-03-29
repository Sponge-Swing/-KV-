#pragma once
#ifndef OPTIMIZED_MEMORY_POOL_H
#define OPTIMIZED_MEMORY_POOL_H

#include <vector>
#include <list>
#include <unordered_map>
#include <atomic>
#include <memory>
#include <cstddef>
#include <cstring>
#include <iostream>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <chrono>

namespace kvstore {

enum class MemoryPoolLevel {
    SMALL,
    MEDIUM,
    LARGE,
    HUGE
};

struct MemoryBlock {
    void* data;
    size_t size;
    bool in_use;
    MemoryPoolLevel level;
    int size_class;
    std::chrono::steady_clock::time_point alloc_time;
    std::chrono::steady_clock::time_point last_access_time;
    
    MemoryBlock(void* d, size_t s, MemoryPoolLevel l, int sc) 
        : data(d), size(s), in_use(false), level(l), size_class(sc) {
        alloc_time = std::chrono::steady_clock::now();
        last_access_time = alloc_time;
    }
};

struct PoolStats {
    std::atomic<size_t> total_allocations{0};
    std::atomic<size_t> total_deallocations{0};
    std::atomic<size_t> current_memory_usage{0};
    std::atomic<size_t> peak_memory_usage{0};
    std::atomic<size_t> pool_hits{0};
    std::atomic<size_t> pool_misses{0};
    std::atomic<size_t> fragmentation_count{0};
    
    void reset() {
        total_allocations = 0;
        total_deallocations = 0;
        current_memory_usage = 0;
        peak_memory_usage = 0;
        pool_hits = 0;
        pool_misses = 0;
        fragmentation_count = 0;
    }
};

struct MemoryPoolConfig {
    size_t small_block_size = 256;
    size_t medium_block_size = 4096;
    size_t large_block_size = 65536;
    size_t initial_pool_size = 1024;
    size_t max_pool_size = 10000;
    size_t growth_factor = 2;
    bool enable_stats = true;
    bool enable_thread_safety = true;
    size_t cleanup_interval_ms = 5000;
    size_t max_idle_time_ms = 30000;
};

class OptimizedMemoryPool {
private:
    MemoryPoolConfig config_;
    PoolStats stats_;
    
    std::vector<std::list<MemoryBlock*>> free_blocks_;
    std::vector<std::list<MemoryBlock*>> used_blocks_;
    
    std::unordered_map<void*, MemoryBlock*> block_map_;
    
    mutable std::mutex mutex_;
    
    bool initialized_{false};
    std::atomic<bool> running_{false};
    std::thread cleanup_thread_;
    
    static constexpr size_t BLOCK_SIZES[] = {
        32, 64, 128, 256,
        512, 1024, 2048, 4096,
        8192, 16384, 32768, 65536,
        131072, 262144, 524288
    };
    
    static constexpr int NUM_SIZE_CLASSES = 15;
    
    int getSizeClassIndex(size_t size) const {
        for (int i = 0; i < NUM_SIZE_CLASSES; ++i) {
            if (size <= BLOCK_SIZES[i]) {
                return i;
            }
        }
        return NUM_SIZE_CLASSES - 1;
    }
    
    MemoryPoolLevel getPoolLevel(size_t size) const {
        if (size <= 256) return MemoryPoolLevel::SMALL;
        if (size <= 4096) return MemoryPoolLevel::MEDIUM;
        if (size <= 65536) return MemoryPoolLevel::LARGE;
        return MemoryPoolLevel::HUGE;
    }
    
    MemoryBlock* allocateNewBlock(size_t size, MemoryPoolLevel level, int sizeClass) {
        void* memory = ::operator new(size);
        if (!memory) {
            return nullptr;
        }
        
        MemoryBlock* block = new MemoryBlock(memory, size, level, sizeClass);
        block->in_use = true;
        
        if (config_.enable_stats) {
            size_t current = stats_.current_memory_usage.fetch_add(size) + size;
            size_t peak = stats_.peak_memory_usage.load();
            while (current > peak && !stats_.peak_memory_usage.compare_exchange_weak(peak, current)) {
            }
        }
        
        return block;
    }
    
    void deallocateBlock(MemoryBlock* block) {
        if (!block) return;
        
        if (config_.enable_stats) {
            stats_.current_memory_usage.fetch_sub(block->size);
        }
        
        ::operator delete(block->data);
        delete block;
    }
    
    void cleanupLoop() {
        while (running_) {
            std::this_thread::sleep_for(std::chrono::milliseconds(config_.cleanup_interval_ms));
            
            if (!running_) break;
            
            cleanupIdleBlocks();
        }
    }
    
    void cleanupIdleBlocks() {
        std::lock_guard<std::mutex> lock(mutex_);
        
        auto now = std::chrono::steady_clock::now();
        
        for (int i = 0; i < NUM_SIZE_CLASSES; ++i) {
            auto& free_list = free_blocks_[i];
            
            for (auto it = free_list.begin(); it != free_list.end(); ) {
                MemoryBlock* block = *it;
                auto idle_time = std::chrono::duration_cast<std::chrono::milliseconds>(
                    now - block->last_access_time).count();
                
                if (idle_time > static_cast<long>(config_.max_idle_time_ms)) {
                    it = free_list.erase(it);
                    block_map_.erase(block->data);
                    deallocateBlock(block);
                    
                    if (config_.enable_stats) {
                        stats_.fragmentation_count++;
                    }
                } else {
                    ++it;
                }
            }
        }
    }

public:
    OptimizedMemoryPool(const MemoryPoolConfig& config = MemoryPoolConfig()) 
        : config_(config) {
        free_blocks_.resize(NUM_SIZE_CLASSES);
        used_blocks_.resize(NUM_SIZE_CLASSES);
    }
    
    ~OptimizedMemoryPool() {
        destroy();
    }
    
    bool init() {
        if (initialized_) return true;
        
        std::lock_guard<std::mutex> lock(mutex_);
        
        for (int i = 0; i < NUM_SIZE_CLASSES; ++i) {
            size_t block_size = BLOCK_SIZES[i];
            MemoryPoolLevel level = getPoolLevel(block_size);
            
            for (size_t j = 0; j < config_.initial_pool_size / NUM_SIZE_CLASSES; ++j) {
                MemoryBlock* block = allocateNewBlock(block_size, level, i);
                if (block) {
                    block->in_use = false;
                    free_blocks_[i].push_back(block);
                    block_map_[block->data] = block;
                }
            }
        }
        
        if (config_.cleanup_interval_ms > 0) {
            running_ = true;
            cleanup_thread_ = std::thread(&OptimizedMemoryPool::cleanupLoop, this);
        }
        
        initialized_ = true;
        return true;
    }
    
    void destroy() {
        if (!initialized_) return;
        
        running_ = false;
        if (cleanup_thread_.joinable()) {
            cleanup_thread_.join();
        }
        
        std::lock_guard<std::mutex> lock(mutex_);
        
        for (int i = 0; i < NUM_SIZE_CLASSES; ++i) {
            for (auto* block : free_blocks_[i]) {
                deallocateBlock(block);
            }
            free_blocks_[i].clear();
            
            for (auto* block : used_blocks_[i]) {
                deallocateBlock(block);
            }
            used_blocks_[i].clear();
        }
        
        block_map_.clear();
        initialized_ = false;
    }
    
    void* alloc(size_t size) {
        if (size == 0) return nullptr;
        
        std::lock_guard<std::mutex> lock(mutex_);
        
        int index = getSizeClassIndex(size);
        
        if (!free_blocks_[index].empty()) {
            MemoryBlock* block = free_blocks_[index].front();
            free_blocks_[index].pop_front();
            block->in_use = true;
            block->last_access_time = std::chrono::steady_clock::now();
            used_blocks_[index].push_back(block);
            
            if (config_.enable_stats) {
                stats_.total_allocations++;
                stats_.pool_hits++;
            }
            
            return block->data;
        }
        
        if (config_.enable_stats) {
            stats_.pool_misses++;
        }
        
        MemoryPoolLevel level = getPoolLevel(size);
        MemoryBlock* block = allocateNewBlock(BLOCK_SIZES[index], level, index);
        if (!block) return nullptr;
        
        used_blocks_[index].push_back(block);
        block_map_[block->data] = block;
        
        if (config_.enable_stats) {
            stats_.total_allocations++;
        }
        
        return block->data;
    }
    
    void free(void* ptr) {
        if (!ptr) return;
        
        std::lock_guard<std::mutex> lock(mutex_);
        
        auto it = block_map_.find(ptr);
        if (it == block_map_.end()) {
            return;
        }
        
        MemoryBlock* block = it->second;
        int index = block->size_class;
        
        block->in_use = false;
        block->last_access_time = std::chrono::steady_clock::now();
        
        used_blocks_[index].remove(block);
        
        size_t free_count = free_blocks_[index].size();
        size_t max_free = config_.max_pool_size / NUM_SIZE_CLASSES;
        
        if (free_count < max_free) {
            free_blocks_[index].push_back(block);
        } else {
            block_map_.erase(ptr);
            deallocateBlock(block);
        }
        
        if (config_.enable_stats) {
            stats_.total_deallocations++;
        }
    }
    
    void* realloc(void* ptr, size_t new_size) {
        if (!ptr) return alloc(new_size);
        if (new_size == 0) {
            free(ptr);
            return nullptr;
        }
        
        std::lock_guard<std::mutex> lock(mutex_);
        
        auto it = block_map_.find(ptr);
        if (it == block_map_.end()) {
            return alloc(new_size);
        }
        
        MemoryBlock* block = it->second;
        size_t old_size = block->size;
        
        if (old_size >= new_size) {
            block->last_access_time = std::chrono::steady_clock::now();
            return ptr;
        }
        
        int new_index = getSizeClassIndex(new_size);
        if (new_index == block->size_class) {
            return ptr;
        }
        
        mutex_.unlock();
        void* new_ptr = alloc(new_size);
        mutex_.lock();
        
        if (new_ptr) {
            std::memcpy(new_ptr, ptr, old_size);
            mutex_.unlock();
            free(ptr);
            mutex_.lock();
        }
        
        return new_ptr;
    }
    
    size_t getBlockSize(void* ptr) const {
        std::lock_guard<std::mutex> lock(mutex_);
        
        auto it = block_map_.find(ptr);
        if (it != block_map_.end()) {
            return it->second->size;
        }
        return 0;
    }
    
    void getStats(size_t& total_alloc, size_t& total_dealloc, 
                  size_t& current_usage, size_t& peak_usage,
                  size_t& hits, size_t& misses) const {
        total_alloc = stats_.total_allocations;
        total_dealloc = stats_.total_deallocations;
        current_usage = stats_.current_memory_usage;
        peak_usage = stats_.peak_memory_usage;
        hits = stats_.pool_hits;
        misses = stats_.pool_misses;
    }
    
    void printStats() const {
        std::cout << "=== Optimized Memory Pool Statistics ===" << std::endl;
        std::cout << "Total Allocations: " << stats_.total_allocations << std::endl;
        std::cout << "Total Deallocations: " << stats_.total_deallocations << std::endl;
        std::cout << "Current Memory Usage: " << stats_.current_memory_usage.load() / 1024 << " KB" << std::endl;
        std::cout << "Peak Memory Usage: " << stats_.peak_memory_usage.load() / 1024 << " KB" << std::endl;
        std::cout << "Pool Hits: " << stats_.pool_hits << std::endl;
        std::cout << "Pool Misses: " << stats_.pool_misses << std::endl;
        std::cout << "Fragmentation Cleanups: " << stats_.fragmentation_count << std::endl;
        
        size_t hits = stats_.pool_hits.load();
        size_t misses = stats_.pool_misses.load();
        double hit_rate = (hits + misses > 0) ? (double)hits / (hits + misses) * 100 : 0;
        std::cout << "Hit Rate: " << hit_rate << "%" << std::endl;
    }
    
    size_t getTotalFreeBlocks() const {
        std::lock_guard<std::mutex> lock(mutex_);
        size_t count = 0;
        for (int i = 0; i < NUM_SIZE_CLASSES; ++i) {
            count += free_blocks_[i].size();
        }
        return count;
    }
    
    size_t getTotalUsedBlocks() const {
        std::lock_guard<std::mutex> lock(mutex_);
        size_t count = 0;
        for (int i = 0; i < NUM_SIZE_CLASSES; ++i) {
            count += used_blocks_[i].size();
        }
        return count;
    }
    
    void shrink() {
        std::lock_guard<std::mutex> lock(mutex_);
        
        for (int i = 0; i < NUM_SIZE_CLASSES; ++i) {
            size_t target_size = config_.initial_pool_size / NUM_SIZE_CLASSES;
            
            while (free_blocks_[i].size() > target_size) {
                MemoryBlock* block = free_blocks_[i].back();
                free_blocks_[i].pop_back();
                block_map_.erase(block->data);
                deallocateBlock(block);
            }
        }
    }
};

class OptimizedMemoryPoolManager {
private:
    std::shared_ptr<OptimizedMemoryPool> small_pool_;
    std::shared_ptr<OptimizedMemoryPool> medium_pool_;
    std::shared_ptr<OptimizedMemoryPool> large_pool_;
    
    static std::shared_ptr<OptimizedMemoryPoolManager> instance_;
    static std::mutex instance_mutex_;
    
    OptimizedMemoryPoolManager() {
        MemoryPoolConfig small_config;
        small_config.small_block_size = 256;
        small_config.initial_pool_size = 2048;
        small_config.cleanup_interval_ms = 3000;
        small_config.max_idle_time_ms = 10000;
        small_pool_ = std::make_shared<OptimizedMemoryPool>(small_config);
        small_pool_->init();
        
        MemoryPoolConfig medium_config;
        medium_config.medium_block_size = 4096;
        medium_config.initial_pool_size = 512;
        medium_config.cleanup_interval_ms = 5000;
        medium_config.max_idle_time_ms = 20000;
        medium_pool_ = std::make_shared<OptimizedMemoryPool>(medium_config);
        medium_pool_->init();
        
        MemoryPoolConfig large_config;
        large_config.large_block_size = 65536;
        large_config.initial_pool_size = 128;
        large_config.cleanup_interval_ms = 10000;
        large_config.max_idle_time_ms = 30000;
        large_pool_ = std::make_shared<OptimizedMemoryPool>(large_config);
        large_pool_->init();
    }

public:
    static std::shared_ptr<OptimizedMemoryPoolManager> getInstance() {
        std::lock_guard<std::mutex> lock(instance_mutex_);
        if (!instance_) {
            instance_ = std::shared_ptr<OptimizedMemoryPoolManager>(new OptimizedMemoryPoolManager());
        }
        return instance_;
    }
    
    void* alloc(size_t size, MemoryPoolLevel level) {
        switch (level) {
            case MemoryPoolLevel::SMALL:
                return small_pool_->alloc(size);
            case MemoryPoolLevel::MEDIUM:
                return medium_pool_->alloc(size);
            case MemoryPoolLevel::LARGE:
                return large_pool_->alloc(size);
            case MemoryPoolLevel::HUGE:
                return ::operator new(size);
        }
        return nullptr;
    }
    
    void free(void* ptr, MemoryPoolLevel level) {
        switch (level) {
            case MemoryPoolLevel::SMALL:
                small_pool_->free(ptr);
                break;
            case MemoryPoolLevel::MEDIUM:
                medium_pool_->free(ptr);
                break;
            case MemoryPoolLevel::LARGE:
                large_pool_->free(ptr);
                break;
            case MemoryPoolLevel::HUGE:
                ::operator delete(ptr);
                break;
        }
    }
    
    void printAllStats() const {
        std::cout << "\n=== Small Pool (HashTable Engine) ===" << std::endl;
        small_pool_->printStats();
        
        std::cout << "\n=== Medium Pool (SkipList Engine) ===" << std::endl;
        medium_pool_->printStats();
        
        std::cout << "\n=== Large Pool (RBTree Engine) ===" << std::endl;
        large_pool_->printStats();
    }
    
    void shrinkAll() {
        small_pool_->shrink();
        medium_pool_->shrink();
        large_pool_->shrink();
    }
};

template<typename T>
class OptimizedPoolAllocator {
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
        using other = OptimizedPoolAllocator<U>;
    };
    
    OptimizedPoolAllocator() noexcept = default;
    
    template<typename U>
    OptimizedPoolAllocator(const OptimizedPoolAllocator<U>&) noexcept {}
    
    pointer allocate(size_type n) {
        auto pool = OptimizedMemoryPoolManager::getInstance();
        size_t size = n * sizeof(T);
        
        MemoryPoolLevel level;
        if (size <= 256) level = MemoryPoolLevel::SMALL;
        else if (size <= 4096) level = MemoryPoolLevel::MEDIUM;
        else if (size <= 65536) level = MemoryPoolLevel::LARGE;
        else level = MemoryPoolLevel::HUGE;
        
        void* ptr = pool->alloc(size, level);
        return static_cast<pointer>(ptr);
    }
    
    void deallocate(pointer p, size_type n) {
        auto pool = OptimizedMemoryPoolManager::getInstance();
        size_t size = n * sizeof(T);
        
        MemoryPoolLevel level;
        if (size <= 256) level = MemoryPoolLevel::SMALL;
        else if (size <= 4096) level = MemoryPoolLevel::MEDIUM;
        else if (size <= 65536) level = MemoryPoolLevel::LARGE;
        else level = MemoryPoolLevel::HUGE;
        
        pool->free(p, level);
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

}

#endif
