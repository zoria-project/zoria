// SPDX-License-Identifier: MPL-2.0
// weles_palette.hpp — Weles's command palette: one floating list for files (Ctrl+P), commands (Ctrl+Shift+P, ">"),
// lines (Ctrl+G, ":") and short pick lists (themes, languages, recent folders).
#pragma once
#include "weles_editor.hpp"
#include <QtWidgets>

class Palette : public QFrame {
public:
    struct Item {
        QString label, detail;
        std::function<void()> run;
        QString key;   // what the query is matched against, when not the label
        QStringList swatches = {};
    };
    std::function<QList<Item>()> commands, files;
    std::function<void(int, int)> gotoLine;

private:
    // label on the left, detail (a shortcut, a folder) dimmed on the right
    struct Delegate : QStyledItemDelegate {
        using QStyledItemDelegate::QStyledItemDelegate;
        void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
            QStyleOptionViewItem o = option;
            initStyleOption(&o, index);
            const auto detail = index.data(Qt::UserRole + 1).toString();
            const auto label = o.text;
            o.text.clear();
            o.widget->style()->drawControl(QStyle::CE_ItemViewItem, &o, p, o.widget);
            const bool selected = o.state & QStyle::State_Selected;
            auto r = o.rect.adjusted(12, 0, -12, 0);
            p->save();
            const auto swatches = index.data(Qt::UserRole + 2).toStringList();
            if (!swatches.isEmpty() && r.width() > 200) {
                p->setRenderHint(QPainter::Antialiasing);
                p->setPen(QPen(o.palette.mid().color(), 0.8));
                for (const auto &color : swatches) {
                    p->setBrush(QColor(color));
                    p->drawEllipse(QPoint(r.left() + 6, r.center().y()), 5, 5);
                    r.adjust(14, 0, 0, 0);
                }
                r.adjust(5, 0, 0, 0);
            }
            p->setPen(o.palette.color(selected ? QPalette::HighlightedText : QPalette::Text));
            const int detailWidth = detail.isEmpty() ? 0 : qMin(r.width() / 2, o.fontMetrics.horizontalAdvance(detail) + 16);
            p->drawText(r.adjusted(0, 0, -detailWidth, 0), Qt::AlignVCenter | Qt::AlignLeft,
                        o.fontMetrics.elidedText(label, Qt::ElideMiddle, r.width() - detailWidth));
            if (!detail.isEmpty()) {
                auto dim = o.palette.color(selected ? QPalette::HighlightedText : QPalette::PlaceholderText);
                p->setPen(dim);
                p->drawText(r, Qt::AlignVCenter | Qt::AlignRight,
                            o.fontMetrics.elidedText(detail, Qt::ElideLeft, detailWidth - 8));
            }
            p->restore();
        }
        QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override {
            auto s = QStyledItemDelegate::sizeHint(option, index);
            s.setHeight(option.fontMetrics.height() + 12);
            return s;
        }
    };
    QLineEdit *input = new QLineEdit;
    QListWidget *list = new QListWidget;
    QList<Item> custom, cache;
    QString cacheMode;
    bool customMode = false;

    void filter() {
        const auto text = input->text();
        QString mode = customMode ? "custom" : text.startsWith('>') ? "commands" : text.startsWith(':') ? "line" : "files";
        auto query = mode == "commands" || mode == "line" ? text.mid(1).trimmed() : text.trimmed();
        if (mode != cacheMode) {
            cacheMode = mode;
            cache = mode == "custom" ? custom : mode == "commands" && commands ? commands() : mode == "files" && files ? files()
                                                                                                        : QList<Item>{};
        }
        list->clear();
        if (mode == "line") {
            auto parts = query.split(':');
            bool ok = false;
            int line = parts.value(0).toInt(&ok);
            auto row = new QListWidgetItem(ok ? QString("Go to line %1").arg(line) : QString("Type a line number, :line:column"), list);
            row->setData(Qt::UserRole, ok ? -2 : -1);
            list->setCurrentRow(0);
            resizeToFit();
            return;
        }
        QList<QPair<int, int>> ranked;
        for (int i = 0; i < cache.size(); ++i) {
            const auto &item = cache[i];
            if (query.isEmpty()) {
                ranked.append({0, i});
                continue;
            }
            int s = weles::fuzzyScore(query, item.key.isEmpty() ? item.label : item.key);
            if (!item.key.isEmpty()) {   // a file whose own name matches beats one whose folders do
                int own = weles::fuzzyScore(query, item.label);
                if (own >= 0)
                    s = qMax(s, own + 400);
            }
            if (s >= 0)
                ranked.append({-s, i});
        }
        std::stable_sort(ranked.begin(), ranked.end(), [](auto a, auto b) { return a.first < b.first; });
        for (int i = 0; i < qMin(int(ranked.size()), 100); ++i) {
            const auto &item = cache[ranked[i].second];
            auto row = new QListWidgetItem(item.label, list);
            row->setData(Qt::UserRole, ranked[i].second);
            row->setData(Qt::UserRole + 1, item.detail);
            if (!item.swatches.isEmpty()) row->setData(Qt::UserRole + 2, item.swatches);
        }
        if (list->count() == 0)
            new QListWidgetItem(mode == "files" && cache.isEmpty() ? "Open a folder to search its files" : "No matches", list);
        list->setCurrentRow(0);
        resizeToFit();
    }
    void resizeToFit() {
        const int rows = qBound(1, list->count(), 12);
        const int rowHeight = qMax(list->sizeHintForRow(0), fontMetrics().height() + 12);
        list->setFixedHeight(rows * rowHeight + 4);
        adjustSize();
        place();
    }
    void place() {
        auto host = parentWidget();
        const int w = qMin(680, host->width() - 40);
        int top = 8;
        // menuWidget(), never menuBar(): menuBar() makes an empty bar and deletes the window's own header to place it
        if (auto window = qobject_cast<QMainWindow *>(host); window && window->menuWidget() && window->menuWidget()->isVisible())
            top += window->menuWidget()->height();
        setGeometry((host->width() - w) / 2, top, w, sizeHint().height());
    }
    void accept() {
        auto row = list->currentItem();
        if (!row)
            return;
        bool ok = false;
        int index = row->data(Qt::UserRole).toInt(&ok);
        if (!ok || index == -1)
            return;
        if (index == -2) {
            auto parts = input->text().mid(1).trimmed().split(':');
            hide();
            if (gotoLine)
                gotoLine(parts.value(0).toInt(), parts.value(1).toInt());
            return;
        }
        auto run = cache.value(index).run;
        hide();
        if (run)
            run();
    }
    bool eventFilter(QObject *obj, QEvent *e) override {
        if (obj == input && e->type() == QEvent::KeyPress) {
            auto k = static_cast<QKeyEvent *>(e);
            const int n = list->count();
            switch (k->key()) {
            case Qt::Key_Escape:
                hide();
                return true;
            case Qt::Key_Return:
            case Qt::Key_Enter:
                accept();
                return true;
            case Qt::Key_Down:
            case Qt::Key_Up:
                if (n)
                    list->setCurrentRow((list->currentRow() + (k->key() == Qt::Key_Down ? 1 : -1) + n) % n);
                return true;
            case Qt::Key_PageDown:
            case Qt::Key_PageUp:
                if (n)
                    list->setCurrentRow(qBound(0, list->currentRow() + (k->key() == Qt::Key_PageDown ? 10 : -10), n - 1));
                return true;
            }
        }
        if (obj == input && e->type() == QEvent::FocusOut && isVisible())
            QTimer::singleShot(0, this, [this] {
                if (!input->hasFocus())
                    hide();
            });
        return false;
    }

