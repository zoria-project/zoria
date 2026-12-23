// window.hpp — STRATA's window, as the user picked it on 2026-12-21: on the left the date and the day (its core, one bar of
// layers, and a row an application along the hours) or the week; on the right the month shaded by time at the computer,
// the checklist and your own words for the day. What the record allows is under ⋯.
#pragma once
#include "journal.hpp"
#include "theme.hpp"

#include <QApplication>
#include <QBoxLayout>
#include <QCloseEvent>
#include <QContextMenuEvent>
#include <QDesktopServices>
#include <QDropEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QStackedWidget>
#include <QStyle>
#include <QToolTip>
#include <QUrl>

namespace ui {

using namespace strata;

struct Ink { QColor bg, alt, raised, fg, dim, faint, line, lineDim, accent, onAccent, critical, amber; bool dark = true; int normal = 14, small = 12, large = 16, radius = 0; double u = 1; QString display; };
inline Ink ink;
inline int px(double n) { return qRound(n * ink.u); }
inline QFont sized(const QWidget* w, int size) { QFont f = w->font(); f.setPixelSize(std::max(8, size)); f.setFeature("tnum", 1); return f; }
inline QColor faded(QColor c, double a) { c.setAlphaF(float(a)); return c; }
// the colours of rock layers (ochre, slate, terracotta, moss, sand), whatever the theme's accent; what the rest shares is grey
inline QColor layer(int i, bool rest) {
    static const char *dark[] = {"#c8964a", "#7d93a3", "#c0694a", "#8a9a62", "#ddcfa8"}, *light[] = {"#946420", "#4a6273", "#9a4529", "#5b6a36", "#7d6c43"};
    return i >= 5 || rest ? ink.dim : QColor((ink.dark ? dark : light)[i]);
}
inline void bar(QPainter& p, const QRectF& r, int i, bool rest, double round = 2) {
    if (!rest && i < 5) { p.setPen(Qt::NoPen); p.setBrush(layer(i, rest)); p.setRenderHint(QPainter::Antialiasing); p.drawRoundedRect(r, round, round); p.setRenderHint(QPainter::Antialiasing, false); return; }
    p.save();                                                         // what several share is told by its stripes too
    p.setClipRect(r);
    p.fillRect(r, faded(ink.dim, 0.35));
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(faded(ink.dim, 0.9), 1.5));
    for (double x = r.left() - r.height(); x < r.right(); x += 5) p.drawLine(QPointF(x, r.bottom()), QPointF(x + r.height(), r.top()));
    p.restore();
}
// an application by the name people know it by, its menu entry's, not its window's class
inline QString appName(const QString& cls) {
    if (cls.startsWith("other (")) return cls;
    static QHash<QString, QString> names;
    static bool looked = false;
    if (!looked) {
        looked = true;
        for (const QString& dir : QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation))
            for (const QString& f : QDir(dir).entryList({"*.desktop"}, QDir::Files)) {
                QFile in(dir + "/" + f);
                if (!in.open(QIODevice::ReadOnly)) continue;
                QString name, wm;
                bool main = false;
                while (!in.atEnd()) {
                    const QString l = QString::fromUtf8(in.readLine()).trimmed();
                    if (l.startsWith('[')) { if (main) break; main = l == "[Desktop Entry]"; }
                    else if (main && l.startsWith("Name=")) name = l.mid(5);
                    else if (main && l.startsWith("StartupWMClass=")) wm = l.mid(15).toLower();
                }
                if (name.isEmpty()) continue;
                const QString id = f.chopped(8).toLower();
                for (const QString& k : {id, wm}) if (!k.isEmpty() && !names.contains(k)) names[k] = name;
            }
    }
    if (const QString n = names.value(cls.toLower()); !n.isEmpty()) return n;
    QString tail = cls.section('.', -1);
    if (!tail.isEmpty()) tail[0] = tail[0].toUpper();
    return tail.isEmpty() ? cls : tail;
}
inline QString english(QDate d, const char* f) { return QLocale(QLocale::English, QLocale::UnitedKingdom).toString(d, f); }

// Something drawn whose parts say what they are under the pointer, and may be clicked.
class Drawn : public QWidget {
public:
    struct Part { QRectF at; QString says; std::function<void()> click; };
    QList<Part> parts;
    Drawn() { setMouseTracking(true); }
protected:
    int over = -1;
    int partAt(QPointF p) const { for (int i = int(parts.size()) - 1; i >= 0; --i) if (parts[i].at.adjusted(-2, -3, 2, 3).contains(p)) return i; return -1; }
    void mouseMoveEvent(QMouseEvent* e) override {
        const int was = std::exchange(over, partAt(e->position()));
        if (over == was) return;
        setCursor(over >= 0 && parts[over].click ? Qt::PointingHandCursor : Qt::ArrowCursor);
        if (over >= 0 && !parts[over].says.isEmpty()) QToolTip::showText(e->globalPosition().toPoint(), parts[over].says.toHtmlEscaped(), this, parts[over].at.toAlignedRect());
        else QToolTip::hideText();
        update();
    }
    void leaveEvent(QEvent*) override { over = -1; update(); }
    void mousePressEvent(QMouseEvent* e) override { if (e->button() != Qt::LeftButton) return; if (const int i = partAt(e->position()); i >= 0 && parts[i].click) { const auto f = parts[i].click; QTimer::singleShot(0, this, f); } }
public:
    static void put(QPainter& p, QRectF r, int flags, const QString& s, bool cut = true) { p.drawText(r, flags | Qt::TextSingleLine, cut ? QFontMetricsF(p.font()).elidedText(s, Qt::ElideRight, r.width()) : s); }
};

