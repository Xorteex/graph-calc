#include "widgets.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace ui {
const Palette& palette(bool dark) {
    static const Palette light = {IM_COL32(255, 255, 255, 255), IM_COL32(238, 241, 246, 255), IM_COL32(255, 255, 255, 255),
                                  IM_COL32(166, 177, 194, 255), IM_COL32(36, 99, 171, 255),   IM_COL32(24, 32, 44, 255),
                                  IM_COL32(94, 105, 122, 255),  IM_COL32(184, 28, 28, 255),   IM_COL32(255, 255, 255, 232),
                                  IM_COL32(60, 60, 60, 255)};
    static const Palette night = {IM_COL32(39, 47, 59, 255),    IM_COL32(27, 33, 42, 255),    IM_COL32(20, 25, 33, 255),
                                  IM_COL32(82, 96, 116, 255),   IM_COL32(108, 170, 242, 255), IM_COL32(230, 235, 242, 255),
                                  IM_COL32(155, 167, 184, 255), IM_COL32(255, 128, 120, 255), IM_COL32(30, 37, 47, 235),
                                  IM_COL32(205, 212, 222, 255)};
    return dark ? night : light;
}

void applyStyle(bool dark, float scale) {
    ImGuiStyle& st = ImGui::GetStyle();
    st = ImGuiStyle();
    if (dark) ImGui::StyleColorsDark();
    else ImGui::StyleColorsLight();
    st.WindowRounding = 0;
    st.ChildRounding = 8;
    st.PopupRounding = 8;
    st.FrameRounding = 5;
    st.GrabRounding = 4;
    st.WindowBorderSize = 1;
    st.ChildBorderSize = 1;
    st.PopupBorderSize = 1;
    st.FrameBorderSize = 1;
    st.ItemSpacing = ImVec2(8, 7);
    st.FramePadding = ImVec2(9, 5);
    st.WindowPadding = ImVec2(10, 10);
    st.GrabMinSize = 14;
    const Palette& p = palette(dark);
    auto v = [](ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); };
    auto mix = [&](ImU32 a, float t) {  // `a` over the card color
        const ImVec4 x = v(a), y = v(p.card);
        return ImVec4(y.x + (x.x - y.x) * t, y.y + (x.y - y.y) * t, y.z + (x.z - y.z) * t, 1.0f);
    };
    ImVec4* c = st.Colors;
    c[ImGuiCol_Text] = v(p.ink);
    c[ImGuiCol_TextDisabled] = v(p.muted);
    c[ImGuiCol_WindowBg] = v(p.field);  // the panel is darker (light theme) than the cards on it
    c[ImGuiCol_ChildBg] = v(p.card);
    c[ImGuiCol_PopupBg] = v(p.card);
    c[ImGuiCol_Border] = v(p.border);
    c[ImGuiCol_Separator] = v(p.border);
    c[ImGuiCol_FrameBg] = v(p.field);
    c[ImGuiCol_FrameBgHovered] = mix(p.accent, 0.14f);
    c[ImGuiCol_FrameBgActive] = mix(p.accent, 0.24f);
    c[ImGuiCol_Button] = mix(p.accent, 0.18f);
    c[ImGuiCol_ButtonHovered] = mix(p.accent, 0.34f);
    c[ImGuiCol_ButtonActive] = mix(p.accent, 0.50f);
    c[ImGuiCol_Header] = mix(p.accent, 0.22f);
    c[ImGuiCol_HeaderHovered] = mix(p.accent, 0.30f);
    c[ImGuiCol_HeaderActive] = mix(p.accent, 0.42f);
    c[ImGuiCol_SliderGrab] = v(p.accent);
    c[ImGuiCol_SliderGrabActive] = v(p.accent);
    c[ImGuiCol_CheckMark] = v(p.accent);
    st.ScaleAllSizes(scale);
}

