// nodes.hpp — ZORIA's tree, described once (ROADMAP 8.1).
//
// Every file and folder of the mount is one row here: its path, its kind, whether it takes a write, the shell's state
// section that fills it, the topic its changes go under in `events`, who may see it and what it is for. FUSE
// (zoriafs.cpp), the 9P desktop view (ninep.hpp), the namespace profiles (ns.hpp), the mount's own README, the
// completions and README.md's table are all made from this table; `zoriafs nodes` prints it.
//
// A path is words separated by '/'; '*' stands for a name the state gives (a window's number, a panel's key, a task's
// file). The parent of every row is a row too, so a folder lists its fixed children from here and its '*' children
// from the state.
#pragma once

#include <algorithm>
#include <cctype>
#include <cstring>
#include <functional>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace zoria {
namespace nodes {

enum class Kind { Dir, File, Stream, Link };

// Who sees a part of the tree (ROADMAP 8.6). A namespace profile is a level; a top-level entry is visible to every
// profile at or above its `see` level and writable from its `write` level (0: never through a profile).
enum Level : int { Never = 0, Minimal = 1, Agent = 2, Work = 3, Full = 4 };

struct Node {
    const char* path;
    Kind kind;
    bool write;          // takes a write (a value, a control line, a file made or removed)
    const char* state;   // the shell's state section that fills it ("" when the daemon makes it itself)
    const char* topic;   // the topic its changes take in `events` ("" for none)
    int see;             // top-level rows: the least profile that sees it
    int writeFrom;       // top-level rows: the least profile that writes it
    bool remote;         // 9P's desktop view exports it (a file that waits never is)
    bool remoteWrite;    // `9p serve --controls` lets a trusted client write it
    const char* about;
};

inline const std::vector<Node>& table() {
    using K = Kind;
    static const std::vector<Node> rows = {
        {"", K::Dir, false, "", "", Minimal, Never, true, false, "the desktop's files"},
        {"README", K::File, false, "", "", Minimal, Never, true, false, "this tree, with the mount's path, the preset and the counts"},
        {"ctl", K::File, true, "", "", Full, Full, false, false, "shell commands: preset NAME, workspace N, notify TEXT, lock, reload"},
        {"why", K::File, false, "", "", Agent, Never, false, false, "why the last refused write was refused"},
        {"events", K::Stream, false, "", "", Agent, Never, false, false, "changes as JSON lines: the recent ones, then waits for more"},
        {"events.log", K::File, false, "", "", Agent, Never, true, false, "the recent changes only, and ends"},
        {"desktop.md", K::File, false, "desktopMd", "", Minimal, Never, false, false, "the desktop as Markdown"},
        {"preset", K::File, true, "preset", "preset", Minimal, Full, true, false, "the preset's name; a write switches"},
        {"workspace", K::File, true, "workspace", "workspace", Minimal, Full, true, true, "the workspace's number; a write goes there"},
        {"selection", K::File, true, "", "", Work, Work, false, false, "one literal object for STYX's default action"},
        {"styx.log", K::File, false, "", "", Agent, Never, false, false, "what STYX routed lately, and by which rule"},
        {"styx.rules", K::File, true, "", "", Work, Full, false, false, "STYX's live rules (port=NAME, -> port:NAME)"},
        {"styx", K::Dir, false, "", "", Agent, Agent, false, false, "STYX: what to route, and its ports"},
        {"styx/send", K::File, true, "", "", Never, Never, false, false, "objects or pipelines for STYX to route"},
        {"styx/index", K::File, false, "", "", Never, Never, false, false, "port, readers now, messages delivered"},
        {"styx/port", K::Dir, false, "", "", Never, Never, false, false, "one file a port"},
        {"styx/port/*", K::Stream, false, "", "", Never, Never, false, false, "a read waits for the port's next message"},
        {"wires", K::Dir, false, "", "", Full, Full, true, false, "session rules"},
        {"wires/status", K::File, false, "", "", Never, Never, true, false, "the rules, as JSON"},
        {"wires/ctl", K::File, true, "", "", Never, Never, false, false, "rules JSON, pause ID, resume ID or stop"},
        {"win", K::Dir, false, "windows", "focus", Agent, Work, true, false, "the open windows"},
        {"win/index", K::File, false, "windows", "", Never, Never, true, false, "id, app, workspace, state, pid, cpu, title"},
        {"win/current", K::Link, false, "windows", "", Never, Never, true, false, "the focused window"},
        {"win/*", K::Dir, false, "windows", "", Never, Never, true, false, "one window; its number stays while it lives"},
        {"win/*/app", K::File, false, "windows", "", Never, Never, true, false, "the application's id"},
        {"win/*/title", K::File, false, "windows", "", Never, Never, true, false, "the title"},
        {"win/*/pid", K::File, false, "windows", "", Never, Never, true, false, "the process (Wayfire; 0 elsewhere)"},
        {"win/*/ws", K::File, false, "windows", "", Never, Never, true, false, "the workspace"},
        {"win/*/geom", K::File, false, "windows", "", Never, Never, true, false, "X Y W H (Wayfire; empty elsewhere)"},
        {"win/*/cpu", K::File, false, "windows", "", Never, Never, true, false, "the process's CPU, in percent"},
        {"win/*/state", K::File, false, "windows", "", Never, Never, true, false, "focused, minimized, floating, pinned or normal"},
        {"win/*/ctl", K::File, true, "windows", "", Never, Never, true, false, "focus, close, minimize, ws N ..."},
        {"win/*/event", K::Stream, false, "windows", "", Never, Never, false, false, "a line a change; gone when it closes"},
        {"clip", K::Dir, false, "clip", "", Work, Work, false, false, "the clipboard"},
        {"clip/now", K::File, true, "clip", "", Never, Never, false, false, "the selection now (text, at most 1 MiB); a write sets it"},
        {"clip/history", K::File, false, "clip", "", Never, Never, false, false, "the history"},
        {"media", K::Dir, false, "media", "", Work, Work, true, false, "the MPRIS player"},
        {"media/now", K::File, false, "media", "", Never, Never, true, false, "what plays"},
        {"media/ctl", K::File, true, "", "", Never, Never, true, true, "play, pause, toggle, next, prev"},
        {"audio", K::Dir, false, "audio", "audio", Work, Work, true, false, "PipeWire's audio"},
        {"audio/volume", K::File, true, "audio", "", Never, Never, true, false, "0..100; +N and -N step"},
        {"audio/mute", K::File, true, "audio", "", Never, Never, true, false, "on or off; mute, unmute, toggle"},
        {"audio/mic", K::File, true, "audio", "", Never, Never, true, false, "the microphone: volume and muted or live"},
        {"audio/sinks", K::File, false, "audio", "", Never, Never, true, false, "the outputs"},
        {"audio/streams", K::File, false, "audio", "", Never, Never, true, false, "what plays through them"},
        {"audio/ctl", K::File, true, "", "", Never, Never, true, true, "mute, unmute, toggle, volume N, mic, sink, stream"},
        {"timers", K::Dir, true, "timers", "timer", Work, Work, true, false, "HOURGLASS's countdowns and the stopwatch"},
        {"timers/index", K::File, false, "timers", "", Never, Never, true, false, "id, state, left, length, label"},
        {"timers/stopwatch", K::File, false, "timers", "", Never, Never, true, false, "running or stopped, the time, the laps"},
        {"timers/new", K::File, true, "", "", Never, Never, true, false, "DURATION [LABEL] starts one"},
        {"timers/ctl", K::File, true, "", "", Never, Never, true, false, "add, pause, resume, toggle, restart, rm, plus, clear, sw"},
        {"timers/*", K::File, true, "timers", "", Never, Never, true, false, "one countdown; rm cancels it"},
        {"downloads", K::Dir, true, "downloads", "", Work, Work, true, false, "SIPHON's queue"},
        {"downloads/index", K::File, false, "downloads", "", Never, Never, true, false, "id, status, percent, speed, eta, tool, title, file"},
        {"downloads/new", K::File, true, "", "", Never, Never, true, false, "[MODE] [FROM-TO] URL adds one"},
        {"downloads/ctl", K::File, true, "", "", Never, Never, true, false, "add, cancel, retry, rm, clear"},
        {"downloads/*", K::File, true, "downloads", "", Never, Never, true, false, "one download; rm cancels or forgets it"},
        {"alerts", K::Dir, false, "alerts", "", Work, Work, false, false, "critical alerts and notifications"},
        {"alerts/active", K::File, false, "alerts", "", Never, Never, false, false, "the alerts now"},
        {"alerts/history", K::File, false, "alerts", "", Never, Never, false, false, "the notifications"},
        {"alerts/ctl", K::File, true, "", "", Never, Never, false, false, "notify TEXT, dismiss ..."},
        {"sonar", K::Dir, false, "sonar", "sonar", Agent, Work, false, false, "network connections and the firewall"},
        {"sonar/hosts", K::File, false, "sonar", "", Never, Never, false, false, "the hosts programs talk to"},
        {"sonar/listen", K::File, false, "sonar", "", Never, Never, false, false, "the ports that listen"},
        {"sonar/firewall", K::File, false, "sonar", "", Never, Never, false, false, "the firewall; watching=0 while SONAR is closed"},
        {"sonar/notifications", K::File, false, "sonar", "", Never, Never, false, false, "on or off"},
        {"sonar/ctl", K::File, true, "", "", Never, Never, false, false, "refresh, mute, unmute, block HOST ..."},
        {"peers", K::Dir, false, "peers", "", Work, Work, true, false, "RAVEN's peers on the LAN"},
        {"peers/index", K::File, false, "peers", "", Never, Never, true, false, "slug, name, address, known or new"},
        {"peers/*", K::Dir, false, "peers", "", Never, Never, false, false, "one peer"},
        {"peers/*/info", K::File, false, "peers", "", Never, Never, false, false, "the peer, as JSON"},
        {"peers/*/drop", K::Dir, true, "peers", "", Never, Never, false, false, "a file put here is sent to the peer"},
        {"peers/*/drop/*", K::File, true, "", "", Never, Never, false, false, "a file on its way"},
        {"nox", K::Dir, false, "nox", "", Work, Work, false, false, "the local AI agent"},
        {"nox/state", K::File, false, "nox", "", Never, Never, false, false, "offline, ready or busy, and the mode"},
        {"nox/ask", K::File, true, "", "", Never, Never, false, false, "a question"},
        {"nox/attach", K::File, true, "", "", Never, Never, false, false, "a file or text to talk about"},
        {"nox/ctl", K::File, true, "", "", Never, Never, false, false, "NOX's commands"},
        {"locket", K::Dir, false, "locket", "", Full, Full, false, false, "secrets' names and file crypto, never the secrets"},
        {"locket/entries", K::File, false, "locket", "", Never, Never, false, false, "the entries' names"},
        {"locket/keys", K::File, false, "locket", "", Never, Never, false, false, "the keys"},
        {"locket/ctl", K::File, true, "", "", Never, Never, false, false, "lock, unlock, sign, verify FILE"},
        {"strata", K::Dir, false, "strata", "", Agent, Work, false, false, "the day's journal"},
        {"strata/today", K::File, false, "strata", "", Never, Never, false, false, "today's entries"},
        {"strata/note", K::File, true, "strata", "", Never, Never, false, false, "today's note; a write replaces it"},
        {"panels", K::Dir, false, "panels", "panel", Agent, Work, true, false, "the shell's panels"},
        {"panels/index", K::File, false, "panels", "", Never, Never, true, false, "key, open or closed, label, hint"},
        {"panels/*", K::Dir, false, "panels", "", Never, Never, true, false, "one panel"},
        {"panels/*/label", K::File, false, "panels", "", Never, Never, true, false, "its name"},
        {"panels/*/glyph", K::File, false, "panels", "", Never, Never, true, false, "its glyph"},
        {"panels/*/hint", K::File, false, "panels", "", Never, Never, true, false, "what it is for"},
        {"panels/*/state", K::File, false, "panels", "", Never, Never, true, false, "open or closed"},
        {"panels/*/ctl", K::File, true, "", "", Never, Never, true, true, "open, close, toggle"},
        {"pins", K::Dir, true, "pins", "", Work, Work, true, false, "the pinned applications"},
        {"pins/index", K::File, false, "pins", "", Never, Never, true, false, "place, id, name"},
        {"pins/ctl", K::File, true, "", "", Never, Never, true, false, "add ID, remove ID, move ID -1|1"},
        {"pins/*", K::File, true, "pins", "", Never, Never, true, false, "one pin; rm unpins, touch pins"},
        {"tasks", K::Dir, true, "tasks", "tasks", Work, Work, true, false, "today's open tasks"},
        {"tasks/index", K::File, false, "tasks", "", Never, Never, true, false, "file, task or habit, day, time, text"},
        {"tasks/new", K::File, true, "", "", Never, Never, true, false, "a line adds a task"},
        {"tasks/ctl", K::File, true, "", "", Never, Never, true, false, "done FILE ticks, drop FILE takes it off"},
        {"tasks/*", K::File, true, "tasks", "", Never, Never, true, false, "one task; rm ticks it"},
        {"ns", K::Dir, false, "", "", Minimal, Never, false, false, "the namespace profiles"},
        {"ns/index", K::File, false, "", "", Never, Never, false, false, "name, network, what it shows"},
        {"ns/*", K::File, false, "", "", Never, Never, false, false, "one profile, as JSON"},
    };
    return rows;
}

// STYX's files under their first names, Plan 9's plumber's (until 2026-12-18): plumb is styx/send, plumb.rules is
// styx.rules, plumb.log is styx.log. Every path the tree is asked for goes through here, so the old names still work.
inline void canonical(std::vector<std::string>& parts) {
    if (parts.empty()) return;
    if (parts[0] == "plumb" && parts.size() == 1) parts = {"styx", "send"};
    else if (parts[0] == "plumb.rules") parts[0] = "styx.rules";
    else if (parts[0] == "plumb.log") parts[0] = "styx.log";
}

inline std::vector<std::string> split(const std::string& path) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < path.size()) {
        size_t j = path.find('/', i);
        if (j == std::string::npos) j = path.size();
        if (j > i) out.push_back(path.substr(i, j - i));
        i = j + 1;
    }
    canonical(out);
    return out;
}

