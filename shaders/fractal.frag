#version 450
// Variants (selected with -D at compile time):
//   (none)      single precision
//   USE_DOUBLE  double precision
//   USE_DD      double-double (~32 decimal digits), built from doubles
layout(location = 0) out vec4 outColor;

#if defined(USE_DD)
layout(push_constant) uniform P {
    dvec2 cx; dvec2 cy; double scale; vec2 res; vec2 julia;
    int maxIter; int fractal; float colorShift; int palette;
} pc;
#elif defined(USE_DOUBLE)
#define REAL  double
#define REAL2 dvec2
layout(push_constant) uniform P {
    dvec2 center; double scale; vec2 res; vec2 julia;
    int maxIter; int fractal; float colorShift; int palette;
} pc;
#else
#define REAL  float
#define REAL2 vec2
layout(push_constant) uniform P {
    vec2 res; vec2 center; vec2 julia;
    float scale; float colorShift; int maxIter; int fractal; int palette;
} pc;
#endif

vec3 paletteColor(float t) {
    vec3 a, b, c, d;
    if (pc.palette == 1) {        // ocean
        a = vec3(0.20, 0.50, 0.60); b = vec3(0.30, 0.40, 0.40); c = vec3(1.0); d = vec3(0.00, 0.15, 0.35);
    } else if (pc.palette == 2) { // fire
        a = vec3(0.50, 0.30, 0.10); b = vec3(0.50, 0.40, 0.20); c = vec3(1.0); d = vec3(0.00, 0.10, 0.20);
    } else if (pc.palette == 3) { // grayscale
        return vec3(0.5 + 0.5 * cos(6.28318 * t));
    } else {                      // rainbow
        a = vec3(0.5); b = vec3(0.5); c = vec3(1.0); d = vec3(0.00, 0.33, 0.67);
    }
    return a + b * cos(6.28318 * (c * t + d));
}

vec4 shade(int i, float d) {
    if (i >= pc.maxIter) return vec4(0.0, 0.0, 0.0, 1.0);
    float mu = float(i) + 1.0 - log2(0.5 * log2(d));   // smooth iteration count
    return vec4(paletteColor(mu * 0.03 + pc.colorShift), 1.0);
}

#if defined(USE_DD)
// ---- double-double arithmetic ------------------------------------------------
// `precise` stops the compiler from reassociating/fusing the error-free transforms.
dvec2 quick_two_sum(double a, double b) {
    precise double s = a + b;
    precise double e = b - (s - a);
    return dvec2(s, e);
}
dvec2 two_sum(double a, double b) {
    precise double s = a + b;
    precise double bb = s - a;
    precise double e = (a - (s - bb)) + (b - bb);
    return dvec2(s, e);
}
// Exact product a*b = p + e WITHOUT relying on fma() (Dekker/Veltkamp split).
// Some drivers lower fma() to a separate multiply+add, which would silently break the
// error term, so this is the portable choice.
dvec2 split_d(double a) {
    precise double t = 134217729.0 * a;      // 2^27 + 1
    precise double hi = t - (t - a);
    precise double lo = a - hi;
    return dvec2(hi, lo);
}
dvec2 two_prod(double a, double b) {
    precise double p = a * b;
    dvec2 sa = split_d(a);
    dvec2 sb = split_d(b);
    precise double e = ((sa.x * sb.x - p) + sa.x * sb.y + sa.y * sb.x) + sa.y * sb.y;
    return dvec2(p, e);
}
dvec2 dd_add(dvec2 a, dvec2 b) {
    dvec2 s = two_sum(a.x, b.x);
    dvec2 t = two_sum(a.y, b.y);
    precise double s1 = s.y + t.x;
    dvec2 u = quick_two_sum(s.x, s1);
    precise double u1 = u.y + t.y;
    return quick_two_sum(u.x, u1);
}
dvec2 dd_add_d(dvec2 a, double b) {
    dvec2 s = two_sum(a.x, b);
    precise double s1 = s.y + a.y;
    return quick_two_sum(s.x, s1);
}
dvec2 dd_mul(dvec2 a, dvec2 b) {
    dvec2 p = two_prod(a.x, b.x);
    precise double c = p.y + (a.x * b.y + a.y * b.x);
    return quick_two_sum(p.x, c);
}

void main() {
    vec2 px = gl_FragCoord.xy - 0.5 * pc.res;
    // Offset from the center is tiny, so a plain double is enough for it.
    dvec2 pX = dd_add_d(pc.cx, double(px.x) * pc.scale);
    dvec2 pY = dd_add_d(pc.cy, -double(px.y) * pc.scale);

    dvec2 zx, zy, cx, cy;
    if (pc.fractal == 1) { zx = pX; zy = pY; cx = dvec2(double(pc.julia.x), 0.0); cy = dvec2(double(pc.julia.y), 0.0); }
    else                 { zx = dvec2(0.0); zy = dvec2(0.0); cx = pX; cy = pY; }

    int i = 0;
    float d = 0.0;
    for (; i < pc.maxIter; ++i) {
        dvec2 x = zx, y = zy;
        if (pc.fractal == 2) { if (x.x < 0.0) x = -x; if (y.x < 0.0) y = -y; }  // Burning Ship
        if (pc.fractal == 3) { y = -y; }                                         // Tricorn
        dvec2 xx = dd_mul(x, x);
        dvec2 yy = dd_mul(y, y);
        dvec2 xy = dd_mul(x, y);
        zx = dd_add(dd_add(xx, -yy), cx);
        zy = dd_add(xy * 2.0, cy);
        double m = zx.x * zx.x + zy.x * zy.x;
        if (m > 65536.0) { d = float(m); break; }
    }
    outColor = shade(i, d);
}

#else
void main() {
    vec2 px = gl_FragCoord.xy - 0.5 * pc.res;
    REAL2 p = REAL2(pc.center.x + REAL(px.x) * pc.scale,
                    pc.center.y - REAL(px.y) * pc.scale);

    REAL2 z, c;
    if (pc.fractal == 1) { z = p; c = REAL2(pc.julia); }
    else                 { z = REAL2(0.0); c = p; }

    const REAL BAIL = REAL(65536.0);   // large bailout => smoother color bands
    int i = 0;
    for (; i < pc.maxIter; ++i) {
        REAL x = z.x, y = z.y;
        if (pc.fractal == 2) { x = abs(x); y = abs(y); }
        if (pc.fractal == 3) { y = -y; }
        z = REAL2(x * x - y * y, REAL(2.0) * x * y) + c;
        if (dot(z, z) > BAIL) break;
    }
    outColor = shade(i, float(dot(z, z)));
}
#endif
