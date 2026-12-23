// SCRIM — Scenes, Curated Records & Images in Motion: what stands behind everything.
//
//   scrim [--show | --hide | --toggle]   the window (the one there is, when there is one); put away
//   scrim --put PATH          a picture, or a scene's folder, behind everything
//   scrim --next [--due]      another one, from what was kept (--due: only when its time has come)
//   scrim --draw [--pipe]     the desktop itself (draw.hpp)
//   scrim --shot SCENE OUT.png [SECONDS [WIDTH HEIGHT]]    one moment of a scene, with no window
//   scrim --check SCENE       whether a scene can be drawn, and what is wrong when it cannot
#include "draw.hpp"
#include "window.hpp"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>

constexpr const char* AppName = "io.github.zoria_project.scrim";

class Door : public QObject {                                         // what a second SCRIM asks of the one that runs
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.zoria_project.scrim")
public:
    explicit Door(ui::Window& w) : m_w(w) {}
public slots:
    Q_SCRIPTABLE void Show() { m_w.bring(); }
    Q_SCRIPTABLE void Hide() { m_w.close(); }
    Q_SCRIPTABLE void Toggle() { if (m_w.isActiveWindow()) m_w.close(); else m_w.bring(); }
private:
    ui::Window& m_w;
};

static int shot(const QStringList& a, bool save) {
    const scene::Scene s = scene::load(a.value(0));
    scene::Studio st(QSize(std::clamp(a.value(3, "1920").toInt(), 16, 7680), std::clamp(a.value(4, "1080").toInt(), 16, 4320)));
    if (!st.take(s)) { fprintf(stderr, "scrim: %s: %s\n", qPrintable(a.value(0)), qPrintable(st.trouble.isEmpty() ? st.painter.trouble : st.trouble)); return 1; }
    if (!save) { printf("%s: good\n", qPrintable(s.name)); return 0; }
    return st.at(a.value(2, "3").toDouble()).save(a.value(1)) ? 0 : 1;
}

int main(int argc, char** argv) {
    QStringList args;
    for (int i = 1; i < argc; ++i) args << QString::fromLocal8Bit(argv[i]);
    if (args.contains("--help") || args.contains("-h")) {
        puts("scrim [--show | --hide | --toggle]   the window\nscrim --put PATH          a picture, or a scene's folder, behind everything\nscrim --next [--due]      another one, from what was kept\n"
             "scrim --draw [--pipe]     draws it on the desktop\nscrim --shot SCENE OUT.png [SECONDS [WIDTH HEIGHT]]\nscrim --check SCENE");
        return 0;
    }
    const QString word = args.value(0);
    if (word == "--draw") return draw::run(argc, argv, args.contains("--pipe"));
    if (word == "--put" || word == "--next" || word == "--shot" || word == "--check") {
        const bool had = qEnvironmentVariableIsSet("QT_QPA_PLATFORM");
        const QByteArray was = qgetenv("QT_QPA_PLATFORM");
        qputenv("QT_QPA_PLATFORM", "offscreen");                      // no screen is needed for these
        QGuiApplication app(argc, argv);
        if (had) qputenv("QT_QPA_PLATFORM", was); else qunsetenv("QT_QPA_PLATFORM");      // the one that draws does need it
        app.setApplicationName("scrim");
        library::drawer = QCoreApplication::applicationFilePath();
        QString why;
        if (word == "--shot" || word == "--check") { if (args.size() < (word == "--shot" ? 3 : 2)) return 2; return word == "--shot" ? shot(args.mid(1), true) : shot({args[1]}, false); }
        if (word == "--next") {
            if (args.contains("--due") && !place::Settings::load().due(QDateTime::currentSecsSinceEpoch())) return 0;
            if (library::next(&why)) return 0;
        } else {
            const QString p = QFileInfo(args.value(1)).absoluteFilePath();
            if (args.size() == 2 && library::put(p, false, &why)) return 0;
            if (args.size() != 2) why = "--put wants one path";
        }
        fprintf(stderr, "scrim: %s\n", qPrintable(why));
        return 1;
    }
    const bool hide = word == "--hide";
    if (args.size() > 1 || (args.size() == 1 && !hide && word != "--show" && word != "--toggle")) { fprintf(stderr, "scrim: %s is not known here (scrim --help)\n", qPrintable(word)); return 2; }

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected() && bus.interface()->isServiceRegistered(AppName) && QDBusInterface(AppName, "/", AppName, bus).call(hide ? "Hide" : word == "--toggle" ? "Toggle" : "Show").type() != QDBusMessage::ErrorMessage) return 0;
    if (hide) return 0;
    QApplication app(argc, argv);
    app.setApplicationName("SCRIM");
    library::drawer = QCoreApplication::applicationFilePath();
#ifdef SCRIM_ZORIA
    const QString id = "zoria-scrim";
#else
    const QString id = "scrim";
#endif
    app.setDesktopFileName(id);
    app.setWindowIcon(QIcon::fromTheme(id));
    ui::Window window;
    Door door(window);
    bus.registerObject("/", &door, QDBusConnection::ExportScriptableSlots);
    if (bus.isConnected()) bus.registerService(AppName);
    window.show();
    window.grid->setFocus();
    return app.exec();
}
