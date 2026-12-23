// zoriafs.cpp — FUSE3 Desktop Filesystem + STYX router + Linux Namespaces for ZORIA / ZORIA.
//
//   bin/zoriafs serve [--mount DIR] [--drop-dir DIR] [--rules FILE] [--state FILE] [--exit-on-eof]
//   bin/zoriafs styx [--rules FILE] [--verb VERB] [--extra ARG] TARGET...
//   bin/zoriafs ns list | run [NS_OPTIONS...] [-- CMD...]
//   bin/zoriafs unmount [DIR]
//
// Mounted at $XDG_RUNTIME_DIR/zoria (by default) and exposed inside Linux namespaces at /zoria.
// When run under the shell (services/ZoriaFs.qml), reads JSON-line state snapshots on stdin:
//   {"cmd":"state", "preset":"...", "workspace":1, "desktopMd":"...", "windows":[...], "clip":{...},
//    "media":{...}, "alerts":{...}, "sonar":{...}, "peers":[...], "nox":{...}, "locket":{...}, "strata":{...},
//    "panels":[{"key","label","glyph","hint","open"}], "pins":[{"id","name"}], "tasks":[{"id","text","day","at","habit"}]}
//   A snapshot may carry "seq" (counted changes, ROADMAP 8.4) and "full"; only the sections that changed are sent.
//   {"cmd":"hello", "answers":true}     the shell answers writes (ROADMAP 8.2)
//   {"cmd":"answer", "ask":N, "ok":true|false, "why":"..."}
//   {"cmd":"happened", "topic":"job|download|build|shot", "value":"..."}     something that happens at a moment (WIRES)
//   {"cmd":"cables", "rules":[...]}     the patchbay's cables, as WIRES rules; answered with {"ev":"cables","ok":...,"why":"..."}
//   {"cmd":"cable_test", "id":"c1"}     that cable's action, now
//   {"cmd":"quit"}
// And emits JSON-line events on stdout whenever any control file, STYX sink, or RAVEN dropbox is written:
//   {"ev":"ready", "mount":"..."}
//   {"ev":"resync", "had":N, "got":M}     a counted change went missing: send a whole snapshot
//   (an event a write sent carries "ask":N when the shell answers writes)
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
//   {"ev":"cable_run", "cable":"c1"}      run the command the patchbay keeps for this cable (any event a cable sent carries "cable")
//   {"ev":"plumb", "kind":"file", "verb":"lock", "target":"/tmp/a", "extra":"", "action":"locket:lock"}
//     (taken by a program reading a STYX port: "action":"port:edit", "port":"edit", "delivered":N, "fallback":"weles:open";
//      the shell runs nothing for it)

#define FUSE_USE_VERSION 312
#include <fuse3/fuse.h>

#include "../helper/json.hpp"
#include "nodes.hpp"
#include "ns.hpp"
#include "ninep.hpp"
#include "wires.hpp"
#include "plumber.hpp"
#include "cli.hpp"

#include <fcntl.h>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <regex>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using namespace zoria;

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

struct AudioState {
    int volume = 0;        // 0..100
    bool muted = false;
    int micVolume = 0;     // 0..100
    bool micMuted = false;
    std::string sinks;     // TSV: id\tdefault\tvolume\tstate\tname
    std::string streams;   // TSV: id\tvolume\tstate\tname
};

struct TimerInfo {
    std::string id, label;
    long long durationMs = 0;
    long long endsAtMs = 0; // epoch ms when running (remaining computed live on read, zero polling)
    long long leftMs = 0;   // remaining ms when paused
    bool paused = false;
    bool done = false;
};

struct StopwatchState {
    bool running = false;
    long long startedMs = 0;
    long long accumMs = 0;
    std::string laps;       // TSV: n\ttotal\tsplit
};

struct DownloadInfo {
    std::string id, status, pct, speed, eta, tool, mode, title, url, file;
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
    AudioState audio;
    std::vector<TimerInfo> timers;
    StopwatchState stopwatch;
    std::set<std::string> seenDoneTimers;
    std::vector<DownloadInfo> downloads;
    std::string alertsActive;
    std::string alertsHistory;
    bool sonarNotifications = true;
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

// Files whose reads wait for something to happen: `events`, win/<id>/event and styx/port/<name>.
enum class Stream { None, Events, Win, Port };

// One open file that waits, with a queue, a lock and a condition of its own. Whoever has news takes the lock of the
// state it changed (today the one g_d.mu; later the lock of that part: windows, events, styx) only to find the
// readers and post to them; a reader waits on its own lock, never the state's, so a waiting read holds nothing
// anybody else needs. Lock order: state (g_d.mu) -> the table of readers (Readers::mu) -> one Reader::mu.
struct Reader {
    Stream kind = Stream::None;
    std::string key;                    // the window's id, or the port's name
    size_t cap = 4096;                  // a reader that stopped reading loses the oldest first
    std::mutex mu;
    std::condition_variable cv;
    std::deque<std::string> queue;      // lines (events, a window's event), or whole messages (a port)
    bool gone = false;                  // its window closed: what is queued, then EOF
    bool stop = false;                  // the daemon ends: EOF at once

    void post(std::string item) {
        {
            std::lock_guard<std::mutex> lk(mu);
            if (gone || stop) return;
            if (queue.size() >= cap) queue.pop_front();
            queue.push_back(std::move(item));
        }
        cv.notify_all();
    }
    void end(bool stopping) {
        {
            std::lock_guard<std::mutex> lk(mu);
            (stopping ? stop : gone) = true;
        }
        cv.notify_all();
    }
    bool ended() {
        std::lock_guard<std::mutex> lk(mu);
        return gone || stop;
    }
};

// The table of waiting readers: a part of the state with its own lock already.
struct Readers {
    static constexpr size_t kMax = 96;  // leaves most of the loop's threads free for everybody else
    std::mutex mu;
    std::vector<std::shared_ptr<Reader>> all;

    bool add(const std::shared_ptr<Reader>& r) {
        std::lock_guard<std::mutex> lk(mu);
        if (all.size() >= kMax) return false;
        all.push_back(r);
        return true;
    }
    void remove(const Reader* r) {
        std::lock_guard<std::mutex> lk(mu);
        all.erase(std::remove_if(all.begin(), all.end(), [&](const auto& x) { return x.get() == r; }), all.end());
    }
    // The readers of KIND (and KEY, when given), copied out so posting holds only each reader's own lock.
    std::vector<std::shared_ptr<Reader>> of(Stream kind, const std::string& key = "") {
        std::lock_guard<std::mutex> lk(mu);
        std::vector<std::shared_ptr<Reader>> out;
        for (const auto& r : all)
            if (r->kind == kind && (key.empty() || r->key == key)) out.push_back(r);
        return out;
    }
    void stopAll() {
        for (const auto& r : of(Stream::Events)) r->end(true);
        for (const auto& r : of(Stream::Win)) r->end(true);
        for (const auto& r : of(Stream::Port)) r->end(true);
    }
};

struct OpenHandle {
    std::shared_ptr<Reader> reader;     // set for a file whose reads wait
    bool nonblock = false;              // opened O_NONBLOCK: EAGAIN instead of waiting
    std::string src, wdir;              // who opened plumb or selection to write, and in which folder
    bool isDrop = false;
    bool isWrite = false;
    bool clearClip = false;
    bool controlFlushed = false;
    size_t appliedSize = 0;     // styx.rules: how much of it flush has put in force
    bool applied = false;       // flush applied it already (the shell answers writes): release does not again
    bool rejected = false;      // flush found the write malformed: close() reported EINVAL and release applies nothing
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
    // Compare shell snapshots, not writes to ctl: a request may be refused or superseded.
    std::map<std::string, std::string> observed;
    long long sequence = 0;
    std::deque<std::string> events;
    std::string eventLog; // Lazily rebuilt once per journal change, under the state mutex.
    std::vector<wires::Rule> sessionRules;
    std::vector<wires::Rule> cableRules;      // the patchbay's (PRESETS D58), sent by the shell; apart from the ones of `zoria wires start`
    std::vector<js::Value> pendingEvents;
    long long actionsSent = 0;
    std::string lastRule;
    std::string mountDir;
    std::string dropDir;
    std::atomic<bool> stopping{false};
    Readers readers;                          // open files whose reads wait (their own lock)
    std::map<std::string, long long> portDelivered;   // messages each port's readers were given (styx part)
    // A lock per part of the state (ROADMAP 8.3). `mu` is the desktop's state the shell sends (windows, panels, tasks
    // ...) and the session rules; `styxMu` is STYX's (rules, plumb.log, the ports' counts), so routing a message never
    // waits for a snapshot; `journalMu` is the events journal (events, events.log), so a reader that follows it does
    // not either. Order: mu -> styxMu -> journalMu -> Readers::mu -> one Reader::mu.
    std::mutex styxMu;
    std::mutex journalMu;
    bool inFuse = false;                      // serving: fuse_get_context means something
    struct fuse* fuseHandle = nullptr;
    uid_t uid = 0;
    gid_t gid = 0;
    time_t startedAt = 0;

    // Writes that answer (ROADMAP 8.2): once the shell has said it answers ({"cmd":"hello","answers":true}), a write
    // that sends it something waits, at most 2 s, for {"cmd":"answer","ask":N,"ok":...,"why":"..."}.
    std::atomic<bool> answering{false};
    std::mutex askMu;
    std::condition_variable askCv;
    long long nextAsk = 0;
    std::map<long long, std::pair<bool, std::string>> answers;
    std::string lastWhy;                       // under mu: the file `why`
    long long stateSeq = 0, stateMissed = 0;   // under mu: the shell's last counted change, and the counts missed

