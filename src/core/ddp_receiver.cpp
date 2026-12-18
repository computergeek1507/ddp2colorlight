#include "ddp_receiver.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
using socklen_t = int;
#define CLOSESOCK closesocket
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#define CLOSESOCK close
#endif

namespace {
constexpr uint8_t kFlagVerMask = 0xC0;
constexpr uint8_t kFlagVer1 = 0x40;
constexpr uint8_t kFlagTimecode = 0x10;
constexpr uint8_t kFlagStorage = 0x08;
constexpr uint8_t kFlagReply = 0x04;
constexpr uint8_t kFlagQuery = 0x02;
constexpr uint8_t kFlagPush = 0x01;
constexpr uint8_t kIdDefault = 1;
constexpr uint8_t kIdAll = 255;
} // namespace

DdpReceiver::DdpReceiver(uint16_t port, size_t bufferSize, const char* bindAddr)
    : m_buf(bufferSize, 0), m_rx(1500 + 64) {
#ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
    auto fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
#ifdef _WIN32
    if (fd == INVALID_SOCKET) { fprintf(stderr, "socket(UDP) failed: %d\n", WSAGetLastError()); return; }
#else
    if (fd < 0) { perror("socket(UDP)"); return; }
#endif

    int yes = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof(yes));
    int rcvbuf = 8 * 1024 * 1024;
    setsockopt(fd, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&rcvbuf), sizeof(rcvbuf));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bindAddr && *bindAddr && inet_pton(AF_INET, bindAddr, &addr.sin_addr) != 1) {
        fprintf(stderr, "bad bind address '%s'\n", bindAddr);
        CLOSESOCK(fd);
        return;
    }
    if (bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        fprintf(stderr, "bind(UDP port %u) failed\n", unsigned(port));
        CLOSESOCK(fd);
        return;
    }
    m_fd = static_cast<intptr_t>(fd);
    m_lastData = std::chrono::steady_clock::now();
}

DdpReceiver::~DdpReceiver() {
    if (m_fd >= 0) CLOSESOCK(static_cast<decltype(socket(0, 0, 0))>(m_fd));
#ifdef _WIN32
    WSACleanup();
#endif
}

bool DdpReceiver::handlePacket(const uint8_t* d, size_t len) {
    if (len < 10 || (d[0] & kFlagVerMask) != kFlagVer1) {
        ++m_stats.badPackets;
        return false;
    }
    const uint8_t flags = d[0];
    if (flags & (kFlagQuery | kFlagReply | kFlagStorage)) return false; // not pixel data
    const uint8_t id = d[3];
    if (id != kIdDefault && id != kIdAll && id != 0) return false;

    const size_t hdr = (flags & kFlagTimecode) ? 14 : 10;
    if (len < hdr) { ++m_stats.badPackets; return false; }

    int seq = d[1] & 0x0F;
    if (seq != 0) { // 0 = sequence numbers not used
        if (m_lastSeq > 0) {
            int expect = (m_lastSeq % 15) + 1;
            if (seq != expect) ++m_stats.seqGaps;
        }
        m_lastSeq = seq;
    }

    const uint32_t offset = (uint32_t(d[4]) << 24) | (uint32_t(d[5]) << 16) |
                            (uint32_t(d[6]) << 8) | uint32_t(d[7]);
    size_t dlen = (size_t(d[8]) << 8) | size_t(d[9]);
    dlen = std::min(dlen, len - hdr);

    ++m_stats.packets;
    if (offset < m_buf.size()) {
        size_t n = std::min(dlen, m_buf.size() - offset);
        std::memcpy(&m_buf[offset], d + hdr, n);
    }
    m_pending = true;
    m_lastData = std::chrono::steady_clock::now();
    return (flags & kFlagPush) != 0;
}

bool DdpReceiver::poll(int timeoutMs, int idleFlushMs) {
    if (m_fd < 0) return false;
    const auto fd = static_cast<decltype(socket(0, 0, 0))>(m_fd);

#ifdef _WIN32
    WSAPOLLFD pfd{};
    pfd.fd = fd;
    pfd.events = POLLRDNORM;
    int r = WSAPoll(&pfd, 1, timeoutMs);
#else
    pollfd pfd{fd, POLLIN, 0};
    int r = ::poll(&pfd, 1, timeoutMs);
#endif

    bool frameReady = false;
    if (r > 0) {
        // Drain everything that is queued, stop at the first push.
        for (;;) {
#ifdef _WIN32
            u_long avail = 0;
            ioctlsocket(fd, FIONREAD, &avail);
            if (avail == 0) break;
            int n = recv(fd, reinterpret_cast<char*>(m_rx.data()), int(m_rx.size()), 0);
#else
            ssize_t n = recv(fd, m_rx.data(), m_rx.size(), MSG_DONTWAIT);
#endif
            if (n <= 0) break;
            if (handlePacket(m_rx.data(), static_cast<size_t>(n))) {
                frameReady = true;
                break;
            }
        }
    }

    // Senders that never set PUSH (or a lost push packet): flush when idle.
    if (!frameReady && m_pending && idleFlushMs > 0) {
        auto idle = std::chrono::steady_clock::now() - m_lastData;
        if (idle >= std::chrono::milliseconds(idleFlushMs)) frameReady = true;
    }

    if (frameReady) {
        m_pending = false;
        ++m_stats.frames;
    }
    return frameReady;
}
