#pragma once
// Runs the DDP -> Colorlight bridge (or a test pattern) on a worker thread.
// Shared by the command-line and GUI front ends.

#include "test_patterns.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

struct EngineConfig {
    std::string iface;              // number, name or part of description (see resolveInterface)
    int width = 128;
    int height = 64;
    int port = 4048;
    std::string bindAddr;           // empty = all local addresses
    long startChannel = 1;          // 1-based
    std::string inputOrder = "RGB";
    int brightnessPct = 100;
    int cardBrightness = 255;
    float gamma = 1.0f;
    int idleFlushMs = 25;
    int refreshMs = 0;
    int syncDelayUs = 0;
    bool blankOnStop = true;
    bool test = false;
    TestMode testMode = TestMode::Outline;
    int testFps = 20;
};

struct EngineStats {
    uint64_t framesOut = 0;
    uint64_t ddpFrames = 0;
    uint64_t ddpPackets = 0;
    uint64_t badPackets = 0;
    uint64_t seqGaps = 0;
    uint64_t sendErrors = 0;
    double fps = 0.0;               // output frames per second, last second
};

// (device name, description) pairs; description includes the Windows friendly name.
std::vector<std::pair<std::string, std::string>> listInterfaces();

// Accepts a 1-based number from listInterfaces(), an exact device name, the
// Windows friendly name, or a unique case-insensitive part of the name/description.
bool resolveInterface(const std::string& want, std::string& device, std::string& err);

class Engine {
public:
    Engine();
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    bool start(const EngineConfig& cfg, std::string& err);
    void stop();
    bool running() const { return m_running; }
    const std::string& deviceName() const { return m_device; }

    // Live controls, safe to call from any thread while running.
    void setTest(bool on, TestMode mode);
    void setBrightness(int pct, int card);
    void setGamma(float gamma);

    EngineStats stats() const;

private:
    struct Impl;
    void run();

    std::unique_ptr<Impl> m_impl;
    std::thread m_thread;
    std::atomic<bool> m_running{false};
    std::atomic<bool> m_stop{false};
    std::string m_device;

    std::atomic<bool> m_test{false};
    std::atomic<int> m_testMode{0};
    std::atomic<int> m_brightnessPct{100};
    std::atomic<int> m_cardBrightness{255};
    std::atomic<float> m_gamma{1.0f};
    std::atomic<bool> m_levelsDirty{false};

    mutable std::mutex m_statsMutex;
    EngineStats m_stats;
};
