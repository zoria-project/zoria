// SPDX-License-Identifier: MPL-2.0
// index.cpp — INDEX (Inventory, Navigation, Deletion, EXtraction), a file manager in Qt 6. On its own it is `index`
// and keeps its things in ~/.config/index; inside ZORIA (INDEX_ZORIA) it is bin/zoria-files, keeps
// ~/.config/zoria/index.json and gains ZORIA's actions (RAVEN, LOCKET, NOX, Quick look, the wallpaper) wherever it
// finds ZORIA's scripts. It follows the active preset, icon
// theme and UI scale; keyboard navigation, rename, the Trash; Space is Quick look; the right click sends files to
// RAVEN, LOCKET and NOX and works with archives. Everything that copies, moves, deletes, restores, unpacks or packs
// goes through the action queue (files_queue.hpp): shown with its progress at the bottom of the window, cancellable,
// and never writing over anything without being told.
//
//   index       [FOLDER | trash:///] [--select FILE] [--copy-here FILE... | --move-here FILE...] [--dump-json]
//   index       [FOLDER] --list-actions [FILE...]     what the right click shows for these files ("actions"), what waits
//                                                      under More ("more") and everything that applies ("all"), as JSON
//   index       --menu-entries                        every entry the menu can hold, with its group and whether it shows
//   index       --menu-on KEY | --menu-off KEY | --menu-default     as ticking it in "What This Menu Shows…"
//   index       [FOLDER] --action ID [FILE...]        do one of them, wait for it, print what became of it
//   index       [FOLDER] --shot PICTURE.png           a picture of the window (offscreen)
//   index       [FOLDER] --view list|icons|compact    in that view, this once
//   index       [FOLDER] --zoom-by N | --wheel-for-test DELTA      zoom N steps as Ctrl+Plus/Minus would (0: Ctrl+0), or by Ctrl+wheel (tests)
//   index       FOLDER --split [OTHER] [--right]      two panes, the second on OTHER; --right makes it the active one
//   index       FOLDER --search TEXT                  names with the text, in the folder and below it
//   index       [FOLDER] --dialogs [PICTURES-DIR]     every dialog there is, shown offscreen and measured, as JSON
//   index       --complete TEXT                       what the path field would offer for this text, as JSON
//   index       --properties PATH                     what Properties says about it, as JSON
//   index       --set-icon ICON FOLDER                give the folder an icon of its own ("" for the usual one)
//   index       --choose consent [--about KIND] [--lasting] [--from-name NAME] …   may an app do this (files_askconsent.hpp)
//   index       --choose screen [--from APP-ID] [--from-name NAME]   which screen an app may see (files_askscreen.hpp)
//   index       --choose program [--mime TYPE] [--for FILE-OR-LINK] [--from APP] [ID...]     which program opens it: its id
// What is remembered ($XDG_CONFIG_HOME/index/index.json; zoria/index.json in ZORIA): pinned folders, the view, hidden files, what was opened here.
//   index       [FOLDER] --drop-on TARGET FILE... [--move]   as if the files were dropped on a folder, a place or
//                                                      one of RAVEN's computers (raven://ID)
//   index       --run-ops FILE.json      the queue without a window: {"ops": [{"kind": "copy", "sources": [...],
//                                         "dest": "...", "policy": "skip|keep-both|replace", ...}]}; prints the jobs
#ifdef INDEX_ZORIA
#define INDEX_APP "zoria-files"          // ZORIA's: app id, icon, desktop entry
#define INDEX_CONFIG "zoria/index.json"
#define INDEX_ORG "zoria"
#else
#define INDEX_APP "index"
#define INDEX_CONFIG "index/index.json"
#define INDEX_ORG "index"
#endif
#include "apptheme.hpp"
#include "foldericon.hpp"
#include "shape.hpp"
#include "appdialogs.hpp"
#include "files_queue.hpp"
#include "files_thumbs.hpp"
#include "spacetree.hpp"
#include "files_drive.hpp"
#include "files_openwith.hpp"
#include "files_askscreen.hpp"
#include "files_askconsent.hpp"

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCompleter>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QCloseEvent>
#include <QDateTime>
#include <QDir>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QLabel>
#include <QComboBox>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QMimeData>
#include <QMimeDatabase>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QShortcut>
#include <QSplitter>
#include <QTabBar>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStatusBar>
#include <QSaveFile>
#include <QScrollBar>
#include <QStorageInfo>
#include <mutex>
#include <QPointer>
#include <thread>
#include <QScrollArea>
#include <QImageReader>
#include <QScreen>
#include <QStringListModel>
#include <QXmlStreamReader>
#include <QStyleFactory>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <cstdio>

namespace {

constexpr int RolePath = Qt::UserRole + 1;
constexpr int RoleIsDir = Qt::UserRole + 2;
constexpr int RoleTrashOrig = Qt::UserRole + 3;
constexpr int RoleTrashInfo = Qt::UserRole + 4;

QString shellRoot() {
    QString told = qEnvironmentVariable("ZORIA_FILES_ROOT");      // tests: a root of stand-in scripts
    if (!told.isEmpty()) return told;
    QDir d(QCoreApplication::applicationDirPath());
    d.cdUp();
    if (QFileInfo::exists(d.filePath("shell.qml"))) return d.absolutePath();
    if (QFileInfo::exists("/usr/share/zoria/shell.qml")) return "/usr/share/zoria";
    return d.absolutePath();
}

using fq::trashFilesDir;
using fq::trashInfoDir;
using fq::uniqueSibling;

bool isTrashUri(const QString& p) {
    return p == "trash:///" || p == "trash:/" || p == "trash:";
}

// RAVEN's computers are places too: raven://ID (scripts/raven-drive.sh). Nothing can be listed there, only sent.
bool isRavenUri(const QString& p) { return p.startsWith("raven://"); }
// what was opened lately, here and by other programs (the desktop's recently-used list): recent:///
bool isRecentUri(const QString& p) { return p == "recent:///" || p == "recent:/" || p == "recent:"; }
// what a search under a folder found: search:///
bool isSearchUri(const QString& p) { return p.startsWith("search:"); }
bool isVirtualList(const QString& p) { return isRecentUri(p) || isSearchUri(p); }      // a list of files from many folders
bool isPlainFolder(const QString& p) { return !isTrashUri(p) && !isRavenUri(p) && !isVirtualList(p); }

// A folder's own icon, the way other file managers keep it: Icon= in the folder's .directory file. A theme icon's name
// or a picture's path; empty when it has none.
QString folderIconOf(const QString& dir) {
    QFile f(dir + "/.directory");
    if (!f.open(QIODevice::ReadOnly)) return QString();
    bool inEntry = false;
    for (const QByteArray& raw : f.read(16384).split('\n')) {
        QByteArray line = raw.trimmed();
        if (line.startsWith('[')) inEntry = line == "[Desktop Entry]";
        else if (inEntry && line.startsWith("Icon=")) return QString::fromUtf8(line.mid(5)).trimmed();
    }
    return QString();
}
// set or clear it, leaving everything else in the file as it was; a file that only held our line is removed
bool setFolderIcon(const QString& dir, const QString& icon) {
    QString path = dir + "/.directory";
    QList<QByteArray> lines;
    QFile f(path);
    if (f.open(QIODevice::ReadOnly)) { lines = f.readAll().split('\n'); f.close(); }
    while (!lines.isEmpty() && lines.last().trimmed().isEmpty()) lines.removeLast();
    QList<QByteArray> out;
    bool inEntry = false, sawEntry = false, placed = false;
    auto place = [&] { if (!placed && !icon.isEmpty()) out.append("Icon=" + icon.toUtf8()); placed = true; };
    for (const QByteArray& raw : lines) {
        QByteArray line = raw.trimmed();
        if (line.startsWith('[')) {
            if (inEntry) place();
            inEntry = line == "[Desktop Entry]";
            sawEntry = sawEntry || inEntry;
        } else if (inEntry && line.startsWith("Icon=")) { place(); continue; }
        out.append(raw);
    }
    if (inEntry) place();
    if (!sawEntry && !icon.isEmpty()) { out.append("[Desktop Entry]"); out.append("Icon=" + icon.toUtf8()); }
    bool onlyHeader = true;
    for (const QByteArray& l : out) if (!l.trimmed().isEmpty() && l.trimmed() != "[Desktop Entry]") onlyHeader = false;
    if (onlyHeader) return !QFileInfo::exists(path) || QFile::remove(path);
    QSaveFile save(path);
    if (!save.open(QIODevice::WriteOnly)) return false;
    save.write(out.join('\n') + "\n");
    return save.commit();
}

bool isArchiveName(const QString& name) {
    QString l = name.toLower();
    static const QStringList exts = {".zip", ".tar", ".tar.gz", ".tgz", ".tar.xz", ".txz", ".tar.bz2", ".tbz2", ".tar.zst", ".tzst", ".7z", ".rar", ".iso"};
    for (const auto& e : exts)
        if (l.endsWith(e)) return true;
    return false;
}

QString formatSize(qint64 n) {
    if (n >= 1073741824LL) return QString::number(double(n) / 1073741824.0, 'f', 1) + " GB";
    if (n >= 1048576LL) return QString::number(double(n) / 1048576.0, 'f', 1) + " MB";
    if (n >= 1024LL) return QString::number(double(n) / 1024.0, 'f', 1) + " kB";
    return QString::number(n) + " B";
}

QString detectSystemIconTheme(const QString& root, const apptheme::Theme& t) {
    if (!t.iconTheme.trimmed().isEmpty()) return t.iconTheme.trimmed();
    QString helper = root + "/bin/zoria-helper";
    if (QFileInfo(helper).isExecutable()) {
        QProcess p;
        p.start(helper, {"shell-icons", "get"});
        if (p.waitForFinished(1200)) {
            QString s = QString::fromUtf8(p.readAllStandardOutput()).trimmed();
            if (!s.isEmpty()) return s;
        }
        p.start(helper, {"input", "get"});
        if (p.waitForFinished(1200)) {
            auto doc = QJsonDocument::fromJson(p.readAllStandardOutput());
            QString it = doc.object().value("iconTheme").toString().trimmed();
            if (!it.isEmpty()) return it;
        }
    }
    for (const char* cand : {"Papirus-Dark", "Papirus", "breeze-dark", "breeze", "Adwaita"}) {
        for (const QString& dir : {QDir::homePath() + "/.local/share/icons", QString("/usr/share/icons")})
            if (QFileInfo::exists(dir + "/" + cand + "/index.theme")) return cand;
    }
    return "hicolor";
}

// a row of the list: folders stay before files whichever column sorts, sizes sort as numbers
constexpr int RoleSize = Qt::UserRole + 5;
constexpr int RoleWhen = Qt::UserRole + 6;
constexpr int RoleThumb = Qt::UserRole + 7;
constexpr int RoleGroup = Qt::UserRole + 8;
constexpr int RoleUsage = Qt::UserRole + 9;
constexpr int RoleEject = Qt::UserRole + 19;                      // a drive's row that can be unmounted: it carries the mark for it
class EntryItem : public QTreeWidgetItem {
public:
    using QTreeWidgetItem::QTreeWidgetItem;
    bool operator<(const QTreeWidgetItem& other) const override {
        bool mine = data(0, RoleIsDir).toBool(), theirs = other.data(0, RoleIsDir).toBool();
        bool down = treeWidget() && treeWidget()->header()->sortIndicatorOrder() == Qt::DescendingOrder;
        if (mine != theirs) return down ? !mine : mine;
        int col = treeWidget() ? treeWidget()->sortColumn() : 0;
        if (col == 1) return data(0, RoleSize).toLongLong() < other.data(0, RoleSize).toLongLong();
        if (col == 2 && data(0, RoleWhen).isValid()) return data(0, RoleWhen).toDateTime() < other.data(0, RoleWhen).toDateTime();
        return QString::localeAwareCompare(text(col).toLower(), other.text(col).toLower()) < 0;
    }
};

// The toolbar's icons, drawn here in the theme's ink so they are the same on every icon theme: a 16-unit box, one line
// weight, round ends.
QIcon glyph(const QString& name, const QColor& ink, int size) {
    const qreal dpr = 2.0;
    QPixmap pm(int(size * dpr), int(size * dpr));
    pm.fill(Qt::transparent);
    QPainter g(&pm);
    g.setRenderHint(QPainter::Antialiasing);
    g.scale(size * dpr / 16.0, size * dpr / 16.0);
    g.setPen(QPen(ink, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    g.setBrush(Qt::NoBrush);
    QPainterPath p;
    if (name == "back") { p.moveTo(9.5, 3.5); p.lineTo(5, 8); p.lineTo(9.5, 12.5); }
    else if (name == "forward") { p.moveTo(6.5, 3.5); p.lineTo(11, 8); p.lineTo(6.5, 12.5); }
    else if (name == "up") { p.moveTo(3.5, 8.5); p.lineTo(8, 4); p.lineTo(12.5, 8.5); p.moveTo(8, 4); p.lineTo(8, 13); }
    else if (name == "home") { p.moveTo(2.5, 8); p.lineTo(8, 3); p.lineTo(13.5, 8); p.moveTo(4, 7); p.lineTo(4, 13); p.lineTo(12, 13); p.lineTo(12, 7); }
    else if (name == "new-folder") {
        p.moveTo(2, 4.5); p.lineTo(6, 4.5); p.lineTo(7.5, 6); p.lineTo(14, 6); p.lineTo(14, 12.5); p.lineTo(2, 12.5); p.closeSubpath();
        p.moveTo(8, 7.8); p.lineTo(8, 10.8); p.moveTo(6.5, 9.3); p.lineTo(9.5, 9.3);
    }
    else if (name == "grid") { for (qreal x : {3.0, 9.0}) for (qreal y : {3.0, 9.0}) p.addRoundedRect(QRectF(x, y, 4, 4), 1, 1); }
    else if (name == "list") { for (qreal y : {4.0, 8.0, 12.0}) { p.moveTo(2.5, y); p.lineTo(3, y); p.moveTo(6, y); p.lineTo(13.5, y); } }
    else if (name == "branches") {
        p.moveTo(2.5, 8); p.lineTo(13.5, 8); p.moveTo(13.5, 3.5); p.lineTo(7, 3.5); p.lineTo(7, 12.5); p.lineTo(13.5, 12.5);
    }
    else if (name == "info") { p.addEllipse(QPointF(8, 8), 5.8, 5.8); p.moveTo(8, 7.4); p.lineTo(8, 11); p.moveTo(8, 5); p.lineTo(8, 5.2); }
    else if (name == "split") { p.addRoundedRect(QRectF(2, 3, 5.2, 10), 1.2, 1.2); p.addRoundedRect(QRectF(8.8, 3, 5.2, 10), 1.2, 1.2); }
    else if (name == "hold") { p.addRoundedRect(QRectF(2.5, 3, 11, 3), 1, 1); p.addRoundedRect(QRectF(2.5, 8, 11, 3), 1, 1); p.moveTo(4, 13.2); p.lineTo(12, 13.2); }
    else if (name == "undo") { p.moveTo(6, 3.5); p.lineTo(3, 6.5); p.lineTo(6, 9.5); p.moveTo(3, 6.5); p.lineTo(9.5, 6.5); p.quadTo(13, 6.5, 13, 9.75); p.quadTo(13, 13, 9.5, 13); p.lineTo(6, 13); }
    else if (name == "compact") { for (qreal x : {2.5, 9.0}) for (qreal y : {4.0, 8.0, 12.0}) { p.moveTo(x, y); p.lineTo(x + 4.5, y); } }
    else if (name == "eye" || name == "eye-off") {
        p.moveTo(1.5, 8); p.quadTo(8, 1.5, 14.5, 8); p.quadTo(8, 14.5, 1.5, 8);
        p.addEllipse(QPointF(8, 8), 2, 2);
        if (name == "eye-off") { p.moveTo(3, 13); p.lineTo(13, 3); }
    }
    else if (name == "pause") { p.moveTo(5.5, 3.5); p.lineTo(5.5, 12.5); p.moveTo(10.5, 3.5); p.lineTo(10.5, 12.5); }
    else if (name == "play") { p.moveTo(5, 3.2); p.lineTo(12.5, 8); p.lineTo(5, 12.8); p.closeSubpath(); }
    else if (name == "close") { p.moveTo(4, 4); p.lineTo(12, 12); p.moveTo(12, 4); p.lineTo(4, 12); }
    else if (name == "check") { p.addEllipse(QPointF(8, 8), 6, 6); p.moveTo(5.2, 8.2); p.lineTo(7.2, 10.2); p.lineTo(10.8, 6); }
    else if (name == "alert") { p.moveTo(8, 2.5); p.lineTo(14, 13); p.lineTo(2, 13); p.closeSubpath(); p.moveTo(8, 6.5); p.lineTo(8, 9.5); p.moveTo(8, 11.2); p.lineTo(8, 11.4); }
    else if (name == "clock") { p.addEllipse(QPointF(8, 8), 6, 6); p.moveTo(8, 4.8); p.lineTo(8, 8); p.lineTo(10.4, 9.6); }
    else if (name == "stopped") { p.addEllipse(QPointF(8, 8), 6, 6); p.moveTo(5.5, 8); p.lineTo(10.5, 8); }
    else if (name == "working") { p.moveTo(8, 2.5); p.lineTo(8, 10.5); p.moveTo(4.5, 7.5); p.lineTo(8, 11); p.lineTo(11.5, 7.5); p.moveTo(3, 13.5); p.lineTo(13, 13.5); }
    else if (name == "question") { p.addEllipse(QPointF(8, 8), 6, 6); p.moveTo(6.2, 6.4); p.quadTo(6.2, 4.6, 8, 4.6); p.quadTo(9.9, 4.6, 9.9, 6.3); p.quadTo(9.9, 7.6, 8, 8.4); p.lineTo(8, 9.4); p.moveTo(8, 11.2); p.lineTo(8, 11.4); }
    else if (name == "search") { p.addEllipse(QPointF(7, 7), 4, 4); p.moveTo(10, 10); p.lineTo(13.5, 13.5); }
    else if (name == "trash") { p.moveTo(3, 4.5); p.lineTo(13, 4.5); p.moveTo(6, 4.5); p.lineTo(6.5, 2.8); p.lineTo(9.5, 2.8); p.lineTo(10, 4.5);
                                p.moveTo(4.2, 4.5); p.lineTo(5, 13.2); p.lineTo(11, 13.2); p.lineTo(11.8, 4.5); }
    g.drawPath(p);
    g.end();
    pm.setDevicePixelRatio(dpr);
    return QIcon(pm);
}

// A line of text that never asks for more room than there is: what does not fit is cut with "…" (in the middle, where a
// path can best spare it) and the whole of it is the tooltip. A plain label would make the window as wide as its text.
class ElideLabel : public QLabel {
public:
    using QLabel::QLabel;
    Qt::TextElideMode mode = Qt::ElideMiddle;
    void setFull(const QString& text) {
        if (text == m_full) return;
        m_full = text;
        updateGeometry();
        update();
    }
    QString full() const { return m_full; }
    QSize minimumSizeHint() const override { return QSize(fontMetrics().horizontalAdvance("mmmm…"), fontMetrics().height() + 2); }
    QSize sizeHint() const override { return QSize(fontMetrics().horizontalAdvance(m_full) + 2, fontMetrics().height() + 2); }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter g(this);
        g.setPen(palette().color(QPalette::WindowText));
        QString shown = fontMetrics().elidedText(m_full, mode, width());
        setToolTip(shown == m_full ? QString() : m_full);
        g.drawText(rect(), Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine, shown);
    }
private:
    QString m_full;
};

// A row of the sidebar; a drive's row carries a thin bar of how full it is (RoleUsage, 0 to 1).
class PlaceDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QColor track, fill, warn, ink, inkOver, picked;                  // picked: the ink on a row filled with the accent (a bevelled or slab look)
    QPoint over{-1, -1};                                             // where the pointer is in the list, for the mark under it
    // the square at a row's right end where its unmount mark is
    static QRect ejectSpot(const QRect& row) { return QRect(row.right() - 26, row.top() + (row.height() - 22) / 2, 22, 22); }
    void paint(QPainter* g, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        QStyledItemDelegate::paint(g, option, index);
        const bool solid = picked.isValid() && (option.state & QStyle::State_Selected);
        if (index.data(RoleEject).toBool()) {                       // a bar with an arrowhead over it, as on any player
            QRect spot = ejectSpot(option.rect);
            g->save();
            g->setRenderHint(QPainter::Antialiasing);
            bool on = spot.contains(over);
            if (on) { g->setPen(Qt::NoPen); g->setBrush(track); g->drawRoundedRect(spot, 5, 5); }
            QPen pen(on ? inkOver : solid ? picked : ink, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
            g->setPen(pen);
            g->setBrush(Qt::NoBrush);
            QPointF c = spot.center();
            QPainterPath p;
            p.moveTo(c.x() - 4.5, c.y() + 0.5); p.lineTo(c.x(), c.y() - 4.5); p.lineTo(c.x() + 4.5, c.y() + 0.5); p.closeSubpath();
            p.moveTo(c.x() - 4.5, c.y() + 4); p.lineTo(c.x() + 4.5, c.y() + 4);
            g->drawPath(p);
            g->restore();
        }
        QVariant used = index.data(RoleUsage);
        if (!used.isValid()) return;
        QRectF r(option.rect.left() + 38, option.rect.bottom() - 5, option.rect.width() - 52 - (index.data(RoleEject).toBool() ? 20 : 0), 3);
        if (r.width() < 12) return;
        g->save();
        g->setRenderHint(QPainter::Antialiasing);
        g->setPen(Qt::NoPen);
        g->setBrush(track);
        g->drawRoundedRect(r, 1.5, 1.5);
        double part = std::clamp(used.toDouble(), 0.0, 1.0);
        g->setBrush(solid ? picked : part > 0.9 ? warn : fill);
        g->drawRoundedRect(QRectF(r.left(), r.top(), std::max(3.0, r.width() * part), r.height()), 1.5, 1.5);
        g->restore();
    }
};

// What a drag out of INDEX carries: the files as file URLs (what every other program reads: a browser uploads them,
// an editor opens them, a chat attaches them, another file manager copies them) and a mark saying they come from
// INDEX itself, so that a drop on INDEX moves them when they stay on the same drive (as file managers do).
static QMimeData* indexDragMime(const QStringList& paths) {
    QList<QUrl> urls;
    for (const QString& p : paths) if (QFileInfo::exists(p)) urls.append(QUrl::fromLocalFile(p));
    if (urls.isEmpty()) return nullptr;
    auto* mime = new QMimeData();
    mime->setUrls(urls);
    mime->setData("application/x-zoria-index-files", QByteArray("1"));
    return mime;
}
// tests: a drag that would start is handed here instead of to the system (offscreen there is no one to drop it on)
static std::function<void(QMimeData*, const QPixmap&)> s_dragProbe;

// A view that gives its files to a drag and takes dropped ones: what was dropped, on which path (empty: on the view
// itself), and whether to move rather than copy. Shift moves, Ctrl copies; with neither, files dragged from INDEX
// move when they stay on their drive and are copied to another one, and files from other programs are copied.
template <class Base>
class DropView : public Base {
public:
    using Base::Base;
    std::function<void(const QStringList&, const QString&, bool)> dropped;
    std::function<QString(const QPoint&)> pathAt;
    std::function<QStringList()> dragging;
    std::function<QMimeData*()> dragMime;                           // a drag of the view's own kind (the sidebar: a place)
    std::function<bool(const QMimeData*, const QPoint&)> ownDrop;   // gets a drop first; true when it took it
    bool dragFromStaticItems = false;                               // QListView::Static otherwise selects an icon but never starts its drag
    std::function<bool(const QStringList&, const QString&)> sameDrive;   // these files and the folder they would go to: one drive
    Qt::DropAction lastDrop = Qt::IgnoreAction;                     // tests: what the last drop did

protected:
    QPoint pressedAt;
    bool pressedOnItem = false;
    void mousePressEvent(QMouseEvent* e) override {
        Base::mousePressEvent(e);
        pressedOnItem = dragFromStaticItems && e->button() == Qt::LeftButton && Base::indexAt(e->pos()).isValid();
        if (pressedOnItem) pressedAt = e->pos();
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        if (pressedOnItem && (e->buttons() & Qt::LeftButton) &&
            (e->pos() - pressedAt).manhattanLength() >= QApplication::startDragDistance()) {
            pressedOnItem = false;
            startDrag(Qt::CopyAction | Qt::MoveAction);
            return;
        }
        Base::mouseMoveEvent(e);
    }
    void mouseReleaseEvent(QMouseEvent* e) override {
        pressedOnItem = false;
        Base::mouseReleaseEvent(e);
    }
    static bool takes(const QMimeData* m) { return m->hasUrls() || m->hasFormat("application/x-zoria-place"); }
    static bool internalFileDrag(const QMimeData* mime) { return mime->hasFormat("application/x-zoria-index-files"); }
    static QStringList localFiles(const QMimeData* mime) {
        QStringList files;
        for (const QUrl& u : mime->urls()) if (u.isLocalFile()) files.append(u.toLocalFile());
        return files;
    }
    bool moves(const QMimeData* mime, Qt::KeyboardModifiers modifiers, const QPoint& pos) const {
        if (modifiers.testFlag(Qt::ShiftModifier)) return true;
        if (modifiers.testFlag(Qt::ControlModifier) || !internalFileDrag(mime)) return false;
        return sameDrive && sameDrive(localFiles(mime), pathAt ? pathAt(pos) : QString());
    }
    void dragEnterEvent(QDragEnterEvent* e) override {
        if (!takes(e->mimeData())) { e->ignore(); return; }
        if (e->mimeData()->hasUrls()) { e->setDropAction(moves(e->mimeData(), e->modifiers(), e->position().toPoint()) ? Qt::MoveAction : Qt::CopyAction); e->accept(); }
        else e->acceptProposedAction();
    }
    void dragMoveEvent(QDragMoveEvent* e) override {
        if (!takes(e->mimeData())) { e->ignore(); return; }
        if (e->mimeData()->hasUrls()) { e->setDropAction(moves(e->mimeData(), e->modifiers(), e->position().toPoint()) ? Qt::MoveAction : Qt::CopyAction); e->accept(); }
        else e->acceptProposedAction();
    }
    void dropEvent(QDropEvent* e) override {
        if (ownDrop && ownDrop(e->mimeData(), e->position().toPoint())) { e->setDropAction(Qt::CopyAction); e->accept(); return; }
        QStringList files = localFiles(e->mimeData());
        if (files.isEmpty() || !dropped) { e->ignore(); return; }
        const bool move = moves(e->mimeData(), e->modifiers(), e->position().toPoint());
        dropped(files, pathAt ? pathAt(e->position().toPoint()) : QString(), move);
        // The queue does the work, a move included: the source is told it was a copy, so no program deletes its
        // originals itself (INDEX's own drag does nothing with the answer either way).
        e->setDropAction(Qt::CopyAction);
        lastDrop = move ? Qt::MoveAction : Qt::CopyAction;
        e->accept();
    }
    void startDrag(Qt::DropActions) override {
        if (dragMime) {
            if (QMimeData* own = dragMime()) {
                auto* drag = new QDrag(this);
                drag->setMimeData(own);
                drag->exec(Qt::MoveAction, Qt::MoveAction);
                drag->deleteLater();
            }
            return;
        }
        QStringList paths = dragging ? dragging() : QStringList();
        if (paths.isEmpty()) return;
        QMimeData* mime = indexDragMime(paths);
        if (!mime) return;
        const QList<QUrl> urls = mime->urls();
        QIcon icon = Base::currentIndex().data(Qt::DecorationRole).template value<QIcon>();
        if (icon.isNull()) icon = QFileIconProvider().icon(QFileInfo(paths.first()));
        QPixmap preview(64, 64);
        preview.fill(Qt::transparent);
        {
            QPainter painter(&preview);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(24, 28, 36, 210));
            painter.drawRoundedRect(QRect(3, 3, 58, 58), 10, 10);
            painter.drawPixmap(8, 8, 48, 48, icon.pixmap(48, 48));
            if (urls.size() > 1) {
                painter.setBrush(QColor(78, 159, 231));
                painter.drawEllipse(QRect(41, 0, 23, 23));
                painter.setPen(Qt::white);
                painter.drawText(QRect(41, 0, 23, 23), Qt::AlignCenter, urls.size() > 99 ? QString("99+") : QString::number(urls.size()));
            }
        }
        if (s_dragProbe) { s_dragProbe(mime, preview); delete mime; return; }
        auto* drag = new QDrag(this);
        drag->setMimeData(mime);
        drag->setPixmap(preview);
        drag->setHotSpot(QPoint(12, 12));
        drag->exec(Qt::CopyAction | Qt::MoveAction, Qt::CopyAction);
        drag->deleteLater();
    }
};

// The Tree view with the other views' dragging and dropping; it also shows which folder a drag is over, opens a closed one
// that is held over for a moment, and scrolls when the drag comes to an edge.
class SpaceView : public DropView<spacetree::SpaceTree> {
public:
    using DropView<spacetree::SpaceTree>::DropView;
protected:
    void dragMoveEvent(QDragMoveEvent* e) override { DropView::dragMoveEvent(e); setDropAt(e->position().toPoint(), e->isAccepted()); }
    void dragLeaveEvent(QDragLeaveEvent* e) override { setDropAt(QPoint(), false); e->accept(); }
    void dropEvent(QDropEvent* e) override { setDropAt(QPoint(), false); DropView::dropEvent(e); }
};

class FileManagerWindow : public QMainWindow {
public:
    explicit FileManagerWindow(const QString& initialTarget, const QString& selectPath)
        : m_root(shellRoot()), m_theme(apptheme::load()) {
        setObjectName("zoria-files");
        setWindowTitle("INDEX");

        QStringList searchPaths = QIcon::themeSearchPaths();
        QString userIcons = QDir::homePath() + "/.local/share/icons";
        if (!searchPaths.contains(userIcons)) searchPaths.prepend(userIcons);
        if (!searchPaths.contains("/usr/share/icons")) searchPaths.append("/usr/share/icons");
        QIcon::setThemeSearchPaths(searchPaths);

        loadPrefs();
        buildUi();
        m_hiddenBtn->setChecked(m_showHidden);
        m_holdBtn->setChecked(m_hold);
        applyTheme(m_theme);
        setView(m_view);
        if (m_prefs.value("info").toBool()) { m_info->setVisible(true); m_infoBtn->setChecked(true); }
        m_wantSplit = m_prefs.value("split").toBool();
        ravenAsk();
        m_ravenTimer = new QTimer(this);
        m_ravenTimer->setInterval(2500);
        connect(m_ravenTimer, &QTimer::timeout, this, [this] { if (isVisible()) ravenAsk(); });
        m_ravenTimer->start();
        driveAsk();
        m_driveTimer = new QTimer(this);
        m_driveTimer->setInterval(5000);
        connect(m_driveTimer, &QTimer::timeout, this, [this] { if (isVisible()) driveAsk(); });
        m_driveTimer->start();
        apptheme::watch(this, [this](const apptheme::Theme& next) {
            m_theme = next;
            applyTheme(m_theme);
            refresh();
        });

        if (!selectPath.isEmpty()) {
            QFileInfo sfi(selectPath);
            navigateTo(sfi.isDir() ? sfi.absoluteFilePath() : sfi.absolutePath(), true, sfi.absoluteFilePath());
        } else if (isTrashUri(initialTarget) || isRecentUri(initialTarget)) {
            navigateTo(initialTarget, true);
        } else {
            QFileInfo fi(initialTarget.isEmpty() ? QDir::homePath() : initialTarget);
            navigateTo(fi.exists() && fi.isDir() ? fi.absoluteFilePath() : QDir::homePath(), true);
        }
    }

    ~FileManagerWindow() override {
        { std::lock_guard<std::mutex> shut(s_gate); s_open = false; }   // a folder still being read beside the window hands nothing over any more
        if (m_search) m_search->stop = true;
        // A script still running (RAVEN being asked, LOCKET at work, a drive being mounted) must not answer a window
        // that is going: its answer would reach members that no longer exist. Cut loose, and ended.
        for (auto dlg : findChildren<QDialog*>())
            if (auto drive = dynamic_cast<SharedDrive*>(dlg)) drive->reject();
        const auto running = findChildren<QProcess*>();
        for (QProcess* p : running) {
            p->disconnect(this);
            if (p->state() != QProcess::NotRunning) { p->kill(); p->waitForFinished(500); }
        }
    }

    QJsonObject dumpState() const {
        QJsonArray arr;
        QJsonArray groups;
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
            auto* it = m_tree->topLevelItem(i);
            if (it->data(0, RoleGroup).toBool()) { groups.append(it->text(0)); continue; }
            arr.append(QJsonObject{
                {"name", it->text(0)},
                {"path", it->data(0, RolePath).toString()},
                {"isDir", it->data(0, RoleIsDir).toBool()},
                {"thumb", it->data(0, RoleThumb).toBool()},
                {"icon", it->data(0, RoleIsDir).toBool() ? folderIconOf(it->data(0, RolePath).toString()) : QString()}
            });
        }
        return QJsonObject{
            {"preset", m_theme.preset},
            {"uiScale", m_theme.uiScale},
            {"iconTheme", QIcon::themeName()},
            {"path", m_currentPath},
            {"count", arr.size()},
            {"entries", arr},
            {"places", placesJson()},
            {"crumbs", crumbsJson()},
            {"groups", groups},
            {"info", QJsonObject{{"shown", !m_info->isHidden()}, {"name", m_infoName->text()}, {"text", m_infoText->text()}, {"picture", !m_infoPic->pixmap().isNull()}}},
            {"empty", m_panes[m_active].empty->isHidden() ? QString() : m_panes[m_active].empty->text()},
            {"selected", QJsonArray::fromStringList(selectedPaths())},
            {"view", viewName(m_view)},
            {"tree", inSpace() ? m_panes[m_active].space->json() : QJsonObject()},
            {"hidden", m_showHidden},
            {"zoom", QJsonObject{{"step", m_zoom}, {"factor", zoomed()}, {"grid", m_grid->iconSize().width()}, {"list", m_tree->iconSize().width()},
                                 {"cell", m_grid->gridSize().width()}, {"thumb", thumbEdge()}, {"shown", shownThumbEdge()},
                                 {"text", QFontInfo(m_tree->font()).pixelSize()}, {"names", QFontInfo(m_grid->font()).pixelSize()}}},
            {"status", m_statusLabel->text()},
            {"title", windowTitle()},
            {"split", m_split},
            {"active", m_active},
            {"panes", QJsonArray::fromStringList(m_split ? QStringList{m_active == 0 ? m_currentPath : m_panes[0].path, m_active == 1 ? m_currentPath : m_panes[1].path}
                                                         : QStringList{m_currentPath})},
            {"otherEntries", otherEntriesJson()},
            {"tabs", tabsJson()},
            {"tab", m_tab},
            {"hold", m_hold},
            {"undo", m_undo.isEmpty() ? QString() : m_undo.last().title},
            {"sort", QString(m_sortKey + (m_sortDown ? " down" : ""))},
            {"header", headerJson()},
            {"queue", queueJson()},
            {"queuePanel", QJsonObject{{"shown", !m_queuePanel->isHidden()}, {"rows", int(m_rows.size())}, {"head", m_queueHead->text()},
                                       {"height", m_queuePanel->isHidden() ? 0 : m_queuePanel->height()}, {"clear", !m_clearBtn->isHidden()},
                                       {"window", QJsonArray{width(), height()}}, {"list", queueRowsJson()}}}
        };
    }

    QJsonArray otherEntriesJson() const {                           // the names the pane that is not active shows
        QJsonArray out;
        if (!m_split) return out;
        const Pane& other = m_panes[1 - m_active];
        for (int i = 0; i < other.tree->topLevelItemCount(); ++i)
            if (!other.tree->topLevelItem(i)->data(0, RoleGroup).toBool()) out.append(other.tree->topLevelItem(i)->text(0));
        return out;
    }
    QJsonArray placesJson() const {
        QJsonArray out;
        for (int i = 0; i < m_places->count(); ++i)
        {
            QJsonObject o{{"label", m_places->item(i)->text()}, {"path", m_places->item(i)->data(RolePath).toString()}};
            if (m_places->item(i)->data(RoleUsage).isValid()) o.insert("used", m_places->item(i)->data(RoleUsage).toDouble());
            if (m_places->item(i)->data(RoleEject).toBool()) o.insert("eject", true);
            if (!m_places->item(i)->toolTip().isEmpty()) o.insert("tip", m_places->item(i)->toolTip());
            out.append(o);
        }
        return out;
    }
    void open(const QString& target) { navigateTo(target, true); }
    void showIcons() { m_viewForced = true; forEachPane([this] { setView(IconsView); }); }
    void chooseViewForTest(const QString& v) { if (v == "everywhere") useViewEverywhere(); else chooseView(viewNamed(v)); }
    bool chmodForTest(const QString& path, const QString& letters) { return setPermissionLetters(path, letters); }
    void searchForTest(const QString& text) { startSearch(text); }
    // a real click on a heading of the list, as the mouse would make it
    void clickHeaderForTest(int column) {
        show();
        QCoreApplication::processEvents();
        QHeaderView* h = m_tree->header();
        QPoint at(h->sectionViewportPosition(column) + h->sectionSize(column) / 2, h->height() / 2);
        for (QEvent::Type type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent e(type, at, h->viewport()->mapToGlobal(at), Qt::LeftButton, type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
            QCoreApplication::sendEvent(h->viewport(), &e);
        }
        QCoreApplication::processEvents();
    }
    QJsonArray headerJson() const { QJsonArray out; for (int c = 0; c < 4; ++c) out.append(m_tree->headerItem()->text(c)); return out; }
    static void thumbsByNeedForTest(bool on) { s_thumbsByNeed = on; }
    void connectForTest(const QString& uri) { if (uri == "ask") askForServer(); else connectServer(uri); }
    void disconnectForTest(const QString& path) { disconnectServer(path); }
    void queueDemoForTest(int many) { queueDemo(many); show(); QCoreApplication::processEvents(); pollQueue(); QCoreApplication::processEvents(); }
    void tidyAfterForTest(int ms) { m_tidyAfter = ms; m_tidyTold = true; }
    void mountForTest(const QString& device) { if (device.startsWith("wake://")) wakeDrive(device.mid(7), device.mid(7)); else mountDrive(device); }
    void unmountForTest(const QString& where, bool off) { unmountDrive(where, off); }
    void splitForTest(const QString& otherFolder, bool rightActive) {
        setSplit(true);
        if (!otherFolder.isEmpty()) withPane(1, [this, otherFolder] { navigateTo(otherFolder, true); });
        activate(rightActive ? 1 : 0);
        chrome();
        updateStatus();
    }
    void restoreSplit() { if (m_wantSplit) setSplit(true); }

    // INDEX as the shell's file chooser (--choose file|picture|folder|save; ZORIA's portal asks it for every app's
    // "Open…" and "Save…"): the same window, a bar at the foot with what is chosen and CANCEL / CHOOSE. Pictures open
    // as icons, so you see them; a double click (or Enter) on a file chooses it; a folder is gone into, and in a folder
    // chooser CHOOSE takes the folder selected, else the one shown.
    //   --multiple            several files at once (OPEN N)
    //   --filter "Label|*.png;image/*"   (again for more) the kinds the app takes; the bar's Type list picks one,
    //                         and only those files show (folders always); --filter-current N starts on the Nth
    //   --choose save --name NAME        a name field: the folder shown is where it goes, a file clicked lends its
    //                         name, another type swaps the name's extension; an existing name asks "Replace?".
    //                         Nothing is written here: the app writes the file.
    // What was chosen is printed by main(), one path a line; closing the window chooses nothing.
    struct Filter { QString label; QStringList globs, mimes; };
    static bool pictureName(const QString& path) {
        static const QStringList kinds{"png", "jpg", "jpeg", "webp", "svg", "gif", "bmp"};
        return kinds.contains(QFileInfo(path).suffix().toLower());
    }
    static Filter filterFrom(const QString& spec) {               // "Label|*.png;*.jpg;image/png"
        Filter f;
        const int bar = spec.indexOf('|');
        f.label = bar < 0 ? spec : spec.left(bar);
        for (const QString& p : (bar < 0 ? QString() : spec.mid(bar + 1)).split(';', Qt::SkipEmptyParts))
            (p.contains('/') ? f.mimes : f.globs).append(p.trimmed());
        if (f.label.isEmpty()) f.label = (f.globs + f.mimes).join(", ");
        return f;
    }
    bool matchesFilter(const QString& path) const {
        if (m_filters.isEmpty() || m_filterAt < 0 || m_filterAt >= m_filters.size()) return true;
        const Filter& f = m_filters[m_filterAt];
        if (f.globs.isEmpty() && f.mimes.isEmpty()) return true;
        const QString name = QFileInfo(path).fileName();
        for (const QString& g : f.globs)
            if (g == "*" || QRegularExpression(QRegularExpression::wildcardToRegularExpression(g), QRegularExpression::CaseInsensitiveOption).match(name).hasMatch()) return true;
        if (!f.mimes.isEmpty()) {
            const QMimeType t = m_mimes.mimeTypeForFile(path, QMimeDatabase::MatchExtension);
            for (const QString& m : f.mimes) {
                if (m.endsWith("/*") ? t.name().startsWith(m.left(m.size() - 1)) : t.inherits(m)) return true;
            }
        }
        return false;
    }
    bool choosable(const QString& path) const {
        if (m_chooseKind == "folder") return QFileInfo(path).isDir();
        if (!QFileInfo(path).isFile()) return false;
        if (m_chooseKind == "picture" && !pictureName(path)) return false;
        return matchesFilter(path);
    }
    QStringList chooseCandidates() const {
        auto sel = selectedEntries();
        if (m_chooseKind == "folder") {
            if (sel.size() == 1 && sel.first().isDir) return {sel.first().path};
            return isPlainFolder(m_currentPath) ? QStringList{m_currentPath} : QStringList();
        }
        if (m_chooseKind == "save") {
            const QString name = m_saveName ? m_saveName->text().trimmed() : QString();
            if (name.isEmpty() || name.contains('/') || name == "." || name == ".." || !isPlainFolder(m_currentPath)) return {};
            return {QDir(m_currentPath).filePath(name)};
        }
        QStringList out;
        for (const auto& e : sel) if (!e.isDir && choosable(e.path)) out << e.path;
        if (!m_multiple && out.size() != 1) return {};
        return out;
    }
    QString chooseCandidate() const { const QStringList c = chooseCandidates(); return c.size() == 1 ? c.first() : QString(); }
    // the end: in a save chooser an existing name asks first (the app is the one that writes it)
    void chooseNow(const QStringList& paths) {
        if (paths.isEmpty()) return;
        if (m_chooseKind == "save") {
            const QFileInfo fi(paths.first());
            if (fi.isDir()) { navigateTo(fi.filePath(), true); m_saveName->clear(); return; }
            if (fi.exists() && choose("confirm", m_chooseTitle, "Replace “" + fi.fileName() + "”?",
                                      "A file of that name is already in " + fi.dir().dirName() + "; saving replaces what it holds.",
                                      {"Cancel", "Replace"}, 0) != 1) return;
        }
        m_chosen = paths.join('\n');
        close();
    }
    void chooseNow(const QString& path) {                         // a double click or Enter on a file
        if (m_chooseKind == "save") { m_saveName->setText(QFileInfo(path).fileName()); chooseNow(chooseCandidates()); return; }
        chooseNow(QStringList{path});
    }
    void updateChooseBar() {
        if (!m_chooseBar) return;
        const QStringList c = chooseCandidates();
        QString what;
        if (m_chooseKind == "save") what = isPlainFolder(m_currentPath) ? "Into " + QFileInfo(m_currentPath).fileName() : "Choose a folder to save in";
        else if (c.isEmpty()) what = m_chooseKind == "picture" ? (m_multiple ? "Select pictures" : "Select a picture")
                                     : m_chooseKind == "folder" ? "Select a folder" : m_multiple ? "Select files" : "Select a file";
        else if (c.size() == 1) what = QFileInfo(c.first()).fileName().isEmpty() ? c.first() : QFileInfo(c.first()).fileName();
        else {
            QStringList names;
            for (const QString& x : c) names << QFileInfo(x).fileName();
            what = QString("%1 %2 · %3").arg(c.size()).arg(m_chooseKind == "picture" ? "pictures" : "files", names.join(", "));
        }
        m_chooseName->setFull(what);
        m_chooseName->setEnabled(!c.isEmpty() || m_chooseKind == "save");
        m_chooseName->update();
        m_chooseBtn->setEnabled(!c.isEmpty());
        if (m_chooseKind != "save" && m_chooseKind != "folder")
            m_chooseBtn->setText(m_multiple && c.size() > 1 ? QString("Open %1").arg(c.size()) : "Open");
    }
    // another type: the list shows its files, and a name being saved takes its extension
    void pickFilter(int at) {
        m_filterAt = at;
        if (m_saveName && at >= 0 && at < m_filters.size()) {
            QString ext;
            for (const QString& g : m_filters[at].globs)
                if (g.startsWith("*.") && !g.mid(2).contains(QRegularExpression("[*?\\[]"))) { ext = g.mid(1); break; }
            QString name = m_saveName->text();
            if (!ext.isEmpty() && !name.isEmpty() && !name.endsWith(ext, Qt::CaseInsensitive)) {
                const int dot = name.lastIndexOf('.');
                m_saveName->setText((dot > 0 ? name.left(dot) : name) + ext);
            }
        }
        refreshAll();
        updateChooseBar();
    }
    void beChooser(const QString& kind, const QString& title, bool multiple = false, const QStringList& filters = {}, int filterAt = 0,
                   const QString& name = QString()) {
        m_chooseKind = kind == "picture" || kind == "folder" || kind == "save" ? kind : "file";
        m_multiple = multiple && (m_chooseKind == "file" || m_chooseKind == "picture");
        for (const QString& f : filters) m_filters.append(filterFrom(f));
        m_filterAt = m_filters.isEmpty() ? -1 : std::clamp(filterAt, 0, int(m_filters.size()) - 1);
        m_chooseTitle = !title.isEmpty() ? title : m_chooseKind == "picture" ? (m_multiple ? "Choose Pictures" : "Choose a Picture")
                      : m_chooseKind == "folder" ? "Choose a Folder" : m_chooseKind == "save" ? "Save As" : m_multiple ? "Choose Files" : "Choose a File";
        m_chooseBar = new QWidget(centralWidget());
        m_chooseBar->setObjectName("fmChooseBar");
        auto* grid = new QGridLayout(m_chooseBar);
        grid->setContentsMargins(px(12), px(8), px(12), px(8));
        grid->setHorizontalSpacing(px(8));
        grid->setVerticalSpacing(px(6));
        m_chooseName = new ElideLabel(m_chooseBar);
        m_chooseName->setObjectName("fmChooseName");
        auto* cancel = new QPushButton("Cancel", m_chooseBar);
        m_chooseBtn = new QPushButton(m_chooseKind == "save" ? "Save" : m_chooseKind == "folder" ? "Choose" : "Open", m_chooseBar);
        m_chooseBtn->setDefault(true);
        QComboBox* types = nullptr;
        if (m_filters.size() > 1 || (m_chooseKind == "save" && !m_filters.isEmpty())) {
            types = new QComboBox(m_chooseBar);
            types->setObjectName("fmChooseType");
            for (const Filter& f : m_filters) types->addItem(f.label);
            types->setCurrentIndex(m_filterAt);
            connect(types, &QComboBox::currentIndexChanged, this, [this](int at) { pickFilter(at); });
        }
        auto* buttons = new QHBoxLayout;
        buttons->setSpacing(px(8));
        buttons->addWidget(cancel);
        buttons->addWidget(m_chooseBtn);
        if (m_chooseKind == "save") {
            m_saveName = new QLineEdit(name, m_chooseBar);
            m_saveName->setObjectName("fmChooseField");
            auto* nameLabel = new QLabel("Name", m_chooseBar);
            nameLabel->setObjectName("fmChooseLabel");
            grid->addWidget(nameLabel, 0, 0);
            grid->addWidget(m_saveName, 0, 1);
            grid->addWidget(m_chooseName, 0, 2);
            if (types) {
                auto* typeLabel = new QLabel("Type", m_chooseBar);
                typeLabel->setObjectName("fmChooseLabel");
                grid->addWidget(typeLabel, 1, 0);
                grid->addWidget(types, 1, 1);
            }
            grid->addLayout(buttons, types ? 1 : 0, types ? 2 : 3, Qt::AlignRight);
            grid->setColumnStretch(1, 1);
            connect(m_saveName, &QLineEdit::textChanged, this, [this] { updateChooseBar(); });
            connect(m_saveName, &QLineEdit::returnPressed, this, [this] { chooseNow(chooseCandidates()); });
            QTimer::singleShot(0, m_saveName, [this] {             // the name, not its extension, ready to be typed over
                m_saveName->setFocus();
                const int dot = m_saveName->text().lastIndexOf('.');
                m_saveName->setSelection(0, dot > 0 ? dot : m_saveName->text().size());
            });
        } else {
            grid->addWidget(m_chooseName, 0, 0);
            if (types) grid->addWidget(types, 0, 1);
            grid->addLayout(buttons, 0, 2);
            grid->setColumnStretch(0, 1);
        }
        static_cast<QVBoxLayout*>(centralWidget()->layout())->addWidget(m_chooseBar);
        connect(cancel, &QPushButton::clicked, this, [this] { m_chosen.clear(); close(); });
        connect(m_chooseBtn, &QPushButton::clicked, this, [this] { chooseNow(chooseCandidates()); });
        auto* esc = new QShortcut(QKeySequence(Qt::Key_Escape), this);
        esc->setContext(Qt::WindowShortcut);
        connect(esc, &QShortcut::activated, this, [this] { if (!m_asking) { m_chosen.clear(); close(); } });
        if (m_chooseKind == "picture") { m_viewForced = true; forEachPane([this] { setView(IconsView); }); }
        refreshAll();
        chrome();
        updateChooseBar();
    }
    // tests: NAMES selected in the view shown and dragged with the pointer, as far as a drag would start; what it carries
    QJsonObject dragForTest(const QStringList& names) {
        settle();
        show();
        QCoreApplication::processEvents();
        QJsonObject out{{"started", false}};
        s_dragProbe = [&out](QMimeData* mime, const QPixmap& picture) {
            QJsonArray urls;
            for (const QUrl& u : mime->urls()) urls.append(u.toString());
            out = QJsonObject{{"started", true}, {"urls", urls}, {"formats", QJsonArray::fromStringList(mime->formats())}, {"picture", picture.width()}};
        };
        QAbstractItemView* view = m_gridMode ? static_cast<QAbstractItemView*>(m_grid) : static_cast<QAbstractItemView*>(m_tree);
        QStringList paths;
        for (const QString& n : names) paths.append(QDir(m_currentPath).filePath(n));
        selectPaths(paths);
        if (m_gridMode) for (int i = 0; i < m_grid->count(); ++i) m_grid->item(i)->setSelected(paths.contains(m_grid->item(i)->data(RolePath).toString()));
        QRect r;
        if (m_gridMode) { for (int i = 0; i < m_grid->count(); ++i) if (m_grid->item(i)->data(RolePath).toString() == paths.value(0)) r = m_grid->visualItemRect(m_grid->item(i)); }
        else for (int i = 0; i < m_tree->topLevelItemCount(); ++i) if (m_tree->topLevelItem(i)->data(0, RolePath).toString() == paths.value(0)) r = m_tree->visualItemRect(m_tree->topLevelItem(i));
        if (r.isNull()) { s_dragProbe = nullptr; return out; }
        QPoint at = r.center(), to = at + QPoint(QApplication::startDragDistance() * 3, QApplication::startDragDistance() * 3);
        auto send = [view](QEvent::Type type, QPoint pos, Qt::MouseButton button, Qt::MouseButtons buttons, Qt::KeyboardModifiers mods) {
            QMouseEvent e(type, QPointF(pos), QPointF(view->viewport()->mapToGlobal(pos)), button, buttons, mods);
            QCoreApplication::sendEvent(view->viewport(), &e);
        };
        // a press on one of several selected rows keeps them all selected (it would select only that one on release)
        send(QEvent::MouseButtonPress, at, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        send(QEvent::MouseMove, at + QPoint(2, 2), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        send(QEvent::MouseMove, to, Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        send(QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        s_dragProbe = nullptr;
        return out;
    }
    // tests: FILES dropped on the row named ONTO (empty: on the view itself), from INDEX or from another program, with
    // Shift or Ctrl held; what the drop did ("move", "copy") and where things are once the queue is done
    QJsonObject dropForTest(const QStringList& files, const QString& onto, const QString& mods, bool external) {
        settle();
        show();
        QCoreApplication::processEvents();
        QMimeData* mime = external ? new QMimeData() : indexDragMime(files);
        if (external) { QList<QUrl> urls; for (const QString& f : files) urls.append(QUrl::fromLocalFile(f)); mime->setUrls(urls); }
        QAbstractScrollArea* view = inSpace() ? static_cast<QAbstractScrollArea*>(m_panes[m_active].space)
                                  : m_gridMode ? static_cast<QAbstractScrollArea*>(m_grid) : static_cast<QAbstractScrollArea*>(m_tree);
        QPoint at(view->viewport()->width() - 4, view->viewport()->height() - 4);
        if (!onto.isEmpty()) {
            QString want = QDir(m_currentPath).filePath(onto);
            if (inSpace()) at = m_panes[m_active].space->placeOf(want).center();
            else if (m_gridMode) { for (int i = 0; i < m_grid->count(); ++i) if (m_grid->item(i)->data(RolePath).toString() == want) at = m_grid->visualItemRect(m_grid->item(i)).center(); }
            else for (int i = 0; i < m_tree->topLevelItemCount(); ++i) if (m_tree->topLevelItem(i)->data(0, RolePath).toString() == want) at = m_tree->visualItemRect(m_tree->topLevelItem(i)).center();
        }
        Qt::KeyboardModifiers km = mods == "shift" ? Qt::ShiftModifier : mods == "ctrl" ? Qt::ControlModifier : Qt::NoModifier;
        QDragEnterEvent enter(QPointF(at), Qt::CopyAction | Qt::MoveAction, mime, Qt::NoButton, km);
        QCoreApplication::sendEvent(view->viewport(), &enter);
        QDragMoveEvent move(QPointF(at), Qt::CopyAction | Qt::MoveAction, mime, Qt::NoButton, km);
        QCoreApplication::sendEvent(view->viewport(), &move);
        QString offered = move.dropAction() == Qt::MoveAction ? "move" : "copy";
        QDropEvent drop(QPointF(at), Qt::CopyAction | Qt::MoveAction, mime, Qt::NoButton, km);
        QCoreApplication::sendEvent(view->viewport(), &drop);
        Qt::DropAction did = inSpace() ? m_panes[m_active].space->lastDrop : m_gridMode ? m_grid->lastDrop : m_tree->lastDrop;
        m_tree->lastDrop = m_grid->lastDrop = Qt::IgnoreAction;
        settle();
        delete mime;
        return QJsonObject{{"offered", offered}, {"did", did == Qt::MoveAction ? "move" : did == Qt::CopyAction ? "copy" : "none"},
                           {"told", drop.dropAction() == Qt::MoveAction ? "move" : "copy"}, {"state", dumpState()}};
    }
    // tests: these folders (paths under the one shown) opened in the Tree view, one after another, and every size read
    void openInSpaceForTest(const QStringList& folders) {
        auto* space = m_panes[m_active].space;
        settle();
        for (const QString& f : folders) space->openForTest(QDir(m_currentPath).filePath(f));
        for (int i = 0; i < 400 && !(space->sized() && i > 20); ++i) waitForTest(10);
    }
    // tests: the biggest thumbnail the view holds now, in pixels (0: none)
    int shownThumbEdge() const {
        int most = 0;
        for (const Pane& pane : m_panes)
            for (auto it = pane.thumbRows.begin(); it != pane.thumbRows.end(); ++it)
                if (it.value().second) for (const QSize& z : it.value().second->icon().availableSizes()) most = std::max(most, z.width());
        return most;
    }
    // tests: zoom BY steps as the keys would (0: Ctrl+0), or turn the wheel by DELTA over the view with Ctrl held
    void zoomForTest(int by) { if (by == 0) zoom(0); else for (int i = 0; i < std::abs(by); ++i) zoom(by > 0 ? 1 : -1); }
    void wheelForTest(int delta) {
        settle();
        QWidget* port = m_gridMode ? m_grid->viewport() : m_tree->viewport();
        QPointF at(port->width() / 2.0, port->height() / 2.0);
        QWheelEvent e(at, port->mapToGlobal(at), QPoint(), QPoint(0, delta), Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(port, &e);
    }
    QString chosen() const { return m_chosen; }
    bool chooser() const { return !m_chooseKind.isEmpty(); }
    // tests: NAMES (a, b, …) selected in the folder shown and CHOOSE pressed ("" presses it with nothing selected;
    // "-" cancels). A save chooser types the name instead; "type:N" first picks the Nth type. An existing name is
    // asked about as the window asks (ZORIA_FILES_ANSWER=Replace says yes).
    void chooseForTest(QString names) {
        settle();
        m_unattended = true;
        if (names == "-") { m_chosen.clear(); return; }
        if (names.startsWith("type:")) {
            const int comma = names.indexOf(',');
            pickFilter(names.mid(5, comma < 0 ? -1 : comma - 5).toInt());
            names = comma < 0 ? QString() : names.mid(comma + 1);
            settle();
        }
        if (m_chooseKind == "save") {
            if (!names.isEmpty()) m_saveName->setText(names);
        } else if (names.isEmpty()) { m_tree->clearSelection(); m_grid->clearSelection(); }
        else {
            QStringList want;
            for (const QString& n : names.split(',')) want << QDir(m_currentPath).filePath(n);
            selectPaths(want);
            m_grid->clearSelection();                               // the icons show: select them there as well
            for (int i = 0; i < m_grid->count(); ++i) if (want.contains(m_grid->item(i)->data(RolePath).toString())) m_grid->item(i)->setSelected(true);
        }
        const QStringList c = chooseCandidates();
        if (c.isEmpty()) return;
        const QString before = m_chosen;
        chooseNow(c);
        if (m_chosen == before && m_chooseKind == "save") m_chosen.clear();   // "Replace?" answered Cancel
    }
    // tests: what the bar shows (its text, the button's, the types and which is picked, the name field)
    QJsonObject chooseBarForTest() {
        settle();
        QJsonArray types;
        for (const Filter& f : m_filters) types.append(f.label);
        return {{"text", m_chooseName ? m_chooseName->full() : QString()}, {"button", m_chooseBtn ? m_chooseBtn->text() : QString()},
                {"types", types}, {"type", m_filterAt}, {"name", m_saveName ? m_saveName->text() : QString()},
                {"shown", int(m_tree->topLevelItemCount())}, {"title", windowTitle()}};
    }
    QString m_chooseKind, m_chooseTitle, m_chosen;
    bool m_multiple = false;
    QList<Filter> m_filters;
    int m_filterAt = -1;
    QLineEdit* m_saveName = nullptr;
    QWidget* m_chooseBar = nullptr;
    ElideLabel* m_chooseName = nullptr;
    QPushButton* m_chooseBtn = nullptr;
    // no folder was asked for: the tabs of last time, the one that was in front in front
    void restoreTabs() {
        QStringList open;
        for (const QJsonValue& v : m_prefs.value("tabs").toArray())
            if (isTrashUri(v.toString()) || isRecentUri(v.toString()) || (fq::awake(v.toString()) && QFileInfo(v.toString()).isDir())) open.append(v.toString());
        if (open.size() < 2) return;
        navigateTo(open.first(), true);
        for (int i = 1; i < open.size(); ++i) openTab(open[i]);
        m_tabBar->setCurrentIndex(std::clamp(m_prefs.value("tab").toInt(), 0, int(open.size()) - 1));
    }
    void closeForTest() { close(); }
    // the rename question for this name, built as it is shown: the least size it insists on, and a picture of it
    QString paceForTest(double rate, qint64 left) const { return paceWords(rate, left); }
    // text typed into the path field, then keys pressed on it: what the field holds after each
    QJsonArray typeForTest(const QString& text, const QStringList& keys) {
        typePath();
        m_pathEdit->setText(text);
        m_pathEdit->setCursorPosition(int(text.size()));
        suggestFor(text);
        QJsonArray out;
        out.append(m_pathEdit->text());
        for (const QString& k : keys) {
            int key = k == "right" ? Qt::Key_Right : k == "down" ? Qt::Key_Down : k == "up" ? Qt::Key_Up : k == "tab" ? Qt::Key_Tab : k == "left" ? Qt::Key_Left : Qt::Key_End;
            QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier);
            QApplication::sendEvent(m_pathEdit, &press);
            out.append(m_pathEdit->text());
        }
        return out;
    }
    QJsonObject askShapeForTest(const QString& name, const QString& picture) {
        QDialog dlg(this);
        QLineEdit* edit = buildAsk(dlg, "Rename", "New name:", name, true);
        if (!picture.isEmpty()) { dlg.show(); QCoreApplication::processEvents(); dlg.grab().save(picture); dlg.hide(); }
        return QJsonObject{{"stem", nameStem(name)}, {"width", std::max(askWidth(name), px(460))},
                           {"leastWidth", dlg.minimumWidth()}, {"leastHeight", dlg.minimumHeight()}, {"fieldHeight", edit->minimumHeight()},
                           {"selected", edit->selectedText()}};
    }
    // Every dialog INDEX can open, built the way it is shown and shown offscreen: its kind, the least size its kind
    // promises, the size it holds, and whether anything in it is cut off or squeezed. With a folder to write into, a
    // picture of each.
    QJsonArray dialogsForTest(const QString& pictures) {
        QJsonArray out;
        QString longName = "a file with a rather long name that has to fit somewhere sensible.tar.gz";
        auto report = [&](const QString& what, QDialog& dlg) {
            dlg.show();
            QCoreApplication::processEvents();
            const char* kind = dlg.property("kind").toByteArray().constData();
            int w = 0, h = 0;
            QByteArray kindName = dlg.property("kind").toByteArray();
            for (const DialogKind& k : Dialogs) if (kindName == k.name) { w = px(k.width); h = px(k.height); }
            Q_UNUSED(kind);
            bool cut = false, squeezed = false;
            for (QWidget* child : dlg.findChildren<QWidget*>()) {
                if (!child->isVisibleTo(&dlg) || child->window() != &dlg) continue;
                bool control = qobject_cast<QPushButton*>(child) || qobject_cast<QLineEdit*>(child) || qobject_cast<QCheckBox*>(child);
                if (!control && !qobject_cast<QLabel*>(child)) continue;
                QRect r(child->mapTo(&dlg, QPoint(0, 0)), child->size());
                if (!dlg.rect().contains(r)) cut = true;
                if (control && (child->height() < px(22) || child->width() < px(40)) && !qobject_cast<QCheckBox*>(child)) squeezed = true;
                if (auto* label = qobject_cast<QLabel*>(child))
                    if (label->wordWrap() && label->height() < label->heightForWidth(label->width())) squeezed = true;
            }
            if (!pictures.isEmpty()) dlg.grab().save(pictures + "/" + what + ".png");
            out.append(QJsonObject{{"dialog", what}, {"kind", QString::fromLatin1(kindName)}, {"leastWidth", w}, {"leastHeight", h},
                                   {"minimumWidth", dlg.minimumWidth()}, {"minimumHeight", dlg.minimumHeight()},
                                   {"width", dlg.width()}, {"height", dlg.height()}, {"cut", cut}, {"squeezed", squeezed}});
            dlg.hide();
        };
        { QDialog d(this); buildAsk(d, "Rename", "New name:", longName, true); report("rename", d); }
        { QDialog d(this); buildAsk(d, "New Folder", "Folder name:", "New Folder", false); report("new-folder", d); }
        { QDialog d(this); buildAsk(d, "New File", "File name:", "New File.txt", true); report("new-file", d); }
        { QDialog d(this); buildAsk(d, "Rename 12 Items", "New name (# is the number, {name} the old name):", "{name} #", false); report("rename-many", d); }
        { QDialog d(this); buildAsk(d, "Compress to Archive", "Archive name (.tar.gz, .tar.xz, .tar.zst or .zip):", "folder.tar.gz", true, "archive"); report("compress", d); }
        { QDialog d(this); buildAsk(d, "Select", "Names like (* for anything, ? for one letter):", "*", false); report("select-by-name", d); }
        { QDialog d(this); buildChoice(d, "confirm", "Empty Trash", "Delete everything in the Trash for good?", "This cannot be undone.", {"Cancel", "Empty the Trash"}, 0);
          report("empty-trash", d); }
        { QDialog d(this); buildChoice(d, "confirm", "Delete Permanently", "Delete “" + longName + "” for good?", "This cannot be undone: they do not go to the Trash.",
                                       {"Cancel", "Delete"}, 0); report("delete", d); }
        { QDialog d(this); buildChoice(d, "confirm", "INDEX", "The queue is still working.", "Closing the window cancels what is left; what is already done stays.",
                                       {"Keep It Open", "Close"}, 0); report("close-while-working", d); }
        { QDialog d(this); QCheckBox* box = nullptr;
          buildChoice(d, "conflict", "Copy 3 items to Documents", "“" + longName + "” is already in /home/someone/Documents/a folder/another folder.",
                      "Skip leaves it as it is. Keep both gives the new one a numbered name. Replace moves the one that is there to the Trash first.",
                      {"Skip", "Keep Both", "Replace", "Cancel the Job"}, 0, "Do the same for the rest of this job", &box); report("name-taken", d); }
        { QDialog d(this); buildChoice(d, "notice", "Rename", "That name is taken here.", QString(), {"OK"}, 0); report("notice", d); }
        { QDialog d(this); fq::Job j; j.kind = fq::Kind::Copy; j.sources = {"/a/one", "/a/two"}; j.dest = "/somewhere/Documents";
          j.message = "Cannot read /a/one: Permission denied (and 1 more)";
          j.errors = {"Cannot read /a/one: Permission denied", "Writing /somewhere/Documents/" + longName + " failed: No space left on device"};
          j.skipped = {"two (already here)", longName};
          buildDetails(d, j); report("job-details", d); }
        { QDialog d(this); buildMenuSettings(d); report("menu-settings", d); }
        { QDialog d(this); buildShare(d, longName, {{"AAAAAAA-B", "the laptop"}, {"CCCCCCC-D", "a phone with a long name of its own"}}); report("drive-share", d); }
        { QDialog d(this); buildProperties(d, m_currentPath); report("properties", d); }
        { QDialog d(this); QString chosen; bool decided = false; buildIconChooser(d, m_currentPath, &chosen, &decided); report("folder-icon", d); }
        { QFileDialog d(this, "A picture for the folder", QDir::homePath(), "Pictures (*.png)"); d.setOption(QFileDialog::DontUseNativeDialog); holdSize(d, "picture");
          report("picture-for-icon", d); }
        return out;
    }
    // as if the pointer were on this file's row and Space were pressed
    void lookAtForTest(const QString& path) {
        show();
        QCoreApplication::processEvents();
        QAbstractItemView* view = m_gridMode ? static_cast<QAbstractItemView*>(m_grid) : static_cast<QAbstractItemView*>(m_tree);
        QRect row;
        if (m_gridMode) { for (int i = 0; i < m_grid->count(); ++i) if (m_grid->item(i)->data(RolePath).toString() == path) row = m_grid->visualItemRect(m_grid->item(i)); }
        else { for (int i = 0; i < m_tree->topLevelItemCount(); ++i) if (m_tree->topLevelItem(i)->data(0, RolePath).toString() == path) row = m_tree->visualItemRect(m_tree->topLevelItem(i)); }
        QCursor::setPos(view->viewport()->mapToGlobal(row.isValid() ? row.center() : QPoint(view->viewport()->width() - 4, view->viewport()->height() - 4)));
        QKeyEvent press(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier, " ");
        QApplication::sendEvent(view, &press);
    }
    void waitForTest(int ms) { QElapsedTimer t; t.start(); while (t.elapsed() < ms) { QThread::msleep(10); QCoreApplication::processEvents(); } }
    void setHold(bool on) { m_hold = on; m_holdBtn->blockSignals(true); m_holdBtn->setChecked(on); m_holdBtn->blockSignals(false); }
    void placeBeforeForTest(const QString& path, const QString& before) { placeBefore(path, before); }
    void setCopied(const QStringList& paths) { m_clipPaths = paths; m_clipCut = false; }
    void filterForTest(const QString& text) { m_filterEdit->setText(text); applyFilter(); }
    void copiedElsewhereForTest(const QString& path) {
        auto* mime = new QMimeData();
        mime->setUrls({QUrl::fromLocalFile(path)});
        QApplication::clipboard()->setMimeData(mime);
    }
    void showView(const QString& v) { m_viewForced = true; forEachPane([this, v] { setView(viewNamed(v)); }); }
    QJsonArray completionsJson(const QString& text) const { return QJsonArray::fromStringList(pathCompletions(text)); }
    QJsonObject propertiesJson(const QString& path) const { return propertiesOf(path, true); }
    void setIconOf(const QString& dir, const QString& icon) { applyFolderIcon(dir, icon); }
    // --drop-on: the same as files let go over a place in the sidebar or a folder
    void dropOn(const QString& target, const QStringList& files, bool move) { handleDrop(files, target, move); }
    // RAVEN's answer is waited for before anything is looked at (--dump-json, --list-actions, --shot)
    void ready() {
        m_unattended = true;
        while (m_ravenAsking || !m_listing.isEmpty()) { QThread::msleep(5); QCoreApplication::processEvents(); }
    }

    // files handed over on the command line (--copy-here, --move-here): jobs into the folder shown
    void takeIn(const QStringList& sources, bool move) { enqueue(move ? fq::Kind::Move : fq::Kind::Copy, sources, m_currentPath); }
    // --dump-json: there is no one to answer, so a job that asks skips; returns once the queue has nothing left
    void settle() {
        m_unattended = true;
        QCoreApplication::processEvents();
        if (m_thumbAsk && m_thumbAsk->isActive()) askShownThumbs();
        for (;;) {
            while (!m_queue.idle() || m_tools > 0 || !m_thumbs.idle() || searching() || !m_listing.isEmpty()) { QThread::msleep(10); pollQueue(); QCoreApplication::processEvents(); }
            pollQueue();                                            // what it collected may ask for more (a thumbnail made too small)
            if (m_thumbs.idle() && m_queue.idle()) break;
        }
    }

protected:
    void closeEvent(QCloseEvent* event) override {
        if (!m_chooseKind.isEmpty() && m_queue.idle()) { QMainWindow::closeEvent(event); return; }   // a chooser: your tabs stay as they were
        if (!m_queue.idle() && !m_unattended &&
            choose("confirm", "INDEX", "The queue is still working.", "Closing the window cancels what is left; what is already done stays.",
                   {"Keep It Open", "Close"}, 0) != 1) {
            event->ignore();
            return;
        }
        keepTab();                                                  // the first pane's tabs come back next time
        const QList<Tab>& first = m_active == 0 ? m_tabs : m_panes[0].tabs;
        QStringList open;
        for (const Tab& t : first) open.append(t.path);
        m_prefs.insert("tabs", first.size() > 1 ? QJsonArray::fromStringList(open) : QJsonArray());
        m_prefs.insert("tab", m_active == 0 ? m_tab : m_panes[0].tab);
        savePrefs();
        QMainWindow::closeEvent(event);
    }

    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() == QEvent::Wheel && (static_cast<QWheelEvent*>(event)->modifiers() & Qt::ControlModifier) && isPaneViewport(watched)) {
            m_wheelZoom += static_cast<QWheelEvent*>(event)->angleDelta().y();   // Ctrl+wheel: a step per notch, a touchpad adds up to one
            while (std::abs(m_wheelZoom) >= 120) { zoom(m_wheelZoom > 0 ? 1 : -1); m_wheelZoom -= m_wheelZoom > 0 ? 120 : -120; }
            return true;
        }
        if (event->type() == QEvent::Resize && m_view == CompactView && isPaneViewport(watched))   // the columns refit the new width
            QTimer::singleShot(0, this, [this] { forEachPane([this] { if (m_view == CompactView) sizeViews(); }); });
        if (m_places && watched == m_places->viewport() && (event->type() == QEvent::MouseMove || event->type() == QEvent::Leave)) {
            m_placeDelegate->over = event->type() == QEvent::Leave ? QPoint(-1, -1) : static_cast<QMouseEvent*>(event)->pos();
            m_places->viewport()->update();                         // the unmount mark lights up under the pointer
        }
        if (watched == m_crumbs && event->type() == QEvent::MouseButtonPress) { typePath(); return true; }
        if (watched == m_pathEdit && event->type() == QEvent::KeyPress) {
            auto* ke = static_cast<QKeyEvent*>(event);
            bool atEnd = m_pathEdit->cursorPosition() == m_pathEdit->text().size() && !m_pathEdit->hasSelectedText();
            if ((ke->key() == Qt::Key_Right && atEnd && ke->modifiers() == Qt::NoModifier) || ke->key() == Qt::Key_Tab) { if (takeSuggestion()) return true; }
            if ((ke->key() == Qt::Key_Down || ke->key() == Qt::Key_Up) && ke->modifiers() == Qt::NoModifier && stepSuggestion(ke->key() == Qt::Key_Down ? 1 : -1)) return true;
        }
        if (watched == m_pathEdit && event->type() == QEvent::FocusOut && static_cast<QFocusEvent*>(event)->reason() == Qt::PopupFocusReason)
            return QMainWindow::eventFilter(watched, event);        // the list of completions took the focus: still typing
        if (watched == m_pathEdit && (event->type() == QEvent::FocusOut ||
                                      (event->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape))) {
            m_pathStack->setCurrentIndex(0);
            m_pathEdit->setText(m_currentPath);
            return event->type() == QEvent::KeyPress;
        }
        if (watched == m_filterEdit && event->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
            m_filterBtn->setChecked(false);
            return true;
        }
        for (Pane& p : m_panes) {
            if (!p.tree) continue;
            if (watched == p.stack && event->type() == QEvent::Resize) p.empty->setGeometry(p.stack->rect());
            bool port = watched == p.tree->viewport() || watched == p.grid->viewport() || watched == p.space->viewport();
            if (port && event->type() == QEvent::Enter && isActiveWindow() && !qobject_cast<QLineEdit*>(QApplication::focusWidget())) {
                activate(int(&p - m_panes));                        // Space then looks at what the pointer is on
                focusView();
            }
            if (port && event->type() == QEvent::MouseButtonPress) {
                auto* me = static_cast<QMouseEvent*>(event);
                int which = int(&p - m_panes);
                if (me->button() == Qt::BackButton) { activate(which); m_backBtn->click(); return true; }       // the mouse's own back and forward
                if (me->button() == Qt::ForwardButton) { activate(which); m_fwdBtn->click(); return true; }
                if (me->button() == Qt::MiddleButton) {                 // a folder, middle click: in a tab of its own
                    QString dir = watched == p.space->viewport() ? p.space->pathAt(me->pos()) : watched == p.tree->viewport() ? p.tree->pathAt(me->pos()) : p.grid->pathAt(me->pos());
                    if (!dir.isEmpty()) { openTab(dir); return true; }
                }
            }
        }
        int pane = -1;
        for (int i = 0; i < 2; ++i) if (m_panes[i].tree && (watched == m_panes[i].tree || watched == m_panes[i].grid || watched == m_panes[i].space)) pane = i;
        if (pane >= 0 && (event->type() == QEvent::FocusIn || event->type() == QEvent::KeyPress)) activate(pane);
        if (pane >= 0 && event->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key() == Qt::Key_F6 && m_split) {
            activate(1 - pane);                                     // F6: the other pane
            focusView();
            return true;
        }
        if ((watched == m_tree || watched == m_grid || watched == m_panes[m_active].space) && event->type() == QEvent::KeyPress) {
            auto* ke = static_cast<QKeyEvent*>(event);
            if (ke->key() == Qt::Key_Space && ke->modifiers() == Qt::NoModifier) {
                triggerQuickLook(hoveredPath());                    // what the pointer is on, selected or not; Space never selects
                return true;
            }
            if ((ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) && ke->modifiers() == Qt::NoModifier) {
                activateSelected();
                return true;
            }
            if (ke->key() == Qt::Key_Backspace && ke->modifiers() == Qt::NoModifier) {
                goUp();
                return true;
            }
            if (ke->key() == Qt::Key_F2 && ke->modifiers() == Qt::NoModifier) {
                if (selectedEntries().size() > 1) renameMany(); else renameSelected();
                return true;
            }
            if (ke->key() == Qt::Key_Delete) {
                if (ke->modifiers() & Qt::ShiftModifier) deletePermanentlySelected();
                else trashSelected();
                return true;
            }
        }
        return QMainWindow::eventFilter(watched, event);
    }

private:
    QString m_root;
    apptheme::Theme m_theme;
    QString m_currentPath;
    QStringList m_history;
    int m_historyIndex = -1;
    bool m_showHidden = false;
    bool m_gridMode = false;
    enum View { ListView, IconsView, CompactView, TreeView };
    View m_view = ListView;
    int m_zoom = 0;                     // steps bigger or smaller than the theme's icon sizes (ZoomMin … ZoomMax)
    int m_fontNormal = 13;              // the theme's text size, in px (chrome())
    int m_wheelZoom = 0;                // Ctrl+wheel turned so far, short of a step
    QJsonObject m_prefs;                // $XDG_CONFIG_HOME/zoria/index.json: pins, the view, hidden files, what was opened here
    thumbs::Maker m_thumbs;
    // Two panes at most. The window works on one of them, the active one: m_tree, m_grid, m_stack, m_currentPath and
    // the history are that pane's, swapped in when a pane becomes active (swapTo); the other keeps showing what it had.
    // tabs: for each one where it is and where it has been; every pane has its own
    struct Tab { QString path; QStringList history; int index = -1; };
    struct Pane {
        QTabBar* tabBar = nullptr;
        QList<Tab> tabs;
        int tab = 0;
        DropView<QTreeWidget>* tree = nullptr;
        DropView<QListWidget>* grid = nullptr;
        SpaceView* space = nullptr;
        QStackedWidget* stack = nullptr;
        QWidget* card = nullptr;
        QLabel* where = nullptr;                                    // the pane's own path, shown when there are two
        QLabel* empty = nullptr;                                    // what to say when there is nothing to list
        QString path;
        QStringList history;
        int index = -1;
        int view = 0;                                               // each pane has its own view: its folder may ask for another
        QHash<QString, QPair<QTreeWidgetItem*, QListWidgetItem*>> thumbRows;   // who is waiting for which thumbnail
    };
    Pane m_panes[2];
    int m_active = 0;
    bool m_split = false;
    QHBoxLayout* m_paneRow = nullptr;
    QToolButton *m_splitBtn = nullptr, *m_infoBtn = nullptr;
    // the information panel: what is selected, with its picture
    QWidget* m_info = nullptr;
    QLabel *m_infoPic = nullptr, *m_infoName = nullptr, *m_infoText = nullptr;
    QPushButton* m_infoWall = nullptr;
    PlaceDelegate* m_placeDelegate = nullptr;
    QStringListModel* m_pathModel = nullptr;
    QList<Tab> m_tabs;                  // the active pane's tabs (swapped in with it)
    int m_tab = 0;
    QTabBar* m_tabBar = nullptr;
    bool m_switching = false, m_wantSplit = false;
    bool m_hold = false;                // review mode: what is asked for waits in the queue until it is let go
    QToolButton *m_holdBtn = nullptr, *m_undoBtn = nullptr;
    QPushButton* m_runAllBtn = nullptr;
    struct Undo { QString title; std::function<void()> run; int jobId = 0; };
    QList<Undo> m_undo;                 // what can be taken back, the latest last
    int m_deferredTrashUndo = 0;        // Ctrl+Z while the queued move to Trash is still running
    QHash<int, qint64> m_beganAt;       // when a job was first seen at work
    QSet<int> m_recorded, m_undoJobs;   // jobs already looked at for an undo; jobs that are undos themselves
    QString m_sortKey = "name";
    bool m_sortDown = false, m_foldersFirst = true;
    mutable QStringList m_clipPaths;
    mutable bool m_clipCut = false;
    QMimeDatabase m_mimes;
    QFileIconProvider m_iconProvider;

    QWidget* m_toolbar = nullptr;
    QToolButton *m_backBtn = nullptr, *m_fwdBtn = nullptr, *m_upBtn = nullptr, *m_homeBtn = nullptr;
    QLineEdit *m_pathEdit = nullptr, *m_filterEdit = nullptr;
    QToolButton *m_newDirBtn = nullptr, *m_viewBtn = nullptr, *m_hiddenBtn = nullptr, *m_filterBtn = nullptr;
    QPushButton* m_emptyTrashBtn = nullptr;
    QStackedWidget* m_pathStack = nullptr;      // the path as crumbs, or as text to type in
    QWidget* m_crumbs = nullptr;
    QLabel* m_sideTitle = nullptr;

    QSplitter* m_splitter = nullptr;
    DropView<QListWidget>* m_places = nullptr;
    QStackedWidget* m_stack = nullptr;
    DropView<QTreeWidget>* m_tree = nullptr;
    DropView<QListWidget>* m_grid = nullptr;
    QJsonObject m_raven;                // what RAVEN last said: {on, peers, transfers, dir}
    QTimer* m_ravenTimer = nullptr;
    bool m_ravenAsking = false;
    QLabel *m_statusLabel = nullptr, *m_freeLabel = nullptr;
    QString m_counts;

    // the action queue and its panel at the bottom of the window
    struct QueueRow { QWidget* box = nullptr; ElideLabel *title = nullptr, *detail = nullptr; QProgressBar* bar = nullptr;
                      QLabel *mark = nullptr, *share = nullptr; QString markKey;
                      QToolButton *cancel = nullptr, *act = nullptr; QString actKey; };   // act: the one thing the row's state calls for
    QScrollArea* m_queueScroll = nullptr;
    QPushButton* m_clearBtn = nullptr;
    QList<fq::Job> m_demoJobs;                                      // tests and pictures: rows of every kind, with no work behind them
    QHash<int, qint64> m_endedAt;                                   // when a job was first seen finished
    bool m_tidyTold = false;
    int m_tidyAfter = 6000;                                         // a job that went well leaves the list by itself after this long; < 0: never
    struct Pace { qint64 done = 0, at = 0; double rate = 0; };      // how fast a job is going, smoothed over the readings
    QHash<int, Pace> m_pace;
    QElapsedTimer m_clock;
    mutable fq::Queue m_queue;
    QWidget *m_queuePanel = nullptr, *m_queueRows = nullptr;
    QLabel* m_queueHead = nullptr;
    QMap<int, QueueRow> m_rows;
    QTimer* m_queueTimer = nullptr;
    int m_queueSerial = 0;
    bool m_asking = false, m_unattended = false, m_sized = false;

    double scaleFactor() const {
        return std::clamp(m_theme.uiScale > 0 ? m_theme.uiScale : 100, 75, 200) / 100.0;
    }
    int px(int base) const { return std::max(1, int(std::llround(base * scaleFactor()))); }

    QIcon resolveIcon(const QString& themeIcon, const QString& /*kind*/, const QFileInfo* fi = nullptr) const {
        if (!themeIcon.isEmpty()) {
            QIcon ic = QIcon::fromTheme(themeIcon);
            if (!ic.isNull()) return shape::worn(ic, themeIcon, m_theme);
        }
        if (fi) {
            if (fi->isDir()) {
                QIcon f = QIcon::fromTheme("folder");
                if (!f.isNull()) return shape::worn(f, "folder", m_theme);
            } else {
                QMimeType mt = mimeOf(*fi);
                QIcon m = QIcon::fromTheme(mt.iconName(), QIcon::fromTheme(mt.genericIconName()));
                if (!m.isNull()) return m;
            }
            return m_iconProvider.icon(*fi);
        }
        return QIcon::fromTheme("text-x-generic");
    }

    void buildUi() {
        auto* central = new QWidget(this);
        auto* rootLay = new QVBoxLayout(central);
        rootLay->setContentsMargins(0, 0, 0, 0);
        rootLay->setSpacing(0);

        m_toolbar = new QWidget(central);
        m_toolbar->setObjectName("fmToolbar");
        auto* tb = new QHBoxLayout(m_toolbar);

        auto tool = [&](const QString& tip, bool checkable = false) {
            auto* b = new QToolButton(m_toolbar);
            b->setToolTip(tip);
            b->setCheckable(checkable);
            b->setFocusPolicy(Qt::NoFocus);
            return b;
        };
        m_backBtn = tool("Back (Alt+Left)");
        m_fwdBtn = tool("Forward (Alt+Right)");
        m_upBtn = tool("Parent folder (Alt+Up, Backspace)");
        m_homeBtn = tool("Home");
        m_homeBtn->setVisible(false);                               // Home is the first crumb and the first place
        m_undoBtn = tool("Undo (Ctrl+Z)");
        m_holdBtn = tool("Review mode: what you ask for waits in the queue until you run it", true);
        m_splitBtn = tool("Two panes side by side (F3); F6 goes to the other", true);
        m_infoBtn = tool("What is selected, with its picture (F11)", true);
        for (auto* b : {m_backBtn, m_fwdBtn, m_upBtn}) tb->addWidget(b);

        // the path: a row of crumbs, one a folder, each a click away; a click beside them (or Ctrl+L) turns it into text
        m_pathStack = new QStackedWidget(m_toolbar);
        m_pathStack->setObjectName("fmPath");
        m_crumbs = new QWidget(m_pathStack);
        m_crumbs->setObjectName("fmCrumbs");
        m_crumbs->setCursor(Qt::IBeamCursor);
        m_crumbs->setToolTip("Click here to type a path (Ctrl+L)");
        auto* cl = new QHBoxLayout(m_crumbs);
        cl->setContentsMargins(4, 0, 4, 0);
        cl->setSpacing(0);
        m_crumbs->installEventFilter(this);
        m_pathEdit = new QLineEdit(m_pathStack);
        m_pathEdit->setObjectName("fmPathEdit");
        m_pathEdit->setPlaceholderText("Path or HTTP(S) link for SIPHON");
        m_pathEdit->installEventFilter(this);
        m_pathStack->addWidget(m_crumbs);
        m_pathStack->addWidget(m_pathEdit);
        m_pathStack->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        tb->addWidget(m_pathStack, 1);

        m_filterEdit = new QLineEdit(m_toolbar);
        m_filterEdit->setPlaceholderText("Filter");
        m_filterEdit->setToolTip("Show only names with this in them (Ctrl+F)");
        m_filterEdit->setMaximumWidth(200);
        m_filterEdit->setClearButtonEnabled(true);
        m_filterEdit->setVisible(false);
        m_filterEdit->installEventFilter(this);
        tb->addWidget(m_filterEdit);

        m_filterBtn = tool("Filter (Ctrl+F)", true);
        m_newDirBtn = tool("New folder (Ctrl+Shift+N)");
        m_viewBtn = tool("Icons or list");
        m_hiddenBtn = tool("Show hidden files (Ctrl+H)", true);
        m_emptyTrashBtn = new QPushButton("Empty Trash", m_toolbar);
        m_emptyTrashBtn->setVisible(false);
        tb->addWidget(m_emptyTrashBtn);
        for (auto* b : {m_undoBtn, m_holdBtn, m_filterBtn, m_newDirBtn, m_splitBtn, m_infoBtn, m_viewBtn, m_hiddenBtn}) tb->addWidget(b);
        connect(m_infoBtn, &QToolButton::clicked, this, [this](bool on) { setInfo(on); });
        new QShortcut(QKeySequence("F11"), this, [this] { setInfo(m_info->isHidden()); });
        connect(m_splitBtn, &QToolButton::clicked, this, [this](bool on) { setSplit(on); });
        new QShortcut(QKeySequence("F3"), this, [this] { setSplit(!m_split); });
        connect(m_undoBtn, &QToolButton::clicked, this, [this] { undoLast(); });
        connect(m_holdBtn, &QToolButton::toggled, this, [this](bool on) { m_hold = on; m_prefs.insert("hold", on); savePrefs(); pollQueue(); });
        new QShortcut(QKeySequence("Ctrl+Z"), this, [this] { undoLast(); });
        connect(m_filterBtn, &QToolButton::toggled, this, [this](bool on) {
            m_filterEdit->setVisible(on);
            if (on) { m_filterEdit->setFocus(); m_filterEdit->selectAll(); } else m_filterEdit->clear();
        });

        m_splitter = new QSplitter(Qt::Horizontal, central);
        m_places = new DropView<QListWidget>(central);
        m_places->setObjectName("fmPlaces");
        m_placeDelegate = new PlaceDelegate(m_places);
        m_places->setMouseTracking(true);
        m_places->viewport()->installEventFilter(this);
        m_places->setItemDelegate(m_placeDelegate);
        m_places->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

        makeViews(0);
        m_tree = m_panes[0].tree;
        m_grid = m_panes[0].grid;
        m_stack = m_panes[0].stack;
        m_tabBar = m_panes[0].tabBar;
        m_tabs = m_panes[0].tabs;

        // dragging out, dropping in: on a folder's row into that folder, elsewhere into the folder shown; on a place in
        // the sidebar into that place, and on one of RAVEN's computers to that computer
        m_places->dropped = [this](const QStringList& files, const QString& on, bool move) { handleDrop(files, on, move); };
        m_places->pathAt = [this](const QPoint& pos) { return placeAt(pos); };
        m_places->dragMime = [this]() -> QMimeData* {
            auto* it = m_places->currentItem();
            if (!it || !isPlace(it->data(RolePath).toString())) return nullptr;
            auto* mime = new QMimeData();
            mime->setData("application/x-zoria-place", it->data(RolePath).toString().toUtf8());
            return mime;
        };
        m_places->ownDrop = [this](const QMimeData* mime, const QPoint& pos) {
            if (!mime->hasFormat("application/x-zoria-place")) return false;
            QString moved = QString::fromUtf8(mime->data("application/x-zoria-place")), at = placeAt(pos);
            if (at.startsWith("pin-before:")) placeBefore(moved, at.mid(11));
            else if (at == "-") placeBefore(moved, QString());
            else if (isPlace(at)) placeBefore(moved, at);            // let go on a row: before that row
            return true;
        };
        m_places->setAcceptDrops(true);
        m_places->setDragEnabled(true);
        m_places->setDragDropMode(QAbstractItemView::DragDrop);

        auto* side = new QWidget(m_splitter);
        side->setObjectName("fmSide");
        auto* sl = new QVBoxLayout(side);
        sl->setContentsMargins(0, 0, 0, 0);
        sl->setSpacing(0);
        m_sideTitle = new QLabel("INDEX", side);
        m_sideTitle->setObjectName("fmSideTitle");
        sl->addWidget(m_sideTitle);
        sl->addWidget(m_places, 1);
        auto* right = new QWidget(m_splitter);
        auto* rl = new QVBoxLayout(right);
        rl->setContentsMargins(0, 0, 0, 0);
        rl->setSpacing(0);
        rl->addWidget(m_toolbar);
        new QShortcut(QKeySequence("Ctrl+T"), this, [this] { openTab(m_currentPath); });
        new QShortcut(QKeySequence("Ctrl+W"), this, [this] { if (m_tabs.size() > 1) closeTab(m_tab); else close(); });
        new QShortcut(QKeySequence("Ctrl+Tab"), this, [this] { if (m_tabs.size() > 1) m_tabBar->setCurrentIndex((m_tab + 1) % int(m_tabs.size())); });
        new QShortcut(QKeySequence("Ctrl+Shift+Tab"), this, [this] { if (m_tabs.size() > 1) m_tabBar->setCurrentIndex((m_tab + int(m_tabs.size()) - 1) % int(m_tabs.size())); });
        m_paneRow = new QHBoxLayout();                              // one card, or two side by side
        m_paneRow->addWidget(m_panes[0].card, 1);
        m_info = new QWidget(right);
        m_info->setObjectName("fmInfo");
        auto* il = new QVBoxLayout(m_info);
        m_infoPic = new QLabel(m_info);
        m_infoPic->setAlignment(Qt::AlignCenter);
        m_infoName = new QLabel(m_info);
        m_infoName->setObjectName("fmInfoName");
        m_infoName->setWordWrap(true);
        m_infoName->setAlignment(Qt::AlignHCenter);
        m_infoText = new QLabel(m_info);
        m_infoText->setObjectName("fmInfoText");
        m_infoText->setWordWrap(true);
        m_infoText->setTextInteractionFlags(Qt::TextSelectableByMouse);
        m_infoWall = new QPushButton("Set as Wallpaper", m_info);  // under a picture only
        m_infoWall->setObjectName("fmInfoWall");
        m_infoWall->setMinimumHeight(px(30));
        m_infoWall->hide();
        connect(m_infoWall, &QPushButton::clicked, this, [this] { auto sel = selectedEntries(); if (sel.size() == 1) setAsWallpaper(sel.first().path); });
        il->addWidget(m_infoPic);
        il->addWidget(m_infoName);
        il->addWidget(m_infoText);
        il->addWidget(m_infoWall);
        il->addStretch(1);
        m_info->setVisible(false);
        m_paneRow->addWidget(m_info);                               // always the last in the row, after the panes
        rl->addLayout(m_paneRow, 1);
        m_splitter->addWidget(side);
        m_splitter->addWidget(right);
        m_splitter->setHandleWidth(px(8));
        m_splitter->setChildrenCollapsible(false);
        m_splitter->setStretchFactor(0, 0);
        m_splitter->setStretchFactor(1, 1);
        rootLay->addWidget(m_splitter, 1);

        m_queuePanel = new QWidget(central);
        m_queuePanel->setObjectName("fmQueue");
        auto* ql = new QVBoxLayout(m_queuePanel);
        auto* qh = new QHBoxLayout();
        m_queueHead = new QLabel("Queue", m_queuePanel);
        m_queueHead->setObjectName("fmQueueHead");
        auto* clearBtn = m_clearBtn = new QPushButton("Clear finished", m_queuePanel);
        m_queueHead->setMinimumWidth(px(80));
        ql->setContentsMargins(px(12), px(8), px(12), px(10));
        ql->setSpacing(px(6));
        m_runAllBtn = new QPushButton("Run all", m_queuePanel);
        qh->addWidget(m_queueHead, 1);
        qh->addWidget(m_runAllBtn);
        qh->addWidget(clearBtn);
        connect(m_runAllBtn, &QPushButton::clicked, this, [this] { m_queue.release(); pollQueue(); });
        ql->addLayout(qh);
        // the rows scroll: many jobs never take the window from the files
        m_queueScroll = new QScrollArea(m_queuePanel);
        m_queueScroll->setObjectName("fmQueueScroll");
        m_queueScroll->setFrameShape(QFrame::NoFrame);
        m_queueScroll->setWidgetResizable(true);
        m_queueScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        m_queueRows = new QWidget(m_queueScroll);
        m_queueRows->setObjectName("fmQueueRows");
        auto* rowsLay = new QVBoxLayout(m_queueRows);
        rowsLay->setContentsMargins(0, 0, 0, 0);
        rowsLay->setSpacing(px(4));
        rowsLay->addStretch(1);
        m_queueScroll->setWidget(m_queueRows);
        ql->addWidget(m_queueScroll);
        m_queuePanel->setVisible(false);
        rootLay->addWidget(m_queuePanel);
        connect(clearBtn, &QPushButton::clicked, this, [this] { m_queue.clearFinished(); pollQueue(); });
        m_queueTimer = new QTimer(this);
        m_queueTimer->setInterval(150);
        connect(m_queueTimer, &QTimer::timeout, this, [this] { pollQueue(); });
        m_queueTimer->start();
        // A drive plugged in, taken out, mounted or unmounted by anyone shows among the Devices within a second: twice a
        // second the kernel's mount table and the list of the drives it knows (/dev/disk/by-uuid; ZORIA_FILES_DEVDIR
        // in tests) are compared with what they were. Reading both touches no drive.
        auto* drivesTimer = new QTimer(this);
        drivesTimer->setInterval(500);
        connect(drivesTimer, &QTimer::timeout, this, [this] {
            QString now = drivesNow();
            if (now == m_drivesWere) return;
            if (m_asking || QApplication::activePopupWidget() || QApplication::mouseButtons() != Qt::NoButton) return;   // not under a menu or a drag
            m_drivesWere = now;
            m_unmountedAge.invalidate();
            fq::mountsChanged() = true;
            populatePlaces();
            // udev names a new drive before lsblk knows its filesystem: once more, a moment later
            QTimer::singleShot(1200, this, [this] { m_unmountedAge.invalidate(); populatePlaces(); });
        });
        m_drivesWere = drivesNow();
        drivesTimer->start();

        setCentralWidget(central);
        m_statusLabel = new QLabel(this);
        m_statusLabel->setContentsMargins(8, 0, 0, 0);
        statusBar()->addWidget(m_statusLabel, 1);
        m_freeLabel = new QLabel(this);
        m_freeLabel->setContentsMargins(0, 0, 8, 0);
        statusBar()->addPermanentWidget(m_freeLabel);
        statusBar()->setSizeGripEnabled(false);

        // Signals & keyboard shortcuts
        connect(m_backBtn, &QToolButton::clicked, this, [this] {
            if (m_historyIndex > 0) { m_historyIndex--; navigateTo(m_history[m_historyIndex], false); }
        });
        connect(m_fwdBtn, &QToolButton::clicked, this, [this] {
            if (m_historyIndex + 1 < m_history.size()) { m_historyIndex++; navigateTo(m_history[m_historyIndex], false); }
        });
        connect(m_upBtn, &QToolButton::clicked, this, &FileManagerWindow::goUp);
        connect(m_homeBtn, &QToolButton::clicked, this, [this] { navigateTo(QDir::homePath(), true); });
        connect(m_pathEdit, &QLineEdit::returnPressed, this, [this] {
            QString p = m_pathEdit->text().trimmed();
            if (isDownloadLink(p)) {
                openSiphon(p);
                m_pathEdit->setText(m_currentPath);
                m_pathStack->setCurrentIndex(0);
                return;
            }
            if (p.startsWith("~/")) p = QDir::homePath() + p.mid(1);
            if (isTrashUri(p) || isRecentUri(p) || QFileInfo(p).isDir() || (isRavenUri(p) && !ravenPeer(p).isEmpty())) navigateTo(p, true);
            m_pathStack->setCurrentIndex(0);
        });
        connect(m_filterEdit, &QLineEdit::textChanged, this, [this] { applyFilter(); });
        connect(m_filterEdit, &QLineEdit::returnPressed, this, [this] { startSearch(m_filterEdit->text()); });   // Enter: the folders below too
        m_filterEdit->setToolTip("Show only names with this in them; Enter looks in the folders below too (Ctrl+F)");
        connect(m_newDirBtn, &QToolButton::clicked, this, &FileManagerWindow::createFolder);
        auto* views = new QMenu(m_viewBtn);
        const QPair<QString, View> kinds[] = {{"List\tCtrl+1", ListView}, {"Icons\tCtrl+2", IconsView}, {"Compact\tCtrl+3", CompactView}, {"Tree\tCtrl+4", TreeView}};
        for (const auto& k : kinds) connect(views->addAction(k.first), &QAction::triggered, this, [this, v = k.second] { chooseView(v); });
        connect(views->addAction("Use This View Everywhere"), &QAction::triggered, this, [this] { useViewEverywhere(); });
        views->addSeparator();
        QMenu* sorts = views->addMenu("Sort By");
        const QPair<QString, QString> keys[] = {{"Name", "name"}, {"Size", "size"}, {"Date", "date"}, {"Type", "type"}};
        for (const auto& k : keys) connect(sorts->addAction(k.first), &QAction::triggered, this, [this, key = k.second] { sortBy(key, key == m_sortKey ? !m_sortDown : false); });
        sorts->addSeparator();
        connect(sorts->addAction("Folders First (on or off)"), &QAction::triggered, this, [this] { m_foldersFirst = !m_foldersFirst; sortBy(m_sortKey, m_sortDown); });
        QMenu* groupsMenu = views->addMenu("Group By");
        const QPair<QString, QString> hows[] = {{"Nothing", "none"}, {"Kind", "type"}, {"Date", "date"}, {"First Letter", "letter"}};
        for (const auto& h : hows) connect(groupsMenu->addAction(h.first), &QAction::triggered, this, [this, how = h.second] { groupBy(how); });
        views->addSeparator();
        connect(views->addAction("Bigger\tCtrl+Plus"), &QAction::triggered, this, [this] { zoom(1); });
        connect(views->addAction("Smaller\tCtrl+Minus"), &QAction::triggered, this, [this] { zoom(-1); });
        m_viewBtn->setMenu(views);
        m_viewBtn->setPopupMode(QToolButton::InstantPopup);
        m_viewBtn->setStyleSheet("QToolButton::menu-indicator { image: none; }");
        connect(m_hiddenBtn, &QToolButton::toggled, this, [this](bool on) { m_showHidden = on; paintGlyphs(); savePrefs(); refreshAll(); });
        new QShortcut(QKeySequence("Ctrl+1"), this, [this] { chooseView(ListView); });
        new QShortcut(QKeySequence("Ctrl+2"), this, [this] { chooseView(IconsView); });
        new QShortcut(QKeySequence("Ctrl+3"), this, [this] { chooseView(CompactView); });
        new QShortcut(QKeySequence("Ctrl+4"), this, [this] { chooseView(TreeView); });
        new QShortcut(QKeySequence("Ctrl+="), this, [this] { zoom(1); });
        new QShortcut(QKeySequence("Ctrl++"), this, [this] { zoom(1); });
        new QShortcut(QKeySequence("Ctrl+-"), this, [this] { zoom(-1); });
        new QShortcut(QKeySequence("Ctrl+0"), this, [this] { zoom(0); });
        new QShortcut(QKeySequence(QKeyCombination(Qt::ControlModifier | Qt::KeypadModifier, Qt::Key_Plus)), this, [this] { zoom(1); });    // the keypad's own
        new QShortcut(QKeySequence(QKeyCombination(Qt::ControlModifier | Qt::KeypadModifier, Qt::Key_Minus)), this, [this] { zoom(-1); });
        new QShortcut(QKeySequence(QKeyCombination(Qt::ControlModifier | Qt::KeypadModifier, Qt::Key_0)), this, [this] { zoom(0); });
        new QShortcut(QKeySequence("Ctrl+A"), this, [this] { selectWhere([](const QString&, bool) { return true; }); });
        new QShortcut(QKeySequence("Ctrl+Shift+A"), this, [this] { selectWhere([](const QString&, bool on) { return !on; }); });
        new QShortcut(QKeySequence("Ctrl+S"), this, [this] { selectByPattern(); });
        new QShortcut(QKeySequence("Ctrl+D"), this, [this] { duplicateSelected(); });
        new QShortcut(QKeySequence("Alt+Return"), this, [this] { auto p = selectedPaths(); showProperties(p.isEmpty() ? m_currentPath : p.first()); });

        // the path, typed: the folders it could become, as you type
        m_pathModel = new QStringListModel(this);
        auto* completer = new QCompleter(m_pathModel, this);
        completer->setCompletionMode(QCompleter::UnfilteredPopupCompletion);
        completer->setCaseSensitivity(Qt::CaseInsensitive);
        m_pathEdit->setCompleter(completer);
        connect(m_pathEdit, &QLineEdit::textEdited, this, [this](const QString& text) { suggestFor(text); });

        // the sidebar's own right click: a pinned folder can be let go
        new QShortcut(QKeySequence("Ctrl+Shift+D"), this, [this] { if (hasDrive()) browseShared(); });
        m_places->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(m_places, &QListWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
            auto* it = m_places->itemAt(pos);
            QString path = it ? it->data(RolePath).toString() : QString();
            if (path.isEmpty()) return;
            if (path.startsWith("mount://")) { mountDrive(path.mid(8)); return; }
            if (path.startsWith("wake://")) { wakeDrive(path.mid(7), path.mid(7)); return; }
            if (path == "shared://") { browseShared(); return; }
            if (path == "connect://") { askForServer(); return; }
            if (path.startsWith("server://")) {
                QMenu menu(this);
                QString uri = path.mid(9);
                connect(menu.addAction("Connect"), &QAction::triggered, this, [this, uri] { connectServer(uri); });
                connect(menu.addAction("Forget This Server"), &QAction::triggered, this, [this, uri] { rememberServer(uri, false); });
                menu.exec(m_places->viewport()->mapToGlobal(pos));
                return;
            }
            bool asleep = !fq::awake(path);
            QMenu menu(this);
            if (isRavenUri(path)) {
                auto peer = ravenPeer(path);
                connect(menu.addAction("Browse shared drive…"), &QAction::triggered, this, [this, peer] { browseShared(peer); });
            }
            connect(menu.addAction(asleep ? "Mount and Open" : "Open"), &QAction::triggered, this, [this, path] {
                if (QString mp = fq::asleepUnder(path); !mp.isEmpty()) wakeDrive(mp, path); else navigateTo(path, true);
            });
            if (isServerTop(path)) {
                connect(menu.addAction("Disconnect"), &QAction::triggered, this, [this, path] { disconnectServer(path); });
                connect(menu.addAction("Disconnect and Forget"), &QAction::triggered, this, [this, path] { rememberServer(serverOf(path).uri, false); disconnectServer(path); });
            }
            if (isDriveMount(path)) {                               // two different things, said apart
                connect(menu.addAction("Unmount"), &QAction::triggered, this, [this, path] { unmountDrive(path, false); });
                connect(menu.addAction("Safely Remove (Unmount and Power Off)"), &QAction::triggered, this, [this, path] { unmountDrive(path, true); });
            }
            if (!asleep && QFileInfo(path).isDir()) {
                connect(menu.addAction("Open in New Tab"), &QAction::triggered, this, [this, path] { openTab(path); });
                connect(menu.addAction("Open in New Window"), &QAction::triggered, this, [path] { QProcess::startDetached(QCoreApplication::applicationFilePath(), {path}); });
                connect(menu.addAction("Change Icon…"), &QAction::triggered, this, [this, path] { chooseFolderIcon(path); });
            }
            if (isPlace(path)) {
                QStringList list = placesList();
                int at = int(list.indexOf(path));
                if (at > 0) connect(menu.addAction("Move Up"), &QAction::triggered, this, [this, path, list, at] { placeBefore(path, list[at - 1]); });
                if (at + 1 < list.size()) connect(menu.addAction("Move Down"), &QAction::triggered, this, [this, path, list, at] { placeBefore(path, list.value(at + 2)); });
                connect(menu.addAction("Remove from Places"), &QAction::triggered, this, [this, path] { setPinned(path, false); });
            }
            menu.addSeparator();
            connect(menu.addAction("The Usual Places Again"), &QAction::triggered, this, [this] { m_prefs.remove("places"); m_prefs.remove("pins"); savePrefs(); populatePlaces(); });
            menu.exec(m_places->viewport()->mapToGlobal(pos));
        });
        connect(m_emptyTrashBtn, &QPushButton::clicked, this, &FileManagerWindow::emptyTrash);

        connect(m_places, &QListWidget::itemClicked, this, [this](QListWidgetItem* it) {
            QString to = it ? it->data(RolePath).toString() : QString();
            if (it && it->data(RoleEject).toBool() && PlaceDelegate::ejectSpot(m_places->visualItemRect(it)).contains(m_places->viewport()->mapFromGlobal(QCursor::pos()))) {
                if (onNetwork(to)) disconnectServer(to); else unmountDrive(to, false);   // the mark, not the row: unmount, do not go there
                return;
            }
            if (to == "shared://") { browseShared(); return; }
            if (to == "connect://") { askForServer(); return; }
            if (to.startsWith("server://")) { connectServer(to.mid(9)); return; }
            if (to.startsWith("driveoffer://")) { driveOffer(to.mid(13).section('/', 0, 0), to.mid(13).section('/', 1)); return; }
            if (to.startsWith("driveask://")) { driveAsking(to.mid(11)); return; }
            if (to.startsWith("mount://")) mountDrive(to.mid(8));
            else if (to.startsWith("wake://")) wakeDrive(to.mid(7), to.mid(7));
            else if (QString mp = fq::asleepUnder(to); !mp.isEmpty()) wakeDrive(mp, to);     // a place on a drive that is not mounted
            else if (!to.isEmpty()) navigateTo(to, true);
        });

        new QShortcut(QKeySequence("Alt+Left"), this, [this] { m_backBtn->click(); });
        new QShortcut(QKeySequence("Alt+Right"), this, [this] { m_fwdBtn->click(); });
        new QShortcut(QKeySequence("Alt+Up"), this, [this] { goUp(); });
        new QShortcut(QKeySequence("Ctrl+L"), this, [this] { typePath(); });
        new QShortcut(QKeySequence("Ctrl+F"), this, [this] { if (m_filterBtn->isChecked()) { m_filterEdit->setFocus(); m_filterEdit->selectAll(); } else m_filterBtn->setChecked(true); });
        new QShortcut(QKeySequence("Ctrl+H"), this, [this] { m_hiddenBtn->toggle(); });
        new QShortcut(QKeySequence("Ctrl+Shift+N"), this, [this] { createFolder(); });
        new QShortcut(QKeySequence("Ctrl+C"), this, [this] { copySelected(false); });
        new QShortcut(QKeySequence("Ctrl+X"), this, [this] { copySelected(true); });
        new QShortcut(QKeySequence("Ctrl+V"), this, [this] { pasteClipboard(); });
        new QShortcut(QKeySequence("Ctrl+Shift+V"), this, [this] { openSiphon(clipboardLink()); });
        new QShortcut(QKeySequence("Ctrl+R"), this, [this] { refresh(); });
        new QShortcut(QKeySequence("F5"), this, [this] { refresh(); });
    }

    void populatePlaces() {
        m_places->clear();
        auto heading = [&](const QString& label) {
            auto* it = new QListWidgetItem(label, m_places);
            it->setFlags(Qt::NoItemFlags);
            QFont f = it->font();
            f.setPointSizeF(f.pointSizeF() * 0.86);
            it->setFont(f);
            it->setSizeHint(QSize(px(160), px(26)));
        };
        auto addPlace = [&](const QString& label, const QString& path, const QString& icon, const QString& pxIcon) {
            bool asleep = !fq::awake(path);                         // on a drive that is not mounted: shown, never looked at
            if (!asleep && !isTrashUri(path) && !isRecentUri(path) && path != "/" && !QFileInfo::exists(path)) return;
            auto* it = new QListWidgetItem(resolveIcon(icon, pxIcon), label, m_places);
            it->setData(RolePath, path);
            it->setSizeHint(QSize(px(160), px(30)));
            if (asleep) { it->setForeground(QColor(m_theme.fgDim)); it->setToolTip(path + ": its drive is not mounted; click to mount it"); }
        };
        heading("Places");
        for (const QString& path : placesList()) {                  // in your order
            Known k = known(path);
            if (!k.label.isEmpty()) addPlace(k.label, path, k.icon, k.pixel);
            else if (!fq::awake(path)) addPlace(QFileInfo(path).fileName(), path, "folder", "folder");
            else if (QFileInfo(path).isDir()) {                     // a folder of your own, with its folder's icon
                auto* it = new QListWidgetItem(iconFor(QFileInfo(path), true), QFileInfo(path).fileName(), m_places);
                it->setData(RolePath, path);
                it->setToolTip(path);
                it->setSizeHint(QSize(px(160), px(30)));
            }
        }

        // Drives: the system's own, then what is plugged in or mounted by hand. Not the system's inner mounts: one line a
        // device (a filesystem mounted in several places, such as subvolumes, shows once), nothing under the system's
        // own directories, nothing that is not a block device.
        heading("Devices");
        QString home = QDir::homePath();
        addPlace("System", "/", "drive-harddisk", "disk");
        auto usage = [this](const QString& mountPoint) {            // the row just added: how full its drive is
            QStorageInfo vol(mountPoint);
            auto* it = m_places->item(m_places->count() - 1);
            if (!it || it->data(RolePath).toString() != mountPoint || !vol.isValid() || vol.bytesTotal() <= 0) return;
            it->setData(RoleUsage, 1.0 - double(vol.bytesAvailable()) / double(vol.bytesTotal()));
            it->setToolTip(QString("%1 free of %2").arg(formatSize(vol.bytesAvailable()), formatSize(vol.bytesTotal())));
            it->setSizeHint(QSize(px(160), px(34)));
        };
        usage("/");
        // What is mounted comes from the kernel's table, what is not from lsblk: no path is tried to find out. A drive
        // the system mounts by itself and that is not mounted now is one dim row: "wake://" when it is plugged in (a
        // click has the system mount it), "absent://" when it is not.
        auto usersPlace = [&](const QString& mp) {
            return mp.startsWith("/run/media/") || mp.startsWith("/media/") || mp.startsWith("/mnt/") || mp == "/mnt" || mp.startsWith(home + "/");
        };
        const QList<fq::Mount> table = fq::mountTable();
        QSet<QString> seen;
        for (const fq::Mount& m : table) if (m.point == "/") seen.insert(m.source);
        for (const fq::Mount& m : table) {
            if (m.type == "autofs" || !m.source.startsWith("/dev/") || seen.contains(m.source) || !usersPlace(m.point)) continue;
            seen.insert(m.source);
            QStorageInfo vol(m.point);                              // mounted: asking how full it is wakes nothing
            QString label = vol.rootPath() != m.point || vol.displayName().isEmpty() || vol.displayName() == m.point ? QFileInfo(m.point).fileName() : vol.displayName();
            addPlace(label, m.point, "drive-removable-media", "disk");
            usage(m.point);
            if (auto* row = m_places->item(m_places->count() - 1); row && row->data(RolePath).toString() == m.point && isDriveMount(m.point)) {
                row->setData(RoleEject, true);
                row->setToolTip(row->toolTip() + (row->toolTip().isEmpty() ? "" : "\n") + "The mark at the right unmounts it");
            }
        }
        QList<QJsonObject> loose = unmounted();
        QSet<QString> mountedNow;
        for (const fq::Mount& m : table) mountedNow.insert(m.source);
        for (int i = int(loose.size()) - 1; i >= 0; --i) if (mountedNow.contains(loose[i].value("path").toString())) loose.removeAt(i);   // lsblk's answer may be a moment old
        for (const fq::Mount& m : table) {
            if (m.type != "autofs" || !usersPlace(m.point)) continue;
            // Is its drive plugged in? The system's own names for the drives it knows say so at once (/dev/disk/by-uuid
            // and the like, kept by udev): no program is asked and no drive is touched. A drive that is not there has
            // no row at all.
            QString spec = fq::fstabSpec(m.point), device;
            bool here = true;
            if (!spec.isEmpty()) {
                QString told = qEnvironmentVariable("ZORIA_FILES_DEVDIR"), kind = spec.section('=', 0, 0), name = spec.section('=', 1);
                QString link = !spec.contains('=') ? spec
                             : (!told.isEmpty() ? told : QString("/dev/disk/by-") + (kind == "UUID" ? "uuid" : kind == "LABEL" ? "label" : kind == "PARTUUID" ? "partuuid" : "partlabel")) + "/" + name;
                QFileInfo fi(link);
                here = fi.isSymLink() || fi.exists();
                device = fi.isSymLink() ? QDir::cleanPath(QDir(fi.absolutePath()).absoluteFilePath(QFile::symLinkTarget(link))) : link;
            }
            if (!here) continue;
            for (int i = int(loose.size()) - 1; i >= 0; --i) if (loose[i].value("path").toString() == device) loose.removeAt(i);
            auto* it = new QListWidgetItem(resolveIcon("drive-removable-media", "disk"), QFileInfo(m.point).fileName(), m_places);
            it->setData(RolePath, "wake://" + m.point);
            it->setToolTip(m.point + ": not mounted; click to mount");
            it->setForeground(QColor(m_theme.fgDim));
            it->setSizeHint(QSize(px(160), px(30)));
        }
        for (const QJsonObject& d : std::as_const(loose)) {         // there, but not mounted: a click mounts it
            QString label = d.value("label").toString().isEmpty() ? d.value("size").toString() + " drive" : d.value("label").toString();
            auto* it = new QListWidgetItem(resolveIcon("drive-removable-media", "disk"), label, m_places);
            it->setData(RolePath, "mount://" + d.value("path").toString());
            it->setToolTip(d.value("path").toString() + ", " + d.value("size").toString() + ", " + d.value("fstype").toString() + ": not mounted; click to mount");
            it->setForeground(QColor(m_theme.fgDim));
            it->setSizeHint(QSize(px(160), px(30)));
        }

        // Network: the servers that are connected (folders like any other once they are), the ones you connected to
        // before, and the way to a new one
        heading("Network");
        if (hasDrive()) {                    // ZORIA's shared drive: there only where ZORIA's zoriafs is
            auto shared = new QListWidgetItem(resolveIcon("folder-remote", "disk"), "Shared drive…", m_places);
            shared->setData(RolePath, "shared://");
            shared->setToolTip("Browse a read-only ZORIA drive · Ctrl+Shift+D");
            shared->setSizeHint(QSize(px(160), px(30)));
        }
        if (networkAble()) {
            QStringList shownUris;
            for (const Server& sv : mountedServers()) {
                auto* it = new QListWidgetItem(resolveIcon("folder-remote", "disk"), sv.label, m_places);
                it->setData(RolePath, sv.dir);
                it->setData(RoleEject, true);
                it->setToolTip(sv.uri + "\nThe mark at the right disconnects");
                it->setSizeHint(QSize(px(160), px(30)));
                shownUris.append(serverKey(sv.uri));
            }
            for (const QJsonValue& v : m_prefs.value("servers").toArray()) {
                QString uri = v.toString();
                if (uri.isEmpty() || shownUris.contains(serverKey(uri))) continue;
                auto* it = new QListWidgetItem(resolveIcon("folder-remote", "disk"), serverLabel(QUrl(uri)), m_places);
                it->setData(RolePath, "server://" + uri);
                it->setToolTip(uri + ": not connected; click to connect");
                it->setForeground(QColor(m_theme.fgDim));
                it->setSizeHint(QSize(px(160), px(30)));
            }
            auto* add = new QListWidgetItem(resolveIcon("list-add", "disk"), "Add a Server…", m_places);
            add->setData(RolePath, "connect://");
            add->setForeground(QColor(m_theme.fgDim));
            add->setSizeHint(QSize(px(160), px(30)));
        }

        // RAVEN: where what you receive lands, and every computer it sees on the network, each a place to drop files on
        if (m_raven.value("on").toBool()) {
            heading("RAVEN");
            QString inbox = m_raven.value("dir").toString();
            if (!inbox.isEmpty()) { QDir().mkpath(inbox); addPlace("Received", inbox, "folder-download", "disk"); }
            const QJsonArray peers = m_raven.value("peers").toArray();
            for (const QJsonValue& v : peers) {
                QJsonObject peer = v.toObject();
                auto* it = new QListWidgetItem(resolveIcon("computer", "monitor"), peer.value("name").toString(), m_places);
                it->setData(RolePath, "raven://" + peer.value("id").toString());
                it->setToolTip("Drop files here to send them to " + peer.value("name").toString());
                it->setSizeHint(QSize(px(160), px(30)));
            }
            if (peers.isEmpty()) {
                auto* none = new QListWidgetItem("No one on the network", m_places);
                none->setFlags(Qt::NoItemFlags);
                none->setSizeHint(QSize(px(160), px(26)));
            }
        }
        // RAVEN's drive: the folders kept the same on your computers, how each stands, and what others offer
        if (m_drive.value("running").toBool()) {
            heading("Drive");
            for (const QJsonValue& v : m_drive.value("folders").toArray()) {
                QJsonObject f = v.toObject();
                auto* it = new QListWidgetItem(resolveIcon("folder-sync", "folder"), f.value("label").toString() + driveMark(f), m_places);
                it->setData(RolePath, f.value("path").toString());
                it->setToolTip(f.value("path").toString() + "\n" + driveSays(f));
                it->setSizeHint(QSize(px(160), px(30)));
                if (!driveFine(f)) it->setForeground(QColor(m_theme.amber));
            }
            for (const QJsonValue& v : m_drive.value("offers").toArray()) {
                QJsonObject o = v.toObject();
                auto* it = new QListWidgetItem(resolveIcon("folder-new", "folder"), o.value("label").toString() + ", from " + driveName(o.value("device").toString()), m_places);
                it->setData(RolePath, "driveoffer://" + o.value("folder").toString() + "/" + o.value("device").toString());
                it->setToolTip("Offered to you: click to take it or say no");
                it->setForeground(QColor(m_theme.accent));
                it->setSizeHint(QSize(px(160), px(30)));
            }
            for (const QJsonValue& v : m_drive.value("asking").toArray()) {
                QJsonObject a = v.toObject();
                auto* it = new QListWidgetItem(resolveIcon("dialog-question", "monitor"), a.value("name").toString() + " asks to join", m_places);
                it->setData(RolePath, "driveask://" + a.value("id").toString());
                it->setToolTip("A computer or phone you have not paired asks to join the drive: click to answer");
                it->setForeground(QColor(m_theme.accent));
                it->setSizeHint(QSize(px(160), px(30)));
            }
            if (m_drive.value("folders").toArray().isEmpty() && m_drive.value("offers").toArray().isEmpty()) {
                auto* none = new QListWidgetItem("Nothing on the drive yet", m_places);
                none->setFlags(Qt::NoItemFlags);
                none->setToolTip("Right-click a folder: Share on the Drive…");
                none->setSizeHint(QSize(px(160), px(26)));
            }
        }
        for (int i = 0; i < m_places->count(); ++i)
            m_places->item(i)->setSelected(!m_currentPath.isEmpty() && m_places->item(i)->data(RolePath).toString() == m_currentPath);
    }

    // ------------------------------------------------------------------------------------------ RAVEN's drive
    // Folders kept the same on your own computers and phone (scripts/raven-sync.sh: Syncthing of RAVEN's own, on your
    // network only). INDEX shows them among the places, takes or refuses what others offer, and shares a folder.
    QJsonObject m_drive;
    bool m_driveAsking = false;
    QTimer* m_driveTimer = nullptr;
    QString driveName(const QString& id) const {
        for (const QJsonValue& v : m_drive.value("devices").toArray())
            if (v.toObject().value("id").toString() == id) return v.toObject().value("name").toString();
        for (const QJsonValue& v : m_drive.value("asking").toArray())
            if (v.toObject().value("id").toString() == id) return v.toObject().value("name").toString();
        return id.left(7);
    }
    bool driveConnected(const QString& id) const {
        for (const QJsonValue& v : m_drive.value("devices").toArray())
            if (v.toObject().value("id").toString() == id) return v.toObject().value("connected").toBool();
        return false;
    }
    bool driveFine(const QJsonObject& f) const { return f.value("error").toString().isEmpty() && f.value("conflicts").toInt() == 0; }
    // after the name in the sidebar: how far, or what is wrong, in a word
    QString driveMark(const QJsonObject& f) const {
        if (!f.value("error").toString().isEmpty()) return "  · !";
        if (int c = f.value("conflicts").toInt()) return QString("  · ⚠ %1").arg(c);       // the tooltip says what
        QString state = f.value("state").toString();
        if (state == "syncing" || state == "sync-preparing") return QString("  · %1 %").arg(f.value("done").toInt());
        return QString();
    }
    // the whole of it, for the tooltip and the status line
    QString driveSays(const QJsonObject& f) const {
        if (!f.value("error").toString().isEmpty()) return "Cannot sync: " + f.value("error").toString();
        QStringList with, away;
        for (const QJsonValue& d : f.value("devices").toArray()) (driveConnected(d.toString()) ? with : away).append(driveName(d.toString()));
        QString state = f.value("state").toString();
        QString line = state == "syncing" || state == "sync-preparing" ? QString("Syncing, %1 % there").arg(f.value("done").toInt())
                     : state == "scanning" ? QString("Looking for changes")
                     : with.isEmpty() && !away.isEmpty() ? QString("Waiting for the others") : QString("Up to date");
        if (!with.isEmpty()) line += " with " + with.join(", ");
        if (!away.isEmpty()) line += "; away: " + away.join(", ");
        if (with.isEmpty() && away.isEmpty()) line = "On this computer only: share it with another one";
        if (int c = f.value("conflicts").toInt())
            line += QString("\n%1 file%2 changed on two computers at once: both kept, the other as “….sync-conflict-…”").arg(c).arg(c == 1 ? "" : "s");
        return line;
    }
    QJsonObject driveFolderAt(const QString& path) const {
        QString canonical = QFileInfo(path).canonicalFilePath();
        for (const QJsonValue& v : m_drive.value("folders").toArray())
            if (QFileInfo(v.toObject().value("path").toString()).canonicalFilePath() == canonical && !canonical.isEmpty()) return v.toObject();
        return QJsonObject();
    }
    void driveAsk() {
        if (m_driveAsking || !hasScript("raven-sync.sh")) return;
        m_driveAsking = true;
        m_tools++;
        auto* p = new QProcess(this);
        auto finish = [this, p](bool ok) {
            if (!m_driveAsking) return;
            m_driveAsking = false;
            m_tools--;
            QJsonObject next = ok ? QJsonDocument::fromJson(p->readAllStandardOutput().trimmed()).object() : QJsonObject();
            if (next != m_drive) { m_drive = next; populatePlaces(); }
            p->deleteLater();
        };
        connect(p, &QProcess::finished, this, [finish](int code, QProcess::ExitStatus) { finish(code == 0); });
        connect(p, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) finish(false); });
        p->start("sh", {m_root + "/scripts/raven-sync.sh", "state"});
    }
    void driveRun(const QStringList& args) { runTool("raven-sync.sh", args, false, [this] { driveAsk(); }); }
    // a folder offered by another computer: taken (into ~/RAVEN, or a folder you choose), refused, or left for later
    void driveOffer(const QString& folder, const QString& device) {
        QJsonObject offer;
        for (const QJsonValue& v : m_drive.value("offers").toArray())
            if (v.toObject().value("folder").toString() == folder && v.toObject().value("device").toString() == device) offer = v.toObject();
        if (offer.isEmpty()) return;
        QString label = offer.value("label").toString(), who = driveName(device);
        int answer = choose("confirm", "RAVEN's Drive", who + " offers you the folder “" + label + "”.",
                            "Taken, it is kept the same on both computers from now on: what changes on one changes on the other. "
                            "It goes into ~/RAVEN/" + label + " unless you choose another empty folder.",
                            {"Later", "Say No", "Choose a Folder…", "Take It"}, 0);
        if (answer == 1) driveRun({"refuse", folder, device});
        else if (answer == 3) driveRun({"accept", folder, device});
        else if (answer == 2) {
            QString where = m_unattended ? qEnvironmentVariable("ZORIA_FILES_DRIVE_INTO")
                                         : QFileDialog::getExistingDirectory(this, "Where “" + label + "” goes (an empty folder)", QDir::homePath());
            if (!where.isEmpty()) driveRun({"accept", folder, device, where});
        }
    }
    // a computer or phone not paired asks to join: only if you know it (its id is shown to compare with its screen)
    void driveAsking(const QString& id) {
        QString name = driveName(id);
        int answer = choose("confirm", "RAVEN's Drive", name + " asks to join your drive.",
                            "Its id begins " + id.left(15) + ". Pair it only if that is what your computer or phone shows: "
                            "a paired device can be offered your folders.", {"Not Now", "Pair"}, 0);
        if (answer == 1) driveRun({"pair", id, name});
    }
    // share a folder on the drive with the computers you tick; a folder already on it gains more of them
    void driveShare(const QString& path) {
        QJsonObject on = driveFolderAt(path);
        QStringList already;
        for (const QJsonValue& d : on.value("devices").toArray()) already.append(d.toString());
        QList<QPair<QString, QString>> devices;
        for (const QJsonValue& v : m_drive.value("devices").toArray())
            if (!already.contains(v.toObject().value("id").toString())) devices.append({v.toObject().value("id").toString(), v.toObject().value("name").toString()});
        if (devices.isEmpty()) {
            m_statusLabel->setText(already.isEmpty() ? "No computer is paired with the drive yet (RAVEN's panel)" : "It is shared with every paired computer already");
            return;
        }
        QStringList picked;
        if (m_unattended) {
            const QStringList want = qEnvironmentVariable("ZORIA_FILES_DRIVE_WITH").split(',', Qt::SkipEmptyParts);
            for (const auto& d : devices) if (want.contains(d.second)) picked.append(d.first);
        } else {
            QDialog dlg(this);
            QList<QCheckBox*> boxes = buildShare(dlg, QFileInfo(path).fileName(), devices);
            if (dlg.exec() != QDialog::Accepted) return;
            for (int i = 0; i < boxes.size(); ++i) if (boxes[i]->isChecked()) picked.append(devices[i].first);
        }
        if (picked.isEmpty()) return;
        driveRun(on.isEmpty() ? QStringList{"share", path} + picked : QStringList{"with", on.value("id").toString()} + picked);
    }
    QList<QCheckBox*> buildShare(QDialog& dlg, const QString& name, const QList<QPair<QString, QString>>& devices) const {
        dlg.setWindowTitle("Share on the Drive");
        auto* lay = new QVBoxLayout(&dlg);
        lay->setContentsMargins(px(18), px(16), px(18), px(14));
        lay->setSpacing(px(8));
        auto* head = new QLabel("Keep “" + name + "” the same on:", &dlg);
        head->setObjectName("fmDialogText");
        head->setWordWrap(true);
        lay->addWidget(head);
        QList<QCheckBox*> boxes;
        for (const auto& d : devices) {
            auto* box = new QCheckBox(d.second, &dlg);
            box->setChecked(devices.size() == 1);
            box->setToolTip(d.first);
            lay->addWidget(box);
            boxes.append(box);
        }
        auto* more = new QLabel("Each one is asked first; on yours it stays where it is. Over your own network only.", &dlg);
        more->setObjectName("fmDialogDetail");
        more->setWordWrap(true);
        lay->addWidget(more);
        lay->addStretch(1);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dlg);
        auto* share = buttons->addButton("Share", QDialogButtonBox::AcceptRole);
        for (QAbstractButton* b : buttons->buttons()) b->setMinimumHeight(px(32));
        share->setDefault(true);
        QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        lay->addWidget(buttons);
        holdSize(dlg, "share");
        return boxes;
    }
    void driveStop(const QString& path) {
        QJsonObject on = driveFolderAt(path);
        if (on.isEmpty()) return;
        if (choose("confirm", "RAVEN's Drive", "Stop keeping “" + on.value("label").toString() + "” on the drive?",
                   "Its files stay here as they are; the other computers keep their copies but stop hearing of changes.",
                   {"Cancel", "Stop"}, 0) != 1) return;
        driveRun({"unshare", on.value("id").toString()});
    }

    // ------------------------------------------------------------------------------------------ RAVEN
    void browseShared(const QJsonObject& peer = {}) {
        auto dialog = new SharedDrive(this, m_root + "/bin/zoriafs", peer);
        dialog->reveal = [this](const QString& file) { navigateTo(QFileInfo(file).absolutePath(), true, file); };
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->show();
    }
    QJsonObject ravenPeer(const QString& uri) const {
        for (const QJsonValue& v : m_raven.value("peers").toArray())
            if ("raven://" + v.toObject().value("id").toString() == uri) return v.toObject();
        return QJsonObject();
    }
    // ask RAVEN what it sees; the sidebar and an open RAVEN view follow
    void ravenAsk() {
        if (m_ravenAsking || !hasScript("raven-drive.sh")) return;
        m_ravenAsking = true;
        m_tools++;
        auto* p = new QProcess(this);
        auto finish = [this, p](bool ok) {
            if (!m_ravenAsking) return;
            m_ravenAsking = false;
            m_tools--;
            QJsonObject next = ok ? QJsonDocument::fromJson(p->readAllStandardOutput().trimmed()).object() : QJsonObject();
            bool places = next.value("on") != m_raven.value("on") || next.value("peers") != m_raven.value("peers") || next.value("dir") != m_raven.value("dir");
            bool rows = next.value("transfers") != m_raven.value("transfers");
            m_raven = next;
            if (places) populatePlaces();
            if (isRavenUri(m_currentPath) && (rows || places)) refresh();
            p->deleteLater();
        };
        connect(p, &QProcess::finished, this, [finish](int code, QProcess::ExitStatus) { finish(code == 0); });
        connect(p, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) finish(false); });
        p->start("sh", {m_root + "/scripts/raven-drive.sh", "state"});
    }
    void ravenSend(const QString& uri, const QStringList& files) {
        QStringList plain;                                          // files and whole folders (RAVEN keeps a folder's own folders)
        for (const QString& f : files)
            if (QFileInfo(f).isFile() || (QFileInfo(f).isDir() && !QFileInfo(f).isSymLink())) plain.append(f);
        QString who = ravenPeer(uri).value("name").toString();
        if (plain.isEmpty()) { m_statusLabel->setText("Nothing RAVEN can send"); return; }
        m_statusLabel->setText(QString("Sending %1 to %2…").arg(plain.size() == 1 ? QFileInfo(plain.first()).fileName() : QString("%1 things").arg(plain.size()), who));
        runTool("raven-drive.sh", QStringList{"send", uri.mid(8)} + plain, false, [this] { ravenAsk(); });
    }

    // files dropped on a path ("" the view itself, "-" nothing): a job for the queue, or a sending
    void handleDrop(const QStringList& files, const QString& on, bool move) {
        QString target = on.isEmpty() ? m_currentPath : on;
        if (target == "-" || target.startsWith("pin-before:")) {    // let go beside or between the places: a folder becomes one, there
            QString before = target == "-" ? QString() : target.mid(11);
            for (const QString& f : files) if (QFileInfo(f).isDir()) placeBefore(QFileInfo(f).canonicalFilePath(), before);
            return;
        }
        if (files.isEmpty() || isRecentUri(target) || target == "shared://") return;
        if (isRavenUri(target)) { ravenSend(target, files); return; }
        if (isTrashUri(target)) { enqueue(fq::Kind::Trash, files); return; }
        if (!QFileInfo(target).isDir()) return;
        QStringList coming;                                         // dropped where it already is: nothing to do
        QString there = QFileInfo(target).canonicalFilePath();
        for (const QString& f : files)
            if (QFileInfo(QFileInfo(f).absolutePath()).canonicalFilePath() != there && QFileInfo(f).canonicalFilePath() != there) coming.append(f);
        enqueue(move ? fq::Kind::Move : fq::Kind::Copy, coming, target);
    }

    void applyTheme(const apptheme::Theme& t) {
        QString activeIcons = detectSystemIconTheme(m_root, t);
        if (!activeIcons.isEmpty()) QIcon::setThemeName(activeIcons);

        resize(std::max(width(), px(980)), std::max(height(), px(640)));
        m_places->setMinimumWidth(px(150));
        m_places->setMaximumWidth(px(320));
        if (!m_sized) { m_splitter->setSizes({px(190), px(790)}); m_sized = true; }
        m_places->setIconSize(QSize(px(20), px(20)));
        forEachPane([this] { sizeViews(); });
        if (auto* tb = qobject_cast<QHBoxLayout*>(m_toolbar->layout())) {
            tb->setContentsMargins(0, px(8), px(8), px(8));
            tb->setSpacing(px(4));
        }

        // The look. Areas are told apart by a step of tone, not by lines: the window and its sidebar are one tone, the
        // files lie on a rounded card a step away from it. Rows in the sidebar are pills; what is selected gets one soft
        // tint, never a block of the accent. The toolbar is icons only, the path a row of crumbs in a rounded field.
        int rad = std::clamp(t.radius, 6, px(14));
        QString shellTone = apptheme::mix(t.bg, t.fg, 0.045), card = t.bg;
        QString hover = apptheme::mix(shellTone, t.fg, 0.07), rowHover = apptheme::mix(card, t.fg, 0.05);
        QString sel = apptheme::mix(shellTone, t.accent, 0.26), rowSel = apptheme::mix(card, t.accent, 0.22);
        QString field = apptheme::mix(shellTone, t.fg, 0.06), hair = apptheme::mix(card, t.fg, 0.09);
        QString fontFam = t.font.isEmpty() ? QString("Inter") : t.font.split(',').first().trimmed();
        int fn = std::max(10, t.fontNormal);
        m_fontNormal = fn;
        int fs = std::max(9, t.fontSmall);
        paintGlyphs();
        rebuildCrumbs();
        int gap = px(8);
        m_paneRow->setContentsMargins(0, 0, gap, gap);
        m_paneRow->setSpacing(gap);
        for (Pane& pane : m_panes) if (pane.card) pane.card->layout()->setContentsMargins(px(6), px(4), px(6), px(6));
        m_pathStack->setFixedHeight(px(32));
        for (auto* b : {m_backBtn, m_fwdBtn, m_upBtn, m_undoBtn, m_holdBtn, m_filterBtn, m_newDirBtn, m_splitBtn, m_infoBtn, m_viewBtn, m_hiddenBtn}) b->setFixedSize(px(32), px(32));
        m_info->setFixedWidth(px(230));
        m_info->layout()->setContentsMargins(px(12), px(14), px(12), px(12));
        m_placeDelegate->track = QColor(apptheme::mix(shellTone, t.fg, 0.14));
        m_placeDelegate->fill = QColor(apptheme::mix(shellTone, t.accent, 0.75));
        m_placeDelegate->warn = QColor(t.critical);
        m_placeDelegate->ink = QColor(t.fgDim);
        m_placeDelegate->inkOver = QColor(t.fg);
        m_placeDelegate->picked = shape::of(t) == shape::Kind::Round ? QColor() : QColor(t.onAccent);

        QString qss = QString(R"(
            QMainWindow, QWidget { background-color: %1; color: %2; font-family: "%3", "Inter", "Noto Sans", sans-serif; font-size: %4px; }
            #fmToolbar, #fmSide, #fmCrumbs, QSplitter::handle { background-color: %1; }
            #fmSideTitle { background: transparent; font-size: %5px; font-weight: 700; letter-spacing: 2px; padding: %6px %7px %8px %7px; }
            QToolButton { background-color: transparent; color: %2; border: none; border-radius: %9px; padding: 0; }
            QToolButton:hover { background-color: %10; }
            QToolButton:pressed, QToolButton:checked { background-color: %11; }
            QToolButton:disabled { color: %12; }
            QPushButton { background-color: %13; color: %2; border: none; border-radius: %9px; padding: %14px %7px; }
            QPushButton:hover { background-color: %10; }
            #fmPath { background-color: %13; border-radius: %9px; }
            #fmCrumbs { background-color: %13; border-radius: %9px; }
            #fmCrumb, #fmCrumbLast { background: transparent; padding: %14px %8px; border-radius: %15px; color: %12; }
            #fmCrumbLast { color: %2; font-weight: 600; }
            #fmCrumb:hover { background-color: %10; color: %2; }
            #fmCrumbSep { background: transparent; color: %12; padding: 0 1px; }
            QLineEdit { background-color: %13; color: %2; border: 1px solid transparent; border-radius: %9px; padding: %14px %8px;
                        selection-background-color: %16; selection-color: %17; }
            QLineEdit:focus { border-color: %16; }
            #fmPlaces { background-color: %1; border: none; outline: none; padding: 0 %8px %8px %8px; }
            #fmPlaces::item { border-radius: %18px; padding: 2px 8px; color: %2; }
            #fmPlaces::item:hover { background-color: %10; }
            #fmPlaces::item:selected { background-color: %11; color: %2; }
            #fmPlaces::item:disabled { color: %12; background: transparent; }
            #fmCard { background-color: %19; border-radius: %20px; border: 1px solid transparent; }
            #fmCard[active="true"] { border-color: %11; }
            #fmPaneWhere { color: %12; font-size: %24px; padding: 2px %8px %14px %8px; }
            QPushButton:default { border: 1px solid %16; }
            QCheckBox::indicator { width: %7px; height: %7px; border: 1px solid %12; border-radius: 3px; background: %13; }
            QCheckBox::indicator:checked { background: %16; border-color: %16; }
            #fmDetails { background-color: %13; border: none; border-radius: %9px; padding: %14px; }
            #fmDetails::item { padding: 3px 2px; }
            QListView::indicator { width: %7px; height: %7px; border: 1px solid %12; border-radius: 3px; background: %1; margin-right: 4px; }
            QListView::indicator:checked { background: %16; border-color: %16; }
            #fmDialogText { font-weight: 600; background: transparent; }
            #fmDialogDetail { color: %12; background: transparent; }
            QDialog QLabel, QDialog QCheckBox { background: transparent; }
            #fmEmpty { background: transparent; color: %12; font-size: %5px; }
            #fmPaneWhere[active="true"] { color: %2; }
            #fmCard QWidget { background-color: %19; }
            #fmTree, #fmGrid { background-color: %19; color: %2; border: none; outline: none; }
            #fmTree::item { padding: %14px 4px; border: none; }
            #fmTree::item:first { border-top-left-radius: %9px; border-bottom-left-radius: %9px; }
            #fmTree::item:last { border-top-right-radius: %9px; border-bottom-right-radius: %9px; }
            #fmGrid::item { border-radius: %20px; padding: %14px 2px; }
            #fmTree::item:hover, #fmGrid::item:hover { background-color: %21; }
            #fmTree::item:selected, #fmGrid::item:selected { background-color: %22; color: %2; }
            QHeaderView { background-color: %19; }
            QHeaderView::section { background-color: %19; color: %12; border: none; border-bottom: 1px solid %23; padding: %14px 8px; font-size: %24px; }
            QHeaderView::section:hover { background-color: %21; color: %2; }
            QHeaderView::section:pressed { background-color: %22; color: %2; }
            QMenu { background-color: %1; color: %2; border: 1px solid %23; border-radius: %9px; padding: 4px; }
            QMenu::item { padding: 5px 24px 5px 12px; border-radius: %15px; }
            QMenu::item:selected { background-color: %11; color: %2; }
            QMenu::item:disabled { color: %12; }
            QMenu::separator { height: 1px; background: %23; margin: 4px 8px; }
            QScrollBar:vertical { background: transparent; width: %25px; margin: 0; }
            QScrollBar::handle:vertical { background: %23; border-radius: %26px; min-height: 24px; margin: 2px; }
            QScrollBar::handle:vertical:hover { background: %12; }
            QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { background: transparent; height: 0; width: 0; }
            QScrollBar:horizontal { background: transparent; height: %25px; margin: 0; }
            QScrollBar::handle:horizontal { background: %23; border-radius: %26px; min-width: 24px; margin: 2px; }
            QTabBar, #fmCard QTabBar { background-color: %19; }
            QTabBar::tab { background-color: transparent; color: %12; padding: %14px %7px; margin: 0 2px %14px 0; border-radius: %15px; }
            QTabBar::tab:hover { background-color: %21; color: %2; }
            QTabBar::tab:selected { background-color: %22; color: %2; }
            #fmInfo { background-color: %19; border-radius: %20px; }
            #fmInfo QLabel { background: transparent; }
            #fmInfoName { font-weight: 600; }
            #fmInfoText { color: %12; font-size: %24px; }
            #fmQueue { background-color: %1; }
            #fmQueue QLabel { background: transparent; }
            #fmQueueHead, #fmQueueDetail, #fmQueueShare { color: %12; font-size: %24px; }
            #fmQueueScroll, #fmQueueRows { background: transparent; }
            #fmQueueRow { background-color: %19; border-radius: %15px; }
            #fmQueueRow QToolButton { border-radius: %15px; }
            #fmQueueRow QProgressBar { max-height: %26px; }
            QProgressBar { background-color: %13; border: none; border-radius: %26px; max-height: %27px; }
            QProgressBar::chunk { background-color: %16; border-radius: %26px; }
            QStatusBar { background-color: %1; color: %12; border: none; font-size: %24px; }
            QStatusBar::item { border: none; }
            QStatusBar QLabel { color: %12; background: transparent; }
            QToolTip { background-color: %19; color: %2; border: 1px solid %23; padding: 3px 6px; }
        )").arg(shellTone, t.fg, fontFam).arg(fn).arg(fn + 1).arg(px(12)).arg(px(14)).arg(px(8)).arg(std::min(rad, px(10)))
           .arg(hover, sel, t.fgDim, field).arg(px(4)).arg(std::min(rad, px(8))).arg(t.accent, t.onAccent).arg(px(15))
           .arg(card).arg(rad).arg(rowHover, rowSel, hair).arg(fs).arg(px(10)).arg(px(3)).arg(px(6));
        setStyleSheet(qss + shape::sheet(t, shellTone, [this](int n) { return px(n); }));
        populatePlaces();
        forEachPane([this] { sizeViews(); });                       // the views' own text size rides on the new one
    }

    void navigateTo(const QString& target, bool recordHistory, const QString& selectItem = QString()) {
        // A folder on a drive that is not mounted is not gone to: going would make the system mount the drive, which
        // only a click on the drive itself may ask for.
        if (isPlainFolder(target) && !fq::awake(target)) {
            if (m_currentPath.isEmpty()) navigateTo(QDir::homePath(), recordHistory);
            m_statusLabel->setText(fq::asleepUnder(target) + " is not mounted: click it among the Devices to mount it");
            return;
        }
        QString norm = isTrashUri(target) ? QString("trash:///") : isRecentUri(target) ? QString("recent:///") : isRavenUri(target) || isSearchUri(target) ? target
                                                                                                                 : QDir(target).canonicalPath();
        if (norm.isEmpty()) norm = target;
        if (isPlainFolder(norm) && !QFileInfo(norm).isDir()) {      // not there (any more): the nearest folder above that is
            norm = QDir::cleanPath(norm.startsWith('/') ? norm : QDir::homePath());
            while (!QFileInfo(norm).isDir() && norm != "/") norm = QFileInfo(norm).absolutePath();
            norm = QDir(norm).canonicalPath();
        }
        m_currentPath = norm;
        if (recordHistory) {
            while (m_history.size() > m_historyIndex + 1) m_history.removeLast();
            if (m_history.isEmpty() || m_history.last() != m_currentPath) {
                m_history.append(m_currentPath);
                m_historyIndex = m_history.size() - 1;
            }
        }
        m_panes[m_active].path = m_currentPath;
        followFoldersView();
        chrome();
        keepTab();
        refresh(selectItem);
        watchShown();
    }

    // ------------------------------------------------------------------------------------------ panes
    // a pane's list and grid on their card, everything they report wired to the window with their pane made active first
    void makeViews(int which) {
        Pane& pane = m_panes[which];
        pane.card = new QWidget(this);
        pane.card->setObjectName("fmCard");
        auto* lay = new QVBoxLayout(pane.card);
        lay->setSpacing(0);
        pane.where = new QLabel(pane.card);
        pane.where->setObjectName("fmPaneWhere");
        pane.where->setVisible(false);
        lay->addWidget(pane.where);
        pane.tabBar = new QTabBar(pane.card);                       // the pane's own tabs; the bar shows with more than one
        pane.tabBar->setObjectName("fmTabs");
        pane.tabBar->setTabsClosable(true);
        pane.tabBar->setMovable(true);
        pane.tabBar->setExpanding(false);
        pane.tabBar->setDrawBase(false);
        pane.tabBar->setFocusPolicy(Qt::NoFocus);
        pane.tabBar->setVisible(false);
        lay->addWidget(pane.tabBar);
        pane.tabs = {Tab()};
        m_switching = true;
        pane.tabBar->addTab(QString());
        m_switching = false;
        connect(pane.tabBar, &QTabBar::currentChanged, this, [this, which](int i) { if (m_switching) return; activate(which); switchTab(i); });
        connect(pane.tabBar, &QTabBar::tabCloseRequested, this, [this, which](int i) { activate(which); closeTab(i); });
        connect(pane.tabBar, &QTabBar::tabMoved, this, [this, which](int from, int to) { activate(which); m_tabs.move(from, to); m_tab = m_tabBar->currentIndex(); });
        pane.stack = new QStackedWidget(pane.card);
        lay->addWidget(pane.stack, 1);

        auto* tree = pane.tree = new DropView<QTreeWidget>(pane.stack);
        tree->setObjectName("fmTree");
        tree->setColumnCount(4);
        tree->setHeaderLabels({"Name", "Size", "Modified", "Type"});
        tree->setRootIsDecorated(false);
        tree->setUniformRowHeights(true);
        tree->setAlternatingRowColors(false);
        tree->setIndentation(0);
        tree->setAllColumnsShowFocus(true);
        tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
        tree->setContextMenuPolicy(Qt::CustomContextMenu);
        tree->setSortingEnabled(false);                             // the order is made here, so the other views have it too
        tree->header()->setSectionsClickable(true);
        tree->header()->setSortIndicatorShown(false);               // the heading's own arrow says it (see refresh)
        tree->header()->setHighlightSections(false);
        connect(tree->header(), &QHeaderView::sectionClicked, this, [this, which](int column) {
            activate(which);
            if (!isPlainFolder(m_currentPath) && !isTrashUri(m_currentPath)) return;
            QString key = QStringList{"name", "size", "date", "type"}.value(column, "name");
            sortBy(key, key == m_sortKey ? !m_sortDown : false);
        });
        tree->header()->setStretchLastSection(false);
        tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        for (int c = 1; c < 4; ++c) tree->header()->setSectionResizeMode(c, QHeaderView::ResizeToContents);
        tree->installEventFilter(this);

        auto* grid = pane.grid = new DropView<QListWidget>(pane.stack);
        grid->setObjectName("fmGrid");
        grid->setViewMode(QListView::IconMode);
        grid->setResizeMode(QListView::Adjust);
        grid->setMovement(QListView::Static);
        grid->dragFromStaticItems = true;
        grid->setWordWrap(true);
        grid->setUniformItemSizes(false);                           // every name gets the width of its cell, not of the first name
        grid->setSelectionMode(QAbstractItemView::ExtendedSelection);
        grid->setContextMenuPolicy(Qt::CustomContextMenu);
        grid->setTextElideMode(Qt::ElideMiddle);
        grid->installEventFilter(this);
        auto* space = pane.space = new SpaceView(pane.stack);       // the Tree view; made before the first page shows: the filter knows all three
        pane.stack->addWidget(tree);
        pane.stack->addWidget(grid);
        space->setObjectName("fmSpace");
        space->setContextMenuPolicy(Qt::CustomContextMenu);
        space->sizeWords = [](qint64 n) { return formatSize(n); };
        space->pictured = [](const QString& p) { return thumbs::kindOf(QFileInfo(p)) != thumbs::Kind::None; };
        space->iconOf = [this](const QString& p, bool dir) { return iconFor(QFileInfo(p), dir); };
        space->wantPictures = [this] { askThumbsSoon(); };
        space->asleep = [](const QString& p) { return !fq::awake(p); };
        space->selectionChanged = [this, which] { if (which == m_active) updateStatus(); };
        space->activated = [this, which](const QString&) { activate(which); activateSelected(); };
        space->installEventFilter(this);
        space->viewport()->installEventFilter(this);
        connect(space, &QWidget::customContextMenuRequested, this, [this, which, space](const QPoint& pos) {
            activate(which);
            const QString on = space->entryAt(pos);
            if (on.isEmpty()) space->select({}); else if (!space->selected().contains(on)) space->select({on});
            openContextMenu(space->viewport()->mapToGlobal(pos));
        });
        pane.stack->addWidget(space);
        pane.empty = new QLabel(pane.stack);                        // over the views, letting clicks and drops through
        pane.empty->setObjectName("fmEmpty");
        pane.empty->setAlignment(Qt::AlignCenter);
        pane.empty->setAttribute(Qt::WA_TransparentForMouseEvents);
        pane.empty->setVisible(false);
        for (QScrollBar* bar : {tree->verticalScrollBar(), grid->verticalScrollBar(), grid->horizontalScrollBar(), space->verticalScrollBar(), space->horizontalScrollBar()}) {
            connect(bar, &QScrollBar::valueChanged, this, [this] { if (thumbsByNeed()) askThumbsSoon(); });     // scrolled: the ones now on screen
            connect(bar, &QScrollBar::rangeChanged, this, [this] { if (thumbsByNeed()) askThumbsSoon(); });     // resized, zoomed, another view
        }
        pane.stack->installEventFilter(this);
        tree->viewport()->installEventFilter(this);
        grid->viewport()->installEventFilter(this);

        // dragging out, dropping in: on a folder's row into that folder, elsewhere into the folder the pane shows
        auto take = [this, which](const QStringList& files, const QString& on, bool move) { activate(which); handleDrop(files, on, move); };
        // Search and Recent contain real local paths too; they must drag out just like an ordinary folder.
        auto own = [this, which] { activate(which); return isTrashUri(m_currentPath) || isRavenUri(m_currentPath) ? QStringList() : selectedPaths(); };
        tree->dropped = take; grid->dropped = take;
        tree->dragging = own; grid->dragging = own;
        // in the tree a drop beside every folder is a slip of the hand, not a move to the folder it grows from
        space->dropped = [this, take](const QStringList& files, const QString& on, bool move) {
            if (on.isEmpty()) m_statusLabel->setText("Let go on a folder to put it there"); else take(files, on, move);
        };
        space->dragging = own;
        space->pathAt = [space](const QPoint& pos) { return space->folderAt(pos); };
        tree->pathAt = [tree](const QPoint& pos) { auto* it = tree->itemAt(pos); return it && it->data(0, RoleIsDir).toBool() ? it->data(0, RolePath).toString() : QString(); };
        grid->pathAt = [grid](const QPoint& pos) { auto* it = grid->itemAt(pos); return it && it->data(RoleIsDir).toBool() ? it->data(RolePath).toString() : QString(); };
        auto oneDrive = [this, which](const QStringList& files, const QString& on) {
            QString target = !on.isEmpty() ? on : which == m_active ? m_currentPath : m_panes[which].path;
            struct stat t;
            if (!isPlainFolder(target) || stat(QFile::encodeName(target).constData(), &t) != 0) return false;
            for (const QString& f : files) {
                struct stat st;
                if (lstat(QFile::encodeName(f).constData(), &st) != 0 || st.st_dev != t.st_dev) return false;
            }
            return !files.isEmpty();
        };
        tree->sameDrive = oneDrive; grid->sameDrive = oneDrive; space->sameDrive = oneDrive;
        for (QAbstractItemView* v : {static_cast<QAbstractItemView*>(tree), static_cast<QAbstractItemView*>(grid)}) {
            v->setDragEnabled(true);
            v->setAcceptDrops(true);
            v->setDropIndicatorShown(false);
            v->setDragDropMode(QAbstractItemView::DragDrop);
        }
        connect(tree, &QTreeWidget::itemSelectionChanged, this, [this, which] { if (which == m_active) updateStatus(); });
        connect(grid, &QListWidget::itemSelectionChanged, this, [this, which] { if (which == m_active) updateStatus(); });
        connect(tree, &QTreeWidget::itemActivated, this, [this, which](QTreeWidgetItem*) { activate(which); activateSelected(); });
        connect(grid, &QListWidget::itemActivated, this, [this, which](QListWidgetItem*) { activate(which); activateSelected(); });
        connect(tree, &QTreeWidget::customContextMenuRequested, this, [this, which, tree](const QPoint& pos) {
            activate(which);
            auto* item = tree->itemAt(pos);
            if (!item) tree->clearSelection();                       // a click on the empty part is about the folder
            else if (!item->isSelected()) { tree->clearSelection(); item->setSelected(true); }
            openContextMenu(tree->viewport()->mapToGlobal(pos));
        });
        connect(grid, &QListWidget::customContextMenuRequested, this, [this, which, grid](const QPoint& pos) {
            activate(which);
            auto* item = grid->itemAt(pos);
            if (!item) grid->clearSelection();
            else if (!item->isSelected()) { grid->clearSelection(); item->setSelected(true); }
            openContextMenu(grid->viewport()->mapToGlobal(pos));
        });
    }
    // make a pane the one the window works on, without touching what is on screen around it
    void swapTo(int which) {
        if (which == m_active || !m_panes[which].tree) return;
        Pane& old = m_panes[m_active];
        old.path = m_currentPath; old.history = m_history; old.index = m_historyIndex;
        old.tabs = m_tabs; old.tab = m_tab; old.view = int(m_view);
        m_active = which;
        Pane& now = m_panes[which];
        m_tree = now.tree; m_grid = now.grid; m_stack = now.stack;
        m_currentPath = now.path; m_history = now.history; m_historyIndex = now.index;
        m_tabs = now.tabs; m_tab = now.tab; m_tabBar = now.tabBar;
        m_view = View(now.view); m_gridMode = m_view == IconsView || m_view == CompactView;
    }
    // the same, and the toolbar, the crumbs, the title and the sidebar follow
    void activate(int which) {
        if (which == m_active || !m_panes[which].tree) return;
        swapTo(which);
        chrome();
        paintGlyphs();                                              // the view button shows this pane's view
        updateStatus();
    }
    void withPane(int which, const std::function<void()>& work) {
        int was = m_active;
        if (!m_panes[which].tree) return;
        swapTo(which);
        work();
        swapTo(was);
    }
    // on every pane that shows, the active one last, so what it leaves in the status line is the active pane's
    void forEachPane(const std::function<void()>& work) {
        int other = 1 - m_active;
        if (m_panes[other].tree && (other == 0 || m_split)) withPane(other, work);
        work();
    }
    void refreshAll() { forEachPane([this] { refreshKeeping(); }); }
    // read the folder again and leave the view as it was: the same rows selected, the same place scrolled to
    void refreshKeeping() {
        QStringList selected = selectedPaths();
        QString current = currentItemPath();
        int listAt = m_tree->verticalScrollBar()->value(), gridAt = m_grid->verticalScrollBar()->value(), gridAcross = m_grid->horizontalScrollBar()->value();
        refresh(current);
        if (inSpace()) m_panes[m_active].space->select(selected);
        if (selected.size() > 1 || (selected.size() == 1 && selected.first() != current)) {
            QSet<QString> want(selected.begin(), selected.end());
            for (int i = 0; i < m_tree->topLevelItemCount(); ++i) m_tree->topLevelItem(i)->setSelected(want.contains(m_tree->topLevelItem(i)->data(0, RolePath).toString()));
            for (int i = 0; i < m_grid->count(); ++i) m_grid->item(i)->setSelected(want.contains(m_grid->item(i)->data(RolePath).toString()));
        } else if (selected.isEmpty()) { m_tree->clearSelection(); m_grid->clearSelection(); }
        m_tree->verticalScrollBar()->setValue(listAt);
        m_grid->verticalScrollBar()->setValue(gridAt);
        m_grid->horizontalScrollBar()->setValue(gridAcross);
        updateStatus();
    }
    // The folders on screen are watched: when another program adds, removes or renames something in one, the list
    // follows by itself, a moment later (many changes at once are one reading).
    QFileSystemWatcher* m_watcher = nullptr;
    QTimer* m_changed = nullptr;
    void watchShown() {
        if (!m_watcher) {
            m_watcher = new QFileSystemWatcher(this);
            m_changed = new QTimer(this);
            m_changed->setSingleShot(true);
            m_changed->setInterval(350);
            connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_changed->start(); });
            connect(m_changed, &QTimer::timeout, this, [this] { if (!m_asking) refreshAll(); else m_changed->start(); });
        }
        QStringList want;
        for (int i = 0; i < 2; ++i) {
            if (!m_panes[i].tree || (i == 1 && !m_split)) continue;
            QString path = i == m_active ? m_currentPath : m_panes[i].path;
            if (isTrashUri(path)) { for (const fq::TrashPlace& t : fq::allTrashes()) want.append(t.files); }
            else if (isPlainFolder(path) && fq::awake(path) && QFileInfo(path).isDir()) want.append(path);
        }
        QStringList have = m_watcher->directories();
        for (const QString& d : have) if (!want.contains(d)) m_watcher->removePath(d);
        for (const QString& d : want) if (!have.contains(d)) m_watcher->addPath(d);
    }
    // everything around the files that says where the window is
    void chrome() {
        m_pathEdit->setText(m_currentPath);
        rebuildCrumbs();
        m_emptyTrashBtn->setVisible(isTrashUri(m_currentPath));
        m_newDirBtn->setEnabled(isPlainFolder(m_currentPath));
        setWindowTitle((isRavenUri(m_currentPath) ? "RAVEN: " + ravenPeer(m_currentPath).value("name").toString() : isSearchUri(m_currentPath) ? "Search: " + m_searchText :
                        isRecentUri(m_currentPath) ? QString("Recent") :
                        isTrashUri(m_currentPath) ? QString("Trash") : QFileInfo(m_currentPath).fileName().isEmpty() ? QString("/") : QFileInfo(m_currentPath).fileName()) +
                       (m_chooseKind.isEmpty() ? QString(" — INDEX") : " — " + m_chooseTitle));
        m_backBtn->setEnabled(m_historyIndex > 0);
        m_fwdBtn->setEnabled(m_historyIndex + 1 < m_history.size());
        m_upBtn->setEnabled(!isTrashUri(m_currentPath) && m_currentPath != "/");
        for (int i = 0; i < m_places->count(); ++i) {
            auto* pit = m_places->item(i);
            pit->setSelected(pit->data(RolePath).toString() == m_currentPath);
        }
        for (int i = 0; i < 2; ++i) {                               // with two panes each says where it is; the active one stands out
            Pane& pane = m_panes[i];
            if (!pane.card) continue;
            QString path = i == m_active ? m_currentPath : pane.path;
            pane.where->setVisible(m_split);
            pane.where->setText(isTrashUri(path) ? QString("Trash") : isRecentUri(path) ? QString("Recent") : isSearchUri(path) ? QString("Search") : isRavenUri(path) ? QString("RAVEN")
                                : path.startsWith(QDir::homePath()) ? "~" + path.mid(QDir::homePath().size()) : path);
            QString mark = m_split && i == m_active ? "true" : "false";
            if (pane.card->property("active").toString() != mark) {
                pane.card->setProperty("active", mark);
                pane.where->setProperty("active", mark);
                for (QWidget* w : {pane.card, static_cast<QWidget*>(pane.where)}) { w->style()->unpolish(w); w->style()->polish(w); }
            }
        }
    }
    // a second pane beside the first, opened on the same folder; again takes it away (F3)
    void setSplit(bool on) {
        if (on == m_split) return;
        if (on) {
            if (!m_panes[1].tree) { makeViews(1); m_paneRow->insertWidget(1, m_panes[1].card, 1); applyTheme(m_theme); m_panes[1 - m_active].view = int(m_view); }
            m_split = true;
            m_panes[1].card->setVisible(true);
            QString here = m_active == 0 ? m_currentPath : m_panes[0].path;
            withPane(1, [this, here] {
                if (m_currentPath.isEmpty()) { m_history.clear(); m_historyIndex = -1; navigateTo(here, true); }
                else refresh();
                applyView();
            });
        } else {
            if (m_active == 1) activate(0);
            m_split = false;
            m_panes[1].card->setVisible(false);
        }
        watchShown();
        m_splitBtn->setChecked(m_split);
        m_prefs.insert("split", m_split);
        savePrefs();
        forEachPane([this] { applyView(); });
        chrome();
        updateStatus();
    }
    QString otherPath() const { return m_split ? (m_active == 0 ? m_panes[1].path : m_panes[0].path) : QString(); }

    // ------------------------------------------------------------------------------------------ what is remembered
    static QString prefsPath() {
        QString c = qEnvironmentVariable("XDG_CONFIG_HOME");
        return (c.isEmpty() ? QDir::homePath() + "/.config" : c) + "/" INDEX_CONFIG;
    }
    void loadPrefs() {
        QFile f(prefsPath());
        if (f.open(QIODevice::ReadOnly)) m_prefs = QJsonDocument::fromJson(f.readAll()).object();
        QString v = m_prefs.value("view").toString();
        m_view = m_usualView = viewNamed(v);
        m_showHidden = m_prefs.value("hidden").toBool();
        m_zoom = std::clamp(m_prefs.value("zoom").toInt(), ZoomMin, ZoomMax);
        m_hold = m_prefs.value("hold").toBool();
        QString grouping = m_prefs.value("group").toString();
        m_group = QStringList{"type", "date", "letter"}.contains(grouping) ? grouping : QString("none");
        QString key = m_prefs.value("sort").toString();
        m_sortKey = QStringList{"name", "size", "date", "type"}.contains(key) ? key : QString("name");
        m_sortDown = m_prefs.value("sortDown").toBool();
        m_foldersFirst = m_prefs.value("foldersFirst").toBool(true);
    }
    void sortBy(const QString& key, bool down) {
        m_sortKey = key;
        m_sortDown = down;
        m_prefs.insert("sort", key);
        m_prefs.insert("sortDown", down);
        m_prefs.insert("foldersFirst", m_foldersFirst);
        savePrefs();
        refreshAll();
    }
    // Groups in the list: by kind, by when it was changed, or by first letter; inside a group the order above holds.
    QString m_group = "none";
    QString groupOf(const QFileInfo& fi) const {
        if (m_group == "type") return fi.isDir() && !fi.isSymLink() ? QString("Folders") : mimeOf(fi).comment();
        if (m_group == "letter") {
            QChar c = fi.fileName().isEmpty() ? QChar('#') : fi.fileName().at(0).toUpper();
            return c.isLetter() ? QString(c) : c.isDigit() ? QString("0–9") : QString("#");
        }
        if (m_group == "date") {
            QDate day = fi.lastModified().date(), today = QDate::currentDate();
            if (day == today) return "Today";
            if (day == today.addDays(-1)) return "Yesterday";
            if (day > today.addDays(-7)) return "The last seven days";
            if (day.year() == today.year() && day.month() == today.month()) return "Earlier this month";
            if (day.year() == today.year()) return day.toString("MMMM");
            return QString::number(day.year());
        }
        return QString();
    }
    void groupEntries(QFileInfoList& list) const {
        if (m_group == "none") return;
        if (m_group == "date") {                                    // the newest group first
            std::stable_sort(list.begin(), list.end(), [](const QFileInfo& a, const QFileInfo& b) {
                QDate x = a.lastModified().date(), y = b.lastModified().date(), t = QDate::currentDate();
                auto rank = [&](const QDate& d) { return d == t ? 0 : d == t.addDays(-1) ? 1 : d > t.addDays(-7) ? 2 : d.year() == t.year() && d.month() == t.month() ? 3
                                                         : 4 + (t.year() - d.year()) * 12 + (d.year() == t.year() ? t.month() - d.month() : 12); };
                return rank(x) < rank(y);
            });
            return;
        }
        QHash<QString, QString> key;
        for (const QFileInfo& fi : list) key.insert(fi.absoluteFilePath(), groupOf(fi));
        std::stable_sort(list.begin(), list.end(), [&](const QFileInfo& a, const QFileInfo& b) {
            QString x = key.value(a.absoluteFilePath()), y = key.value(b.absoluteFilePath());
            if (m_group == "type" && (x == "Folders") != (y == "Folders")) return x == "Folders";
            return QString::localeAwareCompare(x, y) < 0;
        });
    }
    void groupBy(const QString& how) {
        m_group = how;
        m_prefs.insert("group", how);
        savePrefs();
        refreshAll();
    }

    void sortEntries(QFileInfoList& list) const {
        QHash<QString, QString> kinds;
        if (m_sortKey == "type") for (const QFileInfo& fi : list) kinds.insert(fi.absoluteFilePath(), fi.isDir() ? QString() : mimeOf(fi).comment());
        auto byName = [](const QFileInfo& a, const QFileInfo& b) { return QString::localeAwareCompare(a.fileName().toLower(), b.fileName().toLower()); };
        std::stable_sort(list.begin(), list.end(), [&](const QFileInfo& a, const QFileInfo& b) {
            bool ad = a.isDir() && !a.isSymLink(), bd = b.isDir() && !b.isSymLink();
            if (m_foldersFirst && ad != bd) return ad;
            int c = 0;
            if (m_sortKey == "size" && !ad && !bd) c = a.size() < b.size() ? -1 : a.size() > b.size() ? 1 : 0;
            else if (m_sortKey == "date") c = a.lastModified() < b.lastModified() ? -1 : a.lastModified() > b.lastModified() ? 1 : 0;
            else if (m_sortKey == "type") c = QString::localeAwareCompare(kinds.value(a.absoluteFilePath()), kinds.value(b.absoluteFilePath()));
            if (c == 0) return byName(a, b) < 0;                    // the same: by name, always upwards
            return m_sortDown ? c > 0 : c < 0;
        });
        if (m_sortKey == "name" && m_sortDown) {                     // names downwards, folders still first when asked
            std::stable_sort(list.begin(), list.end(), [&](const QFileInfo& a, const QFileInfo& b) {
                bool ad = a.isDir() && !a.isSymLink(), bd = b.isDir() && !b.isSymLink();
                if (m_foldersFirst && ad != bd) return ad;
                return byName(a, b) > 0;
            });
        }
    }
    void savePrefs() {
        m_prefs.insert("view", viewName(m_usualView));
        m_prefs.insert("hidden", m_showHidden);
        m_prefs.insert("zoom", m_zoom);
        QDir().mkpath(QFileInfo(prefsPath()).absolutePath());
        QSaveFile f(prefsPath());
        if (!f.open(QIODevice::WriteOnly)) return;
        f.write(QJsonDocument(m_prefs).toJson());
        f.commit();
    }
    // The Places of the sidebar: one list in your order. The usual ones to begin with (and any pins of before); from then
    // on whatever you add, take out or move.
    struct Known { QString label, icon, pixel; };
    Known known(const QString& path) const {
        QString home = QDir::homePath();
        if (path == home) return {"Home", "user-home", "folder"};
        if (isRecentUri(path)) return {"Recent", "document-open-recent", "document"};
        if (isTrashUri(path)) return {"Trash", "user-trash", "trash"};
        if (path == home + "/Desktop") return {"Desktop", "user-desktop", "monitor"};
        if (path == home + "/Documents") return {"Documents", "folder-documents", "document"};
        if (path == home + "/Downloads") return {"Downloads", "folder-download", "disk"};
        if (path == home + "/Music") return {"Music", "folder-music", "note"};
        if (path == home + "/Pictures") return {"Pictures", "folder-pictures", "palette"};
        if (path == home + "/Videos") return {"Videos", "folder-videos", "video"};
        return {};
    }
    QStringList usualPlaces() const {
        QString home = QDir::homePath();
        return {home, "recent:///", home + "/Desktop", home + "/Documents", home + "/Downloads", home + "/Music", home + "/Pictures", home + "/Videos", "trash:///"};
    }
    QStringList placesList() const {
        QStringList out;
        if (m_prefs.contains("places")) { for (const QJsonValue& v : m_prefs.value("places").toArray()) out.append(v.toString()); return out; }
        out = usualPlaces();
        for (const QJsonValue& v : m_prefs.value("pins").toArray()) if (!out.contains(v.toString())) out.append(v.toString());
        return out;
    }
    QStringList pins() const {                                      // the ones that are yours, not the usual ones
        QStringList out, usual = usualPlaces();
        for (const QString& p : placesList()) if (!usual.contains(p)) out.append(p);
        return out;
    }
    void keepPlaces(const QStringList& list) {
        m_prefs.insert("places", QJsonArray::fromStringList(list));
        m_prefs.insert("pins", QJsonArray::fromStringList(pins()));
        savePrefs();
        populatePlaces();
    }
    // put a place before another one ("" or one that is not there: at the end); a new path is added that way too
    void placeBefore(const QString& path, const QString& before) {
        QStringList list = placesList();
        list.removeAll(path);
        int at = before.isEmpty() || before == path ? -1 : list.indexOf(before);
        if (at < 0) list.append(path); else list.insert(at, path);
        keepPlaces(list);
    }
    void setPinned(const QString& path, bool on) {
        QStringList list = placesList();
        if (on) { if (!list.contains(path)) list.append(path); }
        else list.removeAll(path);
        keepPlaces(list);
    }
    bool isPlace(const QString& path) const { return placesList().contains(path); }
    // where in the sidebar a point is: on a row's middle (the row's path), between rows of Places ("pin-before:PATH"),
    // or beside everything ("-")
    QString placeAt(const QPoint& pos) const {
        auto* it = m_places->itemAt(pos);
        if (!it) return "-";
        QString path = it->data(RolePath).toString();
        QStringList list = placesList();
        if (!list.contains(path)) return path.isEmpty() ? QString("-") : path;      // a heading, a drive, a computer
        QRect r = m_places->visualItemRect(it);
        if (pos.y() < r.top() + r.height() / 4) return "pin-before:" + path;
        if (pos.y() > r.bottom() - r.height() / 4) return "pin-before:" + list.value(list.indexOf(path) + 1);
        return path;
    }
    // a question with a text answer; with no one at the window (tests) the answer comes from ZORIA_FILES_ANSWER
    // The window it asks in is wide enough for a long name from the start (the stock one opened too small and had to
    // be pulled wider). nameOnly: the suggestion is a file's name, so only the part before its ending is selected, and
    // typing replaces the name while the ending stays.
    QString askText(const QString& title, const QString& label, const QString& suggestion, bool* ok, bool nameOnly = false, const char* kind = "question") {
        if (m_unattended) { *ok = qEnvironmentVariableIsSet("ZORIA_FILES_ANSWER"); return qEnvironmentVariable("ZORIA_FILES_ANSWER"); }
        QDialog dlg(this);
        QLineEdit* edit = buildAsk(dlg, title, label, suggestion, nameOnly, kind);
        *ok = dlg.exec() == QDialog::Accepted;
        return edit->text();
    }
    // the question's window, made ready to show: the text, the field, OK and Cancel, its size held
    QLineEdit* buildAsk(QDialog& dlg, const QString& title, const QString& label, const QString& suggestion, bool nameOnly, const char* kind = "question") const {
        dlg.setWindowTitle(title);
        auto* lay = new QVBoxLayout(&dlg);
        lay->setContentsMargins(px(16), px(14), px(16), px(12));
        lay->setSpacing(px(8));
        auto* text = new QLabel(label, &dlg);
        text->setWordWrap(true);
        auto* edit = new QLineEdit(suggestion, &dlg);
        edit->setMinimumWidth(std::max(askWidth(suggestion), px(460)));
        edit->setMinimumHeight(px(34));
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
        for (QAbstractButton* b : buttons->buttons()) b->setMinimumHeight(px(32));
        lay->addWidget(text);
        lay->addWidget(edit);
        lay->addStretch(1);                                         // the room a bigger dialog has goes under the field
        lay->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        auto stem = nameStem(suggestion);
        if (nameOnly && stem > 0) edit->setSelection(0, stem); else edit->selectAll();
        edit->setFocus();
        holdSize(dlg, kind);
        return edit;
    }
    // Every dialog INDEX opens has a kind, and every kind a least size it can never open below (at the usual scale;
    // a bigger interface scales them), never under the shell's common least (appdialogs.hpp, the same in every
    // program) and never past nine tenths of the screen. A window manager may hand a new window less room than it
    // asks for, and a dialog squeezed under its content is unusable: a field a few pixels high, buttons cut off. So
    // each dialog settles its size before it shows and gives it to the window manager as its least; its text wraps
    // inside it. The user, 2026-12-10: they were too small, in every program (ROADMAP 196): all of them grew.
    struct DialogKind { const char* name; int width, height; };
    static constexpr DialogKind Dialogs[] = {
        {"question", 580, 190},      // a text answer: rename, new folder, new file, select by name
        {"archive", 680, 240},       // the archive's name: asked for with more room
        {"confirm", 560, 210},       // yes or no: delete for good, empty the Trash, close with work under way
        {"conflict", 640, 280},      // a name is taken: skip, keep both, replace
        {"notice", 520, 190},        // something could not be done
        {"properties", 580, 440},
        {"icons", 620, 520},         // a folder's own icon
        {"picture", 880, 600},       // choosing a picture file for it
        {"details", 720, 440},       // what a job could not do, or left out
        {"menu", 580, 680},          // what the right-click menu shows
        {"share", 560, 300},         // which computers a folder on RAVEN's drive is kept on
    };
    void holdSize(QDialog& dlg, const char* kind) const {
        int w = appdialogs::LeastWidth, h = appdialogs::LeastHeight;
        for (const DialogKind& k : Dialogs) if (!qstrcmp(k.name, kind)) { w = k.width; h = k.height; }
        dlg.setProperty("kind", kind);
        appdialogs::fit(&dlg, w, h, m_theme.uiScale);
    }
    // A dialog of buttons: what is asked, a line of explanation, perhaps a box to tick, and the buttons in a row that
    // is never cut. The buttons are returned in order; the one clicked is the dialog's "picked".
    QList<QPushButton*> buildChoice(QDialog& dlg, const char* kind, const QString& title, const QString& text, const QString& detail,
                                    const QStringList& labels, int safe, const QString& tick = QString(), QCheckBox** box = nullptr) const {
        dlg.setWindowTitle(title);
        dlg.setProperty("picked", safe);
        auto* lay = new QVBoxLayout(&dlg);
        lay->setContentsMargins(px(18), px(16), px(18), px(14));
        lay->setSpacing(px(8));
        auto* head = new QLabel(text, &dlg);
        head->setObjectName("fmDialogText");
        head->setWordWrap(true);
        head->setTextInteractionFlags(Qt::TextSelectableByMouse);
        lay->addWidget(head);
        if (!detail.isEmpty()) {
            auto* more = new QLabel(detail, &dlg);
            more->setObjectName("fmDialogDetail");
            more->setWordWrap(true);
            lay->addWidget(more);
        }
        if (!tick.isEmpty()) {
            auto* check = new QCheckBox(tick, &dlg);
            lay->addWidget(check);
            if (box) *box = check;
        }
        lay->addStretch(1);
        auto* row = new QHBoxLayout();
        row->setSpacing(px(8));
        row->addStretch(1);
        QList<QPushButton*> buttons;
        for (int i = 0; i < labels.size(); ++i) {
            auto* b = new QPushButton(labels[i], &dlg);
            b->setMinimumHeight(px(32));
            b->setMinimumWidth(px(84));
            b->setAutoDefault(false);
            b->setDefault(i == safe);                               // Enter and Escape take the safe one
            QObject::connect(b, &QPushButton::clicked, &dlg, [&dlg, i] { dlg.setProperty("picked", i); dlg.accept(); });
            row->addWidget(b);
            buttons.append(b);
        }
        lay->addLayout(row);
        if (safe >= 0 && safe < buttons.size()) buttons[safe]->setFocus();
        holdSize(dlg, kind);
        return buttons;
    }
    // ask with buttons; the index of the one chosen. Closing the dialog or Escape is the safe one. With no one at the
    // window (tests) the answer is the button ZORIA_FILES_ANSWER names, else the safe one.
    int choose(const char* kind, const QString& title, const QString& text, const QString& detail, const QStringList& labels, int safe,
               const QString& tick = QString(), bool* ticked = nullptr) {
        if (m_unattended) {
            QString said = qEnvironmentVariable("ZORIA_FILES_ANSWER");
            for (int i = 0; i < labels.size(); ++i) if (!said.isEmpty() && labels[i].compare(said, Qt::CaseInsensitive) == 0) return i;
            return safe;
        }
        QDialog dlg(this);
        QCheckBox* box = nullptr;
        buildChoice(dlg, kind, title, text, detail, labels, safe, tick, &box);
        if (dlg.exec() != QDialog::Accepted) return safe;
        if (ticked && box) *ticked = box->isChecked();
        return dlg.property("picked").toInt();
    }
    // how wide the field must be to show the whole suggestion, up to most of the screen
    int askWidth(const QString& suggestion) const {
        int want = QFontMetrics(font()).horizontalAdvance(suggestion) + px(48);
        return std::min(want, px(900));
    }
    // where a file name's ending begins (archive.tar.gz ends at .tar.gz); 0 when it has none to speak of
    static int nameStem(const QString& name) {
        for (const char* two : {".tar.gz", ".tar.xz", ".tar.bz2", ".tar.zst"})
            if (name.endsWith(two, Qt::CaseInsensitive) && name.size() > int(qstrlen(two))) return int(name.size()) - int(qstrlen(two));
        int dot = int(name.lastIndexOf('.'));
        return dot > 0 ? dot : 0;
    }
    void tell(const QString& title, const QString& text) {
        if (m_unattended) m_statusLabel->setText(text); else choose("notice", title, text, QString(), {"OK"}, 0);
    }

    // ------------------------------------------------------------------------------------------ three views
    // a list with columns, icons in a grid, or compact: small icons with names beside them, flowing in columns
    // ------------------------------------------------------------------------------------------ a folder's own view
    // A view chosen in a folder is that folder's from then on, and its subfolders' until one of them is given its own:
    // Pictures in icons, Documents as a list. Folders nobody chose for show the usual view (prefs "view"), which
    // "Use This View Everywhere" sets, forgetting the folders' own. Kept in index.json under "views".
    View m_usualView = ListView;
    static QString viewName(View v) { return v == IconsView ? "icons" : v == CompactView ? "compact" : v == TreeView ? "tree" : "list"; }
    static View viewNamed(const QString& n) { return n == "icons" ? IconsView : n == "compact" ? CompactView : n == "tree" ? TreeView : ListView; }
    // the view a folder shows by what is remembered, leaving out its own entry when asked (what it would inherit)
    View viewFor(const QString& path, bool own = true) const {
        const QJsonObject views = m_prefs.value("views").toObject();
        QString at = own ? path : QFileInfo(path).absolutePath();
        for (int guard = 0; guard < 64 && !at.isEmpty(); ++guard) {
            if (views.contains(at)) return viewNamed(views.value(at).toString());
            if (at == "/") break;
            QString up = QFileInfo(at).absolutePath();              // by the text of the path: nothing is looked at
            if (up == at) break;
            at = up;
        }
        return m_usualView;
    }
    void chooseView(View v) {                                       // by you, for the folder shown
        setView(v);
        if (isPlainFolder(m_currentPath)) {
            QJsonObject views = m_prefs.value("views").toObject();
            if (viewFor(m_currentPath, false) == v) views.remove(m_currentPath); else views.insert(m_currentPath, viewName(v));
            m_prefs.insert("views", views);
        } else m_usualView = v;                                     // in the Trash or a list of findings there is no folder to remember it for
        savePrefs();
    }
    void useViewEverywhere() {
        m_usualView = m_view;
        m_prefs.remove("views");
        savePrefs();
        forEachPane([this] { followFoldersView(); });
        m_statusLabel->setText(QString("Every folder shows as %1 now").arg(viewName(m_view)));
    }
    void followFoldersView() {                                      // on arriving in a folder
        if (!isPlainFolder(m_currentPath)) return;
        View want = viewFor(m_currentPath);
        if (want == m_view || m_viewForced) return;
        m_view = want;
        m_gridMode = want == IconsView || want == CompactView;
        applyView();
        paintGlyphs();
    }
    bool m_viewForced = false;                                      // --view (tests, pictures): this view whatever the folders say
    void setView(View v) {
        m_view = v;
        m_gridMode = v == IconsView || v == CompactView;
        applyView();
        paintGlyphs();
        focusView();
    }
    // The Tree view (src/spacetree.hpp) is for real folders on drives that answer at once; the Trash, Recent, a search,
    // RAVEN and slow places show as the list, which is filled in every view.
    bool inSpace() const {
        if (m_view != TreeView || !m_panes[m_active].space || !isPlainFolder(m_currentPath)) return false;
        if (m_slowAsked.first != m_currentPath) m_slowAsked = {m_currentPath, slowPlace(m_currentPath)};
        return !m_slowAsked.second;
    }
    mutable QPair<QString, bool> m_slowAsked;
    void focusView(Qt::FocusReason why = Qt::OtherFocusReason) {
        if (inSpace()) m_panes[m_active].space->setFocus(why);
        else if (m_gridMode) m_grid->setFocus(why);
        else m_tree->setFocus(why);
    }
    void showSpace() {                                              // the page of the stack, and the tree on it as the folder is now
        auto* space = m_panes[m_active].space;
        if (!space) return;
        if (!inSpace()) { if (m_stack->currentIndex() == 2) m_stack->setCurrentIndex(0); space->clear(); return; }
        m_stack->setCurrentIndex(2);
        space->setFilter(m_filterEdit->text().trimmed());
        space->setRoot(m_currentPath, m_showHidden);
    }
    void lookSpace() {
        auto* space = m_panes[m_active].space;
        if (!space) return;
        const apptheme::Theme& t = m_theme;
        spacetree::Look k;
        k.ground = QColor(t.bg);
        k.folder = QColor(apptheme::mix(t.bg, t.fg, 0.12));
        k.file = QColor(apptheme::mix(t.bg, t.fg, 0.03));
        k.line = QColor(apptheme::mix(t.bg, t.fg, 0.30));
        k.ink = QColor(t.fg);
        k.dim = QColor(apptheme::mix(t.bg, t.fg, 0.62));
        k.accent = QColor(t.accent);
        k.onAccent = QColor(t.onAccent);
        k.chosen = QColor(apptheme::mix(t.bg, t.accent, 0.30));
        k.radius = std::min(t.radius, px(8));
        k.font = m_fontNormal;
        k.small = std::max(9, t.fontSmall);
        k.zoom = zoomed();
        k.unit = px(100) / 100.0;
        space->setLook(k);
    }
    void applyView() {
        View v = m_view;
        m_grid->setViewMode(v == CompactView ? QListView::ListMode : QListView::IconMode);
        m_grid->setFlow(v == CompactView ? QListView::TopToBottom : QListView::LeftToRight);
        m_grid->setWrapping(true);
        m_grid->setResizeMode(QListView::Adjust);
        m_grid->setMovement(QListView::Static);
        m_grid->setWordWrap(v == IconsView);
        m_grid->setHorizontalScrollBarPolicy(v == CompactView ? Qt::ScrollBarAsNeeded : Qt::ScrollBarAlwaysOff);
        m_grid->setVerticalScrollBarPolicy(v == CompactView ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAsNeeded);
        sizeViews();
        m_stack->setCurrentIndex(m_gridMode ? 1 : 0);
        showSpace();
        if (thumbsByNeed()) askThumbsSoon();
        m_tree->setColumnHidden(3, m_split);                        // two panes: the names need the room the kind took
    }
    void sizeViews() {
        lookSpace();
        m_thumbs.setEdge(makerEdge());
        double z = zoomed();
        int list = int(px(22) * z), icons = int(px(64) * z), compact = int(px(20) * z);
        const double rows = std::clamp(1.0 + (z - 1.0) * 0.45, 0.85, 2.0), names = std::clamp(std::sqrt(z), 0.85, 1.6);
        const int textPx = qRound(m_fontNormal * (m_view == IconsView ? names : rows));
        if (m_tree->property("textPx").toInt() != textPx) {         // a style of their own only when the size changes (a re-polish)
            m_tree->setProperty("textPx", textPx);
            m_tree->setStyleSheet(QString("#fmTree { font-size: %1px; }").arg(qRound(m_fontNormal * rows)));
            m_grid->setStyleSheet(QString("#fmGrid { font-size: %1px; }").arg(textPx));
        }
        m_tree->setIconSize(QSize(list, list));
        if (m_view == CompactView) {
            m_grid->setIconSize(QSize(compact, compact));
            // columns as wide as the longest name here (whole names, not "Sewerslvt - …rywhere.flac"), never narrower than
            // the usual column, never wider than the view: a folder of long names is one column of them
            m_grid->ensurePolished();                               // its own style's font: the one the names are drawn in
            const QFontMetrics fm(m_grid->font());
            int longest = 0;
            for (int i = 0; i < m_grid->count(); ++i) longest = std::max(longest, fm.horizontalAdvance(m_grid->item(i)->text()));
            const int usual = int(px(230) * rows), shown = m_grid->viewport()->width();
            const int room = std::max(usual, shown > usual ? shown - px(12) : px(900));   // not laid out yet: a wide one
            m_grid->setGridSize(QSize(std::clamp(compact + longest + px(40), usual, room), std::max(compact, textPx * 3 / 2) + px(10)));
            m_grid->setSpacing(0);
        } else {
            m_grid->setIconSize(QSize(icons, icons));
            m_grid->setGridSize(QSize(icons + px(64), icons + px(30) + textPx * 3));   // two lines of the name under it
            m_grid->setSpacing(px(4));
        }
    }
    // Zoom: steps of 20 % from 0.6× to 2.2× (−2 … +6, what the saved "zoom" always meant), then of 25 % each up to
    // about 5.4× (+10): icons of some 340 px, the folder as a contact sheet. Every view zooms: in the list and compact
    // views the icons and the rows grow, the text at half their pace (up to 2×); in the icon view the names grow more
    // gently still (up to 1.6×) so the pictures keep the room.
    static constexpr int ZoomMin = -2, ZoomMax = 10;
    static double zoomFactor(int step) { return step <= 6 ? 1.0 + step * 0.2 : 2.2 * std::pow(1.25, step - 6); }
    double zoomed() const { return zoomFactor(m_zoom); }
    bool isPaneViewport(QObject* o) const {
        for (const Pane& pane : m_panes) if ((pane.tree && o == pane.tree->viewport()) || (pane.grid && o == pane.grid->viewport()) || (pane.space && o == pane.space->viewport())) return true;
        return false;
    }
    void zoom(int by) {
        int was = m_zoom;
        m_zoom = by == 0 ? 0 : std::clamp(m_zoom + by, ZoomMin, ZoomMax);
        if (m_zoom != was) {
            forEachPane([this] { sizeViews(); });
            refreshAll();                                           // thumbnails again, at the size they are shown at now
            askShownThumbs();                                       // the ones already shown too: they were made smaller
            savePrefs();
        }
        if (m_statusLabel)                                          // how big it is now, until the next thing to say
            m_statusLabel->setText(m_zoom == 0 ? QString("Usual size")
                                   : QString("Icons %1 %%2").arg(qRound(zoomed() * 100)).arg(m_zoom == ZoomMax ? ", the biggest" : m_zoom == ZoomMin ? ", the smallest" : ""));
    }

    // ------------------------------------------------------------------------------------------ the path, typed
    // what the text could become: the folders that start with what is typed, in the folder it is typed in
    QStringList pathCompletions(QString text) const {
        if (text.startsWith("~")) text = QDir::homePath() + text.mid(1);
        if (!text.startsWith('/')) return {};
        int slash = text.lastIndexOf('/');
        QString parent = slash == 0 ? QString("/") : text.left(slash), stem = text.mid(slash + 1);
        if (!fq::awake(text)) return {};                            // typing a path must not mount a drive
        QDir d(parent);
        if (!d.exists()) return {};
        QDir::Filters flags = QDir::Dirs | QDir::NoDotAndDotDot;
        if (stem.startsWith('.') || m_showHidden) flags |= QDir::Hidden;
        QStringList out;
        for (const QString& name : d.entryList(flags, QDir::Name | QDir::IgnoreCase))
            if (name.startsWith(stem, Qt::CaseInsensitive)) out.append((parent == "/" ? QString() : parent) + "/" + name);
        return out;
    }

    // The suggestions under the path field, by the arrows. Down and Up walk them, the one walked to shown in the field.
    // Right (at the end of the text) or Tab takes it: the one walked to, or the first when none was, with a slash
    // after it, and the suggestions become that folder's own, so a path is built an arrow at a time.
    QStringList m_suggested;            // what the field offered for the text that was typed
    int m_suggestedAt = -1;             // which of them the arrows are on; -1: the typed text itself
    QString m_typed;                    // the text as typed, before the arrows walked
    void suggestFor(const QString& text) {
        m_typed = text;
        m_suggested = pathCompletions(text);
        m_suggestedAt = -1;
        m_pathModel->setStringList(m_suggested);
    }
    bool stepSuggestion(int by) {
        if (m_suggested.isEmpty()) return false;
        int n = int(m_suggested.size());
        m_suggestedAt = m_suggestedAt < 0 ? (by > 0 ? 0 : n - 1) : m_suggestedAt + by;
        if (m_suggestedAt < 0 || m_suggestedAt >= n) { m_suggestedAt = -1; m_pathEdit->setText(m_typed); return true; }   // past an end: the typed text again
        m_pathEdit->setText(m_suggested[m_suggestedAt]);
        if (auto* c = m_pathEdit->completer(); c && c->popup() && c->popup()->isVisible())
            c->popup()->setCurrentIndex(c->completionModel()->index(m_suggestedAt, 0));
        return true;
    }
    bool takeSuggestion() {
        if (m_suggested.isEmpty()) return false;
        QString taken = m_suggested.value(m_suggestedAt < 0 ? 0 : m_suggestedAt) + "/";
        m_pathEdit->setText(taken);
        suggestFor(taken);
        if (auto* c = m_pathEdit->completer(); c && !m_unattended && !m_suggested.isEmpty()) c->complete();   // the next folder's suggestions, open
        return true;
    }

    // ------------------------------------------------------------------------------------------ lately
    struct Lately { QString path; QDateTime when; };
    // what was opened lately: here (kept in index.json) and by any program that tells the desktop (recently-used.xbel)
    QList<Lately> lately() const {
        QHash<QString, QDateTime> seen;
        auto note = [&](const QString& path, const QDateTime& when) {
            if (path.isEmpty() || !fq::awake(path) || !QFileInfo::exists(path)) return;
            if (!seen.contains(path) || seen[path] < when) seen[path] = when;
        };
        for (const QJsonValue& v : m_prefs.value("recent").toArray())
            note(v.toObject().value("path").toString(), QDateTime::fromSecsSinceEpoch(qint64(v.toObject().value("at").toDouble())));
        QFile f(fq::dataHome() + "/recently-used.xbel");
        if (f.open(QIODevice::ReadOnly)) {
            QXmlStreamReader xml(&f);
            while (!xml.atEnd()) {
                if (xml.readNext() != QXmlStreamReader::StartElement || xml.name() != QLatin1String("bookmark")) continue;
                QUrl url(xml.attributes().value("href").toString());
                QString stamp = xml.attributes().value("visited").toString();
                if (stamp.isEmpty()) stamp = xml.attributes().value("modified").toString();
                if (url.isLocalFile()) note(url.toLocalFile(), QDateTime::fromString(stamp, Qt::ISODate));
            }
        }
        QList<Lately> out;
        for (auto it = seen.begin(); it != seen.end(); ++it) out.append({it.key(), it.value()});
        std::sort(out.begin(), out.end(), [](const Lately& a, const Lately& b) { return a.when != b.when ? a.when > b.when : a.path < b.path; });
        return out.mid(0, 200);
    }
    void noteOpened(const QString& path) {
        QJsonArray list, old = m_prefs.value("recent").toArray();
        list.append(QJsonObject{{"path", path}, {"at", double(QDateTime::currentSecsSinceEpoch())}});
        for (const QJsonValue& v : old)
            if (v.toObject().value("path").toString() != path && list.size() < 100) list.append(v);
        m_prefs.insert("recent", list);
        savePrefs();
    }
    void forgetOpened(const QStringList& paths) {
        QJsonArray list;
        for (const QJsonValue& v : m_prefs.value("recent").toArray())
            if (!paths.contains(v.toObject().value("path").toString())) list.append(v);
        m_prefs.insert("recent", list);
        savePrefs();
        refresh();
    }
    // ------------------------------------------------------------------------------------------ open with
    // The programs that say they open a kind of file: the desktop entries of the data directories. The one you chose
    // for a kind is kept where the desktop standard keeps it ($XDG_CONFIG_HOME/mimeapps.list), so other programs agree.
    using App = openwith::App;
    QList<App> m_apps;
    bool m_appsRead = false;
    const QList<App>& apps() {
        if (m_appsRead) return m_apps;
        m_appsRead = true;
        for (const App& a : openwith::readApps()) if (!a.hidden && !a.mimes.isEmpty()) m_apps.append(a);
        return m_apps;
    }
    QList<App> appsFor(const QString& path) {
        QMimeType mt = m_mimes.mimeTypeForFile(path);
        QStringList kinds{mt.name()};
        kinds += mt.aliases();
        kinds += mt.allAncestors();
        QList<App> out;
        QString chosen = defaultAppId(mt.name());
        for (const QString& kind : kinds)
            for (const App& a : apps())
                if (a.mimes.contains(kind) && std::none_of(out.begin(), out.end(), [&](const App& o) { return o.id == a.id; })) {
                    if (a.id == chosen) out.prepend(a); else out.append(a);
                }
        return out;
    }
    static QString defaultAppId(const QString& mime) { return openwith::defaultAppId(mime); }
    static bool setDefaultApp(const QString& mime, const QString& id) { return openwith::setDefaultApp(mime, id); }
    // start a program on files, its Exec line read the standard way (%f one file, %F all, %u and %U the same as URLs)
    void launch(const App& app, const QStringList& paths) {
        QStringList words = QProcess::splitCommand(app.exec), args;
        bool placed = false;
        for (const QString& w : words) {
            if (w == "%f" || w == "%u") { if (!paths.isEmpty()) args.append(w == "%u" ? QUrl::fromLocalFile(paths.first()).toString(QUrl::FullyEncoded) : paths.first()); placed = true; }
            else if (w == "%F") { args += paths; placed = true; }
            else if (w == "%U") { for (const QString& p : paths) args.append(QUrl::fromLocalFile(p).toString(QUrl::FullyEncoded)); placed = true; }
            else if (w == "%i" || w == "%c" || w == "%k") continue;
            else args.append(QString(w).replace("%%", "%"));
        }
        if (args.isEmpty()) return;
        if (!placed) args += paths;
        QString program = args.takeFirst();
        QProcess::startDetached(program, args, QFileInfo(paths.value(0)).absolutePath());
        for (const QString& p : paths) noteOpened(p);
    }

    // ------------------------------------------------------------------------------------------ search
    // Names with the text in them, in the folder shown and every folder below it. Walked by a thread of its own, the
    // list filling as it goes; links are not followed, hidden things only when they are shown.
    struct Search {
        QMutex mutex;
        QStringList found;
        std::atomic<bool> stop{false}, done{false};
    };
    std::shared_ptr<Search> m_search;
    QString m_searchText, m_searchRoot;
    int m_searchShown = 0;
    void startSearch(const QString& text) {
        QString needle = text.trimmed();
        QString root = isSearchUri(m_currentPath) ? m_searchRoot : m_currentPath;
        if (needle.isEmpty() || !QFileInfo(root).isDir()) return;
        if (m_search) m_search->stop = true;
        m_search = std::make_shared<Search>();
        m_searchText = needle;
        m_searchRoot = root;
        m_searchShown = 0;
        auto state = m_search;
        bool hidden = m_showHidden;
        QThread* worker = QThread::create([state, root, needle, hidden] {
            QStringList todo{root};
            while (!todo.isEmpty() && !state->stop) {
                QString dir = todo.takeFirst();
                QDir::Filters flags = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System;
                if (hidden) flags |= QDir::Hidden;
                const auto entries = QDir(dir).entryInfoList(flags, QDir::Name | QDir::IgnoreCase);
                QStringList hits;
                for (const QFileInfo& e : entries) {
                    if (e.fileName().contains(needle, Qt::CaseInsensitive)) hits.append(e.absoluteFilePath());
                    if (e.isDir() && !e.isSymLink()) todo.append(e.absoluteFilePath());
                }
                if (!hits.isEmpty()) {
                    QMutexLocker lock(&state->mutex);
                    if (state->found.size() < 5000) state->found.append(hits);
                    else state->stop = true;                         // enough: a narrower word is what is needed
                }
            }
            state->done = true;
        });
        connect(worker, &QThread::finished, worker, &QObject::deleteLater);
        worker->start(QThread::LowPriority);
        navigateTo("search:///" + needle, true);
    }
    bool searching() const { return m_search && !m_search->done; }
    void collectSearch() {
        if (!m_search || !isSearchUri(m_currentPath)) return;
        int have;
        { QMutexLocker lock(&m_search->mutex); have = int(m_search->found.size()); }
        if (have != m_searchShown || (m_search->done && !m_searchDoneShown)) { m_searchDoneShown = m_search->done; refresh(currentItemPath()); }
    }
    bool m_searchDoneShown = false;
    void showSearch() {
        m_tree->setHeaderLabels({"Name", "Size", "Modified", "Folder"});
        QStringList found;
        if (m_search) { QMutexLocker lock(&m_search->mutex); found = m_search->found; }
        m_searchShown = int(found.size());
        for (const QString& path : found) {
            QFileInfo fi(path);
            if (!fi.exists() && !fi.isSymLink()) continue;
            bool isDir = fi.isDir() && !fi.isSymLink();
            QIcon icon = iconFor(fi, isDir);
            auto* tit = new EntryItem(m_tree);
            tit->setIcon(0, icon);
            tit->setText(0, fi.fileName());
            tit->setText(1, isDir ? QString() : formatSize(fi.size()));
            tit->setText(2, friendlyDate(fi.lastModified()));
            tit->setText(3, QDir(m_searchRoot).relativeFilePath(fi.absolutePath()));
            tit->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
            tit->setData(0, RolePath, path);
            tit->setData(0, RoleIsDir, isDir);
            for (int c = 1; c < 4; ++c) tit->setForeground(c, QColor(m_theme.fgDim));
            auto* git = new QListWidgetItem(icon, fi.fileName(), m_grid);
            git->setData(RolePath, path);
            git->setData(RoleIsDir, isDir);
            git->setToolTip(path);
            if (!isDir) wantThumb(path, tit, git);
        }
        m_counts = QString("%1 found in %2%3").arg(found.size()).arg(QFileInfo(m_searchRoot).fileName().isEmpty() ? QString("/") : QFileInfo(m_searchRoot).fileName(),
                                                          searching() ? QString("  ·  still looking…") : found.size() >= 5000 ? QString("  ·  stopped at 5000: try a longer word") : QString());
        updateStatus();
    }

    void showRecent() {
        m_tree->setHeaderLabels({"Name", "Size", "Opened", "Folder"});
        int n = 0;
        for (const Lately& l : lately()) {
            QFileInfo fi(l.path);
            bool isDir = fi.isDir();
            QIcon icon = iconFor(fi, isDir);
            auto* tit = new EntryItem(m_tree);
            tit->setIcon(0, icon);
            tit->setText(0, fi.fileName());
            tit->setText(1, isDir ? QString() : formatSize(fi.size()));
            tit->setText(2, l.when.isValid() ? friendlyDate(l.when) : QString());
            tit->setText(3, fi.absolutePath());
            tit->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
            tit->setData(0, RolePath, l.path);
            tit->setData(0, RoleIsDir, isDir);
            tit->setData(0, RoleSize, isDir ? qint64(-1) : fi.size());
            tit->setData(0, RoleWhen, l.when);
            for (int c = 1; c < 4; ++c) tit->setForeground(c, QColor(m_theme.fgDim));
            auto* git = new QListWidgetItem(icon, fi.fileName(), m_grid);
            git->setData(RolePath, l.path);
            git->setData(RoleIsDir, isDir);
            git->setToolTip(l.path);
            wantThumb(l.path, tit, git);
            n++;
        }
        m_tree->header()->setSectionsClickable(true);                           // newest first, as gathered
        m_counts = n == 0 ? QString("Nothing opened lately") : QString("%1 opened lately").arg(n);
        updateStatus();
    }

    // ------------------------------------------------------------------------------------------ icons and thumbnails
    QIcon iconFor(const QFileInfo& fi, bool isDir) const {
        if (isDir) {
            QString own = m_slowHere ? QString() : foldericon::drawn(folderIconOf(fi.absoluteFilePath()));
            if (!own.isEmpty()) {
                QIcon ic = own.startsWith('/') ? QIcon(own) : QIcon::fromTheme(own);
                if (!ic.isNull() && (!own.startsWith('/') || !ic.availableSizes().isEmpty())) return own.startsWith('/') ? ic : shape::worn(ic, own, m_theme);
            }
        }
        QString pxKind = isDir ? "folder" : isArchiveName(fi.fileName()) ? "archive" : "document";
        return resolveIcon(isDir ? "folder" : "", pxKind, &fi);
    }
    // a picture or a film shows itself: at once when the cache has it, else when the maker is done with it
    void wantThumb(const QString& path, QTreeWidgetItem* tit, QListWidgetItem* git) {
        if (thumbs::kindOf(QFileInfo(path)) == thumbs::Kind::None) return;
        m_panes[m_active].thumbRows.insert(path, {tit, git});
        if (thumbsByNeed()) askThumbsSoon(); else m_thumbs.want(path);
    }
    // Thumbnails are made for what is on screen (and a screenful beyond, so a slow scroll finds them ready), not for
    // the whole folder: ten thousand photographs cost what a screenful costs, and scrolling asks for the next ones.
    // A window that is not on screen (--dump-json and the like) has no "on screen", so it asks for all of them.
    static inline bool s_thumbsByNeed = false;                      // --lazy-thumbs (tests): as a window on screen would
    bool thumbsByNeed() const { return isVisible() || s_thumbsByNeed; }
    QTimer* m_thumbAsk = nullptr;
    void askThumbsSoon() {
        if (!m_thumbAsk) {
            m_thumbAsk = new QTimer(this);
            m_thumbAsk->setSingleShot(true);
            m_thumbAsk->setInterval(60);
            connect(m_thumbAsk, &QTimer::timeout, this, [this] { askShownThumbs(); });
        }
        if (!m_thumbAsk->isActive()) m_thumbAsk->start();
    }
    void askShownThumbs() {
        if (m_thumbAsk) m_thumbAsk->stop();
        QStringList ask;                                            // in the order shown; the maker takes the last asked first
        QSet<QString> keep;
        m_thumbs.setEdge(makerEdge());
        for (const Pane& pane : m_panes) {
            if (pane.space && pane.stack->currentWidget() == pane.space) { ask += pane.space->picturesWanted(!thumbsByNeed()); continue; }
            if (!pane.tree || pane.thumbRows.isEmpty()) continue;
            if (!thumbsByNeed()) { for (auto it = pane.thumbRows.begin(); it != pane.thumbRows.end(); ++it) ask.append(it.key()); continue; }
            if (pane.stack->currentWidget() == pane.tree) {
                int tall = std::max(pane.tree->viewport()->height(), 1);
                for (QTreeWidgetItem* it = pane.tree->itemAt(0, 0); it; it = pane.tree->itemBelow(it)) {
                    if (pane.tree->visualItemRect(it).top() > 2 * tall) break;
                    QString path = it->data(0, RolePath).toString();
                    if (pane.thumbRows.contains(path)) ask.append(path);
                }
            } else {
                QRect port = pane.grid->viewport()->rect();
                port.adjust(-port.width() / 2, -port.height() / 2, port.width(), port.height());   // the compact view scrolls sideways
                for (auto it = pane.thumbRows.begin(); it != pane.thumbRows.end(); ++it)
                    if (port.intersects(pane.grid->visualItemRect(it.value().second))) ask.append(it.key());
            }
        }
        for (const QString& path : std::as_const(ask)) keep.insert(path);
        m_thumbs.keep(keep);                                        // what scrolled away before its turn is not made
        for (auto it = ask.crbegin(); it != ask.crend(); ++it) {        // the topmost asked last: it is made first
            if (m_thumbs.want(*it)) continue;
            for (Pane& pane : m_panes) if (pane.space) pane.space->setPicture(*it, QImage(), 0);      // none can be made of it
        }
    }
    // the biggest a thumbnail is drawn in any view at the present zoom, in the screen's own pixels
    int thumbEdge() const {
        return std::clamp(int(px(64) * zoomed() * devicePixelRatioF()), 32, thumbs::MaxEdge);
    }
    // what the maker makes: the Tree view shows them bigger
    int makerEdge() const {
        int edge = thumbEdge();
        for (const Pane& pane : m_panes) if (pane.space && pane.stack->currentWidget() == pane.space) edge = std::max(edge, std::min(pane.space->pictureEdge(), int(thumbs::MaxEdge)));
        return edge;
    }
    // the thumbnails still asked for are those of the folders on screen; a folder left behind is not worked through
    void wantOnlyShown() { askShownThumbs(); }
    void collectThumbs() {
        for (const thumbs::Ready& r : m_thumbs.collect()) {
            for (Pane& pane : m_panes) if (pane.space && pane.stack->currentWidget() == pane.space) pane.space->setPicture(r.path, r.image, r.edge);
            if (r.image.isNull()) continue;
            // Held at the size it is shown at, not at the cache's 256: a folder of thousands of pictures would otherwise
            // take a quarter of a megabyte each. On a square of its own, so every cell lines up.
            int edge = thumbEdge();
            // made for a smaller zoom than now (asked before Ctrl+Plus): shown for the moment, and asked again at this size
            const bool small = r.edge < edge && std::max(r.image.width(), r.image.height()) >= r.edge - 1;
            if (small) m_thumbs.want(r.path);
            QImage shown = r.image.width() > edge || r.image.height() > edge ? r.image.scaled(edge, edge, Qt::KeepAspectRatio, Qt::SmoothTransformation) : r.image;
            QPixmap square(edge, edge);
            square.fill(Qt::transparent);
            { QPainter g(&square); g.drawImage((edge - shown.width()) / 2, (edge - shown.height()) / 2, shown); }
            QIcon icon(square);
            for (Pane& pane : m_panes) {                            // both panes may show the same file
                auto it = pane.thumbRows.find(r.path);
                if (it == pane.thumbRows.end()) continue;
                it.value().first->setIcon(0, icon);
                it.value().second->setIcon(icon);
                it.value().first->setData(0, RoleThumb, true);
                if (!small) pane.thumbRows.erase(it);               // a small one: the row waits for the one at its size
            }
            auto sel = selectedEntries();
            if (sel.size() == 1 && sel.first().path == r.path) updateInfo();   // the picture of what the panel shows has come
        }
    }

    // the folder's own icon: a few of the theme's folders to pick from, any picture, or back to the usual one
    void chooseFolderIcon(const QString& dir) {
        QDialog dlg(this);
        QString chosen;
        bool decided = false;
        buildIconChooser(dlg, dir, &chosen, &decided);
        dlg.exec();
        if (decided) applyFolderIcon(dir, chosen);
    }
    void buildIconChooser(QDialog& dlg, const QString& dir, QString* chosenOut, bool* decidedOut) {
        QString& chosen = *chosenOut;
        bool& decided = *decidedOut;
        dlg.setWindowTitle("Icon for " + QFileInfo(dir).fileName());
        auto* lay = new QVBoxLayout(&dlg);
        auto* list = new QListWidget(&dlg);
        list->setObjectName("fmGrid");
        list->setViewMode(QListView::IconMode);
        list->setResizeMode(QListView::Adjust);
        list->setMovement(QListView::Static);
        list->setIconSize(QSize(px(48), px(48)));
        list->setGridSize(QSize(px(72), px(72)));
        list->setMinimumSize(px(460), px(320));
        static const char* names[] = {"folder", "folder-documents", "folder-download", "folder-music", "folder-pictures", "folder-videos", "folder-games",
            "folder-development", "folder-favorites", "folder-cloud", "folder-git", "folder-network", "folder-publicshare", "folder-templates",
            "folder-important", "folder-private", "folder-locked", "folder-text", "folder-image", "folder-sound", "folder-video", "folder-html",
            "folder-script", "folder-print", "folder-mail", "folder-activities", "folder-bookmark", "folder-root", "folder-temp", "folder-tar",
            "folder-red", "folder-orange", "folder-yellow", "folder-green", "folder-cyan", "folder-blue", "folder-violet", "folder-magenta",
            "folder-brown", "folder-grey", "folder-black", "folder-white", "user-home", "user-desktop", "user-bookmarks", "applications-games",
            "applications-development", "applications-graphics", "applications-multimedia", "applications-science", "applications-office",
            "starred", "emblem-favorite", "drive-harddisk", "network-server", "camera-photo", "audio-headphones", "accessories-text-editor"};
        for (const char* n : names) {
            if (!QIcon::hasThemeIcon(n)) continue;
            auto* it = new QListWidgetItem(QIcon::fromTheme(n), QString(), list);
            it->setData(RolePath, QString(n));
            it->setToolTip(n);
        }
        lay->addWidget(list);
        auto* buttons = new QDialogButtonBox(&dlg);
        auto* picture = buttons->addButton("A Picture…", QDialogButtonBox::ActionRole);
        auto* usual = buttons->addButton("The Usual Icon", QDialogButtonBox::ResetRole);
        buttons->addButton(QDialogButtonBox::Cancel);
        lay->addWidget(buttons);
        connect(list, &QListWidget::itemClicked, &dlg, [&](QListWidgetItem* it) { chosen = it->data(RolePath).toString(); decided = true; dlg.accept(); });
        connect(picture, &QPushButton::clicked, &dlg, [&] {
            QFileDialog pick(&dlg, "A picture for the folder", QDir::homePath(), "Pictures (*.png *.svg *.jpg *.jpeg *.webp *.ico)");
            pick.setOption(QFileDialog::DontUseNativeDialog);       // ours, so it holds its size like the rest
            pick.setFileMode(QFileDialog::ExistingFile);
            holdSize(pick, "picture");
            QString file = pick.exec() == QDialog::Accepted ? pick.selectedFiles().value(0) : QString();
            if (!file.isEmpty()) { chosen = file; decided = true; dlg.accept(); }
        });
        connect(usual, &QPushButton::clicked, &dlg, [&] { chosen.clear(); decided = true; dlg.accept(); });
        connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        for (QAbstractButton* b : buttons->buttons()) b->setMinimumHeight(px(32));
        holdSize(dlg, "icons");
    }
    void applyFolderIcon(const QString& dir, const QString& icon) {
        if (!setFolderIcon(dir, icon)) { tell("Icon", "The icon could not be kept: the folder cannot be written in."); return; }
        populatePlaces();
        refresh(currentItemPath());
    }

    // ------------------------------------------------------------------------------------------ what a thing is
    QJsonObject propertiesOf(const QString& path, bool withSize) const {
        QFileInfo fi(path);
        QJsonObject o{{"name", fi.fileName()}, {"path", fi.absoluteFilePath()}, {"folder", fi.absolutePath()},
                      {"kind", fi.isSymLink() ? QString("Link to " + fi.symLinkTarget()) : fi.isDir() ? QString("Folder") : m_mimes.mimeTypeForFile(fi).comment()},
                      {"modified", fi.lastModified().toString("d MMM yyyy HH:mm")}, {"owner", fi.owner()}, {"group", fi.group()}};
        QFile::Permissions pm = fi.permissions();
        QString bits;
        const QFile::Permission order[] = {QFile::ReadOwner, QFile::WriteOwner, QFile::ExeOwner, QFile::ReadGroup, QFile::WriteGroup, QFile::ExeGroup,
                                           QFile::ReadOther, QFile::WriteOther, QFile::ExeOther};
        for (int i = 0; i < 9; ++i) bits += pm.testFlag(order[i]) ? "rwx"[i % 3] : '-';
        o.insert("permissions", bits);
        if (fi.birthTime().isValid()) o.insert("created", fi.birthTime().toString("d MMM yyyy HH:mm"));
        if (!fi.isDir() || fi.isSymLink()) o.insert("size", double(fi.size()));
        else if (withSize) {
            qint64 sum = 0;
            int files = 0, folders = 0;
            std::function<void(const QString&)> walk = [&](const QString& dir) {
                const auto entries = QDir(dir).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
                for (const QFileInfo& e : entries) {
                    if (e.isDir() && !e.isSymLink()) { folders++; walk(e.absoluteFilePath()); }
                    else { files++; if (!e.isSymLink()) sum += e.size(); }
                }
            };
            walk(fi.absoluteFilePath());
            o.insert("size", double(sum));
            o.insert("files", files);
            o.insert("folders", folders);
        }
        return o;
    }
    // who may do what, from nine letters (rwxr-x---); true when the file took it
    static bool setPermissionLetters(const QString& path, const QString& letters) {
        if (letters.size() != 9) return false;
        const QFile::Permission order[] = {QFile::ReadOwner, QFile::WriteOwner, QFile::ExeOwner, QFile::ReadGroup, QFile::WriteGroup, QFile::ExeGroup,
                                           QFile::ReadOther, QFile::WriteOther, QFile::ExeOther};
        QFile::Permissions pm;
        for (int i = 0; i < 9; ++i) {
            if (letters[i] == QChar("rwx"[i % 3])) pm |= order[i];
            else if (letters[i] != '-') return false;
        }
        if (pm.testFlag(QFile::ReadOwner)) pm |= QFile::ReadUser;
        if (pm.testFlag(QFile::WriteOwner)) pm |= QFile::WriteUser;
        if (pm.testFlag(QFile::ExeOwner)) pm |= QFile::ExeUser;
        return !QFileInfo(path).isSymLink() && QFile::setPermissions(path, pm);
    }

    void showProperties(const QString& path) {
        QDialog dlg(this);
        buildProperties(dlg, path);
        dlg.exec();
    }
    void buildProperties(QDialog& dlg, const QString& path) {
        QJsonObject o = propertiesOf(path, false);
        dlg.setWindowTitle(o.value("name").toString());
        auto* form = new QFormLayout(&dlg);
        form->setLabelAlignment(Qt::AlignRight);
        form->setContentsMargins(px(18), px(16), px(18), px(12));
        form->setHorizontalSpacing(px(14));
        form->setVerticalSpacing(px(8));
        auto row = [&](const QString& label, const QString& value) {
            auto* v = new QLabel(value, &dlg);
            v->setTextInteractionFlags(Qt::TextSelectableByMouse);
            form->addRow(label, v);
            return v;
        };
        row("Name", o.value("name").toString());
        row("Kind", o.value("kind").toString());
        row("In", o.value("folder").toString());
        QLabel* size = row("Size", o.contains("size") ? formatSize(qint64(o.value("size").toDouble())) : QString("Counting…"));
        row("Modified", o.value("modified").toString());
        if (o.contains("created")) row("Created", o.value("created").toString());
        row("Owner", o.value("owner").toString() + " : " + o.value("group").toString());
        // permissions: nine letters to read, or to change (owner, group, others: read, write, run)
        auto* perms = new QLineEdit(o.value("permissions").toString(), &dlg);
        perms->setMaxLength(9);
        perms->setToolTip("Owner, group, others: r to read, w to write, x to run or enter, - for not. Enter applies.");
        auto* isProgram = new QCheckBox("Can be run as a program", &dlg);
        isProgram->setChecked(o.value("permissions").toString().mid(2, 1) == "x");
        isProgram->setVisible(QFileInfo(path).isFile());
        form->addRow("Permissions", perms);
        form->addRow(QString(), isProgram);
        connect(perms, &QLineEdit::returnPressed, &dlg, [perms, path, isProgram] {
            if (!setPermissionLetters(path, perms->text())) perms->setText(QString());
            else isProgram->setChecked(perms->text().mid(2, 1) == "x");
        });
        connect(isProgram, &QCheckBox::clicked, &dlg, [perms, path](bool on) {
            QString now = perms->text().size() == 9 ? perms->text() : QString("rw-r--r--");
            now[2] = on ? 'x' : '-';
            if (on) { if (now[3] == 'r') now[5] = 'x'; if (now[6] == 'r') now[8] = 'x'; } else { now[5] = '-'; now[8] = '-'; }
            if (setPermissionLetters(path, now)) perms->setText(now);
        });
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
        connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        auto* room = new QWidget(&dlg);                             // the room a bigger dialog has goes above Close
        room->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
        form->addRow(room);
        form->addRow(buttons);
        if (!o.contains("size")) {                                  // a folder: counted aside, shown when known
            auto* timer = new QTimer(&dlg);
            auto result = std::make_shared<QJsonObject>();
            auto done = std::make_shared<std::atomic<bool>>(false);
            // counted aside by a function that needs nothing of the window: Properties may be closed, and the window
            // with it, while a big folder is still being walked
            QThread* worker = QThread::create([path, result, done] {
                qint64 sum = 0;
                int files = 0, folders = 0;
                QStringList todo{path};
                while (!todo.isEmpty()) {
                    const auto entries = QDir(todo.takeLast()).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
                    for (const QFileInfo& e : entries) {
                        if (e.isDir() && !e.isSymLink()) { folders++; todo.append(e.absoluteFilePath()); }
                        else { files++; if (!e.isSymLink()) sum += e.size(); }
                    }
                }
                *result = QJsonObject{{"size", double(sum)}, {"files", files}, {"folders", folders}};
                *done = true;
            });
            connect(worker, &QThread::finished, worker, &QObject::deleteLater);
            worker->start();
            connect(timer, &QTimer::timeout, &dlg, [=] {
                if (!*done) return;
                timer->stop();
                size->setText(QString("%1 in %2 files, %3 folders").arg(formatSize(qint64(result->value("size").toDouble())))
                                  .arg(result->value("files").toInt()).arg(result->value("folders").toInt()));
            });
            timer->start(100);
        }
        perms->setMinimumHeight(px(32));
        for (QAbstractButton* b : buttons->buttons()) b->setMinimumHeight(px(32));
        holdSize(dlg, "properties");
    }

    // ------------------------------------------------------------------------------------------ network
    // Servers (SFTP, FTP and what else the system's own mounter knows) are connected by `gio mount` and then lie as
    // folders under $XDG_RUNTIME_DIR/gvfs: everything INDEX does with a folder it does there. INDEX speaks no protocol
    // itself. A password, when one is needed, is asked for in a field that does not show it, handed to gio on its
    // input, and kept nowhere: not in the preferences, not in the status line, not in any log; an address is
    // remembered without one. ZORIA_FILES_GVFS (tests) names the folder the connected servers lie in.
    struct Server { QString dir, uri, label; };
    QString gvfsRoot() const {
        QString told = qEnvironmentVariable("ZORIA_FILES_GVFS");
        if (!told.isEmpty()) return told;
        QString run = qEnvironmentVariable("XDG_RUNTIME_DIR");
        return run.isEmpty() ? QString() : run + "/gvfs";
    }
    bool networkAble() const { return !gvfsRoot().isEmpty() && !QStandardPaths::findExecutable("gio").isEmpty(); }
    bool onNetwork(const QString& path) const { QString root = gvfsRoot(); return !root.isEmpty() && path.startsWith(root + "/"); }
    bool isServerTop(const QString& path) const { return onNetwork(path) && !path.mid(gvfsRoot().size() + 1).contains('/'); }
    static QString serverLabel(const QUrl& u) {
        QString share = u.scheme() == "smb" ? u.path().section('/', 1, 1) : QString();
        return (share.isEmpty() ? QString() : share + " on ") + u.host() + (u.userName().isEmpty() ? QString() : " (" + u.userName() + ")");
    }
    // what two addresses of the same server have in common: its kind, who, where (and for a share, which)
    static QString serverKey(const QString& uri) {
        QUrl u(uri);
        return u.scheme() + "|" + u.userName() + "|" + u.host().toLower() + "|" + QString::number(u.port()) + "|" + (u.scheme() == "smb" ? u.path().section('/', 1, 1) : QString());
    }
    // a connected server by its folder's name, which is the mounter's own: "sftp:host=box,user=you", "smb-share:server=nas,share=films"
    Server serverOf(const QString& path) const {
        QString name = path.mid(gvfsRoot().size() + 1).section('/', 0, 0);
        QHash<QString, QString> part;
        for (const QString& kv : name.section(':', 1).split(',', Qt::SkipEmptyParts)) part.insert(kv.section('=', 0, 0), QUrl::fromPercentEncoding(kv.section('=', 1).toUtf8()));
        QString kind = name.section(':', 0, 0);
        QUrl u;
        u.setScheme(kind == "smb-share" ? "smb" : kind);
        u.setHost(part.value("host", part.value("server")));
        if (part.contains("user")) u.setUserName(part.value("user"));
        if (part.contains("port")) u.setPort(part.value("port").toInt());
        u.setPath(kind == "smb-share" ? "/" + part.value("share") + "/" : "/");
        return {gvfsRoot() + "/" + name, u.toString(), u.host().isEmpty() ? name : serverLabel(u)};
    }
    QList<Server> mountedServers() const {
        QList<Server> out;
        QString root = gvfsRoot();
        if (root.isEmpty() || !QFileInfo(root).isDir()) return out;
        for (const QString& name : QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) out.append(serverOf(root + "/" + name));
        return out;
    }
    void rememberServer(const QString& uri, bool on) {
        QUrl u(uri);
        u.setPassword(QString());                                   // an address is kept without its password, always
        QJsonArray kept;
        for (const QJsonValue& v : m_prefs.value("servers").toArray()) if (serverKey(v.toString()) != serverKey(u.toString())) kept.append(v);
        if (on) kept.append(u.toString());
        m_prefs.insert("servers", kept);
        savePrefs();
        populatePlaces();
    }
    void askForServer() {
        bool ok = false;
        QString typed = askText("Connect to Server", "Address (sftp://you@host/folder, ftp://host, smb://host/share):", "sftp://", &ok).trimmed();
        if (ok && !typed.isEmpty()) connectServer(typed);
    }
    // gio, beside the window; what it says last is handed on. `input` goes to its standard input and nowhere else.
    void gio(const QStringList& args, const QByteArray& input, std::function<void(bool, const QString&)> then) {
        auto* p = new QProcess(this);
        m_tools++;
        p->setProcessChannelMode(QProcess::MergedChannels);
        connect(p, &QProcess::finished, this, [this, p, then](int code, QProcess::ExitStatus) {
            m_tools--;
            QString said = QString::fromUtf8(p->readAll()).trimmed();
            p->deleteLater();
            then(code == 0, said);
        });
        connect(p, &QProcess::errorOccurred, this, [this, p, then](QProcess::ProcessError e) {
            if (e != QProcess::FailedToStart) return;
            m_tools--;
            p->deleteLater();
            then(false, "gio could not be started");
        });
        QTimer::singleShot(60000, p, [p] { if (p->state() != QProcess::NotRunning) p->kill(); });
        p->start("gio", args);
        if (!input.isEmpty()) p->write(input);
        p->closeWriteChannel();                                     // nothing more will be typed: a question it still has ends it instead of hanging
    }
    QString askPassword(const QString& forWhat, bool* ok) {
        if (m_unattended) { *ok = qEnvironmentVariableIsSet("ZORIA_FILES_PASSWORD"); return qEnvironmentVariable("ZORIA_FILES_PASSWORD"); }
        QDialog dlg(this);
        QLineEdit* edit = buildAsk(dlg, "Password", "Password for " + forWhat + " (it is used once and kept nowhere):", QString(), false);
        edit->setEchoMode(QLineEdit::Password);
        edit->setInputMethodHints(Qt::ImhHiddenText | Qt::ImhNoPredictiveText | Qt::ImhSensitiveData);
        *ok = dlg.exec() == QDialog::Accepted;
        QString typed = edit->text();
        edit->clear();
        return typed;
    }
    void connectServer(const QString& typed, QString password = QString(), bool asked = false) {
        QString text = typed.contains("://") ? typed : "sftp://" + typed;      // "you@host" alone: the usual kind
        QUrl u(text.startsWith("ssh://") ? "sftp://" + text.mid(6) : text);
        static const QStringList kinds = {"sftp", "ftp", "ftps", "smb", "dav", "davs", "nfs", "afp"};
        if (!u.isValid() || u.host().isEmpty() || !kinds.contains(u.scheme())) {
            m_statusLabel->setText("That is not a server's address. For example: sftp://you@host/folder");
            return;
        }
        if (!u.password().isEmpty()) { if (password.isEmpty()) password = u.password(); u.setPassword(QString()); }   // out of the address at once
        if (!networkAble()) { m_statusLabel->setText("gio is not here: servers cannot be connected from INDEX"); return; }
        if (!password.isEmpty() && u.userName().isEmpty()) u.setUserName(qEnvironmentVariable("USER"));   // so that only the password is asked of us
        QString uri = u.toString(), host = u.host();
        m_statusLabel->setText("Connecting to " + host + "…");
        QByteArray input = password.isEmpty() ? QByteArray() : password.toUtf8() + "\n";
        password.fill('x');
        gio({"mount", uri}, input, [this, uri, host, asked](bool ok, const QString& said) {
            QUrl u(uri);
            QString last = said.section('\n', -1);
            if (ok || said.contains("already mounted", Qt::CaseInsensitive)) {
                rememberServer(uri, true);
                for (const Server& sv : mountedServers())
                    if (serverKey(sv.uri) == serverKey(uri) || (QUrl(sv.uri).host().compare(host, Qt::CaseInsensitive) == 0 && QUrl(sv.uri).scheme() == u.scheme())) {
                        QString inside = u.scheme() == "smb" ? "/" + u.path().section('/', 2) : u.path();
                        QString to = QDir::cleanPath(sv.dir + "/" + inside);
                        m_statusLabel->setText("Connected to " + host);
                        navigateTo(QFileInfo(to).isDir() ? to : sv.dir, true);
                        return;
                    }
                m_statusLabel->setText("Connected to " + host + ", but its folder did not appear");
                return;
            }
            bool wantsPassword = said.contains("password", Qt::CaseInsensitive) || said.contains("authentication", Qt::CaseInsensitive) || said.contains("permission denied", Qt::CaseInsensitive);
            if (wantsPassword && !asked) {
                bool given = false;
                QString typedPassword = askPassword(u.userName().isEmpty() ? host : u.userName() + "@" + host, &given);
                if (given && !typedPassword.isEmpty()) { connectServer(uri, typedPassword, true); typedPassword.fill('x'); return; }
                m_statusLabel->setText("Not connected to " + host + ": it asks for a password");
                return;
            }
            m_statusLabel->setText("Could not connect to " + host + (asked && wantsPassword ? ": the password was not taken" : ": " + last));
        });
    }
    void disconnectServer(const QString& path) {
        if (!onNetwork(path)) return;
        Server sv = serverOf(path);
        leaveDrive(sv.dir);
        gio({"mount", "-u", sv.uri}, QByteArray(), [this, sv](bool ok, const QString& said) {
            m_statusLabel->setText(ok ? "Disconnected from " + sv.label : "Could not disconnect from " + sv.label + ": " + said.section('\n', -1));
            populatePlaces();
        });
    }

    // ------------------------------------------------------------------------------------------ drives
    // Partitions with a filesystem that are not mounted (lsblk), asked at most every few seconds. Mounting, unmounting
    // and powering off go through udisksctl, as you; what needs an administrator is asked for by the session's own
    // password agent, never by INDEX, and a refusal is said.
    QList<QJsonObject> m_unmounted;
    QElapsedTimer m_unmountedAge;
    QString m_drivesWere;
    QString drivesNow() const {
        QString dev = qEnvironmentVariable("ZORIA_FILES_DEVDIR"), table = qEnvironmentVariable("ZORIA_FILES_MOUNTINFO");
        QFile f(table.isEmpty() ? QString("/proc/self/mountinfo") : table);
        QString mounts;
        if (f.open(QIODevice::ReadOnly)) {                          // only what is mounted where, not the numbers that change by themselves
            const QList<QByteArray> lines = f.readAll().split('\n');
            for (const QByteArray& line : lines) {
                QList<QByteArray> parts = line.split(' ');
                int dash = int(parts.indexOf("-"));
                if (parts.size() > 4 && dash > 0 && dash + 2 < parts.size()) mounts += parts[4] + ' ' + parts[dash + 1] + ' ' + parts[dash + 2] + '\n';
            }
        }
        QString servers;
        for (const Server& sv : mountedServers()) servers += sv.dir + ' ';
        return QDir(dev.isEmpty() ? QString("/dev/disk/by-uuid") : dev).entryList(QDir::AllEntries | QDir::System | QDir::NoDotAndDotDot).join(' ') + '\n' + mounts + servers;
    }
    // lsblk is asked beside the window, never waited for in it (a drive that is going away can keep it busy for
    // seconds); the list is drawn with the last answer and drawn again when a new one differs.
    QProcess* m_lsblk = nullptr;
    QList<QJsonObject> unmounted() {
        if ((m_unmountedAge.isValid() && m_unmountedAge.elapsed() < 4000) || m_lsblk) return m_unmounted;
        m_unmountedAge.start();
        if (QStandardPaths::findExecutable("lsblk").isEmpty()) { m_unmounted.clear(); return m_unmounted; }
        auto* p = m_lsblk = new QProcess(this);
        m_tools++;
        connect(p, &QProcess::finished, this, [this, p](int, QProcess::ExitStatus) {
            m_tools--;
            m_lsblk = nullptr;
            p->deleteLater();
            QList<QJsonObject> found;
            std::function<void(const QJsonArray&)> walk = [&](const QJsonArray& list) {
                for (const QJsonValue& v : list) {
                    QJsonObject d = v.toObject();
                    QString fs = d.value("fstype").toString(), type = d.value("type").toString();
                    bool plain = !fs.isEmpty() && fs != "swap" && fs != "crypto_LUKS" && fs != "LVM2_member" && fs != "linux_raid_member" && fs != "squashfs";
                    if (plain && (type == "part" || type == "disk") && d.value("mountpoint").isNull() && d.value("children").toArray().isEmpty()) found.append(d);
                    walk(d.value("children").toArray());
                }
            };
            walk(QJsonDocument::fromJson(p->readAllStandardOutput()).object().value("blockdevices").toArray());
            if (found == m_unmounted) return;
            m_unmounted = found;
            m_unmountedAge.start();
            populatePlaces();
        });
        connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) {
            if (e != QProcess::FailedToStart) return;
            m_tools--;
            m_lsblk = nullptr;
            p->deleteLater();
        });
        QTimer::singleShot(5000, p, [p] { if (p->state() != QProcess::NotRunning) p->kill(); });
        p->start("lsblk", {"-J", "-o", "PATH,LABEL,SIZE,MOUNTPOINT,TYPE,FSTYPE"});
        return m_unmounted;
    }
    void drive(const QStringList& args, std::function<void(bool, const QString&)> then) {
        if (QStandardPaths::findExecutable("udisksctl").isEmpty()) { m_statusLabel->setText("udisksctl is not here: drives cannot be mounted from INDEX"); return; }
        auto* p = new QProcess(this);
        m_tools++;
        p->setProcessChannelMode(QProcess::MergedChannels);
        connect(p, &QProcess::finished, this, [this, p, then](int code, QProcess::ExitStatus) {
            m_tools--;
            QString said = QString::fromUtf8(p->readAll()).trimmed().section('\n', -1);
            // a drive the system mounts itself (a line in fstab) asks for an administrator's say-so
            if (code != 0 && said.contains("NotAuthorized")) said = "an administrator's password is needed and none was given (the system mounts this drive itself)";
            m_unmountedAge.invalidate();
            fq::mountsChanged() = true;
            then(code == 0, said);
            populatePlaces();
            p->deleteLater();
        });
        // The session's password agent may ask (a drive the system mounted needs an administrator to unmount it). Only
        // with no one at the window (tests) is asking ruled out.
        p->start("udisksctl", m_unattended ? args + QStringList{"--no-user-interaction"} : args);
    }
    void mountDrive(const QString& device) {
        m_statusLabel->setText("Mounting " + device + "…");
        drive({"mount", "-b", device}, [this, device](bool ok, const QString& said) {
            m_statusLabel->setText(ok ? said : "Could not mount " + device + ": " + said);
            int at = int(said.indexOf(" at "));                      // "Mounted /dev/sdb1 at /run/media/you/NAME"
            QString where = ok && at > 0 ? said.mid(at + 4).trimmed() : QString();
            if (where.endsWith('.')) where.chop(1);
            if (QFileInfo(where).isDir()) navigateTo(where, true);
        });
    }
    // A drive the system mounts by itself, asked for: something looks at its place once (a helper, so that a drive
    // that does not answer holds no window), the system mounts it, and the window goes where it was asked to.
    void wakeDrive(const QString& mountPoint, const QString& then) {
        m_statusLabel->setText("Mounting " + mountPoint + "…");
        auto* p = new QProcess(this);
        m_tools++;
        connect(p, &QProcess::finished, this, [this, p, mountPoint, then](int, QProcess::ExitStatus) {
            m_tools--;
            p->deleteLater();
            m_unmountedAge.invalidate();
            fq::mountsChanged() = true;
            if (fq::awake(mountPoint) && QFileInfo(mountPoint).isDir()) { m_statusLabel->setText(mountPoint + " is mounted"); navigateTo(then, true); }
            else m_statusLabel->setText("Could not mount " + mountPoint + ": the system did not bring it (is the drive connected?)");
            populatePlaces();
        });
        QTimer::singleShot(15000, p, [p] { if (p->state() != QProcess::NotRunning) p->kill(); });
        QString stand = qEnvironmentVariable("ZORIA_FILES_WAKE");  // tests: a stand-in is told instead
        if (!stand.isEmpty()) p->start(stand, {mountPoint});
        else p->start(QCoreApplication::applicationFilePath(), {"--touch", mountPoint});
    }
    // every view that is inside a drive leaves it (both panes, every tab, what waits for a thumbnail, what is watched),
    // so that nothing of INDEX's holds the drive or looks at it again
    void leaveDrive(const QString& mountPoint) {
        auto inside = [&](const QString& path) { return path == mountPoint || path.startsWith(mountPoint + "/"); };
        m_thumbs.forget();
        if (m_watcher) for (const QString& d : m_watcher->directories()) if (inside(d)) m_watcher->removePath(d);
        QString home = QDir::homePath();
        for (int i = 0; i < 2; ++i) {
            if (!m_panes[i].tree) continue;
            withPane(i, [&] {
                for (int t = 0; t < m_tabs.size(); ++t)
                    if (t != m_tab && inside(m_tabs[t].path)) { m_tabs[t] = {home, {home}, 0}; m_tabBar->setTabText(t, tabLabel(home)); }
                QStringList kept;
                for (const QString& h : std::as_const(m_history)) if (!inside(h)) kept.append(h);
                bool was = inside(m_currentPath);
                m_history = kept;
                m_historyIndex = int(kept.size()) - 1;
                if (was) navigateTo(home, true);
                else keepTab();
            });
        }
        updateInfo();
    }
    void unmountDrive(const QString& mountPoint, bool powerOff) {
        if (!isDriveMount(mountPoint)) { m_statusLabel->setText(mountPoint + " is not a drive that can be unmounted from here"); return; }
        QString device = fq::mountOf(mountPoint).source;
        if (device.isEmpty()) return;
        bool systems = !fq::fstabSpec(mountPoint).isEmpty();        // the system mounts it itself: it comes back when opened
        leaveDrive(mountPoint);                                     // first out of it, then the unmounting, and only that
        drive({"unmount", "-b", device}, [this, device, mountPoint, powerOff, systems](bool ok, const QString& said) {
            if (!ok) { m_statusLabel->setText("Could not unmount " + device + ": " + said); return; }
            m_statusLabel->setText(systems ? "Unmounted " + mountPoint + ". The system mounts this drive by itself: it comes back when it is opened"
                                           : "Unmounted " + mountPoint);
            if (powerOff) drive({"power-off", "-b", device}, [this, device](bool off, const QString& what) {
                m_statusLabel->setText(off ? device + " is powered off and can be taken out. Plug it in again to use it"
                                           : "Unmounted, but not powered off: " + what);
            });
        });
    }
    bool isDriveMount(const QString& path) const {                  // by the table, without looking at the path
        if (path == "/" || !path.startsWith('/')) return false;
        fq::Mount m = fq::mountOf(path);
        return m.point == QDir::cleanPath(path) && m.type != "autofs" && m.source.startsWith("/dev/") && !isPlace(path);
    }

    // ------------------------------------------------------------------------------------------ tabs
    static QString tabLabel(const QString& path) {
        if (isTrashUri(path)) return "Trash";
        if (isRecentUri(path)) return "Recent";
        if (isSearchUri(path)) return "Search";
        if (isRavenUri(path)) return "RAVEN";
        QString name = QFileInfo(path).fileName();
        return name.isEmpty() ? QString("/") : name;
    }
    void keepTab() {                                                // the tab in front takes note of where its pane is
        if (m_tab < 0 || m_tab >= m_tabs.size()) return;
        m_tabs[m_tab] = {m_currentPath, m_history, m_historyIndex};
        m_tabBar->setTabText(m_tab, tabLabel(m_currentPath));
        m_tabBar->setTabToolTip(m_tab, m_currentPath);
    }
    void openTab(QString path) {                                     // by value: making the first pane active changes where the window is
        keepTab();
        Tab t{path, {path}, 0};
        m_tabs.append(t);
        m_switching = true;
        m_tabBar->addTab(tabLabel(path));
        m_switching = false;
        m_tabBar->setVisible(true);
        m_tabBar->setCurrentIndex(int(m_tabs.size()) - 1);
    }
    void switchTab(int i) {
        if (m_switching || i < 0 || i >= m_tabs.size() || i == m_tab) return;
        keepTab();
        m_tab = i;
        m_history = m_tabs[i].history;
        m_historyIndex = m_tabs[i].index;
        navigateTo(m_tabs[i].path, false);
    }
    void closeTab(int i) {
        if (m_tabs.size() < 2 || i < 0 || i >= m_tabs.size()) return;
        keepTab();
        m_switching = true;
        m_tabs.removeAt(i);
        m_tabBar->removeTab(i);
        m_switching = false;
        m_tab = -1;                                                 // whichever the bar shows now is taken up afresh
        switchTab(std::clamp(m_tabBar->currentIndex(), 0, int(m_tabs.size()) - 1));
        m_tabBar->setVisible(m_tabs.size() > 1);
    }
    QJsonArray tabsJson() const {
        QJsonArray out;
        for (int i = 0; i < m_tabs.size(); ++i) out.append(i == m_tab ? m_currentPath : m_tabs[i].path);
        return out;
    }

    void typePath() {
        m_pathEdit->setText(m_currentPath);
        m_pathStack->setCurrentIndex(1);
        m_pathEdit->setFocus();
        m_pathEdit->selectAll();
    }

    // the path as crumbs: Home first when the folder is under it, then one crumb a folder; the last is where you are
    QList<QPair<QString, QString>> crumbsFor(const QString& path) const {
        QList<QPair<QString, QString>> out;                        // label, where it leads
        if (isTrashUri(path)) { out.append(QPair<QString, QString>("Trash", "trash:///")); return out; }
        if (isRecentUri(path)) { out.append(QPair<QString, QString>("Recent", "recent:///")); return out; }
        if (isSearchUri(path)) {
            for (const auto& c : crumbsFor(m_searchRoot)) out.append(c);
            out.append(QPair<QString, QString>("“" + m_searchText + "”", path));
            return out;
        }
        if (isRavenUri(path)) {
            out.append(QPair<QString, QString>("RAVEN", QString()));
            out.append(QPair<QString, QString>(ravenPeer(path).value("name").toString(), path));
            return out;
        }
        QString home = QDir(QDir::homePath()).canonicalPath(), rest = path, at;
        if (path == home || path.startsWith(home + "/")) { out.append(QPair<QString, QString>("Home", home)); rest = path.mid(home.size()); at = home; }
        else out.append(QPair<QString, QString>("/", "/"));
        for (const QString& part : rest.split('/', Qt::SkipEmptyParts)) {
            at += "/" + part;
            out.append(QPair<QString, QString>(part, at));
        }
        return out;
    }
    void rebuildCrumbs() {
        auto* lay = static_cast<QHBoxLayout*>(m_crumbs->layout());
        while (QLayoutItem* it = lay->takeAt(0)) { if (it->widget()) { it->widget()->hide(); it->widget()->deleteLater(); } delete it; }
        auto crumbs = crumbsFor(m_currentPath);
        int first = std::max(0, int(crumbs.size()) - 5);           // a long way down: the last five, the rest behind "…"
        if (first > 0) {
            auto* more = new QToolButton(m_crumbs);
            more->setObjectName("fmCrumb");
            more->setText("…");
            more->setToolTip(crumbs[first - 1].second);
            more->setCursor(Qt::ArrowCursor);
            connect(more, &QToolButton::clicked, this, [this, to = crumbs[first - 1].second] { navigateTo(to, true); });
            lay->addWidget(more);
        }
        for (int i = first; i < crumbs.size(); ++i) {
            if (i > first || first > 0) {
                auto* sep = new QLabel("›", m_crumbs);
                sep->setObjectName("fmCrumbSep");
                lay->addWidget(sep);
            }
            bool last = i == crumbs.size() - 1;
            auto* b = new QToolButton(m_crumbs);
            b->setObjectName(last ? "fmCrumbLast" : "fmCrumb");
            b->setText(crumbs[i].first);
            b->setCursor(Qt::ArrowCursor);
            b->setFocusPolicy(Qt::NoFocus);
            if (i == 0 && crumbs[i].first == "Home") {             // the house before Home, a picture of its own
                auto* house = new QLabel(m_crumbs);
                house->setObjectName("fmCrumbSep");
                house->setPixmap(glyph("home", QColor(last ? m_theme.fg : m_theme.fgDim), px(15)).pixmap(px(15), px(15)));
                house->setContentsMargins(px(6), 0, 0, 0);
                lay->addWidget(house);
            }
            QString to = crumbs[i].second;
            if (!to.isEmpty() && !last) connect(b, &QToolButton::clicked, this, [this, to] { navigateTo(to, true); });
            lay->addWidget(b);
        }
        lay->addStretch(1);
        m_pathStack->setCurrentIndex(0);
    }
    QJsonArray crumbsJson() const {
        QJsonArray out;
        for (const auto& c : crumbsFor(m_currentPath)) out.append(QJsonObject{{"label", c.first}, {"path", c.second}});
        return out;
    }
    void paintGlyphs() {
        QColor ink(m_theme.fg);
        int size = px(16);
        m_backBtn->setIcon(glyph("back", ink, size));
        m_fwdBtn->setIcon(glyph("forward", ink, size));
        m_upBtn->setIcon(glyph("up", ink, size));
        m_filterBtn->setIcon(glyph("search", ink, size));
        m_newDirBtn->setIcon(glyph("new-folder", ink, size));
        m_viewBtn->setIcon(glyph(m_view == IconsView ? "grid" : m_view == CompactView ? "compact" : m_view == TreeView ? "branches" : "list", ink, size));
        m_viewBtn->setToolTip("List, icons or compact (Ctrl+1, 2, 3)");
        m_hiddenBtn->setIcon(glyph(m_showHidden ? "eye" : "eye-off", ink, size));
        m_undoBtn->setIcon(glyph("undo", ink, size));
        m_holdBtn->setIcon(glyph("hold", ink, size));
        m_splitBtn->setIcon(glyph("split", ink, size));
        m_infoBtn->setIcon(glyph("info", ink, size));
        for (auto* b : {m_backBtn, m_fwdBtn, m_upBtn, m_undoBtn, m_holdBtn, m_filterBtn, m_newDirBtn, m_splitBtn, m_infoBtn, m_viewBtn, m_hiddenBtn}) b->setIconSize(QSize(size, size));
    }

    void goUp() {
        if (!isPlainFolder(m_currentPath)) { navigateTo(QDir::homePath(), true); return; }
        QDir d(m_currentPath);
        if (d.cdUp()) navigateTo(d.absolutePath(), true);
    }

    // ------------------------------------------------------------------------------------------ slow places
    // A folder on a server (or any mount that answers over a network) is read beside the window: the window says
    // "Reading…" and stays yours meanwhile, and a server that does not answer freezes nothing. A folder seen before
    // shows what it held at once and is corrected when the new reading differs. There, nothing looks into a file to
    // tell its kind (the name says it), folders are not counted, and a folder's own icon is not looked for.
    // ZORIA_FILES_SLOW (tests) names folders to treat so, and ZORIA_FILES_SLOW_MS how long a reading takes.
    static inline std::mutex s_gate;
    static inline bool s_open = true;
    bool m_slowHere = false, m_delivering = false;
    QHash<QString, QFileInfoList> m_listed;
    QStringList m_listedOrder;
    QSet<QString> m_listing;
    QHash<QString, QString> m_listSelect;
    bool slowPlace(const QString& path) const {
        if (onNetwork(path)) return true;
        for (const QString& told : qEnvironmentVariable("ZORIA_FILES_SLOW").split(':', Qt::SkipEmptyParts))
            if (path == told || path.startsWith(told + "/")) return true;
        static const QStringList kinds = {"nfs", "nfs4", "cifs", "smb3", "davfs", "fuse.sshfs", "fuse.rclone", "fuse.gvfsd-fuse", "fuse.kio-fuse", "9p"};
        return kinds.contains(fq::mountOf(path).type);
    }
    QMimeType mimeOf(const QFileInfo& fi) const {
        return m_slowHere ? m_mimes.mimeTypeForFile(fi.fileName(), QMimeDatabase::MatchExtension) : m_mimes.mimeTypeForFile(fi);
    }
    void readBeside(const QString& path, QDir::Filters flags, const QString& key) {
        if (m_listing.contains(key)) return;
        m_listing.insert(key);
        QPointer<FileManagerWindow> window(this);
        int wait = qEnvironmentVariable("ZORIA_FILES_SLOW_MS").toInt();
        std::thread([window, path, flags, key, wait] {
            if (wait > 0) QThread::msleep(wait);
            QFileInfoList list = QDir(path).entryInfoList(flags, QDir::NoSort);
            for (const QFileInfo& fi : std::as_const(list)) { fi.size(); fi.isDir(); fi.isSymLink(); fi.lastModified(); }   // asked here, remembered by each
            // The window may have gone meanwhile (closed while a server had not answered yet), and the program with it:
            // handing over and going are never at the same moment, and after the going nothing is touched.
            std::lock_guard<std::mutex> hand(s_gate);
            if (!s_open || !QCoreApplication::instance()) return;
            QMetaObject::invokeMethod(QCoreApplication::instance(), [window, key, path, list] { if (window) window->listed(key, path, list); }, Qt::QueuedConnection);
        }).detach();
    }
    static bool sameListing(const QFileInfoList& a, const QFileInfoList& b) {
        if (a.size() != b.size()) return false;
        for (int i = 0; i < a.size(); ++i)
            if (a[i].fileName() != b[i].fileName() || a[i].size() != b[i].size() || a[i].lastModified() != b[i].lastModified()) return false;
        return true;
    }
    void listed(const QString& key, const QString& path, const QFileInfoList& list) {
        m_listing.remove(key);
        bool same = m_listed.contains(key) && sameListing(m_listed.value(key), list);
        m_listed.insert(key, list);
        m_listedOrder.removeAll(key);
        m_listedOrder.append(key);
        while (m_listedOrder.size() > 8) m_listed.remove(m_listedOrder.takeFirst());
        if (same) return;
        m_delivering = true;
        QString select = m_listSelect.take(key);
        for (int i = 0; i < 2; ++i) {
            if (!m_panes[i].tree || (i != m_active && !m_split)) continue;
            if ((i == m_active ? m_currentPath : m_panes[i].path) != path) continue;
            withPane(i, [this, select] { if (select.isEmpty()) refreshKeeping(); else refresh(select); });
        }
        m_delivering = false;
        updateStatus();
    }

    void refresh(const QString& selectPath = QString()) {
        fillViews(selectPath);
        if (!selectPath.isEmpty() && inSpace()) m_panes[m_active].space->select({selectPath});
    }
    void fillViews(const QString& selectPath) {
        m_tree->header()->setSectionsClickable(true);
        m_tree->clear();
        m_grid->clear();

        m_panes[m_active].thumbRows.clear();
        m_tree->header()->setSectionsClickable(true);
        if (isRavenUri(m_currentPath)) { showRaven(); noteEmpty(); return; }
        if (isSearchUri(m_currentPath)) { showSearch(); noteEmpty(); return; }
        if (isRecentUri(m_currentPath)) { showRecent(); applyFilter(); noteEmpty(); return; }
        const bool inTrash = isTrashUri(m_currentPath);
        QString dirPath = inTrash ? trashFilesDir() : m_currentPath;
        if (inTrash) QDir().mkpath(dirPath);
        m_tree->setHeaderLabels(inTrash ? QStringList{"Name", "Size", "Deleted", "Original Location"}
                                        : QStringList{"Name", "Size", "Modified", "Type"});

        QDir dir(dirPath);
        QDir::Filters flags = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System;
        if (m_showHidden) flags |= QDir::Hidden;
        QFileInfoList list;
        m_slowHere = !inTrash && slowPlace(dirPath);
        if (m_slowHere) {                                           // read beside the window; shown when it has come
            QString key = dirPath + (m_showHidden ? "\n." : "");
            bool have = m_listed.contains(key);
            if (have) list = m_listed.value(key);                   // what it held a moment ago, at once; the new reading follows
            if (!m_delivering) readBeside(dirPath, flags, key);
            if (!have) {
                if (!selectPath.isEmpty()) m_listSelect.insert(key, selectPath);
                Pane& pane = m_panes[m_active];
                pane.empty->setText("Reading " + tabLabel(dirPath) + "…");
                pane.empty->setGeometry(pane.stack->rect());
                pane.empty->setVisible(true);
                pane.empty->raise();
                m_counts = "Reading…";
                updateStatus();
                return;
            }
        } else list = dir.entryInfoList(flags, QDir::NoSort);
        QHash<QString, fq::TrashPlace> trashOf;                     // the Trash view shows every drive's Trash as one
        if (inTrash) {
            list.clear();
            for (const fq::TrashPlace& place : fq::allTrashes())
                for (const QFileInfo& fi : QDir(place.files).entryInfoList(flags | QDir::Hidden, QDir::NoSort)) { list.append(fi); trashOf.insert(fi.absoluteFilePath(), place); }
        }
        if (!m_chooseKind.isEmpty())                                // choosing: only what can be chosen, and the folders to go through
            list.erase(std::remove_if(list.begin(), list.end(), [this](const QFileInfo& fi) { return !fi.isDir() && !choosable(fi.absoluteFilePath()); }), list.end());
        sortEntries(list);
        groupEntries(list);
        QString lastGroup;
        bool grouped = m_group != "none" && !inTrash;
        int column = m_sortKey == "size" ? 1 : m_sortKey == "date" ? 2 : m_sortKey == "type" ? 3 : 0;
        m_tree->header()->setSortIndicator(column, m_sortDown ? Qt::DescendingOrder : Qt::AscendingOrder);
        // which column orders the list, and which way, is said in the heading itself (a click on a heading orders by it,
        // a second click turns it round)
        m_tree->headerItem()->setText(column, m_tree->headerItem()->text(column) + (m_sortDown ? "  ↓" : "  ↑"));
        for (int c = 0; c < 4; ++c) m_tree->headerItem()->setToolTip(c, c == column ? "Click to turn the order round" : "Click to order by this");

        int dirsCount = 0, filesCount = 0;
        QTreeWidgetItem* toSelectTree = nullptr;
        QListWidgetItem* toSelectGrid = nullptr;

        for (const QFileInfo& fi : list) {
            QString abs = fi.absoluteFilePath();
            bool isDir = fi.isDir() && !fi.isSymLink();
            if (isDir) dirsCount++; else filesCount++;
            if (grouped && groupOf(fi) != lastGroup) {              // a new group: its name on a row of its own
                lastGroup = groupOf(fi);
                auto* head = new EntryItem(m_tree);
                head->setText(0, lastGroup);
                head->setFlags(Qt::NoItemFlags);
                head->setFirstColumnSpanned(true);
                QFont f = head->font(0);
                f.setBold(true);
                head->setFont(0, f);
                head->setForeground(0, QColor(m_theme.fgDim));
                head->setData(0, RoleGroup, true);
            }

            QIcon icon = iconFor(fi, isDir);

            QString col2 = friendlyDate(fi.lastModified());
            QString col3 = isDir ? "Folder" : mimeOf(fi).comment();
            QString origPath, infoPath;

            if (inTrash) {
                const fq::TrashPlace place = trashOf.value(abs);
                infoPath = place.info + "/" + fi.fileName() + ".trashinfo";
                QFile tf(infoPath);
                if (tf.open(QIODevice::ReadOnly)) {
                    for (const QByteArray& line : tf.readAll().split('\n')) {
                        if (line.startsWith("Path=")) {
                            origPath = QUrl::fromPercentEncoding(line.mid(5).trimmed());
                            if (!origPath.startsWith('/') && !place.top.isEmpty()) origPath = place.top + "/" + origPath;   // from the drive's top
                        }
                        else if (line.startsWith("DeletionDate=")) col2 = QString::fromUtf8(line.mid(13).trimmed()).replace('T', ' ');
                    }
                }
                col3 = origPath.isEmpty() ? QString("Trashed item") : origPath;
            }

            auto* tit = new EntryItem(m_tree);
            tit->setData(0, RoleSize, isDir ? qint64(-1) : fi.size());
            tit->setIcon(0, icon);
            tit->setText(0, fi.fileName());
            tit->setText(1, isDir ? (m_slowHere ? QString() : folderCount(abs)) : formatSize(fi.size()));
            tit->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
            tit->setForeground(1, QColor(m_theme.fgDim));
            tit->setForeground(2, QColor(m_theme.fgDim));
            tit->setForeground(3, QColor(m_theme.fgDim));
            tit->setText(2, col2);
            tit->setText(3, col3);
            tit->setData(0, RolePath, abs);
            tit->setData(0, RoleIsDir, isDir);
            tit->setData(0, RoleTrashOrig, origPath);
            tit->setData(0, RoleTrashInfo, infoPath);

            auto* git = new QListWidgetItem(icon, fi.fileName(), m_grid);
            git->setData(RolePath, abs);
            git->setData(RoleIsDir, isDir);
            git->setData(RoleTrashOrig, origPath);
            git->setData(RoleTrashInfo, infoPath);
            git->setToolTip(fi.fileName());

            if (!inTrash && !isDir && (!m_slowHere || thumbs::likelyByName(fi.fileName()))) wantThumb(abs, tit, git);
            if (!selectPath.isEmpty() && abs == selectPath) {
                toSelectTree = tit;
                toSelectGrid = git;
            }
        }

        applyFilter();

        if (toSelectTree) {
            m_tree->setCurrentItem(toSelectTree);
            m_tree->scrollToItem(toSelectTree, QAbstractItemView::PositionAtCenter);
        } else {
            for (int i = 0; i < m_tree->topLevelItemCount(); ++i)   // the first row that is a file, not a group's name
                if (!m_tree->topLevelItem(i)->data(0, RoleGroup).toBool()) { m_tree->setCurrentItem(m_tree->topLevelItem(i)); break; }
        }
        if (toSelectGrid) {
            m_grid->setCurrentItem(toSelectGrid);
            m_grid->scrollToItem(toSelectGrid, QAbstractItemView::PositionAtCenter);
        } else if (m_grid->count() > 0) {
            m_grid->setCurrentItem(m_grid->item(0));
        }

        m_counts = QString("%1 %2, %3 %4").arg(dirsCount).arg(dirsCount == 1 ? "folder" : "folders").arg(filesCount).arg(filesCount == 1 ? "file" : "files");
        updateStatus();
        noteEmpty();
        wantOnlyShown();
    }

    // one of RAVEN's computers: nothing to list there, so the view is what RAVEN is sending and receiving, its own queue
    void showRaven() {
        QString who = ravenPeer(m_currentPath).value("name").toString();
        m_tree->setHeaderLabels({"Transfer", "Size", "State", "Way"});
        const QJsonArray transfers = m_raven.value("transfers").toArray();
        for (int i = int(transfers.size()) - 1; i >= 0; --i) {
            QJsonObject t = transfers[i].toObject();
            bool out = t.value("way").toString() == "out";
            QString label = t.value("label").toString();
            if (label.isEmpty()) label = out ? "Sending…" : "Receiving…";
            qint64 total = qint64(t.value("total").toDouble()), done = qint64(t.value("done").toDouble());
            QString state = t.value("state").toString();
            if (state == "going") state = total > 0 ? QString("%1%").arg(done * 100 / total) : QString("Waiting");
            else if (state == "failed") state = "Failed" + (t.value("text").toString().isEmpty() ? QString() : ": " + t.value("text").toString());
            else state = "Done";
            QString path = t.value("paths").toArray().first().toString();
            QIcon icon = resolveIcon(out ? "document-send" : "document-save", "document");
            auto* tit = new EntryItem(m_tree);
            tit->setIcon(0, icon);
            tit->setText(0, label);
            tit->setText(1, total > 0 ? formatSize(total) : QString());
            tit->setText(2, state);
            tit->setText(3, out ? "Sent" : "Received");
            tit->setData(0, RolePath, path);
            tit->setData(0, RoleIsDir, false);
            tit->setData(0, RoleSize, total);
            for (int c = 1; c < 4; ++c) tit->setForeground(c, QColor(m_theme.fgDim));
            auto* git = new QListWidgetItem(icon, label, m_grid);
            git->setData(RolePath, path);
            git->setData(RoleIsDir, false);
        }
        m_counts = who.isEmpty() ? QString("This computer is not on the network any more")
                                 : QString("Drop files here, or paste them, to send them to %1").arg(who);
        updateStatus();
    }

    // nothing to list: say what kind of nothing
    void noteEmpty() {
        Pane& pane = m_panes[m_active];
        showSpace();
        if (m_view == CompactView) sizeViews();                     // the columns fit this folder's names
        bool none = m_tree->topLevelItemCount() == 0;
        QString text;
        if (none) text = isTrashUri(m_currentPath) ? "The Trash is empty" : isRecentUri(m_currentPath) ? "Nothing opened lately"
                       : isSearchUri(m_currentPath) ? (searching() ? "Looking…" : "Nothing found with “" + m_searchText + "” in its name")
                       : isRavenUri(m_currentPath) ? "Nothing sent or received yet\nDrop files here to send them"
                       : !QFileInfo(m_currentPath).isReadable() ? "This folder cannot be read" : "This folder is empty";
        pane.empty->setText(text);
        pane.empty->setGeometry(pane.stack->rect());
        pane.empty->setVisible(none);
        if (none) pane.empty->raise();
    }

    static QString friendlyDate(const QDateTime& when) {
        QDate day = when.date(), today = QDate::currentDate();
        if (day == today) return "Today " + when.toString("HH:mm");
        if (day == today.addDays(-1)) return "Yesterday " + when.toString("HH:mm");
        return when.toString(day.year() == today.year() ? "d MMM HH:mm" : "d MMM yyyy");
    }
    static QString folderCount(const QString& path) {
        QDir d(path);
        if (!d.isReadable()) return QString();
        int n = int(d.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System).size());
        return n == 1 ? QString("1 item") : QString("%1 items").arg(n);
    }
    // the status line: what the folder holds, or what is selected; the free space at the right
    void setInfo(bool on) {
        m_info->setVisible(on);
        m_infoBtn->setChecked(on);
        m_prefs.insert("info", on);
        savePrefs();
        updateInfo();
    }
    // the panel: the one thing selected (or the folder shown, or how many are selected), its picture and what it is
    void updateInfo() {
        if (!m_info || m_info->isHidden()) return;
        auto sel = selectedEntries();
        QString path = sel.size() == 1 ? sel.first().path : isPlainFolder(m_currentPath) ? m_currentPath : QString();
        m_infoWall->setVisible(sel.size() == 1 && !sel.first().isDir && hasScript("index-wallpaper.sh") && isPicture(sel.first().path));
        QStringList lines;
        QPixmap pic;
        int edge = px(160);
        if (sel.size() > 1) {
            qint64 sum = 0;
            int folders = 0;
            for (const auto& e : sel) { if (e.isDir) folders++; else sum += QFileInfo(e.path).size(); }
            m_infoName->setText(QString("%1 selected").arg(sel.size()));
            lines << (folders ? QString("%1 folders, %2 files").arg(folders).arg(sel.size() - folders) : QString("%1 files").arg(sel.size()));
            if (sum > 0) lines << formatSize(sum) + (folders ? " in the files" : "");
            pic = QIcon::fromTheme("document-multiple", QIcon::fromTheme("folder")).pixmap(px(96), px(96));
        } else if (path.isEmpty() || !fq::there(path)) {
            m_infoName->setText(tabLabel(m_currentPath));
            lines << m_counts;
        } else {
            QFileInfo fi(path);
            QJsonObject o = propertiesOf(path, false);
            m_infoName->setText(fi.fileName().isEmpty() ? QString("/") : fi.fileName());
            lines << o.value("kind").toString();
            if (o.contains("size")) lines << formatSize(qint64(o.value("size").toDouble()));
            else lines << folderCount(path);
            lines << "Modified " + o.value("modified").toString();
            if (o.contains("created")) lines << "Created " + o.value("created").toString();
            lines << o.value("permissions").toString() + "  " + o.value("owner").toString();
            lines << fi.absolutePath();
            QImage thumb = thumbs::kindOf(fi) == thumbs::Kind::None ? QImage() : thumbs::Maker::cached(path);
            if (!thumb.isNull()) pic = QPixmap::fromImage(thumb).scaled(edge, edge, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            else pic = iconFor(fi, fi.isDir() && !fi.isSymLink()).pixmap(px(96), px(96));
        }
        m_infoPic->setPixmap(pic);
        m_infoPic->setFixedHeight(pic.isNull() ? 0 : edge);
        m_infoText->setText(lines.join('\n'));
    }

    void updateStatus() {
        updateInfo();
        updateChooseBar();
        auto sel = selectedEntries();
        QString text = m_counts;
        if (sel.size() == 1) {
            QFileInfo fi(sel.first().path);
            text = fi.fileName() + (sel.first().isDir ? QString() : "  ·  " + formatSize(fi.size()));
        } else if (sel.size() > 1) {
            qint64 sum = 0;
            bool folders = false;
            for (const auto& e : sel) { if (e.isDir) folders = true; else sum += QFileInfo(e.path).size(); }
            text = QString("%1 selected").arg(sel.size()) + (folders ? QString() : "  ·  " + formatSize(sum));
        }
        m_statusLabel->setText(text);
        if (isRavenUri(m_currentPath) || (isVirtualList(m_currentPath) && selectedEntries().isEmpty())) { m_statusLabel->setText(m_counts); m_freeLabel->clear(); return; }
        QStorageInfo vol(isTrashUri(m_currentPath) ? trashFilesDir() : m_currentPath);
        m_freeLabel->setText(vol.isValid() ? formatSize(vol.bytesAvailable()) + " free" : QString());
    }

    void applyFilter() {
        QString q = m_filterEdit->text().trimmed().toLower();
        if (m_panes[m_active].space) m_panes[m_active].space->setFilter(q);
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
            auto* it = m_tree->topLevelItem(i);
            it->setHidden(!q.isEmpty() && (it->data(0, RoleGroup).toBool() || !it->text(0).toLower().contains(q)));
        }
        for (int i = 0; i < m_grid->count(); ++i) {
            auto* it = m_grid->item(i);
            it->setHidden(!q.isEmpty() && !it->text().toLower().contains(q));
        }
    }

    struct SelectedEntry {
        QString path;
        bool isDir = false;
        QString trashOrig;
        QString trashInfo;
    };

    QList<SelectedEntry> selectedEntries() const {
        QList<SelectedEntry> out;
        if (inSpace()) {
            const auto* space = m_panes[m_active].space;
            for (const QString& p : space->chosen()) out.append({p, space->isDir(p), QString(), QString()});
        } else if (m_gridMode) {
            for (auto* it : m_grid->selectedItems())
                out.append({it->data(RolePath).toString(), it->data(RoleIsDir).toBool(),
                            it->data(RoleTrashOrig).toString(), it->data(RoleTrashInfo).toString()});
        } else {
            for (auto* it : m_tree->selectedItems())
                out.append({it->data(0, RolePath).toString(), it->data(0, RoleIsDir).toBool(),
                            it->data(0, RoleTrashOrig).toString(), it->data(0, RoleTrashInfo).toString()});
        }
        return out;
    }

    // every row, none, the other ones, or the ones whose names fit a pattern (*.jpg, report*)
    void selectWhere(const std::function<bool(const QString& name, bool selected)>& want) {
        if (inSpace()) { m_panes[m_active].space->selectWhere(want); updateStatus(); return; }
        selectRows([&](QTreeWidgetItem* it) { return !it->isHidden() && want(it->text(0), it->isSelected()); },
                   [&](QListWidgetItem* it) { return !it->isHidden() && want(it->text(), it->isSelected()); });
    }
    // the selection of both views, made in one go: row by row the window would count all of it anew at each one, and a
    // folder of a few thousand files stood still for half a minute
    void selectRows(const std::function<bool(QTreeWidgetItem*)>& inTree, const std::function<bool(QListWidgetItem*)>& inGrid) {
        auto apply = [](QAbstractItemView* view, int rows, const std::function<bool(int)>& wanted) {
            const QAbstractItemModel* model = view->model();
            const int lastColumn = std::max(0, model->columnCount() - 1);
            QItemSelection all;
            for (int i = 0; i < rows; ++i) {
                if (!wanted(i)) continue;
                int from = i;
                while (i + 1 < rows && wanted(i + 1)) ++i;
                all.append(QItemSelectionRange(model->index(from, 0), model->index(i, lastColumn)));
            }
            const QSignalBlocker quiet(view);
            view->selectionModel()->select(all, QItemSelectionModel::ClearAndSelect);
            view->viewport()->update();
        };
        apply(m_tree, m_tree->topLevelItemCount(), [&](int i) { auto* it = m_tree->topLevelItem(i); return !it->data(0, RoleGroup).toBool() && inTree(it); });
        apply(m_grid, m_grid->count(), [&](int i) { return inGrid(m_grid->item(i)); });
        updateStatus();
    }
    void selectByPattern() {
        bool ok = false;
        QString pattern = askText("Select", "Names like (* for anything, ? for one letter):", "*", &ok).trimmed();
        if (!ok || pattern.isEmpty()) return;
        QRegularExpression re(QRegularExpression::wildcardToRegularExpression(pattern), QRegularExpression::CaseInsensitiveOption);
        selectWhere([&](const QString& name, bool) { return re.match(name).hasMatch(); });
    }

    QStringList selectedPaths() const {
        QStringList out;
        for (const auto& e : selectedEntries()) out.append(e.path);
        return out;
    }

    void activateSelected() {
        auto sel = selectedEntries();
        if (sel.isEmpty()) return;
        const auto& first = sel.first();
        if (isTrashUri(m_currentPath)) return;
        if (isRavenUri(m_currentPath)) {                            // a finished transfer: the file itself
            if (QFileInfo::exists(first.path)) QProcess::startDetached("xdg-open", {first.path});
            return;
        }
        if (first.isDir) {
            navigateTo(first.path, true);
            return;
        }
        if (!m_chooseKind.isEmpty()) { if (choosable(first.path) || m_chooseKind == "save") chooseNow(first.path); return; }
        noteOpened(first.path);
        if (m_unattended) return;                                   // no one at the window: nothing is started
        QString chosen = defaultAppId(m_mimes.mimeTypeForFile(first.path).name());   // the program you chose for this kind
        if (!chosen.isEmpty())
            for (const App& a : apps())
                if (a.id == chosen) { launch(a, {first.path}); return; }
        if (isArchiveName(first.path) && !QStandardPaths::findExecutable("ark").isEmpty()) {
            QProcess::startDetached("ark", {first.path});
            return;
        }
        QProcess::startDetached("xdg-open", {first.path});
    }

    // the row the pointer is on in the active pane's view, or nothing
    QString hoveredPath() const {
        if (inSpace()) return m_panes[m_active].space->entryAt(m_panes[m_active].space->viewport()->mapFromGlobal(QCursor::pos()));
        if (m_gridMode) {
            QPoint at = m_grid->viewport()->mapFromGlobal(QCursor::pos());
            auto* it = m_grid->viewport()->rect().contains(at) ? m_grid->itemAt(at) : nullptr;
            return it ? it->data(RolePath).toString() : QString();
        }
        QPoint at = m_tree->viewport()->mapFromGlobal(QCursor::pos());
        auto* it = m_tree->viewport()->rect().contains(at) ? m_tree->itemAt(at) : nullptr;
        return it ? it->data(0, RolePath).toString() : QString();
    }
    // the quick look of one file: the one pointed at when there is one, else the one selected; nothing is selected by it
    void triggerQuickLook(const QString& pointedAt = QString()) {
        auto paths = selectedPaths();
        QString path = !pointedAt.isEmpty() ? pointedAt : paths.value(0);
        if (path.isEmpty() || !QFileInfo::exists(path)) return;
        runTool("quicklook.sh", {path});
    }

    void createFolder() {
        if (!isPlainFolder(m_currentPath)) return;
        bool ok = false;
        QString name = askText("New Folder", "Folder name:", "New Folder", &ok).trimmed();
        if (!ok || name.isEmpty() || name.contains('/')) return;
        QString dst = uniqueSibling(m_currentPath, name);
        if (name == "." || name == ".." || !QDir().mkdir(dst)) { tell("New Folder", "The folder could not be made here."); return; }
        refresh(dst);
        canUndo("New folder " + QFileInfo(dst).fileName(), [this, dst] { trashForUndo({dst}); });
    }

    static QString templatesDir() {
        QString dir = QStandardPaths::writableLocation(QStandardPaths::TemplatesLocation);
        return dir.isEmpty() ? QDir::homePath() + "/Templates" : dir;
    }
    // a new file from a template (a file to copy, or a built-in one's text), under a name that is free
    void createFrom(const QString& templateFile, const QString& name, const QByteArray& text, bool program) {
        if (!isPlainFolder(m_currentPath)) return;
        if (!templateFile.isEmpty()) {                              // a file to copy: a job like any copy, a taken name gets a number
            enqueue(fq::Kind::Copy, {templateFile}, m_currentPath, {}, fq::Policy::KeepBoth);
            return;
        }
        QString dst = uniqueSibling(m_currentPath, name);
        QFile f(dst);
        bool ok = f.open(QIODevice::WriteOnly | QIODevice::NewOnly) && f.write(text) == text.size();
        f.close();
        if (ok && program) QFile::setPermissions(dst, QFile::permissions(dst) | QFile::ExeOwner | QFile::ExeGroup | QFile::ExeOther);
        if (!ok) { tell("New File", "The file could not be made here."); return; }
        refresh(dst);
        canUndo("New file " + QFileInfo(dst).fileName(), [this, dst] { trashForUndo({dst}); });
    }

    // an empty file under a name that is free (a taken name gets a number: nothing is written over)
    void createFile() {
        if (!isPlainFolder(m_currentPath)) return;
        bool ok = false;
        QString name = askText("New File", "File name:", "New File.txt", &ok, true).trimmed();
        if (!ok || name.isEmpty() || name.contains('/')) return;
        if (name == "." || name == "..") { tell("New File", "The file could not be made here."); return; }
        QString dst = uniqueSibling(m_currentPath, name);
        QFile f(dst);
        if (f.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
            f.close();
            refresh(dst);
            canUndo("New file " + QFileInfo(dst).fileName(), [this, dst] { trashForUndo({dst}); });
        }
        else tell("New File", "The file could not be made here.");
    }

    void renameSelected() {
        if (!isPlainFolder(m_currentPath)) return;
        auto sel = selectedEntries();
        if (sel.isEmpty()) return;
        QFileInfo fi(sel.first().path);
        bool ok = false;
        QString next = askText("Rename", "New name:", fi.fileName(), &ok, !fi.isDir()).trimmed();
        if (!ok || next.isEmpty() || next == fi.fileName() || next.contains('/')) return;
        QString dst = fi.dir().filePath(next);
        if (fq::there(dst)) {
            tell("Rename", "That name is taken here.");
            return;
        }
        QString was = fi.absoluteFilePath();
        if (!fq::moveTo(was, dst)) { tell("Rename", "It could not be renamed: " + QString::fromLocal8Bit(strerror(errno)) + "."); return; }
        refresh(dst);
        canUndo("Rename " + fi.fileName(), [this, was, dst] {
            if (fq::there(was)) { tell("Undo", "The old name is taken again."); return; }
            if (fq::moveTo(dst, was)) refresh(was);
        });
    }

    // Several at once: one pattern for all. "#" becomes the number (as many digits as there are #), "{name}" the old
    // name without its ending; the ending stays. Nothing is renamed unless every new name is free.
    QList<QPair<QString, QString>> renamePlan(const QStringList& paths, QString pattern, QString* why) const {
        QList<QPair<QString, QString>> plan;
        if (pattern.contains('/') || pattern.trimmed().isEmpty()) { *why = "A name cannot be empty or hold a slash."; return {}; }
        if (!pattern.contains('#') && !pattern.contains("{name}")) pattern += " #";
        int digits = int(pattern.count('#'));
        int hash = int(pattern.indexOf('#'));
        QSet<QString> targets, moving;
        for (const QString& p : paths) moving.insert(p);
        for (int i = 0; i < paths.size(); ++i) {
            QFileInfo fi(paths[i]);
            QString base = fi.fileName();
            int dot = fi.isDir() ? -1 : int(base.lastIndexOf('.'));
            QString stem = dot > 0 ? base.left(dot) : base, ext = dot > 0 ? base.mid(dot) : QString();
            QString name = pattern;
            if (digits) name = name.left(hash) + QString::number(i + 1).rightJustified(digits, '0') + QString(name.mid(hash)).remove('#');
            name.replace("{name}", stem);
            QString to = fi.dir().filePath(name + ext);
            if (QFile::encodeName(name + ext).size() > fq::NameMax) { *why = "The name would be too long."; return {}; }
            if (name + ext == "." || name + ext == "..") { *why = "That is not a name a file can have."; return {}; }
            if (targets.contains(to)) { *why = "Two of them would get the name " + name + ext + "."; return {}; }
            if (fq::there(to) && !moving.contains(to)) { *why = name + ext + " is taken here."; return {}; }
            targets.insert(to);
            plan.append({paths[i], to});
        }
        return plan;
    }
    bool applyRenames(const QList<QPair<QString, QString>>& plan) {
        // By way of names no one has, so two files can swap names. When one of them will not go, all go back: none may
        // be left under the hidden name in between.
        QList<QPair<QString, QString>> parked;
        for (int i = 0; i < plan.size(); ++i) {
            if (plan[i].first == plan[i].second) continue;
            QString park = uniqueSibling(QFileInfo(plan[i].first).absolutePath(), QString(".zoria-rename-%1-%2").arg(getpid()).arg(i));
            if (!fq::moveTo(plan[i].first, park)) { for (const auto& p : parked) fq::moveTo(p.first, p.second); return false; }
            parked.append({park, plan[i].first});
        }
        int n = 0;
        for (int i = 0; i < plan.size(); ++i) {
            if (plan[i].first == plan[i].second) continue;
            if (!fq::moveTo(parked[n].first, plan[i].second)) {
                for (int k = 0, m = 0; k < i; ++k) if (plan[k].first != plan[k].second) fq::moveTo(plan[k].second, parked[m++].first);
                for (const auto& p : parked) fq::moveTo(p.first, p.second);
                return false;
            }
            n++;
        }
        return true;
    }
    void renameMany() {
        if (!isPlainFolder(m_currentPath)) return;
        QStringList paths = selectedPaths();
        if (paths.size() < 2) return;
        bool ok = false;
        QString pattern = askText(QString("Rename %1 Items").arg(paths.size()), "New name (# is the number, {name} the old name):", "{name} #", &ok);
        if (!ok) return;
        QString why;
        auto plan = renamePlan(paths, pattern, &why);
        if (plan.isEmpty()) { tell("Rename", why); return; }
        if (!applyRenames(plan)) { tell("Rename", "They could not be renamed."); return; }
        refresh(plan.first().second);
        canUndo(QString("Rename %1 items").arg(plan.size()), [this, plan] {
            QList<QPair<QString, QString>> back;
            for (const auto& p : plan) {
                if (fq::there(p.first) && p.first != p.second) { bool ours = false; for (const auto& q : plan) ours = ours || q.second == p.first; if (!ours) { tell("Undo", "An old name is taken again."); return; } }
                back.append({p.second, p.first});
            }
            if (applyRenames(back)) refresh(back.first().second);
        });
    }

    // what was copied, as links here: each a link to the original, under a name that is free
    void pasteLinks() {
        if (!isPlainFolder(m_currentPath)) return;
        dropStaleCopy();
        QStringList sources = m_clipPaths, made;
        if (sources.isEmpty() && QApplication::clipboard()->mimeData() && QApplication::clipboard()->mimeData()->hasUrls())
            for (const QUrl& u : QApplication::clipboard()->mimeData()->urls()) if (u.isLocalFile()) sources.append(u.toLocalFile());
        for (const QString& src : sources) {
            if (!fq::there(src)) continue;
            QString link = uniqueSibling(m_currentPath, QFileInfo(src).fileName());
            if (QFile::link(QFileInfo(src).absoluteFilePath(), link)) made.append(link);
        }
        if (made.isEmpty()) return;
        refresh(made.last());
        canUndo(QString("Link %1").arg(made.size() == 1 ? QFileInfo(made.first()).fileName() : QString("%1 items").arg(made.size())), [this, made] { trashForUndo(made); });
    }

    void copySelected(bool cut) {
        if (isRavenUri(m_currentPath)) return;
        if (isVirtualList(m_currentPath)) cut = false;
        auto paths = selectedPaths();
        if (paths.isEmpty()) return;
        m_clipPaths = paths;
        m_clipCut = cut;
        auto* mime = new QMimeData();
        QList<QUrl> urls;
        for (const QString& p : paths) urls.append(QUrl::fromLocalFile(p));
        mime->setUrls(urls);
        mime->setText(paths.join('\n'));
        if (cut) mime->setData("application/x-kde-cutselection", "1");      // so another window, or program, moves it too
        QApplication::clipboard()->setMimeData(mime);
        m_statusLabel->setText(QString("%1 %2 to paste").arg(paths.size()).arg(cut ? "cut" : "copied"));
    }

    // ------------------------------------------------------------------------------------------ the action queue
    QString currentItemPath() const {
        if (inSpace()) return m_panes[m_active].space->selected().value(0);
        if (m_gridMode) return m_grid->currentItem() ? m_grid->currentItem()->data(RolePath).toString() : QString();
        return m_tree->currentItem() ? m_tree->currentItem()->data(0, RolePath).toString() : QString();
    }

    void enqueue(fq::Kind kind, const QStringList& sources, const QString& dest = QString(), const QStringList& extra = QStringList(),
                 fq::Policy policy = fq::Policy::Ask) {
        if (sources.isEmpty()) return;
        fq::Job job;
        job.policy = policy;
        job.kind = kind;
        job.sources = sources;
        job.dest = dest;
        job.extra = extra;
        m_queue.add(job, m_hold);
        pollQueue();
    }

    // how fast a job goes and how long it has left, from one reading of the queue to the next
    QString paceText(const fq::Job& j) {
        if (!m_clock.isValid()) m_clock.start();
        Pace& p = m_pace[j.id];
        qint64 now = m_clock.elapsed();
        if (p.at == 0) { p = {j.done, now, 0}; return QString(); }
        if (now - p.at >= 500) {                                    // a new reading every half second
            double rate = double(j.done - p.done) * 1000.0 / double(now - p.at);
            p.rate = p.rate <= 0 ? rate : p.rate * 0.6 + rate * 0.4;
            p.done = j.done;
            p.at = now;
        }
        return paceWords(p.rate, j.total - j.done);
    }
    static QString paceWords(double bytesASecond, qint64 left) {
        if (bytesASecond < 1) return QString();
        QString out = "  ·  " + formatSize(qint64(bytesASecond)) + "/s";
        if (left <= 0) return out;
        qint64 seconds = qint64(double(left) / bytesASecond);
        out += seconds < 5 ? QString("  ·  a few seconds left") : seconds < 90 ? QString("  ·  %1 s left").arg(seconds)
             : seconds < 5400 ? QString("  ·  about %1 min left").arg((seconds + 30) / 60) : QString("  ·  about %1 h left").arg(QString::number(seconds / 3600.0, 'f', 1));
        return out;
    }
    // what a job could not do and what it left out, every line of it
    void buildDetails(QDialog& dlg, const fq::Job& j) const {
        dlg.setWindowTitle(j.title());
        auto* lay = new QVBoxLayout(&dlg);
        lay->setContentsMargins(px(18), px(16), px(18), px(14));
        lay->setSpacing(px(8));
        auto* head = new QLabel(j.message, &dlg);
        head->setObjectName("fmDialogText");
        head->setWordWrap(true);
        lay->addWidget(head);
        auto* list = new QListWidget(&dlg);
        list->setObjectName("fmDetails");
        list->setWordWrap(true);
        list->setSelectionMode(QAbstractItemView::ExtendedSelection);
        for (const QString& e : j.errors) list->addItem("Failed: " + e);
        for (const QString& k : j.skipped) list->addItem("Skipped: " + k);
        lay->addWidget(list, 1);
        auto* buttons = new QDialogButtonBox(&dlg);
        auto* copy = buttons->addButton("Copy the List", QDialogButtonBox::ActionRole);
        buttons->addButton(QDialogButtonBox::Close);
        for (QAbstractButton* b : buttons->buttons()) b->setMinimumHeight(px(32));
        lay->addWidget(buttons);
        QStringList lines;
        for (int i = 0; i < list->count(); ++i) lines.append(list->item(i)->text());
        connect(copy, &QPushButton::clicked, &dlg, [lines] { QApplication::clipboard()->setText(lines.join('\n')); });
        connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        holdSize(dlg, "details");
    }
    void showDetails(const fq::Job& j) {
        QDialog dlg(this);
        buildDetails(dlg, j);
        dlg.exec();
    }

    // a held job, said plainly: what, how much, where to
    QString heldDetail(const fq::Job& j) const {
        QString from = j.sources.isEmpty() ? QString() : QFileInfo(j.sources.first()).absolutePath();
        QString what = j.sources.size() == 1 ? j.sources.first() : QString("%1 items from %2").arg(j.sources.size()).arg(from);
        QString to = j.dest.isEmpty() ? QString() : "  →  " + j.dest;
        return "Waiting for you  ·  " + what + to;
    }

    // ------------------------------------------------------------------------------------------ undo
    // What a finished job can be taken back with. A copy, an unpacking or a packing: what it made goes to the Trash.
    // A move: back where it was. What either replaced: out of the Trash, back in its place. The Trash: out of it again. A permanent delete cannot be taken back, so it is not here.
    void recordUndo(const fq::Job& j) {
        if (m_undoJobs.contains(j.id) || (j.moves.isEmpty() && j.results.isEmpty())) return;
        QStringList from, to;
        for (int i = 0; i + 1 < j.moves.size(); i += 2) { from.append(j.moves[i]); to.append(j.moves[i + 1]); }
        QStringList oldNow, oldWas;                                 // what a Replace put in the Trash
        for (int i = 0; i + 1 < j.replaced.size(); i += 2) { oldNow.append(j.replaced[i]); oldWas.append(j.replaced[i + 1]); }
        auto job = [this, oldNow, oldWas](fq::Kind kind, const QStringList& sources, const QStringList& extra) {
            return [this, kind, sources, extra, oldNow, oldWas] {
                fq::Job u;
                u.kind = kind;
                u.sources = sources;
                u.extra = extra;
                m_undoJobs.insert(m_queue.add(u));                  // an undo runs at once, also in review mode, and has no undo of its own
                if (!oldNow.isEmpty()) {                            // the place is free again: the replaced ones go back to it
                    fq::Job back;
                    back.kind = fq::Kind::Restore;
                    back.sources = oldNow;
                    back.extra = oldWas;
                    m_undoJobs.insert(m_queue.add(back));
                }
                pollQueue();
            };
        };
        switch (j.kind) {
            case fq::Kind::Copy: case fq::Kind::Extract: case fq::Kind::Compress: case fq::Kind::Restore: case fq::Kind::Download:
                // what a copy made on a server is taken back by deleting it there: the Trash would mean fetching it first
                if (!j.results.isEmpty())
                    m_undo.append({j.title(), job(std::any_of(j.results.begin(), j.results.end(), [this](const QString& r) { return onNetwork(r); }) ? fq::Kind::Delete : fq::Kind::Trash, j.results, {}), j.id});
                break;
            case fq::Kind::Move: case fq::Kind::Trash:
                if (!to.isEmpty()) m_undo.append({j.title(), job(fq::Kind::Restore, to, from), j.id});
                break;
            case fq::Kind::Delete: break;
        }
        while (m_undo.size() > 30) m_undo.removeFirst();
    }
    int pendingTrashJob() {
        const QList<fq::Job> jobs = m_queue.snapshot();
        for (auto it = jobs.crbegin(); it != jobs.crend(); ++it) {
            if (m_undoJobs.contains(it->id)) continue;
            return it->kind == fq::Kind::Trash && !it->finished() ? it->id : 0;
        }
        return 0;
    }
    void undoLast() {
        if (m_deferredTrashUndo) { pollQueue(); return; }
        // A fast Ctrl+Z can arrive before the worker has finished moving the file or before its undo was recorded.
        // Reserve that exact job; do not undo an older, unrelated operation instead.
        pollQueue();
        const int pending = pendingTrashJob();
        if (pending) {
            for (const fq::Job& j : m_queue.snapshot()) if (j.id == pending && j.state == fq::State::Held) {
                m_queue.cancel(pending);
                m_statusLabel->setText("Cancelled the move to Trash");
                pollQueue();
                return;
            }
            if (m_deferredTrashUndo == pending) return;
            m_deferredTrashUndo = pending;
            m_statusLabel->setText("Restoring when the move to Trash finishes…");
            pollQueue();
            return;
        }
        if (m_undo.isEmpty()) { m_statusLabel->setText("Nothing to undo"); return; }
        Undo u = m_undo.takeLast();
        u.run();
        m_statusLabel->setText("Undone: " + u.title);
        pollQueue();
    }
    // something the window did itself (a rename, a new folder): how to take it back
    void canUndo(const QString& title, std::function<void()> run) {
        m_undo.append({title, std::move(run)});
        m_undoBtn->setEnabled(true);
    }
    void trashForUndo(const QStringList& paths) {
        fq::Job u;
        u.kind = fq::Kind::Trash;
        u.sources = paths;
        m_undoJobs.insert(m_queue.add(u));
        pollQueue();
    }

    QJsonArray queueJson() const {
        QJsonArray out;
        for (const fq::Job& j : m_queue.snapshot()) out.append(j.toJson());
        return out;
    }

    // A job that took a while, or one that did not go well, is said by the desktop's own notification when it ends
    // while you are in another window: a long copy need not be watched. Nothing is said for what you saw end, nor for
    // a cancel (you did that). ZORIA_FILES_NOTIFY_AFTER=MS (tests) sets how long "a while" is; with no one at the
    // window nothing is said unless it is set.
    void tellWhenAway(const fq::Job& j) {
        bool told = false;
        int after = qEnvironmentVariable("ZORIA_FILES_NOTIFY_AFTER").toInt(&told);
        if (!told) { if (m_unattended) return; after = 8000; }
        if (isActiveWindow() || j.state == fq::State::Cancelled || m_undoJobs.contains(j.id) || !m_demoJobs.isEmpty()) return;
        bool trouble = j.state == fq::State::Failed || !j.errors.isEmpty() || !j.skipped.isEmpty();
        qint64 took = m_beganAt.contains(j.id) ? m_clock.elapsed() - m_beganAt.value(j.id) : 0;
        m_beganAt.remove(j.id);
        if (!trouble && took < after) return;
        if (QStandardPaths::findExecutable("notify-send").isEmpty()) return;
        QString body = j.message.section('\n', 0, 0);
        if (body.isEmpty()) body = trouble ? "It did not go through" : "Done";
        QProcess::startDetached("notify-send", {"-a", "INDEX", "-i", INDEX_APP, "-u", trouble ? "normal" : "low", "--", j.title(), body});
    }
    QList<fq::Job> queueShown() const { return m_demoJobs.isEmpty() ? m_queue.snapshot() : m_demoJobs; }
    // rows of every kind a job can be in, with long names: for pictures of the panel and for testing how it holds them
    void queueDemo(int many) {
        auto job = [&](fq::Kind kind, fq::State state, const QStringList& sources, const QString& dest) {
            fq::Job j;
            j.id = 9000 + int(m_demoJobs.size());
            j.kind = kind; j.state = state; j.sources = sources; j.dest = dest;
            m_demoJobs.append(j);
            return &m_demoJobs.last();
        };
        QString longName = "/home/you/Films/" + QString("a very long name that goes on and on ").repeated(6) + "final cut (2).mkv";
        auto* a = job(fq::Kind::Copy, fq::State::Running, {longName}, "/run/media/you/USB STICK/films");
        a->total = 4'800'000'000; a->done = 1'900'000'000; a->current = longName;
        auto* b = job(fq::Kind::Move, fq::State::Running, {"/a/one", "/a/two", "/a/three"}, "/home/you/Documents"); b->paused = true; b->items = 3; b->itemsDone = 1;
        auto* c = job(fq::Kind::Copy, fq::State::Conflict, {"/a/report.pdf"}, "/home/you/Documents"); c->conflict = "/home/you/Documents/report.pdf"; c->total = 100; c->done = 0;
        job(fq::Kind::Extract, fq::State::Pending, {"/a/pack.tar.gz"}, "/a");
        job(fq::Kind::Trash, fq::State::Held, {"/a/old notes.txt"}, QString());
        auto* f = job(fq::Kind::Compress, fq::State::Done, {"/a/x", "/a/y"}, "/a/both.zip"); f->message = "Done";
        auto* g = job(fq::Kind::Copy, fq::State::Done, {"/a/album"}, "/mnt/usb"); g->message = "Done, 2 left out"; g->skipped = {"/a/album/a.jpg", "/a/album/b.jpg"};
        auto* h = job(fq::Kind::Delete, fq::State::Failed, {"/a/locked"}, QString()); h->message = "Could not delete locked: permission denied\nand a second line"; h->errors = {"locked: permission denied"};
        auto* i = job(fq::Kind::Move, fq::State::Cancelled, {"/a/big.iso"}, "/mnt/usb"); i->message = "Cancelled";
        job(fq::Kind::Copy, fq::State::Running, {"/a/unknown size"}, "/b");       // nothing measured yet: a busy bar, no share
        auto* over = job(fq::Kind::Copy, fq::State::Running, {"/a/grew"}, "/b"); over->total = 10; over->done = 25; over->current = "/a/grew";   // grew while copied
        while (m_demoJobs.size() > many) m_demoJobs.removeLast();
        for (int n = int(m_demoJobs.size()); n < many; ++n) job(fq::Kind::Copy, fq::State::Pending, {QString("/a/file %1").arg(n)}, "/b");
        pollQueue();
    }
    QJsonArray queueRowsJson() const {                              // what each row says and offers, top to bottom
        QJsonArray out;
        for (const QueueRow& r : m_rows) {
            QJsonArray offers;
            for (QToolButton* b : {r.act, r.cancel}) if (!b->isHidden()) offers.append(b->toolTip());
            out.append(QJsonObject{{"title", r.title->full()}, {"detail", r.detail->full()}, {"mark", r.markKey.section('#', 0, 0)}, {"share", r.share->isHidden() ? QString() : r.share->text()},
                                   {"bar", !r.bar->isHidden()}, {"barAt", r.bar->maximum() > 0 ? double(r.bar->value()) / r.bar->maximum() : -1.0},
                                   {"offers", offers}, {"width", r.box->width()}, {"height", r.box->height()}});
        }
        return out;
    }
    void pollQueue() {
        collectThumbs();
        collectSearch();
        const QList<fq::Job> jobs = queueShown();
        QSet<int> alive;
        int waiting = 0, running = 0, held = 0, finished = 0;
        bool tidied = false;
        for (const fq::Job& j : jobs) {
            alive.insert(j.id);
            if (!j.finished() && j.state != fq::State::Held && j.state != fq::State::Pending && !m_beganAt.contains(j.id)) {
                if (!m_clock.isValid()) m_clock.start();
                m_beganAt.insert(j.id, m_clock.elapsed());
            }
            if (j.finished() && !m_recorded.contains(j.id)) {
                m_recorded.insert(j.id);
                recordUndo(j);
                tellWhenAway(j);
                if (m_deferredTrashUndo == j.id) {
                    m_deferredTrashUndo = 0;
                    bool restored = false;
                    for (int i = m_undo.size() - 1; i >= 0; --i) if (m_undo[i].jobId == j.id) {
                        Undo undo = m_undo.takeAt(i);
                        undo.run();
                        m_statusLabel->setText("Restoring from the Trash…");
                        restored = true;
                        break;
                    }
                    if (!restored) m_statusLabel->setText("Nothing was moved to the Trash");
                }
            }
            if (!m_rows.contains(j.id)) {
                QueueRow r;
                r.box = new QFrame(m_queueRows);
                r.box->setObjectName("fmQueueRow");
                auto* lay = new QHBoxLayout(r.box);
                lay->setContentsMargins(px(10), px(6), px(6), px(6));
                lay->setSpacing(px(8));
                r.mark = new QLabel(r.box);
                r.mark->setFixedSize(px(18), px(18));
                auto* text = new QVBoxLayout();
                text->setSpacing(px(2));
                r.title = new ElideLabel(r.box);
                r.detail = new ElideLabel(r.box);
                r.detail->setObjectName("fmQueueDetail");
                r.bar = new QProgressBar(r.box);
                r.bar->setTextVisible(false);
                r.bar->setFixedHeight(px(3));
                text->addWidget(r.title);
                text->addWidget(r.detail);
                text->addWidget(r.bar);
                r.share = new QLabel(r.box);
                r.share->setObjectName("fmQueueShare");
                r.share->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
                r.share->setFixedWidth(r.share->fontMetrics().horizontalAdvance("100 %") + px(4));
                auto button = [&](const char* icon, const QString& says) {
                    auto* b = new QToolButton(r.box);
                    b->setIcon(glyph(icon, QColor(m_theme.fg), px(16)));
                    b->setIconSize(QSize(px(16), px(16)));
                    b->setFixedSize(px(28), px(28));
                    b->setToolTip(says);
                    b->setAccessibleName(says);
                    return b;
                };
                r.act = button("pause", "Pause");
                r.cancel = button("close", "Cancel");
                for (QWidget* w : {static_cast<QWidget*>(r.act), static_cast<QWidget*>(r.share), static_cast<QWidget*>(r.bar)}) {
                    QSizePolicy keep = w->sizePolicy();             // each keeps its place when it has nothing to show: the rows line up
                    keep.setRetainSizeWhenHidden(true);
                    w->setSizePolicy(keep);
                }
                lay->addWidget(r.mark);
                lay->addLayout(text, 1);
                lay->addWidget(r.share);
                lay->addWidget(r.act);
                lay->addWidget(r.cancel);
                connect(r.act, &QToolButton::clicked, this, [this, id = j.id] {         // as the job is now, not as it was when the row was made
                    for (const fq::Job& now : queueShown()) {
                        if (now.id != id) continue;
                        if (now.state == fq::State::Held) m_queue.release(id);
                        else if (now.state == fq::State::Running) m_queue.pause(id, !now.paused);
                        else if (now.finished()) { showDetails(now); return; }
                    }
                    pollQueue();
                });
                connect(r.cancel, &QToolButton::clicked, this, [this, id = j.id] {      // what is over is taken off the list instead
                    for (const fq::Job& now : m_queue.snapshot()) if (now.id == id) { if (now.finished()) m_queue.forget(id); else m_queue.cancel(id); }
                    pollQueue();
                });
                static_cast<QVBoxLayout*>(m_queueRows->layout())->insertWidget(m_queueRows->layout()->count() - 1, r.box);
                m_rows.insert(j.id, r);
            }
            QueueRow& r = m_rows[j.id];
            r.title->setFull(j.title());
            QString detail, mark = "clock";
            QColor ink(m_theme.fgDim);
            bool trouble = !j.errors.isEmpty() || !j.skipped.isEmpty();
            switch (j.state) {
                case fq::State::Held: held++; detail = heldDetail(j); mark = "hold"; break;
                case fq::State::Pending: detail = "Waiting its turn"; waiting++; break;
                case fq::State::Conflict: detail = "Waiting for your answer: " + QFileInfo(j.conflict).fileName() + " is already there"; running++;
                                          mark = "question"; ink = QColor(m_theme.accent); break;
                case fq::State::Running:
                    running++;
                    mark = j.paused ? "pause" : "working";
                    if (!j.paused) ink = QColor(m_theme.accent);
                    detail = j.paused ? QString("Paused") : QFileInfo(j.current).fileName();
                    if (j.total > 0) detail += QString("  ·  %1 of %2").arg(formatSize(j.done), formatSize(j.total));
                    else if (j.items > 0) detail += QString("  ·  %1 of %2").arg(j.itemsDone).arg(j.items);
                    if (!j.paused) detail += paceText(j);
                    if (detail.startsWith("  ·  ")) detail = detail.mid(5);      // no file in hand yet
                    if (detail.isEmpty()) detail = "Starting…";
                    break;
                case fq::State::Done: detail = j.message; mark = trouble ? "alert" : "check"; if (trouble) ink = QColor(m_theme.critical); break;
                case fq::State::Failed: detail = j.message; mark = "alert"; ink = QColor(m_theme.critical); break;
                case fq::State::Cancelled: detail = j.message; mark = "stopped"; break;
            }
            if (detail.isEmpty() && j.finished()) detail = j.state == fq::State::Done ? "Done" : j.state == fq::State::Failed ? "Failed" : "Cancelled";
            r.detail->setFull(detail.replace('\n', ' '));
            if (r.markKey != mark + ink.name()) { r.markKey = mark + ink.name(); r.mark->setPixmap(glyph(mark, ink, px(18)).pixmap(px(18), px(18))); }
            bool measured = j.state == fq::State::Running || j.state == fq::State::Conflict;
            if (j.state == fq::State::Pending) { r.bar->setRange(0, 1); r.bar->setValue(0); }
            else if (j.total > 0) { r.bar->setRange(0, 1000); r.bar->setValue(int(std::clamp<qint64>(j.done * 1000 / j.total, 0, 1000))); }
            else if (j.items > 1) { r.bar->setRange(0, j.items); r.bar->setValue(std::clamp(j.itemsDone, 0, j.items)); }
            else r.bar->setRange(0, measured && !j.paused ? 0 : 1);
            r.bar->setVisible(measured || j.state == fq::State::Pending);
            int share = !measured ? -1 : j.total > 0 ? int(std::clamp<qint64>(j.done * 100 / j.total, 0, 100))
                                                    : j.items > 1 ? std::clamp(j.itemsDone * 100 / j.items, 0, 100) : -1;
            r.share->setText(share < 0 ? QString() : QString("%1 %").arg(share));
            r.share->setVisible(share >= 0);
            r.cancel->setToolTip(j.finished() ? "Take this off the list" : j.state == fq::State::Held ? "Remove: it will not be done" : "Cancel");
            QString key = j.state == fq::State::Held ? "play" : j.state == fq::State::Running ? (j.paused ? "play" : "pause") : j.finished() && trouble ? "list" : "";
            QString says = j.state == fq::State::Held ? "Run this now" : j.state == fq::State::Running ? (j.paused ? "Go on" : "Pause") : "What went wrong, and what was left out";
            r.act->setVisible(!key.isEmpty());
            if (!key.isEmpty() && r.actKey != key + says) {
                r.actKey = key + says;
                r.act->setIcon(glyph(key, QColor(m_theme.fg), px(16)));
                r.act->setToolTip(says);
                r.act->setAccessibleName(says);
            }
            if (j.finished()) {                                     // what went well leaves by itself; what did not stays to be read
                if (!m_clock.isValid()) m_clock.start();
                if (!m_endedAt.contains(j.id)) m_endedAt.insert(j.id, m_clock.elapsed());
                if (m_tidyAfter >= 0 && (!m_unattended || m_tidyTold) && m_demoJobs.isEmpty() && j.state == fq::State::Done && !trouble
                    && m_clock.elapsed() - m_endedAt[j.id] >= m_tidyAfter && !r.box->underMouse()) { m_queue.forget(j.id); tidied = true; }
                finished++;
            }
        }
        for (auto it = m_rows.begin(); it != m_rows.end();) {
            if (alive.contains(it.key())) { ++it; continue; }
            it.value().box->hide();
            it.value().box->deleteLater();
            m_endedAt.remove(it.key());
            m_pace.remove(it.key());
            it = m_rows.erase(it);
        }
        if (tidied) { pollQueue(); return; }                        // the list without what just left it
        m_clearBtn->setVisible(finished > 0);
        // as tall as its rows up to four of them; more than that scroll
        int tall = 0, shown = 0, cap = 0;
        for (const QueueRow& r : std::as_const(m_rows)) {
            int h = r.box->sizeHint().height();
            tall += h + (shown ? px(4) : 0);
            if (shown < 4) cap = tall;
            shown++;
        }
        m_queueScroll->setFixedHeight(std::min(tall, cap + (shown > 4 ? px(14) : 0)));   // a sliver of the fifth says there is more
        m_queueScroll->setVisible(shown > 0);
        QString head = running + waiting ? QString("Queue  ·  %1 working, %2 waiting").arg(running).arg(waiting) : QString("Queue  ·  nothing left to do");
        if (held) head = QString("Queue  ·  %1 waiting for you").arg(held) + (running + waiting ? QString(", %1 working").arg(running + waiting) : QString());
        else if (m_hold && jobs.isEmpty()) head = "Review mode  ·  what you ask for will wait here until you run it";
        m_queueHead->setText(head);
        m_runAllBtn->setVisible(held > 0);
        m_queuePanel->setVisible(!jobs.isEmpty() || m_hold);
        const bool trashPending = pendingTrashJob() != 0 && m_deferredTrashUndo == 0;
        m_undoBtn->setEnabled(!m_undo.isEmpty() || trashPending);
        m_undoBtn->setToolTip(trashPending ? QString("Undo: move to Trash when it finishes (Ctrl+Z)")
                                       : m_undo.isEmpty() ? QString("Nothing to undo") : "Undo: " + m_undo.last().title + " (Ctrl+Z)");

        int serial = m_queue.serial();
        if (serial != m_queueSerial) {                              // something ended: show what the folder holds now
            m_queueSerial = serial;
            refreshAll();
        }
        if (!m_asking)
            for (const fq::Job& j : jobs)
                if (j.state == fq::State::Conflict) {
                    if (m_unattended) {                                // no one there: as the tests say, else nothing is touched
                        const QString said = qEnvironmentVariable("ZORIA_FILES_ANSWER");
                        m_queue.resolve(j.id, said == "Replace" ? fq::Policy::Replace : said == "Keep Both" ? fq::Policy::KeepBoth : fq::Policy::Skip, true);
                    } else askConflict(j);
                    break;
                }
    }

    // the place is taken: nothing is replaced unless the user says so
    void askConflict(const fq::Job& j) {
        m_asking = true;
        QFileInfo taken(j.conflict);
        bool rest = false;
        int picked = choose("conflict", j.title(), QString("“%1” is already in %2.").arg(taken.fileName(), taken.absolutePath()),
                            "Skip leaves it as it is. Keep both gives the new one a numbered name. Replace moves the one that is there to the Trash first.",
                            {"Skip", "Keep Both", "Replace", "Cancel the Job"}, 0, "Do the same for the rest of this job", &rest);
        if (picked == 3) m_queue.cancel(j.id);
        else m_queue.resolve(j.id, picked == 1 ? fq::Policy::KeepBoth : picked == 2 ? fq::Policy::Replace : fq::Policy::Skip, rest);
        m_asking = false;
    }

    static bool isDownloadLink(const QString& text) {
        if (text.isEmpty() || text.size()>8192 || text.contains(QRegularExpression("[\\s\\x00-\\x1f\\x7f]"))) return false;
        const QUrl url(text, QUrl::StrictMode);
        return url.isValid() && !url.host().isEmpty() && url.userInfo().isEmpty() &&
               (url.scheme()=="http" || url.scheme()=="https");
    }
    static QString clipboardLink() {
        const auto* mime = QApplication::clipboard()->mimeData();
        if (!mime) return {};
        QString text;
        if (mime->hasUrls()) {
            const auto links = mime->urls();
            if (links.size()!=1) return {};
            text = links.first().toString(QUrl::FullyEncoded);
        } else if (mime->hasText()) text = mime->text().trimmed();
        return isDownloadLink(text) ? text : QString();
    }
    void openSiphon(const QString& link) {
        if (!isDownloadLink(link)) {
            m_statusLabel->setText("Copy one HTTP or HTTPS link for SIPHON");
            return;
        }
        auto p = new QProcess(this);
        ++m_tools;
        connect(p,&QProcess::errorOccurred,this,[this,p,link](QProcess::ProcessError error) {
            if (error!=QProcess::FailedToStart) return;
            --m_tools;
            p->deleteLater();
            downloadHere(link);                 // no Quickshell at all: no shell either
        });
        connect(p,&QProcess::finished,this,[this,p,link](int code,QProcess::ExitStatus exit) {
            --m_tools;
            const bool ok = !code && exit==QProcess::NormalExit && p->readAllStandardOutput().trimmed()=="ready";
            p->deleteLater();
            if (ok) { m_statusLabel->setText("Link sent to SIPHON · review before downloading"); return; }
            downloadHere(link);
        });
        QTimer::singleShot(5000,p,[p]{ if (p->state()!=QProcess::NotRunning) p->kill(); });
        p->start("qs",{"-p",m_root,"ipc","call","download","prepare",link});
    }
    // No shell took the link (ZORIA is not running, or INDEX runs on its own): asked, it comes down in INDEX's own queue
    void downloadHere(const QString& link) {
        QString folder = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
        if (folder.isEmpty()) folder = QDir::homePath() + "/Downloads";
        if (choose("confirm", "Download", "No shell is answering, so SIPHON cannot take this link.",
                   QString("Download “%1” here, into %2?").arg(fq::linkName(link), QFileInfo(folder).fileName()),
                   {"Cancel", "Download Here"}, 0) != 1) {
            m_statusLabel->setText("SIPHON unavailable · nothing downloaded");
            return;
        }
        enqueue(fq::Kind::Download, {link}, folder);
        m_statusLabel->setText("Downloading in INDEX's queue · no shell for SIPHON");
    }
    // What was copied here holds only while the clipboard still says so: once another window or program has copied
    // something, that is what a paste means. An empty clipboard says nothing against it.
    void dropStaleCopy() const {
        if (m_clipPaths.isEmpty()) return;
        const QMimeData* mime = QApplication::clipboard()->mimeData();
        if (!mime || mime->formats().isEmpty()) return;
        QStringList there;
        for (const QUrl& u : mime->urls()) if (u.isLocalFile()) there.append(u.toLocalFile());
        if (there != m_clipPaths) { m_clipPaths.clear(); m_clipCut = false; }
    }
    bool somethingCopied() const {
        dropStaleCopy();
        if (!m_clipPaths.isEmpty()) return true;
        const QMimeData* mime = QApplication::clipboard()->mimeData();
        if (!mime || !mime->hasUrls()) return false;
        for (const QUrl& u : mime->urls()) if (u.isLocalFile()) return true;
        return false;
    }
    void pasteClipboard() {
        if (isTrashUri(m_currentPath)) return;
        dropStaleCopy();
        QStringList sources = m_clipPaths;
        bool cut = m_clipCut;
        if (sources.isEmpty() && QApplication::clipboard()->mimeData() && QApplication::clipboard()->mimeData()->hasUrls()) {
            for (const QUrl& u : QApplication::clipboard()->mimeData()->urls())
                if (u.isLocalFile()) sources.append(u.toLocalFile());
            cut = QApplication::clipboard()->mimeData()->data("application/x-kde-cutselection").startsWith('1');
        }
        if (sources.isEmpty()) return;
        if (isVirtualList(m_currentPath)) return;
        if (isRavenUri(m_currentPath)) { ravenSend(m_currentPath, sources); return; }      // pasted on a computer: sent to it
        enqueue(cut ? fq::Kind::Move : fq::Kind::Copy, sources, m_currentPath);
        if (cut) { m_clipPaths.clear(); m_clipCut = false; QApplication::clipboard()->clear(); }      // moved: there is nothing left to paste
    }

    // a copy beside the original, under a numbered name
    void duplicateSelected() {
        if (!isPlainFolder(m_currentPath)) return;
        enqueue(fq::Kind::Copy, selectedPaths(), m_currentPath);
    }

    void trashSelected() {
        if (isRavenUri(m_currentPath) || isRecentUri(m_currentPath)) return;        // from a search the Trash is fine: it gives back
        if (isTrashUri(m_currentPath)) { deletePermanentlySelected(); return; }
        // A server has no Trash, and yours would mean fetching the file over the network first: deleting there is for
        // good, and is asked.
        const QStringList picked = selectedPaths();
        if (std::any_of(picked.begin(), picked.end(), [this](const QString& p) { return onNetwork(p); })) { deletePermanentlySelected(); return; }
        enqueue(fq::Kind::Trash, selectedPaths());
    }

    void restoreFromTrashSelected() {
        if (!isTrashUri(m_currentPath)) return;
        QStringList sources, homes;
        for (const auto& e : selectedEntries()) { sources.append(e.path); homes.append(e.trashOrig); }
        enqueue(fq::Kind::Restore, sources, QString(), homes);
    }

    void deletePermanentlySelected() {
        if (isRavenUri(m_currentPath) || isVirtualList(m_currentPath)) return;
        auto sel = selectedEntries();
        if (sel.isEmpty()) return;
        if (choose("confirm", "Delete Permanently", QString("Delete %1 for good?").arg(sel.size() == 1 ? "“" + QFileInfo(sel.first().path).fileName() + "”"
                                                                                                       : QString("these %1 items").arg(sel.size())),
                   sel.size() == 1 ? "This cannot be undone: it does not go to the Trash." : "This cannot be undone: they do not go to the Trash.",
                   {"Cancel", "Delete"}, 0) != 1)
            return;
        QStringList sources, infos;
        for (const auto& e : sel) { sources.append(e.path); infos.append(e.trashInfo); }
        enqueue(fq::Kind::Delete, sources, QString(), infos);
    }

    void emptyTrash() {
        if (choose("confirm", "Empty Trash", "Delete everything in the Trash for good?", "This cannot be undone.", {"Cancel", "Empty the Trash"}, 0) != 1)
            return;
        QStringList sources, infos;
        for (const fq::TrashPlace& place : fq::allTrashes()) {      // every drive's Trash
            const auto entries = QDir(place.files).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
            for (const QFileInfo& fi : entries) {
                sources.append(fi.absoluteFilePath());
                infos.append(place.info + "/" + fi.fileName() + ".trashinfo");
            }
        }
        enqueue(fq::Kind::Delete, sources, QString(), infos);
    }

    void extractArchiveHere(const QString& archivePath) {
        enqueue(fq::Kind::Extract, {archivePath}, m_currentPath);
    }

    void compressSelection(const QStringList& paths) {
        if (paths.isEmpty() || isTrashUri(m_currentPath)) return;
        bool ok = false;
        QString defName = (paths.size() == 1 ? QFileInfo(paths.first()).completeBaseName() : QFileInfo(m_currentPath).fileName()) + ".tar.gz";
        QString outName = askText("Compress to Archive", "Archive name (.tar.gz, .tar.xz, .tar.zst or .zip):", defName, &ok, true, "archive").trimmed();
        if (!ok || outName.isEmpty() || outName.contains('/')) return;
        enqueue(fq::Kind::Compress, paths, QDir(m_currentPath).filePath(outName));
    }

    // the archive program's own window: its choice of formats, passwords, splitting
    void compressInArchiveProgram(const QStringList& paths) {
        QStringList args = {"--changetofirstpath", "--add"};
        args.append(paths);
        QProcess::startDetached("ark", args);
    }

    void openTerminalHere(const QString& dirPath) {
        QString term = "alacritty";
        for (const char* cand : {"alacritty", "foot", "kitty", "wezterm", "konsole"})
            if (!QStandardPaths::findExecutable(cand).isEmpty()) { term = cand; break; }
        QProcess::startDetached("sh", {m_root + "/scripts/with-profile.sh", term}, dirPath);
    }

    // ------------------------------------------------------------------------------------------ what a selection offers
    // One table for the right-click menu, --list-actions and --action, so what the menu shows is what the tests see.
    struct Act {
        QString id, label, menu;        // menu: "" for the top level, else the submenu it sits in
        bool sepBefore = false;
        std::function<void()> run;
    };

    // ------------------------------------------------------------------------------------------ wallpaper
    // A picture as the wallpaper, made to fit the screen by cutting, never by stretching or by bars: when its proportions
    // are not the screen's (by more than 2 %), a copy is cut to them (from the middle; a tall picture on a wide screen
    // from its upper part, where faces and horizons are) and made no larger than the screen; never larger than the
    // picture is. The copy lies in $XDG_DATA_HOME/zoria/wallpapers under the picture's name; the original is not
    // changed. ZORIA_FILES_SCREEN=WxH (tests) says the screen's size.
    QSize screenPixels() const {
        QStringList told = qEnvironmentVariable("ZORIA_FILES_SCREEN").split('x');
        if (told.size() == 2 && told[0].toInt() > 0 && told[1].toInt() > 0) return {told[0].toInt(), told[1].toInt()};
        QScreen* s = screen() ? screen() : QGuiApplication::primaryScreen();
        return s ? s->size() * s->devicePixelRatio() : QSize(1920, 1080);
    }
    bool isPicture(const QString& path) const { QFileInfo fi(path); return fi.isFile() && thumbs::kindOf(fi) == thumbs::Kind::Picture; }
    // the file to set for a picture: itself when it fits, else the cut copy ("" and why when it cannot be read or written)
    QString fittedWallpaper(const QString& path, QString* why) const {
        QSize want = screenPixels();
        QImageReader reader(path);
        reader.setAutoTransform(true);
        QSize has = reader.size();
        if (reader.transformation() & QImageIOHandler::TransformationRotate90) has.transpose();
        if (!has.isValid() || has.isEmpty()) { *why = "Could not read " + QFileInfo(path).fileName() + " as a picture"; return QString(); }
        double screenShape = double(want.width()) / want.height(), shape = double(has.width()) / has.height();
        bool fits = std::abs(shape - screenShape) / screenShape <= 0.02;
        if (fits && !path.contains(',')) return path;
        QImage img = reader.read();
        if (img.isNull()) { *why = "Could not read " + QFileInfo(path).fileName() + ": " + reader.errorString(); return QString(); }
        if (!fits) {
            QRect cut;
            if (shape > screenShape) {                              // too wide: the sides go
                int w = std::min(img.width(), qRound(img.height() * screenShape));
                cut = QRect((img.width() - w) / 2, 0, w, img.height());
            } else {                                                // too tall: top and bottom go
                int h = std::min(img.height(), qRound(img.width() / screenShape));
                bool tall = img.height() > img.width() && want.width() > want.height();
                cut = QRect(0, tall ? (img.height() - h) / 3 : (img.height() - h) / 2, img.width(), h);
            }
            img = img.copy(cut);
            if (img.width() > want.width()) img = img.scaled(want, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        }
        QString dir = fq::dataHome() + "/zoria/wallpapers";
        QDir().mkpath(dir);
        QFileInfo fi(path);
        bool jpeg = fi.suffix().toLower() == "jpg" || fi.suffix().toLower() == "jpeg";
        QString name = fi.completeBaseName().replace(',', '_') + QString("-%1x%2.").arg(img.width()).arg(img.height()) + (jpeg ? "jpg" : "png");
        QSaveFile out(dir + "/" + name);
        if (!out.open(QIODevice::WriteOnly) || !img.save(&out, jpeg ? "JPG" : "PNG", jpeg ? 95 : -1) || !out.commit()) {
            *why = "Could not write the fitted picture to " + dir;
            return QString();
        }
        return dir + "/" + name;
    }
    // A file or a folder as a task on STRATA's checklist (scripts/index-remind.sh asks the shell): when, as you would
    // say it; nothing typed is today with no reminder.
    void remindOf(const QString& path) {
        bool ok = false;
        QString when = askText("Remind Me of This", "When? (14:30, +30 for minutes from now, tomorrow, tomorrow 9:00; nothing: today, no reminder)", QString(), &ok).trimmed();
        if (!ok) return;
        runTool("index-remind.sh", when.isEmpty() ? QStringList{path} : QStringList{path, when});
    }
    void setAsWallpaper(const QString& path) {
        QString why, fitted = fittedWallpaper(path, &why);
        if (fitted.isEmpty()) { m_statusLabel->setText(why); return; }
        m_statusLabel->setText("Setting the wallpaper…");
        bool cut = fitted != path;
        runTool("index-wallpaper.sh", {fitted}, false, [this, cut] {
            if (cut && m_statusLabel->text().startsWith("Wallpaper set")) m_statusLabel->setText(m_statusLabel->text() + " (cut to fit the screen; the original is as it was)");
        });
    }

    bool hasScript(const char* name) const { return QFileInfo::exists(m_root + "/scripts/" + name); }
    bool hasDrive() const {                  // inside ZORIA always (it says what is missing); on its own where zoriafs is
#ifdef INDEX_ZORIA
        return true;
#else
        return QFileInfo::exists(m_root + "/bin/zoriafs");
#endif
    }

    // one of ZORIA's own scripts, not waited for in the window's thread; the folder is read again when it ends, since
    // LOCKET writes its files beside the ones it was given
    void runTool(const char* script, const QStringList& args, bool refreshAfter = false, std::function<void()> then = nullptr) {
        auto* p = new QProcess(this);
        m_tools++;
        connect(p, &QProcess::finished, this, [this, p, refreshAfter, then](int code, QProcess::ExitStatus) {
            m_tools--;
            QString last = QString::fromUtf8(p->readAllStandardOutput()).trimmed().section('\n', -1);
            if (code != 0 && last.isEmpty()) last = QString::fromUtf8(p->readAllStandardError()).trimmed().section('\n', -1);
            if (!last.isEmpty()) m_statusLabel->setText(last);
            if (refreshAfter) refresh(currentItemPath());
            if (then) then();
            p->deleteLater();
        });
        connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) {
            if (e != QProcess::FailedToStart) return;
            m_tools--;
            m_statusLabel->setText("Could not start " + p->arguments().value(0));
            p->deleteLater();
        });
        p->start("sh", QStringList{m_root + "/scripts/" + script} + args);
    }

    // LOCKET's key and the people a file can be locked for: asked of LOCKET itself, remembered for half a minute
    struct LocketState { bool known = false, hasKey = false; QList<QPair<QString, QString>> people; QElapsedTimer age; };
    LocketState m_locket;
    const LocketState& locket() {
        if (m_locket.known && m_locket.age.elapsed() < 30000) return m_locket;
        m_locket = LocketState();
        auto ask = [this](const QStringList& args) {
            QProcess p;
            p.start("sh", QStringList{m_root + "/scripts/locket-files.sh"} + args);
            return p.waitForFinished(3000) ? p.readAllStandardOutput() : QByteArray();
        };
        m_locket.hasKey = !QJsonDocument::fromJson(ask({"key"}).trimmed()).object().value("fp").toString().isEmpty();
        for (const QByteArray& line : ask({"recipients"}).split('\n')) {
            QJsonObject o = QJsonDocument::fromJson(line.trimmed()).object();
            if (!o.value("fp").toString().isEmpty()) m_locket.people.append({o.value("fp").toString(), o.value("uid").toString()});
        }
        m_locket.known = true;
        m_locket.age.start();
        return m_locket;
    }

    QList<Act> actionsFor(const QList<SelectedEntry>& sel) {
        QList<Act> out;
        bool sep = false;
        auto add = [&](const QString& id, const QString& label, std::function<void()> run, const QString& menu = QString()) {
            out.append({id, label, menu, sep, std::move(run)});
            sep = false;
        };
        QStringList paths;
        bool anyDir = false, allArchives = !sel.isEmpty(), allLocked = !sel.isEmpty();
        for (const auto& e : sel) {
            paths.append(e.path);
            if (e.isDir) anyDir = true;
            if (e.isDir || !isArchiveName(e.path)) allArchives = false;
            if (e.isDir || !(e.path.endsWith(".gpg", Qt::CaseInsensitive) || e.path.endsWith(".pgp", Qt::CaseInsensitive))) allLocked = false;
        }
        if (isRavenUri(m_currentPath)) {
            QString who = ravenPeer(m_currentPath).value("name").toString();
            add("raven-paste", "Send What Was Copied to " + who + "\tCtrl+V", [this] { pasteClipboard(); });
            if (!sel.isEmpty() && QFileInfo::exists(paths.first())) add("open", "Open", [this] { activateSelected(); });
            return out;
        }
        const bool inTrash = isTrashUri(m_currentPath), inRecent = isVirtualList(m_currentPath), one = sel.size() == 1, filesOnly = !sel.isEmpty() && !anyDir;
        const bool archiveProgram = !QStandardPaths::findExecutable("ark").isEmpty();

        if (!sel.isEmpty() && !inTrash) {
            add("open", "Open", [this] { activateSelected(); });
            if (one && sel.first().isDir) add("open-tab", "Open in New Tab", [this, p = paths.first()] { openTab(p); });
            if (one && sel.first().isDir)
                add("open-window", "Open in New Window", [p = paths.first()] { QProcess::startDetached(QCoreApplication::applicationFilePath(), {p}); });
            if (filesOnly) {                                         // the programs that open this kind; the first is the one in use
                const QList<App> can = appsFor(paths.first());
                QString kind = m_mimes.mimeTypeForFile(paths.first()).name();
                for (const App& a : can) add("open-with:" + a.id, a.name, [this, a, paths] { launch(a, paths); }, "Open With");
                for (const App& a : can)
                    add("always-with:" + a.id, a.name, [this, a, kind] {
                        if (setDefaultApp(kind, a.id)) m_statusLabel->setText(kind + " opens with " + a.name + " from now on");
                    }, "Always Open With");
            }
            if (one && hasScript("quicklook.sh")) add("quick-look", "Quick look\tSpace", [this] { triggerQuickLook(); });
            if (one && hasScript("index-remind.sh") && isPlainFolder(m_currentPath))
                add("remind", "Remind Me of This…", [this, p = paths.first()] { remindOf(p); });
            if (one && !anyDir && hasScript("index-wallpaper.sh") && isPicture(paths.first()))
                add("wallpaper", "Set as Wallpaper", [this, p = paths.first()] { setAsWallpaper(p); });

            // archives: unpacking and packing are jobs in the queue; the archive program opens one to look inside
            sep = true;
            if (one && allArchives && archiveProgram)
                add("archive-open", "Open in Ark", [p = paths.first()] { QProcess::startDetached("ark", {p}); });
            if (allArchives)
                add("extract", one ? "Extract Here" : QString("Extract %1 Archives Here").arg(sel.size()),
                    [this, paths] { for (const QString& p : paths) extractArchiveHere(p); });
            add("compress", "Compress…", [this, paths] { compressSelection(paths); });
            if (archiveProgram) add("compress-program", "Compress with Ark…", [this, paths] { compressInArchiveProgram(paths); });

            // ZORIA's own: RAVEN sends, LOCKET locks and signs, NOX reads
            sep = true;
            const QJsonArray peers = m_raven.value("on").toBool() ? m_raven.value("peers").toArray() : QJsonArray();
            const bool sendable = !sel.isEmpty() && !inTrash && !inRecent;     // RAVEN sends folders too, whole
            if (sendable && !peers.isEmpty()) {                       // the computers RAVEN sees, by name
                for (const QJsonValue& v : peers) {
                    QString uri = "raven://" + v.toObject().value("id").toString();
                    add("raven-to:" + v.toObject().value("id").toString(), "Send to " + v.toObject().value("name").toString(),
                        [this, uri, paths] { ravenSend(uri, paths); }, "RAVEN");
                }
                if (hasScript("raven-send.sh")) add("raven-send", "Choose in RAVEN's Panel…", [this, paths] { runTool("raven-send.sh", paths); }, "RAVEN");
            } else if (sendable && hasScript("raven-send.sh")) add("raven-send", "Send with RAVEN…", [this, paths] { runTool("raven-send.sh", paths); });
            if (one && sel.first().isDir && isPlainFolder(m_currentPath) && m_drive.value("running").toBool()) {   // RAVEN's drive
                const QString dir = paths.first();
                const bool on = !driveFolderAt(dir).isEmpty();
                add("drive-share", on ? "Share with More Computers…" : "Share on the Drive…", [this, dir] { driveShare(dir); }, "RAVEN");
                if (on) add("drive-stop", "Stop Keeping on the Drive", [this, dir] { driveStop(dir); }, "RAVEN");
            }
            if (filesOnly && hasScript("locket-files.sh")) {
                auto lk = [this, paths](const QStringList& verb) { runTool("locket-files.sh", verb + QStringList{"--notify", "--"} + paths, true); };
                const LocketState& state = locket();
                if (state.hasKey) {
                    add("locket-lock", "Lock", [lk] { lk({"lock"}); }, "LOCKET");
                    for (const auto& person : state.people)
                        add("locket-lock-for:" + person.first, "Lock for " + person.second, [lk, fp = person.first] { lk({"lock", "--for", fp}); }, "LOCKET");
                } else {
                    add("locket-key", "Make LOCKET's Key…", [this] { m_locket.known = false; runTool("locket-files.sh", {"key", "--make"}); }, "LOCKET");
                }
                add("locket-lock-password", "Lock with a Password…", [lk] { lk({"lock", "--password"}); }, "LOCKET");
                if (allLocked) add("locket-unlock", "Unlock", [lk] { lk({"unlock"}); }, "LOCKET");
                if (state.hasKey) add("locket-sign", "Sign", [lk] { lk({"sign"}); }, "LOCKET");
                add("locket-verify", "Check Signature", [lk] { lk({"verify"}); }, "LOCKET");
            }
            if (hasScript("nox-send.sh")) {
                add("nox-send", "Send to NOX", [this, paths] { runTool("nox-send.sh", paths); }, "NOX");
                if (one) add("nox-summarise", "Summarise", [this, paths] { runTool("nox-send.sh", QStringList{"--summarise"} + paths); }, "NOX");
                if (one && !anyDir) add("nox-rename", "Rename by Content", [this, paths] { runTool("nox-send.sh", QStringList{"--rename"} + paths); }, "NOX");
            }

            if (one && sel.first().isDir) {                          // a folder of your own: in the sidebar, with its own icon
                sep = true;
                if (isPlace(paths.first())) add("unpin", "Unpin from Places", [this, p = paths.first()] { setPinned(p, false); });
                else add("pin", "Pin to Places", [this, p = paths.first()] { setPinned(p, true); });
                add("change-icon", "Change Icon…", [this, p = paths.first()] { chooseFolderIcon(p); });
            }
            if (inRecent) {
                sep = true;
                if (one) add("show-in-folder", "Show in Its Folder", [this, p = paths.first()] { navigateTo(QFileInfo(p).absolutePath(), true, p); });
                if (isRecentUri(m_currentPath)) add("forget", "Forget", [this, paths] { forgetOpened(paths); });
            }

            sep = true;
            if (sel.size() > 0 && !inRecent) add("invert-selection", "Invert Selection\tCtrl+Shift+A", [this] { selectWhere([](const QString&, bool on) { return !on; }); });
            add("copy", "Copy\tCtrl+C", [this] { copySelected(false); });
            if (!inRecent) add("cut", "Cut\tCtrl+X", [this] { copySelected(true); });
            if (one && !inRecent) add("rename", "Rename…\tF2", [this] { renameSelected(); });
            if (sel.size() > 1 && !inRecent) add("rename-many", QString("Rename %1 Items…\tF2").arg(sel.size()), [this] { renameMany(); });
            add("copy-path", "Copy Path", [paths] { QApplication::clipboard()->setText(paths.join('\n')); });
            if (!inRecent) add("duplicate", "Duplicate\tCtrl+D", [this] { duplicateSelected(); });
            if (!isRecentUri(m_currentPath)) add("trash", "Move to Trash\tDel", [this] { trashSelected(); });
            if (one) add("properties", "Properties\tAlt+Return", [this, p = paths.first()] { showProperties(p); });
        } else if (inTrash && !sel.isEmpty()) {
            add("restore", "Restore", [this] { restoreFromTrashSelected(); });
            add("delete", "Delete Permanently…", [this] { deletePermanentlySelected(); });
        }

        sep = !out.isEmpty();
        if (pendingTrashJob() && !m_deferredTrashUndo) add("undo", "Undo: Move to Trash\tCtrl+Z", [this] { undoLast(); });   // still on its way
        else if (!m_undo.isEmpty()) add("undo", "Undo: " + m_undo.last().title + "\tCtrl+Z", [this] { undoLast(); });
        bool held = false;
        for (const fq::Job& j : m_queue.snapshot()) held = held || j.state == fq::State::Held;
        if (held) {
            add("queue-run", "Run What Is Waiting", [this] { m_queue.release(); pollQueue(); });
            add("queue-drop", "Drop What Is Waiting", [this] { for (const fq::Job& j : m_queue.snapshot()) if (j.state == fq::State::Held) m_queue.cancel(j.id); pollQueue(); });
        }
        if (inRecent) return out;
        if (!inTrash) {
            if (sel.isEmpty()) {
                auto link = clipboardLink();
                if (!link.isEmpty()) add("siphon", "Open in SIPHON…\tCtrl+Shift+V", [this,link] { openSiphon(link); });
            }
            if (somethingCopied()) {                                 // nothing copied: nothing to paste, so it is not offered
                add("paste", "Paste\tCtrl+V", [this] { pasteClipboard(); });
                add("paste-link", "Paste as Links", [this] { pasteLinks(); });
            }
            add("new-folder", "New Folder…\tCtrl+Shift+N", [this] { createFolder(); });
            add("new-file", "New File…", [this] { createFile(); });
            // ready-made beginnings: the files of your Templates folder, and three that are always there
            for (const QString& name : QDir(templatesDir()).entryList(QDir::Files, QDir::Name | QDir::IgnoreCase).mid(0, 30))
                add("template:" + name, name, [this, name] { createFrom(templatesDir() + "/" + name, name, QByteArray(), false); }, "New From Template");
            add("template:=text", "Text File", [this] { createFrom(QString(), "Text.txt", QByteArray(), false); }, "New From Template");
            add("template:=markdown", "Markdown Note", [this] { createFrom(QString(), "Note.md", "# \n", false); }, "New From Template");
            add("template:=script", "Shell Script", [this] { createFrom(QString(), "script.sh", "#!/bin/sh\nset -eu\n\n", true); }, "New From Template");
            add("terminal", "Open Terminal Here", [this] { openTerminalHere(m_currentPath); });
            if (m_split && !sel.isEmpty() && isPlainFolder(otherPath())) {      // to the folder the other pane shows
                QString other = otherPath();
                add("copy-to-other", "Copy to the Other Pane", [this, paths, other] { enqueue(fq::Kind::Copy, paths, other); });
                add("move-to-other", "Move to the Other Pane", [this, paths, other] { enqueue(fq::Kind::Move, paths, other); });
            }
            if (sel.isEmpty()) {
                add("select-all", "Select All\tCtrl+A", [this] { selectWhere([](const QString&, bool) { return true; }); });
                add("select-pattern", "Select by Name…\tCtrl+S", [this] { selectByPattern(); });
                add("split", m_split ? "One Pane\tF3" : "Two Panes\tF3", [this] { setSplit(!m_split); });
                add("new-tab", "New Tab\tCtrl+T", [this] { openTab(m_currentPath); });
                if (m_tabs.size() > 1) add("close-tab", "Close Tab\tCtrl+W", [this] { closeTab(m_tab); });
                if (isPlace(m_currentPath)) add("unpin-here", "Unpin This Folder", [this] { setPinned(m_currentPath, false); });
                else add("pin-here", "Pin This Folder to Places", [this] { setPinned(m_currentPath, true); });
                add("properties", "Properties", [this] { showProperties(m_currentPath); });
            }
        } else {
            add("empty-trash", "Empty Trash…", [this] { emptyTrash(); });
        }
        return out;
    }

    // Every entry the right-click menu can hold, by group, and whether it shows unless you say otherwise. The menu is
    // short by default: what is used every day. An entry that is switched off is not lost: it sits under More at the
    // menu's end, keeps its key, and comes back with a tick in "What This Menu Shows…".
    struct MenuEntry { const char* key; const char* group; const char* label; bool on; };
    static constexpr MenuEntry MenuEntries[] = {
        {"open", "Open", "Open", true}, {"open-tab", "Open", "Open in New Tab", true}, {"open-window", "Open", "Open in New Window", false},
        {"quick-look", "Open", "Quick look", true}, {"open-with", "Open", "Open With", true}, {"always-with", "Open", "Always Open With", false},
        {"show-in-folder", "Open", "Show in Its Folder", true}, {"wallpaper", "Open", "Set as Wallpaper", true},
        {"remind", "Open", "Remind Me of This…", false},
        {"archive-open", "Archives", "Open in Ark", true}, {"extract", "Archives", "Extract Here", true}, {"compress", "Archives", "Compress…", true},
        {"compress-program", "Archives", "Compress with Ark…", false},
        {"raven-send", "RAVEN, LOCKET and NOX", "Send with RAVEN…", true}, {"raven-to", "RAVEN, LOCKET and NOX", "RAVEN: send to a computer", true},
        {"locket-lock", "RAVEN, LOCKET and NOX", "LOCKET: lock", true}, {"locket-lock-for", "RAVEN, LOCKET and NOX", "LOCKET: lock for someone", true},
        {"locket-lock-password", "RAVEN, LOCKET and NOX", "LOCKET: lock with a password", true}, {"locket-unlock", "RAVEN, LOCKET and NOX", "LOCKET: unlock", true},
        {"locket-sign", "RAVEN, LOCKET and NOX", "LOCKET: sign", true}, {"locket-verify", "RAVEN, LOCKET and NOX", "LOCKET: check a signature", true},
        {"locket-key", "RAVEN, LOCKET and NOX", "LOCKET: make its key", true},
        {"nox-send", "RAVEN, LOCKET and NOX", "NOX: send", true}, {"nox-summarise", "RAVEN, LOCKET and NOX", "NOX: summarise", true},
        {"nox-rename", "RAVEN, LOCKET and NOX", "NOX: rename by content", true},
        {"siphon", "Edit", "Open in SIPHON", true},
        {"drive-share", "RAVEN, LOCKET and NOX", "Share on the Drive…", true}, {"drive-stop", "RAVEN, LOCKET and NOX", "Stop Keeping on the Drive", true},
        {"cut", "Edit", "Cut", true}, {"copy", "Edit", "Copy", true}, {"paste", "Edit", "Paste", true}, {"paste-link", "Edit", "Paste as Links", false},
        {"rename", "Edit", "Rename…", true}, {"rename-many", "Edit", "Rename several…", true}, {"duplicate", "Edit", "Duplicate", false},
        {"copy-path", "Edit", "Copy Path", false}, {"trash", "Edit", "Move to Trash", true}, {"undo", "Edit", "Undo", true},
        {"properties", "Edit", "Properties", true},
        {"select-all", "Selection", "Select All", false}, {"select-pattern", "Selection", "Select by Name…", false},
        {"invert-selection", "Selection", "Invert Selection", false},
        {"new-folder", "New", "New Folder…", true}, {"new-file", "New", "New File…", false}, {"template", "New", "New From Template", false},
        {"terminal", "New", "Open Terminal Here", true},
        {"pin", "Places and icons", "Pin to Places, Unpin", false}, {"pin-here", "Places and icons", "Pin This Folder, Unpin", false},
        {"change-icon", "Places and icons", "Change Icon…", false},
        {"copy-to-other", "Two panes and tabs", "Copy to the Other Pane", true}, {"move-to-other", "Two panes and tabs", "Move to the Other Pane", true},
        {"split", "Two panes and tabs", "Two Panes, One Pane", false}, {"new-tab", "Two panes and tabs", "New Tab", false},
        {"close-tab", "Two panes and tabs", "Close Tab", false},
        {"restore", "The Trash and lists", "Restore", true}, {"delete", "The Trash and lists", "Delete Permanently…", true},
        {"empty-trash", "The Trash and lists", "Empty Trash…", true}, {"forget", "The Trash and lists", "Forget (Recent)", true},
        {"raven-paste", "The Trash and lists", "RAVEN: send what was copied", true},
        {"queue-run", "The queue", "Run What Is Waiting", true}, {"queue-drop", "The queue", "Drop What Is Waiting", true},
    };
    // the entry an action belongs to: its id up to a colon (open-with:x.desktop is open-with), a pair under one name
    static QString menuKey(const QString& id) {
        QString key = id.section(':', 0, 0);
        return key == "unpin" ? QString("pin") : key == "unpin-here" ? QString("pin-here") : key;
    }
    bool menuShows(const QString& key) const {
        QJsonObject chosen = m_prefs.value("menu").toObject();
        if (chosen.contains(key)) return chosen.value(key).toBool();
        for (const MenuEntry& e : MenuEntries) if (key == e.key) return e.on;
        return true;                                                // not in the catalogue: never hidden
    }
    void setMenuShows(const QString& key, bool on) {
        QJsonObject chosen = m_prefs.value("menu").toObject();
        bool usual = true;
        for (const MenuEntry& e : MenuEntries) if (key == e.key) usual = e.on;
        if (on == usual) chosen.remove(key); else chosen.insert(key, on);      // only what differs from the default is kept
        m_prefs.insert("menu", chosen);
        savePrefs();
    }
    void openContextMenu(const QPoint& globalPos) {
        QMenu menu(this);
        QMap<QString, QMenu*> subs;
        QMenu* more = nullptr;
        QList<Act> hidden;
        for (const Act& a : actionsFor(selectedEntries())) {
            if (!menuShows(menuKey(a.id))) { hidden.append(a); continue; }
            if (a.sepBefore && !menu.isEmpty()) menu.addSeparator();
            QMenu* into = &menu;
            if (!a.menu.isEmpty()) {
                if (!subs.contains(a.menu)) subs.insert(a.menu, menu.addMenu(a.menu));
                into = subs[a.menu];
            }
            connect(into->addAction(a.label), &QAction::triggered, this, a.run);
        }
        // what is switched off, one step away, and the way to choose
        if (!menu.isEmpty()) menu.addSeparator();
        more = menu.addMenu("More");
        QMap<QString, QMenu*> moreSubs;
        for (const Act& a : hidden) {
            QMenu* into = more;
            if (!a.menu.isEmpty()) {
                if (!moreSubs.contains(a.menu)) moreSubs.insert(a.menu, more->addMenu(a.menu));
                into = moreSubs[a.menu];
            }
            connect(into->addAction(a.label), &QAction::triggered, this, a.run);
        }
        if (!hidden.isEmpty()) more->addSeparator();
        connect(more->addAction("What This Menu Shows…"), &QAction::triggered, this, [this] { showMenuSettings(); });
        menu.exec(globalPos);
    }
    // the menu's entries by group, a tick each; Back to the Default unticks what you chose
    void buildMenuSettings(QDialog& dlg) {
        dlg.setWindowTitle("What the Right-Click Menu Shows");
        auto* lay = new QVBoxLayout(&dlg);
        lay->setContentsMargins(px(18), px(16), px(18), px(14));
        lay->setSpacing(px(8));
        auto* head = new QLabel("Ticked entries show in the menu when they apply. The others wait under More at its end, and keep their keys.", &dlg);
        head->setObjectName("fmDialogDetail");
        head->setWordWrap(true);
        lay->addWidget(head);
        auto* list = new QListWidget(&dlg);
        list->setObjectName("fmDetails");
        auto fill = [this, list] {
            list->blockSignals(true);
            list->clear();
            QString group;
            for (const MenuEntry& e : MenuEntries) {
                if (group != e.group) {
                    group = e.group;
                    auto* headRow = new QListWidgetItem(group, list);
                    headRow->setFlags(Qt::NoItemFlags);
                    QFont f = headRow->font();
                    f.setBold(true);
                    headRow->setFont(f);
                    headRow->setForeground(QColor(m_theme.fgDim));
                }
                auto* row = new QListWidgetItem(e.label, list);
                row->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
                row->setData(RolePath, QString(e.key));
                row->setCheckState(menuShows(e.key) ? Qt::Checked : Qt::Unchecked);
            }
            list->blockSignals(false);
        };
        fill();
        connect(list, &QListWidget::itemChanged, &dlg, [this](QListWidgetItem* row) {
            if (!row->data(RolePath).toString().isEmpty()) setMenuShows(row->data(RolePath).toString(), row->checkState() == Qt::Checked);
        });
        lay->addWidget(list, 1);
        auto* buttons = new QDialogButtonBox(&dlg);
        auto* usual = buttons->addButton("Back to the Default", QDialogButtonBox::ResetRole);
        auto* shut = buttons->addButton(QDialogButtonBox::Close);
        usual->setAutoDefault(false);
        usual->setDefault(false);
        shut->setDefault(true);                                     // Enter closes; it does not undo your choices
        for (QAbstractButton* b : buttons->buttons()) b->setMinimumHeight(px(32));
        lay->addWidget(buttons);
        connect(usual, &QPushButton::clicked, &dlg, [this, fill] { m_prefs.remove("menu"); savePrefs(); fill(); });
        connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        holdSize(dlg, "menu");
    }
    void showMenuSettings() {
        QDialog dlg(this);
        buildMenuSettings(dlg);
        dlg.exec();
    }

public:
    // --list-actions and --action: the files named become the selection, then the same table answers
    void selectPaths(const QStringList& paths) {
        if (inSpace()) { m_panes[m_active].space->select(paths); return; }      // where they are: it need not be the folder the tree grows from
        if (paths.isEmpty()) { m_tree->clearSelection(); m_grid->clearSelection(); return; }
        QFileInfo first(paths.first());
        if (isPlainFolder(m_currentPath)) navigateTo(first.absolutePath(), true);   // in the Trash or in Recent: the rows of that view
        QSet<QString> want;
        for (const QString& p : paths) want.insert(QFileInfo(p).absoluteFilePath());
        selectRows([&](QTreeWidgetItem* it) { return want.contains(it->data(0, RolePath).toString()); },
                   [&](QListWidgetItem* it) { return want.contains(it->data(RolePath).toString()); });
    }
    // what the right click shows for the selection: the menu as it is ("actions"), what waits under More ("more"),
    // and with everything the table could offer whether shown or not ("all")
    QJsonObject listActions() {
        QJsonArray shown, more, all;
        for (const Act& a : actionsFor(selectedEntries())) {
            QJsonObject o{{"id", a.id}, {"label", a.label.section('\t', 0, 0)}, {"menu", a.menu}, {"key", menuKey(a.id)}};
            all.append(o);
            if (menuShows(menuKey(a.id))) shown.append(o); else more.append(o);
        }
        return QJsonObject{{"actions", shown}, {"more", more}, {"all", all}};
    }
    QJsonArray menuEntriesJson() const {
        QJsonArray out;
        for (const MenuEntry& e : MenuEntries)
            out.append(QJsonObject{{"key", e.key}, {"group", e.group}, {"label", e.label}, {"default", e.on}, {"shown", menuShows(e.key)}});
        return out;
    }
    void setMenuForTest(const QString& key, bool on) { setMenuShows(key, on); }
    void resetMenuForTest() { m_prefs.remove("menu"); savePrefs(); }
    bool runAction(const QString& id) {
        for (const Act& a : actionsFor(selectedEntries()))
            if (a.id == id) { a.run(); return true; }
        for (const Act& a : actionsFor({}))                         // one of the folder's own (a right click beside the rows)
            if (a.id == id) { m_tree->clearSelection(); m_grid->clearSelection(); a.run(); return true; }
        return false;
    }

private:
    int m_tools = 0;
};

} // namespace

// A label shows what it is given, letter for letter: a file named "<b>x" is that, and not an x in bold.
class PlainLabels : public QObject {
public:
    using QObject::QObject;
    bool eventFilter(QObject* o, QEvent* e) override {
        if (e->type() == QEvent::Polish)
            if (auto* label = qobject_cast<QLabel*>(o); label && label->textFormat() == Qt::AutoText) label->setTextFormat(Qt::PlainText);
        return QObject::eventFilter(o, e);
    }
};

// the queue without a window (tests, scripts): the jobs of a JSON file, one after another, then what became of them.
// A job that would have to ask skips instead: there is no one to ask.
static int runOps(int argc, char** argv, const QString& file) {
    QCoreApplication app(argc, argv);
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) { fprintf(stderr, "zoria-files: cannot read %s\n", qPrintable(file)); return 2; }
    const QJsonArray ops = QJsonDocument::fromJson(f.readAll()).object().value("ops").toArray();
    QJsonArray out;
    {
        fq::Queue queue;
        QList<int> cancelFirst, pausedFirst;
        for (const QJsonValue& v : ops) {
            QJsonObject o = v.toObject();
            fq::Job job;
            if (!fq::kindOf(o.value("kind").toString(), &job.kind)) { fprintf(stderr, "zoria-files: unknown kind\n"); return 2; }
            for (const QJsonValue& p : o.value("sources").toArray()) job.sources.append(p.toString());
            for (const QJsonValue& p : o.value("extra").toArray()) job.extra.append(p.toString());
            job.dest = o.value("dest").toString();
            job.policy = fq::policyOf(o.value("policy").toString());
            if (job.policy == fq::Policy::Ask) job.policy = fq::Policy::Skip;
            job.cancelAtBytes = qint64(o.value("cancelAtBytes").toDouble(-1));
            int id = queue.add(job);
            if (o.value("cancel").toBool()) cancelFirst.append(id);
            if (o.value("pause").toBool()) { queue.pause(id, true); pausedFirst.append(id); }
        }
        for (int id : cancelFirst) queue.cancel(id);
        // a job asked to pause: two readings a while apart must find it standing still; then it is let go on
        QHash<int, bool> stoodStill;
        if (!pausedFirst.isEmpty()) {
            QThread::msleep(150);
            QHash<int, qint64> first;
            for (const fq::Job& j : queue.snapshot()) first.insert(j.id, j.done);
            QThread::msleep(250);
            for (const fq::Job& j : queue.snapshot()) if (pausedFirst.contains(j.id)) stoodStill.insert(j.id, j.paused && !j.finished() && j.done == first.value(j.id));
            for (int id : pausedFirst) queue.pause(id, false);
        }
        while (!queue.idle()) QThread::msleep(10);
        for (const fq::Job& j : queue.snapshot()) {
            QJsonObject o = j.toJson();
            if (stoodStill.contains(j.id)) o.insert("stoodStill", stoodStill.value(j.id));
            out.append(o);
        }
    }
    QByteArray text = QJsonDocument(out).toJson(QJsonDocument::Compact);
    fwrite(text.constData(), 1, size_t(text.size()), stdout);
    fputc('\n', stdout);
    return 0;
}

// "--choose program": which program opens this (files_openwith.hpp), asked in a small window of its own
static void questionIcons(const apptheme::Theme& t) {
    QStringList dirs = QIcon::themeSearchPaths();
    for (const QString& d : {QDir::homePath() + "/.local/share/icons", QString("/usr/share/icons")}) if (!dirs.contains(d)) dirs.append(d);
    QIcon::setThemeSearchPaths(dirs);
    const QString icons = detectSystemIconTheme(shellRoot(), t);
    if (!icons.isEmpty()) QIcon::setThemeName(icons);
}

static int askScreen(const QStringList& args) {
    QString from, name, steps, shot;
    QList<askscreen::Screen> made;                                  // tests: screens said by hand, NAME:WIDTHxHEIGHT[:PICTURE]
    QStringList models;
    bool testing = false;
    for (int i = 0; i < args.size(); ++i) {
        auto next = [&] { return i + 1 < args.size() ? args[++i] : QString(); };
        if (args[i] == "--choose") next();
        else if (args[i] == "--from") from = next();
        else if (args[i] == "--from-name") name = next();
        else if (args[i] == "--shot") shot = next();
        else if (args[i] == "--screen-for-test") steps = next(), testing = true;
        else if (args[i] == "--screens") {
            for (const QString& one : next().split(',', Qt::SkipEmptyParts)) {
                const QStringList part = one.split(':'), size = part.value(1).split('x');
                const QSize s(size.value(0).toInt(), size.value(1).toInt());
                made.append({part[0], {}, QString("%1 × %2").arg(s.width()).arg(s.height()), s, QImage(part.value(2))});
                models << part.value(3);
            }
            askscreen::nameAll(made, models);
        }
    }
    if (!from.isEmpty()) for (const openwith::App& a : openwith::readApps()) if (a.id == from || a.id == from + ".desktop") name = a.name;
    if (testing && made.isEmpty()) return 1;
    const apptheme::Theme t = apptheme::load();
    questionIcons(t);
    const QList<askscreen::Screen> all = made.isEmpty() ? askscreen::readScreens() : made;
    if (all.isEmpty()) return 1;
    askscreen::Asker win(all, name, t);
    if (testing || !shot.isEmpty()) {
        win.drive(steps);
        if (!shot.isEmpty()) { static_cast<QDialog&>(win).show(); QApplication::processEvents(); return win.grab().save(shot) ? 0 : 1; }
        if (win.chosen().isEmpty()) { printf("%s\n", QJsonDocument(win.state()).toJson(QJsonDocument::Compact).constData()); return 1; }
    } else {
        win.holdOff(600);
        if (win.exec() != QDialog::Accepted || win.chosen().isEmpty()) return 1;
    }
    printf("%s\n", qPrintable(win.chosen()));
    return 0;
}

static int askConsent(const QStringList& args) {
    askconsent::Question q;
    QString steps, shot;
    bool testing = false;
    for (int i = 0; i < args.size(); ++i) {
        auto next = [&] { return i + 1 < args.size() ? args[++i] : QString(); };
        if (args[i] == "--choose") next();
        else if (args[i] == "--about") q.about = next();
        else if (args[i] == "--lasting") q.lasting = true;
        else if (args[i] == "--from-name") q.who = next();
        else if (args[i] == "--title") q.title = next();
        else if (args[i] == "--subtitle") q.subtitle = next();
        else if (args[i] == "--body") q.body = next();
        else if (args[i] == "--name") q.name = next();
        else if (args[i] == "--login") q.login = next();
        else if (args[i] == "--picture") q.picture = next();
        else if (args[i] == "--reason") q.reason = next();
        else if (args[i] == "--shot") shot = next();
        else if (args[i] == "--consent-for-test") steps = next(), testing = true;
    }
    const apptheme::Theme t = apptheme::load();
    questionIcons(t);
    askconsent::Asker win(q, t);
    if (testing || !shot.isEmpty()) {
        win.drive(steps);
        if (!shot.isEmpty()) { win.show(); QApplication::processEvents(); return win.grab().save(shot) ? 0 : 1; }
        if (win.answer().isEmpty()) { printf("%s\n", QJsonDocument(win.state()).toJson(QJsonDocument::Compact).constData()); return 1; }
    } else {
        win.holdOff(600);
        if (win.exec() != QDialog::Accepted || win.answer().isEmpty()) return 1;
    }
    printf("%s\n", qPrintable(win.answer()));
    return 0;
}

static int askProgram(const QStringList& args) {
    openwith::Ask ask;
    QString steps, shot;
    bool testing = false;
    for (int i = 0; i < args.size(); ++i) {
        auto next = [&] { return i + 1 < args.size() ? args[++i] : QString(); };
        if (args[i] == "--choose") next();
        else if (args[i] == "--mime") ask.mime = next();
        else if (args[i] == "--for") ask.target = next();
        else if (args[i] == "--from") ask.from = next();
        else if (args[i] == "--usual") ask.usual = next();
        else if (args[i] == "--program-for-test") steps = next(), testing = true;
        else if (args[i] == "--shot") shot = next();
        else if (!args[i].startsWith("--")) ask.fits.append(args[i]);
    }
    const apptheme::Theme t = apptheme::load();
    questionIcons(t);
    openwith::Chooser win(ask, t);
    if (testing || !shot.isEmpty()) {
        win.drive(steps);
        if (!shot.isEmpty()) { win.show(); QApplication::processEvents(); return win.grab().save(shot) ? 0 : 1; }
        if (win.chosen().isEmpty()) { printf("%s\n", QJsonDocument(win.state()).toJson(QJsonDocument::Compact).constData()); return 1; }
    } else if (win.exec() != QDialog::Accepted || win.chosen().isEmpty()) return 1;
    printf("%s\n", qPrintable(win.chosen().chopped(8)));                // without .desktop, as the portal names programs
    if (win.forGood()) printf("always\n");
    return 0;
}

int main(int argc, char** argv) {
    // "--touch PLACE": look at a place once and say whether it is there. What a window sends to have the system mount
    // a drive of its own, so that a drive that does not answer holds this small process and not the window.
    if (argc == 3 && QByteArray(argv[1]) == "--touch") { struct stat st; return stat((QByteArray(argv[2]) + "/.").constData(), &st) == 0 ? 0 : 1; }
    for (int i = 1; i + 1 < argc; ++i)
        if (QString::fromLocal8Bit(argv[i]) == "--run-ops") return runOps(argc, argv, QString::fromLocal8Bit(argv[i + 1]));
    // INDEX supplies its own Fusion palette and icons. Initialising KDE's platform
    // theme outside Plasma can hang the first window. Keep child apps on their
    // original platform theme.
    const auto platformTheme = qgetenv("QT_QPA_PLATFORMTHEME");
    const bool ownTheme = platformTheme == "kde" && !qEnvironmentVariableIsSet("KDE_FULL_SESSION");
    if (ownTheme) qputenv("QT_QPA_PLATFORMTHEME", "basic");
    QApplication app(argc, argv);
    if (ownTheme) qputenv("QT_QPA_PLATFORMTHEME", platformTheme);
    app.installEventFilter(new PlainLabels(&app));
    app.setApplicationName(INDEX_APP);
    app.setDesktopFileName(INDEX_APP);
    app.setStyle(QStyleFactory::create("Fusion"));
    appdialogs::install(&app, apptheme::load().uiScale);         // any dialog without a kind of its own: the common least

    if (const int i = int(app.arguments().indexOf("--choose")); i > 0 && app.arguments().value(i + 1) == "program") return askProgram(app.arguments().mid(1));
    else if (i > 0 && app.arguments().value(i + 1) == "screen") return askScreen(app.arguments().mid(1));
    else if (i > 0 && app.arguments().value(i + 1) == "consent") return askConsent(app.arguments().mid(1));

    QString target;
    QString selectPath;
    bool dumpJson = false, moveHere = false;
    QString shot, action, dropOn;
    QStringList droppedFiles;
    bool drop = false, icons = false, completing = false, hold = false, placing = false;
    QString placePath, placeBefore, search, chmodLetters, chmodPath, mount, unmount;
    bool eject = false, split = false, right = false, closing = false;
    QString splitOther, askShape, lookAt, dialogPictures;
    bool dialogs = false, pacing = false, typing = false, menuEntries = false, menuDefault = false;
    QList<QPair<QString, bool>> menuChanges;
    QString typed;
    QStringList typedKeys;
    double paceRate = 0;
    qint64 paceLeft = 0;
    QStringList outside, outsideAfter;
    int queueDemo = 0, tidy = -2;
    QList<int> headerClicks;
    bool lazyThumbs = false;
    int quitAfter = -1;                                             // tests: the window as you would have it, closed by itself after this long
    QStringList chosenViews;
    QList<int> zoomSteps, wheels;                                  // --zoom-by, --wheel-for-test (tests)
    QString connectTo, disconnectFrom;
    QString chooseKind, chooseTitle, chooseTest, chooseName;
    QStringList chooseFilters;
    int chooseFilterAt = 0;
    bool chooseMultiple = false, chooseBarTest = false;
    QStringList openInTree, dragNames, dropFiles;
    QString dropOnto, dropMods;
    bool dragTest = false, dropTest = false, dropExternal = false;
    bool chooseTesting = false;
    auto changeOutside = [](const QStringList& changes) {          // as another program would: "+PATH" makes a file, "-PATH" removes one
        for (const QString& change : changes) {
            if (change.startsWith('+')) { QFile f(change.mid(1)); if (f.open(QIODevice::WriteOnly)) f.write("made outside"); }
            else if (change.startsWith('-')) QFile::remove(change.mid(1));
        }
    };
    bool looking = false;
    QStringList copied, thenActions;
    QString view, complete, properties, iconName, iconDir;
    bool listActions = false;
    QStringList picked;
    QStringList takeIn;
    const QStringList args = app.arguments().mid(1);
    for (int i = 0; i < args.size(); ++i) {
        if (args[i] == "--select" && i + 1 < args.size()) selectPath = args[++i];
        else if (args[i] == "--open" && i + 1 < args.size()) target = args[++i];
        else if (args[i] == "--dump-json") dumpJson = true;
        else if (args[i] == "--shot" && i + 1 < args.size()) shot = args[++i];
        else if (args[i] == "--drop-on" && i + 1 < args.size()) {
            dropOn = args[++i];
            drop = true;
            while (i + 1 < args.size() && !args[i + 1].startsWith("--")) droppedFiles.append(args[++i]);
        }
        else if (args[i] == "--move") moveHere = true;
        else if (args[i] == "--icons") icons = true;
        else if (args[i] == "--hold") hold = true;
        else if (args[i] == "--outside" && i + 1 < args.size()) { while (i + 1 < args.size() && !args[i + 1].startsWith("--")) outside.append(args[++i]); }
        else if (args[i] == "--then-outside" && i + 1 < args.size()) { while (i + 1 < args.size() && !args[i + 1].startsWith("--")) outsideAfter.append(args[++i]); }
        else if (args[i] == "--look-at" && i + 1 < args.size()) { lookAt = args[++i]; looking = true; }
        else if (args[i] == "--ask-shape" && i + 1 < args.size()) askShape = args[++i];
        else if (args[i] == "--menu-entries") menuEntries = true;
        else if ((args[i] == "--menu-on" || args[i] == "--menu-off") && i + 1 < args.size()) menuChanges.append({args[i + 1], args[i] == "--menu-on"}), ++i;
        else if (args[i] == "--menu-default") menuDefault = true;
        else if (args[i] == "--type-path" && i + 1 < args.size()) { typed = args[++i]; typing = true; while (i + 1 < args.size() && !args[i + 1].startsWith("--")) typedKeys.append(args[++i]); }
        else if (args[i] == "--pace" && i + 2 < args.size()) { paceRate = args[++i].toDouble(); paceLeft = args[++i].toLongLong(); pacing = true; }
        else if (args[i] == "--dialogs") { dialogs = true; if (i + 1 < args.size() && !args[i + 1].startsWith("--")) dialogPictures = args[++i]; }
        else if (args[i] == "--close") closing = true;
        else if (args[i] == "--lazy-thumbs") lazyThumbs = true;
        else if (args[i] == "--quit-after" && i + 1 < args.size()) quitAfter = args[++i].toInt();
        else if (args[i] == "--connect" && i + 1 < args.size()) connectTo = args[++i];
        else if (args[i] == "--choose" && i + 1 < args.size()) chooseKind = args[++i];
        else if (args[i] == "--multiple") chooseMultiple = true;
        else if (args[i] == "--filter" && i + 1 < args.size()) chooseFilters.append(args[++i]);
        else if (args[i] == "--filter-current" && i + 1 < args.size()) chooseFilterAt = args[++i].toInt();
        else if (args[i] == "--name" && i + 1 < args.size()) chooseName = args[++i];
        else if (args[i] == "--choose-bar-for-test") chooseBarTest = true;
        else if (args[i] == "--open-in-tree") { while (i + 1 < args.size() && !args[i + 1].startsWith("--")) openInTree.append(args[++i]); }
        else if (args[i] == "--drag-for-test") { dragTest = true; while (i + 1 < args.size() && !args[i + 1].startsWith("--")) dragNames.append(args[++i]); }
        else if (args[i] == "--drop-for-test" && i + 2 < args.size()) {   // --drop-for-test ONTO none|shift|ctrl|external FILES...
            dropTest = true; dropOnto = args[++i]; dropMods = args[++i];
            if (dropMods == "external") { dropExternal = true; dropMods = "none"; }
            while (i + 1 < args.size() && !args[i + 1].startsWith("--")) dropFiles.append(args[++i]);
        }
        else if (args[i] == "--title" && i + 1 < args.size()) chooseTitle = args[++i];
        else if (args[i] == "--choose-for-test" && i + 1 < args.size()) { chooseTest = args[++i]; chooseTesting = true; }
        else if (args[i] == "--disconnect" && i + 1 < args.size()) disconnectFrom = args[++i];
        else if (args[i] == "--choose-view" && i + 1 < args.size()) chosenViews.append(args[++i]);
        else if (args[i] == "--click-header") { while (i + 1 < args.size() && !args[i + 1].startsWith("--")) headerClicks.append(args[++i].toInt()); }
        else if (args[i] == "--queue-demo") { queueDemo = 11; if (i + 1 < args.size() && !args[i + 1].startsWith("--")) queueDemo = args[++i].toInt(); }
        else if (args[i] == "--tidy" && i + 1 < args.size()) tidy = args[++i].toInt();
        else if (args[i] == "--split") { split = true; if (i + 1 < args.size() && !args[i + 1].startsWith("--")) splitOther = args[++i]; }
        else if (args[i] == "--right") right = true;
        else if (args[i] == "--search" && i + 1 < args.size()) search = args[++i];
        else if (args[i] == "--chmod" && i + 2 < args.size()) { chmodLetters = args[++i]; chmodPath = args[++i]; }
        else if (args[i] == "--mount" && i + 1 < args.size()) mount = args[++i];
        else if (args[i] == "--unmount" && i + 1 < args.size()) unmount = args[++i];
        else if (args[i] == "--eject" && i + 1 < args.size()) { unmount = args[++i]; eject = true; }
        else if (args[i] == "--place-before" && i + 2 < args.size()) { placePath = args[++i]; placeBefore = args[++i]; placing = true; }
        else if (args[i] == "--copied" && i + 1 < args.size()) { while (i + 1 < args.size() && !args[i + 1].startsWith("--")) copied.append(args[++i]); }
        else if (args[i] == "--then" && i + 1 < args.size()) thenActions.append(args[++i]);
        else if (args[i] == "--view" && i + 1 < args.size()) view = args[++i];
        else if (args[i] == "--zoom-by" && i + 1 < args.size()) zoomSteps.append(args[++i].toInt());
        else if (args[i] == "--wheel-for-test" && i + 1 < args.size()) wheels.append(args[++i].toInt());
        else if (args[i] == "--complete" && i + 1 < args.size()) { complete = args[++i]; completing = true; }
        else if (args[i] == "--properties" && i + 1 < args.size()) properties = args[++i];
        else if (args[i] == "--set-icon" && i + 2 < args.size()) { iconName = args[++i]; iconDir = args[++i]; }
        else if (args[i] == "--list-actions" || (args[i] == "--action" && i + 1 < args.size())) {
            if (args[i] == "--action") action = args[++i]; else listActions = true;
            while (i + 1 < args.size() && !args[i + 1].startsWith("--")) picked.append(args[++i]);
        }
        else if ((args[i] == "--copy-here" || args[i] == "--move-here") && i + 1 < args.size()) {
            moveHere = args[i] == "--move-here";
            while (i + 1 < args.size() && !args[i + 1].startsWith("--")) takeIn.append(args[++i]);
        }
        else if (!args[i].startsWith('-')) target = args[i];
    }
    if (target.startsWith("file://")) target = QUrl(target).toLocalFile();
    if (isRecentUri(target)) selectPath.clear();
    if (selectPath.startsWith("file://")) selectPath = QUrl(selectPath).toLocalFile();

    FileManagerWindow::thumbsByNeedForTest(lazyThumbs);
    FileManagerWindow win(target, selectPath);
    if (dumpJson || listActions || !action.isEmpty() || !shot.isEmpty() || drop) {
        win.ready();
        if (isRavenUri(target)) win.open(target);                  // a computer is only known once RAVEN has answered
    }
    if (icons) win.showIcons();
    if (!chooseKind.isEmpty()) {
        win.beChooser(chooseKind, chooseTitle, chooseMultiple, chooseFilters, chooseFilterAt, chooseName);
    } else {
        if (target.isEmpty() && selectPath.isEmpty()) win.restoreTabs();
        win.restoreSplit();
    }
    if (dragTest || dropTest) {
        if (!view.isEmpty()) win.showView(view);
        if (!openInTree.isEmpty()) win.openInSpaceForTest(openInTree);
        QJsonObject o = dragTest ? win.dragForTest(dragNames) : win.dropForTest(dropFiles, dropOnto, dropMods, dropExternal);
        QByteArray text = QJsonDocument(o).toJson(QJsonDocument::Compact);
        fwrite(text.constData(), 1, size_t(text.size()), stdout);
        fputc('\n', stdout);
        return 0;
    }
    if (chooseBarTest) {
        QByteArray text = QJsonDocument(win.chooseBarForTest()).toJson(QJsonDocument::Compact);
        fwrite(text.constData(), 1, size_t(text.size()), stdout);
        fputc('\n', stdout);
        return 0;
    }
    if (chooseTesting) {                                          // tests: what CHOOSE would print, and how
        win.chooseForTest(chooseTest);
        if (win.chosen().isEmpty()) return 1;
        printf("%s\n", qPrintable(win.chosen()));
        return 0;
    }
    if (split) win.splitForTest(splitOther, right);
    if (!askShape.isNull()) {                                     // how the question for this name would open: tests
        QByteArray text = QJsonDocument(win.askShapeForTest(askShape, shot)).toJson(QJsonDocument::Compact);
        fwrite(text.constData(), 1, size_t(text.size()), stdout);
        fputc('\n', stdout);
        return 0;
    }
    if (menuDefault) win.resetMenuForTest();
    for (const auto& change : menuChanges) win.setMenuForTest(change.first, change.second);      // as ticking it in the settings
    if (menuEntries) {
        QByteArray text = QJsonDocument(win.menuEntriesJson()).toJson(QJsonDocument::Compact);
        fwrite(text.constData(), 1, size_t(text.size()), stdout);
        fputc('\n', stdout);
        return 0;
    }
    if (typing) {
        win.ready();
        QByteArray text = QJsonDocument(win.typeForTest(typed, typedKeys)).toJson(QJsonDocument::Compact);
        fwrite(text.constData(), 1, size_t(text.size()), stdout);
        fputc('\n', stdout);
        return 0;
    }
    if (pacing) { printf("%s\n", qPrintable(win.paceForTest(paceRate, paceLeft))); return 0; }
    if (dialogs) {                                                // every dialog there is, measured: tests
        win.show();
        QByteArray text = QJsonDocument(win.dialogsForTest(dialogPictures)).toJson(QJsonDocument::Compact);
        fwrite(text.constData(), 1, size_t(text.size()), stdout);
        fputc('\n', stdout);
        return 0;
    }
    if (hold) win.setHold(true);
    if (looking) win.lookAtForTest(lookAt);
    if (!outside.isEmpty()) { win.waitForTest(50); changeOutside(outside); win.waitForTest(900); }
    if (!chmodPath.isEmpty()) return win.chmodForTest(chmodPath, chmodLetters) ? 0 : 1;
    if (!search.isEmpty()) win.searchForTest(search);
    for (int column : headerClicks) win.clickHeaderForTest(column);
    if (tidy > -2) win.tidyAfterForTest(tidy);
    if (queueDemo > 0) win.queueDemoForTest(queueDemo);
    if (!connectTo.isEmpty()) win.connectForTest(connectTo);
    if (!disconnectFrom.isEmpty()) win.disconnectForTest(disconnectFrom);
    if (!mount.isEmpty()) win.mountForTest(mount);
    if (!unmount.isEmpty()) win.unmountForTest(unmount, eject);
    if (placing) win.placeBeforeForTest(placePath, placeBefore);
    if (!copied.isEmpty()) win.setCopied(copied);
    if (!view.isEmpty()) win.showView(view);
    for (const QString& v : chosenViews) win.chooseViewForTest(v);
    if (!openInTree.isEmpty()) win.openInSpaceForTest(openInTree);
    for (int by : zoomSteps) win.zoomForTest(by);
    for (int d : wheels) win.wheelForTest(d);
    if (completing || !properties.isEmpty()) {                    // what the path field would offer; what Properties would say
        QJsonDocument doc = completing ? QJsonDocument(win.completionsJson(complete)) : QJsonDocument(win.propertiesJson(properties));
        QByteArray text = doc.toJson(QJsonDocument::Compact);
        fwrite(text.constData(), 1, size_t(text.size()), stdout);
        fputc('\n', stdout);
        return 0;
    }
    if (!iconDir.isEmpty()) { win.ready(); win.setIconOf(iconDir, iconName); }
    if (drop) win.dropOn(dropOn, droppedFiles, moveHere);
    if (!takeIn.isEmpty()) win.takeIn(takeIn, moveHere);
    if (listActions || !action.isEmpty()) {                       // what the right click would offer, or one of them done
        win.settle();                                               // what was dropped or handed over first has ended by now
        win.selectPaths(picked);
        QJsonObject out;
        if (listActions) out = win.listActions();
        else {
            out.insert("ran", win.runAction(action));
            win.settle();
            if (!outsideAfter.isEmpty()) { changeOutside(outsideAfter); win.waitForTest(900); }
            if (closing) win.closeForTest();                      // as when the window is closed: what it remembers is written
            for (const QString& next : thenActions) {              // --then ID: more of them, one after another, in the same window
                if (next.startsWith("filter:=")) { win.filterForTest(next.mid(8)); continue; }                 // as typed in the filter
                if (next.startsWith("elsewhere:=")) { win.copiedElsewhereForTest(next.mid(11)); continue; }    // as copied in another program
                out.insert("ran:" + next, win.runAction(next));
                win.settle();
            }
            out.insert("state", win.dumpState());
        }
        QByteArray text = QJsonDocument(out).toJson(QJsonDocument::Compact);
        fwrite(text.constData(), 1, size_t(text.size()), stdout);
        fputc('\n', stdout);
        return 0;
    }
    if (!shot.isEmpty()) {                                        // a picture of the window, for looking at it offscreen
        win.show();
        win.settle();
        QCoreApplication::processEvents();
        return win.grab().save(shot) ? 0 : 1;
    }
    if (dumpJson) {
        win.settle();
        QByteArray out = QJsonDocument(win.dumpState()).toJson(QJsonDocument::Compact);
        fwrite(out.constData(), 1, size_t(out.size()), stdout);
        fputc('\n', stdout);
        return 0;
    }
    win.show();
    if (quitAfter >= 0) QTimer::singleShot(quitAfter, &win, [&win] { win.close(); QCoreApplication::quit(); });
    int code = app.exec();
    if (win.chooser()) {                                          // the chooser's answer: the path, or exit 1 for nothing
        if (win.chosen().isEmpty()) return 1;
        printf("%s\n", qPrintable(win.chosen()));
        return 0;
    }
    return code;
}
