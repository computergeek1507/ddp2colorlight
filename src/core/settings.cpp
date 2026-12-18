#include "settings.h"

#include <cstdlib>
#include <fstream>
#include <map>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#define MKDIR(p) mkdir(p, 0755)
#endif

static std::string settingsDir() {
#ifdef _WIN32
    const char* appdata = std::getenv("APPDATA");
    std::string base = appdata ? appdata : ".";
    return base + "\\ddp2colorlight";
#else
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    std::string base;
    if (xdg && *xdg) base = xdg;
    else if (const char* home = std::getenv("HOME")) base = std::string(home) + "/.config";
    else base = ".";
    return base + "/ddp2colorlight";
#endif
}

std::string settingsPath() {
#ifdef _WIN32
    return settingsDir() + "\\settings.ini";
#else
    return settingsDir() + "/settings.ini";
#endif
}

bool loadSettings(EngineConfig& c) {
    std::ifstream f(settingsPath());
    if (!f) return false;
    std::map<std::string, std::string> kv;
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        auto eq = line.find('=');
        if (eq == std::string::npos || line[0] == '#') continue;
        kv[line.substr(0, eq)] = line.substr(eq + 1);
    }
    auto geti = [&](const char* k, int& v) {
        auto it = kv.find(k);
        if (it != kv.end()) v = std::atoi(it->second.c_str());
    };
    auto gets = [&](const char* k, std::string& v) {
        auto it = kv.find(k);
        if (it != kv.end()) v = it->second;
    };
    gets("iface", c.iface);
    geti("width", c.width);
    geti("height", c.height);
    geti("port", c.port);
    gets("bind", c.bindAddr);
    if (kv.count("start_channel")) c.startChannel = std::atol(kv["start_channel"].c_str());
    gets("order", c.inputOrder);
    geti("brightness", c.brightnessPct);
    geti("card_brightness", c.cardBrightness);
    if (kv.count("gamma")) c.gamma = float(std::atof(kv["gamma"].c_str()));
    geti("idle_flush_ms", c.idleFlushMs);
    geti("refresh_ms", c.refreshMs);
    geti("sync_delay_us", c.syncDelayUs);
    int b = c.blankOnStop ? 1 : 0;
    geti("blank_on_stop", b);
    c.blankOnStop = b != 0;
    if (kv.count("test_mode")) parseTestMode(kv["test_mode"], c.testMode);
    geti("test_fps", c.testFps);
    return true;
}

bool saveSettings(const EngineConfig& c) {
    MKDIR(settingsDir().c_str());
    std::ofstream f(settingsPath(), std::ios::trunc);
    if (!f) return false;
    f << "iface=" << c.iface << "\n"
      << "width=" << c.width << "\n"
      << "height=" << c.height << "\n"
      << "port=" << c.port << "\n"
      << "bind=" << c.bindAddr << "\n"
      << "start_channel=" << c.startChannel << "\n"
      << "order=" << c.inputOrder << "\n"
      << "brightness=" << c.brightnessPct << "\n"
      << "card_brightness=" << c.cardBrightness << "\n"
      << "gamma=" << c.gamma << "\n"
      << "idle_flush_ms=" << c.idleFlushMs << "\n"
      << "refresh_ms=" << c.refreshMs << "\n"
      << "sync_delay_us=" << c.syncDelayUs << "\n"
      << "blank_on_stop=" << (c.blankOnStop ? 1 : 0) << "\n"
      << "test_mode=" << kTestModeNames[int(c.testMode)] << "\n"
      << "test_fps=" << c.testFps << "\n";
    return bool(f);
}
