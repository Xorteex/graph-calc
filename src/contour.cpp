// Zero level set of a function on a grid (marching squares, joined into polylines) and dash patterns along polylines.
// Used for the dashed boundary of strict inequalities (< and >): a shader cannot know the arc length along an implicit curve.
#include <cmath>

#include <algorithm>

#include "calc.hpp"

namespace calc {
std::vector<Polyline> contourLines(const std::function<double(double, double)>& f, double x0, double y0, double x1, double y1, int nx, int ny) {
    std::vector<Polyline> out;
    if (nx < 1 || ny < 1) return out;
    const int W = nx + 1, H = ny + 1;
    std::vector<double> v(static_cast<size_t>(W) * H);
    for (int j = 0; j < H; ++j)
        for (int i = 0; i < W; ++i) v[static_cast<size_t>(j) * W + i] = f(x0 + (x1 - x0) * i / nx, y0 + (y1 - y0) * j / ny);
    auto X = [&](int i) { return x0 + (x1 - x0) * i / nx; };
    auto Y = [&](int j) { return y0 + (y1 - y0) * j / ny; };
    auto val = [&](int i, int j) { return v[static_cast<size_t>(j) * W + i]; };
    auto ok = [&](double a) { return std::isfinite(a); };
    const int hCount = nx * H, total = hCount + W * ny;  // horizontal edge (i,j)-(i+1,j): j*nx+i ; vertical (i,j)-(i,j+1): hCount + j*W+i
    std::vector<std::array<double, 2>> P(total);
    std::vector<char> has(total, 0);
    for (int j = 0; j < H; ++j)
        for (int i = 0; i < nx; ++i) {
            double a = val(i, j), b = val(i + 1, j);
            if (ok(a) && ok(b) && (a < 0) != (b < 0)) { double t = a / (a - b); P[j * nx + i] = {X(i) + (X(i + 1) - X(i)) * t, Y(j)}; has[j * nx + i] = 1; }
        }
    for (int j = 0; j < ny; ++j)
        for (int i = 0; i < W; ++i) {
            double a = val(i, j), b = val(i, j + 1);
            if (ok(a) && ok(b) && (a < 0) != (b < 0)) { double t = a / (a - b); P[hCount + j * W + i] = {X(i), Y(j) + (Y(j + 1) - Y(j)) * t}; has[hCount + j * W + i] = 1; }
        }
    std::vector<std::array<int, 2>> nb(total, {-1, -1});
    auto link = [&](int a, int b) {
        for (int k = 0; k < 2; ++k) if (nb[a][k] < 0) { nb[a][k] = b; break; }
        for (int k = 0; k < 2; ++k) if (nb[b][k] < 0) { nb[b][k] = a; break; }
    };
    for (int j = 0; j < ny; ++j)
        for (int i = 0; i < nx; ++i) {
            double bl = val(i, j), br = val(i + 1, j), tr = val(i + 1, j + 1), tl = val(i, j + 1);
            if (!(ok(bl) && ok(br) && ok(tr) && ok(tl))) continue;
            int eb = j * nx + i, et = (j + 1) * nx + i, el = hCount + j * W + i, er = hCount + j * W + i + 1;
            std::vector<int> e;
            for (int id : {eb, er, et, el}) if (has[id]) e.push_back(id);
            if (e.size() == 2) link(e[0], e[1]);
            else if (e.size() == 4) {  // saddle: decide by the centre value
                bool centreNeg = (bl + br + tr + tl) * 0.25 < 0;
                if ((bl < 0) == centreNeg) { link(eb, er); link(et, el); }
                else { link(eb, el); link(er, et); }
            }
        }
    std::vector<char> seen(total, 0);
    auto walk = [&](int start, bool closedLoop) {
        Polyline pl;
        int prev = -1, cur = start;
        for (;;) {
            seen[cur] = 1;
            pl.pts.push_back(P[cur]);
            int next = -1;
            for (int k = 0; k < 2; ++k) if (nb[cur][k] >= 0 && nb[cur][k] != prev && !seen[nb[cur][k]]) { next = nb[cur][k]; break; }
            if (next < 0) break;
            prev = cur;
            cur = next;
        }
        pl.closed = closedLoop;
        if (pl.pts.size() > 1) out.push_back(std::move(pl));
    };
    for (int id = 0; id < total; ++id)  // open chains start at their ends
        if (has[id] && !seen[id] && (nb[id][0] < 0 || nb[id][1] < 0)) walk(id, false);
    for (int id = 0; id < total; ++id)  // what is left are closed loops
        if (has[id] && !seen[id]) walk(id, true);
    return out;
}

std::vector<std::vector<std::array<double, 2>>> dashPolyline(const Polyline& pl, double on, double off) {
    std::vector<std::vector<std::array<double, 2>>> dashes;
    if (pl.pts.size() < 2 || on <= 0) return dashes;
    std::vector<std::array<double, 2>> pts = pl.pts;
    if (pl.closed) pts.push_back(pl.pts.front());
    bool drawing = true;
    double left = on;  // length left in the current dash / gap
    std::vector<std::array<double, 2>> cur = {pts[0]};
    for (size_t k = 0; k + 1 < pts.size(); ++k) {
        double ax = pts[k][0], ay = pts[k][1], bx = pts[k + 1][0], by = pts[k + 1][1];
        double len = std::hypot(bx - ax, by - ay), pos = 0;
        while (len - pos > left) {
            pos += left;
            double t = len > 0 ? pos / len : 0;
            std::array<double, 2> p = {ax + (bx - ax) * t, ay + (by - ay) * t};
            if (drawing) { cur.push_back(p); dashes.push_back(cur); cur.clear(); }
            else cur = {p};
            drawing = !drawing;
            left = drawing ? on : off;
        }
        left -= len - pos;
        if (drawing) cur.push_back(pts[k + 1]);
    }
    if (drawing && cur.size() > 1) dashes.push_back(cur);
    return dashes;
}
}  // namespace calc

