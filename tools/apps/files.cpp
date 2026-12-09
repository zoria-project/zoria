// files.cpp — bin/revish-files (ROADMAP 40): INDEX (Inventory, Navigation, Deletion, EXtraction; the user's name),
// ReviSH's own file manager, in Qt 6. It follows the active preset, icon
// theme and UI scale; keyboard navigation, rename, the Trash; Space is Quick look; the right click sends files to
// RAVEN, LOCKET and NOX and works with archives. Everything that copies, moves, deletes, restores, unpacks or packs
// goes through the action queue (files_queue.hpp): shown with its progress at the bottom of the window, cancellable,
// and never writing over anything without being told.
//
//   revish-files [FOLDER | trash:///] [--select FILE] [--copy-here FILE... | --move-here FILE...] [--dump-json]
//   revish-files [FOLDER] --list-actions [FILE...]     what the right click offers for these files, as JSON
//   revish-files [FOLDER] --action ID [FILE...]        do one of them, wait for it, print what became of it
//   revish-files [FOLDER] --shot PICTURE.png           a picture of the window (offscreen)
//   revish-files [FOLDER] --drop-on TARGET FILE... [--move]   as if the files were dropped on a folder, a place or
//                                                      one of RAVEN's computers (raven://ID)
//   revish-files --run-ops FILE.json      the queue without a window: {"ops": [{"kind": "copy", "sources": [...],
//                                         "dest": "...", "policy": "skip|keep-both|replace", ...}]}; prints the jobs
#include "apptheme.hpp"
#include "files_queue.hpp"

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QDateTime>
#include <QDir>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QMimeDatabase>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QShortcut>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStorageInfo>
#include <QStyleFactory>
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
    QString told = qEnvironmentVariable("REVISH_FILES_ROOT");      // tests: a root of stand-in scripts
    if (!told.isEmpty()) return told;
    QDir d(QCoreApplication::applicationDirPath());
    d.cdUp();
    if (QFileInfo::exists(d.filePath("shell.qml"))) return d.absolutePath();
    if (QFileInfo::exists("/usr/share/revish/shell.qml")) return "/usr/share/revish";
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
bool isPlainFolder(const QString& p) { return !isTrashUri(p) && !isRavenUri(p); }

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
    QString helper = root + "/bin/revish-helper";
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
class EntryItem : public QTreeWidgetItem {
public:
    using QTreeWidgetItem::QTreeWidgetItem;
    bool operator<(const QTreeWidgetItem& other) const override {
        bool mine = data(0, RoleIsDir).toBool(), theirs = other.data(0, RoleIsDir).toBool();
        bool down = treeWidget() && treeWidget()->header()->sortIndicatorOrder() == Qt::DescendingOrder;
        if (mine != theirs) return down ? !mine : mine;
        int col = treeWidget() ? treeWidget()->sortColumn() : 0;
        if (col == 1) return data(0, RoleSize).toLongLong() < other.data(0, RoleSize).toLongLong();
        return QString::localeAwareCompare(text(col).toLower(), other.text(col).toLower()) < 0;
    }
};

// A view that gives its files to a drag and takes dropped ones: what was dropped, on which path (empty: on the view
// itself), and whether to move (Shift) rather than copy.
template <class Base>
class DropView : public Base {
public:
    using Base::Base;
    std::function<void(const QStringList&, const QString&, bool)> dropped;
    std::function<QString(const QPoint&)> pathAt;
    std::function<QStringList()> dragging;

protected:
    void dragEnterEvent(QDragEnterEvent* e) override { if (e->mimeData()->hasUrls()) e->acceptProposedAction(); else e->ignore(); }
    void dragMoveEvent(QDragMoveEvent* e) override { if (e->mimeData()->hasUrls()) e->acceptProposedAction(); else e->ignore(); }
    void dropEvent(QDropEvent* e) override {
        QStringList files;
        for (const QUrl& u : e->mimeData()->urls())
            if (u.isLocalFile()) files.append(u.toLocalFile());
        if (files.isEmpty() || !dropped) { e->ignore(); return; }
        dropped(files, pathAt ? pathAt(e->position().toPoint()) : QString(), e->modifiers().testFlag(Qt::ShiftModifier));
        e->setDropAction(Qt::CopyAction);                           // the queue does the work; the source is told nothing was moved
        e->accept();
    }
    void startDrag(Qt::DropActions) override {
        QStringList paths = dragging ? dragging() : QStringList();
        if (paths.isEmpty()) return;
        QList<QUrl> urls;
        for (const QString& p : paths) urls.append(QUrl::fromLocalFile(p));
        auto* mime = new QMimeData();
        mime->setUrls(urls);
        auto* drag = new QDrag(this);
        drag->setMimeData(mime);
        drag->exec(Qt::CopyAction | Qt::MoveAction, Qt::CopyAction);
    }
};

class FileManagerWindow : public QMainWindow {
public:
    explicit FileManagerWindow(const QString& initialTarget, const QString& selectPath)
        : m_root(shellRoot()), m_theme(apptheme::load()) {
        setObjectName("revish-files");
        setWindowTitle("INDEX");

        QStringList searchPaths = QIcon::themeSearchPaths();
        QString userIcons = QDir::homePath() + "/.local/share/icons";
        if (!searchPaths.contains(userIcons)) searchPaths.prepend(userIcons);
        if (!searchPaths.contains("/usr/share/icons")) searchPaths.append("/usr/share/icons");
        QIcon::setThemeSearchPaths(searchPaths);

        buildUi();
        applyTheme(m_theme);
        ravenAsk();
        m_ravenTimer = new QTimer(this);
        m_ravenTimer->setInterval(2500);
        connect(m_ravenTimer, &QTimer::timeout, this, [this] { if (isVisible()) ravenAsk(); });
        m_ravenTimer->start();
        apptheme::watch(this, [this](const apptheme::Theme& next) {
            m_theme = next;
            applyTheme(m_theme);
            refresh();
        });

        if (!selectPath.isEmpty()) {
            QFileInfo sfi(selectPath);
            navigateTo(sfi.isDir() ? sfi.absoluteFilePath() : sfi.absolutePath(), true, sfi.absoluteFilePath());
        } else if (isTrashUri(initialTarget)) {
            navigateTo("trash:///", true);
        } else {
            QFileInfo fi(initialTarget.isEmpty() ? QDir::homePath() : initialTarget);
            navigateTo(fi.exists() && fi.isDir() ? fi.absoluteFilePath() : QDir::homePath(), true);
        }
    }