public:
    explicit Palette(QWidget *parent) : QFrame(parent) {
        setObjectName("palette");
        auto layout = new QVBoxLayout(this);
        layout->setContentsMargins(8, 8, 8, 8);
        layout->setSpacing(6);
        layout->addWidget(input);
        layout->addWidget(list);
        list->setFocusPolicy(Qt::NoFocus);
        list->setItemDelegate(new Delegate(list));
        list->setUniformItemSizes(true);
        list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        input->installEventFilter(this);
        connect(input, &QLineEdit::textChanged, this, [this] { filter(); });
        connect(list, &QListWidget::itemClicked, this, [this] { accept(); });
        auto shadow = new QGraphicsDropShadowEffect(this);
        shadow->setBlurRadius(28);
        shadow->setOffset(0, 6);
        shadow->setColor(QColor(0, 0, 0, 110));
        setGraphicsEffect(shadow);
        hide();
    }
    // `text` starts the query (">" for commands, ":" for lines); a non-empty `items` makes a one-off pick list
    void open(const QString &text, const QList<Item> &items = {}, const QString &placeholder = {}) {
        customMode = !items.isEmpty();
        custom = items;
        cacheMode.clear();
        input->setPlaceholderText(placeholder.isEmpty() ? "Search files by name   ( > commands   : line )" : placeholder);
        input->blockSignals(true);
        input->setText(text);
        input->blockSignals(false);
        show();
        raise();
        filter();
        input->setFocus();
        input->setCursorPosition(int(text.size()));
    }
    void refresh() {
        if (isVisible() && cacheMode == "files") {
            cacheMode.clear();
            filter();
        }
    }
};
