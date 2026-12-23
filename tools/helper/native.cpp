// native.cpp — settings of the session itself, outside the compositor adapters.
//   zoria-helper shell-icons get | set NAME | clear | mono [NAME]
//       the shell's own icon theme, kept apart from KDE: a one-line state file that scripts/session.sh turns into
//       QS_ICON_THEME before every start of the shell (Qt reads the theme once). Nothing of KDE's is read or written.
//   zoria-helper keyboard hyprland|wayfire state|next
//       keyboard layouts in scripts/kbd.sh's format ("IDX <n>", "LAYOUTS us pl ..."), from the compositor's own config
//   zoria-helper kwin-desktops N
//       KWin's live desktop count (not only kwinrc), through its D-Bus interface
//   zoria-helper displays read | apply JSON | confirm TOKEN | revert TOKEN | watch TOKEN | restore-session
//       the displays (hyprctl on Hyprland, wlr-randr on Wayfire and labwc, kscreen-doctor under KDE) with a timed way
//       back: a change is undone after 20 s unless kept; kept layouts are restored at the next session start
#include "adapters/hyprland.hpp"
#include "common.hpp"
#include "parts.hpp"

#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <random>
#include <regex>
#include <set>
#include <stdexcept>

using namespace helper;

namespace shellicons {

static std::string stateFile() { return configHome() + "/zoria/icon-theme"; }

static bool installed(const std::string& name) {
    static const std::regex ok("^[A-Za-z0-9][A-Za-z0-9 ._()+\\-]{0,80}$");
    if (!std::regex_match(name, ok) || name.find('/') != std::string::npos) return false;
    for (auto& r : iconRoots()) if (exists(r + "/" + name + "/index.theme")) return true;
    return false;
}

static std::string chosen() {
    std::string first = trim(split(readFile(stateFile()), '\n')[0]);
    return installed(first) ? first : "";
}

int main(const std::vector<std::string>& args) {
    std::string cmd = args.empty() ? "get" : args[0];
    if (cmd == "get") { printf("%s\n", chosen().c_str()); return 0; }
    if (cmd == "set" && args.size() >= 2) {
        if (!installed(args[1])) { fprintf(stderr, "not an installed icon theme: '%s'\n", args[1].c_str()); return 1; }
        writeFileAtomic(stateFile(), args[1] + "\n");
        printf("%s\n", args[1].c_str());
        return 0;
    }
    if (cmd == "clear") { unlink(stateFile().c_str()); return 0; }
    if (cmd == "mono") {
        std::string name = args.size() >= 2 ? args[1] : chosen();
        printf("%s\n", !name.empty() && icons::monochrome(name) ? "true" : "false");
        return 0;
    }
    fprintf(stderr, "usage: zoria-helper shell-icons get | set NAME | clear | mono [NAME]\n");
    return 2;
}

}  // namespace shellicons

namespace keyboard {

static std::vector<std::string> hyprland(const std::string& action) {
    js::Value devices = hypr::json("devices");
    const js::Value* kb = nullptr;
    for (auto& k : devices["keyboards"].a) if (k["main"].truthy()) kb = &k;
    if (!kb && !devices["keyboards"].a.empty()) kb = &devices["keyboards"].a[0];
    std::vector<std::string> layouts;
    if (kb) for (auto& c : split((*kb)["layout"].str(), ',')) if (!c.empty()) layouts.push_back(c);
    if (action == "next") { hypr::request("switchxkblayout all next"); return {}; }
    long long index = 0;
    if (kb && (*kb)["active_layout_index"].isNum()) index = (*kb)["active_layout_index"].integer();
    else if (kb) {                                   // older builds name the keymap only
        std::string name = lower((*kb)["active_keymap"].str());
        for (size_t i = 0; i < layouts.size(); i++) if (!layouts[i].empty() && name.find(layouts[i]) != std::string::npos) { index = (long long)i; break; }
    }
    std::string list = "LAYOUTS";
    for (auto& l : layouts) list += " " + l;
    return {"IDX " + std::to_string(index), list};
}

static std::vector<std::string> wayfire(const std::string& action) {
    js::Value state = wf::call("wayfire/get-keyboard-state", {}, nullptr);
    auto& possible = state["possible-layouts"].a;
    long long index = 0;
    for (size_t i = 0; i < possible.size(); i++) if (possible[i].str() == state["layout"].str()) index = (long long)i;
    if (action == "next") {
        if (!possible.empty()) wf::call("wayfire/set-keyboard-state", js::Value::object().set("layout-index", (long long)((index + 1) % possible.size())), nullptr);
        return {};
    }
    js::Value option = wf::call("wayfire/get-config-option", js::Value::object().set("option", "input/xkb_layout"), nullptr);
    std::vector<std::string> codes;
    for (auto& c : split(option["value"].str(), ',')) if (!trim(c).empty()) codes.push_back(trim(c));
    if (codes.size() != possible.size()) {
        std::vector<std::string> guess;
        for (auto& p : possible) guess.push_back(lower(split(p.str(), ' ')[0]));
        if (!guess.empty()) codes = guess;
    }
    std::string list = "LAYOUTS";
    for (auto& c : codes) list += " " + c;
    return {"IDX " + std::to_string(index), list};
}

int main(const std::vector<std::string>& args) {
    if (args.size() < 2 || (args[0] != "hyprland" && args[0] != "wayfire") || (args[1] != "state" && args[1] != "next")) {
        fprintf(stderr, "usage: zoria-helper keyboard hyprland|wayfire state|next\n");
        return 2;
    }
    auto lines = args[0] == "hyprland" ? hyprland(args[1]) : wayfire(args[1]);
    if (lines.empty() && args[1] == "state") lines = {"IDX 0", "LAYOUTS"};
    for (auto& l : lines) printf("%s\n", l.c_str());
    return 0;
}

}  // namespace keyboard

