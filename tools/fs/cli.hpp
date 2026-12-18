// cli.hpp — the `zoria` command, in the program (ROADMAP 8.5). It was 924 lines of fish (scripts/zoria.fish), which
// made rc need fish too; now `zoriafs cli ARGS` is the command, and scripts/zoria.fish and integrations/rc/zoria.rc
// only find this program and hand it their arguments. Every command, alias, translated action and message is as it
// was in fish.
//
// The checkout is the folder above this program's (bin/..): scripts/app.sh, scripts/clipboard.sh, bin/zoria-helper
// and `qs -p ROOT` come from there. The program run for the daemon's own commands (serve, 9p, drive, wires, plumb, ns,
// unmount) is this one; ZORIA_DAEMON names another (the tests' stand-in).
#pragma once

#include <dirent.h>
#include <fcntl.h>
#include <limits.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <regex>
#include <string>
#include <thread>
#include <chrono>
#include <vector>

namespace zoria {
namespace cli {

using Args = std::vector<std::string>;

// Public name, existing handler and aliases, summary, usage, action translations.
// Only the action slot is translated. Paths, URLs and piped data stay literal.
inline const std::vector<std::string>& commands() {
    static const std::vector<std::string> rows = {
        "help:help -h --help:Show command help:[COMMAND]:",
        "stat:status:Desktop status and mount point::",
        "diag:doctor:Check paths and mount without starting services::",
        "desk:ws workspace w:Read or switch workspace:[NUMBER]:",
        "look:preset p:Read or switch preset:[NAME]:",
        "wins:win:List and control windows:[list] ; pick|hide|full|shut|chat [ID]:list pick=focus hide=min full=max shut=close chat=nox",
        "pane:panel panels:Open and close panels:[list] ; open|shut|flip KEY:list open shut=close flip=toggle",
        "pins:pins pin:Manage pinned apps:[list] ; keep|drop ID ; move ID prev|next:list keep=add drop=remove move",
        "task:task tasks:Manage tasks:[list] ; make TEXT [TIME] ; done NAME:list make=add done",
        "clip:clip clipboard c:Read, write or clear the clipboard:[read] ; save [TEXT] ; hist ; copy ID ; wipe ; read|save --type MIME:read=get save=set hist=history copy wipe=clear",
        "tune:media m:Control media playback:[info|play|hold|flip|next|prev]:info=now play hold=pause flip=toggle next prev",
        "vols:audio vol sound:Control PipeWire volume, mute and devices:[info] ; [set] N|+N|-N ; mute|hear|flip ; mic [mute|hear|flip|N] ; outs|apps ; pick ID:info set=volume mute hear=unmute flip=toggle mic outs=sinks apps=streams pick=sink",
        "time:timer timers:Manage HOURGLASS countdowns and stopwatch:[list] ; make DURATION [LABEL] ; hold|play|flip|redo|drop ID ; more ID DURATION ; wipe ; laps [flip|mark|wipe]:list make=add hold=pause play=resume flip=toggle redo=restart drop=rm more=plus wipe=clear laps=sw",
        "file:index:Open INDEX:[DIR]:",
        "edit:weles min:Open Weles:[FILE ...] ; --tui [--vi] [FILE]:",
        "tapp:tui:Manage terminal apps:weles ; list ; add NAME [--icon ICON] PROGRAM [ARG ...] ; remove NAME:",
        "grab:dl download:Manage SIPHON download queue:[list] ; [save] [--audio|--video|--file] [--clip FROM-TO] URL ; drop|redo ID ; wipe:list save=add drop=cancel redo=retry wipe=clear",
        "pipe:styx plumb:Route an object or pipeline through STYX:[--verb V] [--extra ARG] [--dry-run] [OBJECT]:",
        "send:send:Send files to a RAVEN peer:PEER FILE ...:",
        "chat:nox:Control NOX:[info] ; tell TEXT ; link FILE ... ; mode VALUE ; desk NAME ; open|stop|wipe:info=state tell=ask link=attach mode desk=workspace open stop wipe=reset",
        "safe:locket:Manage LOCKET keys and files:[list] ; keys|seal ; lock|open|sign|test|copy FILE ...:list=entries keys seal=lock-all lock open=unlock sign test=verify copy",
        "nets:sonar:Inspect SONAR network state:[list] ; port|wall|info|mute|hear|open ; mark IP:list=hosts port=listen wall=firewall info=notifications mute hear=unmute open mark=stage",
        "wire:wires:Manage WIRES rules:lint|view|loop|live FILE ; test FILE ID ; stat|stop ; hold|play ID:lint=check view=preview loop=run live=start test stat=status stop hold=pause play=resume",
        "plug:plugins:Manage plugin packages:list ; save|test|load DIR:list save=export test=verify load=restore",
        "list:ls:List ZORIAFS entries:[PATH]:",
        "read:cat:Read a ZORIAFS file:PATH:",
        "nine:9p:Access ZORIAFS over 9P:list [PATH] ; read PATH ; send PATH VALUE ; tail [TOPIC] ; host [--controls]:list=ls read=cat send=write tail=watch host=serve",
        "disk:drive:Read a local or remote shared drive:[--host HOST] list [PATH] ; [--host HOST] read PATH ; host:list=ls read=cat host=serve",
        "zone:ns:Use a Linux namespace:list ; show NAME ; exec [OPTIONS] -- [COMMAND ...]:list show exec=run",
        "bind:mount:Mount ZORIAFS:[--fg] [DIR]:",
        "free:unmount umount:Unmount ZORIAFS:[DIR]:",
    };
    return rows;
}

// ---- small things fish had for free --------------------------------------------------------------------------------
inline std::vector<std::string> splitOn(const std::string& s, const std::string& sep) {
    std::vector<std::string> out;
    size_t i = 0;
    for (;;) {
        size_t j = s.find(sep, i);
        out.push_back(s.substr(i, j == std::string::npos ? std::string::npos : j - i));
        if (j == std::string::npos) break;
        i = j + sep.size();
    }
    return out;
}
inline std::string join(const Args& a, size_t from = 0, const std::string& sep = " ") {
    std::string out;
    for (size_t i = from; i < a.size(); ++i) out += (i > from ? sep : "") + a[i];
    return out;
}
inline bool has(const std::vector<std::string>& list, const std::string& x) {
    for (const auto& y : list) if (y == x) return true;
    return false;
}
inline bool re(const std::string& s, const char* pattern, bool icase = false) {
    return std::regex_search(s, std::regex(pattern, icase ? std::regex::ECMAScript | std::regex::icase : std::regex::ECMAScript));
}
inline bool exists(const std::string& p) { struct stat st{}; return stat(p.c_str(), &st) == 0; }
inline bool isDir(const std::string& p) { struct stat st{}; return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode); }
inline bool executable(const std::string& p) { return !p.empty() && access(p.c_str(), X_OK) == 0 && !isDir(p); }
inline std::string env(const char* name) { const char* v = getenv(name); return v ? v : ""; }
inline std::string which(const std::string& name) {
    for (const auto& dir : splitOn(env("PATH"), ":"))
        if (!dir.empty() && executable(dir + "/" + name)) return dir + "/" + name;
    return "";
}
inline std::string trimLeftSlashes(std::string s) {
    while (!s.empty() && s[0] == '/') s.erase(0, 1);
    return s;
}

struct Ctx {
    std::string root;      // the checkout
    std::string daemon;    // the program for the daemon's own commands
    std::string mnt;       // the desktop's files
    std::string pub, forms;
};

inline std::string selfPath() {
    char buf[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
    return n > 0 ? std::string(buf, size_t(n)) : "";
}

inline std::string mountPath() {
    std::string m = env("ZORIA_FS");
    if (m.empty()) m = env("ZAIAC_FS");   // the name until 2026-12-16
    if (!m.empty()) return m;
    if (isDir("/zoria") && exists("/zoria/README")) return "/zoria";
    if (!env("ZORIA_FS_MOUNT").empty()) return env("ZORIA_FS_MOUNT");
    if (!env("XDG_RUNTIME_DIR").empty()) return env("XDG_RUNTIME_DIR") + "/zoria";
    return "/tmp/zoria-" + std::to_string(getuid());
}

// ---- running programs ----------------------------------------------------------------------------------------------
[[noreturn]] inline void execArgs(const Args& argv, const std::vector<std::string>& setenv = {}) {
    for (const auto& kv : setenv) putenv(strdup(kv.c_str()));
    std::vector<char*> v;
    for (const auto& a : argv) v.push_back(const_cast<char*>(a.c_str()));
    v.push_back(nullptr);
    execvp(v[0], v.data());
    fprintf(stderr, "zoria: %s: %s\n", argv[0].c_str(), strerror(errno));
    _exit(127);
}
// Run and wait; stdin from INPUT when given (else /dev/null when quiet), output captured into OUT when given.
inline int run(const Args& argv, const std::string* input = nullptr, std::string* out = nullptr, bool quiet = false,
               bool detach = false, bool hush = false) {
    int in[2] = {-1, -1}, op[2] = {-1, -1};
    if (input && pipe(in)) return -1;
    if (out && pipe(op)) return -1;
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        if (detach) setsid();
        if (input) { dup2(in[0], 0); close(in[0]); close(in[1]); }
        else if (quiet || detach) { int n = open("/dev/null", O_RDONLY); dup2(n, 0); close(n); }
        if (out) { dup2(op[1], 1); close(op[0]); close(op[1]); }
        else if (quiet || detach) { int n = open("/dev/null", O_WRONLY); dup2(n, 1); close(n); }
        if (quiet || detach || hush) { int n = open("/dev/null", O_WRONLY); dup2(n, 2); close(n); }
        if (detach && fork() != 0) _exit(0);
        std::vector<char*> v;
        for (const auto& a : argv) v.push_back(const_cast<char*>(a.c_str()));
        v.push_back(nullptr);
        execvp(v[0], v.data());
        _exit(127);
    }
    if (input) {
        close(in[0]);
        size_t off = 0;
        while (off < input->size()) {
            ssize_t n = write(in[1], input->data() + off, input->size() - off);
            if (n < 0) { if (errno == EINTR) continue; break; }
            off += size_t(n);
        }
        close(in[1]);
    }
    if (out) {
        close(op[1]);
        char buf[4096];
        ssize_t n;
        while ((n = read(op[0], buf, sizeof buf)) > 0 || (n < 0 && errno == EINTR))
            if (n > 0) out->append(buf, size_t(n));
        close(op[0]);
    }
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128;
}

// ---- the desktop's files -------------------------------------------------------------------------------------------
inline bool waitMount(const std::string& mnt) {
    for (int i = 0; i < 30; ++i) {
        if (exists(mnt + "/README")) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return false;
}
inline bool automount(const Ctx& c, const std::string& mnt) {
    if (exists(mnt + "/README")) return true;
    // Clean any stale FUSE endpoint ("Transport endpoint is not connected")
    if (!isDir(mnt) && run({"fusermount3", "-uz", mnt}, nullptr, nullptr, true) != 0)
        run({"fusermount", "-uz", mnt}, nullptr, nullptr, true);
    // 1. Prefer mounting through the running Quickshell so /zoria gets live desktop state
    if (!which("qs").empty()) {
        if (run({"qs", "-p", c.root, "ipc", "call", "zoriafs", "mount"}, nullptr, nullptr, true) != 0)
            run({"qs", "-c", "zoria", "ipc", "call", "zoriafs", "mount"}, nullptr, nullptr, true);
        if (waitMount(mnt)) return true;
    }
    // 2. Standalone fallback (TTY / SSH / shell not running): start the daemon in the background
    if (executable(c.daemon)) {
        run({c.daemon, "serve", "--mount", mnt}, nullptr, nullptr, true, true);
        if (waitMount(mnt)) return true;
    }
    return false;
}
inline bool needMount(const Ctx& c) {
    if (automount(c, c.mnt)) return true;
    fprintf(stderr, "zoria: could not mount zoriafs at %s (is fuse3 installed?)\n", c.mnt.c_str());
    return false;
}

inline int cat(const std::string& path) {
    int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) { fprintf(stderr, "cat: %s: %s\n", path.c_str(), strerror(errno)); return 1; }
    char buf[65536];
    ssize_t n;
    while ((n = read(fd, buf, sizeof buf)) > 0 || (n < 0 && errno == EINTR)) {
        if (n <= 0) continue;
        for (ssize_t off = 0; off < n;) {
            ssize_t w = write(1, buf + off, size_t(n - off));
            if (w < 0) { if (errno == EINTR) continue; close(fd); return 1; }
            off += w;
        }
    }
    close(fd);
    return 0;
}
// A write or rm the desktop refused (EINVAL) or did not answer (EIO): the mount's `why` says why (ROADMAP 8.2).
inline int failed(const Ctx& c, const std::string& path, int err) {
    std::string why;
    if (err == EINVAL || err == EIO) {
        int w = open((c.mnt + "/why").c_str(), O_RDONLY | O_CLOEXEC);
        char buf[512];
        ssize_t n = w >= 0 ? read(w, buf, sizeof buf) : -1;
        if (w >= 0) close(w);
        if (n > 0) why.assign(buf, size_t(n));
        while (!why.empty() && why.back() == '\n') why.pop_back();
    }
    fprintf(stderr, "zoria: %s\n", why.empty() ? (path + ": " + strerror(err)).c_str() : why.c_str());
    return 1;
}
inline int remove(const Ctx& c, const std::string& path) {
    if (unlink(path.c_str()) == 0 || errno == ENOENT) return 0;
    return failed(c, path, errno);
}
// What a write to the desktop's files said.
inline int put(const Ctx& c, const std::string& path, const std::string& data) {
    int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    bool ok = fd >= 0;
    int err = errno;
    for (size_t off = 0; ok && off < data.size();) {
        ssize_t n = write(fd, data.data() + off, data.size() - off);
        if (n < 0) { if (errno == EINTR) continue; ok = false; err = errno; break; }
        off += size_t(n);
    }
    if (fd >= 0 && close(fd) != 0 && ok) { ok = false; err = errno; }
    return ok ? 0 : failed(c, path, err);
}
inline std::string readStdin() {
    std::string s;
    char buf[65536];
    ssize_t n;
    while ((n = read(0, buf, sizeof buf)) > 0 || (n < 0 && errno == EINTR))
        if (n > 0) s.append(buf, size_t(n));
    return s;
}
inline std::string trimmed(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.pop_back();
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\n')) a++;
    return s.substr(a);
}
inline std::string slurp(const std::string& path) {
    std::string s;
    int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) return s;
    char buf[4096];
    ssize_t n;
    while ((n = read(fd, buf, sizeof buf)) > 0) s.append(buf, size_t(n));
    close(fd);
    return s;
}

