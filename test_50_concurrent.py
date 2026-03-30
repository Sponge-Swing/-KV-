#!/usr/bin/env python3
import socket
import time
import threading
import redis
import random
import string

def random_string(length):
    return ''.join(random.choice(string.ascii_letters) for _ in range(length))

def redis_command(sock, *args):
    cmd = f"*{len(args)}\r\n"
    for arg in args:
        cmd += f"${len(str(arg))}\r\n{arg}\r\n"
    sock.sendall(cmd.encode())
    
    response = b""
    while True:
        chunk = sock.recv(8192)
        if not chunk:
            break
        response += chunk
        if b"\r\n" in response:
            break
    return response.decode()

def worker_get(client_id, operations, results, lock, port):
    sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    sock.connect(('127.0.0.1', port))
    sock.settimeout(10)
    
    success = 0
    failed = 0
    
    start = time.time()
    for i in range(operations):
        key = f"key_{client_id}_{i}"
        try:
            resp = redis_command(sock, "GET", key)
            if resp.startswith("$") and not resp.startswith("$-1"):
                success += 1
            else:
                failed += 1
        except Exception as e:
            failed += 1
    end = time.time()
    
    sock.close()
    
    with lock:
        results.append((success, failed, end - start))

def worker_set(client_id, operations, value_size, results, lock, port):
    sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    sock.connect(('127.0.0.1', port))
    sock.settimeout(10)
    
    success = 0
    failed = 0
    
    value = "v" * value_size
    
    start = time.time()
    for i in range(operations):
        key = f"key_{client_id}_{i}"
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

def worker_del(client_id, operations, results, lock, port):
    sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    sock.connect(('127.0.0.1', port))
    sock.settimeout(10)
    
    success = 0
    failed = 0
    
    start = time.time()
    for i in range(operations):
        key = f"del_key_{client_id}_{i}"
        try:
            resp = redis_command(sock, "DEL", key)
            if resp.startswith(":"):
                success += 1
            else:
                failed += 1
        except Exception as e:
            failed += 1
    end = time.time()
    
    sock.close()
    
    with lock:
        results.append((success, failed, end - start))

def worker_exists(client_id, operations, results, lock, port):
    sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    sock.connect(('127.0.0.1', port))
    sock.settimeout(10)
    
    success = 0
    failed = 0
    
    start = time.time()
    for i in range(operations):
        key = f"key_{client_id}_{i % 100}"
        try:
            resp = redis_command(sock, "EXISTS", key)
            if resp.startswith(":"):
                success += 1
            else:
                failed += 1
        except Exception as e:
            failed += 1
    end = time.time()
    
    sock.close()
    
    with lock:
        results.append((success, failed, end - start))

def run_test(name, port, client_count, operations_per_client, test_type="get", value_size=128):
    print(f"\n{'='*60}")
    print(f"{name} - {test_type.upper()} Test ({client_count} concurrent clients)")
    print(f"{'='*60}")
    
    results = []
    lock = threading.Lock()
    threads = []
    
    start = time.time()
    for i in range(client_count):
        if test_type == "get":
            t = threading.Thread(target=worker_get, args=(i, operations_per_client, results, lock, port))
        elif test_type == "set":
            t = threading.Thread(target=worker_set, args=(i, operations_per_client, value_size, results, lock, port))
        elif test_type == "del":
            t = threading.Thread(target=worker_del, args=(i, operations_per_client, results, lock, port))
        elif test_type == "exists":
            t = threading.Thread(target=worker_exists, args=(i, operations_per_client, results, lock, port))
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
    success_rate = (total_success / total_ops * 100) if total_ops > 0 else 0
    
    print(f"  Total Operations: {total_ops:,}")
    print(f"  Successful: {total_success:,} ({success_rate:.2f}%)")
    print(f"  Failed: {total_failed:,}")
    print(f"  Total Time: {total_time:.2f} seconds")
    print(f"  QPS: {int(qps):,} ops/sec")
    
    return qps

def prepare_data(port, client_count, operations_per_client, value_size):
    print(f"\n{'='*60}")
    print("Preparing test data...")
    print(f"{'='*60}")
    
    results = []
    lock = threading.Lock()
    threads = []
    
    start = time.time()
    for i in range(client_count):
        t = threading.Thread(target=worker_set, args=(i, operations_per_client, value_size, results, lock, port))
        threads.append(t)
        t.start()
    
    for t in threads:
        t.join()
    end = time.time()
    
    total_success = sum(r[0] for r in results)
    total_ops = total_success
    total_time = end - start
    qps = total_ops / total_time if total_time > 0 else 0
    
    print(f"  Prepared {total_ops:,} keys")
    print(f"  Time: {total_time:.2f}s, QPS: {int(qps):,}")
    
    return total_success

def clear_data_redis(port=6379):
    try:
        r = redis.Redis(host='localhost', port=port, db=0)
        r.flushdb()
        print(f"  Redis (port {port}) data cleared")
    except Exception as e:
        print(f"  Warning: Could not clear Redis data: {e}")

