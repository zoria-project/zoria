// STRATA — the day journal: what was in front and for how long, what played, what there is to do, your own words for the day.
//
//   strata [DAY]                   the window (the one there is, when there is one), on that day (YYYY-MM-DD) or today
//   strata --show | --hide | --toggle   as a desktop's button or shortcut does it; --hide never starts one
//   strata --day DAY               the same as strata DAY
//   strata --state                 the day it shows, as JSON ({} when it does not run)
//
// It keeps no record of its own: a desktop writes one (journal.hpp says where and how). Nothing leaves the computer.
#include "window.hpp"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusReply>
#include <QSocketNotifier>

#include <csignal>
#include <fcntl.h>
#include <unistd.h>

constexpr const char* AppName = "io.github.zoria_project.strata";

class Door : public QObject {                                         // what a second STRATA, or the desktop, may ask of the one that runs
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.zoria_project.strata")
public:
    explicit Door(ui::Window& w) : m_w(w) {}
public slots:
    Q_SCRIPTABLE void Show() { m_w.bring(); }
    Q_SCRIPTABLE void Hide() { m_w.close(); }
    Q_SCRIPTABLE void Toggle() { if (m_w.isMinimized()) m_w.bring(); else m_w.close(); }
    Q_SCRIPTABLE void ShowDay(const QString& k) { m_w.asDay->setChecked(true); m_w.page(0); m_w.j.show(k); m_w.bring(); }
    Q_SCRIPTABLE QString State() {
        return QString::fromUtf8(QJsonDocument(QJsonObject{{"day", m_w.j.shown}, {"today", m_w.j.today}, {"seconds", m_w.j.day.active()}, {"plays", int(m_w.j.day.music.size())}, {"open", int(m_w.j.duties(m_w.j.shown).size())},
                                                           {"events", int(m_w.j.eventsOn(m_w.j.shown).size())}, {"songs", m_w.songs}, {"keeping", m_w.keeping}, {"entries", m_w.j.entryDir}}).toJson(QJsonDocument::Compact));
    }
private:
    ui::Window& m_w;
};

int main(int argc, char** argv) {
    QStringList args;
    for (int i = 1; i < argc; ++i) args << QString::fromLocal8Bit(argv[i]);
    if (args.contains("--help") || args.contains("-h")) {             // before anything that needs a screen
        puts("strata [DAY]           the window, on that day (YYYY-MM-DD) or today\nstrata --show|--hide|--toggle\nstrata --state         the day it shows, as JSON");
        return 0;
    }
    const bool hide = args.removeAll("--hide") > 0, toggle = args.removeAll("--toggle") > 0, state = args.removeAll("--state") > 0;
    args.removeAll("--show"), args.removeAll("--day");
    const QString day = args.value(0);
    if (args.size() > 1 || (!day.isEmpty() && !strata::isDay(day))) { fprintf(stderr, "strata: one day, please, as 2026-12-22 (strata --help)\n"); return 2; }

    QDBusConnection bus = QDBusConnection::sessionBus();
    auto askTheFirst = [&] {                                          // -1: it was just ending
        QDBusInterface first(AppName, "/", AppName, bus);
        if (state) { const QDBusReply<QString> r = first.call("State"); if (!r.isValid()) return -1; puts(qPrintable(r.value())); return 0; }
        const QDBusMessage m = hide ? first.call("Hide") : toggle ? first.call("Toggle") : day.isEmpty() ? first.call("Show") : first.call("ShowDay", day);
        return m.type() == QDBusMessage::ErrorMessage ? -1 : 0;
    };
    if (bus.isConnected() && bus.interface()->isServiceRegistered(AppName)) {
        if (const int r = askTheFirst(); r >= 0) return r;
        for (int i = 0; i < 60 && bus.interface()->isServiceRegistered(AppName); ++i) usleep(50000);
        if (bus.interface()->isServiceRegistered(AppName)) return 1;
    }
    if (state) { puts("{}"); return 0; }
    if (hide) return 0;

    QApplication app(argc, argv);
    app.setApplicationName("STRATA");
#ifdef STRATA_ZORIA
    const QString id = "zoria-strata";
#else
    const QString id = "strata";
#endif
    app.setDesktopFileName(id);
    app.setWindowIcon(QIcon::fromTheme(id));
    app.setQuitOnLastWindowClosed(false);
    strata::Journal journal;
    ui::Window window(journal);
    Door door(window);
    bus.registerObject("/", &door, QDBusConnection::ExportScriptableSlots);
    if (bus.isConnected() && !bus.registerService(AppName)) return askTheFirst() ? 1 : 0;
    static int bell[2];                                               // asked to end: what was just written is kept first
    if (pipe2(bell, O_CLOEXEC | O_NONBLOCK) == 0) {
        for (int s : {SIGTERM, SIGINT, SIGHUP}) signal(s, [](int) { [[maybe_unused]] const auto n = write(bell[1], "", 1); });
        QObject::connect(new QSocketNotifier(bell[0], QSocketNotifier::Read, &app), &QSocketNotifier::activated, &app, [&app] { app.quit(); });
    }
    if (!day.isEmpty()) journal.show(day);
    window.show();
    return app.exec();
}
