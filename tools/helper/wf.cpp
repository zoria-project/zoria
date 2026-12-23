// wf.cpp — Wayfire IPC (JSON over WAYFIRE_SOCKET, a 4-byte little-endian length before each message). The same
// commands as scripts/wayfire-ipc.py, which the Python tools keep; the shell's resident watchers use this.
//   zoria-helper wf METHOD [JSON] | watch EVENT... | state | state-watch | switch N | front | front-watch
#include "common.hpp"
#include "parts.hpp"

#include <unistd.h>
#include <csignal>
#include <sys/socket.h>
#include <sys/syscall.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>

using namespace helper;

namespace wf {

std::string socketPath() {
    std::string path = env("WAYFIRE_SOCKET");
    if (!path.empty()) return path;
    std::string display = env("WAYLAND_DISPLAY");
    std::string guess = env("XDG_RUNTIME_DIR", "/run/user/" + std::to_string(getuid())) + "/wayfire-" + display + "-.socket";
    return !display.empty() && display.find('/') == std::string::npos && exists(guess) ? guess : "";
}

// SDDM's helper lives in the same logind scope. Leave it alive to reap
// Wayfire and start the greeter. Wayfire handles SIGTERM as a normal shutdown.
static int logout(const std::string& sid) {
    if (env("ZORIA_REAL_SESSION") != "1" || !env("ZORIA_TEST").empty() ||
        sid.empty() || !std::all_of(sid.begin(), sid.end(), [](unsigned char c) { return std::isalnum(c); }) ||
        (!env("XDG_SESSION_ID").empty() && env("XDG_SESSION_ID") != sid)) return 1;

    const int fd = connectUnix(socketPath());
    if (fd < 0) return 1;
    struct ucred peer{};
    socklen_t len = sizeof(peer);
    const bool valid = getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &peer, &len) == 0 &&
                       peer.uid == getuid() && peer.pid > 1;
    close(fd);
    if (!valid) return 1;

    // Hold a stable reference before checking the process and its login.
    const int pidfd = syscall(SYS_pidfd_open, peer.pid, 0);
    if (pidfd < 0) return 1;
    const auto proc = "/proc/" + std::to_string(peer.pid);
    const auto scope = "/session-" + sid + ".scope/";
    const bool own = trim(readFile(proc + "/comm")) == "wayfire" &&
                     (trim(readFile(proc + "/cgroup")) + "/").find(scope) != std::string::npos;
    const bool sent = own && syscall(SYS_pidfd_send_signal, pidfd, SIGTERM, nullptr, 0) == 0;
    close(pidfd);
    return sent ? 0 : 1;
}

static std::string frame(const std::string& body) {
    uint32_t n = uint32_t(body.size());
    std::string out(4, '\0');
    for (int i = 0; i < 4; i++) out[i] = char((n >> (8 * i)) & 0xFF);
    return out + body;
}

static bool readFrame(int fd, std::string& body) {
    std::string head;
    if (!recvExact(fd, head, 4)) return false;
    uint32_t n = 0;
    for (int i = 0; i < 4; i++) n |= uint32_t((unsigned char)head[i]) << (8 * i);
    return recvExact(fd, body, n);
}

js::Value call(const std::string& method, const js::Value& data, bool* ok) {
    if (ok) *ok = false;
    int fd = connectUnix(socketPath());
    if (fd < 0) return {};
    js::Value req = js::Value::object();
    req.set("method", method).set("data", data.isNull() ? js::Value::object() : data);
    std::string body;
    bool good = sendAll(fd, frame(js::dump(req))) && readFrame(fd, body);
    close(fd);
    if (!good) return {};
    bool parsed = false;
    js::Value v = js::parse(body, &parsed);
    if (ok) *ok = parsed;
    return v;
}

