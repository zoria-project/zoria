// queue.hpp — what comes next, at the side of "now playing": a small cover, the song and who it is by, how long it is.
// A double click plays from there, dragging puts a song elsewhere, Delete takes it out.
#pragma once

#include "cables.hpp"

#include <QDropEvent>
#include <QListWidget>
#include <QStyledItemDelegate>

namespace music {

struct QueueLook { QColor text, dim, sel, over, blank; Covers* covers = nullptr; };
enum { ROLE_AT = Qt::UserRole, ROLE_BY, ROLE_TIME, ROLE_KEY, ROLE_PATH };

class QueueRow : public QStyledItemDelegate {
public:
    const QueueLook& look;
    QueueRow(const QueueLook& l, QObject* parent) : QStyledItemDelegate(parent), look(l) {}
    QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override { return {100, 48}; }
    void paint(QPainter* p, const QStyleOptionViewItem& o, const QModelIndex& i) const override {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->setRenderHint(QPainter::SmoothPixmapTransform);
        const QRectF r = QRectF(o.rect).adjusted(2, 1, -2, -1);
        const bool sel = o.state & QStyle::State_Selected, over = o.state & QStyle::State_MouseOver;
        if (sel || over) { p->setPen(Qt::NoPen); p->setBrush(sel ? look.sel : look.over); p->drawRoundedRect(r, 5, 5); }
        const QRectF c(r.left() + 6, r.center().y() - 18, 36, 36);
        const QString path = i.data(ROLE_PATH).toString();
        const QImage* img = look.covers && !path.isEmpty() ? look.covers->of(i.data(ROLE_KEY).toString(), path) : nullptr;
        if (img) p->drawImage(c, *img);
        else { p->fillRect(c, look.blank); p->setPen(look.dim); p->drawText(c, Qt::AlignCenter, i.data(Qt::DisplayRole).toString().left(1).toUpper()); }
        QFont small = o.font;
        small.setPixelSize(std::max(10, QFontInfo(o.font).pixelSize() - 1));
        const QFontMetrics fm(o.font), sm(small);
        const QString time = i.data(ROLE_TIME).toString();
        const double w = time.isEmpty() ? 0 : sm.horizontalAdvance(time) + 10, x = c.right() + 10, wide = r.right() - 8 - w - x;
        p->setFont(o.font);
        p->setPen(look.text);
        p->drawText(QRectF(x, r.top(), wide, r.height() / 2 + 2), Qt::AlignLeft | Qt::AlignBottom, fm.elidedText(i.data(Qt::DisplayRole).toString(), Qt::ElideRight, int(wide)));
        p->setFont(small);
        p->setPen(look.dim);
        p->drawText(QRectF(x, r.center().y() + 2, wide, r.height() / 2 - 2), Qt::AlignLeft | Qt::AlignTop, sm.elidedText(i.data(ROLE_BY).toString(), Qt::ElideRight, int(wide)));
        if (w > 0) p->drawText(QRectF(r.right() - 8 - w, r.top(), w, r.height()), Qt::AlignRight | Qt::AlignVCenter, time);
        p->restore();
    }
};

class QueueList : public QListWidget {
public:
    std::function<void(int, int)> moved;         // a row dragged by that many places (or by Alt+Up, Alt+Down)
    std::function<void(int)> taken, started;     // Delete, and Enter, on a row
    QueueList() {
        setSelectionMode(QAbstractItemView::SingleSelection);
        setEditTriggers(QAbstractItemView::NoEditTriggers);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        setUniformItemSizes(true);
        setMouseTracking(true);
        setContextMenuPolicy(Qt::CustomContextMenu);
        setDragDropMode(QAbstractItemView::InternalMove);
    }
    void keyPressEvent(QKeyEvent* ev) override {
        const int k = ev->key(), row = currentRow();
        if (row >= 0 && (ev->modifiers() & Qt::AltModifier) && (k == Qt::Key_Up || k == Qt::Key_Down)) { if (moved) moved(row, k == Qt::Key_Up ? -1 : 1); return; }
        if (row >= 0 && k == Qt::Key_Delete) { if (taken) taken(row); return; }
        if (row >= 0 && (k == Qt::Key_Return || k == Qt::Key_Enter)) { if (started) started(row); return; }
        QListWidget::keyPressEvent(ev);
    }
    // the row is moved in the queue itself and the list filled again from it: Qt is told it was a copy, and so takes no
    // row out by itself
    void dropEvent(QDropEvent* ev) override {
        if (ev->source() != this || currentRow() < 0) { ev->ignore(); return; }
        const int from = currentRow();
        const QModelIndex on = indexAt(ev->position().toPoint());
        int to = on.isValid() ? on.row() : count();
        if (on.isValid() && ev->position().y() > visualRect(on).center().y()) to++;
        if (to > from) to--;
        ev->setDropAction(Qt::CopyAction);
        ev->accept();
        setState(NoState);
        viewport()->update();
        if (to != from) QTimer::singleShot(0, this, [this, from, to] { if (moved) moved(from, to - from); });
    }
};

}  // namespace music
