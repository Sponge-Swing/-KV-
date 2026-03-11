# Kvstore

#### 本数据库为kv存储数据库

目前支持持久化，主从同步，pipeline等机制

内存数据结构目前支持跳表，红黑树，哈希表，数组等多种数据结构

网络管理层采用reactor

数据库仅支持linux系统

# 编译方法：

主数据库程序采用了io_uring，编译代码需要提前自行下载安装

```shell
git clone http://gitlab.0voice.com/lkpalu/kvstore.git

make
```

同步程序采用libbpf-bootstrap框架编写，代码在/bpf文件夹中，需要自行克隆libbpf-bootstrap框架代码

```shell
git clone --recurse-submodules https://github.com/libbpf/libbpf-bootstrap

cd bpf/

#需要修改makefile中clang的路径与libbpf-bootstrap代码路径
#BPF ?= /home/lkpalu/c++/libbpf-bootstrap
#CLANG ?= /home/lkpalu/c++/clang+llvm-16.0.0-x86_64-linux-gnu-ubuntu-18.04/bin/clang
make
```

# 程序运行：

```shell
# 目前程序运行依赖config.ini文件，程序(包含同步程序)必须和config.ini文件保持同一目录
./kvstore
```

由于数据库采用私有协议，必须采用专用客户端连接，客户端代码示例在kvs-client文件夹中的c-kvstore.c

# config.ini内容

```ini
;主机示例
;表示当前模式，mode 0 -> 主机 mode 1 -> 从机
mode = 0

;表示开放端口
src_port = 8080
;数据库序号 主机为0 从机序号随意但这里的序号需要与下面的clientsqe_num保持一致
sqe_num = 0

;主机ip
masterip = 192.168.126.128
;主机端口
masterport = 8080

;客户端ip
client1ip = 192.168.126.129
;客户端端口
client1port = 8080
;客户端序号
client1sqe_num = 1


; client2ip = 192.168.126.130
; client2port = 8080
; client2sqe_num = 2

;---------------------------------------------------------------------

;从机示例
;表示当前模式，mode 0 -> 主机 mode 1 -> 从机
mode = 1

;表示开放端口
src_port = 8080
;数据库序号 主机为0 从机序号随意但这里的序号需要与下面的clientsqe_num保持一致
sqe_num = 1

;主机ip
masterip = 192.168.126.128
;主机端口
masterport = 8080

;客户端ip
client1ip = 192.168.126.129
;客户端端口
client1port = 8080
;客户端序号
client1sqe_num = 1
```

单机不需要同步程序，主从同步详情往下看

# pipeline

支持pipeline机制

# 支持读写指令

跳表写入指令

LSET:插入k,v[LSET KEY VALUE]

LGET:获取数据[LGET KEY]

LMOD:修改数据[LMOD KEY NEW_VALUE]

LDEL:删除数据[LDEL KEY]

LEXIST:判断数据是否存在[LEXIST KEY]

LRANGE:范围查找[LRANGE START END]

红黑树指令

RSET:插入k,v[RSET KEY VALUE]

RGET:获取数据[RGET KEY]

RMOD:修改数据[RMOD KEY NEW_VALUE]

RDEL:删除数据[RDEL KEY]

REXIST:判断数据是否存在[REXIST KEY]

RMAX:获取红黑树的最大几个值[RMAX COUNT]

RMIN:获取红黑树的最小几个值[RMIN COUNT]

哈希表指令

HSET:插入k,v[HSET KEY VALUE]

HGET:获取数据[HGET KEY]

HMOD:修改数据[HMOD KEY NEW_VALUE]

HDEL:删除数据[HDEL KEY]

HEXIST:判断数据是否存在[HEXIST KEY]

数组指令

SET:插入k,v[SET KEY VALUE]

GET:获取数据[GET KEY]

MOD:修改数据[MOD KEY NEW_VALUE]

DEL:删除数据[DEL KEY]

EXIST:判断数据是否存在[EXIST KEY]

全量持久化指令

WRITE:全量持久化[WRITE]

# 返回值说明

{}代表变量，如{VALUE}代码对应返回的VALUE值

```c
//如操作LSET KEY L //返回OK\r\n
LGET KEY //返回L\r\n
```

#### SET操作：LSET,RSET,HSET,SET

#### GET操作：LGET,RGET,HGET,GET