// a call whose connection stays open, for what lives as long as it does (a key bound for a moment); -1: refused
int hold(const std::string& method, const js::Value& data) {
    int fd = connectUnix(socketPath());
    if (fd < 0) return -1;
    std::string body;
    if (sendAll(fd, frame(js::dump(js::Value::object().set("method", method).set("data", data)))) && readFrame(fd, body) && js::parse(body)["error"].isNull()) return fd;
    close(fd);
    return -1;
}
bool next(int fd, std::string& body) { return readFrame(fd, body); }

// every event (or only these) as it comes; `each` gets the raw text and says whether to go on
static void watchEvents(const std::vector<std::string>& events, const std::function<bool(const std::string&)>& each) {
    int fd = connectUnix(socketPath());
    if (fd < 0) return;
    js::Value data = js::Value::object();
    if (!events.empty()) {
        js::Value list = js::Value::array();
        for (auto& e : events) list.push(e);
        data.set("events", list);
    }
    js::Value req = js::Value::object();
    req.set("method", "window-rules/events/watch").set("data", data);
    if (!sendAll(fd, frame(js::dump(req)))) { close(fd); return; }
    std::string body;
    while (waitInput(fd) && readFrame(fd, body))          // a shell that loaded anew leaves no watcher behind
        if (!each(body)) break;
    close(fd);
}

static int places() {
    std::string n = env("ZORIA_WORKSPACES");
    if (n.empty()) n = trim(readFile(configHome() + "/zoria/places"));
    try { return n.empty() ? 4 : std::stoi(n); } catch (...) { return 4; }
}

// 'CUR n' and 'COUNT n' over the viewport grid (n = row * width + col + 1), or a switch to workspace n
std::vector<std::string> workspaces(const std::string& action, int n) {
    js::Value outs = call("window-rules/list-outputs", {}, nullptr);
    if (!outs.isArr() || outs.a.empty()) return {"CUR 1", "COUNT 1"};
    js::Value focused = call("window-rules/get-focused-output", {}, nullptr);
    const js::Value* o = &outs.a[0];
    long long fid = focused["info"].isObj() ? focused["info"]["id"].integer(-1) : focused["id"].integer(-1);
    for (auto& x : outs.a) if (x["id"].integer(-2) == fid) o = &x;
    const js::Value& ws = (*o)["workspace"];
    long long gw = std::max(1LL, ws["grid_width"].integer(1));
    if (action == "switch") {
        int k = std::max(1, n) - 1;
        js::Value d = js::Value::object();
        d.set("x", (long long)(k % gw)).set("y", (long long)(k / gw)).set("output-id", (*o)["id"]);
        call("vswitch/set-workspace", d, nullptr);
        return {};
    }
    return {"CUR " + std::to_string(ws["y"].integer() * gw + ws["x"].integer() + 1), "COUNT " + std::to_string(places())};
}

// the toplevels in front of their output, plus the sticky and the minimised ones, as
// [[app-id, title, output, x, y, width, height, minimised, pid, view id], ...] (where it is on its output: the dock steps aside for
// it; ZORIAFS shows the place and the process in win/<id>/geom and pid, -1 when Wayfire does not know it)
std::string front() {
    js::Value outs = call("window-rules/list-outputs", {}, nullptr);
    js::Value views = call("window-rules/list-views", {}, nullptr);
    std::vector<std::pair<std::pair<std::string, std::string>, js::Value>> out;
    for (auto& v : views.a) {
        if (!v.isObj() || v["role"].str() != "toplevel" || (v.has("mapped") && !v["mapped"].truthy())) continue;
        const js::Value* o = nullptr;
        for (auto& x : outs.a) if (x["id"].integer(-2) == v["output-id"].integer(-1)) o = &x;
        bool here = true;
        if (!(v["minimized"].truthy() || v["sticky"].truthy() || !o)) {
            const js::Value& g = v["geometry"];
            double cx = g["x"].num() + g["width"].num() / 2, cy = g["y"].num() + g["height"].num() / 2;
            here = cx >= 0 && cx < (*o)["geometry"]["width"].num() && cy >= 0 && cy < (*o)["geometry"]["height"].num();
        }
        if (!here) continue;
        const js::Value& g = v["geometry"];
        js::Value row = js::Value::array();
        row.push(v["app-id"].str()).push(v["title"].str()).push(o ? (*o)["name"].str() : std::string())
            .push((long long)g["x"].num()).push((long long)g["y"].num()).push((long long)g["width"].num()).push((long long)g["height"].num())
            .push(v["minimized"].truthy()).push(v["pid"].integer(-1)).push(v["id"].integer(-1));
        out.push_back({{v["app-id"].str(), v["title"].str()}, row});
    }
    std::stable_sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.first < b.first; });
    js::Value list = js::Value::array();
    for (auto& p : out) list.push(p.second);
    return js::dump(list);
}

