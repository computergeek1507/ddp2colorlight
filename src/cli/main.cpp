// ddp2colorlight - receive DDP and drive a Colorlight receiver card over raw Ethernet.
//
// Headless command line. The GUI is ddp2colorlight-gui.

#include "engine.h"
#include "settings.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

namespace {
std::atomic<bool> g_run{true};
void onSignal(int) { g_run = false; }

void usage(const char* argv0) {
    fprintf(stderr,
            "Usage: %s -i <iface> -w W -H H [options]\n"
            "\n"
            "Interface:\n"
            "  -i, --iface IFACE       Ethernet interface wired to the Colorlight card:\n"
            "                          a number from --list, the exact name, or part of\n"
            "                          the name/description (e.g. \"Ethernet 2\", Realtek)\n"
            "  -l, --list              List interfaces and exit\n"
            "      --saved             Run with the settings saved by ddp2colorlight-gui\n"
            "\n"
            "Size:\n"
            "  -w, --width N           Display width in pixels\n"
            "  -H, --height N          Display height in pixels\n"
            "\n"
            "Options:\n"
            "  -p, --port N            DDP UDP port (default 4048)\n"
            "  -b, --bind ADDR         Local IPv4 address to listen on (default any)\n"
            "  -s, --start-channel N   First DDP channel to use, 1-based (default 1)\n"
            "  -o, --order RGB         Channel order of incoming data (default RGB)\n"
            "  -B, --brightness N      Brightness percent 0-100, scales pixel data (default 100)\n"
            "      --card-brightness N Brightness value sent to the card 0-255 (default 255)\n"
            "  -g, --gamma F           Gamma correction (default 1.0 = off)\n"
            "  -t, --test [MODE]       Show a test pattern instead of listening for DDP.\n"
            "                          MODE: outline (default), bars, grid, gradient, scroll,\n"
            "                                cycle, red, green, blue, white\n"
            "      --test-fps N        Test pattern frame rate (default 20)\n"
            "      --sync-delay-us N   Delay before the display/latch frame (default 0)\n"
            "      --idle-flush-ms N   Output a frame if no PUSH after N ms idle (default 25, 0=off)\n"
            "      --refresh-ms N      Resend last frame every N ms when idle (default 0=off)\n"
            "      --no-blank          Do not blank the display on exit\n"
            "  -v, --verbose           Print stats every 5 seconds\n"
            "  -h, --help\n"
            "\n"
            "GUI settings file: %s\n",
            argv0, settingsPath().c_str());
}

bool argVal(int& i, int argc, char** argv, const char* s, const char* l, const char*& out) {
    if (std::strcmp(argv[i], s) == 0 || (l && std::strcmp(argv[i], l) == 0)) {
        if (i + 1 >= argc) {
            fprintf(stderr, "missing value for %s\n", argv[i]);
            std::exit(1);
        }
        out = argv[++i];
        return true;
    }
    return false;
}
} // namespace

