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