#### DEL操作：LDEL,RDEL,HDEL,DEL

#### MOD操作：LMOD,RMOD,HMOD,MOD

#### EXIST操作：LEXIST,REXIST,HEXIST,EXIST

#### RANGE操作：LRANGE

#### MAX,MIN操作：RMAX,RMIN

#### WRITE操作：WRITE

| 操作        | KEY不存在       | KEY存在                             | 不成功       |
| --------- | ------------ | --------------------------------- | --------- |
| SET操作     | OK\r\n       | EXIST\r\n                         | ERROR\r\n |
| GET操作     | NO EXIST\r\n | {VALUE}\r\n                       |           |
| DEL操作     | NO EXIST\r\n | OK\r\n                            | ERROR\r\n |
| MOD操作     | NO EXIST\r\n | OK\r\n                            | ERROR\r\n |
| EXIST操作   | NO EXIST\r\n | EXIST\r\n                         |           |
| RANGE操作   | NO EXIST\r\n | KEY : {KEY1},VALUE : {VALUE1}\r\n |           |
| MAX,MIN操作 | NO EXIST\r\n | KEY : {KEY1},VALUE : {VALUE1}\r\n |           |

WRITE操作为全量持久化文件写入操作，成功返回OK\r\n,不成功返回ERROR\r\n

# Example

```c
#include "kvclient.h"
int main(int argc, char *argv[])
{
    if (argc != 3)
    {
        return -1;
    }
    unsigned short port = atoi(argv[2]);
    Context *c = Connect(argv[1], port);
    if (c == NULL || c->err)
    {
        if (c)
        {
            ContextFree(c);
        }
        return -1;
    }
    char cmd[] = "HSET KEY VALUE";
    Reply* r = Command(c,cmd);
    if(r == NULL)
    {
        ContextFree(c);
        return -1;
    }
    printf("result length : %d\n,result : %s",r->reslen,r->result);
    ReplyFree(r);

    //pipeline
    char node1[] = "LSET KEY VALUE";
    char node2[] = "LGET KEY";
    char node3[] = "LDEL KEY";
    pipelineAppendCommand(c,node1);
    pipelineAppendCommand(c,node2);
    pipelineAppendCommand(c,node3);
    PipelineReply* pr = pipelineGetReply(c);
    if(pr == NULL)
    {
        ContextFree(c);
    }
    int i = 0;
    for(i = 0;i<pr->ReplyCount;i++)
    {
        printf("result length : %d\nresult : %s",pr->result[i]->reslen,pr->result[i]->result);
    }
    PipelineReplyFree(pr);
}
```

# 持久化与主从同步

持久化支持全量持久化与增量持久化

全量持久化需要手动调用WRITE指令进行持久化，不保证数据可靠性

增量持久化每次操作数据库进行持久化，可靠性相对于全量有所提升，但同样不保证可靠性

```c
//模式修改在kvstore.h文件中
#define ADD_WRITE_MODE      1 //增量模式
#define TOL_WRITE_MODE      0 //全量模式
//可以完全不开启持久化
```

主从同步程序在bpf文件夹中

```shell
sudo ./tcp_recvmsg
```

在从机连接主机时会进行同步，从机会完全同步主机的数据，

并且在后续写入主机的信息也会同步给从机，写入从机的信息也会同步给主机

从机数量不限制，目前仅测试一主一从

全量持久化主从同步需要在从机连接前调用WRITE先进行持久化再进行同步

主从同步更改为ebpf转发，需要使用root权限，单机不需要启动ebpf程序，在主从同步中，也只有需要命令被转发的一方开启同步程序即可，如一主一从，主机写从机读时，只需要主机开启同步程序即可。

# 性能测试

测试环境:乌班图20.04 内核版本:5.15.0-140-generic,单机测试服务端与客户端为同一台机器

主从同步客户端与主机为同一台机器，从机为另一台虚拟机

windows实体机环境：windows10 处理器AMD R5 7535HS 内存16G

主机环境：VMware虚拟机 乌班图20.04 内存8.6G 处理器个数2

从机环境：VMware虚拟机 乌班图20.04 内存2G 处理器个数1

![](./image/读性能对比.png)

![](./image/写性能对比.png)

主从同步模式中redis从机开启只读，kvstore只有主机端运行同步程序且不开启持久化

![](./image/主从同步写性能对比.png)

![](./image/主从同步读性能对比.png)
