#pragma once
#ifndef MEMORY_POOL_COMMON_H
#define MEMORY_POOL_COMMON_H

#include <cstddef>
#include <cstdlib>
#include <atomic>

namespace kvstore {

constexpr size_t CACHE_LINE_SIZE = 64;

template<typename T>
inline T align_up(T value, T alignment) {
    return (value + alignment - 1) & ~(alignment - 1);
}

inline void* aligned_alloc(size_t size, size_t alignment = CACHE_LINE_SIZE) {
    void* ptr = nullptr;
    if (posix_memalign(&ptr, alignment, size) != 0) {
        return nullptr;
    }
    return ptr;
}

inline void aligned_free(void* ptr) {
    if (ptr) {
        free(ptr);
    }
}

struct alignas(CACHE_LINE_SIZE) BlockHeader {
    size_t size;
    size_t size_class;
    std::atomic<BlockHeader*> next;
    
    BlockHeader(size_t s, size_t sc) 
        : size(s), size_class(sc), next(nullptr) {}
};

struct SizeClassStats {
    std::atomic<size_t> total_allocations{0};
    std::atomic<size_t> total_deallocations{0};
    std::atomic<size_t> current_blocks{0};
    std::atomic<size_t> free_blocks{0};
};

}

#endif
