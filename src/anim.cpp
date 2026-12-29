// Parameter animation and the point / tangent of a traced curve (no GUI, tested by calc_tests).
#include <cmath>

#include "calc.hpp"

namespace calc {
void animStart(Anim& a, double current, double lo, double hi) {
    a.playing = true;
    a.value = current < lo ? lo : current > hi ? hi : current;
    if (a.mode == ANIM_ONCE && a.value >= hi) a.value = lo;  // play again from the start
    if (a.mode != ANIM_PINGPONG) a.dir = 1;
}

void animStep(Anim& a, double lo, double hi, double dt) {
    const double range = hi - lo;
    if (!a.playing || !(range > 0) || !(a.seconds > 0)) return;
    if (a.value < lo) a.value = lo;
    if (a.value > hi) a.value = hi;
    const double move = range * dt / a.seconds;
    if (a.mode == ANIM_ONCE) {
        a.value += move;
        if (a.value >= hi) { a.value = hi; a.playing = false; }
    } else if (a.mode == ANIM_LOOP) {
        a.value = lo + std::fmod(a.value - lo + move, range);
    } else {  // ping-pong: unfold to a sawtooth of length 2*range
        double s = a.dir > 0 ? a.value - lo : 2 * range - (a.value - lo);
        s = std::fmod(s + move, 2 * range);
        a.dir = s < range ? 1 : -1;
        a.value = lo + (s < range ? s : 2 * range - s);
    }
}

CurveFrame curveFrame(const std::function<bool(double, double&, double&)>& p, double u, double h) {
    CurveFrame f;
    if (!p(u, f.x, f.y)) return f;
    f.ok = true;
    double ax, ay, bx, by;
    bool before = p(u - h, ax, ay), after = p(u + h, bx, by);
    double lx = f.x - ax, ly = f.y - ay, rx = bx - f.x, ry = by - f.y;
    double ll = std::hypot(lx, ly), rl = std::hypot(rx, ry);
    // a corner (both sides exist but point in different directions) has no tangent
    if (before && after && ll > 0 && rl > 0 && (lx * rx + ly * ry) / (ll * rl) < 0.999) return f;
    double dx = (before ? lx : 0) + (after ? rx : 0), dy = (before ? ly : 0) + (after ? ry : 0);
    double len = std::hypot(dx, dy);
    if (!(len > 0) || !std::isfinite(len)) return f;
    f.hasTangent = true;
    f.tx = dx / len;
    f.ty = dy / len;
    return f;
}
}  // namespace calc

namespace calc {
double polarPeriod(const std::function<double(double)>& r) {
    const double pi = std::acos(-1.0);
    for (int k = 1; k <= 24; ++k) {
        bool same = true;
        int defined = 0;
        for (int j = 0; j < 41 && same; ++j) {
            const double t = 0.13 + 0.517 * j, u = t + k * pi, a = r(t), b = r(u);
            if (std::isnan(a) || std::isnan(b)) { same = std::isnan(a) && std::isnan(b); continue; }
            ++defined;
            same = std::hypot(a * std::cos(t) - b * std::cos(u), a * std::sin(t) - b * std::sin(u)) <= 1e-7 * (1 + std::fabs(a));
        }
        if (same && defined) return k * pi;
    }
    return 0;
}
}  // namespace calc
