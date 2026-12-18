// ddp2colorlight-gui - Dear ImGui front end for the DDP -> Colorlight engine.

#include "engine.h"
#include "settings.h"

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl2.h>

#include <GLFW/glfw3.h>

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

namespace {

const char* const kOrders[] = {"RGB", "RBG", "GRB", "GBR", "BRG", "BGR"};

struct Ui {
    EngineConfig cfg;
    Engine engine;

    std::vector<std::pair<std::string, std::string>> ifaces;
    std::vector<std::string> ifaceLabels;
    int ifaceSel = 0;
    int orderSel = 0;

    std::string message;
    bool messageIsError = false;

    void refreshInterfaces() {
        std::string current = ifaces.empty() ? cfg.iface : ifaces[size_t(ifaceSel)].first;
        ifaces = listInterfaces();
        ifaceLabels.clear();
        ifaceSel = 0;
        for (size_t k = 0; k < ifaces.size(); ++k) {
            const auto& [name, desc] = ifaces[k];
            ifaceLabels.push_back(desc.empty() ? name : desc);
            if (name == current) ifaceSel = int(k);
        }
    }

    void setMessage(const std::string& m, bool error) {
        message = m;
        messageIsError = error;
    }

    void start() {
        if (ifaces.empty()) return setMessage("No network interfaces found (is Npcap installed?)", true);
        cfg.iface = ifaces[size_t(ifaceSel)].first;
        cfg.inputOrder = kOrders[orderSel];
        std::string err;
        if (!engine.start(cfg, err)) return setMessage(err, true);
        saveSettings(cfg);
        setMessage("Running on " + engine.deviceName(), false);
    }

    void stop() {
        engine.stop();
        setMessage("Stopped", false);
    }
};

void helpMarker(const char* text) {
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    if (ImGui::BeginItemTooltip()) {
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30.0f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

void label(const char* text) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(text);
    ImGui::SameLine(ImGui::GetFontSize() * 9.5f);
}

void drawUi(Ui& ui) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::Begin("main", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);

    EngineConfig& c = ui.cfg;
    const bool running = ui.engine.running();
    const float fs = ImGui::GetFontSize();

    // ---------------------------------------------------------- output settings (fixed while running)
    ImGui::SeparatorText("Output");
    ImGui::BeginDisabled(running);

    label("Interface");
    ImGui::SetNextItemWidth(-fs * 5.5f);
    const char* preview = ui.ifaceLabels.empty() ? "(none found)" : ui.ifaceLabels[size_t(ui.ifaceSel)].c_str();
    if (ImGui::BeginCombo("##iface", preview)) {
        for (size_t k = 0; k < ui.ifaceLabels.size(); ++k) {
            const bool sel = int(k) == ui.ifaceSel;
            if (ImGui::Selectable(ui.ifaceLabels[k].c_str(), sel)) ui.ifaceSel = int(k);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", ui.ifaces[k].first.c_str());
            if (sel) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button("Refresh", ImVec2(-1, 0))) ui.refreshInterfaces();

    label("Width x Height");
    ImGui::SetNextItemWidth(fs * 7);
    ImGui::InputInt("##w", &c.width, 0);
    ImGui::SameLine();
    ImGui::TextUnformatted("x");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(fs * 7);
    ImGui::InputInt("##h", &c.height, 0);
    c.width = std::clamp(c.width, 1, 65535);
    c.height = std::clamp(c.height, 1, 65535);
    ImGui::SameLine();
    ImGui::TextDisabled("%ld channels", long(c.width) * c.height * 3);

    label("DDP port");
    ImGui::SetNextItemWidth(fs * 7);
    ImGui::InputInt("##port", &c.port, 0);
    c.port = std::clamp(c.port, 1, 65535);
    ImGui::SameLine();
    ImGui::TextUnformatted("  Start channel");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(fs * 7);
    int sc = int(c.startChannel);
    if (ImGui::InputInt("##start", &sc, 0)) c.startChannel = std::max(1, sc);

    label("Input order");
    ImGui::SetNextItemWidth(fs * 7);
    ImGui::Combo("##order", &ui.orderSel, kOrders, IM_ARRAYSIZE(kOrders));
    helpMarker("Channel order of the incoming DDP data. Use RGB if the xLights model is RGB.");

    ImGui::EndDisabled();

    // ---------------------------------------------------------- live settings
    ImGui::SeparatorText("Levels");
    bool levels = false;
    label("Brightness");
    ImGui::SetNextItemWidth(-1);
    levels |= ImGui::SliderInt("##bright", &c.brightnessPct, 0, 100, "%d %%");
    label("Card brightness");
    ImGui::SetNextItemWidth(-1);
    levels |= ImGui::SliderInt("##card", &c.cardBrightness, 0, 255);
    label("Gamma");
    ImGui::SetNextItemWidth(-1);
    bool gammaChanged = ImGui::SliderFloat("##gamma", &c.gamma, 0.5f, 3.0f, "%.2f");
    if (running && levels) ui.engine.setBrightness(c.brightnessPct, c.cardBrightness);
    if (running && gammaChanged) ui.engine.setGamma(c.gamma);

    ImGui::SeparatorText("Test");
    bool testChanged = ImGui::Checkbox("Test pattern", &c.test);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(fs * 9);
    int mode = int(c.testMode);
    if (ImGui::Combo("##mode", &mode, kTestModeNames, IM_ARRAYSIZE(kTestModeNames))) {
        c.testMode = TestMode(mode);
        testChanged = true;
    }
    helpMarker("outline: border, diagonal, corners TL red / TR green / BL blue / BR yellow, ticks every 16 px\n"
               "bars / grid / gradient: colour and edge checks\n"
               "scroll: moving lines (refresh / tearing)\n"
               "cycle: R, G, B, W, off\n"
               "red / green / blue / white: solid colour");
    if (running && testChanged) ui.engine.setTest(c.test, c.testMode);

    // ---------------------------------------------------------- start / stop
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    const ImVec2 btn(fs * 8, fs * 2);
    if (!running) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.15f, 0.55f, 0.25f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.65f, 0.30f, 1.0f));
        if (ImGui::Button("Start", btn)) ui.start();
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.65f, 0.20f, 0.20f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.75f, 0.25f, 0.25f, 1.0f));
        if (ImGui::Button("Stop", btn)) ui.stop();
    }
    ImGui::PopStyleColor(2);

    ImGui::SameLine();
    ImGui::BeginGroup();
    if (ui.engine.running()) {
        if (c.test) ImGui::TextColored(ImVec4(1, 0.85f, 0.2f, 1), "TEST PATTERN (%s)", kTestModeNames[int(c.testMode)]);
        else ImGui::TextColored(ImVec4(0.3f, 0.9f, 0.4f, 1), "RUNNING - listening for DDP on UDP %d", c.port);
    } else {
        ImGui::TextDisabled("STOPPED");
    }
    auto s = ui.engine.stats();
    ImGui::Text("Output %.1f fps   (%llu frames, %llu send errors)", s.fps, (unsigned long long)s.framesOut,
                (unsigned long long)s.sendErrors);
    ImGui::EndGroup();
    ImGui::Text("DDP: %llu frames   %llu packets   %llu bad   %llu sequence gaps", (unsigned long long)s.ddpFrames,
                (unsigned long long)s.ddpPackets, (unsigned long long)s.badPackets, (unsigned long long)s.seqGaps);

    if (!ui.message.empty()) {
        ImGui::Spacing();
        ImGui::PushTextWrapPos(0);
        if (ui.messageIsError) ImGui::TextColored(ImVec4(1, 0.4f, 0.4f, 1), "%s", ui.message.c_str());
        else ImGui::TextUnformatted(ui.message.c_str());
        ImGui::PopTextWrapPos();
    }

    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - ImGui::GetFrameHeightWithSpacing());
    ImGui::TextDisabled("Settings: %s", settingsPath().c_str());

    ImGui::End();
}

} // namespace

