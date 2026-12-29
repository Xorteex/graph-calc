// Offscreen check of the math editor view (no GPU, no window): loads the project fonts exactly like main.cpp initImGui,
// draws a list of LaTeX lines with mathview and rasterizes the ImGui draw lists in software to a PPM image.
//   g++ -std=c++17 -Isrc -I<imgui> tools/render_editor.cpp src/mathview.cpp src/typeset.cpp src/mathedit.cpp \
//       <imgui>/imgui.cpp <imgui>/imgui_draw.cpp <imgui>/imgui_tables.cpp <imgui>/imgui_widgets.cpp -o render_editor
//   ./render_editor fonts out.ppm [scale]      (convert: python3 -c "from PIL import Image; Image.open('out.ppm').save('out.png')")
// The image is a quick visual regression check for layout (limits, spacing, glyph choice); thin lines look dashed (crude rasterizer).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "imgui.h"
#include "mathedit.hpp"
#include "mathview.hpp"
#include "typeset.hpp"

namespace fs_ = std::filesystem;
static std::string lower(std::string s) { for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }
static fs_::path findMathFont(const fs_::path& dir) {  // same rule as main.cpp
    std::error_code ec;
    for (auto& e : fs_::directory_iterator(dir, ec)) {
        std::string n = lower(e.path().filename().string()), ext = lower(e.path().extension().string());
        if (n.find("latin") != std::string::npos && n.find("math") != std::string::npos && (ext == ".otf" || ext == ".ttf")) return e.path();
    }
    return {};
}

