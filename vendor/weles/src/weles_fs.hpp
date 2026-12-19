// SPDX-License-Identifier: MPL-2.0
// weles_fs.hpp — Weles's windows as files, the way acme serves /mnt/acme (ROADMAP 174). Built only with WELES_ZORIA.
//
//   $WELES_FS/                     $XDG_RUNTIME_DIR/weles/<pid>; weles/current leads to the instance used last
//     index                        one line per window: id, tag length, body length, isdir, dirty, tag
//     ctl                          write: open PATH[:LINE] | new
//     new                          opening it makes an empty window; reading gives its id
//     focus                        the current window's id; write an id to bring that window up
//     log                          window events, one line each ("ID new|del|focus|put|get NAME"); reads wait
//     <id>/body                    the text; > replaces it, >> appends
//     <id>/tag                     name and commands, read-only
//     <id>/addr                    write an address (#n  n  $  .  /re/  ?re?  and a1,a2); read "q0 q1"
//     <id>/data  <id>/xdata        text from addr to the end / within addr; a write replaces addr's text
//     <id>/ctl                     read the status line; write put get clean dirty show del delete undo redo
//                                  dot=addr addr=dot name PATH
//     <id>/event                   acme's events, "c1c2q0 q1 flag n text"; reads wait; while it is open, STYX hands
//                                  X (Ctrl+Enter, the STYX menu's first entry) to the reader, who writes the line back for the default
//
// Positions count Qt characters (UTF-16 units): the same as runes unless the text has characters outside the BMP.
//
// The FUSE loop runs on its own threads. Every look at a window goes to the GUI thread and waits at most two seconds:
// Weles reading its own mount, or a modal dialog that never ends, gives the reader EIO instead of a hang.
#pragma once
#define FUSE_USE_VERSION 312
#include <fuse.h>
#include <QByteArray>
#include <QMetaObject>
#include <QObject>
#include <QString>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>
#include <cerrno>
#include <csignal>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

namespace welesfs {

// What the editor answers; every function runs on the GUI thread.
struct Host {
    std::function<std::vector<int>()> ids;
    // Read FILE of window ID (0: the root's files). Returns false and sets err (a negative errno) on failure.
    std::function<bool(int id, const std::string &file, QByteArray &out, int &err)> read;
    // Write DATA to FILE of window ID. replace: opened with O_TRUNC. Returns 0 or a negative errno; why goes to stderr.
    std::function<int(int id, const std::string &file, const QByteArray &data, bool replace)> write;
    std::function<int()> newWindow;   // a window's id, or a negative errno
};

static const char *const kRootFiles[] = {"index", "ctl", "new", "focus", "log"};
static const char *const kWinFiles[] = {"body", "tag", "addr", "data", "xdata", "ctl", "event"};

inline bool isRootFile(const std::string &f) {
    for (auto n : kRootFiles) if (f == n) return true;
    return false;
}
inline bool isWinFile(const std::string &f) {
    for (auto n : kWinFiles) if (f == n) return true;
    return false;
}
// Files whose writes are commands, applied line by line as they arrive so a shell redirect sees the error.
inline bool isCommandFile(int id, const std::string &f) {
    return id == 0 ? (f == "ctl" || f == "focus") : (f == "ctl" || f == "addr" || f == "event");
}
inline mode_t modeOf(int id, const std::string &f) {
    if (id == 0) return f == "ctl" ? 0200 : f == "focus" ? 0600 : 0400;
    return f == "tag" ? 0400 : 0600;
}

class Server {
public:
    Server(QObject *gui, Host host) : gui_(gui), host_(std::move(host)) { self() = this; }
    ~Server() { stop(); if (self() == this) self() = nullptr; }

    std::string mountDir() const { return mount_; }
    bool running() const { return f_ != nullptr; }