// ---- one day
class DayView : public Drawn {
public:
    Journal& j;
    bool songs = false, keeping = true;
    explicit DayView(Journal& a) : j(a) {
        auto* t = new QTimer(this);
        t->setInterval(60000);
        QObject::connect(t, &QTimer::timeout, this, [this] { if (j.shown == j.today) update(); });
        t->start();
    }
    void refresh() {
        lanes = lanesOf(j.day.totals());
        blocks = j.day.blocks(lanes);
        events = j.eventsOn(j.shown);
        rows = int(lanes.size()) + !events.isEmpty() + !j.day.notes.isEmpty() + songs;
        setMinimumHeight(top() + rows * px(30) + px(4));
        update();
    }
    std::pair<int, int> span() const {                                // the half hours something happened in
        int lo = 86400, hi = 0;
        auto take = [&](int s, int e) { lo = std::min(lo, s), hi = std::max(hi, e); };
        for (const Span& a : j.day.apps) take(a.s, a.e);
        if (songs) for (const Play& m : j.day.music) take(m.s, m.e);
        for (const Note& n : j.day.notes) take(n.s, n.s);
        for (const Event& e : events) if (!e.allDay) take(inDay(e.start), inDay(e.end));
        if (j.shown == j.today && hi > 0) hi = std::max(hi, secs());
        if (!hi) return {8 * 3600, 20 * 3600};
        const int a = lo / 1800 * 1800, b = std::max(a + 3600, (hi + 1799) / 1800 * 1800);
        return {std::min(a, 86400 - 3600), std::min(86400, b)};
    }
    QSize sizeHint() const override { return {px(560), minimumHeight()}; }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        QList<Part> found;
        const int label = px(132), row = px(30), laneW = std::max(60, width() - label - 4), active = j.day.active();
        const auto [t0, t1] = span();
        auto x = [&, t0 = t0, t1 = t1](int s) { return label + double(std::clamp(s, t0, t1) - t0) / (t1 - t0) * laneW; };
        const QFont small = sized(this, ink.small), tiny = sized(this, ink.small - 1);
        const bool hasDay = !j.day.apps.isEmpty() || !events.isEmpty() || (songs && !j.day.music.isEmpty()) || !j.day.notes.isEmpty();
        if (active > 0) {                                             // the core: each application's share
            const double room = width() - 2.0 * (lanes.size() - 1);
            double at = 0;
            p.setFont(tiny);
            for (int i = 0; i < lanes.size(); ++i) {
                const QRectF r(at, 0, std::max(2.0, room * lanes[i].s / active), px(20));
                const QString share = QString("%1%").arg(qRound(100.0 * lanes[i].s / active)), name = appName(lanes[i].app);
                bar(p, r, i, lanes[i].rest);
                found << Part{r, name + "  ·  " + mins(lanes[i].s) + "  ·  " + share, {}};
                p.setPen(ink.dim);
                if (r.width() > 64) put(p, {at, double(px(23)), r.width() - 4, double(px(16))}, Qt::AlignLeft | Qt::AlignVCenter, name + " " + share);
                at += r.width() + 2;
            }
        }
        if (!hasDay) {
            p.setFont(small), p.setPen(ink.dim);
            p.drawText(rect().adjusted(20, 0, -20, 0), Qt::AlignCenter | Qt::TextWordWrap, j.shown > j.today ? "A day still to come. Put on its checklist what you mean to do then."
                : !keeping ? "Nothing is being kept now." : j.shown == j.today ? "The day fills in as you work: what was in front, what played." : "Nothing was kept that day.");
            parts = found;
            return;
        }
        const int y0 = top(), hours = y0 - px(18), bottom = y0 + rows * row;
        const double h = (t1 - t0) / 3600.0;
        int step = h <= 3 ? 1800 : h <= 8 ? 3600 : h <= 14 ? 7200 : 10800;
        for (const double least = QFontMetricsF(tiny).horizontalAdvance("00:00") + 10; step < 21600 && laneW * double(step) / (t1 - t0) < least;) step *= 2;
        const bool now = j.shown == j.today && secs() >= t0 && secs() <= t1;
        p.setFont(tiny);
        const QFontMetricsF fm(tiny);
        const double nowW = fm.horizontalAdvance("now"), nowX = std::clamp(x(secs()) - nowW / 2, double(label), double(width()) - nowW);
        for (int t = (t0 + step - 1) / step * step; t <= t1; t += step) {
            p.fillRect(QRectF(x(t), y0, 1, bottom - y0), ink.lineDim);
            const double w = fm.horizontalAdvance(hm(t)), at = std::clamp(x(t) - w / 2, double(label), label + laneW - w);
            p.setPen(ink.dim);
            if (!now || at + w + 4 < nowX || at > nowX + nowW + 4) put(p, {at, double(hours), w + 1, double(px(16))}, Qt::AlignLeft | Qt::AlignTop, t == 86400 ? QString("24:00") : hm(t), false);
        }
        if (now) { p.setPen(ink.accent); put(p, {nowX, double(hours), nowW + 1, double(px(16))}, Qt::AlignLeft | Qt::AlignTop, "now", false); }
        int y = y0;
        auto head = [&](const QString& name, const QString& figure, int i = -1, bool rest = false) {
            p.fillRect(QRect(0, y + row - 1, width(), 1), ink.lineDim);
            if (i >= 0) bar(p, QRectF(2, y + (row - 8) / 2, 8, 8), i, rest);
            p.setFont(small);
            const double fw = QFontMetricsF(small).horizontalAdvance(figure), at = i >= 0 ? 16 : 2;
            p.setPen(ink.fg);
            put(p, {at, double(y), label - at - fw - 18, double(row)}, Qt::AlignLeft | Qt::AlignVCenter, name);
            p.setPen(ink.dim);
            put(p, {label - 12 - fw, double(y), fw + 1, double(row)}, Qt::AlignLeft | Qt::AlignVCenter, figure, false);
        };
        auto outline = [&](const QRectF& r) { if (over >= 0 && over < parts.size() && parts[over].at == r) { p.setPen(ink.fg); p.setBrush(Qt::NoBrush); p.drawRect(r.adjusted(0, 0, -1, -1)); } };
        for (int i = 0; i < lanes.size(); ++i, y += row) {
            head(appName(lanes[i].app), QString::number(qRound(lanes[i].s / 60.0)), i, lanes[i].rest);
            for (const Block& b : blocks) if (b.lane == i) {
                const QRectF r(x(b.s), y + (row - px(14)) / 2, std::max(2.0, x(b.e) - x(b.s)), px(14));
                bar(p, r, i, lanes[i].rest);
                outline(r);
                found << Part{r, appName(b.app) + "  ·  " + hm(b.s) + "–" + hm(b.e) + "  ·  " + mins(b.e - b.s), {}};
            }
        }
        if (!events.isEmpty()) {
            head("Calendar", QString::number(events.size()));
            for (const Event& e : events) {
                const double a = e.allDay ? x(t0) : x(inDay(e.start)), b = e.allDay ? x(t1) : x(inDay(e.end));
                const QRectF r(a, y + (row - px(18)) / 2, std::max(6.0, b - a), px(18));
                p.setPen(ink.amber), p.setBrush(faded(ink.amber, 0.1));
                p.drawRect(r.adjusted(0.5, 0.5, -0.5, -0.5));
                p.setFont(tiny);
                if (r.width() > 24) put(p, r.adjusted(4, 0, -4, 0), Qt::AlignLeft | Qt::AlignVCenter, e.title);
                found << Part{r, e.title + "  ·  " + (e.allDay ? QString("all day") : e.start.toString("HH:mm") + "–" + e.end.toString("HH:mm")), {}};
            }
            y += row;
        }
        if (!j.day.notes.isEmpty()) {
            head("Notes", QString::number(j.day.notes.size()));
            p.setRenderHint(QPainter::Antialiasing);
            for (const Note& n : j.day.notes) {                       // a small sheet at the time it was saved
                const QRectF r(std::min(x(n.s) - 4, width() - 9.0), y + row / 2.0 - 5, 8, 10);
                p.setPen(QPen(ink.fg, 1)), p.setBrush(Qt::NoBrush);
                p.drawRect(r.adjusted(0.5, 0.5, -0.5, -0.5));
                p.drawLine(r.topLeft() + QPointF(2.5, 3.5), r.topRight() + QPointF(-2.5, 3.5)), p.drawLine(r.topLeft() + QPointF(2.5, 6.5), r.topRight() + QPointF(-2.5, 6.5));
                found << Part{r, (n.name.endsWith(".md") ? n.name.chopped(3) : n.name) + "  ·  " + hm(n.s), {}};
            }
            p.setRenderHint(QPainter::Antialiasing, false);
            y += row;
        }
        if (songs) {
            head("Played", j.day.music.isEmpty() ? QString() : QString::number(j.day.music.size()));
            p.setFont(tiny), p.setPen(ink.dim);
            if (j.day.music.isEmpty()) put(p, {label + 4.0, double(y), double(laneW), double(row)}, Qt::AlignLeft | Qt::AlignVCenter, j.shown == j.today ? "no tracks today" : "no tracks that day");
            for (const Play& m : j.day.music) {
                const QRectF r(x(m.s), y + (row - px(10)) / 2, std::max(2.0, x(m.e) - x(m.s) - 1), px(10));
                p.fillRect(r, over >= 0 && over < parts.size() && parts[over].at == r ? ink.fg : ink.dim);
                found << Part{r, "♪ " + m.text + "  ·  " + hm(m.s), {}};
            }
        }
        if (now) p.fillRect(QRectF(x(secs()), y0, 1, bottom - y0), ink.accent);
        parts = found;
    }
private:
    QList<Lane> lanes;
    QList<Block> blocks;
    QList<Event> events;
    int rows = 0;
    int top() const { return (j.day.active() > 0 ? px(20) + px(20) + px(12) : 0) + px(20); }
    int inDay(const QDateTime& t) const { return int(std::clamp<qint64>(dateOf(j.shown).startOfDay().secsTo(t), 0, 86400)); }
};

