// AST -> GLSL fragment shader.  Number systems ("tiers"):
//   r : real float                 (Real mode)
//   c : complex vec2               (Complex mode, float32)
//   d : complex dvec2              (Complex mode, float64; algebraic ops only)
//   q : complex double-double      (Complex mode, ~32 digits; + - * / integer powers, Re, Im, conj, real abs)
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <sstream>

#include "calc.hpp"

namespace calc {
namespace {

struct GenError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

const char* kHeader = R"GLSL(#version 450
layout(location = 0) out vec4 outColor;
layout(std140, set = 0, binding = 0) uniform U {
    vec4 viewf;   // center.x, center.y, world units per pixel (float), time
    vec4 resv;    // resolution.xy, max terms, max iterations
    vec4 gv;      // grid step, grid on, axes on, dark theme
    uvec4 cxb;    // center x as double bits: hi (xy), lo (zw)
    uvec4 cyb;
    uvec4 scb;    // world units per pixel as double bits (xy)
    vec4 P[64];   // parameter slots: two complex numbers per vec4 (xy, zw)
    vec4 C[16];   // per-item colors
    vec4 S[16];   // per-item style
} u;
const float PI = 3.14159265358979;
float nanf() { return uintBitsToFloat(0x7fc00000u); }
)GLSL";

const char* kComplexLib = R"GLSL(
vec2 c_const(float a, float b) { return vec2(a, b); }
vec2 c_fromv(vec2 v) { return v; }
vec2 c_fromf(float f) { return vec2(f, 0.0); }
float c_f(vec2 a) { return a.x; }
float c_norm(vec2 a) { return length(a); }
float c_n2(vec2 a) { return dot(a, a); }
vec2 c_nan() { return vec2(nanf()); }
vec2 c_tof(vec2 a) { return a; }
vec2 c_add(vec2 a, vec2 b) { return a + b; }
vec2 c_sub(vec2 a, vec2 b) { return a - b; }
vec2 c_neg(vec2 a) { return -a; }
vec2 c_mul(vec2 a, vec2 b) { return vec2(a.x * b.x - a.y * b.y, a.x * b.y + a.y * b.x); }
vec2 c_div(vec2 a, vec2 b) { float d = dot(b, b); return vec2(a.x * b.x + a.y * b.y, a.y * b.x - a.x * b.y) / d; }
vec2 c_conj(vec2 a) { return vec2(a.x, -a.y); }
vec2 c_re(vec2 a) { return vec2(a.x, 0.0); }
vec2 c_im(vec2 a) { return vec2(a.y, 0.0); }
vec2 c_abs(vec2 a) { return vec2(length(a), 0.0); }
vec2 c_arg(vec2 a) { return vec2(atan(a.y, a.x), 0.0); }
vec2 c_exp(vec2 a) { return exp(a.x) * vec2(cos(a.y), sin(a.y)); }
vec2 c_ln(vec2 a) { return vec2(log(length(a)), atan(a.y, a.x)); }
vec2 c_log(vec2 a) { return c_ln(a) * 0.4342944819; }
vec2 c_logb(vec2 a, vec2 b) { return c_div(c_ln(a), c_ln(b)); }
vec2 c_sqrt(vec2 a) {
    float s = sqrt(max((length(a) + abs(a.x)) * 0.5, 0.0));
    if (s == 0.0) return vec2(0.0);
    float t = a.y / (2.0 * s);
    return a.x >= 0.0 ? vec2(s, t) : vec2(abs(t), a.y >= 0.0 ? s : -s);
}
vec2 c_sin(vec2 a) { return vec2(sin(a.x) * cosh(a.y), cos(a.x) * sinh(a.y)); }
vec2 c_cos(vec2 a) { return vec2(cos(a.x) * cosh(a.y), -sin(a.x) * sinh(a.y)); }
vec2 c_tan(vec2 a) { return c_div(c_sin(a), c_cos(a)); }
vec2 c_sinh(vec2 a) { return vec2(sinh(a.x) * cos(a.y), cosh(a.x) * sin(a.y)); }
vec2 c_cosh(vec2 a) { return vec2(cosh(a.x) * cos(a.y), sinh(a.x) * sin(a.y)); }
vec2 c_tanh(vec2 a) { return c_div(c_sinh(a), c_cosh(a)); }
vec2 c_asin(vec2 a) {
    vec2 iz = vec2(-a.y, a.x);
    vec2 l = c_ln(iz + c_sqrt(vec2(1.0, 0.0) - c_mul(a, a)));
    return vec2(l.y, -l.x);
}
vec2 c_acos(vec2 a) { vec2 s = c_asin(a); return vec2(PI * 0.5 - s.x, -s.y); }
vec2 c_atan(vec2 a) {
    vec2 iz = vec2(-a.y, a.x);
    vec2 d = c_ln(vec2(1.0, 0.0) - iz) - c_ln(vec2(1.0, 0.0) + iz);
    return 0.5 * vec2(-d.y, d.x);
}
vec2 c_asinh(vec2 a) { return c_ln(a + c_sqrt(c_mul(a, a) + vec2(1.0, 0.0))); }
vec2 c_acosh(vec2 a) { return c_ln(a + c_mul(c_sqrt(a + vec2(1.0, 0.0)), c_sqrt(a - vec2(1.0, 0.0)))); }
vec2 c_atanh(vec2 a) { return 0.5 * (c_ln(vec2(1.0, 0.0) + a) - c_ln(vec2(1.0, 0.0) - a)); }
vec2 c_floor(vec2 a) { return floor(a); }
vec2 c_ceil(vec2 a) { return ceil(a); }
vec2 c_round(vec2 a) { return floor(a + 0.5); }
vec2 c_sign(vec2 a) { float l = length(a); return l == 0.0 ? vec2(0.0) : a / l; }
vec2 c_mod(vec2 a, vec2 b) { return vec2(a.x - b.x * floor(a.x / b.x), 0.0); }
vec2 c_min(vec2 a, vec2 b) { return a.x < b.x ? a : b; }
vec2 c_max(vec2 a, vec2 b) { return a.x > b.x ? a : b; }
vec2 c_atan2(vec2 y, vec2 x) { return vec2(atan(y.x, x.x), 0.0); }
vec2 c_pow(vec2 a, vec2 b) {
    if (a.x == 0.0 && a.y == 0.0) return (b.x == 0.0 && b.y == 0.0) ? vec2(1.0, 0.0) : (b.x > 0.0 ? vec2(0.0) : c_nan());
    return c_exp(c_mul(b, c_ln(a)));
}
vec2 c_powi(vec2 a, int n) {
    vec2 r = vec2(1.0, 0.0); vec2 b = a; int m = abs(n);
    while (m > 0) { if ((m & 1) == 1) r = c_mul(r, b); b = c_mul(b, b); m >>= 1; }
    return n < 0 ? c_div(vec2(1.0, 0.0), r) : r;
}
const float LG[8] = float[8](676.5203681218851, -1259.1392167224028, 771.32342877765313, -176.61502916214059,
                             12.507343278686905, -0.13857109526572012, 9.9843695780195716e-6, 1.5056327351493116e-7);
vec2 c_gamma_pos(vec2 z) {
    z.x -= 1.0;
    vec2 x = vec2(0.99999999999980993, 0.0);
    for (int i = 0; i < 8; ++i) x += LG[i] * c_div(vec2(1.0, 0.0), z + vec2(float(i + 1), 0.0));
    vec2 t = z + vec2(7.5, 0.0);
    vec2 e = c_mul(z + vec2(0.5, 0.0), c_ln(t)) - t;
    return 2.5066282746310002 * c_mul(c_exp(e), x);
}
vec2 c_sinpi(vec2 z) {  // sin(pi z); the argument is reduced first, so it stays exact near integers
    float n = floor(z.x + 0.5);
    vec2 s = c_sin(PI * vec2(z.x - n, z.y));
    return mod(n, 2.0) == 0.0 ? s : -s;
}
vec2 c_gamma(vec2 z) {
    if (z.y == 0.0 && z.x <= 0.0 && z.x == floor(z.x)) return c_nan();  // a pole
    if (z.x < 0.5) return c_div(vec2(PI, 0.0), c_mul(c_sinpi(z), c_gamma_pos(vec2(1.0, 0.0) - z)));
    return c_gamma_pos(z);
}
vec2 c_fact(vec2 a) { return c_gamma(a + vec2(1.0, 0.0)); }
vec2 c_zeta_pos(vec2 s) {
    vec2 sum = vec2(0.0);
    for (int k = 0; k < 24; ++k) {
        vec2 term = c_exp(-s * log(float(k + 1)));
        sum += (((k & 1) == 1) ? -ZE[k] : ZE[k]) * term;
    }
    vec2 den = vec2(1.0, 0.0) - c_exp(vec2(1.0 - s.x, -s.y) * 0.693147180559945);
    return c_div(-sum, den);
}
vec2 c_zeta(vec2 s) {
    if (s.x >= 0.0) return c_zeta_pos(s);
    vec2 t1 = c_exp(s * 0.693147180559945);
    vec2 t2 = c_exp((s - vec2(1.0, 0.0)) * 1.1447298858494002);
    vec2 t3 = c_sin(s * (PI * 0.5));
    vec2 t4 = c_gamma(vec2(1.0, 0.0) - s);
    vec2 t5 = c_zeta_pos(vec2(1.0, 0.0) - s);
    return c_mul(c_mul(t1, t2), c_mul(c_mul(t3, t4), t5));
}
)GLSL";

