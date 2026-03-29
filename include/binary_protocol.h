#pragma once
#ifndef BINARY_PROTOCOL_H
#define BINARY_PROTOCOL_H

#include "kvstore_engine.h"
#include <string>
#include <vector>
#include <cstdint>
#include <cstring>
#include <memory>

namespace kvstore {

#pragma pack(push, 1)

struct BinaryHeader {
    uint8_t magic;
    uint8_t version;
    uint8_t command;
    uint8_t flags;
    uint32_t requestId;
    uint32_t bodyLength;
    
    static constexpr uint8_t MAGIC = 0x4D;
    static constexpr uint8_t VERSION = 0x01;
};

#pragma pack(pop)

enum class BinaryCommand : uint8_t {
    GET = 0x01,
    SET = 0x02,
    DEL = 0x03,
    EXISTS = 0x04,
    INCR = 0x05,
    DECR = 0x06,
    LPUSH = 0x10,
    RPUSH = 0x11,
    LPOP = 0x12,
    RPOP = 0x13,
    LLEN = 0x14,
    LRANGE = 0x15,
    HSET = 0x20,
    HGET = 0x21,
    HDEL = 0x22,
    HEXISTS = 0x23,
    HGETALL = 0x24,
    SADD = 0x30,
    SREM = 0x31,
    SMEMBERS = 0x32,
    SISMEMBER = 0x33,
    ZADD = 0x40,
    ZREM = 0x41,
    ZRANGE = 0x42,
    ZSCORE = 0x43,
    PING = 0xF0,
    INFO = 0xF1,
    QUIT = 0xFF
};

enum class BinaryStatus : uint16_t {
    OK = 0x0000,
    OK_CREATED = 0x0001,
    OK_DELETED = 0x0002,
    ERROR_UNKNOWN = 0x1000,
    ERROR_INVALID_COMMAND = 0x1001,
    ERROR_INVALID_ARGS = 0x1002,
    ERROR_KEY_NOT_FOUND = 0x1003,
    ERROR_TYPE_MISMATCH = 0x1004,
    ERROR_OUT_OF_RANGE = 0x1005,
    ERROR_INTERNAL = 0x1FFF
};

struct BinaryRequest {
    BinaryHeader header;
    std::vector<uint8_t> body;
};

struct BinaryResponse {
    BinaryHeader header;
    uint16_t statusCode;
    std::string errorMessage;
    std::vector<uint8_t> data;
};

class BinaryProtocolCodec {
public:
    BinaryProtocolCodec(std::shared_ptr<KVStoreEngine> engine);
    ~BinaryProtocolCodec() = default;
    
    std::vector<uint8_t> encodeRequest(BinaryCommand cmd, uint32_t requestId,
                                       const std::vector<std::string>& args);
    bool decodeRequest(const uint8_t* data, size_t len, BinaryRequest& request);
    bool decodeRequest(const std::vector<uint8_t>& data, BinaryRequest& request);
    
    std::vector<uint8_t> encodeResponse(uint32_t requestId, BinaryStatus status,
                                        const std::string& errorMsg,
                                        const std::vector<uint8_t>& data);
    bool decodeResponse(const uint8_t* data, size_t len, BinaryResponse& response);
    bool decodeResponse(const std::vector<uint8_t>& data, BinaryResponse& response);
    
    static size_t headerSize() { return sizeof(BinaryHeader); }
    static size_t minMessageSize() { return sizeof(BinaryHeader) + 4; }
    
    bool hasCompleteMessage(const uint8_t* data, size_t len);
    bool hasCompleteMessage(const std::vector<uint8_t>& data);
    
    std::string binaryToText(const BinaryRequest& request);
    std::vector<uint8_t> textToBinary(const std::string& textCommand, uint32_t requestId = 0);
    
    std::vector<uint8_t> processBinaryRequest(const BinaryRequest& request);

private:
    std::shared_ptr<KVStoreEngine> engine_;
    
    void writeUint16(std::vector<uint8_t>& buf, uint16_t val);
    void writeUint32(std::vector<uint8_t>& buf, uint32_t val);
    void writeString(std::vector<uint8_t>& buf, const std::string& str);
    
    uint16_t readUint16(const uint8_t* data);
    uint32_t readUint32(const uint8_t* data);
    std::string readString(const uint8_t* data, size_t& offset, size_t maxLen);
    
    std::vector<std::string> parseArgs(const BinaryRequest& request);
    
    std::vector<uint8_t> handleGet(const std::vector<std::string>& args, uint32_t requestId);
    std::vector<uint8_t> handleSet(const std::vector<std::string>& args, uint32_t requestId);
    std::vector<uint8_t> handleDel(const std::vector<std::string>& args, uint32_t requestId);
    std::vector<uint8_t> handleExists(const std::vector<std::string>& args, uint32_t requestId);
    std::vector<uint8_t> handleIncr(const std::vector<std::string>& args, uint32_t requestId);
    std::vector<uint8_t> handleDecr(const std::vector<std::string>& args, uint32_t requestId);
    std::vector<uint8_t> handlePing(const std::vector<std::string>& args, uint32_t requestId);
    std::vector<uint8_t> handleInfo(const std::vector<std::string>& args, uint32_t requestId);
    
    std::vector<uint8_t> makeResponse(uint32_t requestId, BinaryStatus status,
                                      const std::string& errorMsg = "",
                                      const std::vector<uint8_t>& data = {});
};

inline void BinaryProtocolCodec::writeUint16(std::vector<uint8_t>& buf, uint16_t val) {
    buf.push_back(static_cast<uint8_t>(val >> 8));
    buf.push_back(static_cast<uint8_t>(val & 0xFF));
}

inline void BinaryProtocolCodec::writeUint32(std::vector<uint8_t>& buf, uint32_t val) {
    buf.push_back(static_cast<uint8_t>(val >> 24));
    buf.push_back(static_cast<uint8_t>((val >> 16) & 0xFF));
    buf.push_back(static_cast<uint8_t>((val >> 8) & 0xFF));
    buf.push_back(static_cast<uint8_t>(val & 0xFF));
}

inline void BinaryProtocolCodec::writeString(std::vector<uint8_t>& buf, const std::string& str) {
    writeUint32(buf, static_cast<uint32_t>(str.size()));
    buf.insert(buf.end(), str.begin(), str.end());
}

inline uint16_t BinaryProtocolCodec::readUint16(const uint8_t* data) {
    return (static_cast<uint16_t>(data[0]) << 8) | data[1];
}

inline uint32_t BinaryProtocolCodec::readUint32(const uint8_t* data) {
    return (static_cast<uint32_t>(data[0]) << 24) |
           (static_cast<uint32_t>(data[1]) << 16) |
           (static_cast<uint32_t>(data[2]) << 8) |
           static_cast<uint32_t>(data[3]);
}

}

#endif
