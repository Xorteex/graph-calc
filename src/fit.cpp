// Regression (least squares) and value tables. No user interface.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "calc.hpp"

namespace calc {
namespace {
std::string plain(double v) {  // never scientific notation: the parser reads e as a constant
    char b[400];
    std::snprintf(b, sizeof b, "%.10g", v);
    std::string s = b;
    if (s.find('e') == std::string::npos) return s;
    std::snprintf(b, sizeof b, "%.15f", v);
    s = b;
    while (s.back() == '0') s.pop_back();
    if (s.back() == '.') s.pop_back();
    return s;
}
bool literal(const Node& n, double& v) {
    if (n.k == K::Num && std::isfinite(n.num)) { v = n.num; return true; }
    if (n.k == K::Neg && literal(*n.a[0], v)) { v = -v; return true; }
    return false;
}
}  // namespace

double Fit::value(double x) const {
    if (kind == FIT_EXP) return c[0] * std::exp(c[1] * x);
    double y = 0;
    for (size_t i = c.size(); i-- > 0;) y = y * x + c[i];
    return y;
}

Fit fitCurve(const std::vector<std::array<double, 2>>& pts, FitKind kind) {
    Fit f;
    f.kind = kind;
    const int degree = kind == FIT_EXP ? 1 : kind == FIT_LINEAR ? 1 : kind == FIT_QUADRATIC ? 2 : 3;
    std::set<double> xs;
    double mean = 0;
    for (auto& p : pts) {
        xs.insert(p[0]);
        mean += p[0] / static_cast<double>(pts.size());
        if (kind == FIT_EXP && !(p[1] > 0)) { f.error = "an exponential fit needs y > 0"; return f; }
    }
    if (static_cast<int>(xs.size()) <= degree) { f.error = "not enough points with different x"; return f; }
    const double scale = std::max(*xs.rbegin() - mean, mean - *xs.begin());
    const int n = degree + 1;
    std::vector<std::vector<double>> m(n, std::vector<double>(n + 1, 0.0));  // normal equations in t = (x - mean) / scale
    for (auto& p : pts) {
        const double t = (p[0] - mean) / scale, y = kind == FIT_EXP ? std::log(p[1]) : p[1];
        for (int i = 0; i < n; ++i) {
            for (int j = 0; j < n; ++j) m[i][j] += std::pow(t, i + j);
            m[i][n] += y * std::pow(t, i);
        }
    }
    for (int i = 0; i < n; ++i) {  // Gauss-Jordan; the matrix is positive definite
        for (int r = 0; r < n; ++r) {
            if (r == i) continue;
            const double q = m[r][i] / m[i][i];
            for (int k = i; k <= n; ++k) m[r][k] -= q * m[i][k];
        }
    }
    f.c.assign(n, 0.0);
    for (int i = 0; i < n; ++i) {  // expand ((x - mean) / scale)^i into powers of x
        const double a = m[i][n] / m[i][i] / std::pow(scale, i);
        double binom = 1;
        for (int k = 0; k <= i; ++k) {
            f.c[k] += a * binom * std::pow(-mean, i - k);
            binom = binom * (i - k) / (k + 1);
        }
    }
    if (kind == FIT_EXP) f.c[0] = std::exp(f.c[0]);
    double ym = 0, res = 0, tot = 0;
    for (auto& p : pts) ym += p[1] / static_cast<double>(pts.size());
    for (auto& p : pts) {
        res += std::pow(p[1] - f.value(p[0]), 2);
        tot += std::pow(p[1] - ym, 2);
    }
    f.r2 = tot > 0 ? 1 - res / tot : 1;
    f.ok = true;
    if (kind == FIT_EXP) f.latex = "y=" + plain(f.c[0]) + "\\cdot e^{" + plain(f.c[1]) + "x}";
    else {
        double big = 0;
        for (double v : f.c) big = std::max(big, std::fabs(v));
        std::string s;
        for (int i = degree; i >= 0; --i) {
            if (std::fabs(f.c[i]) <= 1e-12 * big) continue;
            std::string term = plain(f.c[i]);
            if (!s.empty() && term[0] != '-') s += "+";
            s += term + (i == 0 ? "" : i == 1 ? "x" : "x^{" + std::to_string(i) + "}");
        }
        f.latex = "y=" + (s.empty() ? "0" : s);
    }
    return f;
}

std::string tableLatex(const std::vector<std::array<double, 2>>& pts) {
    std::string x, y;
    for (size_t i = 0; i < pts.size(); ++i) {
        x += (i ? "," : "") + plain(pts[i][0]);
        y += (i ? "," : "") + plain(pts[i][1]);
    }
    return "\\left(\\left[" + x + "\\right],\\left[" + y + "\\right]\\right)";
}

bool literalTable(const Node& n, std::vector<std::array<double, 2>>& out) {
    out.clear();
    if (n.k != K::Tuple || n.a.size() != 2 || n.a[0]->k != K::List || n.a[1]->k != K::List || n.a[0]->a.size() != n.a[1]->a.size()) return false;
    for (size_t i = 0; i < n.a[0]->a.size(); ++i) {
        double x, y;
        if (!literal(*n.a[0]->a[i], x) || !literal(*n.a[1]->a[i], y)) return false;
        out.push_back({x, y});
    }
    return true;
}
}  // namespace calc
