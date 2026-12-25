// cats.hpp — everything SYSADMIN can show and do besides the processes, as tables: what is asked, how the answer is read
// into rows, and the commands offered for a row or for the whole view. The commands are plain shell, shown before and
// while they run. `pkexec` in one becomes `sudo` where there is a terminal to type the password into.
#pragma once
#include "llama.hpp"
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QStringList>

#include <functional>

namespace cats {

using Data = QHash<QString, QString>;
struct Row { QStringList cells; Data d; bool alert = false; };
struct Col { QString t; int w = 0; bool right = false; };           // w in letters; 0 takes what is left
struct Action {
    QString label;
    std::function<QString(const Data&, const QString&)> cmd;
    bool confirm = false, danger = false, terminal = false, ro = false, root = false;    // root: read the view again as root when done
    QString input, setOpt;                                            // input: ask for words first, with this hint
    std::function<bool()> when, active;
    std::function<void(const Data&)> js;                              // done by the program itself
    std::function<bool(const Data&)> fits;                            // only for some rows
    int id = 0;                                                       // for the views the window draws itself
};
struct View {
    QString key, label, empty, hint;
    QList<Col> columns;
    int nameCol = 0, autoRefresh = 0;
    QStringList needs;                                                // one of these programs has to be there
    bool rootQuery = false, text = false;
    QString native;                                                   // drawn from the window's own readings, not from a command
    std::function<QString()> query;
    std::function<QList<Row>(const QString&)> parse;
    std::function<QString(const QString&)> info;
    QList<Action> row, global;
};
struct Cat { QString key, label; QList<View> views; };

struct Fetch { QString options, file; int letters = 0; bool operator==(const Fetch&) const = default; };      // fastfetch's options, the file they name ($F), the height of the letters
struct Ctx {                                                          // what the tables ask of the window
    QHash<QString, QString> opt{{"scope", "system"}, {"prio", "4"}, {"accounts", "users"}, {"virt", "qemu:///system"}};
    QSet<QString> tools;
    QString user, zoria, nox;                                         // zoria: the desktop's helper program, nox: the program; empty without them
    std::function<void(const QString&)> goTo, note;
    std::function<void()> reload;
    std::function<Fetch()> fetch;                                     // the one that is being drawn
    std::function<void(const QString&, const QString&)> set;
    std::function<void(const QJsonObject&)> tellNox;
    std::function<void()> sleepLock;
    std::function<bool()> sleepLocked;
    std::function<void(const QString&, const QString&, double)> download;     // repository, file, size
    std::function<QString(const QString&)> job;                       // what a download into this file is doing
    std::function<void(const QString&, const QString&)> model;        // the server of the models: what to do, with which file
    std::function<bool(const QString&, const QString&)> modelCan;
    bool has(const QString& t) const { return tools.contains(t); }
};

inline QString q(const QString& s) { return "'" + QString(s).replace("'", "'\\''") + "'"; }
inline QString bytes(double n) {
    if (n < 1024) return QString::number(qint64(n)) + "B";
    const char* u = "KMGTP";
    int i = -1;
    while (n >= 1024 && i < 4) n /= 1024, ++i;
    if (n >= 999.5 && i < 4) n /= 1024, ++i;                           // never four digits
    return QString::number(n, 'f', n < 10 ? 1 : 0) + u[i];
}
inline QString launch(const QString& cmd) { return "setsid -f " + cmd + " >/dev/null 2>&1; echo started: " + q(cmd); }
inline QString findTool(const QString& t) {
    const QString p = QStandardPaths::findExecutable(t);
    return p.isEmpty() ? QStandardPaths::findExecutable(t, {"/usr/sbin", "/sbin", "/usr/local/sbin"}) : p;
}
inline QStringList linesOf(const QString& s) { return s.split('\n', Qt::SkipEmptyParts); }
inline QStringList wordsOf(const QString& s) { return s.simplified().split(' '); }
inline QList<Row> pipeRows(const QString& out, const QStringList& keys, const QList<int>& cells = {}) {      // a|b|c; the last keeps its own bars
    QList<Row> rows;
    for (const QString& l : linesOf(out)) {
        if (!l.contains('|')) continue;
        Row r;
        for (int i = 0; i < keys.size(); ++i) r.d[keys[i]] = i == keys.size() - 1 ? l.section('|', i) : l.section('|', i, i);
        if (cells.isEmpty()) for (const QString& k : keys) r.cells << r.d[k];
        else for (int i : cells) r.cells << r.d[keys[i]];
        rows << r;
    }
    return rows;
}
inline QString usec(double us) { return us > 0 ? QDateTime::fromMSecsSinceEpoch(qint64(us / 1000)).toString("yyyy-MM-dd HH:mm") : "-"; }
inline QString span(qint64 s) {
    if (s < 0) s = 0;
    const qint64 d = s / 86400, h = s / 3600 % 24, m = s / 60 % 60;
    return d ? QString("%1d %2h").arg(d).arg(h) : h ? QString("%1h %2m").arg(h).arg(m) : m ? QString("%1m").arg(m) : QString("%1s").arg(s);
}
inline QStringList splitNm(const QString& line) {                     // nmcli -t: ':' between, '\:' for one that is meant
    QStringList out;
    QString cur;
    for (int i = 0; i < line.size(); ++i) {
        if (line[i] == '\\' && i + 1 < line.size()) cur += line[++i];
        else if (line[i] == ':') out << cur, cur.clear();
        else cur += line[i];
    }
    return out << cur;
}
inline QJsonArray listOf(const QString& out, const char* key = nullptr) {
    const QJsonDocument d = QJsonDocument::fromJson(out.toUtf8());
    return key ? d.object().value(key).toArray() : d.array();
}

// ---- short ways to write an action
using D = const Data&;
using V = const QString&;
inline Action act(const QString& l, std::function<QString(D, V)> f) { Action a; a.label = l, a.cmd = std::move(f); return a; }
inline Action one(const QString& l, const QString& cmd) { return act(l, [cmd](D, V) { return cmd; }); }
inline Action own(const QString& l, std::function<void(D)> f) { Action a; a.label = l, a.js = std::move(f); return a; }
inline Action ro(Action a) { a.ro = true; return a; }
inline Action sure(Action a) { a.confirm = true; return a; }
inline Action bad(Action a) { a.danger = true; if (a.input.isEmpty()) a.confirm = true; return a; }
inline Action tty(Action a) { a.terminal = true; return a; }
inline Action ask(const QString& hint, Action a) { a.input = hint; return a; }
inline Action rooted(Action a) { a.root = true; return a; }
inline Action iff(std::function<bool()> w, Action a) { a.when = std::move(w); return a; }

class Tables {
public:
    static inline QString folder;                                     // the folder the desktop's settings name
    static QString modelDir() { return qEnvironmentVariable("SYSADMIN_MODELS", folder.isEmpty() ? QDir::homePath() + "/models" : folder); }
    // The desktop's fetch for the room there is: the framed one, whose first line says how many columns it needs, with the
    // logo and without; where it does not fit, in smaller letters (down to 80 % with the logo, 70 % without it, never under
    // 8 pixels), then the plain one, then fastfetch's own. room: the columns and lines there would be with letters this high.
    static Fetch fetchFor(const std::function<QSize(int)>& room, int letters) {
        const QString dir = QDir::homePath() + "/.cache/zoria/";
        struct Frame { int full = 0, bare = 0, lines = 0; QString file; };
        auto read = [&dir](const char* name) {
            Frame r;
            QFile f(dir + name);
            if (!f.open(QIODevice::ReadOnly)) return r;
            static const QRegularExpression needs("^// ([1-9]\\d{0,3}) ([1-9]\\d{0,3})\\s*$");
            const auto m = needs.match(QString::fromUtf8(f.readLine(64)));
            // it draws all its lines, then goes back up to each place: on a screen too low for them it would fall apart
            for (const QJsonValue& x : QJsonDocument::fromJson(f.readAll())["modules"].toArray()) { if (x["type"].toString() != "custom" || x["format"].toString().contains("\x1b\x37")) break; ++r.lines; }
            if (m.hasMatch() && r.lines) r.full = m.captured(1).toInt(), r.bare = m.captured(2).toInt(), r.file = f.fileName();
            return r;
        };
        if (const Frame whole = room ? read("fetch-frame.jsonc") : Frame{}; !whole.file.isEmpty()) {
            // the frame alone has a file of its own, as low as the frame is; an older ZORIA has only the other, as high as the logo
            const Frame own = read("fetch-bare.jsonc"), &alone = own.file.isEmpty() ? whole : own;
            for (const bool logo : {true, false})
                for (int h = letters; h == letters || h >= std::max(8, (letters * (logo ? 8 : 7) + 9) / 10); --h) {
                    const Frame& use = logo ? whole : alone;
                    if (const QSize r = room(h); r.height() > use.lines + 1 && r.width() >= (logo ? use.full : use.bare)) return {QString(" --config \"$F\"") + (!logo && own.file.isEmpty() ? " --logo none" : ""), use.file, h};
                }
        }
        if (QFileInfo(dir + "fetch.jsonc").isReadable()) return {" --config \"$F\"", dir + "fetch.jsonc", letters};
        return {{}, {}, letters};
    }
    explicit Tables(Ctx& ctx) : c(ctx) {}
    QList<Cat> all() {
        return {overview(), {"system", "SYSTEM", units() << kernel() << logs()}, processes(), {"storage", "STORAGE", disks() << snapshots()}, {"compute", "COMPUTE", containers() + virt() + models()},
                {"network", "NETWORK", network() << firewall()}, {"users", "USERS", {accounts()}}, {"packages", "PACKAGES", {packages()}}, {"hardware", "HARDWARE", {hardware(), diag(), power()}}};
    }
private:
    Ctx& c;
    Action choice(const QString& l, const QString& key, const QString& value) {
        Action a = own(l, [this, key, value](D) { c.set(key, value); });
        a.active = [this, key, value] { return c.opt.value(key) == value; };
        return a;
    }
    QString scope() const { return c.opt["scope"] == "user" ? " --user" : ""; }
    QString ctl(const QString& args) const { return (c.opt["scope"] == "user" ? "systemctl --user " : "pkexec systemctl ") + args; }
    QString files() const { return "xdg-open"; }

    Cat overview() {
        View v;
        v.key = "overview", v.label = "OVERVIEW", v.text = true;
        v.query = [this] {
            const Fetch use = c.fetch ? c.fetch() : fetchFor({}, 0);
            // from your own shell, not from here: fastfetch calls whatever started it "Shell"
            return QString("command -v fastfetch >/dev/null || { uname -a; uptime; echo; echo 'fastfetch would say more: it is not installed'; exit 0; }; export F=%1; "
                           "\"${SHELL:-/bin/sh}\" -c 'command fastfetch --pipe false%2; true' 2>/dev/null").arg(q(use.file), use.options);
        };
        v.global = {sys::systemd() ? one("FAILED UNITS", "systemctl --failed --no-pager; systemctl --user --failed --no-pager") : one("CRASHED SERVICES", "rc-status --crashed; rc-status --user --crashed; true"), one("UPTIME", "uptime"), one("WHO", "who"),
                    iff([] { return qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains("KDE"); }, sure(one("RESTART PLASMASHELL", sys::on("systemctl --user restart plasma-plasmashell.service", "kquitapp6 plasmashell; setsid -f plasmashell >/dev/null 2>&1"))))};
        return {"overview", "OVERVIEW", {v}};
    }

