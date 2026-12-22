// SPDX-License-Identifier: MPL-2.0
// trawl.cpp — TRAWL, a web browser in Qt WebEngine (DRAGNET until 2026-12-17). On its own it keeps its things in
// ~/.config/trawl and ~/.local/share/trawl; inside ZORIA (TRAWL_ZORIA, the program zoria-dragnet) in the dragnet
// folders it always had there, and it tells ZORIA's download list (SIPHON) about its downloads.
//
// Runs as its own process, so a crashing web page can never take the shell down. One instance: later calls talk to it
// over a local socket.
//
//   trawl                  start (or show) the browser          (zoria-dragnet inside ZORIA)
//   trawl --toggle         show / hide                          (ZORIA: bar → PANELS → TRAWL)
//   trawl --show | --hide
//   trawl --open URL|TEXT  open a page or a search in a new tab
//   trawl --private [URL|TEXT]   the same in a window that keeps nothing
//   trawl --search TEXT    the words searched for, also those that look like an address ("node.js")
//   trawl --go URL         the open tab that has it, or a new one
//   trawl --find TEXT      which open tabs and bookmarks have these words, as JSON (find.hpp)
//
// The parts: store.hpp (settings, history, bookmarks), blocker.hpp (ads and trackers), browser.hpp (the engine's profile,
// downloads, the start page), rows.hpp and tabtree.hpp (the two lists the window is made of), window.hpp (the window).
// Its keys are the commands of window.hpp: Ctrl+L and then > lists them all.
#ifdef TRAWL_ZORIA
#define APP "dragnet"                // ZORIA's: its socket, folders, app id and web profile keep the earlier name
#else
#define APP "trawl"
#endif
#include "find.hpp"
#include "window.hpp"
#include "appdialogs.hpp"
#include <QPalette>

#include <QLocalServer>
#include <QLocalSocket>

static QString sheet() {
    int r = std::min(8, T.radius), size = T.fontSmall;
    return QString(R"(
        * { font-family: '%1'; font-size: %2px; color: %3; }
        #frame, #side, #drawer, #bar { background: %4; }
        #frame { border: 1px solid %5; border-radius: %6px; }
        #frame[full="true"] { border: 0; border-radius: 0; }
        #bar { border-bottom: 1px solid %7; }
        #drawer { border: 0; border-left: 1px solid %7; }
        #privatebar { background: %9; border-bottom: 1px solid %7; }
        #privatebar QLabel, #privatebar QToolButton { color: %10; }
        #privatebar QToolButton:hover { background: %4; color: %3; }
        #notice, #findbar { background: %11; border-bottom: 1px solid %5; }
        #findbar { border-bottom: 0; border-top: 1px solid %7; }
        #veil { background: rgba(0, 0, 0, 140); }
        #box { background: %4; border: 1px solid %5; border-radius: %6px; }
        #toast { background: %4; color: %12; border: 1px solid %7; border-left: 0; border-bottom: 0; padding: 3px 10px; }
        #dim { color: %12; }
        QSplitter::handle { background: %7; }
        QSplitter#pair::handle { background: %5; }
        QLineEdit { background: %8; border: 1px solid %7; border-radius: %6px; padding: 4px 8px;
                    selection-background-color: %9; selection-color: %10; }
        QLineEdit:focus { border: 1px solid %5; }
        QLineEdit#field { border: 0; border-bottom: 1px solid %7; background: transparent; font-size: %17px; padding: 13px 14px; }
        QToolButton { background: transparent; border: 1px solid transparent; border-radius: %6px; padding: 3px 8px; font-weight: bold; }
        QToolButton:hover { background: %11; border-color: %7; }
        QToolButton:disabled { color: %16; }
        QToolButton:checked, QToolButton#first { background: %9; color: %10; border-color: %9; }
        QToolButton#choice { border-color: %5; }
        QToolButton#pin { border-color: %7; padding: 6px; }
        QToolButton#pin:checked { background: %11; color: %3; border-color: %5; }
        QToolButton#tabclose { padding: 0 4px; font-weight: normal; color: %12; }
        QToolButton#tabclose:hover { color: %13; background: transparent; border-color: transparent; }
        QTabBar { background: transparent; }
        QTabBar::tab { background: %4; color: %12; border: 1px solid %7; border-bottom: 0; padding: 4px 6px 4px 10px;
                       margin-right: 2px; max-width: 220px; border-top-left-radius: %6px; border-top-right-radius: %6px; }
        QTabBar::tab:selected { background: %11; color: %3; border-color: %5; }
        QProgressBar { background: transparent; border: 0; max-height: 2px; }
        QProgressBar::chunk { background: %9; }
        QToolTip { background: %11; color: %3; border: 1px solid %7; }
        QListView#rows, QTreeView#tabtree { background: %4; border: 0; outline: 0; }
        QTreeView#tabtree::item:selected, QTreeView#tabtree::item:hover, QTreeView#tabtree::branch { background: transparent; }
        QScrollBar:vertical { background: transparent; width: 7px; margin: 0; }
        QScrollBar::handle:vertical { background: %7; min-height: 30px; }
        QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { background: transparent; height: 0; }
        QMenu { background: %4; border: 1px solid %5; padding: 4px 0; }
        QMenu::item { padding: 5px 26px 5px 16px; color: %3; }
        QMenu::item:selected { background: %9; color: %10; }
        QMenu::item:disabled { color: %16; }
        QMenu::separator { height: 1px; background: %7; margin: 4px 0; }
        #title { font-family: '%14'; font-size: %15px; color: %3; padding: 0 6px; }
        #title2 { font-family: '%14'; font-size: %15px; }
    )").arg(T.font).arg(size).arg(T.fg).arg(T.bg).arg(T.line).arg(r).arg(T.lineDim).arg(T.bgAlt).arg(T.accent).arg(T.onAccent)
        .arg(T.bgRaised).arg(T.fgDim).arg(T.critical).arg(T.fontDisplay).arg(size + 4).arg(T.fgFaint).arg(size + 6);
}

