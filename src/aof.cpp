#include "./../include/aof.h"
#include <iostream>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <string>
/*
// 辅助函数：创建目录
bool create_directory(const std::string& path) {
    size_t pos = 0;
    std::string current_path;
    
    // 遍历路径，创建所有不存在的目录
    while ((pos = path.find('/', pos + 1)) != std::string::npos) {
        current_path = path.substr(0, pos);
        if (current_path.empty()) continue;
        
        struct stat st;
        if (stat(current_path.c_str(), &st) == -1) {
            if (mkdir(current_path.c_str(), 0755) == -1) {
                return false;
            }
        }
    }
    return true;
}

AOFManager::AOFManager(const std::string& filename) : filename_(filename), sync_policy_(EVERYSEC) {
    // 打开AOF文件，以追加模式
    aof_file_.open(filename_, std::ios::app);
    if (!aof_file_) {
        std::cerr << "Failed to open AOF file: " << filename_ << std::endl;
        // 尝试创建目录
        size_t last_slash = filename_.find_last_of('/');
        if (last_slash != std::string::npos) {
            std::string dir = filename_.substr(0, last_slash);
            if (!create_directory(dir)) {
                std::cerr << "Failed to create directory: " << dir << std::endl;
            }
        }
        // 再次尝试打开
        aof_file_.open(filename_, std::ios::app);
        if (!aof_file_) {
            std::cerr << "Failed to create AOF file: " << filename_ << std::endl;
        }
    }
}

AOFManager::~AOFManager() {
    if (aof_file_.is_open()) {
        flush();  // 析构时刷新缓冲区
        aof_file_.close();
    }
}

void AOFManager::append_command(const std::string& cmd) {
    std::lock_guard<std::mutex> lock(buffer_mutex_);
    write_buffer_.push(cmd);
    
    // 根据同步策略处理
    handle_sync_policy();
}

void AOFManager::flush() {
    std::lock_guard<std::mutex> lock(buffer_mutex_);
    while (!write_buffer_.empty()) {
        aof_file_ << write_buffer_.front() << "\n";
        write_buffer_.pop();
    }
    aof_file_.flush();
    sync_to_disk();
}

void AOFManager::rewrite() {
    // 创建临时文件
    std::string temp_filename = filename_ + ".temp";
    std::ofstream temp_file(temp_filename);
    if (!temp_file) {
        std::cerr << "Failed to create temporary AOF file" << std::endl;
        return;
    }
    
    // 这里应该实现重写逻辑，例如：
    // 1. 遍历内存中的所有键值对
    // 2. 将每个键值对转换为SET命令
    // 3. 写入临时文件
    // 由于我们没有内存数据的访问权，这里只是示例
    
    temp_file.close();
    
    // 替换原文件
    if (std::rename(temp_filename.c_str(), filename_.c_str()) != 0) {
        std::cerr << "Failed to rename temporary AOF file" << std::endl;
        std::remove(temp_filename.c_str());
    }
}

void AOFManager::recover() {
    std::ifstream aof_file(filename_);
    if (!aof_file) {
        std::cerr << "Failed to open AOF file for recovery" << std::endl;
        return;
    }
    
    std::string line;
    while (std::getline(aof_file, line)) {
        if (!line.empty()) {
            // 这里应该调用存储引擎的命令执行函数
            // 由于我们没有存储引擎的访问权，这里只是示例
            std::cout << "Executing: " << line << std::endl;
        }
    }
    
    aof_file.close();
}

void AOFManager::set_sync_policy(SyncPolicy policy) {
    sync_policy_ = policy;
}

void AOFManager::sync_to_disk() {
    // 同步文件到磁盘
    if (aof_file_.is_open()) {
        aof_file_.flush();
        // 使用C++标准库的方式确保数据持久化
        // 注意：C++标准库没有直接的fsync等价物
        // 这里我们依赖flush()来确保数据被写入操作系统缓冲区
    }
}

void AOFManager::handle_sync_policy() {
    switch (sync_policy_) {
        case ALWAYS:
            flush();
            break;
        case EVERYSEC:
            // 这里应该实现每秒同步一次的逻辑
            // 例如使用定时器
            break;
        case NO:
            // 由操作系统决定，不做处理
            break;
    }
}
*/