// The row of a path ("win/7/ctl" -> "win/*/ctl"): a fixed word wins over '*'. nullptr when the tree has no such row.
inline const Node* find(const std::vector<std::string>& parts) {
    const Node* best = nullptr;
    int bestFixed = -1;
    for (const auto& n : table()) {
        const auto words = split(n.path);
        if (words.size() != parts.size()) continue;
        int fixed = 0;
        bool ok = true;
        for (size_t i = 0; i < words.size() && ok; ++i) {
            if (words[i] == parts[i]) fixed += 1 << (int(words.size() - i));   // the earlier word counts more
            else ok = words[i] == "*";
        }
        if (ok && fixed > bestFixed) { best = &n; bestFixed = fixed; }
    }
    return best;
}
inline const Node* find(const std::string& path) { return find(split(path)); }

// A folder's children in the table: fixed names, and "*" once when its names come from the state.
inline std::vector<std::string> children(const Node& dir) {
    std::vector<std::string> out;
    const auto base = split(dir.path);
    for (const auto& n : table()) {
        const auto words = split(n.path);
        if (words.size() != base.size() + 1) continue;
        if (!std::equal(base.begin(), base.end(), words.begin())) continue;
        out.push_back(words.back());
    }
    return out;
}

// The top-level row a path is under, which carries who sees it.
inline const Node* top(const std::string& path) {
    const auto words = split(path);
    return words.empty() ? find(std::vector<std::string>{}) : find(std::vector<std::string>{words[0]});
}

