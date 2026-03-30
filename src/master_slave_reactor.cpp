#include "../include/master_slave_reactor.h"
#include "../include/multi_engine_router.h"
#include "../include/hot_cache.h"
#include "../include/batch_processor.h"
#include <iostream>
#include <cstring>
#include <sys/eventfd.h>
#include <errno.h>

namespace kvstore {

std::shared_ptr<HotCache> getMSSharedHotCache() {
    static std::shared_ptr<HotCache> sharedCache;
    static std::once_flag initFlag;
    
    std::call_once(initFlag, []() {
        sharedCache = std::make_shared<HotCache>(10000, CachePolicy::LRU);
        sharedCache->setTTL(300);
    });
    
    return sharedCache;
}

std::shared_ptr<BatchProcessor> getMSSharedBatchProcessor() {
    static std::shared_ptr<BatchProcessor> sharedBatchProcessor;
    static std::once_flag initFlag;
    
    std::call_once(initFlag, []() {
        BatchConfig config;
        config.maxBatchSize = 100;
        config.maxWaitTime = std::chrono::milliseconds(10);
        config.enableBatching = true;
        sharedBatchProcessor = std::make_shared<BatchProcessor>(
            getMSSharedEngine(), getMSSharedAOFManager(), config);
        sharedBatchProcessor->start();
    });
    
    return sharedBatchProcessor;
}

static EngineType g_msEngineType = EngineType::UNKNOWN;

void setMSEngineType(EngineType type) {
    g_msEngineType = type;
}

std::shared_ptr<KVStoreEngine> getMSSharedEngine() {
    static std::shared_ptr<KVStoreEngine> sharedEngine;
    static std::once_flag initFlag;
    
    std::call_once(initFlag, []() {
        if (g_msEngineType != EngineType::UNKNOWN) {
            EngineConfig config;
            config.type = g_msEngineType;
            sharedEngine = EngineManager::getInstance().createEngine(g_msEngineType, config);
        } else {
            RouterConfig config;
            config.smallDataThreshold = 256;
            config.mediumDataThreshold = 4096;
            config.hashMaxEntries = 512;
            config.skiplistMaxEntries = 128;
            config.enableAutoSwitch = true;
            sharedEngine = std::make_shared<MultiEngineRouter>(config);
        }
    });
    
    return sharedEngine;
}

std::shared_ptr<AOFManager> getMSSharedAOFManager() {
    static std::shared_ptr<AOFManager> sharedAOF;
    static std::once_flag initFlag;
    std::call_once(initFlag, [](){
        sharedAOF = std::make_shared<AOFManager>("./data/aof.log");
    });
    return sharedAOF;
}

MSTimerManager::MSTimerManager() : nextId_(0) {}

MSTimerManager::~MSTimerManager() {}

MSTimerId MSTimerManager::addTimer(uint32_t delayMs, MSTimerCallback callback, bool repeat) {
    std::lock_guard<std::mutex> lock(mutex_);
    MSTimer timer;
    timer.id = nextId_++;
    timer.expireTime = std::chrono::steady_clock::now() + std::chrono::milliseconds(delayMs);
    timer.intervalMs = delayMs;
    timer.callback = callback;
    timer.repeat = repeat;
    timers_.push(timer);
    return timer.id;
}

void MSTimerManager::cancelTimer(MSTimerId id) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::priority_queue<MSTimer> newTimers;
    while (!timers_.empty()) {
        MSTimer timer = timers_.top();
        timers_.pop();
        if (timer.id != id) {
            newTimers.push(timer);
        }
    }
    timers_ = std::move(newTimers);
}

void MSTimerManager::processTimers() {
    std::lock_guard<std::mutex> lock(mutex_);
    auto now = std::chrono::steady_clock::now();
    while (!timers_.empty()) {
        MSTimer timer = timers_.top();
        if (timer.expireTime <= now) {
            timers_.pop();
            if (timer.callback) {
                timer.callback();
            }
            if (timer.repeat) {
                timer.expireTime = now + std::chrono::milliseconds(timer.intervalMs);
                timers_.push(timer);
            }
        } else {
            break;
        }
    }
}