const char* kRealLib = R"GLSL(
float r_const(float a, float b) { return a; }
float r_fromv(vec2 v) { return v.x; }
float r_fromf(float f) { return f; }
float r_f(float a) { return a; }
float r_norm(float a) { return abs(a); }
float r_n2(float a) { return a * a; }
float r_nan() { return nanf(); }
float r_add(float a, float b) { return a + b; }
float r_sub(float a, float b) { return a - b; }
float r_mul(float a, float b) { return a * b; }
float r_div(float a, float b) { return a / b; }
float r_neg(float a) { return -a; }
float r_conj(float a) { return a; }
float r_re(float a) { return a; }
float r_im(float a) { return 0.0; }
float r_abs(float a) { return abs(a); }
float r_arg(float a) { return a < 0.0 ? PI : 0.0; }
float r_sqrt(float a) { return a < 0.0 ? nanf() : sqrt(a); }
float r_exp(float a) { return exp(a); }
float r_ln(float a) { return a > 0.0 ? log(a) : nanf(); }
float r_log(float a) { return a > 0.0 ? log(a) * 0.4342944819 : nanf(); }
float r_logb(float a, float b) { return (a > 0.0 && b > 0.0) ? log(a) / log(b) : nanf(); }
float r_sin(float a) { return sin(a); }
float r_cos(float a) { return cos(a); }
float r_tan(float a) { return tan(a); }
float r_asin(float a) { return abs(a) <= 1.0 ? atan(a, sqrt(max((1.0 - a) * (1.0 + a), 0.0))) : nanf(); }
float r_acos(float a) { return abs(a) <= 1.0 ? atan(sqrt(max((1.0 - a) * (1.0 + a), 0.0)), a) : nanf(); }
float r_atan(float a) { return atan(a); }
float r_sinh(float a) { return sinh(a); }
float r_cosh(float a) { return cosh(a); }
float r_tanh(float a) { return tanh(a); }
float r_asinh(float a) { return log(a + sqrt(a * a + 1.0)); }
float r_acosh(float a) { return a >= 1.0 ? log(a + sqrt(a * a - 1.0)) : nanf(); }
float r_atanh(float a) { return abs(a) < 1.0 ? 0.5 * log((1.0 + a) / (1.0 - a)) : nanf(); }
float r_floor(float a) { return floor(a); }
float r_ceil(float a) { return ceil(a); }
float r_round(float a) { return floor(a + 0.5); }
float r_sign(float a) { return sign(a); }
float r_mod(float a, float b) { return a - b * floor(a / b); }
float r_min(float a, float b) { return min(a, b); }
float r_max(float a, float b) { return max(a, b); }
float r_atan2(float a, float b) { return atan(a, b); }
float r_gamma(float a) { return c_gamma(vec2(a, 0.0)).x; }
float r_zeta(float a) { return c_zeta(vec2(a, 0.0)).x; }
float r_fact(float a) { return r_gamma(a + 1.0); }
float r_powi(float a, int n) {
    float r = 1.0; float b = a; int m = abs(n);
    while (m > 0) { if ((m & 1) == 1) r *= b; b *= b; m >>= 1; }
    return n < 0 ? 1.0 / r : r;
}
float r_rootn(float a, int q) {  // q-th root of a >= 0, refined to the last bit
    if (a <= 0.0) return 0.0;
    if (q == 2) return sqrt(a);
    float r = exp(log(a) / float(q));
    for (int k = 0; k < 3; ++k) r -= (r_powi(r, q) - a) / (float(q) * r_powi(r, q - 1));
    float n = floor(r + 0.5);
    if (r_powi(n, q) == a) return n;  // snap perfect powers
    return r;
}
float r_rpow(float a, int p, int q) {  // a^(p/q), exact for perfect powers; real odd roots of negatives
    if (a == 0.0) return p > 0 ? 0.0 : nanf();
    if (a > 0.0) return r_powi(r_rootn(a, q), p);
    if ((q & 1) == 1) return r_powi(-r_rootn(-a, q), p);
    return nanf();
}
vec2 c_rpow(vec2 a, int p, int q) {
    if (q == 2) return c_powi(c_sqrt(a), p);
    if (a.y == 0.0 && a.x > 0.0) return vec2(r_powi(r_rootn(a.x, q), p), 0.0);
    return c_pow(a, vec2(float(p) / float(q), 0.0));
}
float r_pow(float a, float b) {
    if (a == 0.0) return b > 0.0 ? 0.0 : (b == 0.0 ? 1.0 : nanf());
    if (a > 0.0) return exp(b * log(a));
    float bi = floor(b + 0.5);
    if (abs(b - bi) < 1e-5) { float r = exp(b * log(-a)); return (mod(bi, 2.0) == 0.0) ? r : -r; }
    for (int q = 3; q <= 9; q += 2) {
        float p = b * float(q); float pr = floor(p + 0.5);
        if (abs(p - pr) < 1e-4) { float r = exp(b * log(-a)); return (mod(pr, 2.0) == 0.0) ? r : -r; }
    }
    return nanf();
}
)GLSL";

