// window.hpp — SIPHON's window: a link, what to take of it, and the queue under it, a line for each. Once the link's site
// says it is a recording and how long it is, the recording is drawn and a part of it is taken by its two ends.
#pragma once
#include "core.hpp"
#include "theme.hpp"

#include <QApplication>
#include <QBoxLayout>
#include <QButtonGroup>
#include <QClipboard>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDirIterator>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QShortcut>
#include <QUrl>

namespace ui {

using siphon::Core, siphon::Job;

struct Ink { QColor bg, alt, raised, fg, dim, faint, line, accent, onAccent, critical; int small = 12; double u = 1; };
inline Ink ink;
inline int px(double n) { return qRound(n * ink.u); }
inline QFont smaller(QFont f) { f.setPixelSize(ink.small); return f; }

// The recording from its start to its end, and the part of it that is taken. The ends are pulled, or moved with the arrow
// keys (Tab goes from one to the other); the middle moves both; a double click takes the whole again.
class Axis : public QWidget {
public:
    std::function<void()> moved = [] {};
    Axis() { setFocusPolicy(Qt::StrongFocus); setMouseTracking(true); setAccessibleName("Part of the recording"); setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed); }
    void draw(const QString& title, qint64 length) { m_title = title, m_length = length, m_a = 0, m_b = length, m_end = 0; updateGeometry(); setVisible(length > 0); update(); }
    void take(qint64 a, qint64 b) { m_a = std::clamp<qint64>(a, 0, m_length), m_b = std::clamp<qint64>(b, m_a, m_length); update(); }
    qint64 from() const { return m_a; }
    qint64 to() const { return m_b; }
    qint64 length() const { return m_length; }
    bool whole() const { return m_a <= 0 && m_b >= m_length; }
    QPoint end(int which) const { return QPoint(at(which ? m_b : m_a), bar().center().y()); }
    QSize sizeHint() const override { return {px(400), bar().bottom() + px(9) + QFontMetrics(smaller(font())).height()}; }
protected:
    bool event(QEvent* e) override {
        if (e->type() == QEvent::KeyPress && hasFocus()) {            // Tab stays here once: the other end
            const int k = static_cast<QKeyEvent*>(e)->key();
            if ((k == Qt::Key_Tab && m_end == 0) || (k == Qt::Key_Backtab && m_end == 1)) { m_end = 1 - m_end; update(); return true; }
        }
        return QWidget::event(e);
    }
    void focusInEvent(QFocusEvent* e) override { if (e->reason() == Qt::TabFocusReason) m_end = 0; else if (e->reason() == Qt::BacktabFocusReason) m_end = 1; update(); }
    void focusOutEvent(QFocusEvent*) override { update(); }
    void keyPressEvent(QKeyEvent* e) override {
        const qint64 step = e->modifiers() & Qt::ControlModifier ? 60000 : e->modifiers() & Qt::ShiftModifier ? 10000 : 1000;
        qint64 now = m_end ? m_b : m_a;
        switch (e->key()) {
        case Qt::Key_Left: now -= step; break;
        case Qt::Key_Right: now += step; break;
        case Qt::Key_Home: now = 0; break;
        case Qt::Key_End: now = m_length; break;
        default: QWidget::keyPressEvent(e); return;
        }
        put(m_end, now);
    }
    void mousePressEvent(QMouseEvent* e) override {
        if (e->button() != Qt::LeftButton) return;
        const double x = e->position().x(), a = at(m_a), b = at(m_b), near = px(9);
        m_grab = x;
        m_was = {m_a, m_b};
        if (std::abs(x - a) <= near || std::abs(x - b) <= near) m_held = std::abs(x - a) == std::abs(x - b) ? int(x > a) : int(std::abs(x - b) < std::abs(x - a));
        else if (x > a && x < b && !whole()) m_held = 2;
        else { m_held = std::abs(x - b) < std::abs(x - a); put(m_held, time(x)); }
        if (m_held < 2) m_end = m_held;
        update();
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        const double x = e->position().x();
        if (m_held < 0) { setCursor(std::min(std::abs(x - at(m_a)), std::abs(x - at(m_b))) <= px(9) ? Qt::SizeHorCursor : Qt::ArrowCursor); return; }
        if (m_held < 2) { put(m_held, time(x)); return; }
        const qint64 by = std::clamp<qint64>(time(x) - time(m_grab), -m_was.first, m_length - m_was.second);
        m_a = m_was.first + by, m_b = m_was.second + by;
        update(), moved();
    }
    void mouseReleaseEvent(QMouseEvent*) override { m_held = -1; }
    void mouseDoubleClickEvent(QMouseEvent*) override { m_a = 0, m_b = m_length, m_held = -1; update(), moved(); }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const QRect r = bar();
        const QString long_ = rules::clock(m_length / 1000 * 1000);
        const QFontMetrics fm(font()), sm(smaller(font()));
        p.setPen(ink.fg);
        p.drawText(QRect(0, 0, width() - sm.horizontalAdvance(long_) - px(14), fm.height()), Qt::AlignLeft | Qt::AlignVCenter, fm.elidedText(m_title, Qt::ElideRight, width() - sm.horizontalAdvance(long_) - px(14)));
        p.setFont(smaller(font()));
        p.setPen(ink.dim);
        p.drawText(QRect(0, 0, width(), fm.height()), Qt::AlignRight | Qt::AlignVCenter, long_);
        p.fillRect(r, ink.raised);
        const int a = at(m_a), b = at(m_b);
        p.fillRect(QRect(a, r.top(), b - a, r.height()), whole() ? (ink.raised.lightnessF() > 0.9 ? ink.raised.darker(112) : ink.raised.lighter(125)) : ink.faint);
        // a mark at each whole minute, five minutes, and so on: as many as stay apart
        qint64 step = 1000;
        for (qint64 s : {1, 5, 10, 30, 60, 300, 600, 1800, 3600, 18000, 36000}) { step = s * 1000; if (double(r.width()) * step / m_length >= px(46)) break; }
        for (qint64 t = step; t < m_length; t += step) p.fillRect(QRect(at(t), r.bottom() + 1, 1, px(4)), ink.dim);
        for (int i : {0, 1}) p.fillRect(QRect(at(i ? m_b : m_a) - (i ? px(3) : 0), r.top() - px(5), px(3), r.height() + px(10)), hasFocus() && m_end == i ? ink.accent : ink.fg);
        const QString mid = whole() ? QString("whole") : rules::clock(m_b - m_a);
        p.setPen(ink.fg);
        if (sm.horizontalAdvance(mid) + px(14) < b - a) p.drawText(QRect(a, r.top(), b - a, r.height()), Qt::AlignCenter, mid);
        if (whole()) return;
        const QString from = rules::clock(m_a), to = rules::clock(m_b);
        const int y = r.bottom() + px(6), wa = sm.horizontalAdvance(from), wb = sm.horizontalAdvance(to);
        int xa = std::clamp(a - wa / 2, 0, width() - wa), xb = std::clamp(b - wb / 2, 0, width() - wb);
        if (const int over = xa + wa + px(8) - xb; over > 0) {        // close together: they stand apart all the same
            xa = std::max(0, xa - over / 2);
            xb = std::min(width() - wb, xa + wa + px(8));
            xa = std::min(xa, xb - px(8) - wa);
        }
        p.drawText(QPoint(xa, y + sm.ascent()), from);
        p.drawText(QPoint(xb, y + sm.ascent()), to);
    }
