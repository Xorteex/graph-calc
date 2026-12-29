#include "autotype.hpp"
#include <cstdio>
#include <string>
using namespace calc;
static int fails = 0;
// Emulates the text field: typing replaces the selection; '\t' = Tab; '\b' = Backspace.
struct Field {
    std::string t; int c = 0, a = -1, b = -1;
    void apply(const TextEdit& e) { t = e.text; c = e.cursor; a = e.selA; b = e.selB; }
    void key(char ch) {
        std::string prev = t;
        if (ch == '\t') { TextEdit o; if (jumpNext(t, c, o)) apply(o); return; }
        if (a >= 0 && a != b) { t.erase(a, b - a); c = a; }
        a = b = -1;
        if (ch == '\b') { if (c == 0) return; t.erase(c - 1, 1); --c; }
        else { t.insert(c, 1, ch); ++c; }
        TextEdit o;
        if (autoFormat(prev, t, c, o)) apply(o);
    }
    void type(const std::string& s) { for (char ch : s) key(ch); }
    std::string show() const { std::string r = t; r.insert(c, "|"); return r; }
};
static void expect(const char* name, const std::string& typed, const std::string& want, bool caret = false) {
    Field f; f.type(typed);
    std::string got = caret ? f.show() : f.t;
    bool ok = got == want;
    printf("%s %-26s -> %s\n", ok ? "ok  " : "FAIL", name, got.c_str());
    if (!ok) { printf("      expected %s\n", want.c_str()); ++fails; }
}
int main() {
    expect("sum (caret in lower limit)", "sum", "\\sum_{n=1}^{}");
    expect("sum full", std::string("sumk=0\tinfinity\t1/k^2"), "\\sum_{k=0}^{\\infty}1/k^{2}");
    expect("sum keep default n=1", std::string("sum\t\t1/n^2"), "\\sum_{n=1}^{}1/n^{2}");
    expect("prod", std::string("prod\tinfty\t(1-1/n^2)"), "\\prod_{n=1}^{\\infty}(1-1/n^{2})");
    expect("nested exponent paren", "(a^b^c)", "(a^{b^{c}})");
    expect("sqrt then leave", std::string("sqrtx+1\t+y"), "\\sqrt{x+1}+y");
    expect("frac", std::string("fraca\tb\t"), "\\frac{a}{b}");
    expect("x^2 keeps caret in exponent", "x^2", "x^{2|}", true);
    expect("x^2 then tab then +1", std::string("x^2\t+1"), "x^{2}+1");
    expect("a_1", "a_1", "a_{1}");
    expect("sin(x)", "sin(x)", "\\sin(x)");
    expect("asin", "asin(x)", "\\arcsin(x)");
    expect("sinh stays one command", "sinh x", "\\sinh x");
    expect("pi", "2pi x", "2\\pi x");
    expect("Gamma/zeta", "Gamma(z)+zeta(z)", "\\Gamma(z)+\\zeta(z)");
    expect("no expansion inside word", "spiral", "spiral");
    expect("manual backslash untouched", "\\sin x", "\\sin x");
    expect("closing brace steps over", "x^2}+1", "x^{2}+1");
    expect("esc template", std::string("esc\t\tw^2\t+z"), "\\operatorname{esc}_{w=0}^{200}\\left(w^{2}+z\\right)");
    expect("iter newton (no Tab: ) leaves the exponent)", std::string("iter\t\tw-(w^3-1)/(3w^2)"), "\\operatorname{iter}_{w=z}^{20}\\left(w-(w^{3-1})/(3w^{2})\\right)");
    expect("iter newton (Tab after exponent)", std::string("iter\t\tw-(w^3\t-1)/(3w^2)"), "\\operatorname{iter}_{w=z}^{20}\\left(w-(w^{3}-1)/(3w^{2})\\right)");
    expect("abs", "abs(x)", "\\left|(x)\\right|");
    expect("log base", "log_2 8", "\\log_{2 8}");
    expect("mod/min", "mod(7,3)+min(1,2)", "\\operatorname{mod}(7,3)+\\min(1,2)");
    expect("backspace removes empty ^{}", std::string("x^\b"), "x^");
    expect("backspace twice", std::string("x^\b\b"), "x");
    expect("backspace in filled exponent", std::string("x^2\b"), "x^{}");
    // fast typing: several characters arrive in one edit event
    { Field f; std::string prev = f.t; f.t = "x^2"; f.c = 3; TextEdit o; bool ch = autoFormat(prev, f.t, f.c, o);
      bool ok = ch && o.text == "x^{2}" && o.cursor == 4; printf("%s multi-char edit (x^2 in one frame) -> %s\n", ok?"ok  ":"FAIL", o.text.c_str()); if(!ok) ++fails; }
    { Field f; std::string prev = ""; f.t = "sum"; f.c = 3; TextEdit o; bool ch = autoFormat(prev, f.t, f.c, o);
      bool ok = ch && o.text == "\\sum_{n=1}^{}"; printf("%s multi-char edit (sum in one frame) -> %s\n", ok?"ok  ":"FAIL", o.text.c_str()); if(!ok) ++fails; }
    printf("\n%d failure(s)\n", fails);
    return fails != 0;
}
