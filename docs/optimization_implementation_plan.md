# MyKVStore 系统优化与重构实施计划

版本: 1.0
日期: 2025-03-29
状态: 待确认

## 一、概述

本文档详细描述了 MyKVStore 系统的六大优化方向，包括技术方案、实施步骤、风险评估和性能目标。

## 二、优化方向详细设计

### 1. Reactor 模型重构（主从 Reactor 架构）

#### 1.1 当前架构问题
- 单线程处理所有连接，性能瓶颈
- 无法利用多核 CPU 优势
- 高并发场景下吞吐量受限

#### 1.2 目标架构
```
主 Reactor (MainReactor)
├── 监听服务器 socket (listenfd)
├── 接受新连接
└── 分配连接给从 Reactor
    │
从 Reactor (SubReactor) [多个实例]
├── 处理已建立连接的 I/O 事件
├── 读写数据
└── 业务逻辑处理
```

#### 1.3 实现方案

**文件结构**:
- `include/main_reactor.h` - 主 Reactor 头文件
- `include/sub_reactor.h` - 从 Reactor 头文件
- `src/main_reactor.cpp` - 主 Reactor 实现
- `src/sub_reactor.cpp` - 从 Reactor 实现

**关键类设计**:
```cpp
class MainReactor {
private:
    int listenfd_;
    int epollFd_;
    std::vector<std::unique_ptr<SubReactor>> subReactors_;
    std::atomic<int> nextReactor_{0};
    std::thread thread_;
    
public:
    void start();
    void stop();
    void acceptConnection();
    void distributeConnection(int fd);
};

class SubReactor {
private:
    int epollFd_;
    std::thread thread_;
    std::unordered_map<int, std::shared_ptr<Connection>> connections_;
    std::mutex mutex_;
    
public:
    void start();
    void stop();
    void addConnection(int fd);
    void removeConnection(int fd);
    void handleEvents();
};
```

**线程安全机制**:
- 使用 `std::mutex` 保护共享数据
- 使用 `std::condition_variable` 实现线程同步
- 使用 `std::atomic` 实现无锁计数
- 使用线程安全的队列进行连接分发

#### 1.4 实施步骤
1. 创建 `MainReactor` 类框架
2. 创建 `SubReactor` 类框架
3. 实现连接分发机制
4. 实现线程池管理
5. 迁移现有连接处理逻辑
6. 测试与验证

7. 性能对比测试

#### 1.5 预期收益
- 并发处理能力提升 3-5 倍
- CPU 利用率提升 200%
- 延迟降低 30%

---

### 2. 批量操作优化

#### 2.1 当前问题
- 每个请求都需要完整的协议解析
- 频繁的序列化/反序列化开销
- 网络传输效率低

#### 2.2 目标方案
- 实现请求批量收集
- 实现响应批量发送
- 智能批量大小调整
- 超时触发机制

#### 2.3 实现方案

**批量处理器设计**:
```cpp
class BatchProcessor {
private:
    std::queue<Request> requestBatch_;
    std::queue<Response> responseBatch_;
    size_t batchSize_{100};
    std::chrono::milliseconds timeout_{10};
    std::mutex mutex_;
    std::condition_variable cv_;
    
public:
    void addRequest(const Request& req);
    void processBatch();
    void sendBatch();
    void setTimeout(std::chrono::milliseconds ms);
    void setBatchSize(size_t size);
};
```

**批量策略**:
- 默认批量大小: 100 个请求
- 默认超时: 10ms
- 动态调整: 根据负载自动调整批量大小
- 紧急处理: 高优先级请求立即处理

#### 2.4 实施步骤
1. 创建 `BatchProcessor` 类
2. 修改协议解析器支持批量模式
3. 实现批量发送机制
4. 添加超时处理逻辑
5. 实现动态调整算法
6. 测试与验证

#### 2.5 预期收益
- 协议解析开销降低 50%
- 吞吐量提升 20%
- CPU 使用率降低 15%

---

### 3. 智能路由功能升级

#### 3.1 当前问题
- 路由逻辑简单
- 不支持动态节点发现
- 缺乏故障转移机制

- 配置更新不便

#### 3.2 目标方案
- 参考 Redis Cluster 的路由实现
- 支持动态节点发现
- 实现故障转移
- 支持配置热更新

#### 3.3 实现方案

