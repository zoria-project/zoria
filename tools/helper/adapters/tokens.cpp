// tokens.cpp — frame tokens and toolkit colour roles per preset (PRESETS 0.6, 0.7; data in assets/frames.json).
#include "adapters.hpp"

#include <cmath>
#include <regex>
#include <stdexcept>

using namespace helper;

namespace tokens {

const js::Value& data() {
    static js::Value d = js::parse(readFile(g_root + "/assets/frames.json"));
    return d;
}

static std::string normal(const std::string& preset) {
    std::string k = lower(trim(preset));
    for (auto& c : k) if (c == ' ') c = '-';
    for (size_t p; (p = k.find("zoria-")) != std::string::npos;) k.erase(p, 6);
    return k;
}

std::string key(const std::string& preset) {
    std::string k = normal(preset);
    const js::Value& a = data()["aliases"];
    if (a.has(k)) return a[k].s;
    // the PROGMAN family and the old looks kept as its variants were taken out (2026-12-09): a computer that still has one
    // of them saved (~/.config/zoria/preset, an install command) gets STANDARD instead of an error
    static const char* GONE[] = {"win31", "progman", "windows-3.1", "windows31", "archive", "drafting", "amiga", "drawers", "amiga-workbench",
                                 "ibm-3270", "ibm", "ibm3270", "3270", "mainframe-green", "ms-dos", "msdos", "dos", "vga-blue", "cobalt-bench"};
    for (auto g : GONE) if (k == g) return "standard";
    return k;
}

static void merge(js::Value& into, const js::Value& from) { for (auto& [k, v] : from.o) into.set(k, v); }

js::Value tokens(const std::string& preset) {
    std::string k = key(preset);
    if (!data()["presets"].has(k)) throw std::out_of_range("No frame tokens for preset '" + preset + "'");
    js::Value t = data()["default"];
    merge(t, data()["presets"][k]);
    t.set("deco", data()["deco"].has(k) ? data()["deco"][k] : js::Value::object());
    return t;
}

std::pair<std::string, std::string> rgba(const std::string& color, const std::string& defaultAlpha) {
    std::string c = color;
    while (!c.empty() && c[0] == '#') c.erase(0, 1);
    if (c.size() == 6) c += defaultAlpha;
    bool ok = c.size() == 8;
    for (char ch : c) ok = ok && isxdigit((unsigned char)ch);
    if (!ok) throw std::invalid_argument("Invalid colour '" + color + "'");
    std::string rgb = c.substr(0, 6), a = c.substr(6);
    for (auto& ch : rgb) ch = char(toupper((unsigned char)ch));
    for (auto& ch : a) ch = char(toupper((unsigned char)ch));
    return {rgb, a};
}

static int hex2(const std::string& s, size_t i) { return int(strtol(s.substr(i, 2).c_str(), nullptr, 16)); }
static std::string two(long long v) { char b[8]; snprintf(b, sizeof b, "%02llX", v); return b; }

std::string shade(const std::string& color, double factor) {
    std::string h = color;
    while (!h.empty() && h[0] == '#') h.erase(0, 1);
    std::string out = "#";
    for (size_t i : {0, 2, 4}) out += two(py::round(hex2(h, i) * factor));
    return out;
}

std::string mix(const std::string& a, const std::string& b, double t) {
    std::string out = "#";
    for (size_t i : {1, 3, 5}) { int x = hex2(a, i), y = hex2(b, i); out += two(py::round(x + (y - x) * t)); }
    return out;
}

bool dark(const std::string& h) {
    double r = hex2(h, 1) / 255.0, g = hex2(h, 3) / 255.0, b = hex2(h, 5) / 255.0;
    return 0.2126 * r + 0.7152 * g + 0.0722 * b < 0.5;
}

js::Value withVariant(const js::Value& t, const std::string& name) {
    js::Value vs = js::parse(readFile(g_root + "/assets/frame-variants.json"));
    const js::Value* v = nullptr;
    for (auto& x : vs["variants"].a) if (lower(x["name"].str()) == lower(name)) v = &x;
    if (!v) return t;
    std::string tint = (*v)["tint"].str();
    for (auto& c : tint) c = char(toupper((unsigned char)c));
    js::Value out = t;
    js::Value tb = out["titlebar"];
    tb.set("bg", tint + "8C");
    out.set("titlebar", tb);
    out.set("border.active", shade(tint, 0.6));
    out.set("border.inactive", shade(tint, 0.9) + "99");
    return out;
}

js::Value cleanPalette(const js::Value& pal) {
    static const std::regex re("#(?:[0-9a-fA-F]{2})?([0-9a-fA-F]{6})");
    js::Value out = js::Value::object();
    if (!pal.isObj()) return {};
    for (auto& [k, v] : pal.o) {
        std::smatch m;
        std::string s = trim(py::str(v));
        if (std::regex_match(s, m, re)) {
            std::string hex = m[1];
            for (auto& c : hex) c = char(toupper((unsigned char)c));
            out.set(k, "#" + hex);
        }
    }
    return out.has("bg") && out.has("fg") && out.has("accent") ? out : js::Value();
}

static std::string get(const js::Value& p, const std::string& k, const std::string& def) { return p.has(k) ? p[k].str() : def; }

js::Value withPalette(const js::Value& sc, const js::Value& p) {
    std::string bg = p["bg"].str();
    bool isDark = dark(bg);
    std::string window = get(p, "surface", bg);
    js::Value out = sc;
    out.set("window", window).set("base", bg).set("alt_base", get(p, "bgAlt", window)).set("button", get(p, "bgRaised", get(p, "bgAlt", window)))
       .set("text", p["fg"]).set("base_text", p["fg"]).set("dim", get(p, "fgDim", p["fg"].str())).set("border", get(p, "line", sc["border"].str()))
       .set("highlight", p["accent"]).set("focus", p["accent"])
       .set("highlight_text", get(p, "onAccent", !dark(p["accent"].str()) ? "#000000" : "#FFFFFF"))
       .set("link", mix(p["accent"].str(), isDark ? "#FFFFFF" : "#000000", 0.25)).set("tooltip_bg", window).set("tooltip_fg", p["fg"]).set("dark", isDark);
    return out;
}

js::Value framePalette(const js::Value& t, const js::Value& p) {
    js::Value out = t;
    out.set("border.active", p["accent"]);
    out.set("border.inactive", get(p, "lineDim", get(p, "line", t["border.inactive"].str())));
    if (t["titlebar"].truthy() && !t["titlebar.blur"].truthy()) {
        js::Value tb = t["titlebar"];
        tb.set("bg", get(p, "surface", p["bg"].str())).set("fg", get(p, "fgDim", p["fg"].str())).set("fg_active", p["fg"]);
        out.set("titlebar", tb);
    } else if (t["titlebar"].truthy() && t["titlebar"]["bg"].str().size() == 9 && t["titlebar"]["bg"].str().substr(7) == "00") {
        js::Value tb = t["titlebar"];                            // see-through: the accent frame would fill it (wayfire.cpp decoConf)
        tb.set("fg", get(p, "fgDim", p["fg"].str())).set("fg_active", p["fg"]);
        out.set("titlebar", tb).set("wayfire.titlebg", get(p, "bgRaised", get(p, "surface", p["bg"].str())));
    }
    return out;
}

std::pair<std::string, js::Value> scheme(const std::string& preset, const js::Value& palette) {
    std::string k = key(preset);
    if (!data()["schemes"].has(k)) throw std::out_of_range("No toolkit scheme for preset '" + preset + "'");
    const js::Value& sc = data()["schemes"][k];
    return {k, palette.isObj() ? withPalette(sc, palette) : sc};
}

js::Value withAppearance(const std::string& key, const js::Value& sc, const std::string& appearance, const js::Value& palette) {
    return key == "porcelain" && appearance == "dark" && !palette.isObj() ? data()["schemes"]["porcelain-dark"] : sc;
}

std::string publicName(const std::string& key) {
    const js::Value& n = data()["publicNames"];
    if (n.has(key)) return n[key].s;
    std::string s = key;
    for (auto& c : s) c = c == '-' ? ' ' : char(toupper((unsigned char)c));
    return s;
}

std::string publicSlug(const std::string& key) {
    std::string s = lower(publicName(key));
    for (auto& c : s) if (c == ' ' || c == '/') c = '-';
    return s;
}

}  // namespace tokens
