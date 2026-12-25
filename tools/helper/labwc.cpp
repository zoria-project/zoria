// labwc.cpp — zoria-helper labwc …: the labwc session's own configuration, written by one locked writer (settings, the
// preset's frame and the keys), and its small runtime operations (scripts/labwc-config.py, labwc-runtime.py).
//
//   zoria-helper labwc generate                  render rc.xml, menu.xml, themerc-override, environment from the settings
//   zoria-helper labwc get                       the settings as one JSON object of strings
//   zoria-helper labwc set KEY VALUE             one setting, then a re-render (and labwc --reconfigure in the session)
//   zoria-helper labwc theme NAME COLORS [PALETTE]   a preset: its frame here, its colours everywhere else it paints
//   zoria-helper labwc shortcuts JSON            the user's own keys
//   zoria-helper labwc install                   labwc's folder taken over (the old one kept), autostart and portals written
//   zoria-helper labwc wallpaper current|set FILE · keyboard next|current · night|night-on [K]|night-off · screenshot MODE [DIR]
//   zoria-helper labwc screenshot-for FILE pick|full [WHO]      an app asked, through the portal
#include "labwc.hpp"
#include "adapters/apps.hpp"
#include "adapters/keys.hpp"
#include "adapters/login.hpp"
#include "adapters/look.hpp"
#include "profile.hpp"
#include "term.hpp"
#include "xml.hpp"

#include <fcntl.h>
#include <signal.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include <ctime>
#include <filesystem>
#include <stdexcept>
#include "testhooks.hpp"

using namespace helper;
namespace fs = std::filesystem;

