// files.cpp — bin/revish-files (ROADMAP 40): native Qt 6 file manager following the active ReviSH preset,
// icon theme and UI scale, with keyboard navigation, copy/move/rename/trash, Space -> Quick Look, Ark archive
// integration, and direct context-menu actions for RAVEN, LOCKET and NOX.
#include "apptheme.hpp"

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDir>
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
#include <QPushButton>
#include <QShortcut>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStorageInfo>
#include <QStyleFactory>
#include <QToolButton>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <cstdio>

namespace {

constexpr int RolePath = Qt::UserRole + 1;
constexpr int RoleIsDir = Qt::UserRole + 2;
constexpr int RoleTrashOrig = Qt::UserRole + 3;
constexpr int RoleTrashInfo = Qt::UserRole + 4;

QString shellRoot() {
    QDir d(QCoreApplication::applicationDirPath());
    d.cdUp();
    if (QFileInfo::exists(d.filePath("shell.qml"))) return d.absolutePath();
    if (QFileInfo::exists("/usr/share/revish/shell.qml")) return "/usr/share/revish";
    return d.absolutePath();
}

QString trashFilesDir() {
    QString data = qEnvironmentVariable("XDG_DATA_HOME");
    if (data.isEmpty()) data = QDir::homePath() + "/.local/share";
    return data + "/Trash/files";
}

QString trashInfoDir() {
    QString data = qEnvironmentVariable("XDG_DATA_HOME");
    if (data.isEmpty()) data = QDir::homePath() + "/.local/share";
    return data + "/Trash/info";
}

bool isTrashUri(const QString& p) {
    return p == "trash:///" || p == "trash:/" || p == "trash:";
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

QString uniqueSibling(const QString& dir, const QString& baseName) {
    QDir d(dir);
    if (!QFileInfo::exists(d.filePath(baseName)) && !QFileInfo(d.filePath(baseName)).isSymLink())
        return d.filePath(baseName);
    int dot = baseName.lastIndexOf('.');
    QString stem = dot > 0 ? baseName.left(dot) : baseName;
    QString ext = dot > 0 ? baseName.mid(dot) : QString();
    for (int i = 2; i < 10000; ++i) {
        QString cand = d.filePath(QString("%1 (%2)%3").arg(stem).arg(i).arg(ext));
        if (!QFileInfo::exists(cand) && !QFileInfo(cand).isSymLink()) return cand;
    }
    return d.filePath(baseName + ".copy");
}

bool copyRecursive(const QString& src, const QString& dst) {
    QFileInfo fi(src);
    if (fi.isSymLink()) return QFile::link(fi.symLinkTarget(), dst);
    if (fi.isDir()) {
        if (!QDir().mkpath(dst)) return false;
        QDir sd(src);
        const auto entries = sd.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        for (const QFileInfo& child : entries) {
            if (!copyRecursive(child.absoluteFilePath(), QDir(dst).filePath(child.fileName())))
                return false;
        }
        return true;
    }
    return QFile::copy(src, dst);
}

bool moveToFreedesktopTrash(const QString& srcPath, QString* errOut = nullptr) {
    QFileInfo fi(srcPath);
    if (!fi.exists() && !fi.isSymLink()) {
        if (errOut) *errOut = "File does not exist";
        return false;
    }
    QString filesDir = trashFilesDir(), infoDir = trashInfoDir();
    QDir().mkpath(filesDir);
    QDir().mkpath(infoDir);

    QString base = fi.fileName();
    QString chosen = base;
    int dot = base.lastIndexOf('.');
    QString stem = dot > 0 ? base.left(dot) : base;
    QString ext = dot > 0 ? base.mid(dot) : QString();
    for (int i = 2; QFileInfo::exists(filesDir + "/" + chosen) || QFileInfo::exists(infoDir + "/" + chosen + ".trashinfo"); ++i)
        chosen = QString("%1.%2%3").arg(stem).arg(i).arg(ext);

    QString infoPath = infoDir + "/" + chosen + ".trashinfo";
    QFile infoFile(infoPath);
    if (!infoFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errOut) *errOut = "Cannot write .trashinfo";
        return false;
    }
    QByteArray encodedPath = QUrl::toPercentEncoding(fi.absoluteFilePath(), "/");
    QString stamp = QDateTime::currentDateTime().toString("yyyy-MM-ddTHH:mm:ss");
    QByteArray payload = "[Trash Info]\nPath=" + encodedPath + "\nDeletionDate=" + stamp.toUtf8() + "\n";
    infoFile.write(payload);
    infoFile.close();

    QString dstPath = filesDir + "/" + chosen;
    if (QFile::rename(srcPath, dstPath)) return true;
    if (copyRecursive(srcPath, dstPath)) {
        bool removed = fi.isDir() && !fi.isSymLink() ? QDir(srcPath).removeRecursively() : QFile::remove(srcPath);
        if (removed) return true;
        if (QFileInfo(dstPath).isDir()) QDir(dstPath).removeRecursively(); else QFile::remove(dstPath);
    }
    QFile::remove(infoPath);
    if (errOut) *errOut = "Move to Trash failed";
    return false;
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

class FileManagerWindow : public QMainWindow {
public:
    explicit FileManagerWindow(const QString& initialTarget, const QString& selectPath)
        : m_root(shellRoot()), m_theme(apptheme::load()) {
        setObjectName("revish-files");
        setWindowTitle("FOLIO — Files");

        QStringList searchPaths = QIcon::themeSearchPaths();
        QString userIcons = QDir::homePath() + "/.local/share/icons";
        if (!searchPaths.contains(userIcons)) searchPaths.prepend(userIcons);
        if (!searchPaths.contains("/usr/share/icons")) searchPaths.append("/usr/share/icons");
        QIcon::setThemeSearchPaths(searchPaths);

        buildUi();
        applyTheme(m_theme);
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
            {"entries", arr}
        };
    }

protected:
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
    QListWidget* m_places = nullptr;
    QStackedWidget* m_stack = nullptr;
    QTreeWidget* m_tree = nullptr;
    QListWidget* m_grid = nullptr;
    QLabel* m_statusLabel = nullptr;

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
        m_pathEdit->setPlaceholderText("Path…");
        tb->addWidget(m_pathEdit, 3);

        m_filterEdit = new QLineEdit(m_toolbar);
        m_filterEdit->setPlaceholderText("Filter (Ctrl+F)…");
        m_filterEdit->setClearButtonEnabled(true);
        tb->addWidget(m_filterEdit, 1);

        m_newDirBtn = new QPushButton("+ Folder", m_toolbar);
        m_viewBtn = new QPushButton("Grid", m_toolbar);
        m_hiddenBtn = new QPushButton("Hidden", m_toolbar);
        m_hiddenBtn->setCheckable(true);
        m_emptyTrashBtn = new QPushButton("Empty Trash", m_toolbar);
        m_emptyTrashBtn->setVisible(false);
        tb->addWidget(m_newDirBtn);
        tb->addWidget(m_viewBtn);
        tb->addWidget(m_hiddenBtn);
        tb->addWidget(m_emptyTrashBtn);
        rootLay->addWidget(m_toolbar);

        m_splitter = new QSplitter(Qt::Horizontal, central);
        m_places = new QListWidget(m_splitter);
        m_places->setObjectName("fmPlaces");
        m_places->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

        m_stack = new QStackedWidget(m_splitter);
        m_tree = new QTreeWidget(m_stack);
        m_tree->setObjectName("fmTree");
        m_tree->setColumnCount(4);
        m_tree->setHeaderLabels({"Name", "Size", "Modified", "Type"});
        m_tree->setRootIsDecorated(false);
        m_tree->setUniformRowHeights(true);
        m_tree->setAlternatingRowColors(true);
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

        m_grid = new QListWidget(m_stack);
        m_grid->setObjectName("fmGrid");
        m_grid->setViewMode(QListView::IconMode);
        m_grid->setResizeMode(QListView::Adjust);
        m_grid->setMovement(QListView::Static);
        m_grid->setWordWrap(true);
        m_grid->setUniformItemSizes(true);
        m_grid->setSelectionMode(QAbstractItemView::ExtendedSelection);
        m_grid->setContextMenuPolicy(Qt::CustomContextMenu);
        m_grid->installEventFilter(this);

        m_stack->addWidget(m_tree);
        m_stack->addWidget(m_grid);
        m_splitter->addWidget(m_places);
        m_splitter->addWidget(m_stack);
        m_splitter->setStretchFactor(0, 0);
        m_splitter->setStretchFactor(1, 1);
        rootLay->addWidget(m_splitter, 1);

        setCentralWidget(central);
        m_statusLabel = new QLabel(this);
        statusBar()->addWidget(m_statusLabel, 1);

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
            if (isTrashUri(p) || QFileInfo(p).isDir()) navigateTo(p, true);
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
            if (it) navigateTo(it->data(RolePath).toString(), true);
        });
        connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem*) { activateSelected(); });
        connect(m_grid, &QListWidget::itemActivated, this, [this](QListWidgetItem*) { activateSelected(); });
        connect(m_tree, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
            openContextMenu(m_tree->viewport()->mapToGlobal(pos));
        });
        connect(m_grid, &QListWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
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
        auto addPlace = [&](const QString& label, const QString& path, const QString& icon, const QString& pxIcon) {
            if (!isTrashUri(path) && path != "/" && !QFileInfo::exists(path)) return;
            auto* it = new QListWidgetItem(resolveIcon(icon, pxIcon), label, m_places);
            it->setData(RolePath, path);
            it->setSizeHint(QSize(px(160), px(30)));
        };
        QString home = QDir::homePath();
        addPlace("Home", home, "user-home", "folder");
        addPlace("Desktop", home + "/Desktop", "user-desktop", "monitor");
        addPlace("Documents", home + "/Documents", "folder-documents", "document");
        addPlace("Downloads", home + "/Downloads", "folder-download", "disk");
        addPlace("Music", home + "/Music", "folder-music", "note");
        addPlace("Pictures", home + "/Pictures", "folder-pictures", "palette");
        addPlace("Videos", home + "/Videos", "folder-videos", "video");
        addPlace("Trash", "trash:///", "user-trash", "trash");
        addPlace("System (/)", "/", "drive-harddisk", "disk");

        for (const QStorageInfo& vol : QStorageInfo::mountedVolumes()) {
            if (!vol.isValid() || !vol.isReady()) continue;
            QString mp = vol.rootPath();
            if (mp == "/" || mp == home || mp.startsWith("/boot") || mp.startsWith("/sys") || mp.startsWith("/proc") ||
                mp.startsWith("/dev") || mp.startsWith("/run/user"))
                continue;
            QString label = vol.displayName().isEmpty() ? QFileInfo(mp).fileName() : vol.displayName();
            addPlace(label, mp, "drive-removable-media", "disk");
        }
    }

    void applyTheme(const apptheme::Theme& t) {
        QString activeIcons = detectSystemIconTheme(m_root, t);
        if (!activeIcons.isEmpty()) QIcon::setThemeName(activeIcons);

        resize(std::max(width(), px(980)), std::max(height(), px(640)));
        m_places->setFixedWidth(px(196));
        m_places->setIconSize(QSize(px(20), px(20)));
        m_tree->setIconSize(QSize(px(22), px(22)));
        m_grid->setIconSize(QSize(px(48), px(48)));
        m_grid->setGridSize(QSize(px(116), px(96)));
        if (auto* tb = qobject_cast<QHBoxLayout*>(m_toolbar->layout())) {
            tb->setContentsMargins(px(8), px(6), px(8), px(6));
            tb->setSpacing(px(6));
        }

        int rad = std::min(t.radius, px(10));
        QString hoverBg = apptheme::mix(t.bgAlt, t.accent, 0.16);
        QString altRow = apptheme::mix(t.surface, t.bgAlt, 0.55);
        QString fontFam = t.font.isEmpty() ? QString("Inter") : t.font.split(',').first().trimmed();
        int fn = std::max(10, t.fontNormal);
        int fs = std::max(9, t.fontSmall);

        QString qss = QString(R"(
            QMainWindow, QWidget {
                background-color: %1;
                color: %2;
                font-family: "%3", "Inter", "Noto Sans", sans-serif;
                font-size: %4px;
            }
            #fmToolbar {
                background-color: %5;
                border-bottom: 1px solid %6;
            }
            QToolButton, QPushButton {
                background-color: %7;
                color: %2;
                border: 1px solid %6;
                border-radius: %8px;
                padding: %9px %10px;
                font-weight: 500;
            }
            QToolButton:hover, QPushButton:hover {
                background-color: %11;
                border-color: %12;
            }
            QToolButton:pressed, QPushButton:pressed, QPushButton:checked {
                background-color: %12;
                color: %13;
            }
            QLineEdit {
                background-color: %1;
                color: %2;
                border: 1px solid %6;
                border-radius: %8px;
                padding: %9px %10px;
                selection-background-color: %12;
                selection-color: %13;
            }
            QLineEdit:focus {
                border-color: %12;
            }
            #fmPlaces {
                background-color: %5;
                color: %2;
                border: none;
                border-right: 1px solid %6;
                padding: %9px;
                outline: none;
            }
            #fmPlaces::item {
                border-radius: %8px;
                padding: 4px 6px;
            }
            #fmPlaces::item:hover {
                background-color: %11;
            }
            #fmPlaces::item:selected {
                background-color: %12;
                color: %13;
            }
            #fmTree, #fmGrid {
                background-color: %14;
                alternate-background-color: %15;
                color: %2;
                border: none;
                outline: none;
            }
            #fmTree::item {
                padding: %16px 4px;
            }
            #fmTree::item:hover, #fmGrid::item:hover {
                background-color: %11;
            }
            #fmTree::item:selected, #fmGrid::item:selected {
                background-color: %12;
                color: %13;
            }
            QHeaderView::section {
                background-color: %5;
                color: %17;
                border: none;
                border-bottom: 1px solid %6;
                border-right: 1px solid %6;
                padding: %9px 8px;
                font-size: %18px;
                font-weight: 600;
            }
            QMenu {
                background-color: %5;
                color: %2;
                border: 1px solid %19;
                padding: 4px;
            }
            QMenu::item {
                padding: 5px 22px 5px 12px;
                border-radius: %8px;
            }
            QMenu::item:selected {
                background-color: %12;
                color: %13;
            }
            QMenu::separator {
                height: 1px;
                background: %6;
                margin: 4px 6px;
            }
            QStatusBar {
                background-color: %5;
                color: %17;
                border-top: 1px solid %6;
                font-size: %18px;
            }
        )").arg(t.bg, t.fg, fontFam).arg(fn)
           .arg(t.bgAlt, t.lineDim, t.bgRaised).arg(rad).arg(px(4)).arg(px(9))
           .arg(hoverBg, t.accent, t.onAccent, t.surface, altRow).arg(px(4)).arg(t.fgDim).arg(fs).arg(t.line);
        setStyleSheet(qss);
        populatePlaces();
    }

    void navigateTo(const QString& target, bool recordHistory, const QString& selectItem = QString()) {
        QString norm = isTrashUri(target) ? QString("trash:///") : QDir(target).canonicalPath();
        if (norm.isEmpty()) norm = target;
        m_currentPath = norm;
        m_pathEdit->setText(m_currentPath);
        m_emptyTrashBtn->setVisible(isTrashUri(m_currentPath));
        setWindowTitle((isTrashUri(m_currentPath) ? QString("Trash") : QFileInfo(m_currentPath).fileName().isEmpty() ? QString("/") : QFileInfo(m_currentPath).fileName()) + " — FOLIO");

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
        if (isTrashUri(m_currentPath)) { navigateTo(QDir::homePath(), true); return; }
        QDir d(m_currentPath);
        if (d.cdUp()) navigateTo(d.absolutePath(), true);
    }

    void refresh(const QString& selectPath = QString()) {
        m_tree->setSortingEnabled(false);
        m_tree->clear();
        m_grid->clear();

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

            QString col2 = fi.lastModified().toString("yyyy-MM-dd HH:mm");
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

            auto* tit = new QTreeWidgetItem(m_tree);
            tit->setIcon(0, icon);
            tit->setText(0, fi.fileName());
            tit->setText(1, isDir ? "—" : formatSize(fi.size()));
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

        m_statusLabel->setText(QString("%1 folders, %2 files  ·  Space: Quick Look  ·  Right-click: Ark / RAVEN / LOCKET / NOX")
                                   .arg(dirsCount).arg(filesCount));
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
        if (paths.isEmpty()) return;
        QProcess::startDetached("sh", {m_root + "/scripts/quicklook.sh", paths.first()});
    }

    void createFolder() {
        if (isTrashUri(m_currentPath)) return;
        bool ok = false;
        QString name = QInputDialog::getText(this, "New Folder", "Folder name:", QLineEdit::Normal, "New Folder", &ok).trimmed();
        if (!ok || name.isEmpty() || name.contains('/')) return;
        QString dst = uniqueSibling(m_currentPath, name);
        if (QDir().mkpath(dst)) refresh(dst);
    }

    void renameSelected() {
        if (isTrashUri(m_currentPath)) return;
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
        m_statusLabel->setText(QString("%1 %2 item(s) to clipboard").arg(cut ? "Cut" : "Copied").arg(paths.size()));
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
        QString lastDst;
        for (const QString& src : sources) {
            QFileInfo sfi(src);
            if (!sfi.exists() && !sfi.isSymLink()) continue;
            QString dst = uniqueSibling(m_currentPath, sfi.fileName());
            if (cut) {
                if (!QFile::rename(src, dst)) {
                    if (copyRecursive(src, dst)) {
                        if (sfi.isDir() && !sfi.isSymLink()) QDir(src).removeRecursively(); else QFile::remove(src);
                    }
                }
            } else {
                copyRecursive(src, dst);
            }
            lastDst = dst;
        }
        if (cut) { m_clipPaths.clear(); m_clipCut = false; }
        refresh(lastDst);
    }

    void trashSelected() {
        if (isTrashUri(m_currentPath)) { deletePermanentlySelected(); return; }
        auto paths = selectedPaths();
        if (paths.isEmpty()) return;
        QString err;
        for (const QString& p : paths) moveToFreedesktopTrash(p, &err);
        refresh();
    }

    void restoreFromTrashSelected() {
        if (!isTrashUri(m_currentPath)) return;
        for (const auto& e : selectedEntries()) {
            if (e.trashOrig.isEmpty()) continue;
            QFileInfo origFi(e.trashOrig);
            QDir().mkpath(origFi.absolutePath());
            QString dst = uniqueSibling(origFi.absolutePath(), origFi.fileName());
            if (QFile::rename(e.path, dst)) {
                if (!e.trashInfo.isEmpty()) QFile::remove(e.trashInfo);
            }
        }
        refresh();
    }

    void deletePermanentlySelected() {
        auto sel = selectedEntries();
        if (sel.isEmpty()) return;
        if (QMessageBox::question(this, "Delete Permanently",
                                  QString("Permanently delete %1 item(s)? This cannot be undone.").arg(sel.size()),
                                  QMessageBox::Yes | QMessageBox::Cancel) != QMessageBox::Yes)
            return;
        for (const auto& e : sel) {
            if (e.isDir) QDir(e.path).removeRecursively(); else QFile::remove(e.path);
            if (!e.trashInfo.isEmpty()) QFile::remove(e.trashInfo);
        }
        refresh();
    }

    void emptyTrash() {
        if (QMessageBox::question(this, "Empty Trash", "Permanently delete all items in the Trash?",
                                  QMessageBox::Yes | QMessageBox::Cancel) != QMessageBox::Yes)
            return;
        QDir(trashFilesDir()).removeRecursively();
        QDir(trashInfoDir()).removeRecursively();
        QDir().mkpath(trashFilesDir());
        QDir().mkpath(trashInfoDir());
        refresh();
    }

    void extractArchiveHere(const QString& archivePath) {
        if (!QStandardPaths::findExecutable("ark").isEmpty()) {
            QProcess::startDetached("ark", {"--batch", "--autodestination", "--autosubfolder", archivePath});
            return;
        }
        if (!QStandardPaths::findExecutable("bsdtar").isEmpty()) {
            QProcess::startDetached("bsdtar", {"-xf", archivePath, "-C", m_currentPath});
        } else if (archivePath.endsWith(".zip", Qt::CaseInsensitive) && !QStandardPaths::findExecutable("unzip").isEmpty()) {
            QProcess::startDetached("unzip", {"-n", archivePath, "-d", m_currentPath});
        } else {
            QProcess::startDetached("tar", {"-xf", archivePath, "-C", m_currentPath});
        }
    }

    void compressSelection(const QStringList& paths) {
        if (paths.isEmpty() || isTrashUri(m_currentPath)) return;
        if (!QStandardPaths::findExecutable("ark").isEmpty()) {
            QStringList args = {"--changetofirstpath", "--add"};
            args.append(paths);
            QProcess::startDetached("ark", args);
            return;
        }
        bool ok = false;
        QString defName = QFileInfo(paths.first()).completeBaseName() + ".tar.gz";
        QString outName = QInputDialog::getText(this, "Compress to Archive", "Archive name (.tar.gz or .zip):", QLineEdit::Normal, defName, &ok).trimmed();
        if (!ok || outName.isEmpty()) return;
        QString dst = uniqueSibling(m_currentPath, outName);
        QStringList rels;
        for (const QString& p : paths) rels.append(QFileInfo(p).fileName());
        if (dst.endsWith(".zip", Qt::CaseInsensitive) && !QStandardPaths::findExecutable("zip").isEmpty()) {
            QStringList args = {"-r", dst};
            args.append(rels);
            QProcess::startDetached("zip", args, m_currentPath);
        } else {
            QStringList args = {"-czf", dst, "-C", m_currentPath};
            args.append(rels);
            QProcess::startDetached("tar", args);
        }
    }

    void openTerminalHere(const QString& dirPath) {
        QString term = "alacritty";
        for (const char* cand : {"alacritty", "foot", "kitty", "wezterm", "konsole"})
            if (!QStandardPaths::findExecutable(cand).isEmpty()) { term = cand; break; }
        QProcess::startDetached("sh", {m_root + "/scripts/with-profile.sh", term}, dirPath);
    }

    void openContextMenu(const QPoint& globalPos) {
        auto sel = selectedEntries();
        QStringList paths;
        bool anyDir = false, allFiles = !sel.isEmpty();
        for (const auto& e : sel) {
            paths.append(e.path);
            if (e.isDir) { anyDir = true; allFiles = false; }
        }
        const bool inTrash = isTrashUri(m_currentPath);

        QMenu menu(this);
        if (!sel.isEmpty() && !inTrash) {
            QAction* openAct = menu.addAction("Open");
            connect(openAct, &QAction::triggered, this, &FileManagerWindow::activateSelected);
            if (sel.size() == 1 && sel.first().isDir) {
                connect(menu.addAction("Open in New Window"), &QAction::triggered, this, [this, p = sel.first().path] {
                    QProcess::startDetached(QCoreApplication::applicationFilePath(), {p});
                });
            }
            connect(menu.addAction("Quick Look (Space)"), &QAction::triggered, this, &FileManagerWindow::triggerQuickLook);
            menu.addSeparator();

            // Ark / Archive tools
            if (sel.size() == 1 && !sel.first().isDir && isArchiveName(sel.first().path)) {
                if (!QStandardPaths::findExecutable("ark").isEmpty()) {
                    connect(menu.addAction("Open in Ark"), &QAction::triggered, this, [p = sel.first().path] {
                        QProcess::startDetached("ark", {p});
                    });
                }
                connect(menu.addAction("Extract Here"), &QAction::triggered, this, [this, p = sel.first().path] {
                    extractArchiveHere(p);
                });
            }
            connect(menu.addAction("Compress to Archive…"), &QAction::triggered, this, [this, paths] {
                compressSelection(paths);
            });
            menu.addSeparator();

            // RAVEN, LOCKET & NOX direct shell integration (ROADMAP 40)
            if (allFiles) {
                connect(menu.addAction("Send with RAVEN…"), &QAction::triggered, this, [this, paths] {
                    QStringList args = {m_root + "/scripts/raven-send.sh"};
                    args.append(paths);
                    QProcess::startDetached("sh", args);
                });
            }

            if (allFiles) {
                QMenu* locketMenu = menu.addMenu("LOCKET");
                auto runLocket = [this](const QStringList& extra, const QStringList& files) {
                    QStringList args = {m_root + "/scripts/locket-files.sh"};
                    args.append(extra);
                    args.append("--notify");
                    args.append("--");
                    args.append(files);
                    QProcess::startDetached("sh", args);
                };
                connect(locketMenu->addAction("Lock with LOCKET"), &QAction::triggered, this, [=] { runLocket({"lock"}, paths); });
                connect(locketMenu->addAction("Lock with a password…"), &QAction::triggered, this, [=] { runLocket({"lock", "--password"}, paths); });
                connect(locketMenu->addAction("Sign"), &QAction::triggered, this, [=] { runLocket({"sign"}, paths); });
                if (paths.size() == 1 && (paths.first().endsWith(".gpg", Qt::CaseInsensitive) || paths.first().endsWith(".pgp", Qt::CaseInsensitive)))
                    connect(locketMenu->addAction("Unlock"), &QAction::triggered, this, [=] { runLocket({"unlock"}, paths); });
                connect(locketMenu->addAction("Check signature"), &QAction::triggered, this, [=] { runLocket({"verify"}, paths); });
            }

            QMenu* noxMenu = menu.addMenu("NOX");
            connect(noxMenu->addAction("Send to NOX"), &QAction::triggered, this, [this, paths] {
                QStringList args = {m_root + "/scripts/nox-send.sh"};
                args.append(paths);
                QProcess::startDetached("sh", args);
            });
            if (paths.size() == 1) {
                connect(noxMenu->addAction("Summarise with NOX"), &QAction::triggered, this, [this, paths] {
                    QProcess::startDetached("sh", {m_root + "/scripts/nox-send.sh", "--summarise", paths.first()});
                });
                if (!anyDir) {
                    connect(noxMenu->addAction("Rename by content (NOX)"), &QAction::triggered, this, [this, paths] {
                        QProcess::startDetached("sh", {m_root + "/scripts/nox-send.sh", "--rename", paths.first()});
                    });
                }
            }
            menu.addSeparator();

            connect(menu.addAction("Copy (Ctrl+C)"), &QAction::triggered, this, [this] { copySelected(false); });
            connect(menu.addAction("Cut (Ctrl+X)"), &QAction::triggered, this, [this] { copySelected(true); });
            if (sel.size() == 1)
                connect(menu.addAction("Rename… (F2)"), &QAction::triggered, this, &FileManagerWindow::renameSelected);
            connect(menu.addAction("Copy Path"), &QAction::triggered, this, [paths] {
                QApplication::clipboard()->setText(paths.join('\n'));
            });
            connect(menu.addAction("Move to Trash (Del)"), &QAction::triggered, this, &FileManagerWindow::trashSelected);
        } else if (inTrash && !sel.isEmpty()) {
            connect(menu.addAction("Restore to Original Folder"), &QAction::triggered, this, &FileManagerWindow::restoreFromTrashSelected);
            connect(menu.addAction("Delete Permanently"), &QAction::triggered, this, &FileManagerWindow::deletePermanentlySelected);
        }

        if (!inTrash) {
            if (!menu.isEmpty()) menu.addSeparator();
            connect(menu.addAction("Paste (Ctrl+V)"), &QAction::triggered, this, &FileManagerWindow::pasteClipboard);
            connect(menu.addAction("New Folder… (Ctrl+Shift+N)"), &QAction::triggered, this, &FileManagerWindow::createFolder);
            connect(menu.addAction("Open Terminal Here"), &QAction::triggered, this, [this] { openTerminalHere(m_currentPath); });
        } else {
            if (!menu.isEmpty()) menu.addSeparator();
            connect(menu.addAction("Empty Trash…"), &QAction::triggered, this, &FileManagerWindow::emptyTrash);
        }
        menu.exec(globalPos);
    }
};

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setApplicationName("revish-files");
    app.setDesktopFileName("revish-files");
    app.setStyle(QStyleFactory::create("Fusion"));

    QString target;
    QString selectPath;
    bool dumpJson = false;
    const QStringList args = app.arguments().mid(1);
    for (int i = 0; i < args.size(); ++i) {
        if (args[i] == "--select" && i + 1 < args.size()) selectPath = args[++i];
        else if (args[i] == "--open" && i + 1 < args.size()) target = args[++i];
        else if (args[i] == "--dump-json") dumpJson = true;
        else if (!args[i].startsWith('-')) target = args[i];
    }
    if (target.startsWith("file://")) target = QUrl(target).toLocalFile();
    if (selectPath.startsWith("file://")) selectPath = QUrl(selectPath).toLocalFile();

    FileManagerWindow win(target, selectPath);
    if (dumpJson) {
        QByteArray out = QJsonDocument(win.dumpState()).toJson(QJsonDocument::Compact);
        fwrite(out.constData(), 1, size_t(out.size()), stdout);
        fputc('\n', stdout);
        return 0;
    }
    win.show();
    return app.exec();
}