inline int usage(const Ctx& c) {
    for (const auto& form : splitOn(c.forms, " ; ")) {
        std::string line = "  zoria " + c.pub + " " + form;
        while (!line.empty() && line.back() == ' ') line.pop_back();
        fprintf(stderr, "%s\n", line.c_str());
    }
    return 2;
}

inline void help() {
    puts("zoria COMMAND [ACTION] [ARGS]    ·    zoria help COMMAND\n");
    for (const auto& row : commands()) {
        auto f = splitOn(row, ":");
        printf("  %-5s %s\n", f[0].c_str(), f[2].c_str());
    }
    puts("\nExamples");
    puts("  zoria desk 3                 zoria tune next");
    puts("  zoria look \"CIRRUS\"          zoria pane open dl");
    puts("  echo hello | zoria clip save");
    puts("  zoria clip read | zoria pipe");
    puts("Previous names still work. Use zoria help COMMAND to see aliases.");
}

inline void detail(const std::vector<std::string>& f) {
    printf("%s — %s\n\n", f[0].c_str(), f[2].c_str());
    for (const auto& u : splitOn(f[3], " ; ")) {
        std::string line = "  zoria " + f[0] + " " + u;
        while (!line.empty() && line.back() == ' ') line.pop_back();
        puts(line.c_str());
    }
    std::vector<std::string> aliases;
    for (const auto& n : splitOn(f[1], " ")) if (n != f[0]) aliases.push_back(n);
    if (!aliases.empty()) printf("Aliases: %s\n", join(aliases).c_str());
    for (const auto& m : splitOn(f[4], " ")) {
        auto pair = splitOn(m, "=");
        if (pair.size() > 1) printf("  %-5s  = %s\n", pair[0].c_str(), pair[1].c_str());
    }
    const std::string& p = f[0];
    if (p == "clip") { puts("With no TEXT, save reads stdin. Use --type for binary data."); puts("Example: echo hello | zoria clip save"); }
    else if (p == "wins") puts("Without an ID the action targets the current window.");
    else if (p == "task") puts("Use HH:MM for TIME. NAME can be a unique task filename prefix.");
    else if (p == "grab") puts("A URL queues the download immediately. Use --clip MM:SS-MM:SS for media clips.");
    else if (p == "vols") puts("Examples: zoria vols 60 · zoria vols +5 · zoria vols mute · zoria vols outs");
    else if (p == "time") puts("Examples: zoria time make 25m Tea · zoria time hold 1 · zoria time drop 1");
    else if (p == "look") puts("Example: zoria look \"CIRRUS\"");
}

