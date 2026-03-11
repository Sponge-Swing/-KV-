#pragma once
#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <string>
#include <vector>
#include <functional>
#include <unordered_map>
#include <memory>
#include "kvstore_engine.h"
#include "aof.h"

namespace kvstore {

// 协议解析状态
enum class ParseState {
    WAITING_ARRAY_LENGTH,  // 等待数组长度
    WAITING_BULK_LENGTH,   // 等待批量字符串长度
    WAITING_BULK_DATA,     // 等待批量字符串数据
    COMPLETE,              // 解析完成
    ERROR                  // 解析错误
};

// 命令结构
struct Command {
    std::string name;              // 命令名称
    std::vector<std::string> args; // 命令参数
};

// 协议解析器类
class ProtocolParser {
public:
    ProtocolParser();
    ~ProtocolParser() = default;

    // 解析数据
    ParseState parse(const char* data, size_t len, std::vector<Command>& commands);
    
    // 重置解析状态
    void reset();

private:
    ParseState state_;
    int arrayLength_;
    int bulkLength_;
    std::vector<Command> currentCommands_;
    Command currentCommand_;
    std::string currentBulkData_;
    size_t bulkDataReceived_;
};

// 命令处理器类型
typedef std::function<std::string(const Command&, KVStoreEngine&)> CommandHandler;

// 命令路由器类
class CommandRouter {
public:
    CommandRouter(std::shared_ptr<KVStoreEngine> engine);
    ~CommandRouter() = default;

    // 注册命令处理器
    void registerCommand(const std::string& name, CommandHandler handler);
    
    // 处理命令
    std::string handleCommand(const Command& command);

private:
    std::shared_ptr<KVStoreEngine> engine_;
    std::unordered_map<std::string, CommandHandler> handlers_;
};

// 响应生成器类
class ResponseGenerator {
public:
    ResponseGenerator() = default;
    ~ResponseGenerator() = default;

    // 生成简单字符串响应
    static std::string generateSimpleString(const std::string& message);
    
    // 生成错误响应
    static std::string generateError(const std::string& message);
    
    // 生成整数响应
    static std::string generateInteger(int64_t value);
    
    // 生成批量字符串响应
    static std::string generateBulkString(const std::string& data);
    
    // 生成空批量字符串响应
    static std::string generateNullBulkString();
    
    // 生成数组响应
    static std::string generateArray(const std::vector<std::string>& elements);
    
    // 生成空数组响应
    static std::string generateNullArray();
};

// 协议处理管理器
class ProtocolManager {
public:
    ProtocolManager(std::shared_ptr<KVStoreEngine> engine, bool enablePersistence = false);
    ProtocolManager(std::shared_ptr<KVStoreEngine> engine, std::shared_ptr<AOFManager> sharedAOF);
    ~ProtocolManager() = default;

    // 处理数据
    std::string processData(const std::string& data);

private:
    ProtocolParser parser_;
    CommandRouter router_;
    ResponseGenerator generator_;
    std::shared_ptr<AOFManager> aofManager_;
    bool enablePersistence_;
};

} // namespace kvstore

#endif // PROTOCOL_H
