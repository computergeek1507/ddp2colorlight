#pragma once
// Raw Ethernet frame sender. Linux uses AF_PACKET; other platforms (or
// -DDDP2CL_USE_PCAP=ON) use libpcap / Npcap.

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

class RawEthernet {
public:
    virtual ~RawEthernet() = default;
    // Sends one complete Ethernet frame (dest MAC .. payload, no FCS).
    virtual bool send(const uint8_t* frame, size_t len) = 0;

    static std::unique_ptr<RawEthernet> open(const std::string& iface, std::string& err);
    // (name, description) of interfaces usable with open().
    static std::vector<std::pair<std::string, std::string>> listInterfaces();
};
