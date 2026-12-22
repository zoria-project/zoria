// window.hpp — a window of TRAWL: the row at the top, the tabs at its side (or above), the page, and what opens over it:
// the field under Ctrl+L, the page's own panel, the questions a page asks, the drawer with the history and the rest.
#pragma once
#include "bring.hpp"
#include "browser.hpp"
#include "instruments.hpp"
#include "passwords.hpp"
#include "rows.hpp"
#include "reader.hpp"
#include "tabtree.hpp"

#include <QAbstractListModel>
#include <QElapsedTimer>
#include <QApplication>
#include <QAuthenticator>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QDialogButtonBox>
#include <QDrag>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMenu>
#include <QPrintDialog>
#include <QPrinter>
#include <QProgressBar>
#include <QScreen>
#include <QShortcut>
#include <QSplitter>
#include <QSslCertificate>
#include <QStackedWidget>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWebEngineCertificateError>
#include <QWebEngineContextMenuRequest>
#include <QWebEngineDesktopMediaRequest>
#include <QWebEngineFileSystemAccessRequest>
#include <QWebEngineFindTextResult>
#include <QWebEngineFullScreenRequest>
#include <QWebEngineHistory>
#include <QWebEngineNewWindowRequest>
#include <QWebEnginePage>
#include <QWebEnginePermission>
#include <QWebEngineView>
#include <QWindow>

class Window;

class Page : public QWebEnginePage {
public:
    int stopped = 0, asked = 0, took = 0;                      // requests of this page: those the ad blocker stopped, and all; ms until it was there
    QElapsedTimer clock;
    QUrl going;                                                // where it is on its way to, before the engine says it is there
    Page(QWebEngineProfile* profile, Window* win, Tab* tab, QObject* parent);
protected:
    bool acceptNavigationRequest(const QUrl& url, NavigationType type, bool mainFrame) override;
    void javaScriptConsoleMessage(JavaScriptConsoleMessageLevel, const QString&, int, const QString&) override {}     // the tools show them
private:
    Window* win;
    Tab* tab;
};

class View : public QWebEngineView {
public:
    Window* win;
    Tab* tab;
    View(Window* w, Tab* t) : win(w), tab(t) {}
    Page* own() const { return static_cast<Page*>(page()); }
protected:
    void contextMenuEvent(QContextMenuEvent* e) override;
};

// the address as the row shows it: the host bright, the rest of it faint
class AddressBox : public QWidget {
public:
    QUrl url;
    bool bad = false;                                          // a certificate the user let pass
    QString warn, chip, note;                                        // at the right: the year of an old copy, framed; or a word about the page
    std::function<void()> onPress, onChip;
    explicit AddressBox(QWidget* parent = nullptr) : QWidget(parent) {
        setCursor(Qt::IBeamCursor);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setMinimumWidth(120);
    }
    QSize sizeHint() const override { return {300, QFontMetrics(font()).height() + 12}; }
    void show(const QUrl& u, bool certBad, const QString& said = {}) {
        url = u, bad = certBad, note = said, chip.clear();
        warn = lockWord(u, certBad);                             // of the server that is really spoken to
        if (auto c = Years::copyAt(u)) url = c->page, chip = c->moment.left(4);      // a copy goes by the address of its page, and its year is always there
        setToolTip(plainTip(shownUrl(u).left(300)));
        update();
    }
    QRect chipRect() const { return chip.isEmpty() ? QRect() : QRect(width() - 8 - QFontMetrics(font()).horizontalAdvance(chip) - 16, 4, QFontMetrics(font()).horizontalAdvance(chip) + 16, height() - 8); }
    static QString lockWord(const QUrl& u, bool bad) {
        if (bad) return "not safe";
        if (u.scheme() == "gopher") return "not encrypted";
        return u.scheme() == "http" && !u.host().endsWith("localhost") && !u.host().startsWith("127.") ? "not encrypted" : QString();
    }
protected:
    void mousePressEvent(QMouseEvent* e) override {
        if (e->button() != Qt::LeftButton) return;
        if (chipRect().contains(e->pos()) && onChip) onChip(); else if (onPress) onPress();
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setPen(QColor(T.lineDim));
        p.setBrush(QColor(T.bgAlt));
        int r = std::min(8, T.radius);
        p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), r, r);
        QFontMetrics fm(font());
        QRect in = rect().adjusted(10, 0, -10, 0);
        if (!chip.isEmpty()) {
            const QRect c = chipRect();
            p.setPen(QColor(T.line)), p.setBrush(Qt::NoBrush), p.drawRect(c.adjusted(0, 0, -1, -1));
            p.setPen(QColor(T.fg)), p.drawText(c, Qt::AlignCenter, chip);
            in.setRight(c.left() - 10);
        } else if (!note.isEmpty() && fm.horizontalAdvance(note) < in.width() / 2) {
            p.setPen(QColor(T.fgDim)), p.drawText(in, Qt::AlignVCenter | Qt::AlignRight, note);
            in.setRight(in.right() - fm.horizontalAdvance(note) - 10);
        }
        auto put = [&](const QString& s, const QString& colour) {
            p.setPen(QColor(colour));
            QString t = fm.elidedText(s, Qt::ElideRight, in.width());
            p.drawText(in, Qt::AlignVCenter | Qt::AlignLeft, t);
            in.setLeft(in.left() + fm.horizontalAdvance(t));
        };
        QString full = shownUrl(url);
        if (full.isEmpty()) { put("search or address   ^L", T.fgFaint); return; }
        QString h = shownHost(url);
        if (!warn.isEmpty()) put(warn + "  ", bad ? T.critical : T.amber);
        int at = h.isEmpty() ? -1 : int(full.indexOf(h));
        if (at < 0) { put(full, T.fg); return; }
        QString rest = full.mid(at + h.size());
        if (smallnet::ours(url)) put(url.scheme() + "://", T.fgDim);      // not the web: that is said
        put(h.startsWith("www.") ? h.mid(4) : h, T.fg);
        if (rest != "/") put(rest, T.fgDim);
    }
};

struct Command { QString name, keys; std::function<void()> run; bool menu = false; };
struct Notice { Tab* tab; QString text; QList<QPair<QString, std::function<void()>>> choices; std::function<void()> dropped; };
struct Closed { QUrl url; QString title; QByteArray past; bool pinned; };

class Window : public QMainWindow {
public:
    static constexpr int EDGE = 5;
    static inline QList<Window*> all;

    Browser* b;
    std::shared_ptr<QWebEngineProfile> priv;                   // set in a private window
    QWebEngineProfile* profile;

    QWidget *frame, *nav, *mid, *noticeBar, *findBar, *pinRow, *side;
    QHBoxLayout *noticeRow, *pins;
    AddressBox* address;
    QToolButton *reloadBtn, *markBtn, *shieldBtn, *downBtn, *backBtn, *forwardBtn, *sideBtn;
    QLabel *noticeText, *findCount, *toast, *title;
    QLineEdit* find;
    QProgressBar* progress;
    Trawler* trawler;
    StatusLine* status;
    Years* years;
    QFrame* papers;                                            // how the text of reading mode looks, at its corner
    QTimer statusTimer;
    QStackedWidget *stack, *stack2;                            // the page, and the one beside it
    QSplitter* pair;
    Tab *left = nullptr, *right = nullptr;                     // two tabs shown side by side, whichever of them is in front
    QSplitter *split, *upright;
    TabTree* tree;
    QTabBar* strip;                                            // the tabs above, when they are wanted there
    QWidget* stripRow;
    QWebEngineView* tools = nullptr;
    Tab* toolsOf = nullptr;

    QWidget* veil;                                             // the field under Ctrl+L, over the page
    QFrame* box;
    QLineEdit* field;
    Rows* offers;
    bool untouched = false, inNewTab = false;

    QFrame* sitePanel;
    Rows* siteRows;

    QFrame* drawer;
    QLabel* drawerTitle;
    QLineEdit* drawerFind;
    Rows* drawerRows;
    QString drawerPage, sure;                                  // sure: a deletion pressed once

    QList<Tab*> pinned;
    qint64 looks = 0;                                          // counts the changes of tab: which was in front last
    Tab* now = nullptr;
    QList<Notice> notices;
    QList<Closed> closed;
    QList<Command> commands;
    QSet<QByteArray> passed;                                   // certificates let pass, until TRAWL ends
    static inline QSet<QString> passedHosts;                   // of every window: the engine asks once for all of them
    Passwords* passwords;                                      // the list under a sign-in field
    QMap<QString, bool> onceAllowed;                           // "origin kind": answered for as long as the window lives
    QShortcut* escape;
    bool stripSync = false, chromeHidden = false, ending = false, edgeCursor = false;
    QTimer toastTimer, sessionTimer, sleeper;
    std::function<void()> saveSession;                         // every window's tabs, written down

    explicit Window(Browser* browser, bool isPrivate = false) : b(browser) {
        if (isPrivate) priv = b->privateProfile();
        profile = priv ? priv.get() : b->profile;
        all << this;
        setWindowTitle("TRAWL");
        setWindowFlag(Qt::FramelessWindowHint, true);
        setMinimumSize(520, 360);
        build();
        passwords = new Passwords(frame);
        passwords->distrusted = [](const QUrl& u) { return passedHosts.contains(u.host()); };
        passwords->tell = [this](const QString& s) { tell(s); };
        passwords->offers = !priv;
        passwords->question = [this](QWebEngineView* v, const QString& s, const Passwords::Choices& c, std::function<void()> dropped) { if (Tab* t = static_cast<View*>(v)->tab) ask({t, s, c, dropped}); };
        passwords->withdraw = [this](QWebEngineView* v, const QString& s) {
            notices.removeIf([&](const Notice& n) { return n.tab == static_cast<View*>(v)->tab && n.text == s; });
            showNotice();
        };
        makeCommands();
        qApp->installEventFilter(this);
        toastTimer.setSingleShot(true);
        connect(&toastTimer, &QTimer::timeout, this, [this] { toast->hide(); });
        sessionTimer.setSingleShot(true), sessionTimer.setInterval(2500);
        connect(&sessionTimer, &QTimer::timeout, this, [this] { if (saveSession) saveSession(); });
        connect(&sleeper, &QTimer::timeout, this, [this] { putToSleep(qint64(S.number("sleepMinutes", 30)) * 60); });
        sleeper.start(60000);
        layoutTabs();
        snug();
    }
    // the ad blocker stopped something a page wanted
    static inline int stoppedNow = 0;                          // since the last writing down; private windows are not counted
    static void countStopped(const QUrl& page) {
        for (Window* w : all) for (Tab* t : w->tabs()) {
            if (!t->view || t->view->own()->going.adjusted(QUrl::RemoveFragment) != page.adjusted(QUrl::RemoveFragment)) continue;
            t->view->own()->stopped++;
            if (!w->priv) stoppedNow++;
            if (t == w->now) w->shieldLooks();
        }
    }
    static void countAsked(const QUrl& page) {
        for (Window* w : all) for (Tab* t : w->tabs()) {
            if (!t->view || !t->loading || t->view->own()->going.adjusted(QUrl::RemoveFragment) != page.adjusted(QUrl::RemoveFragment)) continue;
            t->view->own()->asked++;
            if (t == w->now && !w->statusTimer.isActive()) w->statusTimer.start();
        }
    }
    // how many were stopped in the last seven days, a number a day and nothing else
    static int stoppedThisWeek(bool write = false) {
        QJsonObject days = S.o.value("stoppedDays").toObject(), kept;
        const QString today = QDate::currentDate().toString(Qt::ISODate), oldest = QDate::currentDate().addDays(-6).toString(Qt::ISODate);
        if (write && stoppedNow) days[today] = days.value(today).toInt() + stoppedNow, stoppedNow = 0;
        int n = stoppedNow;
        for (auto it = days.begin(); it != days.end(); ++it) if (it.key() >= oldest) kept[it.key()] = it.value(), n += it.value().toInt();
        if (write && kept != S.o.value("stoppedDays").toObject()) S.set("stoppedDays", kept);
        return n;
    }
    ~Window() override {
        ending = true;
        all.removeAll(this);
        qApp->removeEventFilter(this);
        if (edgeCursor) QGuiApplication::restoreOverrideCursor();
        passwords->hide();                                      // a page on its way out still answers what it was asked: to nobody
        delete tools;
        for (Tab* t : tabs()) { delete t->view; delete t; }     // the pages go before their profile
        delete passwords;
    }