// ---- the week: the same rows across its seven days, a column as tall as that day's minutes
class WeekView : public Drawn {
public:
    Journal& j;
    std::function<void(QString)> pick = [](QString) {};
    explicit WeekView(Journal& a) : j(a) {}
    void refresh() {
        days = j.week();
        stats.clear();
        QHash<QString, int> all;
        for (const QString& k : days) { stats << j.totalsOf(k); for (auto i = stats.last().begin(); i != stats.last().end(); ++i) all[i.key()] += i.value(); }
        lanes = lanesOf(all);
        total = Journal::sum(all);
        setMinimumHeight(px(44) + int(lanes.size()) * px(30));
        update();
    }
    QSize sizeHint() const override { return {px(560), minimumHeight()}; }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        QList<Part> found;
        const int label = px(132), row = px(30), headH = px(40);
        const double col = std::max(40.0, (width() - label) / 7.0);
        const QFont small = sized(this, ink.small), tiny = sized(this, ink.small - 1), least = sized(this, ink.small - 2);
        p.setFont(small), p.setPen(ink.dim);
        put(p, {0, 0, label - 8.0, double(headH)}, Qt::AlignLeft | Qt::AlignVCenter, english(dateOf(days[0]), "d MMM") + " – " + english(dateOf(days[6]), "d MMM"));
        auto cell = [&](int d, const Lane& l) { int n = 0; for (const QString& a : l.apps) n += stats[d].value(a); return n; };
        int most = 1;
        for (int d = 0; d < 7; ++d) for (const Lane& l : lanes) most = std::max(most, cell(d, l));
        for (int d = 0; d < 7; ++d) {
            const QRectF r(label + d * col, 0, col - 4, headH - 4);
            const QString k = days[d];
            if (over == d) p.fillRect(r, faded(ink.fg, 0.07));
            if (k == j.shown) { p.setPen(ink.accent), p.setBrush(Qt::NoBrush); p.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), std::min(ink.radius, 4), std::min(ink.radius, 4)); }
            p.setFont(small), p.setPen(k == j.today ? ink.accent : k > j.today ? ink.dim : ink.fg);
            put(p, {r.x(), 1, r.width(), r.height() / 2}, Qt::AlignCenter, english(dateOf(k), "ddd d"));
            p.setFont(tiny), p.setPen(ink.dim);
            const QString n = brief(Journal::sum(stats[d]));
            put(p, {r.x(), r.height() / 2, r.width(), r.height() / 2 - 1}, Qt::AlignCenter, n.isEmpty() ? QString("·") : n);
            found << Part{r, {}, [this, k] { pick(k); }};
        }
        p.fillRect(QRect(0, headH - 1, width(), 1), ink.lineDim);
        int y = headH;
        for (int i = 0; i < lanes.size(); ++i, y += row) {
            p.fillRect(QRect(0, y + row - 1, width(), 1), ink.lineDim);
            bar(p, QRectF(2, y + (row - 8) / 2, 8, 8), i, lanes[i].rest);
            const QString sum = brief(lanes[i].s);
            const double fw = QFontMetricsF(small).horizontalAdvance(sum);
            p.setFont(small), p.setPen(ink.fg);
            put(p, {16, double(y), label - 34.0 - fw, double(row)}, Qt::AlignLeft | Qt::AlignVCenter, appName(lanes[i].app));
            p.setPen(ink.dim);
            put(p, {label - 12 - fw, double(y), fw + 1, double(row)}, Qt::AlignLeft | Qt::AlignVCenter, sum, false);
            p.setFont(least);
            for (int d = 0; d < 7; ++d) {
                const int n = cell(d, lanes[i]);
                if (n <= 0) continue;
                const double hgt = std::max(2.0, (row - px(10)) * double(n) / most), at = label + d * col + 4;
                const QRectF r(at, y + row - px(5) - hgt, px(8), hgt);
                bar(p, r, i, lanes[i].rest, 1);
                p.setPen(ink.dim);
                if (n >= 60) put(p, {at + px(10), double(y), col - 16 - px(10), double(row)}, Qt::AlignRight | Qt::AlignVCenter, brief(n));
                found << Part{{at, double(y), col - 12, double(row)}, appName(lanes[i].app) + "  ·  " + english(dateOf(days[d]), "dddd") + "  ·  " + mins(n), {}};
            }
        }
        if (!total) { p.setFont(small), p.setPen(ink.dim); p.drawText(rect(), Qt::AlignCenter, "Nothing was kept this week."); }
        parts = found;
    }
private:
    QStringList days;
    QList<QHash<QString, int>> stats;
    QList<Lane> lanes;
    int total = 0;
};

// ---- the month, shaded by time at the computer; a ring where something is still to do, a dot where there are only words
class MonthView : public Drawn {
public:
    Journal& j;
    explicit MonthView(Journal& a) : j(a) { setFocusPolicy(Qt::StrongFocus); setAccessibleName("Month"); }
    void refresh() {
        const QDate first(dateOf(j.shown).year(), dateOf(j.shown).month(), 1);
        lead = first.dayOfWeek() - 1, days = first.daysInMonth();
        level.clear();
        for (int d = 0; d < days; ++d) { const int s = Journal::sum(j.totalsOf(keyOf(first.addDays(d)))); level << (s <= 0 ? 0 : s < 3600 ? 1 : s < 3 * 3600 ? 2 : s < 6 * 3600 ? 3 : 4); }
        owed = j.owed();
        setFixedHeight(px(24) + px(18) + (lead + days + 6) / 7 * px(28) + px(20));
        update();
    }
protected:
    void keyPressEvent(QKeyEvent* e) override {
        const int k = e->key(), by = k == Qt::Key_Left ? -1 : k == Qt::Key_Right ? 1 : k == Qt::Key_Up ? -7 : k == Qt::Key_Down ? 7 : 0;
        if (by) j.step(by); else QWidget::keyPressEvent(e);
    }
    void focusInEvent(QFocusEvent*) override { update(); }
    void focusOutEvent(QFocusEvent*) override { update(); }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        QList<Part> found;
        const QDate at = dateOf(j.shown), first(at.year(), at.month(), 1);
        const double w = width() / 7.0;
        const int r = std::min(ink.radius, 4);
        QFont title = sized(this, ink.normal);
        title.setFamily(ink.display);
        p.setFont(title), p.setPen(hasFocus() ? ink.fg : ink.dim);
        put(p, {0, 0, width() - px(56) + 0.0, double(px(22))}, Qt::AlignLeft | Qt::AlignVCenter, english(first, "MMMM yyyy"));
        p.setFont(sized(this, ink.normal + 2));
        for (int i : {0, 1}) {
            const QRectF b(width() - px(i ? 24 : 50), 0, px(24), px(22));
            p.setPen(over == i ? ink.accent : ink.dim);
            put(p, b, Qt::AlignCenter, i ? "›" : "‹", false);
            found << Part{b, i ? "Next month" : "Previous month", [this, first, i] { j.show(keyOf(first.addMonths(i ? 1 : -1))); }};
        }
        p.setFont(sized(this, ink.small - 1)), p.setPen(ink.dim);
        const char* names[] = {"Mo", "Tu", "We", "Th", "Fr", "Sa", "Su"};
        for (int i = 0; i < 7; ++i) put(p, {i * w, double(px(24)), w, double(px(16))}, Qt::AlignCenter, names[i], false);
        p.setFont(sized(this, ink.small));
        p.setRenderHint(QPainter::Antialiasing);
        for (int d = 0; d < days; ++d) {
            const int n = lead + d;
            const QString k = keyOf(first.addDays(d));
            const QRectF c(n % 7 * w + 1, px(42) + n / 7 * px(28), w - 2, px(26));
            const bool is = k == j.shown, ahead = k > j.today;
            const int lvl = ahead ? 0 : level[d];
            p.setPen(Qt::NoPen);
            p.setBrush(is ? ink.accent : over == n - lead + 2 ? faded(ink.fg, 0.1) : lvl ? shade(lvl) : QColor(Qt::transparent));
            p.drawRoundedRect(c, r, r);
            if (k == j.today && !is) { p.setPen(ink.accent), p.setBrush(Qt::NoBrush); p.drawRoundedRect(c.adjusted(0.5, 0.5, -0.5, -0.5), r, r); }
            p.setPen(is ? ink.onAccent : ahead ? ink.dim : ink.fg);
            p.drawText(c.adjusted(0, 1, 0, -px(6)), Qt::AlignCenter, QString::number(d + 1));
            const QPointF dot(c.center().x(), c.bottom() - 4);
            if (owed.contains(k)) { p.setPen(QPen(is ? ink.onAccent : ink.amber, 1)), p.setBrush(Qt::NoBrush); p.drawEllipse(dot, 2.5, 2.5); }
            else if (j.known.contains(k) && !lvl) { p.setPen(Qt::NoPen), p.setBrush(is ? ink.onAccent : ink.accent); p.drawEllipse(dot, 2, 2); }
            found << Part{c, {}, [this, k] { j.show(k); }};
        }
        const double y = height() - px(16);
        p.setFont(sized(this, ink.small - 2));
        const QFontMetricsF fm(p.font());
        double x = fm.horizontalAdvance("less") + 5;
        p.setPen(ink.dim);
        put(p, {0, y, x, double(px(14))}, Qt::AlignLeft | Qt::AlignVCenter, "less", false);
        p.setPen(Qt::NoPen);
        for (int i = 0; i < 5; ++i, x += 14) { p.setBrush(i ? shade(i) : faded(ink.fg, 0.07)); p.drawRoundedRect(QRectF(x, y + (px(14) - 10) / 2.0, 10, 10), 2, 2); }
        p.setPen(ink.dim);
        put(p, {x + 1, y, width() - x, double(px(14))}, Qt::AlignLeft | Qt::AlignVCenter, "more time at the computer");
        parts = found;
    }
