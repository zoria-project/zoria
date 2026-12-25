// llama.hpp — how llama-server is started on this computer: what a model needs, which cards there are, where its layers
// go, and the service that runs it. The settings belong to the server, not to one program: they are written where the
// service of the llama-cpp package reads them (~/.config/llama/server/environment.conf, llama-server's own LLAMA_ARG_
// variables), so whatever speaks to its address uses the same model: NOX, Hermeticus or any other. The same file is read
// by systemd and by the OpenRC script written here. Lines in it that are not ours stay as they are.
#pragma once
#include "gguf.hpp"
#include "init.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>
#include <numeric>

namespace llama {

inline constexpr double GiB = 1073741824.0;
inline QString quoted(const QString& s) { return "'" + QString(s).replace("'", "'\\''") + "'"; }

// ---------------------------------------------------------------------------------------------- the model
struct Need {
    int layers = 0, ctxMax = 0;                                     // layers: with the last one, that turns numbers into words
    double size = 0, perToken = 0, perTokenWindow = 0, window = 0;  // bytes; perTokenWindow: of layers that look at the last `window` tokens only
    double context(int ctx) const { return perToken * ctx + perTokenWindow * std::min<double>(ctx, window > 0 ? window : ctx); }
    double layer(int ctx) const { return layers > 0 ? (size + context(ctx)) / layers : 0; }
    bool known() const { return layers > 0; }
};
inline Need need(const QString& path) {
    Need n;
    n.size = double(QFileInfo(path).size());
    static const QRegularExpression parts("-00001-of-(\\d{5})\\.gguf$");       // a model in several files
    if (const auto m = parts.match(path); m.hasMatch())
        for (int i = 2; i <= m.captured(1).toInt(); ++i) n.size += double(QFileInfo(path.left(m.capturedStart()) + QString("-%1-of-%2.gguf").arg(i, 5, 10, QChar('0')).arg(m.captured(1))).size());
    QMap<QString, QVariant> kv;
    QList<gguf::Tensor> list;
    if (!gguf::header(path, kv, &list)) return n;
    const QString arch = kv.value("general.architecture").toString();
    const int blocks = kv.value(arch + ".block_count").toInt();
    if (blocks < 1 || blocks > 4096) return n;
    n.layers = blocks + 1, n.ctxMax = kv.value(arch + ".context_length").toInt();
    const QJsonObject s = gguf::shape(kv, list);
    const double heads = std::max(1.0, s["heads"].toDouble()), share = (s["kv"].toDouble() > 0 ? s["kv"].toDouble() : heads) / heads;
    n.perToken = s["attn"].toDouble() * share * 2, n.perTokenWindow = s["attnWindow"].toDouble() * share * 2, n.window = s["window"].toDouble();     // two bytes a number
    return n;
}
inline QList<int> contexts(int most) {                              // the sizes offered: doubling, the last one what the model was made for
    QList<int> all;
    for (int c = 4096; c < most; c *= 2) all << c;
    if (most > 0) all << most; else all = {4096, 8192, 16384, 32768};
    while (all.size() > 6) all.removeFirst();
    return all;
}
inline QString k(int ctx) { return ctx % 1024 ? QString::number(ctx) : QString::number(ctx / 1024) + "K"; }
inline QString gb(double b) { return QString::number(b / GiB, 'f', 1) + "G"; }

// ---------------------------------------------------------------------------------------------- the cards
struct Card { QString id, backend, name; double total = 0, free = 0; bool nvidia = false; };
inline QString plainName(QString s) {                               // the same card says its name a little differently to each backend
    static const QRegularExpression extra("\\s*\\([^)]*\\)|\\b(NVIDIA|AMD|Intel\\(R\\)|Intel|Laptop GPU|Graphics)\\b");
    return s.remove(extra).simplified();
}
inline QString backendOf(const QString& id) {
    static const QRegularExpression digits("\\d+$");
    const QString b = QString(id).remove(digits);
    return b == "HIP" ? "ROCm" : b;
}
inline QList<Card> cards(const QString& said) {                     // of llama-server --list-devices
    static const QRegularExpression line("^\\s+([A-Za-z]+\\d+): (.*) \\((\\d+) MiB, (\\d+) MiB free\\)\\s*$", QRegularExpression::MultilineOption);
    QList<Card> all;
    for (auto i = line.globalMatch(said); i.hasNext();) {
        const auto m = i.next();
        all << Card{m.captured(1), backendOf(m.captured(1)), plainName(m.captured(2)), m.captured(3).toDouble() * 1048576, m.captured(4).toDouble() * 1048576, m.captured(2).contains("NVIDIA") || m.captured(1).startsWith("CUDA")};
    }
    return all;
}
inline QStringList backends(const QList<Card>& all) { QStringList b; for (const Card& c : all) if (!b.contains(c.backend)) b << c.backend; return b; }
// the cards to choose from with a backend: its own, and each card it does not know, through the one that does
inline QList<Card> through(const QList<Card>& all, const QString& backend) {
    QList<Card> out;
    for (const Card& c : all) if (c.backend == backend) out << c;
    for (const Card& c : all) if (std::none_of(out.begin(), out.end(), [&](const Card& o) { return o.name == c.name; })) out << c;
    return out;
}

// ---------------------------------------------------------------------------------------------- what is chosen
struct Choice {
    int ctx = 8192, layers = -1, split = -1, port = 8080, idle = 10;      // layers -1: llama-server works it out; split: the first card's share in percent, -1: by the room they have; idle in minutes, 0: never
    QStringList cards;                                              // ids; none: the processor alone
    bool operator==(const Choice&) const = default;
};
struct Place { double weights = 0, context = 0; int layers = 0; };
struct Plan { QList<Place> on; Place cpu; int most = 0; bool fits = true; };       // on: a place for each chosen card, in order; most: how many layers have room
inline Plan plan(const Need& n, const Choice& c, const QList<Card>& chosen) {
    Plan p;
    p.on.resize(chosen.size());
    if (!n.known()) return p;
    const double one = std::max(1.0, n.layer(c.ctx)), keep = GiB;   // llama-server too leaves a gigabyte of each card free
    QList<int> room;
    for (const Card& d : chosen) room << std::clamp(int(std::floor((d.free - keep) / one)), 0, n.layers);
    p.most = std::min(n.layers, std::accumulate(room.begin(), room.end(), 0));
    const int want = chosen.isEmpty() ? 0 : c.layers < 0 ? p.most : std::min(c.layers, n.layers);
    int left = want;
    for (int i = 0; i < chosen.size(); ++i) {
        int here;
        if (i == chosen.size() - 1) here = left;
        else if (c.split >= 0 && chosen.size() == 2) here = qRound(want * c.split / 100.0);
        else here = std::min(left, room[i]);                        // the first card first: it is the fast one
        p.on[i].layers = here, left -= here;
        if (here > room[i]) p.fits = false;
    }
    auto fill = [&](Place& x) { x.weights = n.size * x.layers / n.layers, x.context = n.context(c.ctx) * x.layers / n.layers; };
    for (Place& x : p.on) fill(x);
    p.cpu.layers = n.layers - want, fill(p.cpu);
    return p;
}

// ---------------------------------------------------------------------------------------------- the server's variables
using Vars = QList<QPair<QString, QString>>;
inline const QStringList& ours() {
    static const QStringList k{"LLAMA_ARG_MODEL", "LLAMA_ARG_ALIAS", "LLAMA_ARG_CTX_SIZE", "LLAMA_ARG_DEVICE", "LLAMA_ARG_N_GPU_LAYERS", "LLAMA_ARG_SPLIT_MODE", "LLAMA_ARG_TENSOR_SPLIT", "LLAMA_ARG_HOST", "LLAMA_ARG_PORT"};
    return k;
}
inline Vars vars(const QString& model, const Choice& c, const Need& n, const QList<Card>& chosen) {
    Vars v{{"LLAMA_ARG_MODEL", model}, {"LLAMA_ARG_ALIAS", QFileInfo(model).completeBaseName()}, {"LLAMA_ARG_CTX_SIZE", QString::number(c.ctx)}};
    if (chosen.isEmpty()) v << qMakePair(QString("LLAMA_ARG_DEVICE"), QString("none")) << qMakePair(QString("LLAMA_ARG_N_GPU_LAYERS"), QString("0"));
    else {
        QStringList ids;
        for (const Card& d : chosen) ids << d.id;
        v << qMakePair(QString("LLAMA_ARG_DEVICE"), ids.join(','));
        const bool two = chosen.size() > 1;
        if ((c.layers >= 0 || (two && c.split >= 0)) && n.known()) {          // one of them set by hand: both are said, or llama-server would not work out the other
            const Plan p = plan(n, c, chosen);
            int all = 0;
            QStringList parts;
            for (const Place& x : p.on) all += x.layers, parts << QString::number(x.layers);
            v << qMakePair(QString("LLAMA_ARG_N_GPU_LAYERS"), QString::number(all));
            if (two && all) v << qMakePair(QString("LLAMA_ARG_SPLIT_MODE"), QString("layer")) << qMakePair(QString("LLAMA_ARG_TENSOR_SPLIT"), parts.join(','));
        }
    }
    return v << qMakePair(QString("LLAMA_ARG_HOST"), QString("127.0.0.1")) << qMakePair(QString("LLAMA_ARG_PORT"), QString::number(c.port));
}
// A value in double quotes, as systemd's EnvironmentFile and a shell both read it
inline QString value(QString s) {
    static const QRegularExpression special("([\"\\\\`$])");
    return "\"" + s.remove('\n').replace(special, "\\\\1") + "\"";
}
inline QString withVars(const QString& was, const Vars& v) {
    static const QRegularExpression name("^\\s*(?:export\\s+)?([A-Za-z_][A-Za-z0-9_]*)=");
    QStringList keep;
    for (const QString& l : was.split('\n')) { const auto m = name.match(l); if (!m.hasMatch() || !ours().contains(m.captured(1))) keep << l; }
    while (!keep.isEmpty() && keep.last().trimmed().isEmpty()) keep.removeLast();
    if (keep.isEmpty()) keep << "# llama-server's settings, read by its service. SYSADMIN changes the LLAMA_ARG_ lines below; others stay as you write them.";
    for (const auto& [key, x] : v) keep << key + "=" + value(x);
    return keep.join('\n') + '\n';
}
inline QMap<QString, QString> readVars(const QString& text) {
    static const QRegularExpression line("^\\s*(?:export\\s+)?([A-Za-z_][A-Za-z0-9_]*)=(.*?)\\s*$", QRegularExpression::MultilineOption), back("\\\\([\"\\\\`$])");
    QMap<QString, QString> out;
    for (auto i = line.globalMatch(text); i.hasNext();) {
        const auto m = i.next();
        QString x = m.captured(2);
        if (x.size() > 1 && x.startsWith('"') && x.endsWith('"')) x = x.mid(1, x.size() - 2).replace(back, "\\1");
        else if (x.size() > 1 && x.startsWith('\'') && x.endsWith('\'')) x = x.mid(1, x.size() - 2);
        out[m.captured(1)] = x;
    }
    return out;
}
inline Choice choiceOf(const QMap<QString, QString>& v, int idle) {
    Choice c;
    if (const int n = v.value("LLAMA_ARG_CTX_SIZE").toInt(); n > 0) c.ctx = n;
    if (const int n = v.value("LLAMA_ARG_PORT").toInt(); n > 0 && n < 65536) c.port = n;
    for (const QString& d : v.value("LLAMA_ARG_DEVICE").split(',', Qt::SkipEmptyParts)) if (d != "none") c.cards << d;
    bool ok = false;
    if (const int n = v.value("LLAMA_ARG_N_GPU_LAYERS").toInt(&ok); ok && !c.cards.isEmpty()) c.layers = n;
    const QStringList s = v.value("LLAMA_ARG_TENSOR_SPLIT").split(',', Qt::SkipEmptyParts);
    if (s.size() == 2 && s[0].toDouble() + s[1].toDouble() > 0) c.split = qRound(100 * s[0].toDouble() / (s[0].toDouble() + s[1].toDouble()));
    c.idle = idle;
    return c;
}

// ---------------------------------------------------------------------------------------------- the service
// systemd: the package's own unit, or one of ours when there is none, with an addition of ours. OpenRC: a user service
// (OpenRC 0.60 and later). Neither: a program of its own in the background, with a file that holds its number.
using sys::Init;
inline Init init() { return sys::openrc() && !QFileInfo::exists("/etc/user/init.d") && qEnvironmentVariable("SYSADMIN_INIT").isEmpty() ? Init::None : sys::init(); }      // an OpenRC before 0.60 has no user services
inline QString config() { return qEnvironmentVariable("XDG_CONFIG_HOME", QDir::homePath() + "/.config"); }
inline QString stateHome() { return qEnvironmentVariable("XDG_STATE_HOME", QDir::homePath() + "/.local/state"); }
inline QString envPath() { return config() + "/llama/server/environment.conf"; }
inline QString logPath() { return stateHome() + "/llama-server.log"; }
inline QString pidPath() { return qEnvironmentVariable("XDG_RUNTIME_DIR", "/tmp") + "/llama-server.pid"; }
inline QString unitPath() { return config() + "/systemd/user/llama-server.service"; }
inline QString addPath() { return config() + "/systemd/user/llama-server.service.d/50-sysadmin.conf"; }
inline QString scriptPath() { return config() + "/rc/init.d/llama-server"; }
inline QString packagedUnit() { return qEnvironmentVariable("SYSADMIN_LLAMA_UNIT", "/usr/lib/systemd/user/llama-server.service"); }

inline QString unitWord(QString s) {                                // one word in a unit file
    static const QRegularExpression special("([\"\\\\])");
    return "\"" + s.replace(special, "\\\\1").replace('%', "%%") + "\"";
}
inline QStringList extra(const Choice& c) { return c.idle > 0 ? QStringList{"--sleep-idle-seconds", QString::number(c.idle * 60)} : QStringList(); }      // has no variable of its own
inline QString addition(const QString& program, const QString& model, const Choice& c) {
    // the package's unit hides the home folder: the model's folder is let in, to be read, and that of a build of one's own
    QStringList in{QFileInfo(model).absolutePath()};
    const QString real = QFileInfo(model).canonicalFilePath().isEmpty() ? QString() : QFileInfo(QFileInfo(model).canonicalFilePath()).absolutePath();
    if (!real.isEmpty() && !in.contains(real)) in << real;           // the file may be a link
    if (!program.startsWith("/usr/")) in << QFileInfo(program).absolutePath();
    QString s = "# Written by SYSADMIN (COMPUTE, AI MODELS): what is set there replaces it.\n[Service]\n";
    for (QString d : in) s += "BindReadOnlyPaths=" + unitWord(d.replace(':', "\\:")) + "\n";
    s += "ExecStart=\nExecStart=" + unitWord(program).replace("$", "$$");
    for (const QString& x : extra(c)) s += " " + x;
    return s + "\n";
}
inline QString plainUnit() {
    return "# Written by SYSADMIN: the llama.cpp here brings no service of its own.\n[Unit]\nDescription=llama-server\n\n[Service]\nExecStart=/usr/bin/env llama-server\nEnvironmentFile=-%E/llama/server/environment.conf\nNoNewPrivileges=yes\n\n[Install]\nWantedBy=default.target\n";
}
inline QString script(const QString& program, const Choice& c) {
    return "#!/sbin/openrc-run\n# Written by SYSADMIN (COMPUTE, AI MODELS): what is set there replaces it.\ndescription=\"llama-server\"\nsupervisor=supervise-daemon\n"
           "command=" + quoted(program) + "\ncommand_args=" + quoted(extra(c).join(' ')) + "\noutput_log=" + quoted(logPath()) + "\nerror_log=" + quoted(logPath()) + "\n\nset -a\n[ ! -r " + quoted(envPath()) + " ] || . " + quoted(envPath()) + "\nset +a\n";
}
inline bool put(const QString& path, const QString& text, bool runs = false) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(text.toUtf8());
    if (!f.commit()) return false;
    return !runs || QFile::setPermissions(path, QFile::permissions(path) | QFile::ExeOwner | QFile::ExeUser);
}
inline QString readAll(const QString& path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString(); }

