// Built-in examples. Fractals are just complex-mode expressions built from the iteration operators.
#pragma once
#include <string>
#include <vector>

struct Example {
    std::string group, name;
    bool complexMode;
    std::vector<std::string> lines;
    double cx, cy, span;
};

inline const std::vector<Example>& examples() {
    static const std::vector<Example> ex = {
        // ----------------------------------------------------------------- complex: fractals
        {"Fractals", "Mandelbrot set", true, {"\\operatorname{esc}_{w=0}^{200}\\left(w^2+z\\right)"}, -0.5, 0, 2.8},
        {"Fractals", "Julia set (c = a + bi)", true,
         {"a=-0.8", "b=0.156", "c=a+bi", "\\operatorname{esc}_{w=z}^{200}\\left(w^2+c\\right)"}, 0, 0, 3.0},
        {"Fractals", "Burning Ship", true,
         {"\\operatorname{esc}_{w=0}^{200}\\left(\\left(|\\operatorname{Re}(w)|+i|\\operatorname{Im}(w)|\\right)^2+z\\right)"},
         -0.4, -0.5, 3.2},
        {"Fractals", "Tricorn", true, {"\\operatorname{esc}_{w=0}^{200}\\left(\\overline{w}^2+z\\right)"}, -0.3, 0, 3.0},
        {"Fractals", "Multibrot (cubic)", true, {"\\operatorname{esc}_{w=0}^{200}\\left(w^3+z\\right)"}, 0, 0, 3.0},
        {"Fractals", "Newton fractal  z^3 - 1", true,
         {"\\operatorname{iter}_{w=z}^{30}\\left(w-\\frac{w^3-1}{3w^2}\\right)"}, 0, 0, 3.0},
        {"Fractals", "Deep-zoom Mandelbrot (try zooming!)", true, {"\\operatorname{esc}_{w=0}^{400}\\left(w^2+z\\right)"},
         -0.743643887037151, 0.13182590420533, 1e-5},
        // ----------------------------------------------------------------- complex: functions
        {"Complex functions", "Poles and zeros", true, {"\\frac{z^2-1}{z^2+i}"}, 0, 0, 5},
        {"Complex functions", "sin z", true, {"\\sin z"}, 0, 0, 10},
        {"Complex functions", "Gamma function", true, {"\\Gamma(z)"}, 0, 0, 10},
        {"Complex functions", "Riemann zeta  (zeros on Re = 1/2)", true, {"\\zeta(z)"}, 1, 10, 40},
        {"Complex functions", "Infinite product  sin(pi z)/(pi z)", true,
         {"\\prod_{n=1}^{\\infty}\\left(1-\\frac{z^2}{n^2}\\right)"}, 0, 0, 8},
        {"Complex functions", "Geometric series  sum z^n", true, {"\\sum_{n=0}^{\\infty}z^n"}, 0, 0, 5},
        {"Complex functions", "Moebius map", true, {"\\frac{z-i}{z+i}"}, 0, 0, 6},
        {"Complex functions", "Branch cut of sqrt", true, {"\\sqrt{z}"}, 0, 0, 6},
        {"Complex functions", "Conformal grid of z^2", true, {"z^2"}, 0, 0, 6},
        {"Complex functions", "Magnitude |f| of cos z (style: Modulus)", true, {"\\cos z"}, 0, 0, 10},
        {"Complex functions", "Curve in the plane: epicycles (parametric)", true, {"e^{it}+\\frac{1}{2}e^{6it}"}, 0, 0, 5},
        // ----------------------------------------------------------------- calculus
        {"Calculus", "Derivatives f, f', f''", false, {"f(x)=x^3-3x", "y=f'(x)", "y=\\frac{d^{2}}{dx^{2}}f(x)"}, 0, 0, 10},
        {"Calculus", "Tangent line at x = a (slider)", false, {"a=1", "f(x)=\\sin x", "y=f'(a)\\left(x-a\\right)+f(a)", "\\left(a,f(a)\\right)"}, 0, 0, 10},
        {"Calculus", "Area function  int_0^x sin t dt", false, {"y=\\sin x", "y=\\int_{0}^{x}\\sin t\\,dt"}, 0, 0, 14},
        {"Calculus", "Integrals and limits as numbers", false,
         {"\\int_{0}^{1}x^{2}\\,dx", "\\int_{-\\infty}^{\\infty}e^{-x^{2}}dx", "\\int_{0}^{1}\\int_{0}^{x}y\\,dy\\,dx", "\\lim_{x\\to 0}\\frac{\\sin x}{x}",
          "\\lim_{x\\to\\infty}\\left(1+\\frac{1}{x}\\right)^{x}", "\\lim_{x\\to 0^{+}}\\frac{1}{x}"},
         0, 0, 10},
        {"Calculus", "Piecewise and domain restriction", false,
         {"y=\\left\\{x<0:-x,0\\le x<2:x^{2}/2,2\\right\\}", "y=\\sin x\\left\\{0<x<6\\right\\}", "x^{2}+y^{2}=4\\left\\{y>0\\right\\}"}, 0, 0, 12},
        {"Real graphs", "Polar curves  r = f(theta)", false, {"a=3", "r=2\\sin(a\\theta)", "r=1+\\cos\\theta"}, 0, 0, 7},
        {"Real graphs", "Strict (dashed) and non-strict (solid) inequalities", false, {"y<x^{2}-2", "y\\ge x-1", "x^{2}+y^{2}>4"}, 0, 0, 12},
        {"Real graphs", "Inequality systems (and / or)", false, {"x^{2}+y^{2}<16,y\\ge \\sin x", "1\\le \\left(x-7\\right)^{2}+y^{2}<4", "x<-6\\lor y<-5"}, 0, 0, 14},
        {"Real graphs", "Polar inequality (cardioid region)", false, {"r<1+\\cos\\theta", "r=1+\\cos\\theta"}, 0.5, 0, 5},
        {"Calculus", "Derivative of a complex function", true, {"\\frac{d}{dz}\\left(z^{3}\\sin z\\right)"}, 0, 0, 8},
        // ----------------------------------------------------------------- real mode
        {"Real graphs", "Lists and points", false,
         {"L=\\left[-5,-4...5\\right]", "\\left(L,\\frac{L^{2}}{4}\\right)", "y=\\frac{x^{2}}{4}", "\\operatorname{mean}\\left(L^{2}\\right)",
          "\\left[i^{2}\\operatorname{for}i\\in\\left[1...5\\right]\\right]"}, 0, 2, 16},
        {"Real graphs", "Curve families, cases and negative r", false,
         {"L=\\left[4,5,6\\right]", "x^{2}+y^{2}=L^{2}", "y=\\left\\{x<0:-x,x\\right\\}+6", "r<1+2\\cos\\theta"}, 0, 2, 18},
        {"Real graphs", "System of equations", false, {"\\begin{system}x^{2}+y^{2}=25\\\\y=x+1\\end{system}"}, 0, 0, 14},
        {"Real graphs", "Linear programming", false,
         {"\\begin{system}x+y\\le 4\\\\x\\le 3\\\\x\\ge 0\\\\y\\ge 0\\\\\\operatorname{maximize}\\left(3x+2y\\right)\\end{system}"}, 1.5, 2, 9},
        {"Calculus", "Differential system (damped pendulum)", false,
         {"\\begin{system}x'=y\\\\y'=-\\sin x-\\frac{y}{4}\\end{system}"}, 0, 0, 14},
        {"Complex functions", "Polynomial roots and root locus (slider a)", true, {"a=1", "z^{5}+az-1=0"}, 0, 0, 4},
        {"Calculus", "Taylor series of sin (order slider n)", false,
         {"n=5", "y=\\sin x", "y=\\operatorname{taylor}\\left(\\sin x,0,n\\right)"}, 0, 0, 12},
        {"Calculus", "Fourier series of a step (slider n)", false,
         {"n=9", "f(x)=\\left\\{x<0:-1,1\\right\\}", "y=\\operatorname{fourier}\\left(f(x),\\pi,n\\right)"}, 0, 0, 8},
        {"Calculus", "Slope field and solutions", false, {"a=1", "\\begin{system}y'=x-y\\\\y(0)=a\\\\y(0)=-2\\end{system}", "\\left(0,a\\right)"}, 0, 0, 10},
        {"Calculus", "Level curves and a gradient", false,
         {"\\operatorname{levels}\\left(x^{2}+2y^{2}\\right)", "\\operatorname{gradient}\\left(x^{2}+2y^{2},2,1\\right)"}, 0, 0, 14},
        {"Calculus", "Double, triple and path integrals", false,
         {"\\iint_{x^{2}+y^{2}<1}x^{2}\\,dA", "\\iiint_{x>0,y>0,z>0,x+y+z<1}1\\,dV", "\\oint_{\\left(\\cos t,\\sin t\\right)}\\left(-y,x\\right)\\,dr"}, 0, 0, 10},
        {"Calculus", "Gradient, divergence, curl", false,
         {"f(x,y)=x^{2}-y^{2}", "\\nabla f", "g(x,y)=\\nabla\\cdot\\left(x^{2},xy\\right)", "g(1,2)"}, 0, 0, 10},
        {"Complex functions", "Contour integral of 1/z (2 pi i)", true, {"\\oint_{|z|=1}\\frac{1}{z}\\,dz"}, 0, 0, 4},
        {"Real graphs", "Sine with sliders", false, {"y=a\\sin(bx)"}, 0, 0, 12},
        {"Real graphs", "Circle and inequality", false, {"x^2+y^2=r^2", "y\\le x-1"}, 0, 0, 10},
        {"Real graphs", "Heart curve", false, {"\\left(x^2+y^2-1\\right)^3-x^2y^3=0"}, 0, 0, 4},
        {"Real graphs", "Infinite Fourier series (square wave)", false,
         {"y=\\frac{4}{\\pi}\\sum_{n=1}^{\\infty}\\frac{\\sin\\left((2n-1)x\\right)}{2n-1}"}, 0, 0, 8},
        {"Real graphs", "Taylor polynomial of sin (slider k)", false,
         {"k=3", "y=\\sum_{n=0}^{k}\\frac{(-1)^nx^{2n+1}}{(2n+1)!}", "y=\\sin x"}, 0, 0, 14},
        {"Real graphs", "Exponential series", false, {"y=\\sum_{n=0}^{\\infty}\\frac{x^n}{n!}", "y=e^x"}, 0, 2, 8},
        {"Real graphs", "Gamma function and factorial", false, {"y=\\Gamma(x)"}, 0, 0, 10},
        {"Real graphs", "Zeta function on the real line", false, {"y=\\zeta(x)"}, 0, 0, 10},
        {"Real graphs", "Lissajous (parametric)", false, {"a=3", "b=2", "\\left(\\sin(at),\\sin(bt)\\right)"}, 0, 0, 3},
        {"Real graphs", "Infinite sums & products as numbers", false,
         {"\\sum_{n=1}^{\\infty}\\frac{1}{n^2}", "\\frac{\\pi^2}{6}", "\\prod_{n=1}^{\\infty}\\frac{4n^2}{4n^2-1}",
          "\\frac{\\pi}{2}", "\\sum_{n=-\\infty}^{\\infty}e^{-n^2}"},
         0, 0, 10},
    };
    return ex;
}