    // Mount at DIR and serve. Returns an empty string or why it could not.
    std::string start(const std::string &dir) {
        if (f_) return {};
        struct stat st{};
        if (lstat(dir.c_str(), &st) != 0 && errno == ENOTCONN) unmountStale(dir);
        if (mkdir(dir.c_str(), 0700) != 0 && errno != EEXIST) return "cannot create " + dir + ": " + strerror(errno);
        static fuse_operations ops = makeOps();
        std::vector<std::string> args = {"weles", "-o", "fsname=weles,subtype=weles,default_permissions,auto_unmount"};
        std::vector<char *> argv;
        for (auto &a : args) argv.push_back(a.data());
        fuse_args fa = FUSE_ARGS_INIT(int(argv.size()), argv.data());
        f_ = fuse_new(&fa, &ops, sizeof(ops), this);
        fuse_opt_free_args(&fa);
        if (!f_) return "fuse_new failed";
        if (fuse_mount(f_, dir.c_str()) != 0) {
            fuse_destroy(f_);
            f_ = nullptr;
            return "cannot mount " + dir;
        }
        mount_ = dir;
        stopping_ = false;
        loop_ = std::thread([this] {
            sigset_t all;   // signals belong to the GUI thread
            sigfillset(&all);
            pthread_sigmask(SIG_BLOCK, &all, nullptr);
            fuse_loop_config *cfg = fuse_loop_cfg_create();
            fuse_loop_cfg_set_clone_fd(cfg, 0);
            fuse_loop_cfg_set_max_threads(cfg, 16);
            fuse_loop_mt(f_, cfg);
            fuse_loop_cfg_destroy(cfg);
        });
        return {};
    }

    void stop() {
        if (!f_) return;
        stopping_ = true;
        { std::lock_guard<std::mutex> lk(m_); }
        cv_.notify_all();
        fuse_exit(f_);
        fuse_unmount(f_);           // the workers' reads of /dev/fuse end, and so does the loop
        if (loop_.joinable()) loop_.join();
        fuse_destroy(f_);
        f_ = nullptr;
        rmdir(mount_.c_str());
    }

    // ---- what the editor tells the readers (any thread) ---------------------------------------------------------
    bool reading(int id) {
        std::lock_guard<std::mutex> lk(m_);
        auto it = wins_.find(id);
        return it != wins_.end() && it->second.reader;
    }
    void event(int id, const std::string &line) {
        {
            std::lock_guard<std::mutex> lk(m_);
            auto it = wins_.find(id);
            if (it == wins_.end() || !it->second.reader) return;
            if (it->second.queue.size() > 4096) it->second.queue.pop_front();   // a reader that stopped reading
            it->second.queue.push_back(line);
        }
        cv_.notify_all();
    }
    void log(const std::string &line) {
        {
            std::lock_guard<std::mutex> lk(m_);
            log_.push_back({++logSeq_, line});
            if (log_.size() > 256) log_.pop_front();
        }
        cv_.notify_all();
    }
    void closed(int id) {   // a window went away: its event reader reads the end
        {
            std::lock_guard<std::mutex> lk(m_);
            if (auto it = wins_.find(id); it != wins_.end()) it->second.gone = true;
        }
        cv_.notify_all();
    }

private:
    struct Win { bool reader = false, gone = false; std::deque<std::string> queue; };
    struct Handle {
        int id = 0;
        std::string file;
        QByteArray content, pending;
        bool loaded = false, replace = false, wrote = false, flushed = false;
        uint64_t logSeq = 0;
        std::string partial;   // an event line not yet whole
    };

    QObject *gui_;
    Host host_;
    fuse *f_ = nullptr;
    std::thread loop_;
    std::string mount_;
    std::atomic<bool> stopping_{false};
    std::mutex m_;
    std::condition_variable cv_;
    std::map<int, Win> wins_;
    std::deque<std::pair<uint64_t, std::string>> log_;
    uint64_t logSeq_ = 0;

    static Server *&self() { static Server *s = nullptr; return s; }
    static Server *me() { return static_cast<Server *>(fuse_get_context()->private_data); }

