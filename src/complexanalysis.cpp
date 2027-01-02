// Zeros, poles, residues and winding numbers of a complex function. All results are numerical.
#include <algorithm>
#include <chrono>
#include <cmath>

#include "calc.hpp"

namespace calc {
namespace {
const double PI = 3.14159265358979323846;
const cd BAD(std::nan(""), std::nan(""));
bool finite(cd v) { return std::isfinite(v.real()) && std::isfinite(v.imag()); }

// the change of arg v along a closed curve, in turns; samples are added where arg moves fast
bool turnsOf(const std::function<cd(double)>& v, int samples, double& turns) {
    int budget = 20000;
    std::function<bool(double, cd, double, cd, int, double&)> part = [&](double a, cd va, double b, cd vb, int depth, double& sum) {
        const double d = std::arg(vb / va);
        const double m = 0.5 * (a + b);
        const cd vm = v(m);
        if (--budget < 0 || !finite(vm) || vm == cd(0)) return false;
        const double d1 = std::arg(vm / va), d2 = std::arg(vb / vm);
        if (std::fabs(d1) < 0.8 && std::fabs(d2) < 0.8 && std::fabs(d1 + d2 - d) < 1e-6) {
            sum += d1 + d2;
            return true;
        }
        return depth < 14 && part(a, va, m, vm, depth + 1, sum) && part(m, vm, b, vb, depth + 1, sum);
    };
    double sum = 0, t = 0;
    cd last = v(0);
    const cd first = last;
    if (!finite(last) || last == cd(0)) return false;
    for (int k = 1; k <= samples; ++k) {
        const double next = 2 * PI * k / samples;
        const cd value = k == samples ? first : v(next);
        if (!finite(value) || value == cd(0) || !part(t, last, next, value, 0, sum)) return false;
        t = next;
        last = value;
    }
    turns = sum / (2 * PI);
    return true;
}
// order of the zero (+) or pole (-) at a; 0 if there is none. Two radii must agree.
int orderAt(const ComplexFn& f, cd a, double radius) {
    int found[2];
    for (int k = 0; k < 2; ++k) {
        const double r = radius * (k ? 0.1 : 1.0);
        double turns;
        if (!turnsOf([&](double t) { return f(a + std::polar(r, t)); }, 24, turns)) return 0;
        if (std::fabs(turns - std::round(turns)) > 1e-3 || std::fabs(turns) > 40) return 0;
        found[k] = static_cast<int>(std::lround(turns));
    }
    return found[0] == found[1] ? found[0] : 0;
}
// u = f/f' has a simple zero at every zero and pole of f, of any order: the secant method finds it
bool polish(const ComplexFn& f, cd& z, double cell) {
    auto u = [&](cd w) {
        const double h = 1e-6 * std::max(cell, 1e-3 * std::abs(w));
        const cd v = f(w), d = (f(w + h) - f(w - h)) / (2 * h);
        if (v == cd(0) || !finite(v)) return cd(0);  // exactly on a zero or a pole
        return d == cd(0) ? BAD : v / d;
    };
    const cd start = z;
    cd a = z, ua = u(a), b = z + cd(0.1 * cell, 0.07 * cell);
    if (!finite(ua)) return false;
    if (ua == cd(0)) return true;
    for (int i = 0; i < 60; ++i) {
        const cd ub = u(b);
        if (!finite(ub)) return false;
        if (ub == cd(0)) { z = b; return true; }
        if (ub == ua) break;
        cd step = ub * (b - a) / (ub - ua);
        if (std::abs(step) > 2 * cell) step *= 2 * cell / std::abs(step);
        a = b;
        ua = ub;
        b -= step;
        if (std::abs(b - start) > 6 * cell) return false;  // another seed finds that point
        if (std::abs(step) < 1e-10 * (cell + std::abs(b))) { z = b; return true; }
    }
    z = b;
    return std::abs(b - a) < 1e-5 * cell;  // limited by the numerical derivative
}
// With the order m known, z - m f/f' is a fast Newton step. The difference step shrinks with the error.
void sharpen(const ComplexFn& f, cd& z, int m, double cell) {
    double error = 1e-5 * cell;
    for (int i = 0; i < 8; ++i) {
        const double h = std::max(1e-3 * error, 1e-13 * (cell + std::abs(z)));
        const cd v = f(z), d = (f(z + h) - f(z - h)) / (2 * h);
        const cd step = static_cast<double>(m) * v / d;
        if (v == cd(0) || !finite(step) || std::abs(step) > 1e-3 * cell) return;  // already exact, or no improvement
        z -= step;
        error = std::abs(step);
        if (error <= 1e-15 * (cell + std::abs(z))) return;
    }
}
}  // namespace

std::vector<Singularity> findZerosPoles(const ComplexFn& f, double x0, double y0, double x1, double y1, int nx, int ny, double seconds, bool& complete) {
    std::vector<Singularity> out;
    complete = true;
    if (!(x1 > x0) || !(y1 > y0) || nx < 2 || ny < 2) return out;
    const auto start = std::chrono::steady_clock::now();
    auto late = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() > seconds; };
    const double dx = (x1 - x0) / nx, dy = (y1 - y0) / ny, cell = std::max(dx, dy);
    // one ring outside the view, so that a point on the edge is found
    const int w = nx + 3, h = ny + 3;
    std::vector<double> size(static_cast<size_t>(w) * h, std::nan(""));
    for (int j = 0; j < h; ++j) {
        if (late()) { complete = false; return out; }
        for (int i = 0; i < w; ++i) {
            const double m = std::abs(f(cd(x0 + (i - 1) * dx, y0 + (j - 1) * dy)));
            size[static_cast<size_t>(j) * w + i] = std::isnan(m) ? HUGE_VAL : m;  // undefined at a pole
        }
    }
    for (int j = 1; j + 1 < h; ++j)
        for (int i = 1; i + 1 < w; ++i) {
            const double m = size[static_cast<size_t>(j) * w + i];
            bool low = true, high = true;
            for (int b = -1; b <= 1; ++b)
                for (int a = -1; a <= 1; ++a) {
                    const double n = size[static_cast<size_t>(j + b) * w + i + a];
                    if (n < m) low = false;
                    if (n > m) high = false;
                }
            if (low == high) continue;  // neither, or a constant area
            if (late() || out.size() >= 100) { complete = false; return out; }
            cd z(x0 + (i - 1) * dx, y0 + (j - 1) * dy);
            if (!polish(f, z, cell)) continue;
            const double slack = 1e-9 * cell;
            if (z.real() < x0 - slack || z.real() > x1 + slack || z.imag() < y0 - slack || z.imag() > y1 + slack) continue;
            bool seen = false;
            for (auto& q : out) seen = seen || std::abs(q.at - z) < 0.5 * cell;
            if (seen) continue;
            const int order = orderAt(f, z, 0.2 * cell);
            if (!order) continue;
            sharpen(f, z, order, cell);
            if (std::fabs(z.real()) < 1e-7 * cell) z = cd(0, z.imag());
            if (std::fabs(z.imag()) < 1e-7 * cell) z = cd(z.real(), 0);
            out.push_back({z, order});
        }
    std::sort(out.begin(), out.end(), [](const Singularity& a, const Singularity& b) {
        return a.at.real() != b.at.real() ? a.at.real() < b.at.real() : a.at.imag() < b.at.imag();
    });
    return out;
}