    // ================================================================ building
    template <class F> QToolButton* button(const QString& text, const QString& tip, F fn) {
        auto* t = new QToolButton;
        t->setText(text);
        t->setToolTip(plainTip(tip));
        t->setCursor(Qt::PointingHandCursor);
        t->setFocusPolicy(Qt::NoFocus);
        connect(t, &QToolButton::clicked, this, fn);
        return t;
    }
    // as wide as what it says, no wider
    static void say(QToolButton* t, const QString& text) {
        t->setText(text);
        t->ensurePolished();
        t->setFixedWidth(QFontMetrics(t->font()).horizontalAdvance(text) + 20);
    }
    void snug() { for (auto* t : nav->findChildren<QToolButton*>()) say(t, t->text()); }
    static QHBoxLayout* rowIn(QWidget* w, int l, int t, int r, int bot, int gap) {
        auto* h = new QHBoxLayout(w);
        h->setContentsMargins(l, t, r, bot);
        h->setSpacing(gap);
        return h;
    }
    void build() {
        frame = new QWidget;
        frame->setObjectName("frame");
        setCentralWidget(frame);
        auto* col = new QVBoxLayout(frame);
        col->setContentsMargins(1, 1, 1, 1);
        col->setSpacing(0);

        nav = new QWidget;
        nav->setObjectName(priv ? "privatebar" : "bar");
        auto* n = rowIn(nav, 8, 5, 6, 5, 3);
        title = new QLabel(priv ? "// TRAWL · private" : "// TRAWL");
        title->setObjectName("title");
        n->addWidget(title);
        n->addWidget(sideBtn = button("◧", "tabs at the side  F9", [this] { toggleSide(); }));
        n->addWidget(backBtn = button("‹", "back  Alt+←", [this] { if (view()) view()->back(); }));
        n->addWidget(forwardBtn = button("›", "forward  Alt+→", [this] { if (view()) view()->forward(); }));
        backBtn->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(backBtn, &QWidget::customContextMenuRequested, this, [this] { pastMenu(); });
        n->addWidget(reloadBtn = button("↻", "reload  ^R", [this] { if (!view()) return; if (now->loading) view()->stop(); else view()->reload(); }));
        n->addWidget(address = new AddressBox, 1);
        address->onPress = [this] { openField(true); };
        address->onChip = [this] { toggleYears(); };
        n->addWidget(markBtn = button("☆", "bookmark  ^D", [this] { bookmark(); }));
        n->addWidget(shieldBtn = button("▣", "this page: what was stopped, permissions, data", [this] { toggleSitePanel(); }));
        n->addWidget(downBtn = button("⇣", "downloads  ^J", [this] { toggleDrawer("downloads"); }));
        QToolButton* menuBtn = button("≡", "menu", [] {});
        connect(menuBtn, &QToolButton::clicked, this, [this, menuBtn] { mainMenu(menuBtn->mapToGlobal(QPoint(menuBtn->width(), menuBtn->height()))); });
        n->addWidget(menuBtn);
        n->addWidget(trawler = new Trawler);
        trawler->onPress = [this] { go(QUrl(HOME_URL)); };
        n->addWidget(button("—", priv ? "minimise" : "hide: the tabs stay as they are", [this] { if (priv) showMinimized(); else hide(); }));
        n->addWidget(button("×", "close the window  ^⇧W", [this] { close(); }));

        stripRow = new QWidget;
        stripRow->setObjectName(priv ? "privatebar" : "bar");
        auto* sr = rowIn(stripRow, 6, 4, 6, 0, 4);
        strip = new QTabBar;
        strip->setExpanding(false), strip->setDocumentMode(true), strip->setElideMode(Qt::ElideRight), strip->setTabsClosable(false), strip->setFocusPolicy(Qt::NoFocus), strip->setDrawBase(false);
        strip->setIconSize({16, 16});
        connect(strip, &QTabBar::currentChanged, this, [this](int i) { if (!stripSync) if (Tab* t = tabs().value(i)) select(t); });
        sr->addWidget(strip, 1);
        sr->addWidget(button("+", "new tab  ^T", [this] { newTabHere(); }));
        col->addWidget(stripRow);
        col->addWidget(nav);

        progress = new QProgressBar;
        progress->setTextVisible(false), progress->setRange(0, 100), progress->setFixedHeight(2);
        col->addWidget(progress);
        progress->hide();

        split = new QSplitter(Qt::Horizontal);
        split->setChildrenCollapsible(false);
        split->setHandleWidth(1);
        col->addWidget(split, 1);

        side = new QWidget;
        side->setObjectName("side");
        side->setMinimumWidth(150);
        auto* sc = new QVBoxLayout(side);
        sc->setContentsMargins(0, 8, 0, 6);
        sc->setSpacing(0);
        pinRow = new QWidget;
        pins = rowIn(pinRow, 12, 0, 12, 8, 6);
        pins->addStretch(1);
        pinRow->hide();
        sc->addWidget(pinRow);
        tree = new TabTree;
        tree->onPick = [this](Tab* t) { select(t); };
        tree->onClose = [this](Tab* t) { closeTab(t); };
        tree->onMute = [this](Tab* t) { mute(t); };
        tree->onChanged = [this] { tabsChanged(); };
        tree->onMenu = [this](QTreeWidgetItem* i, QPoint p) { treeMenu(i, p); };
        sc->addWidget(tree, 1);
        auto* low = new Rows;
        std::vector<Row> lowRows(2);
        lowRows[0].text = "new tab", lowRows[0].glyph = "+", lowRows[0].right = "^T", lowRows[0].run = [this] { newTabHere(); };
        lowRows[1].text = "bring back a closed one", lowRows[1].glyph = "↶", lowRows[1].right = "^⇧T", lowRows[1].run = [this] { reopen(); };
        low->set(lowRows);
        low->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        low->setFixedHeight(low->allHeight() + 2);
        sc->addWidget(low);
        split->addWidget(side);

        mid = new QWidget;
        auto* mc = new QVBoxLayout(mid);
        mc->setContentsMargins(0, 0, 0, 0);
        mc->setSpacing(0);
        noticeBar = new QWidget;
        noticeBar->setObjectName("notice");
        noticeRow = rowIn(noticeBar, 14, 8, 10, 8, 8);
        noticeText = new QLabel;
        noticeText->setTextFormat(Qt::PlainText);
        noticeText->setWordWrap(true);
        noticeRow->addWidget(noticeText, 1);
        noticeBar->hide();
        mc->addWidget(noticeBar);
        upright = new QSplitter(Qt::Vertical);
        upright->setHandleWidth(1);
        stack = new QStackedWidget;
        pair = new QSplitter(Qt::Horizontal);
        pair->setObjectName("pair");
        pair->setHandleWidth(3);
        pair->setChildrenCollapsible(false);
        stack2 = new QStackedWidget;
        pair->addWidget(stack);
        pair->addWidget(stack2);
        stack2->hide();
        upright->addWidget(pair);
        mc->addWidget(upright, 1);
        findBar = new QWidget;
        findBar->setObjectName("findbar");
        auto* fr = rowIn(findBar, 10, 5, 6, 5, 4);
        find = new QLineEdit;
        find->setPlaceholderText("find on the page");
        find->setMaximumWidth(360);
        findCount = new QLabel;
        findCount->setObjectName("dim");
        connect(find, &QLineEdit::textChanged, this, [this] { findNext(false); });
        fr->addWidget(find, 1);
        fr->addWidget(findCount);
        fr->addStretch(1);
        fr->addWidget(button("‹", "the one before  ⇧Enter", [this] { findNext(true); }));
        fr->addWidget(button("›", "the next one  Enter", [this] { findNext(false); }));
        fr->addWidget(button("×", "Esc", [this] { closeFind(); }));
        findBar->hide();
        mc->addWidget(findBar);
        split->addWidget(mid);

        drawer = new QFrame;
        drawer->setObjectName("drawer");
        drawer->setMinimumWidth(260);
        auto* dc = new QVBoxLayout(drawer);
        dc->setContentsMargins(0, 6, 0, 0);
        dc->setSpacing(6);
        auto* dh = new QHBoxLayout;
        dh->setContentsMargins(14, 0, 6, 0);
        drawerTitle = new QLabel;
        drawerTitle->setObjectName("title2");
        dh->addWidget(drawerTitle, 1);
        dh->addWidget(button("×", "Esc", [this] { closeDrawer(); }));
        dc->addLayout(dh);
        drawerFind = new QLineEdit;
        auto* df = new QHBoxLayout;
        df->setContentsMargins(12, 0, 12, 0);
        df->addWidget(drawerFind);
        dc->addLayout(df);
        connect(drawerFind, &QLineEdit::textChanged, this, [this] { fillDrawer(); });
        drawerRows = new Rows;
        dc->addWidget(drawerRows, 1);
        drawer->hide();
        split->addWidget(drawer);
        split->setStretchFactor(0, 0), split->setStretchFactor(1, 1), split->setStretchFactor(2, 0);
        split->setSizes({S.number("sideWidth", 248), 900, S.number("drawerWidth", 400)});
        connect(split, &QSplitter::splitterMoved, this, [this] {
            if (side->isVisible() && side->width() > 60) S.o["sideWidth"] = side->width();
            if (drawer->isVisible()) S.o["drawerWidth"] = drawer->width();
        });

        status = new StatusLine;
        status->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        status->onPress = [this] { toggleSitePanel(); };
        col->addWidget(status);
        statusTimer.setSingleShot(true), statusTimer.setInterval(120);
        connect(&statusTimer, &QTimer::timeout, this, [this] { statusLooks(); });
        years = new Years(mid);
        years->go = [this](const QUrl& u) { go(u); years->setFocus(); };
        papers = new QFrame(mid);
        papers->setObjectName("box");
        auto* pr = rowIn(papers, 3, 3, 3, 3, 2);
        for (auto& [key, name] : reader::LOOKS) {
            auto* t = button(name, "the look of reading mode", [this, key = QString(key)] { setPaper(key); });
            t->setCheckable(true), t->setProperty("look", key);
            pr->addWidget(t);
        }
        papers->hide();

        toast = new QLabel(mid);
        toast->setObjectName("toast");
        toast->setTextFormat(Qt::PlainText);
        toast->setAttribute(Qt::WA_TransparentForMouseEvents);
        toast->hide();

        veil = new QWidget(frame);
        veil->setObjectName("veil");
        veil->setAttribute(Qt::WA_StyledBackground);
        box = new QFrame(veil);
        box->setObjectName("box");
        auto* bc = new QVBoxLayout(box);
        bc->setContentsMargins(1, 1, 1, 6);
        bc->setSpacing(0);
        field = new QLineEdit;
        field->setObjectName("field");
        field->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        bc->addWidget(field);
        offers = new Rows;
        bc->addWidget(offers, 1);
        connect(field, &QLineEdit::textEdited, this, [this] { untouched = false; fillField(); });
        veil->hide();

        sitePanel = new QFrame(frame);
        sitePanel->setObjectName("box");
        auto* pc = new QVBoxLayout(sitePanel);
        pc->setContentsMargins(1, 6, 1, 6);
        siteRows = new Rows;
        siteRows->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        pc->addWidget(siteRows);
        sitePanel->hide();
    }

    void makeCommands() {
        auto page = [this](QWebEnginePage::WebAction a) { return [this, a] { if (view()) view()->page()->triggerAction(a); }; };
        commands = {
            {"new tab", "Ctrl+T", [this] { newTabHere(); }, true},
            {"new window", "Ctrl+N", [this] { newWindow(false)->newTab(QUrl(HOME_URL)); }, true},
            {"new private window", "Ctrl+Shift+N", [this] { newWindow(true)->newTab(QUrl(HOME_URL)); }, true},
            {"bring back the closed tab", "Ctrl+Shift+T", [this] { reopen(); }, true},
            {"close tab", "Ctrl+W", [this] { if (now) closeTab(now); }},
            {"close the other tabs", "", [this] { for (Tab* t : tabs()) if (t != now && !t->pinned) closeTab(t); }},
            {"duplicate tab", "", [this] { if (now) newTab(now->url, true, now); }},
            {"pin or unpin tab", "", [this] { if (now) pin(now, !now->pinned); }},
            {"two pages side by side, or one again", "Ctrl+Shift+E", [this] { togglePair(); }, true},
            {"mute or unmute tab", "Ctrl+M", [this] { if (now) mute(now); }},
            {"put the other tabs to sleep", "", [this] { putToSleep(0); }},
            {"—", "", {}, true},
            {"history", "Ctrl+H", [this] { toggleDrawer("history"); }, true},
            {"bookmarks", "Ctrl+Shift+O", [this] { toggleDrawer("bookmarks"); }, true},
            {"downloads", "Ctrl+J", [this] { toggleDrawer("downloads"); }, true},
            {"bookmark this page", "Ctrl+D", [this] { bookmark(); }},
            {"bring bookmarks and history over from another browser", "", [this] { openDrawer("another browser"); }},
            {"follow this site, or stop following", "", [this] { followHere(); }},
            {"feeds", "", [this] { toggleDrawer("feeds"); }, true},
            {"—", "", {}, true},
            {"find on the page", "Ctrl+F", [this] { openFind(); }, true},
            {"print", "Ctrl+P", [this] { print(); }, true},
            {"save the page as PDF", "Ctrl+Shift+P", [this] { savePdf(); }, true},
            {"save the page", "Ctrl+S", page(QWebEnginePage::SavePage), true},
            {"open a file", "Ctrl+O", [this] { QString f = QFileDialog::getOpenFileName(this, "Open"); if (!f.isEmpty()) go(QUrl::fromLocalFile(f)); }},
            {"—", "", {}, true},
            {"reading mode, or the page again", "Ctrl+Alt+R", [this] { read(); }, true},
            {"this page through the years", "Ctrl+Alt+Y", [this] { toggleYears(); }, true},
            {"dark page, here", "", [this] { darkHere(); }},
            {"larger", "Ctrl++", [this] { zoom(0.1); }},
            {"smaller", "Ctrl+-", [this] { zoom(-0.1); }},
            {"usual size", "Ctrl+0", [this] { setZoom(1.0); }},
            {"full screen", "F11", [this] { fullScreen(!isFullScreen()); }, true},
            {"tabs at the side: show or put away", "F9", [this] { toggleSide(); }, true},
            {"developer tools", "F12", [this] { toggleTools(); }, true},
            {"source of the page", "Ctrl+U", page(QWebEnginePage::ViewSource)},
            {"reload past the cache", "Ctrl+Shift+R", page(QWebEnginePage::ReloadAndBypassCache)},
            {"stop or let by the ads here", "", [this] { if (now) blockHere(!Browser::blocksOn(now->url.host())); }},
            {"settings", "Ctrl+,", [this] { toggleDrawer("settings"); }, true},
            {"close the window", "Ctrl+Shift+W", [this] { close(); }},
            {"quit", "Ctrl+Q", [this] { quit(); }, true},
        };
        for (const Command& c : commands) if (!c.keys.isEmpty()) sc({c.keys}, c.run);
        sc({"Ctrl+L", "Alt+D", "F6"}, [this] { openField(true); });
        sc({"Ctrl+K"}, [this] { openField(false); });
        sc({"Ctrl+="}, [this] { zoom(0.1); });
        sc({"Ctrl+R", "F5"}, [this] { if (view()) view()->reload(); });
        sc({"Alt+Left"}, [this] { if (view()) view()->back(); });
        sc({"Alt+Right"}, [this] { if (view()) view()->forward(); });
        sc({"Alt+Home"}, [this] { go(QUrl(HOME_URL)); });
        sc({"Ctrl+Tab", "Ctrl+PgDown"}, [this] { step(1); });
        sc({"Ctrl+Shift+Tab", "Ctrl+Shift+Backtab", "Ctrl+PgUp"}, [this] { step(-1); });
        sc({"Ctrl+Shift+I"}, [this] { toggleTools(); });
        for (int i = 1; i <= 9; i++) sc({QString("Ctrl+%1").arg(i)}, [this, i] { auto l = tabs(); if (Tab* t = i == 9 ? l.value(l.size() - 1) : l.value(i - 1)) select(t); });
        // Escape is the page's own key unless there is something of ours to close
        escape = new QShortcut(QKeySequence("Escape"), this);
        connect(escape, &QShortcut::activated, this, [this] { onEscape(); });
        escape->setEnabled(false);
    }
    template <class F> void sc(const QStringList& keys, F fn) {
        for (const QString& k : keys) { auto* s = new QShortcut(QKeySequence(k), this); connect(s, &QShortcut::activated, this, fn); }
    }
    void escapeWanted() {
        escape->setEnabled(!veil->isHidden() || !sitePanel->isHidden() || !drawer->isHidden() || !findBar->isHidden() || !years->isHidden() || isFullScreen() || (now && (now->loading || now->reading)));
    }
    void onEscape() {
        if (!veil->isHidden()) closeField();
        else if (!sitePanel->isHidden()) { sitePanel->hide(); escapeWanted(); }
        else if (!findBar->isHidden()) closeFind();
        else if (!drawer->isHidden()) closeDrawer();
        else if (!years->isHidden()) closeYears(true);
        else if (isFullScreen()) { if (view()) view()->page()->triggerAction(QWebEnginePage::ExitFullScreen); fullScreen(false); }
        else if (now && now->reading && !now->loading) read();
        else if (view()) view()->stop();
    }
    void read() {                                               // the text of the page alone, or the page again
        Tab* t = now;
        if (!t || !t->view) return;
        QPointer<View> v = t->view;
        if (t->reading) t->reading = false, applyDark(t);          // the page under it is dark again before it is seen
        v->page()->runJavaScript(reader::toggle(T, S.text("paper", "desktop")), QWebEngineScript::ApplicationWorld, [this, t, v](const QVariant& said) {
            if (!v || ending) return;
            t->reading = said.toString() == "on";
            applyDark(t);
            if (t == now) { escapeWanted(), paperLooks(); if (said.toString() == "none") tell("no longer text found on this page"); }
        });
    }

