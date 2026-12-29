// Solution curves of differential equations and values for level curves. No user interface.
#include <algorithm>
#include <cmath>

#include "calc.hpp"

namespace calc {
std::vector<std::array<double, 2>> traceFlow(const Field2& field, double x, double y, int direction, double step, double x0, double y0,
                                             double x1, double y1) {
    std::vector<std::array<double, 2>> path = {{x, y}};
    auto slope = [&](double px, double py, double& u, double& v) {  // unit direction: steep parts need no special case
        if (!field(px, py, u, v)) return false;
        const double len = std::hypot(u, v);
        if (!(len > 1e-9) || !std::isfinite(len)) return false;
        u *= direction / len;
        v *= direction / len;
        return true;
    };
    const double mx = (x1 - x0) / 2, my = (y1 - y0) / 2, h = step;
    for (int i = 0; i < 4000; ++i) {  // Runge-Kutta, fourth order
        double a, b, c, d, e, f, g, k;
        if (!slope(x, y, a, b) || !slope(x + h / 2 * a, y + h / 2 * b, c, d) || !slope(x + h / 2 * c, y + h / 2 * d, e, f) ||
            !slope(x + h * e, y + h * f, g, k))
            break;
        if (a * g + b * k < 0) break;  // the direction turned back within one step: an equilibrium or a jump
        x += h / 6 * (a + 2 * c + 2 * e + g);
        y += h / 6 * (b + 2 * d + 2 * f + k);
        path.push_back({x, y});
        if (x < x0 - mx || x > x1 + mx || y < y0 - my || y > y1 + my) break;
    }
    return path;
}

std::vector<double> levelValues(double lo, double hi, int about) {
    std::vector<double> out;
    if (!(hi > lo) || !std::isfinite(hi - lo)) return out;
    const double raw = (hi - lo) / about, mag = std::pow(10.0, std::floor(std::log10(raw))), m = raw / mag;
    const double step = (m < 1.5 ? 1 : m < 3.5 ? 2 : m < 7.5 ? 5 : 10) * mag;
    for (double v = std::ceil(lo / step); v * step <= hi && out.size() < 40; v += 1) out.push_back(v == 0 ? 0.0 : v * step);
    return out;
}
}  // namespace calc

namespace calc {
namespace {
using Fn = std::function<double(double)>;
// sign changes of f on [a, b] with n steps; poles are not zeros
void roots(const Fn& f, double a, double b, int n, std::vector<double>& out) {
    double px = a, pv = f(a);
    for (int i = 1; i <= n && out.size() < 300; ++i) {
        const double x = a + (b - a) * i / n, v = f(x);
        if (v == 0 && pv != 0) {
            if (f(x + (b - a) / n) * pv < 0) out.push_back(x);  // a zero exactly on a sample
        } else if (std::isfinite(v) && std::isfinite(pv) && v * pv < 0) {
            double lo = px, hi = x, flo = pv;
            for (int k = 0; k < 100; ++k) {
                const double m = 0.5 * (lo + hi), fm = f(m);
                if (fm == 0) { lo = hi = m; break; }
                if (fm * flo < 0) hi = m;
                else { lo = m; flo = fm; }
            }
            const double r = 0.5 * (lo + hi);
            if (std::fabs(f(r)) <= 1e-6 * (1 + std::min(std::fabs(v), std::fabs(pv)))) out.push_back(r);
        }
        px = x;
        pv = v;
    }
}
}  // namespace

// Zeros and extrema of f, and inflection points if d2 is given. A fixed area and the view are searched, as for systems.
std::vector<GraphPoint> keyPoints(const Fn& f, const Fn& d1, const Fn& d2, double x0, double x1) {
    std::vector<GraphPoint> out;
    auto add = [&](const char* kind, double x) {
        const double y = f(x);
        if (!std::isfinite(y)) return;
        for (auto& p : out)
            if (p.kind == std::string(kind) && std::fabs(p.x - x) < 1e-6 * (1 + std::fabs(x))) return;
        if (out.size() < 300) out.push_back({std::fabs(x) < 1e-9 ? 0 : x, std::fabs(y) < 1e-9 ? 0 : y, kind});
    };
    for (int pass = 0; pass < 2; ++pass) {
        const double a = pass ? x0 : -20.0137, b = pass ? x1 : 19.9871;
        const int n = 4000;
        std::vector<double> z, e, i;
        roots(f, a, b, n, z);
        roots(d1, a, b, n, e);
        if (d2) roots(d2, a, b, n, i);
        for (double x : z) add("zero", x);
        for (double x : e) {
            const double h = 1e-5 * (1 + std::fabs(x)), left = d1(x - h), right = d1(x + h);
            if (left > 0 && right < 0) add("max", x);
            if (left < 0 && right > 0) add("min", x);
            if (std::fabs(f(x)) < 1e-9) add("zero", x);  // touches the axis without a sign change
        }
        for (double x : i) add("inflection", x);
    }
    std::sort(out.begin(), out.end(), [](const GraphPoint& a, const GraphPoint& b) { return a.x < b.x; });
    return out;
}
}  // namespace calc