int main(int, char**) {
    if (!glfwInit()) {
#ifdef _WIN32
        MessageBoxA(nullptr, "Could not initialise GLFW", "ddp2colorlight", MB_ICONERROR);
#else
        fprintf(stderr, "Could not initialise GLFW (no display?)\n");
#endif
        return 1;
    }

    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);
    GLFWwindow* window = glfwCreateWindow(580, 470, "ddp2colorlight", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    float xs = 1.0f, ys = 1.0f;
    glfwGetWindowContentScale(window, &xs, &ys);
    const float scale = std::max(1.0f, xs);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    // Prefer a system UI font, fall back to ImGui's built-in one.
    static const char* const kFonts[] = {
#ifdef _WIN32
        "C:\\Windows\\Fonts\\segoeui.ttf",
        "C:\\Windows\\Fonts\\tahoma.ttf",
#else
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/noto/NotoSans-Regular.ttf",
#endif
    };
    ImFont* font = nullptr;
    for (const char* f : kFonts) {
        if (FILE* fp = fopen(f, "rb")) {
            fclose(fp);
            font = io.Fonts->AddFontFromFileTTF(f, 16.0f * scale);
            if (font) break;
        }
    }
    if (!font) {
        ImFontConfig fontCfg;
        fontCfg.SizePixels = 15.0f * scale;
        io.Fonts->AddFontDefault(&fontCfg);
    }

    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.FrameRounding = 3.0f;
    style.GrabRounding = 3.0f;
    style.WindowPadding = ImVec2(12, 10);
    style.ItemSpacing = ImVec2(8, 6);
    style.ScaleAllSizes(scale);

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL2_Init();

    Ui ui;
    loadSettings(ui.cfg);
    ui.cfg.test = false;
    for (int i = 0; i < IM_ARRAYSIZE(kOrders); ++i)
        if (ui.cfg.inputOrder == kOrders[i]) ui.orderSel = i;
    ui.refreshInterfaces();
    ui.setMessage(ui.ifaces.empty()
#ifdef _WIN32
                      ? "No interfaces found. Install Npcap from https://npcap.com"
#else
                      ? "No interfaces found"
#endif
                      : "Select the network port connected to the Colorlight card and press Start.",
                  ui.ifaces.empty());

    while (!glfwWindowShouldClose(window)) {
        // idle at ~10 fps, enough for the stats; input wakes it immediately
        glfwWaitEventsTimeout(0.1);

        ImGui_ImplOpenGL2_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        drawUi(ui);
        ImGui::Render();

        int w, h;
        glfwGetFramebufferSize(window, &w, &h);
        glViewport(0, 0, w, h);
        glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL2_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    ui.engine.stop();
    if (!ui.ifaces.empty()) ui.cfg.iface = ui.ifaces[size_t(ui.ifaceSel)].first;
    ui.cfg.inputOrder = kOrders[ui.orderSel];
    ui.cfg.test = false;
    saveSettings(ui.cfg);

    ImGui_ImplOpenGL2_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