    // ---------------------------------------------------------------- SYSTEM
    QList<View> units() {
        if (sys::openrc()) return rcUnits();
        auto unit = [this](const QString& l, const QString& verb, bool) { return act(l, [this, verb](D r, V) { return ctl(verb + " " + q(r["unit"])); }); };
        auto show = [this](const QString& l, const QString& before, const QString& after) { return ro(act(l, [this, before, after](D r, V) { return before + scope() + " " + after.arg(q(r["unit"])); })); };
        const QList<Action> forUnit{unit("START", "start", 0), sure(unit("STOP", "stop", 0)), unit("RESTART", "restart", 0), unit("ENABLE", "enable", 0), sure(unit("DISABLE", "disable", 0)),
            show("STATUS", "systemctl", "status %1 --no-pager -l | head -n 40"), show("LOGS", "journalctl", "-u %1 -n 60 --no-pager"), show("UNIT FILE", "systemctl", "cat %1 --no-pager"),
            unit("RELOAD", "reload", 0), bad(unit("MASK", "mask", 0)), unit("UNMASK", "unmask", 0), show("DEPENDENCIES", "systemctl", "list-dependencies %1 --no-pager | head -n 60"), unit("RESET FAILED", "reset-failed", 0),
            tty(act("EDIT", [this](D r, V) { return (c.opt["scope"] == "user" ? "systemctl --user edit --full " : "sudo systemctl edit --full ") + q(r["unit"]); }))};
        const QList<Action> everywhere{choice("SYSTEM", "scope", "system"), choice("USER", "scope", "user"), act("FAILED", [this](D, V) { return "systemctl" + scope() + " --failed --no-pager"; }),
            act("RESET ALL FAILED", [this](D, V) { return ctl("reset-failed"); }), act("DAEMON-RELOAD", [this](D, V) { return ctl("daemon-reload"); }), one("DEFAULT TARGET", "systemctl get-default"),
            ask("pattern, e.g. *bluetooth*", act("FIND UNIT…", [this](D, V v) { return "systemctl" + scope() + " list-unit-files " + q(v) + " --no-pager"; })),
            act("SECURITY", [this](D, V) { return "systemd-analyze" + scope() + " security --no-pager 2>&1 | head -n 40"; })};
        auto kind = [&](const QString& type, const QString& label) {
            View v;
            v.key = type, v.label = label, v.nameCol = 3, v.empty = "no " + type + " units";
            v.columns = {{"ACTIVE", 9}, {"SUB", 10}, {"STARTUP", 9}, {"UNIT", 40}, {"DESCRIPTION", 0}};
            v.query = [this, type] { return QString("systemctl%1 list-units --type=%2 --all --no-legend --plain --no-pager; echo '#FILES'; systemctl%1 list-unit-files --type=%2 --no-legend --no-pager").arg(scope(), type); };
            v.parse = [type](const QString& out) {
                struct U { QString unit, active, sub, desc, enabled; };
                QMap<QString, U> at;
                bool file = false;
                for (const QString& l : linesOf(out)) {
                    if (l == "#FILES") { file = true; continue; }
                    const QStringList p = wordsOf(l);
                    if (p.size() < 2 || !p[0].contains("." + type)) continue;
                    if (!file) at[p[0]] = {p[0], p.value(2), p.value(3), p.mid(4).join(' '), ""};
                    else if (!p[0].contains("@." + type)) { if (!at.contains(p[0])) at[p[0]] = {p[0], "inactive", "dead", "", ""}; at[p[0]].enabled = p[1]; }
                }
                QList<U> list = at.values();
                auto rank = [](const U& u) { return u.active == "failed" ? 0 : u.active == "active" ? 1 : 2; };
                std::stable_sort(list.begin(), list.end(), [&](const U& a, const U& b) { return rank(a) < rank(b); });
                QList<Row> rows;
                for (const U& u : list) rows << Row{{u.active, u.sub, u.enabled.isEmpty() ? "-" : u.enabled, u.unit, u.desc}, {{"unit", u.unit}, {"active", u.active}}, u.active == "failed"};
                return rows;
            };
            v.row = forUnit, v.global = everywhere;
            return v;
        };
        View t;
        t.key = "timers", t.label = "TIMERS", t.nameCol = 3, t.empty = "no timers";
        t.columns = {{"NEXT", 17}, {"LEFT", 10}, {"LAST", 17}, {"TIMER", 34}, {"ACTIVATES", 0}};
        t.query = [this] { return "systemctl" + scope() + " list-timers --all -o json --no-pager"; };
        t.parse = [](const QString& out) {
            QList<Row> rows;
            for (const QJsonValue& x : listOf(out)) {
                const QJsonObject o = x.toObject();
                const double next = o["next"].toDouble();
                rows << Row{{usec(next), next > 0 ? span(qint64(next / 1e6) - QDateTime::currentSecsSinceEpoch()) : "-", usec(o["last"].toDouble()), o["unit"].toString(), o["activates"].toString()},
                            {{"unit", o["unit"].toString()}, {"activates", o["activates"].toString()}}};
            }
            return rows;
        };
        t.row = {act("RUN NOW", [this](D r, V) { return ctl("start " + q(r["activates"])); }), act("ENABLE", [this](D r, V) { return ctl("enable --now " + q(r["unit"])); }),
                 sure(act("DISABLE", [this](D r, V) { return ctl("disable --now " + q(r["unit"])); })),
                 ro(act("STATUS", [this](D r, V) { return "systemctl" + scope() + " status " + q(r["unit"]) + " " + q(r["activates"]) + " --no-pager | head -n 40"; })),
                 ro(act("LOGS", [this](D r, V) { return "journalctl" + scope() + " -u " + q(r["activates"]) + " -n 40 --no-pager"; })),
                 ro(act("UNIT FILE", [this](D r, V) { return "systemctl" + scope() + " cat " + q(r["unit"]) + " " + q(r["activates"]) + " --no-pager"; }))};
        t.global = everywhere + QList<Action>{one("CRONTAB", "crontab -l 2>&1 || true")};
        return {kind("service", "SERVICES"), kind("socket", "SOCKETS"), t, kind("target", "TARGETS"), kind("mount", "MOUNTS"), kind("automount", "AUTOMOUNTS"), kind("swap", "SWAP"), kind("path", "PATHS"),
                kind("slice", "SLICES"), kind("scope", "SCOPES"), kind("device", "DEVICES")};
    }
    // the same with OpenRC: its services with their runlevels, and what cron starts (OpenRC has no timers of its own)
    QList<View> rcUnits() {
        auto forUser = [this] { return c.opt["scope"] == "user"; };
        auto rc = [forUser](const QString& tool, const QString& args) { return (forUser() ? tool + " --user " : "pkexec " + tool + " ") + args; };
        auto look = [forUser](const QString& tool, const QString& args) { return tool + (forUser() ? " --user " : " ") + args; };
        auto unit = [rc](const QString& l, const QString& verb) { return act(l, [rc, verb](D r, V) { return rc("rc-service", q(r["unit"]) + " " + verb); }); };
        View v;
        v.key = "service", v.label = "SERVICES", v.nameCol = 2, v.empty = "no services";
        v.columns = {{"STATE", 10}, {"RUNLEVEL", 18}, {"SERVICE", 28}, {"DESCRIPTION", 0}};
        v.query = [look, forUser] {
            const QString in = forUser() ? "/etc/user/init.d/* \"${XDG_CONFIG_HOME:-$HOME/.config}\"/rc/init.d/*" : "/etc/init.d/* /usr/local/etc/init.d/*";
            return look("rc-status", "--format ini --all") + " 2>/dev/null; echo '#LEVELS'; " + look("rc-update", "show") + " 2>/dev/null; echo '#ALL'; " + look("rc-service", "--list") + " 2>/dev/null; echo '#WHAT'; grep -m1 -H '^description=' " + in + " 2>/dev/null; true";
        };
        v.parse = [](const QString& out) {
            struct S { QString state = "stopped", levels, what; };
            QMap<QString, S> at;
            const QStringList part = QString("\n" + out).split(QRegularExpression("\n#(?:LEVELS|ALL|WHAT)(?=\n|$)"));
            static const QRegularExpression ini("^(\\S+)\\s*=\\s*([a-z]+)");
            for (const QString& l : linesOf(part.value(0))) if (const auto m = ini.match(l); m.hasMatch()) at[m.captured(1)].state = m.captured(2);
            for (const QString& l : linesOf(part.value(1))) if (l.contains('|')) at[l.section('|', 0, 0).trimmed()].levels = l.section('|', 1).simplified();
            for (const QString& l : linesOf(part.value(2))) if (const QString n = l.trimmed(); !n.isEmpty() && !n.contains(' ') && !n.endsWith(".sh")) at[n];
            for (const QString& l : linesOf(part.value(3))) { const QString n = l.section(':', 0, 0).section('/', -1); if (at.contains(n)) at[n].what = l.section('=', 1).remove('"').remove('\'').trimmed(); }
            auto rank = [](const S& s) { return s.state == "crashed" || s.state == "failed" ? 0 : s.state == "stopped" ? 2 : 1; };
            QList<Row> rows;
            for (int k = 0; k < 3; ++k) for (auto i = at.cbegin(); i != at.cend(); ++i) if (rank(*i) == k) rows << Row{{i->state, i->levels.isEmpty() ? "-" : i->levels, i.key(), i->what}, {{"unit", i.key()}, {"active", i->state}}, !k};
            return rows;
        };
        const QString own_ = "for d in /etc/user \"${XDG_CONFIG_HOME:-$HOME/.config}/rc\"; do ";
        auto file = [forUser, own_](const QString& dir, const QString& name) { return forUser() ? own_ + "cat \"$d\"/" + dir + "/" + q(name) + " 2>/dev/null; done; true" : "cat /etc/" + dir + "/" + q(name); };
        v.row = {unit("START", "start"), sure(unit("STOP", "stop")), unit("RESTART", "restart"),
                 act("ENABLE", [rc, forUser](D r, V) { return (forUser() ? sys::ownRunlevel() : QString()) + rc("rc-update", "add " + q(r["unit"]) + " default"); }), sure(act("DISABLE", [rc](D r, V) { return rc("rc-update", "--all del " + q(r["unit"])); })),
                 ro(act("STATUS", [look](D r, V) { return look("rc-service", q(r["unit"]) + " status"); })),
                 ro(act("LOGS", [](D r, V) { return sys::logFile().isEmpty() ? QString("echo 'no system log file here: no logger is installed'") : sys::readLog() + " " + q(sys::logFile()) + " | grep -F -- " + q(r["unit"]) + " | tail -n 60"; })),
                 ro(act("SCRIPT", [file](D r, V) { return file("init.d", r["unit"]); })), ro(act("CONF.D", [file](D r, V) { return file("conf.d", r["unit"]); })),
                 ro(act("DEPENDENCIES", [look](D r, V) { return "for k in ineed iuse iwant needsme; do printf '%s: ' $k; " + look("rc-service", q(r["unit"])) + " $k; echo; done"; })), bad(unit("ZAP", "zap")),
                 tty(act("EDIT CONF.D", [forUser](D r, V) { return forUser() ? "mkdir -p ~/.config/rc/conf.d; ${EDITOR:-nano} ~/.config/rc/conf.d/" + q(r["unit"]) : "sudo ${EDITOR:-nano} /etc/conf.d/" + q(r["unit"]); }))};
        const QList<Action> scope_{choice("SYSTEM", "scope", "system"), choice("USER", "scope", "user")};
        v.global = scope_ + QList<Action>{act("CRASHED", [look](D, V) { return look("rc-status", "--crashed || echo 'none crashed'"); }), act("BY RUNLEVEL", [look](D, V) { return look("rc-status", "--all"); }),
                                          act("RUNLEVELS", [look](D, V) { return look("rc-status", "--list") + "; printf 'now: '; " + look("rc-status", "--runlevel"); }), sure(act("START ALL THAT IS DUE", [rc](D, V) { return rc("openrc", ""); }))};
        View t;
        t.key = "timers", t.label = "CRON", t.nameCol = 2, t.empty = "cron starts nothing here", t.columns = {{"WHEN", 20}, {"WHOSE", 14}, {"COMMAND", 0}};
        t.query = [] {
            return QString("crontab -l 2>/dev/null | sed 's/^/yours|/'; for f in /etc/crontab /etc/cron.d/*; do [ -r \"$f\" ] && sed \"s|^|${f##*/}\\||\" \"$f\"; done; for d in hourly daily weekly monthly; do for f in /etc/cron.$d/*; do [ -f \"$f\" ] && echo \"system|@$d $f\"; done; done; true");
        };
        t.parse = [](const QString& out) {
            QList<Row> r;
            static const QRegularExpression line("^(@\\w+|(?:[\\d*/,a-zA-Z-]+\\s+){5})\\s*(\\S.*)$");
            for (const QString& l : linesOf(out)) if (const auto m = line.match(l.section('|', 1).trimmed()); m.hasMatch()) r << Row{{m.captured(1).simplified(), l.section('|', 0, 0), m.captured(2)}, {{"command", m.captured(2)}}};
            return r;
        };
        t.row = {sure(act("RUN NOW", [](D r, V) { return "sh -c " + q(r["command"]); }))};
        t.row[0].fits = [](D r) { return !r["command"].startsWith("root "); };
        t.global = {tty(one("EDIT YOURS", "crontab -e"))};
        return {v, t};
    }
    View kernel() {
        View v;
        v.key = "kernel", v.label = "KERNEL & BOOT", v.columns = {{"MODULE", 26}, {"SIZE", 10, true}, {"USED", 5, true}, {"USED BY", 0}};
        v.query = [] { return QString("lsmod | tail -n +2 | sort"); };
        v.parse = [](const QString& out) { QList<Row> r; for (const QString& l : linesOf(out)) { const QStringList p = wordsOf(l); r << Row{{p[0], bytes(p.value(1).toDouble()), p.value(2), p.value(3)}, {{"name", p[0]}}}; } return r; };
        v.row = {ro(act("MODINFO", [](D r, V) { return "modinfo " + q(r["name"]); })), bad(act("UNLOAD", [](D r, V) { return "pkexec modprobe -r " + q(r["name"]); }))};
        v.global = {one("KERNEL", "uname -a; echo; cat /proc/cmdline"), one("INSTALLED KERNELS", "pacman -Q 2>/dev/null | grep -E '^linux[^ ]* ' ; echo; ls -1 /boot"), one("BOOT TIME", sys::on("systemd-analyze; echo; systemd-analyze blame --no-pager | head -n 20", "uptime -s; echo; tail -n 40 /var/log/rc.log 2>/dev/null || echo 'rc_logger=\"YES\" in /etc/rc.conf keeps what the start says'")),
                    one("BOOTS", sys::on("journalctl --list-boots --no-pager | tail -n 10", "last reboot 2>/dev/null | head -n 10")), one("BOOTLOADER", "bootctl status 2>/dev/null | head -n 30 || echo 'bootctl unavailable'"),
                    ask("module name", act("LOAD MODULE…", [](D, V v) { return "pkexec modprobe " + q(v); })), one("KERNEL ERRORS", sys::kernelLog("err", 200)), ask("key, e.g. vm.swappiness", act("SYSCTL…", [](D, V v) { return "sysctl " + q(v); }))};
        return v;
    }
    View logs() {
        if (!sys::systemd()) return plainLogs();
        View v;
        v.key = "logs", v.label = "LOGS", v.nameCol = 1, v.columns = {{"TIME", 9}, {"SOURCE", 22}, {"MESSAGE", 0}}, v.empty = "nothing at this level since the start";
        v.query = [this] { return "journalctl -b -p " + c.opt["prio"] + " -n 300 --no-pager -o short-iso --reverse"; };
        v.parse = [](const QString& out) {
            static const QRegularExpression date("^\\d{4}-"), pid("\\[\\d+\\]$");
            QList<Row> r;
            for (const QString& l : linesOf(out)) {
                if (!date.match(l).hasMatch()) continue;
                const QStringList p = l.split(' ');
                QString id = p.value(2);
                if (id.endsWith(':')) id.chop(1);
                r << Row{{p[0].section('T', 1).left(8), id, p.mid(3).join(' ')}, {{"ident", QString(id).remove(pid)}, {"line", p.mid(3).join(' ')}}};
            }
            return r;
        };
        v.row = {ro(act("SHOW SOURCE", [](D r, V) { return "journalctl -b -t " + q(r["ident"]) + " -n 40 --no-pager"; })), ro(act("WHOLE LINE", [](D r, V) { return "echo " + q(r["line"]); }))};
        v.global = {choice("ERRORS", "prio", "3"), choice("WARNINGS", "prio", "4"), choice("ALL", "prio", "6"), one("KERNEL", "journalctl -k -b -p 4 -n 50 --no-pager"), one("PREVIOUS BOOT", "journalctl -b -1 -p 3 -n 50 --no-pager"),
                    tty(one("FOLLOW", "journalctl -f")), one("DISK USAGE", "journalctl --disk-usage")};
        return v;
    }

