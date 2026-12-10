// zaiacfs.cpp — Plan 9 FUSE3 Desktop Filesystem + Object Plumber + Linux Namespaces for ReviSH / ZAIAC.
//
//   bin/zaiacfs serve [--mount DIR] [--drop-dir DIR] [--rules FILE] [--state FILE] [--exit-on-eof]
//   bin/zaiacfs plumb [--rules FILE] [--verb VERB] [--extra ARG] TARGET...
//   bin/zaiacfs ns list | run [NS_OPTIONS...] [-- CMD...]
//   bin/zaiacfs unmount [DIR]
//
// Mounted at $XDG_RUNTIME_DIR/zaiac (by default) and exposed inside Linux namespaces at /zaiac.
// When run under the shell (services/ZaiacFs.qml), reads JSON-line state snapshots on stdin:
//   {"cmd":"state", "preset":"...", "workspace":1, "desktopMd":"...", "windows":[...], "clip":{...},
//    "media":{...}, "alerts":{...}, "sonar":{...}, "peers":[...], "nox":{...}, "locket":{...}, "strata":{...},
//    "panels":[{"key","label","glyph","hint","open"}], "pins":[{"id","name"}], "tasks":[{"id","text","day","at","habit"}]}
//   {"cmd":"quit"}
// And emits JSON-line events on stdout whenever any control file, Plumber sink, or RAVEN dropbox is written:
//   {"ev":"ready", "mount":"..."}
//   {"ev":"ctl", "line":"..."}
//   {"ev":"preset", "name":"..."}
//   {"ev":"workspace", "num":2}
//   {"ev":"win", "id":"1", "cmd":"focus"}
//   {"ev":"clip_set", "text":"..."}
//   {"ev":"media", "cmd":"toggle"}
//   {"ev":"alerts", "cmd":"notify ...", ...}
//   {"ev":"sonar", "cmd":"..."}
//   {"ev":"nox", "kind":"ask|attach|ctl", "text":"..."}
//   {"ev":"locket", "cmd":"..."}
//   {"ev":"strata_note", "text":"..."}
//   {"ev":"panel", "key":"notes", "cmd":"open|close|toggle"}
//   {"ev":"pin", "cmd":"add|remove|move", "id":"firefox", "by":-1}
//   {"ev":"task", "cmd":"done", "id":"..."}   {"ev":"task", "cmd":"add", "text":"buy milk 14:30"}
//   {"ev":"raven_send", "peer":"thinkpad", "name":"file.pdf", "path":"/run/.../file.pdf"}
//   {"ev":"plumb", "kind":"file", "verb":"lock", "target":"/tmp/a", "extra":"", "action":"locket:lock"}

#define FUSE_USE_VERSION 31
#include <fuse3/fuse.h>

#include "../helper/json.hpp"
#include "ns.hpp"
#include "plumber.hpp"

#include <fcntl.h>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using namespace zaiac;

namespace {

struct WindowInfo {
    std::string id;
    std::string app;
    std::string title;
    long long pid = 0;
    long long ws = 1;
    std::string geom;
    double cpu = 0.0;
    bool focused = false;
    bool minimized = false;
    bool floating = false;
    bool pinned = false;
};

struct PeerInfo {
    std::string id;
    std::string name;
    std::string slug; // filesystem-safe directory name
    std::string addr;
    std::string fp;
    bool known = false;
};

// A panel of the shell, as the launcher lists it.
struct PanelInfo {
    std::string key, label, glyph, hint;
    bool open = false;
};
// A pinned application, in the order of the dock.
struct PinInfo {
    std::string id, name;
};
// Something on today's checklist that is still open: a task, or a habit not yet done today.
struct TaskInfo {
    std::string id, text, day, at;
    bool habit = false;
    std::string file;   // its file's name under tasks/: what it says, made safe, and its id
};

struct DesktopState {
    std::string preset = "STANDARD";
    long long workspace = 1;
    std::string desktopMd = "# Desktop\n(waiting for shell state)\n";
    std::vector<WindowInfo> windows;
    std::string focusedWinId;
    std::string clipNow;
    std::string clipHistory;
    std::string mediaNow = "idle\n";
    std::string alertsActive;
    std::string alertsHistory;
    std::string sonarHosts;
    std::string sonarListen;
    std::string sonarFirewall;
    std::vector<PeerInfo> peers;
    std::string noxState = "offline\n";
    std::string locketEntries;
    std::string locketKeys;
    std::string strataToday;
    std::string strataNote;
    std::vector<PanelInfo> panels;
    std::vector<PinInfo> pins;
    std::vector<TaskInfo> tasks;

    std::string rulesPath;
    std::string rulesText;
    std::vector<PlumbRule> rules;
    std::deque<std::string> plumbLog;
};

struct OpenHandle {
    bool isDrop = false;
    bool isWrite = false;
    int fd = -1;
    std::string path;        // FUSE virtual path
    std::string peerSlug;
    std::string dropName;
    std::string stagedPath;
    std::string writeBuf;
    std::string readSnapshot;
};

struct Daemon {
    std::mutex mu;
    std::mutex outMu;
    DesktopState st;
    std::string mountDir;
    std::string dropDir;
    std::atomic<bool> stopping{false};
    struct fuse* fuseHandle = nullptr;
    uid_t uid = 0;
    gid_t gid = 0;
    time_t startedAt = 0;

    void emit(const js::Value& ev) {
        std::lock_guard<std::mutex> lk(outMu);
        std::string line = js::dump(ev) + "\n";
        fwrite(line.data(), 1, line.size(), stdout);
        fflush(stdout);
    }
};

Daemon g_d;

std::string envStr(const char* name, const std::string& def = "") {
    const char* v = std::getenv(name);
    return (v && *v) ? std::string(v) : def;
}

std::string defaultMountDir() {
    std::string rt = envStr("XDG_RUNTIME_DIR");
    if (!rt.empty()) return rt + "/zaiac";
    return "/tmp/zaiac-" + std::to_string(getuid());
}

std::string defaultDropDir() {
    std::string rt = envStr("XDG_RUNTIME_DIR");
    if (!rt.empty()) return rt + "/zaiac-drop";
    return "/tmp/zaiac-drop-" + std::to_string(getuid());
}

std::string defaultRulesPath() {
    std::string ov = envStr("ZAIAC_PLUMB_RULES");
    if (!ov.empty()) return ov;
    std::string cfg = envStr("XDG_CONFIG_HOME", envStr("HOME") + "/.config");
    return cfg + "/revish/plumbing.rules";
}

std::string slugify(const std::string& s) {
    std::string out;
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.') out += static_cast<char>(std::tolower(c));
        else if (c == ' ') out += '-';
    }
    while (!out.empty() && (out.front() == '.' || out.front() == '-')) out.erase(out.begin());
    return out.empty() ? "peer" : out;
}

std::string readTextFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return "";
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

bool writeTextFile(const std::string& path, const std::string& text) {
    std::error_code ec;
    fs::create_directories(fs::path(path).parent_path(), ec);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    return out.good();
}

std::string ensureNl(const std::string& s) {
    if (s.empty()) return "";
    return s.back() == '\n' ? s : s + "\n";
}

