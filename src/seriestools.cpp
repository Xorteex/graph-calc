// Tools for an infinite series: partial sums, ratio and root tests, radius of convergence. All results are numerical estimates.
#include <algorithm>
#include <cmath>
#include <limits>

#include "calc.hpp"

namespace calc {
namespace {
const double NONE = std::numeric_limits<double>::quiet_NaN();
const double INF = std::numeric_limits<double>::infinity();

struct Terms {
    const Node& sum;
    Env env;
    cd term(double k) {
        env.set(sum.name, k);
        try { return eval(*sum.a[2], env); } catch (const std::exception&) { return cd(NONE, NONE); }
    }
    // ln |expression|: factorials and powers stay finite far beyond the range of double
    double logAbs(const Node& n) {
        switch (n.k) {
            case K::Neg: case K::Abs: return logAbs(*n.a[0]);
            case K::Mul: return logAbs(*n.a[0]) + logAbs(*n.a[1]);
            case K::Div: return logAbs(*n.a[0]) - logAbs(*n.a[1]);
            case K::Pow: {
                const cd e = eval(*n.a[1], env);
                if (e.imag() == 0) return e.real() == 0 ? 0 : e.real() * logAbs(*n.a[0]);
                break;
            }
            case K::Fact: {
                const cd v = eval(*n.a[0], env);
                if (v.imag() == 0 && v.real() >= 0) return std::lgamma(v.real() + 1);
                break;
            }
            case K::Func: {
                if (n.id == F_SQRT) return 0.5 * logAbs(*n.a[0]);
                const cd v = eval(*n.a[0], env);
                if (n.id == F_EXP) return v.real();
                if (n.id == F_GAMMA && v.imag() == 0 && v.real() > 0) return std::lgamma(v.real());
                break;
            }
            default: break;
        }
        const double m = std::abs(eval(n, env));
        if (std::isfinite(m)) return std::log(m);
        if (n.k == K::Add || n.k == K::Sub) return std::max(logAbs(*n.a[0]), logAbs(*n.a[1]));  // the larger part leads
        return NONE;
    }
    double logTerm(double k) {
        env.set(sum.name, k);
        try { return logAbs(*sum.a[2]); } catch (const std::exception&) { return NONE; }
    }
};

// The limit for k -> infinity of g(k) = L (1 + c/k + ...). Richardson extrapolation at two scales, at even and odd k.
// NaN if they disagree; 0 and infinity if the values keep falling or growing.
double limitOf(const std::function<double(double)>& g) {
    double first = NONE;
    for (int odd = 0; odd < 2; ++odd) {
        const double a = g(512 + odd), b = g(1024 + odd), c = g(2048 + odd), d = g(4096 + odd);
        if (std::isnan(a) || std::isnan(b) || std::isnan(c) || std::isnan(d)) return NONE;
        double limit;
        if (d < 0.01 && d <= 0.7 * c && c <= 0.7 * b) limit = 0;
        else if (d > 100 && d >= 1.5 * c && c >= 1.5 * b) limit = INF;
        else {
            const double low = 2 * b - a, high = 2 * d - c;
            if (!(std::fabs(low - high) <= 1e-3 * (std::fabs(high) + 1e-3))) return NONE;
            limit = std::fabs(high) < 1e-5 ? 0 : high;
        }
        if (odd && !(limit == first || std::fabs(limit - first) <= 1e-3 * (std::fabs(first) + 1e-3))) return NONE;
        first = limit;
    }
    return first;
}
double ratioLimit(Terms& t) {
    return limitOf([&](double k) { return std::exp(t.logTerm(k + 1) - t.logTerm(k)); });
}
double rootLimit(Terms& t) {  // the slope of ln|a_k| has the same limit as |a_k|^(1/k), and it converges faster
    return limitOf([&](double k) { return std::exp((t.logTerm(2 * k) - t.logTerm(k)) / k); });
}

// a in (x - a)^{...n...}: the base is linear in x and the exponent depends on the index
bool findCenter(const Node& n, const std::string& index, Env env, double& center) {
    if (n.k == K::Pow && dependsOn(*n.a[0], "x") && !dependsOn(*n.a[0], index) && dependsOn(*n.a[1], index)) {
        auto at = [&](double x) { env.set("x", x); try { return realValue(eval(*n.a[0], env)); } catch (const std::exception&) { return NONE; } };
        const double v0 = at(0), v1 = at(1), v2 = at(2), slope = v1 - v0;
        if (std::isfinite(slope) && slope != 0 && std::fabs(v2 - v1 - slope) < 1e-9 * (1 + std::fabs(slope))) {
            center = -v0 / slope + 0.0;
            return true;
        }
    }
    for (auto& c : n.a)
        if (findCenter(*c, index, env, center)) return true;
    return false;
}
}  // namespace

NodeP findSeries(const NodeP& n) {
    if (!n) return nullptr;
    if (n->k == K::Sum && isInfinity(*n->a[1])) return n;
    for (auto& c : n->a)
        if (NodeP s = findSeries(c)) return s;
    return nullptr;
}

SeriesReport analyzeSeries(const Node& sum, Env env, int count) {
    SeriesReport r;
    Terms t{sum, env};
    try { r.first = std::ceil(eval(*sum.a[0], t.env).real()); } catch (const std::exception&) { return r; }
    if (!std::isfinite(r.first)) return r;
    r.variable = sum.name;
    cd acc = 0;
    for (int k = 0; k < std::clamp(count, 1, 1000); ++k) {
        acc += t.term(r.first + k);
        r.partial.push_back(acc);
    }
    r.ratio = ratioLimit(t);
    r.root = rootLimit(t);
    const double l = std::isnan(r.ratio) ? r.root : r.ratio;
    r.verdict = std::isnan(l) || std::fabs(l - 1) < 1e-3 ? "inconclusive" : l < 1 ? "converges absolutely" : "diverges";
    r.ok = true;

    if (!dependsOn(*sum.a[2], "x") || !findCenter(*sum.a[2], sum.name, env, r.center)) return r;
    // |a_{n+1}/a_n| -> (|x - a| / R)^k, measured at distances 1 and 2 from the center
    Terms one{sum, env}, two{sum, env};
    one.env.set("x", r.center + 1);
    two.env.set("x", r.center + 2);
    const double l1 = ratioLimit(one), l2 = ratioLimit(two);
    if (l1 == 0 && l2 == 0) r.radius = INF;
    else if (std::isinf(l1) && std::isinf(l2)) r.radius = 0;
    else if (l1 > 0 && l2 > 0 && std::isfinite(l1) && std::isfinite(l2)) {
        const double k = std::log2(l2 / l1), whole = std::round(k);
        if (whole < 1 || std::fabs(k - whole) > 1e-3) return r;
        r.radius = std::pow(l1, -1.0 / whole);
    } else return r;
    r.power = true;
    return r;
}
}  // namespace calc