    // Events leave through a queue and a thread of their own: whoever reads them (the shell) may be busy, or itself be
    // waiting for a file of this disk, and a full pipe held the disk's threads, so everything stopped and not even
    // SIGTERM ended it. More than `outMost` unread is not kept: a write that asks for an answer then says so.
    static constexpr size_t outMost = 8u << 20;
    std::condition_variable outCv;             // with outMu
    std::deque<std::string> outQueue;
    size_t outBytes = 0;
    bool outWriter = false, outBusy = false;
    void startWriter();
    void drain(int ms);                        // before the end: what was said still goes out, if somebody reads
    void emit(const js::Value& given);
};

// The asks of the write this thread applies (applyAndAsk), so every event it sends carries one.
thread_local std::vector<long long>* tlAsks = nullptr;

void Daemon::emit(const js::Value& given) {
    js::Value ev = given;
    if (tlAsks && answering) {
        long long id;
        {
            std::lock_guard<std::mutex> lk(askMu);
            id = ++nextAsk;
        }
        ev.set("ask", id);
        tlAsks->push_back(id);
    }
    {
        std::lock_guard<std::mutex> lk(outMu);
        std::string line = js::dump(ev) + "\n";
        if (outWriter) {
            if (outBytes + line.size() > outMost) return;
            outBytes += line.size();
            outQueue.push_back(std::move(line));
        } else {
            fwrite(line.data(), 1, line.size(), stdout);
            fflush(stdout);
        }
    }
    outCv.notify_all();
}

void Daemon::startWriter() {
    outWriter = true;                          // no other thread runs yet
    std::thread([this]() {
        std::unique_lock<std::mutex> lk(outMu);
        for (;;) {
            outCv.wait(lk, [this]() { return !outQueue.empty(); });
            const std::string line = std::move(outQueue.front());
            outQueue.pop_front();
            outBytes -= line.size();
            outBusy = true;
            lk.unlock();
            for (size_t at = 0; at < line.size();) {                   // not stdio: its lock would hold the end up
                const ssize_t n = write(STDOUT_FILENO, line.data() + at, line.size() - at);
                if (n < 0 && errno == EINTR) continue;
                if (n <= 0) break;
                at += static_cast<size_t>(n);
            }
            lk.lock();
            outBusy = false;
            outCv.notify_all();
        }
    }).detach();
}

void Daemon::drain(int ms) {
    std::unique_lock<std::mutex> lk(outMu);
    if (outWriter) outCv.wait_for(lk, std::chrono::milliseconds(ms), [this]() { return outQueue.empty() && !outBusy; });
}

Daemon g_d;

// The lock of the part of the state a path shows: STYX's files, the journal's, or the desktop's; all three for the
// root, whose listing reads every part.
struct PartLock {
    std::unique_lock<std::mutex> state, styx, journal;
    explicit PartLock(const std::vector<std::string>& parts) {
        const std::string top = parts.empty() ? "" : parts[0];
        const bool all = parts.empty();
        const bool isJournal = top == "events" || top == "events.log";
        const bool isStyx = top == "styx" || top == "styx.log" || top == "styx.rules" || top == "selection";
        if (all || (!isJournal && !isStyx)) state = std::unique_lock<std::mutex>(g_d.mu);
        if (all || isStyx) styx = std::unique_lock<std::mutex>(g_d.styxMu);
        if (all || isJournal) journal = std::unique_lock<std::mutex>(g_d.journalMu);
    }
};

std::string envStr(const char* name, const std::string& def = "") {
    const char* v = std::getenv(name);
    return (v && *v) ? std::string(v) : def;
}

std::string defaultMountDir() {
    std::string rt = envStr("XDG_RUNTIME_DIR");
    if (!rt.empty()) return rt + "/zoria";
    return "/tmp/zoria-" + std::to_string(getuid());
}

std::string defaultDropDir() {
    std::string rt = envStr("XDG_RUNTIME_DIR");
    if (!rt.empty()) return rt + "/zoria-drop";
    return "/tmp/zoria-drop-" + std::to_string(getuid());
}

std::string defaultRulesPath() { return zoria::styxRulesPath(); }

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
    nodes::canonical(parts);    // STYX's files under their first names (plumb, plumb.rules, plumb.log)
    return parts;
}

const WindowInfo* findWinLocked(const std::string& id) {
    for (const auto& w : g_d.st.windows)
        if (w.id == id) return &w;
    return nullptr;
}

// A name that can be a file's: no slash, no leading dot, nothing a shell would trip over.
bool safeName(const std::string& name) { return nodes::safeName(name); }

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

const TimerInfo* findTimerLocked(const std::string& id) {
    for (const auto& t : g_d.st.timers)
        if (t.id == id) return &t;
    return nullptr;
}

const DownloadInfo* findDownloadLocked(const std::string& id) {
    for (const auto& d : g_d.st.downloads)
        if (d.id == id) return &d;
    return nullptr;
}

long long nowEpochMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

std::string fmtDurationMs(long long ms, bool tenths = false) {
    if (ms < 0) ms = 0;
    const long long totalSec = ms / 1000;
    const long long h = totalSec / 3600, m = (totalSec % 3600) / 60, s = totalSec % 60;
    char buf[64];
    if (h > 0) std::snprintf(buf, sizeof buf, "%lld:%02lld:%02lld", h, m, s);
    else std::snprintf(buf, sizeof buf, "%02lld:%02lld", m, s);
    std::string out(buf);
    if (tenths) out += "." + std::to_string((ms % 1000) / 100);
    return out;
}

long long timerRemainingMs(const TimerInfo& t, long long nowMs) {
    if (t.done) return 0;
    if (t.paused) return std::max(0LL, t.leftMs);
    return t.endsAtMs > 0 ? std::max(0LL, t.endsAtMs - nowMs) : std::max(0LL, t.leftMs);
}

std::string timerStateLabel(const TimerInfo& t, long long remMs) {
    if (t.done || (!t.paused && t.endsAtMs > 0 && remMs == 0)) return "done";
    return t.paused ? "paused" : "running";
}

std::string cellOrDash(const std::string& s) {
    if (s.empty()) return "-";
    std::string out = s;
    for (char& c : out) if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    return out;
}

const PeerInfo* findPeerLocked(const std::string& slug) {
    for (const auto& p : g_d.st.peers)
        if (p.slug == slug || p.id == slug || p.name == slug) return &p;
    return nullptr;
}

std::string readmeTextLocked() {
    std::ostringstream ss;
    ss << "ZORIAFS — Desktop Filesystem & STYX router\n"
       << "=====================================================\n"
       << "Mountpoint: " << g_d.mountDir << "  (inside namespaces: /zoria)\n"
       << "Preset:     " << g_d.st.preset << "  |  Workspace: " << g_d.st.workspace << "\n"
       << "Windows:    " << g_d.st.windows.size() << "  |  RAVEN peers: " << g_d.st.peers.size() << "\n\n"
       << "Paths:\n" << nodes::summary("  ");
    return ss.str();
}

void recordLocked(const std::string& topic, const std::string& value, const std::string& key = "");
// Only public identifiers and changed values. Never copy window titles, clipboard data or network addresses.
void observeLocked(const std::string& topic, const std::string& value, const std::string& key = "") {
    auto [it, first] = g_d.observed.try_emplace(topic + "/" + key, value);
    if (first || it->second == value) return;
    it->second = value;
    recordLocked(topic, value, key);
}
void recordLocked(const std::string& topic, const std::string& value, const std::string& key) {
    auto event = js::Value::object();
    const long long t = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::system_clock::now().time_since_epoch()).count();
    if (!key.empty()) event.set("key", key);
    std::lock_guard<std::mutex> journal(g_d.journalMu);
    event.set("seq", ++g_d.sequence).set("t", t).set("topic", topic).set("value", value);   // t: Unix time in ms
    g_d.eventLog.clear();
    g_d.events.push_back(js::dump(event) + "\n");
    for (const auto& r : g_d.readers.of(Stream::Events)) r->post(g_d.events.back());
    if (!g_d.sessionRules.empty() || !g_d.cableRules.empty()) g_d.pendingEvents.push_back(std::move(event));
    if (g_d.events.size() > 128) g_d.events.pop_front();
}

// Evaluate after the entire snapshot so conditions see the same state as the
// trigger. Only observed changes can trigger rules. Never replay the journal.
// One rule's action, sent to the shell; false when its panel is not there. A patchbay cable's says whose it is ("cable").
bool fireRuleLocked(wires::Rule& rule, bool cable) {
    auto msg = js::Value::object();
    if (rule.path == "workspace") {
        msg.set("ev", "workspace").set("num", std::stoi(rule.command));
    } else if (rule.path == "media/ctl") {
        msg.set("ev", "media").set("cmd", rule.command);
    } else if (rule.path == "audio/ctl") {
        const size_t sp = rule.command.find(' ');              // "vol 40", "sink 52", "mic mute": the same words a write there takes
        const std::string verb = rule.command.substr(0, sp);
        msg.set("ev", "audio").set("cmd", verb == "vol" ? "volume" : verb);
        if (sp != std::string::npos) msg.set("arg", rule.command.substr(sp + 1));
    } else if (rule.path == "ctl") {
        msg.set("ev", "ctl").set("line", rule.command);
    } else if (rule.path == "nox/ask") {
        msg.set("ev", "nox").set("kind", "ask").set("text", rule.command);
    } else if (rule.path == "jobs/run") {
        msg.set("ev", "cable_run");
    } else {
        auto key = rule.path.substr(7, rule.path.size() - 11);
        if (!findPanelLocked(key)) {
            ++rule.missingPanel;
            return false;
        }
        msg.set("ev", "panel").set("key", key).set("cmd", rule.command);
    }
    if (cable) msg.set("cable", rule.id);
    ++rule.sent;
    g_d.emit(msg);
    return true;
}

void dispatchRulesLocked() {
    auto read = [](const std::string& path) -> std::string {
        if (path == "app") {
            const auto* w = findWinLocked(g_d.st.focusedWinId);
            return w ? w->app : "";
        }
        return path == "preset" ? g_d.st.preset : std::to_string(g_d.st.workspace);
    };
    for (const auto& event : g_d.pendingEvents) {
        for (auto& rule : g_d.sessionRules) {
            if (rule.paused || !wires::matches(rule, event, read)) continue;
            if (wires::Clock::now() < rule.next) {
                ++rule.throttled;
                continue;
            }
            if (!fireRuleLocked(rule, false)) continue;
            rule.next = wires::Clock::now() + std::chrono::seconds(2);
            g_d.lastRule = rule.id;
            ++g_d.actionsSent;
        }
        for (auto& rule : g_d.cableRules) {
            if (!wires::matches(rule, event, read) || wires::Clock::now() < rule.next) continue;
            if (fireRuleLocked(rule, true)) rule.next = wires::Clock::now() + std::chrono::seconds(2);
        }
    }
    g_d.pendingEvents.clear();
}

// Hand a message to every reader of its port. Returns how many there were.
int deliverLocked(const PlumbMatch& m) {
    if (m.port.empty()) return 0;
    const auto readers = g_d.readers.of(Stream::Port, m.port);
    if (readers.empty()) return 0;
    const std::string msg = packMessage(m, m.port);
    for (const auto& r : readers) r->post(msg);
    g_d.portDelivered[m.port] += 1;
    return static_cast<int>(readers.size());
}

// A relative file name means the sender's folder, as plumb does with wdir.
void resolveInWdir(PlumbRequest& req) {
    if (req.kind != "text" || req.wdir.empty() || req.wdir[0] != '/' || req.target.empty() || req.target[0] == '/' ||
        req.target.find_first_of("\r\n") != std::string::npos || req.target.size() > 4096)
        return;
    std::string clean, path, loc;
    const std::string full = req.wdir + "/" + req.target;
    std::error_code ec;
    if (!fs::exists(full, ec) && !(splitFileLocation(full, path, loc) && fs::is_regular_file(path, ec))) return;
    if (inferKind(full, clean) == "file") {
        req.kind = "file";
        req.target = clean;
    }
}