// Everything the service reads, written; "" or what went wrong
inline QString write(Init how, const QString& program, const QString& model, const Choice& c, const Vars& v) {
    if (how == Init::Systemd && (QFileInfo(model).canonicalFilePath() + QFileInfo(model).absolutePath() + program).contains('"')) return "systemd cannot let in a folder with a quotation mark in its name: rename it first";
    if (!put(envPath(), withVars(readAll(envPath()), v))) return envPath() + " could not be written";
    if (how == Init::Systemd) {
        if (!QFileInfo::exists(packagedUnit()) && !QFileInfo::exists(unitPath()) && !put(unitPath(), plainUnit())) return unitPath() + " could not be written";
        if (!put(addPath(), addition(program, model, c))) return addPath() + " could not be written";
    } else if (how == Init::OpenRC && !put(scriptPath(), script(program, c), true)) return scriptPath() + " could not be written";
    return {};
}
inline QString idleArg() { return "--sleep-idle-seconds"; }
inline int idleWritten(Init how) {                                  // the minutes the service has now
    static const QRegularExpression re("--sleep-idle-seconds (\\d+)");
    const auto m = re.match(readAll(how == Init::OpenRC ? scriptPath() : how == Init::Systemd ? addPath() : pidPath() + ".args"));
    return m.hasMatch() ? m.captured(1).toInt() / 60 : 0;
}

