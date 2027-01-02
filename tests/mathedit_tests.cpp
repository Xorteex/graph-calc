#include "calc.hpp"
#include "examples.hpp"
#include "mathedit.hpp"
#include <cstdio>
#include <set>
#include <string>
using namespace mathedit;

static int fails = 0;
static std::string ast(const calc::Node& n) {  // canonical s-expression (ignores implicit/explicit multiplication)
    std::string s = "(" + std::to_string(static_cast<int>(n.k));
    if (n.k == calc::K::Num) s += ":" + std::to_string(n.num);
    if (n.k == calc::K::Var || n.k == calc::K::Call || n.k == calc::K::Func || n.k == calc::K::Rel || n.k == calc::K::Sum ||
        n.k == calc::K::Prod || n.k == calc::K::Iter || n.k == calc::K::Esc) s += ":" + n.name;
    for (auto& c : n.a) s += " " + ast(*c);
    return s + ")";
}
static std::string parseKey(const std::string& latex, const std::set<std::string>& funcs = {}) {
    try {
        calc::Context ctx;
        ctx.funcs = funcs;
        std::string f = calc::definedFunc(latex);
        if (!f.empty()) ctx.funcs.insert(f);
        calc::Parsed p = calc::parseLine(latex, ctx);
        return p.fname + "|" + ast(*p.root);
    } catch (const std::exception& e) { return std::string("ERR:") + e.what(); }
}
static void roundTrip(const std::string& l, const std::set<std::string>& funcs = {}) {
    Doc d; d.setLatex(l);
    std::string back = d.latex();
    std::string a = parseKey(l, funcs), b = parseKey(back, funcs);
    bool ok = a == b && a.rfind("ERR", 0) != 0;
    if (!ok) { printf("FAIL round trip: %s\n   -> %s\n   %s\n   %s\n", l.c_str(), back.c_str(), a.c_str(), b.c_str()); ++fails; }
}

// Emulates the editor: \t Tab, \b Backspace, \x01 Left, \x02 Right, \x03 Up, \x04 Down
static void keys(Doc& d, const std::string& s) {
    for (char ch : s) {
        switch (ch) {
            case '\t': d.tab(); break;
            case '\b': d.backspace(); break;
            case '\x01': d.left(); break;
            case '\x02': d.right(); break;
            case '\x03': d.up(); break;
            case '\x04': d.down(); break;
            default: d.typeText(std::string(1, ch));
        }
    }
}
static void expect(const char* name, const std::string& typed, const std::string& want) {
    Doc d; keys(d, typed);
    std::string got = d.latex();
    bool ok = got == want;
    printf("%s %-34s -> %s\n", ok ? "ok  " : "FAIL", name, got.c_str());
    if (!ok) { printf("      expected %s\n", want.c_str()); ++fails; }
}

