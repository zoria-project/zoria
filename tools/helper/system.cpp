// system.cpp — small readers the shell asks now and then.
//   zoria-helper sched            systemd timers (system and user) and your crontab, for the SCHEDULED panel; without
//                                 systemd only the crontab, and "init" says so
//   zoria-helper mono-theme NAME  whether an icon theme is drawn in one colour ("true" / "false")
#include "common.hpp"
#include "parts.hpp"

#include <sstream>
#include <unistd.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <regex>
#include <set>
#include <unordered_map>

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
    std::string name;                                               // ZORIA's mark above a line: "# ZORIA: name — words"
    for (auto& line : split(run({"sh", "-c", "crontab -l 2>/dev/null"}, 10000), '\n')) {
        std::string s = trim(line);
        if (startsWith(s, "# ZORIA: ")) { name = s.substr(9); continue; }
        if (s.empty() || s[0] == '#' || std::regex_search(s, var)) { name.clear(); continue; }
        js::Value r = js::Value::object();
        r.set("line", line).set("name", name);
        name.clear();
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
    const bool sd = systemd();
    int none = 1;
    run({"sh", "-c", "command -v crontab"}, 3000, &none);
    out.set("init", sd ? "systemd" : "openrc").set("crontab", none == 0);
    printf("%s\n", js::dump(out.set("system", sd ? timers(false) : js::Value::array()).set("user", sd ? timers(true) : js::Value::array()).set("cron", cron())).c_str());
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
        std::string explicitly = lower(iniGet(ini, "Icon Theme", "X-ZORIA-Monochrome"));
        if (explicitly == "true" || explicitly == "false") return explicitly == "true";
        std::string identity = theme + " " + iniGet(ini, "Icon Theme", "Name") + " " + iniGet(ini, "Icon Theme", "Comment");
        static const std::regex re("monochrom|(?:^|[- _])mono(?:[- _]|$)|\\byamis\\b|aspr(?:o|ó)mauros", std::regex::icase);
        return std::regex_search(identity, re);
    }
    return false;
}

static std::string detectActiveTheme();

// mono-theme THEME; with no theme, or an empty one: the theme the shell falls back on by itself (icons map with none)
int main(const std::vector<std::string>& args) {
    std::string theme = args.size() == 1 ? args[0] : "";
    if (theme.empty()) theme = detectActiveTheme();
    printf("%s\n", monochrome(theme) ? "true" : "false");
    return 0;
}

static std::vector<std::string> allIconRoots() {
    std::vector<std::string> out;
    std::string extra = env("ZORIA_ICON_DIRS");
    if (!extra.empty()) {
        for (auto& p : split(extra, ':'))
            if (!trim(p).empty()) out.push_back(trim(p));
    }
    for (auto& r : iconRoots()) out.push_back(r);
    return out;
}

static std::string detectActiveTheme() {
    std::string base = env("ZORIA_BASE_CONFIG_HOME");
    if (base.empty()) base = configHome();
    // a theme that is named but not on this computer (a setting copied from another one, a package removed) is no
    // theme: the next source is asked, down to what ZORIA installs itself
    auto here = [](const std::string& t) {
        if (t.empty() || t.find('/') != std::string::npos) return false;
        for (auto& r : allIconRoots()) if (exists(r + "/" + t + "/index.theme")) return true;
        return false;
    };
    std::string st = trim(split(readFile(base + "/zoria/icon-theme"), '\n')[0]);
    if (here(st)) return st;
    std::string inText;
    if (readFile(base + "/zoria/input.json", inText)) {
        try {
            js::Value d = js::parse(inText);
            if (d["iconTheme"].isStr() && here(trim(d["iconTheme"].s))) return trim(d["iconTheme"].s);
        } catch (const std::exception&) {}
    }
    auto qini = readIni(readFile(configHome() + "/qt6ct/qt6ct.conf"));
    std::string qt = trim(iniGet(qini, "Appearance", "icon_theme"));
    if (here(qt)) return qt;
    // a full colour set if there is one; else the sets ZORIA's installer brings (assets/icon-themes), which cover far
    // more applications than Adwaita does; hicolor alone has almost nothing
    for (auto cand : {"Papirus-Dark", "Papirus", "breeze-dark", "breeze", "Suru++-Asprómauros", "Cawnonical Mono-Glyph Icon Suite (Black)", "Adwaita", "hicolor"})
        for (auto& r : allIconRoots())
            if (exists(r + "/" + cand + "/index.theme")) return cand;
    return "hicolor";
}

