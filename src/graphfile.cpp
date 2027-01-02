#include "graphfile.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <set>
#include <sstream>

#include "calc.hpp"
#include "cases.hpp"
#include "json.hpp"

namespace graphfile {
namespace {
bool blank(const std::string& s) { return s.find_first_not_of(" \t\r\n") == std::string::npos; }

bool usesComplex(const calc::Node& n, std::set<std::string> bound) {
    using calc::K;
    if (n.k == K::PathInt) {
        if (n.name == "dz" || n.name == "res") return true;
        for (const char* v : {"t", "x", "y", "z"}) bound.insert(v);
    }
    if (n.k == K::RegionInt || n.k == K::Solve)  // the unknowns, such as "x,y,z"
        for (char c : n.name)
            if (c != ',') bound.insert(std::string(1, c));
    if (n.k == K::Var) return (n.name == "z" || n.name == "i") && !bound.count(n.name);
    if (n.k == K::Deriv && n.name == "z") return true;
    const bool binder = n.k == K::Sum || n.k == K::Prod || n.k == K::Iter || n.k == K::Esc || n.k == K::Int || n.k == K::Limit ||
                        n.k == K::Search || n.k == K::For;
    for (size_t k = 0; k < n.a.size(); ++k) {
        std::set<std::string> inner = bound;
        if (binder && k == (n.k == K::For ? 0 : n.a.size() - 1)) inner.insert(n.name);
        if (usesComplex(*n.a[k], inner)) return true;
    }
    return false;
}
}  // namespace

namespace {
using json::num;
using json::Value;
const char* MODES[] = {"loop", "pingpong", "once"};
const char* flag(bool b) { return b ? "true" : "false"; }

void readAnimation(const Value& o, int& mode, double& time) {
    const Value* m = o.get("mode");
    for (int k = 0; k < 3; ++k)
        if (m && m->type == Value::String && m->text == MODES[k]) mode = k;
    json::read(o, "time", time, 0.5, 3600);
}
const Value* object(const Value& o, const char* key) {
    const Value* x = o.get(key);
    return x && x->type == Value::Object ? x : nullptr;
}

bool readLine(const Value& o, Line& l) {
    const Value* latex = o.get("latex");
    if (!latex || latex->type != Value::String) return false;
    l.latex = latex->text;
    const Value* c = o.get("color");
    if (c && c->type == Value::Array && c->items.size() == 3 &&
        c->items[0].type == Value::Number && c->items[1].type == Value::Number && c->items[2].type == Value::Number) {
        l.hasColor = true;
        for (int k = 0; k < 3; ++k) l.color[k] = static_cast<float>(std::fmin(std::fmax(c->items[k].number, 0.0), 1.0));
    }
    json::read(o, "width", l.width, 1, 8);
    json::read(o, "visible", l.visible);
    json::read(o, "style", l.style, 0, 5);
    json::read(o, "palette", l.palette, 0, 3);
    json::read(o, "frequency", l.frequency, 0.002, 0.3);
    json::read(o, "hue", l.hue, 0, 1);
    json::read(o, "t_min", l.tmin, -1e12, 1e12);
    json::read(o, "t_max", l.tmax, -1e12, 1e12);
    json::read(o, "auto_range", l.autoRange);
    if (const Value* p = object(o, "point")) {
        json::read(*p, "show", l.point);
        json::read(*p, "value", l.pointValue, -1e300, 1e300);
        json::read(*p, "tangent", l.tangent);
        json::read(*p, "normal", l.normal);
        readAnimation(*p, l.pointMode, l.pointTime);
    }
    json::read(o, "zeros_poles", l.zerosPoles);
    json::read(o, "contour", l.contour);
    json::read(o, "connect", l.connect);
    json::read(o, "table", l.table);
    json::read(o, "table_start", l.tableStart, -1e300, 1e300);
    json::read(o, "table_step", l.tableStep, -1e300, 1e300);
    json::read(o, "fit", l.fit, 0, 4);
    json::read(o, "number_format", l.numberFormat, 0, 3);
    json::read(o, "key_points", l.keyPoints);
    json::read(o, "shade_area", l.shadeArea);
    json::read(o, "phase_portrait", l.phasePortrait);
    json::read(o, "count_solutions", l.countSolutions);
    json::read(o, "series", l.series);
    json::read(o, "series_terms", l.seriesTerms, 1, 200);
    json::read(o, "series_x", l.seriesX, -1e300, 1e300);
    return true;
}

bool readGraph(const Value& o, Graph& g, std::string& error) {
    const Value* mode = o.get("mode");
    if (mode && mode->type == Value::String) g.mode = mode->text == "complex" ? 1 : mode->text == "real" ? 0 : -1;
    if (const Value* s = object(o, "graph_settings")) {
        GraphSettings& t = g.settings;
        g.hasSettings = true;
        json::read(*s, "grid", t.grid);
        json::read(*s, "axes", t.axes);
        json::read(*s, "polar_grid", t.polarGrid);
        json::read(*s, "mouse_trace", t.mouseTrace);
        json::read(*s, "common_region", t.commonRegion);
        json::read(*s, "corners", t.corners);
        json::read(*s, "intersections", t.intersections);
        json::read(*s, "max_terms", t.maxTerms, 10, 1000000);
        if (const Value* v = object(*s, "view")) {
            g.hasView = true;
            json::read(*v, "x", g.view.x, -1e300, 1e300);
            json::read(*v, "x_low", g.view.xLow, -1e300, 1e300);
            json::read(*v, "y", g.view.y, -1e300, 1e300);
            json::read(*v, "y_low", g.view.yLow, -1e300, 1e300);
            json::read(*v, "span", g.view.span, 1e-300, 1e9);
        }
    }
    if (const Value* all = object(o, "parameters"))
        for (auto& f : all->fields) {
            if (f.second.type != Value::Object || f.first.empty() || g.parameters.size() >= 128) continue;
            Parameter p;
            json::read(f.second, "value", p.value, -1e300, 1e300);
            if (const Value* r = object(f.second, "range")) {
                json::read(*r, "min", p.min, -1e300, 1e300);
                json::read(*r, "max", p.max, -1e300, 1e300);
            }
            if (!(p.min < p.max)) { p.min = p.value - 10; p.max = p.value + 10; }
            readAnimation(f.second, p.mode, p.time);
            g.parameters[f.first] = p;
        }
    std::map<long, const Value*> numbered;  // "1", "2", ...
    for (auto& f : o.fields) {
        const std::string& k = f.first;
        if (k.empty() || k.size() > 6 || k.find_first_not_of("0123456789") != std::string::npos) continue;
        numbered[std::stol(k)] = &f.second;
    }
    if (numbered.size() > MAX_LINES) { error = "more than " + std::to_string(MAX_LINES) + " lines"; return false; }
    for (auto& n : numbered) {
        Line l;
        if (n.second->type != Value::Object || !readLine(*n.second, l)) { error = "line " + std::to_string(n.first) + " has no \"latex\" text"; return false; }
        g.lines.push_back(l);
    }
    return true;
}
}  // namespace

std::string toJson(const Graph& g) {
    std::ostringstream o;
    o << "[\n{\n";
    const char* comma = "";
    auto item = [&]() -> std::ostream& {
        o << comma << "  ";
        comma = ",\n";
        return o;
    };
    if (g.mode >= 0) item() << "\"mode\": \"" << (g.mode ? "complex" : "real") << "\"";
    if (g.hasSettings) {
        const GraphSettings& t = g.settings;
        item() << "\"graph_settings\": {\"grid\": " << flag(t.grid) << ", \"axes\": " << flag(t.axes) << ", \"polar_grid\": " << flag(t.polarGrid)
               << ", \"mouse_trace\": " << flag(t.mouseTrace) << ",\n    \"common_region\": " << flag(t.commonRegion) << ", \"corners\": " << flag(t.corners)
               << ", \"intersections\": " << flag(t.intersections) << ", \"max_terms\": " << std::to_string(t.maxTerms);
        if (g.hasView)
            o << ",\n    \"view\": {\"x\": " << num(g.view.x) << ", \"x_low\": " << num(g.view.xLow) << ", \"y\": " << num(g.view.y) << ", \"y_low\": "
              << num(g.view.yLow) << ", \"span\": " << num(g.view.span) << "}";
        o << "}";
    }
    item() << "\"parameters\": {";
    const char* next = "";
    for (auto& kv : g.parameters) {
        const Parameter& p = kv.second;
        o << next << "\n    " << json::quote(kv.first) << ": {\"value\": " << num(p.value) << ", \"range\": {\"min\": " << num(p.min) << ", \"max\": "
          << num(p.max) << "}, \"mode\": \"" << MODES[std::clamp(p.mode, 0, 2)] << "\", \"time\": " << num(p.time) << "}";
        next = ",";
    }
    o << (g.parameters.empty() ? "}" : "\n  }");
    int number = 0;
    for (const Line& l : g.lines) {
        if (blank(l.latex)) continue;
        item() << "\"" << std::to_string(++number) << "\": {\n    \"latex\": " << json::quote(l.latex);
        if (l.hasColor) o << ",\n    \"color\": [" << num(l.color[0]) << ", " << num(l.color[1]) << ", " << num(l.color[2]) << "]";
        o << ",\n    \"width\": " << num(l.width) << ",\n    \"visible\": " << flag(l.visible)
          << ",\n    \"style\": " << std::to_string(l.style) << ", \"palette\": " << std::to_string(l.palette) << ", \"frequency\": " << num(l.frequency) << ", \"hue\": " << num(l.hue)
          << ",\n    \"t_min\": " << num(l.tmin) << ", \"t_max\": " << num(l.tmax) << ", \"auto_range\": " << flag(l.autoRange)
          << ",\n    \"point\": {\"show\": " << flag(l.point) << ", \"value\": " << num(l.pointValue) << ", \"tangent\": " << flag(l.tangent)
          << ", \"normal\": " << flag(l.normal) << ", \"mode\": \"" << MODES[std::clamp(l.pointMode, 0, 2)] << "\", \"time\": " << num(l.pointTime) << "}"
          << ",\n    \"zeros_poles\": " << flag(l.zerosPoles) << ", \"contour\": " << flag(l.contour)
          << ",\n    \"connect\": " << flag(l.connect) << ", \"table\": " << flag(l.table) << ", \"table_start\": " << num(l.tableStart)
          << ", \"table_step\": " << num(l.tableStep) << ", \"fit\": " << std::to_string(l.fit) << ", \"number_format\": " << std::to_string(l.numberFormat)
          << ",\n    \"key_points\": " << flag(l.keyPoints) << ", \"shade_area\": " << flag(l.shadeArea) << ", \"phase_portrait\": " << flag(l.phasePortrait)
          << ", \"count_solutions\": " << flag(l.countSolutions) << ",\n    \"series\": " << flag(l.series) << ", \"series_terms\": " << std::to_string(l.seriesTerms)
          << ", \"series_x\": " << num(l.seriesX) << "\n  }";
    }
    o << "\n}\n]\n";
    return o.str();
}

bool fromJson(const std::string& text, Graph& out, std::string& error) {
    const char* shape = "not a graph file (a JSON array). In LaTeX text, write each backslash twice.";
    Value root;
    auto no = [&](const std::string& why) { error = why; return false; };
    if (!json::parse(text, root) || root.type != Value::Array) return no(shape);
    Graph g;
    if (root.items.size() == 1 && root.items[0].type == Value::Object) {
        if (!readGraph(root.items[0], g, error)) return false;
    } else {  // the old form: one string for each line
        if (root.items.size() > MAX_LINES) return no("more than " + std::to_string(MAX_LINES) + " lines");
        for (const Value& v : root.items) {
            if (v.type != Value::String) return no(shape);
            Line l;
            l.latex = v.text;
            g.lines.push_back(l);
        }
    }
    // "\frac" with one backslash reads as a form feed and "rac"
    for (size_t k = 0; k < g.lines.size(); ++k)
        for (char c : g.lines[k].latex)
            if (static_cast<unsigned char>(c) < 32) return no("line " + std::to_string(k + 1) + " has a control character. Write each backslash twice.");
    out = g;
    return true;
}

bool load(const std::filesystem::path& file, Graph& out, std::string& error) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(file, ec)) { error = "this file does not exist"; return false; }
    if (std::filesystem::file_size(file, ec) > MAX_BYTES || ec) { error = "the file is too large for a graph"; return false; }
    std::ifstream in(file, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (!in.good() && !in.eof()) { error = "cannot read the file"; return false; }
    if (text.rfind("\xef\xbb\xbf", 0) == 0) text.erase(0, 3);
    return fromJson(text, out, error);
}