MSConnection::MSConnection(int fd, SubReactor* reactor)
    : fd_(fd), reactor_(reactor), state_(MSConnectionState::CONNECTED) {
    engine_ = getMSSharedEngine();
    protocolManager_ = std::unique_ptr<ProtocolManager>(new ProtocolManager(engine_, getMSSharedAOFManager()));
}

MSConnection::~MSConnection() {
    if (fd_ > 0) {
        close(fd_);
        fd_ = -1;
    }
}

void MSConnection::onRead() {
    char buffer[8192];
    ssize_t n = read(fd_, buffer, sizeof(buffer));
    if (n > 0) {
        readBuffer_.append(buffer, n);
        processRequest();
    } else if (n == 0) {
        onClose();
    } else {
        if (errno != EAGAIN && errno != EWOULDBLOCK) {
            onError();
        }
    }
}

void MSConnection::onWrite() {
    std::lock_guard<std::mutex> lock(writeMutex_);
    if (!writeBuffer_.empty()) {
        ssize_t n = write(fd_, writeBuffer_.data(), writeBuffer_.size());
        if (n > 0) {
            writeBuffer_.erase(0, n);
            if (writeBuffer_.empty()) {
                reactor_->modifyEvent(fd_, EPOLLIN | EPOLLET);
            }
        } else if (n < 0) {
            if (errno != EAGAIN && errno != EWOULDBLOCK) {
                onClose();
            }
        }
    }
}

void MSConnection::onError() {
    std::cerr << "MSConnection error on fd: " << fd_ << std::endl;
    onClose();
}

void MSConnection::onClose() {
    if (state_ == MSConnectionState::DISCONNECTED) {
        return;
    }
    state_ = MSConnectionState::DISCONNECTED;
    
    reactor_->removeConnection(fd_);
    
    if (fd_ > 0) {
        close(fd_);
        fd_ = -1;
    }
}

void MSConnection::send(const std::string& data) {
    std::lock_guard<std::mutex> lock(writeMutex_);
    writeBuffer_.append(data);
    reactor_->modifyEvent(fd_, EPOLLIN | EPOLLOUT | EPOLLET);
}

void MSConnection::processRequest() {
    auto cache = getMSSharedHotCache();
    
    std::string response;
    
    if (readBuffer_.find("GET") == 0 || readBuffer_.find("get") == 0) {
        size_t keyStart = readBuffer_.find(" ") + 1;
        size_t keyEnd = readBuffer_.find("\r\n");
        if (keyEnd == std::string::npos) keyEnd = readBuffer_.size();
        std::string key = readBuffer_.substr(keyStart, keyEnd - keyStart);
        
        std::string cachedValue;
        if (cache->get(key, cachedValue)) {
            response = "$" + std::to_string(cachedValue.size()) + "\r\n" + cachedValue + "\r\n";
        } else {
            response = protocolManager_->processData(readBuffer_);
            if (response.size() > 2 && response[0] == '$' && response[1] != '-') {
                size_t valStart = response.find("\r\n") + 2;
                size_t valEnd = response.find("\r\n", valStart);
                if (valEnd != std::string::npos) {
                    std::string value = response.substr(valStart, valEnd - valStart);
                    cache->put(key, value);
                }
            }
        }
    } else {
        response = protocolManager_->processData(readBuffer_);
    }
    
    if (!response.empty()) {
        send(response);
        readBuffer_.clear();
    }
}

