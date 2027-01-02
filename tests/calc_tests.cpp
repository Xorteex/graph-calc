#ifndef _USE_MATH_DEFINES
#define _USE_MATH_DEFINES  // M_PI / M_E on MSVC (must come before any standard header)
#endif
#include "calc.hpp"
#include "examples.hpp"
#include "graphfile.hpp"
#include "settings.hpp"
#include "snippets.hpp"
#include <fstream>
#include "uilogic.hpp"
#include <cstdio>
#include <cmath>
using namespace calc;
static int fails=0;
static void check(const char* latex, bool cm, double re, double im=0, double tol=1e-6, int terms=200000, std::map<std::string,double> vars={}) {
    try {
        std::vector<std::string> src={latex}; ParamMap pm;
        for (auto&kv:vars){ pm[kv.first].v=kv.second; pm[kv.first].autoCreated=false; }
        // vars as "defined" lines instead
        std::vector<std::string> all; for(auto&kv:vars) all.push_back(kv.first+"="+std::to_string(kv.second)); all.push_back(latex);
        Analysis A = analyze(all, cm, pm, terms);
        const LineInfo& L = A.lines.back();
        if (L.type==LT::Error) { printf("FAIL %-60s parse error: %s\n", latex, L.error.c_str()); fails++; return; }
        if (!L.hasValue) { printf("FAIL %-60s no value (%s) type=%d\n", latex, L.error.c_str(), (int)L.type); fails++; return; }
        bool good = std::abs(L.value.real()-re)<=tol*(1+std::abs(re)) && std::abs(L.value.imag()-im)<=tol*(1+std::abs(im));
        printf("%s %-60s = %s%s\n", good?"ok  ":"FAIL", latex, fmtValue(L.value,cm).c_str(), L.truncated?" (truncated)":"");
        if(!good){ printf("      expected %.10g %+.10gi\n",re,im); fails++; }
    } catch (std::exception&e){ printf("FAIL %s exception %s\n", latex, e.what()); fails++; }
}
int main(){
    const double PI=M_PI;
    check("1+2\\cdot3", false, 7);
    check("2^{3}!", false, 40320);
    check("\\frac{1}{3}+\\frac{1}{6}", false, 0.5);
    check("-2^2", false, -4);
    check("\\sqrt{16}+\\sqrt[3]{27}", false, 7);
    check("(-8)^{1/3}", false, -2);
    // fractional powers must be exact for perfect powers (libm cbrt(27) is 1 ulp off)
    check("4^{1/2}", false, 2, 0, 1e-15);
    check("27^{2/3}", false, 9, 0, 1e-15);
    check("16^{3/4}", false, 8, 0, 1e-15);
    check("(-8)^{2/3}", false, 4, 0, 1e-15);
    check("4^{-1/2}", false, 0.5, 0, 1e-15);
    check("100^{0.5}", false, 10, 0, 1e-15);
    check("\\sqrt[3]{125}", false, 5, 0, 1e-15);
    check("\\sqrt[3]{-64}", false, -4, 0, 1e-15);
    check("(-4)^{1/2}", true, 0, 2, 1e-15);
    check("(-16)^{1/4}", true, std::sqrt(2.0), std::sqrt(2.0), 1e-14);
    check("\\sin\\left(\\frac{\\pi}{2}\\right)", false, 1);
    check("\\sin^2(1)+\\cos^2(1)", false, 1);
    check("\\sin 2\\pi", false, 0, 0, 1e-9);
    check("\\ln e", false, 1);
    check("\\log 1000", false, 3);
    check("\\log_{2}8", false, 3);
    check("|{-3}|+|2-5|", false, 6);
    check("\\lfloor 2.7\\rfloor+\\lceil 2.1\\rceil", false, 5);
    check("\\min(3,2)+\\max(1,5)+\\operatorname{mod}(7,3)", false, 8);
    check("\\sum_{n=1}^{10}n", false, 55);
    check("\\sum_{n=1}^{10}n^2", false, 385);
    check("\\prod_{n=1}^{5}n", false, 120);
    check("\\sum_{n=1}^{\\infty}\\frac{1}{n^2}", false, PI*PI/6, 0, 1e-5);
    check("\\sum_{n=0}^{\\infty}\\frac{1}{n!}", false, M_E, 0, 1e-12);
    check("\\sum_{n=0}^{\\infty}\\frac{(-1)^n}{2n+1}", false, PI/4, 0, 1e-4);
    check("\\sum_{n=-\\infty}^{\\infty}e^{-n^2}", false, 1.7726375, 0, 1e-6);
    check("\\sum_{n=-\\infty}^{3}2^{n}", false, 16);
    check("\\prod_{n=1}^{\\infty}\\left(1-\\frac{1}{(n+1)^2}\\right)", false, 0.5, 0, 1e-4);
    check("\\prod_{n=1}^{\\infty}\\frac{4n^2}{4n^2-1}", false, PI/2, 0, 1e-4);
    check("\\Gamma(5)", false, 24, 0, 1e-9);
    check("\\Gamma(0.5)", false, std::sqrt(PI), 0, 1e-9);
    check("\\zeta(2)", false, PI*PI/6, 0, 1e-9);
    check("\\zeta(-1)", false, -1.0/12, 0, 1e-9);
    check("\\zeta(0)", false, -0.5, 0, 1e-9);
    check("\\zeta(3)", false, 1.2020569031595942, 0, 1e-9);
    check("a^2+b", false, 11, 0, 1e-9, 2000, {{"a",3},{"b",2}});
    // derivatives (symbolic): d/da of an expression in the constant a, notation f' / f''
    check("\\frac{d}{da}a^3", false, 12, 0, 1e-9, 2000, {{"a",2}});
    check("\\frac{d}{da}\\left(a^2\\sin a\\right)", false, 2*2*std::sin(2.0)+4*std::cos(2.0), 0, 1e-9, 2000, {{"a",2}});
    check("\\frac{d}{da}e^{a^2}", false, 4*std::exp(4.0), 0, 1e-9, 2000, {{"a",2}});
    check("\\frac{d^2}{da^2}a^4", false, 48, 0, 1e-9, 2000, {{"a",2}});
    check("\\frac{d^3}{da^3}a^5", false, 240, 0, 1e-9, 2000, {{"a",2}});
    check("\\frac{d}{da}\\ln a", false, 0.5, 0, 1e-12, 2000, {{"a",2}});
    check("\\frac{d}{da}a^a", false, 4*(std::log(2.0)+1), 0, 1e-9, 2000, {{"a",2}});
    check("\\frac{d}{da}\\arctan a", false, 0.2, 0, 1e-12, 2000, {{"a",2}});
    check("\\frac{\\partial}{\\partial b}\\left(a^2b^3\\right)", false, 4*3*9, 0, 1e-9, 2000, {{"a",2},{"b",3}});
    check("\\frac{d}{da}\\int_{0}^{a}t^2\\,dt", false, 4, 0, 1e-9, 2000, {{"a",2}});
    check("\\frac{d}{da}\\sum_{n=1}^{4}a^n", false, 1+2*2+3*4+4*8, 0, 1e-9, 2000, {{"a",2}});
    // complex mode
    check("e^{i\\pi}+1", true, 0, 0, 1e-9);
    check("i^2", true, -1);
    check("\\sqrt{-4}", true, 0, 2);
    check("(1+2i)(3-i)", true, 5, 5);
    check("\\overline{3+4i}", true, 3, -4);
    check("|3+4i|", true, 5);
    check("\\operatorname{Re}(2+3i)+\\operatorname{Im}(2+3i)", true, 5);
    check("\\operatorname{arg}(i)", true, PI/2);
    check("\\Gamma(i)", true, -0.1549498283018107, -0.4980156681183560, 1e-9);
    check("\\zeta\\left(\\frac12+14.134725141734693i\\right)", true, 0, 0, 1e-6);
    check("\\sum_{n=0}^{\\infty}\\left(\\frac{i}{2}\\right)^n", true, 0.8, 0.4, 1e-9);
    check("\\operatorname{iter}_{w=1}^{20}\\left(\\frac{w+2/w}{2}\\right)", true, std::sqrt(2.0), 0, 1e-12);
    check("\\operatorname{esc}_{w=0}^{200}\\left(w^2+1\\right)", true, 1.5, 0, 2.0); // escapes quickly
    // sin(pi z)/(pi z) infinite product at z=0.5 : sin(pi/2)/(pi/2) = 2/pi
    check("\\prod_{n=1}^{\\infty}\\left(1-\\frac{0.25}{n^2}\\right)", true, 2/PI, 0, 1e-4);
    {   // subscripted Greek constants, defined with proper LaTeX lines
        ParamMap pm;
        Analysis A = analyze({"\\theta_{1}=2", "\\theta_{2}=3", "\\theta_{1}+\\theta_{2}"}, false, pm, 2000);
        bool ok = A.lines[2].hasValue && std::fabs(A.lines[2].value.real() - 5) < 1e-9;
        printf("%s %-60s = %g\n", ok ? "ok  " : "FAIL", "\\theta_{1}+\\theta_{2}  (defined by lines)", A.lines[2].value.real());
        if (!ok) fails++;
    }
    // functions defined by the user
    {
        std::vector<std::string> src={"f(x)=x^2+1","g(x,y)=f(x)*y","g(2,3)"}; ParamMap pm;
        Analysis A=analyze(src,false,pm,1000);
        printf("%s user functions: g(2,3)=%s\n", (A.lines[2].hasValue&&std::abs(A.lines[2].value-15.0)<1e-12)?"ok  ":"FAIL", fmtValue(A.lines[2].value,false).c_str());
        if(!(A.lines[2].hasValue&&std::abs(A.lines[2].value-15.0)<1e-12)) fails++;
    }
    // definite integrals (adaptive Gauss-Kronrod), improper integrals, complex paths
    check("\\int_{0}^{1}x^2\\,dx", false, 1.0/3, 0, 1e-12);
    check("\\int_{0}^{\\pi}\\sin x\\,dx", false, 2, 0, 1e-12);
    check("\\int_{0}^{\\infty}e^{-x}dx", false, 1, 0, 1e-10);
    check("\\int_{-\\infty}^{\\infty}e^{-x^2}dx", false, std::sqrt(PI), 0, 1e-10);
    check("\\int_{1}^{\\infty}\\frac{1}{x^2}dx", false, 1, 0, 1e-10);
    check("\\int_{-\\infty}^{0}e^{x}dx", false, 1, 0, 1e-10);
    check("\\int_{1}^{0}x\\,dx", false, -0.5, 0, 1e-12);
    check("\\int_{0}^{1}\\frac{1}{\\sqrt{x}}dx", false, 2, 0, 1e-6);
    check("\\int_{0}^{1}\\int_{0}^{1}xy\\,dx\\,dy", false, 0.25, 0, 1e-10);
    check("\\int_{0}^{1}\\int_{0}^{x}y\\,dy\\,dx", false, 1.0/6, 0, 1e-10);
    check("\\int_{0}^{2}\\frac{1}{1+x^2}dx+1", false, std::atan(2.0)+1, 0, 1e-10);
    check("\\int_{0}^{1}e^{it}dt", true, std::sin(1.0), 1-std::cos(1.0), 1e-10);
    check("\\int_{0}^{i}z\\,dz", true, -0.5, 0, 1e-10);
    // limits (Richardson extrapolation)
    check("\\lim_{x\\to0}\\frac{\\sin x}{x}", false, 1, 0, 1e-9);
    check("\\lim_{x\\to0}\\frac{1-\\cos x}{x^2}", false, 0.5, 0, 1e-8);
    check("\\lim_{x\\to\\infty}\\left(1+\\frac{1}{x}\\right)^x", false, M_E, 0, 1e-9);
    check("\\lim_{x\\to\\infty}\\frac{3x^2+1}{x^2-5}", false, 3, 0, 1e-9);
    check("\\lim_{x\\to1}\\frac{x^2-1}{x-1}", false, 2, 0, 1e-9);
    check("\\lim_{x\\to0}\\frac{e^x-1}{x}", false, 1, 0, 1e-9);
    check("\\lim_{x\\to0^{+}}\\sqrt{x}", false, 0, 0, 1e-9);
    {
        auto val = [&](const char* l) { std::vector<std::string> s = {l}; ParamMap pm; Analysis A = analyze(s, false, pm, 2000); return A.lines[0]; };
        LineInfo a = val("\\lim_{x\\to0^{+}}\\frac{1}{x}"), b = val("\\lim_{x\\to0^{-}}\\frac{1}{x}"), c = val("\\lim_{x\\to0}\\frac{1}{x^2}");
        LineInfo d = val("\\lim_{x\\to0}\\frac{1}{x}"), e = val("\\lim_{x\\to0}\\sin\\frac{1}{x}"), g = val("\\lim_{x\\to0^{+}}\\ln x");
        bool ok = a.hasValue && std::isinf(a.value.real()) && a.value.real() > 0 && b.hasValue && b.value.real() < 0 && std::isinf(b.value.real()) &&
                  c.hasValue && c.value.real() > 0 && std::isinf(c.value.real()) && g.hasValue && g.value.real() < 0 &&
                  !d.hasValue && !d.error.empty() && !e.hasValue && !e.error.empty();
        printf("%s limits: infinite and non-existent  (1/x: %s | %s)\n", ok ? "ok  " : "FAIL", d.error.c_str(), e.error.c_str());
        if (!ok) fails++;
    }
    // f', f'', derivatives of user functions, unsupported derivatives
    {
        std::vector<std::string> src = {"f(x)=x^3-3x", "f'(2)", "f''(2)", "g(x,y)=x^2y^3", "a=2", "b=3", "\\frac{\\partial}{\\partial b}g(a,b)",
                                        "\\frac{d}{dx}f(x)", "f'''(1)", "\\frac{d}{dx}\\Gamma(x)", "h(x)=\\sin f(x)", "h'(0)"};
        ParamMap pm;
        Analysis A = analyze(src, false, pm, 1000);
        auto v = [&](int i) { return A.lines[i].hasValue ? A.lines[i].value.real() : NAN; };
        bool ok = std::fabs(v(1) - 9) < 1e-12 && std::fabs(v(2) - 12) < 1e-12 && std::fabs(v(6) - 3 * 4 * 9) < 1e-12 && std::fabs(v(8) - 6) < 1e-12 &&
                  A.lines[7].type == LT::Curve && A.lines[9].type == LT::Error && std::fabs(v(11) - (-3)) < 1e-12;
        printf("%s derivatives of user functions: f'(2)=%g f''(2)=%g dg/db=%g f'''(1)=%g h'(0)=%g  (Gamma' -> %s)\n", ok ? "ok  " : "FAIL", v(1), v(2), v(6), v(8), v(11), A.lines[9].error.c_str());
        if (!ok) fails++;
    }
    // piecewise definitions and domain restrictions
    check("\\left\\{a<0:-a,a^{2}\\right\\}", false, 3, 0, 1e-12, 2000, {{"a",-3}});
    check("\\left\\{a<0:-a,a^{2}\\right\\}", false, 4, 0, 1e-12, 2000, {{"a",2}});
    check("\\{a<0:-1,a=0:0,1\\}", false, 0, 0, 1e-12, 2000, {{"a",0}});
    check("\\{a<0:-1,a=0:0,1\\}", false, 1, 0, 1e-12, 2000, {{"a",5}});
    check("\\left\\{0<a<5:1,0\\right\\}", false, 1, 0, 1e-12, 2000, {{"a",3}});
    check("\\left\\{0<a<5:1,0\\right\\}", false, 0, 0, 1e-12, 2000, {{"a",7}});
    check("a^{2}\\left\\{a>0,a<3\\right\\}", false, 4, 0, 1e-12, 2000, {{"a",2}});
    check("\\frac{d}{da}\\{a<0:-a,a^{2}\\}", false, 4, 0, 1e-12, 2000, {{"a",2}});
    check("\\frac{d}{da}\\{a<0:-a,a^{2}\\}", false, -1, 0, 1e-12, 2000, {{"a",-3}});
    check("\\int_{-1}^{2}\\{t<0:-t,t^{2}\\}dt", false, 0.5 + 8.0/3, 0, 1e-9);
    {
        auto val = [&](const char* l, double a) { std::vector<std::string> s = {std::string("a=") + std::to_string(a), l}; ParamMap pm; return analyze(s, false, pm, 2000).lines[1]; };
        LineInfo u = val("\\{a<0:-1\\}", 3), v = val("a\\left\\{a>0\\right\\}", -1), w = val("\\{a<0:1,2,3\\}", 0), z = val("\\{a<0\\}", 0);
        bool ok = u.hasValue && std::isnan(u.value.real()) && v.hasValue && std::isnan(v.value.real()) && w.type == LT::Error && z.type == LT::Error;
        printf("%s no default / outside the domain is undefined (NaN); malformed pieces are errors (%s | %s)\n", ok ? "ok  " : "FAIL", w.error.c_str(), z.error.c_str());
        if (!ok) fails++;
        std::vector<std::string> s = {"y=\\{x<0:-x,x^{2}\\}", "y=\\sin x\\left\\{0<x<6\\right\\}", "x^2+y^2=1\\left\\{x>0\\right\\}", "(\\cos t,\\sin t)\\left\\{t<3\\right\\}", "f(x)=x\\{x>0\\}"};
        ParamMap pm;
        Analysis A = analyze(s, false, pm, 100);
        bool ok2 = A.lines[0].type == LT::Curve && A.lines[1].type == LT::Curve && A.lines[2].type == LT::Implicit && A.lines[3].type == LT::Parametric && A.lines[4].type == LT::FuncDef;
        printf("%s piecewise / restricted lines keep their kind (curve, curve, implicit, parametric, function)\n", ok2 ? "ok  " : "FAIL");
        if (!ok2) fails++;
    }
    // polar coordinates: r=f(theta) is a curve, other relations with theta become implicit in x,y
    {
        auto kind = [&](std::vector<std::string> d, size_t i) { ParamMap pm; return analyze(d, false, pm, 100).lines[i].type; };
        auto paramNames = [&](std::vector<std::string> d) { ParamMap pm; analyze(d, false, pm, 100); std::string s; for (auto& kv : pm) s += kv.first + ","; return s; };
        bool ok = kind({"r=1+\\cos\\theta"}, 0) == LT::Polar && kind({"a=3", "r=\\sin(a\\theta)"}, 1) == LT::Polar &&
                  kind({"r<1+\\cos\\theta"}, 0) == LT::Implicit && kind({"r^2=\\cos(2\\theta)"}, 0) == LT::Implicit && kind({"r\\sin\\theta=1"}, 0) == LT::Implicit &&
                  kind({"x^2+y^2=r^2", "y\\le x-1"}, 0) == LT::Implicit && paramNames({"x^2+y^2=r^2"}) == "r," &&   // r stays a slider without theta
                  kind({"r=2"}, 0) == LT::Const && kind({"\\theta=1", "r=\\theta"}, 1) == LT::Const &&              // defined names are constants
                  paramNames({"r=1+\\cos\\theta"}).empty() && paramNames({"r<1+\\cos\\theta"}).empty();            // no slider for r or theta
        printf("%s polar classification (r=f(theta) curve, relations -> implicit, no auto sliders, r stays a slider otherwise)\n", ok ? "ok  " : "FAIL");
        if (!ok) fails++;
        ParamMap pm;
        Analysis A = analyze({"r=1+\\cos\\theta", "r<1+\\cos\\theta", "r^2=\\cos(2\\theta)"}, false, pm, 100);
        Env e;
        e.set("theta", 0.0);
        double r0 = eval(*A.lines[0].expr, e).real();
        e.set("x", 0.5); e.set("y", 0.0);
        double a = (eval(*A.lines[1].lhs, e) - eval(*A.lines[1].rhs, e)).real();           // r=0.5, theta=0 : 0.5 - 2
        e.set("x", -1.0);
        double b = (eval(*A.lines[1].lhs, e) - eval(*A.lines[1].rhs, e)).real();           // r=1, theta=pi : 1 - 0
        e.set("x", 0.6); e.set("y", 0.8);
        double th = std::atan2(0.8, 0.6), c = (eval(*A.lines[2].lhs, e) - eval(*A.lines[2].rhs, e)).real();  // r=1: 1 - cos(2 theta)
        bool ok2 = std::fabs(r0 - 2) < 1e-12 && std::fabs(a + 1.5) < 1e-12 && std::fabs(b - 1) < 1e-12 && std::fabs(c - (1 - std::cos(2 * th))) < 1e-12;
        printf("%s polar values: r(0)=%g, r<1+cos(theta) residuals %g %g, r^2=cos(2 theta) residual %g\n", ok2 ? "ok  " : "FAIL", r0, a, b, c);
        if (!ok2) fails++;
    }
    // polar lines in Complex mode, with a constant r elsewhere, and no stale parameters
    {
        auto kindOf = [&](std::vector<std::string> d, size_t i, bool cm) { ParamMap pm; return analyze(d, cm, pm, 100).lines[i].type; };
        auto names = [&](std::vector<std::string> d, bool cm) { ParamMap pm; analyze(d, cm, pm, 100); std::string s; for (auto& kv : pm) s += kv.first + ","; return s; };
        bool ok = kindOf({"r=1+\\cos\\theta"}, 0, true) == LT::Polar && names({"r=1+\\cos\\theta"}, true).empty() &&           // Complex mode: a curve, no theta slider
                  kindOf({"r=2", "r=1+\\cos\\theta"}, 1, false) == LT::Polar && names({"r=2", "r=1+\\cos\\theta"}, false) == "r,";   // r=2 stays a constant
        printf("%s polar curves in Complex mode and next to a constant r (no theta slider)\n", ok ? "ok  " : "FAIL");
        if (!ok) fails++;
        ParamMap pm;  // typing "r=2" first and then continuing must not leave the intermediate constant behind
        analyze({"r=2"}, false, pm, 100);
        bool had = pm.count("r") > 0;
        analyze({"r=2\\sin\\theta"}, false, pm, 100);
        bool ok2 = had && pm.empty();
        analyze({"a=3", "y=ax"}, false, pm, 100);
        analyze({"y=ax"}, false, pm, 100);  // the line a=3 was deleted: a becomes an automatic slider again
        bool ok3 = pm.count("a") && pm["a"].autoCreated;
        printf("%s stale parameters are removed (retyped line, deleted definition)\n", ok2 && ok3 ? "ok  " : "FAIL");
        if (!(ok2 && ok3)) fails++;
    }
    // contours (marching squares) and dashes
    {
        auto circle = [](double x, double y) { return x * x + y * y - 1; };
        auto cs = contourLines(circle, -2, -2, 2, 2, 60, 60);
        double maxErr = 0, len = 0;
        for (auto& p : cs) for (size_t k = 0; k < p.pts.size(); ++k) {
            maxErr = std::max(maxErr, std::fabs(std::hypot(p.pts[k][0], p.pts[k][1]) - 1));
            if (k) len += std::hypot(p.pts[k][0] - p.pts[k - 1][0], p.pts[k][1] - p.pts[k - 1][1]);
        }
        bool ok = cs.size() == 1 && cs[0].closed && maxErr < 2e-3 && std::fabs(len - 2 * M_PI) < 0.05;
        printf("%s contour of the unit circle: %zu polyline(s), closed=%d, max radius error %.1e, length %.4f\n", ok ? "ok  " : "FAIL", cs.size(), cs.empty() ? 0 : (int)cs[0].closed, maxErr, len);
        if (!ok) fails++;
        auto line = contourLines([](double x, double y) { return y - x; }, -2, -2, 2, 2, 20, 20);
        auto cross = contourLines([](double x, double y) { return x * y; }, -2, -2, 2, 2, 21, 21);
        auto holes = contourLines([](double x, double y) { return x < 0 ? NAN : y - 1; }, -2, -2, 2, 2, 20, 20);  // undefined for x<0
        double minx = 9;
        for (auto& p : holes) for (auto& q : p.pts) minx = std::min(minx, q[0]);
        bool ok2 = line.size() == 1 && !line[0].closed && cross.size() == 2 && holes.size() == 1 && minx >= -1e-9;
        printf("%s contours: diagonal line is one open polyline, x*y=0 gives two crossing lines, NaN cells are skipped\n", ok2 ? "ok  " : "FAIL");
        if (!ok2) fails++;
        Polyline seg;
        seg.pts = {{0, 0}, {50, 0}, {100, 0}};
        auto dashes = dashPolyline(seg, 6, 4);  // 100 / 10 = 10 dashes of length 6
        bool ok3 = dashes.size() == 10;
        for (auto& d : dashes) { double l = 0; for (size_t k = 1; k < d.size(); ++k) l += std::hypot(d[k][0] - d[k - 1][0], d[k][1] - d[k - 1][1]); if (std::fabs(l - 6) > 1e-9) ok3 = false; }
        printf("%s dashes follow the arc length across polyline corners: %zu dashes of length 6\n", ok3 ? "ok  " : "FAIL", dashes.size());
        if (!ok3) fails++;
    }
    // systems of relations: region = and/or tree, each boundary only where it bounds the region
    {
        ParamMap pm;
        Analysis A = analyze({"x^2+y^2<4, y>0", "x<-1 \\lor x>1", "1<x^2+y^2<4", "x^2+y^2=4, y>0", "x>0, y>0 \\lor x<0, y<0",
                              "r<1, \\theta>0", "x+y=1, x-y=0", "1, 2", "y>0\\{x<0 \\lor x>1\\}"}, false, pm, 100);
        Env e;
        auto at = [&](double x, double y) { e.set("x", x); e.set("y", y); };
        auto in = [&](int i, double x, double y) { at(x, y); return evalCondition(*A.lines[i].region, e); };
        // number of boundaries passing through a point (f = 0 there and the boundary applies)
        auto on = [&](int i, double x, double y) {
            at(x, y);
            int n = 0;
            for (auto& d : A.lines[i].edges)
                if (std::fabs(eval(*d.f, e).real()) < 1e-9 && (!d.cond || evalCondition(*d.cond, e))) ++n;
            return n;
        };
        bool ok = in(0, 0, 1) && !in(0, 0, -1) && !in(0, 3, 1) && in(1, -2, 0) && in(1, 2, 0) && !in(1, 0, 0) &&
                  in(2, 1.5, 0) && !in(2, 0.5, 0) && !in(2, 3, 0) && in(4, 1, 1) && in(4, -1, -1) && !in(4, -1, 1);
        printf("%s system regions (and, or, chains, precedence)\n", ok ? "ok  " : "FAIL");
        if (!ok) fails++;
        bool ok2 = on(0, 0, 2) == 1 && on(0, 0, -2) == 0 &&   // lower half of the circle does not bound the half disk
                   on(0, 1, 0) == 1 && on(0, 3, 0) == 0 &&     // the line y=0 only inside the circle
                   on(3, 0, 2) == 1 && on(3, 0, -2) == 0 &&    // equation restricted by the inequality
                   A.lines[0].edges.size() == 2 && A.lines[0].edges[0].strict && !A.lines[3].edges[0].strict && A.lines[2].edges.size() == 2;
        printf("%s system boundaries apply only where they bound the region\n", ok2 ? "ok  " : "FAIL");
        if (!ok2) fails++;
        bool ok3 = A.lines[5].type == LT::Implicit && A.lines[6].type == LT::Error && A.lines[7].type == LT::Error && A.lines[8].type == LT::Implicit && pm.empty();
        printf("%s polar systems; two equations and non-relations are errors (%s | %s)\n", ok3 ? "ok  " : "FAIL", A.lines[6].error.c_str(), A.lines[7].error.c_str());
        if (!ok3) fails++;
    }
    // parameter animation
    {
        auto run = [](int mode, double from, int steps) {
            Anim a; a.mode = mode; a.seconds = 1.0; animStart(a, from, 0, 10);
            for (int i = 0; i < steps; ++i) animStep(a, 0, 10, 0.1);  // each step moves 1
            return a;
        };
        Anim l = run(ANIM_LOOP, 0, 13), p = run(ANIM_PINGPONG, 0, 13), p2 = run(ANIM_PINGPONG, 0, 23), o = run(ANIM_ONCE, 0, 13), again = run(ANIM_ONCE, 10, 0);
        bool ok = std::fabs(l.value - 3) < 1e-9 && std::fabs(p.value - 7) < 1e-9 && p.dir == -1 && std::fabs(p2.value - 3) < 1e-9 && p2.dir == 1 &&
                  o.value == 10 && !o.playing && again.value == 0 && again.playing;
        printf("%s animation: loop=%g ping-pong=%g,%g once=%g\n", ok ? "ok  " : "FAIL", l.value, p.value, p2.value, o.value);
        if (!ok) fails++;
    }
    // traced point and tangent
    {
        auto parabola = [](double u, double& x, double& y) { x = u; y = u * u; return true; };
        auto circle = [](double u, double& x, double& y) { x = std::cos(u); y = std::sin(u); return true; };
        auto corner = [](double u, double& x, double& y) { x = u; y = std::fabs(u); return true; };
        auto root = [](double u, double& x, double& y) { x = u; y = std::sqrt(u); return u >= 0; };
        CurveFrame a = curveFrame(parabola, 1, 1e-6), b = curveFrame(circle, 0, 1e-6), c = curveFrame(corner, 0, 1e-6), d = curveFrame(root, 0, 1e-6), e = curveFrame(root, -1, 1e-6);
        bool ok = a.hasTangent && std::fabs(a.ty / a.tx - 2) < 1e-5 && b.hasTangent && std::fabs(b.tx) < 1e-5 && b.ty > 0.99 && c.ok && !c.hasTangent && d.ok && !e.ok;
        printf("%s tangent: slope of x^2 at 1 = %.6f, circle vertical, corner has none\n", ok ? "ok  " : "FAIL", a.ty / a.tx);
        if (!ok) fails++;
    }
    // lists and ranges, elementwise operations, list functions, lists of points
    {
        auto last = [](std::vector<std::string> d, bool cm = false) { ParamMap pm; return analyze(d, cm, pm, 2000).lines.back(); };
        auto list = [&](std::vector<std::string> d, std::vector<double> want) {
            LineInfo L = last(d);
            bool ok = L.type == LT::List && L.hasValue && L.list.size() == want.size();
            for (size_t i = 0; ok && i < want.size(); ++i) ok = std::abs(L.list[i] - want[i]) < 1e-9;
            printf("%s list %-55s %s\n", ok ? "ok  " : "FAIL", d.back().c_str(), L.error.c_str());
            if (!ok) fails++;
        };
        list({"[1,2,3]"}, {1, 2, 3});
        list({"\\left[1...4\\right]"}, {1, 2, 3, 4});
        list({"[1,3...9]"}, {1, 3, 5, 7, 9});
        list({"[5,...,3]"}, {5, 4, 3});
        list({"[0,0.1...0.3]"}, {0, 0.1, 0.2, 0.3});
        list({"[1,3...8]"}, {1, 3, 5, 7});
        list({"[1\\ldots 3]"}, {1, 2, 3});
        list({"[]"}, {});
        list({"L=[1,2,3]", "2L+1"}, {3, 5, 7});
        list({"L=[1,2,3]", "M=L^{2}", "M-L"}, {0, 2, 6});
        list({"[1,2]+[10,20,30]"}, {11, 22});                         // the shorter list sets the length
        list({"f(x)=x^2", "f([1,2,3])"}, {1, 4, 9});
        list({"\\sqrt{[1,4,9]}"}, {1, 2, 3});
        list({"a=3", "[1...a]"}, {1, 2, 3});
        list({"M=2L", "L=[1,2]", "M"}, {2, 4});                        // order of the lines does not matter
        check("\\operatorname{total}([1...100])", false, 5050);
        check("\\operatorname{mean}([1,2,6])", false, 3);
        check("\\operatorname{length}([4,5,6,7])", false, 4);
        check("\\min([4,2,9])+\\max([4,2,9])", false, 11);
        check("\\min(4,2,9)", false, 2);
        check("\\operatorname{total}([1,2,3]^{2})+1", false, 15);
        check("\\operatorname{total}([i,1])", true, 1, 1);
        {
            ParamMap pm;
            Analysis A = analyze({"L=[1,2,3]", "a=\\operatorname{mean}(L)", "y=ax"}, false, pm, 100);
            bool ok = A.lines[1].type == LT::Const && A.lines[1].hasValue && std::abs(A.lines[1].value - 2.0) < 1e-12 &&
                      pm.size() == 1 && pm.count("a") && std::abs(pm["a"].v - 2.0) < 1e-12;
            printf("%s list statistics define constants; a list name gets no slider\n", ok ? "ok  " : "FAIL");
            if (!ok) fails++;
        }
        {
            std::string s = fmtList({1.0, 2.0}, false) + " " + fmtList(std::vector<cd>(20, 1.0), false, 2);
            bool ok = s == "[1, 2] [1, 1, ...] (20 items)";
            printf("%s list text %s\n", ok ? "ok  " : "FAIL", s.c_str());
            if (!ok) fails++;
        }
        list({"[\\operatorname{total}([1,2]),\\operatorname{total}([3,4])]+\\operatorname{total}([1,1])"}, {5, 9});
        auto points = [&](std::vector<std::string> d, std::vector<std::array<double, 2>> want) {
            LineInfo L = last(d);
            bool ok = L.type == LT::Point && L.listPoints && L.points.size() == want.size();
            for (size_t i = 0; ok && i < want.size(); ++i) ok = std::fabs(L.points[i][0] - want[i][0]) < 1e-9 && std::fabs(L.points[i][1] - want[i][1]) < 1e-9;
            printf("%s points %-53s %s\n", ok ? "ok  " : "FAIL", d.back().c_str(), L.error.c_str());
            if (!ok) fails++;
        };
        points({"([1,2,3],[4,5,6])"}, {{1, 4}, {2, 5}, {3, 6}});
        points({"L=[1...3]", "(L,L^{2})"}, {{1, 1}, {2, 4}, {3, 9}});
        points({"L=[1,2]", "(L,7)"}, {{1, 7}, {2, 7}});
        auto error = [&](std::vector<std::string> d) {
            LineInfo L = last(d);
            bool ok = L.type == LT::Error && !L.error.empty();
            printf("%s error %-54s %s\n", ok ? "ok  " : "FAIL", d.back().c_str(), L.error.c_str());
            if (!ok) fails++;
        };
        error({"[1,[2,3]]"});
        error({"[1...10000000]"});
        error({"[1,2...0]"});
        error({"M=M+[1]"});
        error({"L=[1,2]", "\\sum_{n=1}^{3}nL"});
        error({"L=[1,2]", "f(x)=x+L"});
        // index
        list({"L=[5,6,7]", "L[[1,3]]"}, {5, 7});
        list({"L=[5,6,7,8]", "L[2...3]"}, {6, 7});
        check("[5,6,7][2]", false, 6);
        check("[5,6,7][2]^{2}+1", false, 37);
        {
            ParamMap pm;
            Analysis A = analyze({"L=[5,6,7]", "k=3", "i_{tem}=L[k]", "y=i_{tem}x", "L[0]", "L[4]", "L[1.5]"}, false, pm, 100);
            bool ok = A.lines[2].type == LT::Const && std::abs(A.lines[2].value - 7.0) < 1e-12 && A.lines[3].type == LT::Curve && pm.size() == 2;
            for (int i = 4; i < 7; ++i) ok = ok && A.lines[i].hasValue && std::isnan(A.lines[i].value.real());
            printf("%s item = L[index]; an index outside the list is undefined\n", ok ? "ok  " : "FAIL");
            if (!ok) fails++;
        }
        error({"a=2", "a[1]"});
        // for ... in
        list({"[i^{2}\\operatorname{for}i\\in[1...4]]"}, {1, 4, 9, 16});
        list({"L=[2,3]", "\\left[10k\\ \\operatorname{for}\\ k\\in L\\right]"}, {20, 30});
        list({"L=[1,2,3,4]", "[\\operatorname{total}(L[1...i])\\operatorname{for}i\\in[1...4]]"}, {1, 3, 6, 10});
        list({"L=[1,2]", "[10L\\operatorname{for}L\\in[5,6]]"}, {50, 60});             // the loop variable hides the list L
        list({"[\\sum_{n=1}^{i}n\\operatorname{for}i\\in[1...3]]"}, {1, 3, 6});
        list({"M=[n+1\\operatorname{for}n\\in N]", "N=[1,2]", "M"}, {2, 3});
        {
            ParamMap pm;
            analyze({"[ai\\operatorname{for}i\\in[1,2]]"}, false, pm, 100);
            bool ok = pm.size() == 1 && pm.count("a");
            printf("%s the loop variable gets no slider\n", ok ? "ok  " : "FAIL");
            if (!ok) fails++;
        }
        error({"[i\\operatorname{for}i\\in5]"});
        error({"[[i,i]\\operatorname{for}i\\in[1,2]]"});
        error({"[\\operatorname{total}([j\\operatorname{for}j\\in[1...10000]])\\operatorname{for}i\\in[1...10000]]"});
        // statistics
        check("\\operatorname{median}([5,1,4])", false, 4);
        check("\\operatorname{median}([4,1,3,2])", false, 2.5);
        check("\\operatorname{dispersion}([2,4,4,4,5,5,7,9])", false, 4);
        check("\\operatorname{stdev}([2,4,4,4,5,5,7,9])", false, 2);
        check("\\operatorname{range}([3,-1,8])", false, 9);
        // floor, ceil, round
        list({"\\lfloor[1.5,-1.5]\\rfloor"}, {1, -2});
        list({"\\operatorname{ceil}([1.5,-1.5])"}, {2, -1});
        list({"\\operatorname{round}([1.4,1.6])"}, {1, 2});
        check("\\operatorname{floor}(2.7)", false, 2);
        check("\\operatorname{round}(3.14159,2)", false, 3.14, 0, 1e-12);
        check("\\operatorname{round}(1234,-2)", false, 1200, 0, 1e-12);
        // approx
        {
            auto text = [&](std::vector<std::string> d, const std::string& want, bool cm = false) {
                LineInfo L = last(d, cm);
                std::string got = !L.hasValue ? L.error : L.type == LT::List ? fmtList(L.list, cm, 8, L.boolean) : L.boolean ? fmtBool(L.value) : fmtValue(L.value, cm);
                bool ok = got == want;
                printf("%s text %-52s -> %s\n", ok ? "ok  " : "FAIL", d.back().c_str(), got.c_str());
                if (!ok) fails++;
            };
            text({"\\operatorname{approx}(\\pi,3.14,2)"}, "true");
            text({"\\operatorname{approx}(\\pi,3.14,3)"}, "false");
            text({"\\operatorname{approx}(0.1+0.2,0.3,12)"}, "true");
            text({"\\operatorname{approx}([1,2],[1,2.1],3)"}, "[true, false]");
            text({"b=\\operatorname{approx}(1,1,5)"}, "true");
            text({"b=\\operatorname{approx}(1,2,5)", "b"}, "false");
            text({"[\\operatorname{approx}(i,2,0)\\operatorname{for}i\\in[1,2]]"}, "[false, true]");
            text({"\\operatorname{approx}(i,i+0.001,2)"}, "true", true);
            text({"\\operatorname{approx}(1,1,5)+1"}, "2");
        }
    }
    // curves and relations: cases, families, filters, polar, regions, corners, regression
    {
        auto ok_ = [&](const char* what, bool ok) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) fails++; };
        auto run = [](std::vector<std::string> d) { ParamMap pm; return analyze(d, false, pm, 2000); };
        auto last = [&](std::vector<std::string> d) { return run(d).lines[d.size() - 1]; };
        // \begin{cases}
        check("\\begin{cases}-a&a<0\\\\a^{2}&\\text{otherwise}\\end{cases}", false, 9, 0, 1e-12, 2000, {{"a",-9}});
        check("\\begin{cases}-a&a<0\\\\a^{2}&\\text{otherwise}\\end{cases}", false, 4, 0, 1e-12, 2000, {{"a",2}});
        check("\\begin{cases}1,&\\text{if }a>0\\\\2&a\\le 0\\\\\\end{cases}+10", false, 11, 0, 1e-12, 2000, {{"a",2}});
        ok_("cases without & is a system", last({"\\begin{cases}x^{2}+y^{2}<4\\\\y>0\\end{cases}"}).edges.size() == 2);
        ok_("cases curve", last({"y=\\begin{cases}x&x>0\\\\0&\\text{otherwise}\\end{cases}"}).type == LT::Curve);
        ok_("unclosed cases is an error", last({"\\begin{cases}1&x>0"}).type == LT::Error);
        // filters, sort, two variables
        auto list = [&](std::vector<std::string> d, std::vector<double> want) {
            LineInfo L = last(d);
            bool ok = L.type == LT::List && L.list.size() == want.size();
            for (size_t i = 0; ok && i < want.size(); ++i) ok = std::abs(L.list[i] - want[i]) < 1e-9;
            printf("%s list %-60s %s\n", ok ? "ok  " : "FAIL", d.back().c_str(), L.error.c_str()); if (!ok) fails++;
        };
        list({"L=[5,1,4,2]", "L[L>2]"}, {5, 4});
        list({"L=[5,1,4,2]", "L[1<L<5]"}, {4, 2});
        list({"L=[5,1,4,2]", "\\operatorname{sort}(L)"}, {1, 2, 4, 5});
        list({"[10i+j\\operatorname{for}i\\in[1,2],j\\in[1...3]]"}, {11, 12, 13, 21, 22, 23});
        list({"[j\\operatorname{for}i\\in[1...3],j\\in[1...i]]"}, {1, 1, 2, 1, 2, 3});
        // families of curves
        auto family = [&](std::vector<std::string> d, LT kind, int n) {
            Analysis A = run(d);
            const size_t i = d.size() - 1;
            int found = 0; bool kinds = true;
            for (size_t k = d.size(); k < A.lines.size(); ++k)
                if (A.lines[k].owner == static_cast<int>(i)) { ++found; kinds = kinds && A.lines[k].type == kind; }
            bool ok = A.lines[i].type == LT::Family && found == n && kinds;
            printf("%s family %-58s %d %s\n", ok ? "ok  " : "FAIL", d.back().c_str(), found, A.lines[i].error.c_str()); if (!ok) fails++;
        };
        family({"L=[1,2,3]", "y=Lx"}, LT::Curve, 3);
        family({"y=\\sin(x+[0...3])"}, LT::Curve, 4);
        family({"x^{2}+y^{2}=[1,4]"}, LT::Implicit, 2);
        family({"r=[1,2]\\cos\\theta"}, LT::Polar, 2);
        family({"(\\cos t,[1,2]\\sin t)"}, LT::Parametric, 2);
        ok_("an implicit family has at most 16 members (the GPU limit)", last({"x^{2}+y^{2}=[1...17]"}).type == LT::Error && last({"x^{2}+y^{2}=[1...16]"}).type == LT::Family);
        {
            Analysis A = run({"y=[x,2x]"});
            Env e; e.set("x", 3);
            ok_("family members keep x", A.lines.size() == 3 && std::abs(eval(*A.lines[2].expr, e) - 6.0) < 1e-12);
        }
        ok_("a family has at most 50 members", last({"y=[1...100]x"}).type == LT::Error);
        // polar: automatic range and negative r
        auto period = [](double (*f)(double)) { return polarPeriod(f); };
        ok_("period of a cardioid is 2 pi", std::fabs(period([](double t) { return 1 + std::cos(t); }) - 2 * M_PI) < 1e-9);
        ok_("period of cos(3t) is pi", std::fabs(period([](double t) { return std::cos(3 * t); }) - M_PI) < 1e-9);
        ok_("period of cos(t/2) is 4 pi", std::fabs(period([](double t) { return std::cos(t / 2); }) - 4 * M_PI) < 1e-9);
        ok_("a spiral has no period", period([](double t) { return t; }) == 0);
        {
            auto inside = [&](const char* line, double x, double y) {
                Analysis A = run({line});
                const LineInfo& L = A.lines[0];
                Env e; e.set("x", x); e.set("y", y);
                if (L.region) return evalCondition(*L.region, e);
                return (eval(*L.lhs, e) - eval(*L.rhs, e)).real() < 0;
            };
            ok_("r<-1 is the unit disk", inside("r<-1+0\\theta", 0.5, 0) && inside("r<-1+0\\theta", 0, -0.5) && !inside("r<-1+0\\theta", 2, 0));
            ok_("r<cos(theta)-2 uses negative r", inside("r<\\cos\\theta-2", 2.5, 0) && !inside("r<\\cos\\theta-2", -2, 0));
        }
        // inequality lines together, and corner points
        {
            Analysis A = run({"x^{2}+y^{2}<4", "y>0", "y=x"});
            LineInfo both;
            bool made = intersectRegions({&A.lines[0], &A.lines[1], &A.lines[2]}, both);
            Env e;
            auto in = [&](double x, double y) { e.set("x", x); e.set("y", y); return evalCondition(*both.region, e); };
            ok_("inequality lines intersect; equations do not take part", made && in(0, 1) && !in(0, -1) && !in(0, 3) && both.edges.size() == 2);
            auto c = cornerPoints(both.edges, both.region, Env{}, -5, -5, 5, 5);
            bool ok = c.size() == 2;
            for (auto& q : c) ok = ok && std::fabs(std::fabs(q[0]) - 2) < 1e-6 && std::fabs(q[1]) < 1e-6;
            ok_("corners of the half disk", ok);
            LineInfo tri = last({"x>0,y>0,x+y<1"});
            ok_("a triangle has three corners", cornerPoints(tri.edges, tri.region, Env{}, -5, -5, 5, 5).size() == 3);
        }
        // regression and tables
        {
            Fit a = fitCurve({{0, 1}, {1, 3}, {2, 5}}, FIT_LINEAR);
            ok_("linear fit", a.ok && std::fabs(a.c[0] - 1) < 1e-9 && std::fabs(a.c[1] - 2) < 1e-9 && std::fabs(a.r2 - 1) < 1e-12);
            Fit q = fitCurve({{100, 0}, {101, 1}, {102, 4}, {103, 9}}, FIT_QUADRATIC);
            ok_("quadratic fit far from 0", q.ok && std::fabs(q.c[2] - 1) < 1e-6 && std::fabs(q.r2 - 1) < 1e-9);
            Fit x = fitCurve({{0, 2}, {1, 2 * M_E}, {2, 2 * M_E * M_E}}, FIT_EXP);
            ok_("exponential fit", x.ok && std::fabs(x.c[0] - 2) < 1e-9 && std::fabs(x.c[1] - 1) < 1e-9);
            ok_("fit needs enough different x", !fitCurve({{1, 1}, {1, 2}}, FIT_LINEAR).ok && !fitCurve({{0, -1}, {1, 1}}, FIT_EXP).ok);
            ParamMap pm;
            Analysis A = analyze({a.latex, x.latex, q.latex}, false, pm, 100);
            Env e; e.set("x", 2);
            bool ok = pm.empty();
            for (auto& L : A.lines) ok = ok && L.type == LT::Curve;
            ok_("fit text is a curve that the parser reads", ok && std::abs(eval(*A.lines[0].expr, e) - 5.0) < 1e-9);
            const std::string t = tableLatex({{1, 2}, {3, -4.5}});
            LineInfo L = last({t});
            ok_("table text makes the points again", L.type == LT::Point && L.points.size() == 2 && L.points[1][1] == -4.5);
            std::vector<std::array<double, 2>> back;
            ok_("table of number lists is editable", literalTable(*L.ast, back) && back.size() == 2 && back[1][0] == 3);
            ok_("a computed table is not editable", !literalTable(*run({"([1...3],[1,2,3])"}).lines[0].ast, back));
        }
    }
    // systems of equations
    {
        auto ok_ = [&](const char* what, bool ok) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) fails++; };
        auto run = [](std::string line) { ParamMap pm; return analyze({line}, false, pm, 100); };
        auto solve = [&](const std::string& line, bool& many) {
            Analysis A = run(line);
            std::vector<std::array<double, 2>> none;
            many = false;
            if (A.lines[0].type != LT::System) { printf("     (type %d %s)\n", (int)A.lines[0].type, A.lines[0].error.c_str()); return none; }
            return solveSystem(A.lines[0].edges, A.lines[0].region, Env{}, -10, -10, 10, 10, many);
        };
        auto has = [](const std::vector<std::array<double, 2>>& v, double x, double y) {
            for (auto& p : v) if (std::hypot(p[0] - x, p[1] - y) < 1e-6) return true;
            return false;
        };
        bool many;
        auto a = solve("\\begin{system}x^{2}+y^{2}=25\\\\y=x+1\\end{system}", many);
        ok_("system: circle and line", a.size() == 2 && has(a, 3, 4) && has(a, -4, -3));
        ok_("system: one member for each equation", run("\\begin{system}x+y=3\\\\x-y=1\\end{system}").lines.size() == 3);
        a = solve("\\begin{system}x+y=3\\\\x-y=1\\\\x=2\\end{system}", many);
        ok_("system: three equations", a.size() == 1 && has(a, 2, 1));
        ok_("system: no solution", solve("\\begin{system}x+y=1\\\\x+y=2\\end{system}", many).empty() && !many);
        solve("\\begin{system}x+y=1\\\\2x+2y=2\\end{system}", many);
        ok_("system: infinitely many solutions", many);
        a = solve("\\begin{system}x^{2}+y^{2}=1\\\\y=1\\end{system}", many);
        ok_("system: tangent point", a.size() == 1 && std::hypot(a[0][0], a[0][1] - 1) < 1e-4);
        a = solve("\\begin{system}x^{2}+y^{2}=25\\\\y=x+1\\\\x>0\\end{system}", many);
        ok_("system: an inequality filters the solutions", a.size() == 1 && has(a, 3, 4));
        a = solve("\\begin{cases}x+y=3\\\\x-y=1\\end{cases}", many);
        ok_("system: cases without & is the same", a.size() == 1 && has(a, 2, 1));
        ok_("system: inequalities only stay a region", run("\\begin{system}y>0\\\\x>0\\end{system}").lines[0].type == LT::Implicit);
        ok_("system: one row is a usual line", run("\\begin{system}y=x\\end{system}").lines[0].type == LT::Curve);
        ok_("system: a comma line is still an error", run("x+y=3,x-y=1").lines[0].type == LT::Error);
    }
    // a typed slider value is written back exactly, without scientific notation
    {
        bool ok = true;
        for (double v : {0.0, 0.1, -2.5, 3.141592653589793, 1234567.891, 1e-7, -1.5e-12, 1e20, 1.0 / 3, 100.0}) {
            const std::string s = fmtExact(v);
            ParamMap pm;
            Analysis A = analyze({"a=" + s}, false, pm, 100);
            if (s.find('e') != std::string::npos || std::stod(s) != v || !A.lines[0].literal || pm["a"].v.real() != v) { ok = false; printf("     %.17g -> %s\n", v, s.c_str()); }
        }
        ok = ok && fmtExact(0.1) == "0.1" && fmtExact(100.0) == "100" && fmtExact(1e-7) == "0.0000001";
        printf("%s exact slider values\n", ok ? "ok  " : "FAIL"); if (!ok) fails++;
    }
    // systems: exact forms, Gauss, linear programming, solve, complex, differential
    {
        auto ok_ = [&](const char* what, bool ok) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) fails++; };
        auto run = [](std::vector<std::string> d, bool cm = false) { ParamMap pm; return analyze(d, cm, pm, 100); };
        ok_("exact forms", exactForm(3) == "3" && exactForm(-0.75) == "-3/4" && exactForm((1 + std::sqrt(5.0)) / 2) == "(1+√5)/2" &&
                           exactForm(-std::sqrt(2.0)) == "-√2" && exactForm(2 * std::sqrt(3.0)) == "2√3" && exactForm(M_PI).empty());
        auto sys = [&](const std::string& rows) { return run({"\\begin{system}" + rows + "\\end{system}"}).lines[0]; };
        auto has = [](const std::string& s, const char* t) { return s.find(t) != std::string::npos; };
        LineInfo a = sys("x+y=3\\\\x-y=1");
        ok_("linear: one solution with steps", a.system && a.system->linear && a.system->answer == "x = 2, y = 1" && !a.system->steps.empty());
        ok_("linear: fractions stay exact", has(sys("3x+y=1\\\\x-y=0").system->answer, "x = 1/4"));
        ok_("linear: none", has(sys("x+y=1\\\\x+y=2").system->answer, "no solution"));
        ok_("linear: many", has(sys("x+y=1\\\\2x+2y=2").system->answer, "infinitely many") && has(sys("x+y=1\\\\2x+2y=2").system->answer, "x = 1 - y"));
        LineInfo c = sys("x+y+z=6\\\\x-y=-1\\\\z-y=1");
        ok_("linear: three unknowns, no slider for z", c.system && c.system->answer == "x = 1, y = 2, z = 3");
        ok_("nonlinear system is not linear", !sys("x^{2}+y^{2}=1\\\\y=x").system->linear);
        ok_("nonlinear with z is an error", sys("x^{2}+z=1\\\\y=x\\\\z=x").type == LT::Error);
        {
            ParamMap pm;
            Analysis A = analyze({"a=2", "\\begin{system}ax+y=3\\\\x-y=0\\end{system}"}, false, pm, 100);
            ok_("linear: sliders are constants", A.lines[1].system->answer == "x = 1, y = 1" && pm.size() == 1);
        }
        LineInfo lp = sys("x+y\\le 4\\\\x\\le 3\\\\x\\ge 0\\\\y\\ge 0\\\\\\operatorname{maximize}\\left(3x+2y\\right)");
        ok_("linear program: optimum and corners", lp.system && has(lp.system->answer, "maximum 11 at (3, 1)") && lp.system->marks.size() == 4);
        ok_("linear program: unbounded", has(sys("x\\ge 0\\\\y\\ge 0\\\\\\operatorname{maximize}(x+y)").system->answer, "unbounded"));
        ok_("linear program: minimum", has(sys("x\\ge 1\\\\y\\ge 2\\\\\\operatorname{minimize}(x+y)").system->answer, "minimum 3 at (1, 2)"));
        ok_("linear program: empty", has(sys("x\\ge 1\\\\x\\le 0\\\\\\operatorname{maximize}(x)").system->answer, "no point"));
        auto list = [&](std::vector<std::string> d, std::vector<double> want, const char* what) {
            Analysis A = run(d);
            const LineInfo& L = A.lines[d.size() - 1];
            bool ok = L.type == LT::List && L.list.size() == want.size();
            for (size_t i = 0; ok && i < want.size(); ++i) ok = std::abs(L.list[i] - want[i]) < 1e-8;
            if (!ok) printf("     %s %s\n", L.error.c_str(), fmtList(L.list, false).c_str());
            ok_(what, ok);
        };
        list({"\\operatorname{solve}(x^{2}=2,x)"}, {-std::sqrt(2.0), std::sqrt(2.0)}, "solve: polynomial");
        list({"\\operatorname{solve}((x-1)^{2}=0,x)"}, {1}, "solve: double root once");
        list({"\\operatorname{solve}(e^{x}=2,x)"}, {std::log(2.0)}, "solve: other functions");
        list({"L=\\operatorname{solve}(x^{3}=x,x)", "2L"}, {-2, 0, 2}, "solve: the result works in other lines");
        {
            Analysis A = run({"S=\\operatorname{solve}\\left(\\left\\{x^{2}+y^{2}=25,y=x+1\\right\\},\\left\\{x,y\\right\\}\\right)", "S_{x}"});
            const LineInfo& P = A.lines[0];
            ok_("solve: two unknowns give points and the lists S_x, S_y", P.type == LT::Point && P.points.size() == 2 && A.lines[1].list.size() == 2 && std::abs(A.lines[1].list[0] + 4.0) < 1e-8);
        }
        {
            ParamMap pm;
            analyze({"S=\\operatorname{solve}\\left(\\left\\{x+y=3,x-y=1\\right\\},\\left\\{x,y\\right\\}\\right)", "S_{x}+S_{y}"}, false, pm, 100);
            ok_("solve: the lists S_x, S_y get no slider", pm.empty());
        }
        LineInfo z = run({"z^{3}=1"}, true).lines[0];
        ok_("complex: polynomial roots", z.type == LT::System && z.system->roots.size() == 3 && z.system->roots[0].size() == 1);
        LineInfo zw = run({"\\begin{system}z+w=2\\\\zw=2\\end{system}"}, true).lines[0];
        ok_("complex: system for z and w", zw.system && zw.system->roots.size() == 2 && std::abs(std::abs(zw.system->roots[0][0] - zw.system->roots[0][1]) - 2.0) < 1e-6);
        ok_("complex: solve", run({"\\operatorname{solve}(z^{2}+1=0,z)"}, true).lines[0].list.size() == 2);
        {
            ParamMap pm;
            Analysis A = analyze({"z^{2}+a=0"}, true, pm, 100);
            ok_("complex: a root locus for a slider", pm.count("a") && A.lines[0].system->locus.size() > 50);
        }
        LineInfo d = sys("x'=y\\\\y'=-x-y");
        ok_("differential: two nullclines", d.system && d.system->differential && d.edges.size() == 2);
        ok_("differential: equilibrium kinds", equilibriumKind(1, 0, 0, -1) == "saddle" && equilibriumKind(0, 1, -1, -1) == "stable spiral" &&
                                               equilibriumKind(2, 0, 0, 3) == "unstable node" && equilibriumKind(0, 1, -1, 0) == "center");
    }
    // draggable points: moving a point rewrites the numbers or sliders behind it
    {
        auto drag = [&](const char* what, std::vector<std::string> src, size_t line, size_t index, double x, double y, std::vector<std::string> want,
                        std::map<std::string, double> wantParams = {}) {
            ParamMap pm;
            Analysis A = analyze(src, false, pm, 100);
            Drag d = dragPoint(A, src, pm, line, index, x, y, 0.01);
            for (auto& l : d.lines) src[l.first] = l.second;
            bool ok = src == want && d.params.size() == wantParams.size();
            for (auto& q : wantParams) ok = ok && d.params.count(q.first) && std::fabs(d.params[q.first] - q.second) < 0.02;
            printf("%s drag %s\n", ok ? "ok  " : "FAIL", what);
            if (!ok) { fails++; for (auto& l : src) printf("     %s\n", l.c_str()); for (auto& q : d.params) printf("     %s=%g\n", q.first.c_str(), q.second); }
        };
        drag("numbers", {"(1,2)"}, 0, 0, 3.004, -4.996, {"(3,-5)"});
        drag("numbers in \\left( \\right)", {"\\left(-1,\\frac{1}{2}\\right)"}, 0, 0, 0.25, 7, {"\\left(0.25,7\\right)"});
        drag("two constants", {"a=1", "b=2", "(a,b)"}, 2, 0, 3, 4, {"a=3", "b=4", "(a,b)"});
        drag("a point on a graph moves along it", {"a=1", "f(x)=x^{2}", "(a,f(a))"}, 2, 0, 2, 4, {"a=2", "f(x)=x^{2}", "(a,f(a))"});
        drag("automatic sliders", {"(a,b+1)"}, 0, 0, 2, 5, {"(a,b+1)"}, {{"a", 2}, {"b", 4}});
        drag("an angle on a circle", {"a=0.5", "(\\cos a,\\sin a)"}, 1, 0, 0, 2, {"a=1.57", "(\\cos a,\\sin a)"});
        drag("one number, one expression", {"(2,1+1)"}, 0, 0, 5, 9, {"(5,1+1)"});
        drag("an item of a table", {"\\left(\\left[1,2\\right],\\left[3,4\\right]\\right)"}, 0, 1, 7, 8, {"\\left(\\left[1,7\\right],\\left[3,8\\right]\\right)"});
        drag("an item of named lists", {"L=[1,2,3]", "(L,L^{2})"}, 1, 2, 5, 0, {"L=\\left[1,2,5\\right]", "(L,L^{2})"});
        drag("a computed point does not move", {"(1+1,\\pi)"}, 0, 0, 5, 5, {"(1+1,\\pi)"});
    }
    // calculus tools: Taylor, Fourier, slope fields, flows, gradient, level curves
    {
        auto ok_ = [&](const char* what, bool ok) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) fails++; };
        auto run = [](std::vector<std::string> d) { ParamMap pm; return analyze(d, false, pm, 100); };
        {
            Analysis S = run({"g(x)=\\operatorname{taylor}(\\sin x,0,5)", "g(0.5)"});
            ok_("taylor of sin, inside a function", S.lines[1].hasValue && std::fabs(S.lines[1].value.real() - (0.5 - std::pow(0.5, 3) / 6 + std::pow(0.5, 5) / 120)) < 1e-12);
        }
        {
            Analysis A = run({"y=\\operatorname{taylor}(\\ln x,1,3)", "g(x)=e^{x^{2}}", "y=\\operatorname{maclaurin}(g(x),4)", "y=\\operatorname{taylor}(\\frac{\\arctan x}{\\sqrt{1+x}},0,3)"});
            Env e; e.funcs = &A.funcs; e.set("x", 1.5);
            ok_("taylor at 1", A.lines[0].type == LT::Curve && std::abs(eval(*A.lines[0].expr, e) - (0.5 - 0.125 + 0.125 / 3)) < 1e-12);
            ok_("maclaurin of a user function", std::abs(eval(*A.lines[2].expr, e) - (1 + 2.25 + 2.25 * 2.25 / 2)) < 1e-12);
            e.set("x", 0.1);
            const double want = 0.1 - 0.005 + (3.0 / 8 - 1.0 / 3) * 0.001;
            ok_("taylor of a quotient", A.lines[3].type == LT::Curve && std::fabs(eval(*A.lines[3].expr, e).real() - want) < 1e-12);
            ParamMap pm;
            Analysis B = analyze({"y=\\operatorname{taylor}(\\cos x,0,n)"}, false, pm, 100);
            ok_("the order can be a slider", B.lines[0].type == LT::Curve && pm.count("n"));
            ok_("taylor at a singular point is an error", run({"y=\\operatorname{taylor}(\\ln x,0,3)"}).lines[0].type == LT::Error);
            Analysis F = run({"y=\\operatorname{fourier}(x,\\pi,3)"});
            e.set("x", 1.0);
            ok_("fourier series of x", std::fabs(eval(*F.lines[0].expr, e).real() - 2 * (std::sin(1.0) - std::sin(2.0) / 2 + std::sin(3.0) / 3)) < 1e-6);
        }
        {
            Analysis A = run({"g(x,y)=\\operatorname{dirderiv}(x^{2}y,3,4)", "g(1,2)"});
            ok_("directional derivative", A.lines[1].hasValue && std::fabs(A.lines[1].value.real() - (4 * 3 + 1 * 4) / 5.0) < 1e-12);
            Analysis G = run({"\\operatorname{gradient}(x^{2}+y^{2})", "\\operatorname{gradient}(xy,1,2)", "\\operatorname{levels}(x^{2}-y^{2})"});
            ok_("gradient and level lines", G.lines[0].type == LT::Gradient && G.lines[1].type == LT::Gradient && G.lines[1].tuple.size() == 2 && G.lines[2].type == LT::Levels);
            Analysis O = run({"y'=y", "\\begin{system}y'=x+y\\\\y(0)=1\\end{system}", "\\begin{system}x'=y\\\\y'=-x\\\\x(0)=1\\\\y(0)=0\\end{system}"});
            ok_("slope field", O.lines[0].type == LT::Flow && O.lines[0].tuple.empty());
            ok_("initial condition", O.lines[1].type == LT::Flow && O.lines[1].tuple.size() == 2);
            ok_("initial point of a system", O.lines[2].type == LT::System && O.lines[2].system->differential && O.lines[2].tuple.size() == 2);
            auto path = traceFlow([](double, double y, double& u, double& v) { u = 1; v = y; return true; }, 0, 1, 1, 0.01, -1, -1, 1.0, 10);
            double err = 1;
            for (auto& q : path) if (std::fabs(q[0] - 1) < 0.02) err = std::min(err, std::fabs(q[1] - std::exp(q[0])));
            ok_("RK4 follows y' = y", err < 1e-7);
            ok_("level values are round numbers", levelValues(-3.2, 17, 10) == std::vector<double>({-2, 0, 2, 4, 6, 8, 10, 12, 14, 16}));
        }
    }
    // solutions must not depend on the zoom: the same window of different views has the same points
    {
        const char* cases[] = {"x^{2}+y^{2}=25\\\\y=x+1", "y=x^{2}-2\\\\y=x", "y=\\sin x\\\\y=\\frac{x}{10}", "x^{2}+y^{2}=1\\\\y=1",
                               "y=(x-1)(x-1.01)\\\\y=0", "x^{y}=16\\\\y=x", "y=\\sin(5x)\\\\y=0", "(x^{2}+y^{2}-4)(x-1)=0\\\\y=x^{3}"};
        for (const char* rows : cases) {
            ParamMap pm;
            Analysis A = analyze({std::string("\\begin{system}") + rows + "\\end{system}"}, false, pm, 100);
            std::vector<std::array<double, 2>> first;
            std::string detail;
            bool ok = A.lines[0].type == LT::System;
            for (double half : {4.0, 7.3, 30.0, 180.0, 1500.0}) {
                if (!ok) break;
                bool many = false;
                std::vector<std::array<double, 2>> in;
                for (auto& q : solveSystem(A.lines[0].edges, A.lines[0].region, Env{}, -half * 1.6, -half, half * 1.6, half, many))
                    if (std::fabs(q[0]) <= 3.9 && std::fabs(q[1]) <= 3.9) in.push_back(q);
                if (half == 4.0) first = in;
                bool same = !many && in.size() == first.size();
                for (size_t i = 0; same && i < in.size(); ++i) same = std::hypot(in[i][0] - first[i][0], in[i][1] - first[i][1]) < 2e-6;
                if (!same) { ok = false; detail = "half=" + std::to_string(half) + ": " + std::to_string(in.size()) + " points, not " + std::to_string(first.size()) + (many ? " (infinitely many)" : ""); }
            }
            printf("%s zoom-independent %-52s %zu %s\n", ok ? "ok  " : "FAIL", rows, first.size(), detail.c_str());
            if (!ok) fails++;
        }
    }
    // a value with an imaginary part is not real: it must not give roots (x^y with x < 0 once did)
    {
        auto solve = [](std::vector<std::string> d, bool& many) {
            ParamMap pm;
            Analysis A = analyze(d, false, pm, 100);
            Env env;
            for (auto& kv : pm) env.set(kv.first, kv.second.v);
            return solveSystem(A.lines[d.size() - 1].edges, A.lines[d.size() - 1].region, env, -20, -10, 20, 18, many);
        };
        auto expect = [&](const char* what, std::vector<std::string> d, std::vector<std::array<double, 2>> want) {
            bool many = false;
            auto got = solve(d, many);
            bool ok = !many && got.size() == want.size();
            for (size_t i = 0; ok && i < got.size(); ++i) ok = std::hypot(got[i][0] - want[i][0], got[i][1] - want[i][1]) < 1e-4;
            printf("%s real roots only: %s\n", ok ? "ok  " : "FAIL", what);
            if (!ok) { fails++; for (auto& q : got) printf("     (%g, %g)\n", q[0], q[1]); if (many) printf("     infinitely many\n"); }
        };
        expect("x^y = 49, x + y = 7", {"E=49", "S=7", "\\begin{system}x^{y}=E\\\\x+y=S\\end{system}"}, {{2.28138, 4.71862}, {4.35481, 2.64519}});
        expect("a square root has no points at x < 0", {"\\begin{system}y=\\sqrt{x}\\\\y=0x\\end{system}"}, {{0, 0}});
        expect("a root at the edge of the domain", {"\\begin{system}y=\\sqrt{x}\\\\x+y=0\\end{system}"}, {{0, 0}});
        expect("a logarithm and a line", {"\\begin{system}y=\\ln x\\\\y=0x\\end{system}"}, {{1, 0}});
        {
            ParamMap pm;
            Analysis A = analyze({"x^{y}>-100,x<0"}, false, pm, 100);
            Env e;
            e.set("x", -5.5); e.set("y", 12.1);
            const bool ok = !evalCondition(*A.lines[0].region, e);
            printf("%s a condition with a complex value is false\n", ok ? "ok  " : "FAIL");
            if (!ok) fails++;
        }
    }
    // vector calculus symbols and key points of graphs
    {
        const double pi = std::acos(-1.0);
        check("\\iint_{x^{2}+y^{2}<1}1\\,dA", false, pi, 0, 1e-5);
        check("\\iint_{x^{2}+y^{2}\\le 1}x^{2}\\,dx\\,dy", false, pi / 4, 0, 1e-5);
        check("\\iint_{x>0,y>0,x+y<1}1\\,dA+1", false, 1.5, 0, 1e-5);
        check("\\iint_{1<x^{2}+y^{2}<4}1\\,dA", false, 3 * pi, 0, 1e-5);
        check("\\iiint_{x^{2}+y^{2}+z^{2}<1}1\\,dV", false, 4 * pi / 3, 0, 1e-3);
        check("\\iiint_{0<x<1,0<y<2,0<z<3}xyz\\,dV", false, 0.5 * 2 * 4.5, 0, 1e-3);
        check("\\iiint_{x>0,y>0,z>0,x+y+z<1}1\\,dV", false, 1.0 / 6, 0, 1e-3);
        check("\\oint_{|z|=1}\\frac{1}{z}\\,dz", true, 0, 2 * pi, 1e-9);
        check("\\oint_{|z-2|=1}\\frac{1}{z}\\,dz", true, 0, 0, 1e-9);
        check("\\oint_{|z|=2}1\\,ds", false, 4 * pi, 0, 1e-9);
        check("\\oint_{(\\cos t,\\sin t)}(-y,x)\\,dr", false, 2 * pi, 0, 1e-9);
        check("\\nabla\\cdot(a^{2},a)+\\nabla\\times(a,a)", false, 0, 0, 1e-9, 100, {{"a", 3}});
        auto ok_ = [&](const char* what, bool ok) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) fails++; };
        auto run = [](std::vector<std::string> d) { ParamMap pm; return analyze(d, false, pm, 100); };
        {
            Analysis A = run({"f(x,y)=x^{2}y", "g(x,y)=\\nabla^{2}f(x,y)", "g(1,5)", "h(x,y)=\\nabla\\cdot(x^{2},xy)", "h(2,7)", "k(x,y)=\\nabla\\times(-y,x)", "k(1,1)"});
            auto v = [&](int i) { return A.lines[i].hasValue ? A.lines[i].value.real() : std::nan(""); };
            ok_("laplacian, divergence and curl", std::fabs(v(2) - 10) < 1e-9 && std::fabs(v(4) - 6) < 1e-9 && std::fabs(v(6) - 2) < 1e-9);
            Analysis G = run({"f(x,y)=x^{2}+y^{2}", "\\nabla f", "\\nabla(xy)"});
            ok_("nabla f draws a gradient", G.lines[1].type == LT::Gradient && G.lines[2].type == LT::Gradient);
        }
        ok_("an unbounded region is an error", !run({"\\iint_{x>0}1\\,dA"}).lines[0].hasValue);
        ok_("an open path is an error", !run({"\\oint_{(t,t)}1\\,ds"}).lines[0].hasValue);
        {
            auto f = [](double x) { return x * x * x - 3 * x; };
            auto d1 = [](double x) { return 3 * x * x - 3; };
            auto d2 = [](double x) { return 6 * x; };
            auto has = [](const std::vector<GraphPoint>& v, const char* kind, double x) {
                for (auto& p : v) if (std::string(p.kind) == kind && std::fabs(p.x - x) < 1e-7) return true;
                return false;
            };
            auto a = keyPoints(f, d1, d2, -5, 5), b = keyPoints(f, d1, d2, -300, 300);
            ok_("zeros, extrema and inflection", a.size() == 6 && has(a, "zero", -std::sqrt(3.0)) && has(a, "zero", 0) && has(a, "max", -1) && has(a, "min", 1) && has(a, "inflection", 0));
            ok_("key points do not depend on the zoom", b.size() == a.size());
            auto pole = keyPoints([](double x) { return 1 / x; }, [](double x) { return -1 / (x * x); }, nullptr, -5, 5);
            ok_("a pole is not a zero", pole.empty());
            auto touch = keyPoints([](double x) { return (x - 1) * (x - 1); }, [](double x) { return 2 * (x - 1); }, nullptr, -5, 5);
            ok_("a touching zero", has(touch, "zero", 1) && has(touch, "min", 1));
        }
    }
    // root, argmin, argmax on an interval; poles of Gamma
    {
        check("\\operatorname{root}(x^{2}-2,0,2)", false, std::sqrt(2.0), 0, 1e-12);
        check("\\operatorname{root}((x-1)^{2},0,3)", false, 1, 0, 1e-6);
        check("\\operatorname{root}(\\sin x,1,10)", false, std::acos(-1.0), 0, 1e-12);
        check("\\operatorname{argmin}((x-3)^{2}+1,0,10)", false, 3, 0, 1e-6);
        check("\\operatorname{argmax}(\\sin x,0,3)", false, std::acos(-1.0) / 2, 0, 1e-6);
        check("\\operatorname{argmin}(x,2,5)", false, 2, 0, 1e-9);
        check("\\operatorname{root}(x^{2}-a,0,9)+1", false, 3, 0, 1e-9, 100, {{"a", 4}});
        ParamMap pm;
        Analysis A = analyze({"\\operatorname{root}(\\frac{1}{x},-1,1)", "\\operatorname{root}(x^{2}+1,-1,1)", "\\operatorname{argmin}(x,0,\\infty)",
                              "f(x)=x^{2}-9", "\\operatorname{root}(f(x),0,10)", "y=x+\\operatorname{argmin}((x-a)^{2},0,1)"}, false, pm, 100);
        bool ok = std::isnan(A.lines[0].value.real()) && std::isnan(A.lines[1].value.real()) && !A.lines[2].hasValue &&
                  std::fabs(A.lines[4].value.real() - 3) < 1e-9 && A.lines[5].type == LT::Curve && pm.size() == 1 && pm.count("a");
        printf("%s root: a pole is not a root; x is bound; infinite limits are an error\n", ok ? "ok  " : "FAIL");
        if (!ok) fails++;
        Analysis G = analyze({"\\Gamma(-2)", "(-1)!", "\\Gamma(0)", "\\Gamma(-1.5)"}, false, pm, 100);
        bool ok2 = std::isnan(G.lines[0].value.real()) && std::isnan(G.lines[1].value.real()) && std::isnan(G.lines[2].value.real()) &&
                   std::fabs(G.lines[3].value.real() - 2.3632718012073548) < 1e-9;
        printf("%s Gamma is undefined at its poles\n", ok2 ? "ok  " : "FAIL");
        if (!ok2) fails++;
    }
    // asymptotes and curvature
    {
        auto find = [](const std::vector<Asymptote>& v, bool vertical, double m, double b) {
            for (auto& a : v)
                if (a.vertical == vertical && std::fabs(a.m - m) < 1e-3 && std::fabs(a.b - b) < 1e-3) return true;
            return false;
        };
        auto run = [](double (*f)(double)) { return asymptotes(f, -5, 5); };
        auto a = run([](double x) { return 1 / (x - 1); });
        auto b = run([](double x) { return (x * x + 1) / x; });
        auto c = run([](double x) { return std::log(x); });
        auto d = run([](double x) { return std::atan(x); });
        const double h = std::acos(-1.0) / 2;
        bool ok = a.size() == 2 && find(a, true, 0, 1) && find(a, false, 0, 0) && b.size() == 2 && find(b, true, 0, 0) && find(b, false, 1, 0) &&
                  c.size() == 1 && find(c, true, 0, 0) && d.size() == 2 && find(d, false, 0, h) && find(d, false, 0, -h);
        printf("%s asymptotes: vertical, horizontal, slant (%zu %zu %zu %zu)\n", ok ? "ok  " : "FAIL", a.size(), b.size(), c.size(), d.size());
        if (!ok) fails++;
        auto t = run([](double x) { return std::tan(x); });
        auto none = [&](double (*f)(double)) { return run(f).empty(); };
        bool ok2 = t.size() == 4 && find(t, true, 0, h) && find(t, true, 0, -3 * h) && none([](double x) { return 2 * x + 1; }) &&
                   none([](double x) { return x * x; }) && none([](double x) { return std::sqrt(x); }) && none([](double x) { return std::sin(x); }) &&
                   none([](double x) { return (x * x - 1) / (x - 1); }) && run([](double x) { return 1 / (1 + 1000 * x * x); }).size() == 1;
        printf("%s asymptotes: tan has four in view; lines, holes and sharp peaks have no vertical one (%zu)\n", ok2 ? "ok  " : "FAIL", t.size());
        if (!ok2) fails++;
        const double k = curvature([](double x) { return x * x; }, 0), k1 = curvature([](double x) { return std::sqrt(1 - x * x); }, 0.5);
        bool ok3 = std::fabs(k - 2) < 1e-4 && std::fabs(k1 + 1) < 1e-4;
        printf("%s curvature: %g %g\n", ok3 ? "ok  " : "FAIL", k, k1);
        if (!ok3) fails++;
    }
    // ---- special functions ------------------------------------------------------------------------------------------
    {
        const double pi = std::acos(-1.0);
        check("\\operatorname{erf}(1)", false, 0.842700792949715, 0, 1e-12);
        check("\\operatorname{erfc}(3)\\cdot 100000", false, 2.209049699858544, 0, 1e-10);
        check("\\operatorname{erf}(i)", true, 0, 1.650425758797543, 1e-12);
        check("\\operatorname{erf}(2+3i)", true, -20.82946142761456, 8.687318271470163, 1e-9);
        check("\\operatorname{erf}(-5)", false, -1, 0, 1e-11);
        check("\\operatorname{digamma}(1)", false, -0.5772156649015329, 0, 1e-12);
        check("\\operatorname{digamma}(0.5)", false, -1.963510026021423, 0, 1e-12);
        check("\\operatorname{Beta}(2,3)", false, 1.0 / 12, 0, 1e-12);
        check("\\operatorname{Beta}(0.5,0.5)", false, pi, 0, 1e-12);
        check("\\operatorname{besselj}(0,1)", false, 0.7651976865579666, 0, 1e-12);
        check("\\operatorname{besselj}(-1,1)", false, -0.4400505857449335, 0, 1e-12);
        check("\\operatorname{bessely}(0,1)", false, 0.08825696421567698, 0, 1e-12);
        check("\\operatorname{besseli}(0,1)", false, 1.266065877752008, 0, 1e-12);
        check("\\operatorname{besselj}(0,i)", true, 1.266065877752008, 0, 1e-12);
        check("\\operatorname{polylog}(2,0.5)", false, 0.5822405264650125, 0, 1e-12);
        check("\\operatorname{polylog}(2,1)", false, pi * pi / 6, 0, 1e-9);
        check("\\operatorname{polylog}(2,-1)", false, -pi * pi / 12, 0, 1e-9);
        check("\\operatorname{polylog}(2,2)", true, pi * pi / 4, -pi * std::log(2.0), 1e-9);
        check("\\operatorname{polylog}(3,0.5)", false, 0.5372131936080402, 0, 1e-10);
        check("\\operatorname{polylog}(1,0.9)", false, -std::log(0.1), 0, 1e-10);
        check("\\operatorname{polylog}(0.5,-1)", false, -0.604898643421630, 0, 1e-9);
        check("\\operatorname{lambertw}(1)", false, 0.5671432904097838, 0, 1e-12);
        check("\\operatorname{lambertw}(e)", false, 1, 0, 1e-12);
        check("\\operatorname{lambertwm}(-0.1)", false, -3.577152063957297, 0, 1e-12);
        check("\\operatorname{elliptick}(0.5)", false, 1.854074677301372, 0, 1e-12);
        check("\\operatorname{elliptice}(0.5)", false, 1.350643881047675, 0, 1e-12);
        check("\\operatorname{ellipticf}(\\frac{\\pi}{2},0.5)", false, 1.854074677301372, 0, 1e-12);
        check("\\operatorname{ellipticeinc}(\\frac{\\pi}{2},0.5)", false, 1.350643881047675, 0, 1e-12);
        check("\\operatorname{ellipticf}(4,0)", false, 4, 0, 1e-12);
        check("\\frac{d}{da}\\operatorname{erf}(a)", false, 0.4151074974205947, 0, 1e-12, 100, {{"a", 1}});
        check("\\frac{d}{da}\\operatorname{lambertw}(a)", false, 0.3618962566348892, 0, 1e-12, 100, {{"a", 1}});
        check("\\frac{d}{da}\\operatorname{besselj}(0,a)", false, -0.4400505857449335, 0, 1e-12, 100, {{"a", 1}});
    }
    auto ok_ = [&](const char* what, bool ok) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) fails++; };
    {   // CPU-only functions draw as graphs; the GPU line types say why they cannot
        ParamMap pm;
        Analysis A = analyze({"y=\\operatorname{erf}(x)", "x^{2}+\\operatorname{erf}(y)=1", "f(x)=\\operatorname{lambertw}(x)", "f(x)=y"}, false, pm, 100);
        ok_("new functions: graphs work, implicit curves report an error", A.lines[0].type == LT::Curve && A.lines[1].type == LT::Error && A.lines[3].type == LT::Error);
        Analysis C = analyze({"\\operatorname{erf}(z)"}, true, pm, 100);
        ok_("new functions: a complex picture reports an error", C.lines[0].type == LT::Error);
    }
    // ---- number formats ---------------------------------------------------------------------------------------------
    {
        auto text = [&](std::vector<std::string> d, NumFormat f) {
            ParamMap pm;
            Analysis A = analyze(d, false, pm, 100);
            Env env;
            env.funcs = &A.funcs;
            for (auto& kv : pm) env.set(kv.first, kv.second.v);
            const LineInfo& L = A.lines.back();
            Formatted r = formatValue(A, L.expr, L.value, f, false, env);
            return r.ok ? r.text + (r.exact ? "" : " ~") : std::string("-");
        };
        auto is = [&](std::vector<std::string> d, NumFormat f, const std::string& want) {
            const std::string got = text(d, f);
            printf("%s format %-45s %s\n", got == want ? "ok  " : "FAIL", d.back().c_str(), got.c_str());
            if (got != want) fails++;
        };
        is({"\\frac{1}{3}+\\frac{1}{6}"}, NumFormat::Fraction, "1/2");
        is({"0.1+0.2"}, NumFormat::Fraction, "3/10");
        is({"a=\\frac{1}{7}", "7a+a"}, NumFormat::Fraction, "8/7");
        is({"\\sum_{n=1}^{10}\\frac{1}{n}"}, NumFormat::Fraction, "7381/2520");
        is({"\\sqrt{2}"}, NumFormat::Fraction, "\xe2\x88\x9a" "2 ~");
        is({"\\pi"}, NumFormat::Fraction, "-");
        is({"123456"}, NumFormat::Scientific, "1.23456 \xc3\x97 10^5");
        is({"-0.00001"}, NumFormat::Scientific, "-1 \xc3\x97 10^-5");
        is({"\\frac{1}{3}"}, NumFormat::Digits32, "0.33333333333333333333333333333333");
        is({"0.1+0.2"}, NumFormat::Digits32, "0.3");
        is({"\\pi"}, NumFormat::Digits32, "3.1415926535897932384626433832795");
        is({"\\sqrt{2}"}, NumFormat::Digits32, "1.4142135623730950488016887242097");
        is({"30!"}, NumFormat::Digits32, "2.6525285981219105863630848000000 \xc3\x97 10^32");
        is({"f(x)=x^{2}+1", "f(\\frac{1}{3})"}, NumFormat::Digits32, "1.1111111111111111111111111111111");
        is({"\\sin 1"}, NumFormat::Digits32, "-");
    }
    // ---- trace of parametric, polar and implicit curves ------------------------------------------------------------
    {
        const double pi = std::acos(-1.0);
        auto circle = [](double t, double& x, double& y) { x = 2 * std::cos(t); y = 2 * std::sin(t); return true; };
        TracePoint p = traceParametric(circle, 0, 2 * pi, 1.5, 1.5);
        ok_("trace parametric: nearest point, slope, curvature", p.ok && std::fabs(p.x - std::sqrt(2.0)) < 1e-6 && std::fabs(p.u - pi / 4) < 1e-6 &&
                                                                     std::fabs(p.slope + 1) < 1e-4 && std::fabs(p.curvature - 0.5) < 1e-3);
        TracePoint q = traceImplicit([](double x, double y) { return x * x + y * y - 4; }, 1.5, 1.5);
        ok_("trace implicit: nearest point, slope, curvature", q.ok && std::fabs(q.x - std::sqrt(2.0)) < 1e-6 && std::fabs(q.y - std::sqrt(2.0)) < 1e-6 &&
                                                                   std::fabs(q.slope + 1) < 1e-4 && std::fabs(q.curvature - 0.5) < 1e-3);
        ok_("trace implicit: no curve", !traceImplicit([](double x, double y) { return x * x + y * y + 1; }, 1, 1).ok);
    }
    // ---- series tools -------------------------------------------------------------------------------------------------
    {
        auto run = [](const char* line, double x = 0.5) {
            ParamMap pm;
            Analysis A = analyze({line}, false, pm, 200);
            Env env;
            env.funcs = &A.funcs;
            env.set("x", x);
            NodeP s = findSeries(A.lines[0].expr);
            return s ? analyzeSeries(*s, env, 20) : SeriesReport{};
        };
        SeriesReport g = run("\\sum_{n=0}^{\\infty}\\frac{1}{2^{n}}");
        ok_("series: geometric", g.ok && g.partial.size() == 20 && std::abs(g.partial[2] - 1.75) < 1e-12 && std::fabs(g.ratio - 0.5) < 1e-6 &&
                                     std::fabs(g.root - 0.5) < 1e-6 && g.verdict == "converges absolutely" && !g.power);
        SeriesReport h = run("\\sum_{n=1}^{\\infty}\\frac{1}{n}");
        ok_("series: harmonic is inconclusive", h.ok && std::fabs(h.ratio - 1) < 1e-4 && h.verdict == "inconclusive");
        SeriesReport d = run("\\sum_{n=1}^{\\infty}\\frac{2^{n}}{n^{3}}");
        ok_("series: divergent", d.ok && std::fabs(d.ratio - 2) < 1e-3 && d.verdict == "diverges");
        SeriesReport e = run("\\sum_{n=0}^{\\infty}\\frac{x^{n}}{n!}");
        ok_("radius: exponential", e.power && std::isinf(e.radius) && e.center == 0);
        SeriesReport s = run("\\sum_{n=0}^{\\infty}\\frac{(-1)^{n}x^{2n+1}}{(2n+1)!}");
        ok_("radius: sine", s.power && std::isinf(s.radius));
        SeriesReport l = run("\\sum_{n=1}^{\\infty}\\frac{(x-2)^{n}}{n3^{n}}");
        ok_("radius: shifted center", l.power && std::fabs(l.center - 2) < 1e-9 && std::fabs(l.radius - 3) < 1e-3);
        SeriesReport o = run("\\sum_{n=0}^{\\infty}4^{n}x^{2n}");
        ok_("radius: even powers", o.power && std::fabs(o.radius - 0.5) < 1e-6);
        SeriesReport z = run("\\sum_{n=0}^{\\infty}n!x^{n}");
        ok_("radius: zero", z.power && z.radius == 0);
        SeriesReport f = run("\\sum_{n=1}^{\\infty}\\frac{\\sin(nx)}{n}");
        ok_("series: not a power series, no false verdict", f.ok && !f.power && f.verdict == "inconclusive");
    }
    // zeros, poles, residues, winding numbers
    {
        auto ok_ = [&](const char* what, bool ok) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) fails++; };
        const double pi = std::acos(-1.0);
        auto has = [](const std::vector<Singularity>& v, cd at, int order) {
            for (auto& q : v)
                if (std::abs(q.at - at) < 1e-11 && q.order == order) return true;
            return false;
        };
        bool all = false;
        auto find = [&](const ComplexFn& f) { return findZerosPoles(f, -4, -3, 4, 3, 120, 90, 5.0, all); };
        const cd I(0, 1);
        auto a = find([&](cd z) { return (z * z - 1.0) / (z * z + I); });
        const double h = std::sqrt(0.5);
        ok_("two zeros and two poles of (z^2-1)/(z^2+i)", all && a.size() == 4 && has(a, 1, 1) && has(a, -1, 1) && has(a, cd(h, -h), -1) && has(a, cd(-h, h), -1));
        auto b = find([](cd z) { return std::pow(z - 0.5, 3) / ((z + 1.0) * (z + 1.0)); });
        ok_("multiplicity: a triple zero and a double pole", b.size() == 2 && has(b, 0.5, 3) && has(b, -1, -2));
        auto c = find([](cd z) { return std::sin(z); });
        ok_("sin z has three zeros in view", c.size() == 3 && has(c, 0, 1) && has(c, pi, 1) && has(c, -pi, 1));
        ok_("no false points for exp z, sqrt z or an essential singularity",
            find([](cd z) { return std::exp(z); }).empty() && find([](cd z) { return std::sqrt(z); }).empty() && find([](cd z) { return std::exp(1.0 / z); }).empty());
        cd r;
        ok_("residue of a simple pole", residueAt([](cd z) { return 1.0 / (z * z + 1.0); }, I, r) && std::abs(r - cd(0, -0.5)) < 1e-10);
        ok_("residue of a pole of order 3", residueAt([](cd z) { return std::exp(z) / (z * z * z); }, 0, r) && std::abs(r - 0.5) < 1e-9);
        int n = 0;
        auto circle = [](double t) { return cd(2 * std::cos(t), 2 * std::sin(t)); };
        ok_("winding number", windingNumber([](cd z) { return z * z * (z - 1.0) / (z - 5.0); }, circle, n) && n == 3 &&
                                  !windingNumber([](cd z) { return z - 2.0; }, circle, n));
        check("\\operatorname{residue}\\left(\\frac{1}{z^{2}+1},i\\right)", true, 0, -0.5, 1e-10);
        check("\\operatorname{residue}\\left(\\frac{e^{z}}{z^{a}},0\\right)", true, 0.5, 0, 1e-9, 100, {{"a", 3}});
        {
            ParamMap pm;
            Analysis A = analyze({"\\oint_{|z|=2}\\frac{1}{z^{2}+1}\\,dz", "\\operatorname{residue}\\left(\\frac1z,0\\right)"}, true, pm, 100);
            Env env;
            env.complexMode = true;
            env.funcs = &A.funcs;
            const NodeP path = findPath(A.lines[0].expr);
            ok_("a contour integral gives its path", path && std::abs(pathPoint(*path, env, pi / 2) - cd(0, 2)) < 1e-12 && !findPath(A.lines[1].expr) && pm.empty());
            ok_("a residue opens in Complex mode", graphfile::needsComplexMode({"\\operatorname{residue}\\left(\\frac{1}{w},0\\right)"}));
        }
    }
    // graph files
    {
        namespace fs = std::filesystem;
        using graphfile::Graph;
        auto ok_ = [&](const char* what, bool ok) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) fails++; };
        Graph g;
        g.mode = 1;
        g.hasSettings = g.hasView = true;
        g.settings.grid = false; g.settings.maxTerms = 77;
        g.view = {-0.743643887037151, 1.5e-18, 0.13182590420533, -2e-19, 1e-20};
        g.parameters["a"] = {2.5, -3, 7, 1.5, 1};
        graphfile::Line l;
        l.latex = "y=a\\sin x"; l.hasColor = true; l.color = {0.78f, 0.27f, 0.25f}; l.width = 4; l.visible = false; l.keyPoints = true;
        l.zerosPoles = true; l.contour = false; l.point = true; l.pointValue = 1.25; l.pointMode = 2; l.series = true; l.seriesTerms = 50; l.tmax = 12.5; l.autoRange = false; l.numberFormat = 3;
        g.lines = {l, graphfile::Line{}, graphfile::Line{}};
        g.lines[2].latex = "x=1";
        const std::string text = graphfile::toJson(g);
        Graph h;
        std::string err;
        const bool read = graphfile::fromJson(text, h, err);
        ok_("graph: the form is [ {mode, graph_settings, parameters, \"1\", \"2\"} ]",
            text.rfind("[\n{\n  \"mode\": \"complex\",\n  \"graph_settings\": {", 0) == 0 && text.find("\"parameters\": {\n    \"a\": {\"value\": 2.5, \"range\": {\"min\": -3, \"max\": 7}, \"mode\": \"pingpong\", \"time\": 1.5}") != std::string::npos &&
                text.find("\"1\": {\n    \"latex\": \"y=a\\\\sin x\",\n    \"color\": [0.78, 0.27, 0.25],\n    \"width\": 4,") != std::string::npos && text.find("\"3\"") == std::string::npos);
        ok_("graph: text and back", read && graphfile::toJson(h) == text && h.mode == 1 && h.lines.size() == 2 && h.view.xLow == 1.5e-18 && h.view.span == 1e-20 &&
                                        h.parameters["a"].max == 7 && h.lines[0].color[0] == 0.78f && !h.lines[0].visible && h.lines[0].pointMode == 2 && h.lines[0].zerosPoles && !h.lines[0].contour);
        ok_("graph: lines follow their numbers, not the file order",
            graphfile::fromJson("[{\"10\":{\"latex\":\"c\"},\"2\":{\"latex\":\"b\"},\"1\":{\"latex\":\"a\"},\"note\":{}}]", h, err) && h.lines.size() == 3 &&
                h.lines[0].latex == "a" && h.lines[2].latex == "c" && h.mode == -1 && !h.hasSettings && !h.hasView && !h.lines[0].hasColor);
        ok_("graph: the old array of strings loads", graphfile::fromJson("[\"a=2\", \"y=a\\\\sin x\"]", h, err) && h.lines.size() == 2 && h.mode == -1 && h.lines[1].latex == "y=a\\sin x");
        ok_("graph: wrong types keep the default, numbers have limits",
            graphfile::fromJson("[{\"mode\": 7, \"1\": {\"latex\": \"x\", \"width\": 999, \"visible\": \"no\", \"color\": [2, -1], \"fit\": -3}, "
                                "\"parameters\": {\"b\": {\"value\": 5, \"range\": {\"min\": 9, \"max\": 1}}}}]", h, err) &&
                h.mode == -1 && h.lines[0].width == 8 && h.lines[0].visible && !h.lines[0].hasColor && h.lines[0].fit == 0 &&
                h.parameters["b"].min < h.parameters["b"].max);
        bool rejected = true;
        for (const char* bad : {"", "{}", "[1]", "[\"a\",]", "[\"a\"", "[\"a\"] x", "[\"\\sin x\"]", "[\"\\frac{1}{2}\"]", "[{\"1\": {}}]", "[{\"1\": 3}]",
                                "[{\"1\": {\"latex\": \"\\theta\"}}]", "[{}, {}]", "[{}, \"a\"]"}) {
            Graph keep;
            keep.mode = 0;
            std::string why;
            const bool good = !graphfile::fromJson(bad, keep, why) && !why.empty() && keep.mode == 0 && keep.lines.empty();
            if (!good) printf("     accepted: %s\n", bad);
            rejected = rejected && good;
        }
        ok_("graph: a bad file is rejected with a reason", rejected);
        Graph many;
        many.lines.assign(501, l);
        ok_("graph: at most 500 lines", !graphfile::fromJson(graphfile::toJson(many), h, err));
        for (const Example& e : examples())
            if (graphfile::needsComplexMode(e.lines) != e.complexMode) { printf("FAIL mode of the example %s\n", e.name.c_str()); fails++; }
        const fs::path dir = fs::temp_directory_path() / "graphcalc-graph-test";
        std::error_code ec;
        fs::remove_all(dir, ec);
        const fs::path file = dir / "new" / "g.json";
        ok_("graph: save makes the folder and load reads it", graphfile::save(file, g, err) && graphfile::load(file, h, err) && graphfile::toJson(h) == text);
        ok_("graph: a missing file and a folder give an error", !graphfile::load(dir / "none.json", h, err) && !graphfile::load(dir, h, err));
        ok_("graph: extension", graphfile::withExtension("a") == fs::path("a.json") && graphfile::withExtension("a.txt") == fs::path("a.txt"));
        fs::remove_all(dir, ec);
    }
    // settings file
    {
        namespace fs = std::filesystem;
        using settings::Settings;
        auto ok_ = [&](const char* what, bool ok) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) fails++; };
        Settings a;
        a.dark = true; a.scale = 1.3f; a.panelWidth = 512.5f; a.complexMode = false; a.maxTerms = 12345; a.windowWidth = 1000; a.grid = false;
        Settings b;
        ok_("settings: text and back", settings::fromJson(settings::toJson(a), b) && a == b && a != Settings{});
        Settings c;
        ok_("settings: unknown and nested keys are ignored", settings::fromJson("{\"new\": {\"x\": [1, \"}\"]}, \"dark\": true}", c) && c.dark);
        Settings d;
        ok_("settings: wrong types keep the default, numbers have limits",
            settings::fromJson("{\"dark\": 1, \"scale\": 99, \"panelWidth\": \"wide\", \"maxTerms\": -5, \"windowWidth\": 1e300, \"zoomSmoothing\": 1e999}", d) &&
                !d.dark && d.scale == 2.0f && d.panelWidth == 430.0f && d.maxTerms == 10 && d.windowWidth == 16384 && d.zoomSmoothing == 10.0f);
        bool rejected = true;
        for (const char* bad : {"", "not json", "{\"dark\": tru", "{\"dark\": true", "[1]", "{\"dark\": true} x"}) {
            Settings e;
            rejected = rejected && !settings::fromJson(bad, e) && e == Settings{};
        }
        ok_("settings: a damaged file gives the defaults", rejected);
        const fs::path dir = fs::temp_directory_path() / "graphcalc-settings-test", file = dir / "sub" / "settings.json";
        std::error_code ec;
        fs::remove_all(dir, ec);
        ok_("settings: no file gives the defaults", settings::load(file) == Settings{});
        ok_("settings: save makes the folder and load reads it", settings::save(file, a) && settings::load(file) == a);
        b.dark = false;
        ok_("settings: save replaces the old file and leaves no temporary file",
            settings::save(file, b) && settings::load(file) == b && std::distance(fs::directory_iterator(dir / "sub"), fs::directory_iterator{}) == 1);
        std::ofstream(dir / "plain") << "x";
        ok_("settings: a folder that cannot be made is not a crash", !settings::save(dir / "plain" / "settings.json", a));
        fs::remove_all(dir, ec);
    }
    // user interface rules
    {
        auto ok_ = [&](const char* what, bool ok) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) fails++; };
        ok_("search: all words, any case", uilogic::matches("INT double", "double integral") && uilogic::matches("", "x") &&
                                              !uilogic::matches("triple", "double integral"));
        ok_("scale limits", uilogic::clampScale(0.1f) == uilogic::MIN_SCALE && uilogic::clampScale(9) == uilogic::MAX_SCALE && uilogic::clampScale(1.25f) == 1.25f);
        ok_("panel limits", uilogic::clampPanel(10, 1440) == 300 && uilogic::clampPanel(5000, 1000) == 700 && uilogic::clampPanel(500, 200) == 300);
        for (const Snippet& s : SNIPPETS) {
            bool good = true;
            try { Context ctx; parseLine(s.latex, ctx); } catch (const std::exception&) { good = false; }
            if (!good) { printf("FAIL snippet %s\n", s.name); fails++; }
        }
    }
    // classification
    {
        std::vector<std::string> src={"y=\\sin(ax)","x^2+y^2=r^2","y\\le x","a=2","(\\cos t,\\sin t)","(1,2)","q=a+1","3+4","\\sin x","f(x)=x","", "2+"}; ParamMap pm;
        Analysis A=analyze(src,false,pm,1000);
        const char* names[]={"Empty","Error","Value","Const","FuncDef","Curve","Implicit","Field","Parametric","Point","Polar","List","Family","System","Flow","Gradient","Levels"};
        for(size_t i=0;i<src.size();++i) printf("   [%-14s] -> %s %s\n", src[i].c_str(), names[(int)A.lines[i].type], A.lines[i].error.c_str());
        printf("   params:"); for(auto&kv:pm) printf(" %s=%g%s", kv.first.c_str(), kv.second.v.real(), kv.second.autoCreated?"(auto)":""); printf("\n");
    }
    printf("\n%d failure(s)\n", fails);
    return fails?1:0;
}
