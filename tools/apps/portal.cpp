// portal.cpp — xdg-desktop-portal-zoria: ZORIA answering the system's own dialogs and questions (ROADMAP 204).
//
//   zoria-portal          the backend, on the session bus as org.freedesktop.impl.portal.desktop.zoria
//
// xdg-desktop-portal asks it what /usr/share/xdg-desktop-portal/portals/zoria.portal lists, where a desktop's
// portals.conf names it (scripts/session-common.sh, zoria_portals):
//   Settings      org.freedesktop.appearance: color-scheme (the preset dark or light), accent-color (its accent) and
//                 contrast. GTK 4, libadwaita, Qt 6.5+, Firefox and Chromium follow them; a new preset reaches them
//                 at once (SettingChanged), from the look the shell writes for its own apps (apptheme.hpp).
//   FileChooser   opening: INDEX's chooser (zoria-files --choose file|picture|folder). Saving, and what INDEX cannot
//                 choose yet, is handed to GTK's portal, the desktop's default one.
//
// Which look: the profile's, as the session publishes it (ZORIA_PROFILE_STATE / ZORIA_PROFILE_CONFIG); without them
// (a session started before this backend) the look the shell wrote last, among the profiles. ZORIA_PORTAL_CHOOSER
// names another chooser program (the tests: INDEX choosing by itself, offscreen).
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
#include <QDateTime>
#include <QDirIterator>
#include <QProcess>
#include <QUrl>

#include <algorithm>
#include <cstdio>
#include <map>
#include <memory>

static const char* const Name = "org.freedesktop.impl.portal.desktop.zoria";
static const char* const Path = "/org/freedesktop/portal/desktop";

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
// filters a(sa(us)): true when every pattern is a picture (a mime type image/…, or a picture's extension)
static bool picturesOnly(const QVariant& v) {
    if (v.userType() != qMetaTypeId<QDBusArgument>()) return false;
    static const QStringList exts{".png", ".jpg", ".jpeg", ".webp", ".gif", ".bmp", ".svg", ".avif", ".jxl", ".ico", ".tif", ".tiff"};
    const QDBusArgument arg = v.value<QDBusArgument>();
    bool any = false, all = true;
    arg.beginArray();
    while (!arg.atEnd()) {
        QString label;
        arg.beginStructure();
        arg >> label;
        arg.beginArray();
        while (!arg.atEnd()) {
            uint kind = 0;
            QString pattern;
            arg.beginStructure();
            arg >> kind >> pattern;
            arg.endStructure();
            pattern = pattern.toLower();
            any = true;
            if (kind == 1 ? !pattern.startsWith("image/") : std::none_of(exts.begin(), exts.end(), [&](const QString& e) { return pattern.endsWith(e); }))
                all = false;
        }
        arg.endArray();
        arg.endStructure();
    }
    arg.endArray();
    return any && all;
}

class Portal;

