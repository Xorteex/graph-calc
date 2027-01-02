// Data of the Insert menu. `group` is the column.
#pragma once

struct Snippet {
    const char *group, *name, *latex;
};

inline const Snippet SNIPPETS[] = {
    {"Basics", "fraction", "\\frac{a}{b}"}, {"Basics", "square root", "\\sqrt{x}"}, {"Basics", "power", "x^{2}"},
    {"Basics", "absolute value", "\\left|x\\right|"}, {"Basics", "sine", "\\sin(x)"}, {"Basics", "natural log", "\\ln(x)"},
    {"Basics", "pi", "\\pi"}, {"Basics", "infinity", "\\infty"},
    {"Calculus", "sum (to infinity)", "\\sum_{n=1}^{\\infty}\\frac{1}{n^2}"},
    {"Calculus", "product (to infinity)", "\\prod_{n=1}^{\\infty}\\left(1-\\frac{1}{n^2}\\right)"},
    {"Calculus", "double integral", "\\iint_{x^{2}+y^{2}<1}x^{2}\\,dA"}, {"Calculus", "divergence", "\\nabla\\cdot(x^{2},y^{2})"},
    {"Calculus", "Taylor series", "y=\\operatorname{taylor}(\\sin x,0,n)"}, {"Calculus", "Fourier series", "y=\\operatorname{fourier}(x,\\pi,n)"},
    {"Calculus", "level curves", "\\operatorname{levels}(x^{2}-y^{2})"}, {"Calculus", "gradient", "\\operatorname{gradient}(x^{2}+y^{2})"},
    {"Calculus", "slope field", "y'=x-y"},
    {"Systems and solving", "system of equations", "\\begin{system}x^{2}+y^{2}=25\\\\y=x+1\\end{system}"},
    {"Systems and solving", "differential system", "\\begin{system}x'=y\\\\y'=-\\sin(x)-\\frac{y}{4}\\end{system}"},
    {"Systems and solving", "linear program", "\\begin{system}x+y\\le 4\\\\x\\le 3\\\\x\\ge 0\\\\y\\ge 0\\\\\\operatorname{maximize}(3x+2y)\\end{system}"},
    {"Systems and solving", "solve", "\\operatorname{solve}(x^{2}=2,x)"},
    {"Systems and solving", "root in an interval", "\\operatorname{root}(x^{2}-2,0,2)"},
    {"Systems and solving", "argmin", "\\operatorname{argmin}((x-1)^{2},0,3)"},
    {"Special functions", "Gamma", "\\Gamma(x)"}, {"Special functions", "zeta", "\\zeta(x)"},
    {"Special functions", "error function", "y=\\operatorname{erf}(x)"}, {"Special functions", "Bessel J", "y=\\operatorname{besselj}(0,x)"},
    {"Special functions", "Lambert W", "y=\\operatorname{lambertw}(x)"},
    {"Complex", "conjugate", "\\overline{z}"}, {"Complex", "Re / Im", "\\operatorname{Re}(z)"},
    {"Complex", "iterate", "\\operatorname{iter}_{w=z}^{20}\\left(w^2+1\\right)"},
    {"Complex", "escape count", "\\operatorname{esc}_{w=0}^{200}\\left(w^2+z\\right)"},
    {"Complex", "residue", "\\operatorname{residue}\\left(\\frac{e^{z}}{z^{2}},0\\right)"},
    {"Complex", "contour integral", "\\oint_{|z|=1}\\frac{1}{z}\\,dz"},
};