private:
    QString m_title;
    qint64 m_length = 0, m_a = 0, m_b = 0;
    int m_held = -1, m_end = 0;
    double m_grab = 0;
    std::pair<qint64, qint64> m_was;
    QRect bar() const { return {0, QFontMetrics(font()).height() + px(11), std::max(1, width()), px(26)}; }
    int at(qint64 t) const { return m_length ? int(double(width()) * t / m_length) : 0; }
    qint64 time(double x) const { return std::clamp<qint64>(qint64(std::round(x / width() * m_length / 1000)) * 1000, 0, m_length); }
    void put(int which, qint64 t) {                                   // the ends never pass each other
        t = std::clamp<qint64>(t, 0, m_length);
        if (which) m_b = std::max(t, std::min(m_a + 1000, m_length)); else m_a = std::min(t, std::max<qint64>(0, m_b - 1000));
        update(), moved();
    }
};

// One download: its name, how far it is, one button for what can be done now, a line that fills. The menu has the rest.
class Row : public QWidget {
public:
    const int id;
    QPushButton* act = new QPushButton(this);
    Row(int n, Core& core) : id(n), m_core(core) {
        setFocusPolicy(Qt::StrongFocus);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        act->setProperty("kind", "flat");
        act->setFocusPolicy(Qt::NoFocus);
        QObject::connect(act, &QPushButton::clicked, this, [this] { doIt(); });
    }
    void take(const QJsonObject& o) {
        if (o == m_o) return;
        m_o = o;
        const QString s = status();
        const bool foreign = !o["key"].toString().isEmpty();
        const auto [sign, tip] = s == "done" ? std::pair("↗", "Show in its folder") : s == "failed" || s == "cancelled" ? std::pair("↻", "Try again") : std::pair("×", "Stop");
        act->setText(sign), act->setToolTip(tip), act->setAccessibleName(tip);
        act->setVisible(s != "stopping" && !(foreign && s == "running"));
        setToolTip(s == "failed" ? o["said"].toString().toHtmlEscaped() : QString());
        setAccessibleName(o["title"].toString() + ", " + words());
        update();
    }
    QString status() const { return m_o["status"].toString(); }
    QString words() const {
        const QString s = status();
        if (s == "queued") return "waiting";
        if (s == "stopping") return "stopping";
        if (s == "cancelled") return "stopped";
        if (s == "failed") { const QString w = m_o["said"].toString(); return w.isEmpty() ? QString("failed") : w; }
        QStringList w{s == "done" ? QString("done") : m_o["pct"].toDouble() < 0 ? QString("starting") : QString("%1%").arg(qRound(m_o["pct"].toDouble() * 100))};
        if (s == "running") w << m_o["speed"].toString();
        w << m_o["size"].toString();
        if (const QString e = m_o["eta"].toString(); s == "running" && !e.isEmpty()) w << e + " left";
        w.removeAll(QString());
        return w.join("   ");
    }
    void doIt() {
        const QString s = status();
        if (s == "done") folder();
        else if (s == "failed" || s == "cancelled") m_core.retry(id);
        else m_core.cancel(id);
    }
    void menu(const QPoint& at) {
        QMenu m(this);
        const QString s = status();
        if (s == "done") { m.addAction("Open", this, [this] { open(); }); m.addAction("Show in its folder", this, [this] { folder(); }); }
        if (s == "failed" || s == "cancelled") m.addAction("Try again", this, [this] { m_core.retry(id); });
        if ((s == "running" || s == "queued") && m_o["key"].toString().isEmpty()) m.addAction("Stop", this, [this] { m_core.cancel(id); });
        m.addAction("Copy the link", this, [this] { QApplication::clipboard()->setText(m_o["url"].toString()); });
        if (s == "done" || s == "failed" || s == "cancelled") { m.addSeparator(); m.addAction("Take off the list", this, [this] { m_core.forget(id); }); }
        m.exec(at);
    }
    QSize sizeHint() const override { return {px(300), QFontMetrics(font()).height() + px(23)}; }
protected:
    void resizeEvent(QResizeEvent*) override { const QSize s(px(30), QFontMetrics(font()).height() + px(6)); act->setGeometry(width() - s.width(), px(6), s.width(), s.height()); }
    void contextMenuEvent(QContextMenuEvent* e) override { menu(e->reason() == QContextMenuEvent::Keyboard ? mapToGlobal(QPoint(px(20), height())) : e->globalPos()); }
    void mouseDoubleClickEvent(QMouseEvent*) override { if (status() == "done") open(); }
    void keyPressEvent(QKeyEvent* e) override {
        if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) { if (status() == "done") open(); else if (act->isVisible() && !m_core.byId(id)->pending()) doIt(); }
        else if (e->key() == Qt::Key_Delete) { if (m_core.byId(id) && m_core.byId(id)->pending()) m_core.cancel(id); else m_core.forget(id); }
        else if (e->key() == Qt::Key_Down) focusNextChild();
        else if (e->key() == Qt::Key_Up) focusPreviousChild();
        else QWidget::keyPressEvent(e);
    }
    void focusInEvent(QFocusEvent*) override { update(); }
    void focusOutEvent(QFocusEvent*) override { update(); }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const QString s = status(), part = m_o["part"].toString();
        const QFont small = smaller(font());
        const QFontMetrics fm(font()), sm(small);
        const QRect line(0, px(9), width() - px(36), fm.height());
        const QString right = sm.elidedText(words(), Qt::ElideRight, line.width() * 55 / 100);
        const int rw = sm.horizontalAdvance(right), pw = part.isEmpty() ? 0 : sm.horizontalAdvance(part) + px(14);
        const int room = line.width() - rw - px(16) - pw;
        const QString name = fm.elidedText(m_o["title"].toString(), Qt::ElideMiddle, std::max(0, room));
        p.setPen(s == "done" || s == "cancelled" ? ink.dim : ink.fg);
        p.drawText(line, Qt::AlignLeft | Qt::AlignVCenter, name);
        p.setFont(small);
        p.setPen(ink.dim);
        if (pw) p.drawText(line.adjusted(fm.horizontalAdvance(name) + px(14), 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, part);
        p.setPen(s == "failed" ? ink.critical : ink.dim);
        p.drawText(line, Qt::AlignRight | Qt::AlignVCenter, right);
        const bool runs = s == "running" || s == "stopping";
        const int h = runs ? px(2) : 1, y = height() - px(4);
        p.fillRect(QRect(0, y, width(), h), hasFocus() ? ink.line : ink.faint);
        if (const double f = m_o["pct"].toDouble(-1); runs && f > 0) p.fillRect(QRect(0, y, int(width() * f), h), ink.accent);
    }