// 9P's desktop view: the row and every folder above it exported, and nothing that waits.
inline bool remote(const std::string& path) {
    auto words = split(path);
    for (size_t n = 0; n <= words.size(); ++n) {
        const Node* row = find(std::vector<std::string>(words.begin(), words.begin() + long(n)));
        if (!row || !row->remote || row->kind == Kind::Stream) return false;
    }
    return true;
}
inline bool remoteWrite(const std::string& path) {
    const Node* row = find(path);
    return row && row->remoteWrite && remote(path);
}

inline const char* kindName(Kind k) {
    switch (k) {
    case Kind::Dir: return "dir";
    case Kind::File: return "file";
    case Kind::Stream: return "stream";
    case Kind::Link: return "link";
    }
    return "?";
}
inline const char* levelName(int l) {
    switch (l) {
    case Minimal: return "minimal";
    case Agent: return "nox";
    case Work: return "work";
    case Full: return "full";
    default: return "-";
    }
}


// ---- one policy for what a program may see (ROADMAP 8.6) ----------------------------------------------------------
// A view is what a program is shown of the tree: the namespace profiles (`zoria ns`) and 9P's desktop view are views
// of the same table. A level view shows every top-level entry its level reaches, read-write from the entry's write
// level; the remote view is what 9P exports to another machine (the rows marked remote, writable where remoteWrite).
struct View {
    const char* name;
    const char* about;
    int level;           // Never for the remote view
    bool airgap;         // a namespace without the network
};
inline const std::vector<View>& views() {
    static const std::vector<View> list = {
        {"full", "Complete /zoria desktop filesystem (read-write, all subsystems)", Full, false},
        {"work", "Project workspace namespace: full /zoria except locket, wires and raw ctl", Work, false},
        {"nox", "Agent-safe namespace: desktop state, windows, panels, events, SONAR, STRATA and STYX (no locket, no clip, no peers, no ctl)", Agent, false},
        {"minimal", "Read-only minimal view: README, desktop.md, preset and workspace only", Minimal, false},
        {"airgap", "Network-isolated Linux netns (--unshare-net) with read-only minimal /zoria view", Minimal, true},
        {"remote", "What 9P exports to another machine: windows, panels, pins, tasks, media, audio, timers and downloads (read-only but its controls)", Never, false},
    };
    return list;
}
inline const View* view(const std::string& name) {
    for (const auto& v : views()) if (name == v.name) return &v;
    return nullptr;
}
inline bool sees(const View& v, const std::string& path) {
    if (v.level == Never) return path.empty() || remote(path);
    const Node* t = top(path);
    return path.empty() || (t && t->see != Never && v.level >= t->see && find(path));
}
inline bool writes(const View& v, const std::string& path) {
    if (v.level == Never) return remoteWrite(path);
    const Node* t = top(path);
    const Node* row = find(path);
    return sees(v, path) && row && row->write && t->writeFrom != Never && v.level >= t->writeFrom;
}
// What a namespace binds for a view: each path once, the widest that is wholly shown (a top-level entry, or for the
// remote view the files of an entry it shows only in part), read-write or read-only.
struct Bind { std::string path; bool rw; };
inline std::vector<Bind> binds(const View& v) {
    std::vector<Bind> out;
    for (const auto& n : table()) {
        const auto words = split(n.path);
        if (words.size() != 1 || !sees(v, n.path)) continue;
        if (v.level != Never) {
            out.push_back({n.path, n.writeFrom != Never && v.level >= n.writeFrom});
            continue;
        }
        // remote: the whole entry when every row under it is shown, else its shown files one by one; controls rw
        bool whole = true;
        std::vector<Bind> parts;
        for (const auto& m : table()) {
            const std::string p = m.path;
            if (p.compare(0, words[0].size() + 1, words[0] + "/") != 0) continue;
            // a file that waits is kept from 9P because its server answers one request at a time, not for what it
            // holds: a namespace serves it, so it does not split the entry
            if (!sees(v, p) && !(m.kind == Kind::Stream && remote(p.substr(0, p.rfind('/'))))) { whole = false; continue; }
            if (!sees(v, p)) continue;
            if (m.kind != Kind::Dir && p.find('*') == std::string::npos) parts.push_back({p, writes(v, p)});
        }
        if (whole || n.kind != Kind::Dir) {
            out.push_back({n.path, n.kind != Kind::Dir && writes(v, n.path)});
            if (n.kind == Kind::Dir)   // its controls, writable over the read-only entry
                for (const auto& part : parts) if (part.rw) out.push_back(part);
        } else {
            for (const auto& part : parts) out.push_back(part);
        }
    }
    return out;
}