    View plainLogs() {                                              // no journal: the file the system's logger writes
        View v;
        const QString file = sys::logFile(), read = file.isEmpty() ? QString() : sys::readLog() + " " + q(file);
        v.key = "logs", v.label = "LOGS", v.nameCol = 1, v.columns = {{"TIME", 9}, {"SOURCE", 22}, {"MESSAGE", 0}};
        v.empty = file.isEmpty() ? "no system log file here: a logger such as syslog-ng, sysklogd or metalog writes one" : "nothing at this level in " + file;
        v.rootQuery = !file.isEmpty() && !sys::logReadable(), v.hint = file + " is for root: ^R reads it with your password";
        v.query = [file, read] { return file.isEmpty() ? QString("true") : read + " | tail -n 3000"; };
        v.parse = [this](const QString& out) {
            QList<Row> r;
            const QStringList l = linesOf(out);
            for (auto i = l.crbegin(); i != l.crend() && r.size() < 300; ++i)
                if (const sys::LogLine x = sys::logLine(*i); x.good) if (const int w = sys::logWeight(x.text); w <= c.opt["prio"].toInt()) r << Row{{x.time, x.who, x.text}, {{"ident", x.who}, {"line", x.text}}, w == 3};
            return r;
        };
        v.row = {ro(act("SHOW SOURCE", [read](D r, V) { return read + " | grep -F -- " + q(r["ident"]) + " | tail -n 40"; })), ro(act("WHOLE LINE", [](D r, V) { return "echo " + q(r["line"]); }))};
        v.global = {choice("ERRORS", "prio", "3"), choice("WARNINGS", "prio", "4"), choice("ALL", "prio", "6"), one("KERNEL", sys::kernelLog("warn")), one("DISK USAGE", "du -sh /var/log 2>/dev/null; true")};
        if (!file.isEmpty()) v.global << tty(one("FOLLOW", QString(sys::logReadable() ? "" : "sudo ") + "tail -n 40 -F " + q(file)));
        return v;
    }

    // ---------------------------------------------------------------- PROCESSES: read and drawn by the window (window.hpp)
    Cat processes() {
        Cat k{"processes", "PROCESSES", {}};
        const Col cpu{"CPU", 6, true}, mem{"MEMORY", 8, true}, disk{"DISK/s", 8, true}, net{"CONN", 5, true}, gpu{"GPU", 5, true}, line{"LAST MINUTE", 18};
        auto add = [&](const char* key, const char* label, QList<Col> cols, int name = 0) { View v; v.key = v.native = key, v.label = label, v.columns = std::move(cols), v.nameCol = name; k.views << v; };
        add("tasks", "TASKS", {{"TASK", 0}, cpu, mem, disk, net, gpu, line});
        add("tree", "TREE", {{"PROCESS", 0}, {"PID", 8, true}, cpu, mem, disk, gpu, line});
        add("every", "EVERY PROCESS", {{"PID", 8, true}, {"USER", 10}, cpu, mem, disk, gpu, {"COMMAND", 0}}, 6);
        add("byuser", "BY USER", {{"USER", 0}, {"PROCESSES", 9, true}, cpu, mem, line});
        add("atlogin", "AT LOGIN", {{"PROGRAM", 26}, {"AT LOGIN", 10}, {"FROM", 9}, {"COMMAND", 0}});
        add("hour", "LAST HOUR", {{"TASK", 0}, {"CPU TIME", 9, true}, {"MOST MEMORY", 11, true}, {"READ", 8, true}, {"WROTE", 8, true}, {"LAST HOUR", 24}});
        return k;
    }

