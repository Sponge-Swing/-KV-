#include "../include/rbtree.h"
#include "../include/aof.h"
#include "../include/Reactor.h"
#include "../include/master_slave_reactor.h"
#include "../include/kvstore_engine.h"
#include <iostream>
#include <sstream>
#include <cstdlib>
#include <cstring>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <csignal>
#include <atomic>
#include <thread>

std::atomic<bool> g_running(true);

void signalHandler(int signum) {
    std::cout << "\nReceived signal " << signum << ", shutting down..." << std::endl;
    g_running = false;
}

// 定义宏来控制AOF功能
#define AOF_DISABLED 0

// 将命令转换为Redis协议格式
std::string convertToRedisProtocol(const std::string& cmd) {
    std::istringstream iss(cmd);
    std::vector<std::string> tokens;
    std::string token;
    
    while (iss >> token) {
        tokens.push_back(token);
    }
    
    if (tokens.empty()) {
        return "";
    }
    
    std::stringstream redisCmd;
    redisCmd << "*" << tokens.size() << "\r\n";
    
    for (const auto& t : tokens) {
        redisCmd << "$" << t.size() << "\r\n" << t << "\r\n";
    }
    
    return redisCmd.str();
}

// 解析Redis协议响应
std::string parseRedisResponse(const char* data, size_t len) {
    if (len == 0) {
        return "";
    }
    
    std::string response(data, len);
    
    // 简单解析响应
    if (response[0] == '+') {
        // 简单字符串
        size_t pos = response.find("\r\n");
        if (pos != std::string::npos) {
            return response.substr(1, pos - 1);
        }
    } else if (response[0] == '-') {
        // 错误
        size_t pos = response.find("\r\n");
        if (pos != std::string::npos) {
            return "Error: " + response.substr(1, pos - 1);
        }
    } else if (response[0] == ':') {
        // 整数
        size_t pos = response.find("\r\n");
        if (pos != std::string::npos) {
            return response.substr(1, pos - 1);
        }
    } else if (response[0] == '$') {
        // 批量字符串
        size_t pos1 = response.find("\r\n");
        if (pos1 != std::string::npos) {
            size_t pos2 = response.find("\r\n", pos1 + 2);
            if (pos2 != std::string::npos) {
                return response.substr(pos1 + 2, pos2 - pos1 - 2);
            }
        }
    } else if (response[0] == '*') {
        // 数组
        return "Array response";
    }
    
    return response;
}

// 客户端模式
void runClient(const char* host, int port) {
    // 创建套接字
    int sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) {
        std::cerr << "Failed to create socket" << std::endl;
        return;
    }
    
    // 设置服务器地址
    struct sockaddr_in serv_addr;
    memset(&serv_addr, 0, sizeof(serv_addr));
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(port);
    
    // 转换IP地址
    if (inet_pton(AF_INET, host, &serv_addr.sin_addr) <= 0) {
        std::cerr << "Invalid address" << std::endl;
        close(sockfd);
        return;
    }
    
    // 连接服务器
    if (connect(sockfd, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) < 0) {
        std::cerr << "Failed to connect to server" << std::endl;
        close(sockfd);
        return;
    }
    
    std::cout << "Connected to server " << host << ":" << port << std::endl;
    std::cout << "Type commands (e.g., SET key value, GET key), or 'quit' to exit" << std::endl;
    
    std::string input;
    while (true) {
        std::cout << "> " << std::flush;
        std::getline(std::cin, input);
        
        if (input == "quit" || input == "exit") {
            break;
        }
        
        // 转换命令为Redis协议格式
        std::string redisCmd = convertToRedisProtocol(input);
        if (redisCmd.empty()) {
            continue;
        }
        
        // 发送命令
        send(sockfd, redisCmd.c_str(), redisCmd.size(), 0);
        
        // 接收响应
        char buffer[1024];
        int n = read(sockfd, buffer, sizeof(buffer) - 1);
        if (n > 0) {
            buffer[n] = '\0';
            std::string response = parseRedisResponse(buffer, n);
            std::cout << "Response: " << response << std::endl;
        } else if (n == 0) {
            std::cout << "Server closed connection" << std::endl;
            break;
        } else {
            std::cerr << "Error reading from server" << std::endl;
            break;
        }
    }
    
    // 关闭连接
    close(sockfd);
    std::cout << "Client disconnected" << std::endl;
}