static void collectInheritedThemes(const std::string& theme, const std::vector<std::string>& roots,
                                   std::vector<std::string>& order, std::set<std::string>& seen) {
    std::string t = trim(theme);
    if (t.empty() || t.find('/') != std::string::npos || seen.count(t)) return;
    seen.insert(t);
    order.push_back(t);
    for (auto& r : roots) {
        std::string idxText;
        if (!readFile(r + "/" + t + "/index.theme", idxText)) continue;
        auto ini = readIni(idxText);
        std::string inh = iniGet(ini, "Icon Theme", "Inherits");
        for (auto& parent : split(inh, ','))
            collectInheritedThemes(parent, roots, order, seen);
        break;
    }
}

static int scoreIconPath(const std::string& rel, const std::string& ext) {
    int s = (ext == ".svg") ? 500 : (ext == ".png") ? 400 : 150;
    if (rel.find("apps") != std::string::npos) s += 200;
    else if (rel.find("places") != std::string::npos || rel.find("devices") != std::string::npos) s += 140;
    else if (rel.find("Categories") != std::string::npos || rel.find("categories") != std::string::npos) s += 120;
    if (rel.find("scalable") != std::string::npos) s += 90;
    else if (rel.find("64") != std::string::npos || rel.find("48") != std::string::npos) s += 80;
    else if (rel.find("32") != std::string::npos || rel.find("24") != std::string::npos) s += 50;
    else if (rel.find("128") != std::string::npos || rel.find("256") != std::string::npos) s += 70;
    if (rel.find("@2x") != std::string::npos) s -= 15;
    return s;
}

static std::unordered_map<std::string, std::string> buildThemeMap(const std::string& requestedTheme) {
    namespace fs = std::filesystem;
    std::vector<std::string> roots = allIconRoots();
    std::string start = !trim(requestedTheme).empty() ? trim(requestedTheme) : detectActiveTheme();
    std::vector<std::string> themes;
    std::set<std::string> seen;
    collectInheritedThemes(start, roots, themes, seen);
    collectInheritedThemes("hicolor", roots, themes, seen);

    std::unordered_map<std::string, std::string> result;
    std::error_code ec;

    // where the monochrome themes of the chain are (the key starts with a space: no icon is named so). An icon from
    // one of them is drawn in the surface's ink; one from anywhere else keeps its own colours.
    std::string monoDirs;
    for (auto& th : themes)
        if (monochrome(th))
            for (auto& r : roots)
                if (fs::is_directory(fs::path(r) / th, ec)) monoDirs += (monoDirs.empty() ? "" : "\n") + r + "/" + th + "/";
    result[" mono"] = monoDirs;

    for (auto& th : themes) {
        std::unordered_map<std::string, std::pair<int, std::string>> themeBest;
        for (auto& r : roots) {
            fs::path tdir = fs::path(r) / th;
            if (!fs::is_directory(tdir, ec)) continue;
            // Walk directories ourselves. recursive_directory_iterator with
            // follow_directory_symlink stats every icon alias as a possible
            // directory, and a depth check alone never stops a symlink loop.
            const auto prefix = tdir.native().size();
            auto visit = [&](auto& self, const fs::path& dir, int depth) -> void {
                std::error_code err;
                for (fs::directory_iterator it(dir, err), end; it != end; it.increment(err)) {
                    const auto& p = it->path();
                    const auto ext = lower(p.extension().string());
                    const bool link = it->is_symlink(err);
                    if (ext != ".svg" && ext != ".png" && ext != ".xpm") {
                        if (depth >= 4) continue;
                        // A size@2x link to its own sibling has identical files
                        // and always scores below it. Keep real HiDPI folders.
                        if (link) {
                            const auto name = p.filename().string();
                            if (name.size() > 3 && name.compare(name.size() - 3, 3, "@2x") == 0
                                && fs::read_symlink(p, err) == name.substr(0, name.size() - 3)) continue;
                        }
                        if (!it->is_directory(err)) continue;
                        if (link) {
                            bool cycle = false;
                            auto parent = dir;
                            for (int i = 0; i <= depth; ++i) {
                                if (fs::equivalent(p, parent, err)) { cycle = true; break; }
                                parent = parent.parent_path();
                            }
                            if (cycle) continue;
                        }
                        self(self, p, depth + 1);
                        continue;
                    }
                    if (!link && !it->is_regular_file(err)) continue;
                    const auto stem = p.stem().string();
                    if (stem.empty()) continue;
                    const int score = scoreIconPath(p.native().substr(prefix), ext);
                    auto best = themeBest.find(stem);
                    if (best == themeBest.end() || score > best->second.first)
                        themeBest[stem] = {score, p.string()};
                }
            };
            visit(visit, tdir, 0);
        }
        for (auto& [k, v] : themeBest)
            if (result.find(k) == result.end()) result[k] = v.second;
    }

    // Pixmaps fallback (/usr/share/pixmaps or custom root/../pixmaps)
    std::vector<std::string> pixDirs;
    if (env("ZORIA_ICON_DIRS").empty()) pixDirs.push_back("/usr/share/pixmaps");
    for (auto& r : roots) {
        fs::path sib = fs::path(r).parent_path() / "pixmaps";
        if (fs::is_directory(sib, ec)) pixDirs.push_back(sib.string());
    }
    for (auto& pd : pixDirs) {
        if (!fs::is_directory(pd, ec)) continue;
        for (auto& entry : fs::directory_iterator(pd, ec)) {
            if (ec) { ec.clear(); continue; }
            fs::path p = entry.path();
            std::string ext = lower(p.extension().string());
            if (ext != ".svg" && ext != ".png" && ext != ".xpm") continue;
            std::string stem = p.stem().string();
            if (!stem.empty() && result.find(stem) == result.end()) result[stem] = p.string();
        }
    }
    return result;
}