// what the sheet does not draw (Qt's own print and open dialogs) in the same colours, whatever the desktop's others are
static QPalette palette() {
    QPalette p;
    auto put = [&](QPalette::ColorRole r, const QString& c, const QString& off = {}) { p.setColor(r, QColor(c)); if (!off.isEmpty()) p.setColor(QPalette::Disabled, r, QColor(off)); };
    put(QPalette::Window, T.bg), put(QPalette::Base, T.bgAlt), put(QPalette::AlternateBase, T.bgRaised), put(QPalette::Button, T.bgRaised), put(QPalette::ToolTipBase, T.bgRaised);
    put(QPalette::WindowText, T.fg, T.fgFaint), put(QPalette::Text, T.fg, T.fgFaint), put(QPalette::ButtonText, T.fg, T.fgFaint), put(QPalette::ToolTipText, T.fg), put(QPalette::BrightText, T.fg);
    put(QPalette::PlaceholderText, T.fgDim), put(QPalette::Highlight, T.accent), put(QPalette::Accent, T.accent), put(QPalette::HighlightedText, T.onAccent), put(QPalette::Link, T.fg), put(QPalette::LinkVisited, T.fgDim);
    put(QPalette::Light, T.bgRaised), put(QPalette::Midlight, T.bgRaised), put(QPalette::Mid, T.lineDim), put(QPalette::Dark, T.line), put(QPalette::Shadow, T.bg);
    return p;
}

// Earlier versions were called SEXTANT, and before that gits-browser: their bookmarks, cookies and tabs come along
static void migrateOldDirs() {
#ifndef TRAWL_ZORIA
    return;                                                  // those lived inside ZORIA only
#endif
    for (const QString& now : {configDir(), dataDir()}) {
        QDir parent = QFileInfo(now).dir();
        for (const char* name : {"sextant", "gits-browser"}) {
            QString old = parent.filePath(name);
            if (QFileInfo(old).isDir() && !QFileInfo::exists(now)) parent.rename(name, QFileInfo(now).fileName());
        }
    }
}

static bool sendToRunning(const QStringList& args) {
    QLocalSocket sock;
    sock.connectToServer(socketPath());
    if (!sock.waitForConnected(300)) {
        // one started before 0.1.1 listens in /tmp; only the login session itself still looks there, never a private one
        if (qgetenv("XDG_RUNTIME_DIR") != "/run/user/" + QByteArray::number(getuid())) return false;
        sock.connectToServer(QString(APP));
        if (!sock.waitForConnected(300)) return false;
    }
    sock.write(QJsonDocument(QJsonArray::fromStringList(args)).toJson(QJsonDocument::Compact));
    sock.flush();
    sock.waitForBytesWritten(300);
    sock.disconnectFromServer();
    return true;
}

