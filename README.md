# MyKVStore

#### 基于Reactor模式的高性能KV存储数据库

支持多种内存数据结构（跳表、红黑树、哈希表），持久化机制采用AOF，支持过期键管理和淘汰策略。

# 编译方法

```shell
cd /home/wt/code/mykvstore
make
```

# 程序运行

```shell
# 服务端模式（默认端口6379）
./kvstore server [port]

# 客户端模式
./kvstore client [host] [port]
```

# 支持的数据结构

| 数据结构 | 引擎类型 | 说明 |
|---------|---------|------|
| 跳表 | SKIPLIST | 适用于有序范围查询 |
| 红黑树 | RBTREE | 适用于有序遍历 |
| 哈希表 | HASHTABLE | 适用于高速单键查询 |

# 支持的指令

| 指令 | 格式 | 说明 |
|-----|------|------|
| SET | SET KEY VALUE | 插入/更新键值 |
| GET | GET KEY | 获取值 |
| UPSERT | UPSERT KEY VALUE | 插入或更新（键存在则更新，不存在则插入） |
| DEL | DEL KEY [KEY ...] | 删除键值（支持批量删除） |
| EXISTS | EXISTS KEY | 判断键是否存在 |
| PING | PING | 心跳检测 |
| INFO | INFO | 获取服务器信息 |

# 返回值说明

| 操作 | KEY不存在 | KEY存在 | 不成功 |
|-----|----------|--------|--------|
| SET | OK | EXIST | ERROR |
| GET | (nil) | {VALUE} | |
| DEL | (nil) | (integer) | ERROR |
| EXISTS | 0 | 1 | |

# Redis协议兼容

本数据库使用Redis协议，支持Redis客户端连接。

```shell
# 使用redis-cli连接
redis-cli -p 6379

# 测试
127.0.0.1:6379> PING
PONG
127.0.0.1:6379> SET key value
OK
127.0.0.1:6379> GET key
"value"
127.0.0.1:6379> EXISTS key
(integer) 1
127.0.0.1:6379> DEL key
(integer) 1
```

# 核心特性

- **多引擎支持**: 支持跳表、红黑树、哈希表存储引擎
- **Reactor网络模型**: 高性能非阻塞I/O
- **AOF持久化**: Append Only File增量持久化
- **过期键管理**: 支持键过期（Lazy/Periodic/Hybrid策略）
- **淘汰策略**: 支持LRU、LFU淘汰策略
- **内存池**: 高效内存管理

# 项目结构

```
mykvstore/
├── include/              # 头文件
│   ├── memory_pool.h       # 内存池
│   ├── myhash.h            # 哈希实现
│   ├── skiplist.h          # 跳表
│   ├── rbtree.h            # 红黑树
│   ├── protocol.h         # 协议解析
│   ├── kvstore_engine.h    # 引擎基类
│   ├── aof.h               # AOF持久化
│   ├── Reactor.h           # 网络 Reactor
│   ├── eviction_policy.h   # 淘汰策略
│   ├── expiration.h         # 过期管理
│   └── multi_engine_router.h # 多引擎路由
├── src/                  # 源代码
│   ├── main.cpp
│   ├── protocol.cpp
│   ├── Reactor.cpp
│   ├── skiplist.cpp
│   ├── rbtree.cpp
│   ├── hash.cpp
│   ├── aof.cpp
│   ├── memory_pool.cpp
│   ├── kvstore_engine_skiplist.cpp
│   ├── kvstore_engine_rbtree.cpp
│   ├── kvstore_engine_hash.cpp
│   ├── multi_engine_router.cpp
│   ├── expiration_manager.cpp
│   ├── lazy_expiration.cpp
│   ├── periodic_expiration.cpp
│   └── eviction_policy.cpp
├── tests/                # 测试代码
├── Makefile
└── kvstore              # 可执行文件
```

# 引擎说明

项目使用多引擎架构，通过 MultiEngineRouter 可以同时使用多个存储引擎：

- **SkipListEngine**: 跳表实现，支持有序数据存储
- **RBTreeEngine**: 红黑树实现，支持有序遍历
- **HashTableEngine**: 哈希表实现，高效单键查询
