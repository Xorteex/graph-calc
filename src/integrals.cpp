// Integrals over regions (iint, iiint) and around closed paths (oint). CPU only.
#include <algorithm>
#include <cmath>
#include <functional>

#include "calc.hpp"

namespace calc {
namespace {
[[noreturn]] void fail(const std::string& m) { throw std::runtime_error(m); }

// Gauss-Legendre nodes on [-1, 1]
void gauss(int n, std::vector<double>& x, std::vector<double>& w) {
    const double pi = std::acos(-1.0);
    x.resize(n);
    w.resize(n);
    for (int i = 0; i < n; ++i) {
        double t = std::cos(pi * (i + 0.75) / (n + 0.5)), d = 0;
        for (int it = 0; it < 100; ++it) {
            double p0 = 1, p1 = t;
            for (int k = 2; k <= n; ++k) { const double p2 = ((2 * k - 1) * t * p1 - (k - 1) * p0) / k; p0 = p1; p1 = p2; }
            d = n * (t * p1 - p0) / (t * t - 1);
            const double step = p1 / d;
            t -= step;
            if (std::fabs(step) < 1e-15) break;
        }
        x[i] = t;
        w[i] = 2 / ((1 - t * t) * d * d);
    }
}

struct Region {
    const Node& node;
    Env& env;
    std::vector<std::string> vars;
    std::vector<double> lo, hi, gx, gw, at;
    long long steps = 0;

