// portal.cpp — xdg-desktop-portal-zoria: ZORIA answering the system's own dialogs and questions (ROADMAP 204).
//
//   zoria-portal          the backend, on the session bus as org.freedesktop.impl.portal.desktop.zoria
//   zoria-portal screen   what xdg-desktop-portal-wlr runs to have a screen chosen: prints "Monitor: NAME", or nothing
//
// xdg-desktop-portal asks it what /usr/share/xdg-desktop-portal/portals/zoria.portal lists, where a desktop's
// portals.conf names it (scripts/session-common.sh, zoria_portals):
//   Settings      org.freedesktop.appearance: color-scheme (the preset dark or light), accent-color (its accent) and
//                 contrast. GTK 4, libadwaita, Qt 6.5+, Firefox and Chromium follow them; a new preset reaches them
//                 at once (SettingChanged), from the look the shell writes for its own apps (apptheme.hpp).
//   FileChooser   INDEX's chooser for all three: OpenFile (zoria-files --choose file|picture|folder, --multiple, the
//                 app's types as --filter), SaveFile (--choose save --name, the types), SaveFiles (a folder, the
//                 files' names under it).
//   AppChooser    INDEX again (zoria-files --choose program): which program opens a file or a link an app hands to the
//                 system. "Always" there is kept in mimeapps.list, the profile's and the one the portal reads.
//   Screenshot    a screen, a window or an area pointed at on the desktop itself (zoria-helper labwc screenshot-for,
//                 modules/shot); the whole desktop unasked only once the system has your permission for that app.
//                 PickColor goes on to xdg-desktop-portal-wlr.
//   Access        may an app do this (pictures without pointing, the camera, your location, the wallpaper): INDEX's
//                 window (zoria-files --choose consent) says what the app gets and for how long. The system keeps the
//                 answer, a closed window as a no; Settings → Permissions lists them and takes them back.
//   Account       an app asks who you are: the same window shows your name, login and the picture the shell uses
//                 (app-theme.json names it), and only Allow gives them. Nothing is kept: it is asked every time.
//   Inhibit       an app asks not to be put to sleep, or not to have the screen go dark: held as logind's "idle" lock in
//                 the app's name, so Settings and CONTROL list it. It holds off what happens by itself (zoria-helper
//                 idle, and the bar's idle inhibitor through $XDG_RUNTIME_DIR/zoria-awake.json), never your own Suspend.
//                 The older way to ask, org.freedesktop.ScreenSaver (players, games), is answered too, in the same way.
//   ScreenCast    xdg-desktop-portal-wlr's, handed on call by call; ours is the question, INDEX's window with the
//                 name of who asks (zoria-files --choose screen). Refused there, nothing is shared.
//
// Which look: the profile's, as the session publishes it (ZORIA_PROFILE_STATE / ZORIA_PROFILE_CONFIG); without them
// (a session started before this backend) the look the shell wrote last, among the profiles. ZORIA_PORTAL_CHOOSER
// names another chooser program, ZORIA_PORTAL_SHOOTER another screenshot helper (the tests).
#include "apptheme.hpp"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusVariant>
#include <QDBusVirtualObject>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#include <QDBusUnixFileDescriptor>
#include <QDateTime>
#include <QDirIterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QProcess>
#include <QSaveFile>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <cstdio>
#include <map>
#include <pwd.h>
#include <unistd.h>
#include <memory>

static const char* const Name = "org.freedesktop.impl.portal.desktop.zoria";
static const char* const Path = "/org/freedesktop/portal/desktop";
static const char* const Wlr = "org.freedesktop.impl.portal.desktop.wlr";       // who shares the screen (xdg-desktop-portal-wlr)
static const char* const Gtk = "org.freedesktop.impl.portal.desktop.gtk";
static const char* const Cast = "org.freedesktop.impl.portal.ScreenCast";
static const char* const Shot = "org.freedesktop.impl.portal.Screenshot";

struct Rgb { double r = 0, g = 0, b = 0; };
Q_DECLARE_METATYPE(Rgb)
QDBusArgument& operator<<(QDBusArgument& a, const Rgb& c) { a.beginStructure(); a << c.r << c.g << c.b; a.endStructure(); return a; }
const QDBusArgument& operator>>(const QDBusArgument& a, Rgb& c) { a.beginStructure(); a >> c.r >> c.g >> c.b; a.endStructure(); return a; }
using Namespaces = QMap<QString, QVariantMap>;
Q_DECLARE_METATYPE(Namespaces)

// The profile's state and config folders: published by the session, else the profile whose look was written last.
static QString profileState() {
    QString s = qEnvironmentVariable("ZORIA_PROFILE_STATE");
    if (!s.isEmpty()) return s;
    QString base = qEnvironmentVariable("ZORIA_BASE_STATE_HOME");
    if (base.isEmpty()) base = qEnvironmentVariable("XDG_STATE_HOME");
    if (base.isEmpty()) base = QDir::homePath() + "/.local/state";
    QString best = base;
    QDateTime newest = QFileInfo(base + "/zoria/app-theme.json").lastModified();
    for (const QFileInfo& d : QDir(base + "/zoria").entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QFileInfo f(d.filePath() + "/zoria/app-theme.json");
        if (f.exists() && (!newest.isValid() || f.lastModified() > newest)) { newest = f.lastModified(); best = d.filePath(); }
    }
    return best;
}
static QString profileConfig(const QString& state) {
    QString c = qEnvironmentVariable("ZORIA_PROFILE_CONFIG");
    if (!c.isEmpty()) return c;
    const QString base = qEnvironmentVariable("ZORIA_BASE_CONFIG_HOME", QDir::homePath() + "/.config");
    const QString guess = base + "/zoria/profiles/" + QFileInfo(state).fileName();
    return QFileInfo(state).dir().dirName() == "zoria" && QFileInfo(guess).isDir() ? guess : QString();
}

// ---- Settings -------------------------------------------------------------------------------------------------------
static QVariantMap appearance(const apptheme::Theme& t) {
    auto channel = [&](int at) { return t.accent.mid(at, 2).toInt(nullptr, 16) / 255.0; };
    return {{"color-scheme", QVariant::fromValue(uint(t.dark ? 1 : 2))},
            {"accent-color", QVariant::fromValue(Rgb{channel(1), channel(3), channel(5)})},
            {"contrast", QVariant::fromValue(uint(0))}};
}
static bool wanted(const QStringList& names, const QString& ns) {
    if (names.isEmpty()) return true;
    for (const QString& n : names) {
        if (n.isEmpty() || n == ns) return true;
        if (n.endsWith(".*") && ns.startsWith(n.left(n.size() - 1))) return true;
    }
    return false;
}

