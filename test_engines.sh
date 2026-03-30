#!/bin/bash

echo "=========================================="
echo "  50并发性能测试 - 三种存储引擎对比"
echo "  Master-Slave Reactor Mode"
echo "=========================================="
echo ""
echo "测试配置:"
echo "  - 模式: Master-Slave Reactor (4 SubReactors)"
echo "  - 并发客户端: 50"
echo "  - 操作数: 100,000"
echo "  - 引擎: HashTable, SkipList, RBTree"
echo ""

KVSTORE_CMD="./kvstore"
PORT=6380
REDIS_PORT=6379

test_engine() {
    local engine=$1
    local port=$2
    
    echo "=== 测试 $engine 引擎 ==="
    
    # 停止旧服务
    pkill -9 -f "kvstore server" 2>/dev/null
    sleep 1
    
    # 启动新服务
    $KVSTORE_CMD server $port --master-slave --engine=$engine > /tmp/kvstore_${engine}.log 2>&1 &
    sleep 2
    
    # 检查服务是否启动
    if ! ps aux | grep -q "[k]vstore server $port"; then
        echo "错误: $engine 引擎启动失败"
        cat /tmp/kvstore_${engine}.log
        return
    fi
    
    echo "服务器已启动: $engine (port $port)"
    
    # SET 测试
    echo -n "  SET: "
    redis-benchmark -p $port -t set -n 100000 -c 50 -q 2>&1 | grep "SET:" | awk '{print $2}'
    
    # GET 测试
    echo -n "  GET: "
    redis-benchmark -p $port -t get -n 100000 -c 50 -q 2>&1 | grep "GET:" | awk '{print $2}'
    
    echo ""
}

# 测试 Redis 作为基准
echo "=== 测试 Redis (基准) ==="
echo -n "  SET: "
redis-benchmark -p $REDIS_PORT -t set -n 100000 -c 50 -q 2>&1 | grep "SET:" | awk '{print $2}'
echo -n "  GET: "
redis-benchmark -p $REDIS_PORT -t get -n 100000 -c 50 -q 2>&1 | grep "GET:" | awk '{print $2}'
echo ""

# 测试三种引擎
test_engine "hashtable" 6380
test_engine "skiplist" 6380
test_engine "rbtree" 6380

# 清理
pkill -9 -f "kvstore server" 2>/dev/null

echo "=========================================="
echo "  测试完成"
echo "=========================================="