    QJsonObject dumpState() const {
        QJsonArray arr;
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
            auto* it = m_tree->topLevelItem(i);
            arr.append(QJsonObject{
                {"name", it->text(0)},
                {"path", it->data(0, RolePath).toString()},
                {"isDir", it->data(0, RoleIsDir).toBool()}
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
            {"status", m_statusLabel->text()},
            {"title", windowTitle()},
            {"queue", queueJson()},
            {"queuePanel", QJsonObject{{"shown", !m_queuePanel->isHidden()}, {"rows", int(m_rows.size())}, {"head", m_queueHead->text()}}}
        };
    }

    QJsonArray placesJson() const {
        QJsonArray out;
        for (int i = 0; i < m_places->count(); ++i)
            out.append(QJsonObject{{"label", m_places->item(i)->text()}, {"path", m_places->item(i)->data(RolePath).toString()}});
        return out;
    }
    void open(const QString& target) { navigateTo(target, true); }
    // --drop-on: the same as files let go over a place in the sidebar or a folder
    void dropOn(const QString& target, const QStringList& files, bool move) { handleDrop(files, target, move); }
    // RAVEN's answer is waited for before anything is looked at (--dump-json, --list-actions, --shot)
    void ready() {
        m_unattended = true;
        while (m_ravenAsking) { QThread::msleep(5); QCoreApplication::processEvents(); }
    }

    // files handed over on the command line (--copy-here, --move-here): jobs into the folder shown
    void takeIn(const QStringList& sources, bool move) { enqueue(move ? fq::Kind::Move : fq::Kind::Copy, sources, m_currentPath); }
    // --dump-json: there is no one to answer, so a job that asks skips; returns once the queue has nothing left
    void settle() {
        m_unattended = true;
        while (!m_queue.idle() || m_tools > 0) { QThread::msleep(10); pollQueue(); QCoreApplication::processEvents(); }
        pollQueue();
    }

protected:
    void closeEvent(QCloseEvent* event) override {
        if (!m_queue.idle() &&
            QMessageBox::question(this, "INDEX", "The queue is still working. Closing the window cancels what is left; "
                                  "what is already done stays.", QMessageBox::Close | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Close) {
            event->ignore();
            return;
        }
        QMainWindow::closeEvent(event);
    }

    bool eventFilter(QObject* watched, QEvent* event) override {
        if ((watched == m_tree || watched == m_grid) && event->type() == QEvent::KeyPress) {
            auto* ke = static_cast<QKeyEvent*>(event);
            if (ke->key() == Qt::Key_Space && ke->modifiers() == Qt::NoModifier) {
                triggerQuickLook();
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
                renameSelected();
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
    QStringList m_clipPaths;
    bool m_clipCut = false;
    QMimeDatabase m_mimes;
    QFileIconProvider m_iconProvider;

    QWidget* m_toolbar = nullptr;
    QToolButton *m_backBtn = nullptr, *m_fwdBtn = nullptr, *m_upBtn = nullptr, *m_homeBtn = nullptr;
    QLineEdit *m_pathEdit = nullptr, *m_filterEdit = nullptr;
    QPushButton *m_newDirBtn = nullptr, *m_viewBtn = nullptr, *m_hiddenBtn = nullptr, *m_emptyTrashBtn = nullptr;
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
    struct QueueRow { QWidget* box = nullptr; QLabel *title = nullptr, *detail = nullptr; QProgressBar* bar = nullptr; QPushButton* cancel = nullptr; };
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

    QIcon resolveIcon(const QString& themeIcon, const QString& pixelName, const QFileInfo* fi = nullptr) const {
        if (m_theme.iconStyle == "pixel" && !pixelName.isEmpty()) {
            QString p32 = m_root + "/assets/pixel-icons/32/" + pixelName + ".png";
            if (QFileInfo::exists(p32)) return QIcon(p32);
        }
        if (!themeIcon.isEmpty()) {
            QIcon ic = QIcon::fromTheme(themeIcon);
            if (!ic.isNull()) return ic;
        }
        if (fi) {
            if (fi->isDir()) {
                QIcon f = QIcon::fromTheme("folder");
                if (!f.isNull()) return f;
            } else {
                QMimeType mt = m_mimes.mimeTypeForFile(*fi);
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

        auto makeNav = [&](const QString& txt, const QString& tip) {
            auto* b = new QToolButton(m_toolbar);
            b->setText(txt);
            b->setToolTip(tip);
            tb->addWidget(b);
            return b;
        };
        m_backBtn = makeNav("←", "Back (Alt+Left)");
        m_fwdBtn = makeNav("→", "Forward (Alt+Right)");
        m_upBtn = makeNav("↑", "Parent folder (Alt+Up / Backspace)");
        m_homeBtn = makeNav("⌂", "Home");

        m_pathEdit = new QLineEdit(m_toolbar);
        m_pathEdit->setPlaceholderText("Path");
        tb->addWidget(m_pathEdit, 3);

        m_filterEdit = new QLineEdit(m_toolbar);
        m_filterEdit->setPlaceholderText("Filter");
        m_filterEdit->setToolTip("Filter what is shown (Ctrl+F)");
        m_filterEdit->setMaximumWidth(260);
        m_filterEdit->setClearButtonEnabled(true);
        tb->addWidget(m_filterEdit, 1);

        m_newDirBtn = new QPushButton("New folder", m_toolbar);
        m_viewBtn = new QPushButton("Grid", m_toolbar);
        m_hiddenBtn = new QPushButton("Hidden", m_toolbar);
        m_hiddenBtn->setToolTip("Show hidden files (Ctrl+H)");
        m_hiddenBtn->setCheckable(true);
        m_emptyTrashBtn = new QPushButton("Empty Trash", m_toolbar);
        m_emptyTrashBtn->setVisible(false);
        tb->addWidget(m_newDirBtn);
        tb->addWidget(m_viewBtn);
        tb->addWidget(m_hiddenBtn);
        tb->addWidget(m_emptyTrashBtn);
        rootLay->addWidget(m_toolbar);

        m_splitter = new QSplitter(Qt::Horizontal, central);
        m_places = new DropView<QListWidget>(m_splitter);
        m_places->setObjectName("fmPlaces");
        m_places->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

        m_stack = new QStackedWidget(m_splitter);
        m_tree = new DropView<QTreeWidget>(m_stack);
        m_tree->setObjectName("fmTree");
        m_tree->setColumnCount(4);
        m_tree->setHeaderLabels({"Name", "Size", "Modified", "Type"});
        m_tree->setRootIsDecorated(false);
        m_tree->setUniformRowHeights(true);
        m_tree->setAlternatingRowColors(false);
        m_tree->setIndentation(0);
        m_tree->setAllColumnsShowFocus(true);
        m_tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
        m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
        m_tree->setSortingEnabled(true);
        m_tree->sortByColumn(0, Qt::AscendingOrder);
        m_tree->header()->setStretchLastSection(false);
        m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        m_tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        m_tree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
        m_tree->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
        m_tree->installEventFilter(this);

        m_grid = new DropView<QListWidget>(m_stack);
        m_grid->setObjectName("fmGrid");
        m_grid->setViewMode(QListView::IconMode);
        m_grid->setResizeMode(QListView::Adjust);
        m_grid->setMovement(QListView::Static);
        m_grid->setWordWrap(true);
        m_grid->setUniformItemSizes(true);
        m_grid->setSelectionMode(QAbstractItemView::ExtendedSelection);
        m_grid->setContextMenuPolicy(Qt::CustomContextMenu);
        m_grid->installEventFilter(this);

        // dragging out, dropping in: on a folder's row into that folder, elsewhere into the folder shown; on a place in
        // the sidebar into that place, and on one of RAVEN's computers to that computer
        auto take = [this](const QStringList& files, const QString& on, bool move) { handleDrop(files, on, move); };
        auto own = [this] { return isPlainFolder(m_currentPath) ? selectedPaths() : QStringList(); };
        m_tree->dropped = take; m_grid->dropped = take; m_places->dropped = take;
        m_tree->dragging = own; m_grid->dragging = own;
        m_tree->pathAt = [this](const QPoint& pos) { auto* it = m_tree->itemAt(pos); return it && it->data(0, RoleIsDir).toBool() ? it->data(0, RolePath).toString() : QString(); };
        m_grid->pathAt = [this](const QPoint& pos) { auto* it = m_grid->itemAt(pos); return it && it->data(RoleIsDir).toBool() ? it->data(RolePath).toString() : QString(); };
        m_places->pathAt = [this](const QPoint& pos) { auto* it = m_places->itemAt(pos); return it ? it->data(RolePath).toString() : QString("-"); };
        for (QAbstractItemView* v : {static_cast<QAbstractItemView*>(m_tree), static_cast<QAbstractItemView*>(m_grid)}) {
            v->setDragEnabled(true);
            v->setAcceptDrops(true);
            v->setDropIndicatorShown(false);
            v->setDragDropMode(QAbstractItemView::DragDrop);
        }
        m_places->setAcceptDrops(true);
        m_places->setDragDropMode(QAbstractItemView::DropOnly);

        m_stack->addWidget(m_tree);
        m_stack->addWidget(m_grid);
        m_splitter->addWidget(m_places);
        m_splitter->addWidget(m_stack);
        m_splitter->setHandleWidth(1);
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
        auto* clearBtn = new QPushButton("Clear finished", m_queuePanel);
        qh->addWidget(m_queueHead, 1);
        qh->addWidget(clearBtn);
        ql->addLayout(qh);
        m_queueRows = new QWidget(m_queuePanel);
        auto* rowsLay = new QVBoxLayout(m_queueRows);
        rowsLay->setContentsMargins(0, 0, 0, 0);
        ql->addWidget(m_queueRows);
        m_queuePanel->setVisible(false);
        rootLay->addWidget(m_queuePanel);
        connect(clearBtn, &QPushButton::clicked, this, [this] { m_queue.clearFinished(); pollQueue(); });
        m_queueTimer = new QTimer(this);
        m_queueTimer->setInterval(150);
        connect(m_queueTimer, &QTimer::timeout, this, [this] { pollQueue(); });
        m_queueTimer->start();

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
            if (p.startsWith("~/")) p = QDir::homePath() + p.mid(1);
            if (isTrashUri(p) || QFileInfo(p).isDir() || (isRavenUri(p) && !ravenPeer(p).isEmpty())) navigateTo(p, true);
        });
        connect(m_filterEdit, &QLineEdit::textChanged, this, [this] { applyFilter(); });
        connect(m_newDirBtn, &QPushButton::clicked, this, &FileManagerWindow::createFolder);
        connect(m_viewBtn, &QPushButton::clicked, this, [this] {
            m_gridMode = !m_gridMode;
            m_stack->setCurrentIndex(m_gridMode ? 1 : 0);
            m_viewBtn->setText(m_gridMode ? "List" : "Grid");
            if (m_gridMode) m_grid->setFocus(); else m_tree->setFocus();
        });
        connect(m_hiddenBtn, &QPushButton::toggled, this, [this](bool on) { m_showHidden = on; refresh(); });
        connect(m_emptyTrashBtn, &QPushButton::clicked, this, &FileManagerWindow::emptyTrash);

        connect(m_places, &QListWidget::itemClicked, this, [this](QListWidgetItem* it) {
            if (it && !it->data(RolePath).toString().isEmpty()) navigateTo(it->data(RolePath).toString(), true);
        });
        connect(m_tree, &QTreeWidget::itemSelectionChanged, this, [this] { updateStatus(); });
        connect(m_grid, &QListWidget::itemSelectionChanged, this, [this] { updateStatus(); });
        connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem*) { activateSelected(); });
        connect(m_grid, &QListWidget::itemActivated, this, [this](QListWidgetItem*) { activateSelected(); });
        connect(m_tree, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
            if (!m_tree->itemAt(pos)) m_tree->clearSelection();      // a click on the empty part is about the folder
            openContextMenu(m_tree->viewport()->mapToGlobal(pos));
        });
        connect(m_grid, &QListWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
            if (!m_grid->itemAt(pos)) m_grid->clearSelection();
            openContextMenu(m_grid->viewport()->mapToGlobal(pos));
        });

        new QShortcut(QKeySequence("Alt+Left"), this, [this] { m_backBtn->click(); });
        new QShortcut(QKeySequence("Alt+Right"), this, [this] { m_fwdBtn->click(); });
        new QShortcut(QKeySequence("Alt+Up"), this, [this] { goUp(); });
        new QShortcut(QKeySequence("Ctrl+L"), this, [this] { m_pathEdit->setFocus(); m_pathEdit->selectAll(); });
        new QShortcut(QKeySequence("Ctrl+F"), this, [this] { m_filterEdit->setFocus(); m_filterEdit->selectAll(); });
        new QShortcut(QKeySequence("Ctrl+H"), this, [this] { m_hiddenBtn->toggle(); });
        new QShortcut(QKeySequence("Ctrl+Shift+N"), this, [this] { createFolder(); });
        new QShortcut(QKeySequence("Ctrl+C"), this, [this] { copySelected(false); });
        new QShortcut(QKeySequence("Ctrl+X"), this, [this] { copySelected(true); });
        new QShortcut(QKeySequence("Ctrl+V"), this, [this] { pasteClipboard(); });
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
            if (!isTrashUri(path) && path != "/" && !QFileInfo::exists(path)) return;
            auto* it = new QListWidgetItem(resolveIcon(icon, pxIcon), label, m_places);
            it->setData(RolePath, path);
            it->setSizeHint(QSize(px(160), px(30)));
        };
        QString home = QDir::homePath();
        heading("Places");
        addPlace("Home", home, "user-home", "folder");
        addPlace("Desktop", home + "/Desktop", "user-desktop", "monitor");
        addPlace("Documents", home + "/Documents", "folder-documents", "document");
        addPlace("Downloads", home + "/Downloads", "folder-download", "disk");
        addPlace("Music", home + "/Music", "folder-music", "note");
        addPlace("Pictures", home + "/Pictures", "folder-pictures", "palette");
        addPlace("Videos", home + "/Videos", "folder-videos", "video");
        addPlace("Trash", "trash:///", "user-trash", "trash");

        // Drives: the system's own, then what is plugged in or mounted by hand. Not the system's inner mounts: one line a
        // device (a filesystem mounted in several places, such as subvolumes, shows once), nothing under the system's
        // own directories, nothing that is not a block device.
        heading("Devices");
        addPlace("System", "/", "drive-harddisk", "disk");
        QSet<QByteArray> seen;
        for (const QStorageInfo& vol : QStorageInfo::mountedVolumes())
            if (vol.rootPath() == "/") seen.insert(vol.device());
        for (const QStorageInfo& vol : QStorageInfo::mountedVolumes()) {
            if (!vol.isValid() || !vol.isReady()) continue;
            QString mp = vol.rootPath();
            if (!vol.device().startsWith("/dev/") || seen.contains(vol.device())) continue;
            bool users = mp.startsWith("/run/media/") || mp.startsWith("/media/") || mp.startsWith("/mnt/") || mp == "/mnt" || mp.startsWith(home + "/");
            if (!users) continue;
            seen.insert(vol.device());
            QString label = vol.displayName().isEmpty() || vol.displayName() == mp ? QFileInfo(mp).fileName() : vol.displayName();
            addPlace(label, mp, "drive-removable-media", "disk");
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
        for (int i = 0; i < m_places->count(); ++i)
            m_places->item(i)->setSelected(!m_currentPath.isEmpty() && m_places->item(i)->data(RolePath).toString() == m_currentPath);
    }

    // ------------------------------------------------------------------------------------------ RAVEN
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
        QStringList plain;
        for (const QString& f : files)
            if (QFileInfo(f).isFile()) plain.append(f);
        QString who = ravenPeer(uri).value("name").toString();
        if (plain.isEmpty()) { m_statusLabel->setText("RAVEN sends files, not folders"); return; }
        m_statusLabel->setText(QString("Sending %1 to %2…").arg(plain.size() == 1 ? QFileInfo(plain.first()).fileName() : QString("%1 files").arg(plain.size()), who));
        runTool("raven-drive.sh", QStringList{"send", uri.mid(8)} + plain, false, [this] { ravenAsk(); });
    }