    // ================================================================ tabs
    QList<Tab*> tabs() const { return pinned + tree->tabs(); }
    View* view() const { return now ? now->view : nullptr; }

    Tab* newTab(const QUrl& url, bool focus = true, Tab* from = nullptr, bool load = true) {
        auto* t = new Tab;
        t->url = url;
        t->used = QDateTime::currentSecsSinceEpoch();
        QTreeWidgetItem* parent = from ? from->item : nullptr;
        tree->addTabItem(t, parent);
        if (!load || focus) wake(t, load);
        else if (load) wake(t, true);                           // opened behind: loads now, is looked at later
        if (focus) select(t);
        tabsChanged();
        return t;
    }
    void newTabHere() {                                         // beside the one in front, in its group
        QTreeWidgetItem *top = now ? now->item : nullptr, *group = nullptr;
        while (top && top->parent()) { if (TabTree::isGroup(top->parent())) { group = top->parent(); break; } top = top->parent(); }
        Tab* t = newTab(QUrl(HOME_URL));
        if (group) { tree->take(t->item); tree->place(t->item, group); tabsChanged(); }
        openField(false);
    }
    // the tab's page exists: made on the first look, so a start with sixty tabs loads one
    void wake(Tab* t, bool load = true) {
        if (t->view) return;
        auto* v = new View(this, t);
        t->view = v;
        t->asleep = false;
        auto* page = new Page(profile, this, t, v);
        v->setPage(page);
        applyDark(t);
        passwords->attach(v);
        connect(v, &QWebEngineView::titleChanged, this, [this, t](const QString& s) { t->title = s; if (!priv) b->history.retitle(t->url.toString(), s); tabLooks(t); });
        connect(v, &QWebEngineView::iconChanged, this, [this, t](const QIcon& i) { t->icon = i; tabLooks(t); });
        connect(v, &QWebEngineView::urlChanged, this, [this, t](const QUrl& u) { onUrl(t, u); });
        connect(v, &QWebEngineView::loadStarted, this, [this, t] { dropNotices(t); t->loading = true, t->reading = false; if (t == now) loaded = 0, paperLooks(); loadLooks(t); });
        connect(v, &QWebEngineView::loadProgress, this, [this, t](int p) { hideAds(t); if (t == now) loaded = p, progress->setValue(p), statusLooks(); });
        connect(v, &QWebEngineView::loadFinished, this, [this, t](bool ok) {
            t->loading = false;
            t->view->own()->took = int(t->view->own()->clock.isValid() ? t->view->own()->clock.elapsed() : 0);
            hideAds(t);
            loadLooks(t);
            if (ok && !priv) b->visited(t->url.toString(), t->view->title());
            siteZoom(t);
        });
        connect(page, &QWebEnginePage::linkHovered, this, [this](const QString& l) {
            if (!status->isHidden()) status->point(l.isEmpty() ? QString() : shownUrl(QUrl(l)));
            else if (l.isEmpty()) toast->hide();
            else tell(shownUrl(QUrl(l)), 0);
        });
        connect(page, &QWebEnginePage::fullScreenRequested, this, [this](QWebEngineFullScreenRequest r) { r.accept(); fullScreen(r.toggleOn()); });
        connect(page, &QWebEnginePage::recentlyAudibleChanged, this, [this, t](bool on) { t->sounding = on; tabLooks(t); });
        connect(page, &QWebEnginePage::audioMutedChanged, this, [this, t](bool on) { t->muted = on; tabLooks(t); });
        connect(page, &QWebEnginePage::lifecycleStateChanged, this, [this, t](QWebEnginePage::LifecycleState s) { t->asleep = s == QWebEnginePage::LifecycleState::Discarded; tabLooks(t); });
        connect(page, &QWebEnginePage::windowCloseRequested, this, [this, t] { removeTab(t); });
        connect(page, &QWebEnginePage::newWindowRequested, this, [this, t](QWebEngineNewWindowRequest& r) { onNewWindow(t, r); });
        connect(page, &QWebEnginePage::certificateError, this, [this, t](QWebEngineCertificateError e) { onCertificate(t, e); });
        connect(page, &QWebEnginePage::permissionRequested, this, [this, t](QWebEnginePermission p) { onPermission(t, p); });
        connect(page, &QWebEnginePage::desktopMediaRequested, this, [this, t](const QWebEngineDesktopMediaRequest& r) { onScreenWanted(t, r); });
        connect(page, &QWebEnginePage::fileSystemAccessRequested, this, [this, t](QWebEngineFileSystemAccessRequest r) {
            ask({t, shownHost(r.origin()) + (r.accessFlags() & QWebEngineFileSystemAccessRequest::Write ? " wants to change " : " wants to read ") + r.filePath().toLocalFile(),
                 {{"Allow", [r]() mutable { r.accept(); }}, {"No", [r]() mutable { r.reject(); }}}, [r]() mutable { r.reject(); }});
        });
        connect(page, &QWebEnginePage::authenticationRequired, this, [this](const QUrl& u, QAuthenticator* a) { signIn(shownHost(u), a); });
        connect(page, &QWebEnginePage::proxyAuthenticationRequired, this, [this](const QUrl&, QAuthenticator* a, const QString& host) { signIn("the proxy " + host, a); });
        connect(page, &QWebEnginePage::printRequested, this, [this, t] { if (t == now) print(); });
        connect(page, &QWebEnginePage::renderProcessTerminated, this, [this, t](QWebEnginePage::RenderProcessTerminationStatus s, int) {
            if (s == QWebEnginePage::NormalTerminationStatus || ending) return;
            t->loading = false;
            loadLooks(t);
            QPointer<View> v = t->view;
            ask({t, "This page stopped working.", {{"Load it again", [v] { if (v) v->reload(); }}}, {}});
        });
        (t == right ? stack2 : stack)->addWidget(v);
        if (!load) return;
        if (!t->past.isEmpty()) {
            QDataStream in(t->past);
            in >> *page->history();
            t->past.clear();
            if (page->history()->count()) return;
        }
        v->load(t->url.isEmpty() ? QUrl(HOME_URL) : t->url);
    }
    void select(Tab* t) {
        if (!t) return;
        passwords->hide();
        status->pointed.clear();
        if (now) now->used = QDateTime::currentSecsSinceEpoch();
        now = t;
        t->used = QDateTime::currentSecsSinceEpoch(), t->order = ++looks;
        wake(t);
        showPages();
        tree->current = t;
        tree->shown = together(t) ? (t == left ? right : left) : nullptr;
        if (t->item) tree->scrollToItem(t->item);
        placeTools();
        if (!findBar->isHidden()) closeFind();
        sitePanel->hide();
        if (veil->isHidden()) t->view->setFocus();
        showNotice();
        loadLooks(t);
        onUrlShown();
        tabsChanged();
    }
    // ---------------------------------------------------------------- two pages side by side
    bool together(Tab* t) const { return left && right && (t == left || t == right); }
    void showPages() {
        bool two = together(now);
        if (two) {
            wake(left), wake(right);
            if (stack2->indexOf(right->view) < 0) stack2->addWidget(right->view);
            if (stack->indexOf(left->view) < 0) stack->addWidget(left->view);
            stack->setCurrentWidget(left->view);
            stack2->setCurrentWidget(right->view);
        } else {
            if (stack->indexOf(now->view) < 0) stack->addWidget(now->view);
            stack->setCurrentWidget(now->view);
        }
        bool was = !stack2->isHidden();
        stack2->setVisible(two);
        if (two && !was) pair->setSizes({pair->width() / 2, pair->width() / 2});
    }
    void beside(Tab* t) {                                        // t to the right of the one in front
        if (!now || !t || t == now) return;
        if (left) apart();
        left = now, right = t;
        select(now);
    }
    void apart() {
        Tab* r = right;
        left = right = nullptr;
        stack2->hide();
        tree->shown = nullptr;
        if (r && r->view && stack2->indexOf(r->view) >= 0) { stack2->removeWidget(r->view); stack->addWidget(r->view); }
        if (now && now->view) showPages();
        tree->refresh();
    }
    void togglePair() {                                          // with the tab looked at before this one
        if (together(now)) { apart(); tabsChanged(); return; }
        Tab* other = nullptr;
        for (Tab* t : tabs()) if (t != now && (!other || t->order > other->order)) other = t;
        if (other) beside(other); else beside(newTab(QUrl(HOME_URL), false));
    }
    void step(int by) {
        auto l = tabs();
        if (l.size() < 2) return;
        select(l[(l.indexOf(now) + by + l.size()) % l.size()]);
    }
    // The page may ask to stay (a form half filled); asked a second time, or when it cannot answer, it goes.
    void closeTab(Tab* t) {
        if (!t->view || t->closing || t->asleep) { removeTab(t); return; }
        t->closing = true;
        t->view->page()->setLifecycleState(QWebEnginePage::LifecycleState::Active);
        QTimer::singleShot(4000, t->view, [t] { t->closing = false; });
        t->view->page()->triggerAction(QWebEnginePage::RequestClose);
    }
    void removeTab(Tab* t) {
        if (ending) return;
        dropNotices(t);
        if (t->url.toString() != HOME_URL && !t->url.isEmpty()) {
            Closed c{t->url, t->label(), pastOf(t), t->pinned};
            closed << c;
            if (closed.size() > 40) closed.removeFirst();
        }
        auto l = tabs();
        Tab* next = nullptr;
        if (t == now) {                                          // back to the page it came from, else the neighbour
            next = t->item ? TabTree::tabOf(t->item->parent()) : nullptr;
            int i = int(l.indexOf(t));
            if (!next) next = l.value(i + 1, i > 0 ? l.value(i - 1) : nullptr);
            now = nullptr, tree->current = nullptr;
        }
        if (toolsOf == t) closeTools();
        if (t->pinned) pinned.removeAll(t); else tree->drop(t);
        if (t == left || t == right) apart();
        passwords->hide();
        if (t->view) { stack->removeWidget(t->view); t->view->disconnect(this); t->view->page()->disconnect(this); t->view->tab = nullptr; t->view->deleteLater(); }
        QTimer::singleShot(0, this, [t] { delete t; });          // the page may still be on the way out of a call
        if (next) select(next);
        else if (!now) newTab(QUrl(HOME_URL));
        tabsChanged();
    }
    void reopen(int back = 0) {
        if (closed.size() <= back) { tell("nothing to bring back"); return; }
        Closed c = closed.takeAt(closed.size() - 1 - back);
        auto* t = new Tab;
        t->url = c.url, t->title = c.title, t->past = c.past;
        tree->addTabItem(t, nullptr);
        if (c.pinned) pin(t, true);
        select(t);
    }
    void pin(Tab* t, bool on) {
        if (t->pinned == on) return;
        if (on) { tree->drop(t); pinned << t; } else { pinned.removeAll(t); tree->addTabItem(t, nullptr, 0); }
        t->pinned = on;
        tabsChanged();
    }
    void mute(Tab* t) { if (t->view) t->view->page()->setAudioMuted(!t->view->page()->isAudioMuted()); }
    void putToSleep(qint64 unusedFor) {
        if (unusedFor <= 0 && S.number("sleepMinutes", 30) <= 0 && sender() == &sleeper) return;
        qint64 limit = QDateTime::currentSecsSinceEpoch() - unusedFor;
        for (Tab* t : tabs()) {
            if (t == now || !t->view || t->asleep || t->loading || t->used > limit || toolsOf == t) continue;
            auto* p = t->view->page();
            if (p->recommendedState() == QWebEnginePage::LifecycleState::Active) continue;       // it sounds, or is being shown to someone
            // a form begun, or a page another one opened and talks to, only stands still; the rest leaves the memory
            QPointer<View> v = t->view;
            p->runJavaScript("!window.opener&&![...document.querySelectorAll('input,textarea,[contenteditable]')].some(e=>e.isContentEditable||(e.type!='hidden'&&'defaultValue' in e&&e.value!==e.defaultValue))",
                             QWebEngineScript::ApplicationWorld, [this, v](const QVariant& free) {
                if (!v || !v->tab || v->tab == now || v->page()->isVisible()) return;
                v->page()->setLifecycleState(free.toBool() ? QWebEnginePage::LifecycleState::Discarded : QWebEnginePage::LifecycleState::Frozen);
            });
        }
    }

