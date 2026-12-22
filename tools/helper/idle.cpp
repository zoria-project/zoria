// idle.cpp — keeps swayidle running with the desktop's idle policy (what scripts/labwc-idle.py did, without a Python
// process sitting in every session). Every two seconds it reads the INPUT/POWER settings (~/.config/zoria/labwc.json,
// the same values and limits as scripts/desktop_settings.py) and whether the machine runs on battery, and starts
// swayidle again when the command it should run changed. A settings file it cannot read keeps the running policy.
//   zoria-helper idle                       supervise (stops swayidle when it is stopped)
// Its last timeout, suspend, waits while an app (or your sleep lock) holds logind's "idle" lock, and comes once that is
// let go and nobody has touched anything since. Your own Suspend is not asked about.
//   zoria-helper idle due                   that timeout: suspend now, or note that it is due
//   zoria-helper idle awake                 a key or the mouse: it is not due any more
//   zoria-helper idle --print [POWER-DIR]   the swayidle command, as JSON, once (tests/test_helper.py)
#include "common.hpp"
#include "parts.hpp"

#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <map>
#include "testhooks.hpp"

#include <stdexcept>

using namespace helper;

namespace idle {

struct Field { const char* key; bool isBool; double def, lo, hi; };
static const Field FIELDS[] = {
    {"autoLock", true, 1, 0, 0}, {"lockTimeout", false, 10, 1, 240}, {"lockOnResume", true, 1, 0, 0}, {"screenOff", false, 15, 0, 240},
    {"acSuspend", false, 0, 0, 14400}, {"batterySuspend", false, 900, 0, 14400}, {"lowBatterySuspend", false, 300, 0, 14400}};

// the validated values; false (and why) when one of them is not acceptable
static bool policy(const js::Value& settings, std::map<std::string, double>& v, std::string& why) {
    for (auto& f : FIELDS) {
        if (!settings.has(f.key)) { v[f.key] = f.def; continue; }
        const js::Value& x = settings[f.key];
        if (f.isBool) {
            if (!x.isBool()) { why = std::string(f.key) + ": expected true or false"; return false; }
            v[f.key] = x.b ? 1 : 0;
        } else {
            if (!x.isNum() || !std::isfinite(x.n)) { why = std::string(f.key) + ": expected a finite number"; return false; }
            if (x.n != std::floor(x.n)) { why = std::string(f.key) + ": expected an integer"; return false; }
            if (x.n < f.lo || x.n > f.hi) { why = std::string(f.key) + ": value outside the supported range"; return false; }
            v[f.key] = x.n;
        }
    }
    return true;
}

static void powerSource(const std::string& root, bool& battery, bool& low) {
    battery = low = false;
    for (auto& dev : listDir(root)) {
        std::string status;
        if (!readFile(root + "/" + dev + "/status", status) || trim(status) != "Discharging") continue;
        battery = true;
        std::string cap;
        if (readFile(root + "/" + dev + "/capacity", cap) && !trim(cap).empty())
            try { low = low || std::stoi(trim(cap)) <= 10; } catch (...) {}
    }
}

static std::vector<std::string> commandFor(std::map<std::string, double>& v, bool battery, bool low) {
    std::string lock = shellJoin({"sh", g_root + "/scripts/labwc-lock.sh"});
    std::vector<std::string> cmd = {"swayidle", "-w", "lock", lock};
    long long lockSeconds = v["autoLock"] ? (long long)v["lockTimeout"] * 60 : 0;
    long long suspend = (long long)v[battery && low ? "lowBatterySuspend" : battery ? "batterySuspend" : "acSuspend"];
    long long screenOff = (long long)v["screenOff"] * 60;
    if (lockSeconds) cmd.insert(cmd.end(), {"timeout", std::to_string(lockSeconds), lock});
    if (v["lockOnResume"]) cmd.insert(cmd.end(), {"before-sleep", lock});
    if (screenOff) {                           // the screens go dark, and wake with the first touch of a key or the mouse
        std::string power = shellJoin({"sh", g_root + "/scripts/screen-power.sh"});
        cmd.insert(cmd.end(), {"timeout", std::to_string(screenOff), power + " off", "resume", power + " on"});
    }
    std::string self = shellJoin({g_root + "/bin/zoria-helper", "idle"});
    if (suspend) cmd.insert(cmd.end(), {"timeout", std::to_string(suspend), self + " due", "resume", self + " awake"});
    return cmd;
}

// logind's "idle" lock, held by anyone. When it cannot be asked nothing is held: the machine sleeps as it always did.
static bool held() {
    int status = 0;
    js::Value v = js::parse(run({"busctl", "--system", "--json=short", "--timeout=3", "call", "org.freedesktop.login1", "/org/freedesktop/login1",
                                 "org.freedesktop.login1.Manager", "ListInhibitors"}, 5000, &status));
    if (status != 0) return false;
    for (auto& one : v["data"][size_t(0)].a) {
        if (one[size_t(3)].str() != "block") continue;
        for (auto& what : split(one[size_t(0)].str(), ':')) if (what == "idle") return true;
    }
    return false;
}

static std::string dueFile() {
    std::string dir = env("XDG_RUNTIME_DIR");
    return dir.empty() ? "" : dir + "/zoria-sleep-due";
}

static void suspendWhenFree() {
    std::string due = dueFile();
    bool battery, low;
    powerSource(env("ZORIA_POWER_DIR", "/sys/class/power_supply"), battery, low);
    if (due.empty() || (battery && low) || !held()) {       // almost out of power: no app keeps it up until it dies
        if (!due.empty()) unlink(due.c_str());
        run({"systemctl", "suspend"}, 20000);
    } else if (!exists(due)) writeFileAtomic(due, "");
}

static bool readSettings(js::Value& out, std::string& why) {
    std::string path = configHome() + "/zoria/labwc.json", text;
    if (!readFile(path, text)) { out = js::Value::object(); return true; }
    bool ok = false;
    out = js::parse(text, &ok);
    if (!ok || !out.isObj()) { why = "the settings file is not valid JSON"; return false; }
    return true;
}

static volatile sig_atomic_t g_stop = 0;
static void onStop(int) { g_stop = 1; }

static void stopChild(int& child) {
    if (child <= 0) return;
    kill(child, SIGTERM);
    for (int i = 0; i < 30; i++) {
        if (waitpid(child, nullptr, WNOHANG) == child) { child = -1; return; }
        usleep(100000);
    }
    kill(child, SIGKILL);
    waitpid(child, nullptr, 0);
    child = -1;
}

int main(const std::vector<std::string>& args) {
    if (!args.empty() && args[0] == "--print") {
        js::Value settings;
        std::string why;
        std::map<std::string, double> v;
        if (!readSettings(settings, why) || !policy(settings, v, why)) { fprintf(stderr, "Idle settings: %s\n", why.c_str()); return 1; }
        bool battery, low;
        powerSource(args.size() > 1 ? args[1] : "/sys/class/power_supply", battery, low);
        js::Value out = js::Value::array();
        for (auto& a : commandFor(v, battery, low)) out.push(a);
        printf("%s\n", js::dump(out).c_str());
        return 0;
    }
    if (args.size() == 1 && args[0] == "due") { suspendWhenFree(); return 0; }
    if (args.size() == 1 && args[0] == "awake") { unlink(dueFile().c_str()); return 0; }
    unlink(dueFile().c_str());
    signal(SIGTERM, onStop);
    signal(SIGINT, onStop);
    int child = -1;
    std::vector<std::string> last;
    std::string lastError;
    while (!g_stop) {
        js::Value settings;
        std::string why;
        std::map<std::string, double> v;
        if (readSettings(settings, why) && policy(settings, v, why)) {
            bool battery, low;
            powerSource("/sys/class/power_supply", battery, low);
            auto cmd = commandFor(v, battery, low);
            bool dead = child <= 0 || waitpid(child, nullptr, WNOHANG) == child;
            if (dead) child = -1;
            if (cmd != last || child <= 0) {
                stopChild(child);
                unlink(dueFile().c_str());       // a new swayidle counts from the start
                child = spawn(cmd);
                last = cmd;
            }
            lastError.clear();
        } else if (why != lastError) {         // keep the running policy when the new one cannot be read
            fprintf(stderr, "Idle settings: %s\n", why.c_str());
            lastError = why;
        }
        if (exists(dueFile())) suspendWhenFree();
        for (int i = 0; i < 20 && !g_stop; i++) usleep(100000);
    }
    stopChild(child);
    return 0;
}

}  // namespace idle

// ------------------------------------------------------------------------------------------- tests (testhooks.hpp)
// desktop_settings.idle_policy(settings, on_battery, low_battery): the policy in seconds, or ValueError
namespace {
testhooks::Add dh1("desktop_settings.idle_policy", [](const js::Value& a) {
    std::map<std::string, double> v;
    std::string why;
    if (!idle::policy(a[0].isObj() ? a[0] : js::Value::object(), v, why)) throw std::invalid_argument(why);
    bool battery = a[1].truthy(), low = a[2].truthy();
    long long suspend = (long long)v[battery && low ? "lowBatterySuspend" : battery ? "batterySuspend" : "acSuspend"];
    return js::Value::object()
        .set("lock_seconds", v["autoLock"] ? (long long)v["lockTimeout"] * 60 : 0LL)
        .set("lock_before_sleep", v["lockOnResume"] != 0)
        .set("suspend_seconds", suspend)
        .set("screen_off_seconds", (long long)v["screenOff"] * 60);
});
}  // namespace
