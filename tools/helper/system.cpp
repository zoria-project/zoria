// system.cpp — small readers the shell asks now and then.
//   revish-helper sched            systemd timers (system and user) and your crontab, for the SCHEDULED panel
//   revish-helper mono-theme NAME  whether an icon theme is drawn in one colour ("true" / "false")
#include "common.hpp"
#include "parts.hpp"

#include <algorithm>
#include <cstdio>
#include <map>
#include <regex>
#include <set>

using namespace helper;

namespace sched {

using Block = std::map<std::string, std::string>;

static std::vector<Block> blocks(const std::string& text) {
    std::vector<Block> out;
    Block cur;
    for (auto& line : split(text, '\n')) {
        if (trim(line).empty()) { if (!cur.empty()) { out.push_back(cur); cur.clear(); } continue; }
        auto eq = line.find('=');
        cur[line.substr(0, eq)] = eq == std::string::npos ? "" : line.substr(eq + 1);
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

static long long ts(const std::string& v) {
    if (v.size() < 2 || v[0] != '@') return 0;
    return atoll(v.c_str() + 1);
}

static std::string get(const Block& b, const std::string& k) { auto it = b.find(k); return it == b.end() ? "" : it->second; }

static js::Value timers(bool user) {
    std::vector<std::string> base = {"systemctl", "--no-pager"};
    if (user) base.push_back("--user");
    auto with = [&](std::vector<std::string> more) { auto c = base; c.insert(c.end(), more.begin(), more.end()); return c; };
    std::set<std::string> names;
    for (auto& line : split(run(with({"list-units", "--type=timer", "--all", "--plain", "--no-legend"}), 10000), '\n')) {
        auto f = splitWs(line);
        if (!f.empty()) names.insert(f[0]);
    }
    for (auto& line : split(run(with({"list-unit-files", "--type=timer", "--no-legend"}), 10000), '\n')) {
        auto f = splitWs(line);
        if (!f.empty() && f[0].find('@') == std::string::npos) names.insert(f[0]);   // templates need an instance
    }
    std::vector<std::string> list;
    for (auto& n : names) if (endsWith(n, ".timer")) list.push_back(n);
    js::Value out = js::Value::array();
    if (list.empty()) return out;
    auto cmd = with({"show", "--timestamp=unix", "-p", "Id,Unit,UnitFileState,ActiveState,Description,TimersCalendar,TimersMonotonic,NextElapseUSecRealtime,LastTriggerUSec,FragmentPath"});
    cmd.insert(cmd.end(), list.begin(), list.end());
    auto tl = blocks(run(cmd, 10000));
    std::vector<std::string> svcs;
    for (auto& t : tl) if (!get(t, "Unit").empty()) svcs.push_back(get(t, "Unit"));
    std::map<std::string, Block> sl;
    if (!svcs.empty()) {
        auto c = with({"show", "--timestamp=unix", "-p", "Id,Description,Result,ExecMainStatus,ActiveState,ExecMainExitTimestamp"});
        c.insert(c.end(), svcs.begin(), svcs.end());
        for (auto& s : blocks(run(c, 10000))) sl[get(s, "Id")] = s;
    }
    static const std::regex schedRe("\\{\\s*(\\w+)=([^;]+?)\\s*;");
    for (auto& t : tl) {
        std::string svc = get(t, "Unit");
        Block s = sl.count(svc) ? sl[svc] : Block{};
        std::string sched;
        for (auto key : {"TimersCalendar", "TimersMonotonic"}) {
            std::string v = get(t, key);
            for (std::sregex_iterator it(v.begin(), v.end(), schedRe), end; it != end; ++it)
                sched += (sched.empty() ? "" : "  ") + (*it)[1].str() + "=" + trim((*it)[2].str());
        }
        std::string active = get(s, "ActiveState"), path = get(t, "FragmentPath");
        js::Value v = js::Value::object();
        out.push(v.set("scope", user ? "user" : "system").set("timer", get(t, "Id")).set("service", svc)
                  .set("desc", !get(s, "Description").empty() ? get(s, "Description") : get(t, "Description"))
                  .set("enabled", get(t, "UnitFileState")).set("active", get(t, "ActiveState"))
                  .set("next", ts(get(t, "NextElapseUSecRealtime"))).set("last", ts(get(t, "LastTriggerUSec")))
                  .set("result", get(s, "Result")).set("status", get(s, "ExecMainStatus"))
                  .set("running", active == "active" || active == "activating").set("schedule", sched).set("path", path)
                  .set("ours", path.find("/.config/systemd/user/") != std::string::npos));
    }
    return out;
}

static js::Value cron() {
    js::Value rows = js::Value::array();
    static const std::regex var("^\\w+=");
    for (auto& line : split(run({"sh", "-c", "crontab -l 2>/dev/null"}, 10000), '\n')) {
        std::string s = trim(line);
        if (s.empty() || s[0] == '#' || std::regex_search(s, var)) continue;
        js::Value r = js::Value::object();
        if (s[0] == '@') {
            auto sp = s.find_first_of(" \t");
            rows.push(r.set("when", s.substr(0, sp)).set("cmd", sp == std::string::npos ? "" : trim(s.substr(sp))));
            continue;
        }
        // five fields, then the command (which keeps its own spaces)
        size_t i = 0;
        std::string when;
        int fields = 0;
        while (fields < 5 && i < s.size()) {
            while (i < s.size() && isspace((unsigned char)s[i])) i++;
            size_t j = i;
            while (j < s.size() && !isspace((unsigned char)s[j])) j++;
            if (j == i) break;
            when += (fields ? " " : "") + s.substr(i, j - i);
            fields++;
            i = j;
        }
        std::string cmd = trim(i < s.size() ? s.substr(i) : "");
        if (fields == 5 && !cmd.empty()) rows.push(r.set("when", when).set("cmd", cmd));
    }
    return rows;
}

int main(const std::vector<std::string>&) {
    js::Value out = js::Value::object();
    printf("%s\n", js::dump(out.set("system", timers(false)).set("user", timers(true)).set("cron", cron())).c_str());
    return 0;
}

}  // namespace sched

namespace icons {

// explicitly monochrome icon sets, without taking every KDE theme for one (Breeze follows the colour scheme but has
// coloured application icons)
bool monochrome(const std::string& theme) {
    if (theme.empty() || theme.find('/') != std::string::npos) return false;
    for (auto& root : iconRoots()) {
        std::string text;
        if (!readFile(root + "/" + theme + "/index.theme", text)) continue;
        auto ini = readIni(text);
        std::string explicitly = lower(iniGet(ini, "Icon Theme", "X-ReviSH-Monochrome"));
        if (explicitly == "true" || explicitly == "false") return explicitly == "true";
        std::string identity = theme + " " + iniGet(ini, "Icon Theme", "Name") + " " + iniGet(ini, "Icon Theme", "Comment");
        static const std::regex re("monochrom|(?:^|[- _])mono(?:[- _]|$)|\\byamis\\b|aspr(?:o|ó)mauros", std::regex::icase);
        return std::regex_search(identity, re);
    }
    return false;
}

int main(const std::vector<std::string>& args) {
    printf("%s\n", args.size() == 1 && monochrome(args[0]) ? "true" : "false");
    return 0;
}

}  // namespace icons
