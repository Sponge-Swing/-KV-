#include "../include/binary_protocol.h"
#include <sstream>

namespace kvstore {

BinaryProtocolCodec::BinaryProtocolCodec(std::shared_ptr<KVStoreEngine> engine)
    : engine_(engine) {}

std::vector<uint8_t> BinaryProtocolCodec::encodeRequest(BinaryCommand cmd, uint32_t requestId,
                                                        const std::vector<std::string>& args) {
    std::vector<uint8_t> body;
    
    writeUint32(body, static_cast<uint32_t>(args.size()));
    for (const auto& arg : args) {
        writeString(body, arg);
    }
    
    std::vector<uint8_t> message;
    BinaryHeader header;
    header.magic = BinaryHeader::MAGIC;
    header.version = BinaryHeader::VERSION;
    header.command = static_cast<uint8_t>(cmd);
    header.flags = 0;
    header.requestId = requestId;
    header.bodyLength = static_cast<uint32_t>(body.size());
    
    const uint8_t* headerPtr = reinterpret_cast<const uint8_t*>(&header);
    message.insert(message.end(), headerPtr, headerPtr + sizeof(BinaryHeader));
    message.insert(message.end(), body.begin(), body.end());
    
    return message;
}

bool BinaryProtocolCodec::decodeRequest(const uint8_t* data, size_t len, BinaryRequest& request) {
    if (len < sizeof(BinaryHeader)) {
        return false;
    }
    
    std::memcpy(&request.header, data, sizeof(BinaryHeader));
    
    if (request.header.magic != BinaryHeader::MAGIC) {
        return false;
    }
    
    if (request.header.version != BinaryHeader::VERSION) {
        return false;
    }
    
    if (len < sizeof(BinaryHeader) + request.header.bodyLength) {
        return false;
    }
    
    request.body.assign(data + sizeof(BinaryHeader), 
                        data + sizeof(BinaryHeader) + request.header.bodyLength);
    
    return true;
}

bool BinaryProtocolCodec::decodeRequest(const std::vector<uint8_t>& data, BinaryRequest& request) {
    return decodeRequest(data.data(), data.size(), request);
}

std::vector<uint8_t> BinaryProtocolCodec::encodeResponse(uint32_t requestId, BinaryStatus status,
                                                         const std::string& errorMsg,
                                                         const std::vector<uint8_t>& data) {
    std::vector<uint8_t> body;
    
    writeUint16(body, static_cast<uint16_t>(status));
    writeString(body, errorMsg);
    writeUint32(body, static_cast<uint32_t>(data.size()));
    body.insert(body.end(), data.begin(), data.end());
    
    std::vector<uint8_t> message;
    BinaryHeader header;
    header.magic = BinaryHeader::MAGIC;
    header.version = BinaryHeader::VERSION;
    header.command = 0;
    header.flags = 0;
    header.requestId = requestId;
    header.bodyLength = static_cast<uint32_t>(body.size());
    
    const uint8_t* headerPtr = reinterpret_cast<const uint8_t*>(&header);
    message.insert(message.end(), headerPtr, headerPtr + sizeof(BinaryHeader));
    message.insert(message.end(), body.begin(), body.end());
    
    return message;
}

bool BinaryProtocolCodec::decodeResponse(const uint8_t* data, size_t len, BinaryResponse& response) {
    if (len < sizeof(BinaryHeader) + 2) {
        return false;
    }
    
    std::memcpy(&response.header, data, sizeof(BinaryHeader));
    
    if (response.header.magic != BinaryHeader::MAGIC) {
        return false;
    }
    
    size_t offset = sizeof(BinaryHeader);
    
    response.statusCode = readUint16(data + offset);
    offset += 2;
    
    if (offset + 4 > len) return false;
    uint32_t errorMsgLen = readUint32(data + offset);
    offset += 4;
    
    if (offset + errorMsgLen > len) return false;
    response.errorMessage.assign(reinterpret_cast<const char*>(data + offset), errorMsgLen);
    offset += errorMsgLen;
    
    if (offset + 4 > len) return false;
    uint32_t dataLen = readUint32(data + offset);
    offset += 4;
    
    if (offset + dataLen > len) return false;
    response.data.assign(data + offset, data + offset + dataLen);
    
    return true;
}

bool BinaryProtocolCodec::decodeResponse(const std::vector<uint8_t>& data, BinaryResponse& response) {
    return decodeResponse(data.data(), data.size(), response);
}

bool BinaryProtocolCodec::hasCompleteMessage(const uint8_t* data, size_t len) {
    if (len < sizeof(BinaryHeader)) {
        return false;
    }
    
    BinaryHeader header;
    std::memcpy(&header, data, sizeof(BinaryHeader));
    
    if (header.magic != BinaryHeader::MAGIC) {
        return false;
    }
    
    return len >= sizeof(BinaryHeader) + header.bodyLength;
}

bool BinaryProtocolCodec::hasCompleteMessage(const std::vector<uint8_t>& data) {
    return hasCompleteMessage(data.data(), data.size());
}

std::string BinaryProtocolCodec::binaryToText(const BinaryRequest& request) {
    std::ostringstream oss;
    
    auto cmd = static_cast<BinaryCommand>(request.header.command);
    
    switch (cmd) {
        case BinaryCommand::GET: oss << "GET"; break;
        case BinaryCommand::SET: oss << "SET"; break;
        case BinaryCommand::DEL: oss << "DEL"; break;
        case BinaryCommand::EXISTS: oss << "EXISTS"; break;
        case BinaryCommand::INCR: oss << "INCR"; break;
        case BinaryCommand::DECR: oss << "DECR"; break;
        case BinaryCommand::PING: oss << "PING"; break;
        case BinaryCommand::INFO: oss << "INFO"; break;
        case BinaryCommand::QUIT: oss << "QUIT"; break;
        default: oss << "UNKNOWN"; break;
    }
    
    std::vector<std::string> args = parseArgs(request);
    for (const auto& arg : args) {
        oss << " " << arg;
    }
    
    return oss.str();
}

std::vector<uint8_t> BinaryProtocolCodec::textToBinary(const std::string& textCommand, uint32_t requestId) {
    std::istringstream iss(textCommand);
    std::string cmdStr;
    iss >> cmdStr;
    
    BinaryCommand cmd = BinaryCommand::GET;
    if (cmdStr == "GET") cmd = BinaryCommand::GET;
    else if (cmdStr == "SET") cmd = BinaryCommand::SET;
    else if (cmdStr == "DEL") cmd = BinaryCommand::DEL;
    else if (cmdStr == "EXISTS") cmd = BinaryCommand::EXISTS;
    else if (cmdStr == "INCR") cmd = BinaryCommand::INCR;
    else if (cmdStr == "DECR") cmd = BinaryCommand::DECR;
    else if (cmdStr == "PING") cmd = BinaryCommand::PING;
    else if (cmdStr == "INFO") cmd = BinaryCommand::INFO;
    else if (cmdStr == "QUIT") cmd = BinaryCommand::QUIT;
    
    std::vector<std::string> args;
    std::string arg;
    while (iss >> arg) {
        args.push_back(arg);
    }
    
    return encodeRequest(cmd, requestId, args);
}

std::vector<uint8_t> BinaryProtocolCodec::processBinaryRequest(const BinaryRequest& request) {
    uint32_t requestId = request.header.requestId;
    BinaryCommand cmd = static_cast<BinaryCommand>(request.header.command);
    std::vector<std::string> args = parseArgs(request);
    
    switch (cmd) {
        case BinaryCommand::GET:
            return handleGet(args, requestId);
        case BinaryCommand::SET:
            return handleSet(args, requestId);
        case BinaryCommand::DEL:
            return handleDel(args, requestId);
        case BinaryCommand::EXISTS:
            return handleExists(args, requestId);
        case BinaryCommand::INCR:
            return handleIncr(args, requestId);
        case BinaryCommand::DECR:
            return handleDecr(args, requestId);
        case BinaryCommand::PING:
            return handlePing(args, requestId);
        case BinaryCommand::INFO:
            return handleInfo(args, requestId);
        case BinaryCommand::QUIT:
            return makeResponse(requestId, BinaryStatus::OK, "BYE");
        default:
            return makeResponse(requestId, BinaryStatus::ERROR_INVALID_COMMAND, "Unknown command");
    }
}

std::string BinaryProtocolCodec::readString(const uint8_t* data, size_t& offset, size_t maxLen) {
    if (offset + 4 > maxLen) return "";
    
    uint32_t len = readUint32(data + offset);
    offset += 4;
    
    if (offset + len > maxLen) return "";
    
    std::string result(reinterpret_cast<const char*>(data + offset), len);
    offset += len;
    
    return result;
}

std::vector<std::string> BinaryProtocolCodec::parseArgs(const BinaryRequest& request) {
    std::vector<std::string> args;
    
    if (request.body.size() < 4) return args;
    
    size_t offset = 0;
    uint32_t argCount = readUint32(request.body.data());
    offset += 4;
    
    for (uint32_t i = 0; i < argCount && offset < request.body.size(); ++i) {
        std::string arg = readString(request.body.data(), offset, request.body.size());
        if (!arg.empty()) {
            args.push_back(arg);
        }
    }
    
    return args;
}

std::vector<uint8_t> BinaryProtocolCodec::handleGet(const std::vector<std::string>& args, uint32_t requestId) {
    if (args.empty()) {
        return makeResponse(requestId, BinaryStatus::ERROR_INVALID_ARGS, "Wrong number of arguments");
    }
    
    std::string value;
    auto result = engine_->get(args[0], value);
    if (result.success) {
        std::vector<uint8_t> data(value.begin(), value.end());
        return makeResponse(requestId, BinaryStatus::OK, "", data);
    } else {
        return makeResponse(requestId, BinaryStatus::ERROR_KEY_NOT_FOUND, "Key not found");
    }
}

std::vector<uint8_t> BinaryProtocolCodec::handleSet(const std::vector<std::string>& args, uint32_t requestId) {
    if (args.size() < 2) {
        return makeResponse(requestId, BinaryStatus::ERROR_INVALID_ARGS, "Wrong number of arguments");
    }
    
    auto result = engine_->put(args[0], args[1]);
    if (result.success) {
        return makeResponse(requestId, BinaryStatus::OK, "OK");
    } else {
        return makeResponse(requestId, BinaryStatus::ERROR_INTERNAL, result.message);
    }
}

std::vector<uint8_t> BinaryProtocolCodec::handleDel(const std::vector<std::string>& args, uint32_t requestId) {
    if (args.empty()) {
        return makeResponse(requestId, BinaryStatus::ERROR_INVALID_ARGS, "Wrong number of arguments");
    }
    
    auto result = engine_->remove(args[0]);
    if (result.success) {
        return makeResponse(requestId, BinaryStatus::OK_DELETED, "1");
    } else {
        return makeResponse(requestId, BinaryStatus::OK, "0");
    }
}

std::vector<uint8_t> BinaryProtocolCodec::handleExists(const std::vector<std::string>& args, uint32_t requestId) {
    if (args.empty()) {
        return makeResponse(requestId, BinaryStatus::ERROR_INVALID_ARGS, "Wrong number of arguments");
    }
    
    std::string value;
    auto result = engine_->get(args[0], value);
    std::vector<uint8_t> data = { static_cast<uint8_t>(result.success ? 1 : 0) };
    return makeResponse(requestId, BinaryStatus::OK, "", data);
}

std::vector<uint8_t> BinaryProtocolCodec::handleIncr(const std::vector<std::string>& args, uint32_t requestId) {
    if (args.empty()) {
        return makeResponse(requestId, BinaryStatus::ERROR_INVALID_ARGS, "Wrong number of arguments");
    }
    
    std::string value;
    auto result = engine_->get(args[0], value);
    if (!result.success) {
        engine_->put(args[0], "1");
        std::vector<uint8_t> data = {'1'};
        return makeResponse(requestId, BinaryStatus::OK, "", data);
    }
    
    try {
        long long val = std::stoll(value);
        val++;
        engine_->put(args[0], std::to_string(val));
        std::vector<uint8_t> data(std::to_string(val).begin(), std::to_string(val).end());
        return makeResponse(requestId, BinaryStatus::OK, "", data);
    } catch (...) {
        return makeResponse(requestId, BinaryStatus::ERROR_TYPE_MISMATCH, "Value is not an integer");
    }
}

std::vector<uint8_t> BinaryProtocolCodec::handleDecr(const std::vector<std::string>& args, uint32_t requestId) {
    if (args.empty()) {
        return makeResponse(requestId, BinaryStatus::ERROR_INVALID_ARGS, "Wrong number of arguments");
    }
    
    std::string value;
    auto result = engine_->get(args[0], value);
    if (!result.success) {
        engine_->put(args[0], "-1");
        std::vector<uint8_t> data = {'-', '1'};
        return makeResponse(requestId, BinaryStatus::OK, "", data);
    }
    
    try {
        long long val = std::stoll(value);
        val--;
        engine_->put(args[0], std::to_string(val));
        std::vector<uint8_t> data(std::to_string(val).begin(), std::to_string(val).end());
        return makeResponse(requestId, BinaryStatus::OK, "", data);
    } catch (...) {
        return makeResponse(requestId, BinaryStatus::ERROR_TYPE_MISMATCH, "Value is not an integer");
    }
}

std::vector<uint8_t> BinaryProtocolCodec::handlePing(const std::vector<std::string>& args, uint32_t requestId) {
    if (args.empty()) {
        return makeResponse(requestId, BinaryStatus::OK, "PONG");
    } else {
        return makeResponse(requestId, BinaryStatus::OK, args[0]);
    }
}

std::vector<uint8_t> BinaryProtocolCodec::handleInfo(const std::vector<std::string>& args, uint32_t requestId) {
    std::string info = "# Server\nbinary_protocol_version:1.0\n";
    std::vector<uint8_t> data(info.begin(), info.end());
    return makeResponse(requestId, BinaryStatus::OK, "", data);
}

std::vector<uint8_t> BinaryProtocolCodec::makeResponse(uint32_t requestId, BinaryStatus status,
                                                       const std::string& errorMsg,
                                                       const std::vector<uint8_t>& data) {
    return encodeResponse(requestId, status, errorMsg, data);
}

}
