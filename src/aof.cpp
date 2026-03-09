#include "../include/aof.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <cstdio>

namespace kvstore {

AOFManager::AOFManager(const std::string& filename) 
    : filename_(filename), sync_policy_(SyncPolicy::EVERYSEC), running_(true) {
    // 打开AOF文件，如果不存在则创建
    aof_file_.open(filename_, std::ios::out | std::ios::app);
    if (!aof_file_.is_open()) {
        std::cerr << "Failed to open AOF file: " << filename_ << std::endl;
    }
    
    // 启动同步线程
    start_sync_thread();
}

AOFManager::~AOFManager() {
    // 停止同步线程
    stop_sync_thread();
    
    // 刷新缓冲区
    flush();
    
    // 关闭文件
    if (aof_file_.is_open()) {
        aof_file_.close();
    }
}

void AOFManager::append_command(const std::string& cmd) {
    std::lock_guard<std::mutex> lock(buffer_mutex_);
    write_buffer_.push(cmd);
    
    // 如果同步策略是ALWAYS，立即同步
    if (sync_policy_ == SyncPolicy::ALWAYS) {
        sync_to_disk();
    }
}

void AOFManager::flush() {
    sync_to_disk();
}

void AOFManager::rewrite() {
    // 重写AOF文件，去除冗余命令
    std::string temp_filename = filename_ + ".temp";
    std::ofstream temp_file(temp_filename, std::ios::out);
    
    if (!temp_file.is_open()) {
        std::cerr << "Failed to open temporary AOF file: " << temp_filename << std::endl;
        return;
    }
    
    // 这里简化处理，实际应该分析命令并去除冗余
    // 例如，对于同一个键的多次SET命令，只保留最后一次
    
    // 关闭原文件
    aof_file_.close();
    
    // 打开原文件进行读取
    std::ifstream old_file(filename_, std::ios::in);
    if (old_file.is_open()) {
        std::string line;
        while (std::getline(old_file, line)) {
            temp_file << line << "\n";
        }
        old_file.close();
    }
    
    temp_file.close();
    
    // 替换原文件
    std::remove(filename_.c_str());
    std::rename(temp_filename.c_str(), filename_.c_str());
    
    // 重新打开原文件
    aof_file_.open(filename_, std::ios::out | std::ios::app);
}

void AOFManager::recover() {
    // 从AOF文件恢复数据
    std::ifstream infile(filename_, std::ios::in);
    if (!infile.is_open()) {
        std::cerr << "Failed to open AOF file for recovery: " << filename_ << std::endl;
        return;
    }
    
    std::string line;
    while (std::getline(infile, line)) {
        // 这里应该解析命令并执行
        // 例如，解析Redis协议格式的命令并执行
        std::cout << "Recovering command: " << line << std::endl;
    }
    
    infile.close();
}

void AOFManager::set_sync_policy(SyncPolicy policy) {
    sync_policy_ = policy;
}

void AOFManager::sync_to_disk() {
    std::lock_guard<std::mutex> lock(buffer_mutex_);
    
    while (!write_buffer_.empty()) {
        const std::string& cmd = write_buffer_.front();
        aof_file_ << cmd << "\n";
        write_buffer_.pop();
    }
    
    // 刷新文件缓冲区
    aof_file_.flush();
    
    // 同步到磁盘
    if (sync_policy_ != SyncPolicy::NO) {
        // 实际应该使用fsync系统调用
        // 这里简化处理
    }
}

void AOFManager::handle_sync_policy() {
    while (running_) {
        if (sync_policy_ == SyncPolicy::EVERYSEC) {
            sync_to_disk();
        }
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
}

void AOFManager::start_sync_thread() {
    sync_thread_ = std::thread(&AOFManager::handle_sync_policy, this);
}

void AOFManager::stop_sync_thread() {
    running_ = false;
    if (sync_thread_.joinable()) {
        sync_thread_.join();
    }
}

} // namespace kvstore
