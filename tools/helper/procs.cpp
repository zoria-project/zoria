// procs.cpp — processes from /proc (what they cost, who started whom) and Hyprland's socket.
#include "common.hpp"
#include "parts.hpp"

#include <unistd.h>

#include <algorithm>
#include <regex>

using namespace helper;

namespace procs {

const long CLK = sysconf(_SC_CLK_TCK);
const long PAGE = sysconf(_SC_PAGESIZE);

// /proc/PID/stat; the name sits in brackets and may hold spaces and brackets itself
bool parseStat(const std::string& text, Proc& p) {
    auto l = text.find('('), r = text.rfind(')');
    if (l == std::string::npos || r == std::string::npos || r < l || r + 2 > text.size()) return false;
    p.comm = text.substr(l + 1, r - l - 1);
    auto f = splitWs(text.substr(r + 2));
    // after the name: state(3) ppid(4) ... utime(14) stime(15) ... starttime(22)
    if (f.size() < 20) return false;
    try {
        p.ppid = std::stoi(f[1]);
        p.ticks = std::stoll(f[11]) + std::stoll(f[12]);
        p.start = std::stoll(f[19]);
    } catch (...) { return false; }
    return true;
}

Table read(const std::string& root) {
    Table out;
    std::string text;
    for (auto& d : listDir(root)) {
        if (d.empty() || d.size() > 9 || !std::all_of(d.begin(), d.end(), [](unsigned char c) { return isdigit(c); })) continue;
        Proc p;
        if (!readFile(root + "/" + d + "/stat", text) || !parseStat(text, p)) continue;
        if (!readFile(root + "/" + d + "/statm", text)) continue;
        auto m = splitWs(text);
        if (m.size() < 3) continue;
        try { p.priv = std::max(0LL, std::stoll(m[1]) - std::stoll(m[2])) * PAGE; } catch (...) { continue; }   // resident - shared
        out[std::stoi(d)] = p;
    }
    return out;
}

std::unordered_map<int, std::vector<int>> children(const Table& t) {
    std::unordered_map<int, std::vector<int>> kids;
    for (auto& [pid, p] : t) kids[p.ppid].push_back(pid);
    return kids;
}

std::vector<int> tree(int pid, const std::unordered_map<int, std::vector<int>>& kids) {
    std::vector<int> out, todo{pid};
    while (!todo.empty()) {
        int p = todo.back();
        todo.pop_back();
        out.push_back(p);
        auto it = kids.find(p);
        if (it != kids.end()) todo.insert(todo.end(), it->second.begin(), it->second.end());
    }
    return out;
}

long long bootTime(const std::string& root) {
    for (auto& line : split(readFile(root + "/stat"), '\n'))
        if (startsWith(line, "btime ")) try { return std::stoll(line.substr(6)); } catch (...) {}
    return (long long)now();
}

int owner(int pid, const std::string& root) {
    for (auto& line : split(readFile(root + "/" + std::to_string(pid) + "/status"), '\n'))
        if (startsWith(line, "Uid:")) {
            auto f = splitWs(line);
            if (f.size() > 1) try { return std::stoi(f[1]); } catch (...) {}
        }
    return -1;
}

std::unordered_map<int, int> parseSsCounts(const std::string& text) {
    static const std::regex pidRe("pid=(\\d+)");
    std::unordered_map<int, int> out;
    for (auto& line : split(text, '\n')) {
        std::vector<int> seen;
        for (std::sregex_iterator it(line.begin(), line.end(), pidRe), end; it != end; ++it) {
            if ((*it)[1].length() > 9) continue;
            int pid = std::stoi((*it)[1]);
            if (std::find(seen.begin(), seen.end(), pid) == seen.end()) { seen.push_back(pid); out[pid]++; }
        }
    }
    return out;
}

}  // namespace procs

namespace hypr {

static std::string socketPath() {
    std::string sig = env("HYPRLAND_INSTANCE_SIGNATURE");
    if (sig.empty()) return "";
    std::string p = env("XDG_RUNTIME_DIR", "/run/user/" + std::to_string(getuid())) + "/hypr/" + sig + "/.socket.sock";
    return exists(p) ? p : "/tmp/hypr/" + sig + "/.socket.sock";
}

std::string request(const std::string& cmd) {
    int fd = connectUnix(socketPath());
    if (fd < 0) return "";
    std::string out = sendAll(fd, cmd) ? recvAll(fd) : "";
    close(fd);
    return out;
}

js::Value json(const std::string& what) { return js::parse(request("j/" + what)); }

bool dispatch(const std::string& lua, const std::string& classic, const std::string& arg) {
    if (trim(request("dispatch " + lua)) == "ok") return true;
    return trim(request("dispatch " + classic + (arg.empty() ? "" : " " + arg))) == "ok";
}

}  // namespace hypr
