#include "./../include/skiplist.h"
#include <iostream>

int main() {
    std::cout << "Creating SkipList..." << std::endl;
    
    SkipList skip_list;
    
    std::cout << "Size before insert: " << skip_list.sl_size() << std::endl;
    
    // 批量插入
    std::cout << "Inserting batch1..." << std::endl;
    skip_list.sl_insert("batch1", "value1");
    std::cout << "Size after batch1: " << skip_list.sl_size() << std::endl;
    skip_list.sl_display();
    
    std::cout << "Inserting batch2..." << std::endl;
    skip_list.sl_insert("batch2", "value2");
    std::cout << "Size after batch2: " << skip_list.sl_size() << std::endl;
    skip_list.sl_display();
    
    std::cout << "Inserting batch3..." << std::endl;
    skip_list.sl_insert("batch3", "value3");
    std::cout << "Size after batch3: " << skip_list.sl_size() << std::endl;
    skip_list.sl_display();
    
    // 搜索每个键
    std::cout << "Searching batch1..." << std::endl;
    std::string value;
    bool found = skip_list.sl_search("batch1", value);
    std::cout << "Found: " << found << ", value: '" << value << "'" << std::endl;
    
    std::cout << "Searching batch2..." << std::endl;
    found = skip_list.sl_search("batch2", value);
    std::cout << "Found: " << found << ", value: '" << value << "'" << std::endl;
    
    std::cout << "Searching batch3..." << std::endl;
    found = skip_list.sl_search("batch3", value);
    std::cout << "Found: " << found << ", value: '" << value << "'" << std::endl;
    
    return 0;
}
