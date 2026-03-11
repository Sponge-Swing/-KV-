#include "./../include/skiplist.h"
#include "./../include/memory_pool.h"
#include <asm-generic/errno.h>
#include <iostream>
#include <memory>
#include <mutex>
#include <random>
#include <vector>

#if USE_MEMORY_POOL_IN_SKIPLIST
SkipListNode::SkipListNode(const std::string& key, const std::string& value, int level)
    : key(key.begin(), key.end()), value(value.begin(), value.end()), forward(level+1, nullptr) {}
#else
SkipListNode::SkipListNode(const std::string& key, const std::string& value, int level)
    : key(key), value(value), forward(level+1, nullptr) {}
#endif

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
    std::vector<std::shared_ptr<SkipListNode>> update(MAX_LEVEL+1);
    auto current = head_;
    
    for (int i = max_level_; i >= 0; i--) {
#if USE_MEMORY_POOL_IN_SKIPLIST
        while (current->forward[i] != nullptr && std::string(current->forward[i]->key) < key) {
#else
        while (current->forward[i] != nullptr && current->forward[i]->key < key) {
#endif
            current = current->forward[i];
        }
        update[i] = current;
    }

    current = current->forward[0];
    
#if USE_MEMORY_POOL_IN_SKIPLIST
    if (current != nullptr && std::string(current->key) == key) {
        current->value = SkipListNode::PoolString(value.begin(), value.end());
#else
    if (current != nullptr && current->key == key) {
        current->value = value;
#endif
        return true;
    }
    
    int random_level = randomLevel();
    if (random_level > max_level_) {
        for (int i = max_level_ + 1; i <= random_level; i++) {
            update[i] = head_;
        }
        max_level_ = random_level;
    }

    auto new_node = std::make_shared<SkipListNode>(key, value, random_level);
    for (int i = 0; i <= random_level; i++) {
        new_node->forward[i] = update[i]->forward[i];
        update[i]->forward[i] = new_node;
    }
    element_count_++;
    return true;
}

bool SkipList::sl_search(const std::string& key, std::string& value) const {
    auto current = head_;
    for (int i = max_level_; i >= 0; i--) {
#if USE_MEMORY_POOL_IN_SKIPLIST
        while (current->forward[i] != nullptr && std::string(current->forward[i]->key) < key) {
#else
        while (current->forward[i] != nullptr && current->forward[i]->key < key) {
#endif
            current = current->forward[i];
        }
    }
    
    current = current->forward[0];
#if USE_MEMORY_POOL_IN_SKIPLIST
    if (current != nullptr && std::string(current->key) == key) {
        value = std::string(current->value.begin(), current->value.end());
#else
    if (current != nullptr && current->key == key) {
        value = current->value;
#endif
        return true;
    }
    return false;
}

bool SkipList::sl_remove(const std::string& key) {
    std::vector<std::shared_ptr<SkipListNode>> update(MAX_LEVEL+1);
    auto current = head_;
    
    for (int i = max_level_; i >= 0; i--) {
#if USE_MEMORY_POOL_IN_SKIPLIST
        while (current->forward[i] != nullptr && std::string(current->forward[i]->key) < key) {
#else
        while (current->forward[i] != nullptr && current->forward[i]->key < key) {
#endif
            current = current->forward[i];
        }
        update[i] = current;
    }

    current = current->forward[0];
    
#if USE_MEMORY_POOL_IN_SKIPLIST
    if (current == nullptr || std::string(current->key) != key) {
#else
    if (current == nullptr || current->key != key) {
#endif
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
    for (int i = 0; i <= max_level_; i++) {
        std::cout << "LEVEL " << i << ": ";
        auto node = head_->forward[i];
        while (node != nullptr) {
#if USE_MEMORY_POOL_IN_SKIPLIST
            std::cout << std::string(node->key) << ":" << std::string(node->value) << " ";
#else
            std::cout << node->key << ":" << node->value << " ";
#endif
            node = node->forward[i];
        }
        std::cout << std::endl;
    }
}

int SkipList::sl_size() const {
    return element_count_;
}

std::vector<std::pair<std::string, std::string>> SkipList::sl_getAll() const {
    std::vector<std::pair<std::string, std::string>> result;
    auto node = head_->forward[0];
    while (node != nullptr) {
#if USE_MEMORY_POOL_IN_SKIPLIST
        result.emplace_back(std::string(node->key.begin(), node->key.end()),
                           std::string(node->value.begin(), node->value.end()));
#else
        result.emplace_back(node->key, node->value);
#endif
        node = node->forward[0];
    }
    return result;
}

void SkipList::sl_clear() {
    for (int i = 0; i <= max_level_; i++) {
        head_->forward[i] = nullptr;
    }
    max_level_ = 0;
    element_count_ = 0;
}
