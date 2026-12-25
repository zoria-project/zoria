// ui.hpp — the pieces SYSADMIN's window is made of, drawn in the desktop's own look: buttons with their keys, rows of
// them that wrap, the table with groups and lines, the strip of the machine's readings and the full left column.
#pragma once
#include "cats.hpp"
#include "term.hpp"
#include "theme.hpp"
#include "vitals.hpp"

#include <QtWidgets>

namespace ui {

struct Ink {
    QColor bg, alt, raised, fg, dim, faint, line, lineDim, accent, onAccent, critical, amber;
    int normal = 14, small = 12, large = 16, radius = 0;
    double u = 1;
    QString font, display, mono;
    bool flat = false;                                              // icons without their colours
};
inline Ink ink;
inline int px(double n) { return qRound(n * ink.u); }
inline QFont face(int size, bool bold = false) { QFont f(ink.font); f.setPixelSize(std::max(8, px(size))); f.setBold(bold); f.setFeature("tnum", 1); return f; }
inline QColor faded(QColor c, double a) { c.setAlphaF(float(a)); return c; }
inline void take(const apptheme::Theme& t) {
    ink.bg = t.bg, ink.alt = t.bgAlt, ink.raised = t.bgRaised, ink.fg = t.fg, ink.dim = t.fgDim, ink.faint = t.fgFaint, ink.line = t.line, ink.lineDim = t.lineDim;
    ink.accent = t.accent, ink.onAccent = t.onAccent, ink.critical = t.critical, ink.amber = t.amber;
    ink.u = std::clamp(t.uiScale, 50, 300) / 100.0 * std::clamp(t.fontNormal, 9, 30) / 14.0;
    ink.radius = std::clamp(t.radius, 0, 14);
    ink.font = t.font, ink.display = t.fontDisplay;
    ink.flat = t.iconStyle != "theme";
    ink.mono = QFontInfo(QFont(t.font)).fixedPitch() || QFontDatabase::isFixedPitch(t.font) ? t.font : QFontDatabase::hasFamily("Iosevka Nerd Font") ? QString("Iosevka Nerd Font") : QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
    if (!t.iconTheme.isEmpty()) QIcon::setThemeName(t.iconTheme);
}
inline void text(QPainter& p, QRectF r, int flags, const QString& s, Qt::TextElideMode cut = Qt::ElideRight) { p.drawText(r, flags | Qt::TextSingleLine, QFontMetricsF(p.font()).elidedText(s, cut, r.width() + 1)); }
inline void bar(QPainter& p, QRectF r, double share, QColor c) { p.fillRect(r, ink.lineDim); if (share > 0) p.fillRect(QRectF(r.x(), r.y(), std::max(1.0, r.width() * std::min(1.0, share)), r.height()), c); }
inline double corner() { return ink.radius > 0 ? std::min(px(10), ink.radius) : 0; }
inline void panel(QPainter& p, QRectF r, QColor fill, QColor line = Qt::transparent) {      // a surface, with the corners of the look
    p.save();
    p.setRenderHint(QPainter::Antialiasing, corner() > 0);
    p.setPen(line.alpha() ? QPen(line) : QPen(Qt::NoPen)), p.setBrush(fill);
    if (corner() > 0) p.drawRoundedRect(line.alpha() ? r.adjusted(0.5, 0.5, -0.5, -0.5) : r, corner(), corner()); else p.drawRect(line.alpha() ? r.adjusted(0, 0, -1, -1) : r);
    p.restore();
}
inline void trace(QPainter& p, QRectF r, const QList<float>& v, int most, double top, QColor c, double under = 0) {       // the newest at the right edge
    if (v.size() < 2 || top <= 0) return;
    QPolygonF line;
    const double step = r.width() / std::max(1, most - 1);
    for (int i = 0; i < v.size(); ++i) line << QPointF(r.right() - (int(v.size()) - 1 - i) * step, r.bottom() - std::clamp(double(v[i]) / top, 0.0, 1.0) * r.height());
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    if (under > 0) { QPolygonF whole = line; whole << QPointF(line.last().x(), r.bottom()) << QPointF(line.first().x(), r.bottom()); p.setPen(Qt::NoPen), p.setBrush(faded(c, under)), p.drawPolygon(whole); }
    p.setPen(QPen(c, std::max(1.0, ink.u))), p.setBrush(Qt::NoBrush);
    p.drawPolyline(line);
    p.restore();
}
inline double topOf(const QList<float>& v, double least) { double t = least; for (float x : v) t = std::max(t, double(x)); return t * 1.1; }

// ------------------------------------------------------------------------------------------------ a button and its key
class Btn : public QAbstractButton {
public:
    QString key;
    bool on = false, danger = false, asked = false, bare = false;
    Btn(const QString& words, const QString& k = {}, QWidget* parent = nullptr) : QAbstractButton(parent), key(k) { setText(words); setFocusPolicy(Qt::NoFocus); setCursor(Qt::PointingHandCursor); setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed); }
    void set(bool o) { if (on != o) on = o, update(); }
    QSize sizeHint() const override {
        const QFontMetrics m(face(12, true));
        return {m.horizontalAdvance(words()) + (key.isEmpty() ? 0 : m.horizontalAdvance(key) + px(9)) + px(bare ? 10 : 18), px(23)};
    }
    QSize minimumSizeHint() const override { return sizeHint(); }
protected:
    QString words() const { return asked ? "CONFIRM?" : text(); }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const bool over = underMouse() && isEnabled();
        const QColor main = asked || danger ? ink.critical : ink.fg;
        QColor back = on ? ink.accent : asked ? ink.critical : over ? ink.raised : QColor(Qt::transparent), words_ = on ? ink.onAccent : asked ? ink.bg : main;
        if (!isEnabled()) words_ = ink.faint;
        p.setRenderHint(QPainter::Antialiasing, ink.radius > 0);
        p.setPen(bare ? QPen(Qt::NoPen) : QPen(on ? ink.accent : isEnabled() && (asked || danger) ? ink.critical : over ? ink.dim : ink.lineDim));
        p.setBrush(back);
        const double r = std::min(ink.radius, height() / 2 - 1);
        if (r > 0) p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), r, r); else p.drawRect(rect().adjusted(0, 0, -1, -1));
        const int pad = px(bare ? 5 : 9);
        p.setFont(face(12, true));
        p.setPen(words_);
        p.drawText(rect().adjusted(pad, 0, -pad, 0), Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine, words());
        p.setFont(face(12));
        p.setPen(on || asked ? faded(words_, 0.75) : ink.dim);
        p.drawText(rect().adjusted(pad, 0, -pad, 0), Qt::AlignVCenter | Qt::AlignRight | Qt::TextSingleLine, key);
    }
};

