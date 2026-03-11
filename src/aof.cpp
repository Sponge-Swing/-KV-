#include "../include/aof.h"
#include <chrono>
#include <iostream>
#include <mutex>
#include <cstdio>
#include <vector>
#include <unistd.h>

namespace kvstore {

AOFManager::AOFManager(const std::string& filename) 
    : filename_(filename), sync_policy_(SyncPolicy::BATCH), running_(true), 
      batch_size_(100), flush_interval_(100) {
    aof_file_ = fopen(filename_.c_str(), "a");
    if (!aof_file_) {
        std::cerr << "Failed to open AOF file: " << filename_ << std::endl;
    }
    start_sync_thread();
    }

AOFManager::~AOFManager() {
    stop_sync_thread();
    flush();
    if (aof_file_) {
        fclose(aof_file_);
    }
}

void AOFManager::append_command(const std::string& cmd) {
    std::unique_lock<std::mutex> lock(buffer_mutex_);
    write_buffer_.push(cmd);
    
    if (sync_policy_ == SyncPolicy::BATCH && write_buffer_.size() >= batch_size_) {
        cv_.notify_one();
    }
    
    if (sync_policy_ == SyncPolicy::ALWAYS) {
        sync_to_disk();
    }
}

void AOFManager::set_batch_size(size_t size) {
    batch_size_ = size;
}

void AOFManager::set_flush_interval(int ms) {
    flush_interval_ = ms;
}

void AOFManager::batch_sync_to_disk() {
    std::vector<std::string> batch;
    {
        std::unique_lock<std::mutex> lock(buffer_mutex_);
        cv_.wait_for(lock, std::chrono::milliseconds(flush_interval_),
            [this] { return !write_buffer_.empty() || !running_; });
        
        while (!write_buffer_.empty()) {
            batch.push_back(std::move(write_buffer_.front()));
            write_buffer_.pop();
        }
    }
    
    if (!batch.empty() && aof_file_) {
        for (const auto& cmd : batch) {
            fprintf(aof_file_, "%s\n", cmd.c_str());
        }
        fflush(aof_file_);
    }
}

void AOFManager::flush() {
    std::vector<std::string> batch;
    {
        std::lock_guard<std::mutex> lock(buffer_mutex_);
        while (!write_buffer_.empty()) {
            batch.push_back(std::move(write_buffer_.front()));
            write_buffer_.pop();
        }
    }
    
    if (!batch.empty() && aof_file_) {
        for (const auto& cmd : batch) {
            fprintf(aof_file_, "%s\n", cmd.c_str());
        }
        fflush(aof_file_);
    }
}

void AOFManager::rewrite() {
    std::string temp_filename = filename_ + ".temp";
    FILE* temp_file = fopen(temp_filename.c_str(), "w");
    
    if (!temp_file) {
        std::cerr << "Failed to open temporary AOF file" << std::endl;
        return;
    }
    
    fclose(aof_file_);
    
    FILE* old_file = fopen(filename_.c_str(), "r");
    if (old_file) {
        char line[4096];
        while (fgets(line, sizeof(line), old_file)) {
            fprintf(temp_file, "%s", line);
        }
        fclose(old_file);
    }
    
    fclose(temp_file);
    remove(filename_.c_str());
    rename(temp_filename.c_str(), filename_.c_str());
    
    aof_file_ = fopen(filename_.c_str(), "a");
}

void AOFManager::recover() {
    FILE* infile = fopen(filename_.c_str(), "r");
    if (!infile) {
        std::cerr << "Failed to open AOF file for recovery" << std::endl;
        return;
    }
    
    char line[4096];
    while (fgets(line, sizeof(line), infile)) {
        std::cout << "Recovering: " << line;
    }
    
    fclose(infile);
}

void AOFManager::set_sync_policy(SyncPolicy policy) {
    sync_policy_ = policy;
}

void AOFManager::sync_to_disk() {
    std::vector<std::string> batch;
    {
        std::lock_guard<std::mutex> lock(buffer_mutex_);
        while (!write_buffer_.empty()) {
            batch.push_back(std::move(write_buffer_.front()));
            write_buffer_.pop();
        }
    }
    
    if (!batch.empty() && aof_file_) {
        for (const auto& cmd : batch) {
            fprintf(aof_file_, "%s\n", cmd.c_str());
        }
        fflush(aof_file_);
        
        if (sync_policy_ == SyncPolicy::ALWAYS) {
            fsync(fileno(aof_file_));
        }
    }
}

void AOFManager::handle_sync_policy() {
    while (running_) {
        if (sync_policy_ == SyncPolicy::BATCH) {
            batch_sync_to_disk();
        } else if (sync_policy_ == SyncPolicy::EVERYSEC) {
            sync_to_disk();
            std::this_thread::sleep_for(std::chrono::seconds(1));
        } else if (sync_policy_ == SyncPolicy::ALWAYS) {
            sync_to_disk();
        }
    }
}

void AOFManager::start_sync_thread() {
    sync_thread_ = std::thread(&AOFManager::handle_sync_policy, this);
}

void AOFManager::stop_sync_thread() {
    running_ = false;
    cv_.notify_one();
    if (sync_thread_.joinable()) {
        sync_thread_.join();
    }
}

} // namespace kvstore
