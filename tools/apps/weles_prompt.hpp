// SPDX-License-Identifier: MPL-2.0
// weles_prompt.hpp — Weles's small questions: a card at the top of the window in place of a separate dialog window.
// text() asks for a line (a new file's name, a rename), choose() offers two or three buttons (save, discard…).
// Both wait for the answer like a dialog would; Escape or a click beside the card cancels.
#pragma once
#include <QtWidgets>

class Prompt : public QWidget {
    QFrame *card = new QFrame(this);
    QLabel *heading = new QLabel, *body = new QLabel;
    QLineEdit *input = new QLineEdit;
    QHBoxLayout *buttons = new QHBoxLayout;
    QEventLoop *loop = nullptr;
    int answer = -1;

    void finish(int a) {
        answer = a;
        if (loop) loop->quit();
    }
    void place() {
        auto host = parentWidget();
        setGeometry(host->rect());
        // longer messages (About) get a wider card; the height follows the wrapped text at that width, since
        // adjustSize() alone measures a word-wrapped label before it knows its width and cuts the text short
        const int want = !body->isHidden() && body->text().size() > 220 ? 560 : 440;
        const int w = qMin(want, host->width() - 32);
        card->setFixedWidth(w);
        card->layout()->activate();
        const int h = card->layout()->hasHeightForWidth() ? card->layout()->totalHeightForWidth(w) : card->sizeHint().height();
        card->setFixedHeight(qMin(h, host->height() - 32));
        int top = 56;
        if (auto window = qobject_cast<QMainWindow *>(host); window && window->menuWidget())
            top = window->menuWidget()->height() + 12;
        card->move((width() - w) / 2, top);
    }
    bool eventFilter(QObject *obj, QEvent *e) override {
        if (obj == parentWidget() && e->type() == QEvent::Resize && isVisible()) place();
        if (e->type() == QEvent::KeyPress && isVisible() && (obj == input || card->isAncestorOf(qobject_cast<QWidget *>(obj)))) {
            auto k = static_cast<QKeyEvent *>(e);
            if (k->key() == Qt::Key_Escape) { finish(-1); return true; }
            if ((k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) && obj == input) { finish(0); return true; }
        }
        return false;
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (!card->geometry().contains(e->position().toPoint())) finish(-1);
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(), QColor(0, 0, 0, 46));
    }
    int run(QWidget *focus) {
        place();
        show();
        raise();
        focus->setFocus();
        QEventLoop l;
        loop = &l;
        answer = -1;
        l.exec();
        loop = nullptr;
        hide();
        return answer;
    }
    void setButtons(const QStringList &labels, int primary, bool danger) {
        while (auto item = buttons->takeAt(0)) {
            delete item->widget();
            delete item;
        }
        buttons->addStretch();
        for (int i = labels.size() - 1; i >= 0; --i) {   // the primary button on the right
            auto b = new QPushButton(labels[i]);
            b->setCursor(Qt::PointingHandCursor);
            b->setObjectName(i == primary ? (danger ? "danger" : "primary") : "secondary");
            b->setAutoDefault(false);
            connect(b, &QPushButton::clicked, this, [this, i] { finish(i); });
            buttons->addWidget(b);
        }
    }

public:
    explicit Prompt(QWidget *host) : QWidget(host) {
        setObjectName("promptScrim");
        card->setObjectName("prompt");
        auto layout = new QVBoxLayout(card);
        layout->setContentsMargins(18, 16, 18, 14);
        layout->setSpacing(8);
        heading->setObjectName("promptTitle");
        body->setObjectName("promptBody");
        body->setWordWrap(true);
        layout->addWidget(heading);
        layout->addWidget(body);
        layout->addWidget(input);
        layout->addSpacing(4);
        buttons->setSpacing(8);
        layout->addLayout(buttons);
        auto shadow = new QGraphicsDropShadowEffect(card);
        shadow->setBlurRadius(36);
        shadow->setOffset(0, 10);
        shadow->setColor(QColor(0, 0, 0, 120));
        card->setGraphicsEffect(shadow);
        host->installEventFilter(this);
        input->installEventFilter(this);
        card->installEventFilter(this);
        hide();
    }
    bool isOpen() const { return loop; }

    // a line of text; a null string when cancelled
    QString text(const QString &title, const QString &message = {}, const QString &value = {},
                 const QString &placeholder = {}, const QString &okLabel = "OK", bool secret = false) {
        heading->setText(title);
        input->setEchoMode(secret ? QLineEdit::Password : QLineEdit::Normal);
        body->setText(message);
        body->setVisible(!message.isEmpty());
        input->setVisible(true);
        input->setText(value);
        input->setPlaceholderText(placeholder);
        // a file name is selected without its extension
        const int dot = value.lastIndexOf('.');
        input->setSelection(0, dot > 0 ? dot : int(value.size()));
        setButtons({okLabel, "Cancel"}, 0, false);
        const int a = run(input);
        const auto out = input->text();
        if (secret) input->clear();   // a key stays in the box no longer than the question
        return a == 0 ? (out.isEmpty() ? QStringLiteral("") : out) : QString();
    }
    // the index of the button chosen; -1 when cancelled. The first label is the default (Enter).
    int choose(const QString &title, const QString &message, const QStringList &labels, bool danger = false) {
        heading->setText(title);
        body->setText(message);
        body->setVisible(!message.isEmpty());
        input->setVisible(false);
        setButtons(labels, 0, danger);
        QPushButton *first = nullptr;
        for (auto b : card->findChildren<QPushButton *>())
            if (b->objectName() != "secondary") first = b;
        if (first) first->setDefault(true);
        // Enter presses the default even while the focus rests on the card
        auto enter = new QShortcut(QKeySequence(Qt::Key_Return), card, [this] { finish(0); });
        auto enter2 = new QShortcut(QKeySequence(Qt::Key_Enter), card, [this] { finish(0); });
        auto escape = new QShortcut(QKeySequence(Qt::Key_Escape), card, [this] { finish(-1); });
        for (auto s : {enter, enter2, escape}) s->setContext(Qt::WidgetWithChildrenShortcut);
        const int a = run(first ? static_cast<QWidget *>(first) : card);
        delete enter;
        delete enter2;
        delete escape;
        return a;
    }
};