// The tree in a few lines, for the mount's README: each top-level row and what it holds.
inline std::string summary(const std::string& indent) {
    std::string out;
    for (const auto& n : table()) {
        const auto words = split(n.path);
        if (words.size() != 1) continue;
        std::string name = words[0] + (n.kind == Kind::Dir ? "/" : "");
        if (name.size() < 13) name.resize(13, ' ');
        std::string line = indent + name + " " + n.about;
        if (n.kind == Kind::Dir) {
            std::string kids;
            for (const auto& c : children(n)) kids += (kids.empty() ? "" : ", ") + (c == "*" ? std::string("<name>") : c);
            if (!kids.empty()) line += " (" + kids + ")";
        }
        out += line + "\n";
    }
    return out;
}

// README.md's table of the tree (between its "zoria-nodes" markers; tests/test_zoriafs.py compares them).
inline std::string markdown() {
    std::string out = "| Path | Kind | Write | Seen from | Over 9P | What it is |\n|---|---|---|---|---|---|\n";
    std::vector<int> see;   // the top-level row's level, for the rows under it
    for (const auto& n : table()) {
        if (!n.path[0]) continue;
        const Node* t = top(n.path);
        out += std::string("| `") + n.path + (n.kind == Kind::Dir ? "/" : "") + "` | " + kindName(n.kind) + " | " +
               (n.write ? "yes" : "") + " | " + levelName(t ? t->see : Never) + " | " +
               (remoteWrite(n.path) ? "read, write" : remote(n.path) ? "read" : "") + " | " + n.about + " |\n";
    }
    return out;
}