// STYX's one road: to the readers of the message's port when it has any, else the rule's action (the shell runs
// it on the "plumb" event). Returns false when a rule sends to a port only (-> port:NAME) and nobody reads it.
bool routePlumb(PlumbMatch m, bool logIt) {
    int delivered = 0;
    {
        std::lock_guard<std::mutex> lk(g_d.styxMu);
        delivered = deliverLocked(m);
        if (logIt) {
            std::string what = delivered ? "port:" + m.port : m.matched ? m.action : "unmatched";
            if (!delivered && m.action.rfind("port:", 0) == 0) what += " (no reader)";
            std::string entry = nowStamp() + "\t" + m.kind + "\t" + m.verb + "\t" + what + "\t" + m.target;
            if (!m.extra.empty()) entry += " (" + m.extra + ")";
            g_d.st.plumbLog.push_back(entry);
            while (g_d.st.plumbLog.size() > 64) g_d.st.plumbLog.pop_front();
        }
    }
    auto ev = js::Value::object();
    ev.set("ev", "plumb").set("matched", m.matched || delivered > 0).set("kind", m.kind).set("verb", m.verb)
      .set("target", m.target).set("extra", m.extra);
    if (delivered) {
        // a program took it: the shell has nothing to run ("port:..." is no action of its own)
        ev.set("action", "port:" + m.port).set("port", m.port).set("delivered", (long long)delivered)
          .set("fallback", m.action);
    } else {
        ev.set("action", m.action);
        if (!m.port.empty()) ev.set("port", m.port).set("delivered", 0LL);
    }
    g_d.emit(ev);
    return delivered > 0 || m.action.rfind("port:", 0) != 0;
}

// A selection is one literal object, never a pipeline or a JSON command.
// Keep private note fragments out of the public plumbing log.
PlumbMatch matchSelection(const std::string& text, const std::string& src = "", const std::string& wdir = "") {
    auto req = literalSelection(text);
    if (req.target.empty()) return {};
    req.src = src;
    req.wdir = wdir;
    resolveInWdir(req);
    std::lock_guard<std::mutex> lk(g_d.styxMu);
    return matchPlumb(g_d.st.rules, req);
}

std::string winStateWords(const WindowInfo& w) {
    std::string st;
    if (w.minimized) st += "minimized ";
    if (w.floating) st += "floating ";
    if (w.pinned) st += "pinned ";
    if (st.empty()) return "normal";
    st.pop_back();
    return st;
}

std::string oneLine(std::string s) {
    for (char& c : s) if (c == '\n' || c == '\r') c = ' ';
    return s;
}

// What changed for each window a reader of win/<id>/event waits on, one line a change:
//   focus | blur | title TEXT | app NAME | ws N | geom X Y W H | state WORDS | gone
// After gone the reader gets EOF.
// seam: the windows part; it needs the windows before and after, and the table of readers.
void windowEventsLocked(const std::vector<WindowInfo>& before) {
    for (const auto& r : g_d.readers.of(Stream::Win)) {
        if (r->ended()) continue;
        const WindowInfo* now = findWinLocked(r->key);
        const WindowInfo* was = nullptr;
        for (const auto& w : before)
            if (w.id == r->key) was = &w;
        std::vector<std::string> lines;
        if (!now) {
            lines.push_back("gone");
        } else if (was) {
            if (now->focused != was->focused) lines.push_back(now->focused ? "focus" : "blur");
            if (now->title != was->title) lines.push_back("title " + oneLine(now->title));
            if (now->app != was->app) lines.push_back("app " + oneLine(now->app));
            if (now->ws != was->ws) lines.push_back("ws " + std::to_string(now->ws));
            if (now->geom != was->geom) lines.push_back("geom " + oneLine(now->geom));
            if (winStateWords(*now) != winStateWords(*was)) lines.push_back("state " + winStateWords(*now));
        }
        for (auto& l : lines) r->post(l + "\n");
        if (!now) r->end(false);
    }
}

void applyStateJsonLocked(const js::Value& v) {
    if (!v.isObj()) return;
    if (v.has("preset") && v["preset"].isStr()) g_d.st.preset = v["preset"].str();
    if (v.has("workspace") && v["workspace"].isNum()) g_d.st.workspace = v["workspace"].integer(1);
    if (v["preset"].isStr()) observeLocked("preset", g_d.st.preset);
    if (v["workspace"].isNum()) observeLocked("workspace", std::to_string(g_d.st.workspace));
    if (v.has("desktopMd") && v["desktopMd"].isStr()) g_d.st.desktopMd = ensureNl(v["desktopMd"].str());
    if (v.has("windows") && v["windows"].isArr()) {
        const auto before = std::move(g_d.st.windows);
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
            // a minimised window cannot have the focus: some apps (Electron) leave theirs "activated" when hidden,
            // which made the focus event flip between the window in front and a minimised one
            if (w.focused && w.minimized) w.focused = false;
            if (w.focused && g_d.st.focusedWinId.empty()) g_d.st.focusedWinId = w.id;
            g_d.st.windows.push_back(std::move(w));
            idx++;
        }
        observeLocked("focus", g_d.st.focusedWinId);
        windowEventsLocked(before);
    }
    if (v.has("clip") && v["clip"].isObj()) {
        g_d.st.clipNow = v["clip"]["now"].str();
        g_d.st.clipHistory = ensureNl(v["clip"]["history"].str());
    }
    if (v.has("media") && v["media"].isObj()) {
        g_d.st.mediaNow = ensureNl(v["media"]["now"].str());
    }
    if (v.has("audio") && v["audio"].isObj()) {
        const auto& a = v["audio"];
        if (a["volume"].isNum()) g_d.st.audio.volume = std::clamp(int(a["volume"].integer(0)), 0, 100);
        if (a["muted"].isBool()) {
            g_d.st.audio.muted = a["muted"].truthy();
            observeLocked("audio", g_d.st.audio.muted ? "muted" : "unmuted");
        }
        if (a["micVolume"].isNum()) g_d.st.audio.micVolume = std::clamp(int(a["micVolume"].integer(0)), 0, 100);
        if (a["micMuted"].isBool()) g_d.st.audio.micMuted = a["micMuted"].truthy();
        if (a.has("sinks")) g_d.st.audio.sinks = ensureNl(a["sinks"].str());
        if (a.has("streams")) g_d.st.audio.streams = ensureNl(a["streams"].str());
    }
    if (v.has("timers")) {
        const js::Value& items = v["timers"].isObj() ? v["timers"]["items"] : v["timers"];
        if (items.isArr()) {
            g_d.st.timers.clear();
            std::set<std::string> currentIds;
            bool newlyDone = false;
            int activeCount = 0;
            for (const auto& tv : items.a) {
                if (!tv.isObj()) continue;
                TimerInfo t;
                t.id = tv["id"].isNum() ? std::to_string(tv["id"].integer(0)) : tv["id"].str();
                if (!safeName(t.id) || t.id == "index" || t.id == "new" || t.id == "ctl" || t.id == "stopwatch" || findTimerLocked(t.id))
                    continue;
                t.label = tv["label"].str();
                t.durationMs = tv["durationMs"].integer(0);
                t.endsAtMs = tv["endsAtMs"].integer(0);
                t.leftMs = tv["leftMs"].integer(0);
                t.paused = tv["paused"].truthy();
                t.done = tv["done"].truthy();
                currentIds.insert(t.id);
                if (t.done) {
                    if (g_d.st.seenDoneTimers.insert(t.id).second) newlyDone = true;
                } else {
                    ++activeCount;
                }
                g_d.st.timers.push_back(std::move(t));
            }
            for (auto it = g_d.st.seenDoneTimers.begin(); it != g_d.st.seenDoneTimers.end(); )
                if (!currentIds.count(*it)) it = g_d.st.seenDoneTimers.erase(it);
                else ++it;
            if (newlyDone) observeLocked("timer", "done");
            else observeLocked("timer", activeCount > 0 ? "active" : "idle");
        }
        if (v["timers"].isObj() && v["timers"]["sw"].isObj()) {
            const auto& sw = v["timers"]["sw"];
            g_d.st.stopwatch.running = sw["running"].truthy();
            g_d.st.stopwatch.startedMs = sw["startedMs"].integer(0);
            g_d.st.stopwatch.accumMs = sw["accumMs"].integer(0);
            g_d.st.stopwatch.laps = ensureNl(sw["laps"].str());
        }
    }
    if (v.has("downloads") && v["downloads"].isArr()) {
        g_d.st.downloads.clear();
        for (const auto& dv : v["downloads"].a) {
            if (!dv.isObj()) continue;
            DownloadInfo d;
            d.id = dv["id"].isNum() ? std::to_string(dv["id"].integer(0)) : dv["id"].str();
            if (!safeName(d.id) || d.id == "index" || d.id == "new" || d.id == "ctl" || findDownloadLocked(d.id))
                continue;
            d.status = dv["status"].str();
            d.pct = dv["pct"].str();
            d.speed = dv["speed"].str();
            d.eta = dv["eta"].str();
            d.tool = dv["tool"].str();
            d.mode = dv["mode"].str();
            d.title = dv["title"].str();
            d.url = dv["url"].str();
            d.file = dv["file"].str();
            g_d.st.downloads.push_back(std::move(d));
        }
    }
    if (v.has("alerts") && v["alerts"].isObj()) {
        g_d.st.alertsActive = ensureNl(v["alerts"]["active"].str());
        g_d.st.alertsHistory = ensureNl(v["alerts"]["history"].str());
    }
    if (v.has("sonar") && v["sonar"].isObj()) {
        if (v["sonar"]["notifications"].isBool()) {
            g_d.st.sonarNotifications = v["sonar"]["notifications"].truthy();
            observeLocked("sonar", g_d.st.sonarNotifications ? "on" : "off");
        }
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
            observeLocked("panel", p.open ? "open" : "closed", p.key);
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
        observeLocked("tasks", std::to_string(g_d.st.tasks.size()));   // how many are open: a task added, ticked or dropped
    }
    dispatchRulesLocked();
}

enum class NodeKind { None, Dir, File, Symlink, DropFile };

struct NodeInfo {
    NodeKind kind = NodeKind::None;
    mode_t mode = 0;
    bool writable = false;
    bool stream = false;      // reads wait (events, win/<id>/event, styx/port/<name>): size 0
    std::string content;      // for virtual files
    std::string linkTarget;   // for symlinks
    std::string peerSlug;     // for /peers/<slug>/drop/<name>
    std::string dropName;
    std::string stagedPath;
    off_t dropSize = 0;
};

