// SPDX-License-Identifier: MPL-2.0
// weles_recover.hpp — copies of unsaved text, so a crash, a killed process or a power cut costs seconds and not work.
// Every window keeps its copies in a folder of its own under ~/.local/state/<home>/weles-recovery: one JSON file per
// changed document, written two seconds after the first change that is not on it yet (ten for a document over 1 MiB) and
// removed when the document is saved, reverted or closed. The folder holds a lock file the window keeps locked
// (flock): the kernel lets go of it however the window ends, so a folder nobody holds was left behind by one that did
// not close, and the next window offers what is in it. A folder is private (0700): unsaved text can hold a secret.
#pragma once
#include "weles_home.hpp"
#include "weles_editor.hpp"
#include <QtWidgets>
#include <fcntl.h>
#include <functional>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace weles {

struct Unsaved {
    QString file;                      // the copy
    QString path, text, syntax, base;  // the document ("" for an untitled one), its text, what was on disk under it (SHA-256)
    QDateTime at;
    int cursor = 0;
    bool newPath = false, crlf = false, bom = false;
    QString name() const { return path.isEmpty() ? QStringLiteral("Untitled") : QFileInfo(path).fileName(); }
};

inline QString digest(const QByteArray &bytes) {
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}

// The changes between two texts as the lines of a diff: ' ', '-' or '+' and the line, with three lines around each
// change and "⋯" where unchanged lines are left out.
inline QStringList lineDiff(const QString &before, const QString &after) {
    const auto a = before.split('\n'), b = after.split('\n');
    int head = 0, tail = 0;
    while (head < a.size() && head < b.size() && a[head] == b[head]) ++head;
    while (tail < a.size() - head && tail < b.size() - head && a[a.size() - 1 - tail] == b[b.size() - 1 - tail]) ++tail;
    const int n = int(a.size()) - head - tail, m = int(b.size()) - head - tail;
    QStringList all;
    for (int i = 0; i < head; ++i) all << ' ' + a[i];
    if (qint64(n) * m <= 4000000) {
        // the longest common subsequence of what is left between the equal ends
        std::vector<int> best(size_t(n + 1) * size_t(m + 1), 0);
        auto at = [&](int i, int j) -> int & { return best[size_t(i) * size_t(m + 1) + size_t(j)]; };
        for (int i = n - 1; i >= 0; --i)
            for (int j = m - 1; j >= 0; --j)
                at(i, j) = a[head + i] == b[head + j] ? at(i + 1, j + 1) + 1 : qMax(at(i + 1, j), at(i, j + 1));
        int i = 0, j = 0;
        while (i < n || j < m) {
            if (i < n && j < m && a[head + i] == b[head + j]) { all << ' ' + a[head + i]; ++i; ++j; }
            else if (i < n && (j == m || at(i + 1, j) >= at(i, j + 1))) all << '-' + a[head + i++];
            else all << '+' + b[head + j++];
        }
    } else {                           // too much changed to line up: all of the old, then all of the new
        for (int i = 0; i < n; ++i) all << '-' + a[head + i];
        for (int j = 0; j < m; ++j) all << '+' + b[head + j];
    }
    for (int i = 0; i < tail; ++i) all << ' ' + a[a.size() - tail + i];

    std::vector<char> keep(size_t(all.size()), 0);
    for (int i = 0; i < all.size(); ++i)
        if (all[i][0] != ' ')
            for (int k = qMax(0, i - 3); k <= qMin(int(all.size()) - 1, i + 3); ++k) keep[size_t(k)] = 1;
    QStringList out;
    bool gap = false;
    for (int i = 0; i < all.size(); ++i) {
        if (keep[size_t(i)]) out << all[i];
        else if (!gap) out << QStringLiteral("⋯");
        gap = !keep[size_t(i)];
    }
    return out;
}

