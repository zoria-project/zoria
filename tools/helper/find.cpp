// find.cpp — files by their names, for the launcher (services/FileFinder.qml; the user, 2026-12-22). One pass over the home
// folder when it starts, kept in memory while the launcher is open, and gone with it: no index on the disk, no service.
//
//   zoria-helper find [FOLDER]      each line on stdin is a text to look for; for each a line of JSON on stdout:
//                                   {"words", "done", "index", "files": [{"path", "name", "place", "dir", "size", "when",
//                                   "program", "picture"}], "more"}. While the pass is still under way ("done": false) the
//                                   last answer comes again when there is more to say. It ends when stdin does.
//     moon                          names with "moon", three at most
//     ~/Notes<TAB>moon              the same inside that folder and below it, eight at most; without words its newest files
//     ~/No                          a path being typed: the folders it may become. "exact": it is one already; "label": it is
//                                   one, then a space and "words" to look for in it, and no folder's name goes on that way
//
// A name matches as in INDEX's own search (the text as it is written, in any case), so "more" is what INDEX would show too.
// Left out: hidden names, links, what programs make for themselves (SKIP), and every other file system (a stick, a
// server: nothing here may wait for one). The content of a file is not read, but for the first two to four bytes of one
// that may be run, and only of those shown.
#include "common.hpp"
#include "json.hpp"
#include "parts.hpp"

#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <deque>
#include <mutex>
#include <set>
#include <thread>
#include <unordered_map>

using namespace helper;

