// jobs.cpp — zoria-helper jobs [PID] [--skip PID,PID…]
// The builds and virtual machines that run right now, whoever started them, for the launcher's "> jobs" (services/Jobs.qml):
//   {"now": …, "jobs": [{pid, start, kind: "build"|"vm", name, project, cwd, age, mem, ticks, cores, disk}], "tail": "…", "hasTail": true}
// A build is the topmost build tool of its family (the ninja under a cmake under a makepkg is that makepkg). With PID, the
// end of what that job writes, when its output goes to a file (a build started in the background by an agent, a log); a
// terminal's output or a pipe is nobody else's to read. Only looks: nothing here stops or changes a process. --skip: the
// shell's own jobs, which it lists itself. ZORIA_PROC points the tests at a /proc of their own.
#include "common.hpp"
#include "parts.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <climits>
#include <set>

using namespace helper;

namespace jobs {

static const size_t TAIL_BYTES = 24 * 1024;
static const size_t TAIL_LINES = 200;

static std::string link(const std::string& path) {
    char buf[PATH_MAX];
    ssize_t n = readlink(path.c_str(), buf, sizeof buf);
    return n > 0 ? std::string(buf, size_t(n)) : "";
}

static std::vector<std::string> argvOf(const std::string& root, int pid) {
    auto out = split(readFile(root + "/" + std::to_string(pid) + "/cmdline"), '\0');
    while (!out.empty() && out.back().empty()) out.pop_back();
    return out;
}

static bool has(const std::vector<std::string>& v, const std::string& x) { return std::find(v.begin(), v.end(), x) != v.end(); }

// The program's name and its arguments, past an interpreter that runs a script (makepkg is a bash script, meson Python).
static std::string programOf(std::vector<std::string>& argv) {
    if (argv.empty()) return "";
    std::string name = baseName(argv[0]);
    static const std::set<std::string> RUNNERS = {"sh", "bash", "dash", "zsh", "env", "node", "perl"};
    if ((RUNNERS.count(name) || startsWith(name, "python")) && argv.size() > 1 && !startsWith(argv[1], "-")) {
        argv.erase(argv.begin());
        name = baseName(argv[0]);
    }
    return name;
}

// "" = no build; else what to call it
static std::string buildName(std::vector<std::string> argv) {
    static const std::set<std::string> PLAIN = {"makepkg", "ninja", "samu", "make", "gmake", "rpmbuild", "dpkg-buildpackage", "debuild",
                                                "flatpak-builder", "bazel", "scons", "xmake", "msbuild", "gradle", "mvn", "mkarchiso"};
    static const std::set<std::string> CARGO = {"build", "b", "test", "t", "check", "c", "clippy", "bench", "doc", "install", "rustc", "package", "publish", "nextest"};
    static const std::set<std::string> GO = {"build", "test", "install", "vet", "generate"};
    std::string name = programOf(argv);
    if (PLAIN.count(name)) return name;
    if (name == "cmake" && has(argv, "--build")) return "cmake --build";
    if (name == "meson" && argv.size() > 1 && (argv[1] == "compile" || argv[1] == "test" || argv[1] == "install")) return "meson " + argv[1];
    if (name == "cargo" || name == "go" || name == "podman" || name == "docker") {
        for (size_t i = 1; i < argv.size(); i++) {
            if (startsWith(argv[i], "-") || startsWith(argv[i], "+")) continue;       // cargo +nightly --locked build
            bool yes = name == "cargo" ? CARGO.count(argv[i]) : name == "go" ? GO.count(argv[i]) : argv[i] == "build";
            return yes ? name + " " + argv[i] : "";
        }
    }
    return "";
}

static bool isVm(const std::vector<std::string>& argv) {
    if (argv.empty()) return false;
    std::string name = baseName(argv[0]);
    static const std::set<std::string> VMS = {"VBoxHeadless", "VirtualBoxVM", "vmware-vmx", "crosvm", "cloud-hypervisor", "firecracker"};
    return startsWith(name, "qemu-system-") || VMS.count(name) > 0;
}

static std::string after(const std::vector<std::string>& argv, const std::string& flag) {
    for (size_t i = 0; i + 1 < argv.size(); i++) if (argv[i] == flag) return argv[i + 1];
    return "";
}

// the part of "a=1,b=2" that belongs to key, or the first bare word when key is ""
static std::string part(const std::string& list, const std::string& key) {
    for (auto& p : split(list, ',')) {
        auto eq = p.find('=');
        if (key.empty() ? eq == std::string::npos : eq != std::string::npos && p.substr(0, eq) == key) return key.empty() ? p : p.substr(eq + 1);
    }
    return "";
}

// what the last bytes of a log look like on a screen: no colour codes, a progress line only as it stands last
static std::string plain(const std::string& raw) {
    std::string out, line;
    for (size_t i = 0; i < raw.size(); i++) {
        unsigned char c = (unsigned char)raw[i];
        if (c == 0x1b) {
            if (i + 1 < raw.size() && raw[i + 1] == '[') {
                i += 2;
                while (i < raw.size() && !((unsigned char)raw[i] >= 0x40 && (unsigned char)raw[i] <= 0x7e)) i++;
            } else if (i + 1 < raw.size() && raw[i + 1] == ']') {
                i += 2;
                while (i < raw.size() && raw[i] != 0x07 && raw[i] != 0x1b) i++;
                if (i < raw.size() && raw[i] == 0x1b) i++;
            } else i++;
        } else if (c == '\n') { out += line + "\n"; line.clear(); }
        else if (c == '\r') { if (i + 1 < raw.size() && raw[i + 1] != '\n') line.clear(); }
        else if (c >= 0x20 || c == '\t') line += (char)c;
    }
    out += line;
    auto lines = split(out, '\n');
    while (!lines.empty() && lines.back().empty()) lines.pop_back();
    std::string shown;
    for (size_t i = lines.size() > TAIL_LINES ? lines.size() - TAIL_LINES : 0; i < lines.size(); i++) shown += (shown.empty() ? "" : "\n") + lines[i];
    return shown;
}

static bool tailOf(const std::string& root, int pid, std::string& out) {
    for (const char* n : {"1", "2"}) {
        std::string path = link(root + "/" + std::to_string(pid) + "/fd/" + n);
        if (path.empty() || path[0] != '/') continue;
        struct stat st{};
        // a regular file of the user's own; never a device, a pipe or a file that is gone
        if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || st.st_uid != getuid()) continue;
        int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK);
        if (fd < 0) continue;
        size_t want = std::min((size_t)st.st_size, TAIL_BYTES);
        std::string raw(want, '\0');
        ssize_t got = pread(fd, &raw[0], want, st.st_size - (off_t)want);
        close(fd);
        raw.resize(got > 0 ? (size_t)got : 0);
        if ((size_t)st.st_size > want) {                              // begin at a whole line
            auto nl = raw.find('\n');
            if (nl != std::string::npos) raw.erase(0, nl + 1);
        }
        out = plain(raw);
        return true;
    }
    return false;
}

