// json.hpp — the little JSON the helper needs: parse what the compositors and the settings files say, write what the
// shell reads. Objects keep their order (a vector of pairs: they are small, and the output reads like the input).
#pragma once
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace js {

struct Value {
    enum Type { Null, Bool, Num, Str, Arr, Obj } t = Null;
    bool b = false;
    double n = 0;
    bool real = false;              // written with a point or an exponent (1.0 is not 1): Python prints it as a float
    std::string s;
    std::vector<Value> a;
    std::vector<std::pair<std::string, Value>> o;

    Value() = default;
    Value(std::nullptr_t) {}
    Value(bool v) : t(Bool), b(v) {}
    Value(int v) : t(Num), n(v) {}
    Value(unsigned v) : t(Num), n(v) {}
    Value(long v) : t(Num), n(double(v)) {}
    Value(long long v) : t(Num), n(double(v)) {}
    Value(unsigned long v) : t(Num), n(double(v)) {}
    Value(unsigned long long v) : t(Num), n(double(v)) {}
    Value(double v) : t(Num), n(v), real(true) {}
    Value(const char* v) : t(Str), s(v) {}
    Value(std::string v) : t(Str), s(std::move(v)) {}
    static Value object() { Value v; v.t = Obj; return v; }
    static Value array() { Value v; v.t = Arr; return v; }

    bool isNull() const { return t == Null; }
    bool isObj() const { return t == Obj; }
    bool isArr() const { return t == Arr; }
    bool isStr() const { return t == Str; }
    bool isNum() const { return t == Num; }
    bool isBool() const { return t == Bool; }
    bool has(const std::string& k) const {
        for (auto& p : o) if (p.first == k) return true;
        return false;
    }
    const Value& operator[](const std::string& k) const {
        static const Value none;
        for (auto& p : o) if (p.first == k) return p.second;
        return none;
    }
    const Value& operator[](size_t i) const {
        static const Value none;
        return i < a.size() ? a[i] : none;
    }
    double num(double def = 0) const { return t == Num ? n : def; }
    long long integer(long long def = 0) const { return t == Num ? (long long)n : def; }
    std::string str(const std::string& def = "") const { return t == Str ? s : def; }
    bool truthy() const {
        switch (t) {
        case Bool: return b;
        case Num: return n != 0;
        case Str: return !s.empty();
        case Arr: return !a.empty();
        case Obj: return true;
        default: return false;
        }
    }
    Value& set(const std::string& k, Value v) {
        for (auto& p : o) if (p.first == k) { p.second = std::move(v); return *this; }
        o.emplace_back(k, std::move(v));
        return *this;
    }
    Value& push(Value v) { a.push_back(std::move(v)); return *this; }
};

inline std::string quote(const std::string& in) {
    std::string out = "\"";
    for (unsigned char c : in) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        default:
            if (c < 0x20) { char buf[8]; snprintf(buf, sizeof buf, "\\u%04x", c); out += buf; }
            else out += char(c);
        }
    }
    return out + "\"";
}

// Python's repr() of a float: the shortest digits that read back the same, a point always ("2.0"), an exponent only
// below 1e-4 or from 1e16 ("1e-05")
inline std::string repr(double v) {
    if (std::isnan(v)) return "nan";
    if (std::isinf(v)) return v > 0 ? "inf" : "-inf";
    if (v == 0) return std::signbit(v) ? "-0.0" : "0.0";
    char buf[64];
    for (int p = 1; p <= 17; p++) {
        snprintf(buf, sizeof buf, "%.*e", p - 1, v);
        if (strtod(buf, nullptr) == v) break;
    }
    std::string s = buf;
    bool neg = s[0] == '-';
    if (neg) s.erase(0, 1);
    size_t e = s.find('e');
    int exp = atoi(s.c_str() + e + 1);
    std::string digits;
    for (size_t i = 0; i < e; i++) if (s[i] >= '0' && s[i] <= '9') digits += s[i];
    while (digits.size() > 1 && digits.back() == '0') digits.pop_back();
    std::string out;
    if (exp >= -4 && exp < 16) {
        if (exp >= 0) {
            std::string ip = digits.substr(0, std::min<size_t>(digits.size(), size_t(exp) + 1));
            while (ip.size() < size_t(exp) + 1) ip += '0';
            std::string fp = digits.size() > size_t(exp) + 1 ? digits.substr(size_t(exp) + 1) : "0";
            out = ip + "." + fp;
        } else out = "0." + std::string(size_t(-exp - 1), '0') + digits;
    } else {
        out = digits.substr(0, 1) + (digits.size() > 1 ? "." + digits.substr(1) : "");
        char eb[16];
        snprintf(eb, sizeof eb, "e%c%02d", exp < 0 ? '-' : '+', exp < 0 ? -exp : exp);
        out += eb;
    }
    return (neg ? "-" : "") + out;
}

