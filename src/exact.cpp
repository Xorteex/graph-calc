// Number formats of a value line: exact fraction, scientific notation, 32 digits (double-double).
// The line is calculated again from its tree, with rationals or double-doubles in place of doubles.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "calc.hpp"

namespace calc {
namespace {
struct Unsupported {};

// ---- double-double -------------------------------------------------------------------------------------------------
struct DD { double hi = 0, lo = 0; };
DD quick(double s, double e) { const double h = s + e; return {h, e - (h - s)}; }
DD operator+(DD a, DD b) {
    const double s = a.hi + b.hi, bb = s - a.hi, e = (a.hi - (s - bb)) + (b.hi - bb);
    const double t = a.lo + b.lo, tt = t - a.lo, f = (a.lo - (t - tt)) + (b.lo - tt);
    const DD u = quick(s, e + t);
    return quick(u.hi, u.lo + f);
}
DD operator-(DD a) { return {-a.hi, -a.lo}; }
DD operator-(DD a, DD b) { return a + -b; }
DD operator*(DD a, DD b) {
    const double p = a.hi * b.hi, e = std::fma(a.hi, b.hi, -p) + (a.hi * b.lo + a.lo * b.hi);
    return quick(p, e);
}
DD operator/(DD a, DD b) {
    if (b.hi == 0) throw Unsupported{};
    const double q1 = a.hi / b.hi;
    DD r = a - b * DD{q1, 0};
    const double q2 = r.hi / b.hi;
    r = r - b * DD{q2, 0};
    return quick(q1, q2) + DD{r.hi / b.hi, 0};
}
DD ddSqrt(DD a) {
    if (a.hi < 0) throw Unsupported{};
    if (a.hi == 0) return a;
    const double x = std::sqrt(a.hi);
    return DD{x, 0} + DD{(a - DD{x, 0} * DD{x, 0}).hi / (2 * x), 0};
}

// ---- rationals with 64 bits ----------------------------------------------------------------------------------------
using i64 = long long;
const i64 LIMIT = INT64_MAX / 2;
i64 times(i64 a, i64 b) {
    if (a != 0 && std::llabs(b) > LIMIT / std::llabs(a)) throw Unsupported{};
    return a * b;
}
i64 gcd(i64 a, i64 b) {
    a = std::llabs(a);
    b = std::llabs(b);
    while (b) { const i64 t = a % b; a = b; b = t; }
    return a ? a : 1;
}
struct Rat { i64 p = 0, q = 1; };
Rat rat(i64 p, i64 q) {
    if (q == 0) throw Unsupported{};
    if (q < 0) { p = -p; q = -q; }
    const i64 g = gcd(p, q);
    return {p / g, q / g};
}
Rat operator+(Rat a, Rat b) {
    const i64 g = gcd(a.q, b.q), x = times(a.p, b.q / g), y = times(b.p, a.q / g);
    if (std::llabs(x) > LIMIT - std::llabs(y)) throw Unsupported{};
    return rat(x + y, times(a.q, b.q / g));
}
Rat operator-(Rat a) { return {-a.p, a.q}; }
Rat operator-(Rat a, Rat b) { return a + -b; }
Rat operator*(Rat a, Rat b) {
    const i64 g = gcd(a.p, b.q), h = gcd(b.p, a.q);
    return rat(times(a.p / g, b.p / h), times(a.q / h, b.q / g));
}
Rat operator/(Rat a, Rat b) {
    if (b.p == 0) throw Unsupported{};
    return a * rat(b.q, b.p);
}

// ---- the two number types ------------------------------------------------------------------------------------------
template <class T> struct Num;
template <> struct Num<DD> {
    static DD whole(i64 v) { return {double(v), 0}; }
    static DD text(const std::string& s) {  // "12.5"
        DD v, scale{1, 0};
        bool point = false;
        for (char c : s) {
            if (c == '.') { point = true; continue; }
            v = v * DD{10, 0} + DD{double(c - '0'), 0};
            if (point) scale = scale * DD{10, 0};
        }
        return v / scale;
    }
    static DD constant(const std::string& name) {
        if (name == "pi") return {3.141592653589793116e+00, 1.224646799147353207e-16};
        if (name == "tau") return {6.283185307179586232e+00, 2.449293598294706414e-16};
        if (name == "e") return {2.718281828459045091e+00, 1.445646891729250158e-16};
        throw Unsupported{};
    }
    static DD root(DD a) { return ddSqrt(a); }
    static DD magnitude(DD a) { return a.hi < 0 ? -a : a; }
    static double approx(DD a) { return a.hi; }
};
template <> struct Num<Rat> {
    static Rat whole(i64 v) { return {v, 1}; }
    static Rat text(const std::string& s) {
        i64 p = 0, q = 1;
        bool point = false;
        for (char c : s) {
            if (c == '.') { point = true; continue; }
            p = times(p, 10) + (c - '0');
            if (point) q = times(q, 10);
        }
        return rat(p, q);
    }
    static Rat constant(const std::string&) { throw Unsupported{}; }
    static Rat root(Rat a) {
        const i64 p = std::llround(std::sqrt(double(a.p))), q = std::llround(std::sqrt(double(a.q)));
        if (a.p < 0 || times(p, p) != a.p || times(q, q) != a.q) throw Unsupported{};
        return rat(p, q);
    }
    static Rat magnitude(Rat a) { return {std::llabs(a.p), a.q}; }
    static double approx(Rat a) { return double(a.p) / double(a.q); }
};

template <class T>
struct Exact {
    const Analysis& an;
    const Env& env;
    std::map<std::string, T> bound;
    long long steps = 0;
    int depth = 0;