// every toplevel with the workspace it is on, as [[app-id, title, workspace (1.., 0 = on all of them), minimised], ...]:
// the window list (TASKS) says where each window is
std::string everywhere() {
    js::Value outs = call("window-rules/list-outputs", {}, nullptr);
    js::Value views = call("window-rules/list-views", {}, nullptr);
    std::vector<std::pair<std::pair<std::string, std::string>, js::Value>> out;
    for (auto& v : views.a) {
        if (!v.isObj() || v["role"].str() != "toplevel" || (v.has("mapped") && !v["mapped"].truthy())) continue;
        const js::Value* o = nullptr;
        for (auto& x : outs.a) if (x["id"].integer(-2) == v["output-id"].integer(-1)) o = &x;
        long long n = 0;
        if (o && !v["sticky"].truthy()) {
            const js::Value& g = v["geometry"];
            const js::Value& ws = (*o)["workspace"];
            double ow = (*o)["geometry"]["width"].num(), oh = (*o)["geometry"]["height"].num();
            long long gw = std::max(1LL, ws["grid_width"].integer(1)), gh = std::max(1LL, ws["grid_height"].integer(1));
            if (ow > 0 && oh > 0) {
                long long x = std::clamp(ws["x"].integer(0) + (long long)std::floor((g["x"].num() + g["width"].num() / 2.0) / ow), 0LL, gw - 1);
                long long y = std::clamp(ws["y"].integer(0) + (long long)std::floor((g["y"].num() + g["height"].num() / 2.0) / oh), 0LL, gh - 1);
                n = y * gw + x + 1;
            }
        }
        js::Value row = js::Value::array();
        row.push(v["app-id"].str()).push(v["title"].str()).push(n).push(v["minimized"].truthy());
        out.push_back({{v["app-id"].str(), v["title"].str()}, row});
    }
    std::stable_sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.first < b.first; });
    js::Value list = js::Value::array();
    for (auto& p : out) list.push(p.second);
    return js::dump(list);
}

// print produce() now and again after every Wayfire event, whenever it changed
static void watchChanges(const std::function<std::string()>& produce) {
    std::string last;
    auto emit = [&] {
        std::string cur = produce();
        if (cur != last) { printf("%s\n", cur.c_str()); fflush(stdout); last = cur; }
    };
    emit();
    watchEvents({}, [&](const std::string&) { emit(); return true; });
}

static std::string joinLines(const std::vector<std::string>& lines) {
    std::string out;
    for (size_t i = 0; i < lines.size(); i++) out += (i ? "\n" : "") + lines[i];
    return out;
}

