// apply.cpp — zoria-helper apply: a preset's frame tokens to a compositor, and the shell's live entry that re-renders
// everything a preset paints (scripts/adapters/apply.py's successor).
//
//   zoria-helper apply hyprland|wayfire PRESET [--dry-run] [--out PATH] [--plugin NAME]...
//   zoria-helper apply theme PRESET [--palette JSON]     the shell applied a preset (or a colour pack: its palette)
//   zoria-helper apply shortcuts JSON                    the user's own keys changed
//   zoria-helper apply option KEY VALUE                  one TUNER option (options.json), then a refresh
//   zoria-helper apply source frame|toolkit [PRESET]     a slot taken from another preset ("" follows the preset)
//   zoria-helper apply appearance NAME                   the toolkit scheme in another appearance
//   zoria-helper apply variant [NAME]                    the glass presets' frame variant
//   zoria-helper apply firefox-remove                     what the former Firefox theming left behind, taken out (once)
//
// The live commands act on the compositor in ZORIA_COMPOSITOR (hyprland or wayfire); nothing happens elsewhere.
#include "adapters.hpp"
#include "apps.hpp"
#include "hyprland.hpp"
#include "keys.hpp"
#include "login.hpp"
#include "look.hpp"
#include "wayfire.hpp"

#include <cmath>
#include <cstdio>
#include <stdexcept>
#include "../testhooks.hpp"

using namespace helper;