// The download list lives in the running shell (SIPHON). Without one, say so in words and how to fetch it anyway,
// not Quickshell's "No running instances for …".
inline int askShellDownloads(const Ctx& c, const Args& call, const std::string& url = {}) {
    std::string out;
    Args argv = {"qs", "-p", c.root, "ipc", "call", "download"};
    argv.insert(argv.end(), call.begin(), call.end());
    int code = which("qs").empty() ? 127 : run(argv, nullptr, &out, false, false, true);
    if (code == 0) {
        fwrite(out.data(), 1, out.size(), stdout);
        return 0;
    }
    fprintf(stderr, "zoria grab: no shell: ZORIA is not running here, and the download list is the shell's (SIPHON).\n");
    if (!url.empty()) fprintf(stderr, "Start a ZORIA session, or fetch it now:  curl -LO '%s'\n", url.c_str());
    else fprintf(stderr, "Start a ZORIA session to see it.\n");
    return 1;
}

// ---- the commands --------------------------------------------------------------------------------------------------
inline int cmdDownloads(Ctx& c, Args rest) {
    if (rest.empty() || (rest.size() == 1 && rest[0] == "list")) {
        if (automount(c, c.mnt) && access((c.mnt + "/downloads/index").c_str(), R_OK) == 0) return cat(c.mnt + "/downloads/index");
        return askShellDownloads(c, {"list"});
    }
    if (rest[0] == "clear") {
        if (rest.size() != 1) return usage(c);
        if (!needMount(c)) return 1;
        return put(c, c.mnt + "/downloads/ctl", "clear\n");
    }
    if (rest[0] == "cancel" || rest[0] == "retry" || rest[0] == "rm") {
        if (rest.size() != 2) return usage(c);
        if (!needMount(c)) return 1;
        if (!re(rest[1], "^[0-9]+$") || !exists(c.mnt + "/downloads/" + rest[1])) {
            fprintf(stderr, "zoria grab: no download '%s' (see: zoria grab list)\n", rest[1].c_str());
            return 1;
        }
        if (rest[0] == "rm") return remove(c, c.mnt + "/downloads/" + rest[1]);
        return put(c, c.mnt + "/downloads/ctl", rest[0] + " " + rest[1] + "\n");
    }
    Args a = rest;
    if (a[0] == "add") a.erase(a.begin());
    std::string mode = "auto", clip;
    while (!a.empty() && a[0].rfind("--", 0) == 0) {
        if (a[0] == "--audio") mode = "audio";
        else if (a[0] == "--video") mode = "video";
        else if (a[0] == "--file") mode = "file";
        else if (a[0] == "--clip") {
            if (a.size() < 2 || !re(a[1], "^[0-9:]+-[0-9:]+$")) return usage(c);
            clip = a[1];
            a.erase(a.begin());
        } else return usage(c);
        a.erase(a.begin());
    }
    if (a.size() != 1 || !re(a[0], "^((https?|ftp)://[^\\s]+|magnet:\\?[^\\s]+)$", true)) return usage(c);
    if (automount(c, c.mnt) && exists(c.mnt + "/downloads/new")) {
        if (!clip.empty()) return put(c, c.mnt + "/downloads/new", mode + " " + clip + " " + a[0] + "\n");
        if (mode != "auto") return put(c, c.mnt + "/downloads/new", mode + " " + a[0] + "\n");
        return put(c, c.mnt + "/downloads/new", a[0] + "\n");
    }
    if ((mode != "auto" || !clip.empty()) && !needMount(c)) return 1;
    return askShellDownloads(c, {"add", a[0]}, a[0]);
}