int main(int argc, char** argv) {
    const fs_::path dir = argc > 1 ? argv[1] : "fonts";
    const std::string out = argc > 2 ? argv[2] : "editor.ppm";
    const float S = argc > 3 ? static_cast<float>(std::atof(argv[3])) : 2.0f;
    const int W = static_cast<int>(560 * S), H = static_cast<int>(820 * S);
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(static_cast<float>(W), static_cast<float>(H));
    static ImVector<ImWchar> ranges;
    ImFontGlyphRangesBuilder b;
    b.AddRanges(io.Fonts->GetGlyphRangesDefault());
    static const ImWchar extra[] = {0x0370, 0x03FF, 0x2190, 0x22FF, 0};
    b.AddRanges(extra);
    b.BuildRanges(&ranges);
    auto load = [&](const char* name, float px, const ImWchar* r) { return io.Fonts->AddFontFromFileTTF((dir / name).string().c_str(), px, nullptr, r); };
    ImFont* ui = load("Lato-Regular.ttf", 16 * S, ranges.Data);
    typeset::fontUp = load("STIXTwoText-Regular.ttf", 19 * S, ranges.Data);
    typeset::fontIt = load("STIXTwoText-Italic.ttf", 19 * S, ranges.Data);
    static const ImWchar opR[] = {0x03A0, 0x03A0, 0x03A3, 0x03A3, 0}, symR[] = {0x222B, 0x222B, 0};
    typeset::fontOp = load("STIXTwoText-Regular.ttf", 34 * S, opR);
    typeset::fontOpSym = load("Lato-Regular.ttf", 44 * S, symR);
    const fs_::path mp = findMathFont(dir);
    if (!mp.empty()) {
        static const ImWchar mathR[] = {0x2190, 0x22FF, 0x27E8, 0x27E9, 0x2A00, 0x2AFF, 0}, mathOpR[] = {0x220F, 0x220F, 0x2211, 0x2211, 0x222B, 0x2233, 0x2A0C, 0x2A0C, 0};
        typeset::fontMath = io.Fonts->AddFontFromFileTTF(mp.string().c_str(), 19 * S, nullptr, mathR);
        typeset::fontOpMath = io.Fonts->AddFontFromFileTTF(mp.string().c_str(), 44 * S, nullptr, mathOpR);
    }
    typeset::fontSym = ui;
    typeset::greekFont = true;
    io.FontDefault = ui;
    std::printf("math font: %s\n", mp.empty() ? "(none, Lato fallback)" : mp.filename().string().c_str());
    unsigned char* px;
    int tw, th;
    io.Fonts->GetTexDataAsRGBA32(&px, &tw, &th);
    ImGui::NewFrame();
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const std::vector<std::string> lines = {
        "\\sum_{n=1}^{\\infty}\\frac{1}{n^{2}}",
        "\\prod_{n=1}^{\\infty}\\left(1-\\frac{1}{n^{2}}\\right)",
        "\\int_{0}^{1}x^{2}\\,dx",
        "\\int_{-\\infty}^{\\infty}e^{-x^{2}}dx",
        "\\int_{0}^{1}\\int_{0}^{x}y\\,dy\\,dx",
        "\\lim_{x\\to 0}\\frac{\\sin x}{x}",
        "\\lim_{x\\to 0^{+}}\\frac{1}{x}",
        "\\frac{d}{dx}\\sin x+\\frac{\\partial}{\\partial y}x^{2}y",
        "y\\le x-1\\ \\ x\\ge 2\\ \\ a\\ne b\\ \\ \\infty",
        "y=\\left\\{x<0:-x,0\\le x<2:\\frac{x^{2}}{2},2\\right\\}",
        "y=\\sin x\\left\\{0<x<6\\right\\}",
        "\\left[i^{2}\\operatorname{for}i\\in\\left[1...5\\right]\\right]",
        "\\begin{system}x^{2}+y^{2}=25\\\\y=\\frac{x}{2}+1\\\\x>0\\end{system}",
        "\\oint_{|z|=1}\\frac{1}{z}\\,dz\\ \\iint_{D}f\\,dA\\ \\iiint_{V}g\\,dV\\ \\nabla\\cdot F",
        "\\operatorname{approx}\\left(L\\left[2\\right],\\operatorname{median}\\left(L\\right),3\\right)",
    };
    const float fsz = 17 * S;
    float y = 12 * S;
    for (auto& l : lines) {
        mathedit::Doc d;
        d.setLatex(l);
        auto sz = mathview::measure(d, fsz);
        mathview::draw(dl, d, 16 * S, y + sz.asc + 4 * S, fsz, IM_COL32(30, 30, 30, 255), false, nullptr);
        y += sz.asc + sz.desc + 14 * S;
    }
    ImGui::Render();
    ImDrawData* dd = ImGui::GetDrawData();
    std::vector<unsigned char> fb(static_cast<size_t>(W) * H * 3, 255);
    for (int n = 0; n < dd->CmdListsCount; ++n) {
        const ImDrawList* L = dd->CmdLists[n];
        for (const ImDrawCmd& c : L->CmdBuffer)
            for (unsigned i = 0; i + 2 < c.ElemCount; i += 3) {
                ImDrawVert v[3];
                for (int k = 0; k < 3; ++k) v[k] = L->VtxBuffer[L->IdxBuffer[c.IdxOffset + i + k] + c.VtxOffset];
                float den = (v[1].pos.y - v[2].pos.y) * (v[0].pos.x - v[2].pos.x) + (v[2].pos.x - v[1].pos.x) * (v[0].pos.y - v[2].pos.y);
                if (std::fabs(den) < 1e-9f) continue;
                int x0 = std::max(0, (int)std::floor(std::min({v[0].pos.x, v[1].pos.x, v[2].pos.x}))), x1 = std::min(W - 1, (int)std::ceil(std::max({v[0].pos.x, v[1].pos.x, v[2].pos.x})));
                int y0 = std::max(0, (int)std::floor(std::min({v[0].pos.y, v[1].pos.y, v[2].pos.y}))), y1 = std::min(H - 1, (int)std::ceil(std::max({v[0].pos.y, v[1].pos.y, v[2].pos.y})));
                for (int yy = y0; yy <= y1; ++yy)
                    for (int xx = x0; xx <= x1; ++xx) {
                        float X = xx + 0.5f, Y = yy + 0.5f;
                        float a = ((v[1].pos.y - v[2].pos.y) * (X - v[2].pos.x) + (v[2].pos.x - v[1].pos.x) * (Y - v[2].pos.y)) / den;
                        float bb = ((v[2].pos.y - v[0].pos.y) * (X - v[2].pos.x) + (v[0].pos.x - v[2].pos.x) * (Y - v[2].pos.y)) / den, cc = 1 - a - bb;
                        if (a < -1e-4f || bb < -1e-4f || cc < -1e-4f || X < c.ClipRect.x || X >= c.ClipRect.z || Y < c.ClipRect.y || Y >= c.ClipRect.w) continue;
                        float u = a * v[0].uv.x + bb * v[1].uv.x + cc * v[2].uv.x, vv = a * v[0].uv.y + bb * v[1].uv.y + cc * v[2].uv.y;
                        const unsigned char* t = px + (std::clamp((int)(vv * th), 0, th - 1) * tw + std::clamp((int)(u * tw), 0, tw - 1)) * 4;
                        unsigned col = v[0].col;
                        float al = ((col >> 24) & 255) / 255.f * t[3] / 255.f;
                        unsigned char* o = &fb[(static_cast<size_t>(yy) * W + xx) * 3];
                        for (int k = 0; k < 3; ++k) o[k] = static_cast<unsigned char>(o[k] * (1 - al) + ((col >> (8 * k)) & 255) * t[k] / 255.f * al);
                    }
            }
    }
    FILE* f = std::fopen(out.c_str(), "wb");
    std::fprintf(f, "P6\n%d %d\n255\n", W, H);
    std::fwrite(fb.data(), 1, fb.size(), f);
    std::fclose(f);
}