class Recovery : public QObject {
    QString home, own;                 // where the windows' folders are, and this window's (made with its first copy)
    int lock = -1, next = 0;
    bool on = true, stopped = false, complained = false;
    QTimer timer;
    QSet<Buffer *> waiting;
    QHash<Buffer *, QString> files;    // the copy each changed document has
    QHash<QString, int> claimed;       // folders left behind that this window holds while it asks about them
    QThreadPool pool;                  // one thread: a document's writes and its removal keep their order

    static int grab(const QString &dir) {
        const int fd = ::open(QFile::encodeName(dir + "/lock").constData(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
        if (fd < 0) return -1;
        if (::flock(fd, LOCK_EX | LOCK_NB) == 0) return fd;
        ::close(fd);
        return -1;
    }
    static void clear(const QString &dir) {   // a folder without copies; one that still holds something stays
        if (!QDir(dir).entryList({"*.json"}, QDir::Files).isEmpty()) return;
        QFile::remove(dir + "/lock");
        QDir().rmdir(dir);
    }
    bool ready() {
        if (!own.isEmpty()) return true;
        if (!QDir().mkpath(home)) return false;
        ::chmod(QFile::encodeName(home).constData(), 0700);
        // locked before it has its name: a window starting now cannot take it for one left behind
        const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const auto making = home + "/." + id;
        if (::mkdir(QFile::encodeName(making).constData(), 0700) != 0) return false;
        lock = grab(making);
        if (lock < 0 || !QDir().rename(making, home + "/" + id)) {
            if (lock >= 0) ::close(lock);
            lock = -1;
            clear(making);
            return false;
        }
        own = home + "/" + id;
        return true;
    }
    static bool write(const QString &file, const QJsonObject &o) {
        QSaveFile out(file);
        const auto bytes = QJsonDocument(o).toJson(QJsonDocument::Compact);
        return out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size() && out.commit();
    }
    void complain() {
        if (complained) return;
        complained = true;
        if (failed) failed();
    }
    void copy(Buffer *b, const QString &replaces = {}) {
        if (!ready()) return complain();
        auto &file = files[b];
        if (file.isEmpty()) file = own + "/" + QString::number(++next) + ".json";
        QJsonObject o{{"version", 1}, {"path", b->path}, {"syntax", b->syntaxName}, {"newPath", b->newPath},
                      {"crlf", b->crlf}, {"bom", b->bom}, {"cursor", b->textCursor().position()},
                      {"at", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}};
        // the text and the bytes are shared, not copied; the hash, the JSON and the disk are the thread's work
        auto raw = b->document()->toRawText();
        const auto original = b->original;
        const auto to = file;
        pool.start([this, o, raw, original, to, replaces]() mutable {
            raw.replace(QChar::ParagraphSeparator, '\n').replace(QChar::LineSeparator, '\n');
            o["text"] = raw;
            o["base"] = digest(original);
            if (write(to, o)) {
                if (!replaces.isEmpty()) QFile::remove(replaces);
            } else
                QMetaObject::invokeMethod(this, [this] { complain(); }, Qt::QueuedConnection);
        });
    }

public:
    std::function<void()> failed;      // a copy could not be written (told once)

    explicit Recovery(QObject *parent = nullptr) : QObject(parent) {
        home = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + "/" WELES_HOME "/weles-recovery";
        pool.setMaxThreadCount(1);
        timer.setSingleShot(true);
        connect(&timer, &QTimer::timeout, this, [this] { flush(); });
    }
    ~Recovery() override {
        pool.waitForDone();
        release();
        if (!own.isEmpty()) clear(own);
        if (lock >= 0) ::close(lock);
    }
    bool enabled() const { return on; }
    void setEnabled(bool v, const QList<Buffer *> &open) {
        on = v;
        for (auto b : open) v ? touch(b) : forget(b);
    }
    // the document changed: its copy is due. The first change starts the clock and the next ones do not push it back,
    // so steady typing is never more than one interval ahead of its copy.
    void touch(Buffer *b) {
        if (!on || stopped) return;
        waiting.insert(b);
        if (!timer.isActive()) timer.start(b->document()->characterCount() > 1024 * 1024 ? 10000 : 2000);
    }
    void flush() {
        timer.stop();
        if (!on || stopped) return;
        const auto due = std::exchange(waiting, {});
        for (auto b : due) {
            if (!b->document()->isModified() || (b->path.isEmpty() && b->document()->isEmpty())) forget(b);
            else copy(b);
        }
    }
    void forget(Buffer *b) {           // saved, reverted or closed
        waiting.remove(b);
        const auto file = files.take(b);
        if (!file.isEmpty()) pool.start([file] { QFile::remove(file); });
    }
    // the window closes and every document was asked about: what was not saved was meant to go
    void stop() {
        const auto open = files.keys();
        for (auto b : open) forget(b);
        waiting.clear();
        timer.stop();
        stopped = true;
    }
    void settle() { pool.waitForDone(); }

    // what windows that never closed left behind, the newest first. Their folders stay claimed until release().
    QList<Unsaved> left() {
        QList<Unsaved> list;
        QDir dir(home);
        for (const auto &name : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const auto path = home + "/" + name;
            if (path == own) continue;
            if (!claimed.contains(path)) {
                const int fd = grab(path);
                if (fd < 0) continue;  // a window that is open now
                claimed[path] = fd;
            }
            for (const auto &entry : QDir(path).entryList({"*.json"}, QDir::Files)) {
                QFile f(path + "/" + entry);
                if (!f.open(QIODevice::ReadOnly)) continue;
                const auto o = QJsonDocument::fromJson(f.readAll()).object();
                if (!o.value("text").isString()) continue;
                Unsaved u;
                u.file = f.fileName();
                u.path = o.value("path").toString();
                u.text = o.value("text").toString();
                u.syntax = o.value("syntax").toString();
                u.base = o.value("base").toString();
                u.at = QDateTime::fromString(o.value("at").toString(), Qt::ISODate).toLocalTime();
                u.cursor = o.value("cursor").toInt();
                u.newPath = o.value("newPath").toBool();
                u.crlf = o.value("crlf").toBool();
                u.bom = o.value("bom").toBool();
                list << u;
            }
        }
        std::sort(list.begin(), list.end(), [](auto &x, auto &y) { return x.at > y.at; });
        return list;
    }
    void release() {                   // let go of them; what was not taken or discarded is offered again next time
        for (auto it = claimed.begin(); it != claimed.end(); ++it) {
            clear(it.key());
            ::close(it.value());
        }
        claimed.clear();
    }
    // the copy is open in `b` again: this window writes its own before the old one goes
    void adopt(Buffer *b, const Unsaved &u) {
        if (!on) return discard(u);    // no copies wanted
        waiting.remove(b);
        copy(b, u.file);
    }
    static void discard(const Unsaved &u) { QFile::remove(u.file); }
};

// The page that shows what was left behind: the documents on the left, what each would change on the right.
class RecoverDialog : public QDialog {
    QList<Unsaved> items;
    QListWidget *list = new QListWidget;
    QPlainTextEdit *view = new QPlainTextEdit;
    QLabel *about = new QLabel;
    QPushButton *restore = nullptr, *drop = nullptr;
    QColor added, removed;
    bool armed = false;

    static QString onDisk(const Unsaved &u, bool *there, QString *hash) {
        QFile f(u.path);
        *there = !u.path.isEmpty() && f.open(QIODevice::ReadOnly);
        const auto bytes = *there ? f.readAll() : QByteArray();
        *hash = digest(bytes);
        auto text = QString::fromUtf8(bytes.startsWith(QByteArray::fromHex("efbbbf")) ? bytes.mid(3) : bytes);
        return text.replace("\r\n", "\n");
    }
    void showItem(int row) {
        view->clear();
        view->setExtraSelections({});
        if (row < 0) return;
        const auto &u = items[row];
        bool there;
        QString hash;
        const auto disk = onDisk(u, &there, &hash);
        about->setText((u.path.isEmpty() ? QString("Never saved") : u.path) + " · copy from " +
                       QLocale().toString(u.at, QLocale::ShortFormat) +
                       (u.path.isEmpty() || u.newPath ? "" : !there ? "\nThe file is no longer on disk."
                        : hash != u.base ? "\nThe file changed on disk after this copy. Saving will ask before overwriting." : ""));
        auto lines = lineDiff(disk, u.text);
        if (lines.size() > 5000) lines = lines.mid(0, 5000) << QStringLiteral("⋯");
        view->setPlainText(lines.join('\n'));
        QList<QTextEdit::ExtraSelection> marks;
        for (auto block = view->document()->begin(); block.isValid(); block = block.next()) {
            const auto c = block.text().isEmpty() ? QChar(' ') : block.text()[0];
            if (c != '+' && c != '-') continue;
            QTextEdit::ExtraSelection s;
            s.cursor = QTextCursor(block);
            s.format.setBackground(c == '+' ? added : removed);
            s.format.setProperty(QTextFormat::FullWidthSelection, true);
            marks << s;
        }
        view->setExtraSelections(marks);
    }
    void count() {
        const auto n = picked().size();
        restore->setText(n == items.size() ? "Restore" : QString("Restore %1").arg(n));
        restore->setEnabled(n > 0);
        drop->setEnabled(n > 0);
        armed = false;
        drop->setText("Discard…");
    }

public:
    enum { Restore = 10, Discard = 11 };
    RecoverDialog(const QList<Unsaved> &left, const QFont &font, QWidget *parent) : QDialog(parent), items(left) {
        setObjectName("recover");
        setWindowTitle("Unsaved changes from last time");
        resize(qBound(560, parent->width() * 3 / 4, 1050), qBound(320, parent->height() * 2 / 3, 720));
        const auto base = palette().color(QPalette::Base);
        added = weles::blend(base, QColor("#4fb46e"), 0.22);
        removed = weles::blend(base, QColor("#d05050"), 0.22);
        auto layout = new QVBoxLayout(this);
        about->setTextFormat(Qt::PlainText);
        about->setWordWrap(true);
        about->setObjectName("recoverAbout");
        list->setObjectName("recoverList");
        view->setObjectName("recoverDiff");
        view->setReadOnly(true);
        view->setLineWrapMode(QPlainTextEdit::NoWrap);
        view->setFont(font);
        auto split = new QSplitter;
        split->addWidget(list);
        split->addWidget(view);
        split->setStretchFactor(1, 1);
        split->setSizes({220, 620});
        layout->addWidget(about);
        layout->addWidget(split, 1);
        for (const auto &u : items) {
            auto item = new QListWidgetItem(u.name() + "  " + u.at.toString("HH:mm"), list);
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(Qt::Checked);
            item->setToolTip(u.path.isEmpty() ? QString("Never saved") : u.path);
        }
        auto row = new QHBoxLayout;
        drop = new QPushButton;
        drop->setObjectName("recoverDiscard");
        restore = new QPushButton;
        restore->setObjectName("recoverRestore");
        auto later = new QPushButton("Not Now");
        later->setObjectName("recoverLater");
        row->addWidget(drop);
        row->addStretch();
        row->addWidget(later);
        row->addWidget(restore);
        layout->addLayout(row);
        restore->setDefault(true);
        connect(list, &QListWidget::currentRowChanged, this, [this](int r) { showItem(r); });
        connect(list, &QListWidget::itemChanged, this, [this] { count(); });
        connect(restore, &QPushButton::clicked, this, [this] { done(Restore); });
        connect(later, &QPushButton::clicked, this, [this] { reject(); });
        connect(drop, &QPushButton::clicked, this, [this] {   // for good, so it is asked twice
            if (armed) return done(Discard);
            armed = true;
            drop->setText(QString("Discard %1 for good").arg(picked().size()));
        });
        count();
        list->setCurrentRow(0);
    }
    QList<Unsaved> picked() const {
        QList<Unsaved> out;
        for (int i = 0; i < list->count(); ++i)
            if (list->item(i)->checkState() == Qt::Checked) out << items[i];
        return out;
    }
};

}
