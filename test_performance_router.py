#!/usr/bin/env python3
import socket
import time
import threading
import statistics
from collections import defaultdict
import uuid

class PerformanceTester:
    def __init__(self, host='127.0.0.1', port=6379):
        self.host = host
        self.port = port
        self.results = defaultdict(list)
        self.lock = threading.Lock()
    
    def send_command(self, sock, *args, timeout=5.0):
        sock.settimeout(timeout)
        cmd = f"*{len(args)}\r\n"
        for arg in args:
            cmd += f"${len(arg)}\r\n{arg}\r\n"
        sock.sendall(cmd.encode())
        
        response = b''
        start = time.time()
        while time.time() - start < timeout:
            try:
                chunk = sock.recv(16384)
                if not chunk:
                    break
                response += chunk
                if b'\r\n' in response:
                    if response.startswith(b'$'):
                        parts = response.split(b'\r\n', 2)
                        if len(parts) >= 2:
                            try:
                                length = int(parts[0][1:])
                                if length <= 0:
                                    break
                                expected_len = len(parts[0]) + 2 + length + 2
                                if len(response) >= expected_len:
                                    break
                            except:
                                break
                    else:
                        break
            except socket.timeout:
                break
        return response.decode(errors='ignore')
    
    def worker(self, client_id, operations, value_sizes, test_id):
        sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        sock.connect((self.host, self.port))
        
        latencies = {'SET': [], 'GET': []}
        success = 0
        failed = 0
        
        for i in range(operations):
            value_size = value_sizes[i % len(value_sizes)]
            key = f"{test_id}_{client_id}_{i}"
            value = "v" * value_size
            
            start = time.time()
            response = self.send_command(sock, "SET", key, value)
            latency = (time.time() - start) * 1000
            latencies['SET'].append(latency)
            
            if '+OK' in response:
                success += 1
            else:
                failed += 1
            
            start = time.time()
            response = self.send_command(sock, "GET", key)
            latency = (time.time() - start) * 1000
            latencies['GET'].append(latency)
        
        sock.close()
        
        with self.lock:
            for op, lats in latencies.items():
                self.results[op].extend(lats)
            self.results['success'] += [success]
            self.results['failed'] += [failed]
    
    def run_test(self, clients, operations_per_client, value_sizes, test_name):
        test_id = str(uuid.uuid4())[:8]
        
        print(f"\n{'='*60}")
        print(f"测试: {test_name}")
        print(f"客户端数: {clients}, 每客户端操作数: {operations_per_client}")
        print(f"值大小: {value_sizes}")
        print(f"{'='*60}")
        
        self.results = defaultdict(list)
        
        threads = []
        start_time = time.time()
        
        for i in range(clients):
            t = threading.Thread(target=self.worker, args=(i, operations_per_client, value_sizes, test_id))
            threads.append(t)
            t.start()
        
        for t in threads:
            t.join(timeout=30)
        
        total_time = time.time() - start_time
        total_ops = clients * operations_per_client * 2
        
        print(f"\n结果:")
        print(f"  总耗时: {total_time:.2f} 秒")
        print(f"  总操作数: {total_ops}")
        print(f"  吞吐量: {total_ops/total_time:.2f} ops/sec")
        print(f"  成功: {sum(self.results['success'])}, 失败: {sum(self.results['failed'])}")
        
        for op in ['SET', 'GET']:
            if self.results[op]:
                lats = self.results[op]
                print(f"\n  {op} 延迟统计:")
                print(f"    平均: {statistics.mean(lats):.2f} ms")
                print(f"    中位数: {statistics.median(lats):.2f} ms")
                print(f"    P99: {sorted(lats)[int(len(lats)*0.99)]:.2f} ms")
        
        return {
            'throughput': total_ops/total_time,
            'avg_set': statistics.mean(self.results['SET']) if self.results['SET'] else 0,
            'avg_get': statistics.mean(self.results['GET']) if self.results['GET'] else 0,
            'success_rate': sum(self.results['success']) / (sum(self.results['success']) + sum(self.results['failed'])) * 100 if (sum(self.results['success']) + sum(self.results['failed'])) > 0 else 0,
        }

def main():
    tester = PerformanceTester()
    
    print("\n" + "="*60)
    print("多引擎路由性能测试")
    print("="*60)
    
    test_configs = [
        ("小数据 (64B)", [64]),
        ("中等数据 (1KB)", [1024]),
        ("大数据 (4KB)", [4096]),
        ("混合数据", [64, 1024, 4096]),
    ]
    
    all_results = {}
    
    for test_name, value_sizes in test_configs:
        result = tester.run_test(
            clients=5,
            operations_per_client=30,
            value_sizes=value_sizes,
            test_name=test_name
        )
        all_results[test_name] = result
        time.sleep(0.2)
    
    print("\n" + "="*60)
    print("性能对比汇总")
    print("="*60)
    print(f"\n{'测试项目':<20} {'吞吐量':<12} {'SET延迟':<12} {'GET延迟':<12} {'成功率':<10}")
    print("-"*68)
    for name, result in all_results.items():
        print(f"{name:<20} {result['throughput']:<12.0f} {result['avg_set']:<12.2f} {result['avg_get']:<12.2f} {result['success_rate']:<10.1f}%")

if __name__ == "__main__":
    main()