inline int cmdAudio(Ctx& c, const Args& rest) {
    if (!needMount(c)) return 1;
    const std::string m = c.mnt + "/audio/";
    if (rest.empty() || (rest.size() == 1 && rest[0] == "info")) {
        auto mic = splitOn(trimmed(slurp(m + "mic")), "\t");
        if (mic.size() < 2) mic.resize(2);
        printf("volume\t%s%%\tmute=%s\nmic\t%s%%\t%s\n", trimmed(slurp(m + "volume")).c_str(), trimmed(slurp(m + "mute")).c_str(),
               mic[0].c_str(), mic[1].c_str());
        return 0;
    }
    const char* volRe = "^[+-]?[0-9]{1,3}%?$";
    if (rest.size() == 1 && re(rest[0], volRe)) return put(c, m + "volume", rest[0] + "\n");
    const auto& op = rest[0];
    if (op == "volume") {
        if (rest.size() != 2 || !re(rest[1], volRe)) return usage(c);
        return put(c, m + "volume", rest[1] + "\n");
    }
    if (op == "mute" || op == "unmute" || op == "toggle") {
        if (rest.size() != 1) return usage(c);
        return put(c, m + "mute", op + "\n");
    }
    if (op == "mic") {
        if (rest.size() == 1) return cat(m + "mic");
        if (rest.size() != 2) return usage(c);
        std::string mop = rest[1] == "hear" ? "unmute" : rest[1] == "flip" ? "toggle" : rest[1];
        if (!has({"mute", "unmute", "toggle", "on", "off", "live"}, mop) && !re(mop, "^[0-9]{1,3}%?$")) return usage(c);
        return put(c, m + "mic", mop + "\n");
    }
    if (op == "sinks" || op == "streams") {
        if (rest.size() != 1) return usage(c);
        return cat(m + op);
    }
    if (op == "sink") {
        if (rest.size() < 2) return usage(c);
        return put(c, m + "ctl", "sink " + join(rest, 1) + "\n");
    }
    if (op == "stream") {
        if (rest.size() != 3 || !re(rest[1], "^[0-9]+$") || !re(rest[2], "^[0-9]{1,3}%?$")) return usage(c);
        return put(c, m + "ctl", "stream " + rest[1] + " " + rest[2] + "\n");
    }
    return usage(c);
}

