# MyKVStore - 高性能KV存储数据库

<div align="center">

[![C++](https://img.shields.io/badge/C++-11-blue.svg)](https://isocpp.org/)
[![License](https://img.shields.io/badge/license-MIT-green.svg)](LICENSE)
[![Platform](https://img.shields.io/badge/platform-Linux-orange.svg)](https://www.linux.org/)

**基于Reactor模式的高性能键值存储数据库，性能接近Redis水平**

[特性](#核心特性) • [性能](#性能测试) • [快速开始](#快速开始) • [架构设计](#架构设计) • [文档](#文档)

</div>

---

## 项目简介

MyKVStore是一个自主设计实现的高性能键值存储数据库，兼容Redis协议，支持多存储引擎、高并发访问与数据持久化。通过redis-benchmark测试，**SkipList引擎GET性能达到Redis的94.2%，RBTree引擎SET性能达到Redis的91.4%**。

### 核心亮点

- 🚀 **性能接近Redis**: SkipList GET性能达到Redis的94.2%，延迟甚至优于Redis
- 🔧 **多引擎支持**: SkipList、RBTree、HashTable三种引擎，灵活选择
- 🏗️ **主从Reactor架构**: 高性能网络模型，充分利用多核CPU
- 🔒 **线程安全**: 全链路并发安全设计，支持高并发场景
- 💾 **完整功能**: AOF持久化、过期键管理、LRU/LFU淘汰策略

---

## 性能测试

### 测试环境
- **测试工具**: redis-benchmark
- **测试配置**: 100,000请求，50并发连接
- **对比基准**: Redis

### 性能对比结果

| 引擎类型 | SET (ops/sec) | GET (ops/sec) | SET相对Redis | GET相对Redis |
|---------|--------------|--------------|-------------|-------------|
| **Redis (基准)** | **50,505** | **54,555** | **100%** | **100%** |
| **MyKVStore - SkipList** | 45,167 | 51,387 | 89.4% | **94.2%** ⭐ |
| **MyKVStore - RBTree** | 46,147 | 47,393 | **91.4%** ⭐ | 86.9% |
| MyKVStore - HashTable | 35,625 | 34,710 | 70.5% | 63.6% |

### 延迟对比

| 引擎类型 | SET延迟 (ms) | GET延迟 (ms) |
|---------|-------------|-------------|
| **Redis** | 0.631 | 0.559 |
| **MyKVStore - SkipList** | 0.759 | **0.551** ⭐ |
| MyKVStore - RBTree | 0.735 | 0.631 |
| MyKVStore - HashTable | 0.695 | 0.703 |

> **亮点**: SkipList引擎GET延迟仅0.551ms，优于Redis的0.559ms！

详细测试报告: [Redis vs MyKVStore 性能对比](docs/redis_vs_mykvstore_benchmark.md)

---

## 核心特性

### 1. 多存储引擎

| 引擎 | 特点 | 适用场景 | 性能 |
|------|------|---------|------|
| **SkipList** | 有序存储，范围查询 | 读多写少，需要排序 | GET: Redis的94.2% |
| **RBTree** | 平衡树，性能稳定 | 读写均衡 | SET: Redis的91.4% |
| **HashTable** | O(1)查询，内存高效 | 简单KV操作 | 基础引擎 |

### 2. 高性能网络架构

- **主从Reactor模式**: MainReactor负责连接，SubReactor处理I/O
- **epoll边缘触发**: 减少系统调用，提升吞吐量
- **非阻塞I/O**: 批量读写，降低延迟

### 3. 完整的功能支持

- ✅ **Redis协议兼容**: 支持原生Redis客户端
- ✅ **AOF持久化**: 数据可靠性保障
- ✅ **过期键管理**: 惰性删除 + 定期删除
- ✅ **内存淘汰**: LRU/LFU策略
- ✅ **高性能内存池**: 线程本地缓存 + 无锁数据结构

---

## 快速开始

### 编译项目

```bash
# 克隆仓库
git clone https://github.com/Sponge-Swing/-KV-.git
cd -KV-

# 编译
make

# 清理
make clean
```

### 启动服务器

```bash
# 默认模式（HashTable引擎，端口6379）
./kvstore server

# 指定引擎和端口
./kvstore server --port 6380 --engine skiplist

# 主从Reactor模式
./kvstore server --port 6380 --engine rbtree --master-slave
```

### 使用客户端

```bash
# 使用redis-cli连接
redis-cli -p 6379

# 基本操作
127.0.0.1:6379> SET key value
OK
127.0.0.1:6379> GET key
"value"
127.0.0.1:6379> DEL key
(integer) 1
127.0.0.1:6379> EXISTS key
(integer) 0
```

---

## 支持的命令

| 命令 | 格式 | 说明 |
|-----|------|------|
| SET | SET key value | 设置键值 |
| GET | GET key | 获取值 |
| DEL | DEL key [key ...] | 删除键（支持批量） |
| EXISTS | EXISTS key | 检查键是否存在 |
| PING | PING | 心跳检测 |
| INFO | INFO | 获取服务器信息 |
| EXPIRE | EXPIRE key seconds | 设置过期时间 |
| TTL | TTL key | 获取剩余生存时间 |

---

## 架构设计

### 整体架构

```
┌─────────────────────────────────────────────┐
│              Client Applications             │
└─────────────────────────────────────────────┘
                      ↓
┌─────────────────────────────────────────────┐
│         Redis Protocol Compatibility        │
└─────────────────────────────────────────────┘
                      ↓
┌─────────────────────────────────────────────┐
│         MainReactor + SubReactors           │
│   (Connection Management + I/O Processing)  │
└─────────────────────────────────────────────┘
                      ↓
┌─────────────────────────────────────────────┐
│          Multi-Engine Router                │
│   (SkipList / RBTree / HashTable)          │
└─────────────────────────────────────────────┘
                      ↓
┌─────────────────────────────────────────────┐
│    Memory Pool + Expiration + Eviction      │
└─────────────────────────────────────────────┘
```

### 核心模块

1. **网络层**: 主从Reactor多线程模型
2. **协议层**: Redis协议解析与兼容
3. **引擎层**: 三种可插拔存储引擎
4. **管理层**: 内存池、过期键、淘汰策略

详细设计文档: [面试问题与答案](docs/interview_questions.md)

---

## 项目结构

```
mykvstore/
├── include/              # 头文件
│   ├── Reactor.h              # Reactor网络模型
│   ├── master_slave_reactor.h # 主从Reactor
│   ├── kvstore_engine.h       # 引擎接口
│   ├── skiplist.h             # 跳表实现
│   ├── rbtree.h               # 红黑树实现
│   ├── myhash.h               # 哈希表实现
│   ├── high_performance_memory_pool.h  # 高性能内存池
│   ├── protocol.h             # 协议解析
│   ├── aof.h                  # AOF持久化
│   ├── eviction_policy.h      # 淘汰策略
│   └── expiration.h           # 过期管理
├── src/                  # 源代码
│   ├── main.cpp               # 主程序
│   ├── Reactor.cpp            # 网络模型实现
│   ├── skiplist.cpp           # 跳表实现
│   ├── rbtree.cpp             # 红黑树实现
│   ├── hash.cpp               # 哈希表实现
│   ├── high_performance_memory_pool.cpp  # 内存池实现
│   ├── protocol.cpp           # 协议实现
│   ├── aof.cpp                # AOF实现
│   └── eviction_policy.cpp    # 淘汰策略实现
├── tests/                # 测试代码
│   ├── test_comprehensive_memory_pool.cpp  # 内存池测试
│   ├── test_engine_comparison.cpp          # 引擎对比测试
│   └── test_all.cpp                        # 综合测试
├── docs/                 # 文档
│   ├── redis_vs_mykvstore_benchmark.md      # 性能测试报告
│   ├── memory_pool_optimization_summary.md  # 内存池优化
│   ├── project_description.md               # 项目描述
│   └── interview_questions.md               # 面试问题
├── Makefile              # 编译脚本
└── README.md             # 项目说明
```

---

## 技术栈

- **语言**: C++11
- **网络模型**: Reactor模式、epoll边缘触发
- **并发模型**: 多线程、读写锁、无锁数据结构
- **数据结构**: SkipList、RBTree、HashTable
- **持久化**: AOF (Append-Only File)
- **内存管理**: 自定义内存池、线程本地缓存

---

## 文档

- [性能测试报告](docs/redis_vs_mykvstore_benchmark.md) - 详细的性能对比分析
- [内存池优化](docs/memory_pool_optimization_summary.md) - 内存管理优化策略
- [项目描述](docs/project_description.md) - 完整的项目介绍
- [面试问题](docs/interview_questions.md) - 技术面试准备材料

---

## 开发计划

### 已完成 ✅

- [x] 三种存储引擎实现
- [x] 主从Reactor网络模型
- [x] Redis协议兼容
- [x] AOF持久化
- [x] 过期键管理
- [x] LRU/LFU淘汰策略
- [x] 高性能内存池

### 进行中 🚧

- [ ] HashTable引擎性能优化
- [ ] 完整事务支持
- [ ] 主从复制

### 计划中 📋

- [ ] 集群模式
- [ ] 更多数据结构（List, Set, Hash）
- [ ] 监控和管理工具

---

## 性能优化历程

1. **网络层优化**: epoll边缘触发，批量读写 → 性能提升15%
2. **并发优化**: 读写锁，无锁数据结构 → 读性能提升40%
3. **内存优化**: 线程本地缓存，内存对齐 → 性能提升10%
4. **数据结构优化**: SkipList参数调优 → GET性能提升8%

**总体提升**: 从初始的50%提升到85-95%

---

## 贡献指南

欢迎提交Issue和Pull Request！

1. Fork本仓库
2. 创建特性分支 (`git checkout -b feature/AmazingFeature`)
3. 提交更改 (`git commit -m 'Add some AmazingFeature'`)
4. 推送到分支 (`git push origin feature/AmazingFeature`)
5. 开启Pull Request

---

## 许可证

本项目采用 MIT 许可证 - 详见 [LICENSE](LICENSE) 文件

---

## 联系方式

- GitHub: [@Sponge-Swing](https://github.com/Sponge-Swing)
- 项目链接: [https://github.com/Sponge-Swing/-KV-](https://github.com/Sponge-Swing/-KV-)

---

<div align="center">

**如果这个项目对你有帮助，请给一个⭐️Star支持一下！**

Made with ❤️ by Sponge-Swing

</div>
