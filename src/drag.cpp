// Draggable points: finds which numbers or sliders to change so that a point follows the mouse. No user interface.
#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "calc.hpp"

namespace calc {
namespace {
// a number as a person writes it: 2, -2.5, \frac{1}{2}
bool literal(const Node& n) {
    if (n.k == K::Num) return std::isfinite(n.num);
    if (n.k == K::Neg) return literal(*n.a[0]);
    return n.k == K::Div && literal(*n.a[0]) && literal(*n.a[1]);
}
double number(const Node& n) { Env env; return eval(n, env).real(); }  // only for literals
bool literalList(const Node& n) {
    if (n.k != K::List) return false;
    for (auto& e : n.a)
        if (!literal(*e)) return false;
    return true;
}
double snapped(double v, double pixel) {  // no more digits than one pixel can show
    const int decimals = std::clamp(static_cast<int>(std::ceil(-std::log10(pixel))), 0, 15);
    const double scale = std::pow(10.0, decimals), r = std::round(v * scale) / scale;
    return r == 0 ? 0.0 : r;
}
// `text` with coordinate k of its outermost (x, y) replaced; "" if there is none
std::string setCoordinate(const std::string& text, int k, const std::string& value) {
    const size_t open = text.find('(');
    if (open == std::string::npos) return "";
    int depth = 0;
    size_t comma = std::string::npos;
    for (size_t i = open; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '(' || c == '[' || c == '{') ++depth;
        else if (c == ')' || c == ']' || c == '}') {
            if (--depth > 0) continue;
            if (comma == std::string::npos) return "";
            size_t end = i;
            if (end >= 6 && text.compare(end - 6, 6, "\\right") == 0) end -= 6;
            const size_t from = k == 0 ? open + 1 : comma + 1, to = k == 0 ? comma : end;
            return text.substr(0, from) + value + text.substr(to);
        } else if (c == ',' && depth == 1) comma = i;
    }
    return "";
}
std::string listText(const Node& list, size_t index, const std::string& value) {
    std::string s = "\\left[";
    for (size_t i = 0; i < list.a.size(); ++i) {
        s += (i ? "," : "") + (i == index ? value : fmtExact(number(*list.a[i])));
    }
    return s + "\\right]";
}
std::string afterEquals(const std::string& text, const std::string& value) {
    const size_t at = text.find('=');
    return at == std::string::npos ? "" : text.substr(0, at + 1) + value;
}
}  // namespace