namespace kwindesktops {

static const std::vector<std::string> DEST = {"org.kde.KWin", "/VirtualDesktopManager", "org.kde.KWin.VirtualDesktopManager"};

static std::vector<std::pair<long long, std::string>> desktops() {
    std::vector<std::string> cmd = {"busctl", "--user", "--json=short", "get-property"};
    cmd.insert(cmd.end(), DEST.begin(), DEST.end());
    cmd.push_back("desktops");
    js::Value v = js::parse(run(cmd, 10000));
    std::vector<std::pair<long long, std::string>> out;
    for (auto& d : v["data"].a) out.push_back({d[0].integer(), d[1].str()});
    std::sort(out.begin(), out.end());
    return out;
}

int main(const std::vector<std::string>& args) {
    int count = args.empty() ? 0 : atoi(args[0].c_str());
    if (count < 1 || count > 12) { fprintf(stderr, "Desktop count must be between 1 and 12\n"); return 1; }
    auto items = desktops();
    while ((int)items.size() != count) {
        std::vector<std::string> cmd = {"busctl", "--user", "call"};
        cmd.insert(cmd.end(), DEST.begin(), DEST.end());
        if ((int)items.size() < count) cmd.insert(cmd.end(), {"createDesktop", "us", std::to_string(items.size()), "Desktop " + std::to_string(items.size() + 1)});
        else cmd.insert(cmd.end(), {"removeDesktop", "s", items.back().second});
        int st = 0;
        run(cmd, 10000, &st);
        if (st != 0) { fprintf(stderr, "KWin refused the change\n"); return 1; }
        auto updated = desktops();
        if (updated.size() == items.size()) { fprintf(stderr, "KWin did not change the desktop count\n"); return 1; }
        items = updated;
    }
    return 0;
}

}  // namespace kwindesktops