// 服务端模式
EngineType parseEngineType(const std::string& type) {
    if (type == "hashtable" || type == "hash" || type == "ht") {
        return EngineType::HASHTABLE;
    } else if (type == "skiplist" || type == "sl") {
        return EngineType::SKIPLIST;
    } else if (type == "rbtree" || type == "rb") {
        return EngineType::RBTREE;
    }
    return EngineType::UNKNOWN;
}

std::string engineTypeToString(EngineType type) {
    switch (type) {
        case EngineType::HASHTABLE: return "HashTable";
        case EngineType::SKIPLIST: return "SkipList";
        case EngineType::RBTREE: return "RBTree";
        default: return "MultiEngine";
    }
}

void runServer(int port, bool useMasterSlave = false, EngineType engineType = EngineType::UNKNOWN) {
    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);
    
    if (useMasterSlave) {
        if (engineType != EngineType::UNKNOWN) {
            kvstore::setMSEngineType(engineType);
        }
        kvstore::MasterSlaveReactor reactor(port, 4);
        std::cout << "Kvstore server started on port " << port 
                  << " (Master-Slave Reactor Mode, Engine: " << engineTypeToString(engineType) << ")" << std::endl;
        reactor.start();
        while (g_running) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
        reactor.stop();
    } else {
        kvstore::Reactor reactor;
        kvstore::Acceptor acceptor(&reactor, port);
        std::cout << "Kvstore server started on port " << port << " (Single Reactor Mode)" << std::endl;
        reactor.run();
    }
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cout << "Usage: " << argv[0] << " [server|client] [options]" << std::endl;
        std::cout << "Server mode: " << argv[0] << " server [port] [--master-slave] [--engine=type]" << std::endl;
        std::cout << "Client mode: " << argv[0] << " client [host] [port]" << std::endl;
        std::cout << "  --master-slave, -ms: Use master-slave reactor model (multi-threaded)" << std::endl;
        std::cout << "  --engine=type, -e type: Specify engine type (hashtable, skiplist, rbtree)" << std::endl;
        return 1;
    }
    
    if (strcmp(argv[1], "server") == 0) {
        int port = 6379;
        bool useMasterSlave = false;
        EngineType engineType = EngineType::UNKNOWN;
        
        for (int i = 2; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--master-slave" || arg == "-ms") {
                useMasterSlave = true;
            } else if (arg.find("--engine=") == 0) {
                engineType = parseEngineType(arg.substr(9));
            } else if (arg == "--engine" && i + 1 < argc) {
                engineType = parseEngineType(argv[++i]);
            } else if (arg.find("--port=") == 0) {
                port = atoi(arg.substr(7).c_str());
            } else if (arg == "--port" && i + 1 < argc) {
                port = atoi(argv[++i]);
            } else if (arg == "-e" && i + 1 < argc) {
                engineType = parseEngineType(argv[++i]);
            } else if (arg[0] != '-') {
                port = atoi(argv[i]);
            }
        }
        runServer(port, useMasterSlave, engineType);
    } else if (strcmp(argv[1], "client") == 0) {
        const char* host = "127.0.0.1";
        int port = 6379;
        if (argc > 2) {
            host = argv[2];
        }
        if (argc > 3) {
            port = atoi(argv[3]);
        }
        runClient(host, port);
    } else {
        std::cout << "Invalid mode. Use 'server' or 'client'." << std::endl;
        return 1;
    }
    
    return 0;
}