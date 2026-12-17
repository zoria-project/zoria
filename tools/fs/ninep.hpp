// 9P2000 over a pair of file descriptors. One session, no listener, no authentication layer.
// A desktop view and a separate, explicitly published directory never share a connection.
#pragma once
#include "../helper/json.hpp"
#include <algorithm>
#include <poll.h>
#include <cerrno>
#include <csignal>
#include <cstdint>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <functional>
#include <iostream>
#include <linux/openat2.h>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace ninep {
using std::string;
using Error = std::runtime_error;
constexpr uint32_t MaxMessage = 65536, NoFid = UINT32_MAX;
constexpr uint16_t NoTag = UINT16_MAX;
enum Type {
    Version = 100,
    Auth = 102,
    Attach = 104,
    Rerror = 107,
    Flush = 108,
    Walk = 110,
    Open = 112,
    Read = 116,
    Write = 118,
    Clunk = 120,
    Stat = 124
};

struct Bytes {
    string data;
    size_t pos = 0;
    size_t left() const { return data.size() - pos; }
    string take(size_t n) {
        if (n > left()) throw Error("short 9P message");
        pos += n;
        return data.substr(pos - n, n);
    }
    uint64_t get(unsigned n) {
        if (n > left()) throw Error("short 9P integer");
        uint64_t x = 0;
        for (unsigned i = 0; i < n; ++i)
            x |= uint64_t(uint8_t(data[pos++])) << (8 * i);
        return x;
    }
    string text() { return take(get(2)); }
    void end() const {
        if (left()) throw Error("unexpected 9P data");
    }
    Bytes& put(uint64_t x, unsigned n) {
        for (unsigned i = 0; i < n; ++i)
            data += char(x >> (8 * i));
        return *this;
    }
    Bytes& text(const string& s) {
        if (s.size() > UINT16_MAX) throw Error("9P string too long");
        put(s.size(), 2);
        data += s;
        return *this;
    }
};

inline bool receive(int fd, char* p, size_t n) {
    size_t done = 0;
    while (done < n) {
        ssize_t got = read(fd, p + done, n - done);
        if (got < 0 && errno == EINTR) continue;
        if (got == 0 && !done) return false;
        if (got <= 0) throw Error("incomplete 9P frame");
        done += got;
    }
    return true;
}

struct Wire {
    int in, out;
    uint32_t limit = MaxMessage;
    bool next(Bytes& b) const {
        Bytes header{string(4, 0)};
        if (!receive(in, header.data.data(), 4)) return false;
        auto size = header.get(4);
        if (size < 7 || size > limit) throw Error("invalid 9P frame size");
        b = Bytes{string(size - 4, 0)};
        if (!receive(in, b.data.data(), size - 4)) throw Error("missing 9P frame");
        return true;
    }
    void send(unsigned type, unsigned tag, const Bytes& body) const {
        if (body.data.size() + 7 > limit) throw Error("9P reply too large");
        Bytes b;
        b.put(body.data.size() + 7, 4).put(type, 1).put(tag, 2);
        b.data += body.data;
        while (b.left()) {
            ssize_t n = write(out, b.data.data() + b.pos, b.left());
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) throw Error("9P write failed");
            b.pos += n;
        }
    }
};

struct Fd {
    int fd;
    explicit Fd(int n = -1) : fd(n) {}
    Fd(const Fd&) = delete;
    Fd(Fd&& other) noexcept : fd(other.fd) { other.fd = -1; }
    ~Fd() {
        if (fd >= 0) close(fd);
    }
};
struct Fid {
    string path;
    Fd file;
    string entries;
    size_t offset = 0;
    bool directory = false, writable = false, written = false;
};

inline bool component(const string& name) {
    return !name.empty() && name.size() <= 255 && name != "." && name != ".." &&
           name.find('/') == string::npos && name.find('\0') == string::npos;
}
inline string child(const string& parent, const string& name) {
    if (!component(name)) throw Error("bad file name");
    return parent.empty() ? name : parent + "/" + name;
}

