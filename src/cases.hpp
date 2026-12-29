// \begin{cases} ... \end{cases} is rewritten to forms that the parser and the editor already know:
//   rows "value & condition"  ->  \left\{condition:value, ..., default\right\}
//   rows without &            ->  relation, relation   (a system)
#pragma once
#include <string>
#include <vector>

namespace calc {
// The rows of an environment body (split at \\ outside braces), each cut into cells at &.
inline std::vector<std::vector<std::string>> splitRows(const std::string& body) {
    std::vector<std::vector<std::string>> rows(1, {""});
    int depth = 0, env = 0;
    for (size_t i = 0; i < body.size(); ++i) {
        const char c = body[i];
        if (c == '{') ++depth;
        if (c == '}') --depth;
        if (body.compare(i, 7, "\\begin{") == 0) ++env;
        if (body.compare(i, 5, "\\end{") == 0) --env;
        if (depth == 0 && env == 0 && body.compare(i, 2, "\\\\") == 0) { rows.push_back({""}); ++i; }
        else if (depth == 0 && env == 0 && c == '&') rows.back().push_back("");
        else {
            rows.back().back() += c;
            if (c == '\\' && i + 1 < body.size()) rows.back().back() += body[++i];  // \{ \& \, stay whole
        }
    }
    return rows;
}

// A line that is a system: \begin{system}, or cases without &. Its equations are solved together.
inline bool isSystemLine(const std::string& s) {
    return s.find("\\begin{system}") != std::string::npos ||
           (s.find("\\begin{cases}") != std::string::npos && s.find('&') == std::string::npos);
}

inline std::string rewriteCases(std::string s) {
    auto erase = [](std::string& t, const std::string& what) {
        for (size_t p; (p = t.find(what)) != std::string::npos;) t.erase(p, what.size());
    };
    auto trim = [](std::string t) {
        const size_t a = t.find_first_not_of(" \t\n"), b = t.find_last_not_of(" \t\n,");
        return a == std::string::npos || b == std::string::npos || b < a ? std::string() : t.substr(a, b - a + 1);
    };
    for (const std::string env : {"cases", "system"}) {
        const std::string open = "\\begin{" + env + "}", close = "\\end{" + env + "}";
        for (size_t at; (at = s.rfind(open)) != std::string::npos;) {  // the innermost first
            const size_t end = s.find(close, at);
            if (end == std::string::npos) break;  // the parser reports it
            const auto rows = splitRows(s.substr(at + open.size(), end - at - open.size()));
            bool pieces = false;
            for (auto& r : rows) pieces = pieces || r.size() > 1;
            std::string out;
            for (auto& r : rows) {
                std::string value = trim(r[0]), cond = r.size() > 1 ? r[1] : "";
                for (const char* w : {"\\text{if }", "\\text{if}", "\\text{ if }", "\\text{otherwise}"}) erase(cond, w);
                cond = trim(cond);
                if (value.empty()) continue;
                out += (out.empty() ? "" : ",") + (cond.empty() ? value : cond + ":" + value);
            }
            if (pieces) out = "\\left\\{" + out + "\\right\\}";
            s.replace(at, end + close.size() - at, out);
        }
    }
    return s;
}
}  // namespace calc