NodeInfo contentNodeLocked(const std::vector<std::string>& p) {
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
        if (a == "why") return mkFile(g_d.lastWhy, false);
        if (a == "wires") return mkDir();
        if (a == "events" || a == "events.log") {   // the same journal; `events` then waits for more
            if (g_d.eventLog.empty())
                for (const auto& event : g_d.events) g_d.eventLog += event;
            mkFile(g_d.eventLog);
            n.stream = a == "events";
            return n;
        }
        if (a == "styx") return mkDir();
        if (a == "ctl") return mkFile("", true);
        if (a == "desktop.md") return mkFile(g_d.st.desktopMd, false);
        if (a == "preset") return mkFile(ensureNl(g_d.st.preset), true);
        if (a == "workspace") return mkFile(std::to_string(g_d.st.workspace) + "\n", true);
        if (a == "selection") return mkFile("", true);
        if (a == "styx.log") {
            std::string log;
            for (const auto& l : g_d.st.plumbLog) log += l + "\n";
            return mkFile(log, false);
        }
        if (a == "styx.rules") return mkFile(g_d.st.rulesText, true);
        if (a == "win" || a == "clip" || a == "media" || a == "audio" || a == "alerts" || a == "sonar" ||
            a == "peers" || a == "nox" || a == "locket" || a == "strata" || a == "ns" || a == "panels")
            return mkDir();
        if (a == "pins" || a == "tasks" || a == "timers" || a == "downloads") return mkDir(true); // files come and go there: rm, touch
        return n;
    }

    const auto& top = p[0];
    if (top == "styx") {
        const auto ports = knownPorts(g_d.st.rules);
        if (p.size() == 2 && p[1] == "index") {
            std::ostringstream ss;
            std::vector<std::string> names = ports;
            const auto open = g_d.readers.of(Stream::Port);
            for (const auto& r : open)
                if (std::find(names.begin(), names.end(), r->key) == names.end()) names.push_back(r->key);
            for (const auto& name : names) {
                int readers = 0;
                for (const auto& r : open) readers += r->key == name;
                auto it = g_d.portDelivered.find(name);
                ss << name << "\t" << readers << "\t" << (it == g_d.portDelivered.end() ? 0 : it->second) << "\n";
            }
            return mkFile(ss.str());
        }
        if (p.size() == 2 && p[1] == "port") return mkDir();
        if (p.size() == 2 && p[1] == "send") return mkFile("", true);
        if (p.size() == 3 && p[1] == "port" && std::find(ports.begin(), ports.end(), p[2]) != ports.end()) {
            mkFile("");
            n.stream = true;
            return n;
        }
        return n;
    }
    if (top == "wires" && p.size() == 2) {
        if (p[1] == "ctl") return mkFile("", true);
        if (p[1] == "status") {
            auto ids = js::Value::array();
            auto details = js::Value::array();
            for (const auto& rule : g_d.sessionRules) {
                ids.push(rule.id);
                auto item = js::Value::object();
                item.set("id", rule.id).set("paused", rule.paused).set("sent", rule.sent)
                    .set("throttled", rule.throttled).set("missingPanel", rule.missingPanel);
                details.push(item);
            }
            auto status = js::Value::object();
            status.set("active", !g_d.sessionRules.empty()).set("rules", ids).set("details", details)
                  .set("sent", g_d.actionsSent).set("last", g_d.lastRule);
            return mkFile(js::dump(status) + "\n");
        }
        return n;
    }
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
            if (f == "event") {
                mkFile("");
                n.stream = true;
                return n;
            }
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

    if (top == "audio" && p.size() == 2) {
        if (p[1] == "volume") return mkFile(std::to_string(g_d.st.audio.volume) + "\n", true);
        if (p[1] == "mute") return mkFile(g_d.st.audio.muted ? "on\n" : "off\n", true);
        if (p[1] == "mic") return mkFile(std::to_string(g_d.st.audio.micVolume) + "\t" + (g_d.st.audio.micMuted ? "muted\n" : "live\n"), true);
        if (p[1] == "sinks") return mkFile(g_d.st.audio.sinks, false);
        if (p[1] == "streams") return mkFile(g_d.st.audio.streams, false);
        if (p[1] == "ctl") return mkFile("", true);
        return n;
    }

    if (top == "timers" && p.size() == 2) {
        const long long nowMs = nowEpochMs();
        if (p[1] == "index") {
            std::ostringstream ss;
            for (const auto& t : g_d.st.timers) {
                const long long rem = timerRemainingMs(t, nowMs);
                ss << t.id << "\t" << timerStateLabel(t, rem) << "\t" << fmtDurationMs(rem) << "\t"
                   << fmtDurationMs(t.durationMs) << "\t" << cellOrDash(t.label) << "\n";
            }
            return mkFile(ss.str(), false);
        }
        if (p[1] == "stopwatch") {
            const auto& sw = g_d.st.stopwatch;
            const long long elapsed = sw.accumMs + (sw.running && sw.startedMs > 0 ? std::max(0LL, nowMs - sw.startedMs) : 0LL);
            std::string body = std::string(sw.running ? "running\t" : "stopped\t") + fmtDurationMs(elapsed, true) + "\n" + sw.laps;
            return mkFile(body, false);
        }
        if (p[1] == "new" || p[1] == "ctl") return mkFile("", true);
        if (const TimerInfo* t = findTimerLocked(p[1])) {
            const long long rem = timerRemainingMs(*t, nowMs);
            NodeInfo f = mkFile(cellOrDash(t->label) + "\t" + timerStateLabel(*t, rem) + "\t" + fmtDurationMs(rem) + "\t" + fmtDurationMs(t->durationMs) + "\n", false);
            f.mode = S_IFREG | 0644;
            return f;
        }
        return n;
    }

    if (top == "downloads" && p.size() == 2) {
        if (p[1] == "index") {
            std::ostringstream ss;
            for (const auto& d : g_d.st.downloads) {
                ss << d.id << "\t" << cellOrDash(d.status) << "\t" << cellOrDash(d.pct) << "\t"
                   << cellOrDash(d.speed) << "\t" << cellOrDash(d.eta) << "\t" << cellOrDash(d.tool) << "\t"
                   << cellOrDash(d.title) << "\t" << cellOrDash(d.file) << "\n";
            }
            return mkFile(ss.str(), false);
        }
        if (p[1] == "new" || p[1] == "ctl") return mkFile("", true);
        if (const DownloadInfo* d = findDownloadLocked(p[1])) {
            std::ostringstream ss;
            ss << "id\t" << d->id << "\nstatus\t" << cellOrDash(d->status) << "\nmode\t" << cellOrDash(d->mode)
               << "\ntool\t" << cellOrDash(d->tool) << "\npct\t" << cellOrDash(d->pct) << "\nspeed\t" << cellOrDash(d->speed)
               << "\neta\t" << cellOrDash(d->eta) << "\ntitle\t" << cellOrDash(d->title) << "\nurl\t" << cellOrDash(d->url)
               << "\nfile\t" << cellOrDash(d->file) << "\n";
            NodeInfo f = mkFile(ss.str(), false);
            f.mode = S_IFREG | 0644;
            return f;
        }
        return n;
    }

    if (top == "alerts" && p.size() == 2) {
        if (p[1] == "active") return mkFile(g_d.st.alertsActive, false);
        if (p[1] == "history") return mkFile(g_d.st.alertsHistory, false);
        if (p[1] == "ctl") return mkFile("", true);
        return n;
    }

    if (top == "sonar" && p.size() == 2) {
        if (p[1] == "notifications") return mkFile(g_d.st.sonarNotifications ? "on\n" : "off\n");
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
        if (const PinInfo* pin = findPinLocked(p[1])) {
            NodeInfo f = mkFile(ensureNl(pin->name.empty() ? pin->id : pin->name), false);
            f.mode = S_IFREG | 0644; // unlinking via `rm` in an interactive shell must not prompt "write-protected"
            return f;
        }
        return n;
    }

    if (top == "tasks" && p.size() == 2) {
        if (p[1] == "index") {
            std::ostringstream ss;
            for (const auto& t : g_d.st.tasks)
                ss << t.file << "\t" << (t.habit ? "habit" : "task") << "\t" << (t.day.empty() ? "-" : t.day) << "\t" << (t.at.empty() ? "-" : t.at) << "\t" << t.text << "\n";
            return mkFile(ss.str(), false);
        }
        if (p[1] == "new" || p[1] == "ctl") return mkFile("", true);
        if (const TaskInfo* t = findTaskLocked(p[1])) {
            NodeInfo f = mkFile(ensureNl(t->text + (t->at.empty() ? "" : " " + t->at)), false);
            f.mode = S_IFREG | 0644; // unlinking via `rm` in an interactive shell must not prompt "write-protected"
            return f;
        }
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

// A path's node: its row in the table of nodes (nodes.hpp) says whether it exists, its kind and whether it takes a
// write; contentNodeLocked says whether the state has it now (a window, a task) and what it holds.
NodeInfo resolveNodeLocked(const std::vector<std::string>& p) {
    const nodes::Node* row = nodes::find(p);
    if (!row) return {};
    NodeInfo n = contentNodeLocked(p);
    if (n.kind == NodeKind::None || n.kind == NodeKind::DropFile) return n;
    switch (row->kind) {
    case nodes::Kind::Dir: n.kind = NodeKind::Dir; n.mode = S_IFDIR | (row->write ? 0755 : 0555); break;
    case nodes::Kind::Link: n.kind = NodeKind::Symlink; n.mode = S_IFLNK | 0777; break;
    case nodes::Kind::File:
    case nodes::Kind::Stream:
        n.kind = NodeKind::File;
        n.mode = S_IFREG | (row->write ? 0644 : 0444);
        n.stream = row->kind == nodes::Kind::Stream;
        break;
    }
    // a '*' file in a folder that takes files (a timer, a download, a pin, a task) is removed or made, never written
    const std::string path = row->path;
    n.writable = row->write && !(row->kind == nodes::Kind::File && path.size() > 2 && path.compare(path.size() - 2, 2, "/*") == 0);
    return n;
}

// The names a folder's '*' stands for, from the state (nullopt: the folder has no such source).
std::optional<std::vector<std::string>> starNamesLocked(const std::vector<std::string>& dir) {
    std::vector<std::string> out;
    const std::string where = dir.empty() ? "" : dir[0];
    if (dir.size() == 1) {
        if (where == "win") for (const auto& w : g_d.st.windows) out.push_back(w.id);
        else if (where == "timers") for (const auto& t : g_d.st.timers) out.push_back(t.id);
        else if (where == "downloads") for (const auto& d : g_d.st.downloads) out.push_back(d.id);
        else if (where == "peers") for (const auto& peer : g_d.st.peers) out.push_back(peer.slug);
        else if (where == "panels") for (const auto& panel : g_d.st.panels) out.push_back(panel.key);
        else if (where == "pins") for (const auto& pin : g_d.st.pins) out.push_back(pin.id);
        else if (where == "tasks") for (const auto& t : g_d.st.tasks) out.push_back(t.file);
        else if (where == "ns") for (const auto& prof : builtinNamespaces()) out.push_back(prof.name);
        else return std::nullopt;
        return out;
    }
    if (dir.size() == 2 && where == "styx" && dir[1] == "port") return knownPorts(g_d.st.rules);
    if (dir.size() == 3 && where == "peers" && dir[2] == "drop") {
        const PeerInfo* peer = findPeerLocked(dir[1]);
        if (!peer) return out;
        std::error_code ec;
        const std::string path = g_d.dropDir + "/" + peer->slug;
        if (fs::is_directory(path, ec))
            for (const auto& e : fs::directory_iterator(path, ec))
                if (e.is_regular_file(ec)) out.push_back(e.path().filename().string());
        return out;
    }
    return std::nullopt;
}

// What a control file accepts: its form (nodes.hpp's formProblem, which 9P asks too) and, for tasks/ctl, whether the
// task is open. Checked in flush so that close(2) can say EINVAL; handleVirtualWrite applies it afterwards, in release.
std::string writeProblem(const std::string& path, const std::string& data) {
    if (auto form = nodes::formProblem(path, data); !form.empty()) return form;
    const auto p = splitPath(path.c_str());
    const std::string t = pTrim(data);
    auto lines = [&](const std::function<std::string(const std::string&)>& one) -> std::string {
        std::istringstream in(t);
        std::string line;
        while (std::getline(in, line))
            if (line = pTrim(line); !line.empty())
                if (auto e = one(line); !e.empty()) return e;
        return "";
    };
    auto split1 = [](const std::string& line, std::string& verb, std::string& rest) {
        const size_t sp = line.find_first_of(" \t");
        verb = pLower(sp == std::string::npos ? line : line.substr(0, sp));
        rest = sp == std::string::npos ? "" : pTrim(line.substr(sp + 1));
    };
    if (p.size() == 2 && p[0] == "tasks" && p[1] == "ctl")
        return lines([&](const std::string& l) -> std::string {
            std::string verb, file;
            split1(l, verb, file);
            if (verb != "done" && verb != "drop") return "expected done FILE or drop FILE";
            std::lock_guard<std::mutex> lk(g_d.mu);
            const TaskInfo* task = findTaskLocked(file);
            if (!task) return "no open task " + file + " (see tasks/index)";
            if (verb == "drop" && task->habit) return "a habit is not dropped from here: tick it or leave it";
            return "";
        });
    return "";
}

void handleVirtualWrite(const std::string& path, const std::string& data, const OpenHandle* from = nullptr) {
    auto p = splitPath(path.c_str());
    if (p.empty()) return;

    std::string trimmed = pTrim(data);

    if (p.size() == 2 && p[0] == "styx" && p[1] == "send" && !trimmed.empty()) {
        std::istringstream in(trimmed);
        std::string line;
        while (std::getline(in, line)) {
            line = pTrim(line);
            if (line.empty()) continue;
            auto reqs = parsePlumbInput(line);
            for (auto& req : reqs) {
                if (from && req.src.empty()) req.src = from->src;
                if (from && req.wdir.empty()) req.wdir = from->wdir;
                resolveInWdir(req);
                PlumbMatch m;
                {
                    std::lock_guard<std::mutex> lk(g_d.styxMu);
                    m = matchPlumb(g_d.st.rules, req);
                }
                routePlumb(m, true);
            }
        }
        return;
    }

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
        if (p[0] == "styx.rules") {
            auto parsed = rulesInForce(data);
            std::string rpath;
            {
                std::lock_guard<std::mutex> lk(g_d.styxMu);
                g_d.st.rulesText = data;
                g_d.st.rules = std::move(parsed);
                rpath = g_d.st.rulesPath;
            }
            if (!rpath.empty()) writeTextFile(rpath, data);
            long long count = 0;
            {
                std::lock_guard<std::mutex> lk(g_d.styxMu);
                count = (long long)g_d.st.rules.size();
            }
            g_d.emit(js::Value::object().set("ev", "plumb_rules_reloaded").set("count", count));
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
    if (p.size() == 2 && p[0] == "audio" && !trimmed.empty()) {
        auto applyVolLocked = [](const std::string& spec) -> bool {
            if (spec.empty()) return false;
            char* end = nullptr;
            long v = std::strtol(spec.c_str(), &end, 10);
            if (!end || (*end != '\0' && *end != '%')) return false;
            if (spec[0] == '+' || spec[0] == '-') g_d.st.audio.volume = std::clamp(g_d.st.audio.volume + int(v), 0, 100);
            else g_d.st.audio.volume = std::clamp(int(v), 0, 100);
            g_d.st.audio.muted = false;
            return true;
        };
        if (p[1] == "volume") {
            bool ok = false;
            {
                std::lock_guard<std::mutex> lk(g_d.mu);
                ok = applyVolLocked(trimmed);
            }
            if (ok) g_d.emit(js::Value::object().set("ev", "audio").set("cmd", "volume").set("arg", trimmed));
            return;
        }
        if (p[1] == "mute") {
            std::string lw = pLower(trimmed);
            std::string verb = (lw == "on" || lw == "1" || lw == "true" || lw == "mute") ? "mute"
                             : (lw == "off" || lw == "0" || lw == "false" || lw == "unmute") ? "unmute"
                             : lw == "toggle" ? "toggle" : "";
            if (!verb.empty()) {
                {
                    std::lock_guard<std::mutex> lk(g_d.mu);
                    g_d.st.audio.muted = verb == "mute" ? true : verb == "unmute" ? false : !g_d.st.audio.muted;
                }
                g_d.emit(js::Value::object().set("ev", "audio").set("cmd", verb));
            }
            return;
        }
        if (p[1] == "mic") {
            std::string lw = pLower(trimmed);
            {
                std::lock_guard<std::mutex> lk(g_d.mu);
                if (lw == "mute" || lw == "on") g_d.st.audio.micMuted = true;
                else if (lw == "unmute" || lw == "off" || lw == "live") g_d.st.audio.micMuted = false;
                else if (lw == "toggle") g_d.st.audio.micMuted = !g_d.st.audio.micMuted;
                else {
                    char* end = nullptr;
                    long v = std::strtol(trimmed.c_str(), &end, 10);
                    if (end && (*end == '\0' || *end == '%'))
                        g_d.st.audio.micVolume = std::clamp(int(v), 0, 100);
                    else return;
                }
            }
            g_d.emit(js::Value::object().set("ev", "audio").set("cmd", "mic").set("arg", trimmed));
            return;
        }
        if (p[1] == "ctl") {
            std::istringstream in(trimmed);
            std::string line;
            while (std::getline(in, line)) {
                line = pTrim(line);
                if (line.empty()) continue;
                size_t sp = line.find_first_of(" \t");
                std::string verb = pLower(sp == std::string::npos ? line : line.substr(0, sp));
                std::string rest = sp == std::string::npos ? "" : pTrim(line.substr(sp + 1));
                if (verb == "mute" || verb == "unmute" || verb == "toggle") {
                    {
                        std::lock_guard<std::mutex> lk(g_d.mu);
                        g_d.st.audio.muted = verb == "mute" ? true : verb == "unmute" ? false : !g_d.st.audio.muted;
                    }
                    g_d.emit(js::Value::object().set("ev", "audio").set("cmd", verb));
                } else if ((verb == "volume" || verb == "vol") && !rest.empty()) {
                    bool ok = false;
                    {
                        std::lock_guard<std::mutex> lk(g_d.mu);
                        ok = applyVolLocked(rest);
                    }
                    if (ok) g_d.emit(js::Value::object().set("ev", "audio").set("cmd", "volume").set("arg", rest));
                } else if ((verb == "mic" || verb == "sink" || verb == "stream") && !rest.empty()) {
                    g_d.emit(js::Value::object().set("ev", "audio").set("cmd", verb).set("arg", rest));
                }
            }
        }
        return;
    }
    if (p.size() == 2 && p[0] == "timers" && !trimmed.empty()) {
        if (p[1] == "new") {
            std::istringstream in(trimmed);
            std::string line;
            while (std::getline(in, line)) {
                line = pTrim(line);
                if (line.empty()) continue;
                size_t sp = line.find_first_of(" \t");
                std::string dur = sp == std::string::npos ? line : line.substr(0, sp);
                std::string label = sp == std::string::npos ? "" : pTrim(line.substr(sp + 1));
                g_d.emit(js::Value::object().set("ev", "timer").set("cmd", "add").set("duration", dur).set("label", label));
            }
            return;
        }
        if (p[1] == "ctl") {
            std::istringstream in(trimmed);
            std::string line;
            while (std::getline(in, line)) {
                line = pTrim(line);
                if (line.empty()) continue;
                std::istringstream words(line);
                std::string verb;
                words >> verb;
                verb = pLower(verb);
                std::string rest;
                std::getline(words, rest);
                rest = pTrim(rest);
                if (verb == "add" && !rest.empty()) {
                    size_t sp = rest.find_first_of(" \t");
                    std::string dur = sp == std::string::npos ? rest : rest.substr(0, sp);
                    std::string label = sp == std::string::npos ? "" : pTrim(rest.substr(sp + 1));
                    g_d.emit(js::Value::object().set("ev", "timer").set("cmd", "add").set("duration", dur).set("label", label));
                } else if ((verb == "pause" || verb == "resume" || verb == "toggle" || verb == "restart" || verb == "rm") && !rest.empty()) {
                    g_d.emit(js::Value::object().set("ev", "timer").set("cmd", verb).set("id", rest));
                } else if (verb == "plus" && !rest.empty()) {
                    size_t sp = rest.find_first_of(" \t");
                    if (sp != std::string::npos) {
                        std::string id = rest.substr(0, sp), dur = pTrim(rest.substr(sp + 1));
                        if (!id.empty() && !dur.empty())
                            g_d.emit(js::Value::object().set("ev", "timer").set("cmd", "plus").set("id", id).set("duration", dur));
                    }
                } else if (verb == "clear") {
                    g_d.emit(js::Value::object().set("ev", "timer").set("cmd", "clear"));
                } else if (verb == "sw" && !rest.empty()) {
                    std::string op = pLower(rest);
                    if (op == "toggle" || op == "lap" || op == "reset")
                        g_d.emit(js::Value::object().set("ev", "timer").set("cmd", "sw").set("op", op));
                }
            }
            return;
        }
    }
    if (p.size() == 2 && p[0] == "downloads" && !trimmed.empty()) {
        auto emitAddDownload = [](const std::string& spec) {
            std::istringstream words(spec);
            std::vector<std::string> tok;
            std::string w;
            while (words >> w) tok.push_back(w);
            if (tok.empty()) return;
            std::string mode = "auto", from, to, url;
            size_t idx = 0;
            std::string m0 = pLower(tok[0]);
            if (tok.size() >= 2 && (m0 == "auto" || m0 == "video" || m0 == "audio" || m0 == "file")) {
                mode = m0;
                idx = 1;
            }
            if (idx + 1 < tok.size() && tok[idx].find("://") == std::string::npos && tok[idx].rfind("magnet:", 0) != 0) {
                size_t dash = tok[idx].find('-');
                if (dash != std::string::npos) {
                    from = tok[idx].substr(0, dash);
                    to = tok[idx].substr(dash + 1);
                    idx++;
                }
            }
            if (idx >= tok.size()) return;
            url = tok[idx];
            if (url.find("://") == std::string::npos && url.rfind("magnet:", 0) != 0) return;
            js::Value ev = js::Value::object().set("ev", "download").set("cmd", "add").set("url", url).set("mode", mode);
            if (!from.empty() || !to.empty()) ev.set("from", from).set("to", to);
            g_d.emit(ev);
        };
        if (p[1] == "new") {
            std::istringstream in(trimmed);
            std::string line;
            while (std::getline(in, line)) {
                line = pTrim(line);
                if (!line.empty()) emitAddDownload(line);
            }
            return;
        }
        if (p[1] == "ctl") {
            std::istringstream in(trimmed);
            std::string line;
            while (std::getline(in, line)) {
                line = pTrim(line);
                if (line.empty()) continue;
                size_t sp = line.find_first_of(" \t");
                std::string verb = pLower(sp == std::string::npos ? line : line.substr(0, sp));
                std::string rest = sp == std::string::npos ? "" : pTrim(line.substr(sp + 1));
                if (verb == "add" && !rest.empty()) emitAddDownload(rest);
                else if ((verb == "cancel" || verb == "retry" || verb == "rm") && !rest.empty())
                    g_d.emit(js::Value::object().set("ev", "download").set("cmd", verb).set("id", rest));
                else if (verb == "clear")
                    g_d.emit(js::Value::object().set("ev", "download").set("cmd", "clear"));
            }
            return;
        }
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
    if (p.size() == 2 && p[0] == "tasks" && p[1] == "ctl" && !trimmed.empty()) {
        std::istringstream in(trimmed);
        std::string line;
        while (std::getline(in, line)) {
            std::istringstream words(pTrim(line));
            std::string verb, file, id;
            words >> verb >> file;
            {
                std::lock_guard<std::mutex> lk(g_d.mu);
                const TaskInfo* task = findTaskLocked(file);
                if (!task) continue;
                id = task->id;
                auto& tasks = g_d.st.tasks;
                for (size_t i = 0; i < tasks.size(); i++)
                    if (tasks[i].file == file) { tasks.erase(tasks.begin() + static_cast<long>(i)); break; }
            }
            // done ticks it, as rm does; drop takes it off the list without a tick
            g_d.emit(js::Value::object().set("ev", "task").set("cmd", pLower(verb) == "drop" ? "drop" : "done").set("id", id));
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

// Writes that answer (ROADMAP 8.2). APPLY runs with the events it sends marked as asks; then the shell's answers are
// waited for, at most 2 s in all: a refusal is EINVAL (its reason in `why` and on the daemon's stderr), silence EIO.
// A shell that never said it answers (an older one, or a test) is not waited for.
void refuse(const std::string& path, const std::string& why) {
    {
        std::lock_guard<std::mutex> lk(g_d.mu);
        g_d.lastWhy = (path.empty() ? "" : path + ": ") + why + "\n";
    }
    std::fprintf(stderr, "zoriafs: %s%s\n", path.empty() ? "" : (path + ": ").c_str(), why.c_str());
}

int applyAndAsk(const std::function<int()>& apply, const std::string& path = "") {
    std::vector<long long> asks;
    tlAsks = &asks;
    const int local = apply();
    tlAsks = nullptr;
    if (local != 0 || asks.empty()) return local;
    std::unique_lock<std::mutex> lk(g_d.askMu);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    auto all = [&] {
        if (g_d.stopping) return true;
        for (auto id : asks) if (!g_d.answers.count(id)) return false;
        return true;
    };
    const bool heard = g_d.askCv.wait_until(lk, deadline, all) && !g_d.stopping;
    std::string why;
    bool refused = false;
    for (auto id : asks) {
        auto it = g_d.answers.find(id);
        if (it == g_d.answers.end()) continue;
        if (!it->second.first) { refused = true; if (why.empty()) why = it->second.second; }
        g_d.answers.erase(it);
    }
    lk.unlock();
    if (refused) { refuse(path, why.empty() ? "refused by the shell" : why); return -EINVAL; }
    if (!heard) { refuse(path, "the shell did not answer in 2 s"); return -EIO; }
    return 0;
}

// ------------------------------------------------------------------ FUSE3 callbacks

int z_getattr(const char* path, struct stat* st, struct fuse_file_info*) {
    std::memset(st, 0, sizeof(*st));
    auto parts = splitPath(path);
    PartLock lk(parts);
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
        st->st_size = n.stream ? 0 : static_cast<off_t>(n.content.size());
    }
    return 0;
}

int z_readlink(const char* path, char* buf, size_t size) {
    auto parts = splitPath(path);
    PartLock lk(parts);
    NodeInfo n = resolveNodeLocked(parts);
    if (n.kind != NodeKind::Symlink) return -EINVAL;
    if (size == 0) return -EINVAL;
    size_t len = std::min(size - 1, n.linkTarget.size());
    std::memcpy(buf, n.linkTarget.data(), len);
    buf[len] = '\0';
    return 0;
}

int z_readdir(const char* path, void* buf, fuse_fill_dir_t filler, off_t, struct fuse_file_info*, enum fuse_readdir_flags) {
    auto parts = splitPath(path);
    PartLock lk(parts);
    NodeInfo n = resolveNodeLocked(parts);
    if (n.kind != NodeKind::Dir) return -ENOTDIR;
    auto add = [&](const std::string& name) {
        filler(buf, name.c_str(), nullptr, 0, static_cast<enum fuse_fill_dir_flags>(0));
    };
    add(".");
    add("..");
    // the folder's children in the table: a fixed name when the state has it now (win/current only with a focused
    // window), '*' as the names the state gives
    for (const auto& name : nodes::children(*nodes::find(parts))) {
        if (name == "*") {
            if (auto names = starNamesLocked(parts))
                for (const auto& each : *names) add(each);
            continue;
        }
        auto child = parts;
        child.push_back(name);
        if (resolveNodeLocked(child).kind != NodeKind::None) add(name);
    }
    return 0;
}

// Who writes to styx/send or selection, for a message's src and wdir: the program's name and its folder.
void noteWriter(OpenHandle* h) {
    const auto parts = splitPath(h->path.c_str());
    if (!g_d.inFuse || (parts != std::vector<std::string>{"styx", "send"} && parts != std::vector<std::string>{"selection"})) return;
    const pid_t pid = fuse_get_context()->pid;
    if (pid <= 0) return;
    h->src = pTrim(readTextFile("/proc/" + std::to_string(pid) + "/comm"));
    char buf[4096];
    ssize_t len = readlink(("/proc/" + std::to_string(pid) + "/cwd").c_str(), buf, sizeof buf - 1);
    if (len > 0) h->wdir.assign(buf, static_cast<size_t>(len));
}

// The loop's threads at most: Readers::kMax may wait at once and the rest serve everybody else.
constexpr int kLoopThreads = 128;

int z_open(const char* path, struct fuse_file_info* fi) {
    auto parts = splitPath(path);
    PartLock lk(parts);
    NodeInfo n = resolveNodeLocked(parts);
    if (n.kind == NodeKind::None) return -ENOENT;
    if (n.kind == NodeKind::Dir) return -EISDIR;

    int acc = fi->flags & O_ACCMODE;
    bool wantsWrite = (acc == O_WRONLY || acc == O_RDWR);
    if (wantsWrite && !n.writable) return -EACCES;

    if (n.stream) {
        auto r = std::make_shared<Reader>();
        if (parts[0] == "events") {
            r->kind = Stream::Events;
            // what the journal holds, then what comes: taken with the journal's lock held, so nothing falls between
            r->queue.assign(g_d.events.begin(), g_d.events.end());
        } else if (parts[0] == "win") {
            r->kind = Stream::Win;
            r->key = parts[1];
        } else {
            r->kind = Stream::Port;
            r->key = parts[2];
            r->cap = 256;
        }
        if (g_d.stopping || !g_d.readers.add(r)) return -EMFILE;
        auto* h = new OpenHandle();
        h->path = path;
        h->nonblock = fi->flags & O_NONBLOCK;
        h->reader = std::move(r);
        fi->direct_io = 1;
        fi->nonseekable = 1;
        fi->fh = reinterpret_cast<uint64_t>(h);
        return 0;
    }

    auto* h = new OpenHandle();
    h->path = path;
    h->isWrite = wantsWrite;
    if (wantsWrite) noteWriter(h);
    h->clearClip = wantsWrite && (fi->flags & O_TRUNC) && h->path == "/clip/now";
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
    PartLock lk(parts);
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
    // Opening an existing writable virtual file with O_CREAT (e.g. `echo x > /zoria/preset`)
    NodeInfo n = resolveNodeLocked(parts);
    if (n.kind == NodeKind::File && n.writable) {
        auto* h = new OpenHandle();
        h->path = path;
        h->isWrite = true;
        noteWriter(h);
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
            if (size == 0) {
                h->writeBuf.clear();
                h->clearClip = h->path == "/clip/now";
            }
            return 0;
        }
    }
    auto parts = splitPath(path);
    PartLock lk(parts);
    NodeInfo n = resolveNodeLocked(parts);
    if (n.kind == NodeKind::None) return -ENOENT;
    if (!n.writable) return -EACCES;
    if (n.kind == NodeKind::DropFile) return ::truncate(n.stagedPath.c_str(), size) == 0 ? 0 : -errno;
    return 0;
}

// A reader that got a signal (Ctrl+C, kill) while it waits. libfuse marks the request interrupted when the kernel
// says so; the reader's pending signals are looked at too, as that word can come late.
bool readerSignalled(pid_t tid) {
    if (tid <= 0) return false;
    FILE* f = std::fopen(("/proc/" + std::to_string(tid) + "/status").c_str(), "r");
    if (!f) return true;   // gone
    char line[256];
    bool pending = false;
    while (std::fgets(line, sizeof line, f))
        if (!std::strncmp(line, "SigPnd:", 7) || !std::strncmp(line, "ShdPnd:", 7))
            pending |= std::strtoull(line + 7, nullptr, 16) != 0;
    std::fclose(f);
    return pending;
}

// A read of a file that waits: what is there, else wait until something comes, the window goes, the daemon ends
// (EOF) or the reader is interrupted (EINTR). Lines come whole when they fit; a port gives one message a read.
int streamRead(OpenHandle* h, char* buf, size_t size) {
    const pid_t pid = g_d.inFuse ? fuse_get_context()->pid : 0;
    Reader& r = *h->reader;
    std::unique_lock<std::mutex> lk(r.mu);     // the reader's own lock: the state's is never held while it waits
    for (;;) {
        if (!r.queue.empty()) {
            std::string out;
            if (r.kind == Stream::Port) {
                auto& msg = r.queue.front();
                out = msg.substr(0, size);
                if (out.size() == msg.size()) r.queue.pop_front();
                else msg.erase(0, out.size());
            } else {
                while (!r.queue.empty() && out.size() + r.queue.front().size() <= size) {
                    out += r.queue.front();
                    r.queue.pop_front();
                }
                if (out.empty()) {
                    out = r.queue.front().substr(0, size);
                    r.queue.front().erase(0, size);
                }
            }
            std::memcpy(buf, out.data(), out.size());
            return static_cast<int>(out.size());
        }
        if (r.gone || r.stop || g_d.stopping) return 0;
        if (h->nonblock) return -EAGAIN;
        r.cv.wait_for(lk, std::chrono::milliseconds(200));
        if (!r.queue.empty()) continue;
        if (g_d.inFuse && (fuse_interrupted() || readerSignalled(pid))) return -EINTR;
    }
}

int z_read(const char*, char* buf, size_t size, off_t offset, struct fuse_file_info* fi) {
    if (!fi || !fi->fh) return -EBADF;
    auto* h = reinterpret_cast<OpenHandle*>(fi->fh);
    if (h->reader) return streamRead(h, buf, size);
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
    if (h->path == "/selection" && (end > 16384 || h->controlFlushed)) return -EFBIG;
    if (h->path == "/wires/ctl" && (end > 65536 || h->controlFlushed)) return -EFBIG;
    if (end > 4 * 1024 * 1024) return -EFBIG; // cap virtual control writes at 4 MB
    if (h->writeBuf.size() < end) h->writeBuf.resize(end);
    std::memcpy(&h->writeBuf[static_cast<size_t>(offset)], buf, size);
    // a whole line in one write (echo, printf) is checked here too: shells ignore what close(2) says, not write(2)
    if (offset == 0 && size > 0 && buf[size - 1] == '\n' && h->path != "/selection" && h->path != "/wires/ctl")
        if (const auto problem = writeProblem(h->path, h->writeBuf); !problem.empty()) {
            h->rejected = true;
            refuse(h->path.substr(1), problem);
            return -EINVAL;
        }
    return static_cast<int>(size);
}

// flush reports errors to close(2), unlike release. Validate before replacing
// the active rules and apply a duplicated descriptor's buffer at most once.
int z_flush(const char*, struct fuse_file_info* fi) {
    if (!fi || !fi->fh) return 0;
    auto* h = reinterpret_cast<OpenHandle*>(fi->fh);
    if (!h->isWrite || h->controlFlushed || h->writeBuf.empty()) return 0;
    if (h->path == "/selection") {
        h->controlFlushed = true;
        const auto match = matchSelection(h->writeBuf, h->src, h->wdir);
        if (!match.matched) return -EINVAL;
        return routePlumb(match, false) ? 0 : -EPIPE;   // EPIPE: the rule sends to a port nobody reads
    }
    if (h->path != "/wires/ctl") {
        if (h->isDrop || h->rejected) return h->rejected ? -EINVAL : 0;   // write() already said why
        if (const auto problem = writeProblem(h->path, h->writeBuf); !problem.empty()) {
            h->rejected = true;
            refuse(h->path.substr(1), problem);
            return -EINVAL;
        }
        if (h->path == "/styx.rules" || h->path == "/plumb.rules") {     // in force when close(2) returns: release comes later, and a
            if (h->appliedSize != h->writeBuf.size()) {                  // text sent in between met the old rules. A shared descriptor
                h->appliedSize = h->writeBuf.size();                     // is flushed by each of its owners: only what grew counts again
                handleVirtualWrite("/styx.rules", h->writeBuf, h);
            }
            return 0;
        }
        if (!g_d.answering) return 0;           // release applies it, as before
        h->applied = true;
        return applyAndAsk([h] { handleVirtualWrite(h->path, h->writeBuf, h); return 0; }, h->path.substr(1));
    }
    h->controlFlushed = true;
    const auto command = pTrim(h->writeBuf);
    const bool pause = command.rfind("pause ", 0) == 0;
    if (pause || command.rfind("resume ", 0) == 0) {
        const auto id = command.substr(pause ? 6 : 7);
        if (!ninep::identifier(id)) return -EINVAL;
        std::lock_guard<std::mutex> lk(g_d.mu);
        for (auto& rule : g_d.sessionRules) {
            if (rule.id != id) continue;
            rule.paused = pause;
            return 0;
        }
        return -ENOENT;
    }
    std::vector<wires::Rule> rules;
    try {
        if (command != "stop") rules = wires::parse(h->writeBuf);
    } catch (const ninep::Error&) { return -EINVAL; }
    std::lock_guard<std::mutex> lk(g_d.mu);
    g_d.sessionRules = std::move(rules);
    g_d.actionsSent = 0;
    g_d.lastRule.clear();
    return 0;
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
    } else if (h->isWrite && !h->rejected && !h->applied && (!h->appliedSize || h->appliedSize != h->writeBuf.size()) && h->path != "/wires/ctl" && h->path != "/selection" &&
               (h->clearClip || !h->writeBuf.empty()) && writeProblem(h->path, h->writeBuf).empty()) {
        handleVirtualWrite(h->path, h->writeBuf, h);
    }
    if (h->reader) g_d.readers.remove(h->reader.get());
    delete h;
    return 0;
}

int unlinkNow(const char* path) {
    auto parts = splitPath(path);
    PartLock lk(parts);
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
    if (parts.size() == 2 && parts[0] == "timers" && n.kind == NodeKind::File && parts[1] != "index" && parts[1] != "stopwatch") {
        if (findTimerLocked(parts[1])) {
            std::string id = parts[1];
            auto& timers = g_d.st.timers;
            for (size_t i = 0; i < timers.size(); i++)
                if (timers[i].id == id) { timers.erase(timers.begin() + static_cast<long>(i)); break; }
            g_d.emit(js::Value::object().set("ev", "timer").set("cmd", "rm").set("id", id));
            return 0;
        }
    }
    if (parts.size() == 2 && parts[0] == "downloads" && n.kind == NodeKind::File && parts[1] != "index") {
        if (findDownloadLocked(parts[1])) {
            std::string id = parts[1];
            auto& dl = g_d.st.downloads;
            for (size_t i = 0; i < dl.size(); i++)
                if (dl[i].id == id) { dl.erase(dl.begin() + static_cast<long>(i)); break; }
            g_d.emit(js::Value::object().set("ev", "download").set("cmd", "rm").set("id", id));
            return 0;
        }
    }
    return n.kind == NodeKind::None ? -ENOENT : -EACCES;
}

int z_unlink(const char* path) { return applyAndAsk([path] { return unlinkNow(path); }); }

int z_utimens(const char*, const struct timespec[2], struct fuse_file_info*) {
    return 0;
}

void* z_init(struct fuse_conn_info*, struct fuse_config* cfg) {
    cfg->kernel_cache = 0;
    cfg->entry_timeout = 0;
    cfg->attr_timeout = 0;
    cfg->negative_timeout = 0;
    g_d.inFuse = true;
    g_d.emit(js::Value::object().set("ev", "ready").set("mount", g_d.mountDir));
    return nullptr;
}

// The loop's threads wait in reads of /dev/fuse, and its first thread on a semaphore; fuse_exit only leaves a note.
// Asked to end (quit, the shell's end of input, SIGINT or SIGTERM), wake the waiting reads (EOF), leave the note, and
// knock on the first thread with a signal that does nothing until it has seen the note: it then cancels the idle
// threads and joins the busy ones, which a woken read no longer keeps.
pthread_t g_loopThread;
std::atomic<bool> g_loopDone{false};
void onWake(int) {}
void endLoop() {
    g_d.stopping = true;
    g_d.readers.stopAll();
    g_d.askCv.notify_all();                    // a write waiting for the shell's answer ends too
    if (g_d.fuseHandle) fuse_exit(g_d.fuseHandle);
    for (int i = 0; i < 250 && !g_loopDone; i++) {
        pthread_kill(g_loopThread, SIGUSR1);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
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
            fprintf(stderr, "zoriafs serve: unknown option '%s'\n", a.c_str());
            return 2;
        }
    }

    g_d.uid = getuid();
    g_d.gid = getgid();
    g_d.startedAt = std::time(nullptr);
    g_d.st.rulesPath = rulesPath;
    std::string userRules = readTextFile(rulesPath);
    g_d.st.rulesText = userRules.empty() ? defaultPlumbRulesText() : userRules;
    g_d.st.rules = rulesInForce(userRules);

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
    ops.flush = z_flush;
    ops.release = z_release;
    ops.unlink = z_unlink;
    ops.utimens = z_utimens;

    std::vector<std::string> fargs = {"zoriafs", "-o", "fsname=zoriafs,subtype=plan9,default_permissions"};
    std::vector<char*> fargv;
    for (auto& s : fargs) fargv.push_back(const_cast<char*>(s.c_str()));
    struct fuse_args fa = FUSE_ARGS_INIT(static_cast<int>(fargv.size()), fargv.data());

    struct fuse* f = fuse_new(&fa, &ops, sizeof(ops), nullptr);
    fuse_opt_free_args(&fa);
    if (!f) {
        fprintf(stderr, "zoriafs: fuse_new failed\n");
        return 1;
    }
    if (fuse_mount(f, g_d.mountDir.c_str()) != 0) {
        fprintf(stderr, "zoriafs: fuse_mount(%s) failed\n", g_d.mountDir.c_str());
        fuse_destroy(f);
        return 1;
    }
    fs::create_directories(g_d.dropDir, ec);     // only once mounted: a mount that fails leaves nothing behind
    chmod(g_d.dropDir.c_str(), 0700);
    // ZORIA was ZAIAC until 2026-12-16: $XDG_RUNTIME_DIR/zaiac leads here for scripts that still name it. Only an
    // absent name or an empty, unmounted folder (left by an older session) becomes the link.
    if (g_d.mountDir == defaultMountDir()) {
        const std::string old = fs::path(g_d.mountDir).parent_path().string() + "/zaiac";
        struct stat ost {};
        if (lstat(old.c_str(), &ost) != 0 || (S_ISDIR(ost.st_mode) && rmdir(old.c_str()) == 0))
            (void)symlink("zoria", old.c_str());
    }

    g_d.fuseHandle = f;
    g_loopThread = pthread_self();
    struct sigaction wake {};
    wake.sa_handler = onWake;                                        // no SA_RESTART: the wait is to come back
    sigemptyset(&wake.sa_mask);
    sigaction(SIGUSR1, &wake, nullptr);
    // SIGINT and SIGTERM go to one thread of their own (every thread made from here on inherits the mask), which
    // ends the loop as quit does: a signal handler may not wake readers or unmount.
    sigset_t ends;
    sigemptyset(&ends);
    sigaddset(&ends, SIGINT);
    sigaddset(&ends, SIGTERM);
    pthread_sigmask(SIG_BLOCK, &ends, nullptr);
    std::thread([ends]() {
        int sig = 0;
        if (sigwait(&ends, &sig) == 0 && !g_d.stopping) endLoop();
    }).detach();

    g_d.startWriter();

    // Stdin reader thread: receives live JSON-line snapshots from ZoriaFs.qml or tests.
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
                // Changes, not snapshots (ROADMAP 8.4): a counted message that skips a count means one was lost,
                // so the shell is asked for a whole one ("resync"). A whole one ("full") starts the count again.
                bool missed = false;
                long long had = 0, seq = 0;
                {
                    std::lock_guard<std::mutex> lk(g_d.mu);
                    if (v["seq"].isNum()) {
                        seq = (long long)v["seq"].n;
                        had = g_d.stateSeq;
                        const bool full = v["full"].isBool() && v["full"].b;
                        missed = !full && had != 0 && seq != had + 1;
                        if (missed) g_d.stateMissed++;
                        g_d.stateSeq = seq;
                    }
                    applyStateJsonLocked(v);
                }
                if (missed) g_d.emit(js::Value::object().set("ev", "resync").set("had", had).set("got", seq));
            } else if (cmd == "hello") {
                g_d.answering = v["answers"].isBool() && v["answers"].b;
            } else if (cmd == "answer" && v["ask"].isNum()) {
                {
                    std::lock_guard<std::mutex> lk(g_d.askMu);
                    if ((long long)v["ask"].n <= g_d.nextAsk)
                        g_d.answers[(long long)v["ask"].n] = {!(v["ok"].isBool() && !v["ok"].b), v["why"].str()};
                }
                g_d.askCv.notify_all();
            } else if (cmd == "happened") {
                const auto topic = v["topic"].str(), value = v["value"].str();
                std::lock_guard<std::mutex> lk(g_d.mu);
                if (wires::moment(topic, value)) recordLocked(topic, value), dispatchRulesLocked();
            } else if (cmd == "cables") {
                // The patchbay's cables, whole; refused as a whole, and then the ones before stay. What each has waited stays.
                std::string why;
                try {
                    std::vector<wires::Rule> rules;
                    if (v["rules"].isArr() && !v["rules"].a.empty())
                        rules = wires::parse(js::dump(js::Value::object().set("version", 1).set("rules", v["rules"])));
                    std::lock_guard<std::mutex> lk(g_d.mu);
                    for (auto& now : rules)
                        for (const auto& was : g_d.cableRules)
                            if (now.id == was.id) now.next = was.next;
                    g_d.cableRules = std::move(rules);
                } catch (const ninep::Error& e) { why = e.what(); }
                g_d.emit(js::Value::object().set("ev", "cables").set("ok", why.empty()).set("why", why));
            } else if (cmd == "cable_test") {
                const auto id = v["id"].str();
                std::lock_guard<std::mutex> lk(g_d.mu);
                for (auto& rule : g_d.cableRules) if (rule.id == id) fireRuleLocked(rule, true);
            } else if (cmd == "quit") {
                endLoop();
                break;
            }
        }
        if (exitOnEof && !g_d.stopping) endLoop();
    });

    // More than one thread: a read that waits holds its thread, not the mount. Each request runs on one of them, so
    // whatever a callback touches is under a lock (the state's, a handle's own, or a reader's).
    struct fuse_loop_config* loop = fuse_loop_cfg_create();
    fuse_loop_cfg_set_clone_fd(loop, 0);
    fuse_loop_cfg_set_max_threads(loop, kLoopThreads);
    int rc = fuse_loop_mt(f, loop);
    fuse_loop_cfg_destroy(loop);
    g_loopDone = true;
    g_d.stopping = true;
    g_d.readers.stopAll();
    fuse_unmount(f);
    fuse_destroy(f);
    g_d.fuseHandle = nullptr;
    if (reader.joinable()) reader.detach();
    // Ended by a signal, the reader still waits in a read of stdin and holds its lock, which exit() would wait for; so
    // may the writer in a pipe nobody reads.
    g_d.drain(500);
    std::fflush(stderr);
    _exit(rc == 0 ? 0 : 1);
}

