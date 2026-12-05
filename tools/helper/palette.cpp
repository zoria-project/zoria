// palette.cpp — revish-helper palette …: a colour set for the shell built from what the desktop already has, never invented
// (scripts/palette.py). Prints one JSON object of Theme keys ("theme.bg": "#rrggbb", …) plus "_source"; on failure
// {"error": "..."} and exit status 1.
//
//   revish-helper palette --kde          the active KDE colour scheme (kdeglobals)
//   revish-helper palette --scheme FILE  one KDE colour scheme file (*.colors)
//   revish-helper palette --schemes      every installed KDE colour scheme with what a preview needs (a JSON list)
//   revish-helper palette --current      the picture Plasma's desktop is really showing (its plugin on stderr)
//   revish-helper palette --plugin       which wallpaper plugin the desktop runs
//   revish-helper palette --wallpaper [FILE]   colours pulled out of a picture: the file given, else Plasma's current one
//                                              (the picture is read by revish-imaging, next to this program)
#include "palette.hpp"

#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <map>

using namespace helper;
namespace fs = std::filesystem;

namespace palette {

using RGB = std::array<double, 3>;

static std::string home() { return env("HOME"); }
static std::string cfg() { std::string c = env("XDG_CONFIG_HOME"); return c.empty() ? home() + "/.config" : c; }

static std::string hexc(const RGB& c) {
    char b[8];
    auto ch = [](double v) { return std::max(0LL, std::min(255LL, py::round(v))); };
    snprintf(b, sizeof b, "#%02llx%02llx%02llx", ch(c[0]), ch(c[1]), ch(c[2]));
    return b;
}
static RGB mix(const RGB& a, const RGB& b, double t) { return {a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t}; }
static double lum(const RGB& c) { return (0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2]) / 255.0; }

// "r,g,b" as whole numbers (int(float(part))); the default when a part is not a number
static RGB parseRgb(const std::string& s, const RGB& def) {
    if (s.empty()) return def;
    auto parts = split(s, ',');
    if (parts.size() < 3) return def;
    RGB out;
    for (int i = 0; i < 3; i++) {
        std::string p = trim(parts[i]);
        char* end = nullptr;
        double v = strtod(p.c_str(), &end);
        if (p.empty() || *end || !std::isfinite(v)) return def;
        out[i] = std::trunc(v);
    }
    return out;
}

// A KDE ini file the way RawConfigParser(strict=False, allow_no_value=True) reads it: "=" or ":" separate a key from its
// value, a repeated key or section merges, a line without a value is fine; no file, or a line before any section, is nothing.
struct KIni {
    bool ok = false;
    std::map<std::string, std::map<std::string, std::string>> sections;
    bool has(const std::string& s, const std::string& k) const { auto it = sections.find(s); return it != sections.end() && it->second.count(k); }
    bool hasSection(const std::string& s) const { return sections.count(s); }
    std::string get(const std::string& s, const std::string& k) const { return sections.at(s).at(k); }
};
static KIni readKIni(const std::string& path) {
    KIni ini;
    std::string text;
    if (!readFile(path, text)) return ini;
    std::string current;
    bool inSection = false;
    for (auto& raw : split(text, '\n')) {
        std::string line = trim(raw);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        if (line[0] == '[' && line.size() > 2 && line.rfind(']') != std::string::npos && line.rfind(']') > 1) {
            current = line.substr(1, line.rfind(']') - 1);
            ini.sections[current];
            inSection = true;
            continue;
        }
        if (!inSection) return KIni();                     // MissingSectionHeaderError
        size_t d = line.find_first_of("=:");
        if (d == std::string::npos) { ini.sections[current][line] = ""; continue; }
        ini.sections[current][trim(line.substr(0, d))] = trim(line.substr(d + 1));
    }
    ini.ok = true;
    return ini;
}

