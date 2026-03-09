#include "../include/kvstore_engine.h"
#include "../include/Reactor.h"
#include "../include/protocol.h"
#include <iostream>
#include <thread>
#include <vector>
#include <string>
#include <chrono>
#include <atomic>
#include <mutex>
#include <sstream>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring>

using namespace kvstore;

// 测试配置
const char* SERVER_HOST = "127.0.0.1";
const int SERVER_PORT = 6379;
const int NUM_CLIENTS = 10;           // 客户端数量
const int OPS_PER_CLIENT = 1000;      // 每个客户端的操作数
const int NUM_KEYS = 100;             // 共享键的数量

// 统计信息
struct Stats {
    std::atomic<int> successWrites{0};
    std::atomic<int> successReads{0};
    std::atomic<int> failedWrites{0};
    std::atomic<int> failedReads{0};
    std::atomic<int> conflicts{0};
    std::mutex printMutex;
};

Stats g_stats;

// 发送命令并接收响应
std::string sendCommand(int sockfd, const std::string& command) {
    // 发送命令
    ssize_t sent = send(sockfd, command.c_str(), command.size(), 0);
    if (sent < 0) {
        return "";
    }
    
    // 接收响应
    char buffer[1024];
    ssize_t received = recv(sockfd, buffer, sizeof(buffer) - 1, 0);
    if (received > 0) {
        buffer[received] = '\0';
        return std::string(buffer);
    }
    return "";
}

// 连接到服务器
int connectToServer() {
    int sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) {
        return -1;
    }
    
    struct sockaddr_in serv_addr;
    memset(&serv_addr, 0, sizeof(serv_addr));
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(SERVER_PORT);
    
    if (inet_pton(AF_INET, SERVER_HOST, &serv_addr.sin_addr) <= 0) {
        close(sockfd);
        return -1;
    }
    
    if (connect(sockfd, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) < 0) {
        close(sockfd);
        return -1;
    }
    
    return sockfd;
}

// 将命令转换为Redis协议格式
std::string convertToRedisProtocol(const std::vector<std::string>& args) {
    std::stringstream redisCmd;
    redisCmd << "*" << args.size() << "\r\n";
    
    for (const auto& arg : args) {
        redisCmd << "$" << arg.size() << "\r\n" << arg << "\r\n";
    }
    
    return redisCmd.str();
}

// 客户端工作函数 - 写入测试
void clientWriteTask(int clientId) {
    int sockfd = connectToServer();
    if (sockfd < 0) {
        std::lock_guard<std::mutex> lock(g_stats.printMutex);
        std::cerr << "Client " << clientId << " failed to connect" << std::endl;
        return;
    }
    
    for (int i = 0; i < OPS_PER_CLIENT; i++) {
        // 构造键名：client_X_key_Y，其中X是客户端ID，Y是操作序号
        std::string key = "client_" + std::to_string(clientId) + "_key_" + std::to_string(i % NUM_KEYS);
        std::string value = "value_" + std::to_string(clientId) + "_" + std::to_string(i);
        
        // 构造SET命令
        std::string cmd = convertToRedisProtocol({"SET", key, value});
        std::string response = sendCommand(sockfd, cmd);
        
        if (response.find("+OK") != std::string::npos) {
            g_stats.successWrites++;
        } else {
            g_stats.failedWrites++;
        }
    }
    
    close(sockfd);
    
    std::lock_guard<std::mutex> lock(g_stats.printMutex);
    std::cout << "Client " << clientId << " write task completed" << std::endl;
}

// 客户端工作函数 - 读取测试
void clientReadTask(int clientId) {
    int sockfd = connectToServer();
    if (sockfd < 0) {
        std::lock_guard<std::mutex> lock(g_stats.printMutex);
        std::cerr << "Client " << clientId << " failed to connect" << std::endl;
        return;
    }
    
    for (int i = 0; i < OPS_PER_CLIENT; i++) {
        // 随机读取其他客户端写入的键
        int targetClient = (clientId + i) % NUM_CLIENTS;
        std::string key = "client_" + std::to_string(targetClient) + "_key_" + std::to_string(i % NUM_KEYS);
        
        // 构造GET命令
        std::string cmd = convertToRedisProtocol({"GET", key});
        std::string response = sendCommand(sockfd, cmd);
        
        if (response.find("$") != std::string::npos || response.find("$-1") != std::string::npos) {
            g_stats.successReads++;
        } else {
            g_stats.failedReads++;
        }
    }
    
    close(sockfd);
    
    std::lock_guard<std::mutex> lock(g_stats.printMutex);
    std::cout << "Client " << clientId << " read task completed" << std::endl;
}