std::vector<std::string> splitPath(const char* path) {
    std::vector<std::string> parts;
    std::string s(path ? path : "");
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && s[i] == '/') i++;
        if (i >= s.size()) break;
        size_t j = s.find('/', i);
        if (j == std::string::npos) j = s.size();
        parts.push_back(s.substr(i, j - i));
        i = j;
    }
    return parts;
}

const WindowInfo* findWinLocked(const std::string& id) {
    for (const auto& w : g_d.st.windows)
        if (w.id == id) return &w;
    return nullptr;
}

// A name that can be a file's: no slash, no leading dot, nothing a shell would trip over.
bool safeName(const std::string& name) {
    if (name.empty() || name == "." || name == ".." || name.size() > 200) return false;
    for (unsigned char c : name)
        if (c == '/' || c < 0x20 || c == 0x7f) return false;
    return true;
}

const PanelInfo* findPanelLocked(const std::string& key) {
    for (const auto& p : g_d.st.panels)
        if (p.key == key) return &p;
    return nullptr;
}

const PinInfo* findPinLocked(const std::string& id) {
    for (const auto& p : g_d.st.pins)
        if (p.id == id) return &p;
    return nullptr;
}

const TaskInfo* findTaskLocked(const std::string& file) {
    for (const auto& t : g_d.st.tasks)
        if (t.file == file) return &t;
    return nullptr;
}

const PeerInfo* findPeerLocked(const std::string& slug) {
    for (const auto& p : g_d.st.peers)
        if (p.slug == slug || p.id == slug || p.name == slug) return &p;
    return nullptr;
}

std::string readmeTextLocked() {
    std::ostringstream ss;
    ss << "ZAIACFS — Plan 9 Desktop Filesystem & Object Plumber\n"
       << "=====================================================\n"
       << "Mountpoint: " << g_d.mountDir << "  (inside namespaces: /zaiac)\n"
       << "Preset:     " << g_d.st.preset << "  |  Workspace: " << g_d.st.workspace << "\n"
       << "Windows:    " << g_d.st.windows.size() << "  |  RAVEN peers: " << g_d.st.peers.size() << "\n\n"
       << "Paths:\n"
       << "  desktop.md               live desktop state as Markdown (Desktop-as-Text)\n"
       << "  preset                   read/write active preset name\n"
       << "  workspace                read/write active workspace number\n"
       << "  ctl                      write shell commands (preset, workspace, notify, lock, reload)\n"
       << "  plumb                    write any object/pipeline to route via Plan 9 Plumber\n"
       << "  plumb.log                recent plumbed objects and matched rules\n"
       << "  plumb.rules              read/write live Plumber rules\n"
       << "  win/                     live windows (index, current -> <id>, <id>/{app,title,pid,ws,geom,cpu,state,ctl})\n"
       << "  clip/                    clipboard (now [rw], history [ro])\n"
       << "  media/                   MPRIS player (now [ro], ctl [wo]: play|pause|toggle|next|prev)\n"
       << "  alerts/                  critical alerts & notifications (active, history, ctl)\n"
       << "  sonar/                   network connections & firewall (hosts, listen, firewall, ctl)\n"
       << "  peers/                   RAVEN LAN peers (index, <peer>/{info, drop/<file>})\n"
       << "  nox/                     local AI agent (state, ask, attach, ctl)\n"
       << "  locket/                  secrets metadata & file crypto (entries, keys, ctl — never raw secrets)\n"
       << "  strata/                  day journal (today, note [rw])\n"
       << "  panels/                  the shell's panels (index, <key>/{label,glyph,hint,state,ctl: open|close|toggle})\n"
       << "  pins/                    pinned applications (index, <id>: rm unpins, touch pins; ctl: add|remove|move ID [-1|1])\n"
       << "  tasks/                   today's open tasks (index, one file a task: rm ticks it; new: a line adds one)\n"
       << "  ns/                      Linux namespace profiles (index, full|work|nox|minimal|airgap)\n";
    return ss.str();
}

void applyStateJsonLocked(const js::Value& v) {
    if (!v.isObj()) return;
    if (v.has("preset") && v["preset"].isStr()) g_d.st.preset = v["preset"].str();
    if (v.has("workspace") && v["workspace"].isNum()) g_d.st.workspace = v["workspace"].integer(1);
    if (v.has("desktopMd") && v["desktopMd"].isStr()) g_d.st.desktopMd = ensureNl(v["desktopMd"].str());
    if (v.has("windows") && v["windows"].isArr()) {
        g_d.st.windows.clear();
        g_d.st.focusedWinId.clear();
        int idx = 1;
        for (const auto& wv : v["windows"].a) {
            if (!wv.isObj()) continue;
            WindowInfo w;
            w.id = wv["id"].str();
            if (w.id.empty()) w.id = std::to_string(idx);
            w.app = wv["app"].str();
            w.title = wv["title"].str();
            w.pid = wv["pid"].integer(0);
            w.ws = wv["ws"].integer(1);
            w.geom = wv["geom"].str();
            w.cpu = wv["cpu"].num(0.0);
            w.focused = wv["focused"].truthy();
            w.minimized = wv["minimized"].truthy();
            w.floating = wv["floating"].truthy();
            w.pinned = wv["pinned"].truthy();
            if (w.focused && g_d.st.focusedWinId.empty()) g_d.st.focusedWinId = w.id;
            g_d.st.windows.push_back(std::move(w));
            idx++;
        }
    }
    if (v.has("clip") && v["clip"].isObj()) {
        g_d.st.clipNow = v["clip"]["now"].str();
        g_d.st.clipHistory = ensureNl(v["clip"]["history"].str());
    }
    if (v.has("media") && v["media"].isObj()) {
        g_d.st.mediaNow = ensureNl(v["media"]["now"].str());
    }
    if (v.has("alerts") && v["alerts"].isObj()) {
        g_d.st.alertsActive = ensureNl(v["alerts"]["active"].str());
        g_d.st.alertsHistory = ensureNl(v["alerts"]["history"].str());
    }
    if (v.has("sonar") && v["sonar"].isObj()) {
        g_d.st.sonarHosts = ensureNl(v["sonar"]["hosts"].str());
        g_d.st.sonarListen = ensureNl(v["sonar"]["listen"].str());
        g_d.st.sonarFirewall = ensureNl(v["sonar"]["firewall"].str());
    }
    if (v.has("peers") && v["peers"].isArr()) {
        g_d.st.peers.clear();
        std::map<std::string, int> used;
        for (const auto& pv : v["peers"].a) {
            if (!pv.isObj()) continue;
            PeerInfo p;
            p.id = pv["id"].str();
            p.name = pv["name"].str();
            p.addr = pv["addr"].str();
            p.fp = pv["fp"].str();
            p.known = pv["known"].truthy();
            std::string base = slugify(p.name.empty() ? p.id : p.name);
            int n = ++used[base];
            p.slug = n == 1 ? base : (base + "-" + std::to_string(n));
            g_d.st.peers.push_back(std::move(p));
        }
    }
    if (v.has("nox") && v["nox"].isObj()) {
        g_d.st.noxState = ensureNl(v["nox"]["state"].str());
    }
    if (v.has("locket") && v["locket"].isObj()) {
        g_d.st.locketEntries = ensureNl(v["locket"]["entries"].str());
        g_d.st.locketKeys = ensureNl(v["locket"]["keys"].str());
    }
    if (v.has("strata") && v["strata"].isObj()) {
        g_d.st.strataToday = ensureNl(v["strata"]["today"].str());
        g_d.st.strataNote = v["strata"]["note"].str();
    }
    if (v.has("panels") && v["panels"].isArr()) {
        g_d.st.panels.clear();
        for (const auto& pv : v["panels"].a) {
            if (!pv.isObj()) continue;
            PanelInfo p;
            p.key = pv["key"].str();
            if (!safeName(p.key) || findPanelLocked(p.key)) continue;
            p.label = pv["label"].str();
            p.glyph = pv["glyph"].str();
            p.hint = pv["hint"].str();
            p.open = pv["open"].truthy();
            g_d.st.panels.push_back(std::move(p));
        }
    }
    if (v.has("pins") && v["pins"].isArr()) {
        g_d.st.pins.clear();
        for (const auto& pv : v["pins"].a) {
            PinInfo p;
            p.id = pv.isObj() ? pv["id"].str() : pv.str();
            if (!safeName(p.id) || p.id == "index" || p.id == "ctl" || findPinLocked(p.id)) continue;
            p.name = pv.isObj() ? pv["name"].str() : "";
            g_d.st.pins.push_back(std::move(p));
        }
    }
    if (v.has("tasks") && v["tasks"].isArr()) {
        g_d.st.tasks.clear();
        for (const auto& tv : v["tasks"].a) {
            if (!tv.isObj()) continue;
            TaskInfo t;
            t.id = tv["id"].str();
            t.text = tv["text"].str();
            if (t.id.empty() || t.text.empty()) continue;
            t.day = tv["day"].str();
            t.at = tv["at"].str();
            t.habit = tv["habit"].truthy();
            // the name says what the task is, the id keeps it the same file while others come and go
            std::string said = slugify(t.text).substr(0, 48), id = slugify(t.id);
            t.file = (said == "peer" ? std::string("task") : said) + "." + id;
            if (findTaskLocked(t.file)) continue;
            g_d.st.tasks.push_back(std::move(t));
        }
    }
}

