// ui.hpp — LACQUER's window: the library as albums (or artists) patched together with cords (cables.hpp), one opened to
// its songs under its head (the cover, its colour, a play button), or as a plain list of songs under genre / artist /
// album panes; the sources at the side with their signs (the library, the queue, the automatic playlists, your
// playlists, radio, podcasts, the web); the equaliser with its profiles; "now playing" over the whole of it, a field of
// points with the queue at its side (field.hpp, queue.hpp); and the playing bar: the album's picture, what plays, the
// picture of its sound beside it (viz.hpp: seven to choose from), the buttons over the song's own wave (wave.hpp), and
// the menu behind one button. The colours of what plays are its cover's (tone.hpp). Inside a ZORIA session it wears
// the shell's look (theme.hpp reads the file the shell writes) and changes with it while it runs; anywhere else it has
// a look of its own.
#pragma once

#include "theme.hpp"
#include "play.hpp"
#include "viz.hpp"
#include "cables.hpp"
#include "field.hpp"
#include "queue.hpp"
#include "tone.hpp"
#include "wave.hpp"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDragEnterEvent>
#include <QFormLayout>
#include <QMimeData>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStackedWidget>
#include <QFileDialog>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QElapsedTimer>
#include <QProcess>
#include <QPushButton>
#include <QScrollBar>
#include <QSlider>
#include <QSplitter>
#include <QStatusBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <deque>
#include <memory>

namespace music {

inline QString clock(double s) {
    int t = int(std::max(0.0, s));
    return t >= 3600 ? QString("%1:%2:%3").arg(t / 3600).arg(t / 60 % 60, 2, 10, QChar('0')).arg(t % 60, 2, 10, QChar('0'))
                     : QString("%1:%2").arg(t / 60).arg(t % 60, 2, 10, QChar('0'));
}
inline QString stars(int n) { return QString(n, QChar(0x2605)) + QString(5 - n, QChar(0x2606)); }

// ---- the equaliser's curve: ten points to drag, the profile drawn through them
class Curve : public QWidget {
public:
    double gain[BANDS] = {};
    QColor ink, faint, text;
    int held = -1;
    std::function<void()> moved, released;
    Curve() { setMinimumHeight(96); setMouseTracking(true); setCursor(Qt::PointingHandCursor); }
    double xOf(int i) const { return 18 + (width() - 36) * double(i) / (BANDS - 1); }
    double yOf(double g) const { return 8 + (height() - 30) * (12 - g) / 24.0; }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(faint, 1));
        p.drawLine(QPointF(8, yOf(0)), QPointF(width() - 8, yOf(0)));
        QPainterPath path;
        for (int i = 0; i < BANDS; i++) {
            QPointF pt(xOf(i), yOf(gain[i]));
            if (i == 0) path.moveTo(pt);
            else { QPointF prev(xOf(i - 1), yOf(gain[i - 1])); double mx = (prev.x() + pt.x()) / 2; path.cubicTo(QPointF(mx, prev.y()), QPointF(mx, pt.y()), pt); }
        }
        QPainterPath fill = path;
        fill.lineTo(xOf(BANDS - 1), yOf(0)); fill.lineTo(xOf(0), yOf(0)); fill.closeSubpath();
        QColor wash = ink; wash.setAlphaF(0.14);
        p.fillPath(fill, wash);
        p.setPen(QPen(ink, 2));
        p.drawPath(path);
        QFont f = font(); f.setPointSizeF(std::max(7.0, f.pointSizeF() - 2)); p.setFont(f);
        for (int i = 0; i < BANDS; i++) {
            p.setPen(Qt::NoPen); p.setBrush(ink);
            p.drawEllipse(QPointF(xOf(i), yOf(gain[i])), i == held ? 6 : 4, i == held ? 6 : 4);
            p.setPen(text);
            QString hz = FREQ[i] >= 1000 ? QString::number(FREQ[i] / 1000) + "k" : QString::number(FREQ[i]);
            p.drawText(QRectF(xOf(i) - 20, height() - 18, 40, 16), Qt::AlignCenter, hz);
        }
    }
    int nearest(double x) const { int best = 0; for (int i = 1; i < BANDS; i++) if (std::fabs(xOf(i) - x) < std::fabs(xOf(best) - x)) best = i; return best; }
    void set(QMouseEvent* ev) {
        double g = 12 - (ev->position().y() - 8) * 24.0 / std::max(1, height() - 30);
        gain[held] = std::round(std::clamp(g, -12.0, 12.0) * 2) / 2;       // half a decibel a step
        update();
        if (moved) moved();
    }
    void mousePressEvent(QMouseEvent* ev) override { held = nearest(ev->position().x()); set(ev); }
    void mouseMoveEvent(QMouseEvent* ev) override { if (held >= 0) set(ev); }
    void mouseReleaseEvent(QMouseEvent*) override { held = -1; update(); if (released) released(); }
};

// ---- the signs on the transport's buttons, drawn here in the look's own colour. (Their characters in a font come out
// as the system's colour emoji: blue squares that belong to no look.)
inline QIcon sign(const QString& kind, const QColor& ink, int size = 22) {
    QPixmap pm(size * 2, size * 2);
    pm.setDevicePixelRatio(2);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(size / 24.0, size / 24.0);                         // every sign is drawn in a box of 24
    QPen line(ink, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    auto solid = [&](std::initializer_list<QPointF> pts) {
        QPainterPath path;
        bool first = true;
        for (auto& pt : pts) { if (first) path.moveTo(pt); else path.lineTo(pt); first = false; }
        path.closeSubpath();
        p.setPen(QPen(ink, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));       // the pen rounds the corners a little
        p.setBrush(ink);
        p.drawPath(path);
    };
    auto bar = [&](double x) { p.setPen(Qt::NoPen); p.setBrush(ink); p.drawRoundedRect(QRectF(x, 5.5, 2.6, 13), 1.2, 1.2); };
    if (kind == "play") solid({{8.5, 5.5}, {19, 12}, {8.5, 18.5}});
    else if (kind == "pause") { p.setPen(Qt::NoPen); p.setBrush(ink); p.drawRoundedRect(QRectF(6.5, 5, 4, 14), 1.3, 1.3); p.drawRoundedRect(QRectF(13.5, 5, 4, 14), 1.3, 1.3); }
    else if (kind == "next") { solid({{5.5, 6}, {14.5, 12}, {5.5, 18}}); bar(16.2); }
    else if (kind == "previous") { solid({{18.5, 6}, {9.5, 12}, {18.5, 18}}); bar(5.2); }
    else if (kind == "forward") { solid({{3.5, 6.5}, {11, 12}, {3.5, 17.5}}); solid({{12.5, 6.5}, {20, 12}, {12.5, 17.5}}); }
    else if (kind == "back") { solid({{20.5, 6.5}, {13, 12}, {20.5, 17.5}}); solid({{11.5, 6.5}, {4, 12}, {11.5, 17.5}}); }
    else if (kind == "shuffle") {
        p.setPen(line); p.setBrush(Qt::NoBrush);
        QPainterPath a, b;
        a.moveTo(3.5, 7.5); a.lineTo(7, 7.5); a.cubicTo(11.5, 7.5, 11.5, 16.5, 16, 16.5); a.lineTo(19.5, 16.5);
        b.moveTo(3.5, 16.5); b.lineTo(7, 16.5); b.cubicTo(11.5, 16.5, 11.5, 7.5, 16, 7.5); b.lineTo(19.5, 7.5);
        p.drawPath(a); p.drawPath(b);
        p.drawPolyline(QPolygonF({{17.5, 5.2}, {20, 7.5}, {17.5, 9.8}}));
        p.drawPolyline(QPolygonF({{17.5, 14.2}, {20, 16.5}, {17.5, 18.8}}));
    } else if (kind == "repeat" || kind == "repeat-one") {
        p.setPen(line); p.setBrush(Qt::NoBrush);
        QPainterPath top, bottom;
        top.moveTo(4.5, 11); top.lineTo(4.5, 10); top.quadTo(4.5, 7, 7.5, 7); top.lineTo(18.5, 7);
        bottom.moveTo(19.5, 13); bottom.lineTo(19.5, 14); bottom.quadTo(19.5, 17, 16.5, 17); bottom.lineTo(5.5, 17);
        p.drawPath(top); p.drawPath(bottom);
        p.drawPolyline(QPolygonF({{16.3, 4.6}, {18.8, 7}, {16.3, 9.4}}));
        p.drawPolyline(QPolygonF({{7.7, 14.6}, {5.2, 17}, {7.7, 19.4}}));
        if (kind == "repeat-one") { p.setPen(QPen(ink, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); p.drawPolyline(QPolygonF({{10.9, 10.9}, {12.3, 9.9}, {12.3, 14.3}})); }
    } else if (kind == "volume") {
        solid({{4.5, 9.8}, {8, 9.8}, {12, 6.5}, {12, 17.5}, {8, 14.2}, {4.5, 14.2}});
        p.setPen(line); p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(10.5, 8.2, 7.6, 7.6), -50 * 16, 100 * 16);
        p.drawArc(QRectF(8.5, 5, 14, 14), -45 * 16, 90 * 16);
    } else if (kind == "menu") {
        p.setPen(line);
        for (double y : {7.0, 12.0, 17.0}) p.drawLine(QPointF(5, y), QPointF(19, y));
    } else if (kind == "note") {
        p.setPen(line); p.setBrush(ink);
        p.drawEllipse(QPointF(8.3, 17), 2.6, 2.1);
        p.drawEllipse(QPointF(16.8, 15), 2.6, 2.1);
        p.setBrush(Qt::NoBrush);
        p.drawPolyline(QPolygonF({{10.8, 17}, {10.8, 6.8}, {19.3, 4.8}, {19.3, 15}}));
    }
    return QIcon(pm);
}

// ---- the Nerd Font's glyphs (Symbols Nerd Font: ZORIA carries it, and it is a package of its own anywhere else): the
// signs of the sources, the buttons and the pictures. Without the font the transport keeps the signs drawn above and
// the sources go without.
inline QString nerdFamily() {
    static const QString f = [] {
        const QStringList have = QFontDatabase::families();
        for (const char* n : {"Symbols Nerd Font", "Symbols Nerd Font Mono"}) if (have.contains(n)) return QString(n);
        return QString();
    }();
    return f;
}
inline QIcon glyph(char32_t code, const QColor& ink, int size = 22) {
    if (nerdFamily().isEmpty() || !code) return QIcon();
    QPixmap pm(size * 2, size * 2);
    pm.setDevicePixelRatio(2);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::TextAntialiasing);
    QFont f(nerdFamily());
    f.setPixelSize(int(size * 0.92));
    p.setFont(f);
    p.setPen(ink);
    p.drawText(QRectF(0, 0, size, size), Qt::AlignCenter, QString::fromUcs4(&code, 1));
    return QIcon(pm);
}
inline char32_t glyphOf(const QString& kind) {
    static const QHash<QString, char32_t> g = {
        {"play", 0xF040A}, {"pause", 0xF03E4}, {"next", 0xF04AD}, {"previous", 0xF04AE}, {"forward", 0xF11F8}, {"back", 0xF11F9},
        {"shuffle", 0xF049F}, {"repeat", 0xF0456}, {"repeat-one", 0xF0458}, {"volume", 0xF057E}, {"equaliser", 0xF066A},
        {"now", 0xF0293}, {"music", 0xF075A}, {"queue", 0xF0411}, {"auto", 0xF0068}, {"playlist", 0xF0CB8}, {"radio", 0xF0439},
        {"podcast", 0xF0994}, {"web", 0xF01E7}, {"album", 0xF0025}, {"artist", 0xF0004}, {"menu", 0xF035C}, {"save", 0xF01DA}, {"search", 0xF0349}, {"add", 0xF0415}};
    return g.value(kind, 0);
}
// a button's sign: the font's glyph when the font is there, else the one drawn here
inline QIcon signOf(const QString& kind, const QColor& ink, int size = 22) {
    QIcon i = glyph(glyphOf(kind), ink, size);
    return i.isNull() ? sign(kind, ink, size) : i;
}

// ---- a picture that can be clicked, and the bar with the cover's colour let into its ground from the left
class ClickLabel : public QLabel {
public:
    std::function<void()> clicked;
    void mousePressEvent(QMouseEvent* ev) override { if (ev->button() == Qt::LeftButton && clicked) clicked(); }
};
class Wash : public QWidget {
public:
    QColor ground, deep, line;
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(), ground);
        QLinearGradient g(0, 0, width() * 0.7, 0);
        QColor none = deep;
        none.setAlphaF(0);
        g.setColorAt(0, deep), g.setColorAt(1, none);
        p.fillRect(rect(), g);
        p.fillRect(0, 0, width(), 1, line);
    }
};