inline int cmdTimer(Ctx& c, const Args& rest) {
    if (!needMount(c)) return 1;
    const std::string m = c.mnt + "/timers/";
    if (rest.empty() || (rest.size() == 1 && rest[0] == "list")) return cat(m + "index");
    const auto& op = rest[0];
    if (op == "add") {
        if (rest.size() < 2 || !re(rest[1], "^([0-9]+(\\.[0-9]+)?([hms][0-9hms.]*)?|[0-9]+(:[0-9]{1,2}){1,2})$")) return usage(c);
        return put(c, m + "new", join(rest, 1) + "\n");
    }
    if (op == "clear") {
        if (rest.size() != 1) return usage(c);
        return put(c, m + "ctl", "clear\n");
    }
    if (op == "sw") {
        if (rest.size() == 1) return cat(m + "stopwatch");
        if (rest.size() != 2) return usage(c);
        std::string sop = rest[1] == "flip" ? "toggle" : rest[1] == "mark" ? "lap" : rest[1] == "wipe" ? "reset" : rest[1];
        if (!has({"toggle", "lap", "reset"}, sop)) return usage(c);
        return put(c, m + "ctl", "sw " + sop + "\n");
    }
    if (has({"pause", "resume", "toggle", "restart", "rm", "plus"}, op)) {
        if (op == "plus" ? rest.size() != 3 : rest.size() != 2) return usage(c);
        const auto& tid = rest[1];
        if (!exists(m + tid) || has({"index", "new", "ctl", "stopwatch"}, tid)) {
            fprintf(stderr, "zoria time: no timer '%s' (see: zoria time list)\n", tid.c_str());
            return 1;
        }
        if (op == "rm") return remove(c, m + tid);
        if (op == "plus") return put(c, m + "ctl", "plus " + tid + " " + rest[2] + "\n");
        return put(c, m + "ctl", op + " " + tid + "\n");
    }
    return usage(c);
}

inline int cmdWin(Ctx& c, const Args& rest) {
    if (!needMount(c)) return 1;
    if (rest.empty() || rest[0] == "list") return cat(c.mnt + "/win/index");
    if (!has({"focus", "min", "max", "minimize", "maximize", "close", "nox"}, rest[0]) || rest.size() > 2) return usage(c);
    std::string op = rest[0] == "min" ? "minimize" : rest[0] == "max" ? "maximize" : rest[0];
    std::string id = rest.size() >= 2 ? rest[1] : "current";
    if (!re(id, "^(current|[0-9]+)$")) return 2;
    if (!exists(c.mnt + "/win/" + id + "/ctl")) {
        fprintf(stderr, "zoria wins: no window '%s'\n", id.c_str());
        return 1;
    }
    return put(c, c.mnt + "/win/" + id + "/ctl", op + "\n");
}

inline int cmdPanel(Ctx& c, const Args& rest) {
    if (!needMount(c)) return 1;
    if (rest.empty() || rest[0] == "list") return cat(c.mnt + "/panels/index");
    if (!has({"open", "close", "toggle"}, rest[0]) || rest.size() < 2) return usage(c);
    if (!exists(c.mnt + "/panels/" + rest[1] + "/ctl")) {
        fprintf(stderr, "zoria pane: no panel '%s' (see: zoria pane list)\n", rest[1].c_str());
        return 1;
    }
    return put(c, c.mnt + "/panels/" + rest[1] + "/ctl", rest[0] + "\n");
}

inline int cmdPins(Ctx& c, const Args& rest) {
    if (!needMount(c)) return 1;
    if (rest.empty() || rest[0] == "list") return cat(c.mnt + "/pins/index");
    if (rest.size() < 2) return usage(c);
    const auto& id = rest[1];
    if (id.find('/') != std::string::npos || id == "index" || id == "ctl") {
        fprintf(stderr, "zoria pins: '%s' is not an application's id\n", id.c_str());
        return 2;
    }
    const std::string file = c.mnt + "/pins/" + id;
    if (rest[0] == "add") {
        if (exists(file)) return 0;
        int fd = open(file.c_str(), O_WRONLY | O_CREAT | O_CLOEXEC, 0644);
        if (fd < 0) return put(c, file, "");
        return close(fd) == 0 ? 0 : put(c, file, "");
    }
    if (rest[0] == "remove" || rest[0] == "rm" || rest[0] == "move") {
        if (!exists(file)) {
            fprintf(stderr, "zoria pins: '%s' is not pinned (see: zoria pins list)\n", id.c_str());
            return 1;
        }
        if (rest[0] != "move") return remove(c, file);
        const std::string d = rest.size() > 2 ? rest[2] : "";
        int by = has({"prev", "up", "left", "-1"}, d) ? -1 : has({"next", "down", "right", "1", "+1"}, d) ? 1 : 0;
        if (!by) return usage(c);
        return put(c, c.mnt + "/pins/ctl", "move " + id + " " + std::to_string(by) + "\n");
    }
    return usage(c);
}

