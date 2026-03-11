#pragma once
#ifndef SKIPLIST_H
#define SKIPLIST_H
#include <random>
#include <string>
#include <vector>
#include <memory>
#include <mutex>
#include <shared_mutex>

constexpr int MAX_LEVEL = 16;
constexpr double P = 0.5;
// 跳表
// 跳表节点

struct SkipListNode {
    std::string key;
    std::string value;
    // 跳表节点的指针数组
    // forward[i] 表示该节点在第 i 层的下一个节点
    std::vector<std::shared_ptr<SkipListNode>> forward;
    SkipListNode(const std::string& k,const std::string& v,int level);
};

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
    bool sl_search(const std::string& key, std::string& value)const;
    bool sl_remove(const std::string& key);
    void sl_display() const;
    int sl_size() const;
    std::vector<std::pair<std::string, std::string>> sl_getAll() const;
    void sl_clear();
    
    // 友元类，允许引擎直接访问内部结构
    friend class SkipListEngine;

};

#endif //SKIPLIST_H
