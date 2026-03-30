#include "../include/high_performance_memory_pool.h"

namespace kvstore {

constexpr size_t HighPerformanceMemoryPool::BLOCK_SIZES[];

thread_local ThreadLocalCache HighPerformanceMemoryPool::tls_cache_;

std::shared_ptr<HPMemoryPoolManager> HPMemoryPoolManager::instance_ = nullptr;
std::mutex HPMemoryPoolManager::instance_mutex_;

}