private:
    Core& m_core;
    QJsonObject m_o;
    QString file() const { return m_o["file"].toString(); }
    void open() { QDesktopServices::openUrl(QUrl::fromLocalFile(QFile::exists(file()) ? file() : m_core.set.folder())); }
    void folder() { showIn(QFile::exists(file()) ? file() : QString(), m_core.set.folder()); }
public:
    // the file manager with the file chosen in it, when one answers; else its folder
    static void showIn(const QString& file, const QString& dir) {
        if (file.isEmpty()) { QDesktopServices::openUrl(QUrl::fromLocalFile(dir)); return; }
        auto* p = new QProcess(qApp);
        QObject::connect(p, &QProcess::finished, p, [p, file](int code) { if (code) QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(file).path())); p->deleteLater(); });
        QObject::connect(p, &QProcess::errorOccurred, p, [p, file](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) { QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(file).path())); p->deleteLater(); } });
        p->start("dbus-send", {"--session", "--print-reply", "--dest=org.freedesktop.FileManager1", "/org/freedesktop/FileManager1", "org.freedesktop.FileManager1.ShowItems",
                               "array:string:" + QString::fromUtf8(QUrl::fromLocalFile(file).toEncoded()).replace(',', "%2C"), "string:"});
    }
};

class Window : public QWidget {
public:
    Core& c;
    std::function<void()> gone = [] {};                               // closed
    QLineEdit *link = new QLineEdit, *from = new QLineEdit, *to = new QLineEdit;
    QPushButton *add = new QPushButton("Add"), *folder = new QPushButton, *clear = new QPushButton("Clear finished"), *offered = new QPushButton;
    QButtonGroup* modes = new QButtonGroup(this);
    Axis* axis = new Axis;
    QLabel *word = text("word"), *count = text("dim"), *none = text("dim"), *others = text("dim"), *dash = text("dim"), *start = text("dim");
    QVBoxLayout* list = new QVBoxLayout;
    siphon::Probe probe;