// ---- FileChooser ----------------------------------------------------------------------------------------------------
// One filter (sa(us)) as INDEX takes it: "Label|*.png;image/png" (kind 0 a glob, 1 a mime type)
static QString filterOf(const QDBusArgument& arg) {
    QString label;
    QStringList patterns;
    arg.beginStructure();
    arg >> label;
    arg.beginArray();
    while (!arg.atEnd()) {
        uint kind = 0;
        QString pattern;
        arg.beginStructure();
        arg >> kind >> pattern;
        arg.endStructure();
        if (!pattern.contains('|') && !pattern.contains(';')) patterns << pattern;
    }
    arg.endArray();
    arg.endStructure();
    return label.remove('|') + "|" + patterns.join(';');
}
static QStringList filtersOf(const QDBusArgument& arg) {
    QStringList out;
    arg.beginArray();
    while (!arg.atEnd()) out << filterOf(arg);
    arg.endArray();
    return out;
}

// The options a{sv}, read while the message is there: Qt hands an "ay" (a folder, a file) over as bytes still inside
// the message, gone once it is, so they are copied here.
static QVariantMap optionsOf(const QVariant& v) {
    if (v.userType() != qMetaTypeId<QDBusArgument>()) return v.toMap();
    QVariantMap m;
    const QDBusArgument arg = v.value<QDBusArgument>();
    arg.beginMap();
    while (!arg.atEnd()) {
        QString key;
        QDBusVariant value;
        arg.beginMapEntry();
        arg >> key >> value;
        arg.endMapEntry();
        QVariant x = value.variant();
        if (x.userType() == QMetaType::QByteArray) { const QByteArray b = x.toByteArray(); x = QByteArray(b.constData(), b.size()); }
        else if (x.userType() == qMetaTypeId<QDBusArgument>()) {
            const QDBusArgument inner = x.value<QDBusArgument>();
            if (key == "filters") x = filtersOf(inner);
            else if (key == "current_filter") x = filterOf(inner);
            else if (key == "files") {                               // aay: the names SaveFiles is to save
                QStringList names;
                inner.beginArray();
                while (!inner.atEnd()) { QByteArray b; inner >> b; while (b.endsWith('\0')) b.chop(1); names << QString::fromUtf8(b); }
                inner.endArray();
                x = names;
            } else if (key == "choices") x = true;                   // that there are some
            else continue;
        }
        m.insert(key, x);
    }
    arg.endMap();
    return m;
}
static QString bytesPath(const QVariant& v) {           // an "ay" path
    QByteArray b = v.toByteArray();
    while (b.endsWith('\0')) b.chop(1);
    return QString::fromUtf8(b);
}
// true when every pattern of every filter is a picture (a mime type image/…, or a picture's extension)
static bool picturesOnly(const QStringList& filters) {
    static const QStringList exts{".png", ".jpg", ".jpeg", ".webp", ".gif", ".bmp", ".svg", ".avif", ".jxl", ".ico", ".tif", ".tiff"};
    bool any = false;
    for (const QString& f : filters)
        for (QString pattern : f.mid(f.indexOf('|') + 1).split(';', Qt::SkipEmptyParts)) {
            pattern = pattern.toLower();
            any = true;
            if (pattern.contains('/') ? !pattern.startsWith("image/") : std::none_of(exts.begin(), exts.end(), [&](const QString& e) { return pattern.endsWith(e); }))
                return false;
        }
    return any;
}

// Who asks, by the name a person knows: the app's id when the system knows one (Flatpak), else the program behind the
// connection. xdg-desktop-portal names the connection in the handle: …/request/1_234/token is :1.234.
static QString programName(const QString& id, const QString& handle) {
    QStringList dirs{qEnvironmentVariable("XDG_DATA_HOME", QDir::homePath() + "/.local/share")};
    dirs += qEnvironmentVariable("XDG_DATA_DIRS", "/usr/local/share:/usr/share").split(':', Qt::SkipEmptyParts);
    auto nameIn = [](const QString& file, const QString& program) {      // its Name=, when it starts PROGRAM ("": whatever it starts)
        QFile f(file);
        if (!f.open(QIODevice::ReadOnly)) return QString();
        QString name, exec;
        bool entry = false;
        while (!f.atEnd()) {
            const QString line = QString::fromUtf8(f.readLine()).trimmed();
            if (line.startsWith('[')) { if (entry) break; entry = line == "[Desktop Entry]"; }
            else if (entry && line.startsWith("Name=")) name = line.mid(5);
            else if (entry && line.startsWith("Exec=")) exec = QFileInfo(line.mid(5).section(' ', 0, 0).remove('"')).fileName();
        }
        return program.isEmpty() || exec == program ? name : QString();
    };
    if (!id.isEmpty() && !id.contains('/'))
        for (const QString& d : dirs) if (const QString n = nameIn(d + "/applications/" + id + ".desktop", {}); !n.isEmpty()) return n;
    if (!id.isEmpty()) return id.section('.', -1);
    const QString who = ":" + handle.section('/', -2, -2).replace('_', '.');
    const QDBusReply<uint> pid = QDBusConnection::sessionBus().interface()->servicePid(who);
    if (!pid.isValid()) return {};
    const QString proc = QString("/proc/%1").arg(pid.value());
    QString program = QFileInfo(QFile::symLinkTarget(proc + "/exe")).fileName();
    if (QFile comm(proc + "/comm"); program.isEmpty() && comm.open(QIODevice::ReadOnly)) program = QString::fromUtf8(comm.readAll()).trimmed();
    if (program.isEmpty()) return {};
    for (const QString& d : dirs)
        for (const QFileInfo& f : QDir(d + "/applications").entryInfoList({"*.desktop"}, QDir::Files))
            if (const QString n = nameIn(f.filePath(), program); !n.isEmpty()) return n;
    return program.left(1).toUpper() + program.mid(1);
}

class Portal;

// One dialog: its Request object at the handle, closed by xdg-desktop-portal when the app gives up.
class Request : public QDBusVirtualObject {
public:
    std::function<void()> closed;
    QString xml = R"(<interface name="org.freedesktop.impl.portal.Request"><method name="Close"/></interface>)";       // or a Session, closed the same way
    QString introspect(const QString&) const override { return xml; }
    bool handleMessage(const QDBusMessage& msg, const QDBusConnection& bus) override {
        if (msg.interface() == "org.freedesktop.DBus.Properties" && xml.contains("version")) {
            if (msg.member() == "GetAll") { bus.send(msg.createReply(QVariant(QVariantMap{{"version", uint(1)}}))); return true; }
            if (msg.member() == "Get" && msg.arguments().value(1).toString() == "version") { bus.send(msg.createReply(QVariant::fromValue(QDBusVariant(uint(1))))); return true; }
        }
        if (msg.member() != "Close") return false;
        bus.send(msg.createReply());
        if (closed) closed();
        return true;
    }
};