**集群路由设计**:
```cpp
class ClusterRouter {
private:
    std::map<std::string, NodeInfo> nodes_;
    std::hash<std::string> hashFunction_;
    std::mutex mutex_;
    
public:
    void addNode(const std::string& id, const NodeInfo& info);
    void removeNode(const std::string& id);
    std::string route(const std::string& key);
    void updateConfig();
    void healthCheck();
};
```

**一致性哈希算法**:
- 使用 CRC16 或 CRC32 屈希函数
- 虚拟节点数量: 每个物理节点对应 150 个虚拟节点
- 支持动态扩缩容

**故障转移机制**:
- 心跳检测: 每秒检查节点状态
- 自动故障转移: 检测到故障后自动迁移数据
- 数据复制: 支持主从复制

#### 3.4 实施步骤
1. 创建 `ClusterRouter` 类框架
2. 实现一致性哈希算法
3. 实现节点健康检查
4. 实现故障转移机制
5. 添加配置管理
6. 测试与验证

#### 3.5 预期收益
- 路由准确性提升 100%
- 故障恢复时间降低 90%
- 配置更新延迟降低 80%

---

### 4. 协议优化（二进制协议）

#### 4.1 当前问题
- 文本协议解析开销大
- 网络传输带宽占用高
- 序列化/反序列化效率低

#### 4.2 目标方案
- 设计高效的二进制协议
- 实现快速序列化/反序列化
- 降低网络带宽占用
- 保持向后兼容性

#### 4.3 实现方案

**二进制协议格式**:
```
请求格式:
┌── Magic Number (4 bytes): 0x4D59544
├── Version (1 byte)
├── Command Type (1 byte)
├── Key Length (4 bytes)
├── Key Data (variable)
└── Value Length (4 bytes)
    └── Value Data (variable)

响应格式:
┌── Magic Number (4 bytes): 0x4D59545
├── Status (1 byte): 0x00=success, 0x01=error
├── Data Length (4 bytes)
└── Data (variable)
```

**序列化实现**:
```cpp
class BinaryProtocol {
public:
    static std::vector<char> serialize(const Request& req);
    static Request deserialize(const char* data, size_t len);
    static std::vector<char> serialize(const Response& resp);
    static Response deserializeResponse(const char* data, size_t len);
};
```

**AOF 优化**:
- 批量写入: 累积 1000 条记录后写入
- 定期 fsync: 每秒执行一次 fsync
- AOF 重写: 文件大小超过 64MB 时触发重写
- 压缩支持: 可选的 AOF 文件压缩

#### 4.4 实施步骤
1. 设计二进制协议格式
2. 创建 `BinaryProtocol` 类
3. 实现序列化/反序列化方法
4. 修改协议解析器支持二进制模式
5. 优化 AOF 写入策略
6. 实现 AOF 重写机制
7. 测试与验证

#### 4.5 预期收益
- 序列化开销降低 70%
- 网络带宽占用降低 60%
- AOF 写入性能提升 50%

---

### 5. 内存管理优化

#### 5.1 当前问题
- 内存分配策略简单
- 内存碎片较多
- 复用率不高
- 缺乏内存监控

#### 5.2 目标方案
- 实现智能内存分配策略
- 减少内存碎片
- 提高内存复用率
- 添加内存使用统计

#### 5.3 实现方案

**内存池优化**:
```cpp
class OptimizedMemoryPool {
private:
    std::unordered_map<void*, MemoryBlock*> blockMap_; // O(1) 查找
    std::vector<std::list<MemoryBlock*>> freeBlocks_;
    std::mutex mutex_;
    MemoryStats stats_;
    
public:
    void* alloc(size_t size);
    void free(void* ptr);
    void defragment(); // 内存碎片整理
    MemoryStats getStats() const;
};
```

**智能分配策略**:
- 小对象（<256B）: 使用固定大小池
- 中等对象（256B-4KB）: 使用可变大小池
- 大对象（>4KB）: 直接系统分配
- 自动碎片整理: 定期执行碎片整理

**内存监控**:
- 实时内存使用统计
- 内存分配热点分析
- 内存泄漏检测
- 内存使用趋势预测

#### 5.4 实施步骤
1. 优化 `MemoryPool` 类
2. 添加哈希表加速查找
3. 实现内存碎片整理
4. 添加内存监控功能
5. 实现智能分配策略
6. 测试与验证