int cmdPlumb(const std::vector<std::string>& args) {
    std::string rulesPath = defaultRulesPath();
    std::string verb;
    std::string extra;
    std::string mountDir = envStr("ZORIA_FS", envStr("ZAIAC_FS", defaultMountDir()));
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
        fprintf(stderr, "usage: zoriafs styx [--verb VERB] [--extra ARG] [--dry-run] TARGET...\n");
        return 2;
    }

    std::string rulesText = readTextFile(rulesPath);
    auto rules = rulesInForce(rulesText);

    std::string plumbFile = mountDir + "/styx/send";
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
                                        .set("action", m.action)
                                        .set("port", m.port)).c_str());
        }
        if (mounted) {
            std::ofstream out(plumbFile, std::ios::binary | std::ios::trunc);
            if (out) out << payload << "\n";
        }
    }
    return 0;
}

int cmdUnmount(const std::vector<std::string>& args) {
    std::string dir = args.empty() ? envStr("ZORIA_FS", envStr("ZAIAC_FS", defaultMountDir())) : args[0];
    execlp("fusermount3", "fusermount3", "-uz", dir.c_str(), nullptr);
    execlp("fusermount", "fusermount", "-uz", dir.c_str(), nullptr);
    perror("zoriafs unmount");
    return 1;
}

}  // namespace