namespace calc {
std::vector<std::array<double, 2>> cornerPoints(const std::vector<Edge>& edges, const NodeP& region, Env env, double x0, double y0,
                                                double x1, double y1) {
    std::vector<std::array<double, 2>> out;
    auto is = [&](const NodeP& c, double x, double y) {
        if (!c) return true;
        env.set("x", x);
        env.set("y", y);
        try { return evalCondition(*c, env); } catch (const std::exception&) { return false; }
    };
    for (size_t i = 0; i < edges.size(); ++i)
        for (size_t j = i + 1; j < edges.size(); ++j) {
            bool infinite = false;
            for (auto& p : solveSystem({edges[i], edges[j]}, nullptr, env, x0, y0, x1, y1, infinite, 80)) {
                const double probe = 1e-6 * (1 + std::hypot(p[0], p[1]));  // relative to the point, not to the view
                bool seen = false;
                for (auto& o : out) seen = seen || std::hypot(o[0] - p[0], o[1] - p[1]) < 10 * probe;
                if (seen) continue;
                bool inside = false, outside = false, first = false, second = false;  // a corner lies on the boundary of the region
                for (int k = 0; k < 16; ++k) {
                    const double t = (k + 0.5) * std::acos(-1.0) / 8, px = p[0] + probe * std::cos(t), py = p[1] + probe * std::sin(t);
                    (is(region, px, py) ? inside : outside) = true;
                    first = first || is(edges[i].cond, px, py);
                    second = second || is(edges[j].cond, px, py);
                }
                if (inside && outside && first && second) out.push_back(p);
            }
        }
    return out;
}
}  // namespace calc