class Flow : public QWidget {                                       // widgets in rows that wrap
public:
    QList<QWidget*> items;
    int gap = 5;
    explicit Flow(QWidget* parent = nullptr) : QWidget(parent) { QSizePolicy s(QSizePolicy::Preferred, QSizePolicy::Fixed); s.setHeightForWidth(true); setSizePolicy(s); }
    void add(QWidget* w) { w->setParent(this); w->show(); items << w; }
    void clear() { for (QWidget* w : items) { w->hide(); w->deleteLater(); } items.clear(); }
    int place(int width, bool really) {
        int x = 0, y = 0, high = 0;
        const int g = px(gap);
        for (QWidget* w : items) {
            const QSize s = w->sizeHint();
            if (x > 0 && x + s.width() > width) x = 0, y += high + g, high = 0;
            if (really) w->setGeometry(x, y, std::min(s.width(), width), s.height());
            x += s.width() + g, high = std::max(high, s.height());
        }
        return y + high;
    }
    void settle() { setFixedHeight(std::max(1, place(width(), true))); }
    QSize minimumSizeHint() const override { return {px(60), 1}; }
protected:
    void resizeEvent(QResizeEvent*) override { settle(); }
};

// ------------------------------------------------------------------------------------------------ the table
struct Line {
    bool head = false;                                              // a group's name, not something to pick
    QString id, note;                                               // id: what it is, whatever its place
    QStringList cells;
    QIcon icon;
    int depth = 0;
    bool can = false, open = false, alert = false, warn = false, dim = false;       // can: there is something inside to open
    double heat = 0;                                                // 0..1: how hot its CPU cell is
    QList<float> hist;
    cats::Data d;
    QList<double> by;                                               // what each column sorts by, when not by its words
};
class Table : public QAbstractScrollArea {
public:
    QList<cats::Col> cols;
    int nameCol = 0, sortCol = -1, histMost = 20;
    bool sortDown = true, sortable = true, icons = false;
    QList<Line> lines;
    QString picked, empty;                                          // picked: the id; empty when what was picked is gone
    int last = 0;                                                   // where it stood, for the arrows to go on from
    std::function<void()> onPick, onSort;
    std::function<void(const QString&, bool)> onOpen;
    std::function<void()> onEnter;
    std::function<bool()> onRight;                                  // for a view with something beside its lines
    Table() { setFocusPolicy(Qt::StrongFocus); setFrameShape(NoFrame); setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); viewport()->setMouseTracking(true); setMinimumWidth(px(200)); }

    int rowH() const { return px(22); }
    int headH() const { return px(22); }
    int room() const { return std::max(1, (viewport()->height() - headH()) / rowH()) * rowH(); }      // whole rows only: none is cut in half
    int top() const { return (verticalScrollBar()->value() + rowH() / 2) / rowH() * rowH(); }
    int at(const QString& id) const { if (!id.isEmpty()) for (int i = 0; i < lines.size(); ++i) if (!lines[i].head && lines[i].id == id) return i; return -1; }
    const Line* now() const { const int i = at(picked); return i < 0 ? nullptr : &lines[i]; }
    void put(const QList<Line>& l) {                                // the selection stays with the thing, never with the place
        lines = l;
        const int i = at(picked);
        if (i >= 0) last = i; else if (!picked.isEmpty()) picked.clear();
        range();
        viewport()->update();
    }
    void pick(int i, bool tell = true) {
        if (i < 0 || i >= lines.size() || lines[i].head) return;
        picked = lines[i].id, last = i;
        const int y = i * rowH(), v = top(), h = room();
        if (y < v) verticalScrollBar()->setValue(i > 0 && lines[i - 1].head ? y - rowH() : y); else if (y + rowH() > v + h) verticalScrollBar()->setValue(y + rowH() - h);
        viewport()->update();
        if (tell && onPick) onPick();
    }
    void move(int by) {
        if (lines.isEmpty()) return;
        const int step = by > 0 ? 1 : -1;
        int i = at(picked) >= 0 ? at(picked) : by > 0 ? last - 1 : last, found = -1;
        for (int left = std::abs(by); left > 0;) {
            i += step;
            if (i < 0 || i >= lines.size()) break;
            if (!lines[i].head) found = i, --left;
        }
        if (found >= 0) pick(found);
        else if (at(picked) < 0) for (int k = 0; k < lines.size(); ++k) if (!lines[k].head) { pick(k); break; }
    }
    void scrollBack() { verticalScrollBar()->setValue(0); }
    QRect rowRect(int i) const { return {0, headH() + i * rowH() - top(), viewport()->width(), rowH()}; }
    QList<int> widths() const {                                     // in pixels; 0: no room for that one at all
        const int cw = QFontMetrics(face(13)).horizontalAdvance('0'), pad = px(12), all = viewport()->width() - px(16);
        QList<int> w;
        double fixed = 0;
        int rest = -1;
        for (int i = 0; i < cols.size(); ++i) { if (cols[i].w == 0) rest = i; w << (cols[i].w ? cols[i].w * cw + pad : 0); }
        // the line of the last minute is the first to give its place up
        const int need = rest < 0 ? 0 : cw * (rest == 0 ? 26 : 18);
        for (int x : w) fixed += x;
        for (int i = 0; i < w.size(); ++i) if (cols[i].t.startsWith("LAST ") && fixed + need > all) fixed -= w[i], w[i] = 0;
        if (fixed + need > all && fixed > 0) { const double s = std::max(0.3, (all - need) / fixed); double sum = 0; for (int& x : w) { if (x) x = std::max(int(cw * 4 + pad), int(x * s)); sum += x; } fixed = sum; }
        if (rest >= 0) w[rest] = std::max(cw * 8, int(all - fixed));
        return w;
    }