    template <class R> std::optional<R> onGui(std::function<R()> fn) {
        if (stopping_) return std::nullopt;
        auto promise = std::make_shared<std::promise<R>>();
        auto future = promise->get_future();
        QMetaObject::invokeMethod(gui_, [promise, fn] { promise->set_value(fn()); }, Qt::QueuedConnection);
        for (int i = 0; i < 40; ++i) {
            if (future.wait_for(std::chrono::milliseconds(50)) == std::future_status::ready) return future.get();
            if (stopping_) break;
        }
        return std::nullopt;
    }

    static void unmountStale(const std::string &dir) {
        pid_t pid = fork();
        if (pid == 0) {
            int devnull = ::open("/dev/null", O_RDWR);
            if (devnull >= 0) { dup2(devnull, 1); dup2(devnull, 2); }
            execlp("fusermount3", "fusermount3", "-uz", dir.c_str(), nullptr);
            _exit(127);
        }
        if (pid > 0) waitpid(pid, nullptr, 0);
    }

    // "/" → (0,""); "/index" → (0,"index"); "/3" → (3,""); "/3/body" → (3,"body"). False if no such name could be.
    static bool split(const char *path, int &id, std::string &file) {
        std::string p(path);
        id = 0;
        file.clear();
        if (p == "/") return true;
        auto rest = p.substr(1);
        auto slash = rest.find('/');
        auto first = rest.substr(0, slash);
        if (slash == std::string::npos && isRootFile(first)) { file = first; return true; }
        if (first.empty() || first.size() > 9 || first.find_first_not_of("0123456789") != std::string::npos || first[0] == '0')
            return false;
        id = std::stoi(first);
        if (slash == std::string::npos) return true;
        file = rest.substr(slash + 1);
        return isWinFile(file);
    }
    bool exists(int id) {
        if (id == 0) return true;
        auto ids = onGui<std::vector<int>>([this] { return host_.ids(); });
        if (!ids) return false;
        for (int i : *ids) if (i == id) return true;
        return false;
    }