// The commands, as the LOG shows them. Starting waits until it answers, or shows what it said when it ended.
inline QString stopCommand(Init how) {
    if (how == Init::Systemd) return "systemctl --user stop llama-server";
    if (how == Init::OpenRC) return "rc-service --user llama-server stop";
    const QString p = quoted(pidPath());
    return "p=$(cat " + p + " 2>/dev/null) && case $(cat /proc/$p/comm 2>/dev/null) in llama-server) kill $p; while kill -0 $p 2>/dev/null; do sleep 0.2; done; echo stopped;; esac; rm -f " + p;
}
inline QString startCommand(Init how, const QString& program, const Choice& c) {
    const QString url = "http://127.0.0.1:" + QString::number(c.port);
    QString go, alive, said;
    if (how == Init::Systemd) go = "systemctl --user daemon-reload && systemctl --user restart llama-server", alive = "systemctl --user -q is-active llama-server", said = "journalctl --user -u llama-server -n 25 -o cat --no-pager";
    else if (how == Init::OpenRC) go = "rc-service --user llama-server restart", alive = "rc-service --user -q llama-server status", said = "tail -n 25 " + quoted(logPath());
    else go = "{ " + stopCommand(how) + "; }; (set -a; . " + quoted(envPath()) + "; set +a; echo " + quoted(extra(c).join(' ')) + " > " + quoted(pidPath() + ".args") + "; exec setsid -f sh -c 'echo $$ > \"$0\"; exec \"$@\"' " + quoted(pidPath()) + " " + quoted(program) + (c.idle ? " " + extra(c).join(' ') : QString()) + " > " + quoted(logPath()) + " 2>&1) && sleep 0.3",
              alive = "kill -0 $(cat " + quoted(pidPath()) + ") 2>/dev/null", said = "tail -n 25 " + quoted(logPath());
    return go + " && for i in $(seq 180); do curl -fs --max-time 2 " + url + "/health >/dev/null && { echo up after ${i}s: " + url + "; break; }; " + alive + " || { " + said + "; break; }; sleep 1; done";
}
inline QString atLoginCommand(Init how, bool on) {
    if (how == Init::Systemd) return QString("systemctl --user daemon-reload; systemctl --user ") + (on ? "enable" : "disable") + " llama-server";
    if (how == Init::OpenRC) return (on ? sys::ownRunlevel() : QString()) + "rc-update --user " + (on ? "add" : "del") + " llama-server default";
    return {};
}
inline QString statusCommand(Init how) {
    if (how == Init::Systemd) return "systemctl --user --no-pager status llama-server | head -n 12; cat " + quoted(envPath());
    if (how == Init::OpenRC) return "rc-service --user llama-server status; cat " + quoted(envPath());
    return "p=$(cat " + quoted(pidPath()) + " 2>/dev/null) && ps -o pid,etime,rss,args -p $p || echo 'it does not run'; cat " + quoted(envPath());
}
inline QString logCommand(Init how) { return how == Init::Systemd ? QString("journalctl --user -u llama-server -n 60 -o cat --no-pager") : "tail -n 60 " + quoted(logPath()); }
// What the service does now, in three lines whatever runs it: its state, its process, whether it starts with the session
inline QString asking(Init how) {
    if (how == Init::Systemd) return "systemctl --user show llama-server -p ActiveState --value 2>/dev/null; systemctl --user show llama-server -p MainPID --value 2>/dev/null; systemctl --user is-enabled llama-server 2>/dev/null || true";
    if (how == Init::OpenRC) return "rc-service --user -q llama-server status >/dev/null 2>&1 && echo active || echo inactive; pgrep -u \"$(id -u)\" -x llama-server | head -n 1 | grep . || echo 0; rc-update --user show default 2>/dev/null | grep -qw llama-server && echo enabled || echo disabled";
    return "p=$(cat " + quoted(pidPath()) + " 2>/dev/null); case $(cat \"/proc/${p:-none}/comm\" 2>/dev/null) in llama-server) echo active; echo $p;; *) echo inactive; echo 0;; esac; echo never";
}
struct Now { QString state; int pid = 0; bool atLogin = false; bool runs() const { return state == "active" || state == "activating"; } };
inline Now now(const QString& said) { const QStringList l = said.trimmed().split('\n'); return {l.value(0).trimmed(), l.value(1).toInt(), l.value(2).trimmed() == "enabled"}; }