// (1 / 2 pi i) times the integral around a circle. The trapezoidal rule is very exact here.
// Large radii lose nothing to rounding, small radii exclude neighbours: take the first pair that agrees.
bool residueAt(const ComplexFn& f, cd a, cd& out) {
    const int N = 256;
    auto around = [&](double r) {
        cd sum = 0;
        for (int k = 0; k < N; ++k) {
            const cd e = std::polar(1.0, 2 * PI * (k + 0.5) / N);
            sum += f(a + r * e) * (r * e);
        }
        return sum / static_cast<double>(N);
    };
    cd last = BAD;
    for (double r = 0.25; r > 2e-6; r *= 0.4) {
        const cd v = around(r);
        if (finite(v) && finite(last) && std::abs(v - last) <= 1e-8 * (1 + std::abs(v))) {
            out = v;
            if (std::fabs(out.real()) < 1e-11) out = cd(0, out.imag());
            if (std::fabs(out.imag()) < 1e-11) out = cd(out.real(), 0);
            return true;
        }
        last = v;
    }
    return false;
}

bool windingNumber(const ComplexFn& f, const std::function<cd(double)>& path, int& turns) {
    double t;
    if (!turnsOf([&](double s) { return f(path(s)); }, 400, t) || std::fabs(t - std::round(t)) > 1e-3) return false;
    turns = static_cast<int>(std::lround(t));
    return true;
}
}  // namespace calc
