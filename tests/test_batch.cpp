#include "./../include/kvstore_engine.h"
#include <iostream>

int main() {
    std::cout << "Creating SkipListEngine..." << std::endl;
    
    EngineConfig config;
    config.type = EngineType::SKIPLIST;
    auto engine = EngineManager::getInstance().createEngine(EngineType::SKIPLIST, config);
    
    if (!engine) {
        std::cerr << "Failed to create engine!" << std::endl;
        return 1;
    }
    
    std::cout << "Engine created: " << engine->getName() << std::endl;
    std::cout << "Engine size: " << engine->size() << std::endl;
    
    // 测试批量插入
    std::vector<std::pair<std::string, std::string>> data = {
        {"batch1", "value1"},
        {"batch2", "value2"},
        {"batch3", "value3"}
    };
    
    std::cout << "Batch putting..." << std::endl;
    OperationResult result = engine->batchPut(data);
    std::cout << "Batch put result: success=" << result.success << ", message=" << result.message << std::endl;
    
    std::cout << "Engine size after batch put: " << engine->size() << std::endl;
    
    // 检查每个键是否存在
    for (const auto& pair : data) {
        bool exists = engine->exists(pair.first);
        std::cout << "Key '" << pair.first << "' exists: " << exists << std::endl;
        
        std::string value;
        OperationResult get_result = engine->get(pair.first, value);
        std::cout << "Get '" << pair.first << "' result: success=" << get_result.success << ", value=" << value << std::endl;
    }
    
    return 0;
}
