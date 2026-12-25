// common.cpp — files, text, processes and sockets for the helper's parts.
#include "common.hpp"

#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

namespace helper {

std::string g_root;

double now() {
    timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

std::string env(const char* name, const std::string& def) {
    const char* v = getenv(name);
    if (v && *v) return std::string(v);
    // A session started under the shell's earlier names (ROADMAP 75) carries REVISH_* or ZAIAC_* still. Never in a test
    // (ZORIA_TEST), and a folder only when it is inside $HOME: a test that copies the real session's environment and
    // gives itself another home must not reach the real configuration through the old name.
    const char* test = getenv("ZORIA_TEST");
    if (strncmp(name, "ZORIA_", 6) == 0 && !(test && *test)) {
        const std::string n = name + 6;
        const bool folder = n.size() > 5 && n.compare(n.size() - 5, 5, "_HOME") == 0;
        const char* home = getenv("HOME");
        for (const char* was : {"REVISH_", "ZAIAC_"}) {
            v = getenv((was + n).c_str());
            if (!v || !*v) continue;
            if (folder && !(home && *home && strncmp(v, home, strlen(home)) == 0 && (v[strlen(home)] == '/' || v[strlen(home)] == 0))) continue;
            return std::string(v);
        }
    }
    return def;
}

bool readFile(const std::string& path, std::string& out) {
    int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    out.clear();
    char buf[65536];
    for (;;) {
        ssize_t n = read(fd, buf, sizeof buf);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        out.append(buf, size_t(n));
    }
    close(fd);
    return true;
}

std::string readFile(const std::string& path) {
    std::string out;
    readFile(path, out);
    return out;
}

std::string readStdin() {
    std::string out;
    char buf[65536];
    for (;;) {
        ssize_t n = read(0, buf, sizeof buf);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        out.append(buf, size_t(n));
    }
    return out;
}

bool makeDirs(const std::string& path) {
    if (path.empty()) return false;
    std::string cur;
    for (auto& part : split(path, '/')) {
        if (part.empty()) { if (cur.empty()) cur = "/"; continue; }
        cur += (cur.empty() || cur.back() == '/' ? "" : "/") + part;
        if (mkdir(cur.c_str(), 0755) != 0 && errno != EEXIST) return false;
    }
    return true;
}

bool writeFileAtomic(const std::string& path, const std::string& content) {
    auto slash = path.rfind('/');
    if (slash != std::string::npos) makeDirs(path.substr(0, slash));
    std::string tmp = path + "." + std::to_string(getpid()) + ".tmp";          // two writers at once never share it
    int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) return false;
    bool ok = sendAll(fd, content);
    close(fd);
    if (ok && rename(tmp.c_str(), path.c_str()) == 0) return true;
    unlink(tmp.c_str());
    return false;
}

std::string sbin(const std::string& name) {
    for (auto& d : split(env("PATH"), ':')) if (!d.empty() && exists(d + "/" + name)) return name;
    for (auto d : {"/sbin/", "/usr/sbin/"}) if (exists(d + name)) return d + name;
    return name;
}
bool systemd() {
    const std::string said = env("ZORIA_INIT");
    return said.empty() ? exists("/run/systemd/system") : said == "systemd";
}
std::vector<std::string> power(const std::string& what) { return {systemd() ? "systemctl" : "loginctl", what}; }
bool exists(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

std::vector<std::string> listDir(const std::string& path) {
    std::vector<std::string> out;
    DIR* d = opendir(path.c_str());
    if (!d) return out;
    while (dirent* e = readdir(d)) {
        if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) out.emplace_back(e->d_name);
    }
    closedir(d);
    return out;
}

std::vector<std::string> splitWs(const std::string& s) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && isspace((unsigned char)s[i])) i++;
        size_t j = i;
        while (j < s.size() && !isspace((unsigned char)s[j])) j++;
        if (j > i) out.push_back(s.substr(i, j - i));
        i = j;
    }
    return out;
}

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    size_t start = 0;
    for (;;) {
        size_t p = s.find(sep, start);
        out.push_back(s.substr(start, p == std::string::npos ? std::string::npos : p - start));
        if (p == std::string::npos) break;
        start = p + 1;
    }
    return out;
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && isspace((unsigned char)s[a])) a++;
    while (b > a && isspace((unsigned char)s[b - 1])) b--;
    return s.substr(a, b - a);
}

bool startsWith(const std::string& s, const std::string& p) { return s.compare(0, p.size(), p) == 0; }
bool endsWith(const std::string& s, const std::string& p) { return s.size() >= p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0; }
std::string lower(std::string s) { for (auto& c : s) c = char(tolower((unsigned char)c)); return s; }
std::string baseName(const std::string& path) { auto p = path.find_last_of("/\\"); return p == std::string::npos ? path : path.substr(p + 1); }

std::string shellQuote(const std::string& s) {
    if (s.empty()) return "''";
    bool safe = true;
    for (unsigned char c : s)
        if (!(isalnum(c) || strchr("@%+=:,./-_", c))) { safe = false; break; }
    if (safe) return s;
    std::string out = "'";
    for (char c : s) out += c == '\'' ? std::string("'\"'\"'") : std::string(1, c);
    return out + "'";
}

std::string shellJoin(const std::vector<std::string>& argv) {
    std::string out;
    for (size_t i = 0; i < argv.size(); i++) out += (i ? " " : "") + shellQuote(argv[i]);
    return out;
}

static char** cargv(const std::vector<std::string>& argv, std::vector<char*>& keep) {
    keep.clear();
    for (auto& a : argv) keep.push_back(const_cast<char*>(a.c_str()));
    keep.push_back(nullptr);
    return keep.data();
}