namespace labwc {

static std::string config() { return configHome(); }
static std::string dir() { std::string d = env("ZORIA_LABWC_CONFIG"); return d.empty() ? config() + "/labwc" : d; }
static std::string stateFile() { return config() + "/zoria/labwc.json"; }
static std::string labwcProfile() { return profile::sessionProfile("labwc"); }

static const char* IDLE[] = {"autoLock", "lockTimeout", "lockOnResume", "screenOff", "acSuspend", "batterySuspend", "lowBatterySuspend"};

js::Value defaults() {
    return js::Value::object()
        .set("desktops", 4).set("layouts", "us,pl").set("variants", "").set("switchKey", "grp:alt_shift_toggle").set("repeatRate", 25)
        .set("repeatDelay", 600).set("cursorTheme", "breeze_cursors").set("cursorSize", 24).set("iconTheme", "YAMIS-Cosmic")
        .set("focusPolicy", "ClickToFocus").set("placement", "center").set("clickRaise", true).set("borderSnap", 10).set("doubleClick", 400)
        .set("autoLock", true).set("lockTimeout", 10).set("lockOnResume", true).set("screenOff", 15).set("acSuspend", 0)
        .set("batterySuspend", 900).set("lowBatterySuspend", 300)
        .set("pointerAccel", false)                   // mouse acceleration is off unless asked for, as on Hyprland and Wayfire
        .set("mouseAccel", "flat").set("pointerSpeed", 0).set("scrollSpeed", 100).set("naturalScroll", "off").set("metaKey", "shell")
        .set("frameScale", 100).set("ringButton", "middle")
        .set("theme", "CIRRUS").set("colors", js::Value::object()).set("shortcuts", js::Value::array());
}

js::Value load() {
    js::Value s = defaults();
    std::string text;
    if (readFile(stateFile(), text)) {
        js::Value saved = js::parse(text);
        for (auto& [k, v] : saved.o) s.set(k, v);
    }
    return s;
}

static void write(const std::string& path, const std::string& content) {
    if (!writeFileAtomic(path, content)) throw std::runtime_error("cannot write " + path);
}

static std::string command(const std::string& action) { return shellJoin({"qs", "-p", g_root, "ipc", "call", "action", "run", action}); }

static std::string modName(const std::string& m) {
    if (m == "Meta") return "W";
    if (m == "Ctrl") return "C";
    if (m == "Alt") return "A";
    if (m == "Shift") return "S";
    throw std::out_of_range("no modifier " + m);
}

// a key of the shared table ("Meta+Shift+V") as labwc writes it ("W-S-v")
static std::string sharedKeyname(const std::string& key) {
    auto parts = split(key, '+');
    std::string k = parts.back();
    static const std::vector<std::pair<std::string, std::string>> KEYSYMS = {{"Space", "space"}, {"Return", "Return"}, {"comma", "comma"},
        {"slash", "slash"}, {"Print", "Print"}, {"Tab", "Tab"}, {"Escape", "Escape"}};
    bool mapped = false;
    for (auto& [a, b] : KEYSYMS) if (a == k) { k = b; mapped = true; }
    if (!mapped && k.size() == 1) k = lower(k);
    std::string out;
    for (size_t i = 0; i + 1 < parts.size(); i++) out += modName(parts[i]) + "-";
    return out + k;
}

static std::string presetKey(const std::string& name) {
    std::string k = lower(trim(name));
    for (auto& c : k) if (c == ' ') c = '-';
    const js::Value& aliases = tokens::data()["aliases"];
    return aliases.has(k) ? aliases[k].str() : k;
}

static bool frameTokens(const std::string& name, js::Value& out) {
    try { out = tokens::tokens(name); return true; } catch (const std::exception&) { return false; }
}

// labwc reads `environment` first and then looks for rc.xml, menu.xml and autostart under the XDG_CONFIG_HOME it just set:
// the session profile. The profile gets a link to labwc's own folder, so a real login finds its configuration.
static void linkProfile() {
    std::error_code ec;
    fs::path link = fs::path(labwcProfile()) / "labwc";
    bool isLink = fs::is_symlink(fs::symlink_status(link, ec));
    if (isLink && !fs::exists(link, ec)) { fs::remove(link, ec); isLink = false; }
    if (!fs::exists(link, ec) && !isLink && fs::weakly_canonical(dir(), ec) != fs::weakly_canonical(link, ec)) {
        fs::create_directories(link.parent_path(), ec);
        fs::create_directory_symlink(dir(), link, ec);
    }
}

static long long pyInt(const js::Value& v) {
    if (v.isNum()) return (long long)v.n;
    if (v.isBool()) return v.b;
    std::string s = trim(v.str());
    size_t i = !s.empty() && (s[0] == '-' || s[0] == '+') ? 1 : 0;
    if (i >= s.size()) throw std::invalid_argument("invalid literal for int(): '" + v.str() + "'");
    for (size_t j = i; j < s.size(); j++) if (!isdigit((unsigned char)s[j])) throw std::invalid_argument("invalid literal for int(): '" + v.str() + "'");
    return strtoll(s.c_str(), nullptr, 10);
}

// the shared key table as labwc keybinds: the same keys as on Hyprland and Wayfire
static void bindShared(xml::Node& keyboard, const js::Value& s) {
    long long desktops = pyInt(s["desktops"]);
    for (auto& [key, action] : keys::merged(s["shortcuts"])) {
        std::string name = sharedKeyname(key), kind = action[0].str();
        auto bind = [&](std::vector<std::pair<std::string, std::string>> extra = {}) -> xml::Node& {
            std::vector<std::pair<std::string, std::string>> a = {{"key", name}};
            a.insert(a.end(), extra.begin(), extra.end());
            return keyboard.add("keybind", a);
        };
        std::string what = action.size() > 1 ? py::str(action[1]) : "", arg = action.size() > 2 ? py::str(action[2]) : "";
        if (kind == "hold") {
            bind().add("action", {{"name", "Execute"}, {"command", command(what + "-on")}});
            bind({{"onRelease", "yes"}}).add("action", {{"name", "Execute"}, {"command", command(what + "-off")}});
        } else if (kind == "qs") bind().add("action", {{"name", "Execute"}, {"command", command(what)}});
        else if (kind == "exec" || kind == "media") bind().add("action", {{"name", "Execute"}, {"command", keys::withRoot(what, g_root)}});
        else if (what == "close") bind().add("action", {{"name", "Close"}});
        else if (what == "fullscreen") bind().add("action", {{"name", "ToggleFullscreen"}});
        else if (what == "float") bind().add("action", {{"name", "ToggleMaximize"}});
        else if (what == "move") bind().add("action", {{"name", "SnapToEdge"}, {"direction", arg}});
        else if (what == "cycle") bind().add("action", {{"name", arg == "next" ? "NextWindow" : "PreviousWindow"}});
        else if ((what == "workspace" || what == "sendto") && (arg == "up" || arg == "down")) continue;      // labwc's desktops are one row
        else if ((what == "workspace" || what == "sendto") && (arg == "prev" || arg == "next" || arg == "left" || arg == "right"))
            bind().add("action", {{"name", what == "workspace" ? "GoToDesktop" : "SendToDesktop"}, {"to", arg == "prev" || arg == "left" ? "left" : "right"},
                                  {"wrap", s["workspaceWrap"].isStr() && s["workspaceWrap"].str() == "off" ? "no" : "yes"}});
        else if (what == "workspace" && pyInt(action[2]) <= desktops) bind().add("action", {{"name", "GoToDesktop"}, {"to", arg}});
        else if (what == "sendto" && pyInt(action[2]) <= desktops) bind().add("action", {{"name", "SendToDesktop"}, {"to", arg}});
    }
    // Meta pressed and let go on its own: the launcher (labwc runs it only if no other key came in between)
    if (keys::metaOpensLauncher(s))
        keyboard.add("keybind", {{"key", "Super_L"}, {"onRelease", "yes"}}).add("action", {{"name", "Execute"}, {"command", command("ui:launcher")}});
}

// Right-click on the empty desktop: what each historical preset offered from its own root menu (label, target); a target
// is a command, an action id of the shell ("ui:launcher"), or "@menu-id" for a labwc menu; an empty label is a separator.
using Menu = std::vector<std::pair<std::string, std::string>>;
static const Menu DEFAULT_ROOT_MENU = {{"New Terminal", "alacritty"}, {"Launcher", "ui:launcher"}, {"", ""}, {"Reload Shell", "ui:reload"}};
static const std::vector<std::pair<std::string, Menu>> ROOT_MENUS = {
    {"aero", {{"New Terminal", "alacritty"}, {"", ""}, {"Personalize", "panel:cfg"}, {"Refresh", "ui:reload"}}},
    {"nextstep", {{"New Shell", "alacritty"}, {"Workspace Manager", "ui:control"}, {"", ""}, {"Reload", "ui:reload"}}},
    {"rio", {{"New", "alacritty"}, {"", ""}, {"Windows", "@client-list-combined-menu"}}},
    {"porcelain", {{"Change Desktop Picture", "wall:random"}, {"New Terminal", "alacritty"}, {"", ""}, {"Get Info", "ui:admin"}}},
    {"bsd", {{"Open Terminal Here", "alacritty"}, {"Applications", "ui:launcher"}, {"", ""}, {"Desktop Settings", "ui:admin"}}}};

static std::vector<std::string> pySlice(const std::vector<std::string>& v, long long from, bool head) {   // v[from:] or v[:from]
    long long n = (long long)v.size(), i = from < 0 ? std::max(0LL, n + from) : std::min(n, from);
    return head ? std::vector<std::string>(v.begin(), v.begin() + i) : std::vector<std::string>(v.begin() + i, v.end());
}

void render(const js::Value& s) {
    profile::prepare();
    xml::Node tree;
    tree.tag = "labwc_config";
    tree.add("core").add("decoration", "server");
    xml::Node& theme = tree.add("theme");
    std::string name = s.has("theme") ? py::str(s["theme"]) : "CIRRUS";
    for (auto& c : name) c = char(toupper((unsigned char)c));
    for (size_t p; (p = name.find("ZORIA ")) != std::string::npos;) name.erase(p, 6);
    std::string key = presetKey(name);
    js::Value ft;
    bool haveFt = frameTokens(name, ft);                       // the same frame tokens Hyprland and Wayfire are rendered from
    bool classic = haveFt ? (ft["radius"].num() == 0 && !ft["shadow"].truthy())
                          : (key == "nextstep");
    double fScale = s.has("frameScale") ? std::clamp((double)pyInt(s["frameScale"]), 75.0, 200.0) / 100.0 : 1.0;
    long long cornerRad = haveFt ? (long long)std::llround(ft["radius"].num() * fScale) : classic ? 0 : (long long)std::llround((key == "aero" ? 8 : 12) * fScale);
    theme.add("cornerRadius", std::to_string(cornerRad));
    theme.add("dropShadows", haveFt ? (ft["shadow"].truthy() ? "yes" : "no") : classic ? "no" : "yes");
    theme.add("keepBorder", "yes");
    theme.add("maximizedDecoration", "titlebar");
    xml::Node& title = theme.add("titlebar");
    if (haveFt) {
        std::string layout = ft["buttons.layout"].str(), left = layout, right;
        size_t colon = layout.find(':');
        if (colon != std::string::npos) left = layout.substr(0, colon), right = layout.substr(colon + 1);
        auto names = [](const std::string& side) {
            std::string out;
            for (auto& b : split(side, ',')) {
                if (b.empty()) continue;
                std::string n = b == "minimize" ? "iconify" : b == "maximize" ? "max" : b;
                out += (out.empty() ? "" : ",") + n;
            }
            return out;
        };
        long long fontSize = std::max(8LL, (long long)std::llround(ft["titlebar"]["size"].num() * fScale));
        title.add("layout", names(left) + ":" + names(right));
        theme.add("font", {{"name", py::str(ft["titlebar"]["font"])}, {"size", std::to_string(fontSize)}});
    } else {
        title.add("layout", key == "nextstep" ? "icon:close" : key == "porcelain" ? "close:iconify,max" : "icon:iconify,max,close");
        theme.add("font", {{"name", "sans"}, {"size", std::to_string(std::max(8LL, (long long)std::llround(10 * fScale)))}});
    }
    theme.add("icon", py::str(s["iconTheme"]));
    tree.add("placement").add("policy", py::str(s["placement"]));
    xml::Node& focus = tree.add("focus");
    focus.add("followMouse", py::str(s["focusPolicy"]) != "ClickToFocus" ? "yes" : "no");
    focus.add("raiseOnFocus", s["clickRaise"].truthy() ? "yes" : "no");
    tree.add("snapping").add("range", {{"inner", py::str(s["borderSnap"])}, {"outer", py::str(s["borderSnap"])}});
    xml::Node& desktops = tree.add("desktops");
    desktops.add("number", py::str(s["desktops"]));
    desktops.add("popupTime", "500");
    xml::Node& keyboard = tree.add("keyboard");
    keyboard.add("default");
    keyboard.add("repeatRate", py::str(s["repeatRate"]));
    keyboard.add("repeatDelay", py::str(s["repeatDelay"]));

    auto layouts = split(py::str(s["layouts"]), ',');
    long long index = s.has("layoutIndex") ? pyInt(s["layoutIndex"]) : 0;
    std::vector<std::string> rotated = pySlice(layouts, index, false), headPart = pySlice(layouts, index, true);
    rotated.insert(rotated.end(), headPart.begin(), headPart.end());
    std::string xkbLayout;
    for (size_t i = 0; i < rotated.size(); i++) xkbLayout += (i ? "," : "") + rotated[i];
    // KDE's platform theme when it is installed (scripts/qt-theme.sh says why), else qt6ct
    std::string qtTheme = trim(run({"sh", g_root + "/scripts/qt-theme.sh"}));
    if (qtTheme.empty()) qtTheme = "qt6ct";
    std::vector<std::pair<std::string, std::string>> envs = {
        {"ZORIA_COMPOSITOR", "labwc"}, {"XDG_CURRENT_DESKTOP", "labwc"}, {"XDG_SESSION_DESKTOP", "labwc"}, {"XDG_SESSION_TYPE", "wayland"},
        {"QT_QPA_PLATFORMTHEME", qtTheme}, {"QT_QPA_PLATFORM", "wayland"}, {"MOZ_ENABLE_WAYLAND", "1"}, {"XKB_DEFAULT_LAYOUT", xkbLayout},
        {"XKB_DEFAULT_VARIANT", py::str(s["variants"])}, {"XKB_DEFAULT_OPTIONS", py::str(s["switchKey"])},
        {"XCURSOR_THEME", py::str(s["cursorTheme"])}, {"XCURSOR_SIZE", py::str(s["cursorSize"])},
        {"ZORIA_BASE_CONFIG_HOME", config()}, {"XDG_CONFIG_HOME", labwcProfile()}};
    if (s["locale"].truthy()) envs.push_back({"LANG", py::str(s["locale"])});
    std::string envText;
    for (auto& [k, v] : envs) {
        if (startsWith(k, "XKB_DEFAULT_") && v.empty()) continue;      // empty: labwc's own default
        if (v.find_first_of("\r\n") != std::string::npos) throw std::invalid_argument("Invalid environment setting");
        envText += k + "=" + v + "\n";
    }
    write(dir() + "/environment", envText);
    linkProfile();
    bindShared(keyboard, s);
    // labwc's own window list knows which window is on which workspace: grouped and correct for free
    keyboard.add("keybind", {{"key", "W-S-grave"}}).add("action", {{"name", "ShowMenu"}, {"menu", "client-list-combined-menu"}});
    xml::Node& mouse = tree.add("mouse");
    mouse.add("default");
    mouse.add("doubleClickTime", py::str(s["doubleClick"]));
    xml::Node& client = mouse.add("context", {{"name", "Client"}});   // the middle button: the window menu; focus it first, labwc
    for (auto& b : keys::buttons(py::str(s["ringButton"]))) {                                  // does not tell the shell which window is under the pointer
        auto parts = split(b.button, '+');
        std::string bname;
        for (size_t i = 0; i + 1 < parts.size(); i++) bname += modName(parts[i]) + "-";
        bname += parts.back();
        xml::Node& press = client.add("mousebind", {{"button", bname}, {"action", "Press"}});
        press.add("action", {{"name", "Focus"}});
        press.add("action", {{"name", "Execute"}, {"command", command(py::str(b.press[1]))}});
        client.add("mousebind", {{"button", bname}, {"action", "Release"}}).add("action", {{"name", "Execute"}, {"command", command(py::str(b.release[1]))}});
    }
    keys::Pointer ptr = keys::pointer(s, s.has("pointerAccel") && s["pointerAccel"].truthy() ? "adaptive" : "flat");
    if (s["mouseAccel"].str() == "flat" && s.has("pointerAccel") && s["pointerAccel"].truthy()) ptr.accel = "adaptive";      // an older file's own choice
    xml::Node& mice = tree.add("libinput").add("device", {{"category", "non-touch"}});
    mice.add("accelProfile", ptr.accel);
    mice.add("pointerSpeed", keys::decimal(ptr.speed));
    mice.add("naturalScroll", ptr.natural ? "yes" : "no");
    mice.add("scrollFactor", keys::decimal(ptr.scroll));
    xml::Node& rules = tree.add("windowRules");
    xml::Node& rule = rules.add("windowRule", {{"title", "*​"}, {"serverDecoration", "no"}});
    // CIRRUS panels are ordinary task windows, Alt-Tab and minimizing included; other presets keep utility panels
    rule.add("skipTaskbar", key == "aero" ? "no" : "yes");
    rule.add("skipWindowSwitcher", key == "aero" ? "no" : "yes");
    rule.add("action", {{"name", "AutoPlace"}});
    for (auto app : {"dragnet"}) rules.add("windowRule", {{"identifier", app}, {"serverDecoration", "no"}});
    if (haveFt && !ft["titlebar"]["height"].truthy())            // a preset without title bars (RIO, MIDNIGHT): the border only
        rules.add("windowRule", {{"identifier", "*"}}).add("action", {{"name", "SetDecorations"}, {"decorations", "border"}});
    xml::indent(tree);
    write(dir() + "/rc.xml", "<!-- Generated by ZORIA. Edit through ZORIA settings. -->\n" + xml::toString(tree) + "\n");

    xml::Node menuRoot;
    menuRoot.tag = "openbox_menu";
    xml::Node& rootMenu = menuRoot.add("menu", {{"id", "root-menu"}, {"label", "ZORIA"}});
    const Menu* menu = &DEFAULT_ROOT_MENU;
    for (auto& [k, m] : ROOT_MENUS) if (k == key) menu = &m;
    for (auto& [label, target] : *menu) {
        if (label.empty()) { rootMenu.add("separator"); continue; }
        if (target[0] == '@') { rootMenu.add("menu", {{"id", target.substr(1)}}); continue; }
        rootMenu.add("item", {{"label", label}}).add("action", {{"name", "Execute"}, {"command", target.find(':') != std::string::npos ? command(target) : target}});
    }
    xml::indent(menuRoot);
    write(dir() + "/menu.xml", "<?xml version=\"1.0\"?>\n" + xml::toString(menuRoot) + "\n");

    js::Value c = js::Value::object().set("bg", "#263e55").set("fg", "#f1f7fc").set("accent", "#78c9ff").set("fgDim", "#a3b0bc").set("line", "#738a9e");
    for (auto& [k, v] : s["colors"].o) c.set(k, v);
    auto cs = [&](const char* k) { return py::str(c[k]); };
    std::string active = key == "aero" ? "#b8d7ed" : key == "nextstep" ? "#000000" : cs("bg");
    std::string ink = key == "aero" ? "#132c40" : key == "nextstep" ? "#ffffff" : cs("fg");
    if (haveFt) active = ft["titlebar"]["bg"].str().substr(0, 7), ink = ft["titlebar"]["fg_active"].str().substr(0, 7);
    long long tbh = haveFt ? (long long)std::llround(ft["titlebar"]["height"].integer() * fScale) : 0;
    long long btnH = haveFt && tbh > 0 ? std::clamp(tbh - 4, (long long)std::llround(20 * fScale), (long long)std::llround(30 * fScale)) : (long long)std::llround(26 * fScale);
    long long btnW = btnH + (long long)std::llround(4 * fScale);
    long long pad = haveFt && tbh > 0 ? std::max(1LL, (long long)std::floor((tbh - btnH) / 2.0)) : (long long)std::llround(3 * fScale);
    long long borderW = haveFt ? std::max(1LL, (long long)std::llround(ft["border.width"].num() * fScale)) : (long long)std::llround((classic ? 4 : 2) * fScale);
    std::vector<std::pair<std::string, std::string>> props = {
        {"border.width", std::to_string(borderW)},
        {"window.titlebar.padding.height", std::to_string(pad)},
        {"window.active.border.color", haveFt ? ft["border.active"].str().substr(0, 7) : cs("line")},
        {"window.inactive.border.color", haveFt ? ft["border.inactive"].str().substr(0, 7) : cs("bg")},
        {"window.active.title.bg.color", active}, {"window.inactive.title.bg.color", haveFt ? ft["titlebar"]["bg"].str().substr(0, 7) : cs("bg")},
        {"window.active.label.text.color", ink}, {"window.inactive.label.text.color", cs("fgDim")},
        {"window.active.button.unpressed.image.color", ink}, {"window.inactive.button.unpressed.image.color", cs("fgDim")},
        {"window.button.width", std::to_string(btnW)}, {"window.button.height", std::to_string(btnH)}, {"window.button.spacing", "4"}, {"window.label.text.justify", "left"},
        {"window.active.shadow.size", classic ? "0" : "18"}, {"window.inactive.shadow.size", classic ? "0" : "10"},
        {"menu.items.bg.color", cs("bg")}, {"menu.items.text.color", cs("fg")}, {"menu.items.active.bg.color", cs("accent")},
        {"osd.bg.color", cs("bg")}, {"osd.label.text.color", cs("fg")}};
    if (key == "aero")
        props.insert(props.end(), {{"window.active.title.bg", "SplitVertical"}, {"window.active.title.bg.colorTo", "#537fa6"},
                                   {"window.active.title.bg.color.splitTo", "#dcecf7"}, {"window.active.title.bg.colorTo.splitTo", "#9dbfd8"}});
    std::string themerc = "# ZORIA native labwc decoration\n";
    for (size_t i = 0; i < props.size(); i++) themerc += (i ? "\n" : "") + props[i].first + ": " + props[i].second;
    write(dir() + "/themerc-override", themerc + "\n");

    // qt6ct is independent of Plasma; it also gives Qt the chosen icon theme
    std::string qt = labwcProfile() + "/qt6ct/qt6ct.conf";
    Ini ini = readIni(readFile(qt));
    iniSet(ini, "Appearance", "icon_theme", py::str(s["iconTheme"]));
    std::string selection = cs("accent"), onSelection = term::readable(cs("fg"), selection);
    std::vector<std::string> roles = {cs("fg"), cs("bg"), cs("line"), cs("bg"), cs("fgDim"), cs("line"), cs("fg"), cs("fg"), cs("fg"), cs("bg"), cs("bg"),
                                      "#000000", selection, onSelection, selection, selection, cs("bg"), cs("fg"), cs("bg"), cs("fg"), cs("fgDim"), selection};
    std::vector<std::string> disabled = roles;
    for (int i : {0, 6, 8, 19}) disabled[i] = cs("fgDim");
    auto line = [](const std::string& n, const std::vector<std::string>& values) {
        std::string out = n + "=";
        for (size_t i = 0; i < values.size(); i++) out += (i ? ", " : "") + ("#ff" + values[i].substr(values[i].size() >= 6 ? values[i].size() - 6 : 0));
        return out;
    };
    std::string palettePath = labwcProfile() + "/qt6ct/colors/zoria.conf";
    write(palettePath, "[ColorScheme]\n" + line("active_colors", roles) + "\n" + line("inactive_colors", roles) + "\n" + line("disabled_colors", disabled) + "\n");
    iniSet(ini, "Appearance", "color_scheme_path", palettePath);
    iniSet(ini, "Appearance", "custom_palette", "true");
    write(qt, writeIni(ini));
}

js::Value update(const js::Value& changes) {
    makeDirs(config() + "/zoria");
    int lock = open((config() + "/zoria/labwc.lock").c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (lock >= 0) flock(lock, LOCK_EX);
    js::Value s = load();
    for (auto& [k, v] : changes.o) s.set(k, v);
    bool idleOnly = !changes.o.empty();
    for (auto& [k, v] : changes.o) if (std::find(std::begin(IDLE), std::end(IDLE), k) == std::end(IDLE)) idleOnly = false;
    try {
        if (!idleOnly) render(s);
        write(stateFile(), py::dumpsIndent(s, 2) + "\n");
    } catch (...) {
        if (lock >= 0) close(lock);
        throw;
    }
    if (lock >= 0) close(lock);
    if (!idleOnly && env("ZORIA_COMPOSITOR") == "labwc" && !env("LABWC_PID").empty()) {
        int status = 0;
        run({"labwc", "--reconfigure"}, 15000, &status);
        if (status != 0) throw std::runtime_error("labwc --reconfigure failed");
    }
    return s;
}

// What follows the preset besides the frame, as on Hyprland and Wayfire: GTK, the lock screen, the prompts, Zed, the login
// screens. `palette`: the shell's colours when they are not the preset's.
static void followTheme(const std::string& name, const js::Value& paletteIn) {
    js::Value ft;
    if (!frameTokens(name, ft)) return;
    try {
        js::Value palette = tokens::cleanPalette(paletteIn);
        std::string prof = labwcProfile();
        look::applyLock(name, config(), g_root, palette);
        look::applyZsh(name, prof, palette);                   // the session's ZDOTDIR
        look::applyFishPrompt(name, prof, palette);            // fish reads the profile as its XDG_CONFIG_HOME
        look::applyBash(name, prof, palette);                  // bash takes it from PROMPT_COMMAND (labwc-session.sh)
        auto [key, sc] = look::resolve(name, "", palette);
        std::string css = look::gtkCss(tokens::publicName(key), sc);
        for (auto gtk : {"gtk-3.0", "gtk-4.0"}) {               // GTK reads the profile too; Qt has its palette from render()
            std::string path = prof + "/" + gtk + "/gtk.css";
            write(path, look::mergeBlock(readFile(path), css));
        }
        apps::zedApply(sc, prof, config());
        login::sync(name, "", palette);
        login::greeterSync(name, "", palette);
    } catch (const std::exception& e) {                       // a theme target failing must not undo the frame that was written
        fprintf(stderr, "note: %s\n", e.what());
    }
}

static std::string stamp() {
    char b[32];
    time_t t = time(nullptr);
    strftime(b, sizeof b, "%Y%m%d-%H%M%S", localtime(&t));
    return b;
}

static void copyTree(const fs::path& from, const fs::path& to) {
    std::error_code ec;
    fs::copy(from, to, fs::copy_options::recursive, ec);
    if (ec) throw std::runtime_error("cannot copy " + from.string() + ": " + ec.message());
}

static void install() {
    std::error_code ec;
    if (fs::exists(dir(), ec)) {
        std::string backup = fs::path(dir()).parent_path().string() + "/labwc.before-zoria-" + stamp();
        copyTree(dir(), backup);
        printf("Backup: %s\n", backup.c_str());
    }
    std::string qt = config() + "/qt6ct/qt6ct.conf";
    if (exists(qt)) fs::copy_file(qt, config() + "/qt6ct/qt6ct.conf.before-zoria-" + stamp(), ec);
    js::Value initial = js::Value::object();
    if (!exists(stateFile())) {                               // the settings KDE has now, as the starting point
        int status = 0;
        std::string out;
        {
            std::string old = env("ZORIA_COMPOSITOR");
            setenv("ZORIA_COMPOSITOR", "", 1);
            out = run({"sh", g_root + "/scripts/kde-input.sh", "get"}, 30000, &status);
            if (old.empty()) unsetenv("ZORIA_COMPOSITOR"); else setenv("ZORIA_COMPOSITOR", old.c_str(), 1);
        }
        if (status == 0) {
            js::Value d = defaults(), got;
            try { got = js::parse(out); } catch (const std::exception&) {}
            for (auto& [k, v] : got.o) {
                if (!d.has(k) || k == "colors" || k == "shortcuts" || k == "theme") continue;
                bool isInt = d[k].isNum() && !d[k].real;
                initial.set(k, isInt ? js::Value(pyInt(v)) : v);
            }
        }
    }
    update(initial);
    write(config() + "/xdg-desktop-portal/labwc-portals.conf",
          "[preferred]\ndefault=gtk\norg.freedesktop.impl.portal.ScreenCast=wlr\norg.freedesktop.impl.portal.Screenshot=wlr\norg.freedesktop.impl.portal.Secret=gnome-keyring\n");
    write(dir() + "/autostart", "#!/bin/sh\nexec " + shellJoin({"sh", g_root + "/scripts/labwc-session.sh"}) + "\n");
    write(dir() + "/shutdown", "#!/bin/sh\n[ ! -d /run/systemd/system ] || systemctl --user stop labwc-session.target\n");
    chmod((dir() + "/shutdown").c_str(), 0755);
    chmod((dir() + "/autostart").c_str(), 0755);
    printf("Installed: %s\n", dir().c_str());
}

// ------------------------------------------------------------------------------------------- runtime operations
static std::string runtimeState() {
    std::string base = env("XDG_STATE_HOME");
    if (base.empty()) base = env("HOME") + "/.local/state";
    makeDirs(base + "/zoria");
    return base + "/zoria";
}

// ---- what a screenshot is of -----------------------------------------------------------------------------------------
static volatile sig_atomic_t g_stopped = 0;

// a call to the running shell: this folder's, else the one that runs from elsewhere (a checkout beside the package)
static bool shellCall(const std::vector<std::string>& call, std::string& out) {
    int status = 1;
    std::vector<std::string> argv = {"qs", "-p", g_root, "ipc", "call"};
    argv.insert(argv.end(), call.begin(), call.end());
    out = trim(run(argv, 3000, &status));
    if (status == 0) return true;
    js::Value all = js::parse(run({"qs", "list", "--all", "-j"}, 3000));
    long long pid = 0;
    for (auto& one : all.a) if (one["shell_id"].str() == "zoria") pid = one["pid"].integer();
    if (pid <= 0) return false;
    argv = {"qs", "ipc", "--pid", std::to_string(pid), "call"};
    argv.insert(argv.end(), call.begin(), call.end());
    out = trim(run(argv, 3000, &status));
    return status == 0;
}

// Pointed at on the desktop (services/ShotPick.qml): grim's arguments for it. 0 picked, 1 left without a choice, 2 no
// shell to ask. The answer is a file of our token's name in $XDG_RUNTIME_DIR, written once the picker is gone.
static int pickOnDesktop(const std::string& mode, const std::string& who, std::vector<std::string>& grim) {
    std::string runtime = env("XDG_RUNTIME_DIR");
    if (runtime.empty()) return 2;
    unsigned char raw[12];
    int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    bool random = fd >= 0 && read(fd, raw, sizeof raw) == (ssize_t)sizeof raw;
    if (fd >= 0) close(fd);
    if (!random) return 2;
    std::string token;
    for (unsigned char c : raw) { token += "0123456789abcdef"[c >> 4]; token += "0123456789abcdef"[c & 15]; }
    std::string name = who;                                       // an argument of qs: never empty, never an option
    name.erase(0, name.find_first_not_of("- ") == std::string::npos ? name.size() : name.find_first_not_of("- "));

    signal(SIGTERM, [](int) { g_stopped = 1; });
    signal(SIGINT, [](int) { g_stopped = 1; });
    std::string said;
    if (!shellCall({"screenshot", "pick", token, mode, name.empty() ? " " : name}, said)) return 2;
    if (!startsWith(said, "ok ")) return startsWith(said, "busy") ? 1 : 2;
    std::string shell = "/proc/" + trim(said.substr(3)), file = runtime + "/zoria-shot-" + token, answer;
    for (int i = 0; !g_stopped && i < 15000; i++) {                // ten minutes
        if (readFile(file, answer)) break;
        if (i % 25 == 24 && !exists(shell)) return 1;
        usleep(40000);
    }
    unlink(file.c_str());
    answer = startsWith(answer, token + " ") ? trim(answer.substr(token.size())) : "";
    if (answer.empty()) { shellCall({"screenshot", "dropPick", token}, said); return 1; }
    size_t gap = answer.find(' ');
    if (gap == std::string::npos) return 1;                       // "cancel"
    std::string kind = answer.substr(0, gap), what = answer.substr(gap + 1);
    if (kind == "screen") grim = {"-o", what};
    else if (kind == "area" || kind == "window") grim = {"-g", what};
    else return 1;
    return 0;
}

static bool isPng(const std::string& file) {
    std::string raw;
    return readFile(file, raw) && raw.size() > 24 && raw.compare(0, 8, "\x89PNG\r\n\x1a\n", 8) == 0;
}

// An app asked the system for a screenshot (tools/apps/portal.cpp): FILE is written, or nothing is. "pick" asks what;
// "full" takes it all (the portal has your permission for it). 0 taken, 1 refused, 2 it could not be taken.
static int screenshotFor(const std::vector<std::string>& args) {
    if (args.size() < 2) throw std::invalid_argument("screenshot-for FILE pick|full [WHO]");
    std::vector<std::string> cmd = {"grim"}, what;
    if (args[1] == "pick") {
        int got = pickOnDesktop("area", args.size() > 2 ? args[2] : "", what);
        if (got == 1) return 1;
        if (got == 2) {
            int status = 0;
            std::string geometry = trim(run({"slurp"}, 600000, &status));
            if (status != 0 || geometry.empty()) return 1;
            what = {"-g", geometry};
        }
    } else if (args[1] != "full") throw std::invalid_argument("screenshot-for FILE pick|full [WHO]");
    if (g_stopped) return 1;
    cmd.insert(cmd.end(), what.begin(), what.end());
    cmd.push_back(args[0]);
    umask(077);
    int status = 0;
    run(cmd, 60000, &status);
    if (status == 0 && isPng(args[0])) return 0;
    unlink(args[0].c_str());
    return 2;
}

static int runtime(const std::string& action, const std::vector<std::string>& args) {
    std::string state = runtimeState();
    if (action == "wallpaper") {
        std::string file = state + "/wallpaper.txt";
        if (!args.empty() && args[0] == "set") {
            if (args.size() < 2) throw std::invalid_argument("usage: wallpaper set FILE");
            std::string p = args[1];
            if (startsWith(p, "~")) p = env("HOME") + p.substr(1);
            std::error_code ec;
            fs::path path = fs::canonical(p, ec);
            if (ec) throw std::runtime_error("No such file or directory: '" + args[1] + "'");
            if (!fs::is_regular_file(path, ec)) throw std::invalid_argument("Wallpaper is not a file");
            write(file, path.string());
        }
        printf("%s\n", readFile(file).c_str());
        return 0;
    }
    if (action == "keyboard") {
        js::Value s = load();
        auto layouts = split(py::str(s["layouts"]), ',');
        long long n = (long long)layouts.size(), idx = s.has("layoutIndex") ? pyInt(s["layoutIndex"]) : 0;
        idx = ((idx % n) + n) % n;
        if (!args.empty() && args[0] == "next") {
            idx = (idx + 1) % n;
            update(js::Value::object().set("layoutIndex", idx));
        }
        printf("IDX %lld\nLAYOUTS", idx);
        for (auto& l : layouts) printf(" %s", l.c_str());
        printf("\n");
        return 0;
    }
    if (action == "night") {
        std::string pidfile = state + "/gammastep.pid";
        long long pid = 0;
        std::string text;
        if (readFile(pidfile, text)) pid = strtoll(trim(text).c_str(), nullptr, 10);
        std::string comm;
        bool alive = pid > 0 && readFile("/proc/" + std::to_string(pid) + "/comm", comm) && trim(comm) == "gammastep";
        std::string what = args.empty() ? "night" : args[0];
        if (what == "night") { printf("%s\n", alive ? "true" : "false"); return 0; }
        if (alive) kill(pid_t(pid), SIGTERM);
        unlink(pidfile.c_str());
        if (what == "night-on") {
            long long kelvin = args.size() > 1 ? strtoll(args[1].c_str(), nullptr, 10) : 4000;
            if (kelvin < 1000 || kelvin > 10000) throw std::invalid_argument("Invalid temperature");
            std::string k = std::to_string(kelvin);
            int child = spawn({"gammastep", "-l", "0:0", "-t", k + ":" + k, "-m", "wayland"}, true);
            if (child > 0) write(pidfile, std::to_string(child));
        }
        return 0;
    }
    if (action == "screenshot") {
        std::string mode = args.empty() ? "region" : args[0];
        std::string folder = args.size() > 1 && !args[1].empty() ? args[1] : env("HOME") + "/Pictures/Screenshots";
        if (startsWith(folder, "~/")) folder = env("HOME") + folder.substr(1);
        else if (folder == "~") folder = env("HOME");
        else if (!startsWith(folder, "/")) folder = env("HOME") + "/" + folder;
        long long delayMs = args.size() > 2 ? strtoll(args[2].c_str(), nullptr, 10) : 0;
        if (delayMs > 0 && delayMs <= 60000) usleep((useconds_t)(delayMs * 1000));

        bool clipOnly = endsWith(mode, "clip");
        std::string cacheDir = env("XDG_CACHE_HOME", env("HOME") + "/.cache") + "/zoria";
        makeDirs(cacheDir);
        if (!clipOnly && !makeDirs(folder)) {
            run({"notify-send", "-a", "Screenshot", "Screenshot failed", "Cannot create folder: " + folder}, 5000);
            return 1;
        }

        // Select region BEFORE creating any file or touching the clipboard so cancel leaves zero trace
        std::vector<std::string> cmd = {"grim"};
        if (startsWith(mode, "region")) {
            std::vector<std::string> what;
            int got = pickOnDesktop("area", "", what);
            if (got == 1) return 0;
            if (got == 2) {                                        // no shell to ask (or one from before the picker)
                int status = 0;
                std::string geometry = trim(run({"slurp"}, 600000, &status));
                if (status != 0 || geometry.empty()) return 0;
                what = {"-g", geometry};
            }
            cmd.insert(cmd.end(), what.begin(), what.end());
        }

        char name[96];
        time_t t = time(nullptr);
        struct tm tmv{};
        localtime_r(&t, &tmv);
        if (clipOnly) {
            char ts[48];
            strftime(ts, sizeof ts, "%Y%m%d-%H%M%S", &tmv);
            snprintf(name, sizeof name, "shot-%s-%d.png", ts, (int)getpid());
        } else {
            strftime(name, sizeof name, "Screenshot-%Y%m%d-%H%M%S.png", &tmv);
        }
        std::string target = (clipOnly ? cacheDir : folder) + "/" + name;
        std::string tmpTarget = cacheDir + "/.tmp-" + std::to_string((int)getpid()) + "-" + name;

        cmd.push_back(tmpTarget);
        int status = 0;
        run(cmd, 60000, &status);
        std::string raw;
        bool validPng = (status == 0) && readFile(tmpTarget, raw) && raw.size() > 24
            && raw.compare(0, 8, "\x89PNG\r\n\x1a\n", 8) == 0;
        if (!validPng) {
            std::error_code ec;
            fs::remove(tmpTarget, ec);
            run({"notify-send", "-a", "Screenshot", "Screenshot failed", "Could not capture PNG to " + target}, 5000);
            return 1;
        }

        std::error_code ec;
        fs::rename(tmpTarget, target, ec);
        if (ec) {
            ec.clear();
            fs::copy_file(tmpTarget, target, fs::copy_options::overwrite_existing, ec);
            std::error_code rmEc;
            fs::remove(tmpTarget, rmEc);
        }
        std::string verifyRaw;
        if (ec || !readFile(target, verifyRaw) || verifyRaw.size() <= 24 || verifyRaw.compare(0, 8, "\x89PNG\r\n\x1a\n", 8) != 0) {
            fs::remove(target, ec);
            run({"notify-send", "-a", "Screenshot", "Screenshot failed", "Failed to save screenshot to " + target}, 5000);
            return 1;
        }

        if (clipOnly) {
            int st = system((shellJoin({"wl-copy", "--type", "image/png"}) + " < " + shellQuote(target)).c_str());
            if (st != 0) {
                run({"notify-send", "-a", "Screenshot", "Screenshot failed", "Could not copy image to clipboard"}, 5000);
                return 1;
            }
            // Prune stale cached region-clip shots beyond the 120 most recent
            system(("find " + shellQuote(cacheDir) + " -maxdepth 1 -type f -name 'shot-*.png' -printf '%T@ %p\\n' 2>/dev/null "
                    "| sort -rn | awk 'NR > 120 { sub(/^[^ ]+ /, \"\"); print }' "
                    "| while IFS= read -r stale; do [ -n \"$stale\" ] && rm -f -- \"$stale\"; done").c_str());
        }
        run({"notify-send", "-a", "Screenshot", "-i", target,
             clipOnly ? "Screenshot copied" : "Screenshot saved",
             clipOnly ? (mode + " → clipboard") : target}, 5000);
        return 0;
    }
    throw std::invalid_argument("Unknown action");
}

int main(const std::vector<std::string>& args) {
    try {
        std::string action = args.empty() ? "" : args[0];
        std::vector<std::string> rest(args.begin() + (args.empty() ? 0 : 1), args.end());
        if (action == "wallpaper" || action == "keyboard" || action == "night" || action == "screenshot") return runtime(action, rest);
        if (action == "screenshot-for") return screenshotFor(rest);
        if (action == "get") {
            js::Value s = load(), out = js::Value::object();
            s.set("iconMonochrome", icons::monochrome(py::str(s["iconTheme"])) ? "true" : "false");
            for (auto& [k, v] : s.o) {
                if (v.isObj() || v.isArr()) continue;
                out.set(k, v.isBool() ? (v.b ? "true" : "false") : py::str(v));
            }
            printf("%s\n", py::dumps(out).c_str());
            return 0;
        }
        if (action == "set" && rest.size() == 2) {
            const std::string &key = rest[0], &value = rest[1];
            js::Value d = defaults();
            if (!d.has(key) || key == "colors" || key == "shortcuts" || key == "theme") throw std::invalid_argument("Unknown setting");
            js::Value v;
            if (d[key].isBool()) v = lower(value) == "true";
            else if (d[key].isNum()) {
                long long n = pyInt(value);
                if (key == "pointerSpeed" ? (n < -100 || n > 100) : (n < 0 || n > 10000)) throw std::invalid_argument("Out of range");
                if (key == "desktops" && (n < 1 || n > 20)) throw std::invalid_argument("Workspace count out of range");
                v = n;
            } else v = value;
            update(js::Value::object().set(key, v));
            return 0;
        }
        if (action == "theme" && !rest.empty()) {             // theme NAME COLORS [PALETTE]: PALETTE only when not the preset's
            update(js::Value::object().set("theme", rest[0]).set("colors", rest.size() > 1 ? js::parse(rest[1]) : js::Value()));
            followTheme(rest[0], rest.size() > 2 && !rest[2].empty() ? js::parse(rest[2]) : js::Value());
            return 0;
        }
        if (action == "shortcuts" && !rest.empty()) { update(js::Value::object().set("shortcuts", js::parse(rest[0]))); return 0; }
        if (action == "install") { install(); return 0; }
        if (action == "generate") { update(js::Value::object()); return 0; }
    } catch (const std::exception& e) {
        fprintf(stderr, "zoria-helper labwc: %s\n", e.what());
        return 1;
    }
    fprintf(stderr, "usage: zoria-helper labwc generate|get|set KEY VALUE|theme NAME COLORS [PALETTE]|shortcuts JSON|install"
                    "|wallpaper|keyboard|night|screenshot …\n");
    return 2;
}

}  // namespace labwc

// ------------------------------------------------------------------------------------------- tests (testhooks.hpp)
namespace {
testhooks::Add bh1("labwc.follow_theme", [](const js::Value& a) { labwc::followTheme(testhooks::S(a[0]), a[1]); return js::Value(); });
}  // namespace
