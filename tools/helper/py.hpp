// py.hpp — what the adapters need to write text exactly as their Python forerunners did (the files they generate are
// compared byte for byte): f-string values, round(), json.dumps of a string.
#pragma once
#include "json.hpp"

#include <cmath>
#include <cstdio>
#include <string>

namespace py {

// round(): to the nearest integer, a half to the even one
inline long long round(double v) { return (long long)std::nearbyint(v); }

// f"{value}" of a JSON value: an int, a float as repr, True/False/None, a string itself
inline std::string str(const js::Value& v) {
    switch (v.t) {
    case js::Value::Num: {
        if (v.real) return js::repr(v.n);
        char b[32];
        snprintf(b, sizeof b, "%lld", (long long)v.n);
        return b;
    }
    case js::Value::Bool: return v.b ? "True" : "False";
    case js::Value::Null: return "None";
    case js::Value::Str: return v.s;
    default: return js::dump(v);
    }
}
inline std::string str(long long v) { return std::to_string(v); }
inline std::string flt(double v) { return js::repr(v); }

// f"{v:.4f}" and friends
inline std::string fixed(double v, int digits) {
    char b[64];
    snprintf(b, sizeof b, "%.*f", digits, v);
    return b;
}

// json.dumps(s): ASCII only, the rest as \uXXXX (UTF-16 pairs above the BMP)
inline std::string jsonString(const std::string& s) {
    std::string out = "\"";
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        uint32_t cp;
        int len;
        if (c < 0x80) { cp = c; len = 1; }
        else if ((c >> 5) == 6 && i + 1 < s.size()) { cp = ((c & 0x1F) << 6) | (s[i + 1] & 0x3F); len = 2; }
        else if ((c >> 4) == 14 && i + 2 < s.size()) { cp = ((c & 0x0F) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F); len = 3; }
        else if ((c >> 3) == 30 && i + 3 < s.size()) { cp = ((c & 0x07) << 18) | ((s[i + 1] & 0x3F) << 12) | ((s[i + 2] & 0x3F) << 6) | (s[i + 3] & 0x3F); len = 4; }
        else { cp = 0xFFFD; len = 1; }
        i += len;
        char b[16];
        switch (cp) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        default:
            if (cp < 0x20 || (cp >= 0x7F && cp < 0x10000)) { if (cp < 0x7F) snprintf(b, sizeof b, "\\u%04x", cp); else snprintf(b, sizeof b, "\\u%04x", cp); out += cp == 0x7F ? std::string(1, char(0x7F)) : std::string(b); }
            else if (cp >= 0x10000) { cp -= 0x10000; snprintf(b, sizeof b, "\\u%04x\\u%04x", 0xD800 + (cp >> 10), 0xDC00 + (cp & 0x3FF)); out += b; }
            else out += char(cp);
        }
    }
    return out + "\"";
}

// json.dumps(v, indent=N): one item per line, ", " / ": " separators, ASCII only
inline void dumpIndentTo(const js::Value& v, int indent, int level, std::string& out) {
    std::string pad(size_t(indent * (level + 1)), ' '), close(size_t(indent * level), ' ');
    switch (v.t) {
    case js::Value::Obj:
        if (v.o.empty()) { out += "{}"; return; }
        out += "{\n";
        for (size_t i = 0; i < v.o.size(); i++) {
            out += pad + jsonString(v.o[i].first) + ": ";
            dumpIndentTo(v.o[i].second, indent, level + 1, out);
            out += i + 1 < v.o.size() ? ",\n" : "\n";
        }
        out += close + "}";
        return;
    case js::Value::Arr:
        if (v.a.empty()) { out += "[]"; return; }
        out += "[\n";
        for (size_t i = 0; i < v.a.size(); i++) {
            out += pad;
            dumpIndentTo(v.a[i], indent, level + 1, out);
            out += i + 1 < v.a.size() ? ",\n" : "\n";
        }
        out += close + "]";
        return;
    case js::Value::Str: out += jsonString(v.s); return;
    case js::Value::Bool: out += v.b ? "true" : "false"; return;
    case js::Value::Null: out += "null"; return;
    default: out += js::dump(v);
    }
}
inline std::string dumpsIndent(const js::Value& v, int indent) { std::string out; dumpIndentTo(v, indent, 0, out); return out; }

// json.dumps(v): one line, ", " / ": " separators, ASCII only
inline void dumpLineTo(const js::Value& v, std::string& out) {
    switch (v.t) {
    case js::Value::Obj:
        out += "{";
        for (size_t i = 0; i < v.o.size(); i++) {
            if (i) out += ", ";
            out += jsonString(v.o[i].first) + ": ";
            dumpLineTo(v.o[i].second, out);
        }
        out += "}";
        return;
    case js::Value::Arr:
        out += "[";
        for (size_t i = 0; i < v.a.size(); i++) {
            if (i) out += ", ";
            dumpLineTo(v.a[i], out);
        }
        out += "]";
        return;
    case js::Value::Str: out += jsonString(v.s); return;
    case js::Value::Bool: out += v.b ? "true" : "false"; return;
    case js::Value::Null: out += "null"; return;
    default: out += js::dump(v);
    }
}
inline std::string dumps(const js::Value& v) { std::string out; dumpLineTo(v, out); return out; }

// dict.pop(k, None)
inline void pop(js::Value& obj, const std::string& k) {
    for (size_t i = 0; i < obj.o.size(); i++)
        if (obj.o[i].first == k) { obj.o.erase(obj.o.begin() + long(i)); return; }
}

}  // namespace py
