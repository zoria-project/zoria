// wayfire.cpp — Wayfire adapter: tokens -> a marked block inside wayfire.ini (ZORIA's own file for its session, or the
// user's for the stock one: lines outside the block are never touched, P6), and zoria-deco's look file.
#include "wayfire.hpp"

#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <regex>
#include <set>
#include "../testhooks.hpp"

using namespace helper;

namespace wayfire {

static const std::map<std::string, std::string> MODS = {{"Meta", "<super>"}, {"Shift", "<shift>"}, {"Ctrl", "<ctrl>"}, {"Alt", "<alt>"}};
static const std::map<std::string, std::string> KEYS = {{"Return", "KEY_ENTER"}, {"Space", "KEY_SPACE"}, {"comma", "KEY_COMMA"}, {"slash", "KEY_SLASH"},
    {"Print", "KEY_SYSRQ"}, {"Left", "KEY_LEFT"}, {"Right", "KEY_RIGHT"}, {"Up", "KEY_UP"}, {"Down", "KEY_DOWN"}, {"Tab", "KEY_TAB"}, {"Escape", "KEY_ESC"},
    {"XF86AudioRaiseVolume", "KEY_VOLUMEUP"}, {"XF86AudioLowerVolume", "KEY_VOLUMEDOWN"}, {"XF86AudioMute", "KEY_MUTE"}, {"XF86AudioMicMute", "KEY_MICMUTE"},
    {"XF86MonBrightnessUp", "KEY_BRIGHTNESSUP"}, {"XF86MonBrightnessDown", "KEY_BRIGHTNESSDOWN"}, {"XF86AudioPlay", "KEY_PLAYPAUSE"},
    {"XF86AudioPause", "KEY_PAUSECD"}, {"XF86AudioNext", "KEY_NEXTSONG"}, {"XF86AudioPrev", "KEY_PREVIOUSSONG"}};
static const std::vector<std::string> PLUGINS = {"autostart", "command", "decoration", "place", "animate", "blur", "wm-actions", "vswitch", "window-rules",
    "move", "resize", "grid", "switcher", "scale", "expo", "foreign-toplevel", "ext-toplevel", "session-lock", "idle", "ipc", "ipc-rules", "wsets", "shortcuts-inhibit", "xdg-activation", "security-context-v1"};
// What a program in a sandbox (Flatpak's, which says so to the compositor) is not even told of: pictures of the screen, the
// list of windows, the clipboard behind its back, typing and pointing for you, surfaces over everything, the lock, the
// screens' settings. Pasting is wl_data_device and stays; a call shares the screen through the portal, which asks. The
// plugin's own list lacks the newer names of the same things.
static const std::vector<std::string> NOT_FOR_SANDBOXES = {
    "zwlr_screencopy_manager_v1", "ext_image_copy_capture_manager_v1", "ext_output_image_capture_source_manager_v1",
    "ext_foreign_toplevel_image_capture_source_manager_v1", "zwlr_export_dmabuf_manager_v1", "zwlr_foreign_toplevel_manager_v1", "ext_foreign_toplevel_list_v1",
    "zwlr_data_control_manager_v1", "ext_data_control_manager_v1", "zwp_virtual_keyboard_manager_v1", "zwlr_virtual_pointer_manager_v1",
    "zwp_input_method_manager_v2", "zwp_keyboard_shortcuts_inhibit_manager_v1", "zwlr_layer_shell_v1", "ext_session_lock_manager_v1",
    "zwlr_output_manager_v1", "zwlr_output_power_manager_v1", "zwlr_gamma_control_manager_v1", "wp_security_context_manager_v1"};
static const std::vector<std::string> OPTIONAL = {"winshadows", "focus-change", "workspace-names"};
// whole surfaces: only those the size of their glass; a full-screen window with glass in it puts a GlassUnder
// (components/GlassUnder.qml, "zoria-glass") under that glass instead
static const std::vector<std::string> BLUR_NAMESPACES = {"dock", "zoria-glass", "zoria-notifications", "zoria-osd", "zoria-sidebar"};
static const std::vector<std::string> OWN_FRAMES = {"dragnet"};
const char* BEGIN = "# >>> zoria";
const char* END = "# <<< zoria";

static std::string joinStr(const std::vector<std::string>& v, const std::string& sep) {
    std::string out;
    for (size_t i = 0; i < v.size(); i++) out += (i ? sep : "") + v[i];
    return out;
}
static bool contains(const std::vector<std::string>& v, const std::string& x) { return std::find(v.begin(), v.end(), x) != v.end(); }
static std::string upper(std::string s) { for (auto& c : s) c = char(toupper((unsigned char)c)); return s; }
static int hex2(const std::string& s, size_t i) { return int(strtol(s.substr(i, 2).c_str(), nullptr, 16)); }

std::string color(const std::string& c) {
    auto [rgb, a] = tokens::rgba(c);
    return py::fixed(hex2(rgb, 0) / 255.0, 4) + " " + py::fixed(hex2(rgb, 2) / 255.0, 4) + " " + py::fixed(hex2(rgb, 4) / 255.0, 4) + " " +
           py::fixed(hex2(a, 0) / 255.0, 4);
}

static double lum(const std::string& c) {
    std::string rgb = tokens::rgba(c).first;
    double ch[3];
    for (int i = 0; i < 3; i++) {
        double v = hex2(rgb, size_t(i) * 2) / 255.0;
        ch[i] = v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    }
    return 0.2126 * ch[0] + 0.7152 * ch[1] + 0.0722 * ch[2];
}

static double contrast(const std::string& a, const std::string& b) {
    double x = lum(a), y = lum(b);
    double hi = std::max(x, y), lo = std::min(x, y);
    return (hi + 0.05) / (lo + 0.05);
}

static std::string mixA(const std::string& a, const std::string& b, double k) {
    auto [ca, aa] = tokens::rgba(a);
    std::string cb = tokens::rgba(b).first, out = "#";
    for (size_t i : {0, 2, 4}) { char buf[8]; snprintf(buf, sizeof buf, "%02llX", py::round(hex2(ca, i) * (1 - k) + hex2(cb, i) * k)); out += buf; }
    return out + aa;
}

TitleColours titleColours(const js::Value& t) {
    const js::Value& tb = t["titlebar"];
    std::string active = t["wayfire.frame"].str() == "title" ? tb["bg"].str() : t["border.active"].str();
    std::string inactive = t["border.inactive"].str();
    std::string text;
    double bestA = -1;
    bool bestB = false;
    for (auto& c : {tb["fg"].str(), tb["bg"].str(), std::string("#000000"), std::string("#FFFFFF")}) {
        double a = std::min(contrast(c, active), 4.5);
        bool b = c == tb["fg"].str();
        if (text.empty() || a > bestA || (a == bestA && b && !bestB)) { text = c; bestA = a; bestB = b; }
    }
    for (double k : {0.5, 0.75, 1.0}) {
        if (contrast(text, inactive) >= 3) break;
        inactive = mixA(t["border.inactive"].str(), active, k);
    }
    return {active, inactive, text};
}

static const js::Value& orObj(const js::Value& v) { static const js::Value empty = js::Value::object(); return v.isObj() ? v : empty; }
static js::Value get(const js::Value& o, const std::string& k, const js::Value& def) { return o.has(k) ? o[k] : def; }

std::string decoConf(const js::Value& t) {
    js::Value tb = t["titlebar"];
    // a see-through title bar shows the frame under it: where the frame is the accent it has a ground of its own (LICHEN, RAKU)
    if (t["wayfire.titlebg"].truthy()) tb.set("bg", t["wayfire.titlebg"]);
    js::Value conf = js::Value::object();
    conf.set("title_height", tb["height"]).set("title_font", tb["font"]).set("title_size", tb["size"]).set("title_align", get(tb, "align", js::Value("left")))
        .set("title_bg_active", tb["bg"]).set("title_bg_inactive", get(tb, "bg_inactive", tb["bg"]))
        .set("title_fg_active", get(tb, "fg_active", tb["fg"])).set("radius", get(t, "radius", js::Value(0))).set("dim_inactive", get(t, "focus.dim", js::Value(0)));
    std::string fg = tb["fg"].str(), fgActive = get(tb, "fg_active", tb["fg"]).str();
    conf.set("title_fg_inactive", fg != fgActive ? js::Value(fg) : js::Value(mixA(fg, tb["bg"].str().substr(0, 7), 0.4)));
    long long width = (long long)t["border.width"].num();
    const js::Value& inner = orObj(t["border.inner"]);
    std::string style = t["border.style"].str();
    js::Value on = t["border.active"], off = t["border.inactive"];
    if (style == "double" && t["border.inner"].truthy()) {
        long long line = inner.has("width") ? (long long)inner["width"].num() : 1;
        long long band = std::max(1LL, width - 2 * line);
        if (upper(inner["active"].str()).substr(0, 7) == upper(tb["bg"].str()).substr(0, 7))
            conf.set("outline_width", line).set("outline_active", on).set("outline_inactive", off).set("band_width", band)
                .set("band_active", inner["active"]).set("band_inactive", inner["inactive"]).set("inner_width", line).set("inner_active", on).set("inner_inactive", off);
        else
            conf.set("outline_width", line).set("outline_active", inner["active"]).set("outline_inactive", inner["inactive"]).set("band_width", band)
                .set("band_active", on).set("band_inactive", off).set("inner_width", line).set("inner_active", inner["active"]).set("inner_inactive", inner["inactive"]);
    } else if (style == "bevel") {
        conf.set("border_style", "bevel").set("outline_width", 1).set("outline_active", on).set("outline_inactive", off).set("band_width", std::max(2LL, width))
            .set("band_active", tb["bg"]).set("band_inactive", get(tb, "bg_inactive", tb["bg"]))
            .set("bevel_light", get(inner, "active", js::Value("#FFFFFF"))).set("bevel_dark", mixA(tb["bg"].str().substr(0, 7), "#000000", 0.5));
    } else conf.set("band_width", width).set("band_active", on).set("band_inactive", off);
    if (t["border.gradient"].truthy()) conf.set("band_active", t["border.gradient"][0]).set("band2_active", t["border.gradient"][1]);
    std::string layout = t["buttons.layout"].str();
    auto colon = layout.rfind(':');
    std::string left = colon == std::string::npos ? "" : layout.substr(0, colon), right = colon == std::string::npos ? layout : layout.substr(colon + 1);
    std::vector<std::string> lb;
    for (auto& b : split(left, ',')) if (b == "close" || b == "maximize" || b == "minimize") lb.push_back(b);
    conf.set("buttons_left", joinStr(lb, ",")).set("buttons_right", right).set("button_style", "flat");
    const js::Value& colours = orObj(t["buttons.colors"]);
    for (auto [key, name] : {std::pair<const char*, const char*>{"bg", "button_bg"}, {"fg", "button_fg"}, {"close_bg", "button_close_bg"}, {"close_fg", "button_close_fg"}})
        if (colours[key].truthy()) conf.set(name, colours[key]);
    conf.set("ignore_app_ids", joinStr(OWN_FRAMES, ","));
    const js::Value& sh = t["shadow"];
    if (sh.truthy() && sh["size"].truthy() && !orObj(t["deco"])["shadow_dx"].truthy())
        conf.set("shadow_blur", std::min(28LL, (long long)sh["size"].num())).set("shadow_soft_dy", (long long)get(sh, "dy", js::Value(0)).num())
            .set("shadow_soft_color", sh["color"]);
    for (auto& [k, v] : orObj(t["deco"]).o) conf.set(k, v);
    std::string out = "# Generated by ZORIA from the active preset (zoria-helper: the Wayfire frames).\n";
    for (auto& [k, v] : conf.o) out += k + " = " + py::str(v) + "\n";
    return out;
}

std::string decoPlugin(const std::string& home) {
    const char* named = getenv("ZORIA_DECO_SO");                // tests name the one they built; empty means none
    if (named) { struct stat st; return *named && stat(named, &st) == 0 && S_ISREG(st.st_mode) ? named : ""; }
    std::string version = trim(run({"pkg-config", "--modversion", "wayfire"}, 5000));
    std::string data = !home.empty() ? home : env("XDG_DATA_HOME", env("HOME") + "/.local/share");
    for (auto& folder : {data + "/zoria/wayfire-plugins", std::string("/usr/lib/zoria")}) {
        std::string so = folder + "/zoria-deco.so", stamp = folder + "/zoria-deco.version";
        struct stat st;
        if (stat(so.c_str(), &st) == 0 && S_ISREG(st.st_mode) && (version.empty() || !exists(stamp) || trim(readFile(stamp)) == version)) return so;
    }
    return "";
}

std::string activator(const std::string& key) {
    auto parts = split(key, '+');
    std::string k = parts.back(), out;
    parts.pop_back();
    for (auto& m : parts) out += MODS.at(m) + " ";
    auto it = KEYS.find(k);
    return out + (it != KEYS.end() ? it->second : "KEY_" + upper(k));
}

std::pair<long long, long long> workspaceGrid(long long n) {
    n = std::max(1LL, n);
    long long root = py::round(std::sqrt(double(n)));
    return root * root == n && n > 1 ? std::make_pair(root, root) : std::make_pair(n, 1LL);
}

static const std::vector<std::pair<const char*, const char*>> KB_NAMES = {{"layout", "xkb_layout"}, {"variant", "xkb_variant"}, {"options", "xkb_options"},
    {"repeat_rate", "kb_repeat_rate"}, {"repeat_delay", "kb_repeat_delay"}, {"numlock", "kb_numlock_default_state"}};

// Super and an arrow, nothing else held
static bool plainSuper(const std::string& key) {
    return key == "Meta+Left" || key == "Meta+Right" || key == "Meta+Up" || key == "Meta+Down";
}

Result render(const js::Value& t, const js::Value& shortcuts, const std::string& root, const Options& opt) {
    Result r;
    auto& log = r.log;
    std::vector<std::string> plugins = PLUGINS;
    for (auto& p : opt.extraPlugins) if (contains(OPTIONAL, p)) plugins.push_back(p);
    for (auto& p : t["wf.plugins"].a) if (p.str() == "wobbly" || p.str() == "follow-focus") plugins.push_back(p.str());
    if (!opt.deco.empty()) *std::find(plugins.begin(), plugins.end(), "decoration") = opt.deco;
    bool shadows = contains(plugins, "winshadows"), focus = contains(plugins, "focus-change");
    bool tiled = t["win.default"].str() == "tiled";
    if (tiled && opt.tiledPlugin) plugins.push_back("simple-tile");
    // touchpad gestures (ROADMAP 30): a swipe sideways drags the desktops along (vswipe); up, down and a pinch are
    // activators of scale, show desktop and expo below
    const keys::Gestures gest = keys::gestures(orObj(t["input.user"]));
    const std::string gf = std::to_string(gest.fingers);
    if (gest.on) plugins.push_back("vswipe");
    auto table = keys::merged(shortcuts);
    std::vector<std::string> close;
    for (auto& [k, a] : table) if (a[0].str() == "wm" && a[1].str() == "close") close.push_back(activator(k));
    long long places = std::max(1LL, (long long)(t.has("places") ? t["places"].num() : 4));
    long long gw, gh;
    if (t["grid"].truthy()) { gw = t["grid"][0].integer(); gh = t["grid"][1].integer(); }
    else std::tie(gw, gh) = workspaceGrid(places);
    std::vector<std::string> L = {std::string(BEGIN) + " (generated; edit through ZORIA settings)"};
    L.insert(L.end(), {"[core]", "plugins = " + joinStr(plugins, " "), "preferred_decoration_mode = server", "vwidth = " + std::to_string(gw),
                       "vheight = " + std::to_string(gh), "close_top_view = " + (close.empty() ? std::string("<super> KEY_Q") : joinStr(close, " | "))});
    const js::Value& tb = t["titlebar"];
    if (opt.autostart) L.insert(L.end(), {"[autostart]", "zoria = env ZORIA_REAL_SESSION=1 sh " + root + "/scripts/session.sh wayfire"});
    TitleColours tc = titleColours(t);
    std::vector<std::string> order;
    for (auto& n : split(split(t["buttons.layout"].str(), ':').back(), ',')) if (n == "minimize" || n == "maximize" || n == "close") order.push_back(n);
    std::vector<std::string> ignore = {"title contains \"​\""};
    for (auto& a : OWN_FRAMES) ignore.push_back("app_id is \"" + a + "\"");
    L.insert(L.end(), {"[decoration]", "border_size = " + py::str(t["border.width"]), "title_height = " + py::str(tb["height"]),
                       "active_color = " + color(tc.active), "inactive_color = " + color(tc.inactive),
                       "font = " + py::str(tb["font"]) + " " + py::str(tb["size"]), "font_color = " + color(tc.text),
                       "button_order = " + joinStr(order, " "), "ignore_views = " + joinStr(ignore, " | ")});
    if (!opt.deco.empty()) log.push_back("frames by zoria-deco (" + opt.deco + ")");
    else if (t["wayfire.frame"].str() == "title") log.push_back("stock decoration has one colour: the frame takes the title bar tint (gradient and glass need zoria-deco)");
    else if (upper(tb["bg"].str()).substr(0, 7) != upper(t["border.active"].str()).substr(0, 7))
        log.push_back("titlebar colour is the frame colour on stock decoration; separate title bg needs zoria-deco");
    if (t["border.gradient"].truthy()) log.push_back("border gradient needs zoria-deco; the frame takes " + t["border.gradient"][0].str());
    if (t["radius.power"].truthy()) log.push_back("radius.power (squircle) is not available on Wayfire; plain rounded corners");
    std::string style = t["border.style"].str();
    if (style != "single") log.push_back("border.style=" + style + " needs zoria-deco; wrote single");
    if ((style == "bevel" || style == "double") && t["border.inner"].truthy()) log.push_back("bevel / double border needs zoria-deco; the stock frame is one colour");
    auto names = split(split(t["buttons.layout"].str(), ':').back(), ',');
    if (names.size() > 1 && startsWith(t["buttons.layout"].str(), "icon:") && t["win.default"].str() == "floating" && t["wayfire.frame"].str() == "title" && names[0] == "close")
        log.push_back("buttons of the original sit left and right; stock decoration puts them in one block");
    if (t["radius"].truthy()) log.push_back("radius=" + py::str(t["radius"]) + " needs a rounded-corners plugin; frames stay square");
    const js::Value& cur = t["cursor"];
    keys::Pointer ptr = keys::pointer(orObj(t["input.user"]), t.has("input.accel") ? py::str(t["input.accel"]) : "flat");
    L.insert(L.end(), {"[input]", "mouse_accel_profile = " + ptr.accel, "mouse_cursor_speed = " + keys::decimal(ptr.speed),
                       "mouse_scroll_speed = " + keys::decimal(ptr.scroll), std::string("mouse_natural_scroll = ") + (ptr.natural ? "true" : "false")});
    for (auto& [k, v] : keys::keyboard(orObj(t["input.user"]))) {
        std::string name = k;
        for (auto& [a, b] : KB_NAMES) if (k == a) name = b;
        L.push_back(name + " = " + (v.isBool() ? (v.b ? "true" : "false") : py::str(v)));
    }
    if (cur.truthy()) L.insert(L.end(), {"cursor_theme = " + py::str(cur["theme"]), "cursor_size = " + py::str(cur["size"])});
    std::string placement = t["win.placement"].str();
    L.insert(L.end(), {"[place]", "mode = " + (placement == "smart" ? std::string("cascade") : placement)});
    const js::Value& a = t["anim"];
    L.push_back("[animate]");
    if (a["style"].str() == "none" || !a["ms"].truthy()) L.insert(L.end(), {"open_animation = none", "close_animation = none", "minimize_animation = none"});
    else if (a["ms"].num() > 100) {
        std::string ms = std::to_string(std::max(160LL, std::min(220LL, (long long)a["ms"].num())));
        L.insert(L.end(), {"open_animation = zoom", "close_animation = zoom", "minimize_animation = squeezimize", "duration = " + ms + "ms circle",
                           "zoom_duration = " + ms + "ms circle", "fade_duration = " + ms + "ms circle", "squeezimize_duration = " + ms + "ms circle"});
    } else {
        std::string ms = std::to_string((long long)a["ms"].num());
        L.insert(L.end(), {"open_animation = fade", "close_animation = fade", "minimize_animation = zoom", "duration = " + ms + "ms linear",
                           "fade_duration = " + ms + "ms linear", "zoom_duration = " + ms + "ms linear"});
    }
    L.insert(L.end(), {"[grid]", "type = crossfade", "duration = 200ms circle"});
    // Windows that stack are moved by the grid plugin: to the left or the right half, up to the whole screen, down to
    // where they were. (Tiled windows keep their place in the layout: simple-tile moves them with the pointer only.)
    // Plain Super+Arrows do the same there (the user, 2026-12-10: as the common desktops do); the focus keeps
    // Super+Alt+Arrows. Where windows tile, Super+Arrows stay the focus.
    if (!(tiled && opt.tiledPlugin)) {
        static const std::map<std::string, std::string> SLOT = {{"left", "slot_l"}, {"right", "slot_r"}, {"up", "slot_c"}, {"down", "restore"}};
        std::map<std::string, std::vector<std::string>> slots;
        for (auto& [k, act] : table) {
            if (act[0].str() != "wm" || act.size() < 3 || !act[2].isStr() || !SLOT.count(act[2].str())) continue;
            if (act[1].str() == "move" || (act[1].str() == "focus" && plainSuper(k))) slots[SLOT.at(act[2].str())].push_back(activator(k));
        }
        for (auto& [name, acts] : slots) L.push_back(name + " = " + joinStr(acts, " | "));
    }
    const js::Value& bl = t["blur"];
    std::vector<std::string> blurRule;
    for (auto& n : BLUR_NAMESPACES) blurRule.push_back("app_id is \"" + n + "\"");
    L.insert(L.end(), {"[blur]", "method = kawase", "kawase_offset = " + (bl.truthy() ? py::flt(bl["size"].num() / 4) : std::string("2")),
                       "kawase_iterations = " + (bl.truthy() ? py::str(bl["passes"]) : std::string("2")),
                       "blur_by_default = " + (bl.truthy() ? joinStr(blurRule, " | ") : std::string("none"))});
    if (!bl.truthy()) log.push_back("blur=none: stock blur plugin loaded but blur_by_default = none");
    else log.push_back("Wayfire blurs shell surfaces by namespace rule (whole surface; no protocol support in 0.11)");
    const js::Value& sh = t["shadow"];
    if (sh.truthy() && !shadows) log.push_back("shadow: drawn soft by zoria-deco (the frames); with the stock decoration there is none (winshadows is built for another Wayfire)");
    if (shadows) L.push_back("[winshadows]");
    if (shadows && sh.truthy()) {
        auto [rgb, al] = tokens::rgba(sh["color"].str());
        L.insert(L.end(), {"shadow_color = #" + rgb + al, "shadow_radius = " + py::str(sh["size"]), "vertical_offset = " + py::str(sh["dy"]),
                           "horizontal_offset = " + py::str(sh["dx"]), "enabled_views = type is \"toplevel\""});
    } else if (shadows) L.insert(L.end(), {"shadow_radius = 0", "enabled_views = none"});
    if (t["wayfire.maximize"].truthy()) {
        L.insert(L.end(), {"[window-rules]", "maximize_all = on created if type is \"toplevel\" then maximize"});
        log.push_back("no scrolling layout on Wayfire: windows open maximised, one folio per place");
    }
    if (tiled && opt.tiledPlugin) {
        L.insert(L.end(), {"[simple-tile]", "tile_by_default = all", "inner_gap_size = " + py::str(t["gap.in"]), "outer_horiz_gap_size = " + py::str(t["gap.out"]),
                           "outer_vert_gap_size = " + py::str(t["gap.out"]), "key_toggle = <super> KEY_V"});
        if (!focus)
            for (auto [d, k] : {std::pair<const char*, const char*>{"left", "LEFT"}, {"right", "RIGHT"}, {"above", "UP"}, {"below", "DOWN"}})
                L.push_back(std::string("key_focus_") + d + " = <super> KEY_" + k);
        log.push_back("Meta+V toggles tiling for the focused window (simple-tile)");
    }
    L.insert(L.end(), {"[security-context-v1]", "privileged_protocols = " + joinStr(NOT_FOR_SANDBOXES, ",")});
    L.insert(L.end(), {"[wm-actions]", "toggle_fullscreen = <super> KEY_F"});
    if (focus) {
        L.push_back("[focus-change]");
        for (auto d : {"left", "right", "up", "down"}) {
            std::vector<std::string> acts;
            for (auto& [k, act] : table)
                if (act[0].str() == "wm" && act[1].str() == "focus" && act.size() > 2 && act[2].str() == d && (tiled || !plainSuper(k))) acts.push_back(activator(k));
            if (!acts.empty()) L.push_back(std::string(d) + " = " + joinStr(acts, " | "));
        }
    } else if (!(tiled && opt.tiledPlugin)) log.push_back("Meta+Arrows focus needs the focus-change plugin or tiling; not bound");
    L.push_back("[vswitch]");
    std::map<std::string, std::vector<std::string>> vsw;
    if (t["grid"].isArr() && t["grid"].a.size() == 2 && t["grid"][0].num() == 1 && t["grid"][1].num() == 4) {
        vsw["binding_up"].push_back("<super> KEY_PAGEUP");
        vsw["binding_down"].push_back("<super> KEY_PAGEDOWN");
    }
    if ((t.has("places") ? t["places"].num() : 4) >= 9) L.push_back("duration = 0ms");
    // the neighbouring workspace, and the window taken along (vswitch's own bindings; the keys are the table's)
    for (auto& [k, act] : table) {
        if (act[0].str() != "wm" || act.size() < 3 || !act[2].isStr()) continue;
        std::string what = act[1].str(), to = act[2].str();
        static const std::set<std::string> SIDES = {"left", "right", "up", "down", "prev", "next"};
        if (!SIDES.count(to)) continue;
        std::string side = to == "prev" ? "left" : to == "next" ? "right" : to;
        if (what == "workspace") vsw[std::string("binding_") + side].push_back(activator(k));
        else if (what == "sendto") vsw[std::string("with_win_") + side].push_back(activator(k));
    }
    for (auto& [name, acts] : vsw) L.push_back(name + " = " + joinStr(acts, " | "));
    // at the edge of the grid: on to the far side of the same row or column, or stay
    L.push_back(std::string("wraparound = ") + (keys::wrapsAround(orObj(t["input.user"])) ? "true" : "false"));
    for (long long n = 1; n <= std::min(9LL, gw * gh); n++) {
        L.push_back("binding_" + std::to_string(n) + " = <super> KEY_" + std::to_string(n));
        L.push_back("send_win_" + std::to_string(n) + " = <super> <shift> KEY_" + std::to_string(n));
    }
    std::vector<std::pair<std::string, std::string>> cycle;
    for (auto& [k, act] : table)
        if (act[0].str() == "wm" && act[1].str() == "cycle") {
            std::string d = act[2].str();
            bool found = false;
            for (auto& c : cycle) if (c.first == d) { c.second = activator(k); found = true; }
            if (!found) cycle.push_back({d, activator(k)});
        }
    bool row = (t.has("switcher") ? t["switcher"].str() : "list") != "native";
    if (!cycle.empty() && row) L.insert(L.end(), {"[switcher]", "next_view = none", "prev_view = none", "[fast-switcher]", "activate = none", "activate_backward = none"});
    else if (!cycle.empty()) {
        L.push_back("[switcher]");
        for (auto& [d, act] : cycle) L.push_back(std::string(d == "next" ? "next" : "prev") + "_view = " + act);
    }
    // Super+W and Super+G belong to scale and expo themselves: while one is up it holds the keyboard, and a key that
    // only ran a command would never put it away again
    static const std::map<std::string, std::string> OWN = {{"ui:overview", "scale"}, {"ui:grid", "expo"}};
    for (auto& [id, plugin] : OWN) {
        std::vector<std::string> acts;
        for (auto& [k, act] : table) if (act[0].str() == "qs" && act[1].str() == id) acts.push_back(activator(k));
        for (const auto& b : gest.bindings)
            if (b.action == id) acts.push_back(b.wayfire + " " + gf);
        // the windows side by side are all of the desktop's, the minimised ones dimmed: a click brings one back (the bar's
        // button opens it too, with no key bound). expo has no such option: zoria-deco puts them there (shelf.hpp)
        if (plugin == "scale") L.insert(L.end(), {"[scale]", "include_minimized = true"});
        else if (!acts.empty()) L.push_back("[" + plugin + "]");
        if (!acts.empty()) L.push_back("toggle = " + joinStr(acts, " | "));
    }
    if (gest.on) L.insert(L.end(), {"[vswipe]", "enable_horizontal = true", "enable_vertical = false", "fingers = " + gf});
    L.push_back("[command]");
    for (const auto& b : gest.bindings) {
        if (OWN.count(b.action)) continue;
        L.insert(L.end(), {"binding_gesture_" + b.direction + " = " + b.wayfire + " " + gf,
                           "command_gesture_" + b.direction + " = " + keys::qsCommand(b.action, root)});
    }
    if (keys::metaOpensLauncher(orObj(t["input.user"]))) L.insert(L.end(), {"binding_meta = <super>", "command_meta = " + keys::qsCommand("ui:launcher", root)});
    if (!cycle.empty() && row)
        for (auto& [d, act] : cycle) L.insert(L.end(), {"binding_switch_" + d + " = " + act, "command_switch_" + d + " = " + keys::qsCommand("switch:" + d, root)});
    int i = 0;
    std::vector<std::tuple<std::string, std::string, std::string>> releases;
    for (auto& [key, act] : table) {
        std::string kind = act[0].str();
        if (kind == "hold") {
            const std::string name = act[1].str() + (releases.empty() ? "" : "_" + std::to_string(releases.size() + 1));      // two keys for one: each its own
            L.push_back("binding_" + name + "_on = " + activator(key));
            L.push_back("command_" + name + "_on = " + keys::qsCommand(act[1].str() + "-on", root));
            releases.push_back({name, activator(key), keys::qsCommand(act[1].str() + "-off", root)});
            continue;
        }
        if (kind == "wm") {
            if (act[1].str() == "move" && act[2].str() == "left" && tiled && opt.tiledPlugin)
                log.push_back("Meta+Shift+Arrows: tiled windows are moved with the pointer (simple-tile has no key for it); stacking windows snap by the grid plugin");
            continue;
        }
        if (kind == "qs" && OWN.count(act[1].str())) continue;
        std::string cmd = kind == "qs" ? keys::qsCommand(act[1].str(), root) : act[1].str();
        if (kind == "exec") cmd = keys::execCommand(cmd, root);
        bool repeat = kind == "media" && (endsWith(act[1].str(), "+") || endsWith(act[1].str(), "-"));
        L.push_back(std::string(repeat ? "repeatable_" : "") + "binding_" + std::to_string(i) + " = " + activator(key));
        L.push_back("command_" + std::to_string(i) + " = " + cmd);
        i++;
    }
    int n = 0;
    for (auto& b : keys::buttons(t["ring"].str())) {
        auto parts = split(b.button, '+');
        std::string button = parts.back(), act;
        parts.pop_back();
        for (auto& m : parts) act += MODS.at(m) + " ";
        act += "BTN_" + upper(button);
        std::string sn = std::to_string(n++);
        L.insert(L.end(), {"binding_button_" + sn + " = " + act, "command_button_" + sn + " = " + keys::qsCommand(b.press[1].str(), root),
                           "release_binding_button_" + sn + "_up = " + act, "command_button_" + sn + "_up = " + keys::qsCommand(b.release[1].str(), root)});
    }
    for (auto& [name, act, cmd] : releases) {
        L.push_back("release_binding_" + name + "_off = " + act);
        L.push_back("command_" + name + "_off = " + cmd);
    }
    L.push_back(END);
    r.text = joinStr(L, "\n") + "\n";
    return r;
}

// ------------------------------------------------------------------------------------------------ the user's own file
// where the marked block is: [start, end) or npos
static std::pair<size_t, size_t> block(const std::string& text) {
    size_t b = std::string::npos;
    for (size_t p = 0; (p = text.find(BEGIN, p)) != std::string::npos; p++) if (p == 0 || text[p - 1] == '\n') { b = p; break; }
    if (b == std::string::npos) return {std::string::npos, std::string::npos};
    for (size_t p = b; (p = text.find(END, p)) != std::string::npos; p++)
        if (p == 0 || text[p - 1] == '\n') {
            size_t e = text.find('\n', p);
            return {b, e == std::string::npos ? text.size() : e + 1};
        }
    return {std::string::npos, std::string::npos};
}

// The blocks the shell wrote under its two earlier names (ReviSH, ZAIAC). Wayfire reads the whole file, so their bindings went
// on working beside today's: a key or a button taken out in Settings still did its old thing (found 2026-12-22).
static std::string withoutFormer(std::string text) {
    for (const std::string name : {"revish", "zaiac"})
        for (;;) {
            std::string mark = "\n" + text;                  // a line start, the first line's too
            size_t b = mark.find("\n# >>> " + name + " "), e = b == std::string::npos ? b : mark.find("\n# <<< " + name, b);
            if (e == std::string::npos) break;               // no end: whose lines follow is not known, so they stay
            size_t nl = text.find('\n', e);
            text = text.substr(0, b) + (nl == std::string::npos ? "" : text.substr(nl + 1));
        }
    return text;
}

std::string merge(const std::string& existing, const std::string& text) {
    auto [b, e] = block(existing);
    if (b != std::string::npos) return existing.substr(0, b) + text + existing.substr(e);
    return existing + (!existing.empty() && existing.back() != '\n' ? "\n" : "") + text;
}

static std::string outside(const std::string& existing) {
    auto [b, e] = block(existing);
    return b == std::string::npos ? existing : existing.substr(0, b) + existing.substr(e);
}

static std::set<std::string> sections(const std::string& text) {
    static const std::regex re("^\\[([^\\]:]+)\\]", std::regex::multiline);
    std::set<std::string> out;
    for (std::sregex_iterator it(text.begin(), text.end(), re), end; it != end; ++it) out.insert((*it)[1]);
    return out;
}

std::vector<std::string> userConflicts(const std::string& existing, const std::string& text) {
    auto theirs = sections(outside(existing)), owned = sections(text);
    std::vector<std::string> out;
    for (auto& s : theirs) if (owned.count(s)) out.push_back(s);
    return out;
}

std::vector<std::string> userPlugins(const std::string& existing) {
    std::string text = outside(existing);
    for (size_t p; (p = text.find("\\\n")) != std::string::npos;) text.replace(p, 2, " ");
    static const std::regex head("^\\s*\\[([^\\]]+)\\]"), plug("^\\s*plugins\\s*=(.*)");
    std::string section;
    std::vector<std::string> found;
    for (auto& line : split(text, '\n')) {
        std::smatch m;
        if (std::regex_search(line, m, head)) { section = trim(m[1]); continue; }
        if (section == "core" && std::regex_search(line, m, plug)) found = splitWs(m[1]);
    }
    return found;
}

static std::string activatorNorm(const std::string& v) {
    std::string out;
    for (auto& w : splitWs(lower(v))) out += (out.empty() ? "" : " ") + w;
    return out;
}

std::string silenceUserKeys(const std::string& existing, const std::string& text) {
    static const std::regex line("^\\s*((?:repeatable_|always_|release_)?binding_\\S+)\\s*=\\s*(.+?)\\s*$"), head("^\\s*\\[([^\\]]+)\\]");
    std::set<std::string> ours;
    std::string section;
    for (auto& l : split(text, '\n')) {
        if (startsWith(l, "[")) { section = l; while (!section.empty() && (section.front() == '[' || section.front() == ']')) section.erase(0, 1); while (!section.empty() && (section.back() == ']' || section.back() == '[')) section.pop_back(); }
        std::smatch m;
        if (section == "command" && std::regex_match(l, m, line)) for (auto& a : split(m[2], '|')) ours.insert(activatorNorm(a));
    }
    std::vector<std::string> theirs;
    section.clear();
    for (auto& l : split(outside(existing), '\n')) {
        std::smatch m;
        if (std::regex_search(l, m, head)) { section = trim(m[1]); continue; }
        if (section == "command" && std::regex_match(l, m, line)) {
            bool hit = false;
            for (auto& a : split(m[2], '|')) hit = hit || ours.count(activatorNorm(a));
            if (hit) theirs.push_back(m[1]);
        }
    }
    if (theirs.empty()) return text;
    std::string off;
    for (auto& name : theirs) off += name + " = none\n";
    size_t p = text.find("[command]\n");
    return p == std::string::npos ? text : text.substr(0, p + 10) + off + text.substr(p + 10);
}

std::vector<std::string> install(const std::string& textIn, const std::string& path, bool keepUserPlugins) {
    makeDirs(path.substr(0, path.rfind('/')));
    std::string found = readFile(path), existing = withoutFormer(found), text = textIn;
    if (existing != found && readFile(path + ".before-cleanup").empty()) writeFileAtomic(path + ".before-cleanup", found);
    if (keepUserPlugins) {
        text = silenceUserKeys(existing, text);
        static const std::regex plugLine("^plugins = (.*)$", std::regex::multiline);
        std::smatch m;
        std::vector<std::string> ours = std::regex_search(text, m, plugLine) ? splitWs(m[1]) : std::vector<std::string>{};
        bool ownDeco = std::any_of(ours.begin(), ours.end(), [](const std::string& x) { return endsWith(x, "zoria-deco.so"); });
        std::vector<std::string> own;
        for (auto& p : userPlugins(existing))
            if (!(p == "wobbly" && !contains(ours, "wobbly")) && !(p == "decoration" && ownDeco)) own.push_back(p);
        if (std::regex_search(text, m, plugLine)) {
            std::vector<std::string> all = own;
            for (auto& x : splitWs(m[1])) if (!contains(own, x)) all.push_back(x);
            text = text.substr(0, size_t(m.position(0))) + "plugins = " + joinStr(all, " ") + text.substr(size_t(m.position(0) + m.length(0)));
        }
    }
    writeFileAtomic(path, merge(existing, text));
    return userConflicts(existing, text);
}

}  // namespace wayfire

// ------------------------------------------------------------------------------------------- tests (testhooks.hpp)
namespace {
testhooks::Add wh1("wayfire._contrast", [](const js::Value& a) { return js::Value(wayfire::contrast(testhooks::S(a[0]), testhooks::S(a[1]))); });
}  // namespace