    // ---------------------------------------------------------------- STORAGE
    QList<View> disks() {
        View d;
        d.key = "devices", d.label = "DEVICES", d.columns = {{"DEVICE", 22}, {"TYPE", 6}, {"FS", 11}, {"LABEL", 14}, {"SIZE", 8, true}, {"USE", 5, true}, {"MOUNTPOINT", 0}};
        d.query = [] { return QString("lsblk -J -o NAME,PATH,SIZE,TYPE,FSTYPE,LABEL,MOUNTPOINT,FSUSE%,MODEL,TRAN"); };
        d.parse = [](const QString& out) {
            QList<Row> rows;
            std::function<void(const QJsonArray&, int, QString)> walk = [&](const QJsonArray& list, int depth, QString disk) {
                for (const QJsonValue& x : list) {
                    const QJsonObject o = x.toObject();
                    auto s = [&](const char* k) { return o[QLatin1String(k)].toString(); };
                    const bool whole = s("type") == "disk";
                    const QString of = whole ? s("path") : disk;
                    rows << Row{{(depth ? QString("  ").repeated(depth - 1) + "└─" : QString()) + s("name"), s("type"), s("fstype"), whole ? s("model") : s("label"), s("size"), s("fsuse%"), s("mountpoint")},
                                {{"path", s("path")}, {"type", s("type")}, {"fstype", s("fstype")}, {"mountpoint", s("mountpoint")}, {"disk", of}}, s("fsuse%").chopped(s("fsuse%").isEmpty() ? 0 : 1).toInt() >= 95};
                    walk(o["children"].toArray(), depth + 1, of);
                }
            };
            walk(listOf(out, "blockdevices"), 0, "");
            return rows;
        };
        auto disk = [](D r) { return q(r["disk"].isEmpty() ? r["path"] : r["disk"]); };
        d.row = {act("MOUNT", [](D r, V) { return "udisksctl mount -b " + q(r["path"]); }), sure(act("UNMOUNT", [](D r, V) { return "udisksctl unmount -b " + q(r["path"]); })),
                 ro(act("OPEN", [this](D r, V) { return launch(files() + " " + q(r["mountpoint"].isEmpty() ? "/" : r["mountpoint"])); })), ro(act("PARTITIONS", [disk](D r, V) { return "pkexec parted -s " + disk(r) + " unit MiB print free"; })),
                 ro(act("SMART", [disk](D r, V) { return "pkexec smartctl -H -A " + disk(r); })), tty(act("UNLOCK LUKS", [](D r, V) { return "udisksctl unlock -b " + q(r["path"]); })), sure(act("LOCK LUKS", [](D r, V) { return "udisksctl lock -b " + q(r["path"]); })),
                 tty(act("CHECK FS (RO)", [](D r, V) { return "sudo fsck -n " + q(r["path"]); })),
                 tty(ask("new filesystem label", act("LABEL…", [](D r, V v) { return "case " + q(r["fstype"]) + " in ext*) sudo e2label " + q(r["path"]) + " " + q(v) + ";; btrfs) sudo btrfs filesystem label " + q(r["mountpoint"].isEmpty() ? r["path"] : r["mountpoint"]) + " " + q(v)
                     + ";; vfat) sudo fatlabel " + q(r["path"]) + " " + q(v) + ";; *) echo 'unsupported filesystem';; esac"; }))),
                 tty(bad(ask("filesystem: ext4 | btrfs | xfs | vfat | exfat", act("FORMAT…", [](D r, V v) { return "echo THIS ERASES " + q(r["path"]) + "; lsblk " + q(r["path"]) + "; printf 'type YES to format as %s: ' " + q(v) + "; read a; [ \"$a\" = YES ] && sudo mkfs."
                     + QString(v).remove(QRegularExpression("[^a-z0-9]")) + " " + q(r["path"]); })))),
                 bad(act("POWER OFF", [disk](D r, V) { return "udisksctl power-off -b " + disk(r); }))};
        d.global = {one("DF", "df -h -x tmpfs -x devtmpfs -x efivarfs"), act("IO STATS", [this](D, V) { return c.has("iostat") ? QString("iostat -dxh 1 2 | tail -n +4") : QString("awk '$4>0 {printf \"%-12s reads %-10s writes %s\\n\", $3, $4, $8}' /proc/diskstats"); }),
                    ask("path, e.g. /home or /var", act("LARGEST DIRS…", [](D, V v) { return "du -xh --max-depth=1 " + q(v) + " 2>/dev/null | sort -h | tail -n 20"; })), sure(one("FSTRIM", "pkexec fstrim -av")),
                    iff([this] { return c.has("partitionmanager") || c.has("gparted"); }, ro(act("PARTITION MANAGER", [this](D, V) { return launch(c.has("partitionmanager") ? "partitionmanager" : "gparted"); })))};

        View f;
        f.key = "filesystems", f.label = "FILESYSTEMS", f.columns = {{"MOUNTPOINT", 28}, {"SOURCE", 26}, {"FS", 8}, {"SIZE", 8, true}, {"USED", 8, true}, {"USE", 5, true}, {"OPTIONS", 0}};
        f.query = [] { return QString("findmnt -J --real -o TARGET,SOURCE,FSTYPE,SIZE,USED,USE%,OPTIONS"); };
        f.parse = [](const QString& out) {
            QList<Row> rows;
            std::function<void(const QJsonArray&)> walk = [&](const QJsonArray& list) {
                for (const QJsonValue& x : list) {
                    const QJsonObject o = x.toObject();
                    auto s = [&](const char* k) { return o[QLatin1String(k)].toString(); };
                    rows << Row{{s("target"), s("source"), s("fstype"), s("size"), s("used"), s("use%"), s("options")}, {{"target", s("target")}, {"source", s("source")}}};
                    walk(o["children"].toArray());
                }
            };
            walk(listOf(out, "filesystems"));
            return rows;
        };
        f.row = {ro(act("OPEN", [this](D r, V) { return launch(files() + " " + q(r["target"])); })), ro(act("USAGE", [](D r, V) { return "df -h " + q(r["target"]) + "; echo; du -xh --max-depth=1 " + q(r["target"]) + " 2>/dev/null | sort -h | tail -n 15"; })),
                 bad(act("UNMOUNT", [](D r, V) { return "pkexec umount " + q(r["target"]); })), sure(act("REMOUNT RO", [](D r, V) { return "pkexec mount -o remount,ro " + q(r["target"]); })), act("REMOUNT RW", [](D r, V) { return "pkexec mount -o remount,rw " + q(r["target"]); })};
        f.global = {one("FSTAB", "cat /etc/fstab"), tty(one("EDIT FSTAB", "sudoedit /etc/fstab")), sure(one("MOUNT -A", "pkexec mount -a && echo ok")), one("SWAP", "swapon --show; echo; zramctl 2>/dev/null")};

        View s;
        s.key = "smart", s.label = "SMART", s.needs = {"smartctl"}, s.rootQuery = true, s.hint = "SMART needs root: press ^R to read the health of all disks";
        s.columns = {{"DISK", 14}, {"MODEL", 30}, {"SIZE", 8, true}, {"BUS", 6}, {"HEALTH", 0}};
        s.query = [] {
            return "pkexec sh -c " + q("lsblk -dnpo NAME,TYPE | while read -r dev type; do [ \"$type\" = disk ] || continue; case \"$dev\" in /dev/zram*|/dev/loop*) continue ;; esac; "
                "health=$(smartctl -H \"$dev\" 2>/dev/null | grep -iE 'overall-health|SMART Health Status' | sed 's/.*: *//'); "
                "printf '%s|%s|%s|%s|%s\\n' \"$dev\" \"$(lsblk -dno MODEL \"$dev\" | xargs)\" \"$(lsblk -dno SIZE \"$dev\" | xargs)\" \"$(lsblk -dno TRAN \"$dev\" | xargs)\" \"${health:-unknown}\"; done");
        };
        s.parse = [](const QString& out) { QList<Row> r = pipeRows(out, {"disk", "model", "size", "tran", "health"}); for (Row& x : r) x.alert = !x.d["health"].contains("PASSED") && !x.d["health"].contains("OK"); return r; };
        auto smart = [](const QString& l, const QString& args) { return act(l, [args](D r, V) { return "pkexec smartctl " + args + " " + q(r["disk"]); }); };
        s.row = {ro(smart("FULL REPORT", "-a")), ro(smart("ERROR LOG", "-l error")), smart("SHORT TEST", "-t short"), sure(smart("LONG TEST", "-t long")), ro(smart("TEST RESULTS", "-l selftest"))};

        View b;
        b.key = "btrfs", b.label = "BTRFS", b.needs = {"btrfs"}, b.rootQuery = true, b.hint = "listing subvolumes needs root: press ^R", b.nameCol = 3;
        b.columns = {{"ID", 7, true}, {"GEN", 9, true}, {"PARENT", 8, true}, {"PATH", 0}};
        b.query = [] { return QString("pkexec btrfs subvolume list -p /"); };
        b.parse = [](const QString& out) {
            static const QRegularExpression re("^ID (\\d+) gen (\\d+) parent (\\d+) top level \\d+ path (.+)$");
            QList<Row> r;
            for (const QString& l : linesOf(out)) if (const auto m = re.match(l); m.hasMatch()) r << Row{{m.captured(1), m.captured(2), m.captured(3), m.captured(4)}, {{"id", m.captured(1)}}};
            return r;
        };
        b.row = {ro(act("SHOW", [](D r, V) { return "pkexec btrfs subvolume show -r " + r["id"] + " /"; }))};
        auto snapper = [this] { return c.has("snapper"); };
        b.global = {one("USAGE", "pkexec btrfs filesystem usage -h /"), one("DEVICE STATS", "pkexec btrfs device stats /"), sure(one("SCRUB START", "pkexec btrfs scrub start /")), one("SCRUB STATUS", "pkexec btrfs scrub status /"),
                    one("BALANCE STATUS", "pkexec btrfs balance status /"), iff(snapper, one("SNAPPER LIST", "pkexec snapper list")),
                    iff(snapper, ask("description", act("SNAPPER SNAPSHOT…", [](D, V v) { return "pkexec snapper create --description " + q(v) + " && echo created"; })))};
        return {d, f, s, b};
    }
    View snapshots() {
        const QString sn = "pkexec snapper -c root";
        View v;
        v.key = "snapshots", v.label = "SNAPSHOTS", v.needs = {"snapper"}, v.rootQuery = true, v.hint = "reading snapshots needs root: press ^R or LOAD", v.empty = "no snapshots yet: CREATE… takes one", v.nameCol = 4;
        v.columns = {{"#", 6, true}, {"TYPE", 8}, {"DATE", 22}, {"CLEANUP", 10}, {"DESCRIPTION", 0}};
        v.query = [sn] { return sn + " --csvout --separator '|' list --columns number,type,date,cleanup,description"; };
        v.parse = [](const QString& out) {
            static const QRegularExpression re("^[1-9]\\d*\\|");
            QList<Row> r;
            for (const QString& l : linesOf(out)) if (re.match(l).hasMatch()) r.prepend(Row{{l.section('|', 0, 0), l.section('|', 1, 1), l.section('|', 2, 2), l.section('|', 3, 3), l.section('|', 4)}, {{"num", l.section('|', 0, 0)}}});
            return r;
        };
        v.info = [p = v.parse](const QString& out) { const int n = int(p(out).size()); return QString("%1 snapshot%2").arg(n).arg(n == 1 ? "" : "s"); };
        v.row = {ro(act("WHAT CHANGED", [sn](D r, V) { return sn + " status " + r["num"] + "..0 | head -n 80"; })), rooted(bad(act("DELETE", [sn](D r, V) { return sn + " delete " + r["num"]; }))),
                 tty(bad(act("ROLL BACK TO THIS", [sn](D r, V) { return "echo 'Rolling back to snapshot " + r["num"] + ". The running system stays as it is until you restart.'; " + sn + " rollback " + r["num"] + " && echo 'Done. Restart to boot into it.'"; })))};
        v.global = {own("LOAD", [this](D) { c.reload(); }), rooted(ask("what this snapshot is for", act("CREATE…", [sn](D, V x) { return sn + " create --cleanup-algorithm number --description " + q(x) + " && echo created"; }))),
                    rooted(sure(one("CLEAN UP", sn + " cleanup number && echo 'old snapshots removed by the number rule'"))), one("SPACE USED", "pkexec btrfs filesystem du -s /.snapshots 2>/dev/null || echo 'could not measure /.snapshots'"),
                    iff([this] { return c.has("btrfs-assistant"); }, one("BTRFS ASSISTANT", launch("btrfs-assistant-launcher")))};
        return v;
    }

