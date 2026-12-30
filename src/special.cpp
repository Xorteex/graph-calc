// Special functions on the CPU: erf, digamma, Beta, Bessel, polylog, Lambert W, elliptic integrals.
#include <algorithm>
#include <cmath>
#include <limits>

#include "calc.hpp"

namespace calc {
namespace {
const double PI = 3.14159265358979323846;
const cd CNAN(std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::quiet_NaN());
bool nonPositiveInt(cd z) { return z.imag() == 0 && z.real() <= 0 && z.real() == std::floor(z.real()); }
bool wholeNumber(cd z) { return z.imag() == 0 && z.real() == std::floor(z.real()) && std::fabs(z.real()) < 1000; }
bool small(cd term, cd sum) { return std::abs(term) <= 1e-17 * (std::abs(sum) + 1e-300); }

cd erfSeries(cd z) {
    cd term = z, sum = z;
    const cd z2 = z * z;
    for (int n = 1; n < 500; ++n) {
        term *= -z2 / double(n);
        const cd part = term / double(2 * n + 1);
        sum += part;
        if (n > 4 && small(part, sum)) break;
    }
    return sum * (2.0 / std::sqrt(PI));
}
cd erfcFraction(cd z) {  // Laplace continued fraction, Re z > 0
    cd f = z;
    for (int k = 120; k > 0; --k) f = z + (k * 0.5) / f;
    return std::exp(-z * z) / (std::sqrt(PI) * f);
}
bool useErfSeries(cd z) { return std::abs(z) < 2.5 || (std::fabs(z.real()) < 1.5 && std::abs(z) < 6); }

// ascending series of J (sign -1) or I (sign +1)
cd besselSeries(cd nu, cd z, double sign) {
    const cd half = 0.5 * z;
    cd term = std::pow(half, nu) / gammaC(nu + 1.0), sum = term;
    for (int k = 1; k < 400; ++k) {
        term *= sign * half * half / (double(k) * (nu + double(k)));
        sum += term;
        if (k > 4 && small(term, sum)) break;
    }
    return sum;
}
cd bessel(int kind, cd nu, cd z) {  // 0 J, 1 Y, 2 I
    if (nu.imag() != 0 || std::fabs(nu.real()) > 100) return CNAN;
    const double n = nu.real();
    const bool whole = n == std::floor(n);
    if (z.imag() == 0) {  // real arguments: the standard library, which needs nu >= 0 and x >= 0
        const double x = z.real();
        if (x < 0 && !whole) return CNAN;
        const double an = whole ? std::fabs(n) : n, ax = std::fabs(x);
        const bool odd = whole && std::fmod(std::fabs(n), 2.0) == 1;
        double sign = 1;
        if (odd && x < 0) sign = -sign;
        if (odd && n < 0 && kind != 2) sign = -sign;  // I_{-n} = I_n
        if (an < 0) return CNAN;
        if (kind == 0) return sign * std::cyl_bessel_j(an, ax);
        if (kind == 2) return sign * std::cyl_bessel_i(an, ax);
        if (x <= 0) return CNAN;
        return sign * std::cyl_neumann(an, ax);
    }
    if (kind == 1 || std::abs(z) > 30) return CNAN;
    if (whole && n < 0) return (kind == 0 && std::fmod(-n, 2.0) == 1 ? -1.0 : 1.0) * besselSeries(-n, z, kind == 0 ? -1 : 1);
    return besselSeries(n, z, kind == 0 ? -1 : 1);
}

cd carlsonRF(cd x, cd y, cd z) {
    for (int i = 0; i < 60; ++i) {
        const cd sx = std::sqrt(x), sy = std::sqrt(y), sz = std::sqrt(z), l = sx * sy + sx * sz + sy * sz;
        x = 0.25 * (x + l); y = 0.25 * (y + l); z = 0.25 * (z + l);
        const cd m = (x + y + z) / 3.0;
        if (std::max({std::abs(x - m), std::abs(y - m), std::abs(z - m)}) < 1e-4 * std::abs(m)) break;
    }
    const cd m = (x + y + z) / 3.0, X = 1.0 - x / m, Y = 1.0 - y / m, Z = -X - Y, e2 = X * Y - Z * Z, e3 = X * Y * Z;
    return (1.0 - e2 / 10.0 + e3 / 14.0 + e2 * e2 / 24.0 - 3.0 * e2 * e3 / 44.0) / std::sqrt(m);
}
cd carlsonRD(cd x, cd y, cd z) {
    cd sum = 0;
    double f = 1;
    for (int i = 0; i < 60; ++i) {
        const cd sx = std::sqrt(x), sy = std::sqrt(y), sz = std::sqrt(z), l = sx * sy + sx * sz + sy * sz;
        sum += f / (sz * (z + l));
        f *= 0.25;
        x = 0.25 * (x + l); y = 0.25 * (y + l); z = 0.25 * (z + l);
        const cd m = (x + y + 3.0 * z) / 5.0;
        if (std::max({std::abs(x - m), std::abs(y - m), std::abs(z - m)}) < 1e-4 * std::abs(m)) break;
    }
    const cd m = (x + y + 3.0 * z) / 5.0, X = 1.0 - x / m, Y = 1.0 - y / m, Z = -(X + Y) / 3.0;
    const cd e2 = X * Y - 6.0 * Z * Z, e3 = (3.0 * X * Y - 8.0 * Z * Z) * Z, e4 = 3.0 * (X * Y - Z * Z) * Z * Z, e5 = X * Y * Z * Z * Z;
    const cd s = 1.0 - 3.0 * e2 / 14.0 + e3 / 6.0 + 9.0 * e2 * e2 / 88.0 - 3.0 * e4 / 22.0 - 9.0 * e2 * e3 / 52.0 + 3.0 * e5 / 26.0;
    return 3.0 * sum + f * s / (m * std::sqrt(m));
}
}  // namespace

cd erfC(cd z) {
    if (z.imag() == 0) return std::erf(z.real());
    if (z.real() < 0) return -erfC(-z);
    return useErfSeries(z) ? erfSeries(z) : 1.0 - erfcFraction(z);
}
cd erfcC(cd z) {
    if (z.imag() == 0) return std::erfc(z.real());
    if (z.real() < 0) return 2.0 - erfcC(-z);
    return useErfSeries(z) ? 1.0 - erfSeries(z) : erfcFraction(z);
}

cd digammaC(cd z) {
    if (nonPositiveInt(z)) return CNAN;
    if (z.real() < 0.5) return digammaC(1.0 - z) - PI / std::tan(PI * z);
    cd shift = 0;
    while (z.real() < 12) { shift -= 1.0 / z; z += 1.0; }
    const cd w = 1.0 / (z * z);
    const cd tail = w * (1.0 / 12 - w * (1.0 / 120 - w * (1.0 / 252 - w * (1.0 / 240 - w * (1.0 / 132 - w * (691.0 / 32760 - w / 12.0))))));
    return shift + std::log(z) - 0.5 / z - tail;
}

cd betaC(cd a, cd b) {
    if (a.imag() == 0 && b.imag() == 0 && a.real() > 0 && b.real() > 0)
        return std::exp(std::lgamma(a.real()) + std::lgamma(b.real()) - std::lgamma(a.real() + b.real()));
    if (nonPositiveInt(a) || nonPositiveInt(b)) return CNAN;
    if (nonPositiveInt(a + b)) return 0.0;
    return gammaC(a) * gammaC(b) / gammaC(a + b);
}

cd besselJ(cd n, cd z) { return bessel(0, n, z); }
cd besselY(cd n, cd z) { return bessel(1, n, z); }
cd besselI(cd n, cd z) { return bessel(2, n, z); }

cd polylogC(cd s, cd z) {
    if (z == cd(0)) return 0.0;
    if (z == cd(1)) return s.real() > 1 ? zetaC(s) : CNAN;
    if (std::abs(z) <= 0.75) {
        cd p = 1, sum = 0;
        for (int k = 1; k < 400; ++k) {
            p *= z;
            const cd term = p * std::exp(-s * std::log(double(k)));
            sum += term;
            if (k > 8 && small(term, sum)) break;
        }
        return sum;
    }
    const cd mu = std::log(z);  // expansion in powers of ln z, valid for |ln z| < 2 pi
    if (std::abs(mu) > 5.5) return CNAN;
    const bool positiveWhole = wholeNumber(s) && s.real() >= 1;
    const int n = positiveWhole ? static_cast<int>(s.real()) : 0;
    const cd minusMu(-mu.real(), mu.imag() == 0 ? 0.0 : -mu.imag());  // on the cut z > 1 take the value from below
    cd sum = 0, power = 1;  // power = mu^k / k!
    for (int k = 0; k < 160; ++k) {
        if (positiveWhole && k == n - 1) {
            double h = 0;
            for (int j = 1; j < n; ++j) h += 1.0 / j;
            sum += power * (h - std::log(minusMu));
        } else {
            const cd term = zetaC(s - double(k)) * power;
            sum += term;
            // every second zeta value is zero, so one small term proves nothing
            if (k > n + 30 && std::pow(std::abs(mu) / (2 * PI), k) < 1e-17) break;
        }
        power *= mu / double(k + 1);
    }
    if (!positiveWhole) sum += gammaC(1.0 - s) * std::pow(minusMu, s - 1.0);
    return sum;
}

cd lambertW(cd z, int branch) {
    if (z == cd(0)) return branch == 0 ? cd(0) : CNAN;
    const double em = std::exp(-1.0);
    cd w;
    const cd near = std::sqrt(2.0 * (std::exp(1.0) * z + 1.0));  // series at the branch point -1/e
    if (z.imag() == 0 && std::fabs(z.real() + em) < 1e-15) return -1.0;
    if (branch == 0) {
        if (std::abs(z + em) < 0.3) w = -1.0 + near - near * near / 3.0;
        else if (std::abs(z) < 2) w = std::log(1.0 + z);
        else { w = std::log(z); w -= std::log(w); }
    } else {
        if (z.imag() == 0 && z.real() < 0 && z.real() > -em) {
            const double l = std::log(-z.real());
            w = z.real() < -0.25 ? -1.0 - near - near * near / 3.0 : cd(l - std::log(-l));
        } else {
            const cd l = std::log(z) + cd(0, 2 * PI * branch);
            w = l - std::log(l);
        }
    }
    for (int i = 0; i < 100; ++i) {  // Halley
        const cd e = std::exp(w), f = w * e - z;
        const cd step = f / (e * (w + 1.0) - (w + 2.0) * f / (2.0 * w + 2.0));
        if (!std::isfinite(step.real()) || !std::isfinite(step.imag())) break;
        w -= step;
        if (std::abs(step) <= 1e-16 * (1 + std::abs(w))) break;
    }
    return w;
}

// Parameter m = k^2 (not the modulus k).
cd ellipticF(cd phi, cd m) {
    if (phi.imag() != 0) return CNAN;
    const double turns = std::round(phi.real() / PI), r = phi.real() - turns * PI;
    const double s = std::sin(r), c = std::cos(r);
    cd out = s * carlsonRF(c * c, 1.0 - m * s * s, 1.0);
    if (turns != 0) out += 2.0 * turns * ellipticK(m);
    return out;
}
cd ellipticEinc(cd phi, cd m) {
    if (phi.imag() != 0) return CNAN;
    const double turns = std::round(phi.real() / PI), r = phi.real() - turns * PI;
    const double s = std::sin(r), c = std::cos(r);
    const cd y = 1.0 - m * s * s;
    cd out = s * carlsonRF(c * c, y, 1.0) - m * s * s * s / 3.0 * carlsonRD(c * c, y, 1.0);
    if (turns != 0) out += 2.0 * turns * ellipticE(m);
    return out;
}
cd ellipticK(cd m) {
    if (m == cd(1)) return CNAN;
    return carlsonRF(0.0, 1.0 - m, 1.0);
}
cd ellipticE(cd m) {
    if (m == cd(1)) return 1.0;
    return carlsonRF(0.0, 1.0 - m, 1.0) - m / 3.0 * carlsonRD(0.0, 1.0 - m, 1.0);
}

bool cpuOnlyFunc(int id) { return id >= F_ERF; }
}  // namespace calc