    explicit Window(Core& core) : c(core) {
        setObjectName("root");
        setWindowTitle("SIPHON");
        setAcceptDrops(true);
        dress(apptheme::load());
        apptheme::watch(this, [this](const apptheme::Theme& t) { dress(t); });
        resize(px(640), px(500));
        setMinimumHeight(px(300));                                    // how narrow it gets, its own buttons say
        auto* all = new QVBoxLayout(this);
        all->setContentsMargins(px(18), px(18), px(18), px(12));
        all->setSpacing(px(12));

        auto* top = new QHBoxLayout;
        link->setPlaceholderText("https://…  paste a link");
        link->setAccessibleName("Link");
        add->setProperty("kind", "main");
        top->addWidget(link, 1), top->addWidget(add);
        all->addLayout(top);

        auto* how = new QHBoxLayout;
        how->setSpacing(px(6));
        for (const char* m : {"Auto", "Video", "Audio", "File"}) {
            auto* b = new QPushButton(m);
            b->setCheckable(true);
            b->setAutoDefault(false);
            modes->addButton(b, int(modes->buttons().size()));
            how->addWidget(b);
        }
        modes->button(0)->setChecked(true);
        modes->button(0)->setToolTip("Recordings with their picture, everything else as a file");
        modes->button(2)->setToolTip("The sound alone, as mp3");
        how->addStretch(1);
        offered->setProperty("kind", "flat");
        start->setText("From"), dash->setText("To");
        from->setPlaceholderText("start"), to->setPlaceholderText("end");
        from->setAccessibleName("From"), to->setAccessibleName("To");
        for (QLineEdit* e : {from, to}) e->setAlignment(Qt::AlignCenter);
        for (QWidget* w : std::initializer_list<QWidget*>{offered, start, from, dash, to}) how->addWidget(w);
        all->addLayout(how);
        all->addWidget(axis);
        all->addWidget(word);

        auto* inside = new QWidget;
        inside->setObjectName("clear");
        auto* rows = new QVBoxLayout(inside);
        rows->setContentsMargins(0, 0, px(4), 0);
        list->setSpacing(0);
        rows->addLayout(list);
        rows->addWidget(none, 1, Qt::AlignCenter);
        rows->addStretch(0);
        auto* scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setFocusPolicy(Qt::NoFocus);
        scroll->setWidget(inside);
        m_scroll = scroll;
        all->addWidget(scroll, 1);
        all->addWidget(others);

        auto* foot = new QHBoxLayout;
        folder->setProperty("kind", "flat"), clear->setProperty("kind", "flat");
        folder->setToolTip("Where they go, and how many at once");
        foot->setContentsMargins(-px(7), 0, 0, 0);
        foot->addWidget(folder), foot->addStretch(1), foot->addWidget(clear), foot->addWidget(count);
        all->addLayout(foot);

        connect(link, &QLineEdit::textChanged, this, [this] { linked(); });
        connect(modes, &QButtonGroup::idToggled, this, [this](int, bool on) { if (on) linked(); });
        for (QLineEdit* e : {from, to}) connect(e, &QLineEdit::textChanged, this, [this] { if (!m_drawing) typed(); });
        for (QLineEdit* e : {link, from, to}) connect(e, &QLineEdit::returnPressed, this, [this] { submit(); });
        connect(add, &QPushButton::clicked, this, [this] { submit(); });
        connect(offered, &QPushButton::clicked, this, [this] { const auto t = rules::ofLink(link->text()); from->setText(t.first), to->setText(t.second); from->setFocus(); });
        axis->moved = [this] {
            m_drawing = true;
            from->setText(axis->from() > 0 ? rules::clock(axis->from()) : QString());
            to->setText(axis->to() < axis->length() ? rules::clock(axis->to()) : QString());
            m_drawing = false;
            check();
        };
        probe.found = [this](const QString& url, const QString& title, qint64 ms) { if (url == link->text().trimmed() && media()) { axis->draw(title, ms); typed(); } };
        connect(clear, &QPushButton::clicked, this, [this] { c.clearFinished(); });
        connect(folder, &QPushButton::clicked, this, [this] { places(); });
        new QShortcut(QKeySequence::Close, this, [this] { close(); });
        new QShortcut(Qt::Key_Escape, this, [this] { if (link->text().isEmpty()) close(); else { link->clear(); link->setFocus(); } });
        c.changed = [this] { fill(); };
        m_look.setInterval(2000);
        connect(&m_look, &QTimer::timeout, this, [this] { elsewhere(); });
        axis->draw({}, 0);
        linked();
        fill();
    }
    ~Window() override { c.changed = [] {}; }

