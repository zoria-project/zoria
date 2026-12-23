// scan.cpp — the window scanner's eyes and hands (services/Scan.qml, modules/scan; PRESETS D30).
//   zoria-helper scan watch hyprland|wayfire     one JSON line a second: the windows in front, with place and load
//   zoria-helper scan watch names APP-ID...      labwc, KDE: no places, only the load of the programs these ids name
//   zoria-helper scan once BACKEND [APP-ID...]   the same, once (two readings a short moment apart)
//   zoria-helper scan act hyprland|wayfire ACTION ID [ARG]   close | float | pin | top on|off | move N | focus
//   zoria-helper scan kill PID                   ask the program to end; after two seconds end it
// It only reads, except for act and kill, which do the one thing asked. The load of a window is that of its process
// and all it started: processor time since the last reading (100 = one core, as top counts), private memory
// (anonymous pages, which do not double-count across a tree as resident size does), open connections, time running.
// Test hooks (tests/test_helper.py): windows hyprland|wayfire < JSON, load DIR PID [--prev DIR], names DIR APP...,
// hypr-commands ACTION ADDR [ARG] [floating], wayfire-calls ACTION ID [ARG] [GRID-WIDTH], may-kill DIR PID UID ME.
#include "common.hpp"
#include "parts.hpp"

#include <poll.h>
#include <signal.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <set>

using namespace helper;
using procs::Table;