    bool inside() {
        if (++steps > 20000000) fail("the integral needs too much work");
        for (size_t i = 0; i < vars.size(); ++i) env.set(vars[i], at[i]);
        return evalCondition(*node.a[0], env);
    }
    // the integral along the last coordinate: find where the region starts and ends, then Gauss
    cd line() {
        const size_t d = vars.size() - 1;
        const int n = vars.size() == 2 ? 200 : 24;
        std::vector<double> ends;
        bool was = false;
        double before = lo[d];
        auto is = [&](double v) { at[d] = v; return inside(); };
        for (int i = 0; i <= n; ++i) {
            const double v = lo[d] + (hi[d] - lo[d]) * i / n;  // both ends: they lie outside the region
            if (is(v) != was) {
                double a = before, b = v;
                for (int k = 0; k < 30; ++k) {
                    const double m = 0.5 * (a + b);
                    (is(m) == was ? a : b) = m;
                }
                ends.push_back(0.5 * (a + b));
                was = !was;
            }
            before = v;
        }
        if (was) ends.push_back(hi[d]);
        cd sum = 0;
        for (size_t k = 0; k + 1 < ends.size(); k += 2) {
            const double mid = 0.5 * (ends[k] + ends[k + 1]), half = 0.5 * (ends[k + 1] - ends[k]);
            for (size_t i = 0; i < gx.size(); ++i) {
                at[d] = mid + half * gx[i];
                for (size_t j = 0; j < vars.size(); ++j) env.set(vars[j], at[j]);
                sum += gw[i] * half * eval(*node.a[1], env);
            }
        }
        return sum;
    }
    cd integrate(size_t d) {  // adaptive Simpson along an outer coordinate
        if (d + 1 == vars.size()) return line();
        auto g = [&](double v) { at[d] = v; return integrate(d + 1); };
        const double tolerance = vars.size() == 2 ? 1e-7 : 1e-3;
        const int deepest = vars.size() == 2 ? 18 : 10;
        std::function<cd(double, double, cd, cd, cd, double, int)> adapt = [&](double a, double b, cd fa, cd fm, cd fb, double tol, int depth) -> cd {
            const double m = 0.5 * (a + b);
            const cd fl = g(0.5 * (a + m)), fr = g(0.5 * (m + b));
            const cd whole = (b - a) / 6 * (fa + 4.0 * fm + fb), halves = (b - a) / 12 * (fa + 4.0 * fl + 2.0 * fm + 4.0 * fr + fb);
            // the first levels always split: two estimates can agree by chance
            if (depth <= 0 || (depth <= deepest - 3 && std::abs(halves - whole) <= 15 * tol)) return halves + (halves - whole) / 15.0;
            const double next = std::max(tol / 2, tolerance * 1e-3);
            return adapt(a, m, fa, fl, fm, next, depth - 1) + adapt(m, b, fm, fr, fb, next, depth - 1);
        };
        const int panels = vars.size() == 2 ? 16 : 6;
        const double step = (hi[d] - lo[d]) / panels;
        cd sum = 0, left = g(lo[d]);
        for (int i = 0; i < panels; ++i) {
            const double a = lo[d] + i * step, b = a + step;
            const cd right = g(b), middle = g(0.5 * (a + b));
            sum += adapt(a, b, left, middle, right, tolerance / panels, deepest);
            left = right;
        }
        return sum;
    }
    // the box of the sample points that are inside, widened by two cells: sharp corners fall between samples
    bool look(const std::vector<double>& from, const std::vector<double>& to, int n) {
        const size_t dim = vars.size();
        std::vector<double> mn(dim, 1e300), mx(dim, -1e300);
        std::vector<int> i(dim, 0);
        for (;;) {
            for (size_t d = 0; d < dim; ++d) at[d] = from[d] + (to[d] - from[d]) * (i[d] + 0.5) / n;
            if (inside())
                for (size_t d = 0; d < dim; ++d) { mn[d] = std::min(mn[d], at[d]); mx[d] = std::max(mx[d], at[d]); }
            size_t d = 0;
            while (d < dim && ++i[d] == n) i[d++] = 0;
            if (d == dim) break;
        }
        if (mn[0] > mx[0]) return false;
        for (size_t d = 0; d < dim; ++d) {
            const double cell = (to[d] - from[d]) / n;
            lo[d] = mn[d] - 2 * cell;
            hi[d] = mx[d] + 2 * cell;
        }
        return true;
    }
    void bounds() {
        const size_t dim = vars.size();
        const int n = dim == 2 ? 400 : 80;
        for (double size : {50.0, 2.0}) {  // a coarse look first; a small region near the origin needs a finer one
            if (!look(std::vector<double>(dim, -size), std::vector<double>(dim, size), n)) continue;
            for (size_t d = 0; d < dim; ++d)
                if (lo[d] < -size + 0.5 * size / n || hi[d] > size - 0.5 * size / n) fail("the region must be bounded");
            const std::vector<double> from = lo, to = hi;
            look(from, to, n);  // the second look makes the box tight
            return;
        }
        fail("the region is empty or too small");
    }
};

// keeps the variables that an integral binds
struct Saved {
    Env& env;
    std::vector<std::pair<int, std::pair<cd, char>>> old;
    Saved(Env& e, const std::vector<std::string>& names) : env(e) {
        for (auto& n : names) {
            const int id = intern(n);
            const bool had = id < static_cast<int>(env.def.size()) && env.def[id];
            old.push_back({id, {had ? env.vals[id] : cd(0), had}});
            env.set(n, 0);
        }
    }
    ~Saved() {
        for (auto& o : old) { env.vals[o.first] = o.second.first; env.def[o.first] = o.second.second; }
    }
};
}  // namespace

cd evalRegionIntegral(const Node& n, Env& env) {
    Region r{n, env, n.name == "x,y" ? std::vector<std::string>{"x", "y"} : std::vector<std::string>{"x", "y", "z"}, {}, {}, {}, {}, {}};
    Saved saved(env, r.vars);
    r.lo.assign(r.vars.size(), 0);
    r.hi = r.at = r.lo;
    gauss(r.vars.size() == 2 ? 32 : 4, r.gx, r.gw);
    r.bounds();
    return r.integrate(0);
}

// a = {path..., integrand...}; name = "dz", "ds" or "dr"; path kind in num: 0 circle {center, radius}, 1 (x(t), y(t)), 2 z(t).
// Kind 3 is residue(f, a): name "res", a = {a, f}.
cd pathPoint(const Node& n, Env& env, double t) {
    const int kind = static_cast<int>(n.num);
    env.set("t", t);
    if (kind == 0) {
        const cd center = eval(*n.a[0], env);
        const double radius = eval(*n.a[1], env).real();
        if (!(radius > 0)) fail("the radius must be positive");
        return center + std::polar(radius, t);
    }
    if (kind == 2) return eval(*n.a[0], env);
    return cd(eval(*n.a[0], env).real(), eval(*n.a[1], env).real());
}

NodeP findPath(const NodeP& n) {
    if (!n) return nullptr;
    if (n->k == K::PathInt && n->num != 3) return n;
    for (auto& c : n->a)
        if (NodeP p = findPath(c)) return p;
    return nullptr;
}

cd evalPathIntegral(const Node& n, Env& env) {
    const double pi = std::acos(-1.0);
    const int kind = static_cast<int>(n.num);
    if (kind == 3) {
        if (!env.complexMode) fail("use Complex mode for a residue");
        const cd a = eval(*n.a[0], env);
        Saved saved(env, {"t", "x", "y", "z"});
        cd out;
        const ComplexFn f = [&](cd z) {
            env.set("z", z);
            env.set("x", z.real());
            env.set("y", z.imag());
            return eval(*n.a[1], env);
        };
        if (!residueAt(f, a, out)) fail("no stable residue at this point (a branch cut, or singularities that are too close)");
        return out;
    }
    const size_t first = kind == 2 ? 1 : 2;  // the first integrand
    if (n.name == "dz" && !env.complexMode) fail("use Complex mode for an integral with dz");
    Saved saved(env, {"t", "x", "y", "z"});
    auto path = [&](double t) { return pathPoint(n, env, t); };
    const cd start = path(0);
    if (!(std::abs(path(2 * pi) - start) < 1e-7 * (1 + std::abs(start)))) fail("the path is not closed (t runs from 0 to 2 pi)");
    const int N = 4000;
    const double dt = 2 * pi / N, h = 1e-5;
    cd sum = 0;
    for (int i = 0; i < N; ++i) {
        const double t = i * dt + 0.3 * dt;
        const cd d = (-path(t + 2 * h) + 8.0 * path(t + h) - 8.0 * path(t - h) + path(t - 2 * h)) / (12 * h), z = path(t);
        env.set("t", t);
        env.set("x", z.real());
        env.set("y", z.imag());
        env.set("z", z);
        if (n.name == "dz") sum += eval(*n.a[first], env) * d * dt;
        else if (n.name == "ds") sum += eval(*n.a[first], env) * std::abs(d) * dt;
        else sum += (eval(*n.a[first], env) * d.real() + eval(*n.a[first + 1], env) * d.imag()) * dt;
    }
    if (std::fabs(sum.real()) < 1e-12) sum = cd(0, sum.imag());
    if (std::fabs(sum.imag()) < 1e-12) sum = sum.real();
    return sum;
}
}  // namespace calc
