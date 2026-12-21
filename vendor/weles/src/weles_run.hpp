// SPDX-License-Identifier: MPL-2.0
// weles_run.hpp — Run File: how a file of each language is started, and the panel its output appears in. C, C++ and
// Rust are built into a private folder first; nothing is written next to the source.
#pragma once
#include "weles_explain.hpp"
#include "weles_terminal.hpp"
#include <csignal>

namespace weles {

struct RunPlan {
    QString program;
    QStringList args;
    QString folder;        // where it runs
    bool builds = false;   // a compiler goes first and leaves `built`
    QString missing;       // why it cannot run, in a sentence
};

// `first` is the file's first line, `built` where a compiled program goes. An empty plan: not something that runs.
inline RunPlan runPlan(const QString &path, const QString &lang, const QString &first, const QString &built) {
    RunPlan plan;
    const QFileInfo file(path);
    plan.folder = file.absolutePath();
    const auto find = [](const QString &name) { return QStandardPaths::findExecutable(name); };
    const auto direct = [&](const QStringList &programs, const QStringList &before, const QString &install) {
        for (const auto &p : programs)
            if (plan.program = find(p); !plan.program.isEmpty()) break;
        plan.args = before + QStringList{path};
        if (plan.program.isEmpty()) plan.missing = install;
        return plan;
    };
    const auto compiled = [&](const QStringList &compilers, const QString &how, const QString &install) {
        plan.builds = true;
        for (const auto &c : compilers)
            if (const auto exe = find(c); !exe.isEmpty()) {
                // exec: the program takes the shell's place, so that a crash is seen as what it is
                plan.program = "/bin/sh";
                plan.args = {"-c", how + " && exec \"$2\"", "sh", path, built, exe};
                return plan;
            }
        plan.missing = install;
        return plan;
    };
    if (first.startsWith("#!")) {                      // the file says itself what runs it
        auto words = first.mid(2).split(' ', Qt::SkipEmptyParts);
        if (!words.isEmpty() && QFileInfo(words.first()).fileName() == "env") {
            words.removeFirst();
            while (!words.isEmpty() && (words.first().startsWith('-') || words.first().contains('='))) words.removeFirst();
        }
        if (!words.isEmpty()) {
            const auto program = words.takeFirst();
            plan.program = program.startsWith('/') && QFileInfo(program).isExecutable() ? program : find(QFileInfo(program).fileName());
            plan.args = words + QStringList{path};
            if (plan.program.isEmpty()) plan.missing = "Install " + QFileInfo(program).fileName() + " to run this file";
            return plan;
        }
    }
    const auto suffix = file.suffix().toLower();
    if (lang == "python") return direct({"python3", "python"}, {}, "Install Python to run this file");
    if ((lang == "c" || lang == "cpp") && QStringList{"h", "hh", "hpp", "hxx", "inl", "ipp"}.contains(suffix)) {
        plan.missing = "A header does not run on its own · run the file that includes it";
        return plan;
    }
    if (lang == "c")
        return compiled({"cc", "gcc", "clang"}, "LC_ALL=C.UTF-8 \"$3\" -Wall -Wextra -g \"$1\" -o \"$2\" -lm", "Install a C compiler (gcc or clang) to run this file");
    if (lang == "cpp")
        return compiled({"c++", "g++", "clang++"}, "LC_ALL=C.UTF-8 \"$3\" -Wall -Wextra -g \"$1\" -o \"$2\"", "Install a C++ compiler (gcc or clang) to run this file");
    if (lang == "javascript" || lang == "typescript") return direct({"node"}, {}, "Install Node.js to run this file");
    if (lang == "go") return direct({"go"}, {"run"}, "Install Go to run this file");
    if (lang == "rust") {
        for (QDir dir = file.absoluteDir();; ) {
            if (dir.exists("Cargo.toml")) {
                plan = direct({"cargo"}, {"run"}, "Install Cargo to run this project");
                plan.args = {"run"};
                plan.folder = dir.absolutePath();
                return plan;
            }
            if (!dir.cdUp()) break;
        }
        return compiled({"rustc"}, "\"$3\" -g \"$1\" -o \"$2\"", "Install Rust to run this file");
    }
    if (lang == "lua") return direct({"lua", "lua5.4", "luajit"}, {}, "Install Lua to run this file");
    if (lang == "perl") return direct({"perl"}, {}, "Install Perl to run this file");
    if (lang == "ruby") return direct({"ruby"}, {}, "Install Ruby to run this file");
    if (lang == "php") return direct({"php"}, {}, "Install PHP to run this file");
    if (lang == "java") return direct({"java"}, {}, "Install Java to run this file");
    if (lang == "zig") return direct({"zig"}, {"run"}, "Install Zig to run this file");
    if (lang == "r") return direct({"Rscript"}, {}, "Install R to run this file");
    if (suffix == "fish") return direct({"fish"}, {}, "Install fish to run this file");
    if (lang == "shellscript" && file.fileName() != "PKGBUILD" && !file.fileName().startsWith('.'))
        return direct({suffix == "zsh" ? "zsh" : suffix == "ksh" ? "ksh" : suffix == "bash" ? "bash" : "sh"}, {}, "Install the shell this script is for");
    return {};
}

// what a signal that ended a program means
inline Explained explainSignal(int number) {
    Explained e;
    e.original = QString("%1 (signal %2)").arg(QString::fromLocal8Bit(strsignal(number))).arg(number);
    switch (number) {
    case SIGSEGV: case SIGBUS:
        e.say = "The program touched memory that is not its own";
        e.why = "Usually a pointer that points to nothing, or an index past the end of an array. Debug → Debug Program… shows the line it happened on.";
        break;
    case SIGFPE:
        e.say = "The program divided a whole number by zero";
        e.why = "The processor stops a program that does this. Check the divisor before dividing.";
        break;
    case SIGABRT:
        e.say = "The program stopped itself";
        e.why = "An assert that did not hold, or memory released twice or written past its end. The last lines above say which.";
        break;
    case SIGILL:
        e.say = "The program ran into something that is not an instruction";
        e.why = "Often a function that should return a value and reached its end without one.";
        break;
    case SIGKILL:
        e.say = "Something else ended the program";
        e.why = "The system does this to a program that has used up the memory.";
        break;
    default:
        e.say = "The program was ended by a signal";
    }
    return e;
}

#ifdef WELES_VTERM
struct RunResult {
    int code = 0;              // the exit code, or the signal
    bool crashed = false, stopped = false, built = true;
    qint64 ms = 0;
    QByteArray output;         // the beginning and the end of what it printed
};

class RunView : public QWidget {
    QLabel *state = new QLabel;
    QToolButton *again = new QToolButton, *halt = new QToolButton, *shut = new QToolButton;
    QVBoxLayout *layout = new QVBoxLayout(this);
    QPointer<WelesTerminal> terminal;
    std::unique_ptr<QTemporaryDir> folder;
    QElapsedTimer clock;
    QByteArray first, last;
    bool active = false, stopping = false;