enum class NodeKind { None, Dir, File, Symlink, DropFile };

struct NodeInfo {
    NodeKind kind = NodeKind::None;
    mode_t mode = 0;
    bool writable = false;
    std::string content;      // for virtual files
    std::string linkTarget;   // for symlinks
    std::string peerSlug;     // for /peers/<slug>/drop/<name>
    std::string dropName;
    std::string stagedPath;
    off_t dropSize = 0;
};

NodeInfo resolveNodeLocked(const std::vector<std::string>& p) {
    NodeInfo n;
    auto mkDir = [&](bool w = false) { n.kind = NodeKind::Dir; n.mode = S_IFDIR | (w ? 0755 : 0555); n.writable = w; return n; };
    auto mkFile = [&](std::string content, bool w = false) {
        n.kind = NodeKind::File;
        n.mode = S_IFREG | (w ? 0644 : 0444);
        n.writable = w;
        n.content = std::move(content);
        return n;
    };

    if (p.empty()) return mkDir();

    if (p.size() == 1) {
        const auto& a = p[0];
        if (a == "README") return mkFile(readmeTextLocked(), false);
        if (a == "ctl") return mkFile("", true);
        if (a == "desktop.md") return mkFile(g_d.st.desktopMd, false);
        if (a == "preset") return mkFile(ensureNl(g_d.st.preset), true);
        if (a == "workspace") return mkFile(std::to_string(g_d.st.workspace) + "\n", true);
        if (a == "plumb") return mkFile("", true);
        if (a == "plumb.log") {
            std::string log;
            for (const auto& l : g_d.st.plumbLog) log += l + "\n";
            return mkFile(log, false);
        }
        if (a == "plumb.rules") return mkFile(g_d.st.rulesText, true);
        if (a == "win" || a == "clip" || a == "media" || a == "alerts" || a == "sonar" ||
            a == "peers" || a == "nox" || a == "locket" || a == "strata" || a == "ns" || a == "panels")
            return mkDir();
        if (a == "pins" || a == "tasks") return mkDir(true);        // files come and go there: rm, touch
        return n;
    }

    const auto& top = p[0];
    if (top == "win") {
        if (p.size() == 2) {
            if (p[1] == "index") {
                std::ostringstream ss;
                for (const auto& w : g_d.st.windows) {
                    ss << w.id << "\t" << w.app << "\t" << w.ws << "\t"
                       << (w.focused ? "focused" : w.minimized ? "min" : "idle") << "\t"
                       << w.pid << "\t" << w.cpu << "\t" << w.title << "\n";
                }
                return mkFile(ss.str(), false);
            }
            if (p[1] == "current" && !g_d.st.focusedWinId.empty()) {
                n.kind = NodeKind::Symlink;
                n.mode = S_IFLNK | 0777;
                n.linkTarget = g_d.st.focusedWinId;
                return n;
            }
            if (findWinLocked(p[1])) return mkDir();
            return n;
        }
        if (p.size() == 3) {
            const WindowInfo* w = findWinLocked(p[1]);
            if (!w) return n;
            const auto& f = p[2];
            if (f == "app") return mkFile(ensureNl(w->app), false);
            if (f == "title") return mkFile(ensureNl(w->title), false);
            if (f == "pid") return mkFile(std::to_string(w->pid) + "\n", false);
            if (f == "ws") return mkFile(std::to_string(w->ws) + "\n", false);
            if (f == "geom") return mkFile(ensureNl(w->geom), false);
            if (f == "cpu") {
                char buf[32];
                snprintf(buf, sizeof buf, "%.1f\n", w->cpu);
                return mkFile(buf, false);
            }
            if (f == "state") {
                std::string st;
                if (w->focused) st += "focused ";
                if (w->minimized) st += "minimized ";
                if (w->floating) st += "floating ";
                if (w->pinned) st += "pinned ";
                if (st.empty()) st = "normal ";
                st.back() = '\n';
                return mkFile(st, false);
            }
            if (f == "ctl") return mkFile("", true);
        }
        return n;
    }

    if (top == "clip" && p.size() == 2) {
        if (p[1] == "now") return mkFile(g_d.st.clipNow, true);
        if (p[1] == "history") return mkFile(g_d.st.clipHistory, false);
        return n;
    }

    if (top == "media" && p.size() == 2) {
        if (p[1] == "now") return mkFile(g_d.st.mediaNow, false);
        if (p[1] == "ctl") return mkFile("", true);
        return n;
    }

    if (top == "alerts" && p.size() == 2) {
        if (p[1] == "active") return mkFile(g_d.st.alertsActive, false);
        if (p[1] == "history") return mkFile(g_d.st.alertsHistory, false);
        if (p[1] == "ctl") return mkFile("", true);
        return n;
    }

    if (top == "sonar" && p.size() == 2) {
        if (p[1] == "hosts") return mkFile(g_d.st.sonarHosts, false);
        if (p[1] == "listen") return mkFile(g_d.st.sonarListen, false);
        if (p[1] == "firewall") return mkFile(g_d.st.sonarFirewall, false);
        if (p[1] == "ctl") return mkFile("", true);
        return n;
    }

    if (top == "peers") {
        if (p.size() == 2) {
            if (p[1] == "index") {
                std::ostringstream ss;
                for (const auto& peer : g_d.st.peers) {
                    ss << peer.slug << "\t" << peer.name << "\t" << peer.addr << "\t" << (peer.known ? "known" : "new") << "\n";
                }
                return mkFile(ss.str(), false);
            }
            if (findPeerLocked(p[1])) return mkDir();
            return n;
        }
        if (p.size() == 3) {
            const PeerInfo* peer = findPeerLocked(p[1]);
            if (!peer) return n;
            if (p[2] == "info") {
                js::Value o = js::Value::object();
                o.set("id", peer->id).set("name", peer->name).set("slug", peer->slug)
                 .set("addr", peer->addr).set("fp", peer->fp).set("known", peer->known);
                return mkFile(js::dump(o) + "\n", false);
            }
            if (p[2] == "drop") return mkDir(true);
            return n;
        }
        if (p.size() == 4 && p[2] == "drop") {
            const PeerInfo* peer = findPeerLocked(p[1]);
            if (!peer) return n;
            const std::string& name = p[3];
            if (name.empty() || name == "." || name == ".." || name.find('/') != std::string::npos) return n;
            std::string staged = g_d.dropDir + "/" + peer->slug + "/" + name;
            struct stat st {};
            if (stat(staged.c_str(), &st) == 0 && S_ISREG(st.st_mode)) {
                n.kind = NodeKind::DropFile;
                n.mode = S_IFREG | 0644;
                n.writable = true;
                n.peerSlug = peer->slug;
                n.dropName = name;
                n.stagedPath = staged;
                n.dropSize = st.st_size;
                return n;
            }
            return n;
        }
        return n;
    }

    if (top == "nox" && p.size() == 2) {
        if (p[1] == "state") return mkFile(g_d.st.noxState, false);
        if (p[1] == "ask") return mkFile("", true);
        if (p[1] == "attach") return mkFile("", true);
        if (p[1] == "ctl") return mkFile("", true);
        return n;
    }

    if (top == "locket" && p.size() == 2) {
        if (p[1] == "entries") return mkFile(g_d.st.locketEntries, false);
        if (p[1] == "keys") return mkFile(g_d.st.locketKeys, false);
        if (p[1] == "ctl") return mkFile("", true);
        return n;
    }

    if (top == "strata" && p.size() == 2) {
        if (p[1] == "today") return mkFile(g_d.st.strataToday, false);
        if (p[1] == "note") return mkFile(g_d.st.strataNote, true);
        return n;
    }

    if (top == "panels") {
        if (p.size() == 2) {
            if (p[1] == "index") {
                std::ostringstream ss;
                for (const auto& panel : g_d.st.panels)
                    ss << panel.key << "\t" << (panel.open ? "open" : "closed") << "\t" << panel.label << "\t" << panel.hint << "\n";
                return mkFile(ss.str(), false);
            }
            if (findPanelLocked(p[1])) return mkDir();
            return n;
        }
        if (p.size() == 3) {
            const PanelInfo* panel = findPanelLocked(p[1]);
            if (!panel) return n;
            if (p[2] == "label") return mkFile(ensureNl(panel->label), false);
            if (p[2] == "glyph") return mkFile(ensureNl(panel->glyph), false);
            if (p[2] == "hint") return mkFile(ensureNl(panel->hint), false);
            if (p[2] == "state") return mkFile(panel->open ? "open\n" : "closed\n", false);
            if (p[2] == "ctl") return mkFile("", true);
        }
        return n;
    }

    if (top == "pins" && p.size() == 2) {
        if (p[1] == "index") {
            std::ostringstream ss;
            int at = 1;
            for (const auto& pin : g_d.st.pins) ss << at++ << "\t" << pin.id << "\t" << pin.name << "\n";
            return mkFile(ss.str(), false);
        }
        if (p[1] == "ctl") return mkFile("", true);
        if (const PinInfo* pin = findPinLocked(p[1])) return mkFile(ensureNl(pin->name.empty() ? pin->id : pin->name), false);
        return n;
    }

    if (top == "tasks" && p.size() == 2) {
        if (p[1] == "index") {
            std::ostringstream ss;
            for (const auto& t : g_d.st.tasks)
                ss << t.file << "\t" << (t.habit ? "habit" : "task") << "\t" << (t.day.empty() ? "-" : t.day) << "\t" << (t.at.empty() ? "-" : t.at) << "\t" << t.text << "\n";
            return mkFile(ss.str(), false);
        }
        if (p[1] == "new") return mkFile("", true);
        if (const TaskInfo* t = findTaskLocked(p[1])) return mkFile(ensureNl(t->text + (t->at.empty() ? "" : " " + t->at)), false);
        return n;
    }

    if (top == "ns" && p.size() == 2) {
        if (p[1] == "index") return mkFile(namespacesIndexText(), false);
        auto list = builtinNamespaces();
        const NsProfile* prof = findNamespace(list, p[1]);
        if (prof) return mkFile(namespaceSpecText(*prof), false);
        return n;
    }

    return n;
}