    // files dropped on a path ("" the view itself, "-" nothing): a job for the queue, or a sending
    void handleDrop(const QStringList& files, const QString& on, bool move) {
        QString target = on.isEmpty() ? m_currentPath : on;
        if (target == "-" || files.isEmpty()) return;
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
        m_tree->setIconSize(QSize(px(22), px(22)));
        m_grid->setIconSize(QSize(px(48), px(48)));
        m_grid->setGridSize(QSize(px(116), px(96)));
        if (auto* tb = qobject_cast<QHBoxLayout*>(m_toolbar->layout())) {
            tb->setContentsMargins(px(8), px(6), px(8), px(6));
            tb->setSpacing(px(6));
        }

        // Quiet by design: flat surfaces, no frames around buttons, one soft tint for what is selected (never a full
        // block of the accent), hairlines only where two areas meet.
        int rad = std::min(t.radius, px(8));
        QString view = t.bg, side = apptheme::mix(t.bg, t.bgAlt, 0.6);
        QString hover = apptheme::mix(view, t.fg, 0.06), sel = apptheme::mix(view, t.accent, 0.24), field = apptheme::mix(t.bg, t.fg, 0.07);
        QString hair = apptheme::mix(t.bg, t.fg, 0.10);
        QString fontFam = t.font.isEmpty() ? QString("Inter") : t.font.split(',').first().trimmed();
        int fn = std::max(10, t.fontNormal);
        int fs = std::max(9, t.fontSmall);

        QString qss = QString(R"(
            QMainWindow, QWidget { background-color: %1; color: %2; font-family: "%3", "Inter", "Noto Sans", sans-serif; font-size: %4px; }
            #fmToolbar { background-color: %1; border-bottom: 1px solid %5; }
            QToolButton, QPushButton { background-color: transparent; color: %2; border: none; border-radius: %6px; padding: %7px %8px; }
            QToolButton:hover, QPushButton:hover { background-color: %9; }
            QToolButton:pressed, QPushButton:pressed, QPushButton:checked { background-color: %10; }
            QToolButton:disabled, QPushButton:disabled { color: %11; }
            QLineEdit { background-color: %12; color: %2; border: 1px solid transparent; border-radius: %6px; padding: %7px %8px;
                        selection-background-color: %13; selection-color: %14; }
            QLineEdit:focus { border-color: %13; }
            QSplitter::handle { background-color: %5; }
            #fmPlaces { background-color: %15; border: none; outline: none; padding: %7px; }
            #fmPlaces::item { border-radius: %6px; padding: 3px 6px; color: %2; }
            #fmPlaces::item:hover { background-color: %9; }
            #fmPlaces::item:selected { background-color: %10; color: %2; }
            #fmPlaces::item:disabled { color: %11; background: transparent; }
            #fmTree, #fmGrid { background-color: %1; color: %2; border: none; outline: none; }
            #fmTree::item { padding: %7px 4px; border: none; }
            #fmGrid::item { border-radius: %6px; padding: 4px; }
            #fmTree::item:hover, #fmGrid::item:hover { background-color: %9; }
            #fmTree::item:selected, #fmGrid::item:selected { background-color: %10; color: %2; }
            QHeaderView { background-color: %1; }
            QHeaderView::section { background-color: %1; color: %11; border: none; border-bottom: 1px solid %5; padding: %7px 8px; font-size: %16px; }
            QMenu { background-color: %15; color: %2; border: 1px solid %5; border-radius: %6px; padding: 4px; }
            QMenu::item { padding: 5px 24px 5px 12px; border-radius: %6px; }
            QMenu::item:selected { background-color: %10; color: %2; }
            QMenu::item:disabled { color: %11; }
            QMenu::separator { height: 1px; background: %5; margin: 4px 8px; }
            QScrollBar:vertical { background: transparent; width: %17px; margin: 0; }
            QScrollBar::handle:vertical { background: %5; border-radius: %18px; min-height: 24px; margin: 2px; }
            QScrollBar::handle:vertical:hover { background: %11; }
            QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { background: transparent; height: 0; width: 0; }
            QScrollBar:horizontal { background: transparent; height: %17px; margin: 0; }
            QScrollBar::handle:horizontal { background: %5; border-radius: %18px; min-width: 24px; margin: 2px; }
            #fmQueue { background-color: %15; border-top: 1px solid %5; }
            #fmQueue QLabel { background: transparent; }
            #fmQueueHead, #fmQueueDetail { color: %11; font-size: %16px; }
            QProgressBar { background-color: %12; border: none; border-radius: %18px; max-height: %19px; }
            QProgressBar::chunk { background-color: %13; border-radius: %18px; }
            QStatusBar { background-color: %1; color: %11; border-top: 1px solid %5; font-size: %16px; }
            QStatusBar::item { border: none; }
            QStatusBar QLabel { color: %11; background: transparent; }
        )").arg(view, t.fg, fontFam).arg(fn).arg(hair).arg(rad).arg(px(4)).arg(px(8)).arg(hover, sel, t.fgDim, field, t.accent, t.onAccent, side)
           .arg(fs).arg(px(10)).arg(px(3)).arg(px(6));
        setStyleSheet(qss);
        populatePlaces();
    }

