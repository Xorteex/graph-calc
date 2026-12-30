// Vulkan graphing calculator: Real and Complex modes, LaTeX input, GPU-compiled expressions.
#define GLFW_INCLUDE_VULKAN
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#include <GLFW/glfw3.h>
#include <shaderc/shaderc.hpp>

#include "mathedit.hpp"
#include "mathview.hpp"
#include "calc.hpp"
#include "examples.hpp"
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_vulkan.h"
#include "misc/cpp/imgui_stdlib.h"
#include "typeset.hpp"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#define VK_CHECK(x)                                                                          \
    do {                                                                                     \
        VkResult r_ = (x);                                                                   \
        if (r_ != VK_SUCCESS)                                                                \
            throw std::runtime_error(std::string(#x) + " failed, VkResult=" + std::to_string(static_cast<int>(r_))); \
    } while (0)

namespace {
constexpr int MAX_FRAMES = 2;

// ---- double-double on the CPU (camera center) -------------------------------------------------
struct DD { double hi = 0.0, lo = 0.0; };
inline DD ddAdd(DD a, double b) {
    double s = a.hi + b, bb = s - a.hi;
    double e = (a.hi - (s - bb)) + (b - bb) + a.lo;
    double hi = s + e;
    return {hi, e - (hi - s)};
}
inline DD ddMulD(DD a, double b) {
    double p = a.hi * b, e = std::fma(a.hi, b, -p) + a.lo * b, hi = p + e;
    return {hi, e - (hi - p)};
}
inline DD ddDivD(DD a, double b) {
    double q1 = a.hi / b;
    DD p = ddMulD(DD{q1, 0.0}, b);
    DD r = ddAdd(ddAdd(a, -p.hi), -p.lo);
    return ddAdd(DD{q1, 0.0}, r.hi / b);
}
std::string ddToString(DD x, int digits) {
    bool neg = x.hi < 0 || (x.hi == 0 && x.lo < 0);
    if (neg) { x.hi = -x.hi; x.lo = -x.lo; }
    double ip = std::floor(x.hi);
    DD f = ddAdd(x, -ip);
    if (f.hi < 0) { ip -= 1.0; f = ddAdd(f, 1.0); }
    char buf[40];
    std::snprintf(buf, sizeof buf, "%.0f", ip);
    std::string s = neg ? "-" : "";
    s += buf;
    s += '.';
    for (int i = 0; i < digits; ++i) {
        f = ddMulD(f, 10.0);
        int d = std::clamp(static_cast<int>(std::floor(f.hi)), 0, 9);
        s += static_cast<char>('0' + d);
        f = ddAdd(f, -d);
    }
    return s;
}
DD ddParse(const char* s) {
    bool neg = false;
    if (*s == '-') { neg = true; ++s; } else if (*s == '+') ++s;
    DD ip;
    while (std::isdigit(static_cast<unsigned char>(*s))) { ip = ddAdd(ddMulD(ip, 10.0), *s - '0'); ++s; }
    std::vector<int> frac;
    if (*s == '.') { ++s; while (std::isdigit(static_cast<unsigned char>(*s))) { frac.push_back(*s - '0'); ++s; } }
    DD f;
    for (int i = static_cast<int>(frac.size()) - 1; i >= 0; --i) f = ddDivD(ddAdd(f, frac[i]), 10.0);
    DD r = ddAdd(ddAdd(ip, f.hi), f.lo);
    if (neg) { r.hi = -r.hi; r.lo = -r.lo; }
    return r;
}

// The optional math font (Latin Modern Math, GUST Font License) is found by name, whatever the exact file name is.
std::filesystem::path findMathFont(const std::filesystem::path& dir) {
    std::error_code ec;
    for (auto& e : std::filesystem::directory_iterator(dir, ec)) {
        std::string n = e.path().filename().string(), ext = e.path().extension().string();
        for (char& ch : n) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (n.find("latin") != std::string::npos && n.find("math") != std::string::npos && (ext == ".otf" || ext == ".ttf")) return e.path();
    }
    return {};
}

std::filesystem::path exeDir() {
#ifdef _WIN32
    wchar_t buf[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return std::filesystem::path(std::wstring(buf, n)).parent_path();
#else
    return std::filesystem::read_symlink("/proc/self/exe").parent_path();
#endif
}

// Number as plain decimal text (LaTeX would read 1e-05 as 1 * e - 05).
std::string fmtPlain(double v) {
    if (v == 0) return "0";
    char b[64];
    std::snprintf(b, sizeof b, "%.6g", v);
    if (std::strpbrk(b, "eE")) {
        std::snprintf(b, sizeof b, "%.12f", v);
        std::string s = b;
        while (!s.empty() && s.back() == '0') s.pop_back();
        if (!s.empty() && s.back() == '.') s.pop_back();
        return s.empty() || s == "-" ? "0" : s;
    }
    return b;
}
// `text` with the value after its first top-level '=' replaced; the left side stays exactly as typed (a_{abc}, \theta, ...).
std::string withValue(const std::string& text, const std::string& value) {
    int depth = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        char c = text[i];
        if (c == '{') ++depth;
        else if (c == '}') --depth;
        else if (c == '=' && depth == 0) return text.substr(0, i + 1) + value;
    }
    return text;
}

struct UBO {
    float viewf[4], resv[4], gv[4];
    uint32_t cxb[4], cyb[4], scb[4];
    float P[64][4], C[16][4], S[16][4];
};

struct Item {
    std::string text;        // LaTeX of the line: what the calculator engine consumes
    mathedit::Doc doc;       // structured editor state (what is shown and edited)
    std::string docLatex;    // LaTeX that `doc` was last synchronised with
    float scrollX = 0;
    bool visible = true;
    ImVec4 color{0.18f, 0.44f, 0.72f, 1.0f};
    float thick = 2.5f;
    int style = 0, palette = 0;
    float freq = 0.03f, shift = 0.0f;
    double tmin = 0.0, tmax = 6.283185307179586;
    bool trace = false, tangent = false, normal = false;  // moving point on a curve
    calc::Anim traceAnim;                                  // value = x, t or theta of the point
    bool autoRange = true;                                 // polar: theta range follows the period
    bool connect = false;                                  // points from lists: draw lines between them
    bool table = false;                                    // show a value table
    double tableStart = -5, tableStep = 1;                 // table of a function
    int fit = 0;                                           // 0 = none, else FitKind + 1
    bool keys = false;                                     // mark zeros, extrema, inflection points
    bool shade = true;                                     // integral value: show the area
    bool portrait = false;                                 // differential system: many solution curves
    bool countSolutions = false;                           // system: plot of the number of solutions against a slider
    std::string countKey;                                  // inputs of the stored plot
    std::vector<float> counts;
    int numFormat = 0;                                     // value line: calc::NumFormat
    int formatVersion = -1;                                // document version of `formats`
    calc::Formatted formats[4];
    bool series = false;                                   // tools of an infinite series
    int seriesTerms = 20;
    double seriesX = 0.5;                                  // x for the terms of a series in x
    std::string seriesKey;                                 // inputs of `report`
    calc::SeriesReport report;
};
const ImVec4 kColors[] = {{0.78f, 0.27f, 0.25f, 1}, {0.18f, 0.44f, 0.72f, 1}, {0.22f, 0.55f, 0.25f, 1},
                          {0.38f, 0.26f, 0.65f, 1}, {0.98f, 0.49f, 0.0f, 1},  {0.10f, 0.10f, 0.10f, 1}};

struct Options {
    std::string example, mode, tier;
    std::vector<std::string> exprs;
    bool hasRe = false, hasIm = false, hasSpan = false;
    bool polarGrid = false, commonRegion = false, corners = false, intersections = false, keyPoints = false;
    DD re, im;
    double span = 0;
};

class App {
public:
    explicit App(const Options& o) : opts(o) {}
    ~App() { cleanup(); }
    void run() {
        initWindow();
        initVulkan();
        initImGui();
        initDocument();
        loop();
    }

private:
    Options opts;
    // ---- window / camera ------------------------------------------------------------------
    GLFWwindow* window = nullptr;
    bool framebufferResized = false;
    DD camX{0, 0}, camY{0, 0};
    double span = 10.0;
    double scrollAccum = 0, zoomLogRemaining = 0, zoomAX = 0, zoomAY = 0;
    bool dragging = false;
    int heldLine = -1, heldIndex = 0;                      // the point that the mouse moves
    bool wasPressed = false;
    double lastMx = 0, lastMy = 0;
    float zoomSmooth = 10.0f;
    int wake = 3;
    bool animating = false;
    double frameMs = 0;
    float uiScale = 1.0f;
    bool showSidebar = true;

    // ---- document ---------------------------------------------------------------------------
    bool complexMode = false;
    std::vector<Item> items;
    calc::Analysis an;
    calc::ParamMap params;
    std::map<std::string, int> slots;
    int maxTerms = 2000;
    bool showGrid = true, showAxes = true, polarGrid = false;
    bool intersect = false, showCorners = false;           // inequality lines as one region; corner points
    std::set<int> merged;                                  // lines that are part of the common region
    bool showIntersections = false;
    bool mouseTrace = true;                                // the point of a graph below the mouse
    std::vector<std::pair<ImVec2, std::string>> crossings; // where two different lines meet
    double viewBox[4] = {-10, -10, 10, 10};                // of the last overlay computation
    struct Solved { int version = -1; bool infinite = false; std::vector<std::array<double, 2>> points; };
    std::map<std::pair<size_t, size_t>, Solved> solved;    // by line pair; a system uses (line, line)
    bool stale = false;                                    // old solutions are on screen while the view moves
    std::map<size_t, std::string> solutions;               // by item: the answer of a system of equations
    bool docDirty = true;
    double lastEdit = -1;
    int docVersion = 0;
    int activeItem = 0;
    int focusItem = -1;          // item whose math editor has keyboard focus
    bool mathBoxActive = false;  // the mouse holds a math box in this frame
    double typedValue = 0;       // the number in the active value box
    bool showSource = false;     // also show the raw LaTeX of every line
    mathedit::Caret dragAnchor;
    int fieldLine = -1;
    std::vector<int> relLines;
    int forceTier = -1;

    // ---- gpu programs -------------------------------------------------------------------------
    struct Variant { VkPipeline pipe = VK_NULL_HANDLE; bool tried = false, ok = false; std::string glsl, err; };
    Variant var[3];
    bool supports[3] = {true, false, false};
    std::string baseGlsl, baseErr, compileLog;
    bool pendingBuild = false;
    bool tierLimited = false;
    int usedTier = 0;

    // ---- CPU overlays -------------------------------------------------------------------------
    struct Overlay {
        std::vector<std::vector<ImVec2>> strips, guides;  // guides: tangent and normal lines
        std::vector<ImVec2> dots;
        std::string label;  // coordinates of the traced point
        std::vector<std::pair<ImVec2, std::string>> marks;  // corner points, solutions
        std::vector<ImVec2> trail;                          // root locus
        std::vector<std::array<ImVec2, 2>> field;           // short lines and arrows
        std::vector<std::array<ImVec2, 4>> area;            // shaded strips under an integral
        std::vector<std::pair<ImVec2, std::string>> levels; // values of level curves
        ImVec2 labelAt{0, 0};
    };
    std::map<std::string, calc::Anim> paramAnim;  // by parameter name
    std::pair<int, std::string> newLine{-1, ""};   // a line to insert, from "Add as line"
    std::vector<Overlay> overlays;
    struct OKey { double cx = 1e300, cy = 0, span = 0; int W = 0, H = 0, ver = -1, terms = 0; } okey;

    // ---- vulkan -----------------------------------------------------------------------------
    VkInstance instance = VK_NULL_HANDLE;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkPhysicalDevice phys = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t queueFamily = 0;
    bool hasF64 = false;
    std::string gpuName;
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkFormat scFormat = VK_FORMAT_UNDEFINED;
    VkColorSpaceKHR scColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    VkExtent2D scExtent{};
    std::vector<VkImage> scImages;
    std::vector<VkImageView> scViews;
    std::vector<VkFramebuffer> framebuffers;
    std::vector<VkSemaphore> renderFinished;
    VkRenderPass renderPass = VK_NULL_HANDLE;
    VkDescriptorSetLayout dsl = VK_NULL_HANDLE;
    VkPipelineLayout pipeLayout = VK_NULL_HANDLE;
    VkDescriptorPool dpool = VK_NULL_HANDLE;
    VkDescriptorSet dset[MAX_FRAMES]{};
    VkBuffer ubo[MAX_FRAMES]{};
    VkDeviceMemory uboMem[MAX_FRAMES]{};
    void* uboPtr[MAX_FRAMES]{};
    VkShaderModule vertModule = VK_NULL_HANDLE;
    VkDescriptorPool imguiPool = VK_NULL_HANDLE;
    bool imguiReady = false;
    VkCommandPool cmdPool = VK_NULL_HANDLE;
    VkCommandBuffer cmdBufs[MAX_FRAMES]{};
    VkSemaphore imageAvailable[MAX_FRAMES]{};
    VkFence inFlight[MAX_FRAMES]{};
    int frame = 0;

    static App* self(GLFWwindow* w) { return static_cast<App*>(glfwGetWindowUserPointer(w)); }
    bool uiMouse() const { return imguiReady && ImGui::GetIO().WantCaptureMouse; }
    bool uiKeys() const { return focusItem >= 0 || (imguiReady && ImGui::GetIO().WantCaptureKeyboard); }

    // =========================================================================== window ======
    void initWindow() {
        if (!glfwInit()) throw std::runtime_error("glfwInit failed");
        if (!glfwVulkanSupported()) throw std::runtime_error("Vulkan not supported (install GPU drivers)");
        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
        window = glfwCreateWindow(1440, 840, "Vulkan Graphing Calculator", nullptr, nullptr);
        if (!window) throw std::runtime_error("glfwCreateWindow failed");
        glfwSetWindowUserPointer(window, this);
        glfwSetFramebufferSizeCallback(window, [](GLFWwindow* w, int, int) { self(w)->framebufferResized = true; self(w)->wake = 3; });
        glfwSetWindowRefreshCallback(window, [](GLFWwindow* w) { self(w)->wake = 3; });
        glfwSetWindowFocusCallback(window, [](GLFWwindow* w, int) { self(w)->wake = 3; });
        glfwSetCursorPosCallback(window, [](GLFWwindow* w, double, double) {
            App* a = self(w);
            if (a->mouseTrace || a->uiMouse() || glfwGetMouseButton(w, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS) a->wake = 3;
        });
        glfwSetMouseButtonCallback(window, [](GLFWwindow* w, int, int, int) { self(w)->wake = 3; });
        glfwSetCharCallback(window, [](GLFWwindow* w, unsigned int) { self(w)->wake = 3; });
        glfwSetScrollCallback(window, [](GLFWwindow* w, double, double dy) {
            App* a = self(w);
            if (!a->uiMouse()) a->scrollAccum += dy;
            a->wake = 3;
        });
        glfwSetKeyCallback(window, [](GLFWwindow* w, int key, int, int action, int) {
            App* a = self(w);
            a->wake = 3;
            if (action == GLFW_PRESS && !a->uiKeys()) a->onKey(key);
        });
    }
    void onKey(int key) {
        if (key == GLFW_KEY_R) resetView();
        else if (key == GLFW_KEY_TAB) showSidebar = !showSidebar;
    }

    // ============================================================================ camera ======
    double fbH() const { return scExtent.height ? scExtent.height : 720.0; }
    double centerMag() const { return std::max({1.0, std::fabs(camX.hi), std::fabs(camY.hi)}); }
    double minSpan() const {
        double floatLimit = 4e-6 * centerMag();
        double s = floatLimit;
        if (complexMode && hasF64) s = supports[2] ? 3e-30 : supports[1] ? 2e-14 : floatLimit;
        return s * fbH();
    }
    void clampSpan() { span = std::clamp(span, minSpan(), 1e9); }
    void resetView() {
        camX = camY = DD{};
        span = complexMode ? 4.0 : 10.0;
        zoomLogRemaining = 0;
    }
    void zoomAt(double mx, double my, double factor) {
        double fbw = scExtent.width, h = fbH();
        double sc0 = span / h;
        span = std::clamp(span * factor, minSpan(), 1e9);
        double sc1 = span / h, ox = mx - fbw / 2, oy = my - h / 2;
        camX = ddAdd(camX, ox * (sc0 - sc1));
        camY = ddAdd(camY, -oy * (sc0 - sc1));
    }
    void kickZoom(double ln, double ax, double ay) { zoomLogRemaining += ln; zoomAX = ax; zoomAY = ay; }

    // screen positions of the points of one item (framebuffer pixels)
    std::vector<ImVec2> pointsOf(size_t i) const {
        std::vector<ImVec2> out;
        if (i >= items.size() || i >= an.lines.size() || !items[i].visible) return out;
        const calc::LineInfo& L = an.lines[i];
        if (L.type != calc::LT::Point) return out;
        const double sc = span / fbH();
        auto add = [&](double x, double y) {
            out.push_back(ImVec2(static_cast<float>(scExtent.width / 2.0 + (x - camX.hi) / sc), static_cast<float>(fbH() / 2 - (y - camY.hi) / sc)));
        };
        if (L.listPoints) {
            for (auto& p : L.points) add(p[0], p[1]);
        } else if (L.tuple.size() == 2) {
            calc::Env env;
            env.complexMode = complexMode;
            env.funcs = &an.funcs;
            for (auto& kv : params) env.set(kv.first, kv.second.v);
            try { add(calc::realValue(calc::eval(*L.tuple[0], env)), calc::realValue(calc::eval(*L.tuple[1], env))); } catch (const std::exception&) {}
        }
        return out;
    }

    std::vector<std::string> sources() const {
        std::vector<std::string> src;
        for (auto& it : items) src.push_back(it.text);
        return src;
    }

    bool movable(size_t line, size_t index) const {
        const calc::Drag d = calc::dragPoint(an, sources(), params, line, index, 1.2345, 2.3456, 1e-4);
        return !d.lines.empty() || !d.params.empty();
    }

    // a press on a point moves the point; a press elsewhere moves the view
    void movePoints(double mx, double my, bool lmb) {
        const bool pressed = lmb && !wasPressed;
        wasPressed = lmb;
        if (!lmb) heldLine = -1;
        int line = -1, index = 0;
        if (heldLine < 0 && !uiMouse() && !dragging) {  // the nearest movable point under the mouse
            double best = 10.0 * uiScale;
            for (size_t i = 0; i < items.size(); ++i) {
                const std::vector<ImVec2> at = pointsOf(i);
                for (size_t k = 0; k < at.size(); ++k) {
                    const double d = std::hypot(at[k].x - mx, at[k].y - my);
                    if (d < best && movable(i, k)) { best = d; line = static_cast<int>(i); index = static_cast<int>(k); }
                }
            }
        }
        if (pressed && line >= 0) { heldLine = line; heldIndex = index; focusItem = -1; }
        if (line >= 0 || heldLine >= 0) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if (heldLine < 0 || (mx == lastMx && my == lastMy)) return;
        const double sc = span / fbH();
        const calc::Drag d = calc::dragPoint(an, sources(), params, static_cast<size_t>(heldLine), static_cast<size_t>(heldIndex),
                                             camX.hi + (mx - scExtent.width / 2.0) * sc, camY.hi - (my - fbH() / 2) * sc, sc);
        for (auto& l : d.lines) {
            items[l.first].text = l.second;
            auto a = paramAnim.find(an.lines[l.first].name);
            if (a != paramAnim.end()) a->second.playing = false;
        }
        for (auto& q : d.params) {
            calc::ParamState& ps = params[q.first];
            ps.v = q.second;
            ps.lo = std::min(ps.lo, q.second);
            ps.hi = std::max(ps.hi, q.second);
            paramAnim[q.first].playing = false;
        }
        if (!d.lines.empty() || !d.params.empty()) docDirty = true;
    }

    void update(double dt) {
        int ww, wh;
        glfwGetWindowSize(window, &ww, &wh);
        double cx, cy;
        glfwGetCursorPos(window, &cx, &cy);
        double mx = cx * scExtent.width / std::max(ww, 1), my = cy * scExtent.height / std::max(wh, 1);
        double h = fbH(), sc = span / h;
        bool lmb = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
        movePoints(mx, my, lmb);
        if (!lmb || heldLine >= 0) dragging = false;
        else if (!dragging && !uiMouse()) dragging = true;
        else if (dragging) {
            camX = ddAdd(camX, -(mx - lastMx) * sc);
            camY = ddAdd(camY, (my - lastMy) * sc);
        }
        lastMx = mx; lastMy = my;
        if (scrollAccum != 0) { kickZoom(scrollAccum * std::log(1.25), mx, my); scrollAccum = 0; }
        if (zoomLogRemaining != 0) {
            double step = zoomLogRemaining;
            if (zoomSmooth > 0 && std::fabs(step) > 1e-4) step *= 1.0 - std::exp(-zoomSmooth * dt);
            double before = span;
            zoomAt(zoomAX, zoomAY, std::exp(-step));
            double got = std::log(before / span);
            if (std::fabs(got) < std::fabs(step) * 0.999) zoomLogRemaining = 0; else zoomLogRemaining -= step;
            if (std::fabs(zoomLogRemaining) < 1e-9) zoomLogRemaining = 0;
        }
        bool moving = false;
        if (!uiKeys()) {
            auto down = [&](int k) { return glfwGetKey(window, k) == GLFW_PRESS; };
            bool shift = down(GLFW_KEY_LEFT_SHIFT) || down(GLFW_KEY_RIGHT_SHIFT);
            double sp = span * dt * (shift ? 2.0 : 0.6);
            if (down(GLFW_KEY_W) || down(GLFW_KEY_UP)) { camY = ddAdd(camY, sp); moving = true; }
            if (down(GLFW_KEY_S) || down(GLFW_KEY_DOWN)) { camY = ddAdd(camY, -sp); moving = true; }
            if (down(GLFW_KEY_A) || down(GLFW_KEY_LEFT)) { camX = ddAdd(camX, -sp); moving = true; }
            if (down(GLFW_KEY_D) || down(GLFW_KEY_RIGHT)) { camX = ddAdd(camX, sp); moving = true; }
            int z = ((down(GLFW_KEY_E) || down(GLFW_KEY_EQUAL)) ? 1 : 0) - ((down(GLFW_KEY_Q) || down(GLFW_KEY_MINUS)) ? 1 : 0);
            if (z) { zoomAt(scExtent.width / 2.0, h / 2, std::exp(-z * dt * (shift ? 3.0 : 1.5))); moving = true; }
        }
        animating = moving || zoomLogRemaining != 0;
    }

    // ========================================================================== document ======
    void addItem(const std::string& text = "") {
        Item it;
        it.text = text;
        it.color = kColors[items.size() % 6];
        items.push_back(it);
        activeItem = static_cast<int>(items.size()) - 1;
        docDirty = true;
    }
    void setMode(bool cm) {
        if (cm == complexMode) return;
        complexMode = cm;
        resetView();
        docDirty = true;
        lastEdit = -1;
    }
    // range of the traced parameter: the item's t / theta range, or the visible x range for y = f(x)
    void traceRange(const calc::LineInfo& L, const Item& it, double& lo, double& hi) const {
        if (L.type == calc::LT::Parametric || L.type == calc::LT::Polar) { lo = it.tmin; hi = it.tmax; return; }
        const double half = span * (scExtent.height ? double(scExtent.width) / scExtent.height : 1.5) / 2;
        lo = camX.hi - half;
        hi = camX.hi + half;
    }
    bool traceable(const calc::LineInfo& L) const {
        return L.type == calc::LT::Parametric || L.type == calc::LT::Polar ||
               (!complexMode && (L.type == calc::LT::Curve || (L.type == calc::LT::FuncDef && L.fparams.size() == 1)));
    }

    // advance all running animations; returns true while something moves
    bool stepAnimations(double dt) {
        bool any = false;
        for (auto a = paramAnim.begin(); a != paramAnim.end();) {
            auto p = params.find(a->first);
            if (p == params.end()) { a = paramAnim.erase(a); continue; }
            if (a->second.playing) {
                any = true;
                calc::animStep(a->second, p->second.lo, p->second.hi, dt);
                int line = -1;  // a slider of a definition line (a=2) lives in the line's text
                for (size_t i = 0; i < an.lines.size() && i < items.size(); ++i)
                    if (an.lines[i].type == calc::LT::Const && an.lines[i].literal && an.lines[i].name == a->first) line = static_cast<int>(i);
                if (line < 0) p->second.v = a->second.value;
                else if (focusItem != line) items[line].text = withValue(items[line].text, fmtPlain(a->second.value));  // not while you type in it
                docDirty = true;
            }
            ++a;
        }
        for (size_t i = 0; i < an.lines.size() && i < items.size(); ++i) {
            Item& it = items[i];
            if (!it.trace || !it.visible || !it.traceAnim.playing || !traceable(an.lines[i])) continue;
            double lo, hi;
            traceRange(an.lines[i], it, lo, hi);
            calc::animStep(it.traceAnim, lo, hi, dt);
            okey.ver = -1;  // redraw the overlays
            any = true;
        }
        return any;
    }

    void animControls(calc::Anim& a, double current, double lo, double hi) {
        if (ImGui::Button(a.playing ? "Pause" : "Play")) {
            if (a.playing) a.playing = false;
            else calc::animStart(a, current, lo, hi);
            wake = 3;
        }
        static const char* modes[] = {"Loop", "Ping-pong", "Once"};
        ImGui::SameLine();
        ImGui::SetNextItemWidth(100 * uiScale);
        ImGui::Combo("##mode", &a.mode, modes, 3);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(60 * uiScale);
        float s = static_cast<float>(a.seconds);
        if (ImGui::DragFloat("##sec", &s, 0.1f, 0.5f, 60.0f, "%.1f s")) a.seconds = std::max(0.5f, s);
    }

    void loadExample(const Example& e) {
        paramAnim.clear();
        complexMode = e.complexMode;
        items.clear();
        params.clear();
        for (auto& l : e.lines) addItem(l);
        camX = DD{e.cx, 0}; camY = DD{e.cy, 0};
        span = e.span;
        zoomLogRemaining = 0;
        docDirty = true;
        lastEdit = -1;
    }
    void initDocument() {
        const Example* ex = nullptr;
        if (!opts.example.empty())
            for (auto& e : examples())
                if (e.name.find(opts.example) != std::string::npos) { ex = &e; break; }
        if (!ex && opts.exprs.empty()) ex = &examples()[0];
        if (ex) loadExample(*ex);
        if (!opts.exprs.empty()) {
            items.clear();
            for (auto& s : opts.exprs) addItem(s);
        }
        for (auto& it : items) it.keys = opts.keyPoints;
        if (opts.mode == "real") setMode(false);
        polarGrid = opts.polarGrid; intersect = opts.commonRegion; showCorners = opts.corners; showIntersections = opts.intersections;
        if (opts.mode == "complex") { if (!complexMode) { complexMode = true; resetView(); } }
        if (opts.hasRe) camX = opts.re;
        if (opts.hasIm) camY = opts.im;
        if (opts.hasSpan) span = opts.span;
        if (opts.tier == "f32") forceTier = 0; else if (opts.tier == "f64") forceTier = 1; else if (opts.tier == "dd") forceTier = 2;
        docDirty = true;
        lastEdit = -1;
    }

    calc::GenRequest makeRequest(calc::Tier t) {
        calc::GenRequest rq;
        rq.complexMode = complexMode;
        rq.tier = t;
        rq.an = &an;
        rq.slots = &slots;
        rq.params = &params;
        rq.fieldLine = fieldLine;
        rq.relLines = relLines;
        return rq;
    }

    // an.lines has one entry for each item, then the members of curve families and the common region
    size_t ownerOf(size_t i) const { return i < an.lines.size() && an.lines[i].owner >= 0 ? static_cast<size_t>(an.lines[i].owner) : i; }

    void mergeRegions() {
        merged.clear();
        if (!intersect || complexMode) return;
        std::vector<const calc::LineInfo*> parts;
        std::vector<size_t> at;
        for (size_t i = 0; i < an.lines.size(); ++i) {
            calc::LineInfo one;
            const size_t o = ownerOf(i);
            if (o < items.size() && items[o].visible && calc::intersectRegions({&an.lines[i]}, one)) { parts.push_back(&an.lines[i]); at.push_back(i); }
        }
        calc::LineInfo both;
        if (parts.size() < 2 || !calc::intersectRegions(parts, both)) return;
        both.owner = static_cast<int>(ownerOf(at[0]));
        for (size_t i : at) { an.lines[i].type = calc::LT::Family; merged.insert(static_cast<int>(ownerOf(i))); }
        an.lines.push_back(std::move(both));
    }

    void polarRanges() {
        calc::Env env;
        env.funcs = &an.funcs;
        for (auto& kv : params) env.set(kv.first, kv.second.v);
        std::map<size_t, double> period;  // by item: a family takes the longest one
        for (size_t i = 0; i < an.lines.size(); ++i) {
            const calc::LineInfo& L = an.lines[i];
            const size_t o = ownerOf(i);
            if (L.type != calc::LT::Polar || o >= items.size() || !items[o].autoRange) continue;
            const double t = calc::polarPeriod([&](double th) {
                env.set("theta", th);
                try { return calc::eval(*L.expr, env).real(); } catch (const std::exception&) { return std::nan(""); }
            });
            period[o] = std::max(period[o], t > 0 ? t : 12 * std::acos(-1.0));  // a spiral: six turns
        }
        for (auto& kv : period) { items[kv.first].tmin = 0; items[kv.first].tmax = kv.second; }
    }

    void reanalyze() {
        std::vector<std::string> src;
        for (auto& it : items) src.push_back(it.text);
        an = calc::analyze(src, complexMode, params, 200000);
        ++docVersion;
        slots.clear();
        int k = 0;
        for (auto& kv : params) if (k < 128) slots[kv.first] = k++;
        fieldLine = -1;
        relLines.clear();
        mergeRegions();
        polarRanges();
        for (size_t i = 0; i < an.lines.size(); ++i) {
            const calc::LineInfo& L = an.lines[i];
            if (ownerOf(i) >= items.size() || !items[ownerOf(i)].visible) continue;
            if (complexMode && fieldLine < 0 && (L.type == calc::LT::Field || (L.type == calc::LT::FuncDef && L.fparams.size() == 1)))
                fieldLine = static_cast<int>(i);
            if (!complexMode && L.type == calc::LT::Implicit) relLines.push_back(static_cast<int>(i));
        }
        calc::GenResult g = calc::generate(makeRequest(calc::Tier::F32));
        if (g.error != baseErr || g.glsl != baseGlsl) {
            baseErr = g.error;
            baseGlsl = g.glsl;
            pendingBuild = true;
        }
        supports[0] = true;
        supports[1] = supports[2] = false;
        if (complexMode && hasF64 && g.error.empty()) {
            supports[1] = calc::generate(makeRequest(calc::Tier::F64)).error.empty();
            supports[2] = calc::generate(makeRequest(calc::Tier::DD)).error.empty();
        }
        clampSpan();
        docDirty = false;
        wake = std::max(wake, 3);
    }

    // =========================================================================== compile ======
    bool compileGlsl(const std::string& src, std::vector<uint32_t>& out, std::string& err) {
        shaderc::Compiler comp;
        shaderc::CompileOptions o;
        o.SetTargetEnvironment(shaderc_target_env_vulkan, shaderc_env_version_vulkan_1_0);
        o.SetOptimizationLevel(shaderc_optimization_level_performance);
        auto r = comp.CompileGlslToSpv(src, shaderc_fragment_shader, "expression.frag", o);
        if (r.GetCompilationStatus() != shaderc_compilation_status_success) { err = r.GetErrorMessage(); return false; }
        out.assign(r.cbegin(), r.cend());
        return true;
    }
    VkShaderModule makeModule(const std::vector<uint32_t>& code) {
        VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        ci.codeSize = code.size() * 4;
        ci.pCode = code.data();
        VkShaderModule m;
        VK_CHECK(vkCreateShaderModule(device, &ci, nullptr, &m));
        return m;
    }
    bool buildVariant(int t) {
        Variant& v = var[t];
        v.tried = true;
        calc::GenResult g = calc::generate(makeRequest(static_cast<calc::Tier>(t)));
        if (!g.error.empty()) { v.err = g.error; v.ok = false; return false; }
        std::vector<uint32_t> spv;
        std::string err;
        if (!compileGlsl(g.glsl, spv, err)) { v.err = err; v.ok = false; compileLog = err; return false; }
        VkShaderModule frag = makeModule(spv);
        VkPipeline p = makePipeline(frag);
        vkDestroyShaderModule(device, frag, nullptr);
        vkDeviceWaitIdle(device);
        if (v.pipe) vkDestroyPipeline(device, v.pipe, nullptr);
        v.pipe = p;
        v.ok = true;
        v.err.clear();
        v.glsl = g.glsl;
        if (t == 0) compileLog.clear();
        return true;
    }
    void maybeBuild(double now) {
        if (!pendingBuild || now - lastEdit < 0.30) return;
        pendingBuild = false;
        vkDeviceWaitIdle(device);
        for (int t = 1; t < 3; ++t) {
            if (var[t].pipe) vkDestroyPipeline(device, var[t].pipe, nullptr);
            var[t] = Variant{};
        }
        if (baseErr.empty()) buildVariant(0);
        wake = std::max(wake, 3);
    }
    int desiredTier() const {
        if (forceTier >= 0) return forceTier;
        if (!complexMode || !hasF64) return 0;
        double scale = span / fbH();
        if (scale > 4e-6 * centerMag()) return 0;
        if (scale > 2e-14) return 1;
        return 2;
    }
    int pickTier() {
        int d = desiredTier();
        for (int t = d; t >= 0; --t) {
            if (t > 0 && !supports[t]) continue;
            if (t > 0 && !var[t].tried) { buildVariant(t); wake = std::max(wake, 2); }
            if (var[t].ok) { tierLimited = t != d; return t; }
        }
        tierLimited = d != 0;
        return 0;
    }

    // ============================================================================ imgui =======
    void initImGui() {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        ImGui::StyleColorsLight();
        ImGuiStyle& st = ImGui::GetStyle();
        st.WindowRounding = 0; st.FrameRounding = 4; st.WindowBorderSize = 0; st.GrabRounding = 4;
        st.ItemSpacing = ImVec2(8, 6); st.FramePadding = ImVec2(8, 4);
        ImVec4* col = st.Colors;
        col[ImGuiCol_WindowBg] = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
        col[ImGuiCol_Text] = ImVec4(0.13f, 0.14f, 0.16f, 1.0f);
        col[ImGuiCol_FrameBg] = ImVec4(0.95f, 0.96f, 0.97f, 1.0f);
        col[ImGuiCol_Button] = ImVec4(0.90f, 0.93f, 0.98f, 1.0f);
        col[ImGuiCol_ButtonHovered] = ImVec4(0.80f, 0.87f, 0.97f, 1.0f);
        col[ImGuiCol_Separator] = ImVec4(0.88f, 0.89f, 0.91f, 1.0f);
        col[ImGuiCol_CheckMark] = ImVec4(0.18f, 0.44f, 0.72f, 1.0f);
        col[ImGuiCol_SliderGrab] = ImVec4(0.18f, 0.44f, 0.72f, 1.0f);
        float xs = 1, ys = 1;
        glfwGetWindowContentScale(window, &xs, &ys);
        uiScale = std::max(xs, 1.0f);
        st.ScaleAllSizes(uiScale);
        static ImVector<ImWchar> ranges;
        ImFontGlyphRangesBuilder b;
        b.AddRanges(io.Fonts->GetGlyphRangesDefault());
        static const ImWchar extra[] = {0x0370, 0x03FF, 0x2190, 0x22FF, 0};
        b.AddRanges(extra);
        b.BuildRanges(&ranges);
        auto load = [&](const std::filesystem::path& p, float px) -> ImFont* {
            std::error_code ec;
            if (!std::filesystem::exists(p, ec)) return nullptr;
            return io.Fonts->AddFontFromFileTTF(p.string().c_str(), px, nullptr, ranges.Data);
        };
        // Bundled fonts (fonts/ next to the executable): Lato for the interface, STIX Two for typeset math.
        const std::filesystem::path dir = exeDir() / "fonts";
        ImFont* ui = load(dir / "Lato-Regular.ttf", 16.0f * uiScale);
        ImFont* up = load(dir / "STIXTwoText-Regular.ttf", 19.0f * uiScale);
        ImFont* it = load(dir / "STIXTwoText-Italic.ttf", 19.0f * uiScale);
        if (ui && up && it) {
            // Big operators (sum, product) are drawn from the font itself: a separate, larger face with just Sigma and Pi.
            static const ImWchar opRange[] = {0x03A0, 0x03A0, 0x03A3, 0x03A3, 0};
            const std::filesystem::path opPath = dir / "STIXTwoText-Regular.ttf";
            typeset::fontOp = io.Fonts->AddFontFromFileTTF(opPath.string().c_str(), 34.0f * uiScale, nullptr, opRange);
            static const ImWchar opSymRange[] = {0x222B, 0x222B, 0};  // integral sign: in Lato, not in STIX Two Text
            const std::filesystem::path symPath = dir / "Lato-Regular.ttf";
            typeset::fontOpSym = io.Fonts->AddFontFromFileTTF(symPath.string().c_str(), 44.0f * uiScale, nullptr, opSymRange);
            const std::filesystem::path mathPath = findMathFont(dir);
            if (!mathPath.empty()) {  // Latin Modern Math: the third face; symbols STIX and Lato do not have (see CLAUDE.md)
                static const ImWchar mathRange[] = {0x2190, 0x22FF, 0x27E8, 0x27E9, 0x2A00, 0x2AFF, 0};
                static const ImWchar mathOpRange[] = {0x220F, 0x220F, 0x2211, 0x2211, 0x222B, 0x2233, 0x2A0C, 0x2A0C, 0};
                typeset::fontMath = io.Fonts->AddFontFromFileTTF(mathPath.string().c_str(), 19.0f * uiScale, nullptr, mathRange);
                typeset::fontOpMath = io.Fonts->AddFontFromFileTTF(mathPath.string().c_str(), 44.0f * uiScale, nullptr, mathOpRange);
            }
            typeset::fontUp = up;
            typeset::fontIt = it;
            typeset::fontSym = ui;
            typeset::greekFont = true;
        } else {  // fall back to a system font with Greek letters
            const char* fonts[] = {"C:\\Windows\\Fonts\\segoeui.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
                                   "/System/Library/Fonts/Supplemental/Arial Unicode.ttf"};
            for (const char* f : fonts)
                if (!ui && (ui = load(f, 16.0f * uiScale))) typeset::greekFont = true;
        }
        if (ui) io.FontDefault = ui;
        else io.FontGlobalScale = uiScale;

        ImGui_ImplGlfw_InitForVulkan(window, true);
        VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 16};
        VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dp.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
        dp.maxSets = 16; dp.poolSizeCount = 1; dp.pPoolSizes = &ps;
        VK_CHECK(vkCreateDescriptorPool(device, &dp, nullptr, &imguiPool));
        ImGui_ImplVulkan_InitInfo ii{};
        ii.Instance = instance; ii.PhysicalDevice = phys; ii.Device = device;
        ii.QueueFamily = queueFamily; ii.Queue = queue; ii.DescriptorPool = imguiPool;
        ii.RenderPass = renderPass; ii.Subpass = 0; ii.MinImageCount = 2;
        ii.ImageCount = static_cast<uint32_t>(scImages.size());
        ii.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
        ImGui_ImplVulkan_Init(&ii);
        imguiReady = true;
    }

    double gridStep() const {
        double scale = span / fbH();
        double target = 130.0 * scale, mag = std::pow(10.0, std::floor(std::log10(target))), n = target / mag;
        return (n < 1.5 ? 1 : n < 3.5 ? 2 : n < 7.5 ? 5 : 10) * mag;
    }

    void snippetMenu() {
        static const char* sn[][2] = {{"fraction", "\\frac{a}{b}"}, {"square root", "\\sqrt{x}"}, {"power", "x^{2}"},
            {"system of equations", "\\begin{system}x^{2}+y^{2}=25\\\\y=x+1\\end{system}"},
            {"differential system", "\\begin{system}x'=y\\\\y'=-\\sin(x)-\\frac{y}{4}\\end{system}"},
            {"linear program", "\\begin{system}x+y\\le 4\\\\x\\le 3\\\\x\\ge 0\\\\y\\ge 0\\\\\\operatorname{maximize}(3x+2y)\\end{system}"},
            {"solve", "\\operatorname{solve}(x^{2}=2,x)"}, {"root in an interval", "\\operatorname{root}(x^{2}-2,0,2)"}, {"argmin", "\\operatorname{argmin}((x-1)^{2},0,3)"}, {"slope field", "y'=x-y"}, {"double integral", "\\iint_{x^{2}+y^{2}<1}x^{2}\\,dA"}, {"contour integral", "\\oint_{|z|=1}\\frac{1}{z}\\,dz"},
            {"divergence", "\\nabla\\cdot(x^{2},y^{2})"},
            {"Taylor series", "y=\\operatorname{taylor}(\\sin x,0,n)"}, {"Fourier series", "y=\\operatorname{fourier}(x,\\pi,n)"},
            {"error function", "y=\\operatorname{erf}(x)"}, {"Bessel J", "y=\\operatorname{besselj}(0,x)"}, {"Lambert W", "y=\\operatorname{lambertw}(x)"},
            {"level curves", "\\operatorname{levels}(x^{2}-y^{2})"}, {"gradient", "\\operatorname{gradient}(x^{2}+y^{2})"},
            {"sum (to infinity)", "\\sum_{n=1}^{\\infty}\\frac{1}{n^2}"}, {"product (to infinity)", "\\prod_{n=1}^{\\infty}\\left(1-\\frac{1}{n^2}\\right)"},
            {"iterate", "\\operatorname{iter}_{w=z}^{20}\\left(w^2+1\\right)"}, {"escape count", "\\operatorname{esc}_{w=0}^{200}\\left(w^2+z\\right)"},
            {"absolute value", "\\left|x\\right|"}, {"pi", "\\pi"}, {"infinity", "\\infty"}, {"Gamma", "\\Gamma(x)"}, {"zeta", "\\zeta(x)"},
            {"conjugate", "\\overline{z}"}, {"Re / Im", "\\operatorname{Re}(z)"}, {"sine", "\\sin(x)"}, {"natural log", "\\ln(x)"}};
        for (auto& s : sn)
            if (ImGui::Selectable(s[0]) && activeItem >= 0 && activeItem < static_cast<int>(items.size())) {
                Item& it = items[activeItem];
                if (it.text != it.docLatex) { it.doc.setLatex(it.text); }
                it.doc.insertLatex(s[1]);
                it.text = it.docLatex = it.doc.latex();
                focusItem = activeItem;
                docDirty = true;
                lastEdit = glfwGetTime();
            }
    }

    // The styled math box: shows the expression as typeset math and edits it structurally (like Desmos).
    // Returns true when the expression changed. `clicked` is set when the box itself was clicked.
    bool mathEditor(int i, Item& it, float width, bool& clicked, bool& enter) {
        ImGuiIO& io = ImGui::GetIO();
        const float ui = uiScale, fs = 17.0f * ui;
        if (it.text != it.docLatex) { it.doc.setLatex(it.text); it.docLatex = it.text; }
        mathview::Size sz = mathview::measure(it.doc, fs);
        const float h = std::max(40.0f * ui, sz.asc + sz.desc + 20.0f * ui);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##ed", ImVec2(width, h));
        const bool focusedBefore = focusItem == i;
        float ox = p.x + 10 * ui - it.scrollX, oy = p.y + (h - (sz.asc + sz.desc)) / 2 + sz.asc;
        bool changed = false;

        if (ImGui::IsItemActivated()) {
            clicked = true;
            focusItem = activeItem = i;
            mathedit::Caret c;
            if (mathview::hit(it.doc, ox, oy, fs, io.MousePos, c)) { it.doc.c = c; dragAnchor = c; }
        } else if (ImGui::IsItemActive() && ImGui::IsMouseDragging(0, 0.0f)) {  // drag to select inside one sequence
            mathedit::Caret c;
            if (mathview::hit(it.doc, ox, oy, fs, io.MousePos, c) && c.path == dragAnchor.path) {
                it.doc.c.path = c.path;
                it.doc.c.idx = c.idx;
                it.doc.c.sel = c.idx != dragAnchor.idx ? dragAnchor.idx : -1;
            }
        }
        mathBoxActive = mathBoxActive || ImGui::IsItemActive();
        const bool focused = focusItem == i;

        if (focused) {
            ImGui::SetNextFrameWantCaptureKeyboard(true);
            mathedit::Doc& d = it.doc;
            std::string typed;
            for (int n = 0; n < io.InputQueueCharacters.Size; ++n) {
                unsigned int ch = io.InputQueueCharacters[n];
                if (ch < 32 || ch == 127) continue;
                char u[5] = {0};
                if (ch < 0x80) u[0] = char(ch);
                else if (ch < 0x800) { u[0] = char(0xC0 | (ch >> 6)); u[1] = char(0x80 | (ch & 0x3F)); }
                else { u[0] = char(0xE0 | (ch >> 12)); u[1] = char(0x80 | ((ch >> 6) & 0x3F)); u[2] = char(0x80 | (ch & 0x3F)); }
                typed += u;
            }
            io.InputQueueCharacters.resize(0);
            if (!typed.empty()) d.typeText(typed);
            const bool shift = io.KeyShift, ctrl = io.KeyCtrl;
            if (ImGui::IsKeyPressed(ImGuiKey_Backspace)) d.backspace();
            if (ImGui::IsKeyPressed(ImGuiKey_Delete)) d.del();
            if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) d.left(shift);
            if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) d.right(shift);
            if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) d.up();
            if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) d.down();
            if (ImGui::IsKeyPressed(ImGuiKey_Home)) d.home();
            if (ImGui::IsKeyPressed(ImGuiKey_End)) d.end();
            if (ImGui::IsKeyPressed(ImGuiKey_Tab)) d.tab();
            if (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) { if (!d.newRow()) enter = true; }  // a new row in a system
            if (ImGui::IsKeyPressed(ImGuiKey_Escape)) focusItem = -1;
            if (ctrl && ImGui::IsKeyPressed(ImGuiKey_A, false)) d.selectAll();
            if (ctrl && (ImGui::IsKeyPressed(ImGuiKey_C, false) || ImGui::IsKeyPressed(ImGuiKey_X, false))) {
                std::string sel = d.selectedLatex();
                ImGui::SetClipboardText((sel.empty() ? d.latex() : sel).c_str());
                if (ImGui::IsKeyPressed(ImGuiKey_X, false) && !sel.empty()) d.backspace();
            }
            if (ctrl && ImGui::IsKeyPressed(ImGuiKey_V, false)) {
                const char* clip = ImGui::GetClipboardText();
                if (clip) d.insertLatex(clip);
            }
            std::string now = d.latex();
            if (now != it.text) { it.text = it.docLatex = now; changed = true; }
        }

        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImU32 border = focused ? IM_COL32(45, 112, 183, 255) : IM_COL32(215, 218, 224, 255);
        dl->AddRectFilled(p, ImVec2(p.x + width, p.y + h), focused ? IM_COL32(255, 255, 255, 255) : IM_COL32(246, 247, 249, 255), 6.0f);
        dl->AddRect(p, ImVec2(p.x + width, p.y + h), border, 6.0f, 0, focused ? 2.0f : 1.0f);
        dl->PushClipRect(ImVec2(p.x + 3, p.y + 2), ImVec2(p.x + width - 3, p.y + h - 2), true);
        float caretX = -1;
        mathview::draw(dl, it.doc, ox, oy, fs, ImGui::GetColorU32(ImGuiCol_Text), focused, &caretX);
        if (!focused && sz.asc + sz.desc < 1 && it.doc.empty())
            dl->AddText(ImVec2(p.x + 10 * ui, p.y + h / 2 - 8 * ui), IM_COL32(160, 165, 175, 255), "type an expression...");
        dl->PopClipRect();
        // keep the caret visible
        if (focused && caretX >= 0) {
            float rel = caretX - p.x, old = it.scrollX;
            if (sz.w + 24 * ui <= width) it.scrollX = 0;
            else if (rel > width - 30 * ui) it.scrollX += rel - (width - 30 * ui);
            else if (rel < 16 * ui) it.scrollX = std::max(0.0f, it.scrollX - (16 * ui - rel));
            if (it.scrollX != old) wake = std::max(wake, 2);
        }
        (void)focusedBefore;
        return changed;
    }

    std::vector<std::array<double, 2>> functionTable(const calc::LineInfo& L, const Item& it, calc::Env env) const {
        std::vector<std::array<double, 2>> rows;
        const std::string var = L.type == calc::LT::Curve ? "x" : L.fparams[0];
        for (int k = 0; k < 11; ++k) {
            const double x = it.tableStart + k * it.tableStep;
            env.set(var, x);
            double y = std::nan("");
            try {
                const calc::cd v = calc::eval(*L.expr, env);
                if (std::fabs(v.imag()) <= 1e-9 * (1 + std::fabs(v.real()))) y = v.real();
            } catch (const std::exception&) {}
            rows.push_back({x, y});
        }
        return rows;
    }

    void showFunctionTable(Item& it, const calc::LineInfo& L) {
        ImGui::SetNextItemWidth(70 * uiScale); if (ImGui::InputDouble("start", &it.tableStart, 0, 0, "%.6g")) okey.ver = -1;
        ImGui::SameLine(); ImGui::SetNextItemWidth(70 * uiScale); if (ImGui::InputDouble("step", &it.tableStep, 0, 0, "%.6g")) okey.ver = -1;
        calc::Env env;
        env.funcs = &an.funcs;
        env.maxTerms = maxTerms;
        for (auto& kv : params) env.set(kv.first, kv.second.v);
        if (ImGui::BeginTable("##fn", 2, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn("x"); ImGui::TableSetupColumn("y");
            ImGui::TableHeadersRow();
            for (auto& r : functionTable(L, it, env)) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::Text("%.6g", r[0]);
                ImGui::TableNextColumn(); if (std::isfinite(r[1])) ImGui::Text("%.10g", r[1]); else ImGui::TextUnformatted("undefined");
            }
            ImGui::EndTable();
        }
    }

    // points from lists: lines between them, a value table and regression
    void pointTools(int i, Item& it, const calc::LineInfo& L) {
        if (ImGui::Checkbox("Connect", &it.connect)) okey.ver = -1;
        ImGui::SameLine(); ImGui::Checkbox("Table", &it.table);
        ImGui::SameLine(); ImGui::SetNextItemWidth(120 * uiScale);
        static const char* kinds[] = {"No fit", "Linear", "Quadratic", "Cubic", "Exponential"};
        if (ImGui::Combo("##fit", &it.fit, kinds, 5)) okey.ver = -1;
        std::string addLine;
        if (it.fit) {
            const calc::Fit f = calc::fitCurve(L.points, static_cast<calc::FitKind>(it.fit - 1));
            if (!f.ok) ImGui::TextColored(ImVec4(0.8f, 0.1f, 0.1f, 1), "%s", f.error.c_str());
            else {
                ImGui::TextWrapped("%s", f.latex.c_str());
                ImGui::Text("R^2 = %.6f", f.r2);
                ImGui::SameLine();
                if (ImGui::SmallButton("Add as line")) addLine = f.latex;
            }
        }
        std::vector<std::array<double, 2>> rows;
        const bool editable = L.ast && calc::literalTable(*L.ast, rows);
        if (!editable) rows = L.points;
        if (it.table && ImGui::BeginTable("##pts", 2, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn("x"); ImGui::TableSetupColumn("y");
            ImGui::TableHeadersRow();
            bool changed = false;
            for (size_t r = 0; r < rows.size() && r < 100; ++r) {
                ImGui::TableNextRow();
                for (int k = 0; k < 2; ++k) {
                    ImGui::TableNextColumn();
                    if (!editable) { ImGui::Text("%.6g", rows[r][k]); continue; }
                    ImGui::PushID(static_cast<int>(r * 2 + k));
                    ImGui::SetNextItemWidth(-1);
                    changed |= ImGui::InputDouble("##c", &rows[r][k], 0, 0, "%.10g");
                    ImGui::PopID();
                }
            }
            ImGui::EndTable();
            if (editable && ImGui::SmallButton("+ row")) { rows.push_back({rows.empty() ? 0 : rows.back()[0] + 1, 0}); changed = true; }
            if (editable && rows.size() > 1) { ImGui::SameLine(); if (ImGui::SmallButton("- row")) { rows.pop_back(); changed = true; } }
            if (changed) { it.text = calc::tableLatex(rows); docDirty = true; lastEdit = glfwGetTime(); }
        }
        if (!addLine.empty()) newLine = {i + 1, addLine};  // inserted after the loop over the items
    }

    calc::Env valueEnv() const {
        calc::Env env;
        env.complexMode = complexMode;
        env.funcs = &an.funcs;
        env.maxTerms = maxTerms;
        for (auto& kv : params) env.set(kv.first, kv.second.v);
        return env;
    }

    // "= value" with a choice of the number format. Only the formats that work for this line are in the list.
    void valueRow(Item& it, const calc::LineInfo& L) {
        static const char* names[] = {"Decimal", "Fraction", "Scientific", "32 digits"};
        // only the chosen format on each change; the others only while the list is open (an animation changes the document often)
        auto format = [&](int k) { return calc::formatValue(an, L.expr, L.value, static_cast<calc::NumFormat>(k), complexMode, valueEnv()); };
        if (it.formatVersion != docVersion) {
            it.formatVersion = docVersion;
            it.formats[it.numFormat] = format(it.numFormat);
        }
        const bool have = it.formats[it.numFormat].ok;
        const calc::Formatted& f = it.formats[have ? it.numFormat : 0];
        const std::string text = f.ok ? f.text : calc::fmtValue(L.value, complexMode);
        ImGui::TextColored(ImVec4(0.15f, 0.15f, 0.15f, 1), "%s %s", f.exact ? "=" : "\xe2\x89\x88", text.c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton("Copy##v")) ImGui::SetClipboardText(text.c_str());
        ImGui::SetNextItemWidth(110 * uiScale);
        if (ImGui::BeginCombo("##format", names[have ? it.numFormat : 0])) {
            for (int k = 0; k < 4; ++k) {
                const calc::Formatted other = format(k);
                if (other.ok && ImGui::Selectable(names[k], k == it.numFormat)) {
                    it.numFormat = k;
                    it.formats[k] = other;
                }
            }
            ImGui::EndCombo();
        }
    }

    void seriesPanel(Item& it, const calc::LineInfo& L) {
        if (ImGui::Checkbox("Series tools", &it.series)) okey.ver = -1;
        if (!it.series) return;
        const calc::NodeP sum = calc::findSeries(L.expr);
        ImGui::SetNextItemWidth(110 * uiScale);
        if (ImGui::SliderInt("terms", &it.seriesTerms, 1, 200)) okey.ver = -1;
        const bool hasX = calc::dependsOn(*sum->a[2], "x");
        if (hasX) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(80 * uiScale);
            ImGui::InputDouble("at x", &it.seriesX, 0, 0, "%.6g");
        }
        const std::string key = std::to_string(docVersion) + " " + std::to_string(it.seriesTerms) + " " + calc::fmtExact(it.seriesX);
        if (key != it.seriesKey) {
            it.seriesKey = key;
            calc::Env env = valueEnv();
            env.set("x", it.seriesX);
            it.report = calc::analyzeSeries(*sum, env, it.seriesTerms);
        }
        const calc::SeriesReport& r = it.report;
        if (!r.ok) { ImGui::TextDisabled("no series tools for these limits"); return; }
        std::vector<float> values;
        for (const calc::cd& v : r.partial) values.push_back(static_cast<float>(v.real()));
        ImGui::Text("partial sum = %s", calc::fmtValue(r.partial.back(), complexMode).c_str());
        ImGui::PlotLines("##partial", values.data(), static_cast<int>(values.size()), 0, nullptr, FLT_MAX, FLT_MAX,
                         ImVec2(ImGui::GetContentRegionAvail().x, 60 * uiScale));
        auto limit = [](double v) {
            char b[32];
            if (std::isnan(v)) return std::string("no limit found");
            if (std::isinf(v)) return std::string("infinity");
            std::snprintf(b, sizeof b, "%.6g", v);
            return std::string(b);
        };
        ImGui::Text("ratio test: %s", limit(r.ratio).c_str());
        ImGui::Text("root test: %s", limit(r.root).c_str());
        ImGui::Text("%s %s", hasX ? "at this x the series" : "the series", r.verdict.c_str());
        if (r.power) ImGui::Text("center %.6g, radius of convergence %s", r.center, limit(r.radius).c_str());
        ImGui::TextDisabled("numerical estimates, not a proof");
    }

    // A box for an exact number. The new value applies on Enter or when the box loses focus, not at each key.
    bool exactInput(const char* id, double current, double& out) {
        double v = current;
        ImGui::SetNextItemWidth(90 * uiScale);
        ImGui::InputDouble(id, &v, 0, 0, "%.15g");
        if (ImGui::IsItemActivated()) typedValue = current;
        if (ImGui::IsItemEdited()) typedValue = v;
        if (!ImGui::IsItemDeactivatedAfterEdit() || !std::isfinite(typedValue)) return false;
        out = typedValue;
        return true;
    }

    void buildSidebar() {
        if (!showSidebar) return;
        ImGuiIO& io = ImGui::GetIO();
        const float ui = uiScale;
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImVec2(430 * ui, io.DisplaySize.y - 52 * ui));
        ImGui::Begin("##side", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNav);  // NoNav: Tab belongs to the math editor
        if (ImGui::RadioButton("Real", !complexMode)) setMode(false);
        ImGui::SameLine();
        if (ImGui::RadioButton("Complex", complexMode)) setMode(true);
        ImGui::SameLine();
        if (ImGui::Button("Examples")) ImGui::OpenPopup("ex");
        ImGui::SameLine();
        if (ImGui::Button("Insert")) ImGui::OpenPopup("ins");
        ImGui::SameLine();
        if (ImGui::Button("+ Add")) { addItem(); focusItem = static_cast<int>(items.size()) - 1; }
        if (ImGui::BeginPopup("ex")) {
            std::string group;
            for (auto& e : examples()) {
                if (e.group != group) { group = e.group; ImGui::SeparatorText(group.c_str()); }
                if (ImGui::Selectable(e.name.c_str())) loadExample(e);
            }
            ImGui::EndPopup();
        }
        if (ImGui::BeginPopup("ins")) { snippetMenu(); ImGui::EndPopup(); }
        ImGui::SetNextItemWidth(90 * ui);
        if (ImGui::DragInt("Max terms", &maxTerms, 10, 10, 1000000)) { docDirty = true; okey.ver = -1; }
        ImGui::SameLine(); ImGui::Checkbox("Grid", &showGrid);
        ImGui::SameLine(); ImGui::Checkbox("Axes", &showAxes);
        ImGui::SameLine(); ImGui::Checkbox("LaTeX", &showSource);
        if (!complexMode) {
            if (ImGui::Checkbox("Polar grid", &polarGrid)) wake = 3;
            ImGui::SameLine(); if (ImGui::Checkbox("Common region", &intersect)) docDirty = true;
            ImGui::SameLine(); if (ImGui::Checkbox("Corners", &showCorners)) okey.ver = -1;
            if (ImGui::Checkbox("Intersections", &showIntersections)) okey.ver = -1;
            ImGui::SameLine();
            if (ImGui::Button("+ Table")) {
                addItem(calc::tableLatex({{1, 1}, {2, 4}, {3, 9}}));
                items.back().table = true;
            }
            ImGui::SameLine(); ImGui::Checkbox("Mouse trace", &mouseTrace);
        }
        ImGui::Separator();

        int erase = -1, enterFrom = -1;
        bool clickedAny = false;
        mathBoxActive = false;
        for (size_t i = 0; i < items.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            Item& it = items[i];
            const calc::LineInfo* L = i < an.lines.size() ? &an.lines[i] : nullptr;
            ImGui::ColorEdit3("##col", &it.color.x, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
            ImGui::SameLine();
            if (ImGui::Checkbox("##vis", &it.visible)) docDirty = true;
            ImGui::SameLine();
            bool clicked = false, enter = false;
            if (mathEditor(static_cast<int>(i), it, ImGui::GetContentRegionAvail().x - 40 * ui, clickedAny, enter)) {
                docDirty = true;
                lastEdit = glfwGetTime();
            }
            (void)clicked;
            if (enter) enterFrom = static_cast<int>(i);
            ImGui::SameLine();
            if (ImGui::Button("x")) erase = static_cast<int>(i);
            if (showSource) {
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                if (ImGui::InputText("##src", &it.text)) { docDirty = true; lastEdit = glfwGetTime(); }
            }
            if (L) {
                if (L->type == calc::LT::Error) { if (focusItem != static_cast<int>(i)) ImGui::TextColored(ImVec4(0.8f, 0.1f, 0.1f, 1), "%s", L->error.c_str()); }
                else if (!L->error.empty()) ImGui::TextColored(ImVec4(0.8f, 0.1f, 0.1f, 1), "%s", L->error.c_str());
                const bool showVal = L->hasValue && (L->type == calc::LT::Value || (L->type == calc::LT::Const && !L->literal));
                if (showVal) {
                    if (L->boolean) ImGui::TextColored(ImVec4(0.15f, 0.15f, 0.15f, 1), "= %s", calc::fmtBool(L->value).c_str());
                    else valueRow(it, *L);
                    if (L->truncated) { ImGui::SameLine(); ImGui::TextColored(ImVec4(0.8f, 0.5f, 0.0f, 1), "(not converged - raise Max terms)"); }
                }
                if (L->type == calc::LT::System && solutions.count(i)) {
                    ImGui::TextUnformatted(solutions[i].c_str());
                    if (ImGui::SmallButton("Copy")) ImGui::SetClipboardText(solutions[i].c_str());
                    if (L->system && !L->system->steps.empty() && ImGui::TreeNode("Gauss steps")) {
                        for (auto& step : L->system->steps) ImGui::TextUnformatted(step.c_str());
                        ImGui::TreePop();
                    }
                    if (!complexMode && L->system && !L->system->linear && !L->system->differential && L->name.empty()) solutionCount(it, *L);
                }
                if ((L->type == calc::LT::Value || L->type == calc::LT::Curve || L->type == calc::LT::FuncDef) && calc::findSeries(L->expr))
                    seriesPanel(it, *L);
                if (L->type == calc::LT::Value && !complexMode && L->expr && L->expr->k == calc::K::Int && ImGui::Checkbox("Shade area", &it.shade)) okey.ver = -1;
                if (L->type == calc::LT::System && L->system && L->system->differential && ImGui::Checkbox("Phase portrait", &it.portrait)) okey.ver = -1;
                if (merged.count(static_cast<int>(i))) ImGui::TextDisabled("part of the common region");
                else if (L->type == calc::LT::Family) ImGui::TextDisabled("%d curves", L->familySize);
                if (L->type == calc::LT::Point && L->listPoints) pointTools(static_cast<int>(i), it, *L);
                const bool function = !complexMode && (L->type == calc::LT::Curve || (L->type == calc::LT::FuncDef && L->fparams.size() == 1));
                if (function) {
                    if (ImGui::Checkbox("Table", &it.table)) okey.ver = -1;
                    ImGui::SameLine();
                    if (ImGui::Checkbox("Key points", &it.keys)) okey.ver = -1;
                    if (it.table) showFunctionTable(it, *L);
                }
                if (L->type == calc::LT::List && L->hasValue)
                    ImGui::TextWrapped("= %s", calc::fmtList(L->list, complexMode, 8, L->boolean).c_str());
                if (L->type == calc::LT::Const && L->literal) {
                    calc::ParamState& ps = params[L->name];
                    float v = static_cast<float>(ps.v.real()), lo = static_cast<float>(ps.lo), hi = static_cast<float>(ps.hi);
                    double typed;
                    if (exactInput("##val", ps.v.real(), typed)) {
                        it.text = withValue(it.text, calc::fmtExact(typed));  // the analysis widens the range if necessary
                        docDirty = true;
                        auto a = paramAnim.find(L->name);
                        if (a != paramAnim.end()) a->second.value = typed;
                    }
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 120 * ui);
                    if (ImGui::SliderFloat("##sl", &v, lo, hi)) {
                        it.text = withValue(it.text, fmtPlain(v));
                        docDirty = true;
                        auto a = paramAnim.find(L->name);
                        if (a != paramAnim.end()) a->second.value = v;
                    }
                    ImGui::SameLine(); ImGui::SetNextItemWidth(48 * ui);
                    float l2 = lo; if (ImGui::InputFloat("##lo", &l2, 0, 0, "%.4g")) ps.lo = l2;
                    ImGui::SameLine(); ImGui::SetNextItemWidth(48 * ui);
                    float h2 = hi; if (ImGui::InputFloat("##hi", &h2, 0, 0, "%.4g")) ps.hi = h2;
                    animControls(paramAnim[L->name], ps.v.real(), ps.lo, ps.hi);
                }
                bool fieldLike = complexMode && (L->type == calc::LT::Field || (L->type == calc::LT::FuncDef && L->fparams.size() == 1));
                if (fieldLike) {
                    static const char* cs[] = {"Domain coloring", "Phase only", "Modulus", "Real part", "Imag part", "Conformal grid"};
                    static const char* rs[] = {"Cyclic palette", "Heat map + contours"};
                    static const char* ps[] = {"Rainbow", "Ocean", "Fire", "Grayscale"};
                    ImGui::SetNextItemWidth(150 * ui);
                    if (L->realField) { ImGui::Combo("##st", &it.style, rs, 2); ImGui::SameLine(); ImGui::SetNextItemWidth(90 * ui); ImGui::Combo("##pal", &it.palette, ps, 4);
                                        ImGui::SameLine(); ImGui::SetNextItemWidth(70 * ui); ImGui::SliderFloat("##fq", &it.freq, 0.002f, 0.3f, "scale", ImGuiSliderFlags_Logarithmic);
                                        ImGui::SameLine(); ImGui::SetNextItemWidth(60 * ui); ImGui::SliderFloat("##sh", &it.shift, 0, 1, "hue"); }
                    else { ImGui::Combo("##st", &it.style, cs, 6); ImGui::SameLine(); ImGui::SetNextItemWidth(70 * ui); ImGui::SliderFloat("##sh", &it.shift, 0, 1, "hue"); }
                }
                if (L->type == calc::LT::Parametric || L->type == calc::LT::Polar) {
                    const char* from = L->type == calc::LT::Polar ? "theta from" : "t from";
                    ImGui::SetNextItemWidth(80 * ui); if (ImGui::InputDouble(from, &it.tmin, 0, 0, "%.4g")) { docDirty = true; it.autoRange = false; }
                    ImGui::SameLine(); ImGui::SetNextItemWidth(80 * ui); if (ImGui::InputDouble("to", &it.tmax, 0, 0, "%.4g")) { docDirty = true; it.autoRange = false; }
                    if (L->type == calc::LT::Polar) { ImGui::SameLine(); if (ImGui::Checkbox("Auto", &it.autoRange)) docDirty = true; }
                }
                if (L->type == calc::LT::Flow || L->type == calc::LT::Levels || L->type == calc::LT::System || L->type == calc::LT::Family || L->type == calc::LT::Curve || L->type == calc::LT::Implicit || L->type == calc::LT::Parametric || L->type == calc::LT::Polar ||
                    (L->type == calc::LT::FuncDef && !complexMode && L->fparams.size() == 1)) {
                    ImGui::SetNextItemWidth(90 * ui);
                    ImGui::SliderFloat("##th", &it.thick, 1.0f, 8.0f, "width %.1f");
                }
                if (traceable(*L)) {
                    ImGui::SameLine();
                    if (ImGui::Checkbox("Point", &it.trace)) {
                        okey.ver = -1;
                        it.traceAnim.playing = false;
                        if (L->type == calc::LT::Curve || L->type == calc::LT::FuncDef) it.traceAnim.value = camX.hi;
                        else it.traceAnim.value = it.tmin;
                    }
                    if (it.trace) {
                        double lo, hi;
                        traceRange(*L, it, lo, hi);
                        const char* fmt = L->type == calc::LT::Polar ? "theta = %.3f" : L->type == calc::LT::Parametric ? "t = %.3f" : "x = %.3f";
                        float u = static_cast<float>(it.traceAnim.value);
                        double typed;
                        if (exactInput("##uval", it.traceAnim.value, typed)) { it.traceAnim.value = typed; it.traceAnim.playing = false; okey.ver = -1; }
                        ImGui::SameLine();
                        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                        if (ImGui::SliderFloat("##u", &u, static_cast<float>(lo), static_cast<float>(hi), fmt)) { it.traceAnim.value = u; okey.ver = -1; }
                        animControls(it.traceAnim, it.traceAnim.value, lo, hi);
                        if (ImGui::Checkbox("Tangent", &it.tangent)) okey.ver = -1;
                        ImGui::SameLine();
                        if (ImGui::Checkbox("Normal", &it.normal)) okey.ver = -1;
                    }
                }
            }
            ImGui::Separator();
            ImGui::PopID();
        }
        if (erase >= 0) {
            items.erase(items.begin() + erase);
            if (focusItem == erase) focusItem = -1; else if (focusItem > erase) --focusItem;
            docDirty = true; lastEdit = glfwGetTime();
        }
        if (newLine.first >= 0) {
            Item n;
            n.text = newLine.second;
            n.color = kColors[items.size() % 6];
            items.insert(items.begin() + std::min<int>(newLine.first, static_cast<int>(items.size())), n);
            items[newLine.first - 1].fit = 0;
            newLine = {-1, ""};
            docDirty = true;
        }
        if (enterFrom >= 0) {  // Enter: new line below, like Desmos
            Item n;
            n.color = kColors[items.size() % 6];
            items.insert(items.begin() + enterFrom + 1, n);
            focusItem = activeItem = enterFrom + 1;
            docDirty = true;
        }
        if (ImGui::IsMouseClicked(0) && !clickedAny && !ImGui::IsAnyItemHovered() && !ImGui::IsPopupOpen("ins")) focusItem = -1;
        // only one text field has the keyboard: another active field (LaTeX source, numbers, sliders) takes it
        if (ImGui::IsAnyItemActive() && !mathBoxActive) focusItem = -1;

        bool any = false;
        for (auto& kv : params) if (kv.second.autoCreated) any = true;
        if (any) {
            ImGui::SeparatorText("Parameters");
            for (auto& kv : params) {
                if (!kv.second.autoCreated) continue;
                ImGui::PushID(kv.first.c_str());
                float v = static_cast<float>(kv.second.v.real()), lo = static_cast<float>(kv.second.lo), hi = static_cast<float>(kv.second.hi);
                ImGui::Text("%s", kv.first.c_str()); ImGui::SameLine();
                double typed;
                if (exactInput("##val", kv.second.v.real(), typed)) {
                    kv.second.v = typed;
                    kv.second.lo = std::min(kv.second.lo, typed);
                    kv.second.hi = std::max(kv.second.hi, typed);
                    paramAnim[kv.first].value = typed;
                    docDirty = true;
                }
                ImGui::SameLine();
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 120 * uiScale);
                if (ImGui::SliderFloat("##v", &v, lo, hi)) { kv.second.v = v; docDirty = true; paramAnim[kv.first].value = v; }
                ImGui::SameLine(); ImGui::SetNextItemWidth(48 * uiScale);
                float l2 = lo; if (ImGui::InputFloat("##lo", &l2, 0, 0, "%.4g")) kv.second.lo = l2;
                ImGui::SameLine(); ImGui::SetNextItemWidth(48 * uiScale);
                float h2 = hi; if (ImGui::InputFloat("##hi", &h2, 0, 0, "%.4g")) kv.second.hi = h2;
                animControls(paramAnim[kv.first], kv.second.v.real(), kv.second.lo, kv.second.hi);
                ImGui::PopID();
            }
        }
        ImGui::End();
    }

    void buildBottomBar() {
        ImGuiIO& io = ImGui::GetIO();
        const float ui = uiScale;
        ImGui::SetNextWindowPos(ImVec2(0, io.DisplaySize.y), ImGuiCond_Always, ImVec2(0, 1));
        ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x, 52 * ui));
        ImGui::SetNextWindowBgAlpha(0.95f);
        ImGui::Begin("##bar", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                           ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings);
        if (ImGui::Button(" - ")) kickZoom(-std::log(2.0), scExtent.width / 2.0, fbH() / 2);
        ImGui::SameLine();
        if (ImGui::Button(" + ")) kickZoom(std::log(2.0), scExtent.width / 2.0, fbH() / 2);
        ImGui::SameLine();
        float zl = static_cast<float>(std::log10(10.0 / span));
        float zmax = static_cast<float>(std::log10(10.0 / minSpan()));
        ImGui::SetNextItemWidth(220 * ui);
        if (ImGui::SliderFloat("##zoom", &zl, -6.0f, std::max(zmax, 0.5f), "zoom 1e%.2f")) { span = 10.0 / std::pow(10.0, double(zl)); clampSpan(); zoomLogRemaining = 0; }
        ImGui::SameLine(); ImGui::SetNextItemWidth(90 * ui);
        ImGui::SliderFloat("smooth", &zoomSmooth, 0, 30, zoomSmooth <= 0 ? "off" : "%.0f");
        ImGui::SameLine();
        if (ImGui::Button("Reset view")) resetView();
        ImGui::SameLine();
        if (ImGui::Button("Copy view")) {
            char s[64]; std::snprintf(s, sizeof s, "%.6e", span);
            ImGui::SetClipboardText(("--" + std::string(complexMode ? "mode complex" : "mode real") + " --re " + ddToString(camX, 32) +
                                     " --im " + ddToString(camY, 32) + " --span " + s).c_str());
        }
        ImGui::SameLine();
        static const char* tn[] = {"float32", "float64", "double-double"};
        ImGui::TextDisabled("| %s | %.1f ms | %s", complexMode ? tn[usedTier] : "float32", frameMs, gpuName.c_str());
        if (!baseErr.empty()) { ImGui::SameLine(); ImGui::TextColored(ImVec4(0.8f, 0.1f, 0.1f, 1), "| %s", baseErr.c_str()); }
        else if (!compileLog.empty()) { ImGui::SameLine(); ImGui::TextColored(ImVec4(0.8f, 0.1f, 0.1f, 1), "| shader error: %.80s", compileLog.c_str()); }
        else if (tierLimited) { ImGui::SameLine(); ImGui::TextColored(ImVec4(0.8f, 0.5f, 0, 1), "| deeper zoom unavailable for these functions"); }
        ImGui::End();
    }

    // ========================================================================= overlays ======
    struct Ctx { double cx, cy, s, W, H; };
    ImVec2 toScreen(const Ctx& c, double wx, double wy) const {
        return ImVec2(static_cast<float>(c.W / 2 + (wx - c.cx) / c.s), static_cast<float>(c.H / 2 - (wy - c.cy) / c.s));
    }

    static std::string coord(double v) {
        if (std::fabs(v) < 1e-9) return "0";
        const std::string e = calc::exactForm(v);
        char b[32];
        std::snprintf(b, sizeof b, "%.6g", v);
        return e.empty() ? std::string(b) : e;
    }
    static std::string pointText(double x, double y) { return "(" + coord(x) + ", " + coord(y) + ")"; }

    static double realAt(const calc::NodeP& f, calc::Env& env, double x, double y) {
        env.set("x", x);
        env.set("y", y);
        try {
            const calc::cd v = calc::eval(*f, env);
            return std::fabs(v.imag()) <= 1e-9 * (1 + std::fabs(v.real())) ? v.real() : std::nan("");
        } catch (const std::exception&) { return std::nan(""); }
    }
    // the vector field (fx, fy); without fx it is the field of y' = fy
    static calc::Field2 field(calc::Env env, calc::NodeP fx, calc::NodeP fy) {
        return [env, fx, fy](double x, double y, double& u, double& v) mutable {
            u = fx ? realAt(fx, env, x, y) : 1.0;
            v = realAt(fy, env, x, y);
            return std::isfinite(u) && std::isfinite(v);
        };
    }
    void arrow(Overlay& ov, ImVec2 from, ImVec2 to, bool head, float headSize = 6.0f) const {
        ov.field.push_back({from, to});
        const float dx = to.x - from.x, dy = to.y - from.y, len = std::hypot(dx, dy);
        if (!head || len < 2) return;
        const float k = std::min(headSize * uiScale, len * 0.5f) / len;
        ov.field.push_back({to, ImVec2(to.x - (dx - dy * 0.6f) * k, to.y - (dy + dx * 0.6f) * k)});
        ov.field.push_back({to, ImVec2(to.x - (dx + dy * 0.6f) * k, to.y - (dy - dx * 0.6f) * k)});
    }
    // slope or direction field, and the solution curves through the initial points
    void flowOverlay(const Ctx& c, calc::Field2 f, calc::Env env, const calc::LineInfo& L, bool arrows, bool portrait, Overlay& ov) const {
        const double gap = 32.0 * uiScale, half = gap * 0.34;
        for (double py = gap / 2; py < c.H; py += gap)
            for (double px = gap / 2; px < c.W; px += gap) {
                double u, v;
                if (!f(c.cx + (px - c.W / 2) * c.s, c.cy - (py - c.H / 2) * c.s, u, v)) continue;
                const double len = std::hypot(u, v);
                if (!(len > 1e-12)) continue;
                const float dx = static_cast<float>(u / len * half), dy = static_cast<float>(-v / len * half);
                arrow(ov, ImVec2(float(px) - dx, float(py) - dy), ImVec2(float(px) + dx, float(py) + dy), arrows);
            }
        std::vector<std::array<double, 2>> starts;
        for (size_t i = 0; i + 1 < L.tuple.size(); i += 2) {
            const double x = realAt(L.tuple[i], env, 0, 0), y = realAt(L.tuple[i + 1], env, 0, 0);
            if (std::isfinite(x) && std::isfinite(y)) { starts.push_back({x, y}); ov.dots.push_back(toScreen(c, x, y)); }
        }
        const double x0 = c.cx - c.W / 2 * c.s, x1 = c.cx + c.W / 2 * c.s, y0 = c.cy - c.H / 2 * c.s, y1 = c.cy + c.H / 2 * c.s;
        if (portrait)  // thin curves from a grid; the curves through given points keep the line width
            for (int i = 0; i < 6; ++i)
                for (int j = 0; j < 5; ++j)
                    for (int direction : {1, -1}) {
                        const auto path = calc::traceFlow(f, x0 + (x1 - x0) * (i + 0.5) / 6, y0 + (y1 - y0) * (j + 0.5) / 5, direction, 4 * c.s, x0, y0, x1, y1);
                        for (size_t k = 1; k < path.size(); ++k) ov.field.push_back({toScreen(c, path[k - 1][0], path[k - 1][1]), toScreen(c, path[k][0], path[k][1])});
                    }
        for (auto& q : starts)
            for (int direction : {1, -1}) {
                std::vector<ImVec2> strip;
                for (auto& p : calc::traceFlow(f, q[0], q[1], direction, 4 * c.s, x0, y0, x1, y1)) strip.push_back(toScreen(c, p[0], p[1]));
                if (strip.size() > 1) ov.strips.push_back(strip);
            }
    }
    void gradientOverlay(const Ctx& c, const calc::LineInfo& L, calc::Env env, Overlay& ov) const {
        if (L.tuple.size() == 2) {  // one vector at a point, in the units of the axes
            const double x = realAt(L.tuple[0], env, 0, 0), y = realAt(L.tuple[1], env, 0, 0);
            const double u = realAt(L.lhs, env, x, y), v = realAt(L.rhs, env, x, y);
            if (!std::isfinite(u) || !std::isfinite(v)) return;
            arrow(ov, toScreen(c, x, y), toScreen(c, x + u, y + v), true, 12.0f);
            for (auto& part : ov.field) ov.strips.push_back({part[0], part[1]});  // the width of the line, not a thin field arrow
            ov.field.clear();
            ov.dots.push_back(toScreen(c, x, y));
            const ImVec2 end = toScreen(c, x + u, y + v);
            ov.levels.push_back({ImVec2(end.x + 26 * uiScale, end.y - 14 * uiScale), "(" + coord(u) + ", " + coord(v) + ")"});
            return;
        }
        const double gap = 42.0 * uiScale;
        std::vector<std::array<double, 4>> all;
        std::vector<double> lengths;
        for (double py = gap / 2; py < c.H; py += gap)
            for (double px = gap / 2; px < c.W; px += gap) {
                const double x = c.cx + (px - c.W / 2) * c.s, y = c.cy - (py - c.H / 2) * c.s;
                const double u = realAt(L.lhs, env, x, y), v = realAt(L.rhs, env, x, y);
                if (!std::isfinite(u) || !std::isfinite(v)) continue;
                all.push_back({px, py, u, v});
                lengths.push_back(std::hypot(u, v));
            }
        if (lengths.empty()) return;
        std::nth_element(lengths.begin(), lengths.begin() + lengths.size() * 9 / 10, lengths.end());
        const double big = std::max(lengths[lengths.size() * 9 / 10], 1e-12);
        for (auto& q : all) {  // the length shows the size, up to a limit
            const double len = std::hypot(q[2], q[3]);
            if (!(len > 0)) continue;
            const double draw = gap * 0.85 * std::min(len / big, 1.0) / len;
            arrow(ov, ImVec2(float(q[0]), float(q[1])), ImVec2(float(q[0] + q[2] * draw), float(q[1] - q[3] * draw)), true);
        }
    }
    void levelOverlay(const Ctx& c, const calc::LineInfo& L, calc::Env env, Overlay& ov) const {
        auto f = [&](double px, double py) { return realAt(L.expr, env, c.cx + (px - c.W / 2) * c.s, c.cy - (py - c.H / 2) * c.s); };
        std::vector<double> sample;
        for (int i = 0; i < 40; ++i)
            for (int j = 0; j < 30; ++j) {
                const double v = f(c.W * (i + 0.5) / 40, c.H * (j + 0.5) / 30);
                if (std::isfinite(v)) sample.push_back(v);
            }
        if (sample.size() < 2) return;
        std::sort(sample.begin(), sample.end());  // ignore the extreme values near poles
        for (double level : calc::levelValues(sample[sample.size() / 50], sample[sample.size() - 1 - sample.size() / 50], 12)) {
            bool labelled = false;
            for (auto& pl : calc::contourLines([&](double px, double py) { return f(px, py) - level; }, 0, 0, c.W, c.H,
                                               static_cast<int>(c.W / 8), static_cast<int>(c.H / 8))) {
                std::vector<ImVec2> strip;
                for (auto& p : pl.pts) strip.push_back(ImVec2(float(p[0]), float(p[1])));
                if (pl.closed && !strip.empty()) strip.push_back(strip.front());
                const float left = (showSidebar ? 430.0f * uiScale : 0.0f) + 24;  // not under the panel
                for (size_t k = 0; !labelled && strip.size() > 12 && k < strip.size(); ++k) {
                    const ImVec2 p = strip[(k + strip.size() * 2 / 3) % strip.size()];
                    if (p.x < left || p.x > c.W - 30 || p.y < 20 || p.y > c.H - 70) continue;
                    char b[32];
                    std::snprintf(b, sizeof b, "%.4g", level);
                    ov.levels.push_back({p, b});
                    labelled = true;
                }
                if (strip.size() > 1) ov.strips.push_back(strip);
            }
        }
    }
    // the area between the graph of the integrand and the x axis
    void areaOverlay(const Ctx& c, const calc::LineInfo& L, calc::Env env, Overlay& ov) const {
        const calc::Node& n = *L.expr;
        double a, b;
        try {
            a = calc::eval(*n.a[0], env).real();
            b = calc::eval(*n.a[1], env).real();
        } catch (const std::exception&) { return; }
        if (std::isnan(a) || std::isnan(b)) return;
        if (a > b) std::swap(a, b);
        const double x0 = c.cx - c.W / 2 * c.s, x1 = c.cx + c.W / 2 * c.s;
        a = std::max(a, x0);
        b = std::min(b, x1);
        if (!(b > a)) return;
        const int steps = std::max(1, static_cast<int>((b - a) / c.s / 2));
        auto value = [&](double x) {
            env.set(n.name, x);
            try { return calc::realValue(calc::eval(*n.a[2], env)); } catch (const std::exception&) { return std::nan(""); }
        };
        double px = a, py = value(a);
        for (int i = 1; i <= steps; ++i) {
            const double x = a + (b - a) * i / steps, y = value(x);
            if (std::isfinite(y) && std::isfinite(py)) {
                auto clamped = [&](double v) { return std::clamp(v, c.cy - c.H * c.s, c.cy + c.H * c.s); };
                ov.area.push_back({toScreen(c, px, 0), toScreen(c, px, clamped(py)), toScreen(c, x, clamped(y)), toScreen(c, x, 0)});
            }
            px = x;
            py = y;
        }
    }

    // The points are in world coordinates, so they stay right while the view moves. A new search runs when it stops.
    const Solved& solveCached(std::pair<size_t, size_t> key, const std::vector<calc::Edge>& edges, const calc::NodeP& cond, const calc::Env& env, int cells) {
        Solved& s = solved[key];
        if (s.version == docVersion && (zoomLogRemaining != 0 || dragging)) {
            stale = true;
            return s;
        }
        s.version = docVersion;
        s.points = calc::solveSystem(edges, cond, env, viewBox[0], viewBox[1], viewBox[2], viewBox[3], s.infinite, cells);
        return s;
    }

    void keyOverlay(const Ctx& c, const calc::LineInfo& L, calc::Env env, Overlay& ov) {
        const std::string var = L.type == calc::LT::Curve ? "x" : L.fparams[0];
        auto function = [&env, var](calc::NodeP e) -> std::function<double(double)> {
            return [&env, var, e](double x) {
                env.set(var, x);
                try { return calc::realValue(calc::eval(*e, env)); } catch (const std::exception&) { return std::nan(""); }
            };
        };
        const std::function<double(double)> f = function(L.expr);
        std::function<double(double)> d1 = [f](double x) { const double h = 1e-6 * (1 + std::fabs(x)); return (f(x + h) - f(x - h)) / (2 * h); }, d2;
        try {  // exact derivatives where the program knows the rules
            const calc::NodeP first = calc::differentiate(L.expr, var, an.funcs);
            d1 = function(first);
            d2 = function(calc::differentiate(first, var, an.funcs));
        } catch (const std::exception&) {}
        asymptoteOverlay(c, f, ov);
        for (auto& p : calc::keyPoints(f, d1, d2, viewBox[0], viewBox[2])) {
            if (p.x < viewBox[0] || p.x > viewBox[2] || p.y < viewBox[1] || p.y > viewBox[3] || ov.marks.size() >= 60) continue;
            ov.marks.push_back({toScreen(c, p.x, p.y), std::string(p.kind) + " " + pointText(p.x, p.y)});
        }
    }

    // asymptotes of one graph: dashed lines, each with its equation
    void asymptoteOverlay(const Ctx& c, const std::function<double(double)>& f, Overlay& ov) const {
        const float left = showSidebar ? 430.0f * uiScale : 0.0f;
        for (const calc::Asymptote& a : calc::asymptotes(f, viewBox[0], viewBox[2])) {
            calc::Polyline line;
            const double xa = a.vertical ? a.b : viewBox[0], xb = a.vertical ? a.b : viewBox[2];
            const ImVec2 p = toScreen(c, xa, a.vertical ? viewBox[1] : a.m * xa + a.b), q = toScreen(c, xb, a.vertical ? viewBox[3] : a.m * xb + a.b);
            if (std::fabs(p.y) > 1e6 || std::fabs(q.y) > 1e6) continue;
            line.pts = {{p.x, p.y}, {q.x, q.y}};
            for (auto& d : calc::dashPolyline(line, 9 * uiScale, 7 * uiScale)) {
                std::vector<ImVec2> strip;
                for (auto& v : d) strip.push_back(ImVec2(float(v[0]), float(v[1])));
                ov.guides.push_back(strip);
            }
            std::string text = "x = " + coord(a.b);
            if (!a.vertical) {
                const std::string slope = a.m == 1 ? "x" : a.m == -1 ? "-x" : coord(a.m) + " x";
                text = "y = " + (a.m == 0 ? coord(a.b) : slope + (a.b == 0 ? "" : (a.b < 0 ? " - " : " + ") + coord(std::fabs(a.b))));
            }
            const float x = a.vertical ? p.x : left + 90 * uiScale;
            const float y = a.vertical ? 24 * uiScale : toScreen(c, c.cx + (x - c.W / 2) * c.s, a.m * (c.cx + (x - c.W / 2) * c.s) + a.b).y;
            ov.levels.push_back({ImVec2(x, y), text});
        }
    }

    static calc::NodeP replaceNode(const calc::NodeP& n, const calc::NodeP& from, const calc::NodeP& to) {
        if (n == from) return to;
        auto copy = std::make_shared<calc::Node>(*n);
        for (auto& k : copy->a) k = replaceNode(k, from, to);
        return copy;
    }
    // the graph with only the first `terms` terms of its series, dashed
    void partialOverlay(const Ctx& c, const calc::LineInfo& L, int terms, calc::Env env, Overlay& ov) const {
        const calc::NodeP sum = calc::findSeries(L.expr);
        if (!sum) return;
        const std::string var = L.type == calc::LT::Curve ? "x" : L.fparams[0];
        try {
            const double first = std::ceil(calc::eval(*sum->a[0], env).real());
            auto finite = std::make_shared<calc::Node>(*sum);
            finite->a[1] = calc::mk(calc::K::Num, {}, "", first + terms - 1);
            const calc::NodeP f = replaceNode(L.expr, sum, finite);
            std::vector<ImVec2> strip;
            for (int px = 0; px <= static_cast<int>(c.W); px += 2) {
                env.set(var, c.cx + (px - c.W / 2) * c.s);
                const double y = calc::realValue(calc::eval(*f, env));
                const ImVec2 p = toScreen(c, c.cx + (px - c.W / 2) * c.s, y);
                if (std::isfinite(y) && std::fabs(p.y) < 1e5) strip.push_back(p);
                else strip.clear();
                if (strip.size() == 5) {  // 8 px drawn, 6 px empty
                    ov.guides.push_back(strip);
                    strip.clear();
                    px += 6;
                }
            }
        } catch (const std::exception&) {}
    }

    // a parametric, polar or implicit curve below the mouse; true if it is nearer than `best` pixels
    bool traceOther(const Ctx& c, const calc::LineInfo& L, const Item& item, calc::Env& env, double mx, double my, double& best,
                    calc::TracePoint& out, std::string& parameter) {
        bool found = false;
        auto take = [&](const calc::TracePoint& t) {
            if (!t.ok) return false;
            const double away = std::hypot(t.x - mx, t.y - my) / c.s;
            if (!(away < best)) return false;
            best = away;
            out = t;
            return found = true;
        };
        auto value = [&](const calc::NodeP& f) {
            try { return calc::realValue(calc::eval(*f, env)); } catch (const std::exception&) { return std::nan(""); }
        };
        if (L.type == calc::LT::Polar || (L.type == calc::LT::Parametric && L.tuple.size() == 2)) {
            const bool polar = L.type == calc::LT::Polar;
            const auto point = [&](double u, double& x, double& y) {
                env.set(polar ? "theta" : "t", u);
                if (polar) {
                    const double r = value(L.expr);
                    x = r * std::cos(u);
                    y = r * std::sin(u);
                } else {
                    x = value(L.tuple[0]);
                    y = value(L.tuple[1]);
                }
                return std::isfinite(x) && std::isfinite(y);
            };
            const calc::TracePoint t = calc::traceParametric(point, item.tmin, item.tmax, mx, my);
            if (take(t)) parameter = polar ? "theta" : "t";
        } else if (L.type == calc::LT::Implicit) {
            std::vector<calc::Edge> edges = L.edges;
            if (edges.empty() && L.lhs) edges.push_back(calc::Edge{calc::mk(calc::K::Sub, {L.lhs, L.rhs}), nullptr, false});
            for (const calc::Edge& e : edges) {
                const calc::TracePoint t = calc::traceImplicit([&](double x, double y) { env.set("x", x); env.set("y", y); return value(e.f); }, mx, my);
                if (!t.ok) continue;
                env.set("x", t.x);
                env.set("y", t.y);
                bool applies = true;
                try { applies = !e.cond || calc::evalCondition(*e.cond, env); } catch (const std::exception&) { applies = false; }
                if (applies && take(t)) parameter.clear();
            }
        }
        return found;
    }

    // the graph below the mouse: point, slope and curvature
    void drawMouseTrace(const Ctx& c, ImDrawList* dl) {
        const ImGuiIO& io = ImGui::GetIO();
        if (!mouseTrace || complexMode || io.WantCaptureMouse || heldLine >= 0 || dragging || !ImGui::IsMousePosValid()) return;
        calc::Env env;
        env.funcs = &an.funcs;
        env.maxTerms = maxTerms;
        for (auto& kv : params) env.set(kv.first, kv.second.v);
        const double x = c.cx + (io.MousePos.x - c.W / 2) * c.s;
        double best = 14.0 * uiScale, px = x, by = 0, slope = 0, bend = 0;
        ImU32 col = 0;
        const double my = c.cy - (io.MousePos.y - c.H / 2) * c.s;
        std::string parameter;
        double u = 0;
        for (size_t i = 0; i < an.lines.size(); ++i) {
            const calc::LineInfo& L = an.lines[i];
            const size_t o = ownerOf(i);
            const bool graph = L.type == calc::LT::Curve || (L.type == calc::LT::FuncDef && L.fparams.size() == 1);
            if (o >= items.size() || !items[o].visible) continue;
            if (!graph) {
                calc::TracePoint t;
                if (traceOther(c, L, items[o], env, x, my, best, t, parameter)) {
                    px = t.x;
                    by = t.y;
                    u = t.u;
                    slope = t.slope;
                    bend = t.curvature;
                    col = ImGui::GetColorU32(items[o].color);
                }
                continue;
            }
            const std::string var = L.type == calc::LT::Curve ? "x" : L.fparams[0];
            const std::function<double(double)> f = [&](double at) {
                env.set(var, at);
                try { return calc::realValue(calc::eval(*L.expr, env)); } catch (const std::exception&) { return std::nan(""); }
            };
            const double y = f(x), away = std::fabs(toScreen(c, x, y).y - io.MousePos.y);
            if (!std::isfinite(y) || !(away < best)) continue;
            best = away;
            px = x;
            by = y;
            parameter.clear();
            const double h = std::max(c.s * 1e-2, 1e-6 * (1 + std::fabs(x)));
            slope = (f(x + h) - f(x - h)) / (2 * h);
            bend = calc::curvature(f, x);
            col = ImGui::GetColorU32(items[o].color);
        }
        if (!col) return;
        const ImVec2 p = toScreen(c, px, by);
        dl->AddCircleFilled(p, 5.5f, col);
        dl->AddCircle(p, 5.5f, IM_COL32(255, 255, 255, 220), 0, 1.5f);
        auto clean = [&](double v) { return std::fabs(v) < 1e-4 * c.s ? 0.0 : v; };  // far below one pixel
        px = clean(px);
        by = clean(by);
        u = clean(u);
        char b[200];
        int n = std::snprintf(b, sizeof b, "(%.5g, %.5g)  ", px, by);
        if (std::fabs(slope) < 1e6) n += std::snprintf(b + n, sizeof b - n, "slope %.4g", slope);
        else n += std::snprintf(b + n, sizeof b - n, "vertical");
        n += std::snprintf(b + n, sizeof b - n, "  curvature %.4g", bend);
        if (!parameter.empty()) std::snprintf(b + n, sizeof b - n, "  %s = %.4g", parameter.c_str(), u);
        ImVec2 at(p.x + 10, p.y + 10);
        const ImVec2 size = ImGui::CalcTextSize(b);
        at.x = std::min(at.x, static_cast<float>(c.W) - size.x - 8);  // stay in the window
        dl->AddRectFilled(ImVec2(at.x - 4, at.y - 2), ImVec2(at.x + size.x + 4, at.y + size.y + 2), IM_COL32(255, 255, 255, 225), 4.0f);
        dl->AddText(at, IM_COL32(30, 30, 30, 255), b);
    }

    void systemOverlay(const Ctx& c, const calc::LineInfo& L, calc::Env env, Overlay& ov, std::string& text) {
        const calc::SystemInfo& s = *L.system;
        if (complexMode) {
            for (auto& v : s.roots) ov.marks.push_back({toScreen(c, v[0].real(), v[0].imag()), "z = " + calc::fmtValue(v[0], true)});
            for (auto& v : s.locus) ov.trail.push_back(toScreen(c, v.real(), v.imag()));
            text = s.answer;
            return;
        }
        for (auto& q : s.marks) ov.marks.push_back({toScreen(c, q[0], q[1]), pointText(q[0], q[1])});
        if (s.linear || !L.name.empty() || s.unknowns.size() == 3) { text = s.answer; return; }
        const size_t line = static_cast<size_t>(&L - an.lines.data());
        const Solved& result = solveCached({line, line}, L.edges, L.region, env, 200);
        const bool infinite = result.infinite;
        const auto& found = result.points;
        text = infinite ? "infinitely many solutions" : found.empty() ? "no solution found" : "";
        size_t listed = 0;
        for (auto& q : found) {
            std::string label = pointText(q[0], q[1]);
            if (s.differential && L.edges.size() == 2) {  // Jacobian of the right sides
                double j[4];
                const double h = 1e-6 * (1 + std::fabs(q[0]) + std::fabs(q[1]));
                for (int k = 0; k < 4; ++k) {
                    auto at = [&](double d) {
                        env.set("x", q[0] + (k % 2 == 0 ? d : 0));
                        env.set("y", q[1] + (k % 2 == 1 ? d : 0));
                        try { return calc::realValue(calc::eval(*L.edges[k / 2].f, env)); } catch (const std::exception&) { return std::nan(""); }
                    };
                    j[k] = (at(h) - at(-h)) / (2 * h);
                }
                label += "  " + calc::equilibriumKind(j[0], j[1], j[2], j[3]);
            }
            ov.marks.push_back({toScreen(c, q[0], q[1]), label});
            if (++listed <= 30) text += (text.empty() ? "" : "\n") + label;
        }
        if (found.size() > 30) text += "\n... " + std::to_string(found.size()) + " points in total";
    }

    // marks where the graphs of two different lines meet
    void computeCrossings(const Ctx& c, const calc::Env& env) {
        crossings.clear();
        if (!showIntersections || complexMode) return;
        std::vector<std::pair<size_t, calc::Edge>> curves;
        for (size_t i = 0; i < an.lines.size() && curves.size() < 15; ++i) {
            const calc::LineInfo& L = an.lines[i];
            const size_t o = ownerOf(i);
            if (o >= items.size() || !items[o].visible) continue;
            calc::NodeP rhs;
            if (L.type == calc::LT::Curve) rhs = L.expr;
            else if (L.type == calc::LT::FuncDef && L.fparams.size() == 1) rhs = calc::substituteVars(L.expr, {{L.fparams[0], calc::mk(calc::K::Var, {}, "x")}});
            if (rhs) curves.push_back({o, calc::Edge{calc::mk(calc::K::Sub, {calc::mk(calc::K::Var, {}, "y"), rhs}), nullptr, false}});
            else if (L.type == calc::LT::Implicit && L.rel == "=" && L.lhs) curves.push_back({o, calc::Edge{calc::mk(calc::K::Sub, {L.lhs, L.rhs}), nullptr, false}});
        }
        for (size_t i = 0; i < curves.size(); ++i)
            for (size_t j = i + 1; j < curves.size(); ++j) {
                if (curves[i].first == curves[j].first) continue;
                for (auto& q : solveCached({1000 + i, 1000 + j}, {curves[i].second, curves[j].second}, nullptr, env, 80).points)
                    crossings.push_back({toScreen(c, q[0], q[1]), pointText(q[0], q[1])});
            }
    }

    void solutionCount(Item& it, const calc::LineInfo& L) {
        std::string name;
        for (auto& kv : params) {
            for (auto& e : L.edges)
                if (name.empty() && calc::dependsOn(*e.f, kv.first)) name = kv.first;
        }
        if (name.empty()) return;
        if (ImGui::Checkbox(("Count solutions against " + name).c_str(), &it.countSolutions)) it.countKey.clear();
        if (!it.countSolutions) return;
        const calc::ParamState& ps = params[name];
        char b[256];
        std::snprintf(b, sizeof b, "%.6g %.6g %.6g %.6g %.6g %.6g", viewBox[0], viewBox[1], viewBox[2], viewBox[3], ps.lo, ps.hi);
        std::string key = it.text + b;
        for (auto& kv : params) if (kv.first != name) key += " " + calc::fmtExact(kv.second.v.real());
        if (key != it.countKey) {
            it.countKey = key;
            it.counts.clear();
            calc::Env env;
            env.funcs = &an.funcs;
            for (auto& kv : params) env.set(kv.first, kv.second.v);
            for (int k = 0; k <= 40; ++k) {
                env.set(name, ps.lo + (ps.hi - ps.lo) * k / 40);
                bool infinite = false;
                it.counts.push_back(static_cast<float>(calc::solveSystem(L.edges, L.region, env, viewBox[0], viewBox[1], viewBox[2], viewBox[3], infinite, 80).size()));
            }
        }
        const float top = *std::max_element(it.counts.begin(), it.counts.end()) + 1;
        std::snprintf(b, sizeof b, "%s from %.4g to %.4g, at most %.0f", name.c_str(), ps.lo, ps.hi, top - 1);
        ImGui::PlotHistogram("##count", it.counts.data(), static_cast<int>(it.counts.size()), 0, b, 0.0f, top, ImVec2(ImGui::GetContentRegionAvail().x, 70 * uiScale));
    }

    void computeOverlays(const Ctx& c) {
        OKey k{camX.hi + camX.lo, camY.hi + camY.lo, span, int(c.W), int(c.H), docVersion, maxTerms};
        if (k.cx == okey.cx && k.cy == okey.cy && k.span == okey.span && k.W == okey.W && k.H == okey.H && k.ver == okey.ver && k.terms == okey.terms) return;
        okey = k;
        overlays.assign(an.lines.size(), Overlay{});
        viewBox[0] = c.cx - c.W / 2 * c.s; viewBox[1] = c.cy - c.H / 2 * c.s;
        viewBox[2] = c.cx + c.W / 2 * c.s; viewBox[3] = c.cy + c.H / 2 * c.s;
        solutions.clear();
        calc::Env env;
        env.complexMode = complexMode;
        env.funcs = &an.funcs;
        env.maxTerms = maxTerms;
        for (auto& kv : params) env.set(kv.first, kv.second.v);
        env.set("x", 0); env.set("y", 0); env.set("t", 0);
        if (!params.count("theta")) env.set("theta", 0);
        const int idX = calc::intern("x"), idY = calc::intern("y"), idT = calc::intern("t"), idTh = calc::intern("theta");
        auto realOf = [&](calc::cd v, double& out) {
            if (std::isnan(v.real()) || std::isnan(v.imag()) || std::fabs(v.imag()) > 1e-9 * (1 + std::fabs(v.real()))) return false;
            out = v.real();
            return std::isfinite(out);
        };
        for (size_t i = 0; i < an.lines.size(); ++i) {
            const calc::LineInfo& L = an.lines[i];
            Overlay& ov = overlays[i];
            const size_t o = ownerOf(i);
            if (o >= items.size() || !items[o].visible) continue;
            try {
                bool curve = !complexMode && (L.type == calc::LT::Curve || (L.type == calc::LT::FuncDef && L.fparams.size() == 1));
                if (curve) {
                    int id = L.type == calc::LT::Curve ? idX : calc::intern(L.fparams[0]);
                    env.set(L.type == calc::LT::Curve ? "x" : L.fparams[0], 0);
                    std::vector<ImVec2> strip;
                    double prevY = 0; bool havePrev = false;
                    int N = static_cast<int>(c.W);
                    for (int px = 0; px <= N; ++px) {
                        double wx = c.cx + (px - c.W / 2) * c.s, y;
                        env.vals[id] = wx;
                        bool ok = false;
                        try { ok = realOf(calc::eval(*L.expr, env), y); } catch (...) { ok = false; }
                        ImVec2 sp = ok ? toScreen(c, wx, y) : ImVec2(0, 0);
                        bool bad = !ok || std::fabs(sp.y) > 1e6;
                        if (!bad && havePrev && std::fabs(sp.y - prevY) > 3 * c.H) bad = true;
                        if (bad) { if (strip.size() > 1) ov.strips.push_back(strip); strip.clear(); havePrev = false; if (ok && std::fabs(sp.y) <= 1e6) { strip.push_back(sp); prevY = sp.y; havePrev = true; } continue; }
                        strip.push_back(sp); prevY = sp.y; havePrev = true;
                    }
                    if (strip.size() > 1) ov.strips.push_back(strip);
                    if (items[o].series && L.owner < 0) partialOverlay(c, L, items[o].seriesTerms, env, ov);
                } else if (!complexMode && L.type == calc::LT::Implicit && (L.rel == "<" || L.rel == ">" || !L.edges.empty())) {
                    // strict inequality: dashed boundary (solid for <=, >=, =). Marching squares on the screen grid, dashes by arc length.
                    // a single strict relation, or the strict boundaries of a system (each only where it bounds the region)
                    std::vector<calc::Edge> edges;
                    for (auto& e : L.edges) if (e.strict) edges.push_back(e);
                    if (L.edges.empty()) edges.push_back(calc::Edge{calc::mk(calc::K::Sub, {L.lhs, L.rhs}), nullptr, true});
                    for (const calc::Edge& edge : edges) {
                    auto at = [&](double px, double py) {
                        env.vals[idX] = c.cx + (px - c.W / 2) * c.s;
                        env.vals[idY] = c.cy - (py - c.H / 2) * c.s;
                    };
                    auto fxy = [&](double px, double py) -> double {
                        at(px, py);
                        try {
                            double r;
                            return realOf(calc::eval(*edge.f, env), r) ? r : NAN;
                        } catch (...) { return NAN; }
                    };
                    auto applies = [&](const std::array<double, 2>& p) {
                        if (!edge.cond) return true;
                        at(p[0], p[1]);
                        try { return calc::evalCondition(*edge.cond, env); } catch (...) { return false; }
                    };
                    auto frac = [](double v) { return v - std::floor(v); };
                    auto t0 = std::chrono::steady_clock::now();  // grid step from a timing probe: about 25 ms per line whatever the expression
                    for (int k = 0; k < 48; ++k) fxy(c.W * frac(0.17 * k), c.H * frac(0.31 * k));
                    double per = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 48;
                    double step = std::clamp(std::sqrt(c.W * c.H / std::max(0.025 / std::max(per, 1e-8), 1.0)), 4.0, 40.0);
                    const double th = items[o].thick, on = (5 + 1.5 * th) * uiScale, off = (3.5 + 1.0 * th) * uiScale;
                    for (auto& pl : calc::contourLines(fxy, 0, 0, c.W, c.H, static_cast<int>(std::ceil(c.W / step)), static_cast<int>(std::ceil(c.H / step))))
                        for (auto& d : calc::dashPolyline(pl, on, off)) {
                            std::vector<ImVec2> strip;
                            for (auto& p : d) {
                                if (applies(p)) strip.push_back(ImVec2(static_cast<float>(p[0]), static_cast<float>(p[1])));
                                else { if (strip.size() > 1) ov.strips.push_back(strip); strip.clear(); }
                            }
                            if (strip.size() > 1) ov.strips.push_back(strip);
                        }
                    }
                } else if (L.type == calc::LT::Polar) {  // r = f(theta), any sign of r, theta over the item's range
                    const int n = 4000;
                    std::vector<ImVec2> strip;
                    for (int s = 0; s < n; ++s) {
                        double th = items[o].tmin + (items[o].tmax - items[o].tmin) * s / (n - 1), rr;
                        env.vals[idTh] = th;
                        bool ok = false;
                        try { ok = realOf(calc::eval(*L.expr, env), rr); } catch (...) { ok = false; }
                        if (!ok) { if (strip.size() > 1) ov.strips.push_back(strip); strip.clear(); continue; }
                        strip.push_back(toScreen(c, rr * std::cos(th), rr * std::sin(th)));
                    }
                    if (strip.size() > 1) ov.strips.push_back(strip);
                } else if (L.type == calc::LT::Point && L.listPoints) {  // the analysis already calculated them
                    std::vector<ImVec2> joined;
                    for (auto& p : L.points) { ov.dots.push_back(toScreen(c, p[0], p[1])); joined.push_back(ov.dots.back()); }
                    if (items[o].connect && joined.size() > 1) ov.strips.push_back(joined);
                    if (items[o].fit) {  // preview of the regression curve
                        const calc::Fit f = calc::fitCurve(L.points, static_cast<calc::FitKind>(items[o].fit - 1));
                        std::vector<ImVec2> curveStrip;
                        for (int px = 0; f.ok && px <= static_cast<int>(c.W); px += 2) {
                            const ImVec2 sp = toScreen(c, c.cx + (px - c.W / 2) * c.s, f.value(c.cx + (px - c.W / 2) * c.s));
                            if (std::isfinite(sp.y) && std::fabs(sp.y) < 1e6) curveStrip.push_back(sp);
                            else { if (curveStrip.size() > 1) ov.strips.push_back(curveStrip); curveStrip.clear(); }
                        }
                        if (curveStrip.size() > 1) ov.strips.push_back(curveStrip);
                    }
                } else if (L.type == calc::LT::Parametric || L.type == calc::LT::Point) {
                    int n = L.type == calc::LT::Point ? 1 : 3000;
                    std::vector<ImVec2> strip;
                    for (int s = 0; s < n; ++s) {
                        double t = n == 1 ? 0 : items[o].tmin + (items[o].tmax - items[o].tmin) * s / (n - 1);
                        env.vals[idT] = t;
                        double px, py;
                        bool ok;
                        if (!L.tuple.empty()) ok = realOf(calc::eval(*L.tuple[0], env), px) && realOf(calc::eval(*L.tuple[1], env), py);
                        else { calc::cd v = calc::eval(*L.expr, env); px = v.real(); py = v.imag(); ok = std::isfinite(px) && std::isfinite(py); }
                        if (!ok) { if (strip.size() > 1) ov.strips.push_back(strip); strip.clear(); continue; }
                        ImVec2 sp = toScreen(c, px, py);
                        if (L.type == calc::LT::Point) ov.dots.push_back(sp); else strip.push_back(sp);
                    }
                    if (strip.size() > 1) ov.strips.push_back(strip);
                }
                if (L.type == calc::LT::System && L.system) {
                    systemOverlay(c, L, env, ov, solutions[o]);
                    if (L.system->differential && L.edges.size() == 2)
                        flowOverlay(c, field(env, L.edges[0].f, L.edges[1].f), env, L, true, items[o].portrait, ov);
                }
                if (L.type == calc::LT::Flow) flowOverlay(c, field(env, nullptr, L.expr), env, L, false, false, ov);
                if (L.type == calc::LT::Gradient) gradientOverlay(c, L, env, ov);
                if (items[o].keys && !complexMode && (L.type == calc::LT::Curve || (L.type == calc::LT::FuncDef && L.fparams.size() == 1)))
                    keyOverlay(c, L, env, ov);
                if (L.type == calc::LT::Levels) levelOverlay(c, L, env, ov);
                if (L.type == calc::LT::Value && !complexMode && L.expr && L.expr->k == calc::K::Int && items[o].shade) areaOverlay(c, L, env, ov);
                if (showCorners && !complexMode && L.type == calc::LT::Implicit && !L.edges.empty() && L.edges.size() <= 8) {
                    const double hw = c.W / 2 * c.s, hh = c.H / 2 * c.s;
                    for (auto& q : calc::cornerPoints(L.edges, L.region, env, c.cx - hw, c.cy - hh, c.cx + hw, c.cy + hh)) {
                        char b[64];
                        std::snprintf(b, sizeof b, "(%.4g, %.4g)", std::fabs(q[0]) < 1e-9 ? 0.0 : q[0], std::fabs(q[1]) < 1e-9 ? 0.0 : q[1]);
                        ov.marks.push_back({toScreen(c, q[0], q[1]), b});
                    }
                }
                // the points of a function table
                if (items[o].table && L.owner < 0 && !complexMode && (L.type == calc::LT::Curve || (L.type == calc::LT::FuncDef && L.fparams.size() == 1)))
                    for (auto& p : functionTable(L, items[o], env)) if (std::isfinite(p[1])) ov.dots.push_back(toScreen(c, p[0], p[1]));
                if (items[o].trace && L.owner < 0 && traceable(L)) {  // moving point with tangent and normal
                    const bool graph = L.type == calc::LT::Curve || L.type == calc::LT::FuncDef;
                    const int id = L.type == calc::LT::Polar ? idTh : L.type == calc::LT::Parametric ? idT : L.type == calc::LT::Curve ? idX : calc::intern(L.fparams[0]);
                    if (graph) env.set(L.type == calc::LT::Curve ? "x" : L.fparams[0], 0);
                    auto point = [&](double u, double& x, double& y) {
                        env.vals[id] = u;
                        try {
                            if (graph) { x = u; return realOf(calc::eval(*L.expr, env), y); }
                            if (L.type == calc::LT::Polar) {
                                double r;
                                if (!realOf(calc::eval(*L.expr, env), r)) return false;
                                x = r * std::cos(u); y = r * std::sin(u);
                                return true;
                            }
                            if (!L.tuple.empty()) return realOf(calc::eval(*L.tuple[0], env), x) && realOf(calc::eval(*L.tuple[1], env), y);
                            calc::cd v = calc::eval(*L.expr, env);
                            x = v.real(); y = v.imag();
                            return std::isfinite(x) && std::isfinite(y);
                        } catch (...) { return false; }
                    };
                    double lo, hi;
                    traceRange(L, items[o], lo, hi);
                    const double u = items[o].traceAnim.value;
                    calc::CurveFrame f = calc::curveFrame(point, u, std::max((hi - lo) * 1e-6, 1e-12));
                    if (f.ok) {
                        const ImVec2 p = toScreen(c, f.x, f.y);
                        ov.dots.push_back(p);
                        const float reach = static_cast<float>(c.W + c.H);
                        auto guide = [&](double dx, double dy) {  // world direction; screen y points down
                            ov.guides.push_back({ImVec2(p.x - float(dx) * reach, p.y + float(dy) * reach), ImVec2(p.x + float(dx) * reach, p.y - float(dy) * reach)});
                        };
                        char b[128];
                        int n = std::snprintf(b, sizeof b, "(%.4g, %.4g)", f.x, f.y);
                        if (f.hasTangent) {
                            if (items[o].tangent) guide(f.tx, f.ty);
                            if (items[o].normal) guide(-f.ty, f.tx);
                            if (std::fabs(f.tx) > 1e-6) std::snprintf(b + n, sizeof b - n, "  slope %.4g", f.ty / f.tx);
                            else std::snprintf(b + n, sizeof b - n, "  vertical");
                        }
                        ov.label = b;
                        ov.labelAt = ImVec2(p.x + 10, p.y - 24);
                    }
                }
            } catch (...) {
            }
        }
        computeCrossings(c, env);
        if (stale) {  // compute again in a later frame
            stale = false;
            okey.ver = -1;
            wake = std::max(wake, 2);
        }
    }

    // a labelled point; a click on it copies the coordinates
    void drawMark(ImDrawList* dl, const std::pair<ImVec2, std::string>& m) {
        const ImVec2 at(m.first.x + 8, m.first.y - 20), size = ImGui::CalcTextSize(m.second.c_str());
        dl->AddCircleFilled(m.first, 4.5f, IM_COL32(30, 30, 30, 255));
        dl->AddCircle(m.first, 4.5f, IM_COL32(255, 255, 255, 230), 0, 1.5f);
        dl->AddRectFilled(ImVec2(at.x - 3, at.y - 1), ImVec2(at.x + size.x + 3, at.y + size.y + 1), IM_COL32(255, 255, 255, 215), 3.0f);
        dl->AddText(at, IM_COL32(30, 30, 30, 255), m.second.c_str());
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        if (ImGui::IsMouseClicked(0) && !ImGui::GetIO().WantCaptureMouse && std::hypot(mouse.x - m.first.x, mouse.y - m.first.y) < 9 * uiScale)
            ImGui::SetClipboardText(m.second.c_str());
    }

    void drawOverlays() {
        ImGuiIO& io = ImGui::GetIO();
        Ctx c{camX.hi + camX.lo, camY.hi + camY.lo, span / io.DisplaySize.y, io.DisplaySize.x, io.DisplaySize.y};
        computeOverlays(c);
        ImDrawList* dl = ImGui::GetBackgroundDrawList();
        // axis labels
        const double step = gridStep();
        const bool dark = complexMode;
        ImU32 tc = dark ? IM_COL32(255, 255, 255, 230) : IM_COL32(60, 60, 60, 255);
        if (showAxes && step > 3e-6 * centerMag()) {
            ImVec2 o = toScreen(c, 0, 0);
            float ax = std::clamp(o.x, 4.0f, float(c.W) - 30), ay = std::clamp(o.y, 14.0f, float(c.H) - 70);
            for (double x = std::ceil((c.cx - c.W / 2 * c.s) / step) * step; x < c.cx + c.W / 2 * c.s; x += step) {
                if (std::fabs(x) < step * 1e-6) continue;
                char b[32]; std::snprintf(b, sizeof b, "%.6g", x);
                ImVec2 p = toScreen(c, x, 0);
                dl->AddText(ImVec2(p.x + 3, ay + 2), tc, b);
            }
            for (double y = std::ceil((c.cy - c.H / 2 * c.s) / step) * step; y < c.cy + c.H / 2 * c.s; y += step) {
                if (std::fabs(y) < step * 1e-6) continue;
                char b[32]; std::snprintf(b, sizeof b, "%.6g", y);
                ImVec2 p = toScreen(c, 0, y);
                dl->AddText(ImVec2(ax + 4, p.y - 14), tc, b);
            }
        }
        if (polarGrid && !complexMode && step > 3e-6 * centerMag()) {
            const ImVec2 o = toScreen(c, 0, 0);
            const double hw = c.W / 2 * c.s, hh = c.H / 2 * c.s;
            const double reach = std::hypot(std::fabs(c.cx) + hw, std::fabs(c.cy) + hh);
            const double nearest = std::hypot(std::max(std::fabs(c.cx) - hw, 0.0), std::max(std::fabs(c.cy) - hh, 0.0));
            const ImU32 g = IM_COL32(120, 90, 160, 70);
            int drawn = 0;
            for (double r = std::max(1.0, std::ceil(nearest / step)) * step; r <= reach && drawn < 100; r += step, ++drawn)
                dl->AddCircle(o, static_cast<float>(r / c.s), g, 256, 1.0f);
            for (int k = 0; k < 12; ++k) {
                const double a = k * std::acos(-1.0) / 6;
                dl->AddLine(o, toScreen(c, reach * std::cos(a), reach * std::sin(a)), g, 1.0f);
            }
        }
        for (size_t i = 0; i < overlays.size(); ++i) {
            const size_t o = ownerOf(i);
            if (o >= items.size() || !items[o].visible) continue;
            ImU32 col = ImGui::GetColorU32(items[o].color);
            for (auto& s : overlays[i].strips) dl->AddPolyline(s.data(), static_cast<int>(s.size()), col, 0, items[o].thick);
            for (auto& g : overlays[i].guides) dl->AddPolyline(g.data(), static_cast<int>(g.size()), (col & 0x00FFFFFF) | 0xA0000000, 0, 1.5f * uiScale);
            if (!overlays[i].label.empty()) {  // text on a light box, readable on any background
                const ImVec2 at = overlays[i].labelAt, size = ImGui::CalcTextSize(overlays[i].label.c_str());
                dl->AddRectFilled(ImVec2(at.x - 4, at.y - 2), ImVec2(at.x + size.x + 4, at.y + size.y + 2), IM_COL32(255, 255, 255, 220), 4.0f);
                dl->AddText(at, IM_COL32(30, 30, 30, 255), overlays[i].label.c_str());
            }
            for (auto& q : overlays[i].area) dl->AddQuadFilled(q[0], q[1], q[2], q[3], (col & 0x00FFFFFF) | 0x48000000);
            for (auto& q : overlays[i].field) dl->AddLine(q[0], q[1], (col & 0x00FFFFFF) | 0xA0000000, 1.2f * uiScale);
            for (auto& m : overlays[i].levels) {
                const ImVec2 size = ImGui::CalcTextSize(m.second.c_str()), at(m.first.x - size.x / 2, m.first.y - size.y / 2);
                dl->AddRectFilled(ImVec2(at.x - 2, at.y), ImVec2(at.x + size.x + 2, at.y + size.y), IM_COL32(255, 255, 255, 235), 3.0f);
                dl->AddText(at, col, m.second.c_str());
            }
            for (auto& p : overlays[i].trail) dl->AddCircleFilled(p, 2.0f, col);
            for (auto& m : overlays[i].marks) drawMark(dl, m);
            if (i < items.size())
                for (size_t k = 0; k < an.lines[i].points.size() + 1 && k < overlays[i].dots.size() && k < 200; ++k)
                    if (an.lines[i].type == calc::LT::Point && movable(i, k)) dl->AddCircle(overlays[i].dots[k], 9.0f * uiScale, (col & 0x00FFFFFF) | 0x80000000, 0, 1.5f);
            for (auto& d : overlays[i].dots) { dl->AddCircleFilled(d, 5.5f, col); dl->AddCircle(d, 5.5f, IM_COL32(255, 255, 255, 220), 0, 1.5f); }
        }
        for (auto& m : crossings) drawMark(dl, m);
        drawMouseTrace(c, dl);
    }

    // ============================================================================ vulkan =======
    void initVulkan() {
        createInstance();
        VK_CHECK(glfwCreateWindowSurface(instance, window, nullptr, &surface));
        pickPhysicalDevice();
        createDevice();
        createSwapchain();
        createRenderPass();
        createFramebuffers();
        createPipelineLayoutAndBuffers();
        createCommands();
        shaderc::Compiler comp;
        shaderc::CompileOptions o;
        o.SetTargetEnvironment(shaderc_target_env_vulkan, shaderc_env_version_vulkan_1_0);
        auto r = comp.CompileGlslToSpv(calc::vertexShaderSource(), shaderc_vertex_shader, "fullscreen.vert", o);
        if (r.GetCompilationStatus() != shaderc_compilation_status_success) throw std::runtime_error(r.GetErrorMessage());
        vertModule = makeModule(std::vector<uint32_t>(r.cbegin(), r.cend()));
        std::printf("GPU: %s | double precision: %s\n", gpuName.c_str(), hasF64 ? "yes" : "no");
    }
    void createInstance() {
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName = "Graphing Calculator";
        app.apiVersion = VK_API_VERSION_1_0;
        uint32_t n = 0;
        const char** exts = glfwGetRequiredInstanceExtensions(&n);
        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ci.pApplicationInfo = &app; ci.enabledExtensionCount = n; ci.ppEnabledExtensionNames = exts;
        VK_CHECK(vkCreateInstance(&ci, nullptr, &instance));
    }
    void pickPhysicalDevice() {
        uint32_t n = 0;
        vkEnumeratePhysicalDevices(instance, &n, nullptr);
        if (!n) throw std::runtime_error("No Vulkan devices found");
        std::vector<VkPhysicalDevice> devs(n);
        vkEnumeratePhysicalDevices(instance, &n, devs.data());
        int best = -1;
        for (auto d : devs) {
            uint32_t en = 0;
            vkEnumerateDeviceExtensionProperties(d, nullptr, &en, nullptr);
            std::vector<VkExtensionProperties> ext(en);
            vkEnumerateDeviceExtensionProperties(d, nullptr, &en, ext.data());
            bool sw = false;
            for (auto& e : ext) if (std::string(e.extensionName) == VK_KHR_SWAPCHAIN_EXTENSION_NAME) sw = true;
            if (!sw) continue;
            uint32_t qn = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(d, &qn, nullptr);
            std::vector<VkQueueFamilyProperties> qf(qn);
            vkGetPhysicalDeviceQueueFamilyProperties(d, &qn, qf.data());
            int fam = -1;
            for (uint32_t i = 0; i < qn; ++i) {
                VkBool32 pr = VK_FALSE;
                vkGetPhysicalDeviceSurfaceSupportKHR(d, i, surface, &pr);
                if ((qf[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && pr) { fam = int(i); break; }
            }
            if (fam < 0) continue;
            VkPhysicalDeviceProperties p; vkGetPhysicalDeviceProperties(d, &p);
            VkPhysicalDeviceFeatures f; vkGetPhysicalDeviceFeatures(d, &f);
            int score = (p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 1000 : 0) + (f.shaderFloat64 ? 100 : 0);
            if (score > best) { best = score; phys = d; queueFamily = uint32_t(fam); hasF64 = f.shaderFloat64 == VK_TRUE; gpuName = p.deviceName; }
        }
        if (!phys) throw std::runtime_error("No suitable GPU found");
    }
    void createDevice() {
        float prio = 1.0f;
        VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        q.queueFamilyIndex = queueFamily; q.queueCount = 1; q.pQueuePriorities = &prio;
        VkPhysicalDeviceFeatures f{};
        f.shaderFloat64 = hasF64 ? VK_TRUE : VK_FALSE;
        const char* ext = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
        VkDeviceCreateInfo ci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        ci.queueCreateInfoCount = 1; ci.pQueueCreateInfos = &q; ci.enabledExtensionCount = 1; ci.ppEnabledExtensionNames = &ext;
        ci.pEnabledFeatures = &f;
        VK_CHECK(vkCreateDevice(phys, &ci, nullptr, &device));
        vkGetDeviceQueue(device, queueFamily, 0, &queue);
    }
    void createSwapchain() {
        VkSurfaceCapabilitiesKHR caps;
        VK_CHECK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(phys, surface, &caps));
        if (scFormat == VK_FORMAT_UNDEFINED) {
            uint32_t n = 0;
            vkGetPhysicalDeviceSurfaceFormatsKHR(phys, surface, &n, nullptr);
            std::vector<VkSurfaceFormatKHR> fm(n);
            vkGetPhysicalDeviceSurfaceFormatsKHR(phys, surface, &n, fm.data());
            VkSurfaceFormatKHR pick = fm[0];
            for (auto& f : fm) if (f.format == VK_FORMAT_B8G8R8A8_UNORM && f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) pick = f;
            scFormat = pick.format; scColorSpace = pick.colorSpace;
        }
        if (caps.currentExtent.width != UINT32_MAX) scExtent = caps.currentExtent;
        else {
            int w, h; glfwGetFramebufferSize(window, &w, &h);
            scExtent.width = std::clamp<uint32_t>(w, caps.minImageExtent.width, caps.maxImageExtent.width);
            scExtent.height = std::clamp<uint32_t>(h, caps.minImageExtent.height, caps.maxImageExtent.height);
        }
        uint32_t count = caps.minImageCount + 1;
        if (caps.maxImageCount > 0) count = std::min(count, caps.maxImageCount);
        VkSwapchainCreateInfoKHR ci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        ci.surface = surface; ci.minImageCount = count; ci.imageFormat = scFormat; ci.imageColorSpace = scColorSpace;
        ci.imageExtent = scExtent; ci.imageArrayLayers = 1; ci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE; ci.preTransform = caps.currentTransform;
        ci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR; ci.presentMode = VK_PRESENT_MODE_FIFO_KHR; ci.clipped = VK_TRUE;
        VK_CHECK(vkCreateSwapchainKHR(device, &ci, nullptr, &swapchain));
        uint32_t n = 0;
        vkGetSwapchainImagesKHR(device, swapchain, &n, nullptr);
        scImages.resize(n);
        vkGetSwapchainImagesKHR(device, swapchain, &n, scImages.data());
        scViews.resize(n); renderFinished.resize(n);
        for (uint32_t i = 0; i < n; ++i) {
            VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            vi.image = scImages[i]; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = scFormat;
            vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            VK_CHECK(vkCreateImageView(device, &vi, nullptr, &scViews[i]));
            VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
            VK_CHECK(vkCreateSemaphore(device, &si, nullptr, &renderFinished[i]));
        }
    }
    void createRenderPass() {
        VkAttachmentDescription att{};
        att.format = scFormat; att.samples = VK_SAMPLE_COUNT_1_BIT;
        att.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        att.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED; att.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        VkAttachmentReference ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS; sub.colorAttachmentCount = 1; sub.pColorAttachments = &ref;
        VkSubpassDependency dep{};
        dep.srcSubpass = VK_SUBPASS_EXTERNAL; dep.dstSubpass = 0;
        dep.srcStageMask = dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        VkRenderPassCreateInfo ci{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        ci.attachmentCount = 1; ci.pAttachments = &att; ci.subpassCount = 1; ci.pSubpasses = &sub; ci.dependencyCount = 1; ci.pDependencies = &dep;
        VK_CHECK(vkCreateRenderPass(device, &ci, nullptr, &renderPass));
    }
    void createFramebuffers() {
        framebuffers.resize(scViews.size());
        for (size_t i = 0; i < scViews.size(); ++i) {
            VkFramebufferCreateInfo ci{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            ci.renderPass = renderPass; ci.attachmentCount = 1; ci.pAttachments = &scViews[i];
            ci.width = scExtent.width; ci.height = scExtent.height; ci.layers = 1;
            VK_CHECK(vkCreateFramebuffer(device, &ci, nullptr, &framebuffers[i]));
        }
    }
    uint32_t findMemType(uint32_t bits, VkMemoryPropertyFlags props) {
        VkPhysicalDeviceMemoryProperties mp;
        vkGetPhysicalDeviceMemoryProperties(phys, &mp);
        for (uint32_t i = 0; i < mp.memoryTypeCount; ++i)
            if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & props) == props) return i;
        throw std::runtime_error("no suitable memory type");
    }
    void createPipelineLayoutAndBuffers() {
        VkDescriptorSetLayoutBinding b{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
        VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        li.bindingCount = 1; li.pBindings = &b;
        VK_CHECK(vkCreateDescriptorSetLayout(device, &li, nullptr, &dsl));
        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pl.setLayoutCount = 1; pl.pSetLayouts = &dsl;
        VK_CHECK(vkCreatePipelineLayout(device, &pl, nullptr, &pipeLayout));
        VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, MAX_FRAMES};
        VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dp.maxSets = MAX_FRAMES; dp.poolSizeCount = 1; dp.pPoolSizes = &ps;
        VK_CHECK(vkCreateDescriptorPool(device, &dp, nullptr, &dpool));
        for (int i = 0; i < MAX_FRAMES; ++i) {
            VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
            bi.size = sizeof(UBO); bi.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT; bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
            VK_CHECK(vkCreateBuffer(device, &bi, nullptr, &ubo[i]));
            VkMemoryRequirements mr;
            vkGetBufferMemoryRequirements(device, ubo[i], &mr);
            VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
            ai.allocationSize = mr.size;
            ai.memoryTypeIndex = findMemType(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            VK_CHECK(vkAllocateMemory(device, &ai, nullptr, &uboMem[i]));
            VK_CHECK(vkBindBufferMemory(device, ubo[i], uboMem[i], 0));
            VK_CHECK(vkMapMemory(device, uboMem[i], 0, VK_WHOLE_SIZE, 0, &uboPtr[i]));
            std::memset(uboPtr[i], 0, sizeof(UBO));
            VkDescriptorSetAllocateInfo da{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
            da.descriptorPool = dpool; da.descriptorSetCount = 1; da.pSetLayouts = &dsl;
            VK_CHECK(vkAllocateDescriptorSets(device, &da, &dset[i]));
            VkDescriptorBufferInfo dbi{ubo[i], 0, sizeof(UBO)};
            VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            w.dstSet = dset[i]; w.dstBinding = 0; w.descriptorCount = 1; w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; w.pBufferInfo = &dbi;
            vkUpdateDescriptorSets(device, 1, &w, 0, nullptr);
        }
    }
    VkPipeline makePipeline(VkShaderModule frag) {
        VkPipelineShaderStageCreateInfo st[2]{};
        st[0] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}; st[0].stage = VK_SHADER_STAGE_VERTEX_BIT; st[0].module = vertModule; st[0].pName = "main";
        st[1] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}; st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT; st[1].module = frag; st[1].pName = "main";
        VkPipelineVertexInputStateCreateInfo vin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vp.viewportCount = 1; vp.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.polygonMode = VK_POLYGON_MODE_FILL; rs.cullMode = VK_CULL_MODE_NONE; rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE; rs.lineWidth = 1.0f;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState cba{};
        cba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount = 1; cb.pAttachments = &cba;
        VkDynamicState dyn[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        ds.dynamicStateCount = 2; ds.pDynamicStates = dyn;
        VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        ci.stageCount = 2; ci.pStages = st; ci.pVertexInputState = &vin; ci.pInputAssemblyState = &ia; ci.pViewportState = &vp;
        ci.pRasterizationState = &rs; ci.pMultisampleState = &ms; ci.pColorBlendState = &cb; ci.pDynamicState = &ds;
        ci.layout = pipeLayout; ci.renderPass = renderPass; ci.subpass = 0;
        VkPipeline p;
        VK_CHECK(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &ci, nullptr, &p));
        return p;
    }
    void createCommands() {
        VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT; pi.queueFamilyIndex = queueFamily;
        VK_CHECK(vkCreateCommandPool(device, &pi, nullptr, &cmdPool));
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandPool = cmdPool; ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; ai.commandBufferCount = MAX_FRAMES;
        VK_CHECK(vkAllocateCommandBuffers(device, &ai, cmdBufs));
        for (int i = 0; i < MAX_FRAMES; ++i) {
            VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
            VK_CHECK(vkCreateSemaphore(device, &si, nullptr, &imageAvailable[i]));
            VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
            fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
            VK_CHECK(vkCreateFence(device, &fi, nullptr, &inFlight[i]));
        }
    }
    void cleanupSwapchain() {
        for (auto s : renderFinished) vkDestroySemaphore(device, s, nullptr);
        for (auto f : framebuffers) vkDestroyFramebuffer(device, f, nullptr);
        for (auto v : scViews) vkDestroyImageView(device, v, nullptr);
        renderFinished.clear(); framebuffers.clear(); scViews.clear();
        if (swapchain) vkDestroySwapchainKHR(device, swapchain, nullptr);
        swapchain = VK_NULL_HANDLE;
    }
    void recreateSwapchain() {
        int w = 0, h = 0;
        glfwGetFramebufferSize(window, &w, &h);
        while (w == 0 || h == 0) { glfwWaitEvents(); glfwGetFramebufferSize(window, &w, &h); }
        vkDeviceWaitIdle(device);
        cleanupSwapchain(); createSwapchain(); createFramebuffers();
        wake = 3;
    }

    // ============================================================================ drawing ======
    void fillUBO(UBO& u, double now) {
        std::memset(&u, 0, sizeof u);
        double scale = span / fbH();
        u.viewf[0] = float(camX.hi); u.viewf[1] = float(camY.hi); u.viewf[2] = float(scale); u.viewf[3] = float(now);
        u.resv[0] = float(scExtent.width); u.resv[1] = float(scExtent.height); u.resv[2] = float(maxTerms); u.resv[3] = 100000.0f;
        bool gridOk = gridStep() > 3e-6 * centerMag();  // below float resolution the grid would be garbage
        u.gv[0] = float(gridStep()); u.gv[1] = (showGrid && gridOk) ? 1.f : 0.f; u.gv[2] = showAxes ? 1.f : 0.f;
        auto bits = [](double d, uint32_t* o) { uint64_t b; std::memcpy(&b, &d, 8); o[0] = uint32_t(b); o[1] = uint32_t(b >> 32); };
        bits(camX.hi, &u.cxb[0]); bits(camX.lo, &u.cxb[2]);
        bits(camY.hi, &u.cyb[0]); bits(camY.lo, &u.cyb[2]);
        bits(scale, u.scb);
        for (auto& kv : slots) {
            int k = kv.second;
            auto it = params.find(kv.first);
            if (it == params.end()) continue;
            u.P[k / 2][(k % 2) * 2] = float(it->second.v.real());
            u.P[k / 2][(k % 2) * 2 + 1] = float(it->second.v.imag());
        }
        if (complexMode) {
            if (fieldLine >= 0) {
                const Item& it = items[fieldLine];
                u.S[0][0] = float(it.style); u.S[0][1] = float(it.palette); u.S[0][2] = it.freq; u.S[0][3] = it.shift;
            }
        } else {
            for (size_t j = 0; j < relLines.size() && j < 16; ++j) {
                const Item& it = items[ownerOf(relLines[j])];
                const calc::LineInfo& owner = an.lines[ownerOf(relLines[j])];
                const bool nullcline = owner.system && owner.system->differential;  // faint: the solution curves stand out
                u.C[j][0] = it.color.x; u.C[j][1] = it.color.y; u.C[j][2] = it.color.z; u.C[j][3] = nullcline ? 0.3f : 1.0f;
                u.S[j][0] = it.thick;
            }
        }
    }

    void drawFrame(double now) {
        VK_CHECK(vkWaitForFences(device, 1, &inFlight[frame], VK_TRUE, UINT64_MAX));
        uint32_t idx;
        VkResult r = vkAcquireNextImageKHR(device, swapchain, UINT64_MAX, imageAvailable[frame], VK_NULL_HANDLE, &idx);
        if (r == VK_ERROR_OUT_OF_DATE_KHR) { recreateSwapchain(); return; }
        if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) throw std::runtime_error("vkAcquireNextImageKHR failed");
        VK_CHECK(vkResetFences(device, 1, &inFlight[frame]));
        usedTier = pickTier();
        fillUBO(*static_cast<UBO*>(uboPtr[frame]), now);

        VkCommandBuffer cmd = cmdBufs[frame];
        VK_CHECK(vkResetCommandBuffer(cmd, 0));
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        VK_CHECK(vkBeginCommandBuffer(cmd, &bi));
        VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        rp.renderPass = renderPass; rp.framebuffer = framebuffers[idx]; rp.renderArea = {{0, 0}, scExtent};
        vkCmdBeginRenderPass(cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);
        VkViewport vpt{0, 0, float(scExtent.width), float(scExtent.height), 0, 1};
        VkRect2D sc{{0, 0}, scExtent};
        vkCmdSetViewport(cmd, 0, 1, &vpt);
        vkCmdSetScissor(cmd, 0, 1, &sc);
        if (var[usedTier].pipe) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, var[usedTier].pipe);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeLayout, 0, 1, &dset[frame], 0, nullptr);
            vkCmdDraw(cmd, 3, 1, 0, 0);
        }
        ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), cmd);
        vkCmdEndRenderPass(cmd);
        VK_CHECK(vkEndCommandBuffer(cmd));
        VkPipelineStageFlags wait = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.waitSemaphoreCount = 1; si.pWaitSemaphores = &imageAvailable[frame]; si.pWaitDstStageMask = &wait;
        si.commandBufferCount = 1; si.pCommandBuffers = &cmd; si.signalSemaphoreCount = 1; si.pSignalSemaphores = &renderFinished[idx];
        VK_CHECK(vkQueueSubmit(queue, 1, &si, inFlight[frame]));
        VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        pi.waitSemaphoreCount = 1; pi.pWaitSemaphores = &renderFinished[idx]; pi.swapchainCount = 1; pi.pSwapchains = &swapchain; pi.pImageIndices = &idx;
        r = vkQueuePresentKHR(queue, &pi);
        if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR || framebufferResized) { framebufferResized = false; recreateSwapchain(); }
        else if (r != VK_SUCCESS) throw std::runtime_error("vkQueuePresentKHR failed");
        frame = (frame + 1) % MAX_FRAMES;
    }

    void loop() {
        double last = glfwGetTime();
        bool wasIdle = true;
        while (!glfwWindowShouldClose(window)) {
            if (animating || wake > 0 || docDirty || pendingBuild) {
                if (pendingBuild && wake <= 0 && !animating) glfwWaitEventsTimeout(0.1); else glfwPollEvents();
            } else glfwWaitEvents();
            int w, h;
            glfwGetFramebufferSize(window, &w, &h);
            if (w == 0 || h == 0) { glfwWaitEvents(); continue; }
            double now = glfwGetTime();
            maybeBuild(now);
            if (!animating && wake <= 0 && !docDirty) { wasIdle = true; continue; }
            double dt = wasIdle ? 1.0 / 60.0 : std::min(now - last, 0.1);
            last = now; wasIdle = false;
            frameMs = frameMs * 0.8 + dt * 1000.0 * 0.2;
            ImGui_ImplVulkan_NewFrame();
            ImGui_ImplGlfw_NewFrame();
            ImGui::NewFrame();
            update(dt);
            if (stepAnimations(dt)) animating = true;
            buildSidebar();
            buildBottomBar();
            if (docDirty) reanalyze();
            drawOverlays();
            ImGui::Render();
            maybeBuild(glfwGetTime());
            drawFrame(now);
            if (wake > 0) --wake;
        }
        vkDeviceWaitIdle(device);
    }

    void cleanup() {
        if (device) vkDeviceWaitIdle(device);
        if (imguiReady) { ImGui_ImplVulkan_Shutdown(); ImGui_ImplGlfw_Shutdown(); ImGui::DestroyContext(); imguiReady = false; }
        if (device) {
            if (imguiPool) vkDestroyDescriptorPool(device, imguiPool, nullptr);
            for (auto& v : var) if (v.pipe) vkDestroyPipeline(device, v.pipe, nullptr);
            if (vertModule) vkDestroyShaderModule(device, vertModule, nullptr);
            for (int i = 0; i < MAX_FRAMES; ++i) {
                if (imageAvailable[i]) vkDestroySemaphore(device, imageAvailable[i], nullptr);
                if (inFlight[i]) vkDestroyFence(device, inFlight[i], nullptr);
                if (uboMem[i]) { vkUnmapMemory(device, uboMem[i]); vkFreeMemory(device, uboMem[i], nullptr); }
                if (ubo[i]) vkDestroyBuffer(device, ubo[i], nullptr);
            }
            if (dpool) vkDestroyDescriptorPool(device, dpool, nullptr);
            if (cmdPool) vkDestroyCommandPool(device, cmdPool, nullptr);
            if (pipeLayout) vkDestroyPipelineLayout(device, pipeLayout, nullptr);
            if (dsl) vkDestroyDescriptorSetLayout(device, dsl, nullptr);
            cleanupSwapchain();
            if (renderPass) vkDestroyRenderPass(device, renderPass, nullptr);
            vkDestroyDevice(device, nullptr);
            device = VK_NULL_HANDLE;
        }
        if (surface) { vkDestroySurfaceKHR(instance, surface, nullptr); surface = VK_NULL_HANDLE; }
        if (instance) { vkDestroyInstance(instance, nullptr); instance = VK_NULL_HANDLE; }
        if (window) { glfwDestroyWindow(window); window = nullptr; glfwTerminate(); }
    }
};
}  // namespace

int main(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--example") o.example = next();
        else if (a == "--mode") o.mode = next();
        else if (a == "--polar-grid") o.polarGrid = true;
        else if (a == "--common-region") o.commonRegion = true;
        else if (a == "--corners") o.corners = true;
        else if (a == "--key-points") o.keyPoints = true;
        else if (a == "--intersections") o.intersections = true;
        else if (a == "--tier") o.tier = next();
        else if (a == "--expr") o.exprs.push_back(next());
        else if (a == "--re") { o.re = ddParse(next()); o.hasRe = true; }
        else if (a == "--im") { o.im = ddParse(next()); o.hasIm = true; }
        else if (a == "--span") { o.span = std::atof(next()); o.hasSpan = o.span > 0; }
    }
    try {
        App app(o);
        app.run();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Fatal: %s\n", e.what());
#ifdef _WIN32
        MessageBoxA(nullptr, e.what(), "Graphing Calculator", MB_ICONERROR);
#endif
        return 1;
    }
    return 0;
}
