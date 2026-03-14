#include "../include/rbtree.h"
#include "../include/aof.h"
#include "../include/Reactor.h"
#include "../include/kvstore_engine.h"
#include <iostream>
#include <sstream>
#include <cstdlib>
#include <cstring>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>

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
void runServer(int port) {
    // 创建Reactor实例
    kvstore::Reactor reactor;
    
    // 创建Acceptor，监听端口
    kvstore::Acceptor acceptor(&reactor, port);
    
    std::cout << "Kvstore server started on port " << port << std::endl;
    
    // 启动Reactor事件循环
    reactor.run();
}

int main(int argc, char* argv[]) {
    // 解析命令行参数
    if (argc < 2) {
        std::cout << "Usage: " << argv[0] << " [server|client] [options]" << std::endl;
        std::cout << "Server mode: " << argv[0] << " server [port]" << std::endl;
        std::cout << "Client mode: " << argv[0] << " client [host] [port]" << std::endl;
        return 1;
    }
    
    if (strcmp(argv[1], "server") == 0) {
        // 服务端模式
        int port = 6379; // 默认端口
        if (argc > 2) {
            port = atoi(argv[2]);
        }
        runServer(port);
    } else if (strcmp(argv[1], "client") == 0) {
        // 客户端模式
        const char* host = "127.0.0.1"; // 默认主机
        int port = 6379; // 默认端口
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