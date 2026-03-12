#pragma once
#ifndef MYHASH_H
#define MYHASH_H

#define USE_MEMORY_POOL_IN_HASH 1

#if USE_MEMORY_POOL_IN_HASH
#include "memory_pool.h"
#endif

#include <cstdint>
#include <list>
#include <string>
#include <vector>
#include <mutex>
#include <shared_mutex>
// 小于等于n的最大质数
int max_prime(int n);

class MyHash {
private:
#if USE_MEMORY_POOL_IN_HASH
    using PoolString = std::basic_string<char, std::char_traits<char>, kvstore::PoolAllocator<char>>;
    using PoolPair = std::pair<PoolString, PoolString>;
    using PoolList = std::list<PoolPair, kvstore::PoolAllocator<PoolPair>>;
    using PoolVector = std::vector<PoolList, kvstore::PoolAllocator<PoolList>>;
    PoolVector table;
#else
    std::vector<std::list<std::pair<std::string, std::string>>> table;
#endif
    
    int capacity_;
    mutable std::mutex mutex_;
    mutable std::shared_mutex rw_mutex_;
    int element_count_;

public:
    MyHash();
    ~MyHash() = default;
    
    int hash(const std::string& key);
    
    bool hs_insert(const std::string& key, const std::string& value);
    bool hs_remove(const std::string& key);
    bool hs_search(const std::string& key, std::string& value);
    bool hs_display() const;
    std::vector<std::pair<std::string, std::string>> hs_getall() const;
    int hs_size() const;
    void hs_clear();
};

#endif