namespace displays {

static const std::map<long long, std::string> ROTATIONS = {{1, "none"}, {2, "left"}, {4, "inverted"}, {8, "right"}, {16, "flipped"},
                                                           {32, "flipped90"}, {64, "flipped180"}, {128, "flipped270"}};
static bool hyprlandMode() {
    std::string c = env("ZORIA_COMPOSITOR");
    return c == "hyprland" || (c.empty() && !env("HYPRLAND_INSTANCE_SIGNATURE").empty());
}
static bool wlrMode() {
    std::string c = env("ZORIA_COMPOSITOR");
    return c == "labwc" || c == "wayfire" || (c.empty() && !env("WAYFIRE_SOCKET").empty());
}
static bool nativeSession() { return hyprlandMode() || wlrMode(); }
static std::string stateDir() { return stateHome() + "/zoria"; }

static std::string execute(const std::vector<std::string>& cmd) {
    int st = 0;
    std::string out = run(cmd, 15000, &st);
    if (st != 0) {
        if (cmd[0] == "wlr-randr" && access("/usr/bin/wlr-randr", X_OK) != 0)
            throw std::runtime_error("wlr-randr is not installed (sudo pacman -S --needed wlr-randr)");
        throw std::runtime_error(cmd[0] == "wlr-randr" ? "Output configuration failed" : "Display configuration failed");
    }
    return out;
}

// Hyprland's monitors (`hyprctl monitors all -j`) in the shared display model
static js::Value hyprOutputs() {
    js::Value list = js::parse(execute({"hyprctl", "monitors", "all", "-j"}));
    js::Value out = js::Value::array();
    long long idx = 0;
    for (auto& o : list.a) {
        js::Value modes = js::Value::array();
        long long curW = o["width"].integer(0), curH = o["height"].integer(0);
        double curHz = o["refreshRate"].num();
        std::string selected;
        double bestDiff = 1e9;
        std::set<std::string> seenModes;
        for (auto& raw : o["availableModes"].a) {
            std::string ms = trim(raw.str());
            int mw = 0, mh = 0;
            double mhz = 0;
            if (sscanf(ms.c_str(), "%dx%d@%lf", &mw, &mh, &mhz) >= 2) {
                char idBuf[64];
                if (mhz > 0) snprintf(idBuf, sizeof idBuf, "%dx%d@%.2fHz", mw, mh, mhz);
                else snprintf(idBuf, sizeof idBuf, "%dx%d", mw, mh);
                std::string id = idBuf;
                if (!seenModes.insert(id).second) continue;
                js::Value mode = js::Value::object();
                modes.push(mode.set("id", id).set("name", id)
                               .set("size", js::Value::object().set("width", (long long)mw).set("height", (long long)mh))
                               .set("refreshRate", mhz));
                if (mw == curW && mh == curH) {
                    double diff = std::abs(mhz - curHz);
                    if (diff < bestDiff) { bestDiff = diff; selected = id; }
                }
            }
        }
        if ((selected.empty() || bestDiff > 1.0) && curW > 0 && curH > 0) {
            char idBuf[64];
            if (curHz > 0) snprintf(idBuf, sizeof idBuf, "%lldx%lld@%.2fHz", curW, curH, curHz);
            else snprintf(idBuf, sizeof idBuf, "%lldx%lld", curW, curH);
            std::string curId = idBuf;
            if (seenModes.insert(curId).second) {
                js::Value mode = js::Value::object();
                modes.a.insert(modes.a.begin(),
                               mode.set("id", curId).set("name", curId)
                                   .set("size", js::Value::object().set("width", curW).set("height", curH))
                                   .set("refreshRate", curHz));
            }
            selected = curId;
        }
        long long tr = std::clamp(o["transform"].integer(0), 0LL, 7LL);
        long long oid = o.has("id") && o["id"].integer(-1) >= 0 ? o["id"].integer(0) + 1 : ++idx;
        if (oid <= idx) oid = ++idx;
        else idx = oid;
        js::Value v = js::Value::object();
        out.push(v.set("id", oid).set("name", o["name"]).set("enabled", !o["disabled"].truthy()).set("connected", true).set("modes", modes)
                  .set("currentModeId", !selected.empty() ? selected : modes.a.empty() ? "" : modes[0]["id"].s)
                  .set("scale", o.has("scale") ? o["scale"] : js::Value(1))
                  .set("pos", js::Value::object().set("x", o["x"].integer(0)).set("y", o["y"].integer(0)))
                  .set("rotation", 1LL << tr));
    }
    return out;
}

// wlr-randr's outputs in kscreen-doctor's model (Wayfire and labwc)
static js::Value wlrOutputs() {
    static const std::map<std::string, long long> TRANSFORMS = {{"normal", 1}, {"90", 2}, {"180", 4}, {"270", 8}, {"flipped", 16},
                                                                {"flipped-90", 32}, {"flipped-180", 64}, {"flipped-270", 128}};
    js::Value list = js::parse(execute({"wlr-randr", "--json"}));
    js::Value out = js::Value::array();
    long long i = 0;
    for (auto& o : list.a) {
        js::Value modes = js::Value::array();
        std::string selected;
        for (auto& m : o["modes"].a) {
            char rate[32] = "";
            if (m["refresh"].num() > 0) snprintf(rate, sizeof rate, "@%gHz", m["refresh"].num() / 1000);
            std::string id = std::to_string(m["width"].integer()) + "x" + std::to_string(m["height"].integer()) + rate;
            js::Value mode = js::Value::object();
            modes.push(mode.set("id", id).set("name", id).set("size", js::Value::object().set("width", m["width"]).set("height", m["height"]))
                           .set("refreshRate", m["refresh"].num() / 1000));
            if (m["current"].truthy()) selected = id;
        }
        auto tr = TRANSFORMS.find(o["transform"].str("normal"));
        js::Value v = js::Value::object();
        out.push(v.set("id", ++i).set("name", o["name"]).set("enabled", o["enabled"]).set("connected", true).set("modes", modes)
                  .set("currentModeId", !selected.empty() ? selected : modes.a.empty() ? "" : modes[0]["id"].s)
                  .set("scale", o.has("scale") ? o["scale"] : js::Value(1)).set("pos", o.has("position") ? o["position"] : js::Value::object().set("x", 0).set("y", 0))
                  .set("rotation", tr == TRANSFORMS.end() ? 1 : tr->second));
    }
    return out;
}

static js::Value outputs() {
    js::Value all = hyprlandMode() ? hyprOutputs() : wlrMode() ? wlrOutputs() : js::parse(execute({"kscreen-doctor", "-j"}))["outputs"];
    js::Value out = js::Value::array();
    for (auto& o : all.a) if (o["connected"].truthy()) out.push(o);
    return out;
}

static void hyprApply(const std::vector<std::string>& args) {
    static const std::map<std::string, int> ROT = {{"none", 0}, {"left", 1}, {"inverted", 2}, {"right", 3}, {"flipped", 4},
                                                   {"flipped90", 5}, {"flipped180", 6}, {"flipped270", 7}};
    js::Value current = hyprOutputs();
    std::map<std::string, std::string> names;
    for (auto& o : current.a) names[std::to_string(o["id"].integer())] = o["name"].str();
    struct Spec { bool enabled = true; std::string mode = "preferred", pos = "auto", scale = "1"; int transform = 0; };
    std::vector<std::string> order;
    std::map<std::string, Spec> specs;
    for (auto& a : args) {
        auto p1 = a.find('.'), p2 = a.find('.', p1 + 1);
        std::string id = a.substr(p1 + 1, p2 - p1 - 1), command = a.substr(p2 + 1);
        if (!names.count(id)) throw std::runtime_error("Display disappeared");
        if (!specs.count(id)) order.push_back(id);
        Spec& s = specs[id];
        if (command == "enable") s.enabled = true;
        else if (command == "disable") s.enabled = false;
        else {
            auto dot = command.find('.');
            std::string key = command.substr(0, dot), value = command.substr(dot + 1);
            if (key == "rotation") s.transform = ROT.at(value);
            else if (key == "position") { for (auto& c : value) if (c == ',') c = 'x'; s.pos = value; }
            else if (key == "scale") s.scale = value;
            else if (key == "mode") {
                if (value.size() > 2 && value.substr(value.size() - 2) == "Hz") value.resize(value.size() - 2);
                s.mode = value;
            } else throw std::runtime_error("Unsupported output request");
        }
    }
    bool lua = hyprland::luaOnly();
    for (auto& id : order) {
        const std::string& name = names[id];
        const Spec& s = specs[id];
        if (!s.enabled) {
            if (lua) execute({"hyprctl", "eval", "hl.monitor({ output = \"" + name + "\", disabled = true })"});
            else execute({"hyprctl", "keyword", "monitor", name + ",disable"});
        } else {
            if (lua) {
                std::string expr = "hl.monitor({ output = \"" + name + "\", mode = \"" + s.mode + "\", position = \"" + s.pos +
                                   "\", scale = " + s.scale + (s.transform > 0 ? ", transform = " + std::to_string(s.transform) : "") + " })";
                execute({"hyprctl", "eval", expr});
            } else {
                std::string spec = name + "," + s.mode + "," + s.pos + "," + s.scale +
                                   (s.transform > 0 ? ",transform," + std::to_string(s.transform) : "");
                execute({"hyprctl", "keyword", "monitor", spec});
            }
        }
    }
}

// kscreen-doctor's arguments (output.<id>.mode.<m> ...), or on Hyprland/Wayfire/labwc their native equivalents
static void apply(const std::vector<std::string>& args) {
    if (hyprlandMode()) { hyprApply(args); return; }
    if (!wlrMode()) { std::vector<std::string> cmd = {"kscreen-doctor"}; cmd.insert(cmd.end(), args.begin(), args.end()); execute(cmd); return; }
    static const std::map<std::string, std::string> ROT = {{"none", "normal"}, {"left", "90"}, {"inverted", "180"}, {"right", "270"}, {"flipped", "flipped"},
                                                           {"flipped90", "flipped-90"}, {"flipped180", "flipped-180"}, {"flipped270", "flipped-270"}};
    js::Value current = wlrOutputs();
    std::map<std::string, std::string> names;
    for (auto& o : current.a) names[std::to_string(o["id"].integer())] = o["name"].str();
    std::vector<std::string> cmd = {"wlr-randr"};
    std::string last;
    for (auto& a : args) {
        auto p1 = a.find('.'), p2 = a.find('.', p1 + 1);
        std::string id = a.substr(p1 + 1, p2 - p1 - 1), command = a.substr(p2 + 1);
        if (!names.count(id)) throw std::runtime_error("Display disappeared");
        if (id != last) { cmd.insert(cmd.end(), {"--output", names[id]}); last = id; }
        if (command == "enable") cmd.push_back("--on");
        else if (command == "disable") cmd.push_back("--off");
        else {
            auto dot = command.find('.');
            std::string key = command.substr(0, dot), value = command.substr(dot + 1);
            if (key == "rotation") cmd.insert(cmd.end(), {"--transform", ROT.at(value)});
            else if (key == "position") cmd.insert(cmd.end(), {"--pos", value});
            else if (key == "scale") cmd.insert(cmd.end(), {"--scale", value});
            else if (key == "mode") cmd.insert(cmd.end(), {"--mode", value});
            else throw std::runtime_error("Unsupported output request");
        }
    }
    execute(cmd);
}

static js::Value normalize(const js::Value& o) {
    auto r = ROTATIONS.find(o["rotation"].integer(1));
    js::Value v = js::Value::object();
    return v.set("name", o["name"]).set("enabled", o["enabled"]).set("mode", o["currentModeId"]).set("scale", o["scale"])
            .set("x", o["pos"]["x"]).set("y", o["pos"]["y"]).set("rotation", r == ROTATIONS.end() ? "none" : r->second);
}

static std::string number(double v) {
    char buf[32];
    snprintf(buf, sizeof buf, "%.10g", v);
    return buf;
}

static std::vector<std::string> arguments(const js::Value& requested, const js::Value& current) {
    if (!requested.isArr() || requested.a.size() != current.a.size()) throw std::runtime_error("Display list changed; refresh and try again");
    std::map<std::string, const js::Value*> known;
    for (auto& o : current.a) known[o["name"].str()] = &o;
    std::vector<std::string> names;
    for (auto& o : requested.a) names.push_back(o["name"].str());
    std::sort(names.begin(), names.end());
    if (std::unique(names.begin(), names.end()) != names.end() || names.size() != current.a.size()) throw std::runtime_error("Duplicate or missing outputs");
    bool any = false;
    for (auto& o : requested.a) any = any || (o["enabled"].isBool() && o["enabled"].b);
    if (!any) throw std::runtime_error("At least one display must stay enabled");
    std::vector<std::string> args;
    for (auto& item : requested.a) {
        auto it = known.find(item["name"].str());
        if (it == known.end() || !item["enabled"].isBool()) throw std::runtime_error("Invalid display");
        const js::Value& orig = *it->second;
        std::string prefix = "output." + (orig["id"].isNum() ? std::to_string(orig["id"].integer()) : orig["id"].str()) + ".";
        if (!item["enabled"].b) { args.push_back(prefix + "disable"); continue; }
        std::string mode = item["mode"].isNum() ? std::to_string(item["mode"].integer()) : item["mode"].str();
        bool found = false;
        for (auto& m : orig["modes"].a) found = found || (m["id"].isNum() ? std::to_string(m["id"].integer()) : m["id"].str()) == mode;
        if (!found) throw std::runtime_error("Unsupported display mode");
        const js::Value& scale = item["scale"];
        if (!scale.isNum() || !std::isfinite(scale.n) || scale.n < 0.5 || scale.n > 4) throw std::runtime_error("Scale must be between 0.5 and 4");
        for (auto axis : {"x", "y"})
            if (!item[axis].isNum() || item[axis].n != std::floor(item[axis].n) || item[axis].n < -32768 || item[axis].n > 32768) throw std::runtime_error("Invalid display position");
        std::string rot = item["rotation"].str();
        bool rotOk = false;
        for (auto& [k, v] : ROTATIONS) rotOk = rotOk || v == rot;
        if (!rotOk) throw std::runtime_error("Invalid rotation");
        args.insert(args.end(), {prefix + "enable", prefix + "mode." + mode, prefix + "scale." + number(scale.n),
                                 prefix + "position." + std::to_string(item["x"].integer()) + "," + std::to_string(item["y"].integer()), prefix + "rotation." + rot});
    }
    return args;
}

static js::Value transaction(const std::string& action, const js::Value& value) {
    std::string dir = stateDir();
    makeDirs(dir);
    std::string pending = dir + "/display-pending.json";
    int lock = open((dir + "/display.lock").c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0644);
    if (lock >= 0) flock(lock, LOCK_EX);
    struct Unlock { int fd; ~Unlock() { if (fd >= 0) close(fd); } } unlockGuard{lock};
    js::Value saved = exists(pending) ? js::parse(readFile(pending)) : js::Value();
    // its keeper died with the session or the machine: the question is over, what it asked about is long gone
    if (action == "apply" && !saved.isNull() && saved["deadline"].num(0) + 10 < now()) { unlink(pending.c_str()); saved = js::Value(); }
    if (action == "confirm" || action == "revert") {
        if (saved.isNull() || saved["token"].str() != value.str()) throw std::runtime_error("Display confirmation has expired");
        if (action == "revert") { std::vector<std::string> args; for (auto& a : saved["restore"].a) args.push_back(a.str()); apply(args); }
        if (action == "confirm" && nativeSession()) {
            js::Value layout = js::Value::array();
            for (auto& o : outputs().a) layout.push(normalize(o));
            writeFileAtomic(dir + "/display-layout.json", js::dump(layout));
        }
        unlink(pending.c_str());
    } else if (action == "apply") {
        if (!saved.isNull()) throw std::runtime_error("Keep or revert the pending display change first");
        js::Value current = outputs();
        auto args = arguments(value, current);
        js::Value here = js::Value::array();
        for (auto& o : current.a) here.push(normalize(o));
        auto restore = arguments(here, current);
        std::random_device rd;
        char token[33];
        for (int i = 0; i < 32; i++) token[i] = "0123456789abcdef"[rd() % 16];
        token[32] = 0;
        js::Value rest = js::Value::array();
        for (auto& a : restore) rest.push(a);
        writeFileAtomic(pending, js::dump(js::Value::object().set("token", token).set("restore", rest).set("deadline", now() + 20)));
        spawn({g_root + "/bin/zoria-helper", "displays", "watch", token}, true);       // undoes it in 20 s unless kept
        try { apply(args); }
        catch (...) { apply(restore); unlink(pending.c_str()); throw; }
    }
    js::Value out = js::Value::object();
    return out.set("outputs", outputs()).set("pending", exists(pending) ? js::parse(readFile(pending)) : js::Value());
}

int main(const std::vector<std::string>& args) {
    if (args.empty()) { fprintf(stderr, "usage: zoria-helper displays read | apply JSON | confirm TOKEN | revert TOKEN | watch TOKEN | restore-session\n"); return 2; }
    try {
        const std::string& action = args[0];
        if (action == "restore-session") {
            std::string saved = stateDir() + "/display-layout.json";
            if (exists(saved)) {
                js::Value savedList = js::parse(readFile(saved));
                js::Value cur = outputs();
                std::map<std::string, js::Value> byName;
                for (auto& s : savedList.a) if (s.isObj() && s["name"].truthy()) byName[s["name"].str()] = s;
                js::Value merged = js::Value::array();
                bool matchedAny = false;
                for (auto& o : cur.a) {
                    auto it = byName.find(o["name"].str());
                    if (it != byName.end()) { merged.push(it->second); matchedAny = true; }
                    else merged.push(normalize(o));
                }
                if (matchedAny) apply(arguments(merged, cur));
            }
            return 0;
        }
        if (action == "watch") {
            sleep(20);
            try { transaction("revert", js::Value(args.size() > 1 ? args[1] : "")); }
            catch (const std::exception& e) { if (std::string(e.what()).find("expired") == std::string::npos) throw; }
            return 0;
        }
        js::Value value = action == "apply" ? js::parse(args.size() > 1 ? args[1] : "") : js::Value(args.size() > 1 ? args[1] : "");
        if (action != "read" && action != "apply" && action != "confirm" && action != "revert") throw std::runtime_error("Unknown action");
        printf("%s\n", js::dump(transaction(action, value)).c_str());
        return 0;
    } catch (const std::exception& e) {
        fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}

}  // namespace displays