const char* kDoubleLib = R"GLSL(
dvec2 d_const(double a, double b) { return dvec2(a, b); }
dvec2 d_fromv(vec2 v) { return dvec2(v); }
dvec2 d_fromf(float f) { return dvec2(double(f), 0.0); }
float d_f(dvec2 a) { return float(a.x); }
float d_norm(dvec2 a) { return float(sqrt(dot(a, a))); }
float d_n2(dvec2 a) { return float(dot(a, a)); }
dvec2 d_nan() { return dvec2(double(nanf())); }
vec2 d_tof(dvec2 a) { return vec2(a); }
dvec2 d_add(dvec2 a, dvec2 b) { return a + b; }
dvec2 d_sub(dvec2 a, dvec2 b) { return a - b; }
dvec2 d_neg(dvec2 a) { return -a; }
dvec2 d_mul(dvec2 a, dvec2 b) { return dvec2(a.x * b.x - a.y * b.y, a.x * b.y + a.y * b.x); }
dvec2 d_div(dvec2 a, dvec2 b) { double d = dot(b, b); return dvec2(a.x * b.x + a.y * b.y, a.y * b.x - a.x * b.y) / d; }
dvec2 d_conj(dvec2 a) { return dvec2(a.x, -a.y); }
dvec2 d_re(dvec2 a) { return dvec2(a.x, 0.0); }
dvec2 d_im(dvec2 a) { return dvec2(a.y, 0.0); }
dvec2 d_abs(dvec2 a) { return dvec2(sqrt(dot(a, a)), 0.0); }
dvec2 d_powi(dvec2 a, int n) {
    dvec2 r = dvec2(1.0, 0.0); dvec2 b = a; int m = abs(n);
    while (m > 0) { if ((m & 1) == 1) r = d_mul(r, b); b = d_mul(b, b); m >>= 1; }
    return n < 0 ? d_div(dvec2(1.0, 0.0), r) : r;
}
)GLSL";

// Double-double. `precise` + Dekker split (no reliance on fma(), which some drivers lower to mul+add).
const char* kDDLib = R"GLSL(
struct DC { dvec2 re; dvec2 im; };
dvec2 quick_two_sum(double a, double b) { precise double s = a + b; precise double e = b - (s - a); return dvec2(s, e); }
dvec2 two_sum(double a, double b) {
    precise double s = a + b; precise double bb = s - a;
    precise double e = (a - (s - bb)) + (b - bb);
    return dvec2(s, e);
}
dvec2 split_d(double a) {
    precise double t = 134217729.0 * a; precise double hi = t - (t - a); precise double lo = a - hi;
    return dvec2(hi, lo);
}
dvec2 two_prod(double a, double b) {
    precise double p = a * b;
    dvec2 sa = split_d(a); dvec2 sb = split_d(b);
    precise double e = ((sa.x * sb.x - p) + sa.x * sb.y + sa.y * sb.x) + sa.y * sb.y;
    return dvec2(p, e);
}
dvec2 dd_add(dvec2 a, dvec2 b) {
    dvec2 s = two_sum(a.x, b.x); dvec2 t = two_sum(a.y, b.y);
    precise double s1 = s.y + t.x; dvec2 v = quick_two_sum(s.x, s1);
    precise double v1 = v.y + t.y; return quick_two_sum(v.x, v1);
}
dvec2 dd_add_d(dvec2 a, double b) { dvec2 s = two_sum(a.x, b); precise double s1 = s.y + a.y; return quick_two_sum(s.x, s1); }
dvec2 dd_sub(dvec2 a, dvec2 b) { return dd_add(a, -b); }
dvec2 dd_mul(dvec2 a, dvec2 b) {
    dvec2 p = two_prod(a.x, b.x); precise double c = p.y + (a.x * b.y + a.y * b.x); return quick_two_sum(p.x, c);
}
dvec2 dd_mul_d(dvec2 a, double b) { dvec2 p = two_prod(a.x, b); precise double c = p.y + a.y * b; return quick_two_sum(p.x, c); }
dvec2 dd_div(dvec2 a, dvec2 b) {
    double q1 = a.x / b.x; dvec2 r = dd_sub(a, dd_mul_d(b, q1));
    double q2 = r.x / b.x; r = dd_sub(r, dd_mul_d(b, q2));
    double q3 = r.x / b.x; dvec2 q = quick_two_sum(q1, q2);
    return dd_add_d(q, q3);
}
DC q_const(double a, double b) { return DC(dvec2(a, 0.0), dvec2(b, 0.0)); }
DC q_fromv(vec2 v) { return DC(dvec2(double(v.x), 0.0), dvec2(double(v.y), 0.0)); }
DC q_fromf(float f) { return DC(dvec2(double(f), 0.0), dvec2(0.0)); }
float q_f(DC a) { return float(a.re.x); }
float q_norm(DC a) { return float(sqrt(a.re.x * a.re.x + a.im.x * a.im.x)); }
float q_n2(DC a) { return float(a.re.x * a.re.x + a.im.x * a.im.x); }
DC q_nan() { return DC(dvec2(double(nanf())), dvec2(double(nanf()))); }
vec2 q_tof(DC a) { return vec2(float(a.re.x), float(a.im.x)); }
DC q_add(DC a, DC b) { return DC(dd_add(a.re, b.re), dd_add(a.im, b.im)); }
DC q_sub(DC a, DC b) { return DC(dd_sub(a.re, b.re), dd_sub(a.im, b.im)); }
DC q_neg(DC a) { return DC(-a.re, -a.im); }
DC q_mul(DC a, DC b) {
    return DC(dd_sub(dd_mul(a.re, b.re), dd_mul(a.im, b.im)), dd_add(dd_mul(a.re, b.im), dd_mul(a.im, b.re)));
}
DC q_conj(DC a) { return DC(a.re, -a.im); }
DC q_re(DC a) { return DC(a.re, dvec2(0.0)); }
DC q_im(DC a) { return DC(a.im, dvec2(0.0)); }
DC q_rabs(DC a) { return a.re.x < 0.0 ? DC(-a.re, dvec2(0.0)) : DC(a.re, dvec2(0.0)); }
DC q_div(DC a, DC b) {
    dvec2 den = dd_add(dd_mul(b.re, b.re), dd_mul(b.im, b.im));
    DC num = q_mul(a, q_conj(b));
    return DC(dd_div(num.re, den), dd_div(num.im, den));
}
DC q_powi(DC a, int n) {
    DC r = q_const(1.0, 0.0); DC b = a; int m = abs(n);
    while (m > 0) { if ((m & 1) == 1) r = q_mul(r, b); b = q_mul(b, b); m >>= 1; }
    return n < 0 ? q_div(q_const(1.0, 0.0), r) : r;
}
)GLSL";

