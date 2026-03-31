#!/usr/bin/env python3
import socket
import time

def send_command(sock, *args):
    cmd = f"*{len(args)}\r\n"
    for arg in args:
        cmd += f"${len(arg)}\r\n{arg}\r\n"
    sock.sendall(cmd.encode())
    
    response = b''
    while True:
        chunk = sock.recv(4096)
        if not chunk:
            break
        response += chunk
        if b'\r\n' in response:
            break
    return response.decode().strip()

def test_multi_engine_router():
    print("=== 测试多引擎路由功能 ===\n")
    
    sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    sock.connect(('127.0.0.1', 6379))
    
    print("1. 测试小数据 (<=256字节) - 应路由到 HashTable 引擎")
    small_value = "v" * 100
    response = send_command(sock, "SET", "small_key", small_value)
    print(f"   SET small_key: {response}")
    
    response = send_command(sock, "GET", "small_key")
    print(f"   GET small_key: {response[:50]}... (长度: {len(response)})")
    
    print("\n2. 测试中等数据 (256-4096字节) - 应路由到 SkipList 引擎")
    medium_value = "m" * 1000
    response = send_command(sock, "SET", "medium_key", medium_value)
    print(f"   SET medium_key: {response}")
    
    response = send_command(sock, "GET", "medium_key")
    print(f"   GET medium_key: {response[:50]}... (长度: {len(response)})")
    
    print("\n3. 测试大数据 (>4096字节) - 应路由到 RBTree 引擎")
    large_value = "l" * 5000
    response = send_command(sock, "SET", "large_key", large_value)
    print(f"   SET large_key: {response}")
    
    response = send_command(sock, "GET", "large_key")
    print(f"   GET large_key: {response[:50]}... (长度: {len(response)})")
    
    print("\n4. 测试数值数据 - 应路由到 HashTable 引擎")
    numeric_value = "123456789"
    response = send_command(sock, "SET", "numeric_key", numeric_value)
    print(f"   SET numeric_key: {response}")
    
    response = send_command(sock, "GET", "numeric_key")
    print(f"   GET numeric_key: {response}")
    
    print("\n5. 测试更新操作 - 验证自动切换功能")
    response = send_command(sock, "SET", "small_key", "x" * 5000)
    print(f"   UPDATE small_key (从小数据切换到大数据): {response}")
    
    response = send_command(sock, "GET", "small_key")
    print(f"   GET small_key: {response[:50]}... (长度: {len(response)})")
    
    print("\n6. 测试删除操作")
    response = send_command(sock, "DEL", "small_key")
    print(f"   DEL small_key: {response}")
    
    response = send_command(sock, "GET", "small_key")
    print(f"   GET small_key (删除后): {response}")
    
    print("\n=== 测试完成 ===")
    
    sock.close()

if __name__ == "__main__":
    test_multi_engine_router()