bool save(const std::filesystem::path& file, const Graph& g, std::string& error) {
    std::error_code ec;
    if (!file.parent_path().empty()) std::filesystem::create_directories(file.parent_path(), ec);
    std::filesystem::path part = file;
    part += ".tmp";
    {
        std::ofstream out(part, std::ios::binary | std::ios::trunc);
        out << toJson(g);
        out.close();
        if (!out) { error = "cannot write in this folder"; return false; }
    }
    std::filesystem::rename(part, file, ec);  // the old file stays complete until the new one is ready
    if (ec) {
        std::filesystem::remove(part, ec);
        error = "cannot replace this file";
        return false;
    }
    return true;
}

bool needsComplexMode(const std::vector<std::string>& lines) {
    calc::Context ctx;
    for (auto& s : lines) {
        const std::string f = calc::definedFunc(s);
        if (!f.empty()) ctx.funcs.insert(f);
    }
    for (auto& s : lines) {
        if (blank(s)) continue;
        try {
            const calc::Parsed p = calc::parseLine(s, ctx);
            std::set<std::string> free;
            calc::freeVars(*p.root, {}, free);
            // x + y + z = 1 is a real system with three unknowns
            if (calc::isSystemLine(s) && (free.count("x") || free.count("y"))) continue;
            if (usesComplex(*p.root, {})) return true;
        } catch (const std::exception&) {}
    }
    return false;
}

std::filesystem::path withExtension(std::filesystem::path file) {
    if (!file.empty() && !file.has_extension()) file += ".json";
    return file;
}

std::filesystem::path userFolder() {
#ifdef _WIN32
    const wchar_t* home = _wgetenv(L"USERPROFILE");
#else
    const char* home = std::getenv("HOME");
#endif
    if (!home || !*home) return {};
    std::filesystem::path p = home;
    std::error_code ec;
    if (std::filesystem::is_directory(p / "Documents", ec)) p /= "Documents";
    return p / "graphcalc";
}
}  // namespace graphfile
