#!/usr/bin/env python3
import redis
import socket
import time
import threading
import random
import string

# 测试配置
TOTAL_OPERATIONS = 100000  # 10万条数据
CLIENTS = 10  # 10个客户端
VALUE_SIZE = 128  # 128字节的值

# 生成随机字符串
def random_string(length):
    return ''.join(random.choice(string.ascii_letters) for _ in range(length))

# Redis 测试
def test_redis():
    print("=== Redis Performance Test ===")
    
    # 连接 Redis
    r = redis.Redis(host='localhost', port=6379, db=0)
    
    # 清空数据库
    r.flushdb()
    
    # 测试数据
    keys = [f"test_key_{i}" for i in range(TOTAL_OPERATIONS)]
    values = [random_string(VALUE_SIZE) for _ in range(TOTAL_OPERATIONS)]
    
    # 测试 SET 操作
    start_time = time.time()
    for key, value in zip(keys, values):
        r.set(key, value)
    set_time = time.time() - start_time
    
    # 测试 GET 操作
    start_time = time.time()
    for key in keys:
        r.get(key)
    get_time = time.time() - start_time
    
    total_time = set_time + get_time
    qps = TOTAL_OPERATIONS * 2 / total_time
    
    print(f"SET operations: {TOTAL_OPERATIONS}")
    print(f"GET operations: {TOTAL_OPERATIONS}")
    print(f"SET time: {set_time:.2f} seconds")
    print(f"GET time: {get_time:.2f} seconds")
    print(f"Total time: {total_time:.2f} seconds")
    print(f"QPS: {qps:.2f}")
    print()

# MyKVStore 测试
def send_redis_command(sock, command):
    sock.send(command.encode())

def receive_response(sock):
    buffer = b''
    while True:
        data = sock.recv(8192)
        if not data:
            break
        buffer += data
        if buffer.endswith(b'\r\n'):
            break
    return buffer.decode()

# 连接池管理
class ConnectionPool:
    def __init__(self, host, port, size=10):
        self.host = host
        self.port = port
        self.size = size
        self.pool = []
        self.lock = threading.Lock()
        
        # 初始化连接池
        for _ in range(size):
            sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            sock.connect((host, port))
            self.pool.append(sock)
    
    def get_connection(self):
        with self.lock:
            if self.pool:
                return self.pool.pop()
            else:
                # 动态创建新连接
                sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
                sock.connect((self.host, self.port))
                return sock
    
    def return_connection(self, sock):
        with self.lock:
            if len(self.pool) < self.size:
                self.pool.append(sock)
            else:
                sock.close()
    
    def close(self):
        with self.lock:
            for sock in self.pool:
                sock.close()
            self.pool.clear()

def test_mykvstore():
    print("=== MyKVStore Performance Test ===")
    
    # 创建连接池
    pool = ConnectionPool('localhost', 6380, size=10)
    
    # 测试数据
    keys = [f"test_key_{i}" for i in range(TOTAL_OPERATIONS)]
    values = [random_string(VALUE_SIZE) for _ in range(TOTAL_OPERATIONS)]
    
    # 测试 SET 操作
    start_time = time.time()
    for key, value in zip(keys, values):
        # 构建 SET 命令
        cmd = f"*3\r\n$3\r\nSET\r\n${len(key)}\r\n{key}\r\n${len(value)}\r\n{value}\r\n"
        
        # 获取连接
        sock = pool.get_connection()
        
        # 发送命令
        send_redis_command(sock, cmd)
        
        # 接收响应
        receive_response(sock)
        
        # 返回连接
        pool.return_connection(sock)
    set_time = time.time() - start_time
    
    # 测试 GET 操作
    start_time = time.time()
    for key in keys:
        # 构建 GET 命令
        cmd = f"*2\r\n$3\r\nGET\r\n${len(key)}\r\n{key}\r\n"
        
        # 获取连接
        sock = pool.get_connection()
        
        # 发送命令
        send_redis_command(sock, cmd)
        
        # 接收响应
        receive_response(sock)
        
        # 返回连接
        pool.return_connection(sock)
    get_time = time.time() - start_time
    
    # 关闭连接池
    pool.close()
    
    total_time = set_time + get_time
    qps = TOTAL_OPERATIONS * 2 / total_time
    
    print(f"SET operations: {TOTAL_OPERATIONS}")
    print(f"GET operations: {TOTAL_OPERATIONS}")
    print(f"SET time: {set_time:.2f} seconds")
    print(f"GET time: {get_time:.2f} seconds")
    print(f"Total time: {total_time:.2f} seconds")
    print(f"QPS: {qps:.2f}")
    print()

# 多线程测试 MyKVStore
def client_test_mykvstore(client_id, operations, value_size, success_count, failure_count, lock):
    # 每个客户端创建自己的连接
    sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    sock.connect(('localhost', 6380))
    
    for i in range(operations):
        key = f"test_key_{client_id}_{i}"
        value = random_string(value_size)
        
        # 构建 SET 命令
        cmd = f"*3\r\n$3\r\nSET\r\n${len(key)}\r\n{key}\r\n${len(value)}\r\n{value}\r\n"
        
        try:
            # 发送命令
            send_redis_command(sock, cmd)
            
            # 接收响应
            response = receive_response(sock)
            
            if "+OK" in response:
                with lock:
                    success_count[0] += 1
            else:
                with lock:
                    failure_count[0] += 1
        except Exception as e:
            with lock:
                failure_count[0] += 1
    
    # GET 操作
    for i in range(operations):
        key = f"test_key_{client_id}_{i}"
        
        # 构建 GET 命令
        cmd = f"*2\r\n$3\r\nGET\r\n${len(key)}\r\n{key}\r\n"
        
        try:
            # 发送命令
            send_redis_command(sock, cmd)
            
            # 接收响应
            response = receive_response(sock)
            
            if response.startswith("$"):
                with lock:
                    success_count[0] += 1
            else:
                with lock:
                    failure_count[0] += 1
        except Exception as e:
            with lock:
                failure_count[0] += 1
    
    # 关闭连接
    sock.close()

def test_mykvstore_threaded():
    print("=== MyKVStore Threaded Performance Test ===")
    
    operations_per_client = TOTAL_OPERATIONS // CLIENTS
    
    threads = []
    success_count = [0]
    failure_count = [0]
    lock = threading.Lock()
    
    start_time = time.time()
    
    for i in range(CLIENTS):
        thread = threading.Thread(target=client_test_mykvstore, 
                                 args=(i, operations_per_client, VALUE_SIZE, 
                                       success_count, failure_count, lock))
        threads.append(thread)
        thread.start()
    
    for thread in threads:
        thread.join()
    
    total_time = time.time() - start_time
    total_operations = success_count[0] + failure_count[0]
    qps = total_operations / total_time
    
    print(f"Total operations: {total_operations}")
    print(f"Successful: {success_count[0]}")
    print(f"Failed: {failure_count[0]}")
    print(f"Total time: {total_time:.2f} seconds")
    print(f"QPS: {qps:.2f}")
    print()

if __name__ == "__main__":
    # 测试 Redis
    test_redis()
    
    # 测试 MyKVStore（单线程）
    test_mykvstore()
    
    # 测试 MyKVStore（多线程）
    test_mykvstore_threaded()