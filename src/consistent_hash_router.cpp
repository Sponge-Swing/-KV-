#include "../include/consistent_hash_router.h"
#include <algorithm>
#include <sstream>
#include <openssl/md5.h>
#include <openssl/sha.h>

namespace kvstore {

ConsistentHashRouter::ConsistentHashRouter(int virtualNodes)
    : virtualNodes_(virtualNodes) {
}

void ConsistentHashRouter::addNode(const std::string& nodeId, const std::string& host, 
                                   int port, bool isMaster) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (nodes_.find(nodeId) != nodes_.end()) {
        return;
    }
    
    NodeInfo node(nodeId, host, port, isMaster);
    node.lastPing = std::chrono::steady_clock::now();
    nodes_[nodeId] = node;
    
    addVirtualNodes(nodeId);
    
    if (autoRebalance_) {
        distributeSlots();
    }
    
    if (onNodeChangeCallback_) {
        onNodeChangeCallback_(nodeId, true);
    }
}

void ConsistentHashRouter::removeNode(const std::string& nodeId) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (nodes_.find(nodeId) == nodes_.end()) {
        return;
    }
    
    removeVirtualNodes(nodeId);
    nodes_.erase(nodeId);
    
    for (auto& range : slotAssignments_) {
        if (range.nodeId == nodeId) {
            range.nodeId = "";
        }
    }
    
    for (auto& [slot, node] : slotToNode_) {
        if (node == nodeId) {
            node = "";
        }
    }
    
    if (autoRebalance_) {
        distributeSlots();
    }
    
    if (onNodeChangeCallback_) {
        onNodeChangeCallback_(nodeId, false);
    }
}

bool ConsistentHashRouter::hasNode(const std::string& nodeId) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return nodes_.find(nodeId) != nodes_.end();
}

std::string ConsistentHashRouter::getNode(const std::string& key) {
    stats_.totalRequests++;
    
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (ring_.empty()) {
        stats_.failedRequests++;
        return "";
    }
    
    uint32_t slot = getKeySlot(key);
    
    if (!slotToNode_.empty()) {
        auto it = slotToNode_.find(slot);
        if (it != slotToNode_.end() && !it->second.empty()) {
            if (nodes_.count(it->second) && nodes_.at(it->second).isOnline) {
                stats_.routedRequests++;
                return it->second;
            }
        }
    }
    
    uint32_t hashVal = hash(key);
    auto it = ring_.lower_bound(hashVal);
    
    if (it == ring_.end()) {
        it = ring_.begin();
    }
    
    std::string nodeId = it->second;
    
    int attempts = 0;
    while (attempts < static_cast<int>(nodes_.size())) {
        if (nodes_.count(nodeId) && nodes_.at(nodeId).isOnline) {
            stats_.routedRequests++;
            return nodeId;
        }
        
        ++it;
        if (it == ring_.end()) {
            it = ring_.begin();
        }
        nodeId = it->second;
        attempts++;
    }
    
    stats_.failedRequests++;
    return "";
}

std::string ConsistentHashRouter::getNodeBySlot(uint32_t slot) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = slotToNode_.find(slot);
    if (it != slotToNode_.end() && !it->second.empty()) {
        return it->second;
    }
    
    if (ring_.empty()) {
        return "";
    }
    
    auto ringIt = ring_.lower_bound(slot);
    if (ringIt == ring_.end()) {
        ringIt = ring_.begin();
    }
    
    return ringIt->second;
}

uint32_t ConsistentHashRouter::getKeySlot(const std::string& key) const {
    std::string actualKey = key;
    
    size_t start = key.find('{');
    if (start != std::string::npos) {
        size_t end = key.find('}', start + 1);
        if (end != std::string::npos && end > start + 1) {
            actualKey = key.substr(start + 1, end - start - 1);
        }
    }
    
    return hash(actualKey) % MAX_SLOTS;
}

void ConsistentHashRouter::updateNodeStatus(const std::string& nodeId, bool online) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = nodes_.find(nodeId);
    if (it != nodes_.end()) {
        it->second.isOnline = online;
        it->second.lastPing = std::chrono::steady_clock::now();
    }
}

void ConsistentHashRouter::assignSlotRange(uint32_t start, uint32_t end, const std::string& nodeId) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    slotAssignments_.push_back({start, end, nodeId});
    
    for (uint32_t slot = start; slot <= end; ++slot) {
        slotToNode_[slot] = nodeId;
    }
}

void ConsistentHashRouter::clearSlotAssignments() {
    std::lock_guard<std::mutex> lock(mutex_);
    slotAssignments_.clear();
    slotToNode_.clear();
}

std::vector<NodeInfo> ConsistentHashRouter::getAllNodes() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    std::vector<NodeInfo> result;
    for (const auto& [id, node] : nodes_) {
        result.push_back(node);
    }
    return result;
}

std::vector<NodeInfo> ConsistentHashRouter::getOnlineNodes() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    std::vector<NodeInfo> result;
    for (const auto& [id, node] : nodes_) {
        if (node.isOnline) {
            result.push_back(node);
        }
    }
    return result;
}

NodeInfo ConsistentHashRouter::getNodeInfo(const std::string& nodeId) const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = nodes_.find(nodeId);
    if (it != nodes_.end()) {
        return it->second;
    }
    return NodeInfo{};
}

size_t ConsistentHashRouter::getNodeCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return nodes_.size();
}

size_t ConsistentHashRouter::getOnlineNodeCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    size_t count = 0;
    for (const auto& [id, node] : nodes_) {
        if (node.isOnline) {
            count++;
        }
    }
    return count;
}

void ConsistentHashRouter::setAutoRebalance(bool enable) {
    autoRebalance_ = enable;
}

