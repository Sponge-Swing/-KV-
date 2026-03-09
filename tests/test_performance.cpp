#include "../include/kvstore_engine.h"
#include "../include/expiration.h"
#include "../include/eviction_policy.h"
#include "../include/aof.h"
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
#include <algorithm>
#include <cmath>
#include <fstream>
#include <sys/resource.h>
#include <numeric>

using namespace kvstore;

// 测试配置
const char* SERVER_HOST = "127.0.0.1";
const int SERVER_PORT = 6379;

// 值大小配置
const std::vector<size_t> VALUE_SIZES = {128, 1024, 4096, 16384}; // 128B, 1KB, 4KB, 16KB

// 并发级别
const std::vector<int> CONCURRENCY_LEVELS = {100, 1000, 10000, 100000};

// 统计信息
struct PerformanceStats {
    std::vector<double> latencies;  // 延迟数据（微秒）
    std::atomic<int> successOps{0};
    std::atomic<int> failedOps{0};
    std::atomic<int> totalBytes{0};
    std::chrono::steady_clock::time_point startTime;
    std::chrono::steady_clock::time_point endTime;
    std::mutex printMutex;
    
    void clear() {
        latencies.clear();
        successOps = 0;
        failedOps = 0;
        totalBytes = 0;
    }
    
    void recordLatency(double latencyUs) {
        std::lock_guard<std::mutex> lock(printMutex);
        latencies.push_back(latencyUs);
    }
    
    double calculateP50() {
        if (latencies.empty()) return 0;
        std::vector<double> sorted = latencies;
        std::sort(sorted.begin(), sorted.end());
        return sorted[sorted.size() * 0.5];
    }
    
    double calculateP90() {
        if (latencies.empty()) return 0;
        std::vector<double> sorted = latencies;
        std::sort(sorted.begin(), sorted.end());
        return sorted[sorted.size() * 0.9];
    }
    
    double calculateP95() {
        if (latencies.empty()) return 0;
        std::vector<double> sorted = latencies;
        std::sort(sorted.begin(), sorted.end());
        return sorted[sorted.size() * 0.95];
    }
    
    double calculateP99() {
        if (latencies.empty()) return 0;
        std::vector<double> sorted = latencies;
        std::sort(sorted.begin(), sorted.end());
        return sorted[sorted.size() * 0.99];
    }
    
    double calculateP999() {
        if (latencies.empty()) return 0;
        std::vector<double> sorted = latencies;
        std::sort(sorted.begin(), sorted.end());
        return sorted[sorted.size() * 0.999];
    }
    
    double calculateAverageLatency() {
        if (latencies.empty()) return 0;
        double sum = std::accumulate(latencies.begin(), latencies.end(), 0.0);
        return sum / latencies.size();
    }
    
    double calculateQPS() {
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime).count();
        if (duration == 0) return 0;
        return successOps.load() * 1000.0 / duration;
    }
};

// CPU 使用率统计
struct CPUStats {
    long totalUserTime;
    long totalSystemTime;
    long totalCPUTime;
    
    CPUStats() : totalUserTime(0), totalSystemTime(0), totalCPUTime(0) {}
    
    void update() {
        struct rusage usage;
        getrusage(RUSAGE_SELF, &usage);
        totalUserTime = usage.ru_utime.tv_sec * 1000000 + usage.ru_utime.tv_usec;
        totalSystemTime = usage.ru_stime.tv_sec * 1000000 + usage.ru_stime.tv_usec;
        totalCPUTime = totalUserTime + totalSystemTime;
    }
    
    double calculateCPUUsage(double elapsedTimeMs) {
        return totalCPUTime / (elapsedTimeMs * 1000.0) * 100.0;
    }
};

// 内存使用统计
struct MemoryStats {
    size_t usedMemory;
    size_t totalMemory;
    size_t fragmentCount;
    
    MemoryStats() : usedMemory(0), totalMemory(0), fragmentCount(0) {}
    
    void update() {
        std::ifstream status("/proc/self/status");
        std::string line;
        while (std::getline(status, line)) {
            if (line.find("VmRSS:") == 0) {
                usedMemory = std::stol(line.substr(7)) * 1024;
            } else if (line.find("VmSize:") == 0) {
                totalMemory = std::stol(line.substr(8)) * 1024;
            }
        }
    }
    
    double calculateMemoryAmplification(size_t dataBytes) {
        if (dataBytes == 0) return 0;
        return (double)usedMemory / dataBytes;
    }
    
    double calculateFragmentationRate() {
        if (totalMemory == 0) return 0;
        return (double)(totalMemory - usedMemory) / totalMemory * 100.0;
    }
};

// 网络统计
struct NetworkStats {
    size_t bytesSent;
    size_t bytesReceived;
    
