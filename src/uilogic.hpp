// Small rules of the user interface that need no window: search, scale and panel limits.
#pragma once
#include <algorithm>
#include <cctype>
#include <sstream>
#include <string>

namespace uilogic {
inline std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
// every word of the query is somewhere in the text; the case does not matter
inline bool matches(const std::string& query, const std::string& text) {
    const std::string where = lower(text);
    std::istringstream words(lower(query));
    for (std::string w; words >> w;)
        if (where.find(w) == std::string::npos) return false;
    return true;
}
constexpr float MIN_SCALE = 0.7f, MAX_SCALE = 2.0f, MIN_PANEL = 300.0f, DEFAULT_PANEL = 430.0f;
inline float clampScale(float s) { return std::clamp(s, MIN_SCALE, MAX_SCALE); }
// panel width in unscaled units; `window` is the window width in the same units. Some graph always stays visible.
inline float clampPanel(float w, float window) { return std::clamp(w, MIN_PANEL, std::max(MIN_PANEL, window * 0.7f)); }
}  // namespace uilogic
