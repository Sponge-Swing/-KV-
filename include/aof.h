#pragma once
#ifndef AOF_H
#define AOF_H

#include <string>
#include <fstream>
#include <queue>
#include <mutex>
#include <atomic>
#include <thread>
#include <chrono>
#include <condition_variable>
namespace kvstore {

class AOFManager {
public:
    AOFManager(const std::string& filename);
    ~AOFManager();
    
    // 追加命令到AOF文件
    void append_command(const std::string& cmd);
    
    // 刷新缓冲区到磁盘
    void flush();
    
    // 重写AOF文件
    void rewrite();
    
    // 从AOF文件恢复数据
    void recover();
    
    // 设置同步策略
    enum SyncPolicy {
        ALWAYS,  // 每次写入都同步
        EVERYSEC,  // 每秒同步一次
        BATCH,
        NO  // 由操作系统决定
    };
    
    void set_sync_policy(SyncPolicy policy);
    void set_batch_size(size_t size);
    void set_flush_interval(int ms);
    
private:
    std::string filename_;
    FILE* aof_file_;
    std::queue<std::string> write_buffer_;
    std::mutex buffer_mutex_;
    std::atomic<SyncPolicy> sync_policy_;
    std::thread sync_thread_;
    std::atomic<bool> running_;
    // 添加异步扫盘
    std::condition_variable cv_;
    std::atomic<size_t> batch_size_{100};
    std::atomic<int> flush_interval_{1000};// 默认1s

    void batch_sync_to_disk();
    // 同步到磁盘
    void sync_to_disk();
    
    // 处理同步策略
    void handle_sync_policy();
    
    // 启动同步线程
    void start_sync_thread();
    
    // 停止同步线程
    void stop_sync_thread();
};

} // namespace kvstore

#endif