const char* kShadeLib = R"GLSL(
vec3 hsl2rgb(vec3 c) {
    vec3 rgb = clamp(abs(mod(c.x * 6.0 + vec3(0.0, 4.0, 2.0), 6.0) - 3.0) - 1.0, 0.0, 1.0);
    return c.z + c.y * (rgb - 0.5) * (1.0 - abs(2.0 * c.z - 1.0));
}
vec3 viridis(float t) {
    t = clamp(t, 0.0, 1.0);
    const vec3 c0 = vec3(0.2777273272234177, 0.005407344544966578, 0.3340998053353061);
    const vec3 c1 = vec3(0.1050930431085774, 1.404613529898575, 1.384590162594685);
    const vec3 c2 = vec3(-0.3308618287255563, 0.214847559468213, 0.09509516302823659);
    const vec3 c3 = vec3(-4.634230498983486, -5.799100973351585, -19.33244095627987);
    const vec3 c4 = vec3(6.228269936347081, 14.17993336680509, 56.69055260068105);
    const vec3 c5 = vec3(4.776384997670288, -13.74514537774601, -65.35303263337234);
    const vec3 c6 = vec3(-5.435455855934631, 4.645852612178535, 26.3124352495832);
    return clamp(c0 + t * (c1 + t * (c2 + t * (c3 + t * (c4 + t * (c5 + t * c6))))), 0.0, 1.0);
}
vec3 cyc(float t, int id) {
    vec3 a, b, c, d;
    if (id == 1) { a = vec3(0.20, 0.50, 0.60); b = vec3(0.30, 0.40, 0.40); c = vec3(1.0); d = vec3(0.00, 0.15, 0.35); }
    else if (id == 2) { a = vec3(0.50, 0.30, 0.10); b = vec3(0.50, 0.40, 0.20); c = vec3(1.0); d = vec3(0.00, 0.10, 0.20); }
    else if (id == 3) { return vec3(0.5 + 0.5 * cos(6.28318 * t)); }
    else { a = vec3(0.5); b = vec3(0.5); c = vec3(1.0); d = vec3(0.00, 0.33, 0.67); }
    return a + b * cos(6.28318 * (c * t + d));
}
vec3 shadeReal(float val, int style, int pal, float freq, float shift) {
    if (isnan(val) || isinf(val)) return vec3(0.0);
    if (style == 1) {
        float t = val * freq;
        vec3 c = viridis(t);
        float w = fwidth(t) + 1e-6;
        float cl = 1.0 - clamp(abs(fract(t * 10.0 + 0.5) - 0.5) / (w * 10.0) * 0.5, 0.0, 1.0);
        return mix(c, vec3(0.0), cl * 0.35);
    }
    return cyc(val * freq + shift, pal);
}
vec3 shadeComplex(vec2 v, int style, float shift) {
    if (isnan(v.x) || isnan(v.y)) return vec3(0.1);
    if (isinf(v.x) || isinf(v.y)) return vec3(1.0);
    float r = length(v);
    float h = fract(atan(v.y, v.x) / 6.2831853 + shift);
    if (style == 1) return hsl2rgb(vec3(h, 1.0, 0.5));
    if (style == 2) return viridis(0.5 + 0.12 * log2(r + 1e-30));
    if (style == 3) return viridis(0.5 + 0.5 * tanh(0.4 * v.x));
    if (style == 4) return viridis(0.5 + 0.5 * tanh(0.4 * v.y));
    float l = r / (1.0 + r);
    l *= 0.82 + 0.18 * (1.0 - 2.0 * abs(fract(log2(r + 1e-30)) - 0.5));  // continuous contour bands
    vec3 base = hsl2rgb(vec3(h, 1.0, clamp(l, 0.0, 1.0)));
    if (style == 5) {
        vec2 fw = fwidth(v) + 1e-9;
        float lx = clamp(0.5 + 0.75 - abs(fract(v.x + 0.5) - 0.5) / fw.x, 0.0, 1.0);
        float ly = clamp(0.5 + 0.75 - abs(fract(v.y + 0.5) - 0.5) / fw.y, 0.0, 1.0);
        return mix(base * 0.55, vec3(1.0), max(lx, ly) * 0.9);
    }
    return base;
}
float lineCov(float coord, float step, float sc, float w) {
    float d = abs(coord - floor(coord / step + 0.5) * step) / sc;
    return clamp(w * 0.5 + 0.5 - d, 0.0, 1.0);
}
vec3 gridLayer(vec3 col, vec2 p, float sc, vec3 lc) {
    float step = u.gv.x;
    if (u.gv.y > 0.5 && step > 0.0) {
        float mi = max(lineCov(p.x, step * 0.2, sc, 1.0), lineCov(p.y, step * 0.2, sc, 1.0));
        float ma = max(lineCov(p.x, step, sc, 1.0), lineCov(p.y, step, sc, 1.0));
        mi *= clamp((step * 0.2 / sc - 6.0) / 10.0, 0.0, 1.0);
        col = mix(col, lc, mi * 0.10);
        col = mix(col, lc, ma * 0.25);
    }
    if (u.gv.z > 0.5) {
        float ax = max(clamp(2.0 - abs(p.x) / sc, 0.0, 1.0), clamp(2.0 - abs(p.y) / sc, 0.0, 1.0));
        col = mix(col, lc, ax * 0.85);
    }
    return col;
}
)GLSL";

bool constValue(const Node& n, bool cm, double& v) {  // value of an expression that has no variables
    try {
        Env env;
        env.complexMode = cm;
        cd r = eval(n, env);
        if (r.imag() != 0 || !std::isfinite(r.real())) return false;
        v = r.real();
        return true;
    } catch (...) {
        return false;
    }
}
bool asRational(double e, int& p, int& q) {  // e = p/q, q in 2..12
    for (q = 2; q <= 12; ++q) {
        double pf = std::floor(e * q + 0.5);
        if (std::fabs(e * q - pf) <= 1e-12 * std::max(1.0, std::fabs(pf)) && std::fabs(pf) <= 64) {
            p = static_cast<int>(pf);
            return true;
        }
    }
    return false;
}

std::string san(const std::string& s) {
    std::string r;
    for (char c : s) r += std::isalnum(static_cast<unsigned char>(c)) ? c : '_';
    return r;
}

struct Sc {
    std::string name, glsl;
    bool real;
};

class Gen {
public:
    explicit Gen(const GenRequest& r) : rq(r) {
        if (!rq.complexMode) { P = 'r'; zt = "float"; }
        else if (rq.tier == Tier::F32) { P = 'c'; zt = "vec2"; }
        else if (rq.tier == Tier::F64) { P = 'd'; zt = "dvec2"; }
        else { P = 'q'; zt = "DC"; }
    }

    GenResult run() {
        GenResult res;
        try {
            std::string mainSrc = rq.complexMode ? complexMain() : realMain();
            std::ostringstream o;
            o << kHeader;
            o << "const float ZE[24] = float[24](";
            auto ze = zetaCoeffs(24);
            for (size_t i = 0; i < ze.size(); ++i) {
                char b[40];
                std::snprintf(b, sizeof b, "%.9g", ze[i]);
                std::string s = b;
                if (s.find_first_of(".e") == std::string::npos) s += ".0";
                o << (i ? ", " : "") << s;
            }
            o << ");\n";
            o << kComplexLib << kRealLib;
            if (P == 'd') o << kDoubleLib;
            if (P == 'q') o << kDDLib;
            o << kShadeLib;
            if (P == 'r') o << "float g_x = 0.0, g_y = 0.0;\n";
            else o << zt << " g_z, g_x, g_y;\n";
            for (auto& p : protos) o << p << "\n";
            o << defs << mainSrc;
            res.glsl = o.str();
        } catch (const GenError& e) {
            res.error = e.what();
        }
        return res;
    }

private:
    const GenRequest& rq;
    char P;
    std::string zt;
    std::vector<std::string> protos;
    std::string defs;
    int loopId = 0;
    std::set<std::string> emitted, inProgress;

    std::string op(const std::string& n) const { return std::string(1, P) + "_" + n; }

    void need(const std::string& fn, const std::string& what = "") const {
        static const std::set<std::string> dOk = {"add", "sub", "neg", "mul", "div", "conj", "re", "im", "abs", "powi"};
        static const std::set<std::string> qOk = {"add", "sub", "neg", "mul", "div", "conj", "re", "im", "rabs", "powi"};
        if (P == 'd' && !dOk.count(fn))
            throw GenError("'" + (what.empty() ? fn : what) + "' is not available at float64 zoom depth");
        if (P == 'q' && !qOk.count(fn))
            throw GenError("'" + (what.empty() ? fn : what) + "' is not available at double-double zoom depth");
    }

    std::string lit(double v) const {
        if (std::isinf(v)) v = v > 0 ? 3.0e38 : -3.0e38;
        char b[48];
        std::snprintf(b, sizeof b, (P == 'd' || P == 'q') ? "%.17g" : "%.9g", v);
        std::string s = b;
        if (s.find_first_of(".eE") == std::string::npos) s += ".0";
        if (P == 'd' || P == 'q') s += "LF";
        return v < 0 ? "(" + s + ")" : s;
    }
    std::string cnst(double re, double im) const { return op("const") + "(" + lit(re) + ", " + lit(im) + ")"; }
    std::string param(int slot) const {
        return op("fromv") + "(u.P[" + std::to_string(slot / 2) + (slot % 2 ? "].zw)" : "].xy)");
    }