#### 5.5 预期收益
- 内存碎片降低 60%
- 内存分配性能提升 40%
- 内存利用率提升 25%

---

### 6. 缓存策略优化

#### 6.1 当前问题
- 无热点数据缓存
- GET 请求全部穿透到存储层
- 缓存命中率低
- 缺乏缓存管理

#### 6.2 目标方案
- 实现热点数据缓存
- 设计高效的缓存淘汰算法
- 实现缓存更新机制
- 保证缓存一致性

#### 6.3 实现方案

**热点缓存设计**:
```cpp
class HotCache {
private:
    std::unordered_map<std::string, CacheEntry> cache_;
    std::list<std::string> lruList_;
    size_t maxSize_;
    std::mutex mutex_;
    CacheStats stats_;
    
public:
    std::optional<std::string> get(const std::string& key);
    void put(const std::string& key, const std::string& value);
    void invalidate(const std::string& key);
    void clear();
    CacheStats getStats() const;
};
```

**缓存策略**:
- 淘汰算法: LRU（最近最少使用）
- 缓存大小: 可配置，默认 10000 条记录
- 更新策略: 写穿透（Write-Through）
- 过期策略: 支持 TTL，默认 300 秒

**缓存一致性**:
- 写穿透: 更新数据时同时更新缓存
- 失效机制: 删除数据时使缓存失效
- 定期刷新: 每小时刷新热点数据

#### 6.4 实施步骤
1. 创建 `HotCache` 类
2. 实现 LRU 淘汰算法
3. 实现缓存更新机制
4. 集成到存储引擎
5. 添加缓存统计
6. 测试与验证

#### 6.5 预期收益
- 缓存命中率: 80%+
- GET 请求性能提升 300%
- 后端存储压力降低 80%

---

## 三、实施计划

### 阶段一：基础架构重构（第 1-2 周）
- Reactor 模型重构
- 批量操作优化

### 阶段二：性能优化（第 3-4 周）
- 协议优化
- 内存管理优化

### 阶段三：高级功能（第 5-6 周）
- 缓存策略优化
- 智能路由升级

### 阶段四：测试与验证（第 7-8 周）
- 单元测试
- 集成测试
- 性能测试
- 压力测试

---

## 四、性能目标

### 4.1 吞吐量目标
- SET 操作 QPS: 从 45,000 提升至 55,000+
- GET 操作 QPS: 从 47,000 提升至 60,000+
- DEL 操作 QPS: 从 47,000 提升至 55,000+

### 4.2 延迟目标
- P50 延迟: 从 0.67ms 降低到 0.45ms
- P99 延迟: 从 0.8ms 降低到 0.5ms

### 4.3 资源使用目标
- CPU 使用率: 降低 20%
- 内存使用: 降低 20%
- 网络带宽: 降低 60%

---

## 五、风险评估

### 5.1 技术风险
- 多线程并发问题: 麀要充分的线程安全测试
- 性能回退风险: 每次修改后进行性能对比测试
- 兼容性问题: 保持协议向后兼容

### 5.2 实施风险
- 开发周期长: 预计 8 周，可能影响项目进度
- 测试复杂度高: 需要全面的测试覆盖
- 文档更新: 需要更新相关文档

### 5.3 缓解措施
- 分阶段实施: 每个阶段独立测试验证
- 性能监控: 实时监控性能指标
- 回滚机制: 保留旧版本代码，支持快速回滚

---

## 六、测试计划

### 6.1 单元测试
- 每个新类和独立测试
- 线程安全测试
- 性能基准测试

### 6.2 集成测试
- 整体功能测试
- 兼容性测试
- 稳定性测试

### 6.3 性能测试
- 使用 redis-benchmark 进行对比测试
- 高并发压力测试
- 长时间稳定性测试

---

## 七、文档更新计划

### 7.1 技术文档
- 架构设计文档
- API 文档
- 性能优化文档

### 7.2 用户文档
- 部署指南
- 配置说明
- 性能调优指南

---

## 八、确认事项

在开始实施前，需要确认以下事项：

1. **优先级确认**: 是否按照上述顺序实施？是否有需要调整的优先级？
2. **资源分配**: 是否有足够的开发资源（时间、人力）？
3. **风险接受度**: 是否接受可能的性能回退风险？
4. **测试环境**: 是否有独立的测试环境？
5. **回滚策略**: 是否需要保留旧版本代码？

请确认后即可开始实施。
