// wf.cpp — Wayfire IPC (JSON over WAYFIRE_SOCKET, a 4-byte little-endian length before each message). The same
// commands as scripts/wayfire-ipc.py, which the Python tools keep; the shell's resident watchers use this.
//   revish-helper wf METHOD [JSON] | watch EVENT... | state | state-watch | switch N | front | front-watch
#include "common.hpp"
#include "parts.hpp"

#include <unistd.h>

#include <algorithm>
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
    while (readFrame(fd, body))
        if (!each(body)) break;
    close(fd);
}

static int places() {
    std::string n = env("REVISH_WORKSPACES");
    if (n.empty()) n = trim(readFile(configHome() + "/revish/places"));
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
// [[app-id, title, output, x, y, width, height, minimised], ...] (where it is on its output: the dock steps aside for it)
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
            .push(v["minimized"].truthy());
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

int main(const std::vector<std::string>& args) {
    if (args.empty()) {
        fprintf(stderr, "usage: revish-helper wf METHOD [JSON] | watch EVENT... | state | state-watch | switch N | front | front-watch\n");
        return 2;
    }
    const std::string& cmd = args[0];
    if (cmd == "state" || cmd == "switch") {
        int n = args.size() > 1 ? atoi(args[1].c_str()) : 1;
        std::string out = joinLines(workspaces(cmd, n));
        if (!out.empty()) printf("%s\n", out.c_str());
        return 0;
    }
    if (cmd == "front") { printf("%s\n", front().c_str()); return 0; }
    if (cmd == "front-watch") { watchChanges(front); return 0; }
    if (cmd == "state-watch") { watchChanges([] { return joinLines(workspaces("state", 0)); }); return 0; }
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
    if (!ok) { fprintf(stderr, "revish-helper wf: no answer from Wayfire\n"); return 1; }
    printf("%s\n", js::dump(v).c_str());
    return 0;
}

}  // namespace wf
