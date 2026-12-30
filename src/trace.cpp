// The point of a parametric, polar or implicit curve nearest to the mouse, with slope and curvature.
#include <algorithm>
#include <cmath>
#include <limits>

#include "calc.hpp"

namespace calc {
TracePoint traceParametric(const std::function<bool(double, double&, double&)>& p, double u0, double u1, double mx, double my) {
    TracePoint out;
    if (!(u1 > u0)) return out;
    auto distance = [&](double u) {
        double x, y;
        return p(u, x, y) ? std::hypot(x - mx, y - my) : std::numeric_limits<double>::infinity();
    };
    const int N = 2000;
    const double step = (u1 - u0) / N;
    double best = std::numeric_limits<double>::infinity(), at = u0;
    for (int i = 0; i <= N; ++i) {
        const double d = distance(u0 + i * step);
        if (d < best) { best = d; at = u0 + i * step; }
    }
    if (!std::isfinite(best)) return out;
    double a = std::max(u0, at - step), b = std::min(u1, at + step);
    for (int i = 0; i < 80; ++i) {
        const double c = a + (b - a) / 3, d = b - (b - a) / 3;
        if (distance(c) < distance(d)) b = d;
        else a = c;
    }
    out.u = 0.5 * (a + b);
    if (!p(out.u, out.x, out.y)) return out;
    const double h = 1e-4 * std::max(1.0, std::fabs(out.u));
    double ax, ay, bx, by;
    if (!p(out.u - h, ax, ay) || !p(out.u + h, bx, by)) return out;
    const double dx = (bx - ax) / (2 * h), dy = (by - ay) / (2 * h);
    const double ddx = (bx - 2 * out.x + ax) / (h * h), ddy = (by - 2 * out.y + ay) / (h * h);
    const double speed = std::hypot(dx, dy);
    if (!(speed > 1e-12)) return out;
    out.slope = dy / dx;
    out.curvature = (dx * ddy - dy * ddx) / (speed * speed * speed);
    out.ok = true;
    return out;
}

TracePoint traceImplicit(const std::function<double(double, double)>& f, double mx, double my) {
    TracePoint out;
    const double h = 1e-5 * (1 + std::hypot(mx, my));
    double x = mx, y = my, gx = 0, gy = 0;
    auto gradient = [&]() {
        gx = (f(x + h, y) - f(x - h, y)) / (2 * h);
        gy = (f(x, y + h) - f(x, y - h)) / (2 * h);
        return std::isfinite(gx) && std::isfinite(gy) && gx * gx + gy * gy > 1e-24;
    };
    auto project = [&]() {  // Newton steps along the gradient onto the curve
        for (int i = 0; i < 40; ++i) {
            const double v = f(x, y);
            if (!std::isfinite(v) || !gradient()) return false;
            const double k = v / (gx * gx + gy * gy);
            x -= k * gx;
            y -= k * gy;
            if (std::fabs(k) * std::hypot(gx, gy) < 1e-12 * (1 + std::hypot(x, y))) return true;
        }
        return false;
    };
    if (!project()) return out;
    for (int i = 0; i < 20; ++i) {  // slide along the curve until the line to the mouse is normal to it
        const double n2 = gx * gx + gy * gy, t = ((mx - x) * -gy + (my - y) * gx) / n2;
        if (std::fabs(t) * std::sqrt(n2) < 1e-10) break;
        x += -gy * t;
        y += gx * t;
        if (!project()) return out;
    }
    if (!gradient()) return out;
    const double k = 1e-4 * (1 + std::hypot(x, y)), v = f(x, y);
    const double fxx = (f(x + k, y) - 2 * v + f(x - k, y)) / (k * k), fyy = (f(x, y + k) - 2 * v + f(x, y - k)) / (k * k);
    const double fxy = (f(x + k, y + k) - f(x - k, y + k) - f(x + k, y - k) + f(x - k, y - k)) / (4 * k * k);
    out.x = x;
    out.y = y;
    out.slope = -gx / gy;
    out.curvature = std::fabs(fxx * gy * gy - 2 * fxy * gx * gy + fyy * gx * gx) / std::pow(gx * gx + gy * gy, 1.5);
    out.ok = true;
    return out;
}
}  // namespace calc
