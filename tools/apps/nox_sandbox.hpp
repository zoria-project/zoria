// nox_sandbox.hpp — where NOX may look and write, carried over from Hermeticus's sandbox.py (Linux, bwrap): every path a
// tool names is resolved inside the workspace or refused; no .git is ever writable; a shell command runs in bwrap with
// the system read-only, a private /tmp, an empty home, no network and only the workspace writable.
// A folder outside the workspace is reached only after the user granted it (to read, or to write too): ROADMAP 25.
#pragma once
#include <algorithm>
#include <QDir>
#include <QFileInfo>
#include <QList>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QString>
#include <QStringList>

#include <stdexcept>

namespace nox {

struct SandboxError : std::runtime_error { using std::runtime_error::runtime_error; };

class Sandbox {
public:
    explicit Sandbox(const QString& root = QString()) { setRoot(root.isEmpty() ? QDir::homePath() : root); }

    QString root() const { return root_; }
    void setRoot(const QString& dir) { root_ = QFileInfo(dir).canonicalFilePath(); if (root_.isEmpty()) root_ = QDir::cleanPath(dir); }

    // Agent-safe ZORIAFS view (/zoria): exposes live read-only desktop state while hiding secrets, clipboard and raw ctl.
    static const QStringList& zoriaSafeEntries() {
        static const QStringList list{"README", "desktop.md", "events.log", "preset", "workspace",
            "win", "panels", "pins", "tasks", "media", "audio", "timers", "downloads",
            "alerts", "sonar", "strata", "styx.log", "styx.rules", "plumb.log", "plumb.rules"};   // plumb.*: their names until 2026-12-18
        return list;
    }
    QString zoriafs() const { return zoriafs_; }
    bool hasZoriafs() const { return !zoriafs_.isEmpty() && QFileInfo(zoriafs_).isDir(); }
    void setZoriafs(const QString& dir) {
        const QString t = dir.trimmed();
        zoriafs_ = t.isEmpty() ? QString() : canonical(t);
    }
    bool inZoriaMount(const QString& full) const { return !zoriafs_.isEmpty() && under(full, zoriafs_); }
    bool zoriaAllowsRead(const QString& full) const {
        if (!hasZoriafs() || !under(full, zoriafs_)) return false;
        if (full == zoriafs_) return true;
        const QString top = full.mid(zoriafs_.size() + 1).section('/', 0, 0);
        return zoriaSafeEntries().contains(top);
    }

    // folders outside the workspace the user let it into
    struct Grant { QString dir; bool write; };
    QList<Grant> grants;
    static QString canonical(const QString& dir) { const QString c = QFileInfo(dir).canonicalFilePath(); return c.isEmpty() ? QDir::cleanPath(dir) : c; }
    bool granted(const QString& dir) const { const QString d = canonical(dir); for (const Grant& g : grants) if (g.dir == d) return true; return false; }
    void grant(const QString& dir, bool write) {
        const QString d = canonical(dir);
        if (d.isEmpty() || d == "/" || inZoriaMount(d)) return;   // never the whole machine or the unfiltered ZORIAFS mount
        for (Grant& g : grants) if (g.dir == d) { g.write = g.write || write; return; }
        grants.append({d, write});
    }
    void revoke(const QString& dir) { const QString d = canonical(dir); grants.removeIf([&](const Grant& g) { return g.dir == d; }); }
    static bool under(const QString& full, const QString& dir) { return full == dir || full.startsWith(dir + "/"); }
    bool within(const QString& full, bool needWrite) const {
        if (inZoriaMount(full)) return !needWrite && zoriaAllowsRead(full);
        if (under(full, root_)) return true;
        for (const Grant& g : grants) if (under(full, g.dir) && (g.write || !needWrite)) return true;
        return false;
    }
    // may this path be reached as things are? (no throw: the agent asks the user when not)
    bool reaches(const QString& given, bool needWrite) const { return within(resolve(given), needWrite); }