namespace calc {
// Accuracy is relative to the point itself, so a root has the same value at every zoom. Two areas are searched:
// a fixed one around the origin (the same roots at every zoom) and the given one.
std::vector<std::array<double, 2>> solveSystem(const std::vector<Edge>& equations, const NodeP& cond, Env env, double x0, double y0,
                                               double x1, double y1, bool& infinite, int cells) {
    std::vector<std::array<double, 2>> out;
    infinite = false;
    const size_t count = equations.size();
    if (!count || cells < 4) return out;
    auto at = [&](double x, double y) { env.set("x", x); env.set("y", y); };
    auto f = [&](const Edge& e, double x, double y) {
        at(x, y);
        try { return realValue(eval(*e.f, env)); } catch (const std::exception&) { return std::nan(""); }
    };
    auto step = [](double v) { return 1e-6 * (1 + std::fabs(v)); };
    auto gradient = [&](const Edge& e, double x, double y, double& gx, double& gy) {
        const double hx = step(x), hy = step(y);
        auto slope = [&](double up, double down, double h) {  // one side only at the edge of the domain
            if (std::isnan(up)) return (f(e, x, y) - down) / h;
            if (std::isnan(down)) return (up - f(e, x, y)) / h;
            return (up - down) / (2 * h);
        };
        gx = slope(f(e, x + hx, y), f(e, x - hx, y), hx);
        gy = slope(f(e, x, y + hy), f(e, x, y - hy), hy);
    };
    auto solves = [&](double x, double y, double tolerance) {  // |f| / |grad f| is about the distance to the curve
        for (const Edge& e : equations) {
            double gx, gy;
            gradient(e, x, y, gx, gy);
            if (!(std::fabs(f(e, x, y)) <= tolerance * (1 + std::hypot(x, y)) * std::max(std::hypot(gx, gy), 1e-3))) return false;
        }
        return true;
    };
    auto cost = [&](double x, double y) {
        double c = 0;
        for (const Edge& e : equations) c += std::pow(f(e, x, y), 2);
        return c;
    };
    // damped least squares (Levenberg-Marquardt) from one start point; false = stop, the solutions are not isolated
    auto refine = [&](double x, double y) {
        double damping = 1e-3, now = cost(x, y);
        for (int it = 0; it < 90 && now > 0; ++it) {
            double a = 0, b = 0, d = 0, p = 0, q = 0;  // J^T J and J^T f
            for (const Edge& e : equations) {
                double gx, gy;
                gradient(e, x, y, gx, gy);
                const double v = f(e, x, y);
                a += gx * gx; b += gx * gy; d += gy * gy; p += gx * v; q += gy * v;
            }
            const double m = damping * (a + d), det = (a + m) * (d + m) - b * b;
            if (!(det > 0)) break;
            double nx = x - ((d + m) * p - b * q) / det, ny = y - ((a + m) * q - b * p) / det, next = cost(nx, ny);
            for (int k = 0; k < 40 && std::isnan(next); ++k) {  // the step left the domain: go part of the way
                nx = 0.5 * (x + nx);
                ny = 0.5 * (y + ny);
                next = cost(nx, ny);
            }
            if (next < now) {
                const bool small = std::hypot(nx - x, ny - y) < 1e-14 * (1 + std::hypot(x, y));
                x = nx; y = ny; now = next; damping *= 0.1;
                if (small) break;
            } else damping *= 10;
            if (damping > 1e8) break;
        }
        if (!std::isfinite(x) || !std::isfinite(y)) return true;
        for (auto& o : out)
            if (std::hypot(o[0] - x, o[1] - y) < 1e-5 * (1 + std::hypot(x, y))) return true;
        if (!solves(x, y, 1e-9)) return true;
        // a solution that can slide along a curve: the equations have infinitely many common points
        double gx, gy;
        gradient(equations.front(), x, y, gx, gy);
        const double g = std::hypot(gx, gy);
        if (g > 0) {
            const double slide = 1e-3 * (1 + std::hypot(x, y));
            double px = x - slide * gy / g, py = y + slide * gx / g;
            double qx, qy;
            gradient(equations.front(), px, py, qx, qy);
            if (qx * qx + qy * qy > 0) {  // one Newton step back onto the curve
                const double back = f(equations.front(), px, py) / (qx * qx + qy * qy);
                px -= back * qx;
                py -= back * qy;
            }
            if (solves(px, py, 1e-10)) { infinite = true; return false; }
        }
        if (cond) {
            at(x, y);
            try { if (!evalCondition(*cond, env)) return true; } catch (const std::exception&) { return true; }
        }
        if (out.size() < 500) out.push_back({x, y});
        return true;
    };
    auto search = [&](double ax, double ay, double bx, double by) {
        const int n = cells, w = n + 1;
        const double cw = (bx - ax) / n, ch = (by - ay) / n;
        std::vector<double> v(static_cast<size_t>(w) * w * count);
        for (int j = 0; j < w; ++j)
            for (int i = 0; i < w; ++i)
                for (size_t k = 0; k < count; ++k) v[(static_cast<size_t>(j) * w + i) * count + k] = f(equations[k], ax + i * cw, ay + j * ch);
        int candidates = 0;
        for (int j = 0; j < n; ++j)
            for (int i = 0; i < n && candidates < 1500; ++i) {
                bool all = true;  // every equation changes its sign (or is zero) in this cell
                for (size_t k = 0; all && k < count; ++k) {
                    bool low = false, high = false;
                    for (int c : {j * w + i, j * w + i + 1, (j + 1) * w + i, (j + 1) * w + i + 1}) {
                        const double value = v[static_cast<size_t>(c) * count + k];
                        low = low || value <= 0;
                        high = high || value >= 0;
                    }
                    all = low && high;
                }
                if (!all) continue;
                ++candidates;
                for (int s = 0; s < 4; ++s)  // two roots can share a cell
                    if (!refine(ax + cw * (i + 0.27 + 0.5 * (s % 2)), ay + ch * (j + 0.23 + 0.5 * (s / 2)))) return false;
            }
        for (int s = 0; s < 144; ++s)  // curves that only touch do not change sign
            if (!refine(ax + (bx - ax) * (s % 12 + 0.47) / 12, ay + (by - ay) * (s / 12 + 0.53) / 12)) return false;
        return true;
    };
    const double fixed = 20;
    if (!search(-fixed, -fixed, fixed, fixed) || !search(x0, y0, x1, y1)) out.clear();
    std::sort(out.begin(), out.end());
    return out;
}
}  // namespace calc