    bool isReal(const Node& n, const std::vector<Sc>& sc) const {
        std::set<std::string> rv = {"x", "y", "t"};
        if (rq.params)
            for (auto& kv : *rq.params)
                if (kv.second.v.imag() == 0) rv.insert(kv.first);
        for (auto& s : sc) {
            if (s.real) rv.insert(s.name);
            else rv.erase(s.name);
        }
        return realValued(n, rv);
    }

    std::string var(const Node& n, const std::vector<Sc>& sc) const {
        for (auto it = sc.rbegin(); it != sc.rend(); ++it)
            if (it->name == n.name) return it->glsl;
        const std::string& nm = n.name;
        if (nm == "x") return "g_x";
        if (nm == "y") return "g_y";
        if (rq.complexMode && nm == "z") return "g_z";
        if (nm == "e") return cnst(2.718281828459045, 0);
        if (nm == "pi") return cnst(3.141592653589793, 0);
        if (nm == "tau") return cnst(6.283185307179586, 0);
        if (rq.complexMode && nm == "i") return cnst(0, 1);
        if (rq.slots) {
            auto it = rq.slots->find(nm);
            if (it != rq.slots->end()) return param(it->second);
        }
        throw GenError("undefined variable '" + nm + "'");
    }

    std::string ex(const Node& n, std::vector<Sc>& sc) {
        auto bin = [&](const char* f) {
            need(f);
            return op(f) + "(" + ex(*n.a[0], sc) + ", " + ex(*n.a[1], sc) + ")";
        };
        switch (n.k) {
            case K::Num: return cnst(n.num, 0);
            case K::Var: return var(n, sc);
            case K::Neg: need("neg"); return op("neg") + "(" + ex(*n.a[0], sc) + ")";
            case K::Add: return bin("add");
            case K::Sub: return bin("sub");
            case K::Mul: return bin("mul");
            case K::Div: return bin("div");
            case K::Pow: {
                int e;
                if (intLiteral(*n.a[1], e)) {
                    need("powi");
                    return op("powi") + "(" + ex(*n.a[0], sc) + ", " + std::to_string(e) + ")";
                }
                double cv;
                if (constValue(*n.a[1], rq.complexMode, cv)) {
                    int p, q;
                    if (cv == std::floor(cv) && std::fabs(cv) <= 64) {
                        need("powi");
                        return op("powi") + "(" + ex(*n.a[0], sc) + ", " + std::to_string(static_cast<int>(cv)) + ")";
                    }
                    if (asRational(cv, p, q)) {  // x^(1/2), x^(2/3), ... exact roots
                        need("rpow", "fractional power");
                        return op("rpow") + "(" + ex(*n.a[0], sc) + ", " + std::to_string(p) + ", " + std::to_string(q) + ")";
                    }
                }
                need("pow", "non-integer power");
                return op("pow") + "(" + ex(*n.a[0], sc) + ", " + ex(*n.a[1], sc) + ")";
            }
            case K::Abs:
                if (P == 'q') {
                    if (!isReal(*n.a[0], sc)) throw GenError("|·| of a complex value is not available at double-double depth");
                    return "q_rabs(" + ex(*n.a[0], sc) + ")";
                }
                need("abs");
                return op("abs") + "(" + ex(*n.a[0], sc) + ")";
            case K::Fact: need("fact", "factorial"); return op("fact") + "(" + ex(*n.a[0], sc) + ")";
            case K::Func: return func(n, sc);
            case K::Call: return call(n, sc);
            case K::Sum: case K::Prod: case K::Iter: case K::Esc: case K::Int: return loop(n, sc);
            case K::Search: return search(n, sc);
            case K::Piece: return piece(n, sc);
            case K::Limit: throw GenError("limits are evaluated on the CPU only (they work in value lines, not in plots)");
            default: throw GenError("this kind of expression cannot be drawn");
        }
    }

    std::string cond(const Node& n, std::vector<Sc>& sc) {  // GLSL bool expression; compares real parts
        if (n.k == K::And) return "(" + cond(*n.a[0], sc) + " && " + cond(*n.a[1], sc) + ")";
        if (n.k == K::Or) return "(" + cond(*n.a[0], sc) + " || " + cond(*n.a[1], sc) + ")";
        if (n.k == K::Not) return "(!" + cond(*n.a[0], sc) + ")";
        if (n.k != K::Rel) throw GenError("this is not a condition");
        const std::string& o = n.name;
        std::string glo = o == "=" ? "==" : o;
        return "(" + op("f") + "(" + ex(*n.a[0], sc) + ") " + glo + " " + op("f") + "(" + ex(*n.a[1], sc) + "))";
    }
    std::string piece(const Node& n, std::vector<Sc>& sc) {
        const size_t m = n.a.size();
        std::string s = m % 2 == 1 ? ex(*n.a[m - 1], sc) : op("nan") + "()";
        for (size_t i = m / 2; i-- > 0;) s = "(" + cond(*n.a[2 * i], sc) + " ? " + ex(*n.a[2 * i + 1], sc) + " : " + s + ")";
        return s;
    }

    std::string func(const Node& n, std::vector<Sc>& sc) {
        std::vector<std::string> a;
        for (auto& c : n.a) a.push_back(ex(*c, sc));
        std::string name = funcName(n.id);
        if (cpuOnlyFunc(n.id)) throw GenError("'" + name + "' runs on the CPU only");
        auto call1 = [&](const std::string& f, const std::string& x) { need(f, name); return op(f) + "(" + x + ")"; };
        switch (n.id) {
            case F_SEC: need("cos", name); return op("div") + "(" + cnst(1, 0) + ", " + op("cos") + "(" + a[0] + "))";
            case F_CSC: need("sin", name); return op("div") + "(" + cnst(1, 0) + ", " + op("sin") + "(" + a[0] + "))";
            case F_COT: need("tan", name); return op("div") + "(" + cnst(1, 0) + ", " + op("tan") + "(" + a[0] + "))";
            case F_LOG:
                if (a.size() == 2) { need("logb", name); return op("logb") + "(" + a[0] + ", " + a[1] + ")"; }
                return call1("log", a[0]);
            case F_ABS:
                if (P == 'q') {
                    if (!isReal(*n.a[0], sc)) throw GenError("abs of a complex value is not available at double-double depth");
                    return "q_rabs(" + a[0] + ")";
                }
                return call1("abs", a[0]);
            default: break;
        }
        std::string args = a[0];
        if (a.size() == 2) args += ", " + a[1];
        need(name, name);
        return op(name) + "(" + args + ")";
    }

    void emitFunc(const std::string& name) {
        if (emitted.count(name)) return;
        if (inProgress.count(name)) throw GenError("function " + name + " is recursive");
        auto it = rq.an->funcs.find(name);
        if (it == rq.an->funcs.end()) throw GenError("undefined function " + name);
        inProgress.insert(name);
        const UserFunc& f = it->second;
        std::vector<Sc> sc;
        std::string sig = zt + " uf_" + san(name) + "(";
        for (size_t i = 0; i < f.params.size(); ++i) {
            std::string g = "v_" + san(f.params[i]);
            sc.push_back({f.params[i], g, false});
            sig += (i ? ", " : "") + zt + " " + g;
        }
        sig += ")";
        std::string body = ex(*f.body, sc);
        protos.push_back(sig + ";");
        defs += sig + " { return " + body + "; }\n";
        inProgress.erase(name);
        emitted.insert(name);
    }

    std::string call(const Node& n, std::vector<Sc>& sc) {
        emitFunc(n.name);
        std::string s = "uf_" + san(n.name) + "(";
        for (size_t i = 0; i < n.a.size(); ++i) s += (i ? ", " : "") + ex(*n.a[i], sc);
        return s + ")";
    }

