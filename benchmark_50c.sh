#!/bin/bash

echo "=========================================="
echo "  50并发性能测试报告"
echo "  MyKVStore vs Redis"
echo "=========================================="
echo ""
echo "测试配置:"
echo "  - 并发客户端数: 50"
echo "  - 每个测试操作数: 50,000"
echo "  - 测试轮次: 3轮取平均"
echo ""

# 存储结果
declare -a kvstore_get_results
declare -a kvstore_set_results
declare -a redis_get_results
declare -a redis_set_results

echo "=== 开始测试 ==="
echo ""

for i in 1 2 3; do
    echo "--- 第 $i 轮测试 ---"
    
    # MyKVStore GET
    result=$(redis-benchmark -p 6380 -t get -n 50000 -c 50 -q 2>&1 | grep "GET:" | awk '{print $2}')
    kvstore_get_results+=($result)
    echo "  MyKVStore GET: $result req/sec"
    
    # MyKVStore SET
    result=$(redis-benchmark -p 6380 -t set -n 50000 -c 50 -q 2>&1 | grep "SET:" | awk '{print $2}')
    kvstore_set_results+=($result)
    echo "  MyKVStore SET: $result req/sec"
    
    # Redis GET
    result=$(redis-benchmark -p 6379 -t get -n 50000 -c 50 -q 2>&1 | grep "GET:" | awk '{print $2}')
    redis_get_results+=($result)
    echo "  Redis GET: $result req/sec"
    
    # Redis SET
    result=$(redis-benchmark -p 6379 -t set -n 50000 -c 50 -q 2>&1 | grep "SET:" | awk '{print $2}')
    redis_set_results+=($result)
    echo "  Redis SET: $result req/sec"
    
    echo ""
done

# 计算平均值
kvstore_get_avg=$(echo "${kvstore_get_results[@]}" | awk '{sum=0; for(i=1;i<=NF;i++) sum+=$i; print sum/NF}')
kvstore_set_avg=$(echo "${kvstore_set_results[@]}" | awk '{sum=0; for(i=1;i<=NF;i++) sum+=$i; print sum/NF}')
redis_get_avg=$(echo "${redis_get_results[@]}" | awk '{sum=0; for(i=1;i<=NF;i++) sum+=$i; print sum/NF}')
redis_set_avg=$(echo "${redis_set_results[@]}" | awk '{sum=0; for(i=1;i<=NF;i++) sum+=$i; print sum/NF}')

# 计算提升百分比
get_improvement=$(echo "scale=1; (($kvstore_get_avg - $redis_get_avg) / $redis_get_avg) * 100" | bc)
set_improvement=$(echo "scale=1; (($kvstore_set_avg - $redis_set_avg) / $redis_set_avg) * 100" | bc)

echo "=========================================="
echo "  性能测试结果汇总"
echo "=========================================="
echo ""
printf "%-15s %-20s %-20s %-15s\n" "操作" "MyKVStore" "Redis" "性能差异"
echo "------------------------------------------------------------"
printf "%-15s %-20s %-20s %+-14.1f%%\n" "GET" "${kvstore_get_avg%.*} req/sec" "${redis_get_avg%.*} req/sec" "$get_improvement"
printf "%-15s %-20s %-20s %+-14.1f%%\n" "SET" "${kvstore_set_avg%.*} req/sec" "${redis_set_avg%.*} req/sec" "$set_improvement"
echo ""
echo "=========================================="
echo "  测试完成"
echo "=========================================="
