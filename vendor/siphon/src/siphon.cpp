// SIPHON — fetches what a link points at: recordings, whole or a part of them, files and torrents.
//
//   siphon [LINK]                  the window (the one there is, when there is one), the link filled in and not fetched yet
//   siphon --show | --hide | --toggle   as a desktop's button or shortcut does it; --hide never starts one
//   siphon --add LINK              fetched at once, without a window
//   siphon --do                    one JSON object on stdin: {"do": "add", "url", "mode", "from", "to"} | {"do": "cancel" | "retry" | "forget", "id"}
//                                  | {"do": "clear" | "state"} | {"do": "set", "dir", "parallel"}
//                                  | {"do": "report", "key", "title", "url", "pct", "size", "status", "file"}: another program's download. The answer is JSON
//   siphon --state                 the queue, as JSON ({} when it does not run)
//
// While it runs the queue is also in $XDG_RUNTIME_DIR/siphon.json, written anew as it changes, for a desktop to show.
#include "window.hpp"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusReply>
#include <QSocketNotifier>

#include <fcntl.h>

constexpr const char* AppName = "io.github.zoria_project.siphon";

class Door : public QObject {                                         // what a second SIPHON, or the desktop, may ask of the one that runs
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.zoria_project.siphon")
public:
    explicit Door(ui::Window& w) : m_w(w) {}
public slots:
    Q_SCRIPTABLE void Show() { m_w.bring(); }
    Q_SCRIPTABLE void Hide() { m_w.close(); }
    Q_SCRIPTABLE void Toggle() { if (m_w.isVisible() && !m_w.isMinimized()) m_w.close(); else m_w.bring(); }
    Q_SCRIPTABLE void Prepare(const QString& url) { m_w.bring(); m_w.prepare(url); }
    Q_SCRIPTABLE QString Do(const QString& json) {
        QJsonObject o = m_w.c.ask(QJsonDocument::fromJson(json.toUtf8()).object());
        if (o.contains("jobs")) o["open"] = m_w.isVisible();
        return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
    }
private:
    ui::Window& m_w;
};

static QString stateFile() { const QString d = qEnvironmentVariable("XDG_RUNTIME_DIR"); return d.isEmpty() ? QString() : d + "/siphon.json"; }

