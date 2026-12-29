// Solvers for systems of equations: exact forms, Gauss elimination, linear programming, roots and equilibria. No user interface.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "calc.hpp"

namespace calc {
namespace {
const double PI_ = std::acos(-1.0);
std::string dec(double v) {
    char b[48];
    std::snprintf(b, sizeof b, "%.10g", v);
    return b;
}
std::string num(double v) {  // exact form if one is recognized, else a decimal
    const std::string e = exactForm(v);
    return e.empty() ? dec(v) : e;
}
std::string point(const std::vector<std::string>& vars, const std::vector<double>& v) {
    std::string s;
    for (size_t i = 0; i < vars.size(); ++i) s += (i ? ", " : "") + vars[i] + " = " + num(v[i]);
    return s;
}
double valueAt(const NodeP& f, Env& env, const std::vector<std::string>& vars, const std::vector<double>& x) {
    for (size_t i = 0; i < vars.size(); ++i) env.set(vars[i], x[i]);
    try {
        const cd v = eval(*f, env);
        return std::fabs(v.imag()) <= 1e-9 * (1 + std::fabs(v.real())) ? v.real() : std::nan("");
    } catch (const std::exception&) { return std::nan(""); }
}
// f(x) = a.x + c if f is linear; checked at a few other points
bool linearPart(const NodeP& f, Env& env, const std::vector<std::string>& vars, std::vector<double>& a, double& c) {
    std::vector<double> x(vars.size(), 0.0);
    c = valueAt(f, env, vars, x);
    a.assign(vars.size(), 0.0);
    double scale = std::fabs(c);
    for (size_t i = 0; i < vars.size(); ++i) {
        x.assign(vars.size(), 0.0);
        x[i] = 1;
        a[i] = valueAt(f, env, vars, x) - c;
        scale += std::fabs(a[i]);
    }
    for (int t = 1; t <= 4; ++t) {
        double expected = c;
        for (size_t i = 0; i < vars.size(); ++i) {
            x[i] = (t % 2 ? 1 : -1) * (1.7 * t + 2.3 * static_cast<double>(i) * t) + 0.37;
            expected += a[i] * x[i];
        }
        if (!(std::fabs(valueAt(f, env, vars, x) - expected) <= 1e-9 * (1 + scale * 40))) return false;
    }
    return std::isfinite(scale);
}
}  // namespace

std::string exactForm(double x) {
    if (!std::isfinite(x) || std::fabs(x) > 1e9) return "";
    const double tol = 1e-11 * std::max(1.0, std::fabs(x));
    for (int q = 1; q <= 1000; ++q) {  // fraction
        const double p = std::round(x * q);
        if (std::fabs(x - p / q) > tol) continue;
        char b[48];
        if (q == 1) std::snprintf(b, sizeof b, "%.0f", p == 0 ? 0.0 : p);
        else std::snprintf(b, sizeof b, "%.0f/%d", p, q);
        return b;
    }
    if (std::fabs(x) > 1000) return "";
    for (int a = 1; a <= 12; ++a)  // root of a x^2 + b x + c = 0 with small integers
        for (int k = 0; k <= 100; ++k) {
            const int b = k % 2 ? -(k + 1) / 2 : k / 2;
            const double cexact = -(a * x * x + b * x), c = std::round(cexact);
            if (std::fabs(c) > 200 || std::fabs(cexact - c) > 1e-10 * std::max(1.0, a * x * x)) continue;
            long long d = static_cast<long long>(b) * b - 4LL * a * static_cast<long long>(c);
            if (d <= 0) continue;
            long long out = 1;
            for (long long f = 2; f * f <= d; ++f)
                while (d % (f * f) == 0) { d /= f * f; out *= f; }
            if (d == 1) continue;  // rational: found above or too complex
            const double root = out * std::sqrt(static_cast<double>(d));
            const int sign = std::fabs((-b + root) / (2 * a) - x) < std::fabs((-b - root) / (2 * a) - x) ? 1 : -1;
            long long p = -b, r = out, q = 2 * a;
            auto gcd = [](long long u, long long v) { u = std::llabs(u); v = std::llabs(v); while (v) { const long long t = u % v; u = v; v = t; } return u; };
            const long long g = gcd(gcd(p, r), q);
            p /= g; r /= g; q /= g;
            const std::string surd = (r == 1 ? std::string() : std::to_string(r)) + "\xe2\x88\x9a" + std::to_string(d);
            std::string s = p == 0 ? (sign < 0 ? "-" : "") + surd : std::to_string(p) + (sign < 0 ? "-" : "+") + surd;
            if (q != 1) s = (p == 0 ? s : "(" + s + ")") + "/" + std::to_string(q);
            return s;
        }
    return "";
}

LinearResult solveLinear(const std::vector<NodeP>& f, const std::vector<std::string>& vars, Env env) {
    LinearResult r;
    const size_t n = vars.size();
    std::vector<std::vector<double>> m;
    for (const NodeP& e : f) {
        std::vector<double> a;
        double c;
        if (!linearPart(e, env, vars, a, c)) return r;
        a.push_back(-c);
        m.push_back(a);
    }
    r.linear = true;
    auto show = [&](const std::string& what) {
        std::string s = what;
        for (auto& row : m) {
            s += "\n  [";
            for (size_t k = 0; k <= n; ++k) s += (k == n ? " | " : k ? "  " : " ") + num(row[k]);
            s += " ]";
        }
        r.steps.push_back(s);
    };
    auto R = [](size_t i) { return "R" + std::to_string(i + 1); };
    show("matrix");
    std::vector<size_t> pivotOf;  // column of the pivot in row i
    size_t row = 0;
    for (size_t col = 0; col < n && row < m.size(); ++col) {
        size_t best = row;
        for (size_t i = row + 1; i < m.size(); ++i)
            if (std::fabs(m[i][col]) > std::fabs(m[best][col])) best = i;
        if (std::fabs(m[best][col]) < 1e-9) continue;
        if (std::fabs(m[row][col]) < 1e-9) { std::swap(m[row], m[best]); show(R(row) + " <-> " + R(best)); }
        const double pivot = m[row][col];
        if (std::fabs(pivot - 1) > 1e-12) {
            for (double& v : m[row]) v /= pivot;
            show(R(row) + " / (" + num(pivot) + ")");
        }
        for (size_t i = 0; i < m.size(); ++i) {
            const double k = m[i][col];
            if (i == row || std::fabs(k) < 1e-12) continue;
            for (size_t j = 0; j <= n; ++j) {
                m[i][j] -= k * m[row][j];
                if (std::fabs(m[i][j]) < 1e-11) m[i][j] = 0;
            }
            show(R(i) + " - (" + num(k) + ") " + R(row));
        }
        pivotOf.push_back(col);
        ++row;
    }
    for (size_t i = row; i < m.size(); ++i)
        if (std::fabs(m[i][n]) > 1e-9) { r.kind = 2; r.answer = "no solution"; return r; }
    if (pivotOf.size() == n) {
        r.kind = 0;
        for (size_t i = 0; i < n; ++i) r.solution.push_back(m[i][n]);
        r.answer = point(vars, r.solution);
        return r;
    }
    r.kind = 1;
    r.answer = "infinitely many solutions:";
    for (size_t i = 0; i < pivotOf.size(); ++i) {
        std::string s = std::fabs(m[i][n]) > 1e-12 ? num(m[i][n]) : "";
        for (size_t j = 0; j < n; ++j) {
            const double k = -m[i][j];
            if (j == pivotOf[i] || std::fabs(k) < 1e-12) continue;
            s += s.empty() ? (k < 0 ? "-" : "") : (k < 0 ? " - " : " + ");
            s += (std::fabs(std::fabs(k) - 1) < 1e-12 ? "" : num(std::fabs(k))) + vars[j];
        }
        r.answer += (i ? ", " : " ") + vars[pivotOf[i]] + " = " + (s.empty() ? "0" : s);
    }
    return r;
}

LinearProgram solveLinearProgram(const std::vector<Edge>& constraints, const NodeP& goal, bool maximize, const std::vector<bool>& equal, Env env) {
    LinearProgram r;
    const std::vector<std::string> vars = {"x", "y"};
    struct Half { double a, b, c; };  // a x + b y <= c
    std::vector<Half> h;
    std::vector<double> g;
    double g0;
    if (!linearPart(goal, env, vars, g, g0)) { r.answer = "the goal must be linear in x and y"; return r; }
    for (size_t i = 0; i < constraints.size(); ++i) {
        std::vector<double> a;
        double c;
        if (!linearPart(constraints[i].f, env, vars, a, c)) { r.answer = "linear programming needs linear inequalities"; return r; }
        const double len = std::hypot(a[0], a[1]);
        if (len < 1e-12) continue;
        h.push_back({a[0] / len, a[1] / len, -c / len});  // the edge is oriented as f <= 0
        if (equal[i]) h.push_back({-a[0] / len, -a[1] / len, c / len});
    }
    auto inside = [&](double x, double y) {
        for (auto& q : h)
            if (q.a * x + q.b * y > q.c + 1e-9 * (1 + std::fabs(q.c))) return false;
        return true;
    };
    std::vector<std::array<double, 2>> candidates;
    for (size_t i = 0; i < h.size(); ++i)
        for (size_t j = i + 1; j < h.size(); ++j) {
            const double det = h[i].a * h[j].b - h[i].b * h[j].a;
            if (std::fabs(det) < 1e-12) continue;
            const double x = (h[i].c * h[j].b - h[i].b * h[j].c) / det, y = (h[i].a * h[j].c - h[i].c * h[j].a) / det;
            if (!inside(x, y)) continue;
            bool seen = false;
            for (auto& p : r.corners) seen = seen || std::hypot(p[0] - x, p[1] - y) < 1e-7;
            if (!seen) r.corners.push_back({x, y});
        }
    candidates = r.corners;
    if (candidates.empty())  // no corner: a half plane or a strip. Test one point of each boundary line.
        for (auto& q : h)
            if (inside(q.a * q.c, q.b * q.c)) candidates.push_back({q.a * q.c, q.b * q.c});
    if (candidates.empty() && !h.empty()) { r.answer = "no point satisfies all conditions"; return r; }
    const double s = maximize ? 1 : -1, ga = s * g[0], gb = s * g[1];
    std::vector<std::array<double, 2>> directions = {{ga, gb}};
    for (auto& q : h) { directions.push_back({-q.b, q.a}); directions.push_back({q.b, -q.a}); }
    for (auto& d : directions) {  // a direction that stays in the region and improves the goal
        bool free = ga * d[0] + gb * d[1] > 1e-9;
        for (auto& q : h) free = free && q.a * d[0] + q.b * d[1] <= 1e-9;
        if (free) { r.answer = std::string("unbounded: no ") + (maximize ? "maximum" : "minimum"); return r; }
    }
    if (candidates.empty()) { r.answer = "add inequalities"; return r; }
    size_t best = 0;
    auto goalAt = [&](size_t i) { return g0 + g[0] * candidates[i][0] + g[1] * candidates[i][1]; };
    for (size_t i = 1; i < candidates.size(); ++i)
        if (s * goalAt(i) > s * goalAt(best)) best = i;
    r.ok = true;
    r.at = candidates[best];
    r.value = goalAt(best);
    r.answer = std::string(maximize ? "maximum " : "minimum ") + num(r.value) + " at (" + num(r.at[0]) + ", " + num(r.at[1]) + ")";
    return r;
}

// ---- roots of one equation -----------------------------------------------------------------------------------------
bool polynomial(const NodeP& n, const std::string& var, Env& env, std::vector<cd>& out) {
    auto trim = [](std::vector<cd>& p) { while (p.size() > 1 && std::abs(p.back()) == 0) p.pop_back(); };
    if (!dependsOn(*n, var)) {
        try { out = {eval(*n, env)}; } catch (const std::exception&) { return false; }
        return std::isfinite(out[0].real()) && std::isfinite(out[0].imag());
    }
    std::vector<cd> a, b;
    switch (n->k) {
        case K::Var: out = {0, 1}; return true;
        case K::Neg:
            if (!polynomial(n->a[0], var, env, out)) return false;
            for (cd& v : out) v = -v;
            return true;
        case K::Add: case K::Sub:
            if (!polynomial(n->a[0], var, env, a) || !polynomial(n->a[1], var, env, b)) return false;
            out.assign(std::max(a.size(), b.size()), 0);
            for (size_t i = 0; i < a.size(); ++i) out[i] += a[i];
            for (size_t i = 0; i < b.size(); ++i) out[i] += n->k == K::Add ? b[i] : -b[i];
            trim(out);
            return true;
        case K::Mul:
            if (!polynomial(n->a[0], var, env, a) || !polynomial(n->a[1], var, env, b) || a.size() + b.size() > 40) return false;
            out.assign(a.size() + b.size() - 1, 0);
            for (size_t i = 0; i < a.size(); ++i)
                for (size_t j = 0; j < b.size(); ++j) out[i + j] += a[i] * b[j];
            trim(out);
            return true;
        case K::Div:
            if (dependsOn(*n->a[1], var) || !polynomial(n->a[0], var, env, out) || !polynomial(n->a[1], var, env, b) || b[0] == cd(0)) return false;
            for (cd& v : out) v /= b[0];
            return true;
        case K::Pow: {
            int e;
            if (!intLiteral(*n->a[1], e) || e < 0 || e > 30 || !polynomial(n->a[0], var, env, a)) return false;
            out = {1};
            for (int k = 0; k < e; ++k) {
                if (out.size() + a.size() > 40) return false;
                std::vector<cd> p(out.size() + a.size() - 1, 0);
                for (size_t i = 0; i < out.size(); ++i)
                    for (size_t j = 0; j < a.size(); ++j) p[i + j] += out[i] * a[j];
                out = p;
            }
            trim(out);
            return true;
        }
        default: return false;
    }
}

std::vector<cd> polynomialRoots(const std::vector<cd>& c) {  // Aberth - Ehrlich
    const int n = static_cast<int>(c.size()) - 1;
    std::vector<cd> z;
    if (n < 1) return z;
    double radius = 0;
    for (int i = 0; i < n; ++i) radius = std::max(radius, std::pow(std::abs(c[i] / c[n]), 1.0 / (n - i)));
    for (int k = 0; k < n; ++k) z.push_back(std::polar(radius + 0.5, 2 * PI_ * k / n + 0.4));
    for (int it = 0; it < 200; ++it) {
        double moved = 0;
        for (int i = 0; i < n; ++i) {
            cd p = c[n], d = 0, others = 0;
            for (int k = n - 1; k >= 0; --k) { d = d * z[i] + p; p = p * z[i] + c[k]; }
            if (p == cd(0)) continue;
            for (int j = 0; j < n; ++j)
                if (j != i && z[i] != z[j]) others += 1.0 / (z[i] - z[j]);
            const cd ratio = p / d, step = ratio / (1.0 - ratio * others);
            if (!std::isfinite(step.real()) || !std::isfinite(step.imag())) continue;
            z[i] -= step;
            moved = std::max(moved, std::abs(step) / (1 + std::abs(z[i])));
        }
        if (moved < 1e-15) break;
    }
    // a root of higher order comes out as a small cluster: replace it with its mean
    std::vector<cd> out;
    std::vector<char> used(z.size(), 0);
    for (size_t i = 0; i < z.size(); ++i) {
        if (used[i]) continue;
        cd sum = 0;
        int count = 0;
        for (size_t j = i; j < z.size(); ++j)
            if (!used[j] && std::abs(z[j] - z[i]) < 1e-4 * (1 + std::abs(z[i]))) { sum += z[j]; used[j] = 1; ++count; }
        cd r = sum / static_cast<double>(count);
        if (std::fabs(r.imag()) < 1e-9 * (1 + std::abs(r))) r = r.real();
        if (std::fabs(r.real()) < 1e-12) r = cd(0, r.imag());
        out.push_back(r);
    }
    std::sort(out.begin(), out.end(), [](cd a, cd b) { return a.real() != b.real() ? a.real() < b.real() : a.imag() < b.imag(); });
    return out;
}

// Newton's method for f(v) = 0 with as many unknowns as equations, from many start values.
std::vector<std::vector<cd>> solveComplex(const std::vector<NodeP>& f, const std::vector<std::string>& vars, Env env) {
    const size_t n = vars.size();
    std::vector<std::vector<cd>> out;
    if (f.size() != n || n == 0 || n > 4) return out;
    auto at = [&](const std::vector<cd>& v, size_t i) {
        for (size_t k = 0; k < n; ++k) env.set(vars[k], v[k]);
        try { return eval(*f[i], env); } catch (const std::exception&) { return cd(std::nan(""), 0); }
    };
    for (int s = 0; s < 120 && out.size() < 60; ++s) {
        std::vector<cd> v(n);
        for (size_t k = 0; k < n; ++k)  // a spiral of start values, different for each unknown
            v[k] = std::polar(0.15 + 0.07 * ((s * (2 * static_cast<int>(k) + 1)) % 120), 2.39996 * (s + 17 * static_cast<int>(k)) + 0.1);
        bool found = false;
        for (int it = 0; it < 60 && !found; ++it) {
            std::vector<std::vector<cd>> j(n, std::vector<cd>(n + 1));
            for (size_t i = 0; i < n; ++i) {
                j[i][n] = at(v, i);
                for (size_t k = 0; k < n; ++k) {
                    std::vector<cd> w = v;
                    const double h = 1e-7 * (1 + std::abs(v[k]));
                    w[k] += h;
                    const cd hi = at(w, i);
                    w[k] -= 2 * h;
                    j[i][k] = (hi - at(w, i)) / (2 * h);
                }
            }
            bool singular = false;
            for (size_t c = 0; c < n && !singular; ++c) {
                size_t p = c;
                for (size_t i = c + 1; i < n; ++i)
                    if (std::abs(j[i][c]) > std::abs(j[p][c])) p = i;
                std::swap(j[c], j[p]);
                if (!(std::abs(j[c][c]) > 1e-14)) { singular = true; break; }
                for (size_t i = 0; i < n; ++i) {
                    if (i == c) continue;
                    const cd q = j[i][c] / j[c][c];
                    for (size_t k = c; k <= n; ++k) j[i][k] -= q * j[c][k];
                }
            }
            if (singular) break;
            double step = 0;
            for (size_t k = 0; k < n; ++k) {
                const cd d = j[k][n] / j[k][k];
                v[k] -= d;
                step = std::max(step, std::abs(d) / (1 + std::abs(v[k])));
            }
            found = step < 1e-11;
        }
        for (size_t i = 0; found && i < n; ++i) found = std::abs(at(v, i)) < 1e-7;
        if (!found) continue;
        for (cd& x : v) {
            if (std::fabs(x.imag()) < 1e-9 * (1 + std::abs(x))) x = x.real();
            if (std::fabs(x.real()) < 1e-10) x = cd(0, x.imag());
        }
        bool seen = false;
        for (auto& o : out) {
            double d = 0;
            for (size_t k = 0; k < n; ++k) d = std::max(d, std::abs(o[k] - v[k]));
            seen = seen || d < 1e-5;
        }
        if (!seen) out.push_back(v);
    }
    return out;
}

std::vector<cd> solveOne(const NodeP& f, const std::string& var, Env env, bool complexMode) {
    std::vector<cd> c, out;
    if (polynomial(f, var, env, c)) {
        if (c.size() < 2) return out;
        for (const cd& r : polynomialRoots(c))
            if (complexMode || r.imag() == 0) out.push_back(r);
        return out;
    }
    if (complexMode) {
        for (auto& v : solveComplex({f}, {var}, env)) out.push_back(v[0]);
        return out;
    }
    auto g = [&](double x) { return valueAt(f, env, {var}, {x}); };
    double px = 0, pv = std::nan(""), ppv = std::nan(""), ppx = 0;
    auto add = [&](double x) {
        for (const cd& r : out)
            if (std::fabs(r.real() - x) < 1e-6 * (1 + std::fabs(x))) return;
        if (out.size() < 200) out.push_back(x);
    };
    for (int i = -3000; i <= 3000; ++i) {  // sinh spacing: dense near 0, up to about 1e4
        const double x = std::sinh(i / 303.0) + 1e-9, v = g(x);
        if (v == 0) add(x);
        if (std::isfinite(v) && std::isfinite(pv) && v * pv < 0) {  // sign change: bisection
            double a = px, b = x, fa = pv;
            for (int k = 0; k < 100; ++k) {
                const double m = 0.5 * (a + b), fm = g(m);
                if (fm == 0) { a = b = m; break; }
                if (fa * fm < 0) b = m;
                else { a = m; fa = fm; }
            }
            const double r = 0.5 * (a + b);
            if (std::fabs(g(r)) < 1e-6 * (1 + std::min(std::fabs(v), std::fabs(pv)))) add(r);  // not a pole
        }
        if (std::fabs(pv) < std::fabs(v) && std::fabs(pv) < std::fabs(ppv) && pv * v > 0 && pv * ppv > 0) {  // touches zero
            double a = ppx, b = x;
            for (int k = 0; k < 100; ++k) {
                const double m1 = a + (b - a) / 3, m2 = b - (b - a) / 3;
                if (std::fabs(g(m1)) < std::fabs(g(m2))) b = m2;
                else a = m1;
            }
            if (std::fabs(g(a)) < 1e-10) add(a);
        }
        ppv = pv; ppx = px; pv = v; px = x;
    }
    std::sort(out.begin(), out.end(), [](cd a, cd b) { return a.real() < b.real(); });
    return out;
}

std::string equilibriumKind(double a, double b, double c, double d) {  // Jacobian [a b; c d]
    const double tr = a + d, det = a * d - b * c, disc = tr * tr - 4 * det, tiny = 1e-7 * (1 + a * a + b * b + c * c + d * d);
    if (std::fabs(det) < tiny) return "degenerate";
    if (det < 0) return "saddle";
    if (std::fabs(tr) < tiny && disc < 0) return "center";  // of the linear part
    return std::string(tr < 0 ? "stable " : "unstable ") + (disc < 0 ? "spiral" : "node");
}
}  // namespace calc