namespace calc {
namespace {
// |f| grows without limit when x comes to p from one side
bool blowsUp(const std::function<double(double)>& f, double p, int side) {
    const double s = side * (1 + std::fabs(p));
    const double a = std::fabs(f(p + 1e-3 * s)), b = std::fabs(f(p + 1e-6 * s)), c = std::fabs(f(p + 1e-9 * s));
    return std::isfinite(a) && std::isfinite(b) && std::isfinite(c) && b - a > 0.5 && c - b >= 0.9 * (b - a);
}
}  // namespace

std::vector<Asymptote> asymptotes(const std::function<double(double)>& f, double x0, double x1) {
    std::vector<Asymptote> out;
    auto vertical = [&](double p) {
        if (std::fabs(p) < 1e-9) p = 0;
        for (auto& a : out)
            if (std::fabs(a.b - p) < 1e-6 * (1 + std::fabs(p))) return;
        if (out.size() < 40 && (blowsUp(f, p, 1) || blowsUp(f, p, -1))) out.push_back({true, 0, p});
    };
    auto size = [&](double x) { const double v = std::fabs(f(x)); return std::isfinite(v) ? v : HUGE_VAL; };
    const int n = 2000;
    auto at = [&](int i) { return x0 + (x1 - x0) * i / n; };
    std::vector<double> v(n + 1);
    for (int i = 0; i <= n; ++i) v[i] = size(at(i));
    for (int i = 1; i <= n; ++i) {
        if ((v[i] == HUGE_VAL) != (v[i - 1] == HUGE_VAL)) {  // the edge of the domain, or a pole on a sample
            double in = v[i] == HUGE_VAL ? at(i - 1) : at(i), outside = v[i] == HUGE_VAL ? at(i) : at(i - 1);
            for (int k = 0; k < 100; ++k) {
                const double m = 0.5 * (in + outside);
                (size(m) == HUGE_VAL ? outside : in) = m;
            }
            vertical(outside);
        } else if (i < n && v[i] != HUGE_VAL && v[i + 1] != HUGE_VAL && v[i] > v[i - 1] && v[i] >= v[i + 1]) {  // a peak of |f|
            double a = at(i - 1), b = at(i + 1);
            for (int k = 0; k < 120; ++k) {
                const double m1 = a + (b - a) / 3, m2 = b - (b - a) / 3;
                if (size(m1) < size(m2)) a = m1;
                else b = m2;
            }
            vertical(0.5 * (a + b));
        }
    }
    std::sort(out.begin(), out.end(), [](const Asymptote& a, const Asymptote& b) { return a.b < b.b; });
    auto snap = [](double value, double tol) { return std::fabs(value - std::round(value)) < tol ? std::round(value) + 0.0 : value; };
    const size_t first = out.size();
    for (int side : {-1, 1}) {  // y = m x + b: m and b must settle far away
        const double X[3] = {side * 12345.678, side * 123456.78, side * 1234567.8};
        double m[3], b[3];
        for (int k = 0; k < 3; ++k) m[k] = (f(2 * X[k]) - f(X[k])) / X[k];
        for (int k = 0; k < 3; ++k) b[k] = f(X[k]) - m[2] * X[k];
        const double mt = 1e-4 * (1 + std::fabs(m[2])), bt = 1e-3 * (1 + std::fabs(b[2]));
        if (!(std::fabs(m[0] - m[1]) <= mt && std::fabs(m[1] - m[2]) <= mt && std::fabs(b[0] - b[1]) <= 10 * bt && std::fabs(b[1] - b[2]) <= bt)) continue;
        const double slope = snap(m[2], 1e-6), shift = snap(b[2], 1e-5);
        bool same = true;  // the graph is the line itself
        for (double x : {1.1, 7.3, 31.7}) same = same && std::fabs(f(side * x) - (slope * side * x + shift)) <= 1e-9 * (1 + std::fabs(f(side * x)));
        for (size_t i = first; i < out.size(); ++i) same = same || (std::fabs(out[i].m - slope) < 1e-4 && std::fabs(out[i].b - shift) < 1e-3);
        if (!same) out.push_back({false, slope, shift});
    }
    return out;
}

double curvature(const std::function<double(double)>& f, double x) {
    const double h = 1e-4 * (1 + std::fabs(x)), a = f(x - h), b = f(x), c = f(x + h);
    const double d1 = (c - a) / (2 * h), d2 = (c - 2 * b + a) / (h * h);
    return d2 / std::pow(1 + d1 * d1, 1.5);
}
}  // namespace calc