// `zoriafs nodes`: the table of nodes (nodes.hpp) as TSV, as README.md's Markdown table, or checked against what the
// daemon serves: every row's folder is a row, every '*' has names from the state, every fixed row resolves as its kind.
int cmdNodes(const std::vector<std::string>& args) {
    const std::string mode = args.empty() ? "" : args[0];
    if (mode == "--markdown") { fputs(nodes::markdown().c_str(), stdout); return 0; }
    if (mode == "--summary") { fputs(nodes::summary("").c_str(), stdout); return 0; }
    if (mode == "--check") {
        int bad = 0;
        auto fail = [&](const std::string& path, const std::string& why) { fprintf(stderr, "%s: %s\n", path.c_str(), why.c_str()); bad++; };
        PartLock lk({});
        for (const auto& row : nodes::table()) {
            const auto words = nodes::split(row.path);
            if (!words.empty()) {
                const auto* parent = nodes::find(std::vector<std::string>(words.begin(), words.end() - 1));
                if (!parent || parent->kind != nodes::Kind::Dir) fail(row.path, "its folder is not a row");
            }
            if (words.size() == 1 && row.see == nodes::Never) fail(row.path, "a top-level row needs a level");
            if (!words.empty() && words.back() == "*") {
                auto dir = std::vector<std::string>(words.begin(), words.end() - 1);
                for (auto& w : dir) if (w == "*") w = "x";
                if (!starNamesLocked(dir)) fail(row.path, "no names from the state");
                continue;
            }
            if (std::find(words.begin(), words.end(), "*") != words.end() || std::string(row.path) == "win/current") continue;
            const NodeInfo n = resolveNodeLocked(words);
            const bool ok = row.kind == nodes::Kind::Dir ? n.kind == NodeKind::Dir
                            : row.kind == nodes::Kind::Link ? n.kind == NodeKind::Symlink
                            : n.kind == NodeKind::File && n.stream == (row.kind == nodes::Kind::Stream);
            if (!ok) fail(row.path, std::string("the daemon does not serve it as a ") + nodes::kindName(row.kind));
        }
        if (bad == 0) puts("ok");
        return bad ? 1 : 0;
    }
    if (!mode.empty()) { fprintf(stderr, "usage: zoriafs nodes [--markdown|--summary|--check]\n"); return 2; }
    for (const auto& r : nodes::table())
        printf("%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n", r.path[0] ? r.path : "/", nodes::kindName(r.kind), r.write ? "rw" : "ro",
               r.state[0] ? r.state : "-", r.topic[0] ? r.topic : "-", nodes::levelName(r.see), nodes::levelName(r.writeFrom),
               r.remoteWrite ? "9p-rw" : r.remote ? "9p" : "-", r.about);
    return 0;
}