void handleVirtualWrite(const std::string& path, const std::string& data) {
    auto p = splitPath(path.c_str());
    if (p.empty()) return;

    std::string trimmed = pTrim(data);

    if (p.size() == 1) {
        if (p[0] == "preset" && !trimmed.empty()) {
            {
                std::lock_guard<std::mutex> lk(g_d.mu);
                g_d.st.preset = trimmed;
            }
            g_d.emit(js::Value::object().set("ev", "preset").set("name", trimmed));
            return;
        }
        if (p[0] == "workspace" && !trimmed.empty()) {
            long long num = std::strtoll(trimmed.c_str(), nullptr, 10);
            if (num >= 1) {
                {
                    std::lock_guard<std::mutex> lk(g_d.mu);
                    g_d.st.workspace = num;
                }
                g_d.emit(js::Value::object().set("ev", "workspace").set("num", num));
            }
            return;
        }
        if (p[0] == "ctl" && !trimmed.empty()) {
            std::istringstream in(trimmed);
            std::string line;
            while (std::getline(in, line)) {
                line = pTrim(line);
                if (!line.empty()) g_d.emit(js::Value::object().set("ev", "ctl").set("line", line));
            }
            return;
        }
        if (p[0] == "plumb.rules") {
            auto parsed = parsePlumbRules(data);
            std::string rpath;
            {
                std::lock_guard<std::mutex> lk(g_d.mu);
                g_d.st.rulesText = data;
                g_d.st.rules = std::move(parsed);
                rpath = g_d.st.rulesPath;
            }
            if (!rpath.empty()) writeTextFile(rpath, data);
            g_d.emit(js::Value::object().set("ev", "plumb_rules_reloaded").set("count", (long long)g_d.st.rules.size()));
            return;
        }
        if (p[0] == "plumb" && !trimmed.empty()) {
            std::istringstream in(trimmed);
            std::string line;
            while (std::getline(in, line)) {
                line = pTrim(line);
                if (line.empty()) continue;
                auto reqs = parsePlumbInput(line);
                for (const auto& req : reqs) {
                    PlumbMatch m;
                    {
                        std::lock_guard<std::mutex> lk(g_d.mu);
                        m = matchPlumb(g_d.st.rules, req);
                        std::string entry = nowStamp() + "\t" + m.kind + "\t" + m.verb + "\t" +
                                            (m.matched ? m.action : "unmatched") + "\t" + m.target;
                        if (!m.extra.empty()) entry += " (" + m.extra + ")";
                        g_d.st.plumbLog.push_back(entry);
                        while (g_d.st.plumbLog.size() > 64) g_d.st.plumbLog.pop_front();
                    }
                    g_d.emit(js::Value::object()
                                 .set("ev", "plumb")
                                 .set("matched", m.matched)
                                 .set("kind", m.kind)
                                 .set("verb", m.verb)
                                 .set("target", m.target)
                                 .set("extra", m.extra)
                                 .set("action", m.action));
                }
            }
            return;
        }
    }

    if (p.size() == 3 && p[0] == "win" && p[2] == "ctl" && !trimmed.empty()) {
        g_d.emit(js::Value::object().set("ev", "win").set("id", p[1]).set("cmd", trimmed));
        return;
    }
    if (p.size() == 2 && p[0] == "clip" && p[1] == "now") {
        {
            std::lock_guard<std::mutex> lk(g_d.mu);
            g_d.st.clipNow = data;
        }
        g_d.emit(js::Value::object().set("ev", "clip_set").set("text", data));
        return;
    }
    if (p.size() == 2 && p[0] == "media" && p[1] == "ctl" && !trimmed.empty()) {
        g_d.emit(js::Value::object().set("ev", "media").set("cmd", trimmed));
        return;
    }
    if (p.size() == 2 && p[0] == "alerts" && p[1] == "ctl" && !trimmed.empty()) {
        g_d.emit(js::Value::object().set("ev", "alerts").set("cmd", trimmed));
        return;
    }
    if (p.size() == 2 && p[0] == "sonar" && p[1] == "ctl" && !trimmed.empty()) {
        g_d.emit(js::Value::object().set("ev", "sonar").set("cmd", trimmed));
        return;
    }
    if (p.size() == 2 && p[0] == "nox" && !trimmed.empty()) {
        if (p[1] == "ask" || p[1] == "attach" || p[1] == "ctl") {
            g_d.emit(js::Value::object().set("ev", "nox").set("kind", p[1]).set("text", trimmed));
        }
        return;
    }
    if (p.size() == 2 && p[0] == "locket" && p[1] == "ctl" && !trimmed.empty()) {
        g_d.emit(js::Value::object().set("ev", "locket").set("cmd", trimmed));
        return;
    }
    if (p.size() == 3 && p[0] == "panels" && p[2] == "ctl" && !trimmed.empty()) {
        std::string verb = pLower(trimmed.substr(0, trimmed.find_first_of(" \t\n")));
        if (verb != "open" && verb != "close" && verb != "toggle") return;
        {
            std::lock_guard<std::mutex> lk(g_d.mu);                 // shown at once; the shell's next state says what came of it
            for (auto& panel : g_d.st.panels)
                if (panel.key == p[1]) panel.open = verb == "open" ? true : verb == "close" ? false : !panel.open;
        }
        g_d.emit(js::Value::object().set("ev", "panel").set("key", p[1]).set("cmd", verb));
        return;
    }
    if (p.size() == 2 && p[0] == "pins" && p[1] == "ctl" && !trimmed.empty()) {
        std::istringstream in(trimmed);
        std::string line;
        while (std::getline(in, line)) {
            std::istringstream words(line);
            std::string verb, id;
            long long by = 0;
            words >> verb >> id >> by;
            verb = pLower(verb);
            if (!safeName(id) || (verb != "add" && verb != "remove" && verb != "move")) continue;
            if (verb == "move" && by != -1 && by != 1) continue;
            js::Value ev = js::Value::object().set("ev", "pin").set("cmd", verb).set("id", id);
            if (verb == "move") ev.set("by", by);
            g_d.emit(ev);
        }
        return;
    }
    if (p.size() == 2 && p[0] == "tasks" && p[1] == "new" && !trimmed.empty()) {
        std::istringstream in(trimmed);
        std::string line;
        while (std::getline(in, line)) {
            line = pTrim(line);
            if (!line.empty()) g_d.emit(js::Value::object().set("ev", "task").set("cmd", "add").set("text", line));
        }
        return;
    }
    if (p.size() == 2 && p[0] == "strata" && p[1] == "note") {
        {
            std::lock_guard<std::mutex> lk(g_d.mu);
            g_d.st.strataNote = data;
        }
        g_d.emit(js::Value::object().set("ev", "strata_note").set("text", data));
        return;
    }
}

