// SPDX-License-Identifier: MPL-2.0
// weles_learn.hpp — for the first days with an editor: one hint at a time in the status bar about what was just done,
// gone for good once its shortcut has been used a few times, and five first steps on a practice file.
#pragma once
#include <QtWidgets>
#include <functional>

namespace weles {

// One line in the status bar: a few words and a key.
class Hints : public QWidget {
    struct Hint {
        QPointer<QAction> action;
        QString keys;             // shown in place of the action's own, for a pair of them
    };
    QSettings *settings;
    QHash<QString, Hint> known;
    QLabel *words = new QLabel, *key = new QLabel;
    QTimer away;
    QString current;
    bool on = true;
    static constexpr int learned = 3, enough = 12;   // used so often, or shown so often: it has done its work

    int count(const QString &what, const QString &id) const { return settings->value("learn/" + what + "/" + id).toInt(); }
    void add(const QString &what, const QString &id) { settings->setValue("learn/" + what + "/" + id, count(what, id) + 1); }
    bool eventFilter(QObject *o, QEvent *e) override {
        if (e->type() == QEvent::Shortcut)           // the key itself, not the menu entry
            for (auto it = known.cbegin(); it != known.cend(); ++it)
                if (it->action == o) used(it.key());
        return QWidget::eventFilter(o, e);
    }

public:
    Hints(QSettings *s, QWidget *parent = nullptr) : QWidget(parent), settings(s) {
        setObjectName("hint");
        auto row = new QHBoxLayout(this);
        row->setContentsMargins(6, 0, 6, 0);
        row->setSpacing(6);
        words->setObjectName("hintWords");
        key->setObjectName("hintKey");
        row->addWidget(words);
        row->addWidget(key);
        away.setSingleShot(true);
        connect(&away, &QTimer::timeout, this, [this] { drop(); });
        hide();
    }
    void add(const QString &id, QAction *action, const QString &keys = {}) {
        known.insert(id, {action, keys});
        action->installEventFilter(this);
    }
    void setOn(bool enable) {
        on = enable;
        if (!on) drop();
    }
    void used(const QString &id) {
        add("used", id);
        if (current == id) drop();
    }
    bool done(const QString &id) const { return count("used", id) >= learned || count("shown", id) >= enough; }
    void offer(const QString &id, const QString &text) {
        const auto hint = known.value(id);
        if (!on || !hint.action || done(id)) return;
        const auto keys = !hint.keys.isEmpty() ? hint.keys : hint.action->shortcut().toString(QKeySequence::NativeText);
        if (keys.isEmpty()) return;                  // the user took the key away
        if (current != id) add("shown", id);
        current = id;
        words->setText(text);
        key->setText(keys);
        show();
        away.start(30000);
    }
    void drop() {
        current.clear();
        hide();
    }
    QString showing() const { return current; }
    QString text() const { return words->text() + " " + key->text(); }
};

// ---- the first steps -----------------------------------------------------------------------------------------------
struct Practice {
    QString name, text, from, to, broken, mended;   // the word to replace, and the line with the mistake before and after
};
inline Practice practiceFile() {
    if (!QStandardPaths::findExecutable("python3").isEmpty())
        return {"hello.py",
                "# A practice file: change anything you like.\n"
                "# Press Run to see what this file does.\n"
                "\n"
                "for name in [\"Ada\", \"Grace\", \"Linus\"]\n"
                "    print(\"Hello\", name)\n"
                "\n"
                "print(\"Hello again, everybody\")\n"
                "print(\"Hello and goodbye\")\n",
                "Hello", "Good morning", "for name in [\"Ada\", \"Grace\", \"Linus\"]", "for name in [\"Ada\", \"Grace\", \"Linus\"]:"};
    return {"hello.c",
            "/* A practice file: change anything you like.\n"
            "   Press Run to see what this file does. */\n"
            "#include <stdio.h>\n"
            "\n"
            "int main(void)\n"
            "{\n"
            "    puts(\"Hello, Ada\")\n"
            "    puts(\"Hello again\");\n"
            "    puts(\"Hello and goodbye\");\n"
            "    return 0;\n"
            "}\n",
            "Hello", "Good morning", "    puts(\"Hello, Ada\")", "    puts(\"Hello, Ada\");"};
}
// Written into `folder`. One that was changed before keeps its text under another name.
inline QString writePractice(const QString &folder, const Practice &p) {
    if (!QDir().mkpath(folder)) return {};
    const auto path = folder + "/" + p.name;
    if (QFile old(path); old.exists()) {
        if (old.open(QIODevice::ReadOnly) && old.readAll() == p.text.toUtf8()) return path;
        old.close();
        const QFileInfo info(path);
        for (int n = 1; n < 1000; ++n) {
            const auto aside = QString("%1/%2-%3.%4").arg(folder, info.completeBaseName()).arg(n).arg(info.suffix());
            if (!QFileInfo::exists(aside)) {
                if (!QFile::rename(path, aside)) return {};
                break;
            }
        }
        if (QFileInfo::exists(path)) return {};
    }
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly)) return {};
    out.write(p.text.toUtf8());
    return out.commit() ? path : QString();
}