    // ---------------------------------------------------------------- how the tabs look
    void tabLooks(Tab* t) {
        if (ending) return;
        tree->refresh(t);
        if (t->pinned) buildPins();
        if (!stripRow->isHidden()) syncStrip();
        if (t == now) setWindowTitle(t->label() + (priv ? " — TRAWL (private)" : " — TRAWL"));
        if (!sessionTimer.isActive()) sessionTimer.start();
    }
    void loadLooks(Tab* t) {
        tree->refresh(t);
        if (t != now) return;
        progress->setVisible(t->loading && status->isHidden());      // the line at the foot has one of its own
        trawler->haul(t->loading);
        if (t->url.scheme() == "gemini") address->note = smallnet::words(t->url), address->update();      // also at a second visit to the same address
        say(reloadBtn, t->loading ? "✕" : "↻");
        shieldLooks();
        escapeWanted();
    }
    void tabsChanged() {
        if (ending) return;
        buildPins();
        if (!stripRow->isHidden()) syncStrip();
        if (now) tabLooks(now);
        tree->refresh();
        if (!sessionTimer.isActive()) sessionTimer.start();
    }
    void buildPins() {
        while (pins->count() > 1) { auto* i = pins->takeAt(0); i->widget()->hide(); i->widget()->deleteLater(); delete i; }
        int at = 0;
        for (Tab* t : pinned) {
            auto* p = button(t->icon.isNull() ? t->label().left(1).toUpper() : QString(), t->label() + (t->sounding ? "  ♪" : ""), [this, t] { select(t); });
            p->setObjectName("pin");
            p->setIcon(t->icon);
            p->setCheckable(true), p->setChecked(t == now);
            p->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            p->setMaximumWidth(60);
            p->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(p, &QWidget::customContextMenuRequested, this, [this, t, p](QPoint q) { tabMenu(t, p->mapToGlobal(q)); });
            pins->insertWidget(at++, p);
        }
        pinRow->setVisible(!pinned.isEmpty());
    }
    void syncStrip() {
        stripSync = true;
        auto l = tabs();
        while (strip->count() > l.size()) strip->removeTab(strip->count() - 1);
        while (strip->count() < l.size()) {
            int i = strip->addTab("");
            auto* x = new QToolButton;
            x->setText("×"), x->setObjectName("tabclose"), x->setCursor(Qt::PointingHandCursor), x->setFocusPolicy(Qt::NoFocus);
            connect(x, &QToolButton::clicked, this, [this, x] { for (int k = 0; k < strip->count(); k++) if (strip->tabButton(k, QTabBar::RightSide) == x) { if (Tab* t = tabs().value(k)) closeTab(t); return; } });
            strip->setTabButton(i, QTabBar::RightSide, x);
        }
        for (int i = 0; i < l.size(); i++) {
            QString s = (l[i]->sounding ? "♪ " : "") + l[i]->label();
            if (strip->tabText(i) != s) strip->setTabText(i, QString(s).replace("&", "&&"));
            strip->setTabIcon(i, l[i]->icon);
            strip->setTabToolTip(i, l[i]->label());
        }
        strip->setCurrentIndex(int(l.indexOf(now)));
        stripSync = false;
    }
    bool onTop() const { return S.text("tabs", "side") == "top"; }
    void layoutTabs() {
        bool top = onTop();
        stripRow->setVisible(top && !chromeHidden);
        side->setVisible(!top && !chromeHidden && S.on("sideOpen", true));
        sideBtn->setVisible(!top);
        status->setVisible(!chromeHidden && S.on("status", true));
        if (top) syncStrip();
    }
    void toggleSide() { if (onTop()) return; S.set("sideOpen", !S.on("sideOpen", true)); for (Window* w : all) w->layoutTabs(); }

    // ---------------------------------------------------------------- groups
    void toGroup(Tab* t, QTreeWidgetItem* group) {
        if (t->pinned) pin(t, false);
        tree->place(tree->take(t->item), group);
        tabsChanged();
    }
    QTreeWidgetItem* newGroup(Tab* t, const QString& name) {
        QTreeWidgetItem* g = tree->addGroup(name);
        if (t) toGroup(t, g);
        return g;
    }
    QString askName(const QString& what, const QString& old = {}) {
        QInputDialog d(this);
        d.setWindowTitle(what), d.setLabelText(what), d.setTextValue(old);
        return d.exec() == QDialog::Accepted ? d.textValue().trimmed() : QString();
    }
    void treeMenu(QTreeWidgetItem* i, QPoint at) {
        if (Tab* t = TabTree::tabOf(i)) { tabMenu(t, at); return; }
        QMenu m(this);
        if (!i) {
            m.addAction("new tab", this, [this] { newTabHere(); });
            m.addAction("new group…", this, [this] { QString n = askName("Name of the group"); if (!n.isEmpty()) newGroup(nullptr, n), tabsChanged(); });
        } else {
            m.addAction("new tab in it", this, [this, i] { Tab* t = newTab(QUrl(HOME_URL)); toGroup(t, i); openField(false); });
            m.addAction("rename…", this, [this, i] { QString n = askName("Name of the group", i->text(0)); if (!n.isEmpty()) i->setText(0, n); });
            m.addAction("take the group apart", this, [this, i] { tree->lift(i); delete tree->take(i); tabsChanged(); });
            m.addAction("close its tabs", this, [this, i] {
                QList<Tab*> in;
                std::function<void(QTreeWidgetItem*)> walk = [&](QTreeWidgetItem* x) { for (int k = 0; k < x->childCount(); k++) { if (Tab* t = TabTree::tabOf(x->child(k))) in << t; walk(x->child(k)); } };
                walk(i);
                for (Tab* t : in) closeTab(t);
                if (i->childCount() == 0) { delete tree->take(i); tabsChanged(); }
            });
        }
        m.exec(at);
    }
    void tabMenu(Tab* t, QPoint at) {
        QMenu m(this);
        m.addAction("reload", this, [this, t] { if (t->view) t->view->reload(); else select(t); });
        m.addAction("duplicate", this, [this, t] { newTab(t->url, true, t); });
        m.addAction(t->pinned ? "unpin" : "pin", this, [this, t] { pin(t, !t->pinned); });
        if (t != now) m.addAction("show beside this page", this, [this, t] { beside(t); });
        else if (together(t)) m.addAction("one page again", this, [this] { togglePair(); });
        if (t->view) m.addAction(t->muted ? "unmute" : "mute", this, [this, t] { mute(t); });
        QMenu* g = m.addMenu("move to group");
        for (auto* i : tree->groups()) g->addAction(i->text(0), this, [this, t, i] { toGroup(t, i); });
        if (t->item && t->item->parent()) g->addAction("none", this, [this, t] { tree->place(tree->take(t->item), nullptr); tabsChanged(); });
        g->addSeparator();
        g->addAction("new group…", this, [this, t] { QString n = askName("Name of the group"); if (!n.isEmpty()) newGroup(t, n); });
        m.addSeparator();
        m.addAction("copy the address", this, [t] { QGuiApplication::clipboard()->setText(t->url.toString(QUrl::FullyEncoded)); });
        m.addSeparator();
        m.addAction("close", this, [this, t] { closeTab(t); });
        if (t->item) m.addAction("close the ones below", this, [this, t] { auto l = tree->tabs(); for (int i = int(l.indexOf(t)) + 1; i < l.size(); i++) closeTab(l[i]); });
        m.exec(at);
    }

    // ================================================================ going somewhere
    void go(const QUrl& url) {
        if (!now) { newTab(url); return; }
        wake(now, false);
        now->view->load(url);
        now->view->setFocus();
    }
    void navigate(const QString& text) { go(QUrl(toUrl(text))); }
    void onUrl(Tab* t, const QUrl& u) {
        if (t->reading && u.adjusted(QUrl::RemoveFragment) != t->url.adjusted(QUrl::RemoveFragment)) {   // another page, also one that only changed itself
            t->reading = false;
            t->view->page()->runJavaScript(reader::close(), QWebEngineScript::ApplicationWorld);
            if (t == now) escapeWanted(), paperLooks();
        }
        t->url = u;
        hideAds(t);
        applyDark(t);
        if (t == now) onUrlShown();
        tabLooks(t);
    }
    void hideAds(Tab* t) {                                       // done once for a document, however often it is asked for
        QString s = b->pageScript(t->view->page()->url());
        if (!s.isEmpty()) t->view->page()->runJavaScript(s, QWebEngineScript::ApplicationWorld);
    }
    void onUrlShown() {
        if (!years->isHidden()) {                               // it stays for the copies of its page, and goes with any other
            if (auto c = Years::copyAt(now->url); c && !now->url.isEmpty()) years->mark(c->moment);
            else if (now->url != years->page) years->hide(), escapeWanted();
            else years->mark({});
        }
        address->show(now->url, passedHosts.contains(now->url.host()) && now->url.scheme() == "https", now->url.scheme() == "gemini" ? smallnet::words(now->url) : QString());
        bool marked = false;
        QString u = now->url.toString();
        for (auto& [m, t] : loadBookmarks()) if (m == u) marked = true;
        say(markBtn, marked ? "★" : "☆");
        if (auto* v = view()) backBtn->setEnabled(v->history()->canGoBack()), forwardBtn->setEnabled(v->history()->canGoForward());
        shieldLooks();
    }
    void statusLooks() {
        if (!now || status->isHidden()) return;
        const QUrl& u = now->url;
        QList<StatusLine::Cell> c;
        const QString week = QString("▣ %L1 stopped this week").arg(stoppedThisWeek());
        if (u.isEmpty() || u.scheme() == APP) {
            c = {{now->loading ? "on the way" : "ready", true}};
            if (!priv) c << StatusLine::Cell{week};
            c << StatusLine::Cell{port::moonWords()};
        } else {
            Page* p = now->view ? now->view->own() : nullptr;
            const auto copy = Years::copyAt(u);
            c << StatusLine::Cell{u.host().isEmpty() ? u.scheme() : shownHost(u), true};
            if (copy) c << StatusLine::Cell{"a copy of " + shownHost(copy->page) + " from " + copy->moment.left(4)};
            if (now->loading) c << StatusLine::Cell{p && p->asked ? QString("%L1 things asked for").arg(p->asked) : QString("on the way"), false, loaded};
            else if (now->asleep) c << StatusLine::Cell{"asleep"};
            else if (p && p->asked) c << StatusLine::Cell{QString("%L1 things").arg(p->asked)};
            if (!Browser::blocksOn(u.host())) c << StatusLine::Cell{"ads let by"};
            else if (p && p->stopped) c << StatusLine::Cell{QString("▣ %L1 stopped").arg(p->stopped)};
            const QString warn = AddressBox::lockWord(u, passedHosts.contains(u.host()) && u.scheme() == "https");
            c << StatusLine::Cell{!warn.isEmpty() ? warn : u.scheme() == "https" || u.scheme() == "gemini" ? QString("encrypted") : QString("this machine")};
            if (!now->loading && p && p->took) c << StatusLine::Cell{QString("%1 s").arg(p->took / 1000.0, 0, 'f', 1)};
        }
        status->show(c);
    }
    int loaded = 0;                                            // of the page in front, in a hundred
    void toggleYears() {
        if (!years->isHidden()) { closeYears(false); return; }
        const auto copy = now ? Years::copyAt(now->url) : std::nullopt;
        if (!now || !Years::may(copy ? copy->page : now->url)) { tell("only a public page has earlier copies"); return; }
        years->open(now->url);
        placeOver(), escapeWanted();
    }
    void closeYears(bool today) {
        years->hide();
        if (today && now && Years::copyAt(now->url)) go(years->page);
        if (view()) view()->setFocus();
        escapeWanted();
    }
    void paperLooks() {
        papers->setVisible(now && now->reading);
        for (auto* t : papers->findChildren<QToolButton*>()) t->setChecked(t->property("look").toString() == S.text("paper", "desktop"));
        if (!papers->isHidden()) papers->raise(), placeOver();
    }
    void setPaper(const QString& look) {
        S.set("paper", look);
        for (Window* w : all) {
            for (Tab* t : w->tabs()) if (t->reading && t->view) t->view->page()->runJavaScript(reader::relook(T, look), QWebEngineScript::ApplicationWorld);
            w->paperLooks();
        }
    }
    void shieldLooks() {
        if (!now) return;
        statusLooks();
        bool on = Browser::blocksOn(now->url.host());
        int n = now->view ? now->view->own()->stopped : 0;
        say(shieldBtn, !on ? "▢" : n ? QString("▣ %1").arg(n) : QString("▣"));
        if (auto* v = view()) backBtn->setEnabled(v->history()->canGoBack()), forwardBtn->setEnabled(v->history()->canGoForward());
    }
    void pastMenu() {
        if (!view()) return;
        QMenu m(this);
        auto back = view()->history()->backItems(15);
        for (int i = int(back.size()) - 1; i >= 0; i--) {
            QWebEngineHistoryItem to = back[i];
            QString name = to.title().isEmpty() ? shownUrl(to.url()) : to.title();
            m.addAction(name.left(70).replace("&", "&&"), this, [this, to] { if (view()) view()->history()->goToItem(to); });
        }
        m.exec(backBtn->mapToGlobal(QPoint(0, backBtn->height())));
    }
    Window* newWindow(bool isPrivate) {
        auto* w = new Window(b, isPrivate);
        w->saveSession = saveSession;
        w->resize(size());
        w->show();
        return w;
    }
    void onNewWindow(Tab* t, QWebEngineNewWindowRequest& r) {
        QUrl u = r.requestedUrl();
        QByteArray to = u.toEncoded(), from = t->url.toEncoded();
        if (Browser::blocksOn(t->url.host()) && b->lists->blocks(blocker::Request({to.constData(), size_t(to.size())}, {from.constData(), size_t(from.size())}, blocker::Popup))) {
            t->view->own()->stopped++;
            shieldLooks();
            return;
        }
        if (!r.isUserInitiated()) {                               // nobody pressed anything
            QPointer<View> v = t->view;
            ask({t, shownHost(t->url) + " wants to open another page: " + shownUrl(u).left(120), {{"Open it", [this, u, v] { newTab(u, true, v ? v->tab : nullptr); }}, {"No", [] {}}}, {}});
            return;
        }
        if (r.destination() == QWebEngineNewWindowRequest::InNewWindow) {
            Window* w = newWindow(bool(priv));
            Tab* n = w->newTab(u, true, nullptr, false);
            r.openIn(n->view->page());
            return;
        }
        bool behind = r.destination() == QWebEngineNewWindowRequest::InNewBackgroundTab;
        Tab* n = newTab(u, false, t, false);
        r.openIn(n->view->page());
        if (!behind) select(n);
    }

    // ---------------------------------------------------------------- zoom, dark
    void zoom(double d) { if (view()) setZoom(std::max(0.3, std::min(5.0, std::round((view()->zoomFactor() + d) * 100) / 100))); }
    void setZoom(double f) {                                      // remembered for the site
        if (!view()) return;
        view()->setZoomFactor(f);
        S.setSite("zoom", now->url.host(), std::fabs(f - 1.0) < 0.01 ? QJsonValue(QJsonValue::Undefined) : QJsonValue(f));
        tell(QString("%1 %").arg(qRound(f * 100)));
    }
    void siteZoom(Tab* t) {
        double f = S.site("zoom", t->url.host()).toDouble(1.0);
        if (t->view && std::fabs(t->view->zoomFactor() - f) > 0.001) t->view->setZoomFactor(f);
    }
    void applyDark(Tab* t) {
        if (!t->view) return;
        bool dark = t->url.scheme() != APP && !t->reading && S.darkOn(t->url.host());      // reading mode has colours of its own, paper among them
        if (t->view->settings()->testAttribute(QWebEngineSettings::ForceDarkMode) != dark) t->view->settings()->setAttribute(QWebEngineSettings::ForceDarkMode, dark);
    }
    void darkHere() {
        if (!now || now->url.host().isEmpty()) return;
        S.setSite("darkSites", now->url.host(), !S.darkOn(now->url.host()));
        for (Window* w : all) for (Tab* t : w->tabs()) w->applyDark(t);
    }
    void blockHere(bool on) {
        if (!now || now->url.host().isEmpty()) return;
        S.setSite("blockOff", now->url.host(), on ? QJsonValue(QJsonValue::Undefined) : QJsonValue(true));
        if (view()) view()->reload();
        shieldLooks();
    }