// ---- questions and choices: one window for each kind, wide enough to read and never smaller than its minimum
inline bool askText(QWidget* parent, const QString& title, const QString& label, QString& value, const QString& placeholder = QString()) {
    QDialog d(parent);
    d.setWindowTitle(title);
    d.setMinimumSize(480, 150);
    auto* col = new QVBoxLayout(&d);
    col->setContentsMargins(18, 16, 18, 14);
    col->setSpacing(10);
    auto* l = new QLabel(label);
    l->setWordWrap(true);
    auto* edit = new QLineEdit(value);
    edit->setPlaceholderText(placeholder);
    edit->selectAll();
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    col->addWidget(l);
    col->addWidget(edit);
    col->addStretch(1);
    col->addWidget(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    if (d.exec() != QDialog::Accepted) return false;
    value = edit->text().trimmed();
    return true;
}
inline void tellUser(QWidget* parent, const QString& title, const QString& text) {
    QDialog d(parent);
    d.setWindowTitle(title);
    d.setMinimumSize(460, 170);
    auto* col = new QVBoxLayout(&d);
    col->setContentsMargins(18, 16, 18, 14);
    auto* l = new QLabel(text);
    l->setWordWrap(true);
    l->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok);
    col->addWidget(l, 1);
    col->addWidget(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    d.exec();
}
// a file or a folder to choose: the toolkit's own chooser in the player's look, opened large enough to work in
inline QString chooseFile(QWidget* parent, const QString& title, const QString& from, const QString& filter, bool folder) {
    QFileDialog d(parent, title, from, filter);
    d.setOption(QFileDialog::DontUseNativeDialog, true);
    d.setFileMode(folder ? QFileDialog::Directory : QFileDialog::ExistingFile);
    if (folder) d.setOption(QFileDialog::ShowDirsOnly, true);
    d.setMinimumSize(820, 540);
    d.resize(900, 600);
    d.setViewMode(QFileDialog::Detail);
    return d.exec() == QDialog::Accepted && !d.selectedFiles().isEmpty() ? d.selectedFiles().first() : QString();
}

// Outside a ZORIA session there is no look to follow (the shell has written none): LACQUER then wears its own, a dark
// slate with the amber of a valve's glow and the system's font. Inside one, the shell's look is taken as it is.
inline apptheme::Theme ownLook(apptheme::Theme t) {
    if (QFile::exists(apptheme::path())) return t;
    t.preset = "LACQUER", t.dark = true;
    t.bg = "#14161a", t.bgAlt = "#1b1e24", t.bgRaised = "#252932", t.surface = "#1b1e24";
    t.fg = "#eceef2", t.fgDim = "#9aa0ab", t.fgFaint = "#5d636e", t.line = "#c9a45a", t.lineDim = "#2f343d";
    t.accent = "#f0a53a", t.onAccent = "#17120a", t.critical = "#ff5f56", t.amber = "#f0c24a", t.live = "#f0a53a";
    t.font = QFontDatabase::systemFont(QFontDatabase::GeneralFont).family(), t.fontDisplay = t.font;
    t.fontSmall = 12, t.fontNormal = 14, t.fontLarge = 16, t.radius = 8, t.gap = 8, t.pad = 12, t.uiScale = 100;
    t.surfaceStyle = "flat";
    return t;
}

class Window : public QMainWindow {
public:
    Engine* e;
    apptheme::Theme T;
    QJsonObject cfg;
    QString cfgFile = configDir() + "/config.json";
    std::vector<Track> shown;                  // what the source selected holds, before the panes and the search narrow it
    QString source = "albums";                 // albums | artists | library (every song) | queue | web | radio | auto:NAME | list:NAME | pod:URL
    QString opened;                            // the album (or artist) opened from the cords, by its key

    QListWidget *sources = new QListWidget, *genres = new QListWidget, *artists = new QListWidget, *albums = new QListWidget;
    QTreeWidget* tracks = new QTreeWidget;
    QLineEdit* search = new QLineEdit;
    QWidget *browser = new QWidget, *eqBox = new QWidget;
    Curve* curve = new Curve;
    QComboBox* profiles = new QComboBox;
    QPushButton* eqOn = new QPushButton("On");
    Tap tap;                                                   // the sound, read a second time for the pictures
    Visual* viz;                                               // beside the cover in the bar
    Stage* stage;                                              // "now playing": the field, or one of the seven large
    Covers covers;                                             // the albums' pictures, read in the background
    After after;                                               // which album was heard after which
    Cables* cables;
    Tone tone, toneFrom, toneTo;                               // the cover's colours, going over from the last one's
    QElapsedTimer toneSince;
    QTimer toneTick;
    QImage coverNow;
    QList<QToolButton*> modeButtons;                           // the pictures to choose from, under each
    QElapsedTimer sincePos;                                    // the place in the song between mpv's word on it
    double lastPos = -1;
    ClickLabel* cover = new ClickLabel;
    QLabel *title = new QLabel, *byline = new QLabel, *posLabel = new QLabel("0:00"), *lenLabel = new QLabel("0:00");
    SeekBar* seek = new SeekBar;
    QSlider* vol = new QSlider(Qt::Horizontal);
    QToolButton *playBtn = new QToolButton, *shuffleBtn = new QToolButton, *repeatBtn = new QToolButton;
    QAction *actShuffle = nullptr, *actBrowser = nullptr, *actEq = nullptr;
    bool seeking = false, filling = false;
    QList<QToolButton*> signs;                                  // the transport's buttons: their signs are drawn again when the look changes
    QLabel* volSign = new QLabel;
    QStackedWidget* pages = new QStackedWidget;                 // 0: the library, 1: "now playing" over the whole window
    QWidget* queuePanel = new QWidget;                          // the queue at its side: how much is left over what comes
    QLabel* nextHead = new QLabel;
    QueueList* upNext = new QueueList;
    QueueLook queueLook;
    QString nextFor;                                           // the queue it was last filled for
    Wash* bar = new Wash;
    QWidget *seekBox = new QWidget, *transportBox = new QWidget, *sideBox = new QWidget;
    QToolButton *eqBtn = new QToolButton, *nowBtn = new QToolButton, *menuBtn = new QToolButton, *backBtn = new QToolButton;
    QMenu* whole = nullptr;                                     // the application's menu, behind one button
    bool panesOn = true;
    // an album chosen: its head over the songs
    QWidget* albumHead = new QWidget;
    QLabel *headCover = new QLabel, *headKind = new QLabel("ALBUM"), *headTitle = new QLabel, *headBy = new QLabel;
    QToolButton* headPlay = new QToolButton;
    QString headFor;
    // the library's page and the web's, beside the sources
    QStackedWidget* rightPages = new QStackedWidget;
    QWidget* webPage = new QWidget;
    QLineEdit* webQuery = new QLineEdit;
    QPushButton* webGo = new QPushButton("Search");
    QComboBox* webFormat = new QComboBox;
    QTreeWidget* webList = new QTreeWidget;
    QList<QLabel*> foreignText() const { return {title, byline, nextHead, headTitle, headBy, webNote}; }
    QLabel *webNote = new QLabel, *webHead = new QLabel("From the web");
    QPushButton *webPlay = new QPushButton("Play"), *webQueue = new QPushButton("Add to the queue"), *webSave = new QPushButton("Save to the library");
    std::vector<WebItem> webResults;
    WebItem webWhole;                                          // what a pasted playlist link is, as a whole
    QProcess *webAsk = nullptr, *webGet = nullptr;
    QStringList webWaiting;                                    // links still to save, one after another
    QHash<QString, Track> streams;                             // stations and episodes, by their address: what the bar calls them
    QNetworkAccessManager net;
    int sortColumn = -1;
    Qt::SortOrder sortOrder = Qt::AscendingOrder;
    QString coverFor;
    enum { COL_N, COL_TITLE, COL_ARTIST, COL_ALBUM, COL_GENRE, COL_RATING, COL_PLAYS, COL_TIME };

    explicit Window(Engine* engine) : e(engine), viz(new Visual(&tap, false)), stage(new Stage(&tap)), cables(new Cables(&covers, &after)) {
        cfg = readObject(cfgFile);
        setWindowTitle("LACQUER");
        resize(1040, 680);
        after.load();
        if (const QString from = cfg.value("source").toString(); from == "artists" || from == "library") source = from;
        panesOn = cfg.value("browser").toBool(true);
        build();
        menus();
        covers.ready = [this] { cables->update(); upNext->viewport()->update(); };
        toneTick.setInterval(33);
        QObject::connect(&toneTick, &QTimer::timeout, this, [this] { toneStep(); });
        T = ownLook(apptheme::load());
        restyle();
        apptheme::watch(this, [this](const apptheme::Theme& t) { T = ownLook(t); restyle(); });
        e->changed.push_back([this] { refreshBar(); });
        e->trackChanged.push_back([this] { markPlaying(); });
        e->heard.push_back([this](const QString& path) { if (const Track* t = find(path); t && !Engine::isStream(path)) after.heard(albumKey(*t)); });
        for (Visual* v : {viz, static_cast<Visual*>(stage)}) {
            v->place = [this] { return place(); };
            v->sounding = [this] { return e->playing(); };
        }
        viz->picked = [this](int m) { setVisual(m); };
        stage->picked = [this](int m) { cfg["stage"] = visualModes()[size_t(m)].id; saveCfg(); };
        stage->progress = [this] { return e->length > 0 ? std::clamp(place() / e->length, 0.0, 1.0) : -1.0; };
        stage->setMode(visualIndex(cfg.value("stage").toString("field")));
        viz->clicked = [this] { showNow(true); };
        setVisual(visualIndex(cfg.value("visual").toString("bars")), false);
        for (auto& t : webNames()) streams[t.path] = t;        // the web's songs a queue may hold, by name
        auto* tick = new QTimer(this);
        QObject::connect(tick, &QTimer::timeout, this, [this] { syncTap(); });
        tick->start(200);
        e->restoreSession();                                   // the queue and the place in it, as they were left
        e->shuffle = cfg.value("shuffle").toBool();
        e->repeat = cfg.value("repeat").toInt();
        e->setGain(cfg.value("gain").toString("no"));
        setAcceptDrops(true);
        e->setVolume(cfg.contains("volume") ? cfg.value("volume").toDouble() : 100);
        eqBox->setVisible(cfg.value("equaliser").toBool(false));          // under the button at the bar's right
        eqBtn->setChecked(!eqBox->isHidden());
        syncEq();
        rescan();
    }
    void saveCfg() {
        cfg["shuffle"] = e->shuffle, cfg["repeat"] = e->repeat, cfg["volume"] = e->volume, cfg["gain"] = e->gain;
        cfg["browser"] = panesOn, cfg["equaliser"] = !eqBox->isHidden();
        writeObject(cfgFile, cfg);
    }
    QStringList folders() const {
        QStringList out;
        for (const QJsonValue& v : cfg.value("folders").toArray()) out << v.toString();
        if (out.isEmpty()) out << QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
        return out;
    }

    // ---------------------------------------------------------------- the pieces
    void build() {
        auto* central = new QWidget;
        auto* outer = new QVBoxLayout(central);
        outer->setContentsMargins(0, 0, 0, 0);
        outer->setSpacing(0);
        auto* split = new QSplitter(Qt::Horizontal);
        sources->setObjectName("sources");
        sources->setFixedWidth(196);
        split->addWidget(sources);

        auto* right = new QWidget;
        auto* col = new QVBoxLayout(right);
        col->setContentsMargins(10, 8, 10, 8);
        col->setSpacing(8);
        auto* libPage = new QWidget;
        auto* lib = new QVBoxLayout(libPage);
        lib->setContentsMargins(0, 0, 0, 0);
        lib->setSpacing(8);
        auto* top = new QHBoxLayout;                            // over the library in all its shapes: the way back, and the search
        search->setPlaceholderText("Search the library");
        search->setClearButtonEnabled(true);
        backBtn->setObjectName("goBack");
        backBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        backBtn->setCursor(Qt::PointingHandCursor);
        backBtn->setToolTip("Back to the cords (Esc)");
        backBtn->hide();
        QObject::connect(backBtn, &QToolButton::clicked, this, [this] { closeAlbum(); });
        top->addWidget(backBtn);
        top->addStretch(1);
        top->addWidget(search, 1);
        for (QLabel* l : foreignText()) l->setTextFormat(Qt::PlainText);      // a song's tags and the web's titles are text, never markup
        col->addLayout(top);
        auto* panes = new QHBoxLayout(browser);
        panes->setContentsMargins(0, 0, 0, 0);
        panes->setSpacing(8);
        for (auto [w, name] : {std::pair{genres, "Genre"}, std::pair{artists, "Artist"}, std::pair{albums, "Album"}}) {
            auto* box = new QVBoxLayout;
            auto* head = new QLabel(name);
            head->setObjectName("paneHead");
            box->addWidget(head);
            box->addWidget(w);
            w->setObjectName("pane");
            w->setMaximumHeight(150);
            panes->addLayout(box);
            QObject::connect(w, &QListWidget::currentRowChanged, this, [this, w] { if (!filling) narrowed(w); });
        }
        lib->addWidget(browser);
        // an album's head: its cover, its name large, who and when, and a play button, on the cover's own colour
        albumHead->setObjectName("albumHead");
        albumHead->hide();
        auto* headRow = new QHBoxLayout(albumHead);
        headRow->setContentsMargins(16, 16, 16, 16);
        headRow->setSpacing(18);
        headCover->setFixedSize(132, 132);
        headCover->setObjectName("cover");
        headCover->setAlignment(Qt::AlignCenter);
        headRow->addWidget(headCover);
        auto* headCol = new QVBoxLayout;
        headCol->setSpacing(4);
        headKind->setObjectName("headKind");
        headTitle->setObjectName("headTitle");
        headTitle->setWordWrap(true);
        headBy->setObjectName("headBy");
        headPlay->setObjectName("play");
        headPlay->setToolTip("Play the album");
        headPlay->setCursor(Qt::PointingHandCursor);
        headCol->addStretch(1);
        headCol->addWidget(headKind);
        headCol->addWidget(headTitle);
        headCol->addWidget(headBy);
        headCol->addSpacing(8);
        headCol->addWidget(headPlay, 0, Qt::AlignLeft);
        headRow->addLayout(headCol, 1);
        lib->addWidget(albumHead);
        QObject::connect(headPlay, &QToolButton::clicked, this, [this] { if (tracks->topLevelItemCount()) playFrom(tracks->topLevelItem(0)); });
        tracks->setObjectName("tracks");
        tracks->setHeaderLabels({"#", "Title", "Artist", "Album", "Genre", "Rating", "Plays", "Time"});
        tracks->setRootIsDecorated(false);
        tracks->setUniformRowHeights(true);
        tracks->setAlternatingRowColors(false);
        tracks->setSelectionMode(QAbstractItemView::ExtendedSelection);
        tracks->setContextMenuPolicy(Qt::CustomContextMenu);
        tracks->header()->setStretchLastSection(false);
        tracks->header()->setSectionResizeMode(COL_TITLE, QHeaderView::Stretch);
        for (int c : {COL_N, COL_RATING, COL_PLAYS, COL_TIME}) tracks->header()->setSectionResizeMode(c, QHeaderView::ResizeToContents);
        tracks->setColumnWidth(COL_ARTIST, 150), tracks->setColumnWidth(COL_ALBUM, 140), tracks->setColumnWidth(COL_GENRE, 84);
        lib->addWidget(tracks, 1);
        rightPages->addWidget(libPage);
        buildWeb();
        rightPages->addWidget(webPage);
        rightPages->addWidget(cables);
        cables->playing = [this] { return playingKey(); };
        cables->sounding = [this] { return e->playing(); };
        cables->opened = [this](int i) { openAlbum(cables->albums[size_t(i)].key); };
        cables->played = [this](int i) { e->play(cables->albums[size_t(i)].paths, 0); };
        cables->menu = [this](int i, const QPoint& at) { albumMenu(i, at); };
        col->addWidget(rightPages, 1);

        // the equaliser
        eqBox->setObjectName("eqBox");
        auto* eqCol = new QVBoxLayout(eqBox);
        eqCol->setContentsMargins(10, 8, 10, 6);
        auto* eqTop = new QHBoxLayout;
        auto* eqHead = new QLabel("Equaliser");
        eqHead->setObjectName("paneHead");
        eqOn->setCheckable(true);
        auto* save = new QPushButton("Save as…");
        auto* forget = new QPushButton("Forget");
        eqTop->addWidget(eqHead);
        eqTop->addWidget(profiles);
        eqTop->addWidget(eqOn);
        eqTop->addStretch(1);
        eqTop->addWidget(save);
        eqTop->addWidget(forget);
        eqCol->addLayout(eqTop);
        eqCol->addWidget(curve);
        col->addWidget(eqBox);
        split->addWidget(right);
        split->setStretchFactor(1, 1);
        split->setChildrenCollapsible(false);
        split->setSizes({196, 4000});                           // the sources' pane no wider than the sources
        pages->addWidget(split);
        // "now playing": the field over the whole page, the queue let into its right side
        auto* side = new QVBoxLayout(queuePanel);
        side->setContentsMargins(10, 22, 12, 12);
        side->setSpacing(8);
        queuePanel->setObjectName("queuePanel");
        nextHead->setObjectName("nextHead");
        nextHead->setContentsMargins(8, 0, 0, 0);
        upNext->setObjectName("upNext");
        upNext->setAccessibleName("Up next");
        queueLook.covers = &covers;
        upNext->setItemDelegate(new QueueRow(queueLook, upNext));
        side->addWidget(nextHead);
        side->addWidget(upNext, 1);
        queuePanel->setParent(stage);
        stage->panel = queuePanel;
        pages->addWidget(stage);
        auto rowAt = [this](int row) { return upNext->item(row)->data(ROLE_AT).toInt(); };
        QObject::connect(upNext, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* it) { e->playAt(it->data(ROLE_AT).toInt()); });
        upNext->taken = [this, rowAt](int row) { e->dequeue({rowAt(row)}); };
        upNext->started = [this, rowAt](int row) { e->playAt(rowAt(row)); };
        upNext->moved = [this, rowAt](int from, int by) { if (from < upNext->count()) moveNext(rowAt(from), by); };
        QObject::connect(upNext, &QWidget::customContextMenuRequested, this, [this](const QPoint& p) {
            auto* it = upNext->itemAt(p);
            if (!it) return;
            const int at = it->data(ROLE_AT).toInt();
            QMenu m(this);
            QObject::connect(m.addAction("Play"), &QAction::triggered, this, [this, at] { e->playAt(at); });
            QAction* up = m.addAction("Earlier (Alt+Up)");
            up->setEnabled(at > e->at + 1);
            QObject::connect(up, &QAction::triggered, this, [this, at] { moveNext(at, -1); });
            QAction* down = m.addAction("Later (Alt+Down)");
            down->setEnabled(at + 1 < e->queue.size());
            QObject::connect(down, &QAction::triggered, this, [this, at] { moveNext(at, 1); });
            QObject::connect(m.addAction("Take out of the queue (Delete)"), &QAction::triggered, this, [this, at] { e->dequeue({at}); });
            m.exec(upNext->viewport()->mapToGlobal(p));
        });
        outer->addWidget(pages, 1);

        // the playing bar: the cover, what plays, the picture of its sound beside it (a click: large; the wheel or a
        // right click: another), the buttons over the place in the song in the middle, and at the right the
        // equaliser, "now playing" and the volume
        bar->setObjectName("bar");
        auto* row = new QHBoxLayout(bar);
        row->setContentsMargins(12, 8, 14, 8);
        row->setSpacing(12);
        cover->setFixedSize(64, 64);
        cover->setObjectName("cover");
        cover->setAlignment(Qt::AlignCenter);
        cover->setCursor(Qt::PointingHandCursor);
        cover->setToolTip("Now playing (Ctrl+L)");
        cover->clicked = [this] { showNow(pages->currentIndex() == 0); };
        row->addWidget(cover);
        auto* mid = new QVBoxLayout;
        mid->setSpacing(2);
        title->setObjectName("title");
        byline->setObjectName("byline");
        title->setFixedWidth(172);
        byline->setFixedWidth(172);
        mid->addStretch(1);
        mid->addWidget(title);
        mid->addWidget(byline);
        mid->addStretch(1);
        row->addLayout(mid);
        auto* vizCol = new QVBoxLayout;
        vizCol->setSpacing(2);
        viz->setFixedSize(196, 46);
        viz->setToolTip("Click: now playing · wheel or right click: another picture");
        vizCol->addWidget(viz);
        vizCol->addWidget(modeRow());
        row->addLayout(vizCol);
        seekBox->setObjectName("ctl");
        auto* seekRow = new QHBoxLayout(seekBox);
        seekRow->setContentsMargins(0, 0, 0, 0);
        seek->jump = [this](double f) { if (e->length > 0) e->seek(e->length * f); };
        seek->step = [this](int by) { skip(by); };
        seekRow->addWidget(posLabel);
        seekRow->addWidget(seek, 1);
        seekRow->addWidget(lenLabel);
        transportBox->setObjectName("ctl");
        auto* tRow = new QHBoxLayout(transportBox);
        tRow->setContentsMargins(0, 0, 0, 0);
        tRow->setSpacing(6);
        auto tool = [&](QHBoxLayout* into, QToolButton* b, const QString& kind, const QString& tip, std::function<void()> fn) {
            b->setProperty("sign", kind); b->setToolTip(tip); b->setAccessibleName(tip); b->setObjectName("transport");
            b->setIconSize(QSize(22, 22)); b->setCursor(Qt::PointingHandCursor);
            signs.push_back(b);
            QObject::connect(b, &QToolButton::clicked, this, fn);
            into->addWidget(b);
        };
        shuffleBtn->setCheckable(true);
        tool(tRow, shuffleBtn, "shuffle", "Shuffle", [this] { e->setShuffle(shuffleBtn->isChecked()); saveCfg(); });
        tool(tRow, new QToolButton, "previous", "Previous", [this] { e->previous(); });
        tool(tRow, new QToolButton, "back", "Back 5 seconds", [this] { skip(-5); });
        tool(tRow, playBtn, "play", "Play", [this] { playOrStart(); });
        playBtn->setObjectName("play");
        tool(tRow, new QToolButton, "forward", "Forward 5 seconds", [this] { skip(5); });
        tool(tRow, new QToolButton, "next", "Next", [this] { e->next(); });
        tool(tRow, repeatBtn, "repeat", "Repeat", [this] { e->setRepeat((e->repeat + 1) % 3); saveCfg(); });
        auto* center = new QVBoxLayout;
        center->setSpacing(0);
        center->addWidget(transportBox, 0, Qt::AlignHCenter);
        center->addWidget(seekBox);
        row->addLayout(center, 1);
        sideBox->setObjectName("ctl");
        auto* sRow = new QHBoxLayout(sideBox);
        sRow->setContentsMargins(0, 0, 0, 0);
        sRow->setSpacing(6);
        eqBtn->setCheckable(true);
        tool(sRow, eqBtn, "equaliser", "Equaliser (Ctrl+G)", [this] { eqBox->setVisible(eqBox->isHidden()); eqBtn->setChecked(!eqBox->isHidden()); saveCfg(); });
        tool(sRow, nowBtn, "now", "Now playing (Ctrl+L)", [this] { showNow(pages->currentIndex() == 0); });
        volSign->setFixedSize(20, 20);
        volSign->setStyleSheet("background: transparent;");
        sRow->addWidget(volSign);
        vol->setRange(0, 100);
        vol->setFixedWidth(84);
        vol->setToolTip("Volume");
        sRow->addWidget(vol);
        tool(sRow, menuBtn, "menu", "Menu (F10)", [this] { showMenu(); });
        row->addWidget(sideBox);
        outer->addWidget(bar);
        setCentralWidget(central);
        // the line at the bottom is there only while it has something to say
        statusBar()->hide();
        QObject::connect(statusBar(), &QStatusBar::messageChanged, this, [this](const QString& said) { statusBar()->setVisible(!said.isEmpty()); });

        QObject::connect(sources, &QListWidget::currentRowChanged, this, [this] { if (!filling) { opened.clear(); pickSource(); } });
        QObject::connect(sources, &QListWidget::itemClicked, this, [this] { closeAlbum(); });      // the one it already is on: back to its cords
        QObject::connect(search, &QLineEdit::textChanged, this, [this] { if (patched()) patchSearch(); else fillTracks(); });
        QObject::connect(search, &QLineEdit::returnPressed, this, [this] { if (patched()) cables->setFocus(); else tracks->setFocus(); });
        QObject::connect(tracks, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* it) { playFrom(it); });
        QObject::connect(tracks, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* it, int c) { if (c == COL_RATING) rateByClick(it); });
        QObject::connect(tracks, &QWidget::customContextMenuRequested, this, [this](const QPoint& p) { trackMenu(p); });
        QObject::connect(seek, &QSlider::sliderPressed, this, [this] { seeking = true; });
        QObject::connect(seek, &QSlider::sliderReleased, this, [this] { seeking = false; if (e->length > 0) e->seek(e->length * seek->value() / 1000.0); });
        QObject::connect(vol, &QSlider::valueChanged, this, [this](int v) { if (int(e->volume) != v) { e->setVolume(v); saveCfg(); } });
        QObject::connect(profiles, &QComboBox::activated, this, [this] { e->useProfile(profiles->currentText()); syncEq(); });
        QObject::connect(eqOn, &QPushButton::toggled, this, [this](bool on) { e->eq.on = on; e->eq.save(); e->applyEq(); eqOn->setText(on ? "On" : "Off"); });
        QObject::connect(save, &QPushButton::clicked, this, [this] { saveProfile(); });
        QObject::connect(forget, &QPushButton::clicked, this, [this] { if (e->eq.forget(profiles->currentText())) { e->eq.save(); e->applyEq(); syncEq(); } });
        curve->moved = [this] { e->preview(curve->gain); };
        curve->released = [this] { keepDragged(); };
    }

    // ---------------------------------------------------------------- the pictures of the sound
    // a row of the pictures to choose from: their signs
    QWidget* modeRow() {
        auto* w = new QWidget;
        w->setObjectName("ctl");
        auto* r = new QHBoxLayout(w);
        r->setContentsMargins(0, 0, 0, 0);
        r->setSpacing(1);
        for (size_t i = 0; i < size_t(FIELD); i++) {
            auto* b = new QToolButton;
            b->setObjectName("vizMode");
            b->setCheckable(true);
            b->setCursor(Qt::PointingHandCursor);
            b->setToolTip(visualModes()[i].name);
            b->setAccessibleName(visualModes()[i].name);
            b->setProperty("mode", int(i));
            b->setText(visualModes()[i].name);
            b->setToolButtonStyle(nerdFamily().isEmpty() ? Qt::ToolButtonTextOnly : Qt::ToolButtonIconOnly);
            if (nerdFamily().isEmpty()) b->setText(QString(visualModes()[i].name).left(1));
            QObject::connect(b, &QToolButton::clicked, this, [this, i] { setVisual(int(i)); });
            modeButtons << b;
            r->addWidget(b);
        }
        r->addStretch(1);
        return w;
    }
    void setVisual(int m, bool keep = true) {
        viz->setMode(m);
        for (QToolButton* b : modeButtons) b->setChecked(b->property("mode").toInt() == m);
        paintModes();
        QString id = visualModes()[size_t(viz->mode)].id;
        if (keep && cfg.value("visual").toString() != id) { cfg["visual"] = id; saveCfg(); }
    }
    void paintModes() {
        for (QToolButton* b : modeButtons) {
            const int size = 13;
            b->setIconSize(QSize(size, size));
            b->setIcon(glyph(visualModes()[size_t(b->property("mode").toInt())].glyph, b->isChecked() ? tone.a : QColor(T.fgDim), size));
        }
    }
    // where the song is, between mpv's word on it (it speaks a few times a second; the pictures move thirty)
    double place() {
        if (e->position != lastPos) { lastPos = e->position; sincePos.restart(); }
        return lastPos + (e->playing() && sincePos.isValid() ? std::min(0.3, sincePos.elapsed() / 1000.0) : 0.0);
    }
    // the second reading follows what plays: a file or a podcast's episode from its place, a radio as it comes, a web
    // page's sound from the address yt-dlp gave mpv. Nothing is read while nothing plays.
    void syncTap() {
        const QString path = e->currentPath();
        if (e->idle || path.isEmpty()) { if (!tap.source().isEmpty()) tap.open({}, false); return; }
        QString url = path;
        bool live = false;
        if (isWeb(path)) {
            url = e->opened;
            if (url.isEmpty() || isWeb(url) || url.startsWith("edl://")) url.clear();
        } else if (Engine::isStream(path)) {
            if (tap.source() != path && !e->playing()) return;
            live = e->length <= 0;
        }
        tap.open(url, live);
    }

    void menus() {
        auto add = [this](QMenu* m, const QString& text, const QKeySequence& key, std::function<void()> fn) {
            QAction* a = m->addAction(text);
            if (!key.isEmpty()) { a->setShortcut(key); addAction(a); }       // the window has it too: the menu itself is behind its button
            QObject::connect(a, &QAction::triggered, this, fn);
            return a;
        };
        whole = new QMenu(this);
        QMenu* m = whole->addMenu("&Music");
        add(m, "Add a folder to the library…", QKeySequence("Ctrl+O"), [this] { addFolder(); });
        add(m, "Read the library again", QKeySequence("F5"), [this] { rescan(); });
        m->addSeparator();
        add(m, "New playlist…", QKeySequence("Ctrl+N"), [this] { newPlaylist({}); });
        add(m, "Import a playlist…", {}, [this] { importPlaylist(); });
        m->addSeparator();
        add(m, "Add a radio station…", {}, [this] { addStationAsk(); });
        add(m, "Add a podcast…", {}, [this] { addPodcastAsk(); });
        add(m, "Ask the podcasts for new episodes", {}, [this] { for (auto& f : feeds()) fetchFeed(f.url); });
        m->addSeparator();
        add(m, "Quit", QKeySequence("Ctrl+Q"), [] { QApplication::quit(); });

        m = whole->addMenu("&Edit");
        add(m, "Select all", QKeySequence("Ctrl+A"), [this] { tracks->selectAll(); });
        add(m, "Find", QKeySequence("Ctrl+F"), [this] { search->setFocus(); search->selectAll(); });
        m->addSeparator();
        add(m, "Add the selection to the queue", QKeySequence("Ctrl+E"), [this] { e->enqueue(selected(), false); });
        add(m, "Play the selection next", QKeySequence("Ctrl+Shift+E"), [this] { e->enqueue(selected(), true); });
        m->addSeparator();
        add(m, "Library folders…", {}, [this] { listFolders(); });

        m = whole->addMenu("&View");
        actBrowser = add(m, "Genre, artist and album panes", QKeySequence("Ctrl+B"), [this] { panesOn = !panesOn; browser->setVisible(panesOn && opened.isEmpty()); fillHead(); saveCfg(); });
        actBrowser->setCheckable(true);
        actEq = add(m, "Equaliser", QKeySequence("Ctrl+G"), [this] { eqBox->setVisible(eqBox->isHidden()); eqBtn->setChecked(!eqBox->isHidden()); saveCfg(); });
        actEq->setCheckable(true);
        QObject::connect(m, &QMenu::aboutToShow, this, [this] { actBrowser->setChecked(panesOn); actEq->setChecked(!eqBox->isHidden()); });
        QAction* actTone = add(m, "Colours from the cover", {}, [this] { cfg["tone"] = !cfg.value("tone").toBool(true); saveCfg(); retone(); });
        actTone->setCheckable(true);
        QObject::connect(m, &QMenu::aboutToShow, this, [this, actTone] { actTone->setChecked(cfg.value("tone").toBool(true)); });
        m->addSeparator();
        add(m, "Now playing", QKeySequence("Ctrl+L"), [this] { showNow(pages->currentIndex() == 0); });
        add(m, "Go to the playing song", QKeySequence("Ctrl+J"), [this] { goToPlaying(); });

        m = whole->addMenu("&Control");
        add(m, "Play or pause", QKeySequence("Ctrl+Space"), [this] { playOrStart(); });
        add(m, "Next", QKeySequence("Alt+Right"), [this] { e->next(); });
        add(m, "Previous", QKeySequence("Alt+Left"), [this] { e->previous(); });
        add(m, "Stop", {}, [this] { e->stop(); });
        m->addSeparator();
        add(m, "Forward 5 seconds", QKeySequence("Ctrl+Right"), [this] { skip(5); });
        add(m, "Back 5 seconds", QKeySequence("Ctrl+Left"), [this] { skip(-5); });
        add(m, "Forward 30 seconds", QKeySequence("Ctrl+Shift+Right"), [this] { skip(30); });
        add(m, "Back 30 seconds", QKeySequence("Ctrl+Shift+Left"), [this] { skip(-30); });
        add(m, "Go to a time…", QKeySequence("Ctrl+K"), [this] { goToTime(); });
        m->addSeparator();
        actShuffle = add(m, "Shuffle", QKeySequence("Ctrl+U"), [this] { e->setShuffle(!e->shuffle); saveCfg(); });
        actShuffle->setCheckable(true);
        QMenu* rep = m->addMenu("Repeat");
        auto* group = new QActionGroup(this);
        const char* names[] = {"Off", "The whole queue", "This song"};
        for (int i = 0; i < 3; i++) {
            QAction* a = add(rep, names[i], {}, [this, i] { e->setRepeat(i); saveCfg(); });
            a->setCheckable(true);
            group->addAction(a);
            QObject::connect(rep, &QMenu::aboutToShow, a, [this, a, i] { a->setChecked(e->repeat == i); });
        }
        QObject::connect(m, &QMenu::aboutToShow, this, [this] { actShuffle->setChecked(e->shuffle); });
        QMenu* lev = m->addMenu("Volume levelling");
        auto* levGroup = new QActionGroup(this);
        const char* levNames[] = {"Off", "By the song (ReplayGain)", "By the album (ReplayGain)"};
        const char* levModes[] = {"no", "track", "album"};
        for (int i = 0; i < 3; i++) {
            QAction* a = add(lev, levNames[i], {}, [this, mode = QString(levModes[i])] { e->setGain(mode); saveCfg(); });
            a->setCheckable(true);
            levGroup->addAction(a);
            QObject::connect(lev, &QMenu::aboutToShow, a, [this, a, mode = QString(levModes[i])] { a->setChecked(e->gain == mode); });
        }
        m->addSeparator();
        add(m, "Louder", QKeySequence("Ctrl+Up"), [this] { e->setVolume(e->volume + 5); saveCfg(); });
        add(m, "Quieter", QKeySequence("Ctrl+Down"), [this] { e->setVolume(e->volume - 5); saveCfg(); });

        m = whole->addMenu("&Tools");
        QMenu* prof = m->addMenu("Equaliser profile");
        QObject::connect(prof, &QMenu::aboutToShow, this, [this, prof] {
            prof->clear();
            for (auto& p : e->eq.all()) {
                QAction* a = prof->addAction(p.name);
                a->setCheckable(true);
                a->setChecked(p.name == e->eq.current);
                QObject::connect(a, &QAction::triggered, this, [this, name = p.name] { e->useProfile(name); syncEq(); });
            }
        });
        add(m, "Save the equaliser as a profile…", {}, [this] { saveProfile(); });
        m->addSeparator();
        add(m, "Edit the tags of the selection…", QKeySequence("Ctrl+T"), [this] { editTags(selected()); });

        m = whole->addMenu("&Help");
        add(m, "Keys", {}, [this] {
            tellUser(this, "Keys", "Ctrl+Space  play or pause\nAlt+Right / Alt+Left  next / previous\nCtrl+E  add to the queue\nCtrl+Shift+E  play next\n"
                                                    "Ctrl+Right / Ctrl+Left  five seconds on / back (with Shift: thirty)\nCtrl+K  go to a time\nCtrl+F  find\nCtrl+B  the panes\nCtrl+G  the equaliser\nCtrl+L  now playing\nCtrl+J  go to the playing song\nCtrl+T  edit tags\nF10  the menu\n"
                                                    "Among the cords: the arrows and the wheel go from album to album, Enter opens one, Esc goes back\n"
                                                    "Delete  out of the queue\nAlt+Up / Alt+Down  earlier / later in it\nF5  read the library again");
        });
        add(m, "About", {}, [this] { tellUser(this, "LACQUER", "LACQUER, a music player.\nYour library, your playlists and your equaliser are files of your own; nothing is sent anywhere."); });
    }

    // ---------------------------------------------------------------- the look
    void restyle() {
        using apptheme::mix;
        using apptheme::rgba;
        QFont f(T.font);
        f.setPixelSize(std::max(10, T.fontNormal * T.uiScale / 100 - 1));
        QApplication::setFont(f);
        int r = std::min(T.radius, 10);
        QString hover = rgba(T.fg, 0.07), sel = rgba(T.accent, T.dark ? 0.22 : 0.18);
        QString css = QString(R"(
QMainWindow, QWidget { background: %1; color: %2; }
QWidget { font-family: "@FONT@"; font-size: @SIZE@px; }
QMenu::item:selected { background: %7; color: %2; }
QMenu { background: %3; border: 1px solid %5; padding: 4px; }
QMenu::item { padding: 5px 22px 5px 22px; border-radius: %9px; }
QMenu::separator { height: 1px; background: %5; margin: 4px 8px; }
#sources { background: %3; border: none; padding: 8px 6px; outline: none; }
#sources::item { padding: 5px 9px; border-radius: 11px; }
#sources::item:selected { background: %8; color: %6; }
#sources::item:hover:!selected { background: %7; }
#paneHead { color: %4; font-size: %10px; background: transparent; }
#pane, #tracks { background: %3; border: 1px solid %5; border-radius: %9px; outline: none; }
#pane::item, #tracks::item { padding: 3px 6px; }
#pane::item:selected, #tracks::item:selected { background: %8; color: %6; }
#pane::item:hover:!selected, #tracks::item:hover:!selected { background: %7; }
QHeaderView::section { background: %3; color: %4; border: none; border-bottom: 1px solid %5; padding: 4px 6px; font-size: %10px; }
QLineEdit, QComboBox { background: %3; border: 1px solid %5; border-radius: %9px; padding: 4px 8px; selection-background-color: %6; }
QLineEdit:focus, QComboBox:focus { border-color: %6; }
QComboBox QAbstractItemView { background: %3; border: 1px solid %5; selection-background-color: %8; selection-color: %6; }
QPushButton { background: %3; border: 1px solid %5; border-radius: %9px; padding: 4px 12px; }
QPushButton:hover { border-color: %6; }
QPushButton:checked { background: %8; color: %6; border-color: %6; }
#eqBox { background: %3; }
#eqBox { border: 1px solid %5; border-radius: %9px; }
#eqBox QLabel, #bar QLabel, #eqBox QWidget, #bar QWidget { background: transparent; }
#cover { background: %8; border-radius: %9px; color: %6; font-size: 26px; }
#title { font-size: %11px; font-weight: 600; }
#queuePanel, #nextHead, #upNext { background: transparent; border: none; outline: none; }
#nextHead { color: %4; font-size: %10px; }
#goBack { background: transparent; border: none; border-radius: %9px; padding: 4px 9px; color: %4; }
#goBack:hover { background: %7; color: %2; }
#byline { color: %4; }
QToolButton#transport, QToolButton#play { background: transparent; border: none; min-width: 34px; min-height: 34px; max-width: 34px; max-height: 34px; padding: 0; border-radius: 17px; }
QToolButton#transport:hover { background: %7; }
QToolButton#transport:pressed { background: %8; }
QToolButton#transport:checked { background: %8; }
QToolButton#play { background: %6; min-width: 42px; min-height: 42px; max-width: 42px; max-height: 42px; border-radius: 21px; }
QToolButton#play:hover { background: %6; border: 2px solid %2; }
QToolButton#play:pressed { background: %8; }
QSlider::groove:horizontal { height: 4px; background: %5; border-radius: 2px; }
QSlider::sub-page:horizontal { background: %6; border-radius: 2px; }
QSlider::handle:horizontal { width: 12px; margin: -4px 0; border-radius: 6px; background: %6; }
QScrollBar:vertical { width: 8px; background: transparent; }
QScrollBar::handle:vertical { background: %5; border-radius: 4px; min-height: 24px; }
QScrollBar::add-line, QScrollBar::sub-line { height: 0; width: 0; }
QSplitter::handle { background: %5; width: 1px; }
QStatusBar { background: %3; color: %4; }
)").arg(T.bg, T.fg, T.bgAlt, T.fgDim, T.lineDim, T.accent, hover, sel).arg(r).arg(std::max(9, T.fontSmall * T.uiScale / 100 - 1)).arg(T.fontNormal * T.uiScale / 100 + 1);
        css += QString(R"(
#albumHead QLabel { background: transparent; }
#headKind { font-size: %1px; font-weight: 700; letter-spacing: 1px; }
#headTitle { font-size: 32px; font-weight: 800; }
#headBy { color: %2; }
QToolButton#vizMode { background: transparent; border: none; border-radius: %3px; padding: 1px 3px; color: %4; font-size: %1px; }
QToolButton#vizMode:hover { background: %5; }
QToolButton#vizMode:checked { color: %6; }
#webHead { font-size: %7px; font-weight: 700; background: transparent; }
#webNote { color: %4; background: transparent; }
#sources::item { padding: 6px 9px; }
)").arg(std::max(9, T.fontSmall * T.uiScale / 100 - 1)).arg(T.fg).arg(std::min(T.radius, 6)).arg(T.fgDim, hover, T.accent).arg(T.fontLarge * T.uiScale / 100 + 2);
        // the font in the sheet too: a widget the sheet reached before the application's font changed keeps the old one
        css.replace("@FONT@", QString(T.font).remove('"').remove('\\')).replace("@SIZE@", QString::number(f.pixelSize()));
        qApp->setStyleSheet(css);
        paintSigns();
        paintModes();
        iconSources();
        headFor.clear();
        fillHead();
        for (Visual* v : {viz, static_cast<Visual*>(stage)}) {
            v->text = QColor(T.fg), v->dim = QColor(T.fgDim), v->faint = QColor(T.lineDim);
            v->ground = QColor(v == viz ? T.bgAlt : T.bg);
        }
        viz->setAttribute(Qt::WA_OpaquePaintEvent, false);      // over the bar's own ground, which has the cover's colour in it
        viz->ground = Qt::transparent;
        const QStringList mono = {"JetBrainsMono Nerd Font", "Iosevka Nerd Font", "JetBrains Mono", "DejaVu Sans Mono"};
        stage->mono.clear();
        for (const QString& m : mono) if (stage->mono.isEmpty() && QFontDatabase::hasFamily(m)) stage->mono = m;
        stage->scatter();
        cables->ground = QColor(T.bg), cables->text = QColor(T.fg), cables->dim = QColor(T.fgDim), cables->accent = QColor(T.accent);
        cables->dark = T.dark, cables->corner = std::min(T.radius, 10);
        cables->restyled();
        auto clear = [this](double al) { QColor c(T.fg); c.setAlphaF(float(al)); return c; };
        queueLook.text = QColor(T.fg), queueLook.dim = QColor(T.fgDim), queueLook.sel = clear(0.13), queueLook.over = clear(0.07), queueLook.blank = clear(0.08);
        bar->ground = QColor(T.bgAlt), bar->line = QColor(T.lineDim);
        seek->faint = clear(T.dark ? 0.24 : 0.22);
        backBtn->setIcon(signOf("previous", QColor(T.fgDim), 16));
        retone(true);
        curve->ink = QColor(T.accent), curve->faint = QColor(T.lineDim), curve->text = QColor(T.fgDim);
        curve->update();
    }

    // ---- the cover's colours: what plays gives them, and they go over from the last one's in under half a second
    void retone(bool atOnce = false) {
        const bool from = cfg.value("tone").toBool(true);
        toneTo = toneOf(from ? coverNow : QImage(), T.dark, QColor(T.accent), QColor(T.bgAlt));
        if (!from) toneTo.deep = QColor(T.bgAlt);
        toneFrom = tone;
        if (atOnce || !tone.a.isValid() || !isVisible()) { toneSince.invalidate(); toneTick.stop(); wear(toneTo); return; }
        toneSince.start();
        toneTick.start();
    }
    void toneStep() {
        const double k = toneSince.isValid() ? std::min(1.0, toneSince.elapsed() / 420.0) : 1.0;
        if (k >= 1) { toneTick.stop(); wear(toneTo); return; }
        wear({mixed(toneFrom.a, toneTo.a, k), mixed(toneFrom.b, toneTo.b, k), mixed(toneFrom.deep, toneTo.deep, k)});
    }
    void wear(const Tone& t) {
        tone = t;
        viz->ink = stage->ink = stage->a = t.a, viz->warm = stage->warm = stage->b = t.b;
        seek->ink = t.a, bar->deep = t.deep;
        const QString on = t.a.lightnessF() > 0.5f ? "#14100e" : "#ffffff";
        playInk = QColor(on);
        playBtn->setStyleSheet(QString("QToolButton#play { background: %1; } QToolButton#play:hover { background: %2; border: none; }").arg(t.a.name(), t.a.lighter(112).name()));
        paintSigns();
        paintModes();
        if (!toneTick.isActive()) dress();
        viz->update(), stage->recolour(), seek->update(), bar->update();
    }
    QColor playInk;
    // what is told by the accent in the lists and the volume takes the colour too, once it has arrived
    void dress() {
        const QString ink = tone.a.name(), sel = apptheme::rgba(ink, T.dark ? 0.20 : 0.16);
        if (dressed == ink + T.bg) return;
        dressed = ink + T.bg;
        sources->setStyleSheet(QString("#sources::item:selected { background: %1; color: %2; }").arg(sel, ink));
        for (QListWidget* w : {genres, artists, albums}) w->setStyleSheet(QString("#pane::item:selected { background: %1; color: %2; }").arg(sel, ink));
        tracks->setStyleSheet(QString("#tracks::item:selected { background: %1; color: %2; }").arg(sel, ink));
        vol->setStyleSheet(QString("QSlider::sub-page:horizontal, QSlider::handle:horizontal { background: %1; }").arg(ink));
        markPlaying();
    }
    QString dressed;

    // ---------------------------------------------------------------- the library among its cords
    bool patched() const { return rightPages->currentWidget() == cables; }
    QString playingKey() const {
        const Track* t = find(e->currentPath());
        return !t || Engine::isStream(t->path) ? QString() : source == "artists" ? "\n" + t->artist : albumKey(*t);
    }
    void patch() {                                             // the cords laid for the whole library, about what was in the middle or what plays
        const QString was = cables->middle() >= 0 ? cables->albums[size_t(cables->middle())].key : QString();
        const bool artists = source == "artists";
        const QString keep = !opened.isEmpty() ? opened : !was.isEmpty() && was.startsWith("\n") == artists ? was : playingKey();
        cables->empty = e->library.empty() ? "No music found in " + folders().join(", ") + ".\nThe menu at the bottom right adds a folder: Music, Add a folder to the library." : QString();
        cables->fill(albumsOf(e->library, artists), keep);
        patchSearch();
    }
    // what is typed: the names first, then who, then the songs in it, then the genre
    void patchSearch() {
        const QString q = search->text().trimmed();
        std::vector<std::pair<int, QString>> hits[4];
        if (!q.isEmpty()) {
            QHash<QString, QString> songs;
            const bool artists = source == "artists";
            for (auto& t : e->library)
                if (t.title.contains(q, Qt::CaseInsensitive) || t.trackartist.contains(q, Qt::CaseInsensitive) || (artists && t.album.contains(q, Qt::CaseInsensitive))) {
                    const QString k = artists ? "\n" + t.artist : albumKey(t);
                    if (!songs.contains(k)) songs[k] = t.title.contains(q, Qt::CaseInsensitive) ? t.title : artists ? t.album : t.trackartist;
                }
            for (int i = 0; i < int(cables->albums.size()); i++) {
                const Album& a = cables->albums[size_t(i)];
                if (a.name.contains(q, Qt::CaseInsensitive)) hits[a.name.startsWith(q, Qt::CaseInsensitive) ? 0 : 1].push_back({i, QString()});
                else if (!a.artist && a.by.contains(q, Qt::CaseInsensitive)) hits[1].push_back({i, a.by});
                else if (songs.contains(a.key)) hits[2].push_back({i, songs[a.key]});
                else if (a.genre.contains(q, Qt::CaseInsensitive)) hits[3].push_back({i, a.genre});
            }
        }
        for (int k = 1; k < 4; k++) hits[0].insert(hits[0].end(), hits[k].begin(), hits[k].end());
        cables->match(hits[0]);
        cables->note = !q.isEmpty() && hits[0].empty() ? "Nothing is called that" : QString();
        cables->update();
    }
    void openAlbum(const QString& key) {
        opened = key;
        search->blockSignals(true), search->clear(), search->blockSignals(false);
        pickSource();
        tracks->setFocus();
    }
    void closeAlbum() {
        if (opened.isEmpty()) return;
        pickSource(true);
        cables->setFocus();
    }
    void albumMenu(int i, const QPoint& at) {
        const Album a = cables->albums[size_t(i)];
        QMenu m(this);
        QObject::connect(m.addAction("Play"), &QAction::triggered, this, [this, a] { e->play(a.paths, 0); });
        QObject::connect(m.addAction("Play next"), &QAction::triggered, this, [this, a] { e->enqueue(a.paths, true); });
        QObject::connect(m.addAction("Add to the queue"), &QAction::triggered, this, [this, a] { e->enqueue(a.paths, false); });
        QMenu* to = m.addMenu("Add to a playlist");
        for (const QString& n : playlists()) QObject::connect(to->addAction(n), &QAction::triggered, this, [n, a] { writePlaylist(n, readPlaylist(n) + a.paths); });
        to->addSeparator();
        QObject::connect(to->addAction("New playlist…"), &QAction::triggered, this, [this, a] { newPlaylist(a.paths); });
        m.addSeparator();
        QObject::connect(m.addAction("Open its songs"), &QAction::triggered, this, [this, a] { openAlbum(a.key); });
        QObject::connect(m.addAction(QString("Edit the tags of its songs…")), &QAction::triggered, this, [this, a] { editTags(a.paths); });
        QObject::connect(m.addAction("Show in the file manager"), &QAction::triggered, this, [a] { QDesktopServicesOpen(QFileInfo(a.paths.first()).path()); });
        m.exec(at);
    }
    void goToPlaying() {
        showNow(false);
        if (patched()) { if (const int i = cables->indexOf(playingKey()); i >= 0) cables->go(i); }
        else markPlaying(true);
    }
    void showMenu() {
        const QSize s = whole->sizeHint();
        whole->popup(menuBtn->mapToGlobal(QPoint(menuBtn->width() - s.width(), -s.height() - 4)));
    }

    // ---------------------------------------------------------------- the library
    void rescan() {
        statusBar()->showMessage("reading the library…");
        QApplication::processEvents();
        e->library = scan(folders());
        bool fresh = false;
        for (auto& t : e->library) fresh |= e->stats.noteAdded(t);
        if (fresh) e->stats.save();
        fillSources();
        pickSource();
        double total = 0;
        for (auto& t : e->library) total += t.length;
        if (e->library.empty()) statusBar()->showMessage("No music found in " + folders().join(", ") + ": Music → Add a folder to the library", 8000);
        else statusBar()->clearMessage();
        for (int i = 0; i < sources->count(); i++) if (sources->item(i)->data(Qt::UserRole).toString() == "library") sources->item(i)->setToolTip(clock(total) + " of music");
    }
    void fillSources() {
        filling = true;
        QString keep = source;
        sources->clear();
        auto head = [this](const QString& text) {
            auto* it = new QListWidgetItem(text, sources);
            it->setFlags(Qt::NoItemFlags);
            QFont f = it->font(); f.setPointSizeF(std::max(7.0, f.pointSizeF() - 1)); it->setFont(f);
        };
        auto row = [this](const QString& text, const QString& id, const QString& kind) {
            auto* it = new QListWidgetItem(text, sources);
            it->setData(Qt::UserRole, id);
            it->setData(Qt::UserRole + 1, kind);
        };
        head("Library");
        row("Albums", "albums", "album");
        row("Artists", "artists", "artist");
        row(QString("Songs  %1").arg(e->library.size()), "library", "music");
        row(QString("Queue  %1").arg(e->queue.size()), "queue", "queue");
        row("From the web", "web", "web");
        head("Automatic");
        for (auto& a : autos()) row(a.name, "auto:" + a.name, "auto");
        head("Playlists");
        for (const QString& n : playlists()) row(n, "list:" + n, "playlist");
        head("Radio");
        row(QString("Stations  %1").arg(stations().size()), "radio", "radio");
        head("Podcasts");
        for (auto& f : feeds()) row(f.name, "pod:" + f.url, "podcast");
        iconSources();
        for (int i = 0; i < sources->count(); i++)
            if (sources->item(i)->data(Qt::UserRole).toString() == keep) sources->setCurrentRow(i);
        if (!sources->currentItem()) sources->setCurrentRow(1);
        filling = false;
    }
    void iconSources() {
        sources->setIconSize(QSize(18, 18));
        for (int i = 0; i < sources->count(); i++) {
            QString kind = sources->item(i)->data(Qt::UserRole + 1).toString();
            if (!kind.isEmpty()) sources->item(i)->setIcon(glyph(glyphOf(kind), QColor(T.fgDim), 18));
        }
    }
    const Track* find(const QString& path) const {
        for (auto& t : e->library) if (t.path == path) return &t;
        auto it = streams.constFind(path);
        return it == streams.constEnd() ? nullptr : &it.value();
    }
    void pickSource(bool close = false) {
        if (close) opened.clear();
        auto* it = sources->currentItem();
        source = it ? it->data(Qt::UserRole).toString() : "albums";
        if ((source == "albums" || source == "artists" || source == "library") && cfg.value("source").toString("albums") != source) cfg["source"] = source;      // written down with the rest
        shown.clear();
        const bool cords = source == "albums" || source == "artists";
        if (!cords) opened.clear();
        rightPages->setCurrentIndex(source == "web" ? 1 : cords && opened.isEmpty() ? 2 : 0);
        search->setVisible(source != "web");
        search->setPlaceholderText(opened.isEmpty() ? "Search the library" : "Search in it");
        backBtn->setVisible(!opened.isEmpty());
        backBtn->setText(source == "artists" ? "Artists" : "Albums");
        browser->setVisible(panesOn && opened.isEmpty());
        if (source == "web") { webQuery->setFocus(); return; }
        if (cords && opened.isEmpty()) { patch(); return; }
        if (cords) { for (auto& t : e->library) if (!Engine::isStream(t.path) && (source == "artists" ? "\n" + t.artist : albumKey(t)) == opened) shown.push_back(t);
            if (shown.empty()) { pickSource(true); return; }        // gone, or its tags are others now
        }
        if (source == "library") { for (auto& t : e->library) if (!Engine::isStream(t.path)) shown.push_back(t); }
        else if (source == "queue") { for (const QString& p : e->queue) if (auto* t = find(p)) shown.push_back(*t); }
        else if (source.startsWith("auto:")) {
            for (auto& a : autos()) if (a.name == source.mid(5)) shown = autoTracks(e->library, e->stats, a, QDateTime::currentSecsSinceEpoch());
        } else if (source.startsWith("list:")) {
            for (const QString& p : readPlaylist(source.mid(5))) if (auto* t = find(p)) shown.push_back(*t);
        } else if (source == "radio") {                        // a station is a row like a song: its name, and "Radio" for the rest
            for (auto& st : stations()) {
                Track t;
                t.path = st.url, t.title = st.name, t.artist = t.trackartist = "Radio", t.album = st.url, t.genre = "Stream";
                streams[t.path] = t;
                shown.push_back(t);
            }
        } else if (source.startsWith("pod:")) {
            Feed f = loadFeed(source.mid(4));
            for (auto& ep : f.episodes) {
                Track t;
                t.path = ep.url, t.title = ep.title, t.artist = t.trackartist = f.title, t.album = ep.date.left(16), t.genre = "Podcast", t.length = ep.length;
                streams[t.path] = t;
                shown.push_back(t);
            }
        }
        fillPanes(nullptr);
        fillTracks();
    }
    static QString chosen(QListWidget* w) { return w->currentRow() > 0 ? w->currentItem()->data(Qt::UserRole).toString() : QString(); }
    // a pane lists what the panes to its left allow; choosing in one clears the ones to its right
    void fillPanes(QListWidget* from) {
        filling = true;
        QString g = from ? chosen(genres) : QString(), a = from && from != genres ? chosen(artists) : QString();
        auto fill = [](QListWidget* w, const QStringList& values, const QString& all, const QString& keep) {
            w->clear();
            new QListWidgetItem(QString("%1 (%2)").arg(all).arg(values.size()), w);
            for (const QString& v : values) { auto* it = new QListWidgetItem(v, w); it->setData(Qt::UserRole, v); if (v == keep) w->setCurrentItem(it); }
            if (w->currentRow() < 0) w->setCurrentRow(0);
        };
        auto sorted = [](QSet<QString> s) { QStringList l(s.begin(), s.end()); l.sort(Qt::CaseInsensitive); return l; };
        QSet<QString> gs, as, bs;
        for (auto& t : shown) {
            gs.insert(t.genre);
            if (!g.isEmpty() && t.genre != g) continue;
            as.insert(t.artist);
            if (!a.isEmpty() && t.artist != a) continue;
            bs.insert(t.album);
        }
        if (!from) fill(genres, sorted(gs), "All genres", QString());
        if (!from || from == genres) fill(artists, sorted(as), "All artists", QString());
        if (!from || from != albums) fill(albums, sorted(bs), "All albums", QString());
        filling = false;
    }
    void narrowed(QListWidget* w) { fillPanes(w); fillTracks(); }
    void fillTracks() {
        QString g = chosen(genres), a = chosen(artists), b = chosen(albums), q = search->text().trimmed();
        if (tracks->isSortingEnabled()) { sortColumn = tracks->header()->sortIndicatorSection(); sortOrder = tracks->header()->sortIndicatorOrder(); }
        tracks->setSortingEnabled(false);
        tracks->clear();
        QString playing = e->currentPath();
        int n = 0;
        for (auto& t : shown) {
            if (!g.isEmpty() && t.genre != g) continue;
            if (!a.isEmpty() && t.artist != a) continue;
            if (!b.isEmpty() && t.album != b) continue;
            if (!q.isEmpty() && !t.title.contains(q, Qt::CaseInsensitive) && !t.artist.contains(q, Qt::CaseInsensitive) && !t.trackartist.contains(q, Qt::CaseInsensitive)
                && !t.album.contains(q, Qt::CaseInsensitive) && !t.genre.contains(q, Qt::CaseInsensitive)) continue;
            auto* it = new Row(tracks);
            it->setData(0, Qt::UserRole, t.path);
            it->setData(COL_TIME, Qt::UserRole + 1, t.length);
            it->setData(COL_RATING, Qt::UserRole + 1, e->stats.rating(t.path));
            it->setText(COL_N, (source == "library" || !opened.isEmpty()) && t.track ? QString::number(t.track) : QString::number(++n));
            it->setText(COL_TITLE, t.title), it->setText(COL_ARTIST, t.trackartist), it->setText(COL_ALBUM, t.album), it->setText(COL_GENRE, t.genre);
            it->setText(COL_RATING, stars(e->stats.rating(t.path)));
            it->setForeground(COL_RATING, QColor(e->stats.rating(t.path) ? T.amber : T.fgFaint));
            int plays = e->stats.plays(t.path);
            it->setText(COL_PLAYS, plays ? QString::number(plays) : QString());
            it->setText(COL_TIME, clock(t.length));
            it->setTextAlignment(COL_N, Qt::AlignRight | Qt::AlignVCenter), it->setTextAlignment(COL_TIME, Qt::AlignRight | Qt::AlignVCenter);
            it->setTextAlignment(COL_PLAYS, Qt::AlignRight | Qt::AlignVCenter);
            if (t.path == playing) bold(it, true);
        }
        // as listed (an album in its own order) until a column's head is clicked; then that order is kept
        tracks->header()->setSortIndicator(source == "queue" ? -1 : sortColumn, sortOrder);
        tracks->setSortingEnabled(source != "queue");
        tracks->header()->setSortIndicatorShown(sortColumn >= 0 && source != "queue");
        fillHead();
    }
    // the head over an album's songs: shown while one album is chosen in its pane
    void fillHead() {
        const bool artist = source == "artists" && !opened.isEmpty();
        const QString b = artist ? opened.mid(1) : !opened.isEmpty() ? opened.section('\n', 0, 0) : panesOn ? chosen(albums) : QString();
        if (b.isEmpty() || tracks->topLevelItemCount() == 0) { albumHead->hide(); headFor.clear(); return; }
        const Track* first = find(tracks->topLevelItem(0)->data(0, Qt::UserRole).toString());
        if (!first) { albumHead->hide(); return; }
        double total = 0;
        QSet<QString> by, records;
        for (int i = 0; i < tracks->topLevelItemCount(); i++)
            if (const Track* t = find(tracks->topLevelItem(i)->data(0, Qt::UserRole).toString())) { total += t->length; by.insert(t->artist); records.insert(t->album); }
        const int n = tracks->topLevelItemCount();
        headTitle->setText(b);
        headKind->setText(artist ? "ARTIST" : "ALBUM");
        headPlay->setToolTip(artist ? "Play all of it" : "Play the album");
        headBy->setText(QString("%1%2  ·  %3 %4, %5").arg(by.size() == 1 ? first->artist : QString("Various artists"))
                            .arg(first->year.isEmpty() ? QString() : "  ·  " + first->year).arg(n).arg(n == 1 ? "song" : "songs").arg(clock(total)));
        if (artist) headBy->setText(QString("%1 %2  ·  %3 %4, %5").arg(records.size()).arg(records.size() == 1 ? "album" : "albums").arg(n).arg(n == 1 ? "song" : "songs").arg(clock(total)));
        const QString key = QFileInfo(first->path).absolutePath() + "\n" + b + "\n" + T.bg;
        if (key != headFor) {
            headFor = key;
            QImage img = coverOf(first->path);
            QColor tone(T.accent);
            if (img.isNull()) headCover->setPixmap(sign("note", QColor(T.accent), 56).pixmap(56, 56));
            else {
                headCover->setPixmap(QPixmap::fromImage(img.scaled(132, 132, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation)));
                tone = QColor(img.scaled(1, 1, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).pixel(0, 0));
            }
            // the cover's colour, kept dark enough (or light enough) under the look's own text
            QColor ground(T.bg);
            QColor top = QColor::fromRgbF(ground.redF() * 0.45 + tone.redF() * 0.55, ground.greenF() * 0.45 + tone.greenF() * 0.55, ground.blueF() * 0.45 + tone.blueF() * 0.55);
            if (T.dark) top = top.darker(std::max(100, int(100 + (top.lightnessF() - 0.32) * 300)));
            else top = top.lighter(std::max(100, int(100 + (0.78 - top.lightnessF()) * 300)));
            const QColor own = cfg.value("tone").toBool(true) ? toneOf(img, T.dark, QColor(T.accent), QColor(T.bgAlt)).a : QColor(T.accent);
            headInk = own.lightnessF() > 0.5f ? "#14100e" : "#ffffff";
            headPlay->setStyleSheet(QString("QToolButton#play { background: %1; } QToolButton#play:hover { background: %2; border: none; }").arg(own.name(), own.lighter(112).name()));
            headPlay->setIcon(signOf("play", QColor(headInk), 24));
            albumHead->setStyleSheet(QString("#albumHead { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 %1, stop:1 %2); border-radius: %3px; }")
                                         .arg(top.name(), T.bgAlt).arg(std::min(T.radius, 10)));
        }
        albumHead->show();
    }
    // a row that sorts numbers as numbers (the track, the plays, the length, the rating) and words as words
    struct Row : QTreeWidgetItem {
        using QTreeWidgetItem::QTreeWidgetItem;
        bool operator<(const QTreeWidgetItem& o) const override {
            int c = treeWidget() ? treeWidget()->sortColumn() : 0;
            QVariant a = data(c, Qt::UserRole + 1), b = o.data(c, Qt::UserRole + 1);
            if (a.isValid() && b.isValid()) return a.toDouble() < b.toDouble();
            bool x = false, y = false;
            double m = text(c).toDouble(&x), n = o.text(c).toDouble(&y);
            if (x && y) return m < n;
            return text(c).localeAwareCompare(o.text(c)) < 0;
        }
    };
    // each button's sign in the colour of its state: dim at rest, the accent when it is on, the look's "on accent" on
    // the round play button
    void paintSigns() {
        for (QToolButton* b : signs) {
            QString kind = b->property("sign").toString();
            if (b == playBtn) { b->setIconSize(QSize(24, 24)); b->setIcon(signOf(e->playing() ? "pause" : "play", playInk, 24)); continue; }
            if (b == repeatBtn) kind = e->repeat == 2 ? "repeat-one" : "repeat";
            bool on = (b == shuffleBtn && e->shuffle) || (b == repeatBtn && e->repeat != 0) || (b == eqBtn && !eqBox->isHidden())
                      || (b == nowBtn && pages->currentIndex() == 1);
            b->setIcon(signOf(kind, on ? tone.a : QColor(T.fgDim)));
        }
        headPlay->setIconSize(QSize(24, 24));
        headPlay->setIcon(signOf("play", QColor(headInk), 24));
        QPixmap v = signOf("volume", QColor(T.fgDim), 20).pixmap(20, 20);
        volSign->setPixmap(v);
        QPixmap note = sign("note", tone.a, 30).pixmap(30, 30);
        if (coverFor.isEmpty() || cover->pixmap().isNull() || noteShown) { cover->setPixmap(note); noteShown = true; }
    }
    bool noteShown = false;
    QString headInk = "#14100e";
    QString signsFor;                                          // the state the signs were last painted for
    // a few seconds back or forth in the song, never past its ends
    void skip(int seconds) {
        if (e->idle) return;
        double to = std::max(0.0, e->position + seconds);
        if (e->length > 0) to = std::min(to, std::max(0.0, e->length - 0.5));
        e->position = to;                                      // shown at once; the player follows
        e->seek(to);
        refreshBar();
    }
    void goToTime() {                                          // "1:25", "85" or "1:02:03"
        if (e->idle) return;
        QString v = clock(e->position);
        if (!askText(this, "Go to a time", "Where in the song (minutes:seconds)", v)) return;
        double to = clockSeconds(v);
        if (e->length > 0) to = std::min(to, std::max(0.0, e->length - 0.5));
        e->seek(std::max(0.0, to));
    }
    void showNow(bool on) {
        pages->setCurrentIndex(on ? 1 : 0);
        nextFor.clear();
        refreshBar();
        if (on) stage->setFocus();
    }
    // a song of the queue, earlier or later by that many; it stays the one chosen
    void moveNext(int at, int by) {
        if (at + by <= e->at) return;                          // before what plays there is nothing to come
        e->moveInQueue(at, by);
        for (int i = 0; i < upNext->count(); i++) if (upNext->item(i)->data(ROLE_AT).toInt() == at + by) upNext->setCurrentRow(i);
    }
    void dropFromQueue() {
        QList<int> rows;
        for (auto* it : tracks->selectedItems()) rows << tracks->indexOfTopLevelItem(it);
        e->dequeue(rows);
        pickSource();
    }
    void bold(QTreeWidgetItem* it, bool on) {
        for (int c = 0; c < tracks->columnCount(); c++) { QFont f = it->font(c); f.setBold(on); it->setFont(c, f); if (c != COL_RATING) it->setForeground(c, on ? QBrush(tone.a) : QBrush()); }
    }
    void markPlaying(bool go = false) {
        QString playing = e->currentPath();
        for (int i = 0; i < tracks->topLevelItemCount(); i++) {
            auto* it = tracks->topLevelItem(i);
            bool on = it->data(0, Qt::UserRole).toString() == playing;
            bold(it, on);
            if (on && go) tracks->scrollToItem(it, QAbstractItemView::PositionAtCenter);
            if (on) { int plays = e->stats.plays(playing); it->setText(COL_PLAYS, plays ? QString::number(plays) : QString()); }
        }
        // the cords follow what plays from album to album, as long as they were about it
        const QString key = playingKey();
        if (patched() && key != followed && !followed.isEmpty() && cables->middle() >= 0 && cables->albums[size_t(cables->middle())].key == followed && search->text().isEmpty())
            if (const int i = cables->indexOf(key); i >= 0) cables->go(i);
        followed = key;
        cables->wake();
        for (int i = 0; i < sources->count(); i++) if (auto* q = sources->item(i); q->data(Qt::UserRole).toString() == "queue") q->setText(QString("Queue  %1").arg(e->queue.size()));
    }
    QString followed;                                          // the album that played when the cords last looked
    QStringList listed() const { QStringList out; for (int i = 0; i < tracks->topLevelItemCount(); i++) out << tracks->topLevelItem(i)->data(0, Qt::UserRole).toString(); return out; }
    QStringList selected() const {
        if (patched()) return cables->middle() >= 0 ? cables->albums[size_t(cables->middle())].paths : QStringList();
        QStringList out; for (auto* it : tracks->selectedItems()) out << it->data(0, Qt::UserRole).toString(); return out; }
    void playFrom(QTreeWidgetItem* it) { e->play(listed(), tracks->indexOfTopLevelItem(it)); }
    void playOrStart() {
        if (e->queue.isEmpty() && patched()) { if (!selected().isEmpty()) e->play(selected(), 0); return; }
        if (e->queue.isEmpty() && tracks->topLevelItemCount() > 0) { auto* it = tracks->currentItem() ? tracks->currentItem() : tracks->topLevelItem(0); playFrom(it); }
        else e->toggle();
    }
    void rate(const QStringList& paths, int n) {
        for (const QString& p : paths) e->stats.rate(p, n);
        e->stats.save();
        for (int i = 0; i < tracks->topLevelItemCount(); i++) {
            auto* it = tracks->topLevelItem(i);
            if (paths.contains(it->data(0, Qt::UserRole).toString())) { it->setText(COL_RATING, stars(n)); it->setForeground(COL_RATING, QColor(n ? T.amber : T.fgFaint)); }
        }
    }
    void rateByClick(QTreeWidgetItem* it) {                    // the star under the pointer; the same star again takes it back
        QRect cell = tracks->visualItemRect(it);
        int x = tracks->viewport()->mapFromGlobal(QCursor::pos()).x() - tracks->columnViewportPosition(COL_RATING) - 6;
        int w = std::max(1, tracks->fontMetrics().horizontalAdvance(stars(5)));
        Q_UNUSED(cell);
        int n = std::clamp(int(std::ceil(5.0 * x / w)), 1, 5);
        QString p = it->data(0, Qt::UserRole).toString();
        rate({p}, e->stats.rating(p) == n ? n - 1 : n);
    }
    void trackMenu(const QPoint& at) {
        QStringList paths = selected();
        if (paths.isEmpty()) return;
        QMenu m(this);
        QObject::connect(m.addAction("Play"), &QAction::triggered, this, [this] { if (auto* it = tracks->currentItem()) playFrom(it); });
        QObject::connect(m.addAction("Play next"), &QAction::triggered, this, [this, paths] { e->enqueue(paths, true); });
        QObject::connect(m.addAction("Add to the queue"), &QAction::triggered, this, [this, paths] { e->enqueue(paths, false); });
        QMenu* to = m.addMenu("Add to a playlist");
        for (const QString& n : playlists())
            QObject::connect(to->addAction(n), &QAction::triggered, this, [this, n, paths] { writePlaylist(n, readPlaylist(n) + paths); if (source == "list:" + n) pickSource(); });
        to->addSeparator();
        QObject::connect(to->addAction("New playlist…"), &QAction::triggered, this, [this, paths] { newPlaylist(paths); });
        QMenu* r = m.addMenu("Rate");
        for (int n = 5; n >= 0; n--) QObject::connect(r->addAction(n ? stars(n) : "No rating"), &QAction::triggered, this, [this, paths, n] { rate(paths, n); });
        if (source == "queue") {
            m.addSeparator();
            QObject::connect(m.addAction("Take out of the queue"), &QAction::triggered, this, [this] { dropFromQueue(); });
            int row = tracks->indexOfTopLevelItem(tracks->currentItem());
            QObject::connect(m.addAction("Earlier in the queue"), &QAction::triggered, this, [this, row] { e->moveInQueue(row, -1); pickSource(); });
            QObject::connect(m.addAction("Later in the queue"), &QAction::triggered, this, [this, row] { e->moveInQueue(row, 1); pickSource(); });
        }
        if (source == "radio") {
            m.addSeparator();
            QObject::connect(m.addAction("Take this station off the list"), &QAction::triggered, this, [this, paths] { for (const QString& u : paths) removeStation(u); fillSources(); pickSource(); });
        }
        if (source.startsWith("pod:")) {
            m.addSeparator();
            QObject::connect(m.addAction("Ask this podcast for new episodes"), &QAction::triggered, this, [this] { fetchFeed(source.mid(4)); });
            QObject::connect(m.addAction("Stop following this podcast"), &QAction::triggered, this, [this] { removeFeed(source.mid(4)); source = "library"; fillSources(); pickSource(); });
        }
        bool files = std::all_of(paths.begin(), paths.end(), [](const QString& p) { return !Engine::isStream(p); });
        if (files) {
            m.addSeparator();
            QObject::connect(m.addAction(paths.size() > 1 ? QString("Edit the tags of these %1…").arg(paths.size()) : QString("Edit tags…")), &QAction::triggered, this, [this, paths] { editTags(paths); });
        }
        if (source.startsWith("list:")) {
            m.addSeparator();
            QObject::connect(m.addAction("Take out of this playlist"), &QAction::triggered, this, [this, paths] {
                QStringList keep;
                for (const QString& p : readPlaylist(source.mid(5))) if (!paths.contains(p)) keep << p;
                writePlaylist(source.mid(5), keep);
                pickSource();
            });
        }
        if (files) {
            m.addSeparator();
            QObject::connect(m.addAction("Show in the file manager"), &QAction::triggered, this, [paths] { QDesktopServicesOpen(QFileInfo(paths.first()).path()); });
        }
        m.exec(tracks->viewport()->mapToGlobal(at));
    }
    static void QDesktopServicesOpen(const QString& dir);      // defined below (keeps <QDesktopServices> out of the class)

    // ---------------------------------------------------------------- playlists and folders
    void newPlaylist(const QStringList& with) {
        QString name;
        if (!askText(this, "New playlist", "A name for the playlist", name, "Night drive") || safeName(name).isEmpty()) return;
        writePlaylist(name, readPlaylist(name) + with);
        source = "list:" + safeName(name);
        fillSources();
        pickSource();
    }
    void importPlaylist() {
        QString f = chooseFile(this, "Import a playlist", QDir::homePath(), "Playlists (*.m3u *.m3u8)", false);
        if (f.isEmpty()) return;
        QStringList paths;
        QFile file(f);
        if (!file.open(QIODevice::ReadOnly)) return;
        for (const QString& line : QString::fromUtf8(file.readAll()).split('\n')) {
            QString l = line.trimmed();
            if (l.isEmpty() || l.startsWith('#')) continue;
            paths << (QFileInfo(l).isAbsolute() ? l : QFileInfo(QFileInfo(f).dir(), l).absoluteFilePath());
        }
        QString name = QFileInfo(f).completeBaseName();
        writePlaylist(name, paths);
        source = "list:" + safeName(name);
        fillSources();
        pickSource();
    }
    void addStationAsk() {
        QString url;
        if (!askText(this, "Add a radio station", "The stream's address", url, "https://…") || url.isEmpty()) return;
        if (!streamAddress(url)) { tellUser(this, "Add a radio station", "That is not the address of a stream: it begins with http:// or https://."); return; }
        QString name = QUrl(url).host();
        if (!askText(this, "Add a radio station", "A name for the station", name)) return;
        addStation(name, url);
        source = "radio";
        fillSources();
        pickSource();
    }
    void addPodcastAsk() {
        QString url;
        if (!askText(this, "Add a podcast", "The address of the podcast's feed (RSS)", url, "https://…") || url.isEmpty()) return;
        if (!streamAddress(url)) { tellUser(this, "Add a podcast", "That is not the address of a feed: it begins with http:// or https://."); return; }
        fetchFeed(url, true);
    }
    // the feed is asked for now (only ever on the user's word: adding it, or asking for new episodes)
    void fetchFeed(const QString& url, bool go = false) {
        statusBar()->showMessage("asking " + QUrl(url).host() + "…");
        QNetworkRequest req{QUrl(url)};
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setHeader(QNetworkRequest::UserAgentHeader, "lacquer");
        QNetworkReply* reply = net.get(req);
        QObject::connect(reply, &QNetworkReply::finished, this, [this, reply, url, go] {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError) { statusBar()->showMessage("the feed did not answer: " + reply->errorString(), 8000); return; }
            Feed f = parseFeed(reply->readAll(), url);
            if (f.episodes.empty()) { statusBar()->showMessage("that address is no podcast feed (no episodes in it)", 8000); return; }
            keepFeed(f);
            statusBar()->showMessage(QString("%1: %2 episodes").arg(f.title).arg(f.episodes.size()), 6000);
            if (go) source = "pod:" + url;
            fillSources();
            if (go || source == "pod:" + url) pickSource();
        });
    }
    // the tags of one song (every field) or of several at once (only what they share: a field left empty is left alone)
    void editTags(const QStringList& paths) {
        QStringList files;
        for (const QString& p : paths) if (!Engine::isStream(p) && QFileInfo(p).isFile()) files << p;
        if (files.isEmpty()) return;
        const bool one = files.size() == 1;
        const Track* t = find(files.first());
        QDialog d(this);
        d.setWindowTitle(one ? "Tags" : QString("Tags of %1 songs").arg(files.size()));
        d.setMinimumSize(520, one ? 360 : 300);
        auto* form = new QFormLayout(&d);
        form->setContentsMargins(18, 16, 18, 14);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        struct Field { const char* key; const char* label; QString now; bool single; };
        std::vector<Field> fields = {{"title", "Title", t ? t->title : QString(), true}, {"artist", "Artist", t ? t->trackartist : QString(), false},
                                     {"album_artist", "Album artist", t ? t->albumartist : QString(), false}, {"album", "Album", t ? t->album : QString(), false},
                                     {"genre", "Genre", t ? t->genre : QString(), false}, {"track", "Number", t && t->track ? QString::number(t->track) : QString(), true},
                                     {"date", "Year", t ? t->year : QString(), false}};
        std::vector<std::pair<QString, QLineEdit*>> edits;
        for (auto& f : fields) {
            if (!one && f.single) continue;
            auto* e1 = new QLineEdit(one ? f.now : QString());
            if (!one) e1->setPlaceholderText("leave as it is");
            form->addRow(f.label, e1);
            edits.push_back({f.key, e1});
        }
        auto* note = new QLabel("The file is written anew with these tags; the one it replaces goes to the Trash.");
        note->setWordWrap(true);
        form->addRow(note);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
        form->addRow(buttons);
        QObject::connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
        QObject::connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
        if (d.exec() != QDialog::Accepted) return;
        QMap<QString, QString> tags;
        for (auto& [key, edit] : edits) {
            QString v = edit->text().trimmed();
            if (one || !v.isEmpty()) tags[key] = v;
        }
        if (tags.isEmpty()) return;
        QStringList failed;
        for (const QString& f : files) {
            if (f == e->currentPath() && !e->idle) { failed << QFileInfo(f).fileName() + ": it is playing"; continue; }
            QString why = retag(f, tags);
            if (!why.isEmpty()) failed << QFileInfo(f).fileName() + ": " + why;
        }
        if (!failed.isEmpty()) tellUser(this, "Tags", "Not written:\n\n" + failed.join("\n"));
        rescan();
    }
    void addFolder() {
        QString d = chooseFile(this, "Add a folder to the library", folders().value(0), QString(), true);
        if (d.isEmpty()) return;
        QStringList fs = folders();
        if (coveredBy(d, fs)) {                     // already read: adding it again would only show its albums twice
            statusBar()->showMessage(d + " is already in the library", 6000);
            return;
        }
        // a folder that holds ones already in the list takes their place
        fs.erase(std::remove_if(fs.begin(), fs.end(), [&](const QString& f) { return coveredBy(f, {d}); }), fs.end());
        fs << d;
        cfg["folders"] = QJsonArray::fromStringList(fs);
        saveCfg();
        rescan();
    }
    void listFolders() {
        QMessageBox box(this);
        box.setWindowTitle("Library folders");
        box.setText("The library is read from:\n\n" + folders().join("\n"));
        auto* add = box.addButton("Add a folder…", QMessageBox::ActionRole);
        auto* reset = box.addButton("Only the Music folder", QMessageBox::ResetRole);
        box.addButton(QMessageBox::Close);
        box.exec();
        if (box.clickedButton() == add) addFolder();
        else if (box.clickedButton() == reset) { cfg.remove("folders"); saveCfg(); rescan(); }
    }

    // ---------------------------------------------------------------- the web (web.hpp)
    void buildWeb() {
        webPage->setObjectName("webPage");
        auto* c = new QVBoxLayout(webPage);
        c->setContentsMargins(0, 0, 0, 0);
        c->setSpacing(8);
        webHead->setObjectName("webHead");
        webNote->setObjectName("webNote");
        webNote->setWordWrap(true);
        c->addWidget(webHead);
        c->addWidget(webNote);
        auto* ask = new QHBoxLayout;
        webQuery->setPlaceholderText("Search, or paste a link (a song, a set, a playlist)");
        webQuery->setClearButtonEnabled(true);
        webFormat->addItems({"opus", "m4a", "mp3", "flac"});
        webFormat->setCurrentText(cfg.value("webFormat").toString("opus"));
        webFormat->setToolTip("The format a song is saved in");
        ask->addWidget(webQuery, 1);
        ask->addWidget(webGo);
        ask->addWidget(new QLabel("Save as"));
        ask->addWidget(webFormat);
        c->addLayout(ask);
        webList->setObjectName("tracks");
        webList->setHeaderLabels({"Title", "By", "Where", "Time"});
        webList->setRootIsDecorated(false);
        webList->setUniformRowHeights(true);
        webList->setIconSize(QSize(64, 36));
        webList->setSelectionMode(QAbstractItemView::ExtendedSelection);
        webList->setContextMenuPolicy(Qt::CustomContextMenu);
        webList->header()->setStretchLastSection(false);
        webList->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        webList->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
        webList->setColumnWidth(1, 170), webList->setColumnWidth(2, 110);
        c->addWidget(webList, 1);
        auto* act = new QHBoxLayout;
        act->addWidget(webPlay);
        act->addWidget(webQueue);
        act->addStretch(1);
        act->addWidget(webSave);
        c->addLayout(act);
        QObject::connect(webQuery, &QLineEdit::returnPressed, this, [this] { webSearch(); });
        QObject::connect(webGo, &QPushButton::clicked, this, [this] { webSearch(); });
        QObject::connect(webFormat, &QComboBox::activated, this, [this] { cfg["webFormat"] = webFormat->currentText(); saveCfg(); });
        QObject::connect(webList, &QTreeWidget::itemDoubleClicked, this, [this] { webPlayChosen(false); });
        QObject::connect(webPlay, &QPushButton::clicked, this, [this] { webPlayChosen(false); });
        QObject::connect(webQueue, &QPushButton::clicked, this, [this] { webPlayChosen(true); });
        QObject::connect(webSave, &QPushButton::clicked, this, [this] { webSaveChosen(); });
        QObject::connect(webList, &QWidget::customContextMenuRequested, this, [this](const QPoint& at) {
            if (webList->selectedItems().isEmpty()) return;
            QMenu m(this);
            QObject::connect(m.addAction("Play"), &QAction::triggered, this, [this] { webPlayChosen(false); });
            QObject::connect(m.addAction("Add to the queue"), &QAction::triggered, this, [this] { webPlayChosen(true); });
            QObject::connect(m.addAction("Save to the library"), &QAction::triggered, this, [this] { webSaveChosen(); });
            m.addSeparator();
            QObject::connect(m.addAction("Open the page in the browser"), &QAction::triggered, this, [this] {
                if (auto* it = webList->currentItem()) QDesktopServicesOpenUrl(it->data(0, Qt::UserRole).toString());
            });
            m.exec(webList->viewport()->mapToGlobal(at));
        });
        webTell();
    }
    static void QDesktopServicesOpenUrl(const QString& url);   // defined below, like QDesktopServicesOpen
    // the line under the head: what the page does, or what it is doing now
    void webTell(const QString& now = QString()) {
        if (ytdlp().isEmpty()) {
            webNote->setText("Music from the web needs yt-dlp, which is not installed (on Arch: pacman -S yt-dlp).");
            for (QWidget* w : std::initializer_list<QWidget*>{webQuery, webGo, webPlay, webQueue, webSave}) w->setEnabled(false);
            return;
        }
        webNote->setText(!now.isEmpty() ? now : "Through yt-dlp, from the sites it knows (YouTube, SoundCloud, Bandcamp, Mixcloud and more). Play streams it "
                                                "at once, in the queue like any song; Save puts it in your library as a file (" + webFolder(folders()) + ").");
    }
    void webSearch() {
        const QString q = webQuery->text().trimmed();
        if (q.isEmpty() || ytdlp().isEmpty()) return;
        if (webAsk) { webAsk->kill(); webAsk->deleteLater(); }
        webAsk = new QProcess(this);
        QProcess* proc = webAsk;
        webTell(isLink(q) ? "Asking what is behind the link…" : "Searching for “" + q + "”…");
        webGo->setEnabled(false);
        QObject::connect(proc, &QProcess::finished, this, [this, proc] {
            proc->deleteLater();
            if (proc != webAsk) return;
            webAsk = nullptr;
            webGo->setEnabled(true);
            webWhole = {};
            webResults = parseWeb(proc->readAllStandardOutput(), &webWhole);
            fillWeb();
            if (webResults.empty()) {
                QString why = QString::fromUtf8(proc->readAllStandardError()).trimmed().section('\n', -1);
                webTell(why.isEmpty() ? "Nothing was found." : "Nothing was found: " + why);
            } else webTell(webWhole.list ? QString("“%1”: a playlist of %2. Save keeps it as a playlist too.").arg(webWhole.title).arg(webWhole.count)
                                         : QString("%1 found. Double-click plays.").arg(webResults.size()));
        });
        proc->start(ytdlp(), searchArgs(q));
    }
    void fillWeb() {
        webList->clear();
        for (size_t i = 0; i < webResults.size(); i++) {
            const WebItem& w = webResults[i];
            auto* it = new QTreeWidgetItem(webList);
            it->setText(0, w.title), it->setText(1, w.by), it->setText(2, w.site), it->setText(3, w.length > 0 ? clock(w.length) : QString());
            it->setTextAlignment(3, Qt::AlignRight | Qt::AlignVCenter);
            it->setForeground(1, QColor(T.fgDim)), it->setForeground(2, QColor(T.fgDim)), it->setForeground(3, QColor(T.fgDim));
            it->setData(0, Qt::UserRole, w.url);
            it->setData(0, Qt::UserRole + 1, int(i));
            it->setIcon(0, signOf("note", QColor(T.fgDim), 28));
            if (!w.thumb.startsWith("https://")) continue;
            QNetworkRequest req{QUrl(w.thumb)};               // the pictures of what was asked for, from where they were found
            req.setHeader(QNetworkRequest::UserAgentHeader, "lacquer");
            QNetworkReply* reply = net.get(req);
            QObject::connect(reply, &QNetworkReply::finished, this, [this, reply, url = w.url] {
                reply->deleteLater();
                QImage img;
                if (reply->error() != QNetworkReply::NoError || !img.loadFromData(reply->readAll())) return;
                QPixmap pm = QPixmap::fromImage(img.scaled(128, 72, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation).copy(0, 0, 128, 72));
                pm.setDevicePixelRatio(2);
                for (int r = 0; r < webList->topLevelItemCount(); r++)
                    if (webList->topLevelItem(r)->data(0, Qt::UserRole).toString() == url) webList->topLevelItem(r)->setIcon(0, QIcon(pm));
            });
        }
    }
    std::vector<WebItem> webChosen() const {
        std::vector<WebItem> out;
        for (int r = 0; r < webList->topLevelItemCount(); r++)
            if (webList->topLevelItem(r)->isSelected()) out.push_back(webResults[size_t(webList->topLevelItem(r)->data(0, Qt::UserRole + 1).toInt())]);
        if (out.empty() && webList->currentItem()) out.push_back(webResults[size_t(webList->currentItem()->data(0, Qt::UserRole + 1).toInt())]);
        return out;
    }
    // the chosen ones as streams: played now (the rest of them after), or put at the end of the queue
    void webPlayChosen(bool toQueue) {
        QStringList paths;
        for (const WebItem& w : webChosen()) {
            Track t = webTrack(w);
            streams[t.path] = t;
            keepWebName(w);
            paths << t.path;
        }
        if (paths.isEmpty()) return;
        if (toQueue) e->enqueue(paths, false);
        else e->play(paths, 0);
        markPlaying();
    }
    // saved one after another into the library; a pasted playlist, as a playlist of LACQUER's too
    void webSaveChosen() {
        std::vector<WebItem> chosen = webChosen();
        if (chosen.empty()) return;
        const bool whole = webWhole.list && int(chosen.size()) == int(webResults.size());
        if (whole) webWaiting << "list:" + webWhole.url;
        else for (const WebItem& w : chosen) webWaiting << w.url;
        if (!webGet) webNextSave();
    }
    void webNextSave() {
        if (webWaiting.isEmpty()) { webTell("Saved. The library is read again."); rescan(); return; }
        QString what = webWaiting.takeFirst();
        const bool list = what.startsWith("list:");
        const QString url = list ? what.mid(5) : what;
        webGet = new QProcess(this);
        QProcess* proc = webGet;
        auto saved = std::make_shared<QStringList>();
        QObject::connect(proc, &QProcess::readyReadStandardOutput, this, [this, proc, saved] {
            while (proc->canReadLine()) {
                QString l = QString::fromUtf8(proc->readLine()).trimmed();
                if (l.startsWith("lacquer-progress")) webTell(QString("Saving%1: %2").arg(webWaiting.isEmpty() ? QString() : QString(" (%1 more after this)").arg(webWaiting.size())).arg(l.mid(17).trimmed()));
                else if (QFileInfo(l).isAbsolute()) *saved << l;
            }
        });
        QObject::connect(proc, &QProcess::finished, this, [this, proc, saved, list, url] {
            proc->deleteLater();
            webGet = nullptr;
            if (list && !saved->isEmpty()) {
                QString name = webWhole.url == url && !webWhole.title.isEmpty() ? webWhole.title : QFileInfo(saved->first()).dir().dirName();
                writePlaylist(name, *saved);
                fillSources();
            }
            if (saved->isEmpty()) {
                QString why = QString::fromUtf8(proc->readAllStandardError()).trimmed().section('\n', -1);
                webTell("Not saved: " + (why.isEmpty() ? QString("yt-dlp gave nothing") : why));
                webWaiting.clear();
                return;
            }
            webNextSave();
        });
        proc->start(ytdlp(), saveArgs(url, webFolder(folders()), webFormat->currentText(), list));
    }

    // ---------------------------------------------------------------- the equaliser
    void syncEq() {
        profiles->blockSignals(true);
        profiles->clear();
        for (auto& p : e->eq.all()) profiles->addItem(p.name);
        profiles->setCurrentText(e->eq.current);
        profiles->blockSignals(false);
        Profile p;
        if (e->eq.find(e->eq.current, &p)) for (int i = 0; i < BANDS; i++) curve->gain[i] = p.gain[i];
        curve->update();
        eqOn->blockSignals(true);
        eqOn->setChecked(e->eq.on);
        eqOn->setText(e->eq.on ? "On" : "Off");
        eqOn->blockSignals(false);
    }
    // a curve dragged away from a built-in profile becomes "Mine" (yours to rename with Save as…); one of your own is changed in place
    void keepDragged() {
        QString name = Equaliser::isBuiltin(e->eq.current) ? "Mine" : e->eq.current;
        e->eq.store(name, curve->gain);
        e->eq.current = name;
        e->eq.save();
        e->applyEq();
        syncEq();
    }
    void saveProfile() {
        QString name = Equaliser::isBuiltin(e->eq.current) ? QString() : e->eq.current;
        if (!askText(this, "Save the equaliser", "A name for this profile", name, "My headphones")) return;
        if (!e->eq.store(name, curve->gain)) { tellUser(this, "Save the equaliser", Equaliser::isBuiltin(name) ? "That is a built-in profile: give yours another name." : "That is no name for a profile."); return; }
        e->eq.current = safeName(name);
        e->eq.save();
        e->applyEq();
        syncEq();
    }

    // ---------------------------------------------------------------- the playing bar
    void refreshBar() {
        const Track* t = find(e->currentPath());
        const bool stream = Engine::isStream(e->currentPath());
        // a stream says for itself what is on (a radio's song, an episode's name); its row gives the station
        QString what = stream && !e->streamTitle.isEmpty() && e->streamTitle != e->currentPath() ? e->streamTitle : t ? t->title : e->currentPath().isEmpty() ? "Nothing is playing" : e->currentPath();
        QString by = !e->error.isEmpty() ? e->error : t ? (stream ? t->trackartist + (t->title != what ? "  ·  " + t->title : QString()) : t->trackartist + "  ·  " + t->album)
                                                        : "Double-click a song, or press Ctrl+Space";
        title->setText(title->fontMetrics().elidedText(what, Qt::ElideRight, title->width()));
        byline->setText(byline->fontMetrics().elidedText(by, Qt::ElideRight, byline->width()));
        title->setToolTip(what.toHtmlEscaped());
        if (e->currentPath() != stagePath) {                   // another song: this one's name begins to go, the last one's is what was
            if (!stagePath.isEmpty()) stage->was = stage->now + (stage->by.isEmpty() ? QString() : "  ·  " + stage->by);
            stagePath = e->currentPath();
        }
        stage->now = what;
        stage->by = t && !stream && e->error.isEmpty() ? t->trackartist : by;
        stage->meta = t && !stream ? t->album + (t->year.isEmpty() ? QString() : "  ·  " + t->year) : QString();
        const int after_ = e->pendingNext;
        const Track* then = after_ >= 0 && after_ < e->queue.size() ? find(e->queue[after_]) : nullptr;
        stage->next = then ? then->title + "  ·  " + then->trackartist : QString();
        if (pages->currentIndex() == 1 && !e->playing()) stage->update();
        // what comes next, as the queue has it: filled again only when the queue or the place in it changed
        const QString nextKey = QString("%1/%2").arg(e->at).arg(e->turn);
        if (pages->currentIndex() == 1 && nextKey != nextFor) {
            nextFor = nextKey;
            const int row = upNext->currentRow(), top = upNext->verticalScrollBar()->value();
            upNext->clear();
            double total = 0;
            int more = 0;
            for (int i = e->at + 1; i < e->queue.size(); i++) {
                const Track* n = find(e->queue[i]);
                total += n ? n->length : 0;
                more++;
                if (upNext->count() >= 500) continue;          // a long queue is counted whole and listed to here
                auto* it = new QListWidgetItem(n ? n->title : e->queue[i], upNext);
                it->setData(ROLE_AT, i);
                it->setData(ROLE_BY, n ? n->trackartist : QString());
                it->setData(ROLE_TIME, n && n->length > 0 ? clock(n->length) : QString());
                if (n && !Engine::isStream(n->path)) it->setData(ROLE_KEY, albumKey(*n)), it->setData(ROLE_PATH, n->path);
            }
            if (row >= 0) upNext->setCurrentRow(std::min(row, upNext->count() - 1));
            upNext->verticalScrollBar()->setValue(top);
            nextHead->setText(more == 0 ? "Nothing comes after this"
                                        : QString("Up next  ·  %1 %2%3").arg(more).arg(more == 1 ? "song" : "songs").arg(total > 0 ? "  ·  " + clock(total) : QString()));
        }
        if (!seeking) seek->setValue(e->length > 0 ? int(1000 * e->position / e->length) : 0);
        posLabel->setText(clock(e->position));
        lenLabel->setText(clock(e->length > 0 ? e->length : t ? t->length : 0));
        playBtn->setToolTip(e->playing() ? "Pause" : "Play");
        shuffleBtn->setChecked(e->shuffle);
        repeatBtn->setToolTip(e->repeat == 2 ? "Repeat: this song" : e->repeat == 1 ? "Repeat: the whole queue" : "Repeat: off");
        QString state = QString("%1/%2/%3/%4/%5").arg(e->playing()).arg(e->shuffle).arg(e->repeat).arg(eqBox->isHidden()).arg(pages->currentIndex());
        if (state != signsFor) { signsFor = state; paintSigns(); cables->wake(); }
        if (vol->value() != int(e->volume)) { vol->blockSignals(true); vol->setValue(int(std::min(100.0, e->volume))); vol->blockSignals(false); }
        setWindowTitle(t ? what + " — " + t->trackartist : "LACQUER");
        QString path = e->currentPath();
        if (path != coverFor) {
            coverFor = path;
            QImage img = path.isEmpty() || stream ? QImage() : coverOf(path);
            coverNow = img;
            retone();
            seek->follow(path.isEmpty() || stream ? QString() : path);
            if (img.isNull()) {                                 // no picture: a note, drawn (not a character from a font)
                noteShown = true;
                cover->setPixmap(sign("note", tone.a, 30).pixmap(30, 30));
            } else {
                noteShown = false;
                QPixmap pm = QPixmap::fromImage(img.scaled(128, 128, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
                pm.setDevicePixelRatio(2);
                QPixmap round(pm.size());
                round.setDevicePixelRatio(2);
                round.fill(Qt::transparent);
                QPainter p(&round);
                p.setRenderHint(QPainter::Antialiasing);
                QPainterPath clip;
                clip.addRoundedRect(QRectF(0, 0, 64, 64), std::min(T.radius, 10), std::min(T.radius, 10));
                p.setClipPath(clip);
                p.drawPixmap(0, 0, pm);
                cover->setPixmap(round);
            }
        }
    }
    QString stagePath;                                         // the song "now playing" was last told of
    void closeEvent(QCloseEvent* ev) override { saveCfg(); e->saveSession(); QMainWindow::closeEvent(ev); }
    // files dropped on the window join the queue (and play, when nothing does)
    void dragEnterEvent(QDragEnterEvent* ev) override { if (ev->mimeData()->hasUrls()) ev->acceptProposedAction(); }
    void dropEvent(QDropEvent* ev) override {
        QStringList files;
        for (const QUrl& u : ev->mimeData()->urls()) if (u.isLocalFile()) files << u.toLocalFile();
        open(files, false);
    }
    // files from outside the library (a drop, a second start of the program, "open with"): known by their tags, then queued
    void open(const QStringList& files, bool now) {
        QStringList ok;
        for (const QString& f : files) {
            QFileInfo fi(f);
            if (!fi.isFile() || !AUDIO_EXT.contains(fi.suffix().toLower())) continue;
            QString p = fi.absoluteFilePath();
            if (!find(p)) e->library.push_back(readTags(p));
            ok << p;
        }
        if (ok.isEmpty()) return;
        if (now) e->play(ok, 0);
        else e->enqueue(ok, false);
        markPlaying();
    }
    void keyPressEvent(QKeyEvent* ev) override {
        if (ev->key() == Qt::Key_F10) { showMenu(); return; }
        if (ev->key() == Qt::Key_Escape && pages->currentIndex() == 1) { showNow(false); return; }
        if (ev->key() == Qt::Key_Escape && patched() && !search->text().isEmpty()) { search->clear(); return; }
        if (ev->key() == Qt::Key_Escape && !opened.isEmpty()) { closeAlbum(); return; }
        if (ev->key() == Qt::Key_Delete && source == "queue" && tracks->hasFocus()) { dropFromQueue(); return; }
        QMainWindow::keyPressEvent(ev);
    }
};

}  // namespace music

#include <QDesktopServices>
inline void music::Window::QDesktopServicesOpen(const QString& dir) { QDesktopServices::openUrl(QUrl::fromLocalFile(dir)); }
inline void music::Window::QDesktopServicesOpenUrl(const QString& url) { if (isLink(url)) QDesktopServices::openUrl(QUrl(url)); }