int main(int argc, char** argv) {
    if (argc == 1) { usage(argv[0]); return 1; }

    EngineConfig cfg;
    cfg.width = cfg.height = 0;
    bool verbose = false, list = false, saved = false;

    for (int i = 1; i < argc; ++i) {
        const char* v = nullptr;
        if (argVal(i, argc, argv, "-i", "--iface", v)) cfg.iface = v;
        else if (argVal(i, argc, argv, "-w", "--width", v)) cfg.width = std::atoi(v);
        else if (argVal(i, argc, argv, "-H", "--height", v)) cfg.height = std::atoi(v);
        else if (argVal(i, argc, argv, "-p", "--port", v)) cfg.port = std::atoi(v);
        else if (argVal(i, argc, argv, "-b", "--bind", v)) cfg.bindAddr = v;
        else if (argVal(i, argc, argv, "-s", "--start-channel", v)) cfg.startChannel = std::atol(v);
        else if (argVal(i, argc, argv, "-o", "--order", v)) cfg.inputOrder = v;
        else if (argVal(i, argc, argv, "-B", "--brightness", v)) cfg.brightnessPct = std::atoi(v);
        else if (argVal(i, argc, argv, "--card-brightness", nullptr, v)) cfg.cardBrightness = std::atoi(v);
        else if (argVal(i, argc, argv, "-g", "--gamma", v)) cfg.gamma = float(std::atof(v));
        else if (argVal(i, argc, argv, "--sync-delay-us", nullptr, v)) cfg.syncDelayUs = std::atoi(v);
        else if (argVal(i, argc, argv, "--idle-flush-ms", nullptr, v)) cfg.idleFlushMs = std::atoi(v);
        else if (argVal(i, argc, argv, "--refresh-ms", nullptr, v)) cfg.refreshMs = std::atoi(v);
        else if (argVal(i, argc, argv, "--test-fps", nullptr, v)) cfg.testFps = std::atoi(v);
        else if (!std::strcmp(argv[i], "-t") || !std::strcmp(argv[i], "--test")) {
            cfg.test = true;
            if (i + 1 < argc && argv[i + 1][0] != '-' && !parseTestMode(argv[++i], cfg.testMode)) {
                fprintf(stderr, "unknown test mode '%s'\n", argv[i]);
                return 1;
            }
        }
        else if (!std::strcmp(argv[i], "--no-blank")) cfg.blankOnStop = false;
        else if (!std::strcmp(argv[i], "-l") || !std::strcmp(argv[i], "--list")) list = true;
        else if (!std::strcmp(argv[i], "--saved")) saved = true;
        else if (!std::strcmp(argv[i], "-v") || !std::strcmp(argv[i], "--verbose")) verbose = true;
        else if (!std::strcmp(argv[i], "-h") || !std::strcmp(argv[i], "--help")) { usage(argv[0]); return 0; }
        else { fprintf(stderr, "unknown option %s\n", argv[i]); usage(argv[0]); return 1; }
    }

    if (list) {
        auto ifs = listInterfaces();
        if (ifs.empty()) printf("no interfaces found\n");
        for (size_t k = 0; k < ifs.size(); ++k)
            printf("%2zu: %-40s %s\n", k + 1, ifs[k].first.c_str(), ifs[k].second.c_str());
        return 0;
    }

    if (saved) {
        bool test = cfg.test;
        if (!loadSettings(cfg)) {
            fprintf(stderr, "no saved settings at %s\n", settingsPath().c_str());
            return 1;
        }
        cfg.test = test;
    }

    if (cfg.iface.empty() || cfg.width <= 0 || cfg.height <= 0) { usage(argv[0]); return 1; }

    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);

    Engine engine;
    std::string err;
    if (!engine.start(cfg, err)) {
        fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    printf("ddp2colorlight: %dx%d on %s\n", cfg.width, cfg.height, engine.deviceName().c_str());
    if (cfg.test)
        printf("test pattern '%s' at %d fps - Ctrl+C to stop\n", kTestModeNames[int(cfg.testMode)], cfg.testFps);
    else
        printf("listening for DDP on UDP %d, start channel %ld (%zu channels)\n", cfg.port, cfg.startChannel,
               size_t(cfg.width) * cfg.height * 3);
    fflush(stdout);

    auto lastStats = std::chrono::steady_clock::now();
    while (g_run && engine.running()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (verbose && std::chrono::steady_clock::now() - lastStats >= std::chrono::seconds(5)) {
            auto s = engine.stats();
            printf("out %llu (%.1f fps)  ddp frames %llu  packets %llu  bad %llu  seq gaps %llu  send errors %llu\n",
                   (unsigned long long)s.framesOut, s.fps, (unsigned long long)s.ddpFrames,
                   (unsigned long long)s.ddpPackets, (unsigned long long)s.badPackets,
                   (unsigned long long)s.seqGaps, (unsigned long long)s.sendErrors);
            fflush(stdout);
            lastStats = std::chrono::steady_clock::now();
        }
    }
    engine.stop();
    return 0;
}
