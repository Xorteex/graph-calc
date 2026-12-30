// Symbolic calculus on the AST: derivatives (d/dx, partial, f', f'') are expanded into plain expressions before analysis,
// so the CPU evaluator and the GLSL generator never see a derivative node.
#include <cmath>

#include "calc.hpp"

namespace calc {
namespace {
using Funcs = std::map<std::string, UserFunc>;
using Subst = std::map<std::string, NodeP>;

[[noreturn]] void fail(const std::string& m) { throw std::runtime_error(m); }

// ---- smart constructors (fold constants, drop 0 and 1) ------------------------------------------------------------
NodeP num(double v) { return mk(K::Num, {}, "", v); }
bool isNum(const NodeP& n, double v) { return n->k == K::Num && n->num == v; }
bool isConst(const NodeP& n) { return n->k == K::Num && !std::isinf(n->num); }
NodeP fn(int id, std::vector<NodeP> a) {
    NodeP f = mk(K::Func, std::move(a), funcName(id));
    f->id = id;
    return f;
}
NodeP neg(const NodeP& a) {
    if (isConst(a)) return num(-a->num);
    if (a->k == K::Neg) return a->a[0];
    return mk(K::Neg, {a});
}
NodeP add(const NodeP& a, const NodeP& b) {
    if (isNum(a, 0)) return b;
    if (isNum(b, 0)) return a;
    if (isConst(a) && isConst(b)) return num(a->num + b->num);
    return mk(K::Add, {a, b});
}
NodeP sub(const NodeP& a, const NodeP& b) {
    if (isNum(b, 0)) return a;
    if (isNum(a, 0)) return neg(b);
    if (isConst(a) && isConst(b)) return num(a->num - b->num);
    return mk(K::Sub, {a, b});
}
NodeP mul(const NodeP& a, const NodeP& b) {
    if (isNum(a, 0) || isNum(b, 0)) return num(0);
    if (isNum(a, 1)) return b;
    if (isNum(b, 1)) return a;
    if (isConst(a) && isConst(b)) return num(a->num * b->num);
    if (isNum(a, -1)) return neg(b);
    if (isNum(b, -1)) return neg(a);
    return mk(K::Mul, {a, b});
}
NodeP div(const NodeP& a, const NodeP& b) {
    if (isNum(a, 0)) return num(0);
    if (isNum(b, 1)) return a;
    if (isConst(a) && isConst(b) && b->num != 0) return num(a->num / b->num);
    return mk(K::Div, {a, b});
}
NodeP pw(const NodeP& a, const NodeP& b) {
    if (isNum(b, 1)) return a;
    if (isNum(b, 0)) return num(1);
    if (isConst(a) && isConst(b)) return num(std::pow(a->num, b->num));
    return mk(K::Pow, {a, b});
}
NodeP sq(const NodeP& a) { return pw(a, num(2)); }
NodeP f1(int id, const NodeP& a) { return fn(id, {a}); }

// ---- substitution (simultaneous, respects bound variables) ----------------------------------------------------------
NodeP subst(const NodeP& n, const Subst& m) {
    if (m.empty()) return n;
    if (n->k == K::Var) {
        auto it = m.find(n->name);
        return it == m.end() ? n : it->second;
    }
    NodeP c = std::make_shared<Node>(*n);
    bool binds = n->k == K::Sum || n->k == K::Prod || n->k == K::Iter || n->k == K::Esc || n->k == K::Int || n->k == K::Search;
    if (binds) {
        Subst inner = m;
        inner.erase(n->name);
        c->a[0] = subst(n->a[0], m);
        c->a[1] = subst(n->a[1], m);
        c->a[2] = subst(n->a[2], inner);
    } else if (n->k == K::PathInt || n->k == K::RegionInt) {
        Subst inner = m;
        for (const char* v : {"t", "x", "y", "z"})
            if (n->k == K::PathInt || std::string(v) != "t") inner.erase(v);
        for (auto& k : c->a) k = subst(k, inner);
    } else if (n->k == K::For) {
        Subst inner = m;
        inner.erase(n->name);
        c->a[0] = subst(n->a[0], inner);
        c->a[1] = subst(n->a[1], m);
    } else if (n->k == K::Limit) {
        Subst inner = m;
        inner.erase(n->name);
        c->a[0] = subst(n->a[0], m);
        c->a[1] = subst(n->a[1], inner);
    } else {
        for (auto& k : c->a) k = subst(k, m);
    }
    return c;
}

struct Ctx {
    const Funcs& F;
    int depth = 0;
    explicit Ctx(const Funcs& f) : F(f) {}
};
NodeP expandN(const NodeP& n, Ctx& c);
NodeP diffN(const NodeP& n, const std::string& v, Ctx& c);

const UserFunc& findFunc(const std::string& name, Ctx& c) {
    auto it = c.F.find(name);
    if (it == c.F.end()) fail("undefined function " + name);
    return it->second;
}

// d f(u) / dv  for the built-in functions (chain rule applied by the caller where `outer` is f'(u))
NodeP diffFunc(const Node& n, const std::string& v, Ctx& c) {
    const NodeP& u = n.a[0];
    switch (n.id) {  // functions that need special handling before the generic chain rule
        case F_LOG:
            if (n.a.size() == 2) return diffN(div(f1(F_LN, n.a[0]), f1(F_LN, n.a[1])), v, c);  // log_b x = ln x / ln b
            break;
        case F_MIN: case F_MAX: {  // min = (a + b - |a - b|) / 2, max = (a + b + |a - b|) / 2
            NodeP ab = mk(K::Abs, {sub(n.a[0], n.a[1])});
            NodeP s = add(n.a[0], n.a[1]);
            return diffN(mul(num(0.5), n.id == F_MIN ? sub(s, ab) : add(s, ab)), v, c);
        }
        case F_MOD: {  // mod(a, b) = a - b floor(a / b)  (floor is locally constant)
            NodeP da = diffN(n.a[0], v, c), db = diffN(n.a[1], v, c);
            return sub(da, mul(f1(F_FLOOR, div(n.a[0], n.a[1])), db));
        }
        case F_ATAN2: {  // atan2(y, x)
            const NodeP &y = n.a[0], &x = n.a[1];
            NodeP dy = diffN(y, v, c), dx = diffN(x, v, c);
            return div(sub(mul(x, dy), mul(y, dx)), add(sq(x), sq(y)));
        }
        case F_GAMMA: case F_ZETA: fail(std::string("the derivative of ") + (n.id == F_GAMMA ? "\\Gamma" : "\\zeta") + " is not supported yet");
        case F_ARG: fail("the derivative of arg is not supported");
        case F_BESSELJ: case F_BESSELI: case F_BESSELY: case F_POLYLOG: {  // the first argument is the order
            const NodeP &order = n.a[0], &x = n.a[1];
            if (dependsOn(*order, v)) fail("cannot differentiate with respect to the order");
            NodeP dx = diffN(x, v, c);
            if (isNum(dx, 0)) return num(0);
            if (n.id == F_POLYLOG) return mul(div(fn(F_POLYLOG, {sub(order, num(1)), x}), x), dx);
            NodeP lo = fn(n.id, {sub(order, num(1)), x}), hi = fn(n.id, {add(order, num(1)), x});
            return mul(mul(num(0.5), n.id == F_BESSELI ? add(lo, hi) : sub(lo, hi)), dx);
        }
        case F_DIGAMMA: case F_BETA: case F_ELLIPK: case F_ELLIPE: case F_ELLIPF: case F_ELLIPEINC:
            fail(std::string("the derivative of ") + funcName(n.id) + " is not supported yet");
        default: break;
    }
    NodeP du = diffN(u, v, c);
    if (isNum(du, 0)) return num(0);
    switch (n.id) {
        case F_RE: case F_IM: case F_CONJ: return f1(n.id, du);  // linear over the reals
        case F_FLOOR: case F_CEIL: case F_ROUND: case F_SIGN: return num(0);
        default: break;
    }
    NodeP outer;
    switch (n.id) {
        case F_SIN: outer = f1(F_COS, u); break;
        case F_COS: outer = neg(f1(F_SIN, u)); break;
        case F_TAN: outer = div(num(1), sq(f1(F_COS, u))); break;
        case F_SEC: outer = mul(f1(F_SEC, u), f1(F_TAN, u)); break;
        case F_CSC: outer = neg(mul(f1(F_CSC, u), f1(F_COT, u))); break;
        case F_COT: outer = neg(div(num(1), sq(f1(F_SIN, u)))); break;
        case F_ASIN: outer = div(num(1), f1(F_SQRT, sub(num(1), sq(u)))); break;
        case F_ACOS: outer = neg(div(num(1), f1(F_SQRT, sub(num(1), sq(u))))); break;
        case F_ATAN: outer = div(num(1), add(num(1), sq(u))); break;
        case F_SINH: outer = f1(F_COSH, u); break;
        case F_COSH: outer = f1(F_SINH, u); break;
        case F_TANH: outer = sub(num(1), sq(f1(F_TANH, u))); break;
        case F_ASINH: outer = div(num(1), f1(F_SQRT, add(sq(u), num(1)))); break;
        case F_ACOSH: outer = div(num(1), f1(F_SQRT, sub(sq(u), num(1)))); break;
        case F_ATANH: outer = div(num(1), sub(num(1), sq(u))); break;
        case F_EXP: outer = f1(F_EXP, u); break;
        case F_LN: outer = div(num(1), u); break;
        case F_LOG: outer = div(num(1), mul(u, num(std::log(10.0)))); break;
        case F_SQRT: outer = div(num(1), mul(num(2), f1(F_SQRT, u))); break;
        case F_ABS: outer = f1(F_SIGN, u); break;
        case F_ERF: case F_ERFC: {
            outer = mul(num(2.0 / std::sqrt(std::acos(-1.0))), f1(F_EXP, neg(sq(u))));
            if (n.id == F_ERFC) outer = neg(outer);
            break;
        }
        case F_LAMBERTW: case F_LAMBERTWM:  // 1 / (u + e^W), which is also right at u = 0
            outer = div(num(1), add(u, f1(F_EXP, f1(n.id, u))));
            break;
        default: fail(std::string("cannot differentiate ") + funcName(n.id));
    }
    return mul(outer, du);
}

NodeP diffN(const NodeP& n, const std::string& v, Ctx& c) {
    if (++c.depth > 200) fail("derivative too deep (recursive definition?)");
    struct Guard { int& d; ~Guard() { --d; } } guard{c.depth};
    switch (n->k) {
        case K::Num: return num(0);
        case K::Var: return num(n->name == v ? 1 : 0);
        case K::Neg: return neg(diffN(n->a[0], v, c));
        case K::Add: return add(diffN(n->a[0], v, c), diffN(n->a[1], v, c));
        case K::Sub: return sub(diffN(n->a[0], v, c), diffN(n->a[1], v, c));
        case K::Mul: {
            const NodeP &a = n->a[0], &b = n->a[1];
            return add(mul(diffN(a, v, c), b), mul(a, diffN(b, v, c)));
        }
        case K::Div: {
            const NodeP &a = n->a[0], &b = n->a[1];
            if (!dependsOn(*b, v)) return div(diffN(a, v, c), b);
            return div(sub(mul(diffN(a, v, c), b), mul(a, diffN(b, v, c))), sq(b));
        }
        case K::Pow: {
            const NodeP &a = n->a[0], &b = n->a[1];
            bool da = dependsOn(*a, v), db = dependsOn(*b, v);
            if (!da && !db) return num(0);
            if (!db) return mul(mul(b, pw(a, sub(b, num(1)))), diffN(a, v, c));
            if (!da) return mul(mul(n, f1(F_LN, a)), diffN(b, v, c));
            return mul(n, add(mul(diffN(b, v, c), f1(F_LN, a)), div(mul(b, diffN(a, v, c)), a)));
        }
        case K::Abs: {
            NodeP du = diffN(n->a[0], v, c);
            return isNum(du, 0) ? num(0) : mul(f1(F_SIGN, n->a[0]), du);
        }
        case K::Func: return diffFunc(*n, v, c);
        case K::Call: {
            if (n->num > 0) return diffN(expandN(n, c), v, c);
            const UserFunc& f = findFunc(n->name, c);
            if (f.params.size() != n->a.size()) fail("wrong argument count for " + n->name);
            Subst m;
            for (size_t i = 0; i < f.params.size(); ++i) m[f.params[i]] = n->a[i];
            return diffN(subst(expandN(f.body, c), m), v, c);  // inline the user function, then differentiate
        }
        case K::Sum: {
            if (n->name == v) return num(0);
            if (dependsOn(*n->a[0], v) || dependsOn(*n->a[1], v)) fail("cannot differentiate a sum with respect to its own limits");
            NodeP db = diffN(n->a[2], v, c);
            return isNum(db, 0) ? num(0) : mk(K::Sum, {n->a[0], n->a[1], db}, n->name);
        }
        case K::Prod: {  // (prod f)' = prod f * sum f'/f   (valid while no factor is zero)
            if (n->name == v) return num(0);
            if (dependsOn(*n->a[0], v) || dependsOn(*n->a[1], v)) fail("cannot differentiate a product with respect to its own limits");
            NodeP db = diffN(n->a[2], v, c);
            if (isNum(db, 0)) return num(0);
            return mul(n, mk(K::Sum, {n->a[0], n->a[1], div(db, n->a[2])}, n->name));
        }
        case K::Int: {  // Leibniz rule
            if (n->name == v) return num(0);
            const NodeP &lo = n->a[0], &hi = n->a[1], &body = n->a[2];
            NodeP r = num(0);
            NodeP dhi = diffN(hi, v, c), dlo = diffN(lo, v, c);
            if (!isNum(dhi, 0)) r = add(r, mul(subst(body, {{n->name, hi}}), dhi));
            if (!isNum(dlo, 0)) r = sub(r, mul(subst(body, {{n->name, lo}}), dlo));
            if (dependsOn(*body, v)) r = add(r, mk(K::Int, {lo, hi, diffN(body, v, c)}, n->name));
            return r;
        }
        case K::Tuple: {
            std::vector<NodeP> k;
            for (auto& x : n->a) k.push_back(diffN(x, v, c));
            return mk(K::Tuple, k);
        }
        case K::Piece: {  // same conditions, differentiated values
            NodeP r = std::make_shared<Node>(*n);
            const size_t m = n->a.size();
            for (size_t i = 0; i < m; ++i)
                if (i % 2 == 1 || (m % 2 == 1 && i + 1 == m)) r->a[i] = diffN(n->a[i], v, c);
            return r;
        }
        case K::Deriv: return diffN(expandN(n, c), v, c);
        case K::Iter: case K::Esc: fail("derivatives of iterations (iter / esc) are not supported");
        case K::Limit: fail("derivatives of limits are not supported");
        case K::Fact: fail("the derivative of a factorial is not supported yet");
        default: fail("cannot differentiate this expression");
    }
}

NodeP expandN(const NodeP& n, Ctx& c) {
    if (++c.depth > 200) fail("derivative too deep (recursive definition?)");
    struct Guard { int& d; ~Guard() { --d; } } guard{c.depth};
    NodeP m = n;
    std::vector<NodeP> kids;
    bool changed = false;
    for (auto& k : n->a) {
        NodeP e = expandN(k, c);
        if (e != k) changed = true;
        kids.push_back(e);
    }
    if (changed) {
        m = std::make_shared<Node>(*n);
        m->a = kids;
    }
    if (m->k == K::Deriv) {
        NodeP r = m->a[0];
        for (int i = 0; i < static_cast<int>(m->num); ++i) r = diffN(r, m->name, c);
        return r;
    }
    if (m->k == K::Call && m->num > 0) {
        const UserFunc& f = findFunc(m->name, c);
        if (f.params.size() != 1 || m->a.size() != 1) fail("derivative notation f' needs a function of one variable");
        NodeP body = expandN(f.body, c);
        for (int i = 0; i < static_cast<int>(m->num); ++i) body = diffN(body, f.params[0], c);
        return subst(body, {{f.params[0], m->a[0]}});
    }
    return m;
}
}  // namespace

NodeP substituteVars(const NodeP& n, const Subst& m) { return subst(n, m); }

bool hasCalculus(const Node& n) {
    if (n.k == K::Deriv || (n.k == K::Call && n.num > 0)) return true;
    for (auto& k : n.a)
        if (hasCalculus(*k)) return true;
    return false;
}

NodeP differentiate(const NodeP& n, const std::string& var, const Funcs& funcs) {
    Ctx c(funcs);
    return diffN(expandN(n, c), var, c);
}

NodeP expandCalculus(const NodeP& n, const Funcs& funcs) {
    if (!hasCalculus(*n)) return n;
    Ctx c(funcs);
    return expandN(n, c);
}

}  // namespace calc