int main(int argc, char** argv) {
    if (argc < 2) {
        fprintf(stderr,
                "zoriafs — Desktop Filesystem, STYX router & Linux Namespaces\n"
                "usage:\n"
                "  zoriafs 9p serve [--controls] | ls [PATH] | cat PATH | write PATH VALUE | watch [TOPIC]\n"
                "  zoriafs wires check|preview|run|start FILE | test FILE ID | pause|resume ID | status | stop\n"
                "  zoriafs drive serve | [--host HOST] ls [PATH] | [--host HOST] cat PATH\n"
                "  zoriafs serve [--mount DIR] [--drop-dir DIR] [--rules FILE] [--state FILE] [--exit-on-eof]\n"
                "  zoriafs styx [--verb VERB] [--extra ARG] [--dry-run] TARGET...\n"
                "  zoriafs ns list | run [--profile NAME] [--allow LIST] [--work DIR] [--airgap] [--ephemeral DIR] -- CMD...\n"
                "  zoriafs cli COMMAND [ARGS]       the zoria command (zoriafs cli help)\n"
                "  zoriafs nodes [--markdown|--summary|--check]\n"
                "  zoriafs unmount [DIR]\n");
        return 2;
    }
    std::string cmd = argv[1];
    std::vector<std::string> rest(argv + 2, argv + argc);

    if (cmd == "9p" || cmd == "wires") {
        auto root = envStr("ZORIA_FS", envStr("ZORIA_FS_MOUNT", defaultMountDir()));
        return cmd == "wires" ? wires::command(root, rest) : ninep::command(root, true, rest);
    }
    if (cmd == "drive") {
        auto path = envStr("ZORIA_DRIVE", envStr("HOME") + "/Public/ZORIA");
        if (path.empty() || path[0] != '/' || path == "/") return 2;
        return ninep::command(path, false, rest);
    }
    if (cmd == "serve") return cmdServe(rest);
    if (cmd == "styx" || cmd == "plumb") return cmdPlumb(rest);    // plumb: its name until 2026-12-18
    if (cmd == "nodes") return cmdNodes(rest);
    if (cmd == "cli") return cli::main(rest);
    if (cmd == "unmount") return cmdUnmount(rest);
    if (cmd == "ns") {
        if (rest.empty() || rest[0] == "list") {
            fputs(namespacesIndexText().c_str(), stdout);
            return 0;
        }
        if (rest[0] == "run") {
            std::string mountDir = envStr("ZORIA_FS", envStr("ZAIAC_FS", defaultMountDir()));
            std::vector<std::string> sub(rest.begin() + 1, rest.end());
            // allow --mount DIR before passing to runInNamespace
            std::vector<std::string> filtered;
            for (size_t i = 0; i < sub.size(); i++) {
                if (sub[i] == "--") {                                    // the rest is the command and its own options
                    filtered.insert(filtered.end(), sub.begin() + i, sub.end());
                    break;
                }
                if (sub[i] == "--mount" && i + 1 < sub.size()) {
                    mountDir = sub[++i];
                } else {
                    filtered.push_back(sub[i]);
                }
            }
            return runInNamespace(mountDir, filtered);
        }
        fprintf(stderr, "usage: zoriafs ns list | run [OPTIONS...] [-- CMD...]\n");
        return 2;
    }
    fprintf(stderr, "zoriafs: unknown command '%s'\n", cmd.c_str());
    return 2;
}