Drag dragPoint(const Analysis& a, const std::vector<std::string>& src, const ParamMap& params, size_t line, size_t index, double x, double y,
               double pixel) {
    Drag out;
    if (line >= src.size() || line >= a.lines.size()) return out;
    const LineInfo& L = a.lines[line];
    if (L.type != LT::Point || L.tuple.size() != 2) return out;
    const double target[2] = {x, y};
    auto text = [&](size_t i) { return out.lines.count(i) ? out.lines[i] : src[i]; };
    auto definition = [&](const std::string& name, LT type) {  // the source line that defines `name`
        for (size_t i = 0; i < src.size() && i < a.lines.size(); ++i)
            if (a.lines[i].type == type && a.lines[i].name == name) return static_cast<int>(i);
        return -1;
    };
    if (L.listPoints) {
        for (int k = 0; k < 2; ++k) {
            const Node& n = *L.tuple[k];
            const int def = n.k == K::Var ? definition(n.name, LT::List) : -1;
            const Node* list = def >= 0 ? a.lines[def].expr.get() : &n;
            if (!literalList(*list) || index >= list->a.size() || list->a.size() != L.points.size()) continue;
            const std::string value = listText(*list, index, fmtExact(snapped(target[k], pixel)));
            const size_t at = def >= 0 ? static_cast<size_t>(def) : line;
            const std::string changed = def >= 0 ? afterEquals(text(at), value) : setCoordinate(text(at), k, value);
            if (!changed.empty()) out.lines[at] = changed;
        }
        return out;
    }
    // sliders that the other coordinates use
    Env env;
    env.funcs = &a.funcs;
    for (auto& kv : params) env.set(kv.first, kv.second.v);
    std::vector<std::string> names;
    std::vector<int> computed;
    for (int k = 0; k < 2; ++k) {
        if (literal(*L.tuple[k])) {
            const std::string changed = setCoordinate(text(line), k, fmtExact(snapped(target[k], pixel)));
            if (!changed.empty()) out.lines[line] = changed;
            continue;
        }
        computed.push_back(k);
        for (auto& kv : params) {
            const int def = definition(kv.first, LT::Const);
            const bool slider = kv.second.autoCreated || (def >= 0 && a.lines[def].literal);
            if (slider && names.size() < 2 && std::find(names.begin(), names.end(), kv.first) == names.end() && dependsOn(*L.tuple[k], kv.first))
                names.push_back(kv.first);
        }
    }
    if (names.empty()) return out;
    std::vector<double> v;
    for (auto& n : names) v.push_back(params.at(n).v.real());
    auto residual = [&](const std::vector<double>& at, double r[2]) {
        for (size_t i = 0; i < names.size(); ++i) env.set(names[i], at[i]);
        r[0] = r[1] = 0;
        for (int k : computed) {
            try { r[k] = realValue(eval(*L.tuple[k], env)) - target[k]; } catch (const std::exception&) { r[k] = std::nan(""); }
        }
        return r[0] * r[0] + r[1] * r[1];
    };
    double r[2], now = residual(v, r), damping = 1e-3;
    const std::vector<double> start = v;
    for (int it = 0; it < 60 && now > 0; ++it) {  // damped least squares: the nearest position that the point can reach
        double j[2][2] = {{0, 0}, {0, 0}};
        for (size_t i = 0; i < names.size(); ++i) {
            const double h = 1e-6 * (1 + std::fabs(v[i]));
            std::vector<double> up = v, down = v;
            up[i] += h;
            down[i] -= h;
            double rp[2], rm[2];
            residual(up, rp);
            residual(down, rm);
            for (int k = 0; k < 2; ++k) j[k][i] = (rp[k] - rm[k]) / (2 * h);
        }
        const double p = j[0][0] * j[0][0] + j[1][0] * j[1][0], q = j[0][0] * j[0][1] + j[1][0] * j[1][1], s = j[0][1] * j[0][1] + j[1][1] * j[1][1];
        const double g0 = j[0][0] * r[0] + j[1][0] * r[1], g1 = j[0][1] * r[0] + j[1][1] * r[1], m = damping * (p + s) + 1e-12;
        const double det = (p + m) * (s + m) - q * q;
        if (!(det > 0)) break;
        const double step[2] = {((s + m) * g0 - q * g1) / det, ((p + m) * g1 - q * g0) / det};
        std::vector<double> next = v;
        double rn[2] = {0, 0}, cost = now;
        for (double part : {1.0, 0.5}) {  // a half step stops the swing around a target that the point cannot reach
            std::vector<double> at = v;
            for (size_t i = 0; i < names.size(); ++i) at[i] -= part * step[i];
            double ra[2];
            const double c = residual(at, ra);
            if (c < cost) { cost = c; next = at; rn[0] = ra[0]; rn[1] = ra[1]; }
        }
        if (cost < now) { v = next; r[0] = rn[0]; r[1] = rn[1]; now = cost; damping *= 0.1; }
        else if ((damping *= 10) > 1e9) break;
    }
    for (size_t i = 0; i < names.size(); ++i) {
        if (std::fabs(v[i] - start[i]) < 1e-12) continue;
        const double value = snapped(v[i], pixel);
        const int def = definition(names[i], LT::Const);
        if (def < 0) out.params[names[i]] = value;
        else out.lines[def] = afterEquals(text(def), fmtExact(value));
    }
    return out;
}
}  // namespace calc
