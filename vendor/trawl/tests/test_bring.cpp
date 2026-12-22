// test_bring.cpp — bookmarks and history out of other browsers. The browsers are feigned: their files are made here, in
// the test's own home, and stay open and locked as a running browser's are. Run by test_window.sh.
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
static QSqlDatabase made(const QString& path, const QStringList& sql) {
    QDir().mkpath(QFileInfo(path).path());
    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", path);
    db.setDatabaseName(path);
    db.open();
    for (const QString& s : sql) { QSqlQuery q(db); if (!q.exec(s)) check(false, "the test's own database", q.lastError().text()); }
    return db;
}

int main(int argc, char** argv) {
    HomeScheme::declare();
    QApplication app(argc, argv);
    app.setApplicationName(APP);
    T = apptheme::load();
    app.setStyleSheet(sheet());
    const QString home = QDir::homePath(), fox = home + "/.mozilla/firefox/ab12cd34.default-release", chrome = configDir().chopped(int(strlen(APP))) + "chromium";
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    check(home != QString::fromLocal8Bit(qgetenv("REAL_HOME")) && bring::sources().isEmpty(), "in a home of its own, where there is no browser yet");

    // ---- Firefox: folders, a tag, a bookmark that is a script; the last page only in the log, the file held by its owner
    auto* running = new QSqlDatabase(made(fox + "/places.sqlite", {"PRAGMA journal_mode=WAL", "PRAGMA wal_autocheckpoint=0",
        "CREATE TABLE moz_places(id INTEGER PRIMARY KEY, url TEXT, title TEXT, visit_count INTEGER, hidden INTEGER, last_visit_date INTEGER)",
        "CREATE TABLE moz_bookmarks(id INTEGER PRIMARY KEY, type INTEGER, fk INTEGER, parent INTEGER, position INTEGER, title TEXT, guid TEXT)",
        QString("INSERT INTO moz_places VALUES(1,'https://hare.example/','Hare',40,0,%1),(2,'https://hare.example/a%20b?q=%C4%85','',2,0,%2),(3,'javascript:alert(1)','x',0,0,NULL),"
                "(4,'https://frame.example/','in a frame',3,1,%1),(5,'https://never.example/','kept, never seen',0,0,NULL)").arg((now - 60) * 1000000).arg((now - 86400 * 30) * 1000000),
        "INSERT INTO moz_bookmarks VALUES(1,2,NULL,0,0,'','root________'),(2,2,NULL,1,1,'menu','menu________'),(4,2,NULL,1,3,'tags','tags________'),(5,2,NULL,2,0,'burrow','f1'),(6,2,NULL,4,0,'animals','t1'),"
        "(10,1,1,2,1,'The hare','b1'),(11,1,2,5,0,NULL,'b2'),(12,1,3,2,2,'a script','b3'),(13,1,5,5,1,'Never\nseen','b4'),(14,1,1,6,0,NULL,'b5')"}));
    { QSqlQuery q(*running); q.exec("PRAGMA locking_mode=EXCLUSIVE"); q.exec("BEGIN EXCLUSIVE"); q.exec(QString("INSERT INTO moz_places VALUES(9,'https://late.example/','Late',1,0,%1)").arg(now * 1000000)); q.exec("COMMIT"); }
    check(QFileInfo(fox + "/places.sqlite-wal").size() > 0, "the feigned Firefox has a log not yet written into its file");
    const QByteArray before = bytes(fox + "/places.sqlite"), log = bytes(fox + "/places.sqlite-wal");

    // ---- Chromium: two profiles, folders in folders
    writeText(chrome + "/Default/Bookmarks", R"({"roots":{"bookmark_bar":{"type":"folder","children":[{"type":"url","name":"Hare again","url":"https://hare.example/"},{"type":"folder","name":"in","children":[{"type":"url","name":"Deep","url":"https://deep.example/x"}]}]},"other":{"type":"folder","children":[{"type":"url","name":"ext","url":"chrome://extensions/"}]},"synced":{"type":"folder","children":[]}}})");
    { QSqlDatabase db = made(chrome + "/Default/History", {"CREATE TABLE urls(id INTEGER PRIMARY KEY, url TEXT, title TEXT, visit_count INTEGER, last_visit_time INTEGER, hidden INTEGER)",
        QString("INSERT INTO urls VALUES(1,'https://hare.example/','Hare',7,%1,0),(2,'https://deep.example/x','Deep',3,%2,0),(3,'https://ad.example/','ad',9,%1,1)").arg((now - 5 + 11644473600LL) * 1000000).arg((now - 7200 + 11644473600LL) * 1000000)}); db.close(); }
    writeText(chrome + "/Profile 1/Bookmarks", "not json");
    writeText(home + "/.zen/broken.Default/places.sqlite", "this is no database, whatever it is called; it is only as long as one that might be");

    QStringList names;
    auto found = bring::sources();
    for (auto& s : found) names << s.name + "/" + s.profile;
    check(names == QStringList{"Firefox/default-release", "Zen/Default", "Chromium/", "Chromium/Profile 1"}, "every browser and profile is found", names.join(", "));
    if (bad) return 1;

    bring::Found f = bring::read(found[0]);
    check(f.missed.isEmpty() && said(f.marks) == "https://hare.example/ = The hare | javascript:alert(1) = a script | https://hare.example/a%20b?q=%C4%85 =  | https://never.example/ = Never\nseen", "Firefox's bookmarks, without its tags", said(f.marks));
    QStringList urls;
    for (auto& v : f.pages) urls << v.url;
    check(urls == QStringList{"https://late.example/", "https://hare.example/", "https://hare.example/a%20b?q=%C4%85"}, "its history, with what is only in the log, without frames", urls.join(", "));
    check(f.pages.value(1).visits == 40 && f.pages.value(1).last == now - 60, "how often and when");
    check(bytes(fox + "/places.sqlite") == before && bytes(fox + "/places.sqlite-wal") == log, "its files are as they were");

    History h;
    h.pages["https://hare.example/"] = {"https://hare.example/", "my own title", 3, now - 900};
    saveBookmarks({{"https://mine.example/", "Mine"}, {"https://never.example/", "I named it"}});
    bring::Sum n = bring::keep(f, h);
    check(n.marks == 2 && n.had == 2 && said(loadBookmarks()) == "https://mine.example/ = Mine | https://never.example/ = I named it | https://hare.example/ = The hare | https://hare.example/a b?q=ą = https://hare.example/a b?q=ą",
          "they come after one's own, which stay; no script; an address with a space is read back whole", QString::number(n.marks) + ": " + said(loadBookmarks()));
    Visit v = h.pages.value("https://hare.example/");
    check(n.pages == 2 && h.pages.size() == 3 && v.title == "my own title" && v.visits == 40 && v.last == now - 60, "a page known here is not doubled", QString("%1 %2 %3").arg(n.pages).arg(h.pages.size()).arg(v.visits));
    n = bring::keep(bring::read(found[0]), h);
    check(n.marks == 0 && n.pages == 0 && n.had == 6 && h.pages.value("https://hare.example/").visits == 40 && loadBookmarks().size() == 4, "asked for twice, nothing is there twice");

    f = bring::read(found[2]);
    check(f.missed.isEmpty() && said(f.marks).startsWith("https://hare.example/ = Hare again | https://deep.example/x = Deep") && f.pages.size() == 2 && f.pages[0].last == now - 5, "Chromium's, folders in folders, by its own clock", said(f.marks));
    n = bring::keep(f, h);
    check(n.marks == 1 && n.pages == 1 && !said(loadBookmarks()).contains("chrome://"), "only what is new, and only pages of the web");
    check(bring::read(found[1]).missed == QStringList{"bookmarks", "history"} && bring::read(found[3]).missed == QStringList{"bookmarks"}, "a file that is no such thing is said to be unreadable");

    // ---- a full history: one's own pages stay
    History full;
    for (int i = 0; i < bring::ROOM - 1; i++) full.pages[QString("https://own.example/%1").arg(i)] = {QString("https://own.example/%1").arg(i), "", 1, now - 86400 * 300};
    n = bring::keep(f, full);
    check(full.pages.size() == bring::ROOM && n.pages == 1 && full.pages.contains("https://own.example/0") && full.pages.contains("https://hare.example/"), "a full history takes the best that still fit, and drops nothing");

    // ---- bookmarks.html
    Marks odd{{"https://a.example/?x=1&y=\"2\"", "A & B <b>\"quoted\"</b>"}, {"https://a.example/b c", "zażółć"}};
    Marks back = bring::fromHtml(bring::toHtml(odd));
    check(back.size() == 2 && back[0].second == odd[0].second && back[1].second == odd[1].second && bring::address(back[0].first) == bring::address(odd[0].first) && bring::address(back[1].first) == odd[1].first, "bookmarks.html there and back", said(back));
    back = bring::fromHtml("<DL><p><DT><H3>f</H3><DL><p><DT><A ADD_DATE=\"1\" HREF=\"https://x.example/?a=1&amp;b=2\" ICON=\"data:image/png;base64,AA==\">Caf&eacute;\n&#39;x&#39;</A><DT><a href=\"place:sort=8\">Recent</a></DL></DL>");
    check(back.size() == 2 && back[0].first == "https://x.example/?a=1&b=2" && back[0].second == "Café 'x'", "one that Firefox wrote", said(back));

    // ---- in the window
    {
        saveBookmarks({});
        Browser b;
        b.selftest = true;
        auto* w = new Window(&b, false);
        w->resize(1100, 700);
        w->show();
        Tab* start = w->newTab(QUrl(HOME_URL));
        auto page = [start] {
            auto got = std::make_shared<QString>();
            start->view->page()->runJavaScript("document.body.innerText + ' ' + [...document.images].map(i => i.alt).join(' ')", [got](const QVariant& s) { *got = s.toString() + " "; });
            for (int i = 0; i < 200 && got->isEmpty(); i++) QTest::qWait(20);
            return *got;
        };
        for (int i = 0; i < 100 && !page().contains("no bookmarks yet"); i++) QTest::qWait(50);
        check(page().contains("no bookmarks yet"), "the start page has none", page());
        w->openDrawer("bookmarks");
        auto row = [&](const QString& text) -> Row { for (auto& r : w->drawerRows->rows) if (r.text == text) return r; return {}; };
        auto all = [&] { QStringList s; for (auto& r : w->drawerRows->rows) s << r.text + (r.dim.isEmpty() ? "" : " (" + r.dim + ")"); return s.join(" | "); };
        Row way = row("bring them over from another browser");
        check(bool(way.run), "with no bookmarks the way to them is shown", all());
        if (way.run) way.run();
        check(all() == "bookmarks and history of | Firefox (default-release) | Zen (Default) | Chromium | Chromium (Profile 1) | a file of bookmarks | bring over a bookmarks.html… | write yours to one… (every browser reads it)", "the page of it", all());
        if (qEnvironmentVariableIsSet("SHOTS")) { QTest::qWait(400); w->grab().save(qEnvironmentVariable("SHOTS") + "/bring.png"); }
        Row one = row("Firefox");
        if (!one.acts.empty()) one.acts[0].run();
        check(w->toast->text() == "Firefox: 3 bookmarks and 3 pages of history came" && b.history.pages.size() == 3 && loadBookmarks().size() == 3, "a press brings them", w->toast->text());
        for (int i = 0; i < 100 && !page().contains("The hare"); i++) QTest::qWait(50);
        check(page().contains("The hare") && !page().contains("no bookmarks yet"), "and the start page shows them", page());
        if (qEnvironmentVariableIsSet("SHOTS")) { QTest::qWait(400); w->grab().save(qEnvironmentVariable("SHOTS") + "/bring-done.png"); }
        if (!one.acts.empty()) one.acts[0].run();
        check(w->toast->text() == "Firefox: nothing new, 6 were here already", "a second one says so", w->toast->text());
        Row broken = row("Zen");
        if (!broken.acts.empty()) broken.acts[0].run();
        check(w->toast->text() == "Zen: its bookmarks and history could not be read", "and one that cannot be read", w->toast->text());
        // the two dialogs, answered as a hand would
        auto withFile = [](const QString& path, std::function<void()> run) {
            bool answered = false;
            QTimer t;
            QObject::connect(&t, &QTimer::timeout, [&] {
                for (QWidget* top : QApplication::topLevelWidgets())
                    if (auto* d = qobject_cast<QFileDialog*>(top); d && d->isVisible()) { t.stop(); answered = true; d->findChild<QLineEdit*>("fileNameEdit")->setText(path); QMetaObject::invokeMethod(d, "accept"); }
            });
            t.start(50);
            if (run) run();
            return answered;
        };
        const Marks had = loadBookmarks();
        check(withFile(home + "/mine.html", row("write yours to one…").run) && w->toast->text() == "3 bookmarks written" && bring::fromHtml(readText(home + "/mine.html")).size() == 3, "one's own are written to a file", w->toast->text());
        saveBookmarks({had[0]});
        check(withFile(home + "/mine.html", row("bring over a bookmarks.html…").run) && w->toast->text() == "mine.html: 2 bookmarks came, 1 were here already" && said(loadBookmarks()) == said(had), "and come back from it", w->toast->text() + " " + said(loadBookmarks()));
        w->openDrawer("settings");
        check(bool(row("bring bookmarks and history over").run), "it is in the settings too");
        while (!Window::all.isEmpty()) delete Window::all.last();
    }
    check(History().pages.isEmpty() && readJson(History::file()).size() == 3, "what came is written down");
    delete running;
    puts(bad ? "TRAWL'S BRINGING OVER FAILED" : "TRAWL's bringing over passed");
    return bad ? 1 : 0;
}