    void bring() { show(); setWindowState(windowState() & ~Qt::WindowMinimized); raise(); activateWindow(); }
    void prepare(const QString& url) { link->setText(url.trimmed()); link->setFocus(); link->selectAll(); }      // filled in, not fetched
    QString mode() const { return modes->checkedButton()->text().toLower(); }

    bool submit() {
        if (!word->text().isEmpty() && m_wrong) return false;
        if (link->text().trimmed().isEmpty()) return false;
        if (!c.add(link->text(), mode(), media() ? from->text() : QString(), media() ? to->text() : QString())) { m_wrong = true; tell("Check the link: it starts with https:// and has no spaces"); link->setFocus(); return false; }
        link->clear();
        link->setFocus();
        return true;
    }

protected:
    void closeEvent(QCloseEvent* e) override { e->accept(); QTimer::singleShot(0, this, [this] { gone(); }); }
    void showEvent(QShowEvent*) override { m_look.start(); elsewhere(); fill(); }
    void hideEvent(QHideEvent*) override { m_look.stop(); }
    void dragEnterEvent(QDragEnterEvent* e) override { if (!dropped(e->mimeData()).isEmpty()) e->acceptProposedAction(); }
    void dropEvent(QDropEvent* e) override { prepare(dropped(e->mimeData())); e->acceptProposedAction(); }

private:
    QHash<int, Row*> m_rows;
    QScrollArea* m_scroll = nullptr;
    QTimer m_look;
    QString m_asked;
    bool m_drawing = false, m_wrong = false;