inline void qid(Bytes& b, const struct stat& st) {
    b.put(S_ISDIR(st.st_mode) ? 128 : 0, 1).put(0, 4).put(st.st_ino, 8);
}
inline bool identifier(const string& key) {
    return !key.empty() && key.size() <= 64 &&
           key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == string::npos;
}
inline bool controlPath(const string& path) {
    if (path == "workspace" || path == "media/ctl" || path == "audio/ctl") return true;
    return path.size() > 11 && path.compare(0, 7, "panels/") == 0 &&
           path.compare(path.size() - 4, 4, "/ctl") == 0 && identifier(path.substr(7, path.size() - 11));
}
inline void validateAction(const string& path, const string& value) {
    if (!controlPath(path)) throw Error("not a desktop control: " + path);
    if (path == "workspace") {
        if (value.empty() || value.size() > 3 || value[0] == '0' ||
            value.find_first_not_of("0123456789") != string::npos) throw Error("expected workspace 1..999");
    } else if (path == "media/ctl") {
        if (value != "play" && value != "pause" && value != "next" && value != "prev" && value != "toggle")
            throw Error("unknown media command");
    } else if (path == "audio/ctl") {
        if (value == "mute" || value == "unmute" || value == "toggle") return;
        if (value.size() > 7 && value.compare(0, 7, "volume ") == 0) {
            const string num = value.substr(7);
            if (!num.empty() && num.size() <= 3 && num.find_first_not_of("0123456789") == string::npos && std::stoi(num) <= 100)
                return;
        }
        throw Error("expected mute, unmute, toggle or volume 0..100");
    } else if (value != "open" && value != "close") throw Error("expected open or close");
}

inline string record(const string& path, const struct stat& st, bool controls) {
    Bytes b;
    b.put(0, 2).put(0, 4);
    qid(b, st);
    bool dir = S_ISDIR(st.st_mode);
    b.put(dir ? (0x80000000U | 0555) : (controls && controlPath(path) ? 0644 : 0444), 4)
        .put(st.st_atime, 4)
        .put(st.st_mtime, 4)
        .put(dir ? 0 : st.st_size, 8);
    b.text(path.empty() ? "/" : path.substr(path.rfind('/') + 1)).text("zoria").text("zoria").text("");
    return Bytes{}.text(b.data).data;
}

