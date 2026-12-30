// Classifies each input line (constant, function, curve, field, ...) and manages parameters/sliders.
#include <algorithm>
#include <cctype>
#include <cmath>

#include "calc.hpp"
#include "cases.hpp"

namespace calc {
namespace {
NodeP numNode(double v) { return mk(K::Num, {}, "", v); }
NodeP polarRadius() {  // sqrt(x^2 + y^2)
    NodeP sq = mk(K::Add, {mk(K::Pow, {mk(K::Var, {}, "x"), numNode(2)}), mk(K::Pow, {mk(K::Var, {}, "y"), numNode(2)})});
    NodeP f = mk(K::Func, {sq}, "sqrt");
    f->id = F_SQRT;
    return f;
}
NodeP polarAngle() {  // atan2(y, x)
    NodeP f = mk(K::Func, {mk(K::Var, {}, "y"), mk(K::Var, {}, "x")}, "atan2");
    f->id = F_ATAN2;
    return f;
}
int equationCount(const Node& n) {  // equations that would have to hold at the same time
    if (n.k == K::Rel) return n.name == "=" ? 1 : 0;
    if (n.k == K::And) return equationCount(*n.a[0]) + equationCount(*n.a[1]);
    if (n.k == K::Or) return std::max(equationCount(*n.a[0]), equationCount(*n.a[1]));
    return 0;
}
// boundary of each relation, restricted to where it matters: siblings must be true under "and", false under "or"
void collectEdges(const NodeP& n, const NodeP& cond, std::vector<Edge>& out) {
    auto both = [&](const NodeP& c) { return cond ? mk(K::And, {cond, c}) : c; };
    if (n->k == K::And) {
        collectEdges(n->a[0], both(n->a[1]), out);
        collectEdges(n->a[1], both(n->a[0]), out);
    } else if (n->k == K::Or) {
        collectEdges(n->a[0], both(mk(K::Not, {n->a[1]})), out);
        collectEdges(n->a[1], both(mk(K::Not, {n->a[0]})), out);
    } else if (n->k == K::Rel) {
        out.push_back(Edge{mk(K::Sub, {n->a[0], n->a[1]}), cond, n->name == "<" || n->name == ">" || n->name == "!="});
    }
}
bool hasKind(const Node& n, K k) {
    if (n.k == k) return true;
    for (auto& c : n.a)
        if (hasKind(*c, k)) return true;
    return false;
}
void conjuncts(const NodeP& n, std::vector<NodeP>& out) {
    if (n->k == K::And) {
        conjuncts(n->a[0], out);
        conjuncts(n->a[1], out);
    } else out.push_back(n);
}
// the name of a function without GPU code that `n` uses, also through user functions; "" if there is none
std::string cpuOnlyName(const Node& n, const std::map<std::string, UserFunc>& funcs, int depth = 0) {
    if (n.k == K::Func && cpuOnlyFunc(n.id)) return funcName(n.id);
    if (n.k == K::Call && depth < 20) {
        auto it = funcs.find(n.name);
        if (it != funcs.end()) {
            std::string s = cpuOnlyName(*it->second.body, funcs, depth + 1);
            if (!s.empty()) return s;
        }
    }
    for (auto& c : n.a) {
        std::string s = cpuOnlyName(*c, funcs, depth);
        if (!s.empty()) return s;
    }
    return "";
}
bool isLiteral(const Node& n, double& v) {
    if (n.k == K::Num && !std::isinf(n.num)) { v = n.num; return true; }
    if (n.k == K::Neg && isLiteral(*n.a[0], v)) { v = -v; return true; }
    return false;
}
}  // namespace

bool intersectRegions(const std::vector<const LineInfo*>& lines, LineInfo& out) {
    NodeP all;
    for (const LineInfo* L : lines) {
        if (L->type != LT::Implicit) continue;
        NodeP r;
        if (L->region) r = equationCount(*L->region) == 0 ? L->region : nullptr;
        else if (L->rel == "<" || L->rel == ">" || L->rel == "<=" || L->rel == ">=") r = mk(K::Rel, {L->lhs, L->rhs}, L->rel);
        if (r) all = all ? mk(K::And, {all, r}) : r;
    }
    if (!all) return false;
    out = LineInfo{};
    out.type = LT::Implicit;
    out.rel = "system";
    out.region = all;
    collectEdges(all, nullptr, out.edges);
    return true;
}

Analysis analyze(const std::vector<std::string>& src, bool cm, ParamMap& params, int valueTerms) {
    Analysis A;
    A.lines.resize(src.size());
    Context ctx;
    for (auto& s : src) {
        std::string f = definedFunc(s);
        if (!f.empty()) ctx.funcs.insert(f);
    }
    std::set<std::string> coords = cm ? std::set<std::string>{"x", "y", "z"} : std::set<std::string>{"x", "y"};
    std::set<std::string> reserved = {"e", "pi", "tau"};
    if (cm) reserved.insert("i");

    std::vector<Parsed> P(src.size());
    std::vector<char> ok(src.size(), 0);
    for (size_t i = 0; i < src.size(); ++i) {
        LineInfo& L = A.lines[i];
        bool blank = true;
        for (char c : src[i]) if (!std::isspace(static_cast<unsigned char>(c))) blank = false;
        if (blank) continue;
        try {
            P[i] = parseLine(src[i], ctx);
            ok[i] = 1;
            L.ast = P[i].root;
        } catch (const ParseError& e) {
            L.type = LT::Error;
            L.error = e.what();
            L.errorPos = e.pos;
        }
    }

    // derivative notation (d/dx, partial, f') is replaced by explicit expressions before anything else looks at the lines
    {
        std::map<std::string, UserFunc> raw;
        for (size_t i = 0; i < src.size(); ++i)
            if (ok[i] && !P[i].fname.empty()) raw[P[i].fname] = UserFunc{P[i].fparams, P[i].root};
        for (size_t i = 0; i < src.size(); ++i) {
            if (!ok[i] || !hasCalculus(*P[i].root)) continue;
            try {
                P[i].root = expandCalculus(P[i].root, raw);
                A.lines[i].ast = P[i].root;
            } catch (const std::exception& ex) {
                A.lines[i].type = LT::Error;
                A.lines[i].error = ex.what();
                ok[i] = 0;
            }
        }
    }

    auto fail = [&](LineInfo& L, const std::string& m) {
        L.type = LT::Error;
        L.error = m;
        const size_t at = static_cast<size_t>(&L - &A.lines[0]);
        if (at < ok.size()) ok[at] = 0;
    };

    std::set<std::string> consts;
    std::set<std::string> usedNames;  // parameters actually referenced
    std::vector<std::set<std::string>> lineFree(src.size());

    // S = solve({..}, {x, y}) defines the lists S_x and S_y; the line shows the points
    std::map<size_t, std::string> solve2;
    for (size_t i = 0; i < src.size(); ++i) {
        if (!ok[i]) continue;
        NodeP r = P[i].root, s = r;
        std::string name;
        if (r->k == K::Rel && r->name == "=" && r->a[0]->k == K::Var && r->a[1]->k == K::Solve) { name = r->a[0]->name; s = r->a[1]; }
        if (s->k != K::Solve || s->a.size() != 2) continue;
        if (cm || s->name != "x,y") { A.lines[i].type = LT::Error; A.lines[i].error = cm ? "in Complex mode write a system for z and w" : "the unknowns must be x, y"; ok[i] = 0; continue; }
        solve2[i] = name;
    }
    std::vector<LineInfo> systemMembers;  // added after the loops: they hold references into A.lines
    // names the document defines itself (a=2, \\theta=1): those are ordinary constants, not polar coordinates
    std::set<std::string> definedNames;
    for (size_t i = 0; i < src.size(); ++i) {
        if (!ok[i] || !P[i].fname.empty() || P[i].root->k != K::Rel || P[i].root->name != "=" || P[i].root->a[0]->k != K::Var) continue;
        const std::string& nm = P[i].root->a[0]->name;
        if (coords.count(nm)) continue;
        bool polarEq = nm == "r" && dependsOn(*P[i].root->a[1], "theta") && !dependsOn(*P[i].root->a[1], "r");
        if (!polarEq) definedNames.insert(nm);
    }

    for (size_t i = 0; i < src.size(); ++i) {
        if (!ok[i]) continue;
        LineInfo& L = A.lines[i];
        Parsed& p = P[i];
        NodeP r = p.root;

        auto exprDeps = [&](const NodeP& e) {
            std::set<std::string> fv;
            freeVars(*e, {}, fv);
            return fv;
        };

        if (solve2.count(i)) {
            L.type = LT::Point;
            L.listPoints = true;
            std::set<std::string> fv;
            freeVars(*(r->k == K::Solve ? r : r->a[1]), {}, fv);
            lineFree[i] = fv;
            continue;
        }
        // Complex mode: an equation in z is solved, not plotted. Equations in a system use z and w.
        if (cm && p.fname.empty() && (r->k == K::And || (r->k == K::Rel && r->name == "=" && (r->a[0]->k != K::Var || r->a[0]->name == "z")))) {
            std::vector<NodeP> parts, equations;
            conjuncts(r, parts);
            for (auto& c : parts)
                if (c->k == K::Rel && c->name == "=") equations.push_back(mk(K::Sub, {c->a[0], c->a[1]}));
            std::set<std::string> fv;
            freeVars(*r, {}, fv);
            const bool w = isSystemLine(src[i]) && fv.count("w") && !definedNames.count("w");
            if (equations.size() == parts.size() && fv.count("z") && equations.size() == (w ? 2u : 1u)) {
                L.type = LT::System;
                L.system = std::make_shared<SystemInfo>();
                L.system->unknowns = w ? std::vector<std::string>{"z", "w"} : std::vector<std::string>{"z"};
                for (auto& e : equations) L.edges.push_back(Edge{e, nullptr, false});
                fv.erase("z");
                if (w) fv.erase("w");
                lineFree[i] = fv;
                continue;
            }
        }
        if (r->k == K::Plot) {  // gradient(f), levels(f)
            if (cm) { fail(L, "gradient and level lines work in Real mode"); continue; }
            L.type = r->name == "levels" ? LT::Levels : LT::Gradient;
            if (L.type == LT::Levels) L.expr = r->a[0];
            else {
                L.lhs = r->a[0];  // the two partial derivatives, then the optional point
                L.rhs = r->a[1];
                L.tuple.assign(r->a.begin() + 2, r->a.end());
            }
            std::set<std::string> fv;
            freeVars(*r, {}, fv);
            lineFree[i] = fv;
            continue;
        }
        if (!cm && p.fname.empty() && r->k == K::Rel && r->name == "=" && r->a[0]->k == K::Var && r->a[0]->name == "y'") {  // slope field
            L.type = LT::Flow;
            L.expr = r->a[1];
            std::set<std::string> fv = exprDeps(r->a[1]);
            lineFree[i] = fv;
            continue;
        }
        if (!p.fname.empty()) {
            if (A.funcs.count(p.fname)) { fail(L, "function " + p.fname + " is defined twice"); continue; }
            L.type = LT::FuncDef;
            L.name = p.fname;
            L.fparams = p.fparams;
            L.expr = r;
            A.funcs[p.fname] = UserFunc{p.fparams, r};
            std::set<std::string> fv;
            freeVars(*r, std::set<std::string>(p.fparams.begin(), p.fparams.end()), fv);
            lineFree[i] = fv;
            continue;
        }
        if ((r->k == K::And || r->k == K::Goal) && isSystemLine(src[i]) && (equationCount(*r) > 1 || hasKind(*r, K::Goal))) {
            if (cm) { fail(L, "this system is solved in Real mode"); continue; }
            std::vector<NodeP> parts, equations, others;
            NodeP goal;
            std::string goalName;
            conjuncts(r, parts);
            bool bad = false;
            for (auto& c : parts) {
                if (c->k == K::Goal) { bad = bad || goal; goal = c->a[0]; goalName = c->name; }
                else if (c->k == K::Rel && c->name == "=") equations.push_back(c);
                else if (equationCount(*c) > 0 || hasKind(*c, K::Goal)) bad = true;
                else others.push_back(c);
            }
            if (bad) { fail(L, "a system can have one goal, and no `or` between equations"); continue; }
            if (equations.size() > 8) { fail(L, "a system can have at most 8 equations"); continue; }
            std::set<std::string> fv;
            freeVars(*r, {}, fv);
            auto info = std::make_shared<SystemInfo>();
            // rows such as y(0) = 1 are initial conditions of y' = ... (the parser reads y(0) as y times 0)
            std::vector<std::pair<NodeP, NodeP>> startX, startY;  // (time, value)
            if (fv.count("x'") || fv.count("y'")) {
                std::vector<NodeP> rest;
                for (auto& e : equations) {
                    const Node& l = *e->a[0];
                    if (l.k == K::Mul && l.a[0]->k == K::Var && (l.a[0]->name == "x" || l.a[0]->name == "y"))
                        (l.a[0]->name == "x" ? startX : startY).push_back({l.a[1], e->a[1]});
                    else rest.push_back(e);
                }
                equations = rest;
                std::set<std::string> kept;
                for (auto& e : equations) freeVars(*e, {}, kept);
                for (auto& s : startX) freeVars(*s.second, {}, kept);
                for (auto& s : startY) { freeVars(*s.second, {}, kept); freeVars(*s.first, {}, kept); }
                fv = kept;
                if (!fv.count("x'")) {  // one equation y' = f(x, y)
                    if (equations.size() != 1 || equations[0]->a[0]->k != K::Var || equations[0]->a[0]->name != "y'" || goal || !startX.empty()) {
                        fail(L, "write y' = f(x, y), then rows such as y(0) = 1");
                        continue;
                    }
                    L.type = LT::Flow;
                    L.expr = equations[0]->a[1];
                    L.region = nullptr;
                    for (auto& s : startY) { L.tuple.push_back(s.first); L.tuple.push_back(s.second); }
                    fv.erase("y'");
                    for (const char* v : {"x", "y"}) fv.erase(v);
                    lineFree[i] = fv;
                    continue;
                }
                if (startX.size() != startY.size()) { fail(L, "give x(0) and y(0) together"); continue; }
                for (size_t k = 0; k < startX.size(); ++k) { L.tuple.push_back(startX[k].second); L.tuple.push_back(startY[k].second); }
            }
            NodeP cond;
            for (auto& c : others) cond = cond ? mk(K::And, {cond, c}) : c;
            L.type = LT::System;
            L.system = info;
            L.region = cond;
            info->unknowns = {"x", "y"};
            info->differential = fv.count("x'") || fv.count("y'");
            if (info->differential) {
                NodeP f[2];
                for (auto& e : equations)
                    for (int k = 0; k < 2; ++k)
                        if (e->a[0]->k == K::Var && e->a[0]->name == (k ? "y'" : "x'")) f[k] = e->a[1];
                if (equations.size() != 2 || !f[0] || !f[1] || goal) { fail(L, "write two rows: x' = ... and y' = ..."); continue; }
                for (int k = 0; k < 2; ++k) equations[k] = mk(K::Rel, {f[k], numNode(0)}, "=");
                fv.erase("x'");
                fv.erase("y'");
            }
            if (goal) {
                if (fv.count("z")) { fail(L, "linear programming uses x and y"); continue; }
                L.name = goalName;
                L.expr = goal;
                L.tuple = others;  // the constraints, for the linear program
                for (auto& e : equations) L.tuple.push_back(e);
                std::set<std::string> g;
                freeVars(*goal, {}, g);
                fv.insert(g.begin(), g.end());
                L.region = nullptr;
                for (auto& c : L.tuple) L.region = L.region ? mk(K::And, {L.region, c}) : c;
                LineInfo m;  // the feasible region
                m.type = LT::Implicit;
                m.owner = static_cast<int>(i);
                m.rel = "system";
                m.region = L.region;
                if (m.region) { collectEdges(m.region, nullptr, m.edges); systemMembers.push_back(std::move(m)); }
                for (const char* v : {"x", "y"}) fv.erase(v);
                lineFree[i] = fv;
                continue;
            }
            if (fv.count("z") && !definedNames.count("z")) info->unknowns.push_back("z");
            for (auto& e : equations) {
                L.edges.push_back(Edge{mk(K::Sub, {e->a[0], e->a[1]}), cond, false});
                if (info->unknowns.size() == 3) continue;  // planes need 3D graphics
                LineInfo m;  // one curve for each equation
                m.type = LT::Implicit;
                m.owner = static_cast<int>(i);
                m.ast = e;
                if (cond) {
                    m.rel = "system";
                    m.region = mk(K::And, {e, cond});
                    collectEdges(m.region, nullptr, m.edges);
                } else {
                    m.rel = "=";
                    m.lhs = e->a[0];
                    m.rhs = e->a[1];
                }
                systemMembers.push_back(std::move(m));
            }
            for (auto& v : info->unknowns) fv.erase(v);
            lineFree[i] = fv;
            continue;
        }
        if (r->k == K::Goal) { fail(L, "maximize and minimize are rows of a system"); continue; }
        if (r->k == K::And || r->k == K::Or) {  // system of relations: one shaded region, one boundary per relation
            if (cm) { fail(L, "equations and inequalities are plotted in Real mode"); continue; }
            NodeP root = r;
            std::set<std::string> fv;
            freeVars(*root, {}, fv);
            if (fv.count("theta") && !definedNames.count("theta")) {
                std::map<std::string, NodeP> sub = {{"theta", polarAngle()}};
                if (!definedNames.count("r")) sub["r"] = polarRadius();
                root = substituteVars(root, sub);
                fv.clear();
                freeVars(*root, {}, fv);
            }
            if (equationCount(*root) > 1) { fail(L, "to solve equations together, write them as a system"); continue; }
            L.type = LT::Implicit;
            L.rel = "system";
            L.region = root;
            collectEdges(root, nullptr, L.edges);
            lineFree[i] = fv;
            continue;
        }
        if (r->k == K::Rel) {
            const std::string& op = r->name;
            NodeP lhs = r->a[0], rhs = r->a[1];
            if (!definedNames.count("theta")) {  // polar coordinates: any line that contains theta
                std::set<std::string> fv;
                freeVars(*lhs, {}, fv);
                freeVars(*rhs, {}, fv);
                if (fv.count("theta")) {
                    // r = f(theta) is always a polar curve (also in Complex mode, also when r is a constant used by other lines)
                    bool polarEq = op == "=" && lhs->k == K::Var && lhs->name == "r" && !dependsOn(*rhs, "r");
                    if (polarEq) {  // r = f(theta)
                        L.type = LT::Polar;
                        L.expr = rhs;
                        std::set<std::string> f2 = exprDeps(rhs);
                        f2.erase("theta");
                        lineFree[i] = f2;
                        continue;
                    }
                    if (!cm) {  // inequalities, r^2=cos(2 theta), r sin(theta)=1, ... : plotted as implicit curves in x, y
                        std::map<std::string, NodeP> sub = {{"theta", polarAngle()}};
                        if (!definedNames.count("r")) sub["r"] = polarRadius();
                        // r < f(theta): a point also has the form (-r, theta + pi), so a loop with negative r is part of the region
                        const bool below = (op == "<" || op == "<=") && lhs->k == K::Var && lhs->name == "r" && !dependsOn(*rhs, "r") &&
                                           !definedNames.count("r");
                        NodeP other;
                        if (below) other = mk(K::Neg, {substituteVars(rhs, {{"theta", mk(K::Add, {polarAngle(), mk(K::Var, {}, "pi")})}})});
                        lhs = substituteVars(lhs, sub);
                        rhs = substituteVars(rhs, sub);
                        if (below) {
                            L.type = LT::Implicit;
                            L.rel = "system";
                            L.lhs = lhs;
                            L.rhs = rhs;
                            L.region = mk(K::Or, {mk(K::Rel, {lhs, rhs}, op), mk(K::Rel, {lhs, other}, op)});
                            collectEdges(L.region, nullptr, L.edges);
                            std::set<std::string> f2;
                            freeVars(*L.region, {}, f2);
                            lineFree[i] = f2;
                            continue;
                        }
                        goto implicit;
                    }
                }
            }
            if (op == "=" && lhs->k == K::Var) {
                const std::string& nm = lhs->name;
                if (!cm && nm == "y" && !dependsOn(*rhs, "y")) {
                    L.type = LT::Curve;
                    L.expr = rhs;
                    lineFree[i] = exprDeps(rhs);
                    continue;
                }
                if (coords.count(nm)) goto implicit;
                if (reserved.count(nm)) { fail(L, "'" + nm + "' is a reserved constant"); continue; }
                if (nm == "t") { fail(L, "'t' is the curve parameter; pick another name"); continue; }
                if (consts.count(nm)) { fail(L, nm + " is already defined"); continue; }
                L.type = LT::Const;
                L.name = nm;
                L.expr = rhs;
                consts.insert(nm);
                lineFree[i] = exprDeps(rhs);
                continue;
            }
        implicit:
            if (cm) { fail(L, "equations and inequalities are plotted in Real mode"); continue; }
            L.type = LT::Implicit;
            L.rel = op;
            L.lhs = lhs;
            L.rhs = rhs;
            std::set<std::string> fv;
            freeVars(*lhs, {}, fv);
            freeVars(*rhs, {}, fv);
            lineFree[i] = fv;
            continue;
        }
        if (r->k == K::Tuple) {
            if (r->a.size() != 2) { fail(L, "points have two coordinates"); continue; }
            L.tuple = r->a;
            std::set<std::string> fv;
            for (auto& c : r->a) freeVars(*c, {}, fv);
            bool xdep = fv.count("x") || fv.count("y") || fv.count("z");
            L.type = (fv.count("t") && !xdep) ? LT::Parametric : LT::Point;
            lineFree[i] = fv;
            continue;
        }
        // plain expression
        std::set<std::string> fv = exprDeps(r);
        L.expr = r;
        lineFree[i] = fv;
        if (cm) {
            bool zdep = fv.count("z") || fv.count("x") || fv.count("y");
            if (zdep) L.type = LT::Field;
            else if (fv.count("t")) L.type = LT::Parametric;
            else L.type = LT::Value;
        } else {
            if (fv.count("x")) L.type = LT::Curve;
            else if (fv.count("y")) { fail(L, "use an equation or inequality with y"); continue; }
            else if (fv.count("t")) { L.type = LT::Parametric; }
            else L.type = LT::Value;
        }
    }

    // lists ----------------------------------------------------------------
    std::set<std::string> listNames;
    for (auto& s : solve2)
        if (!s.second.empty())
            for (const char* k : {"_x", "_y"}) { listNames.insert(s.second + k); consts.insert(s.second + k); }  // defined names: no sliders
    for (bool grew = true; grew;) {  // a definition is a list if its right side gives a list
        grew = false;
        for (auto& L : A.lines)
            if (L.type == LT::Const && isListValued(*L.expr, listNames)) {
                L.type = LT::List;
                listNames.insert(L.name);
                grew = true;
            }
    }
    std::vector<size_t> family;
    std::vector<char> listLine(src.size(), 0);  // the line needs the list evaluator
    for (size_t i = 0; i < src.size(); ++i) {
        LineInfo& L = A.lines[i];
        if (L.type == LT::Error || L.type == LT::Empty) continue;
        std::set<std::string> names = listNames;
        for (auto& p : L.fparams) names.erase(p);
        if (solve2.count(i) || L.type == LT::System) continue;
        if (L.type != LT::List && !usesLists(*P[i].root, names)) continue;
        if (L.type == LT::Value && isListValued(*L.expr, listNames)) L.type = LT::List;
        if (L.type == LT::Point) L.listPoints = true;
        else if (!cm && (L.type == LT::Curve || L.type == LT::Implicit || L.type == LT::Polar || L.type == LT::Parametric)) {
            family.push_back(i);  // expanded when the lists have their values
            continue;
        } else if (L.type != LT::Const && L.type != LT::List && L.type != LT::Value) {
            if (L.type == LT::FuncDef) A.funcs.erase(L.name);
            fail(L, "lists do not work in functions or in Complex mode plots");
            continue;
        }
        listLine[i] = 1;
    }
    for (const std::string& n : listNames) params.erase(n);  // a list has no slider
    std::set<std::string> boolNames;
    for (bool grew = true; grew;) {  // definitions made of approx() show true / false
        grew = false;
        for (auto& L : A.lines)
            if ((L.type == LT::Const || L.type == LT::List || L.type == LT::Value) && !L.boolean && isBoolean(*L.expr, boolNames)) {
                L.boolean = true;
                if (!L.name.empty()) boolNames.insert(L.name);
                grew = true;
            }
    }

    // constants ------------------------------------------------------------
    for (size_t i = 0; i < src.size(); ++i) {
        LineInfo& L = A.lines[i];
        if (L.type != LT::Const) continue;
        double v;
        L.literal = isLiteral(*L.expr, v);
        ParamState& ps = params[L.name];
        ps.autoCreated = false;
        if (L.literal) {
            ps.v = cd(v, 0);
            ps.slider = true;
            if (v < ps.lo) ps.lo = std::floor(v * 1.5 - 1);
            if (v > ps.hi) ps.hi = std::ceil(v * 1.5 + 1);
        } else {
            ps.slider = false;
        }
    }

    // parameters that no constant line defines any more (a deleted or retyped line) must not linger
    for (auto it = params.begin(); it != params.end();) {
        if (!it->second.autoCreated && !consts.count(it->first)) it = params.erase(it);
        else ++it;
    }

    // undefined names -> auto sliders ---------------------------------------
    for (size_t i = 0; i < src.size(); ++i) {
        const LineInfo& L = A.lines[i];
        if (L.type == LT::Error || L.type == LT::Empty) continue;
        for (const std::string& n : lineFree[i]) {
            if (coords.count(n) || reserved.count(n)) continue;
            if (L.type == LT::Parametric && n == "t") continue;
            if (consts.count(n)) { usedNames.insert(n); continue; }
            if (L.type == LT::Const && n == L.name) continue;
            usedNames.insert(n);
            auto it = params.find(n);
            if (it == params.end()) {
                ParamState ps;
                ps.autoCreated = true;
                params[n] = ps;
            }
        }
    }
    for (auto it = params.begin(); it != params.end();) {
        if (it->second.autoCreated && !usedNames.count(it->first)) it = params.erase(it);
        else ++it;
    }

    // evaluate non-literal constants (a few passes so order does not matter) and value lines
    auto makeEnv = [&]() {
        Env env;
        env.complexMode = cm;
        env.funcs = &A.funcs;
        env.maxTerms = valueTerms;
        for (auto& kv : params) env.set(kv.first, kv.second.v);
        env.listNames = listNames;
        return env;
    };
    ListMap lists;
    auto scalar = [&](const NodeP& e, Env& env) { return evalList(e, env, lists).v[0]; };
    const int passes = std::max<int>(6, static_cast<int>(src.size()) + 1);  // one definition can wait for each other one
    for (int pass = 0; pass < passes; ++pass) {
        bool changed = false;
        for (auto& s : solve2) {  // two unknowns, in a fixed box so that the result does not depend on the view
            LineInfo& L = A.lines[s.first];
            const NodeP root = P[s.first].root, q = root->k == K::Solve ? root : root->a[1];
            std::vector<Edge> eq = {Edge{q->a[0], nullptr, false}, Edge{q->a[1], nullptr, false}};
            bool infinite = false;
            auto pts = solveSystem(eq, nullptr, makeEnv(), -50, -50, 50, 50, infinite);
            if (pts != L.points || !L.hasValue) changed = true;
            L.points = pts;
            L.hasValue = true;
            if (infinite) L.error = "infinitely many solutions";
            if (!s.second.empty()) {
                std::vector<cd> x, y;
                for (auto& p : pts) { x.push_back(p[0]); y.push_back(p[1]); }
                lists[s.second + "_x"] = x;
                lists[s.second + "_y"] = y;
            }
        }
        for (size_t i = 0; i < src.size(); ++i) {
            LineInfo& L = A.lines[i];
            if (L.type == LT::List && !L.name.empty()) {
                Env env = makeEnv();
                try {
                    std::vector<cd> v = evalList(L.expr, env, lists).v;
                    auto it = lists.find(L.name);
                    if (it == lists.end() || it->second != v) changed = true;
                    lists[L.name] = L.list = std::move(v);
                    L.hasValue = true;
                    L.error.clear();
                } catch (const std::exception& ex) {
                    L.hasValue = false;
                    L.error = ex.what();
                }
                continue;
            }
            if (L.type != LT::Const || L.literal) continue;
            Env env = makeEnv();
            try {
                cd v = scalar(L.expr, env);
                if (params[L.name].v != v || !L.hasValue) changed = true;
                params[L.name].v = v;
                L.hasValue = true;
                L.error.clear();
            } catch (const std::exception& ex) {
                L.hasValue = false;
                L.error = ex.what();
            }
        }
        if (!changed) break;
    }
    {  // series become ordinary expressions, now that sliders and constants have values
        const Env env = makeEnv();
        for (auto& L : A.lines) {
            if (L.type == LT::Error || L.type == LT::Empty) continue;
            try {
                L.expr = replaceSeries(L.expr, env);
                L.lhs = replaceSeries(L.lhs, env);
                L.rhs = replaceSeries(L.rhs, env);
                for (auto& t : L.tuple) t = replaceSeries(t, env);
                if (L.type == LT::FuncDef) A.funcs[L.name].body = L.expr;
            } catch (const std::exception& ex) {
                L.type = LT::Error;
                L.error = ex.what();
            }
        }
    }
    for (size_t i = 0; i < src.size(); ++i) {
        LineInfo& L = A.lines[i];
        if (L.type == LT::Const && L.literal) { L.value = params[L.name].v; L.hasValue = true; }
        else if (L.type == LT::Const && L.hasValue) L.value = params[L.name].v;
        if (L.type == LT::List && L.name.empty()) {
            Env env = makeEnv();
            try {
                L.list = evalList(L.expr, env, lists).v;
                L.hasValue = true;
            } catch (const std::exception& ex) {
                L.error = ex.what();
            }
        }
        if (L.type == LT::Point && L.listPoints && !solve2.count(i)) {
            Env env = makeEnv();
            try {
                const ListValue x = evalList(L.tuple[0], env, lists), y = evalList(L.tuple[1], env, lists);
                const size_t n = x.isList && y.isList ? std::min(x.v.size(), y.v.size()) : x.isList ? x.v.size() : y.isList ? y.v.size() : 1;
                auto real = [](cd v) { return std::isfinite(v.real()) && std::fabs(v.imag()) <= 1e-9 * (1 + std::fabs(v.real())); };
                for (size_t k = 0; k < n; ++k) {
                    const cd a = x.v[x.isList ? k : 0], b = y.v[y.isList ? k : 0];
                    if (real(a) && real(b)) L.points.push_back({a.real(), b.real()});
                }
            } catch (const std::exception& ex) {
                L.error = ex.what();
            }
        }
        if (listLine[i] && !L.error.empty() && !L.hasValue) L.type = LT::Error;  // a list line that cannot be calculated
        if (L.type == LT::Value) {
            Env env = makeEnv();
            try {
                L.value = scalar(L.expr, env);
                L.hasValue = true;
                L.truncated = env.truncated;
            } catch (const std::exception& ex) {
                L.error = ex.what();
                if (listLine[i]) L.type = LT::Error;
            }
        }
        if (L.type == LT::Field || (L.type == LT::FuncDef && cm && L.fparams.size() == 1)) {
            std::set<std::string> rv = {"x", "y", "t"};
            for (auto& kv : params) if (kv.second.v.imag() == 0) rv.insert(kv.first);
            L.realField = realValued(*L.expr, rv);
        }
    }
    // what a system can answer without a view
    for (size_t i = 0; i < src.size(); ++i) {
        LineInfo& L = A.lines[i];
        if (L.type != LT::System || !L.system) continue;
        SystemInfo& s = *L.system;
        Env env = makeEnv();
        std::vector<NodeP> f;
        for (auto& e : L.edges) f.push_back(e.f);
        if (cm) {
            auto roots = [&](Env& at) {
                std::vector<std::vector<cd>> out;
                if (s.unknowns.size() == 1) for (const cd& v : solveOne(f[0], "z", at, true)) out.push_back({v});
                else out = solveComplex(f, s.unknowns, at);
                return out;
            };
            s.roots = roots(env);
            for (auto& v : s.roots) {
                for (size_t k = 0; k < v.size(); ++k) s.answer += (k ? ", " : "") + s.unknowns[k] + " = " + fmtValue(v[k], true);
                s.answer += "\n";
            }
            if (s.roots.empty()) s.answer = "no solution found";
            for (const std::string& name : lineFree[i]) {  // root locus of the first slider
                auto it = params.find(name);
                if (it == params.end() || !it->second.slider) continue;
                for (int k = 0; k <= 100; ++k) {
                    Env at = env;
                    at.set(name, it->second.lo + (it->second.hi - it->second.lo) * k / 100);
                    if (s.unknowns.size() == 1) for (auto& v : roots(at)) s.locus.push_back(v[0]);
                }
                break;
            }
            continue;
        }
        if (!L.name.empty()) {  // linear program
            std::vector<Edge> constraints;
            std::vector<bool> equal;
            for (auto& c : L.tuple) {
                std::vector<NodeP> parts;
                conjuncts(c, parts);
                for (auto& q : parts) {
                    if (q->k != K::Rel || q->name == "!=") { constraints.clear(); s.answer = "use linear inequalities joined by rows"; break; }
                    const bool greater = q->name == ">" || q->name == ">=";
                    constraints.push_back(Edge{mk(K::Sub, {q->a[greater ? 1 : 0], q->a[greater ? 0 : 1]}), nullptr, false});
                    equal.push_back(q->name == "=");
                }
            }
            if (!s.answer.empty()) continue;
            const LinearProgram lp = solveLinearProgram(constraints, L.expr, L.name == "maximize", equal, env);
            s.answer = lp.answer;
            if (lp.ok) { s.marks = lp.corners; if (s.marks.empty()) s.marks.push_back(lp.at); }
            continue;
        }
        if (s.differential) continue;
        const LinearResult lin = solveLinear(f, s.unknowns, env);
        if (lin.linear && !L.region) {
            s.linear = true;
            s.steps = lin.steps;
            s.answer = lin.answer;
            if (lin.kind == 0 && s.unknowns.size() == 2) s.marks.push_back({lin.solution[0], lin.solution[1]});
        } else if (s.unknowns.size() == 3) {
            L.type = LT::Error;
            L.error = "three unknowns work only in linear systems without inequalities";
        }
    }
    for (auto& m : systemMembers)
        if (A.lines[m.owner].type == LT::System) A.lines.push_back(std::move(m));
    // curves with lists: one member for each index
    for (size_t i : family) {
        LineInfo base = A.lines[i];
        std::vector<LineInfo> members;
        bool isFamily = false;
        try {
            size_t n = 1;
            for (size_t k = 0; k < n; ++k) {
                Env env = makeEnv();
                size_t count = static_cast<size_t>(-1);
                auto item = [&](const NodeP& e) { return e ? listMember(e, k, env, lists, listNames, count) : e; };
                LineInfo m = base;
                m.expr = item(base.expr);
                m.lhs = item(base.lhs);
                m.rhs = item(base.rhs);
                m.region = item(base.region);
                for (auto& t : m.tuple) t = item(t);
                if (m.region) {
                    m.edges.clear();
                    collectEdges(m.region, nullptr, m.edges);
                }
                m.owner = static_cast<int>(i);
                if (k == 0) {
                    isFamily = count != static_cast<size_t>(-1);  // only list functions such as mean(L): one curve
                    n = isFamily ? count : 1;
                    if (n > 50) throw std::runtime_error("a family can have at most 50 curves");
                    if (n > 16 && base.type == LT::Implicit) throw std::runtime_error("a family of implicit curves can have at most 16 members");
                    if (n == 0) break;
                }
                members.push_back(std::move(m));
            }
        } catch (const std::exception& ex) {
            fail(A.lines[i], ex.what());
            continue;
        }
        if (!isFamily && !members.empty()) {
            members[0].owner = -1;
            A.lines[i] = members[0];
            continue;
        }
        A.lines[i].type = LT::Family;
        A.lines[i].familySize = static_cast<int>(members.size());
        for (auto& m : members) A.lines.push_back(std::move(m));
    }
    // lines that the GPU draws cannot use CPU-only functions; one such line would stop the whole shader
    for (size_t i = 0; i < A.lines.size(); ++i) {
        LineInfo& L = A.lines[i];
        const bool field = cm && (L.type == LT::Field || (L.type == LT::FuncDef && L.fparams.size() == 1));
        if (!field && L.type != LT::Implicit) continue;
        std::string name;
        for (const NodeP& e : {field ? L.expr : L.lhs, L.rhs, L.region})
            if (name.empty() && e) name = cpuOnlyName(*e, A.funcs);
        if (name.empty()) continue;
        const std::string message = "'" + name + "' works in y=f(x) graphs and values, not in " + (field ? "complex pictures" : "implicit curves") + " yet";
        if (L.owner >= 0) {
            A.lines[L.owner].error = message;
            L.type = LT::Empty;
        } else {
            L.type = LT::Error;
            L.error = message;
        }
    }
    return A;
}

}  // namespace calc