def clear_data_kvstore(port=6380):
    try:
        sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        sock.connect(('127.0.0.1', port))
        sock.settimeout(5)
        redis_command(sock, "FLUSHDB")
        sock.close()
        print(f"  KVStore (port {port}) data cleared")
    except Exception as e:
        print(f"  Warning: Could not clear KVStore data: {e}")

def main():
    print("="*60)
    print(" 50 Concurrent Clients Performance Test")
    print(" MyKVStore vs Redis")
    print("="*60)
    
    client_count = 50
    operations_per_client = 1000
    value_size = 128
    
    kvstore_port = 6380
    redis_port = 6379
    
    results = {}
    
    # Test 1: GET performance
    print("\n" + "="*60)
    print(" TEST 1: GET Performance")
    print("="*60)
    
    print("\n[KVStore] Preparing data...")
    prepare_data(kvstore_port, client_count, operations_per_client, value_size)
    
    print("\n[KVStore] Testing GET...")
    kvstore_get_qps = run_test("MyKVStore", kvstore_port, client_count, operations_per_client, "get")
    
    print("\n[Redis] Preparing data...")
    clear_data_redis(redis_port)
    prepare_data(redis_port, client_count, operations_per_client, value_size)
    
    print("\n[Redis] Testing GET...")
    redis_get_qps = run_test("Redis", redis_port, client_count, operations_per_client, "get")
    
    # Test 2: SET performance
    print("\n" + "="*60)
    print(" TEST 2: SET Performance")
    print("="*60)
    
    clear_data_kvstore(kvstore_port)
    print("\n[KVStore] Testing SET...")
    kvstore_set_qps = run_test("MyKVStore", kvstore_port, client_count, operations_per_client, "set", value_size)
    
    clear_data_redis(redis_port)
    print("\n[Redis] Testing SET...")
    redis_set_qps = run_test("Redis", redis_port, client_count, operations_per_client, "set", value_size)
    
    # Test 3: EXISTS performance
    print("\n" + "="*60)
    print(" TEST 3: EXISTS Performance")
    print("="*60)
    
    print("\n[KVStore] Preparing data for EXISTS...")
    prepare_data(kvstore_port, 10, 100, value_size)
    
    print("\n[KVStore] Testing EXISTS...")
    kvstore_exists_qps = run_test("MyKVStore", kvstore_port, client_count, operations_per_client, "exists")
    
    print("\n[Redis] Preparing data for EXISTS...")
    clear_data_redis(redis_port)
    prepare_data(redis_port, 10, 100, value_size)
    
    print("\n[Redis] Testing EXISTS...")
    redis_exists_qps = run_test("Redis", redis_port, client_count, operations_per_client, "exists")
    
    # Test 4: DEL performance
    print("\n" + "="*60)
    print(" TEST 4: DEL Performance")
    print("="*60)
    
    print("\n[KVStore] Preparing data for DEL...")
    prepare_data(kvstore_port, client_count, operations_per_client, value_size)
    
    print("\n[KVStore] Testing DEL...")
    kvstore_del_qps = run_test("MyKVStore", kvstore_port, client_count, operations_per_client, "del")
    
    print("\n[Redis] Preparing data for DEL...")
    clear_data_redis(redis_port)
    prepare_data(redis_port, client_count, operations_per_client, value_size)
    
    print("\n[Redis] Testing DEL...")
    redis_del_qps = run_test("Redis", redis_port, client_count, operations_per_client, "del")
    
    # Summary
    print("\n" + "="*60)
    print(" PERFORMANCE SUMMARY (50 Concurrent Clients)")
    print("="*60)
    
    print(f"\n{'Operation':<15} {'MyKVStore':<15} {'Redis':<15} {'Improvement':<15}")
    print("-" * 60)
    
    get_improvement = ((kvstore_get_qps - redis_get_qps) / redis_get_qps * 100) if redis_get_qps > 0 else 0
    print(f"{'GET':<15} {int(kvstore_get_qps):<15,} {int(redis_get_qps):<15,} {get_improvement:+.1f}%")
    
    set_improvement = ((kvstore_set_qps - redis_set_qps) / redis_set_qps * 100) if redis_set_qps > 0 else 0
    print(f"{'SET':<15} {int(kvstore_set_qps):<15,} {int(redis_set_qps):<15,} {set_improvement:+.1f}%")
    
    exists_improvement = ((kvstore_exists_qps - redis_exists_qps) / redis_exists_qps * 100) if redis_exists_qps > 0 else 0
    print(f"{'EXISTS':<15} {int(kvstore_exists_qps):<15,} {int(redis_exists_qps):<15,} {exists_improvement:+.1f}%")
    
    del_improvement = ((kvstore_del_qps - redis_del_qps) / redis_del_qps * 100) if redis_del_qps > 0 else 0
    print(f"{'DEL':<15} {int(kvstore_del_qps):<15,} {int(redis_del_qps):<15,} {del_improvement:+.1f}%")
    
    print("\n" + "="*60)
    print(" Test completed")
    print("="*60)

if __name__ == "__main__":
    main()
