// look.cpp — what a preset's toolkit scheme paints outside the compositor (PRESETS 0.7, 0.8): GTK 3/4 CSS in a marked
// block, a qt6ct palette (selected in the private profile's qt6ct.conf), a KDE colour scheme (KDE only), the lock
// screen (hyprlock.conf), and the shells' prompts (fish, zsh with its whole configuration, bash).
#include "look.hpp"
#include "apps.hpp"
#include "../term.hpp"

#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <stdexcept>
#include "../testhooks.hpp"

using namespace helper;

namespace look {

static std::string joinStr(const std::vector<std::string>& v, const std::string& sep) {
    std::string out;
    for (size_t i = 0; i < v.size(); i++) out += (i ? sep : "") + v[i];
    return out;
}
static int hex2(const std::string& s, size_t i) { return int(strtol(s.substr(i, 2).c_str(), nullptr, 16)); }
static std::string s(const js::Value& v) { return py::str(v); }
static std::string get(const js::Value& o, const std::string& k, const std::string& def) { return o.has(k) ? py::str(o[k]) : def; }

std::string mixLower(const std::string& a, const std::string& b, double t) {
    std::string out = "#";
    for (size_t i : {1, 3, 5}) { char buf[8]; snprintf(buf, sizeof buf, "%02llx", py::round(hex2(a, i) + (hex2(b, i) - hex2(a, i)) * t)); out += buf; }
    return out;
}

// ------------------------------------------------------------------------------------------------ toolkit
static const char* GTK_BEGIN = "/* >>> zoria */";
static const char* GTK_END = "/* <<< zoria */";

std::string gtkCss(const std::string& name, const js::Value& sc) {
    std::string r = s(sc["radius"]), text = s(sc["text"]), baseText = get(sc, "base_text", text);
    std::vector<std::pair<std::string, std::string>> named = {
        {"accent_bg_color", s(sc["highlight"])}, {"accent_fg_color", s(sc["highlight_text"])}, {"accent_color", s(sc["link"])},
        {"window_bg_color", s(sc["window"])}, {"window_fg_color", text}, {"view_bg_color", s(sc["base"])}, {"view_fg_color", baseText},
        {"headerbar_bg_color", s(sc["window"])}, {"headerbar_fg_color", text}, {"headerbar_border_color", s(sc["border"])},
        {"card_bg_color", s(sc["alt_base"])}, {"card_fg_color", text}, {"popover_bg_color", s(sc["window"])}, {"popover_fg_color", text},
        {"dialog_bg_color", s(sc["window"])}, {"dialog_fg_color", text}, {"sidebar_bg_color", s(sc["alt_base"])}, {"sidebar_fg_color", text},
        {"borders", s(sc["border"])}, {"theme_bg_color", s(sc["window"])}, {"theme_fg_color", text}, {"theme_base_color", s(sc["base"])},
        {"theme_text_color", baseText}, {"theme_selected_bg_color", s(sc["highlight"])}, {"theme_selected_fg_color", s(sc["highlight_text"])}};
    std::vector<std::string> lines = {"/* ZORIA " + name + " */"};
    for (auto& [k, v] : named) lines.push_back("@define-color " + k + " " + v + ";");
    lines.push_back("window, .background { border-radius: 0; }");
    lines.push_back("button, entry, .card, popover > contents, menu, .menu { border-radius: " + r + "px; border: 1px solid " + s(sc["border"]) + "; box-shadow: none; }");
    lines.push_back("button:focus, entry:focus, *:focus-visible { outline: 1px solid " + s(sc["focus"]) + "; outline-offset: -1px; }");
    lines.push_back("selection, *:selected { background-color: " + s(sc["highlight"]) + "; color: " + s(sc["highlight_text"]) + "; }");
    lines.push_back("tooltip, tooltip > * { background-color: " + get(sc, "tooltip_bg", s(sc["window"])) + "; color: " + get(sc, "tooltip_fg", text) +
                    "; border: 1px solid " + s(sc["border"]) + "; border-radius: " + r + "px; box-shadow: none; }");
    // Nemo & GTK 3 file-manager surfaces and Polish-ready typography (ROADMAP 42): consistent toolbar, sidebar, path bar, list and icon grid
    lines.push_back(".nemo-window, .nemo-window .background, window.nemo-window { background-color: " + s(sc["window"]) + "; color: " + text + "; }");
    lines.push_back(".nemo-window toolbar, .nemo-window .primary-toolbar, toolbar, .primary-toolbar, menubar, .menubar, statusbar { background-color: " +
                    s(sc["window"]) + "; color: " + text + "; border-color: " + s(sc["border"]) + "; }");
    lines.push_back(".nemo-places-sidebar, placessidebar, .sidebar, .nemo-places-sidebar list, .nemo-places-sidebar treeview.view { background-color: " +
                    s(sc["alt_base"]) + "; color: " + text + "; font-weight: 500; }");
    lines.push_back(".nemo-places-sidebar row, placessidebar row { padding: 2px 4px; }");
    lines.push_back(".nemo-places-sidebar row:hover, placessidebar row:hover, .nemo-window treeview.view:hover { background-color: " +
                    mixLower(s(sc["alt_base"]), s(sc["highlight"]), 0.16) + "; }");
    lines.push_back(".nemo-places-sidebar row:selected, placessidebar row:selected, .nemo-window .view:selected, treeview.view:selected, iconview:selected, .nemo-canvas-item:selected { background-color: " +
                    s(sc["highlight"]) + "; color: " + s(sc["highlight_text"]) + "; }");
    lines.push_back(".nemo-window .view, .nemo-window iconview, .nemo-window treeview.view, scrolledwindow > viewport, .view { background-color: " +
                    s(sc["base"]) + "; color: " + baseText + "; }");
    lines.push_back(".nemo-window .path-bar button, .path-bar button { font-weight: 500; padding: 3px 9px; background-color: " + s(sc["alt_base"]) +
                    "; color: " + text + "; border: 1px solid " + s(sc["border"]) + "; }");
    lines.push_back(".nemo-window .path-bar button:checked, .path-bar button:checked { font-weight: 600; background-color: " + s(sc["highlight"]) +
                    "; color: " + s(sc["highlight_text"]) + "; }");
    lines.push_back(".nemo-canvas-item { border-radius: " + r + "px; font-weight: 400; }");
    if (sc["font"].truthy()) {
        std::vector<std::string> fams;
        for (auto& f : split(sc["font"].str(), ',')) fams.push_back("\"" + trim(f) + "\"");
        for (auto fb : {"Inter", "Noto Sans", "DejaVu Sans"}) fams.push_back(std::string("\"") + fb + "\"");
        fams.push_back("sans-serif");
        lines.push_back("* { font-family: " + joinStr(fams, ", ") + "; }");
    }
    if (sc["bevel"].truthy()) {
        std::string lt = s(sc["bevel"][0]), dk = s(sc["bevel"][1]);
        lines.push_back("button, entry, .card, popover > contents, menu, .menu { border: 1px solid " + s(sc["border"]) + "; box-shadow: inset 1px 1px " + lt +
                        ", inset -1px -1px " + dk + "; }");
        lines.push_back("button:active, button:checked { box-shadow: inset 1px 1px " + dk + ", inset -1px -1px " + lt + "; }");
    }
    if (sc["radius"].num() == 0) lines.push_back("window.csd, window.csd decoration { border-radius: 0; box-shadow: none; }");
    return std::string(GTK_BEGIN) + "\n" + joinStr(lines, "\n") + "\n" + GTK_END + "\n";
}

std::string mergeBlock(const std::string& existing, const std::string& block) {
    size_t b = existing.find(GTK_BEGIN);
    if (b != std::string::npos) {
        size_t e = existing.find(GTK_END, b);
        if (e != std::string::npos) {
            e += strlen(GTK_END);
            if (e < existing.size() && existing[e] == '\n') e++;
            return existing.substr(0, b) + block + existing.substr(e);
        }
    }
    return existing + (!existing.empty() && existing.back() != '\n' ? "\n" : "") + block;
}

// Keep the preset hue for text when it is readable, including on mid-tone accents.
static std::string ink(const std::string& fg, const std::string& bg) {
    if (apps::contrast(fg, bg) >= 4.5) return fg;
    auto adjusted = apps::readable(fg, bg);
    if (apps::contrast(adjusted, bg) >= 4.5) return adjusted;
    return "#000000";
}

std::string qt6ctPalette(const js::Value& sc) {
    auto c = [](const std::string& h) { return "#ff" + lower(h.substr(1)); };
    std::string t = s(sc["text"]), w = s(sc["window"]), b = s(sc["button"]), ab = s(sc["alt_base"]);
    std::string tipBg = get(sc, "tooltip_bg", w), tipFg = get(sc, "tooltip_fg", t);
    bool dark = sc["dark"].truthy();
    std::string light = dark ? mixLower(b, "#ffffff", 0.18) : mixLower(b, "#ffffff", 0.6), darkc = dark ? mixLower(b, "#000000", 0.35) : mixLower(b, "#000000", 0.2);
    std::string bt = get(sc, "base_text", t);
    std::vector<std::string> roles = {t, b, light, mixLower(b, light, 0.5), darkc, s(sc["border"]), bt, t, t, s(sc["base"]), w, "#000000",
                                      s(sc["highlight"]), s(sc["highlight_text"]), s(sc["link"]), s(sc["link"]), ab, w, tipBg, tipFg, s(sc["dim"]), s(sc["highlight"])};
    for (auto [foreground, background] : {std::pair{0, 10}, {6, 9}, {8, 1}, {13, 12}, {14, 9}, {15, 9}, {19, 18}, {20, 9}})
        roles[foreground] = ink(roles[foreground], roles[background]);
    std::vector<std::string> disabled = roles;
    for (int i : {0, 6, 8, 19}) disabled[i] = s(sc["dim"]);
    auto block = [&](const std::string& name, const std::vector<std::string>& rs) {
        std::vector<std::string> v;
        for (auto& x : rs) v.push_back(c(x));
        return name + "=" + joinStr(v, ", ");
    };
    return "[ColorScheme]\n" + block("active_colors", roles) + "\n" + block("inactive_colors", roles) + "\n" + block("disabled_colors", disabled) + "\n";
}

std::string kdeScheme(const std::string& name, const js::Value& sc) {
    auto rgb = [](const std::string& h) { return std::to_string(hex2(h, 1)) + "," + std::to_string(hex2(h, 3)) + "," + std::to_string(hex2(h, 5)); };
    std::string text = s(sc["text"]), hover = mixLower(s(sc["base"]), s(sc["highlight"]), 0.28);
    std::vector<std::tuple<std::string, std::string, std::string, std::string>> secs = {
        {"View", s(sc["base"]), get(sc, "base_text", text), s(sc["alt_base"])}, {"Window", s(sc["window"]), text, s(sc["alt_base"])},
        {"Button", s(sc["button"]), text, s(sc["alt_base"])}, {"Tooltip", get(sc, "tooltip_bg", s(sc["window"])), get(sc, "tooltip_fg", text), s(sc["alt_base"])},
        {"Complementary", s(sc["alt_base"]), text, s(sc["window"])}, {"Header", s(sc["window"]), text, s(sc["alt_base"])}};
    std::vector<std::string> sections;
    for (auto& [sec, bg, fg, alt] : secs)
        sections.push_back("[Colors:" + sec + "]\nBackgroundNormal=" + rgb(bg) + "\nBackgroundAlternate=" + rgb(alt) + "\nForegroundNormal=" + rgb(ink(fg, bg)) +
                           "\nForegroundInactive=" + rgb(ink(s(sc["dim"]), bg)) + "\nForegroundActive=" + rgb(ink(s(sc["highlight"]), bg)) + "\nForegroundLink=" + rgb(ink(s(sc["link"]), bg)) +
                           "\nForegroundVisited=" + rgb(ink(s(sc["link"]), bg)) + "\nDecorationFocus=" + rgb(s(sc["focus"])) + "\nDecorationHover=" + rgb(hover) + "\n");
    const auto selected = rgb(ink(s(sc["highlight_text"]), s(sc["highlight"])));
    sections.push_back("[Colors:Header][Inactive]\nBackgroundNormal=" + rgb(s(sc["window"])) + "\nBackgroundAlternate=" + rgb(s(sc["alt_base"])) +
                       "\nForegroundNormal=" + rgb(s(sc["dim"])) + "\nForegroundInactive=" + rgb(s(sc["dim"])) +
                       "\nDecorationFocus=" + rgb(s(sc["focus"])) + "\nDecorationHover=" + rgb(hover) + "\n");
    sections.push_back("[Colors:Selection]\nBackgroundNormal=" + rgb(s(sc["highlight"])) + "\nBackgroundAlternate=" + rgb(s(sc["highlight"])) +
                       "\nForegroundNormal=" + selected + "\nForegroundInactive=" + selected +
                       "\nForegroundActive=" + selected + "\nForegroundLink=" + selected +
                       "\nDecorationFocus=" + rgb(s(sc["focus"])) + "\nDecorationHover=" + rgb(hover) + "\n");
    return "[General]\nColorScheme=ZORIA " + name + "\nName=ZORIA " + name + "\n\n" + joinStr(sections, "\n");
}

std::pair<std::string, js::Value> resolve(const std::string& preset, const std::string& appearance, const js::Value& palette) {
    auto [key, sc] = tokens::scheme(preset, palette);
    if (!appearance.empty()) sc = tokens::withAppearance(key, sc, appearance, palette);
    return {key, sc};
}

struct AppFonts {
    std::string ui, mono;
    int normal, small;
    std::string qt(bool fixed = false, bool tiny = false, bool bold = false) const {
        return (fixed ? mono : ui) + "," + std::to_string(tiny ? small : normal) +
               ",-1,5," + (bold ? "700" : "400") + ",0,0,0,0,0,0,0,0,0,0,1";
    }
};

static AppFonts appFonts(const js::Value& sources, const std::string& field,
                         const std::string& key, const js::Value& scheme) {
    const auto& desktop = sources["applicationFonts"];
    js::Value preset;
    if (sources[field].truthy() && !g_root.empty()) {
        auto file = g_root + "/presets/" + tokens::publicSlug(key) + ".json";
        preset = js::parse(readFile(file))["values"];
    }
    auto family = [](std::string value, const std::string& fallback) {
        value = trim(value.substr(0, value.find(',')));
        if (value.empty() || value.find_first_of("\r\n\t\"\\") != std::string::npos ||
            value.find('\0') != std::string::npos) return fallback;
        return value;
    };
    auto face = [&](const char* name, const std::string& fallback) {
        return family(preset[name].str(), family(desktop[name].str(), fallback));
    };
    // QML measures logical pixels. KDE and GTK store points at 96 logical dpi.
    double scale = std::clamp(desktop["scale"].num(1), 0.75, 2.0);
    auto points = [&](const char* name, int fallback) {
        double px = preset[name].num(desktop[name].num(fallback));
        return std::max(7, int(std::round(std::round(std::clamp(px, 8.0, 28.0) * scale) * 0.75)));
    };
    int size = points("theme.fontNormal", 13);
    return {face("theme.font", family(scheme["font"].str(), "Inter")),
            face("theme.terminalFont", "Monospace"), size, std::min(size, points("theme.fontSmall", 11))};
}

// Only touch the session copy created by profile prepare. Keep KConfig comments,
// nested groups and unrelated user settings byte-for-byte.
static void kateFont(const std::string& path, const std::string& font) {
    struct stat st;
    if (lstat(path.c_str(), &st) || !S_ISREG(st.st_mode)) return;
    std::string text;
    if (!readFile(path, text)) return;
    const auto original = text;
    bool renderer = false;
    size_t insert = std::string::npos;
    for (size_t pos = 0; pos < text.size();) {
        auto end = text.find('\n', pos);
        auto line = trim(text.substr(pos, end - pos));
        if (startsWith(line, "[")) {
            renderer = line == "[KTextEditor Renderer]";
            if (renderer) insert = end == std::string::npos ? text.size() : end + 1;
        } else if (renderer && trim(line.substr(0, line.find('='))) == "Text Font") {
            text.replace(pos, end - pos, "Text Font=" + font);
            insert = std::string::npos;
            break;
        }
        if (end == std::string::npos) break;
        pos = end + 1;
    }
    if (insert != std::string::npos) {
        if (insert && text[insert - 1] != '\n') text.insert(insert++, "\n");
        text.insert(insert, "Text Font=" + font + "\n");
    }
    if (original == text) return;
    std::string tmp = path + ".font-XXXXXX";
    int fd = mkstemp(tmp.data());
    if (fd < 0) return;
    bool ok = sendAll(fd, text);
    if (close(fd) || !ok || rename(tmp.c_str(), path.c_str())) unlink(tmp.c_str());
}

std::vector<std::string> applyToolkit(const std::string& preset, const std::string& configHome, const std::string& dataHomeIn, const std::string& appearance, bool kde, const js::Value& palette, const js::Value& sources) {
    // Explicit app presets keep their own colours even when the desktop has a custom palette.
    auto schemeFor = [&](const char* field) {
        if (sources[field].truthy()) {
            try { return resolve(sources[field].str(), "", {}); }
            catch (const std::out_of_range&) {} // a retired preset follows the desktop again
        }
        return resolve(preset, appearance, palette);
    };
    auto [key, sc] = schemeFor("qtPreset");
    auto [gtkKey, gtkScheme] = schemeFor("gtkPreset");
    std::string name = tokens::publicName(key), slug = tokens::publicSlug(key);
    std::string dataHome = !dataHomeIn.empty() ? dataHomeIn : env("HOME") + "/.local/share";
    std::vector<std::string> touched;
    auto write = [&](const std::string& path, const std::string& text) { writeFileAtomic(path, text); touched.push_back(path); };
    const auto qtFonts = appFonts(sources, "qtPreset", key, sc);
    const auto gtkFonts = appFonts(sources, "gtkPreset", gtkKey, gtkScheme);
    if (!kde && (sources["applicationFonts"].isObj() || sources["gtkPreset"].truthy()))
        gtkScheme.set("font", gtkFonts.ui);
    std::string css = gtkCss(tokens::publicName(gtkKey), gtkScheme);
    for (auto gtk : {"gtk-3.0", "gtk-4.0"}) {
        std::string path = configHome + "/" + gtk + "/gtk.css";
        write(path, mergeBlock(readFile(path), css));
    }
    std::string palettePath = configHome + "/qt6ct/colors/zoria-" + slug + ".conf";
    write(palettePath, qt6ctPalette(sc));
    if (slug != key) unlink((configHome + "/qt6ct/colors/zoria-" + key + ".conf").c_str());
    if (!kde) {
        std::string conf = configHome + "/qt6ct/qt6ct.conf";
        auto ini = readIni(readFile(conf));
        iniSet(ini, "Appearance", "color_scheme_path", palettePath);
        iniSet(ini, "Appearance", "custom_palette", "true");
        if (iniGet(ini, "Appearance", "style").empty()) iniSet(ini, "Appearance", "style", "Fusion");
        std::string iconTheme = iniGet(ini, "Appearance", "icon_theme");
        if (iconTheme.empty()) {
            std::string baseCfg = env("ZORIA_BASE_CONFIG_HOME");
            if (baseCfg.empty()) baseCfg = configHome;
            iconTheme = trim(split(readFile(baseCfg + "/zoria/icon-theme"), '\n')[0]);
        }
        if (!iconTheme.empty()) iniSet(ini, "Appearance", "icon_theme", iconTheme);
        iniSet(ini, "Fonts", "general", "\"" + qtFonts.qt() + "\"");
        iniSet(ini, "Fonts", "fixed", "\"" + qtFonts.qt(true) + "\"");
        write(conf, writeIni(ini));

        // Inside the private session profile (Hyprland, Wayfire, labwc), keep GTK settings.ini and private kdeglobals
        // synced so Nemo, Dolphin and Ark inherit dark/light preference, Polish-clean font, palette and icon theme (ROADMAP 42, 43).
        std::string darkPref = gtkScheme["dark"].truthy() ? "1" : "0";
        for (auto gtk : {"gtk-3.0", "gtk-4.0"}) {
            std::string spath = configHome + "/" + gtk + "/settings.ini";
            auto gini = readIni(readFile(spath));
            iniSet(gini, "Settings", "gtk-application-prefer-dark-theme", darkPref);
            iniSet(gini, "Settings", "gtk-font-name", gtkFonts.ui + " " + std::to_string(gtkFonts.normal));
            iniSet(gini, "Settings", "gtk-xft-antialias", "1");
            iniSet(gini, "Settings", "gtk-xft-hinting", "1");
            iniSet(gini, "Settings", "gtk-xft-hintstyle", "hintslight");
            if (!iconTheme.empty()) iniSet(gini, "Settings", "gtk-icon-theme-name", iconTheme);
            write(spath, writeIni(gini));
        }

        std::string kpath = configHome + "/kdeglobals";
        auto kini = readIni(readFile(kpath));
        auto schemeIni = readIni(kdeScheme(name, sc));
        for (auto& [sec, kvs] : schemeIni)
            for (auto& [k, v] : kvs) iniSet(kini, sec, k, v);
        iniSet(kini, "KDE", "widgetStyle", "Fusion");
        if (!iconTheme.empty()) iniSet(kini, "Icons", "Theme", iconTheme);
        // the preset's font, as KDE's platform theme reads it (family, size, and Qt's font description after it)
        for (auto key : {"font", "menuFont", "toolBarFont"}) iniSet(kini, "General", key, qtFonts.qt());
        iniSet(kini, "General", "fixed", qtFonts.qt(true));
        iniSet(kini, "General", "smallestReadableFont", qtFonts.qt(false, true));
        iniSet(kini, "WM", "activeFont", qtFonts.qt(false, false, true));
        if (sources["applicationFonts"].isObj() || sources["qtPreset"].truthy())
            kateFont(configHome + "/katerc", qtFonts.qt(true));
        // KDE's applications outside Plasma paint with a colour scheme they pick by name (UiSettings/ColorScheme, else
        // light Breeze), not with these colours: the scheme is also a file of that name, and the profile names it
        // (scripts/theme-apply.sh writes the same pair for a live palette). A test without a data folder of its own
        // never writes into the user's.
        iniSet(kini, "General", "ColorScheme", "ZORIA-Live");
        iniSet(kini, "General", "Name", "ZORIA-Live");
        // Under KDE's own platform theme (scripts/qt-theme.sh) a scheme named here would count as the application's own
        // choice, and the application would then ignore every later change of colours: there the colours above are
        // read straight from this file, and read again when the shell signals a change. Under qt6ct the name is what
        // makes a KDE application use them at all.
        if (env("QT_QPA_PLATFORMTHEME") == "kde")
            kini.erase(std::remove_if(kini.begin(), kini.end(), [](auto& sec) { return sec.first == "UiSettings"; }), kini.end());
        else
            iniSet(kini, "UiSettings", "ColorScheme", "ZORIA-Live");
        write(kpath, writeIni(kini));
        if (env("ZORIA_TEST").empty() || !dataHomeIn.empty() || !env("XDG_DATA_HOME").empty()) {
            auto fileIni = schemeIni;
            iniSet(fileIni, "General", "ColorScheme", "ZORIA-Live");
            iniSet(fileIni, "General", "Name", "ZORIA-Live");
            std::string where = (!dataHomeIn.empty() ? dataHomeIn : env("XDG_DATA_HOME", env("HOME") + "/.local/share")) + "/color-schemes";
            makeDirs(where);
            write(where + "/ZORIA-Live.colors", writeIni(fileIni));
        }
    }
    if (kde) {
        std::string clean = name;
        std::replace(clean.begin(), clean.end(), '/', '-');
        write(dataHome + "/color-schemes/ZORIA " + clean + ".colors", kdeScheme(name, sc));
        std::string former = key;
        for (auto& ch : former) ch = ch == '-' ? ' ' : char(toupper((unsigned char)ch));
        if (former != name) unlink((dataHome + "/color-schemes/ZORIA " + former + ".colors").c_str());
    }
    return touched;
}

// ------------------------------------------------------------------------------------------------ the lock screen
static const js::Value& locks() {
    static js::Value d = js::parse(readFile(g_root + "/assets/locks.json"));
    return d["locks"];
}
const js::Value& lockOf(const std::string& key) { return locks()[key]; }

static std::string pickFont(const js::Value& wanted) {
    static std::set<std::string> families;
    static bool read = false;
    if (!read) {
        read = true;
        for (auto& line : split(run({"fc-list", ":", "family"}, 10000), '\n'))
            for (auto& f : split(line, ',')) families.insert(trim(f));
    }
    for (auto& n : wanted.a) if (families.count(n.str())) return n.str();
    return wanted.a.back().str();
}

static std::string lrgba(const std::string& hex, double alpha = 1.0) {
    std::string h = hex;
    while (!h.empty() && h[0] == '#') h.erase(0, 1);
    char b[8];
    snprintf(b, sizeof b, "%02llx", py::round(alpha * 255));
    return "rgba(" + h.substr(0, 6) + b + ")";
}

// whose screen it is: the account's full name, else the login. hyprlock reads $ and # its own way and draws markup, so a name
// with any of these is left to the login too
static std::string lockName() {
    struct passwd* pw = getpwuid(getuid());
    std::string name = pw && pw->pw_gecos ? trim(split(std::string(pw->pw_gecos) + ",", ',')[0]) : "";
    return name.empty() || name.find_first_of("$#<>&\\\n") != std::string::npos ? "$USER" : name;
}

// a picture named in assets/locks.json: one of the shell's own, or "scene:NAME", the still of a living one (vendor/scrim)
std::string picture(const std::string& root, const std::string& name) {
    return startsWith(name, "scene:") ? root + "/vendor/scrim/scenes/" + name.substr(6) + "/still.png" : root + "/assets/wallpapers/" + name;
}

// `face`: the account's picture (scripts/avatar.sh lockface keeps it), drawn over the name; "" leaves the name alone
std::string lockConf(const std::string& preset, const std::string& root, const js::Value& palette, const std::string& face) {
    auto [key, sc] = tokens::scheme(preset, palette);
    js::Value lk = lockOf(key);
    std::string font = lk["clock_font"].isArr() ? pickFont(lk["clock_font"]) : lk["clock_font"].str();
    std::string bg = lk["background"].isStr() ? lk["background"].s : "";
    std::string path = bg == "screenshot" ? "screenshot" : !bg.empty() ? picture(root, bg) : "";
    const char* head = "# Generated by ZORIA. Edit through ZORIA settings; changes here are overwritten.";
    const char* general = "general {\n    hide_cursor = true\n    ignore_empty_input = true\n}";
    if (lk["requester"].truthy()) {
        const js::Value& r = lk["requester"];
        std::vector<std::string> out = {head, general,
            "background {\n    monitor =\n    color = " + lrgba(r["field"].str()) + "\n    blur_passes = 0\n}",
            "shape {\n    monitor =\n    size = 360, 190\n    color = " + lrgba(r["slab"].str()) + "\n    rounding = 0\n    border_size = 2\n    border_color = " +
                lrgba(r["edge"].str()) + "\n    position = 0, 0\n    halign = center\n    valign = center\n}",
            "label {\n    monitor =\n    text = Name:   $USER\n    color = " + lrgba(r["text"].str()) + "\n    font_size = 16\n    font_family = " + font +
                "\n    position = 0, 40\n    halign = center\n    valign = center\n}",
            "input-field {\n    monitor =\n    size = 300, 36\n    outline_thickness = 2\n    rounding = 0\n    outer_color = " + lrgba("#000000") +
                "\n    inner_color = " + lrgba("#FFFFFF") + "\n    font_color = " + lrgba("#000000") + "\n    fail_color = " + lrgba("#CC0000") +
                "\n    fade_on_empty = false\n    placeholder_text = Password:\n    position = 0, -20\n    halign = center\n    valign = center\n}"};
        return joinStr(out, "\n") + "\n";
    }
    std::vector<std::string> out = {head, general,
        "background {\n    monitor =\n" + (path.empty() ? "" : "    path = " + path + "\n") + "    color = " + lrgba(s(sc["base"])) + "\n    blur_passes = " +
            py::str(lk["blur"]) + "\n    blur_size = 6\n    brightness = " + py::str(lk["brightness"]) + "\n}"};
    std::string frame = lk["frame"].isStr() ? lk["frame"].s : "";
    // glass on a pale look: white on tinted glass; on a dark one (STARGLASS) its own dark glass and its own light words
    bool darkGlass = frame == "glass" && term::luminance(s(sc["text"])) > 0.5;
    bool aero = frame == "glass" && !darkGlass;
    if (!frame.empty()) {
        std::string radius = frame == "glass" ? "12" : "0";
        std::string fill = aero ? lrgba(key == "lagoon" ? "#2E8C78" : "#4F8FD6", 0.55) : darkGlass ? lrgba(s(sc["window"]), 0.6) : lrgba(s(sc["window"]), 0.92);
        std::string edge = frame == "glass" ? lrgba("#FFFFFF", 0.5) : lrgba("#B8924A");
        out.push_back("shape {\n    monitor =\n    size = 380, 250\n    color = " + fill + "\n    rounding = " + radius + "\n    border_size = 1\n    border_color = " + edge +
                      "\n    position = 0, -40\n    halign = center\n    valign = center\n}");
    }
    out.push_back("label {\n    monitor =\n    text = $TIME\n    color = " + lrgba(aero ? "#FFFFFF" : s(sc["text"])) + "\n    font_size = 92\n    font_family = " + font +
                  "\n    position = 0, 170\n    halign = center\n    valign = center\n}");
    out.push_back("label {\n    monitor =\n    text = cmd[update:60000] date +\"%A, %d %B\"\n    color = " + lrgba(!aero ? s(sc["dim"]) : "#EAF4FF") +
                  "\n    font_size = 18\n    font_family = " + font + "\n    position = 0, 100\n    halign = center\n    valign = center\n}");
    // STRATA's open tasks and habits of today ("3 things today"), from the file the shell keeps (services/Duties.qml)
    out.push_back("label {\n    monitor =\n    text = cmd[update:60000] cat \"${XDG_STATE_HOME:-$HOME/.local/state}/zoria/strata/today\" 2>/dev/null\n    color = " +
                  lrgba(!aero ? s(sc["text"]) : "#FFFFFF") + "\n    font_size = 14\n    font_family = " + font + "\n    position = 0, 70\n    halign = center\n    valign = center\n}");
    if (!frame.empty())
        out.push_back("label {\n    monitor =\n    text = $USER\n    color = " + lrgba(aero ? "#FFFFFF" : s(sc["text"])) + "\n    font_size = 20\n    font_family = " + font +
                      "\n    position = 0, -10\n    halign = center\n    valign = center\n}");
    bool pictured = frame.empty() && !face.empty();
    if (pictured)                                             // square where the preset's corners are, else round
        out.push_back("image {\n    monitor =\n    path = " + face + "\n    size = 88\n    rounding = " + (sc["radius"].integer() > 0 ? "-1" : "0") +
                      "\n    border_size = 2\n    border_color = " + lrgba(s(sc["highlight"])) + "\n    position = 0, -8\n    halign = center\n    valign = center\n}");
    if (frame.empty())
        out.push_back("label {\n    monitor =\n    text = " + lockName() + "\n    color = " + lrgba(s(sc["text"])) + "\n    font_size = " + (pictured ? "18" : "20") +
                      "\n    font_family = " + font + "\n    position = 0, " + (pictured ? "-78" : "-8") + "\n    halign = center\n    valign = center\n}");
    out.push_back("input-field {\n    monitor =\n    size = 300, 46\n    outline_thickness = 1\n    rounding = " + std::to_string(sc["radius"].integer() + (aero ? 4 : 0)) +
                  "\n    outer_color = " + lrgba(!aero ? s(sc["highlight"]) : "#8FA6C4") + "\n    inner_color = " + lrgba(!aero ? s(sc["base"]) : "#FFFFFF") +
                  "\n    font_color = " + lrgba(!aero ? s(sc["text"]) : "#1E1E1E") + "\n    check_color = " + lrgba(s(sc["link"])) + "\n    fail_color = " + lrgba("#D14A3C") +
                  "\n    fade_on_empty = false\n    placeholder_text = Password\n    position = 0, " + (pictured ? "-138" : frame.empty() ? "-60" : "-70") +
                  "\n    halign = center\n    valign = center\n}");
    return joinStr(out, "\n") + "\n";
}

std::string applyLock(const std::string& preset, const std::string& configHome, const std::string& root, const js::Value& palette) {
    std::string path = configHome + "/zoria/hyprlock.conf";
    writeFileAtomic(path, lockConf(preset, root, palette));
    // the same with the account's picture: scripts/labwc-lock.sh takes this one while there is a picture
    writeFileAtomic(configHome + "/zoria/hyprlock-face.conf", lockConf(preset, root, palette, configHome + "/zoria/lock-face.png"));
    return path;
}

// ------------------------------------------------------------------------------------------------ prompts
static std::string templateFile(const std::string& name, const std::string& key) {
    std::string text = readFile(g_root + "/assets/shell/" + name), upper = key;
    for (auto& c : upper) c = char(toupper((unsigned char)c));
    for (size_t p = 0; (p = text.find("@@NAME@@", p)) != std::string::npos; p += upper.size()) text.replace(p, 8, upper);
    return text;
}
static bool special(const std::string& key) { return key == "nextstep"; }
static void writeIfChanged(const std::string& path, const std::string& text) { std::string old; if (!readFile(path, old) || old != text) writeFileAtomic(path, text); }

std::string applyFishPrompt(const std::string& preset, const std::string& configHome, const js::Value& palette) {
    std::string key = tokens::scheme(preset, palette).first;
    std::string path = configHome + "/fish/conf.d/zoria-prompt.fish";
    if (special(key)) { writeFileAtomic(path, templateFile("fish-prompt-" + key + ".fish", key)); return path; }
    unlink(path.c_str());
    return "";
}

std::string zshPrompt(const std::string& preset, const js::Value& palette) {
    std::string key = tokens::scheme(preset, palette).first;
    return templateFile("zsh-prompt-" + (special(key) ? key : std::string("default")) + ".zsh", key);
}

std::string applyZsh(const std::string& preset, const std::string& configHome, const js::Value& palette) {
    std::string home = configHome + "/zsh";
    makeDirs(home);
    static const char* files[][2] = {{".zshenv", "zshenv"}, {".zprofile", "zprofile"}, {".zshrc", "zshrc"}};
    for (auto& f : files) writeIfChanged(home + "/" + f[0], readFile(g_root + "/assets/shell/" + f[1]));
    writeIfChanged(home + "/zoria-prompt.zsh", zshPrompt(preset, palette));
    return home;
}

std::string bashPrompt(const std::string& preset, const js::Value& palette) {
    std::string key = tokens::scheme(preset, palette).first;
    return templateFile("bash-prompt-" + (special(key) ? key : std::string("default")) + ".bash", key);
}

std::string applyBash(const std::string& preset, const std::string& configHome, const js::Value& palette) {
    std::string path = configHome + "/zoria/bash-prompt.bash";
    writeIfChanged(path, bashPrompt(preset, palette));
    return path;
}

}  // namespace look

// ------------------------------------------------------------------------------------------- tests (testhooks.hpp)
namespace {
testhooks::Add oh1("toolkit.BEGIN", [](const js::Value&) { return js::Value(std::string(look::GTK_BEGIN)); });
}  // namespace