// org.freedesktop.ScreenSaver, which programs asked before there was a portal: the screen stays lit until UnInhibit, or
// until the program is gone. There is no screen saver to turn on, and locking is not for any program to ask.
class ScreenSaver : public QDBusVirtualObject {
public:
    std::function<uint(const QString&, const QString&, const QString&)> hold;      // the program, why, its name on the bus
    std::function<void(uint, const QString&)> drop;
    QString introspect(const QString&) const override {
        return R"(<interface name="org.freedesktop.ScreenSaver">
<method name="Inhibit"><arg type="s" name="application_name" direction="in"/><arg type="s" name="reason_for_inhibit" direction="in"/><arg type="u" name="cookie" direction="out"/></method>
<method name="UnInhibit"><arg type="u" name="cookie" direction="in"/></method>
<method name="GetActive"><arg type="b" direction="out"/></method>
<method name="GetActiveTime"><arg type="u" direction="out"/></method>
<method name="SimulateUserActivity"/></interface>)";
    }
    bool handleMessage(const QDBusMessage& msg, const QDBusConnection& bus) override {
        if (msg.interface() != "org.freedesktop.ScreenSaver" && !msg.interface().isEmpty()) return false;
        const QVariantList a = msg.arguments();
        const QString m = msg.member();
        if (m == "Inhibit" && msg.signature() == "ss") bus.send(msg.createReply(QVariant(hold(a[0].toString(), a[1].toString(), msg.service()))));
        else if (m == "UnInhibit" && msg.signature() == "u") { drop(a[0].toUInt(), msg.service()); bus.send(msg.createReply()); }
        else if (m == "GetActive") bus.send(msg.createReply(QVariant(false)));
        else if (m == "GetActiveTime") bus.send(msg.createReply(QVariant(uint(0))));
        else if (m == "SimulateUserActivity") bus.send(msg.createReply());
        else return false;
        return true;
    }
};

class Portal : public QDBusVirtualObject {
public:
    apptheme::Theme theme = apptheme::load();
    QString state, config, root;