// focus a view by app-id and title: switch directly to its viewport if it sits on another workspace, unminimise if needed, and focus it
static int focusView(const std::string& appId, const std::string& title) {
    js::Value outs = call("window-rules/list-outputs", {}, nullptr);
    js::Value views = call("window-rules/list-views", {}, nullptr);
    const js::Value* match = nullptr;
    for (auto& v : views.a) {
        if (!v.isObj() || v["role"].str() != "toplevel" || (v.has("mapped") && !v["mapped"].truthy())) continue;
        if (v["app-id"].str() == appId && v["title"].str() == title) { match = &v; break; }
    }
    if (!match) {
        for (auto& v : views.a) {
            if (!v.isObj() || v["role"].str() != "toplevel" || (v.has("mapped") && !v["mapped"].truthy())) continue;
            if (v["app-id"].str() == appId) { match = &v; break; }
        }
    }
    if (!match) return 1;
    long long vid = (*match)["id"].integer(-1);
    if (vid < 0) return 1;
    const js::Value* o = nullptr;
    for (auto& x : outs.a) if (x["id"].integer(-2) == (*match)["output-id"].integer(-1)) o = &x;
    if (o && !(*match)["minimized"].truthy() && !(*match)["sticky"].truthy()) {
        const js::Value& g = (*match)["geometry"];
        double ow = (*o)["geometry"]["width"].num(), oh = (*o)["geometry"]["height"].num();
        if (ow > 0 && oh > 0) {
            double cx = g["x"].num() + g["width"].num() / 2.0;
            double cy = g["y"].num() + g["height"].num() / 2.0;
            long long dx = (long long)std::floor(cx / ow);
            long long dy = (long long)std::floor(cy / oh);
            if (dx != 0 || dy != 0) {
                const js::Value& ws = (*o)["workspace"];
                long long gw = std::max(1LL, ws["grid_width"].integer(1));
                long long gh = std::max(1LL, ws["grid_height"].integer(1));
                long long tx = std::clamp(ws["x"].integer(0) + dx, 0LL, gw - 1);
                long long ty = std::clamp(ws["y"].integer(0) + dy, 0LL, gh - 1);
                js::Value d = js::Value::object();
                d.set("x", tx).set("y", ty).set("output-id", (*o)["id"]);
                call("vswitch/set-workspace", d, nullptr);
            }
        }
    }
    if ((*match)["minimized"].truthy()) {
        js::Value m = js::Value::object();
        m.set("view_id", vid).set("state", false);
        call("wm-actions/set-minimized", m, nullptr);
    }
    call("window-rules/focus-view", js::Value::object().set("id", vid), nullptr);
    return 0;
}

int main(const std::vector<std::string>& args) {
    if (args.empty()) {
        fprintf(stderr, "usage: zoria-helper wf METHOD [JSON] | watch EVENT... | state | state-watch | switch N | front | front-watch | where | where-watch | focus APP [TITLE]\n");
        return 2;
    }
    const std::string& cmd = args[0];
    if (cmd == "logout") return args.size() == 2 ? logout(args[1]) : 2;
    if (cmd == "state" || cmd == "switch") {
        int n = args.size() > 1 ? atoi(args[1].c_str()) : 1;
        std::string out = joinLines(workspaces(cmd, n));
        if (!out.empty()) printf("%s\n", out.c_str());
        return 0;
    }
    if (cmd == "front") { printf("%s\n", front().c_str()); return 0; }
    if (cmd == "front-watch") { watchChanges(front); return 0; }
    if (cmd == "where") { printf("%s\n", everywhere().c_str()); return 0; }
    if (cmd == "where-watch") { watchChanges(everywhere); return 0; }
    if (cmd == "state-watch") { watchChanges([] { return joinLines(workspaces("state", 0)); }); return 0; }
    if (cmd == "focus") {
        if (args.size() < 2) { fprintf(stderr, "usage: zoria-helper wf focus APP [TITLE]\n"); return 2; }
        return focusView(args[1], args.size() > 2 ? args[2] : "");
    }
    if (cmd == "watch") {
        watchEvents(std::vector<std::string>(args.begin() + 1, args.end()), [](const std::string& body) {
            printf("%s\n", body.c_str());
            fflush(stdout);
            return true;
        });
        return 0;
    }
    bool ok = false;
    js::Value data = args.size() > 1 ? js::parse(args[1]) : js::Value();
    js::Value v = call(cmd, data, &ok);
    if (!ok) { fprintf(stderr, "zoria-helper wf: no answer from Wayfire\n"); return 1; }
    printf("%s\n", js::dump(v).c_str());
    return 0;
}

}  // namespace wf
