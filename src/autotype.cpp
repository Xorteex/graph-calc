#include "autotype.hpp"

#include <cctype>
#include <cstring>
#include <map>

namespace calc {
namespace {
// \x01 = caret position, \x01..\x02 = selected placeholder text
const std::map<std::string, std::string>& table() {
    static const std::map<std::string, std::string> t = [] {
        std::map<std::string, std::string> m = {
            {"sum", "\\sum_{\x01n=1\x02}^{}"},
            {"prod", "\\prod_{\x01n=1\x02}^{}"},
            {"iter", "\\operatorname{iter}_{\x01w=z\x02}^{20}\\left(\\right)"},
            {"esc", "\\operatorname{esc}_{\x01w=0\x02}^{200}\\left(\\right)"},
            {"sqrt", "\\sqrt{\x01}"},
            {"frac", "\\frac{\x01}{}"},
            {"abs", "\\left|\x01\\right|"},
            {"floor", "\\lfloor\x01\\rfloor"},
            {"ceil", "\\lceil\x01\\rceil"},
            {"conj", "\\overline{\x01}"},
            {"asin", "\\arcsin"}, {"acos", "\\arccos"}, {"atan", "\\arctan"},
            {"mod", "\\operatorname{mod}"}, {"sign", "\\operatorname{sign}"}, {"round", "\\operatorname{round}"},
            {"Re", "\\operatorname{Re}"}, {"Im", "\\operatorname{Im}"}, {"arg", "\\operatorname{arg}"},
            {"atan2", "\\operatorname{atan2}"},
            {"infty", "\\infty"}, {"infinity", "\\infty"},
        };
        for (const char* f : {"sin", "cos", "tan", "sec", "csc", "cot", "sinh", "cosh", "tanh", "arcsin", "arccos",
                              "arctan", "ln", "log", "exp", "min", "max", "pi", "tau", "alpha", "beta", "gamma",
                              "delta", "epsilon", "theta", "lambda", "sigma", "omega", "phi", "psi", "zeta", "Gamma",
                              "Delta", "Theta", "Lambda", "Phi", "Psi", "Omega"})
            m[f] = std::string("\\") + f;
        return m;
    }();
    return t;
}

bool isAlpha(char c) { return std::isalpha(static_cast<unsigned char>(c)) != 0; }

// If the letters just before `cur` form a known word, replace them by its LaTeX template.
void tryExpand(TextEdit& e) {
    int cur = e.cursor, w = cur;
    while (w > 0 && isAlpha(e.text[w - 1])) --w;
    if (w == cur) return;
    if (w > 0 && e.text[w - 1] == '\\') return;  // already a command
    static const char* inName[] = {"\\operatorname{", "\\mathrm{", "\\text{", "\\mathit{"};
    for (const char* p : inName) {
        size_t n = std::strlen(p);
        if (static_cast<size_t>(w) >= n && e.text.compare(w - n, n, p) == 0) return;  // typing a name inside braces
    }
    auto it = table().find(e.text.substr(w, cur - w));
    if (it == table().end()) return;
    std::string exp;
    int a = -1, b = -1;
    for (char c : it->second) {
        if (c == '\x01') a = static_cast<int>(exp.size());
        else if (c == '\x02') b = static_cast<int>(exp.size());
        else exp += c;
    }
    e.text.replace(w, cur - w, exp);
    if (a < 0) a = static_cast<int>(exp.size());
    e.cursor = w + (b >= 0 ? b : a);
    e.selA = b >= 0 ? w + a : -1;
    e.selB = b >= 0 ? w + b : -1;
}

int groupExit(const std::string& s, int from, int* closeStart);

// `)` typed inside a ^{} / _{} / {} group whose "(" lives outside it: leave the group first (Desmos does this too).
void leaveGroupsForParen(TextEdit& e) {
    for (int guard = 0; guard < 8; ++guard) {
        int depth = 0, start = -1;
        for (int i = e.cursor - 1; i >= 0; --i) {
            if (e.text[i] == '}') ++depth;
            else if (e.text[i] == '{') { if (depth == 0) { start = i; break; } --depth; }
        }
        if (start < 0) return;
        int inside = 0, outside = 0;
        for (int i = start + 1; i < e.cursor; ++i) inside += e.text[i] == '(' ? 1 : e.text[i] == ')' ? -1 : 0;
        for (int i = 0; i < start; ++i) outside += e.text[i] == '(' ? 1 : e.text[i] == ')' ? -1 : 0;
        if (inside > 0 || outside <= 0) return;
        int x = groupExit(e.text, e.cursor, nullptr);
        if (x < 0) return;
        e.cursor = x;
    }
}

void typeChar(TextEdit& e, char ch) {
    e.selA = e.selB = -1;
    if (ch == ')') leaveGroupsForParen(e);
    if (ch == '}' && e.cursor < static_cast<int>(e.text.size()) && e.text[e.cursor] == '}') {  // step over }
        ++e.cursor;
        return;
    }
    e.text.insert(e.cursor, 1, ch);
    ++e.cursor;
    if (ch == '^' || ch == '_') {
        if (!(e.cursor < static_cast<int>(e.text.size()) && e.text[e.cursor] == '{')) {
            e.text.insert(e.cursor, "{}");
            ++e.cursor;
        }
    } else if (isAlpha(ch)) {
        tryExpand(e);
    }
}

// index just after the matching closer of the group the position `from` is inside; -1 if none.
int groupExit(const std::string& s, int from, int* closeStart) {
    int depth = 0;
    for (int i = from; i < static_cast<int>(s.size()); ++i) {
        if (s[i] == '{') ++depth;
        else if (s[i] == '}') {
            if (depth == 0) { if (closeStart) *closeStart = i; return i + 1; }
            --depth;
        } else if (s.compare(i, 5, "\\left") == 0) { ++depth; i += 4; }
        else if (s.compare(i, 6, "\\right") == 0) {
            if (depth == 0) { if (closeStart) *closeStart = i; return std::min<int>(i + 7, s.size()); }
            --depth;
            i += 5;
        }
    }
    return -1;
}
}  // namespace

bool autoFormat(const std::string& prev, const std::string& cur, int caret, TextEdit& out) {
    size_t n1 = prev.size(), n2 = cur.size(), i = 0, j = 0;
    while (i < n1 && i < n2 && prev[i] == cur[i]) ++i;
    while (j < n1 - i && j < n2 - i && prev[n1 - 1 - j] == cur[n2 - 1 - j]) ++j;
    std::string del = prev.substr(i, n1 - i - j), ins = cur.substr(i, n2 - i - j);

    if (ins.empty() && del == "{") {  // backspace removed the { of an empty ^{} / _{}
        if (i > 0 && (cur[i - 1] == '^' || cur[i - 1] == '_') && i < n2 && cur[i] == '}') {
            out.text = cur;
            out.text.erase(i, 1);
            out.cursor = static_cast<int>(i);
            out.selA = out.selB = -1;
            return true;
        }
        return false;
    }
    if (!del.empty() || ins.empty() || ins.size() > 6) return false;
    int pos = caret - static_cast<int>(ins.size());  // typing: insert `ins` into prev at pos
    if (pos < 0 || static_cast<size_t>(pos) > n1 || cur.compare(pos, ins.size(), ins) != 0) pos = static_cast<int>(i);
    TextEdit e;
    e.text = prev;
    e.cursor = pos;
    for (char c : ins) typeChar(e, c);
    if (e.text == cur && e.cursor == caret && e.selA < 0) return false;
    out = e;
    return true;
}

bool jumpNext(const std::string& s, int caret, TextEdit& out) {
    int e = groupExit(s, caret, nullptr);
    if (e < 0) return false;
    out.text = s;
    out.selA = out.selB = -1;
    int open = -1;
    if (s.compare(e, 2, "^{") == 0 || s.compare(e, 2, "_{") == 0) open = e + 2;
    else if (e < static_cast<int>(s.size()) && s[e] == '{') open = e + 1;
    else if (s.compare(e, 6, "\\left(") == 0 || s.compare(e, 6, "\\left|") == 0) open = e + 6;
    if (open < 0) { out.cursor = e; return true; }
    int close = -1;
    groupExit(s, open, &close);
    out.cursor = open;
    if (close > open) { out.selA = open; out.selB = close; out.cursor = close; }  // select prefilled content
    return true;
}
}  // namespace calc
