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

def worker(client_id, operations, value_size, results, lock):
    sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    sock.connect(('127.0.0.1', 6379))
    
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
        except:
            failed += 1
    end = time.time()
    
    sock.close()
    
    with lock:
        results.append((success, failed, end - start))

def main():
    print("=== Redis Performance Test ===")
    
    client_count = 5
    operations_per_client = 10000
    value_sizes = [64, 128, 256, 512, 1024, 4096]
    
    for value_size in value_sizes:
        print(f"\nTesting with {client_count} clients, {value_size}B value size")
        
        results = []
        lock = threading.Lock()
        threads = []
        
        start = time.time()
        for i in range(client_count):
            t = threading.Thread(target=worker, args=(i, operations_per_client, value_size, results, lock))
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
        
        print(f"Results:")
        print(f"  Total operations: {total_ops}")
        print(f"  Successful: {total_success}")
        print(f"  Failed: {total_failed}")
        print(f"  Time: {total_time*1000:.0f} ms")
        print(f"  QPS: {qps:.0f}")
        
        if total_failed > 0:
            print(f"[WARNING] Some operations failed!")
        else:
            print(f"[PASS] All operations succeeded!")

if __name__ == "__main__":
    main()
