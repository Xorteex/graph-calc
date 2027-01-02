// A graph file: a JSON array with one object that holds the mode, the graph settings, the sliders and the lines.
// The old form, an array of LaTeX strings, also loads.
#pragma once
#include <array>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace graphfile {
constexpr size_t MAX_BYTES = 1 << 20, MAX_LINES = 500;

struct Line {
    std::string latex;
    bool hasColor = false;
    std::array<float, 3> color{};
    float width = 2.5f;
    bool visible = true;
    int style = 0, palette = 0;                  // complex field
    float frequency = 0.03f, hue = 0.0f;
    double tmin = 0.0, tmax = 6.283185307179586;  // t or theta
    bool autoRange = true;
    bool zerosPoles = false, contour = true;      // complex analysis
    bool point = false, tangent = false, normal = false;  // moving point
    double pointValue = 0, pointTime = 4.0;
    int pointMode = 0;                            // calc::AnimMode
    bool connect = false, table = false;
    double tableStart = -5, tableStep = 1;
    int fit = 0, numberFormat = 0;
    bool keyPoints = false, shadeArea = true, phasePortrait = false, countSolutions = false, series = false;
    int seriesTerms = 20;
    double seriesX = 0.5;
};
struct Parameter {  // a slider
    double value = 1, min = -10, max = 10, time = 4.0;
    int mode = 0;   // calc::AnimMode
};
struct GraphSettings {
    bool grid = true, axes = true, polarGrid = false, mouseTrace = true, commonRegion = false, corners = false, intersections = false;
    int maxTerms = 2000;
};
struct View {
    double x = 0, xLow = 0, y = 0, yLow = 0, span = 10;  // xLow, yLow: the extra digits of a deep zoom
};
struct Graph {
    int mode = -1;  // 0 real, 1 complex, -1 the file does not say
    bool hasSettings = false, hasView = false;
    GraphSettings settings;
    View view;
    std::map<std::string, Parameter> parameters;
    std::vector<Line> lines;
};

std::string toJson(const Graph& g);  // blank lines are left out
// false: `error` says why, and `out` does not change
bool fromJson(const std::string& text, Graph& out, std::string& error);
bool load(const std::filesystem::path& file, Graph& out, std::string& error);
bool save(const std::filesystem::path& file, const Graph& g, std::string& error);
// For a file without a mode: complex if a line uses z or i as a free letter, or integrates over dz.
bool needsComplexMode(const std::vector<std::string>& lines);
std::filesystem::path withExtension(std::filesystem::path file);  // adds .json to a name without an extension
std::filesystem::path userFolder();  // Documents/graphcalc; empty if unknown
}  // namespace graphfile
