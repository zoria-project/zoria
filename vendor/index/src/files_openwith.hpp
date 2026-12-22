// files_openwith.hpp — which programs open what, and the window that asks (INDEX's Open With, and ZORIA's portal when
// an app asks the system: xdg-desktop-portal's AppChooser).
//
//   index --choose program [--mime TYPE] [--for FILE-OR-LINK] [--from APP-ID] [--usual ID] [ID...]
//
// The IDs are the programs that fit (without .desktop, as the portal names them); every other program is under "All
// programs" and in the search. The chosen one's id is printed, and "always" on a second line when that was ticked;
// closed or cancelled prints nothing and returns 1.
// "Always" writes the choice where the desktop standard keeps it, mimeapps.list: in $XDG_CONFIG_HOME, and also in
// $ZORIA_BASE_CONFIG_HOME when that is another folder (a ZORIA profile has its own; the portal reads the other one).
#pragma once
#include "appdialogs.hpp"
#include "apptheme.hpp"
#include "files_queue.hpp"

#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeDatabase>
#include <QPainter>
#include <QPushButton>
#include <QSaveFile>
#include <QSet>
#include <QStyledItemDelegate>
#include <QUrl>
#include <QVBoxLayout>

namespace openwith {

struct App { QString id, name, exec, file, icon, about; QStringList mimes; bool hidden = false; };

// every program's desktop entry; hidden: one that asks not to be shown in menus (it may still open a kind of file)
inline QList<App> readApps() {
    QList<App> out;
    QStringList dirs{fq::dataHome() + "/applications"};
    const QString sys = qEnvironmentVariable("XDG_DATA_DIRS");
    for (const QString& d : (sys.isEmpty() ? QString("/usr/local/share:/usr/share") : sys).split(':', Qt::SkipEmptyParts)) dirs.append(d + "/applications");
    QSet<QString> seen;
    for (const QString& dir : dirs)
        for (const QFileInfo& fi : QDir(dir).entryInfoList({"*.desktop"}, QDir::Files, QDir::Name)) {
            if (seen.contains(fi.fileName())) continue;             // the first directory wins, as the standard says
            seen.insert(fi.fileName());
            QFile f(fi.absoluteFilePath());
            if (!f.open(QIODevice::ReadOnly)) continue;
            App a;
            a.id = fi.fileName(), a.file = fi.absoluteFilePath();
            bool in = false, gone = false, isApp = false;
            for (const QByteArray& raw : f.readAll().split('\n')) {
                const QString line = QString::fromUtf8(raw).trimmed();
                if (line.startsWith('[')) { in = line == "[Desktop Entry]"; continue; }
                if (!in) continue;
                if (line.startsWith("Name=")) a.name = line.mid(5);
                else if (line.startsWith("GenericName=")) a.about = line.mid(12);
                else if (line.startsWith("Exec=")) a.exec = line.mid(5);
                else if (line.startsWith("Icon=")) a.icon = line.mid(5);
                else if (line.startsWith("MimeType=")) a.mimes = line.mid(9).split(';', Qt::SkipEmptyParts);
                else if (line == "NoDisplay=true") a.hidden = true;
                else if (line == "Hidden=true") gone = true;
                else if (line == "Type=Application") isApp = true;
            }
            if (isApp && !gone && !a.exec.isEmpty() && !a.name.isEmpty()) out.append(a);
        }
    return out;
}

inline QString mimeappsPath() {
    const QString c = qEnvironmentVariable("XDG_CONFIG_HOME");
    return (c.isEmpty() ? QDir::homePath() + "/.config" : c) + "/mimeapps.list";
}

inline QString defaultAppId(const QString& mime) {
    for (const QString& file : {mimeappsPath(), fq::dataHome() + "/applications/mimeapps.list"}) {
        QFile f(file);
        if (!f.open(QIODevice::ReadOnly)) continue;
        bool in = false;
        for (const QByteArray& raw : f.readAll().split('\n')) {
            const QString line = QString::fromUtf8(raw).trimmed();
            if (line.startsWith('[')) { in = line == "[Default Applications]"; continue; }
            if (in && line.startsWith(mime + "=")) return line.mid(mime.size() + 1).split(';', Qt::SkipEmptyParts).value(0);
        }
    }
    return QString();
}

// one line of [Default Applications]; the rest of the file stays as it is
inline bool setDefaultApp(const QString& mime, const QString& id, const QString& path = mimeappsPath()) {
    QList<QByteArray> lines, out;
    QFile f(path);
    if (f.exists() && !f.open(QIODevice::ReadOnly)) return false;   // there and unreadable: never written over
    if (f.isOpen()) { lines = f.readAll().split('\n'); f.close(); }
    while (!lines.isEmpty() && lines.last().trimmed().isEmpty()) lines.removeLast();
    bool in = false, saw = false, placed = false;
    const QByteArray mine = (mime + "=" + id).toUtf8();
    for (const QByteArray& raw : lines) {
        const QByteArray line = raw.trimmed();
        if (line.startsWith('[')) {
            if (in && !placed) { out.append(mine); placed = true; }
            in = line == "[Default Applications]";
            saw = saw || in;
        } else if (in && line.startsWith((mime + "=").toUtf8())) { if (!placed) out.append(mine); placed = true; continue; }
        out.append(raw);
    }
    if (in && !placed) out.append(mine);
    if (!saw) { out.append("[Default Applications]"); out.append(mine); }
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile save(path);
    if (!save.open(QIODevice::WriteOnly)) return false;
    save.write(out.join('\n') + "\n");
    return save.commit();
}

struct Ask { QString mime, target, from, usual; QStringList fits; };

constexpr int RoleId = Qt::UserRole, RoleNote = Qt::UserRole + 1, RoleKind = Qt::UserRole + 2;      // kind: app, head, more

// a row: the icon, the name, a quiet word at its end; what is chosen has one soft tint, as in INDEX
class Rows : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QColor ink, dim, chosen, hover;
    int row = 40, head = 28, pad = 10, icon = 24, radius = 8, small = 12;
    QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex& i) const override { return {0, i.data(RoleKind).toString() == "head" ? head : row}; }
    void paint(QPainter* p, const QStyleOptionViewItem& o, const QModelIndex& i) const override {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        const QString kind = i.data(RoleKind).toString();
        QRect r = o.rect.adjusted(pad, 0, -pad, 0);
        QFont f = o.font;
        if (kind == "head") {
            f.setPixelSize(small), p->setFont(f), p->setPen(dim);
            p->drawText(r, Qt::AlignLeft | Qt::AlignVCenter, i.data().toString());
            p->restore();
            return;
        }
        if (o.state & (QStyle::State_Selected | QStyle::State_MouseOver)) {
            p->setPen(Qt::NoPen), p->setBrush(o.state & QStyle::State_Selected ? chosen : hover);
            p->drawRoundedRect(o.rect.adjusted(0, 1, 0, -1), radius, radius);
        }
        const QIcon pic = i.data(Qt::DecorationRole).value<QIcon>();
        if (!pic.isNull()) pic.paint(p, QRect(r.left(), r.center().y() - icon / 2 + 1, icon, icon));
        r.setLeft(r.left() + icon + pad);
        p->setFont(f);
        const QString note = i.data(RoleNote).toString();
        if (!note.isEmpty()) {
            const int w = std::min(p->fontMetrics().horizontalAdvance(note), r.width() / 2);
            p->setPen(dim);
            p->drawText(r, Qt::AlignRight | Qt::AlignVCenter, p->fontMetrics().elidedText(note, Qt::ElideRight, w));
            r.setRight(r.right() - w - pad);
        }
        p->setPen(kind == "more" ? dim : ink);
        p->drawText(r, Qt::AlignLeft | Qt::AlignVCenter, p->fontMetrics().elidedText(i.data().toString(), Qt::ElideRight, r.width()));
        p->restore();
    }
};

