#include "../include/rbtree.h"
#include "../include/aof.h"
#include <iostream>

// 定义宏来控制AOF功能
#define AOF_DISABLED 0

int main() {
    // 测试红黑树
    RBTree tree;
    
    // 插入测试
    tree.rb_insert("key1", "value1");
    tree.rb_insert("key2", "value2");
    tree.rb_insert("key3", "value3");
    
    // 查找测试
    std::string value;
    if (tree.rb_search("key1", value)) {
        std::cout << "Found key1: " << value << std::endl;
    }
    
    // 删除测试
    if (tree.rb_remove("key2")) {
        std::cout << "Removed key2" << std::endl;
    }
    
    // 检查是否平衡
    if (tree.isBalance()) {
        std::cout << "Tree is balanced" << std::endl;
    }
    
    // 测试AOF（条件编译）
#ifndef AOF_DISABLED
    AOFManager aof_manager("./data/aof.log");
    aof_manager.append_command("SET key1 value1");
    aof_manager.append_command("SET key2 value2");
    aof_manager.flush();
#else
    std::cout << "AOF functionality is disabled for testing" << std::endl;
#endif
    
    std::cout << "Kvstore initialized successfully!" << std::endl;
    return 0;
}