SubReactor::SubReactor(int id) 
    : id_(id), running_(false) {
    epollFd_ = epoll_create1(0);
    if (epollFd_ < 0) {
        throw std::runtime_error("Failed to create epoll fd for SubReactor");
    }
    
    eventFd_ = eventfd(0, EFD_NONBLOCK);
    if (eventFd_ < 0) {
        close(epollFd_);
        throw std::runtime_error("Failed to create eventfd for SubReactor");
    }
    
    struct epoll_event event;
    event.data.fd = eventFd_;
    event.events = EPOLLIN | EPOLLET;
    if (epoll_ctl(epollFd_, EPOLL_CTL_ADD, eventFd_, &event) < 0) {
        close(eventFd_);
        close(epollFd_);
        throw std::runtime_error("Failed to add eventfd to epoll");
    }
    
    timerManager_ = std::unique_ptr<MSTimerManager>(new MSTimerManager());
}

SubReactor::~SubReactor() {
    stop();
    if (eventFd_ > 0) {
        close(eventFd_);
    }
    if (epollFd_ > 0) {
        close(epollFd_);
    }
}

void SubReactor::start() {
    running_ = true;
    thread_ = std::thread(&SubReactor::run, this);
}

void SubReactor::stop() {
    running_ = false;
    wakeup();
    if (thread_.joinable()) {
        thread_.join();
    }
}

void SubReactor::run() {
    struct epoll_event events[MS_MAX_EVENTS];
    
    while (running_) {
        timerManager_->processTimers();
        
        int nfds = epoll_wait(epollFd_, events, MS_MAX_EVENTS, 100);
        
        for (int i = 0; i < nfds; ++i) {
            int fd = events[i].data.fd;
            
            if (fd == eventFd_) {
                processPendingConnections();
                continue;
            }
            
            std::shared_ptr<MSConnection> conn;
            {
                std::lock_guard<std::mutex> lock(connectionsMutex_);
                auto it = connections_.find(fd);
                if (it != connections_.end()) {
                    conn = it->second;
                }
            }
            
            if (!conn) {
                continue;
            }
            
            if (events[i].events & EPOLLIN) {
                conn->onRead();
            }
            if (events[i].events & EPOLLOUT) {
                conn->onWrite();
            }
            if (events[i].events & (EPOLLERR | EPOLLHUP)) {
                conn->onError();
                conn->onClose();
            }
        }
    }
}

void SubReactor::addConnection(int fd) {
    {
        std::lock_guard<std::mutex> lock(pendingMutex_);
        pendingConnections_.push(fd);
    }
    wakeup();
}

void SubReactor::removeConnection(int fd) {
    std::lock_guard<std::mutex> lock(connectionsMutex_);
    connections_.erase(fd);
    epoll_ctl(epollFd_, EPOLL_CTL_DEL, fd, nullptr);
}

void SubReactor::modifyEvent(int fd, uint32_t events) {
    struct epoll_event event;
    event.data.fd = fd;
    event.events = events;
    epoll_ctl(epollFd_, EPOLL_CTL_MOD, fd, &event);
}

size_t SubReactor::getConnectionCount() const {
    std::lock_guard<std::mutex> lock(connectionsMutex_);
    return connections_.size();
}

void SubReactor::processPendingConnections() {
    uint64_t count;
    ssize_t ret = read(eventFd_, &count, sizeof(count));
    (void)ret;
    
    std::queue<int> localQueue;
    {
        std::lock_guard<std::mutex> lock(pendingMutex_);
        localQueue = std::move(pendingConnections_);
    }
    
    while (!localQueue.empty()) {
        int fd = localQueue.front();
        localQueue.pop();
        
        auto conn = std::make_shared<MSConnection>(fd, this);
        
        {
            std::lock_guard<std::mutex> lock(connectionsMutex_);
            connections_[fd] = conn;
        }
        
        struct epoll_event event;
        event.data.fd = fd;
        event.events = EPOLLIN | EPOLLET;
        epoll_ctl(epollFd_, EPOLL_CTL_ADD, fd, &event);
    }
}

void SubReactor::wakeup() {
    uint64_t count = 1;
    ssize_t ret = write(eventFd_, &count, sizeof(count));
    (void)ret;
}