struct Server {
    Wire wire;
    Fd root;
    bool desktop, controls, negotiated = false;
    std::map<uint32_t, Fid> fids;
    Server(Wire w, const string& path, bool desk, bool allow = false)
        : wire(w), root(open(path.c_str(), O_DIRECTORY | O_PATH | O_NOFOLLOW | O_CLOEXEC)), desktop(desk), controls(desk && allow) {
        if (root.fd < 0) throw Error("cannot open root: " + path + ": " + strerror(errno));
        struct stat here{}, systemRoot{};
        if (fstat(root.fd, &here) || stat("/", &systemRoot) ||
            (here.st_ino == systemRoot.st_ino && here.st_dev == systemRoot.st_dev))
            throw Error("refusing to export system root");
    }
    // Resolve from the pinned root for each walk and open, including after a rename.
    Fd lookup(const string& path, struct stat& st) const {
        if (desktop) {
            static const std::vector<string> visible = {"README", "events", "preset", "workspace", "win",    "panels",
                                                        "pins",   "tasks",  "media",  "audio",     "timers", "downloads",
                                                        "peers",  "wires"};
            auto top = path.substr(0, path.find('/'));
            // what 9P can export to another machine; desktop.md, clip, alerts, sonar, strata, nox and locket carry
            // notification text, the clipboard or the network and are read through the local mount only
            if (!path.empty() && std::find(visible.begin(), visible.end(), top) == visible.end())
                throw Error("outside desktop view (local mount only): " + top);
            if (top == "wires" && path != "wires" && path != "wires/status") throw Error("wires: only status is shared");
            if (top == "peers" && path != "peers" && path != "peers/index") throw Error("private peer");
            // This server answers one request at a time, and Tflush does not end a read in progress: a read that
            // waits would hold the whole session. Files that wait are not served; `events` is served as its
            // journal, events.log, which ends.
            if (top == "win" && path.size() > 6 && path.compare(path.size() - 6, 6, "/event") == 0)
                throw Error("waits: local mount only");
        }
        struct open_how how{};
        how.flags = O_PATH | O_CLOEXEC;
        how.resolve = RESOLVE_BENEATH | RESOLVE_NO_SYMLINKS | RESOLVE_NO_XDEV;
        Fd f(-1);
        if (desktop && path == "events")   // a tree from before events.log has only events, which then ends too
            f.fd = syscall(SYS_openat2, root.fd, "events.log", &how, sizeof how);
        if (f.fd < 0) f.fd = syscall(SYS_openat2, root.fd, path.empty() ? "." : path.c_str(), &how, sizeof how);
        if (f.fd < 0 || fstat(f.fd, &st) || !(S_ISDIR(st.st_mode) || S_ISREG(st.st_mode)))
            throw Error("file unavailable");
        return f;
    }
    void start(Fid& f, Bytes& out, bool writing) {
        if (f.file.fd >= 0) throw Error("already open");
        struct stat st{};
        auto pin = lookup(f.path, st);
        if (writing) {
            if (!controls || !controlPath(f.path) || !S_ISREG(st.st_mode) || st.st_nlink != 1)
                throw Error("read only");
            f.writable = true;
            f.file.fd = pin.fd;
            pin.fd = -1;
            qid(out, st);
            out.put(std::min<uint32_t>(64, wire.limit - 24), 4);
            return;
        }
        // Reopen the exact inode only after rejecting special files.
        Fd file(open(("/proc/self/fd/" + std::to_string(pin.fd)).c_str(), O_RDONLY | O_CLOEXEC));
        if (file.fd < 0) throw Error("cannot open file");
        f.directory = S_ISDIR(st.st_mode);
        if (f.directory) {
            size_t budget = 8 * 1024 * 1024;
            for (const auto& pair : fids)
                budget -= pair.second.entries.size();
            std::unique_ptr<DIR, int (*)(DIR*)> dir(fdopendir(file.fd), closedir);
            if (!dir) throw Error("cannot open directory");
            file.fd = -1;
            string entries;
            for (;;) {
                errno = 0;
                auto* item = readdir(dir.get());
                if (!item) {
                    if (errno) throw Error("directory read failed");
                    break;
                }
                if (!component(item->d_name)) continue;
                auto path = child(f.path, item->d_name);
                struct stat entry{};
                try {
                    lookup(path, entry);
                } catch (const Error&) {
                    continue;
                }
                entries += record(path, entry, controls);
                if (entries.size() > budget) throw Error("directory snapshot limit exceeded");
            }
            f.file.fd = dup(dirfd(dir.get()));
            if (f.file.fd < 0) throw Error("too many open files");
            f.entries = std::move(entries);
        } else {
            f.file.fd = file.fd;
            file.fd = -1;
        }
        qid(out, st);
        out.put(wire.limit - 24, 4);
    }
    static string readData(Fid& f, uint64_t offset, size_t count) {
        if (f.file.fd < 0) throw Error("fid not open");
        if (!f.directory) {
            if (offset > INT64_MAX) throw Error("invalid offset");
            string data(count, 0);
            ssize_t n;
            do {
                n = pread(f.file.fd, data.data(), count, offset);
            } while (n < 0 && errno == EINTR);
            if (n < 0) throw Error("file read failed");
            data.resize(n);
            return data;
        }
        if (offset && offset != f.offset) throw Error("invalid directory offset");
        size_t end = offset;
        while (end < f.entries.size()) {
            size_t len = 2 + uint8_t(f.entries[end]) + 256 * uint8_t(f.entries[end + 1]);
            if (end + len - offset > count) {
                if (end == offset && count) throw Error("directory read too small");
                break;
            }
            end += len;
        }
        f.offset = end;
        return f.entries.substr(offset, end - offset);
    }
    Bytes request(unsigned type, Bytes& in) {
        Bytes out;
        if (type == Version) {
            uint32_t size = in.get(4);
            auto version = in.text();
            in.end();
            if (size < 256) throw Error("msize too small");
            wire.limit = std::min(size, MaxMessage);
            fids.clear();
            negotiated = version.rfind("9P2000", 0) == 0;
            out.put(wire.limit, 4).text(negotiated ? "9P2000" : "unknown");
            return out;
        }
        if (!negotiated) throw Error("version required");
        if (type == Auth) throw Error("authentication not required");
        if (type == Flush) {
            in.get(2);
            in.end();
            return out;
        }
        uint32_t id = in.get(4);
        auto it = fids.find(id);
        struct stat st{};
        if (type == Attach) {
            if (id == NoFid || it != fids.end() || fids.size() >= 128) throw Error("invalid or busy fid");
            if (in.get(4) != NoFid) throw Error("unexpected auth fid");
            in.text();
            auto tree = in.text();
            in.end();
            if (!tree.empty() && tree != "/") throw Error("unknown tree");
            lookup("", st);
            fids.try_emplace(id);
            qid(out, st);
            return out;
        }
        if (it == fids.end()) throw Error("unknown fid");
        auto& f = it->second;
        if (type == Walk) {
            uint32_t target = in.get(4);
            unsigned count = in.get(2);
            if (count > 16 || f.file.fd >= 0 || target == NoFid ||
                (target != id && (fids.count(target) || fids.size() >= 128)))
                throw Error("invalid walk");
            std::vector<string> names;
            for (unsigned i = 0; i < count; ++i)
                names.push_back(in.text());
            in.end();
            string path = f.path;
            Bytes ids;
            unsigned done = 0;
            if (count) lookup(path, st);
            for (const auto& name : names) {
                try {
                    if (!S_ISDIR(st.st_mode)) throw Error("not a directory");
                    if (name == "..") {
                        auto slash = path.rfind('/');
                        path = slash == string::npos ? "" : path.substr(0, slash);
                    } else
                        path = child(path, name);
                    lookup(path, st);
                } catch (const Error&) {
                    if (!done) throw;
                    break;
                }
                qid(ids, st);
                ++done;
            }
            if (done == count) fids[target].path = path;
            out.put(done, 2).data += ids.data;
        } else if (type == Open) {
            unsigned mode = in.get(1);
            if (mode > 1) throw Error("unsupported open mode");
            in.end();
            start(f, out, mode == 1);
        } else if (type == Write) {
            if (!controls || !f.writable || f.written) throw Error("not open for one control write");
            if (in.get(8) != 0) throw Error("control offset must be zero");
            auto count = in.get(4);
            if (!count || count > 64) throw Error("invalid control length");
            auto value = in.take(count);
            in.end();
            if (value.back() == '\n') value.pop_back();
            validateAction(f.path, value);
            // Do not truncate on Topen or on malformed requests. Close before Rwrite:
            // the FUSE daemon consumes a complete control message on release.
            f.written = true;
            Fd target(open(("/proc/self/fd/" + std::to_string(f.file.fd)).c_str(), O_WRONLY | O_CLOEXEC | O_TRUNC));
            if (target.fd < 0) throw Error("control unavailable");
            ssize_t n;
            do { n = write(target.fd, value.data(), value.size()); } while (n < 0 && errno == EINTR);
            if (n != ssize_t(value.size())) throw Error("control write failed");
            int fd = target.fd;
            target.fd = -1;
            if (close(fd)) throw Error("control close failed");
            out.put(count, 4);
        } else if (type == Read) {
            auto offset = in.get(8);
            auto count = std::min<uint32_t>(in.get(4), wire.limit - 11);
            in.end();
            auto data = readData(f, offset, count);
            out.put(data.size(), 4).data += data;
        } else if (type == Stat) {
            in.end();
            lookup(f.path, st);
            out.text(record(f.path, st, controls));
        } else if (type == Clunk) {
            in.end();
            fids.erase(it);
        } else
            throw Error("unsupported operation on read-only tree");
        return out;
    }
    void run() {
        Bytes in;
        while (wire.next(in)) {
            unsigned type = in.get(1), tag = in.get(2);
            try {
                auto reply = request(type, in);
                wire.send(type + 1, tag, reply);
            } catch (const Error& e) {
                wire.send(Rerror, tag, Bytes{}.text(e.what()));
            }
        }
    }
};