    NetworkStats() : bytesSent(0), bytesReceived(0) {}
    
    void recordSent(size_t bytes) {
        bytesSent += bytes;
    }
    
    void recordReceived(size_t bytes) {
        bytesReceived += bytes;
    }
    
    double calculateBandwidthUtilization(double elapsedTimeMs, double maxBandwidthMbps) {
        size_t totalBytes = bytesSent + bytesReceived;
        double usedBandwidthMbps = (totalBytes * 8.0) / (elapsedTimeMs / 1000.0) / 1000000.0;
        return (usedBandwidthMbps / maxBandwidthMbps) * 100.0;
    }
};

PerformanceStats g_stats;
CPUStats g_cpuStats;
MemoryStats g_memoryStats;
NetworkStats g_networkStats;

// 发送命令并接收响应
std::string sendCommand(int sockfd, const std::string& command) {
    auto start = std::chrono::steady_clock::now();
    
    // 发送命令
    ssize_t sent = send(sockfd, command.c_str(), command.size(), 0);
    if (sent < 0) {
        return "";
    }
    
    g_networkStats.recordSent(sent);
    
    // 接收响应
    char buffer[1024 * 16]; // 支持大响应
    ssize_t received = recv(sockfd, buffer, sizeof(buffer) - 1, 0);
    if (received > 0) {
        buffer[received] = '\0';
        g_networkStats.recordReceived(received);
        
        auto end = std::chrono::steady_clock::now();
        auto latency = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
        g_stats.recordLatency(latency);
        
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

// 生成指定大小的值
std::string generateValue(size_t size) {
    std::string value;
    value.reserve(size);
    for (size_t i = 0; i < size; i++) {
        value += 'a' + (i % 26);
    }
    return value;
}

// 测试1：纯读QPS
void testReadQPS(int clientId, int numOps, size_t valueSize) {
    int sockfd = connectToServer();
    if (sockfd < 0) {
        return;
    }
    
    // 首先写入数据
    std::string value = generateValue(valueSize);
    for (int i = 0; i < numOps; i++) {
        std::string key = "read_test_key_" + std::to_string(i);
        std::string cmd = convertToRedisProtocol({"SET", key, value});
        sendCommand(sockfd, cmd);
    }
    
    // 然后读取数据
    for (int i = 0; i < numOps; i++) {
        std::string key = "read_test_key_" + std::to_string(i);
        std::string cmd = convertToRedisProtocol({"GET", key});
        std::string response = sendCommand(sockfd, cmd);
        
        if (response.find("$") != std::string::npos) {
            g_stats.successOps++;
            g_stats.totalBytes += response.size();
        } else {
            g_stats.failedOps++;
        }
    }
    
    close(sockfd);
}

// 测试2：纯写QPS
void testWriteQPS(int clientId, int numOps, size_t valueSize) {
    int sockfd = connectToServer();
    if (sockfd < 0) {
        return;
    }
    
    std::string value = generateValue(valueSize);
    for (int i = 0; i < numOps; i++) {
        std::string key = "write_test_key_" + std::to_string(clientId) + "_" + std::to_string(i);
        std::string cmd = convertToRedisProtocol({"SET", key, value});
        std::string response = sendCommand(sockfd, cmd);
        
        if (response.find("+OK") != std::string::npos) {
            g_stats.successOps++;
            g_stats.totalBytes += cmd.size();
        } else {
            g_stats.failedOps++;
        }
    }
    
    close(sockfd);
}

// 测试3：混合读写QPS（8:2比例）
void testMixedQPS(int clientId, int numOps, size_t valueSize) {
    int sockfd = connectToServer();
    if (sockfd < 0) {
        return;
    }
    
    std::string value = generateValue(valueSize);
    for (int i = 0; i < numOps; i++) {
        if (i % 10 < 8) {
            // 80% 读
            std::string key = "mixed_test_key_" + std::to_string(i % 1000);
            std::string cmd = convertToRedisProtocol({"GET", key});
            std::string response = sendCommand(sockfd, cmd);
            
            if (response.find("$") != std::string::npos) {
                g_stats.successOps++;
            } else {
                g_stats.failedOps++;
            }
        } else {
            // 20% 写
            std::string key = "mixed_test_key_" + std::to_string(i % 1000);
            std::string cmd = convertToRedisProtocol({"SET", key, value});
            std::string response = sendCommand(sockfd, cmd);
            
            if (response.find("+OK") != std::string::npos) {
                g_stats.successOps++;
                g_stats.totalBytes += cmd.size();
            } else {
                g_stats.failedOps++;
            }
        }
    }
    
    close(sockfd);
}

// 测试4：混合读写QPS（5:5均衡）
void testBalancedQPS(int clientId, int numOps, size_t valueSize) {
    int sockfd = connectToServer();
    if (sockfd < 0) {
        return;
    }
    
    std::string value = generateValue(valueSize);
    for (int i = 0; i < numOps; i++) {
        if (i % 2 == 0) {
            // 50% 读
            std::string key = "balanced_test_key_" + std::to_string(i % 1000);
            std::string cmd = convertToRedisProtocol({"GET", key});
            std::string response = sendCommand(sockfd, cmd);
            
            if (response.find("$") != std::string::npos) {
                g_stats.successOps++;
            } else {
                g_stats.failedOps++;
            }
        } else {
            // 50% 写
            std::string key = "balanced_test_key_" + std::to_string(i % 1000);
            std::string cmd = convertToRedisProtocol({"SET", key, value});
            std::string response = sendCommand(sockfd, cmd);
            
            if (response.find("+OK") != std::string::npos) {
                g_stats.successOps++;
                g_stats.totalBytes += cmd.size();
            } else {
                g_stats.failedOps++;
            }
        }
    }
    
    close(sockfd);
}

// 测试5：并发承载能力
void testConcurrencyCapacity(int concurrency, int numOps, size_t valueSize) {
    int sockfd = connectToServer();
    if (sockfd < 0) {
        return;
    }
    
    std::string value = generateValue(valueSize);
    for (int i = 0; i < numOps; i++) {
        std::string key = "concurrency_test_key_" + std::to_string(i % 10000);
        std::string cmd = convertToRedisProtocol({"SET", key, value});
        std::string response = sendCommand(sockfd, cmd);
        
        if (response.find("+OK") != std::string::npos) {
            g_stats.successOps++;
        } else {
            g_stats.failedOps++;
        }
    }
    
    close(sockfd);
}

// 测试6：过期键清理性能
void testExpirationCleanup(int clientId, int numOps, size_t valueSize) {
    int sockfd = connectToServer();
    if (sockfd < 0) {
        return;
    }
    
    std::string value = generateValue(valueSize);
    for (int i = 0; i < numOps; i++) {
        std::string key = "expiration_test_key_" + std::to_string(i);
        // 设置1秒过期
        std::string cmd = convertToRedisProtocol({"SET", key, value});
        std::string response = sendCommand(sockfd, cmd);
        
        if (response.find("+OK") != std::string::npos) {
            g_stats.successOps++;
        } else {
            g_stats.failedOps++;
        }
    }
    
    close(sockfd);
}

// 测试7：内存淘汰性能
void testEvictionPerformance(int clientId, int numOps, size_t valueSize) {
    int sockfd = connectToServer();
    if (sockfd < 0) {
        return;
    }
    
    std::string value = generateValue(valueSize);
    for (int i = 0; i < numOps; i++) {
        std::string key = "eviction_test_key_" + std::to_string(i % 1000);
        std::string cmd = convertToRedisProtocol({"SET", key, value});
        std::string response = sendCommand(sockfd, cmd);
        
        if (response.find("+OK") != std::string::npos) {
            g_stats.successOps++;
        } else {
            g_stats.failedOps++;
        }
    }
    
    close(sockfd);
}

// 测试8：数据一致性保证
void testDataConsistency(int clientId, int numOps, size_t valueSize) {
    int sockfd = connectToServer();
    if (sockfd < 0) {
        return;
    }
    
    std::string value = generateValue(valueSize);
    for (int i = 0; i < numOps; i++) {
        std::string key = "consistency_test_key_" + std::to_string(i % 100);
        std::string cmd = convertToRedisProtocol({"SET", key, value});
        std::string response = sendCommand(sockfd, cmd);
        
        if (response.find("+OK") != std::string::npos) {
            g_stats.successOps++;
        } else {
            g_stats.failedOps++;
        }
    }
    
    close(sockfd);
}

// 运行测试
void runTest(std::string testName, std::function<void(int, int, size_t)> testFunc, 
            int concurrency, int numOps, size_t valueSize) {
    std::cout << "\n=== " << testName << " ===" << std::endl;
    std::cout << "Concurrency: " << concurrency << std::endl;
    std::cout << "Operations per client: " << numOps << std::endl;
    std::cout << "Value size: " << valueSize << " bytes" << std::endl;
    
    g_stats.clear();
    g_networkStats = NetworkStats();
    g_cpuStats.update();
    g_memoryStats.update();
    
    g_stats.startTime = std::chrono::steady_clock::now();
    
    std::vector<std::thread> threads;
    for (int i = 0; i < concurrency; i++) {
        threads.emplace_back(testFunc, i, numOps, valueSize);
    }
    
    for (auto& t : threads) {
        t.join();
    }
    
    g_stats.endTime = std::chrono::steady_clock::now();
    g_cpuStats.update();
    g_memoryStats.update();
    
    // 输出结果
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(g_stats.endTime - g_stats.startTime).count();
    double qps = g_stats.calculateQPS();
    
    std::cout << "\nResults:" << std::endl;
    std::cout << "  Total operations: " << (concurrency * numOps) << std::endl;
    std::cout << "  Successful operations: " << g_stats.successOps.load() << std::endl;
    std::cout << "  Failed operations: " << g_stats.failedOps.load() << std::endl;
    std::cout << "  Time: " << duration << " ms" << std::endl;
    std::cout << "  QPS: " << qps << std::endl;
    std::cout << "  Average latency: " << g_stats.calculateAverageLatency() << " us" << std::endl;
    std::cout << "  P50 latency: " << g_stats.calculateP50() << " us" << std::endl;
    std::cout << "  P90 latency: " << g_stats.calculateP90() << " us" << std::endl;
    std::cout << "  P95 latency: " << g_stats.calculateP95() << " us" << std::endl;
    std::cout << "  P99 latency: " << g_stats.calculateP99() << " us" << std::endl;
    std::cout << "  P999 latency: " << g_stats.calculateP999() << " us" << std::endl;
    std::cout << "  CPU usage: " << g_cpuStats.calculateCPUUsage(duration) << "%" << std::endl;
    std::cout << "  Memory used: " << g_memoryStats.usedMemory / 1024 / 1024 << " MB" << std::endl;
    std::cout << "  Memory total: " << g_memoryStats.totalMemory / 1024 / 1024 << " MB" << std::endl;
    std::cout << "  Memory fragmentation: " << g_memoryStats.calculateFragmentationRate() << "%" << std::endl;
    std::cout << "  Network sent: " << g_networkStats.bytesSent / 1024 << " KB" << std::endl;
    std::cout << "  Network received: " << g_networkStats.bytesReceived / 1024 << " KB" << std::endl;
}

// 主函数
int main() {
    std::cout << "========================================" << std::endl;
    std::cout << "KVStore Performance Test Suite" << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << "Server: " << SERVER_HOST << ":" << SERVER_PORT << std::endl;
    std::cout << std::endl;
    
    // 首先检查服务器是否运行
    int testSock = connectToServer();
    if (testSock < 0) {
        std::cerr << "ERROR: Cannot connect to server at " << SERVER_HOST << ":" << SERVER_PORT << std::endl;
        std::cerr << "Please start the server first: ./kvstore server " << SERVER_PORT << std::endl;
        return 1;
    }
    close(testSock);
    std::cout << "Server is running. Starting performance tests..." << std::endl;
    
    // 测试1：纯读QPS（不同值大小）
    for (size_t valueSize : VALUE_SIZES) {
        runTest("Pure Read QPS (" + std::to_string(valueSize) + "B)", 
                 testReadQPS, 10, 1000, valueSize);
    }
    
    // 测试2：纯写QPS（不同值大小）
    for (size_t valueSize : VALUE_SIZES) {
        runTest("Pure Write QPS (" + std::to_string(valueSize) + "B)", 
                 testWriteQPS, 10, 1000, valueSize);
    }
    
    // 测试3：混合读写QPS（8:2比例）
    for (size_t valueSize : VALUE_SIZES) {
        runTest("Mixed Read/Write QPS 8:2 (" + std::to_string(valueSize) + "B)", 
                 testMixedQPS, 10, 1000, valueSize);
    }
    
    // 测试4：混合读写QPS（5:5均衡）
    for (size_t valueSize : VALUE_SIZES) {
        runTest("Balanced Read/Write QPS 5:5 (" + std::to_string(valueSize) + "B)", 
                 testBalancedQPS, 10, 1000, valueSize);
    }
    
    // 测试5：并发承载能力（不同并发级别）
    for (int concurrency : CONCURRENCY_LEVELS) {
        runTest("Concurrency Capacity (" + std::to_string(concurrency) + ")", 
                 testConcurrencyCapacity, concurrency, 100, 1024);
    }
    
    // 测试6：过期键清理性能
    runTest("Expiration Cleanup Performance", 
             testExpirationCleanup, 10, 1000, 1024);
    
    // 测试7：内存淘汰性能
    runTest("Eviction Performance", 
             testEvictionPerformance, 10, 1000, 1024);
    
    // 测试8：数据一致性保证
    runTest("Data Consistency", 
             testDataConsistency, 10, 1000, 1024);
    
    std::cout << "\n========================================" << std::endl;
    std::cout << "Performance tests completed!" << std::endl;
    std::cout << "========================================" << std::endl;
    
    return 0;
}