static std::vector<std::string> schemeFiles() {          // the user's own first: a file of the same name there wins
    std::string dataHome = env("XDG_DATA_HOME");
    if (dataHome.empty()) dataHome = home() + "/.local/share";
    std::vector<std::string> dirs = {dataHome};
    std::string dd = env("XDG_DATA_DIRS");
    for (auto& d : split(dd.empty() ? "/usr/local/share:/usr/share" : dd, ':')) if (!d.empty()) dirs.push_back(d);
    std::vector<std::string> out, seen;
    for (auto& d : dirs) {
        std::string folder = d + "/color-schemes";
        std::error_code ec;
        if (!fs::is_directory(folder, ec)) continue;
        std::vector<std::string> names;
        for (auto& e : fs::directory_iterator(folder, ec)) names.push_back(e.path().filename().string());
        std::sort(names.begin(), names.end());
        for (auto& n : names)
            if (endsWith(n, ".colors") && std::find(seen.begin(), seen.end(), n) == seen.end()) {
                seen.push_back(n);
                out.push_back(folder + "/" + n);
            }
    }
    return out;
}

static std::string stem(const std::string& path) { std::string b = baseName(path); return b.substr(0, b.size() - 7); }

static std::string schemeName(const KIni& ini, const std::string& path) {
    for (auto g : {"General", "ColorScheme"}) if (ini.has(g, "Name")) return ini.get(g, "Name");
    return stem(path);
}

static js::Value preview(const KIni& ini) {
    auto col = [&](const char* g, const char* k, const RGB& def) { return ini.has(g, k) ? parseRgb(ini.get(g, k), def) : def; };
    RGB window = col("Colors:Window", "BackgroundNormal", {239, 240, 241}), text = col("Colors:Window", "ForegroundNormal", {35, 38, 39});
    RGB view = col("Colors:View", "BackgroundNormal", window), viewText = col("Colors:View", "ForegroundNormal", text);
    RGB selection = col("Colors:Selection", "BackgroundNormal", {61, 174, 233}), header = col("Colors:Header", "BackgroundNormal", window);
    RGB title = col("WM", "activeBackground", header);
    std::vector<std::pair<std::string, RGB>> out = {
        {"window", window}, {"windowText", text}, {"windowDim", col("Colors:Window", "ForegroundInactive", mix(window, text, 0.55))},
        {"view", view}, {"viewText", viewText}, {"viewDim", col("Colors:View", "ForegroundInactive", mix(view, viewText, 0.55))},
        {"alt", col("Colors:View", "BackgroundAlternate", mix(view, viewText, 0.04))},
        {"selection", selection}, {"selectionText", col("Colors:Selection", "ForegroundNormal", {255, 255, 255})},
        {"button", col("Colors:Button", "BackgroundNormal", window)}, {"buttonText", col("Colors:Button", "ForegroundNormal", text)},
        {"title", title}, {"titleText", col("WM", "activeForeground", col("Colors:Header", "ForegroundNormal", text))},
        {"titleInactive", col("WM", "inactiveBackground", window)},
        {"focus", col("Colors:View", "DecorationFocus", selection)}, {"link", col("Colors:View", "ForegroundLink", selection)},
        {"negative", col("Colors:View", "ForegroundNegative", {218, 68, 83})}, {"neutral", col("Colors:View", "ForegroundNeutral", {246, 116, 0})},
        {"positive", col("Colors:View", "ForegroundPositive", {39, 174, 96})}};
    js::Value o = js::Value::object();
    for (auto& [k, v] : out) o.set(k, hexc(v));
    return o;
}

static std::string activeScheme() {
    KIni ini = readKIni(cfg() + "/kdeglobals");
    return ini.ok && ini.has("General", "ColorScheme") ? ini.get("General", "ColorScheme") : "";
}

js::Value listSchemes() {
    std::string current = activeScheme();
    std::vector<std::pair<std::string, js::Value>> rows;
    for (auto& path : schemeFiles()) {
        KIni ini = readKIni(path);
        if (!ini.ok || !ini.hasSection("Colors:Window")) continue;
        js::Value p = preview(ini);
        std::string w = p["window"].str(), name = schemeName(ini, path);
        RGB wc = {double(strtol(w.substr(1, 2).c_str(), nullptr, 16)), double(strtol(w.substr(3, 2).c_str(), nullptr, 16)), double(strtol(w.substr(5, 2).c_str(), nullptr, 16))};
        rows.push_back({lower(name), js::Value::object().set("name", name).set("id", stem(path)).set("file", path)
                                         .set("current", current == stem(path) || current == name).set("dark", lum(wc) < 0.5).set("preview", p)});
    }
    std::stable_sort(rows.begin(), rows.end(), [](auto& a, auto& b) { return a.first < b.first; });
    js::Value out = js::Value::array();
    for (auto& r : rows) out.push(r.second);
    return out;
}