// ------------------------------------------------------------------ FUSE3 callbacks

int z_getattr(const char* path, struct stat* st, struct fuse_file_info*) {
    std::memset(st, 0, sizeof(*st));
    auto parts = splitPath(path);
    std::lock_guard<std::mutex> lk(g_d.mu);
    NodeInfo n = resolveNodeLocked(parts);
    if (n.kind == NodeKind::None) return -ENOENT;
    st->st_uid = g_d.uid;
    st->st_gid = g_d.gid;
    st->st_atime = st->st_mtime = st->st_ctime = g_d.startedAt;
    st->st_mode = n.mode;
    if (n.kind == NodeKind::Dir) {
        st->st_nlink = 2;
    } else if (n.kind == NodeKind::Symlink) {
        st->st_nlink = 1;
        st->st_size = static_cast<off_t>(n.linkTarget.size());
    } else if (n.kind == NodeKind::DropFile) {
        st->st_nlink = 1;
        st->st_size = n.dropSize;
    } else {
        st->st_nlink = 1;
        st->st_size = static_cast<off_t>(n.content.size());
    }
    return 0;
}

int z_readlink(const char* path, char* buf, size_t size) {
    auto parts = splitPath(path);
    std::lock_guard<std::mutex> lk(g_d.mu);
    NodeInfo n = resolveNodeLocked(parts);
    if (n.kind != NodeKind::Symlink) return -EINVAL;
    size_t len = std::min(size - 1, n.linkTarget.size());
    std::memcpy(buf, n.linkTarget.data(), len);
    buf[len] = '\0';
    return 0;
}

