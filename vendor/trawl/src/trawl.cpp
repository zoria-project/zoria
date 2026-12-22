// SPDX-License-Identifier: MPL-2.0
// trawl.cpp — TRAWL, a light web browser in Qt WebEngine (DRAGNET until 2026-12-17). On its own it keeps its things in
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
//
// Keys: Ctrl+L address   Ctrl+T new tab   Ctrl+W close tab   Ctrl+Tab next tab
//       Ctrl+R/F5 reload  Alt+←/→ back/forward   Ctrl+F find   Ctrl+D bookmark
//       Ctrl+ +/-/0 zoom  F11 fullscreen   Esc stop / close find / hide
//
// Data: ~/.local/share/trawl (cookies, cache, history)   ~/.config/trawl/bookmarks.txt, state.json
#ifdef TRAWL_ZORIA
#define APP "dragnet"                // ZORIA's: its socket, folders, app id and web profile keep the earlier name
#else
#define APP "trawl"
#endif
#include "apptheme.hpp"
#include "appdialogs.hpp"

#include <QAbstractItemView>
#include <QApplication>
#include <QCompleter>
#include <QDateTime>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMainWindow>
#include <QMouseEvent>
#include <QProcess>
#include <QSet>
#include <QProgressBar>
#include <QScreen>
#include <QShortcut>
#include <QSizeGrip>
#include <QStackedWidget>
#include <QStringListModel>
#include <QTabBar>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QWebEngineDownloadRequest>
#include <QWebEngineFullScreenRequest>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineSettings>
#include <QWebEngineView>
#include <QWindow>

#include <unistd.h>

#include <algorithm>
#include <memory>

// in this session's own runtime folder: a bare name would be /tmp/NAME, one for every session and every test on the machine
static QString socketPath() {
    const QString run = QString::fromLocal8Bit(qgetenv("XDG_RUNTIME_DIR"));
    return run.isEmpty() ? QString(APP) : run + "/" APP ".sock";
}
static const QString HOME_URL = APP ":home";
static const QStringList OLD_HOME_URLS = {"gits:home", "sextant:home"};
static const QString SEARCH = "https://duckduckgo.com/?q=";

static QString configDir() { QString c = qEnvironmentVariable("XDG_CONFIG_HOME"); return (c.isEmpty() ? QDir::homePath() + "/.config" : c) + "/" APP; }
static QString dataDir() { QString d = qEnvironmentVariable("XDG_DATA_HOME"); return (d.isEmpty() ? QDir::homePath() + "/.local/share" : d) + "/" APP; }
static QString bookmarksFile() { return configDir() + "/bookmarks.txt"; }
static QString stateFile() { return configDir() + "/state.json"; }
static QString historyFile() { return dataDir() + "/history.json"; }    // {url: [title, visits, last visit]}

static apptheme::Theme T;

static QString readText(const QString& path, bool* ok = nullptr) {
    QFile f(path);
    bool good = f.open(QIODevice::ReadOnly);
    if (ok) *ok = good;
    return good ? QString::fromUtf8(f.readAll()) : QString();
}
static bool writeText(const QString& path, const QString& text) {
    QDir().mkpath(QFileInfo(path).path());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(text.toUtf8());
    return true;
}

static QString downloadsDir() {
    QString c = qEnvironmentVariable("XDG_CONFIG_HOME");
    bool ok;
    QString text = readText((c.isEmpty() ? QDir::homePath() + "/.config" : c) + "/user-dirs.dirs", &ok);
    static const QRegularExpression line("^XDG_DOWNLOAD_DIR=\"(.*)\"");
    for (const QString& l : text.split('\n')) {
        auto m = line.match(l.trimmed());
        if (m.hasMatch()) return m.captured(1).replace("$HOME", QDir::homePath());
    }
    return QDir::homePath() + "/Downloads";
}