static Window* front(bool priv) {                              // the window of that kind last in use
    if (auto* w = dynamic_cast<Window*>(QApplication::activeWindow()); w && bool(w->priv) == priv) return w;
    for (int i = int(Window::all.size()) - 1; i >= 0; i--) if (bool(Window::all[i]->priv) == priv) return Window::all[i];
    return nullptr;
}

// the windows of the earlier session, or one with the start page
static void openWindows(Browser* b) {
    QJsonObject st = readJson(configDir() + "/state.json");
    QJsonArray windows = st.value("windows").toArray();
    if (windows.isEmpty()) {                                   // 0.1: one window, a plain list
        QJsonArray tree;
        for (auto u : st.value("tabs").toArray()) tree.append(QJsonObject{{"u", u}});
        windows.append(QJsonObject{{"w", st.value("w").toInt(1180)}, {"h", st.value("h").toInt(760)}, {"tree", tree}});
    }
    bool bring = S.on("restore", true);
    for (auto v : windows) {
        QJsonObject o = v.toObject();
        if (!bring) {                                          // the pinned ones stay
            o["tree"] = QJsonArray();
            if (!Window::all.isEmpty()) break;
        }
        auto* w = new Window(b);
        w->saveSession = writeSession;
        w->restore(o);
    }
}

static void handle(Browser* b, const QStringList& cmd) {
    auto rest = [&](const char* after) { return QStringList(cmd.mid(cmd.indexOf(after) + 1)).join(" ").trimmed(); };
    if (cmd.value(0) == "--search") {                            // first, for the words may be anything, a "--private" too
        if (!front(false)) openWindows(b);
        if (QString text = rest("--search"); !text.isEmpty()) front(false)->newTab(QUrl(searchUrl(text)));
        front(false)->present();
        return;
    }
    if (cmd.contains("--private")) {
        Window* w = front(true);
        QString text = rest("--private");
        if (!w) { w = new Window(b, true); w->saveSession = writeSession; w->fit(1180, 760); w->newTab(QUrl(toUrl(text))); }
        else if (!text.isEmpty()) w->newTab(QUrl(toUrl(text)));
        w->present();
        return;
    }
    if (!front(false)) openWindows(b);
    Window* w = front(false);
    if (cmd.contains("--open")) {
        QString text = rest("--open");
        if (!text.isEmpty()) w->newTab(QUrl(toUrl(text)));      // the menu entry starts it with an empty %u: it just comes forward
        w->present();
    } else if (cmd.contains("--go")) {
        if (QString text = rest("--go"); !text.isEmpty()) find::go(w, text); else w->present();
    } else if (cmd.contains("--hide")) { for (Window* x : Window::all) if (!x->priv) x->hide(); }
    else if (cmd.contains("--toggle")) { if (w->isVisible() && w->isActiveWindow()) w->hide(); else w->present(); }
    else for (Window* x : Window::all) if (!x->priv) x->present();
}

