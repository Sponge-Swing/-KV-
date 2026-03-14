#!/usr/bin/env python3
import socket
import time
import threading

def redis_command(sock, *args):
    cmd = f"*{len(args)}\r\n"
    for arg in args:
        cmd += f"${len(str(arg))}\r\n{arg}\r\n"
    sock.sendall(cmd.encode())
    
    response = b""
    while True:
        chunk = sock.recv(4096)
        if not chunk:
            break
        response += chunk
        if b"\r\n" in response:
            break
    return response.decode()

def worker(client_id, operations, value_size, results, lock, port):
    sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    sock.connect(('127.0.0.1', port))
    
    success = 0
    failed = 0
    
    value = "v" * value_size
    
    start = time.time()
    for i in range(operations):
        key = f"test_{client_id}_{i}"
        try:
            resp = redis_command(sock, "SET", key, value)
            if "OK" in resp:
                success += 1
            else:
                failed += 1
        except Exception as e:
            failed += 1
    end = time.time()
    
    sock.close()
    
    with lock:
        results.append((success, failed, end - start))

def run_test(name, port, client_count, operations_per_client, value_sizes):
    print(f"\n{'='*50}")
    print(f"{name} Performance Test (port {port})")
    print(f"{'='*50}")
    
    for value_size in value_sizes:
        print(f"\nTesting {client_count} clients, {value_size}B value", end=" ")
        
        results = []
        lock = threading.Lock()
        threads = []
        
        start = time.time()
        for i in range(client_count):
            t = threading.Thread(target=worker, args=(i, operations_per_client, value_size, results, lock, port))
            threads.append(t)
            t.start()
        
        for t in threads:
            t.join()
        end = time.time()
        
        total_success = sum(r[0] for r in results)
        total_failed = sum(r[1] for r in results)
        total_time = end - start
        total_ops = total_success + total_failed
        
        qps = total_ops / total_time if total_time > 0 else 0
        
        print(f"\n  Ops: {total_ops}, Success: {total_success}, Failed: {total_failed}")
        print(f"  Time: {total_time*1000:.0f}ms, QPS: {int(qps)}")

def main():
    print("="*60)
    print(" KVStore vs Redis Performance Comparison")
    print("="*60)
    
    client_count = 5
    operations_per_client = 10000
    value_sizes = [64, 128, 256, 512, 1024, 4096]
    
    kvstore_port = 6380
    redis_port = 6379
    
    run_test("KVStore", kvstore_port, client_count, operations_per_client, value_sizes)
    run_test("Redis", redis_port, client_count, operations_per_client, value_sizes)
    
    print("\n" + "="*60)
    print(" Test completed")
    print("="*60)

if __name__ == "__main__":
    main()
