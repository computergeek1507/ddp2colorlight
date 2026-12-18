#pragma once
// Test patterns for checking panel layout and card mapping.

#include <cstdint>
#include <string>
#include <vector>

enum class TestMode { Outline, Bars, Grid, Gradient, Scroll, Cycle, Red, Green, Blue, White };

// Names in the same order as TestMode.
extern const char* const kTestModeNames[10];
bool parseTestMode(const std::string& m, TestMode& out);

// px: width*height*3 RGB. frame: animation counter (patterns assume ~20 fps).
void fillTestPattern(std::vector<uint8_t>& px, int width, int height, TestMode mode, int frame);
