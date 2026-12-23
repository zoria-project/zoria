// apps.cpp — application themes that follow the preset's toolkit scheme: the Zed editor and Firefox.
//
// Zed: a theme file "ZORIA" and its selection, both inside the session's private profile. The profile's zed directory is
// a farm of links to your real ~/.config/zed, except settings.json (a copy that selects the theme) and themes/ (your themes
// plus zoria.json). Zed started from the session shows the preset; your real settings.json is never edited.
//
// Firefox is no longer themed (PRESETS D33, the user's call). What the former option left in the default profiles — the
// marked import block in userChrome.css / userContent.css, ZORIA's own stylesheets, the user.js line, the Plasma-start
// guard — is taken out again by firefoxRemove() and removeGuard(); your own stylesheet stays.
#include "apps.hpp"
#include "look.hpp"

#include <unistd.h>

#include <cmath>
#include <filesystem>
#include <regex>

using namespace helper;
namespace fs = std::filesystem;

namespace apps {

static const char* ZED_NAME = "ZORIA";
static const std::string FF_BEGIN = "/* >>> zoria */", FF_END = "/* <<< zoria */";

static double lum(const std::string& c) {
    auto f = [](double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    double ch[3];
    for (int i = 0; i < 3; i++) ch[i] = f(strtol(c.substr(1 + 2 * i, 2).c_str(), nullptr, 16) / 255.0);
    return 0.2126 * ch[0] + 0.7152 * ch[1] + 0.0722 * ch[2];
}

double contrast(const std::string& a, const std::string& b) {
    double la = lum(a.substr(0, 7)), lb = lum(b.substr(0, 7));
    if (la < lb) std::swap(la, lb);
    return (la + 0.05) / (lb + 0.05);
}

std::string readable(const std::string& colourIn, const std::string& backgroundIn, double want) {
    std::string colour = colourIn.substr(0, 7), background = backgroundIn.substr(0, 7);
    std::string target = lum(background) < 0.4 ? "#ffffff" : "#000000";
    for (int step = 0; step < 11; step++) {
        std::string c = look::mixLower(colour, target, step / 10.0);
        if (contrast(c, background) >= want) return c;
    }
    return target;
}

// ------------------------------------------------------------------------------------------------------------ Zed
js::Value zedTheme(const js::Value& sc) {
    using js::Value;
    bool dark = sc["dark"].truthy();
    auto c7 = [&](const char* k) { return sc[k].str().substr(0, 7); };
    std::string bg = c7("base"), panel = c7("window"), raised = c7("alt_base");
    std::string text = (sc.has("base_text") ? sc["base_text"].str() : sc["text"].str()).substr(0, 7), dim = c7("dim"), border = c7("border");
    std::string accent = readable(sc["link"].str(), bg);
    std::string select = c7("highlight"), focus = c7("focus");
    std::string red = readable(dark ? "#d9553f" : "#b3261e", bg), green = readable(dark ? "#6fbf73" : "#2e7d32", bg);
    std::string yellow = readable(dark ? "#e0b44a" : "#8a6100", bg), blue = readable(look::mixLower(accent, "#5a8fd8", 0.5), bg);
    std::string magenta = readable(look::mixLower(accent, "#b877db", 0.6), bg), cyan = readable(look::mixLower(accent, "#4fb8b0", 0.6), bg);
    std::string faint = look::mixLower(dim, bg, 0.45);
    auto mx = look::mixLower;
    std::string bright = readable(text, bg, 7);
    std::vector<std::pair<std::string, std::string>> flat = {
        {"background", panel}, {"surface.background", panel}, {"elevated_surface.background", raised},
        {"border", border}, {"border.variant", mx(border, panel, 0.5)}, {"border.focused", focus}, {"border.selected", focus},
        {"border.transparent", "#00000000"}, {"border.disabled", mx(border, panel, 0.6)},
        {"element.background", raised}, {"element.hover", mx(raised, text, 0.08)}, {"element.active", mx(raised, text, 0.14)},
        {"element.selected", mx(raised, text, 0.14)}, {"element.disabled", raised},
        {"ghost_element.background", "#00000000"}, {"ghost_element.hover", text + "14"}, {"ghost_element.active", text + "22"},
        {"ghost_element.selected", text + "1c"}, {"ghost_element.disabled", "#00000000"}, {"drop_target.background", accent + "33"},
        {"text", text}, {"text.muted", dim}, {"text.placeholder", faint}, {"text.disabled", faint}, {"text.accent", accent},
        {"icon", text}, {"icon.muted", dim}, {"icon.disabled", faint}, {"icon.placeholder", faint}, {"icon.accent", accent},
        {"status_bar.background", panel}, {"title_bar.background", panel}, {"title_bar.inactive_background", panel},
        {"toolbar.background", bg}, {"tab_bar.background", panel}, {"tab.inactive_background", panel}, {"tab.active_background", bg},
        {"search.match_background", yellow + "44"}, {"panel.background", panel}, {"panel.focused_border", focus},
        {"pane.focused_border", focus}, {"pane_group.border", border},
        {"scrollbar.thumb.background", dim + "55"}, {"scrollbar.thumb.hover_background", dim + "88"}, {"scrollbar.thumb.border", "#00000000"},
        {"scrollbar.track.background", "#00000000"}, {"scrollbar.track.border", "#00000000"},
        {"editor.foreground", text}, {"editor.background", bg}, {"editor.gutter.background", bg}, {"editor.subheader.background", panel},
        {"editor.highlighted_line.background", text + "0c"}, {"editor.active_line.background", text + "0c"},
        {"editor.line_number", faint}, {"editor.active_line_number", text}, {"editor.invisible", faint},
        {"editor.wrap_guide", border + "66"}, {"editor.active_wrap_guide", border},
        {"editor.document_highlight.read_background", accent + "22"}, {"editor.document_highlight.write_background", accent + "33"},
        {"terminal.background", bg}, {"terminal.foreground", text}, {"terminal.bright_foreground", bright}, {"terminal.dim_foreground", dim},
        {"terminal.ansi.black", mx(bg, text, 0.12)}, {"terminal.ansi.red", red}, {"terminal.ansi.green", green}, {"terminal.ansi.yellow", yellow},
        {"terminal.ansi.blue", blue}, {"terminal.ansi.magenta", magenta}, {"terminal.ansi.cyan", cyan}, {"terminal.ansi.white", text},
        {"terminal.ansi.bright_black", faint}, {"terminal.ansi.bright_red", red}, {"terminal.ansi.bright_green", green}, {"terminal.ansi.bright_yellow", yellow},
        {"terminal.ansi.bright_blue", blue}, {"terminal.ansi.bright_magenta", magenta}, {"terminal.ansi.bright_cyan", cyan}, {"terminal.ansi.bright_white", bright},
        {"link_text.hover", accent},
        {"conflict", yellow}, {"created", green}, {"deleted", red}, {"error", red}, {"hidden", faint}, {"hint", dim}, {"ignored", faint},
        {"info", blue}, {"modified", yellow}, {"predictive", faint}, {"renamed", blue}, {"success", green}, {"unreachable", dim}, {"warning", yellow}};
    Value style = Value::object();
    for (auto& [k, v] : flat) style.set(k, v);
    std::string sel = (contrast(select, bg) > 1.3 ? select : accent) + "55";
    style.set("players", Value::array().push(Value::object().set("cursor", accent).set("background", accent).set("selection", sel)));
    auto col = [](const std::string& c) { return Value::object().set("color", c); };
    auto ital = [](const std::string& c) { return Value::object().set("color", c).set("font_style", "italic"); };
    std::vector<std::pair<std::string, Value>> syntax = {
        {"attribute", col(cyan)}, {"boolean", col(magenta)}, {"comment", ital(dim)}, {"comment.doc", ital(dim)}, {"constant", col(magenta)},
        {"constructor", col(blue)}, {"embedded", col(text)}, {"emphasis", Value::object().set("font_style", "italic")},
        {"emphasis.strong", Value::object().set("font_weight", 700)}, {"enum", col(cyan)}, {"function", col(blue)}, {"hint", col(dim)},
        {"keyword", col(accent)}, {"label", col(accent)}, {"link_text", col(blue)}, {"link_uri", col(cyan)}, {"number", col(magenta)},
        {"operator", col(dim)}, {"preproc", col(accent)}, {"primary", col(text)}, {"property", col(text)}, {"punctuation", col(dim)},
        {"punctuation.bracket", col(dim)}, {"punctuation.delimiter", col(dim)}, {"punctuation.list_marker", col(accent)},
        {"punctuation.special", col(accent)}, {"string", col(green)}, {"string.escape", col(yellow)}, {"string.regex", col(yellow)},
        {"string.special", col(yellow)}, {"string.special.symbol", col(yellow)}, {"tag", col(accent)}, {"text.literal", col(green)},
        {"title", Value::object().set("color", text).set("font_weight", 700)}, {"type", col(cyan)}, {"variable", col(text)},
        {"variable.special", col(magenta)}, {"variant", col(cyan)}};
    Value syn = Value::object();
    for (auto& [k, v] : syntax) syn.set(k, v);
    style.set("syntax", syn);
    return Value::object()
        .set("$schema", "https://zed.dev/schema/themes/v0.2.0.json").set("name", ZED_NAME).set("author", "ZORIA (generated from the preset)")
        .set("themes", Value::array().push(Value::object().set("name", ZED_NAME).set("appearance", dark ? "dark" : "light").set("style", style)));
}

static bool startsAt(const std::string& s, size_t i, const char* p) { return s.compare(i, strlen(p), p) == 0; }

std::string setZedTheme(const std::string& text, const std::string& name) {
    std::string value = py::jsonString(name);
    size_t n = text.size(), i = 0;
    long depth = 0, keyAt = -1;
    bool inStr = false;
    while (i < n) {                                              // a top-level "theme" key outside strings and comments
        char c = text[i];
        if (inStr) {
            if (c == '\\') { i += 2; continue; }
            if (c == '"') inStr = false;
        } else if (startsAt(text, i, "//")) {
            i = text.find('\n', i);
            if (i == std::string::npos) break;
            continue;
        } else if (startsAt(text, i, "/*")) {
            i = text.find("*/", i);
            if (i == std::string::npos) break;
            i += 2;
            continue;
        } else if (c == '"') {
            if (depth == 1 && startsAt(text, i, "\"theme\"")) {
                size_t j = i + 7;
                while (j < n && isspace((unsigned char)text[j])) j++;
                if (j < n && text[j] == ':') { keyAt = long(i); break; }
            }
            inStr = true;
        } else if (c == '{' || c == '[') depth++;
        else if (c == '}' || c == ']') depth--;
        i++;
    }
    if (keyAt < 0) {
        size_t m = text.find('{');
        if (m == std::string::npos) return "{\n  \"theme\": " + value + "\n}\n";
        return text.substr(0, m + 1) + "\n  \"theme\": " + value + "," + text.substr(m + 1);
    }
    size_t j = text.find(':', size_t(keyAt)) + 1;
    while (j < n && strchr(" \t\r\n", text[j])) j++;
    size_t k;
    if (j < n && text[j] == '"') {                               // a plain name
        k = j + 1;
        while (k < n && text[k] != '"') k += text[k] == '\\' ? 2 : 1;
        k++;
    } else {                                                     // {"mode": ..., "light": ..., "dark": ...}
        long d = 0;
        k = j;
        while (k < n) {
            if (text[k] == '"') { for (k++; k < n && text[k] != '"'; k++) if (text[k] == '\\') k++; }      // a brace in a name is no brace
            else if (text[k] == '{') d++;
            else if (text[k] == '}' && --d == 0) { k++; break; }
            k++;
        }
    }
    return text.substr(0, j) + value + (k < n ? text.substr(k) : "");
}

static bool isLink(const fs::path& p) { std::error_code ec; return fs::is_symlink(fs::symlink_status(p, ec)); }
static bool existsF(const fs::path& p) { std::error_code ec; return fs::exists(p, ec); }

void zedFarm(const std::string& profileZed, const std::string& realZed) {
    std::error_code ec;
    fs::path profile(profileZed), real(realZed);
    if (isLink(profile)) fs::remove(profile, ec);
    fs::create_directories(profile / "themes", ec);
    if (!fs::is_directory(real, ec)) return;
    for (auto& entry : fs::directory_iterator(real, ec)) {
        fs::path child = entry.path(), target = profile / child.filename();
        std::string name = child.filename().string();
        if (name == "themes") {
            for (auto& theme : fs::directory_iterator(child, ec)) {
                fs::path link = profile / "themes" / theme.path().filename();
                if (!existsF(link) && !isLink(link) && theme.path().filename() != "zoria.json") fs::create_symlink(theme.path(), link, ec);
            }
        } else if (name == "settings.json") {
            if (!existsF(target)) fs::copy_file(child, target, ec);
        } else if (!existsF(target) && !isLink(target)) {
            if (fs::is_directory(child, ec)) fs::create_directory_symlink(child, target, ec);
            else fs::create_symlink(child, target, ec);
        }
    }
}

std::string zedApply(const js::Value& sc, const std::string& lookHome, const std::string& realHome) {
    std::error_code ec;
    if (fs::path(lookHome).lexically_normal() == fs::path(realHome).lexically_normal() || !fs::is_directory(realHome + "/zed", ec)) return "";
    std::string zed = lookHome + "/zed";
    zedFarm(zed, realHome + "/zed");
    std::string theme = zed + "/themes/zoria.json";
    writeFileAtomic(theme, py::dumpsIndent(zedTheme(sc), 2) + "\n");
    std::string settings = zed + "/settings.json", text;
    if (!readFile(settings, text)) text = "{\n}\n";
    std::string updated = setZedTheme(text);
    if (updated != text) writeFileAtomic(settings, updated);
    return theme;
}

// -------------------------------------------------------------------------------------------------------- Firefox
static std::string iniValue(const std::vector<std::pair<std::string, std::string>>& kvs, const std::string& key) {
    for (auto& [k, v] : kvs) if (lower(k) == lower(key)) return v;
    return "";
}

std::vector<std::string> firefoxProfiles(const std::string& homeIn) {
    std::string home = !homeIn.empty() ? homeIn : env("HOME");
    std::string base = env("ZORIA_BASE_CONFIG_HOME");
    std::vector<std::string> roots = {home + "/.mozilla/firefox", (base.empty() ? home + "/.config" : base) + "/mozilla/firefox"};
    std::vector<std::string> found;
    std::error_code ec;
    for (auto& root : roots) {
        std::string ini = root + "/profiles.ini", text;
        if (!fs::is_regular_file(ini, ec) || !readFile(ini, text)) continue;
        auto parsed = readIni(text);
        std::vector<std::string> chosen;
        for (auto& [sec, kvs] : parsed)
            if (startsWith(sec, "Install") && !iniValue(kvs, "Default").empty()) chosen.push_back(iniValue(kvs, "Default"));
        if (chosen.empty())
            for (auto& [sec, kvs] : parsed)
                if (startsWith(sec, "Profile") && iniValue(kvs, "Default") == "1" && !iniValue(kvs, "Path").empty()) chosen.push_back(iniValue(kvs, "Path"));
        for (auto& rel : chosen) {
            std::string path = rel[0] == '/' ? rel : root + "/" + rel;
            if (fs::is_directory(path, ec) && std::find(found.begin(), found.end(), path) == found.end()) found.push_back(path);
        }
    }
    return found;
}

static const std::vector<std::pair<std::string, std::string>> FF_SHEETS = {{"userChrome.css", "zoria-chrome.css"}, {"userContent.css", "zoria-content.css"}};
static const char* FF_OWN[] = {"zoria-colors.css", "zoria-chrome.css", "zoria-content.css"};
static const std::string USER_JS_LINE = "user_pref(\"toolkit.legacyUserProfileCustomizations.stylesheets\", true); // zoria: lets userChrome.css load\n";

static std::string withoutImport(const std::string& text) {
    std::string out;
    size_t at = 0;
    for (;;) {
        size_t b = text.find(FF_BEGIN, at);
        if (b == std::string::npos) break;
        size_t e = text.find(FF_END, b);
        if (e == std::string::npos) break;
        e += FF_END.size();
        if (e < text.size() && text[e] == '\n') e++;
        out += text.substr(at, b - at);
        at = e;
    }
    return out + text.substr(at);
}

static std::string pyStrip(const std::string& s) {
    size_t b = 0, e = s.size();
    while (b < e && isspace((unsigned char)s[b])) b++;
    while (e > b && isspace((unsigned char)s[e - 1])) e--;
    return s.substr(b, e - b);
}

static bool overwrite(const std::string& path, const std::string& text) {
    FILE* f = fopen(path.c_str(), "w");
    if (!f) return false;
    bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
    return fclose(f) == 0 && ok;
}

std::vector<std::string> firefoxRemove(const std::string& home) {
    std::vector<std::string> done;
    for (auto& profile : firefoxProfiles(home)) {
        std::string chrome = profile + "/chrome";
        for (auto own : FF_OWN) unlink((chrome + "/" + own).c_str());
        for (auto name : {"userChrome.css", "userContent.css"}) {
            std::string sheet = chrome + "/" + name, text;
            if (readFile(sheet, text)) {
                std::string updated = withoutImport(text);
                if (updated != text) overwrite(sheet, updated);
            }
        }
        std::string userJs = profile + "/user.js", text;
        if (readFile(userJs, text)) {
            for (size_t p; (p = text.find(USER_JS_LINE)) != std::string::npos;) text.erase(p, USER_JS_LINE.size());
            if (!pyStrip(text).empty()) overwrite(userJs, text);
            else unlink(userJs.c_str());
        }
        done.push_back(profile);
    }
    return done;
}

// the Plasma-start guard that emptied the colours: no colours, no guard
void removeGuard(const std::string& configHome) { unlink((configHome + "/plasma-workspace/env/zoria-firefox.sh").c_str()); }

}  // namespace apps