    // a path a tool gave, made absolute
    QString resolve(const QString& given) const {
        QString p = given.trimmed();
        if (p.isEmpty()) p = ".";
        if (p.startsWith("~/")) p = QDir::homePath() + p.mid(1);
        if (hasZoriafs() && (p == "/zoria" || p.startsWith("/zoria/")))
            p = zoriafs_ + p.mid(6);
        QString full = QDir::cleanPath(QDir::isAbsolutePath(p) ? p : root_ + "/" + p);
        QFileInfo fi(full);
        if (fi.exists()) full = fi.canonicalFilePath();
        else {                                              // a new file: its nearest existing parent decides
            QString parent = fi.absolutePath();
            while (!QFileInfo::exists(parent) && parent != "/") parent = QFileInfo(parent).absolutePath();
            full = QDir::cleanPath(QFileInfo(parent).canonicalFilePath() + full.mid(parent.length()));
        }
        return full;
    }
    // ... and checked to be inside the workspace or a granted folder
    QString path(const QString& given) const {
        const QString full = resolve(given);
        if (!within(full, false))
            throw SandboxError(("access denied: " + given + " is outside the workspace (" + root_ + ")").toStdString());
        return full;
    }
    QString writable(const QString& given) const {
        QString full = path(given);
        if (!within(full, true))
            throw SandboxError(("access denied: " + given + " may be read but not written").toStdString());
        for (const QString& part : (under(full, root_) ? full.mid(root_.length()) : full).split('/', Qt::SkipEmptyParts))
            if (part.compare(".git", Qt::CaseInsensitive) == 0)
                throw SandboxError(("access denied: " + given + " is protected (no .git is writable)").toStdString());
        return full;
    }
    QString rel(const QString& full) const {
        if (full == root_) return ".";
        if (full.startsWith(root_ + "/")) return full.mid(root_.length() + 1);
        if (!zoriafs_.isEmpty() && full == zoriafs_) return "/zoria";
        if (!zoriafs_.isEmpty() && full.startsWith(zoriafs_ + "/")) return "/zoria/" + full.mid(zoriafs_.length() + 1);
        return full;
    }

    static QString bwrap() { return QStandardPaths::findExecutable("bwrap"); }
    QString problem() const { return bwrap().isEmpty() ? "bubblewrap (bwrap) is not installed" : QString(); }

    // the command line that runs `cmd` confined (Hermeticus's strict mode, Linux)
    QStringList argv(const QString& cmd) const {
        QStringList a;
        for (const char* d : {"/usr", "/etc", "/sys"})
            if (QFileInfo(d).isDir()) a << "--ro-bind" << d << d;
        for (const char* d : {"/bin", "/sbin", "/lib", "/lib64", "/lib32"}) {
            QFileInfo fi(d);
            if (fi.isSymLink()) a << "--symlink" << fi.symLinkTarget() << d;          // on Arch: into /usr
            else if (fi.isDir()) a << "--ro-bind" << d << d;
        }
        a << "--dev" << "/dev" << "--proc" << "/proc";
        for (const char* d : {"/tmp", "/var", "/run"}) a << "--tmpfs" << d;
        a << "--dir" << "/var/tmp" << "--symlink" << "/run" << "/var/run";
        for (const char* d : {"/var/lib/pacman/local", "/var/lib/dpkg", "/var/lib/rpm"})
            if (QFileInfo(d).isDir()) a << "--ro-bind" << d << d;
        a << "--dir" << QDir::homePath();                   // empty, discarded after the command
        a << "--bind" << root_ << root_;
        if (QFileInfo(root_ + "/.git").isDir()) a << "--ro-bind" << root_ + "/.git" << root_ + "/.git";
        for (const Grant& g : grants)
            if (QFileInfo(g.dir).isDir()) a << (g.write ? "--bind" : "--ro-bind") << g.dir << g.dir;
        if (!zoriafs_.isEmpty() && (under(zoriafs_, root_) || std::any_of(grants.begin(), grants.end(), [&](const Grant& g) { return under(zoriafs_, g.dir); })))
            a << "--tmpfs" << zoriafs_;
        const bool zoriaMounted = hasZoriafs() && QFileInfo::exists(zoriafs_ + "/README");
        if (zoriaMounted) {
            a << "--tmpfs" << "/zoria";
            for (const QString& entry : zoriaSafeEntries()) {
                const QString src = zoriafs_ + "/" + entry;
                const QFileInfo fi(src);
                if (fi.isSymLink()) a << "--symlink" << fi.symLinkTarget() << ("/zoria/" + entry);
                else if (fi.exists()) a << "--ro-bind" << src << ("/zoria/" + entry);
            }
        }
        a << "--unshare-all" << "--die-with-parent" << "--new-session" << "--clearenv";
        const QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        for (const char* k : {"PATH", "LANG", "LC_ALL", "LC_CTYPE", "USER", "LOGNAME", "TZ"})
            if (env.contains(k)) a << "--setenv" << k << env.value(k);
        if (zoriaMounted) a << "--setenv" << "ZORIA_FS" << "/zoria";
        a << "--setenv" << "HOME" << QDir::homePath() << "--setenv" << "TERM" << "dumb" << "--setenv" << "NO_COLOR" << "1"
          << "--setenv" << "PAGER" << "cat" << "--setenv" << "GIT_PAGER" << "cat" << "--setenv" << "TMPDIR" << "/tmp"
          << "--setenv" << "PWD" << root_ << "--chdir" << root_;
        a << (QFileInfo("/usr/bin/bash").isExecutable() ? "/usr/bin/bash" : "/bin/sh") << "-c" << cmd;
        return a;
    }

private:
    QString root_;
    QString zoriafs_;
};

}  // namespace nox
