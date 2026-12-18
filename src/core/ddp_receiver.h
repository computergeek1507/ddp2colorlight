#pragma once
// DDP (Distributed Display Protocol) receiver, http://www.3waylabs.com/ddp/
//
// Header (10 bytes, 14 if the timecode flag is set):
//   [0] flags  VV T S R Q P   (V=01, T=timecode, S=storage, R=reply, Q=query, P=push)
//   [1] sequence (low 4 bits)
//   [2] data type
//   [3] destination id (1 = default output device)
//   [4..7] data offset in bytes (big endian)
//   [8..9] data length (big endian)

#include <chrono>
#include <cstdint>
#include <functional>
#include <vector>

class DdpReceiver {
public:
    struct Stats {
        uint64_t packets = 0;
        uint64_t badPackets = 0;
        uint64_t frames = 0;
        uint64_t seqGaps = 0;
    };

    // bufferSize: number of channels (bytes) kept; data beyond is dropped.
    DdpReceiver(uint16_t port, size_t bufferSize, const char* bindAddr = nullptr);
    ~DdpReceiver();

    bool ok() const { return m_fd >= 0; }

    // Wait up to timeoutMs for packets. Returns true when a complete frame is
    // ready (push flag seen, or data went idle for idleFlushMs).
    bool poll(int timeoutMs, int idleFlushMs);

    const std::vector<uint8_t>& buffer() const { return m_buf; }
    const Stats& stats() const { return m_stats; }

private:
    bool handlePacket(const uint8_t* d, size_t len);

    intptr_t m_fd = -1;
    std::vector<uint8_t> m_buf;
    std::vector<uint8_t> m_rx;
    Stats m_stats;
    bool m_pending = false;
    int m_lastSeq = -1;
    std::chrono::steady_clock::time_point m_lastData;
};