    static QString seconds(qint64 ms) { return ms < 60000 ? QString("%1 s").arg(ms / 1000.0, 0, 'f', ms < 100 ? 2 : 1) : QString("%1 min %2 s").arg(ms / 60000).arg(ms / 1000 % 60); }

public:
    ExplainCard *card = new ExplainCard;
    std::function<void()> repeat, closed;
    std::function<void(const RunResult &)> ended;

    explicit RunView(QWidget *parent) : QWidget(parent) {
        setObjectName("run");
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        auto head = new QWidget;
        head->setObjectName("runHead");
        auto row = new QHBoxLayout(head);
        row->setContentsMargins(14, 4, 8, 4);
        state->setObjectName("runState");
        row->addWidget(state, 1);
        again->setText("Run Again");
        halt->setText("Stop");
        shut->setText("×");
        shut->setToolTip("Close");
        for (auto b : {again, halt, shut}) {
            b->setAutoRaise(true);
            b->setFocusPolicy(Qt::NoFocus);
            row->addWidget(b);
        }
        layout->addWidget(head);
        layout->addStretch();
        layout->addWidget(card);
        connect(again, &QToolButton::clicked, this, [this] { if (repeat) repeat(); });
        connect(halt, &QToolButton::clicked, this, [this] { stop(); });
        connect(shut, &QToolButton::clicked, this, [this] { if (closed) QTimer::singleShot(0, this, [this] { closed(); }); });
    }
    bool running() const { return active; }
    QString stateText() const { return state->text(); }
    WelesTerminal *screen() const { return terminal; }
    void say(const QString &text, const char *kind = "") {
        state->setText(text);
        if (state->property("kind") == kind) return;
        state->setProperty("kind", kind);
        state->style()->unpolish(state);
        state->style()->polish(state);
    }
    void stop() {
        if (!active || !terminal) return;
        stopping = true;
        terminal->endProgram();
    }
    // where a compiled program goes; a new folder each time, and the last one is removed
    QString place() {
        folder = std::make_unique<QTemporaryDir>(QDir::tempPath() + "/weles-run-XXXXXX");
        return folder->isValid() ? folder->filePath("program") : QString();
    }
    bool start(const RunPlan &plan, const QString &built, const QString &name) {
        if (terminal) {
            layout->removeWidget(terminal);
            delete terminal;
        }
        while (layout->count() > 2) delete layout->takeAt(1);   // the stretch that kept an empty page in shape
        card->clear();
        first.clear();
        last.clear();
        stopping = false;
        terminal = new WelesTerminal(this);
        terminal->setObjectName("runTerminal");
        terminal->setMinimumHeight(60);
        layout->insertWidget(1, terminal, 1);
        setFocusProxy(terminal);
        terminal->show();
        layout->activate();                                     // the program starts with the size it will have
        terminal->output = [this](const QByteArray &bytes) {
            if (first.size() < 65536) first += bytes;
            else last = (last + bytes).right(65536);
        };
        say("Running " + name + " …");
        active = true;
        again->hide();
        halt->show();
        clock.start();
        const bool builds = plan.builds;
        const bool started = terminal->start(plan.folder, [this, built, builds] {
            active = false;
            again->show();
            halt->hide();
            RunResult r;
            r.ms = clock.elapsed();
            r.code = terminal->exitCode();
            r.crashed = terminal->crashed();
            r.stopped = stopping;
            r.built = !builds || QFileInfo::exists(built);
            r.output = first + last;
            const auto time = seconds(r.ms);
            if (stopping) say("Stopped after " + time);
            else if (!r.built) say("Not started · the compiler found an error", "bad");
            else if (r.crashed) say("Crashed after " + time, "bad");
            else if (r.code) say(QString("Finished in %1 · with an error (exit code %2)").arg(time).arg(r.code), "bad");
            else say("Finished in " + time + " · no errors", "good");
            if (ended) ended(r);
        }, plan.program, plan.args);
        if (!started) {
            active = false;
            again->show();
            halt->hide();
            say("Cannot start " + QFileInfo(plan.program).fileName(), "bad");
        }
        return started;
    }
};
#endif

} // namespace weles