namespace applier {

static std::string tokensKey(const std::string& name) {
    return tokens::key(name);                 // one place knows the aliases, and which looks are gone (they are STANDARD)
}

static std::string home() { return configHome(); }
static std::string stateFile(const std::string& name) { return home() + "/zoria/" + name; }

static js::Value readJson(const std::string& path, js::Value def) {
    std::string text;
    if (!readFile(path, text)) return def;
    try { return js::parse(text); } catch (const std::exception&) { return def; }
}

static js::Value shortcuts() { return readJson(stateFile("shortcuts.json"), js::Value::array()); }
static js::Value userInput() { js::Value v = readJson(stateFile("input.json"), js::Value::object()); return v.isObj() ? v : js::Value::object(); }
static js::Value options() { js::Value v = readJson(stateFile("options.json"), js::Value::object()); return v.isObj() ? v : js::Value::object(); }
static void saveOptions(const js::Value& o) { writeFileAtomic(stateFile("options.json"), py::dumps(o)); }
static std::string target(const std::string& compositor) {
    return compositor == "hyprland" ? home() + "/hypr/zoria.conf" : home() + "/zoria/wayfire.ini";
}

// o.get(k) == "…": only a string can be equal to one
static std::string ostr(const js::Value& o, const std::string& k) { return o[k].isStr() ? o[k].s : ""; }

// int(v) the way Python takes it: a number truncated, a string of digits (spaces and a sign allowed), a bool; else no value
static bool pyInt(const js::Value& v, long long& out) {
    if (v.isBool()) { out = v.b; return true; }
    if (v.isNum()) { out = (long long)v.n; return true; }
    if (!v.isStr()) return false;
    std::string s = trim(v.s);
    size_t i = s.size() && (s[0] == '+' || s[0] == '-') ? 1 : 0;
    if (i >= s.size()) return false;
    for (size_t j = i; j < s.size(); j++) if (!isdigit((unsigned char)s[j])) return false;
    out = strtoll(s.c_str(), nullptr, 10);
    return true;
}

js::Value compositorOptions(js::Value t, const js::Value& o, const std::string& compositor) {
    auto noAnim = [&] {
        js::Value a = t["anim"].isObj() ? t["anim"] : js::Value::object();
        a.set("style", "none").set("ms", 0);
        t.set("anim", a);
    };
    if (compositor == "hyprland") {
        std::string layout = o.has("hyprLayout") ? ostr(o, "hyprLayout") : "preset";
        if (layout == "dwindle" || layout == "master") t.set("win.default", "tiled").set("hypr.layout", layout);
        else if (layout == "scrolling") t.set("win.default", "scrolling");
        else if (layout == "floating") t.set("win.default", "floating");
        for (auto [key, token] : {std::pair<const char*, const char*>{"hyprGapsIn", "gap.in"}, std::pair<const char*, const char*>{"hyprGapsOut", "gap.out"}}) {
            long long n;
            if (o.has(key) && pyInt(o[key], n) && n >= 0) t.set(token, std::min(60LL, n));
        }
        if (ostr(o, "hyprBlur") == "off") t.set("blur", js::Value());
        else if (ostr(o, "hyprBlur") == "on" && !t["blur"].truthy()) t.set("blur", js::Value::object().set("size", 6).set("passes", 2));
        if (ostr(o, "hyprAnimations") == "false") { noAnim(); py::pop(t, "anim.workspace"); }
        std::string follow = ostr(o, "hyprFollowMouse");
        if (follow == "true" || follow == "false") t.set("hypr.follow_mouse", follow == "true" ? 1 : 0);
    } else if (compositor == "wayfire") {
        std::string tiling = ostr(o, "wfTiling");
        if (tiling == "on" || tiling == "off") t.set("win.default", tiling == "on" ? "tiled" : "floating");
        if (ostr(o, "wfAnimations") == "false") noAnim();
        js::Value extra = js::Value::array();
        if (ostr(o, "wfWobbly") == "true") extra.push("wobbly");
        if (ostr(o, "wfFollowFocus") == "true") extra.push("follow-focus");
        if (!extra.a.empty()) t.set("wf.plugins", extra);
    }
    return t;
}

static js::Value withOptions(const js::Value& tok, const std::string& compositor) {
    js::Value o = options();
    js::Value t = compositorOptions(tok, o, compositor);
    t.set("input.accel", ostr(o, "mouseAccel") == "adaptive" ? "adaptive" : "flat");
    js::Value user = userInput();                             // the INPUT page: only what was set there
    if (!user.o.empty()) {
        t.set("input.user", user);
        if (user["cursorTheme"].truthy() || user["cursorSize"].truthy()) {
            js::Value cur = t["cursor"].truthy() ? t["cursor"] : js::Value::object().set("theme", "default").set("size", 24);
            if (user["cursorTheme"].truthy()) cur.set("theme", user["cursorTheme"]);
            if (user["cursorSize"].truthy()) cur.set("size", user["cursorSize"]);
            t.set("cursor", cur);
        }
        long long n;
        if (user["desktops"].truthy() && pyInt(user["desktops"], n)) {
            t.set("places", n);
            py::pop(t, "grid");                               // a count chosen by hand decides the grid, not the preset's shape
        }
    }
    t.set("ring", ostr(o, "ringButton"));                     // what opens the window ring: "super", "off", else the plain middle button
    t.set("switcher", ostr(o, "switcherStyle") == "native" ? "native" : "list");
    long long fPct = 100;
    if (o.has("frameScale") && pyInt(o["frameScale"], fPct) && fPct != 100) {
        double f = std::clamp((double)fPct, 75.0, 200.0) / 100.0;
        if (t["border.width"].isNum() && t["border.width"].n > 0)
            t.set("border.width", std::max(1LL, (long long)std::llround(t["border.width"].n * f)));
        if (t["radius"].isNum() && t["radius"].n > 0)
            t.set("radius", std::max(1LL, (long long)std::llround(t["radius"].n * f)));
        if (t["titlebar"].isObj()) {
            js::Value tb = t["titlebar"];
            if (tb["height"].isNum() && tb["height"].n > 0)
                tb.set("height", std::max(16LL, (long long)std::llround(tb["height"].n * f)));
            if (tb["size"].isNum() && tb["size"].n > 0)
                tb.set("size", std::max(8LL, (long long)std::llround(tb["size"].n * f)));
            t.set("titlebar", tb);
        }
        if (t["deco"].isObj()) {
            js::Value dc = t["deco"];
            if (dc["button_size"].isNum() && dc["button_size"].n > 0)
                dc.set("button_size", std::max(10LL, (long long)std::llround(dc["button_size"].n * f)));
            if (dc["button_width"].isNum() && dc["button_width"].n > 0)
                dc.set("button_width", std::max(12LL, (long long)std::llround(dc["button_width"].n * f)));
            if (dc["button_gap"].isNum() && dc["button_gap"].n > 0)
                dc.set("button_gap", std::max(1LL, (long long)std::llround(dc["button_gap"].n * f)));
            if (dc["button_margin"].isNum() && dc["button_margin"].n > 0)
                dc.set("button_margin", std::max(1LL, (long long)std::llround(dc["button_margin"].n * f)));
            t.set("deco", dc);
        }
    }
    return t;
}

static std::string currentVariant() { return trim(readFile(stateFile("variant"))); }

// ZORIA's Wayfire frames: their look file, written before wayfire.ini so the reload that follows reads both; the
// plugin's path when it is built for this Wayfire, else "" and the stock frames
static std::string decoInstall(const js::Value& t) {
    std::string so = wayfire::decoPlugin();
    writeFileAtomic(home() + "/zoria/deco.conf", wayfire::decoConf(t));
    return so;
}

// every marked block (a line starting with BEGIN to a line starting with END, that line included) taken out
static size_t lineStarting(const std::string& text, const std::string& with, size_t from) {
    for (size_t ls = from; ls < text.size();) {
        if (text.compare(ls, with.size(), with) == 0) return ls;
        size_t nl = text.find('\n', ls);
        if (nl == std::string::npos) break;
        ls = nl + 1;
    }
    return std::string::npos;
}

static std::string withoutBlocks(const std::string& text, const std::string& begin, const std::string& end) {
    std::string out;
    size_t at = 0;
    for (;;) {
        size_t b = lineStarting(text, begin, at);
        if (b == std::string::npos) break;
        size_t nl = text.find('\n', b);
        size_t e = nl == std::string::npos ? std::string::npos : lineStarting(text, end, nl + 1);
        if (e == std::string::npos) break;
        nl = text.find('\n', e);
        out += text.substr(at, b - at);
        at = nl == std::string::npos ? text.size() : nl + 1;
    }
    return out + text.substr(at);
}

// The stock Hyprland and Wayfire sessions read the user's own configuration: a marked ZORIA part keeps the shell and its
// keys there; every line outside it stays the user's. Opt out with an empty file zoria/stock-off.
static std::vector<std::string> stock(const std::string& compositor, const js::Value& t, const std::vector<std::string>& plugins) {
    if (exists(stateFile("stock-off"))) return {};
    if (compositor == "wayfire") {
        std::string user = home() + "/wayfire.ini";
        if (!exists(user)) return {};
        wayfire::Options wo;
        wo.extraPlugins = plugins;
        wo.deco = decoInstall(t);
        wayfire::install(wayfire::render(t, shortcuts(), g_root, wo).text, user, true);
        return {};
    }
    std::string lua = home() + "/hypr/hyprland.lua", conf = home() + "/hypr/hyprland.conf";
    if (exists(lua)) {                    // 0.56 reads hyprland.lua first; Lua cannot source a hyprlang file
        std::string own = withoutBlocks(readFile(lua), "-- >>> zoria", "-- <<< zoria");
        auto r = hyprland::renderLua(t, shortcuts(), g_root, true, hyprland::userBound(own));
        hyprland::installLua(r.text, lua);
        return r.log;
    }
    if (exists(conf)) hyprland::installSource(conf, target("hyprland"));
    return {};
}

Applied apply(const std::string& compositor, const std::string& preset, const std::string& out, bool dryRun,
              const std::vector<std::string>& plugins, const js::Value& palette) {
    js::Value t = withOptions(tokens::tokens(preset), compositor);
    std::string variant = currentVariant();
    if (t["titlebar.blur"].truthy() && !variant.empty()) t = tokens::withVariant(t, variant);    // glass presets only
    if (palette.isObj()) t = tokens::framePalette(t, palette);  // a colour pack or the wallpaper's colours: the frame too
    // The ZORIA sessions read none of the user's files: their keyboard is the INPUT page's, else the machine's layout.
    js::Value session = t;
    if (out.empty()) session.set("input.user", keys::sessionInput(t["input.user"].isObj() ? t["input.user"] : js::Value::object()));
    // A file written elsewhere (--out) or printed (--dry-run) is a test or a preview: it must not start a session.
    bool autostart = out.empty() && !dryRun;
    Applied a;
    if (compositor == "wayfire") {
        wayfire::Options wo;
        wo.extraPlugins = plugins;
        wo.autostart = autostart;
        if (!dryRun && (out.empty() || !env("ZORIA_DECO_SO").empty())) wo.deco = decoInstall(t);
        auto r = wayfire::render(session, shortcuts(), g_root, wo);
        a.text = r.text, a.log = r.log;
    } else {
        auto r = hyprland::render(t, shortcuts(), g_root, autostart);
        a.text = r.text, a.log = r.log;
    }
    std::string path = !out.empty() ? out : target(compositor);
    if (dryRun) return a;
    if (out.empty()) writeFileAtomic(stateFile("places"), (t.has("places") ? py::str(t["places"]) : "4") + "\n");   // for the shell
    if (compositor == "wayfire") a.conflicts = wayfire::install(a.text, path);
    else hyprland::install(a.text, path);
    if (compositor == "hyprland" && out.empty()) {            // the ZORIA session's Lua file: all a Hyprland 0.57 reads
        auto lua = hyprland::renderLua(session, shortcuts(), g_root, true);
        hyprland::installSessionLua(lua.text, path.substr(0, path.rfind('/')));
    }
    if (out.empty())                                          // a test or preview file never reaches the user's configuration
        for (auto& l : stock(compositor, t, plugins)) a.log.push_back(l);
    return a;
}

// the private configuration root of the Hyprland and Wayfire sessions (scripts/session_paths.py)
static std::string lookHome() { return home() + "/zoria/profiles/native"; }

static void note(const std::string& what) { fprintf(stderr, "note: %s\n", what.c_str()); }

static void reload(const std::string& compositor) {
    if (compositor == "hyprland" && !env("HYPRLAND_INSTANCE_SIGNATURE").empty()) run({"hyprctl", "reload"}, 5000);
}

// what a preset paints outside the compositor: toolkit colours, the lock screen, the prompts, the login screens, Zed
static void paint(const std::string& tool, const js::Value& o, const js::Value& palette) {
    std::string look = lookHome();
    std::string appearance = o["appearance"].truthy() ? py::str(o["appearance"]) : "";
    look::applyToolkit(tool, look, "", appearance, false, palette, o);
    look::applyLock(tool, home(), g_root, palette);
    look::applyFishPrompt(tool, look, palette);
    look::applyZsh(tool, look, palette);                      // zsh reads ZDOTDIR, which the private profile sets
    look::applyBash(tool, look, palette);                     // and bash takes its prompt from PROMPT_COMMAND, set the same way
    login::sync(tool, appearance, palette);         // only after install-sddm.sh made its two files yours
    login::greeterSync(tool, appearance, palette);  // and the greeter's, after install-greeter.sh
    js::Value sc = look::resolve(tool, appearance, palette).second;
    if (ostr(o, "themeZed") != "false") apps::zedApply(sc, look, home());     // inside the private profile only
}

// The shell's entry: remember the preset or shortcuts, re-render, reload. An unknown preset name keeps the last good one.
void live(const std::string& compositor, const std::string& action, const std::string& value, const js::Value& palette) {
    if (action == "shortcuts") writeFileAtomic(stateFile("shortcuts.json"), value);
    std::string presetFile = stateFile("preset");
    if (action == "theme") {
        try {
            tokens::tokens(value);
            writeFileAtomic(presetFile, tokensKey(value) + "\n");
        } catch (const std::exception& e) { note(e.what()); }
    }
    std::string name = exists(presetFile) ? trim(readFile(presetFile)) : "standard";
    if (action == "theme") {                                  // a whole preset puts every slot back on that preset
        js::Value o = options();
        py::pop(o, "frame");
        py::pop(o, "toolkit");
        if (palette.isObj()) o.set("palette", palette);
        else py::pop(o, "palette");
        saveOptions(o);
    }
    js::Value o = options();
    js::Value pal = tokens::cleanPalette(o["palette"]);       // every adapter below draws in it
    std::string frame = o["frame"].truthy() ? tokensKey(py::str(o["frame"])) : name;
    std::string tool = o["toolkit"].truthy() ? tokensKey(py::str(o["toolkit"])) : name;
    try {
        apply(compositor, frame, "", false, {}, pal);
    } catch (const std::exception& e) { note(e.what()); }
    try {
        paint(tool, o, pal);
    } catch (const std::exception& e) { note(e.what()); }
    reload(compositor);
}

// Firefox is no longer themed (PRESETS D33): its leftovers go, once — the profile's ZORIA stylesheets and import block,
// the Plasma-start guard and the option. Nothing happens when there is nothing left.
static void firefoxCleanup() {
    bool any = exists(home() + "/plasma-workspace/env/zoria-firefox.sh");
    for (auto& prof : apps::firefoxProfiles()) if (exists(prof + "/chrome/zoria-colors.css")) any = true;
    js::Value o = options();
    if (o.has("themeFirefox")) { py::pop(o, "themeFirefox"); saveOptions(o); }
    if (!any) return;
    apps::firefoxRemove();
    apps::removeGuard(home());
}

static void refresh() {
    std::string comp = env("ZORIA_COMPOSITOR");
    if (comp == "hyprland" || comp == "wayfire") live(comp, "refresh", "", js::Value());
}

int main(const std::vector<std::string>& argv) {
    try {
        size_t n = argv.size();
        std::string cmd = n ? argv[0] : "";
        if (cmd == "app-presets" && (n == 3 || n == 4)) {
            js::Value o = options();
            auto select = [&](const std::string& field, const std::string& value) {
                if (value.empty()) py::pop(o, field);
                else o.set(field, look::resolve(value, "", {}).first);
            };
            select("qtPreset", argv[1]);
            select("gtkPreset", argv[2]);
            if (n == 4) {
                auto fonts = js::parse(argv[3]);
                if (!fonts.isObj()) throw std::invalid_argument("Invalid application fonts");
                o.set("applicationFonts", fonts);
            }
            std::string tool = o["toolkit"].truthy() ? ostr(o, "toolkit") : trim(readFile(stateFile("preset")));
            look::applyToolkit(tool.empty() ? "standard" : tool, lookHome(), "", ostr(o, "appearance"),
                               false, tokens::cleanPalette(o["palette"]), o);
            saveOptions(o);
            if (env("ZORIA_TEST").empty()) {
                for (auto type : {"int32:0", "int32:2"}) // PaletteChanged, FontChanged
                    run({"dbus-send", "--session", "--type=signal", "/KGlobalSettings", "org.kde.KGlobalSettings.notifyChange", type, "int32:0"}, 2000);
            }
            return 0;
        }
        if (cmd == "option" && n >= 3) {
            js::Value o = options();
            o.set(argv[1], argv[2]);
            saveOptions(o);
            refresh();
            return 0;
        }
        if (cmd == "source" && n >= 2) {
            js::Value o = options();
            if (n >= 3 && !argv[2].empty()) o.set(argv[1], argv[2]);
            else py::pop(o, argv[1]);
            saveOptions(o);
            refresh();
            return 0;
        }
        if (cmd == "appearance" && n >= 2) {
            js::Value o = options();
            o.set(cmd, argv[1]);
            saveOptions(o);
            refresh();
            return 0;
        }
        if (cmd == "firefox-remove" || cmd == "firefox-neutral" || cmd == "firefox-session") { firefoxCleanup(); return 0; }   // the old names too
        if (cmd == "variant") {
            writeFileAtomic(stateFile("variant"), (n > 1 ? argv[1] : "") + "\n");
            refresh();
            return 0;
        }
        if (cmd == "theme" || cmd == "shortcuts") {
            std::string comp = env("ZORIA_COMPOSITOR");
            js::Value palette;
            for (size_t i = 2; i + 1 < n; i++)
                if (argv[i] == "--palette") {
                    try { palette = tokens::cleanPalette(js::parse(argv[i + 1])); } catch (const std::exception&) { palette = js::Value(); }
                    break;
                }
            if (comp == "hyprland" || comp == "wayfire") live(comp, cmd, n > 1 ? argv[1] : "", palette);
            return 0;
        }
        std::vector<std::string> pos, plugins;
        std::string out;
        bool dryRun = false;
        for (size_t i = 0; i < n; i++) {
            if (argv[i] == "--dry-run") dryRun = true;
            else if (argv[i] == "--out" && i + 1 < n) out = argv[++i];
            else if (startsWith(argv[i], "--out=")) out = argv[i].substr(6);
            else if (argv[i] == "--plugin" && i + 1 < n) plugins.push_back(argv[++i]);
            else if (startsWith(argv[i], "--plugin=")) plugins.push_back(argv[i].substr(9));
            else if (startsWith(argv[i], "--")) throw std::invalid_argument("unrecognized argument " + argv[i]);
            else pos.push_back(argv[i]);
        }
        if (pos.size() != 2 || (pos[0] != "hyprland" && pos[0] != "wayfire")) {
            fprintf(stderr, "usage: zoria-helper apply hyprland|wayfire PRESET [--dry-run] [--out PATH] [--plugin NAME]\n"
                            "       zoria-helper apply theme|shortcuts|option|source|appearance|variant|firefox-remove ...\n");
            return 2;
        }
        Applied a = apply(pos[0], pos[1], out, dryRun, plugins, js::Value());
        if (dryRun) fputs(a.text.c_str(), stdout);
        for (auto& l : a.log) fprintf(stderr, "note: %s\n", l.c_str());
        for (auto& s : a.conflicts) fprintf(stderr, "warning: [%s] is also defined outside the ZORIA block; duplicates may override it\n", s.c_str());
        return 0;
    } catch (const std::exception& e) {
        fprintf(stderr, "zoria-helper apply: %s\n", e.what());
        return 1;
    }
}

}  // namespace applier

// ------------------------------------------------------------------------------------------- tests (testhooks.hpp)
namespace {
using testhooks::Add;
using testhooks::S;
Add ah1("apply.options", [](const js::Value&) { return applier::options(); });
Add ah2("apply.with_options", [](const js::Value& a) { return applier::withOptions(a[0], S(a[1])); });
Add ah3("apply.compositor_options", [](const js::Value& a) { return applier::compositorOptions(a[0], a[1], S(a[2])); });
Add ah4("apply.tokens_key", [](const js::Value& a) { return js::Value(applier::tokensKey(S(a[0]))); });
}  // namespace