    // ---------------------------------------------------------------- COMPUTE
    QString engine() const { const QString e = c.opt["engine"]; return !e.isEmpty() && c.has(e) ? e : c.has("podman") ? "podman" : c.has("docker") ? "docker" : "podman"; }
    QList<View> containers() {
        auto e = [this](const QString& l, const QString& cmd) { return act(l, [this, cmd](D r, V v) { return engine() + " " + QString(cmd).replace("{id}", q(r["id"])).replace("{name}", q(r["name"])).replace("{v}", q(v)); }); };
        auto either = [this] { return c.has("podman") || c.has("docker"); };
        auto both = [this] { return c.has("podman") && c.has("docker"); };
        auto which = [&](const QString& l, const QString& name) { Action a = own(l, [this, name](D) { c.set("engine", name); }); a.when = both, a.active = [this, name] { return engine() == name; }; return a; };
        const QList<Action> shared{which("PODMAN", "podman"), which("DOCKER", "docker"), iff(either, e("INFO", "info 2>&1 | head -n 50")), iff(either, e("DISK USAGE", "system df")), iff(either, bad(e("PRUNE ALL", "system prune -f")))};
        View v;
        v.key = "containers", v.label = "CONTAINERS", v.needs = {"podman", "docker"}, v.autoRefresh = 5000, v.empty = "no containers", v.nameCol = 1;
        v.columns = {{"STATE", 9}, {"NAME", 24}, {"IMAGE", 34}, {"STATUS", 22}, {"PORTS", 0}};
        v.query = [this] { return engine() + " ps -a --format '{{.ID}}|{{.Names}}|{{.Image}}|{{.State}}|{{.Status}}|{{.Ports}}'"; };
        v.info = [this](const QString&) { return "engine: " + engine(); };
        v.parse = [](const QString& out) {
            static const QRegularExpression ended("exited \\([1-9]", QRegularExpression::CaseInsensitiveOption), box("^\\[|\\]$");
            QList<Row> r = pipeRows(out, {"id", "name", "image", "state", "status", "ports"}, {3, 1, 2, 4, 5});
            for (Row& x : r) x.cells[1].remove(box), x.alert = ended.match(x.d["status"]).hasMatch();
            return r;
        };
        v.row = {e("START", "start {id}"), sure(e("STOP", "stop {id}")), e("RESTART", "restart {id}"), ro(e("LOGS", "logs --tail 80 {id}")), tty(e("SHELL", "exec -it {id} sh -c 'command -v bash >/dev/null && exec bash || exec sh'")),
                 ro(e("INSPECT", "inspect {id} | head -n 120")), ro(e("STATS", "stats --no-stream {id}")), ro(e("TOP", "top {id}")), e("PAUSE", "pause {id}"), e("UNPAUSE", "unpause {id}"), tty(e("FOLLOW LOGS", "logs -f --tail 50 {id}")), bad(e("REMOVE", "rm -f {id}"))};
        v.global = shared + QList<Action>{tty(ask("image, e.g. docker.io/library/alpine", e("RUN…", "run --rm -it {v}"))), e("STATS ALL", "stats --no-stream"), bad(e("PRUNE STOPPED", "container prune -f"))};
        View i;
        i.key = "images", i.label = "IMAGES", i.needs = v.needs, i.empty = "no images", i.nameCol = 1, i.columns = {{"ID", 14}, {"REPOSITORY", 46}, {"TAG", 16}, {"SIZE", 10, true}, {"CREATED", 0}};
        i.query = [this] { return engine() + " images --format '{{.ID}}|{{.Repository}}|{{.Tag}}|{{.Size}}|{{.CreatedSince}}'"; };
        i.parse = [](const QString& out) { return pipeRows(out, {"id", "repo", "tag", "size", "created"}); };
        i.row = {tty(act("RUN", [this](D r, V) { return engine() + " run --rm -it " + q(r["repo"] + ":" + r["tag"]); })), act("PULL UPDATE", [this](D r, V) { return engine() + " pull " + q(r["repo"] + ":" + r["tag"]); }),
                 ro(e("INSPECT", "image inspect {id} | head -n 80")), ro(e("HISTORY", "history {id}")), bad(e("REMOVE", "rmi {id}"))};
        i.global = shared + QList<Action>{ask("image, e.g. docker.io/library/debian:stable", e("PULL…", "pull {v}")), ask("search term", e("SEARCH…", "search --limit 20 {v}")), sure(e("PRUNE DANGLING", "image prune -f"))};
        View o;
        o.key = "volumes", o.label = "VOLUMES", o.needs = v.needs, o.empty = "no volumes", o.columns = {{"NAME", 40}, {"DRIVER", 10}, {"MOUNTPOINT", 0}};
        o.query = [this] { return engine() + " volume ls --format '{{.Name}}|{{.Driver}}|{{.Mountpoint}}'"; };
        o.parse = [](const QString& out) { return pipeRows(out, {"name", "driver", "mountpoint"}); };
        o.row = {ro(e("INSPECT", "volume inspect {name}")), bad(e("REMOVE", "volume rm {name}"))};
        o.global = shared + QList<Action>{ask("volume name", e("CREATE…", "volume create {v}")), bad(e("PRUNE UNUSED", "volume prune -f"))};
        View n;
        n.key = "networks", n.label = "NETWORKS", n.needs = v.needs, n.empty = "no networks", n.nameCol = 1, n.columns = {{"ID", 14}, {"NAME", 30}, {"DRIVER", 0}};
        n.query = [this] { return engine() + " network ls --format '{{.ID}}|{{.Name}}|{{.Driver}}'"; };
        n.parse = [](const QString& out) { return pipeRows(out, {"id", "name", "driver"}); };
        n.row = {ro(e("INSPECT", "network inspect {name}")), bad(e("REMOVE", "network rm {name}"))};
        n.global = shared + QList<Action>{ask("network name", e("CREATE…", "network create {v}")), sure(e("PRUNE UNUSED", "network prune -f"))};
        View p;
        p.key = "pods", p.label = "PODS", p.needs = {"podman"}, p.empty = "no pods", p.nameCol = 1, p.columns = {{"ID", 14}, {"NAME", 30}, {"STATUS", 12}, {"CONTAINERS", 0}};
        p.query = [] { return QString("podman pod ps --format '{{.ID}}|{{.Name}}|{{.Status}}|{{.NumberOfContainers}}'"); };
        p.parse = [](const QString& out) { return pipeRows(out, {"id", "name", "status", "count"}); };
        auto pod = [](const QString& l, const QString& verb, const QString& tail = "") { return act(l, [verb, tail](D r, V) { return "podman pod " + verb + " " + q(r["id"]) + tail; }); };
        p.row = {pod("START", "start"), sure(pod("STOP", "stop")), pod("RESTART", "restart"), ro(pod("INSPECT", "inspect", " | head -n 80")), bad(pod("REMOVE", "rm -f"))};
        p.global = shared;
        return {v, i, o, n, p};
    }
    QList<View> virt() {
        auto v = [this] { return "virsh -c " + c.opt["virt"] + " "; };
        auto d = [v](const QString& l, const QString& verb, const QString& tail = "") { return act(l, [v, verb, tail](D r, V x) { return v() + verb + " " + q(r["name"]) + (x.isEmpty() ? QString() : " " + q(x)) + tail; }); };
        auto g = [v](const QString& l, const QString& verb) { return act(l, [v, verb](D, V) { return v() + verb; }); };
        View a;
        a.key = "libvirt", a.label = "LIBVIRT", a.needs = {"virsh"}, a.autoRefresh = 5000, a.empty = "no virtual machines on this connection", a.nameCol = 3, a.columns = {{"ID", 5, true}, {"STATE", 12}, {"AUTOSTART", 10}, {"NAME", 0}};
        a.query = [v] { return v() + "list --all; echo '#AUTO'; " + v() + "list --all --autostart --name"; };
        a.info = [this](const QString&) { return c.opt["virt"]; };
        a.parse = [](const QString& out) {
            static const QRegularExpression re("^\\s*(\\d+|-)\\s+(\\S+)\\s+(.+?)\\s*$");
            QStringList starts;
            for (const QString& l : linesOf(out.section("#AUTO", 1))) starts << l.trimmed();
            QList<Row> r;
            for (const QString& l : linesOf(out.section("#AUTO", 0, 0)))
                if (const auto m = re.match(l); m.hasMatch()) r << Row{{m.captured(1), m.captured(3), starts.contains(m.captured(2)) ? "yes" : "-", m.captured(2)}, {{"name", m.captured(2)}, {"state", m.captured(3)}}, m.captured(3).contains("crashed") || m.captured(3).contains("blocked")};
            return r;
        };
        a.row = {d("START", "start"), sure(d("SHUTDOWN", "shutdown")), sure(d("REBOOT", "reboot")),
                 ro(act("VIEWER", [this](D r, V) { return launch(c.has("virt-viewer") ? "virt-viewer -c " + c.opt["virt"] + " " + q(r["name"]) : "virt-manager --connect " + c.opt["virt"] + " --show-domain-console " + q(r["name"])); })),
                 ro(act("INFO", [v](D r, V) { return v() + "dominfo " + q(r["name"]) + "; " + v() + "domifaddr " + q(r["name"]) + " 2>/dev/null; " + v() + "domblklist " + q(r["name"]); })), d("SUSPEND", "suspend"), d("RESUME", "resume"), bad(d("FORCE OFF", "destroy")),
                 tty(d("CONSOLE", "console")), ro(d("SNAPSHOTS", "snapshot-list")), ask("snapshot name", d("SNAPSHOT…", "snapshot-create-as")), bad(ask("snapshot name to revert to", d("REVERT…", "snapshot-revert"))), d("AUTOSTART ON", "autostart"),
                 act("AUTOSTART OFF", [v](D r, V) { return v() + "autostart --disable " + q(r["name"]); }), tty(d("EDIT XML", "edit")), bad(act("UNDEFINE", [v](D r, V) { return v() + "undefine " + q(r["name"]) + " --nvram 2>/dev/null || " + v() + "undefine " + q(r["name"]); }))};
        a.global = {choice("SYSTEM", "virt", "qemu:///system"), choice("SESSION", "virt", "qemu:///session"), iff([this] { return c.has("virt-manager"); }, ro(act("VIRT-MANAGER", [this](D, V) { return launch("virt-manager --connect " + c.opt["virt"]); }))),
                    g("NETWORKS", "net-list --all"), g("STORAGE POOLS", "pool-list --all --details"), g("NODE", "nodeinfo"), one("HOST CHECK", "virt-host-validate qemu 2>&1 | head -n 40"), one("KVM", "lsmod | grep -E '^kvm'; ls -l /dev/kvm"),
                    one("DAEMONS", sys::on("systemctl status libvirtd.service virtqemud.socket --no-pager 2>&1 | head -n 30", "rc-service libvirtd status"))};
        View i;
        i.key = "incus", i.label = "INCUS", i.needs = {"incus"}, i.autoRefresh = 5000, i.empty = "no incus instances", i.nameCol = 2;
        i.columns = {{"STATE", 9}, {"TYPE", 10}, {"NAME", 24}, {"IPV4", 16}, {"MEMORY", 9, true}, {"SNAPS", 6, true}, {"IMAGE", 0}};
        i.query = [] { return QString("incus list --format json"); };
        i.parse = [](const QString& out) {
            QList<Row> r;
            for (const QJsonValue& x : listOf(out)) {
                const QJsonObject o = x.toObject(), state = o["state"].toObject(), nets = state["network"].toObject(), conf = o["config"].toObject();
                QString ip;
                for (auto it = nets.begin(); it != nets.end() && ip.isEmpty(); ++it) if (it.key() != "lo") for (const QJsonValue& a : it.value().toObject()["addresses"].toArray()) if (a["family"].toString() == "inet") { ip = a["address"].toString(); break; }
                r << Row{{o["status"].toString().toLower(), o["type"].toString(), o["name"].toString(), ip, state.contains("memory") ? bytes(state["memory"].toObject()["usage"].toDouble()) : "-", QString::number(o["snapshots"].toArray().size()),
                          conf["image.description"].toString(conf["image.os"].toString())}, {{"name", o["name"].toString()}, {"type", o["type"].toString()}}};
            }
            return r;
        };
        auto u = [](const QString& l, const QString& verb, const QString& tail = "") { return act(l, [verb, tail](D r, V x) { return "incus " + verb + " " + q(r["name"]) + (x.isEmpty() ? QString() : " " + q(x)) + tail; }); };
        auto words = [](const QString& v) { QStringList w; for (const QString& s : wordsOf(v)) w << q(s); return w.join(' '); };
        i.row = {u("START", "start"), sure(u("STOP", "stop")), u("RESTART", "restart"), tty(u("SHELL", "exec", " -- sh -c 'command -v bash >/dev/null && exec bash || exec sh'")), ro(u("INFO", "info")),
                 tty(act("CONSOLE", [](D r, V) { return "incus console " + q(r["name"]) + (r["type"] == "virtual-machine" ? " --type=vga" : ""); })), ask("snapshot name", u("SNAPSHOT…", "snapshot create")), bad(ask("snapshot name to restore", u("RESTORE…", "snapshot restore"))),
                 ro(u("CONFIG", "config show")), u("PAUSE", "pause"), u("RESUME", "resume"), bad(u("FORCE STOP", "stop --force")), bad(u("DELETE", "delete --force"))};
        i.global = {tty(ask("image and name, e.g. images:archlinux/current mybox", act("LAUNCH…", [words](D, V x) { return "incus launch " + words(x); }))), tty(ask("image and name, e.g. images:debian/12 myvm", act("LAUNCH VM…", [words](D, V x) { return "incus launch --vm " + words(x); }))),
                    one("LOCAL IMAGES", "incus image list"), ask("filter, e.g. arch", act("REMOTE IMAGES…", [](D, V x) { return "incus image list images: " + q(x) + " 2>&1 | head -n 60"; })), one("STORAGE", "incus storage list"), one("NETWORKS", "incus network list"), one("PROFILES", "incus profile list")};
        return {a, i};
    }
    // The local models. Nothing is asked of huggingface.co before SEARCH… or DOWNLOAD.
    static QString noxServer() {                                      // where NOX's model answers, as NOX wrote it last
        QFile f(qEnvironmentVariable("XDG_STATE_HOME", QDir::homePath() + "/.local/state") + "/zoria/nox/now.json");
        const QString s = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll())["server"].toString() : QString();
        return s.isEmpty() ? QString("http://127.0.0.1:8080") : s;
    }
    static QString hub() { return qEnvironmentVariable("ZORIA_HF_BASE", "https://huggingface.co"); }
    static QString gb(double n) { return n >= 1073741824 ? QString::number(n / 1073741824, 'f', 1) + " GB" : QString::number(std::max(1.0, std::round(n / 1048576))) + " MB"; }
    struct Ai { QJsonArray servers, files; bool llama = false; struct P { QString pid, port; double rss; int gpu; }; QList<P> procs; QList<QPair<QString, double>> partial; };
    static Ai readAi(const QString& out) {
        static const QRegularExpression cut("^#(?:PS|GPU|PART)$", QRegularExpression::MultilineOption), ps("^\\s*(\\d+)\\s+(\\d+)\\s+(.*)$"), port("--port[= ](\\d+)"), use("^\\s*(\\d+),\\s*(\\d+)"), part("^(\\d+) (.*)\\.part$");
        const QStringList p = out.split(cut);
        const QJsonObject o = QJsonDocument::fromJson(p.value(0).toUtf8()).object();
        Ai a;
        a.servers = o["servers"].toArray(), a.files = o["files"].toArray(), a.llama = !o["llama_server"].toString().isEmpty();
        QHash<QString, int> gpu;
        for (const QString& l : linesOf(p.value(2))) if (const auto m = use.match(l); m.hasMatch()) gpu[m.captured(1)] = m.captured(2).toInt();
        for (const QString& l : linesOf(p.value(1))) if (const auto m = ps.match(l); m.hasMatch()) a.procs << Ai::P{m.captured(1), port.match(m.captured(3)).captured(1), m.captured(2).toDouble() * 1024, gpu.value(m.captured(1))};
        for (const QString& l : linesOf(p.value(3))) if (const auto m = part.match(l); m.hasMatch()) a.partial << qMakePair(m.captured(2), m.captured(1).toDouble());
        return a;
    }
    static const Ai::P* procOf(const Ai& a, const QString& url) { const QString port = url.section(':', -1).remove('/'); for (const auto& p : a.procs) if (!p.port.isEmpty() && p.port == port) return &p; return nullptr; }
    QString listing() const {
        return "ZORIA_NOX_MORE_DIRS=" + q(modelDir()) + " " + q(c.nox) + " --models --server " + q(noxServer()) + "; echo; echo '#PS'; ps -eo pid=,rss=,args= | grep -E '[l]lama-server|[o]llama serve'"
               "; echo '#GPU'; nvidia-smi --query-compute-apps=pid,used_memory --format=csv,noheader,nounits 2>/dev/null; echo '#PART'; for f in " + q(modelDir()) + "/*.part; do [ -f \"$f\" ] && echo \"$(stat -c %s \"$f\") $f\"; done; true";
    }
    QList<View> models() {
        auto whole = [](D r) { return r["partial"].isEmpty(); };
        auto file = [](D r) { return q(r["path"] + (r["partial"].isEmpty() ? "" : ".part")); };
        View m;
        m.key = "aimodels", m.label = "AI MODELS", m.needs = {"nox", "zoria-nox"}, m.autoRefresh = 4000, m.empty = "no GGUF model here yet: GET MODELS downloads one", m.nameCol = 2, m.columns = {{"STATE", 24}, {"SIZE", 10, true}, {"MODEL", 0}};
        m.query = [this] { return listing(); };
        m.info = [](const QString& out) { const Ai a = readAi(out); return (a.llama ? QString() : QString("llama-server is not installed (the llama-cpp package) · ")) + (a.servers.isEmpty() ? QString("nothing is serving") : QString("%1 serving").arg(a.servers.size())) + " · " + modelDir().replace(QDir::homePath(), "~"); };
        m.parse = [this](const QString& out) {
            const Ai a = readAi(out);
            QList<Row> r;
            for (const auto& p : a.partial) { const QString j = c.job(p.first), n = p.first.section('/', -1); r << Row{{(j == "downloading" ? "downloading " : "stopped at ") + gb(p.second), "", n}, {{"path", p.first}, {"name", n}, {"partial", "1"}}}; }
            for (const QJsonValue& f : a.files) {
                const QString name = f["name"].toString();
                QString at;
                for (const QJsonValue& s : a.servers) { QString w = s["model"].toString().section('/', -1); if (w.endsWith(".gguf")) w.chop(5); if (w == name) at = s["url"].toString().section("//", 1); }
                r << Row{{at.isEmpty() ? "-" : "serving " + at, gb(f["size"].toDouble()), name}, {{"path", f["path"].toString()}, {"name", name}, {"size", QString::number(qint64(f["size"].toDouble()))}, {"serving", at}}};
            }
            return r;
        };
        auto serve = [this, whole](const QString& label, const QString& what, bool red = false) {
            Action a = own(label, [this, what](D r) { c.model(what, r["path"]); });
            a.when = [this] { return c.modelCan("whole", ""); };
            a.danger = red, a.fits = [this, what, whole](D r) { return whole(r) && c.modelCan(what, r["path"]); };
            return a;
        };
        Action cancel = own("CANCEL DOWNLOAD", [this](D r) { c.download("", r["path"], 0); });
        cancel.when = [this] { return c.modelCan("partial", ""); };
        m.row = {serve("START", "start"), serve("RESTART WITH THIS", "restart"), serve("STOP", "stop", true), serve("KEEP FOR THIS MODEL", "keep"), serve("AS IT WAS", "back"), cancel, ro(act("INFO", [file](D r, V) { return "ls -lh " + file(r) + "; file -b " + file(r) + " | cut -c1-200"; })), bad(act("TO THE TRASH", [file](D r, V) { return "gio trash " + file(r); }))};
        m.global = {own("GET MODELS", [this](D) { c.goTo("aiget"); }), own("LLAMA SETUP", [this](D) { c.goTo("aisetup"); }), ro(act("FOLDER", [](D, V) { return "mkdir -p " + q(modelDir()) + " && " + launch("xdg-open " + q(modelDir())); })), ro(one("GPU", "nvidia-smi 2>/dev/null || echo 'no nvidia-smi here'"))};
        View s;
        s.key = "aiservers", s.label = "AI SERVERS", s.needs = m.needs, s.autoRefresh = 4000, s.empty = "no inference server answers on this computer", s.nameCol = 5;
        s.columns = {{"ADDRESS", 24}, {"CONTEXT", 9, true}, {"PID", 8, true}, {"MEMORY", 10, true}, {"GPU", 10, true}, {"MODEL", 0}};
        s.query = m.query;
        s.parse = [](const QString& out) {
            const Ai a = readAi(out);
            QList<Row> r;
            for (const QJsonValue& x : a.servers) {
                const QString url = x["url"].toString();
                const auto* p = procOf(a, url);
                r << Row{{url.section("//", 1), x["n_ctx"].toInt() ? QString::number(x["n_ctx"].toInt()) : "-", p ? p->pid : "-", p ? gb(p->rss) : "-", p && p->gpu ? QString::number(p->gpu) + " MiB" : "-", x["model"].toString()}, {{"url", url}, {"pid", p ? p->pid : ""}}};
            }
            return r;
        };
        s.row = {bad(act("STOP", [](D r, V) { return r["pid"].isEmpty() ? QString("echo 'its process is not known here'") : "kill " + q(r["pid"]); })), ro(act("PROPS", [](D r, V) { return "curl -fsS --max-time 5 " + q(r["url"] + "/props") + " | head -c 4000"; }))};
        s.global = {own("MODELS", [this](D) { c.goTo("aimodels"); })};
        View g;
        g.key = "aiget", g.label = "GET MODELS", g.needs = m.needs, g.empty = "SEARCH… asks huggingface.co for GGUF models (nothing is asked until then)", g.nameCol = 3, g.columns = {{"DOWNLOADS", 11, true}, {"LIKES", 7, true}, {"UPDATED", 12}, {"REPOSITORY", 0}};
        g.query = [this] { return !c.opt.contains("hfQuery") ? QString("true") : "curl -fsS --max-time 25 -G " + q(hub() + "/api/models") + " --data-urlencode " + q("search=" + c.opt["hfQuery"]) + " --data-urlencode filter=gguf --data-urlencode sort=downloads --data-urlencode direction=-1 --data-urlencode limit=40"; };
        g.info = [this](const QString&) { return c.opt.contains("hfQuery") ? "\"" + c.opt["hfQuery"] + "\" at " + hub().section("//", 1) : QString(); };
        g.parse = [](const QString& out) {
            QList<Row> r;
            for (const QJsonValue& x : listOf(out)) { const QString id = x["id"].toString(x["modelId"].toString()); r << Row{{QString::number(x["downloads"].toInt()), QString::number(x["likes"].toInt()), x["lastModified"].toString(x["createdAt"].toString()).left(10), id}, {{"repo", id}}}; }
            return r;
        };
        g.row = {own("FILES", [this](D r) { c.opt["hfRepo"] = r["repo"]; c.goTo("aifiles"); }), ro(act("PAGE", [](D r, V) { return launch("xdg-open " + q(hub() + "/" + r["repo"])); }))};
        Action look;
        look.label = "SEARCH…", look.input = "what to look for (a model's name, for example qwen coder)", look.setOpt = "hfQuery";
        g.global = {look, own("MODELS", [this](D) { c.goTo("aimodels"); })};
        View f;
        f.key = "aifiles", f.label = "FILES", f.needs = m.needs, f.empty = "pick a repository in GET MODELS first", f.nameCol = 2, f.columns = {{"SIZE", 10, true}, {"STATE", 14}, {"FILE", 0}};
        f.query = [this] { return c.opt["hfRepo"].isEmpty() ? QString("true") : "curl -fsS --max-time 25 " + q(hub() + "/api/models/" + c.opt["hfRepo"] + "/tree/main?recursive=true"); };
        f.info = [this](const QString&) { return c.opt["hfRepo"].isEmpty() ? QString() : c.opt["hfRepo"] + " → " + modelDir().replace(QDir::homePath(), "~"); };
        f.parse = [this](const QString& out) {
            QList<Row> r;
            for (const QJsonValue& x : listOf(out)) {
                const QString p = x["path"].toString();
                if (x["type"].toString() != "file" || !p.endsWith(".gguf", Qt::CaseInsensitive) || p.contains("mmproj", Qt::CaseInsensitive)) continue;
                const double size = x["lfs"].toObject()["size"].toDouble(x["size"].toDouble());
                const QString j = c.job(modelDir() + "/" + p.section('/', -1));
                r << Row{{gb(size), j.isEmpty() ? "-" : j, p}, {{"repo", c.opt["hfRepo"]}, {"file", p}, {"size", QString::number(qint64(size))}}};
            }
            return r;
        };
        f.row = {own("DOWNLOAD", [this](D r) { c.download(r["repo"], r["file"], r["size"].toDouble()); })};
        f.global = {own("BACK", [this](D) { c.goTo("aiget"); }), own("MODELS", [this](D) { c.goTo("aimodels"); })};
        return {m, s, g, f, llamaSetup()};
    }
    // llama.cpp itself and what it reaches the cards with. Arch and its relatives have a package for each; elsewhere the
    // system's own package manager or a build of your own brings it, and OWN BUILD… says which one is used.
    View llamaSetup() {
        View v;
        v.key = "aisetup", v.label = "LLAMA SETUP", v.nameCol = 2, v.columns = {{"STATE", 22}, {"TO FETCH", 10, true}, {"PART", 12}, {"WHAT IT IS FOR", 0}};
        v.query = [] {
            QString s = "echo '#OWN'; echo " + q(llama::program()) + "; " + (llama::program().isEmpty() ? QString("echo") : q(llama::program()) + " --version 2>&1 | grep -m1 version || echo") + "; command -v pacman >/dev/null || exit 0; echo '#PAC'; pacman -Q";
            for (const llama::Part& p : llama::parts()) s += QString(" ") + p.package;
            s += " 2>/dev/null; echo '#SIZE'; for p in";
            for (const llama::Part& p : llama::parts()) s += QString(" ") + p.package;
            return s + "; do n=$(pacman -S --needed -p --print-format %s $p 2>/dev/null) && echo \"$p $(echo \"$n\" | awk '{s+=$1} END{printf \"%.0f\", s}')\"; done; true";
        };
        v.info = [](const QString& out) { const QStringList l = out.section("#OWN\n", 1).split('\n'); return l.value(0).isEmpty() ? QString("no llama-server here yet") : l.value(0).replace(QDir::homePath(), "~") + (l.value(1).isEmpty() ? QString() : "  ·  " + l.value(1).simplified()); };
        v.parse = [](const QString& out) {
            QList<Row> r;
            const QString mine = llama::kept().value("program").toString();
            if (!mine.isEmpty()) r << Row{{QFileInfo(mine).isExecutable() ? "in use" : "not there", "", "own build", QString(mine).replace(QDir::homePath(), "~")}, {{"own", "1"}, {"name", "own build"}}};
            if (!out.contains("#PAC\n")) {
                const QString p = QStandardPaths::findExecutable("llama-server");
                r << Row{{p.isEmpty() ? "not installed" : "installed", "", "llama.cpp", p.isEmpty() ? "install it with your system's package manager, with the backend of your card, or build it and say where with OWN BUILD…" : p + ": its backends were chosen when it was built"}, {{"name", "llama.cpp"}, {"unit", "llama-cpp"}}};
                return r;
            }
            const QString have = "\n" + out.section("#PAC\n", 1).section("#SIZE", 0, 0), sizes = "\n" + out.section("#SIZE\n", 1);
            auto of = [](const QString& in, const QString& p) { const auto at = in.indexOf("\n" + p + " "); return at < 0 ? QString() : in.mid(at + p.size() + 2).section('\n', 0, 0).trimmed(); };
            for (const llama::Part& p : llama::parts()) {
                const QString ver = of(have, p.package), size = of(sizes, p.package);
                if (ver.isEmpty() && size.isEmpty()) continue;      // this system's repositories do not have it
                r << Row{{ver.isEmpty() ? "not installed" : ver, ver.isEmpty() ? gb(size.toDouble()) : QString(), p.name, p.what}, {{"unit", p.package}, {"name", p.name}, {"in", ver.isEmpty() ? "" : "1"}, {"pac", "1"}}};
            }
            return r;
        };
        Action in = tty(act("INSTALL", [](D r, V) { return "sudo pacman -S --needed llama-cpp" + (r["unit"] == "llama-cpp" ? QString() : " " + q(r["unit"])); })), out = bad(tty(act("REMOVE", [](D r, V) { return "sudo pacman -Rs " + q(r["unit"]); })));
        in.fits = [](D r) { return r["pac"] == "1" && r["in"].isEmpty(); }, out.fits = [](D r) { return r["pac"] == "1" && r["in"] == "1"; };
        Action build;
        build.label = "OWN BUILD…", build.input = "path of a llama-server you built (~/llama.cpp/build/bin/llama-server)", build.setOpt = "llamaProgram";
        Action packaged = own("THE SYSTEM'S ONE", [this](D) { c.set("llamaProgram", ""); });
        packaged.when = [] { return !llama::kept().value("program").toString().isEmpty(); };
        v.row = {in, out};
        v.global = {own("MODELS", [this](D) { c.goTo("aimodels"); }), build, packaged, ro(act("CARDS", [](D, V) { return q(llama::program().isEmpty() ? QString("llama-server") : llama::program()) + " --list-devices"; })),
                    ro(act("SERVICE", [](D, V) { return llama::statusCommand(llama::init()); })), ro(act("ITS LOG", [](D, V) { return llama::logCommand(llama::init()); }))};
        return v;
    }

