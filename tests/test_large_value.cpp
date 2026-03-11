#include <iostream>
#include <string>
#include <cstring>
#include <unistd.h>
#include <arpa/inet.h>

// 发送Redis协议格式的命令
void sendRedisCommand(int sock, const std::string& command) {
    send(sock, command.c_str(), command.size(), 0);
}

// 接收响应
std::string receiveResponse(int sock) {
    char buffer[4096];
    ssize_t n = recv(sock, buffer, sizeof(buffer) - 1, 0);
    if (n > 0) {
        buffer[n] = '\0';
        return buffer;
    }
    return "";
}

int main() {
    // 创建socket
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        std::cerr << "Failed to create socket" << std::endl;
        return 1;
    }

    // 设置服务器地址
    struct sockaddr_in server_addr;
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(6379);
    server_addr.sin_addr.s_addr = inet_addr("127.0.0.1");

    // 连接服务器
    if (connect(sock, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        std::cerr << "Failed to connect to server" << std::endl;
        close(sock);
        return 1;
    }

    std::cout << "Connected to server" << std::endl;

    // 测试128B写操作
    std::cout << "\nTesting 128B write..." << std::endl;
    std::string small_value(128, 'a');
    std::string small_cmd = "*3\r\n$3\r\nSET\r\n$4\r\nkey1\r\n$" + std::to_string(small_value.size()) + "\r\n" + small_value + "\r\n";
    sendRedisCommand(sock, small_cmd);
    std::string small_response = receiveResponse(sock);
    std::cout << "Response: " << small_response;

    // 测试1KB写操作
    std::cout << "\nTesting 1KB write..." << std::endl;
    std::string medium_value(1024, 'b');
    std::string medium_cmd = "*3\r\n$3\r\nSET\r\n$4\r\nkey2\r\n$" + std::to_string(medium_value.size()) + "\r\n" + medium_value + "\r\n";
    sendRedisCommand(sock, medium_cmd);
    std::string medium_response = receiveResponse(sock);
    std::cout << "Response: " << medium_response;

    // 测试4KB写操作
    std::cout << "\nTesting 4KB write..." << std::endl;
    std::string large_value(4096, 'c');
    std::string large_cmd = "*3\r\n$3\r\nSET\r\n$4\r\nkey3\r\n$" + std::to_string(large_value.size()) + "\r\n" + large_value + "\r\n";
    sendRedisCommand(sock, large_cmd);
    std::string large_response = receiveResponse(sock);
    std::cout << "Response: " << large_response;

    // 测试16KB写操作
    std::cout << "\nTesting 16KB write..." << std::endl;
    std::string xlarge_value(16384, 'd');
    std::string xlarge_cmd = "*3\r\n$3\r\nSET\r\n$4\r\nkey4\r\n$" + std::to_string(xlarge_value.size()) + "\r\n" + xlarge_value + "\r\n";
    sendRedisCommand(sock, xlarge_cmd);
    std::string xlarge_response = receiveResponse(sock);
    std::cout << "Response: " << xlarge_response;

    // 测试读取操作
    std::cout << "\nTesting read operations..." << std::endl;
    std::string get_cmd = "*2\r\n$3\r\nGET\r\n$4\r\nkey1\r\n";
    sendRedisCommand(sock, get_cmd);
    std::string get_response = receiveResponse(sock);
    std::cout << "GET key1 response length: " << get_response.size() << std::endl;

    get_cmd = "*2\r\n$3\r\nGET\r\n$4\r\nkey2\r\n";
    sendRedisCommand(sock, get_cmd);
    get_response = receiveResponse(sock);
    std::cout << "GET key2 response length: " << get_response.size() << std::endl;

    get_cmd = "*2\r\n$3\r\nGET\r\n$4\r\nkey3\r\n";
    sendRedisCommand(sock, get_cmd);
    get_response = receiveResponse(sock);
    std::cout << "GET key3 response length: " << get_response.size() << std::endl;

    get_cmd = "*2\r\n$3\r\nGET\r\n$4\r\nkey4\r\n";
    sendRedisCommand(sock, get_cmd);
    get_response = receiveResponse(sock);
    std::cout << "GET key4 response length: " << get_response.size() << std::endl;

    // 关闭连接
    close(sock);
    std::cout << "\nConnection closed" << std::endl;

    return 0;
}
