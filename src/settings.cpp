#include "settings.hpp"

#include <cmath>
#include <cstdlib>
#include <fstream>
#include <locale>
#include <sstream>
#include <tuple>

#include "json.hpp"
#include "uilogic.hpp"

namespace settings {
namespace {
auto all(const Settings& s) {
    return std::tie(s.dark, s.sidePanel, s.latexSource, s.scale, s.panelWidth, s.zoomSmoothing, s.complexMode, s.grid, s.axes, s.polarGrid,
                    s.mouseTrace, s.commonRegion, s.corners, s.intersections, s.maxTerms, s.windowWidth, s.windowHeight, s.maximized);
}
// one list of the names, for both directions
template <class S, class Flag, class Real, class Whole>
void fields(S& s, Flag flag, Real real, Whole whole) {
    flag("dark", s.dark);
    flag("sidePanel", s.sidePanel);
    flag("latexSource", s.latexSource);
    real("scale", s.scale, uilogic::MIN_SCALE, uilogic::MAX_SCALE);
    real("panelWidth", s.panelWidth, uilogic::MIN_PANEL, 4000.0f);
    real("zoomSmoothing", s.zoomSmoothing, 0.0f, 30.0f);
    flag("complexMode", s.complexMode);
    flag("grid", s.grid);
    flag("axes", s.axes);
    flag("polarGrid", s.polarGrid);
    flag("mouseTrace", s.mouseTrace);
    flag("commonRegion", s.commonRegion);
    flag("corners", s.corners);
    flag("intersections", s.intersections);
    whole("maxTerms", s.maxTerms, 10, 1000000);
    whole("windowWidth", s.windowWidth, 640, 16384);
    whole("windowHeight", s.windowHeight, 480, 16384);
    flag("maximized", s.maximized);
}

}  // namespace

bool operator==(const Settings& a, const Settings& b) { return all(a) == all(b); }

std::string toJson(const Settings& s) {
    std::ostringstream o;
    o.imbue(std::locale::classic());
    o.precision(9);  // a float reads back as the same value
    const char* comma = "\n";
    auto put = [&](const char* name) -> std::ostream& {
        o << comma << "  \"" << name << "\": ";
        comma = ",\n";
        return o;
    };
    o << "{";
    fields(s, [&](const char* n, bool v) { put(n) << (v ? "true" : "false"); },
           [&](const char* n, float v, float, float) { put(n) << v; }, [&](const char* n, int v, int, int) { put(n) << v; });
    o << "\n}\n";
    return o.str();
}

bool fromJson(const std::string& text, Settings& out) {
    json::Value root;
    if (!json::parse(text, root) || root.type != json::Value::Object) return false;
    fields(out, [&](const char* n, bool& v) { json::read(root, n, v); },
           [&](const char* n, float& v, float lo, float hi) { json::read(root, n, v, lo, hi); },
           [&](const char* n, int& v, int lo, int hi) { json::read(root, n, v, lo, hi); });
    return true;
}

Settings load(const std::filesystem::path& file) {
    Settings s;
    std::ifstream in(file, std::ios::binary);
    if (!in) return s;
    std::string text(1 << 16, '\0');  // the file is small; a huge one is not ours
    in.read(&text[0], static_cast<std::streamsize>(text.size()));
    text.resize(static_cast<size_t>(in.gcount()));
    if (text.rfind("\xef\xbb\xbf", 0) == 0) text.erase(0, 3);  // some editors add this mark
    fromJson(text, s);
    return s;
}

bool save(const std::filesystem::path& file, const Settings& s) {
    if (file.empty()) return false;
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    std::filesystem::path part = file;
    part += ".tmp";
    {
        std::ofstream out(part, std::ios::binary | std::ios::trunc);
        out << toJson(s);
        out.close();
        if (!out) return false;
    }
    std::filesystem::rename(part, file, ec);  // replaces the old file in one step
    if (ec) std::filesystem::remove(part, ec);
    return load(file) == s;
}

std::filesystem::path userFile() {
#ifdef _WIN32
    const wchar_t* base = _wgetenv(L"APPDATA");
    if (!base || !*base) return {};
    return std::filesystem::path(base) / "graphcalc" / "settings.json";
#else
    const char* config = std::getenv("XDG_CONFIG_HOME");
    if (config && *config) return std::filesystem::path(config) / "graphcalc" / "settings.json";
    const char* home = std::getenv("HOME");
    if (!home || !*home) return {};
    return std::filesystem::path(home) / ".config" / "graphcalc" / "settings.json";
#endif
}
}  // namespace settings