    // ---------------------------------------------------------------- NETWORK
    QList<View> network() {
        const QList<Action> shared{one("IP ADDR", "ip -brief addr"), one("ROUTES", "ip route"), one("DNS", "resolvectl status 2>/dev/null | head -n 30 || cat /etc/resolv.conf"), one("PING", "ping -c 3 -W 2 1.1.1.1")};
        auto nm = [](const QString& l, const QString& verb, const QString& tail = "") { return act(l, [verb, tail](D r, V) { return "nmcli connection " + verb + " id " + q(r["name"]) + tail; }); };
        View v;
        v.key = "connections", v.label = "CONNECTIONS", v.needs = {"nmcli"}, v.nameCol = 3, v.columns = {{"STATE", 12}, {"TYPE", 10}, {"DEVICE", 12}, {"CONNECTION", 0}}, v.empty = "NetworkManager knows no connections";
        v.query = [] { return QString("nmcli -t -f NAME,TYPE,DEVICE,STATE connection show"); };
        v.parse = [](const QString& out) {
            QList<Row> r;
            for (const QString& l : linesOf(out)) { const QStringList p = splitNm(l); r << Row{{p.value(3).isEmpty() ? "-" : p.value(3), p.value(1).replace("802-11-wireless", "wifi").replace("802-3-ethernet", "ethernet"), p.value(2).isEmpty() ? "-" : p.value(2), p[0]}, {{"name", p[0]}}}; }
            return r;
        };
        v.row = {nm("CONNECT", "up"), sure(nm("DISCONNECT", "down")), ro(nm("DETAILS", "show", " | grep -E '^(connection|ipv4|ipv6|IP4|IP6|GENERAL)\\.' | head -n 40")), bad(nm("DELETE", "delete"))};
        v.global = shared + QList<Action>{one("LISTENING", "ss -tulpn 2>/dev/null | head -n 40"), one("WIFI SCAN", "nmcli device wifi rescan 2>/dev/null; sleep 2; nmcli -f IN-USE,SSID,SIGNAL,SECURITY device wifi list"),
                                          tty(ask("SSID", act("WIFI CONNECT…", [](D, V x) { return "nmcli --ask device wifi connect " + q(x); })))};
        View s;
        s.key = s.native = "sockets", s.label = "WHO TALKS", s.nameCol = 1, s.columns = {{"STATE", 9}, {"PROGRAM", 22}, {"KIND", 5}, {"HERE", 28}, {"THERE", 0}}, s.empty = "no one talks";
        s.global = shared;
        View m;
        m.key = "map", m.label = "NET MAP", m.text = true, m.autoRefresh = 3000;
        const QString helper = c.zoria.isEmpty() ? QString() : q(c.zoria);
        m.query = [helper] { return helper.isEmpty() ? QString("ip -brief addr; echo; ip route; echo; ss -tun state established 2>/dev/null | head -n 60") : helper + " netmap map"; };
        m.global = shared;
        View t;
        t.key = "trace", t.label = "TRACE", t.text = true;
        t.query = [this, helper] { const QString to = q(c.opt.value("traceHost", "1.1.1.1")); return helper.isEmpty() ? "tracepath -n " + to + " 2>&1 || traceroute -n " + to + " 2>&1" : helper + " netmap trace " + to; };
        Action target;
        target.label = "TARGET…", target.input = "host or IP", target.setOpt = "traceHost";
        t.global = shared + QList<Action>{target, own("RETRACE", [this](D) { c.reload(); })};
        return {v, s, m, t};
    }
    View firewall() {
        View v;
        v.key = "firewall", v.label = "FIREWALL", v.needs = {"ufw"}, v.rootQuery = true, v.hint = "reading ufw rules needs root: press ^R or LOAD RULES", v.empty = "ufw has no rules", v.nameCol = 1, v.columns = {{"#", 5, true}, {"TO", 28}, {"ACTION", 12}, {"FROM", 0}};
        v.query = [] { return QString("pkexec ufw status numbered"); };
        v.info = [](const QString& out) { static const QRegularExpression re("Status:\\s*(\\w+)"); const auto m = re.match(out); return m.hasMatch() ? "ufw " + m.captured(1) : QString(); };
        v.parse = [](const QString& out) {
            static const QRegularExpression re("^\\[\\s*(\\d+)\\]\\s+(.+?)\\s{2,}((?:ALLOW|DENY|REJECT|LIMIT)(?:\\s+(?:IN|OUT|FWD))?)\\s+(.*)$");
            QList<Row> r;
            for (const QString& l : linesOf(out)) if (const auto m = re.match(l); m.hasMatch()) r << Row{{m.captured(1), m.captured(2), m.captured(3), m.captured(4)}, {{"num", m.captured(1)}, {"to", m.captured(2)}, {"from", m.captured(4)}}};
            return r;
        };
        v.row = {rooted(bad(act("DELETE RULE", [](D r, V) { return "pkexec ufw --force delete " + r["num"]; })))};
        v.global = {own("LOAD RULES", [this](D) { c.reload(); }), rooted(one("ENABLE", "pkexec ufw --force enable")), rooted(bad(one("DISABLE", "pkexec ufw disable"))),
                    rooted(ask("port/proto or service (e.g. 22/tcp)", act("ALLOW…", [](D, V x) { return "pkexec ufw allow " + q(x); }))), rooted(ask("port/proto or service", act("DENY…", [](D, V x) { return "pkexec ufw deny " + q(x); }))),
                    rooted(one("LIMIT SSH", "pkexec ufw limit ssh")), one("VERBOSE", "pkexec ufw status verbose"), iff([this] { return c.has("nft"); }, one("NFT RULESET", "pkexec nft list ruleset"))};
        return v;
    }

