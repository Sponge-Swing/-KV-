#!/usr/bin/env python3
"""
MyKVStore vs Redis 性能对比测试
测试三种存储引擎在不同场景下的性能表现
"""

import socket
import time
import threading
import argparse
from collections import defaultdict
import statistics

class RedisProtocol:
    """Redis 协议解析器"""
    
    @staticmethod
    def build_command(*args):
        """构建 Redis 协议命令"""
        cmd = f"*{len(args)}\r\n"
        for arg in args:
            arg_str = str(arg) if not isinstance(arg, str) else arg
            cmd += f"${len(arg_str)}\r\n{arg_str}\r\n"
        return cmd.encode()
    
    @staticmethod
    def parse_response(data):
        """解析 Redis 响应"""
        if not data:
            return None
        data = data.decode() if isinstance(data, bytes) else data
        
        if data[0] == '+':
            return data[1:data.find('\r\n')]
        elif data[0] == '-':
            return data[1:data.find('\r\n')]
        elif data[0] == ':':
            return int(data[1:data.find('\r\n')])
        elif data[0] == '$':
            end = data.find('\r\n')
            if end == -1:
                return None
            length = int(data[1:end])
            if length == -1:
                return None
            start = end + 2
            return data[start:start + length]
        elif data[0] == '*':
            return data
        return data

class KVStoreClient:
    """KVStore 客户端"""
    
    def __init__(self, host='127.0.0.1', port=6380):
        self.host = host
        self.port = port
        self.sock = None
    
    def connect(self):
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.sock.connect((self.host, self.port))
        self.sock.settimeout(10)
    
    def close(self):
        if self.sock:
            self.sock.close()
    
    def send_command(self, *args):
        cmd = RedisProtocol.build_command(*args)
        self.sock.sendall(cmd)
        response = self.sock.recv(4096)
        return RedisProtocol.parse_response(response)
    
    def set(self, key, value):
        return self.send_command('SET', key, value)
    
    def get(self, key):
        return self.send_command('GET', key)
    
    def delete(self, key):
        return self.send_command('DEL', key)
    
    def exists(self, key):
        return self.send_command('EXISTS', key)
    
    def zadd(self, name, score, member):
        return self.send_command('ZADD', name, score, member)
    
    def zrange(self, name, start, stop):
        return self.send_command('ZRANGE', name, start, stop)
    
    def zscore(self, name, member):
        return self.send_command('ZSCORE', name, member)

class RedisClient:
    """Redis 客户端 (使用相同协议)"""
    
    def __init__(self, host='127.0.0.1', port=6379):
        self.host = host
        self.port = port
        self.sock = None
    
    def connect(self):
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.sock.connect((self.host, self.port))
        self.sock.settimeout(10)
    
    def close(self):
        if self.sock:
            self.sock.close()
    
    def send_command(self, *args):
        cmd = RedisProtocol.build_command(*args)
        self.sock.sendall(cmd)
        response = self.sock.recv(4096)
        return RedisProtocol.parse_response(response)
    
    def set(self, key, value):
        return self.send_command('SET', key, value)
    
    def get(self, key):
        return self.send_command('GET', key)
    
    def hset(self, name, key, value):
        return self.send_command('HSET', name, key, value)
    
    def hget(self, name, key):
        return self.send_command('HGET', name, key)
    
    def zadd(self, name, score, member):
        return self.send_command('ZADD', name, score, member)
    
    def zrange(self, name, start, stop):
        return self.send_command('ZRANGE', name, start, stop)

