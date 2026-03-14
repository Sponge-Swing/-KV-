#include <iostream>
#include <string>
#include <vector>
#include <thread>
#include <chrono>
#include <cstring>
#include <unistd.h>
#include <arpa/inet.h>
#include <mutex>
#include <iomanip>

// 发送Redis协议格式的命令
void sendRedisCommand(int sock, const std::string& command) {
    send(sock, command.c_str(), command.size(), 0);
}

// 接收响应
std::string receiveResponse(int sock) {
    char buffer[8192]; // 增加缓冲区大小到8192字节
    std::string response;
    ssize_t n;
    
    // 设置超时时间为5秒
    struct timeval timeout;
    timeout.tv_sec = 5;
    timeout.tv_usec = 0;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, (char *)&timeout, sizeof(timeout));
    
    // 循环接收，直到接收到完整的响应
    while ((n = recv(sock, buffer, sizeof(buffer) - 1, 0)) > 0) {
        buffer[n] = '\0';
        response += buffer;
        
        // 对于GET命令的响应，我们需要特殊处理
        // 格式为：$<length>\r\n<data>\r\n
        // 检查是否已经接收到了长度部分
        size_t dollarPos = response.find('$');
        if (dollarPos != std::string::npos) {
            size_t crlfPos = response.find("\r\n", dollarPos);
            if (crlfPos != std::string::npos) {
                // 解析长度
                std::string lengthStr = response.substr(dollarPos + 1, crlfPos - dollarPos - 1);
                try {
                    int dataLength = std::stoi(lengthStr);
                    // 计算完整响应的长度：$<length>\r\n<data>\r\n
                    int expectedLength = lengthStr.size() + 3 + dataLength + 2; // $ + length + \r\n + data + \r\n
                    if (response.size() >= expectedLength) {
                        break;
                    }
                } catch (...) {
                    // 解析长度失败，继续接收
                }
            }
        }
        
        // 对于其他命令的响应，检查是否以\r\n结尾
        if (response.size() >= 2 && response.substr(response.size() - 2) == "\r\n") {
            // 检查是否是错误响应或简单字符串响应
            if (response[0] == '+' || response[0] == '-') {
                break;
            }
        }
    }
    
    return response;
}

// 客户端测试函数
void clientTest(int clientId, int operations, int valueSize, int& successCount, int& failureCount, std::mutex& successMutex, std::mutex& failureMutex) {
    // 创建socket
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        std::cerr << "Client " << clientId << " failed to create socket" << std::endl;
        failureCount++;
        return;
    }

    // 设置服务器地址
    struct sockaddr_in server_addr;
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(6380); // 修改为 6380 端口
    server_addr.sin_addr.s_addr = inet_addr("127.0.0.1");

    // 连接服务器
    if (connect(sock, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        std::cerr << "Client " << clientId << " failed to connect to server" << std::endl;
        close(sock);
        failureCount++;
        return;
    }

    // 准备测试数据
    std::string value(valueSize, 'a' + (clientId % 26));
    std::string valueLen = std::to_string(value.size());

    // 执行操作
    for (int i = 0; i < operations; i++) {
        // 生成键名
        std::string key = "test_key_" + std::to_string(clientId) + "_" + std::to_string(i);
        std::string keyLen = std::to_string(key.size());

        // 构建SET命令（如果键不存在则插入，如果键存在则更新）
        std::string cmd = "*3\r\n$3\r\nSET\r\n$" + keyLen + "\r\n" + key + "\r\n$" + valueLen + "\r\n" + value + "\r\n";
        auto start = std::chrono::high_resolution_clock::now();
        sendRedisCommand(sock, cmd);
        
        // 接收响应
        std::string response = receiveResponse(sock);
        auto end = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
        
        if (response.find("+OK") != std::string::npos) {
            std::lock_guard<std::mutex> lock(successMutex);
            successCount++;
        } else {
            std::lock_guard<std::mutex> lock(failureMutex);
            failureCount++;
            // 打印调试信息
            std::cerr << "Client " << clientId << " SET failed: " << response << std::endl;
            std::cerr << "Key: " << key << " Value size: " << valueSize << std::endl;
            std::cerr << "Response length: " << response.length() << std::endl;
            std::cerr << "Response time: " << duration << " us" << std::endl;
            std::cerr.flush();
        }

        // 构建GET命令
        cmd = "*2\r\n$3\r\nGET\r\n$" + keyLen + "\r\n" + key + "\r\n";
        start = std::chrono::high_resolution_clock::now();
        sendRedisCommand(sock, cmd);
        
        // 接收响应
        response = receiveResponse(sock);
        end = std::chrono::high_resolution_clock::now();
        duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
        
        if (response.substr(0, 1) == "$") {
            std::lock_guard<std::mutex> lock(successMutex);
            successCount++;
        } else {
            std::lock_guard<std::mutex> lock(failureMutex);
            failureCount++;
            // 打印调试信息
            std::cerr << "Client " << clientId << " GET failed: " << response << std::endl;
            std::cerr << "Key: " << key << " Value size: " << valueSize << std::endl;
            std::cerr << "Response length: " << response.length() << std::endl;
            std::cerr << "Response time: " << duration << " us" << std::endl;
            std::cerr.flush();
        }
    }

    // 关闭连接
    close(sock);
}

int main() {
    std::cout << "=== Focused Performance Test (100K) ===" << std::endl;
    
    // 测试配置 - 10万条数据测试
    std::vector<int> clientCounts = {10};
    std::vector<int> valueSizes = {64, 128, 256, 512, 1024, 4096};
    int operationsPerClient = 10000; // 5客户端 x 10000 = 100000 总操作

    for (int clientCount : clientCounts) {
        for (int valueSize : valueSizes) {
            std::cout << "\nTesting with " << clientCount << " clients, " 
                      << valueSize << "B value size" << std::endl;
            
            std::vector<std::thread> threads;
            std::vector<int> successCounts(clientCount, 0);
            std::vector<int> failureCounts(clientCount, 0);
            std::vector<std::mutex> successMutexes(clientCount);
            std::vector<std::mutex> failureMutexes(clientCount);

            // 记录开始时间
            auto start = std::chrono::high_resolution_clock::now();

            // 启动客户端线程
            for (int i = 0; i < clientCount; i++) {
                threads.emplace_back(clientTest, i, operationsPerClient, valueSize, 
                                    std::ref(successCounts[i]), std::ref(failureCounts[i]),
                                    std::ref(successMutexes[i]), std::ref(failureMutexes[i]));
            }

            // 等待所有线程完成
            for (auto& thread : threads) {
                thread.join();
            }

            // 记录结束时间
            auto end = std::chrono::high_resolution_clock::now();
            auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);

            // 计算结果
            int totalSuccess = 0;
            int totalFailure = 0;
            for (int i = 0; i < clientCount; i++) {
                totalSuccess += successCounts[i];
                totalFailure += failureCounts[i];
            }

            int totalOperations = totalSuccess + totalFailure;
            double qps = totalOperations / (duration.count() / 1000.0);

            std::cout << "Results:"
                      << "\n  Total operations: " << totalOperations
                      << "\n  Successful: " << totalSuccess
                      << "\n  Failed: " << totalFailure
                      << "\n  Time: " << duration.count() << " ms"
                      << "\n  QPS: " << qps << std::endl;

            if (totalFailure > 0) {
                std::cout << "[WARNING] Some operations failed!" << std::endl;
            } else {
                std::cout << "[PASS] All operations succeeded!" << std::endl;
            }
        }
    }

    std::cout << "\n=== Test completed ===" << std::endl;
    return 0;
}