void ConsistentHashRouter::rebalance() {
    std::lock_guard<std::mutex> lock(mutex_);
    distributeSlots();
}

std::string ConsistentHashRouter::getClusterInfo() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    std::ostringstream oss;
    oss << "cluster_state:ok\n";
    oss << "cluster_slots_assigned:" << slotToNode_.size() << "\n";
    oss << "cluster_slots_ok:" << slotToNode_.size() << "\n";
    oss << "cluster_known_nodes:" << nodes_.size() << "\n";
    oss << "cluster_size:" << nodes_.size() << "\n";
    
    return oss.str();
}

std::string ConsistentHashRouter::getNodesInfo() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    std::ostringstream oss;
    for (const auto& [id, node] : nodes_) {
        oss << id << " " << node.address << " " 
            << (node.isMaster ? "master" : "slave") << " "
            << (node.isOnline ? "online" : "offline") << "\n";
    }
    return oss.str();
}

void ConsistentHashRouter::setOnNodeChangeCallback(std::function<void(const std::string&, bool)> callback) {
    onNodeChangeCallback_ = callback;
}

uint32_t ConsistentHashRouter::hash(const std::string& key) const {
    unsigned char digest[MD5_DIGEST_LENGTH];
    MD5(reinterpret_cast<const unsigned char*>(key.c_str()), key.size(), digest);
    
    uint32_t result = 0;
    for (int i = 0; i < 4; ++i) {
        result = (result << 8) | digest[i];
    }
    return result;
}

void ConsistentHashRouter::addVirtualNodes(const std::string& nodeId) {
    for (int i = 0; i < virtualNodes_; ++i) {
        std::string virtualKey = nodeId + "#" + std::to_string(i);
        uint32_t hashVal = hash(virtualKey);
        ring_[hashVal] = nodeId;
    }
}

void ConsistentHashRouter::removeVirtualNodes(const std::string& nodeId) {
    for (int i = 0; i < virtualNodes_; ++i) {
        std::string virtualKey = nodeId + "#" + std::to_string(i);
        uint32_t hashVal = hash(virtualKey);
        ring_.erase(hashVal);
    }
}

void ConsistentHashRouter::distributeSlots() {
    if (nodes_.empty()) {
        return;
    }
    
    std::vector<std::string> onlineNodes;
    for (const auto& [id, node] : nodes_) {
        if (node.isOnline && node.isMaster) {
            onlineNodes.push_back(id);
        }
    }
    
    if (onlineNodes.empty()) {
        return;
    }
    
    slotAssignments_.clear();
    slotToNode_.clear();
    
    size_t slotsPerNode = MAX_SLOTS / onlineNodes.size();
    size_t remainder = MAX_SLOTS % onlineNodes.size();
    
    uint32_t currentSlot = 0;
    for (size_t i = 0; i < onlineNodes.size(); ++i) {
        size_t nodeSlots = slotsPerNode + (i < remainder ? 1 : 0);
        uint32_t endSlot = currentSlot + nodeSlots - 1;
        
        slotAssignments_.push_back({currentSlot, endSlot, onlineNodes[i]});
        
        for (uint32_t slot = currentSlot; slot <= endSlot; ++slot) {
            slotToNode_[slot] = onlineNodes[i];
        }
        
        currentSlot = endSlot + 1;
    }
}

void ConsistentHashRouter::moveSlot(uint32_t slot, const std::string& fromNode, 
                                    const std::string& toNode) {
    slotToNode_[slot] = toNode;
    
    for (auto& range : slotAssignments_) {
        if (range.nodeId == fromNode && slot >= range.start && slot <= range.end) {
            range.nodeId = toNode;
            break;
        }
    }
}

ClusterManager::ClusterManager()
    : router_(std::make_unique<ConsistentHashRouter>()) {
}

ClusterManager::~ClusterManager() {
    stopHealthCheck();
}

void ClusterManager::addMasterNode(const std::string& id, const std::string& host, int port) {
    router_->addNode(id, host, port, true);
}

void ClusterManager::addSlaveNode(const std::string& id, const std::string& host, int port,
                                  const std::string& masterId) {
    router_->addNode(id, host, port, false);
}

void ClusterManager::removeNode(const std::string& id) {
    router_->removeNode(id);
}

std::string ClusterManager::route(const std::string& key) {
    return router_->getNode(key);
}

void ClusterManager::startHealthCheck(int intervalSeconds) {
    if (healthCheckRunning_.exchange(true)) {
        return;
    }
    
    healthCheckThread_ = std::thread(&ClusterManager::healthCheckLoop, this, intervalSeconds);
}

void ClusterManager::stopHealthCheck() {
    healthCheckRunning_ = false;
    if (healthCheckThread_.joinable()) {
        healthCheckThread_.join();
    }
}

void ClusterManager::setHealthCheckCallback(std::function<bool(const NodeInfo&)> callback) {
    healthCheckCallback_ = callback;
}

const RouterStats& ClusterManager::getStats() const {
    return router_->getStats();
}

std::string ClusterManager::getClusterState() const {
    return router_->getClusterInfo();
}

void ClusterManager::healthCheckLoop(int interval) {
    while (healthCheckRunning_) {
        auto nodes = router_->getAllNodes();
        
        for (const auto& node : nodes) {
            bool healthy = checkNodeHealth(node);
            router_->updateNodeStatus(node.id, healthy);
        }
        
        std::this_thread::sleep_for(std::chrono::seconds(interval));
    }
}

bool ClusterManager::checkNodeHealth(const NodeInfo& node) {
    if (healthCheckCallback_) {
        return healthCheckCallback_(node);
    }
    
    return true;
}

}