    // ---- FUSE operations ---------------------------------------------------------------------------------------
    static fuse_operations makeOps() {
        fuse_operations o{};
        o.init = [](fuse_conn_info *conn, fuse_config *cfg) -> void * {
            cfg->direct_io = 1;            // sizes are not known ahead: read until a short read
            cfg->entry_timeout = cfg->attr_timeout = cfg->negative_timeout = 0;
            if (conn->capable & FUSE_CAP_ATOMIC_O_TRUNC) conn->want |= FUSE_CAP_ATOMIC_O_TRUNC;
            return fuse_get_context()->private_data;
        };
        o.getattr = [](const char *path, struct stat *st, fuse_file_info *) -> int {
            int id; std::string file;
            if (!split(path, id, file)) return -ENOENT;
            if (!me()->exists(id)) return -ENOENT;
            memset(st, 0, sizeof *st);
            st->st_uid = getuid();
            st->st_gid = getgid();
            st->st_mtime = st->st_ctime = st->st_atime = time(nullptr);
            if (file.empty()) { st->st_mode = S_IFDIR | 0700; st->st_nlink = 2; }
            else { st->st_mode = S_IFREG | modeOf(id, file); st->st_nlink = 1; }
            return 0;
        };
        o.readdir = [](const char *path, void *buf, fuse_fill_dir_t fill, off_t, fuse_file_info *, fuse_readdir_flags) -> int {
            int id; std::string file;
            if (!split(path, id, file) || !file.empty()) return -ENOTDIR;
            fill(buf, ".", nullptr, 0, fuse_fill_dir_flags(0));
            fill(buf, "..", nullptr, 0, fuse_fill_dir_flags(0));
            if (id == 0) {
                for (auto n : kRootFiles) fill(buf, n, nullptr, 0, fuse_fill_dir_flags(0));
                auto ids = me()->onGui<std::vector<int>>([] { return me0()->host_.ids(); });
                if (!ids) return -EIO;
                for (int i : *ids) fill(buf, std::to_string(i).c_str(), nullptr, 0, fuse_fill_dir_flags(0));
            } else {
                if (!me()->exists(id)) return -ENOENT;
                for (auto n : kWinFiles) fill(buf, n, nullptr, 0, fuse_fill_dir_flags(0));
            }
            return 0;
        };
        o.open = [](const char *path, fuse_file_info *fi) -> int {
            int id; std::string file;
            if (!split(path, id, file) || file.empty()) return -ENOENT;
            auto s = me();
            const int acc = fi->flags & O_ACCMODE;
            const mode_t mode = modeOf(id, file);
            if ((acc != O_WRONLY && !(mode & 0400)) || (acc != O_RDONLY && !(mode & 0200))) return -EACCES;
            auto h = std::make_unique<Handle>();
            h->id = id;
            h->file = file;
            h->replace = fi->flags & O_TRUNC;
            if (id == 0 && file == "new") {
                auto made = s->onGui<int>([] { return me0()->host_.newWindow(); });
                if (!made) return -EIO;
                if (*made < 0) return *made;
                h->content = QByteArray::number(*made) + "\n";
                h->loaded = true;
            } else if (id == 0 && file == "log") {
                std::lock_guard<std::mutex> lk(s->m_);
                h->logSeq = s->logSeq_;
            } else if (file == "event") {
                if (!s->exists(id)) return -ENOENT;
                std::lock_guard<std::mutex> lk(s->m_);
                auto &w = s->wins_[id];
                if (w.reader) return -EBUSY;   // one program at a time handles a window's events, as in acme
                w = Win{};
                w.reader = true;
            } else if (!s->exists(id)) {
                return -ENOENT;
            }
            fi->direct_io = 1;
            fi->nonseekable = (file == "event" || file == "log");
            fi->fh = reinterpret_cast<uint64_t>(h.release());
            return 0;
        };
        o.truncate = [](const char *path, off_t size, fuse_file_info *fi) -> int {
            int id; std::string file;
            if (!split(path, id, file) || file.empty()) return -ENOENT;
            if (!(modeOf(id, file) & 0200)) return -EACCES;
            if (fi) { reinterpret_cast<Handle *>(fi->fh)->replace = size == 0; return 0; }
            if (id && file == "body" && size == 0) {
                auto r = me()->onGui<int>([id] { return me0()->host_.write(id, "body", {}, true); });
                return r ? *r : -EIO;
            }
            return 0;
        };
        o.read = [](const char *, char *buf, size_t size, off_t off, fuse_file_info *fi) -> int {
            auto h = reinterpret_cast<Handle *>(fi->fh);
            auto s = me();
            if (h->file == "event" || (h->id == 0 && h->file == "log")) return s->readStream(h, buf, size);
            if (!h->loaded) {
                int id = h->id;
                std::string file = h->file;
                struct R { bool ok; QByteArray out; int err; };
                auto r = s->onGui<R>([id, file] {
                    R r{false, {}, -EIO};
                    r.ok = me0()->host_.read(id, file, r.out, r.err);
                    return r;
                });
                if (!r) return -EIO;
                if (!r->ok) return r->err;
                h->content = r->out;
                h->loaded = true;
            }
            if (off >= h->content.size()) return 0;
            size_t n = std::min<size_t>(size, size_t(h->content.size() - off));
            memcpy(buf, h->content.constData() + off, n);
            return int(n);
        };
        o.write = [](const char *, const char *buf, size_t size, off_t, fuse_file_info *fi) -> int {
            auto h = reinterpret_cast<Handle *>(fi->fh);
            if (h->id == 0 && (h->file == "index" || h->file == "new" || h->file == "log")) return -EACCES;
            if (!isCommandFile(h->id, h->file)) {
                if (h->pending.size() + qsizetype(size) > 64 * 1024 * 1024) return -EFBIG;
                h->pending.append(buf, qsizetype(size));
                h->wrote = true;
                return int(size);
            }
            // commands: each whole line now, so `echo put > ctl` sees a failure as a failed write
            h->partial.append(buf, size);
            size_t nl;
            while ((nl = h->partial.find('\n')) != std::string::npos) {
                QByteArray line = QByteArray::fromStdString(h->partial.substr(0, nl));
                h->partial.erase(0, nl + 1);
                int rc = me()->apply(h, line);
                if (rc < 0) { h->partial.clear(); return rc; }
            }
            return int(size);
        };
        o.flush = [](const char *, fuse_file_info *fi) -> int {
            auto h = reinterpret_cast<Handle *>(fi->fh);
            auto s = me();
            int rc = 0;
            if (!h->partial.empty()) {
                auto line = QByteArray::fromStdString(h->partial);
                h->partial.clear();
                rc = s->apply(h, line);
            }
            const bool emptied = !h->flushed && !h->wrote && h->replace &&
                                 (h->file == "body" || h->file == "data" || h->file == "xdata");   // `: > data` empties addr
            h->flushed = true;
            if (h->wrote || emptied) {
                h->wrote = false;
                rc = s->apply(h, h->pending);
                h->pending.clear();
                h->replace = false;   // a second flush of the same handle appends
            }
            return rc;
        };
        o.release = [](const char *, fuse_file_info *fi) -> int {
            auto h = reinterpret_cast<Handle *>(fi->fh);
            if (h->file == "event") {
                auto s = me();
                std::lock_guard<std::mutex> lk(s->m_);
                s->wins_.erase(h->id);
            }
            delete h;
            return 0;
        };
        return o;
    }
    static Server *me0() { return self(); }

