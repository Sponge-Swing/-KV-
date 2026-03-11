#pragma once
#ifndef MEMORY_POOL_H
#define MEMORY_POOL_H

#include <vector>
#include <list>
#include <mutex>
#include <atomic>
#include <memory>
#include <cstddef>
#include <cstring>
#include <iostream>

namespace kvstore {

enum class MemoryPoolLevel {
    SMALL,      // 小块内存: 32B - 256B (HashTable 引擎)
    MEDIUM,     // 中块内存: 256B - 4096B (SkipList 引擎)
    LARGE,      // 大块内存: 4096B - 64KB (RBTree 引擎)
    HUGE        // 超大块内存: > 64KB (特殊场景)
};

struct MemoryBlock {
    void* data;
    size_t size;
    bool in_use;
    MemoryPoolLevel level;
    
    MemoryBlock(void* d, size_t s, MemoryPoolLevel l) 
        : data(d), size(s), in_use(false), level(l) {}
};

struct PoolStats {
    std::atomic<size_t> total_allocations{0};
    std::atomic<size_t> total_deallocations{0};
    std::atomic<size_t> current_memory_usage{0};
    std::atomic<size_t> peak_memory_usage{0};
    std::atomic<size_t> pool_hits{0};
    std::atomic<size_t> pool_misses{0};
};

struct MemoryPoolConfig {
    size_t small_block_size = 256;      // 小块大小
    size_t medium_block_size = 4096;    // 中块大小
    size_t large_block_size = 65536;    // 大块大小
    size_t initial_pool_size = 1024;    // 初始池大小（块数）
    size_t max_pool_size = 10000;       // 最大池大小
    size_t growth_factor = 2;           // 扩展因子
    bool enable_stats = true;           // 是否启用统计
};

class MemoryPool {
private:
    MemoryPoolConfig config_;
    PoolStats stats_;
    
    std::vector<std::list<MemoryBlock*>> free_blocks_;
    std::vector<std::list<MemoryBlock*>> used_blocks_;
    
    std::mutex small_mutex_;
    std::mutex medium_mutex_;
    std::mutex large_mutex_;
    std::mutex huge_mutex_;
    
    std::atomic<bool> initialized_{false};
    
    static constexpr size_t BLOCK_SIZES[] = {
        32, 64, 128, 256,           // SMALL
        512, 1024, 2048, 4096,      // MEDIUM
        8192, 16384, 32768, 65536,  // LARGE
        131072, 262144, 524288      // HUGE
    };
    
    static constexpr int NUM_SIZE_CLASSES = 15;
    
    int getSizeClassIndex(size_t size) {
        for (int i = 0; i < NUM_SIZE_CLASSES; ++i) {
            if (size <= BLOCK_SIZES[i]) {
                return i;
            }
        }
        return NUM_SIZE_CLASSES - 1;
    }
    
    MemoryPoolLevel getPoolLevel(size_t size) {
        if (size <= 256) return MemoryPoolLevel::SMALL;
        if (size <= 4096) return MemoryPoolLevel::MEDIUM;
        if (size <= 65536) return MemoryPoolLevel::LARGE;
        return MemoryPoolLevel::HUGE;
    }
    
    std::mutex& getMutexForLevel(MemoryPoolLevel level) {
        switch (level) {
            case MemoryPoolLevel::SMALL: return small_mutex_;
            case MemoryPoolLevel::MEDIUM: return medium_mutex_;
            case MemoryPoolLevel::LARGE: return large_mutex_;
            case MemoryPoolLevel::HUGE: return huge_mutex_;
        }
        return small_mutex_;
    }
    
    MemoryBlock* allocateNewBlock(size_t size, MemoryPoolLevel level) {
        void* memory = ::operator new(size);
        if (!memory) {
            return nullptr;
        }
        
        MemoryBlock* block = new MemoryBlock(memory, size, level);
        block->in_use = true;
        
        if (config_.enable_stats) {
            stats_.current_memory_usage += size;
            if (stats_.current_memory_usage > stats_.peak_memory_usage) {
                stats_.peak_memory_usage = stats_.current_memory_usage.load();
            }
        }
        
        return block;
    }
    
    void deallocateBlock(MemoryBlock* block) {
        if (!block) return;
        
        if (config_.enable_stats) {
            stats_.current_memory_usage -= block->size;
        }
        
        ::operator delete(block->data);
        delete block;
    }

public:
    MemoryPool(const MemoryPoolConfig& config = MemoryPoolConfig()) 
        : config_(config) {
        free_blocks_.resize(NUM_SIZE_CLASSES);
        used_blocks_.resize(NUM_SIZE_CLASSES);
    }
    
    ~MemoryPool() {
        destroy();
    }
    
