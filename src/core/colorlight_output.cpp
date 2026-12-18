#include "colorlight_output.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <thread>

namespace {
constexpr uint8_t kDstMac[6] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66};
constexpr uint8_t kSrcMac[6] = {0x22, 0x22, 0x33, 0x44, 0x55, 0x66};
constexpr size_t kEthHdr = 14;
constexpr size_t kMinFrame = 60; // without FCS
} // namespace

ColorlightOutput::ColorlightOutput(RawEthernet& eth, const ColorlightConfig& cfg)
    : m_eth(eth), m_cfg(cfg), m_pkt(kEthHdr + 1500, 0) {
    std::string order = cfg.inputOrder;
    std::transform(order.begin(), order.end(), order.begin(), ::toupper);
    if (order.size() != 3 || order.find('R') == std::string::npos ||
        order.find('G') == std::string::npos || order.find('B') == std::string::npos)
        throw std::invalid_argument("color order must be a permutation of RGB");

    // Card wants B,G,R on the wire.
    const char wire[3] = {'B', 'G', 'R'};
    for (int i = 0; i < 3; ++i) m_srcIdx[i] = static_cast<int>(order.find(wire[i]));

    buildLut();
}

void ColorlightOutput::buildLut() {
    const double scale = std::clamp(m_cfg.brightnessPct, 0, 100) / 100.0;
    const double gamma = m_cfg.gamma > 0.0f ? static_cast<double>(m_cfg.gamma) : 1.0;
    for (int i = 0; i < 256; ++i) {
        double v = i / 255.0;
        if (gamma != 1.0) v = std::pow(v, gamma);
        m_lut[i] = static_cast<uint8_t>(std::lround(255.0 * v * scale));
    }
}

void ColorlightOutput::setBrightness(int pct, uint8_t card) {
    m_cfg.brightnessPct = pct;
    m_cfg.cardBrightness = card;
    buildLut();
}

void ColorlightOutput::setGamma(float gamma) {
    m_cfg.gamma = gamma;
    buildLut();
}

void ColorlightOutput::writeHeader(uint16_t etherType) {
    std::memcpy(&m_pkt[0], kDstMac, 6);
    std::memcpy(&m_pkt[6], kSrcMac, 6);
    m_pkt[12] = static_cast<uint8_t>(etherType >> 8);
    m_pkt[13] = static_cast<uint8_t>(etherType & 0xFF);
}

bool ColorlightOutput::flush(size_t payloadLen) {
    size_t len = kEthHdr + payloadLen;
    if (len < kMinFrame) {
        std::memset(&m_pkt[len], 0, kMinFrame - len);
        len = kMinFrame;
    }
    return m_eth.send(m_pkt.data(), len);
}

bool ColorlightOutput::sendFrame(const uint8_t* pixels) {
    bool ok = true;
    const uint8_t b = m_cfg.cardBrightness;
    uint8_t* p = &m_pkt[kEthHdr];

    // Brightness frame
    writeHeader(static_cast<uint16_t>(0x0A00 | b));
    std::memset(p, 0, 63);
    p[0] = b; p[1] = b; p[2] = b; p[3] = 0xFF;
    ok &= flush(63);

    // Row data
    const size_t rowBytes = static_cast<size_t>(m_cfg.width) * 3;
    for (int row = 0; row < m_cfg.height; ++row) {
        const uint8_t* src = pixels + row * rowBytes;
        for (int off = 0; off < m_cfg.width; off += kMaxPixelsPerPacket) {
            const int count = std::min(kMaxPixelsPerPacket, m_cfg.width - off);
            writeHeader(static_cast<uint16_t>(0x5500 | ((row >> 8) & 0xFF)));
            p[0] = static_cast<uint8_t>(row & 0xFF);
            p[1] = static_cast<uint8_t>(off >> 8);
            p[2] = static_cast<uint8_t>(off & 0xFF);
            p[3] = static_cast<uint8_t>(count >> 8);
            p[4] = static_cast<uint8_t>(count & 0xFF);
            p[5] = 0x08;
            p[6] = 0x88;
            uint8_t* dst = p + 7;
            const uint8_t* s = src + off * 3;
            for (int i = 0; i < count; ++i, s += 3, dst += 3) {
                dst[0] = m_lut[s[m_srcIdx[0]]];
                dst[1] = m_lut[s[m_srcIdx[1]]];
                dst[2] = m_lut[s[m_srcIdx[2]]];
            }
            ok &= flush(7 + static_cast<size_t>(count) * 3);
        }
    }

    if (m_cfg.syncDelayUs > 0)
        std::this_thread::sleep_for(std::chrono::microseconds(m_cfg.syncDelayUs));

    // Display (latch) frame
    writeHeader(0x0101);
    std::memset(p, 0, 98);
    p[21] = b; p[22] = 0x05; p[24] = b; p[25] = b; p[26] = b;
    ok &= flush(98);
    return ok;
}