// One dialog: its Request object at the handle, closed by xdg-desktop-portal when the app gives up.
class Request : public QDBusVirtualObject {
public:
    std::function<void()> closed;
    QString introspect(const QString&) const override { return R"(<interface name="org.freedesktop.impl.portal.Request"><method name="Close"/></interface>)"; }
    bool handleMessage(const QDBusMessage& msg, const QDBusConnection& bus) override {
        if (msg.member() != "Close") return false;
        bus.send(msg.createReply());
        if (closed) closed();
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
<property name="version" type="u" access="read"/></interface>)";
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
            if (member == "OpenFile") open(msg, bus, a[0].value<QDBusObjectPath>().path(), a[3].toString(), options);
            else handOn(msg, bus);
            return true;
        }
        return false;
    }

    // the environment INDEX opens in: the session's display and the profile's look and settings
    QProcessEnvironment chooserEnv() const {
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        if (!state.isEmpty()) env.insert("XDG_STATE_HOME", state);
        if (!config.isEmpty()) env.insert("XDG_CONFIG_HOME", config);
        if (!env.contains("QT_QPA_PLATFORMTHEME") && QFile::exists(root + "/scripts/qt-theme.sh")) {
            QProcess q;
            q.start("sh", {root + "/scripts/qt-theme.sh"});
            if (q.waitForFinished(3000)) env.insert("QT_QPA_PLATFORMTHEME", QString::fromUtf8(q.readAllStandardOutput()).trimmed());
        }
        return env;
    }

    void open(const QDBusMessage& msg, const QDBusConnection& bus, const QString& handle, const QString& title, const QVariantMap& options) {
        msg.setDelayedReply(true);
        QString folder = options.contains("current_folder") ? bytesPath(options.value("current_folder")) : QString();
        if (folder.isEmpty() || !QFileInfo(folder).isDir()) folder = QDir::homePath();
        const QString kind = options.value("directory").toBool() ? "folder" : picturesOnly(options.value("filters")) ? "picture" : "file";
        QString program = qEnvironmentVariable("ZORIA_PORTAL_CHOOSER");
        if (program.isEmpty()) program = QCoreApplication::applicationDirPath() + "/zoria-files";
        QStringList args{folder, "--choose", kind};
        if (!title.isEmpty()) args << "--title" << title;

        auto* proc = new QProcess;
        proc->setProcessEnvironment(chooserEnv());
        proc->setProcessChannelMode(QProcess::SeparateChannels);
        proc->setStandardErrorFile(QProcess::nullDevice());
        auto* req = new Request;
        auto done = std::make_shared<bool>(false);
        auto finish = [=](uint response, const QVariantMap& results) {
            if (*done) return;
            *done = true;
            QDBusConnection::sessionBus().unregisterObject(handle);
            QDBusMessage reply = msg.createReply();
            reply << response << results;
            QDBusConnection::sessionBus().send(reply);
            proc->deleteLater();
            delete req;
        };
        req->closed = [=] { if (proc->state() != QProcess::NotRunning) proc->terminate(); finish(2, {}); };
        QDBusConnection(bus).registerVirtualObject(handle, req, QDBusConnection::SingleNode);
        QObject::connect(proc, &QProcess::finished, proc, [=](int code, QProcess::ExitStatus how) {
            QStringList uris;
            for (const QString& line : QString::fromUtf8(proc->readAllStandardOutput()).split('\n', Qt::SkipEmptyParts))
                uris << QUrl::fromLocalFile(QFileInfo(line.trimmed()).absoluteFilePath()).toString(QUrl::FullyEncoded);
            if (how != QProcess::NormalExit || code != 0 || uris.isEmpty()) finish(1, {});
            else finish(0, {{"uris", uris}});
        });
        QObject::connect(proc, &QProcess::errorOccurred, proc, [=](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) finish(2, {}); });
        proc->start(program, args);
    }

    // saving: GTK's portal answers until INDEX can save; the dialog is handed on whole, its Close as well
    void handOn(const QDBusMessage& msg, const QDBusConnection& bus) {
        msg.setDelayedReply(true);
        QDBusMessage call = QDBusMessage::createMethodCall("org.freedesktop.impl.portal.desktop.gtk", Path, msg.interface(), msg.member());
        call.setArguments(msg.arguments());
        const QString handle = msg.arguments().value(0).value<QDBusObjectPath>().path();
        auto* req = new Request;
        req->closed = [handle] {
            QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall("org.freedesktop.impl.portal.desktop.gtk", handle, "org.freedesktop.impl.portal.Request", "Close"));
        };
        QDBusConnection(bus).registerVirtualObject(handle, req, QDBusConnection::SingleNode);
        auto* watch = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call, 6 * 3600 * 1000));
        QObject::connect(watch, &QDBusPendingCallWatcher::finished, watch, [=] {
            QDBusConnection::sessionBus().unregisterObject(handle);
            delete req;
            const QDBusMessage got = watch->reply();
            QDBusMessage reply = got.type() == QDBusMessage::ReplyMessage ? msg.createReply(got.arguments()) : msg.createReply(QVariantList{uint(2), QVariantMap()});
            QDBusConnection::sessionBus().send(reply);
            watch->deleteLater();
        });
    }
};

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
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
    return app.exec();
}
