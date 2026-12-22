// rows.hpp — the one list TRAWL is made of: the field under Ctrl+L, the history, the downloads, the settings and the
// page's own panel are all rows of this. A row has a text, a fainter one after it, one at the right end, small actions to
// press there, and may be a heading, a switch, or carry a line of progress.
#pragma once
#include "store.hpp"

#include <QApplication>
#include <QIcon>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QStyledItemDelegate>

#include <functional>
#include <vector>

struct Act { QString label; std::function<void()> run; bool warn = false; };
struct Row {
    QString text, dim, right;
    std::function<void()> run;                                 // the row itself was chosen
    std::vector<Act> acts;
    QIcon icon;
    bool head = false, warn = false;
    int sw = -1;                                               // a switch: 0 off, 1 on
    double progress = -1;                                      // 0..1
    QString glyph;                                             // instead of an icon
    static Row heading(const QString& t, std::vector<Act> acts = {}) { Row r; r.text = t; r.head = true; r.acts = std::move(acts); return r; }
};

class Rows : public QListWidget {
public:
    std::vector<Row> rows;

    explicit Rows(QWidget* parent = nullptr) : QListWidget(parent) {
        setObjectName("rows");
        setFocusPolicy(Qt::NoFocus);
        setMouseTracking(true);
        setSelectionMode(NoSelection);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollMode(ScrollPerPixel);
        setUniformItemSizes(false);
        setItemDelegate(new Painter(this));
    }
    void set(std::vector<Row> r) {
        int at = verticalScrollBar()->value();
        rows = std::move(r);
        pick = -1;
        while (count() > int(rows.size())) delete takeItem(count() - 1);
        while (count() < int(rows.size())) addItem(new QListWidgetItem);
        scheduleDelayedItemsLayout();
        doItemsLayout();
        verticalScrollBar()->setValue(at);
        viewport()->update();
    }
    // the row the keyboard is on
    int pick = -1;
    void move(int by) {
        int n = int(rows.size());
        if (!n) return;
        int i = pick;
        for (int tries = 0; tries < n; tries++) {
            i = i < 0 ? (by > 0 ? 0 : n - 1) : (i + by + n) % n;
            if (!rows[size_t(i)].head && rows[size_t(i)].run) break;
        }
        if (rows[size_t(i)].head) return;
        pick = i;
        if (i <= 1) scrollToTop(); else scrollToItem(item(i));
        viewport()->update();
    }
    bool choose() { return pick >= 0 && pick < int(rows.size()) && start(rows[size_t(pick)].run); }
    int heightOf(size_t i) const {
        int h = QFontMetrics(qApp->font()).height();
        h = std::max(h, T.fontSmall + 4);
        return rows[i].head ? h + 14 : h + 13;
    }
    int allHeight() const { int h = 0; for (size_t i = 0; i < rows.size(); i++) h += heightOf(i); return h; }
    QRect actAt(int i, size_t a) const { return actRects(i, visualItemRect(item(i))).at(a); }

protected:
    void mouseMoveEvent(QMouseEvent* e) override {
        int was = over;
        QModelIndex at = indexAt(e->position().toPoint());
        over = at.isValid() ? at.row() : -1;
        spot = e->position().toPoint();
        bool hand = over >= 0 && (rows[size_t(over)].run || onAct(over, spot) >= 0);
        viewport()->setCursor(hand ? Qt::PointingHandCursor : Qt::ArrowCursor);
        if (over != was || (over >= 0 && !rows[size_t(over)].acts.empty())) viewport()->update();
    }
    void leaveEvent(QEvent* e) override { over = -1; viewport()->update(); QListWidget::leaveEvent(e); }
    void mousePressEvent(QMouseEvent* e) override { down = indexAt(e->position().toPoint()).row(); e->accept(); }
    void mouseReleaseEvent(QMouseEvent* e) override {
        int i = indexAt(e->position().toPoint()).row();
        if (e->button() != Qt::LeftButton || i < 0 || i != down || i >= int(rows.size())) return;
        int a = onAct(i, e->position().toPoint());
        if (a >= 0) start(rows[size_t(i)].acts[size_t(a)].run); else start(rows[size_t(i)].run);
    }
    void resizeEvent(QResizeEvent* e) override { QListWidget::resizeEvent(e); scheduleDelayedItemsLayout(); }

private:
    int over = -1, down = -1;
    QPoint spot;