bool toggle(const char* label, bool* value) {
    const ImGuiStyle& st = ImGui::GetStyle();
    const float h = ImGui::GetFontSize(), w = h * 1.8f, row = ImGui::GetFrameHeight();
    const ImVec2 text = ImGui::CalcTextSize(label, nullptr, true), at = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton(label, ImVec2(w + (text.x > 0 ? st.ItemInnerSpacing.x + text.x : 0), row));
    if (clicked) *value = !*value;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float y = at.y + (row - h) / 2, r = h / 2;
    const ImU32 track = ImGui::GetColorU32(*value ? ImGuiCol_SliderGrab : ImGuiCol_FrameBg);
    dl->AddRectFilled(ImVec2(at.x, y), ImVec2(at.x + w, y + h), track, r);
    dl->AddRect(ImVec2(at.x, y), ImVec2(at.x + w, y + h), ImGui::GetColorU32(ImGui::IsItemHovered() ? ImGuiCol_SliderGrab : ImGuiCol_Border), r);
    const float knob = *value ? at.x + w - r : at.x + r;
    dl->AddCircleFilled(ImVec2(knob, y + r), r * 0.72f, *value ? IM_COL32(255, 255, 255, 255) : ImGui::GetColorU32(ImGuiCol_TextDisabled));
    if (text.x > 0)
        dl->AddText(ImVec2(at.x + w + st.ItemInnerSpacing.x, at.y + (row - text.y) / 2), ImGui::GetColorU32(ImGuiCol_Text), label,
                    std::strstr(label, "##"));
    return clicked;
}

bool slider(const char* id, float* value, float lo, float hi, float width, const char* format, bool logarithmic) {
    const ImGuiStyle& st = ImGui::GetStyle();
    const float row = ImGui::GetFrameHeight(), r = ImGui::GetFontSize() * 0.42f;
    if (width <= 0) width = ImGui::GetContentRegionAvail().x;
    char text[64] = "";
    float textWidth = 0;
    if (format) {
        std::snprintf(text, sizeof text, format, *value);
        char widest[64];  // room for the longest value, so that the track does not move
        std::snprintf(widest, sizeof widest, format, -std::fmax(std::fabs(lo), std::fabs(hi)));
        textWidth = ImGui::CalcTextSize(widest).x + st.ItemInnerSpacing.x;
    }
    const float track = std::fmax(width - textWidth, 6 * r);
    logarithmic = logarithmic && lo > 0 && hi > lo;
    auto part = [&](float v) {
        if (!(hi > lo)) return 0.0f;
        const float t = logarithmic ? std::log(std::fmax(v, lo) / lo) / std::log(hi / lo) : (v - lo) / (hi - lo);
        return t < 0 ? 0.0f : t > 1 ? 1.0f : t;
    };
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(id, ImVec2(track + textWidth, row));
    bool changed = false;
    if (ImGui::IsItemActive()) {
        float t = (ImGui::GetIO().MousePos.x - at.x - r) / (track - 2 * r);
        t = t < 0 ? 0.0f : t > 1 ? 1.0f : t;
        const float v = logarithmic ? lo * std::pow(hi / lo, t) : lo + (hi - lo) * t;
        changed = v != *value;
        *value = v;
    }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float y = at.y + row / 2, thick = r * 0.6f, x = at.x + r + part(*value) * (track - 2 * r);
    dl->AddRectFilled(ImVec2(at.x, y - thick / 2), ImVec2(at.x + track, y + thick / 2), ImGui::GetColorU32(ImGuiCol_Border), thick);
    dl->AddRectFilled(ImVec2(at.x, y - thick / 2), ImVec2(x, y + thick / 2), ImGui::GetColorU32(ImGuiCol_SliderGrab), thick);
    const bool hot = ImGui::IsItemHovered() || ImGui::IsItemActive();
    dl->AddCircleFilled(ImVec2(x, y), hot ? r * 1.2f : r, ImGui::GetColorU32(ImGuiCol_SliderGrab));
    dl->AddCircleFilled(ImVec2(x, y), r * 0.45f, ImGui::GetColorU32(ImGuiCol_ChildBg));
    if (format)
        dl->AddText(ImVec2(at.x + track + st.ItemInnerSpacing.x, at.y + (row - ImGui::GetFontSize()) / 2), ImGui::GetColorU32(ImGuiCol_Text), text);
    return changed;
}

void divider() {
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
}

void heading(const char* text) {
    ImGui::Spacing();
    ImGui::TextDisabled("%s", text);
    ImGui::Separator();
}
}  // namespace ui