protected:
    int hover = -1;
    void range() { verticalScrollBar()->setRange(0, std::max(0, int(lines.size()) * rowH() - room())); verticalScrollBar()->setPageStep(room()); verticalScrollBar()->setSingleStep(rowH() * 2); }
    void resizeEvent(QResizeEvent*) override { range(); }
    void scrollContentsBy(int, int) override { viewport()->update(); }
    int hit(QPoint p) const { const int i = p.y() < headH() ? -1 : p.y() >= headH() + room() ? -1 : (p.y() - headH() + top()) / rowH(); return i >= 0 && i < lines.size() ? i : -1; }
    static int arrowX(const Line& l) { return px(8) + l.depth * px(16); }
    bool event(QEvent* e) override {
        if (e->type() == QEvent::ToolTip) {                         // what does not fit is said whole
            auto* h = static_cast<QHelpEvent*>(e);
            const int i = hit(viewport()->mapFrom(this, h->pos()));
            if (i >= 0 && !lines[i].head) {
                const QList<int> w = widths();
                int x = px(8);
                for (int c = 0; c < w.size(); x += w[c++]) {
                    const QPoint p = viewport()->mapFrom(this, h->pos());
                    if (p.x() < x || p.x() >= x + w[c]) continue;
                    const QString s = lines[i].cells.value(c) + (c == nameCol && !lines[i].note.isEmpty() ? "\n" + lines[i].note : "");
                    if (QFontMetrics(face(13)).horizontalAdvance(s) > w[c] - px(12)) QToolTip::showText(h->globalPos(), "<p style='white-space:pre-wrap'>" + s.toHtmlEscaped() + "</p>", this); else QToolTip::hideText();
                    return true;
                }
            }
            QToolTip::hideText();
            return true;
        }
        return QAbstractScrollArea::event(e);
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(viewport());
        p.fillRect(viewport()->rect(), ink.bg);
        const QList<int> w = widths();
        const int W = viewport()->width();
        for (int i = top() / rowH(); i < lines.size(); ++i) {
            const Line& l = lines[i];
            const QRect r = rowRect(i);
            if (r.bottom() > headH() + room()) break;
            const bool sel = !l.head && l.id == picked;
            if (sel) panel(p, r, hasFocus() ? ink.accent : faded(ink.accent, 0.7)); else if (i == hover && !l.head) p.fillRect(r, ink.raised); else if (i % 2 && !l.head) p.fillRect(r, ink.alt);
            int x = px(8);
            for (int c = 0; c < w.size(); x += w[c++]) {
                if (w[c] <= 0) continue;
                QRectF cell(x, r.top(), w[c] - px(12), r.height());
                const QString s = l.cells.value(c);
                QColor col = sel ? ink.onAccent : l.head ? ink.dim : l.alert ? ink.critical : l.warn ? ink.amber : l.dim ? ink.dim : ink.fg;
                if (cols[c].t.startsWith("LAST ") && cols[c].w >= 18 && !l.head) { trace(p, cell.adjusted(0, px(5), px(4), -px(5)), l.hist, histMost, topOf(l.hist, cols[c].t == "LAST HOUR" ? 1 : 0.06), sel ? ink.onAccent : ink.dim, 0.16); continue; }
                if (c == nameCol) {
                    if (c == 0) {
                        cell.setLeft(cell.left() + (l.head ? 0 : l.depth * px(16)));
                        if (l.can) {
                            p.save();
                            p.setRenderHint(QPainter::Antialiasing);
                            p.setPen(Qt::NoPen), p.setBrush(sel ? ink.onAccent : ink.dim);
                            const QPointF o(cell.left() + px(4), r.center().y() + 0.5);
                            const double a = px(3.2);
                            p.drawPolygon(l.open ? QPolygonF{{o.x() - a, o.y() - a * 0.7}, {o.x() + a, o.y() - a * 0.7}, {o.x(), o.y() + a}} : QPolygonF{{o.x() - a * 0.7, o.y() - a}, {o.x() + a, o.y()}, {o.x() - a * 0.7, o.y() + a}});
                            p.restore();
                        }
                        if (!l.head && (icons || l.depth || l.can)) cell.setLeft(cell.left() + px(14));
                    }
                    if (icons && !l.head && l.depth == 0) {
                        const int s16 = px(15);
                        const QRect box(int(cell.left()), r.top() + (r.height() - s16) / 2, s16, s16);
                        if (!l.icon.isNull()) l.icon.paint(&p, box, Qt::AlignCenter, ink.flat ? QIcon::Disabled : QIcon::Normal);
                        else { p.setPen(sel ? ink.onAccent : l.warn ? ink.amber : ink.faint); p.setBrush(Qt::NoBrush); p.drawRoundedRect(QRectF(box).adjusted(1.5, 1.5, -1.5, -1.5), px(2), px(2)); }
                        cell.setLeft(cell.left() + s16 + px(7));
                    }
                    p.setFont(face(l.head ? 12 : 13, !l.head && icons && l.depth == 0));
                    p.setPen(col);
                    text(p, cell, Qt::AlignVCenter | Qt::AlignLeft, s, l.depth && !icons ? Qt::ElideMiddle : Qt::ElideRight);
                    const double used = QFontMetricsF(p.font()).horizontalAdvance(s) + px(10);
                    if (!l.note.isEmpty() && used + px(30) < cell.width()) {
                        p.setFont(face(12));
                        p.setPen(sel ? faded(ink.onAccent, 0.8) : l.warn ? ink.amber : ink.dim);
                        text(p, cell.adjusted(used, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, l.note);
                    }
                    continue;
                }
                const bool nothing = s == "0%" || s == "–";
                if (cols[c].t == "CPU" && l.heat >= 0.25 && !l.head) { const double hw = px(42); const QRectF hot(cell.right() - hw + px(4), r.top() + px(2), hw, r.height() - px(4)); p.fillRect(hot, ink.critical); col = ink.bg; }
                else if (nothing && !sel) col = ink.faint;
                p.setFont(face(l.head ? 12 : 13));
                p.setPen(col);
                text(p, cell, Qt::AlignVCenter | (cols[c].right ? Qt::AlignRight : Qt::AlignLeft), s);
            }
        }
        panel(p, QRectF(0, 0, W, headH()), ink.raised);                   // the names of the columns stay
        int x = px(8);
        for (int c = 0; c < w.size(); x += w[c++]) {
            if (w[c] <= 0) continue;
            p.setFont(face(12, c == sortCol)), p.setPen(c == sortCol ? ink.fg : ink.dim);
            const bool shift = c == 0 && nameCol == 0 && icons;
            text(p, QRectF(x + (shift ? px(36) : 0), 0, w[c] - px(12) - (shift ? px(36) : 0), headH()), Qt::AlignVCenter | (cols[c].right || (cols[c].t.startsWith("LAST ") && cols[c].w >= 18) ? Qt::AlignRight : Qt::AlignLeft), cols[c].t + (c == sortCol ? (sortDown ? " ▾" : " ▴") : ""), Qt::ElideRight);
        }
        if (lines.isEmpty() && !empty.isEmpty()) { p.setFont(face(13)); p.setPen(ink.dim); p.drawText(viewport()->rect().adjusted(px(20), headH() + px(16), -px(20), 0), Qt::AlignTop | Qt::AlignLeft | Qt::TextWordWrap, empty); }
    }
    void mousePressEvent(QMouseEvent* e) override {
        if (e->button() != Qt::LeftButton) return;
        setFocus(Qt::MouseFocusReason);
        const QPoint q = e->position().toPoint();
        if (q.y() < headH()) {
            const QList<int> w = widths();
            int x = px(8);
            for (int c = 0; c < w.size() && sortable; x += w[c++]) if (q.x() >= x && q.x() < x + w[c]) { if (sortCol == c) sortDown = !sortDown; else sortCol = c, sortDown = cols[c].right; if (onSort) onSort(); break; }
            return;
        }
        const int i = hit(q);
        if (i < 0 || lines[i].head) return;
        const bool arrow = lines[i].can && nameCol == 0 && std::abs(q.x() - arrowX(lines[i]) - px(4)) <= px(9);
        const QString id = lines[i].id;
        const bool open = lines[i].open;
        pick(i);
        if (arrow && onOpen) onOpen(id, !open);
    }
    void mouseDoubleClickEvent(QMouseEvent* e) override {
        const int i = hit(e->position().toPoint());
        if (i < 0 || lines[i].head) return;
        if (lines[i].can && std::abs(int(e->position().x()) - arrowX(lines[i]) - px(4)) <= px(9)) return mousePressEvent(e);
        if (lines[i].can && onOpen) onOpen(lines[i].id, !lines[i].open); else if (onEnter) onEnter();
    }
    void mouseMoveEvent(QMouseEvent* e) override { const int h = hit(e->position().toPoint()); if (h != hover) hover = h, viewport()->update(); }
    void leaveEvent(QEvent*) override { hover = -1; viewport()->update(); }
    void focusInEvent(QFocusEvent*) override { viewport()->update(); }
    void focusOutEvent(QFocusEvent*) override { viewport()->update(); }
    void keyPressEvent(QKeyEvent* e) override {
        const Line* l = now();
        if (e->modifiers() & ~Qt::KeypadModifier) return e->ignore();
        switch (e->key()) {
        case Qt::Key_Down: return move(1);
        case Qt::Key_Up: return move(-1);
        case Qt::Key_PageDown: return move(std::max(1, room() / rowH() - 1));
        case Qt::Key_PageUp: return move(-std::max(1, room() / rowH() - 1));
        case Qt::Key_Home: for (int i = 0; i < lines.size(); ++i) if (!lines[i].head) { pick(i); scrollBack(); break; } return;
        case Qt::Key_End: for (int i = int(lines.size()) - 1; i >= 0; --i) if (!lines[i].head) return pick(i); return;
        case Qt::Key_Right: if (onRight && onRight()) return; if (l && l->can && !l->open && onOpen) onOpen(l->id, true); else move(1); return;
        case Qt::Key_Left:
            if (l && l->can && l->open && onOpen) return onOpen(l->id, false);
            if (l && l->depth) for (int i = at(picked) - 1, d = l->depth; i >= 0; --i) if (!lines[i].head && lines[i].depth < d) return pick(i);
            return;
        case Qt::Key_Return: case Qt::Key_Enter: if (l && l->can && onOpen) onOpen(l->id, !l->open); else if (l && onEnter) onEnter(); return;
        }
        e->ignore();
    }
};