// the look both questions share (a program, a screen): the preset's colours, corners and text
inline void dressed(QDialog* w, Rows* rows, const apptheme::Theme& t) {
    auto px = [&](int n) { return appdialogs::scaled(n, t.uiScale); };
    const QString tone = apptheme::mix(t.bg, t.fg, 0.045), field = apptheme::mix(tone, t.fg, 0.06), hover = apptheme::mix(tone, t.fg, 0.07), hair = apptheme::mix(t.bg, t.fg, 0.09);
    const int rad = std::min(std::clamp(t.radius, 6, px(14)), px(10)), fn = std::max(10, t.fontNormal), fs = std::max(9, t.fontSmall);
    const QString font = t.font.isEmpty() ? QString("Inter") : t.font.split(',').first().trimmed();
    rows->ink = QColor(t.fg), rows->dim = QColor(t.fgDim), rows->hover = QColor(hover), rows->chosen = QColor(apptheme::mix(tone, t.accent, 0.26));
    rows->row = std::max(px(38), fn * 2 + px(6)), rows->head = std::max(px(28), fs * 2), rows->pad = px(10), rows->icon = px(22), rows->radius = rad, rows->small = fs;
    w->layout()->setContentsMargins(px(18), px(16), px(18), px(16));
    w->layout()->setSpacing(px(10));
    w->setStyleSheet(QString(R"(
        QDialog, QWidget { background-color: %1; color: %2; font-family: "%3", "Inter", "Noto Sans", sans-serif; font-size: %4px; }
        #owTitle { font-size: %5px; font-weight: 600; }
        #owDim { color: %6; }
        QLineEdit { background-color: %7; border: 1px solid transparent; border-radius: %8px; padding: %9px %10px; selection-background-color: %11; selection-color: %12; }
        QLineEdit:focus { border-color: %11; }
        #owList { border: none; outline: none; }
        QPushButton { background-color: %7; border: none; border-radius: %8px; padding: %9px %13px; }
        QPushButton:hover, QPushButton:focus { background-color: %14; }
        #owOpen { background-color: %11; color: %12; }
        #owOpen:disabled { background-color: %7; color: %6; }
        QCheckBox::indicator { width: %10px; height: %10px; border: 1px solid %6; border-radius: 3px; background: %7; }
        QCheckBox::indicator:checked { background: %11; border-color: %11; }
        QScrollBar:vertical { background: transparent; width: %10px; margin: 0; }
        QScrollBar::handle:vertical { background: %15; border-radius: 3px; min-height: 24px; margin: 2px; }
        QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { background: transparent; height: 0; }
    )").arg(tone, t.fg, font).arg(fn).arg(fn + 3).arg(t.fgDim, field).arg(rad).arg(px(7)).arg(px(12)).arg(t.accent, t.onAccent).arg(px(18)).arg(hover, hair));
}

class Chooser : public QDialog {
public:
    Chooser(const Ask& ask, const apptheme::Theme& t) : m_ask(ask) {
        setObjectName("openWith");
        setWindowTitle("Open with");
        for (const App& a : readApps()) m_all.append(a);
        std::sort(m_all.begin(), m_all.end(), [](const App& a, const App& b) { return QString::localeAwareCompare(a.name.toLower(), b.name.toLower()) < 0; });
        m_usual = defaultAppId(ask.mime);                            // else the one taken last, when the portal remembers one
        if (!find(m_usual)) m_usual = full(ask.usual);
        for (const QString& id : ask.fits) if (const App* a = find(full(id)); a && !m_fits.contains(a->id)) m_fits.append(a->id);
        if (ask.fits.isEmpty() && !ask.mime.isEmpty()) for (const App& a : m_all) if (a.mimes.contains(ask.mime)) m_fits.append(a.id);
        if (find(m_usual)) { m_fits.removeAll(m_usual); m_fits.prepend(m_usual); }

        auto* v = new QVBoxLayout(this);
        auto* title = new QLabel("Open with");
        title->setObjectName("owTitle");
        m_what = new QLabel(what());
        m_what->setObjectName("owDim");
        m_what->setTextFormat(Qt::PlainText);
        m_what->setWordWrap(true);
        m_search = new QLineEdit;
        m_search->setPlaceholderText("Search programs");
        m_search->setClearButtonEnabled(true);
        m_search->installEventFilter(this);
        m_list = new QListWidget;
        m_list->setObjectName("owList");
        m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        m_list->setMouseTracking(true);
        m_list->setFocusPolicy(Qt::NoFocus);                         // the keys stay in the search field, the arrows move here
        m_list->setItemDelegate(m_rows = new Rows(m_list));
        m_always = new QCheckBox(always());
        m_always->setVisible(!always().isEmpty());
        auto* cancel = new QPushButton("Cancel");
        m_open = new QPushButton("Open");
        m_open->setObjectName("owOpen");
        m_open->setDefault(true);
        cancel->setAutoDefault(false);
        auto* foot = new QHBoxLayout;
        foot->addWidget(m_always, 1), foot->addWidget(cancel), foot->addWidget(m_open);
        v->addWidget(title), v->addWidget(m_what), v->addWidget(m_search), v->addWidget(m_list, 1), v->addLayout(foot);

        connect(m_search, &QLineEdit::textChanged, this, [this] { fill(); });
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
        connect(m_open, &QPushButton::clicked, this, [this] { take(m_list->currentItem()); });
        connect(m_list, &QListWidget::itemClicked, this, [this](QListWidgetItem* i) { if (i->data(RoleKind) == "more") take(i); });
        connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* i) { if (i->data(RoleKind) == "app") take(i); });
        connect(m_list, &QListWidget::currentItemChanged, this, [this](QListWidgetItem* i) { m_open->setEnabled(i && i->data(RoleKind) == "app"); });
        dress(t);
        apptheme::watch(this, [this](const apptheme::Theme& next) { dress(next); });
        m_whole = m_fits.isEmpty();                                 // nothing says it opens this: all of them at once
        fill();
        m_search->setFocus();
    }

    QString chosen() const { return m_chosen; }
    bool forGood() const { return m_forGood; }

    // tests: words with commas between — type:TEXT, down, up, all, always, pick:ID, open
    void drive(const QString& steps) {
        for (const QString& s : steps.split(',', Qt::SkipEmptyParts)) {
            if (s.startsWith("type:")) m_search->setText(s.mid(5));
            else if (s == "down" || s == "up") { QKeyEvent k(QEvent::KeyPress, s == "down" ? Qt::Key_Down : Qt::Key_Up, Qt::NoModifier); QApplication::sendEvent(m_search, &k); }
            else if (s == "all") { m_whole = true; fill(); }
            else if (s == "always") m_always->setChecked(true);
            else if (s.startsWith("pick:")) { for (int i = 0; i < m_list->count(); ++i) if (m_list->item(i)->data(RoleId) == s.mid(5) + ".desktop") m_list->setCurrentRow(i); }
            else if (s == "open") take(m_list->currentItem());
        }
    }
    QJsonObject state() const {
        QJsonArray rows;
        for (int i = 0; i < m_list->count(); ++i) {
            const auto* it = m_list->item(i);
            rows.append(it->data(RoleKind) == "app" ? it->data(RoleId).toString().chopped(8) : "[" + it->text() + "]");
        }
        const auto* now = m_list->currentItem();
        return {{"what", m_what->text()}, {"rows", rows}, {"current", now ? now->data(RoleId).toString().chopped(8) : QString()}, {"note", now ? now->data(RoleNote).toString() : QString()},
                {"always", m_always->text()}, {"canOpen", m_open->isEnabled()}};
    }

