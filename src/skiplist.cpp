#include "./../include/skiplist.h"
#include <asm-generic/errno.h>
#include <iostream>
#include <memory>
#include <mutex>
#include <random>
#include <vector>

SkipListNode::SkipListNode(const std::string& key, const std::string& value, int level)
    : key(key), value(value), forward(level+1, nullptr ){}

SkipList::SkipList()
    : max_level_(0), element_count_(0), rng_(std::random_device{}()) {
        head_ = std::make_shared<SkipListNode>("", "", MAX_LEVEL);
    }


int SkipList::randomLevel() {
    int level = 0;
    std::uniform_real_distribution<double> dist(0.0, 1.0);
    while (level < MAX_LEVEL-1 && dist(rng_) < P) {
        level++;
    }
    return level;
}

bool SkipList::sl_insert(const std::string& key, const std::string& value) {
    //std::lock_guard<std::mutex> lock(mutex_);
    //std::unique_lock<std::shared_mutex> rw_lock(rw_mutex_);
    std::vector<std::shared_ptr<SkipListNode>> update(MAX_LEVEL+1);
    auto current = head_;
    for (int i = max_level_; i >= 0; i--) {
        // 找到比key值大的上一个节点
        while (current->forward[i] != nullptr && current->forward[i]->key < key) {
            current = current->forward[i];
        }
        update[i] = current;
    }

    // 查找第0层的插入位置
    current = current->forward[0];
    if (current != nullptr && current->key == key) {
        // 更新值
        current->value = value;
        return true;
    }
    
    int random_level = randomLevel();
    // 当随机生成的层数大于当前最大层数时，更新最大层数和 update 数组
    if (random_level > max_level_) {
        for (int i = max_level_ + 1; i <= random_level; i++) {
            update[i] = head_;
        }
        max_level_ = random_level;
    }

    // 创建新节点
    auto new_node = std::make_shared<SkipListNode>(key, value, random_level);
    for (int i = 0; i <= random_level; i++) {
        new_node->forward[i] = update[i]->forward[i];
        update[i]->forward[i] = new_node;
    }
    element_count_++;
    return true;
}

bool SkipList::sl_search(const std::string& key, std::string& value) const{
    //std::lock_guard<std::mutex> lock(mutex_);
    //std::shared_lock<std::shared_mutex> rw_lock(rw_mutex_);
    // 自顶向下查找键值对
    auto current = head_;
    for (int i = max_level_; i >= 0 ; i--) {
        while (current->forward[i] != nullptr && current->forward[i]->key < key) {
            current = current->forward[i];
        }
    }
    current = current->forward[0];
    if (current != nullptr && current->key == key) {
        value = current->value;
        return true;
    }
    return false;
}

bool SkipList::sl_remove(const std::string& key) {
    //std::lock_guard<std::mutex> lock(mutex_);
    //std::unique_lock<std::shared_mutex> rw_lock(rw_mutex_);
    std::vector<std::shared_ptr<SkipListNode>> update(MAX_LEVEL+1);
    auto current = head_;
    for (int i = max_level_; i >= 0; i--) {
        while (current->forward[i] != nullptr && current->forward[i]->key < key) {
            current = current->forward[i];
        }
        update[i] = current;
    }

    current = current->forward[0];
    // 不存在目标键
    if (current == nullptr || current->key != key) {
        return false;
    }
    for (int i = 0; i <= max_level_; i++) {
        if (update[i]->forward[i] != current) {
            break;
        }
        update[i]->forward[i] = current->forward[i];
    }
    while (max_level_ > 0 && head_->forward[max_level_] == nullptr) {
        max_level_--;
    }
    element_count_--;
    return true;
}

void SkipList::sl_display() const {
    //std::lock_guard<std::mutex> lock(mutex_);
    //std::shared_lock<std::shared_mutex> rw_lock(rw_mutex_);
    for (int i = 0; i <= max_level_; i++) {
        std::cout << "LEVLE " << i << ": ";
        auto node = head_->forward[i];
        while (node != nullptr) {
            std::cout << node->key << ":" << node->value << " ";
            node = node->forward[i];
        }
        std::cout << std::endl;
    }
}

int SkipList::sl_size() const {
    return element_count_;
}

std::vector<std::pair<std::string, std::string>> SkipList::sl_getAll() const {
    //std::lock_guard<std::mutex> lock(mutex_);
    //std::shared_lock<std::shared_mutex> rw_lock(rw_mutex_);
    std::vector<std::pair<std::string, std::string>> result;
    auto node = head_->forward[0];
    while (node != nullptr) {
        result.emplace_back(node->key, node->value);
        node = node->forward[0];
    }
    return result;
}

void SkipList::sl_clear() {
    //std::lock_guard<std::mutex> lock(mutex_);
    //std::unique_lock<std::shared_mutex> rw_lock(rw_mutex_);
    // 重置头节点的所有层指针
    for (int i = 0; i <= max_level_; i++) {
        head_->forward[i] = nullptr;
    }
    max_level_ = 0;
    element_count_ = 0;
}
