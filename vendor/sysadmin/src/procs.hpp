// procs.hpp — what runs on this machine and what it costs, from /proc, and the same told as tasks: a program with its
// windows and all it started is one task, not forty processes. No window and no Qt widget here: the tests give it a
// folder of their own instead of /proc.
#pragma once
#include <QByteArray>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>

#include <arpa/inet.h>
#include <dirent.h>
#include <pwd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <optional>

namespace procs {

inline QByteArray slurp(const QString& path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }

struct Proc {
    int pid = 0, ppid = 0;
    uint uid = 0;
    char state = '?';
    QString comm, args, exe, cg;      // cg: the control group's path
    qint64 ticks = 0, start = 0;      // clock ticks: worked so far; started, since boot
    qint64 mem = 0;                   // private memory, bytes: what comes back when it ends
    qint64 rd = 0, wr = 0;            // bytes read and written so far (own processes)
    qint64 gfx = 0;                   // nanoseconds on the graphics card so far (drivers that say)
    double cpu = 0, rdRate = 0, wrRate = 0, gpu = 0;     // cpu and gpu: 0..1 of the whole machine's
    int conns = 0;
    bool nvidia = false;              // holds the NVIDIA card open
};
struct Socket { QString proto, local, remote; int lport = 0, rport = 0; bool listening = false, everyone = false; quint64 inode = 0; int pid = 0; };
struct Win { QString id, app, title; int pid = 0; };
struct Task {
    QString key, name, what, unit, app;    // app: the application id its windows give
    int section = 1;                       // 0 programs with a window, 1 in the background, 2 the system itself
    QList<int> pids;                       // the one that began it first
    QList<Win> windows;
    double cpu = 0, rd = 0, wr = 0, gpu = 0;
    qint64 mem = 0, start = 0, ticks = 0, rdAll = 0, wrAll = 0;
    int conns = 0;
    bool mine = true, guarded = false;     // guarded: the desktop stands on it; ending it would end the session
    char state = 'S';                      // T: paused, D: waits for a disk, Z: ended and never collected
};
struct Snapshot {
    double at = 0, dt = 0;
    int cpus = 1;
    qint64 btime = 0;
    QMap<int, Proc> procs;
    QList<Socket> sockets;
    QList<Win> windows;
    QList<Task> tasks;
};

// ------------------------------------------------------------------------------------------------ one process
inline bool parseStat(const QByteArray& text, Proc& p) {          // the name sits in brackets and may hold any letter, brackets too
    const int l = text.indexOf('('), r = text.lastIndexOf(')');
    if (l < 0 || r < l) return false;
    const QList<QByteArray> f = text.mid(r + 2).simplified().split(' ');
    if (f.size() < 20) return false;
    p.comm = QString::fromUtf8(text.mid(l + 1, r - l - 1));
    p.state = f[0].isEmpty() ? '?' : f[0][0];
    p.ppid = f[1].toInt(), p.ticks = f[11].toLongLong() + f[12].toLongLong(), p.start = f[19].toLongLong();
    return true;
}
inline QString addrOf(const QByteArray& hex) {                     // as /proc/net writes it: each 32-bit word turned round
    const QByteArray raw = QByteArray::fromHex(hex);
    QByteArray b;
    for (int i = 0; i + 3 < raw.size(); i += 4) for (int k = 3; k >= 0; --k) b.append(raw[i + k]);
    if (b.size() == 4 || (b.size() == 16 && b.startsWith(QByteArray::fromHex("00000000000000000000ffff")))) {
        const QByteArray v = b.right(4);
        return QString("%1.%2.%3.%4").arg(uchar(v[0])).arg(uchar(v[1])).arg(uchar(v[2])).arg(uchar(v[3]));
    }
    char out[64] = "";
    if (b.size() == 16) inet_ntop(AF_INET6, b.constData(), out, sizeof out);
    return QString::fromLatin1(out);
}
inline QList<Socket> readSockets(const QString& root) {
    QList<Socket> out;
    for (const char* proto : {"tcp", "tcp6", "udp", "udp6"}) {
        const bool udp = proto[0] == 'u';
        const QList<QByteArray> lines = slurp(root + "/net/" + proto).split('\n');
        for (int i = 1; i < lines.size(); ++i) {
            const QList<QByteArray> f = lines[i].simplified().split(' ');
            if (f.size() < 10) continue;
            const QList<QByteArray> a = f[1].split(':'), b = f[2].split(':');
            if (a.size() != 2 || b.size() != 2) continue;
            Socket s;
            s.proto = QString::fromLatin1(proto).left(3);
            s.local = addrOf(a[0]), s.remote = addrOf(b[0]);
            s.lport = a[1].toInt(nullptr, 16), s.rport = b[1].toInt(nullptr, 16);
            s.listening = udp ? s.rport == 0 : f[3] == "0A";
            if (!s.listening && !(udp || f[3] == "01")) continue;  // half-open and closing ones are nobody's news
            s.everyone = s.local == "0.0.0.0" || s.local == "::" ;
            s.inode = f[9].toULongLong();
            out << s;
        }
    }
    return out;
}

// ------------------------------------------------------------------------------------------------ the compositor's windows
// Wayfire and Hyprland say which process a window belongs to; the others do not, and tasks are then told by name alone.
inline QByteArray ask(const QString& path, const QByteArray& data, bool framed) {
    const QByteArray p = QFile::encodeName(path);
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    if (p.isEmpty() || p.size() >= int(sizeof a.sun_path)) return {};
    memcpy(a.sun_path, p.constData(), size_t(p.size()));
    const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return {};
    timeval tv{1, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv), setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    QByteArray in, out = data;
    if (framed) { const quint32 n = quint32(data.size()); out.prepend(QByteArray(reinterpret_cast<const char*>(&n), 4)); }
    if (::connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0 && ::send(fd, out.constData(), size_t(out.size()), MSG_NOSIGNAL) == out.size()) {
        char buf[65536];
        for (;;) {
            const ssize_t n = ::recv(fd, buf, sizeof buf, 0);
            if (n <= 0) break;
            in.append(buf, n);
            if (framed && in.size() >= 4) { quint32 want; memcpy(&want, in.constData(), 4); if (quint32(in.size() - 4) >= want) { in = in.mid(4, want); break; } }
        }
    }
    ::close(fd);
    return in;
}
inline QString wayfireSocket() {
    if (const QString s = qEnvironmentVariable("WAYFIRE_SOCKET"); !s.isEmpty()) return s;
    const QString d = qEnvironmentVariable("WAYLAND_DISPLAY"), guess = qEnvironmentVariable("XDG_RUNTIME_DIR") + "/wayfire-" + d + "-.socket";
    return !d.isEmpty() && !d.contains('/') && QFile::exists(guess) ? guess : QString();
}
inline QString hyprSocket() {
    const QString s = qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE");
    return s.isEmpty() ? QString() : qEnvironmentVariable("XDG_RUNTIME_DIR") + "/hypr/" + s + "/.socket.sock";
}
inline QJsonDocument wayfire(const QString& method, const QJsonObject& data = {}) {
    return QJsonDocument::fromJson(ask(wayfireSocket(), QJsonDocument(QJsonObject{{"method", method}, {"data", data}}).toJson(QJsonDocument::Compact), true));
}
inline QList<Win> parseWindows(const QJsonArray& list, bool hypr) {
    QList<Win> out;
    for (const QJsonValue& x : list) {
        const QJsonObject o = x.toObject();
        if (hypr ? o["mapped"].toBool(true) == false : o["role"].toString() != "toplevel" || o["mapped"].toBool(true) == false) continue;
        Win w;
        w.id = hypr ? o["address"].toString() : QString::number(o["id"].toInteger());
        w.app = hypr ? o["class"].toString() : o["app-id"].toString();
        w.title = o["title"].toString(), w.pid = o["pid"].toInt();
        if (w.pid > 0) out << w;
    }
    return out;
}
inline QList<Win> readWindows() {
    if (!wayfireSocket().isEmpty()) return parseWindows(wayfire("window-rules/list-views").array(), false);
    if (!hyprSocket().isEmpty()) return parseWindows(QJsonDocument::fromJson(ask(hyprSocket(), "j/clients", false)).array(), true);
    return {};
}
inline bool hyprDo(const QString& lua, const QString& classic) {
    return ask(hyprSocket(), "dispatch " + lua.toUtf8(), false).trimmed() == "ok" || ask(hyprSocket(), "dispatch " + classic.toUtf8(), false).trimmed() == "ok";
}
inline bool closeWindow(const Win& w) {
    if (!wayfireSocket().isEmpty()) return wayfire("window-rules/close-view", {{"id", w.id.toLongLong()}})["result"].toString() == "ok";
    return !hyprSocket().isEmpty() && hyprDo("hl.dsp.window.close({ window = \"address:" + w.id + "\" })", "closewindow address:" + w.id);
}
inline bool showWindow(const Win& w) {
    if (!wayfireSocket().isEmpty()) return wayfire("window-rules/focus-view", {{"id", w.id.toLongLong()}})["result"].toString() == "ok";
    return !hyprSocket().isEmpty() && hyprDo("hl.dsp.focus({ window = \"address:" + w.id + "\" })", "focuswindow address:" + w.id);
}

// ------------------------------------------------------------------------------------------------ names people know
struct Entry { QString id, name, icon, exec; };
inline const QHash<QString, Entry>& entries() {                    // an application by its id, its window's class, its program
    static const QHash<QString, Entry> all = [] {
        QHash<QString, Entry> strong, weak;
        QStringList dirs{qEnvironmentVariable("XDG_DATA_HOME", QDir::homePath() + "/.local/share")};
        dirs += qEnvironmentVariable("XDG_DATA_DIRS", "/usr/local/share:/usr/share").split(':', Qt::SkipEmptyParts);
        for (const QString& d : {QDir::homePath() + "/.local/share/flatpak/exports/share", QString("/var/lib/flatpak/exports/share")}) if (!dirs.contains(d)) dirs << d;
        for (const QString& dir : dirs)
            for (const QString& f : QDir(dir + "/applications").entryList({"*.desktop"}, QDir::Files)) {
                Entry e;
                QString wm;
                bool main = false, hidden = false;
                for (const QByteArray& raw : slurp(dir + "/applications/" + f).split('\n')) {
                    const QString l = QString::fromUtf8(raw).trimmed();
                    if (l.startsWith('[')) { if (main) break; main = l == "[Desktop Entry]"; continue; }
                    if (!main) continue;
                    if (l.startsWith("Name=")) e.name = l.mid(5);
                    else if (l.startsWith("Icon=")) e.icon = l.mid(5);
                    else if (l.startsWith("Exec=")) e.exec = l.mid(5);
                    else if (l.startsWith("StartupWMClass=")) wm = l.mid(15).toLower();
                    else if (l == "NoDisplay=true" || l == "Hidden=true" || l == "Terminal=true") hidden = true;
                }
                if (e.name.isEmpty()) continue;
                e.id = f.chopped(8);
                for (const QString& k : {e.id.toLower(), wm}) if (!k.isEmpty() && !strong.contains(k)) strong[k] = e;
                QString prog = e.exec.section(' ', 0, 0).section('/', -1).toLower();
                static const QSet<QString> shared{"env", "sh", "bash", "python", "python3", "flatpak", "steam", "wine", "java", "xdg-open", "gtk-launch", "kcmshell6", "systemsettings"};
                if (!hidden && !prog.isEmpty() && !shared.contains(prog) && !weak.contains(prog)) weak[prog] = e;
            }
        for (auto it = weak.cbegin(); it != weak.cend(); ++it) if (!strong.contains(it.key())) strong[it.key()] = it.value();
        return strong;
    }();
    return all;
}
inline Entry entryFor(const QString& id) {
    const QString k = id.toLower();
    if (k.isEmpty()) return {};
    if (auto it = entries().constFind(k); it != entries().cend()) return *it;
    if (k.contains('.')) if (auto it = entries().constFind(k.section('.', -1)); it != entries().cend()) return *it;
    return {};
}
struct Known { const char *key, *name, *what; int section; };      // the parts of a system nobody meets by name
inline const Known* known(const QString& prog) {
    static const Known list[] = {
        {"wayfire", "Wayfire", "draws the windows", 2}, {"hyprland", "Hyprland", "draws the windows", 2}, {"labwc", "labwc", "draws the windows", 2}, {"kwin_wayland", "KWin", "draws the windows", 2},
        {"xwayland", "Xwayland", "room for older programs", 2}, {"quickshell", "Desktop shell", "bar, launcher, panels", 1}, {"qs", "Desktop shell", "bar, launcher, panels", 1}, {"qs (zoria)", "ZORIA", "this desktop", 1},
        {"plasmashell", "Plasma", "this desktop", 1}, {"zoria-helper", "ZORIA", "this desktop", 1}, {"zoriafs", "ZORIA", "this desktop", 1},
        {"pipewire", "Sound", "PipeWire", 2}, {"wireplumber", "Sound", "PipeWire", 2}, {"pipewire-pulse", "Sound", "PipeWire", 2}, {"pulseaudio", "Sound", "PulseAudio", 2},
        {"networkmanager", "Network", "NetworkManager", 2}, {"wpa_supplicant", "Network", "NetworkManager", 2}, {"nm-dispatcher", "Network", "NetworkManager", 2}, {"iwd", "Network", "iwd", 2}, {"systemd-network", "Network", "systemd-networkd", 2},
        {"bluetoothd", "Bluetooth", "headphones, mice, phones", 2}, {"cupsd", "Printing", "CUPS", 2}, {"avahi-daemon", "Local names", "finds devices on this network", 2},
        {"systemd", "systemd", "starts everything", 2}, {"(sd-pam)", "systemd", "starts everything", 2}, {"systemd-journal", "Journal", "the system's diary", 2}, {"systemd-logind", "Logins", "who sits here, sleep, the lid", 2},
        {"systemd-udevd", "Devices", "what is plugged in", 2}, {"systemd-resolve", "Name lookup", "DNS", 2}, {"systemd-timesyn", "Clock", "keeps the time right", 2}, {"systemd-oomd", "Memory guard", "ends what eats all memory", 2},
        {"dbus-broker", "Messages", "D-Bus: programs talk here", 2}, {"dbus-broker-lau", "Messages", "D-Bus: programs talk here", 2}, {"dbus-daemon", "Messages", "D-Bus: programs talk here", 2},
        {"polkitd", "Permissions", "asks for your password", 2}, {"polkit-kde-auth", "Permissions", "asks for your password", 2}, {"udisksd", "Disks", "mounts drives", 2}, {"upowerd", "Battery", "how much is left", 2},
        {"power-profiles-", "Power profile", "fast or quiet", 2}, {"sddm", "Login screen", "SDDM", 2}, {"sddm-helper", "Login screen", "SDDM", 2}, {"greetd", "Login screen", "greetd", 2}, {"ly", "Login screen", "ly", 2},
        {"xdg-desktop-por", "Portals", "file dialogs for programs", 1}, {"xdg-document-po", "Portals", "file dialogs for programs", 1}, {"xdg-permission-", "Portals", "file dialogs for programs", 1}, {"zoria-portal", "Portals", "file dialogs for programs", 1},
        {"gvfsd", "File access", "phones, networks, trash", 1}, {"gvfsd-fuse", "File access", "phones, networks, trash", 1}, {"gvfsd-metadata", "File access", "phones, networks, trash", 1}, {"gvfs-udisks2-vo", "File access", "phones, networks, trash", 1},
        {"baloo_file", "File indexer", "reads your home for search", 1}, {"tracker-miner-f", "File indexer", "reads your home for search", 1}, {"localsearch-3", "File indexer", "reads your home for search", 1},
        {"dockerd", "Docker", "containers", 1}, {"containerd", "Docker", "containers", 1}, {"docker-proxy", "Docker", "containers", 1}, {"containerd-shim", "Docker", "containers", 1}, {"conmon", "Podman", "containers", 1},
        {"libvirtd", "Virtual machines", "libvirt", 1}, {"virtqemud", "Virtual machines", "libvirt", 1}, {"ollama", "Ollama", "language models", 1}, {"llama-server", "llama-server", "a language model", 1},
        {"gnome-keyring-d", "Keyring", "keeps passwords", 1}, {"ksecretd", "Keyring", "keeps passwords", 1}, {"kwalletd6", "Keyring", "keeps passwords", 1}, {"ssh-agent", "Keys", "SSH and GPG", 1}, {"gcr-ssh-agent", "Keys", "SSH and GPG", 1},
        {"gpg-agent", "Keys", "SSH and GPG", 1}, {"scdaemon", "Keys", "SSH and GPG", 1}, {"keyboxd", "Keys", "SSH and GPG", 1}, {"dirmngr", "Keys", "SSH and GPG", 1}, {"swayidle", "Idle watch", "dims and locks", 1}, {"hypridle", "Idle watch", "dims and locks", 1},
        {"cronie", "Timed jobs", "cron", 2}, {"crond", "Timed jobs", "cron", 2}, {"sshd", "SSH server", "logins from elsewhere", 2}, {"agetty", "Text consoles", "Ctrl+Alt+F2", 2}, {"earlyoom", "Memory guard", "ends what eats all memory", 2}, {"rtkit-daemon", "Sound", "PipeWire", 2}};
    static const QHash<QString, const Known*> at = [] { QHash<QString, const Known*> h; for (const Known& k : list) h[k.key] = &k; return h; }();
    return at.value(prog.toLower(), nullptr);
}

// ------------------------------------------------------------------------------------------------ processes into tasks
inline bool compositorOrShell(const QString& comm) {
    static const QSet<QString> names{"hyprland", "wayfire", "labwc", "kwin_wayland", "kwin_x11", "quickshell", "qs", "qs (zoria)", "plasmashell", "gnome-shell", "sway", "niri"};
    return names.contains(comm.toLower());
}
inline QString unitOf(const QString& cg) {                         // the innermost service or scope
    const QStringList parts = cg.split('/', Qt::SkipEmptyParts);
    for (int i = int(parts.size()) - 1; i >= 0; --i) { if (parts[i].endsWith(".service") || parts[i].endsWith(".scope")) return parts[i]; if (parts[i].startsWith("openrc.")) return parts[i].mid(7) + ".service"; }      // OpenRC names a service's group so
    return {};
}
inline QString appOfScope(const QString& unit) {                   // app-com.example.App-1234.scope, app-gnome-org.x.App-12.scope, app-x@1.service, x-1234.scope
    static const QRegularExpression re("^(?:app-)?(?:(?:gnome|flatpak|kde|KDE)-)?(.+?)(?:[-@][0-9a-f]+)?\\.(?:scope|service)$");
    const auto m = re.match(unit);
    QString s = m.hasMatch() ? m.captured(1) : unit;
    return s.replace("\\x2d", "-");
}
inline QString progOf(const Proc& p) {
    // the kernel cuts a name at 15 letters: the program file's, where it begins the same, is the whole one
    const QString file = p.exe.section('/', -1);
    return p.comm.size() >= 15 && file.startsWith(p.comm) ? file : p.comm;
}

inline QList<Task> group(const Snapshot& s, uint me) {
    const auto& ps = s.procs;
    QHash<int, Win> winAt;
    for (const Win& w : s.windows) if (!winAt.contains(w.pid)) winAt[w.pid] = w;
    auto parent = [&](int pid) { const auto it = ps.constFind(pid); return it == ps.cend() ? 0 : it->ppid; };

    // the desktop's own ground: the first process, your service manager, and from the login to the compositor and the
    // shell. A compositor started inside a program (a test in a terminal) is that program's, not this ground.
    QSet<int> ground{0, 1};
    for (const Proc& p : ps) if (p.comm == "systemd" && p.ppid == 1) ground << p.pid;
    for (const Proc& p : ps) {
        if (!compositorOrShell(p.comm) || p.uid != me || unitOf(p.cg).startsWith("app-")) continue;
        QList<int> up{p.pid};
        bool nested = false;
        for (int q = p.ppid, n = 0; q > 1 && n < 64 && !nested; q = parent(q), ++n) { nested = winAt.contains(q) || unitOf(ps.value(q).cg).startsWith("app-"); up << q; }
        if (!nested) for (int q : up) ground << q;
    }

    QHash<QString, int> at;
    QList<Task> out;
    QHash<QString, QString> scopeKey;                               // a scope whose first process has a window: that window's task
    static const QRegularExpression tail("-(\\d+)\\.scope$");
    for (const Proc& p : ps) {
        const QString u = unitOf(p.cg);
        if (const auto m = tail.match(u); m.hasMatch() && winAt.contains(m.captured(1).toInt())) scopeKey[u] = "app:" + winAt[m.captured(1).toInt()].app.toLower();
    }
    for (const Proc& p : ps) {
        QString key, name, what, app;
        int section = 1;
        const QString unit = unitOf(p.cg);
        if (p.pid == 2 || p.ppid == 2) key = "kernel", name = "Kernel", what = "threads of Linux itself", section = 2;
        else {
            int top = p.pid, held = 0;                              // the nearest one with a window, else the furthest that is still a program
            for (int q = p.pid, n = 0; q > 1 && n < 64; q = parent(q), ++n) {
                if (winAt.contains(q) && !ground.contains(q)) { held = q; break; }
                if (ground.contains(q)) { if (n == 0) top = q; break; }
                top = q;
            }
            const Proc& t = held ? p : ps.contains(top) ? *ps.constFind(top) : p;
            const QString tu = unitOf(t.cg), prog = progOf(t);
            const Known* k = known(prog);
            if (!k) k = known(t.comm);
            if (held) app = winAt[held].app, key = "app:" + app.toLower();
            else if (!scopeKey.value(tu).isEmpty()) key = scopeKey[tu], app = key.mid(4);
            else if (k && !(t.uid == me && tu.startsWith("app-"))) key = QString("known:") + k->name, name = k->name, what = k->what, section = k->section;
            else if (ground.contains(t.pid) && t.uid == me) key = "known:Session", name = "Session", what = "what logged you in", section = 2;
            else if (t.uid != me || t.cg.startsWith("/system.slice")) {
                section = 2;
                const QString n = tu.endsWith(".service") ? tu.chopped(8).section('@', 0, 0) : prog;
                key = "sys:" + n.toLower(), name = n, what = t.uid == me ? "" : "a system service";
            } else {
                const QString id = tu.startsWith("app-") || tu.endsWith(".scope") ? (tu.startsWith("session-") || tu == "init.scope" ? prog : appOfScope(tu)) : tu.endsWith(".service") ? tu.chopped(8) : prog;
                key = "app:" + id.toLower(), app = id;
            }
        }
        int i = at.value(key, -1);
        if (i < 0) {
            Task t;
            t.key = key, t.name = name, t.what = what, t.app = app, t.section = section, t.start = p.start, t.mine = p.uid == me;
            i = at[key] = int(out.size());
            out << t;
        }
        Task& t = out[i];
        t.pids << p.pid;
        if (t.app.isEmpty()) t.app = app;
        if (t.unit.isEmpty() && unit.endsWith(".service") && !unit.startsWith("user@")) t.unit = unit;
        t.cpu += p.cpu, t.rd += p.rdRate, t.wr += p.wrRate, t.gpu = std::min(1.0, t.gpu + p.gpu), t.mem += p.mem, t.conns += p.conns;
        t.ticks += p.ticks, t.rdAll += p.rd, t.wrAll += p.wr;
        t.start = std::min(t.start, p.start), t.mine = t.mine && p.uid == me;
        t.guarded = t.guarded || p.pid == int(getpid()) || ground.contains(p.pid);      // the desktop, or this very window
    }
    for (const Win& w : s.windows) {
        const Task* best = nullptr;
        for (const Task& t : std::as_const(out)) if (t.key == "app:" + w.app.toLower()) best = &t;
        if (best) out[int(best - out.constData())].windows << w;
    }
    for (Task& t : out) {
        std::sort(t.pids.begin(), t.pids.end(), [&](int a, int b) { const Proc &x = *ps.constFind(a), &y = *ps.constFind(b); return x.start != y.start ? x.start < y.start : a < b; });
        if (!t.windows.isEmpty()) t.section = 0;
        if (t.name.isEmpty()) {
            const Entry e = entryFor(t.app);
            QString n = e.name.isEmpty() ? t.app.section('.', -1) : e.name;
            if (n.isEmpty()) n = ps.value(t.pids.first()).comm;
            t.name = n;
        }
        if (t.key.startsWith("known:") && t.section == 2) t.guarded = t.guarded || t.name == "Messages" || t.name == "systemd" || t.name == "Logins";
        if (t.key == "kernel") t.guarded = true;
        const char first = ps.value(t.pids.first()).state;
        t.state = first == 'T' || first == 't' ? 'T' : first == 'Z' ? 'Z' : first == 'D' && t.key != "kernel" ? 'D' : 'S';
    }
    return out;
}

// ------------------------------------------------------------------------------------------------ reading it all
class Reader {
public:
    QString root = "/proc";
    uint me = getuid();
    bool ofDesktop = true;                                          // ask the compositor for its windows
    std::optional<QList<Win>> given;                                // windows told by a test
    QHash<int, double> nvidia;                                      // pid -> share of the NVIDIA card, when someone asked it