inline int cmdTask(Ctx& c, const Args& rest) {
    if (!needMount(c)) return 1;
    if (rest.empty() || rest[0] == "list") return cat(c.mnt + "/tasks/index");
    if (rest[0] == "add") {
        if (rest.size() < 2) return usage(c);
        return put(c, c.mnt + "/tasks/new", join(rest, 1) + "\n");
    }
    if (rest[0] == "done" || rest[0] == "tick") {
        if (rest.size() < 2) return usage(c);
        // its file's name, or what the name starts with when that names one task only
        std::vector<std::string> found;
        if (DIR* d = opendir((c.mnt + "/tasks").c_str())) {
            while (auto* e = readdir(d)) {
                std::string name = e->d_name;
                if (name == "." || name == ".." || name == "index" || name == "new" || name == "ctl") continue;
                if (name == rest[1]) { found = {name}; break; }
                if (name.rfind(rest[1], 0) == 0) found.push_back(name);
            }
            closedir(d);
        }
        if (found.empty()) {
            fprintf(stderr, "zoria task: no open task '%s' (see: zoria task list)\n", rest[1].c_str());
            return 1;
        }
        if (found.size() > 1) {
            fprintf(stderr, "zoria task: '%s' is the start of several: %s\n", rest[1].c_str(), join(found).c_str());
            return 1;
        }
        return remove(c, c.mnt + "/tasks/" + found[0]);
    }
    return usage(c);
}

inline int cmdNox(Ctx& c, const Args& rest) {
    if (!needMount(c)) return 1;
    if (!rest.empty()) {
        if (has({"state", "open", "stop", "reset"}, rest[0])) {
            if (rest.size() != 1) return usage(c);
        } else if (!has({"ask", "attach", "mode", "workspace"}, rest[0]) || rest.size() < 2) return usage(c);
    }
    if (rest.empty() || rest[0] == "state") return cat(c.mnt + "/nox/state");
    if (rest[0] == "ask") return put(c, c.mnt + "/nox/ask", join(rest, 1) + "\n");
    if (rest[0] == "attach") {
        for (size_t i = 1; i < rest.size(); ++i) {
            char buf[PATH_MAX];
            if (!realpath(rest[i].c_str(), buf)) {
                fprintf(stderr, "realpath: %s: %s\n", rest[i].c_str(), strerror(errno));
                return 1;
            }
            if (int r = put(c, c.mnt + "/nox/attach", std::string(buf) + "\n")) return r;
        }
        return 0;
    }
    return put(c, c.mnt + "/nox/ctl", join(rest) + "\n");
}

inline int cmdLocket(Ctx& c, const Args& rest) {
    if (!needMount(c)) return 1;
    if (!rest.empty()) {
        if (has({"entries", "keys", "lock-all"}, rest[0])) {
            if (rest.size() != 1) return usage(c);
        } else if (!has({"lock", "unlock", "sign", "verify", "copy"}, rest[0]) || rest.size() < 2) return usage(c);
    }
    if (rest.empty() || rest[0] == "entries") return cat(c.mnt + "/locket/entries");
    if (rest[0] == "keys") return cat(c.mnt + "/locket/keys");
    return put(c, c.mnt + "/locket/ctl", join(rest) + "\n");
}

inline int cmdClip(Ctx& c, const Args& rest) {
    const std::string action = rest.empty() ? "get" : rest[0];
    const bool wayland = !env("WAYLAND_DISPLAY").empty();
    if ((action == "get" || action == "set") && rest.size() >= 3 && rest[1] == "--type") {
        if (rest.size() != 3 || !re(rest[2], "^[^ /]+/[^ ]+$")) return usage(c);
        if (!wayland) { fputs("zoria clip: typed data needs Wayland\n", stderr); return 1; }
        if (action == "get") execArgs({"wl-paste", "--no-newline", "--type", rest[2]});
        if (isatty(0)) { fputs("zoria clip save --type MIME needs piped input\n", stderr); return 2; }
        execArgs({"wl-copy", "--type", rest[2]});
    }
    const std::string sh = c.root + "/scripts/clipboard.sh";
    // The history backend only supplies previews. Read live text when possible.
    if (action == "copy") {
        if (rest.size() != 2 || !re(rest[1], "^[0-9]+$")) return usage(c);
        execArgs({"sh", sh, "copy", rest[1]});
    }
    if (action == "clear") {
        if (rest.size() != 1) return usage(c);
        if (wayland && !which("wl-copy").empty()) {
            // wl-paste reports --clear as nil on many compositors, which prompts clipboard keepers to restore the
            // previous item.
            int n = open("/dev/null", O_RDONLY);
            dup2(n, 0);
            execArgs({"wl-copy", "--type", "text/plain;charset=utf-8"});
        }
        if (!needMount(c)) return 1;
        return put(c, c.mnt + "/clip/now", "");
    }
    if (action == "get" || action == "history") {
        if (rest.size() > 1) return usage(c);
        if (action == "history" && wayland && exists(sh)) {
            std::string backend;
            run({"sh", sh, "backend"}, nullptr, &backend);
            if (trimmed(backend) != "none") execArgs({"sh", sh, "list"});
        }
        if (action == "get" && wayland && !which("wl-paste").empty()) execArgs({"wl-paste", "--no-newline", "--type", "text"});
        if (!needMount(c)) return 1;
        return cat(c.mnt + (action == "history" ? "/clip/history" : "/clip/now"));
    }
    if (action == "set") {
        if (rest.size() < 2 && isatty(0)) return usage(c);
        if (wayland && !which("wl-copy").empty()) {
            if (rest.size() < 2) execArgs({"wl-copy"});
            const std::string text = join(rest, 1);
            return run({"wl-copy"}, &text) == 0 ? 0 : 1;
        }
        if (!needMount(c)) return 1;
        return put(c, c.mnt + "/clip/now", rest.size() < 2 ? readStdin() : join(rest, 1));
    }
    return usage(c);
}