private:
    int lead = 0, days = 31;
    QList<int> level;
    QSet<QString> owed;
    static QColor shade(int n) { static const double a[] = {0, 0.13, 0.26, 0.42, 0.6}; return faded(ink.amber, a[n]); }
};

// ---- what played, looked through
class PlaysView : public QWidget {
public:
    Journal& j;
    std::function<void()> back = [] {};
    std::function<void(int)> forget = [](int) {};
    QLineEdit* find = new QLineEdit;
    QString mode = "order";
    struct Rows : Drawn { PlaysView& v; QList<PlayRow> rows; explicit Rows(PlaysView& a) : v(a) {} void paintEvent(QPaintEvent*) override { v.paint(*this); } using Drawn::over; using Drawn::put; };
    Rows* list = new Rows(*this);
    explicit PlaysView(Journal& a) : j(a) {
        auto* all = new QVBoxLayout(this);
        all->setContentsMargins(0, 0, 0, 0);
        auto* top = new QHBoxLayout;
        auto* b = new QPushButton("‹ The day");
        b->setProperty("kind", "flat");
        connect(b, &QPushButton::clicked, this, [this] { back(); });
        m_said->setObjectName("dim");
        top->addWidget(b), top->addWidget(m_said, 1);
        for (const auto& [m, name] : {std::pair("order", "In order"), std::pair("song", "By song"), std::pair("artist", "By artist")}) {
            auto* q = new QPushButton(name);
            q->setProperty("kind", "flat"), q->setCheckable(true), q->setAutoExclusive(true), q->setChecked(mode == m);
            connect(q, &QPushButton::clicked, this, [this, m = QString(m)] { mode = m; refresh(); });
            top->addWidget(q);
        }
        all->addLayout(top);
        find->setPlaceholderText("find a song or an artist"), find->setAccessibleName("Find a song or an artist");
        connect(find, &QLineEdit::textChanged, this, [this] { refresh(); });
        all->addWidget(find);
        auto* s = new QScrollArea;
        s->setWidgetResizable(true), s->setFrameShape(QFrame::NoFrame), s->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff), s->setWidget(list);
        list->setObjectName("clear");
        all->addWidget(s, 1);
    }
    void refresh() {
        list->rows = playRows(j.day.music, mode, find->text());
        int h = 0, total = 0;
        for (const PlayRow& r : list->rows) h += r.kind == PlayRow::Hour ? px(22) : px(30);
        for (const Play& m : j.day.music) total += m.e - m.s;
        const auto n = j.day.music.size();
        m_said->setText(QString("%1 play%2").arg(n).arg(n == 1 ? "" : "s") + (n ? "  ·  " + mins(total) : QString()));
        list->setMinimumHeight(h);
        list->update();
    }
private:
    QLabel* m_said = new QLabel;
    void paint(Rows& w) {
        QPainter p(&w);
        QList<Drawn::Part> found;
        const QFont small = sized(&w, ink.small), tiny = sized(&w, ink.small - 1);
        int y = 0;
        for (const PlayRow& r : w.rows) {
            const int h = r.kind == PlayRow::Hour ? px(22) : px(30);
            const double W = w.width(), text = W - px(44) - px(70) - px(24) - 36;
            p.setFont(tiny), p.setPen(r.kind == PlayRow::Sum ? ink.accent : ink.dim);
            Drawn::put(p, {6, double(y), double(px(44)), double(h)}, Qt::AlignLeft | Qt::AlignVCenter, r.kind == PlayRow::Sum ? QString("%1×").arg(r.n) : r.kind == PlayRow::Hour ? r.text : hm(r.s));
            if (r.kind == PlayRow::Hour) p.fillRect(QRectF(px(58), y + h / 2, W - px(64), 1), ink.lineDim);
            else {
                double x = 6 + px(44) + 10;
                p.setFont(small), p.setPen(ink.fg);
                Drawn::put(p, {x, double(y), text * 0.6 - 10, double(h)}, Qt::AlignLeft | Qt::AlignVCenter, r.text + (r.again ? "   · again" : ""));
                p.setPen(ink.dim);
                Drawn::put(p, {x + text * 0.6, double(y), text * 0.4 - 10, double(h)}, Qt::AlignLeft | Qt::AlignVCenter, r.artist);
                p.setFont(tiny);
                Drawn::put(p, {x + text, double(y), double(px(70)), double(h)}, Qt::AlignRight | Qt::AlignVCenter, r.secs < 60 ? QString("< 1 min") : mins(r.secs));
                if (r.kind == PlayRow::One) {
                    const QRectF b(W - px(24), y, px(20), h);
                    p.setPen(w.over == found.size() ? ink.critical : ink.dim);
                    Drawn::put(p, b, Qt::AlignCenter, "×", false);
                    found << Drawn::Part{b, "Forget this play", [this, i = r.index] { forget(i); }};
                }
            }
            y += h;
        }
        if (w.rows.isEmpty()) { p.setFont(small), p.setPen(ink.dim); p.drawText(w.rect(), Qt::AlignCenter, j.day.music.isEmpty() ? "No tracks recorded on this day." : "Nothing of that name played on this day."); }
        w.parts = found;
    }
};

