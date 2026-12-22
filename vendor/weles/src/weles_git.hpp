// SPDX-License-Identifier: MPL-2.0
// weles_git.hpp — what the window needs to commit from the editor: the card that shows what a changed line was, the
// rows of changed files, and the reading of git's answers. The calls themselves are the window's.
#pragma once
#include "weles_lines.hpp"
#include <QtWidgets>
#include <functional>

namespace weles {

// a changed file: one row, however much of it goes into the next commit
struct Changed {
    enum In { Out, Part, All };
    QString path, detail;
    In in = Out;
    bool fresh = false, conflict = false, gone = false;
};
struct Status {
    QString branch;                               // empty: not on one
    bool unborn = false;                          // no commit yet
    QList<Changed> files;
};
// git status --porcelain=v1 -b -z --no-renames -uall
inline Status statusFrom(const QByteArray &out) {
    Status s;
    for (const auto &row : out.split('\0')) {
        if (row.startsWith("## ")) {
            auto name = QString::fromUtf8(row.mid(3));
            for (const auto &start : {"No commits yet on ", "Initial commit on "})
                if (name.startsWith(start)) { s.unborn = true; name.remove(0, int(qstrlen(start))); }
            name = name.section("...", 0, 0);
            if (!name.startsWith("HEAD (")) s.branch = name;
            continue;
        }
        if (row.size() < 4) continue;
        const char x = row[0], y = row[1];
        Changed c;
        c.path = QFile::decodeName(row.mid(3));
        if (x == '?') { c.fresh = true; c.detail = "new"; }
        else if (x == 'U' || y == 'U' || (x == y && (x == 'A' || x == 'D'))) { c.conflict = true; c.detail = "conflict"; }
        else {
            c.in = x == ' ' ? Changed::Out : y == ' ' ? Changed::All : Changed::Part;
            c.gone = y == 'D' || (x == 'D' && y == ' ');
            c.detail = c.gone ? "deleted" : x == 'A' ? "new" : "";
        }
        s.files << c;
    }
    return s;
}
// how many places each file is changed in: git diff -U0, with core.quotePath off
inline QHash<QString, int> placesIn(const QByteArray &diff) {
    QHash<QString, int> n;
    QString name;
    bool head = false;
    for (const auto &line : diff.split('\n')) {
        if (line.startsWith("diff --git ")) { head = true; name.clear(); }
        else if (head && (line.startsWith("--- a/") || line.startsWith("+++ b/"))) {
            auto n8 = line.mid(6);
            if (n8.endsWith('\t')) n8.chop(1);
            name = QFile::decodeName(n8);
        } else if (line.startsWith("@@ ")) {
            head = false;
            if (!name.isEmpty()) ++n[name];
        }
    }
    return n;
}
// git's reason for not committing, in one line
inline QString whyNot(const QString &said) {
    if (said.contains("user.email") || said.contains("user.name"))
        return "Git does not know who you are yet · set user.name and user.email with git config --global";
    if (said.contains("gpg", Qt::CaseInsensitive) && said.contains("sign", Qt::CaseInsensitive)) return "The commit could not be signed · nothing was committed";
    if (said.contains("index.lock")) return "Another Git is busy in this project · try again in a moment";
    for (const auto &line : said.split('\n')) {
        auto l = line.trimmed();
        for (const auto &start : {"fatal: ", "error: "})
            if (l.startsWith(start)) l.remove(0, int(qstrlen(start)));
        if (!l.isEmpty() && !l.startsWith("hint:")) return l.left(200);
    }
    return "Git did not commit";
}

// a word at the right end of a row, dimmer than the rest
class DetailDelegate : public QStyledItemDelegate {
public:
    static constexpr int Detail = Qt::UserRole + 3;
    QColor dim;
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        const auto word = index.data(Detail).toString();
        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);
        const auto style = opt.widget ? opt.widget->style() : QApplication::style();
        const QFontMetrics fm(opt.font);
        const int w = word.isEmpty() ? 0 : fm.horizontalAdvance(word) + 14;
        const auto r = style->subElementRect(QStyle::SE_ItemViewItemText, &opt, opt.widget);
        opt.text = fm.elidedText(opt.text, Qt::ElideMiddle, option.rect.right() - w - r.left() - 8);
        style->drawControl(QStyle::CE_ItemViewItem, &opt, p, opt.widget);
        if (!w) return;
        p->save();
        p->setFont(opt.font);
        p->setPen(dim);
        p->drawText(option.rect.adjusted(0, 0, -8, 0), Qt::AlignRight | Qt::AlignVCenter, word);
        p->restore();
    }
};