int main() {
    // ---- LaTeX <-> tree round trips -----------------------------------------------------------
    int n = 0;
    for (const Example& ex : examples()) {
        std::set<std::string> fs;
        for (const std::string& l : ex.lines) { std::string f = calc::definedFunc(l); if (!f.empty()) fs.insert(f); }
        for (const std::string& l : ex.lines) { roundTrip(l, fs); ++n; }
    }
    const char* extra[] = {"x^2+y^2=r^2", "y\\le x-1", "\\left(\\sin(at),\\sin(bt)\\right)", "f(z)=\\frac{z^2-1}{z^2+i}",
        "\\sqrt[3]{x}+1", "|x|+|y-1|", "\\lfloor x\\rfloor+\\lceil 2.1\\rceil", "\\overline{z}^2", "\\operatorname{Re}(z)+\\operatorname{Im}(z)",
        "\\theta_{1}+\\alpha", "\\sum_{n=-\\infty}^{\\infty}e^{-n^2}", "\\log_{2}8", "2^{-x}", "x^{-1}", "a_{12}b",
        "(1+2i)(3-i)", "\\Gamma(z)", "n!", "\\frac12", "\\sin^2(x)+\\cos^{2}x", "\\min(3,2)", "x^{y^{z}}", "\\prod_{n=1}^{5}n",
        "\\arcsin x", "y>\\sin x", "a=2", "c=a+bi", "\\sum_{n=1}^{k}\\frac{(-1)^nx^{2n+1}}{(2n+1)!}",
        "\\int_{0}^{1}x^{2}\\,dx", "\\int_{-\\infty}^{\\infty}e^{-x^{2}}dx", "\\int_{0}^{1}\\int_{0}^{x}y\\,dy\\,dx", "\\lim_{x\\to 0}\\frac{\\sin x}{x}",
        "\\lim_{x\\to 0^{+}}\\frac{1}{x}", "\\lim_{x\\to\\infty}\\left(1+\\frac{1}{x}\\right)^{x}", "\\frac{d}{dx}x^{2}", "\\frac{d^{2}}{dx^{2}}\\sin x",
        "\\frac{\\partial}{\\partial x}x^{2}y",
        "y=\\left\\{x<0:-x,x\\ge 0:x^{2}\\right\\}", "y=\\sin x\\left\\{0<x<6\\right\\}", "y=\\{x<0:-x,x^{2}\\}", "x^{2}+y^{2}=1\\left\\{x>0,y>0\\right\\}",
        "x^{2}+y^{2}<4,y>0", "x<-1\\lor x>1", "1<x^{2}+y^{2}\\le 4", "x>0\\land y>0",
        "[1,2,3]", "L=\\left[1...10\\right]", "\\left(L,L^{2}\\right)", "\\operatorname{total}\\left([1,3...9]\\right)", "\\operatorname{mean}(L)+\\operatorname{length}(L)",
        "i_{tem}=L[2]", "\\left[i^{2}\\operatorname{for}i\\in\\left[1...5\\right]\\right]", "\\operatorname{approx}(a,b,3)", "\\operatorname{median}(L)+\\operatorname{dispersion}(L)+\\operatorname{range}(L)",
        "\\begin{system}x^{2}+y^{2}=25\\\\y=x+1\\end{system}"};
    for (const char* l : extra) { roundTrip(l); ++n; }
    printf("%d round-trip checks done\n\n", n);

    // ---- typing like in Desmos -----------------------------------------------------------------
    expect("sum (n=1 prefilled)", "sum", "\\sum_{n=1}^{}");
    expect("sum k=0 .. infinity .. 1/k^2", std::string("sumk=0\tinfinity\t1/k^2"), "\\sum_{k=0}^{\\infty }\\frac{1}{k^{2}}");
    expect("prod", std::string("prod\tinfty\t(1-1/n^2)"), "\\prod_{n=1}^{\\infty }\\left(1-\\frac{1}{n^{2}}\\right)");
    expect("esc (Mandelbrot)", std::string("esc\t\tw^2\t+z"), "\\operatorname{esc}_{w=0}^{200}\\left(w^{2}+z\\right)");
    expect("sqrt then leave", std::string("sqrtx+1\x02+y"), "\\sqrt{x+1}+y");
    expect("frac", std::string("fraca\tb"), "\\frac{a}{b}");
    expect("1/2", "1/2", "\\frac{1}{2}");
    expect("x^2/3", "x^2\x02/3", "\\frac{x^{2}}{3}");
    expect("(a+b)/c unwraps", "(a+b)/c", "\\frac{a+b}{c}");
    expect("pi/6", "pi/6", "\\frac{\\pi }{6}");
    expect("x+pi/6", "x+pi/6", "x+\\frac{\\pi }{6}");
    expect("2theta/3", "2theta/3", "\\frac{2\\theta }{3}");
    expect("sin(x)/2", "sin(x)/2", "\\frac{\\sin \\left(x\\right)}{2}");
    expect("x^2+1 stays in exponent", "x^2+1", "x^{2+1}");
    expect("x^2 then Right then +1", std::string("x^2\x02+1"), "x^{2}+1");
    expect("x^2 then Tab then +1", std::string("x^2\t+1"), "x^{2}+1");
    expect("a_1", "a_1", "a_{1}");
    expect("nested exponents", "(a^b^c)", "\\left(a^{b^{c}}\\right)");
    expect("sin(x)", "sin(x)", "\\sin \\left(x\\right)");
    expect("asin -> arcsin", "asin(x)", "\\arcsin \\left(x\\right)");
    expect("sinh merges", "sinh x", "\\sinh x");
    expect("arctan", "arctan(x)", "\\arctan \\left(x\\right)");
    expect("2pi x", "2pi x", "2\\pi x");
    expect("Gamma + zeta", "Gamma(z)+zeta(z)", "\\Gamma \\left(z\\right)+\\zeta \\left(z\\right)");
    expect("no expansion inside words", "spiral", "spiral");
    expect("<= becomes le", "a<=b", "a\\le b");
    expect("abs bars", "|x-1|+2", "\\left|x-1\\right|+2");
    expect("log base", "log_2\x02(8)", "\\log _{2}\\left(8\\right)");
    expect("mod", "mod(7,3)", "\\operatorname{mod} \\left(7,3\\right)");
    expect("Re/Im", "Re(z)+Im(z)", "\\operatorname{Re} \\left(z\\right)+\\operatorname{Im} \\left(z\\right)");
    expect("sqrt in sum body", std::string("sumk=1\t5\t1/sqrtk"), "\\sum_{k=1}^{5}\\frac{1}{\\sqrt{k}}");
    expect("floor/ceil", "floorx\x02+ceily", "\\lfloor x\\rfloor +\\lceil y\\rceil ");
    expect("conj", "conjz\x02^2", "\\overline{z}^{2}");
    // ---- calculus words
    expect("int word", "int", "\\int_{0}^{1}");
    expect("int with body", std::string("int\t\tx^2\x02") + "dx", "\\int_{0}^{1}x^{2}dx");
    expect("int custom limits", std::string("int-1\tinfinity\tsin(x)") + "dx", "\\int_{-1}^{\\infty }\\sin \\left(x\\right)dx");
    expect("lim word", "lim", "\\lim_{x\\to 0}");
    expect("lim arrow typed", "limx->0", "\\lim_{x\\to 0}");
    expect("lim with body", std::string("limx->0\t") + "sin(x)/x", "\\lim_{x\\to 0}\\frac{\\sin \\left(x\\right)}{x}");
    expect("lim one-sided", std::string("limx->0^+\x02\t") + "1/x", "\\lim_{x\\to 0^{+}}\\frac{1}{x}");
    expect("ddx", "ddx", "\\frac{d}{dx}");
    expect("ddx then function", "ddxsin(x)", "\\frac{d}{dx}\\sin \\left(x\\right)");
    expect("pdy", "pdy", "\\frac{\\partial }{\\partial y}");
    expect("f prime", "f'(x)", "f'\\left(x\\right)");
    // ---- braces: piecewise and domain restriction
    expect("brace typed, } leaves it", "y={x<0:-x,x^2}", "y=\\left\\{x<0:-x,x^{2}\\right\\}");
    expect("restriction after expression", "y=sin(x){0<x<6}", "y=\\sin \\left(x\\right)\\left\\{0<x<6\\right\\}");
    expect("conditions with <= and >=", "{x<=1:2,3}", "\\left\\{x\\le 1:2,3\\right\\}");
    expect("text after the brace", "{x>0}+1", "\\left\\{x>0\\right\\}+1");
    { Doc d; d.setLatex("\\{x<0:-x,x^{2}\\}+1"); printf("%s bare \\{ \\} reads as a brace group -> %s\n", d.latex()=="\\left\\{x<0:-x,x^{2}\\right\\}+1"?"ok  ":"FAIL", d.latex().c_str()); if (d.latex()!="\\left\\{x<0:-x,x^{2}\\right\\}+1") ++fails; }
    // ---- lists
    expect("list brackets", "[1,2,3]", "\\left[1,2,3\\right]");
    expect("] leaves the list", "L=[1...5]+1", "L=\\left[1...5\\right]+1");
    expect("total", "total(L)", "\\operatorname{total} \\left(L\\right)");
    expect("mean", "mean(L)", "\\operatorname{mean} \\left(L\\right)");
    expect("length", "length(L)", "\\operatorname{length} \\left(L\\right)");
    { Doc d; d.setLatex("\\left[1,2\\right]"); printf("%s \\left[ keeps its brackets -> %s\n", d.latex()=="\\left[1,2\\right]"?"ok  ":"FAIL", d.latex().c_str()); if (d.latex()!="\\left[1,2\\right]") ++fails; }
    expect("for ... in", "[i^2\x02 for i in [1...5]", "\\left[i^{2}\\operatorname{for} i\\in \\left[1...5\\right]\\right]");
    expect("in before [ without space", "[k for k in[1,2]", "\\left[k\\operatorname{for} k\\in \\left[1,2\\right]\\right]");
    expect("in without for stays letters", "in ", "in");
    expect("int still works after for", "[x for x in int", "\\left[x\\operatorname{for} x\\in \\int_{0}^{1}\\right]");
    expect("index", "L[2]", "L\\left[2\\right]");
    for (const char* w : {"median", "dispersion", "stdev", "range", "approx", "round"})
        expect(w, std::string(w) + "(a)", "\\operatorname{" + std::string(w) + "} \\left(a\\right)");
    { Doc d; d.setLatex("y=\\begin{cases}-x&x<0\\\\x&\\text{otherwise}\\end{cases}"); const char* w="y=\\left\\{x<0:-x,x\\right\\}"; printf("%s cases become a brace group -> %s\n", d.latex()==w?"ok  ":"FAIL", d.latex().c_str()); if (d.latex()!=w) ++fails; }
    expect("sort", "sort(L)", "\\operatorname{sort} \\left(L\\right)");
    // ---- system of equations
    expect("system word", "system", "\\begin{system}\\\\\\end{system}");
    expect("Down goes to the next row", "systemx+y=3\x04x-y=1", "\\begin{system}x+y=3\\\\x-y=1\\end{system}");
    expect("Tab goes to the next row", "systemy=x\ty=1\t", "\\begin{system}y=x\\\\y=1\\end{system}");
    expect("Up goes back", "systema\x04" "b\x03" "c", "\\begin{system}ac\\\\b\\end{system}");
    { Doc d; keys(d, "systema\x04" "b"); bool in = d.newRow(); keys(d, "c"); const std::string w = "\\begin{system}a\\\\b\\\\c\\end{system}"; bool ok = in && d.latex() == w; printf("%s Enter adds a row -> %s\n", ok ? "ok  " : "FAIL", d.latex().c_str()); if (!ok) ++fails; }
    { Doc d; keys(d, "a"); if (d.newRow()) { printf("FAIL Enter outside a system\n"); ++fails; } }
    expect("Backspace removes an empty row", "systema\x04\bz", "\\begin{system}az\\end{system}");
    expect("Backspace removes an empty system", "system\b", "");
    { Doc d; d.setLatex("\\begin{cases}x+y=3\\\\x-y=1\\end{cases}"); const std::string w = "\\begin{system}x+y=3\\\\x-y=1\\end{system}"; bool ok = d.latex() == w; printf("%s cases without & open as a system -> %s\n", ok ? "ok  " : "FAIL", d.latex().c_str()); if (!ok) ++fails; }
    expect("solve", "solve(a)", "\\operatorname{solve} \\left(a\\right)");
    expect("maximize", "maximize(x)", "\\operatorname{maximize} \\left(x\\right)");
    expect("minimize", "minimize(x)", "\\operatorname{minimize} \\left(x\\right)");
    expect("max stays max", "max(x)", "\\max \\left(x\\right)");
    for (const char* w : {"taylor", "maclaurin", "fourier", "dirderiv", "gradient", "levels"})
        expect(w, std::string(w) + "(a)", "\\operatorname{" + std::string(w) + "} \\left(a\\right)");
    for (const char* w : {"root", "argmin", "argmax"})
        expect(w, std::string(w) + "(a)", "\\operatorname{" + std::string(w) + "} \\left(a\\right)");
    for (const char* w : {"erf", "erfc", "digamma", "Beta", "besselj", "bessely", "besseli", "polylog", "lambertw", "lambertwm",
                          "elliptick", "elliptice", "ellipticf", "ellipticeinc", "residue"})
        expect(w, std::string(w) + "(a)", "\\operatorname{" + std::string(w) + "} \\left(a\\right)");
    expect("oint", "ointa", "\\oint_{a}");
    expect("iint", "iinta", "\\iint_{a}");
    expect("iiint", "iiinta", "\\iiint_{a}");
    expect("nabla", "nabla f", "\\nabla f");
    // ---- Greek names inside a run of letters
    expect("a theta", "atheta", "a\\theta ");
    expect("sin(a theta)", "sin(atheta)", "\\sin \\left(a\\theta \\right)");
    expect("x alpha beta", "xalphabeta", "x\\alpha \\beta ");
    expect("short names stay in words", "spiral", "spiral");
    expect("2theta still works", "2theta", "2\\theta ");
    // ---- and / or
    expect("or typed", "x<1 or x>2", "x<1\\lor x>2");
    expect("and after a variable", "y>x and x>0", "y>x\\land x>0");
    expect("space separates words", "a theta", "a\\theta ");
    expect("floor is not or", "floor", "\\lfloor \\rfloor ");
    expect("letters without space stay", "xor", "xor");
    // ---- deleting and arrows ---------------------------------------------------------------------
    expect("backspace removes empty ^", "x^\b", "x");
    expect("backspace in exponent then out", "x^2\b", "x^{}");
    expect("backspace x2", "x^2\b\b", "x");
    expect("backspace enters fraction", "a/b\x02\b\bc", "\\frac{a}{c}");
    expect("backspace removes empty fraction", "/\b", "");
    expect("left leaves the fraction", std::string("a/b\x01\x01\x01\x01+"), "+\\frac{a}{b}");
    expect("up/down in fraction", std::string("a/b\x03x\x04y"), "\\frac{ax}{by}");
    expect("left into exponent", std::string("x^2\x02\x01\x01" "9"), "x^{92}");
    // ---- selection ---------------------------------------------------------------------------------
    { Doc d; keys(d, "abc"); d.left(true); d.left(true); d.typeText("X"); printf("%s shift-select + type -> %s\n", d.latex()=="aX"?"ok  ":"FAIL", d.latex().c_str()); if (d.latex()!="aX") ++fails; }
    { Doc d; keys(d, "a+b"); d.selectAll(); printf("%s selectedLatex -> %s\n", d.selectedLatex()=="a+b"?"ok  ":"FAIL", d.selectedLatex().c_str()); if (d.selectedLatex()!="a+b") ++fails; d.typeText("z"); if (d.latex()!="z") { printf("FAIL select-all replace -> %s\n", d.latex().c_str()); ++fails; } }
    { Doc d; d.setLatex("x+1"); d.insertLatex("\\frac{a}{b}"); printf("%s insertLatex -> %s\n", d.latex()=="x+1\\frac{a}{b}"?"ok  ":"FAIL", d.latex().c_str()); if (d.latex()!="x+1\\frac{a}{b}") ++fails; }
    printf("\n%d failure(s)\n", fails);
    return fails != 0;
}
