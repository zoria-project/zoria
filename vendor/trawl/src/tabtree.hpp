// tabtree.hpp — the tabs at the side, as a tree: a page opened from another lies under it, tabs can be put in named
// groups, and everything can be dragged. The tree owns the order; the tabs themselves are the window's.
#pragma once
#include "store.hpp"

#include <QApplication>
#include <QDropEvent>
#include <QHeaderView>
#include <QIcon>
#include <QMouseEvent>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QToolTip>
#include <QTreeWidget>

#include <functional>

class View;

struct Tab {
    QTreeWidgetItem* item = nullptr;                           // none when pinned: those are the row of icons above
    View* view = nullptr;                                      // none while the tab has not been looked at since the start
    QUrl url;
    QString title;
    QIcon icon;
    QByteArray past;                                           // the back and forward list, to come back with
    qint64 used = 0, order = 0;
    bool pinned = false, closing = false, loading = false, asleep = true, sounding = false, muted = false, reading = false;
    QString label() const { return !title.isEmpty() ? title : url.toString() == HOME_URL || url.isEmpty() ? QString("new tab") : shownUrl(url); }
};

class TabTree : public QTreeWidget {
public:
    enum { TabItem = QTreeWidgetItem::UserType + 1, GroupItem };
    std::function<void(Tab*)> onPick, onClose, onMute;
    std::function<void(QTreeWidgetItem*, QPoint)> onMenu;
    std::function<void()> onChanged;
    Tab *current = nullptr, *shown = nullptr;                  // the one in front, and the one beside it

    explicit TabTree(QWidget* parent = nullptr) : QTreeWidget(parent) {
        setObjectName("tabtree");
        setHeaderHidden(true);
        setRootIsDecorated(false);
        setIndentation(0);                                     // the painter steps in by itself, so a row is lit edge to edge
        setFocusPolicy(Qt::NoFocus);
        setMouseTracking(true);
        setDragDropMode(InternalMove);
        setSelectionMode(SingleSelection);
        setEditTriggers(NoEditTriggers);
        setExpandsOnDoubleClick(false);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollMode(ScrollPerPixel);
        header()->setStretchLastSection(true);
        setItemDelegate(new Painter(this));
        connect(this, &QTreeWidget::itemChanged, this, [this] { if (onChanged) onChanged(); });
    }

    static Tab* tabOf(const QTreeWidgetItem* i) { return i && i->type() == TabItem ? static_cast<Tab*>(i->data(0, Qt::UserRole).value<void*>()) : nullptr; }
    static bool isGroup(const QTreeWidgetItem* i) { return i && i->type() == GroupItem; }

    QTreeWidgetItem* addTabItem(Tab* t, QTreeWidgetItem* parent, int at = -1) {
        auto* i = new QTreeWidgetItem(TabItem);
        i->setData(0, Qt::UserRole, QVariant::fromValue(static_cast<void*>(t)));
        i->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled);
        t->item = i;
        place(i, parent, at);
        return i;
    }
    QTreeWidgetItem* addGroup(const QString& name, int at = -1) {
        auto* i = new QTreeWidgetItem(GroupItem);
        i->setText(0, name);
        i->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled | Qt::ItemIsEditable);
        place(i, nullptr, at);
        i->setExpanded(true);
        return i;
    }
    void place(QTreeWidgetItem* i, QTreeWidgetItem* parent, int at = -1) {
        if (parent) { parent->insertChild(at < 0 ? parent->childCount() : at, i); if (parent->type() == TabItem) parent->setExpanded(true); }
        else insertTopLevelItem(at < 0 ? topLevelItemCount() : at, i);
        openTabs(i);
    }
    QTreeWidgetItem* take(QTreeWidgetItem* i) {
        if (i->parent()) i->parent()->removeChild(i); else takeTopLevelItem(indexOfTopLevelItem(i));
        return i;
    }
    // what lay under it moves up to its place
    void lift(QTreeWidgetItem* i) {
        QTreeWidgetItem* up = i->parent();
        int at = up ? up->indexOfChild(i) : indexOfTopLevelItem(i);
        QList<QTreeWidgetItem*> below = i->takeChildren();
        for (int k = 0; k < below.size(); k++) place(below[k], up, at + 1 + k);
    }
    void drop(Tab* t) {
        if (!t->item) return;
        lift(t->item);
        delete take(t->item);
        t->item = nullptr;
    }
    QList<Tab*> tabs() const {                                 // from the top down
        QList<Tab*> out;
        std::function<void(QTreeWidgetItem*)> walk = [&](QTreeWidgetItem* i) {
            if (Tab* t = tabOf(i)) out << t;
            for (int k = 0; k < i->childCount(); k++) walk(i->child(k));
        };
        walk(invisibleRootItem());
        return out;
    }
    QList<QTreeWidgetItem*> groups() const {
        QList<QTreeWidgetItem*> out;
        for (int i = 0; i < topLevelItemCount(); i++) if (isGroup(topLevelItem(i))) out << topLevelItem(i);
        return out;
    }
    static int tabsUnder(const QTreeWidgetItem* i) { int n = 0; for (int k = 0; k < i->childCount(); k++) n += 1 + tabsUnder(i->child(k)); return n; }
    void refresh(Tab* t = nullptr) { if (t && t->item) viewport()->update(visualItemRect(t->item)); else viewport()->update(); }