int z_readdir(const char* path, void* buf, fuse_fill_dir_t filler, off_t, struct fuse_file_info*, enum fuse_readdir_flags) {
    auto parts = splitPath(path);
    std::lock_guard<std::mutex> lk(g_d.mu);
    NodeInfo n = resolveNodeLocked(parts);
    if (n.kind != NodeKind::Dir) return -ENOTDIR;

    auto add = [&](const std::string& name) {
        filler(buf, name.c_str(), nullptr, 0, static_cast<enum fuse_fill_dir_flags>(0));
    };
    add(".");
    add("..");

    if (parts.empty()) {
        for (const char* name : {"README", "ctl", "desktop.md", "preset", "workspace",
                                 "plumb", "plumb.log", "plumb.rules",
                                 "win", "clip", "media", "alerts", "sonar", "peers",
                                 "nox", "locket", "strata", "panels", "pins", "tasks", "ns"})
            add(name);
        return 0;
    }

    const auto& top = parts[0];
    if (parts.size() == 1) {
        if (top == "win") {
            add("index");
            if (!g_d.st.focusedWinId.empty()) add("current");
            for (const auto& w : g_d.st.windows) add(w.id);
        } else if (top == "clip") {
            add("now"); add("history");
        } else if (top == "media") {
            add("now"); add("ctl");
        } else if (top == "alerts") {
            add("active"); add("history"); add("ctl");
        } else if (top == "sonar") {
            add("hosts"); add("listen"); add("firewall"); add("ctl");
        } else if (top == "peers") {
            add("index");
            for (const auto& peer : g_d.st.peers) add(peer.slug);
        } else if (top == "nox") {
            add("state"); add("ask"); add("attach"); add("ctl");
        } else if (top == "locket") {
            add("entries"); add("keys"); add("ctl");
        } else if (top == "strata") {
            add("today"); add("note");
        } else if (top == "panels") {
            add("index");
            for (const auto& panel : g_d.st.panels) add(panel.key);
        } else if (top == "pins") {
            add("index"); add("ctl");
            for (const auto& pin : g_d.st.pins) add(pin.id);
        } else if (top == "tasks") {
            add("index"); add("new");
            for (const auto& t : g_d.st.tasks) add(t.file);
        } else if (top == "ns") {
            add("index");
            for (const auto& prof : builtinNamespaces()) add(prof.name);
        }
        return 0;
    }

    if (parts.size() == 2 && top == "win") {
        for (const char* f : {"app", "title", "pid", "ws", "geom", "cpu", "state", "ctl"}) add(f);
        return 0;
    }
    if (parts.size() == 2 && top == "panels") {
        for (const char* f : {"label", "glyph", "hint", "state", "ctl"}) add(f);
        return 0;
    }
    if (parts.size() == 2 && top == "peers") {
        add("info");
        add("drop");
        return 0;
    }
    if (parts.size() == 3 && top == "peers" && parts[2] == "drop") {
        const PeerInfo* peer = findPeerLocked(parts[1]);
        if (!peer) return -ENOENT;
        std::error_code ec;
        std::string dir = g_d.dropDir + "/" + peer->slug;
        if (fs::is_directory(dir, ec)) {
            for (const auto& e : fs::directory_iterator(dir, ec))
                if (e.is_regular_file(ec)) add(e.path().filename().string());
        }
        return 0;
    }
    return 0;
}

int z_open(const char* path, struct fuse_file_info* fi) {
    auto parts = splitPath(path);
    std::lock_guard<std::mutex> lk(g_d.mu);
    NodeInfo n = resolveNodeLocked(parts);
    if (n.kind == NodeKind::None) return -ENOENT;
    if (n.kind == NodeKind::Dir) return -EISDIR;

    int acc = fi->flags & O_ACCMODE;
    bool wantsWrite = (acc == O_WRONLY || acc == O_RDWR);
    if (wantsWrite && !n.writable) return -EACCES;

    auto* h = new OpenHandle();
    h->path = path;
    h->isWrite = wantsWrite;
    if (n.kind == NodeKind::DropFile) {
        h->isDrop = true;
        h->peerSlug = n.peerSlug;
        h->dropName = n.dropName;
        h->stagedPath = n.stagedPath;
        int flags = wantsWrite ? (O_RDWR | ((fi->flags & O_TRUNC) ? O_TRUNC : 0)) : O_RDONLY;
        h->fd = ::open(n.stagedPath.c_str(), flags, 0600);
        if (h->fd < 0) {
            int e = errno;
            delete h;
            return -e;
        }
    } else {
        h->readSnapshot = std::move(n.content);
        fi->direct_io = 1;
    }
    fi->fh = reinterpret_cast<uint64_t>(h);
    return 0;
}

int z_create(const char* path, mode_t, struct fuse_file_info* fi) {
    auto parts = splitPath(path);
    std::lock_guard<std::mutex> lk(g_d.mu);
    // Allow creating files inside /peers/<peer>/drop/<name>
    if (parts.size() == 4 && parts[0] == "peers" && parts[2] == "drop") {
        const PeerInfo* peer = findPeerLocked(parts[1]);
        if (!peer) return -ENOENT;
        const std::string& name = parts[3];
        if (name.empty() || name == "." || name == ".." || name.find('/') != std::string::npos) return -EINVAL;
        std::error_code ec;
        std::string dir = g_d.dropDir + "/" + peer->slug;
        fs::create_directories(dir, ec);
        std::string staged = dir + "/" + name;
        int fd = ::open(staged.c_str(), O_CREAT | O_RDWR | O_TRUNC, 0600);
        if (fd < 0) return -errno;
        auto* h = new OpenHandle();
        h->isDrop = true;
        h->isWrite = true;
        h->fd = fd;
        h->path = path;
        h->peerSlug = peer->slug;
        h->dropName = name;
        h->stagedPath = staged;
        fi->fh = reinterpret_cast<uint64_t>(h);
        return 0;
    }
    // `touch pins/<id>` pins that application
    if (parts.size() == 2 && parts[0] == "pins" && parts[1] != "index" && parts[1] != "ctl" && !findPinLocked(parts[1])) {
        if (!safeName(parts[1])) return -EINVAL;
        g_d.st.pins.push_back({parts[1], ""});                      // there at once; the shell's next state confirms or takes it back
        g_d.emit(js::Value::object().set("ev", "pin").set("cmd", "add").set("id", parts[1]));
        auto* h = new OpenHandle();
        h->path = path;
        fi->direct_io = 1;
        fi->fh = reinterpret_cast<uint64_t>(h);
        return 0;
    }
    // Opening an existing writable virtual file with O_CREAT (e.g. `echo x > /zaiac/preset`)
    NodeInfo n = resolveNodeLocked(parts);
    if (n.kind == NodeKind::File && n.writable) {
        auto* h = new OpenHandle();
        h->path = path;
        h->isWrite = true;
        fi->direct_io = 1;
        fi->fh = reinterpret_cast<uint64_t>(h);
        return 0;
    }
    return -EACCES;
}

int z_truncate(const char* path, off_t size, struct fuse_file_info* fi) {
    if (fi && fi->fh) {
        auto* h = reinterpret_cast<OpenHandle*>(fi->fh);
        if (h->isDrop && h->fd >= 0) return ftruncate(h->fd, size) == 0 ? 0 : -errno;
        if (h->isWrite) {
            if (size == 0) h->writeBuf.clear();
            return 0;
        }
    }
    auto parts = splitPath(path);
    std::lock_guard<std::mutex> lk(g_d.mu);
    NodeInfo n = resolveNodeLocked(parts);
    if (n.kind == NodeKind::None) return -ENOENT;
    if (!n.writable) return -EACCES;
    if (n.kind == NodeKind::DropFile) return ::truncate(n.stagedPath.c_str(), size) == 0 ? 0 : -errno;
    return 0;
}

int z_read(const char*, char* buf, size_t size, off_t offset, struct fuse_file_info* fi) {
    if (!fi || !fi->fh) return -EBADF;
    auto* h = reinterpret_cast<OpenHandle*>(fi->fh);
    if (h->isDrop) {
        ssize_t n = pread(h->fd, buf, size, offset);
        return n < 0 ? -errno : static_cast<int>(n);
    }
    if (offset < 0 || static_cast<size_t>(offset) >= h->readSnapshot.size()) return 0;
    size_t avail = h->readSnapshot.size() - static_cast<size_t>(offset);
    size_t take = std::min(size, avail);
    std::memcpy(buf, h->readSnapshot.data() + offset, take);
    return static_cast<int>(take);
}

