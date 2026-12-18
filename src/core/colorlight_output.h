#pragma once
// Colorlight receiver card (5A-75, 5A-75B, 5A-75E, i5, ...) raw Ethernet output.
//
// Protocol (as reverse engineered and used by FPP and others):
//   dest MAC 11:22:33:44:55:66, src MAC 22:22:33:44:55:66
//
//   Brightness frame  EtherType 0x0A00 | brightness, 63 byte payload
//       [0..2] = brightness R,G,B   [3] = 0xFF
//
//   Row data frame    EtherType 0x5500 | (row >> 8)
//       [0] row & 0xFF
//       [1..2] pixel offset (big endian)
//       [3..4] pixel count  (big endian)
//       [5] 0x08  [6] 0x88
//       [7..] pixels, 3 bytes each in B,G,R order (max 497 pixels per frame)
//
//   Display frame     EtherType 0x0101, 98 byte payload
//       [21] brightness  [22] 0x05  [24..26] brightness R,G,B
//       Tells the card to latch the rows it has received.
//
// Panel layout/scan/chaining is configured on the card itself (LEDVision /
// LEDUpgrade). This program only feeds the card's full display canvas.

#include "raw_ethernet.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

struct ColorlightConfig {
    int width = 128;
    int height = 64;
    std::string inputOrder = "RGB"; // channel order of the incoming DDP data
    uint8_t cardBrightness = 255;   // sent to the card in the 0x0A?? / 0x0101 frames
    int brightnessPct = 100;        // software scaling of pixel data (like the old E131Colorlight app)
    float gamma = 1.0f;
    int syncDelayUs = 0;            // pause between last row and display frame
};

class ColorlightOutput {
public:
    ColorlightOutput(RawEthernet& eth, const ColorlightConfig& cfg);

    // pixels: width*height*3 bytes, row-major, in cfg.inputOrder channel order.
    // Returns false if any frame failed to send.
    bool sendFrame(const uint8_t* pixels);

    // Can be changed between frames (call from the thread that calls sendFrame).
    void setBrightness(int pct, uint8_t card);
    void setGamma(float gamma);

    static constexpr int kMaxPixelsPerPacket = 497;

private:
    void writeHeader(uint16_t etherType);
    bool flush(size_t payloadLen);
    void buildLut();

    RawEthernet& m_eth;
    ColorlightConfig m_cfg;
    std::array<int, 3> m_srcIdx{}; // wire byte (B,G,R) -> index in input pixel
    std::array<uint8_t, 256> m_lut{};
    std::vector<uint8_t> m_pkt;
};