// ---- the desktop, when there is one (ZORIA's shell): it keeps the record, reads the calendars, runs timers and has NOX
class Desktop : public QObject {
public:
    QString root, qs;
    Desktop() {
#ifdef STRATA_ZORIA
        root = qEnvironmentVariable("ZORIA_SHELL_ROOT");
        for (const QString& d : {QCoreApplication::applicationDirPath() + "/..", QString("/usr/share/zoria"), QString("/usr/lib/zoria")})
            if (root.isEmpty() && QFile::exists(d + "/shell.qml")) root = QDir::cleanPath(d);
        if (!root.isEmpty()) qs = QStandardPaths::findExecutable("qs");
#endif
    }
    bool there() const { return !root.isEmpty() && !qs.isEmpty(); }
    void call(const QStringList& what, std::function<void(bool, QString)> then = [](bool, QString) {}) {
        if (!there()) { then(false, {}); return; }
        auto* p = new QProcess(this);
        QTimer::singleShot(6000, p, [p] { p->kill(); });
        connect(p, &QProcess::finished, this, [p, then](int code, QProcess::ExitStatus st) { p->deleteLater(); then(st == QProcess::NormalExit && !code, QString::fromUtf8(p->readAllStandardOutput()).trimmed()); });
        connect(p, &QProcess::errorOccurred, this, [p, then](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) { p->deleteLater(); then(false, {}); } });
        p->start(qs, QStringList{"-p", root, "ipc", "call"} + what);
    }
};

inline QString dropped(const QMimeData* m) { return m->hasUrls() && !m->urls().isEmpty() && m->urls().first().isLocalFile() ? m->urls().first().toLocalFile() : QString(); }

// ---- tasks and habits of the day shown: a click ticks; the bell sets a reminder, under its row
class DutyRow : public Drawn {
public:
    Duty d;
    std::function<void()> tick = [] {}, bell = [] {}, gone = [] {}, open = [] {};
    std::function<void(QString)> file = [](QString) {};
    bool timing = false;
    explicit DutyRow(const Duty& a) : d(a) {
        setFixedHeight(px(26)), setFocusPolicy(Qt::StrongFocus), setAcceptDrops(!d.habit);
        setAccessibleName(d.text + (d.done ? ", done" : ""));
        parts << Part{{}, {}, [this] { tick(); }} << Part{{}, "Open what this is about", [this] { open(); }} << Part{{}, d.at.isEmpty() ? "Remind me" : "Change the reminder", [this] { bell(); }} << Part{{}, "Take off the list", [this] { gone(); }};
        lay();
    }
protected:
    void resizeEvent(QResizeEvent*) override { lay(); }
    void lay() {                                                      // the later parts lie over the first, the whole row
        const double w = width(), h = height(), b = QFontMetricsF(sized(this, ink.small - 1)).horizontalAdvance(d.at) + px(d.at.isEmpty() ? 20 : 24);
        parts[0].at = {0, 0, w, h};
        parts[3].at = {w - px(18), 0, double(px(18)), h};
        parts[2].at = {parts[3].at.left() - b, 0, b, h};
        parts[1].at = d.file.isEmpty() ? QRectF(-99, -99, 1, 1) : QRectF(parts[2].at.left() - px(18), 0, px(18), h);
    }
    void focusInEvent(QFocusEvent*) override { update(); }
    void focusOutEvent(QFocusEvent*) override { update(); }
    void keyPressEvent(QKeyEvent* e) override {
        std::function<void()> f;
        switch (e->key()) {
        case Qt::Key_Space: case Qt::Key_Return: case Qt::Key_Enter: f = tick; break;
        case Qt::Key_R: f = bell; break;
        case Qt::Key_O: if (!d.file.isEmpty()) f = open; break;
        case Qt::Key_Delete: f = gone; break;
        case Qt::Key_Down: focusNextChild(); return;
        case Qt::Key_Up: focusPreviousChild(); return;
        default: break;
        }
        if (f) QTimer::singleShot(0, this, f); else QWidget::keyPressEvent(e);
    }
    void dragEnterEvent(QDragEnterEvent* e) override { if (!dropped(e->mimeData()).isEmpty()) { e->acceptProposedAction(); m_drag = true; update(); } }
    void dragLeaveEvent(QDragLeaveEvent*) override { m_drag = false; update(); }
    void dropEvent(QDropEvent* e) override { m_drag = false; e->acceptProposedAction(); QTimer::singleShot(0, this, [this, f = dropped(e->mimeData())] { file(f); }); }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const double h = height();
        const bool lit = underMouse() || hasFocus() || timing;
        if (m_drag) p.fillRect(rect(), faded(ink.accent, 0.18));
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF box(1.5, (h - 13) / 2, 13, 13);
        p.setPen(QPen(d.done || hasFocus() ? ink.accent : lit ? ink.fg : ink.dim, hasFocus() ? 2 : 1)), p.setBrush(d.done ? ink.accent : QColor(Qt::transparent));
        p.drawRoundedRect(box, d.habit ? 6.5 : 2, d.habit ? 6.5 : 2);   // a square for a task, a disc for a habit
        if (d.done) { p.setPen(QPen(ink.onAccent, 1.6)); p.drawPolyline(QPolygonF{box.topLeft() + QPointF(3, 6.8), box.topLeft() + QPointF(5.6, 9.4), box.topLeft() + QPointF(10, 4)}); }
        double right = (d.file.isEmpty() ? parts[2].at : parts[1].at).left();
        p.setFont(sized(this, ink.small - 1));
        if (!d.note.isEmpty()) { const double w = QFontMetricsF(p.font()).horizontalAdvance(d.note) + 6; p.setPen(d.late ? ink.amber : ink.dim); put(p, {right - w, 0, w, h}, Qt::AlignLeft | Qt::AlignVCenter, d.note, false); right -= w; }
        if (!d.file.isEmpty()) {
            const QRectF s(parts[1].at.center().x() - 4, h / 2 - 5, 8, 10);
            p.setPen(QPen(over == 1 ? ink.accent : ink.dim, 1)), p.setBrush(Qt::NoBrush);
            p.drawRect(s), p.drawLine(s.topLeft() + QPointF(2, 3.5), s.topRight() + QPointF(-2, 3.5)), p.drawLine(s.topLeft() + QPointF(2, 6.5), s.topRight() + QPointF(-2, 6.5));
        }
        if (!d.at.isEmpty() || lit) {                                 // a bell, and its time
            p.setPen(QPen(timing || over == 2 ? ink.accent : ink.dim, 1.2)), p.setBrush(Qt::NoBrush);
            const QPointF c(parts[2].at.left() + px(9), h / 2);
            QPainterPath b(c + QPointF(-4.5, 3));
            b.cubicTo(c + QPointF(-2.5, 1), c + QPointF(-3.5, -5), c + QPointF(0, -5)), b.cubicTo(c + QPointF(3.5, -5), c + QPointF(2.5, 1), c + QPointF(4.5, 3)), b.closeSubpath();
            p.drawPath(b), p.drawLine(c + QPointF(-1, 5), c + QPointF(1, 5));
            if (!d.at.isEmpty()) put(p, parts[2].at.adjusted(px(17), 0, 4, 0), Qt::AlignLeft | Qt::AlignVCenter, d.at, false);
        }
        if (lit) { p.setPen(over == 3 ? ink.critical : ink.dim); p.setFont(sized(this, ink.small + 2)); put(p, parts[3].at, Qt::AlignCenter, "×", false); }
        QFont f = sized(this, ink.small);
        f.setStrikeOut(d.done && !d.habit);
        p.setFont(f), p.setPen(d.done ? ink.dim : ink.fg);
        put(p, {double(px(21)), 0, right - px(27), h}, Qt::AlignLeft | Qt::AlignVCenter, d.text);
    }
private:
    bool m_drag = false;
};