    QString introspect(const QString&) const override {
        return R"(<interface name="org.freedesktop.impl.portal.Settings">
<method name="ReadAll"><arg type="as" name="namespaces" direction="in"/><arg type="a{sa{sv}}" name="value" direction="out"/></method>
<method name="Read"><arg type="s" name="namespace" direction="in"/><arg type="s" name="key" direction="in"/><arg type="v" name="value" direction="out"/></method>
<signal name="SettingChanged"><arg type="s" name="namespace"/><arg type="s" name="key"/><arg type="v" name="value"/></signal>
<property name="version" type="u" access="read"/></interface>
<interface name="org.freedesktop.impl.portal.FileChooser">
<method name="OpenFile"><arg type="o" name="handle" direction="in"/><arg type="s" name="app_id" direction="in"/><arg type="s" name="parent_window" direction="in"/><arg type="s" name="title" direction="in"/><arg type="a{sv}" name="options" direction="in"/><arg type="u" name="response" direction="out"/><arg type="a{sv}" name="results" direction="out"/></method>
<method name="SaveFile"><arg type="o" name="handle" direction="in"/><arg type="s" name="app_id" direction="in"/><arg type="s" name="parent_window" direction="in"/><arg type="s" name="title" direction="in"/><arg type="a{sv}" name="options" direction="in"/><arg type="u" name="response" direction="out"/><arg type="a{sv}" name="results" direction="out"/></method>
<method name="SaveFiles"><arg type="o" name="handle" direction="in"/><arg type="s" name="app_id" direction="in"/><arg type="s" name="parent_window" direction="in"/><arg type="s" name="title" direction="in"/><arg type="a{sv}" name="options" direction="in"/><arg type="u" name="response" direction="out"/><arg type="a{sv}" name="results" direction="out"/></method>
<property name="version" type="u" access="read"/></interface>
<interface name="org.freedesktop.impl.portal.AppChooser">
<method name="ChooseApplication"><arg type="o" name="handle" direction="in"/><arg type="s" name="app_id" direction="in"/><arg type="s" name="parent_window" direction="in"/><arg type="as" name="choices" direction="in"/><arg type="a{sv}" name="options" direction="in"/><arg type="u" name="response" direction="out"/><arg type="a{sv}" name="results" direction="out"/></method>
<method name="UpdateChoices"><arg type="o" name="handle" direction="in"/><arg type="as" name="choices" direction="in"/></method></interface>
<interface name="org.freedesktop.impl.portal.Screenshot">
<method name="Screenshot"><arg type="o" name="handle" direction="in"/><arg type="s" name="app_id" direction="in"/><arg type="s" name="parent_window" direction="in"/><arg type="a{sv}" name="options" direction="in"/><arg type="u" name="response" direction="out"/><arg type="a{sv}" name="results" direction="out"/></method>
<method name="PickColor"><arg type="o" name="handle" direction="in"/><arg type="s" name="app_id" direction="in"/><arg type="s" name="parent_window" direction="in"/><arg type="a{sv}" name="options" direction="in"/><arg type="u" name="response" direction="out"/><arg type="a{sv}" name="results" direction="out"/></method>
<property name="version" type="u" access="read"/></interface>
<interface name="org.freedesktop.impl.portal.ScreenCast">
<method name="CreateSession"><arg type="o" name="handle" direction="in"/><arg type="o" name="session_handle" direction="in"/><arg type="s" name="app_id" direction="in"/><arg type="a{sv}" name="options" direction="in"/><arg type="u" name="response" direction="out"/><arg type="a{sv}" name="results" direction="out"/></method>
<method name="SelectSources"><arg type="o" name="handle" direction="in"/><arg type="o" name="session_handle" direction="in"/><arg type="s" name="app_id" direction="in"/><arg type="a{sv}" name="options" direction="in"/><arg type="u" name="response" direction="out"/><arg type="a{sv}" name="results" direction="out"/></method>
<method name="Start"><arg type="o" name="handle" direction="in"/><arg type="o" name="session_handle" direction="in"/><arg type="s" name="app_id" direction="in"/><arg type="s" name="parent_window" direction="in"/><arg type="a{sv}" name="options" direction="in"/><arg type="u" name="response" direction="out"/><arg type="a{sv}" name="results" direction="out"/></method>
<property name="AvailableSourceTypes" type="u" access="read"/><property name="AvailableCursorModes" type="u" access="read"/><property name="version" type="u" access="read"/></interface>
<interface name="org.freedesktop.impl.portal.Access">
<method name="AccessDialog"><arg type="o" name="handle" direction="in"/><arg type="s" name="app_id" direction="in"/><arg type="s" name="parent_window" direction="in"/><arg type="s" name="title" direction="in"/><arg type="s" name="subtitle" direction="in"/><arg type="s" name="body" direction="in"/><arg type="a{sv}" name="options" direction="in"/><arg type="u" name="response" direction="out"/><arg type="a{sv}" name="results" direction="out"/></method></interface>
<interface name="org.freedesktop.impl.portal.Account">
<method name="GetUserInformation"><arg type="o" name="handle" direction="in"/><arg type="s" name="app_id" direction="in"/><arg type="s" name="window" direction="in"/><arg type="a{sv}" name="options" direction="in"/><arg type="u" name="response" direction="out"/><arg type="a{sv}" name="results" direction="out"/></method></interface>
<interface name="org.freedesktop.impl.portal.Inhibit">
<method name="Inhibit"><arg type="o" name="handle" direction="in"/><arg type="s" name="app_id" direction="in"/><arg type="s" name="window" direction="in"/><arg type="u" name="flags" direction="in"/><arg type="a{sv}" name="options" direction="in"/></method>
<method name="CreateMonitor"><arg type="o" name="handle" direction="in"/><arg type="o" name="session_handle" direction="in"/><arg type="s" name="app_id" direction="in"/><arg type="s" name="window" direction="in"/><arg type="u" name="response" direction="out"/></method>
<method name="QueryEndResponse"><arg type="o" name="session_handle" direction="in"/></method>
<signal name="StateChanged"><arg type="o" name="session_handle"/><arg type="a{sv}" name="state"/></signal></interface>
<interface name="org.zoria.Portal"><method name="ChooseScreen"><arg type="s" name="output" direction="out"/></method></interface>)";
    }

    // a new look: what changed is told to every app listening
    void restyled(const apptheme::Theme& t) {
        const QVariantMap was = appearance(theme), now = appearance(t);
        theme = t;
        for (auto it = now.begin(); it != now.end(); ++it) {
            const QVariant& old = was.value(it.key());
            const bool same = it.key() == "accent-color"
                ? old.value<Rgb>().r == it->value<Rgb>().r && old.value<Rgb>().g == it->value<Rgb>().g && old.value<Rgb>().b == it->value<Rgb>().b
                : old == *it;
            if (same) continue;
            QDBusMessage sig = QDBusMessage::createSignal(Path, "org.freedesktop.impl.portal.Settings", "SettingChanged");
            sig << QString("org.freedesktop.appearance") << it.key() << QVariant::fromValue(QDBusVariant(*it));
            QDBusConnection::sessionBus().send(sig);
        }
    }

    bool handleMessage(const QDBusMessage& msg, const QDBusConnection& bus) override {
        const QString iface = msg.interface(), member = msg.member();
        const QVariantList a = msg.arguments();
        if (iface == "org.freedesktop.DBus.Properties") {
            if (a.value(0).toString() == Cast) { forward(msg, bus); return true; }      // what can be shared is the sharing backend's to say
            if (a.value(0).toString() == Shot) {                                          // 2: the system asks for your permission before a picture nobody points at
                if (member == "GetAll") { bus.send(msg.createReply(QVariant(QVariantMap{{"version", uint(2)}}))); return true; }
                if (member == "Get" && a.value(1).toString() == "version") { bus.send(msg.createReply(QVariant::fromValue(QDBusVariant(uint(2))))); return true; }
                return false;
            }
            if (member == "Get" && a.size() == 2 && a[1].toString() == "version") { bus.send(msg.createReply(QVariant::fromValue(QDBusVariant(uint(a[0].toString().endsWith("Settings") ? 2 : 4))))); return true; }
            if (member == "GetAll") { bus.send(msg.createReply(QVariant(QVariantMap{{"version", uint(a.value(0).toString().endsWith("Settings") ? 2 : 4)}}))); return true; }
            return false;
        }
        if (member == "ReadAll") {
            Namespaces all;
            if (wanted(a.value(0).toStringList(), "org.freedesktop.appearance")) all["org.freedesktop.appearance"] = appearance(theme);
            bus.send(msg.createReply(QVariant::fromValue(all)));
            return true;
        }
        if (member == "Read" && a.size() == 2) {
            const QVariantMap m = a[0].toString() == "org.freedesktop.appearance" ? appearance(theme) : QVariantMap();
            if (!m.contains(a[1].toString())) { bus.send(msg.createErrorReply("org.freedesktop.portal.Error.NotFound", "Requested setting not found")); return true; }
            bus.send(msg.createReply(QVariant::fromValue(QDBusVariant(m.value(a[1].toString())))));
            return true;
        }
        if ((member == "OpenFile" || member == "SaveFile" || member == "SaveFiles") && a.size() == 5) {
            const QVariantMap options = optionsOf(a[4]);
            ask(msg, bus, a[0].value<QDBusObjectPath>().path(), member, a[3].toString(), options);
            return true;
        }
        if (member == "ChooseApplication" && a.size() == 5) {
            askProgram(msg, bus, a[0].value<QDBusObjectPath>().path(), a[1].toString(), a[3].toStringList(), optionsOf(a[4]));
            return true;
        }
        if (member == "Screenshot" && a.size() == 4) { picture(msg, bus, a[0].value<QDBusObjectPath>().path(), a[1].toString(), optionsOf(a[3])); return true; }
        if (member == "Inhibit" && a.size() == 5) { inhibit(msg, bus, a); return true; }
        if (member == "CreateMonitor" && a.size() == 4) { monitor(msg, bus, a[1].value<QDBusObjectPath>().path()); return true; }
        if (member == "QueryEndResponse") { bus.send(msg.createReply()); return true; }
        if (member == "AccessDialog" && a.size() == 7) { consent(msg, bus, a); return true; }
        if (member == "GetUserInformation" && a.size() == 4) { identity(msg, bus, a); return true; }
        if (member == "PickColor") { forward(msg, bus); return true; }
        if (iface == Cast && a.size() >= 4) { cast(msg, bus, a[0].value<QDBusObjectPath>().path(), a[1].value<QDBusObjectPath>().path(), a[2].toString()); return true; }
        if (member == "ChooseScreen") { chooseScreen(msg); return true; }
        if (member == "UpdateChoices") { bus.send(msg.createReply()); return true; }      // a program was installed meanwhile: the window lists them all anyway
        return false;
    }

    // ---- a picture of the screen ---------------------------------------------------------------------------------------
    // Pointed at on the desktop (bin/zoria-helper labwc screenshot-for, services/ShotPick.qml). Whole and unasked only
    // when the app wants it so and the system has already asked for your permission.
    void picture(const QDBusMessage& msg, const QDBusConnection& bus, const QString& handle, const QString& from, const QVariantMap& options) {
        msg.setDelayedReply(true);
        const bool whole = !options.value("interactive").toBool() && options.value("permission_store_checked").toBool();
        QDir dir(qEnvironmentVariable("XDG_CACHE_HOME", QDir::homePath() + "/.cache") + "/zoria/portal-shots");
        dir.mkpath(".");
        QFile::setPermissions(dir.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        const QDateTime now = QDateTime::currentDateTime();
        for (const QFileInfo& f : dir.entryInfoList({"shot-*.png"}, QDir::Files))      // the app has long read or copied them
            if (f.lastModified().secsTo(now) > 24 * 3600) QFile::remove(f.filePath());
        const QString file = dir.filePath(QString("shot-%1-%2.png").arg(now.toString("yyyyMMdd-HHmmss-zzz"), handle.section('/', -1).left(40)));
        QString program = qEnvironmentVariable("ZORIA_PORTAL_SHOOTER");
        if (program.isEmpty()) program = QCoreApplication::applicationDirPath() + "/zoria-helper";
        // 0 taken, 1 you left without a choice (the answer is "cancelled"), anything else a failure
        started(msg, bus, handle, program, {"labwc", "screenshot-for", file, whole ? "full" : "pick", programName(from, handle)}, [=](int code, const QStringList&) {
            if (code != 0 || !QFile::exists(file)) return Answer{code == 1 ? 1u : 2u, {}};
            return Answer{0, {{"uri", QUrl::fromLocalFile(file).toString(QUrl::FullyEncoded)}}};
        });
    }

    // ---- may an app do this --------------------------------------------------------------------------------------------
    // What it is about is told by the picture the system names: its words are translated, that is not. The body is there
    // when the answer is kept ("can be changed at any time from the privacy settings"). 0 yes, 1 no, 2 not answered.
    void consent(const QDBusMessage& msg, const QDBusConnection& bus, const QVariantList& a) {
        const QString handle = a[0].value<QDBusObjectPath>().path(), from = a[1].toString(), body = a[5].toString();
        const QVariantMap options = optionsOf(a[6]);
        if (options.contains("choices")) { forward(msg, bus, {}, Gtk); return; }       // a question with settings of its own: none today, GTK shows them
        static const std::map<QString, QString> kinds{{"applets-screenshooter-symbolic", "pictures"}, {"camera-web-symbolic", "camera"},
                                                      {"find-location-symbolic", "location"}, {"preferences-desktop-wallpaper-symbolic", "wallpaper"}};
        const auto kind = kinds.find(options.value("icon").toString());
        msg.setDelayedReply(true);
        QStringList args{"--choose", "consent", "--title", a[3].toString(), "--subtitle", a[4].toString(), "--body", body, "--from-name", programName(from, handle)};
        if (kind != kinds.end()) args << "--about" << kind->second;
        if (!body.isEmpty()) args << "--lasting";
        started(msg, bus, handle, chooser(), args, [](int code, const QStringList& lines) {
            return Answer{code == 0 && lines.value(0) == "allow" ? 0u : code == 0 && lines.value(0) == "deny" ? 1u : 2u, {}};
        });
    }

    // ---- who you are ---------------------------------------------------------------------------------------------------
    void identity(const QDBusMessage& msg, const QDBusConnection& bus, const QVariantList& a) {
        const QString handle = a[0].value<QDBusObjectPath>().path(), from = a[1].toString();
        const passwd* me = getpwuid(getuid());
        const QString login = me ? QString::fromLocal8Bit(me->pw_name) : QString();
        QString name = me ? QString::fromLocal8Bit(me->pw_gecos).section(',', 0, 0).trimmed() : QString();
        if (name.isEmpty()) name = login;
        QFile look(state + "/zoria/app-theme.json");
        QString picture = look.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(look.readAll()).object().value("picture").toString() : QString();
        if (const QFileInfo f(picture); !f.isAbsolute() || !f.isFile() || !f.isReadable()) picture.clear();
        msg.setDelayedReply(true);
        QStringList args{"--choose", "consent", "--about", "identity", "--name", name, "--login", login, "--from-name", programName(from, handle)};
        if (!picture.isEmpty()) args << "--picture" << picture;
        if (const QString why = optionsOf(a[3]).value("reason").toString(); !why.isEmpty()) args << "--reason" << why;
        started(msg, bus, handle, chooser(), args, [=](int code, const QStringList& lines) {
            if (code != 0 || lines.value(0) != "allow") return Answer{code == 0 ? 1u : 2u, {}};
            QVariantMap who{{"id", login}, {"name", name}};
            if (!picture.isEmpty()) who["image"] = QUrl::fromLocalFile(picture).toString(QUrl::FullyEncoded);
            return Answer{0, who};
        });
    }

    // ---- keep awake -----------------------------------------------------------------------------------------------------
    // One hold per request, until it is closed or whoever asked is gone. Logging out and changing users (flags 1 and 2)
    // are not held off: here those are only ever your own doing.
    enum { Suspend = 4, Idle = 8 };
    struct Hold { QString who, why, service; uint flags = 0; Request* req = nullptr; QDBusUnixFileDescriptor lock; };
    std::map<QString, Hold> holds;                      // by the request's handle
    std::map<QString, Request*> monitors;               // the sessions told about the session's state
    std::map<QString, QString> askedBy;                 // and who asked for each
    QDBusServiceWatcher* leaving = nullptr;

    static QString awakeFile() { return qEnvironmentVariable("XDG_RUNTIME_DIR") + "/zoria-awake.json"; }
    // who wants the screen lit, for the shell (services/SleepLock.qml)
    void tellAwake() {
        QJsonArray list;
        for (const auto& [path, h] : holds) if (h.flags & Idle) list.append(QJsonObject{{"who", h.who}, {"why", h.why}});
        QSaveFile f(awakeFile());
        if (f.open(QIODevice::WriteOnly)) { f.write(QJsonDocument(list).toJson(QJsonDocument::Compact)); f.commit(); }
    }
    void letGo(const QString& path) {
        const auto it = holds.find(path);
        if (it == holds.end()) return;
        Request* req = it->second.req;
        holds.erase(it);                                // the last copy of the descriptor: logind's lock ends with it
        QDBusConnection::sessionBus().unregisterObject(path);
        QTimer::singleShot(0, qApp, [req] { delete req; });
        tellAwake();
    }
    void endMonitor(const QString& path) {
        const auto it = monitors.find(path);
        if (it == monitors.end()) return;
        Request* s = it->second;
        monitors.erase(it);
        askedBy.erase(path);
        QDBusConnection::sessionBus().unregisterObject(path);
        QTimer::singleShot(0, qApp, [s] { delete s; });
    }
    void watchFor(const QString& service) {
        if (!leaving) {
            leaving = new QDBusServiceWatcher(qApp);
            leaving->setConnection(QDBusConnection::sessionBus());
            leaving->setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
            QObject::connect(leaving, &QDBusServiceWatcher::serviceUnregistered, qApp, [this](const QString& gone) {
                QStringList paths;
                for (const auto& [path, h] : holds) if (h.service == gone) paths << path;
                for (const QString& p : paths) letGo(p);
                paths.clear();
                for (const auto& [path, who] : askedBy) if (who == gone) paths << path;      // a program that kept the screen lit and ended is not they
                for (const QString& p : paths) endMonitor(p);
            });
        }
        if (!leaving->watchedServices().contains(service)) leaving->addWatchedService(service);
    }
    void inhibit(const QDBusMessage& msg, const QDBusConnection& bus, const QVariantList& a) {
        const QString path = a[0].value<QDBusObjectPath>().path();
        letGo(path);
        auto* req = new Request;
        req->closed = [this, path] { letGo(path); };
        QDBusConnection(bus).registerVirtualObject(path, req, QDBusConnection::SingleNode);
        bus.send(msg.createReply());
        hold(path, programName(a[1].toString(), path), optionsOf(a[4]).value("reason").toString(), msg.service(), a[3].toUInt() & (Suspend | Idle), req);
    }
    void hold(const QString& path, const QString& by, const QString& reason, const QString& service, uint flags, Request* req) {
        Hold h;
        h.who = by.isEmpty() ? QStringLiteral("An app") : by;
        h.why = reason.simplified().left(120);
        h.service = service;
        h.flags = flags;
        h.req = req;
        watchFor(h.service);
        const QString who = h.who, why = h.why.isEmpty() ? QStringLiteral("asked to stay awake") : h.why;
        holds[path] = h;
        if (!flags) return;
        QDBusMessage m = QDBusMessage::createMethodCall("org.freedesktop.login1", "/org/freedesktop/login1", "org.freedesktop.login1.Manager", "Inhibit");
        m << QStringLiteral("idle") << who << why << QStringLiteral("block");
        auto* w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m));
        QObject::connect(w, &QDBusPendingCallWatcher::finished, w, [=, this] {
            const QDBusPendingReply<QDBusUnixFileDescriptor> r = *w;
            const auto it = holds.find(path);           // closed again meanwhile: the lock is let go with the reply
            if (r.isError()) fprintf(stderr, "zoria-portal: no lock for %s: %s\n", qPrintable(who), qPrintable(r.error().message()));
            else if (it != holds.end() && it->second.req == req) it->second.lock = r.value();
            w->deleteLater();
        });
        tellAwake();
    }
    // the older way: a number is given for it, and only the program that has it can let go
    ScreenSaver saver;
    uint cookies = 0;
    void answerScreenSaver() {
        for (const QString& d : qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(':'))
            if (d == "KDE" || d == "GNOME") return;     // theirs to answer
        saver.hold = [this](const QString& app, const QString& why, const QString& service) {
            if (!++cookies) ++cookies;
            QString who = app.simplified().section('/', -1).left(60);          // some give their path
            const QString known = programName(who, {});
            hold(QString("/ScreenSaver/%1").arg(cookies), known.isEmpty() ? who : known, why, service, Suspend | Idle, nullptr);
            return cookies;
        };
        saver.drop = [this](uint cookie, const QString& service) {
            const QString path = QString("/ScreenSaver/%1").arg(cookie);
            const auto it = holds.find(path);
            if (it != holds.end() && it->second.service == service) letGo(path);
        };
        QDBusConnection bus = QDBusConnection::sessionBus();
        for (const char* at : {"/ScreenSaver", "/org/freedesktop/ScreenSaver"}) bus.registerVirtualObject(at, &saver, QDBusConnection::SingleNode);
        bus.registerService("org.freedesktop.ScreenSaver");     // taken already: whoever has it goes on answering
    }
    // An app that wants to know when the session ends: it runs, and nothing here asks before it ends.
    void monitor(const QDBusMessage& msg, const QDBusConnection& bus, const QString& path) {
        endMonitor(path);
        auto* s = new Request;
        s->xml = R"(<interface name="org.freedesktop.impl.portal.Session"><method name="Close"/><signal name="Closed"/><property name="version" type="u" access="read"/></interface>)";
        s->closed = [this, path] { endMonitor(path); };
        QDBusConnection(bus).registerVirtualObject(path, s, QDBusConnection::SingleNode);
        monitors[path] = s;
        askedBy[path] = msg.service();
        watchFor(msg.service());
        bus.send(msg.createReply(QVariant(uint(0))));
        QDBusMessage sig = QDBusMessage::createSignal(Path, "org.freedesktop.impl.portal.Inhibit", "StateChanged");
        sig << QVariant::fromValue(QDBusObjectPath(path)) << QVariantMap{{"screensaver-active", false}, {"session-state", uint(1)}};
        bus.send(sig);
    }

    // ---- a screen shared -----------------------------------------------------------------------------------------------
    // The sharing itself is xdg-desktop-portal-wlr's: every call is handed on to it and its answers come back as they
    // are. In between because it does not say who asks: it runs "zoria-portal screen" to have a screen chosen
    // (scripts/session-common.sh writes that into its settings), which comes back here (ChooseScreen), and here it is known.
    struct Waiting { quint64 id; QString who, handle; };
    QList<Waiting> waiting;                 // the calls it has not answered, oldest first: it takes them one at a time
    QPointer<QProcess> asker;               // the window open for the first of them
    quint64 calls = 0;

    void forward(const QDBusMessage& msg, const QDBusConnection&, const std::function<void(const QDBusMessage&)>& after = {}, const char* to = Wlr) {
        msg.setDelayedReply(true);
        QDBusMessage m = QDBusMessage::createMethodCall(to, msg.path(), msg.interface(), msg.member());
        m.setArguments(msg.arguments());
        auto* w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m, INT_MAX));
        QObject::connect(w, &QDBusPendingCallWatcher::finished, w, [=] {
            const QDBusMessage r = w->reply();
            QDBusConnection::sessionBus().send(r.type() == QDBusMessage::ErrorMessage ? msg.createErrorReply(r.errorName(), r.errorMessage()) : msg.createReply(r.arguments()));
            if (after) after(r);
            w->deleteLater();
        });
    }
    static void close(const QString& path, const char* iface) {
        QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall(Wlr, path, iface, "Close"));
    }
    void cast(const QDBusMessage& msg, const QDBusConnection& bus, const QString& handle, const QString& session, const QString& from) {
        const quint64 id = ++calls;
        auto* req = new Request;            // the app gives up: the window goes, and the backend is told
        req->closed = [=] {
            if (!waiting.isEmpty() && waiting.first().id == id && asker) asker->terminate();
            close(handle, "org.freedesktop.impl.portal.Request");
        };
        QDBusConnection(bus).registerVirtualObject(handle, req, QDBusConnection::SingleNode);
        waiting.append({id, programName(from, handle), handle});
        const bool creates = msg.member() == "CreateSession";
        forward(msg, bus, [=](const QDBusMessage& r) {
            QDBusConnection::sessionBus().unregisterObject(handle);
            delete req;
            waiting.erase(std::remove_if(waiting.begin(), waiting.end(), [=](const Waiting& w) { return w.id == id; }), waiting.end());
            if (creates && r.type() == QDBusMessage::ReplyMessage && r.arguments().value(0).toUInt() == 0) opened(session);
        });
    }
    // the session, as the system sees it here: closed by the app it is closed there, ended there it is ended here
    void opened(const QString& path) {
        auto* s = new Request;
        s->xml = R"(<interface name="org.freedesktop.impl.portal.Session"><method name="Close"/><signal name="Closed"/><property name="version" type="u" access="read"/></interface>)";
        auto* ended = new QTimer(qApp);     // a timer's start() is a slot at hand for a signal without arguments
        ended->setSingleShot(true);
        ended->setInterval(0);
        QDBusConnection bus = QDBusConnection::sessionBus();
        auto forget = [=] {
            QDBusConnection::sessionBus().disconnect(Wlr, path, "org.freedesktop.impl.portal.Session", "Closed", ended, SLOT(start()));
            QDBusConnection::sessionBus().unregisterObject(path);
            ended->deleteLater();
            QTimer::singleShot(0, qApp, [s] { delete s; });
        };
        s->closed = [=] { close(path, "org.freedesktop.impl.portal.Session"); forget(); };
        QObject::connect(ended, &QTimer::timeout, qApp, [=] {
            QDBusConnection::sessionBus().send(QDBusMessage::createSignal(path, "org.freedesktop.impl.portal.Session", "Closed"));
            forget();
        });
        bus.registerVirtualObject(path, s, QDBusConnection::SingleNode);
        bus.connect(Wlr, path, "org.freedesktop.impl.portal.Session", "Closed", ended, SLOT(start()));
    }
    // "zoria-portal screen" asks: the window, for whoever the backend is serving now. "" when you refuse, or nobody asked
    void chooseScreen(const QDBusMessage& msg) {
        if (waiting.isEmpty() || asker) { QDBusConnection::sessionBus().send(msg.createReply(QString())); return; }
        msg.setDelayedReply(true);
        QStringList args{"--choose", "screen"};
        if (!waiting.first().who.isEmpty()) args << "--from-name" << waiting.first().who;
        auto* proc = new QProcess;
        asker = proc;
        proc->setProcessEnvironment(chooserEnv());
        proc->setStandardErrorFile(QProcess::nullDevice());
        auto answer = [=](const QString& output) { QDBusConnection::sessionBus().send(msg.createReply(output)); proc->deleteLater(); asker = nullptr; };
        QObject::connect(proc, &QProcess::finished, proc, [=](int code, QProcess::ExitStatus how) {
            answer(how == QProcess::NormalExit && code == 0 ? QString::fromUtf8(proc->readAllStandardOutput()).trimmed() : QString());
        });
        QObject::connect(proc, &QProcess::errorOccurred, proc, [=](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) answer({}); });
        proc->start(chooser(), args);
    }

    static QString chooser() {
        const QString program = qEnvironmentVariable("ZORIA_PORTAL_CHOOSER");
        return program.isEmpty() ? QCoreApplication::applicationDirPath() + "/zoria-files" : program;
    }

    // the environment INDEX opens in: the session's display and the profile's look and settings
    QProcessEnvironment chooserEnv() const {
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        if (!state.isEmpty()) env.insert("XDG_STATE_HOME", state);
        if (!config.isEmpty()) env.insert("XDG_CONFIG_HOME", config);
        // the folders under the profiles, as the shell's own apps have them: INDEX's icon theme is read from there
        // (without them it took the profile's kdeglobals, a different set of icons than INDEX opened from the dock)
        if (!env.contains("ZORIA_BASE_CONFIG_HOME")) env.insert("ZORIA_BASE_CONFIG_HOME", QDir::homePath() + "/.config");
        if (!env.contains("ZORIA_BASE_STATE_HOME")) env.insert("ZORIA_BASE_STATE_HOME", QDir::homePath() + "/.local/state");
        if (!env.contains("QT_QPA_PLATFORMTHEME") && QFile::exists(root + "/scripts/qt-theme.sh")) {
            QProcess q;
            q.start("sh", {root + "/scripts/qt-theme.sh"});
            if (q.waitForFinished(3000)) env.insert("QT_QPA_PLATFORMTHEME", QString::fromUtf8(q.readAllStandardOutput()).trimmed());
        }
        return env;
    }

    // INDEX asked: what it prints (one path a line) becomes the answer's URIs; closed, or nothing chosen, cancels
    void ask(const QDBusMessage& msg, const QDBusConnection& bus, const QString& handle, const QString& method, const QString& title,
             const QVariantMap& options) {
        msg.setDelayedReply(true);
        QString folder = options.contains("current_folder") ? bytesPath(options.value("current_folder")) : QString();
        QString name = options.value("current_name").toString();
        if (method == "SaveFile" && options.contains("current_file")) {      // an existing file: its folder and name
            const QFileInfo file(bytesPath(options.value("current_file")));
            if (folder.isEmpty()) folder = file.path();
            if (name.isEmpty()) name = file.fileName();
        }
        if (folder.isEmpty() || !QFileInfo(folder).isDir()) folder = QDir::homePath();
        QStringList filters = options.value("filters").toStringList();
        const QString current = options.value("current_filter").toString();
        int at = current.isEmpty() ? 0 : int(filters.indexOf(current));
        if (!current.isEmpty() && at < 0) { filters.prepend(current); at = 0; }
        const QStringList files = options.value("files").toStringList();

        QString kind = method == "SaveFile" ? "save" : method == "SaveFiles" ? "folder"
                     : options.value("directory").toBool() ? "folder" : picturesOnly(filters) ? "picture" : "file";
        QStringList args{folder, "--choose", kind};
        if (!title.isEmpty()) args << "--title" << title;
        if (kind == "save") args << "--name" << name;
        if (method == "OpenFile" && options.value("multiple").toBool()) args << "--multiple";
        if (kind != "folder") {
            for (const QString& f : filters) args << "--filter" << f;
            if (at > 0) args << "--filter-current" << QString::number(at);
        }
        index(msg, bus, handle, args, [=](const QStringList& lines) {
            QStringList paths;
            for (const QString& line : lines) paths << QFileInfo(line).absoluteFilePath();
            if (method == "SaveFiles") {                             // the folder chosen: each file's name under it
                const QString into = paths.first();
                paths.clear();
                for (const QString& f : files) paths << QDir(into).filePath(QFileInfo(f).fileName());
            }
            QStringList uris;
            for (const QString& p : paths) uris << QUrl::fromLocalFile(p).toString(QUrl::FullyEncoded);
            return QVariantMap{{"uris", uris}};
        });
    }

    // which program: the ones xdg-desktop-portal found first, any other on request; the answer is its id
    void askProgram(const QDBusMessage& msg, const QDBusConnection& bus, const QString& handle, const QString& from, const QStringList& choices,
                    const QVariantMap& options) {
        msg.setDelayedReply(true);
        const QString uri = options.value("uri").toString(), name = options.value("filename").toString();
        QString mime = options.value("content_type").toString();
        if (mime.isEmpty() && !uri.isEmpty() && !uri.startsWith("file:")) mime = "x-scheme-handler/" + QUrl(uri).scheme();
        QStringList args{"--choose", "program"};
        if (!mime.isEmpty()) args << "--mime" << mime;
        if (!name.isEmpty() || !uri.isEmpty()) args << "--for" << (name.isEmpty() ? uri : name);
        if (!from.isEmpty()) args << "--from" << from;
        if (const QString last = options.value("last_choice").toString(); !last.isEmpty()) args << "--usual" << last;
        for (const QString& c : choices) if (!c.startsWith('-')) args << c;
        index(msg, bus, handle, args, [=](const QStringList& lines) {
            if (lines.value(1) == "always" && !mime.isEmpty()) remember(mime, from, lines.first());
            return QVariantMap{{"choice", lines.first()}};
        });
    }

    // xdg-desktop-portal asks again although a program is the default one, until the same one was taken three times. Said
    // to be for good, that is written where it counts them; an app that asks to choose anew still gets the question.
    static void remember(const QString& mime, const QString& from, const QString& choice) {
        QDBusMessage m = QDBusMessage::createMethodCall("org.freedesktop.impl.portal.PermissionStore", "/org/freedesktop/impl/portal/PermissionStore",
                                                        "org.freedesktop.impl.portal.PermissionStore", "SetPermission");
        m << QString("desktop-used-apps") << true << mime << from << QStringList{choice, "3", "3"};
        QDBusConnection::sessionBus().call(m, QDBus::Block, 2000);
    }

    // INDEX run with ARGS: the lines it prints make the answer's results; closed, or nothing printed, cancels
    void index(const QDBusMessage& msg, const QDBusConnection& bus, const QString& handle, const QStringList& args,
               const std::function<QVariantMap(const QStringList&)>& results) {
        started(msg, bus, handle, chooser(), args, [=](int code, const QStringList& lines) {
            return code != 0 || lines.isEmpty() ? Answer{1, {}} : Answer{0, results(lines)};
        });
    }

    // a program run for one request: its exit code and the lines it prints make the answer; the request closed ends it
    struct Answer { uint response; QVariantMap results; };
    void started(const QDBusMessage& msg, const QDBusConnection& bus, const QString& handle, const QString& program, const QStringList& args,
                 const std::function<Answer(int, const QStringList&)>& answerOf) {
        auto* proc = new QProcess;
        proc->setProcessEnvironment(chooserEnv());
        proc->setProcessChannelMode(QProcess::SeparateChannels);
        proc->setStandardErrorFile(QProcess::nullDevice());
        auto* req = new Request;
        auto done = std::make_shared<bool>(false);
        auto finish = [=](uint response, const QVariantMap& answer) {
            if (*done) return;
            *done = true;
            QDBusConnection::sessionBus().unregisterObject(handle);
            QDBusMessage reply = msg.createReply();
            reply << response << answer;
            QDBusConnection::sessionBus().send(reply);
            proc->deleteLater();
            QTimer::singleShot(0, qApp, [req] { delete req; });       // it may be the one asking: Close runs inside it
        };
        req->closed = [=] { if (proc->state() != QProcess::NotRunning) proc->terminate(); finish(2, {}); };
        QDBusConnection(bus).registerVirtualObject(handle, req, QDBusConnection::SingleNode);
        QObject::connect(proc, &QProcess::finished, proc, [=](int code, QProcess::ExitStatus how) {
            QStringList lines;
            for (const QString& line : QString::fromUtf8(proc->readAllStandardOutput()).split('\n', Qt::SkipEmptyParts)) lines << line.trimmed();
            const Answer answer = how != QProcess::NormalExit ? Answer{1, {}} : answerOf(code, lines);
            finish(answer.response, answer.results);
        });
        QObject::connect(proc, &QProcess::errorOccurred, proc, [=](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) finish(2, {}); });
        proc->start(program, args);
    }
};

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    if (argc == 2 && QByteArray(argv[1]) == "screen") {          // the sharing backend's chooser: "Monitor: NAME", or nothing, and nothing is shared
        const QDBusReply<QString> r = QDBusConnection::sessionBus().call(QDBusMessage::createMethodCall(Name, Path, "org.zoria.Portal", "ChooseScreen"), QDBus::Block, INT_MAX);
        if (!r.isValid() || r.value().isEmpty()) return 1;
        printf("Monitor: %s\n", qPrintable(r.value()));
        return 0;
    }
    qDBusRegisterMetaType<Rgb>();
    qDBusRegisterMetaType<Namespaces>();
    Portal portal;
    portal.state = profileState();
    portal.config = profileConfig(portal.state);
    qputenv("XDG_STATE_HOME", portal.state.toUtf8());        // apptheme reads the profile's look from here
    portal.theme = apptheme::load();
    QDir dir(QCoreApplication::applicationDirPath());
    portal.root = dir.dirName() == "bin" && dir.cdUp() ? dir.path() : QStringLiteral("/usr/share/zoria");
    apptheme::watch(&app, [&](const apptheme::Theme& t) { portal.restyled(t); });

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.registerVirtualObject(Path, &portal, QDBusConnection::SingleNode)) {
        fprintf(stderr, "zoria-portal: no session bus\n");
        return 1;
    }
    if (!bus.registerService(Name)) {
        fprintf(stderr, "zoria-portal: %s is taken\n", Name);
        return 1;
    }
    portal.answerScreenSaver();
    portal.tellAwake();                                          // nobody yet, whatever an earlier one left
    return app.exec();
}
