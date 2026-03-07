#include "./../include/skiplist.h"
#include <iostream>

int main() {
    std::cout << "Creating SkipList..." << std::endl;
    
    SkipList skip_list;
    
    std::cout << "Inserting key1..." << std::endl;
    skip_list.sl_insert("key1", "value1");
    
    std::cout << "Displaying list:" << std::endl;
    skip_list.sl_display();
    
    std::cout << "Searching key1..." << std::endl;
    std::string value;
    bool found = skip_list.sl_search("key1", value);
    std::cout << "Found: " << found << ", value: '" << value << "'" << std::endl;
    
    return 0;
}
