#include <iostream>
#include <thread>
#include <vector>
#include <string>
#include <chrono>
#include <atomic>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring>
#include <sstream>

const char* SERVER_HOST = "127.0.0.1";
const int SERVER_PORT = 6379;
const int NUM_CLIENTS = 5;
const int OPS_PER_CLIENT = 100;

std::atomic<int> successCount{0};
std::atomic<int> failCount{0};

int connectToServer() {
    int sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) return -1;
    
    struct sockaddr_in serv_addr;
    memset(&serv_addr, 0, sizeof(serv_addr));
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(SERVER_PORT);
    inet_pton(AF_INET, SERVER_HOST, &serv_addr.sin_addr);
    
    if (connect(sockfd, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) < 0) {
        close(sockfd);
        return -1;
    }
    return sockfd;
}

std::string convertToRedisProtocol(const std::vector<std::string>& args) {
    std::stringstream redisCmd;
    redisCmd << "*" << args.size() << "\r\n";
    for (const auto& arg : args) {
        redisCmd << "$" << arg.size() << "\r\n" << arg << "\r\n";
    }
    return redisCmd.str();
}

void clientTask(int clientId) {
    int sockfd = connectToServer();
    if (sockfd < 0) {
        std::cerr << "Client " << clientId << " failed to connect" << std::endl;
        return;
    }
    
    for (int i = 0; i < OPS_PER_CLIENT; i++) {
        std::string key = "key_" + std::to_string(clientId) + "_" + std::to_string(i);
        std::string value = "value_" + std::to_string(i);
        
        // SET
        std::string cmd = convertToRedisProtocol({"SET", key, value});
        send(sockfd, cmd.c_str(), cmd.size(), 0);
        
        char buffer[1024];
        ssize_t n = recv(sockfd, buffer, sizeof(buffer) - 1, 0);
        if (n > 0) {
            buffer[n] = '\0';
            if (strstr(buffer, "+OK") != nullptr) {
                successCount++;
            } else {
                failCount++;
            }
        } else {
            failCount++;
        }
        
        // GET
        cmd = convertToRedisProtocol({"GET", key});
        send(sockfd, cmd.c_str(), cmd.size(), 0);
        
        n = recv(sockfd, buffer, sizeof(buffer) - 1, 0);
        if (n > 0) {
            buffer[n] = '\0';
            if (strstr(buffer, "$") != nullptr) {
                successCount++;
            } else {
                failCount++;
            }
        } else {
            failCount++;
        }
    }
    
    close(sockfd);
    std::cout << "Client " << clientId << " completed" << std::endl;
}

int main() {
    std::cout << "=== Simple Concurrent Test ===" << std::endl;
    std::cout << "Clients: " << NUM_CLIENTS << std::endl;
    std::cout << "Operations per client: " << OPS_PER_CLIENT << std::endl;
    
    int testSock = connectToServer();
    if (testSock < 0) {
        std::cerr << "Server not running!" << std::endl;
        return 1;
    }
    close(testSock);
    
    auto start = std::chrono::steady_clock::now();
    
    std::vector<std::thread> threads;
    for (int i = 0; i < NUM_CLIENTS; i++) {
        threads.emplace_back(clientTask, i);
    }
    
    for (auto& t : threads) {
        t.join();
    }
    
    auto end = std::chrono::steady_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();
    
    std::cout << "\n=== Results ===" << std::endl;
    std::cout << "Total operations: " << (NUM_CLIENTS * OPS_PER_CLIENT * 2) << std::endl;
    std::cout << "Success: " << successCount.load() << std::endl;
    std::cout << "Failed: " << failCount.load() << std::endl;
    std::cout << "Time: " << duration << " ms" << std::endl;
    std::cout << "QPS: " << (successCount.load() * 1000.0 / duration) << std::endl;
    
    if (failCount.load() == 0) {
        std::cout << "\n[PASS] All operations succeeded!" << std::endl;
        return 0;
    } else {
        std::cout << "\n[FAIL] Some operations failed!" << std::endl;
        return 1;
    }
}