    // ================================================================ what a page asks
    void ask(const Notice& n) { notices << n; showNotice(); }
    void dropNotices(Tab* t) {
        for (int i = int(notices.size()) - 1; i >= 0; i--) if (notices[i].tab == t) { auto f = notices[i].dropped; notices.removeAt(i); if (f) f(); }
        showNotice();
    }
    void showNotice() {
        while (noticeRow->count() > 1) { auto* i = noticeRow->takeAt(1); i->widget()->hide(); i->widget()->deleteLater(); delete i; }
        int at = -1;
        for (int i = 0; i < notices.size() && at < 0; i++) if (notices[i].tab == now) at = i;
        noticeBar->setVisible(at >= 0);
        if (at < 0) return;
        noticeText->setText(notices[at].text);
        for (int c = 0; c < notices[at].choices.size(); c++) {
            auto* k = button(notices[at].choices[c].first, "", [this, c] { answer(c); });
            k->setObjectName(c == 0 ? "first" : "choice");
            noticeRow->addWidget(k);
        }
    }
    void answer(int choice) {
        for (int i = 0; i < notices.size(); i++) if (notices[i].tab == now) {
            auto f = notices[i].choices.value(choice).second;
            notices.removeAt(i);
            if (f) f();
            showNotice();
            return;
        }
    }
    using P = QWebEnginePermission::PermissionType;
    static QString permissionName(P p) {
        switch (p) {
            case P::MediaAudioCapture: return "microphone";
            case P::MediaVideoCapture: return "camera";
            case P::MediaAudioVideoCapture: return "camera and microphone";
            case P::DesktopVideoCapture: case P::DesktopAudioVideoCapture: return "screen";
            case P::Notifications: return "notifications";
            case P::Geolocation: return "location";
            case P::ClipboardReadWrite: return "clipboard";
            case P::LocalFontsAccess: return "fonts";
            case P::MouseLock: return "mouse";
            default: return {};
        }
    }
    static QString permissionAsk(const QString& k) {
        if (k == "notifications") return " wants to send notifications";
        if (k == "location") return " wants to know where you are";
        if (k == "clipboard") return " wants to read what you copied";
        if (k == "fonts") return " wants the list of your fonts";
        return " wants to use the " + k;
    }
    static QString originOf(const QUrl& u) { return u.scheme() + "://" + u.authority(); }
    void onPermission(Tab* t, QWebEnginePermission p) {
        QString kind = permissionName(p.permissionType()), origin = originOf(p.origin()), once = origin + " " + kind;
        if (kind.isEmpty()) { p.deny(); return; }
        if (kind == "mouse") { p.grant(); tell("Esc gives the mouse back"); return; }      // a game; the engine lets go at Esc
        if (kind == "screen") { p.grant(); return; }                // asked with the choice of a screen (onScreenWanted)
        QJsonValue kept = S.site("permissions", origin).toObject().value(kind);
        if (kept.isBool() || onceAllowed.contains(once)) { (kept.isBool() ? kept.toBool() : onceAllowed[once]) ? p.grant() : p.deny(); return; }
        auto keep = [this, origin, kind](bool yes) {
            if (priv) { onceAllowed[origin + " " + kind] = yes; return; }       // a private window writes nothing down
            QJsonObject o = S.site("permissions", origin).toObject();
            o[kind] = yes;
            S.setSite("permissions", origin, o);
        };
        ask({t, shownHost(p.origin()) + permissionAsk(kind),
             {{"Only now", [p, this, once] { onceAllowed[once] = true; p.grant(); }}, {"Always", [p, keep] { keep(true); p.grant(); }}, {"Never", [p, keep] { keep(false); p.deny(); }}},
             [p] { p.deny(); }});
    }
    void onScreenWanted(Tab* t, const QWebEngineDesktopMediaRequest& r) {
        Notice n{t, shownHost(t->url) + " wants to show your screen to others", {}, [r] { r.cancel(); }};
        for (int i = 0; i < r.screensModel()->rowCount() && i < 4; i++) {
            auto at = r.screensModel()->index(i);
            n.choices << qMakePair("Screen " + (at.data().toString().isEmpty() ? QString::number(i + 1) : at.data().toString()), std::function<void()>([r, i] { r.selectScreen(r.screensModel()->index(i)); }));
        }
        if (r.windowsModel()->rowCount() > 0) n.choices << qMakePair(QString("A window…"), std::function<void()>([this, r] {
            QMenu m(this);
            bool picked = false;
            for (int i = 0; i < r.windowsModel()->rowCount(); i++) m.addAction(r.windowsModel()->index(i).data().toString(), this, [&, i] { picked = true; r.selectWindow(r.windowsModel()->index(i)); });
            m.exec(QCursor::pos());
            if (!picked) r.cancel();
        }));
        n.choices << qMakePair(QString("No"), std::function<void()>([r] { r.cancel(); }));
        ask(n);
    }
    void onCertificate(Tab* t, QWebEngineCertificateError e) {
        auto chain = e.certificateChain();
        QByteArray key = e.url().host().toUtf8() + " " + (chain.isEmpty() ? QByteArray() : chain.first().digest(QCryptographicHash::Sha256).toHex());
        if (passed.contains(key)) { e.acceptCertificate(); return; }
        if (!e.isOverridable() || !e.isMainFrame()) { e.rejectCertificate(); return; }
        e.defer();
        QString host = e.url().host();
        ask({t, "This may not be " + shownHost(e.url()) + ": its certificate cannot be trusted. " + e.description() + "\nSomeone between you and the site could read what you send.",
             {{"Go back", [this, e]() mutable { if (view()) view()->stop(); e.rejectCertificate(); }},        // the page before is still there
              {"Open it anyway", [this, e, key, host]() mutable { passed << key; passedHosts << host; e.acceptCertificate(); onUrlShown(); }}},
             [e]() mutable { e.rejectCertificate(); }});
    }
    void signIn(const QString& where, QAuthenticator* a) {
        QDialog d(this);
        d.setWindowTitle("Sign in");
        auto* f = new QFormLayout(&d);
        auto* l = new QLabel(where + " asks for a name and a password" + (a->realm().isEmpty() ? "" : ":\n" + a->realm().left(200)));
        l->setTextFormat(Qt::PlainText);
        f->addRow(l);
        auto *user = new QLineEdit(a->user()), *pass = new QLineEdit;
        pass->setEchoMode(QLineEdit::Password);
        f->addRow("name", user);
        f->addRow("password", pass);
        auto* k = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        f->addRow(k);
        connect(k, &QDialogButtonBox::accepted, &d, &QDialog::accept);
        connect(k, &QDialogButtonBox::rejected, &d, &QDialog::reject);
        if (d.exec() == QDialog::Accepted) a->setUser(user->text()), a->setPassword(pass->text()); else *a = QAuthenticator();
    }

    // ================================================================ the field under Ctrl+L
    void openField(bool withAddress) {
        closeOver();
        untouched = withAddress && now && now->url.toString() != HOME_URL;
        field->setText(untouched ? shownUrl(now->url) : QString());
        field->setPlaceholderText("search, an address, a tab, or > a command");
        veil->show();
        veil->raise();
        placeOver();
        fillField();
        field->setFocus();
        field->selectAll();
        escapeWanted();
    }
    void closeField() {
        veil->hide();
        if (view()) view()->setFocus();
        escapeWanted();
    }
    void openOffer(const QUrl& u, bool elsewhere) { closeField(); if (elsewhere) newTab(u); else go(u); }
    void fillField() {
        QString typed = field->text().trimmed(), words = untouched ? QString() : typed;
        bool only = words.startsWith('>');
        if (only) words = words.mid(1).trimmed();
        std::vector<Row> rows;
        auto add = [&](const QString& text, const QString& dim, const QString& right, const QString& glyph, std::function<void()> run, QIcon icon = {}) {
            Row r;
            r.text = text, r.dim = dim, r.right = right, r.glyph = glyph, r.icon = icon, r.run = std::move(run);
            rows.push_back(r);
        };
        if (untouched) add(shownUrl(now->url), "", "stay here", "↵", [this] { closeField(); });
        else if (!words.isEmpty() && !only) {
            QString a = asAddress(typed);
            if (!a.isEmpty()) add(shownUrl(QUrl(a)).isEmpty() ? a : shownUrl(QUrl(a)), "", "open", "→", [this, a] { openOffer(QUrl(a), inNewTab); });
            else {
                // the start of a site's name one goes to is that site
                if (!typed.contains(' ')) for (const Visit& v : b->history.ranked()) {
                    QUrl u(v.url);
                    QString h = u.host();
                    if (h.startsWith("www.")) h = h.mid(4);
                    if (v.visits < 2 || !h.startsWith(typed, Qt::CaseInsensitive)) continue;
                    QUrl site(u.scheme() + "://" + u.authority() + "/");
                    add(h, "", "open", "→", [this, site] { openOffer(site, inNewTab); });
                    break;
                }
            }
            QString w = typed;
            add(w, "", "search with " + S.engineName(), "⌕", [this, w] { openOffer(QUrl(searchUrl(w)), inNewTab); });
        }
        if (!only) {
            std::vector<Row> open;
            for (Window* w : all) {
                if (bool(w->priv) != bool(priv)) continue;
                auto l = w->tabs();
                std::sort(l.begin(), l.end(), [](Tab* x, Tab* y) { return x->used > y->used; });
                for (Tab* t : l) {
                    if (t == now || open.size() >= (words.isEmpty() ? 6u : 5u) || !hasWords(words, t->label(), t->url.toString())) continue;
                    Row r;
                    r.text = t->label(), r.dim = shownHost(t->url), r.right = "go to it", r.icon = t->icon, r.glyph = "▫";
                    r.run = [this, w, t] { closeField(); w->select(t); if (w != this) w->present(); };
                    open.push_back(r);
                }
            }
            if (!open.empty()) { rows.push_back(Row::heading("open tabs")); rows.insert(rows.end(), open.begin(), open.end()); }
            std::vector<Row> old;
            QSet<QString> seen;
            auto offer = [&](const QString& url, const QString& name, const QString& right, const QString& glyph) {
                if (old.size() >= 7 || seen.contains(url) || !hasWords(words, name, url)) return;
                seen << url;
                Row r;
                r.text = name.isEmpty() ? shownUrl(QUrl(url)) : name, r.dim = shownUrl(QUrl(url)).remove(QRegularExpression("^https?://(www\\.)?")), r.right = right, r.glyph = glyph;
                r.run = [this, url] { openOffer(QUrl(url), inNewTab); };
                old.push_back(r);
            };
            int marks = 0;
            for (auto& [u, t] : loadBookmarks()) if (marks < 3 && hasWords(words, t, u)) offer(u, t, "bookmark", "★"), marks++;
            for (const Visit& v : b->history.ranked()) { if (old.size() >= 7) break; offer(v.url, v.title, dayName(v.last), "·"); }
            if (!old.empty()) { rows.push_back(Row::heading("history and bookmarks")); rows.insert(rows.end(), old.begin(), old.end()); }
        }
        if (only || words.size() >= 2) {
            std::vector<Row> can;
            for (const Command& c : commands) {
                if (!c.run || can.size() >= (only ? 60u : 4u) || !hasWords(words, c.name, "")) continue;
                Row r;
                r.text = c.name, r.right = keysShown(c.keys), r.glyph = "›";
                auto run = c.run;
                r.run = [this, run] { closeField(); run(); };
                can.push_back(r);
            }
            if (!can.empty()) { rows.push_back(Row::heading("commands")); rows.insert(rows.end(), can.begin(), can.end()); }
        }
        offers->set(std::move(rows));
        offers->pick = -1;
        offers->move(1);
        offers->setVisible(offers->allHeight() > 0);             // with nothing to offer the list would keep its least height and squeeze the field
        placeOver();
    }
    static QString keysShown(const QString& k) { return QString(k).replace("Ctrl+", "^").replace("Shift+", "⇧").replace("Alt+", "⌥"); }
    void placeOver() {                                            // what lies over the page keeps its place in the window
        int top = split->y();
        veil->setGeometry(1, top, frame->width() - 2, frame->height() - top - 1);
        int w = std::min(760, veil->width() - 40), h = std::min(offers->allHeight() + field->sizeHint().height() + 14, veil->height() - 80);
        box->setGeometry((veil->width() - w) / 2, std::min(64, veil->height() / 10), w, h);
        int sh = std::min(siteRows->allHeight() + 16, frame->height() - top - 20);
        sitePanel->setGeometry(frame->width() - 352, top + 8, 340, sh);
        years->setGeometry(20, mid->height() - years->sizeHint().height() - 18 - (findBar->isHidden() ? 0 : findBar->height()), mid->width() - 40, years->sizeHint().height());
        if (now && now->view) {
            papers->adjustSize();
            const QPoint corner = now->view->mapTo(mid, QPoint(now->view->width(), 0));
            papers->move(corner.x() - papers->width() - 22, corner.y() + 12);
        }
        toast->setMaximumWidth(std::max(100, mid->width() - 40));
        toast->adjustSize();
        toast->move(0, mid->height() - toast->height() - (findBar->isHidden() ? 0 : findBar->height()));
    }
    void closeOver() { if (!veil->isHidden()) closeField(); if (!sitePanel->isHidden()) sitePanel->hide(); escapeWanted(); }

