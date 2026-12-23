// SYSADMIN — the whole machine in one window: what runs and what it costs, the services, disks, containers, the network,
// packages and heat, with every command shown as it is given.
//
//   sysadmin [VIEW]                the window (the one there is, when there is one), on that view: tasks, service, logs…
//   sysadmin --show | --hide | --toggle   as a desktop's button or shortcut does it; --hide never starts one
//   sysadmin --state               what it shows, as JSON ({} when it does not run)
//   sysadmin --views               the views' names
//   sysadmin --quit                ends it, with what runs in its terminals
//
// Closed, it stays out of sight: a command in the LOG goes on, and the last hour is still counted, once a minute.
#include "window.hpp"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusReply>

#include <csignal>
#ifdef SYSADMIN_ICON
#include "icon.gen.hpp"
#endif

constexpr const char* AppName = "io.github.zoria_project.sysadmin";

class Door : public QObject {                                       // what a second SYSADMIN, or the desktop, may ask of the one that runs
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.zoria_project.sysadmin")
public:
    explicit Door(ui::Window& w) : m_w(w) {}
public slots:
    Q_SCRIPTABLE void Show() { m_w.bring(); }
    Q_SCRIPTABLE void Hide() { m_w.close(); }
    Q_SCRIPTABLE void Toggle() { if (m_w.isVisible() && qApp->activeWindow()) m_w.close(); else m_w.bring(); }       // under other windows it comes up, it is not put away
    Q_SCRIPTABLE void ShowView(const QString& v) { m_w.goTo(v); m_w.bring(); }
    Q_SCRIPTABLE void Run(const QString& cmd) { if (!cmd.trimmed().isEmpty()) m_w.runInShell(cmd); }
    Q_SCRIPTABLE void Quit() { QTimer::singleShot(0, qApp, &QCoreApplication::quit); }
    Q_SCRIPTABLE QString State() { return QString::fromUtf8(QJsonDocument(m_w.stateNow()).toJson(QJsonDocument::Compact)); }
private:
    ui::Window& m_w;
};

#ifndef SYSADMIN_DRIVE
int main(int argc, char** argv) {
    QStringList args;
    for (int i = 1; i < argc; ++i) args << QString::fromLocal8Bit(argv[i]);
    if (args.contains("--help") || args.contains("-h")) {           // before anything that needs a screen
        puts("sysadmin [VIEW]        the window, on that view (sysadmin --views names them)\nsysadmin --show|--hide|--toggle|--quit\nsysadmin --run COMMAND the window, with the command typed into your SHELL\nsysadmin --state       what it shows, as JSON");
        return 0;
    }
    QString run;
    if (const int at = args.indexOf("--run"); at >= 0) {
        run = args.value(at + 1);
        if (run.trimmed().isEmpty() || run.contains('\n') || args.size() != 2) { fputs("sysadmin: --run takes one command, on one line\n", stderr); return 2; }
        args.clear();
    }
    cats::Ctx names;
    names.sleepLocked = [] { return false; };
    QStringList known;
    for (const cats::Cat& c : cats::Tables(names).all()) { known << c.key; for (const cats::View& v : c.views) if (!known.contains(v.key)) known << v.key; }
    if (args.contains("--views")) { puts(qPrintable(known.join('\n'))); return 0; }
    const bool hide = args.removeAll("--hide") > 0, toggle = args.removeAll("--toggle") > 0, state = args.removeAll("--state") > 0, quit = args.removeAll("--quit") > 0;
    args.removeAll("--show");
    const QString view = args.value(0);
    if (args.size() > 1 || (!view.isEmpty() && !known.contains(view))) { fprintf(stderr, "sysadmin: there is no view \"%s\" (sysadmin --views)\n", qPrintable(view)); return 2; }

    QDBusConnection bus = QDBusConnection::sessionBus();
    auto askTheFirst = [&] {                                        // -1: it was just ending
        QDBusInterface first(AppName, "/", AppName, bus);
        if (state) { const QDBusReply<QString> r = first.call("State"); if (!r.isValid()) return -1; puts(qPrintable(r.value())); return 0; }
        const QDBusMessage m = quit ? first.call("Quit") : hide ? first.call("Hide") : toggle ? first.call("Toggle") : !run.isEmpty() ? first.call("Run", run) : view.isEmpty() ? first.call("Show") : first.call("ShowView", view);
        return m.type() == QDBusMessage::ErrorMessage ? -1 : 0;
    };
    if (bus.isConnected() && bus.interface()->isServiceRegistered(AppName)) {
        if (const int r = askTheFirst(); r >= 0) return r;
        for (int i = 0; i < 60 && bus.interface()->isServiceRegistered(AppName); ++i) usleep(50000);
        if (bus.interface()->isServiceRegistered(AppName)) return 1;
    }
    if (state) { puts("{}"); return 0; }
    if (hide || quit) return 0;

    QApplication app(argc, argv);
    app.setApplicationName("SYSADMIN");
#ifdef SYSADMIN_ZORIA
    const QString id = "zoria-sysadmin";
#else
    const QString id = "sysadmin";
#endif
    app.setDesktopFileName(id);
#ifdef SYSADMIN_ICON
    { QPixmap p; p.loadFromData(reinterpret_cast<const uchar*>(SYSADMIN_ICON_SVG), sizeof SYSADMIN_ICON_SVG - 1, "svg"); app.setWindowIcon(QIcon::fromTheme(id, QIcon(p))); }
#endif
    app.setQuitOnLastWindowClosed(false);
    ui::Window window;
    Door door(window);
    bus.registerObject("/", &door, QDBusConnection::ExportScriptableSlots);
    if (bus.isConnected() && !bus.registerService(AppName)) return askTheFirst() ? 1 : 0;
    static int bell[2];                                             // asked to end: the terminals are closed first
    if (pipe2(bell, O_CLOEXEC | O_NONBLOCK) == 0) {
        for (int s : {SIGTERM, SIGINT, SIGHUP}) signal(s, [](int) { [[maybe_unused]] const auto n = write(bell[1], "", 1); });
        QObject::connect(new QSocketNotifier(bell[0], QSocketNotifier::Read, &app), &QSocketNotifier::activated, &app, [&app] { app.quit(); });
    }
    if (!view.isEmpty()) window.goTo(view);
    window.show();
    if (!run.isEmpty()) window.runInShell(run);
    return app.exec();
}
#endif
#include "sysadmin.moc"
