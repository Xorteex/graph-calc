// CPU evaluation of the AST (std::complex<double>).
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <limits>

#include "calc.hpp"

namespace calc {
namespace {
const double PI = 3.14159265358979323846;
const double NAN_ = std::numeric_limits<double>::quiet_NaN();
const cd CNAN(NAN_, NAN_);

cd ipowC(cd a, int n) {  // exact repeated multiplication
    cd r = 1.0, b = a;
    for (int m = n < 0 ? -n : n; m > 0; m >>= 1) {
        if (m & 1) r *= b;
        b *= b;
    }
    return n < 0 ? cd(1.0) / r : r;
}
double ipowD(double a, int n) {
    double r = 1.0, b = a;
    for (int m = n < 0 ? -n : n; m > 0; m >>= 1) {
        if (m & 1) r *= b;
        b *= b;
    }
    return n < 0 ? 1.0 / r : r;
}
double rootN(double a, int q) {  // a >= 0; exact for perfect powers (libm cbrt is not: cbrt(27) != 3)
    if (a <= 0) return 0.0;
    if (q == 2) return std::sqrt(a);
    double r = std::pow(a, 1.0 / q);
    for (int k = 0; k < 3; ++k) r -= (ipowD(r, q) - a) / (q * ipowD(r, q - 1));
    double n = std::floor(r + 0.5);
    if (std::fabs(n - r) < 1e-9 * n && ipowD(n, q) == a) return n;  // snap perfect powers
    return r;
}
bool asRational(double e, int& p, int& q) {  // e = p/q with q in 2..12
    for (q = 2; q <= 12; ++q) {
        double pf = std::floor(e * q + 0.5);
        if (std::fabs(e * q - pf) <= 1e-12 * std::max(1.0, std::fabs(pf)) && std::fabs(pf) <= 64) {
            p = static_cast<int>(pf);
            return true;
        }
    }
    return false;
}

cd powC(cd a, cd b, bool complexMode) {
    if (a == cd(0)) {
        if (b == cd(0)) return 1.0;
        return b.real() > 0 ? cd(0) : CNAN;
    }
    if (b.imag() == 0) {
        double e = b.real();
        if (e == std::floor(e) && std::fabs(e) <= 64) return ipowC(a, static_cast<int>(e));
        int p, q;
        if (asRational(e, p, q)) {  // x^(1/2), x^(2/3), ... computed through exact roots
            if (a.imag() == 0) {
                double x = a.real();
                if (x > 0) return ipowC(cd(rootN(x, q)), p);
                if (!complexMode) {  // real mode: odd roots of negatives are real, even roots undefined
                    if (q % 2 == 1) return ipowC(cd(-rootN(-x, q)), p);
                    return CNAN;
                }
            }
            if (q == 2) return ipowC(std::sqrt(a), p);
        }
    }
    return std::exp(b * std::log(a));
}

cd fl(cd z, double (*f)(double)) { return cd(f(z.real()), f(z.imag())); }
}  // namespace

void Env::set(const std::string& name, cd v) {
    int id = intern(name);
    if (id >= static_cast<int>(vals.size())) {
        vals.resize(id + 1);
        def.resize(id + 1, 0);
    }
    vals[id] = v;
    def[id] = 1;
}

std::vector<double> zetaCoeffs(int n) {
    std::vector<double> d(n + 1);
    double t = 1.0, s = 0.0;
    for (int i = 0; i <= n; ++i) {
        s += t;
        d[i] = s;
        t *= 4.0 * (n + i) * (n - i) / ((2.0 * i + 1) * (2.0 * i + 2));
    }
    std::vector<double> e(n);
    for (int k = 0; k < n; ++k) e[k] = (d[k] - d[n]) / d[n];
    return e;
}

cd gammaC(cd z) {
    static const double g[8] = {676.5203681218851,   -1259.1392167224028,  771.32342877765313,
                                -176.61502916214059, 12.507343278686905,   -0.13857109526572012,
                                9.9843695780195716e-6, 1.5056327351493116e-7};
    if (z.imag() == 0 && z.real() <= 0 && z.real() == std::floor(z.real())) return CNAN;  // a pole
    if (z.real() < 0.5) return PI / (std::sin(PI * z) * gammaC(1.0 - z));
    z -= 1.0;
    cd x = 0.99999999999980993;
    for (int i = 0; i < 8; ++i) x += g[i] / (z + double(i + 1));
    cd t = z + 7.5;
    return std::sqrt(2 * PI) * std::pow(t, z + 0.5) * std::exp(-t) * x;
}

static cd zetaPos(cd s) {
    static const std::vector<double> e = zetaCoeffs(24);
    cd sum = 0;
    for (int k = 0; k < 24; ++k) sum += ((k & 1) ? -1.0 : 1.0) * e[k] * std::exp(-s * std::log(double(k + 1)));
    cd eta = -sum;
    return eta / (1.0 - std::exp((1.0 - s) * std::log(2.0)));
}
cd zetaC(cd s) {
    if (s.real() >= 0) return zetaPos(s);
    return std::exp(s * std::log(2.0)) * std::exp((s - 1.0) * std::log(PI)) * std::sin(PI * s / 2.0) *
           gammaC(1.0 - s) * zetaPos(1.0 - s);
}

std::string fmtExact(double v) {
    if (v == 0) return "0";
    char b[400];
    int digits = 1;
    for (; digits < 17; ++digits) {
        std::snprintf(b, sizeof b, "%.*g", digits, v);
        if (std::strtod(b, nullptr) == v) break;
    }
    std::snprintf(b, sizeof b, "%.*e", digits - 1, v);
    const int exponent = std::atoi(std::strchr(b, 'e') + 1);
    std::snprintf(b, sizeof b, "%.*f", std::max(0, digits - 1 - exponent), v);
    return b;
}

std::string fmtValue(cd v, bool complexMode) {
    char b[96];
    if (std::isnan(v.real()) || std::isnan(v.imag())) return "undefined";
    if (!complexMode) {
        if (std::fabs(v.imag()) > 1e-9 * (1 + std::fabs(v.real()))) return "undefined (complex)";
        std::snprintf(b, sizeof b, "%.12g", v.real());
    } else if (std::fabs(v.imag()) < 1e-12 * (1 + std::fabs(v.real()))) {
        std::snprintf(b, sizeof b, "%.12g", v.real());
    } else {
        std::snprintf(b, sizeof b, "%.10g %c %.10gi", v.real(), v.imag() < 0 ? '-' : '+', std::fabs(v.imag()));
    }
    return b;
}

namespace {
struct Bind {  // save/restore a variable binding
    Env& e;
    int id;
    cd old;
    char had;
    Bind(Env& env, const std::string& name, cd v) : e(env), id(intern(name)) {
        if (id >= static_cast<int>(e.vals.size())) {
            e.vals.resize(id + 1);
            e.def.resize(id + 1, 0);
        }
        old = e.vals[id];
        had = e.def[id];
        e.vals[id] = v;
        e.def[id] = 1;
    }
    void set(cd v) { e.vals[id] = v; }
    ~Bind() {
        e.vals[id] = old;
        e.def[id] = had;
    }
};

cd evalFunc(const Node& n, Env& e) {
    cd a = eval(*n.a[0], e);
    a = cd(a.real() + 0.0, a.imag() + 0.0);
    switch (n.id) {
        case F_SIN: return std::sin(a);
        case F_COS: return std::cos(a);
        case F_TAN: return std::tan(a);
        case F_SEC: return 1.0 / std::cos(a);
        case F_CSC: return 1.0 / std::sin(a);
        case F_COT: return 1.0 / std::tan(a);
        case F_ASIN: return std::asin(a);
        case F_ACOS: return std::acos(a);
        case F_ATAN: return std::atan(a);
        case F_SINH: return std::sinh(a);
        case F_COSH: return std::cosh(a);
        case F_TANH: return std::tanh(a);
        case F_ASINH: return std::asinh(a);
        case F_ACOSH: return std::acosh(a);
        case F_ATANH: return std::atanh(a);
        case F_EXP: return std::exp(a);
        case F_LN: return std::log(a);
        case F_LOG:
            if (n.a.size() == 2) return std::log(a) / std::log(eval(*n.a[1], e));
            return std::log(a) / std::log(10.0);
        case F_SQRT: return std::sqrt(a);
        case F_ABS: return std::abs(a);
        case F_RE: return a.real();
        case F_IM: return a.imag();
        case F_ARG: return std::arg(a);
        case F_CONJ: return std::conj(a);
        case F_FLOOR: return fl(a, std::floor);
        case F_CEIL: return fl(a, std::ceil);
        case F_ROUND: return cd(std::floor(a.real() + 0.5), std::floor(a.imag() + 0.5));
        case F_SIGN: return a == cd(0) ? cd(0) : a / std::abs(a);
        case F_GAMMA: return gammaC(a);
        case F_ZETA: return zetaC(a);
        case F_ERF: return erfC(a);
        case F_ERFC: return erfcC(a);
        case F_DIGAMMA: return digammaC(a);
        case F_LAMBERTW: return lambertW(a, 0);
        case F_LAMBERTWM: return lambertW(a, -1);
        case F_ELLIPK: return ellipticK(a);
        case F_ELLIPE: return ellipticE(a);
        default: break;
    }
    cd b = eval(*n.a[1], e);
    switch (n.id) {
        case F_MOD: return a.real() - b.real() * std::floor(a.real() / b.real());
        case F_MIN: return a.real() < b.real() ? a : b;
        case F_MAX: return a.real() > b.real() ? a : b;
        case F_ATAN2: return std::atan2(a.real(), b.real());
        case F_BETA: return betaC(a, b);
        case F_BESSELJ: return besselJ(a, b);
        case F_BESSELY: return besselY(a, b);
        case F_BESSELI: return besselI(a, b);
        case F_POLYLOG: return polylogC(a, b);
        case F_ELLIPF: return ellipticF(a, b);
        case F_ELLIPEINC: return ellipticEinc(a, b);
    }
    return CNAN;
}

cd evalLoop(const Node& n, Env& e) {
    double lo = eval(*n.a[0], e).real();
    if (n.k == K::Sum || n.k == K::Prod) {
        double hi = eval(*n.a[1], e).real();
        bool prod = n.k == K::Prod;
        bool loInf = std::isinf(lo) && lo < 0, hiInf = std::isinf(hi) && hi > 0;
        bool infinite = loInf || hiInf;
        if (std::isinf(lo) && lo > 0) throw std::runtime_error("lower bound is +infinity");
        cd acc = prod ? 1.0 : 0.0;
        Bind b(e, n.name, 0.0);
        long long cap = infinite ? e.maxTerms : 5000000LL;
        int small = 0;
        long long k = 0;
        bool done = false;
        for (; k < cap; ++k) {
            double nf;
            if (loInf) nf = hiInf ? ((k & 1) ? double((k + 1) / 2) : -double(k / 2)) : hi - double(k);
            else {
                nf = std::ceil(lo) + double(k);
                if (nf > hi) { done = true; break; }
            }
            b.set(nf);
            cd term = eval(*n.a[2], e);
            acc = prod ? acc * term : acc + term;
            if (infinite) {
                double m = prod ? std::abs(term - 1.0) : std::abs(term);
                double tol = prod ? 1e-15 : 1e-15 * (1.0 + std::abs(acc));
                if (m <= tol) {
                    if (++small >= 8) { done = true; break; }
                } else small = 0;
            }
            if (prod && acc == cd(0)) { done = true; break; }
        }
        if (!done) e.truncated = true;
        return acc;
    }
    // Iter / Esc: lo is really the initial value (complex) -> re-evaluate fully
    cd w0 = eval(*n.a[0], e);
    double cnt = eval(*n.a[1], e).real();
    long long N = std::isinf(cnt) ? 100000 : static_cast<long long>(cnt);
    if (N > 1000000) N = 1000000;
    Bind b(e, n.name, w0);
    cd w = w0;
    for (long long i = 0; i < N; ++i) {
        w = eval(*n.a[2], e);
        b.set(w);
        if (n.k == K::Esc) {
            double m = std::norm(w);
            if (m > 65536.0) return float(i) + 1.0 - std::log2(0.5 * std::log2(m));
            if (std::isnan(m)) return CNAN;
        }
    }
    return n.k == K::Esc ? CNAN : w;
}

// ---- definite integrals: adaptive Gauss-Kronrod (7, 15) ----------------------------------------------------------------
const double XGK[8] = {0.991455371120812639206854697526329, 0.949107912342758524526189684047851, 0.864864423359769072789712788640926,
                       0.741531185599394439863864773280788, 0.586087235467691130294144838258730, 0.405845151377397166906606412076961,
                       0.207784955007898467600689403773245, 0.0};
const double WGK[8] = {0.022935322010529224963732008058970, 0.063092092629978553290700663189204, 0.104790010322250183839876322541518,
                       0.140653259715525918745189590510238, 0.169004726639267902826583426598550, 0.190350578064785409913256402421014,
                       0.204432940075298892414161999234649, 0.209482141084727828012999174891714};
const double WG[4] = {0.129484966168869693270611432679082, 0.279705391489276667901467771423780, 0.381830050505118944950369775488975,
                      0.417959183673469387755102040816327};

template <class F>
void gk15(F& f, double a, double b, cd& I, double& err) {
    const double c = 0.5 * (a + b), h = 0.5 * (b - a);
    cd fc = f(c), rk = fc * WGK[7], rg = fc * WG[3];
    for (int j = 0; j < 7; ++j) {
        double dx = h * XGK[j];
        cd s = f(c - dx) + f(c + dx);
        rk += WGK[j] * s;
        if (j & 1) rg += WG[(j - 1) / 2] * s;
    }
    I = rk * h;
    err = std::abs((rk - rg) * h);
}

struct QuadState { long long evals = 0; bool bad = false; };
template <class F>
cd adaptGK(F& f, double a, double b, double tolPerWidth, int depth, QuadState& q) {
    cd I;
    double err;
    gk15(f, a, b, I, err);
    q.evals += 15;
    double tol = tolPerWidth * (b - a);
    if (std::isnan(err) || std::isnan(I.real()) || std::isnan(I.imag())) { q.bad = true; return CNAN; }
    if (err <= tol) return I;
    if (depth >= 40 || q.evals > 400000) {  // endpoint singularities end here with a small residual: only flag real trouble
        if (err > 1e-7 * (1.0 + std::abs(I))) q.bad = true;
        return I;
    }
    double m = 0.5 * (a + b);
    return adaptGK(f, a, m, tolPerWidth, depth + 1, q) + adaptGK(f, m, b, tolPerWidth, depth + 1, q);
}
template <class F>
cd integrate01(F& f, QuadState& q) {  // integral of f over [0,1]
    cd I0;
    double e0;
    gk15(f, 0.0, 1.0, I0, e0);
    return adaptGK(f, 0.0, 1.0, 1e-11 * (1.0 + std::abs(I0)), 0, q);
}

cd evalIntegral(const Node& n, Env& e) {
    cd a = eval(*n.a[0], e), b = eval(*n.a[1], e);
    if (std::isnan(a.real()) || std::isnan(b.real())) return CNAN;
    if (a == b) return 0.0;
    Bind bind(e, n.name, 0.0);
    auto body = [&](cd x) { bind.set(x); return eval(*n.a[2], e); };
    QuadState q;
    cd r;
    bool infA = std::isinf(a.real()), infB = std::isinf(b.real());
    if (!infA && !infB) {  // finite (possibly complex) endpoints: straight path a -> b
        cd d = b - a;
        auto f = [&](double t) { return body(a + d * t) * d; };
        r = integrate01(f, q);
    } else {
        if (a.imag() != 0 || b.imag() != 0) throw std::runtime_error("infinite limits must be real");
        double lo = a.real(), hi = b.real(), sign = 1;
        if (lo > hi) { std::swap(lo, hi); sign = -1; }
        if (std::isinf(lo) && lo > 0) throw std::runtime_error("limits are +infinity");
        // reduce to int_0^inf of g(s) ds with s = t / (1 - t)
        auto tail = [&](auto g) {  // int_0^inf g(s) ds
            auto f = [&](double t) { double s = t / (1.0 - t), j = 1.0 / ((1.0 - t) * (1.0 - t)); return g(s) * j; };
            return integrate01(f, q);
        };
        if (std::isinf(lo) && std::isinf(hi)) r = tail([&](double s) { return body(s) + body(-s); });
        else if (std::isinf(hi)) r = tail([&](double s) { return body(lo + s); });
        else r = tail([&](double s) { return body(hi - s); });  // (-inf, hi]
        r *= sign;
    }
    if (q.bad) e.truncated = true;
    return r;
}

// ---- limits: Richardson extrapolation on h -> 0 (also at +-infinity through x = +-1/h) -----------------------------------
cd richardson(const std::vector<cd>& g, double alpha, double& errOut) {
    const int N = static_cast<int>(g.size());
    const double q = std::pow(2.0, alpha);
    std::vector<std::vector<cd>> T(N);
    cd best = g.back();
    double bestErr = 1e300;
    for (int i = 0; i < N; ++i) {
        T[i].resize(i + 1);
        T[i][0] = g[i];
        double qj = 1.0;
        for (int j = 1; j <= i; ++j) {
            qj *= q;
            T[i][j] = (qj * T[i][j - 1] - T[i - 1][j - 1]) / (qj - 1.0);
            double err = std::max(std::abs(T[i][j] - T[i][j - 1]), std::abs(T[i][j] - T[i - 1][j - 1]));
            if (err <= bestErr) { bestErr = err; best = T[i][j]; }
        }
    }
    errOut = bestErr;
    return best;
}

cd oneSidedLimit(const std::function<cd(double)>& g) {  // g(h), h -> 0+
    const int N = 31;
    std::vector<cd> v(N);
    double h = 0.05;
    for (int i = 0; i < N; ++i, h *= 0.5) {
        v[i] = g(h);
        if (std::isnan(v[i].real()) || std::isnan(v[i].imag())) throw std::runtime_error("limit does not exist (undefined near the point)");
    }
    std::vector<cd> head(v.begin(), v.begin() + 12);
    double e1, e2;
    cd r1 = richardson(head, 1.0, e1), r2 = richardson(head, 0.5, e2);
    cd best = e1 <= e2 ? r1 : r2;
    double err = std::min(e1, e2);
    if (err <= 1e-9 * (1.0 + std::abs(best))) return best;
    // unbounded? |g| keeps growing over the last halvings
    bool grow = std::abs(v[30]) > 20 && std::abs(v[30]) > 2 * std::abs(v[10]);
    for (int i = 20; i < 30 && grow; ++i)
        if (!(std::abs(v[i + 1]) >= std::abs(v[i]))) grow = false;
    if (grow) {
        if (v[30].imag() != 0 && std::fabs(v[30].imag()) > 1e-6 * std::fabs(v[30].real())) throw std::runtime_error("limit does not exist (complex infinity)");
        return cd(v[30].real() > 0 ? INFINITY : -INFINITY, 0);
    }
    if (std::abs(v[30] - v[25]) <= 1e-3 * (1.0 + std::abs(v[30]))) return v[30];  // slowly converging (sqrt-like)
    throw std::runtime_error("limit does not exist");
}

cd evalLimit(const Node& n, Env& e) {
    const double a = eval(*n.a[0], e).real();
    const int dir = static_cast<int>(n.num);
    Bind b(e, n.name, 0.0);
    auto sample = [&](double h, int side) {
        double x = std::isinf(a) ? (a > 0 ? 1.0 : -1.0) / h : a + side * h;
        b.set(x);
        try { return eval(*n.a[1], e); } catch (const std::runtime_error&) { return CNAN; }
    };
    if (std::isinf(a)) return oneSidedLimit([&](double h) { return sample(h, 1); });
    if (dir != 0) return oneSidedLimit([&](double h) { return sample(h, dir); });
    cd L = oneSidedLimit([&](double h) { return sample(h, -1); });
    cd R = oneSidedLimit([&](double h) { return sample(h, 1); });
    if (std::isinf(L.real()) || std::isinf(R.real())) {
        if (L.real() == R.real()) return L;
        throw std::runtime_error("limit does not exist (the sides differ)");
    }
    if (std::abs(L - R) <= 1e-7 * (1.0 + std::abs(L))) return 0.5 * (L + R);
    throw std::runtime_error("limit does not exist (left and right limits differ)");
}
// ---- root, argmin, argmax on [lo, hi]: samples, then bisection or golden-section search ---------------------------------
template <class F>
double golden(F& g, double a, double b) {  // the minimum of g on [a, b]
    const double r = 0.6180339887498949;
    double c = b - r * (b - a), d = a + r * (b - a), gc = g(c), gd = g(d);
    for (int k = 0; k < 90; ++k) {
        if (gc < gd) { b = d; d = c; gd = gc; c = b - r * (b - a); gc = g(c); }
        else { a = c; c = d; gc = gd; d = a + r * (b - a); gd = g(d); }
    }
    return 0.5 * (a + b);
}

cd evalSearch(const Node& n, Env& e) {
    double a = realValue(eval(*n.a[0], e)), b = realValue(eval(*n.a[1], e));
    if (!std::isfinite(a) || !std::isfinite(b)) throw std::runtime_error("root, argmin and argmax need a finite interval");
    if (a > b) std::swap(a, b);
    Bind bind(e, n.name, 0.0);
    auto f = [&](double x) {
        bind.set(x);
        const double v = realValue(eval(*n.a[2], e));
        return std::isfinite(v) ? v : NAN_;
    };
    const int N = 1000, kind = static_cast<int>(n.num);
    auto at = [&](int i) { return i >= N ? b : a + (b - a) * i / N; };
    if (kind == 0) {  // the smallest root
        auto size = [&](double x) { const double v = std::fabs(f(x)); return std::isnan(v) ? HUGE_VAL : v; };
        double pv = NAN_, ppv = NAN_;
        for (int i = 0; i <= N; ++i) {
            const double x = at(i), v = f(x);
            if (v == 0) return x;
            if (v * pv < 0) {
                double lo = at(i - 1), hi = x, flo = pv;
                for (int k = 0; k < 100; ++k) {
                    const double m = 0.5 * (lo + hi), fm = f(m);
                    if (fm == 0) return m;
                    if (fm * flo < 0) hi = m;
                    else { lo = m; flo = fm; }
                }
                const double r = 0.5 * (lo + hi);
                if (std::fabs(f(r)) <= 1e-6 * (1 + std::min(std::fabs(v), std::fabs(pv)))) return r;  // else a pole or a jump
            }
            if (i >= 2 && pv * v > 0 && pv * ppv > 0 && std::fabs(pv) <= std::fabs(v) && std::fabs(pv) <= std::fabs(ppv)) {
                const double r = golden(size, at(i - 2), x);  // a root that only touches the axis
                if (size(r) < 1e-10) return r;
            }
            ppv = pv;
            pv = v;
        }
        return CNAN;
    }
    auto g = [&](double x) { const double v = f(x); return std::isnan(v) ? HUGE_VAL : kind == 1 ? v : -v; };
    int best = -1;
    double low = HUGE_VAL;
    for (int i = 0; i <= N; ++i) {
        const double v = g(at(i));
        if (v < low) { low = v; best = i; }
    }
    if (best < 0) return CNAN;
    const double r = golden(g, at(std::max(best - 1, 0)), at(std::min(best + 1, N)));
    const double x = g(r) < low ? r : at(best);
    return g(x) < -1e12 ? CNAN : cd(x);  // no bound: there is no such point
}

bool evalCond(const Node& n, Env& e) {  // conditions compare real parts; NaN is false
    if (n.k == K::And) return evalCond(*n.a[0], e) && evalCond(*n.a[1], e);
    if (n.k == K::Or) return evalCond(*n.a[0], e) || evalCond(*n.a[1], e);
    if (n.k == K::Not) return !evalCond(*n.a[0], e);
    if (n.k != K::Rel) throw std::runtime_error("not a condition");
    cd l = eval(*n.a[0], e), r = eval(*n.a[1], e);
    // Complex mode compares real parts. In Real mode a value such as (-5.5)^12.1 is undefined.
    double a = e.complexMode ? l.real() : realValue(l), b = e.complexMode ? r.real() : realValue(r);
    if (std::isnan(a) || std::isnan(b)) return false;
    const std::string& op = n.name;
    if (op == "<") return a < b;
    if (op == ">") return a > b;
    if (op == "<=") return a <= b;
    if (op == ">=") return a >= b;
    if (op == "=") return a == b;
    return a != b;
}
}  // namespace

double realValue(cd v) { return std::fabs(v.imag()) <= 1e-9 * (1 + std::fabs(v.real())) ? v.real() : NAN_; }

bool evalCondition(const Node& n, Env& e) { return evalCond(n, e); }

cd eval(const Node& n, Env& e) {
    switch (n.k) {
        case K::Num: return n.num;
        case K::Var: {
            int id = n.id;
            if (id < static_cast<int>(e.def.size()) && e.def[id]) return e.vals[id];
            if (n.name == "e") return std::exp(1.0);
            if (n.name == "pi") return PI;
            if (n.name == "tau") return 2 * PI;
            if (n.name == "i" && e.complexMode) return cd(0, 1);
            throw std::runtime_error("undefined variable " + n.name);
        }
        case K::Neg: { cd r = -eval(*n.a[0], e); return cd(r.real() + 0.0, r.imag() + 0.0); }  // avoid -0.0
        case K::Add: return eval(*n.a[0], e) + eval(*n.a[1], e);
        case K::Sub: return eval(*n.a[0], e) - eval(*n.a[1], e);
        case K::Mul: return eval(*n.a[0], e) * eval(*n.a[1], e);
        case K::Div: return eval(*n.a[0], e) / eval(*n.a[1], e);
        case K::Pow: return powC(eval(*n.a[0], e), eval(*n.a[1], e), e.complexMode);
        case K::Abs: return std::abs(eval(*n.a[0], e));
        case K::Fact: return gammaC(eval(*n.a[0], e) + 1.0);
        case K::Func: return evalFunc(n, e);
        case K::Call: {
            if (!e.funcs || !e.funcs->count(n.name)) throw std::runtime_error("undefined function " + n.name);
            if (n.num > 0) throw std::runtime_error("derivative was not expanded");
            const UserFunc& f = e.funcs->at(n.name);
            if (f.params.size() != n.a.size()) throw std::runtime_error("wrong argument count for " + n.name);
            if (++e.depth > 100) { e.depth = 0; throw std::runtime_error("recursion too deep"); }
            std::vector<cd> args;
            for (auto& a : n.a) args.push_back(eval(*a, e));
            std::vector<std::unique_ptr<Bind>> binds;
            for (size_t i = 0; i < f.params.size(); ++i) binds.emplace_back(new Bind(e, f.params[i], args[i]));
            cd r = eval(*f.body, e);
            --e.depth;
            return r;
        }
        case K::Sum: case K::Prod: case K::Iter: case K::Esc: return evalLoop(n, e);
        case K::Int: return evalIntegral(n, e);
        case K::Search: return evalSearch(n, e);
        case K::Limit: return evalLimit(n, e);
        case K::Piece: {
            const size_t m = n.a.size();
            for (size_t i = 0; i + 1 < m; i += 2)
                if (evalCond(*n.a[i], e)) return eval(*n.a[i + 1], e);
            return m % 2 == 1 ? eval(*n.a[m - 1], e) : CNAN;  // default, or undefined
        }
        case K::RegionInt: return evalRegionIntegral(n, e);
        case K::PathInt: return evalPathIntegral(n, e);
        case K::Series: return eval(*expandSeries(n, e), e);
        case K::Deriv: throw std::runtime_error("derivative was not expanded");
        default: throw std::runtime_error("not a value expression");
    }
}

}  // namespace calc
