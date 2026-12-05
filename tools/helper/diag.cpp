// diag.cpp — one snapshot of the machine's health, for the admin panel's DIAGNOSTICS (services/Diag.qml, CatDiag.qml).
//   revish-helper diag [--text]     JSON, or the ASCII page (with a minute of history kept in $XDG_RUNTIME_DIR)
// No root: /proc, /sys (hwmon, cpufreq, power_supply, drm) and nvidia-smi when there is one.
#include "common.hpp"
#include "parts.hpp"

#include <sys/utsname.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <regex>

using namespace helper;

namespace diag {

static std::string rd(const std::string& p, const std::string& def = "") { std::string s; return readFile(p, s) ? trim(s) : def; }
static js::Value num(const std::string& p, double scale = 1.0) {
    std::string s;
    if (!readFile(p, s)) return {};
    s = trim(s);
    char* end = nullptr;
    double v = strtod(s.c_str(), &end);
    if (s.empty() || end == s.c_str()) return {};
    return js::Value(v / scale);
}
static std::vector<std::string> glob(const std::string& dir, const std::string& prefix, const std::string& suffix = "") {
    std::vector<std::string> out;
    for (auto& n : listDir(dir)) if (startsWith(n, prefix) && endsWith(n, suffix) && n.size() >= prefix.size() + suffix.size()) out.push_back(dir + "/" + n);
    std::sort(out.begin(), out.end());
    return out;
}
static double r3(double v) { return std::round(v * 1000) / 1000; }

static std::vector<std::pair<long long, long long>> cpuTimes() {
    std::vector<std::pair<long long, long long>> out;
    for (auto& line : split(readFile("/proc/stat"), '\n')) {
        if (line.size() > 3 && startsWith(line, "cpu") && isdigit((unsigned char)line[3])) {
            auto f = splitWs(line);
            long long idle = 0, total = 0;
            for (size_t i = 1; i < f.size(); i++) { long long v = atoll(f[i].c_str()); total += v; if (i == 4 || i == 5) idle += v; }
            out.push_back({idle, total});
        }
    }
    return out;
}

static js::Value cpu() {
    auto a = cpuTimes();
    usleep(250000);
    auto b = cpuTimes();
    js::Value cores = js::Value::array();
    for (size_t i = 0; i < a.size() && i < b.size(); i++) {
        long long dt = b[i].second - a[i].second;
        double use = dt > 0 ? double(dt - (b[i].first - a[i].first)) / dt : 0.0;
        std::string base = "/sys/devices/system/cpu/cpu" + std::to_string(i) + "/cpufreq";
        js::Value c = js::Value::object();
        cores.push(c.set("id", (long long)i).set("use", r3(std::max(0.0, use))).set("mhz", num(base + "/scaling_cur_freq", 1000)).set("max", num(base + "/scaling_max_freq", 1000)));
    }
    std::string model;
    for (auto& line : split(readFile("/proc/cpuinfo"), '\n'))
        if (startsWith(line, "model name")) { model = trim(line.substr(line.find(':') + 1)); break; }
    model = std::regex_replace(model, std::regex("\\s+"), " ");
    js::Value load = js::Value::array();
    auto l = splitWs(rd("/proc/loadavg"));
    for (size_t i = 0; i < 3 && i < l.size(); i++) load.push(l[i]);
    long long throttle = 0;
    for (auto& c : glob("/sys/devices/system/cpu", "cpu"))
        throttle += atoll(rd(c + "/thermal_throttle/core_throttle_count", "0").c_str());
    js::Value out = js::Value::object();
    return out.set("model", model).set("cores", cores).set("governor", rd("/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor"))
              .set("epp", rd("/sys/devices/system/cpu/cpu0/cpufreq/energy_performance_preference")).set("load", load).set("throttle", throttle);
}

static void hwmon(js::Value& temps, js::Value& fans) {
    temps = js::Value::array();
    fans = js::Value::array();
    for (auto& h : glob("/sys/class/hwmon", "hwmon")) {
        std::string name = rd(h + "/name", "?");
        for (auto& t : glob(h, "temp", "_input")) {
            std::string idx = t.substr(h.size() + 5, t.size() - h.size() - 5 - 6);
            js::Value v = num(t, 1000);
            if (v.isNull() || v.n <= 0 || v.n > 150) continue;
            js::Value high = num(h + "/temp" + idx + "_max", 1000);
            if (high.isNull() || high.n == 0) high = num(h + "/temp" + idx + "_crit", 1000);
            js::Value e = js::Value::object();
            temps.push(e.set("chip", name).set("label", rd(h + "/temp" + idx + "_label", "temp" + idx)).set("c", std::round(v.n * 10) / 10).set("high", high));
        }
        for (auto& f : glob(h, "fan", "_input")) {
            std::string idx = f.substr(h.size() + 4, f.size() - h.size() - 4 - 6);
            js::Value v = num(f);
            if (v.isNull()) continue;
            js::Value e = js::Value::object();
            fans.push(e.set("chip", name).set("label", rd(h + "/fan" + idx + "_label", "fan" + idx)).set("rpm", (long long)v.n).set("max", num(h + "/fan" + idx + "_max")));
        }
    }
}

static bool which(const std::string& prog) {
    for (auto& d : split(env("PATH", "/usr/bin:/bin"), ':')) if (!d.empty() && access((d + "/" + prog).c_str(), X_OK) == 0) return true;
    return false;
}

static js::Value gpus() {
    js::Value out = js::Value::array();
    if (which("nvidia-smi")) {
        std::string text = run({"nvidia-smi", "--query-gpu=name,temperature.gpu,utilization.gpu,memory.used,memory.total,power.draw,fan.speed,pstate",
                                "--format=csv,noheader,nounits"}, 3000);
        for (auto& line : split(trim(text), '\n')) {
            if (trim(line).empty()) continue;
            std::vector<std::string> p;
            for (auto& x : split(line, ',')) p.push_back(trim(x));
            auto f = [&](size_t i) -> js::Value { if (i >= p.size()) return {}; char* e; double v = strtod(p[i].c_str(), &e); return e == p[i].c_str() ? js::Value() : js::Value(v); };
            js::Value g = js::Value::object();
            out.push(g.set("vendor", "nvidia").set("name", p.empty() ? "" : p[0]).set("c", f(1)).set("use", f(2).num(0) / 100)
                      .set("memUsed", f(3).num(0) * 1048576).set("memTotal", f(4).num(0) * 1048576).set("watts", f(5)).set("fan", f(6))
                      .set("state", p.size() > 7 ? p[7] : ""));
        }
    }
    for (auto& card : glob("/sys/class/drm", "card")) {
        std::string tail = card.substr(card.rfind('/') + 5);
        if (tail.size() != 1 || !isdigit((unsigned char)tail[0])) continue;      // card0 .. card9, not card0-HDMI-A-1
        std::string dev = card + "/device";
        js::Value busy = num(dev + "/gpu_busy_percent");
        if (busy.isNull()) continue;                    // intel/nvidia expose nothing useful here
        auto hw = glob(dev + "/hwmon", "hwmon");
        js::Value c = hw.empty() ? js::Value() : num(hw[0] + "/temp1_input", 1000);
        js::Value watts;
        if (!hw.empty()) { watts = num(hw[0] + "/power1_average", 1e6); if (watts.isNull() || watts.n == 0) watts = num(hw[0] + "/power1_input", 1e6); }
        std::string v = rd(dev + "/vendor");
        js::Value g = js::Value::object();
        out.push(g.set("vendor", v == "0x1002" ? "amd" : v == "0x8086" ? "intel" : "gpu").set("name", baseName(card)).set("c", c).set("use", busy.n / 100)
                  .set("memUsed", num(dev + "/mem_info_vram_used")).set("memTotal", num(dev + "/mem_info_vram_total")).set("watts", watts)
                  .set("fan", nullptr).set("state", rd(dev + "/power_dpm_force_performance_level")));
    }
    return out;
}

static js::Value battery() {
    for (auto& b : glob("/sys/class/power_supply", "BAT")) {
        js::Value full = num(b + "/energy_full"); if (full.isNull() || full.n == 0) full = num(b + "/charge_full");
        js::Value design = num(b + "/energy_full_design"); if (design.isNull() || design.n == 0) design = num(b + "/charge_full_design");
        js::Value power = num(b + "/power_now", 1e6);
        if (power.isNull()) {
            js::Value cur = num(b + "/current_now", 1e6), volt = num(b + "/voltage_now", 1e6);
            if (!cur.isNull() && !volt.isNull()) power = js::Value(cur.n * volt.n);
        }
        js::Value out = js::Value::object();
        return out.set("name", baseName(b)).set("pct", num(b + "/capacity")).set("status", rd(b + "/status"))
                  .set("health", !full.isNull() && full.n && !design.isNull() && design.n ? js::Value(r3(full.n / design.n)) : js::Value())
                  .set("cycles", num(b + "/cycle_count")).set("watts", power.isNull() ? js::Value() : js::Value(std::round(power.n * 100) / 100))
                  .set("model", rd(b + "/model_name"));
    }
    return {};
}

static js::Value memory() {
    std::map<std::string, long long> m;
    for (auto& line : split(rd("/proc/meminfo"), '\n')) {
        auto c = line.find(':');
        if (c == std::string::npos) continue;
        auto f = splitWs(line.substr(c + 1));
        if (!f.empty()) m[line.substr(0, c)] = atoll(f[0].c_str()) * 1024;
    }
    js::Value zram = js::Value::array();
    for (auto& z : glob("/sys/block", "zram")) {
        auto mm = splitWs(rd(z + "/mm_stat"));
        if (mm.size() >= 3) zram.push(js::Value::object().set("orig", atoll(mm[0].c_str())).set("compr", atoll(mm[1].c_str())));
    }
    js::Value out = js::Value::object();
    return out.set("total", m["MemTotal"]).set("avail", m["MemAvailable"]).set("swapTotal", m["SwapTotal"]).set("swapFree", m["SwapFree"]).set("zram", zram);
}

// ---------------------------------------------------------------------------------------------------------- the page
static size_t width(const std::string& s) { size_t n = 0; for (unsigned char c : s) if ((c & 0xC0) != 0x80) n++; return n; }
static std::string cut(const std::string& s, size_t n) {         // the first n characters (not bytes)
    size_t chars = 0, i = 0;
    for (; i < s.size(); i++) { if ((((unsigned char)s[i]) & 0xC0) != 0x80) { if (chars == n) break; chars++; } }
    return s.substr(0, i);
}
static std::string padRight(const std::string& s, size_t n) { std::string o = s; for (size_t w = width(s); w < n; w++) o += ' '; return o; }
static std::string fmt(const char* f, double v) { char b[64]; snprintf(b, sizeof b, f, v); return b; }

static std::string bar(double v, int w, double lo = 0, double hi = 1) {
    double t = hi > lo ? (v - lo) / (hi - lo) : 0.0;
    t = std::max(0.0, std::min(1.0, t));
    int n = int(std::nearbyint(t * w));
    return "[" + std::string(n, '|') + [&] { std::string s; for (int i = n; i < w; i++) s += "·"; return s; }() + "]";
}
static std::string spark(const std::vector<double>& vals, double hi = 0) {
    static const char* SPARK[] = {" ", "▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"};
    if (vals.empty()) return "";
    double top = hi > 0 ? hi : std::max(*std::max_element(vals.begin(), vals.end()), 1e-9);
    std::string out;
    for (double x : vals) out += SPARK[std::min(8, std::max(0, int(std::nearbyint(x / top * 8))))];
    return out;
}
static std::string gb(double b) { return b ? fmt("%.1fG", b / 1073741824) : "—"; }

static std::string text(const js::Value& d) {
    std::string state = env("XDG_RUNTIME_DIR", "/tmp") + "/revish-diag.json";
    js::Value hist = js::parse(readFile(state));
    std::vector<double> hcpu, htemp;
    for (auto& v : hist["cpu"].a) hcpu.push_back(v.num());
    for (auto& v : hist["temp"].a) htemp.push_back(v.num());
    const auto& cores = d["cpu"]["cores"].a;
    double avg = 0;
    for (auto& c : cores) avg += c["use"].num();
    if (!cores.empty()) avg /= cores.size();
    double hot = 0;
    for (auto& t : d["temps"].a) hot = std::max(hot, t["c"].num());
    hcpu.push_back(avg); htemp.push_back(hot);
    if (hcpu.size() > 60) hcpu.erase(hcpu.begin(), hcpu.end() - 60);
    if (htemp.size() > 60) htemp.erase(htemp.begin(), htemp.end() - 60);
    js::Value save = js::Value::object(), a = js::Value::array(), b = js::Value::array();
    for (double v : hcpu) a.push(v);
    for (double v : htemp) b.push(v);
    writeFileAtomic(state, js::dump(save.set("cpu", a).set("temp", b)));

    long long up = (long long)d["uptime"].num();
    std::vector<std::string> L;
    std::string profile = d["profile"].str();
    L.push_back(" " + d["host"].str() + "  ·  " + d["kernel"].str() + "  ·  up " + std::to_string(up / 86400) + "d " + std::to_string(up % 86400 / 3600) + "h " +
                std::to_string(up % 3600 / 60) + "m" + (profile.empty() ? "" : "  ·  profile " + profile));
    std::string rule = " ";
    for (int i = 0; i < 88; i++) rule += "═";
    L.push_back(rule);
    const js::Value& c = d["cpu"];
    L.push_back(" CPU  " + c["model"].str());
    std::string load;
    for (auto& x : c["load"].a) load += (load.empty() ? "" : " ") + x.str();
    L.push_back("      load " + load + (c["governor"].str().empty() ? "" : "  ·  gov " + c["governor"].str()) + (c["epp"].str().empty() ? "" : "  ·  epp " + c["epp"].str()) +
                (c["throttle"].integer() ? "  ·  THROTTLED " + std::to_string(c["throttle"].integer()) + "x" : ""));
    L.push_back("      avg " + fmt("%5.1f", avg * 100) + "%  " + spark(hcpu, 1.0));
    for (size_t i = 0; i < cores.size(); i += 2) {
        std::string row = "      ";
        for (size_t k = i; k < i + 2 && k < cores.size(); k++) {
            const js::Value& co = cores[k];
            std::string mhz = co["mhz"].isNull() || co["mhz"].n == 0 ? "     " : fmt("%4.1f", co["mhz"].n / 1000) + "G";
            char id[16];
            snprintf(id, sizeof id, "C%02lld", co["id"].integer());
            row += (k > i ? "    " : "") + std::string(id) + " " + bar(co["use"].num(), 20) + " " + fmt("%4.0f", co["use"].num() * 100) + "% " + mhz;
        }
        L.push_back(row);
    }
    L.push_back("");
    L.push_back(" THERMAL  hottest " + fmt("%.0f", hot) + "°C  " + spark(htemp, 105));
    if (d["temps"].a.empty()) L.push_back("      no hwmon temperature sensors");
    for (auto& t : d["temps"].a) {
        double high = t["high"].num(0) > 40 ? t["high"].n : 100;
        double v = t["c"].num();
        std::string warn = v >= high - 5 ? "  !!" : v >= high - 20 ? "  !" : "";
        L.push_back("      " + padRight(cut(t["chip"].str() + " " + t["label"].str(), 30), 30) + " " + bar(v, 30, 0, high) + " " + fmt("%5.1f", v) + "°C" + warn);
    }
    if (!d["fans"].a.empty()) {
        L.push_back("");
        L.push_back(" FANS");
        for (auto& f : d["fans"].a) {
            char rpm[32];
            snprintf(rpm, sizeof rpm, "%5lld", f["rpm"].integer());
            L.push_back("      " + padRight(cut(f["chip"].str() + " " + f["label"].str(), 30), 30) + " " + bar(f["rpm"].num(), 30, 0, f["max"].num(0) ? f["max"].n : 6000) + " " + rpm + " rpm");
        }
    }
    for (auto& g : d["gpus"].a) {
        L.push_back("");
        L.push_back(" GPU  " + g["vendor"].str() + " " + g["name"].str() + (g["state"].str().empty() ? "" : "  ·  " + g["state"].str()));
        L.push_back("      " + padRight("load", 30) + " " + bar(g["use"].num(0), 30) + " " + fmt("%5.0f", g["use"].num(0) * 100) + "%");
        if (!g["c"].isNull()) L.push_back("      " + padRight("temp", 30) + " " + bar(g["c"].n, 30, 0, 100) + " " + fmt("%5.0f", g["c"].n) + "°C");
        if (g["memTotal"].num(0)) L.push_back("      " + padRight("vram", 30) + " " + bar(g["memUsed"].num(0), 30, 0, g["memTotal"].n) + " " + gb(g["memUsed"].num(0)) + "/" + gb(g["memTotal"].n));
        std::vector<std::string> extra;
        if (!g["watts"].isNull()) extra.push_back(fmt("%.1f W", g["watts"].n));
        if (!g["fan"].isNull()) extra.push_back("fan " + fmt("%.0f", g["fan"].n) + "%");
        if (!extra.empty()) { std::string s; for (size_t i = 0; i < extra.size(); i++) s += (i ? "  ·  " : "") + extra[i]; L.push_back("      " + s); }
    }
    const js::Value& bt = d["battery"];
    if (bt.isObj()) {
        L.push_back("");
        L.push_back(trim(" BATTERY  " + bt["name"].str() + " " + bt["model"].str()).insert(0, " "));
        L.push_back("      " + padRight(lower(bt["status"].str()), 30) + " " + bar(bt["pct"].num(0), 30, 0, 100) + " " + fmt("%5.0f", bt["pct"].num(0)) + "%" +
                    (bt["watts"].num(0) ? fmt("  %.1f W", bt["watts"].n) : ""));
        if (!bt["health"].isNull())
            L.push_back("      " + padRight("health (full / design)", 30) + " " + bar(bt["health"].n, 30) + " " + fmt("%5.0f", bt["health"].n * 100) + "%" +
                        (bt["cycles"].num(0) ? fmt("  %.0f cycles", bt["cycles"].n) : ""));
    }
    const js::Value& m = d["mem"];
    double total = m["total"].num(), avail = m["avail"].num();
    L.push_back("");
    L.push_back(" MEMORY");
    L.push_back("      " + padRight("ram", 30) + " " + bar(total - avail, 30, 0, total) + " " + gb(total - avail) + "/" + gb(total));
    if (m["swapTotal"].num(0)) {
        double st = m["swapTotal"].n, sf = m["swapFree"].num();
        std::string ratio;
        if (!m["zram"].a.empty() && m["zram"][0]["compr"].num(0)) ratio = fmt("  zram x%.1f", m["zram"][0]["orig"].num() / m["zram"][0]["compr"].n);
        L.push_back("      " + padRight("swap", 30) + " " + bar(st - sf, 30, 0, st) + " " + gb(st - sf) + "/" + gb(st) + ratio);
    }
    std::string out;
    for (size_t i = 0; i < L.size(); i++) out += (i ? "\n" : "") + L[i];
    return out;
}

int main(const std::vector<std::string>& args) {
    js::Value temps, fans;
    hwmon(temps, fans);
    struct utsname u;
    uname(&u);
    std::string profile;
    if (which("powerprofilesctl")) profile = trim(run({"powerprofilesctl", "get"}, 2000));
    js::Value data = js::Value::object();
    data.set("t", now()).set("uptime", atof(rd("/proc/uptime", "0").c_str())).set("kernel", u.release).set("host", u.nodename)
        .set("cpu", cpu()).set("temps", temps).set("fans", fans).set("gpus", gpus()).set("battery", battery()).set("mem", memory()).set("profile", profile);
    bool asText = std::find(args.begin(), args.end(), "--text") != args.end();
    printf("%s\n", asText ? text(data).c_str() : js::dump(data).c_str());
    return 0;
}

}  // namespace diag