    void navigateTo(const QString& target, bool recordHistory, const QString& selectItem = QString()) {
        QString norm = isTrashUri(target) ? QString("trash:///") : isRavenUri(target) ? target : QDir(target).canonicalPath();
        if (norm.isEmpty()) norm = target;
        m_currentPath = norm;
        m_pathEdit->setText(m_currentPath);
        m_emptyTrashBtn->setVisible(isTrashUri(m_currentPath));
        m_newDirBtn->setEnabled(isPlainFolder(m_currentPath));
        setWindowTitle((isRavenUri(m_currentPath) ? "RAVEN: " + ravenPeer(m_currentPath).value("name").toString() : isTrashUri(m_currentPath) ? QString("Trash") : QFileInfo(m_currentPath).fileName().isEmpty() ? QString("/") : QFileInfo(m_currentPath).fileName()) + " — INDEX");

        if (recordHistory) {
            while (m_history.size() > m_historyIndex + 1) m_history.removeLast();
            if (m_history.isEmpty() || m_history.last() != m_currentPath) {
                m_history.append(m_currentPath);
                m_historyIndex = m_history.size() - 1;
            }
        }
        m_backBtn->setEnabled(m_historyIndex > 0);
        m_fwdBtn->setEnabled(m_historyIndex + 1 < m_history.size());
        m_upBtn->setEnabled(!isTrashUri(m_currentPath) && m_currentPath != "/");

        for (int i = 0; i < m_places->count(); ++i) {
            auto* pit = m_places->item(i);
            pit->setSelected(pit->data(RolePath).toString() == m_currentPath);
        }
        refresh(selectItem);
    }