protected:
    void mousePressEvent(QMouseEvent* e) override {
        pressed = itemAt(e->position().toPoint());
        if (e->button() != Qt::LeftButton) { e->accept(); return; }
        moved = false;
        QTreeWidget::mousePressEvent(e);
    }
    void mouseReleaseEvent(QMouseEvent* e) override {
        QPoint p = e->position().toPoint();
        QTreeWidgetItem* i = itemAt(p);
        QTreeWidget::mouseReleaseEvent(e);
        if (!i || i != pressed) return;
        Tab* t = tabOf(i);
        if (e->button() == Qt::MiddleButton) { if (t && onClose) onClose(t); return; }
        if (e->button() != Qt::LeftButton || moved) return;
        if (!t) { i->setExpanded(!i->isExpanded()); if (onChanged) onChanged(); return; }
        QRect r = visualItemRect(i);
        if (closeRect(r).contains(p)) { if (onClose) onClose(t); }
        else if ((t->sounding || t->muted) && soundRect(r).contains(p)) { if (onMute) onMute(t); }
        else if (onPick) onPick(t);
    }
    void mouseDoubleClickEvent(QMouseEvent* e) override { mousePressEvent(e); }
    void mouseMoveEvent(QMouseEvent* e) override {
        spot = e->position().toPoint();
        QTreeWidget::mouseMoveEvent(e);
        viewport()->update();
    }
    void leaveEvent(QEvent* e) override { spot = {-1, -1}; viewport()->update(); QTreeWidget::leaveEvent(e); }
    void contextMenuEvent(QContextMenuEvent* e) override { if (onMenu) onMenu(itemAt(e->pos()), e->globalPos()); }
    bool viewportEvent(QEvent* e) override {
        if (e->type() == QEvent::ToolTip) {
            auto* h = static_cast<QHelpEvent*>(e);
            Tab* t = tabOf(itemAt(h->pos()));
            if (t) QToolTip::showText(h->globalPos(), plainTip(t->label() + (t->url.toString() == HOME_URL ? QString() : "\n" + shownUrl(t->url).left(120))), this); else QToolTip::hideText();
            return true;
        }
        return QTreeWidget::viewportEvent(e);
    }
    void startDrag(Qt::DropActions a) override { moved = true; QTreeWidget::startDrag(a); }
    void dragMoveEvent(QDragMoveEvent* e) override {
        QTreeWidget::dragMoveEvent(e);
        if (!fits(e->position().toPoint())) e->ignore();
    }
    void dropEvent(QDropEvent* e) override {
        if (!fits(e->position().toPoint())) { e->ignore(); return; }
        QSet<QTreeWidgetItem*> shut;
        for (auto* g : groups()) if (!g->isExpanded()) shut << g;
        QTreeWidget::dropEvent(e);
        for (int i = 0; i < topLevelItemCount(); i++) openTabs(topLevelItem(i));
        for (auto* g : groups()) g->setExpanded(!shut.contains(g));
        if (onChanged) onChanged();
    }
    void drawBranches(QPainter*, const QRect&, const QModelIndex&) const override {}