// A small sequential client, also used for local reads so the same protocol is exercised offline.
struct Client {
    Wire wire;
    Bytes call(unsigned type, const Bytes& body) {
        unsigned tag = type == Version ? NoTag : 1;
        wire.send(type, tag, body);
        Bytes reply;
        if (!wire.next(reply)) throw Error("9P server disconnected");
        auto kind = reply.get(1);
        if (reply.get(2) != tag) throw Error("wrong 9P tag");
        if (kind == Rerror) throw Error(reply.text());
        if (kind != type + 1) throw Error("wrong 9P response");
        return reply;
    }
    void connect() {
        auto version = call(Version, Bytes{}.put(MaxMessage, 4).text("9P2000"));
        auto size = version.get(4);
        if (size < 256 || size > MaxMessage || version.text() != "9P2000")
            throw Error("unsupported 9P version");
        wire.limit = size;
    }
    void walk(const string& path) {
        call(Attach, Bytes{}.put(1, 4).put(NoFid, 4).text("zoria").text(""));
        std::istringstream parts(path);
        string name;
        while (std::getline(parts, name, '/')) {
            if (name.empty() || name == ".") continue;
            if (!component(name)) throw Error("bad path");
            auto walked = call(Walk, Bytes{}.put(1, 4).put(1, 4).put(1, 2).text(name));
            if (walked.get(2) != 1) throw Error("walk failed");
        }
    }
    void control(const string& path, const string& value) {
        validateAction(path, value);
        walk(path);
        call(Open, Bytes{}.put(1, 4).put(1, 1));
        Bytes body;
        body.put(1, 4).put(0, 8).put(value.size(), 4);
        body.data += value;
        auto reply = call(Write, body);
        if (reply.get(4) != value.size()) throw Error("short control acknowledgement");
        reply.end();
        call(Clunk, Bytes{}.put(1, 4));
    }
    void fetch(const string& path, bool listing, std::ostream& output) {
        walk(path);
        auto opened = call(Open, Bytes{}.put(1, 4).put(0, 1));
        if (bool(opened.get(1) & 128) != listing) throw Error(listing ? "not a directory" : "not a file");
        opened.take(12);
        auto unit = opened.get(4);
        uint32_t count = wire.limit - 24;
        if (unit && unit < count) count = unit;
        uint64_t offset = 0;
        for (;;) {
            auto data = call(Read, Bytes{}.put(1, 4).put(offset, 8).put(count, 4));
            auto n = data.get(4);
            if (n != data.left() || n > count) throw Error("bad read size");
            if (!n) break;
            offset += n;
            if (listing) {
                while (data.left()) {
                    Bytes entry{data.text()};
                    entry.take(6);
                    bool dir = entry.get(1) & 128;
                    entry.take(32);
                    string label = entry.text();
                    for (auto& ch : label)
                        if (uint8_t(ch) < 32 || ch == 127) ch = '?';
                    output << label << (dir ? "/\n" : "\n");
                }
            } else
                output.write(data.data.data() + data.pos, n);
            if (!output) throw Error("output failed");
        }
        call(Clunk, Bytes{}.put(1, 4));
    }
    // Polls the journal over one persistent 9P connection: the 9P server is sequential and serves `events` as
    // events.log, which ends. On the local mount, `cat events` itself waits.
    void watch(const string& topic, const std::function<void(const js::Value&)>& match = {}, bool preview = false) {
        if (!topic.empty() && topic != "preset" && topic != "workspace" && topic != "focus" &&
            topic != "panel" && topic != "sonar" && topic != "audio" && topic != "timer" && topic != "tasks")
            throw Error("unknown event topic");
        long long cursor = 0;
        bool initial = true;
        string previous;
        for (;;) {
            if (!initial) {
                pollfd sink{STDOUT_FILENO, 0, 0};
                int ready = poll(&sink, 1, 500);
                if (ready > 0) return;
                if (ready < 0 && errno != EINTR) throw Error("event wait failed");
            }
            std::ostringstream snapshot;
            fetch("events", false, snapshot);
            // The bounded journal is usually identical between polls.
            auto bytes = snapshot.str();
            if (!initial && previous == bytes) continue;
            // Find the last complete record from the previous snapshot, even
            // when the bounded journal has rotated. A gap falls back to a scan.
            size_t start = 0;
            if (previous.size() > 1 && previous.back() == '\n') {
                const auto last = previous.rfind('\n', previous.size() - 2);
                const auto tail = previous.substr(last == string::npos ? 0 : last + 1);
                const auto pos = bytes.rfind(tail);
                if (pos != string::npos && (!pos || bytes[pos - 1] == '\n')) start = pos + tail.size();
            }
            previous = std::move(bytes);
            std::istringstream lines(previous.substr(start));
            string line;
            while (std::getline(lines, line)) {
                bool ok = false;
                auto event = js::parse(line, &ok);
                auto seq = event["seq"].integer(0);
                if (!ok || seq < 1) throw Error("invalid desktop event");
                if (seq <= cursor) continue;
                if (!initial && seq > cursor + 1) std::cerr << "zoria: missed " << seq - cursor - 1 << " events\n";
                cursor = seq;
                if ((!initial || preview) && (topic.empty() || event["topic"].str() == topic)) {
                    if (match) match(event);
                    else std::cout << line << std::endl;
                    if (!std::cout) return;
                }
            }
            if (preview) return;
            initial = false;
        }
    }
};