inline int cmdMedia(Ctx& c, const Args& rest) {
    if (!needMount(c)) return 1;
    if (!rest.empty() && (!has({"now", "play", "pause", "toggle", "next", "prev", "previous"}, rest[0]) || rest.size() != 1))
        return usage(c);
    if (rest.empty() || rest[0] == "now") return cat(c.mnt + "/media/now");
    return put(c, c.mnt + "/media/ctl", rest[0] + "\n");
}

inline int cmdSonar(Ctx& c, const Args& rest) {
    if (!needMount(c)) return 1;
    if (!rest.empty()) {
        if (has({"hosts", "listen", "firewall", "notifications", "mute", "unmute", "open"}, rest[0])) {
            if (rest.size() != 1) return usage(c);
        } else if (rest[0] != "stage" || rest.size() < 2) return usage(c);
    }
    const std::string m = c.mnt + "/sonar/";
    if (rest.empty() || rest[0] == "hosts") return cat(m + "hosts");
    if (rest[0] == "listen" || rest[0] == "notifications" || rest[0] == "firewall") return cat(m + rest[0]);
    if ((rest[0] == "mute" || rest[0] == "unmute") && access((m + "notifications").c_str(), R_OK) != 0) {
        fputs("zoria: reload the updated desktop bridge and zoriafs first\n", stderr);
        return 1;
    }
    return put(c, m + "ctl", join(rest) + "\n");
}