static bool validImageFile(const std::string& p) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::is_regular_file(p, ec)) return false;
    auto sz = fs::file_size(p, ec);
    if (ec || sz < 8) return false;
    FILE* f = fopen(p.c_str(), "rb");
    if (!f) return false;
    unsigned char hdr[64] = {0};
    size_t n = fread(hdr, 1, sizeof hdr - 1, f);
    fclose(f);
    if (n < 8) return false;
    // PNG magic
    if (hdr[0] == 0x89 && hdr[1] == 'P' && hdr[2] == 'N' && hdr[3] == 'G') return true;
    // SVG / XML / XPM text header
    std::string s((const char*)hdr, n);
    if (s.find("<svg") != std::string::npos || s.find("<?xml") != std::string::npos || s.find("<!DOCTYPE svg") != std::string::npos ||
        s.find("/* XPM */") != std::string::npos)
        return true;
    // ICO / JPEG / WebP / BMP
    if ((hdr[0] == 0xFF && hdr[1] == 0xD8) || (hdr[0] == 0 && hdr[1] == 0 && hdr[2] == 1 && hdr[3] == 0) ||
        (hdr[0] == 'R' && hdr[1] == 'I' && hdr[2] == 'F' && hdr[3] == 'F') || (hdr[0] == 'B' && hdr[1] == 'M'))
        return true;
    return false;
}

static std::string resolveSingle(const std::unordered_map<std::string, std::string>& mp, const std::string& raw) {
    std::string s = trim(raw);
    if (s.empty()) return "";
    if (startsWith(s, "file://")) s = s.substr(7);
    if (!s.empty() && s[0] == '/') return validImageFile(s) ? s : "";
    auto tryKey = [&](const std::string& k) -> std::string {
        auto it = mp.find(k);
        if (it != mp.end() && validImageFile(it->second)) return it->second;
        return "";
    };
    if (std::string r = tryKey(s); !r.empty()) return r;
    // Strip trailing .png/.svg/.xpm if a .desktop entry wrote Icon=foo.png
    for (auto ext : {".png", ".svg", ".xpm"}) {
        if (s.size() > strlen(ext) && lower(s.substr(s.size() - strlen(ext))) == ext) {
            std::string stem = s.substr(0, s.size() - strlen(ext));
            if (std::string r = tryKey(stem); !r.empty()) return r;
        }
    }
    if (std::string r = tryKey(lower(s)); !r.empty()) return r;
    return "";
}