// Graphics memory a process holds: what it gives back when it starts again. of NVIDIA from nvidia-smi ("pid MiB" lines), of the others from the kernel
inline QString asksHeld() { return "nvidia-smi -q -d PIDS 2>/dev/null | awk '/Process ID/{p=$NF} /Used GPU Memory/{if($(NF-1)+0>0) print p, $(NF-1)}'"; }
inline double heldNvidia(const QString& said, int pid) { double n = 0; for (const QString& l : said.split('\n')) if (l.section(' ', 0, 0).toInt() == pid) n = std::max(n, l.section(' ', 1, 1).toDouble() * 1048576); return pid > 0 ? n : 0; }
inline double heldDrm(int pid) {
    static const QRegularExpression client("^drm-client-id:\\s*(\\d+)", QRegularExpression::MultilineOption), mem("^drm-memory-(?:vram|gtt):\\s*(\\d+) KiB", QRegularExpression::MultilineOption);
    QMap<QString, double> of;
    const QDir d(QString("/proc/%1/fdinfo").arg(pid));
    for (const QString& f : pid > 0 ? d.entryList(QDir::Files) : QStringList()) {
        const QString s = readAll(d.filePath(f));
        const auto c = client.match(s);
        if (!c.hasMatch()) continue;
        double n = 0;
        for (auto i = mem.globalMatch(s); i.hasNext();) n += i.next().captured(1).toDouble() * 1024;
        of[c.captured(1)] = std::max(of.value(c.captured(1)), n);
    }
    double all = 0;
    for (double x : of) all += x;
    return all;
}

