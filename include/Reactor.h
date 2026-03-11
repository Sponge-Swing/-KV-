#pragma once
#ifndef REACTOR_H
#define REACTOR_H
#include "./../include/protocol.h"
#include "./../include/kvstore_engine.h"
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <queue>
#include <functional>
#include <chrono>
#include <sys/types.h>
#include <time.h>
#include <string>
#include <sys/epoll.h>
#include "multi_engine_router.h"

#define MAX_EVENTS 1024
namespace kvstore {

using TimerId = uint64_t;
using EventCallback = std::function<void()>;
using TimerCallback = std::function<void()>;

struct Timer {
    TimerId id;
    std::chrono::steady_clock::time_point expireTime;
    uint32_t intervalMs;
    TimerCallback callback;
    bool repeat;
    
    bool operator<(const Timer& other) const {
        return expireTime > other.expireTime;
    }
};

enum EventType {
    READ_EVENT   = 0x001,
    WRITE_EVENT  = 0x004,
    ERROR_EVENT  = 0x008,
    CLOSE_EVENT  = 0x010
};

enum class ConnectionState {
    CONNECTING,
    CONNECTED,
    DISCONNECTING,
    DISCONNECTED
};

class EventHandler {
public:
    virtual ~EventHandler() = default;
    virtual void onRead() = 0;
    virtual void onWrite() = 0;
    virtual void onError() = 0;
    virtual void onClose() = 0;
    virtual int getFd() const = 0;
};

class TimerManager;

// 前向声明
class Connection;

class Reactor {
public:
    Reactor();
    ~Reactor();

    void run();
    void stop();
    void registerHandler(int fd, EventHandler* handler, uint32_t events);
    void removeHandler(int fd);
    void modifyHandler(int fd, uint32_t events);
    void registerConnection(std::shared_ptr<Connection> conn);
    void removeConnection(int fd);

private:
    int epollFd_;
    std::unordered_map<int, EventHandler*> handlers_;
    std::unordered_map<int, std::shared_ptr<Connection>> connections_;
    bool running_;
    std::unique_ptr<TimerManager> timerManager_;
};

// （连接接收器）
class Acceptor : public EventHandler {
public:
    Acceptor(Reactor* reactor, int port);
    ~Acceptor();

    void onRead() override;
    void onWrite() override;
    void onError() override;
    void onClose() override;
    int getFd() const override;

private:
    int listenFd_;
    Reactor* reactor_;
    int port_;
};

class Connection : public EventHandler {
public:
    Connection(Reactor* reactor, int fd);
    ~Connection();

    void onRead() override;
    void onWrite() override;
    void onError() override;
    void onClose() override;
    int getFd() const override;

    void send(const std::string& data);
    void setState(ConnectionState state);
    ConnectionState getState() const { return state_; }

private:
    int fd_;
    Reactor* reactor_;
    std::string readBuffer_;
    std::string writeBuffer_;
    ConnectionState state_;
    std::shared_ptr<KVStoreEngine> engine_;
    std::unique_ptr<ProtocolManager> protocolManager_;
    
    // 处理请求
    void processRequest();
};
// EventLoop 类（事件循环
class EventLoop {
public:
    EventLoop();
    ~EventLoop();

    void loop();
    void quit();
    void addEvent(int fd, uint32_t events, EventCallback callback);
    void removeEvent(int fd);
    void modifyEvent(int fd, uint32_t events);

private:
    int epollFd_;
    bool running_;
    struct epoll_event events_[MAX_EVENTS];
};

class TimerManager {
public:
    TimerManager();
    ~TimerManager();

    TimerId addTimer(uint32_t delayMs, TimerCallback callback, bool repeat = false);
    void cancelTimer(TimerId id);
    void processTimers();

private:
    std::priority_queue<Timer> timers_;
    TimerId nextId_;
};

} // namespace kvstore

#endif // REACTOR_H