class Checklist : public QWidget {
public:
    Journal& j;
    Desktop& desk;
    std::function<void(QString)> tell = [](QString) {};
    QLineEdit *add = new QLineEdit, *time = nullptr;
    QString timing;                                                   // the row whose reminder is being set
    Checklist(Journal& a, Desktop& b) : j(a), desk(b) {
        auto* all = new QVBoxLayout(this);
        all->setContentsMargins(0, 0, 0, 0), all->setSpacing(px(5));
        m_head->setObjectName("head");
        all->addWidget(m_head);
        all->addLayout(m_events);
        m_inside->setObjectName("clear");
        m_rows = new QVBoxLayout(m_inside);
        m_rows->setContentsMargins(0, 0, px(2), 0), m_rows->setSpacing(0);
        m_scroll->setWidgetResizable(true), m_scroll->setFrameShape(QFrame::NoFrame), m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff), m_scroll->setFocusPolicy(Qt::NoFocus), m_scroll->setWidget(m_inside);
        all->addWidget(m_scroll);
        auto* foot = new QHBoxLayout;
        foot->setSpacing(px(4));
        add->setPlaceholderText("+  something to do…"), add->setAccessibleName("New task or habit"), add->setObjectName("rule"), add->setAcceptDrops(false);
        auto *task = new QPushButton("Task"), *habit = new QPushButton("Habit");
        for (auto* b : {task, habit}) b->setProperty("kind", "flat"), b->setEnabled(false);
        task->setToolTip("For this day. A time at the end reminds: call the bank 14:30"), habit->setToolTip("For every day from today");
        foot->addWidget(add, 1), foot->addWidget(task), foot->addWidget(habit);
        all->addLayout(foot);
        connect(add, &QLineEdit::textChanged, this, [=](const QString& t) { for (auto* b : {task, habit}) b->setEnabled(!t.trimmed().isEmpty()); });
        connect(add, &QLineEdit::returnPressed, this, [this] { put(false); });
        connect(task, &QPushButton::clicked, this, [this] { put(false); });
        connect(habit, &QPushButton::clicked, this, [this] { put(true); });
        setAcceptDrops(true);
    }
    void put(bool habit) {
        const QString t = add->text().trimmed();
        if (t.isEmpty()) return;
        if ((habit ? j.addHabit(t) : j.addTask(t)).isEmpty()) kept(false); else add->clear();
    }
    void refresh() {
        const QList<Duty> now = j.duties(j.shown);
        const QList<Event> events = j.eventsOn(j.shown);
        QString look;                                                 // nothing new to show: what has the focus keeps it
        for (const Duty& d : now) look += QStringList{d.id, d.text, d.at, d.note, d.file, QString::number(d.done)}.join('\x1f') + '\x1e';
        for (const Event& e : events) look += e.title + e.start.toString() + e.place;
        look += timing + QString::number(ink.small) + ink.fg.name() + ink.accent.name();
        if (look == m_look) return;
        m_look = look;
        const auto* was = dynamic_cast<DutyRow*>(QApplication::focusWidget());
        const QString focus = was ? was->d.id : QString(), typed = time ? time->text() : QString();
        for (QLayout* l : {static_cast<QLayout*>(m_events), static_cast<QLayout*>(m_rows)}) while (QLayoutItem* i = l->takeAt(0)) { if (i->widget()) { i->widget()->hide(); i->widget()->deleteLater(); } delete i; }
        time = nullptr;
        QWidget* next = nullptr;
        int open = 0, h = 0;
        for (const Event& e : events) {
            auto* l = new QLabel;
            l->setTextFormat(Qt::PlainText), l->setObjectName("dim");
            l->setText((e.allDay ? QString("all day") : e.start.toString("HH:mm") + "–" + e.end.toString("HH:mm")) + "   " + e.title + (e.place.isEmpty() ? "" : "  ·  " + e.place));
            l->setToolTip(l->text().toHtmlEscaped()), l->setMinimumWidth(1);
            m_events->addWidget(l);
        }
        for (const Duty& d : now) {
            auto* r = new DutyRow(d);
            open += !d.done;
            r->timing = timing == d.id;
            r->tick = [this, id = d.id] { kept(j.toggle(id)); };
            r->gone = [this, id = d.id] { if (timing == id) timing.clear(); kept(j.remove(id)); };
            r->open = [f = d.file] { QDesktopServices::openUrl(QUrl::fromLocalFile(f)); };
            r->file = [this, id = d.id](const QString& f) { kept(j.setFile(id, f)); };
            r->bell = [this, d] { timing = timing == d.id ? QString() : d.id; refresh(); if (time) time->setText(d.at), time->setFocus(), time->selectAll(); };
            m_rows->addWidget(r);
            r->show();                                                // now, not at the next turn: it is to take the focus
            h += px(26);
            if (d.id == focus) next = r;
            if (r->timing) { QWidget* t = dial(d); m_rows->addWidget(t); t->show(); time->setText(typed); h += px(32); }
        }
        m_rows->addStretch(1);
        m_scroll->setVisible(!now.isEmpty());
        if (next) next->setFocus();
        m_scroll->setFixedHeight(std::min(h + 2, px(176)));
        m_head->setText("Checklist" + (now.isEmpty() ? QString() : open ? QString("  ·  %1 open").arg(open) : QString("  ·  all done")));
    }
protected:
    void dragEnterEvent(QDragEnterEvent* e) override { if (!dropped(e->mimeData()).isEmpty()) e->acceptProposedAction(); }
    void dropEvent(QDropEvent* e) override {                          // beside the rows: a new task about it
        const QString f = dropped(e->mimeData());
        e->acceptProposedAction();
        QTimer::singleShot(0, this, [this, f] { kept(!j.addTask("Look at " + QFileInfo(QDir::cleanPath(f)).fileName(), f).isEmpty()); });
    }
private:
    QLabel* m_head = new QLabel;
    QVBoxLayout *m_events = new QVBoxLayout, *m_rows;
    QWidget* m_inside = new QWidget;
    QScrollArea* m_scroll = new QScrollArea;
    QString m_look;
    void kept(bool ok) { if (!ok) tell("The checklist could not be written: " + j.stateDir + "/duties.json"); }
    QWidget* dial(const Duty& d) {
        auto* w = new QWidget;
        auto* l = new QHBoxLayout(w);
        l->setContentsMargins(px(21), 2, 0, 2), l->setSpacing(px(5));
        time = new QLineEdit;
        time->setPlaceholderText("+15 or 22:40"), time->setAccessibleName("Reminder: +minutes or a time"), time->setFixedWidth(px(92));
        auto* says = new QLabel;
        says->setObjectName("dim");
        auto *set = new QPushButton("Set"), *timer = new QPushButton("Timer"), *off = new QPushButton("Off");
        for (auto* b : {set, timer, off}) b->setProperty("kind", "small");
        timer->setVisible(desk.there()), timer->setToolTip("A countdown named after it: the minutes typed, else 25"), off->setVisible(!d.at.isEmpty());
        l->addWidget(time), l->addWidget(says, 1), l->addWidget(set), l->addWidget(timer), l->addWidget(off);
        auto look = [=, this] {
            const QString t = time->text().trimmed();
            const auto at = when(t);
            set->setEnabled(at.has_value());
            timer->setEnabled(t.isEmpty() || (t.startsWith('+') && at));
            says->setText(at && t.startsWith('+') ? "at " + at->at + (at->tomorrow ? " tomorrow" : "") : QString());
        };
        auto keep = [this, id = d.id] { if (!when(time->text())) return; const QString t = time->text(); timing.clear(); kept(j.remind(id, t)); refresh(); };
        connect(time, &QLineEdit::textChanged, w, look);
        connect(time, &QLineEdit::returnPressed, w, [=] { QTimer::singleShot(0, w, keep); });
        connect(set, &QPushButton::clicked, w, [=] { QTimer::singleShot(0, w, keep); });
        connect(off, &QPushButton::clicked, w, [this, id = d.id] { timing.clear(); QTimer::singleShot(0, this, [this, id] { kept(j.remind(id, {})); refresh(); }); });
        connect(timer, &QPushButton::clicked, w, [this, id = d.id] {
            const QString t = time->text().trimmed();
            desk.call({"strata", "dutyTimer", id, QString::number(t.startsWith('+') ? t.mid(1).trimmed().toInt() : 25)}, [this](bool ok, const QString& said) { if (!ok || said != "true") tell("The desktop did not start the countdown"); });
            timing.clear();
            QTimer::singleShot(0, this, [this] { refresh(); });
        });
        auto* esc = new QShortcut(Qt::Key_Escape, time, nullptr, nullptr, Qt::WidgetShortcut);
        connect(esc, &QShortcut::activated, this, [this] { timing.clear(); QTimer::singleShot(0, this, [this] { refresh(); }); });
        look();
        return w;
    }
};

