// nox_sandbox.hpp — where NOX may look and write, carried over from Hermeticus's sandbox.py (Linux, bwrap): every path a
// tool names is resolved inside the workspace or refused; no .git is ever writable; a shell command runs in bwrap with
// the system read-only, a private /tmp, an empty home, no network and only the workspace writable.
#pragma once
#include <QDir>
#include <QFileInfo>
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

    // a path a tool gave, made absolute and checked to be inside the workspace
    QString path(const QString& given) const {
        QString p = given.trimmed();
        if (p.isEmpty()) p = ".";
        if (p.startsWith("~/")) p = QDir::homePath() + p.mid(1);
        QString full = QDir::cleanPath(QDir::isAbsolutePath(p) ? p : root_ + "/" + p);
        QFileInfo fi(full);
        if (fi.exists()) full = fi.canonicalFilePath();
        else {                                              // a new file: its nearest existing parent decides
            QString parent = fi.absolutePath();
            while (!QFileInfo::exists(parent) && parent != "/") parent = QFileInfo(parent).absolutePath();
            full = QDir::cleanPath(QFileInfo(parent).canonicalFilePath() + full.mid(parent.length()));
        }
        if (!(full == root_ || full.startsWith(root_ + "/")))
            throw SandboxError(("access denied: " + given + " is outside the workspace (" + root_ + ")").toStdString());
        return full;
    }
    QString writable(const QString& given) const {
        QString full = path(given);
        for (const QString& part : full.mid(root_.length()).split('/', Qt::SkipEmptyParts))
            if (part.compare(".git", Qt::CaseInsensitive) == 0)
                throw SandboxError(("access denied: " + given + " is protected (no .git is writable)").toStdString());
        return full;
    }
    QString rel(const QString& full) const {
        if (full == root_) return ".";
        return full.startsWith(root_ + "/") ? full.mid(root_.length() + 1) : full;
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
        a << "--unshare-all" << "--die-with-parent" << "--new-session" << "--clearenv";
        const QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        for (const char* k : {"PATH", "LANG", "LC_ALL", "LC_CTYPE", "USER", "LOGNAME", "TZ"})
            if (env.contains(k)) a << "--setenv" << k << env.value(k);
        a << "--setenv" << "HOME" << QDir::homePath() << "--setenv" << "TERM" << "dumb" << "--setenv" << "NO_COLOR" << "1"
          << "--setenv" << "PAGER" << "cat" << "--setenv" << "GIT_PAGER" << "cat" << "--setenv" << "TMPDIR" << "/tmp"
          << "--setenv" << "PWD" << root_ << "--chdir" << root_;
        a << (QFileInfo("/usr/bin/bash").isExecutable() ? "/usr/bin/bash" : "/bin/sh") << "-c" << cmd;
        return a;
    }

private:
    QString root_;
};

}  // namespace nox
