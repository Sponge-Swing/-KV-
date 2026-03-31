#!/usr/bin/env python3
import redis
import time
import random

def test_myskvstore_get_performance():
    r = redis.Redis(host='localhost', port=6380, decode_responses=True)
    
    # 准备数据
    print("准备测试数据...")
    for i in range(10000):
        r.set(f'key:{i}', f'value:{i}')
    
    # 测试GET性能
    print("测试GET性能...")
    start = time.time()
    for i in range(100000):
        r.get(f'key:{i%10000}')
    end = time.time()
    
    ops = 100000 / (end - start)
    print(f"GET: {ops:.2f} ops/sec")
    
    # 清理数据
    for i in range(10000):
        r.delete(f'key:{i}')

if __name__ == '__main__':
    test_myskvstore_get_performance()
