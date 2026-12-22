// test_bring.cpp — bookmarks out of Firefox. The Firefox is feigned: its profiles are made here, in the test's own home,
// and one stays open and locked as a running one's is. Run by test_window.sh.
#define main trawl_main
#include "../src/trawl.cpp"
#undef main

#include <QTest>

static int bad = 0;
static void check(bool good, const QString& what, const QString& got = {}) {
    printf("%s  %s%s\n", good ? "ok  " : "FAIL", qPrintable(what), good || got.isEmpty() ? "" : qPrintable("   (" + got + ")"));
    fflush(stdout);
    if (!good) bad++;
}
static QByteArray bytes(const QString& path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }
static QString said(const Marks& m) { QStringList s; for (auto& [u, t] : m) s << u + " = " + t; return s.join(" | "); }

int main(int argc, char** argv) {
    HomeScheme::declare();
    QApplication app(argc, argv);
    app.setApplicationName(APP);
    T = apptheme::load();
    app.setStyleSheet(sheet());
    const QString home = QDir::homePath(), fox = home + "/.mozilla/firefox/ab12cd34.default-release";
    check(home != QString::fromLocal8Bit(qgetenv("REAL_HOME")) && bring::firefox().isEmpty(), "in a home of its own, where there is no Firefox yet");
    if (bad) return 1;

    // folders, a tag, a script, one page kept twice; the last bookmark only in the log, the file held by its owner
    QDir().mkpath(fox);
    auto* running = new QSqlDatabase(QSqlDatabase::addDatabase("QSQLITE", "running"));
    running->setDatabaseName(fox + "/places.sqlite");
    running->open();
    for (const char* sql : {"PRAGMA journal_mode=WAL", "PRAGMA wal_autocheckpoint=0", "CREATE TABLE moz_places(id INTEGER PRIMARY KEY, url TEXT, title TEXT)",
             "CREATE TABLE moz_bookmarks(id INTEGER PRIMARY KEY, type INTEGER, fk INTEGER, parent INTEGER, position INTEGER, title TEXT, guid TEXT)",
             "INSERT INTO moz_places VALUES(1,'https://hare.example/','Hare'),(2,'https://hare.example/a%20b?q=%C4%85',''),(3,'javascript:alert(1)','x'),(4,'https://two.example/','Two'),(5,'https://late.example/','Late'),(6,'place:sort=8','Recent')",
             "INSERT INTO moz_bookmarks VALUES(1,2,NULL,0,0,'','root________'),(2,2,NULL,1,1,'menu','menu________'),(4,2,NULL,1,3,'tags','tags________'),(5,2,NULL,2,0,'burrow','f1'),(6,2,NULL,4,0,'animals','t1'),"
             "(10,1,1,2,1,'The hare','b1'),(11,1,2,5,0,NULL,'b2'),(12,1,3,2,2,'a script','b3'),(13,1,4,5,1,'Two\nlines','b4'),(14,1,1,6,0,NULL,'b5'),(15,1,6,2,3,'Recent','b6'),(16,1,1,5,2,'The hare, again','b7')",
             "PRAGMA locking_mode=EXCLUSIVE", "BEGIN EXCLUSIVE", "INSERT INTO moz_bookmarks VALUES(17,1,5,5,3,NULL,'b8')", "COMMIT"}) {
        QSqlQuery q(*running);
        if (!q.exec(sql)) check(false, "the test's own database", q.lastError().text());
    }
    check(QFileInfo(fox + "/places.sqlite-wal").size() > 0, "the feigned Firefox runs: a log not yet written into its file");
    const QByteArray before = bytes(fox + "/places.sqlite"), log = bytes(fox + "/places.sqlite-wal");
    const QStringList files = QDir(fox).entryList(QDir::Files);

    auto of = bring::firefox();
    check(of.size() == 1 && of[0].name == "default-release", "its profile is found");
    Marks found;
    check(bring::read(of.value(0).file, found) && found.size() == 7 && said(found).contains("https://late.example/ = Late"), "its bookmarks are read while it runs, the last one too, its tags are not", said(found));
    check(bytes(fox + "/places.sqlite") == before && bytes(fox + "/places.sqlite-wal") == log && QDir(fox).entryList(QDir::Files) == files, "its files are as they were");

    saveBookmarks({{"https://mine.example/", "Mine"}, {"https://two.example/", "I named it"}});
    bring::Sum n = bring::keep(found);
    check(n.came == 3 && n.had == 1, "three came, one was here", QString("%1 %2").arg(n.came).arg(n.had));
    const QString now = said(loadBookmarks());
    check(now == "https://mine.example/ = Mine | https://two.example/ = I named it | https://hare.example/ = The hare | https://hare.example/a b?q=ą = https://hare.example/a b?q=ą | https://late.example/ = Late",
          "after one's own, which stay; web pages only; an address with a space is read back whole", now);
    n = bring::keep(found);
    check(n.came == 0 && n.had == 4 && said(loadBookmarks()) == now, "asked for twice, nothing is there twice", QString("%1 %2").arg(n.came).arg(n.had));
    n = bring::keep({{"https://lines.example/", "one\ntwo\t three"}});
    check(n.came == 1 && loadBookmarks().last().second == "one two three", "a title is one line", loadBookmarks().last().second);

    {   // ---- in the window
        saveBookmarks({});
        Browser b;
        b.selftest = true;
        auto* w = new Window(&b, false);
        w->resize(1100, 700);
        w->show();
        Tab* start = w->newTab(QUrl(HOME_URL));
        auto shows = [start](const QString& words) {
            for (int i = 0; i < 100; i++) {
                auto got = std::make_shared<QString>();
                start->view->page()->toPlainText([got](const QString& s) { *got = s; });
                QTest::qWait(50);
                if (got->contains(words)) return true;
            }
            return false;
        };
        check(shows("no bookmarks yet"), "the start page has none");
        w->openDrawer("settings");
        std::function<void()> press;
        for (auto& r : w->drawerRows->rows) if (r.text == "bring them over from Firefox") press = r.run;
        check(bool(press), "it is in the settings");
        check(loadBookmarks().isEmpty(), "and nothing comes before it is pressed");
        if (press) press();
        check(w->toast->text() == "4 came from Firefox, 0 were here already", "a press brings them, and says how many", w->toast->text());
        check(shows("The hare"), "the start page shows them");
        if (qEnvironmentVariableIsSet("SHOTS")) { w->drawerRows->scrollToBottom(); QTest::qWait(400); w->grab().save(qEnvironmentVariable("SHOTS") + "/bring.png"); }
        if (press) press();
        check(w->toast->text() == "0 came from Firefox, 4 were here already", "a second press", w->toast->text());
        bool command = false;
        for (auto& c : w->commands) command |= c.name == QString("bring bookmarks over from Firefox");
        check(command, "it is among the commands");
        writeText(home + "/.mozilla/firefox/ef56.broken/places.sqlite", "this is no database, whatever it is called; it is only as long as one that might be");
        check(bring::firefox().size() == 2, "a second profile is found too");
        w->bringFrom(bring::firefox().value(1));
        check(w->toast->text() == "Firefox's bookmarks could not be read" && loadBookmarks().size() == 4, "one that cannot be read is said to be so", w->toast->text());
        while (!Window::all.isEmpty()) delete Window::all.last();
    }
    delete running;
    puts(bad ? "TRAWL'S BRINGING OVER FAILED" : "TRAWL's bringing over passed");
    return bad ? 1 : 0;
}
