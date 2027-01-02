// LaTeX math subset -> AST.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <unordered_map>

#include "calc.hpp"
#include "cases.hpp"

namespace calc {

NodeP mk(K k, std::vector<NodeP> a, const std::string& name, double num) {
    auto n = std::make_shared<Node>(k);
    n->a = std::move(a);
    n->name = name;
    n->num = num;
    if (k == K::Var) n->id = intern(name);
    return n;
}

int intern(const std::string& s) {
    static std::unordered_map<std::string, int> m;
    auto it = m.find(s);
    if (it != m.end()) return it->second;
    int id = static_cast<int>(m.size());
    m[s] = id;
    return id;
}

namespace {
const char* kFuncNames[F_COUNT] = {"sin", "cos", "tan", "sec", "csc", "cot", "asin", "acos", "atan", "sinh", "cosh",
                                   "tanh", "asinh", "acosh", "atanh", "exp", "ln", "log", "sqrt", "abs", "re", "im",
                                   "arg", "conj", "floor", "ceil", "round", "sign", "gamma", "zeta", "mod", "min",
                                   "max", "atan2", "erf", "erfc", "digamma", "Beta", "besselj", "bessely", "besseli",
                                   "polylog", "lambertw", "lambertwm", "elliptick", "elliptice", "ellipticf", "ellipticeinc"};
int arity(int f) {
    const bool two = f == F_MOD || f == F_MIN || f == F_MAX || f == F_ATAN2 || f == F_BETA || f == F_BESSELJ || f == F_BESSELY ||
                     f == F_BESSELI || f == F_POLYLOG || f == F_ELLIPF || f == F_ELLIPEINC;
    return two ? 2 : 1;
}

const std::map<std::string, std::string>& aliases() {
    static const std::map<std::string, std::string> m = {
        {"arcsin", "asin"}, {"arccos", "acos"}, {"arctan", "atan"}, {"Re", "re"},     {"Im", "im"},
        {"Arg", "arg"},     {"sgn", "sign"},    {"Gamma", "gamma"}, {"Zeta", "zeta"}, {"arsinh", "asinh"},
        {"arcosh", "acosh"}, {"artanh", "atanh"}, {"lg", "log"},    {"mod", "mod"}};
    return m;
}
const std::set<std::string>& greek() {
    static const std::set<std::string> s = {"alpha", "beta",  "gamma",  "delta", "epsilon", "varepsilon", "eta",
                                            "theta", "vartheta", "iota", "kappa", "lambda", "mu",  "nu",
                                            "xi",    "rho",   "sigma",  "phi",   "varphi", "chi", "psi",
                                            "omega", "Delta", "Theta",  "Lambda", "Xi",   "Phi", "Psi", "Omega"};
    return s;
}

enum class T { Num, Id, Cmd, Sym, End };
struct Tok {
    T t = T::End;
    std::string s;
    double v = 0;
    int pos = 0;
};

bool isL(char c) { return std::isalpha(static_cast<unsigned char>(c)) != 0; }

std::vector<Tok> lex(const std::string& source) {
    const std::string s = rewriteCases(source);
    std::vector<Tok> out;
    size_t i = 0, n = s.size();
    while (i < n) {
        char c = s[i];
        if (std::isspace(static_cast<unsigned char>(c))) { ++i; continue; }
        Tok t;
        t.pos = static_cast<int>(i);
        if (std::isdigit(static_cast<unsigned char>(c)) ||
            (c == '.' && i + 1 < n && std::isdigit(static_cast<unsigned char>(s[i + 1])))) {
            size_t j = i;
            while (j < n && (std::isdigit(static_cast<unsigned char>(s[j])) || (s[j] == '.' && !(j + 1 < n && s[j + 1] == '.')))) ++j;  // 1...10
            t.t = T::Num;
            t.s = s.substr(i, j - i);
            t.v = std::strtod(t.s.c_str(), nullptr);
            i = j;
        } else if (s.compare(i, 3, "...") == 0) {
            t.t = T::Sym;
            t.s = "...";
            i += 3;
        } else if (isL(c)) {
            t.t = T::Id;
            t.s = std::string(1, c);
            ++i;
        } else if (c == '\\') {
            ++i;
            if (i >= n) throw ParseError("dangling backslash", static_cast<int>(i));
            if (isL(s[i])) {
                size_t j = i;
                while (j < n && isL(s[j])) ++j;
                std::string name = s.substr(i, j - i);
                i = j;
                if (name == "left" || name == "right" || name == "big" || name == "Big" || name == "bigg" ||
                    name == "Bigg") {
                    if (i < n && s[i] == '.') ++i;
                    continue;
                }
                if (name == "operatorname" || name == "mathrm" || name == "text" || name == "mathit" ||
                    name == "mathbf") {
                    while (i < n && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
                    if (i >= n || s[i] != '{') throw ParseError("expected { after \\" + name, static_cast<int>(i));
                    size_t k = s.find('}', i);
                    if (k == std::string::npos) throw ParseError("missing }", static_cast<int>(i));
                    std::string inner;
                    for (size_t q = i + 1; q < k; ++q)
                        if (!std::isspace(static_cast<unsigned char>(s[q])) && s[q] != '\\') inner += s[q];
                    i = k + 1;
                    t.t = T::Cmd;
                    t.s = inner;
                } else if (name == "ldots" || name == "dots" || name == "cdots") {
                    t.t = T::Sym;
                    t.s = "...";
                } else if (name == "lvert" || name == "rvert" || name == "vert") {
                    t.t = T::Sym;
                    t.s = "|";
                } else {
                    t.t = T::Cmd;
                    t.s = name;
                }
            } else {
                char d = s[i++];
                if (d == ',' || d == ';' || d == '!' || d == ':' || d == ' ' || d == '>') continue;
                if (d == '{' || d == '}') {  // \{ \} : braces of piecewise definitions and domain restrictions
                    t.t = T::Sym;
                    t.s = d == '{' ? "\\{" : "\\}";
                } else
                    throw ParseError(std::string("unsupported \\") + d, t.pos);
            }
        } else if (c != 0 && std::strchr("+-*/^_()[]{}|,=<>!:'", c)) {
            t.t = T::Sym;
            t.s = std::string(1, c);
            ++i;
        } else {
            throw ParseError(std::string("unexpected character '") + c + "'", static_cast<int>(i));
        }
        out.push_back(t);
    }
    Tok e;
    e.t = T::End;
    e.pos = static_cast<int>(n);
    out.push_back(e);
    return out;
}

class Parser {
public:
    Parser(std::vector<Tok> t, const Context& c) : t_(std::move(t)), ctx_(c) {}
    size_t p_ = 0;

    [[noreturn]] void err(const std::string& m) const { throw ParseError(m, cur().pos); }
    const Tok& cur() const { return t_[p_]; }
    bool isSym(const char* s) const { return cur().t == T::Sym && cur().s == s; }
    bool isCmd(const char* s) const { return cur().t == T::Cmd && cur().s == s; }
    bool acceptSym(const char* s) {
        if (isSym(s)) { ++p_; return true; }
        return false;
    }
    void expectSym(const char* s) {
        if (!acceptSym(s)) err(std::string("expected '") + s + "'");
    }
    void expectEnd() const {
        if (cur().t != T::End) err("unexpected '" + (cur().s.empty() ? std::string("?") : cur().s) + "'");
    }

    std::string peekRelOp() const {
        if (isSym("=")) return "=";
        if (isSym("<")) return "<";
        if (isSym(">")) return ">";
        if (isCmd("le") || isCmd("leq")) return "<=";
        if (isCmd("ge") || isCmd("geq")) return ">=";
        if (isCmd("ne") || isCmd("neq")) return "!=";
        return "";
    }
    std::string takeRelOp() {
        std::string op = peekRelOp();
        if (op.empty()) return op;
        ++p_;
        if ((op == "<" || op == ">") && isSym("=")) { ++p_; op += "="; }
        return op;
    }

    // ---- piecewise definitions and domain restrictions ------------------------------------------------------------
    // comparison chain a<x<b (And of Rel) or a plain expression when there is no comparison
    NodeP condOrExpr() {
        NodeP l = additive(), res;
        for (;;) {
            std::string op = takeRelOp();
            if (op.empty()) break;
            NodeP r = additive();
            NodeP rel = mk(K::Rel, {l, r}, op);
            res = res ? mk(K::And, {res, rel}) : rel;
            l = r;
        }
        return res ? res : l;
    }
    NodeP condition() {
        NodeP c = condOrExpr();
        if (c->k != K::Rel && c->k != K::And) err("expected a comparison such as x<5");
        return c;
    }
    // expr\{cond, cond\}: the expression exists only where all conditions hold (NaN elsewhere)
    NodeP restrict(const NodeP& e) {
        expectSym("\\{");
        NodeP c = anyCondition();
        while (acceptSym(",")) c = mk(K::And, {c, anyCondition()});
        expectSym("\\}");
        auto wrap = [&](const NodeP& v) { return mk(K::Piece, {c, v}); };
        if (e->k == K::Rel) {
            NodeP l = e->a[0], r = e->a[1];
            if (e->name == "=" && l->k == K::Var && l->name == "y") r = wrap(r);  // explicit curve y=f(x): keep y on the left
            else { l = wrap(l); r = wrap(r); }                                       // implicit curves and inequalities
            return mk(K::Rel, {l, r}, e->name);
        }
        if (e->k == K::Tuple) {
            std::vector<NodeP> k;
            for (auto& x : e->a) k.push_back(wrap(x));
            return mk(K::Tuple, k);
        }
        return wrap(e);
    }

    NodeP relation() {
        NodeP l = additive();
        std::string op = takeRelOp();
        NodeP res = l;
        if (!op.empty()) {
            NodeP r = additive();
            res = mk(K::Rel, {l, r}, op);
            for (std::string o2 = takeRelOp(); !o2.empty(); o2 = takeRelOp()) {  // chain 1<x<2
                NodeP r2 = additive();
                res = mk(K::And, {res, mk(K::Rel, {r, r2}, o2)});
                r = r2;
            }
        }
        if (isSym("\\{")) res = restrict(res);
        return res;
    }

    // ---- systems: relations joined by ',' / \land (all hold) and \lor (any holds); "and" binds tighter than "or"
    static bool isLogic(const NodeP& n) { return n->k == K::Rel || n->k == K::And || n->k == K::Or || n->k == K::Goal; }
    bool takeAnd() {
        if (acceptSym(",")) return true;
        if (isCmd("land") || isCmd("wedge")) { ++p_; return true; }
        return false;
    }
    bool takeOr() {
        if (isCmd("lor") || isCmd("vee")) { ++p_; return true; }
        return false;
    }
    NodeP systemAll() {
        NodeP a = relation();
        while (takeAnd()) {
            NodeP b = relation();
            if (!isLogic(a) || !isLogic(b)) err("expected an equation or inequality on both sides of ',' / and");
            a = mk(K::And, {a, b});
        }
        return a;
    }
    NodeP system() {
        NodeP a = systemAll();
        while (takeOr()) {
            NodeP b = systemAll();
            if (!isLogic(a) || !isLogic(b)) err("expected an equation or inequality on both sides of or");
            a = mk(K::Or, {a, b});
        }
        return a;
    }
    NodeP anyCondition() {  // inside {...}: conditions joined with and / or
        NodeP c = condition();
        while (isCmd("land") || isCmd("wedge")) { ++p_; c = mk(K::And, {c, condition()}); }
        while (takeOr()) {
            NodeP d = condition();
            while (isCmd("land") || isCmd("wedge")) { ++p_; d = mk(K::And, {d, condition()}); }
            c = mk(K::Or, {c, d});
        }
        return c;
    }

    NodeP additive() {
        NodeP l = term();
        for (;;) {
            if (acceptSym("+")) l = mk(K::Add, {l, term()});
            else if (acceptSym("-")) l = mk(K::Sub, {l, term()});
            else break;
        }
        return l;
    }

    bool atStop() const { return !stops_.empty() && p_ == stops_.back(); }  // the `d` of an integral's dx

    bool startsFactor() const {
        if (atStop()) return false;
        const Tok& k = cur();
        if (k.t == T::Num || k.t == T::Id) return true;
        if (k.t == T::Sym) return k.s == "(" || (k.s == "|" && absDepth_ == 0);
        if (k.t == T::Cmd) {
            static const std::set<std::string> no = {"cdot", "times", "div", "le", "leq", "ge", "geq",
                                                     "ne",   "neq",   "rfloor", "rceil", "to", "land", "lor", "wedge", "vee", "for", "in"};
            return !no.count(k.s);
        }
        return false;
    }

    NodeP term() {
        NodeP l = unary();
        for (;;) {
            if (acceptSym("*") || isCmd("cdot") || isCmd("times")) {
                if (cur().t == T::Cmd) ++p_;
                l = mk(K::Mul, {l, unary()}, "exp");
            } else if (acceptSym("/") || isCmd("div")) {
                if (cur().t == T::Cmd && cur().s == "div") ++p_;
                l = mk(K::Div, {l, unary()});
            } else if (startsFactor()) {
                l = mk(K::Mul, {l, power()}, "imp");
            } else break;
        }
        return l;
    }

    NodeP unary() {
        if (acceptSym("-")) return mk(K::Neg, {unary()});
        if (acceptSym("+")) return unary();
        return power();
    }

    NodeP power() {
        NodeP base = postfix();
        if (acceptSym("^")) {
            NodeP r = mk(K::Pow, {base, expoArg()});
            while (acceptSym("!")) r = mk(K::Fact, {r});
            return r;
        }
        return base;
    }

    NodeP expoArg() {
        if (acceptSym("-")) return mk(K::Neg, {expoArg()});
        NodeP e;
        if (isSym("{")) e = group();
        else e = postfix();
        if (acceptSym("^")) e = mk(K::Pow, {e, expoArg()});
        return e;
    }

    NodeP postfix() {
        NodeP e = primary();
        for (;;) {
            if (acceptSym("!")) e = mk(K::Fact, {e});
            else if (acceptSym("[")) {  // L[2], L[[1,3]], L[2...4], L[L>2]
                const size_t save = p_;
                if (!isSym("[") && !isSym("]") && !isSym("...")) {
                    NodeP c = condOrExpr();
                    if ((c->k == K::Rel || c->k == K::And) && acceptSym("]")) { e = mk(K::Index, {e, c}); continue; }
                    p_ = save;
                }
                NodeP i = list();
                if (i->k == K::List && i->a.size() == 1) i = i->a[0];
                e = mk(K::Index, {e, i});
            } else return e;
        }
    }

    NodeP group() {
        expectSym("{");
        NodeP e = additive();
        expectSym("}");
        return e;
    }

    // optional subscript after a name: _1, _n, _{12}  ->  "_12"
    std::string subscriptSuffix() {
        if (!isSym("_")) return "";
        ++p_;
        std::string sub;
        if (acceptSym("{")) {
            while (!isSym("}")) {
                if (cur().t == T::End) err("missing }");
                sub += cur().s;
                ++p_;
            }
            ++p_;
        } else {
            sub = cur().s;
            ++p_;
        }
        return "_" + sub;
    }
    // identifier with optional subscript (x_1, a_{12})
    std::string identName() {
        std::string name = cur().s;
        ++p_;
        return name + subscriptSuffix();
    }

    std::vector<NodeP> argList() {
        std::vector<NodeP> args;
        expectSym("(");
        args.push_back(additive());
        while (acceptSym(",")) args.push_back(additive());
        expectSym(")");
        return args;
    }

    bool startsPlainFactor() const {
        if (atStop()) return false;
        const Tok& k = cur();
        if (k.t == T::Num || k.t == T::Id) return true;
        if (k.t == T::Sym) return k.s == "(";
        if (k.t == T::Cmd) {
            if (k.s == "frac" || k.s == "dfrac" || k.s == "sqrt" || k.s == "pi" || k.s == "tau" ||
                k.s == "infty" || k.s == "overline" || greek().count(k.s))
                return true;
        }
        return false;
    }

    // [a, b, c], [a...b] or [a, b...c]; commas next to the dots are optional
    NodeP list() {
        std::vector<NodeP> items;
        if (acceptSym("]")) return mk(K::List, items);
        items.push_back(additive());
        if (isCmd("for")) {  // [body for k \in source]
            ++p_;
            if (!isDiffVar()) err("write [ ... for k \\in [1...5]]");
            const std::string var = binderName();
            if (!isCmd("in")) err("expected \\in after the variable of `for`");
            ++p_;
            NodeP source = additive();
            std::vector<std::pair<std::string, NodeP>> loops{{var, source}};
            while (acceptSym(",")) {  // for i \in A, j \in B
                if (!isDiffVar()) err("expected a variable after ','");
                const std::string next = binderName();
                if (!isCmd("in")) err("expected \\in after the variable");
                ++p_;
                loops.push_back({next, additive()});
            }
            expectSym("]");
            NodeP f = mk(K::For, {items[0], loops.back().second}, loops.back().first);
            for (size_t k = loops.size() - 1; k-- > 0;) f = mk(K::For, {f, loops[k].second}, loops[k].first, 1);
            return f;
        }
        for (;;) {
            if (acceptSym("...")) {
                if (items.size() > 2) err("write a range as [1...10] or [1,3...9]");
                acceptSym(",");
                items.push_back(additive());
                expectSym("]");
                return mk(K::Range, items);
            }
            if (!acceptSym(",")) break;
            if (!isSym("...")) items.push_back(additive());
        }
        expectSym("]");
        return mk(K::List, items);
    }

    NodeP monomialArg() {
        NodeP l = power();
        while (startsPlainFactor()) l = mk(K::Mul, {l, power()}, "imp");
        return l;
    }

    NodeP funcApp(std::string name) {
        auto al = aliases().find(name);
        if (al != aliases().end()) name = al->second;
        NodeP expo;
        if (acceptSym("^")) expo = expoArg();
        NodeP base;
        if (name == "log" && acceptSym("_")) {
            if (isSym("{")) base = group();
            else base = postfix();
        }
        std::vector<NodeP> args;
        if (isSym("(")) args = argList();
        else args.push_back(monomialArg());
        int id = funcId(name);
        if (id < 0) err("unknown function '" + name + "'");
        if (id == F_ROUND && args.size() == 2) {  // round(x, n): n decimal places
            NodeP scale = mk(K::Pow, {mk(K::Num, {}, "", 10.0), args[1]});
            NodeP r = mk(K::Func, {mk(K::Mul, {args[0], scale})}, "round");
            r->id = F_ROUND;
            NodeP q = mk(K::Div, {r, scale});
            return expo ? mk(K::Pow, {q, expo}) : q;
        }
        if ((id == F_MIN || id == F_MAX) && args.size() != 2 && !expo && !base)  // min of a list, or of many numbers
            return mk(K::Reduce, {args.size() == 1 ? args[0] : mk(K::List, args)}, name);
        if (base) args.push_back(base);
        if (static_cast<int>(args.size()) != arity(id) + ((base && id == F_LOG) ? 1 : 0))
            err("function '" + name + "' expects " + std::to_string(arity(id)) + " argument(s)");
        NodeP f = mk(K::Func, args, name);
        f->id = id;
        if (expo) {
            int one = 0;
            bool inv = expo->k == K::Neg && intLiteral(*expo->a[0], one) && one == 1;
            if (inv && (id == F_SIN || id == F_COS || id == F_TAN || id == F_SINH || id == F_COSH || id == F_TANH)) {
                std::string inv_name = std::string("a") + name;
                NodeP g = mk(K::Func, f->a, inv_name);
                g->id = funcId(inv_name);
                return g;
            }
            return mk(K::Pow, {f, expo});
        }
        return f;
    }

    NodeP bigOp(K kind, const std::string& label) {
        if (!acceptSym("_")) err("expected _{var=...} after \\" + label);
        expectSym("{");
        if (cur().t != T::Id) err("expected a variable name");
        std::string var = identName();
        expectSym("=");
        NodeP lo = additive();
        expectSym("}");
        if (!acceptSym("^")) err("expected ^{...} after \\" + label);
        NodeP hi;
        if (isSym("{")) hi = group();
        else hi = postfix();
        NodeP body = term();
        NodeP n = mk(kind, {lo, hi, body}, var);
        return n;
    }

    // ---- calculus notation -----------------------------------------------------------------------------------------
    int readOrder() {  // 2 or {2}
        bool br = acceptSym("{");
        if (cur().t != T::Num) return 0;
        int v = static_cast<int>(cur().v);
        ++p_;
        if (br && !acceptSym("}")) return 0;
        return v;
    }
    std::string binderName() {  // a variable after d / \partial / \int: x, x_1, \theta
        if (cur().t == T::Id) return identName();
        std::string nm = cur().s;
        ++p_;
        return nm + subscriptSuffix();
    }
    bool isDiffVar() const { return cur().t == T::Id || (cur().t == T::Cmd && greek().count(cur().s)); }

    // after "\frac": {d}{dx}, {d^2}{dx^2}, {\partial}{\partial x} ... followed by the differentiated term
    bool tryDerivative(NodeP& out) {
        const size_t save = p_;
        auto kindAt = [&]() { return (cur().t == T::Id && cur().s == "d") ? 1 : isCmd("partial") ? 2 : 0; };
        auto no = [&]() { p_ = save; return false; };
        if (!acceptSym("{")) return no();
        int kind = kindAt();
        if (!kind) return no();
        ++p_;
        int order = 1;
        if (acceptSym("^")) { order = readOrder(); if (order < 1) return no(); }
        if (!acceptSym("}") || !acceptSym("{")) return no();
        if (kindAt() != kind) return no();
        ++p_;
        if (!isDiffVar()) return no();
        std::string var = binderName();
        int order2 = 1;
        if (acceptSym("^")) { order2 = readOrder(); if (order2 < 1) return no(); }
        if (!acceptSym("}")) return no();
        if (order2 != order) err("the orders in d^n / dx^m do not match");
        NodeP body = term();
        out = mk(K::Deriv, {body}, var, order);
        return true;
    }

    // \int_{a}^{b} f(x) \, dx
    NodeP integral() {
        if (!acceptSym("_")) err("write limits: \\int_{a}^{b} f(x)\\,dx  (indefinite integrals are not supported; use \\int_{0}^{x})");
        NodeP lo = isSym("{") ? group() : postfix();
        if (!acceptSym("^")) err("expected ^{...} upper limit after \\int_{...}");
        NodeP hi = isSym("{") ? group() : postfix();
        int depth = 0, nested = 0;
        size_t k = t_.size();
        for (size_t i = p_; i + 1 < t_.size(); ++i) {  // find our differential: first d<var> at bracket depth 0, skipping those of nested integrals
            const Tok& t = t_[i];
            if (t.t == T::Sym && (t.s == "(" || t.s == "{" || t.s == "[")) ++depth;
            else if (t.t == T::Sym && (t.s == ")" || t.s == "}" || t.s == "]")) { if (--depth < 0) break; }
            else if (depth == 0 && t.t == T::Cmd && t.s == "int") ++nested;
            else if (depth == 0 && t.t == T::Id && t.s == "d" && (t_[i + 1].t == T::Id || (t_[i + 1].t == T::Cmd && greek().count(t_[i + 1].s)))) {
                if (nested > 0) --nested;
                else { k = i; break; }
            }
        }
        if (k == t_.size()) err("missing the differential dx at the end of the integral");
        if (k == p_) err("missing integrand before dx");
        stops_.push_back(k);
        NodeP body = additive();
        stops_.pop_back();
        if (p_ != k) err("unexpected '" + cur().s + "' before dx");
        ++p_;  // d
        std::string var = binderName();
        return mk(K::Int, {lo, hi, body}, var);
    }

    // the integrand ends at the first d<name> outside of brackets; `names` lists the letters that can follow d
    NodeP integrand(const std::string& names, std::string& found) {
        int depth = 0;
        size_t k = p_;
        for (; k + 1 < t_.size(); ++k) {
            const Tok& t = t_[k];
            if (t.t == T::Sym && (t.s == "(" || t.s == "{" || t.s == "[")) ++depth;
            else if (t.t == T::Sym && (t.s == ")" || t.s == "}" || t.s == "]")) --depth;
            else if (depth == 0 && t.t == T::Id && t.s == "d" && t_[k + 1].t == T::Id && names.find(t_[k + 1].s) != std::string::npos) break;
        }
        if (k + 1 >= t_.size()) err("missing the differential at the end of the integral");
        if (k == p_) err("missing integrand");
        stops_.push_back(k);
        NodeP body = additive();
        stops_.pop_back();
        if (p_ != k) err("unexpected '" + cur().s + "' before the differential");
        ++p_;
        found = cur().s;
        ++p_;
        return body;
    }
    // \iint_{x^2+y^2<1} f \,dA   (or dx dy), \iiint_{...} f \,dV
    NodeP regionIntegral(const std::string& vars) {
        const bool three = vars.size() > 3;
        if (!acceptSym("_")) err(three ? "write \\iiint_{region} f dV" : "write \\iint_{region} f dA");
        expectSym("{");
        NodeP region = systemAll();
        if (!isLogic(region)) err("the region is an inequality such as x^2+y^2<1");
        expectSym("}");
        std::string d;
        NodeP body = integrand(three ? "Vxyz" : "Axy", d);
        while (cur().t == T::Id && cur().s == "d" && p_ + 1 < t_.size() && t_[p_ + 1].t == T::Id) p_ += 2;  // dx dy
        return mk(K::RegionInt, {region, body}, vars);
    }
    // \oint_{|z-a|=r} f dz,  \oint_{(x(t),y(t))} f ds,  \oint_{(x(t),y(t))} (P,Q) dr
    NodeP pathIntegral() {
        if (!acceptSym("_")) err("write \\oint_{|z|=1} f dz");
        expectSym("{");
        NodeP path = relation();
        expectSym("}");
        std::vector<NodeP> parts;
        double kind = 2;
        if (path->k == K::Rel && path->name == "=" && path->a[0]->k == K::Abs) {  // a circle
            const NodeP& in = path->a[0]->a[0];
            const bool shifted = (in->k == K::Sub || in->k == K::Add) && in->a[0]->k == K::Var && in->a[0]->name == "z";
            if (!shifted && !(in->k == K::Var && in->name == "z")) err("write the circle as |z-a|=r");
            NodeP center = !shifted ? mk(K::Num) : in->k == K::Sub ? in->a[1] : mk(K::Neg, {in->a[1]});
            parts = {center, path->a[1]};
            kind = 0;
        } else if (path->k == K::Tuple && path->a.size() == 2) {
            parts = path->a;
            kind = 1;
        } else parts = {path};
        std::string d;
        NodeP body = integrand("zsr", d);
        if (d == "r") {
            if (body->k != K::Tuple || body->a.size() != 2) err("with dr, write the field as (P, Q)");
            parts.insert(parts.end(), body->a.begin(), body->a.end());
        } else parts.push_back(body);
        return mk(K::PathInt, parts, "d" + d, kind);
    }
    // \nabla f, \nabla\cdot(P,Q), \nabla\times(P,Q), \nabla^2 f
    NodeP nabla() {
        const char* xyz[3] = {"x", "y", "z"};
        bool laplace = false;
        int op = 0;  // 1 divergence, 2 curl
        if (acceptSym("^")) {
            NodeP two = expoArg();
            if (two->k != K::Num || two->num != 2) err("only \\nabla^2 is supported");
            laplace = true;
        } else if (isCmd("cdot")) { ++p_; op = 1; }
        else if (isCmd("times")) { ++p_; op = 2; }
        NodeP f;
        if (cur().t == T::Id && ctx_.funcs.count(cur().s) && !(p_ + 1 < t_.size() && t_[p_ + 1].t == T::Sym && t_[p_ + 1].s == "(")) {
            f = mk(K::Call, {mk(K::Var, {}, "x"), mk(K::Var, {}, "y")}, cur().s);  // \nabla f for f(x, y)
            ++p_;
        } else f = term();
        auto d = [&](const NodeP& e, int axis, int order) { return mk(K::Deriv, {e}, xyz[axis], order); };
        if (op) {
            if (f->k != K::Tuple || f->a.size() < 2 || f->a.size() > 3) err("write the field as (P, Q)");
            if (op == 2) {
                if (f->a.size() != 2) err("curl works for a field (P, Q) in the plane");
                return mk(K::Sub, {d(f->a[1], 0, 1), d(f->a[0], 1, 1)});
            }
            NodeP sum = mk(K::Add, {d(f->a[0], 0, 1), d(f->a[1], 1, 1)});
            return f->a.size() == 3 ? mk(K::Add, {sum, d(f->a[2], 2, 1)}) : sum;
        }
        if (f->k == K::Tuple) err("write \\nabla\\cdot or \\nabla\\times for a field");
        if (laplace) return mk(K::Add, {d(f, 0, 2), d(f, 1, 2)});
        return mk(K::Plot, {d(f, 0, 1), d(f, 1, 1)}, "gradient");
    }

    // \lim_{x\to a} f,  \lim_{x\to a^{+}} f,  \lim_{x\to\infty} f
    NodeP limitOp() {
        if (!acceptSym("_")) err("expected \\lim_{x\\to a}");
        expectSym("{");
        if (!isDiffVar()) err("expected a variable in \\lim_{x\\to a}");
        std::string var = binderName();
        if (!isCmd("to")) err("expected \\to in the limit");
        ++p_;
        size_t c = p_;
        int depth = 0;
        for (; c < t_.size(); ++c) {  // closing brace of the subscript
            if (t_[c].t == T::Sym && t_[c].s == "{") ++depth;
            else if (t_[c].t == T::Sym && t_[c].s == "}") { if (depth == 0) break; --depth; }
        }
        auto sym = [&](size_t i, const char* s) { return i < t_.size() && t_[i].t == T::Sym && t_[i].s == s; };
        double dir = 0;
        if (c >= 4 && c < t_.size() && sym(c - 4, "^") && sym(c - 3, "{") && (sym(c - 2, "+") || sym(c - 2, "-")) && sym(c - 1, "}")) {
            dir = t_[c - 2].s == "+" ? 1 : -1;  // a^{+} / a^{-}: one-sided
            t_.erase(t_.begin() + (c - 4), t_.begin() + c);
        } else if (c >= 2 && c < t_.size() && sym(c - 2, "^") && (sym(c - 1, "+") || sym(c - 1, "-"))) {
            dir = t_[c - 1].s == "+" ? 1 : -1;
            t_.erase(t_.begin() + (c - 2), t_.begin() + c);
        }
        NodeP target = additive();
        expectSym("}");
        NodeP body = term();
        return mk(K::Limit, {target, body}, var, dir);
    }

    // series and several variables
    NodeP tool(const std::string& c) {
        std::vector<NodeP> a = argList();
        auto need = [&](size_t n, const char* how) { if (a.size() != n) err(std::string("write ") + how); };
        if (c == "residue") { need(2, "residue(f, a)"); return mk(K::PathInt, {a[1], a[0]}, "res", 3); }
        if (c == "taylor") { need(3, "taylor(f, a, n)"); return mk(K::Series, a, "taylor"); }
        if (c == "maclaurin") { need(2, "maclaurin(f, n)"); return mk(K::Series, {a[0], mk(K::Num), a[1]}, "taylor"); }
        if (c == "fourier") { need(3, "fourier(f, L, n)"); return mk(K::Series, a, "fourier"); }
        if (c == "root" || c == "argmin" || c == "argmax") {  // the variable is x
            need(3, "root(f, a, b), argmin(f, a, b) or argmax(f, a, b)");
            return mk(K::Search, {a[1], a[2], a[0]}, "x", c == "root" ? 0 : c == "argmin" ? 1 : 2);
        }
        auto d = [&](const char* v) { return mk(K::Deriv, {a[0]}, v, 1); };
        if (c == "dirderiv") {  // derivative of f along the direction (u, v)
            need(3, "dirderiv(f, u, v)");
            NodeP len = mk(K::Func, {mk(K::Add, {mk(K::Mul, {a[1], a[1]}), mk(K::Mul, {a[2], a[2]})})}, "sqrt");
            len->id = F_SQRT;
            return mk(K::Div, {mk(K::Add, {mk(K::Mul, {d("x"), a[1]}), mk(K::Mul, {d("y"), a[2]})}), len});
        }
        if (c == "levels") { need(1, "levels(f)"); return mk(K::Plot, a, "levels"); }
        if (a.size() != 1 && a.size() != 3) err("write gradient(f) or gradient(f, a, b)");
        std::vector<NodeP> parts = {d("x"), d("y")};
        parts.insert(parts.end(), a.begin() + 1, a.end());
        return mk(K::Plot, parts, "gradient");
    }

    // solve(f = g, x)   or   solve(\{eq1, eq2\}, \{x, y\})
    NodeP solveCommand() {
        expectSym("(");
        const bool braces = acceptSym("\\{");
        std::vector<NodeP> f;
        do {
            NodeP l = additive();
            if (takeRelOp() == "=") l = mk(K::Sub, {l, additive()});
            f.push_back(l);
        } while (braces && acceptSym(","));
        if (braces) expectSym("\\}");
        expectSym(",");
        const bool braces2 = acceptSym("\\{");
        std::string vars;
        size_t count = 0;
        do {
            if (!isDiffVar()) err("write solve(equation, x)");
            vars += (vars.empty() ? "" : ",") + binderName();
            ++count;
        } while (braces2 && acceptSym(","));
        if (braces2) expectSym("\\}");
        expectSym(")");
        if (count != f.size() || count > 2) err("solve needs one equation for each unknown, at most two");
        return mk(K::Solve, f, vars);
    }

    NodeP primary() {
        const Tok k = cur();
        if (k.t == T::Num) { ++p_; return mk(K::Num, {}, k.s, k.v); }
        if (k.t == T::Id) {
            std::string name = identName();
            if (ctx_.funcs.count(name)) {
                int primes = 0;
                while (acceptSym("'")) ++primes;  // f'(x), f''(x)
                if (isSym("(")) {
                    auto args = argList();
                    NodeP call = mk(K::Call, args, name);
                    call->num = primes;
                    return call;
                }
                if (primes) err("expected ( after " + name + "'");
            }
            if ((name == "x" || name == "y") && acceptSym("'")) return mk(K::Var, {}, name + "'");  // x' = ..., a differential system
            return mk(K::Var, {}, name);
        }
        if (k.t == T::Sym) {
            if (k.s == "(") {
                ++p_;
                NodeP e = additive();
                if (isSym(",")) {
                    std::vector<NodeP> el{e};
                    while (acceptSym(",")) el.push_back(additive());
                    expectSym(")");
                    return mk(K::Tuple, el);
                }
                expectSym(")");
                return e;
            }
            if (k.s == "[") {
                ++p_;
                return list();
            }
            if (k.s == "{") return group();
            if (k.s == "\\{") {  // \{ cond: value, cond: value, default \}
                ++p_;
                std::vector<NodeP> parts;
                for (;;) {
                    NodeP e = condOrExpr();
                    bool isCond = e->k == K::Rel || e->k == K::And;
                    if (acceptSym(":")) {
                        if (!isCond) err("expected a condition before ':' (such as x<0)");
                        parts.push_back(e);
                        parts.push_back(additive());
                        if (acceptSym(",")) continue;
                        break;
                    }
                    if (isCond) err("expected ':' and a value after the condition");
                    parts.push_back(e);  // default value, must be the last item
                    if (isSym(",")) err("the default value must be the last item");
                    break;
                }
                expectSym("\\}");
                return mk(K::Piece, parts);
            }
            if (k.s == "|") {
                ++p_;
                ++absDepth_;
                NodeP e = additive();
                --absDepth_;
                expectSym("|");
                return mk(K::Abs, {e});
            }
            err("unexpected '" + k.s + "'");
        }
        if (k.t == T::Cmd) {
            const std::string c = k.s;
            ++p_;
            if (c == "maximize" || c == "minimize") return mk(K::Goal, {term()}, c);
            if (c == "solve") return solveCommand();
            if (c == "taylor" || c == "maclaurin" || c == "fourier" || c == "dirderiv" || c == "gradient" || c == "levels" ||
                c == "root" || c == "argmin" || c == "argmax" || c == "residue") return tool(c);
            if (c == "approx") {  // approx(x, y, n): |x - y| <= 0.5 10^-n, as 1 (true) or 0 (false)
                std::vector<NodeP> a = argList();
                if (a.size() != 3) err("write approx(x, y, decimal places)");
                NodeP f = mk(K::Func, {mk(K::Sub, {a[0], a[1]})}, "abs");
                f->id = F_ABS;
                NodeP tol = mk(K::Mul, {mk(K::Num, {}, "", 0.5), mk(K::Pow, {mk(K::Num, {}, "", 10.0), mk(K::Neg, {a[2]})})});
                return mk(K::Piece, {mk(K::Rel, {f, tol}, "<="), mk(K::Num, {}, "", 1.0), mk(K::Num, {}, "", 0.0)}, "approx");
            }
            if (c == "total" || c == "mean" || c == "length" || c == "median" || c == "dispersion" || c == "stdev" || c == "range" || c == "sort") {
                std::vector<NodeP> args = argList();
                if (c == "length" && args.size() != 1) err("length needs one list");
                return mk(K::Reduce, {args.size() == 1 ? args[0] : mk(K::List, args)}, c);
            }
            if (c == "int") return integral();
            if (c == "iint") return regionIntegral("x,y");
            if (c == "iiint") return regionIntegral("x,y,z");
            if (c == "oint") return pathIntegral();
            if (c == "nabla") return nabla();
            if (c == "lim") return limitOp();
            if (c == "frac" || c == "dfrac" || c == "tfrac") {
                { NodeP dv; if (tryDerivative(dv)) return dv; }
                if (cur().t == T::Num && cur().s.size() == 2 && cur().s.find('.') == std::string::npos) {  // \frac12
                    double a = cur().s[0] - '0', b = cur().s[1] - '0';
                    ++p_;
                    return mk(K::Div, {mk(K::Num, {}, "", a), mk(K::Num, {}, "", b)});
                }
                NodeP a = group();
                NodeP b = group();
                return mk(K::Div, {a, b});
            }
            if (c == "sqrt") {
                NodeP idx;
                if (acceptSym("[")) {
                    idx = additive();
                    expectSym("]");
                }
                NodeP x = group();
                if (idx) return mk(K::Pow, {x, mk(K::Div, {mk(K::Num, {}, "", 1.0), idx})});
                NodeP f = mk(K::Func, {x}, "sqrt");
                f->id = F_SQRT;
                return f;
            }
            if (c == "overline" || c == "bar") {
                NodeP f = mk(K::Func, {group()}, "conj");
                f->id = F_CONJ;
                return f;
            }
            if (c == "infty") return mk(K::Num, {}, "", std::numeric_limits<double>::infinity());
            if (c == "pi") return mk(K::Var, {}, "pi");
            if (c == "tau") return mk(K::Var, {}, "tau");
            if (c == "sum") return bigOp(K::Sum, c);
            if (c == "prod") return bigOp(K::Prod, c);
            if (c == "iter") return bigOp(K::Iter, c);
            if (c == "esc") return bigOp(K::Esc, c);
            if (c == "lfloor" || c == "lceil") {
                NodeP e = additive();
                if (!(isCmd("rfloor") || isCmd("rceil"))) err("expected \\rfloor / \\rceil");
                ++p_;
                NodeP f = mk(K::Func, {e}, c == "lfloor" ? "floor" : "ceil");
                f->id = c == "lfloor" ? F_FLOOR : F_CEIL;
                return f;
            }
            if (greek().count(c)) return mk(K::Var, {}, c + subscriptSuffix());
            // function names (\sin, \operatorname{abs}, \Gamma, ...)
            std::string nm = c;
            auto al = aliases().find(nm);
            if (al != aliases().end()) nm = al->second;
            if (funcId(nm) >= 0) return funcApp(c);
            err("unknown command \\" + c);
        }
        err("unexpected end of input");
    }

    int absDepth_ = 0;
    std::vector<size_t> stops_;  // token index where the current integrand ends (the d of dx)

private:
    std::vector<Tok> t_;
    const Context& ctx_;
};
}  // namespace

int funcId(const std::string& name) {
    for (int i = 0; i < F_COUNT; ++i)
        if (name == kFuncNames[i]) return i;
    return -1;
}
const char* funcName(int id) { return kFuncNames[id]; }

std::string definedFunc(const std::string& latex) {
    try {
        auto t = lex(latex);
        size_t i = 0;
        if (t[i].t != T::Id) return "";
        std::string name = t[i].s;
        if (t[++i].t != T::Sym || t[i].s != "(") return "";
        for (;;) {
            if (t[++i].t != T::Id) return "";
            ++i;
            if (t[i].t == T::Sym && t[i].s == ",") continue;
            if (t[i].t == T::Sym && t[i].s == ")") break;
            return "";
        }
        if (t[++i].t == T::Sym && t[i].s == "=") return name;
    } catch (...) {
    }
    return "";
}

Parsed parseLine(const std::string& latex, const Context& ctx) {
    auto toks = lex(latex);
    Parser p(toks, ctx);
    Parsed out;
    if (toks.size() <= 1) throw ParseError("empty", 0);
    if (!definedFunc(latex).empty()) {
        out.fname = toks[0].s;
        size_t i = 2;
        while (toks[i].t == T::Id || (toks[i].t == T::Sym && toks[i].s == ",")) {
            if (toks[i].t == T::Id) out.fparams.push_back(toks[i].s);
            ++i;
        }
        p.p_ = i + 2;  // skip ')' '='
        out.root = p.additive();
        if (p.isSym("\\{")) out.root = p.restrict(out.root);
    } else {
        out.root = p.system();
    }
    p.expectEnd();
    return out;
}

// ---------------------------------------------------------------------------------------------
void freeVars(const Node& n, const std::set<std::string>& bound, std::set<std::string>& out) {
    switch (n.k) {
        case K::Var:
            if (!bound.count(n.name)) out.insert(n.name);
            return;
        case K::Sum: case K::Prod: case K::Iter: case K::Esc: case K::Int: case K::Search: {
            freeVars(*n.a[0], bound, out);
            freeVars(*n.a[1], bound, out);
            auto b2 = bound;
            b2.insert(n.name);
            freeVars(*n.a[2], b2, out);
            return;
        }
        case K::PathInt: {
            auto b2 = bound;
            for (const char* v : {"t", "x", "y", "z"}) b2.insert(v);
            for (auto& c : n.a) freeVars(*c, b2, out);
            return;
        }
        case K::RegionInt: case K::Solve: {
            auto b2 = bound;
            for (size_t a = 0; a <= n.name.size();) {
                const size_t b = std::min(n.name.find(',', a), n.name.size());
                b2.insert(n.name.substr(a, b - a));
                a = b + 1;
            }
            for (auto& c : n.a) freeVars(*c, b2, out);
            return;
        }
        case K::For: {
            freeVars(*n.a[1], bound, out);
            auto b2 = bound;
            b2.insert(n.name);
            freeVars(*n.a[0], b2, out);
            return;
        }
        case K::Limit: {
            freeVars(*n.a[0], bound, out);
            auto b2 = bound;
            b2.insert(n.name);
            freeVars(*n.a[1], b2, out);
            return;
        }
        default:
            for (auto& c : n.a) freeVars(*c, bound, out);
    }
}

bool dependsOn(const Node& n, const std::string& var) {
    std::set<std::string> out;
    freeVars(n, {}, out);
    return out.count(var) > 0;
}

bool isInfinity(const Node& n) { return n.k == K::Num && std::isinf(n.num); }

bool intLiteral(const Node& n, int& v) {
    if (n.k == K::Num && n.num == std::floor(n.num) && std::fabs(n.num) <= 64) {
        v = static_cast<int>(n.num);
        return true;
    }
    if (n.k == K::Neg && intLiteral(*n.a[0], v)) {
        v = -v;
        return true;
    }
    return false;
}

bool realValued(const Node& n, const std::set<std::string>& rv) {
    switch (n.k) {
        case K::Num: return true;
        case K::Var: return n.name == "e" || n.name == "pi" || n.name == "tau" || rv.count(n.name) > 0;
        case K::Neg: case K::Abs: return n.k == K::Abs ? true : realValued(*n.a[0], rv);
        case K::Fact: return realValued(*n.a[0], rv);
        case K::Add: case K::Sub: case K::Mul: case K::Div: return realValued(*n.a[0], rv) && realValued(*n.a[1], rv);
        case K::Pow: {
            int e;
            return realValued(*n.a[0], rv) && intLiteral(*n.a[1], e);
        }
        case K::Func:
            switch (n.id) {
                case F_RE: case F_IM: case F_ABS: case F_ARG: return true;
                case F_SIN: case F_COS: case F_TAN: case F_SINH: case F_COSH: case F_TANH: case F_EXP: case F_FLOOR:
                case F_CEIL: case F_ROUND: case F_SIGN: case F_ATAN: case F_CONJ: case F_GAMMA:
                    return realValued(*n.a[0], rv);
                case F_MOD: case F_MIN: case F_MAX: case F_ATAN2: return realValued(*n.a[0], rv) && realValued(*n.a[1], rv);
                default: return false;
            }
        case K::Sum: case K::Prod: {
            auto r2 = rv;
            r2.insert(n.name);
            return realValued(*n.a[2], r2);
        }
        case K::Esc: case K::Search: return true;
        case K::Piece: {  // values are real (conditions do not matter)
            for (size_t i = 0; i < n.a.size(); ++i)
                if ((i % 2 == 1 || (n.a.size() % 2 == 1 && i + 1 == n.a.size())) && !realValued(*n.a[i], rv)) return false;
            return true;
        }
        case K::Int: {
            auto r2 = rv;
            r2.insert(n.name);
            return realValued(*n.a[0], rv) && realValued(*n.a[1], rv) && realValued(*n.a[2], r2);
        }
        case K::Limit: {
            auto r2 = rv;
            r2.insert(n.name);
            return realValued(*n.a[0], rv) && realValued(*n.a[1], r2);
        }
        default: return false;
    }
}

}  // namespace calc