// ------------------------------------------------------------------------------------------------ the strip above
class Strip : public QWidget {
public:
    vitals::Meter& m;
    explicit Strip(vitals::Meter& x) : m(x) { setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed); }
    QSize sizeHint() const override { return {px(900), px(78)}; }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const vitals::Now& n = m.now;
        const double last = std::min<double>(px(200), width() * 0.16), w = (width() - last) / 5.0;
        using cats::bytes;
        panel(p, rect(), Qt::transparent, ink.lineDim);
        auto box = [&](int i) { const double x = i * w; p.setPen(ink.lineDim); if (i) p.drawLine(QPointF(x, 0), QPointF(x, height())); return QRectF(x, 0, i < 5 ? w : last, height()).adjusted(px(8), px(5), -px(8), -px(5)); };
        auto say = [&](QRectF r, const QString& a, const QString& b) {
            p.setFont(face(12, true)), p.setPen(ink.dim), text(p, QRectF(r.left(), r.top(), r.width(), px(15)), Qt::AlignVCenter, a);
            const double x = QFontMetricsF(p.font()).horizontalAdvance(a) + px(8);
            p.setFont(face(12)), p.setPen(ink.fg), text(p, QRectF(r.left() + x, r.top(), r.width() - x, px(15)), Qt::AlignVCenter, b);
        };
        auto share = [&](int i, const QString& a, const QString& b, double s, const vitals::Ring& h, double top, double hot) {
            const QRectF r = box(i);
            say(r, a, b);
            bar(p, QRectF(r.left(), r.top() + px(19), r.width(), px(4)), s, s >= hot ? ink.critical : ink.accent);
            trace(p, r.adjusted(0, px(30), 0, 0), h.v, h.most, top, s >= hot ? ink.critical : ink.accent, 0.14);
        };
        share(0, "CPU", QString("%1%").arg(qRound(n.cpu * 100)), n.cpu, m.cpu, 1, 0.9);
        share(1, "MEM", bytes(n.memUsed) + " / " + bytes(n.memTotal), n.memTotal > 0 ? n.memUsed / n.memTotal : 0, m.mem, 1, 0.9);
        share(2, "SWAP", n.swapTotal > 0 ? bytes(n.swapUsed) + " / " + bytes(n.swapTotal) : QString("none"), n.swapTotal > 0 ? n.swapUsed / n.swapTotal : 0, m.swap, 1, 0.8);
        share(3, "DISK /", bytes(n.diskUsed) + " / " + bytes(n.diskTotal) + "  " + bytes(n.io) + "/s", n.diskTotal > 0 ? n.diskUsed / n.diskTotal : 0, m.io, topOf(m.io.v, 1e6), 0.95);
        const QRectF net = box(4);
        say(net, "NET", "↓" + bytes(n.down) + "/s  ↑" + bytes(n.up) + "/s");
        const double top = std::max(topOf(m.down.v, 2e4), topOf(m.up.v, 2e4)), half = (net.height() - px(18)) / 2;
        trace(p, QRectF(net.left(), net.top() + px(18), net.width(), half - px(2)), m.down.v, m.down.most, top, ink.accent, 0.14);
        trace(p, QRectF(net.left(), net.top() + px(18) + half + px(2), net.width(), half - px(2)), m.up.v, m.up.most, top, ink.dim, 0.14);
        const QRectF s = box(5);
        p.setFont(face(12, true)), p.setPen(ink.dim), text(p, QRectF(s.left(), s.top(), s.width(), px(15)), Qt::AlignVCenter, "SYSTEM");
        const QList<QPair<QString, QString>> say3{{"TEMP", n.temp() > 0 ? QString("%1°C").arg(qRound(n.temp())) : QString("–")}, {"LOAD", QString("%1 %2 %3").arg(n.load[0], 0, 'f', 2).arg(n.load[1], 0, 'f', 2).arg(n.load[2], 0, 'f', 2)}, {"UPTIME", cats::span(qint64(n.uptime))}};
        for (int i = 0; i < 3; ++i) {
            const QRectF r(s.left(), s.top() + px(17) + i * px(16), s.width(), px(16));
            p.setPen(ink.dim), text(p, r, Qt::AlignVCenter, say3[i].first);
            p.setPen(i == 0 && n.temp() >= 90 ? ink.critical : ink.fg), text(p, r.adjusted(px(54), 0, 0, 0), Qt::AlignVCenter, say3[i].second);
        }
    }
};