js::Value fromKde(const std::string& path) {
    KIni ini = readKIni(path.empty() ? cfg() + "/kdeglobals" : path);
    if (!ini.ok) return js::Value::object().set("error", path.empty() ? "no kdeglobals — is this a KDE session?" : "cannot read " + path);
    auto col = [&](const char* g, const char* k, const RGB& def) { return ini.has(g, k) ? parseRgb(ini.get(g, k), def) : def; };
    RGB bg = col("Colors:Window", "BackgroundNormal", {12, 13, 15}), fg = col("Colors:Window", "ForegroundNormal", {232, 236, 240});
    RGB fgDim = col("Colors:Window", "ForegroundInactive", mix(bg, fg, 0.55));
    RGB view = col("Colors:View", "BackgroundNormal", mix(bg, fg, 0.05));
    RGB sel = col("Colors:Selection", "BackgroundNormal", fg), onSel = col("Colors:Selection", "ForegroundNormal", bg);
    RGB neg = col("Colors:Window", "ForegroundNegative", {255, 95, 70}), neu = col("Colors:Window", "ForegroundNeutral", {255, 205, 80});
    bool dark = lum(bg) < 0.5;
    return js::Value::object()
        .set("theme.bg", hexc(bg)).set("theme.bgAlt", hexc(std::fabs(lum(view) - lum(bg)) > 0.01 ? view : mix(bg, fg, 0.05)))
        .set("theme.bgRaised", hexc(mix(bg, fg, 0.12))).set("theme.fg", hexc(fg)).set("theme.fgDim", hexc(fgDim))
        .set("theme.fgFaint", hexc(mix(bg, fgDim, 0.55))).set("theme.line", hexc(mix(bg, fg, dark ? 0.75 : 0.35)))
        .set("theme.lineDim", hexc(mix(bg, fg, 0.18))).set("theme.accent", hexc(sel)).set("theme.onAccent", hexc(onSel))
        .set("theme.critical", hexc(neg)).set("theme.amber", hexc(neu)).set("theme.scrim", "#b8" + hexc(bg).substr(1))
        .set("_source", path.empty() ? "KDE colour scheme (kdeglobals)" : "KDE colour scheme " + schemeName(ini, path));
}