    Snapshot read() {
        Snapshot s;
        s.at = double(m_clock.isValid() ? m_clock.nsecsElapsed() : (m_clock.start(), 0)) / 1e9;
        s.cpus = std::max(1, int(QDir(root == "/proc" ? "/sys/devices/system/cpu" : root + "/cpus").entryList({"cpu[0-9]*"}, QDir::Dirs).size()));
        s.btime = bootTime();
        s.dt = m_at < 0 ? 0 : s.at - m_at;
        const long clk = sysconf(_SC_CLK_TCK), page = sysconf(_SC_PAGESIZE);
        s.sockets = readSockets(root);
        QHash<quint64, int> socketAt;
        for (int i = 0; i < s.sockets.size(); ++i) if (s.sockets[i].inode) socketAt[s.sockets[i].inode] = i;
        QHash<int, Proc> seen;
        for (const QString& d : QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            bool number = false;
            const int pid = d.toInt(&number);
            if (!number || pid <= 0) continue;
            const QString at = root + "/" + d;
            Proc p;
            if (!parseStat(slurp(at + "/stat"), p)) continue;       // gone meanwhile
            p.pid = pid;
            struct stat st{};
            if (::stat(QFile::encodeName(at).constData(), &st) == 0) p.uid = st.st_uid;
            if (root != "/proc") if (const QByteArray u = slurp(at + "/uid"); !u.isEmpty()) p.uid = u.trimmed().toUInt();
            const QList<QByteArray> m = slurp(at + "/statm").simplified().split(' ');
            if (m.size() > 2) p.mem = std::max(0LL, m[1].toLongLong() - m[2].toLongLong()) * page;
            const auto old = m_seen.constFind(pid);
            const bool same = old != m_seen.cend() && old->start == p.start;
            if (same && old->comm == p.comm) p.args = old->args, p.exe = old->exe, p.cg = old->cg;
            else {
                QByteArray a = slurp(at + "/cmdline");
                while (a.endsWith('\0')) a.chop(1);
                p.args = QString::fromUtf8(a.replace('\0', ' ')).left(600);
                p.exe = QFile::symLinkTarget(at + "/exe");
                if (p.exe.endsWith(" (deleted)")) p.exe.chop(10);
                for (const QByteArray& l : slurp(at + "/cgroup").split('\n')) if (l.startsWith("0::")) p.cg = QString::fromUtf8(l.mid(3));
            }
            if (p.uid == me && p.ppid != 2) own(at, p, socketAt, s.sockets);
            if (same && s.dt > 0) {
                p.cpu = std::clamp(double(p.ticks - old->ticks) / double(clk) / s.dt / s.cpus, 0.0, 1.0);
                p.rdRate = std::max(0.0, double(p.rd - old->rd) / s.dt), p.wrRate = std::max(0.0, double(p.wr - old->wr) / s.dt);
                p.gpu = std::clamp(double(p.gfx - old->gfx) / 1e9 / s.dt, 0.0, 1.0);
            }
            if (nvidia.contains(pid)) p.gpu = std::max(p.gpu, nvidia[pid]);
            seen[pid] = p;
            s.procs[pid] = p;
        }
        m_seen = seen, m_at = s.at;
        s.windows = given ? *given : ofDesktop ? readWindows() : QList<Win>{};
        s.tasks = group(s, me);
        return s;
    }
private:
    QElapsedTimer m_clock;
    double m_at = -1;
    QHash<int, Proc> m_seen;
    qint64 bootTime() const { for (const QByteArray& l : slurp(root + "/stat").split('\n')) if (l.startsWith("btime ")) return l.mid(6).trimmed().toLongLong(); return 0; }
    static void own(const QString& at, Proc& p, const QHash<quint64, int>& socketAt, QList<Socket>& sockets) {      // what only your own processes let you see
        for (const QByteArray& l : slurp(at + "/io").split('\n')) {
            if (l.startsWith("read_bytes: ")) p.rd = l.mid(12).trimmed().toLongLong();
            else if (l.startsWith("write_bytes: ")) p.wr = l.mid(13).trimmed().toLongLong();
        }
        const QByteArray dir = QFile::encodeName(at + "/fd");
        DIR* d = opendir(dir.constData());
        if (!d) return;
        QHash<QByteArray, qint64> clients;                          // one graphics client may be open many times
        while (const dirent* e = readdir(d)) {
            if (e->d_name[0] == '.') continue;
            char to[256];
            const ssize_t n = readlinkat(dirfd(d), e->d_name, to, sizeof to - 1);
            if (n <= 0) continue;
            to[n] = 0;
            if (strncmp(to, "socket:[", 8) == 0) {
                if (const auto it = socketAt.constFind(strtoull(to + 8, nullptr, 10)); it != socketAt.cend()) { sockets[*it].pid = p.pid; if (!sockets[*it].listening) ++p.conns; }
            } else if (strncmp(to, "/dev/dri/", 9) == 0) {
                QByteArray id;
                qint64 ns = 0;
                for (const QByteArray& l : slurp(at + "/fdinfo/" + e->d_name).split('\n')) {
                    if (l.startsWith("drm-client-id:")) id = l.mid(14).trimmed();
                    else if (l.startsWith("drm-engine-gfx:") || l.startsWith("drm-engine-render:") || l.startsWith("drm-engine-compute:")) ns += l.mid(l.indexOf(':') + 1).trimmed().split(' ')[0].toLongLong();
                }
                if (!id.isEmpty()) clients[id] = std::max(clients.value(id), ns);
            } else if (strncmp(to, "/dev/nvidia0", 12) == 0) p.nvidia = true;
        }
        closedir(d);
        for (qint64 ns : clients) p.gfx += ns;
    }
};

}  // namespace procs
