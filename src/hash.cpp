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
unsigned int murMurHash(const void *key, int len) {
    
    const unsigned int m = 0x5bd1e995;
    const int r = 24;
    const int seed = 97;
    unsigned int h = seed ^ len;
    // Mix 4 bytes at a time into the hash
    const unsigned char *data = (const unsigned char *)key;
    while (len >= 4) {
        unsigned int k = *(unsigned int *)data;
        k *= m;
        k ^= k >> r;
        k *= m;
        h *= m;
        h ^= k;
        data += 4;
        len -= 4;
    }
    // Handle the last few bytes of the input array
    switch (len) {
    case 3:
        h ^= data[2] << 16;
    case 2:
        h ^= data[1] << 8;
    case 1:
        h ^= data[0];
        h *= m;
    };
    // Do a few final mixes of the hash to ensure the last few
    // bytes are well-incorporated.
    h ^= h >> 13;
    h *= m;
    h ^= h >> 15;
    return h;
}
int MyHash::hash(const std::string& key) {
    // 使用简单的字符串哈希算法
//    size_t hash = 0;
//    for (char c : key) {
//        hash = hash * 31 + static_cast<size_t>(c);
//    }
//    return static_cast<int>(hash % capacity_);
    // 使用 murMurHash
    unsigned int hash = murMurHash(key.c_str(), key.length());
    return static_cast<int>(hash % capacity_);
}

bool MyHash::hs_insert(const std::string& key, const std::string& value) {
    //std::lock_guard<std::mutex> lock(mutex_);
    int index = MyHash::hash(key);
    auto& list = table[index];
    // 检查key是否存在
    //std::unique_lock<std::shared_mutex> rw_lock(rw_mutex_);
    for (auto& pair : list) {
        if (pair.first == key) {
            // 覆盖旧值
            pair.second = value;
            return true;
        }
    }
    
    table[index].push_back(std::make_pair(key, value));
    if (table[index].back() == std::make_pair(key, value)) {
        element_count_++;
        return true;
    }
    return false;
}

bool MyHash::hs_remove(const std::string& key) {
    //std::lock_guard<std::mutex> lock(mutex_);
    int index = MyHash::hash(key);
    auto& list = table[index];
    //std::unique_lock<std::shared_mutex> rw_lock(rw_mutex_);
    for (auto it = list.begin(); it != list.end(); ++it) {
        if (it->first == key) {
            list.erase(it);
            element_count_--;
            return true;
        }
    }
    return false;
}

bool MyHash::hs_search(const std::string &key, std::string &value) {
    //std::lock_guard<std::mutex> lock(mutex_);
    int index  = MyHash::hash(key);
    //std::shared_lock<std::shared_mutex> rw_lock(rw_mutex_);
    auto& list = table[index];
    for (auto it = list.begin(); it != list.end(); ++it) {
        if (it->first == key) {
            value = it->second;
            return true;
        }
    }
    return false;
}

bool MyHash::hs_display() const {
    //std::lock_guard<std::mutex> lock(mutex_);
    //std::shared_lock<std::shared_mutex> rw_lock(rw_mutex_);
    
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

std::vector<std::pair<std::string, std::string>> MyHash::hs_getall() const {
    //std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::pair<std::string, std::string>> result;
    //std::shared_lock<std::shared_mutex> rw_lock(rw_mutex_);
    for (const auto& list : table) {
        for (const auto& pair : list) {
            result.push_back(pair);
        }
    }
    return result;
}

int MyHash::hs_size() const{
    return element_count_;
}

void MyHash::hs_clear() {
    //std::lock_guard<std::mutex> lock(mutex_);
    //std::unique_lock<std::shared_mutex> rw_lock(rw_mutex_);
    for (auto& list : table) {
        list.clear();
    }
    element_count_ = 0;
}