class PerformanceTest:
    """性能测试类"""
    
    def __init__(self, kvstore_port=6380, redis_port=6379, concurrency=50, operations=10000):
        self.kvstore_port = kvstore_port
        self.redis_port = redis_port
        self.concurrency = concurrency
        self.operations = operations
        self.results = defaultdict(list)
    
    def test_kvstore_hashtable(self):
        """测试 MyKVStore HashTable 引擎 - KV 点查询场景"""
        print("\n=== 测试 MyKVStore HashTable 引擎 (KV 点查询) ===")
        
        def worker(thread_id, ops, results):
            client = KVStoreClient(port=self.kvstore_port)
            client.connect()
            
            start = time.time()
            success = 0
            
            for i in range(ops):
                key = f"hash_test_{thread_id}_{i}"
                value = f"value_{i}"
                
                client.set(key, value)
                result = client.get(key)
                if result == value:
                    success += 1
            
            end = time.time()
            client.close()
            
            results.append({
                'success': success,
                'total': ops * 2,
                'time': end - start
            })
        
        return self._run_test(worker, "MyKVStore HashTable")
    
    def test_redis_hash(self):
        """测试 Redis Hash 数据结构 - 点查询场景"""
        print("\n=== 测试 Redis Hash (HSET/HGET) ===")
        
        def worker(thread_id, ops, results):
            client = RedisClient(port=self.redis_port)
            client.connect()
            
            start = time.time()
            success = 0
            
            for i in range(ops):
                name = f"hash_{thread_id}"
                key = f"field_{i}"
                value = f"value_{i}"
                
                client.hset(name, key, value)
                result = client.hget(name, key)
                if result == value:
                    success += 1
            
            end = time.time()
            client.close()
            
            results.append({
                'success': success,
                'total': ops * 2,
                'time': end - start
            })
        
        return self._run_test(worker, "Redis Hash")
    
    def test_kvstore_skiplist(self):
        """测试 MyKVStore SkipList 引擎 - 有序场景"""
        print("\n=== 测试 MyKVStore SkipList 引擎 (有序插入) ===")
        
        def worker(thread_id, ops, results):
            client = KVStoreClient(port=self.kvstore_port)
            client.connect()
            
            start = time.time()
            success = 0
            
            for i in range(ops):
                key = f"sorted_{thread_id:04d}_{i:08d}"
                value = f"value_{i}"
                
                client.set(key, value)
                result = client.get(key)
                if result == value:
                    success += 1
            
            end = time.time()
            client.close()
            
            results.append({
                'success': success,
                'total': ops * 2,
                'time': end - start
            })
        
        return self._run_test(worker, "MyKVStore SkipList")
    
    def test_redis_zset(self):
        """测试 Redis ZSet 数据结构 - 有序场景"""
        print("\n=== 测试 Redis ZSet (ZADD) ===")
        
        def worker(thread_id, ops, results):
            client = RedisClient(port=self.redis_port)
            client.connect()
            
            start = time.time()
            success = 0
            
            for i in range(ops):
                name = f"zset_{thread_id}"
                score = i
                member = f"member_{i}"
                
                client.zadd(name, score, member)
                success += 1
            
            end = time.time()
            client.close()
            
            results.append({
                'success': success,
                'total': ops,
                'time': end - start
            })
        
        return self._run_test(worker, "Redis ZSet")
    
    def test_kvstore_rbtree(self):
        """测试 MyKVStore RBTree 引擎 - 范围查询场景"""
        print("\n=== 测试 MyKVStore RBTree 引擎 (范围查询模拟) ===")
        
        def worker(thread_id, ops, results):
            client = KVStoreClient(port=self.kvstore_port)
            client.connect()
            
            start = time.time()
            success = 0
            
            for i in range(ops):
                key = f"range_{thread_id:04d}_{i:08d}"
                value = f"value_{i}"
                
                client.set(key, value)
                result = client.get(key)
                if result == value:
                    success += 1
            
            end = time.time()
            client.close()
            
            results.append({
                'success': success,
                'total': ops * 2,
                'time': end - start
            })
        
        return self._run_test(worker, "MyKVStore RBTree")
    
    def test_kvstore_skiplist_zrange(self):
        """测试 MyKVStore SkipList 引擎 - ZRANGE 读操作"""
        print("\n=== 测试 MyKVStore SkipList 引擎 (ZRANGE 读操作) ===")
        
        def worker(thread_id, ops, results):
            client = KVStoreClient(port=self.kvstore_port)
            client.connect()
            
            for i in range(100):
                client.zadd(f"zset_test", i, f"member_{thread_id}_{i}")
            
            start = time.time()
            success = 0
            
            for i in range(ops):
                result = client.zrange(f"zset_test", 0, 10)
                if result:
                    success += 1
            
            end = time.time()
            client.close()
            
            results.append({
                'success': success,
                'total': ops,
                'time': end - start
            })
        
        return self._run_test(worker, "MyKVStore SkipList ZRANGE")
    
    def test_redis_zset_zrange(self):
        """测试 Redis ZSet - ZRANGE 读操作"""
        print("\n=== 测试 Redis ZSet (ZRANGE 读操作) ===")
        
        def worker(thread_id, ops, results):
            client = RedisClient(port=self.redis_port)
            client.connect()
            
            for i in range(100):
                client.zadd(f"zset_test_{thread_id}", i, f"member_{i}")
            
            start = time.time()
            success = 0
            
            for i in range(ops):
                result = client.zrange(f"zset_test_{thread_id}", 0, 10)
                if result:
                    success += 1
            
            end = time.time()
            client.close()
            
            results.append({
                'success': success,
                'total': ops,
                'time': end - start
            })
        
        return self._run_test(worker, "Redis ZSet ZRANGE")
    
    def test_redis_string_ordered(self):
        """测试 Redis String 有序键场景"""
        print("\n=== 测试 Redis String (有序键) ===")
        
        def worker(thread_id, ops, results):
            client = RedisClient(port=self.redis_port)
            client.connect()
            
            start = time.time()
            success = 0
            
            for i in range(ops):
                key = f"ordered_{thread_id:04d}_{i:08d}"
                value = f"value_{i}"
                
                client.set(key, value)
                result = client.get(key)
                if result == value:
                    success += 1
            
            end = time.time()
            client.close()
            
            results.append({
                'success': success,
                'total': ops * 2,
                'time': end - start
            })
        
        return self._run_test(worker, "Redis String Ordered")
    
    def _run_test(self, worker_func, test_name):
        """运行测试"""
        results = []
        ops_per_thread = self.operations // self.concurrency
        
        threads = []
        for i in range(self.concurrency):
            t = threading.Thread(target=worker_func, args=(i, ops_per_thread, results))
            threads.append(t)
        
        start_time = time.time()
        for t in threads:
            t.start()
        for t in threads:
            t.join()
        end_time = time.time()
        
        total_ops = sum(r['total'] for r in results)
        total_success = sum(r['success'] for r in results)
        total_time = end_time - start_time
        
        ops_per_sec = total_ops / total_time
        success_rate = total_success / (total_ops / 2) * 100 if total_ops > 0 else 0
        
        print(f"  总操作数: {total_ops}")
        print(f"  成功率: {success_rate:.2f}%")
        print(f"  总耗时: {total_time:.3f}s")
        print(f"  吞吐量: {ops_per_sec:.2f} ops/sec")
        
        return {
            'name': test_name,
            'total_ops': total_ops,
            'ops_per_sec': ops_per_sec,
            'success_rate': success_rate,
            'time': total_time
        }
    
    def run_all_tests(self):
        """运行所有测试"""
        print("=" * 60)
        print("  MyKVStore vs Redis 性能对比测试")
        print(f"  并发数: {self.concurrency}, 每线程操作数: {self.operations // self.concurrency}")
        print("=" * 60)
        
        all_results = []
        
        # 测试 HashTable vs Redis Hash
        print("\n" + "=" * 60)
        print("  场景1: 点查询 (HashTable vs Redis Hash)")
        print("=" * 60)
        
        r1 = self.test_kvstore_hashtable()
        all_results.append(r1)
        
        r2 = self.test_redis_hash()
        all_results.append(r2)
        
        # 测试 SkipList vs Redis ZSet
        print("\n" + "=" * 60)
        print("  场景2: 有序插入 (SkipList vs Redis ZSet)")
        print("=" * 60)
        
        r3 = self.test_kvstore_skiplist()
        all_results.append(r3)
        
        r4 = self.test_redis_zset()
        all_results.append(r4)
        
        # 测试 RBTree vs Redis 有序场景
        print("\n" + "=" * 60)
        print("  场景3: 有序范围 (RBTree vs Redis String)")
        print("=" * 60)
        
        r5 = self.test_kvstore_rbtree()
        all_results.append(r5)
        
        r6 = self.test_redis_string_ordered()
        all_results.append(r6)
        
        # 测试 ZRANGE 读操作
        print("\n" + "=" * 60)
        print("  场景4: ZRANGE 读操作 (SkipList vs Redis ZSet)")
        print("=" * 60)
        
        r7 = self.test_kvstore_skiplist_zrange()
        all_results.append(r7)
        
        r8 = self.test_redis_zset_zrange()
        all_results.append(r8)
        
        return all_results