class FirstSteps : public QFrame {
public:
    enum Step { Run, Fix, Change, Undo, Save, Count };
    struct Text { QString name, note, key; };

private:
    struct Row { QLabel *mark, *name, *note, *key; };
    QList<Row> rows;
    QLabel *title = new QLabel, *last = new QLabel;
    bool ticked[Count] = {};

    void refresh() {
        int n = 0, next = -1;
        for (int i = 0; i < Count; ++i) {
            n += ticked[i];
            if (!ticked[i] && next < 0) next = i;
        }
        for (int i = 0; i < Count; ++i) {
            rows[i].mark->setText(ticked[i] ? "✓" : QString::number(i + 1));
            for (auto w : {rows[i].mark, rows[i].name}) {
                w->setProperty("state", ticked[i] ? "done" : i == next ? "next" : "later");
                w->style()->unpolish(w);
                w->style()->polish(w);
            }
            rows[i].note->setVisible(i == next);
        }
        title->setText(QString("First steps    %1 / %2").arg(n).arg(int(Count)));
        last->setVisible(n == Count);
    }

public:
    std::function<void()> closed;
    explicit FirstSteps(QWidget *parent = nullptr) : QFrame(parent) {
        setObjectName("firstSteps");
        setMinimumWidth(230);
        auto column = new QVBoxLayout(this);
        column->setContentsMargins(16, 12, 14, 14);
        column->setSpacing(4);
        auto head = new QHBoxLayout;
        title->setObjectName("stepsTitle");
        auto shut = new QToolButton;
        shut->setText("×");
        shut->setToolTip("Close");
        shut->setAutoRaise(true);
        shut->setFocusPolicy(Qt::NoFocus);
        connect(shut, &QToolButton::clicked, this, [this] { hide(); if (closed) closed(); });
        head->addWidget(title, 1);
        head->addWidget(shut);
        column->addLayout(head);
        column->addSpacing(6);
        for (int i = 0; i < Count; ++i) {
            Row r{new QLabel, new QLabel, new QLabel, new QLabel};
            auto line = new QHBoxLayout;
            line->setSpacing(10);
            r.mark->setObjectName("stepMark");
            r.mark->setFixedWidth(18);
            r.mark->setAlignment(Qt::AlignCenter);
            r.name->setObjectName("stepName");
            r.key->setObjectName("hintKey");
            r.note->setObjectName("stepNote");
            r.note->setWordWrap(true);
            line->addWidget(r.mark);
            line->addWidget(r.name, 1);
            line->addWidget(r.key);
            column->addLayout(line);
            r.note->setContentsMargins(28, 0, 0, 6);
            column->addWidget(r.note);
            rows << r;
        }
        last->setObjectName("stepNote");
        last->setWordWrap(true);
        last->setContentsMargins(0, 10, 0, 0);
        last->setText("That is most of a day's work in an editor. Every other command is in the list under Ctrl+Shift+P.");
        column->addWidget(last);
        column->addStretch();
        hide();
    }
    void begin(const QList<Text> &texts) {
        for (int i = 0; i < Count; ++i) {
            ticked[i] = false;
            rows[i].name->setText(texts[i].name);
            rows[i].note->setText(texts[i].note);
            rows[i].key->setText(texts[i].key);
            rows[i].key->setVisible(!texts[i].key.isEmpty());
        }
        refresh();
        show();
    }
    bool done(Step s) const { return ticked[s]; }
    void tick(Step s) {
        if (isHidden() || ticked[s] || (s == Undo && !ticked[Change]) || (s == Save && !ticked[Undo])) return;
        ticked[s] = true;
        refresh();
    }
};

} // namespace weles
