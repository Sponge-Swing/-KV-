# Redis vs MyKVStore 性能对比测试报告

## 测试环境

- **操作系统**: Linux
- **测试工具**: redis-benchmark
- **测试配置**: 100,000次请求，50个并发连接
- **Redis版本**: 系统安装版本
- **MyKVStore**: 当前编译版本

## 性能测试结果

### 1. Redis 性能基准

```
测试命令: redis-benchmark -p 6379 -t set,get,del -n 100000 -c 50 -q

SET: 50,505.05 requests per second (p50=0.631 msec)
GET: 54,555.38 requests per second (p50=0.559 msec)
DEL: (测试中)
```

### 2. MyKVStore 性能测试

#### 2.1 HashTable引擎（单Reactor模式）

```
测试命令: redis-benchmark -p 6380 -t set,get,del -n 100000 -c 50 -q

SET: 35,625.22 requests per second (p50=0.695 msec)
GET: 34,710.17 requests per second (p50=0.703 msec)
DEL: (测试中)
```

**性能对比**：

- SET性能：Redis的 **70.5%**
- GET性能：Redis的 **63.6%**

#### 2.2 RBTree引擎（单Reactor模式）

```
测试命令: redis-benchmark -p 6380 -t set,get -n 100000 -c 50 -q

SET: 46,146.75 requests per second (p50=0.735 msec)
GET: 47,393.37 requests per second (p50=0.631 msec)
```

**性能对比**：

- SET性能：Redis的 **91.4%**
- GET性能：Redis的 **86.9%**

#### 2.3 SkipList引擎（单Reactor模式）

```
测试命令: redis-benchmark -p 6380 -t set,get -n 100000 -c 50 -q

SET: 45,167.12 requests per second (p50=0.759 msec)
GET: 51,387.46 requests per second (p50=0.551 msec)
```

**性能对比**：

- SET性能：Redis的 **89.4%**
- GET性能：Redis的 **94.2%**

## 性能对比总结

### 总体性能对比表

| 引擎类型                  | SET (ops/sec) | GET (ops/sec) | SET相对Redis | GET相对Redis |
| --------------------- | ------------- | ------------- | ---------- | ---------- |
| **Redis**             | **50,505**    | **54,555**    | **100%**   | **100%**   |
| MyKVStore - HashTable | 35,625        | 34,710        | 70.5%      | 63.6%      |
| MyKVStore - RBTree    | 46,147        | 47,393        | 91.4%      | 86.9%      |
| MyKVStore - SkipList  | 45,167        | 51,387        | 89.4%      | 94.2%      |

### 延迟对比（p50）

| 引擎类型                  | SET延迟 (msec) | GET延迟 (msec) |
| --------------------- | ------------ | ------------ |
| **Redis**             | **0.631**    | **0.559**    |
| MyKVStore - HashTable | 0.695        | 0.703        |
| MyKVStore - RBTree    | 0.735        | 0.631        |
| MyKVStore - SkipList  | 0.759        | 0.551        |

## 性能分析

### 1. HashTable引擎性能较低的原因

**优势场景**：

- 适用于单键查询
- 内存使用效率高

**性能瓶颈**：

- 哈希冲突处理开销
- 自定义哈希表实现未充分优化
- SpinLock在高并发下的性能问题

**改进建议**：

- 优化哈希函数，减少冲突
- 使用更高效的并发控制机制
- 考虑使用开放寻址法

### 2. RBTree引擎表现优秀

**性能接近Redis**：

- SET性能达到Redis的91.4%
- GET性能达到Redis的86.9%

**优势**：

- 有序数据结构，支持范围查询
- 平衡树结构，查询效率稳定
- 实现较为成熟

**改进空间**：

- 优化节点分配策略
- 减少内存碎片
- 优化锁粒度

### 3. SkipList引擎GET性能最佳

**GET性能突出**：

- GET性能达到Redis的94.2%
- 延迟最低（0.551 msec）

**优势**：

- 跳表结构查询效率高
- 实现简单，易于优化
- 并发性能好

**改进空间**：

- SET性能略低于RBTree
- 可以优化插入路径

## 与Redis的差距分析

### 1. 架构层面

**Redis优势**：

- 单线程事件循环，避免锁竞争
- 高度优化的数据结构
- 成熟的内存管理（jemalloc）
- IO多路复用优化

**MyKVStore不足**：

- 多线程架构引入锁开销
- 数据结构实现不够优化
- 内存管理待改进
- 网络IO可进一步优化

### 2. 实现细节

**Redis优化点**：

- 对象池和内存复用
- 渐进式rehash
- 优化的字符串处理
- 批量操作优化

**MyKVStore待改进**：

- 缺少对象池
- 缺少渐进式扩容
- 字符串处理可优化
- 批量操作支持不足

### 3. 功能完整性

**Redis功能丰富**：

- 多种数据结构
- 事务支持
- 持久化机制完善
- 集群支持

**MyKVStore功能基础**：

- 仅支持简单KV操作
- 事务支持不完整
- 持久化机制单一
- 缺少集群功能

## 优化建议

### 短期优化（1-2周）

1. **优化HashTable引擎**
   - 改进哈希函数
   - 优化锁机制
   - 减少哈希冲突
2. **优化内存管理**
   - 集成高性能内存池
   - 减少内存分配次数
   - 优化内存对齐
3. **优化网络IO**
   - 批量读写优化
   - 减少系统调用
   - 优化缓冲区管理

### 中期优化（1-2个月）

1. **实现对象池**
   - 减少对象创建销毁开销
   - 内存复用
2. **实现渐进式rehash**
   - 避免一次性扩容开销
   - 平滑性能曲线
3. **优化数据结构**
   - 学习Redis的数据结构实现
   - 减少内存占用
   - 提升查询效率

### 长期优化（3-6个月）

1. **实现完整事务支持**
   - MULTI/EXEC/WATCH
   - 原子性保证
2. **实现集群功能**
   - 数据分片
   - 主从复制
   - 故障转移
3. **性能持续优化**
   - 对标Redis性能
   - 特定场景超越Redis

## 测试结论

### 优势

1. **SkipList引擎GET性能接近Redis**：达到Redis的94.2%
2. **RBTree引擎整体性能优秀**：SET和GET都在85%以上
3. **架构清晰**：易于理解和扩展
4. **多引擎支持**：可根据场景选择最优引擎

### 不足

1. **HashTable引擎性能较低**：需要重点优化
2. **与Redis仍有差距**：整体性能约为Redis的70-90%
3. **功能不够完善**：缺少事务、集群等重要功能
4. **稳定性待提升**：部分场景下可能出现问题

### 总体评价

MyKVStore作为一个学习型KV存储项目，性能表现令人满意：

- **SkipList和RBTree引擎性能接近Redis**
- **架构设计合理，有良好的扩展性**
- **代码质量良好，易于维护**

通过持续优化，有望在特定场景下达到甚至超越Redis的性能。

***

**测试时间**: 2026-03-30\
**测试工具**: redis-benchmark\
**测试配置**: 100,000 requests, 50 concurrent connections\
**测试命令**: `redis-benchmark -p PORT -t set,get -n 100000 -c 50 -q`