    // ---------------------------------------------------------------- USERS, PACKAGES
    View accounts() {
        auto users = [this] { return c.opt["accounts"] == "users"; };
        auto groups = [this] { return c.opt["accounts"] != "users"; };
        View v;
        v.key = "accounts", v.label = "ACCOUNTS", v.columns = {{"NAME", 18}, {"ID", 7, true}, {"GROUPS / MEMBERS", 44}, {"SHELL / HOME", 0}};
        v.query = [users] {
            return users() ? QString("getent passwd | awk -F: '($3>=1000 && $3<60000) || $3==0 {print $1\"|\"$3\"|\"$6\"|\"$7}' | while IFS='|' read -r u id home sh; do printf '%s|%s|%s|%s %s\\n' \"$u\" \"$id\" \"$(id -nG \"$u\" | tr ' ' ',')\" \"$sh\" \"$home\"; done")
                           : QString("getent group | awk -F: '{print $1\"|\"$3\"|\"$4\"|\"}' | sort -t'|' -k2 -n");
        };
        v.parse = [](const QString& out) { return pipeRows(out, {"name", "id", "groups", "rest"}); };
        v.row = {iff(users, ro(act("INFO", [](D r, V) { return "id " + q(r["name"]) + "; last -n 5 " + q(r["name"]) + " 2>/dev/null"; }))),
                 iff(users, ask("group name", act("ADD TO GROUP…", [](D r, V x) { return "pkexec gpasswd -a " + q(r["name"]) + " " + q(x); }))), iff(users, ask("group name", act("REMOVE FROM GROUP…", [](D r, V x) { return "pkexec gpasswd -d " + q(r["name"]) + " " + q(x); }))),
                 iff(users, ask("shell path (e.g. /usr/bin/fish)", act("SHELL…", [](D r, V x) { return "pkexec usermod -s " + q(x) + " " + q(r["name"]); }))), iff(users, tty(act("PASSWORD", [](D r, V) { return "sudo passwd " + q(r["name"]); }))),
                 iff(users, bad(act("LOCK", [](D r, V) { return "pkexec usermod -L " + q(r["name"]); }))), iff(users, act("UNLOCK", [](D r, V) { return "pkexec usermod -U " + q(r["name"]); })), iff(users, tty(bad(act("DELETE USER", [](D r, V) { return "sudo userdel -r " + q(r["name"]); })))),
                 iff(groups, ro(act("MEMBERS", [](D r, V) { return "getent group " + q(r["name"]); }))), iff(groups, ask("user name", act("ADD USER…", [](D r, V x) { return "pkexec gpasswd -a " + q(x) + " " + q(r["name"]); }))), iff(groups, bad(act("DELETE GROUP", [](D r, V) { return "pkexec groupdel " + q(r["name"]); })))};
        v.global = {choice("USERS", "accounts", "users"), choice("GROUPS", "accounts", "groups"), tty(ask("user name", act("NEW USER…", [](D, V x) { return "sudo useradd -m " + q(x) + " && sudo passwd " + q(x); }))),
                    ask("group name", act("NEW GROUP…", [](D, V x) { return "pkexec groupadd " + q(x); })), one("WHO", "who"), one("LAST LOGINS", "last -n 20 2>/dev/null"), one("SUDOERS", "getent group wheel sudo 2>/dev/null")};
        return v;
    }
    View packages() {
        View v;
        v.key = "packages", v.label = "UPDATES", v.needs = {"pacman"}, v.empty = "the system is up to date", v.columns = {{"PACKAGE", 32}, {"INSTALLED", 24}, {"AVAILABLE", 0}};
        v.query = [] { return QString("command -v checkupdates >/dev/null || { echo 'checkupdates is missing (pacman-contrib)'; exit 3; }; checkupdates; true"); };
        v.parse = [](const QString& out) { QList<Row> r; for (const QString& l : linesOf(out)) if (l.contains("->")) { const QStringList p = wordsOf(l); r << Row{{p[0], p.value(1), p.value(3)}, {{"pkg", p[0]}}}; } return r; };
        v.row = {ro(act("INFO", [](D r, V) { return "pacman -Qi " + q(r["pkg"]); })), ro(act("CHANGES", [](D r, V) { return "pacman -Qc " + q(r["pkg"]) + " | head -n 40"; }))};
        v.global = {tty(one("UPGRADE", "if command -v paru >/dev/null; then paru -Syu; elif command -v yay >/dev/null; then yay -Syu; else sudo pacman -Syu; fi")), ask("package name", act("SEARCH…", [](D, V x) { return "pacman -Ss " + q(x) + " | head -n 40"; })),
                    tty(ask("package name", act("INSTALL…", [](D, V x) { return "sudo pacman -S " + q(x); }))), tty(ask("package name", act("REMOVE…", [](D, V x) { return "sudo pacman -Rns " + q(x); }))), ask("file path", act("OWNER OF…", [](D, V x) { return "pacman -Qo " + q(x); })),
                    one("ORPHANS", "pacman -Qdtq || echo 'no orphaned packages'"), tty(one("REMOVE ORPHANS", "sudo pacman -Rns $(pacman -Qdtq)")), one("CACHE SIZE", "du -sh /var/cache/pacman/pkg"), sure(one("CLEAN CACHE", "pkexec paccache -rk2")),
                    one("HISTORY", "grep -E '\\[ALPM\\] (installed|upgraded|removed)' /var/log/pacman.log | tail -n 30")};
        return v;
    }

