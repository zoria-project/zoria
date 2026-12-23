// NOX — Native Orchestrator of eXecution: an agent that runs on your own computer. Its window, and its engine, in one program.
//
//   nox [PATH...]                  the window (the one there is, when there is one); files and folders go along with your next message
//   nox --show | --hide | --toggle as a desktop's button or shortcut does it; --hide never starts one
//   nox --ask WORDS                asks at once
//   nox --take                     what to send along, and words, as JSON on stdin: {"attach": [{"name", "path" | "text"}], "send"};
//                                  also {"set": {"mode", "workspace", "serverArgs", "modelFile", "server" (on this computer)}, "do": "stop" | "reset" | "stopModel",
//                                  "start": a model's file}. With none of attach, send, start the window stays as it is.
//   nox --state                    what it is doing, as JSON ({} when it does not run)
//   nox --listen                   what you say, written down, for a desktop: JSON lines on stdout ({"listening"}, {"level", "seconds"},
//                                  {"writing"}, then {"text"} or {"error"}); "done" on stdin ends it, "drop" or its end throws it away
//   nox --server URL ... | --models | --unload | --where URL      the engine alone (engine.hpp)
#include "engine.hpp"
#include "window.hpp"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusReply>
#include <QSocketNotifier>

#include <csignal>
#include <fcntl.h>
#include <unistd.h>

constexpr const char* AppName = "io.github.zoria_project.nox";

class Door : public QObject {                                         // what a second NOX, or the desktop, may ask of the one that runs
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.zoria_project.nox")
public:
    explicit Door(ui::Window& w) : m_w(w) {}
public slots:
    Q_SCRIPTABLE void Show() { m_w.bring(); }
    Q_SCRIPTABLE void Hide() { m_w.close(); }
    Q_SCRIPTABLE void Toggle() { if (m_w.isVisible() && !m_w.isMinimized()) m_w.close(); else m_w.bring(); }
    Q_SCRIPTABLE void Take(const QString& json) { const QJsonObject o = QJsonDocument::fromJson(json.toUtf8()).object(); if (!ui::Window::quiet(o)) m_w.bring(); m_w.take(o); }
    Q_SCRIPTABLE QString State() { QJsonObject o = m_w.c.state(); o["open"] = m_w.isVisible();
        if (qEnvironmentVariable("ZORIA_TEST") == "1") {             // where a test's pointer finds the answers
            QJsonObject at;
            for (auto* b : m_w.findChildren<QPushButton*>())
                if (b->isVisible() && !b->text().isEmpty()) { const QPoint c = b->mapTo(&m_w, b->rect().center()); at[b->text()] = QJsonObject{{"x", c.x()}, {"y", c.y()}, {"window", QJsonArray{m_w.width(), m_w.height()}}}; }
            o["buttons"] = at;
        }
        return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)); }
private:
    ui::Window& m_w;
};

static int listen(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    nox::Settings set;
    set.load();
    nox::Voice v;
    v.wantedModel = [&] { return set.voiceModel; }, v.moreFolders = [&] { return set.modelDirs; };
    auto say = [](const QJsonObject& o) { puts(QJsonDocument(o).toJson(QJsonDocument::Compact).constData()); fflush(stdout); };
    auto was = nox::Voice::Off;
    v.changed = [&] {
        if (v.state != was && v.on()) say({{v.state == nox::Voice::Listening ? "listening" : "writing", true}});
        else if (v.state == nox::Voice::Listening && !v.levels.isEmpty()) say({{"level", std::round(v.levels.back() * 100) / 100}, {"seconds", v.seconds()}});
        was = v.state;
        if (!v.on() && !v.trouble.isEmpty()) { say({{"error", v.trouble}}); QTimer::singleShot(0, &app, [] { QCoreApplication::exit(1); }); }
    };
    v.said = [&](const QString& t) { say({{"text", t}}); app.quit(); };
    QSocketNotifier in(0, QSocketNotifier::Read);
    bool ended = false;
    QObject::connect(&in, &QSocketNotifier::activated, &app, [&] {
        char b[64];
        const auto n = read(0, b, sizeof b);
        if (n > 0 && QByteArray(b, n).contains("done")) { ended = true; v.done(); return; }
        if (n > 0 && !QByteArray(b, n).contains("drop")) return;
        in.setEnabled(false);
        if (n <= 0 && ended) return;                                 // it is being written down, and the asker only closed its end
        v.drop(), app.quit();
    });
    QTimer::singleShot(0, &app, [&] { v.start(); });
    return app.exec();
}

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i)
        for (const char* flag : {"--server", "--models", "--unload", "--where"})
            if (const QByteArray a = argv[i]; a == flag || a.startsWith(QByteArray(flag) + "=")) return engine::run(argc, argv);

    for (int i = 1; i < argc; ++i) if (!qstrcmp(argv[i], "--listen")) return listen(argc, argv);

    QApplication app(argc, argv);
    app.setApplicationName("NOX");