// ---------------------------------------------------------------------------------------------- the program, and what is kept
inline QSettings& kept() { static QSettings s("sysadmin", "models"); return s; }
inline QString program() {                                          // the build chosen in LLAMA SETUP, else the one on PATH
    const QString p = kept().value("program").toString();
    if (!p.isEmpty() && QFileInfo(p).isFile() && QFileInfo(p).isExecutable()) return p;
    return QStandardPaths::findExecutable("llama-server");
}
inline QString keyOf(const QString& model) { return "model/" + QString::fromLatin1(QFileInfo(model).fileName().toUtf8().toPercentEncoding()); }
inline void keep(const QString& model, const Choice& c) {
    QSettings& s = kept();
    s.beginGroup(keyOf(model));
    s.setValue("ctx", c.ctx), s.setValue("layers", c.layers), s.setValue("split", c.split), s.setValue("port", c.port), s.setValue("idle", c.idle), s.setValue("cards", c.cards.isEmpty() ? QString("none") : c.cards.join(' '));
    s.endGroup(), s.sync();
}
inline bool keptFor(const QString& model, Choice& c) {
    QSettings& s = kept();
    s.beginGroup(keyOf(model));
    const bool there = s.contains("ctx");
    if (there) {
        c.ctx = std::clamp(s.value("ctx").toInt(), 256, 1 << 24), c.layers = std::clamp(s.value("layers").toInt(), -1, 4097), c.split = std::clamp(s.value("split").toInt(), -1, 100);
        c.port = std::clamp(s.value("port").toInt(), 1024, 65535), c.idle = std::clamp(s.value("idle").toInt(), 0, 600), c.cards = s.value("cards").toString().split(' ', Qt::SkipEmptyParts), c.cards.removeAll("none");
    }
    s.endGroup();
    return there;
}
// a first proposal: as much context as leaves the whole model on the first card, 8K at least where the model has it
inline Choice proposal(const Need& n, const QList<Card>& all) {
    Choice c;
    if (!all.isEmpty()) c.cards = {all.first().id};
    c.ctx = n.ctxMax > 0 ? std::min(8192, n.ctxMax) : 8192;
    if (n.known() && !all.isEmpty())
        for (int x : contexts(n.ctxMax)) if (x > c.ctx && x <= 32768) { Choice t = c; t.ctx = x; if (plan(n, t, {all.first()}).most >= n.layers) c.ctx = x; }
    return c;
}

// ---------------------------------------------------------------------------------------------- the parts there are to install
struct Part { const char *package, *name, *what, *backend; };       // of Arch and its relatives, where each backend is a package of its own
inline const QList<Part>& parts() {
    static const QList<Part> p{{"llama-cpp", "llama.cpp", "the server itself; runs on the processor alone too", ""}, {"ggml-vulkan", "Vulkan", "any card: NVIDIA, AMD, Intel. Small, a good first choice", "Vulkan"},
        {"ggml-cuda", "CUDA", "NVIDIA cards, usually the fastest there", "CUDA"}, {"ggml-hip", "ROCm", "AMD cards that ROCm supports", "ROCm"},
        {"ggml-openvino", "OpenVINO", "Intel processors and cards", "OPENVINO"}, {"ggml-blas", "BLAS", "reads long prompts faster on the processor", "BLAS"}};
    return p;
}

}  // namespace llama
