#include "engine.h"

#include "colorlight_output.h"
#include "ddp_receiver.h"
#include "raw_ethernet.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstring>

using Clock = std::chrono::steady_clock;

// ---------------------------------------------------------------- interfaces

std::vector<std::pair<std::string, std::string>> listInterfaces() {
    return RawEthernet::listInterfaces();
}

static std::string toLower(std::string s) {
    for (auto& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool resolveInterface(const std::string& want, std::string& device, std::string& err) {
    if (want.empty()) {
        err = "no network interface selected";
        return false;
    }
    auto ifs = listInterfaces();
    for (auto& i : ifs)
        if (i.first == want) { device = want; return true; }

    if (want.find_first_not_of("0123456789") == std::string::npos) {
        size_t n = std::stoul(want);
        if (n >= 1 && n <= ifs.size()) { device = ifs[n - 1].first; return true; }
        err = "interface number " + want + " is out of range (1-" + std::to_string(ifs.size()) + ")";
        return false;
    }

    const std::string w = toLower(want);
    std::vector<size_t> exact, partial;
    for (size_t k = 0; k < ifs.size(); ++k) {
        const std::string n = toLower(ifs[k].first), d = toLower(ifs[k].second);
        const std::string friendly = d.substr(0, d.find(" - "));
        if (friendly == w) exact.push_back(k);
        else if (n.find(w) != std::string::npos || d.find(w) != std::string::npos) partial.push_back(k);
    }
    const auto& hits = !exact.empty() ? exact : partial;
    if (hits.size() == 1) { device = ifs[hits[0]].first; return true; }
    if (hits.empty()) {
#ifdef _WIN32
        err = "no interface matches '" + want + "'";
        return false;
#else
        device = want; // let the OS report it
        return true;
#endif
    }
    err = "'" + want + "' matches more than one interface:";
    for (size_t k : hits) err += "\n  " + std::to_string(k + 1) + ": " + ifs[k].first + "  " + ifs[k].second;
    return false;
}

// ---------------------------------------------------------------- engine

struct Engine::Impl {
    EngineConfig cfg;
    std::unique_ptr<RawEthernet> eth;
    std::unique_ptr<ColorlightOutput> out;
    std::unique_ptr<DdpReceiver> ddp;
    std::vector<uint8_t> frame;
};

Engine::Engine() = default;
Engine::~Engine() { stop(); }

bool Engine::start(const EngineConfig& cfgIn, std::string& err) {
    stop();
    EngineConfig cfg = cfgIn;
    if (cfg.width <= 0 || cfg.height <= 0 || cfg.width > 0xFFFF || cfg.height > 0xFFFF) {
        err = "width and height must be 1-65535";
        return false;
    }
    cfg.startChannel = std::max(1L, cfg.startChannel);
    cfg.testFps = std::clamp(cfg.testFps, 1, 120);

    auto impl = std::make_unique<Impl>();
    if (!resolveInterface(cfg.iface, m_device, err)) return false;
    impl->eth = RawEthernet::open(m_device, err);
    if (!impl->eth) return false;

    ColorlightConfig oc;
    oc.width = cfg.width;
    oc.height = cfg.height;
    oc.inputOrder = cfg.inputOrder;
    oc.brightnessPct = cfg.brightnessPct;
    oc.cardBrightness = uint8_t(std::clamp(cfg.cardBrightness, 0, 255));
    oc.gamma = cfg.gamma;
    oc.syncDelayUs = cfg.syncDelayUs;
    try {
        impl->out = std::make_unique<ColorlightOutput>(*impl->eth, oc);
    } catch (const std::exception& e) {
        err = e.what();
        return false;
    }

    const size_t frameBytes = size_t(cfg.width) * cfg.height * 3;
    impl->ddp = std::make_unique<DdpReceiver>(uint16_t(cfg.port), size_t(cfg.startChannel - 1) + frameBytes,
                                              cfg.bindAddr.empty() ? nullptr : cfg.bindAddr.c_str());
    if (!impl->ddp->ok()) {
        err = "could not listen on UDP port " + std::to_string(cfg.port) +
              " (in use by another program, e.g. xLights/FPP output?)";
        return false;
    }
    impl->frame.assign(frameBytes, 0);
    impl->cfg = cfg;

    m_test = cfg.test;
    m_testMode = int(cfg.testMode);
    m_brightnessPct = cfg.brightnessPct;
    m_cardBrightness = cfg.cardBrightness;
    m_gamma = cfg.gamma;
    m_levelsDirty = false;
    {
        std::lock_guard<std::mutex> lk(m_statsMutex);
        m_stats = EngineStats{};
    }

    m_impl = std::move(impl);
    m_stop = false;
    m_running = true;
    m_thread = std::thread(&Engine::run, this);
    return true;
}

void Engine::stop() {
    m_stop = true;
    if (m_thread.joinable()) m_thread.join();
    m_running = false;
    m_impl.reset();
}

void Engine::setTest(bool on, TestMode mode) {
    m_testMode = int(mode);
    m_test = on;
}

void Engine::setBrightness(int pct, int card) {
    m_brightnessPct = std::clamp(pct, 0, 100);
    m_cardBrightness = std::clamp(card, 0, 255);
    m_levelsDirty = true;
}

void Engine::setGamma(float gamma) {
    m_gamma = gamma;
    m_levelsDirty = true;
}

EngineStats Engine::stats() const {
    std::lock_guard<std::mutex> lk(m_statsMutex);
    return m_stats;
}

void Engine::run() {
    Impl& I = *m_impl;
    const EngineConfig& cfg = I.cfg;
    const size_t offset = size_t(cfg.startChannel - 1);
    const auto testPeriod = std::chrono::microseconds(1000000 / cfg.testFps);

    uint64_t framesOut = 0, sendErrors = 0, framesAtLastSecond = 0;
    double fps = 0.0;
    int testFrame = 0;
    bool wasTest = false;
    auto nextTest = Clock::now();
    auto lastOut = Clock::now();
    auto lastSecond = Clock::now();
    auto lastStats = Clock::now();

    auto send = [&]() {
        if (!I.out->sendFrame(I.frame.data())) ++sendErrors;
        ++framesOut;
        lastOut = Clock::now();
    };

    while (!m_stop) {
        if (m_levelsDirty.exchange(false)) {
            I.out->setBrightness(m_brightnessPct, uint8_t(m_cardBrightness.load()));
            I.out->setGamma(m_gamma);
            if (!m_test) send(); // show the change immediately on a static image
        }

        const bool test = m_test;
        if (test) {
            if (!wasTest) nextTest = Clock::now();
            // keep draining DDP so the socket doesn't back up, but ignore it
            auto wait = std::chrono::duration_cast<std::chrono::milliseconds>(nextTest - Clock::now()).count();
            I.ddp->poll(int(std::clamp<long long>(wait, 0, 20)), 0);
            if (Clock::now() >= nextTest) {
                fillTestPattern(I.frame, cfg.width, cfg.height, TestMode(m_testMode.load()), testFrame++);
                send();
                nextTest += testPeriod;
                if (Clock::now() - nextTest > std::chrono::milliseconds(200)) nextTest = Clock::now();
            }
        } else {
            if (wasTest) std::fill(I.frame.begin(), I.frame.end(), 0), send(); // clear the pattern
            if (I.ddp->poll(5, cfg.idleFlushMs)) {
                std::memcpy(I.frame.data(), I.ddp->buffer().data() + offset, I.frame.size());
                send();
            } else if (cfg.refreshMs > 0 &&
                       Clock::now() - lastOut >= std::chrono::milliseconds(cfg.refreshMs)) {
                send();
            }
        }
        wasTest = test;

        auto now = Clock::now();
        if (now - lastSecond >= std::chrono::seconds(1)) {
            fps = (framesOut - framesAtLastSecond) / std::chrono::duration<double>(now - lastSecond).count();
            framesAtLastSecond = framesOut;
            lastSecond = now;
        }
        if (now - lastStats >= std::chrono::milliseconds(200)) {
            const auto& d = I.ddp->stats();
            std::lock_guard<std::mutex> lk(m_statsMutex);
            m_stats = EngineStats{framesOut, d.frames, d.packets, d.badPackets, d.seqGaps, sendErrors, fps};
            lastStats = now;
        }
    }

    if (cfg.blankOnStop) {
        std::fill(I.frame.begin(), I.frame.end(), 0);
        I.out->sendFrame(I.frame.data());
    }
}
