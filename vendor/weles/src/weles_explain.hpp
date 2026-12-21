// SPDX-License-Identifier: MPL-2.0
// weles_explain.hpp — the card under Problems and under a run: what is wrong in one sentence, why, the tool's own
// message, and a button where there is only one way to put it right.
#pragma once
#include <QtWidgets>
#include <functional>

namespace weles {

struct Explained {
    QString say, why, original;                 // original: as the tool wrote it, empty for a note of Weles's own
    QString button, more;                       // more: the same change everywhere in the file
    std::function<void()> go, fix, fixAll;
};

class ExplainCard : public QFrame {
    QLabel *sentence = new QLabel, *reason = new QLabel, *message = new QLabel;
    QToolButton *line = new QToolButton;
    QPushButton *one = new QPushButton, *all = new QPushButton;
    Explained shown;

    // the card may be filled again, or go, while its own button is being handled
    void run(std::function<void()> fn) { if (fn) QTimer::singleShot(0, this, [fn] { fn(); }); }

public:
    explicit ExplainCard(QWidget *parent = nullptr) : QFrame(parent) {
        setObjectName("explain");
        auto row = new QHBoxLayout(this);
        row->setContentsMargins(14, 10, 14, 11);
        row->setSpacing(14);
        auto words = new QVBoxLayout;
        words->setSpacing(3);
        sentence->setObjectName("explainSay");
        reason->setObjectName("explainWhy");
        message->setObjectName("explainOriginal");
        for (auto l : {sentence, reason, message}) {
            l->setWordWrap(true);
            l->setTextFormat(Qt::PlainText);
            l->setTextInteractionFlags(Qt::TextSelectableByMouse);
            words->addWidget(l);
        }
        row->addLayout(words, 1);
        line->setText("Show");
        line->setToolTip("Go to this line");
        line->setAutoRaise(true);
        one->setObjectName("explainFix");
        all->setObjectName("explainAll");
        for (QAbstractButton *b : {static_cast<QAbstractButton *>(line), static_cast<QAbstractButton *>(all), static_cast<QAbstractButton *>(one)}) {
            b->setFocusPolicy(Qt::TabFocus);
            row->addWidget(b, 0, Qt::AlignVCenter);
        }
        connect(line, &QToolButton::clicked, this, [this] { run(shown.go); });
        connect(one, &QPushButton::clicked, this, [this] { run(shown.fix); });
        connect(all, &QPushButton::clicked, this, [this] { run(shown.fixAll); });
        hide();
    }
    void explain(const Explained &e) {
        shown = e;
        sentence->setText(e.say);
        reason->setText(e.why);
        reason->setVisible(!e.why.isEmpty());
        message->setText(e.original);
        message->setVisible(!e.original.isEmpty());
        line->setVisible(bool(e.go));
        one->setText(e.button);
        one->setVisible(!e.button.isEmpty() && e.fix);
        all->setText(e.more);
        all->setVisible(!e.more.isEmpty() && e.fixAll);
        setVisible(!e.say.isEmpty());
    }
    void clear() { explain({}); }
    const Explained &content() const { return shown; }
};

} // namespace weles
