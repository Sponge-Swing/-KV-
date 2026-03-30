#!/usr/bin/env python3
"""
ZRANGE 读操作性能测试
"""

import socket
import time
import argparse

def build_command(*args):
    cmd = f"*{len(args)}\r\n"
    for arg in args:
        arg_str = str(arg) if not isinstance(arg, str) else arg
        cmd += f"${len(arg_str)}\r\n{arg_str}\r\n"
    return cmd.encode()

def send_command(sock, *args):
    cmd = build_command(*args)
    sock.sendall(cmd)
    response = sock.recv(8192)
    return response

def test_zrange(host, port, count=1000):
    sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    sock.connect((host, port))
    sock.settimeout(5)
    
    print(f"连接到 {host}:{port}")
    
    print("插入测试数据...")
    for i in range(100):
        send_command(sock, 'ZADD', 'myzset', str(i), f'member_{i}')
    
    print(f"执行 {count} 次 ZRANGE 操作...")
    start = time.time()
    for i in range(count):
        try:
            response = send_command(sock, 'ZRANGE', 'myzset', '0', '10')
        except socket.timeout:
            print(f"  第 {i} 次操作超时")
            break
    end = time.time()
    
    sock.close()
    
    elapsed = end - start
    ops_per_sec = count / elapsed if elapsed > 0 else 0
    print(f"总耗时: {elapsed:.3f}s")
    print(f"吞吐量: {ops_per_sec:.2f} ops/sec")

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description='ZRANGE 性能测试')
    parser.add_argument('--host', default='127.0.0.1')
    parser.add_argument('--port', type=int, default=6380)
    parser.add_argument('--count', type=int, default=1000)
    
    args = parser.parse_args()
    test_zrange(args.host, args.port, args.count)