    bool init() {
        if (initialized_) return true;
        
        for (int i = 0; i < NUM_SIZE_CLASSES; ++i) {
            size_t block_size = BLOCK_SIZES[i];
            MemoryPoolLevel level = getPoolLevel(block_size);
            
            for (size_t j = 0; j < config_.initial_pool_size / NUM_SIZE_CLASSES; ++j) {
                MemoryBlock* block = allocateNewBlock(block_size, level);
                if (block) {
                    free_blocks_[i].push_back(block);
                }
            }
        }
        
        initialized_ = true;
        return true;
    }
    
    void destroy() {
        if (!initialized_) return;
        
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
        
        initialized_ = false;
    }
    
    void* alloc(size_t size) {
        if (size == 0) return nullptr;
        
        int index = getSizeClassIndex(size);
        MemoryPoolLevel level = getPoolLevel(size);
        std::mutex& mutex = getMutexForLevel(level);
        
        std::lock_guard<std::mutex> lock(mutex);
        
        if (!free_blocks_[index].empty()) {
            MemoryBlock* block = free_blocks_[index].front();
            free_blocks_[index].pop_front();
            block->in_use = true;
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
        
        MemoryBlock* block = allocateNewBlock(BLOCK_SIZES[index], level);
        if (!block) return nullptr;
        
        used_blocks_[index].push_back(block);
        
        if (config_.enable_stats) {
            stats_.total_allocations++;
        }
        
        return block->data;
    }
    
    void free(void* ptr) {
        if (!ptr) return;
        
        for (int i = 0; i < NUM_SIZE_CLASSES; ++i) {
            std::mutex& mutex = getMutexForLevel(getPoolLevel(BLOCK_SIZES[i]));
            std::lock_guard<std::mutex> lock(mutex);
            
            for (auto it = used_blocks_[i].begin(); it != used_blocks_[i].end(); ++it) {
                if ((*it)->data == ptr) {
                    MemoryBlock* block = *it;
                    block->in_use = false;
                    used_blocks_[i].erase(it);
                    
                    size_t free_count = free_blocks_[i].size();
                    size_t max_free = config_.max_pool_size / NUM_SIZE_CLASSES;
                    
                    if (free_count < max_free) {
                        free_blocks_[i].push_back(block);
                    } else {
                        deallocateBlock(block);
                    }
                    
                    if (config_.enable_stats) {
                        stats_.total_deallocations++;
                    }
                    
                    return;
                }
            }
        }
    }
    
    void* realloc(void* ptr, size_t new_size) {
        if (!ptr) return alloc(new_size);
        if (new_size == 0) {
            free(ptr);
            return nullptr;
        }
        
        size_t old_size = 0;
        for (int i = 0; i < NUM_SIZE_CLASSES; ++i) {
            for (auto* block : used_blocks_[i]) {
                if (block->data == ptr) {
                    old_size = block->size;
                    break;
                }
            }
        }
        
        if (old_size >= new_size) {
            return ptr;
        }
        
        void* new_ptr = alloc(new_size);
        if (new_ptr) {
            std::memcpy(new_ptr, ptr, old_size);
            free(ptr);
        }
        
        return new_ptr;
    }
    
    void getStats(size_t& total_alloc, size_t& total_dealloc, 
                  size_t& current_usage, size_t& peak_usage,
                  size_t& hits, size_t& misses) const {
        total_alloc = stats_.total_allocations.load();
        total_dealloc = stats_.total_deallocations.load();
        current_usage = stats_.current_memory_usage.load();
        peak_usage = stats_.peak_memory_usage.load();
        hits = stats_.pool_hits.load();
        misses = stats_.pool_misses.load();
    }
    
    void printStats() const {
        std::cout << "=== Memory Pool Statistics ===" << std::endl;
        std::cout << "Total Allocations: " << stats_.total_allocations << std::endl;
        std::cout << "Total Deallocations: " << stats_.total_deallocations << std::endl;
        std::cout << "Current Memory Usage: " << stats_.current_memory_usage / 1024 << " KB" << std::endl;
        std::cout << "Peak Memory Usage: " << stats_.peak_memory_usage / 1024 << " KB" << std::endl;
        std::cout << "Pool Hits: " << stats_.pool_hits << std::endl;
        std::cout << "Pool Misses: " << stats_.pool_misses << std::endl;
        std::cout << "Hit Rate: " 
                  << (stats_.pool_hits + stats_.pool_misses > 0 
                      ? (double)stats_.pool_hits / (stats_.pool_hits + stats_.pool_misses) * 100 
                      : 0) 
                  << "%" << std::endl;
    }
    
    size_t getTotalFreeBlocks() const {
        size_t count = 0;
        for (int i = 0; i < NUM_SIZE_CLASSES; ++i) {
            count += free_blocks_[i].size();
        }
        return count;
    }
    
    size_t getTotalUsedBlocks() const {
        size_t count = 0;
        for (int i = 0; i < NUM_SIZE_CLASSES; ++i) {
            count += used_blocks_[i].size();
        }
        return count;
    }
};

class MemoryPoolManager {
private:
    std::shared_ptr<MemoryPool> small_pool_;   // HashTable 引擎专用
    std::shared_ptr<MemoryPool> medium_pool_;  // SkipList 引擎专用
    std::shared_ptr<MemoryPool> large_pool_;   // RBTree 引擎专用
    