int main(int argc, char** argv) {
    QStringList args;
    for (int i = 1; i < argc; ++i) args << QString::fromLocal8Bit(argv[i]);
    if (args.contains("--help") || args.contains("-h")) {              // before anything that needs a screen
        puts("siphon [LINK]          the window, with the link filled in\nsiphon --show|--hide|--toggle\nsiphon --add LINK      fetched at once, without a window\n"
             "siphon --do            a JSON object on stdin (see src/siphon.cpp)\nsiphon --state         the queue, as JSON");
        return 0;
    }
    const bool quiet = args.removeAll("--background") > 0;             // started by an order (below): no window of its own accord
    const bool hide = args.removeAll("--hide") > 0, toggle = args.removeAll("--toggle") > 0, state = args.removeAll("--state") > 0, ask = args.removeAll("--do") > 0, fetch = args.removeAll("--add") > 0;
    args.removeAll("--show");
    for (const QString& a : args) if (a.startsWith("-")) { fprintf(stderr, "siphon: what is %s? (siphon --help)\n", qPrintable(a)); return 2; }
    const QString link = args.value(0);
    if (args.size() > 1 || (fetch && link.isEmpty()) || (!link.isEmpty() && !rules::link(link))) { fputs("siphon: one link, please: https://…\n", stderr); return 2; }
    QJsonObject order;
    if (fetch) order = {{"do", "add"}, {"url", link}};
    if (state) order = {{"do", "state"}};
    if (ask) {
        QFile in;
        if (in.open(stdin, QIODevice::ReadOnly)) order = QJsonDocument::fromJson(in.readAll()).object();
        if (order.isEmpty()) { fputs("siphon --do: no JSON object on stdin\n", stderr); return 2; }
    }
    auto show = [](const QJsonObject& o) { puts(QJsonDocument(o).toJson(QJsonDocument::Compact).constData()); fflush(stdout); };
    const QString text = QString::fromUtf8(QJsonDocument(order).toJson(QJsonDocument::Compact));

    QDBusConnection bus = QDBusConnection::sessionBus();
    auto askTheFirst = [&] {
        QDBusInterface first(AppName, "/", AppName, bus);
        if (!order.isEmpty()) {
            const QDBusReply<QString> r = first.call("Do", text);
            if (!r.isValid()) return -1;
            const QJsonObject o = QJsonDocument::fromJson(r.value().toUtf8()).object();
            show(o);
            return o.contains("error") || (o.contains("id") && !o["id"].toInt()) ? 1 : 0;
        }
        const QDBusMessage m = hide ? first.call("Hide") : toggle ? first.call("Toggle") : link.isEmpty() ? first.call("Show") : first.call("Prepare", link);
        return m.type() == QDBusMessage::ErrorMessage ? -1 : 0;
    };
    if (bus.isConnected() && bus.interface()->isServiceRegistered(AppName)) {
        if (const int r = askTheFirst(); r >= 0) return r;
        for (int i = 0; i < 60 && bus.interface()->isServiceRegistered(AppName); ++i) usleep(50000);
        if (bus.interface()->isServiceRegistered(AppName)) return 1;  // it is there and does not answer; else it was just ending
    }
    // none runs: there is nothing to hide, tell of or stop; settings are kept for the next one
    const QString what = order.value("do").toString();
    if (hide) return 0;
    if (what == "set") { siphon::Settings s; s.load(); s.take(order); show({}); return s.save() ? 0 : 1; }
    if (!order.isEmpty()) {                                           // one is started by itself, so that this one can answer and end
        if (what != "add" && what != "report") { puts("{}"); return 0; }
        if (!bus.isConnected()) { fputs("siphon: no session bus, so nothing can be handed over\n", stderr); return 1; }
        QProcess one;                                                 // it keeps nothing of this one's: who waits for this output is not held up
        one.setProgram(QFile::symLinkTarget("/proc/self/exe"));
        one.setArguments({"--background"});
        one.setStandardInputFile(QProcess::nullDevice());
        one.setStandardOutputFile(QProcess::nullDevice());
        one.setStandardErrorFile(QProcess::nullDevice());
        if (!one.startDetached()) return 1;
        for (int i = 0; i < 200 && !bus.interface()->isServiceRegistered(AppName); ++i) usleep(50000);
        return askTheFirst() ? 1 : 0;
    }

    QApplication app(argc, argv);
    app.setApplicationName("SIPHON");
#ifdef SIPHON_ZORIA
    app.setDesktopFileName("zoria-siphon");
    app.setWindowIcon(QIcon::fromTheme("zoria-siphon"));
#else
    app.setDesktopFileName("siphon");
    app.setWindowIcon(QIcon::fromTheme("siphon"));
#endif
    app.setQuitOnLastWindowClosed(false);
    int code;
    {
        siphon::Core core;
        ui::Window window(core);
        // closed, it goes on while something is fetched or there is a list to come back to
        QTimer waits;                                                 // the order it was started for is on its way
        waits.setSingleShot(true);
        QObject::connect(&waits, &QTimer::timeout, &app, [&] { window.gone(); });
        if (quiet) waits.start(10000);
        window.gone = [&] { if (!waits.isActive() && !window.isVisible() && core.jobs.empty()) app.quit(); };
        Door door(window);
        bus.registerObject("/", &door, QDBusConnection::ExportScriptableSlots);
        if (bus.isConnected() && !bus.registerService(AppName)) return askTheFirst() ? 1 : 0;
        auto shown = core.changed;
        core.changed = [&, shown] {
            shown();
            if (const QString f = stateFile(); !f.isEmpty()) if (QSaveFile s(f); s.open(QIODevice::WriteOnly)) { QJsonObject o = core.json(); o["pid"] = qint64(getpid()); s.write(QJsonDocument(o).toJson(QJsonDocument::Compact)); s.commit(); }
            window.gone();
        };
        core.ended = [&](const siphon::Job& j) {
            if (!j.key.isEmpty()) return;                             // who fetched it tells of it
            const bool ok = j.status == "done";
            QProcess::startDetached("notify-send", {"-a", "SIPHON", "-i", ok ? "folder-download" : "dialog-error", "-u", ok ? "normal" : "critical", "--",
                                                    (ok ? "Downloaded: " : "Not downloaded: ") + j.title, (ok ? (j.file.isEmpty() ? core.set.folder() : j.file) : rules::why(j.lines)).toHtmlEscaped()});
        };
        static int bell[2];                                           // asked to end (a logout, kill): what it started ends too
        if (pipe2(bell, O_CLOEXEC | O_NONBLOCK) == 0) {
            for (int s : {SIGTERM, SIGINT, SIGHUP}) signal(s, [](int) { [[maybe_unused]] const auto n = write(bell[1], "", 1); });
            QObject::connect(new QSocketNotifier(bell[0], QSocketNotifier::Read, &app), &QSocketNotifier::activated, &app, [&app] { app.quit(); });
        }
        if (!quiet) {
            window.show();
            if (!link.isEmpty()) window.prepare(link);
        }
        core.changed();
        code = app.exec();
        core.changed = [] {};
    }
    if (const QString f = stateFile(); !f.isEmpty()) QFile::remove(f);
    return code;
}