    static QLabel* text(const char* name) { auto* l = new QLabel; l->setTextFormat(Qt::PlainText); l->setObjectName(name); return l; }
    static QString dropped(const QMimeData* m) {
        const QString s = m->hasUrls() && !m->urls().isEmpty() ? QString::fromUtf8(m->urls().first().toEncoded()) : m->text().trimmed();
        return rules::link(s) ? s : QString();
    }
    // the link is for a recording: a part of it can be taken
    bool media() const {
        const QString url = link->text().trimmed(), m = mode();
        if (m == "file") return false;
        return url.isEmpty() || (url.startsWith("http", Qt::CaseInsensitive) && rules::toolFor(url, m, c.has) == "yt-dlp") || (m == "auto" && !c.has.contains("yt-dlp"));
    }
    void tell(const QString& s) { word->setText(s); word->setVisible(!s.isEmpty()); }
    void linked() {                                                   // another link, or another way to take it
        const QString url = link->text().trimmed();
        if (url != m_asked) {
            m_asked = url;
            m_drawing = true, from->clear(), to->clear(), m_drawing = false;
            axis->draw({}, 0);
            probe.stop();
            m_known = false;
        }
        const bool m = media();
        for (QWidget* w : std::initializer_list<QWidget*>{start, from, dash, to}) w->setVisible(m);
        if (!m) axis->hide(); else if (axis->length() > 0) axis->show();
        if (m && !m_known && rules::link(url) && url.contains('.') && c.has.contains("yt-dlp")) { m_known = true; probe.ask(url); }
        else if (!m) probe.stop(), m_known = m_known && axis->length() > 0;
        check();
    }
    bool m_known = false;                                             // the site was asked about this link
    void typed() {                                                    // the fields say it: the drawing follows
        if (const rules::Part p = rules::part(from->text(), to->text()); axis->length() > 0) {
            if (p.error.isEmpty()) {
                const QStringList both = p.section.mid(1).split('-');
                axis->take(rules::millis(both[0]), both.value(1) == "inf" ? axis->length() : rules::millis(both.value(1)));
            } else if (from->text().trimmed().isEmpty() && to->text().trimmed().isEmpty()) axis->take(0, axis->length());
        }
        check();
    }
    void check() {
        m_wrong = false;
        QString s;
        const bool some = !from->text().trimmed().isEmpty() || !to->text().trimmed().isEmpty();
        if (media() && some) {
            const rules::Part p = c.part(from->text(), to->text());
            s = p.error;
            if (s.isEmpty() && axis->length() > 0 && rules::millis(p.section.mid(1).section('-', 0, 0)) >= axis->length()) s = "The recording ends before that";
            m_wrong = !s.isEmpty();
        }
        const auto t = rules::ofLink(link->text());
        offered->setVisible(media() && !some && !(t.first + t.second).isEmpty());
        offered->setText("The link's " + (t.second.isEmpty() ? t.first : t.first.isEmpty() ? "to " + t.second : t.first + " – " + t.second));
        tell(s);
    }
    void fill() {
        if (!isVisible()) return;
        QSet<int> there;
        for (size_t i = 0; i < c.jobs.size(); ++i) {
            const Job& j = *c.jobs[i];
            there.insert(j.id);
            Row*& r = m_rows[j.id];
            if (!r) list->insertWidget(0, r = new Row(j.id, c));      // the newest first
            r->take(j.json());
        }
        for (auto it = m_rows.begin(); it != m_rows.end();) {
            if (there.contains(it.key())) { ++it; continue; }
            it.value()->hide(), it.value()->deleteLater();
            it = m_rows.erase(it);
        }
        none->setVisible(c.jobs.empty());
        none->setText(c.has.contains("yt-dlp") || c.has.contains("aria2c") || c.has.contains("curl") ? "Nothing here yet" : "Nothing here can fetch: install yt-dlp and aria2");
        for (int i : {1, 2}) modes->button(i)->setEnabled(c.has.contains("yt-dlp")), modes->button(i)->setToolTip(c.has.contains("yt-dlp") ? (i == 2 ? "The sound alone, as mp3" : "") : "Needs yt-dlp");
        QString dir = c.set.folder();
        if (dir == QDir::homePath() || dir.startsWith(QDir::homePath() + "/")) dir = "~" + dir.mid(QDir::homePath().size());
        folder->setText(folder->fontMetrics().elidedText(dir, Qt::ElideMiddle, px(260)));
        QStringList n;
        if (c.running()) n << QString("%1 running").arg(c.running());
        if (c.waiting()) n << QString("%1 waiting").arg(c.waiting());
        count->setText(n.join(", "));
        clear->setVisible(size_t(c.running() + c.waiting()) < c.jobs.size());
    }
    void places() {
        QMenu m(this);
        m.addAction("Open the folder", this, [this] { QDir().mkpath(c.set.folder()); QDesktopServices::openUrl(QUrl::fromLocalFile(c.set.folder())); });
        m.addAction("Another folder…", this, [this] { if (const QString d = QFileDialog::getExistingDirectory(this, "Where downloads go", c.set.folder()); !d.isEmpty()) c.setSettings({{"dir", d}}); });
        m.addSection("At once");
        for (int n : {1, 2, 3, 4, 6}) { auto* a = m.addAction(QString::number(n), this, [this, n] { c.setSettings({{"parallel", n}}); }); a->setCheckable(true); a->setChecked(n == c.set.parallel); }
        m.exec(folder->mapToGlobal(QPoint(0, -m.sizeHint().height())));
    }
    // what a browser, or another program, is still writing into the same folder
    void elsewhere() {
        QStringList names;
        const QRegularExpression end("\\.(part|crdownload|download)$");
        QSet<QString> own;                                            // yt-dlp's own unfinished files are in the list already
        QDirIterator it(c.set.folder(), {"*.part", "*.crdownload", "*.download"}, QDir::Files);
        while (it.hasNext() && names.size() < 4) { it.next(); if (c.running() && it.fileName().endsWith(".part")) continue; names << it.fileName().remove(end) + "  " + locale().formattedDataSize(it.fileInfo().size()); }
        others->setVisible(!names.isEmpty());
        others->setToolTip(names.join("\n").toHtmlEscaped());
        others->setText(others->fontMetrics().elidedText("Unfinished there, not SIPHON's:  " + names.join(",  "), Qt::ElideRight, width() - px(40)));
    }
    void dress(const apptheme::Theme& t) {
        const double u = t.uiScale / 100.0;                            // for lengths; the font sizes come at their full size
        const int n = t.fontNormal, radius = std::min(qRound(t.radius * u), qRound(9 * u));
        ink = {t.bg, t.bgAlt, t.bgRaised, t.fg, t.fgDim, t.fgFaint, t.line, t.accent, t.onAccent, t.critical, t.fontSmall, u};
        QString s = R"(
            QWidget { color: @fg; font-family: "@font"; font-size: @npx; }
            #root, QDialog { background: @bg; } #clear, QScrollArea { background: transparent; }
            #dim { color: @dim; font-size: @spx; } #word { color: @critical; font-size: @spx; }
            QPushButton { outline: none; background: transparent; border: 1px solid @faint; border-radius: @rpx; padding: 4px 12px; }
            QPushButton:hover { border-color: @line; background: @alt; } QPushButton:focus { border-color: @line; } QPushButton:pressed { background: @raised; }
            QPushButton:checked, QPushButton[kind="main"] { background: @accent; color: @onAccent; border-color: @accent; }
            QPushButton:checked:focus, QPushButton[kind="main"]:focus { border-color: @fg; }
            QPushButton:disabled { color: @dim; border-color: @lineDim; }
            QPushButton[kind="flat"] { border-color: transparent; color: @dim; padding: 2px 6px; font-size: @spx; } QPushButton[kind="flat"]:hover, QPushButton[kind="flat"]:focus { color: @fg; border-color: @faint; }
            QLineEdit { background: @alt; border: 1px solid @faint; border-radius: @rpx; padding: 5px 9px; selection-background-color: @accent; selection-color: @onAccent; } QLineEdit:focus { border-color: @line; }
            QMenu { background: @bg; border: 1px solid @line; padding: 5px; } QMenu::item { padding: 5px 16px 5px 24px; } QMenu::item:selected { background: @accent; color: @onAccent; } QMenu::separator { height: 1px; background: @lineDim; margin: 5px 6px; }
            QToolTip { background: @raised; color: @fg; border: 1px solid @line; padding: 4px 7px; }
            QScrollBar:vertical { background: transparent; width: 8px; margin: 0; } QScrollBar::handle:vertical { background: @faint; min-height: 28px; } QScrollBar::handle:vertical:hover { background: @dim; } QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { background: none; height: 0; }
        )";
        const QList<QPair<QString, QString>> put{{"@onAccent", t.onAccent}, {"@accent", t.accent}, {"@lineDim", t.lineDim}, {"@line", t.line}, {"@raised", t.bgRaised}, {"@alt", t.bgAlt}, {"@bg", t.bg}, {"@fg", t.fg},
            {"@dim", t.fgDim}, {"@faint", t.fgFaint}, {"@critical", t.critical}, {"@font", QString(t.font).remove('"')}, {"@npx", QString("%1px").arg(n)}, {"@spx", QString("%1px").arg(ink.small)}, {"@rpx", QString("%1px").arg(radius)}};
        for (const auto& [a, b] : put) s.replace(a, b);
        qApp->setStyleSheet(s);
        for (QLineEdit* e : {from, to}) e->setFixedWidth(px(82));
        axis->updateGeometry(), axis->update();
        for (Row* r : std::as_const(m_rows)) r->updateGeometry(), r->update();
    }
};

}  // namespace ui