// ------------------------------------------------------------------------------------------------ the keys, below
class Keys : public QWidget {
public:
    QList<QPair<QString, QString>> say;
    Keys() { setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed); }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        panel(p, rect(), ink.alt);
        double x = px(10);
        for (const auto& [key, what] : say) {
            const double a = QFontMetricsF(face(12, true)).horizontalAdvance(key), b = QFontMetricsF(face(12)).horizontalAdvance(what);
            if (x + a + px(5) + b > width() - px(8)) break;          // whole words or none
            p.setFont(face(12, true)), p.setPen(ink.fg), p.drawText(QRectF(x, 0, a + 1, height()), Qt::AlignVCenter, key);
            p.setFont(face(12)), p.setPen(ink.dim), p.drawText(QRectF(x + a + px(5), 0, b + 1, height()), Qt::AlignVCenter, what);
            x += a + b + px(23);
        }
    }
};

// ------------------------------------------------------------------------------------------------ the full left column
struct Broken { QString unit; bool user = false; qint64 since = 0; };
struct News { QString time, who, what; int prio = 6; };
class Side : public QWidget {
public:
    struct Part { QRectF at; std::function<void()> click; QString tip; };
    vitals::Meter& m;
    QStringList names;
    struct Say { QString s; int how = 0; };                         // how: 0 quiet, 1 amber, 2 critical
    QList<Say> live;
    int current = 0;
    QList<Broken> broken;
    bool looked = false;                                            // the failed units have been asked for once
    QList<vitals::Port> open;
    QList<News> journal;
    std::function<void(int)> onCat;
    std::function<void(const Broken&)> onBroken;
    std::function<void(const vitals::Port&)> onPort;
    std::function<void(const News&)> onNews;
    explicit Side(vitals::Meter& x) : m(x) { setMouseTracking(true); setFixedWidth(px(262)); }
    QList<Part> parts;
protected:
    int over = -1;
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        panel(p, rect(), ink.alt);
        parts.clear();
        const double W = width(), L = px(12), R = W - px(12);
        double y = px(5);
        const vitals::Now& n = m.now;
        const QPointF mouse = over >= 0 ? QPointF(mapFromGlobal(QCursor::pos())) : QPointF(-9, -9);
        for (int i = 0; i < names.size(); ++i, y += px(25)) {
            const QRectF r(px(5), y, W - px(10), px(24));
            const bool on = i == current;
            if (on) panel(p, r, ink.accent); else if (r.contains(mouse)) panel(p, r, ink.raised);
            p.setFont(face(12)), p.setPen(on ? faded(ink.onAccent, 0.7) : ink.dim), text(p, QRectF(L, y, px(20), px(24)), Qt::AlignVCenter, QString::number(i + 1));
            p.setFont(face(14, on)), p.setPen(on ? ink.onAccent : ink.fg), text(p, QRectF(L + px(24), y, px(120), px(24)), Qt::AlignVCenter, names[i]);
            const Say s = live.value(i);
            p.setFont(face(12, s.how)), p.setPen(on ? ink.onAccent : s.how == 2 ? ink.critical : s.how == 1 ? ink.amber : ink.dim);
            text(p, QRectF(L + px(144), y, R - L - px(148), px(24)), Qt::AlignVCenter | Qt::AlignRight, s.s);
            parts << Part{r, [this, i] { onCat(i); }, ""};
        }
        y += px(3);
        const double end = height();
        auto section = [&](const QString& a, const QString& b, double needs) {      // false: no room left for it
            if (y + px(24) + needs > end) return false;
            p.setPen(ink.lineDim), p.drawLine(QPointF(px(5), y), QPointF(W - px(5), y));
            p.setFont(face(11, true)), p.setPen(ink.dim), text(p, QRectF(L, y + px(4), R - L, px(16)), Qt::AlignVCenter, a);
            p.setFont(face(11)), text(p, QRectF(L, y + px(4), R - L, px(16)), Qt::AlignVCenter | Qt::AlignRight, b);
            y += px(22);
            return true;
        };
        auto gauge = [&](const QString& name, double share, const QString& s, QColor c, double from) {
            p.setFont(face(12)), p.setPen(ink.dim), text(p, QRectF(L, y, from - L, px(15)), Qt::AlignVCenter, name);
            bar(p, QRectF(from, y + px(6), R - from - px(48), px(4)), share, c);
            p.setPen(c == ink.accent ? ink.fg : c), text(p, QRectF(R - px(46), y, px(46), px(15)), Qt::AlignVCenter | Qt::AlignRight, s);
            y += px(15);
        };
        if (const int k = int(n.cores.size()); k && section("CORES", n.ghz > 0 ? QString::number(n.ghz, 'f', 2) + " GHz" : QString(), px(k <= 32 ? 60 : 48))) {
            const double w = (R - L) / k, h = px(44), g = k > 32 ? 1 : px(3);
            for (int i = 0; i < k; ++i) {
                const double x = L + i * w, c = n.cores[i];
                p.fillRect(QRectF(x, y, w - g, h), ink.lineDim);
                p.fillRect(QRectF(x, y + h * (1 - c), w - g, h * c), c >= 0.9 ? ink.critical : ink.accent);
                if (k <= 32) p.setFont(face(10)), p.setPen(ink.faint), p.drawText(QRectF(x, y + h + px(1), w - g, px(12)), Qt::AlignCenter, QString::number(i % 16, 16).toUpper());
                parts << Part{QRectF(x, y, w - g, h), nullptr, QString("core %1: %2%").arg(i).arg(qRound(c * 100))};
            }
            y += h + px(k <= 32 ? 16 : 5);
        }
        if (const int k = int(n.heat.size() + n.fans.size()); k && section("HEAT AND FANS", "", k * px(15) + px(4))) {
            for (const auto& s : n.heat) gauge(s.name, (s.now - 20) / (s.high - 20), QString("%1°C").arg(qRound(s.now)), s.now >= s.high - 5 ? ink.critical : s.now >= s.high - 15 ? ink.amber : ink.accent, L + px(48));
            for (const auto& s : n.fans) gauge(s.name, s.now / 6500, s.now > 0 ? QString::number(qRound(s.now)) : QString("off"), ink.accent, L + px(48));
            y += px(5);
        }
        if (section("WAITING FOR", "last 10 s", px(50))) {
            auto wait = [&](const char* a, double x) { gauge(a, x / 100, QString("%1%").arg(qRound(x)), x >= 40 ? ink.critical : x >= 15 ? ink.amber : ink.accent, L + px(60)); };
            wait("CPU", n.waitCpu), wait("MEMORY", n.waitMem), wait("DISK", n.waitIo);
            y += px(5);
        }
        const int b = std::min(3, int(broken.size()));
        if (section("BROKEN", looked ? QString::number(broken.size()) : QString("…"), px(16) * std::max(1, b) + px(4))) {
            if (broken.isEmpty()) p.setFont(face(12)), p.setPen(ink.faint), text(p, QRectF(L, y, R - L, px(15)), Qt::AlignVCenter, looked ? "nothing" : "looking"), y += px(16);
            for (int i = 0; i < b; ++i, y += px(16)) {
                const QRectF r(L, y, R - L, px(16));
                const qint64 ago = broken[i].since > 0 ? QDateTime::currentSecsSinceEpoch() - broken[i].since : -1;
                p.setRenderHint(QPainter::Antialiasing), p.setBrush(ink.critical), p.setPen(Qt::NoPen), p.drawEllipse(QPointF(L + px(4), r.center().y()), px(3), px(3)), p.setRenderHint(QPainter::Antialiasing, false);
                p.setFont(face(12)), p.setPen(ink.critical);
                if (r.contains(mouse)) { QFont f = p.font(); f.setUnderline(true); p.setFont(f); }
                text(p, r.adjusted(px(12), 0, -px(54), 0), Qt::AlignVCenter, broken[i].unit);
                p.setFont(face(12)), p.setPen(ink.dim), text(p, r, Qt::AlignVCenter | Qt::AlignRight, ago < 0 ? QString() : cats::span(ago));
                parts << Part{r, [this, x = broken[i]] { onBroken(x); }, broken[i].unit + (broken[i].user ? " (yours)" : "") + "\nclick: show it among the services"};
            }
            y += px(4);
        }
        const int want = std::min(int(open.size()), std::max(1, std::min(7, int((end - y - px(150)) / px(15)))));
        if (!open.isEmpty() && section("OPEN PORTS", QString::number(open.size()), want * px(15) + px(4))) {
            QList<vitals::Port> list = open;                        // the ones anybody can reach first
            std::stable_sort(list.begin(), list.end(), [](const auto& a, const auto& c) { return a.everyone > c.everyone; });
            for (int i = 0; i < want; ++i, y += px(15)) {
                const QRectF r(L, y, R - L, px(15));
                if (r.contains(mouse)) p.fillRect(r, ink.raised);
                p.setFont(face(12)), p.setPen(ink.fg), text(p, r, Qt::AlignVCenter, QString::number(list[i].port));
                p.setPen(ink.dim), text(p, r.adjusted(px(48), 0, -px(40), 0), Qt::AlignVCenter, list[i].who.isEmpty() ? list[i].proto : list[i].who);
                p.setPen(list[i].everyone ? ink.amber : ink.faint), text(p, r, Qt::AlignVCenter | Qt::AlignRight, list[i].everyone ? "all" : "local");
                parts << Part{r, [this, x = list[i]] { onPort(x); }, list[i].everyone ? "others on the network may reach it, unless the firewall says no" : "only this computer reaches it"};
            }
            y += px(4);
        }
        if (section("JOURNAL, LIVE", "", px(30))) {
            const int rows = int((end - y - px(4)) / px(15)), from = std::max(0, int(journal.size()) - rows);
            for (int i = int(journal.size()) - 1; i >= from; --i, y += px(15)) {      // the newest on top
                const News& x = journal[i];
                const QRectF r(L, y, R - L, px(15));
                if (r.contains(mouse)) p.fillRect(r, ink.raised);
                p.setFont(face(12)), p.setPen(ink.faint), text(p, r, Qt::AlignVCenter, x.time.left(5));
                p.setPen(x.prio <= 3 ? ink.critical : x.prio == 4 ? ink.amber : ink.dim), text(p, r.adjusted(px(40), 0, 0, 0), Qt::AlignVCenter, x.who + ": " + x.what);
                parts << Part{r, [this, x] { onNews(x); }, x.time + "  " + x.who + "\n" + x.what};
            }
        }
    }
    int partAt(QPointF q) const { for (int i = int(parts.size()) - 1; i >= 0; --i) if (parts[i].at.contains(q)) return i; return -1; }
    void mouseMoveEvent(QMouseEvent* e) override {
        const int i = partAt(e->position());
        setCursor(i >= 0 && parts[i].click ? Qt::PointingHandCursor : Qt::ArrowCursor);
        over = i;
        update();
    }
    void leaveEvent(QEvent*) override { over = -1; update(); }
    void mousePressEvent(QMouseEvent* e) override { if (e->button() == Qt::LeftButton) if (const int i = partAt(e->position()); i >= 0 && parts[i].click) { const auto f = parts[i].click; f(); } }
    bool event(QEvent* e) override {
        if (e->type() == QEvent::ToolTip) {
            auto* h = static_cast<QHelpEvent*>(e);
            const int i = partAt(h->pos());
            if (i >= 0 && !parts[i].tip.isEmpty()) QToolTip::showText(h->globalPos(), "<p style='white-space:pre-wrap'>" + parts[i].tip.toHtmlEscaped() + "</p>", this); else QToolTip::hideText();
            return true;
        }
        return QWidget::event(e);
    }
};

}  // namespace ui
