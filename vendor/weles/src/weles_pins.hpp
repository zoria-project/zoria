// SPDX-License-Identifier: MPL-2.0
// weles_pins.hpp — the lines a block began with, kept at the top of the editor while the rest of it is read. The editor
// says which lines (Buffer::layoutPins) and draws them; this is the strip they are on.
#pragma once
#include <QtWidgets>
#include <functional>

namespace weles {

// not worth a line at the top: comments, and what only the preprocessor reads
inline bool pinnable(const QString &line) {
    static const QRegularExpression no(R"(^\s*(#\s*(if|ifdef|ifndef|else|elif|endif|pragma|region)\b|/\*|//|\*|<!--|"""|'''|#\s))");
    return !no.match(line).hasMatch();
}
// something that holds functions rather than being one
inline bool holder(const QString &line) {
    static const QRegularExpression yes(R"re(^\s*(?:[\w:<>\[\]]+\s+)*?(?:(?:struct|union|enum)\b(?!.*\()|(?:namespace|class|interface|trait|impl|module|mod|extern|object|record)\b))re");
    return yes.match(line).hasMatch();
}

class Pins : public QWidget {
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        if (draw) draw(p);
    }
    void mouseMoveEvent(QMouseEvent *e) override { point(rowAt(e->position().y())); }
    void leaveEvent(QEvent *) override { point(-1); }
    void mouseReleaseEvent(QMouseEvent *e) override {
        const int row = rowAt(e->position().y());
        if (e->button() == Qt::LeftButton && rect().contains(e->position().toPoint()) && row >= 0 && picked) picked(lines[row]);
    }
    void mousePressEvent(QMouseEvent *e) override { e->accept(); }   // not for the text beneath
    void wheelEvent(QWheelEvent *e) override {
        if (scrolled) scrolled(e);
    }
    bool event(QEvent *e) override {
        if (e->type() == QEvent::ToolTip) {
            auto he = static_cast<QHelpEvent *>(e);
            if (const int row = rowAt(he->pos().y()); row >= 0) QToolTip::showText(he->globalPos(), QString("Go to line %1").arg(lines[row] + 1), this);
            return true;
        }
        return QWidget::event(e);
    }

public:
    QList<int> lines;
    int row = 1, hovered = -1;   // a row's height; the row under the pointer
    std::function<void(QPainter &)> draw;
    std::function<void(int line)> picked;
    std::function<void(QWheelEvent *)> scrolled;
    explicit Pins(QWidget *parent) : QWidget(parent) {
        setObjectName("pins");
        setMouseTracking(true);
        setCursor(Qt::PointingHandCursor);
        hide();
    }
    int rowAt(double y) const {
        const int r = int(y) / qMax(1, row);
        return y >= 0 && r < lines.size() ? r : -1;
    }
    void point(int r) {
        if (r == hovered) return;
        hovered = r;
        update();
    }
};

} // namespace weles
