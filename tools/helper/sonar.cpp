// sonar.cpp — SONAR's eyes: who your programs talk to, what listens, what the firewall says (services/Sonar.qml).
//   zoria-helper sonar watch [SECONDS]    one JSON line every SECONDS (2) while the panel is open: hosts, listeners,
//                                          firewall, and the hosts a program reached for the first time ("fresh")
//   zoria-helper sonar check              the background look (every 20 s): the fresh hosts since the last look
//   zoria-helper sonar quiet|loud PROGRAM no more notices about PROGRAM / take that back
//   zoria-helper sonar block|unblock IP…  the root commands that would block (unblock) these hosts, as JSON
// It only reads: ss (only your own sockets name their program and carry round-trip times and byte counts), /proc,
// the interfaces, and ufw's files in /etc (world-readable). What it has seen stays in $XDG_STATE_HOME/zoria/sonar.tsv:
// which program reached which address, reverse names, the programs you silenced. Blocking is ufw's, as root: the shell
// runs the commands `block` prints through pkexec when you press Apply, one password question per rule. Nothing here
// runs as root.
// Test hooks (tests/test_helper.py): parse < ss, map NET... < ss, listening ROOT < ss, firewall ROOT, zone IP NET...;
// ZORIA_SONAR_SS / ZORIA_SONAR_LISTEN (files read instead of running ss) and ZORIA_SONAR_ROOT (where etc/ufw is).
#include "common.hpp"
#include "parts.hpp"

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <netdb.h>
#include <netinet/in.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <regex>
#include <set>
#include <thread>

using namespace helper;