#ifdef NOX_ZORIA
    app.setDesktopFileName("zoria-nox");
    app.setWindowIcon(QIcon::fromTheme("zoria-nox"));
#else
    app.setDesktopFileName("nox");
    app.setWindowIcon(QIcon::fromTheme("nox"));
#endif
    app.setQuitOnLastWindowClosed(false);
    QStringList args = app.arguments().mid(1);
    if (args.contains("--help") || args.contains("-h")) {
        puts("nox [PATH...]          the window; files and folders go along with your next message\n"
             "nox --show|--hide|--toggle\nnox --ask WORDS        asks at once\nnox --take             JSON on stdin: {\"attach\": [{\"name\", \"path\"|\"text\"}], \"send\"}\n"
             "nox --state            what it is doing, as JSON\nnox --listen           what you say, written down, as JSON lines; \"done\" on stdin ends it\nnox --server URL ...   the engine alone, one JSON object a line (nox --server x --help)");
        return 0;
    }
    const bool hide = args.removeAll("--hide") > 0, toggle = args.removeAll("--toggle") > 0, state = args.removeAll("--state") > 0, takes = args.removeAll("--take") > 0;
    args.removeAll("--show");
    QJsonObject given;
    if (takes) {
        QFile in;
        if (in.open(stdin, QIODevice::ReadOnly)) given = QJsonDocument::fromJson(in.readAll()).object();
        if (given.isEmpty()) { fputs("nox --take: no JSON object on stdin\n", stderr); return 2; }
    }
    if (const int i = int(args.indexOf("--ask")); i >= 0) { given["send"] = args.mid(i + 1).join(' '); args = args.mid(0, i); }
    QJsonArray along = given.value("attach").toArray();
    for (const QString& p : args) { if (p.startsWith("--")) { fprintf(stderr, "nox: what is %s? (nox --help)\n", qPrintable(p)); return 2; } along.append(QJsonObject{{"path", QFileInfo(p).absoluteFilePath()}}); }
    if (!along.isEmpty()) given["attach"] = along;

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (state) {
        if (!bus.isConnected() || !bus.interface()->isServiceRegistered(AppName)) { puts("{}"); return 0; }
        const QDBusReply<QString> r = QDBusInterface(AppName, "/", AppName, bus).call("State");
        puts(r.isValid() ? qPrintable(r.value()) : "{}");
        return 0;
    }
    auto askTheFirst = [&] {
        QDBusInterface first(AppName, "/", AppName, bus);
        const QDBusMessage m = hide ? first.call("Hide") : toggle ? first.call("Toggle") : given.isEmpty() ? first.call("Show") : first.call("Take", QString::fromUtf8(QJsonDocument(given).toJson(QJsonDocument::Compact)));
        return m.type() == QDBusMessage::ErrorMessage ? 1 : 0;
    };
    if (bus.isConnected() && bus.interface()->isServiceRegistered(AppName)) return askTheFirst();
    if (hide) return 0;
    if (!given.isEmpty() && ui::Window::quiet(given)) {               // settings only, and no NOX runs: they are there when it starts
        nox::Settings s;
        s.load(), s.take(given.value("set").toObject()), s.save();
        nox::Core::keepNow(nox::Core::now(s));
        return 0;
    }
    nox::Core core;
    ui::Window window(core);
    // closed, it stays while there is a conversation, work, or a model it started; with none of them it ends
    window.gone = [&] { if (!window.isVisible() && !core.busy && !core.conversation() && !core.serving() && core.starting.isEmpty()) app.quit(); };
    Door door(window);
    // the name last, once everything behind it answers: who finds NOX by it is never turned away. Two started at once: the
    // one that was slower asks the other.
    bus.registerObject("/", &door, QDBusConnection::ExportScriptableSlots);
    if (bus.isConnected() && !bus.registerService(AppName)) return askTheFirst();
    // what it is doing, for the desktop: kept in the file, and the shell told to read it again
    auto keep = [&core] { if (nox::Core::keepNow(nox::Core::now(core.set, &core))) core.shell.call({"changed"}, [](bool, const QString&) {}); };
    auto shown = core.changed;
    core.changed = [&, shown] { shown(); keep(); };
    // asked to end (a logout, kill): as if closed, the model it started included
    static int bell[2];
    if (pipe2(bell, O_CLOEXEC | O_NONBLOCK) == 0) {
        for (int s : {SIGTERM, SIGINT, SIGHUP}) signal(s, [](int) { [[maybe_unused]] const auto n = write(bell[1], "", 1); });
        QObject::connect(new QSocketNotifier(bell[0], QSocketNotifier::Read, &app), &QSocketNotifier::activated, &app, [&app] { app.quit(); });
    }
    window.show();
    if (!given.isEmpty()) window.take(given);
    keep();
    const int code = app.exec();
    core.changed = [] {};
    if (nox::Core::keepNow(nox::Core::now(core.set)) && core.shell.there()) QProcess::startDetached(core.shell.qs, {"-p", core.shell.root, "ipc", "call", "nox", "changed"});
    return code;
}
