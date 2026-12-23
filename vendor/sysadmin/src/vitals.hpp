// vitals.hpp — the machine itself: processor, memory, disk, network, heat, fans, and what programs wait for. All of it
// from /proc and /sys; nothing here starts a program or wakes a sleeping graphics card.
#pragma once
#include "procs.hpp"

#include <netdb.h>
#include <sys/statvfs.h>

namespace vitals {

using procs::slurp;
struct Ring {                                                       // the last n readings
    QList<float> v;
    int most = 60;
    void add(double x) { v << float(x); while (v.size() > most) v.removeFirst(); }
};
struct Sensor { QString name; double now = 0, high = 0; };          // high: where it starts to be too much
struct Now {
    double cpu = 0, ghz = 0;
    QList<double> cores;
    double memTotal = 0, memUsed = 0, swapTotal = 0, swapUsed = 0, diskTotal = 0, diskUsed = 0, io = 0, down = 0, up = 0;
    double load[3] = {0, 0, 0}, uptime = 0;
    double waitCpu = 0, waitMem = 0, waitIo = 0;                    // per cent of the last ten seconds
    QList<Sensor> heat, fans;
    double temp() const { for (const Sensor& s : heat) if (s.name == "CPU") return s.now; return heat.isEmpty() ? 0 : heat.first().now; }
};

inline QString kindOf(const QString& raw) {                         // a sensor chip's part, by a name people know
    static const QHash<QString, QString> names{{"k10temp", "CPU"}, {"coretemp", "CPU"}, {"zenpower", "CPU"}, {"cpu_thermal", "CPU"}, {"amdgpu", "GPU"}, {"nouveau", "GPU"}, {"i915", "GPU"}, {"xe", "GPU"}, {"nvme", "NVME"}, {"drivetemp", "DISK"},
                                               {"acpitz", "BOARD"}, {"spd5118", "RAM"}, {"jc42", "RAM"}, {"mt7921_phy0", "WI-FI"}, {"iwlwifi_1", "WI-FI"}};
    const QString s = names.value(raw);
    return !s.isEmpty() ? s : raw.startsWith("mt79") || raw.startsWith("iwl") || raw.startsWith("ath") ? QString("WI-FI") : raw.section('_', 0, 0).toUpper().left(8);
}

class Meter {
public:
    QString proc = "/proc", sys = "/sys";
    Now now;
    Ring cpu, mem, swap, io, down, up;
    QMap<QString, Ring> kept;                                       // by the sensor's name
    QMap<QString, double> most;

