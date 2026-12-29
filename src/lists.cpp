// Lists: [1,2,3], ranges [1...10], elementwise operations and list functions. CPU only.
// A list expression is evaluated in two steps. First, each list part becomes a placeholder variable.
// Then the scalar evaluator runs once for each index.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "calc.hpp"

namespace calc {
namespace {
constexpr size_t kMaxList = 10000;

[[noreturn]] void fail(const std::string& m) { throw std::runtime_error(m); }

bool isBinder(K k) { return k == K::Sum || k == K::Prod || k == K::Iter || k == K::Esc || k == K::Int || k == K::Limit || k == K::RegionInt || k == K::PathInt || k == K::Search; }

cd scalarOf(const NodeP& n, Env& env, const ListMap& lists) {
    ListValue v = evalList(n, env, lists);
    if (v.isList) fail("a list cannot contain a list");
    return v.v[0];
}

std::vector<cd> range(const Node& n, Env& env, const ListMap& lists) {
    auto real = [&](const NodeP& e) {
        cd v = scalarOf(e, env, lists);
        if (v.imag() != 0 || !std::isfinite(v.real())) fail("the limits of a range must be finite real numbers");
        return v.real();
    };
    const double a = real(n.a.front()), b = real(n.a.back());
    const double step = n.a.size() == 3 ? real(n.a[1]) - a : (b >= a ? 1.0 : -1.0);
    const double steps = (b - a) / step;
    if (step == 0 || steps < 0) fail("the step of the range does not go towards its end");
    if (!(steps < kMaxList)) fail("a list can have at most 10000 items");
    std::vector<cd> out(static_cast<size_t>(std::floor(steps + 1e-9)) + 1);
    for (size_t i = 0; i < out.size(); ++i) out[i] = a + step * static_cast<double>(i);
    return out;
}

cd reduce(const std::string& op, const std::vector<cd>& v) {
    if (op == "length") return static_cast<double>(v.size());
    cd sum = 0;
    for (const cd& x : v) sum += x;
    if (op == "total") return sum;
    if (v.empty()) return cd(NAN, NAN);
    const cd mean = sum / static_cast<double>(v.size());
    if (op == "mean") return mean;
    if (op == "dispersion" || op == "stdev") {  // population variance and its root
        double s = 0;
        for (const cd& x : v) s += std::norm(x - mean);
        s /= static_cast<double>(v.size());
        return op == "stdev" ? std::sqrt(s) : s;
    }
    if (op == "median") {  // by real part
        std::vector<cd> w = v;
        for (const cd& x : w)
            if (std::isnan(x.real())) return x;
        std::sort(w.begin(), w.end(), [](const cd& a, const cd& b) { return a.real() < b.real(); });
        return (w[(w.size() - 1) / 2] + w[w.size() / 2]) * 0.5;
    }
    if (op == "range") return reduce("max", v) - reduce("min", v);
    cd best = v[0];
    for (const cd& x : v) {
        if (std::isnan(x.real())) return x;
        if (op == "min" ? x.real() < best.real() : x.real() > best.real()) best = x;
    }
    return best;
}

struct Slot { std::string name; std::vector<cd> items; bool isList = true; };

cd item(const std::vector<cd>& items, cd index) {  // 1-based; outside the list the value is undefined
    const double k = std::round(index.real());
    if (index.imag() != 0 || !(std::fabs(index.real() - k) < 1e-9) || k < 1 || k > static_cast<double>(items.size())) return cd(NAN, NAN);
    return items[static_cast<size_t>(k) - 1];
}

// [body for var \in source]: the body runs once for each item of the source
std::vector<cd> comprehension(const Node& n, Env& env, const ListMap& lists) {
    const ListValue source = evalList(n.a[1], env, lists);
    if (!source.isList) fail("write a list after \\in, for example [1...5]");
    ListMap inner = lists;  // the loop variable hides a list of the same name
    inner.erase(n.name);
    const std::set<std::string> outerNames = env.listNames;
    env.listNames.erase(n.name);
    env.set(n.name, 0);  // makes room in env.vals
    const int id = intern(n.name), mark = env.slotCount;
    std::vector<cd> out;
    for (const cd& value : source.v) {
        if (++env.forSteps > 200000) fail("too many steps in `for` loops");
        env.slotCount = mark;  // the placeholders of the last step are free again
        env.set(n.name, value);
        const ListValue r = evalList(n.a[0], env, inner);
        if (n.num == 1) out.insert(out.end(), r.v.begin(), r.v.end());  // `for` with a second variable
        else if (r.isList) fail("a list cannot contain a list");
        else out.push_back(r.v[0]);
        if (out.size() > kMaxList) fail("a list can have at most 10000 items");
    }
    env.def[id] = 0;
    env.listNames = outerNames;
    return out;
}

// Copy of `n` in which each list part is a placeholder variable; the items go to `slots`.
NodeP lift(const NodeP& n, Env& env, const ListMap& lists, const std::set<std::string>& names, std::vector<Slot>& slots) {
    auto placeholder = [&]() { return mk(K::Var, {}, "#" + std::to_string(env.slotCount++)); };
    auto bind = [&](std::vector<cd> items) {
        NodeP v = placeholder();
        slots.push_back({v->name, std::move(items)});
        return v;
    };
    if (n->k == K::Var) {
        if (!names.count(n->name)) return n;
        auto it = lists.find(n->name);
        if (it == lists.end()) fail("the list " + n->name + " has no value (look at its definition)");
        return bind(it->second);
    }
    if (n->k == K::List) {
        if (n->a.size() > kMaxList) fail("a list can have at most 10000 items");
        std::vector<cd> items;
        for (auto& e : n->a) items.push_back(scalarOf(e, env, lists));
        return bind(std::move(items));
    }
    if (n->k == K::Range) return bind(range(*n, env, lists));
    if (n->k == K::Solve) {
        if (n->a.size() != 1) fail("use a solve with two unknowns in its own line: S = solve(...)");
        std::set<std::string> other = names;
        other.erase(n->name);
        if (usesLists(*n->a[0], other)) fail("solve does not work with lists inside");
        const bool had = intern(n->name) < static_cast<int>(env.def.size()) && env.def[intern(n->name)];
        const cd old = had ? env.vals[intern(n->name)] : cd(0);
        std::vector<cd> roots = solveOne(n->a[0], n->name, env, env.complexMode);
        if (had) env.set(n->name, old);
        return bind(std::move(roots));
    }
    if (n->k == K::For) {
        // the loop variable can shadow an outer value: restore it afterwards
        const int id = intern(n->name);
        const bool had = id < static_cast<int>(env.def.size()) && env.def[id];
        const cd old = had ? env.vals[id] : cd(0);
        std::vector<cd> items = comprehension(*n, env, lists);
        if (had) env.set(n->name, old);
        return bind(std::move(items));
    }
    if (n->k == K::Index && (n->a[1]->k == K::Rel || n->a[1]->k == K::And)) {  // L[L>2]
        const ListValue items = evalList(n->a[0], env, lists);
        if (!items.isList) fail("only a list can be filtered");
        const ListValue keep = evalList(mk(K::Piece, {n->a[1], mk(K::Num, {}, "", 1), mk(K::Num, {}, "", 0)}), env, lists);
        std::vector<cd> out;
        for (size_t i = 0; i < items.v.size() && (!keep.isList || i < keep.v.size()); ++i)
            if (keep.v[keep.isList ? i : 0].real() != 0) out.push_back(items.v[i]);
        return bind(std::move(out));
    }
    if (n->k == K::Index) {
        const ListValue items = evalList(n->a[0], env, lists), index = evalList(n->a[1], env, lists);
        if (!items.isList) fail("only a list has items: write L[2] for a list L");
        if (index.isList) {
            std::vector<cd> out;
            for (const cd& k : index.v) out.push_back(item(items.v, k));
            return bind(std::move(out));
        }
        NodeP v = placeholder();
        env.set(v->name, item(items.v, index.v[0]));
        slots.push_back({v->name, {}, false});
        return v;
    }
    if (n->k == K::Reduce && n->name == "sort") {  // by real part
        std::vector<cd> v = evalList(n->a[0], env, lists).v;
        std::stable_sort(v.begin(), v.end(), [](const cd& a, const cd& b) { return a.real() < b.real() || (!std::isnan(a.real()) && std::isnan(b.real())); });
        return bind(std::move(v));
    }
    if (n->k == K::Reduce) {  // a list goes in, one number comes out
        const cd r = reduce(n->name, evalList(n->a[0], env, lists).v);
        NodeP v = placeholder();  // made after the recursion, so that its number is free
        env.set(v->name, r);
        slots.push_back({v->name, {}, false});
        return v;
    }
    if (isBinder(n->k)) {
        if (usesLists(*n, names)) fail("lists inside sums, products, loops, integrals and limits are not supported yet");
        return n;
    }
    NodeP c = std::make_shared<Node>(*n);
    for (auto& k : c->a) k = lift(k, env, lists, names, slots);
    return c;
}
}  // namespace

bool usesLists(const Node& n, const std::set<std::string>& names) {
    if (n.k == K::List || n.k == K::Range || n.k == K::Reduce || n.k == K::Index || n.k == K::For || n.k == K::Solve) return true;
    if (n.k == K::Var) return names.count(n.name) > 0;
    const bool binder = isBinder(n.k);
    for (size_t i = 0; i < n.a.size(); ++i) {
        if (binder && i + 1 == n.a.size() && names.count(n.name)) {  // the bound variable hides a list of the same name
            std::set<std::string> inner = names;
            inner.erase(n.name);
            if (usesLists(*n.a[i], inner)) return true;
        } else if (usesLists(*n.a[i], names)) return true;
    }
    return false;
}

bool isListValued(const Node& n, const std::set<std::string>& names) {
    if (n.k == K::List || n.k == K::Range || n.k == K::For || n.k == K::Solve) return true;
    if (n.k == K::Index) return n.a[1]->k == K::Rel || n.a[1]->k == K::And || isListValued(*n.a[1], names);
    if (n.k == K::Reduce && n.name == "sort") return true;
    if (n.k == K::Var) return names.count(n.name) > 0;
    if (n.k == K::Reduce || isBinder(n.k)) return false;
    for (auto& k : n.a)
        if (isListValued(*k, names)) return true;
    return false;
}

ListValue evalList(const NodeP& n, Env& env, const ListMap& lists) {
    std::set<std::string> names = env.listNames;
    for (auto& kv : lists) names.insert(kv.first);
    if (!usesLists(*n, names)) return {false, {eval(*n, env)}};
    std::vector<Slot> slots;
    const NodeP body = lift(n, env, lists, names, slots);
    bool isList = false;
    size_t len = 0;
    for (const Slot& s : slots) {
        if (!s.isList) continue;
        len = isList ? std::min(len, s.items.size()) : s.items.size();  // the shortest list sets the length
        isList = true;
    }
    ListValue out{isList, {}};
    for (size_t i = 0; i < (isList ? len : 1); ++i) {
        for (const Slot& s : slots)
            if (s.isList) env.set(s.name, s.items[i]);
        out.v.push_back(eval(*body, env));
    }
    return out;
}

NodeP listMember(const NodeP& n, size_t i, Env& env, const ListMap& lists, const std::set<std::string>& names, size_t& count) {
    auto number = [](cd v) { return mk(K::Num, {}, "", std::fabs(v.imag()) <= 1e-9 * (1 + std::fabs(v.real())) ? v.real() : NAN); };
    if (!usesLists(*n, names)) return n;
    if (n->k == K::List) {  // the item can contain x, y or t
        count = std::min(count, n->a.size());
        if (i >= n->a.size()) return number(cd(NAN, 0));
        if (isListValued(*n->a[i], names)) fail("a list cannot contain a list");
        return listMember(n->a[i], i, env, lists, names, count);
    }
    if (n->k == K::Var || n->k == K::Solve || n->k == K::Range || n->k == K::Reduce || n->k == K::Index || n->k == K::For) {
        const ListValue v = evalList(n, env, lists);
        if (!v.isList) return number(v.v[0]);
        count = std::min(count, v.v.size());
        return number(i < v.v.size() ? v.v[i] : cd(NAN, 0));
    }
    if (isBinder(n->k)) fail("lists inside sums, products, loops, integrals and limits are not supported yet");
    NodeP c = std::make_shared<Node>(*n);
    for (auto& k : c->a) k = listMember(k, i, env, lists, names, count);
    return c;
}

std::string fmtBool(cd v) { return std::isnan(v.real()) ? "undefined" : v.real() != 0 ? "true" : "false"; }

bool isBoolean(const Node& n, const std::set<std::string>& names) {
    if (n.k == K::Piece) return n.name == "approx";
    if (n.k == K::Var) return names.count(n.name) > 0;
    if (n.k == K::Index || n.k == K::For) return isBoolean(*n.a[0], names);
    if (n.k != K::List || n.a.empty()) return false;
    for (auto& e : n.a)
        if (!isBoolean(*e, names)) return false;
    return true;
}

std::string fmtList(const std::vector<cd>& v, bool complexMode, size_t maxShown, bool boolean) {
    std::string s = "[";
    for (size_t i = 0; i < v.size() && i < maxShown; ++i) s += (i ? ", " : "") + (boolean ? fmtBool(v[i]) : fmtValue(v[i], complexMode));
    if (v.size() > maxShown) s += ", ...] (" + std::to_string(v.size()) + " items)";
    else s += "]";
    return s;
}
}  // namespace calc