int z_write(const char*, const char* buf, size_t size, off_t offset, struct fuse_file_info* fi) {
    if (!fi || !fi->fh) return -EBADF;
    auto* h = reinterpret_cast<OpenHandle*>(fi->fh);
    if (!h->isWrite) return -EACCES;
    if (h->isDrop) {
        ssize_t n = pwrite(h->fd, buf, size, offset);
        return n < 0 ? -errno : static_cast<int>(n);
    }
    if (offset < 0) return -EINVAL;
    size_t end = static_cast<size_t>(offset) + size;
    if (end > 4 * 1024 * 1024) return -EFBIG; // cap virtual control writes at 4 MB
    if (h->writeBuf.size() < end) h->writeBuf.resize(end);
    std::memcpy(&h->writeBuf[static_cast<size_t>(offset)], buf, size);
    return static_cast<int>(size);
}

int z_release(const char*, struct fuse_file_info* fi) {
    if (!fi || !fi->fh) return 0;
    auto* h = reinterpret_cast<OpenHandle*>(fi->fh);
    fi->fh = 0;
    if (h->isDrop) {
        if (h->fd >= 0) ::close(h->fd);
        if (h->isWrite) {
            std::string peerId = h->peerSlug;
            {
                std::lock_guard<std::mutex> lk(g_d.mu);
                if (const PeerInfo* p = findPeerLocked(h->peerSlug)) peerId = p->id.empty() ? p->name : p->id;
            }
            g_d.emit(js::Value::object()
                         .set("ev", "raven_send")
                         .set("peer", peerId)
                         .set("slug", h->peerSlug)
                         .set("name", h->dropName)
                         .set("path", h->stagedPath));
        }
    } else if (h->isWrite && !h->writeBuf.empty()) {
        handleVirtualWrite(h->path, h->writeBuf);
    }
    delete h;
    return 0;
}

int z_unlink(const char* path) {
    auto parts = splitPath(path);
    std::lock_guard<std::mutex> lk(g_d.mu);
    NodeInfo n = resolveNodeLocked(parts);
    if (n.kind == NodeKind::DropFile) {
        return ::unlink(n.stagedPath.c_str()) == 0 ? 0 : -errno;
    }
    // `rm pins/<id>` unpins; `rm tasks/<file>` ticks the task. Gone from the tree at once, so a listing right after
    // does not show it; the shell's next state is what holds.
    if (parts.size() == 2 && parts[0] == "pins" && n.kind == NodeKind::File && findPinLocked(parts[1])) {
        std::string id = parts[1];
        auto& pins = g_d.st.pins;
        for (size_t i = 0; i < pins.size(); i++)
            if (pins[i].id == id) { pins.erase(pins.begin() + static_cast<long>(i)); break; }
        g_d.emit(js::Value::object().set("ev", "pin").set("cmd", "remove").set("id", id));
        return 0;
    }
    if (parts.size() == 2 && parts[0] == "tasks" && n.kind == NodeKind::File) {
        if (const TaskInfo* t = findTaskLocked(parts[1])) {
            std::string id = t->id;
            auto& tasks = g_d.st.tasks;
            for (size_t i = 0; i < tasks.size(); i++)
                if (tasks[i].file == parts[1]) { tasks.erase(tasks.begin() + static_cast<long>(i)); break; }
            g_d.emit(js::Value::object().set("ev", "task").set("cmd", "done").set("id", id));
            return 0;
        }
    }
    return n.kind == NodeKind::None ? -ENOENT : -EACCES;
}

int z_utimens(const char*, const struct timespec[2], struct fuse_file_info*) {
    return 0;
}

void* z_init(struct fuse_conn_info*, struct fuse_config* cfg) {
    cfg->kernel_cache = 0;
    cfg->entry_timeout = 0;
    cfg->attr_timeout = 0;
    cfg->negative_timeout = 0;
    g_d.emit(js::Value::object().set("ev", "ready").set("mount", g_d.mountDir));
    return nullptr;
}

void onSignal(int) {
    g_d.stopping = true;
    if (g_d.fuseHandle) fuse_exit(g_d.fuseHandle);
}

// The loop that serves the mount waits in a read for the next request, and fuse_exit only leaves it a note: asked to
// end from the reader's thread (quit, or the shell's end of input), it would stay until somebody next looked at a
// file. A signal with nothing to do breaks the read, and the loop sees the note.
pthread_t g_loopThread;
void onWake(int) {}
void endLoop() {
    g_d.stopping = true;
    if (g_d.fuseHandle) fuse_exit(g_d.fuseHandle);
    pthread_kill(g_loopThread, SIGUSR1);
}

int cmdServe(const std::vector<std::string>& args) {
    g_d.mountDir = defaultMountDir();
    g_d.dropDir = defaultDropDir();
    std::string rulesPath = defaultRulesPath();
    std::string stateFile;
    bool exitOnEof = false;

    for (size_t i = 0; i < args.size(); i++) {
        const std::string& a = args[i];
        if (a == "--mount" && i + 1 < args.size()) g_d.mountDir = args[++i];
        else if (a == "--drop-dir" && i + 1 < args.size()) g_d.dropDir = args[++i];
        else if (a == "--rules" && i + 1 < args.size()) rulesPath = args[++i];
        else if (a == "--state" && i + 1 < args.size()) stateFile = args[++i];
        else if (a == "--exit-on-eof") exitOnEof = true;
        else {
            fprintf(stderr, "zaiacfs serve: unknown option '%s'\n", a.c_str());
            return 2;
        }
    }

    g_d.uid = getuid();
    g_d.gid = getgid();
    g_d.startedAt = std::time(nullptr);
    g_d.st.rulesPath = rulesPath;
    std::string userRules = readTextFile(rulesPath);
    g_d.st.rulesText = userRules.empty() ? defaultPlumbRulesText() : userRules;
    g_d.st.rules = parsePlumbRules(g_d.st.rulesText);

    if (!stateFile.empty()) {
        std::string raw = readTextFile(stateFile);
        bool ok = false;
        js::Value v = js::parse(raw, &ok);
        if (ok) applyStateJsonLocked(v);
    }

    // Self-heal stale FUSE mountpoints ("Transport endpoint is not connected" after a crash or shell restart).
    struct stat mst {};
    if (lstat(g_d.mountDir.c_str(), &mst) != 0 && errno == ENOTCONN) {
        pid_t pid = fork();
        if (pid == 0) {
            int devnull = ::open("/dev/null", O_RDWR);
            if (devnull >= 0) { dup2(devnull, 1); dup2(devnull, 2); ::close(devnull); }
            execlp("fusermount3", "fusermount3", "-uz", g_d.mountDir.c_str(), nullptr);
            execlp("fusermount", "fusermount", "-uz", g_d.mountDir.c_str(), nullptr);
            _exit(127);
        } else if (pid > 0) {
            int status = 0;
            waitpid(pid, &status, 0);
        }
    }

    std::error_code ec;
    fs::create_directories(g_d.mountDir, ec);
    fs::create_directories(g_d.dropDir, ec);
    chmod(g_d.dropDir.c_str(), 0700);

    static struct fuse_operations ops {};
    ops.init = z_init;
    ops.getattr = z_getattr;
    ops.readlink = z_readlink;
    ops.readdir = z_readdir;
    ops.open = z_open;
    ops.create = z_create;
    ops.truncate = z_truncate;
    ops.read = z_read;
    ops.write = z_write;
    ops.release = z_release;
    ops.unlink = z_unlink;
    ops.utimens = z_utimens;

    std::vector<std::string> fargs = {"zaiacfs", "-o", "fsname=zaiacfs,subtype=plan9,default_permissions"};
    std::vector<char*> fargv;
    for (auto& s : fargs) fargv.push_back(const_cast<char*>(s.c_str()));
    struct fuse_args fa = FUSE_ARGS_INIT(static_cast<int>(fargv.size()), fargv.data());

    struct fuse* f = fuse_new(&fa, &ops, sizeof(ops), nullptr);
    fuse_opt_free_args(&fa);
    if (!f) {
        fprintf(stderr, "zaiacfs: fuse_new failed\n");
        return 1;
    }
    if (fuse_mount(f, g_d.mountDir.c_str()) != 0) {
        fprintf(stderr, "zaiacfs: fuse_mount(%s) failed\n", g_d.mountDir.c_str());
        fuse_destroy(f);
        return 1;
    }

    g_d.fuseHandle = f;
    g_loopThread = pthread_self();
    struct sigaction wake {};
    wake.sa_handler = onWake;                                        // no SA_RESTART: the read is to come back
    sigemptyset(&wake.sa_mask);
    sigaction(SIGUSR1, &wake, nullptr);
    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);

    // Stdin reader thread: receives live JSON-line snapshots from ZaiacFs.qml or tests.
    std::thread reader([exitOnEof]() {
        std::string line;
        while (!g_d.stopping && std::getline(std::cin, line)) {
            line = pTrim(line);
            if (line.empty()) continue;
            bool ok = false;
            js::Value v = js::parse(line, &ok);
            if (!ok || !v.isObj()) continue;
            std::string cmd = v["cmd"].str();
            if (cmd == "state") {
                std::lock_guard<std::mutex> lk(g_d.mu);
                applyStateJsonLocked(v);
            } else if (cmd == "quit") {
                endLoop();
                break;
            }
        }
        if (exitOnEof && !g_d.stopping) endLoop();
    });

    int rc = fuse_loop(f);
    g_d.stopping = true;
    fuse_unmount(f);
    fuse_destroy(f);
    g_d.fuseHandle = nullptr;
    if (reader.joinable()) reader.detach();
    return rc == 0 ? 0 : 1;
}