inline int command(const string& root, bool desktop, const std::vector<string>& args,
                   const std::function<void(Client&)>& automation = {}) {
    signal(SIGPIPE, SIG_IGN);
    try {
        bool writableServer = desktop && args.size() == 2 && args[0] == "serve" && args[1] == "--controls";
        if (writableServer || (args.size() == 1 && args[0] == "serve")) {
            if (isatty(STDIN_FILENO)) throw Error("serve expects a binary 9P client on stdin");
            Server({0, 1}, root, desktop, writableServer).run();
            return 0;
        }
        size_t i = 0;
        string host;
        if (!desktop && args.size() >= 2 && args[0] == "--host") {
            host = args[1];
            if (host.empty() || host[0] == '-' ||
                host.find_first_not_of(
                    "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_.-@:") != string::npos)
                throw Error("invalid SSH host");
            i = 2;
        }
        bool watch = desktop && !args.empty() && args[0] == "watch";
        bool writing = desktop && args.size() == 3 && args[0] == "write";
        if (!automation && !writing && (i >= args.size() || (!watch && args[i] != "ls" && args[i] != "cat") || args.size() > i + 2 ||
            (args[i] == "cat" && args.size() != i + 2)))
            throw Error(desktop ? "expected serve [--controls], ls [PATH], cat PATH, write PATH VALUE or watch [TOPIC]" : "expected serve, ls [PATH] or cat PATH");
        int sockets[2];
        if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sockets)) throw Error(strerror(errno));
        Fd client(sockets[0]), server(sockets[1]);
        auto pid = fork();
        if (pid < 0) throw Error(strerror(errno));
        if (pid == 0) {
            close(client.fd);
            if (!host.empty()) {
                if (dup2(server.fd, 0) < 0 || dup2(server.fd, 1) < 0) _exit(1);
                execlp("ssh", "ssh", "-T", "--", host.c_str(), "\"$HOME/.local/bin/zoria\" drive serve",
                       nullptr);
                perror("ssh");
                _exit(1);
            }
            try {
                Server({server.fd, server.fd}, root, desktop, writing || bool(automation)).run();
            } catch (const Error& e) {
                std::cerr << "9P: " << e.what() << '\n';
                _exit(1);
            }
            _exit(0);
        }
        close(server.fd);
        server.fd = -1;
        auto finish = [&]() {
            // Release the last client descriptor before waiting for the server to see EOF.
            close(client.fd);
            client.fd = -1;
            int status = 0;
            while (waitpid(pid, &status, 0) < 0)
                if (errno != EINTR) return false;
            return WIFEXITED(status) && WEXITSTATUS(status) == 0;
        };
        try {
            Client reader{{client.fd, client.fd}};
            reader.connect();
            auto arg = args.size() > i + 1 ? args[i + 1] : "";
            if (automation) automation(reader);
            else if (writing) {
                reader.control(arg, args[2]);
                std::cout << js::dump(js::Value::object().set("accepted", true).set("path", arg).set("value", args[2])) << '\n';
            } else if (watch) reader.watch(arg);
            else reader.fetch(arg, args[i] == "ls", std::cout);
        } catch (...) {
            finish();
            throw;
        }
        if (!finish()) throw Error("9P server failed");
        return 0;
    } catch (const Error& e) {
        std::cerr << "zoria: " << e.what() << '\n';
        return 1;
    }
}
} // namespace ninep
