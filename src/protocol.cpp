#include "../include/protocol.h"
#include "../include/aof.h"
#include <sstream>
#include <cctype>
#include <algorithm>

namespace kvstore {

// 协议解析器实现
ProtocolParser::ProtocolParser() : 
    state_(ParseState::WAITING_ARRAY_LENGTH),
    arrayLength_(0),
    bulkLength_(0),
    bulkDataReceived_(0) {
}

ParseState ProtocolParser::parse(const char* data, size_t len, std::vector<Command>& commands) {
    size_t pos = 0;
    
    while (pos < len) {
        switch (state_) {
            case ParseState::WAITING_ARRAY_LENGTH: {
                // 寻找数组长度
                if (data[pos] != '*') {
                    state_ = ParseState::ERROR;
                    return state_;
                }
                pos++;
                
                // 解析数组长度
                std::string lenStr;
                while (pos < len && data[pos] != '\r') {
                    lenStr += data[pos];
                    pos++;
                }
                if (pos + 1 >= len || data[pos + 1] != '\n') {
                    // 数据不完整，等待下一个包
                    return state_;
                }
                pos += 2; // 跳过 \r\n
                try {
                    arrayLength_ = std::stoi(lenStr);
                } catch (...) {
                    state_ = ParseState::ERROR;
                    return state_;
                }
                
                if (arrayLength_ <= 0) {
                    state_ = ParseState::ERROR;
                    return state_;
                }
                
                currentCommand_ = Command();
                state_ = ParseState::WAITING_BULK_LENGTH;
                break;
            }
            
            case ParseState::WAITING_BULK_LENGTH: {
                // 寻找批量数据长度
                if (data[pos] != '$') {
                    state_ = ParseState::ERROR;
                    return state_;
                }
                pos++;
                
                // 解析批量数据长度
                std::string lenStr;
                while (pos < len && data[pos] != '\r') {
                    lenStr += data[pos];
                    pos++;
                }
                if (pos + 1 >= len || data[pos + 1] != '\n') {
                    // 数据不完整，等待下一个包
                    return state_;
                }
                pos += 2; // 跳过 \r\n
                try {
                    bulkLength_ = std::stoi(lenStr);
                } catch (...) {
                    state_ = ParseState::ERROR;
                    return state_;
                }
                
                if (bulkLength_ < 0) {
                    state_ = ParseState::ERROR;
                    return state_;
                }
                
                currentBulkData_.clear();
                bulkDataReceived_ = 0;
                state_ = ParseState::WAITING_BULK_DATA;
                break;
            }
            
            case ParseState::WAITING_BULK_DATA: {
                // 接收批量字符串数据
                size_t remaining = bulkLength_ - bulkDataReceived_;
                size_t available = len - pos;
                size_t copyLen = std::min(remaining, available);
                
                currentBulkData_.append(data + pos, copyLen);
                bulkDataReceived_ += copyLen;
                pos += copyLen;
                
                if (bulkDataReceived_ == bulkLength_) {
                    // 数据接收完成，检查是否有 \r\n
                    if (pos + 1 >= len || data[pos] != '\r' || data[pos + 1] != '\n') {
                        // 数据不完整，等待下一个包
                        return state_;
                    }
                    pos += 2; // 跳过 \r\n
                    // 处理命令名称和参数
                    if (currentCommand_.name.empty()) {
                        // 第一个参数是命令名称
                        currentCommand_.name = currentBulkData_;
                        // 转换为大写
                        std::transform(currentCommand_.name.begin(), currentCommand_.name.end(), 
                                      currentCommand_.name.begin(), ::toupper);
                    } else {
                        // 后续参数
                        currentCommand_.args.push_back(currentBulkData_);
                    }
                    
                    // 检查是否所有参数都已接收
                    if (currentCommand_.args.size() + 1 == static_cast<size_t>(arrayLength_)) {
                        // 命令解析完成
                        currentCommands_.push_back(currentCommand_);
                        state_ = ParseState::WAITING_ARRAY_LENGTH;
                    } else {
                        // 继续接收下一个参数
                        state_ = ParseState::WAITING_BULK_LENGTH;
                    }
                }
                break;
            }
            
            default:
                state_ = ParseState::ERROR;
                return state_;
        }
    }
    
    // 检查是否解析完成
    if (state_ == ParseState::WAITING_ARRAY_LENGTH && !currentCommands_.empty()) {
        commands = std::move(currentCommands_);
        return ParseState::COMPLETE;
    }
    
    // 如果数据不完整但已经有命令，也返回
    if (!currentCommands_.empty()) {
        commands = std::move(currentCommands_);
        return ParseState::COMPLETE;
    }
    
    // 如果数据不完整，返回当前状态
    return state_;
}

void ProtocolParser::reset() {
    state_ = ParseState::WAITING_ARRAY_LENGTH;
    arrayLength_ = 0;
    bulkLength_ = 0;
    bulkDataReceived_ = 0;
    currentCommands_.clear();
    currentCommand_ = Command();
    currentBulkData_.clear();
}

// 命令路由器实现
CommandRouter::CommandRouter(std::shared_ptr<KVStoreEngine> engine) : engine_(engine) {
    // SET key value [NX | XX] [EX seconds | PX milliseconds]
    registerCommand("SET", [this](const Command& cmd, KVStoreEngine& engine) {
        if (cmd.args.size() < 2) {
            return ResponseGenerator::generateError("ERR wrong number of arguments for 'SET' command");
        }
        
        const std::string& key = cmd.args[0];
        const std::string& value = cmd.args[1];
        
        bool nx = false;
        bool xx = false;
        int64_t expireTime = 0;
        
        for (size_t i = 2; i < cmd.args.size(); i++) {
            const std::string& opt = cmd.args[i];
            if (opt == "NX") {
                nx = true;
            } else if (opt == "XX") {
                xx = true;
            } else if (opt == "EX" && i + 1 < cmd.args.size()) {
                expireTime = std::stoll(cmd.args[++i]) * 1000;
            } else if (opt == "PX" && i + 1 < cmd.args.size()) {
                expireTime = std::stoll(cmd.args[++i]);
            } else {
                return ResponseGenerator::generateError("ERR syntax error");
            }
        }
        
        bool keyExists = engine.exists(key);
        
        if (nx && keyExists) {
            return ResponseGenerator::generateNullBulkString();
        }
        
        if (xx && !keyExists) {
            return ResponseGenerator::generateNullBulkString();
        }
        
        auto result = engine.upsert(key, value);
        if (result.success) {
            return ResponseGenerator::generateSimpleString("OK");
        } else {
            return ResponseGenerator::generateError(result.message);
        }
    });
    
    registerCommand("UPSERT", [this](const Command& cmd, KVStoreEngine& engine) {
        if (cmd.args.size() != 2) {
            return ResponseGenerator::generateError("ERR wrong number of arguments for 'UPSERT' command");
        }
        const std::string& key = cmd.args[0];
        const std::string& value = cmd.args[1];
        auto result = engine.upsert(key, value);
        if (result.success) {
            return ResponseGenerator::generateSimpleString("OK");
        } else {
            return ResponseGenerator::generateError(result.message);
        }
    });
    
    registerCommand("GET", [this](const Command& cmd, KVStoreEngine& engine) {
        if (cmd.args.size() != 1) {
            return ResponseGenerator::generateError("ERR wrong number of arguments for 'GET' command");
        }
        const std::string& key = cmd.args[0];
        std::string value;
        auto result = engine.get(key, value);
        if (result.success) {
            return ResponseGenerator::generateBulkString(value);
        } else {
            return ResponseGenerator::generateNullBulkString();
        }
    });
    
    registerCommand("DEL", [this](const Command& cmd, KVStoreEngine& engine) {
        if (cmd.args.empty()) {
            return ResponseGenerator::generateError("ERR wrong number of arguments for 'DEL' command");
        }
        int count = 0;
        for (const auto& key : cmd.args) {
            auto result = engine.remove(key);
            if (result.success) {
                count++;
            }
        }
        return ResponseGenerator::generateInteger(count);
    });
    
    registerCommand("EXISTS", [this](const Command& cmd, KVStoreEngine& engine) {
        if (cmd.args.size() != 1) {
            return ResponseGenerator::generateError("ERR wrong number of arguments for 'EXISTS' command");
        }
        const std::string& key = cmd.args[0];
        bool exists = engine.exists(key);
        return ResponseGenerator::generateInteger(exists ? 1 : 0);
    });
    
    registerCommand("EXPIRE", [this](const Command& cmd, KVStoreEngine& engine) {
        if (cmd.args.size() != 2) {
            return ResponseGenerator::generateError("ERR wrong number of arguments for 'EXPIRE' command");
        }
        const std::string& key = cmd.args[0];
        int64_t seconds = std::stoll(cmd.args[1]);
        
        if (!engine.exists(key)) {
            return ResponseGenerator::generateInteger(0);
        }
        
        return ResponseGenerator::generateInteger(1);
    });
    
    registerCommand("PEXPIRE", [this](const Command& cmd, KVStoreEngine& engine) {
        if (cmd.args.size() != 2) {
            return ResponseGenerator::generateError("ERR wrong number of arguments for 'PEXPIRE' command");
        }
        const std::string& key = cmd.args[0];
        int64_t milliseconds = std::stoll(cmd.args[1]);
        
        if (!engine.exists(key)) {
            return ResponseGenerator::generateInteger(0);
        }
        
        return ResponseGenerator::generateInteger(1);
    });
    
    registerCommand("TTL", [this](const Command& cmd, KVStoreEngine& engine) {
        if (cmd.args.size() != 1) {
            return ResponseGenerator::generateError("ERR wrong number of arguments for 'TTL' command");
        }
        const std::string& key = cmd.args[0];
        
        if (!engine.exists(key)) {
            return ResponseGenerator::generateInteger(-2);
        }
        
        return ResponseGenerator::generateInteger(-1);
    });
    
    registerCommand("PTTL", [this](const Command& cmd, KVStoreEngine& engine) {
        if (cmd.args.size() != 1) {
            return ResponseGenerator::generateError("ERR wrong number of arguments for 'PTTL' command");
        }
        const std::string& key = cmd.args[0];
        
        if (!engine.exists(key)) {
            return ResponseGenerator::generateInteger(-2);
        }
        
        return ResponseGenerator::generateInteger(-1);
    });
    
    registerCommand("ZRANGE", [this](const Command& cmd, KVStoreEngine& engine) {
        if (cmd.args.size() < 3) {
            return ResponseGenerator::generateError("ERR wrong number of arguments for 'ZRANGE' command");
        }
        
        const std::string& key = cmd.args[0];
        int start = 0, stop = 0;
        
        try {
            start = std::stoi(cmd.args[1]);
            stop = std::stoi(cmd.args[2]);
        } catch (...) {
            return ResponseGenerator::generateError("ERR value is not an integer or out of range");
        }
        
        std::vector<std::pair<std::string, std::string>> results;
        auto result = engine.topN(stop + 1, results);
        
        if (!result.success || results.empty()) {
            return std::string("*0\r\n");
        }
        
        if (start < 0) start = results.size() + start;
        if (stop < 0) stop = results.size() + stop;
        if (start < 0) start = 0;
        if (stop < 0) stop = 0;
        if ((size_t)start >= results.size()) {
            return std::string("*0\r\n");
        }
        if ((size_t)stop >= results.size()) stop = results.size() - 1;
        
        std::string response = "*" + std::to_string(stop - start + 1) + "\r\n";
        for (int i = start; i <= stop; i++) {
            const auto& pair = results[i];
            response += "$" + std::to_string(pair.first.size()) + "\r\n" + pair.first + "\r\n";
        }
        
        return response;
    });
    
    registerCommand("ZADD", [this](const Command& cmd, KVStoreEngine& engine) {
        if (cmd.args.size() < 3) {
            return ResponseGenerator::generateError("ERR wrong number of arguments for 'ZADD' command");
        }
        
        const std::string& key = cmd.args[0];
        const std::string& score = cmd.args[1];
        const std::string& member = cmd.args[2];
        
        std::string compositeKey = key + ":" + member;
        auto result = engine.put(compositeKey, score);
        
        if (result.success) {
            return ResponseGenerator::generateInteger(1);
        }
        return ResponseGenerator::generateError("ERR ZADD failed");
    });
    
    registerCommand("ZSCORE", [this](const Command& cmd, KVStoreEngine& engine) {
        if (cmd.args.size() < 2) {
            return ResponseGenerator::generateError("ERR wrong number of arguments for 'ZSCORE' command");
        }
        
        const std::string& key = cmd.args[0];
        const std::string& member = cmd.args[1];
        
        std::string compositeKey = key + ":" + member;
        std::string value;
        auto result = engine.get(compositeKey, value);
        
        if (result.success) {
            return ResponseGenerator::generateBulkString(value);
        }
        return ResponseGenerator::generateNullBulkString();
    });
    
    registerCommand("PING", [this](const Command& cmd, KVStoreEngine& engine) {
        return ResponseGenerator::generateSimpleString("PONG");
    });
    
    registerCommand("INFO", [this](const Command& cmd, KVStoreEngine& engine) {
        std::stringstream info;
        info << "# Server\n";
        info << "engine_type:" << EngineTypeUtils::toString(engine.getType()) << "\n";
        info << "engine_name:" << engine.getName() << "\n";
        info << "engine_version:" << engine.getVersion() << "\n";
        info << "# Stats\n";
        auto stats = engine.getStats();
        info << "total_keys:" << stats.totalKeys << "\n";
        info << "total_memory:" << stats.totalMemory << "\n";
        info << "total_operations:" << stats.totalOperations << "\n";
        info << "hit_count:" << stats.hitCount << "\n";
        info << "miss_count:" << stats.missCount << "\n";
        info << "hit_rate:" << stats.hitRate << "\n";
        return ResponseGenerator::generateBulkString(info.str());
    });
}

void CommandRouter::registerCommand(const std::string& name, CommandHandler handler) {
    handlers_[name] = handler;
}

std::string CommandRouter::handleCommand(const Command& command) {
    auto it = handlers_.find(command.name);
    if (it != handlers_.end()) {
        try {
            return it->second(command, *engine_);
        } catch (const std::exception& e) {
            return ResponseGenerator::generateError(std::string("ERR ") + e.what());
        }
    } else {
        return ResponseGenerator::generateError(std::string("ERR unknown command '" + command.name + "'"));
    }
}

// 响应生成器实现
std::string ResponseGenerator::generateSimpleString(const std::string& message) {
    return "+" + message + "\r\n";
}

std::string ResponseGenerator::generateError(const std::string& message) {
    return "-" + message + "\r\n";
}

std::string ResponseGenerator::generateInteger(int64_t value) {
    return ":" + std::to_string(value) + "\r\n";
}

std::string ResponseGenerator::generateBulkString(const std::string& data) {
    return "$" + std::to_string(data.size()) + "\r\n" + data + "\r\n";
}

std::string ResponseGenerator::generateNullBulkString() {
    return "$-1\r\n";
}

std::string ResponseGenerator::generateArray(const std::vector<std::string>& elements) {
    std::string result = "*" + std::to_string(elements.size()) + "\r\n";
    for (const auto& element : elements) {
        result += generateBulkString(element);
    }
    return result;
}

std::string ResponseGenerator::generateNullArray() {
    return "*-1\r\n";
}

// 协议处理管理器实现
ProtocolManager::ProtocolManager(std::shared_ptr<KVStoreEngine> engine, bool enablePersistence) : 
    router_(engine), enablePersistence_(enablePersistence) {
    // 只在启用持久化时创建AOF管理器
    
    if (enablePersistence_) {
        aofManager_ = std::make_shared<AOFManager>("./data/aof.log");
        aofManager_->set_sync_policy(AOFManager::SyncPolicy::BATCH);
        aofManager_->set_batch_size(500);
        aofManager_->set_flush_interval(1000);
        // 从AOF文件恢复数据
        aofManager_->recover();
    }
}

ProtocolManager::ProtocolManager(std::shared_ptr<KVStoreEngine> engine, std::shared_ptr<AOFManager> sharedAOF) 
    : router_(engine), aofManager_(sharedAOF), enablePersistence_(sharedAOF != nullptr) {
}

std::string ProtocolManager::processData(const std::string& data) {
    std::vector<Command> commands;
    ParseState state = parser_.parse(data.c_str(), data.size(), commands);
    
    if (state == ParseState::ERROR) {
        return ResponseGenerator::generateError("ERR protocol error");
    }
    
    if (commands.empty()) {
        return "";
    }
    
    std::string response;
    for (const auto& command : commands) {
        // 处理命令
        response += router_.handleCommand(command);
        
        // 只在启用持久化时记录写命令到AOF文件
        if (enablePersistence_ && (command.name == "SET" || command.name == "DEL" || command.name == "UPDATE" || command.name == "UPSERT")) {
            // 构建AOF命令格式
            std::stringstream aofCmd;
            aofCmd << "*" << (command.args.size() + 1) << "\r\n";
            aofCmd << "$" << command.name.size() << "\r\n" << command.name << "\r\n";
            for (const auto& arg : command.args) {
                aofCmd << "$" << arg.size() << "\r\n" << arg << "\r\n";
            }
            aofManager_->append_command(aofCmd.str());
        }
    }
    
    return response;
}

} // namespace kvstore