def generate_report(results):
    """生成测试报告"""
    print("\n" + "=" * 60)
    print("  性能测试结果汇总")
    print("=" * 60)
    
    print("\n### 点查询场景对比 (HashTable vs Redis Hash)")
    print("-" * 60)
    print(f"{'引擎':<25} {'吞吐量 (ops/sec)':<20} {'性能对比'}")
    print("-" * 60)
    
    ht_result = next((r for r in results if 'HashTable' in r['name']), None)
    redis_hash = next((r for r in results if 'Redis Hash' in r['name']), None)
    
    if ht_result and redis_hash:
        diff = ((ht_result['ops_per_sec'] - redis_hash['ops_per_sec']) / redis_hash['ops_per_sec']) * 100
        print(f"{ht_result['name']:<25} {ht_result['ops_per_sec']:<20.2f} {diff:+.1f}%")
        print(f"{redis_hash['name']:<25} {redis_hash['ops_per_sec']:<20.2f} 基准")
    
    print("\n### 有序插入场景对比 (SkipList vs Redis ZSet)")
    print("-" * 60)
    print(f"{'引擎':<25} {'吞吐量 (ops/sec)':<20} {'性能对比'}")
    print("-" * 60)
    
    sl_result = next((r for r in results if 'SkipList' in r['name']), None)
    redis_zset = next((r for r in results if 'ZSet' in r['name']), None)
    
    if sl_result and redis_zset and redis_zset['ops_per_sec'] > 0:
        diff = ((sl_result['ops_per_sec'] - redis_zset['ops_per_sec']) / redis_zset['ops_per_sec']) * 100
        print(f"{sl_result['name']:<25} {sl_result['ops_per_sec']:<20.2f} {diff:+.1f}%")
        print(f"{redis_zset['name']:<25} {redis_zset['ops_per_sec']:<20.2f} 基准")
    elif sl_result:
        print(f"{sl_result['name']:<25} {sl_result['ops_per_sec']:<20.2f} N/A")
        if redis_zset:
            print(f"{redis_zset['name']:<25} {redis_zset['ops_per_sec']:<20.2f} 基准")
    
    print("\n### 有序范围场景对比 (RBTree vs Redis String)")
    print("-" * 60)
    print(f"{'引擎':<25} {'吞吐量 (ops/sec)':<20} {'性能对比'}")
    print("-" * 60)
    
    rb_result = next((r for r in results if 'RBTree' in r['name']), None)
    redis_str = next((r for r in results if 'Redis String' in r['name']), None)
    
    if rb_result and redis_str:
        diff = ((rb_result['ops_per_sec'] - redis_str['ops_per_sec']) / redis_str['ops_per_sec']) * 100
        print(f"{rb_result['name']:<25} {rb_result['ops_per_sec']:<20.2f} {diff:+.1f}%")
        print(f"{redis_str['name']:<25} {redis_str['ops_per_sec']:<20.2f} 基准")
    
    print("\n### ZRANGE 读操作场景对比 (SkipList vs Redis ZSet)")
    print("-" * 60)
    print(f"{'引擎':<25} {'吞吐量 (ops/sec)':<20} {'性能对比'}")
    print("-" * 60)
    
    sl_zrange = next((r for r in results if 'SkipList ZRANGE' in r['name']), None)
    redis_zrange = next((r for r in results if 'ZSet ZRANGE' in r['name']), None)
    
    if sl_zrange and redis_zrange and redis_zrange['ops_per_sec'] > 0:
        diff = ((sl_zrange['ops_per_sec'] - redis_zrange['ops_per_sec']) / redis_zrange['ops_per_sec']) * 100
        print(f"{sl_zrange['name']:<25} {sl_zrange['ops_per_sec']:<20.2f} {diff:+.1f}%")
        print(f"{redis_zrange['name']:<25} {redis_zrange['ops_per_sec']:<20.2f} 基准")
    elif sl_zrange:
        print(f"{sl_zrange['name']:<25} {sl_zrange['ops_per_sec']:<20.2f} N/A")
        if redis_zrange:
            print(f"{redis_zrange['name']:<25} {redis_zrange['ops_per_sec']:<20.2f} 基准")
    
    print("\n" + "=" * 60)
    print("  测试完成")
    print("=" * 60)

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description='MyKVStore vs Redis 性能测试')
    parser.add_argument('--kvstore-port', type=int, default=6380, help='MyKVStore 端口')
    parser.add_argument('--redis-port', type=int, default=6379, help='Redis 端口')
    parser.add_argument('--concurrency', '-c', type=int, default=50, help='并发数')
    parser.add_argument('--operations', '-n', type=int, default=50000, help='总操作数')
    
    args = parser.parse_args()
    
    tester = PerformanceTest(
        kvstore_port=args.kvstore_port,
        redis_port=args.redis_port,
        concurrency=args.concurrency,
        operations=args.operations
    )
    
    results = tester.run_all_tests()
    generate_report(results)