    void goUp() {
        if (!isPlainFolder(m_currentPath)) { navigateTo(QDir::homePath(), true); return; }
        QDir d(m_currentPath);
        if (d.cdUp()) navigateTo(d.absolutePath(), true);
    }

    void refresh(const QString& selectPath = QString()) {
        m_tree->setSortingEnabled(false);
        m_tree->clear();
        m_grid->clear();

        if (isRavenUri(m_currentPath)) { showRaven(); return; }
        const bool inTrash = isTrashUri(m_currentPath);
        QString dirPath = inTrash ? trashFilesDir() : m_currentPath;
        if (inTrash) QDir().mkpath(dirPath);
        m_tree->setHeaderLabels(inTrash ? QStringList{"Name", "Size", "Deleted", "Original Location"}
                                        : QStringList{"Name", "Size", "Modified", "Type"});

        QDir dir(dirPath);
        QDir::Filters flags = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System;
        if (m_showHidden) flags |= QDir::Hidden;
        QFileInfoList list = dir.entryInfoList(flags, QDir::DirsFirst | QDir::Name | QDir::IgnoreCase);

        int dirsCount = 0, filesCount = 0;
        QTreeWidgetItem* toSelectTree = nullptr;
        QListWidgetItem* toSelectGrid = nullptr;

        for (const QFileInfo& fi : list) {
            QString abs = fi.absoluteFilePath();
            bool isDir = fi.isDir() && !fi.isSymLink();
            if (isDir) dirsCount++; else filesCount++;

            QString pxKind = isDir ? "folder" : isArchiveName(fi.fileName()) ? "archive" : "document";
            QIcon icon = resolveIcon(isDir ? "folder" : "", pxKind, &fi);

            QString col2 = friendlyDate(fi.lastModified());
            QString col3 = isDir ? "Folder" : m_mimes.mimeTypeForFile(fi).comment();
            QString origPath, infoPath;

            if (inTrash) {
                infoPath = trashInfoDir() + "/" + fi.fileName() + ".trashinfo";
                QFile tf(infoPath);
                if (tf.open(QIODevice::ReadOnly)) {
                    for (const QByteArray& line : tf.readAll().split('\n')) {
                        if (line.startsWith("Path=")) origPath = QUrl::fromPercentEncoding(line.mid(5).trimmed());
                        else if (line.startsWith("DeletionDate=")) col2 = QString::fromUtf8(line.mid(13).trimmed()).replace('T', ' ');
                    }
                }
                col3 = origPath.isEmpty() ? QString("Trashed item") : origPath;
            }

            auto* tit = new EntryItem(m_tree);
            tit->setData(0, RoleSize, isDir ? qint64(-1) : fi.size());
            tit->setIcon(0, icon);
            tit->setText(0, fi.fileName());
            tit->setText(1, isDir ? folderCount(abs) : formatSize(fi.size()));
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

            if (!selectPath.isEmpty() && abs == selectPath) {
                toSelectTree = tit;
                toSelectGrid = git;
            }
        }

        m_tree->setSortingEnabled(true);
        applyFilter();

        if (toSelectTree) {
            m_tree->setCurrentItem(toSelectTree);
            m_tree->scrollToItem(toSelectTree, QAbstractItemView::PositionAtCenter);
        } else if (m_tree->topLevelItemCount() > 0) {
            m_tree->setCurrentItem(m_tree->topLevelItem(0));
        }
        if (toSelectGrid) {
            m_grid->setCurrentItem(toSelectGrid);
            m_grid->scrollToItem(toSelectGrid, QAbstractItemView::PositionAtCenter);
        } else if (m_grid->count() > 0) {
            m_grid->setCurrentItem(m_grid->item(0));
        }

        m_counts = QString("%1 %2, %3 %4").arg(dirsCount).arg(dirsCount == 1 ? "folder" : "folders").arg(filesCount).arg(filesCount == 1 ? "file" : "files");
        updateStatus();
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
    void updateStatus() {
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
        if (isRavenUri(m_currentPath)) { m_statusLabel->setText(m_counts); m_freeLabel->clear(); return; }
        QStorageInfo vol(isTrashUri(m_currentPath) ? trashFilesDir() : m_currentPath);
        m_freeLabel->setText(vol.isValid() ? formatSize(vol.bytesAvailable()) + " free" : QString());
    }

    void applyFilter() {
        QString q = m_filterEdit->text().trimmed().toLower();
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
            auto* it = m_tree->topLevelItem(i);
            it->setHidden(!q.isEmpty() && !it->text(0).toLower().contains(q));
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
        if (m_gridMode) {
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
        if (isArchiveName(first.path) && !QStandardPaths::findExecutable("ark").isEmpty()) {
            QProcess::startDetached("ark", {first.path});
            return;
        }
        QProcess::startDetached("xdg-open", {first.path});
    }

    void triggerQuickLook() {
        auto paths = selectedPaths();
        if (paths.isEmpty() || !QFileInfo::exists(paths.first())) return;
        runTool("quicklook.sh", {paths.first()});
    }

    void createFolder() {
        if (!isPlainFolder(m_currentPath)) return;
        bool ok = false;
        QString name = QInputDialog::getText(this, "New Folder", "Folder name:", QLineEdit::Normal, "New Folder", &ok).trimmed();
        if (!ok || name.isEmpty() || name.contains('/')) return;
        QString dst = uniqueSibling(m_currentPath, name);
        if (QDir().mkpath(dst)) refresh(dst);
    }

    void renameSelected() {
        if (!isPlainFolder(m_currentPath)) return;
        auto sel = selectedEntries();
        if (sel.isEmpty()) return;
        QFileInfo fi(sel.first().path);
        bool ok = false;
        QString next = QInputDialog::getText(this, "Rename", "New name:", QLineEdit::Normal, fi.fileName(), &ok).trimmed();
        if (!ok || next.isEmpty() || next == fi.fileName() || next.contains('/')) return;
        QString dst = fi.dir().filePath(next);
        if (QFileInfo::exists(dst)) {
            QMessageBox::warning(this, "Rename", "An item with that name already exists.");
            return;
        }
        if (QFile::rename(fi.absoluteFilePath(), dst)) refresh(dst);
    }

    void copySelected(bool cut) {
        if (isRavenUri(m_currentPath)) return;
        auto paths = selectedPaths();
        if (paths.isEmpty()) return;
        m_clipPaths = paths;
        m_clipCut = cut;
        auto* mime = new QMimeData();
        QList<QUrl> urls;
        for (const QString& p : paths) urls.append(QUrl::fromLocalFile(p));
        mime->setUrls(urls);
        mime->setText(paths.join('\n'));
        QApplication::clipboard()->setMimeData(mime);
        m_statusLabel->setText(QString("%1 %2 to paste").arg(paths.size()).arg(cut ? "cut" : "copied"));
    }

    // ------------------------------------------------------------------------------------------ the action queue
    QString currentItemPath() const {
        if (m_gridMode) return m_grid->currentItem() ? m_grid->currentItem()->data(RolePath).toString() : QString();
        return m_tree->currentItem() ? m_tree->currentItem()->data(0, RolePath).toString() : QString();
    }

    void enqueue(fq::Kind kind, const QStringList& sources, const QString& dest = QString(), const QStringList& extra = QStringList()) {
        if (sources.isEmpty()) return;
        fq::Job job;
        job.kind = kind;
        job.sources = sources;
        job.dest = dest;
        job.extra = extra;
        m_queue.add(job);
        pollQueue();
    }

    QJsonArray queueJson() const {
        QJsonArray out;
        for (const fq::Job& j : m_queue.snapshot()) out.append(j.toJson());
        return out;
    }

    void pollQueue() {
        const QList<fq::Job> jobs = m_queue.snapshot();
        QSet<int> alive;
        int waiting = 0, running = 0;
        for (const fq::Job& j : jobs) {
            alive.insert(j.id);
            if (!m_rows.contains(j.id)) {
                QueueRow r;
                r.box = new QWidget(m_queueRows);
                auto* lay = new QHBoxLayout(r.box);
                lay->setContentsMargins(0, 0, 0, 0);
                auto* text = new QVBoxLayout();
                text->setSpacing(0);
                r.title = new QLabel(r.box);
                r.detail = new QLabel(r.box);
                r.detail->setObjectName("fmQueueDetail");
                text->addWidget(r.title);
                text->addWidget(r.detail);
                r.bar = new QProgressBar(r.box);
                r.bar->setFixedWidth(px(180));
                r.bar->setTextVisible(false);
                r.cancel = new QPushButton("Cancel", r.box);
                lay->addLayout(text, 1);
                lay->addWidget(r.bar);
                lay->addWidget(r.cancel);
                connect(r.cancel, &QPushButton::clicked, this, [this, id = j.id] { m_queue.cancel(id); pollQueue(); });
                m_queueRows->layout()->addWidget(r.box);
                m_rows.insert(j.id, r);
            }
            QueueRow& r = m_rows[j.id];
            r.title->setText(j.title());
            QString detail;
            switch (j.state) {
                case fq::State::Pending: detail = "Waiting its turn"; waiting++; break;
                case fq::State::Conflict: detail = "Waiting for your answer: " + QFileInfo(j.conflict).fileName() + " is already there"; running++; break;
                case fq::State::Running:
                    running++;
                    detail = QFileInfo(j.current).fileName();
                    if (j.total > 0) detail += QString("  ·  %1 of %2").arg(formatSize(j.done), formatSize(j.total));
                    else if (j.items > 0) detail += QString("  ·  %1 of %2").arg(j.itemsDone).arg(j.items);
                    break;
                default: detail = j.message; break;
            }
            r.detail->setText(detail);
            if (j.finished()) { r.bar->setRange(0, 1); r.bar->setValue(j.state == fq::State::Done ? 1 : 0); }
            else if (j.state == fq::State::Pending) { r.bar->setRange(0, 1); r.bar->setValue(0); }
            else if (j.total > 0) { r.bar->setRange(0, 1000); r.bar->setValue(int(std::min<qint64>(1000, j.done * 1000 / j.total))); }
            else if (j.items > 1) { r.bar->setRange(0, j.items); r.bar->setValue(std::min(j.itemsDone, j.items)); }
            else r.bar->setRange(0, 0);
            r.cancel->setVisible(!j.finished());
        }
        for (auto it = m_rows.begin(); it != m_rows.end();) {
            if (alive.contains(it.key())) { ++it; continue; }
            it.value().box->deleteLater();
            it = m_rows.erase(it);
        }
        m_queueHead->setText(running + waiting ? QString("Queue  ·  %1 working, %2 waiting").arg(running).arg(waiting) : QString("Queue  ·  nothing left to do"));
        m_queuePanel->setVisible(!jobs.isEmpty());

        int serial = m_queue.serial();
        if (serial != m_queueSerial) {                              // something ended: show what the folder holds now
            m_queueSerial = serial;
            refresh(currentItemPath());
        }
        if (!m_asking)
            for (const fq::Job& j : jobs)
                if (j.state == fq::State::Conflict) {
                    if (m_unattended) m_queue.resolve(j.id, fq::Policy::Skip, true); else askConflict(j);
                    break;
                }
    }

    // the place is taken: nothing is replaced unless the user says so
    void askConflict(const fq::Job& j) {
        m_asking = true;
        QFileInfo taken(j.conflict);
        QMessageBox box(this);
        box.setWindowTitle(j.title());
        box.setIcon(QMessageBox::Question);
        box.setText(QString("“%1” is already in %2.").arg(taken.fileName(), taken.absolutePath()));
        box.setInformativeText("Skip leaves it as it is. Keep both gives the new one a numbered name. "
                               "Replace moves the one that is there to the Trash first.");
        auto* skip = box.addButton("Skip", QMessageBox::RejectRole);
        auto* both = box.addButton("Keep both", QMessageBox::AcceptRole);
        auto* replace = box.addButton("Replace", QMessageBox::DestructiveRole);
        auto* stop = box.addButton("Cancel the job", QMessageBox::ResetRole);
        auto* rest = new QCheckBox("Do the same for the rest of this job", &box);
        box.setCheckBox(rest);
        box.setDefaultButton(skip);
        box.setEscapeButton(skip);
        box.exec();
        if (box.clickedButton() == stop) m_queue.cancel(j.id);
        else m_queue.resolve(j.id, box.clickedButton() == both ? fq::Policy::KeepBoth : box.clickedButton() == replace ? fq::Policy::Replace : fq::Policy::Skip,
                             rest->isChecked());
        Q_UNUSED(skip);
        m_asking = false;
    }

    void pasteClipboard() {
        if (isTrashUri(m_currentPath)) return;
        QStringList sources = m_clipPaths;
        bool cut = m_clipCut;
        if (sources.isEmpty() && QApplication::clipboard()->mimeData() && QApplication::clipboard()->mimeData()->hasUrls()) {
            for (const QUrl& u : QApplication::clipboard()->mimeData()->urls())
                if (u.isLocalFile()) sources.append(u.toLocalFile());
            cut = false;
        }
        if (sources.isEmpty()) return;
        if (isRavenUri(m_currentPath)) { ravenSend(m_currentPath, sources); return; }      // pasted on a computer: sent to it
        enqueue(cut ? fq::Kind::Move : fq::Kind::Copy, sources, m_currentPath);
        if (cut) { m_clipPaths.clear(); m_clipCut = false; }
    }

    void trashSelected() {
        if (isRavenUri(m_currentPath)) return;
        if (isTrashUri(m_currentPath)) { deletePermanentlySelected(); return; }
        enqueue(fq::Kind::Trash, selectedPaths());
    }

    void restoreFromTrashSelected() {
        if (!isTrashUri(m_currentPath)) return;
        QStringList sources, homes;
        for (const auto& e : selectedEntries()) { sources.append(e.path); homes.append(e.trashOrig); }
        enqueue(fq::Kind::Restore, sources, QString(), homes);
    }

    void deletePermanentlySelected() {
        if (isRavenUri(m_currentPath)) return;
        auto sel = selectedEntries();
        if (sel.isEmpty()) return;
        if (QMessageBox::question(this, "Delete Permanently",
                                  QString("Permanently delete %1 item(s)? This cannot be undone.").arg(sel.size()),
                                  QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
            return;
        QStringList sources, infos;
        for (const auto& e : sel) { sources.append(e.path); infos.append(e.trashInfo); }
        enqueue(fq::Kind::Delete, sources, QString(), infos);
    }

    void emptyTrash() {
        if (QMessageBox::question(this, "Empty Trash", "Permanently delete all items in the Trash? This cannot be undone.",
                                  QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
            return;
        QStringList sources, infos;
        const auto entries = QDir(trashFilesDir()).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        for (const QFileInfo& fi : entries) {
            sources.append(fi.absoluteFilePath());
            infos.append(trashInfoDir() + "/" + fi.fileName() + ".trashinfo");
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
        QString outName = QInputDialog::getText(this, "Compress to Archive", "Archive name (.tar.gz, .tar.xz, .tar.zst or .zip):",
                                                QLineEdit::Normal, defName, &ok).trimmed();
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

    bool hasScript(const char* name) const { return QFileInfo::exists(m_root + "/scripts/" + name); }

    // one of ReviSH's own scripts, not waited for in the window's thread; the folder is read again when it ends, since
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
        const bool inTrash = isTrashUri(m_currentPath), one = sel.size() == 1, filesOnly = !sel.isEmpty() && !anyDir;
        const bool archiveProgram = !QStandardPaths::findExecutable("ark").isEmpty();

        if (!sel.isEmpty() && !inTrash) {
            add("open", "Open", [this] { activateSelected(); });
            if (one && sel.first().isDir)
                add("open-window", "Open in New Window", [p = paths.first()] { QProcess::startDetached(QCoreApplication::applicationFilePath(), {p}); });
            if (one && hasScript("quicklook.sh")) add("quick-look", "Quick look\tSpace", [this] { triggerQuickLook(); });

            // archives: unpacking and packing are jobs in the queue; the archive program opens one to look inside
            sep = true;
            if (one && allArchives && archiveProgram)
                add("archive-open", "Open in Ark", [p = paths.first()] { QProcess::startDetached("ark", {p}); });
            if (allArchives)
                add("extract", one ? "Extract Here" : QString("Extract %1 Archives Here").arg(sel.size()),
                    [this, paths] { for (const QString& p : paths) extractArchiveHere(p); });
            add("compress", "Compress…", [this, paths] { compressSelection(paths); });
            if (archiveProgram) add("compress-program", "Compress with Ark…", [this, paths] { compressInArchiveProgram(paths); });

            // ReviSH's own: RAVEN sends, LOCKET locks and signs, NOX reads
            sep = true;
            const QJsonArray peers = m_raven.value("on").toBool() ? m_raven.value("peers").toArray() : QJsonArray();
            if (filesOnly && !peers.isEmpty()) {                       // the computers RAVEN sees, by name
                for (const QJsonValue& v : peers) {
                    QString uri = "raven://" + v.toObject().value("id").toString();
                    add("raven-to:" + v.toObject().value("id").toString(), "Send to " + v.toObject().value("name").toString(),
                        [this, uri, paths] { ravenSend(uri, paths); }, "RAVEN");
                }
                if (hasScript("raven-send.sh")) add("raven-send", "Choose in RAVEN's Panel…", [this, paths] { runTool("raven-send.sh", paths); }, "RAVEN");
            } else if (filesOnly && hasScript("raven-send.sh")) add("raven-send", "Send with RAVEN…", [this, paths] { runTool("raven-send.sh", paths); });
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

            sep = true;
            add("copy", "Copy\tCtrl+C", [this] { copySelected(false); });
            add("cut", "Cut\tCtrl+X", [this] { copySelected(true); });
            if (one) add("rename", "Rename…\tF2", [this] { renameSelected(); });
            add("copy-path", "Copy Path", [paths] { QApplication::clipboard()->setText(paths.join('\n')); });
            add("trash", "Move to Trash\tDel", [this] { trashSelected(); });
        } else if (inTrash && !sel.isEmpty()) {
            add("restore", "Restore", [this] { restoreFromTrashSelected(); });
            add("delete", "Delete Permanently…", [this] { deletePermanentlySelected(); });
        }

        sep = !out.isEmpty();
        if (!inTrash) {
            add("paste", "Paste\tCtrl+V", [this] { pasteClipboard(); });
            add("new-folder", "New Folder…\tCtrl+Shift+N", [this] { createFolder(); });
            add("terminal", "Open Terminal Here", [this] { openTerminalHere(m_currentPath); });
        } else {
            add("empty-trash", "Empty Trash…", [this] { emptyTrash(); });
        }
        return out;
    }

    void openContextMenu(const QPoint& globalPos) {
        QMenu menu(this);
        QMap<QString, QMenu*> subs;
        for (const Act& a : actionsFor(selectedEntries())) {
            if (a.sepBefore && !menu.isEmpty()) menu.addSeparator();
            QMenu* into = &menu;
            if (!a.menu.isEmpty()) {
                if (!subs.contains(a.menu)) subs.insert(a.menu, menu.addMenu(a.menu));
                into = subs[a.menu];
            }
            connect(into->addAction(a.label), &QAction::triggered, this, a.run);
        }
        menu.exec(globalPos);
    }

public:
    // --list-actions and --action: the files named become the selection, then the same table answers
    void selectPaths(const QStringList& paths) {
        if (paths.isEmpty()) { m_tree->clearSelection(); m_grid->clearSelection(); return; }
        QFileInfo first(paths.first());
        if (!isTrashUri(m_currentPath)) navigateTo(first.absolutePath(), true);
        QSet<QString> want;
        for (const QString& p : paths) want.insert(QFileInfo(p).absoluteFilePath());
        m_tree->clearSelection();
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
            auto* it = m_tree->topLevelItem(i);
            it->setSelected(want.contains(it->data(0, RolePath).toString()));
        }
    }
    QJsonArray listActions() {
        QJsonArray out;
        for (const Act& a : actionsFor(selectedEntries()))
            out.append(QJsonObject{{"id", a.id}, {"label", a.label.section('\t', 0, 0)}, {"menu", a.menu}});
        return out;
    }
    bool runAction(const QString& id) {
        for (const Act& a : actionsFor(selectedEntries()))
            if (a.id == id) { a.run(); return true; }
        return false;
    }

private:
    int m_tools = 0;
};

} // namespace

// the queue without a window (tests, scripts): the jobs of a JSON file, one after another, then what became of them.
// A job that would have to ask skips instead: there is no one to ask.
static int runOps(int argc, char** argv, const QString& file) {
    QCoreApplication app(argc, argv);
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) { fprintf(stderr, "revish-files: cannot read %s\n", qPrintable(file)); return 2; }
    const QJsonArray ops = QJsonDocument::fromJson(f.readAll()).object().value("ops").toArray();
    QJsonArray out;
    {
        fq::Queue queue;
        QList<int> cancelFirst;
        for (const QJsonValue& v : ops) {
            QJsonObject o = v.toObject();
            fq::Job job;
            if (!fq::kindOf(o.value("kind").toString(), &job.kind)) { fprintf(stderr, "revish-files: unknown kind\n"); return 2; }
            for (const QJsonValue& p : o.value("sources").toArray()) job.sources.append(p.toString());
            for (const QJsonValue& p : o.value("extra").toArray()) job.extra.append(p.toString());
            job.dest = o.value("dest").toString();
            job.policy = fq::policyOf(o.value("policy").toString());
            if (job.policy == fq::Policy::Ask) job.policy = fq::Policy::Skip;
            job.cancelAtBytes = qint64(o.value("cancelAtBytes").toDouble(-1));
            int id = queue.add(job);
            if (o.value("cancel").toBool()) cancelFirst.append(id);
        }
        for (int id : cancelFirst) queue.cancel(id);
        while (!queue.idle()) QThread::msleep(10);
        for (const fq::Job& j : queue.snapshot()) out.append(j.toJson());
    }
    QByteArray text = QJsonDocument(out).toJson(QJsonDocument::Compact);
    fwrite(text.constData(), 1, size_t(text.size()), stdout);
    fputc('\n', stdout);
    return 0;
}

int main(int argc, char** argv) {
    for (int i = 1; i + 1 < argc; ++i)
        if (QString::fromLocal8Bit(argv[i]) == "--run-ops") return runOps(argc, argv, QString::fromLocal8Bit(argv[i + 1]));
    QApplication app(argc, argv);
    app.setApplicationName("revish-files");
    app.setDesktopFileName("revish-files");
    app.setStyle(QStyleFactory::create("Fusion"));

    QString target;
    QString selectPath;
    bool dumpJson = false, moveHere = false;
    QString shot, action, dropOn;
    QStringList droppedFiles;
    bool drop = false;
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
    if (selectPath.startsWith("file://")) selectPath = QUrl(selectPath).toLocalFile();

    FileManagerWindow win(target, selectPath);
    if (dumpJson || listActions || !action.isEmpty() || !shot.isEmpty() || drop) {
        win.ready();
        if (isRavenUri(target)) win.open(target);                  // a computer is only known once RAVEN has answered
    }
    if (drop) win.dropOn(dropOn, droppedFiles, moveHere);
    if (!takeIn.isEmpty()) win.takeIn(takeIn, moveHere);
    if (listActions || !action.isEmpty()) {                       // what the right click would offer, or one of them done
        win.selectPaths(picked);
        QJsonObject out;
        if (listActions) out.insert("actions", win.listActions());
        else {
            out.insert("ran", win.runAction(action));
            win.settle();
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
    return app.exec();
}
