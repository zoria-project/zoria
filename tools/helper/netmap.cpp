// netmap.cpp — ASCII network views for the admin panel.
//   zoria-helper netmap map           who talks to whom: each process and its remote endpoints, as a tree
//   zoria-helper netmap trace HOST    the way to a host (traceroute or tracepath), drawn as a path
// No root: only your own sockets name their process (the rest is "[system]"). Reverse names and what was seen when
// stay in $XDG_RUNTIME_DIR/zoria-netmap.json.
#include "common.hpp"
#include "parts.hpp"

#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <regex>
#include <set>

using namespace helper;

namespace netmap {

static const int W = 96;

static std::string statePath() { return env("XDG_RUNTIME_DIR", "/tmp") + "/zoria-netmap.json"; }

static std::pair<std::string, std::string> splitHostPort(const std::string& s) {
    static const std::regex br("^\\[(.*)\\]:(\\S+)$");
    std::smatch m;
    std::string host, port;
    if (std::regex_match(s, m, br)) { host = m[1]; port = m[2]; }
    else { auto c = s.rfind(':'); host = c == std::string::npos ? "" : s.substr(0, c); port = c == std::string::npos ? s : s.substr(c + 1); }
    host = host.substr(0, host.find('%'));
    if (startsWith(host, "::ffff:")) host = host.substr(7);
    return {host, port};
}

static bool isPrivate(const std::string& ip) {
    for (auto p : {"10.", "192.168.", "127.", "169.254.", "fe80", "fd", "fc", "::1"}) if (startsWith(ip, p)) return true;
    static const std::regex r("^172\\.(1[6-9]|2\\d|3[01])\\.");
    return std::regex_search(ip, r);
}

static std::string rdns(const std::string& ip, js::Value& st, int& budget) {
    js::Value dns = st["dns"].isObj() ? st["dns"] : js::Value::object();
    if (dns.has(ip)) return dns[ip].str();
    if (budget <= 0) return "";
    budget--;
    std::string name;
    sockaddr_storage ss{};
    socklen_t len = 0;
    if (inet_pton(AF_INET, ip.c_str(), &((sockaddr_in*)&ss)->sin_addr) == 1) { ss.ss_family = AF_INET; len = sizeof(sockaddr_in); }
    else if (inet_pton(AF_INET6, ip.c_str(), &((sockaddr_in6*)&ss)->sin6_addr) == 1) { ss.ss_family = AF_INET6; len = sizeof(sockaddr_in6); }
    char host[NI_MAXHOST];
    if (len && getnameinfo((sockaddr*)&ss, len, host, sizeof host, nullptr, 0, NI_NAMEREQD) == 0) name = host;
    dns.set(ip, name);
    st.set("dns", dns);
    return name;
}

static std::string hostname() { char b[256] = {}; gethostname(b, sizeof b - 1); return b; }
static std::string clock() { time_t t = time(nullptr); struct tm lt; localtime_r(&t, &lt); char b[16]; strftime(b, sizeof b, "%H:%M:%S", &lt); return b; }
static size_t width(const std::string& s) { size_t n = 0; for (unsigned char c : s) if ((c & 0xC0) != 0x80) n++; return n; }
static std::string padRight(const std::string& s, size_t n) { std::string o = s; for (size_t w = width(s); w < n; w++) o += ' '; return o; }
static std::string cut(const std::string& s, size_t n) {
    size_t chars = 0, i = 0;
    for (; i < s.size(); i++) if ((((unsigned char)s[i]) & 0xC0) != 0x80) { if (chars == n) break; chars++; }
    return s.substr(0, i);
}

static std::vector<std::string> header(const std::string& title) {
    static const std::regex via("default via (\\S+) dev (\\S+)"), inet("inet (\\S+)");
    std::string route = run({"ip", "-4", "route", "show", "default"}, 15000), gw = "-", dev = "-", addr = "-";
    std::smatch m;
    if (std::regex_search(route, m, via)) { gw = m[1]; dev = m[2]; }
    if (dev != "-") { std::string a = run({"ip", "-4", "-o", "addr", "show", "dev", dev}, 15000); if (std::regex_search(a, m, inet)) addr = m[1]; }
    std::string rule = " ";
    for (int i = 0; i < W - 2; i++) rule += "═";
    return {" " + title + " // " + hostname() + "  ·  " + dev + " " + addr + "  ·  gw " + gw + "  ·  " + clock(), rule};
}

static void save(js::Value& st) { writeFileAtomic(statePath(), js::dump(st)); }

static void map() {
    js::Value st = js::parse(readFile(statePath()));
    if (!st.isObj()) st = js::Value::object();
    double t = now();
    js::Value seen = st["seen"].isObj() ? st["seen"] : js::Value::object();
    struct Link { int n = 0; double first = 0; };
    struct Group {
        std::set<long long> pids;
        std::map<std::tuple<std::string, std::string, std::string>, Link> links;
        std::vector<std::tuple<std::string, std::string, std::string>> order;      // as ss listed them
    };
    std::map<std::string, Group> groups;
    js::Value keep = js::Value::object();
    static const std::regex user("users:\\(\\(\"([^\"]+)\",pid=(\\d+)");
    for (auto& line : split(run({"ss", "-H", "-t", "-u", "-n", "-p", "state", "established"}, 15000), '\n')) {
        auto p = splitWs(line);
        if (p.size() < 5) continue;
        std::string proto = p[0], proc;
        for (size_t i = 5; i < p.size(); i++) proc += (i > 5 ? " " : "") + p[i];
        std::smatch m;
        std::string name = "[system]";
        long long pid = 0;
        if (std::regex_search(proc, m, user)) { name = m[1]; pid = atoll(m[2].str().c_str()); }
        auto [lh, lp] = splitHostPort(p[3]);
        auto [ph, pp] = splitHostPort(p[4]);
        if (ph == "127.0.0.1" || ph == "::1" || lh == "127.0.0.1" || lh == "::1") continue;
        std::string key = name + "|" + proto + "|" + ph + "|" + pp;
        double first = seen.has(key) ? seen[key].num() : t;
        keep.set(key, first);
        Group& g = groups[name];
        if (pid) g.pids.insert(pid);
        auto k3 = std::make_tuple(proto, ph, pp);
        if (!g.links.count(k3)) g.order.push_back(k3);
        Link& l = g.links[k3];
        if (l.n == 0) l.first = first;
        l.n++;
        l.first = std::min(l.first, first);
    }
    st.set("seen", keep);                               // forget connections that are gone
    if (st["dns"].isObj() && st["dns"].o.size() > 500) st.set("dns", js::Value::object());

    auto lines = header("NET MAP");
    size_t total = 0;
    for (auto& [n, g] : groups) total += g.links.size();
    lines.push_back("  " + std::to_string(groups.size()) + " processes  ·  " + std::to_string(total) + " remote endpoints  ·  ◆ = new in the last 10 s");
    lines.push_back("");
    int budget = 12;
    lines.push_back("  ( " + hostname() + " )");
    std::vector<std::string> names;
    for (auto& [n, g] : groups) names.push_back(n);
    std::sort(names.begin(), names.end(), [&](const std::string& a, const std::string& b) {
        if (groups[a].links.size() != groups[b].links.size()) return groups[a].links.size() > groups[b].links.size();
        return a < b;
    });
    for (size_t gi = 0; gi < names.size(); gi++) {
        Group& g = groups[names[gi]];
        bool lastGroup = gi == names.size() - 1;
        std::string pids;
        int k = 0;
        for (long long pid : g.pids) { if (k++ == 3) break; pids += (pids.empty() ? "" : ",") + std::to_string(pid); }
        std::string head = std::string(lastGroup ? "  └─" : "  ├─") + "┤ " + names[gi] + " " + (pids.empty() ? "" : "pid " + pids);
        while (!head.empty() && head.back() == ' ') head.pop_back();
        lines.push_back(head + "  [" + std::to_string(g.links.size()) + "]");
        std::string cont = lastGroup ? "     " : "  │  ";
        std::vector<std::pair<std::tuple<std::string, std::string, std::string>, Link>> links;
        for (auto& k3 : g.order) links.push_back({k3, g.links[k3]});
        std::stable_sort(links.begin(), links.end(), [](auto& a, auto& b) {
            bool pa = isPrivate(std::get<1>(a.first)), pb = isPrivate(std::get<1>(b.first));
            if (pa != pb) return !pa;
            if (std::get<1>(a.first) != std::get<1>(b.first)) return std::get<1>(a.first) < std::get<1>(b.first);
            return std::get<2>(a.first) < std::get<2>(b.first);
        });
        size_t shown = std::min<size_t>(12, links.size());
        for (size_t li = 0; li < shown; li++) {
            auto& [k3, meta] = links[li];
            auto& [proto, ip, port] = k3;
            bool last = li == shown - 1 && links.size() <= 12;
            std::string where = isPrivate(ip) ? "lan" : rdns(ip, st, budget);
            lines.push_back(cont + (last ? "└──" : "├──") + "▶" + (t - meta.first < 10 ? "◆" : " ") + " " + padRight(proto, 3) + " " +
                            padRight(ip + ":" + port, 42) + " " + cut(where, 34) + (meta.n > 1 ? " ×" + std::to_string(meta.n) : ""));
        }
        if (links.size() > 12) lines.push_back(cont + "└── … " + std::to_string(links.size() - 12) + " more");
        if (!lastGroup) lines.push_back("  │");
    }
    if (groups.empty()) lines.push_back("  └─ no established connections");
    save(st);
    for (auto& l : lines) printf("%s\n", l.c_str());
}

static bool which(const std::string& prog) {
    for (auto& d : split(env("PATH", "/usr/bin:/bin"), ':')) if (!d.empty() && access((d + "/" + prog).c_str(), X_OK) == 0) return true;
    return false;
}

static void trace(const std::string& host) {
    auto lines = header("TRACE");
    auto print = [&] { for (auto& l : lines) printf("%s\n", l.c_str()); };
    if (host.empty()) { lines.push_back(""); lines.push_back("  no target — use TARGET… to pick a host"); print(); return; }
    std::string dst = "?";
    addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, nullptr, &res) == 0 && res) {
        char b[INET6_ADDRSTRLEN] = {};
        void* a = res->ai_family == AF_INET ? (void*)&((sockaddr_in*)res->ai_addr)->sin_addr : (void*)&((sockaddr_in6*)res->ai_addr)->sin6_addr;
        if (inet_ntop(res->ai_family, a, b, sizeof b)) dst = b;
        freeaddrinfo(res);
    }
    lines.push_back("");
    lines.push_back("  target  " + host + "  (" + dst + ")");
    lines.push_back("");
    struct Hop { int n; std::string ip, ms; };
    std::vector<Hop> hops;
    if (which("traceroute")) {
        static const std::regex re("^\\s*(\\d+)\\s+(\\S+)(?:\\s+([\\d.]+)\\s*ms)?");
        auto out = split(run({"traceroute", "-n", "-q", "1", "-w", "1", "-m", "24", "--", host}, 60000), '\n');
        for (size_t i = 1; i < out.size(); i++) { std::smatch m; if (std::regex_search(out[i], m, re)) hops.push_back({atoi(m[1].str().c_str()), m[2], m[3]}); }
    } else if (which("tracepath")) {
        static const std::regex re("^\\s*(\\d+)\\??:\\s+(\\S+)\\s+(?:([\\d.]+)ms)?");
        std::map<int, Hop> best;
        for (auto& l : split(run({"tracepath", "-n", "-m", "24", "--", host}, 60000), '\n')) {
            std::smatch m;
            if (std::regex_search(l, m, re) && m[2] != "[LOCALHOST]") {
                int n = atoi(m[1].str().c_str());
                if (!best.count(n) || (best[n].ip == "no" && m[2] != "no")) best[n] = {n, m[2], m[3]};
            }
        }
        for (auto& [n, h] : best) hops.push_back({h.n, h.ip == "no" ? "*" : h.ip, h.ms});
    } else {
        lines.push_back("  neither traceroute nor tracepath is installed (pacman -S traceroute)");
        print();
        return;
    }
    // the silent tail (a firewalled destination): two "* * *" after the last answer are enough
    int last = -1;
    for (size_t i = 0; i < hops.size(); i++) if (hops[i].ip != "*") last = int(i);
    if ((int)hops.size() - last - 1 > 2) hops.resize(last + 3);
    lines.push_back("  ( " + hostname() + " )");
    js::Value st = js::parse(readFile(statePath()));
    if (!st.isObj()) st = js::Value::object();
    int budget = 30;
    double maxms = 0;
    for (auto& h : hops) if (!h.ms.empty()) maxms = std::max(maxms, atof(h.ms.c_str()));
    if (maxms <= 0) maxms = 1.0;
    for (auto& h : hops) {
        lines.push_back("      │");
        char n[8];
        snprintf(n, sizeof n, "%2d", h.n);
        if (h.ip == "*") { lines.push_back("  " + std::string(n) + " ─┼─  * * *                                   (no reply)"); continue; }
        std::string bar;
        if (!h.ms.empty()) { int k = std::max(1, int(std::nearbyint(atof(h.ms.c_str()) / maxms * 24))); for (int i = 0; i < k; i++) bar += "▮"; }
        std::string name = isPrivate(h.ip) ? "lan" : rdns(h.ip, st, budget);
        char ms[32];
        if (!h.ms.empty()) snprintf(ms, sizeof ms, "%7.1f ms", atof(h.ms.c_str()));
        else snprintf(ms, sizeof ms, "      ?   ");
        lines.push_back("  " + std::string(n) + " ─" + (h.ip == dst ? "◉" : "┼") + "─  " + padRight(h.ip, 18) + " " + ms + "  " + padRight(bar, 24) + "  " + cut(name, 30));
    }
    lines.push_back("      ▼");
    bool reached = std::any_of(hops.begin(), hops.end(), [&](const Hop& h) { return h.ip == dst; });
    lines.push_back("  ( " + host + " )  " + (reached ? "reached in " + std::to_string(hops.size()) + " hops" : "not reached"));
    save(st);
    print();
}

int main(const std::vector<std::string>& args) {
    std::string what = args.empty() ? "map" : args[0];
    if (what == "trace") trace(args.size() > 1 ? args[1] : "");
    else map();
    return 0;
}

}  // namespace netmap