    // ================================================================ the page's own panel
    void toggleSitePanel() {
        if (!sitePanel->isHidden()) { sitePanel->hide(); escapeWanted(); return; }
        if (!now) return;
        lookForFeeds([this] { if (!sitePanel->isHidden()) fillSitePanel(); });
        fillSitePanel();
        sitePanel->show();
        sitePanel->raise();
        escapeWanted();
    }
    // ---------------------------------------------------------------- the feeds of the page in front (feeds.hpp): asked for
    // when somebody wants to know, not of every page
    QPair<QUrl, Marks> pageFeeds;
    void lookForFeeds(std::function<void()> then) {
        pageFeeds = {};
        if (!view() || !feeds::web(now->url)) return;
        QPointer<Window> me = this;
        view()->page()->runJavaScript(feeds::FINDER, QWebEngineScript::ApplicationWorld, [me, u = now->url, then](const QVariant& said) {
            if (!me || !me->now || me->now->url != u) return;
            me->pageFeeds = {u, feeds::found(said)};
            then();
        });
    }
    void followHere() {
        if (!now || !view() || !feeds::web(now->url)) { tell("there is no site here to follow"); return; }
        lookForFeeds([this] {
            const QString site = shownHost(now->url);
            if (pageFeeds.second.isEmpty()) { tell(site + " has no feed on this page"); return; }
            bool had = false;
            for (auto& m : pageFeeds.second) if (b->news.follows(m.first)) b->news.stop(m.first), had = true;
            if (!had) b->news.follow(pageFeeds.second.first().first, pageFeeds.second.first().second);
            tell(had ? "not followed any more: " + site : "followed: " + site + (S.on("feeds", true) ? "" : ", but fetching is turned off in the settings"));
        });
    }
    std::vector<Row> feedRows() {
        std::vector<Row> rows;
        Row r;
        if (b->news.followed.isEmpty()) { r.text = "none yet: \"follow this site\" on a page that has a feed"; return {r}; }
        if (!S.on("feeds", true)) { r.text = "nothing is fetched", r.right = "turned off", r.warn = true, r.run = [this] { openDrawer("settings"); }; rows.push_back(r); }
        for (auto& [u, t] : b->news.followed) {
            const auto s = b->news.states.value(u);
            const QString url = u, to = s.site.isEmpty() ? u : s.site;
            Row f;
            f.text = t, f.dim = shownHost(QUrl(u)) + (s.wrong.isEmpty() ? QString() : " · " + s.wrong), f.warn = !s.wrong.isEmpty();
            f.right = s.items.isEmpty() || !s.items.first().when ? QString() : feeds::Feeds::hour(s.items.first().when);
            f.run = [this, to] { go(QUrl(to)); };
            f.acts = {{"×", [this, url] { b->news.stop(url); fillDrawer(); }, true}};
            rows.push_back(f);
        }
        return rows;
    }
    // something came: into the open start pages where they stand, so that a search begun there is not lost
    static void newsCame(const QString& html) {
        const QString put = "(h=>{const o=document.querySelector('.news'),t=document.createElement('template');t.innerHTML=h;if(o)o.replaceWith(t.content);else document.querySelector('.hint')?.before(t.content)})("
            + QString::fromUtf8(QJsonDocument(QJsonArray{html}).toJson(QJsonDocument::Compact)) + "[0])";
        for (Window* w : all) {
            if (!w->drawer->isHidden() && w->drawerPage == "feeds") w->fillDrawer();
            if (!w->priv) for (Tab* t : w->tabs()) if (t->view && !t->asleep && t->url.toString() == HOME_URL) t->view->page()->runJavaScript(put, QWebEngineScript::ApplicationWorld);
        }
    }
    static bool cookieOf(const QNetworkCookie& c, const QString& host) {
        QString d = c.domain();
        if (d.startsWith('.')) d = d.mid(1);
        return blocker::siteOf(d.toStdString()) == blocker::siteOf(host.toStdString()) && !host.isEmpty();
    }
    QList<QNetworkCookie> siteCookies() const {
        QList<QNetworkCookie> out;
        for (auto& c : b->cookies.value(profile)) if (cookieOf(c, now->url.host())) out << c;
        return out;
    }
    void fillSitePanel() {
        QUrl u = now->url;
        QString host = u.host(), origin = originOf(u);
        std::vector<Row> rows;
        auto line = [&](const QString& text, const QString& right = {}) -> Row& { Row r; r.text = text, r.right = right; rows.push_back(r); return rows.back(); };
        Row name;
        name.text = host.isEmpty() ? "TRAWL's own page" : shownHost(u);
        rows.push_back(name);
        if (!host.isEmpty()) {
            QString warn = AddressBox::lockWord(u, passedHosts.contains(host) && u.scheme() == "https");
            Row& c = line(warn.isEmpty() ? "connection" : "connection: " + warn, warn.isEmpty() ? (u.scheme() == "https" || u.scheme() == "gemini" ? "encrypted" : "this computer") : "");
            c.warn = !warn.isEmpty();
            bool on = Browser::blocksOn(host);
            Row& s = line("ads and trackers", on ? QString("%1 stopped").arg(now->view ? now->view->own()->stopped : 0) : "let by");
            s.sw = on, s.run = [this, on] { blockHere(!on); fillSitePanel(); };
            Row& d = line("dark page");
            d.sw = S.darkOn(host), d.run = [this] { darkHere(); fillSitePanel(); };
            if (pageFeeds.first == u && !pageFeeds.second.isEmpty()) rows.push_back(Row::heading("what is new here"));
            for (auto& [feed, title] : pageFeeds.first == u ? pageFeeds.second : Marks()) {
                const bool on = b->news.follows(feed);
                Row& f = line(title.isEmpty() ? "follow this site" : "follow: " + title);
                f.sw = on, f.run = [this, on, feed = feed, title = title] { if (on) b->news.stop(feed); else b->news.follow(feed, title); fillSitePanel(); };
            }
            rows.push_back(Row::heading("permissions"));
            QJsonObject kept = S.site("permissions", origin).toObject();
            for (const char* k : {"microphone", "camera", "camera and microphone", "location", "notifications", "clipboard"}) {
                QString kind = k;
                QJsonValue v = kept.value(kind);
                if (kind == "camera and microphone" && !v.isBool()) continue;
                Row& r = line(kind, !v.isBool() ? "ask" : v.toBool() ? "always" : "never");
                r.run = [this, origin, kind, v] {                 // ask, always, never, and round again
                    QJsonObject o = S.site("permissions", origin).toObject();
                    if (!v.isBool()) o[kind] = true; else if (v.toBool()) o[kind] = false; else o.remove(kind);
                    S.setSite("permissions", origin, o.isEmpty() ? QJsonValue(QJsonValue::Undefined) : QJsonValue(o));
                    onceAllowed.remove(origin + " " + kind);
                    fillSitePanel();
                };
            }
            if (const QString o = Passwords::originOf(u); !o.isEmpty() && !priv) {
                const bool never = Passwords::neverAt(o);
                line("saving passwords", never ? "never" : "ask").run = [this, o, never] { Passwords::setNever(o, !never); fillSitePanel(); };
            }
            rows.push_back(Row::heading("kept on this computer"));
            Row& k = line(siteCookies().size() == 1 ? "1 cookie" : QString("%1 cookies").arg(siteCookies().size()), "");
            k.acts = {{"forget this site", [this] { forgetSite(); }, true}};
            double z = view() ? view()->zoomFactor() : 1;
            if (std::fabs(z - 1) > 0.01) line("size", QString("%1 %").arg(qRound(z * 100))).run = [this] { setZoom(1); fillSitePanel(); };
        } else line("nothing here is sent anywhere");
        siteRows->set(std::move(rows));
        placeOver();
    }
    void forgetSite() {                                           // its cookies, and what its page keeps
        for (auto& c : siteCookies()) profile->cookieStore()->deleteCookie(c);
        if (view())
            view()->page()->runJavaScript("(async()=>{try{localStorage.clear();sessionStorage.clear()}catch(e){}try{for(const d of await indexedDB.databases())indexedDB.deleteDatabase(d.name)}catch(e){}"
                                          "try{for(const k of await caches.keys())await caches.delete(k)}catch(e){}try{for(const r of await navigator.serviceWorker.getRegistrations())await r.unregister()}catch(e){}})()",
                                          QWebEngineScript::ApplicationWorld);
        QTimer::singleShot(400, this, [this] { if (view()) view()->reload(); });
        tell("forgotten: " + now->url.host());
        fillSitePanel();
    }