// ---- the window
class Window : public QWidget {
public:
    Journal& j;
    Desktop desk;
    DayView* day;
    WeekView* week;
    PlaysView* plays;
    MonthView* month;
    Checklist* list;
    QStackedWidget* pages = new QStackedWidget;
    QPlainTextEdit* entry = new QPlainTextEdit;
    QPushButton *more = new QPushButton("⋯"), *asDay = new QPushButton("Day"), *asWeek = new QPushButton("Week"), *now = new QPushButton("Today");
    QLabel *date = new QLabel, *time = new QLabel, *word = new QLabel;
    bool keeping = true, songs = false, nox = false;                  // as the desktop's settings say

    explicit Window(Journal& a) : j(a) {
        setObjectName("root"), setWindowTitle("STRATA");
        dress(apptheme::load());
        day = new DayView(j), week = new WeekView(j), plays = new PlaysView(j), month = new MonthView(j), list = new Checklist(j, desk);
        apptheme::watch(this, [this](const apptheme::Theme& t) { dress(t); refresh(); });
        songs = !desk.there();                                        // alone, it shows whatever its record has
        resize(px(920), px(680)), setMinimumSize(px(700), px(430));
        auto* both = new QHBoxLayout(this);
        both->setContentsMargins(px(16), px(14), px(16), px(14)), both->setSpacing(px(14));
        auto* left = new QVBoxLayout;
        left->setSpacing(px(12));
        auto* top = new QHBoxLayout;
        top->setSpacing(px(4));
        date->setObjectName("date"), time->setObjectName("dim"), word->setObjectName("word"), word->setWordWrap(true);
        for (QLabel* l : {date, time, word}) l->setTextFormat(Qt::PlainText);
        time->setMinimumWidth(1);
        auto *back = new QPushButton("‹"), *on = new QPushButton("›");
        back->setAccessibleName("Earlier"), on->setAccessibleName("Later"), more->setAccessibleName("More");
        for (auto* b : {back, on, now, asDay, asWeek, more}) b->setProperty("kind", "flat");
        for (auto* b : {asDay, asWeek}) b->setCheckable(true), b->setAutoExclusive(true);
        asDay->setChecked(true);
        top->addWidget(date), top->addSpacing(px(8)), top->addWidget(time, 1);
        for (auto* b : {back, on, now, asDay, asWeek, more}) top->addWidget(b);
        left->addLayout(top), left->addWidget(word);
        for (QWidget* w : std::initializer_list<QWidget*>{day, week}) {
            auto* s = new QScrollArea;
            s->setWidgetResizable(true), s->setFrameShape(QFrame::NoFrame), s->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff), s->setFocusPolicy(Qt::NoFocus), s->setWidget(w);
            w->setObjectName("clear");
            pages->addWidget(s);
        }
        pages->addWidget(plays);
        left->addWidget(pages, 1);
        auto* rule = new QWidget;
        rule->setObjectName("line"), rule->setFixedWidth(1), rule->setAttribute(Qt::WA_StyledBackground);
        auto* side = new QWidget;
        side->setFixedWidth(px(284));
        auto* right = new QVBoxLayout(side);
        right->setContentsMargins(0, 0, 0, 0), right->setSpacing(px(12));
        auto* head = new QLabel("Entry");
        head->setObjectName("head");
        entry->setPlaceholderText("What was this day?"), entry->setAccessibleName("Your words for the day"), entry->setMinimumHeight(px(84)), entry->setTabChangesFocus(true);
        right->addWidget(month), right->addWidget(list), right->addWidget(head), right->addWidget(entry, 1);
        both->addLayout(left, 1), both->addWidget(rule), both->addWidget(side);

        connect(back, &QPushButton::clicked, this, [this] { j.step(asWeek->isChecked() ? -7 : -1); });
        connect(on, &QPushButton::clicked, this, [this] { j.step(asWeek->isChecked() ? 7 : 1); });
        connect(now, &QPushButton::clicked, this, [this] { j.show(j.today); });
        connect(asDay, &QPushButton::clicked, this, [this] { page(0); });
        connect(asWeek, &QPushButton::clicked, this, [this] { page(1); });
        connect(more, &QPushButton::clicked, this, [this] { auto* m = menu(); m->setAttribute(Qt::WA_DeleteOnClose); m->popup(more->mapToGlobal(QPoint(more->width() - m->sizeHint().width(), more->height()))); });
        connect(entry, &QPlainTextEdit::textChanged, this, [this] { if (!m_filling) j.write(entry->toPlainText()); });
        week->pick = [this](const QString& k) { asDay->setChecked(true); page(0); j.show(k); };
        plays->back = [this] { page(0); };
        plays->forget = [this](int i) { forget("play:" + QString::number(i)); };
        list->tell = [this](const QString& s) { say(s); };
        new QShortcut(Qt::ALT | Qt::Key_Left, this, back, &QPushButton::click);
        new QShortcut(Qt::ALT | Qt::Key_Right, this, on, &QPushButton::click);
        new QShortcut(QKeySequence::Close, this, [this] { close(); });
        new QShortcut(Qt::Key_Escape, this, [this] { if (pages->currentIndex() == 2) { if (plays->find->text().isEmpty()) page(0); else plays->find->clear(); } else close(); });
        j.changed = [this] { refresh(); };
        m_ask.setInterval(5 * 60000);
        connect(&m_ask, &QTimer::timeout, this, [this] { ask(); });
        say({});
        page(0);
        m_ask.start();
    }
    ~Window() override { j.changed = [] {}; }
    void bring() { show(); setWindowState(windowState() & ~Qt::WindowMinimized); raise(); activateWindow(); ask(); }
    void page(int i) { pages->setCurrentIndex(i); refresh(); }
    void say(const QString& s) { word->setText(s); word->setVisible(!s.isEmpty()); }

    void forget(const QString& what) {                                // who keeps today's record forgets in it
        const QString k = j.shown;
        if (!desk.there()) { if (!j.forget(k, what)) say("The record of that day could not be changed"); return; }
        desk.call({"strata", "forget", k, what}, [this, k, what](bool ok, const QString&) { if (!ok && !j.forget(k, what)) say("The record of that day could not be changed"); });
    }
    QMenu* menu() {
        auto* m = new QMenu(this);
        if (desk.there()) {
            auto* s = m->addAction("Keep the songs that play", this, [this] {
                const bool on = !songs;
                desk.call({"action", "setting", "config.journalMusic", on ? "true" : "false"}, [this, on](bool ok, const QString&) { if (ok) songs = on, refresh(); else say("The desktop did not answer"); });
            });
            s->setCheckable(true), s->setChecked(songs);
        }
        if (songs && !j.day.music.isEmpty()) m->addAction("Look through what played", this, [this] { asDay->setChecked(true); page(2); plays->find->setFocus(); });
        if (nox) m->addAction("Summarise with NOX", this, [this] { j.flush(); desk.call({"nox", "strata", j.shown}, [this](bool ok, const QString&) { if (!ok) say("The desktop did not answer"); }); });
        m->addAction("Open the folder", this, [this] { QDir().mkpath(j.entryDir); QDesktopServices::openUrl(QUrl::fromLocalFile(j.entryDir)); });
        m->addSeparator();
        if (songs && !j.day.music.isEmpty()) m->addAction("Forget the songs…", this, [this] { sure("Forget the songs of this day?", "What played on " + english(dateOf(j.shown), "d MMMM") + " is taken out of the record. This cannot be undone.", "music"); });
        m->addAction("Forget the day…", this, [this] { sure("Forget this day?", "The record of " + english(dateOf(j.shown), "d MMMM") + " goes: the applications, the songs, the notes. What you wrote for the day stays.", "all"); });
        return m;
    }
    void refresh() {
        if (j.shown != m_asked) ask();                                // that day's events are the desktop's to tell
        const bool dayPage = pages->currentIndex() != 1;
        date->setText(english(dateOf(j.shown), width() < px(800) ? "ddd, d MMM" : "dddd, d MMMM") + (dateOf(j.shown).year() == dateOf(j.today).year() ? "" : " " + QString::number(dateOf(j.shown).year())));
        time->setText(dayPage && j.day.active() > 0 ? mins(j.day.active()) + (width() < px(800) ? "" : " at the computer") : QString());
        now->setVisible(j.shown != j.today);
        day->songs = songs, day->keeping = keeping;
        if (pages->currentIndex() == 0) day->refresh(); else if (!dayPage) week->refresh(); else plays->refresh();
        month->refresh(), list->refresh();
        if (!j.unsaved() && entry->toPlainText() != j.entry) {        // filling it in is not an edit
            m_filling = true;
            const int at = entry->textCursor().position();
            entry->setPlainText(j.entry);
            QTextCursor c = entry->textCursor();
            c.setPosition(std::min(at, int(entry->toPlainText().size())));
            entry->setTextCursor(c);
            m_filling = false;
        }
    }
