#pragma once
#ifndef AOF_H
#define AOF_H
// TODO:实现aof
// TODO:扩展WAL
/*
#include <string>
#include <fstream>
#include <queue>
#include <mutex>
#include <atomic>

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
        NO  // 由操作系统决定
    };
    
    void set_sync_policy(SyncPolicy policy);
    
private:
    std::string filename_;
    std::ofstream aof_file_;
    std::queue<std::string> write_buffer_;
    std::mutex buffer_mutex_;
    std::atomic<SyncPolicy> sync_policy_;
    
    // 同步到磁盘
    void sync_to_disk();
    
    // 处理同步策略
    void handle_sync_policy();
};
*/
#endif