    // ================================================================ the drawer
    void toggleDrawer(const QString& page) { if (!drawer->isHidden() && drawerPage == page) closeDrawer(); else openDrawer(page); }
    void openDrawer(const QString& page) {
        drawerPage = page, sure.clear();
        sitePanel->hide();
        drawerTitle->setText(page.toUpper());
        drawerFind->setVisible(page == "history" || page == "bookmarks");
        drawerFind->clear();
        drawerFind->setPlaceholderText("search the " + page);
        drawer->show();
        if (drawer->width() < 300) split->setSizes({side->width(), std::max(300, split->width() - side->width() - S.number("drawerWidth", 400)), S.number("drawerWidth", 400)});
        fillDrawer();
        drawerRows->scrollToTop();
        if (drawerFind->isVisible()) drawerFind->setFocus();
        escapeWanted();
    }
    void closeDrawer() { drawer->hide(); if (view()) view()->setFocus(); escapeWanted(); }
    void fillDrawer() {
        if (drawer->isHidden() && !drawer->isVisibleTo(this)) return;
        std::vector<Row> r = drawerPage == "history" ? historyRows() : drawerPage == "bookmarks" ? bookmarkRows() : drawerPage == "downloads" ? downloadRows() : drawerPage == "another browser" ? bringRows() : drawerPage == "feeds" ? feedRows() : settingRows();
        drawerRows->set(std::move(r));
    }
    // a deletion that cannot be taken back is pressed twice
    Act twice(const QString& what, const QString& label, std::function<void()> fn) {
        bool ready = sure == what;
        return {ready ? "sure?" : label, [this, what, ready, fn] {
            if (ready) { sure.clear(); fn(); } else { sure = what; QTimer::singleShot(4000, this, [this, what] { if (sure == what) { sure.clear(); fillDrawer(); } }); }
            fillDrawer();
        }, true};
    }
    std::vector<Row> historyRows() {
        std::vector<Row> rows;
        QString words = drawerFind->text(), day;
        if (words.isEmpty() && !closed.isEmpty()) {
            rows.push_back(Row::heading("closed not long ago"));
            for (int i = 0; i < closed.size() && i < 5; i++) {
                const Closed& c = closed[closed.size() - 1 - i];
                Row r;
                r.text = c.title, r.dim = shownHost(c.url), r.glyph = "↶", r.run = [this, i] { reopen(i); fillDrawer(); };
                rows.push_back(r);
            }
        }
        int n = 0;
        for (const Visit& v : b->history.recent()) {
            if (!hasWords(words, v.title, v.url)) continue;
            if (++n > 1500) break;
            QDate date = QDateTime::fromSecsSinceEpoch(v.last).date();
            if (dayName(v.last) != day) {
                day = dayName(v.last);
                rows.push_back(Row::heading(day, words.isEmpty() ? std::vector<Act>{twice("day " + day, "forget the day", [this, date] { forgetDay(date); })} : std::vector<Act>{}));
            }
            Row r;
            QString url = v.url;
            r.text = v.title.isEmpty() ? shownUrl(QUrl(url)) : v.title, r.dim = shownHost(QUrl(url));
            r.right = QDateTime::fromSecsSinceEpoch(v.last).toString("HH:mm");
            r.run = [this, url] { go(QUrl(url)); };
            r.acts = {{"×", [this, url] { b->history.pages.remove(url); b->historyChanged(); fillDrawer(); }, true}};
            rows.push_back(r);
        }
        if (n == 0) { Row r; r.text = words.isEmpty() ? "nothing yet" : "nothing like that"; rows.push_back(r); }
        return rows;
    }
    void forgetDay(QDate d) {
        for (const Visit& v : b->history.recent()) if (QDateTime::fromSecsSinceEpoch(v.last).date() == d) b->history.pages.remove(v.url);
        b->historyChanged();
    }
    std::vector<Row> bookmarkRows() {
        std::vector<Row> rows;
        for (auto& [u, t] : loadBookmarks()) {
            if (!hasWords(drawerFind->text(), t, u)) continue;
            Row r;
            QString url = u, name = t;
            r.text = t, r.dim = shownHost(QUrl(u)), r.run = [this, url] { go(QUrl(url)); };
            r.acts = {{"rename", [this, url, name] {
                           QString n = askName("Name of the bookmark", name);
                           if (n.isEmpty()) return;
                           Marks all = loadBookmarks();
                           for (auto& m : all) if (m.first == url) m.second = n;
                           saveBookmarks(all), fillDrawer();
                       }},
                      {"×", [this, url] { Marks all = loadBookmarks(); all.removeIf([&](auto& m) { return m.first == url; }); saveBookmarks(all); fillDrawer(); onUrlShown(); }, true}};
            rows.push_back(r);
        }
        if (rows.empty()) {
            Row r;
            r.text = drawerFind->text().isEmpty() ? "none yet: Ctrl+D on any page" : "nothing like that";
            rows.push_back(r);
            if (drawerFind->text().isEmpty()) { r.text = "bring them over from another browser", r.right = "▸", r.run = [this] { openDrawer("another browser"); }; rows.push_back(r); }
        }
        return rows;
    }
    // ---------------------------------------------------------------- from another browser, and to one
    std::vector<Row> bringRows() {
        std::vector<Row> rows{Row::heading("bookmarks and history of")};
        for (const bring::Source& s : bring::sources()) {
            Row r;
            r.text = s.name, r.dim = s.profile;
            r.acts = {{"bring over", [this, s] {
                           QApplication::setOverrideCursor(Qt::WaitCursor);
                           bring::Found f = bring::read(s);
                           QApplication::restoreOverrideCursor();
                           brought(s.name, f);
                       }}};
            rows.push_back(r);
        }
        if (rows.size() == 1) { Row r; r.text = "no other browser was found here"; rows.push_back(r); }
        rows.push_back(Row::heading("a file of bookmarks"));
        Row in, out;
        in.text = "bring over a bookmarks.html…", in.run = [this] {
            QString f = QFileDialog::getOpenFileName(this, "Bookmarks", QDir::homePath(), "Bookmarks (*.html *.htm)"), text;
            bool ok = false;
            if (!f.isEmpty()) text = readText(f, &ok);
            if (f.isEmpty()) return;
            bring::Found found;
            if (ok) found.marks = bring::fromHtml(text); else found.missed << "file";
            brought(QFileInfo(f).fileName(), found);
        };
        out.text = "write yours to one…", out.dim = "every browser reads it", out.run = [this] {
            QString f = QFileDialog::getSaveFileName(this, "Bookmarks", QDir::homePath() + "/bookmarks.html", "Bookmarks (*.html)");
            if (!f.isEmpty()) tell(writeText(f, bring::toHtml(loadBookmarks())) ? QString("%L1 bookmarks written").arg(loadBookmarks().size()) : "could not write " + f);
        };
        rows.push_back(in), rows.push_back(out);
        return rows;
    }
    void brought(const QString& from, const bring::Found& f) {
        bring::Sum n = bring::keep(f, b->history);
        if (n.pages) b->historyChanged();
        QStringList is;
        if (n.marks) is << QString("%L1 %2").arg(n.marks).arg(n.marks == 1 ? "bookmark" : "bookmarks");
        if (n.pages) is << QString("%L1 %2 of history").arg(n.pages).arg(n.pages == 1 ? "page" : "pages");
        QString s = is.isEmpty() ? "nothing new" : is.join(" and ") + " came";
        if (n.had) s += QString(", %L1 were here already").arg(n.had);
        if (!f.missed.isEmpty()) s = (n.marks + n.pages + n.had ? s + "; " : QString()) + "its " + f.missed.join(" and ") + " could not be read";
        s = from + ": " + s;
        tell(s, 8000);
        if (n.marks) for (Window* w : all) for (Tab* t : w->tabs()) if (t->view && !t->asleep && t->url.toString() == HOME_URL) t->view->reload();     // it shows them
        fillDrawer(), onUrlShown();
    }
    std::vector<Row> downloadRows() {
        std::vector<Row> rows;
        QString day;
        for (auto& d : b->downloads) {
            if (d->priv != bool(priv)) continue;
            if (dayName(d->when) != day) rows.push_back(Row::heading(day = dayName(d->when)));
            Row r;
            r.text = d->name;
            bool broken = d->state == "broken", runs = broken || d->state == "running" || d->state == "paused", there = d->state == "done" && QFile::exists(d->path());
            auto gone = [this, d] { b->downloads.removeAll(d); b->saveDownloads(); fillDrawer(); };
            if (runs) {
                r.warn = broken;
                r.right = (broken ? "cut off · " : "") + sizeText(d->got) + (d->size > 0 ? " / " + sizeText(d->size) : QString());
                r.progress = d->size > 0 ? double(d->got) / double(d->size) : 0;
                r.acts = {{broken || d->state == "paused" ? "go on" : "pause", [d] { if (d->req) { if (d->state == "broken" || d->req->isPaused()) d->req->resume(); else d->req->pause(); } }}, {"×", [d] { if (d->req) d->req->cancel(); }, true}};
            } else if (there && d->program() && !d->kept) {        // it could run: not opened from here by a slip
                r.right = "a program", r.warn = true;
                r.acts = {{"keep", [this, d] { d->kept = true; b->saveDownloads(); fillDrawer(); }}, {"delete", [d, gone] { if (QFile::moveToTrash(d->path())) gone(); }, true}};
            } else if (there) {
                r.right = sizeText(d->size);
                if (!d->program()) r.run = [d] { QProcess::startDetached("xdg-open", {d->path()}); };
                r.acts = {{"folder", [d] { QProcess::startDetached("xdg-open", {d->dir}); }}, {"×", gone}};
            } else {
                r.right = d->state == "done" ? "moved or deleted" : d->state;
                QString url = d->url;
                r.acts = {{"again", [this, url, gone] { gone(); if (view()) view()->page()->download(QUrl(url)); }}, {"×", gone}};
            }
            rows.push_back(r);
        }
        if (rows.empty()) { Row r; r.text = "nothing yet"; rows.push_back(r); }
        return rows;
    }
    void choose(const QList<QPair<QString, std::function<void()>>>& of) {
        QMenu m(this);
        for (auto& [name, fn] : of) m.addAction(name, this, fn);
        m.exec(QCursor::pos());
        fillDrawer();
    }
    std::vector<Row> settingRows() {
        std::vector<Row> rows;
        auto line = [&](const QString& text, const QString& right, std::function<void()> run) -> Row& { Row r; r.text = text, r.right = right, r.run = std::move(run); rows.push_back(r); return rows.back(); };
        auto flip = [&](const QString& text, const QString& key, bool usual, std::function<void()> after = {}) {
            bool on = S.on(key, usual);
            line(text, "", [this, key, on, after] { S.set(key, !on); if (after) after(); fillDrawer(); }).sw = on;
        };
        rows.push_back(Row::heading("search"));
        line("search with", S.engineName() + " ▾", [this] {
            QList<QPair<QString, std::function<void()>>> of;
            for (auto& e : ENGINES) { QString u = e.url; of << qMakePair(QString(e.name), std::function<void()>([u] { S.set("search", u); })); }
            of << qMakePair(QString("another…"), std::function<void()>([this] { QString u = askName("Its address, with %s where the words go", S.search()); if (u.startsWith("http")) S.set("search", u); }));
            choose(of);
        });
        rows.push_back(Row::heading("tabs"));
        line("where they are", onTop() ? "above the page ▾" : "at the side ▾", [this] {
            auto put = [](const char* v) { return [v] { S.set("tabs", v); for (Window* w : all) w->layoutTabs(); }; };
            choose({{"at the side, as a tree", put("side")}, {"above the page", put("top")}});
        });
        int m = S.number("sleepMinutes", 30);
        line("put to sleep when unused for", m > 0 ? QString("%1 min ▾").arg(m) : "never ▾", [this] {
            auto put = [](int v) { return [v] { S.set("sleepMinutes", v); }; };
            choose({{"10 min", put(10)}, {"30 min", put(30)}, {"60 min", put(60)}, {"120 min", put(120)}, {"never", put(0)}});
        });
        flip("open the earlier tabs at the start", "restore", true);
        rows.push_back(Row::heading("pages"));
        QString d = S.text("dark", "desktop");
        line("dark pages", QString(d == "desktop" ? "as the desktop" : d) + " ▾", [this] {
            auto put = [](const char* v) { return [v] { S.set("dark", v); for (Window* w : all) for (Tab* t : w->tabs()) w->applyDark(t); }; };
            choose({{"as the desktop", put("desktop")}, {"always", put("always")}, {"never", put("never")}});
        });
        const QString paper = S.text("paper", "desktop");
        QList<QPair<QString, std::function<void()>>> looks;
        QString paperName;
        for (auto& [key, name] : reader::LOOKS) { looks << qMakePair(QString(name), std::function<void()>([this, k = QString(key)] { setPaper(k); })); if (paper == key) paperName = name; }
        line("reading mode looks like", paperName + " ▾", [this, looks] { choose(looks); });
        line("the start page", S.text("port", "sea") == "sea" ? "the sea ▾" : "plain ▾", [this] {
            auto put = [](const char* v) { return [v] { S.set("port", v); for (Window* w : all) for (Tab* t : w->tabs()) if (t->view && !t->asleep && t->url.toString() == HOME_URL) t->view->reload(); }; };
            choose({{"the sea", put("sea")}, {"plain", put("plain")}});
        });
        flip("fetch the feeds you follow", "feeds", true, [this] { b->news.refresh(); });
        flip("the line at the foot of the window", "status", true, [] { for (Window* w : all) w->layoutTabs(), w->statusLooks(); });
        flip("mark misspelled words", "spelling", true, [this] { b->spelling(b->profile); if (priv) b->spelling(priv.get()); });
        flip("ask where to save a file", "askWhere", false);
        rows.push_back(Row::heading("ads and trackers"));
        flip("stop them", "block", true, [this] { b->refreshLists(false); for (Window* w : all) w->shieldLooks(); });
        qint64 age = b->listsAge();
        Row& l = line(QString("%L1 rules").arg(b->lists->count()), b->fetching ? "fetching…" : age < 0 ? "not fetched yet" : age < 86400 ? "from today" : QString("%1 days old").arg(age / 86400), {});
        l.acts = {{"fetch", [this] { b->refreshLists(true); fillDrawer(); }}};
        for (const QString& u : S.lists()) {
            Row& r = line(QUrl(u).fileName().isEmpty() ? u : QUrl(u).fileName(), "", {});
            r.dim = QUrl(u).host();
            r.acts = {{"×", [this, u] { QStringList now = S.lists(); now.removeAll(u); S.set("lists", QJsonArray::fromStringList(now)); b->loadLists(); fillDrawer(); }, true}};
        }
        line("add a list…", "", [this] {
            QString u = askName("The list's address");
            if (!u.startsWith("https://") && !u.startsWith("http://")) return;
            S.set("lists", QJsonArray::fromStringList(S.lists() << u));
            b->refreshLists(false), fillDrawer();
        });
        QJsonObject off = S.o.value("blockOff").toObject(), asked = S.o.value("permissions").toObject();
        if (!off.isEmpty() || !asked.isEmpty()) rows.push_back(Row::heading("sites"));
        for (const QString& h : off.keys()) line(h, "ads let by", {}).acts = {{"×", [this, h] { S.setSite("blockOff", h, QJsonValue(QJsonValue::Undefined)); fillDrawer(); }}};
        for (const QString& o : asked.keys()) {
            QStringList what;
            QJsonObject k = asked.value(o).toObject();
            for (const QString& w : k.keys()) what << w + (k.value(w).toBool() ? ": always" : ": never");
            Row& r = line(QUrl(o).authority(), "", {});
            r.dim = what.join(", ");
            r.acts = {{"×", [this, o] { S.setSite("permissions", o, QJsonValue(QJsonValue::Undefined)); fillDrawer(); }}};
        }
        rows.push_back(Row::heading("forget"));
        line("history", QString("%L1 pages").arg(b->history.pages.size()), {}).acts = {twice("history", "forget", [this] { b->history.pages.clear(); b->historyChanged(); b->profile->clearAllVisitedLinks(); for (Window* w : all) { w->closed.clear(); for (Tab* t : w->tabs()) { t->past.clear(); if (t->view) t->view->history()->clear(); } } if (saveSession) saveSession(); })};
        line("cookies and what sites keep", "signs you out", {}).acts = {twice("cookies", "forget", [this] {
            b->profile->cookieStore()->deleteAllCookies();
            writeText(Browser::clearMark(), "asked for in the settings\n");
            tell("cookies forgotten; the rest goes at the next start");
        })};
        line("pictures and scripts kept for speed", "", {}).acts = {twice("cache", "forget", [this] { b->profile->clearHttpCache(); tell("forgotten"); })};
        rows.push_back(Row::heading("another browser"));
        line("bring bookmarks and history over", "▸", [this] { openDrawer("another browser"); });
        rows.push_back(Row::heading("the desktop"));
        if (QStandardPaths::locate(QStandardPaths::ApplicationsLocation, APP ".desktop").isEmpty()) { Row r; r.text = "links open in another browser", r.dim = "TRAWL has no menu entry here"; rows.push_back(r); }
        else {
            QProcess p;
            p.start("xdg-settings", {"get", "default-web-browser"});
            p.waitForFinished(800);
            QString is = QString::fromUtf8(p.readAllStandardOutput()).trimmed();
            Row& r = line("links open in", is == APP ".desktop" ? QString("TRAWL") : QString(is).remove(".desktop"), {});
            if (is != APP ".desktop") r.acts = {twice("default", "make it TRAWL", [this] { QProcess::execute("xdg-settings", {"set", "default-web-browser", APP ".desktop"}); fillDrawer(); })};
        }
        return rows;
    }

    // ================================================================ this and that
    void tell(const QString& s, int ms = 4500) {
        toast->setText(s.left(300));
        toast->show();
        toast->raise();
        placeOver();
        if (ms) toastTimer.start(ms); else toastTimer.stop();
    }
    void bookmark() {
        if (!now || now->url.toString() == HOME_URL || now->url.isEmpty()) return;
        QString url = now->url.toString();
        Marks marks = loadBookmarks();
        if (marks.removeIf([&](auto& m) { return m.first == url; })) tell("bookmark removed");
        else { marks.append({url, now->label()}); tell("bookmarked"); }
        saveBookmarks(marks);
        onUrlShown();
        if (!drawer->isHidden() && drawerPage == "bookmarks") fillDrawer();
    }
    void openFind() {
        findBar->show();
        find->setFocus();
        find->selectAll();
        escapeWanted();
    }
    void closeFind() {
        findBar->hide();
        findCount->clear();
        if (view()) { view()->findText(""); view()->setFocus(); }
        escapeWanted();
    }
    void findNext(bool back) {
        if (!view()) return;
        QPointer<QLabel> at = findCount;
        view()->findText(find->text(), back ? QWebEnginePage::FindBackward : QWebEnginePage::FindFlags(), [this, at](const QWebEngineFindTextResult& r) {
            if (at) at->setText(find->text().isEmpty() ? QString() : r.numberOfMatches() ? QString("%1 of %2").arg(r.activeMatch()).arg(r.numberOfMatches()) : QString("not here"));
        });
    }
    void print() {
        if (!view()) return;
        auto printer = std::make_shared<QPrinter>(QPrinter::HighResolution);
        QPrintDialog d(printer.get(), this);
        if (d.exec() != QDialog::Accepted) return;
        auto done = std::make_shared<QMetaObject::Connection>();
        *done = connect(view(), &QWebEngineView::printFinished, this, [this, printer, done](bool ok) { disconnect(*done); tell(ok ? "printed" : "could not print"); });
        view()->print(printer.get());
    }
    void savePdf(QString to = {}) {
        if (!view()) return;
        static const QRegularExpression odd("[/\\\\:*?\"<>|\\x00-\\x1f]+");
        if (to.isEmpty()) to = QFileDialog::getSaveFileName(this, "Save as PDF", b->downloadDir + "/" + now->label().replace(odd, " ").trimmed().left(120) + ".pdf", "PDF (*.pdf)");
        if (to.isEmpty()) return;
        auto* page = view()->page();
        auto done = std::make_shared<QMetaObject::Connection>();
        *done = connect(page, &QWebEnginePage::pdfPrintingFinished, this, [this, done](const QString& f, bool ok) { disconnect(*done); tell(ok ? "saved " + QString(f).replace(QDir::homePath(), "~") : "could not write the PDF"); });
        page->printToPdf(to);
    }
    void toggleTools() { if (toolsOf == now && tools) closeTools(); else if (view()) openTools(); }
    void openTools() {
        closeTools();
        toolsOf = now;
        tools = new QWebEngineView;
        tools->setPage(new QWebEnginePage(profile, tools));
        upright->addWidget(tools);
        upright->setSizes({upright->height() * 6 / 10, upright->height() * 4 / 10});
        view()->page()->setDevToolsPage(tools->page());
        connect(tools->page(), &QWebEnginePage::windowCloseRequested, this, [this] { closeTools(); });
    }
    void closeTools() {
        if (!tools) return;
        if (toolsOf && toolsOf->view) toolsOf->view->page()->setDevToolsPage(nullptr);
        tools->hide();
        tools->deleteLater();
        tools = nullptr, toolsOf = nullptr;
    }
    void placeTools() { if (tools) tools->setVisible(toolsOf == now); }
    bool wasMaximized = false;
    void fullScreen(bool on) {
        if (on == isFullScreen() && on == chromeHidden) return;
        chromeHidden = on;
        nav->setVisible(!on);
        frame->layout()->setContentsMargins(on ? 0 : 1, on ? 0 : 1, on ? 0 : 1, on ? 0 : 1);      // the page to the very edge
        frame->setProperty("full", on);
        frame->style()->polish(frame);
        if (on) { wasMaximized = isMaximized(); drawer->hide(); showFullScreen(); } else if (wasMaximized) showMaximized(); else showNormal();
        layoutTabs();
        escapeWanted();
    }