private:
    QTreeWidgetItem* pressed = nullptr;
    bool moved = false;
    QPoint spot{-1, -1};

    // a group stays at the top level: not into a tab, not into another group
    bool fits(QPoint p) const {
        auto picked = selectedItems();
        if (picked.isEmpty() || !isGroup(picked.first())) return true;
        QTreeWidgetItem* on = itemAt(p);
        return !on || (!on->parent() && dropIndicatorPosition() != OnItem);
    }
    static void openTabs(QTreeWidgetItem* i) {                  // under a tab nothing is ever folded away
        if (i->type() == TabItem) i->setExpanded(true);
        for (int k = 0; k < i->childCount(); k++) openTabs(i->child(k));
    }
    static QRect closeRect(QRect r) { return {r.right() - 28, r.top(), 28, r.height()}; }
    static QRect soundRect(QRect r) { return {r.right() - 50, r.top(), 22, r.height()}; }

    class Painter : public QStyledItemDelegate {
    public:
        explicit Painter(TabTree* t) : QStyledItemDelegate(t), tree(t) {}
        QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override { return {80, std::max(QFontMetrics(tree->font()).height(), T.fontSmall + 4) + 12}; }
        void updateEditorGeometry(QWidget* w, const QStyleOptionViewItem& o, const QModelIndex&) const override { w->setGeometry(o.rect.adjusted(20, 1, -6, -1)); }
        void paint(QPainter* p, const QStyleOptionViewItem& o, const QModelIndex& at) const override {
            QTreeWidgetItem* i = tree->itemFromIndex(at);
            QRect r = o.rect;
            r.setLeft(0);
            r.setRight(tree->viewport()->width() - 1);
            p->save();
            p->setFont(tree->font());
            QFontMetrics fm(tree->font());
            bool warm = r.contains(tree->spot);
            Tab* t = tabOf(i);
            if (!t) {
                p->setPen(QColor(warm ? T.fgDim : T.fgFaint));
                QString n = QString::number(tabsUnder(i));
                p->drawText(r.adjusted(12, 0, -12, 0), Qt::AlignVCenter | Qt::AlignLeft, i->isExpanded() ? "▾" : "▸");
                p->drawText(r.adjusted(28, 0, -44, 0), Qt::AlignVCenter | Qt::AlignLeft, fm.elidedText(i->text(0).toUpper(), Qt::ElideRight, r.width() - 72));
                p->drawText(r.adjusted(0, 0, -12, 0), Qt::AlignVCenter | Qt::AlignRight, n);
                p->restore();
                return;
            }
            bool on = t == tree->current;
            if (on) p->fillRect(r, QColor(T.accent)); else if (warm) p->fillRect(r, QColor(T.bgRaised));
            if (t == tree->shown) { p->setPen(QColor(T.line)); p->drawRect(r.adjusted(0, 0, -1, -1)); }
            QColor fg = on ? T.onAccent : t == tree->shown ? T.fg : t->asleep ? T.fgFaint : T.fgDim;
            int depth = 0;
            for (auto* up = i->parent(); up && !isGroup(up); up = up->parent()) depth++;
            int x = 12 + std::min(depth, 6) * 14, right = r.right() - 10;
            if (on || warm) {
                bool hot = closeRect(r).contains(tree->spot);
                p->setPen(on ? QColor(T.onAccent) : QColor(hot ? T.critical : T.fgDim));
                p->drawText(closeRect(r), Qt::AlignCenter, "×");
                right = closeRect(r).left();
            }
            if (t->sounding || t->muted) {
                QRect s = soundRect(r);
                p->setPen(fg);
                p->drawText(s, Qt::AlignCenter, "♪");
                if (t->muted) p->drawLine(s.center() + QPoint(-5, 5), s.center() + QPoint(5, -5));
                right = s.left();
            } else if (t->asleep && !on && !warm) {
                p->setPen(fg);
                p->drawText(closeRect(r), Qt::AlignCenter, "☾");
                right = closeRect(r).left();
            }
            QRect sq(x, r.center().y() - 7, 16, 16);
            if (t->loading) { p->setPen(fg); p->drawText(sq, Qt::AlignCenter, "…"); }
            else if (!t->icon.isNull()) { if (t->asleep && !on) p->setOpacity(0.5); t->icon.paint(p, sq); p->setOpacity(1); }
            else { p->setPen(fg); p->setBrush(Qt::NoBrush); p->drawRect(sq.adjusted(3, 3, -4, -4)); }
            x += 25;
            p->setPen(fg);
            p->drawText(QRect(x, r.top(), std::max(0, right - x), r.height()), Qt::AlignVCenter | Qt::AlignLeft, fm.elidedText(t->label(), Qt::ElideRight, std::max(0, right - x)));
            p->restore();
        }
    private:
        TabTree* tree;
    };
};
