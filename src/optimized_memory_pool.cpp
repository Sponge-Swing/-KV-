#include "../include/optimized_memory_pool.h"

namespace kvstore {

constexpr size_t OptimizedMemoryPool::BLOCK_SIZES[];

std::shared_ptr<OptimizedMemoryPoolManager> OptimizedMemoryPoolManager::instance_ = nullptr;
std::mutex OptimizedMemoryPoolManager::instance_mutex_;

}
