#include "./../include/myhash.h"
#include <endian.h>
#include <iostream>
#include <mutex>
#include <stdlib.h>
#include <utility>

MyHash::MyHash()
    : capacity_(1000000) ,element_count_(0){
        table.resize(capacity_);
    }
int MyHash::hash(const std::string& key) {
    int k = std::stoi(key);
    return k % capacity_;
}
bool MyHash::hs_insert(const std::string& key, const std::string& value) {
    std::lock_guard<std::mutex> lock(mutex_);
    int index = MyHash::hash(key);
    table[index].push_back(std::make_pair(key, value));
    if (table[index].back() == std::make_pair(key, value)) {
        element_count_++;
        return true;
    }
    return false;
}
bool MyHash::hs_remove(const std::string& key, const std::string& value) {
    std::lock_guard<std::mutex> lock(mutex_);
    int index = MyHash::hash(key);
    auto& list = table[index];
    for (auto it = list.begin(); it != list.end(); ++it) {
        if (*it == std::make_pair(key, value)) {
            list.erase(it);
            element_count_--;
            return true;
        }
    }
    return false;
}

bool MyHash::hs_search(const std::string &key, const std::string &value) {
    std::lock_guard<std::mutex> lock(mutex_);
    int index  = MyHash::hash(key);
    auto& list = table[index];
    for (auto it = list.begin(); it != list.end(); ++it) {
        if (*it == std::make_pair(key, value)) {
            return true;
        }
    }
    return false;
}

bool MyHash::hs_display() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    // 遍历哈希表的每个桶
    for (size_t i = 0; i < table.size(); ++i) {
        // 如果桶不为空，则打印桶中的元素
        if (!table[i].empty()) {
            std::cout << "Bucket " << i << ": ";
            for (const auto& pair : table[i]) {
                std::cout << "(" << pair.first << ", " << pair.second << ") " << std::endl;
            }
        }
    }
    return true;
}

int MyHash::hs_size() const{
    return element_count_;
}