protected:
    bool eventFilter(QObject* o, QEvent* e) override {
        if (o == m_search && e->type() == QEvent::KeyPress) {
            const int k = static_cast<QKeyEvent*>(e)->key();
            const int by = k == Qt::Key_Down ? 1 : k == Qt::Key_Up ? -1 : k == Qt::Key_PageDown ? 6 : k == Qt::Key_PageUp ? -6 : 0;
            if (by) { step(by); return true; }
            if ((k == Qt::Key_Return || k == Qt::Key_Enter) && m_list->currentItem()) { take(m_list->currentItem()); return true; }
        }
        return QDialog::eventFilter(o, e);
    }

private:
    Ask m_ask;
    QList<App> m_all;
    QStringList m_fits;
    QString m_usual, m_chosen;
    bool m_whole = false, m_forGood = false;
    QLabel* m_what;
    QLineEdit* m_search;
    QListWidget* m_list;
    QCheckBox* m_always;
    QPushButton* m_open;
    Rows* m_rows;

    static QString full(const QString& id) { return id.isEmpty() || id.endsWith(".desktop") ? id : id + ".desktop"; }
    const App* find(const QString& id) const { for (const App& a : m_all) if (a.id == id) return &a; return nullptr; }
    QString scheme() const { return m_ask.mime.startsWith("x-scheme-handler/") ? m_ask.mime.mid(17) : QString(); }

    // the file's name, or the place a link leads to (never the whole link: it can be long, and hold more than it shows)
    QString what() const {
        const QUrl u(m_ask.target);
        QString w = m_ask.target.startsWith('/') ? QFileInfo(m_ask.target).fileName() : u.isLocalFile() ? QFileInfo(u.toLocalFile()).fileName()
                  : !u.host().isEmpty() ? u.host() : !u.scheme().isEmpty() ? "a " + u.scheme() + " link" : QFileInfo(m_ask.target).fileName();
        if (w.size() > 120) w = w.left(80) + "…" + w.right(30);
        const App* from = find(full(m_ask.from));
        if (from) w += (w.isEmpty() ? "From " : ", from ") + from->name;
        return w.isEmpty() ? "Choose a program" : w;
    }
    QString always() const {
        const QString s = scheme();
        if (s == "http" || s == "https") return "Always for web links";
        if (!s.isEmpty()) return "Always for " + s + " links";
        if (m_ask.mime.isEmpty() || m_ask.mime == "application/octet-stream") return {};
        const QString end = QMimeDatabase().mimeTypeForName(m_ask.mime).preferredSuffix();
        return "Always for " + (end.isEmpty() ? m_ask.mime : end.toUpper()) + " files";
    }

    void head(const QString& text) {
        auto* i = new QListWidgetItem(text, m_list);
        i->setData(RoleKind, "head"), i->setFlags(Qt::NoItemFlags);
    }
    void add(const App& a) {
        auto* i = new QListWidgetItem(a.icon.startsWith('/') ? QIcon(a.icon) : QIcon::fromTheme(a.icon, QIcon::fromTheme("application-x-executable")), a.name, m_list);
        i->setData(RoleKind, "app"), i->setData(RoleId, a.id), i->setData(RoleNote, a.id == m_usual ? "usual" : a.about);
    }
    void fill() {
        const QString text = m_search->text().trimmed();
        m_list->clear();
        auto hit = [&](const App& a) { return a.name.contains(text, Qt::CaseInsensitive) || a.about.contains(text, Qt::CaseInsensitive) || a.id.contains(text, Qt::CaseInsensitive); };
        if (!text.isEmpty()) {                                       // the ones that fit first, then the others
            for (const QString& id : m_fits) if (const App* a = find(id); a && hit(*a)) add(*a);
            for (const App& a : m_all) if (!a.hidden && !m_fits.contains(a.id) && hit(a)) add(a);
            if (!m_list->count()) head("No program by that name");
        } else {
            if (!m_fits.isEmpty()) {
                head(scheme().isEmpty() ? "For this kind of file" : "For this kind of link");
                for (const QString& id : m_fits) if (const App* a = find(id)) add(*a);
            }
            if (m_whole) {
                head("All programs");
                for (const App& a : m_all) if (!a.hidden && !m_fits.contains(a.id)) add(a);
            } else {
                auto* i = new QListWidgetItem(QIcon::fromTheme("view-more-symbolic", QIcon::fromTheme("applications-other")), "All programs", m_list);
                i->setData(RoleKind, "more");
            }
        }
        m_open->setEnabled(false);
        for (int i = 0; i < m_list->count(); ++i) if (m_list->item(i)->data(RoleKind) == "app") { m_list->setCurrentRow(i); break; }
    }
    void step(int by) {
        int at = m_list->currentRow();
        for (int left = std::abs(by); left > 0; --left) {
            int n = at;
            do n += by > 0 ? 1 : -1; while (n >= 0 && n < m_list->count() && m_list->item(n)->data(RoleKind) == "head");
            if (n < 0 || n >= m_list->count()) break;
            at = n;
        }
        if (at >= 0) { m_list->setCurrentRow(at); m_list->scrollToItem(m_list->item(at)); }
    }
    void take(QListWidgetItem* i) {
        if (!i) return;
        if (i->data(RoleKind) == "more") {                           // the rest unfolds, and the first of it is the current one
            const int at = m_list->row(i);
            m_whole = true;
            fill();
            if (at + 1 < m_list->count()) { m_list->setCurrentRow(at + 1); m_list->scrollToItem(m_list->item(at), QAbstractItemView::PositionAtTop); }
            return;
        }
        if (i->data(RoleKind) != "app") return;
        m_chosen = i->data(RoleId).toString();
        if (m_always->isVisibleTo(this) && m_always->isChecked()) { keep(m_chosen); m_forGood = true; }
        accept();
    }
    void keep(const QString& id) {
        const QString s = scheme();
        const QStringList kinds = s == "http" || s == "https" ? QStringList{"x-scheme-handler/http", "x-scheme-handler/https"} : QStringList{m_ask.mime};
        QStringList files{mimeappsPath()};
        const QString base = qEnvironmentVariable("ZORIA_BASE_CONFIG_HOME");
        if (!base.isEmpty() && QFileInfo(base + "/mimeapps.list").canonicalFilePath() != QFileInfo(files.first()).canonicalFilePath()) files.append(base + "/mimeapps.list");
        else if (!base.isEmpty() && QDir::cleanPath(base + "/mimeapps.list") != QDir::cleanPath(files.first()) && !QFile::exists(files.first())) files.append(base + "/mimeapps.list");
        for (const QString& f : files) for (const QString& k : kinds) if (!setDefaultApp(k, id, f)) fprintf(stderr, "index: %s could not be written\n", qPrintable(f));
    }

    void dress(const apptheme::Theme& t) {
        dressed(this, m_rows, t);
        m_list->doItemsLayout();
        appdialogs::fit(this, 460, 500, t.uiScale);
    }
};

}  // namespace openwith
