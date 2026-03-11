#include "./../include/myhash.h"
#include "./../include/memory_pool.h"
#include <endian.h>
#include <iostream>
#include <mutex>
#include <stdlib.h>
#include <utility>

MyHash::MyHash()
    : capacity_(1000000), element_count_(0) {
#if USE_MEMORY_POOL_IN_HASH
    auto pool = kvstore::MemoryPoolManager::getInstance();
    kvstore::PoolAllocator<PoolList> alloc;
    for (int i = 0; i < capacity_; ++i) {
        table.push_back(PoolList(alloc));
    }
#else
    table.resize(capacity_);
#endif
}

unsigned int murMurHash(const void *key, int len) {
    const unsigned int m = 0x5bd1e995;
    const int r = 24;
    const int seed = 97;
    unsigned int h = seed ^ len;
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
    switch (len) {
    case 3:
        h ^= data[2] << 16;
    case 2:
        h ^= data[1] << 8;
    case 1:
        h ^= data[0];
        h *= m;
    };
    h ^= h >> 13;
    h *= m;
    h ^= h >> 15;
    return h;
}

int MyHash::hash(const std::string& key) {
    unsigned int hash = murMurHash(key.c_str(), key.length());
    return static_cast<int>(hash % capacity_);
}

bool MyHash::hs_insert(const std::string& key, const std::string& value) {
    int index = MyHash::hash(key);
    auto& list = table[index];
    
    for (auto& pair : list) {
        if (std::string(pair.first) == key) {
            pair.second = PoolString(value.begin(), value.end());
            return true;
        }
    }
    
#if USE_MEMORY_POOL_IN_HASH
    PoolString pool_key(key.begin(), key.end());
    PoolString pool_value(value.begin(), value.end());
    list.push_back(std::make_pair(pool_key, pool_value));
#else
    list.push_back(std::make_pair(key, value));
#endif
    
    element_count_++;
    return true;
}

bool MyHash::hs_remove(const std::string& key) {
    int index = MyHash::hash(key);
    auto& list = table[index];
    
    for (auto it = list.begin(); it != list.end(); ++it) {
        if (std::string(it->first) == key) {
            list.erase(it);
            element_count_--;
            return true;
        }
    }
    return false;
}

bool MyHash::hs_search(const std::string &key, std::string &value) {
    int index = MyHash::hash(key);
    auto& list = table[index];
    
    for (const auto& pair : list) {
        if (std::string(pair.first) == key) {
            value = std::string(pair.second.begin(), pair.second.end());
            return true;
        }
    }
    return false;
}

bool MyHash::hs_display() const {
    for (int i = 0; i < capacity_; ++i) {
        const auto& list = table[i];
        if (!list.empty()) {
            std::cout << "Bucket " << i << ": ";
            for (const auto& pair : list) {
                std::cout << "[" << std::string(pair.first) << ": " 
                          << std::string(pair.second) << "] ";
            }
            std::cout << std::endl;
        }
    }
    return true;
}

std::vector<std::pair<std::string, std::string>> MyHash::hs_getall() const {
    std::vector<std::pair<std::string, std::string>> result;
    for (int i = 0; i < capacity_; ++i) {
        const auto& list = table[i];
        for (const auto& pair : list) {
            result.push_back(std::make_pair(
                std::string(pair.first.begin(), pair.first.end()),
                std::string(pair.second.begin(), pair.second.end())
            ));
        }
    }
    return result;
}

int MyHash::hs_size() const {
    return element_count_;
}

void MyHash::hs_clear() {
    for (int i = 0; i < capacity_; ++i) {
        table[i].clear();
    }
    element_count_ = 0;
}