    static std::shared_ptr<MemoryPoolManager> instance_;
    static std::once_flag init_flag_;
    
    MemoryPoolManager() {
        MemoryPoolConfig small_config;
        small_config.small_block_size = 256;
        small_config.initial_pool_size = 2048;
        small_pool_ = std::make_shared<MemoryPool>(small_config);
        small_pool_->init();
        
        MemoryPoolConfig medium_config;
        medium_config.medium_block_size = 4096;
        medium_config.initial_pool_size = 512;
        medium_pool_ = std::make_shared<MemoryPool>(medium_config);
        medium_pool_->init();
        
        MemoryPoolConfig large_config;
        large_config.large_block_size = 65536;
        large_config.initial_pool_size = 128;
        large_pool_ = std::make_shared<MemoryPool>(large_config);
        large_pool_->init();
    }

public:
    static std::shared_ptr<MemoryPoolManager> getInstance() {
        std::call_once(init_flag_, []() {
            instance_ = std::shared_ptr<MemoryPoolManager>(new MemoryPoolManager());
        });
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
                return large_pool_->alloc(size);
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
            case MemoryPoolLevel::HUGE:
                large_pool_->free(ptr);
                break;
        }
    }
    
    std::shared_ptr<MemoryPool> getPool(MemoryPoolLevel level) {
        switch (level) {
            case MemoryPoolLevel::SMALL: return small_pool_;
            case MemoryPoolLevel::MEDIUM: return medium_pool_;
            case MemoryPoolLevel::LARGE:
            case MemoryPoolLevel::HUGE: return large_pool_;
        }
        return nullptr;
    }
    
    void printAllStats() const {
        std::cout << "\n=== Small Pool (HashTable Engine) ===" << std::endl;
        small_pool_->printStats();
        
        std::cout << "\n=== Medium Pool (SkipList Engine) ===" << std::endl;
        medium_pool_->printStats();
        
        std::cout << "\n=== Large Pool (RBTree Engine) ===" << std::endl;
        large_pool_->printStats();
    }
};

std::shared_ptr<MemoryPoolManager> MemoryPoolManager::instance_ = nullptr;
std::once_flag MemoryPoolManager::init_flag_;

template<typename T>
class PoolAllocator {
public:
    using value_type = T;
    using pointer = T*;
    using const_pointer = const T*;
    using reference = T&;
    using const_reference = const T&;
    using size_type = std::size_t;
    using difference_type = std::ptrdiff_t;
    
    template<typename U>
    struct rebind {
        using other = PoolAllocator<U>;
    };
    
    PoolAllocator() : pool_(MemoryPoolManager::getInstance()) {}
    
    template<typename U>
    PoolAllocator(const PoolAllocator<U>&) : pool_(MemoryPoolManager::getInstance()) {}
    
    pointer allocate(size_type n, const void* = nullptr) {
        size_t size = n * sizeof(T);
        MemoryPoolLevel level;
        
        if (size <= 256) level = MemoryPoolLevel::SMALL;
        else if (size <= 4096) level = MemoryPoolLevel::MEDIUM;
        else level = MemoryPoolLevel::LARGE;
        
        void* ptr = pool_->alloc(size, level);
        if (!ptr) throw std::bad_alloc();
        return static_cast<pointer>(ptr);
    }
    
    void deallocate(pointer p, size_type n) {
        size_t size = n * sizeof(T);
        MemoryPoolLevel level;
        
        if (size <= 256) level = MemoryPoolLevel::SMALL;
        else if (size <= 4096) level = MemoryPoolLevel::MEDIUM;
        else level = MemoryPoolLevel::LARGE;
        
        pool_->free(p, level);
    }
    
    template<typename U, typename... Args>
    void construct(U* p, Args&&... args) {
        new(p) U(std::forward<Args>(args)...);
    }
    
    template<typename U>
    void destroy(U* p) {
        p->~U();
    }
    
private:
    std::shared_ptr<MemoryPoolManager> pool_;
};

template<typename T, typename U>
bool operator==(const PoolAllocator<T>&, const PoolAllocator<U>&) {
    return true;
}

template<typename T, typename U>
bool operator!=(const PoolAllocator<T>& a, const PoolAllocator<U>& b) {
    return !(a == b);
}

}

#endif