    std::string loop(const Node& n, std::vector<Sc>& sc) {
        std::set<std::string> fv;
        freeVars(n, {}, fv);
        std::vector<Sc> cap;
        for (const std::string& name : fv) {
            for (auto it = sc.rbegin(); it != sc.rend(); ++it)
                if (it->name == name) { cap.push_back(*it); break; }
        }
        int id = loopId++;
        std::string fname = "loop_" + std::to_string(id);
        std::string params, callArgs;
        for (size_t i = 0; i < cap.size(); ++i) {
            params += (i ? ", " : "") + zt + " " + cap[i].glsl;
            callArgs += (i ? ", " : "") + cap[i].glsl;
        }
        bool isSum = n.k == K::Sum, isProd = n.k == K::Prod, isEsc = n.k == K::Esc, isInt = n.k == K::Int;
        if (isInt) need("integral", "integral");
        std::vector<Sc> inner = cap;
        Sc b{n.name, "v_" + san(n.name) + "_" + std::to_string(id), isSum || isProd || isInt};
        std::string a0 = ex(*n.a[0], inner), a1 = ex(*n.a[1], inner);
        std::vector<Sc> bodySc = cap;
        bodySc.push_back(b);
        std::string body = ex(*n.a[2], bodySc);

        std::ostringstream h;
        std::string sig = zt + " " + fname + "(" + params + ")";
        h << sig << " {\n";
        if (isInt) {  // composite 5-point Gauss-Legendre on 24 panels; finite real limits only
            h << "  float lo_ = " << op("f") << "(" << a0 << "); float hi_ = " << op("f") << "(" << a1 << ");\n"
              << "  if (lo_ < -1.0e30 || hi_ > 1.0e30) return " << op("nan") << "();\n"
              << "  const float gx[5] = float[5](-0.9061798459, -0.5384693101, 0.0, 0.5384693101, 0.9061798459);\n"
              << "  const float gw[5] = float[5](0.2369268851, 0.4786286705, 0.5688888889, 0.4786286705, 0.2369268851);\n"
              << "  float hp_ = (hi_ - lo_) / 24.0;\n"
              << "  " << zt << " acc = " << cnst(0, 0) << ";\n"
              << "  for (int k_ = 0; k_ < 24; ++k_) {\n"
              << "    float mid_ = lo_ + (float(k_) + 0.5) * hp_;\n"
              << "    for (int j_ = 0; j_ < 5; ++j_) {\n"
              << "      " << zt << " " << b.glsl << " = " << op("fromf") << "(mid_ + 0.5 * hp_ * gx[j_]);\n"
              << "      acc = " << op("add") << "(acc, " << op("mul") << "(" << body << ", " << op("fromf") << "(0.5 * hp_ * gw[j_])));\n"
              << "    }\n  }\n  return acc;\n}\n";
        } else if (isSum || isProd) {
            h << "  float lo_ = " << op("f") << "(" << a0 << "); float hi_ = " << op("f") << "(" << a1 << ");\n"
              << "  bool loInf = lo_ < -1.0e30; bool hiInf = hi_ > 1.0e30; bool inf_ = loInf || hiInf;\n"
              << "  " << zt << " acc = " << (isProd ? cnst(1, 0) : cnst(0, 0)) << ";\n"
              << "  int small_ = 0; int cap_ = int(u.resv.z);\n"
              << "  float start_ = loInf ? (hiInf ? 0.0 : hi_) : ceil(lo_);\n"
              << "  for (int k_ = 0; k_ < cap_; ++k_) {\n"
              << "    float nf;\n"
              << "    if (loInf) nf = hiInf ? (((k_ & 1) == 1) ? float((k_ + 1) / 2) : -float(k_ / 2)) : (hi_ - float(k_));\n"
              << "    else { nf = start_ + float(k_); if (nf > hi_) break; }\n"
              << "    " << zt << " " << b.glsl << " = " << op("fromf") << "(nf);\n"
              << "    " << zt << " term_ = " << body << ";\n"
              << "    acc = " << op(isProd ? "mul" : "add") << "(acc, term_);\n"
              << "    if (inf_) {\n";
            if (isProd)
                h << "      float m_ = " << op("norm") << "(" << op("sub") << "(term_, " << cnst(1, 0)
                  << ")); if (m_ <= 1.0e-7) { if (++small_ >= 8) break; } else small_ = 0;\n";
            else
                h << "      float m_ = " << op("norm") << "(term_); float s_ = " << op("norm") << "(acc);\n"
                  << "      if (m_ <= 1.0e-7 * (1.0 + s_)) { if (++small_ >= 8) break; } else small_ = 0;\n";
            h << "    }\n  }\n  return acc;\n}\n";
        } else {
            h << "  " << zt << " " << b.glsl << " = " << a0 << ";\n"
              << "  int N_ = int(min(" << op("f") << "(" << a1 << "), u.resv.w));\n"
              << "  for (int i_ = 0; i_ < N_; ++i_) {\n"
              << "    " << b.glsl << " = " << body << ";\n";
            if (isEsc)
                h << "    float m_ = " << op("n2") << "(" << b.glsl << ");\n"
                  << "    if (m_ > 65536.0) return " << op("fromf") << "(float(i_) + 1.0 - log2(0.5 * log2(m_)));\n";
            h << "  }\n  return " << (isEsc ? op("nan") + "()" : b.glsl) << ";\n}\n";
        }
        protos.push_back(sig + ";");
        defs += h.str();
        return fname + "(" + callArgs + ")";
    }

