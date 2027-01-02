// The settings that stay after the program closes, in a small JSON file. No window and no ImGui.
#pragma once
#include <filesystem>
#include <string>

namespace settings {
struct Settings {
    bool dark = false, sidePanel = true, latexSource = false;
    float scale = 1.0f, panelWidth = 430.0f, zoomSmoothing = 10.0f;
    bool complexMode = true;  // the first start shows the Mandelbrot set
    bool grid = true, axes = true, polarGrid = false, mouseTrace = true;
    bool commonRegion = false, corners = false, intersections = false;
    int maxTerms = 2000;
    int windowWidth = 1440, windowHeight = 840;
    bool maximized = false;
};
bool operator==(const Settings& a, const Settings& b);
inline bool operator!=(const Settings& a, const Settings& b) { return !(a == b); }

std::string toJson(const Settings& s);
// A missing or incorrect value keeps its default. Text that is not a JSON object gives all defaults and `false`.
bool fromJson(const std::string& text, Settings& out);
Settings load(const std::filesystem::path& file);
bool save(const std::filesystem::path& file, const Settings& s);  // makes the folder; never leaves half a file
std::filesystem::path userFile();  // %APPDATA%\graphcalc on Windows, ~/.config/graphcalc on Linux; empty if unknown
}  // namespace settings
