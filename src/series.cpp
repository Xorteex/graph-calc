// Taylor and Fourier series. The result is an ordinary expression, so plots, values and the GPU use it without changes.
// Taylor coefficients come from arithmetic on truncated power series: exact to rounding, also for high orders.
#include <algorithm>
#include <cmath>

#include "calc.hpp"

namespace calc {
namespace {
using Jet = std::vector<cd>;  // c[k] is the coefficient of t^k
[[noreturn]] void fail(const std::string& m) { throw std::runtime_error(m); }

Jet constant(cd v, size_t n) { Jet r(n, 0); r[0] = v; return r; }
Jet add(Jet a, const Jet& b, double sign = 1) { for (size_t k = 0; k < a.size(); ++k) a[k] += sign * b[k]; return a; }
Jet mul(const Jet& a, const Jet& b) {
    Jet r(a.size(), 0);
    for (size_t i = 0; i < a.size(); ++i)
        for (size_t j = 0; i + j < a.size(); ++j) r[i + j] += a[i] * b[j];
    return r;
}
Jet div(const Jet& a, const Jet& b) {
    if (b[0] == cd(0)) fail("the function is not defined at the center of the series");
    Jet r(a.size(), 0);
    for (size_t k = 0; k < a.size(); ++k) {
        cd s = a[k];
        for (size_t j = 1; j <= k; ++j) s -= b[j] * r[k - j];
        r[k] = s / b[0];
    }
    return r;
}
Jet jexp(const Jet& u) {
    Jet r = constant(std::exp(u[0]), u.size());
    for (size_t k = 1; k < u.size(); ++k) {
        for (size_t j = 1; j <= k; ++j) r[k] += double(j) * u[j] * r[k - j];
        r[k] /= double(k);
    }
    return r;
}
Jet jln(const Jet& u) {
    if (u[0] == cd(0)) fail("the function is not defined at the center of the series");
    Jet r = constant(std::log(u[0]), u.size());
    for (size_t k = 1; k < u.size(); ++k) {
        cd s = 0;
        for (size_t j = 1; j < k; ++j) s += double(j) * r[j] * u[k - j];
        r[k] = (u[k] - s / double(k)) / u[0];
    }
    return r;
}
void sinCos(const Jet& u, Jet& s, Jet& c, bool hyperbolic) {
    s = constant(hyperbolic ? std::sinh(u[0]) : std::sin(u[0]), u.size());
    c = constant(hyperbolic ? std::cosh(u[0]) : std::cos(u[0]), u.size());
    for (size_t k = 1; k < u.size(); ++k) {
        for (size_t j = 1; j <= k; ++j) {
            s[k] += double(j) * u[j] * c[k - j];
            c[k] += double(j) * u[j] * s[k - j] * (hyperbolic ? 1.0 : -1.0);
        }
        s[k] /= double(k);
        c[k] /= double(k);
    }
}
Jet power(const Jet& u, cd e) {
    if (u[0] == cd(0)) {  // only a whole power has a series here
        if (e.imag() != 0 || e.real() < 0 || e.real() != std::floor(e.real()) || e.real() > 64)
            fail("the function is not smooth at the center of the series");
        Jet r = constant(1, u.size());
        for (int i = 0; i < static_cast<int>(e.real()); ++i) r = mul(r, u);
        return r;
    }
    Env env;
    env.complexMode = false;
    cd first = std::pow(u[0], e);
    if (u[0].imag() == 0 && u[0].real() < 0 && e.imag() == 0) first = eval(*mk(K::Pow, {mk(K::Num, {}, "", u[0].real()), mk(K::Num, {}, "", e.real())}), env);
    Jet r = constant(first, u.size());
    for (size_t k = 1; k < u.size(); ++k) {
        for (size_t j = 1; j <= k; ++j) r[k] += ((e + 1.0) * double(j) - double(k)) * u[j] * r[k - j];
        r[k] /= double(k) * u[0];
    }
    return r;
}
// the integral of u' * w, with value `first` at t = 0
Jet integral(const Jet& u, const Jet& w, cd first) {
    Jet du(u.size(), 0);
    for (size_t k = 0; k + 1 < u.size(); ++k) du[k] = double(k + 1) * u[k + 1];
    const Jet p = mul(du, w);
    Jet r = constant(first, u.size());
    for (size_t k = 1; k < u.size(); ++k) r[k] = p[k - 1] / double(k);
    return r;
}

using Vars = std::map<std::string, Jet>;
Jet jet(const Node& n, Vars& vars, Env& env, size_t size, int depth) {
    if (depth > 100) fail("recursive definition");
    auto sub = [&](size_t i) { return jet(*n.a[i], vars, env, size, depth + 1); };
    switch (n.k) {
        case K::Num: return constant(n.num, size);
        case K::Var: {
            auto it = vars.find(n.name);
            return it != vars.end() ? it->second : constant(eval(n, env), size);
        }
        case K::Neg: return add(constant(0, size), sub(0), -1);
        case K::Add: return add(sub(0), sub(1));
        case K::Sub: return add(sub(0), sub(1), -1);
        case K::Mul: return mul(sub(0), sub(1));
        case K::Div: return div(sub(0), sub(1));
        case K::Pow: {
            const Jet b = sub(0), e = sub(1);
            for (size_t k = 1; k < size; ++k)
                if (e[k] != cd(0)) return jexp(mul(e, jln(b)));
            return power(b, e[0]);
        }
        case K::Abs: {
            Jet u = sub(0);
            if (u[0] == cd(0)) fail("the function is not smooth at the center of the series");
            return u[0].real() < 0 ? add(constant(0, size), u, -1) : u;
        }
        case K::Call: {
            if (!env.funcs || !env.funcs->count(n.name)) fail("undefined function " + n.name);
            const UserFunc& f = env.funcs->at(n.name);
            if (f.params.size() != n.a.size()) fail("wrong argument count for " + n.name);
            Vars inner;
            for (size_t i = 0; i < n.a.size(); ++i) inner[f.params[i]] = sub(i);
            return jet(*f.body, inner, env, size, depth + 1);
        }
        case K::Func: break;
        default: fail("this kind of expression has no series here");
    }
    const Jet u = sub(0), one = constant(1, size);
    Jet s, c;
    switch (n.id) {
        case F_EXP: return jexp(u);
        case F_LN: return jln(u);
        case F_LOG: return div(jln(u), n.a.size() == 2 ? jln(sub(1)) : constant(std::log(10.0), size));
        case F_SQRT: return power(u, 0.5);
        case F_SIN: sinCos(u, s, c, false); return s;
        case F_COS: sinCos(u, s, c, false); return c;
        case F_TAN: sinCos(u, s, c, false); return div(s, c);
        case F_SEC: sinCos(u, s, c, false); return div(one, c);
        case F_CSC: sinCos(u, s, c, false); return div(one, s);
        case F_COT: sinCos(u, s, c, false); return div(c, s);
        case F_SINH: sinCos(u, s, c, true); return s;
        case F_COSH: sinCos(u, s, c, true); return c;
        case F_TANH: sinCos(u, s, c, true); return div(s, c);
        case F_ATAN: return integral(u, div(one, add(one, mul(u, u))), std::atan(u[0]));
        case F_ASIN: return integral(u, power(add(one, mul(u, u), -1), -0.5), std::asin(u[0]));
        case F_ACOS: return integral(u, add(constant(0, size), power(add(one, mul(u, u), -1), -0.5), -1), std::acos(u[0]));
        case F_ASINH: return integral(u, power(add(one, mul(u, u)), -0.5), std::asinh(u[0]));
        case F_ACOSH: return integral(u, power(add(mul(u, u), one, -1), -0.5), std::acosh(u[0]));
        case F_ATANH: return integral(u, div(one, add(one, mul(u, u), -1)), std::atanh(u[0]));
        default: fail(std::string("no series for ") + funcName(n.id));
    }
}

NodeP num(double v) { return mk(K::Num, {}, "", v); }
double realNumber(cd v) {
    if (!std::isfinite(v.real()) || !std::isfinite(v.imag())) fail("the function is not defined at the center of the series");
    if (std::fabs(v.imag()) > 1e-9 * (1 + std::fabs(v.real()))) fail("a series needs real coefficients");
    return v.real();
}
}  // namespace

NodeP expandSeries(const Node& n, Env env) {
    const bool fourier = n.name == "fourier";
    const double at = realNumber(eval(*n.a[1], env));  // center, or half period
    const double order = realNumber(eval(*n.a[2], env));
    const int N = static_cast<int>(std::clamp(std::round(order), 0.0, fourier ? 60.0 : 30.0));
    const NodeP x = mk(K::Var, {}, "x");
    NodeP sum;
    auto term = [&](double c, const NodeP& factor) {
        if (c == 0) return;
        NodeP t = factor ? mk(K::Mul, {num(c), factor}) : num(c);
        sum = sum ? mk(K::Add, {sum, t}) : t;
    };
    if (!fourier) {
        Vars vars;
        vars["x"] = constant(at, N + 1);
        if (N > 0) vars["x"][1] = 1;
        const Jet c = jet(*n.a[0], vars, env, static_cast<size_t>(N) + 1, 0);
        const NodeP base = at == 0 ? x : mk(K::Sub, {x, num(at)});
        for (int k = 0; k <= N; ++k) {
            double v = realNumber(c[k]);
            if (std::fabs(v) < 1e-15) v = 0;
            term(v, k == 0 ? nullptr : k == 1 ? base : mk(K::Pow, {base, num(k)}));
        }
    } else {
        if (!(at > 0)) fail("the half period must be positive");
        // Gauss-Legendre on 200 panels of [-L, L]; a jump at 0 or at the ends lies between panels
        const double g[5] = {-0.906179845938664, -0.538469310105683, 0, 0.538469310105683, 0.906179845938664};
        const double w[5] = {0.236926885056189, 0.478628670499366, 0.568888888888889, 0.478628670499366, 0.236926885056189};
        const double pi = std::acos(-1.0), h = 2 * at / 200;
        std::vector<double> a(N + 1, 0.0), b(N + 1, 0.0);
        for (int p = 0; p < 200; ++p)
            for (int j = 0; j < 5; ++j) {
                const double t = -at + (p + 0.5 + 0.5 * g[j]) * h;
                env.set("x", t);
                const double f = realNumber(eval(*n.a[0], env)) * w[j] * h / 2 / at;
                for (int k = 0; k <= N; ++k) {
                    a[k] += f * std::cos(k * pi * t / at);
                    b[k] += f * std::sin(k * pi * t / at);
                }
            }
        auto wave = [&](int id, int k) {
            NodeP f = mk(K::Func, {mk(K::Mul, {num(k * pi / at), x})}, funcName(id));
            f->id = id;
            return f;
        };
        term(std::fabs(a[0]) < 1e-12 ? 0 : a[0] / 2, nullptr);
        for (int k = 1; k <= N; ++k) {
            term(std::fabs(a[k]) < 1e-12 ? 0 : a[k], wave(F_COS, k));
            term(std::fabs(b[k]) < 1e-12 ? 0 : b[k], wave(F_SIN, k));
        }
    }
    return sum ? sum : num(0);
}

NodeP replaceSeries(const NodeP& n, const Env& env) {
    if (!n) return n;
    if (n->k == K::Series) return expandSeries(*n, env);
    NodeP copy;
    for (size_t i = 0; i < n->a.size(); ++i) {
        NodeP c = replaceSeries(n->a[i], env);
        if (c == n->a[i]) continue;
        if (!copy) copy = std::make_shared<Node>(*n);
        copy->a[i] = c;
    }
    return copy ? copy : n;
}
}  // namespace calc