int main(int argc, char** argv) {
    QStringList args;
    for (int i = 1; i < argc; i++) args << QString::fromLocal8Bit(argv[i]);
    if (args.value(0) == "--help" || args.value(0) == "-h") {        // answered here: a running window is not called for it
        puts("trawl                     the window, or the running one brought forward\n"
             "trawl --open ADDRESS      a new tab; words are searched for\n"
             "trawl --private [ADDRESS] a window that keeps nothing\n"
             "trawl --search WORDS      a search in a new tab, also for words that look like an address\n"
             "trawl --go ADDRESS        the open tab that has it, or a new one\n"
             "trawl --find WORDS        the open tabs and bookmarks with these words, as JSON\n"
             "trawl --show | --hide | --toggle");
        return 0;
    }
    if (args.value(0) == "--find") {                              // answered without a window, whether one runs or not
        QCoreApplication asking(argc, argv);
        return find::ask(QStringList(args.mid(1)).join(" "));
    }
    for (const QString& a : args) {                               // an address after --open may be anything
        if (a == "--open" || a == "--private" || a == "--go" || a == "--search") break;
        if (a != "--show" && a != "--hide" && a != "--toggle") { fprintf(stderr, "trawl: what is %s? (trawl --help)\n", qPrintable(a)); return 2; }
    }
    if (geteuid() == 0) qputenv("QTWEBENGINE_CHROMIUM_FLAGS", (qgetenv("QTWEBENGINE_CHROMIUM_FLAGS") + " --no-sandbox").trimmed());   // the sandbox refuses root
    HomeScheme::declare();
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    int one = 1;
    QApplication app(one, argv);
    app.setApplicationName(APP);
    app.setDesktopFileName(APP);                       // the Wayland app id: compositor rules, the dock's filter
    app.setQuitOnLastWindowClosed(false);              // hidden windows count: Window::closeEvent decides
    if (sendToRunning(args.isEmpty() ? QStringList{"--show"} : args)) return 0;    // another instance is running
    if (args.contains("--hide")) return 0;

    T = apptheme::load();
    migrateOldDirs();
    QDir().mkpath(configDir());
    QDir().mkpath(dataDir());
    app.setPalette(palette());
    app.setStyleSheet(sheet());
    // a page's alert, confirm and prompt, its file chooser: dialogs Qt makes by itself, held to the shell's least size
    auto* dialogSizer = appdialogs::install(&app, T.uiScale);
    int selftest = std::max(qEnvironmentVariableIntValue("DRAGNET_SELFTEST"), qEnvironmentVariableIntValue("TRAWL_SELFTEST"));

    int code;
    {
        Browser b;
        b.selftest = selftest > 0;
        b.say = [](const QString& s) { if (Window* w = dynamic_cast<Window*>(QApplication::activeWindow()); w || (w = front(false)) || (w = front(true))) w->tell(s); };
        b.askWhere = [](const QString& to) { return QFileDialog::getSaveFileName(QApplication::activeWindow(), "Save as", to); };
        b.downloadsChanged = [&b] {
            int n = b.running();
            for (Window* w : Window::all) {
                Window::say(w->downBtn, n ? QString("⇣ %1").arg(n) : QString("⇣"));
                if (!w->drawer->isHidden() && w->drawerPage == "downloads") w->fillDrawer();
            }
        };
        b.listsChanged = [&b] {
            for (Window* w : Window::all) if (!w->drawer->isHidden() && w->drawerPage == "settings") w->fillDrawer();
        };
        b.news.changed = [&b] { Window::newsCame(b.news.news()); };
        b.guard.counted = Window::countStopped, b.guard.asked = Window::countAsked;
        b.bringUp = [](const QUrl& site) {
            for (Window* w : Window::all) for (Tab* t : w->tabs()) if (t->url.host() == site.host()) { w->select(t); w->present(); return; }
        };
        apptheme::watch(&app, [dialogSizer](const apptheme::Theme& t) {
            T = t;
            qApp->setPalette(palette());
            qApp->setStyleSheet(sheet());
            for (Window* w : Window::all) w->restyle();
            dialogSizer->setScale(t.uiScale);
        });

        // one instance: later calls arrive here
        QLocalServer server;
        QLocalServer::removeServer(socketPath());
        server.setSocketOptions(QLocalServer::UserAccessOption);
        server.listen(socketPath());
        QObject::connect(&server, &QLocalServer::newConnection, &app, [&] {
            QLocalSocket* c = server.nextPendingConnection();
            QObject::connect(c, &QLocalSocket::disconnected, c, &QObject::deleteLater);
            QObject::connect(c, &QLocalSocket::readyRead, &app, [c, &b] {
                QJsonDocument d = QJsonDocument::fromJson(c->readAll());
                QStringList cmd;
                for (auto v : d.array()) cmd << v.toString();
                handle(&b, cmd);
            });
        });
        QLocalServer questions;
        find::listen(&questions);
        handle(&b, args.isEmpty() ? QStringList{"--show"} : args);
        if (selftest > 0) QTimer::singleShot(selftest, &app, &QApplication::quit);
        code = app.exec();
        server.close(), questions.close();
        writeSession();
        b.news.changed = {}, b.say = {}, b.downloadsChanged = {}, b.listsChanged = {}, b.bringUp = {}, b.guard.counted = {}, b.guard.asked = {};
        while (!Window::all.isEmpty()) { Window* w = Window::all.last(); w->saveSession = {}; delete w; }
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);     // pages on their way out go before their profile
    }
    return code;
}