// What was there before one change, under the change itself. Lies over the text; goes when the text moves.
class HunkCard : public QFrame {
    QLabel *was = new QLabel, *now = new QLabel;
    QPushButton *back = new QPushButton;
    QCheckBox *in = new QCheckBox("In this commit");

public:
    std::function<void()> putBack, closed;
    std::function<void(bool)> take;

    explicit HunkCard(QWidget *parent) : QFrame(parent) {
        setObjectName("hunk");
        setAutoFillBackground(true);
        setFocusPolicy(Qt::StrongFocus);
        auto column = new QVBoxLayout(this);
        column->setContentsMargins(1, 1, 1, 1);
        column->setSpacing(0);
        was->setObjectName("hunkWas");
        now->setObjectName("hunkNow");
        for (auto l : {was, now}) {
            l->setTextFormat(Qt::PlainText);
            l->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
            l->setTextInteractionFlags(Qt::TextSelectableByMouse);
            column->addWidget(l);
        }
        auto row = new QHBoxLayout;
        row->setContentsMargins(8, 7, 10, 7);
        row->setSpacing(12);
        back->setObjectName("hunkBack");
        in->setObjectName("hunkIn");
        row->addWidget(back);
        row->addWidget(in);
        row->addStretch();
        column->addLayout(row);
        connect(back, &QPushButton::clicked, this, [this] { const auto fn = putBack; QTimer::singleShot(0, this, [fn] { if (fn) fn(); }); });
        connect(in, &QCheckBox::clicked, this, [this](bool on) { const auto fn = take; QTimer::singleShot(0, this, [fn, on] { if (fn) fn(on); }); });
        hide();
    }
    void fill(const QStringList &old, const QStringList &fresh, const QFont &font, int tab) {
        const auto text = [tab](const QStringList &lines, const QString &sign) {
            QStringList out;
            for (const auto &l : lines.mid(0, 10)) out << sign + QString(l).replace('\t', QString(tab, ' '));
            if (lines.size() > 10) out << QString("  … %1 more").arg(lines.size() - 10);
            return out.join('\n');
        };
        for (auto l : {was, now}) l->setFont(font);
        was->setText(text(old, "- "));
        was->setVisible(!old.isEmpty());
        now->setText(text(fresh, "+ "));
        now->setVisible(!fresh.isEmpty());
        const bool many = (old.isEmpty() ? fresh : old).size() > 1;
        back->setText(old.isEmpty() ? (many ? "Take the new lines out" : "Take the new line out")
                      : fresh.isEmpty() ? (many ? "Bring the lines back" : "Bring the line back")
                                        : (many ? "Put the old lines back" : "Put the old line back"));
        in->hide();
    }
    void setIn(bool known, bool on) {
        in->setVisible(known);
        in->setChecked(on);
        adjustSize();
    }
    void leave() {
        if (isHidden()) return;
        hide();
        if (closed) closed();
    }

protected:
    void keyPressEvent(QKeyEvent *e) override {
        if (e->key() == Qt::Key_Escape) return leave();
        QFrame::keyPressEvent(e);
    }
    void mousePressEvent(QMouseEvent *) override {}   // not through to the text below
};

} // namespace weles
