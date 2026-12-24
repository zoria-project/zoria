// The window used as a person uses it, off the screen; says "good", or what was not as expected.
#include "../src/window.hpp"

#include <QTest>

static int bad = 0;
#define IS(what) do { if (!(what)) { ++bad; fprintf(stderr, "%d: %s\n", __LINE__, #what); } } while (0)
template <class F> static bool soon(F f, int ms = 6000) { return QTest::qWaitFor(f, ms); }

int main(int argc, char** argv) {
    if (argc > 1) return 3;                                           // never a second one of these
    QApplication app(argc, argv);
    app.setApplicationName("scrim");
    ui::Window w;
    w.show(), w.activateWindow();
    IS(QTest::qWaitForWindowActive(&w));                              // S is a shortcut: it needs the window in front
    auto picture = [&](const char* name) { if (const QString d = qEnvironmentVariable("SCRIM_PICTURES"); !d.isEmpty()) QTest::qWait(500), w.grab().save(d + "/" + name + ".png"); };
    auto row = [&](const char* k) -> ui::Row* { for (auto* r : w.rows) if (r->property("key").toString() == k) return r; qFatal("no such row"); };
    auto flip = [&](ui::Row* r) { QTest::mouseClick(r, Qt::LeftButton, {}, QPoint(r->width() - ui::px(20), r->height() / 2)); };
    auto text = [&](const char* n) { return w.findChild<QLabel*>(n)->text(); };

    // what is here: the scenes and the folder's pictures; the net was not asked
    IS(w.shelf.all.size() == 3 + 2 + 1);
    IS(!w.chosen.id.isEmpty() && w.go->isEnabled());
    picture("1-everything");
    QTest::mouseClick(row("zoria"), Qt::LeftButton);                   // ZORIA's set, installed beside
    IS(w.shelf.all.size() == 1 && w.shelf.all[0].title == "Vesper rose" && w.shelf.all[0].preset == "VESPER");
    QTest::mouseClick(row("living"), Qt::LeftButton);
    IS(w.shelf.all.size() == 3 && row("living")->chosen && !row("all")->chosen);
    const int town = w.shelf.find(w.shelf.all[0].id);
    w.choose(town);
    IS(w.preview->moving() && text("title") == "Low town" && text("facts").contains("for GHOST"));
    picture("2-living");

    // put it up: remembered, and marked
    QTest::keyClick(w.grid, Qt::Key_Return);
    IS(w.shown == w.chosen.scene && text("said") == "It is up." && w.go->text() == "It is up");
    { QFile f(place::now()); IS(f.open(QIODevice::ReadOnly) && QString::fromUtf8(f.readAll()).trimmed() == w.shown); }

    // keep it, look at the kept, let it go again
    QTest::keyClick(w.grid, Qt::Key_S);
    IS(w.set.kept == QStringList{w.chosen.scene} && w.keepIt->text() == "Kept ★");
    QTest::mouseClick(row("kept"), Qt::LeftButton);
    IS(w.shelf.all.size() == 1);
    QTest::mouseClick(w.keepIt, Qt::LeftButton);
    IS(w.shelf.all.isEmpty() && text("empty").contains("Nothing kept yet"));

    // a source that is off asks nothing and says so; its switch turns it on, and the pictures come
    QTest::mouseClick(row("wallhaven"), Qt::LeftButton, {}, QPoint(ui::px(60), 10));
    IS(w.shelf.all.isEmpty() && text("empty").contains("Wallhaven is off") && !w.search.busy());
    flip(row("wallhaven"));
    IS(w.set.on == QStringList{"wallhaven"} && row("wallhaven")->isChecked());
    IS(soon([&] { return w.shelf.all.size() >= 12; }));
    for (const auto& p : w.shelf.all) IS(p.full.scheme() == "https" && p.id != "wallhaven:w999");
    IS(w.go->text() == "Fetch and put it up" && text("facts").contains("Not stated"));
    picture("3-wallhaven");
    QTest::keyClick(w.grid, Qt::Key_S);
    IS(text("said").startsWith("Put it up first") && w.set.kept.isEmpty());

    // fetched, written with its author, and up
    QTest::mouseClick(w.go, Qt::LeftButton);
    IS(w.go->text() == "Stop");
    IS(soon([&] { return !w.fetching && w.shown.endsWith(".png"); }));
    IS(QFileInfo(w.shown).path() == w.set.folders[0] && QImage(w.shown).size() == QSize(1920, 1080));
    IS(place::object(place::pictures())[QFileInfo(w.shown).fileName()].toObject()["page"].toString().startsWith("https://wallhaven.cc/w/"));
    QTest::mouseClick(row("yours"), Qt::LeftButton);
    IS(w.shelf.all.size() == 3);

    // the others, each read as it answers
    auto open = [&](const char* k, int n) { if (!w.set.on.contains(k)) flip(row(k)); else QTest::mouseClick(row(k), Qt::LeftButton, {}, QPoint(ui::px(60), 10)); return soon([&] { return !w.search.busy() && w.shelf.all.size() == n; }); };
    IS(open("commons", 3));
    IS(w.shelf.all[0].title == "First ridge" && w.shelf.all[0].author == "Ada & Bob" && w.shelf.all[0].licence == "CC BY-SA 4.0");
    IS(w.shelf.all[2].title == "Huge" && w.shelf.all[2].full.toString().contains("/3840px-"));
    IS(open("nasa", 1) && w.shelf.all[0].full.toString() == "https://images-assets.nasa.gov/1~orig.jpg" && w.shelf.all[0].licence.contains("credit NASA"));
    IS(open("met", 1) && w.shelf.all[0].title == "Painting 7" && w.shelf.all[0].author == "A Painter, 1870");
    IS(open("wellcome", 1) && w.shelf.all[0].title == "Alembic 1");

    // words: the ones that are here, and all the sources that are on
    QTest::mouseClick(row("all"), Qt::LeftButton);
    w.find->setFocus(), QTest::keyClicks(w.find, "ridge"), QTest::keyClick(w.find, Qt::Key_Return);
    IS(soon([&] { return !w.search.busy() && w.shelf.all.size() > 15; }));
    picture("4-search");
    w.find->setText("busy"), QTest::keyClick(w.find, Qt::Key_Return);
    IS(soon([&] { return !w.search.busy(); }) && text("said").contains("too busy"));
    QTest::keyClick(w.find, Qt::Key_Escape);
    IS(w.find->text().isEmpty() && w.isVisible());

    // an address: https and a real picture only
    const QString was = w.shown;
    w.address("http://pictures.example/a.png"); IS(!w.fetching && text("said").contains("Only an https"));
    w.address("file:///etc/passwd"); IS(!w.fetching);
    for (const char* a : {"words.png", "tiny.png", "broken", "endless.png"}) { w.address(QString("https://pictures.example/") + a); IS(w.fetching); IS(soon([&] { return !w.fetching; })); IS(text("said").startsWith("It was not fetched") && w.shown == was); }
    w.address("https://pictures.example/a/..%2f..%2fHills.png");
    IS(soon([&] { return !w.fetching && w.shown != was; }) && QFileInfo(w.shown).path() == w.set.folders[0]);

    // when living ones rest, and how often there is another: written down
    for (auto* r : w.rests) IS(r->isChecked());
    QTest::mouseClick(w.rests[0], Qt::LeftButton);
    w.every->menu()->actions()[1]->trigger();
    const auto s = place::Settings::load();
    IS(!s.restBattery && s.restFull && s.every == "hour" && !s.due(s.changed + 10) && s.due(s.changed + 3601));

    // narrow: the right side gives way
    w.resize(780, 500), QTest::qWait(50);
    IS(!w.go->isVisible());
    puts(bad ? "bad" : "good");
    return bad ? 1 : 0;
}