inline int dispatch(Ctx& c, const std::string& cmd, Args rest) {
    const std::string fsEnv = "ZORIA_FS=" + c.mnt;
    if (cmd == "index") execArgs([&] { Args a{"sh", c.root + "/scripts/app.sh", "files"}; a.insert(a.end(), rest.begin(), rest.end()); return a; }());
    if (cmd == "dl") return cmdDownloads(c, rest);
    if (cmd == "audio") return cmdAudio(c, rest);
    if (cmd == "timer") return cmdTimer(c, rest);
    if (cmd == "tui") execArgs([&] { Args a{"sh", c.root + "/scripts/app.sh", "weles", "--tui-app"}; a.insert(a.end(), rest.begin(), rest.end()); return a; }());
    if (cmd == "weles") execArgs([&] { Args a{"sh", c.root + "/scripts/app.sh", "weles"}; a.insert(a.end(), rest.begin(), rest.end()); return a; }(), {fsEnv});
    if (cmd == "plugins") {
        if ((rest.size() == 1 && rest[0] == "list") || (rest.size() == 2 && has({"export", "verify", "restore"}, rest[0]))) {
            Args a{c.root + "/bin/zoria-helper", "plugins"};
            a.insert(a.end(), rest.begin(), rest.end());
            execArgs(a);
        }
        return usage(c);
    }
    if (cmd == "9p" || cmd == "drive" || cmd == "wires") {
        if (!executable(c.daemon)) {
            fprintf(stderr, "zoria: run sh scripts/build-fs.sh in %s\n", c.root.c_str());
            return 1;
        }
        Args a{c.daemon, cmd};
        a.insert(a.end(), rest.begin(), rest.end());
        execArgs(a, {fsEnv});
    }
    if (cmd == "doctor") {
        printf("Checkout: %s\nDaemon:   %s\n", c.root.c_str(), c.daemon.c_str());
        fflush(stdout);
        if (!executable(c.daemon)) fputs("Missing daemon. Run sh scripts/build-fs.sh in the checkout.\n", stderr);
        printf("Mount:    %s\n", c.mnt.c_str());
        fflush(stdout);
        int fd = open((c.mnt + "/README").c_str(), O_RDONLY | O_CLOEXEC);
        char b;
        if (fd < 0 || read(fd, &b, 1) < 0) {
            if (fd >= 0) close(fd);
            fputs("Cannot read zoriafs. Check the shell and mount path.\n", stderr);
            if (!exists("/dev/fuse")) fputs("/dev/fuse is unavailable in this environment.\n", stderr);
            return 1;
        }
        close(fd);
        puts("Desktop filesystem readable");
        return 0;
    }
    if (cmd == "status") return needMount(c) ? cat(c.mnt + "/README") : 1;
    if (cmd == "ls") {
        if (!needMount(c)) return 1;
        fflush(stdout);
        return run({"ls", "-la", c.mnt + "/" + (rest.empty() ? "" : trimLeftSlashes(rest[0]))});
    }
    if (cmd == "cat") {
        if (!needMount(c)) return 1;
        if (rest.empty()) return usage(c);
        return cat(c.mnt + "/" + trimLeftSlashes(rest[0]));
    }
    if (cmd == "preset") {
        if (!needMount(c)) return 1;
        return rest.empty() ? cat(c.mnt + "/preset") : put(c, c.mnt + "/preset", join(rest) + "\n");
    }
    if (cmd == "ws") {
        if (!needMount(c)) return 1;
        if (rest.empty()) return cat(c.mnt + "/workspace");
        if (rest.size() != 1 || !re(rest[0], "^[1-9][0-9]*$")) return usage(c);
        return put(c, c.mnt + "/workspace", rest[0] + "\n");
    }
    if (cmd == "win") return cmdWin(c, rest);
    if (cmd == "panel") return cmdPanel(c, rest);
    if (cmd == "pins") return cmdPins(c, rest);
    if (cmd == "task") return cmdTask(c, rest);
    if (cmd == "styx") {
        if (!executable(c.daemon)) {
            fputs("zoria: zoriafs binary not built yet (run: sh scripts/build-fs.sh)\n", stderr);
            return 1;
        }
        automount(c, c.mnt);
        Args a{c.daemon, "styx"};
        a.insert(a.end(), rest.begin(), rest.end());
        execArgs(a, {fsEnv});
    }
    if (cmd == "send") {
        if (!needMount(c)) return 1;
        if (rest.size() < 2) return usage(c);
        const std::string drop = c.mnt + "/peers/" + rest[0] + "/drop";
        if (!isDir(drop)) {
            fprintf(stderr, "zoria send: peer '%s' is not online (see: zoria ls peers)\n", rest[0].c_str());
            return 1;
        }
        for (size_t i = 1; i < rest.size(); ++i)
            if (run({"cp", "--", rest[i], drop + "/"}) != 0) return 1;
        return 0;
    }
    if (cmd == "nox") return cmdNox(c, rest);
    if (cmd == "locket") return cmdLocket(c, rest);
    if (cmd == "clip") return cmdClip(c, rest);
    if (cmd == "media") return cmdMedia(c, rest);
    if (cmd == "sonar") return cmdSonar(c, rest);
    if (cmd == "ns") {
        if (!executable(c.daemon)) {
            fputs("zoria: zoriafs binary not built yet (run: sh scripts/build-fs.sh)\n", stderr);
            return 1;
        }
        if (rest.empty() || rest[0] == "list") execArgs({c.daemon, "ns", "list"});
        if (rest[0] == "show" && rest.size() >= 2) return needMount(c) ? cat(c.mnt + "/ns/" + rest[1]) : 1;
        if (rest[0] == "run") {
            if (!needMount(c)) return 1;
            Args a{c.daemon, "ns", "run", "--mount", c.mnt};
            a.insert(a.end(), rest.begin() + 1, rest.end());
            execArgs(a, {fsEnv});
        }
        return usage(c);
    }
    if (cmd == "mount") {
        bool fg = false;
        std::string dir = c.mnt;
        for (const auto& a : rest) {
            if (a == "--fg" || a == "--foreground") fg = true;
            else dir = a;
        }
        if (fg) execArgs({c.daemon, "serve", "--mount", dir});
        if (automount(c, dir)) { printf("zoriafs mounted at %s\n", dir.c_str()); return 0; }
        fprintf(stderr, "zoria: failed to mount zoriafs at %s\n", dir.c_str());
        return 1;
    }
    if (cmd == "unmount") {
        if (rest.size() > 1) return usage(c);
        if (rest.size() == 1) c.mnt = rest[0];
        if (!executable(c.daemon)) execArgs({"fusermount3", "-uz", c.mnt});
        execArgs({c.daemon, "unmount", c.mnt});
    }
    fprintf(stderr, "zoria: unknown subcommand '%s' (run: zoria help)\n", cmd.c_str());
    return 2;
}

inline int main(const Args& argv) {
    if (!argv.empty() && argv[0] == "--completion-table") {
        for (const auto& row : commands()) puts(row.c_str());
        return 0;
    }
    Ctx c;
    const std::string self = selfPath();
    std::string bin = self.substr(0, self.rfind('/'));
    c.root = bin.substr(0, bin.rfind('/'));
    c.daemon = env("ZORIA_DAEMON").empty() ? self : env("ZORIA_DAEMON");
    c.mnt = mountPath();

    std::string requested = argv.empty() ? "" : argv[0];
    Args rest(argv.empty() ? argv.begin() : argv.begin() + 1, argv.end());
    bool showDetail = false;
    if (argv.empty() || has({"help", "-h", "--help"}, requested)) {
        if (rest.empty()) { help(); return 0; }
        requested = rest[0];
        showDetail = true;
    }
    std::string cmd;
    for (const auto& row : commands()) {
        auto f = splitOn(row, ":");
        auto names = splitOn(f[1], " ");
        if (requested != f[0] && !has(names, requested)) continue;
        cmd = names[0];
        c.pub = f[0];
        c.forms = f[3];
        if (showDetail) { detail(f); return 0; }
        size_t pos = (cmd == "drive" && !rest.empty() && rest[0] == "--host") ? 2 : 0;
        if (pos < rest.size() && !f[4].empty())
            for (const auto& mapping : splitOn(f[4], " ")) {
                auto pair = splitOn(mapping, "=");
                if (rest[pos] == pair[0]) { rest[pos] = pair.back(); break; }
            }
        break;
    }
    if (cmd.empty()) {
        fprintf(stderr, "zoria: unknown command '%s' (run: zoria help)\n", requested.c_str());
        return 2;
    }
    return dispatch(c, cmd, rest);
}

}  // namespace cli
}  // namespace zoria