// the folder the work belongs to: the nearest one up with a .git, else the folder itself; never the home folder
static std::string projectOf(const std::string& cwd) {
    std::string home = env("HOME");
    for (std::string d = cwd; d.size() > 1 && d != home; d = d.substr(0, d.rfind('/')))
        if (exists(d + "/.git")) return d;
    return cwd;
}

int main(const std::vector<std::string>& args) {
    std::string root = env("ZORIA_PROC", "/proc");
    int want = 0;
    std::set<int> skip;
    for (size_t i = 0; i < args.size(); i++) {
        if (args[i] == "--skip" && i + 1 < args.size()) { for (auto& p : split(args[++i], ',')) if (int n = atoi(p.c_str())) skip.insert(n); }
        else if (int n = atoi(args[i].c_str())) want = n;
        else { fprintf(stderr, "usage: zoria-helper jobs [PID] [--skip PID,PID]\n"); return 2; }
    }
    auto table = procs::read(root);
    auto kids = procs::children(table);
    long long boot = procs::bootTime(root);
    double at = now();
    std::unordered_map<int, std::string> builds;
    std::vector<int> vms;
    for (auto& [pid, p] : table) {
        if (procs::owner(pid, root) != (int)getuid()) continue;
        auto argv = argvOf(root, pid);
        if (isVm(argv)) vms.push_back(pid);
        else {
            std::string name = buildName(argv);
            if (!name.empty()) builds[pid] = name;
        }
    }
    // up the family: under another build it is part of that one, under a job of the shell's own it is listed already
    auto covered = [&](int pid, bool build) {
        int hops = 0;
        for (int p = pid; p > 1 && hops < 64; hops++) {
            if (skip.count(p) || (build && p != pid && builds.count(p))) return true;
            auto it = table.find(p);
            if (it == table.end()) break;
            p = it->second.ppid;
        }
        return false;
    };
    std::vector<std::pair<long long, js::Value>> found;
    bool listed = false;
    auto add = [&](int pid, const char* kind, const std::string& name, const std::string& project, const std::string& cwd, const std::string& disk, int cores) {
        long long mem = 0, ticks = 0;
        for (int p : procs::tree(pid, kids)) { mem += table[p].priv; ticks += table[p].ticks; }
        if (std::string(kind) == "vm") {                               // a guest's memory is mapped as shared: all that is resident counts
            auto m = splitWs(readFile(root + "/" + std::to_string(pid) + "/statm"));
            if (m.size() > 1) mem = std::max(mem, atoll(m[1].c_str()) * (long long)procs::PAGE);
        }
        long long start = table[pid].start;
        if (pid == want) listed = true;
        found.push_back({start, js::Value::object()
            .set("pid", pid).set("start", start).set("kind", kind).set("name", name).set("project", project).set("cwd", cwd)
            .set("age", std::max(0.0, at - (double)boot - (double)start / (double)procs::CLK)).set("mem", mem)
            .set("ticks", ticks).set("clk", procs::CLK).set("cores", cores).set("disk", disk)});
    };
    for (auto& [pid, name] : builds) {
        if (covered(pid, true)) continue;
        std::string cwd = link(root + "/" + std::to_string(pid) + "/cwd"), dir = projectOf(cwd);
        add(pid, "build", name, baseName(dir), dir, "", 0);
    }
    for (int pid : vms) {
        if (covered(pid, false)) continue;
        auto argv = argvOf(root, pid);
        std::string given = after(argv, "-name");
        std::string guest = part(given, "guest").empty() ? part(given, "") : part(given, "guest"), box;
        int hops = 0;
        for (int p = pid; p > 1 && hops < 16; hops++) {               // in a container: conmon, above it, knows its name
            auto it = table.find(p);
            if (it == table.end()) break;
            if (it->second.comm == "conmon") { box = after(argvOf(root, p), "-n"); break; }
            p = it->second.ppid;
        }
        std::string smp = after(argv, "-smp");
        std::string cores = part(smp, "").empty() ? part(smp, "cpus") : part(smp, "");
        std::string disk;                                                  // in a container the path would be the container's own
        for (size_t i = 0; box.empty() && i + 1 < argv.size() && disk.empty(); i++) if (argv[i] == "-drive") disk = part(argv[i + 1], "file");
        std::string name = !box.empty() ? box : !guest.empty() ? guest : baseName(argv[0]);
        add(pid, "vm", name, !box.empty() && !guest.empty() ? guest : "virtual machine", "", disk, atoi(cores.c_str()));
    }
    std::sort(found.begin(), found.end(), [](auto& a, auto& b) { return a.first < b.first; });
    js::Value list = js::Value::array();
    for (auto& f : found) list.push(f.second);
    std::string tail;
    bool hasTail = want > 0 && listed && tailOf(root, want, tail);
    // through a pipe (a filter such as rtk, a "| tail"): what comes out of the other end is the output of the shell or
    // the filter that started it, when that goes to a file
    static const std::set<std::string> CARRIERS = {"sh", "bash", "dash", "zsh", "fish", "rtk", "time", "script", "unbuffer"};
    for (int p = want, hops = 0; want > 0 && listed && !hasTail && hops < 4; hops++) {
        auto it = table.find(p);
        if (it == table.end()) break;
        p = it->second.ppid;
        auto up = table.find(p);
        if (up == table.end() || !CARRIERS.count(up->second.comm)) break;
        hasTail = tailOf(root, p, tail);
    }
    js::Value out = js::Value::object().set("now", at).set("jobs", list).set("hasTail", hasTail).set("tail", tail);
    printf("%s\n", js::dump(out).c_str());
    return 0;
}

}  // namespace jobs