namespace sonar {

static const double FRESH_FOR = 600;           // a host counts as new on the map for ten minutes after the first contact
static const char* COMMENT = "zoria-sonar";   // the comment on SONAR's own firewall rules
// Programs whose job is to reach new hosts all day: no notices about them unless you ask (loud).
static const std::set<std::string> WANDERERS = {
    "firefox", "firefox-bin", "librewolf", "chromium", "chrome", "brave", "vivaldi-bin", "opera", "epiphany", "qutebrowser", "falkon",
    "dragnet", "konqueror", "midori", "thunderbird", "steam", "steamwebhelper", "syncthing", "transmission-gtk", "qbittorrent", "deluge",
    "ktorrent", "NetworkManager", "chronyd", "systemd-resolve", "systemd-timesyn", "avahi-daemon", "MainThrd", "Socket Process", "Socket Thread",
    // the network of virtual machines and containers (what the guest reaches is the guest's own business), and LACQUER's web music
    "passt", "passt.avx2", "pasta", "pasta.avx2", "slirp4netns", "aardvark-dns", "zoria-music"};

// ------------------------------------------------------------------------------------------------ addresses
struct Net { int family; unsigned char addr[16]; int prefix; };

static bool parseIp(const std::string& s, int& family, unsigned char* out) {
    if (inet_pton(AF_INET, s.c_str(), out) == 1) { family = AF_INET; return true; }
    if (inet_pton(AF_INET6, s.c_str(), out) == 1) { family = AF_INET6; return true; }
    return false;
}

static bool inNet(int family, const unsigned char* a, const Net& n) {
    if (family != n.family) return false;
    int bits = n.prefix, len = family == AF_INET ? 4 : 16;
    for (int i = 0; i < len && bits > 0; i++, bits -= 8) {
        unsigned char mask = bits >= 8 ? 0xFF : (unsigned char)(0xFF << (8 - bits));
        if ((a[i] & mask) != (n.addr[i] & mask)) return false;
    }
    return true;
}

static std::optional<Net> parseNet(const std::string& cidr) {
    auto slash = cidr.find('/');
    Net n{};
    if (!parseIp(cidr.substr(0, slash), n.family, n.addr)) return std::nullopt;
    n.prefix = slash == std::string::npos ? (n.family == AF_INET ? 32 : 128) : atoi(cidr.c_str() + slash + 1);
    return n;
}

static std::vector<Net> localNetworks() {
    std::vector<Net> out;
    ifaddrs* list = nullptr;
    if (getifaddrs(&list) != 0) return out;
    for (ifaddrs* i = list; i; i = i->ifa_next) {
        if (!i->ifa_addr || !i->ifa_netmask) continue;
        Net n{};
        n.family = i->ifa_addr->sa_family;
        const unsigned char *a, *m;
        int len;
        if (n.family == AF_INET) { a = (unsigned char*)&((sockaddr_in*)i->ifa_addr)->sin_addr; m = (unsigned char*)&((sockaddr_in*)i->ifa_netmask)->sin_addr; len = 4; }
        else if (n.family == AF_INET6) { a = (unsigned char*)&((sockaddr_in6*)i->ifa_addr)->sin6_addr; m = (unsigned char*)&((sockaddr_in6*)i->ifa_netmask)->sin6_addr; len = 16; }
        else continue;
        memcpy(n.addr, a, len);
        n.prefix = 0;
        for (int k = 0; k < len; k++) n.prefix += __builtin_popcount(m[k]);
        out.push_back(n);
    }
    freeifaddrs(list);
    return out;
}

// local (this machine), lan (a network it sits on), private (VPNs, containers, carrier NAT, link-local) or internet
std::string zone(const std::string& ip, const std::vector<Net>& nets) {
    int f;
    unsigned char a[16] = {};
    if (!parseIp(ip, f, a)) return "internet";
    static const std::vector<Net> loop = {*parseNet("127.0.0.0/8"), *parseNet("::1/128"), *parseNet("0.0.0.0/32"), *parseNet("::/128")};
    for (auto& n : loop) if (inNet(f, a, n)) return "local";
    for (auto& n : nets) {
        bool isLoop = false;
        for (auto& l : loop) if (inNet(n.family, n.addr, l)) isLoop = true;
        if (n.prefix > 0 && !isLoop && inNet(f, a, n)) return "lan";
    }
    static const std::vector<Net> priv = {*parseNet("10.0.0.0/8"), *parseNet("172.16.0.0/12"), *parseNet("192.168.0.0/16"), *parseNet("169.254.0.0/16"),
                                          *parseNet("100.64.0.0/10"), *parseNet("fc00::/7"), *parseNet("fe80::/10")};
    for (auto& n : priv) if (inNet(f, a, n)) return "private";
    return "internet";
}

// '1.2.3.4:443', '[2a00::1]:443', '*:*', '[::ffff:1.2.3.4]:80', '10.0.0.1%wlan0:53' -> host, port
static std::pair<std::string, std::string> splitHostPort(const std::string& s) {
    std::string host, port;
    if (startsWith(s, "[")) {
        auto close = s.find("]:");
        host = s.substr(1, close == std::string::npos ? std::string::npos : close - 1);
        port = close == std::string::npos ? "" : s.substr(close + 2);
    } else {
        auto c = s.rfind(':');
        host = c == std::string::npos ? s : s.substr(0, c);
        port = c == std::string::npos ? "" : s.substr(c + 1);
    }
    host = host.substr(0, host.find('%'));
    if (startsWith(host, "::ffff:")) host = host.substr(7);
    return {host, port};
}

static std::vector<std::pair<std::string, int>> users(const std::string& text) {
    static const std::regex re("\\(\"([^\"]*)\",pid=(\\d+)");
    std::vector<std::pair<std::string, int>> out;
    for (std::sregex_iterator it(text.begin(), text.end(), re), end; it != end; ++it) out.emplace_back((*it)[1], std::stoi((*it)[2]));
    return out;
}

// a readable program name: ss names a socket's owner by its comm, which for some programs is a thread's name
static std::string program(const std::string& name, int pid) {
    if ((name == "MainThrd" || name == "Socket Process" || name == "Socket Thread" || name.empty()) && pid > 0) {
        std::string cmd = readFile("/proc/" + std::to_string(pid) + "/cmdline");
        std::string base = baseName(cmd.substr(0, cmd.find('\0')));
        if (!base.empty()) return endsWith(lower(base), ".exe") ? base.substr(0, base.size() - 4) : base;
    }
    return name.empty() ? "system" : name;
}

static std::string service(const std::string& port, const std::string& proto) {
    int p = atoi(port.c_str());
    if (p <= 0 || p > 65535) return "";
    servent* s = getservbyport(htons(uint16_t(p)), proto.c_str());
    return s ? s->s_name : "";
}

// ------------------------------------------------------------------------------------------------ connections
struct Sock {
    std::string proto, local, peer, port;
    std::vector<std::pair<std::string, int>> owners;
    double rtt = -1;
    long long sent = 0, recv = 0;
};

static double infoField(const std::string& line, const std::string& key, double def) {
    auto p = line.find(key + ":");
    if (p == std::string::npos || (p > 0 && !isspace((unsigned char)line[p - 1]))) return def;
    return atof(line.c_str() + p + key.size() + 1);
}

// sockets from `ss -tuinpH state established`; with -i every TCP line is followed by an indented line of its tcp_info
std::vector<Sock> parseEstablished(const std::string& text) {
    std::vector<Sock> out;
    for (auto& line : split(text, '\n')) {
        if (trim(line).empty()) continue;
        if (isspace((unsigned char)line[0])) {
            if (!out.empty()) {
                out.back().rtt = infoField(line, "rtt", -1);
                double sent = infoField(line, "bytes_sent", -1);
                out.back().sent = (long long)(sent >= 0 ? sent : infoField(line, "bytes_acked", 0));
                out.back().recv = (long long)infoField(line, "bytes_received", 0);
            }
            continue;
        }
        auto p = splitWs(line);
        bool hasNetid = !p.empty() && (p[0] == "tcp" || p[0] == "udp");
        size_t o = hasNetid ? 1 : 0;
        if (p.size() < o + 4) continue;
        Sock s;
        s.proto = hasNetid ? p[0] : "tcp";
        s.local = splitHostPort(p[o + 2]).first;
        auto peer = splitHostPort(p[o + 3]);
        s.peer = peer.first;
        s.port = peer.second;
        std::string rest;
        for (size_t i = o + 4; i < p.size(); i++) rest += p[i] + " ";
        s.owners = users(rest);
        out.push_back(s);
    }
    return out;
}

struct Seen {
    bool seeded = false;
    std::map<std::string, std::map<std::string, double>> seen;    // program -> address -> first contact
    std::map<std::string, std::string> dns;
    std::set<std::string> quiet, loud;
};

static std::string statePath() { return env("ZORIA_SONAR_STATE", stateHome() + "/zoria/sonar.tsv"); }   // tests give their own

static Seen loadState() {
    Seen st;
    for (auto& line : split(readFile(statePath()), '\n')) {
        auto f = split(line, '\t');
        if (f[0] == "seeded") st.seeded = true;
        else if (f[0] == "seen" && f.size() == 4) st.seen[f[1]][f[2]] = atof(f[3].c_str());
        else if (f[0] == "dns" && f.size() == 3) st.dns[f[1]] = f[2];
        else if (f[0] == "quiet" && f.size() == 2) st.quiet.insert(f[1]);
        else if (f[0] == "loud" && f.size() == 2) st.loud.insert(f[1]);
    }
    return st;
}

static std::string clean(const std::string& s) {
    std::string out = s;
    for (auto& c : out) if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    return out;
}

static void saveState(const Seen& st) {
    std::string out = st.seeded ? "seeded\n" : "";
    for (auto& [prog, ips] : st.seen) {
        std::vector<std::pair<double, std::string>> byTime;
        for (auto& [ip, t] : ips) byTime.emplace_back(t, ip);
        std::sort(byTime.begin(), byTime.end());
        size_t from = byTime.size() > 400 ? byTime.size() - 400 : 0;   // the last 400 addresses a program reached
        for (size_t i = from; i < byTime.size(); i++) out += "seen\t" + clean(prog) + "\t" + byTime[i].second + "\t" + std::to_string((long long)byTime[i].first) + "\n";
    }
    size_t skip = st.dns.size() > 2000 ? st.dns.size() - 1500 : 0, i = 0;
    for (auto& [ip, name] : st.dns) if (i++ >= skip) out += "dns\t" + ip + "\t" + clean(name) + "\n";
    for (auto& q : st.quiet) out += "quiet\t" + clean(q) + "\n";
    for (auto& l : st.loud) out += "loud\t" + clean(l) + "\n";
    writeFileAtomic(statePath(), out);
}

static std::set<std::string> quietSet(const Seen& st) {
    std::set<std::string> out = st.quiet;
    for (auto& w : WANDERERS) if (!st.loud.count(w)) out.insert(w);
    return out;
}

struct Group {
    std::string prog, ip, zone, proto;
    int pid = 0;
    std::vector<std::string> ports;
    double rtt = -1, rateIn = 0, rateOut = 0;
    long long sent = 0, recv = 0;
    int conns = 0;
    bool system = false;
};

using Prev = std::map<std::string, std::pair<long long, long long>>;

// the map: one entry per program and remote host, its connections summed; prev: socket -> bytes at the last reading
static std::vector<Group> group(const std::vector<Sock>& socks, const std::vector<Net>& nets, const Prev* prev, double dt, Prev& keys) {
    std::map<std::pair<std::string, std::string>, Group> groups;
    for (auto& s : socks) {
        std::string z = zone(s.peer, nets);
        if (z == "local") continue;                // this machine talking to itself
        std::string name = s.owners.empty() ? "" : s.owners[0].first;
        int pid = s.owners.empty() ? 0 : s.owners[0].second;
        std::string prog = program(name, pid);
        std::string key = std::to_string(pid) + "|" + s.proto + "|" + s.local + "|" + s.peer + "|" + s.port;
        keys[key] = {s.sent, s.recv};
        auto ps = std::make_pair(s.sent, s.recv);
        if (prev) { auto it = prev->find(key); if (it != prev->end()) ps = it->second; }
        Group& g = groups[{prog, s.peer}];
        if (g.conns == 0) { g.prog = prog; g.ip = s.peer; g.zone = z; g.proto = s.proto; g.pid = pid; g.system = s.owners.empty(); }
        g.conns++;
        if (std::find(g.ports.begin(), g.ports.end(), s.port) == g.ports.end()) g.ports.push_back(s.port);
        if (s.rtt >= 0) g.rtt = g.rtt < 0 ? s.rtt : std::min(g.rtt, s.rtt);
        g.sent += s.sent;
        g.recv += s.recv;
        if (dt > 0) { g.rateOut += std::max(0LL, s.sent - ps.first) / dt; g.rateIn += std::max(0LL, s.recv - ps.second) / dt; }
    }
    std::vector<Group> out;
    for (auto& [k, g] : groups) out.push_back(g);
    std::sort(out.begin(), out.end(), [](const Group& a, const Group& b) {
        std::string la = lower(a.prog), lb = lower(b.prog);
        if (la != lb) return la < lb;
        if (a.rateIn + a.rateOut != b.rateIn + b.rateOut) return a.rateIn + a.rateOut > b.rateIn + b.rateOut;
        return a.ip < b.ip;
    });
    return out;
}

// ------------------------------------------------------------------------------------------------ reverse names
struct Lookup { std::mutex m; bool done = false; std::string name; };
static std::map<std::string, std::shared_ptr<Lookup>> g_pending;

// a lookup can hang for seconds whatever the timeout says (it is the C library's), so each runs on a thread of its own
// that never holds the program up, even at exit; a reading waits `wait` seconds at most and a late name comes later
static void nameHosts(const std::vector<std::string>& ips, Seen& st, double wait, int budget = 6) {
    for (auto& ip : ips) {
        if (st.dns.count(ip) || g_pending.count(ip) || budget <= 0 || g_pending.size() >= 12) continue;
        budget--;
        auto box = std::make_shared<Lookup>();
        g_pending[ip] = box;
        std::thread([ip, box] {
            char host[NI_MAXHOST] = {};
            sockaddr_storage ss{};
            socklen_t len = 0;
            int f;
            unsigned char a[16];
            if (parseIp(ip, f, a)) {
                if (f == AF_INET) { auto* s = (sockaddr_in*)&ss; s->sin_family = AF_INET; memcpy(&s->sin_addr, a, 4); len = sizeof(sockaddr_in); }
                else { auto* s = (sockaddr_in6*)&ss; s->sin6_family = AF_INET6; memcpy(&s->sin6_addr, a, 16); len = sizeof(sockaddr_in6); }
            }
            bool ok = len && getnameinfo((sockaddr*)&ss, len, host, sizeof host, nullptr, 0, NI_NAMEREQD) == 0;
            std::lock_guard<std::mutex> g(box->m);
            box->name = ok ? host : "";
            box->done = true;
        }).detach();
    }
    double end = now() + wait;
    for (;;) {
        bool waiting = false;
        for (auto it = g_pending.begin(); it != g_pending.end();) {
            std::lock_guard<std::mutex> g(it->second->m);
            if (it->second->done) { st.dns[it->first] = it->second->name; it = g_pending.erase(it); }
            else { waiting = true; ++it; }
        }
        if (!waiting || now() >= end) break;
        usleep(20000);
    }
}

// ------------------------------------------------------------------------------------------------ listeners
static int ephemeralLow() {
    auto f = splitWs(readFile("/proc/sys/net/ipv4/ip_local_port_range"));
    return f.empty() ? 32768 : atoi(f[0].c_str());
}

struct Listener { std::string proto, addr, prog, service; int port = 0, pid = 0; bool exposed = true; };

// what waits for others to connect: TCP in LISTEN, UDP bound below the ephemeral range (above it are a program's own
// replies, not a service); from `ss -tulnpH`
static std::vector<Listener> parseListening(const std::string& text, int low) {
    std::vector<Listener> out;
    std::set<std::string> keys;
    for (auto& line : split(text, '\n')) {
        auto p = splitWs(line);
        if (p.size() < 6) continue;
        if (!((p[0] == "tcp" && p[1] == "LISTEN") || (p[0] == "udp" && p[1] == "UNCONN"))) continue;
        auto [addr, port] = splitHostPort(p[4]);
        if (port.empty() || !std::all_of(port.begin(), port.end(), ::isdigit)) continue;
        int n = atoi(port.c_str());
        if (p[0] == "udp" && n >= low) continue;
        std::string key = p[0] + "|" + addr + "|" + port;
        if (keys.count(key)) continue;
        keys.insert(key);
        std::string rest;
        for (size_t i = 6; i < p.size(); i++) rest += p[i] + " ";
        auto u = users(rest);
        Listener l;
        l.proto = p[0]; l.addr = addr; l.port = n;
        l.prog = u.empty() ? "system" : program(u[0].first, u[0].second);
        l.pid = u.empty() ? 0 : u[0].second;
        l.exposed = !(addr != "*" && addr != "0.0.0.0" && addr != "::" && zone(addr, {}) == "local");
        l.service = service(port, p[0]);
        out.push_back(l);
    }
    std::stable_sort(out.begin(), out.end(), [](const Listener& a, const Listener& b) {
        if (a.exposed != b.exposed) return a.exposed;
        if (a.port != b.port) return a.port < b.port;
        return a.proto < b.proto;
    });
    return out;
}

// ------------------------------------------------------------------------------------------------ firewall
struct Rule {
    std::string action, proto, dport, dst, sport, src, dir, iface, comment, app, text;
    bool log = false, ours = false;
};
struct Firewall {
    bool present = false, active = false;
    std::string incoming = "unknown", outgoing = "unknown";
    std::vector<Rule> rules;
};

static std::map<std::string, std::string> readKv(const std::string& path) {
    std::map<std::string, std::string> out;
    static const std::regex re("^\\s*([A-Z_]+)\\s*=\\s*\"?([^\"#]*)\"?");
    for (auto& line : split(readFile(path), '\n')) {
        std::smatch m;
        if (std::regex_search(line, m, re)) out[m[1]] = trim(m[2]);
    }
    return out;
}

static bool isAny(const std::string& s) { return s == "any" || s == "0.0.0.0/0" || s == "::/0"; }

static std::string ruleText(const Rule& r) {
    std::string out = r.action + " " + r.dir;
    if (!r.iface.empty()) out += " on " + r.iface;
    std::string port = !r.app.empty() ? r.app : r.dport == "any" ? "" : r.dport + (r.proto == "any" ? "" : "/" + r.proto);
    if (!port.empty()) out += " " + port;
    if (!isAny(r.dst)) out += " to " + r.dst;
    if (!isAny(r.src)) out += " from " + r.src;
    return out;
}

// one rule from ufw's '### tuple ###' line: action proto dport dst sport src [dapp sapp] direction [comment=hex]
static std::optional<Rule> parseTuple(const std::string& line) {
    auto t = splitWs(line.substr(line.find("### tuple ###") + 13));
    Rule r;
    if (!t.empty() && startsWith(t.back(), "comment=")) {
        std::string hex = t.back().substr(8);
        t.pop_back();
        for (size_t i = 0; i + 1 < hex.size(); i += 2) r.comment += char(strtol(hex.substr(i, 2).c_str(), nullptr, 16));
    }
    if (t.size() != 7 && t.size() != 9) return std::nullopt;
    r.action = split(t[0], '_')[0];
    r.log = t[0].find("_log") != std::string::npos;
    r.proto = t[1]; r.dport = t[2]; r.dst = t[3]; r.sport = t[4]; r.src = t[5];
    r.dir = t.back();
    auto us = r.dir.find('_');
    if (us != std::string::npos) { r.iface = r.dir.substr(us + 1); r.dir = r.dir.substr(0, us); }
    if (t.size() == 9 && t[6] != "-") {
        r.app = t[6];
        for (size_t p; (p = r.app.find("%20")) != std::string::npos;) r.app.replace(p, 3, " ");
    }
    r.ours = r.comment == COMMENT;
    r.text = ruleText(r);
    return r;
}

static Firewall firewall(const std::string& root) {
    Firewall fw;
    fw.present = exists(root + "/etc/ufw/ufw.conf");
    auto conf = readKv(root + "/etc/ufw/ufw.conf"), defs = readKv(root + "/etc/default/ufw");
    fw.active = conf["ENABLED"] == "yes";
    auto pol = [](const std::string& v) { return v == "DROP" ? "deny" : v == "REJECT" ? "reject" : v == "ACCEPT" ? "allow" : "unknown"; };
    fw.incoming = pol(defs["DEFAULT_INPUT_POLICY"]);
    fw.outgoing = pol(defs["DEFAULT_OUTPUT_POLICY"]);
    std::set<std::string> seen;
    for (auto name : {"user.rules", "user6.rules"})
        for (auto& line : split(readFile(root + "/etc/ufw/" + name), '\n'))
            if (startsWith(line, "### tuple ###"))
                if (auto r = parseTuple(line); r && !seen.count(r->text)) { seen.insert(r->text); fw.rules.push_back(*r); }
    return fw;
}

static bool portIn(int port, const std::string& spec) {
    if (spec == "any") return true;
    for (auto& part : split(spec, ',')) {
        auto c = part.find(':');
        if (c != std::string::npos) { if (atoi(part.c_str()) <= port && port <= atoi(part.c_str() + c + 1)) return true; }
        else if (!part.empty() && std::all_of(part.begin(), part.end(), ::isdigit) && atoi(part.c_str()) == port) return true;
    }
    return false;
}

// can someone else reach it: local (this machine only), open, limited (some sources), denied, unguarded (no firewall)
static std::string verdict(const Listener& l, const Firewall& fw) {
    if (!l.exposed) return "local";
    if (!fw.present || !fw.active) return "unguarded";
    for (auto& r : fw.rules) {
        if (r.dir != "in" || !r.app.empty() || !portIn(l.port, r.dport) || !(r.proto == "any" || r.proto == l.proto)) continue;
        if (r.action == "allow" || r.action == "limit") return isAny(r.src) ? "open" : "limited";
        return "denied";
    }
    return fw.incoming == "allow" ? "open" : "denied";
}

// the ufw commands that block (unblock) each host: outgoing always, incoming too where the firewall lets in what it
// is not told to stop; an address that is not one is refused
static bool blockCommands(const std::vector<std::string>& ips, const Firewall& fw, bool undo, js::Value& out, std::string& bad) {
    std::string ufw = exists("/usr/bin/ufw") ? "/usr/bin/ufw" : exists("/usr/sbin/ufw") ? "/usr/sbin/ufw" : "/usr/bin/ufw";
    out = js::Value::array();
    for (auto& raw : ips) {
        int f;
        unsigned char a[16];
        char canon[INET6_ADDRSTRLEN] = {};
        if (raw.find('/') != std::string::npos || !parseIp(raw, f, a) || !inet_ntop(f, a, canon, sizeof canon)) { bad = raw; return false; }
        std::vector<std::pair<std::string, std::string>> dirs = {{"out", "to"}};
        if (fw.incoming == "allow") dirs.push_back({"in", "from"});
        for (auto& [dir, word] : dirs) {
            js::Value cmd = js::Value::array();
            if (undo) cmd.push(ufw).push("delete").push("deny").push(dir).push(word).push(canon);
            else cmd.push(ufw).push("prepend").push("deny").push(dir).push(word).push(canon).push("comment").push(COMMENT);
            out.push(cmd);
        }
    }
    return true;
}

// ------------------------------------------------------------------------------------------------ output
static js::Value groupJson(const Group& g, const Seen& st, bool seeded, double when) {
    js::Value ports = js::Value::array();
    for (auto& p : g.ports) ports.push(p);
    double first = -1;
    auto it = st.seen.find(g.prog);
    if (it != st.seen.end()) { auto f = it->second.find(g.ip); if (f != it->second.end()) first = f->second; }
    auto dn = st.dns.find(g.ip);
    js::Value v = js::Value::object();
    return v.set("prog", g.prog).set("pid", g.pid).set("ip", g.ip).set("host", dn == st.dns.end() ? "" : dn->second).set("zone", g.zone)
            .set("ports", ports).set("proto", g.proto).set("rtt", g.rtt < 0 ? js::Value() : js::Value(std::round(g.rtt * 10) / 10))
            .set("sent", g.sent).set("recv", g.recv).set("rateIn", std::round(g.rateIn)).set("rateOut", std::round(g.rateOut))
            .set("conns", g.conns).set("system", g.system).set("since", first < 0 ? when : first)        // 0: from before
            .set("new", seeded && (first < 0 || when - first < FRESH_FOR)).set("service", g.ports.empty() ? "" : service(g.ports[0], g.proto));
}

// note every program -> host pair; return the pairs never seen before a notice may tell about: not unnamed (other
// users') sockets, not silenced programs; the very first look only learns
static std::vector<const Group*> remember(const std::vector<Group>& groups, Seen& st, double when) {
    std::vector<const Group*> fresh;
    bool first = !st.seeded;
    auto quiet = quietSet(st);
    for (auto& g : groups) {
        auto& mine = st.seen[g.prog];
        if (mine.count(g.ip)) continue;
        mine[g.ip] = first ? 0 : when;             // 0: known from before SONAR remembered anything, not new
        if (!first && !g.system && !quiet.count(g.prog)) fresh.push_back(&g);
    }
    st.seeded = true;
    return fresh;
}

static std::string established() {
    std::string file = env("ZORIA_SONAR_SS");
    return file.empty() ? run({"ss", "-tuinpH", "state", "established"}, 4000) : readFile(file);
}

static js::Value firewallJson(const Firewall& fw) {
    js::Value rules = js::Value::array(), blocked = js::Value::array();
    std::set<std::string> b;
    for (auto& r : fw.rules) {
        js::Value v = js::Value::object();
        rules.push(v.set("text", r.text).set("action", r.action).set("dir", r.dir).set("proto", r.proto).set("dport", r.dport)
                     .set("dst", r.dst).set("src", r.src).set("app", r.app).set("comment", r.comment).set("ours", r.ours));
        if (r.ours && r.dir == "out") b.insert(r.dst);
    }
    for (auto& x : b) blocked.push(x);
    js::Value out = js::Value::object();
    return out.set("tool", fw.present ? "ufw" : "").set("present", fw.present).set("active", fw.active).set("incoming", fw.incoming)
              .set("outgoing", fw.outgoing).set("rules", rules).set("blocked", blocked);
}

static js::Value listenJson(const std::vector<Listener>& ls, const Firewall& fw) {
    js::Value out = js::Value::array();
    for (auto& l : ls) {
        js::Value v = js::Value::object();
        out.push(v.set("proto", l.proto).set("addr", l.addr).set("port", l.port).set("prog", l.prog).set("pid", l.pid)
                  .set("exposed", l.exposed).set("service", l.service).set("verdict", verdict(l, fw)));
    }
    return out;
}

static js::Value reading(Seen& st, Prev& prev, bool havePrev, double dt, const std::vector<Net>& nets, bool full) {
    double when = now();
    Prev keys;
    bool seeded = st.seeded;
    auto groups = group(parseEstablished(established()), nets, havePrev ? &prev : nullptr, dt, keys);
    prev = keys;
    auto fresh = remember(groups, st, when);
    std::vector<std::string> ips;
    for (auto& g : groups) ips.push_back(g.ip);
    nameHosts(ips, st, 0);
    if (!fresh.empty() && !full) {                  // a notice may wait a second for its names
        std::vector<std::string> f;
        for (auto* g : fresh) f.push_back(g->ip);
        nameHosts(f, st, 1.0);
    }
    js::Value hosts = js::Value::array(), freshOut = js::Value::array();
    for (auto& g : groups) hosts.push(groupJson(g, st, seeded, when));
    for (auto* g : fresh) freshOut.push(groupJson(*g, st, seeded, when));
    js::Value out = js::Value::object();
    out.set("hosts", hosts).set("fresh", freshOut).set("time", when);
    if (full) {
        Firewall fw = firewall(env("ZORIA_SONAR_ROOT"));                 // tests give a firewall of their own
        std::string listenFile = env("ZORIA_SONAR_LISTEN");
        std::string listening = listenFile.empty() ? run({"ss", "-tulnpH"}, 4000) : readFile(listenFile);
        out.set("listen", listenJson(parseListening(listening, ephemeralLow()), fw)).set("firewall", firewallJson(fw));
        js::Value quiet = js::Value::array();
        for (auto& q : quietSet(st)) quiet.push(q);
        out.set("quiet", quiet);
    }
    return out;
}

int main(const std::vector<std::string>& args) {
    if (!args.empty() && args[0] == "watch") {
        double every = args.size() > 1 ? atof(args[1].c_str()) : 2.0;
        if (every < 0.5) every = 0.5;
        Seen st = loadState();
        Prev prev;
        auto nets = localNetworks();
        double last = now();
        for (int n = 1;; n++) {
            double t = now();
            js::Value out = reading(st, prev, n > 1, t - last, nets, true);
            last = t;
            if (printf("%s\n", js::dump(out).c_str()) < 0 || fflush(stdout) != 0) break;
            if (!out["fresh"].a.empty() || n % 15 == 0) saveState(st);
            if (n % 30 == 0) nets = localNetworks();
            usleep(useconds_t(every * 1e6));
        }
        saveState(st);
        return 0;
    }
    if (args.size() == 1 && args[0] == "once") {            // one full reading (ZORIAFS sonar/ctl refresh, panel closed)
        Seen st = loadState();
        Prev prev;
        js::Value out = reading(st, prev, false, 0, localNetworks(), true);
        saveState(st);
        printf("%s\n", js::dump(out).c_str());
        return 0;
    }
    if (args.size() == 1 && args[0] == "check") {
        Seen st = loadState();
        Prev prev;
        js::Value out = reading(st, prev, false, 0, localNetworks(), false);
        saveState(st);
        printf("%s\n", js::dump(js::Value::object().set("fresh", out["fresh"])).c_str());
        return 0;
    }
    if (args.size() == 2 && (args[0] == "quiet" || args[0] == "loud")) {
        Seen st = loadState();
        if (args[0] == "quiet") { st.quiet.insert(args[1]); st.loud.erase(args[1]); }
        else { st.loud.insert(args[1]); st.quiet.erase(args[1]); }
        saveState(st);
        return 0;
    }
    if (args.size() >= 2 && (args[0] == "block" || args[0] == "unblock")) {
        js::Value out;
        std::string bad;
        if (!blockCommands(std::vector<std::string>(args.begin() + 1, args.end()), firewall(env("ZORIA_SONAR_ROOT")), args[0] == "unblock", out, bad)) {
            fprintf(stderr, "zoria-helper sonar: not an address: %s\n", bad.c_str());
            return 1;
        }
        printf("%s\n", js::dump(out).c_str());
        return 0;
    }

    // ---- test hooks
    if (args.size() == 1 && args[0] == "parse") {
        js::Value out = js::Value::array();
        for (auto& s : parseEstablished(readStdin())) {
            js::Value owners = js::Value::array();
            for (auto& [n, p] : s.owners) owners.push(js::Value::array().push(n).push(p));
            js::Value v = js::Value::object();
            out.push(v.set("proto", s.proto).set("local", s.local).set("peer", s.peer).set("port", s.port).set("users", owners)
                      .set("rtt", s.rtt < 0 ? js::Value() : js::Value(s.rtt)).set("sent", s.sent).set("recv", s.recv));
        }
        printf("%s\n", js::dump(out).c_str());
        return 0;
    }
    if (!args.empty() && args[0] == "map") {
        std::vector<Net> nets;
        for (size_t i = 1; i < args.size(); i++) if (auto n = parseNet(args[i])) nets.push_back(*n);
        Prev keys;
        Seen st;
        st.seeded = true;
        js::Value out = js::Value::array();
        for (auto& g : group(parseEstablished(readStdin()), nets, nullptr, 0, keys)) out.push(groupJson(g, st, true, now()));
        printf("%s\n", js::dump(out).c_str());
        return 0;
    }
    if (args.size() == 2 && args[0] == "listening") {
        Firewall fw = firewall(args[1]);
        printf("%s\n", js::dump(listenJson(parseListening(readStdin(), 32768), fw)).c_str());
        return 0;
    }
    if (args.size() == 2 && args[0] == "firewall") { printf("%s\n", js::dump(firewallJson(firewall(args[1]))).c_str()); return 0; }
    if (args.size() >= 2 && args[0] == "zone") {
        std::vector<Net> nets;
        for (size_t i = 2; i < args.size(); i++) if (auto n = parseNet(args[i])) nets.push_back(*n);
        printf("%s\n", zone(args[1], nets).c_str());
        return 0;
    }
    fprintf(stderr, "usage: zoria-helper sonar watch [SECONDS] | check | quiet PROGRAM | loud PROGRAM | block IP... | unblock IP...\n");
    return 2;
}

}  // namespace sonar
