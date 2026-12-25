// SPDX-License-Identifier: MPL-2.0
// Weles — ZORIA's text and code editor. A folder in the sidebar, tabs, a command palette and a file finder, find and
// replace, search in files, language servers for diagnostics/completion/hover/definition/formatting, git marks in the
// gutter, markdown preview, categorized settings and a remembered session — and STYX: a right click on a selection (or the word or path under the pointer) shows what it can do, Ctrl+Enter does the first.
//
// Two builds (scripts/build-apps.sh): -DWELES_ZORIA gives zoria-weles, the desktop's editor, with STYX, the ZORIA
// menu and its windows as files (weles_fs.hpp); without it, weles-plain is the editor alone, for any desktop.
#ifdef WELES_ZORIA
#include "plumber.hpp"          // ZORIA's (tools/fs), on the include path of its build
#include "weles_fs.hpp"
constexpr bool welesZoria = true;
#define WELES_FOLLOW "Follow ZORIA"
#else
constexpr bool welesZoria = false;
#define WELES_FOLLOW "Follow desktop"
#endif
#include "weles_home.hpp"
#include "apptheme.hpp"
#include "weles_editor.hpp"
#include "weles_lsp.hpp"
#include "weles_palette.hpp"
#include "weles_prompt.hpp"
#include "weles_recover.hpp"
#include "weles_vi.hpp"
#include "weles_welcome.hpp"
#include "weles_ai.hpp"
#include "weles_accounts.hpp"
#include "weles_replace.hpp"
#include "weles_run.hpp"
#include "weles_learn.hpp"
#include "weles_plain.hpp"
#include "weles_tapp.hpp"
#include "weles_settings.hpp"
#include "weles_keys.hpp"
#include <QtWidgets>
#include <atomic>
#include <fcntl.h>
#include <memory>
#include <optional>
#include <sys/stat.h>
#include <unistd.h>

namespace {

// Do not source startup files or load scripts from the selected executable.
QStringList debuggerArgs(const QStringList &target, bool tui = false) {
    QStringList args{"-q", "-nx", "-iex", "set auto-load off", "-iex", "set debuginfod enabled off"};
    if (tui) args << "-tui";
    return args << "--args" << target;
}

struct ServerSpec {
    QString key;
    QStringList languages;
    QList<QStringList> commands;   // the first one installed wins
    QJsonObject options;
};

// Language servers Weles starts when a file of theirs is opened. Options keep them from running project code by
// themselves (build scripts, proc macros, background checks): opening a file should not build the project.
const QList<ServerSpec> &serverSpecs() {
    static const QList<ServerSpec> specs{
        {"clangd", {"c", "cpp"}, {{"clangd", "--background-index=false", "--enable-config=false", "--log=error"}}, {}},
        {"python", {"python"},
         {{"basedpyright-langserver", "--stdio"}, {"pyright-langserver", "--stdio"}, {"pylsp"}}, {}},
        {"rust-analyzer", {"rust"}, {{"rust-analyzer"}},
         QJsonObject{{"cargo", QJsonObject{{"buildScripts", QJsonObject{{"enable", false}}}}},
                     {"procMacro", QJsonObject{{"enable", false}}},
                     {"checkOnSave", false}}},
        {"gopls", {"go"}, {{"gopls"}}, {}},
        {"typescript", {"javascript", "javascriptreact", "typescript", "typescriptreact"},
         {{"typescript-language-server", "--stdio"}}, {}},
        {"bash", {"shellscript"}, {{"bash-language-server", "start"}}, {}},
        {"lua", {"lua"}, {{"lua-language-server"}}, {}},
        {"zls", {"zig"}, {{"zls"}}, {}},
        {"qmlls", {"qml"}, {{"qmlls6"}, {"qmlls"}}, {}},
    };
    return specs;
}
const ServerSpec *specFor(const QString &lang) {
    for (const auto &spec : serverSpecs())
        if (spec.languages.contains(lang))
            return &spec;
    return nullptr;
}

// Every file of a folder, relative, without hidden folders and the usual build and dependency trees.
QStringList scanFolder(const QString &root, const std::atomic_bool &stop) {
    static const QSet<QString> skip{"node_modules", "target", "build", "dist", "out", "__pycache__",
                                    "venv",         "_build", "zig-cache", "zig-out", "CMakeFiles"};
    QStringList out, stack{QString()};
    while (!stack.isEmpty() && out.size() < 60000 && !stop) {
        const auto rel = stack.takeLast();
        const QDir dir(rel.isEmpty() ? root : root + "/" + rel);
        for (const auto &info : dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden, QDir::Name)) {
            const auto name = info.fileName(), path = rel.isEmpty() ? name : rel + "/" + name;
            if (info.isDir()) {
                if (!info.isSymLink() && !name.startsWith('.') && !skip.contains(name))
                    stack << path;
            } else if (info.isFile())
                out << path;
        }
    }
    return out;
}

// An empty .git directory (e.g. a mount placeholder) is not a project.
bool gitMarker(const QDir &dir) {
    const auto marker = dir.filePath(".git");
    if (QFileInfo(marker + "/HEAD").isFile()) return true;
    QFile link(marker);
    return QFileInfo(marker).isFile() && link.open(QIODevice::ReadOnly) && link.read(8) == "gitdir: ";
}

QString markerRoot(const QString &file) {
    static const QStringList markers{".git", "compile_commands.json", "Cargo.toml", "go.mod", "package.json",
                                     "pyproject.toml", ".clangd", "build.zig"};
    for (QDir dir = QFileInfo(file).absoluteDir();; ) {
        for (const auto &m : markers)
            if (m == ".git" ? gitMarker(dir) : QFileInfo::exists(dir.filePath(m)))
                return dir.absolutePath();
        if (!dir.cdUp())
            break;
    }
    return QFileInfo(file).absolutePath();
}

QString gitRoot(const QString &file) {
    for (QDir dir = QFileInfo(file).absoluteDir();; ) {
        if (gitMarker(dir))
            return dir.absolutePath();
        if (!dir.cdUp())
            return {};
    }
}

QString shortcutText(const QAction *a) { return a->shortcut().toString(QKeySequence::NativeText); }

} // namespace

// Render decorations on the GUI thread, outside QFileSystemModel's worker.
static QIcon projectIcon(const QString &name, bool directory, QColor ink) {
    const auto ext = QFileInfo(name).suffix().toLower();
    static const QHash<QString, QString> labels{
        {"cpp","C+"},{"cc","C+"},{"c","C"},{"h","H"},{"hpp","H+"},{"py","Py"},
        {"rs","Rs"},{"js","JS"},{"ts","TS"},{"json","{}"},{"qml","Q"},{"md","M"},
        {"sh","$"},{"fish","$"},{"html","<>"},{"css","#"},{"go","Go"}};
    const QString label = directory ? QString() : labels.value(ext, "≡");
    const auto key = "weles-icon/" + ink.name() + "/" + label;
    QPixmap pix;
    if (!QPixmapCache::find(key, &pix)) {
        pix = QPixmap(32,32);
        pix.setDevicePixelRatio(2);
        pix.fill(Qt::transparent);
        QPainter paint(&pix);
        paint.setRenderHint(QPainter::Antialiasing);
        if (directory) {
            paint.setPen(QPen(ink, 1.15));
            paint.drawPolyline(QPolygonF{{1.5,6},{1.5,3},{6,3},{8,5},{14.5,5},{14.5,13},{1.5,13},{1.5,6},{14.5,6}});
        } else {
            const bool dark = ink.lightness() > 128;
            if (label.startsWith('C') || label.startsWith('H')) ink = QColor(dark ? "#75bbff" : "#1663a3");
            else if (label == "Q" || label == "$") ink = QColor(dark ? "#7edabb" : "#17745b");
            else if (label != "≡") ink = QColor(dark ? "#edbe77" : "#905608");
            paint.setPen(ink);
            QFont f("sans-serif");
            f.setPixelSize(label.size() > 1 ? 10 : 13);
            f.setBold(true);
            paint.setFont(f);
            paint.drawText(QRect(0,0,16,16), Qt::AlignCenter, label);
        }
        paint.end();
        QPixmapCache::insert(key, pix);
    }
    return QIcon(pix);
}

class ProjectDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void initStyleOption(QStyleOptionViewItem *opt, const QModelIndex &index) const override {
        QStyledItemDelegate::initStyleOption(opt, index);
        auto model = static_cast<const QFileSystemModel *>(index.model());
        opt->icon = projectIcon(opt->text, model->isDir(index), opt->palette.color(QPalette::Text));
        opt->features |= QStyleOptionViewItem::HasDecoration;
    }
};

class GitDiffView : public QPlainTextEdit {
public:
    using QPlainTextEdit::QPlainTextEdit;
    std::function<void(QString,int)> jump;
    void follow(QTextBlock block) {
        static const QRegularExpression header(R"(^@@ -[0-9]+(?:,[0-9]+)? \+([0-9]+)(?:,[0-9]+)? @@)");
        int offset = 0;
        for (; block.isValid(); block = block.previous()) {
            const auto text = block.text();
            if (text.startsWith("@@ ")) {
                const auto match = header.match(text);
                if (!match.hasMatch()) return;
                const int line = match.captured(1).toInt() + offset;
                for (auto file = block.previous(); file.isValid(); file = file.previous()) {
                    auto s = file.text();
                    if (s.startsWith("diff --git ") || s == "+++ /dev/null") return;
                    const auto old = file.previous().text();
                    if (s.startsWith("+++ b/") && (old.startsWith("--- a/") || old == "--- /dev/null")) {
                        jump(s.mid(6).section('\t',0,0), line);
                        return;
                    }
                }
                return;
            }
            if (text.startsWith("diff --git ") || text.startsWith("@@@")) return;
            auto prev = block.previous().text();
            if (prev.startsWith('+') || prev.startsWith(' ')) ++offset;
        }
    }
protected:
    void keyPressEvent(QKeyEvent *e) override {
        if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) follow(textCursor().block());
        else QPlainTextEdit::keyPressEvent(e);
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override {
        if (e->button() == Qt::LeftButton) follow(cursorForPosition(e->pos()).block());
        else QPlainTextEdit::mouseDoubleClickEvent(e);
    }
};

class Weles : public QMainWindow {
    friend class WelesTui;
#ifdef WELES_TEST
    friend struct IntegrationTest;
#endif
    // ---- widgets ------------------------------------------------------------------------------------------------
    // two sides at most, each with its own tabs; `tabs` is the one being worked in
    QTabWidget *left = new QTabWidget, *right = new QTabWidget, *tabs = left;
    QSplitter *sides = new QSplitter(Qt::Horizontal);
    QSplitter *outer = new QSplitter(Qt::Horizontal), *column = new QSplitter(Qt::Vertical),
              *editorRow = new QSplitter(Qt::Horizontal);
    QWidget *sidebar = new QWidget;
    QLabel *sidebarTitle = new QLabel;
    QTreeView *tree = new QTreeView;
    QFileSystemModel *fsModel = new QFileSystemModel(this);
    QTabWidget *panel = new QTabWidget;
    QListWidget *problems = new QListWidget;
    weles::ExplainCard *problemCard = new weles::ExplainCard;
    weles::Hints *hints = new weles::Hints(&settings);
    weles::FirstSteps *steps = new weles::FirstSteps;
    weles::Practice practice;
    QPointer<Buffer> practiceTab;
    QToolButton *runButton = nullptr, *styleButton = new QToolButton;
    QLineEdit *searchBox = new QLineEdit, *searchGlob = new QLineEdit;
    QToolButton *searchCase = new QToolButton, *searchRegex = new QToolButton;
    QTreeWidget *results = new QTreeWidget;
    QLineEdit *folderReplace = new QLineEdit;
    QToolButton *searchWord = new QToolButton;
    QPushButton *replaceButton = new QPushButton("Replace"), *takeBackButton = new QPushButton("Take it back");
    weles::PlaceDelegate *placeRows = new weles::PlaceDelegate(results);
    QList<weles::Place> places;                 // what the rows of the results stand for
    bool replacing = false, writing = false;    // the results have ticks; files are being written
    QTimer placeTimer;
    QLabel *searchStatus = new QLabel;
    QTextBrowser *preview = new QTextBrowser;
    QWidget *findBar = new QWidget, *replaceRow = new QWidget;
    QLineEdit *findBox = new QLineEdit, *replaceBox = new QLineEdit;
    QToolButton *findCase = new QToolButton, *findWord = new QToolButton, *findRegexButton = new QToolButton;
    QLabel *findCount = new QLabel;
    Palette *palette = new Palette(this);
    Prompt *prompt = new Prompt(this);
    Welcome *welcome = new Welcome;
    AiPanel *aiPanel = new AiPanel;
    QStackedWidget *center = new QStackedWidget;   // the documents, or the welcome page while none is open
    bool welcomeDismissed = false;
    QAction *viAction = nullptr;
    QLabel *viLabel = new QLabel;
    QToolButton *diagButton = new QToolButton, *branchButton = new QToolButton, *serverButton = new QToolButton,
                *langButton = new QToolButton, *indentButton = new QToolButton, *eolButton = new QToolButton,
                *posButton = new QToolButton;

    // ---- state --------------------------------------------------------------------------------------------------
    QHash<QString, WelesLsp *> servers;
    QFileSystemWatcher watcher;
    QFileSystemWatcher keysWatcher;           // keys.json and its folder, so that a save applies at once
    QList<QAction *> scriptActions;           // the scripts and sequences keys.json adds
    QMenu *scriptsMenu = nullptr;
    QSettings settings{WELES_HOME, "weles"};
    QPointer<WelesSettingsDialog> settingsDialog;
    QString editorFontFamily;
    bool defaultUseTabs = false;
    int defaultIndentWidth = 4;
    bool autoDetectIndent = true;
    bool formatOnSave = false;
    bool trimOnSave = false;
    int rulerColumn = 100;
    bool zoriaPanelEnabled = true;
    bool showTrailEnabled = true;
    bool showStatusBarEnabled = true;
    bool restoreSessionEnabled = true;
    weles::Recovery recovery;                // copies of unsaved text, for a window that never got to close
    bool autoGitRootEnabled = true;
    bool welcomeEnabled = true;
    bool aiEnabled = true;
    int aiTabIndex = -1;
    QString root;
    QStringList files;
    bool indexing = false;
    std::shared_ptr<std::atomic_bool> closing = std::make_shared<std::atomic_bool>(false);
    std::shared_ptr<std::atomic_int> searchGeneration = std::make_shared<std::atomic_int>(0);
    QList<QPointer<QThread>> threads;
    QList<QAction *> commands;
    QHash<QString, QMenu *> menus;
    QAction *sidebarAction = nullptr, *wrapAction = nullptr, *whitespaceAction = nullptr, *guidesAction = nullptr,
            *rulerAction = nullptr, *previewAction = nullptr, *hiddenAction = nullptr, *pairsAction = nullptr,
            *zoriaPanelAction = nullptr;
    int zoom = 0;
    QString syntaxTheme;
    struct Spot {
        QString path;
        int position;
    };
    QList<Spot> back, forward;
    QPointer<Buffer> hoverBuffer;
    QPoint hoverPoint;
    QString hoverDiag;
    QTimer previewTimer, problemsTimer;
    QPointer<Buffer> requestedBuffer;
    int requestedPosition = -1, requestedRevision = -1;
    apptheme::Theme theme;

    Buffer *at(int i) const { return static_cast<Buffer *>(tabs->widget(i)); }
    Buffer *current() const { return at(tabs->currentIndex()); }
    QList<Buffer *> views() const {
        QList<Buffer *> list;
        for (auto side : {left, right})
            for (int i = 0; i < side->count(); ++i) list << static_cast<Buffer *>(side->widget(i));
        return list;
    }
    QList<Buffer *> buffers() const {   // the open files: one that is on both sides is there once
        auto list = views();
        list.erase(std::remove_if(list.begin(), list.end(), [](auto b) { return b->of; }), list.end());
        return list;
    }
    bool inFront(Buffer *b) const { return current() && current()->file() == b->file(); }
    Buffer *bufferFor(const QString &uri) const {
        for (auto b : buffers())
            if (!b->path.isEmpty() && b->uri() == uri)
                return b;
        return nullptr;
    }
    void message(const QString &s) { statusBar()->showMessage(s, 5000); }
    int fontSize() const { return qBound(8, qMax(16, theme.fontNormal + 1) + zoom, 48); }

    // ---- background work ----------------------------------------------------------------------------------------
    void background(std::function<void()> work) {
        auto thread = QThread::create(std::move(work));
        connect(thread, &QThread::finished, thread, &QObject::deleteLater);
        threads.removeAll(nullptr);
        threads << thread;
        thread->start();
    }
    void indexFolder() {
        if (root.isEmpty() || indexing)
            return;
        indexing = true;
        const auto folder = root;
        auto stop = closing;
        background([this, folder, stop] {
            auto list = scanFolder(folder, *stop);
            if (*stop)
                return;
            QMetaObject::invokeMethod(this, [this, folder, list] {
                indexing = false;
                if (folder != root) {
                    // setRoot may have requested a second index while the old one was busy.
                    indexFolder();
                    return;
                }
                files = list;
                palette->refresh();
            }, Qt::QueuedConnection);
        });
    }

    // ---- language servers ---------------------------------------------------------------------------------------
    WelesLsp *lspOf(Buffer *b) const {
        auto spec = b ? specFor(b->lang) : nullptr;
        return spec ? servers.value(spec->key) : nullptr;
    }
    WelesLsp *serverFor(Buffer *b) {
        auto spec = specFor(b->lang);
        if (!spec || b->path.isEmpty())
            return nullptr;
        if (auto lsp = servers.value(spec->key))
            return lsp;
        QString exe;
        QStringList args;
        for (const auto &command : spec->commands) {
            exe = QStandardPaths::findExecutable(command.first());
            if (!exe.isEmpty()) {
                args = command.mid(1);
                break;
            }
        }
        if (exe.isEmpty())
            return nullptr;
        auto lsp = new WelesLsp;
        lsp->setParent(this);
        lsp->name = QFileInfo(exe).fileName();
        const auto key = spec->key;
        servers.insert(key, lsp);
        lsp->status = [this, lsp](QString s) {
            if (lspOf(current()) == lsp)
                serverButton->setText(s);
            if (s.contains("unavailable") || s.contains("stopped"))
                message(s);
        };
        lsp->initialized = [this, lsp] {
            for (auto b : buffers())
                if (lspOf(b) == lsp)
                    sync(b);
            refresh();
        };
        lsp->diagnostics = [this](QString uri, QJsonArray list) {
            auto b = bufferFor(uri);
            if (b && !b->debounce.isActive()) {
                b->setErrors(list);
                problemsTimer.start();
            }
        };
        lsp->definition = [this](QString path, QJsonObject pos) {
            if (!requestCurrent())
                return;
            pushSpot();
            if (auto b = openFile(path))
                b->go(pos);
        };
        lsp->complete = [this](QString, QJsonArray items) { suggest(items); };
        lsp->hover = [this](QString uri, QString text) {
            if (hoverBuffer && hoverBuffer->uri() == uri && (QCursor::pos() - hoverPoint).manhattanLength() < 24 &&
                !text.isEmpty())
                showTip(hoverDiag, text);
        };
        lsp->formatted = [this](QString uri, QJsonArray edits) {
            if (auto b = bufferFor(uri)) {
                if (b->debounce.isActive() || !validEdits(b, edits)) return message("Formatting skipped: document changed or invalid edits");
                b->applyEdits(edits);
                message(edits.isEmpty() ? "Already formatted" : "Formatted");
            }
        };
        lsp->start(rootFor(b), exe, args, spec->options);
        return lsp;
    }
    QString rootFor(Buffer *b) const {
        if (!root.isEmpty() && b->path.startsWith(root + "/"))
            return root;
        return markerRoot(b->path);
    }
    void sync(Buffer *b) {
        b = b->file();
        if (b->path.isEmpty() || b->lang.isEmpty())
            return;
        b->debounce.stop();
        if (auto lsp = serverFor(b); lsp && lsp->running())
            lsp->update(b->uri(), b->lang, b->toPlainText());
    }
    bool requestCurrent() const {
        return requestedBuffer && current() == requestedBuffer &&
               current()->textCursor().position() == requestedPosition &&
               current()->document()->revision() == requestedRevision;
    }
    void lookup(bool completion, bool manual = true) {
        auto b = current();
        auto lsp = lspOf(b);
        const bool ready = lsp && lsp->running() && lsp->has(b->uri());
        if (completion && !ready) {
            wordCompletion(b, manual);
            return;
        }
        if (!ready) {
            message(b->lang.isEmpty() ? "No language for this file"
                                      : "No language server running for " + b->lang);
            return;
        }
        if (b->debounce.isActive())
            sync(b);
        requestedBuffer = b;
        requestedPosition = b->textCursor().position();
        requestedRevision = b->document()->revision();
        auto c = b->textCursor();
        lsp->lookup(b->uri(), c.blockNumber(), c.positionInBlock(), completion);
    }
    void suggest(const QJsonArray &items) {
        if (!requestCurrent() || !current()->hasFocus())
            return;
        auto b = current();
        QList<QPair<QString, QJsonObject>> sorted;
        for (auto v : items) {
            auto o = v.toObject();
            sorted.append({o["sortText"].toString(o["label"].toString()), o});
        }
        std::stable_sort(sorted.begin(), sorted.end(), [](auto &a, auto &b) { return a.first < b.first; });
        static const QRegularExpression placeholder("\\$\\{\\d+(?::([^}]*))?\\}"), tabstop("\\$\\d+");
        QList<weles::Completion> list;
        for (auto &[_, o] : sorted) {
            auto edit = o["textEdit"].toObject();
            auto label = o["label"].toString().trimmed();
            auto text = edit["newText"].toString(o["insertText"].toString(label));
            if (o["insertTextFormat"].toInt() == 2)
                text = text.replace(placeholder, "\\1").replace(tabstop, "");
            if (text.isEmpty())
                continue;
            list.append({label, text, o["detail"].toString().trimmed(), o["filterText"].toString(label),
                         o["kind"].toInt()});
            if (list.size() >= 500)
                break;
        }
        if (list.isEmpty()) {
            wordCompletion(b, false);
            return;
        }
        b->showCompletions(list, b->wordStart());
    }
    // without a language server: the words of the open files
    void wordCompletion(Buffer *b, bool manual) {
        const auto prefix = b->currentPrefix();
        if (prefix.size() < (manual ? 1 : 3)) {
            if (manual)
                message("Type the start of a word first");
            return;
        }
        static const QRegularExpression word("[A-Za-z_][A-Za-z0-9_]{2,}");
        QSet<QString> seen;
        QList<weles::Completion> list;
        auto all = buffers();
        all.removeAll(b);
        all.prepend(b);
        for (auto other : all) {
            auto it = word.globalMatch(other->toPlainText().left(1 << 20));
            while (it.hasNext() && list.size() < 8000) {
                auto w = it.next().captured();
                if (w == prefix || seen.contains(w))
                    continue;
                seen.insert(w);
                list.append({w, w, {}, w, 1});
            }
        }
        if (list.isEmpty()) {
            if (manual)
                message("No completions");
            return;
        }
        b->showCompletions(list, b->wordStart());
    }
    void showTip(const QString &diag, const QString &markdown) {
        if (!hoverBuffer)
            return;
        if (markdown.isEmpty()) {
            QToolTip::showText(hoverPoint, diag, hoverBuffer->viewport());
            return;
        }
        QTextDocument doc;
        auto md = markdown.left(6000);
        if (!diag.isEmpty())
            md = "**" + QString(diag).replace("*", "\\*").replace("\n", "**  \n**") + "**\n\n---\n\n" + md;
        doc.setMarkdown(md);
        QToolTip::showText(hoverPoint, doc.toHtml(), hoverBuffer->viewport());
    }
    void hoverAt(Buffer *b, QPoint global, int line, int col, QString diag) {
        hoverBuffer = b;
        hoverPoint = global;
        hoverDiag = diag;
        auto lsp = lspOf(b);
        if (!diag.isEmpty())
            QToolTip::showText(global, diag, b->viewport());
        else
            QToolTip::hideText();
        if (lsp && lsp->running() && lsp->has(b->uri()) && lsp->can("hoverProvider")) {
            if (b->debounce.isActive())
                sync(b);
            lsp->hoverAt(b->uri(), line, col);
        }
    }
    // Keep a document identity as well as a revision: closing and reopening a tab can reuse a revision.
    struct LspSnapshot {
        QPointer<Buffer> source;
        QHash<QString, QPair<QPointer<Buffer>, int>> tabs;
        qint64 started;
    };
    void applyWorkspaceEdit(const QJsonObject &edit, const LspSnapshot &snapshot) {
        auto source = snapshot.source;
        if (!source || current() != source) return message("Source tab changed. Try again.");
        QMap<QString, QJsonArray> files;
        auto changes = edit["changes"].toObject();
        for (auto it = changes.begin(); it != changes.end(); ++it) {
            if (!it.value().isArray()) return message("Invalid edit list");
            files.insert(it.key(), it.value().toArray());
        }
        for (auto entry : edit["documentChanges"].toArray()) {
            auto change = entry.toObject(), doc = change["textDocument"].toObject();
            auto uri = doc["uri"].toString();
            if (change.contains("kind") || !change["edits"].isArray() || files.contains(uri))
                return message("Only text changes are supported. Nothing applied.");
            if (doc["version"].isDouble() && (!lspOf(source) || lspOf(source)->version(uri) != doc["version"].toInt()))
                return message("Document version changed. Try again.");
            files.insert(uri, change["edits"].toArray());
        }
        if (files.isEmpty()) return message("No edits returned");
        if (files.size() > 50) return message("Edit spans more than 50 files. Nothing applied.");
        const QDir project(rootFor(source));
        const auto projectPath = project.canonicalPath();
        QStringList paths;
        for (const auto &uri : files.keys()) {
            const QUrl url(uri);
            const auto path = QFileInfo(url.toLocalFile()).canonicalFilePath();
            if (!url.isLocalFile() || path.isEmpty() || !QFileInfo(path).isFile() || paths.contains(path)
                || (uri != source->uri() && (projectPath.isEmpty() || !path.startsWith(projectPath + "/"))))
                return message("Unsupported file or path outside project. Nothing applied.");
            paths << path;
        }
        if (paths.size() > 1 || paths.first() != source->path) {
            QStringList names;
            for (const auto &path : paths) names << project.relativeFilePath(path);
            if (prompt->choose("Apply changes in open tabs?", names.join('\n') + "\n\nReview before saving. Undo separately in each tab.",
                               {"Apply", "Cancel"}) != 0) return;
        }
        if (!source || current() != source) return;
        auto origin = snapshot.tabs.value(source->uri());
        if (origin.first != source || origin.second != source->document()->revision())
            return message("Source changed. No edits applied.");
        QMap<Buffer *, QJsonArray> plan;
        int i = 0, count = 0;
        for (auto it = files.cbegin(); it != files.cend(); ++it) {
            const auto path = paths.at(i++);
            auto b = bufferFor(it.key());
            if (snapshot.tabs.contains(it.key())) {
                auto old = snapshot.tabs.value(it.key());
                if (!b || old.first != b || b->document()->revision() != old.second)
                    return message("File changed. No edits applied.");
            } else {
                if (b || QFileInfo(path).lastModified().toMSecsSinceEpoch() >= snapshot.started)
                    return message("File changed. No edits applied.");
                b = openFile(path);
                bring(source);
                if (!b) return;
            }
            if (b->isReadOnly() || !validEdits(b, it.value())) return message("Invalid or overlapping edits. Nothing applied.");
            plan.insert(b, it.value());
            count += it.value().size();
        }
        for (auto it = plan.cbegin(); it != plan.cend(); ++it) it.key()->applyEdits(it.value());
        source->setFocus();
        message(QString("%1 edits in %2 files · review before saving").arg(count).arg(plan.size()));
    }
    static bool validEdits(Buffer *b, const QJsonArray &edits) {
        auto offset = [b](QJsonObject pos) {
            const int line = pos["line"].toInt(-1), col = pos["character"].toInt(-1);
            if (line < 0 || col < 0) return -1;
            const auto block = b->document()->findBlockByNumber(line);
            if (!block.isValid() || col >= block.length()) return -1;
            if (col && b->document()->characterAt(block.position()+col).isLowSurrogate()) return -1;
            return block.position() + col;
        };
        QList<QPair<int,int>> ranges;
        for (auto value : edits) {
            auto obj = value.toObject(), range = obj["range"].toObject();
            int start = offset(range["start"].toObject()), end = offset(range["end"].toObject());
            if (!obj["newText"].isString() || start < 0 || end < start || obj.contains("annotationId")) return false;
            ranges.append({start,end});
        }
        std::sort(ranges.begin(), ranges.end());
        for (int i = 1; i < ranges.size(); ++i)
            if (ranges[i-1].second > ranges[i].first || ranges[i-1].first == ranges[i].first) return false;
        return true;
    }
    void signatureHelp(Buffer *b, QJsonObject result) {
        auto list = result["signatures"].toArray();
        if (list.isEmpty()) return message("No signature at the cursor");
        auto sig = list.at(qBound(0, result["activeSignature"].toInt(), int(list.size()-1))).toObject();
        auto label = sig["label"].toString();
        int active = sig["activeParameter"].toInt(result["activeParameter"].toInt());
        const QJsonValue param = sig["parameters"].toArray().at(active).toObject().value("label");
        int start = -1, end = -1;
        if (param.isArray()) {
            start = param.toArray().at(0).toInt(-1);
            end = param.toArray().at(1).toInt(-1);
        } else if (!param.toString().isEmpty()) {
            start = label.indexOf(param.toString());
            end = start + param.toString().size();
        }
        QString html = label.toHtmlEscaped();
        if (start >= 0 && end > start && end <= label.size())
            html = label.left(start).toHtmlEscaped() + "<b><u>" + label.mid(start,end-start).toHtmlEscaped()
                   + "</u></b>" + label.mid(end).toHtmlEscaped();
        QToolTip::showText(b->viewport()->mapToGlobal(b->cursorRect().bottomLeft()), "<pre>" + html + "</pre>", b->viewport());
        message(label);
    }
    void languageAction(QString op) {
        QPointer<Buffer> b = current();
        auto server = lspOf(b);
        const auto provider = (op + "Provider").toLatin1();
        if (!b || !server || !server->running() || !server->can(provider.constData()))
            return message("Language server unavailable or missing " + op);
        const auto cursor = b->textCursor();
        const int revision = b->document()->revision();
        auto location = [](QTextCursor c) { return QJsonObject{{"line",c.blockNumber()},{"character",c.positionInBlock()}}; };
        QJsonObject params{{"position",location(cursor)}};
        if (op == "rename") {
            auto word = cursor;
            word.select(QTextCursor::WordUnderCursor);
            auto name = prompt->text("Rename symbol", "Review the edits in your tabs before saving.",
                                     word.selectedText(), "New name", "Rename").trimmed();
            if (name.isEmpty() || !b || current() != b || b->document()->revision() != revision) return;
            params["newName"] = name;
        } else if (op == "references") {
            params["context"] = QJsonObject{{"includeDeclaration",true}};
        } else if (op == "codeAction") {
            auto a = cursor, z = cursor;
            a.setPosition(cursor.selectionStart());
            z.setPosition(cursor.selectionEnd());
            QJsonArray diagnostics;
            for (auto d : b->reported) {
                auto r = d.toObject()["range"].toObject();
                if (r["start"].toObject()["line"].toInt() <= z.blockNumber()
                    && r["end"].toObject()["line"].toInt() >= a.blockNumber()) diagnostics.append(d);
            }
            params = {{"range",QJsonObject{{"start",location(a)},{"end",location(z)}}},
                      {"context",QJsonObject{{"diagnostics",diagnostics},{"triggerKind",1}}}};
        }
        LspSnapshot snapshot{b, {}, QDateTime::currentMSecsSinceEpoch()};
        for (auto tab : buffers()) {
            if (lspOf(tab) == server && (tab->debounce.isActive() || !server->has(tab->uri()))) sync(tab);
            snapshot.tabs.insert(tab->uri(), {tab,tab->document()->revision()});
        }
        if (!server->has(b->uri())) return message("Save the file before requesting language assistance");
        server->request(op, b->uri(), params, [this,op,snapshot,cursor,revision](QJsonValue reply, QString error) {
            auto source = snapshot.source;
            if (!source || current() != source || source->document()->revision() != revision || source->textCursor() != cursor) return;
            if (!error.isEmpty()) return message(error);
            if (op == "signatureHelp") return signatureHelp(source, reply.toObject());
            if (op == "rename") return applyWorkspaceEdit(reply.toObject(), snapshot);
            QList<Palette::Item> rows;
            for (auto item : reply.toArray()) {
                auto obj = item.toObject();
                if (op == "references") {
                    const auto path = QUrl(obj["uri"].toString()).toLocalFile();
                    if (path.isEmpty()) continue;
                    auto pos = obj["range"].toObject()["start"].toObject();
                    auto label = QDir(rootFor(source)).relativeFilePath(path) + ":" + QString::number(pos["line"].toInt()+1)
                                 + ":" + QString::number(pos["character"].toInt()+1);
                    rows.append({label, {}, [this,path,pos] {
                        pushSpot();
                        if (auto tab = openFile(path)) tab->go(pos);
                    }, label});
                } else if (obj["edit"].isObject() && !obj.contains("disabled") && !obj.contains("command")) {
                    rows.append({obj["title"].toString(), obj["kind"].toString(), [this,snapshot,obj] {
                        applyWorkspaceEdit(obj["edit"].toObject(), snapshot);
                    }, {}});
                }
            }
            if (rows.isEmpty()) return message(op == "references" ? "No references found" : "No text-only actions available");
            palette->open("", rows, op == "references" ? "References" : "Code actions");
        });
    }
    // ---- writing conventions (weles_style.hpp) --------------------------------------------------------------------
    const weles::Convention *conventionOf(const Buffer *b) const {
        if (!b || b->lang.isEmpty()) return nullptr;
        const auto chosen = [this](const QString &lang) { return weles::convention(settings.value("convention/" + lang).toString()); };
        auto c = chosen(b->lang);
        if (!c && b->path.endsWith(".h")) c = chosen("c");   // a .h is C as much as C++
        return c && againstProject(b, *c) ? nullptr : c;
    }
    // a project whose .editorconfig indents another way has the last word: the convention steps aside there
    static bool againstProject(const Buffer *b, const weles::Convention &c) {
        const auto &p = b->project;
        return (p.tabs && *p.tabs != c.tabs) || (!c.tabs && p.indent && p.indent != c.indent);
    }
    int rulerFor(const Buffer *b) const {
        if (const auto n = b->project.longest) return *n && (conventionOf(b) || rulerAction->isChecked()) ? *n : 0;
        if (auto c = conventionOf(b); c && c->ruler) return c->ruler;
        return rulerAction->isChecked() ? rulerColumn : 0;
    }
    // the indentation and the ruler of a tab: what its project says, else its convention's, else the file's own
    void applyConvention(Buffer *b, bool detect = false) {
        b = b->file();
        if (const auto project = weles::projectOf(b->path); project != b->project) {
            b->project = project;
            detect = true;
        }
        if (auto c = conventionOf(b)) {
            b->useTabs = c->tabs;
            b->indentWidth = c->indent;
            b->tabWidth = 0;
        } else if (detect) {
            b->useTabs = defaultUseTabs;
            b->indentWidth = defaultIndentWidth;
            b->tabWidth = 0;
            if (autoDetectIndent) b->detectIndent();
        }
        const auto &p = b->project;
        if (p.tabs) b->useTabs = *p.tabs;
        if (p.indents()) {
            // with tabs a step is one tab, as wide as the project shows it
            if (const int n = b->useTabs ? p.tab : p.indent) b->indentWidth = n;
            b->tabWidth = b->useTabs ? 0 : p.tab;
        }
        b->ruler = rulerFor(b);
        b->showTabs();
        b->refreshGutter();
        checkStyle(b);
    }
    // an .editorconfig may have been written, here or by another program
    void followProject(Buffer *b) {
        if (b) b = b->file();
        if (!b || weles::projectOf(b->path) == b->project) return;
        applyConvention(b, true);
        refresh();
    }
    // the text as the project wants it on disk; what is worth telling is returned
    QString tidy(Buffer *b, const weles::Project &p, bool trim) {
        if (trim) b->trimTrailingWhitespace();
        if (p.newline.value_or(false)) b->endWithNewline();
        QString said;
        if (p.crlf && *p.crlf != b->crlf) {
            if (b->original.contains('\n')) said = QString("the lines now end with %1, as .editorconfig says").arg(*p.crlf ? "CRLF" : "LF");
            b->crlf = *p.crlf;
        }
        if (p.bom) b->bom = *p.bom;
        if (!p.charset.isEmpty()) {
            const auto text = b->toPlainText();
            if (p.charset != "latin1" || std::any_of(text.begin(), text.end(), [](QChar c) { return c.unicode() > 127; }))
                said = QString(".editorconfig asks for %1, Weles writes UTF-8").arg(p.charset);
        }
        return said;
    }
    void onMany(const std::function<void(Buffer *)> &f) {
        onBuffer([&](Buffer *b) { b->viKeys ? message("Vi mode has one cursor") : f(b); });
    }
    void toggleLineEnds() {
        onBuffer([this](Buffer *view) {
            auto b = view->file();
            if (const auto p = b->project.crlf; p && *p == b->crlf)
                return message(QString("The project's .editorconfig says %1").arg(*p ? "CRLF" : "LF"));
            b->crlf = !b->crlf;
            b->document()->setModified(true);
            b->told();
            refresh();
        });
    }
    QList<weles::Note> departures(Buffer *b) const {
        auto c = conventionOf(b);
        if (!c || b->blockCount() > 20000) return {};
        return settled(b, weles::departures(*c, b->lines(), b->path));
    }
    static QList<weles::Note> settled(const Buffer *b, QList<weles::Note> list) {
        // the spaces behind the cursor are still being typed
        const int here = b->hasFocus() ? b->textCursor().blockNumber() : -1;
        list.erase(std::remove_if(list.begin(), list.end(), [here](const weles::Note &n) { return n.rule == "trailing" && n.line == here; }), list.end());
        if (b->project.longest) list.erase(std::remove_if(list.begin(), list.end(), [](const weles::Note &n) { return n.rule == "width"; }), list.end());
        return list;
    }
    // after a pause in typing: a long file is read beside the window, a short one at once
    void checkStyleSoon(Buffer *b) {
        const auto c = conventionOf(b);
        if (!c || b->blockCount() <= 1500 || b->blockCount() > 20000) return checkStyle(b);
        const auto stop = closing;
        background([this, stop, c, b = QPointer<Buffer>(b), text = b->lines(), path = b->path, revision = b->document()->revision()] {
            const auto list = weles::departures(*c, text, path);
            if (*stop) return;
            QMetaObject::invokeMethod(this, [this, c, b, list, revision] {
                if (b && conventionOf(b) == c && b->document()->revision() == revision) showNotes(b, settled(b, list));
            }, Qt::QueuedConnection);
        });
    }
    void checkStyle(Buffer *b) {
        b->styleTimer.stop();
        showNotes(b, departures(b));
    }
    void showNotes(Buffer *b, const QList<weles::Note> &list) {
        const auto before = b->notes;
        b->setNotes(list);
        if (b->notes != before) problemsTimer.start();
        if (b == current()) showStyle();
    }
    static QString shortName(const weles::Convention &c) {
        static const QHash<QString, QString> names{{"openbsd", "OpenBSD"}, {"linux", "Linux kernel"}, {"gnu", "GNU"}, {"llvm", "LLVM"}, {"pep8", "PEP 8"},
                                                   {"google-shell", "Google"}, {"go", "gofmt"}, {"rust", "Rust style"}, {"google-js", "Google"}};
        return names.value(c.key, c.name);
    }
    void showStyle() {
        auto b = current();
        auto c = conventionOf(b);
        styleButton->setVisible(c);
        if (!c) return;
        const int n = int(b->notes.size());
        styleButton->setText(n ? QString("%1 · %2").arg(shortName(*c)).arg(n) : shortName(*c) + " ✓");
        styleButton->setToolTip(c->name + (n ? QString("\n%1 place%2 to change · click to see them").arg(n).arg(n == 1 ? "" : "s") : QString("\nNothing to change")));
    }
    void setConvention(const QString &lang, const QString &key) {
        key.isEmpty() ? settings.remove("convention/" + lang) : settings.setValue("convention/" + lang, key);
        for (auto b : buffers())
            if (b->lang == lang || (lang == "c" && b->path.endsWith(".h"))) applyConvention(b, true);
        refresh();
        updateProblems();
        if (settingsDialog) settingsDialog->refreshValues();
        const auto c = weles::convention(key);
        if (auto b = current(); b && c && !conventionOf(b) && (b->lang == lang || (lang == "c" && b->path.endsWith(".h"))))
            return message(c->name + " · not in this file: the project's .editorconfig indents another way");
        message(c ? c->name + " · each place that differs is underlined, and listed under Problems" : QString("No convention"));
    }
    void pickConvention() {
        auto b = current();
        if (!b) return;
        QList<Palette::Item> rows;
        const auto lang = b->lang;
        const auto now = conventionOf(b);
        for (const auto &c : weles::conventions())
            if (c.language == lang || (c.language == "c" && b->path.endsWith(".h")))
                rows.append({c.name, now && now->key == c.key ? "in use" : "", [this, &c] { setConvention(c.language, c.key); }, {}});
        if (rows.isEmpty()) return message("No convention for this language · there are some for C, C++, Python, shell, Go, Rust and JavaScript");
        if (now) rows.append({"None", "", [this, now] { setConvention(now->language, {}); }, {}});
        palette->open("", rows, "Writing convention");
    }
    // Every change for one rule, or the one at `line`. Read anew, since the text may have moved on.
    void followRule(Buffer *b, const QString &rule, int line, bool all) {
        QJsonArray edits;
        QList<QPair<int, int>> taken;
        const auto spot = [b](const QJsonObject &p) { return b->positionOf(p); };
        for (const auto &n : departures(b)) {
            if (n.rule != rule || n.edits.isEmpty() || (all ? !n.sure : n.line != line)) continue;
            QList<QPair<int, int>> spans;
            bool clear = true;
            for (auto v : n.edits) {
                const auto range = v.toObject()["range"].toObject();
                spans.append({spot(range["start"].toObject()), spot(range["end"].toObject())});
                for (const auto &t : taken) clear = clear && (spans.last().second <= t.first || spans.last().first >= t.second);
            }
            if (!clear) continue;
            taken += spans;
            for (auto v : n.edits) edits.append(v);
            if (!all) break;
        }
        if (edits.isEmpty()) return message("The text changed · nothing to do here any more");
        b->applyEdits(edits);
        checkStyle(b);
        updateProblems();
        hints->offer("undo", "Every change can be taken back with");
    }
    // The file through its convention's own formatter. False: there is none, or it could not read the file.
    bool formatByConvention(Buffer *b, QString &problem) {
        auto c = conventionOf(b);
        if (!c) return false;
        const auto exe = QStandardPaths::findExecutable(c->formatter.first());
        if (exe.isEmpty()) {
            problem = "Install " + c->formatter.first() + " to format by " + c->name;
            return false;
        }
        auto args = c->formatter.mid(1);
        const auto name = b->path.isEmpty() ? QString("file." + QString(c->language == "c" ? "c" : c->language == "cpp" ? "cpp" : "js")) : b->path;
        for (auto &a : args) a.replace("%f", name);
        QProcess p;
        p.setWorkingDirectory(workDir());
        p.start(exe, args);
        p.write(b->toPlainText().toUtf8());
        p.closeWriteChannel();
        if (!p.waitForFinished(5000) || p.exitStatus() != QProcess::NormalExit || p.exitCode()) {
            p.kill();
            p.waitForFinished(500);
            problem = c->formatter.first() + " cannot read this file · is there an error in it?";
            return false;
        }
        const auto text = QString::fromUtf8(p.readAllStandardOutput());
        if (text.isEmpty() && !b->document()->isEmpty()) return false;
        b->become(text);
        checkStyle(b);
        return true;
    }
    void formatDocument() {
        auto b = current();
        if (auto c = conventionOf(b)) {
            QString problem;
            const int revision = b->document()->revision();
            if (formatByConvention(b, problem))
                return message((b->document()->revision() == revision ? "Already formatted by " : "Formatted by ") + c->name);
            if (!lspOf(b) || !problem.startsWith("Install")) return message(problem);
        }
        auto lsp = lspOf(b);
        if (!lsp || !lsp->running() || !lsp->can("documentFormattingProvider")) {
            message("No formatter for this file (needs a language server that formats)");
            return;
        }
        sync(b);
        lsp->format(b->uri(), b->indentWidth, !b->useTabs);
    }

    // ---- theme --------------------------------------------------------------------------------------------------
    // Weles's own looks. "Follow ZORIA" keeps the desktop's colours; every one gets the same calm, rounded shapes.
    struct Look {
        QString key, name;
        bool dark;
        QString bg, chrome, raised, fg, dim, faint, line, rule, accent, onAccent, critical, amber, syntax;
        QJsonObject diagnostics = {};
    };
    static const QList<Look> &builtinLooks() {
        static const QList<Look> list{
            {"graphite", "Graphite", true, "#1e1e20", "#252528", "#2e2e32", "#e6e6e9", "#9b9ba1", "#5d5d63", "#4a4a50",
             "#38383c", "#0a84ff", "#ffffff", "#ff453a", "#ffd60a", "Atom One Dark"},
            {"paper", "Paper", false, "#ffffff", "#f5f5f7", "#ffffff", "#1d1d1f", "#6e6e73", "#aeaeb2", "#c7c7cc",
             "#e2e2e7", "#007aff", "#ffffff", "#ff3b30", "#b25000", "GitHub Light"},
            {"midnight", "Midnight", true, "#0f111a", "#141722", "#1c2030", "#d4d9e8", "#8089a5", "#4a5068", "#343a50",
             "#232838", "#7aa2f7", "#0f111a", "#f7768e", "#e0af68", "Tokyo Night"},
            {"ember", "Ember", true, "#1c1917", "#221f1c", "#2c2825", "#ece3d5", "#a69a8a", "#6a6056", "#4a433c",
             "#35302b", "#f59e0b", "#1c1917", "#fb4934", "#fabd2f", "gruvbox Dark"},
            {"fjord", "Fjord", true, "#2b303b", "#262b35", "#343b48", "#e5e9f0", "#a3acbd", "#616e88", "#4c566a",
             "#3b4252", "#88c0d0", "#2b303b", "#bf616a", "#ebcb8b", "Nord"},
            {"lilac", "Lilac", true, "#1e1e2e", "#181825", "#27273b", "#cdd6f4", "#9399b2", "#585b70", "#45475a",
             "#2b2c3f", "#cba6f7", "#1e1e2e", "#f38ba8", "#f9e2af", "Catppuccin Mocha"},
            {"dune", "Dune", false, "#fbf7ef", "#f3eee3", "#fffdf8", "#3b3a36", "#7d786c", "#b5ad9c", "#cfc6b2",
             "#e6dfcf", "#c2571a", "#ffffff", "#c8341f", "#9a6700", "Solarized Light"},
            {"vesper", "Vesper", true, "#141419", "#1c1c23", "#292831", "#efe8dc", "#b6aca1", "#928880", "#524c4a",
             "#343138", "#ef9480", "#241613", "#ff827b", "#f0c77b", "ayu Mirage"},
            {"glass", "Cirrus", false, "#f5faff", "#e7f2fc", "#ffffff", "#173451", "#49647d", "#617b94", "#adc9e1",
             "#d1e3f2", "#1266ab", "#ffffff", "#b02b47", "#905000", "Tokyo Night Light"},
            {"grove", "Grove", true, "#101c1a", "#152521", "#20352f", "#e0f0e5", "#a0bcb2", "#79998d", "#405c52",
             "#293e37", "#8ce1b0", "#10261a", "#ff8e86", "#f4cb85", "GitHub Dark"},
            {"porcelain", "Porcelain", false, "#fcfafb", "#f3edf1", "#ffffff", "#382f3e", "#695a70", "#836e80", "#d0bdcc",
             "#e8dce4", "#8b3972", "#ffffff", "#b32944", "#92551a", "Catppuccin Latte"},
            {"attache", "Attaché", true, "#141516", "#202123", "#2d3033", "#f1f1ef", "#b4b6b9", "#909396", "#51555b",
             "#36393d", "#ff6270", "#20070c", "#ff938a", "#f7c75f", "VSCodium Dark"},
            {"wonderland", "Wonderland", true, "#171126", "#211931", "#302445", "#f4ecd8", "#c5b7da", "#998ab4", "#584378",
             "#392951", "#e99bfa", "#210f2a", "#ff7998", "#ebc578", "Dracula"},
        };
        return list;
    }
    QList<Look> loadedLooks = builtinLooks();
    const QList<Look> &looks() const { return loadedLooks; }
    QFileSystemWatcher themeFiles;
    QTimer themeTimer;
    const QString themeDir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/" WELES_DIR "/themes";
    using ColorFields = QMap<QString, QString Look::*>;
    static const ColorFields &colorFields() {
        static const ColorFields fields{
            {"bg",&Look::bg}, {"chrome",&Look::chrome}, {"raised",&Look::raised}, {"fg",&Look::fg},
            {"dim",&Look::dim}, {"faint",&Look::faint}, {"line",&Look::line}, {"rule",&Look::rule},
            {"accent",&Look::accent}, {"onAccent",&Look::onAccent}, {"critical",&Look::critical}, {"amber",&Look::amber}};
        return fields;
    }
    static bool parseLook(QJsonObject obj, Look &out, QString &why) {
        why = "unknown base theme";
        auto parent = obj.take("extends");
        auto key = parent.isUndefined() ? QStringLiteral("graphite") : parent.toString();
        bool found = false;
        for (const auto &l : builtinLooks())
            if (l.key == key) { out = l; found = true; break; }
        if (!found) return false;
        why = "expected a name of 1–64 characters";
        out.name = obj.take("name").toString().simplified();
        if (out.name.isEmpty() || out.name.size() > 64) return false;
        if (obj.contains("dark")) {
            why = "dark must be boolean";
            if (!obj.value("dark").isBool()) return false;
            out.dark = obj.take("dark").toBool();
        }
        if (obj.contains("syntax")) {
            why = "syntax must be an installed theme name";
            if (!obj.value("syntax").isString()) return false;
            auto syntax = obj.take("syntax").toString();
#ifdef WELES_SYNTAX
            if (!syntax.isEmpty() && syntax != out.syntax && !definitions().theme(syntax).isValid()) return false;
#endif
            out.syntax = syntax;
        }
        static const QRegularExpression rgb("^#[0-9a-fA-F]{6}$");
        if (obj.contains("diagnostics")) {
            why = "diagnostics must be an object";
            if (!obj.value("diagnostics").isObject()) return false;
            out.diagnostics = obj.take("diagnostics").toObject();
            for (auto it = out.diagnostics.begin(); it != out.diagnostics.end(); ++it) {
                why = "invalid diagnostics." + it.key() + " (expected #RRGGBB)";
                if (!Buffer::diagnosticKeys().contains(it.key()) || !rgb.match(it.value().toString()).hasMatch()) return false;
            }
        }
        for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
            why = "invalid field " + it.key() + " (expected #RRGGBB)";
            auto field = colorFields().value(it.key());
            if (!field || !rgb.match(it.value().toString()).hasMatch()) return false;
            out.*field = it.value().toString();
        }
        return true;
    }
    // The preview is never written to settings. Only a valid file on disk may replace the recovery copy.
    std::optional<Look> previewLook;
    QTimer previewLookTimer;
    quint64 themeRevision = 0;
    QString themeWarning;
    QHash<QString,QByteArray> validThemes;
    const Look *selectedLook() const {
        if (previewLook && previewLook->key == look) return &*previewLook;
        for (const auto &l : looks()) if (l.key == look) return &l;
        return nullptr;
    }
    void rememberLook() {
        if (!validThemes.contains(look)) return;
        const auto data = validThemes.value(look);
        if (settings.value("themeRecovery/key").toString() == look &&
            settings.value("themeRecovery/json").toByteArray() == data) return;
        settings.setValue("themeRecovery/key", look);
        settings.setValue("themeRecovery/json", data);
    }
    static bool readLook(const QByteArray &data, const QString &key, Look &entry, QString &why) {
        if (data.size() > 65536) { why = "larger than 64 KiB"; return false; }
        QJsonParseError err;
        auto doc = QJsonDocument::fromJson(data, &err);
        if (err.error != QJsonParseError::NoError) {
            why = QString("line %1: %2").arg(data.left(err.offset).count('\n')+1).arg(err.errorString());
            return false;
        }
        if (!parseLook(doc.object(), entry, why)) return false;
        entry.key = key;
        return true;
    }
    bool themeDocument(Buffer *b) const {
        return b && look.startsWith("json:") && b->path == themeDir + "/" + look.mid(5);
    }
    void previewCurrentLook() {
        Buffer *draft = nullptr;
        for (auto b : buffers())
            if (themeDocument(b) && b->document()->isModified()) draft = b;
        if (draft) {
            Look entry;
            QString why;
            if (!readLook(draft->toPlainText().toUtf8(), look, entry, why)) {
                themeWarning = "Invalid theme preview · " + why;
                ++themeRevision;
                return message(themeWarning);
            }
            previewLook = entry;
            themeWarning.clear();
        } else {
            previewLook.reset();
            themeWarning = diskThemeWarning;
        }
        if (settings.value("syntaxTheme").toString().isEmpty()) syntaxTheme = lookSyntax();
        themeChanged(desktopTheme);
        if (!themeWarning.isEmpty()) message(themeWarning);
        else if (draft) message("Theme preview · save to keep");
        else if (statusBar()->currentMessage().startsWith("Invalid theme") ||
                 statusBar()->currentMessage().startsWith("Theme preview")) statusBar()->clearMessage();
    }
    QString diskThemeWarning;
    void loadLooks(bool refresh = true) {
        QDir dir(themeDir);
        dir.mkpath(".");
        if (!themeFiles.directories().contains(themeDir)) themeFiles.addPath(themeDir);
        QList<Look> list = builtinLooks();
        QHash<QString,QByteArray> next;
        diskThemeWarning.clear();
        for (auto info : dir.entryInfoList({"*.json"}, QDir::Files | QDir::NoSymLinks)) {
            QFile f(info.absoluteFilePath());
            if (!themeFiles.files().contains(f.fileName())) themeFiles.addPath(f.fileName());
            const auto key = "json:" + info.fileName();
            Look entry;
            QString why;
            auto data = f.open(QIODevice::ReadOnly) ? f.read(65537) : QByteArray();
            if (!readLook(data,key,entry,why)) {
                if (look == key) diskThemeWarning = "Invalid theme " + info.fileName() + " · " + why;
                data = validThemes.value(key);
                if (data.isEmpty() && settings.value("themeRecovery/key").toString() == key)
                    data = settings.value("themeRecovery/json").toByteArray();
                if (data.isEmpty() || !readLook(data,key,entry,why)) continue;
            }
            next.insert(key,data);
            list.append(entry);
        }
        loadedLooks = list;
        validThemes = next;
        rememberLook();
        themeWarning = diskThemeWarning;
        if (refresh && look.startsWith("json:")) previewCurrentLook();
    }
    void initLooks() {
        loadLooks(false);
        previewLookTimer.setSingleShot(true);
        previewLookTimer.setInterval(250);
        connect(&previewLookTimer, &QTimer::timeout, this, [this] { previewCurrentLook(); });
        themeTimer.setSingleShot(true);
        connect(&themeTimer, &QTimer::timeout, this, [this] { loadLooks(); });
        auto later = [this] { themeTimer.start(180); };
        connect(&themeFiles, &QFileSystemWatcher::fileChanged, this, later);
        connect(&themeFiles, &QFileSystemWatcher::directoryChanged, this, later);
    }
    void createLook() {
        auto name = prompt->text("New JSON theme", "Copy the current palette and edit it in Weles.", {}, "Theme name", "Create").simplified();
        if (name.isEmpty()) return;
        if (name.size() > 64 || name.startsWith('.') || name.contains('/')) return message("Invalid theme name");
        QJsonObject obj{{"name",name},{"dark",theme.dark},{"syntax",syntaxTheme}};
        if (auto l = selectedLook(); l && !l->diagnostics.isEmpty()) obj["diagnostics"] = l->diagnostics;
        Look l{"", name, theme.dark, theme.bg, theme.bgAlt, theme.bgRaised, theme.fg, theme.fgDim,
               theme.fgFaint, theme.line, theme.lineDim, theme.accent, theme.onAccent, theme.critical, theme.amber, syntaxTheme};
        for (auto it = colorFields().cbegin(); it != colorFields().cend(); ++it) obj.insert(it.key(), l.*it.value());
        QFile f(themeDir + "/" + name + ".json");
        if (!f.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return message(f.errorString());
        auto data = QJsonDocument(obj).toJson();
        if (f.write(data) != data.size() || !f.flush()) { f.remove(); return message("Theme write failed"); }
        f.close();
        loadLooks();
        setLook("json:" + name + ".json");
        openFile(f.fileName(), true);
    }
    QString look;            // a key of looks(), or empty for the desktop's colours
    apptheme::Theme desktopTheme;
    apptheme::Theme styled(apptheme::Theme t) const {
        if (auto active = selectedLook()) {
            const auto &l = *active;
            t.dark = l.dark;
            t.bg = t.surface = l.bg, t.bgAlt = l.chrome, t.bgRaised = l.raised;
            t.fg = l.fg, t.fgDim = l.dim, t.fgFaint = l.faint, t.line = l.line, t.lineDim = l.rule;
            t.accent = t.live = l.accent, t.onAccent = l.onAccent, t.critical = l.critical, t.amber = l.amber;
        }
        return t;
    }
    QString lookSyntax() const {
        if (auto l = selectedLook()) return l->syntax;
        return {};
    }
    QString lookName() const {
        if (auto l = selectedLook()) return l->name;
        return WELES_FOLLOW;
    }
    static QString uiFamily(const QString &fallback) {
        static const QStringList wanted{"SF Pro Text", "Inter", "Inter Variable", "Geist", "IBM Plex Sans", "Cantarell", "Noto Sans"};
        const auto families = QFontDatabase::families();
        for (const auto &f : wanted)
            if (families.contains(f)) return f;
        return fallback;
    }
    void setLook(QString key) {
        previewLookTimer.stop();
        previewLook.reset();
        themeWarning.clear();
        diskThemeWarning.clear();
        look = key;
        settings.setValue("look", look);
        if (look.startsWith("json:")) loadLooks(false);
        syntaxTheme = lookSyntax();
        settings.setValue("syntaxTheme", QString());   // follows the theme
        themeChanged(desktopTheme);
        statusBar()->clearMessage();
        if (!themeWarning.isEmpty()) message(themeWarning);
        for (auto b : buffers())
            if (themeDocument(b) && b->document()->isModified()) previewLookTimer.start();
    }
    void pickLook() {
        QList<Palette::Item> list;
        // the whole window is restyled once the palette has closed, outside its key event
        auto later = [this](const QString &key) { QTimer::singleShot(0, this, [this, key] { setLook(key); }); };
        list.append({WELES_FOLLOW, look.isEmpty() ? "current · the desktop's colours" : "the desktop's colours",
                     [later] { later({}); }, {}, {desktopTheme.bg, desktopTheme.fg, desktopTheme.accent}});
        for (const auto &l : looks())
            list.append({l.name, (l.key == look ? "current · " : QString()) + (l.dark ? "dark" : "light"),
                         [later, key = l.key] { later(key); }, {}, {l.bg, l.fg, l.accent}});
        palette->open("", list, "Theme");
    }
    void themeChanged(const apptheme::Theme &desktop) {
        ++themeRevision;
        desktopTheme = desktop;
        const auto t = styled(desktop);
        theme = t;
        QPalette p;
        for (auto pair : std::initializer_list<std::pair<QPalette::ColorRole, QString>>{
                 {QPalette::Window, t.bgAlt},
                 {QPalette::Base, t.bg},
                 {QPalette::AlternateBase, t.bgAlt},
                 {QPalette::Text, t.fg},
                 {QPalette::Button, t.bgRaised},
                 {QPalette::ButtonText, t.fg},
                 {QPalette::WindowText, t.fg},
                 {QPalette::Highlight, apptheme::mix(t.bg, t.accent, t.dark ? 0.38 : 0.28)},
                 {QPalette::HighlightedText, t.fg},
                 {QPalette::ToolTipBase, t.bgRaised},
                 {QPalette::ToolTipText, t.fg},
                 {QPalette::Link, t.accent},
                 {QPalette::PlaceholderText, t.fgFaint}})
            p.setColor(pair.first, QColor(pair.second));
        qApp->setPalette(p);
        QToolTip::setPalette(p);
        placeRows->gone = QColor(t.critical);
        placeRows->fresh = QColor(t.dark ? "#5fc27e" : "#28793f");
        placeRows->dim = changeRows->dim = QColor(t.fgDim);
        // the values every rule below uses, by name
        const QHash<QString, QString> v{
            {"bg", t.bg}, {"chrome", t.bgAlt}, {"raised", t.bgRaised}, {"fg", t.fg}, {"dim", t.fgDim}, {"faint", t.fgFaint},
            {"rule", t.lineDim}, {"line", t.line}, {"accent", t.accent}, {"onAccent", t.onAccent}, {"critical", t.critical},
            {"amber", t.amber}, {"good", t.dark ? "#5fc27e" : "#28793f"},
            {"was", apptheme::mix(t.bgAlt, t.critical, 0.20)}, {"now", apptheme::mix(t.bgAlt, t.dark ? "#5fc27e" : "#28793f", 0.20)},
            {"hover", apptheme::rgba(t.fg, t.dark ? 0.07 : 0.05)}, {"press", apptheme::rgba(t.fg, t.dark ? 0.12 : 0.09)},
            {"soft", apptheme::rgba(t.accent, t.dark ? 0.22 : 0.14)}, {"softer", apptheme::rgba(t.accent, 0.12)},
            {"edge", apptheme::rgba(t.fg, t.dark ? 0.10 : 0.12)}, {"thumb", apptheme::rgba(t.fg, 0.16)},
            {"thumbHot", apptheme::rgba(t.fg, 0.30)}, {"field", t.dark ? apptheme::mix(t.bg, t.fg, 0.04) : t.bg},
            {"accentHot", apptheme::mix(t.accent, t.dark ? "#ffffff" : "#000000", 0.12)},
        };
        QString css = R"(
            QMainWindow, #sidebar, #findbar, QStatusBar { background: @chrome; }
            QWidget { selection-background-color: @soft; selection-color: @fg; }
            QMenu { background: @raised; border: 1px solid @edge; padding: 5px; }
            QMenu::item { padding: 6px 30px 6px 12px; border-radius: 6px; color: @fg; }
            QMenu::item:selected { background: @accent; color: @onAccent; }
            QMenu::item:disabled { color: @faint; }
            QMenu::separator { height: 1px; background: @rule; margin: 5px 8px; }
            QMenu::indicator { width: 14px; height: 14px; left: 6px; }

            #workspaceBar { background: @chrome; border-bottom: 1px solid @rule; }
            #workspaceBar QToolButton { padding: 5px 7px; border: 0; border-radius: 7px; background: transparent; color: @fg; }
            #workspaceBar QToolButton:hover { background: @hover; }
            #workspaceBar QToolButton:pressed { background: @press; }
            #workspaceBar QToolButton::menu-indicator { image: none; width: 0px; }
            #workspaceBar QToolButton#finder { padding: 5px 16px; color: @dim; background: @field; border: 1px solid @rule;
                                               border-radius: 8px; text-align: left; }
            #workspaceBar QToolButton#finder:hover { border-color: @line; color: @fg; }
            #workspaceBar QToolButton#desktopActions { font-weight: 600; color: @accent; background: @softer; padding: 5px 10px; }
            #workspaceBar QToolButton#desktopActions:hover { background: @soft; }

            QTabWidget::pane { border: 0; }
            QTabBar { background: @chrome; border: 0; }
            #documents QTabBar { qproperty-drawBase: 0; }
            QTabBar::tab { padding: 7px 8px 7px 12px; margin: 6px 0 0 4px; background: transparent; color: @dim; border: 0;
                           border-top-left-radius: 8px; border-top-right-radius: 8px; min-width: 60px; }
            QTabBar::tab:selected { background: @bg; color: @fg; }
            QTabBar::tab:hover:!selected { background: @hover; color: @fg; }
            #documents[worked="true"] QTabBar::tab:selected { border-top: 2px solid @accent; padding-top: 5px;
                           border-top-left-radius: 0; border-top-right-radius: 0; }
            #resting { background: @bg; color: @faint; border-bottom: 1px solid @rule; padding-left: 20px; }
            #dropSide { background: @soft; color: @fg; border: 1px solid @accent; }
            #corner { background: transparent; }
            #corner > QToolButton { margin: 6px 6px 0 0; padding: 3px 8px; border: 0; border-radius: 6px; color: @dim; background: transparent; }
            #corner > QToolButton:hover { background: @hover; color: @fg; }
            #closeDocument { border: 0; padding: 0; color: @faint; background: transparent; border-radius: 5px; }
            #closeDocument:hover { background: @press; color: @fg; }

            #trail { background: @bg; border-bottom: 1px solid @rule; }
            #trail QToolButton { color: @dim; padding: 3px 4px; border: 0; border-radius: 5px; background: transparent; }
            #trail QToolButton:hover { background: @hover; color: @fg; }
            #trail QToolButton#symbol:enabled { color: @fg; }
            #trail QLabel { color: @faint; }
            #trail QLabel#unsaved { color: @amber; }

            QStatusBar { color: @dim; border-top: 1px solid @rule; padding: 0 4px; min-height: 26px; }
            QStatusBar::item { border: 0; }
            QStatusBar QLabel { color: @dim; }
            QStatusBar QToolButton { padding: 2px 8px; border: 0; border-radius: 5px; color: @dim; background: transparent; }
            QStatusBar QToolButton:hover { background: @hover; color: @fg; }

            #sidebar { border-left: 1px solid @rule; }
            #sidebar QTreeView, #sidebar QListWidget { background: transparent; border: 0; outline: 0; padding: 2px 6px; }
            #sidebar QTreeView::item, #sidebar QListWidget::item { padding: 4px 4px; border-radius: 6px; color: @fg; }
            #sidebar QTreeView::item:hover, #sidebar QListWidget::item:hover { background: @hover; }
            #sidebar QTreeView::item:selected, #sidebar QListWidget::item:selected { background: @soft; color: @fg; }
            #sidebar QTreeView::branch { background: transparent; }
            #sidebarTitle { color: @dim; padding: 12px 14px 6px 14px; font-weight: 600; font-size: 11px; letter-spacing: 0.6px; }
            #sidebar QLabel { color: @dim; font-weight: 600; }
            #sidebar QToolButton, #sidebar QPushButton, #panel QToolButton {
                padding: 5px 10px; border-radius: 6px; border: 0; background: @hover; color: @fg; }
            #sidebar QToolButton:hover, #sidebar QPushButton:hover, #panel QToolButton:hover { background: @press; }
            #panel QTabBar::tab { padding: 6px 12px; margin: 6px 0 4px 6px; border-radius: 7px; min-width: 0; }
            #panel QTabBar::tab:selected { background: @hover; color: @fg; }
            #projectPages > QTabBar { background: @hover; border-radius: 8px; margin: 8px 8px 4px 8px; }
            #projectPages > QTabBar::tab { min-width: 0; padding: 4px 6px; margin: 2px; border-radius: 6px; color: @dim;
                                           background: transparent; font-weight: 500; }
            #projectPages > QTabBar::tab:selected { background: @raised; color: @fg; }
            #projectPages > QTabBar::tab:hover:!selected { color: @fg; background: transparent; }
            #sidebar QProgressBar { background: @hover; border: 0; border-radius: 2px; }
            #sidebar QProgressBar::chunk { background: @accent; border-radius: 2px; }
            #projectTasks::indicator, #gitChanges::indicator, #searchResults::indicator, #allChanges::indicator, #hunkIn::indicator { border: 1px solid @line; width: 13px; height: 13px; border-radius: 4px; background: @field; }
            #projectTasks::indicator:checked, #gitChanges::indicator:checked, #searchResults::indicator:checked,
            #allChanges::indicator:checked, #hunkIn::indicator:checked { border: 1px solid @accent; background: @accent; }
            #gitChanges::indicator:indeterminate, #searchResults::indicator:indeterminate, #allChanges::indicator:indeterminate {
                border: 1px solid @accent; width: 13px; height: 13px; border-radius: 4px; background: @soft; }
            #commitMessage { background: @field; border: 1px solid @rule; border-radius: 7px; padding: 3px 5px; color: @fg; }
            #commitMessage:focus { border: 1px solid @accent; }
            #commitError { color: @critical; }
            #commitNote { color: @dim; font-size: 12px; }
            #sidebar QPushButton#commitButton, #replaceButton { background: @accent; color: @onAccent; border: 0; border-radius: 7px; padding: 7px 14px; font-weight: 500; }
            #sidebar QPushButton#commitButton:hover, #replaceButton:hover { background: @accentHot; }
            #takeBackButton, #hunkBack { background: @hover; color: @fg; border: 0; border-radius: 7px; padding: 6px 12px; }
            #takeBackButton:hover, #hunkBack:hover { background: @press; }
            #hunk { background: @chrome; border: 1px solid @line; border-radius: 8px; }
            #hunkWas, #hunkNow { padding: 4px 10px; color: @fg; }
            #hunkWas { background: @was; border-top-left-radius: 7px; border-top-right-radius: 7px; }
            #hunkNow { background: @now; }
            #hunkIn { color: @fg; }
            #commitCard { background: @chrome; border: 1px solid @line; border-radius: 8px; }
            #commitCard QLabel { color: @dim; background: transparent; }
            #commitCard QLabel#commitSay { color: @fg; }
            #commitCard QPushButton { background: @hover; color: @fg; border: 0; border-radius: 7px; padding: 6px 12px; }
            #commitCard QPushButton:hover, #commitCard QPushButton:focus { background: @press; }
            QDockWidget::title { background: @chrome; padding: 7px; color: @dim; }

            QSplitter::handle { background: @rule; }
            QSplitter::handle:horizontal { width: 1px; } QSplitter::handle:vertical { height: 1px; }
            QScrollBar:vertical { background: transparent; width: 10px; margin: 0; }
            QScrollBar:horizontal { background: transparent; height: 10px; margin: 0; }
            QScrollBar::handle { background: @thumb; border-radius: 3px; margin: 2px; min-height: 30px; min-width: 30px; }
            QScrollBar::handle:hover { background: @thumbHot; }
            QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
            QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }

            QLineEdit { background: @field; border: 1px solid @rule; border-radius: 7px; padding: 5px 9px; color: @fg; }
            QLineEdit:focus { border: 1px solid @accent; }

            #palette { background: @raised; border: 1px solid @edge; border-radius: 12px; }
            #palette QLineEdit { padding: 8px 10px; border: 0; border-bottom: 1px solid @rule; border-radius: 0;
                                 background: transparent; font-size: 15px; }
            #palette QListWidget { background: transparent; border: 0; outline: 0; }
            #palette QListWidget::item { border-radius: 7px; color: @fg; }
            #palette QListWidget::item:selected { background: @accent; color: @onAccent; }
            QListWidget#completion { background: @raised; border: 1px solid @edge; border-radius: 9px; outline: 0; padding: 3px; }
            QListWidget#completion::item { padding: 2px 6px; border-radius: 6px; color: @fg; }
            QListWidget#completion::item:selected { background: @accent; color: @onAccent; }

            #panel { border-top: 1px solid @rule; }
            #panel QListWidget, #panel QTreeWidget { background: @bg; border: 0; outline: 0; }
            #panel QListWidget::item, #panel QTreeWidget::item { padding: 3px 6px; border-radius: 5px; }
            #panel QListWidget::item:selected, #panel QTreeWidget::item:selected { background: @soft; color: @fg; }
            #explain { background: @chrome; border: 0; border-top: 1px solid @rule; }
            #explainSay { color: @fg; font-size: 14px; font-weight: 600; }
            #explainWhy { color: @fg; }
            #explainOriginal { color: @dim; font-family: monospace; font-size: 12px; }
            #explain QPushButton { padding: 6px 14px; border-radius: 7px; border: 0; font-weight: 500; background: @hover; color: @fg; }
            #explain QPushButton:hover { background: @press; }
            #explain QPushButton#explainFix { background: @accent; color: @onAccent; }
            #explain QPushButton#explainFix:hover { background: @accentHot; }
            #explain QPushButton:focus { border: 1px solid @line; }
            #run, #runTerminal { background: @bg; }
            #runHead { background: @bg; }
            #runState { color: @dim; font-weight: 600; }
            #runState[kind="good"] { color: @good; }
            #runState[kind="bad"] { color: @critical; }
            #workspaceBar QToolButton#runFile { font-weight: 600; padding: 5px 10px; }
            #hintWords { color: @dim; }
            #hintKey { color: @fg; background: @hover; border: 1px solid @edge; border-radius: 5px; padding: 0 6px; font-size: 12px; }
            #firstSteps { background: @chrome; border: 0; }
            #stepsTitle { color: @fg; font-weight: 600; }
            #firstSteps QToolButton { border: 0; border-radius: 6px; padding: 2px 8px; color: @dim; background: transparent; }
            #firstSteps QToolButton:hover { background: @hover; color: @fg; }
            #stepName, #stepMark { color: @dim; }
            #stepName[state="next"] { color: @fg; font-weight: 600; }
            #stepMark[state="next"] { color: @accent; font-weight: 600; }
            #stepMark[state="done"] { color: @good; }
            #stepName[state="done"] { color: @faint; }
            #stepNote { color: @dim; }
            #findbar { border-top: 1px solid @rule; }
            #findbar QToolButton, #searchpage QToolButton { border: 0; border-radius: 6px; padding: 4px 8px; color: @dim; background: transparent; }
            #findbar QToolButton:hover, #searchpage QToolButton:hover { background: @hover; color: @fg; }
            #findbar QToolButton:checked, #searchpage QToolButton:checked { background: @soft; color: @fg; }
            QTextBrowser { background: @bg; border: 0; padding: 16px; }
            QToolTip { background: @raised; color: @fg; border: 1px solid @edge; padding: 6px 8px; }

            #promptScrim { background: transparent; }
            #prompt { background: @raised; border: 1px solid @edge; border-radius: 14px; }
            #promptTitle { color: @fg; font-size: 15px; font-weight: 600; }
            #promptBody { color: @dim; }
            #prompt QPushButton { padding: 6px 16px; border-radius: 7px; border: 0; font-weight: 500; min-width: 64px; }
            #prompt QPushButton#primary { background: @accent; color: @onAccent; }
            #prompt QPushButton#danger { background: @critical; color: #ffffff; }
            #prompt QPushButton#secondary { background: @hover; color: @fg; }
            #prompt QPushButton#secondary:hover { background: @press; }
            #prompt QPushButton#primary:hover { background: @accentHot; }
            #prompt QPushButton:focus { outline: 0; border: 1px solid @line; }

            #welcome, #welcomePage, #welcomeScroll { background: @bg; }
            #welcomeGreeting { color: @fg; font-size: 26px; font-weight: 600; }
            #welcomeWho { color: @dim; font-size: 13px; }
            #welcomeCard { background: @chrome; border: 1px solid @rule; border-radius: 14px; }
            #welcomeSection { color: @fg; font-size: 13px; font-weight: 600; }
            #welcomeDim { color: @dim; font-size: 12px; }

            #aiPanel { background: @chrome; }
            #aiPanel QToolButton { padding: 4px 8px; border-radius: 6px; color: @dim; background: transparent; }
            #aiPanel QToolButton:hover { background: @hover; color: @fg; }
            #aiPanel QToolButton#aiModel { color: @fg; font-weight: 500; text-align: left; }
            QTextBrowser#aiLog { background: @chrome; padding: 2px; color: @fg; }
            #aiInput { background: @field; border: 1px solid @rule; border-radius: 10px; padding: 6px; color: @fg; }
            #aiInput:focus { border: 1px solid @accent; }
            #aiPanel QPushButton { padding: 5px 16px; border-radius: 7px; border: 0; font-weight: 500; }
            #aiPanel QPushButton#aiSend { background: @accent; color: @onAccent; }
            #aiPanel QPushButton#aiSend:hover { background: @accentHot; }
            #aiPanel QPushButton#aiStop { background: @hover; color: @fg; }
            #aiPanel QCheckBox { color: @dim; }
        )";
        for (auto it = v.cbegin(); it != v.cend(); ++it)   // longest names first would matter only for prefixes
            css.replace(QRegularExpression("@" + it.key() + "\\b"), it.value());
        auto ui = QFont(uiFamily(t.font));
        ui.setPixelSize(13);
        setFont(ui);
        setStyleSheet(css);
        welcome->setFont(ui);
        welcome->setTheme(t);
        aiPanel->setTheme(t, zoom);
        if (settingsDialog) settingsDialog->setTheme(t);
        paintChrome();
        desktopStatus();
        updateViStatus();
        if (trail) positionTrail();
        for (auto side : {left, right}) for (int i = 0; i < side->count(); ++i)
            side->setTabIcon(i, projectIcon(static_cast<Buffer *>(side->widget(i))->path, false, QWidget::palette().color(QPalette::WindowText)));
        for (auto b : views()) {
            b->diagnosticOverrides = selectedLook() ? selectedLook()->diagnostics : QJsonObject{};
            b->themedBase = !look.isEmpty();
            b->applyTheme(t, fontSize(), syntaxTheme, editorFontFamily);
        }
        updateProblems();
        preview->setFont(QFont(font().family(), fontSize()));
    }
    void applyZoom(int delta) {
        zoom = delta == 0 ? 0 : qBound(-6, zoom + delta, 24);
        settings.setValue("zoom", zoom);
        for (auto b : views())
            b->applyTheme(theme, fontSize(), syntaxTheme, editorFontFamily);
        aiPanel->setReadingSize(zoom);
        if (settingsDialog) settingsDialog->refreshValues();
        message(QString("Font size %1px").arg(fontSize()));
    }

    // ---- window chrome ------------------------------------------------------------------------------------------
    void title(Buffer *b) {
        auto name = b->path.isEmpty() ? QString("Untitled") : QFileInfo(b->path).fileName();
        auto tab = name + (b->document()->isModified() ? "  ●" : "");
        for (auto v : {b->file(), b->file()->twin}) {
            auto side = sideOf(v);
            if (!side) continue;
            const int i = side->indexOf(v);
            if (side->tabToolTip(i) != b->path || side->tabIcon(i).isNull())
                side->setTabIcon(i, projectIcon(name, false, QWidget::palette().color(QPalette::WindowText)));
            side->setTabText(i, tab);
            side->setTabToolTip(i, b->path);
        }
        if (inFront(b))
            setWindowTitle(tab + (root.isEmpty() ? "" : " — " + QFileInfo(root).fileName()) + " — Weles");
    }
    void refresh() {
        auto b = current();
        if (runButton && (!b || center->currentWidget() == welcome)) runButton->hide();
        if (!b)
            return;
        title(b);
        showSymbol();
        showAuthor();
        showFolds();
        auto c = b->textCursor();
        auto pos = QString("Ln %1, Col %2").arg(c.blockNumber() + 1).arg(c.positionInBlock() + 1);
        if (c.hasSelection())
            pos += QString("  (%1 selected)").arg(c.selectionEnd() - c.selectionStart());
        const int many = b->cursors();
        posButton->setText(many > 1 ? QString("%1 cursors").arg(many) : pos);
        posButton->setToolTip(many > 1 ? "Esc keeps the first one" : "Go to line (" + keyOf("Go to Line…") + ")");
        indentButton->setText(b->useTabs ? QString("Tabs") : QString("Spaces: %1").arg(b->indentWidth));
        const auto from = b->project.files.isEmpty() ? QString() : "\nSet by " + QDir::toNativeSeparators(b->project.files.first());
        indentButton->setToolTip("Indentation — click to change" + (b->project.indents() ? from : QString()));
        eolButton->setToolTip("Line endings — click to toggle LF/CRLF" + (b->project.crlf ? from : QString()));
        eolButton->setText(QString(b->bom ? "UTF-8 BOM  " : "UTF-8  ") + (b->crlf ? "CRLF" : "LF"));
        langButton->setText(b->syntaxLabel());
        showStyle();
        if (runButton) {
            runButton->setVisible(center->currentWidget() != welcome && runnable(b));
            runButton->setToolTip("Run this file (" + keyOf("Run File") + ")");
        }
        auto lsp = lspOf(b);
        serverButton->setVisible(lsp);
        if (lsp)
            serverButton->setText(lsp->running() ? lsp->name : lsp->name + " …");
    }
    // ---- problems, in plain words ---------------------------------------------------------------------------------
    QString plainWords(const Buffer *b, const QJsonObject &d) const {
        if (Buffer::isNote(d)) return d["message"].toString() + "\n" + d["why"].toString();
        const auto message = d["message"].toString();
        const auto plain = weles::explain(b->lang, message, 0, 0, {}, false);
        return plain.known() ? plain.say + "\n" + message : message;
    }
    weles::Explained explained(QPointer<Buffer> b, const QJsonObject &d) {
        weles::Explained e;
        const auto pos = d["range"].toObject()["start"].toObject();
        const int line = pos["line"].toInt();
        e.go = [this, b, pos] {
            if (!b) return;
            bring(b);
            b->go(pos);
        };
        const auto head = QString("Line %1 · ").arg(line + 1);
        if (Buffer::isNote(d)) {
            const auto rule = d["weles"].toString();
            e.say = head + d["message"].toString();
            e.why = d["why"].toString();
            int same = 0;
            for (const auto &n : departures(b)) {
                if (n.rule != rule) continue;
                same += n.sure && !n.edits.isEmpty();
                if (n.line == line && e.button.isEmpty() && n.say == d["message"].toString()) e.button = n.button;
            }
            if (!e.button.isEmpty()) e.fix = [this, b, rule, line] { if (b) followRule(b, rule, line, false); };
            if (same > 1) {
                e.more = QString("All %1 like this").arg(same);
                e.fixAll = [this, b, rule] { if (b) followRule(b, rule, -1, true); };
            }
            return e;
        }
        const auto message = d["message"].toString();
        const auto plain = weles::explain(b->lang, message, line, pos["character"].toInt(), b->lines());
        if (!plain.known()) return e;
        e.say = head + plain.say;
        e.why = plain.why;
        e.original = message;
        e.button = plain.button;
        if (!plain.edits.isEmpty()) e.fix = change(b, plain.edits);
        return e;
    }
    // Puts edits into the text they were made for, shows them and lights them.
    std::function<void()> change(QPointer<Buffer> b, const QJsonArray &edits) {
        const int revision = b->document()->revision();
        return [this, b, edits, revision] {
            if (!b) return;
            if (b->document()->revision() != revision) return message("The text changed since · nothing done");
            bring(b);
            b->go(edits.first().toObject()["range"].toObject()["start"].toObject());
            b->applyEdits(edits);
            b->setFocus();
            message(QString("Changed · take it back with %1").arg(keyOf("Undo")));
#ifdef WELES_VTERM
            if (runView) runView->card->clear();
#endif
        };
    }
    void showProblem() {
        auto item = problems->currentItem();
        Buffer *b = nullptr;
        for (auto x : buffers())
            if (item && x->path == item->data(Qt::UserRole).toString()) b = x;
        problemCard->explain(b ? explained(b, item->data(Qt::UserRole + 2).toJsonObject()) : weles::Explained{});
    }
    void updateProblems() {
        const auto chosen = problems->currentItem() ? problems->currentItem()->data(Qt::UserRole + 2).toJsonObject() : QJsonObject();
        const QSignalBlocker quiet(problems);
        problems->clear();
        int errors = 0, warnings = 0, notes = 0;
        for (auto b : buffers()) {
            errors += b->errorCount(1);
            warnings += b->errorCount(2);
            int shown = 0;
            for (auto v : b->errors) {
                auto d = v.toObject();
                const bool note = Buffer::isNote(d);
                notes += note;
                if (note && ++shown > 200) continue;
                auto pos = d["range"].toObject()["start"].toObject();
                int severity = d["severity"].toInt(1);
                const auto words = plainWords(b, d);
                auto row = new QListWidgetItem(QString("%1  %2:%3:%4    %5")
                                                   .arg(note ? "✎" : severity == 1 ? "⊗" : severity == 2 ? "⚠" : "ℹ")
                                                   .arg(b->path.isEmpty() ? QString("Untitled") : QFileInfo(b->path).fileName())
                                                   .arg(pos["line"].toInt() + 1)
                                                   .arg(pos["character"].toInt() + 1)
                                                   .arg(note || !words.contains('\n') || words == d["message"].toString()
                                                            ? words.section('\n', 0, 0)
                                                            : words.section('\n', 0, 0) + "   ·   " + words.section('\n', 1, 1)),
                                               problems);
                row->setData(Qt::UserRole, b->path);
                row->setData(Qt::UserRole + 1, pos);
                row->setData(Qt::UserRole + 2, d);
                row->setToolTip(words);
                row->setForeground(b->diagnosticColor(severity));
                if (d == chosen) problems->setCurrentItem(row);
            }
        }
        diagButton->setText(QString("⊗ %1   ⚠ %2").arg(errors).arg(warnings));
        const int others = problems->count() ? int(problems->count()) - qMin(notes, int(problems->count())) : 0;
        panel->setTabText(0, QString("Problems") + (others ? QString(" (%1)").arg(others) : QString()) + (notes ? QString("  ·  Style (%1)").arg(notes) : QString()));
        showProblem();
        if (errors > lastErrors) hints->offer("problem", "Go to the next problem with");
        lastErrors = errors;
    }
    int lastErrors = 0;
    void showPanel(int page) {
        if (panel->isVisible() && panel->currentIndex() == page && page != 1) {
            panel->hide();
            return;
        }
        panel->setCurrentIndex(page);
        panel->show();
        if (column->sizes().value(1) < 60)
            column->setSizes({column->height() - 220, 220});
    }

    // ---- navigation ---------------------------------------------------------------------------------------------
    void pushSpot() {
        if (auto b = current(); b && !b->path.isEmpty()) {
            back << Spot{b->path, b->textCursor().position()};
            if (back.size() > 100)
                back.removeFirst();
            forward.clear();
        }
    }
    void travel(QList<Spot> &from, QList<Spot> &to) {
        while (!from.isEmpty()) {
            auto spot = from.takeLast();
            if (auto b = current(); b && !b->path.isEmpty())
                to << Spot{b->path, b->textCursor().position()};
            if (auto b = openFile(spot.path)) {
                auto c = b->textCursor();
                c.setPosition(qMin(spot.position, b->document()->characterCount() - 1));
                b->setTextCursor(c);
                b->centerCursor();
                return;
            }
        }
        message("Nowhere to go");
    }
    void nextProblem(int dir) {
        auto b = current();
        if (b->errors.isEmpty()) {
            message("No problems in this file");
            return;
        }
        QList<int> lines;
        for (auto v : b->errors)
            lines << b->positionOf(v.toObject()["range"].toObject()["start"].toObject());
        std::sort(lines.begin(), lines.end());
        const int here = b->textCursor().position();
        int target = dir > 0 ? lines.first() : lines.last();
        for (int i = 0; i < lines.size(); ++i) {
            int p = dir > 0 ? lines[i] : lines[lines.size() - 1 - i];
            if ((dir > 0 && p > here) || (dir < 0 && p < here)) {
                target = p;
                break;
            }
        }
        auto c = b->textCursor();
        c.setPosition(target);
        b->setTextCursor(c);
        b->centerCursor();
        const auto diag = b->diagnosticAt(c.blockNumber(), c.positionInBlock());
        if (!diag.isEmpty())
            QToolTip::showText(b->viewport()->mapToGlobal(b->cursorRect().bottomLeft()), diag, b->viewport());
    }

    // ---- find and replace in the file ---------------------------------------------------------------------------
    QRegularExpression findPattern() const {
        const auto text = findBox->text();
        if (text.isEmpty())
            return {};
        auto pattern = findRegexButton->isChecked() ? text : QRegularExpression::escape(text);
        if (findWord->isChecked())
            pattern = "\\b(?:" + pattern + ")\\b";
        return QRegularExpression(pattern, findCase->isChecked() ? QRegularExpression::NoPatternOption
                                                                 : QRegularExpression::CaseInsensitiveOption);
    }
    void updateFind() {
        auto b = current();
        if (!b)
            return;
        if (!findBar->isVisible()) {
            b->setFind({});
            return;
        }
        auto re = findPattern();
        if (!re.isValid()) {
            findCount->setText("invalid pattern");
            b->setFind({});
            return;
        }
        b->setFind(re);
        if (re.pattern().isEmpty()) {
            findCount->clear();
            return;
        }
        int n = 0;
        auto it = re.globalMatch(b->toPlainText());
        while (it.hasNext() && n < 99999)
            if (it.next().capturedLength() > 0)
                ++n;
            else
                break;
        findCount->setText(n ? QString("%1 match%2").arg(n).arg(n == 1 ? "" : "es") : QString("No results"));
    }
    bool findNext(bool backward, bool fromStart = false) {
        auto b = current();
        auto re = findPattern();
        if (re.pattern().isEmpty() || !re.isValid())
            return false;
        auto c = b->textCursor();
        if (fromStart)
            c.setPosition(c.selectionStart());
        auto flags = backward ? QTextDocument::FindBackward : QTextDocument::FindFlags();
        auto found = b->document()->find(re, c, flags);
        if (found.isNull()) {
            QTextCursor wrap(b->document());
            if (backward)
                wrap.movePosition(QTextCursor::End);
            found = b->document()->find(re, wrap, flags);
            if (!found.isNull())
                message("Search wrapped");
        }
        if (found.isNull())
            return false;
        b->setTextCursor(found);
        b->centerCursor();
        return true;
    }
    QString expand(const QRegularExpressionMatch &m) const {
        return weles::expanded(m, replaceBox->text(), findRegexButton->isChecked());
    }
    void replaceOne() {
        auto b = current();
        auto re = findPattern();
        auto c = b->textCursor();
        if (c.hasSelection() && re.isValid()) {
            auto anchored = QRegularExpression("\\A(?:" + re.pattern() + ")\\z", re.patternOptions());
            auto m = anchored.match(c.selectedText());
            if (m.hasMatch())
                b->flashing([&] { c.insertText(expand(re.match(c.selectedText()))); });
        }
        findNext(false);
        updateFind();
    }
    void replaceAll() {
        auto b = current();
        auto re = findPattern();
        if (re.pattern().isEmpty() || !re.isValid())
            return;
        QList<QRegularExpressionMatch> matches;
        auto it = re.globalMatch(b->toPlainText());
        while (it.hasNext()) {
            auto m = it.next();
            if (m.capturedLength() == 0)
                break;
            matches << m;
        }
        b->flashing([&] {
            QTextCursor c(b->document());
            c.beginEditBlock();
            for (int i = int(matches.size()) - 1; i >= 0; --i) {
                c.setPosition(int(matches[i].capturedStart()));
                c.setPosition(int(matches[i].capturedEnd()), QTextCursor::KeepAnchor);
                c.insertText(expand(matches[i]));
            }
            c.endEditBlock();
        });
        message(QString("Replaced %1 occurrence%2").arg(matches.size()).arg(matches.size() == 1 ? "" : "s"));
        changedLines(b);
        updateFind();
    }
    // after a change that was not typed: how much it was, and the way back
    void changedLines(Buffer *b) {
        const int n = int(b->lit().lines.size() + b->lit().cuts.size());
        if (n > 1 && b == practiceTab) steps->tick(weles::FirstSteps::Change);
        if (n) hints->offer("undo", n == 1 ? QString("1 line changed · take it back with") : QString("%1 lines changed · take it back with").arg(n));
    }
    void openFind(bool replace) {
        auto b = current();
        auto c = b->textCursor();
        if (c.hasSelection() && !c.selectedText().contains(QChar::ParagraphSeparator))
            findBox->setText(c.selectedText());
        findBar->show();
        replaceRow->setVisible(replace);
        findBox->setFocus();
        findBox->selectAll();
        updateFind();
    }
    void closeFind() {
        findBar->hide();
        updateFind();
        if (current())
            current()->setFocus();
    }

    // ---- search in the folder -----------------------------------------------------------------------------------
    void openSearch(bool replace = false) {
        if (auto b = current(); b && b->textCursor().hasSelection() &&
                                 !b->textCursor().selectedText().contains(QChar::ParagraphSeparator))
            searchBox->setText(b->textCursor().selectedText());
        const bool again = replace != replacing && results->topLevelItemCount();
        replacing = replace;
        folderReplace->setVisible(replace);
        placeRows->replacing = replace;
        replaceButton->setVisible(replace);
        if (!panel->isVisible() || panel->currentIndex() != 1) showPanel(1);
        searchBox->setFocus();
        searchBox->selectAll();
        if (again) runSearch();
        else countPlaces();
    }
    void runSearch() {
        const auto query = searchBox->text();
        if (query.isEmpty() || writing)
            return;
        if (root.isEmpty()) {
            searchStatus->setText("Open a folder first (File ▸ Open Folder…)");
            return;
        }
        auto pattern = searchRegex->isChecked() ? query : QRegularExpression::escape(query);
        if (searchWord->isChecked()) pattern = "\\b(?:" + pattern + ")\\b";
        QRegularExpression re(pattern, searchCase->isChecked() ? QRegularExpression::NoPatternOption
                                                               : QRegularExpression::CaseInsensitiveOption);
        if (!re.isValid()) {
            searchStatus->setText("Invalid pattern: " + re.errorString());
            return;
        }
        QList<QRegularExpression> globs;
        for (auto g : searchGlob->text().split(',', Qt::SkipEmptyParts))
            globs << QRegularExpression(QRegularExpression::wildcardToRegularExpression(
                g.trimmed(), QRegularExpression::UnanchoredWildcardConversion));
        const int generation = ++*searchGeneration;
        results->clear();
        results->setEnabled(true);
        places.clear();
        searching = true;
        searchStatus->setText("Searching…");
        replaceButton->setText("Replace");
        QHash<QString, QStringList> open;      // an open file is searched as it stands in its tab, saved or not
        for (auto b : buffers())
            if (!b->path.isEmpty()) open.insert(b->path, b->lines());
        const auto folder = root;
        const auto list = files;
        const bool each = replacing;
        auto stop = closing;
        auto gen = searchGeneration;
        background([=] {
            const auto paths = list.isEmpty() ? scanFolder(folder, *stop) : list;
            int total = 0, inFiles = 0;
            for (const auto &rel : paths) {
                if (*stop || *gen != generation)
                    return;
                if (!globs.isEmpty() &&
                    std::none_of(globs.begin(), globs.end(), [&](auto &g) { return g.match(rel).hasMatch(); }))
                    continue;
                const auto path = folder + "/" + rel;
                if (each && QFileInfo(path).isSymLink())
                    continue;                      // the file it leads to is found under its own name, or is not in this folder
                QStringList lines;
                if (const auto it = open.constFind(path); it != open.constEnd())
                    lines = *it;
                else {
                    QFile f(path);
                    if (f.size() > 4 * 1024 * 1024 || !f.open(QIODevice::ReadOnly))
                        continue;
                    const auto bytes = f.readAll();
                    if (bytes.left(8192).contains('\0') || (each && !bytes.isValidUtf8()))
                        continue;
                    lines = weles::linesOf(bytes);
                }
                const auto hits = weles::placesIn(lines, re, each, 5000 - total);
                if (hits.isEmpty())
                    continue;
                total += int(hits.size());
                ++inFiles;
                QMetaObject::invokeMethod(this, [this, generation, path, rel, hits] {
                    if (*searchGeneration == generation) addPlaces(path, rel, hits);
                }, Qt::QueuedConnection);
                if (total >= 5000)
                    break;
            }
            QMetaObject::invokeMethod(this, [this, generation, total, inFiles] {
                if (*searchGeneration != generation) return;
                searching = false;
                searchStatus->setText(total ? QString("%1 %6%2 in %3 file%4%5")
                                                  .arg(total).arg(total == 1 ? "" : "s").arg(inFiles)
                                                  .arg(inFiles == 1 ? "" : "s").arg(total >= 5000 ? " (stopped at 5000)" : "")
                                                  .arg(replacing ? "place" : "result") + (replacing ? " · nothing changes until you press Replace" : "")
                                            : QString("No results"));
                countPlaces();
            }, Qt::QueuedConnection);
        });
    }
    bool searching = false, ticking = false;
    void addPlaces(const QString &path, const QString &rel, const QList<weles::Place> &hits) {
        const QSignalBlocker quiet(results);
        auto file = new QTreeWidgetItem({rel + QString("   (%1)").arg(hits.size())});
        file->setData(0, Qt::UserRole + 5, rel);
        if (replacing) file->setFlags(file->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsAutoTristate);
        QList<QTreeWidgetItem *> rows;
        for (const auto &hit : hits) {
            auto row = new QTreeWidgetItem({QString("%1:  %2").arg(hit.line + 1).arg(hit.text.trimmed().left(240))});
            row->setData(0, Qt::UserRole, path);
            row->setData(0, Qt::UserRole + 1, hit.line);
            row->setData(0, Qt::UserRole + 2, hit.column);
            row->setData(0, Qt::UserRole + 3, hit.length);
            row->setData(0, weles::PlaceDelegate::At, int(places.size()));
            if (replacing) {
                row->setFlags(row->flags() | Qt::ItemIsUserCheckable);
                row->setCheckState(0, Qt::Checked);
            }
            places << hit;
            rows << row;
        }
        file->addChildren(rows);
        results->addTopLevelItem(file);
        file->setFirstColumnSpanned(true);
        file->setExpanded(true);
    }
    // the ticked places, file by file
    QList<QPair<QString, QList<int>>> tickedPlaces() const {
        QList<QPair<QString, QList<int>>> out;
        for (int i = 0; i < results->topLevelItemCount(); ++i) {
            const auto file = results->topLevelItem(i);
            QList<int> at;
            for (int k = 0; k < file->childCount(); ++k)
                if (file->child(k)->checkState(0) == Qt::Checked) at << file->child(k)->data(0, weles::PlaceDelegate::At).toInt();
            if (!at.isEmpty()) out.append({file->child(0)->data(0, Qt::UserRole).toString(), at});
        }
        return out;
    }
    static QString counted(int n, const char *what) { return QString("%1 %2%3").arg(n).arg(what).arg(n == 1 ? "" : "s"); }
    void countPlaces() {
        if (!replacing) return;
        const QSignalBlocker quiet(results);
        int n = 0;
        const auto ticked = tickedPlaces();
        for (const auto &f : ticked) n += int(f.second.size());
        for (int i = 0; i < results->topLevelItemCount(); ++i) {
            const auto file = results->topLevelItem(i);
            int on = 0;
            for (int k = 0; k < file->childCount(); ++k) on += file->child(k)->checkState(0) == Qt::Checked;
            file->setText(0, QString("%1   %2 of %3").arg(file->data(0, Qt::UserRole + 5).toString()).arg(on).arg(file->childCount()));
        }
        replaceButton->setText(n ? QString("Replace %1 in %2").arg(n).arg(counted(int(ticked.size()), "file")) : QString("Replace"));
    }
    QString placedText(const weles::Place &p) const { return weles::expanded(p.match, folderReplace->text(), searchRegex->isChecked()); }

    // What the last replace did, kept until the next one or until it is taken back. A closed file is written at once; an
    // open one changes in its tab and waits to be saved.
    struct Replaced {
        QList<weles::Written> disk;
        QList<QPair<QPointer<Buffer>, int>> tabs;   // and the revision the change left
    } lastReplace;
    static QString leftAlone(const QStringList &names) {
        return names.isEmpty() ? QString() : " · left alone: " + names.mid(0, 4).join(", ") + (names.size() > 4 ? QString(" and %1 more").arg(names.size() - 4) : QString());
    }
    void replaceInFolder() {
        if (writing || searching) return;
        const auto ticked = tickedPlaces();
        if (ticked.isEmpty()) return searchStatus->setText(results->topLevelItemCount() ? "Tick at least one place" : "Search first: type what to find and press Enter");
        lastReplace = {};
        int done = 0, inFiles = 0;
        QStringList left;
        QList<QPair<QString, QList<QPair<weles::Place, QString>>>> jobs;
        for (const auto &[path, at] : ticked) {
            QList<QPair<weles::Place, QString>> changes;
            for (int i : at) changes.append({places[i], placedText(places[i])});
            Buffer *b = nullptr;
            for (auto x : buffers())
                if (x->path == path) b = x;
            if (!b) {
                jobs.append({path, changes});
                continue;
            }
            const bool same = std::all_of(changes.begin(), changes.end(), [b](const auto &c) {
                return c.first.line < b->blockCount() && b->document()->findBlockByNumber(c.first.line).text() == c.first.text;
            });
            if (!same) {
                left << QFileInfo(path).fileName() + " (changed since the search)";
                continue;
            }
            b->flashing([&] {
                QTextCursor c(b->document());
                c.beginEditBlock();
                for (int i = int(changes.size()) - 1; i >= 0; --i) {   // from the end: the places before stay where they are
                    const auto &place = changes[i].first;
                    c.setPosition(b->document()->findBlockByNumber(place.line).position() + place.column);
                    c.setPosition(c.position() + place.length, QTextCursor::KeepAnchor);
                    c.insertText(changes[i].second);
                }
                c.endEditBlock();
            });
            lastReplace.tabs.append({b, b->document()->revision()});
            done += int(changes.size());
            ++inFiles;
        }
        const int inTabs = inFiles;
        writing = true;
        results->setEnabled(false);
        replaceButton->hide();
        takeBackButton->hide();
        searchStatus->setText("Replacing…");
        background([this, jobs, done, inFiles, left, inTabs]() mutable {
            QList<weles::Written> disk;
            for (const auto &[path, changes] : jobs) {
                const auto w = weles::replaceOnDisk(path, changes);
                if (!w.problem.isEmpty()) {
                    left << QFileInfo(path).fileName() + " (" + w.problem + ")";
                    continue;
                }
                disk << w;
                done += int(changes.size());
                ++inFiles;
            }
            QMetaObject::invokeMethod(this, [this, disk, done, inFiles, left, inTabs] {
                writing = false;
                lastReplace.disk = disk;
                takeBackButton->setVisible(inFiles);
                searchStatus->setText((done ? counted(done, "place") + " changed in " + counted(inFiles, "file") : QString("Nothing changed")) +
                                      (inTabs ? QString(" · %1 open, not saved yet").arg(inTabs) : QString()) + leftAlone(left));
                if (commits->isVisible()) refreshChanges();
            }, Qt::QueuedConnection);
        });
    }
    void takeReplaceBack() {
        if (writing) return;
        writing = true;
        takeBackButton->hide();
        QStringList left;
        int inFiles = 0;
        for (const auto &[b, revision] : lastReplace.tabs) {
            if (!b) left << "a tab closed since";
            else if (b->document()->revision() != revision) left << QFileInfo(b->path).fileName() + " (changed since)";
            else { b->undo(); ++inFiles; }
        }
        auto disk = lastReplace.disk;
        for (int i = int(disk.size()) - 1; i >= 0; --i)      // opened since, and written in
            for (auto b : buffers())
                if (b->path == disk[i].path && b->document()->isModified()) {
                    left << QFileInfo(disk[i].path).fileName() + " (changed since)";
                    disk.removeAt(i);
                    break;
                }
        lastReplace = {};
        searchStatus->setText("Taking it back…");
        background([this, disk, left, inFiles]() mutable {
            for (const auto &w : disk) {
                const auto problem = weles::takeBack(w);
                if (problem.isEmpty()) ++inFiles;
                else left << QFileInfo(w.path).fileName() + " (" + problem + ")";
            }
            QMetaObject::invokeMethod(this, [this, left, inFiles] {
                writing = false;
                results->setEnabled(true);
                replaceButton->setVisible(replacing);
                searchStatus->setText((left.isEmpty() ? QString("Everything is as it was") : counted(inFiles, "file") + " as before") + leftAlone(left));
                if (commits->isVisible()) refreshChanges();
            }, Qt::QueuedConnection);
        });
    }

    // ---- git ----------------------------------------------------------------------------------------------------
    QWidget *filesPage = new QWidget;
    QLineEdit *taskInput = new QLineEdit;
    QListWidget *tasks = new QListWidget;
    QLabel *taskStatus = new QLabel, *fileTaskStatus = new QLabel;
    QProgressBar *taskProgress = new QProgressBar;
    QString taskKey() const {
        return "tasks/" + QCryptographicHash::hash(root.toUtf8(), QCryptographicHash::Sha256).toHex();
    }
    void saveTasks() {
        QJsonArray rows;
        int done = 0;
        for (int i=0; i<tasks->count(); ++i) {
            auto item = tasks->item(i);
            bool checked = item->checkState() == Qt::Checked;
            done += checked;
            rows.append(QJsonArray{item->text(),checked});
            QSignalBlocker block(tasks);
            auto font = item->font();
            font.setStrikeOut(checked);
            item->setFont(font);
        }
        taskStatus->setText(QString("My tasks    %1 / %2").arg(done).arg(tasks->count()));
        taskProgress->setRange(0,qMax(1,tasks->count()));
        taskProgress->setValue(done);
        taskProgress->setVisible(tasks->count()>0);
        settings.setValue(taskKey(), QJsonDocument(rows).toJson(QJsonDocument::Compact));
    }
    void appendTask(const QString &text, bool checked) {
        QSignalBlocker block(tasks);
        auto item = new QListWidgetItem(text,tasks);
        item->setFlags(item->flags() | Qt::ItemIsEditable | Qt::ItemIsUserCheckable);
        item->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
    }
    void loadTasks() {
        tasks->clear();
        taskInput->setText(settings.value(taskKey()+"/draft").toString());
        auto rows = QJsonDocument::fromJson(settings.value(taskKey()).toByteArray()).array();
        for (auto value : rows) {
            auto row = value.toArray();
            if (row.size()==2) appendTask(row[0].toString(),row[1].toBool());
        }
        saveTasks();
    }
    QTabWidget *projectPages = new QTabWidget;
    QListWidget *todos = new QListWidget, *commits = new QListWidget;
    QTimer todoTimer;
    int historyRequest = 0;

    void refreshTodos() {
        todos->clear();
        auto b = current();
        if (!b || !fileTaskStatus->isVisible())
            return;
        static const QRegularExpression tag(R"(\b(TODO|FIXME|HACK)\b[:\s-]*(.*))");
        for (auto block = b->document()->begin(); block.isValid(); block = block.next()) {
            auto match = tag.match(block.text());
            if (!match.hasMatch())
                continue;
            auto item = new QListWidgetItem(QString("%1   %2").arg(block.blockNumber() + 1).arg(match.captured().left(160)), todos);
            item->setData(Qt::UserRole, block.blockNumber());
            item->setToolTip(match.captured());
        }
        fileTaskStatus->setText(todos->count() ? QString("In this file    %1").arg(todos->count()) : "No TODOs in this file");
        todos->setVisible(todos->count() > 0);
        projectPages->setTabToolTip(1, QString("%1 annotations in this file").arg(todos->count()));
    }
    QListWidget *changes = new QListWidget;
    QLabel *changeSummary = new QLabel;
    int statusRequest = 0;
    // Git calls that change something go one after the other; a call never waits for the window.
    struct GitCall {
        QString repo;
        QStringList args;
        QByteArray input;
        std::function<void(int, QByteArray, QString)> done;
    };
    QList<GitCall> gitCalls;
    bool gitBusy = false;
    void git(const QString &repo, const QStringList &args, const QByteArray &input, std::function<void(int, QByteArray, QString)> done) {
        gitCalls.append({repo, args, input, std::move(done)});
        nextGit();
    }
    void nextGit() {
        if (gitBusy || gitCalls.isEmpty()) return;
        gitBusy = true;
        const auto call = gitCalls.takeFirst();
        auto p = new QProcess(this);
        p->setProperty("writes", true);              // ~Weles lets it end
        p->setWorkingDirectory(call.repo);
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("GIT_TERMINAL_PROMPT", "0");
        env.insert("GIT_EDITOR", "true");
        p->setProcessEnvironment(env);
        const auto end = [this, p, call](int code) {
            const auto out = p->readAllStandardOutput();
            const auto said = QString::fromUtf8(p->readAllStandardError()).trimmed();
            p->deleteLater();
            gitBusy = false;
            if (call.done) call.done(code, out, said);
            nextGit();
        };
        connect(p, &QProcess::errorOccurred, this, [end](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) end(-1); });
        connect(p, &QProcess::finished, this, [end](int code, QProcess::ExitStatus how) { end(how == QProcess::NormalExit ? code : -1); });
        p->start("git", QStringList{"--no-pager", "--literal-pathspecs", "-c", "core.quotePath=false"} + call.args);
        p->write(call.input);
        p->closeWriteChannel();
    }
    static QString repoOf(const QString &file) {
        const auto repo = gitRoot(file);
        return repo.isEmpty() ? repo : QFileInfo(repo).canonicalFilePath();
    }

    QCheckBox *allChanges = new QCheckBox;
    QPlainTextEdit *commitMessage = new QPlainTextEdit;
    QPushButton *commitButton = new QPushButton("Commit");
    QLabel *commitError = new QLabel, *commitLength = new QLabel, *commitWhere = new QLabel;
    QWidget *commitBox = new QWidget;
    weles::DetailDelegate *changeRows = new weles::DetailDelegate(changes);
    QString changesRepo, changesBranch;
    bool committing = false;

    void noChanges(const QString &why) {
        const QSignalBlocker quiet(changes);
        changes->clear();
        changes->hide();
        commitBox->hide();
        allChanges->hide();
        changeSummary->setText(why);
        changeSummary->show();
    }
    void refreshChanges() {
        const int request = ++statusRequest;
        const auto repo = root.isEmpty() ? QString() : gitRoot(QDir(root).filePath(".git"));
        if (repo.isEmpty()) return noChanges("No Git project");
        if (!commits->isVisible()) return;
        if (repo != changesRepo) noChanges("Checking changes…");
        changesRepo = repo;
        auto p = new QProcess(this);
        p->setWorkingDirectory(repo);
        connect(p, &QProcess::errorOccurred, this, [this,p,request](QProcess::ProcessError error) {
            if (error != QProcess::FailedToStart) return;
            if (request == statusRequest) noChanges("Cannot start Git");
            p->deleteLater();
        });
        connect(p, &QProcess::finished, this, [this,p,request,repo](int code) {
            p->deleteLater();
            if (request != statusRequest) return;
            if (code) {
                noChanges("Git status unavailable");
                message(QString::fromUtf8(p->readAllStandardError()).trimmed().left(160));
                return;
            }
            showChanges(repo, weles::statusFrom(p->readAllStandardOutput()));
            countInFiles(repo, request);
        });
        p->start("git", {"--no-optional-locks", "status", "--porcelain=v1", "-b", "-z", "--no-renames", "-uall"});
    }
    void showChanges(const QString &repo, const weles::Status &status) {
        changesBranch = status.branch;
        commitWhere->setText((status.branch.isEmpty() ? QString("not on a branch") : "on " + status.branch) + " · stays on this computer");
        if (status.files.isEmpty()) {
            noChanges("Nothing changed since the last commit");
            return;
        }
        const QSignalBlocker quiet(changes);
        const auto was = changes->currentItem() ? changes->currentItem()->data(Qt::UserRole).toString() : QString();
        const int scroll = changes->verticalScrollBar()->value();
        changes->clear();
        for (const auto &c : status.files.mid(0, 1000)) {
            auto item = new QListWidgetItem(c.path, changes);
            item->setData(Qt::UserRole, c.path);
            item->setData(Qt::UserRole+1, c.fresh || c.conflict ? "open" : "diff");
            item->setData(Qt::UserRole+2, repo);
            item->setData(weles::DetailDelegate::Detail, c.detail);
            item->setData(Qt::UserRole+4, int(c.in));
            if (c.conflict) {
                item->setFlags(item->flags() & ~Qt::ItemIsUserCheckable);
                item->setToolTip(c.path + "\nTwo versions meet here · open it, choose, save, then git add it");
            } else {
                item->setCheckState(c.in == weles::Changed::All ? Qt::Checked : c.in == weles::Changed::Part ? Qt::PartiallyChecked : Qt::Unchecked);
                item->setToolTip(c.path + (c.in == weles::Changed::Part ? "\nPart of it is in this commit" : ""));
            }
            if (c.path == was) changes->setCurrentItem(item);
        }
        changes->show();
        changes->verticalScrollBar()->setValue(scroll);
        commitBox->show();
        changeSummary->setVisible(status.files.size() > 1000);
        changeSummary->setText("The first 1000 are shown");
        allChanges->setText(counted(int(status.files.size()), "file") + " changed");
        allChanges->show();
        countTicks();
    }
    // "1 of 3": how many of a file's places are in. Two reads of git, and none when there is a great deal of them.
    void countInFiles(const QString &repo, int request) {
        if (!changes->count() || changes->count() > 300) return;
        const auto read = [this, repo](const QStringList &more, std::function<void(QHash<QString, int>)> then) {
            auto p = new QProcess(this);
            p->setWorkingDirectory(repo);
            connect(p, &QProcess::errorOccurred, p, &QObject::deleteLater);
            connect(p, &QProcess::finished, this, [p, then](int code) {
                p->deleteLater();
                if (!code) then(weles::placesIn(p->readAllStandardOutput()));
            });
            p->start("git", QStringList{"--no-optional-locks", "-c", "core.quotePath=false", "diff", "--no-color", "--no-ext-diff", "--no-textconv",
                                        "--no-renames", "--src-prefix=a/", "--dst-prefix=b/", "-U0"} + more);
        };
        read({"--cached"}, [this, read, request](const QHash<QString, int> &in) {
            read({}, [this, request, in](const QHash<QString, int> &out) {
                if (request != statusRequest) return;
                const QSignalBlocker quiet(changes);
                for (int i = 0; i < changes->count(); ++i) {
                    auto item = changes->item(i);
                    const auto path = item->data(Qt::UserRole).toString();
                    const int a = in.value(path), all = a + out.value(path);
                    if (all && item->data(weles::DetailDelegate::Detail).toString().isEmpty())
                        item->setData(weles::DetailDelegate::Detail, QString("%1 of %2").arg(a).arg(all));
                }
                changes->viewport()->update();
            });
        });
    }
    void countTicks() {
        int in = 0, can = 0, whole = 0;
        for (int i = 0; i < changes->count(); ++i) {
            const auto item = changes->item(i);
            if (!(item->flags() & Qt::ItemIsUserCheckable)) continue;
            ++can;
            in += item->checkState() != Qt::Unchecked;
            whole += item->checkState() == Qt::Checked;
        }
        const QSignalBlocker quiet(allChanges);
        allChanges->setTristate(in && whole < can);
        allChanges->setCheckState(!in ? Qt::Unchecked : whole == can ? Qt::Checked : Qt::PartiallyChecked);
        if (!committing) commitButton->setText(in ? "Commit " + counted(in, "file") : QString("Commit"));
    }
    // ticked files go into git's index, the rest stay out of it: the same thing git add and git reset do
    void tickFiles(const QStringList &paths, bool on) {
        if (paths.isEmpty() || changesRepo.isEmpty()) return;
        commitError->clear();
        ++statusRequest;                         // an answer on its way does not know about this tick
        QByteArray names;
        for (const auto &p : paths) names += QFile::encodeName(p) + '\0';
        git(changesRepo, on ? QStringList{"add", "-A", "--pathspec-from-file=-", "--pathspec-file-nul"}
                            : QStringList{"reset", "-q", "--pathspec-from-file=-", "--pathspec-file-nul"},
            names, [this](int code, const QByteArray &, const QString &said) {
                if (code) commitError->setText(weles::whyNot(said));
                if (gitCalls.isEmpty()) refreshChanges();
            });
    }
    void measureMessage() {
        commitError->clear();
        const int n = int(commitMessage->toPlainText().section('\n', 0, 0).size());
        commitLength->setText(n > 50 ? QString("%1 · shorter reads better").arg(n) : QString());
        commitLength->setVisible(n > 50);
    }
    void commitTicked() {
        if (committing) return;
        const auto text = commitMessage->toPlainText().trimmed();
        if (text.isEmpty()) {
            commitError->setText("Say what changed");
            commitMessage->setFocus();
            return;
        }
        const auto repo = changesRepo;
        QStringList whole;
        QList<QPointer<Buffer>> unsaved;
        int in = 0;
        for (int i = 0; i < changes->count(); ++i) {
            const auto item = changes->item(i);
            if (!(item->flags() & Qt::ItemIsUserCheckable) || item->checkState() == Qt::Unchecked) continue;
            ++in;
            const auto path = QDir(repo).absoluteFilePath(item->data(Qt::UserRole).toString());
            for (auto b : buffers())
                if (b->document()->isModified() && !b->path.isEmpty() && QFileInfo(b->path).canonicalFilePath() == QFileInfo(path).canonicalFilePath()) {
                    unsaved << b;
                    if (item->checkState() == Qt::Checked) whole << item->data(Qt::UserRole).toString();
                }
        }
        if (!in) return commitError->setText("Tick a file first");
        if (!unsaved.isEmpty()) {
            const auto name = QFileInfo(unsaved.first()->path).fileName();
            const int answer = prompt->choose(unsaved.size() == 1 ? name + " is not saved" : counted(int(unsaved.size()), "file") + " are not saved",
                                              "A commit takes what is on disk. Save first, or leave the newest changes out of this one.",
                                              {"Save and commit", "Leave them out", "Cancel"});
            if (answer != 0 && answer != 1) return;
            if (answer == 0) {
                for (const auto &b : unsaved)
                    if (b && !save(b)) return;
                QByteArray names;
                for (const auto &p : whole) names += QFile::encodeName(p) + '\0';
                if (!whole.isEmpty()) git(repo, {"add", "-A", "--pathspec-from-file=-", "--pathspec-file-nul"}, names, {});
            }
        }
        committing = true;
        commitButton->setText("Committing…");
        commitError->clear();
        git(repo, {"commit", "-q", "-F", "-"}, text.toUtf8() + '\n', [this, repo, in](int code, const QByteArray &out, const QString &said) {
            committing = false;
            if (code) {
                const auto all = said.isEmpty() ? QString::fromUtf8(out).trimmed() : said;
                commitError->setText(weles::whyNot(all));
                commitError->setToolTip(all.left(4000));
                countTicks();
                return;
            }
            commitError->setToolTip({});
            commitMessage->clear();
            message("Committed " + counted(in, "file") + (changesBranch.isEmpty() ? QString() : " on " + changesBranch) + " · nothing was sent anywhere");
            refreshHistory();
            refreshBranch();
            for (auto b : buffers())
                if (repoOf(b->path) == QFileInfo(repo).canonicalFilePath()) refreshGit(b);
        });
    }
    void openCommit() {
        if (!projectPages->isVisible() || projectPages->currentIndex() != 2) showProject(1);
        commitMessage->setFocus();
    }

    // ---- one changed place, from its mark in the gutter ----
    // The file as git's index holds it; `then` gets its mode and text, or nothing when it is not there.
    void readIndex(Buffer *b, std::function<void(QString, std::optional<QStringList>)> then) {
        const auto repo = repoOf(b->path);
        if (repo.isEmpty()) return then({}, {});
        const auto rel = QDir(repo).relativeFilePath(b->path);
        git(repo, {"ls-files", "-s", "-z", "--", rel}, {}, [this, repo, rel, then](int code, const QByteArray &out, const QString &) {
            const auto mode = QString::fromLatin1(out.left(6));
            if (code || out.count('\0') != 1 || !mode.startsWith("100")) return then({}, {});
            git(repo, {"cat-file", "--filters", ":" + rel}, {}, [then, mode](int code, const QByteArray &out, const QString &) {
                if (code || !out.isValidUtf8()) return then({}, {});
                then(mode, decode(out).split('\n'));
            });
        });
    }
    void showChange(Buffer *b, int change) {
        if (change < 0 || change >= b->gitChanges.size()) return message("Nothing changed on this line since the last commit");
        auto card = b->openCard(change);
        const auto hunk = b->gitChanges[change];
        QPointer<Buffer> guard(b);
        const int revision = b->document()->revision();
        card->putBack = [this, guard, hunk, revision] {
            if (!guard || guard->document()->revision() != revision) return;
            const int now = guard->changeAt(hunk.to);
            if (now < 0) return;
            stageChange(guard, hunk, false, true);      // a line put back must not stay in the commit
            guard->putBack(now);
            guard->hunkCard->leave();
            changedLines(guard);
        };
        card->take = [this, guard, hunk](bool on) { if (guard) stageChange(guard, hunk, on, false); };
        readIndex(b, [guard, hunk, revision](const QString &, const std::optional<QStringList> &text) {
            if (!guard || !text || guard->document()->revision() != revision || !guard->hunkCard || guard->hunkCard->isHidden()) return;
            const auto taken = weles::hunksIn(guard->headLines, guard->lines(), guard->gitChanges, *text);
            for (int i = 0; taken && i < guard->gitChanges.size(); ++i)
                if (guard->gitChanges[i].from == hunk.from && guard->gitChanges[i].to == hunk.to) guard->hunkCard->setIn(true, (*taken)[i]);
        });
    }
    // Puts one change into the next commit or takes it out: the index gets the last commit's text with the ticked changes.
    // `quietly`: only when it is in there, and without a word when it is not.
    void stageChange(Buffer *b, const weles::Hunk &hunk, bool on, bool quietly) {
        if (!quietly && b->document()->isModified() && !save(b)) return;
        const auto head = b->headLines, now = b->lines();
        const auto list = b->gitChanges;
        int at = -1;
        for (int i = 0; i < list.size(); ++i)
            if (list[i].from == hunk.from && list[i].count == hunk.count) at = i;
        if (at < 0) return;
        const auto repo = repoOf(b->path), rel = QDir(repo).relativeFilePath(b->path);
        QPointer<Buffer> guard(b);
        readIndex(b, [this, guard, head, now, list, at, on, quietly, repo, rel](const QString &mode, const std::optional<QStringList> &text) {
            auto taken = text ? weles::hunksIn(head, now, list, *text) : std::nullopt;
            if (!guard || !taken) {
                if (!quietly) message("This file is staged in a way Weles cannot split · use git add -p");
                return;
            }
            if ((*taken)[at] == on) return;
            (*taken)[at] = on;
            const auto bytes = guard->encoded(weles::withHunks(head, now, list, *taken).join('\n'));
            git(repo, {"hash-object", "-w", "--path=" + rel, "--stdin"}, bytes, [this, repo, rel, mode](int code, const QByteArray &out, const QString &said) {
                if (code) return message(weles::whyNot(said));
                git(repo, {"update-index", "--cacheinfo", mode + "," + QString::fromLatin1(out.trimmed()) + "," + rel}, {},
                    [this](int code, const QByteArray &, const QString &said) {
                        if (code) message(weles::whyNot(said));
                        refreshChanges();
                    });
            });
        });
    }
    bool openGitLocation(const QString &repo, const QString &path, int line) {
        const QFileInfo f(QDir(repo), path);
        if (repo.isEmpty() || !f.isFile() || !f.canonicalFilePath().startsWith(QDir(repo).canonicalPath() + "/")) {
            message("File unavailable in this working tree");
            return false;
        }
        pushSpot();
        if (auto b = openFile(f.absoluteFilePath())) {
            b->goToLine(qBound(0, line-1, b->blockCount()-1));
            b->setFocus();
            return true;
        }
        return false;
    }
    void refreshHistory() {
        refreshChanges();
        const int request = ++historyRequest;
        commits->clear();
        if (!commits->isVisible())
            return;
        if (root.isEmpty()) {
            message("Open a Git project to see its history");
            return;
        }
        auto p = new QProcess(this);
        p->setWorkingDirectory(root);
        connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) {
            if (e == QProcess::FailedToStart) {
                message("Cannot start Git");
                p->deleteLater();
            }
        });
        connect(p, &QProcess::finished, this, [this, p, request](int code) {
            p->deleteLater();
            if (request != historyRequest)
                return;
            if (code) {
                message(QString::fromUtf8(p->readAllStandardError()).trimmed().left(160));
                return;
            }
            for (const auto &line : QString::fromUtf8(p->readAllStandardOutput()).split('\n', Qt::SkipEmptyParts)) {
                const auto fields = line.split('\t');
                if (fields.size() < 4)
                    continue;
                auto item = new QListWidgetItem(fields[0].left(8) + "  " + fields.mid(3).join(" "), commits);
                item->setData(Qt::UserRole, fields[0]);
                item->setToolTip(fields[1] + " · " + fields[2] + "\n" + fields.mid(3).join(" "));
            }
        });
        p->start("git", {"--no-pager", "log", "--no-show-signature", "-100", "--format=%H%x09%as%x09%an%x09%s"});
    }
    static QStringList diffOptions() { return {"--no-ext-diff", "--no-textconv", "--no-color", "--src-prefix=a/", "--dst-prefix=b/"}; }
    void showDiff(const QString &repo, const QString &title, const QStringList &args) {
        auto view = new QDialog(this);
        view->setAttribute(Qt::WA_DeleteOnClose);
        view->setWindowTitle(title);
        view->resize(860, 560);
        auto diff = new GitDiffView(view);
        diff->setObjectName("gitDiff");
        diff->jump = [this,repo,view](QString path, int line) {
            if (openGitLocation(repo, path, line)) view->close();
        };
        diff->setReadOnly(true);
        diff->setLineWrapMode(QPlainTextEdit::NoWrap);
        diff->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        auto layout = new QVBoxLayout(view);
        layout->addWidget(diff);
        layout->addWidget(new QLabel("Enter or double-click a line to open it in the working tree", view));
        auto p = new QProcess(this);
        p->setWorkingDirectory(repo);
        connect(view, &QObject::destroyed, p, &QProcess::kill);
        connect(p, &QProcess::finished, p, &QObject::deleteLater);
        connect(p, &QProcess::errorOccurred, p, &QObject::deleteLater);
        connect(p, &QProcess::readyReadStandardOutput, diff, [p, diff] {
            if (p->bytesAvailable() + diff->document()->characterCount() > 2000000) {
                p->kill();
                diff->appendPlainText("\n[Large diff truncated]");
                return;
            }
            auto c = diff->textCursor();
            c.movePosition(QTextCursor::End);
            c.insertText(QString::fromUtf8(p->readAllStandardOutput()));
        });
        connect(p, &QProcess::finished, diff, [p, diff](int code) {
            if (code)
                diff->appendPlainText(QString::fromUtf8(p->readAllStandardError()).trimmed());
            diff->moveCursor(QTextCursor::Start);
        });
        view->show();
        p->start("git", QStringList{"--no-pager", "--literal-pathspecs", "-c", "core.quotePath=false"} + args);
    }
    // ---- assistant ----------------------------------------------------------------------------------------------
    // the open file, or only its selection, as the question's attachment; the model sees it with its path
    QString aiContext(bool selectionOnly = false) {
        auto b = current();
        if (!b || center->currentWidget() == welcome) return {};
        const auto name = b->path.isEmpty() ? QString("untitled") : QDir(root.isEmpty() ? QDir::homePath() : root).relativeFilePath(b->path);
        auto sel = b->textCursor().selectedText().replace(QChar::ParagraphSeparator, '\n');
        if (!sel.isEmpty()) {
            const int line = b->document()->findBlock(b->textCursor().selectionStart()).blockNumber() + 1;
            return QString("<file path=\"%1\" lines=\"from %2\">\n%3\n</file>").arg(name).arg(line).arg(sel);
        }
        if (selectionOnly) return {};
        auto all = b->toPlainText();
        if (all.size() > 400000) all = all.left(400000) + "\n… (the rest of the file is left out)";
        const int line = b->textCursor().blockNumber() + 1;
        return QString("<file path=\"%1\" cursor-line=\"%2\">\n%3\n</file>").arg(name).arg(line).arg(all);
    }
    void buildAi() {
        auto &ai = *aiPanel->ai;
        ai.model = {settings.value("ai/provider", "anthropic").toString(), settings.value("ai/model", "claude-opus-5-5").toString()};
        ai.ollama = settings.value("ai/ollama", "http://127.0.0.1:11434").toString();
        ai.effort = settings.value("ai/effort", "medium").toString();
        aiPanel->setModelLabel();
        aiPanel->context = [this] { return aiContext(); };
        aiPanel->pickModel = [this] { pickAiModel(); };
        aiPanel->status = [this](const QString &s) { message(s); };
    }
    void showAi() {
        projectPages->setCurrentWidget(aiPanel);
        setSidebar(true);
        aiPanel->focusInput();
    }
    void askAboutSelection() {
        const auto sel = aiContext(true);
        if (sel.isEmpty()) return message("Select some code first");
        showAi();
        aiPanel->setQuestion("Explain this code.");
        aiPanel->submit(sel);
    }
    void setAiModel(const Ai::Model &m) {
        if (aiPanel->ai->busy()) return message("Stop the current response first");
        if (aiPanel->ai->model.provider != m.provider && aiPanel->ai->turns()) {
            // the next request would send all of it, files included, to someone who has not seen it
            const int answer = prompt->choose("Take this conversation along?", "Your next question would send all of it, "
                                              "with the files you included, to " + m.label() + ".",
                                              {"Take It Along", "New Chat", "Cancel"});
            if (answer < 0 || answer == 2) return;
            if (answer == 1) aiPanel->clear();
        }
        stopEdit();
        aiPanel->ai->model = m;
        settings.setValue("ai/provider", m.provider);
        settings.setValue("ai/model", m.name);
        aiPanel->setModelLabel();
        message("Assistant: " + m.label());
    }
    void pickAiModel() {
        auto &ai = *aiPanel->ai;
        auto show = [this](QStringList local, QString why) {
            const auto now = aiPanel->ai->model;
            QList<Palette::Item> list;
            list.append({"Codex CLI", "codex login · read-only", [this]{ setAiModel({"codex","default"}); }, {}});
            for (const QString &profile : {QString("openai"),QString("google-free"),QString("google-paid")}) {
                const auto fallback = profile=="openai" ? "gpt-5.2-codex" : "gemini-3.6-flash";
                Ai::Model m{profile,settings.value("ai/model/"+profile,fallback).toString()};
                const auto detail = profile=="openai" ? "Responses API" : "billing follows project key";
                list.append({m.label(), (now.provider==profile ? "current · " : QString())+detail,
                             [this,m]{ setAiModel(m); }, {}});
            }
            const QStringList notes{"most capable", "fast, balanced", "fastest, cheapest"};
            for (int i = 0; i < Ai::claudeModels().size(); ++i) {
                const auto name = Ai::claudeModels()[i];
                const bool cur = now.provider == "anthropic" && now.name == name;
                list.append({"Claude · " + name, (cur ? "current · " : QString()) + notes.value(i) + " · API",
                             [this, name] { setAiModel({"anthropic", name}); }, {}});
            }
            for (const auto &name : local) {
                const bool cur = now.provider == "ollama" && now.name == name;
                list.append({"Local · " + name, (cur ? "current · " : QString()) + "Ollama · stays on this computer",
                             [this, name] { setAiModel({"ollama", name}); }, {}});
            }
            if (!why.isEmpty()) list.append({"Local models", why, [] {}, {}});
            list.append({"Other Ollama model…", "a model name by hand", [this] {
                QTimer::singleShot(0, this, [this] {
                    auto name = prompt->text("Ollama model", "The name as `ollama list` shows it.", {}, "qwen2.5-coder:7b", "Use");
                    if (!name.trimmed().isEmpty()) setAiModel({"ollama", name.trimmed()});
                });
            }, {}});
            palette->open("", list, "Model");
        };
        message("Asking Ollama for its models…");
        ai.localModels([show](QStringList names, QString why) { show(names, why); });
    }
    void pickAiEffort() {
        QList<Palette::Item> list;
        const QStringList levels{"low", "medium", "high", "xhigh", "max"};
        const QStringList notes{"quick answers", "the default", "harder problems", "deep work", "no limit on thinking"};
        for (int i = 0; i < levels.size(); ++i)
            list.append({levels[i], (levels[i] == aiPanel->ai->effort ? "current · " : QString()) + notes[i] + " · Claude only",
                         [this, l = levels[i]] {
                             aiPanel->ai->effort = l;
                             settings.setValue("ai/effort", l);
                             message("Reasoning effort: " + l);
                         }, {}});
        palette->open("", list, "Reasoning effort");
    }
    void askOllamaAddress() {
        auto url = prompt->text("Ollama address", "Where Ollama listens (or any server with Ollama's API).",
                                aiPanel->ai->ollama, "http://127.0.0.1:11434", "Save");
        if (url.isNull()) return;
        url = url.trimmed();
        while (url.endsWith('/')) url.chop(1);
        if (url.isEmpty()) url = "http://127.0.0.1:11434";
        aiPanel->ai->ollama = url;
        settings.setValue("ai/ollama", url);
        message("Ollama: " + url);
    }
    void configureProvider(const QString &profile, const QString &label) {
        const auto fallback = profile=="openai" ? "gpt-5.2-codex" : "gemini-3.6-flash";
        auto model = prompt->text(label+" model", "Model ID for this profile.",
                                  settings.value("ai/model/"+profile,fallback).toString(),fallback,"Next");
        if (model.isNull()) return;
        model=model.trimmed();
        if (!QRegularExpression("^[A-Za-z0-9._-]{1,120}$").match(model).hasMatch()) return message("Invalid model ID");
        auto key = prompt->text(label+" API key",
            (profile=="openai" ? QString("API usage is billed separately from Codex CLI. ") :
             QString("Billing depends on the Google project. The profile label cannot limit charges. ")) +
            "Stored in the system keyring. Leave blank to keep the current key. Environment variables take precedence.",
            {}, "API key", "Save", true);
        if (key.isNull()) return;
        if (!key.trimmed().isEmpty() && !welessecrets::save(profile,key.trimmed().toUtf8()))
            return message("Cannot save key · check secret-tool and unlock the system keyring");
        settings.setValue("ai/model/"+profile,model);
        if (aiPanel->ai->model.provider==profile) setAiModel({profile,model});
        message(label + " configured");
    }
    void askClaudeKey() {
        const bool had = Ai::hasSavedKey();
        auto key = prompt->text("Anthropic API key",
                                QString("Saved only on this computer (%1, readable by you alone). Leave it empty to %2. "
                                        "Without a key Weles uses $ANTHROPIC_API_KEY, or the sign-in of `ant auth login`.")
                                    .arg(QDir::home().relativeFilePath(Ai::keyFile()).prepend("~/"), had ? "remove the saved key" : "keep none"),
                                {}, had ? "a key is saved · type a new one to replace it" : "sk-ant-…", "Save", true);
        if (key.isNull()) return;
        Ai::saveKey(key);
        message(key.trimmed().isEmpty() ? (had ? "API key removed" : "No key saved") : "API key saved");
    }
    // One explicit, stateless editor request. Never share attachments or history with chat.
    QPointer<Ai> editJob;
    QPointer<Buffer> editTarget;
    void stopEdit() {
        if (editTarget) {
            editTarget->removeEventFilter(this);
            editTarget->ghost.clear();
            editTarget->viewport()->update();
            editTarget = nullptr;
        }
        if (editJob) {
            auto job = editJob.data();
            editJob = nullptr;
            job->stop();
            job->deleteLater();
            statusBar()->clearMessage();
        }
    }
    bool reviewEdit(const QString &title, const QString &description, const QString &before,
                    const QString &after = QString()) {
        QDialog dialog(this);
        dialog.setObjectName("miReview");
        dialog.setWindowTitle(title);
        dialog.resize(qBound(480, width()*3/4, 1050), qBound(300, height()*2/3, 720));
        auto layout = new QVBoxLayout(&dialog);
        auto info = new QLabel(description);
        info->setTextFormat(Qt::PlainText);
        info->setWordWrap(true);
        layout->addWidget(info);
        auto panes = new QHBoxLayout;
        layout->addLayout(panes, 1);
        auto pane = [&](QString label, const QString &code) {
            auto column = new QVBoxLayout;
            panes->addLayout(column, 1);
            column->addWidget(new QLabel(label));
            auto view = new QPlainTextEdit;
            view->setReadOnly(true);
            view->setFont(current()->font());
            view->setPlainText(code);
            column->addWidget(view);
        };
        bool sending = after.isNull();
        pane(sending ? "Context" : "Original", before);
        if (!sending) pane("Proposed", after);
        auto buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
        auto accept = buttons->addButton(sending ? "Send" : "Replace", QDialogButtonBox::AcceptRole);
        accept->setObjectName("miAccept");
        buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
        layout->addWidget(buttons);
        connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
        connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        return dialog.exec() == QDialog::Accepted;
    }
    void requestEdit(bool suggest) {
        QPointer<Buffer> b = current();
        if (!aiEnabled || !b || b->isReadOnly() || center->currentWidget() == welcome) return;
        stopEdit();
        const auto cursor = b->textCursor();
        if (suggest && (cursor.hasSelection() || !cursor.atBlockEnd()))
            return message("Place the cursor at the end of a line to complete it");
        if (!suggest && !cursor.hasSelection()) return message("Select the code to change first");
        const int revision = b->document()->revision(), pos = cursor.position(), anchor = cursor.anchor();
        auto unchanged = [this,b,revision,pos,anchor] {
            return aiEnabled && b && current()==b && !b->isReadOnly() && b->document()->revision()==revision &&
                   b->textCursor().position()==pos && b->textCursor().anchor()==anchor;
        };
        auto job = new Ai;
        job->setParent(this);
        job->model = aiPanel->ai->model;
        job->ollama = aiPanel->ai->ollama;
        job->effort = aiPanel->ai->effort;
        QString provider = job->model.label();
        if (job->model.provider == "ollama") provider = job->model.name + " · " + QUrl(job->ollama).toDisplayString(QUrl::RemoveUserInfo);
        const auto file = b->path.isEmpty() ? QString("Untitled") : QFileInfo(b->path).fileName();
        const auto lang = weles::languageId(b->path);
        auto context = cursor;
        if (suggest) context.setPosition(qMax(0,pos-2048),QTextCursor::KeepAnchor);
        const auto original = context.selectedText().replace(QChar::ParagraphSeparator,'\n');
        QString instruction;
        if (suggest) {
            if (!reviewEdit("MI · Complete line", provider + " · " + file + "\nSend this prefix and language only?", original)) {
                job->deleteLater();
                return;
            }
        } else {
            instruction = prompt->text("MI · Rewrite selection", provider + " · " + file +
                "\nSend the selection, language and your instructions.", {}, "e.g. add error handling", "Send");
            if (instruction.trimmed().isEmpty()) { job->deleteLater(); return; }
        }
        if (!unchanged()) { job->deleteLater(); return message("Editor changed · nothing sent"); }
        editJob = job;
        editTarget = b;
        b->setFocus();
        b->autoComplete.stop();
        b->hidePopup();
        b->installEventFilter(this);
        auto cancel = [this,job] { if (editJob == job) stopEdit(); };
        connect(b,&QPlainTextEdit::cursorPositionChanged,job,cancel);
        connect(b,&QPlainTextEdit::selectionChanged,job,cancel);
        connect(b->document(),&QTextDocument::contentsChange,job,[cancel](int,int removed,int added) {
            if (removed || added) cancel();
        });
        statusBar()->showMessage("MI · " + provider + " · Esc to cancel");
        job->failed = [this,job](const QString &why) {
            if (job != editJob) return;
            stopEdit();
            message("MI · " + why);
        };
        job->finished = [this,job,b,unchanged,suggest,original,provider](QString code) {
            if (job != editJob) return;
            if (!unchanged()) return stopEdit();
            static const QRegularExpression fence("```[^\\n]*\\n(.*?)```", QRegularExpression::DotMatchesEverythingOption);
            auto m = fence.match(code);
            if (m.hasMatch()) code = m.captured(1);
            code.replace("\r\n","\n");
            if (code.endsWith('\n') && !original.endsWith('\n')) code.chop(1);
            if (suggest) {
                code = code.section('\n',0,0);
                if (code.trimmed().isEmpty() || code.size()>512 || code.contains(QRegularExpression("[\\x00-\\x08\\x0a-\\x1f\\x7f\\x{2028}\\x{2029}]"))) {
                    stopEdit();
                    return message("MI · No usable single-line suggestion");
                }
                b->hidePopup();
                b->ghost = code;
                b->viewport()->update();
                statusBar()->showMessage("MI · Tab to insert · Esc to discard");
                return;
            }
            stopEdit();
            if (code.trimmed().isEmpty() || code==original) return message("MI · No changes");
            // The modal event loop can delete the completed job and its callback.
            // Keep the review independent of the network object's lifetime.
            QTimer::singleShot(0, this, [this,b,unchanged,provider,original,code] {
                if (!unchanged()) return;
                if (!reviewEdit("MI · Review selection",provider,original,code)) return;
                if (!unchanged()) return message("Editor changed · nothing replaced");
                auto c = b->textCursor();
                b->flashing([&] { c.insertText(code); });
                b->setTextCursor(c);
                message("Selection rewritten · Ctrl+Z undoes it");
                changedLines(b);
            });
        };
        if (suggest)
            job->once(original,"Complete the current " + lang + " line. Return only the missing suffix on one line, preserving leading spaces. No prefix, explanation or Markdown.");
        else
            job->once("Request: " + instruction + "\n\nSelection:\n" + original,
                      "Rewrite the supplied " + lang + " selection. Reply with only the new code in one fenced code block.");
    }
    void insertAiCode() {
        auto b = current();
        const auto blocks = aiPanel->lastCode();
        if (!b || blocks.isEmpty()) return message("The last answer has no code block");
        b->textCursor().insertText(blocks.first());
        b->setFocus();
    }
    void showProject(int page) {
        const bool repeat = projectPages->isVisible() && projectPages->currentIndex() == page + 1;
        projectPages->setCurrentIndex(page + 1);
        setSidebar(true);
        if (page == 0) {
            taskInput->setFocus();
        } else if (repeat) refreshHistory();
    }
    void buildProjectDock() {
        projectPages->setObjectName("projectPages");
        projectPages->setDocumentMode(true);
        projectPages->tabBar()->setDrawBase(false);
        // a segmented control across the sidebar: every page visible, never scroll arrows
        projectPages->tabBar()->setExpanding(true);
        projectPages->tabBar()->setUsesScrollButtons(false);
        projectPages->tabBar()->setElideMode(Qt::ElideRight);
        projectPages->addTab(filesPage,"Files");
        auto layout = new QVBoxLayout(sidebar);
        layout->setContentsMargins(0,0,0,0);
        layout->addWidget(projectPages);
        auto page = new QWidget;
        auto list = new QVBoxLayout(page);
        list->setContentsMargins(10,12,10,10);
        list->setSpacing(8);
        auto heading = new QHBoxLayout;
        heading->addWidget(taskStatus,1);
        auto remove = new QToolButton;
        remove->setText("−");
        remove->setToolTip("Remove selected task (Delete)");
        heading->addWidget(remove);
        list->addLayout(heading);
        taskProgress->setTextVisible(false);
        taskProgress->setFixedHeight(4);
        list->addWidget(taskProgress);
        taskInput->setPlaceholderText("+  Add a task…");
        taskInput->setObjectName("taskInput");
        tasks->setObjectName("projectTasks");
        tasks->setWordWrap(true);
        tasks->setTextElideMode(Qt::ElideNone);
        tasks->setToolTip("Double-click to edit · Delete to remove");
        list->addWidget(taskInput);
        list->addWidget(tasks,3);
        list->addWidget(fileTaskStatus);
        list->addWidget(todos,2);
        auto search = new QPushButton("Find TODOs in project");
        list->addWidget(search);
        connect(taskInput,&QLineEdit::textEdited,this,[this](QString text){ settings.setValue(taskKey()+"/draft",text); });
        connect(taskInput,&QLineEdit::returnPressed,this,[this]{
            auto text = taskInput->text().trimmed();
            if (text.isEmpty()) return;
            appendTask(text,false);
            tasks->scrollToBottom();
            taskInput->clear();
            settings.remove(taskKey()+"/draft");
            saveTasks();
        });
        connect(tasks,&QListWidget::itemChanged,this,[this]{ saveTasks(); });
        auto erase = [this]{ delete tasks->takeItem(tasks->currentRow()); saveTasks(); };
        connect(remove,&QToolButton::clicked,this,erase);
        new QShortcut(QKeySequence(Qt::Key_Delete),tasks,erase,Qt::WidgetShortcut);
        loadTasks();
        todos->setObjectName("fileTodos");
        commits->setObjectName("commitHistory");
        projectPages->addTab(page, "TODO");
        auto gitPage = new QWidget;
        auto gitLayout = new QVBoxLayout(gitPage);
        auto gitHeader = new QHBoxLayout;
        auto reload = new QToolButton;
        reload->setText("↻");
        reload->setToolTip("Refresh Git status and history");
        connect(reload, &QToolButton::clicked, this, [this] {
            refreshHistory();
            for (auto b : buffers()) refreshGit(b);
        });
        changeSummary->setWordWrap(true);
        commitMessage->setObjectName("commitMessage");
        commitMessage->setPlaceholderText("Say what changed");
        commitMessage->setTabChangesFocus(true);
        commitMessage->setFixedHeight(commitMessage->fontMetrics().lineSpacing() * 3 + 18);
        commitMessage->installEventFilter(this);
        connect(commitMessage, &QPlainTextEdit::textChanged, this, [this] { measureMessage(); });
        commitError->setObjectName("commitError");
        commitError->setWordWrap(true);
        commitError->setTextFormat(Qt::PlainText);
        commitLength->setObjectName("commitNote");
        commitLength->hide();
        commitWhere->setObjectName("commitNote");
        commitWhere->setAlignment(Qt::AlignCenter);
        commitButton->setObjectName("commitButton");
        commitButton->setToolTip("Ctrl+Enter in the message");
        connect(commitButton, &QPushButton::clicked, this, [this] { commitTicked(); });
        allChanges->setObjectName("allChanges");
        connect(allChanges, &QCheckBox::clicked, this, [this] {
            // a click on a half-ticked box takes the rest in as well
            bool all = true;
            QStringList paths;
            for (int i = 0; i < changes->count(); ++i)
                if (changes->item(i)->flags() & Qt::ItemIsUserCheckable) {
                    paths << changes->item(i)->data(Qt::UserRole).toString();
                    all = all && changes->item(i)->checkState() == Qt::Checked;
                }
            tickFiles(paths, !all);
        });
        allChanges->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        gitHeader->addWidget(allChanges, 1);
        gitHeader->addWidget(changeSummary, 1);
        gitHeader->addWidget(reload);
        auto words = new QHBoxLayout;
        words->addWidget(commitError, 1);
        words->addWidget(commitLength);
        gitLayout->addWidget(commitMessage);
        gitLayout->addLayout(words);
        gitLayout->addLayout(gitHeader);
        changes->setObjectName("gitChanges");
        changes->setItemDelegate(changeRows);
        changes->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        gitLayout->addWidget(changes, 1);
        auto button = new QVBoxLayout(commitBox);
        button->setContentsMargins(0, 2, 0, 6);
        button->addWidget(commitButton);
        button->addWidget(commitWhere);
        gitLayout->addWidget(commitBox);
        gitLayout->addWidget(commits, 1);
        projectPages->addTab(gitPage, "Commits");
        connect(changes, &QListWidget::itemChanged, this, [this](QListWidgetItem *item) {
            tickFiles({item->data(Qt::UserRole).toString()}, item->checkState() != Qt::Unchecked);
            countTicks();
        });
        aiTabIndex = projectPages->addTab(aiPanel, "Assistant");
        projectPages->setTabToolTip(aiTabIndex, "Assistant: local or remote models (Ctrl+K, Ctrl+A)");
        projectPages->setTabVisible(aiTabIndex, aiEnabled);
        buildAi();
        connect(search, &QPushButton::clicked, this, [this] {
            searchGlob->clear();
            searchRegex->setChecked(true);
            searchBox->setText(R"(\b(TODO|FIXME|HACK)\b)");
            showPanel(1);
            runSearch();
        });
        todoTimer.setSingleShot(true);
        todoTimer.setInterval(250);
        connect(&todoTimer, &QTimer::timeout, this, [this] { refreshTodos(); });
        onPage([this] {
            stopEdit();
            refreshTodos();
#ifdef WELES_ZORIA
            if (current()) fsLog(current(), "focus");
#endif
        });
        connect(projectPages, &QTabWidget::currentChanged, this, [this](int page) {
            if (sidebar->isVisible()) {
                if (page == 1) refreshTodos();
                if (page == 2) refreshHistory();
            }
        });
        connect(todos, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
            auto b = current();
            if (!b) return;
            auto block = b->document()->findBlockByNumber(item->data(Qt::UserRole).toInt());
            if (!block.isValid()) return;
            pushSpot();
            b->setTextCursor(QTextCursor(block));
            b->centerCursor();
            b->setFocus();
        });
        connect(todos, &QListWidget::itemClicked, todos, &QListWidget::itemActivated);
        const auto opts = diffOptions();
        connect(changes, &QListWidget::itemActivated, this, [this,opts](QListWidgetItem *item) {
            const auto path = item->data(Qt::UserRole).toString();
            const auto kind = item->data(Qt::UserRole+1).toString();
            const auto repo = item->data(Qt::UserRole+2).toString();
            if (kind == "open") { openGitLocation(repo, path, 1); return; }
            showDiff(repo, path, QStringList{"diff", "HEAD"} + opts << "--" << path);
        });
        connect(commits, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
            showCommit(gitRoot(QDir(root).filePath(".git")), item->data(Qt::UserRole).toString());
        });
    }
    // the file as the last commit has it: the marks in the gutter are what differs from that
    void refreshGit(Buffer *b) {
        b = b->file();
        if (b->path.isEmpty() || b->newPath)
            return;
        auto process = new QProcess(this);
        QPointer<Buffer> guard(b);
        process->setWorkingDirectory(QFileInfo(b->path).absolutePath());
        connect(process, &QProcess::finished, this, [this, process, guard](int code) {
            process->deleteLater();
            if (!guard)
                return;
            const auto bytes = process->readAllStandardOutput();
            if (code || bytes.contains('\0') || !bytes.isValidUtf8()) guard->setHead(false);
            else guard->setHead(true, decode(bytes).split('\n'));
            showAuthor();
        });
        connect(process, &QProcess::errorOccurred, process, &QObject::deleteLater);
        process->start("git", {"-c", "core.fsmonitor=false", "cat-file", "--filters", "HEAD:./" + QFileInfo(b->path).fileName()});
    }
    // ---- folding --------------------------------------------------------------------------------------------------
    bool keepsFolds = true;
    QToolButton *foldButton = new QToolButton;
    void showFolds() {
        const int n = current() ? current()->foldsShown() : 0;
        foldButton->setText(QString("%1 folded").arg(n));
        foldButton->setVisible(n > 0);
    }
    // They come back when the file is as it was: with another text the lines would be others.
    void saveFolds(Buffer *b, const char *where = "folds/") {
        if (!keepsFolds || b->path.isEmpty()) return;
        QStringList lines;
        for (const int n : b->foldedLines()) lines << QString::number(n);
        if (lines.isEmpty()) return settings.remove(where + b->path);
        settings.setValue(where + b->path, QStringList{weles::digest(b->bytes())} + lines);
    }
    void restoreFolds(Buffer *b, const char *where = "folds/") {
        const auto kept = keepsFolds ? settings.value(where + b->path).toStringList() : QStringList();
        if (kept.size() < 2 || kept.first() != weles::digest(b->bytes())) return;
        QList<int> lines;
        for (const auto &n : kept.mid(1)) lines << n.toInt();
        b->foldLines(lines);
    }
    // ---- who wrote the line ---------------------------------------------------------------------------------------
    // Off until asked for. The cursor's line is looked up in the last commit, one line at a time, and remembered.
    QAction *authorAction = nullptr, *marksAction = nullptr, *pinsAction = nullptr;
    QTimer authorTimer;
    QPointer<QProcess> authorProcess;
    // the line of the last commit that the cursor is on; -1: not committed, -2: nothing to say
    static int committedLine(Buffer *b) {
        auto f = b->file();
        if (f->path.isEmpty() || !f->headRead || repoOf(f->path).isEmpty()) return -2;
        if (!f->hasHead) return -1;
        const int line = weles::lineBefore(b->gitChanges, b->textCursor().blockNumber());
        if (line == f->headLines.size() - 1 && f->headLines.last().isEmpty()) return -2;   // after the last line's end
        return line < f->headLines.size() ? line : -2;
    }
    void showAuthor() {
        if (!authorAction) return;
        auto b = current();
        for (auto v : views())
            if (v != b || !authorAction->isChecked()) v->setNote({});
        authorTimer.stop();
        if (!b || !authorAction->isChecked()) return;
        const int line = committedLine(b);
        if (line < 0) return b->setNote(line == -1 ? "Not committed yet" : "");
        if (const auto known = b->file()->authored.constFind(line); known != b->file()->authored.constEnd())
            return b->setNote(known->hash.isEmpty() ? QString() : known->who + ", " + weles::howLongAgo(known->at, QDateTime::currentSecsSinceEpoch()) + " · " + known->say, true);
        b->setNote({});
        authorTimer.start();
    }
    // asks git, then calls back when the cursor is still on that line
    void askAuthor(std::function<void()> then) {
        QPointer<Buffer> b = current();
        const int line = b ? committedLine(b) : -2;
        if (line < 0) return;
        auto file = b->file();
        if (file->authored.contains(line)) return then();
        if (authorProcess) authorProcess->kill();
        auto p = new QProcess(this);
        authorProcess = p;
        p->setWorkingDirectory(QFileInfo(file->path).absolutePath());
        const auto head = file->headLines;
        connect(p, &QProcess::errorOccurred, p, &QObject::deleteLater);
        connect(p, &QProcess::finished, this, [this, p, b, line, head, then](int code, QProcess::ExitStatus how) {
            p->deleteLater();
            if (how != QProcess::NormalExit || !b || b->file()->headLines != head) return;
            b->file()->authored.insert(line, weles::authoredFrom(code ? QByteArray() : p->readAllStandardOutput()).value_or(weles::Authored{}));
            if (b == current() && committedLine(b) == line) then();
        });
        const auto n = QString::number(line + 1);
        p->start("git", {"--no-pager", "--literal-pathspecs", "-c", "core.fsmonitor=false", "blame", "--porcelain", "--no-textconv",
                         "-L", n + "," + n, "HEAD", "--", "./" + QFileInfo(file->path).fileName()});
    }
    void switchAuthor(bool on) {
        settings.setValue("lineAuthor", on);
        showAuthor();
        auto b = current();
        if (!on || !b || center->currentWidget() == welcome) return;
        if (b->file()->path.isEmpty() || repoOf(b->file()->path).isEmpty()) message("This file is not in a Git repository");
    }
    void openAuthor() {
        auto b = current();
        if (!b) return;
        const int line = committedLine(b);
        if (line == -1) return message("Not committed yet");
        if (line < 0) return message(repoOf(b->file()->path).isEmpty() ? "This file is not in a Git repository" : "No commit has this line");
        askAuthor([this] {
            auto b = current();
            const auto a = b->file()->authored.value(committedLine(b));
            if (a.hash.isEmpty()) return message("Git does not know who wrote this line");
            const auto repo = repoOf(b->file()->path);
            auto card = b->openCommitCard(a);
            card->open = [this, repo, a] { showCommit(repo, a.hash); };
            card->copy = [this, a] { QApplication::clipboard()->setText(a.hash); message("Copied " + a.hash.left(12)); };
            auto p = new QProcess(this);
            p->setWorkingDirectory(repo);
            QPointer<Buffer> view = b;
            connect(p, &QProcess::errorOccurred, p, &QObject::deleteLater);
            connect(p, &QProcess::finished, this, [p, view, card = QPointer<weles::CommitCard>(card), a](int code) {
                p->deleteLater();
                const int files = code ? 0 : int(p->readAllStandardOutput().count('\0'));
                if (!files || !view || !card || card->isHidden() || !card->text().endsWith("\n" + a.hash.left(7))) return;
                card->setSize(files);
                view->placeCommitCard();
            });
            p->start("git", {"--no-pager", "-c", "core.fsmonitor=false", "diff-tree", "-r", "-m", "--first-parent", "--root", "--no-commit-id", "--name-only", "-z", a.hash});
        });
    }
    void showCommit(const QString &repo, const QString &hash) {
        showDiff(repo, "Commit " + hash.left(12), QStringList{"show", "--no-show-signature", "--format=medium"} + diffOptions() + QStringList{hash, "--"});
    }
    void refreshBranch() {
        branchButton->hide();
        if (root.isEmpty())
            return;
        auto process = new QProcess(this);
        process->setWorkingDirectory(root);
        connect(process, &QProcess::finished, this, [this, process](int code) {
            process->deleteLater();
            auto branch = QString::fromUtf8(process->readAllStandardOutput()).trimmed();
            if (code == 0 && !branch.isEmpty()) {
                branchButton->setText("⎇ " + branch);
                branchButton->show();
            }
        });
        connect(process, &QProcess::errorOccurred, process, &QObject::deleteLater);
        process->start("git", {"-c", "core.fsmonitor=false", "rev-parse", "--abbrev-ref", "HEAD"});
    }

    // ---- STYX, formerly ACME (unchanged routing) ------------------------------------------------------------------------------
    // Resolve local paths against the document, not the shell process working directory.
    static QString selectionTarget(QString text, const QString &path) {
        auto s = text.trimmed();
        if (s.contains('\n') || s.contains('\r'))
            return text;
        if (s.size() > 2 && s.front() == s.back() && QString("\"'`").contains(s.front()))
            s = s.mid(1, s.size() - 2);
        if (s.startsWith("www.", Qt::CaseInsensitive))
            s.prepend("https://");
        if (s.startsWith("https://", Qt::CaseInsensitive) || s.startsWith("http://", Qt::CaseInsensitive))
            return s.left(s.indexOf(':')).toLower() + s.mid(s.indexOf(':'));
        if (s.startsWith("file://")) {
            QUrl url(s);
            if (url.isLocalFile() && url.host().isEmpty())
                return url.toLocalFile();
        }
        if (s.startsWith('/') || s.startsWith("~/"))
            return s;
        const QDir base = path.isEmpty() ? QDir::current() : QFileInfo(path).absoluteDir();
        const auto candidate = base.absoluteFilePath(s);
        if (!s.isEmpty() && (QFileInfo::exists(candidate) || s.startsWith("./") || s.startsWith("../")))
            return candidate;
        return text;
    }
    static QString styxTag() { return welesZoria ? "STYX · " : ""; }
    // The selection as STYX sees it: a path resolved against the document, and "file:12" split into file and line.
    // A literal filename ending in :digits takes precedence over a source reference.
    static QString styxResolve(const QString &selected, const QString &docPath, int &line) {
        auto resolved = selectionTarget(selected, docPath);
        line = 0;
        static const QRegularExpression sourceRef(R"(^(/.+):([1-9][0-9]{0,8})$)");
        const auto ref = sourceRef.match(resolved);
        if (ref.hasMatch() && !QFileInfo::exists(resolved) && QFileInfo(ref.captured(1)).isFile()) {
            resolved = ref.captured(1);
            line = ref.captured(2).toInt();
        }
        return resolved;
    }
    void previewFile(const QString &path, int line = 0) {
        const QFileInfo file(path);
        if (!file.exists() || !file.isReadable()) {
            message(styxTag() + "Cannot read " + path);
            return;
        }
        if (file.isDir()) {
            message(QDesktopServices::openUrl(QUrl::fromLocalFile(path)) ? styxTag() + "Sent to file manager"
                                                                         : styxTag() + "Cannot open folder");
            return;
        }
        if (!file.isFile()) {
            message(styxTag() + "Not a regular file");
            return;
        }
        QImageReader reader(path);
        if (reader.canRead()) {
            reader.setAutoTransform(true);
            const auto pixels = reader.size();
            if (pixels.width() > 1600 || pixels.height() > 1200)
                reader.setScaledSize(pixels.scaled(1600, 1200, Qt::KeepAspectRatio));
            const auto image = reader.read();
            if (image.isNull()) {
                message(styxTag() + "" + reader.errorString());
                return;
            }
            auto dialog = new QDialog(this);
            dialog->setAttribute(Qt::WA_DeleteOnClose);
            dialog->setWindowTitle(file.fileName() + " — Weles");
            auto layout = new QVBoxLayout(dialog);
            auto view = new QLabel;
            view->setPixmap(QPixmap::fromImage(image).scaled(image.size().boundedTo(size() * 0.8),
                                                             Qt::KeepAspectRatio, Qt::SmoothTransformation));
            layout->addWidget(view);
            new QShortcut(QKeySequence(Qt::Key_Space), dialog, [dialog] { dialog->close(); });
            dialog->show();
            message(styxTag() + "Image preview");
            return;
        }
        auto mime = QMimeDatabase().mimeTypeForFile(file);
        if (mime.inherits("text/plain") || mime.name() == "application/x-empty") {
            if (auto opened = openFile(path)) {
                if (line > 0) opened->goToLine(line - 1);
                message(styxTag() + "Opened " + file.fileName());
            }
            return;
        }
        // Never run an arbitrary binary just because it was highlighted.
        if (mime.name() == "application/pdf" || mime.name().startsWith("video/") ||
            mime.name().startsWith("audio/")) {
            message(QDesktopServices::openUrl(QUrl::fromLocalFile(path)) ? styxTag() + "Sent to default viewer"
                                                                         : styxTag() + "No viewer available");
            return;
        }
        message(styxTag() + "No preview for " + mime.name());
    }
    void route(Buffer *b, bool intercept = true) {
        auto c = b->textCursor();
        if (!c.hasSelection() || c.selectionEnd() - c.selectionStart() > 4096) {
            message("Select 1–4096 characters first");
            return;
        }
        auto selected = c.selectedText().replace(QChar::ParagraphSeparator, '\n');
        if (selected.trimmed().isEmpty()) {
            message(styxTag() + "Empty selection");
            return;
        }
#ifdef WELES_ZORIA
        if (intercept && fileServer && fileServer->reading(winId(b))) {   // a program holds the window's events
            fsEvent(b, 'M', 'X', c.selectionStart(), c.selectionEnd(), 0, selected);
            message("STYX · Sent to the program reading window " + QString::number(winId(b)));
            return;
        }
#else
        (void)intercept;
#endif
        int line = 0;
        auto resolved = styxResolve(selected, b->path, line);
#ifndef WELES_ZORIA
        // the editor alone: a link goes to the browser, a file is opened or shown, nothing else is sent anywhere
        if (QFileInfo::exists(resolved)) {
            previewFile(resolved, line);
            return;
        }
        const QUrl url(resolved.trimmed());
        if ((url.scheme() == "https" || url.scheme() == "http") && !url.host().isEmpty()) {
            message(QDesktopServices::openUrl(url) ? "Opened " + url.host() : "Browser launch failed");
            return;
        }
        message("Nothing to open: select a file name or a link");
    }
#else
        styxDo(b, resolved, line, "default");
    }
    // ---- the STYX menu: the right click on a selection, or on the word or path under the pointer -----------------
    // Every entry is a rule of styx.rules: the default action first, then the verbs that do something else.
    std::vector<zoria::PlumbRule> styxRules() const {
        QFile rules(desktopRoot() + "/styx.rules");
        auto bytes = rules.open(QIODevice::ReadOnly) ? rules.readAll().toStdString() : zoria::defaultPlumbRulesText();
        return zoria::parsePlumbRules(bytes);
    }
    zoria::PlumbMatch styxMatch(const std::vector<zoria::PlumbRule> &rules, const QString &resolved, const QString &verb) const {
        auto req = zoria::literalSelection(resolved.toStdString());
        if (req.target.empty()) return {};
        req.verb = verb.toStdString();
        return zoria::matchPlumb(rules, req);
    }
    // a program reads this port (zoria styx, styx/index: "name<TAB>readers<TAB>delivered")
    bool styxPortRead(const std::string &port) const {
        if (port.empty()) return false;
        QFile index(desktopRoot() + "/styx/index");
        if (!index.open(QIODevice::ReadOnly)) return false;
        for (const auto &row : QString::fromUtf8(index.readAll()).split('\n')) {
            const auto f = row.split('\t');
            if (f.size() >= 2 && f[0] == QString::fromStdString(port) && f[1].toInt() > 0) return true;
        }
        return false;
    }
    // one message to $ZORIA_FS/styx/send, as JSON: the object, the verb, who sent it and from which folder
    bool styxSend(const QString &target, const QString &verb, const QString &docPath) {
        QJsonObject o{{"target", target}, {"verb", verb}, {"src", "weles"}};
        if (!docPath.isEmpty()) o["wdir"] = QFileInfo(docPath).absolutePath();
        const auto bytes = QJsonDocument(o).toJson(QJsonDocument::Compact) + "\n";
        const int fd = ::open(QFile::encodeName(desktopRoot() + "/styx/send").constData(), O_WRONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) return false;
        struct stat st{};
        const bool sent = !fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_uid == geteuid() && st.st_nlink == 1 &&
                          ::write(fd, bytes.constData(), bytes.size()) == bytes.size();
        return ::close(fd) == 0 && sent;
    }
    static QString styxShort(const QString &target, int line) {
        const QFileInfo f(target);
        auto name = f.isAbsolute() && f.exists() ? f.fileName() : target.simplified();
        if (name.size() > 40) name = name.left(39) + "…";
        return line > 0 ? name + ":" + QString::number(line) : name;
    }
    // the menu's words for what a rule does
    static QString styxLabel(const zoria::PlumbMatch &m, const QString &target, int line) {
        const auto a = QString::fromStdString(m.action), what = styxShort(target, line);
        if (a == "weles:open") return "Open in Weles: " + what;
        if (a == "quicklook:open") return "Preview: " + what;
        if (a == "open:url") return "Open Link: " + QUrl(target).host();
        if (a == "open:file") return "Open with Default App: " + what;
        if (a == "locket:lock") return "Lock with LOCKET: " + what;
        if (a == "locket:unlock") return "Unlock with LOCKET: " + what;
        if (a == "locket:sign") return "Sign with LOCKET: " + what;
        if (a == "locket:verify") return "Verify Signature: " + what;
        if (a == "nox:attach" || a == "nox:ask" || a == "nox:window") return "Ask NOX About " + what;
        if (a == "raven:send") return "Send with RAVEN: " + what;
        if (a == "download:add") return "Download with SIPHON: " + what;
        if (a == "clip:set") return "Copy to Clipboard";
        if (a.startsWith("port:")) return "Send to " + a.mid(5) + ": " + what;
        return "STYX · " + a + ": " + what;
    }
    // what a verb does to the selection: a program reading the rule's port gets it; else what Weles can do itself it does
    // (open here, preview, a link, the clipboard), and the rest goes to the shell through $ZORIA_FS
    void styxDo(Buffer *b, const QString &resolved, int line, const QString &verb) {
        const auto match = styxMatch(styxRules(), resolved, verb);
        if (zoria::literalSelection(resolved.toStdString()).target.empty()) return message("STYX · Invalid selection");
        if (!match.matched) return message("STYX · No matching rule");
        const auto target = QString::fromStdString(match.target);
        const auto action = QString::fromStdString(match.action);
        if (styxPortRead(match.port)) {          // a program has asked for these (zoria styx PORT): it decides
            message(styxSend(resolved, verb, b->path) ? "STYX · Sent to the " + QString::fromStdString(match.port) + " port's reader"
                                                      : "STYX unavailable · check the ZORIAFS mount");
            return;
        }
        if (action == "open:url" && match.kind == "url") {
            QUrl url(target);
            if (!url.isValid() || url.host().isEmpty() || target.contains(QRegularExpression("\\s")))
                return message("STYX · Invalid URL");
            message(QDesktopServices::openUrl(url) ? "STYX · Sent to browser: " + url.host() : "STYX · Browser launch failed");
            return;
        }
        if (action == "quicklook:open" && match.kind == "file") return previewFile(target, line);
        if (action == "weles:open" && match.kind == "file" && verb != "default") {    // asked here: opened here
            if (auto opened = openFile(target)) {
                if (line > 0) opened->goToLine(line - 1);
                message("STYX · Opened " + QFileInfo(target).fileName());
            }
            return;
        }
        if (action == "clip:set") {
            QApplication::clipboard()->setText(target);
            return message("STYX · Copied text to clipboard");
        }
        if (verb != "default") {
            message(styxSend(resolved, verb, b->path) ? "STYX · Sent to shell: " + action : "STYX unavailable · check the ZORIAFS mount");
            return;
        }
        // the default action goes as a literal selection, as it always did
        const auto text = resolved.toUtf8();
        const int fd = ::open(QFile::encodeName(desktopRoot() + "/selection").constData(), O_WRONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) return message("STYX unavailable · check the ZORIAFS mount");
        struct stat st{};
        const bool sent = !fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_uid == geteuid() &&
                          st.st_nlink == 1 && ::write(fd, text.constData(), text.size()) == text.size();
        message(::close(fd) == 0 && sent ? "STYX · Sent to shell: " + action : "STYX · Shell dispatch failed");
    }
    // with nothing selected under the pointer: the word, path or link there (a source reference keeps its :line)
    static bool selectTokenAt(Buffer *b, int at) {
        const auto block = b->document()->findBlock(at);
        const auto text = block.text();
        int i = at - block.position(), from = i, to = i;
        auto part = [](QChar ch) { return !ch.isSpace() && !QString("\"'`()[]{}<>,;|").contains(ch); };
        while (from > 0 && part(text[from - 1])) --from;
        while (to < text.size() && part(text[to])) ++to;
        while (to > from && QString(".:!?").contains(text[to - 1])) --to;    // the end of a sentence, not of the name
        if (to <= from) return false;
        QTextCursor c(b->document());
        c.setPosition(block.position() + from);
        c.setPosition(block.position() + to, QTextCursor::KeepAnchor);
        b->setTextCursor(c);
        return true;
    }
    void styxMenu(Buffer *b, const QPoint &pos) {
        std::unique_ptr<QMenu> menu(styxMenuFor(b, pos));
        menu->exec(b->mapToGlobal(pos));
    }
    // the menu itself, not yet shown (tests/weles.cpp reads it)
    QMenu *styxMenuFor(Buffer *b, const QPoint &pos) {
        const int at = b->cursorForPosition(pos).position();
        auto c = b->textCursor();
        if (!c.hasSelection() || at < c.selectionStart() || at >= c.selectionEnd()) selectTokenAt(b, at);
        std::unique_ptr<QMenu> menu(b->ownMenu(pos));
        menu->setObjectName("styx");
        QAction *standard = menu->actions().isEmpty() ? nullptr : menu->actions().first();
        QList<QAction *> styx;
        c = b->textCursor();
        const auto selected = c.selectedText().replace(QChar::ParagraphSeparator, '\n');
        if (c.hasSelection() && selected.size() <= 4096 && !selected.trimmed().isEmpty()) {
            int line = 0;
            const auto resolved = styxResolve(selected, b->path, line);
            const auto rules = styxRules();
            QSet<QString> shown{"clip:set"};          // Copy is the standard menu's
            auto add = [&](const QString &verb, bool first) {
                const auto m = styxMatch(rules, resolved, verb);
                const auto action = QString::fromStdString(m.action);
                if (!m.matched || shown.contains(action)) return;
                shown.insert(action);
                auto act = new QAction(styxLabel(m, QString::fromStdString(m.target), line), menu.get());
                if (first) { auto f = act->font(); f.setBold(true); act->setFont(f); act->setShortcut(QKeySequence("Ctrl+Return")); }
                // the default goes through route(), as Ctrl+Enter: a program reading this window's events gets the X
                connect(act, &QAction::triggered, this, [this, b, resolved, line, verb] {
                    if (QString(verb) == "default") route(b); else styxDo(b, resolved, line, verb);
                });
                styx << act;
            };
            add("default", true);
            for (auto verb : {"edit", "preview", "open", "unlock", "lock", "sign", "verify", "nox", "send", "download"}) add(verb, false);
        }
        if (!styx.isEmpty()) {
            menu->insertSection(standard, "STYX");
            menu->insertActions(standard, styx);
            menu->insertSeparator(standard);
        }
        return menu.release();
    }
#endif
#ifdef WELES_ZORIA
    // ---- windows as files (weles_fs.hpp, ROADMAP 174) -----------------------------------------------------------
    std::unique_ptr<welesfs::Server> fileServer;
    bool fsEditing = false;                   // the change came through the file server: its events say E
    QHash<Buffer *, QPair<int, int>> fsAddr;  // each window's addr, q0 q1
    QString fsBase;
    int nextWinId = 0;
    int winId(Buffer *b) const { return b ? b->property("welesId").toInt() : 0; }
    Buffer *byId(int id) const {
        for (auto b : buffers())
            if (winId(b) == id) return b;
        return nullptr;
    }
    QString winName(Buffer *b) const { return b->path.isEmpty() ? "Untitled-" + QString::number(winId(b)) : b->path; }
    QString winTag(Buffer *b) const {
        return winName(b) + " Del Snarf Undo Redo " + (b->document()->isModified() ? "Put " : "") + "| Look ";
    }
    QPair<int, int> fsAddrOf(Buffer *b) {
        const int len = b->document()->characterCount() - 1;
        auto a = fsAddr.value(b, {0, 0});
        a.first = qBound(0, a.first, len);
        a.second = qBound(a.first, a.second, len);
        return a;
    }
    QString docText(Buffer *b, int q0, int q1) const {
        QTextCursor c(b->document());
        c.setPosition(q0);
        c.setPosition(q1, QTextCursor::KeepAnchor);
        return c.selectedText().replace(QChar::ParagraphSeparator, '\n');
    }
    void showBuffer(Buffer *b) {
        if (center->currentWidget() == welcome) leaveWelcome();
        bring(b);
        b->setFocus();
    }
    void fsLog(Buffer *b, const char *op) {
        if (op == QByteArrayView("focus") && b) qputenv("winid", QByteArray::number(winId(b)));   // as acme's $winid
        if (fileServer && b)
            fileServer->log(QString("%1 %2 %3\n").arg(winId(b)).arg(op).arg(winName(b)).toStdString());
    }
    void fsEvent(Buffer *b, char c1, char c2, int q0, int q1, int flag, QString text) {
        if (!fileServer) return;
        if (text.size() >= 256) text.clear();   // as acme: long text is left for the reader to fetch through addr/data
        fileServer->event(winId(b), QString("%1%2%3 %4 %5 %6 %7\n").arg(QChar(c1)).arg(QChar(c2)).arg(q0).arg(q1)
                                        .arg(flag).arg(text.size()).arg(text).toStdString());
    }
    void fsChanged(Buffer *b, int pos, int removed, int added) {
        const int len = b->document()->characterCount() - 1, rev = b->document()->revision();
        const auto lastLen = b->property("fsLen"), lastRev = b->property("fsRev");
        b->setProperty("fsLen", len);
        b->setProperty("fsRev", rev);
        if (!fileServer || !(removed || added)) return;
        if (removed == added && lastRev.isValid() && lastRev.toInt() == rev) return;   // a highlighter, not an edit
        if (!fileServer->reading(winId(b))) return;
        const int oldLen = lastLen.isValid() ? lastLen.toInt() : len - added + removed;
        removed = qBound(0, removed, oldLen - pos);   // Qt counts the document's last paragraph mark too
        added = qBound(0, added, len - pos);
        const char c1 = fsEditing ? 'E' : 'K';
        if (removed) fsEvent(b, c1, 'D', pos, pos + removed, 0, {});
        if (added) fsEvent(b, c1, 'I', pos, pos + added, 0, docText(b, pos, pos + added));
    }
    // acme's addresses, the part scripts use: #n  n  0  $  .  /re/  ?re?  and a1,a2 (either side may be left out)
    bool fsAddress(Buffer *b, QString s, QPair<int, int> &range, QString &why) {
        const auto text = b->toPlainText();
        const int len = text.size();
        int i = 0;
        s = s.trimmed();
        auto simple = [&](QPair<int, int> from, QPair<int, int> &out) -> bool {
            const QChar c = s[i];
            if (c == '#' || c.isDigit()) {
                const bool chars = c == '#';
                if (chars) ++i;
                const int st = i;
                while (i < s.size() && s[i].isDigit()) ++i;
                if (st == i || i - st > 9) { why = "expected a number"; return false; }
                const int n = s.mid(st, i - st).toInt();
                if (chars) {
                    if (n > len) { why = QString("#%1 is past the end (%2)").arg(n).arg(len); return false; }
                    out = {n, n};
                } else if (n == 0) {
                    out = {0, 0};
                } else {
                    const auto block = b->document()->findBlockByNumber(n - 1);
                    if (!block.isValid()) { why = QString("no line %1").arg(n); return false; }
                    out = {block.position(), block.next().isValid() ? block.next().position() : len};
                }
                return true;
            }
            if (c == '$') { ++i; out = {len, len}; return true; }
            if (c == '.') {
                ++i;
                const auto tc = b->textCursor();
                out = {tc.selectionStart(), tc.selectionEnd()};
                return true;
            }
            if (c == '/' || c == '?') {
                const QChar d = c;
                QString pattern;
                for (++i; i < s.size() && s[i] != d; ++i) {
                    if (s[i] == '\\' && i + 1 < s.size() && s[i + 1] == d) { pattern += d; ++i; continue; }
                    pattern += s[i];
                }
                if (i < s.size()) ++i;
                const QRegularExpression rx(pattern, QRegularExpression::MultilineOption);
                if (pattern.isEmpty() || !rx.isValid()) { why = "bad regular expression: " + pattern; return false; }
                int q0 = -1, q1 = -1;
                if (d == '/') {   // forward from the end of the last address, wrapping
                    auto m = rx.match(text, from.second);
                    if (!m.hasMatch()) m = rx.match(text);
                    if (m.hasMatch()) { q0 = m.capturedStart(); q1 = m.capturedEnd(); }
                } else {          // backward from its start, wrapping
                    int lastStart = -1, lastEnd = -1;
                    for (auto it = rx.globalMatch(text); it.hasNext();) {
                        const auto m = it.next();
                        if (m.capturedStart() < from.first) { q0 = m.capturedStart(); q1 = m.capturedEnd(); }
                        lastStart = m.capturedStart();
                        lastEnd = m.capturedEnd();
                    }
                    if (q0 < 0) { q0 = lastStart; q1 = lastEnd; }
                }
                if (q0 < 0) { why = "no match for " + pattern; return false; }
                out = {q0, q1};
                return true;
            }
            why = QString("cannot read an address at \"%1\"").arg(s.mid(i));
            return false;
        };
        if (s.isEmpty()) { why = "empty address"; return false; }
        QPair<int, int> a = fsAddrOf(b), z;
        if (s[0] == ',') a = {0, 0};
        else if (!simple(a, a)) return false;
        if (i < s.size() && s[i] == ',') {
            ++i;
            if (i >= s.size()) z = {len, len};
            else if (!simple(a, z)) return false;
            if (z.second < a.first) { why = "addresses out of order"; return false; }
            a = {a.first, z.second};
        }
        if (i != s.size()) { why = QString("unexpected \"%1\"").arg(s.mid(i)); return false; }
        range = a;
        return true;
    }
    QByteArray fsIndexLine(Buffer *b) {
        const auto tag = winTag(b);
        return QString::asprintf("%11d %11d %11d %11d %11d ", winId(b), int(tag.size()), b->document()->characterCount() - 1,
                                 0, int(b->document()->isModified())).toUtf8() + tag.toUtf8() + "\n";
    }
    bool fsRead(int id, const std::string &file, QByteArray &out, int &err) {
        if (id == 0) {
            if (file == "index") { for (auto b : buffers()) out += fsIndexLine(b); return true; }
            if (file == "focus") { out = QByteArray::number(winId(current())) + "\n"; return true; }
            err = -EACCES;
            return false;
        }
        auto b = byId(id);
        if (!b) { err = -ENOENT; return false; }
        const auto a = fsAddrOf(b);
        if (file == "body") out = b->toPlainText().toUtf8();
        else if (file == "tag") out = winTag(b).toUtf8();
        else if (file == "addr") out = QString::asprintf("%11d %11d ", a.first, a.second).toUtf8();
        else if (file == "data") out = docText(b, a.first, b->document()->characterCount() - 1).toUtf8();
        else if (file == "xdata") out = docText(b, a.first, a.second).toUtf8();
        else if (file == "ctl")
            out = fsIndexLine(b).left(60) + QString::asprintf("%11d %s %11d \n", b->viewport()->width(),
                      qPrintable(b->font().family().replace(' ', '_')), b->indentWidth).toUtf8();
        else { err = -EINVAL; return false; }
        return true;
    }
    int fsFail(int code, const QString &why) {
        fprintf(stderr, "weles fs: %s\n", qPrintable(why));
        message("Windows as files · " + why);
        return code;
    }
    int fsWrite(int id, const std::string &file, const QByteArray &data, bool replace) {
        if (!data.isValidUtf8()) return fsFail(-EILSEQ, "not UTF-8");
        const QString text = QString::fromUtf8(data), line = text.trimmed();
        if (id == 0) {
            if (file == "focus") {
                auto b = byId(line.toInt());
                if (!b) return fsFail(-ENOENT, "no window " + line);
                showBuffer(b);
                return 0;
            }
            if (line.isEmpty()) return 0;
            if (line == "new") { openFile(); return 0; }
            if (line.startsWith("open ")) {
                auto path = line.mid(5).trimmed();
                int lineNo = 0;
                static const QRegularExpression at(R"(^(.+):([1-9][0-9]{0,8})$)");
                if (const auto m = at.match(path); m.hasMatch() && !QFileInfo::exists(path)) {
                    path = m.captured(1);
                    lineNo = m.captured(2).toInt();
                }
                if (QFileInfo(path).isRelative()) return fsFail(-EINVAL, "open needs an absolute path: " + path);
                auto b = openFile(path, true);
                if (!b) return fsFail(-EINVAL, "cannot open " + path);
                if (lineNo) {
                    const auto block = b->document()->findBlockByNumber(lineNo - 1);
                    if (block.isValid()) {
                        QTextCursor c(block);
                        b->setTextCursor(c);
                        b->centerCursor();
                    }
                }
                return 0;
            }
            return fsFail(-EINVAL, "unknown command: " + line + " (open PATH[:LINE], new)");
        }
        auto b = byId(id);
        if (!b) return -ENOENT;
        if (file == "body" || file == "data" || file == "xdata") {
            QTextCursor c(b->document());
            int q0;
            if (file == "body") {
                if (replace) c.select(QTextCursor::Document);
                else c.movePosition(QTextCursor::End);
                q0 = c.selectionStart();
            } else {
                const auto a = fsAddrOf(b);
                c.setPosition(a.first);
                c.setPosition(a.second, QTextCursor::KeepAnchor);
                q0 = a.first;
            }
            fsEditing = true;
            c.beginEditBlock();
            c.insertText(text);
            c.endEditBlock();
            fsEditing = false;
            if (file != "body") fsAddr[b] = {q0 + int(text.size()), q0 + int(text.size())};
            return 0;
        }
        if (file == "addr") {
            QPair<int, int> r;
            QString why;
            if (!fsAddress(b, text, r, why)) return fsFail(-EINVAL, why);
            fsAddr[b] = r;
            return 0;
        }
        if (file == "event") {   // an X or L line written back: do what Weles would have done
            static const QRegularExpression back(R"(^([EFKM])([XxLl])(\d{1,9}) (\d{1,9}))");
            const auto m = back.match(line);
            if (!m.hasMatch()) return fsFail(-EINVAL, "event: expected the line read, e.g. MX12 20");
            const int len = b->document()->characterCount() - 1;
            const int q0 = qMin(m.captured(3).toInt(), len), q1 = qBound(q0, m.captured(4).toInt(), len);
            QTextCursor c(b->document());
            c.setPosition(q0);
            c.setPosition(q1, QTextCursor::KeepAnchor);
            b->setTextCursor(c);
            route(b, false);
            return 0;
        }
        if (file != "ctl") return -EACCES;
        if (line.isEmpty() || line == "mark" || line == "nomark" || line == "cleartag" || line == "menu" || line == "nomenu")
            return 0;
        if (line == "put") {
            if (b->path.isEmpty()) return fsFail(-EINVAL, "put: the window has no name (write name PATH first)");
            return save(b) ? 0 : fsFail(-EIO, "put: could not save " + b->path);
        }
        if (line == "get") {
            if (b->path.isEmpty()) return fsFail(-EINVAL, "get: the window has no name");
            QFile f(b->path);
            if (!f.open(QIODevice::ReadOnly)) return fsFail(-EIO, "get: " + f.errorString());
            const auto bytes = f.readAll();
            if (bytes.contains('\0') || !bytes.isValidUtf8()) return fsFail(-EILSEQ, "get: not UTF-8 text");
            fsEditing = true;
            reload(b, bytes);
            fsEditing = false;
            fsLog(b, "get");
            return 0;
        }
        if (line == "clean") { b->document()->setModified(false); return 0; }
        if (line == "dirty") { b->document()->setModified(true); return 0; }
        if (line == "show") { showBuffer(b); b->ensureCursorVisible(); return 0; }
        if (line == "undo") { b->undo(); return 0; }
        if (line == "redo") { b->redo(); return 0; }
        if (line == "del" || line == "delete") {
            if (line == "del" && b->document()->isModified())
                return fsFail(-EBUSY, "del: unsaved changes in " + winName(b) + " (put, or delete to drop them)");
            b->document()->setModified(false);
            closeTab(b);
            return 0;
        }
        if (line == "dot=addr") {
            const auto a = fsAddrOf(b);
            QTextCursor c(b->document());
            c.setPosition(a.first);
            c.setPosition(a.second, QTextCursor::KeepAnchor);
            b->setTextCursor(c);
            return 0;
        }
        if (line == "addr=dot") {
            const auto c = b->textCursor();
            fsAddr[b] = {c.selectionStart(), c.selectionEnd()};
            return 0;
        }
        if (line.startsWith("name ")) {
            const auto path = QDir::cleanPath(line.mid(5).trimmed());
            if (QFileInfo(path).isRelative()) return fsFail(-EINVAL, "name needs an absolute path");
            for (auto other : buffers())
                if (other != b && other->path == path) return fsFail(-EEXIST, "already open in window " + QString::number(winId(other)));
            if (!b->path.isEmpty()) watcher.removePath(b->path);
            b->path = path;
            b->newPath = !QFileInfo::exists(path);
            b->detectLanguage();
            b->applyTheme(theme, fontSize(), syntaxTheme, editorFontFamily);
            applyConvention(b);
            b->document()->setModified(true);
            title(b);
            refresh();
            return 0;
        }
        return fsFail(-EINVAL, "unknown ctl command: " + line);
    }
    void fsMakeCurrent() {
        if (!fileServer) return;
        const auto link = QFile::encodeName(fsBase + "/current"), tmp = link + ".new";
        ::unlink(tmp.constData());
        if (::symlink(QByteArray::number(getpid()).constData(), tmp.constData()) == 0) ::rename(tmp.constData(), link.constData());
    }
    void startFileServer() {
        if (fileServer || !settings.value("zoria/fileServer", settings.value("zaiac/fileServer", true)).toBool() || qEnvironmentVariableIsSet("WELES_NO_FS")) return;
        const auto runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
        if (runtime.isEmpty()) return;
        fsBase = runtime + "/weles";
        QDir().mkpath(fsBase);
        ::chmod(QFile::encodeName(fsBase).constData(), 0700);
        for (const auto &name : QDir(fsBase).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {   // instances that died
            bool number = false;
            const int pid = name.toInt(&number);
            if (number && pid != getpid() && ::kill(pid, 0) != 0 && errno == ESRCH) {
                const auto dir = fsBase + "/" + name;
                if (::rmdir(QFile::encodeName(dir).constData()) != 0)
                    QProcess::execute("fusermount3", {"-uz", dir}), ::rmdir(QFile::encodeName(dir).constData());
            }
        }
        welesfs::Host host;
        host.ids = [this] {
            std::vector<int> ids;
            for (auto b : buffers()) ids.push_back(winId(b));
            return ids;
        };
        host.read = [this](int id, const std::string &file, QByteArray &out, int &err) { return fsRead(id, file, out, err); };
        host.write = [this](int id, const std::string &file, const QByteArray &data, bool replace) {
            return fsWrite(id, file, data, replace);
        };
        host.newWindow = [this] {
            auto b = openFile();
            return b ? winId(b) : -EIO;
        };
        fileServer = std::make_unique<welesfs::Server>(this, host);
        const auto dir = fsBase + "/" + QString::number(getpid());
        if (const auto why = fileServer->start(QFile::encodeName(dir).toStdString()); !why.empty()) {
            fileServer.reset();
            fprintf(stderr, "weles: windows as files unavailable: %s\n", why.c_str());
            return;
        }
        qputenv("WELES_FS", QFile::encodeName(dir));   // programs started from here find this instance
        if (current()) qputenv("winid", QByteArray::number(winId(current())));
        fsMakeCurrent();
    }
    void stopFileServer() {
        if (!fileServer) return;
        fileServer.reset();
        const auto link = QFile::encodeName(fsBase + "/current");
        char target[32] = {};
        if (::readlink(link.constData(), target, sizeof target - 1) > 0 && QByteArray(target) == QByteArray::number(getpid()))
            ::unlink(link.constData());
        qunsetenv("WELES_FS");
    }
    void setFileServer(bool on) {
        settings.setValue("zoria/fileServer", on);
        if (on) startFileServer();
        else stopFileServer();
        message(on ? (fileServer ? "Windows as files at " + qEnvironmentVariable("WELES_FS") : QString("Windows as files unavailable"))
                   : QString("Windows as files off"));
    }
#endif

    // ---- files --------------------------------------------------------------------------------------------------
    void watch(const QString &path) {
        if (!path.isEmpty() && QFileInfo::exists(path) && !watcher.files().contains(path))
            watcher.addPath(path);
    }
    void changedOnDisk(const QString &path) {
        for (auto b : buffers()) {
            if (b->path != path)
                continue;
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly))
                continue;   // deleted or moved: the buffer keeps its text, saving recreates the file
            const auto bytes = f.readAll();
            watch(path);
            if (bytes == b->original)
                continue;
            if (b->document()->isModified()) {
                message(QFileInfo(path).fileName() + " changed on disk — saving will ask before overwriting");
                continue;
            }
            reload(b, bytes);
            message("Reloaded " + QFileInfo(path).fileName() + " (changed on disk)");
        }
    }
    static QString decode(const QByteArray &bytes) {
        auto body = bytes.startsWith(QByteArray::fromHex("efbbbf")) ? bytes.mid(3) : bytes;
        auto text = QString::fromUtf8(body);
        text.replace("\r\n", "\n");
        return text;
    }
    void reload(Buffer *b, const QByteArray &bytes) {
        if (bytes.contains('\0') || !bytes.isValidUtf8())
            return;
        const int pos = b->textCursor().position(), scroll = b->verticalScrollBar()->value();
        QTextCursor c(b->document());
        c.beginEditBlock();
        c.select(QTextCursor::Document);
        c.insertText(decode(bytes));
        c.endEditBlock();
        b->original = bytes;
        b->crlf = bytes.contains("\r\n");
        b->document()->setModified(false);
        b->markSaved();
        c.setPosition(qMin(pos, b->document()->characterCount() - 1));
        b->setTextCursor(c);
        b->verticalScrollBar()->setValue(scroll);
        refreshGit(b);
        sync(b);
    }
    bool save(Buffer *b, bool as = false) {
        b = b->file();
        auto path = b->path;
        if (path.isEmpty() || as) {
            path = QFileDialog::getSaveFileName(this, "Save as", path.isEmpty() ? root : path);
            if (path.isEmpty())
                return false;
            if (QFileInfo::exists(path))
                path = QFileInfo(path).canonicalFilePath();
            for (auto other : buffers())
                if (other != b && other->path == path) {
                    message("Already open in another tab");
                    return false;
                }
        }
        if (path == b->path && (!b->newPath || QFileInfo::exists(path))) {
            QFile old(path);
            if (b->newPath || !old.open(QIODevice::ReadOnly) || old.size() != b->original.size() ||
                old.readAll() != b->original) {
                if (prompt->choose("Overwrite " + QFileInfo(path).fileName() + "?",
                                   "The file changed or disappeared on disk since it was opened.",
                                   {"Overwrite", "Cancel"}, true) != 0)
                    return false;
            }
        }
        const auto project = weles::projectOf(path);
        if (path == b->path && project != b->project) applyConvention(b);
        const auto said = tidy(b, project, project.trim.value_or(trimOnSave));
        QString unformatted;
        if (formatOnSave && conventionOf(b)) formatByConvention(b, unformatted);
        else if (formatOnSave)
            if (auto lsp = lspOf(b); lsp && lsp->running() && lsp->can("documentFormattingProvider")) {
                sync(b);
                lsp->format(b->uri(), b->indentWidth, !b->useTabs);
            }
        auto bytes = b->bytes();
        QSaveFile out(path);
        if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() || !out.commit()) {
            prompt->choose("Could not save " + QFileInfo(path).fileName(), out.errorString(), {"OK"});
            return false;
        }
        if (path != b->path) {
            if (auto lsp = lspOf(b))
                lsp->closeFile(b->uri());
            watcher.removePath(b->path);
            b->path = path;
            b->setErrors({});
            b->detectLanguage();
            b->applyTheme(theme, fontSize(), syntaxTheme, editorFontFamily);
            applyConvention(b);
            updateProblems();
            remember(path);
        }
        b->newPath = false;
        b->original = bytes;
        b->document()->setModified(false);
        b->markSaved();
        watch(path);
        refresh();
        sync(b);
        refreshGit(b);
        if (commits->isVisible()) refreshChanges();
#ifdef WELES_ZORIA
        fsLog(b, "put");
#endif
        if (QFileInfo(path).fileName() == ".editorconfig")
            for (auto other : buffers()) followProject(other);
        if (!unformatted.isEmpty()) message("Saved · " + unformatted);
        else message(said.isEmpty() ? "Saved " + path : "Saved · " + said);
        if (b == practiceTab) steps->tick(weles::FirstSteps::Save);
        if (runnable(b) && !hints->done("run")) hints->offer("run", "Run this file with");
        else hints->offer("commands", "Saved. Find any command by name with");
        return true;
    }
    void saveAll() {
        int n = 0;
        for (auto b : buffers())
            if (b->document()->isModified() && !b->path.isEmpty())
                n += save(b);
        message(QString("Saved %1 file%2").arg(n).arg(n == 1 ? "" : "s"));
    }
    bool confirm(Buffer *b) {
        if (!b->document()->isModified())
            return true;
        bring(b);
        const int answer = prompt->choose(
            "Save changes to " + QFileInfo(b->path.isEmpty() ? "Untitled" : b->path).fileName() + "?",
            "Your changes are lost if you don't save them.", {"Save", "Don't Save", "Cancel"});
        return answer == 1 || (answer == 0 && save(b));
    }
    void closeEvent(QCloseEvent *e) override {
        for (auto b : buffers())
            if (!confirm(b)) {
                e->ignore();
                return;
            }
        saveSession();
        recovery.stop();
        e->accept();
    }
    void closeTab(int i) { if (auto b = at(i)) closeTab(b); }
    void closeTab(Buffer *b) {
        auto side = sideOf(b);
        if (!side) return;
        if (b->of) {                      // the second view: the file stays open in the first
            b->part();
            dropPage(side, b);
            return sidesChanged();
        }
        if (auto t = b->twin) {           // the first: it takes the place of the second
            auto there = sideOf(t);
            const auto c = t->textCursor();
            const int anchor = c.anchor(), position = c.position(), scroll = t->verticalScrollBar()->value(), index = there->indexOf(t);
            const bool shown = there->currentWidget() == t;
            const auto shut = t->foldedLines();
            t->part();
            {
                const QScopedValueRollback quiet(moving, true);
                side->removeTab(side->indexOf(b));
                addPage(there, b, index);
                dropPage(there, t);
                if (shown) there->setCurrentWidget(b);
            }
            b->unfoldAll();
            b->foldLines(shut);
            QTextCursor to(b->document());
            to.setPosition(anchor);
            to.setPosition(position, QTextCursor::KeepAnchor);
            b->setTextCursor(to);
            b->verticalScrollBar()->setValue(scroll);
            title(b);
            return sidesChanged();
        }
        if (!confirm(b))
            return;
        side = sideOf(b);
        b->debounce.stop();
        recovery.forget(b);
        if (auto lsp = lspOf(b))
            lsp->closeFile(b->uri());
        if (!b->path.isEmpty()) {
            watcher.removePath(b->path);
            settings.setValue("cursor/" + b->path, b->textCursor().position());
            saveFolds(b);
        }
        if (themeDocument(b)) previewLookTimer.start();
#ifdef WELES_ZORIA
        fsLog(b, "del");
        if (fileServer) fileServer->closed(winId(b));
        fsAddr.remove(b);
#endif
        dropPage(side, b);
        updateProblems();
        sidesChanged();
        if (views().isEmpty()) {
            welcomeDismissed = false;
            openFile();
        }
        updateWelcome();
    }
    void dropPage(QTabWidget *side, Buffer *b) {
        side->removeTab(side->indexOf(b));
        b->hide();
        b->deleteLater();
    }

    // ---- two sides ------------------------------------------------------------------------------------------------
    bool moving = false;                        // pages change places: the side being worked in does not follow them
    QList<std::function<void()>> pageHooks;     // for when another file comes to the front
    QLabel *dropSide = nullptr, *resting = nullptr;
    QPointer<Buffer> dragged;
    QTabWidget *sideOf(const Buffer *b) const {
        for (auto side : {left, right})
            if (b && side->indexOf(const_cast<Buffer *>(b)) >= 0) return side;
        return nullptr;
    }
    bool split() const { return right->count(); }
    void onPage(const std::function<void()> &f) { pageHooks << f; }
    void pageChanged() {
        const auto hooks = pageHooks;
        for (const auto &f : hooks) f();
    }
    // the file's view on the side being worked in, else the one on the other
    Buffer *bring(Buffer *b) {
        b = b->file();
        if (b->twin && sideOf(b->twin) == tabs) b = b->twin;
        auto side = sideOf(b);
        if (!side) return b;
        if (side->currentWidget() != b) {
            const QScopedValueRollback quiet(moving, side != tabs || moving);
            side->setCurrentWidget(b);
        }
        activate(side);
        return b;
    }
    void activate(QTabWidget *side) {
        if (side == tabs || !side->count()) return;
        tabs = side;
        markSides();
        pageChanged();
    }
    void markSides() {
        for (auto side : {left, right}) {
            const bool on = split() && side == tabs;
            if (side->property("worked").toBool() == on) continue;
            side->setProperty("worked", on);
            side->tabBar()->style()->unpolish(side->tabBar());
            side->tabBar()->style()->polish(side->tabBar());
            side->tabBar()->update();
        }
        if (trail) positionTrail();
    }
    // after a page came or went: an empty side is no side
    void sidesChanged() {
        if (!left->count() && right->count()) {
            const QScopedValueRollback quiet(moving, true);
            auto front = static_cast<Buffer *>(right->currentWidget());
            while (right->count()) movePage(static_cast<Buffer *>(right->widget(0)), left);
            left->setCurrentWidget(front);
        }
        const bool was = right->isVisibleTo(sides);
        right->setVisible(split());
        if (split() && !was) evenSides();
        if (!tabs->count()) tabs = left;
        markSides();
        if (current()) pageChanged();
    }
    void evenSides() { sides->setSizes({qMax(2, sides->width()) / 2, qMax(2, sides->width()) / 2}); }
    void movePage(Buffer *b, QTabWidget *to) {
        auto from = sideOf(b);
        from->removeTab(from->indexOf(b));
        addPage(to, b);
        title(b);
    }
    void addPage(QTabWidget *side, Buffer *b, int index = -1) {
        const int at = side->insertTab(index < 0 ? side->count() : index, b, "");
        auto close = new QToolButton;
        close->setObjectName("closeDocument");
        close->setText("×");
        close->setFixedSize(18,18);
        close->setToolTip("Close tab (Ctrl+W)");
        close->setFocusPolicy(Qt::NoFocus);
        connect(close, &QToolButton::clicked, b, [this,b]{ closeTab(b); });
        side->tabBar()->setTabButton(at, QTabBar::RightSide, close);
    }
    QTabWidget *otherSide() const { return tabs == left ? right : left; }
    // Ctrl+\: this file on the other side as well
    void splitEditor() {
        auto b = current();
        if (!b) return;
        if (center->currentWidget() == welcome) leaveWelcome();
        auto to = otherSide();
        auto first = b->file();
        auto there = first->twin ? (b == first ? first->twin : first) : nullptr;
        if (!there) {
            there = new Buffer;
            dress(there);
            there->beTwinOf(first);
            attachVi(there);
#ifdef WELES_ZORIA
            there->setProperty("welesId", first->property("welesId"));
#endif
            const QScopedValueRollback quiet(moving, true);
            addPage(to, there);
            there->foldLines(b->foldedLines());
            there->setTextCursor([&] { auto c = QTextCursor(there->document()); c.setPosition(b->textCursor().position()); return c; }());
            title(first);
        }
        {
            const QScopedValueRollback quiet(moving, true);
            to->setCurrentWidget(there);
            sidesChanged();
        }
        activate(to);
        there->setFocus();
        QTimer::singleShot(0, there, [there] { there->centerCursor(); });
    }
    // a tab to the other side; the only one there is stays, and is shown on both
    void moveAcross(Buffer *b) {
        auto from = sideOf(b);
        if (!from) return;
        auto to = from == left ? right : left;
        activate(from);
        from->setCurrentWidget(b);
        if (!split() && from->count() == 1) return splitEditor();
        if (b->file()->twin) {            // it is there already
            auto first = b->file();
            closeTab(b);
            return void(bring(first));
        }
        {
            const QScopedValueRollback quiet(moving, true);
            movePage(b, to);
            to->setCurrentWidget(b);
            sidesChanged();
        }
        bring(b);
        current()->setFocus();
    }
    // the right side's tabs go to the left one
    void joinSides() {
        if (!split()) return;
        QPointer<Buffer> front = current()->file();
        {
            const QScopedValueRollback quiet(moving, true);
            while (right->count()) {
                auto b = static_cast<Buffer *>(right->widget(0));
                b->file()->twin ? closeTab(b) : movePage(b, left);
            }
        }
        tabs = left;
        sidesChanged();
        if (front) bring(front);
        if (current()) current()->setFocus();
    }
    // a tab pulled down out of its row: where it would go lights up
    QRect dropArea(QPoint global) const {
        const auto from = sideOf(dragged);
        if (!from) return {};
        const auto at = sides->mapFromGlobal(global);
        const int top = from->tabBar()->height();
        if (at.y() < top + 16 || at.y() > sides->height() || at.x() < 0 || at.x() > sides->width()) return {};
        const QRect area = split() ? (from == left ? right : left)->geometry()
                                   : QRect(sides->width() / 2, 0, sides->width() - sides->width() / 2, sides->height());
        return area.contains(at) ? area.adjusted(0, top, 0, 0) : QRect();
    }
    bool dragTab(QTabBar *bar, QEvent *e) {
        auto m = static_cast<QMouseEvent *>(e);
        auto side = bar == left->tabBar() ? left : right;
        if (e->type() == QEvent::MouseButtonPress) {
            dragged = m->button() == Qt::LeftButton ? static_cast<Buffer *>(side->widget(bar->tabAt(m->position().toPoint()))) : nullptr;
        } else if (e->type() == QEvent::MouseMove && dragged) {
            const auto area = dropArea(m->globalPosition().toPoint());
            dropSide->setVisible(area.isValid());
            if (area.isValid()) {
                dropSide->setGeometry(QRect(sides->mapTo(this, area.topLeft()), area.size()));
                dropSide->raise();
            }
        } else if (e->type() == QEvent::MouseButtonRelease && dragged) {
            const bool drop = dropSide->isVisible();
            dropSide->hide();
            if (drop) QTimer::singleShot(0, this, [this, b = QPointer<Buffer>(dragged)] { if (b) moveAcross(b); });   // the row finishes its own drag first
            dragged = nullptr;
        }
        return false;
    }
    void prepareSide(QTabWidget *side) {
        side->setObjectName("documents");
        side->setMinimumWidth(180);
        side->setMovable(true);
        side->setDocumentMode(true);
        side->tabBar()->setDrawBase(false);
        side->setElideMode(Qt::ElideMiddle);
        side->tabBar()->setExpanding(false);
        side->tabBar()->setContextMenuPolicy(Qt::CustomContextMenu);
        side->tabBar()->installEventFilter(this);
        connect(side, &QTabWidget::currentChanged, this, [this, side] { if (side == tabs && !moving) pageChanged(); });
        connect(side->tabBar(), &QTabBar::tabBarClicked, this, [this, side](int i) {
            if (i < 0 || side == tabs) return;
            {
                const QScopedValueRollback quiet(moving, true);
                side->setCurrentIndex(i);
            }
            activate(side);
        });
        connect(side->tabBar(), &QTabBar::customContextMenuRequested, this, [this, side](const QPoint &p) {
            const int i = side->tabBar()->tabAt(p);
            if (i < 0)
                return;
            activate(side);
            auto b = at(i);
            QMenu menu(this);
            menu.addAction("Close", this, [this, b] { closeTab(b); });
            menu.addAction("Close Others", this, [this, b] { closeOthers(tabs->indexOf(b)); });
            menu.addAction("Close to the Right", this, [this, b] { closeOthers(tabs->indexOf(b), true); });
            menu.addSeparator();
            menu.addAction("Move to the Other Side", this, [this, b] { moveAcross(b); });
            menu.addSeparator();
            menu.addAction("Copy Path", this, [b] { QApplication::clipboard()->setText(b->path); })->setEnabled(!b->path.isEmpty());
            menu.addAction("Reveal in Sidebar", this, [this, b] { revealInSidebar(b); })->setEnabled(!b->path.isEmpty());
            menu.exec(side->tabBar()->mapToGlobal(p));
        });
    }
    void closeOthers(int keep, bool rightOnly = false) {
        auto keepBuffer = at(keep);
        for (int i = tabs->count() - 1; i >= 0; --i)
            if (at(i) != keepBuffer && (!rightOnly || i > tabs->indexOf(keepBuffer)))
                closeTab(i);
    }
    void remember(const QString &path) {
        auto recent = settings.value("recentFiles").toStringList();
        recent.removeAll(path);
        recent.prepend(path);
        settings.setValue("recentFiles", recent.mid(0, 30));
    }
    void openUrls(const QList<QUrl> &urls) {
        for (const auto &url : urls) {
            if (!url.isLocalFile())
                continue;
            const auto path = url.toLocalFile();
            if (QFileInfo(path).isDir())
                setRoot(path);
            else
                openFile(path);
        }
    }

    // ---- sidebar ------------------------------------------------------------------------------------------------
    QString treePath(const QModelIndex &index) const { return index.isValid() ? fsModel->filePath(index) : root; }
    void treeMenu(const QPoint &pos) {
        const auto index = tree->indexAt(pos);
        const auto path = treePath(index);
        const QFileInfo info(path);
        const auto dir = info.isDir() ? path : info.absolutePath();
        QMenu menu(this);
        menu.addAction("New File…", this, [this, dir] {
            auto name = prompt->text("New file", "In " + QDir(root).relativeFilePath(dir) + "/", {}, "name.ext  ·  folder/name.ext works too", "Create");
            if (name.trimmed().isEmpty())
                return;
            const auto target = QDir(dir).absoluteFilePath(name.trimmed());
            QDir().mkpath(QFileInfo(target).absolutePath());
            QFile f(target);
            if (QFileInfo::exists(target) || !f.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
                message("Cannot create " + target);
                return;
            }
            f.close();
            openFile(target);
        });
        menu.addAction("New Folder…", this, [this, dir] {
            auto name = prompt->text("New folder", "In " + QDir(root).relativeFilePath(dir) + "/", {}, "Name", "Create");
            if (!name.trimmed().isEmpty() && !QDir(dir).mkpath(name.trimmed()))
                message("Cannot create folder");
        });
        if (index.isValid()) {
            menu.addSeparator();
            menu.addAction("Rename…", this, [this, path] {
                const QFileInfo info(path);
                auto name = prompt->text("Rename", {}, info.fileName(), {}, "Rename");
                if (name.trimmed().isEmpty() || name == info.fileName())
                    return;
                const auto target = info.absoluteDir().absoluteFilePath(name.trimmed());
                if (QFileInfo::exists(target) || !QDir().rename(path, target)) {
                    message("Cannot rename to " + name);
                    return;
                }
                for (auto b : buffers())
                    if (b->path == path || b->path.startsWith(path + "/")) {
                        if (auto lsp = lspOf(b))
                            lsp->closeFile(b->uri());
                        watcher.removePath(b->path);
                        b->path = target + b->path.mid(path.size());
                        b->detectLanguage();
                        b->applyTheme(theme, fontSize(), syntaxTheme, editorFontFamily);
                        applyConvention(b);
                        watch(b->path);
                        title(b);
                        sync(b);
                    }
                files.clear();
                indexFolder();
            });
            menu.addAction("Move to Trash", this, [this, path] {
                if (prompt->choose("Move " + QFileInfo(path).fileName() + " to the trash?",
                                   "You can restore it from the trash.", {"Move to Trash", "Cancel"}, true) != 0)
                    return;
                if (!QFile::moveToTrash(path)) {
                    message("Cannot move to trash");
                    return;
                }
                for (auto b : buffers())
                    if (b->path == path || b->path.startsWith(path + "/"))
                        b->newPath = true;
                files.clear();
                indexFolder();
            });
            menu.addSeparator();
            menu.addAction("Copy Path", this, [path] { QApplication::clipboard()->setText(path); });
            menu.addAction("Copy Relative Path", this,
                           [this, path] { QApplication::clipboard()->setText(QDir(root).relativeFilePath(path)); });
        }
        menu.addAction("Open in File Manager", this,
                       [dir] { QDesktopServices::openUrl(QUrl::fromLocalFile(dir)); });
        menu.exec(tree->viewport()->mapToGlobal(pos));
    }
    void setRoot(const QString &path, bool reveal = true) {
        const QFileInfo info(path);
        if (!info.isDir())
            return;
        root = info.canonicalFilePath();
        loadTasks();
        projectPages->setCurrentIndex(0);
        updateTrail();
        fsModel->setRootPath(root);
        tree->setRootIndex(fsModel->index(root));
        sidebarTitle->setText(QFileInfo(root).fileName().toUpper());
        sidebarTitle->setToolTip(root);
        if (reveal)
            setSidebar(true);
        files.clear();
        indexFolder();
        refreshBranch();
        refreshHistory();
        auto recent = settings.value("recentFolders").toStringList();
        recent.removeAll(root);
        recent.prepend(root);
        settings.setValue("recentFolders", recent.mid(0, 15));
        if (current())
            title(current());
    }
    void setSidebar(bool on) {
        const bool opening = on && sidebar->isHidden();
        sidebar->setVisible(on);
        if (opening && projectPages->currentIndex()==2) refreshHistory();
        if (on && projectPages->currentIndex()==1) refreshTodos();
        sidebarAction->setChecked(on);
        if (on && outer->sizes().value(1) < 80)
            outer->setSizes({width() - 240, 240});
    }
    void revealInSidebar(Buffer *b) {
        if (b->path.isEmpty())
            return;
        if (root.isEmpty() || !b->path.startsWith(root + "/"))
            setRoot(QFileInfo(b->path).absolutePath());
        projectPages->setCurrentIndex(0);
        setSidebar(true);
        auto index = fsModel->index(b->path);
        tree->scrollTo(index);
        tree->setCurrentIndex(index);
    }

    // ---- markdown preview ---------------------------------------------------------------------------------------
    void updatePreview() {
        auto b = current();
        if (!preview->isVisible() || !b)
            return;
        if (b->lang != "markdown") {
            preview->setMarkdown("*Markdown preview — open a `.md` file.*");
            return;
        }
        auto bar = preview->verticalScrollBar();
        const double ratio = bar->maximum() ? double(bar->value()) / bar->maximum() : 0;
        preview->document()->setBaseUrl(QUrl::fromLocalFile(QFileInfo(b->path).absolutePath() + "/"));
        preview->setMarkdown(b->toPlainText());
        bar->setValue(int(ratio * bar->maximum()));
    }

    // ---- palette lists ------------------------------------------------------------------------------------------
    QList<Palette::Item> commandItems() {
        QList<Palette::Item> list;
        for (auto a : commands) {
            if (!a->isEnabled())
                continue;
            auto label = a->property("menu").toString() + ": " + QString(a->text()).remove('&');
            if (a->isCheckable())
                label += a->isChecked() ? "  ✓" : "";
            list.append({label, shortcutText(a), [a] { a->trigger(); }, {}});
        }
        return list;
    }
    QList<Palette::Item> fileItems() {
        QList<Palette::Item> list;
        QSet<QString> seen;
        auto add = [&](const QString &abs) {
            if (seen.contains(abs))
                return;
            seen.insert(abs);
            const auto rel = !root.isEmpty() && abs.startsWith(root + "/") ? abs.mid(root.size() + 1) : abs;
            const QFileInfo info(rel);
            list.append({info.fileName(), info.path() == "." ? QString() : info.path(),
                         [this, abs] {
                             pushSpot();
                             openFile(abs);
                         },
                         rel});
        };
        for (const auto &path : settings.value("recentFiles").toStringList())
            if (QFileInfo::exists(path) && (root.isEmpty() || path.startsWith(root + "/")))
                add(path);
        if (files.isEmpty())
            indexFolder();
        for (const auto &rel : files)
            add(root + "/" + rel);
        return list;
    }
    void pickRecentFolder() {
        QList<Palette::Item> list;
        for (const auto &path : settings.value("recentFolders").toStringList())
            if (QFileInfo(path).isDir())
                list.append({QFileInfo(path).fileName(), path, [this, path] { setRoot(path); }, path});
        for (const auto &path : settings.value("recentFiles").toStringList())
            if (QFileInfo::exists(path))
                list.append({QFileInfo(path).fileName(), path, [this, path] { openFile(path); }, path});
        if (list.isEmpty()) {
            message("Nothing opened yet");
            return;
        }
        palette->open("", list, "Open recent folder or file");
    }
    void pickSyntaxTheme() {
#ifdef WELES_SYNTAX
        QList<Palette::Item> list;
        list.append({"Follow the theme", settings.value("syntaxTheme").toString().isEmpty() ? "current" : "", [this] { setSyntaxTheme({}); }, {}});
        auto themes = definitions().themes();
        std::sort(themes.begin(), themes.end(), [](auto &a, auto &b) { return a.name() < b.name(); });
        for (const auto &t : themes) {
            const auto name = t.name();
            list.append({name, name == syntaxTheme ? "current" : (qGray(t.editorColor(KSyntaxHighlighting::Theme::BackgroundColor)) < 128 ? "dark" : "light"),
                         [this, name] { setSyntaxTheme(name); }, {}});
        }
        palette->open("", list, "Syntax theme");
#else
        message("Weles was built without KSyntaxHighlighting");
#endif
    }
    void setSyntaxTheme(const QString &name) {
        ++themeRevision;
        syntaxTheme = name.isEmpty() ? lookSyntax() : name;
        settings.setValue("syntaxTheme", name);
        for (auto b : views())
            b->applyTheme(theme, fontSize(), syntaxTheme, editorFontFamily);
        if (settingsDialog) settingsDialog->refreshValues();
    }
    static QString languageOf(const QString &definition) {   // a highlighting definition's name as a language id
        static const QHash<QString, QString> other{{"C++", "cpp"}, {"Bash", "shellscript"}, {"Zsh", "shellscript"}, {"ISO C++", "cpp"}, {"ANSI C89", "c"}};
        return other.value(definition, definition.toLower().replace(' ', '-'));
    }
    void pickLanguage() {
#ifdef WELES_SYNTAX
        QList<Palette::Item> list;
        auto b = current()->file();
        list.append({"Auto-detect", "", [this, b] {
                         b->syntaxName.clear();
                         b->detectLanguage();
                         b->rehighlightDefinition();
                         applyConvention(b);
                         refresh();
                     }, {}});
        auto defs = definitions().definitions();
        for (const auto &d : defs) {
            if (d.isHidden())
                continue;
            const auto name = d.name();
            list.append({name, d.section(), [this, b, name] {
                             b->syntaxName = name;
                             if (b->lang.isEmpty() || b->lang == "plaintext")
                                 b->lang = languageOf(name);
                             b->rehighlightDefinition();
                             applyConvention(b);
                             refresh();
                         }, {}});
        }
        palette->open("", list, "Language mode");
#else
        message("Weles was built without KSyntaxHighlighting");
#endif
    }
    void pickIndent() {
        auto b = current()->file();
        auto set = [this, b](bool tabs, int width) {
            b->useTabs = tabs;
            b->indentWidth = width;
            b->tabWidth = 0;
            b->showTabs();
            b->refreshGutter();
            refresh();
        };
        QList<Palette::Item> list{{"Indent with Spaces: 2", "", [set] { set(false, 2); }, {}},
                     {"Indent with Spaces: 4", "", [set] { set(false, 4); }, {}},
                     {"Indent with Spaces: 8", "", [set] { set(false, 8); }, {}},
                     {"Indent with Tabs (width 4)", "", [set] { set(true, 4); }, {}},
                     {"Indent with Tabs (width 8)", "", [set] { set(true, 8); }, {}},
                     {"Detect from Content", "", [this, b] {
                          b->detectIndent();
                          b->refreshGutter();
                          refresh();
                      }, {}}};
        if (b->project.indents())
            list.prepend({"As .editorconfig says", QDir::toNativeSeparators(b->project.files.value(0)), [this, b] {
                              applyConvention(b, true);
                              refresh();
                          }, {}});
        palette->open("", list, "Indentation");
    }

    // ---- session ------------------------------------------------------------------------------------------------
    static QString pathOf(const QTabWidget *side) { auto b = static_cast<Buffer *>(side->currentWidget()); return b ? b->path : QString(); }
    void restoreSides() {
        const auto other = settings.value("session/right").toStringList(), twice = settings.value("session/both").toStringList(),
                   fronts = settings.value("session/fronts").toStringList();
        for (const auto &path : other)
            for (auto b : buffers())
                if (b->path == path && sideOf(b) == left) {
                    if (twice.contains(path)) {
                        activate(left);
                        left->setCurrentWidget(b);
                        splitEditor();
                        current()->unfoldAll();
                        restoreFolds(current(), "foldsBeside/");
                    } else if (left->count() > 1) moveAcross(b);
                }
        if (!split()) return;
        sides->restoreState(settings.value("session/sides").toByteArray());
        for (auto side : {left, right})
            for (int i = 0; i < side->count(); ++i)
                if (static_cast<Buffer *>(side->widget(i))->path == fronts.value(side == right)) {
                    const QScopedValueRollback quiet(moving, side != tabs);
                    side->setCurrentIndex(i);
                }
        activate(settings.value("session/inRight").toBool() ? right : left);
    }
    void saveSession() {
        QStringList open;
        for (auto b : buffers())
            if (!b->path.isEmpty() && !b->newPath) {
                open << b->path;
                settings.setValue("cursor/" + b->path, b->textCursor().position());
                saveFolds(b);
                if (b->twin) saveFolds(b->twin, "foldsBeside/");
            }
        settings.setValue("session/files", open);
        QStringList other;
        for (int i = 0; i < right->count(); ++i)
            if (auto b = static_cast<Buffer *>(right->widget(i)); !b->path.isEmpty() && !b->newPath) other << b->path;
        settings.setValue("session/right", other);
        settings.setValue("session/both", [&] { QStringList l; for (auto b : buffers()) if (b->twin && !b->path.isEmpty()) l << b->path; return l; }());
        settings.setValue("session/inRight", tabs == right);
        settings.setValue("session/fronts", QStringList{pathOf(left), pathOf(right)});
        settings.setValue("session/sides", sides->saveState());
        settings.setValue("session/current", current() ? current()->path : QString());
        settings.setValue("session/root", root);
        settings.setValue("geometry", saveGeometry());
        settings.setValue("outerRight", outer->saveState());
        settings.setValue("column", column->saveState());
        settings.setValue("sidebar", !sidebar->isHidden());
        settings.setValue("zoom", zoom);
        settings.setValue("wrap", wrapAction->isChecked());
        settings.setValue("whitespace", whitespaceAction->isChecked());
        settings.setValue("guides", guidesAction->isChecked());
        settings.setValue("ruler", rulerAction->isChecked());
        settings.setValue("rulerColumn", rulerColumn);
        settings.setValue("autoPairs", pairsAction->isChecked());
        settings.setValue("ui/zoriaPanel", zoriaPanelEnabled);
        settings.setValue("ui/showTrail", showTrailEnabled);
        settings.setValue("ui/showStatusBar", showStatusBarEnabled);
    }

    void setZoriaPanel(bool on) {
        zoriaPanelEnabled = on;
        settings.setValue("ui/zoriaPanel", on);
        if (zoriaPanelAction && zoriaPanelAction->isChecked() != on) {
            QSignalBlocker block(zoriaPanelAction);
            zoriaPanelAction->setChecked(on);
        }
        shellButton->setVisible(on);
        if (menus.contains("ZORIA")) {
            menus["ZORIA"]->menuAction()->setVisible(on);
            for (auto a : menus["ZORIA"]->actions())
                a->setEnabled(on);
        }
        if (on)
            desktopStatus();
        if (settingsDialog)
            settingsDialog->refreshValues();
    }

    void setShowTrail(bool on) {
        showTrailEnabled = on;
        settings.setValue("ui/showTrail", on);
        if (trail) {
            trail->setVisible(on);
            positionTrail();
        }
        if (settingsDialog)
            settingsDialog->refreshValues();
    }

    void setShowStatusBar(bool on) {
        showStatusBarEnabled = on;
        settings.setValue("ui/showStatusBar", on);
        statusBar()->setVisible(on && center->currentWidget() != welcome);
        if (settingsDialog)
            settingsDialog->refreshValues();
    }

    void setAiEnabled(bool on) {
        if (!on) stopEdit();
        aiEnabled = on;
        settings.setValue("ai/enabled", on);
        if (aiTabIndex >= 0) {
            projectPages->setTabVisible(aiTabIndex, on);
            if (!on && projectPages->currentIndex() == aiTabIndex)
                projectPages->setCurrentIndex(0);
        }
        if (menus.contains("Assistant")) {
            menus["Assistant"]->menuAction()->setVisible(on);
            for (auto a : menus["Assistant"]->actions())
                a->setEnabled(on);
        }
        if (settingsDialog)
            settingsDialog->refreshValues();
    }

    void installWelesTui() {
        auto error = tapp::install("Weles TUI", {QCoreApplication::applicationFilePath(), "--tui"}, "zoria-weles");
        message(error.isEmpty() ? "Weles TUI added to launcher" : error);
    }

    void addTuiAppInteractive() {
        auto name = prompt->text("Launcher name", "Opens in its own terminal window.", {}, "Process monitor", "Next").trimmed();
        if (name.isEmpty()) return;
        auto cmd = prompt->text("Program and arguments", "Double-quote paths containing spaces. No shell expansion.", {}, "btop", "Next");
        if (cmd.trimmed().isEmpty()) return;
        auto icon = prompt->text("Icon name", "Use an icon from the system theme.", "utilities-terminal", {}, "Add");
        if (icon.isNull()) return;
        auto error = tapp::install(name, QProcess::splitCommand(cmd), icon.trimmed());
        message(error.isEmpty() ? name + " added to launcher" : error);
    }

    void openForgeAccount(bool gh) {
        WelesAccount dialog(this, gh, [this, gh](QString user) {
            if (gh) welcome->setLogin(user);
            if (settingsDialog) settingsDialog->refreshValues();
            message(user.isEmpty() ? "Signed out locally" : "Verified @" + user);
        });
        dialog.exec();
    }

    void openSettings(int category = -1) {
        if (!settingsDialog) {
            WelesSettingsDialog::Hooks hooks;
            hooks.settings = &settings;
            hooks.fontSize = [this] { return fontSize(); };
            hooks.look = [this] { return look; };
            hooks.looks = [this] {
                QList<WelesSettingsDialog::Choice> out;
                for (const auto &l : looks())
                    out.append({l.key, l.name});
                return out;
            };
            hooks.syntaxTheme = [this] { return syntaxTheme; };
            hooks.syntaxAvailable = [] {
#ifdef WELES_SYNTAX
                return true;
#else
                return false;
#endif
            };
            hooks.syntaxThemes = [] {
                QStringList out;
#ifdef WELES_SYNTAX
                auto themes = definitions().themes();
                std::sort(themes.begin(), themes.end(), [](auto &a, auto &b) { return a.name() < b.name(); });
                for (const auto &t : themes)
                    out << t.name();
#endif
                return out;
            };
            hooks.aiModelLabel = [this] { return aiPanel->ai->model.label(); };
            hooks.aiEffort = [this] { return aiPanel->ai->effort; };
            hooks.aiOllama = [this] { return aiPanel->ai->ollama; };
            hooks.hasPrimaryAiKey = [] { return Ai::hasSavedKey(); };
            hooks.shortcuts = [this] {
                QList<QPair<QString, QString>> out;
                for (auto a : commands) {
                    const auto sc = shortcutText(a);
                    if (!sc.isEmpty())
                        out.append({a->property("menu").toString() + " ▸ " + QString(a->text()).remove('&'), sc});
                }
                return out;
            };
            hooks.adjustZoom = [this](int d) { applyZoom(d); };
            hooks.setEditorFont = [this](const QString &fam) {
                editorFontFamily = fam;
                settings.setValue("editor/fontFamily", fam);
                for (auto b : views())
                    b->applyTheme(theme, fontSize(), syntaxTheme, editorFontFamily);
            };
            hooks.setDefaultIndent = [this](bool useTabs, int width) {
                defaultUseTabs = useTabs;
                defaultIndentWidth = width;
                settings.setValue("editor/useTabs", useTabs);
                settings.setValue("editor/indentWidth", width);
            };
            hooks.setAutoDetectIndent = [this](bool on) {
                autoDetectIndent = on;
                settings.setValue("editor/autoDetectIndent", on);
            };
            hooks.setFormatOnSave = [this](bool on) {
                formatOnSave = on;
                settings.setValue("editor/formatOnSave", on);
            };
            hooks.setTrimOnSave = [this](bool on) {
                trimOnSave = on;
                settings.setValue("editor/trimOnSave", on);
            };
            hooks.setAutoPairs = [this](bool on) {
                settings.setValue("autoPairs", on);
                if (pairsAction && pairsAction->isChecked() != on)
                    pairsAction->setChecked(on);
            };
            hooks.setVi = [this](bool on) {
                if (viAction && viAction->isChecked() != on)
                    viAction->setChecked(on);
            };
            hooks.setWrap = [this](bool on) {
                settings.setValue("wrap", on);
                if (wrapAction && wrapAction->isChecked() != on)
                    wrapAction->setChecked(on);
            };
            hooks.setWhitespace = [this](bool on) {
                settings.setValue("whitespace", on);
                if (whitespaceAction && whitespaceAction->isChecked() != on)
                    whitespaceAction->setChecked(on);
            };
            hooks.setGuides = [this](bool on) {
                settings.setValue("guides", on);
                if (guidesAction && guidesAction->isChecked() != on)
                    guidesAction->setChecked(on);
            };
            hooks.setRuler = [this](bool on, int col) {
                rulerColumn = qBound(40, col, 200);
                settings.setValue("ruler", on);
                settings.setValue("rulerColumn", rulerColumn);
                if (rulerAction && rulerAction->isChecked() != on) {
                    QSignalBlocker block(rulerAction);
                    rulerAction->setChecked(on);
                }
                rulerAction->setText(QString("Ruler at Column %1").arg(rulerColumn));
                for (auto b : buffers()) {
                    b->ruler = rulerFor(b);
                    b->refreshGutter();
                }
            };
            hooks.setHints = [this](bool on) { setHints(on); };
            hooks.styleLanguages = [] {
                return QList<WelesSettingsDialog::Choice>{{"c", "C"}, {"cpp", "C++"}, {"python", "Python"}, {"shellscript", "Shell"},
                                                          {"go", "Go"}, {"rust", "Rust"}, {"javascript", "JavaScript"}};
            };
            hooks.styles = [](const QString &lang) {
                QList<WelesSettingsDialog::Choice> out;
                for (const auto &c : weles::conventions())
                    if (c.language == lang) out.append({c.key, c.name});
                return out;
            };
            hooks.setStyle = [this](const QString &lang, const QString &key) { setConvention(lang, key); };
            hooks.setLook = [this](const QString &key) { setLook(key); };
            hooks.setSyntaxTheme = [this](const QString &name) { setSyntaxTheme(name); };
            hooks.createJsonTheme = [this] { createLook(); };
            hooks.openThemesFolder = [this] { QDesktopServices::openUrl(QUrl::fromLocalFile(themeDir)); };
            hooks.setShowTrail = [this](bool on) { setShowTrail(on); };
            hooks.setShowStatusBar = [this](bool on) { setShowStatusBar(on); };
            hooks.setZoriaPanel = [this](bool on) { setZoriaPanel(on); };
#ifdef WELES_ZORIA
            hooks.setFileServer = [this](bool on) { setFileServer(on); };
#endif
            hooks.setRestoreSession = [this](bool on) {
                restoreSessionEnabled = on;
                settings.setValue("session/restore", on);
            };
            hooks.setRecover = [this](bool on) {
                settings.setValue("session/recover", on);
                recovery.setEnabled(on, buffers());
            };
            hooks.setAutoGitRoot = [this](bool on) {
                autoGitRootEnabled = on;
                settings.setValue("workspace/autoGitRoot", on);
            };
            hooks.setShowHidden = [this](bool on) {
                settings.setValue("workspace/showHidden", on);
                if (hiddenAction && hiddenAction->isChecked() != on)
                    hiddenAction->setChecked(on);
            };
            hooks.setShowWelcome = [this](bool on) {
                welcomeEnabled = on;
                settings.setValue("welcome/enabled", on);
                updateWelcome();
            };
            hooks.setNickname = [this](const QString &name) {
                welcome->setNickname(name);
                message("Welcome name updated");
            };
            hooks.setGitHubLogin = [this](const QString &login) {
                welcome->setLogin(login);
                message(login.isEmpty() ? "Using local Git commits on Welcome page" : "Welcome GitHub handle: @" + login);
            };
            hooks.setWelcomeLocalOnly = [this](bool on) {
                settings.setValue("welcome/localOnly", on);
                welcome->setLogin(welcome->currentLogin());
            };
            hooks.setAiEnabled = [this](bool on) { setAiEnabled(on); };
            hooks.pickAiModel = [this] {
                pickAiModel();
                QTimer::singleShot(300, this, [this] { if (settingsDialog) settingsDialog->refreshValues(); });
            };
            hooks.setAiEffort = [this](const QString &lv) {
                aiPanel->ai->effort = lv;
                settings.setValue("ai/effort", lv);
            };
            hooks.setAiOllama = [this](QString url) {
                url = url.trimmed();
                while (url.endsWith('/')) url.chop(1);
                if (url.isEmpty()) url = "http://127.0.0.1:11434";
                aiPanel->ai->ollama = url;
                settings.setValue("ai/ollama", url);
                message("Local server: " + url);
            };
            hooks.editPrimaryAiKey = [this] { askClaudeKey(); };
            hooks.configureProvider = [this](const QString &prof, const QString &lbl) { configureProvider(prof, lbl); };
            hooks.removeProviderKey = [this](const QString &prof, const QString &lbl) {
                if (prompt->choose("Remove saved " + lbl + " key?", "Environment variables remain unchanged.", {"Remove", "Cancel"}, true) == 0)
                    message(welessecrets::save(prof, {}) ? "Key removed" : "No key removed · check system keyring");
            };
            hooks.openForgeAccount = [this](bool gh) { openForgeAccount(gh); };
            hooks.installWelesTui = [this] { installWelesTui(); };
            hooks.addTuiApp = [this] { addTuiAppInteractive(); };
            hooks.editKeys = [this] { editKeys(); };
            hooks.reloadKeys = [this] { loadKeys(true); };

            settingsDialog = new WelesSettingsDialog(std::move(hooks), this);
            settingsDialog->setAttribute(Qt::WA_DeleteOnClose);
            settingsDialog->setTheme(theme);
        }
        settingsDialog->refreshValues();
        if (category >= 0)
            settingsDialog->selectCategory(category);
        settingsDialog->show();
        settingsDialog->raise();
        settingsDialog->activateWindow();
    }

    // ---- scriptable shortcuts (weles_keys.hpp) -----------------------------------------------------------------
    QAction *commandNamed(const QString &name) const {
        const auto want = QString(name).remove('&').trimmed();
        for (auto a : commands) {
            const auto text = QString(a->text()).remove('&');
            if (text == want || a->property("menu").toString() + ": " + text == want) return a;
        }
        return nullptr;
    }
    // keys.json again: every command back to its own keys first, then the file's bindings on top
    void loadKeys(bool announce = false) {
        for (auto a : scriptActions) {
            commands.removeAll(a);
            removeAction(a);
            a->deleteLater();
        }
        scriptActions.clear();
        if (scriptsMenu) scriptsMenu->clear();
        for (auto a : commands) {
            if (!a->property("defaultKeys").isValid()) a->setProperty("defaultKeys", QVariant::fromValue(a->shortcuts()));
            a->setShortcuts(a->property("defaultKeys").value<QList<QKeySequence>>());
        }
        QStringList problems;
        QList<weleskeys::Binding> bindings;
        QFile f(weleskeys::path());
        if (f.open(QIODevice::ReadOnly)) bindings = weleskeys::parse(f.readAll(), &problems);
        auto take = [this](const QList<QKeySequence> &keys) {   // a key the file gives away leaves its old command
            for (auto a : commands) {
                auto mine = a->shortcuts();
                for (const auto &k : keys) mine.removeAll(k);
                if (mine.size() != a->shortcuts().size()) a->setShortcuts(mine);
            }
        };
        for (const auto &b : bindings) {
            if (!b.command.isEmpty()) {
                auto a = commandNamed(b.command);
                if (!a) { problems << "no command named " + b.command; continue; }
                take(b.keys);
                a->setShortcuts(b.keys);
                continue;
            }
            if (auto same = commandNamed(b.name); same && !scriptActions.contains(same))
                problems << b.name + " is also a command's name: in sequences it means the command (write Scripts: " + b.name + ")";
            take(b.keys);
            auto a = new QAction(b.name, this);
            a->setShortcuts(b.keys);
            a->setProperty("menu", "Scripts");
            a->setProperty("defaultKeys", QVariant::fromValue(b.keys));
            connect(a, &QAction::triggered, this, [this, b] { runBinding(b); });
            addAction(a);
            commands << a;
            scriptActions << a;
            if (scriptsMenu) scriptsMenu->addAction(a);
        }
        if (scriptsMenu) scriptsMenu->menuAction()->setVisible(!scriptActions.isEmpty());
        if (!problems.isEmpty()) message("Shortcuts: " + problems.join(" · "));
        else if (announce) message(QString("Shortcuts applied · %1 bindings").arg(bindings.size()));
        if (settingsDialog) settingsDialog->refreshValues();
        watchKeys();
    }
    void watchKeys() {
        const auto file = weleskeys::path(), dir = QFileInfo(file).path();
        if (QFileInfo::exists(dir) && !keysWatcher.directories().contains(dir)) keysWatcher.addPath(dir);
        if (QFileInfo::exists(file) && !keysWatcher.files().contains(file)) keysWatcher.addPath(file);
    }
    void editKeys() {
        const auto file = weleskeys::path();
        if (!QFileInfo::exists(file)) {
            QDir().mkpath(QFileInfo(file).path());
            QSaveFile out(file);
            if (out.open(QIODevice::WriteOnly)) {
                out.write(weleskeys::example());
                out.commit();
            }
        }
        openFile(file);
        watchKeys();
        message("Save keys.json to apply · README → Weles → Scriptable shortcuts");
    }
    void runBinding(const weleskeys::Binding &b) {
        if (!b.commands.isEmpty()) {
            for (const auto &name : b.commands) {
                auto a = commandNamed(name);
                if (!a) return message(b.name + ": no command named " + name);
                a->trigger();
            }
            return;
        }
        auto buf = current();
        const bool onDocument = buf && center->currentWidget() != welcome;
        QString selection, whole, file, line = "0", column = "0", language;
        int start = 0, end = 0;
        if (onDocument) {
            auto c = buf->textCursor();
            selection = c.selectedText().replace(QChar::ParagraphSeparator, '\n');
            whole = buf->toPlainText();
            file = buf->path;
            line = QString::number(c.blockNumber() + 1);
            column = QString::number(c.positionInBlock() + 1);
            language = buf->lang;
            start = c.selectionStart();
            end = c.selectionEnd();
        }
        const auto dir = file.isEmpty() ? QString() : QFileInfo(file).absolutePath();
        const QHash<QString, QString> values{{"file", file}, {"dir", dir}, {"root", root}, {"line", line},
                                             {"column", column}, {"selection", selection}, {"language", language}};
        const auto args = weleskeys::expand(b.run, values);
        if (args.isEmpty() || (QStandardPaths::findExecutable(args.first()).isEmpty() && !QFileInfo(args.first()).isExecutable()))
            return message(b.name + ": cannot run " + (args.isEmpty() ? QString() : args.first()));
        // what goes in, and what an output of replace takes the place of
        QString in;
        bool all = false;
        if (b.input == "file" || (b.input == "selection" && selection.isEmpty())) { in = whole; all = true; }
        else if (b.input == "selection") in = selection;
        if ((b.input != "none" || b.output == "replace" || b.output == "insert") && !onDocument)
            return message(b.name + ": open a document first");
        if (b.input == "none" && b.output == "replace" && selection.isEmpty()) all = false;
        auto p = new QProcess(this);
        auto env = QProcessEnvironment::systemEnvironment();
        for (auto it = values.cbegin(); it != values.cend(); ++it) env.insert("WELES_" + it.key().toUpper(), it.value());
        p->setProcessEnvironment(env);
        auto cwd = weleskeys::expand({b.cwd}, values).first();
        if (cwd.isEmpty()) cwd = !root.isEmpty() ? root : !dir.isEmpty() ? dir : QDir::homePath();
        p->setWorkingDirectory(cwd);
        const int revision = onDocument ? buf->document()->revision() : 0;
        QPointer<Buffer> target = buf;
        auto timer = new QTimer(p);
        timer->setSingleShot(true);
        connect(timer, &QTimer::timeout, p, [this, p, b] { message(b.name + ": stopped after " + QString::number(b.timeout) + " s"); p->kill(); });
        connect(p, &QProcess::errorOccurred, this, [this, p, b](QProcess::ProcessError e) {
            if (e == QProcess::FailedToStart) { message(b.name + ": " + p->errorString()); p->deleteLater(); }
        });
        connect(p, &QProcess::finished, this, [=](int code, QProcess::ExitStatus status) {
            p->deleteLater();
            auto out = QString::fromUtf8(p->readAllStandardOutput());
            const auto err = QString::fromUtf8(p->readAllStandardError()).trimmed();
            if (status != QProcess::NormalExit || code != 0)
                return message(QString("%1 failed (%2)%3").arg(b.name).arg(code).arg(err.isEmpty() ? QString() : " · " + err.section('\n', -1)));
            if (b.output == "message") {
                const auto last = out.trimmed().section('\n', -1).trimmed();
                return message(b.name + (last.isEmpty() ? QString(" done") : ": " + last));
            }
            if (b.output == "none") return message(b.name + " done");
            if (b.output == "commands") {
                for (const auto &l : out.split('\n', Qt::SkipEmptyParts)) {
                    auto a = commandNamed(l.trimmed());
                    if (!a) return message(b.name + ": no command named " + l.trimmed());
                    a->trigger();
                }
                return;
            }
            if (b.output == "new") {
                if (auto n = openFile()) { n->setPlainText(out); n->document()->setModified(true); }
                return;
            }
            if (!target) return message(b.name + ": the document was closed");
            if (target->document()->revision() != revision)
                return message(b.name + ": the document changed while it ran · nothing replaced");
            // a whole-line selection keeps its last newline when the program drops it
            if (b.output == "replace" && !all && selection.endsWith('\n') && !out.endsWith('\n')) out += '\n';
            if (b.output == "replace" && !all && !selection.endsWith('\n') && out.endsWith('\n') && !in.isEmpty()) out.chop(1);
            QTextCursor c(target->document());
            if (b.output == "replace") {
                c.setPosition(all ? 0 : start);
                c.setPosition(all ? target->document()->characterCount() - 1 : end, QTextCursor::KeepAnchor);
            } else
                c.setPosition(end);
            target->flashing([&] { c.insertText(out); });
            target->setTextCursor(c);
            message(b.name + " · Ctrl+Z undoes it");
            changedLines(target);
        });
        p->start(args.first(), args.mid(1));
        if (!in.isEmpty()) p->write(in.toUtf8());
        p->closeWriteChannel();
        timer->start(b.timeout * 1000);
    }
    // ---- building the window ------------------------------------------------------------------------------------
    QAction *command(const QString &menu, const QString &name, const QList<QKeySequence> &keys,
                     std::function<void()> fn) {
        auto a = new QAction(name, this);
        a->setShortcuts(keys);
        a->setProperty("menu", menu);
        connect(a, &QAction::triggered, this, fn);
        addAction(a);
        menus[menu]->addAction(a);
        commands << a;
        return a;
    }
    QAction *toggle(const QString &menu, const QString &name, const QList<QKeySequence> &keys, bool on,
                    std::function<void(bool)> fn) {
        auto a = command(menu, name, keys, [] {});
        a->setCheckable(true);
        a->setChecked(on);
        connect(a, &QAction::toggled, this, fn);
        return a;
    }
    template <class F> void onBuffer(F fn) {
        if (auto b = current())
            fn(b);
    }
    // ---- workspace chrome and desktop actions ---------------------------------------------------------------
    QMenu *applicationMenu = new QMenu(this);
    QToolButton *projectButton = new QToolButton, *shellButton = new QToolButton;
    QToolButton *pathButton = new QToolButton, *symbolButton = new QToolButton;
    QTimer symbolTimer;
    QList<QPair<int, QString>> symbols;
    QHash<QToolButton *, QString> glyphs;
    QString desktopRoot() const {
        auto path = qEnvironmentVariable("ZORIA_FS");
        if (path.isEmpty()) path = qEnvironmentVariable("ZAIAC_FS");   // the name until 2026-12-16
        if (path.isEmpty()) path = qEnvironmentVariable("ZORIA_FS_MOUNT");
        if (path.isEmpty()) path = qEnvironmentVariable("REVISH_FS_MOUNT");   // its name before ZORIA
        return path.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/zoria" : path;
    }
    QString workDir() const {
        if (!root.isEmpty()) return root;
        if (current() && !current()->path.isEmpty()) return QFileInfo(current()->path).absolutePath();
        return QDir::homePath();
    }
    QString location() const {
        auto b = current();
        if (!b || b->path.isEmpty()) return {};
        return b->path + ":" + QString::number(b->textCursor().blockNumber() + 1);
    }
    void copyLocation() {
        auto ref = location();
        if (ref.isEmpty()) return message("Save the buffer before copying a location");
        QApplication::clipboard()->setText(ref);
        message("Copied " + ref);
    }
    void desktopTask() {
        auto b = current();
        if (!b) return;
        auto cursor = b->textCursor();
        QString text = (cursor.hasSelection() ? cursor.selectedText() : cursor.block().text()).simplified().left(180);
        text.remove(QRegularExpression(R"(^[/#*\s-]*(?:TODO|FIXME|HACK)[:\s-]*)"));
        if (!location().isEmpty()) text += "   " + location();
        text = prompt->text("Add to today's tasks", "ZORIA · Today", text.trimmed(), {}, "Add").trimmed();
        if (text.isEmpty()) return;
        const auto bytes = text.toUtf8();
        int fd = ::open(QFile::encodeName(desktopRoot() + "/tasks/new").constData(),
                        O_WRONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
        if (fd < 0) return message("Tasks unavailable · check the ZORIAFS mount");
        struct stat st{};
        const bool sent = !fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_uid == geteuid() && st.st_nlink == 1
            && ::write(fd, bytes.constData(), bytes.size()) == bytes.size();
        message(::close(fd) == 0 && sent ? "Sent to ZORIA · Today" : "Could not send task");
    }
    void revealFile() {
        const auto index = QCoreApplication::applicationDirPath() + "/zoria-files";
        const bool file = current() && QFileInfo(current()->path).isFile();
        auto args = file ? QStringList{"--select", current()->path} : QStringList{workDir()};
        if (!QProcess::startDetached(index, args) &&
            !QDesktopServices::openUrl(QUrl::fromLocalFile(file ? QFileInfo(current()->path).absolutePath() : workDir())))
            message("No file manager available");
    }
#ifdef WELES_VTERM
    QPointer<WelesTerminal> terminal, debugger;
#endif
    void debugProgram(QStringList target = {}) {
#ifdef WELES_VTERM
        if (debugger) {
            if (!panel->isVisible() || panel->currentWidget() != debugger)
                showPanel(panel->indexOf(debugger));
            debugger->setFocus();
            return;
        }
#endif
        const auto gdb = QStandardPaths::findExecutable("gdb");
        if (gdb.isEmpty()) return message("Install GDB to debug a program");
        if (target.isEmpty()) {
            auto path = QFileDialog::getOpenFileName(this, "Debug executable", workDir());
            if (path.isEmpty()) return;
            auto args = prompt->text("Program arguments", "Optional. Double-quote arguments containing spaces.",
                                     {}, "Arguments", "Debug");
            if (args.isNull()) return;
            target << path << QProcess::splitCommand(args);
        }
        const QFileInfo program(target.first());
        if (!program.isFile() || !program.isExecutable()) return message("Select an executable file");
        target.first() = program.absoluteFilePath();
        auto args = debuggerArgs(target);
#ifdef WELES_VTERM
        auto view = new WelesTerminal(panel);
        debugger = view;
        view->setObjectName("debugTerminal");
        int page = panel->addTab(view, "Debug  ·  " + program.fileName().left(24));
        panel->setTabToolTip(page, target.first());
        showPanel(page);
        view->setFocus();
        auto finish = [this, view] {
            if (panel->currentWidget() == view) {
                panel->hide();
                if (current()) current()->setFocus();
            }
            panel->removeTab(panel->indexOf(view));
            debugger = nullptr;
            view->deleteLater();
        };
        if (!view->start(workDir(), finish, gdb, args)) {
            finish();
            message("Cannot start GDB");
        }
#else
        auto emulator = QStandardPaths::findExecutable("alacritty");
        if (emulator.isEmpty() || !QProcess::startDetached(emulator, QStringList{"-e", gdb} + args, workDir()))
            message("Debugging requires Alacritty or a build with libvterm");
#endif
    }
    // ---- run ----------------------------------------------------------------------------------------------------
#ifdef WELES_VTERM
    QPointer<weles::RunView> runView;
#endif
    static weles::RunPlan planFor(const Buffer *b, const QString &built = {}) {
        return weles::runPlan(b->path.isEmpty() ? "untitled" : b->path, b->lang, b->document()->firstBlock().text(), built);
    }
    static bool runnable(const Buffer *b) {
        const auto plan = b ? planFor(b) : weles::RunPlan{};
        return !plan.program.isEmpty() || !plan.missing.isEmpty();
    }
    void runFile() {
#ifdef WELES_VTERM
        auto b = current();
        if (!b || center->currentWidget() == welcome) return;
        const auto front = [this] { if (!panel->isVisible() || panel->currentWidget() != runView) showPanel(panel->indexOf(runView)); };
        if (runView && runView->running()) {
            front();
            return message("Still running · Stop ends it");
        }
        auto plan = planFor(b);
        if (!plan.missing.isEmpty()) return message(plan.missing);
        if (plan.program.isEmpty()) return message("Weles does not know how to run this file · the terminal is under " + keyOf("Terminal"));
        if ((b->path.isEmpty() || b->newPath || b->document()->isModified()) && !save(b)) return;
        if (!runView) {
            runView = new weles::RunView(panel);
            panel->addTab(runView, "Run");
            runView->closed = [this] {
                if (!runView) return;
                if (panel->currentWidget() == runView) panel->hide();
                panel->removeTab(panel->indexOf(runView));
                runView->deleteLater();
                runView = nullptr;
                if (current()) current()->setFocus();
            };
        }
        if (column->sizes().value(1) < 290) column->setSizes({column->height() - 290, 290});   // the output and a card under it
        const auto built = runView->place();
        if (built.isEmpty()) return message("Cannot make a temporary folder to build in");
        plan = planFor(b, built);
        front();
        QPointer<Buffer> source = b;
        runView->repeat = [this, source] {
            if (!source) return message("That file is closed");
            bring(source);
            runFile();
        };
        runView->ended = [this, source, folder = plan.folder](const weles::RunResult &r) { ranFile(source, folder, r); };
        runView->start(plan, built, QFileInfo(b->path).fileName());
        runView->setFocus();
        refresh();
#else
        message("Running a file needs a build with libvterm");
#endif
    }
#ifdef WELES_VTERM
    void ranFile(QPointer<Buffer> source, const QString &folder, const weles::RunResult &r) {
        refresh();
        if (source && source == practiceTab) steps->tick(weles::FirstSteps::Run);
        if (runView->isAncestorOf(QApplication::focusWidget()) && current()) current()->setFocus();
        if (!source || r.stopped || (!r.code && !r.crashed)) return;
        weles::Explained e;
        if (r.crashed) e = weles::explainSignal(r.code);
        else {
            const auto fault = weles::faultIn(source->lang, weles::withoutEscapes(r.output), folder);
            if (fault.message.isEmpty()) return;
            const auto path = QDir(folder).absoluteFilePath(fault.file);
            const bool here = !fault.file.isEmpty() && QFileInfo(path).canonicalFilePath() == source->path;
            const auto plain = weles::explain(source->lang, fault.message, here ? fault.line : -1, fault.column, here ? source->lines() : QStringList());
            const auto where = fault.line < 0 ? QString() : (here ? QString() : QFileInfo(path).fileName() + " · ") + QString("Line %1 · ").arg(fault.line + 1);
            e.say = where + (plain.known() ? plain.say : fault.message);
            e.why = plain.why;
            if (plain.known()) e.original = fault.message;
            e.button = plain.button;
            if (!plain.edits.isEmpty()) e.fix = change(source, plain.edits);
            if (fault.line >= 0 && QFileInfo::exists(path)) e.go = [this, path, fault] {
                if (auto b = openFile(path)) b->goToLine(fault.line, qMax(0, fault.column));
            };
        }
        runView->card->explain(e);
    }
#endif
    // ---- the first steps ------------------------------------------------------------------------------------------
    QAction *named(const QString &name) const {
        for (auto a : commands)
            if (a->text() == name) return a;
        return nullptr;
    }
    QString keyOf(const QString &name) const { auto a = named(name); return a ? shortcutText(a) : QString(); }
    void setHints(bool on) {
        settings.setValue("learn/on", on);
        hints->setOn(on);
        if (!on) steps->hide();
        if (auto a = named("First Steps")) a->setVisible(on);
        if (center->currentWidget() == welcome) welcome->refresh();
        if (settingsDialog) settingsDialog->refreshValues();
    }
    void firstSteps() {
        const auto file = weles::practiceFile();
        const auto folder = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/" WELES_DIR "/practice";
        for (auto b : buffers())
            if (b->path == QFileInfo(folder + "/" + file.name).canonicalFilePath() && !b->path.isEmpty()) {
                if (b->document()->isModified()) {
                    bring(b);
                    return message("Save or close " + file.name + " first · the steps start from a fresh one");
                }
                closeTab(b);
                break;
            }
        const auto path = weles::writePractice(folder, file);
        auto b = path.isEmpty() ? nullptr : openFile(path);
        if (!b) return message("Cannot write the practice file in " + folder);
        practice = file;
        practiceTab = b;
        leaveWelcome();
        b->goToLine(0, 0);
        steps->begin({{"Run the file", "It has a mistake in it, so an error comes up below. That is what we want.", keyOf("Run File")},
                      {"Fix the error", "The card under the output says what is wrong. Press its button, or type the missing sign.", {}},
                      {"Change many lines", QString("Put “%1” in place of every “%2”: type both, then press All.").arg(file.to, file.from), keyOf("Replace")},
                      {"Take it back", "Every change can be undone, and the lines it touched light up.", keyOf("Undo")},
                      {"Save", "The bars beside the numbers mark what is not saved yet. They go away.", keyOf("Save")}});
        editorRow->setSizes({qMax(300, editorRow->width() - 270), previewAction->isChecked() ? 300 : 0, 270});
    }
    void openTerminal() {
#ifdef WELES_VTERM
        if (terminal) {
            if (panel->isVisible() && panel->currentWidget() == terminal && terminal->hasFocus()) {
                panel->hide();
                if (current()) current()->setFocus();
                return;
            }
            if (!panel->isVisible() || panel->currentWidget() != terminal)
                showPanel(panel->indexOf(terminal));
            terminal->setFocus();
            return;
        }
        auto dir = workDir();
        terminal = new WelesTerminal(panel);
        int page = panel->addTab(terminal,"Terminal  ·  " + QFileInfo(dir).fileName().left(20));
        panel->setTabToolTip(page,dir);
        showPanel(page);
        terminal->setFocus();
        auto finish = [this] {
            auto widget = terminal.data();
            if (!widget) return;
            if (panel->currentWidget()==widget) {
                panel->hide();
                if (current()) current()->setFocus();
            }
            panel->removeTab(panel->indexOf(widget));
            terminal = nullptr;
            widget->deleteLater();
        };
        if (!terminal->start(dir,finish)) {
            finish();
            message("Cannot start shell in " + dir);
        }
#else
        externalTerminal();
#endif
    }
    void externalTerminal() {
        for (auto program : {"xdg-terminal-exec", "alacritty", "konsole", "foot", "kitty"}) {
            auto exe = QStandardPaths::findExecutable(program);
            if (!exe.isEmpty() && QProcess::startDetached(exe, {}, workDir())) return;
        }
        message("No supported terminal available");
    }
    void desktopStatus() {
        if (!zoriaPanelEnabled)
            return;
        QFile ws(desktopRoot() + "/workspace");
        auto number = ws.open(QIODevice::ReadOnly) ? ws.read(20).trimmed().toInt() : 0;
        shellButton->setText(number > 0 ? QString("ZORIA  ·  %1").arg(number) : "ZORIA");
        shellButton->setToolTip(theme.preset + (number > 0 ? QString(" · Workspace %1").arg(number) : " · Desktop actions"));
    }
    // A lightweight outline is also available without a language server.
    void updateSymbols() {
        symbols.clear();
        auto b = current();
        if (!b || b->document()->blockCount() > 40000) return showSymbol();
        static const QRegularExpression def(R"(^\s*(?:(?:pub|export|async|public|private|static|abstract|inline)\s+)*(?:(?:class|struct|enum|interface|def|fn|function|func|namespace|type)\s+([\w:]+)|(?:[\w:<>*&]+\s+)+([\w:~]+)\s*\([^;]*\)\s*(?:const\s*)?(?:\{|$)|(?:typedef\s+)(struct|enum)\b|#{1,4}\s+(.+)))");
        for (auto block = b->document()->begin(); block.isValid(); block = block.next()) {
            auto line = block.text().left(300);
            if (line.trimmed().startsWith("return ")) continue;
            auto m = def.match(line);
            if (m.hasMatch()) symbols.append({block.blockNumber(), m.captured(m.lastCapturedIndex()).trimmed()});
        }
        showSymbol();
    }
    void showSymbol() {
        if (!current()) return;
        int line = current()->textCursor().blockNumber();
        auto it = std::upper_bound(symbols.cbegin(), symbols.cend(), line,
            [](int n, const auto &s) { return n < s.first; });
        symbolButton->setText(it == symbols.cbegin() ? "Outline" : (it - 1)->second.left(35));
        symbolButton->setEnabled(!symbols.isEmpty());
    }
    void outline() {
        updateSymbols();
        QList<Palette::Item> rows;
        QPointer<Buffer> b = current();
        for (auto s : symbols)
            rows.append({s.second, QString::number(s.first + 1), [this, b, s] {
                if (b && b == current()) { pushSpot(); b->goToLine(s.first); b->setFocus(); }
            }, s.second});
        if (!rows.isEmpty()) palette->open("", rows, "Jump to symbol");
        else message("No symbols in this file");
    }
    void showUnsaved() {
        const auto &changes = current()->notSaved();
        const int n = int(changes.lines.size() + changes.cuts.size());
        unsavedLabel->setText(QString("●  %1 unsaved").arg(n));
        unsavedLabel->setToolTip(QString("%1 line%2 not saved yet: the wide bars beside the line numbers").arg(n).arg(n == 1 ? "" : "s"));
        unsavedLabel->setVisible(n > 0);
    }
    void updateTrail() {
        auto b = current();
        if (!b) return;
        showUnsaved();
        const auto path = b->path.isEmpty() ? QString("Untitled") : QDir(workDir()).relativeFilePath(b->path);
        pathButton->setText(pathButton->fontMetrics().elidedText(path.split('/').join("   ›   "), Qt::ElideMiddle,
                                                                 qMax(100, tabs->width() / 2)));
        pathButton->setToolTip(b->path);
        projectButton->setText(projectButton->fontMetrics().elidedText(root.isEmpty() ? "Open folder" :
            QFileInfo(root).fileName(), Qt::ElideMiddle, 160));
        projectButton->setToolTip(root.isEmpty() ? "Open a project folder" : root);
        showSymbol();
    }
    // ---- welcome page -----------------------------------------------------------------------------------------
    bool untouched() const {
        auto b = current();
        return !b || (views().size() == 1 && b->path.isEmpty() && !b->document()->isModified() && b->document()->isEmpty());
    }
    void updateWelcome() {
        const bool show = welcomeEnabled && untouched() && !welcomeDismissed;
        if (show == (center->currentWidget() == welcome)) return;
        if (show) {
            welcome->refresh();
            center->setCurrentWidget(welcome);
        } else {
            center->setCurrentWidget(sides);
            if (current()) current()->setFocus();
        }
    }
    // the status bar speaks of the document: none while the welcome page is up
    void welcomeShown(bool on) { statusBar()->setVisible(!on && showStatusBarEnabled); }
    void showWelcome() {
        if (center->currentWidget() == welcome && !untouched()) return leaveWelcome();   // asked again: back to the file
        welcomeDismissed = false;
        if (!untouched()) {   // the page over open documents, until Esc, Back or a document is picked
            welcome->refresh();
            center->setCurrentWidget(welcome);
            welcome->setFocus();   // Esc goes back from here
            return;
        }
        updateWelcome();
    }
    void leaveWelcome() {
        welcomeDismissed = true;
        center->setCurrentWidget(sides);
        if (current()) current()->setFocus();
    }
    void buildWelcome() {
        welcome->settings = &settings;
        welcome->actions = [this] {
            auto key = [this](const QString &name) {
                for (auto a : commands)
                    if (a->text() == name) return shortcutText(a);
                return QString();
            };
            QList<Welcome::Action> list;
            // over open documents the first row leads back to the one that was in front
            if (!untouched() && current())
                list.append({"Back to " + (current()->path.isEmpty() ? QString("untitled") : QFileInfo(current()->path).fileName()),
                             "Esc", [this] { leaveWelcome(); }});
            list += QList<Welcome::Action>{
                {"New File", key("New File"), [this] { untouched() ? leaveWelcome() : (void)openFile(); }},
                {"Open Folder…", key("Open Folder…"), [this] {
                     auto path = QFileDialog::getExistingDirectory(this, "Open Folder", workDir());
                     if (!path.isEmpty()) { setRoot(path); leaveWelcome(); }
                 }},
                {"Open File…", key("Open File…"), [this] {
                     for (auto p : QFileDialog::getOpenFileNames(this, "Open", root)) openFile(p);
                 }},
                {"Go to File", "Ctrl+P", [this] { palette->open(""); }},
                {"First Steps", key("First Steps"), [this] { firstSteps(); }},
                {"Theme: " + lookName(), key("Theme…"), [this] { pickLook(); }},
                {QString("Vi Mode: ") + (viAction && viAction->isChecked() ? "On" : "Off"), {}, [this] { viAction->toggle(); }},
                {"Preferences…", "Ctrl+,", [this] { openSettings(); }},
            };
            if (!settings.value("learn/on", true).toBool())
                list.erase(std::remove_if(list.begin(), list.end(), [](const Welcome::Action &a) { return a.label == "First Steps"; }), list.end());
            return list;
        };
        welcome->recent = [this] {
            QList<Welcome::Recent> list;
            for (const auto &path : settings.value("recentFolders").toStringList())
                if (QFileInfo(path).isDir())
                    list.append({QFileInfo(path).fileName(), path, true, [this, path] { setRoot(path); leaveWelcome(); }});
            for (const auto &path : settings.value("recentFiles").toStringList())
                if (QFileInfo(path).isFile())
                    list.append({QFileInfo(path).fileName(), path, false, [this, path] { openFile(path); }});
            return list;
        };
        welcome->editLogin = [this] { askGitHubLogin(); };
        welcome->setFocusPolicy(Qt::StrongFocus);
        auto back = new QShortcut(QKeySequence(Qt::Key_Escape), welcome, [this] { if (!untouched()) leaveWelcome(); });
        back->setContext(Qt::WidgetWithChildrenShortcut);
    }
    void editNickname() {
            auto name=prompt->text("Display name","Only on the Weles welcome page. Clear to use your Git or system name.",
                                   settings.value("welcome/nickname").toString(),"Nickname","Save");
            if (!name.isNull()) welcome->setNickname(name);
    }
    void askGitHubLogin() {
        auto login = prompt->text("GitHub username", "For the picture and the contributions on the welcome page. "
                                  "Only public data is read; leave it empty to count your local commits instead.",
                                  welcome->currentLogin(), "username", "Save");
        if (!login.isNull()) welcome->setLogin(login.trimmed().remove('@'));
    }

    // ---- Vi -------------------------------------------------------------------------------------------------------
    static Vi *viOf(Buffer *b) { return b ? static_cast<Vi *>(b->property("weles-vi").value<QObject *>()) : nullptr; }
    void updateViStatus() {
        auto vi = viOf(current());
        const bool on = vi && vi->enabled();
        viLabel->setVisible(on);
        if (!on) return;
        const auto mode = vi->mode();
        const QString bg = mode == Vi::Insert ? "#30a14e" : mode == Vi::Normal ? theme.accent : theme.amber;
        const QString ink = mode == Vi::Normal ? theme.onAccent : "#ffffff";
        viLabel->setText(vi->label() + (vi->pending().isEmpty() ? QString() : "  " + vi->pending()));
        viLabel->setStyleSheet(QString("QLabel { background: %1; color: %2; border-radius: 5px; padding: 1px 8px; "
                                       "font-weight: 700; font-size: 11px; letter-spacing: 0.5px; }").arg(bg, mode == Vi::Visual || mode == Vi::VisualLine ? "#1d1d1f" : ink));
    }
    void attachVi(Buffer *b) {
        auto vi = new Vi(b);
        vi->step = [b](bool back) { b->step(back); };
        b->setProperty("weles-vi", QVariant::fromValue<QObject *>(vi));
        vi->setEnabled(b->viKeys = viAction->isChecked());
        vi->modeChanged = [this, b] { if (b == current()) updateViStatus(); };
        vi->dismissSuggestions = [this,b] {
            b->autoComplete.stop();
            b->triggered = false;
            b->hidePopup();
            if (requestedBuffer == b) requestedBuffer = nullptr;
            if (editTarget == b) stopEdit();
        };
        vi->flashing = [b](const std::function<void()> &change) { b->flashing(change); };
        vi->fold = [this, b](char what) {
            const bool shut = b->foldedTo(b->textCursor().blockNumber()) >= 0;
            if (what == 'M') b->foldAll();
            else if (what == 'R') b->unfoldAll();
            else if (what == 'o' || (what == 'a' && shut)) b->unfoldHere();
            else if (!b->foldHere()) message("Nothing to fold here");
        };
        vi->shift = [b](bool in) { b->indentLines(in); };
        vi->search = [this](bool) { openFind(false); };
        vi->searchNext = [this](bool backward) {
            if (findBox->text().isEmpty()) return message("Nothing to search for: / starts a search");
            if (!findNext(backward)) message("No matches");
        };
        vi->searchWord = [this](const QString &word, bool backward) {
            if (word.isEmpty()) return;
            findBox->setText(word);
            if (!findNext(backward)) message("No matches");
        };
        vi->ex = [this, b] { exCommand(b); };
    }
    void exCommand(Buffer *b) {
        const auto line = prompt->text("Command", {}, {}, "w   q   wq   q!   wa   42   e file   %s/old/new/g", "Run").trimmed();
        if (line.isEmpty() || !b) return;
        auto vi = viOf(b);
        bool number = false;
        const int n = line.toInt(&number);
        const auto word = line.section(' ', 0, 0), arg = line.section(' ', 1).trimmed();
        auto close = [this, b] {
            if (views().size() == 1 && b->path.isEmpty() && !b->document()->isModified()) return void(this->close());
            closeTab(b);
        };
        if (number) { pushSpot(); b->goToLine(qMax(0, n - 1)); }
        else if (line == "$") { pushSpot(); b->goToLine(b->document()->blockCount() - 1); }
        else if (word == "w" && arg.isEmpty()) save(b);
        else if (word == "w") { b = b->file(); b->path = QFileInfo(QDir(workDir()), arg).absoluteFilePath(); b->newPath = !QFileInfo::exists(b->path); save(b); }
        else if (line == "wq" || line == "x") { if (save(b)) close(); }
        else if (line == "q") { if (b->document()->isModified() && !b->file()->twin) message("Unsaved changes: :w to save, :q! to discard"); else close(); }
        else if (line == "q!") { if (!b->file()->twin) b->document()->setModified(false); close(); }
        else if (line == "wa") saveAll();
        else if (line == "qa" || line == "qa!" || line == "wqa") { if (line == "wqa") saveAll(); this->close(); }
        else if (word == "e" || word == "edit") { if (!arg.isEmpty()) openFile(QFileInfo(QDir(workDir()), arg).absoluteFilePath(), true); }
        else if (line == "noh" || line == "nohlsearch") closeFind();
        else if (line == "set wrap" || line == "set nowrap") wrapAction->setChecked(line == "set wrap");
        else if (vi && vi->substitute(line)) message("Replaced");
        else message("Not a command: " + line);
    }

    void paintChrome() {
        for (auto it = glyphs.begin(); it != glyphs.end(); ++it) {
            QByteArray svg = QString(R"(<svg xmlns="http://www.w3.org/2000/svg" width="36" height="36" viewBox="0 0 24 24"><path d="%1" stroke="%2" fill="none" stroke-width="1.7" stroke-linecap="round" stroke-linejoin="round"/></svg>)")
                .arg(it.value(), theme.fg).toUtf8();
            QPixmap image;
            image.loadFromData(svg, "SVG");
            it.key()->setIcon(QIcon(image));
        }
    }
    // The bar on top is a QMenuBar to Qt, with the buttons for its content. A plain widget does not last there: whoever
    // calls menuBar() (KDE's Breeze style does, on the first show) gets a new empty bar, and Qt deletes the widget.
    struct Header : QMenuBar {
        Header() { setNativeMenuBar(false); }
        QSize sizeHint() const override { return layout() ? layout()->sizeHint() : QSize(); }
        QSize minimumSizeHint() const override { return layout() ? layout()->minimumSize() : QSize(); }
        int heightForWidth(int) const override { return -1; }
        bool eventFilter(QObject *, QEvent *) override { return false; }   // Alt alone must not take the focus
        void paintEvent(QPaintEvent *) override {
            QPainter p(this);
            QStyleOption o;
            o.initFrom(this);
            style()->drawPrimitive(QStyle::PE_Widget, &o, &p, this);
        }
    };
    void buildChrome() {
        auto header = new Header;
        header->setObjectName("workspaceBar");
        auto row = new QHBoxLayout(header);
        row->setContentsMargins(8, 4, 8, 4);
        row->setSpacing(3);
        auto button = [this, row](QString path, QString tip, auto fn, QToolButton *b = new QToolButton) {
            b->setToolTip(tip);
            b->setAccessibleName(tip);
            b->setAutoRaise(true);
            b->setFocusPolicy(Qt::NoFocus);
            b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            b->setIconSize({17,17});
            glyphs.insert(b, path);
            connect(b, &QToolButton::clicked, this, fn);
            row->addWidget(b);
            return b;
        };
        auto menu = button("M4 6H20 M4 12H20 M4 18H20", "Main menu (F10)", [] {});
        menu->setMenu(applicationMenu);
        menu->setPopupMode(QToolButton::InstantPopup);
        new QShortcut(QKeySequence(Qt::Key_F10), this, [menu] { menu->showMenu(); });
        button("M2 6V19H22V7H12L10 4H2Z M2 10H22", "Project folder", [this] {
            if (root.isEmpty()) {
                auto path = QFileDialog::getExistingDirectory(this, "Open Folder", workDir());
                if (!path.isEmpty()) setRoot(path);
            } else pickRecentFolder();
        }, projectButton);
        row->addWidget(branchButton);
        row->addStretch();
        button("M20 12H4 M10 6L4 12L10 18", "Back (Alt+Left)", [this]{ travel(back,forward); });
        button("M4 12H20 M14 6L20 12L14 18", "Forward (Alt+Right)", [this]{ travel(forward,back); });
        auto finder = button("M17 10A7 7 0 1 1 3 10A7 7 0 1 1 17 10 M15 15L21 21", "Go to file (Ctrl+P)", [this]{ palette->open(""); });
        finder->setText("Go to file      Ctrl P");
        finder->setObjectName("finder");
        finder->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        finder->setMaximumWidth(330);
        row->setStretchFactor(finder, 2);
        row->addStretch();
        runButton = button("M7 4L19 12L7 20Z", "Run this file", [this] { runFile(); });
        runButton->setText("Run");
        runButton->setObjectName("runFile");
        button("M4 4H20V20H4Z M7 9L10 12L7 15 M12 15H16", "Terminal (Ctrl+`)", [this]{ openTerminal(); });
        button("M4 6L6 8L10 4 M12 6H20 M4 14L6 16L10 12 M12 14H20", "TODOs (Ctrl+Shift+T)", [this]{ showProject(0); });
        button("M3 4H21V20H3Z M15 4V20", "Toggle project (Ctrl+B)", [this]{ sidebarAction->trigger(); });
        button("M12 8A4 4 0 1 1 11.99 8 M12 2V4 M12 20V22 M4.93 4.93L6.34 6.34 M17.66 17.66L19.07 19.07 M2 12H4 M20 12H22 M4.93 19.07L6.34 17.66 M17.66 6.34L19.07 4.93",
               "Preferences (Ctrl+,)", [this]{ openSettings(); });
        button("M8 12C2 4 6 0 10 9L12 12L15 5C19 -1 21 5 17 12C23 19 14 23 8 20C3 18 4 14 8 12Z M9 16H9.2 M15 16H15.2",
               "ZORIA actions", []{}, shellButton);
        shellButton->setObjectName("desktopActions");
        if (welesZoria) shellButton->setMenu(menus["ZORIA"]);
        shellButton->setPopupMode(QToolButton::InstantPopup);
        shellButton->setVisible(zoriaPanelEnabled);
        if (welesZoria) connect(menus["ZORIA"], &QMenu::aboutToShow, this, [this]{ desktopStatus(); });
        setMenuWidget(header);
        trail = new QWidget(pagesOf(left));
        resting = new QLabel(pagesOf(right));
        resting->setObjectName("resting");
        for (auto side : {left, right}) pagesOf(side)->installEventFilter(this);
        trail->setObjectName("trail");
        auto crumbs = new QHBoxLayout(trail);
        crumbs->setContentsMargins(12, 1, 6, 1);
        crumbs->setSpacing(4);
        crumbs->addWidget(pathButton);
        pathButton->setToolTip("Show file in project");
        connect(pathButton, &QToolButton::clicked, this, [this]{ if (current()) revealInSidebar(current()); });
        crumbs->addWidget(new QLabel("›"));
        crumbs->addWidget(symbolButton);
        symbolButton->setObjectName("symbol");
        connect(symbolButton, &QToolButton::clicked, this, [this]{ outline(); });
        unsavedLabel->setObjectName("unsaved");
        crumbs->addSpacing(8);
        crumbs->addWidget(unsavedLabel);
        crumbs->addStretch();
        const auto corner = [this](QTabWidget *side, std::initializer_list<QToolButton *> buttons) {
            auto box = new QWidget;
            box->setObjectName("corner");
            auto row = new QHBoxLayout(box);
            row->setContentsMargins(0, 0, 0, 0);
            row->setSpacing(0);
            for (auto b : buttons) row->addWidget(b);
            side->setCornerWidget(box);
        };
        auto add = new QToolButton, both = new QToolButton, shut = new QToolButton;
        add->setText("+");
        add->setToolTip("New tab (Ctrl+N)");
        connect(add, &QToolButton::clicked, this, [this]{ activate(left); openFile(); });
        both->setObjectName("splitButton");
        both->setIconSize({15,15});
        glyphs.insert(both, "M3 4H21V20H3Z M12 4V20");
        both->setToolTip("Show this file on the other side too (Ctrl+\\)");
        connect(both, &QToolButton::clicked, this, [this]{ splitEditor(); });
        shut->setObjectName("joinButton");
        shut->setText("×");
        shut->setToolTip("One side again: these tabs go to the left");
        connect(shut, &QToolButton::clicked, this, [this]{ joinSides(); });
        corner(left, {both, add});
        corner(right, {shut});
        symbolTimer.setSingleShot(true);
        symbolTimer.setInterval(350);
        connect(&symbolTimer, &QTimer::timeout, this, [this]{ updateSymbols(); });
        onPage([this] {
            symbols.clear();
            updateTrail();
            symbolTimer.start();
        });
        positionTrail();
    }
    QWidget *trail = nullptr;
    QLabel *unsavedLabel = new QLabel;
    static QStackedWidget *pagesOf(QTabWidget *side) { return side->findChild<QStackedWidget *>(Qt::FindDirectChildrenOnly); }
    void positionTrail() {
        const int h = showTrailEnabled ? trail->sizeHint().height() : 0;
        for (auto side : {left, right})
            if (auto pages = pagesOf(side); pages->contentsMargins().top() != h) pages->setContentsMargins(0,h,0,0);
        auto here = pagesOf(tabs), there = pagesOf(otherSide());
        if (trail->parentWidget() != here) trail->setParent(here);
        if (resting->parentWidget() != there) resting->setParent(there);
        trail->setVisible(showTrailEnabled);
        resting->setVisible(showTrailEnabled && split());
        trail->setGeometry(0,0,here->width(),h);
        resting->setGeometry(0,0,there->width(),h);
        if (auto b = static_cast<Buffer *>(otherSide()->currentWidget()))
            resting->setText(resting->fontMetrics().elidedText((b->path.isEmpty() ? QString("Untitled") : QDir(workDir()).relativeFilePath(b->path)).split('/').join("   ›   "), Qt::ElideMiddle, qMax(60, there->width() - 40)));
        updateTrail();
    }
    void buildMenus() {
        for (auto name : {"File", "Edit", "Selection", "View", "Go", "Debug", "Assistant", "Settings", "ZORIA", "Help"})
            if (welesZoria || QString(name) != "ZORIA") menus[name] = applicationMenu->addMenu(QString("&") + name);
        using K = QKeySequence;
        // File
        command("File", "New File", {K::New}, [this] { openFile(); });
        command("File", "Open File…", {K::Open}, [this] {
            for (auto p : QFileDialog::getOpenFileNames(this, "Open", root))
                openFile(p);
        });
        command("File", "Open Folder…", {K("Ctrl+K, Ctrl+O")}, [this] {
            auto dir = QFileDialog::getExistingDirectory(this, "Open Folder", root.isEmpty() ? QDir::homePath() : root);
            if (!dir.isEmpty())
                setRoot(dir);
        });
        command("File", "Open Recent…", {K("Ctrl+R")}, [this] { pickRecentFolder(); });
        menus["File"]->addSeparator();
        command("File", "Save", {K::Save}, [this] { onBuffer([this](Buffer *b) { save(b); }); });
        command("File", "Save As…", {K::SaveAs}, [this] { onBuffer([this](Buffer *b) { save(b, true); }); });
        command("File", "Save All", {K("Ctrl+Alt+S")}, [this] { saveAll(); });
        command("File", "Revert File", {}, [this] {
            onBuffer([this](Buffer *b) {
                QFile f(b->path);
                if (b->path.isEmpty() || !f.open(QIODevice::ReadOnly))
                    return message("Nothing to revert to");
                reload(b, f.readAll());
            });
        });
        command("File", "Recover Unsaved Changes…", {}, [this] { recoverUnsaved(true); });
        menus["File"]->addSeparator();
        command("File", "Close Tab", {K("Ctrl+W"), K("Ctrl+F4")}, [this] { closeTab(tabs->currentIndex()); });
        command("File", "Close Other Tabs", {}, [this] { closeOthers(tabs->currentIndex()); });
        command("File", "Close Folder", {}, [this] {
            root.clear();
            loadTasks();
            tree->setRootIndex({});
            sidebarTitle->clear();
            files.clear();
            setSidebar(false);
            refreshBranch();
            refresh();
        });
        menus["File"]->addSeparator();
        command("File", "Quit", {K::Quit}, [this] { close(); });
        // Edit
        command("Edit", "Undo", {K::Undo}, [this] { onBuffer([](Buffer *b) { b->undo(); }); });
        command("Edit", "Redo", {K::Redo}, [this] { onBuffer([](Buffer *b) { b->redo(); }); });
        menus["Edit"]->addSeparator();
        command("Edit", "Cut", {K::Cut}, [this] { onBuffer([](Buffer *b) { b->cut(); }); });
        command("Edit", "Copy", {K::Copy}, [this] { onBuffer([](Buffer *b) { b->copy(); }); });
        command("Edit", "Paste", {K::Paste}, [this] { onBuffer([](Buffer *b) { b->paste(); }); });
        menus["Edit"]->addSeparator();
        command("Edit", "Find", {K::Find}, [this] { openFind(false); });
        command("Edit", "Replace", {K("Ctrl+H")}, [this] { openFind(true); });
        command("Edit", "Find Next", {K::FindNext}, [this] {
            if (!findNext(false))
                message("No matches");
        });
        command("Edit", "Find Previous", {K::FindPrevious}, [this] {
            if (!findNext(true))
                message("No matches");
        });
        command("Edit", "Find in Folder", {K("Ctrl+Shift+F")}, [this] { openSearch(); });
        command("Edit", "Replace in Folder", {K("Ctrl+Shift+H")}, [this] { openSearch(true); });
        menus["Edit"]->addSeparator();
        command("Edit", "Toggle Comment", {K("Ctrl+/")}, [this] {
            onBuffer([this](Buffer *b) {
                if (!b->toggleComment())
                    message("No comment syntax known for " + (b->lang.isEmpty() ? QString("plain text") : b->lang));
            });
        });
        command("Edit", "Indent", {K("Ctrl+]")}, [this] { onBuffer([](Buffer *b) { b->indentLines(true); }); });
        command("Edit", "Outdent", {K("Ctrl+[")}, [this] { onBuffer([](Buffer *b) { b->indentLines(false); }); });
        command("Edit", "Format Document", {K("Ctrl+Shift+I"), K("Alt+Shift+F")}, [this] { formatDocument(); });
        command("Edit", "Writing Convention…", {}, [this] { pickConvention(); });
        command("Edit", "Trim Trailing Whitespace", {}, [this] { onBuffer([](Buffer *b) { b->trimTrailingWhitespace(); }); });
        command("Edit", "Sort Lines", {K("F9")}, [this] { onBuffer([](Buffer *b) { b->sortLines(); }); });
        command("Edit", "Upper Case", {}, [this] { onBuffer([](Buffer *b) { b->transformCase(true); }); });
        command("Edit", "Lower Case", {}, [this] { onBuffer([](Buffer *b) { b->transformCase(false); }); });
        pairsAction = toggle("Edit", "Auto-close Brackets and Quotes", {}, settings.value("autoPairs", true).toBool(),
                             [this](bool on) {
                                 settings.setValue("autoPairs", on);
                                 for (auto b : views())
                                     b->autoClose = on;
                                 if (settingsDialog) settingsDialog->refreshValues();
                             });
        // Selection
        command("Selection", "Select All", {K::SelectAll}, [this] { onBuffer([](Buffer *b) { b->selectAll(); }); });
        command("Selection", "Select Line", {K("Ctrl+L")}, [this] { onBuffer([](Buffer *b) { b->selectLine(); }); });
        command("Selection", "Select Next Occurrence", {K("Ctrl+D")}, [this] {
            onBuffer([this](Buffer *b) {
                if (b->viKeys) return b->selectNextOccurrence();
                const int had = b->cursors();
                if (!b->addNextPlace()) message(had > 1 ? "Every place has a cursor" : "No other place with this text");
            });
        });
        command("Selection", "Select Every Occurrence", {K("Ctrl+Shift+L")}, [this] {
            onMany([this](Buffer *b) {
                b->addEveryPlace();
                if (b->cursors() == 1) message("No other place with this text");
                else if (b->cursors() >= Buffer::most) message(QString("The first %1 places").arg(Buffer::most));
            });
        });
        command("Selection", "Add Cursor Below", {K("Ctrl+Alt+Down")}, [this] { onMany([](Buffer *b) { b->addOnLine(1); }); });
        command("Selection", "Add Cursor Above", {K("Ctrl+Alt+Up")}, [this] { onMany([](Buffer *b) { b->addOnLine(-1); }); });
        command("Selection", "Back to One Cursor", {}, [this] { onBuffer([](Buffer *b) { b->oneCursor(); }); });
        menus["Selection"]->addSeparator();
        command("Selection", "Move Line Up", {K("Alt+Up")}, [this] { onBuffer([](Buffer *b) { b->moveLines(-1); }); });
        command("Selection", "Move Line Down", {K("Alt+Down")}, [this] { onBuffer([](Buffer *b) { b->moveLines(1); }); });
        command("Selection", "Duplicate Line", {K("Ctrl+Shift+D")},
                [this] { onBuffer([](Buffer *b) { b->duplicateLines(); }); });
        command("Selection", "Delete Line", {K("Ctrl+Shift+K")}, [this] { onBuffer([](Buffer *b) { b->deleteLines(); }); });
        // View
        command("View", "Command Palette…", {K("Ctrl+Shift+P"), K("F1")}, [this] { palette->open(">"); });
        sidebarAction = toggle("View", "Sidebar", {K("Ctrl+B")}, false, [this](bool on) {
            if (on && projectPages->currentIndex()==0 && root.isEmpty() && current() && !current()->path.isEmpty())
                setRoot(QFileInfo(current()->path).absolutePath(), false);
            if (!sidebar->isHidden() != on)
                setSidebar(on);
        });
        command("View", "Reveal Active File in Sidebar", {K("Ctrl+Shift+E")},
                [this] { onBuffer([this](Buffer *b) { revealInSidebar(b); }); });
        command("View", "Panel", {K("Ctrl+J")}, [this] {
            if (panel->isVisible()) {
                panel->hide();
                if (current()) current()->setFocus();
            } else {
                showPanel(panel->currentIndex());
                if (panel->currentIndex()>=2) panel->currentWidget()->setFocus();
            }
        });
        command("View", "Project Tasks and File TODOs", {K("Ctrl+Shift+T")}, [this] { showProject(0); });
        command("View", "Commit History", {K("Ctrl+Shift+G")}, [this] { showProject(1); });
        command("File", "Commit…", {}, [this] { openCommit(); });
        command("Go", "Show Change on This Line", {}, [this] {
            onBuffer([this](Buffer *b) { showChange(b, b->changeAt(b->textCursor().blockNumber())); });
        });
        command("View", "Problems", {K("Ctrl+Shift+M")}, [this] { showPanel(0); });
        previewAction = toggle("View", "Markdown Preview", {K("Ctrl+Shift+V")}, false, [this](bool on) {
            preview->setVisible(on);
            if (on && editorRow->sizes().value(1) < 80)
                editorRow->setSizes({editorRow->width() / 2, editorRow->width() / 2});
            updatePreview();
        });
        menus["View"]->addSeparator();
        command("View", "Fold", {K("Ctrl+Shift+[")}, [this] { onBuffer([this](Buffer *b) { if (!b->foldHere()) message("Nothing to fold here"); }); });
        command("View", "Unfold", {K("Ctrl+Shift+]")}, [this] { onBuffer([this](Buffer *b) { if (!b->unfoldHere()) message("Nothing is folded here"); }); });
        command("View", "Fold All", {K("Ctrl+K, Ctrl+0")}, [this] { onBuffer([this](Buffer *b) { if (!b->foldAll()) message("Nothing to fold in this file"); }); });
        command("View", "Unfold All", {K("Ctrl+K, Ctrl+9")}, [this] { onBuffer([](Buffer *b) { b->unfoldAll(); }); });
        authorAction = toggle("View", "Line Author", {K("Ctrl+K, Ctrl+B")}, settings.value("lineAuthor", false).toBool(), [this](bool on) { switchAuthor(on); });
        pinsAction = toggle("View", "Function at the Top", {}, settings.value("pinBlocks", false).toBool(), [this](bool on) {
            settings.setValue("pinBlocks", on);
            for (auto b : views()) b->setPins(on);
        });
        marksAction = toggle("View", "Marks on the Scroll Bar", {}, settings.value("scrollMarks", true).toBool(), [this](bool on) {
            settings.setValue("scrollMarks", on);
            for (auto b : views()) b->setMarksOn(on);
        });
        command("View", "Commit of This Line…", {}, [this] { openAuthor(); });
        authorTimer.setSingleShot(true);
        authorTimer.setInterval(120);
        connect(&authorTimer, &QTimer::timeout, this, [this] { askAuthor([this] { showAuthor(); }); });
        wrapAction = toggle("View", "Word Wrap", {K("Alt+Z")}, settings.value("wrap", false).toBool(), [this](bool on) {
            settings.setValue("wrap", on);
            for (auto b : views())
                b->setWrap(on);
            if (settingsDialog) settingsDialog->refreshValues();
        });
        whitespaceAction = toggle("View", "Show Whitespace", {}, settings.value("whitespace", false).toBool(),
                                  [this](bool on) {
                                      settings.setValue("whitespace", on);
                                      for (auto b : views())
                                          b->setWhitespace(on);
                                      if (settingsDialog) settingsDialog->refreshValues();
                                  });
        guidesAction = toggle("View", "Indent Guides", {}, settings.value("guides", true).toBool(), [this](bool on) {
            settings.setValue("guides", on);
            for (auto b : views()) {
                b->guides = on;
                b->refreshGutter();
            }
            if (settingsDialog) settingsDialog->refreshValues();
        });
        rulerAction = toggle("View", QString("Ruler at Column %1").arg(rulerColumn), {}, settings.value("ruler", false).toBool(), [this](bool on) {
            settings.setValue("ruler", on);
            for (auto b : buffers()) {
                b->ruler = rulerFor(b);
                b->refreshGutter();
            }
            if (settingsDialog) settingsDialog->refreshValues();
        });
        hiddenAction = toggle("View", "Show Hidden Files in Sidebar", {}, settings.value("workspace/showHidden", false).toBool(), [this](bool on) {
            settings.setValue("workspace/showHidden", on);
            fsModel->setFilter(QDir::AllEntries | QDir::NoDotAndDotDot | (on ? QDir::Hidden : QDir::Filters()));
            if (settingsDialog) settingsDialog->refreshValues();
        });
        if (hiddenAction->isChecked())
            fsModel->setFilter(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden);
        menus["View"]->addSeparator();
        command("View", "Split Editor", {K("Ctrl+\\")}, [this] { splitEditor(); });
        command("View", "Move Tab to the Other Side", {}, [this] { onBuffer([this](Buffer *b) { moveAcross(b); }); });
        command("View", "Work on the Other Side", {K("Ctrl+K, Ctrl+W")}, [this] {
            if (!split()) return message("There is one side · Ctrl+\\ opens the other");
            activate(otherSide());
            current()->setFocus();
        });
        command("View", "One Side Again", {}, [this] { joinSides(); });
        command("View", "Zoom In", {K::ZoomIn, K("Ctrl+=")}, [this] { applyZoom(1); });
        command("View", "Zoom Out", {K::ZoomOut}, [this] { applyZoom(-1); });
        command("View", "Reset Zoom", {K("Ctrl+0")}, [this] { applyZoom(0); });
        menus["View"]->addSeparator();
        command("View", "Language Mode…", {K("Ctrl+K, M")}, [this] { pickLanguage(); });
        command("View", "Indentation…", {}, [this] { pickIndent(); });
        command("View", "Toggle Line Endings (LF/CRLF)", {}, [this] { toggleLineEnds(); });
        // Go
        command("Go", "Go to File…", {K("Ctrl+P")}, [this] { palette->open(""); });
        command("Go", "Go to Line…", {K("Ctrl+G")}, [this] { palette->open(":"); });
        command("Go", "Go to Definition", {K("F12")}, [this] { lookup(false); });
        command("Go", "Find References", {K("Shift+F12")}, [this] { languageAction("references"); });
        command("Go", "Rename Symbol…", {K("F2")}, [this] { languageAction("rename"); });
        command("Go", "Signature Help", {K("Ctrl+Shift+Space")}, [this] { languageAction("signatureHelp"); });
        command("Go", "Code Actions…", {K("Ctrl+.")}, [this] { languageAction("codeAction"); });
        command("Go", "Trigger Completion", {K("Ctrl+Space")}, [this] { lookup(true); });
        command("Go", "Back", {K("Alt+Left"), K("Ctrl+Alt+-")}, [this] { travel(back, forward); });
        command("Go", "Forward", {K("Alt+Right"), K("Ctrl+Shift+-")}, [this] { travel(forward, back); });
        menus["Go"]->addSeparator();
        command("Go", "Next Problem", {K("F8")}, [this] { nextProblem(1); });
        command("Go", "Previous Problem", {K("Shift+F8")}, [this] { nextProblem(-1); });
        command("Go", "Next Tab", {K("Ctrl+Tab"), K("Ctrl+PgDown")},
                [this] { tabs->setCurrentIndex((tabs->currentIndex() + 1) % tabs->count()); });
        command("Go", "Previous Tab", {K("Ctrl+Shift+Tab"), K("Ctrl+PgUp")},
                [this] { tabs->setCurrentIndex((tabs->currentIndex() + tabs->count() - 1) % tabs->count()); });
        for (int i = 1; i <= 9; ++i) {
            auto a = new QShortcut(QKeySequence(QString("Alt+%1").arg(i)), this);
            connect(a, &QShortcut::activated, this, [this, i] {
                tabs->setCurrentIndex(i == 9 ? tabs->count() - 1 : qMin(i - 1, tabs->count() - 1));
            });
        }
        menus["Go"]->addSeparator();
        command("Go", welesZoria ? "STYX: Send Selection" : "Open Selection", {K("Ctrl+Return"), K("Ctrl+Enter")},
                [this] { onBuffer([this](Buffer *b) { route(b); }); });
        command("Go", "File Outline", {K("Ctrl+Shift+O")}, [this] { outline(); });
        const char *desk = welesZoria ? "ZORIA" : "Go";
        if (welesZoria) command("ZORIA", "Reveal in INDEX", {}, [this]{ revealFile(); });
        command("View", "Toggle Terminal", {K("Ctrl+`"), K("Ctrl+Alt+T")}, [this]{ openTerminal(); });
        command(desk, "External Terminal in Project", {}, [this]{ externalTerminal(); });
        command(desk, "Copy File and Line", {K("Ctrl+Alt+C")}, [this]{ copyLocation(); });
        if (welesZoria) {
            command("ZORIA", "Add Selection to Today…", {}, [this]{ desktopTask(); });
        }
        // Debug
        command("Debug", "Run File", {K("Ctrl+F5")}, [this] { runFile(); });
        command("Debug", "Stop Running", {K("Shift+F5")}, [this] {
#ifdef WELES_VTERM
            if (runView && runView->running()) return runView->stop();
#endif
            message("Nothing is running");
        });
        menus["Debug"]->addSeparator();
        command("Debug", "Debug Executable…", {K("F5")}, [this] { debugProgram(); });
        // Assistant
        command("Assistant", "Open Assistant", {K("Ctrl+K, Ctrl+A")}, [this] { showAi(); });
        command("Assistant", "Ask About Selection", {K("Ctrl+K, Ctrl+Q")}, [this] { askAboutSelection(); });
        command("Assistant", "MI · Complete Line…", {K("Ctrl+K, Ctrl+J")}, [this] { requestEdit(true); });
        command("Assistant", "Cancel MI Edit", {}, [this] { stopEdit(); });
        command("Assistant", "Rewrite Selection…", {K("Ctrl+K, Ctrl+I")}, [this] { requestEdit(false); });
        command("Assistant", "Insert Code from Last Answer", {}, [this] { insertAiCode(); });
        menus["Assistant"]->addSeparator();
        command("Assistant", "Choose Model…", {}, [this] { pickAiModel(); });
        command("Assistant", "New Chat", {}, [this] { aiPanel->clear(); });
        menus["Assistant"]->addSeparator();
        command("Assistant", "Assistant Settings…", {}, [this] { openSettings(3); });
        // Settings (categorized preferences dialog + essential quick switches)
        command("Settings", "Preferences…", {K::Preferences, K("Ctrl+,")}, [this] { openSettings(); });
        menus["Settings"]->addSeparator();
        command("Settings", "Editor & Formatting…", {}, [this] { openSettings(0); });
        command("Settings", "Appearance & Themes…", {}, [this] { openSettings(1); });
        command("Settings", welesZoria ? "ZORIA & Workspace…" : "Workspace…", {}, [this] { openSettings(2); });
        command("Settings", "Assistant & Models…", {}, [this] { openSettings(3); });
        command("Settings", "Accounts & TUI Apps…", {}, [this] { openSettings(4); });
        menus["Settings"]->addSeparator();
        command("Settings", "Theme…", {K("Ctrl+K, Ctrl+T")}, [this] { pickLook(); });
        command("Settings", "Syntax Theme…", {}, [this] { pickSyntaxTheme(); });
        command("Settings", "Edit Shortcuts…", {}, [this] { editKeys(); });
        command("Settings", "Reload Shortcuts", {}, [this] { loadKeys(true); });
        scriptsMenu = menus["Settings"]->addMenu("Scripts");
        scriptsMenu->menuAction()->setVisible(false);
        command("Settings", "New JSON Theme…", {}, [this] { createLook(); });
        viAction = toggle("Settings", "Vi Mode", {K("Ctrl+K, Ctrl+V")}, settings.value("vi", false).toBool(), [this](bool on) {
            settings.setValue("vi", on);
            for (auto b : views())
                if (auto vi = viOf(b)) {
                    b->oneCursor();
                    vi->setEnabled(b->viKeys = on);
                }
            updateViStatus();
            message(on ? "Vi mode on · i inserts, Esc returns to normal, : runs a command" : "Vi mode off");
            if (center->currentWidget() == welcome) welcome->refresh();
            if (settingsDialog) settingsDialog->refreshValues();
        });
        if (welesZoria)
            zoriaPanelAction = toggle("Settings", "Show ZORIA Panel", {}, zoriaPanelEnabled, [this](bool on) {
                setZoriaPanel(on);
            });
        // Help
        command("Help", "Welcome", {}, [this] { showWelcome(); });
        command("Help", "First Steps", {}, [this] { firstSteps(); })->setVisible(settings.value("learn/on", true).toBool());
        command("Help", "Keyboard Shortcuts", {}, [this] { openSettings(5); });
        command("Help", "About Weles", {}, [this] {
            prompt->choose(welesZoria ? "Weles — ZORIA's text and code editor" : "Weles — text and code editor",
                           "Ctrl+P files · Ctrl+Shift+P commands · Ctrl+, settings · Ctrl+B sidebar · Ctrl+Shift+F search\n\n"
                           "Language servers when installed: clangd, pyright/pylsp, rust-analyzer, gopls, "
                           "typescript-language-server, bash-language-server, lua-language-server, zls, qmlls.\n\n"
                           + QString(welesZoria ? "STYX: a right click on a selection shows where it can go; Ctrl+Enter sends it to the first."
                                                : "Ctrl+Enter on a file name or a link opens it.")
                           + " Vi mode: Settings → Vi Mode.", {"OK"});
        });
        hints->add("undo", named("Undo"));
        hints->add("run", named("Run File"));
        hints->add("problem", named("Next Problem"));
        hints->add("commands", named("Command Palette…"));
        hints->add("move", named("Move Line Up"), "Alt+↑ ↓");
        hints->setOn(settings.value("learn/on", true).toBool());
        setAiEnabled(aiEnabled);
        if (welesZoria && !zoriaPanelEnabled) {
            menus["ZORIA"]->menuAction()->setVisible(false);
            for (auto a : menus["ZORIA"]->actions())
                a->setEnabled(false);
        }
    }
    QToolButton *toolButton(const QString &text, const QString &tip, bool checkable = false) {
        auto b = new QToolButton;
        b->setText(text);
        b->setToolTip(tip);
        b->setCheckable(checkable);
        b->setAutoRaise(true);
        b->setFocusPolicy(Qt::NoFocus);
        return b;
    }
    void buildFindBar() {
        findBar->setObjectName("findbar");
        auto layout = new QVBoxLayout(findBar);
        layout->setContentsMargins(8, 6, 8, 6);
        layout->setSpacing(4);
        auto findRow = new QHBoxLayout;
        findBox->setPlaceholderText("Find");
        findCase->setText("Aa");
        findCase->setToolTip("Match case");
        findWord->setText("ab");
        findWord->setToolTip("Whole word");
        findRegexButton->setText(".*");
        findRegexButton->setToolTip("Regular expression");
        for (auto b : {findCase, findWord, findRegexButton}) {
            b->setCheckable(true);
            b->setFocusPolicy(Qt::NoFocus);
            connect(b, &QToolButton::toggled, this, [this] { updateFind(); });
        }
        auto prev = toolButton("↑", "Previous match (Shift+Enter)"), next = toolButton("↓", "Next match (Enter)"),
             close = toolButton("✕", "Close (Esc)");
        connect(prev, &QToolButton::clicked, this, [this] { findNext(true); });
        connect(next, &QToolButton::clicked, this, [this] { findNext(false); });
        connect(close, &QToolButton::clicked, this, [this] { closeFind(); });
        findCount->setMinimumWidth(90);
        findRow->addWidget(findBox, 1);
        for (auto w : std::initializer_list<QWidget *>{findCase, findWord, findRegexButton, findCount, prev, next, close})
            findRow->addWidget(w);
        layout->addLayout(findRow);
        auto replaceLayout = new QHBoxLayout(replaceRow);
        replaceLayout->setContentsMargins(0, 0, 0, 0);
        replaceBox->setPlaceholderText("Replace   ($1 or \\1 for groups with .*)");
        auto one = toolButton("Replace", "Replace this match"), all = toolButton("All", "Replace all (Ctrl+Alt+Enter)");
        connect(one, &QToolButton::clicked, this, [this] { replaceOne(); });
        connect(all, &QToolButton::clicked, this, [this] { replaceAll(); });
        replaceLayout->addWidget(replaceBox, 1);
        replaceLayout->addWidget(one);
        replaceLayout->addWidget(all);
        layout->addWidget(replaceRow);
        findBar->hide();
        connect(findBox, &QLineEdit::textChanged, this, [this] {
            updateFind();
            findNext(false, true);
        });
        findBox->installEventFilter(this);
        replaceBox->installEventFilter(this);
    }
    bool eventFilter(QObject *obj, QEvent *e) override {
        if (obj == editTarget && e->type() == QEvent::KeyPress) {
            auto k = static_cast<QKeyEvent *>(e);
            if (k->key() == Qt::Key_Escape) {
                // Vi handles both cancellation and the mode transition on this same key.
                if (auto vi = viOf(editTarget); vi && vi->enabled()) return false;
                stopEdit();
                return true;
            }
            if (k->key() == Qt::Key_Tab && !k->modifiers() && !editTarget->ghost.isEmpty()) {
                auto b = editTarget.data();
                auto text = b->ghost;
                stopEdit();
                auto c = b->textCursor();
                c.beginEditBlock();
                c.insertText(text);
                c.endEditBlock();
                b->setTextCursor(c);
                return true;
            }
        }
        if (trail && (obj == pagesOf(left) || obj == pagesOf(right)) && (e->type() == QEvent::Resize || e->type() == QEvent::Show))
            positionTrail();
        if ((obj == findBox || obj == replaceBox) && e->type() == QEvent::KeyPress) {
            auto k = static_cast<QKeyEvent *>(e);
            if (k->key() == Qt::Key_Escape) {
                closeFind();
                return true;
            }
            if (k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) {
                if (obj == replaceBox)
                    (k->modifiers() & Qt::ControlModifier) ? replaceAll() : replaceOne();
                else if (!findNext(k->modifiers() & Qt::ShiftModifier))
                    message("No matches");
                return true;
            }
        }
        if (obj == sides->handle(1) && e->type() == QEvent::MouseButtonDblClick) {
            evenSides();
            return true;
        }
        if ((obj == left->tabBar() || obj == right->tabBar()) && dropSide &&
            (e->type() == QEvent::MouseButtonPress || e->type() == QEvent::MouseMove || e->type() == QEvent::MouseButtonRelease))
            dragTab(static_cast<QTabBar *>(obj), e);
        if ((obj == left->tabBar() || obj == right->tabBar()) && e->type() == QEvent::MouseButtonRelease) {
            auto m = static_cast<QMouseEvent *>(e);
            if (m->button() == Qt::MiddleButton) {
                auto side = obj == left->tabBar() ? left : right;
                if (const int i = side->tabBar()->tabAt(m->position().toPoint()); i >= 0)
                    closeTab(static_cast<Buffer *>(side->widget(i)));
                return true;
            }
        }
        if (obj == commitMessage && (e->type() == QEvent::KeyPress || e->type() == QEvent::ShortcutOverride)) {
            const auto k = static_cast<QKeyEvent *>(e);
            if ((k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) && k->modifiers().testFlag(Qt::ControlModifier)) {
                e->accept();                         // this key, and not the menu's Ctrl+Enter
                if (e->type() == QEvent::KeyPress) commitTicked();
                return true;
            }
        }
        if ((obj == left->tabBar() || obj == right->tabBar()) && e->type() == QEvent::MouseButtonDblClick) {
            if (static_cast<QTabBar *>(obj)->tabAt(static_cast<QMouseEvent *>(e)->position().toPoint()) < 0) {
                activate(obj == left->tabBar() ? left : right);
                openFile();
                return true;
            }
        }
        return QMainWindow::eventFilter(obj, e);
    }
    void buildPanel() {
        panel->setObjectName("panel");
        panel->setDocumentMode(true);
        panel->tabBar()->setDrawBase(false);
        auto hidePanel = new QToolButton;
        hidePanel->setText("⌄");
        hidePanel->setToolTip("Hide panel (Ctrl+J)");
        connect(hidePanel,&QToolButton::clicked,this,[this]{ panel->hide(); if (current()) current()->setFocus(); });
        panel->setCornerWidget(hidePanel);
        connect(panel,&QTabWidget::currentChanged,this,[this](int i){ if (i>=2) panel->currentWidget()->setFocus(); });
        problems->setObjectName("diagnostics");
        auto listed = new QWidget;
        auto pile = new QVBoxLayout(listed);
        pile->setContentsMargins(0, 0, 0, 0);
        pile->setSpacing(0);
        pile->addWidget(problems, 1);
        pile->addWidget(problemCard);
        connect(problems, &QListWidget::currentItemChanged, this, [this] { showProblem(); });
        panel->addTab(listed, "Problems");
        auto page = new QWidget;
        page->setObjectName("searchpage");
        auto layout = new QVBoxLayout(page);
        layout->setContentsMargins(8, 6, 8, 4);
        auto row = new QHBoxLayout;
        searchBox->setPlaceholderText("Search in folder   (Enter)");
        searchGlob->setPlaceholderText("files to include, e.g. *.cpp, src/*");
        searchGlob->setMaximumWidth(260);
        searchCase->setText("Aa");
        searchCase->setToolTip("Match case");
        searchRegex->setText(".*");
        searchRegex->setToolTip("Regular expression");
        searchWord->setText("ab");
        searchWord->setToolTip("Whole words");
        for (auto b : {searchCase, searchWord, searchRegex}) {
            b->setCheckable(true);
            b->setFocusPolicy(Qt::NoFocus);
            connect(b, &QToolButton::toggled, this, [this] { if (results->topLevelItemCount()) runSearch(); });
        }
        folderReplace->setObjectName("folderReplace");
        folderReplace->setPlaceholderText("Replace with");
        folderReplace->hide();
        row->addWidget(searchBox, 1);
        row->addWidget(folderReplace, 1);
        row->addWidget(searchCase);
        row->addWidget(searchWord);
        row->addWidget(searchRegex);
        row->addWidget(searchGlob);
        layout->addLayout(row);
        results->setObjectName("searchResults");
        results->setHeaderHidden(true);
        results->setUniformRowHeights(true);
        results->setItemDelegate(placeRows);
        placeRows->place = [this](int i) { return i >= 0 && i < places.size() ? &places[i] : nullptr; };
        placeRows->with = [this](const weles::Place &p) { return placedText(p); };
        layout->addWidget(results, 1);
        auto foot = new QHBoxLayout;
        foot->setContentsMargins(4, 2, 0, 4);
        searchStatus->setTextFormat(Qt::PlainText);
        searchStatus->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        replaceButton->setObjectName("replaceButton");
        takeBackButton->setObjectName("takeBackButton");
        takeBackButton->setToolTip("Every file as it was before this replace. Kept until the next one, or until Weles closes.");
        foot->addWidget(searchStatus, 1);
        foot->addWidget(takeBackButton);
        foot->addWidget(replaceButton);
        layout->addLayout(foot);
        replaceButton->hide();
        takeBackButton->hide();
        connect(replaceButton, &QPushButton::clicked, this, [this] { replaceInFolder(); });
        connect(takeBackButton, &QPushButton::clicked, this, [this] { takeReplaceBack(); });
        connect(folderReplace, &QLineEdit::textChanged, this, [this] { results->viewport()->update(); });
        connect(folderReplace, &QLineEdit::returnPressed, this, [this] { if (!results->topLevelItemCount()) runSearch(); });
        placeTimer.setSingleShot(true);
        connect(&placeTimer, &QTimer::timeout, this, [this] { countPlaces(); });
        connect(results, &QTreeWidget::itemChanged, this, [this] {
            placeTimer.start(0);
            ticking = true;                      // the click that ticks a row does not also open its file
            QTimer::singleShot(0, this, [this] { ticking = false; });
        });
        panel->addTab(page, "Search");
        connect(searchBox, &QLineEdit::returnPressed, this, [this] { runSearch(); });
        connect(searchGlob, &QLineEdit::returnPressed, this, [this] { runSearch(); });
        connect(results, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) {
            const auto path = item->data(0, Qt::UserRole).toString();
            if (path.isEmpty() || ticking)
                return;
            pushSpot();
            if (auto b = openFile(path)) {
                auto block = b->document()->findBlockByNumber(item->data(0, Qt::UserRole + 1).toInt());
                QTextCursor c(block);
                c.setPosition(block.position() + item->data(0, Qt::UserRole + 2).toInt());
                c.setPosition(c.position() + item->data(0, Qt::UserRole + 3).toInt(), QTextCursor::KeepAnchor);
                b->setTextCursor(c);
                b->centerCursor();
                b->setFocus();
            }
        });
        connect(results, &QTreeWidget::itemClicked, results, &QTreeWidget::itemActivated);
        connect(problems, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
            pushSpot();
            if (auto b = openFile(item->data(Qt::UserRole).toString()))
                b->go(item->data(Qt::UserRole + 1).toJsonObject());
        });
        panel->hide();
    }
    void buildSidebar() {
        sidebar->setObjectName("sidebar");
        auto layout = new QVBoxLayout(filesPage);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        sidebarTitle->setObjectName("sidebarTitle");
        layout->addWidget(sidebarTitle);
        layout->addWidget(tree, 1);
        fsModel->setFilter(QDir::AllEntries | QDir::NoDotAndDotDot);
        fsModel->setReadOnly(true);
        tree->setModel(fsModel);
        tree->setItemDelegate(new ProjectDelegate(tree));
        for (int i = 1; i < fsModel->columnCount(); ++i)
            tree->hideColumn(i);
        tree->setHeaderHidden(true);
        tree->setAnimated(true);
        tree->setIndentation(14);
        tree->setUniformRowHeights(true);
        tree->setSortingEnabled(true);
        tree->sortByColumn(0, Qt::AscendingOrder);
        tree->setContextMenuPolicy(Qt::CustomContextMenu);
        tree->setDragDropMode(QAbstractItemView::DragOnly);
        connect(tree, &QTreeView::customContextMenuRequested, this, [this](const QPoint &p) { treeMenu(p); });
        connect(tree, &QTreeView::activated, this, [this](const QModelIndex &index) {
            if (!fsModel->isDir(index)) {
                pushSpot();
                openFile(fsModel->filePath(index));
            }
        });
        connect(tree, &QTreeView::clicked, this, [this](const QModelIndex &index) {
            if (fsModel->isDir(index))
                tree->setExpanded(index, !tree->isExpanded(index));
            else {
                pushSpot();
                openFile(fsModel->filePath(index));
            }
        });
        sidebar->hide();
    }
    void buildStatusBar() {
        statusBar()->setSizeGripEnabled(false);
        statusBar()->addWidget(diagButton);
        statusBar()->addWidget(hints);
        hints->hide();
        for (auto b : {foldButton, serverButton, posButton, indentButton, eolButton, langButton, styleButton})
            statusBar()->addPermanentWidget(b);
        statusBar()->addPermanentWidget(viLabel);   // permanent: a passing message does not cover the mode
        viLabel->hide();
        for (auto b : {foldButton, diagButton, branchButton, serverButton, langButton, indentButton, eolButton, posButton, styleButton}) {
            b->setAutoRaise(true);
            b->setFocusPolicy(Qt::NoFocus);
        }
        diagButton->setText("⊗ 0   ⚠ 0");
        diagButton->setToolTip("Problems (Ctrl+Shift+M)");
        branchButton->setToolTip("Git changes and history (Ctrl+Shift+G)");
        connect(branchButton, &QToolButton::clicked, this, [this] { showProject(1); });
        branchButton->hide();
        serverButton->setToolTip("Language server");
        langButton->setToolTip("Language mode — click to change");
        indentButton->setToolTip("Indentation — click to change");
        eolButton->setToolTip("Line endings — click to toggle LF/CRLF");
        connect(diagButton, &QToolButton::clicked, this, [this] { showPanel(0); });
        connect(styleButton, &QToolButton::clicked, this, [this] { current() && current()->notes.size() ? showPanel(0) : pickConvention(); });
        connect(langButton, &QToolButton::clicked, this, [this] { pickLanguage(); });
        connect(indentButton, &QToolButton::clicked, this, [this] { pickIndent(); });
        foldButton->setToolTip("Show every line");
        foldButton->hide();
        connect(foldButton, &QToolButton::clicked, this, [this] { onBuffer([](Buffer *b) { b->unfoldAll(); }); });
        connect(posButton, &QToolButton::clicked, this, [this] { palette->open(":"); });
        connect(eolButton, &QToolButton::clicked, this, [this] { toggleLineEnds(); });
    }
    void dragEnterEvent(QDragEnterEvent *e) override {
        if (e->mimeData()->hasUrls())
            e->acceptProposedAction();
    }
    void dropEvent(QDropEvent *e) override { openUrls(e->mimeData()->urls()); }
    void resizeEvent(QResizeEvent *e) override {
        QMainWindow::resizeEvent(e);
        if (auto finder = findChild<QToolButton *>("finder"))
            finder->setText(width() < 780 ? "Ctrl P" : "Go to file      Ctrl P");
        if (palette->isVisible())
            palette->open(QString());   // re-centre; the query is short-lived anyway
    }

public:
    // what every view of a file has
    void dress(Buffer *b) {
        b->autoClose = pairsAction->isChecked();
        b->guides = guidesAction->isChecked();
        b->setWrap(wrapAction->isChecked());
        b->setWhitespace(whitespaceAction->isChecked());
        b->diagnosticOverrides = selectedLook() ? selectedLook()->diagnostics : QJsonObject{};
        b->themedBase = !look.isEmpty();
        b->applyTheme(theme, fontSize(), syntaxTheme, editorFontFamily);
        b->wording = [this, b](const QJsonObject &d) { return plainWords(b, d); };
        b->pasted = [this, b](const QString &text) {
            if (text.count('\n') == 1 && text.endsWith('\n')) hints->offer("move", "Move a line up or down with");
            else if (text.contains('\n')) changedLines(b);
        };
        b->changeClicked = [this, b](int change) { showChange(b, change); };
        b->undone = [this, b] { if (b->file() == practiceTab) steps->tick(weles::FirstSteps::Undo); };
        b->route = [this, b] { route(b); };
#ifdef WELES_ZORIA
        b->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(b, &QWidget::customContextMenuRequested, this, [this, b](const QPoint &p) { styxMenu(b, p); });
#endif
        b->definition = [this] { lookup(false); };
        b->completionRequested = [this](bool manual) { lookup(true, manual); };
        b->hover = [this, b](QPoint global, int line, int col, QString diag) { hoverAt(b, global, line, col, diag); };
        b->openUrls = [this](QList<QUrl> urls) { openUrls(urls); };
        b->zoomed = [this](int d) { applyZoom(d); };
        b->cursorsChanged = [this, b] {
            if (b != current()) return;
            refresh();
            if (b->cursors() == 2) message("Esc keeps the first cursor");
        };
        b->foldsChanged = [this, b] { if (b == current()) showFolds(); };
        b->unsavedChanged = [this, b] { if (b == current()) { showUnsaved(); showAuthor(); } };
        b->noteClicked = [this] { openAuthor(); };
        b->setMarksOn(marksAction->isChecked());
        b->setPins(pinsAction->isChecked());
        b->jump = [this, b](int line) {
            if (b != current()) bring(b);
            pushSpot();
            b->goToLine(line);
        };
        connect(b, &Buffer::cursorPositionChanged, this, [this, b] {
            if (b == current())
                refresh();
        });
        connect(b, &Buffer::selectionChanged, this, [this, b] {
            if (b == current())
                refresh();
        });
        b->focused = [this, b] { if (auto side = sideOf(b); side && side != tabs && !moving) activate(side); };
    }
    Buffer *openFile(QString path = {}, bool allowNew = false) {
        if (path.isEmpty() && center->currentWidget() == welcome && untouched() && current()) {
            leaveWelcome();   // the empty tab behind the welcome page is the new file
            return current();
        }
        QByteArray bytes;
        bool creating = false;
        if (!path.isEmpty()) {
            QFileInfo info(path);
            if (info.isDir()) {
                setRoot(path);
                return nullptr;
            }
            creating = allowNew && !info.exists() && !info.isSymLink() && info.dir().exists();
            if (!creating && (!info.isFile() || info.size() > 16 * 1024 * 1024)) {
                message("Expected a text file up to 16 MiB: " + path);
                return nullptr;
            }
            path = creating ? info.absoluteFilePath() : info.canonicalFilePath();
            for (auto b : buffers())
                if (b->path == path) {
                    if (center->currentWidget() == welcome) leaveWelcome();
                    b = bring(b);
                    b->setFocus();
                    return b;
                }
            if (!creating) {
                QFile f(path);
                if (!f.open(QIODevice::ReadOnly)) {
                    message(f.errorString());
                    return nullptr;
                }
                bytes = f.readAll();
                if (f.error() != QFile::NoError || bytes.contains('\0') || !bytes.isValidUtf8()) {
                    message("Cannot read as UTF-8: " + path);
                    return nullptr;
                }
            }
        }
        // an untouched Untitled tab gives way to the file that is opened
        Buffer *spare = nullptr;
        if (!path.isEmpty() && views().size() == 1 && current()->path.isEmpty() && !current()->document()->isModified() &&
            current()->document()->isEmpty())
            spare = current();
        auto b = new Buffer;
#ifdef WELES_ZORIA
        b->setProperty("welesId", ++nextWinId);
#endif
        b->newPath = creating;
        b->original = bytes;
        b->path = path;
        b->bom = bytes.startsWith(QByteArray::fromHex("efbbbf"));
        b->crlf = bytes.contains("\r\n");
        b->setPlainText(decode(bytes));
        b->document()->setModified(false);
        b->markSaved();
        b->detectLanguage();
        b->useTabs = defaultUseTabs;
        b->indentWidth = defaultIndentWidth;
        dress(b);
        b->styleTimer.setSingleShot(true);
        b->styleTimer.setInterval(500);
        connect(&b->styleTimer, &QTimer::timeout, b, [this, b] { checkStyleSoon(b); });
        applyConvention(b, true);
        if (creating) {
            b->crlf = b->project.crlf.value_or(false);
            b->bom = b->project.bom.value_or(false);
        }
        connect(b->document(), &QTextDocument::modificationChanged, this, [this, b](bool changed) {
            title(b);
            b->markUnsaved();
            if (!changed) recovery.forget(b);
        });
        connect(b->document(), &QTextDocument::contentsChange, this, [this, b](int pos, int removed, int added) {
#ifdef WELES_ZORIA
            fsChanged(b, pos, removed, added);
#else
            (void)pos;
#endif
            if (removed || added) recovery.touch(b);
            if ((removed || added) && themeDocument(b)) previewLookTimer.start();
            if ((removed || added) && !b->lang.isEmpty())
                b->debounce.start();
            if ((removed || added) && conventionOf(b)) b->styleTimer.start();
            if (b == practiceTab && !steps->done(weles::FirstSteps::Fix) && b->lines().contains(practice.mended)) steps->tick(weles::FirstSteps::Fix);
            if (inFront(b)) symbolTimer.start();
            if (inFront(b) && fileTaskStatus->isVisible()) todoTimer.start();
            if (inFront(b) && preview->isVisible())
                previewTimer.start();
            if (inFront(b) && findBar->isVisible())
                QTimer::singleShot(0, this, [this] { updateFind(); });
        });
        connect(&b->debounce, &QTimer::timeout, b, [this, b] { sync(b); });
        attachVi(b);
#ifdef WELES_ZORIA
        fsLog(b, "new");   // before the tab is added, which makes it the focus
#endif
        addPage(tabs, b);
        bring(b);
        if (spare)
            closeTab(spare);
        if (!path.isEmpty()) {
            if (auto saved = settings.value("cursor/" + path); saved.isValid()) {
                QTextCursor c(b->document());
                c.setPosition(qBound(0, saved.toInt(), b->document()->characterCount() - 1));
                b->setTextCursor(c);
                QTimer::singleShot(0, b, [b] { b->centerCursor(); });
            }
            restoreFolds(b);
            if (!creating) {
                remember(path);
                watch(path);
                refreshGit(b);
            }
            if (root.isEmpty() && autoGitRootEnabled)
                if (auto repo = gitRoot(path); !repo.isEmpty())
                    setRoot(repo, settings.value("sidebar", true).toBool());
        }
        refresh();
        updateTrail();
        if (!path.isEmpty() || views().size() > 1) center->setCurrentWidget(sides);
        updateWelcome();
        updateViStatus();
        b->setFocus();
        sync(b);
        return b;
    }
    void ensureDocument() { if (!current()) openFile(); }
    // ---- unsaved text a window left behind (weles_recover.hpp) --------------------------------------------------
    // Open it again as an unsaved change: Undo gives back what is on disk, and nothing on disk is touched.
    void restoreUnsaved(const weles::Unsaved &u) {
        auto blank = [this] { return untouched() && current() && center->currentWidget() != welcome ? current() : openFile(); };
        Buffer *b = u.path.isEmpty() ? blank() : openFile(u.path, true);
        const bool elsewhere = !u.path.isEmpty() && (!b || b->document()->isModified());
        if (elsewhere || !b) b = blank();      // its file cannot be opened, or is being edited: a tab of its own
        auto now = b->document()->toRawText().replace(QChar::ParagraphSeparator, '\n').replace(QChar::LineSeparator, '\n');
        if (now == u.text) {                   // saved after all
            weles::Recovery::discard(u);
            return;
        }
        QTextCursor c(b->document());
        c.beginEditBlock();
        c.select(QTextCursor::Document);
        c.insertText(u.text);
        c.endEditBlock();
        b->document()->setModified(true);
        b->crlf = u.crlf;
        b->bom = u.bom;
        // the file moved on since: what it holds now is not what this text came from, so saving asks
        if (!elsewhere && !u.path.isEmpty() && weles::digest(b->original) != u.base) b->original.clear();
#ifdef WELES_SYNTAX
        if (!u.syntax.isEmpty()) {
            b->syntaxName = u.syntax;
            if (b->lang.isEmpty() || b->lang == "plaintext") b->lang = languageOf(u.syntax);
            b->rehighlightDefinition();
        }
#endif
        c.setPosition(qBound(0, u.cursor, b->document()->characterCount() - 1));
        b->setTextCursor(c);
        QTimer::singleShot(0, b, [b] { b->centerCursor(); });
        if (elsewhere) message(u.name() + " could not take its changes back · restored in a new tab");
        recovery.adopt(b, u);
        center->setCurrentWidget(sides);
        title(b);
        refresh();
    }
    void recoverUnsaved(bool asked = false) {
        const auto left = recovery.left();
        if (left.isEmpty()) {
            recovery.release();
            if (asked) message("No unsaved changes left behind");
            return;
        }
        int answer = 1;                        // from the menu: straight to the review
        if (!asked) {
            QStringList names;
            for (const auto &u : left.mid(0, 6)) names << u.name() + " · " + QLocale().toString(u.at, QLocale::ShortFormat);
            if (left.size() > 6) names << QString("and %1 more").arg(left.size() - 6);
            answer = prompt->choose("Weles closed with unsaved changes", names.join('\n') +
                                    "\n\nRestored files open as unsaved. Nothing on disk changes until you save.",
                                    {"Restore", "Review…", "Not Now"});
        }
        auto chosen = left;
        bool discard = false;
        if (answer == 1) {
            weles::RecoverDialog dialog(left, Buffer::codeFont(theme, fontSize(), editorFontFamily), this);
            const int done = dialog.exec();
            chosen = dialog.picked();
            discard = done == weles::RecoverDialog::Discard;
            answer = discard || done == weles::RecoverDialog::Restore ? 0 : -1;
        }
        if (answer == 0) {
            for (const auto &u : chosen) discard ? weles::Recovery::discard(u) : restoreUnsaved(u);
            recovery.settle();                 // the new copies are written before the old folders are let go
        }
        recovery.release();
        updateWelcome();
    }
    void restoreSession() {
        if (!restoreSessionEnabled)
            return;
        const auto folder = settings.value("session/root").toString();
        if (!folder.isEmpty() && QFileInfo(folder).isDir())
            setRoot(folder, settings.value("sidebar", true).toBool());
        for (const auto &path : settings.value("session/files").toStringList())
            if (QFileInfo(path).isFile())
                openFile(path);
        const auto active = settings.value("session/current").toString();
        for (auto b : buffers())
            if (b->path == active)
                bring(b);
        restoreSides();
        if (!settings.value("outerRight").isNull())
            outer->restoreState(settings.value("outerRight").toByteArray());
        sidebar->setVisible(!root.isEmpty() && settings.value("sidebar", true).toBool());
        sidebarAction->setChecked(!sidebar->isHidden());
    }
    Weles() {
        // once: what MIN saved (theme, session, tabs, tasks) comes along; a key Weles has already set wins
        if (welesZoriaHome && !settings.value("migratedFromMin", false).toBool()) {   // MIN lived in ZORIA only
            QSettings legacy{"zoria", "min"};
            for (const auto &k : legacy.allKeys())
                if (!settings.contains(k)) settings.setValue(k, legacy.value(k));
            settings.setValue("migratedFromMin", true);
        }
        // MIN's JSON themes move to Weles's folder, once (a folder Weles already has stays as it is)
        if (const auto oldThemes = QFileInfo(themeDir).dir().path().replace("/zoria/weles", "/zoria/min") + "/themes";
            welesZoriaHome && !QFileInfo::exists(themeDir) && QFileInfo(oldThemes).isDir()) {
            QDir().mkpath(QFileInfo(themeDir).path());
            QDir().rename(oldThemes, themeDir);
        }
        setObjectName("weles");
        // An uninstalled checkout has no hicolor entry yet.
        const auto icons = QCoreApplication::applicationDirPath() + (welesZoriaHome ? "/../assets/app-icons/zoria-weles"
                                                                                   : "/../packaging/weles");
        QIcon mark;
        if (QFileInfo::exists(icons + ".svg")) {
            mark.addFile(icons + "-32.png", QSize(32, 32));
            mark.addPixmap(QPixmap(icons + ".svg"));
        }
        setWindowIcon(QIcon::fromTheme(WELES_ID, mark));
        setAcceptDrops(true);
        resize(1180, 780);
        if (auto g = settings.value("geometry").toByteArray(); !g.isEmpty())
            restoreGeometry(g);
        zoom = settings.value("zoom", 0).toInt();
        editorFontFamily = settings.value("editor/fontFamily").toString();
        defaultUseTabs = settings.value("editor/useTabs", false).toBool();
        defaultIndentWidth = settings.value("editor/indentWidth", 4).toInt();
        autoDetectIndent = settings.value("editor/autoDetectIndent", true).toBool();
        formatOnSave = settings.value("editor/formatOnSave", false).toBool();
        trimOnSave = settings.value("editor/trimOnSave", false).toBool();
        rulerColumn = qBound(40, settings.value("rulerColumn", 100).toInt(), 200);
        zoriaPanelEnabled = welesZoria && settings.value("ui/zoriaPanel", settings.value("ui/zaiacPanel", true)).toBool();
        showTrailEnabled = settings.value("ui/showTrail", true).toBool();
        showStatusBarEnabled = settings.value("ui/showStatusBar", true).toBool();
        restoreSessionEnabled = settings.value("session/restore", true).toBool();
        recovery.setEnabled(settings.value("session/recover", true).toBool(), {});
        recovery.failed = [this] { message("Could not keep a copy of unsaved changes · save often (is the disk full?)"); };
        autoGitRootEnabled = settings.value("workspace/autoGitRoot", true).toBool();
        welcomeEnabled = settings.value("welcome/enabled", true).toBool();
        aiEnabled = settings.value("ai/enabled", true).toBool();
        syntaxTheme = settings.value("syntaxTheme").toString();
        // until a theme is picked: the desktop's colours where a ZORIA desktop has written them, else Graphite
        look = settings.value("look", QFile::exists(apptheme::path()) ? "" : "graphite").toString();
        initLooks();
        if (syntaxTheme.isEmpty()) syntaxTheme = lookSyntax();   // the theme's own, until one is picked

        buildSidebar();
        buildProjectDock();
        buildPanel();
        buildFindBar();
        auto editorColumn = new QWidget;
        auto editorLayout = new QVBoxLayout(editorColumn);
        editorLayout->setContentsMargins(0, 0, 0, 0);
        editorLayout->setSpacing(0);
        sides->setObjectName("sides");
        sides->setChildrenCollapsible(false);
        sides->setHandleWidth(1);
        for (auto side : {left, right}) {
            prepareSide(side);
            sides->addWidget(side);
            sides->setStretchFactor(sides->indexOf(side), 1);
        }
        right->hide();
        sides->handle(1)->installEventFilter(this);
        sides->handle(1)->setToolTip("Double-click: both the same width");
        dropSide = new QLabel("Open on this side", this);
        dropSide->setObjectName("dropSide");
        dropSide->setAlignment(Qt::AlignCenter);
        dropSide->setAttribute(Qt::WA_TransparentForMouseEvents);
        dropSide->hide();
        center->addWidget(sides);
        center->addWidget(welcome);
        connect(center, &QStackedWidget::currentChanged, this, [this] {
            welcomeShown(center->currentWidget() == welcome);
            refresh();
        });
        editorRow->addWidget(center);
        editorRow->addWidget(preview);
        editorRow->addWidget(steps);
        editorRow->setChildrenCollapsible(false);
        preview->setOpenExternalLinks(true);
        preview->hide();
        editorLayout->addWidget(editorRow, 1);
        editorLayout->addWidget(findBar);
        column->addWidget(editorColumn);
        column->addWidget(panel);
        column->setStretchFactor(0, 1);
        outer->addWidget(column);
        outer->addWidget(sidebar);
        outer->setStretchFactor(0, 1);
        outer->setSizes({940, 240});
        setCentralWidget(outer);
        if (!settings.value("column").isNull())
            column->restoreState(settings.value("column").toByteArray());
        panel->hide();

        onPage([this] {
            if (current())
                current()->setFocus();
            followProject(current());
            refresh();
            updateFind();
            updatePreview();
            updateViStatus();
            if (center->currentWidget() == welcome && !untouched()) center->setCurrentWidget(sides);
        });
        buildMenus();
        loadKeys();
        connect(&keysWatcher, &QFileSystemWatcher::fileChanged, this, [this] { QTimer::singleShot(150, this, [this] { loadKeys(true); }); });
        connect(&keysWatcher, &QFileSystemWatcher::directoryChanged, this, [this] {
            if (QFileInfo::exists(weleskeys::path()) && !keysWatcher.files().contains(weleskeys::path()))
                QTimer::singleShot(150, this, [this] { loadKeys(true); });
        });
        buildStatusBar();
        buildChrome();
        buildWelcome();
        palette->commands = [this] { return commandItems(); };
        palette->files = [this] { return fileItems(); };
        palette->gotoLine = [this](int line, int col) {
            pushSpot();
            onBuffer([line, col](Buffer *b) { b->goToLine(qMax(0, line - 1), qMax(0, col - 1)); });
        };
        previewTimer.setSingleShot(true);
        previewTimer.setInterval(250);
        connect(&previewTimer, &QTimer::timeout, this, [this] { updatePreview(); });
        problemsTimer.setSingleShot(true);
        problemsTimer.setInterval(100);
        connect(&problemsTimer, &QTimer::timeout, this, [this] { updateProblems(); });
        connect(&watcher, &QFileSystemWatcher::fileChanged, this, [this](const QString &path) {
            QTimer::singleShot(120, this, [this, path] { changedOnDisk(path); });
        });
        themeChanged(apptheme::load());
        if (!themeWarning.isEmpty()) message(themeWarning);
        statusBar()->setVisible(showStatusBarEnabled && center->currentWidget() != welcome);
        connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
            if (state == Qt::ApplicationActive) followProject(current());
        });
        apptheme::watch(this, [this](auto t) { themeChanged(t); });
#if defined(WELES_ZORIA) && !defined(WELES_TEST)
        startFileServer();
        connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
            if (state == Qt::ApplicationActive) fsMakeCurrent();   // weles/current: the instance used last
        });
#endif
    }
    ~Weles() override {
        recovery.flush();
#ifdef WELES_ZORIA
        stopFileServer();
#endif
        *closing = true;
        for (auto p : findChildren<QProcess *>(QString(), Qt::FindDirectChildrenOnly)) {
            p->disconnect();
            if (p->state() != QProcess::NotRunning) {
                if (p->property("writes").toBool() && p->waitForFinished(5000)) continue;   // a commit is not cut in half
                p->kill();
                p->waitForFinished(500);
            }
        }
        for (auto &t : threads)
            if (t)
                t->wait();
    }
};

#ifndef WELES_TEST
#include "weles_tui.hpp"
int main(int argc, char **argv) {
    if (argc > 1 && QByteArray(argv[1]) == "--tui-app") {
        QStringList args;
        for (int i = 2; i < argc; ++i) args << QString::fromLocal8Bit(argv[i]);
        int count = 1;
        QCoreApplication app(count, argv);
        return tapp::cli(args);
    }
    QStringList args;
    for (int i = 1; i < argc; ++i) args << QString::fromLocal8Bit(argv[i]);
    bool tui = false, vi = false;
    while (!args.isEmpty() && args.first().startsWith('-')) {
        auto flag = args.takeFirst();
        if (flag == "--") break;
        if (flag == "--tui") tui = true;
        else if (flag == "--vi") vi = true;
        else if (flag == "--help" || flag == "-h") {
            puts("Weles · code editor\n  weles [--] [FILE[:LINE[:COLUMN]] ...]\n  weles --tui [--vi] [--] [FILE | DIRECTORY]\n"
                 "  weles [--tui] --debug PROGRAM [ARG ...]    Open GDB (run starts the program)\n"
                 "  weles --tui-app weles | list | add NAME PROGRAM [ARG ...] | remove NAME");
            return 0;
        } else if (flag == "--debug") {
            if (vi || args.isEmpty() || args.first().isEmpty()) {
                fputs("Usage: weles [--tui] --debug PROGRAM [ARG ...]\n", stderr);
                return 2;
            }
            if (tui && (!isatty(0) || !isatty(1))) {
                fputs("GDB TUI requires a terminal\n", stderr);
                return 2;
            }
            const auto gdb = QStandardPaths::findExecutable("gdb");
            if (gdb.isEmpty()) { fputs("weles: install GDB first\n", stderr); return 127; }
            QList<QByteArray> bytes{QFile::encodeName(gdb)};
            for (const auto &arg : debuggerArgs(args, tui)) bytes << arg.toLocal8Bit();
            std::vector<char *> command;
            for (auto &item : bytes) command.push_back(item.data());
            command.push_back(nullptr);
            execv(command.front(), command.data());
            perror("weles: gdb");
            return 126;
        } else {
            fprintf(stderr, "weles: unknown option %s (see weles --help)\n", qPrintable(flag));
            return 2;
        }
    }
    if (vi && !tui) { fputs("Use weles --tui --vi for terminal Vi mode\n", stderr); return 2; }
    if (tui && (!isatty(0) || !isatty(1) || args.size() > 1)) {
        fputs("Usage in a terminal: weles --tui [--vi] [FILE | DIRECTORY]\n", stderr);
        return 2;
    }
    if (tui) { qputenv("QT_QPA_PLATFORM", "offscreen"); qputenv("QT_QPA_PLATFORMTHEME", "basic"); }
    // Paths after -- are literal, even when they happen to match a Qt platform option.
    int qtArgc = 1;
    QApplication app(qtArgc, argv);
    app.setApplicationName("Weles");
    app.setOrganizationName(WELES_HOME);
#ifdef WELES_ZORIA
    app.setDesktopFileName("zoria-weles");
#else
    app.setDesktopFileName("weles");   // on its own, and ZORIA's weles-plain: the entry named weles
#endif
    Weles win;
    if (tui) return WelesTui(win).run(args.value(0), vi);
    if (args.isEmpty())
        win.restoreSession();
    for (const auto &arg : args) {
        int line = 0, column = 0;
        const auto path = weles::filePlace(arg, line, column);
        if (auto b = win.openFile(path, true); b && line > 0) b->goToLine(line - 1, qMax(0, column - 1));
    }
    win.ensureDocument();
    win.show();
    QTimer::singleShot(0, &win, [&win] { win.recoverUnsaved(); });
    // WELES_SNAPSHOT=file.png: save the window as it looks after start, then quit (for checking a look without a desktop)
    auto snapshot = qEnvironmentVariable("WELES_SNAPSHOT");
    if (snapshot.isEmpty()) snapshot = qEnvironmentVariable("MIN_SNAPSHOT");
    if (!snapshot.isEmpty())
        QTimer::singleShot(qEnvironmentVariableIntValue("WELES_SNAPSHOT_DELAY") ?: 1500, &win, [&win, snapshot] {
            win.grab().save(snapshot);
            qApp->quit();
        });
    return app.exec();
}
#endif
