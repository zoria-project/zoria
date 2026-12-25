// alerts.cpp — `zoria-helper alerts`: what the critical warnings watch (services/Alerts.qml) and SysMon does not already
// know, read once a minute. One JSON object:
//
//   {"disks": [{"path", "used", "total"}],                  the root and /home (when it is a file system of its own)
//    "smart": [{"device", "model", "reason"}],              drives that report they are failing (UDisks2, no root needed)
//    "smartAvailable": bool,
//    "oomKills": N, "oomVictim": "name",                    the kernel's out-of-memory kills since boot (/proc/vmstat)
//    "failed": {"system": [unit…], "user": [unit…]}}        services in the failed state
//
// Nothing here needs root, writes anything or waits long: each probe gives up after a few seconds and says nothing then.
// For the tests: ZORIA_ALERTS_MOUNTS (comma-separated paths) and ZORIA_ALERTS_VMSTAT (a file) stand in for the machine's;
// busctl, systemctl and journalctl are whatever PATH finds.
#include "common.hpp"
#include "json.hpp"
#include "testhooks.hpp"

#include <sys/stat.h>
#include <sys/statvfs.h>

#include <cstdio>
#include <string>
#include <vector>

using namespace helper;

namespace alerts {

static js::Value disk(const std::string& path) {
    struct statvfs s;
    if (statvfs(path.c_str(), &s) != 0 || s.f_blocks == 0) return js::Value();
    double total = double(s.f_blocks) * s.f_frsize, avail = double(s.f_bavail) * s.f_frsize, free = double(s.f_bfree) * s.f_frsize;
    // as df counts it: what is in use against what an ordinary user can have (the root reserve left out)
    double used = total - free, usable = used + avail;
    return js::Value::object().set("path", path).set("used", usable > 0 ? used / usable : 0.0).set("total", total).set("free", avail);
}

static js::Value disks() {
    js::Value out = js::Value::array();
    std::string mounts = env("ZORIA_ALERTS_MOUNTS");
    if (!mounts.empty()) {
        for (auto& p : split(mounts, ',')) if (!p.empty()) { js::Value d = disk(p); if (!d.isNull()) out.push(d); }
        return out;
    }
    struct stat root, home;
    struct statvfs rs, hs;
    js::Value r = disk("/");
    if (!r.isNull()) out.push(r);
    // /home only when it is space of its own: a btrfs subvolume has a device number of its own but shares the pool
    if (stat("/", &root) == 0 && stat("/home", &home) == 0 && root.st_dev != home.st_dev && statvfs("/", &rs) == 0 &&
        statvfs("/home", &hs) == 0 && !(rs.f_blocks == hs.f_blocks && rs.f_bfree == hs.f_bfree)) {
        js::Value h = disk("/home");
        if (!h.isNull()) out.push(h);
    }
    return out;
}

// busctl's JSON of UDisks2's GetManagedObjects: {"type": …, "data": [{path: {interface: {property: {"type", "data"}}}}]}
static const js::Value& prop(const js::Value& iface, const char* name) { return iface[name]["data"]; }

js::Value smartFrom(const js::Value& reply) {
    js::Value out = js::Value::array();
    const js::Value& objects = reply["data"].isArr() && !reply["data"].a.empty() ? reply["data"][size_t(0)] : reply["data"];
    if (!objects.isObj()) return out;
    for (auto& [path, ifaces] : objects.o) {
        const js::Value& drive = ifaces["org.freedesktop.UDisks2.Drive"];
        std::string model = trim(prop(drive, "Model").str());
        if (model.empty()) model = trim(prop(drive, "Id").str());
        if (model.empty()) model = baseName(path);
        const js::Value& ata = ifaces["org.freedesktop.UDisks2.Drive.Ata"];
        if (ata.isObj() && prop(ata, "SmartFailing").truthy())
            out.push(js::Value::object().set("device", path).set("model", model).set("reason", "SMART says the drive is failing"));
        const js::Value& nvme = ifaces["org.freedesktop.UDisks2.NVMe.Controller"];
        if (nvme.isObj()) {
            const js::Value& warn = prop(nvme, "SmartCriticalWarning");
            if (warn.isArr() && !warn.a.empty()) {
                std::string why;
                for (auto& w : warn.a) why += (why.empty() ? "" : ", ") + w.str();
                out.push(js::Value::object().set("device", path).set("model", model).set("reason", "critical warning: " + why));
            }
        }
    }
    return out;
}

static js::Value smart(bool& available) {
    int status = 1;
    std::string text = run({"busctl", "--system", "--json=short", "call", "org.freedesktop.UDisks2", "/org/freedesktop/UDisks2",
                            "org.freedesktop.DBus.ObjectManager", "GetManagedObjects"}, 4000, &status);
    bool ok = false;
    js::Value reply = status == 0 ? js::parse(text, &ok) : js::Value();
    available = status == 0 && ok;
    return available ? smartFrom(reply) : js::Value::array();
}

static long long oomKills() {
    std::string text;
    if (!readFile(env("ZORIA_ALERTS_VMSTAT", "/proc/vmstat"), text)) return -1;
    for (auto& line : split(text, '\n')) {
        auto w = splitWs(line);
        if (w.size() == 2 && w[0] == "oom_kill") return atoll(w[1].c_str());
    }
    return -1;
}

// the last process the kernel killed, when its log can be read ("Out of memory: Killed process 1234 (name) …")
static std::string oomVictim() {
    int status = 1;
    std::string text = systemd() ? run({"journalctl", "-k", "-o", "cat", "--no-pager", "-n", "400", "-g", "Killed process"}, 3000, &status)
                                 : run({"dmesg"}, 3000, &status);       // may be root's to read: then no name is given
    std::string name;
    for (auto& line : split(text, '\n')) {
        size_t open = line.find("Killed process"), a = line.find('(', open), b = line.find(')', a == std::string::npos ? 0 : a);
        if (open != std::string::npos && a != std::string::npos && b != std::string::npos) name = line.substr(a + 1, b - a - 1);
    }
    return name;
}

// A scope is no service: it is a program somebody started (an application, a test under systemd-run), and "failed" there
// means it was killed, most often for memory, which has a warning of its own.
static bool isScope(const std::string& unit) { return unit.size() > 6 && unit.compare(unit.size() - 6, 6, ".scope") == 0; }

// what OpenRC calls crashed: a service that should run and does not
static js::Value crashed(bool user) {
    js::Value out = js::Value::array();
    int status = 1;
    std::vector<std::string> argv = {sbin("rc-status")};
    if (user) argv.push_back("--user");
    argv.push_back("--crashed");
    for (auto& line : split(run(argv, 4000, &status), '\n')) {
        auto w = splitWs(line);
        if (status == 0 && w.size() == 1) out.push(w[0]);
    }
    return out;
}

static js::Value failedUnits(bool user) {
    if (!systemd()) return crashed(user);
    std::vector<std::string> argv = {"systemctl"};
    if (user) argv.push_back("--user");
    argv.insert(argv.end(), {"--failed", "--no-legend", "--plain", "--no-pager"});
    int status = 1;
    std::string text = run(argv, 4000, &status);
    js::Value out = js::Value::array();
    for (auto& line : split(text, '\n')) {
        auto w = splitWs(line);
        std::string unit = !w.empty() && w[0] != "●" ? w[0] : w.size() > 1 ? w[1] : "";
        if (!unit.empty() && !isScope(unit)) out.push(unit);
    }
    return out;
}

int main(const std::vector<std::string>&) {
    bool smartOk = false;
    long long kills = oomKills();
    js::Value out = js::Value::object()
        .set("disks", disks())
        .set("smart", smart(smartOk))
        .set("smartAvailable", smartOk)
        .set("oomKills", kills)
        .set("oomVictim", kills > 0 ? oomVictim() : std::string())
        .set("failed", js::Value::object().set("system", failedUnits(false)).set("user", failedUnits(true)));
    printf("%s\n", js::dump(out).c_str());
    return 0;
}

// --------------------------------------------------------------------------------------- tests (testhooks.hpp)
static testhooks::Add h1("alerts.smart_from", [](const js::Value& a) { return smartFrom(a[0]); });

}  // namespace alerts
