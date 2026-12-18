#include "test_patterns.h"

#include <algorithm>
#include <string>


const char* const kTestModeNames[10] = {"outline", "bars",  "grid",  "gradient", "scroll",
                                       "cycle",  "red",   "green", "blue",     "white"};

bool parseTestMode(const std::string& m, TestMode& out) {
    for (int i = 0; i < 10; ++i)
        if (m == kTestModeNames[i]) { out = static_cast<TestMode>(i); return true; }
    return false;
}

namespace {
inline void setPx(std::vector<uint8_t>& px, int w, int x, int y, uint8_t r, uint8_t g, uint8_t b) {
    uint8_t* p = &px[(size_t(y) * w + x) * 3];
    p[0] = r; p[1] = g; p[2] = b;
}

} // namespace

void fillTestPattern(std::vector<uint8_t>& px, int w, int h, TestMode mode, int frame) {
    std::fill(px.begin(), px.end(), 0);

    switch (mode) {
    case TestMode::Red: case TestMode::Green: case TestMode::Blue: case TestMode::White: {
        uint8_t r = (mode == TestMode::Red || mode == TestMode::White) ? 255 : 0;
        uint8_t g = (mode == TestMode::Green || mode == TestMode::White) ? 255 : 0;
        uint8_t b = (mode == TestMode::Blue || mode == TestMode::White) ? 255 : 0;
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) setPx(px, w, x, y, r, g, b);
        break;
    }
    case TestMode::Cycle: { // R, G, B, W, off - one second each at 20fps
        static const uint8_t seq[5][3] = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {255, 255, 255}, {0, 0, 0}};
        const uint8_t* c = seq[(frame / 20) % 5];
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) setPx(px, w, x, y, c[0], c[1], c[2]);
        break;
    }
    case TestMode::Bars: {
        static const uint8_t bars[8][3] = {{255, 255, 255}, {255, 255, 0}, {0, 255, 255}, {0, 255, 0},
                                           {255, 0, 255},   {255, 0, 0},   {0, 0, 255},   {0, 0, 0}};
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const uint8_t* c = bars[(x * 8) / w];
                setPx(px, w, x, y, c[0], c[1], c[2]);
            }
        break;
    }
    case TestMode::Gradient:
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                int band = (y * 4) / h; // R, G, B, W ramps top to bottom
                uint8_t v = uint8_t((x * 255) / std::max(1, w - 1));
                setPx(px, w, x, y, (band == 0 || band == 3) ? v : 0, (band == 1 || band == 3) ? v : 0,
                      (band == 2 || band == 3) ? v : 0);
            }
        break;
    case TestMode::Grid:
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                if (x % 8 == 0 || y % 8 == 0) setPx(px, w, x, y, 64, 64, 64);
                if (x % 32 == 0 || y % 32 == 0 || x == w - 1 || y == h - 1) setPx(px, w, x, y, 255, 255, 255);
            }
        break;
    case TestMode::Scroll:
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                if (x == frame % w) setPx(px, w, x, y, 0, 255, 0);
                if (y == frame % h) setPx(px, w, x, y, 255, 0, 0);
            }
        break;
    case TestMode::Outline: {
        // White border and diagonal, coloured corner blocks (TL red, TR green,
        // BL blue, BR yellow), tick marks every 16 px along the top and left edges.
        const int blk = std::max(1, std::min(w, h) / 8);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const bool border = x == 0 || y == 0 || x == w - 1 || y == h - 1;
                const bool diag = x >= (y * w) / h && x < std::max((y + 1) * w / h, (y * w) / h + 1);
                const bool tick = (y < 3 && x % 16 == 0) || (x < 3 && y % 16 == 0);
                const bool left = x < blk, right = x >= w - blk, top = y < blk, bottom = y >= h - blk;
                if (top && left) setPx(px, w, x, y, 255, 0, 0);
                else if (top && right) setPx(px, w, x, y, 0, 255, 0);
                else if (bottom && left) setPx(px, w, x, y, 0, 0, 255);
                else if (bottom && right) setPx(px, w, x, y, 255, 255, 0);
                else if (border || diag || tick) setPx(px, w, x, y, 255, 255, 255);
                else setPx(px, w, x, y, 24, 24, 24);
            }
        if ((frame / 10) % 2 == 0) setPx(px, w, 0, 0, 255, 255, 255); // blinking (0,0)
        break;
    }
    }
}