    i64 whole(const Node& n) {
        const double v = Num<T>::approx(value(n));
        if (v != std::floor(v) || std::fabs(v) > 1e6) throw Unsupported{};
        return static_cast<i64>(v);
    }
    T power(T base, i64 e) {
        T r = Num<T>::whole(1);
        for (i64 m = std::llabs(e); m > 0; m >>= 1) {
            if (m & 1) r = r * base;
            if (m > 1) base = base * base;
        }
        return e < 0 ? Num<T>::whole(1) / r : r;
    }
    T fromDouble(double v) {  // a slider: the digits that its value box shows
        if (!std::isfinite(v)) throw Unsupported{};
        const T r = Num<T>::text(fmtExact(std::fabs(v)));
        return v < 0 ? -r : r;
    }
    T variable(const std::string& name) {
        auto b = bound.find(name);
        if (b != bound.end()) return b->second;
        for (const LineInfo& L : an.lines)
            if (L.type == LT::Const && L.name == name && L.expr) return value(*L.expr);
        const int id = intern(name);
        if (id < static_cast<int>(env.def.size()) && env.def[id]) return fromDouble(env.vals[id].real());
        return Num<T>::constant(name);
    }
    T loop(const Node& n) {
        const i64 lo = whole(*n.a[0]), hi = whole(*n.a[1]);
        if (hi - lo > 100000) throw Unsupported{};
        T acc = Num<T>::whole(n.k == K::Prod ? 1 : 0);
        const auto saved = bound;
        for (i64 k = lo; k <= hi; ++k) {
            bound = saved;
            bound[n.name] = Num<T>::whole(k);
            const T term = value(*n.a[2]);
            acc = n.k == K::Prod ? acc * term : acc + term;
        }
        bound = saved;
        return acc;
    }
    T value(const Node& n) {
        if (++steps > 2000000 || depth > 200) throw Unsupported{};
        struct Guard { int& d; Guard(int& v) : d(v) { ++d; } ~Guard() { --d; } } guard(depth);
        switch (n.k) {
            case K::Num:
                if (!n.name.empty()) return Num<T>::text(n.name);
                // a number that the program made itself: only whole numbers are certainly exact
                if (!std::isfinite(n.num) || n.num != std::floor(n.num) || std::fabs(n.num) > 1e15) throw Unsupported{};
                return Num<T>::whole(static_cast<i64>(n.num));
            case K::Var: return variable(n.name);
            case K::Neg: return -value(*n.a[0]);
            case K::Add: return value(*n.a[0]) + value(*n.a[1]);
            case K::Sub: return value(*n.a[0]) - value(*n.a[1]);
            case K::Mul: return value(*n.a[0]) * value(*n.a[1]);
            case K::Div: return value(*n.a[0]) / value(*n.a[1]);
            case K::Abs: return Num<T>::magnitude(value(*n.a[0]));
            case K::Pow: {
                const i64 e = whole(*n.a[1]);
                if (std::llabs(e) > 1000) throw Unsupported{};
                return power(value(*n.a[0]), e);
            }
            case K::Fact: {
                const i64 k = whole(*n.a[0]);
                if (k < 0 || k > 170) throw Unsupported{};
                T r = Num<T>::whole(1);
                for (i64 j = 2; j <= k; ++j) r = r * Num<T>::whole(j);
                return r;
            }
            case K::Sum: case K::Prod: return loop(n);
            case K::Func:
                if (n.id == F_SQRT) return Num<T>::root(value(*n.a[0]));
                throw Unsupported{};
            case K::Call: {
                auto it = an.funcs.find(n.name);
                if (it == an.funcs.end() || it->second.params.size() != n.a.size()) throw Unsupported{};
                std::map<std::string, T> args;
                for (size_t i = 0; i < n.a.size(); ++i) args[it->second.params[i]] = value(*n.a[i]);
                const auto saved = bound;
                bound = args;
                const T r = value(*it->second.body);
                bound = saved;
                return r;
            }
            default: throw Unsupported{};
        }
    }
};

const char* TIMES = " \xc3\x97 10^";

// `digits` significant digits of a double-double
std::string ddText(DD x) {
    const int digits = 32;
    if (x.hi == 0) return "0";
    const bool negative = x.hi < 0;
    if (negative) x = -x;
    int exponent = static_cast<int>(std::floor(std::log10(x.hi)));
    DD scale{1, 0}, ten{10, 0};
    for (int i = 0; i < std::abs(exponent); ++i) scale = scale * ten;
    DD m = exponent >= 0 ? x / scale : x * scale;
    if (m.hi >= 10) { m = m / ten; ++exponent; }
    if (m.hi < 1) { m = m * ten; --exponent; }
    std::vector<int> d;
    for (int i = 0; i <= digits; ++i) {  // one digit more, for rounding; a digit can be -1 or 10 for a moment
        const int k = static_cast<int>(std::floor(m.hi));
        d.push_back(k);
        m = (m - DD{double(k), 0}) * ten;
    }
    d[digits - 1] += d[digits] >= 5 ? 1 : 0;
    d.pop_back();
    for (int i = digits - 1; i > 0; --i) {
        while (d[i] < 0) { d[i] += 10; --d[i - 1]; }
        while (d[i] > 9) { d[i] -= 10; ++d[i - 1]; }
    }
    if (d[0] > 9) { d[0] -= 10; d.insert(d.begin(), 1); d.pop_back(); ++exponent; }
    std::string s;
    for (int k : d) s += static_cast<char>('0' + k);
    auto trim = [](std::string t) {
        if (t.find('.') == std::string::npos) return t;
        while (t.back() == '0') t.pop_back();
        if (t.back() == '.') t.pop_back();
        return t;
    };
    std::string out;
    if (exponent >= digits || exponent < -5) out = s.substr(0, 1) + "." + s.substr(1) + TIMES + std::to_string(exponent);
    else if (exponent >= 0) out = trim(s.substr(0, exponent + 1) + "." + s.substr(exponent + 1));
    else out = trim("0." + std::string(-exponent - 1, '0') + s);
    return (negative ? "-" : "") + out;
}

std::string scientific(double v) {
    if (v == 0) return "0";
    char b[48];
    std::snprintf(b, sizeof b, "%.11e", v);
    std::string s = b;
    const size_t e = s.find('e');
    std::string m = s.substr(0, e);
    while (m.back() == '0') m.pop_back();
    if (m.back() == '.') m.pop_back();
    return m + TIMES + std::to_string(std::atoi(s.c_str() + e + 1));
}
}  // namespace

Formatted formatValue(const Analysis& an, const NodeP& expr, cd value, NumFormat format, bool complexMode, const Env& env) {
    Formatted out;
    if (std::isnan(value.real()) || std::isnan(value.imag())) return out;
    const bool real = std::fabs(value.imag()) <= 1e-12 * (1 + std::fabs(value.real()));
    if (format == NumFormat::Decimal) { out = {true, true, fmtValue(value, complexMode)}; return out; }
    if (format == NumFormat::Scientific) {
        if (!std::isfinite(value.real()) || !std::isfinite(value.imag())) return out;
        std::string s = scientific(value.real());
        if (!real) s += (value.imag() < 0 ? " - (" : " + (") + scientific(std::fabs(value.imag())) + ") i";
        return {true, true, s};
    }
    if (!real || !std::isfinite(value.real()) || !expr) return out;
    try {
        if (format == NumFormat::Digits32) {
            Exact<DD> x{an, env};
            const DD r = x.value(*expr);
            if (!std::isfinite(r.hi)) return out;
            return {true, true, ddText(r)};
        }
        Exact<Rat> x{an, env};
        const Rat r = x.value(*expr);
        return {true, true, std::to_string(r.p) + (r.q == 1 ? "" : "/" + std::to_string(r.q))};
    } catch (const Unsupported&) {
    }
    if (format == NumFormat::Fraction) {  // not exact arithmetic: a form that matches the digits
        const std::string s = exactForm(value.real());
        if (!s.empty()) return {true, false, s};
    }
    return out;
}
}  // namespace calc