    int apply(Handle *h, const QByteArray &data) {
        int id = h->id;
        std::string file = h->file;
        bool replace = h->replace;
        auto r = onGui<int>([id, file, data, replace] { return me0()->host_.write(id, file, data, replace); });
        return r ? *r : -EIO;
    }

    // A reader that got a signal (Ctrl+C, kill) while it waits. The kernel's interrupt does not reach a high-level
    // libfuse handler here, so the wait looks at the reader's pending signals itself.
    static bool signalled(pid_t tid) {
        if (tid <= 0) return false;
        FILE *f = fopen(("/proc/" + std::to_string(tid) + "/status").c_str(), "r");
        if (!f) return true;   // gone
        char line[256];
        bool pending = false;
        while (fgets(line, sizeof line, f))
            if (!strncmp(line, "SigPnd:", 7) || !strncmp(line, "ShdPnd:", 7))
                pending |= strtoull(line + 7, nullptr, 16) != 0;
        fclose(f);
        return pending;
    }

    int readStream(Handle *h, char *buf, size_t size) {
        const pid_t reader = fuse_get_context()->pid;
        std::unique_lock<std::mutex> lk(m_);
        for (;;) {
            if (stopping_) return 0;
            if (h->file == "event") {
                auto it = wins_.find(h->id);
                if (it == wins_.end()) return 0;
                auto &q = it->second.queue;
                if (!q.empty()) {
                    std::string out;
                    while (!q.empty() && out.size() + q.front().size() <= size) { out += q.front(); q.pop_front(); }
                    if (out.empty()) { out = q.front().substr(0, size); q.front().erase(0, size); }
                    memcpy(buf, out.data(), out.size());
                    return int(out.size());
                }
                if (it->second.gone) return 0;
            } else {
                std::string out;
                for (auto &[seq, line] : log_) {
                    if (seq <= h->logSeq) continue;
                    if (out.size() + line.size() > size) break;
                    out += line;
                    h->logSeq = seq;
                }
                if (!out.empty()) { memcpy(buf, out.data(), out.size()); return int(out.size()); }
                if (!log_.empty() && log_.front().first > h->logSeq + 1) h->logSeq = log_.front().first - 1;   // fell behind
            }
            cv_.wait_for(lk, std::chrono::milliseconds(200));
            if (fuse_interrupted() || signalled(reader)) return -EINTR;
        }
    }
};

} // namespace welesfs
