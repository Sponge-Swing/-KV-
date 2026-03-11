#include "./../include/memory_pool.h"

namespace kvstore {

std::shared_ptr<MemoryPoolManager> MemoryPoolManager::instance_ = nullptr;
std::once_flag MemoryPoolManager::init_flag_;

}
