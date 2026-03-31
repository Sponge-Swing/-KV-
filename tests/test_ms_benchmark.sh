#!/bin/bash

echo "=========================================="
echo "  50并发性能测试 - 主从Reactor模式"
echo "  MyKVStore vs Redis"
echo "=========================================="
echo ""
echo "测试配置:"
echo "  - 模式: Master-Slave Reactor (4 SubReactors)"
echo "  - 并发客户端: 50"
echo "  - 操作数: 100,000"
echo ""

# 存储结果
declare -a ms_set_results
declare -a ms_get_results
declare -a redis_set_results
declare -a redis_get_results

for i in 1 2 3; do
    echo "=== 第 $i 轮测试 ==="
    
    # MyKVStore SET
    result=$(redis-benchmark -p 6380 -t set -n 100000 -c 50 -q 2>&1 | grep "SET:" | awk '{print $2}')
    ms_set_results+=($result)
    echo "  MyKVStore SET: $result req/sec"
    
    # MyKVStore GET
    result=$(redis-benchmark -p 6380 -t get -n 100000 -c 50 -q 2>&1 | grep "GET:" | awk '{print $2}')
    ms_get_results+=($result)
    echo "  MyKVStore GET: $result req/sec"
    
    # Redis SET
    result=$(redis-benchmark -p 6379 -t set -n 100000 -c 50 -q 2>&1 | grep "SET:" | awk '{print $2}')
    redis_set_results+=($result)
    echo "  Redis SET: $result req/sec"
    
    # Redis GET
    result=$(redis-benchmark -p 6379 -t get -n 100000 -c 50 -q 2>&1 | grep "GET:" | awk '{print $2}')
    redis_get_results+=($result)
    echo "  Redis GET: $result req/sec"
    
    echo ""
done

# 计算平均值
ms_set_avg=$(echo "${ms_set_results[@]}" | awk '{sum=0; for(i=1;i<=NF;i++) sum+=$i; print int(sum/NF)}')
ms_get_avg=$(echo "${ms_get_results[@]}" | awk '{sum=0; for(i=1;i<=NF;i++) sum+=$i; print int(sum/NF)}')
redis_set_avg=$(echo "${redis_set_results[@]}" | awk '{sum=0; for(i=1;i<=NF;i++) sum+=$i; print int(sum/NF)}')
redis_get_avg=$(echo "${redis_get_results[@]}" | awk '{sum=0; for(i=1;i<=NF;i++) sum+=$i; print int(sum/NF)}')

# 计算提升百分比
set_diff=$(echo "scale=1; (($ms_set_avg - $redis_set_avg) / $redis_set_avg) * 100" | bc)
get_diff=$(echo "scale=1; (($ms_get_avg - $redis_get_avg) / $redis_get_avg) * 100" | bc)

echo "=========================================="
echo "  性能测试结果汇总"
echo "=========================================="
echo ""
printf "%-12s %-18s %-18s %-12s\n" "操作" "MyKVStore" "Redis" "性能差异"
echo "--------------------------------------------------------"
printf "%-12s %-18s %-18s %+10.1f%%\n" "SET" "${ms_set_avg} req/sec" "${redis_set_avg} req/sec" "$set_diff"
printf "%-12s %-18s %-18s %+10.1f%%\n" "GET" "${ms_get_avg} req/sec" "${redis_get_avg} req/sec" "$get_diff"
echo ""
echo "=========================================="
echo "  测试完成"
echo "=========================================="