    void read() {
        const double at = double(m_clock.isValid() ? m_clock.nsecsElapsed() : (m_clock.start(), 0)) / 1e9, dt = m_at < 0 ? 0 : at - m_at;
        m_at = at;
        Now n;
        QList<QPair<qint64, qint64>> ticks;
        for (const QByteArray& l : slurp(proc + "/stat").split('\n')) {
            if (!l.startsWith("cpu")) break;
            const QList<QByteArray> f = l.simplified().split(' ');
            qint64 all = 0;
            for (int i = 1; i < f.size() && i <= 8; ++i) all += f[i].toLongLong();
            ticks << qMakePair(all, all - f.value(4).toLongLong() - f.value(5).toLongLong());
        }
        for (int i = 0; i < ticks.size(); ++i) {
            const auto old = m_ticks.value(i);
            const double share = old.first > 0 && ticks[i].first > old.first ? std::clamp(double(ticks[i].second - old.second) / double(ticks[i].first - old.first), 0.0, 1.0) : 0;
            if (i == 0) n.cpu = share; else n.cores << share;
        }
        m_ticks = ticks;
        for (int i = 0; i < n.cores.size(); ++i) n.ghz = std::max(n.ghz, slurp(QString("%1/devices/system/cpu/cpu%2/cpufreq/scaling_cur_freq").arg(sys).arg(i)).trimmed().toDouble() / 1e6);
        QHash<QByteArray, double> m;
        for (const QByteArray& l : slurp(proc + "/meminfo").split('\n')) if (const int c = l.indexOf(':'); c > 0) m[l.left(c)] = l.mid(c + 1).trimmed().split(' ')[0].toDouble() * 1024;
        n.memTotal = m["MemTotal"], n.memUsed = m["MemTotal"] - m["MemAvailable"], n.swapTotal = m["SwapTotal"], n.swapUsed = m["SwapTotal"] - m["SwapFree"];
        struct statvfs v{};
        if (statvfs("/", &v) == 0) n.diskTotal = double(v.f_blocks) * double(v.f_frsize), n.diskUsed = double(v.f_blocks - v.f_bfree) * double(v.f_frsize);
        double sectors = 0, rx = 0, tx = 0;
        for (const QByteArray& l : slurp(proc + "/diskstats").split('\n')) {
            const QList<QByteArray> f = l.simplified().split(' ');
            if (f.size() > 9 && QFile::exists(sys + "/block/" + f[2]) && !f[2].startsWith("loop") && !f[2].startsWith("zram") && !f[2].startsWith("dm-") && !f[2].startsWith("md")) sectors += f[5].toDouble() + f[9].toDouble();
        }
        for (const QByteArray& l : slurp(proc + "/net/dev").split('\n')) {
            const int c = l.indexOf(':');
            const QByteArray name = l.left(std::max(0, c)).trimmed();
            if (c < 0 || name == "lo" || !QFile::exists(sys + "/class/net/" + name + "/device")) continue;      // real cards: a tunnel's bytes go through one of them
            const QList<QByteArray> f = l.mid(c + 1).simplified().split(' ');
            rx += f.value(0).toDouble(), tx += f.value(8).toDouble();
        }
        if (dt > 0) n.io = std::max(0.0, sectors - m_sectors) * 512 / dt, n.down = std::max(0.0, rx - m_rx) / dt, n.up = std::max(0.0, tx - m_tx) / dt;
        m_sectors = sectors, m_rx = rx, m_tx = tx;
        const QList<QByteArray> load = slurp(proc + "/loadavg").split(' ');
        for (int i = 0; i < 3; ++i) n.load[i] = load.value(i).toDouble();
        n.uptime = slurp(proc + "/uptime").split(' ')[0].toDouble();
        auto wait = [&](const char* f) { const QByteArray l = slurp(proc + "/pressure/" + f); const int i = l.indexOf("avg10="); return i < 0 ? 0.0 : l.mid(i + 6, l.indexOf(' ', i) - i - 6).toDouble(); };
        n.waitCpu = wait("cpu"), n.waitMem = wait("memory"), n.waitIo = wait("io");
        sensors(n);
        now = n;
        cpu.add(n.cpu), mem.add(n.memTotal > 0 ? n.memUsed / n.memTotal : 0), swap.add(n.swapTotal > 0 ? n.swapUsed / n.swapTotal : 0), io.add(n.io), down.add(n.down), up.add(n.up);
        auto keep = [this](const QString& k, double x) { Ring& r = kept[k]; r.most = 120; r.add(x); most[k] = std::max(most.value(k), x); };
        for (const Sensor& s : n.heat + n.fans) keep(s.name, s.now);
        double peak = 0;
        for (const Sensor& s : n.heat) peak = std::max(peak, s.now);
        keep("PEAK", peak);
    }
private:
    QElapsedTimer m_clock;
    double m_at = -1, m_sectors = 0, m_rx = 0, m_tx = 0;
    QList<QPair<qint64, qint64>> m_ticks;
    void sensors(Now& n) {                                          // the hottest of each kind, by a name people know
        QHash<QString, int> at;
        int fan = 0;
        for (const QString& h : QDir(sys + "/class/hwmon").entryList({"hwmon*"}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            const QString dir = sys + "/class/hwmon/" + h, name = kindOf(QString::fromUtf8(slurp(dir + "/name")).trimmed());
            const QStringList files = QDir(dir).entryList({"temp*_input", "fan*_input"}, QDir::Files, QDir::Name);
            for (const QString& f : files) {
                const double x = slurp(dir + "/" + f).trimmed().toDouble();
                if (f.startsWith("fan")) { n.fans << Sensor{QString("FAN %1").arg(++fan), x, 0}; continue; }
                const double c = x / 1000;
                if (c <= 0 || c > 150) continue;
                double high = slurp(dir + "/" + QString(f).replace("_input", "_crit")).trimmed().toDouble() / 1000;
                if (high < 40 || high > 130) high = name == "CPU" || name == "GPU" ? 95 : name == "NVME" ? 80 : 90;
                if (!at.contains(name)) at[name] = int(n.heat.size()), n.heat << Sensor{name, c, high};
                else if (Sensor& s = n.heat[at[name]]; c > s.now) s.now = c, s.high = high;
            }
        }
        static const QStringList order{"CPU", "GPU", "NVME", "DISK", "BOARD", "RAM", "WI-FI"};
        auto rank = [](const QString& s) { const int i = int(order.indexOf(s)); return i < 0 ? 99 : i; };
        std::stable_sort(n.heat.begin(), n.heat.end(), [&](const Sensor& a, const Sensor& b) { return rank(a.name) < rank(b.name); });
    }
};

struct Port { int port = 0; QString proto, who; bool everyone = false; int pid = 0; };
inline QString portName(int port, const QString& proto) {            // the usual owner; /etc/services has some that nobody has met since
    static const QHash<int, QString> known{{53, "DNS"}, {67, "DHCP server"}, {68, "DHCP"}, {111, "rpcbind"}, {546, "DHCP"}, {631, "printing"}, {1716, "KDE Connect"}, {2049, "NFS"}, {5353, "mDNS"}, {5355, "LLMNR"}, {20048, "NFS mounts"}, {22000, "Syncthing"}, {27036, "Steam"}, {11434, "Ollama"}};
    if (known.contains(port)) return known[port];
    const servent* e = getservbyport(htons(quint16(port)), proto.toLatin1().constData());
    return e ? QString::fromLatin1(e->s_name) : QString();
}
inline QList<Port> ports(const procs::Snapshot& s) {                // what waits for others to connect, once each
    QMap<int, Port> at;
    for (const procs::Socket& k : s.sockets) {
        if (!k.listening || (k.proto == "udp" && k.lport >= 32768)) continue;        // a high UDP port is a question of its own waiting for an answer
        Port& p = at[k.lport];
        p.port = k.lport, p.everyone = p.everyone || !(k.local.startsWith("127.") || k.local == "::1");
        if (p.proto.isEmpty()) p.proto = k.proto;
        if (k.pid) p.pid = k.pid, p.who = s.procs.value(k.pid).comm;
        if (p.who.isEmpty()) p.who = portName(k.lport, k.proto);
    }
    return at.values();
}

// ---- the last hour, a minute at a time: who worked, who filled the memory, who read and wrote
struct Hour {
    struct Minute { double cpu = 0, mem = 0, rd = 0, wr = 0; };
    struct One { QString name; int section = 1; QMap<qint64, Minute> at; };
    QMap<QString, One> tasks;
    qint64 since = 0;                                               // the first minute there is
    void add(const procs::Snapshot& s, qint64 seconds) {            // the wall clock, in seconds
        const qint64 m = seconds / 60;
        if (!since) since = m;
        for (const procs::Task& t : s.tasks) {
            const double work = t.cpu * s.dt * s.cpus;
            if (work < 0.02 && !tasks.contains(t.key) && t.mem < 64e6) continue;
            One& o = tasks[t.key];
            o.name = t.name, o.section = t.section;
            Minute& x = o.at[m];
            x.cpu += work, x.rd += t.rd * s.dt, x.wr += t.wr * s.dt, x.mem = std::max(x.mem, double(t.mem));
        }
        for (auto it = tasks.begin(); it != tasks.end();) {
            while (!it->at.isEmpty() && it->at.firstKey() <= m - 60) it->at.erase(it->at.begin());
            if (it->at.isEmpty()) it = tasks.erase(it); else ++it;
        }
        since = std::max(since, m - 59);
    }
    double cpuOver(const QString& key, qint64 now, int minutes) const {
        double x = 0;
        if (const auto t = tasks.constFind(key); t != tasks.cend()) for (auto it = t->at.lowerBound(now / 60 - minutes + 1); it != t->at.cend(); ++it) x += it->cpu;
        return x;
    }
};

// ---- what starts when you log in
struct Start { QString file, name, exec, from; bool on = true, here = true, mine = false; };
inline QString userAutostart() { return qEnvironmentVariable("XDG_CONFIG_HOME", QDir::homePath() + "/.config") + "/autostart"; }
inline QList<Start> autostart() {
    QMap<QString, Start> at;
    QStringList dirs = qEnvironmentVariable("XDG_CONFIG_DIRS", "/etc/xdg").split(':', Qt::SkipEmptyParts);
    std::reverse(dirs.begin(), dirs.end());
    for (QString& d : dirs) d += "/autostart";
    dirs << userAutostart();
    const QStringList desk = qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(':', Qt::SkipEmptyParts);
    auto meets = [&](const QString& list) { for (const QString& x : list.split(';', Qt::SkipEmptyParts)) if (desk.contains(x, Qt::CaseInsensitive)) return true; return false; };
    for (const QString& d : dirs)
        for (const QString& f : QDir(d).entryList({"*.desktop"}, QDir::Files)) {
            Start s = at.value(f);                                 // yours is read over the system's
            s.file = d + "/" + f, s.mine = d == userAutostart(), s.from = s.mine ? "you" : "system", s.on = true, s.here = true;
            bool main = false;
            for (const QByteArray& raw : slurp(d + "/" + f).split('\n')) {
                const QString l = QString::fromUtf8(raw).trimmed();
                if (l.startsWith('[')) { main = l == "[Desktop Entry]"; continue; }
                if (!main) continue;
                const QString k = l.section('=', 0, 0).trimmed(), v = l.section('=', 1).trimmed();
                if (k == "Name") s.name = v;
                else if (k == "Exec") s.exec = v;
                else if (k == "Hidden" || k == "X-GNOME-Autostart-enabled") s.on = s.on && (v == "true") == (k != "Hidden");
                else if (k == "OnlyShowIn") s.here = meets(v);
                else if (k == "NotShowIn" && meets(v)) s.here = false;
            }
            if (s.name.isEmpty()) s.name = f.chopped(8);
            at[f] = s;
        }
    QList<Start> out = at.values();
    if (const QString conf = qEnvironmentVariable("WAYFIRE_CONFIG_FILE", QDir::homePath() + "/.config/wayfire.ini"); !qEnvironmentVariable("WAYFIRE_SOCKET").isEmpty()) {
        bool in = false;                                            // what the compositor starts by itself: shown, changed in its own file
        for (const QByteArray& raw : slurp(conf).split('\n')) {
            const QString l = QString::fromUtf8(raw).trimmed();
            if (l.startsWith('[')) in = l == "[autostart]";
            else if (in && !l.startsWith('#') && l.contains('=') && !l.startsWith("autostart_wf_shell")) { Start s; s.file = conf, s.name = l.section('=', 0, 0).trimmed(), s.exec = l.section('=', 1).trimmed(), s.from = "Wayfire"; out << s; }
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const Start& a, const Start& b) { const int x = !a.here * 2 + !a.on, y = !b.here * 2 + !b.on; return x != y ? x < y : a.name.compare(b.name, Qt::CaseInsensitive) < 0; });
    return out;
}
// Off and on again by the key made for it, in a copy of your own: the system's file is never touched.
inline bool setAutostart(const Start& s, bool on) {
    const QString to = userAutostart() + "/" + QFileInfo(s.file).fileName();
    QStringList out;
    bool main = false, done = false;
    for (const QByteArray& raw : slurp(s.file).split('\n')) {
        const QString l = QString::fromUtf8(raw), t = l.trimmed();
        if (t.startsWith('[')) { if (main && !done) out << QString("Hidden=") + (on ? "false" : "true"), done = true; main = t == "[Desktop Entry]"; }
        const QString k = t.section('=', 0, 0).trimmed();
        if (main && k == "Hidden") { if (!done) out << QString("Hidden=") + (on ? "false" : "true"), done = true; continue; }
        if (main && on && k == "X-GNOME-Autostart-enabled") { out << "X-GNOME-Autostart-enabled=true"; continue; }
        out << l;
    }
    if (!done) { if (!main) return false; while (!out.isEmpty() && out.last().trimmed().isEmpty()) out.removeLast(); out << QString("Hidden=") + (on ? "false" : "true"); }
    if (out.last() != "") out << "";
    QDir().mkpath(userAutostart());
    QFile f(to + ".new");
    if (!f.open(QIODevice::WriteOnly) || f.write(out.join('\n').toUtf8()) < 0) return false;
    f.close();
    return ::rename(QFile::encodeName(to + ".new").constData(), QFile::encodeName(to).constData()) == 0;
}

}  // namespace vitals