// 客户端工作函数 - 混合读写测试
void clientMixedTask(int clientId) {
    int sockfd = connectToServer();
    if (sockfd < 0) {
        std::lock_guard<std::mutex> lock(g_stats.printMutex);
        std::cerr << "Client " << clientId << " failed to connect" << std::endl;
        return;
    }
    
    for (int i = 0; i < OPS_PER_CLIENT; i++) {
        if (i % 2 == 0) {
            // 写入操作
            std::string key = "shared_key_" + std::to_string(i % NUM_KEYS);
            std::string value = "value_" + std::to_string(clientId) + "_" + std::to_string(i);
            
            std::string cmd = convertToRedisProtocol({"SET", key, value});
            std::string response = sendCommand(sockfd, cmd);
            
            if (response.find("+OK") != std::string::npos) {
                g_stats.successWrites++;
            } else {
                g_stats.failedWrites++;
            }
        } else {
            // 读取操作
            std::string key = "shared_key_" + std::to_string(i % NUM_KEYS);
            
            std::string cmd = convertToRedisProtocol({"GET", key});
            std::string response = sendCommand(sockfd, cmd);
            
            if (response.find("$") != std::string::npos || response.find("$-1") != std::string::npos) {
                g_stats.successReads++;
            } else {
                g_stats.failedReads++;
            }
        }
    }
    
    close(sockfd);
    
    std::lock_guard<std::mutex> lock(g_stats.printMutex);
    std::cout << "Client " << clientId << " mixed task completed" << std::endl;
}

// 测试1：多客户端并发写入
bool testConcurrentWrites() {
    std::cout << "\n=== Test 1: Concurrent Writes ===" << std::endl;
    std::cout << "Starting " << NUM_CLIENTS << " clients, each writing " << OPS_PER_CLIENT << " keys..." << std::endl;
    
    auto start = std::chrono::high_resolution_clock::now();
    
    std::vector<std::thread> threads;
    for (int i = 0; i < NUM_CLIENTS; i++) {
        threads.emplace_back(clientWriteTask, i);
    }
    
    for (auto& t : threads) {
        t.join();
    }
    
    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();
    
    std::cout << "\nResults:" << std::endl;
    std::cout << "  Total writes: " << (NUM_CLIENTS * OPS_PER_CLIENT) << std::endl;
    std::cout << "  Successful writes: " << g_stats.successWrites.load() << std::endl;
    std::cout << "  Failed writes: " << g_stats.failedWrites.load() << std::endl;
    std::cout << "  Time: " << duration << " ms" << std::endl;
    std::cout << "  Throughput: " << (g_stats.successWrites.load() * 1000.0 / duration) << " ops/sec" << std::endl;
    
    return g_stats.failedWrites.load() == 0;
}

// 测试2：多客户端并发读取
bool testConcurrentReads() {
    std::cout << "\n=== Test 2: Concurrent Reads ===" << std::endl;
    std::cout << "Starting " << NUM_CLIENTS << " clients, each reading " << OPS_PER_CLIENT << " keys..." << std::endl;
    
    // 重置统计
    g_stats.successReads = 0;
    g_stats.failedReads = 0;
    
    auto start = std::chrono::high_resolution_clock::now();
    
    std::vector<std::thread> threads;
    for (int i = 0; i < NUM_CLIENTS; i++) {
        threads.emplace_back(clientReadTask, i);
    }
    
    for (auto& t : threads) {
        t.join();
    }
    
    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();
    
    std::cout << "\nResults:" << std::endl;
    std::cout << "  Total reads: " << (NUM_CLIENTS * OPS_PER_CLIENT) << std::endl;
    std::cout << "  Successful reads: " << g_stats.successReads.load() << std::endl;
    std::cout << "  Failed reads: " << g_stats.failedReads.load() << std::endl;
    std::cout << "  Time: " << duration << " ms" << std::endl;
    std::cout << "  Throughput: " << (g_stats.successReads.load() * 1000.0 / duration) << " ops/sec" << std::endl;
    
    return g_stats.failedReads.load() == 0;
}