namespace finder {

static const std::set<std::string> SKIP = {"node_modules", "build", "__pycache__"};
static const std::set<std::string> PROGRAMS = {"sh", "bash", "zsh", "fish", "run", "bin", "appimage", "deb", "rpm", "exe", "msi", "bat", "cmd", "ps1",
                                               "jar", "desktop", "py", "pl", "rb", "scr", "com", "vbs", "apk", "flatpakref"};
static const std::set<std::string> PICTURES = {"png", "jpg", "jpeg", "webp", "gif", "svg", "bmp"};
static const size_t MOST = 500000, SHOWN = 3, SHOWN_INSIDE = 8;
static const double LONGEST = 15;                 // seconds: a cold disk with a great many folders

struct Item { int dir; bool folder; std::string name, low; double when = 0; long long size = 0; enum { New, There, Gone } state = New; };

static std::mutex lock;
static std::vector<std::string> dirs;             // [0] is where it began
static std::deque<Item> items;
static bool done = false;

// small letters of Latin, Greek and Cyrillic; false when the bytes are no UTF-8 (such a name cannot be passed on in JSON)
bool fold(const std::string& in, std::string& out) {
    out.clear();
    for (size_t i = 0; i < in.size();) {
        unsigned char c = (unsigned char)in[i];
        int n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        if (n == 0 || i + size_t(n) > in.size()) return false;
        for (int k = 1; k < n; k++) if (((unsigned char)in[i + size_t(k)] >> 6) != 2) return false;
        if (n == 1) out += char(c >= 'A' && c <= 'Z' ? c + 32 : c);
        else if (n > 2) out.append(in, i, size_t(n));
        else {
            unsigned u = (c & 31u) << 6 | ((unsigned char)in[i + 1] & 63u);
            if (u >= 0xC0 && u <= 0xDE && u != 0xD7) u += 32;
            else if ((u >= 0x139 && u <= 0x148) || (u >= 0x179 && u <= 0x17E)) u += u & 1;
            else if (u == 0x178) u = 0xFF;
            else if (u >= 0x100 && u <= 0x177 && u != 0x130 && u != 0x131 && u != 0x138) u |= 1;
            else if (u >= 0x391 && u <= 0x3A9) u += 32;
            else if (u >= 0x410 && u <= 0x42F) u += 32;
            else if (u >= 0x400 && u <= 0x40F) u += 80;
            out += char(0xC0 | u >> 6);
            out += char(0x80 | (u & 63));
        }
        i += size_t(n);
    }
    return true;
}

static void walk(std::string base) {
    const double end = now() + LONGEST;
    struct stat top;
    if (stat(base.c_str(), &top) == 0) {
        { std::lock_guard<std::mutex> hold(lock); dirs.push_back(base); }
        size_t count = 0;
        for (size_t at = 0; count < MOST && now() < end; at++) {        // the nearest folders first
            std::string dir;
            { std::lock_guard<std::mutex> hold(lock); if (at >= dirs.size()) break; dir = dirs[at]; }
            int fd = open(dir.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | (at ? O_NOFOLLOW : 0));
            struct stat here;
            if (fd < 0) continue;
            if (fstat(fd, &here) != 0 || here.st_dev != top.st_dev) { close(fd); continue; }
            DIR* d = fdopendir(fd);
            if (!d) { close(fd); continue; }
            std::vector<Item> found;
            std::vector<std::string> below;
            while (dirent* e = readdir(d)) {
                if (e->d_name[0] == '.') continue;
                int type = e->d_type;
                if (type == DT_UNKNOWN) {
                    struct stat st;
                    if (fstatat(fd, e->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0) continue;
                    type = S_ISDIR(st.st_mode) ? DT_DIR : S_ISREG(st.st_mode) ? DT_REG : DT_LNK;
                }
                if (type != DT_DIR && type != DT_REG) continue;
                Item it{int(at), type == DT_DIR, e->d_name, ""};
                if ((it.folder && SKIP.count(it.name)) || !fold(it.name, it.low)) continue;
                if (it.folder) below.push_back((dir == "/" ? "" : dir) + "/" + it.name);
                found.push_back(std::move(it));
            }
            closedir(d);
            count += found.size();
            std::lock_guard<std::mutex> hold(lock);
            for (auto& it : found) items.push_back(std::move(it));
            for (auto& b : below) dirs.push_back(std::move(b));
        }
    }
    std::lock_guard<std::mutex> hold(lock);
    done = true;
}

// what any program said it opened lately (recently-used.xbel, the freedesktop.org list): path -> when
static std::unordered_map<std::string, double> recent() {
    std::unordered_map<std::string, double> out;
    const std::string text = readFile(env("XDG_DATA_HOME", env("HOME") + "/.local/share") + "/recently-used.xbel");
    auto attr = [](const std::string& tag, const char* name) {
        size_t a = tag.find(std::string(" ") + name + "=\"");
        if (a == std::string::npos) return std::string();
        a += strlen(name) + 3;
        return tag.substr(a, tag.find('"', a) - a);
    };
    for (size_t at = 0; (at = text.find("<bookmark ", at)) != std::string::npos;) {
        size_t end = text.find('>', at);
        if (end == std::string::npos) break;
        const std::string tag = text.substr(at, end - at), href = attr(tag, "href");
        at = end;
        if (!startsWith(href, "file:///")) continue;
        std::string path;
        for (size_t i = 7; i < href.size(); i++) {
            if (href[i] == '%' && i + 2 < href.size()) { path += char(strtol(href.substr(i + 1, 2).c_str(), nullptr, 16)); i += 2; }
            else if (href.compare(i, 5, "&amp;") == 0) { path += '&'; i += 4; }
            else if (href.compare(i, 6, "&apos;") == 0) { path += '\''; i += 5; }
            else path += href[i];
        }
        double when = 0;
        for (const char* k : {"modified", "visited"}) {
            struct tm t {};
            if (strptime(attr(tag, k).c_str(), "%Y-%m-%dT%H:%M:%S", &t)) when = std::max(when, double(timegm(&t)));
        }
        out[path] = std::max(out[path], when);
    }
    return out;
}

static std::string ending(const std::string& low) {
    size_t dot = low.rfind('.');
    return dot == std::string::npos || dot == 0 ? "" : low.substr(dot + 1);
}
// one that Enter must not start: by its ending, or marked to be run and beginning as a program or a script does
static bool program(const std::string& path, const std::string& low, mode_t mode) {
    if (PROGRAMS.count(ending(low))) return true;
    if (!(mode & 0111)) return false;
    char b[4] = {};
    int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOFOLLOW);
    if (fd < 0) return true;
    ssize_t n = read(fd, b, 4);
    close(fd);
    return n < 0 || (n >= 2 && b[0] == '#' && b[1] == '!') || (n == 4 && memcmp(b, "\177ELF", 4) == 0);
}

static std::string home() { return env("ZORIA_FIND_ROOT", env("HOME")); }
static std::string tilde(const std::string& dir) {
    const std::string h = home();
    return dir == h ? "~" : startsWith(dir, h + "/") ? "~" + dir.substr(h.size()) : dir;
}
static js::Value describe(const std::string& dir, const std::string& name, const std::string& low, bool folder) {
    const std::string path = (dir == "/" ? "" : dir) + "/" + name;
    struct stat st {};
    lstat(path.c_str(), &st);
    js::Value f = js::Value::object();
    f.set("path", path).set("name", name).set("place", tilde(dir));
    f.set("dir", js::Value(folder)).set("size", (long long)st.st_size).set("when", (long long)st.st_mtime);
    f.set("program", js::Value(!folder && program(path, low, st.st_mode)));
    f.set("picture", js::Value(!folder && PICTURES.count(ending(low)) > 0));
    return f;
}

// "~/No": the folders it may become, the first eight by their names
static void typedPath(const std::string& typed, js::Value& out, js::Value& files) {
    std::string low, one;
    if (!fold(typed, low)) return;
    const std::string bare = low.size() > 2 && low.back() == '/' ? low.substr(0, low.size() - 1) : low;
    std::vector<std::pair<std::string, size_t>> fit;
    std::string exact, label;
    for (size_t i = 0; i < dirs.size(); i++) {
        const std::string t = tilde(dirs[i]);
        if (t.size() < 3 || t[0] != '~' || !fold(t, one)) continue;
        if (one == bare && (exact.empty() || t == typed)) exact = t;
        if (startsWith(one, low)) { if (one.find('/', low.size()) == std::string::npos) fit.push_back({one, i}); }
        else if (startsWith(low, one + " ") && low.find('/', one.size()) == std::string::npos && t.size() > label.size()) label = t;
    }
    const size_t n = std::min(SHOWN_INSIDE, fit.size());
    std::partial_sort(fit.begin(), fit.begin() + long(n), fit.end());
    for (size_t i = 0; i < n; i++) {
        const std::string& path = dirs[fit[i].second];
        const size_t slash = path.rfind('/');
        files.push(describe(slash == 0 ? "/" : path.substr(0, slash), path.substr(slash + 1), "", true));
    }
    out.set("exact", exact).set("label", done && fit.empty() ? label : "");      // before the pass is over another may still come
}

static std::string answer(const std::string& words, const std::unordered_map<std::string, double>& used, bool& finished) {
    std::string low;
    js::Value out = js::Value::object(), files = js::Value::array();
    size_t all = 0;
    std::lock_guard<std::mutex> hold(lock);
    finished = done;
    const size_t tab = words.find('\t');
    const bool inside = tab != std::string::npos;
    if (!inside && startsWith(words, "~/")) typedPath(words, out, files);
    else if (fold(inside ? words.substr(tab + 1) : words, low) && (inside || !low.empty())) {
        std::vector<char> in;                                    // by folder: is it the one, or below it
        if (inside) {
            const std::string at = words[0] == '~' ? home() + words.substr(1, tab - 1) : words.substr(0, tab);
            for (const auto& d : dirs) in.push_back(d == at || startsWith(d, at + "/"));
        }
        auto pathOf = [](const Item& it) { return (dirs[size_t(it.dir)] == "/" ? "" : dirs[size_t(it.dir)]) + "/" + it.name; };
        struct Hit { int rank; Item* it; };
        std::vector<Hit> hits;
        for (auto& it : items) {
            if (inside && (!in[size_t(it.dir)] || (low.empty() && it.folder))) continue;
            size_t p = it.low.find(low);
            if (p == std::string::npos) continue;
            if (it.state == Item::New) {
                struct stat st;
                const std::string path = pathOf(it);
                it.state = Item::Gone;                                   // meanwhile
                if (lstat(path.c_str(), &st) == 0) {
                    it.state = Item::There;
                    it.when = double(st.st_mtime);                       // 0 is a date too: 1970, from an unpacked archive
                    it.size = (long long)st.st_size;
                    auto u = used.find(path);
                    if (u != used.end()) it.when = std::max(it.when, u->second);
                }
            }
            if (it.state == Item::There) hits.push_back({it.low == low ? 0 : p == 0 ? 1 : 2, &it});
        }
        all = hits.size();
        const size_t n = std::min(inside ? SHOWN_INSIDE : SHOWN, all);
        std::partial_sort(hits.begin(), hits.begin() + long(n), hits.end(), [](const Hit& a, const Hit& b) {
            if (a.rank != b.rank) return a.rank < b.rank;
            if (a.it->when != b.it->when) return a.it->when > b.it->when;
            return a.it->dir != b.it->dir ? a.it->dir < b.it->dir : a.it->name < b.it->name;
        });
        for (size_t i = 0; i < n; i++) files.push(describe(dirs[size_t(hits[i].it->dir)], hits[i].it->name, hits[i].it->low, hits[i].it->folder));
        all -= n;
    }
    out.set("words", words).set("done", js::Value(finished)).set("index", js::Value(exists(g_root + "/bin/zoria-files")));
    out.set("files", std::move(files)).set("more", (long long)all);
    return js::dump(out);
}

int main(const std::vector<std::string>& args) {
    std::string base = !args.empty() ? args[0] : env("ZORIA_FIND_ROOT", env("ZORIA_TEST").empty() ? env("HOME") : "/nonexistent");      // a test never sees a real home
    while (base.size() > 1 && base.back() == '/') base.pop_back();
    if (base.empty()) return 1;
    std::thread(walk, base).detach();
    const auto used = recent();
    std::string in, words, said;
    bool asked = false, finished = false;
    while (true) {
        pollfd p{0, POLLIN, 0};
        int n = poll(&p, 1, asked && !finished ? 150 : -1);
        if (n < 0) continue;
        if (n > 0) {
            char buf[4096];
            ssize_t got = read(0, buf, sizeof buf);
            if (got <= 0) break;
            in.append(buf, size_t(got));
            size_t end = in.rfind('\n');
            if (end == std::string::npos) continue;
            size_t start = end == 0 ? std::string::npos : in.rfind('\n', end - 1);      // only the last one: the others are typed over
            words = in.substr(start == std::string::npos ? 0 : start + 1, end - (start == std::string::npos ? 0 : start + 1));
            in.erase(0, end + 1);
            asked = true;
            said.clear();
        }
        const std::string a = answer(words, used, finished);
        if (a == said) continue;
        said = a;
        if (printf("%s\n", a.c_str()) < 0 || fflush(stdout) != 0) break;
    }
    fflush(stdout);
    _exit(0);                                      // the pass may still be under way
}

}  // namespace finder
