#pragma once
#ifndef RBTREE_H
#define RBTREE_H

#define USE_MEMORY_POOL_IN_RBTREE 1

#if USE_MEMORY_POOL_IN_RBTREE
#include "memory_pool.h"
#endif

#include <string>
#include <stdint.h>
#include <vector>
#include <shared_mutex>

#if USE_MEMORY_POOL_IN_RBTREE
struct RBNode {
    using PoolString = std::basic_string<char, std::char_traits<char>, kvstore::PoolAllocator<char>>;
    PoolString key;
    PoolString value;
    bool is_deleted = false;
    uint64_t expire_time = 0;

    enum Color { RED, BLACK };
    Color _color;
    RBNode* _left;
    RBNode* _right;
    RBNode* _parent;

    RBNode(const std::string& k, const std::string& v);
};
#else
struct RBNode {
    std::string key;
    std::string value;
    bool is_deleted = false;
    uint64_t expire_time = 0;

    enum Color { RED, BLACK };
    Color _color;
    RBNode* _left;
    RBNode* _right;
    RBNode* _parent;

    RBNode(const std::string& k, const std::string& v);
};
#endif

class RBTree {
    typedef RBNode Node;
    
public:
    RBTree() {}
    RBTree(const RBTree& t) {
        _root = copy(t._root);
    }
    
    RBTree& operator=(RBTree t) {
        std::swap(_root, t._root);
        return *this;
    }
    
    ~RBTree() {
        Destory(_root);
    }

    Node* copy(Node* root);
    void Destory(Node* root);
    
    bool rb_insert(const std::string& key, const std::string& value);
    bool rb_search(const std::string& key, std::string& value);
    
    void _InOrder(Node* root);
    int _Height(Node* root);
    int _size(Node* root) const;
    
    bool isBalance();
    bool RBCheck(Node* root, int blackNum, const int refNum);
    
    void RotateL(Node* parent);
    void RotateR(Node* parent);
    
    bool rb_remove(const std::string& key);
    
    int size() const { return _size(_root); }
    
    void getAll(std::vector<std::pair<std::string, std::string>>& result) const;
    void getAllHelper(Node* root, std::vector<std::pair<std::string, std::string>>& result) const;
    
    void rangeGet(const std::string& startKey, const std::string& endKey, 
                  std::vector<std::pair<std::string, std::string>>& result) const;
    void rangeGetHelper(Node* root, const std::string& startKey, const std::string& endKey,
                        std::vector<std::pair<std::string, std::string>>& result) const;
    
    void clear();

private:
    Node* _root = nullptr;
    
    Node* findMin(Node* node);
    Node* findMax(Node* node);
    void transplant(Node* u, Node* v);
    void fixDelete(Node* x);
};

#endif
