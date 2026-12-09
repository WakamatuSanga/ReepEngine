#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace ReepEngine {

inline constexpr uint16_t kDefaultBlenderLiveSyncPort = 50000;

struct BlenderUdpReceiverStatus {
    bool isRunning = false;
    std::string address = "127.0.0.1";
    uint16_t port = kDefaultBlenderLiveSyncPort;
    uint64_t packetCount = 0;
    size_t lastPacketSize = 0;
    std::string lastReceiveTime;
    std::string lastError;
};

} // namespace ReepEngine