static QString sheet() {
    int r = std::min(8, T.radius), size = T.fontSmall;
    return QString(R"(
        * { font-family: '%1'; font-size: %2px; color: %3; }
        #frame { background: %4; border: 1px solid %5; border-radius: %6px; }
        #bar { background: %4; border-bottom: 1px solid %7; }
        #foot { background: %4; border-top: 1px solid %7; }
        QLineEdit { background: %8; border: 1px solid %7; border-radius: %6px; padding: 4px 8px;
                    selection-background-color: %9; selection-color: %10; }
        QLineEdit:focus { border: 1px solid %5; }
        QToolButton { background: transparent; border: 1px solid transparent; border-radius: %6px; padding: 3px 8px; font-weight: bold; }
        QToolButton:hover { background: %11; border-color: %7; }
        QToolButton:checked { background: %9; color: %10; border-color: %9; }
        QToolButton#tabclose { padding: 0 4px; font-weight: normal; color: %12; }
        QToolButton#tabclose:hover { color: %13; background: transparent; border-color: transparent; }
        QTabBar { background: %4; }
        QTabBar::tab { background: %4; color: %12; border: 1px solid %7; border-bottom: 0; padding: 4px 6px 4px 10px;
                       margin-right: 2px; max-width: 220px; border-top-left-radius: %6px; border-top-right-radius: %6px; }
        QTabBar::tab:selected { background: %11; color: %3; border-color: %5; }
        QProgressBar { background: transparent; border: 0; max-height: 2px; }
        QProgressBar::chunk { background: %9; }
        QToolTip { background: %11; color: %3; border: 1px solid %7; }
        QListView#suggest { background: %8; border: 1px solid %5; outline: 0; padding: 2px; }
        QListView#suggest::item { padding: 4px 8px; color: %12; }
        QListView#suggest::item:selected { background: %9; color: %10; }
        #title { font-family: '%14'; font-size: %15px; color: %3; padding: 0 6px; }
        #status { color: %16; padding: 0 6px; }
    )").arg(T.font).arg(size).arg(T.fg).arg(T.bg).arg(T.line).arg(r).arg(T.lineDim).arg(T.bgAlt).arg(T.accent).arg(T.onAccent)
        .arg(T.bgRaised).arg(T.fgDim).arg(T.critical).arg(T.fontDisplay).arg(size + 4).arg(T.fgFaint);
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

// urllib.parse.quote_plus
static QString quotePlus(const QString& text) {
    QString out;
    for (unsigned char c : text.toUtf8()) {
        if (isalnum(c) || c == '_' || c == '.' || c == '-' || c == '~') out += QChar(c);
        else if (c == ' ') out += '+';
        else out += QString("%%1").arg(int(c), 2, 16, QChar('0')).toUpper();
    }
    return out;
}

static QString toUrl(const QString& text) {
    QString t = text.trimmed();
    if (t.isEmpty()) return HOME_URL;
    static const QRegularExpression scheme("^[a-zA-Z][a-zA-Z0-9+.-]*://");
    if (t == HOME_URL || scheme.match(t).hasMatch() || t.startsWith("about:") || t.startsWith("file:") || t.startsWith("data:")) return t;
    static const QRegularExpression local("^(localhost|\\d{1,3}(\\.\\d{1,3}){3})(:\\d+)?(/.*)?$");
    static const QRegularExpression host("^[\\w-]+(\\.[\\w-]+)+(:\\d+)?(/.*)?$", QRegularExpression::UseUnicodePropertiesOption);
    if (local.match(t).hasMatch() || (!t.contains(' ') && host.match(t).hasMatch())) return "https://" + t;
    return SEARCH + quotePlus(t);
}

static QList<QPair<QString, QString>> loadBookmarks() {
    QList<QPair<QString, QString>> out;
    bool ok;
    QString text = readText(bookmarksFile(), &ok);
    for (QString line : text.split('\n')) {
        line = line.trimmed();
        if (line.isEmpty() || line.startsWith('#')) continue;
        int sp = line.indexOf(' ');
        QString url = sp < 0 ? line : line.left(sp), title = sp < 0 ? QString() : line.mid(sp + 1).trimmed();
        out.append({url, title.isEmpty() ? url : title});
    }
    return out;
}

static QString homeHtml() {
    QString marks;
    for (auto& [u, t] : loadBookmarks())
        marks += QString("<a class=\"mark\" href=\"%1\"><span>%2</span><small>%1</small></a>").arg(u.toHtmlEscaped(), t.toHtmlEscaped());
    if (marks.isEmpty()) marks = "<p class=\"dim\">no bookmarks yet — Ctrl+D on any page</p>";
    QString lines = T.surfaceStyle == "hud" ? "background-image:repeating-linear-gradient(0deg,rgba(0,0,0,.28) 0 1px,transparent 1px 3px)" : "";
    QString r = QString::number(std::min(8, T.radius));
    return QString(R"(<!doctype html><html><head><meta charset="utf-8"><title>TRAWL</title>
<style>
 html,body{margin:0;height:100%;background:@BG;color:@FG;font-family:'@MONO',monospace}
 body{display:flex;flex-direction:column;align-items:center;justify-content:center;gap:28px;
      @LINES}
 h1{font-family:'@DISPLAY',monospace;font-weight:normal;font-size:44px;margin:0;letter-spacing:2px;line-height:1}
 .sub{color:@FGDIM;font-size:13px;margin-top:-18px;letter-spacing:1px}
 form{width:min(640px,86vw);display:flex;border:1px solid @LINE;border-radius:@Rpx;overflow:hidden}
 input{flex:1;background:@BGALT;color:@FG;border:0;padding:12px 14px;font:16px '@MONO',monospace;outline:none}
 button{background:@ACCENT;color:@ONACCENT;border:0;padding:0 18px;font:bold 13px '@MONO',monospace;cursor:pointer}
 .marks{display:grid;grid-template-columns:repeat(auto-fill,minmax(180px,1fr));gap:8px;width:min(760px,90vw)}
 .mark{display:flex;flex-direction:column;padding:10px 12px;border:1px solid @LINEDIM;border-radius:@Rpx;color:@FG;text-decoration:none}
 .mark:hover{background:@ACCENT;color:@ONACCENT} .mark small{color:@FGDIM;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
 .mark:hover small{color:@ONACCENT} .dim{color:@FGFAINT;grid-column:1/-1;text-align:center}
 .hint{color:@FGFAINT;font-size:12px}
</style></head><body>
<h1>TRAWL</h1><div class="sub">a light web browser</div>
<form onsubmit="location.href='@SEARCH'+encodeURIComponent(q.value);return false">
 <input id="q" autofocus placeholder="search or type an address"><button>CAST</button></form>
<div class="marks">@MARKS</div>
<div class="hint">^L address · ^T tab · ^W close · ^D bookmark · ^F find · esc hide</div>
</body></html>)")
        .replace("@BGALT", T.bgAlt).replace("@BG", T.bg).replace("@FGDIM", T.fgDim).replace("@FGFAINT", T.fgFaint).replace("@FG", T.fg)
        .replace("@MONO", T.font).replace("@DISPLAY", T.fontDisplay).replace("@LINEDIM", T.lineDim).replace("@LINES", lines)
        .replace("@LINE", T.line).replace("@ONACCENT", T.onAccent).replace("@ACCENT", T.accent).replace("@R", r)
        .replace("@SEARCH", SEARCH).replace("@MARKS", marks);
}

class Window;

class Page : public QWebEnginePage {
public:
    Page(QWebEngineProfile* profile, Window* win);           // the window owns its pages: they go before the profile
protected:
    QWebEnginePage* createWindow(WebWindowType) override;      // target=_blank, window.open
private:
    Window* win;
};

class Window : public QMainWindow {
public:
    static constexpr int EDGE = 6;
    QWebEngineProfile* profile;
    bool dark, darkChosen = false;
    QWidget* head;
    QTabBar* tabs;
    QLineEdit *address, *find;
    QToolButton *reloadBtn, *markBtn, *darkBtn;
    QProgressBar* progress;
    QStackedWidget* stack;
    QLabel* status;
    QJsonObject history;
    QStringListModel* suggestModel;
    QCompleter* completer;
    QTimer* historySave;
    QMap<QString, double> zooms;

    explicit Window(QWebEngineProfile* p) : profile(p), dark(T.dark) {
        setWindowTitle("TRAWL");
        setWindowFlag(Qt::FramelessWindowHint, true);
        setMinimumSize(520, 360);
        auto* frame = new QWidget;
        frame->setObjectName("frame");
        setCentralWidget(frame);
        auto* col = new QVBoxLayout(frame);
        col->setContentsMargins(1, 1, 1, 1);
        col->setSpacing(0);

        // header: title, tabs, window buttons (drag the empty space to move)
        head = new QWidget;
        head->setObjectName("bar");
        head->installEventFilter(this);
        auto* hl = new QHBoxLayout(head);
        hl->setContentsMargins(6, 4, 6, 0);
        hl->setSpacing(4);
        auto* title = new QLabel("// TRAWL");
        title->setObjectName("title");
        title->installEventFilter(this);
        tabs = new QTabBar;
        tabs->setMovable(true), tabs->setTabsClosable(false), tabs->setExpanding(false), tabs->setDocumentMode(true);
        tabs->setElideMode(Qt::ElideRight);
        connect(tabs, &QTabBar::currentChanged, this, [this](int i) { onTab(i); });
        connect(tabs, &QTabBar::tabCloseRequested, this, [this](int i) { closeTab(i); });
        hl->addWidget(title);
        hl->addWidget(tabs, 1);
        hl->addWidget(button("+", "new tab  ^T", [this] { newTab(HOME_URL, true); }));
        hl->addWidget(button("—", "hide  Esc", [this] { hide(); }));
        col->addWidget(head);

        // navigation row
        auto* nav = new QWidget;
        nav->setObjectName("bar");
        auto* nl = new QHBoxLayout(nav);
        nl->setContentsMargins(6, 4, 6, 4);
        nl->setSpacing(4);
        nl->addWidget(button("‹", "back  Alt+←", [this] { if (view()) view()->back(); }));
        nl->addWidget(button("›", "forward  Alt+→", [this] { if (view()) view()->forward(); }));
        reloadBtn = button("↻", "reload  ^R", [this] { reloadOrStop(); });
        nl->addWidget(reloadBtn);
        address = new QLineEdit;
        address->setPlaceholderText("search or address   ^L");
        connect(address, &QLineEdit::returnPressed, this, [this] { navigate(address->text()); });
        // suggestions: pages visited (most visited first) and bookmarks, matched anywhere in the address
        QJsonDocument h = QJsonDocument::fromJson(readText(historyFile()).toUtf8());
        if (h.isObject()) history = h.object();
        suggestModel = new QStringListModel(this);
        completer = new QCompleter(suggestModel, this);
        completer->setFilterMode(Qt::MatchContains);
        completer->setCaseSensitivity(Qt::CaseInsensitive);
        completer->setMaxVisibleItems(10);
        completer->popup()->setObjectName("suggest");
        connect(completer, QOverload<const QString&>::of(&QCompleter::activated), this, [this](const QString& t) { navigate(t); });
        address->setCompleter(completer);
        refreshSuggestions();
        historySave = new QTimer(this);
        historySave->setSingleShot(true);
        historySave->setInterval(3000);
        connect(historySave, &QTimer::timeout, this, [this] { saveHistory(); });
        nl->addWidget(address, 1);
        find = new QLineEdit;
        find->setPlaceholderText("find   Enter next · Shift+Enter prev");
        find->setFixedWidth(220);
        find->hide();
        connect(find, &QLineEdit::textChanged, this, [this](const QString& t) { if (view()) view()->findText(t); });
        connect(find, &QLineEdit::returnPressed, this, [this] { if (view()) view()->findText(find->text()); });
        nl->addWidget(find);
        markBtn = button("★", "bookmark  ^D", [this] { bookmark(); });
        nl->addWidget(markBtn);
        darkBtn = button("DARK", "force dark pages", [this] { toggleDark(); });
        darkBtn->setCheckable(true);
        darkBtn->setChecked(dark);
        nl->addWidget(darkBtn);
        col->addWidget(nav);

        progress = new QProgressBar;
        progress->setTextVisible(false);
        progress->setRange(0, 100);
        progress->hide();
        col->addWidget(progress);
        stack = new QStackedWidget;
        col->addWidget(stack, 1);

        auto* foot = new QWidget;
        foot->setObjectName("foot");
        auto* fl = new QHBoxLayout(foot);
        fl->setContentsMargins(6, 2, 2, 2);
        status = new QLabel("");
        status->setObjectName("status");
        fl->addWidget(status, 1);
        fl->addWidget(new QSizeGrip(foot), 0, Qt::AlignBottom | Qt::AlignRight);
        col->addWidget(foot);

        frame->setMouseTracking(true);
        frame->installEventFilter(this);
        shortcuts();
        restore();
    }

    template <class F> QToolButton* button(const QString& text, const QString& tip, F fn) {
        auto* b = new QToolButton;
        b->setText(text);
        b->setToolTip(tip);
        b->setCursor(Qt::PointingHandCursor);
        connect(b, &QToolButton::clicked, this, fn);
        return b;
    }

    template <class F> void sc(const QStringList& keys, F fn) {
        for (const QString& k : keys) connect(new QShortcut(QKeySequence(k), this), &QShortcut::activated, this, fn);
    }

    void shortcuts() {
        sc({"Ctrl+L"}, [this] { address->setFocus(); address->selectAll(); });
        sc({"Ctrl+T"}, [this] { newTab(HOME_URL, true); });
        sc({"Ctrl+W"}, [this] { closeTab(tabs->currentIndex()); });
        sc({"Ctrl+Tab"}, [this] { tabs->setCurrentIndex((tabs->currentIndex() + 1) % std::max(1, tabs->count())); });
        sc({"Ctrl+Shift+Tab"}, [this] { int n = std::max(1, tabs->count()); tabs->setCurrentIndex(((tabs->currentIndex() - 1) % n + n) % n); });
        sc({"Ctrl+R", "F5"}, [this] { if (view()) view()->reload(); });
        sc({"Alt+Left"}, [this] { if (view()) view()->back(); });
        sc({"Alt+Right"}, [this] { if (view()) view()->forward(); });
        sc({"Ctrl+F"}, [this] { find->show(); find->setFocus(); find->selectAll(); });
        sc({"Ctrl+D"}, [this] { bookmark(); });
        sc({"Ctrl++", "Ctrl+="}, [this] { zoom(0.1); });
        sc({"Ctrl+-"}, [this] { zoom(-0.1); });
        sc({"Ctrl+0"}, [this] { if (view()) setZoom(view(), 1.0); });
        sc({"F11"}, [this] { if (isFullScreen()) showNormal(); else showFullScreen(); });
        sc({"Escape"}, [this] { escape(); });
        sc({"Shift+Return"}, [this] { if (view() && find->isVisible()) view()->findText(find->text(), QWebEnginePage::FindBackward); });
    }

    QWebEngineView* view() const { return qobject_cast<QWebEngineView*>(stack->currentWidget()); }
    QWebEngineView* tabView(int i) const { return i >= 0 ? static_cast<QWebEngineView*>(tabs->tabData(i).value<QObject*>()) : nullptr; }

    void zoom(double d) {
        if (auto* v = view()) setZoom(v, std::max(0.3, std::min(3.0, std::round((v->zoomFactor() + d) * 100) / 100)));
    }
    void setZoom(QWebEngineView* v, double factor) {           // the zoom of this page, remembered for its site
        v->setZoomFactor(factor);
        QString host = v->url().host();
        if (host.isEmpty()) return;
        if (std::fabs(factor - 1.0) < 0.01) zooms.remove(host); else zooms[host] = factor;
    }
    void siteZoom(QWebEngineView* v) {
        double factor = zooms.value(v->url().host(), 1.0);
        if (std::fabs(v->zoomFactor() - factor) > 0.001) v->setZoomFactor(factor);
    }

    // ---------------------------------------------------------------- history
    void remember(QWebEngineView* v) {
        QString u = v->url().toString();
        if (u.isEmpty() || u == HOME_URL || !(u.startsWith("http://") || u.startsWith("https://"))) return;
        QJsonArray old = history.value(u).toArray();
        QString title = old.size() > 0 ? old[0].toString() : "";
        int n = old.size() > 1 ? old[1].toInt() : 0;
        history[u] = QJsonArray{v->title().isEmpty() ? title : v->title(), n + 1, qint64(QDateTime::currentSecsSinceEpoch())};
        if (history.size() > 3000) {                           // the most visited and the most recent stay
            auto ranked = rankedHistory();
            QJsonObject keep;
            for (int i = 0; i < 2500 && i < ranked.size(); i++) keep[ranked[i]] = history.value(ranked[i]);
            history = keep;
        }
        refreshSuggestions();
        historySave->start();
    }
    QStringList rankedHistory() const {
        QStringList urls = history.keys();
        std::stable_sort(urls.begin(), urls.end(), [this](const QString& a, const QString& b) {
            QJsonArray x = history.value(a).toArray(), y = history.value(b).toArray();
            qint64 xv = x.at(1).toInteger(), yv = y.at(1).toInteger(), xl = x.at(2).toInteger(), yl = y.at(2).toInteger();
            return xv != yv ? xv > yv : xl > yl;
        });
        return urls;
    }
    void refreshSuggestions() {
        QStringList urls = rankedHistory();
        for (auto& [u, t] : loadBookmarks()) if (!history.contains(u)) urls << u;
        suggestModel->setStringList(urls);
    }
    void saveHistory() { writeText(historyFile(), QString::fromUtf8(QJsonDocument(history).toJson(QJsonDocument::Compact))); }
    void applyDark(QWebEngineView* v) { v->settings()->setAttribute(QWebEngineSettings::ForceDarkMode, dark); }

    // ---------------------------------------------------------------- tabs
    QWebEngineView* newTab(const QString& url, bool focus = true, bool raw = false) {
        auto* v = new QWebEngineView;
        auto* page = new Page(profile, this);
        v->setPage(page);
        applyDark(v);
        connect(v, &QWebEngineView::titleChanged, this, [this, v](const QString& t) { onTitle(v, t); });
        connect(v, &QWebEngineView::urlChanged, this, [this, v](const QUrl& u) { onUrl(v, u); });
        connect(v, &QWebEngineView::loadStarted, this, [this, v] { onLoad(v, true); });
        connect(v, &QWebEngineView::loadProgress, this, [this, v](int p) { if (v == view()) progress->setValue(p); });
        connect(v, &QWebEngineView::loadFinished, this, [this, v](bool ok) { onLoad(v, false); if (ok) { remember(v); siteZoom(v); } });
        connect(page, &QWebEnginePage::linkHovered, this, [this](const QString& l) { status->setText(l); });
        connect(page, &QWebEnginePage::fullScreenRequested, this, [this](QWebEngineFullScreenRequest r) {
            r.accept();
            if (r.toggleOn()) showFullScreen(); else showNormal();
        });
        stack->addWidget(v);
        int i = tabs->addTab("new tab");
        tabs->setTabData(i, QVariant::fromValue<QObject*>(v));
        auto* close = new QToolButton;
        close->setText("×");
        close->setObjectName("tabclose");
        close->setToolTip("close tab  ^W");
        close->setCursor(Qt::PointingHandCursor);
        connect(close, &QToolButton::clicked, this, [this, v] { closeTab(tabIndex(v)); });
        tabs->setTabButton(i, QTabBar::RightSide, close);
        if (!raw) load(v, url);
        if (focus) {
            tabs->setCurrentIndex(i);
            if (url == HOME_URL) address->setFocus();
        }
        return v;
    }
    void load(QWebEngineView* v, const QString& url) {
        if (url == HOME_URL) v->setHtml(homeHtml(), QUrl(HOME_URL));
        else v->load(QUrl(url));
    }
    void navigate(const QString& text) {
        QWebEngineView* v = view();
        if (!v) v = newTab(HOME_URL);
        load(v, toUrl(text));
        v->setFocus();
    }
    void closeTab(int i) {
        if (i < 0) return;
        QWebEngineView* v = tabView(i);
        tabs->removeTab(i);
        if (v) {
            stack->removeWidget(v);
            v->page()->deleteLater();
            v->deleteLater();
        }
        if (tabs->count() == 0) { newTab(HOME_URL); hide(); }
    }
    void onTab(int i) {
        if (QWebEngineView* v = tabView(i)) {
            stack->setCurrentWidget(v);
            onUrl(v, v->url());
            progress->setVisible(false);
        }
    }
    int tabIndex(QWebEngineView* v) const {
        for (int i = 0; i < tabs->count(); i++) if (tabView(i) == v) return i;
        return -1;
    }
    void onTitle(QWebEngineView* v, const QString& title) {
        int i = tabIndex(v);
        if (i >= 0) { tabs->setTabText(i, title.isEmpty() ? "untitled" : title); tabs->setTabToolTip(i, title); }
        if (v == view()) setWindowTitle(title.isEmpty() ? "TRAWL" : title + " — TRAWL");
    }
    void onUrl(QWebEngineView* v, const QUrl& url) {
        if (v != view()) return;
        QString u = url.toString();
        address->setText(u == HOME_URL ? "" : u);
        bool marked = false;
        for (auto& [m, t] : loadBookmarks()) if (m == u) marked = true;
        markBtn->setChecked(marked);
    }
    void onLoad(QWebEngineView* v, bool started) {
        if (v != view()) return;
        progress->setVisible(started);
        reloadBtn->setText(started ? "✕" : "↻");
    }
    void reloadOrStop() {
        QWebEngineView* v = view();
        if (!v) return;
        if (reloadBtn->text() == "✕") v->stop(); else v->reload();
    }

    // ---------------------------------------------------------------- features
    void escape() {
        if (find->isVisible()) {
            find->hide();
            if (view()) { view()->findText(""); view()->setFocus(); }
        } else if (isFullScreen()) showNormal();
        else if (progress->isVisible() && view()) view()->stop();
        else hide();
    }
    void bookmark() {
        QWebEngineView* v = view();
        if (!v) return;
        QString url = v->url().toString();
        if (url == HOME_URL) return;
        auto marks = loadBookmarks();
        bool had = false;
        for (auto& m : marks) if (m.first == url) had = true;
        if (had) {
            marks.erase(std::remove_if(marks.begin(), marks.end(), [&](auto& m) { return m.first == url; }), marks.end());
            status->setText("bookmark removed");
        } else {
            marks.append({url, v->title().isEmpty() ? url : v->title()});
            status->setText("bookmarked");
        }
        QString text = "# url title\n";
        for (auto& [u, t] : marks) text += u + " " + t + "\n";
        writeText(bookmarksFile(), text);
        onUrl(v, v->url());
    }
    void toggleDark() {
        dark = darkBtn->isChecked();
        darkChosen = true;
        for (int i = 0; i < tabs->count(); i++)
            if (QWebEngineView* v = tabView(i)) { applyDark(v); v->reload(); }
    }

    // ---------------------------------------------------------------- window
    Qt::Edges edgesAt(const QPoint& global) const {
        QPoint p = mapFromGlobal(global);
        Qt::Edges e;
        if (p.x() <= EDGE) e |= Qt::LeftEdge;
        if (p.x() >= width() - EDGE) e |= Qt::RightEdge;
        if (p.y() <= EDGE) e |= Qt::TopEdge;
        if (p.y() >= height() - EDGE) e |= Qt::BottomEdge;
        return e;
    }
    bool eventFilter(QObject* obj, QEvent* ev) override {
        auto t = ev->type();
        if (t == QEvent::MouseButtonPress && static_cast<QMouseEvent*>(ev)->button() == Qt::LeftButton) {
            Qt::Edges edges = edgesAt(static_cast<QMouseEvent*>(ev)->globalPosition().toPoint());
            if (edges) { windowHandle()->startSystemResize(edges); return true; }
            if (obj == head || qobject_cast<QLabel*>(obj)) { windowHandle()->startSystemMove(); return true; }
        } else if (t == QEvent::MouseButtonDblClick && (obj == head || qobject_cast<QLabel*>(obj))) {
            if (isMaximized()) showNormal(); else showMaximized();
            return true;
        } else if (t == QEvent::MouseMove) {
            Qt::Edges e = edgesAt(static_cast<QMouseEvent*>(ev)->globalPosition().toPoint());
            if (e == (Qt::TopEdge | Qt::LeftEdge) || e == (Qt::BottomEdge | Qt::RightEdge)) setCursor(Qt::SizeFDiagCursor);
            else if (e == (Qt::TopEdge | Qt::RightEdge) || e == (Qt::BottomEdge | Qt::LeftEdge)) setCursor(Qt::SizeBDiagCursor);
            else if (e == Qt::LeftEdge || e == Qt::RightEdge) setCursor(Qt::SizeHorCursor);
            else if (e == Qt::TopEdge || e == Qt::BottomEdge) setCursor(Qt::SizeVerCursor);
            else unsetCursor();
        }
        return QMainWindow::eventFilter(obj, ev);
    }
    void restore() {
        QStringList urls{HOME_URL};
        QJsonDocument d = QJsonDocument::fromJson(readText(stateFile()).toUtf8());
        if (d.isObject()) {
            QJsonObject st = d.object();
            fit(st.value("w").toInt(1100), st.value("h").toInt(720));
            if (st.contains("dark")) { dark = st.value("dark").toBool(); darkChosen = true; darkBtn->setChecked(dark); }
            QJsonObject z = st.value("zoom").toObject();
            for (auto it = z.begin(); it != z.end(); ++it) zooms[it.key()] = it.value().toDouble();
            QJsonArray tabsJ = st.value("tabs").toArray();
            if (!tabsJ.isEmpty()) {
                urls.clear();
                for (auto x : tabsJ) urls << (OLD_HOME_URLS.contains(x.toString()) ? HOME_URL : x.toString());
            }
        } else {
            fit(1100, 720);
        }
        for (const QString& u : urls) newTab(u, false);
        tabs->setCurrentIndex(0);
    }
    void fit(int w, int h) {
        QScreen* s = screen() ? screen() : QApplication::primaryScreen();
        if (s) { QRect room = s->availableGeometry(); w = std::min(w, room.width() - 32); h = std::min(h, room.height() - 32); }
        resize(std::max(520, w), std::max(360, h));
    }
    // the desktop's look changed: the window, and the start pages, follow it
    void restyle(const apptheme::Theme& theme) {
        T = theme;
        qApp->setStyleSheet(sheet());
        if (!darkChosen && dark != T.dark) {
            dark = T.dark;
            darkBtn->setChecked(dark);
            for (int i = 0; i < tabs->count(); i++) if (QWebEngineView* v = tabView(i)) applyDark(v);
        }
        for (int i = 0; i < tabs->count(); i++)
            if (QWebEngineView* v = tabView(i); v && v->url().toString() == HOME_URL) v->setHtml(homeHtml(), QUrl(HOME_URL));
    }
    void save() {
        QJsonArray urls;
        for (int i = 0; i < tabs->count() && urls.size() < 20; i++)
            if (QWebEngineView* v = tabView(i)) urls.append(v->url().toString().isEmpty() ? HOME_URL : v->url().toString());
        QJsonObject z;
        for (auto it = zooms.begin(); it != zooms.end(); ++it) z[it.key()] = it.value();
        QJsonObject st{{"w", width()}, {"h", height()}, {"tabs", urls}, {"zoom", z}};
        if (darkChosen) st["dark"] = dark;
        writeText(stateFile(), QString::fromUtf8(QJsonDocument(st).toJson(QJsonDocument::Compact)));
    }
    void hideEvent(QHideEvent* e) override { save(); saveHistory(); QMainWindow::hideEvent(e); }
    void closeEvent(QCloseEvent* e) override { save(); saveHistory(); QMainWindow::closeEvent(e); }
    void present() { show(); raise(); activateWindow(); }
};

Page::Page(QWebEngineProfile* profile, Window* win) : QWebEnginePage(profile, win), win(win) {}
QWebEnginePage* Page::createWindow(WebWindowType) { return win->newTab(HOME_URL, true, true)->page(); }

int main(int argc, char** argv) {
    QStringList args;
    for (int i = 1; i < argc; i++) args << QString::fromLocal8Bit(argv[i]);
    if (args.contains("--help") || args.contains("-h")) {        // answered here: a running window is not called for it
        puts("trawl                  the window, or the running one brought forward\n"
             "trawl --open ADDRESS   a new tab; words are searched for\n"
             "trawl --show | --hide | --toggle");
        return 0;
    }
    for (const QString& a : args) {                               // an address after --open may be anything
        if (a == "--open") break;
        if (a != "--show" && a != "--hide" && a != "--toggle") { fprintf(stderr, "trawl: what is %s? (trawl --help)\n", qPrintable(a)); return 2; }
    }
    if (geteuid() == 0) qputenv("QTWEBENGINE_CHROMIUM_FLAGS", (qgetenv("QTWEBENGINE_CHROMIUM_FLAGS") + " --no-sandbox").trimmed());   // the sandbox refuses root
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    int one = 1;
    QApplication app(one, argv);
    app.setApplicationName(APP);
    app.setDesktopFileName(APP);                       // the Wayland app id: compositor rules, the dock's filter
    if (sendToRunning(args.isEmpty() ? QStringList{"--show"} : args)) return 0;    // another instance is running
    if (args.contains("--hide")) return 0;

    T = apptheme::load();
    migrateOldDirs();
    QDir().mkpath(configDir());
    QDir().mkpath(dataDir());
    QString downloads = downloadsDir();
    app.setStyleSheet(sheet());
    // a page's alert, confirm and prompt, its file chooser: dialogs Qt makes by itself, held to the shell's least size
    auto* dialogSizer = appdialogs::install(&app, T.uiScale);

    auto* profile = new QWebEngineProfile(APP, &app);
    profile->setPersistentStoragePath(dataDir() + "/storage");
    profile->setCachePath(dataDir() + "/cache");
    profile->setDownloadPath(downloads);
    profile->setHttpCacheType(QWebEngineProfile::DiskHttpCache);
    profile->setPersistentCookiesPolicy(QWebEngineProfile::AllowPersistentCookies);
    for (auto a : {QWebEngineSettings::ScrollAnimatorEnabled, QWebEngineSettings::FullScreenSupportEnabled, QWebEngineSettings::PdfViewerEnabled})
        profile->settings()->setAttribute(a, true);

    Window win(profile);
    apptheme::watch(&win, [&win, dialogSizer](const apptheme::Theme& t) { win.restyle(t); dialogSizer->setScale(t.uiScale); });

    // downloads: QtWebEngine fetches them (with this profile's cookies); SIPHON, the shell's download list, shows them
    QString shell = QFileInfo(QCoreApplication::applicationDirPath()).path();     // bin/zoria-dragnet in a checkout
    if (!QFileInfo::exists(shell + "/shell.qml")) shell = "/usr/share/zoria";      // /usr/lib/zoria, installed
    int counter = 0;
    // Without a shell (TRAWL started on its own) nothing answers: the first report that fails stops the rest for that
    // download, and the status line says where it went instead. A download started later asks again.
    auto unheard = std::make_shared<QSet<QString>>();
    auto tellSiphon = [shell, unheard, &win](const QString& key, QWebEngineDownloadRequest* req, const QString& state) {
#ifndef TRAWL_ZORIA
        return;                                              // on its own there is no download list to tell
#endif
        if (unheard->contains(key)) return;
        qint64 size = req->totalBytes();
        double pct = size > 0 ? double(req->receivedBytes()) / double(size) : 0.0;
        QString text = size > 0 ? QString::number(double(size) / 1048576.0, 'f', 1) + " MiB" : "";
        QString path = state == "done" ? req->downloadDirectory() + "/" + req->downloadFileName() : "";
        auto p = new QProcess(&win);
        p->setStandardOutputFile(QProcess::nullDevice());
        p->setStandardErrorFile(QProcess::nullDevice());
        QObject::connect(p, &QProcess::finished, &win, [p, key, unheard, &win](int code, QProcess::ExitStatus exit) {
            if ((code || exit != QProcess::NormalExit) && !unheard->contains(key)) {
                unheard->insert(key);
                win.status->setText(win.status->text() + "  (no shell: not in SIPHON)");
            }
            p->deleteLater();
        });
        QObject::connect(p, &QProcess::errorOccurred, &win, [p, key, unheard](QProcess::ProcessError e) {
            if (e == QProcess::FailedToStart) { unheard->insert(key); p->deleteLater(); }
        });
        p->start("qs", {"-p", shell, "ipc", "call", "download", "report", key, req->downloadFileName(), req->url().toString(),
                        QString::number(pct, 'f', 3), text, state, path});
    };
    QObject::connect(profile, &QWebEngineProfile::downloadRequested, &win, [&](QWebEngineDownloadRequest* req) {
        req->setDownloadDirectory(downloads);
        req->accept();
        QString key = QString(APP ":%1-%2").arg(getpid()).arg(++counter);
        win.status->setText("downloading " + req->downloadFileName() + " …");
        auto last = std::make_shared<qint64>(0);
        tellSiphon(key, req, "running");
        QObject::connect(req, &QWebEngineDownloadRequest::receivedBytesChanged, &win, [=] {
            qint64 now = QDateTime::currentMSecsSinceEpoch();
            if (now - *last > 1000) { *last = now; tellSiphon(key, req, "running"); }
        });
        QObject::connect(req, &QWebEngineDownloadRequest::isFinishedChanged, &win, [=, &win] {
            auto state = req->state();
            if (state == QWebEngineDownloadRequest::DownloadCompleted) {
                QString name = req->downloadFileName(), where = downloads;
                where.replace(QDir::homePath(), "~");
                win.status->setText("saved " + where + "/" + name);
                QProcess::startDetached("notify-send", {"-a", "TRAWL", "-i", "folder-download", "DOWNLOADED", name});
                tellSiphon(key, req, "done");
            } else {
                tellSiphon(key, req, state == QWebEngineDownloadRequest::DownloadCancelled ? "cancelled" : "failed");
            }
        });
    });

    // one instance: later calls arrive here
    QLocalServer server;
    QLocalServer::removeServer(socketPath());
    server.setSocketOptions(QLocalServer::UserAccessOption);
    server.listen(socketPath());
    auto handle = [&win](const QStringList& cmd) {
        if (cmd.contains("--hide")) win.hide();
        else if (cmd.contains("--toggle")) { if (win.isVisible() && win.isActiveWindow()) win.hide(); else win.present(); }
        else if (cmd.contains("--open")) {
            QString text = QStringList(cmd.mid(cmd.indexOf("--open") + 1)).join(" ").trimmed();
            if (!text.isEmpty()) win.newTab(toUrl(text), true);    // the menu entry starts it with an empty %u: it just comes forward
            win.present();
        } else win.present();
    };
    QObject::connect(&server, &QLocalServer::newConnection, &win, [&] {
        QLocalSocket* c = server.nextPendingConnection();
        QObject::connect(c, &QLocalSocket::readyRead, &win, [c, handle, &win] {
            QJsonDocument d = QJsonDocument::fromJson(c->readAll());
            if (!d.isArray()) { win.present(); return; }
            QStringList cmd;
            for (auto v : d.array()) cmd << v.toString();
            handle(cmd);
        });
    });
    handle(args.isEmpty() ? QStringList{"--show"} : args);
    if (!qEnvironmentVariableIsEmpty("DRAGNET_SELFTEST")) QTimer::singleShot(qEnvironmentVariableIntValue("DRAGNET_SELFTEST"), &app, &QApplication::quit);
    if (!qEnvironmentVariableIsEmpty("TRAWL_SELFTEST")) QTimer::singleShot(qEnvironmentVariableIntValue("TRAWL_SELFTEST"), &app, &QApplication::quit);
    int code = app.exec();
    server.close();
    return code;
}