int resolveMain(const std::vector<std::string>& args) {
    std::string cmd = args.empty() ? "map" : args[0];
    if (cmd == "map") {
        std::string theme = args.size() >= 2 ? args[1] : "";
        auto mp = buildThemeMap(theme);
        js::Value out = js::Value::object();
        // The map already has unique keys. Value::set would linearly search
        // all preceding entries for every one of the tens of thousands of names.
        out.o.reserve(mp.size());
        for (auto& [k, v] : mp) out.o.emplace_back(k, std::move(v));
        printf("%s\n", js::dump(out).c_str());
        return 0;
    }
    if (cmd == "lookup" && args.size() >= 2) {
        std::string theme = args[1];
        auto mp = buildThemeMap(theme);
        js::Value out = js::Value::object();
        for (size_t i = 2; i < args.size(); i++)
            out.set(args[i], resolveSingle(mp, args[i]));
        printf("%s\n", js::dump(out).c_str());
        return 0;
    }
    // every icon theme installed, each with where its own picture of a few well-known names is (the gallery in the
    // settings: a theme is chosen by what it looks like): [{"theme", "label", "mono", "icons": [path or ""]}]
    if (cmd == "samples" && args.size() >= 2) {
        namespace fs = std::filesystem;
        std::error_code ec;
        std::vector<std::string> names(args.begin() + 1, args.end());
        std::set<std::string> seen;
        std::vector<std::pair<std::string, js::Value>> rows;
        for (auto& r : allIconRoots()) {
            for (auto& th : listDir(r)) {
                std::string dir = r + "/" + th, text;
                if (seen.count(th) || !readFile(dir + "/index.theme", text)) continue;
                auto ini = readIni(text);
                if (trim(iniGet(ini, "Icon Theme", "Directories")).empty() || lower(trim(iniGet(ini, "Icon Theme", "Hidden"))) == "true") continue;   // a cursor theme, or a hidden one
                seen.insert(th);
                std::vector<std::pair<int, std::string>> best(names.size(), {-1, ""});
                // only the folders the theme lists, and only these names in them: looking through every file of every
                // theme took ten seconds
                std::set<std::string> subs;
                for (auto key : {"Directories", "ScaledDirectories"}) {
                    std::stringstream list(iniGet(ini, "Icon Theme", key));
                    for (std::string sub; std::getline(list, sub, ',');)
                        if (sub = trim(sub); !sub.empty() && sub.find("..") == std::string::npos) subs.insert(sub);
                }
                for (auto& sub : subs) {
                    if (access((dir + "/" + sub).c_str(), X_OK) != 0) continue;
                    for (size_t i = 0; i < names.size(); i++) for (std::string ext : {".svg", ".png"}) {
                        std::string path = dir + "/" + sub + "/" + names[i] + ext;
                        if (access(path.c_str(), R_OK) != 0) continue;
                        int sc = scoreIconPath(path.substr(dir.size()), ext);
                        if (sc > best[i].first) best[i] = {sc, path};
                    }
                }
                js::Value icons = js::Value::array();
                int found = 0;
                for (auto& b : best) { icons.push(b.second); if (!b.second.empty()) found++; }
                if (found == 0) continue;                                 // nothing to show it by (hicolor, a fragment of a theme)
                std::string label = trim(iniGet(ini, "Icon Theme", "Name"));
                if (label.empty()) label = th;
                rows.push_back({lower(label), js::Value::object().set("theme", th).set("label", label).set("mono", monochrome(th)).set("icons", icons)});
            }
        }
        std::sort(rows.begin(), rows.end(), [](auto& a, auto& b) { return a.first < b.first; });
        js::Value out = js::Value::array();
        for (auto& row : rows) out.push(row.second);
        printf("%s\n", js::dump(out).c_str());
        return 0;
    }
    fprintf(stderr, "usage: zoria-helper icons map [THEME] | lookup THEME NAME... | samples NAME...\n");
    return 2;
}

}  // namespace icons
