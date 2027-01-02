// A small JSON reader and writer helpers, for the settings file and the graph files.
#pragma once
#include <cmath>
#include <cstdio>
#include <locale>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace json {
struct Value {
    enum Type { Null, Bool, Number, String, Array, Object };
    Type type = Null;
    bool flag = false;
    double number = 0;
    std::string text;
    std::vector<Value> items;                           // Array
    std::vector<std::pair<std::string, Value>> fields;  // Object, in file order
    const Value* get(const std::string& key) const {   // the last one wins
        for (size_t i = fields.size(); i-- > 0;)
            if (fields[i].first == key) return &fields[i].second;
        return nullptr;
    }
};

inline void utf8(std::string& out, unsigned c) {
    if (c < 0x80) out += static_cast<char>(c);
    else if (c < 0x800) { out += static_cast<char>(0xC0 | (c >> 6)); out += static_cast<char>(0x80 | (c & 0x3F)); }
    else if (c < 0x10000) { out += static_cast<char>(0xE0 | (c >> 12)); out += static_cast<char>(0x80 | ((c >> 6) & 0x3F)); out += static_cast<char>(0x80 | (c & 0x3F)); }
    else {
        out += static_cast<char>(0xF0 | (c >> 18)); out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F)); out += static_cast<char>(0x80 | (c & 0x3F));
    }
}
inline std::string quote(const std::string& s) {
    std::string out = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') { out += '\\'; out += c; }
        else if (static_cast<unsigned char>(c) < 32) {
            char b[8];
            std::snprintf(b, sizeof b, "\\u%04x", c);
            out += b;
        } else out += c;
    }
    return out + "\"";
}
// the shortest text that reads back as the same value; JSON has no infinity, so that becomes 0
template <class T>
std::string num(T v) {
    if (!std::isfinite(static_cast<double>(v))) return "0";
    for (int digits = 1;; ++digits) {
        std::ostringstream o;
        o.imbue(std::locale::classic());
        o.precision(digits);
        o << v;
        std::istringstream in(o.str());
        in.imbue(std::locale::classic());
        T back{};
        in >> back;
        if (back == v || digits >= 17) return o.str();
    }
}

struct Parser {
    const std::string& s;
    size_t i = 0;
    int depth = 0;
    size_t count = 0;
    void space() { while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) ++i; }
    bool take(char c) {
        space();
        if (i < s.size() && s[i] == c) { ++i; return true; }
        return false;
    }
    bool word(const char* w) {
        const std::string t = w;
        if (s.compare(i, t.size(), t) != 0) return false;
        i += t.size();
        return true;
    }
    bool hex4(unsigned& v) {
        if (i + 4 > s.size()) return false;
        v = 0;
        for (int k = 0; k < 4; ++k) {
            const char c = s[i++];
            if (c >= '0' && c <= '9') v = v * 16 + (c - '0');
            else if ((c | 32) >= 'a' && (c | 32) <= 'f') v = v * 16 + ((c | 32) - 'a' + 10);
            else return false;
        }
        return true;
    }
    bool text(std::string& out) {
        if (!take('"')) return false;
        while (i < s.size()) {
            const char c = s[i++];
            if (c == '"') return true;
            if (c != '\\') { out += c; continue; }
            if (i >= s.size()) return false;
            const char e = s[i++];
            if (e == '"' || e == '\\' || e == '/') out += e;
            else if (e == 'b') out += '\b';
            else if (e == 'f') out += '\f';
            else if (e == 'n') out += '\n';
            else if (e == 'r') out += '\r';
            else if (e == 't') out += '\t';
            else if (e == 'u') {
                unsigned v, low;
                if (!hex4(v) || (v >= 0xDC00 && v < 0xE000)) return false;
                if (v >= 0xD800 && v < 0xDC00) {  // two halves of one character
                    if (!word("\\u") || !hex4(low) || low < 0xDC00 || low >= 0xE000) return false;
                    v = 0x10000 + ((v - 0xD800) << 10) + (low - 0xDC00);
                }
                utf8(out, v);
            } else return false;
        }
        return false;
    }
    bool value(Value& v) {
        space();
        if (i >= s.size() || ++depth > 50 || ++count > 100000) return false;
        bool ok = true;
        const char c = s[i];
        if (c == '"') { v.type = Value::String; ok = text(v.text); }
        else if (c == '{' || c == '[') {
            const bool object = c == '{';
            const char close = object ? '}' : ']';
            v.type = object ? Value::Object : Value::Array;
            ++i;
            if (!take(close)) {
                do {
                    std::string key;
                    Value item;
                    if (object) ok = text(key) && take(':');
                    ok = ok && value(item);
                    if (object) v.fields.emplace_back(std::move(key), std::move(item));
                    else v.items.push_back(std::move(item));
                } while (ok && take(','));
                ok = ok && take(close);
            }
        } else if (word("true")) { v.type = Value::Bool; v.flag = true; }
        else if (word("false")) v.type = Value::Bool;
        else if (word("null")) v.type = Value::Null;
        else {
            const size_t from = i;
            while (i < s.size() && std::string("+-.0123456789eE").find(s[i]) != std::string::npos) ++i;
            std::istringstream in(s.substr(from, i - from));
            in.imbue(std::locale::classic());  // the point stays a point in every system language
            in >> v.number;
            v.type = Value::Number;
            ok = i > from && !in.fail() && in.eof() && std::isfinite(v.number);
            if (!ok && i > from && in.eof()) { v.type = Value::Null; ok = true; }  // 1e999: keep the default
        }
        --depth;
        return ok;
    }
};
// false if the text is not exactly one JSON value
inline bool parse(const std::string& text, Value& out) {
    Parser p{text};
    if (!p.value(out)) return false;
    p.space();
    return p.i == text.size();
}

// ---- reading with a default: a missing value or a wrong type changes nothing --------------------------------------
inline void read(const Value& o, const char* key, bool& v) {
    const Value* x = o.get(key);
    if (x && x->type == Value::Bool) v = x->flag;
}
template <class T>
void read(const Value& o, const char* key, T& v, double lo, double hi) {
    const Value* x = o.get(key);
    if (x && x->type == Value::Number) v = static_cast<T>(std::fmin(std::fmax(x->number, lo), hi));
}
}  // namespace json
