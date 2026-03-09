#include "./../include/Reactor.h"
#include <asm-generic/socket.h>
#include <chrono>
#include <cstdint>
#include <memory>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <sys/types.h>
#include <unistd.h>
#include <fcntl.h>
#include <iostream>

namespace kvstore {

Reactor::Reactor() : running_(false){
    epollFd_ = epoll_create1(0);
    timerManager_ = std::unique_ptr<TimerManager>(new TimerManager());
}

Reactor::~Reactor() {
    if (epollFd_ > 0) {
        close(epollFd_);
    }
}

void Reactor::run() {
    running_ = true;
    while (running_) {
        // 处理定时器
        timerManager_->processTimers();
        // 等待事件
        struct epoll_event events[MAX_EVENTS];
        int nfds = epoll_wait(epollFd_, events, MAX_EVENTS, 100);
        // 分发事件
        for (int i = 0; i < nfds; ++i) {
            int fd = events[i].data.fd;
            auto it = handlers_.find(fd);
            if (it != handlers_.end()) {
                EventHandler* handler = it->second;
                if (events[i].events & EPOLLIN) {
                    handler->onRead();
                }
                if (events[i].events & EPOLLOUT) {
                    handler->onWrite();
                }
                if (events[i].events & (EPOLLERR | EPOLLHUP)) {
                    handler->onError();
                    handler->onClose();
                }
            }
        }
    }
}

void Reactor::stop() {
    running_ = false;
}

void Reactor::registerHandler(int fd, EventHandler* handler, uint32_t events) {
    struct epoll_event event;
    event.data.fd = fd;
    event.events = events;
    // 将fd添加到epollFd_中
    epoll_ctl(epollFd_, EPOLL_CTL_ADD, fd, &event);
    handlers_[fd] = handler;
}

void Reactor::removeHandler(int fd) {
    epoll_ctl(epollFd_, EPOLL_CTL_DEL, fd, nullptr);
    handlers_.erase(fd);
}

void Reactor::modifyHandler(int fd, uint32_t events) {
    struct epoll_event event;
    event.data.fd = fd;
    event.events = events;
    epoll_ctl(epollFd_, EPOLL_CTL_MOD, fd, &event);
}

Acceptor::Acceptor(Reactor* reactor, int port) 
    : reactor_(reactor), port_(port) {
        // 设置监听套接字
        listenFd_ = socket(AF_INET, SOCK_STREAM, 0);
        // 设置地址重用
        int opt = 1;
        setsockopt(listenFd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
        // 绑定地址
        struct sockaddr_in addr;
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);
        addr.sin_addr.s_addr = INADDR_ANY;
        bind(listenFd_, (struct sockaddr*)&addr, sizeof(addr));
        // 开始监听
        listen(listenFd_, 1024);
        // 注册到 Reactor
        reactor_->registerHandler(listenFd_, this, EPOLLIN);
    }

Acceptor::~Acceptor() {
    if (listenFd_ > 0) {
        close(listenFd_);
    }
}

void Acceptor::onRead() {
    struct sockaddr_in clientAddr;
    socklen_t clientLen = sizeof(clientAddr);
    int clientFd = accept(listenFd_, (struct sockaddr*)&clientAddr, &clientLen);
    if (clientFd > 0) {
        // 设置为非阻塞
        fcntl(clientFd, F_SETFL, O_NONBLOCK);
        // 创建新连接
        new Connection(reactor_, clientFd);
    }
}

void Acceptor::onWrite() {
    // Acceptor不需要处理写事件，空实现
}
void Acceptor::onError() {
    std::cerr << "Acceptor error" << listenFd_ << std::endl;
}
void Acceptor::onClose() {
    std::cerr << "Acceptor close" << listenFd_ << std::endl;
}
int Acceptor::getFd() const {
    return listenFd_;
}

Connection::Connection(Reactor* reactor, int fd) 
    : fd_(fd), reactor_(reactor), state_(ConnectionState::CONNECTED) {
        reactor_->registerHandler(fd_, this, EPOLLIN);
    }

Connection::~Connection() {
    if (fd_ > 0) {
        close(fd_);
    }
}

void Connection::onRead() {
    char buffer[4096];
    ssize_t n = read(fd_, buffer, sizeof(buffer));
    if (n > 0) {
        readBuffer_.append(buffer, n);
        processRequest();
    }else if (n == 0) {
        onClose();
    }else {
        onError();
    }
}



void Connection::processRequest() {
    // 简单处理：打印接收到的数据
    std::cout << "Received: " << readBuffer_ << std::endl;
    // 发送响应
    send("OK\r\n");
    // 清空缓冲区
    readBuffer_.clear();
}

void Connection::onWrite() {
    if (!writeBuffer_.empty()) {
        ssize_t n = write(fd_, writeBuffer_.data(), writeBuffer_.size());
        if (n > 0) {
            writeBuffer_.erase(0, n);
            if (writeBuffer_.empty()) {
                // 写完后只监听读事件
                reactor_->modifyHandler(fd_, EPOLLIN);
            }
        }
    }
}

void Connection::onError() {
    std::cout << "Connection error" << std::endl;
    onClose();
}

void Connection::onClose() {
    reactor_->removeHandler(fd_);
    state_ = ConnectionState::DISCONNECTED;
    delete this;
}

void Connection::send(const std::string& data) {
    writeBuffer_.append(data);
    // 注册写事件
    reactor_->modifyHandler(fd_, EPOLLIN | EPOLLOUT);
}

void Connection::setState(ConnectionState state) {
    state_ = state;
}

int Connection::getFd() const {
    return fd_;
}


TimerManager::TimerManager() : nextId_(0) {}
TimerManager::~TimerManager() {}

TimerId TimerManager::addTimer(uint32_t delayMs, TimerCallback callback, bool repeat) {
    Timer timer;
    timer.id = nextId_++;
    timer.expireTime = std::chrono::steady_clock::now() + std::chrono::milliseconds(delayMs);
    timer.intervalMs = delayMs;
    timer.callback = callback;
    timer.repeat = repeat;
    timers_.push(timer);
    return timer.id;
}

void TimerManager::cancelTimer(TimerId id) {
    // 简单实现：创建新队列，过滤掉要取消的定时器
    std::priority_queue<Timer> newTimers;
    while (!timers_.empty()) {
        Timer timer = timers_.top();
        timers_.pop();
        if (timer.id != id) {
            newTimers.push(timer);
        }
    }
    timers_ = std::move(newTimers);
}

void TimerManager::processTimers() {
    auto now = std::chrono::steady_clock::now();
    while (!timers_.empty()) {
        const Timer& timer = timers_.top();
        if (timer.expireTime <= now) {
            // 执行回调
            timer.callback();
            // 处理重复定时器
            if (timer.repeat) {
                Timer newTimer = timer;
                newTimer.expireTime = now + std::chrono::milliseconds(timer.intervalMs);
                timers_.push(newTimer);
            }
            timers_.pop();
        }else {
            break;
        }
    }
}

EventLoop::EventLoop() : running_(false) {
    epollFd_ = epoll_create1(0);
}

EventLoop::~EventLoop() {
    if (epollFd_ > 0) {
        close(epollFd_);
    }
}

void EventLoop::loop() {
    running_ = true;
    while (running_) {
        int nfds = epoll_wait(epollFd_, events_, MAX_EVENTS, 100);
        for (int i = 0; i < nfds; ++i) {
            // 处理事件
            int fd = events_[i].data.fd;
            // 这里可以根据需要扩展事件处理逻辑
            // 例如，根据事件类型调用不同的回调函数
        }
    }
}

void EventLoop::quit() {
    running_ = false;
}

void EventLoop::addEvent(int fd, uint32_t events, EventCallback callback) {
    struct epoll_event event;
    event.data.fd = fd;
    event.events = events;
    epoll_ctl(epollFd_, EPOLL_CTL_ADD, fd, &event);
    // 忽略回调参数，后续可扩展
    (void)callback;
}

void EventLoop::removeEvent(int fd) {
    epoll_ctl(epollFd_, EPOLL_CTL_DEL, fd, nullptr);
}

void EventLoop::modifyEvent(int fd, uint32_t events) {
    struct epoll_event event;
    event.data.fd = fd;
    event.events = events;
    epoll_ctl(epollFd_, EPOLL_CTL_MOD, fd, &event);
}

} // namespace kvstore
