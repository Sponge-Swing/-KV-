#pragma once
#ifndef CONSISTENT_HASH_ROUTER_H
#define CONSISTENT_HASH_ROUTER_H

#include <string>
#include <vector>
#include <map>
#include <unordered_map>
#include <mutex>
#include <memory>
#include <functional>
#include <chrono>
#include <atomic>
#include <thread>

namespace kvstore {

struct NodeInfo {
    std::string id;
    std::string host;
    int port;
    std::string address;
    std::vector<uint32_t> slots;
    bool isMaster;
    std::string masterId;
    std::chrono::steady_clock::time_point lastPing;
    bool isOnline{true};
    
    NodeInfo() : port(0), isMaster(true), isOnline(true) {}
    
    NodeInfo(const std::string& id, const std::string& host, int port, bool master = true)
        : id(id), host(host), port(port), isMaster(master), isOnline(true) {
        address = host + ":" + std::to_string(port);
    }
    
    NodeInfo(const NodeInfo& other)
        : id(other.id), host(other.host), port(other.port), address(other.address),
          slots(other.slots), isMaster(other.isMaster), masterId(other.masterId),
          lastPing(other.lastPing), isOnline(other.isOnline) {}
    
    NodeInfo& operator=(const NodeInfo& other) {
        if (this != &other) {
            id = other.id;
            host = other.host;
            port = other.port;
            address = other.address;
            slots = other.slots;
            isMaster = other.isMaster;
            masterId = other.masterId;
            lastPing = other.lastPing;
            isOnline = other.isOnline;
        }
        return *this;
    }
};

struct SlotRange {
    uint32_t start;
    uint32_t end;
    std::string nodeId;
};

struct RouterStats {
    std::atomic<uint64_t> totalRequests{0};
    std::atomic<uint64_t> routedRequests{0};
    std::atomic<uint64_t> movedRequests{0};
    std::atomic<uint64_t> askRequests{0};
    std::atomic<uint64_t> failedRequests{0};
    
    void reset() {
        totalRequests = 0;
        routedRequests = 0;
        movedRequests = 0;
        askRequests = 0;
        failedRequests = 0;
    }
};

class ConsistentHashRouter {
public:
    static constexpr int VIRTUAL_NODES = 160;
    static constexpr int MAX_SLOTS = 16384;
    
    ConsistentHashRouter(int virtualNodes = VIRTUAL_NODES);
    ~ConsistentHashRouter() = default;
    
    void addNode(const std::string& nodeId, const std::string& host, int port, bool isMaster = true);
    void removeNode(const std::string& nodeId);
    bool hasNode(const std::string& nodeId) const;
    
    std::string getNode(const std::string& key);
    std::string getNodeBySlot(uint32_t slot);
    
    uint32_t getKeySlot(const std::string& key) const;
    
    void updateNodeStatus(const std::string& nodeId, bool online);
    
    void assignSlotRange(uint32_t start, uint32_t end, const std::string& nodeId);
    void clearSlotAssignments();
    
    std::vector<NodeInfo> getAllNodes() const;
    std::vector<NodeInfo> getOnlineNodes() const;
    NodeInfo getNodeInfo(const std::string& nodeId) const;
    
    size_t getNodeCount() const;
    size_t getOnlineNodeCount() const;
    
    void setAutoRebalance(bool enable);
    void rebalance();
    
    const RouterStats& getStats() const { return stats_; }
    void resetStats() { stats_.reset(); }
    
    std::string getClusterInfo() const;
    std::string getNodesInfo() const;
    
    void setOnNodeChangeCallback(std::function<void(const std::string&, bool)> callback);
    
private:
    int virtualNodes_;
    
    mutable std::mutex mutex_;
    
    std::map<uint32_t, std::string> ring_;
    std::unordered_map<std::string, NodeInfo> nodes_;
    
    std::vector<SlotRange> slotAssignments_;
    std::unordered_map<uint32_t, std::string> slotToNode_;
    
    std::atomic<bool> autoRebalance_{false};
    
    RouterStats stats_;
    
    std::function<void(const std::string&, bool)> onNodeChangeCallback_;
    
    uint32_t hash(const std::string& key) const;
    void addVirtualNodes(const std::string& nodeId);
    void removeVirtualNodes(const std::string& nodeId);
    
    void distributeSlots();
    void moveSlot(uint32_t slot, const std::string& fromNode, const std::string& toNode);
};

class ClusterManager {
public:
    ClusterManager();
    ~ClusterManager();
    
    void addMasterNode(const std::string& id, const std::string& host, int port);
    void addSlaveNode(const std::string& id, const std::string& host, int port, 
                     const std::string& masterId);
    void removeNode(const std::string& id);
    
    std::string route(const std::string& key);
    
    void startHealthCheck(int intervalSeconds = 5);
    void stopHealthCheck();
    
    void setHealthCheckCallback(std::function<bool(const NodeInfo&)> callback);
    
    const RouterStats& getStats() const;
    
    std::string getClusterState() const;
    
private:
    std::unique_ptr<ConsistentHashRouter> router_;
    
    std::atomic<bool> healthCheckRunning_{false};
    std::thread healthCheckThread_;
    
    std::function<bool(const NodeInfo&)> healthCheckCallback_;
    
    void healthCheckLoop(int interval);
    bool checkNodeHealth(const NodeInfo& node);
};

}
#endif