namespace scan {

// what kill never touches, whatever it is asked: the compositors and the shell itself
static const std::set<std::string> PROTECTED = {"hyprland", "wayfire", "labwc", "kwin_wayland", "kwin_x11", "quickshell", "qs", "qs (zoria)",
                                                "plasmashell", "systemd", "xwayland", "sddm", "greetd", "ly"};

struct State {
    bool havePrev = false;
    std::unordered_map<int, long long> ticks;
    double t = 0;
    long long btime = 0;
    std::unordered_map<int, int> conns;
    int n = 0;
};

static js::Value load(int pid, const Table& t, const std::unordered_map<int, std::vector<int>>& kids, const State& st, double dt, double when) {
    js::Value out = js::Value::object();
    auto it = t.find(pid);
    if (it == t.end()) return out.set("cpu", nullptr).set("mem", 0).set("conns", 0).set("up", 0).set("procs", 0);
    auto pids = procs::tree(pid, kids);
    long long ticks = 0, mem = 0;
    int conns = 0;
    for (int p : pids) {
        auto& pr = t.at(p);
        mem += pr.priv;
        auto c = st.conns.find(p);
        if (c != st.conns.end()) conns += c->second;
        auto prev = st.ticks.find(p);
        if (st.havePrev && prev != st.ticks.end()) ticks += std::max(0LL, pr.ticks - prev->second);
    }
    js::Value cpu;
    if (st.havePrev && dt > 0) cpu = js::Value(std::round(double(ticks) / procs::CLK / dt * 1000.0) / 10.0);
    long long up = std::max(0LL, (long long)(when - (st.btime + double(it->second.start) / procs::CLK)));
    return out.set("cpu", cpu).set("mem", mem).set("conns", conns).set("up", up).set("procs", (long long)pids.size());
}

// ------------------------------------------------------------------------------------------------ windows
// The windows Hyprland shows now: on each monitor's workspace in front (or its open special one), or pinned.
// Places relative to their monitor, in the logical pixels the shell draws in.
// `front`: 0 for the window that lies over all others, then 1, 2 … Two windows under the pointer are told apart by it, never
// by their size (2026-12-22: the ring took a smaller window hidden behind the one that was clicked).
static void rankFront(js::Value& wins, const std::vector<std::pair<int, double>>& order) {       // (layer, when it was last raised)
    for (size_t i = 0; i < wins.a.size(); i++) {
        long long over = 0;
        for (size_t j = 0; j < wins.a.size(); j++) if (order[j] > order[i] || (order[j] == order[i] && j < i)) over++;
        wins.a[i].set("front", over);
    }
}

js::Value hyprWindows(const js::Value& clients, const js::Value& monitors) {
    js::Value out = js::Value::array();
    std::vector<std::pair<int, double>> order;
    for (auto& c : clients.a) {
        if ((c.has("mapped") && !c["mapped"].truthy()) || c["hidden"].truthy()) continue;
        const js::Value* m = nullptr;
        for (auto& x : monitors.a) if (x["id"].integer(-2) == c["monitor"].integer(-1)) m = &x;
        if (!m) continue;
        const js::Value& ws = c["workspace"];
        bool shown = ws["id"].integer(-99) == (*m)["activeWorkspace"]["id"].integer(-98)
                  || (!ws["name"].str().empty() && ws["name"].str() == (*m)["specialWorkspace"]["name"].str())
                  || c["pinned"].truthy();
        if (!shown) continue;
        js::Value w = js::Value::object();
        std::string app = c["class"].str();
        if (app.empty()) app = c["initialClass"].str();
        w.set("id", c["address"].str()).set("app", app).set("title", c["title"].str()).set("pid", c["pid"].integer())
         .set("output", (*m)["name"].str())
         .set("x", c["at"][0].num() - (*m)["x"].num()).set("y", c["at"][1].num() - (*m)["y"].num())
         .set("w", c["size"][0].num()).set("h", c["size"][1].num())
         .set("ws", ws["id"].integer()).set("floating", c["floating"].truthy()).set("pinned", c["pinned"].truthy())
         .set("above", nullptr).set("focused", c["focusHistoryID"].integer(-1) == 0).set("fullscreen", c["fullscreen"].truthy());
        order.push_back({c["pinned"].truthy() ? 3 : c["fullscreen"].truthy() ? 2 : c["floating"].truthy() ? 1 : 0, -c["focusHistoryID"].num(1e6)});
        out.push(w);
    }
    rankFront(out, order);
    return out;
}

std::string hyprFocusedOutput(const js::Value& monitors) {
    for (auto& m : monitors.a) if (m["focused"].truthy()) return m["name"].str();
    return monitors.a.empty() ? "" : monitors[0]["name"].str();
}

// The windows Wayfire shows now: in front on their output (a view's place is relative to its output's current
// workspace, so one on another workspace lies a whole screen away) or sticky; never minimised ones.
js::Value wayfireWindows(const js::Value& views, const js::Value& outputs) {
    js::Value out = js::Value::array();
    std::vector<std::pair<int, double>> order;
    for (auto& v : views.a) {
        if (!v.isObj() || v["role"].str() != "toplevel" || (v.has("mapped") && !v["mapped"].truthy()) || v["minimized"].truthy()) continue;
        const js::Value* o = nullptr;
        for (auto& x : outputs.a) if (x["id"].integer(-2) == v["output-id"].integer(-1)) o = &x;
        if (!o) continue;
        const js::Value& g = v["geometry"];
        double ow = (*o)["geometry"]["width"].num(), oh = (*o)["geometry"]["height"].num();
        double cx = g["x"].num() + g["width"].num() / 2, cy = g["y"].num() + g["height"].num() / 2;
        if (!(v["sticky"].truthy() || (cx >= 0 && cx < ow && cy >= 0 && cy < oh))) continue;
        const js::Value& ws = (*o)["workspace"];
        js::Value w = js::Value::object();
        w.set("id", std::to_string(v["id"].integer())).set("app", v["app-id"].str()).set("title", v["title"].str())
         .set("pid", v["pid"].integer()).set("output", (*o)["name"].str())
         .set("x", g["x"].num()).set("y", g["y"].num()).set("w", g["width"].num()).set("h", g["height"].num())
         .set("ws", ws["y"].integer() * std::max(1LL, ws["grid_width"].integer(1)) + ws["x"].integer() + 1)
         .set("floating", !v["tiled-edges"].truthy()).set("pinned", v["sticky"].truthy())
         .set("above", v["always-on-top"].truthy()).set("focused", v["activated"].truthy()).set("fullscreen", v["fullscreen"].truthy());
        order.push_back({v["always-on-top"].truthy() ? 1 : 0, v["last-focus-timestamp"].num(0)});
        out.push(w);
    }
    rankFront(out, order);
    return out;
}

static std::string wayfireFocusedOutput(const js::Value& outputs, const js::Value& focused) {
    const js::Value& info = focused["info"].isObj() ? focused["info"] : focused;
    if (!info["name"].str().empty()) return info["name"].str();
    return outputs.a.empty() ? "" : outputs[0]["name"].str();
}

// app id -> the root pids of the processes that look like it, oldest first (labwc and KDE say no pid, so a window
// cannot be told from another of the same program: each gets the load of all). A guess by name: never killed on.
std::vector<std::pair<std::string, std::vector<int>>> matchNames(const std::vector<std::string>& apps, const Table& t, const std::string& root) {
    std::vector<std::pair<std::string, std::vector<int>>> out;
    for (auto& app : apps) {
        std::string want = lower(split(app, '.').back());
        if (want.empty()) continue;
        std::set<int> hits;
        for (auto& [pid, p] : t) {
            std::string comm = lower(p.comm), first;
            if (!root.empty()) {
                std::string cmd = readFile(root + "/" + std::to_string(pid) + "/cmdline");
                first = lower(baseName(cmd.substr(0, cmd.find('\0'))));
            }
            bool long15 = want.size() >= 15 && (startsWith(comm, want.substr(0, 15)) || startsWith(first, want.substr(0, 15)));
            if (comm == want || first == want || long15) hits.insert(pid);
        }
        std::vector<int> roots;
        for (int pid : hits) if (!hits.count(t.at(pid).ppid)) roots.push_back(pid);
        std::sort(roots.begin(), roots.end(), [&](int a, int b) { return t.at(a).start < t.at(b).start || (t.at(a).start == t.at(b).start && a < b); });
        if (!roots.empty()) out.emplace_back(app, roots);
    }
    return out;
}

static js::Value can(const std::string& backend) {
    js::Value c = js::Value::object();
    bool h = backend == "hyprland", w = backend == "wayfire";
    return c.set("close", true).set("kill", h || w).set("float", h).set("maximize", !h).set("pin", h || w).set("top", w).set("move", h || w);
}

static js::Value sample(const std::string& backend, const std::vector<std::string>& apps, State& st) {
    double when = now();
    Table t = procs::read();
    auto kids = procs::children(t);
    if (!st.btime) st.btime = procs::bootTime();
    if (st.n % 2 == 0) st.conns = procs::parseSsCounts(run({"ss", "-tunpH", "state", "established"}, 3000));
    st.n++;
    double dt = when - st.t;
    js::Value wins = js::Value::array(), cursor;
    std::string focused;
    if (backend == "hyprland") {
        js::Value clients = hypr::json("clients"), monitors = hypr::json("monitors"), cur = hypr::json("cursorpos");
        wins = hyprWindows(clients, monitors);
        focused = hyprFocusedOutput(monitors);
        for (auto& m : monitors.a) {
            const bool turned = int(m["transform"].num(0)) % 2;          // 90 or 270 degrees: its width is its height
            double sc = m["scale"].num(1) > 0 ? m["scale"].num(1) : 1, w = m[turned ? "height" : "width"].num(), h = m[turned ? "width" : "height"].num(), x = cur["x"].num(-1), y = cur["y"].num(-1);
            if (x >= m["x"].num() && x < m["x"].num() + w / sc && y >= m["y"].num() && y < m["y"].num() + h / sc) {
                cursor = js::Value::object();
                cursor.set("output", m["name"].str()).set("x", x - m["x"].num()).set("y", y - m["y"].num());
                break;
            }
        }
    } else if (backend == "wayfire") {
        js::Value outputs = wf::call("window-rules/list-outputs", {}, nullptr);
        wins = wayfireWindows(wf::call("window-rules/list-views", {}, nullptr), outputs);
        focused = wayfireFocusedOutput(outputs, wf::call("window-rules/get-focused-output", {}, nullptr));
        js::Value reply = wf::call("window-rules/get_cursor_position", {}, nullptr);      // (kept: a reference into a temporary dangles)
        double x = reply["pos"]["x"].num(-1), y = reply["pos"]["y"].num(-1);
        for (auto& o : outputs.a) {
            const js::Value& g = o["geometry"];
            if (x >= g["x"].num() && x < g["x"].num() + g["width"].num() && y >= g["y"].num() && y < g["y"].num() + g["height"].num()) {
                cursor = js::Value::object();
                cursor.set("output", o["name"].str()).set("x", x - g["x"].num()).set("y", y - g["y"].num());
                break;
            }
        }
    }
    for (auto& w : wins.a)
        for (auto& [k, v] : load(int(w["pid"].integer()), t, kids, st, dt, when).o) w.set(k, v);
    js::Value appsOut = js::Value::object();
    if (backend == "names") {
        for (auto& [app, roots] : matchNames(apps, t, "/proc")) {
            js::Value sum = js::Value::object();
            double cpu = 0;
            bool anyCpu = false;
            long long mem = 0, conns = 0, upMax = 0, count = 0;
            for (int pid : roots) {
                js::Value l = load(pid, t, kids, st, dt, when);
                if (!l["cpu"].isNull()) { anyCpu = true; cpu += l["cpu"].num(); }
                mem += l["mem"].integer(); conns += l["conns"].integer(); upMax = std::max(upMax, l["up"].integer()); count += l["procs"].integer();
            }
            sum.set("cpu", anyCpu ? js::Value(std::round(cpu * 10) / 10) : js::Value()).set("mem", mem).set("conns", conns).set("up", upMax)
               .set("procs", count).set("pid", roots[0]).set("instances", (long long)roots.size());
            appsOut.set(app, sum);
        }
    }
    st.ticks.clear();
    for (auto& [pid, p] : t) st.ticks[pid] = p.ticks;
    st.havePrev = true;
    st.t = when;
    js::Value out = js::Value::object();
    return out.set("backend", backend).set("focusedOutput", focused).set("cursor", cursor).set("can", can(backend))
              .set("windows", wins).set("apps", appsOut);
}

// ------------------------------------------------------------------------------------------------ actions
struct HyprCmd { std::string lua, classic, arg; };

std::vector<HyprCmd> hyprCommands(const std::string& action, const std::string& addr, const std::string& arg, bool floating) {
    std::string w = "window = \"address:" + addr + "\"";
    if (action == "close") return {{"hl.dsp.window.close({ " + w + " })", "closewindow", "address:" + addr}};
    if (action == "float") return {{"hl.dsp.window.float({ action = \"toggle\", " + w + " })", "togglefloating", "address:" + addr}};
    if (action == "pin") {                                      // Hyprland pins floating windows only
        std::vector<HyprCmd> out = floating ? std::vector<HyprCmd>{} : hyprCommands("float", addr, "", false);
        out.push_back({"hl.dsp.window.pin({ action = \"toggle\", " + w + " })", "pin", "address:" + addr});
        return out;
    }
    if (action == "move") {
        int n = atoi(arg.c_str());
        return {{"hl.dsp.window.move({ workspace = " + std::to_string(n) + ", follow = false, " + w + " })", "movetoworkspacesilent",
                 std::to_string(n) + ",address:" + addr}};
    }
    if (action == "focus") return {{"hl.dsp.focus({ " + w + " })", "focuswindow", "address:" + addr}};
    return {};
}

std::vector<std::pair<std::string, js::Value>> wayfireCalls(const std::string& action, long long vid, const std::string& arg, long long gridWidth) {
    bool on = !(arg == "off" || arg == "0" || arg == "false");
    js::Value d = js::Value::object();
    if (action == "close") return {{"window-rules/close-view", d.set("id", vid)}};
    if (action == "pin") return {{"wm-actions/set-sticky", d.set("view_id", vid).set("state", on)}};
    if (action == "top") return {{"wm-actions/set-always-on-top", d.set("view_id", vid).set("state", on)}};
    if (action == "focus") return {{"window-rules/focus-view", d.set("id", vid)}};
    if (action == "move") {
        long long n = std::max(1, atoi(arg.c_str())) - 1, gw = std::max(1LL, gridWidth);
        return {{"vswitch/send-view", d.set("view-id", vid).set("x", n % gw).set("y", n / gw)}};
    }
    return {};
}

static int act(const std::string& backend, const std::string& action, const std::string& id, const std::string& arg) {
    if (backend == "hyprland") {
        bool floating = false;
        if (action == "pin")
            for (auto& c : hypr::json("clients").a) if (c["address"].str() == id) floating = c["floating"].truthy();
        auto cmds = hyprCommands(action, id, arg, floating);
        if (cmds.empty()) { fprintf(stderr, "zoria-helper scan: Hyprland cannot %s a window\n", action.c_str()); return 2; }
        for (auto& c : cmds) hypr::dispatch(c.lua, c.classic, c.arg);
        return 0;
    }
    if (backend == "wayfire") {
        long long vid = atoll(id.c_str()), grid = 1;
        if (action == "move") {
            js::Value info = wf::call("window-rules/view-info", js::Value::object().set("id", vid), nullptr)["info"];
            for (auto& o : wf::call("window-rules/list-outputs", {}, nullptr).a)
                if (o["id"].integer(-2) == info["output-id"].integer(-1)) grid = o["workspace"]["grid_width"].integer(1);
        }
        auto calls = wayfireCalls(action, vid, arg, grid);
        if (calls.empty()) { fprintf(stderr, "zoria-helper scan: Wayfire cannot %s a window\n", action.c_str()); return 2; }
        for (auto& [m, d] : calls) wf::call(m, d, nullptr);
        return 0;
    }
    fprintf(stderr, "zoria-helper scan: %s has no window actions\n", backend.c_str());
    return 2;
}

// only your own programs, never pid 1, the helper itself, the shell or the compositor
bool mayKill(int pid, const Table& t, int uid, int me, const std::string& root) {
    if (pid <= 1 || pid == me) return false;
    auto it = t.find(pid);
    if (it == t.end() || PROTECTED.count(lower(it->second.comm))) return false;
    return uid < 0 || procs::owner(pid, root) == uid;
}

static int killPid(int pid) {
    if (!mayKill(pid, procs::read(), int(getuid()), int(getpid()), "/proc")) {
        fprintf(stderr, "zoria-helper scan: will not kill %d\n", pid);
        return 1;
    }
    kill(pid, SIGTERM);
    for (int i = 0; i < 20; i++) {
        if (!exists("/proc/" + std::to_string(pid))) { printf("ended\n"); return 0; }
        usleep(100000);
    }
    if (kill(pid, SIGKILL) != 0) { printf("ended\n"); return 0; }
    printf("killed\n");
    return 0;
}

int main(const std::vector<std::string>& args) {
    if (args.size() >= 2 && (args[0] == "watch" || args[0] == "once")) {
        std::string backend = args[1];
        std::vector<std::string> apps(args.begin() + 2, args.end());
        State st;
        if (args[0] == "once") {
            sample(backend, apps, st);
            usleep(400000);
            printf("%s\n", js::dump(sample(backend, apps, st)).c_str());
            return 0;
        }
        // the places at once, the load a quarter of a second later (it takes two readings), then every second
        printf("%s\n", js::dump(sample(backend, apps, st)).c_str());
        fflush(stdout);
        usleep(250000);
        // then every second, or at once when the shell asks (a line on stdin: the pointer's place is wanted now)
        bool listening = true;
        for (;;) {
            if (printf("%s\n", js::dump(sample(backend, apps, st)).c_str()) < 0 || fflush(stdout) != 0) return 0;
            if (!listening) { sleep(1); continue; }
            pollfd p{0, POLLIN, 0};
            if (poll(&p, 1, 1000) > 0) {
                char buf[256];
                if (read(0, buf, sizeof buf) <= 0) listening = false;      // no shell on the other end: just the second
            }
        }
    }
    if (args.size() >= 4 && args[0] == "act") return act(args[1], args[2], args[3], args.size() > 4 ? args[4] : "");
    if (args.size() == 2 && args[0] == "kill") return killPid(atoi(args[1].c_str()));

    // ---- test hooks
    if (args.size() == 2 && args[0] == "windows") {
        js::Value in = js::parse(readStdin());
        js::Value out = js::Value::object();
        if (args[1] == "hyprland") out.set("windows", hyprWindows(in["clients"], in["monitors"])).set("focused", hyprFocusedOutput(in["monitors"]));
        else out.set("windows", wayfireWindows(in["views"], in["outputs"]));
        printf("%s\n", js::dump(out).c_str());
        return 0;
    }
    if (args.size() >= 3 && args[0] == "load") {
        Table t = procs::read(args[1]);
        State st;
        st.btime = procs::bootTime(args[1]);
        double dt = 0;
        if (args.size() >= 5 && args[3] == "--prev") {
            for (auto& [pid, p] : procs::read(args[4])) st.ticks[pid] = p.ticks;
            st.havePrev = true;
            dt = 1.0;
        }
        st.conns = procs::parseSsCounts(readFile(args[1] + "/ss.txt"));
        printf("%s\n", js::dump(load(atoi(args[2].c_str()), t, procs::children(t), st, dt, double(st.btime) + 1000)).c_str());
        return 0;
    }
    if (args.size() >= 3 && args[0] == "names") {
        Table t = procs::read(args[1]);
        js::Value out = js::Value::object();
        for (auto& [app, roots] : matchNames(std::vector<std::string>(args.begin() + 2, args.end()), t, args[1])) {
            js::Value list = js::Value::array();
            for (int r : roots) list.push(r);
            out.set(app, list);
        }
        printf("%s\n", js::dump(out).c_str());
        return 0;
    }
    if (args.size() >= 3 && args[0] == "hypr-commands") {
        js::Value out = js::Value::array();
        for (auto& c : hyprCommands(args[1], args[2], args.size() > 3 ? args[3] : "", args.size() > 4 && args[4] == "floating"))
            out.push(js::Value::array().push(c.lua).push(c.classic).push(c.arg));
        printf("%s\n", js::dump(out).c_str());
        return 0;
    }
    if (args.size() >= 3 && args[0] == "wayfire-calls") {
        js::Value out = js::Value::array();
        for (auto& [m, d] : wayfireCalls(args[1], atoll(args[2].c_str()), args.size() > 3 ? args[3] : "", args.size() > 4 ? atoll(args[4].c_str()) : 1))
            out.push(js::Value::array().push(m).push(d));
        printf("%s\n", js::dump(out).c_str());
        return 0;
    }
    if (args.size() == 5 && args[0] == "may-kill") {
        Table t = procs::read(args[1]);
        printf("%s\n", mayKill(atoi(args[2].c_str()), t, atoi(args[3].c_str()), atoi(args[4].c_str()), args[1]) ? "yes" : "no");
        return 0;
    }
    fprintf(stderr, "usage: zoria-helper scan watch|once BACKEND [APP-ID...] | act BACKEND ACTION ID [ARG] | kill PID\n");
    return 2;
}

}  // namespace scan