int cmdPlumb(const std::vector<std::string>& args) {
    std::string rulesPath = defaultRulesPath();
    std::string verb;
    std::string extra;
    std::string mountDir = envStr("ZAIAC_FS", defaultMountDir());
    bool dryRun = false;
    std::vector<std::string> targets;

    for (size_t i = 0; i < args.size(); i++) {
        const std::string& a = args[i];
        if (a == "--rules" && i + 1 < args.size()) rulesPath = args[++i];
        else if ((a == "--verb" || a == "-v") && i + 1 < args.size()) verb = args[++i];
        else if (a == "--extra" && i + 1 < args.size()) extra = args[++i];
        else if (a == "--mount" && i + 1 < args.size()) mountDir = args[++i];
        else if (a == "--dry-run") dryRun = true;
        else targets.push_back(a);
    }

    if (targets.empty()) {
        std::ostringstream ss;
        ss << std::cin.rdbuf();
        std::string s = pTrim(ss.str());
        if (!s.empty()) targets.push_back(s);
    }
    if (targets.empty()) {
        fprintf(stderr, "usage: zaiacfs plumb [--verb VERB] [--extra ARG] [--dry-run] TARGET...\n");
        return 2;
    }

    std::string rulesText = readTextFile(rulesPath);
    if (rulesText.empty()) rulesText = defaultPlumbRulesText();
    auto rules = parsePlumbRules(rulesText);

    std::string plumbFile = mountDir + "/plumb";
    std::error_code ec;
    bool mounted = !dryRun && fs::exists(plumbFile, ec);

    for (const auto& t : targets) {
        std::string payload = t;
        if (!verb.empty()) {
            std::string clean;
            std::string kind = inferKind(t, clean);
            payload = js::dump(js::Value::object()
                                   .set("kind", kind)
                                   .set("verb", pLower(verb))
                                   .set("target", clean)
                                   .set("extra", extra));
        }
        auto reqs = parsePlumbInput(payload);
        for (const auto& req : reqs) {
            PlumbMatch m = matchPlumb(rules, req);
            printf("%s\n", js::dump(js::Value::object()
                                        .set("matched", m.matched)
                                        .set("kind", m.kind)
                                        .set("verb", m.verb)
                                        .set("target", m.target)
                                        .set("extra", m.extra)
                                        .set("action", m.action)).c_str());
        }
        if (mounted) {
            std::ofstream out(plumbFile, std::ios::binary | std::ios::trunc);
            if (out) out << payload << "\n";
        }
    }
    return 0;
}

int cmdUnmount(const std::vector<std::string>& args) {
    std::string dir = args.empty() ? envStr("ZAIAC_FS", defaultMountDir()) : args[0];
    execlp("fusermount3", "fusermount3", "-uz", dir.c_str(), nullptr);
    execlp("fusermount", "fusermount", "-uz", dir.c_str(), nullptr);
    perror("zaiacfs unmount");
    return 1;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        fprintf(stderr,
                "zaiacfs — Plan 9 Desktop Filesystem, Object Plumber & Linux Namespaces\n"
                "usage:\n"
                "  zaiacfs serve [--mount DIR] [--drop-dir DIR] [--rules FILE] [--state FILE] [--exit-on-eof]\n"
                "  zaiacfs plumb [--verb VERB] [--extra ARG] [--dry-run] TARGET...\n"
                "  zaiacfs ns list | run [--profile NAME] [--allow LIST] [--work DIR] [--airgap] [--ephemeral DIR] -- CMD...\n"
                "  zaiacfs unmount [DIR]\n");
        return 2;
    }
    std::string cmd = argv[1];
    std::vector<std::string> rest(argv + 2, argv + argc);

    if (cmd == "serve") return cmdServe(rest);
    if (cmd == "plumb") return cmdPlumb(rest);
    if (cmd == "unmount") return cmdUnmount(rest);
    if (cmd == "ns") {
        if (rest.empty() || rest[0] == "list") {
            fputs(namespacesIndexText().c_str(), stdout);
            return 0;
        }
        if (rest[0] == "run") {
            std::string mountDir = envStr("ZAIAC_FS", defaultMountDir());
            std::vector<std::string> sub(rest.begin() + 1, rest.end());
            // allow --mount DIR before passing to runInNamespace
            std::vector<std::string> filtered;
            for (size_t i = 0; i < sub.size(); i++) {
                if (sub[i] == "--mount" && i + 1 < sub.size()) {
                    mountDir = sub[++i];
                } else {
                    filtered.push_back(sub[i]);
                }
            }
            return runInNamespace(mountDir, filtered);
        }
        fprintf(stderr, "usage: zaiacfs ns list | run [OPTIONS...] [-- CMD...]\n");
        return 2;
    }
    fprintf(stderr, "zaiacfs: unknown command '%s'\n", cmd.c_str());
    return 2;
}