std::string run(const std::vector<std::string>& argv, int timeoutMs, int* status) {
    if (status) *status = -1;
    if (argv.empty()) return "";
    int pipefd[2];
    if (pipe2(pipefd, O_CLOEXEC) != 0) return "";
    std::vector<char*> keep;
    char** args = cargv(argv, keep);
    pid_t pid = fork();
    if (pid < 0) { close(pipefd[0]); close(pipefd[1]); return ""; }
    if (pid == 0) {
        dup2(pipefd[1], 1);
        int devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) { dup2(devnull, 0); dup2(devnull, 2); }
        execvp(args[0], args);
        _exit(127);
    }
    close(pipefd[1]);
    std::string out;
    char buf[65536];
    double end = now() + timeoutMs / 1000.0;
    for (;;) {
        int left = int((end - now()) * 1000);
        if (left <= 0) { kill(pid, SIGKILL); break; }
        pollfd p{pipefd[0], POLLIN, 0};
        int r = poll(&p, 1, left);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) { kill(pid, SIGKILL); break; }
        ssize_t n = read(pipefd[0], buf, sizeof buf);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        out.append(buf, size_t(n));
    }
    close(pipefd[0]);
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    if (status) *status = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    return out;
}

int spawn(const std::vector<std::string>& argv, bool detached) {
    if (argv.empty()) return -1;
    std::vector<char*> keep;
    char** args = cargv(argv, keep);
    pid_t pid = fork();
    if (pid == 0) {
        setsid();
        if (detached) {                     // nobody waits on our pipes for it (a caller capturing our output would)
            int devnull = open("/dev/null", O_RDWR);
            if (devnull >= 0) { dup2(devnull, 0); dup2(devnull, 1); dup2(devnull, 2); if (devnull > 2) close(devnull); }
        }
        execvp(args[0], args);
        _exit(127);
    }
    return pid;
}

bool waitInput(int fd, int ms) {
    pollfd p[2] = {{fd, POLLIN, 0}, {STDOUT_FILENO, 0, 0}};
    while (true) {
        int n = poll(p, 2, ms);
        if (n < 0 && errno == EINTR) continue;
        if (p[1].revents & (POLLERR | POLLHUP | POLLNVAL)) _exit(0);
        return n > 0;
    }
}

int connectUnix(const std::string& path) {
    if (path.empty() || path.size() >= sizeof(sockaddr_un::sun_path)) return -1;
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    memcpy(addr.sun_path, path.c_str(), path.size());
    if (connect(fd, (sockaddr*)&addr, sizeof addr) != 0) { close(fd); return -1; }
    return fd;
}

bool sendAll(int fd, const std::string& data) {
    size_t off = 0;
    while (off < data.size()) {
        ssize_t n = write(fd, data.data() + off, data.size() - off);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        off += size_t(n);
    }
    return true;
}

bool recvExact(int fd, std::string& out, size_t n) {
    out.resize(n);
    size_t off = 0;
    while (off < n) {
        ssize_t r = read(fd, &out[off], n - off);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return false;
        off += size_t(r);
    }
    return true;
}

std::string recvAll(int fd) {
    std::string out;
    char buf[65536];
    for (;;) {
        ssize_t n = read(fd, buf, sizeof buf);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        out.append(buf, size_t(n));
    }
    return out;
}

std::vector<std::pair<std::string, std::vector<std::pair<std::string, std::string>>>> readIni(const std::string& text) {
    std::vector<std::pair<std::string, std::vector<std::pair<std::string, std::string>>>> out;
    for (auto& raw : split(text, '\n')) {
        std::string line = trim(raw);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        if (line[0] == '[' && line.back() == ']') { out.push_back({line.substr(1, line.size() - 2), {}}); continue; }
        auto eq = line.find('=');
        if (eq == std::string::npos || out.empty()) continue;
        std::string k = trim(line.substr(0, eq)), v = trim(line.substr(eq + 1));
        auto& sec = out.back().second;
        bool replaced = false;
        for (auto& kv : sec) if (kv.first == k) { kv.second = v; replaced = true; }
        if (!replaced) sec.push_back({k, v});
    }
    return out;
}

std::string iniGet(const std::vector<std::pair<std::string, std::vector<std::pair<std::string, std::string>>>>& ini,
                   const std::string& section, const std::string& key, const std::string& def) {
    for (auto& [name, kvs] : ini)
        if (name == section)
            for (auto& [k, v] : kvs) if (k == key) return v;
    return def;
}

void iniSet(Ini& ini, const std::string& section, const std::string& key, const std::string& value) {
    for (auto& [name, kvs] : ini)
        if (name == section) {
            for (auto& kv : kvs) if (kv.first == key) { kv.second = value; return; }
            kvs.push_back({key, value});
            return;
        }
    ini.push_back({section, {{key, value}}});
}

std::string writeIni(const Ini& ini, bool spaced) {
    std::string out;
    for (auto& [name, kvs] : ini) {
        out += "[" + name + "]\n";
        for (auto& [k, v] : kvs) out += k + (spaced ? " = " : "=") + v + "\n";
        out += "\n";
    }
    return out;
}

std::vector<std::string> iconRoots() {
    std::vector<std::string> out = {env("XDG_DATA_HOME", env("HOME") + "/.local/share") + "/icons", env("HOME") + "/.icons"};
    for (auto& d : split(env("XDG_DATA_DIRS", "/usr/local/share:/usr/share"), ':')) if (!d.empty()) out.push_back(d + "/icons");
    return out;
}

std::string stateHome() { return env("XDG_STATE_HOME", env("HOME") + "/.local/state"); }
std::string configHome() { return env("ZORIA_BASE_CONFIG_HOME", env("XDG_CONFIG_HOME", env("HOME") + "/.config")); }

}  // namespace helper