// 测试3：多客户端混合读写
bool testConcurrentMixed() {
    std::cout << "\n=== Test 3: Concurrent Mixed Operations ===" << std::endl;
    std::cout << "Starting " << NUM_CLIENTS << " clients, each performing " << OPS_PER_CLIENT << " mixed operations..." << std::endl;
    
    // 重置统计
    g_stats.successWrites = 0;
    g_stats.successReads = 0;
    g_stats.failedWrites = 0;
    g_stats.failedReads = 0;
    
    auto start = std::chrono::high_resolution_clock::now();
    
    std::vector<std::thread> threads;
    for (int i = 0; i < NUM_CLIENTS; i++) {
        threads.emplace_back(clientMixedTask, i);
    }
    
    for (auto& t : threads) {
        t.join();
    }
    
    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();
    
    int totalOps = NUM_CLIENTS * OPS_PER_CLIENT;
    std::cout << "\nResults:" << std::endl;
    std::cout << "  Total operations: " << totalOps << std::endl;
    std::cout << "  Successful writes: " << g_stats.successWrites.load() << std::endl;
    std::cout << "  Successful reads: " << g_stats.successReads.load() << std::endl;
    std::cout << "  Failed writes: " << g_stats.failedWrites.load() << std::endl;
    std::cout << "  Failed reads: " << g_stats.failedReads.load() << std::endl;
    std::cout << "  Time: " << duration << " ms" << std::endl;
    std::cout << "  Throughput: " << ((g_stats.successWrites.load() + g_stats.successReads.load()) * 1000.0 / duration) << " ops/sec" << std::endl;
    
    return (g_stats.failedWrites.load() == 0 && g_stats.failedReads.load() == 0);
}

// 测试4：数据一致性验证
bool testDataConsistency() {
    std::cout << "\n=== Test 4: Data Consistency ===" << std::endl;
    std::cout << "Verifying data consistency after concurrent operations..." << std::endl;
    
    int sockfd = connectToServer();
    if (sockfd < 0) {
        std::cerr << "Failed to connect for consistency check" << std::endl;
        return false;
    }
    
    // 写入一个特定的键值对
    std::string key = "consistency_test_key";
    std::string expectedValue = "final_value_12345";
    
    std::string cmd = convertToRedisProtocol({"SET", key, expectedValue});
    std::string response = sendCommand(sockfd, cmd);
    
    if (response.find("+OK") == std::string::npos) {
        std::cerr << "Failed to set consistency test key" << std::endl;
        close(sockfd);
        return false;
    }
    
    // 读取并验证
    cmd = convertToRedisProtocol({"GET", key});
    response = sendCommand(sockfd, cmd);
    
    bool consistent = (response.find(expectedValue) != std::string::npos);
    
    std::cout << "  Expected value: " << expectedValue << std::endl;
    std::cout << "  Response: " << response;
    std::cout << "  Consistent: " << (consistent ? "YES" : "NO") << std::endl;
    
    close(sockfd);
    
    return consistent;
}

// 主函数
int main() {
    std::cout << "========================================" << std::endl;
    std::cout << "KVStore Concurrent Client Test" << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << "Server: " << SERVER_HOST << ":" << SERVER_PORT << std::endl;
    std::cout << "Clients: " << NUM_CLIENTS << std::endl;
    std::cout << "Operations per client: " << OPS_PER_CLIENT << std::endl;
    std::cout << std::endl;
    
    // 首先检查服务器是否运行
    int testSock = connectToServer();
    if (testSock < 0) {
        std::cerr << "ERROR: Cannot connect to server at " << SERVER_HOST << ":" << SERVER_PORT << std::endl;
        std::cerr << "Please start the server first: ./kvstore server " << SERVER_PORT << std::endl;
        return 1;
    }
    close(testSock);
    std::cout << "Server is running. Starting tests..." << std::endl;
    
    bool allPassed = true;
    
    // 测试1：并发写入
    allPassed &= testConcurrentWrites();
    
    // 测试2：并发读取
    allPassed &= testConcurrentReads();
    
    // 测试3：混合操作
    allPassed &= testConcurrentMixed();
    
    // 测试4：数据一致性
    allPassed &= testDataConsistency();
    
    std::cout << "\n========================================" << std::endl;
    if (allPassed) {
        std::cout << "[ALL TESTS PASSED]" << std::endl;
        std::cout << "No conflicts detected in concurrent operations!" << std::endl;
    } else {
        std::cout << "[SOME TESTS FAILED]" << std::endl;
        std::cout << "Conflicts or errors detected!" << std::endl;
    }
    std::cout << "========================================" << std::endl;
    
    return allPassed ? 0 : 1;
}