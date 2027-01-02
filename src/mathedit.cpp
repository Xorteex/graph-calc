#include "mathedit.hpp"
#include "cases.hpp"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>

namespace mathedit {
namespace {
const std::map<std::string, std::string>& greek() {
    static const std::map<std::string, std::string> g = {
        {"alpha", "\xce\xb1"}, {"beta", "\xce\xb2"}, {"gamma", "\xce\xb3"}, {"delta", "\xce\xb4"},
        {"epsilon", "\xce\xb5"}, {"varepsilon", "\xce\xb5"}, {"eta", "\xce\xb7"}, {"theta", "\xce\xb8"},
        {"vartheta", "\xcf\x91"}, {"iota", "\xce\xb9"}, {"kappa", "\xce\xba"}, {"lambda", "\xce\xbb"},
        {"mu", "\xce\xbc"}, {"nu", "\xce\xbd"}, {"xi", "\xce\xbe"}, {"rho", "\xcf\x81"}, {"sigma", "\xcf\x83"},
        {"phi", "\xcf\x86"}, {"varphi", "\xcf\x86"}, {"chi", "\xcf\x87"}, {"psi", "\xcf\x88"}, {"omega", "\xcf\x89"},
        {"pi", "\xcf\x80"}, {"tau", "\xcf\x84"}, {"zeta", "\xce\xb6"},
        {"Delta", "\xce\x94"}, {"Theta", "\xce\x98"}, {"Lambda", "\xce\x9b"}, {"Xi", "\xce\x9e"}, {"Phi", "\xce\xa6"},
        {"Psi", "\xce\xa8"}, {"Omega", "\xce\xa9"}, {"Gamma", "\xce\x93"}};
    return g;
}
const std::set<std::string>& simpleFuncs() {
    static const std::set<std::string> s = {"sin", "cos", "tan", "sec", "csc", "cot", "sinh", "cosh", "tanh",
                                            "arcsin", "arccos", "arctan", "ln", "log", "exp", "min", "max"};
    return s;
}
const std::set<std::string>& opNames() {
    static const std::set<std::string> s = {"mod", "sign", "round", "Re", "Im", "arg", "atan2", "abs", "conj",
                                            "floor", "ceil", "gamma_fn", "asinh", "acosh", "atanh",
                                            "total", "mean", "length",
                                            "median", "dispersion", "stdev", "range", "approx", "for", "sort", "solve", "maximize", "minimize",
                                              "taylor", "maclaurin", "fourier", "dirderiv", "gradient", "levels",
                                              "root", "argmin", "argmax", "erf", "erfc", "digamma", "Beta", "besselj", "bessely",
                                              "besseli", "polylog", "lambertw", "lambertwm", "elliptick", "elliptice", "ellipticf",
                                              "ellipticeinc", "residue"};
    return s;
}
bool italicGreek(const std::string& n) { return n != "pi" && n != "tau" && !n.empty() && std::islower(static_cast<unsigned char>(n[0])); }

Elem mkChar(const std::string& disp, const std::string& latex) {
    Elem e;
    e.t = T::Char;
    e.disp = disp;
    e.latex = latex;
    return e;
}
Elem mkName(const std::string& disp, const std::string& latex, bool italic = false, bool func = false) {
    Elem e;
    e.t = T::Name;
    e.disp = disp;
    e.latex = latex;
    e.italic = italic;
    e.func = func;
    return e;
}
Elem mkComposite(T t, int slots) {
    Elem e;
    e.t = t;
    e.kids.resize(slots);
    return e;
}
Elem mkSym(const std::string& name) {
    return mkName(greek().at(name), "\\" + name, italicGreek(name), false);
}
Elem mkFunc(const std::string& name) { return mkName(name, "\\" + name, false, true); }
Elem mkBigOp(const std::string& kind) {
    Elem e = mkComposite(T::BigOp, kind == "lim" || kind == "oint" || kind == "iint" || kind == "iiint" ? 1 : 2);  // lim has only its lower slot
    if (kind == "sum") e.latex = "\\sum";
    else if (kind == "prod") e.latex = "\\prod";
    else if (kind == "int") e.latex = "\\int";
    else if (kind == "oint" || kind == "iint" || kind == "iiint") e.latex = "\\" + kind;
    else if (kind == "lim") { e.latex = "\\lim"; e.disp = "lim"; }
    else { e.latex = "\\operatorname{" + kind + "}"; e.disp = kind; }
    return e;
}
Seq charsOf(const std::string& s) {
    Seq q;
    for (char ch : s) q.el.push_back(mkChar(std::string(1, ch), std::string(1, ch) == "=" ? "=" : std::string(1, ch)));
    return q;
}
bool isComposite(const Elem& e) { return !e.kids.empty(); }
bool allEmpty(const Elem& e) {
    for (auto& k : e.kids) if (!k.el.empty()) return false;
    return true;
}
bool isLetterChar(const Elem& e) {
    return e.t == T::Char && e.disp.size() == 1 && std::isalpha(static_cast<unsigned char>(e.disp[0]));
}
bool isOperand(const Elem& e) {
    if (e.t == T::Char) {
        if (e.disp.size() != 1) return false;
        char c = e.disp[0];
        return std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '!';
    }
    if (e.t == T::Name && (e.latex == "\\land" || e.latex == "\\lor" || e.latex == "\\in")) return false;
    if (e.t == T::System) return false;
    if (e.t == T::Name && e.latex == "\\nabla") return false;
    if (e.t == T::Name) return !e.func && e.latex.rfind("\\operatorname", 0) != 0;  // pi, theta, infinity yes; sin, Re no
    return e.t != T::BigOp;
}

// --------------------------------------------------------------------------- LaTeX <- tree
std::string toLatexElem(const Elem& e) {
    switch (e.t) {
        case T::Char: return e.latex;
        case T::Name: return e.latex + " ";
        case T::Frac: return "\\frac{" + toLatex(e.kids[0]) + "}{" + toLatex(e.kids[1]) + "}";
        case T::Sup: return "^{" + toLatex(e.kids[0]) + "}";
        case T::Sub: return "_{" + toLatex(e.kids[0]) + "}";
        case T::Sqrt: return "\\sqrt{" + toLatex(e.kids[0]) + "}";
        case T::BigOp:
            if (e.kids.size() < 2) return e.latex + "_{" + toLatex(e.kids[0]) + "}";
            return e.latex + "_{" + toLatex(e.kids[0]) + "}^{" + toLatex(e.kids[1]) + "}";
        case T::Paren: return "\\left(" + toLatex(e.kids[0]) + "\\right)";
        case T::Abs: return "\\left|" + toLatex(e.kids[0]) + "\\right|";
        case T::Floor: return "\\lfloor " + toLatex(e.kids[0]) + "\\rfloor ";
        case T::Ceil: return "\\lceil " + toLatex(e.kids[0]) + "\\rceil ";
        case T::Over: return "\\overline{" + toLatex(e.kids[0]) + "}";
        case T::Brace: return "\\left\\{" + toLatex(e.kids[0]) + "\\right\\}";
        case T::Bracket: return "\\left[" + toLatex(e.kids[0]) + "\\right]";
        case T::System: {
            std::string r = "\\begin{system}";
            for (size_t i = 0; i < e.kids.size(); ++i) r += (i ? "\\\\" : "") + toLatex(e.kids[i]);
            return r + "\\end{system}";
        }
        case T::Raw: return e.latex;
    }
    return "";
}

// --------------------------------------------------------------------------- LaTeX -> tree
struct Rd {
    const std::string& s;
    size_t i = 0;
    explicit Rd(const std::string& str) : s(str) {}
    bool eof() const { return i >= s.size(); }
    void skipWs() { while (!eof() && std::isspace(static_cast<unsigned char>(s[i]))) ++i; }
};
Seq readSeq(Rd& r, int mode);

bool hasClose(const std::string& s, size_t i, char open = '(', char close = ')') {
    int depth = 0;
    for (size_t j = i; j < s.size(); ++j) {
        if (s[j] == open) ++depth;
        else if (s[j] == close) { if (--depth == 0) return true; }
    }
    return false;
}

Seq readGroupOrToken(Rd& r) {
    r.skipWs();
    if (!r.eof() && r.s[r.i] == '{') {
        ++r.i;
        Seq g = readSeq(r, 1);
        if (!r.eof() && r.s[r.i] == '}') ++r.i;
        return g;
    }
    return readSeq(r, 6);
}

Elem readBigOp(Rd& r, const std::string& kind) {
    Elem e = mkBigOp(kind);
    for (;;) {
        r.skipWs();
        if (r.eof() || (r.s[r.i] != '_' && r.s[r.i] != '^')) break;
        bool lower = r.s[r.i] == '_';
        ++r.i;
        Seq g = readGroupOrToken(r);
        if (lower) e.kids[0] = std::move(g);
        else if (e.kids.size() > 1) e.kids[1] = std::move(g);
    }
    return e;
}

Seq readSeq(Rd& r, int mode) {
    Seq out;
    auto push = [&](Elem e) { out.el.push_back(std::move(e)); };
    while (!r.eof()) {
        if (mode == 6 && !out.el.empty()) {
            const Elem& last = out.el.back();
            if (!(last.t == T::Char && (last.disp == "-" || last.disp == "+" || last.disp == "\xe2\x88\x92"))) return out;
        }
        char c = r.s[r.i];
        if (std::isspace(static_cast<unsigned char>(c))) { ++r.i; continue; }
        if (c == '}') { if (mode == 1) return out; ++r.i; continue; }
        if (c == '{') {
            ++r.i;
            Seq g = readSeq(r, 1);
            if (!r.eof() && r.s[r.i] == '}') ++r.i;
            for (auto& e : g.el) push(e);
            continue;
        }
        if (c == '^' || c == '_') {
            ++r.i;
            Elem e = mkComposite(c == '^' ? T::Sup : T::Sub, 1);
            e.kids[0] = readGroupOrToken(r);
            push(e);
            continue;
        }
        if (c == ')') {
            if (mode == 3) return out;
            ++r.i;
            push(mkChar(")", ")"));
            continue;
        }
        if (c == '|') {
            if (mode == 4) return out;
            if (r.s.find('|', r.i + 1) == std::string::npos) { ++r.i; push(mkChar("|", "|")); continue; }
            ++r.i;
            Elem e = mkComposite(T::Abs, 1);
            e.kids[0] = readSeq(r, 4);
            if (!r.eof() && r.s[r.i] == '|') ++r.i;
            push(e);
            continue;
        }
        if (c == '(') {
            if (!hasClose(r.s, r.i)) { ++r.i; push(mkChar("(", "(")); continue; }
            ++r.i;
            Elem e = mkComposite(T::Paren, 1);
            e.kids[0] = readSeq(r, 3);
            if (!r.eof() && r.s[r.i] == ')') ++r.i;
            push(e);
            continue;
        }
        if (c == ']') {
            if (mode == 8) return out;
            ++r.i;
            push(mkChar("]", "]"));
            continue;
        }
        if (c == '[') {
            if (!hasClose(r.s, r.i, '[', ']')) { ++r.i; push(mkChar("[", "[")); continue; }
            ++r.i;
            Elem e = mkComposite(T::Bracket, 1);
            e.kids[0] = readSeq(r, 8);
            if (!r.eof() && r.s[r.i] == ']') ++r.i;
            push(e);
            continue;
        }
        if (c == '\\') {
            size_t start = r.i;
            ++r.i;
            if (r.eof()) break;
            if (!std::isalpha(static_cast<unsigned char>(r.s[r.i]))) {  // \, \; \! ...  and the braces \{ \}
                char nx = r.s[r.i];
                ++r.i;
                if (nx == '{') {
                    Elem e = mkComposite(T::Brace, 1);
                    e.kids[0] = readSeq(r, 7);
                    push(e);
                } else if (nx == '}' && mode == 7) return out;
                continue;
            }
            size_t j = r.i;
            while (j < r.s.size() && std::isalpha(static_cast<unsigned char>(r.s[j]))) ++j;
            std::string name = r.s.substr(r.i, j - r.i);
            r.i = j;
            if (name == "begin") {  // \begin{system}, and cases without &
                const std::string env = r.s.compare(r.i, 8, "{system}") == 0 ? "system" : r.s.compare(r.i, 7, "{cases}") == 0 ? "cases" : "";
                const std::string close = "\\end{" + env + "}";
                const size_t from = r.i + env.size() + 2, end = env.empty() ? std::string::npos : r.s.find(close, from);
                if (end != std::string::npos) {
                    Elem e = mkComposite(T::System, 0);
                    for (auto& row : calc::splitRows(r.s.substr(from, end - from))) e.kids.push_back(fromLatex(row[0]));
                    r.i = end + close.size();
                    push(e);
                    continue;
                }
            }
            if (name == "right") {
                auto skipDelim = [&]() {  // the delimiter after \right: ) | . or \}
                    if (r.eof()) return;
                    if (r.s[r.i] == '\\' && r.i + 1 < r.s.size()) r.i += 2;
                    else ++r.i;
                };
                if (mode == 2) { skipDelim(); return out; }
                skipDelim();
                continue;
            }
            if (name == "rfloor" || name == "rceil") { if (mode == 5) return out; continue; }
            if (name == "left") {
                r.skipWs();
                char d = r.eof() ? 0 : r.s[r.i];
                if (!r.eof()) ++r.i;
                if (d == '\\' && !r.eof() && r.s[r.i] == '{') { d = '{'; ++r.i; }  // \left\{
                Elem e = mkComposite(d == '|' ? T::Abs : d == '{' ? T::Brace : d == '[' ? T::Bracket : T::Paren, 1);
                e.kids[0] = readSeq(r, 2);
                if (d == '(' || d == '|' || d == '{' || d == '[') push(e);
                else for (auto& x : e.kids[0].el) push(x);
                continue;
            }
            if (name == "frac" || name == "dfrac" || name == "tfrac") {
                Elem e = mkComposite(T::Frac, 2);
                e.kids[0] = readGroupOrToken(r);
                e.kids[1] = readGroupOrToken(r);
                push(e);
                continue;
            }
            if (name == "sqrt") {
                r.skipWs();
                if (!r.eof() && r.s[r.i] == '[') {  // nth root: keep as raw LaTeX
                    size_t k = r.s.find(']', r.i);
                    if (k != std::string::npos) {
                        r.i = k + 1;
                        readGroupOrToken(r);
                        Elem e;
                        e.t = T::Raw;
                        e.latex = r.s.substr(start, r.i - start);
                        e.disp = e.latex;
                        push(e);
                        continue;
                    }
                }
                Elem e = mkComposite(T::Sqrt, 1);
                e.kids[0] = readGroupOrToken(r);
                push(e);
                continue;
            }
            if (name == "overline" || name == "bar") {
                Elem e = mkComposite(T::Over, 1);
                e.kids[0] = readGroupOrToken(r);
                push(e);
                continue;
            }
            if (name == "lfloor" || name == "lceil") {
                Elem e = mkComposite(name == "lfloor" ? T::Floor : T::Ceil, 1);
                e.kids[0] = readSeq(r, 5);
                push(e);
                continue;
            }
            if (name == "nabla") { push(mkName("\xe2\x88\x87", "\\nabla")); continue; }
            if (name == "sum" || name == "prod" || name == "int" || name == "lim" || name == "oint" || name == "iint" || name == "iiint") { push(readBigOp(r, name)); continue; }
            if (name == "land" || name == "wedge") { push(mkName("and", "\\land")); continue; }
            if (name == "lor" || name == "vee") { push(mkName("or", "\\lor")); continue; }
            if (name == "in") { push(mkName("\xe2\x88\x88", "\\in")); continue; }
            if (name == "to") { push(mkName("\xe2\x86\x92", "\\to")); continue; }
            if (name == "ldots" || name == "dots" || name == "cdots") { for (int k = 0; k < 3; ++k) push(mkChar(".", ".")); continue; }
            if (name == "partial") { push(mkName("\xe2\x88\x82", "\\partial")); continue; }
            if (name == "operatorname" || name == "mathrm" || name == "text") {
                r.skipWs();
                std::string nm;
                if (!r.eof() && r.s[r.i] == '{') {
                    size_t k = r.s.find('}', r.i);
                    if (k == std::string::npos) k = r.s.size();
                    for (size_t q = r.i + 1; q < k; ++q) if (!std::isspace(static_cast<unsigned char>(r.s[q])) && r.s[q] != '\\') nm += r.s[q];
                    r.i = std::min(k + 1, r.s.size());
                }
                if (nm == "esc" || nm == "iter") push(readBigOp(r, nm));
                else push(mkName(nm, "\\operatorname{" + nm + "}"));
                continue;
            }
            if (name == "infty") { push(mkName("\xe2\x88\x9e", "\\infty")); continue; }
            if (name == "cdot" || name == "times") { push(mkChar("\xc2\xb7", "\\cdot ")); continue; }
            if (name == "le" || name == "leq") { push(mkChar("\xe2\x89\xa4", "\\le ")); continue; }
            if (name == "ge" || name == "geq") { push(mkChar("\xe2\x89\xa5", "\\ge ")); continue; }
            if (name == "ne" || name == "neq") { push(mkChar("\xe2\x89\xa0", "\\ne ")); continue; }
            if (name == "asin" || name == "acos" || name == "atan") name = "arc" + name.substr(1);
            if (simpleFuncs().count(name)) { push(mkFunc(name)); continue; }
            if (greek().count(name)) { push(mkSym(name)); continue; }
            if (opNames().count(name)) { push(mkName(name, "\\operatorname{" + name + "}")); continue; }
            Elem e;  // unknown command: keep it as is
            e.t = T::Raw;
            e.latex = "\\" + name + " ";
            e.disp = name;
            push(e);
            continue;
        }
        // plain character (UTF-8 sequences are kept together)
        size_t n = 1;
        unsigned char uc = static_cast<unsigned char>(c);
        if (uc >= 0xF0) n = 4; else if (uc >= 0xE0) n = 3; else if (uc >= 0xC0) n = 2;
        std::string ch = r.s.substr(r.i, n);
        r.i += n;
        if (ch == "-") push(mkChar("\xe2\x88\x92", "-"));
        else if (ch == "*") push(mkChar("\xc2\xb7", "\\cdot "));
        else push(mkChar(ch, ch));
    }
    return out;
}
}  // namespace

std::string toLatex(const Seq& s) {
    std::string r;
    for (auto& e : s.el) r += toLatexElem(e);
    return r;
}
Seq fromLatex(const std::string& source) {
    const std::string latex = source.find('&') != std::string::npos ? calc::rewriteCases(source) : source;
    Rd r(latex);
    return readSeq(r, 0);
}

// ================================================================================ Doc ==========
Seq& Doc::seq(const std::vector<std::pair<int, int>>& path) {
    Seq* s = &root;
    for (auto& p : path) s = &s->el[p.first].kids[p.second];
    return *s;
}
const Seq& Doc::seq(const std::vector<std::pair<int, int>>& path) const {
    const Seq* s = &root;
    for (auto& p : path) s = &s->el[p.first].kids[p.second];
    return *s;
}

void Doc::setLatex(const std::string& l) {
    brk = -1;
    root = fromLatex(l);
    c = Caret{};
    c.idx = static_cast<int>(root.el.size());
}
std::string Doc::latex() const { return toLatex(root); }

bool Doc::delSel() {
    if (c.sel < 0 || c.sel == c.idx) { c.sel = -1; return false; }
    Seq& s = cur();
    int a = std::min(c.sel, c.idx), b = std::max(c.sel, c.idx);
    b = std::min<int>(b, s.el.size());
    s.el.erase(s.el.begin() + a, s.el.begin() + b);
    c.idx = a;
    c.sel = -1;
    return true;
}

void Doc::insertElem(Elem e) {
    Seq& s = cur();
    s.el.insert(s.el.begin() + c.idx, std::move(e));
    ++c.idx;
}

void Doc::enterSlot(int ei, int slot, bool atEnd, bool selectContent) {
    c.path.push_back({ei, slot});
    const Seq& s = cur();
    c.idx = atEnd ? static_cast<int>(s.el.size()) : 0;
    c.sel = -1;
    if (selectContent && !s.el.empty()) { c.sel = 0; c.idx = static_cast<int>(s.el.size()); }
}

void Doc::insertScript(T t) {
    insertElem(mkComposite(t, 1));
    enterSlot(c.idx - 1, 0, false, false);
}
void Doc::insertWrapper(T t) { insertScript(t); }

bool Doc::exitParen() { return exitDelim(T::Paren); }
bool Doc::exitDelim(T want) {
    for (int k = static_cast<int>(c.path.size()) - 1; k >= 0; --k) {
        std::vector<std::pair<int, int>> parentPath(c.path.begin(), c.path.begin() + k);
        const Elem& e = seq(parentPath).el[c.path[k].first];
        if (e.t == want) {
            int idx = c.path[k].first + 1;
            c.path = parentPath;
            c.idx = idx;
            c.sel = -1;
            return true;
        }
    }
    return false;
}

void Doc::toggleAbs() {
    if (!c.path.empty()) {
        std::vector<std::pair<int, int>> parentPath(c.path.begin(), c.path.end() - 1);
        if (seq(parentPath).el[c.path.back().first].t == T::Abs) {
            int idx = c.path.back().first + 1;
            c.path = parentPath;
            c.idx = idx;
            return;
        }
    }
    insertWrapper(T::Abs);
}

void Doc::makeFraction() {
    Seq& s = cur();
    int b = c.idx;
    std::vector<Elem> num;
    if (b > 0 && s.el[b - 1].t == T::Paren && !(b > 1 && s.el[b - 2].t == T::Name)) {
        num = s.el[b - 1].kids[0].el;  // (a+b)/ -> fraction with a+b on top
        s.el.erase(s.el.begin() + b - 1);
        --b;
    } else {
        if (b > 0 && s.el[b - 1].t == T::Paren) b -= 1;  // keep the parentheses of f(x)/..
        while (b > 0 && isOperand(s.el[b - 1])) --b;
        if (b > 0 && b < c.idx && s.el[b - 1].t == T::Name && s.el[b - 1].func) --b;  // sin(x)/2
        num.assign(s.el.begin() + b, s.el.begin() + c.idx);
        s.el.erase(s.el.begin() + b, s.el.begin() + c.idx);
    }
    Elem f = mkComposite(T::Frac, 2);
    f.kids[0].el = num;
    s.el.insert(s.el.begin() + b, f);
    c.idx = b + 1;
    enterSlot(b, 1, false, false);
}

// "in" becomes the sign only after a `for` and at the end of the word, so that int, infinity and products i n stay possible
void Doc::convertIn() {
    Seq& s = cur();
    const int i = c.idx, w = i - 2;
    if (w < 0 || !isLetterChar(s.el[w]) || !isLetterChar(s.el[w + 1]) || s.el[w].disp != "i" || s.el[w + 1].disp != "n") return;
    const bool newWord = w == 0 || !isLetterChar(s.el[w - 1]) || (brk == w && brkPath == c.path);
    bool afterFor = false;
    for (int k = 0; k < w; ++k) afterFor = afterFor || s.el[k].latex == "\\operatorname{for}";
    if (!newWord || !afterFor) return;
    s.el.erase(s.el.begin() + w, s.el.begin() + i);
    s.el.insert(s.el.begin() + w, mkName("\xe2\x88\x88", "\\in"));
    c.idx = w + 1;
}

bool Doc::expandWord() {
    Seq& s = cur();
    int i = c.idx, w = i;
    const int wordStart = (brk >= 0 && brk < i && brkPath == c.path) ? brk : 0;
    while (w > wordStart && isLetterChar(s.el[w - 1])) --w;
    if (w == i) return false;
    std::string word;
    for (int k = w; k < i; ++k) word += s.el[k].disp[0];
    if (w > 0 && s.el[w - 1].latex == "\\operatorname{arg}" && (word == "min" || word == "max")) {  // arg + min
        s.el.erase(s.el.begin() + w, s.el.begin() + i);
        s.el[w - 1] = mkName("arg" + word, "\\operatorname{arg" + word + "}");
        c.idx = w;
        return true;
    }
    // sin + h -> sinh
    if (w > 0 && s.el[w - 1].t == T::Name && s.el[w - 1].func) {
        std::string cand = s.el[w - 1].disp + word;
        if (cand == "maximize" || cand == "minimize") {  // max + imize
            s.el.erase(s.el.begin() + w, s.el.begin() + i);
            s.el[w - 1] = mkName(cand, "\\operatorname{" + cand + "}");
            c.idx = w;
            return true;
        }
        if (simpleFuncs().count(cand)) {
            s.el.erase(s.el.begin() + w, s.el.begin() + i);
            s.el[w - 1] = mkFunc(cand);
            c.idx = w;
            return true;
        }
    }
    // erf + c -> erfc, elliptice + inc -> ellipticeinc
    if (w > 0 && s.el[w - 1].t == T::Name && s.el[w - 1].latex.rfind("\\operatorname{", 0) == 0) {
        const std::string cand = s.el[w - 1].disp + word;
        static const std::set<std::string> longer = {"erfc", "lambertwm", "ellipticeinc"};
        if (longer.count(cand)) {
            s.el.erase(s.el.begin() + w, s.el.begin() + i);
            s.el[w - 1] = mkName(cand, "\\operatorname{" + cand + "}");
            c.idx = w;
            return true;
        }
    }
    auto replace = [&](Elem e) {
        s.el.erase(s.el.begin() + w, s.el.begin() + i);
        s.el.insert(s.el.begin() + w, std::move(e));
        c.idx = w + 1;
    };
    std::string key = word;
    if (key == "asin" || key == "acos" || key == "atan") key = "arc" + key.substr(1);
    static const std::set<std::string> typedGreek = {"pi", "tau", "alpha", "beta", "gamma", "delta", "epsilon", "theta",
                                                      "lambda", "sigma", "omega", "phi", "psi", "zeta", "Gamma", "Delta",
                                                      "Theta", "Lambda", "Phi", "Psi", "Omega"};
    if (simpleFuncs().count(key)) { replace(mkFunc(key)); return true; }
    if (typedGreek.count(key)) { replace(mkSym(key)); return true; }
    if (key == "infty" || key == "infinity") { replace(mkName("\xe2\x88\x9e", "\\infty")); return true; }
    static const std::set<std::string> ops = {"mod", "sign", "round", "Re", "Im", "arg", "atan2", "total", "mean", "length",
                                            "median", "dispersion", "stdev", "range", "approx", "for", "sort", "solve", "maximize", "minimize",
                                              "taylor", "maclaurin", "fourier", "dirderiv", "gradient", "levels", "root",
                                              "erf", "erfc", "digamma", "Beta", "besselj", "bessely", "besseli", "polylog", "lambertw",
                                              "lambertwm", "elliptick", "elliptice", "ellipticf", "ellipticeinc", "residue"};
    if (ops.count(key)) { replace(mkName(key, "\\operatorname{" + key + "}")); return true; }
    if (key == "sum" || key == "prod") {
        Elem e = mkBigOp(key);
        e.kids[0] = charsOf("n=1");
        replace(e);
        enterSlot(c.idx - 1, 0, true, true);
        return true;
    }
    if (key == "and" || key == "or") { replace(mkName(key, key == "and" ? "\\land" : "\\lor")); return true; }
    if (key == "oint" || key == "iint" || key == "iiint") {  // the caret goes to the path or the region
        replace(mkBigOp(key));
        enterSlot(c.idx - 1, 0, false, false);
        return true;
    }
    if (key == "nabla") { replace(mkName("\xe2\x88\x87", "\\nabla")); return true; }
    if (key == "int") {  // integral sign with limits 0 and 1; caret in the lower limit
        Elem e = mkBigOp("int");
        e.kids[0] = charsOf("0");
        e.kids[1] = charsOf("1");
        replace(e);
        enterSlot(c.idx - 1, 0, true, true);
        return true;
    }
    if (key == "lim") {  // lim with x -> 0 prefilled and selected
        Elem e = mkBigOp("lim");
        e.kids[0].el = {mkChar("x", "x"), mkName("\xe2\x86\x92", "\\to"), mkChar("0", "0")};
        replace(e);
        enterSlot(c.idx - 1, 0, true, true);
        return true;
    }
    if (key.size() == 3 && std::isalpha(static_cast<unsigned char>(key[2])) &&
        ((key[0] == 'd' && key[1] == 'd') || (key[0] == 'p' && key[1] == 'd'))) {  // ddx -> d/dx, pdx -> partial/partial x
        const bool part = key[0] == 'p';
        auto d = [&]() { return part ? mkName("\xe2\x88\x82", "\\partial") : mkChar("d", "d"); };
        Elem f = mkComposite(T::Frac, 2);
        f.kids[0].el = {d()};
        f.kids[1].el = {d(), mkChar(std::string(1, key[2]), std::string(1, key[2]))};
        replace(f);  // caret ends right after the fraction: type the function to differentiate
        return true;
    }
    if (key == "iter" || key == "esc") {
        Elem e = mkBigOp(key);
        e.kids[0] = charsOf(key == "esc" ? "w=0" : "w=z");
        e.kids[1] = charsOf(key == "esc" ? "200" : "20");
        replace(e);
        int at = c.idx - 1;
        s.el.insert(s.el.begin() + c.idx, mkComposite(T::Paren, 1));  // the body: ( )
        enterSlot(at, 0, true, true);
        return true;
    }
    if (key == "system") { replace(mkComposite(T::System, 2)); enterSlot(c.idx - 1, 0, false, false); return true; }
    if (key == "sqrt") { replace(mkComposite(T::Sqrt, 1)); enterSlot(c.idx - 1, 0, false, false); return true; }
    if (key == "frac") { replace(mkComposite(T::Frac, 2)); enterSlot(c.idx - 1, 0, false, false); return true; }
    if (key == "abs") { replace(mkComposite(T::Abs, 1)); enterSlot(c.idx - 1, 0, false, false); return true; }
    if (key == "floor") { replace(mkComposite(T::Floor, 1)); enterSlot(c.idx - 1, 0, false, false); return true; }
    if (key == "ceil") { replace(mkComposite(T::Ceil, 1)); enterSlot(c.idx - 1, 0, false, false); return true; }
    if (key == "conj") { replace(mkComposite(T::Over, 1)); enterSlot(c.idx - 1, 0, false, false); return true; }
    // a long Greek name at the end of a run of letters: atheta -> a, theta (not for short names like pi, so spiral stays spiral)
    for (int len = std::min<int>(i - w, 8); len >= 4; --len) {
        std::string suffix = word.substr(word.size() - len);
        if (typedGreek.count(suffix)) {
            int w2 = i - len;
            s.el.erase(s.el.begin() + w2, s.el.begin() + i);
            s.el.insert(s.el.begin() + w2, mkSym(suffix));
            c.idx = w2 + 1;
            return true;
        }
    }
    return false;
}

void Doc::typeChar(char ch) {
    delSel();
    switch (ch) {
        case ' ': convertIn(); brk = c.idx; brkPath = c.path; return;
        case '\\': return;
        case '^': insertScript(T::Sup); return;
        case '_': insertScript(T::Sub); return;
        case '/': makeFraction(); return;
        case '(': insertWrapper(T::Paren); return;
        case '{': insertWrapper(T::Brace); return;
        case '[': convertIn(); insertWrapper(T::Bracket); return;
        case ']':
            if (!exitDelim(T::Bracket)) insertElem(mkChar("]", "]"));
            return;
        case '}': exitDelim(T::Brace); return;
        case ')':
            if (!exitParen()) insertElem(mkChar(")", ")"));
            return;
        case '|': toggleAbs(); return;
        case '*': insertElem(mkChar("\xc2\xb7", "\\cdot ")); return;
        case '-': insertElem(mkChar("\xe2\x88\x92", "-")); return;
        case '>': {
            Seq& sq = cur();
            if (c.idx > 0 && sq.el[c.idx - 1].t == T::Char && sq.el[c.idx - 1].latex == "-") {  // -> becomes an arrow (limits)
                sq.el[c.idx - 1] = mkName("\xe2\x86\x92", "\\to");
                return;
            }
            insertElem(mkChar(">", ">"));
            return;
        }
        case '=': {
            Seq& s = cur();
            if (c.idx > 0 && s.el[c.idx - 1].t == T::Char && (s.el[c.idx - 1].disp == "<" || s.el[c.idx - 1].disp == ">")) {
                bool lt = s.el[c.idx - 1].disp == "<";
                s.el[c.idx - 1] = lt ? mkChar("\xe2\x89\xa4", "\\le ") : mkChar("\xe2\x89\xa5", "\\ge ");
            } else insertElem(mkChar("=", "="));
            return;
        }
        default: break;
    }
    if (static_cast<unsigned char>(ch) < 32) return;
    insertElem(mkChar(std::string(1, ch), std::string(1, ch)));
    if (std::isalpha(static_cast<unsigned char>(ch))) expandWord();
}

void Doc::typeCodepoint(const std::string& u8) {
    delSel();
    static const std::map<std::string, std::pair<std::string, std::string>> m = {
        {"\xcf\x80", {"\xcf\x80", "\\pi"}}, {"\xce\xb8", {"\xce\xb8", "\\theta"}}, {"\xcf\x84", {"\xcf\x84", "\\tau"}},
        {"\xc2\xb7", {"\xc2\xb7", "\\cdot "}}, {"\xc3\x97", {"\xc2\xb7", "\\cdot "}}, {"\xe2\x88\x92", {"\xe2\x88\x92", "-"}},
        {"\xe2\x89\xa4", {"\xe2\x89\xa4", "\\le "}}, {"\xe2\x89\xa5", {"\xe2\x89\xa5", "\\ge "}}};
    auto it = m.find(u8);
    if (it != m.end()) {
        if (it->second.second[0] == '\\' && it->second.second.size() > 2 && std::isalpha(static_cast<unsigned char>(it->second.second[1])) && it->second.second.find(' ') == std::string::npos) {
            std::string nm = it->second.second.substr(1);
            insertElem(mkSym(nm));
        } else insertElem(mkChar(it->second.first, it->second.second));
    } else insertElem(mkChar(u8, u8));
}

void Doc::typeText(const std::string& u8) {
    for (size_t i = 0; i < u8.size();) {
        unsigned char uc = static_cast<unsigned char>(u8[i]);
        size_t n = uc >= 0xF0 ? 4 : uc >= 0xE0 ? 3 : uc >= 0xC0 ? 2 : 1;
        if (n == 1) typeChar(u8[i]);
        else typeCodepoint(u8.substr(i, n));
        i += n;
    }
}

void Doc::backspace() {
    brk = -1;
    if (delSel()) return;
    Seq& s = cur();
    if (c.idx > 0) {
        Elem& e = s.el[c.idx - 1];
        if (isComposite(e) && !allEmpty(e)) {
            c.path.push_back({c.idx - 1, static_cast<int>(e.kids.size()) - 1});
            c.idx = static_cast<int>(cur().el.size());
        } else {
            s.el.erase(s.el.begin() + c.idx - 1);
            --c.idx;
        }
        return;
    }
    if (c.path.empty()) return;
    auto [ei, slot] = c.path.back();
    std::vector<std::pair<int, int>> parentPath(c.path.begin(), c.path.end() - 1);
    Seq& parentSeq = seq(parentPath);
    Elem& owner = parentSeq.el[ei];
    if (owner.t == T::System && owner.kids[slot].el.empty() && owner.kids.size() > 1 && !allEmpty(owner)) {  // remove the empty row
        owner.kids.erase(owner.kids.begin() + slot);
        c.path.back().second = std::max(slot - 1, 0);
        c.idx = slot > 0 ? static_cast<int>(cur().el.size()) : 0;
        return;
    }
    if (allEmpty(parentSeq.el[ei])) {  // backspace in a completely empty fraction / sum / root ... deletes it
        parentSeq.el.erase(parentSeq.el.begin() + ei);
        c.path = parentPath;
        c.idx = ei;
        return;
    }
    if (slot > 0) {
        c.path.back().second = slot - 1;
        c.idx = static_cast<int>(cur().el.size());
        return;
    }
    c.path = parentPath;
    c.idx = ei;
}

void Doc::del() {
    if (delSel()) return;
    Seq& s = cur();
    if (c.idx >= static_cast<int>(s.el.size())) return;
    Elem& e = s.el[c.idx];
    if (isComposite(e) && !allEmpty(e)) { enterSlot(c.idx, 0, false, false); return; }
    s.el.erase(s.el.begin() + c.idx);
}

void Doc::left(bool shift) {
    brk = -1;
    if (shift) {
        if (c.sel < 0) c.sel = c.idx;
        if (c.idx > 0) --c.idx;
        return;
    }
    if (c.sel >= 0) { c.idx = std::min(c.sel, c.idx); c.sel = -1; return; }
    Seq& s = cur();
    if (c.idx > 0) {
        const Elem& e = s.el[c.idx - 1];
        if (isComposite(e)) {
            c.path.push_back({c.idx - 1, static_cast<int>(e.kids.size()) - 1});
            c.idx = static_cast<int>(cur().el.size());
        } else --c.idx;
        return;
    }
    if (c.path.empty()) return;
    auto [ei, slot] = c.path.back();
    if (slot > 0) {
        c.path.back().second = slot - 1;
        c.idx = static_cast<int>(cur().el.size());
    } else {
        c.path.pop_back();
        c.idx = ei;
    }
}

void Doc::right(bool shift) {
    if (shift) {
        if (c.sel < 0) c.sel = c.idx;
        if (c.idx < static_cast<int>(cur().el.size())) ++c.idx;
        return;
    }
    if (c.sel >= 0) { c.idx = std::max(c.sel, c.idx); c.sel = -1; return; }
    Seq& s = cur();
    if (c.idx < static_cast<int>(s.el.size())) {
        if (isComposite(s.el[c.idx])) { c.path.push_back({c.idx, 0}); c.idx = 0; }
        else ++c.idx;
        return;
    }
    if (c.path.empty()) return;
    auto [ei, slot] = c.path.back();
    std::vector<std::pair<int, int>> parentPath(c.path.begin(), c.path.end() - 1);
    const Elem& parent = seq(parentPath).el[ei];
    if (slot + 1 < static_cast<int>(parent.kids.size())) { c.path.back().second = slot + 1; c.idx = 0; }
    else { c.path = parentPath; c.idx = ei + 1; }
}

void Doc::up() {
    c.sel = -1;
    if (c.path.empty()) return;
    auto [ei, slot] = c.path.back();
    std::vector<std::pair<int, int>> parentPath(c.path.begin(), c.path.end() - 1);
    const Elem& parent = seq(parentPath).el[ei];
    if (parent.t == T::System && slot > 0) {
        c.path.back().second = slot - 1;
        c.idx = std::min<int>(c.idx, cur().el.size());
    } else if ((parent.t == T::Frac && slot == 1) || (parent.t == T::BigOp && slot == 0 && parent.kids.size() > 1)) {
        int keep = c.idx;
        c.path.back().second = parent.t == T::Frac ? 0 : 1;
        c.idx = std::min<int>(keep, cur().el.size());
    } else if (parent.t == T::Sub) {
        c.path = parentPath;
        c.idx = ei + 1;
    }
}
void Doc::down() {
    c.sel = -1;
    if (c.path.empty()) return;
    auto [ei, slot] = c.path.back();
    std::vector<std::pair<int, int>> parentPath(c.path.begin(), c.path.end() - 1);
    const Elem& parent = seq(parentPath).el[ei];
    if (parent.t == T::System && slot + 1 < static_cast<int>(parent.kids.size())) {
        c.path.back().second = slot + 1;
        c.idx = std::min<int>(c.idx, cur().el.size());
    } else if ((parent.t == T::Frac && slot == 0) || (parent.t == T::BigOp && slot == 1)) {
        int keep = c.idx;
        c.path.back().second = parent.t == T::Frac ? 1 : 0;
        c.idx = std::min<int>(keep, cur().el.size());
    } else if (parent.t == T::Sup) {
        c.path = parentPath;
        c.idx = ei + 1;
    }
}

bool Doc::newRow() {
    for (int k = static_cast<int>(c.path.size()) - 1; k >= 0; --k) {
        std::vector<std::pair<int, int>> parentPath(c.path.begin(), c.path.begin() + k);
        Elem& e = seq(parentPath).el[c.path[k].first];
        if (e.t != T::System) continue;
        const int slot = c.path[k].second + 1;
        e.kids.insert(e.kids.begin() + slot, Seq{});
        c.path.resize(k + 1);
        c.path[k].second = slot;
        c.idx = 0;
        c.sel = -1;
        return true;
    }
    return false;
}

void Doc::tab() {
    c.sel = -1;
    if (c.path.empty()) return;
    auto [ei, slot] = c.path.back();
    std::vector<std::pair<int, int>> parentPath(c.path.begin(), c.path.end() - 1);
    const Elem& parent = seq(parentPath).el[ei];
    if (slot + 1 < static_cast<int>(parent.kids.size())) {
        c.path.back().second = slot + 1;
        c.idx = 0;
        const Seq& s = cur();
        if (!s.el.empty()) { c.sel = 0; c.idx = static_cast<int>(s.el.size()); }
        return;
    }
    c.path = parentPath;
    c.idx = ei + 1;
    Seq& s = cur();
    if (c.idx < static_cast<int>(s.el.size()) && s.el[c.idx].t == T::Paren && s.el[c.idx].kids[0].el.empty()) enterSlot(c.idx, 0, false, false);
}

void Doc::home() { c.sel = -1; c.idx = 0; }
void Doc::end() { c.sel = -1; c.idx = static_cast<int>(cur().el.size()); }
void Doc::selectAll() {
    c.path.clear();
    c.sel = 0;
    c.idx = static_cast<int>(root.el.size());
}

std::string Doc::selectedLatex() const {
    if (c.sel < 0 || c.sel == c.idx) return "";
    const Seq& s = cur();
    int a = std::min(c.sel, c.idx), b = std::min<int>(std::max(c.sel, c.idx), s.el.size());
    Seq part;
    part.el.assign(s.el.begin() + a, s.el.begin() + b);
    return toLatex(part);
}

void Doc::insertLatex(const std::string& l) {
    delSel();
    Seq part = fromLatex(l);
    Seq& s = cur();
    s.el.insert(s.el.begin() + c.idx, part.el.begin(), part.el.end());
    c.idx += static_cast<int>(part.el.size());
}
}  // namespace mathedit
