// SPDX-License-Identifier: MPL-2.0
// weles_marks.hpp — the editor's scroll bar with the whole file on it: what changed on the left, what a search found on
// the right, warnings and errors across, and a thin line for the cursor. A click on a mark goes there.
#pragma once
#include <QtWidgets>
#include <functional>

namespace weles {

struct Mark {
    enum Lane { Left, Right, Across };
    int row = 0, rows = 1;    // where it is drawn, in lines as they are shown
    int from = 0, to = 0;     // the lines of the text it stands for
    Lane lane = Left;
    QColor colour;
    QString what;
};

class MarkBar : public QScrollBar {
    QList<Mark> marks;
    int cursorRow = 0, grab = -1, pressed = -1;
    bool on = false, moved = false;
    QColor base = Qt::white, text = Qt::black;   // not the palette's: the style sheet makes that one transparent

    int whole() const { return qMax(1, maximum() + pageStep()); }   // every line there is, and what is left below
    QRect handle() const {
        const int h = qMin(height(), qMax(24, int(qint64(height()) * pageStep() / whole())));
        return {0, maximum() > 0 ? int(qint64(height() - h) * value() / maximum()) : 0, width(), h};
    }
    double topOf(int row) const { return double(row) * height() / whole(); }
    QRectF placeOf(const Mark &m) const {
        const double y = topOf(m.row), h = qMax(3.0, topOf(m.rows));
        const double x = m.lane == Mark::Right ? 8 : 1, w = m.lane == Mark::Across ? width() - 2 : 5;
        return {x, qRound(qMin(y, height() - h)) + 0.0, w, qRound(h) + 0.0};
    }
    void drag(int y) {
        const int room = height() - handle().height();
        if (room > 0) setValue(int(qRound64(double(y - grab) * maximum() / room)));
    }

protected:
    void paintEvent(QPaintEvent *e) override {
        if (!on) return QScrollBar::paintEvent(e);
        QPainter p(this);
        const auto mix = [&](double t) {
            return QColor::fromRgbF(float(base.redF() + (text.redF() - base.redF()) * t), float(base.greenF() + (text.greenF() - base.greenF()) * t),
                                    float(base.blueF() + (text.blueF() - base.blueF()) * t));
        };
        p.fillRect(rect(), base);
        p.fillRect(0, 0, 1, height(), mix(0.08));
        p.fillRect(handle(), mix(isSliderDown() || grab >= 0 ? 0.24 : underMouse() ? 0.19 : 0.13));
        for (const auto lane : {Mark::Left, Mark::Right, Mark::Across})
            for (const auto &m : marks)
                if (m.lane == lane) p.fillRect(placeOf(m), m.colour);
        p.fillRect(QRectF(0, qRound(topOf(cursorRow)), width(), 1), mix(0.9));
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (!on) return QScrollBar::mousePressEvent(e);
        if (e->button() != Qt::LeftButton) return;
        const int y = qRound(e->position().y());
        const auto at = handle();
        moved = false;
        pressed = y;
        if (at.contains(1, y)) grab = y - at.top();
        else if (const int line = lineAt(y); line >= 0) {
            pressed = -1;
            if (jump) jump(line);
        } else {
            grab = at.height() / 2;
            moved = true;
            drag(y);
        }
        update();
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (!on) return QScrollBar::mouseMoveEvent(e);
        const int y = qRound(e->position().y());
        if (grab >= 0 && (moved || qAbs(y - pressed) > 2)) {
            moved = true;
            drag(y);
        }
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (!on) return QScrollBar::mouseReleaseEvent(e);
        const int line = grab >= 0 && !moved ? lineAt(pressed) : -1;   // a mark under the handle
        grab = pressed = -1;
        update();
        if (line >= 0 && jump) jump(line);
    }
    bool event(QEvent *e) override {
        if (on && e->type() == QEvent::ToolTip) {
            auto he = static_cast<QHelpEvent *>(e);
            int line = -1;
            const auto m = markAt(he->pos().y(), &line);
            if (m) QToolTip::showText(he->globalPos(), QString("Line %1 · %2").arg(line + 1).arg(m->what), this);
            else QToolTip::hideText();
            return true;
        }
        if (e->type() == QEvent::Enter || e->type() == QEvent::Leave) update();
        if (e->type() == QEvent::Show && shown) shown();
        return QScrollBar::event(e);
    }

public:
    std::function<void(int line)> jump;
    std::function<void()> shown;
    void setColours(const QColor &paper, const QColor &ink) {
        base = paper;
        text = ink;
        update();
    }
    explicit MarkBar(QWidget *parent = nullptr) : QScrollBar(Qt::Vertical, parent) {}
    QSize sizeHint() const override { return on ? QSize(14, 40) : QScrollBar::sizeHint(); }
    bool isOn() const { return on; }
    void setOn(bool yes) {
        if (yes == on) return;
        on = yes;
        updateGeometry();
        update();
    }
    void setMarks(const QList<Mark> &list) {
        marks = list;
        update();
    }
    const QList<Mark> &all() const { return marks; }
    void setCursorRow(int row) {
        if (row == cursorRow) return;
        cursorRow = row;
        if (on) update();
    }
    // the nearest mark within a few pixels; errors win over what lies beneath them
    const Mark *markAt(int y, int *line = nullptr) const {
        const Mark *best = nullptr;
        double far = 4.5;
        for (const auto &m : marks) {
            const auto r = placeOf(m);
            const double d = y < r.top() ? r.top() - y : y >= r.bottom() ? y - r.bottom() + 1 : 0;
            if (d < far || (best && d == far && m.lane == Mark::Across)) best = &m, far = d;
        }
        if (best && line) {
            const auto r = placeOf(*best);
            // in a long one the place that was clicked, in a short one its beginning
            *line = r.height() <= 6 ? best->from : qBound(best->from, best->from + int((y - r.top()) / r.height() * (best->to - best->from + 1)), best->to);
        }
        return best;
    }
    int lineAt(int y) const {
        int line = -1;
        markAt(y, &line);
        return line;
    }
    int heightOf(int row) const { return int(topOf(row)); }
};

} // namespace weles