    // ---------------------------------------------------------------- HARDWARE
    View hardware() {
        View v;
        v.key = "devicesHw", v.label = "PCI & USB", v.nameCol = 3, v.columns = {{"BUS", 5}, {"ADDRESS", 10}, {"ID", 11}, {"DEVICE", 0}};
        v.query = [] { return QString("lspci -nn 2>/dev/null | sed 's/^/PCI|/'; lsusb 2>/dev/null | sed 's/^/USB|/'"); };
        v.parse = [](const QString& out) {
            static const QRegularExpression id("\\[([0-9a-f]{4}:[0-9a-f]{4})\\]"), wipe("\\s*\\[[0-9a-f]{4}:[0-9a-f]{4}\\]"), usb("^Bus (\\d+) Device (\\d+): ID ([0-9a-f]{4}:[0-9a-f]{4})\\s*(.*)$");
            QList<Row> r;
            for (const QString& l : linesOf(out)) {
                const QString bus = l.left(3), rest = l.mid(4);
                if (bus == "PCI") { const QString at = rest.section(' ', 0, 0), desc = rest.section(' ', 1); r << Row{{"PCI", at, id.match(desc).captured(1), QString(desc).remove(wipe)}, {{"bus", "PCI"}, {"addr", at}}}; }
                else if (const auto m = usb.match(rest); m.hasMatch()) r << Row{{"USB", m.captured(1) + ":" + m.captured(2), m.captured(3), m.captured(4)}, {{"bus", "USB"}, {"addr", m.captured(1) + ":" + m.captured(2)}}};
            }
            return r;
        };
        v.row = {ro(act("DETAILS", [](D r, V) { return r["bus"] == "PCI" ? "lspci -vk -s " + q(r["addr"]) : "lsusb -v -s " + q(r["addr"]) + " 2>/dev/null | head -n 60"; }))};
        v.global = {one("SENSORS", "sensors"), one("CPU", "lscpu"), one("MEMORY", "free -h; echo; swapon --show"), one("GPU", "lspci -k | grep -EA3 'VGA|3D|Display'"), one("DISKS", "lsblk -d -o NAME,MODEL,SIZE,ROTA,TRAN"),
                    one("INPUT DEVICES", "grep -E '^N:' /proc/bus/input/devices | cut -d'\"' -f2"), one("USB TREE", "lsusb -t")};
        return v;
    }
    View diag() {
        View v;
        v.key = v.native = "diag", v.label = "DIAGNOSTICS";
        v.global = {one("SENSORS", "sensors 2>/dev/null || echo 'lm_sensors not installed'"), one("GPU", "nvidia-smi 2>/dev/null || for c in /sys/class/drm/card[0-9]; do echo \"$c: $(grep -E 'DRIVER|PCI_ID' $c/device/uevent 2>/dev/null | tr '\\n' ' ')\"; done"),
                    one("BATTERY", "upower -i $(upower -e | grep -i bat | head -n 1) 2>/dev/null || echo 'no battery'"),
                    one("CPU FREQ", "grep -H . /sys/devices/system/cpu/cpu*/cpufreq/scaling_cur_freq 2>/dev/null | sed 's|/sys/devices/system/cpu/||; s|/cpufreq/scaling_cur_freq:| |'"),
                    one("THROTTLE LOG", sys::kernelLog({}, 5000) + " | grep -iE 'thermal|throttl|temperature above' | tail -n 30 || true")};
        if (!c.zoria.isEmpty()) v.global << one("TEXT SHEET", q(c.zoria) + " diag --text");
        return v;
    }
    View power() {
        View v;
        v.key = "power", v.label = "POWER", v.columns = {{"KEY", 24}, {"VALUE", 0}};
        v.info = [this](const QString&) { return c.sleepLocked() ? QString("sleep lock ON") : QString(); };
        v.query = [this] {
            return QString("echo 'SLEEP LOCK|%1'; echo \"PROFILE|$(powerprofilesctl get 2>/dev/null || echo 'power-profiles-daemon missing')\"; for d in $(upower -e 2>/dev/null | grep -i bat); do upower -i \"$d\" | "
                "awk -F': +' '/state|percentage|energy-rate|time to|capacity|model/{gsub(/^ +/, \"\", $1); print toupper($1) \"|\" $2}'; done; %2 --list --no-legend --no-pager 2>/dev/null | "
                "awk '{ w=$1; what=$6; mode=$NF; $1=$2=$3=$4=$5=$6=\"\"; $NF=\"\"; gsub(/^ +| +$/, \"\"); print \"INHIBIT \" w \"|\" what \" (\" mode \") \" $0 }'").arg(c.sleepLocked() ? "on: suspend and idle actions are blocked while SYSADMIN runs" : "off", sys::inhibitor());
        };
        v.parse = [](const QString& out) { return pipeRows(out, {"key", "value"}); };
        Action lock = own("SLEEP LOCK", [this](D) { c.sleepLock(); });
        lock.active = [this] { return c.sleepLocked(); };
        // the desktop's own ways, when this is its session; else logind's
        const bool desk = qEnvironmentVariable("ZORIA_REAL_SESSION") == "1" && QFile::exists("/usr/share/zoria/scripts/logout.sh");
        const QString by = !qEnvironmentVariable("WAYFIRE_SOCKET").isEmpty() ? "wayfire" : !qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE").isEmpty() ? "hyprland" : "labwc";
        const QString out = desk ? "sh /usr/share/zoria/scripts/logout.sh " + by : QString("loginctl terminate-session \"$XDG_SESSION_ID\"");
        auto profile = [](const QString& l, const QString& p) { return one(l, "powerprofilesctl set " + p + " && powerprofilesctl get"); };
        v.global = {lock, profile("POWER SAVER", "power-saver"), profile("BALANCED", "balanced"), profile("PERFORMANCE", "performance"), sure(one("SUSPEND", sys::power("suspend"))),
                    iff([] { static const bool can = [] { for (const char* p : {"/sys/power/disk"}) { QFile f(p); if (f.open(QIODevice::ReadOnly)) return !f.readAll().contains("[disabled]"); } return false; }(); return can; }, sure(one("HIBERNATE", sys::power("hibernate")))),
                    one("LOCK", desk ? "sh /usr/share/zoria/scripts/labwc-lock.sh" : "loginctl lock-session"), bad(one("LOG OUT", out)), bad(one("REBOOT", sys::power("reboot"))), bad(one("SHUT DOWN", sys::power("poweroff")))};
        return v;
    }
};

}  // namespace cats
