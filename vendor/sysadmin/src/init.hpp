// init.hpp — what starts and keeps this system's services: systemd, OpenRC or neither, and how each is asked for the same
// things. SYSADMIN_INIT=systemd|openrc|none says it instead, for the tests.
#pragma once
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QString>

namespace sys {

enum class Init { Systemd, OpenRC, None };
inline Init init() {
    const QString given = qEnvironmentVariable("SYSADMIN_INIT");
    if (!given.isEmpty()) return given == "systemd" ? Init::Systemd : given == "openrc" ? Init::OpenRC : Init::None;
    if (QFileInfo::exists("/run/systemd/system")) return Init::Systemd;
    if (!QStandardPaths::findExecutable("rc-service", {"/sbin", "/usr/sbin", "/bin", "/usr/bin"}).isEmpty()) return Init::OpenRC;
    return Init::None;
}
inline bool systemd() { return init() == Init::Systemd; }
inline bool openrc() { return init() == Init::OpenRC; }
inline QString on(const QString& withSystemd, const QString& without) { return systemd() ? withSystemd : without; }

// suspend, hibernate, reboot, poweroff: elogind's loginctl has them where there is no systemctl; without it, root's own
inline QString power(const QString& what) {
    if (systemd()) return "systemctl " + what;
    return "if command -v loginctl >/dev/null; then loginctl " + what + "; else pkexec " + (what == "suspend" ? QString("sh -c 'echo mem > /sys/power/state'") : what == "hibernate" ? QString("sh -c 'echo disk > /sys/power/state'") : what) + "; fi";
}
inline QString inhibitor() { return on("systemd-inhibit", "elogind-inhibit"); }

// your own runlevel, which OpenRC makes at your first login with it; before that a service could not be added
inline QString ownRunlevel() { return "mkdir -p \"${XDG_CONFIG_HOME:-$HOME/.config}/rc/runlevels/default\" && "; }

// the system's log where there is no journal: the file its logger writes
inline QString logFile() {
    const QString given = qEnvironmentVariable("SYSADMIN_SYSLOG");
    if (!given.isEmpty()) return given;
    for (const char* f : {"/var/log/messages", "/var/log/syslog", "/var/log/everything/current", "/var/log/everything.log"}) if (QFileInfo::exists(f)) return f;
    return {};
}
inline bool logReadable() { return QFileInfo(logFile()).isReadable(); }
inline QString readLog() { return logReadable() ? QString("cat") : QString("pkexec cat"); }      // in the LOG a password can be typed
struct LogLine { QString time, who, text; bool good = false; };
inline LogLine logLine(const QString& l) {                          // "Dec 25 20:01:02 host sshd[12]: …" or "2026-12-25T20:01:02.1+01:00 host sshd: …", with or without <3>
    static const QRegularExpression re("^(?:<\\d+>)?(?:\\w{3}\\s+\\d+ |\\d{4}-\\d\\d-\\d\\d[T ])(\\d\\d:\\d\\d:\\d\\d)\\S*\\s+\\S+\\s+([^\\s:\\[]+)(?:\\[\\d+\\])?:?\\s*(.*)$");
    const auto m = re.match(l);
    return m.hasMatch() ? LogLine{m.captured(1), m.captured(2), m.captured(3), true} : LogLine{};
}
inline int logWeight(const QString& text) {                         // a plain log does not say how bad a line is: its words do
    static const QRegularExpression bad("\\b(error|fail(ed|ure)?|fatal|crit(ical)?|panic|segfault|denied)\\b", QRegularExpression::CaseInsensitiveOption), warn("\\bwarn(ing)?\\b", QRegularExpression::CaseInsensitiveOption);
    return bad.match(text).hasMatch() ? 3 : warn.match(text).hasMatch() ? 4 : 6;
}
// the kernel's own messages; level: err or warn, everything without one
inline QString kernelLog(const QString& level = {}, int lines = 50) {
    if (systemd()) return "journalctl -k -b" + (level.isEmpty() ? QString() : level == "err" ? QString(" -p 3") : QString(" -p 4")) + " -n " + QString::number(lines) + " --no-pager";
    const QString what = "dmesg -T" + (level.isEmpty() ? QString() : level == "err" ? QString(" --level=emerg,alert,crit,err") : QString(" --level=emerg,alert,crit,err,warn"));
    return "{ " + what + " 2>/dev/null || pkexec " + what + "; } | tail -n " + QString::number(lines);
}

}  // namespace sys
