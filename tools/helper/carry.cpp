// carry.cpp — while a file is carried out of the launcher (modules/launcher/Carry.qml; the user, 2026-12-22). The programs see
// the drag; the shell, whose window lets everything through meanwhile, does not. So it asks the compositor:
//   zoria-helper carry hyprland|wayfire     a line of JSON whenever it changes, a dozen looks a second:
//                                           {"output", "x", "y", "window": {"app", "title", "x", "y", "w", "h"} or null}
//                                           and {"esc": true} when Esc is pressed. It ends when stdin does.
// Esc: Hyprland ends a drag itself. Wayfire keeps the keys from every program meanwhile, so the key is bound for this long only;
// the binding goes with the connection, however this ends.
// Test hook (tests/test_helper.py): under hyprland|wayfire X Y < JSON   what lies at that point, of the lists given
#include "common.hpp"
#include "parts.hpp"

#include <poll.h>
#include <unistd.h>

#include <cstdio>

using namespace helper;

namespace scan {
js::Value hyprWindows(const js::Value& clients, const js::Value& monitors);
js::Value wayfireWindows(const js::Value& views, const js::Value& outputs);
}

namespace carry {

// the output the point is on, the point in it, and the window that lies over all others there
js::Value under(double x, double y, const js::Value& outputs, const js::Value& windows) {
    js::Value out = js::Value::object(), hit;
    out.set("output", "").set("x", 0).set("y", 0).set("window", nullptr);
    for (auto& o : outputs.a) {
        const bool wf = o["geometry"].isObj();
        const js::Value& g = wf ? o["geometry"] : o;
        const double sc = !wf && o["scale"].num(1) > 0 ? o["scale"].num(1) : 1;
        const double px = x - g["x"].num(), py = y - g["y"].num();
        double w = g["width"].num() / sc, h = g["height"].num() / sc;
        if (!wf && o["transform"].integer() % 2) std::swap(w, h);
        if (px < 0 || py < 0 || px >= w || py >= h) continue;
        const std::string name = o["name"].str();
        out.set("output", name).set("x", px).set("y", py);
        const js::Value* best = nullptr;
        for (auto& v : windows.a)
            if (v["output"].str() == name && px >= v["x"].num() && py >= v["y"].num() && px < v["x"].num() + v["w"].num() && py < v["y"].num() + v["h"].num()
                && (!best || v["front"].integer() < (*best)["front"].integer())) best = &v;
        if (best) {
            hit = js::Value::object();
            for (const char* k : {"app", "title", "x", "y", "w", "h"}) hit.set(k, (*best)[k]);
            out.set("window", hit);
        }
        break;
    }
    return out;
}

static js::Value look(bool hyprland) {
    if (hyprland) {
        const js::Value monitors = hypr::json("monitors"), at = hypr::json("cursorpos");
        return under(at["x"].num(-1), at["y"].num(-1), monitors, scan::hyprWindows(hypr::json("clients"), monitors));
    }
    const js::Value outputs = wf::call("window-rules/list-outputs", {}, nullptr), at = wf::call("window-rules/get_cursor_position", {}, nullptr);
    return under(at["pos"]["x"].num(-1), at["pos"]["y"].num(-1), outputs, scan::wayfireWindows(wf::call("window-rules/list-views", {}, nullptr), outputs));
}

int main(const std::vector<std::string>& args) {
    if (args.size() == 4 && args[0] == "under") {
        const js::Value in = js::parse(readStdin());
        const bool h = args[1] == "hyprland";
        const js::Value outputs = in[h ? "monitors" : "outputs"], windows = h ? scan::hyprWindows(in["clients"], outputs) : scan::wayfireWindows(in["views"], outputs);
        printf("%s\n", js::dump(under(atof(args[2].c_str()), atof(args[3].c_str()), outputs, windows)).c_str());
        return 0;
    }
    if (args.size() != 1 || (args[0] != "hyprland" && args[0] != "wayfire")) return 2;
    const bool hyprland = args[0] == "hyprland";
    int keys = -1;
    if (!hyprland) keys = wf::hold("command/register-binding", js::Value::object().set("binding", "KEY_ESC"));
    std::string said;
    while (true) {
        const std::string now = js::dump(look(hyprland));
        if (now != said && (printf("%s\n", now.c_str()) < 0 || fflush(stdout) != 0)) break;
        said = now;
        pollfd p[2] = {{0, POLLIN, 0}, {keys, POLLIN, 0}};              // a negative one is passed over
        if (poll(p, 2, 80) <= 0) continue;
        if (p[1].revents) {
            std::string body;
            if (!wf::next(keys, body)) { close(keys); keys = -1; }
            else if (js::parse(body)["event"].str() == "command-binding") { printf("{\"esc\":true}\n"); fflush(stdout); }
        }
        char buf[64];
        if (p[0].revents && read(0, buf, sizeof buf) <= 0) break;
    }
    if (keys >= 0) close(keys);
    return 0;
}

}  // namespace carry
