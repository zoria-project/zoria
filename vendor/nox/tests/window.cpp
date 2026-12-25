// window.cpp — NOX's window used the way a person does: it is written in, buttons are clicked, views opened, off the
// screen, with the real engine and a stand-in for the model's server (test_window.py gives them). All of it is made up.
#include "../src/window.hpp"
#include <cstdio>
using namespace ui;
static int bad = 0;
#define OK(a) do { if (!(a)) { ++bad; printf("line %d: %s\n", __LINE__, #a); } } while (0)
static void spin(int ms = 60) { QEventLoop l; QTimer::singleShot(ms, &l, &QEventLoop::quit); l.exec(); }
template <class F> static bool until(F f, int ms = 20000) { for (int i = 0; i < ms / 30; ++i) { if (f()) return true; spin(30); } return false; }
static QPushButton* named(QWidget* w, const QString& text) { for (QPushButton* b : w->findChildren<QPushButton*>()) if (b->text().startsWith(text) && b->isVisible()) return b; return nullptr; }
static void click(QWidget* w, const QString& text, int line) { spin(70); if (auto* b = named(w, text); b && b->isEnabled()) b->click(); else { ++bad; printf("line %d: no button %s\n", line, qPrintable(text)); } spin(30); }
#define CLICK(t) click(&w, t, __LINE__)
static bool shows(QWidget* w, const QString& part) { spin(70); for (QLabel* l : w->findChildren<QLabel*>()) if (l->isVisible() && l->text().contains(part)) return true; return false; }
static void picture(QWidget& w, const char* name) { if (const QString p = qEnvironmentVariable("NOX_PICTURES"); !p.isEmpty()) { spin(120); w.grab().save(p + "/" + name + ".png"); } }
static void type(Window& w, const QString& t) { w.field->setPlainText(t); QKeyEvent e(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier); QApplication::sendEvent(w.field, &e); }
static QString read(const QString& p) { QFile f(p); return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString(); }

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    const QString ws = qEnvironmentVariable("NOX_TEST_WORK");
    Core c;
    OK(c.set.server == qEnvironmentVariable("NOX_TEST_SERVER"));       // from the settings' file the test wrote
    Window w(c);
    w.resize(1200, 760);
    w.show();
    OK(until([&] { return !c.looking && c.looked; }));
    {   // the shell writes the letters' sizes scaled already: they are not scaled again
        apptheme::Theme t;
        t.uiScale = 150, t.fontNormal = 21, t.fontSmall = 18;
        Look k;
        k.from(t);
        OK(k.font.pixelSize() == 21 && k.small.pixelSize() == 18);
    }
    // before the first word: the cat, large, resting
    auto cats = w.findChildren<QWidget*>();
    QList<Cat*> cat;
    for (QWidget* x : cats) if (auto* k = dynamic_cast<Cat*>(x)) cat << k;
    OK(cat.size() == 2);
    auto big = [&] { for (Cat* k : cat) if (k->isVisible() && k->width() == 128) return true; return false; };
    OK(big());
    for (Cat* k : cat) OK(k->mood() == "idle");
    OK(!named(&w, "DESKTOP"));                                         // no desktop shell here, so nothing offers it
    OK(w.side->isVisible() && !w.largePane->isVisible());
    picture(w, "1-first");

    // a job in several steps; an edit waits for its click
    c.attachPath(ws + "/report/dates.txt");
    OK(until([&] { return named(&w, "dates.txt"); }));
    type(w, "The dates are a day off. Fix them.");
    OK(w.field->toPlainText().isEmpty());
    OK(until([&] { return !c.approvals.isEmpty(); }));
    OK(c.approvals.value(0).name == "edit");
    OK(shows(&w, "NOX wants to") && shows(&w, "edit report/dates.txt") && shows(&w, "− 11 May"));
    OK(read(ws + "/report/dates.txt").contains("11 May"));             // nothing is changed before it
    for (Cat* k : cat) OK(k->frame() == "glance");                     // the cat looks at what waits
    OK(!big());
    OK(c.shape.value("layers").toInt() == 28 && c.shape.value("mats").toArray().size() == 7);
    OK(!w.ticking.isActive());                                         // nothing is computed while it waits
    picture(w, "2-asks");
    // your next words wait in the field, they are not lost
    type(w, "and then the title");
    OK(w.field->toPlainText() == "and then the title");
    w.field->clear();
    CLICK("ONCE");
    OK(until([&] { return c.phase == "write" && c.rate > 0; }));
    OK(until([&] { return w.ticking.isActive(); }, 2000));             // now the matrices walk
    picture(w, "3-writes");
    w.cells[Matrices]->click();
    OK(w.largePane->isVisible() && !w.side->isVisible() && w.talkPane->isVisible());
    OK(w.minis[Tasks]->isVisible() && !w.minis[Matrices]->isVisible());
    const double before = w.big->d.walk;
    picture(w, "4-matrices");
    spin(400);
    OK(w.big->d.walk > before);
    OK(until([&] { return !c.busy; }));
    OK(read(ws + "/report/dates.txt").contains("12 May"));
    OK(shows(&w, "Done: the report"));
    OK(!w.ticking.isActive());                                         // still again
    int done = 0;
    for (const nox::Task& t : c.tasks) done += t.state == "done";
    OK(done >= 4);
    for (int i : {Tasks, Files, Flow}) { w.minis[i]->click(); OK(w.big->which == i); picture(w, QString("5-%1").arg(ui::title(i)).toLower().toUtf8()); }
    {   // a click on a file reads it in NOX: what changed in it, and its plain text; Esc goes back to the tree, then out
        w.show_(Files), spin(100);
        QString at;
        QPointF spot;
        for (const auto& f : w.big->d.places) if (f.second.endsWith("dates.txt")) at = f.second, spot = f.first.center();
        OK(!at.isEmpty());
        auto press = [&](const QPointF& p) { for (auto t : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) { QMouseEvent e(t, p, w.big->mapToGlobal(p), Qt::LeftButton, t == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier); QApplication::sendEvent(w.big, &e); } };
        press(spot), spin(100);
        OK(w.reader->isVisible() && !w.big->isVisible() && w.reader->changes->isChecked());
        OK(w.reader->page->toPlainText().contains("− ") && w.reader->page->toPlainText().contains("+ ") && w.reader->page->toPlainText().contains("12 May"));
        picture(w, "6a-changes");
        w.reader->text->click();
        OK(w.reader->page->toPlainText() == read(ws + "/report/dates.txt") && w.reader->page->isReadOnly());
        picture(w, "6b-text");
        // a command changes it: the page follows, and the tree counts it
        const QString old = read(ws + "/report/dates.txt");
        QFile f(ws + "/report/dates.txt");
        if (f.open(QIODevice::Append)) f.write("a line of a command's\n"), f.close();
        c.handle(QJsonDocument(QJsonObject{{"ev", "tool"}, {"id", "x1"}, {"name", "bash"}, {"state", "done"}}).toJson(QJsonDocument::Compact));
        OK(until([&] { return w.reader->page->toPlainText().contains("a line of a command's"); }, 3000));
        int plus = 0;
        for (const auto& t : c.files) if (t.path == at) plus = t.added;
        w.reader->changes->click();
        OK(plus > 0 && w.reader->page->toPlainText().count("\n+ ") + w.reader->page->toPlainText().startsWith("+ ") == plus);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) f.write(old.toUtf8()), f.close();
        OK(nox::changesBetween("a\nb\nc\n", "a\nx\nc\nd\n").size() == 5 && nox::changesBetween("", "").isEmpty() && nox::changesBetween("a\n", "a\n").size() == 1);
        QMetaObject::invokeMethod(w.findChildren<QShortcut*>().first(), "activated");      // Esc
        spin(60);
        OK(!w.reader->isVisible() && w.big->isVisible() && w.open == Files);
    }
    w.show_(Matrices);
    picture(w, "6-still");
    CLICK("MATRICES");                                                 // the open one closes
    OK(w.open == -1 && w.side->isVisible());

    // a question with answers to click, then one answered in words
    type(w, "Which report did I mean?");
    OK(until([&] { return !c.asks.isEmpty(); }));
    OK(shows(&w, "Which of the two?"));
    picture(w, "7-question");
    CLICK("the first");
    OK(until([&] { return !c.busy; }));
    OK(shows(&w, "The first it is"));

    // a refusal is kept to, and the journal has every answer
    type(w, "Run the tests");
    OK(until([&] { return !c.approvals.isEmpty(); }));
    OK(shows(&w, "run make test"));
    CLICK("DENY");
    OK(until([&] { return !c.busy; }));
    const QString journal = read(Core::journal());
    OK(journal.contains("allowed once · edit report/dates.txt") && journal.contains("refused · run make test"));

    // spoken: held, it listens; let go, the words stand in the field at the cursor and nothing is sent; Esc throws them away
    auto key = [&](QEvent::Type t, int k, Qt::KeyboardModifiers m) { QKeyEvent e(t, k, m); QApplication::sendEvent(w.field, &e); };
    const auto before_ = c.messages.size();
    w.field->setPlainText("First");
    w.field->moveCursor(QTextCursor::End);
    key(QEvent::KeyPress, Qt::Key_M, Qt::ControlModifier);
    OK(w.voice.state == nox::Voice::Listening);
    OK(until([&] { return w.voice.levels.size() > 14; }, 4000));
    OK(w.field->over->isVisible());
    picture(w, "7b-listens");
    key(QEvent::KeyPress, Qt::Key_X, Qt::NoModifier);                  // nothing is typed under it
    key(QEvent::KeyRelease, Qt::Key_M, Qt::ControlModifier);
    OK(until([&] { return w.field->toPlainText() == "First fix the title too."; }, 6000));
    OK(!w.field->over->isVisible() && c.messages.size() == before_ && !c.busy);
    picture(w, "7c-written");
    w.field->mic->grab();
    auto* mic = static_cast<QAbstractButton*>(w.field->mic);           // a short click leaves it listening, Enter ends it and sends nothing
    mic->click();
    OK(until([&] { return w.voice.levels.size() > 14; }, 4000));
    key(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    OK(until([&] { return w.field->toPlainText() == "First fix the title too. fix the title too."; }, 6000));
    OK(c.messages.size() == before_ && !c.busy);
    mic->click();
    OK(until([&] { return w.voice.levels.size() > 5; }, 4000));
    if (auto sh = w.findChildren<QShortcut*>(); true) for (auto* x : sh) if (x->key() == QKeySequence(Qt::Key_Escape)) emit x->activated();
    OK(!w.voice.on() && !w.field->over->isVisible() && w.field->toPlainText().endsWith("too. fix the title too."));
    w.resize(500, 640);                                                // narrow, two lines in the field
    mic->click();
    OK(until([&] { return w.voice.levels.size() > 14; }, 4000));
    picture(w, "7d-narrow");
    w.voice.drop();
    { QFile f(qEnvironmentVariable("MIC")); OK(f.open(QIODevice::WriteOnly)); f.write("quiet"); }
    mic->click();
    spin(700);
    w.voice.done();
    OK(until([&] { return w.voice.trouble.contains("silence"); }, 4000));
    OK(w.field->over->isVisible());                                    // why there are no words, until it is clicked
    picture(w, "7e-silence");
    w.resize(1200, 760);
    { QMouseEvent e(QEvent::MouseButtonRelease, QPointF(5, 5), QPointF(5, 5), Qt::LeftButton, Qt::NoButton, Qt::NoModifier); QApplication::sendEvent(w.field->over, &e); }
    OK(!w.field->over->isVisible());
    w.field->clear();

    // the levels go round and are kept; a new conversation is empty and the cat is large again
    CLICK("FILES: ask");
    OK(c.set.write == "allow");
    CLICK("FILES: allow");
    CLICK("FILES: never");
    OK(c.set.write == "ask");
    CLICK("NEW");
    spin(100);
    OK(c.messages.isEmpty() && c.files.isEmpty() && big());
    CLICK("CODE");
    OK(c.set.mode == "code");
    { Settings again; again.load(); OK(again.mode == "code"); }

    // three screens before anything may leave; each answers only for itself, and any of them cancels
    c.beginOverride();
    spin(80);
    OK(w.pages->currentIndex() == 1 && shows(&w, "There is no cloud."));
    c.confirmOverride(3);
    OK(!c.external && c.overrideStep == 1);
    CLICK("I understand");
    OK(shows(&w, "Your data leaves your machine."));
    picture(w, "8-leaves");
    CLICK("STAY LOCAL");
    spin(80);
    OK(!c.external && w.pages->currentIndex() == 0);

    // narrow: the conversation alone, its work one click away; no part cut off
    w.resize(500, 640);
    spin(120);
    OK(w.width() <= 520);
    OK(!w.side->isVisible() && named(&w, "WORK"));
    picture(w, "9-narrow");
    CLICK("WORK");
    OK(w.largePane->isVisible() && !w.talkPane->isVisible());
    picture(w, "10-narrow-work");
    CLICK("TALK");
    OK(w.talkPane->isVisible());
    // models kept where nobody would look: a folder is pointed at, then a file; one with no model in it is not kept
    {
        const QString there = QDir::homePath() + "/elsewhere/models";
        QDir().mkpath(there + "/deep"), QDir().mkpath(ws + "/../empty");
        for (const char* n : {"/deep/one.gguf", "/two.gguf", "/two-mmproj.gguf", "/../three.gguf"}) { QFile f(there + n); OK(f.open(QIODevice::WriteOnly)); f.write("GGUF"); }
        auto names = [&] { QStringList l; for (const auto& m : c.modelFiles) l << m.name; return l.join(' '); };
        auto looked = [&] { return until([&] { return !c.looking && c.pointedAt.isEmpty(); }); };
        c.pointAt(there);
        OK(looked() && names() == "one two" && c.set.modelDirs == "~/elsewhere/models");
        c.pointAt(there);                                              // twice is once
        OK(looked() && c.set.modelDirs == "~/elsewhere/models");
        c.pointAt(QDir::homePath() + "/elsewhere/three.gguf");
        OK(looked() && names() == "one three two");
        c.pointAt(ws + "/../empty");
        OK(looked() && c.messages.last().role == "error" && c.set.modelDirs == "~/elsewhere/models:~/elsewhere/three.gguf");
        c.pointAt(QString());                                          // the choosing was cancelled
        OK(c.pointedAt.isEmpty());
        { Settings again; again.load(); OK(again.modelDirs == c.set.modelDirs); }
        QMenu* m = w.modelMenu();
        QStringList can;
        for (QAction* a : m->actions()) if (a->isEnabled()) can << a->text();
        OK(can.join('|').contains("Add a folder with models...|Add a model file..."));
        if (const QString p = qEnvironmentVariable("NOX_PICTURES"); !p.isEmpty()) {
            m->popup({0, 0}), spin(150), m->grab().save(p + "/11-menu.png"), m->hide();
            SettingsDialog d(c.set, &w);
            d.show(), spin(150), d.grab().save(p + "/12-settings.png");
        } else delete m;
    }
    {   // a looped model: the model menu offers its context and its passes per token; picked, they are kept
        const QString dory = ws + "/dory.gguf";
        QByteArray h("GGUF");
        auto u32 = [&](quint32 v) { h.append(reinterpret_cast<const char*>(&v), 4); };
        auto u64 = [&](quint64 v) { h.append(reinterpret_cast<const char*>(&v), 8); };
        auto text = [&](const QByteArray& t) { u64(t.size()); h.append(t); };
        auto num = [&](const QByteArray& k, quint32 v) { text(k), u32(4), u32(v); };
        u32(3), u64(0), u64(5);
        text("general.architecture"), u32(8), text("dory2");
        num("dory2.context_length", 65536), num("dory2.num_loops", 4), num("dory2.loop_conditioning.max_loops", 4);
        text("dory2.recurrent_kv_cache_mode"), u32(8), text("per_loop");
        { QFile f(dory); OK(f.open(QIODevice::WriteOnly)); f.write(h); }
        const gguf::Facts facts = gguf::facts(dory);
        OK(facts.arch == "dory2" && facts.ctx == 65536 && facts.loops == 4 && facts.maxLoops == 4 && facts.loopMode == "per_loop");
        c.set.modelFile = dory;
        const QString server = c.llamaServer;
        if (c.llamaServer.isEmpty()) c.llamaServer = "/bin/true";             // the menu shows them when a llama-server is there
        QMenu* m = w.modelMenu();
        QMenu *ctx = nullptr, *loops = nullptr;
        for (QAction* a : m->actions()) if (a->menu()) { if (a->text().startsWith("Context")) ctx = a->menu(); if (a->text().startsWith("Passes per token")) loops = a->menu(); }
        OK(ctx && loops);
        if (ctx && loops) {
            QStringList sizes, passes;
            for (QAction* a : ctx->actions()) sizes << a->text();
            for (QAction* a : loops->actions()) passes << a->text();
            OK(sizes.contains("64k") && !sizes.contains("128k") && sizes.contains("the model was trained for 64k"));
            OK(passes.size() == 8 && passes.first() == "As in the file (4)");
            for (QAction* a : loops->actions()) if (a->text().startsWith("4, one attention cache")) a->trigger();
            for (QAction* a : ctx->actions()) if (a->text() == "50k") a->trigger();
            OK(c.set.loops == 4 && c.set.lastLoop && c.set.ctx == 51200);
            Settings again;
            again.load();
            OK(again.loops == 4 && again.lastLoop && again.ctx == 51200);
            const QStringList args = c.serverArgsFor(dory);
            OK(args.contains("51200") && args.contains("dory2.num_loops=int:4,dory2.recurrent_kv_cache_mode=str:last_loop"));
            c.pickLoops(0, false), c.pickCtx(0);
            OK(!c.serverArgsFor(dory).join(' ').contains("num_loops") && c.set.ctx == 0);
        }
        delete m;
        c.llamaServer = server;
    }
    {   // the end stays in sight while it is written; the smallest step up lets go of it, the very end takes hold again
        auto say = [&](const QJsonObject& e) { c.handle(QJsonDocument(e).toJson(QJsonDocument::Compact)); spin(120); };
        QString lots;
        for (int i = 0; i < 80; ++i) lots += QString("line %1 of a long answer\n").arg(i);
        say({{"ev", "request"}});
        say({{"ev", "text"}, {"kind", "assistant"}, {"delta", lots}});
        QScrollBar* bar = nullptr;
        for (QScrollArea* a : w.findChildren<QScrollArea*>())
            if (a->isVisible() && a->verticalScrollBar()->maximum() > 0 && (!bar || a->verticalScrollBar()->maximum() > bar->maximum())) bar = a->verticalScrollBar();
        OK(bar && bar->value() == bar->maximum());
        if (bar) {
            auto more = [&] { say({{"ev", "text"}, {"kind", "assistant"}, {"delta", "and a few more words\n"}}); };
            more();
            OK(bar->value() == bar->maximum());
            bar->setValue(bar->value() - 5);                           // a touchpad's small step
            const int at = bar->value();
            more(), more(), more();
            OK(bar->value() == at && bar->maximum() > at + 20);
            bar->setValue(bar->maximum());
            more();
            OK(bar->value() == bar->maximum());
        }
    }
    {   // a message that comes whole, in one piece, is as high as its words need at the width it has, no higher
        const QString text = QStringLiteral("The check passes now, so the next step is to compile it with every warning on and to run it once. ").repeated(6);
        for (int i = 0; i < 6; ++i)
            for (const char* kind : {"reasoning", "assistant"}) {
                c.handle(QJsonDocument(QJsonObject{{"ev", "request"}}).toJson(QJsonDocument::Compact));
                c.handle(QJsonDocument(QJsonObject{{"ev", "text"}, {"kind", kind}, {"delta", text + QString::number(i)}}).toJson(QJsonDocument::Compact));
            }
        spin(200);
        int seen = 0;
        for (QLabel* l : w.findChildren<QLabel*>()) if (l->isVisible() && l->text().startsWith("The check passes now, so")) {
            ++seen;
            const int needs = l->fontMetrics().boundingRect(QRect(0, 0, l->width(), 100000), Qt::TextWordWrap, l->text()).height();
            if (l->height() > needs + 12) { ++bad; printf("line %d: %d high, %d would do\n", __LINE__, l->height(), needs); break; }
        }
        OK(seen == 12);
        for (QScrollArea* a : w.findChildren<QScrollArea*>()) if (a->isVisible() && a->widget()->findChildren<QLabel*>().size() >= 12) {      // and nothing empty under the last
            int end = 0;
            for (QLabel* l : a->widget()->findChildren<QLabel*>()) end = std::max(end, l->mapTo(a->widget(), QPoint(0, l->height())).y());
            const int inside = a->widget()->height(), view = a->viewport()->height();
            if (inside > std::max(view, end + 20)) { ++bad; printf("line %d: %d high, the words end at %d\n", __LINE__, inside, end); }
        }
        picture(w, "whole-messages");
    }
    printf(bad ? "%d wrong\n" : "all right\n", bad);
    return bad ? 1 : 0;
}
