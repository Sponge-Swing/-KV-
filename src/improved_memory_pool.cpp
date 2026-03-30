#include "../include/improved_memory_pool.h"

namespace kvstore {

constexpr size_t ImprovedMemoryPool::BLOCK_SIZES[];

std::shared_ptr<ImprovedMemoryPoolManager> ImprovedMemoryPoolManager::instance_ = nullptr;
std::mutex ImprovedMemoryPoolManager::instance_mutex_;

}
