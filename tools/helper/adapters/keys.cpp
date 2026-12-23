// keys.cpp — the one default keybinding set (PRESETS 0.14; assets/keys.json), the user's own keys over it, and the
// INPUT page's keyboard values. Every compositor adapter renders this table.
#include "keys.hpp"

#include <algorithm>
#include <regex>

using namespace helper;

namespace keys {

static const js::Value& data() {
    static js::Value d = js::parse(readFile(g_root + "/assets/keys.json"));
    return d;
}

static Action action(const js::Value& a) {
    Action out;
    for (auto& x : a.a) out.push_back(x);
    return out;
}

std::vector<std::pair<std::string, Action>> merged(const js::Value& user) {
    std::vector<std::pair<std::string, Action>> table;
    for (auto& row : data()["keys"].a) table.push_back({row[0].str(), action(row[1])});
    for (auto& b : user.a) {
        std::string k = b["key"].str(), a = b["action"].str();
        if (k.empty() || a.empty() || !b["key"].truthy() || !b["action"].truthy()) continue;
        Action act = startsWith(a, "cmd:") ? Action{js::Value("exec"), js::Value(a.substr(4))} : a == "voice" ? Action{js::Value("hold"), js::Value(a)} : Action{js::Value("qs"), js::Value(a)};
        bool found = false;
        for (auto& [kk, aa] : table) if (kk == k) { aa = act; found = true; }
        if (!found) table.push_back({k, act});
    }
    return table;
}

std::vector<Button> buttons(const std::string& ring) {
    std::vector<Button> out;
    if (ring == "off") return out;
    for (auto& row : data()["buttons"].a) out.push_back({(ring == "super" ? "Meta+" : "") + row[0].str(), action(row[1]), action(row[2])});
    return out;
}

std::string qsCommand(const std::string& a, const std::string& root) {
    return shellJoin({"qs", "-p", root, "ipc", "call", "action", "run", a});
}

// @ROOT@ in a command is where the shell is (assets/keys.json: its own scripts, wherever it is installed)
std::string withRoot(const std::string& cmd, const std::string& root) {
    std::string c = cmd;
    for (size_t p = 0; (p = c.find("@ROOT@", p)) != std::string::npos; p += root.size()) c.replace(p, 6, root);
    return c;
}
std::string execCommand(const std::string& cmd, const std::string& root) { return "sh " + root + "/scripts/with-profile.sh " + withRoot(cmd, root); }

js::Value systemKeyboard(const std::string& path) {
    std::string text;
    if (!readFile(path, text)) return js::Value::object();
    static const std::regex opt("Option\\s+\"Xkb(Layout|Variant|Options)\"\\s+\"([^\"]*)\"");
    std::map<std::string, std::string> xkb;
    for (std::sregex_iterator it(text.begin(), text.end(), opt), end; it != end; ++it) xkb[(*it)[1]] = (*it)[2];
    if (xkb["Layout"].empty()) return js::Value::object();
    js::Value out = js::Value::object();
    out.set("layouts", xkb["Layout"]).set("variants", xkb["Variant"]);
    if (!xkb["Options"].empty()) out.set("switchKey", xkb["Options"]);
    else if (xkb["Layout"].find(',') != std::string::npos) out.set("switchKey", "grp:alt_shift_toggle");
    return out;
}

js::Value sessionInput(const js::Value& user, const js::Value* system) {
    if (user["layouts"].truthy() || user["variants"].truthy()) return user;
    js::Value out = system ? *system : systemKeyboard();
    for (auto& [k, v] : user.o) out.set(k, v);
    return out;
}

std::vector<std::pair<std::string, js::Value>> keyboard(const js::Value& user) {
    std::vector<std::pair<std::string, js::Value>> out;
    if (user["layouts"].truthy()) {
        out.push_back({"layout", user["layouts"]});
        out.push_back({"variant", user.has("variants") ? user["variants"] : js::Value("")});
    } else if (user["variants"].truthy()) out.push_back({"variant", user["variants"]});
    if (user["switchKey"].truthy()) out.push_back({"options", user["switchKey"].str() == "none" ? js::Value("") : user["switchKey"]});
    for (auto [src, dst] : {std::pair<const char*, const char*>{"repeatRate", "repeat_rate"}, {"repeatDelay", "repeat_delay"}})
        if (user[src].truthy()) {
            const js::Value& v = user[src];
            out.push_back({dst, js::Value((long long)(v.isNum() ? v.n : atof(v.str().c_str())))});
        }
    if (user["numlock"].str() == "on" || user["numlock"].str() == "off") out.push_back({"numlock", js::Value(user["numlock"].str() == "on")});
    return out;
}

static double number(const js::Value& v, double fallback) {
    if (v.isNum()) return v.n;
    if (v.isStr() && !v.s.empty()) { char* end = nullptr; double d = strtod(v.s.c_str(), &end); if (end && !*end) return d; }
    return fallback;
}

Pointer pointer(const js::Value& user, const std::string& accel) {
    Pointer p;
    std::string a = user["mouseAccel"].str();
    p.accel = a == "adaptive" || a == "flat" ? a : accel;
    p.speed = std::max(-1.0, std::min(1.0, number(user["pointerSpeed"], 0) / 100));
    p.scroll = std::max(0.25, std::min(4.0, number(user["scrollSpeed"], 100) / 100));
    p.natural = user["naturalScroll"].str() == "on";
    return p;
}

const std::vector<std::string>& gestureActions() {
    static const std::vector<std::string> actions = {"off", "overview", "desktop", "grid", "launcher", "control", "tasklist", "clipboard", "media"};
    return actions;
}

Gestures gestures(const js::Value& user) {
    Gestures g;
    g.on = user["gestures"].str() != "off";
    g.fingers = number(user["gestureFingers"], 3) >= 4 ? 4 : 3;
    if (!g.on) return g;
    auto bind = [&](const char* key, const char* direction, const char* wayfire, const char* fallback) {
        const auto value = user[key].str();
        const auto& allowed = gestureActions();
        const std::string action = std::find(allowed.begin(), allowed.end(), value) == allowed.end() ? fallback : value;
        if (action != "off") g.bindings.push_back({direction, wayfire, "ui:" + action});
    };
    bind("gestureUp", "up", "swipe up", "overview");
    bind("gestureDown", "down", "swipe down", "desktop");
    bind("gesturePinchIn", "pinchin", "pinch in", "grid");
    bind("gesturePinchOut", "pinchout", "pinch out", "launcher");
    return g;
}

bool wrapsAround(const js::Value& user) { return user["workspaceWrap"].str() != "off"; }

bool metaOpensLauncher(const js::Value& user) { return user["metaKey"].str() != "none" && user["metaKey"].str() != "plasma"; }

std::string decimal(double v) {
    char buf[32];
    snprintf(buf, sizeof buf, "%.2f", v);
    std::string s = buf;
    s.erase(s.find_last_not_of('0') + 1);
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s == "-0" ? "0" : s;
}

}  // namespace keys