inline void dumpTo(const Value& v, std::string& out) {
    switch (v.t) {
    case Value::Null: out += "null"; break;
    case Value::Bool: out += v.b ? "true" : "false"; break;
    case Value::Num: {
        if (!std::isfinite(v.n)) { out += "null"; break; }
        if (v.real) { out += repr(v.n); break; }
        char buf[32];
        if (v.n == std::floor(v.n) && std::fabs(v.n) < 1e15) snprintf(buf, sizeof buf, "%lld", (long long)v.n);
        else snprintf(buf, sizeof buf, "%.10g", v.n);
        out += buf;
        break;
    }
    case Value::Str: out += quote(v.s); break;
    case Value::Arr:
        out += '[';
        for (size_t i = 0; i < v.a.size(); i++) { if (i) out += ','; dumpTo(v.a[i], out); }
        out += ']';
        break;
    case Value::Obj:
        out += '{';
        for (size_t i = 0; i < v.o.size(); i++) {
            if (i) out += ',';
            out += quote(v.o[i].first);
            out += ':';
            dumpTo(v.o[i].second, out);
        }
        out += '}';
        break;
    }
}
inline std::string dump(const Value& v) { std::string out; dumpTo(v, out); return out; }

struct Parser {
    const std::string& s;
    size_t i = 0;
    bool ok = true;
    explicit Parser(const std::string& in) : s(in) {}
    void ws() { while (i < s.size() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r' || s[i] == '\t')) i++; }
    bool lit(const char* w) {
        size_t n = 0;
        while (w[n]) n++;
        if (s.compare(i, n, w) == 0) { i += n; return true; }
        return false;
    }
    static void utf8(std::string& out, uint32_t cp) {
        if (cp < 0x80) out += char(cp);
        else if (cp < 0x800) { out += char(0xC0 | (cp >> 6)); out += char(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { out += char(0xE0 | (cp >> 12)); out += char(0x80 | ((cp >> 6) & 0x3F)); out += char(0x80 | (cp & 0x3F)); }
        else { out += char(0xF0 | (cp >> 18)); out += char(0x80 | ((cp >> 12) & 0x3F)); out += char(0x80 | ((cp >> 6) & 0x3F)); out += char(0x80 | (cp & 0x3F)); }
    }
    uint32_t hex4() {
        if (i + 4 > s.size()) { ok = false; return 0; }
        uint32_t v = 0;
        for (int k = 0; k < 4; k++) {
            char c = s[i++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= uint32_t(c - '0');
            else if (c >= 'a' && c <= 'f') v |= uint32_t(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= uint32_t(c - 'A' + 10);
            else { ok = false; return 0; }
        }
        return v;
    }
    std::string string() {
        std::string out;
        i++;                                        // the opening quote
        while (i < s.size() && s[i] != '"') {
            char c = s[i++];
            if (c != '\\') { out += c; continue; }
            if (i >= s.size()) { ok = false; break; }
            char e = s[i++];
            switch (e) {
            case 'n': out += '\n'; break;
            case 't': out += '\t'; break;
            case 'r': out += '\r'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'u': {
                uint32_t cp = hex4();
                if (cp >= 0xD800 && cp < 0xDC00 && i + 1 < s.size() && s[i] == '\\' && s[i + 1] == 'u') {
                    i += 2;
                    uint32_t lo = hex4();
                    if (lo < 0xDC00 || lo > 0xDFFF) { utf8(out, 0xFFFD); utf8(out, lo >= 0xD800 && lo < 0xDC00 ? 0xFFFD : lo); break; }       // half a pair
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                }
                utf8(out, cp);
                break;
            }
            default: out += e;
            }
        }
        if (i >= s.size()) ok = false;
        else i++;                                   // the closing quote
        return out;
    }
    Value value(int depth = 0) {
        ws();
        if (i >= s.size() || depth > 200) { ok = false; return {}; }
        char c = s[i];
        if (c == '{') {
            Value v = Value::object();
            i++;
            ws();
            if (i < s.size() && s[i] == '}') { i++; return v; }
            while (ok) {
                ws();
                if (i >= s.size() || s[i] != '"') { ok = false; break; }
                std::string k = string();
                ws();
                if (i >= s.size() || s[i] != ':') { ok = false; break; }
                i++;
                v.o.emplace_back(std::move(k), value(depth + 1));
                ws();
                if (i < s.size() && s[i] == ',') { i++; continue; }
                if (i < s.size() && s[i] == '}') { i++; break; }
                ok = false;
            }
            return v;
        }
        if (c == '[') {
            Value v = Value::array();
            i++;
            ws();
            if (i < s.size() && s[i] == ']') { i++; return v; }
            while (ok) {
                v.a.push_back(value(depth + 1));
                ws();
                if (i < s.size() && s[i] == ',') { i++; continue; }
                if (i < s.size() && s[i] == ']') { i++; break; }
                ok = false;
            }
            return v;
        }
        if (c == '"') return Value(string());
        if (lit("true")) return Value(true);
        if (lit("false")) return Value(false);
        if (lit("null")) return Value();
        size_t start = i;
        bool real = false;
        while (i < s.size() && (isdigit((unsigned char)s[i]) || s[i] == '-' || s[i] == '+' || s[i] == '.' || s[i] == 'e' || s[i] == 'E')) {
            if (s[i] == '.' || s[i] == 'e' || s[i] == 'E') real = true;
            i++;
        }
        if (start == i) { ok = false; return {}; }
        try { size_t used = 0; Value v(std::stod(s.substr(start, i - start), &used)); if (used != i - start) { ok = false; return {}; } v.real = real; return v; } catch (...) { ok = false; return {}; }
    }
};

inline Value parse(const std::string& s, bool* ok = nullptr) {
    Parser p(s);
    Value v = p.value();
    p.ws();
    if (p.i != s.size()) p.ok = false;
    if (ok) *ok = p.ok;
    return p.ok ? v : Value();
}

}  // namespace js