protected:
    void resizeEvent(QResizeEvent* e) override { if ((e->oldSize().width() < px(800)) != (width() < px(800))) QTimer::singleShot(0, this, [this] { refresh(); }); }
    void closeEvent(QCloseEvent* e) override {
        if (!j.flush() && QMessageBox::question(this, "STRATA", "What you wrote for the day could not be saved in\n" + j.entryDir + "\n\nClose anyway?") != QMessageBox::Yes) { e->ignore(); return; }
        e->accept();
        QTimer::singleShot(0, qApp, &QCoreApplication::quit);
    }
private:
    QTimer m_ask;
    QString m_asked;
    bool m_filling = false;
    void sure(const QString& title, const QString& text, const QString& what) {
        auto* b = new QMessageBox(QMessageBox::NoIcon, title, title, QMessageBox::Cancel, this);
        b->setInformativeText(text), b->setAttribute(Qt::WA_DeleteOnClose);
        auto* yes = b->addButton("Forget", QMessageBox::DestructiveRole);
        connect(b, &QMessageBox::buttonClicked, this, [this, yes, what](QAbstractButton* p) { if (p == yes) forget(what); });
        b->open();
    }
    void ask() {                                                      // what it keeps, and the calendars' events of the day shown
        m_asked = j.shown;
        desk.call({"strata", "about", m_asked}, [this, k = m_asked](bool ok, const QString& said) {
            const QJsonObject o = QJsonDocument::fromJson(said.toUtf8()).object();
            if (!ok || o.isEmpty() || k != m_asked) return;
            keeping = o["keeping"].toBool(true), songs = o["songs"].toBool(), nox = o["nox"].toBool();
            j.events.clear();
            for (const auto& v : o["events"].toArray()) {
                const auto e = v.toObject();
                j.events << Event{e["title"].toString(), e["place"].toString(), QDateTime::fromMSecsSinceEpoch(qint64(e["start"].toDouble())), QDateTime::fromMSecsSinceEpoch(qint64(e["end"].toDouble())), e["allDay"].toBool()};
            }
            j.moveEntries(o["entries"].toString());
            refresh();
        });
    }
    void dress(const apptheme::Theme& t) {
        const double u = t.uiScale / 100.0;                            // for lengths; the font sizes come at their full size
        const int n = t.fontNormal, sm = t.fontSmall, r = qRound(t.radius * u);
        ink = {t.bg, t.bgAlt, t.bgRaised, t.fg, t.fgDim, t.fgFaint, t.line, t.lineDim, t.accent, t.onAccent, t.critical, t.amber, t.dark, n, sm, t.fontLarge, r, u, t.fontDisplay};
        QString s = R"(
            QWidget { color: @fg; font-family: "@font"; font-size: @npx; }
            #root, QDialog, QMessageBox { background: @bg; } #clear, QScrollArea, QStackedWidget { background: transparent; } #line { background: @lineDim; }
            #date { font-family: "@display"; font-size: @hpx; } #dim { color: @dim; font-size: @spx; } #word { color: @critical; font-size: @spx; } #head { color: @dim; font-size: @spx; font-weight: 600; }
            QPushButton { outline: none; background: transparent; border: 1px solid @faint; border-radius: @bpx; padding: 4px 11px; }
            QPushButton:hover { border-color: @line; background: @alt; } QPushButton:focus { border-color: @line; } QPushButton:pressed { background: @raised; } QPushButton:disabled { color: @dim; border-color: @lineDim; }
            QPushButton[kind="small"] { font-size: @spx; padding: 1px 6px; }
            QPushButton[kind="flat"] { border-color: transparent; color: @dim; padding: 2px 7px; font-size: @spx; } QPushButton[kind="flat"]:hover, QPushButton[kind="flat"]:focus { color: @fg; border-color: @faint; }
            QPushButton[kind="flat"]:checked { background: @accent; color: @onAccent; } QPushButton[kind="flat"]:disabled { color: @faint; }
            QLineEdit { background: @alt; border: 1px solid @lineDim; border-radius: @bpx; padding: 3px 7px; font-size: @spx; selection-background-color: @accent; selection-color: @onAccent; } QLineEdit:focus { border-color: @accent; }
            #rule { background: transparent; border: none; border-bottom: 1px solid @line; border-radius: 0; padding: 4px 1px; } #rule:focus { border-bottom-color: @accent; }
            QPlainTextEdit { background: @alt; border: 1px solid @lineDim; border-radius: @bpx; padding: 5px; selection-background-color: @accent; selection-color: @onAccent; } QPlainTextEdit:focus { border-color: @accent; }
            QMenu { background: @raised; border: 1px solid @line; padding: 5px; } QMenu::item { padding: 5px 16px 5px 24px; } QMenu::item:selected { background: @accent; color: @onAccent; } QMenu::separator { height: 1px; background: @lineDim; margin: 5px 6px; }
            QToolTip { background: @fg; color: @bg; border: none; padding: 4px 7px; font-size: @spx; }
            QScrollBar:vertical { background: transparent; width: 7px; margin: 0; } QScrollBar::handle:vertical { background: @faint; min-height: 28px; } QScrollBar::handle:vertical:hover { background: @dim; } QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { background: none; height: 0; }
        )";
        const QList<QPair<QString, QString>> put{{"@onAccent", t.onAccent}, {"@accent", t.accent}, {"@lineDim", t.lineDim}, {"@line", t.line}, {"@raised", t.bgRaised}, {"@alt", t.bgAlt}, {"@bg", t.bg}, {"@fg", t.fg}, {"@display", QString(t.fontDisplay).remove('"')},
            {"@dim", t.fgDim}, {"@faint", t.fgFaint}, {"@critical", t.critical}, {"@font", QString(t.font).remove('"')}, {"@npx", QString("%1px").arg(n)}, {"@spx", QString("%1px").arg(sm)}, {"@hpx", QString("%1px").arg(ink.large)}, {"@bpx", QString("%1px").arg(std::min(r, 7))}};
        for (const auto& [a, b] : put) s.replace(a, b);
        qApp->setStyleSheet(s);
    }
};

}  // namespace ui