    void mainMenu(QPoint at) {
        QMenu m(this);
        for (const Command& c : commands) if (c.menu) { if (!c.run) m.addSeparator(); else m.addAction(c.name + "\t" + keysShown(c.keys), this, c.run); }
        m.exec(at - QPoint(m.sizeHint().width(), 0));
    }
    void pageMenu(View* v, QPoint at) {
        auto* r = v->lastContextMenuRequest();
        if (!r) return;
        QMenu m(this);
        auto act = [&](const QString& name, QWebEnginePage::WebAction a) { m.addAction(name, v, [v, a] { v->page()->triggerAction(a); }); };
        using R = QWebEngineContextMenuRequest;
        QUrl link = r->linkUrl(), media = r->mediaUrl();
        QString sel = r->selectedText().trimmed();
        for (const QString& s : r->spellCheckerSuggestions().mid(0, 5)) m.addAction(s, v, [v, s] { v->page()->replaceMisspelledWord(s); });
        if (!r->spellCheckerSuggestions().isEmpty()) m.addSeparator();
        if (!link.isEmpty()) {
            Tab* t = v->tab;
            m.addAction("open in a new tab", this, [this, link, t] { newTab(link, false, t); });
            m.addAction("open beside this page", this, [this, link, t] { if (t == right) select(left); Tab* n = newTab(link, false, t); beside(n); });
            if (!priv) m.addAction("open in a private window", this, [this, link] { newWindow(true)->newTab(link); });
            act("save the link's file", QWebEnginePage::DownloadLinkToDisk);
            m.addAction("copy the link", this, [link] { QGuiApplication::clipboard()->setText(link.toString(QUrl::FullyEncoded)); });
            m.addSeparator();
        }
        if (r->mediaType() == R::MediaTypeImage) {
            Tab* t = v->tab;
            m.addAction("open the picture in a new tab", this, [this, media, t] { newTab(media, true, t); });
            act("save the picture", QWebEnginePage::DownloadImageToDisk);
            act("copy the picture", QWebEnginePage::CopyImageToClipboard);
            act("copy the picture's address", QWebEnginePage::CopyImageUrlToClipboard);
            m.addSeparator();
        } else if (r->mediaType() == R::MediaTypeVideo || r->mediaType() == R::MediaTypeAudio) {
            act(r->mediaFlags() & R::MediaPaused ? "play" : "pause", QWebEnginePage::ToggleMediaPlayPause);
            act("loop", QWebEnginePage::ToggleMediaLoop);
            act("controls", QWebEnginePage::ToggleMediaControls);
            act("save the file", QWebEnginePage::DownloadMediaToDisk);
            m.addSeparator();
        }
        if (r->isContentEditable()) {
            act("undo", QWebEnginePage::Undo), act("redo", QWebEnginePage::Redo);
            m.addSeparator();
            act("cut", QWebEnginePage::Cut), act("copy", QWebEnginePage::Copy), act("paste", QWebEnginePage::Paste), act("paste as plain text", QWebEnginePage::PasteAndMatchStyle), act("select all", QWebEnginePage::SelectAll);
            m.addSeparator();
        } else if (!sel.isEmpty()) {
            act("copy", QWebEnginePage::Copy);
            m.addAction("search for “" + QString(sel).simplified().left(28).replace("&", "&&") + (sel.size() > 28 ? "…”" : "”"), this, [this, sel, v] { newTab(QUrl(searchUrl(sel.left(400).simplified())), true, v->tab); });
            m.addSeparator();
        }
        if (link.isEmpty() && sel.isEmpty() && r->mediaType() == R::MediaTypeNone && !r->isContentEditable()) {
            act("back", QWebEnginePage::Back), act("forward", QWebEnginePage::Forward), act("reload", QWebEnginePage::Reload);
            m.addSeparator();
            m.addAction("bookmark", this, [this] { bookmark(); });
            act("save the page", QWebEnginePage::SavePage);
            m.addAction("print", this, [this] { print(); });
            act("source of the page", QWebEnginePage::ViewSource);
            m.addSeparator();
        }
        m.addAction("inspect", this, [this, v] { if (!tools || toolsOf != v->tab) openTools(); v->page()->triggerAction(QWebEnginePage::InspectElement); });
        m.exec(at);
    }

    // ================================================================ the window itself
    Qt::Edges edgesAt(const QPoint& global) const {
        if (isMaximized() || isFullScreen()) return {};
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
        if (obj == field && t == QEvent::KeyPress) return fieldKey(static_cast<QKeyEvent*>(ev));
        if (obj == find && t == QEvent::KeyPress) {
            auto* k = static_cast<QKeyEvent*>(ev);
            if (k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) { findNext(k->modifiers() & Qt::ShiftModifier); return true; }
        }
        if ((obj == mid || obj == frame) && t == QEvent::Resize) QTimer::singleShot(0, this, [this] { placeOver(); });
        if (t != QEvent::MouseButtonPress && t != QEvent::MouseMove && t != QEvent::MouseButtonDblClick) return false;
        auto* w = qobject_cast<QWidget*>(obj);
        if (!w || w->window() != this) return false;
        auto* m = static_cast<QMouseEvent*>(ev);
        QPoint at = m->globalPosition().toPoint();
        if (t == QEvent::MouseMove) {
            Qt::Edges e = m->buttons() ? Qt::Edges() : edgesAt(at);
            if (bool(e) != edgeCursor) {
                edgeCursor = bool(e);
                if (!e) QGuiApplication::restoreOverrideCursor();
                else QGuiApplication::setOverrideCursor(e == (Qt::TopEdge | Qt::LeftEdge) || e == (Qt::BottomEdge | Qt::RightEdge) ? Qt::SizeFDiagCursor
                                                        : e == (Qt::TopEdge | Qt::RightEdge) || e == (Qt::BottomEdge | Qt::LeftEdge) ? Qt::SizeBDiagCursor
                                                        : e & (Qt::LeftEdge | Qt::RightEdge) ? Qt::SizeHorCursor : Qt::SizeVerCursor);
            }
            return false;
        }
        bool drag = w == nav || w == title || w == stripRow;
        if (t == QEvent::MouseButtonDblClick) { if (drag) { if (isMaximized()) showNormal(); else showMaximized(); } return drag; }
        if (m->button() == Qt::BackButton || m->button() == Qt::ForwardButton) { if (view()) { if (m->button() == Qt::BackButton) view()->back(); else view()->forward(); } return true; }
        if (together(now)) {                                    // the page pressed is the one in front
            Tab* other = now == left ? right : left;
            if (other->view && other->view->isAncestorOf(w)) select(other);
        }
        // a press beside what lies over the page puts it away
        if (!veil->isHidden() && w != box && !box->isAncestorOf(w)) { closeField(); if (w == veil || w == address) return true; }
        if (!sitePanel->isHidden() && w != sitePanel && !sitePanel->isAncestorOf(w) && w != shieldBtn) { sitePanel->hide(); escapeWanted(); }
        if (m->button() == Qt::LeftButton && windowHandle()) {
            if (Qt::Edges e = edgesAt(at)) { windowHandle()->startSystemResize(e); return true; }
            if (drag) { windowHandle()->startSystemMove(); return true; }
        }
        return false;
    }
    bool fieldKey(QKeyEvent* k) {
        switch (k->key()) {
            case Qt::Key_Down: offers->move(1); return true;
            case Qt::Key_Up: offers->move(-1); return true;
            case Qt::Key_Tab: offers->move(1); return true;
            case Qt::Key_Backtab: offers->move(-1); return true;
            case Qt::Key_Escape: closeField(); return true;
            case Qt::Key_Return: case Qt::Key_Enter:
                inNewTab = k->modifiers() & (Qt::AltModifier | Qt::ShiftModifier);
                offers->choose();
                inNewTab = false;
                return true;
            default: return false;
        }
    }
    void present() { show(); if (isMinimized()) showNormal(); raise(); activateWindow(); }
    void fit(int w, int h) {
        QScreen* s = screen() ? screen() : QApplication::primaryScreen();
        if (s) { QRect room = s->availableGeometry(); w = std::min(w, room.width() - 32); h = std::min(h, room.height() - 32); }
        resize(std::max(520, w), std::max(360, h));
    }
    void restyle() {                                              // the desktop's look changed
        for (Tab* t : tabs()) {
            applyDark(t);
            if (t->view && !t->asleep && t->url.toString() == HOME_URL) t->view->reload();
        }
        buildPins();
        snug();
        for (Tab* t : tabs()) if (t->reading && t->view) t->view->page()->runJavaScript(reader::relook(T, S.text("paper", "desktop")), QWebEngineScript::ApplicationWorld);
        update();
    }

    // ---------------------------------------------------------------- the tabs, written down and brought back
    static QByteArray pastOf(Tab* t) {                          // its back and forward list, as the engine writes it (no passwords in it)
        if (!t->view || !t->view->history()->count()) return t->past;
        QByteArray past;
        QDataStream out(&past, QIODevice::WriteOnly);
        out << *t->view->history();
        return past;
    }
    QJsonObject tabJson(Tab* t) const {
        QJsonObject o{{"u", t->url.isEmpty() ? HOME_URL : t->url.toString()}, {"t", t->title.left(300)}};
        if (t == now) o["now"] = true;
        if (!t->view || t->view->history()->count() > 1)
            if (QByteArray past = pastOf(t); !past.isEmpty() && past.size() < 200000) o["past"] = QString::fromLatin1(qCompress(past).toBase64());
        if (together(t)) o["side"] = t == left ? "left" : "right";
        return o;
    }
    QJsonObject session() const {
        std::function<QJsonArray(QTreeWidgetItem*)> below = [&](QTreeWidgetItem* i) {
            QJsonArray a;
            for (int k = 0; k < i->childCount(); k++) {
                auto* c = i->child(k);
                Tab* t = TabTree::tabOf(c);
                QJsonObject o = t ? tabJson(t) : QJsonObject{{"g", c->text(0)}, {"open", c->isExpanded()}};
                if (c->childCount()) o["c"] = below(c);
                a.append(o);
            }
            return a;
        };
        QJsonArray p;
        for (Tab* t : pinned) p.append(tabJson(t));
        return {{"w", width()}, {"h", height()}, {"pinned", p}, {"tree", below(tree->invisibleRootItem())}};
    }
    void restore(const QJsonObject& o) {
        Tab* front = nullptr;
        auto made = [&](const QJsonObject& x) {
            auto* t = new Tab;
            QString u = x.value("u").toString();
            t->url = QUrl(OLD_HOME_URLS.contains(u) || u.isEmpty() ? HOME_URL : u), t->title = x.value("t").toString(), t->used = QDateTime::currentSecsSinceEpoch();
            if (x.contains("past")) t->past = qUncompress(QByteArray::fromBase64(x.value("past").toString().toLatin1()));
            if (x.value("now").toBool()) front = t;
            if (x.value("side") == "left") left = t;
            if (x.value("side") == "right") right = t;
            if (History::worth(u)) profile->requestIconForPageURL(t->url, 16, [me = QPointer<QObject>(this), this, t](const QIcon& i, const QUrl&, const QUrl&) { if (me && !ending && !i.isNull() && tabs().contains(t) && t->icon.isNull()) t->icon = i, tabLooks(t); });
            return t;
        };
        std::function<void(const QJsonArray&, QTreeWidgetItem*)> grow = [&](const QJsonArray& a, QTreeWidgetItem* up) {
            for (auto v : a) {
                QJsonObject x = v.toObject();
                QTreeWidgetItem* i = x.contains("g") ? tree->addGroup(x.value("g").toString()) : tree->addTabItem(made(x), up);
                grow(x.value("c").toArray(), i);
                if (x.contains("g")) i->setExpanded(x.value("open").toBool(true));
            }
        };
        for (auto v : o.value("pinned").toArray()) { Tab* t = made(v.toObject()); t->pinned = true; pinned << t; }
        grow(o.value("tree").toArray(), nullptr);
        if (!left || !right) left = right = nullptr;
        fit(o.value("w").toInt(1180), o.value("h").toInt(760));
        auto l = tabs();
        if (l.isEmpty()) newTab(QUrl(HOME_URL)); else select(front ? front : l.first());
    }
    void hideEvent(QHideEvent* e) override { if (saveSession && !ending) saveSession(); QMainWindow::hideEvent(e); }
    void quit() { if (saveSession) saveSession(); QCoreApplication::quit(); }
    void closeEvent(QCloseEvent* e) override {
        e->accept();
        bool lastOfKind = true, lastOfAll = true;
        for (Window* w : all) if (w != this) { lastOfAll = false; if (!w->priv) lastOfKind = false; }
        if (lastOfAll) { quit(); return; }
        if (!priv && lastOfKind && saveSession) saveSession();     // its tabs are the ones the next start brings back
        ending = true;
        if (priv || !lastOfKind) all.removeAll(this);
        else all.removeAll(this), saveSession = {};
        deleteLater();
        if (saveSession) saveSession();
    }
};

// ---------------------------------------------------------------- the page's side of it
inline Page::Page(QWebEngineProfile* profile, Window* w, Tab* t, QObject* parent) : QWebEnginePage(profile, parent), win(w), tab(t) {
}
inline bool Page::acceptNavigationRequest(const QUrl& url, NavigationType type, bool mainFrame) {
    if (!mainFrame) return url.scheme() != APP && !smallnet::ours(url);
    if (win->ending) return false;
    if (!smallnet::lets(this, url, type, mainFrame)) return false;
    if (url.scheme() == APP) {
        bool own = this->url().scheme() == APP;
        if (own && url.path() == "go") {                           // the start page's field
            QString q = QUrl::fromPercentEncoding(url.query(QUrl::FullyEncoded).mid(2).toLatin1());
            QTimer::singleShot(0, this, [this, q] { load(QUrl(toUrl(q))); });
            return false;
        }
        if (type == NavigationTypeLinkClicked && !own) return false;  // a web page has no business here
    }
    // before the page is there: what to stop on it, what to hide on it
    stopped = asked = took = 0, going = url;
    clock.start();
    bool dark = url.scheme() != APP && S.darkOn(url.host());
    if (settings()->testAttribute(QWebEngineSettings::ForceDarkMode) != dark) settings()->setAttribute(QWebEngineSettings::ForceDarkMode, dark);
    return true;
}
inline void View::contextMenuEvent(QContextMenuEvent* e) { win->pageMenu(this, e->globalPos()); }

// Every ordinary window's tabs, and the first one's as a plain list too: an older TRAWL reads that.
static void writeSession() {
    Window::stoppedThisWeek(true);
    QJsonArray windows, flat;
    for (Window* w : Window::all) {
        if (w->priv) continue;
        if (windows.isEmpty()) for (Tab* t : w->tabs()) flat.append(t->url.isEmpty() ? HOME_URL : t->url.toString());
        windows.append(w->session());
    }
    if (windows.isEmpty()) return;
    QJsonObject first = windows.first().toObject();
    writeJson(configDir() + "/state.json", {{"windows", windows}, {"tabs", flat}, {"w", first.value("w")}, {"h", first.value("h")}});
    S.save();
}