    // root, argmin, argmax in float32: 128 samples, then bisection or a three-part search (the CPU uses 1000 samples)
    std::string search(const Node& n, std::vector<Sc>& sc) {
        need("search", "root, argmin and argmax");
        std::set<std::string> fv;
        freeVars(n, {}, fv);
        std::vector<Sc> cap;
        for (const std::string& name : fv)
            for (auto it = sc.rbegin(); it != sc.rend(); ++it)
                if (it->name == name) { cap.push_back(*it); break; }
        const std::string id = std::to_string(loopId++), fname = "search_" + id, x = "v_" + san(n.name) + "_" + id;
        std::string params, args, inner;
        for (size_t i = 0; i < cap.size(); ++i) {
            params += (i ? ", " : "") + zt + " " + cap[i].glsl;
            args += (i ? ", " : "") + cap[i].glsl;
            inner += cap[i].glsl + ", ";
        }
        std::vector<Sc> outer = cap;
        const std::string a0 = ex(*n.a[0], outer), a1 = ex(*n.a[1], outer);
        std::vector<Sc> bodySc = cap;
        bodySc.push_back({n.name, x, true});
        const std::string body = ex(*n.a[2], bodySc);
        const int kind = static_cast<int>(n.num);
        const std::string at = fname + "_f(" + inner;  // the body at one point
        std::ostringstream h;
        const std::string fsig = "float " + fname + "_f(" + params + (cap.empty() ? "" : ", ") + "float x_)";
        h << fsig << " { " << zt << " " << x << " = " << op("fromf") << "(x_); return " << op("f") << "(" << body << "); }\n";
        const std::string sig = zt + " " + fname + "(" + params + ")";
        h << sig << " {\n"
          << "  float a_ = " << op("f") << "(" << a0 << "); float b_ = " << op("f") << "(" << a1 << ");\n"
          << "  if (!(abs(a_) < 1.0e30 && abs(b_) < 1.0e30)) return " << op("nan") << "();\n"
          << "  if (a_ > b_) { float t_ = a_; a_ = b_; b_ = t_; }\n"
          << "  float step_ = (b_ - a_) / 128.0;\n";
        if (kind == 0) {  // the smallest root: the first sign change that is not a pole or a jump
            h << "  float px_ = a_; float pv_ = " << at << "a_);\n"
              << "  if (pv_ == 0.0) return " << op("fromf") << "(a_);\n"
              << "  for (int i_ = 1; i_ <= 128; ++i_) {\n"
              << "    float x_ = a_ + step_ * float(i_); float v_ = " << at << "x_);\n"
              << "    if (v_ == 0.0) return " << op("fromf") << "(x_);\n"
              << "    if ((v_ < 0.0 && pv_ > 0.0) || (v_ > 0.0 && pv_ < 0.0)) {\n"
              << "      float lo_ = px_; float hi_ = x_; float fl_ = pv_;\n"
              << "      for (int k_ = 0; k_ < 24; ++k_) {\n"
              << "        float m_ = 0.5 * (lo_ + hi_); float fm_ = " << at << "m_);\n"
              << "        if ((fm_ < 0.0) != (fl_ < 0.0)) hi_ = m_; else { lo_ = m_; fl_ = fm_; }\n"
              << "      }\n"
              << "      float r_ = 0.5 * (lo_ + hi_);\n"
              << "      if (abs(" << at << "r_)) <= 1.0e-3 * (1.0 + min(abs(v_), abs(pv_)))) return " << op("fromf") << "(r_);\n"
              << "    }\n"
              << "    px_ = x_; pv_ = v_;\n"
              << "  }\n  return " << op("nan") << "();\n}\n";
        } else {
            const std::string sign = kind == 1 ? "" : "-";
            h << "  float best_ = 3.0e38; float bx_ = a_; bool found_ = false;\n"
              << "  for (int i_ = 0; i_ <= 128; ++i_) {\n"
              << "    float x_ = a_ + step_ * float(i_); float v_ = " << sign << at << "x_);\n"
              << "    if (v_ < best_) { best_ = v_; bx_ = x_; found_ = true; }\n"
              << "  }\n"
              << "  if (!found_) return " << op("nan") << "();\n"
              << "  float lo_ = max(bx_ - step_, a_); float hi_ = min(bx_ + step_, b_);\n"
              << "  for (int k_ = 0; k_ < 30; ++k_) {\n"
              << "    float c_ = lo_ + (hi_ - lo_) / 3.0; float d_ = hi_ - (hi_ - lo_) / 3.0;\n"
              << "    if (" << sign << at << "c_) < " << sign << at << "d_)) hi_ = d_; else lo_ = c_;\n"
              << "  }\n"
              << "  float r_ = 0.5 * (lo_ + hi_);\n"
              << "  return " << op("fromf") << "(" << sign << at << "r_) < best_ ? r_ : bx_);\n}\n";
        }
        protos.push_back(fsig + ";");
        protos.push_back(sig + ";");
        defs += h.str();
        return fname + "(" + args + ")";
    }

    // ---------------------------------------------------------------------------------------
    // Distance in pixels from p to the zero line of `fn` (line width `th`); 1e30 if no line is near.
    // |f| / |grad f| alone is not enough: for x^y it is below one pixel far from the curve. So a zero must be found.
    static std::string distanceFunction(const std::string& fn) {
        std::string s =
            "float F_d(vec2 p, float sc, float h0, float th) {\n"
            "  if (isnan(h0) || isinf(h0)) return 1.0e30;\n"
            "  if (h0 == 0.0) return 0.0;\n"
            "  const float k = 0.7; float h = k * sc;\n"
            "  float e = F(p.x + h, p.y), w = F(p.x - h, p.y), n = F(p.x, p.y + h), s = F(p.x, p.y - h);\n"
            "  float c = F(p.x + h, p.y + h);\n"
            "  bool be = isnan(e) || isinf(e), bw = isnan(w) || isinf(w), bn = isnan(n) || isinf(n), bs = isnan(s) || isinf(s);\n"
            "  if ((be && bw) || (bn && bs)) return 1.0e30;\n"
            // divide by the largest sample: the squares below must not overflow
            "  float m = max(abs(h0), max(max(be ? 0.0 : abs(e), bw ? 0.0 : abs(w)), max(bn ? 0.0 : abs(n), bs ? 0.0 : abs(s))));\n"
            "  float a = h0 / m, E = e / m, W = w / m, N = n / m, S = s / m, C = c / m;\n"
            "  vec2 g = vec2(be ? (a - W) / k : bw ? (E - a) / k : (E - W) / (2.0 * k),\n"
            "                bn ? (a - S) / k : bs ? (N - a) / k : (N - S) / (2.0 * k));\n"
            "  float g2 = dot(g, g);\n"
            "  if (!(g2 > 0.0)) return 1.0e30;\n"
            "  vec2 to = -sign(h0) * g / sqrt(g2);\n"  // towards the zero line
            // 1. a sign change within the line width: bisection gives the exact distance
            "  float R = 0.5 * th + 1.0;\n"
            "  vec2 q = p + R * sc * to;\n"
            "  float far = F(q.x, q.y);\n"
            "  if (!isnan(far) && (far == 0.0 || (far < 0.0) != (h0 < 0.0))) {\n"
            "    float lo = 0.0, hi = R, fhi = far;\n"
            "    for (int i = 0; i < 8; ++i) {\n"
            "      float mid = 0.5 * (lo + hi);\n"
            "      q = p + mid * sc * to;\n"
            "      float fm = F(q.x, q.y);\n"
            "      if (fm != 0.0 && (fm < 0.0) == (h0 < 0.0)) lo = mid; else { hi = mid; fhi = fm; }\n"
            "    }\n"
            "    if (abs(fhi) <= 0.1 * (abs(h0) + abs(far))) return 0.5 * (lo + hi);\n"  // else a pole or a jump
            "  }\n"
            // 2. a root without a sign change, such as (x-y)^2: Schroeder's distance, confirmed by the value there
            "  float d = abs(a) / sqrt(g2);\n"
            "  float fxx = (E - 2.0 * a + W) / (k * k), fyy = (N - 2.0 * a + S) / (k * k), fxy = (C - E - N + a) / (k * k);\n"
            "  float den = g2 - a * (fxx * g.x * g.x + 2.0 * fxy * g.x * g.y + fyy * g.y * g.y) / g2;\n"
            "  if (den < g2) d *= g2 / max(den, 0.25 * g2);\n"
            "  if (d <= R) {\n"
            "    q = p + d * sc * to;\n"
            "    float at = abs(F(q.x, q.y));\n"
            "    q = p + 2.0 * d * sc * to;\n"  // |f| rises again behind a touching root; an exponential keeps falling
            "    if (at < 0.3 * abs(h0) && abs(F(q.x, q.y)) > 2.0 * at) return d;\n"
            "  }\n"
            // 3. thin details: a sign change next to the pixel in another direction
            "  float best = 1.0e30;\n"
            "  vec4 v = vec4(e, w, n, s);\n"
            "  for (int i = 0; i < 4; ++i) {\n"
            "    if (isnan(v[i]) || isinf(v[i]) || (v[i] < 0.0) == (h0 < 0.0)) continue;\n"
            "    float t = h0 / (h0 - v[i]);\n"
            "    q = p + t * h * (i == 0 ? vec2(1.0, 0.0) : i == 1 ? vec2(-1.0, 0.0) : i == 2 ? vec2(0.0, 1.0) : vec2(0.0, -1.0));\n"
            "    if (abs(F(q.x, q.y)) < 0.5 * min(abs(h0), abs(v[i]))) best = min(best, t * k);\n"
            "  }\n"
            "  return best;\n}\n";
        for (size_t at = 0; (at = s.find('F', at)) != std::string::npos; at += fn.size()) s.replace(at, 1, fn);
        return s;
    }