MainReactor::MainReactor(int port, int subReactorCount)
    : port_(port), running_(false), nextReactor_(0) {
    epollFd_ = epoll_create1(0);
    if (epollFd_ < 0) {
        throw std::runtime_error("Failed to create epoll fd for MainReactor");
    }
    
    setupListenSocket();
    
    for (int i = 0; i < subReactorCount; ++i) {
        subReactors_.push_back(std::unique_ptr<SubReactor>(new SubReactor(i)));
    }
}

MainReactor::~MainReactor() {
    stop();
    
    for (auto& subReactor : subReactors_) {
        subReactor->stop();
    }
    
    if (listenFd_ > 0) {
        close(listenFd_);
    }
    if (epollFd_ > 0) {
        close(epollFd_);
    }
}

void MainReactor::start() {
    running_ = true;
    
    for (auto& subReactor : subReactors_) {
        subReactor->start();
    }
    
    thread_ = std::thread(&MainReactor::run, this);
}

void MainReactor::stop() {
    running_ = false;
    if (thread_.joinable()) {
        thread_.join();
    }
}

void MainReactor::run() {
    struct epoll_event events[MS_MAX_EVENTS];
    
    struct epoll_event listenEvent;
    listenEvent.data.fd = listenFd_;
    listenEvent.events = EPOLLIN | EPOLLET;
    epoll_ctl(epollFd_, EPOLL_CTL_ADD, listenFd_, &listenEvent);
    
    while (running_) {
        int nfds = epoll_wait(epollFd_, events, MS_MAX_EVENTS, 100);
        
        for (int i = 0; i < nfds; ++i) {
            int fd = events[i].data.fd;
            if (fd == listenFd_) {
                acceptConnection();
            }
        }
    }
}

void MainReactor::acceptConnection() {
    while (true) {
        struct sockaddr_in clientAddr;
        socklen_t clientLen = sizeof(clientAddr);
        int clientFd = accept(listenFd_, (struct sockaddr*)&clientAddr, &clientLen);
        
        if (clientFd < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                break;
            }
            std::cerr << "Accept error: " << strerror(errno) << std::endl;
            break;
        }
        
        setNonBlocking(clientFd);
        distributeConnection(clientFd);
    }
}

void MainReactor::distributeConnection(int fd) {
    int reactorId = nextReactor_.fetch_add(1) % subReactors_.size();
    subReactors_[reactorId]->addConnection(fd);
}

size_t MainReactor::getTotalConnectionCount() const {
    size_t total = 0;
    for (const auto& subReactor : subReactors_) {
        total += subReactor->getConnectionCount();
    }
    return total;
}

void MainReactor::setNonBlocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

void MainReactor::setupListenSocket() {
    listenFd_ = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0);
    if (listenFd_ < 0) {
        throw std::runtime_error("Failed to create listen socket");
    }
    
    int opt = 1;
    setsockopt(listenFd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    setsockopt(listenFd_, SOL_SOCKET, SO_REUSEPORT, &opt, sizeof(opt));
    
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port_);
    addr.sin_addr.s_addr = INADDR_ANY;
    
    if (bind(listenFd_, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        close(listenFd_);
        throw std::runtime_error("Failed to bind listen socket");
    }
    
    if (listen(listenFd_, SOMAXCONN) < 0) {
        close(listenFd_);
        throw std::runtime_error("Failed to listen on socket");
    }
    
    std::cout << "MainReactor listening on port " << port_ << std::endl;
}

MasterSlaveReactor::MasterSlaveReactor(int port, int subReactorCount) {
    mainReactor_ = std::unique_ptr<MainReactor>(new MainReactor(port, subReactorCount));
}

MasterSlaveReactor::~MasterSlaveReactor() {
    stop();
}

void MasterSlaveReactor::start() {
    mainReactor_->start();
}

void MasterSlaveReactor::stop() {
    mainReactor_->stop();
}

size_t MasterSlaveReactor::getTotalConnectionCount() const {
    return mainReactor_->getTotalConnectionCount();
}

}
