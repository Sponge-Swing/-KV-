#pragma once
#include <cstddef>
#ifndef RBTREE_H
#define RBTREE_H
// TODO:SSO自定义节点

#include <string>
#include <stdint.h>
#include <vector>
#include <shared_mutex>

struct RBNode {
    std::string key;
    std::string value;
    // 软删除标记
    bool is_deleted = false;
    // 过期时间
    uint64_t expire_time = 0;

    enum Color { RED, BLACK };
    Color _color;
    RBNode* _left;
    RBNode* _right;
    RBNode* _parent;

    RBNode(const std::string& k, const std::string& v) 
    : key(k), value(v), _left(nullptr), _right(nullptr), _parent(nullptr), _color(RED)
    {}
};
class RBTree {
    typedef RBNode Node;
public:
    // 默认构造
    RBTree(){}
    // 拷贝构造
    RBTree(const RBTree& t) {
        _root =  copy(t._root);
    }
    // 赋值重载
    RBTree& operator = (RBTree t){
        std::swap(_root, t._root);
        return *this;
    }
    ~RBTree() {
        Destory(_root);
    }
    // 递归拷贝辅助函数
    Node* copy(Node* root);
    // 递归销毁辅助函数
    void Destory(Node* root);
    // 插入节点
    bool rb_insert(const std::string& key, const std::string& value);
    // 查找
    bool rb_search(const std::string& key, std::string& value);
    // 中序遍历，验证红黑树的有序性
    void _InOrder(Node* root);
    // 高度
    int _Height(Node* root);
    // 节点数
    int _size(Node* root) const;
    // 平衡校验
    bool isBalance();
    bool RBCheck(Node* root, int blackNum,  const int refNum);
    // 旋转
    void RotateL(Node* parent);
    void RotateR(Node* parent);
    // 删除操作
    bool rb_remove(const std::string& key);
    // 获取节点数（公共接口）
    int size() const { return _size(_root); }
    // 获取所有数据（用于范围查询、topN、事务备份）
    void getAll(std::vector<std::pair<std::string, std::string>>& result) const;
    void getAllHelper(Node* root, std::vector<std::pair<std::string, std::string>>& result) const;
    // 范围查询
    void rangeGet(const std::string& startKey, const std::string& endKey, 
                  std::vector<std::pair<std::string, std::string>>& result) const;
    void rangeGetHelper(Node* root, const std::string& startKey, const std::string& endKey,
                        std::vector<std::pair<std::string, std::string>>& result) const;
    void clear();
private:
    Node* _root = nullptr;
    // 辅助函数
    Node* findMin(Node* node);
    Node* findMax(Node* node);
    void transplant(Node* u, Node* v);
    void fixDelete(Node* x);
};
#endif