    std::string realMain() {
        std::ostringstream o, fns;
        int j = 0;
        std::ostringstream blocks;
        for (int li : rq.relLines) {
            if (j >= 16) break;
            const LineInfo& L = rq.an->lines[li];
            std::vector<Sc> sc;
            if (!L.edges.empty()) {  // system of relations: shade the region, draw the solid (non-strict) boundaries where they apply
                std::string J = std::to_string(j);
                std::string region = cond(*L.region, sc);
                fns << "bool reg_" << J << "(float x_, float y_) { g_x = x_; g_y = y_; return " << region << "; }\n";
                blocks << "  {\n    vec4 cc = u.C[" << J << "]; float th = u.S[" << J << "].x;\n"
                       << "    float fill = reg_" << J << "(p.x, p.y) ? 1.0 : 0.0;\n    col = mix(col, cc.rgb, fill * 0.28 * cc.a);\n";
                for (size_t k = 0; k < L.edges.size(); ++k) {
                    const Edge& E = L.edges[k];
                    if (E.strict) continue;  // dashed: drawn on the CPU
                    std::string fn = "edge_" + J + "_" + std::to_string(k);
                    std::string f = ex(*E.f, sc), c = E.cond ? cond(*E.cond, sc) : std::string("true");
                    fns << "float " << fn << "(float x_, float y_) { g_x = x_; g_y = y_; return " << f << "; }\n"
                        << distanceFunction(fn)
                        << "bool " << fn << "_on(float x_, float y_) { g_x = x_; g_y = y_; return " << c << "; }\n";
                    blocks << "    {\n      float h0 = " << fn << "(p.x, p.y); float dpx = " << fn << "_d(p, sc, h0, th);\n"
                           << "      bool ok = " << fn << "_on(p.x, p.y);\n"
                           << "      col = mix(col, cc.rgb, (ok ? clamp(th * 0.5 + 0.5 - dpx, 0.0, 1.0) : 0.0) * cc.a);\n    }\n";
                }
                blocks << "  }\n";
                if (rq.probe && j == 0 && L.lhs) {  // tests compare the raw value
                    std::vector<Sc> s2;
                    fns << "float rel_0(float x_, float y_) { g_x = x_; g_y = y_; return " << ex(*L.lhs, s2) << " - " << ex(*L.rhs, s2) << "; }\n";
                }
                ++j;
                continue;
            }
            std::string lhs = ex(*L.lhs, sc), rhs = ex(*L.rhs, sc);
            std::string fn = "rel_" + std::to_string(j);
            fns << "float " << fn << "(float x_, float y_) { g_x = x_; g_y = y_; return " << lhs << " - " << rhs << "; }\n";
            fns << distanceFunction(fn);
            std::string J = std::to_string(j);
            blocks << "  {\n    vec4 cc = u.C[" << J << "]; float th = u.S[" << J << "].x;\n"
                   << "    float h0 = " << fn << "(p.x, p.y);\n"
                   << "    bool ok = !(isnan(h0) || isinf(h0));\n"
                   << "    float dpx = " << fn << "_d(p, sc, h0, th);\n"
                   << "    float line = ok ? clamp(th * 0.5 + 0.5 - dpx, 0.0, 1.0) : 0.0;\n";
            if (L.rel == "<" || L.rel == "<=") blocks << "    float fill = (h0 < 0.0) ? 1.0 : 0.0;\n";
            else if (L.rel == ">" || L.rel == ">=") blocks << "    float fill = (h0 > 0.0) ? 1.0 : 0.0;\n";
            else if (L.rel == "!=") blocks << "    float fill = (ok && abs(h0) > 0.0) ? 1.0 : 0.0; line = 0.0;\n";
            else blocks << "    float fill = 0.0;\n";
            if (L.rel == "<" || L.rel == ">") blocks << "    line = 0.0;  // strict inequality: the boundary is a dashed overlay drawn on the CPU\n";
            blocks << "    col = mix(col, cc.rgb, fill * 0.28 * cc.a);\n    col = mix(col, cc.rgb, line * cc.a);\n  }\n";
            ++j;
        }
        std::string probeCode = (rq.probe && j > 0) ? "  outColor = vec4(rel_0(p.x, p.y), 0.0, 0.0, 1.0);\n  return;\n" : "";
        o << fns.str() << "void main() {\n"
          << "  float sc = u.viewf.z;\n"
          << "  vec2 p = vec2(u.viewf.x + (gl_FragCoord.x - 0.5 * u.resv.x) * sc, u.viewf.y - (gl_FragCoord.y - 0.5 * u.resv.y) * sc);\n"
          << probeCode
          << "  bool dark = u.gv.w > 0.5;\n  vec3 col = dark ? vec3(0.086, 0.106, 0.137) : vec3(1.0);\n"
          << "  col = gridLayer(col, p, sc, dark ? vec3(0.82, 0.86, 0.92) : vec3(0.0));\n"
          << blocks.str() << "  outColor = vec4(col, 1.0);\n}\n";
        return o.str();
    }

    std::string complexMain() {
        std::ostringstream o;
        std::string fieldCode, shadeCode = "  col = vec3(0.10);\n";
        if (rq.fieldLine >= 0) {
            const LineInfo& L = rq.an->lines[rq.fieldLine];
            std::vector<Sc> sc;
            NodeP e = L.expr;
            if (L.type == LT::FuncDef) e = mk(K::Call, {mk(K::Var, {}, "z")}, L.name);
            std::string ex_ = ex(*e, sc);
            fieldCode = "  " + zt + " w = " + ex_ + ";\n  vec2 v = " + op("tof") + "(w);\n";
            if (rq.probe) shadeCode = fieldCode + "  outColor = vec4(v, 0.0, 1.0);\n  return;\n";
            else if (L.realField)
                shadeCode = fieldCode + "  col = shadeReal(v.x, int(u.S[0].x), int(u.S[0].y), u.S[0].z, u.S[0].w);\n";
            else shadeCode = fieldCode + "  col = shadeComplex(v, int(u.S[0].x), u.S[0].w);\n";
        }
        std::string pix;
        if (P == 'c') pix = "  g_z = pf;\n";
        else {
            pix = "  double scd = packDouble2x32(uvec2(u.scb.x, u.scb.y));\n";
            if (P == 'd')
                pix += "  dvec2 ctr = dvec2(packDouble2x32(uvec2(u.cxb.x, u.cxb.y)), packDouble2x32(uvec2(u.cyb.x, u.cyb.y)));\n"
                       "  g_z = dvec2(ctr.x + double(fp.x) * scd, ctr.y - double(fp.y) * scd);\n";
            else
                pix += "  dvec2 cxd = dvec2(packDouble2x32(uvec2(u.cxb.x, u.cxb.y)), packDouble2x32(uvec2(u.cxb.z, u.cxb.w)));\n"
                       "  dvec2 cyd = dvec2(packDouble2x32(uvec2(u.cyb.x, u.cyb.y)), packDouble2x32(uvec2(u.cyb.z, u.cyb.w)));\n"
                       "  g_z = DC(dd_add_d(cxd, double(fp.x) * scd), dd_add_d(cyd, -double(fp.y) * scd));\n";
        }
        o << "void main() {\n"
          << "  vec2 fp = gl_FragCoord.xy - 0.5 * u.resv.xy;\n"
          << "  float sc = u.viewf.z;\n"
          << "  vec2 pf = vec2(u.viewf.x + fp.x * sc, u.viewf.y - fp.y * sc);\n"
          << pix << "  g_x = " << op("re") << "(g_z); g_y = " << op("im") << "(g_z);\n"
          << "  vec3 col;\n" << shadeCode
          << "  col = gridLayer(col, pf, sc, vec3(0.0));\n  outColor = vec4(col, 1.0);\n}\n";
        return o.str();
    }
};
}  // namespace

GenResult generate(const GenRequest& rq) { return Gen(rq).run(); }

std::string vertexShaderSource() {
    return "#version 450\nvoid main() { vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2); "
           "gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0); }\n";
}

}  // namespace calc