// ---- the checks on a write ----------------------------------------------------------------------------------------
inline std::string trim(std::string s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) a++;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) b--;
    return s.substr(a, b - a);
}
inline std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
// an id the daemon makes (a timer, a download, a rule, a panel's key)
inline bool identifier(const std::string& key) {
    return !key.empty() && key.size() <= 64 &&
           key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == std::string::npos;
}
// a name the shell gives (an application's id, a task's file): one path word
inline bool safeName(const std::string& name) {
    if (name.empty() || name == "." || name == ".." || name.size() > 200) return false;
    for (unsigned char c : name)
        if (c == '/' || c < 0x20 || c == 0x7f) return false;
    return true;
}

// What a control file accepts, by its form alone: the mount (checked in flush, so close(2) can say EINVAL) and 9P's
// controls ask the same. Empty: the write is fine. Files not named here keep their own leniency.
inline std::string formProblem(const std::string& path, const std::string& data) {
    const auto p = split(path);
    const std::string t = trim(data);
    auto lines = [&](const std::function<std::string(const std::string&)>& one) -> std::string {
        std::istringstream in(t);
        std::string line;
        while (std::getline(in, line))
            if (line = trim(line); !line.empty())
                if (auto e = one(line); !e.empty()) return e;
        return "";
    };
    auto split1 = [](const std::string& line, std::string& verb, std::string& rest) {
        const size_t sp = line.find_first_of(" \t");
        verb = lower(sp == std::string::npos ? line : line.substr(0, sp));
        rest = sp == std::string::npos ? "" : trim(line.substr(sp + 1));
    };
    auto percent = [](std::string v, bool relative) {
        if (!v.empty() && v.back() == '%') v.pop_back();
        if (relative && !v.empty() && (v[0] == '+' || v[0] == '-')) v = v.substr(1);
        return !v.empty() && v.size() <= 3 && v.find_first_not_of("0123456789") == std::string::npos && std::stoi(v) <= 100;
    };
    // as HOURGLASS reads it: minutes, M:SS or H:MM:SS, or 1h30m / 90s / 1h30
    auto duration = [](const std::string& d) {
        static const std::regex re(R"(^(\d+(\.\d+)?|\d+(:\d{1,2}){1,2}|((\d+(\.\d+)?)\s*[hms]\s*)+(\d+)?)$)", std::regex::icase);
        return std::regex_match(d, re) && d.find_first_not_of("0:.") != std::string::npos;
    };
    auto id = [](const std::string& v) { return identifier(v); };
    if (p.size() == 1 && p[0] == "workspace")
        return t.empty() || t.size() > 3 || t[0] == '0' || t.find_first_not_of("0123456789") != std::string::npos
                   ? "expected workspace 1..999" : "";
    if (p.size() == 2 && p[0] == "media" && p[1] == "ctl")
        return lines([](const std::string& l) {
            const auto v = lower(l);
            return v == "play" || v == "pause" || v == "toggle" || v == "next" || v == "prev" ? "" : "unknown media command";
        });
    if (p.size() == 2 && p[0] == "audio") {
        const auto lw = lower(t);
        if (p[1] == "volume") return percent(t, true) ? "" : "expected 0..100, +N or -N";
        if (p[1] == "mute")
            return lw == "on" || lw == "1" || lw == "true" || lw == "mute" || lw == "off" || lw == "0" || lw == "false" ||
                           lw == "unmute" || lw == "toggle" ? "" : "expected mute, unmute or toggle";
        if (p[1] == "mic")
            return lw == "mute" || lw == "on" || lw == "unmute" || lw == "off" || lw == "live" || lw == "toggle" || percent(t, false)
                       ? "" : "expected mute, unmute, toggle or 0..100";
        if (p[1] == "ctl")
            return lines([&](const std::string& l) -> std::string {
                std::string verb, rest;
                split1(l, verb, rest);
                if (verb == "mute" || verb == "unmute" || verb == "toggle") return rest.empty() ? "" : "no argument after " + verb;
                if (verb == "volume" || verb == "vol") return percent(rest, true) ? "" : "expected volume 0..100, +N or -N";
                if (verb == "mic" || verb == "sink" || verb == "stream") return rest.empty() ? verb + " needs an argument" : "";
                return "unknown audio command: " + verb;
            });
        return "";
    }
    if (p.size() == 2 && p[0] == "timers") {
        auto timerLine = [&](const std::string& l) -> std::string {
            std::string dur, label;
            split1(l, dur, label);
            return duration(dur) ? "" : "expected a duration such as 25m, 1h30m, 90s or 5:00";
        };
        if (p[1] == "new") return t.empty() ? "expected a duration" : lines(timerLine);
        if (p[1] == "ctl")
            return lines([&](const std::string& l) -> std::string {
                std::string verb, rest;
                split1(l, verb, rest);
                if (verb == "add") return timerLine(rest);
                if (verb == "pause" || verb == "resume" || verb == "toggle" || verb == "restart" || verb == "rm")
                    return id(rest) ? "" : verb + " needs a timer id";
                if (verb == "plus") {
                    std::string tid, dur;
                    split1(rest, tid, dur);
                    return id(tid) && duration(dur) ? "" : "expected plus ID DURATION";
                }
                if (verb == "clear") return rest.empty() ? "" : "no argument after clear";
                if (verb == "sw") {
                    const auto op = lower(rest);
                    return op == "toggle" || op == "lap" || op == "reset" ? "" : "expected sw toggle, lap or reset";
                }
                return "unknown timer command: " + verb;
            });
        return "";
    }
    if (p.size() == 2 && p[0] == "downloads") {
        auto url = [](const std::string& spec) {
            std::istringstream words(spec);
            std::string w, last;
            while (words >> w) last = w;
            return last.find("://") != std::string::npos || last.rfind("magnet:", 0) == 0 ? "" : "expected a URL or magnet link";
        };
        if (p[1] == "new") return t.empty() ? "expected a URL" : lines(url);
        if (p[1] == "ctl")
            return lines([&](const std::string& l) -> std::string {
                std::string verb, rest;
                split1(l, verb, rest);
                if (verb == "add") return url(rest);
                if (verb == "cancel" || verb == "retry" || verb == "rm") return id(rest) ? "" : verb + " needs a download id";
                if (verb == "clear") return rest.empty() ? "" : "no argument after clear";
                return "unknown download command: " + verb;
            });
        return "";
    }
    if (p.size() == 3 && p[0] == "panels" && p[2] == "ctl") {
        const auto v = lower(t);
        return v == "open" || v == "close" || v == "toggle" ? "" : "expected open, close or toggle";
    }
    if (p.size() == 2 && p[0] == "pins" && p[1] == "ctl")
        return lines([](const std::string& l) -> std::string {
            std::istringstream words(l);
            std::string verb, pid, extra;
            long long by = 0;
            words >> verb >> pid;
            verb = lower(verb);
            if (!safeName(pid)) return "expected add|remove|move APP-ID";
            if (verb == "move") return (words >> by) && (by == -1 || by == 1) && !(words >> extra) ? "" : "expected move APP-ID -1|1";
            return (verb == "add" || verb == "remove") && !(words >> extra) ? "" : "expected add|remove|move APP-ID";
        });
    if (p.size() == 2 && p[0] == "tasks" && p[1] == "new") return t.empty() ? "expected a line of text" : "";
    if (p.size() == 2 && p[0] == "tasks" && p[1] == "ctl")
        return lines([&](const std::string& l) -> std::string {
            std::string verb, file;
            split1(l, verb, file);
            return verb == "done" || verb == "drop" ? "" : "expected done FILE or drop FILE";
        });
    return "";
}

}  // namespace nodes
}  // namespace zoria
