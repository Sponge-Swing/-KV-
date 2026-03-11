#pragma once
#ifndef SKIPLIST_H
#define SKIPLIST_H

#define USE_MEMORY_POOL_IN_SKIPLIST 1

#if USE_MEMORY_POOL_IN_SKIPLIST
#include "memory_pool.h"
#endif

#include <random>
#include <string>
#include <vector>
#include <memory>
#include <mutex>
#include <shared_mutex>

constexpr int MAX_LEVEL = 16;
constexpr double P = 0.5;

#if USE_MEMORY_POOL_IN_SKIPLIST
struct SkipListNode {
    using PoolString = std::basic_string<char, std::char_traits<char>, kvstore::PoolAllocator<char>>;
    PoolString key;
    PoolString value;
    std::vector<std::shared_ptr<SkipListNode>> forward;
    
    SkipListNode(const std::string& k, const std::string& v, int level);
};
#else
struct SkipListNode {
    std::string key;
    std::string value;
    std::vector<std::shared_ptr<SkipListNode>> forward;
    
    SkipListNode(const std::string& k, const std::string& v, int level);
};
#endif

class SkipList {
private:
    std::shared_ptr<SkipListNode> head_;
    int max_level_;
    int element_count_;
    mutable std::mutex mutex_;
    mutable std::shared_mutex rw_mutex_;
    std::mt19937 rng_;
    
    int randomLevel();
    
public:
    SkipList();
    ~SkipList() = default;

    bool sl_insert(const std::string& key, const std::string& value);
    bool sl_search(const std::string& key, std::string& value) const;
    bool sl_remove(const std::string& key);
    void sl_display() const;
    int sl_size() const;
    std::vector<std::pair<std::string, std::string>> sl_getAll() const;
    void sl_clear();
    
    friend class SkipListEngine;
};

#endif
