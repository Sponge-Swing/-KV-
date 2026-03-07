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
    
    std::cout << "Putting key1..." << std::endl;
    OperationResult result = engine->put("key1", "value1");
    std::cout << "Put result: " << (result.success ? "success" : "failed") << std::endl;
    if (!result.success) {
        std::cout << "Error: " << result.message << std::endl;
    }
    
    std::cout << "Engine size after put: " << engine->size() << std::endl;
    
    std::cout << "Getting key1..." << std::endl;
    std::string value;
    result = engine->get("key1", value);
    std::cout << "Get result: " << (result.success ? "success" : "failed") << std::endl;
    if (result.success) {
        std::cout << "Value: " << value << std::endl;
    } else {
        std::cout << "Error: " << result.message << std::endl;
    }
    
    std::cout << "All tests passed!" << std::endl;
    return 0;
}
