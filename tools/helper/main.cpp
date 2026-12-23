// zoria-helper — ZORIA's small resident helper, in C++ (no runtime of its own to load): the window scanner, SONAR,
// Wayfire's IPC and the idle supervisor. Built by scripts/build-helper.sh into bin/ (the package: /usr/lib/zoria).
//   zoria-helper scan …   window places and loads, window actions          (tools/helper/scan.cpp)
//   zoria-helper sonar …  connections, listeners, firewall, new hosts      (sonar.cpp)
//   zoria-helper jobs     builds and virtual machines running now          (jobs.cpp)
//   zoria-helper wf …     Wayfire IPC: calls, events, workspaces, front     (wf.cpp)
//   zoria-helper idle     swayidle with the desktop's idle policy           (idle.cpp)
//   zoria-helper agenda   your events from local calendars                  (agenda.cpp)
//   zoria-helper find     files by their names, for the launcher            (find.cpp)
//   zoria-helper carry    what lies under a file carried out of it          (carry.cpp)
#include "apps.hpp"
#include "common.hpp"
#include "parts.hpp"
#include "testhooks.hpp"
#include "adapters/adapters.hpp"
#include "install.hpp"
#include "kde.hpp"
#include "labwc.hpp"
#include "palette.hpp"
#include "profile.hpp"
#include "settings.hpp"
#include "term.hpp"

#include <signal.h>
#include <unistd.h>

#include <climits>
#include <cstdio>

using namespace helper;
int lavaLamp(const std::vector<std::string>& args);

static std::string parentOf(const std::string& path) {
    auto p = path.rfind('/');
    return p == std::string::npos ? "." : p == 0 ? "/" : path.substr(0, p);
}

// "a/./b/../c" -> "a/c", without asking the file system (links stay as they were named)
static std::string normal(const std::string& path) {
    std::vector<std::string> parts;
    for (auto& p : split(path, '/')) {
        if (p.empty() || p == ".") continue;
        if (p == ".." && !parts.empty()) parts.pop_back();
        else if (p != "..") parts.push_back(p);
    }
    std::string out;
    for (auto& p : parts) out += "/" + p;
    return out.empty() ? "/" : out;
}

int main(int argc, char** argv) {
    signal(SIGPIPE, SIG_IGN);
    // the checkout (or /usr/share/zoria): the parent of the bin/ this was started from, as it was named (the package
    // links /usr/share/zoria/bin to /usr/lib/zoria, so the link is not followed)
    g_root = env("ZORIA_ROOT");
    if (g_root.empty()) {
        std::string self = argv[0];
        if (self.find('/') == std::string::npos) {
            char buf[PATH_MAX];
            ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
            self = n > 0 ? std::string(buf, size_t(n)) : "./bin/zoria-helper";
        }
        if (self[0] != '/') {
            char cwd[PATH_MAX];
            if (getcwd(cwd, sizeof cwd)) self = std::string(cwd) + "/" + self;
        }
        g_root = parentOf(parentOf(normal(self)));
        // started as /usr/lib/zoria/zoria-helper itself (not through the bin/ link): the package's shell lives elsewhere
        if (!exists(g_root + "/shell.qml") && exists("/usr/share/zoria/shell.qml")) g_root = "/usr/share/zoria";
    }
    std::vector<std::string> args(argv + 1, argv + argc);
    if (args.empty()) {
        fprintf(stderr, "usage: zoria-helper scan|sonar|wf|idle …\n");
        return 2;
    }
    std::string part = args[0];
    args.erase(args.begin());
    if (part == "testcall") return testhooks::main(args);         // the test suite's way in (testhooks.hpp)
    if (part == "scan") return scan::main(args);
    if (part == "alerts") return alerts::main(args);
    if (part == "sonar") return sonar::main(args);
    if (part == "jobs") return jobs::main(args);
    if (part == "wf") return wf::main(args);
    if (part == "idle") return idle::main(args);
    if (part == "bus-watch") return bus::main(args);
    if (part == "paste") return paste::main(args);
    if (part == "type") return paste::type(args);
    if (part == "styx") return styx::main(args);
    if (part == "agenda") return agenda::main(args);
    if (part == "find") return finder::main(args);
    if (part == "carry") return carry::main(args);
    if (part == "sched") return sched::main(args);
    if (part == "plugins") return plugins::main(args);
    if (part == "shell-icons") return shellicons::main(args);
    if (part == "keyboard") return keyboard::main(args);
    if (part == "kwin-desktops") return kwindesktops::main(args);
    if (part == "displays") return displays::main(args);
    if (part == "diag") return diag::main(args);
    if (part == "netmap") return netmap::main(args);
    if (part == "webapp") return webapp::main(args);
    if (part == "sync-live") return synclive::main(args);     // a running checkout brought up to this one (scripts/sync-live.sh)
    if (part == "adapter") return adapter::main(args);
    if (part == "apply") return applier::main(args);
    if (part == "lavalamp") return lavaLamp(args);
    if (part == "terminal") return term::main(args);
    if (part == "profile") return profile::main(args);
    if (part == "labwc") return labwc::main(args);
    if (part == "input") return nativeinput::main(args);
    if (part == "palette") return palette::main(args);
    if (part == "install") return installer::main(args);
    if (part == "tui") return tui::main(args);               // one full-screen page of choices (install.sh)
    if (part == "kde-cleanup") return kde::cleanupMain(args);
    if (part == "icon-themes") return kde::iconThemesMain(args);
    if (part == "app-entries") return appentries::main(args);
    if (part == "system") return syssettings::main(args);
    if (part == "apps") return defaultapps::main(args);
    if (part == "tapps") return tapps::main(args);            // terminal programs as applications (Settings → Terminal apps)
    if (part == "consents") return consents::main(args);      // what apps were allowed or denied (Settings → Permissions)
    if (part == "mono-theme") return icons::main(args);
    if (part == "icons") return icons::resolveMain(args);
    fprintf(stderr, "zoria-helper: no part called %s\n", part.c_str());
    return 2;
}
