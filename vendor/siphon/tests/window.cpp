// SIPHON's window used the way a person does, off the screen, with stand-ins for the downloaders (test_window.py gives them).
#include "../src/window.hpp"
#include <cstdio>
using namespace ui;
static int bad = 0;
#define OK(a) do { if (!(a)) { ++bad; printf("line %d: %s\n", __LINE__, #a); } } while (0)
static void spin(int ms = 40) { QEventLoop l; QTimer::singleShot(ms, &l, &QEventLoop::quit); l.exec(); }
template <class F> static bool until(F f, int ms = 8000) { for (int i = 0; i < ms / 20; ++i) { if (f()) return true; spin(20); } return false; }
static void picture(QWidget& w, const char* n) { if (const QString p = qEnvironmentVariable("SIPHON_PICTURES"); !p.isEmpty()) { spin(80); w.grab().save(p + "/" + n + ".png"); } }
static void key(QWidget* w, int k, Qt::KeyboardModifiers m = Qt::NoModifier) { QKeyEvent e(QEvent::KeyPress, k, m); QApplication::sendEvent(w, &e); }
static void mouse(QWidget* w, QEvent::Type t, QPointF at) { QMouseEvent e(t, at, w->mapToGlobal(at), Qt::LeftButton, t == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier); QApplication::sendEvent(w, &e); }
static void drag(QWidget* w, QPointF a, QPointF b) { mouse(w, QEvent::MouseButtonPress, a); mouse(w, QEvent::MouseMove, (a + b) / 2); mouse(w, QEvent::MouseMove, b); mouse(w, QEvent::MouseButtonRelease, b); }

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    Core c;
    Window w(c);
    w.show();
    spin();
    OK(w.none->isVisible() && !w.axis->isVisible() && w.from->isVisible());
    OK(!w.submit());                                                  // nothing pasted, nothing happens
    picture(w, "1-empty");

    // a recording: its site says how long it is, the drawing comes
    w.prepare("https://site.org/lecture?t=90");
    OK(w.offered->isVisible() && w.offered->text() == "The link's 01:30");
    OK(until([&] { return w.axis->isVisible(); }));
    OK(w.axis->length() == 4360000 && w.axis->whole() && w.from->text().isEmpty());
    const double wide = w.axis->width();
    drag(w.axis, w.axis->end(0), QPointF(wide / 4, w.axis->end(0).y()));
    OK(std::abs(w.axis->from() - 1090000) < 9000 && w.from->text() == rules::clock(w.axis->from()) && w.to->text().isEmpty());
    drag(w.axis, w.axis->end(1), QPointF(wide / 2, w.axis->end(1).y()));
    OK(std::abs(w.axis->to() - 2180000) < 9000 && w.to->text() == rules::clock(w.axis->to()));
    OK(!w.offered->isVisible());
    picture(w, "2-part");
    const qint64 long_ = w.axis->to() - w.axis->from();
    drag(w.axis, (w.axis->end(0) + w.axis->end(1)) / 2, QPointF(wide * 3, 40));      // the middle moves both, and stops at the end
    OK(w.axis->to() == w.axis->length() && w.axis->to() - w.axis->from() == long_);
    drag(w.axis, w.axis->end(0), QPointF(wide * 3, 40));              // the ends never pass each other
    OK(w.axis->from() < w.axis->to());
    w.from->setText("1:30"), w.to->setText("2:45");                   // typed: the drawing follows
    OK(w.axis->from() == 90000 && w.axis->to() == 165000);
    w.axis->setFocus();
    key(w.axis, Qt::Key_Right);
    OK(w.from->text() == "01:31");
    key(w.axis, Qt::Key_Tab);
    key(w.axis, Qt::Key_Left, Qt::ShiftModifier);
    OK(w.to->text() == "02:35");
    picture(w, "3-close");
    w.from->setText("5:00");                                          // the end is before it
    OK(w.word->isVisible() && w.word->text() == "End must be after start" && !w.submit() && c.jobs.empty());
    w.from->setText("2:00:00"), w.to->clear();
    OK(w.word->text() == "The recording ends before that" && !w.submit());
    w.modes->button(3)->click();                                      // as a file: no parts
    OK(!w.axis->isVisible() && !w.from->isVisible() && !w.word->isVisible());
    w.modes->button(0)->click();
    OK(w.axis->isVisible());
    w.from->setText("1:30"), w.to->setText("2:45");
    key(w.link, Qt::Key_Return);
    OK(c.jobs.size() == 1 && c.jobs[0]->part.label == "01:30 – 02:45");
    OK(w.link->text().isEmpty() && w.from->text().isEmpty() && !w.axis->isVisible());

    // an answer for a link that is no longer there changes nothing; a plain file is not asked about
    w.prepare("https://site.org/lecture2");
    w.prepare("https://site.org/image.iso");
    spin(900);
    OK(!w.axis->isVisible() && !w.from->isVisible());
    OK(w.submit());
    w.prepare("not a link");
    OK(!w.submit() && w.word->isVisible());
    picture(w, "4-wrong");
    key(&w, Qt::Key_Escape);
    w.link->clear();
    OK(!w.word->isVisible());

    // rows: one that runs, one that fails, one done, one very long
    c.add("https://site.org/slow"), c.add("https://site.org/bad.zip");
    c.report({{"key", "dragnet:1"}, {"title", "A very long name that goes on and on, far past the end of any window that a person would have open.pdf"}, {"url", "https://a/b"}, {"pct", 0.5}, {"size", "12 MB"}, {"status", "running"}});
    auto rows = [&] { QMap<int, Row*> m; for (QWidget* x : w.findChildren<QWidget*>()) if (auto* r = dynamic_cast<Row*>(x); r && r->isVisible()) m[r->id] = r; return m; };
    OK(until([&] { return c.byId(1)->status == "done" && c.byId(3)->pct > 0 && c.byId(4)->status == "failed"; }));
    spin(150);
    auto r = rows();
    OK(r.size() == 5 && r[5]->y() < r[1]->y());
    OK(r[1]->words() == "done" && r[4]->words() == "gone" && r[3]->words() == "40%   1MiB/s   9MiB   00:09 left");
    OK(!r[5]->act->isVisible() && r[3]->act->text() == "×" && r[4]->act->text() == "↻");
    picture(w, "5-rows");
    const int tall = r[1]->height();
    w.resize(1, 1);
    spin();
    OK(r[1]->height() == tall && w.to->geometry().right() < w.width() && w.start->x() > w.modes->button(3)->geometry().right());
    for (QAbstractButton* b : w.modes->buttons()) OK(b->width() >= b->sizeHint().width());
    picture(w, "6-narrow");
    r[3]->act->click();
    OK(until([&] { return c.byId(3)->status == "cancelled"; }));
    spin(150);
    r = rows();
    OK(r[3]->words() == "stopped" && r[3]->act->text() == "↻");
    key(r[4], Qt::Key_Delete);
    OK(!c.byId(4));
    OK(w.clear->isVisible());
    w.clear->click();
    spin(150);
    OK(rows().size() == 1);

    // what a browser writes into the same folder is told of
    QDir().mkpath(c.set.folder());
    { QFile f(c.set.folder() + "/film.mkv.crdownload"); OK(f.open(QIODevice::WriteOnly)); f.write("12345"); }
    OK(until([&] { return w.others->isVisible(); }));
    OK(w.others->text().contains("film.mkv  5 byte"));

    // no yt-dlp: no parts, and it says why
    c.has = {"curl"};
    w.hide(), w.show();
    OK(!w.modes->button(2)->isEnabled() && w.modes->button(2)->toolTip() == "Needs yt-dlp");
    printf("%s\n", bad ? "bad" : "good");
    return bad ? 1 : 0;
}
