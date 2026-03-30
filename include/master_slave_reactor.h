#pragma once
#ifndef MASTER_SLAVE_REACTOR_H
#define MASTER_SLAVE_REACTOR_H

#include "kvstore_engine.h"
#include "protocol.h"
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <functional>
#include <queue>
#include <chrono>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <fcntl.h>

namespace kvstore {

#define MS_MAX_EVENTS 1024
#define DEFAULT_SUB_REACTOR_COUNT 4

enum class MSConnectionState {
    CONNECTING,
    CONNECTED,
    DISCONNECTING,
    DISCONNECTED
};

class SubReactor;
class MSConnection;

using MSTimerId = uint64_t;
using MSTimerCallback = std::function<void()>;

struct MSTimer {
    MSTimerId id;
    std::chrono::steady_clock::time_point expireTime;
    uint32_t intervalMs;
    MSTimerCallback callback;
    bool repeat;
    
    bool operator<(const MSTimer& other) const {
        return expireTime > other.expireTime;
    }
};

class MSTimerManager {
public:
    MSTimerManager();
    ~MSTimerManager();
    
    MSTimerId addTimer(uint32_t delayMs, MSTimerCallback callback, bool repeat = false);
    void cancelTimer(MSTimerId id);
    void processTimers();
    
private:
    std::priority_queue<MSTimer> timers_;
    MSTimerId nextId_;
    std::mutex mutex_;
};

class MSConnection : public std::enable_shared_from_this<MSConnection> {
public:
    MSConnection(int fd, SubReactor* reactor);
    ~MSConnection();
    
    void onRead();
    void onWrite();
    void onError();
    void onClose();
    
    int getFd() const { return fd_; }
    void send(const std::string& data);
    void setState(MSConnectionState state) { state_ = state; }
    MSConnectionState getState() const { return state_; }
    
private:
    int fd_;
    SubReactor* reactor_;
    std::string readBuffer_;
    std::string writeBuffer_;
    MSConnectionState state_;
    std::shared_ptr<KVStoreEngine> engine_;
    std::unique_ptr<ProtocolManager> protocolManager_;
    std::mutex writeMutex_;
    
    void processRequest();
};

class SubReactor {
public:
    SubReactor(int id);
    ~SubReactor();
    
    void start();
    void stop();
    void run();
    
    void addConnection(int fd);
    void removeConnection(int fd);
    
    void modifyEvent(int fd, uint32_t events);
    
    int getId() const { return id_; }
    size_t getConnectionCount() const;
    
private:
    int id_;
    int epollFd_;
    std::atomic<bool> running_;
    std::thread thread_;
    
    std::unordered_map<int, std::shared_ptr<MSConnection>> connections_;
    mutable std::mutex connectionsMutex_;
    
    std::unique_ptr<MSTimerManager> timerManager_;
    
    std::queue<int> pendingConnections_;
    std::mutex pendingMutex_;
    std::condition_variable pendingCv_;
    
    int eventFd_;
    
    void handleEvents();
    void processPendingConnections();
    void wakeup();
};

class MainReactor {
public:
    MainReactor(int port, int subReactorCount = DEFAULT_SUB_REACTOR_COUNT);
    ~MainReactor();
    
    void start();
    void stop();
    void run();
    
    void acceptConnection();
    void distributeConnection(int fd);
    
    size_t getTotalConnectionCount() const;
    
private:
    int listenFd_;
    int port_;
    int epollFd_;
    std::atomic<bool> running_;
    std::thread thread_;
    
    std::vector<std::unique_ptr<SubReactor>> subReactors_;
    std::atomic<int> nextReactor_;
    
    void setNonBlocking(int fd);
    void setupListenSocket();
};

class MasterSlaveReactor {
public:
    MasterSlaveReactor(int port, int subReactorCount = DEFAULT_SUB_REACTOR_COUNT);
    ~MasterSlaveReactor();
    
    void start();
    void stop();
    
    size_t getTotalConnectionCount() const;
    
private:
    std::unique_ptr<MainReactor> mainReactor_;
};

std::shared_ptr<KVStoreEngine> getMSSharedEngine();
std::shared_ptr<AOFManager> getMSSharedAOFManager();
void setMSEngineType(EngineType type);

} 

#endif