    // the action may replace the rows, and itself with them: it runs from a copy
    static bool start(std::function<void()> f) { if (!f) return false; f(); return true; }
    QFontMetrics metrics() const { return QFontMetrics(font()); }
    std::vector<QRect> actRects(int i, QRect r) const {
        std::vector<QRect> out(rows[size_t(i)].acts.size());
        int x = r.right() - 8;
        for (size_t a = out.size(); a-- > 0;) {
            int w = metrics().horizontalAdvance(rows[size_t(i)].acts[a].label) + 14;
            out[a] = QRect(x - w, r.top(), w, r.height());
            x -= w;
        }
        return out;
    }
    int onAct(int i, QPoint p) const {
        auto rects = actRects(i, visualItemRect(item(i)));
        for (size_t a = 0; a < rects.size(); a++) if (rects[a].contains(p)) return int(a);
        return -1;
    }

    class Painter : public QStyledItemDelegate {
    public:
        explicit Painter(Rows* r) : QStyledItemDelegate(r), list(r) {}
        QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex& at) const override {
            return {100, at.row() < int(list->rows.size()) ? list->heightOf(size_t(at.row())) : 0};
        }
        void paint(QPainter* p, const QStyleOptionViewItem& o, const QModelIndex& at) const override {
            if (at.row() >= int(list->rows.size())) return;
            const Row& r = list->rows[size_t(at.row())];
            QRect box = o.rect;
            QFont f = list->font();
            p->save();
            p->setFont(f);
            QFontMetrics fm(f);
            bool lit = !r.head && list->pick == at.row(), warm = !r.head && !lit && list->over == at.row() && r.run;
            if (lit) p->fillRect(box, QColor(T.accent)); else if (warm) p->fillRect(box, QColor(T.bgRaised));
            QColor fg = lit ? T.onAccent : r.head ? T.fgFaint : r.warn ? T.critical : T.fg, dim = lit ? T.onAccent : r.head ? T.fgFaint : T.fgDim;
            int left = box.left() + 14, right = box.right() - 14;
            if (!r.acts.empty()) {
                auto rects = list->actRects(at.row(), box);
                for (size_t a = 0; a < rects.size(); a++) {
                    bool on = list->over == at.row() && rects[a].contains(list->spot);
                    p->setPen(on ? (r.acts[a].warn ? QColor(T.critical) : lit ? QColor(T.onAccent) : QColor(T.fg)) : dim);
                    p->drawText(rects[a], Qt::AlignCenter, r.acts[a].label);
                }
                right = rects[0].left() - 4;
            }
            if (r.sw >= 0) {
                QRect s(right - 30, box.center().y() - 7, 30, 15);
                p->setPen(r.sw ? QColor(T.accent) : QColor(T.fgDim));
                p->setBrush(r.sw ? QColor(T.accent) : Qt::transparent);
                p->drawRect(s.adjusted(0, 0, -1, -1));
                p->fillRect(QRect(r.sw ? s.right() - 13 : s.left() + 3, s.top() + 3, 11, 9), r.sw ? QColor(T.onAccent) : QColor(T.fgDim));
                right = s.left() - 10;
            }
            if (!r.right.isEmpty()) {
                int w = fm.horizontalAdvance(r.right);
                p->setPen(r.warn ? QColor(lit ? T.onAccent : T.critical) : dim);
                p->drawText(QRect(right - w, box.top(), w, box.height()), Qt::AlignVCenter | Qt::AlignRight, r.right);
                right -= w + 12;
            }
            if (!r.icon.isNull()) r.icon.paint(p, QRect(left, box.center().y() - 7, 16, 16)), left += 26;
            else if (!r.glyph.isEmpty()) p->setPen(fg), p->drawText(QRect(left - 2, box.top(), 20, box.height()), Qt::AlignCenter, r.glyph), left += 26;
            int room = std::max(0, right - left);
            QString text = fm.elidedText(r.head ? r.text.toUpper() : r.text, Qt::ElideRight, room);
            p->setPen(fg);
            p->drawText(QRect(left, box.top(), room, box.height()), Qt::AlignVCenter | Qt::AlignLeft, text);
            left += fm.horizontalAdvance(text) + 10;
            if (!r.dim.isEmpty() && right - left > 40) {
                p->setPen(dim);
                p->drawText(QRect(left, box.top(), right - left, box.height()), Qt::AlignVCenter | Qt::AlignLeft, fm.elidedText(r.dim, Qt::ElideRight, right - left));
            }
            if (r.progress >= 0) {
                QRect line(box.left() + 14, box.bottom() - 1, box.width() - 28, 2);
                p->fillRect(line, QColor(T.lineDim));
                line.setWidth(int(line.width() * std::min(1.0, r.progress)));
                p->fillRect(line, QColor(T.accent));
            }
            p->restore();
        }
    private:
        Rows* list;
    };
};
