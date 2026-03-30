#!/usr/bin/env python3
import redis
import time
import random

def test_zscore_performance():
    r = redis.Redis(host='localhost', port=6379, decode_responses=True)
    
    # 准备数据
    print("准备测试数据...")
    for i in range(10000):
        r.zadd(f'zset:test:{i%100}', {f'element:{i}': random.random() * 1000})
    
    # 测试ZSCORE性能
    print("测试ZSCORE性能...")
    start = time.time()
    for i in range(100000):
        r.zscore(f'zset:test:{i%100}', f'element:{i%10000}')
    end = time.time()
    
    ops = 100000 / (end - start)
    print(f"ZSCORE: {ops:.2f} ops/sec")
    
    # 清理数据
    for i in range(100):
        r.delete(f'zset:test:{i}')

if __name__ == '__main__':
    test_zscore_performance()