// ----------------------------------------------------------------------------------------------------- wallpaper
// Plasma's applet configuration as [section] -> key -> value, the section names kept whole ("[Containments][1]")
static std::vector<std::pair<std::string, std::map<std::string, std::string>>> containments() {
    std::vector<std::pair<std::string, std::map<std::string, std::string>>> out;
    std::string text;
    if (!readFile(cfg() + "/plasma-org.kde.plasma.desktop-appletsrc", text)) return out;
    std::map<std::string, std::string>* cur = nullptr;
    for (auto& raw : split(text, '\n')) {
        std::string line = trim(raw);
        if (line.empty()) continue;
        if (line[0] == '[') {
            cur = nullptr;
            for (auto& [n, m] : out) if (n == line) cur = &m;
            if (!cur) { out.push_back({line, {}}); cur = &out.back().second; }
        } else if (cur && line.find('=') != std::string::npos) {
            size_t eq = line.find('=');
            (*cur)[trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
        }
    }
    return out;
}

static std::string resolveImage(std::string p) {
    if (p.empty()) return "";
    if (startsWith(p, "file://")) p = p.substr(7);
    if (startsWith(p, "~")) p = home() + p.substr(1);
    std::error_code ec;
    if (fs::is_directory(p, ec)) {                         // a wallpaper package
        for (auto sub : {"contents/images", "contents/images_dark"}) {
            std::string d = p + "/" + sub;
            if (!fs::is_directory(d, ec)) continue;
            std::vector<std::string> files;
            for (auto& e : fs::directory_iterator(d, ec)) files.push_back(e.path().filename().string());
            std::sort(files.begin(), files.end());
            if (!files.empty()) return d + "/" + files.back();
        }
        return "";
    }
    return fs::is_regular_file(p, ec) ? p : "";
}

static bool desktopSection(const std::string& name) {
    return startsWith(name, "[Containments][") && std::count(name.begin(), name.end(), '[') == 2;
}

std::string activePlugin() {
    std::string best;
    for (auto& [name, keys] : containments()) {
        if (!desktopSection(name)) continue;
        auto it = keys.find("wallpaperplugin");
        if (it == keys.end() || it->second.empty()) continue;
        auto ls = keys.find("lastScreen");
        if (ls != keys.end() && ls->second == "0") return it->second;
        if (best.empty()) best = it->second;
    }
    return best;
}

// (path, plugin) of the wallpaper the desktop really shows: only the plugin a containment names is on screen
std::pair<std::string, std::string> activeWallpaper() {
    auto secs = containments();
    std::pair<std::string, std::string> best;
    for (auto& [name, keys] : secs) {
        if (!desktopSection(name)) continue;
        auto it = keys.find("wallpaperplugin");
        if (it == keys.end() || it->second.empty()) continue;
        std::string cid = name.substr(15, name.size() - 16);
        std::string grp = "[Containments][" + cid + "][Wallpaper][" + it->second + "][General]";
        std::map<std::string, std::string> conf;
        for (auto& [n, m] : secs) if (n == grp) conf = m;
        std::string image = conf.count("Image") && !conf["Image"].empty() ? conf["Image"] : conf.count("PreviewImage") ? conf["PreviewImage"] : "";
        std::string path = resolveImage(image);
        if (path.empty()) continue;
        auto ls = keys.find("lastScreen");
        if (ls != keys.end() && ls->second == "0") return {path, it->second};
        if (best.first.empty()) best = {path, it->second};
    }
    return best;
}

static int fromWallpaper(const std::string& given) {
    std::string path = given;
    if (!path.empty()) {
        if (startsWith(path, "~")) path = home() + path.substr(1);
        std::error_code ec;
        if (!fs::is_regular_file(path, ec)) {
            printf("%s\n", py::dumpsIndent(js::Value::object().set("error", "no such image: " + path), 2).c_str());
            return 1;
        }
    } else {
        path = activeWallpaper().first;
    }
    if (path.empty()) {
        printf("%s\n", py::dumpsIndent(js::Value::object().set("error", "could not tell which wallpaper Plasma is showing"), 2).c_str());
        return 1;
    }
    std::string imaging = g_root + "/bin/revish-imaging";
    if (access(imaging.c_str(), X_OK) != 0) {
        printf("%s\n", py::dumpsIndent(js::Value::object().set("error", "revish-imaging is not built (scripts/build-imaging.sh)"), 2).c_str());
        return 1;
    }
    fflush(stdout);
    execl(imaging.c_str(), imaging.c_str(), "palette", path.c_str(), (char*)nullptr);
    return 1;
}

int main(const std::vector<std::string>& args) {
    std::string mode = args.empty() ? "--kde" : args[0], arg = args.size() > 1 ? args[1] : "";
    if (mode == "--current" || mode == "-c") {               // a plain path and the plugin, for wallpaper.sh
        auto [path, plugin] = activeWallpaper();
        if (path.empty()) return 1;
        printf("%s\n", path.c_str());
        fprintf(stderr, "%s\n", plugin.c_str());
        return 0;
    }
    if (mode == "--plugin" || mode == "-p") { printf("%s\n", activePlugin().c_str()); return 0; }
    if (mode == "--schemes") { printf("%s\n", py::dumps(listSchemes()).c_str()); return 0; }
    if (mode == "--wallpaper" || mode == "-w") return fromWallpaper(arg);
    js::Value out = mode == "--scheme" ? (arg.empty() ? js::Value::object().set("error", "which scheme file?") : fromKde(arg)) : fromKde("");
    printf("%s\n", py::dumpsIndent(out, 2).c_str());
    return out.has("error") ? 1 : 0;
}

}  // namespace palette
