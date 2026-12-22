// test_window.cpp — TRAWL's window driven from the inside, offscreen, against a web server of its own on this machine.
// Run by test_window.sh, which gives it folders of its own. With SHOTS=DIR it also leaves pictures of the window there.
#define main trawl_main
#include "../src/trawl.cpp"
#undef main

#include <signal.h>

#include <QElapsedTimer>
#include <QSslServer>
#include <QSslKey>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QTimeZone>
#include <QMessageBox>

static int bad = 0;
static void check(bool good, const QString& what, const QString& got = {}) {
    printf("%s  %s%s\n", good ? "ok  " : "FAIL", qPrintable(what), good || got.isEmpty() ? "" : qPrintable("   (" + got + ")"));
    fflush(stdout);
    if (!good) bad++;
}
static bool until(std::function<bool()> done, int ms = 8000) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) { if (done()) return true; QTest::qWait(20); }
    return done();
}
static QVariant js(Tab* t, const QString& code) {
    auto got = std::make_shared<QVariant>();
    auto have = std::make_shared<bool>(false);
    t->view->page()->runJavaScript(code, [got, have](const QVariant& v) { *got = v, *have = true; });
    until([have] { return *have; }, 4000);
    return *got;
}

static QHash<QString, int> asked;                                // what the server was asked for
static QByteArray answer(const QString& path, QByteArray* type) {
    *type = "text/html; charset=utf-8";
    if (path == "/a") return "<title>page A</title><style>body{height:3000px}</style><h1>hare hare hare</h1><a id=l href=/b target=_blank style='position:absolute;left:20px;top:100px;width:300px;height:60px;background:#ccc'>to B</a>";
    if (path == "/b") return "<title>page B</title><p>bee";
    if (path == "/ads") return "<title>with ads</title><div class=promo id=p>promo</div><div class=other id=o>rest</div><div class=here id=h>here</div><script src=/adserver/x.js></script><script src=/good.js></script>";
    if (path.startsWith("/adserver/")) { *type = "text/javascript"; return "window.ad=1"; }
    if (path == "/good.js") { *type = "text/javascript"; return "window.good=1"; }
    if (path == "/list.txt") { *type = "text/plain"; return "[Adblock Plus 2.0]\n! a list\n/adserver/*$script\n##.promo\n127.0.0.1##.here\n"; }
    if (path == "/stay") return "<title>stay</title><script>onbeforeunload=e=>{e.preventDefault();return 'x'}</script><input id=i style='position:absolute;left:10px;top:10px;width:300px;height:60px'>";
    if (path == "/file.zip") { *type = "application/zip"; return QByteArray(200000, 'z'); }
    if (path == "/cut.zip") { *type = "application/zip"; return QByteArray(2000000, 'x'); }
    if (path == "/setup.sh") { *type = "application/x-sh"; return "#!/bin/sh\n"; }
    if (path == "/bad") return "<title>bad</title><a id=l href='" APP ":home'>home</a>";
    if (path == "/article") return "<title>The hare in the moon</title><style>body{margin:0;background:#f4f1ea;color:#1d1b18;font:17px/1.6 'Noto Serif',serif}article{width:660px;margin:40px auto}h1{font-size:34px;line-height:1.2}div{height:190px;background:linear-gradient(#26313d,#6d6a72 58%,#c08f5f 59%,#5c4630)}</style><article><h1>The hare in the moon</h1><p>Look at the full moon long enough and the dark plains begin to draw something: two long ears, a bent back, a paw raised over a mortar.</p><div></div><p>In one of them the hare gives itself to a hungry traveller and is lifted into the sky as thanks.</p></article>";
    if (path.startsWith("/cdx/")) { *type = "application/json"; return path.contains("nowhere") ? "[]" : R"([["timestamp"],["19990314120000"],["20030314120000"],["20030902120000"],["20110101000000"],["20240607080910"],["x<script>"]])"; }
    if (path.startsWith("/web/")) return "<title>an old copy</title><h1>~ Field Notes ~</h1><p>last updated " + path.mid(5, 4).toUtf8();
    if (path == "/story") {                                      // a real page's clutter round a text, and a policy that allows no style of others
        QByteArray p = "<p onclick=\"window.hit=1\">" + QByteArray("The dark plains of the moon draw a hare with two long ears. ").repeated(6) + "<a href=/b>a source</a></p>";
        return "<!doctype html><meta http-equiv=Content-Security-Policy content=\"default-src 'self'; script-src 'unsafe-inline'; require-trusted-types-for 'script'\"><title>Site | Moon</title>"
               "<nav><a href=/a>MENU ONE</a><a href=/b>MENU TWO</a></nav><div class=page><h1>A hare up there</h1><div class=text>" + p + "<h2>Second part</h2>" + p +
               "<script>window.ran=(window.ran||0)+1</script><div class='share-buttons'>SHARE THIS " + p + "</div><img src=/pic.svg width=400><img src=/favicon.ico width=16><p hidden>SECRET</p><pre>one\n  two</pre>" + p +
               "</div></div><aside>" + QByteArray(p).replace("hare", "ADVERT") + "</aside><footer>FOOTER</footer>";
    }
    if (path == "/pic.svg") { *type = "image/svg+xml"; return "<svg xmlns='http://www.w3.org/2000/svg' width='400' height='120'><rect width='400' height='120' fill='#456'/></svg>"; }
    if (path == "/favicon.ico") { *type = "image/svg+xml"; return "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 8 8'><rect width='8' height='8' fill='#c08f5f'/></svg>"; }
    return {};
}
static void serve(QTcpServer* s) {
    QObject::connect(s, &QTcpServer::pendingConnectionAvailable, s, [s] {
        while (auto* c = s->nextPendingConnection()) {
            QObject::connect(c, &QTcpSocket::disconnected, c, &QObject::deleteLater);
            QObject::connect(c, &QTcpSocket::readyRead, c, [c] {
                QByteArray all = c->property("in").toByteArray() + c->readAll();
                c->setProperty("in", all);
                if (!all.contains("\r\n\r\n")) return;
                QString path = QString::fromLatin1(all.split(' ').value(1));
                asked[path]++;
                if (path == "/cut.zip" && (asked[path] == 1 || asked[path] == 2 || asked[path] == 3)) {      // breaks in the middle, and then does not answer
                    if (asked[path] > 1) { c->abort(); return; }
                    c->write("HTTP/1.1 200 OK\r\nContent-Type: application/zip\r\nContent-Length: 2000000\r\nAccept-Ranges: bytes\r\nETag: \"x\"\r\n\r\n" + QByteArray(400000, 'x'));
                    QTimer::singleShot(500, c, [c] { c->disconnectFromHost(); });
                    return;
                }
                QByteArray type, body = answer(path, &type);
                QByteArray head = "HTTP/1.1 " + QByteArray(body.isNull() ? "404 Not Found" : "200 OK") + "\r\nContent-Type: " + type + "\r\nContent-Length: " + QByteArray::number(body.size()) +
                                  (path == "/a" ? "\r\nSet-Cookie: seen=yes; Max-Age=9999" : "") + "\r\nConnection: close\r\n\r\n";
                c->write(head + body);
                c->disconnectFromHost();
            });
        }
    });
}
static void shot(Window* w, const char* name) {
    QString dir = qEnvironmentVariable("SHOTS");
    if (dir.isEmpty()) return;
    QTest::qWait(500);
    w->grab().save(dir + "/" + name + ".png");
}
static int childOf(Tab* t, Tab* up) { return t->item && t->item->parent() == up->item; }
static QString texts(Rows* r) { QStringList s; for (auto& x : r->rows) s << (x.head ? "[" + x.text + "]" : x.text); return s.join(" | "); }
static Row* rowWith(Rows* r, const QString& t) { for (auto& x : r->rows) if (!x.head && x.text.contains(t)) return &x; return nullptr; }

int main(int argc, char** argv) {
    HomeScheme::declare();
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QApplication app(argc, argv);
    app.setApplicationName(APP);
    app.setQuitOnLastWindowClosed(false);
    T = apptheme::load();
    QDir().mkpath(configDir()), QDir().mkpath(dataDir());
    app.setPalette(palette()), app.setStyleSheet(sheet());
    QTcpServer http;
    serve(&http);
    http.listen(QHostAddress::LocalHost);
    QString root = QString("http://127.0.0.1:%1").arg(http.serverPort());
    auto at = [&](const char* p) { return QUrl(root + p); };

    // what an earlier TRAWL left: a plain list of tabs, the zoom and the dark mode beside it
    writeText(configDir() + "/state.json", QString(R"({"w":1000,"h":700,"tabs":["%1/a","%1/b"],"dark":false,"zoom":{"127.0.0.1":1.5}})").arg(root));
    writeText(configDir() + "/settings.json", "");
    {
        Browser b;
        b.selftest = true;
        b.guard.counted = Window::countStopped, b.guard.asked = Window::countAsked;
        S.o["lists"] = QJsonArray{};
        openWindows(&b);
        Window* w = Window::all.value(0);
        w->show();
        check(w && w->tabs().size() == 2, "an earlier version's tabs are there");
        check(until([&] { return w->now->title == "page A" && !w->now->loading; }), "the first of them loads", w->now->title);
        check(!w->tabs()[1]->view && w->tabs()[1]->asleep, "the other one waits until it is looked at");
        check(std::fabs(w->view()->zoomFactor() - 1.5) < 0.01, "its site keeps the zoom it had");
        w->setZoom(1);
        check(S.site("zoom", "127.0.0.1").isUndefined(), "the usual size is not written down");
        check(b.history.pages.contains(root + "/a") && b.history.pages[root + "/a"].title == "page A", "the page is in the history");

        // ---- links, new tabs, the tree
        Tab* a = w->now;
        QTest::qWait(400);
        QTest::mouseClick(w->view()->focusProxy(), Qt::LeftButton, {}, QPoint(100, 130));
        check(until([&] { return w->now != a && w->now->title == "page B"; }), "a link pressed opens in a tab in front", w->now->title);
        Tab* c = w->now;
        check(childOf(c, a), "it lies under the one it came from");
        js(a, "window.open('/b')");
        check(until([&] { return !w->notices.isEmpty(); }), "a page opening another by itself is held back");
        w->select(a);
        check(!w->noticeBar->isHidden() && w->noticeText->text().contains("wants to open"), "and the bar says so", w->noticeText->text());
        w->answer(0);
        check(until([&] { return w->now != a && w->now->title == "page B"; }), "it opens when told to");
        w->closeTab(w->now);
        check(until([&] { return w->now == a; }), "closing it goes back to where it came from");
        w->go(at("/b"));
        until([&] { return w->now->title == "page B" && !w->now->loading; });
        w->closeTab(a);
        check(until([&] { return !w->tabs().contains(a); }), "a tab closes");
        check(c->item && !c->item->parent(), "what lay under it moves up");
        w->reopen();
        check(until([&] { return w->now->title == "page B" && w->view()->history()->canGoBack(); }), "brought back, with the page before it still there");
        w->view()->back();
        check(until([&] { return w->now->title == "page A"; }), "and back goes to it");

        // ---- groups, pins, the session
        a = w->now;
        auto* g = w->newGroup(a, "moon");
        Tab* p = w->newTab(at("/article"));
        w->pin(p, true);
        until([&] { return !p->loading && !p->icon.isNull(); }, 3000);
        check(TabTree::tabsUnder(g) == 1 && w->tabs().first() == p, "a group holds its tab, a pinned one comes first");
        w->select(a);
        QJsonObject kept = w->session();
        writeSession();
        {
            Window two(&b);
            two.restore(readJson(configDir() + "/state.json").value("windows").toArray().at(0).toObject());
            auto strip = [](QJsonObject o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)).remove(QRegularExpression("\"past\":\"[^\"]*\",?")); };      // the engine writes its list a little differently each time
            QJsonObject back = two.session();
            check(strip(back) == strip(kept), "the session comes back as it was", strip(back) + "\n" + strip(kept));
            check(two.now && two.now->url == a->url, "with the same tab in front");
        }

        // ---- a tab comes back with the way it went
        {
            Tab* t = w->newTab(at("/a"));
            until([&] { return t->title == "page A" && !t->loading; });
            w->go(at("/b"));
            until([&] { return t->title == "page B" && !t->loading; });
            QJsonObject kept = w->session();
            {
                Window two(&b);
                two.restore(kept);
                Tab* n = two.now;
                check(until([&] { return n->view && n->title == "page B" && !n->loading; }) && n->view->history()->canGoBack(), "after a start a tab can still go back");
                n->view->back();
                check(until([&] { return n->title == "page A" && !n->loading; }) && n->view->history()->canGoForward(), "and does, and forward again");
                Tab* asleep = two.tabs().first();
                check(two.tabs().size() == w->tabs().size() && (!asleep->view), "the others wait to be looked at");
            }
            w->removeTab(t);
        }

        // ---- the page has the whole of a full screen
        {
            w->fullScreen(true);
            QTest::qWait(200);
            check(w->split->mapTo(w, QPoint(0, 0)) == QPoint(0, 0) && w->split->size() == w->size(), "in full screen nothing is left round the page", QString("%1x%2 of %3x%4").arg(w->split->width()).arg(w->split->height()).arg(w->width()).arg(w->height()));
            w->fullScreen(false);
            QTest::qWait(200);
            check(w->split->mapTo(w, QPoint(0, 0)).x() == 1, "and the frame is back after it");
        }

        // ---- the field
        w->openField(false);
        w->offers->set({}), w->offers->setVisible(w->offers->allHeight() > 0), w->placeOver();
        QTest::qWait(50);
        check(w->field->height() >= w->field->sizeHint().height() && w->offers->isHidden(), "with nothing to offer the field is as high as it should be", QString::number(w->field->height()));
        w->closeField();
        w->openField(true);
        check(w->field->text() == root + "/a" && w->field->selectedText() == w->field->text(), "Ctrl+L: the address, ready to be typed over", w->field->text());
        QTest::keyClicks(w->field, "article");
        check(w->offers->rows[0].right.startsWith("search with") && w->offers->pick == 0, "words are searched for on Enter", texts(w->offers));
        check(rowWith(w->offers, "The hare in the moon"), "an open tab is offered", texts(w->offers));
        w->field->clear();
        QTest::keyClicks(w->field, root.mid(7) + "/b");
        check(w->offers->rows[0].right == "open", "an address is opened", texts(w->offers));
        QTest::keyClick(w->field, Qt::Key_Return);
        check(until([&] { return w->now->title == "page B" && !w->now->loading; }) && w->veil->isHidden(), "and Enter goes there");
        w->openField(false);
        QTest::keyClicks(w->field, "> private");
        check(w->offers->rows.size() == 2 && w->offers->rows[1].text == "new private window", "> lists commands", texts(w->offers));
        QTest::keyClick(w->field, Qt::Key_Escape);
        check(w->veil->isHidden(), "Escape closes it");

        // ---- ads
        S.set("lists", QJsonArray{root + "/list.txt"});
        b.refreshLists(false);
        check(until([&] { return b.lists->count() == 3; }), "a list is fetched and read", QString::number(b.lists->count()));
        w->go(at("/ads"));
        until([&] { return w->now->title == "with ads" && !w->now->loading; });
        check(js(w->now, "String(window.ad)+window.good").toString() == "undefined1", "the ad's script is stopped, the page's own is not", js(w->now, "String(window.ad)+window.good").toString());
        check(asked["/adserver/x.js"] == 0, "its server was not even asked");
        QString shown = "['p','o','h'].map(i=>getComputedStyle(document.getElementById(i)).display).join()";
        check(js(w->now, shown).toString() == "none,block,none", "ad boxes are hidden, on every site and on this one", js(w->now, shown).toString());
        check(w->view()->own()->stopped == 1 && w->shieldBtn->text() == "▣ 1", "and counted", w->shieldBtn->text());
        w->toggleSitePanel();
        check(rowWith(w->siteRows, "ads and trackers")->right == "1 stopped", "the page's panel says so", texts(w->siteRows));
        check(until([&] { return rowWith(w->siteRows, "1 cookie"); }), "and how many cookies the site keeps", texts(w->siteRows));
        shot(w, "site-panel");
        w->blockHere(false);
        check(until([&] { return !w->now->loading && js(w->now, "window.ad||0").toInt() == 1; }) && js(w->now, shown).toString() == "block,block,block", "let by on one site: everything is there", js(w->now, shown).toString());
        w->blockHere(true);
        until([&] { return !w->now->loading; });
        w->forgetSite();
        QTest::qWait(700);
        until([&] { return !w->now->loading; });
        check(js(w->now, "document.cookie").toString().isEmpty(), "forgetting the site takes its cookie", js(w->now, "document.cookie").toString());

        // ---- permissions
        js(w->now, "navigator.geolocation.getCurrentPosition(()=>window.geo='yes',e=>window.geo='no'+e.code);1");
        check(until([&] { return !w->noticeBar->isHidden(); }) && w->noticeText->text().contains("where you are"), "a page asks for the location", w->noticeText->text());
        shot(w, "permission");
        w->answer(2);
        check(until([&] { return js(w->now, "window.geo").toString() == "no1"; }), "Never refuses it");
        js(w->now, "window.geo='';navigator.geolocation.getCurrentPosition(()=>window.geo='yes',e=>window.geo='no'+e.code);1");
        check(until([&] { return js(w->now, "window.geo").toString() == "no1"; }) && w->noticeBar->isHidden(), "and it is not asked again");
        check(S.site("permissions", root).toObject().value("location") == false, "the answer is kept with the site");

        // ---- find, zoom, PDF
        w->go(at("/a"));
        until([&] { return w->now->title == "page A" && !w->now->loading; });
        w->openFind();
        QTest::keyClicks(w->find, "hare");
        check(until([&] { return w->findCount->text().endsWith("of 3"); }), "find counts", w->findCount->text());
        w->closeFind();
        w->savePdf(dataDir() + "/x.pdf");
        check(until([&] { return QFileInfo(dataDir() + "/x.pdf").size() > 500; }), "a page is saved as PDF");

        // ---- a download that is cut off
        {
            QDir().mkpath(b.downloadDir);
            w->view()->page()->download(at("/cut.zip"));
            check(until([&] { return !b.downloads.isEmpty() && b.downloads[0]->state == "broken"; }), "a download cut off, and the second try too, is said to be", b.downloads.isEmpty() ? QString() : b.downloads[0]->state);
            check(readJson(Browser::downloadsFile()).value("done").toArray().at(0).toObject().value("state") == "failed", "and is written down, should TRAWL be closed now");
            w->openDrawer("downloads");
            Row* r = rowWith(w->drawerRows, "cut.zip");
            check(r && r->right.startsWith("cut off") && r->acts.size() == 2 && r->acts[0].label == "go on" && b.running() == 0, "with a way to go on", r ? r->right : QString());
            shot(w, "cutoff");
            auto on = [&] { if (Row* r = rowWith(w->drawerRows, "cut.zip"); r && !r->acts.empty()) r->acts[0].run(); };
            on();
            check(until([&] { return asked["/cut.zip"] == 3; }) && until([&] { return b.downloads[0]->state == "broken"; }), "still no answer: said again", b.downloads[0]->state);
            on();
            check(until([&] { return b.downloads[0]->state == "done"; }) && QFileInfo(b.downloads[0]->path()).size() == 2000000, "and it goes on when the server is back", b.downloads[0]->state + " " + QString::number(QFileInfo(b.downloads[0]->path()).size()));
            asked["/cut.zip"] = 0;
            const auto before = b.downloads.size();
            w->view()->page()->download(at("/cut.zip"));
            until([&] { return b.downloads.size() > before && b.downloads[0]->state == "broken"; });
            w->fillDrawer();
            if (Row* r = rowWith(w->drawerRows, "cut"); r && r->acts.size() > 1) r->acts[1].run();
            check(until([&] { return b.downloads[0]->state == "cancelled"; }), "or is given up", b.downloads[0]->state);
            b.downloads.clear(), b.saveDownloads(), w->closeDrawer();
        }

        // ---- downloads
        QDir().mkpath(b.downloadDir);
        w->view()->page()->download(at("/file.zip"));
        check(until([&] { return !b.downloads.isEmpty() && b.downloads[0]->state == "done"; }) && QFileInfo(b.downloadDir + "/file.zip").size() == 200000, "a file is downloaded");
        w->view()->page()->download(at("/setup.sh"));
        until([&] { return b.downloads.size() == 2 && b.downloads[0]->state == "done"; });
        w->openDrawer("downloads");
        check(rowWith(w->drawerRows, "setup.sh")->warn && !rowWith(w->drawerRows, "setup.sh")->run, "a program is marked, and does not open at a press", texts(w->drawerRows));
        shot(w, "downloads");
        w->openDrawer("history");
        check(rowWith(w->drawerRows, "page A") && rowWith(w->drawerRows, "with ads"), "the history lists the pages", texts(w->drawerRows));
        w->drawerFind->setText("ads");
        check(!rowWith(w->drawerRows, "page A") && rowWith(w->drawerRows, "with ads"), "and searches them");
        w->drawerFind->clear();
        shot(w, "history");
        w->openDrawer("settings");
        QTest::qWait(100);
        check(rowWith(w->drawerRows, "stop them")->sw == 1, "the settings", texts(w->drawerRows));
        shot(w, "settings");
        w->closeDrawer();

        // ---- a page that asks to stay
        w->newTab(at("/stay"));
        Tab* stay = w->now;
        until([&] { return stay->title == "stay" && !stay->loading; });
        for (int i = 0; i < 10 && !js(stay, "navigator.userActivation.hasBeenActive").toBool(); i++) {      // a page takes no press before it is painted
            QTest::mouseClick(w->view()->focusProxy(), Qt::LeftButton, {}, QPoint(100, 40));
            QTest::qWait(150);
        }
        QTest::keyClicks(w->view()->focusProxy(), "words");
        QTest::qWait(200);
        bool sawAsk = false;
        QTimer no;
        QObject::connect(&no, &QTimer::timeout, &no, [&] { if (auto* m = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) sawAsk = true, m->reject(); });
        no.start(50);
        w->closeTab(stay);
        until([&] { return sawAsk; }, 3000);
        QTest::qWait(300);
        no.stop();
        check(sawAsk && w->tabs().contains(stay), "a half filled form is asked about, and stays", QString(sawAsk ? "asked" : "not asked") + (w->tabs().contains(stay) ? ", there" : ", gone"));
        if (w->tabs().contains(stay)) w->closeTab(stay);
        check(until([&] { return !w->tabs().contains(stay); }, 2000), "asked for again it goes");

        // ---- sleep
        Tab* other = w->newTab(at("/article"));
        until([&] { return other->title.startsWith("The hare") && !other->loading; });
        Tab* front = w->newTab(at("/b"));
        until([&] { return front->title == "page B" && !front->loading; });
        QTest::qWait(300);
        w->putToSleep(0);
        check(other && until([&] { return other->asleep; }, 3000), "tabs not looked at go to sleep");
        if (other) { w->select(other); check(until([&] { return !other->asleep && !other->loading; }), "and wake when looked at"); }

        // ---- reading mode
        {
            auto ours = [&](Tab* t, const QString& code) {
                auto got = std::make_shared<QVariant>(); auto have = std::make_shared<bool>(false);
                t->view->page()->runJavaScript(code, QWebEngineScript::ApplicationWorld, [got, have](const QVariant& v) { *got = v, *have = true; });
                until([&] { return *have; });
                return *got;
            };
            Tab* t = w->newTab(at("/story"));
            until([&] { return !t->loading && t->title.contains("Moon"); });
            QTest::qWait(200);
            w->read();
            check(until([&] { return t->reading; }), "reading mode opens on an article");
            QString text = ours(t, "window.trawlReaderText()").toString();
            check(text.contains("The dark plains") && text.contains("Second part") && text.contains("one\n  two") && text.contains("a source"), "with its text, headings and code", text.left(300));
            check(!text.contains("MENU") && !text.contains("SHARE") && !text.contains("ADVERT") && !text.contains("FOOTER") && !text.contains("SECRET") && !text.contains("A hare up there"), "without menus, adverts and what is hidden, the title once", text);
            check(js(t, "window.ran").toInt() == 1 && js(t, "document.querySelector('trawl-reader').shadowRoot === null").toBool(), "nothing of the page runs again, and it cannot look inside");
            check(js(t, "getComputedStyle(document.querySelector('trawl-reader')).backgroundColor !== 'rgba(0, 0, 0, 0)' && getComputedStyle(document.body).visibility").toString() == "hidden", "in our colours, whatever the page's policy");
            QTest::qWait(300);
            shot(w, "reading");
            check(!w->papers->isHidden(), "with a choice of looks at its corner");
            auto look = [&] { return js(t, "getComputedStyle(document.querySelector('trawl-reader')).backgroundColor").toString(); };
            S.setSite("darkSites", t->url.host(), true), w->applyDark(t);      // also where pages are made dark
            w->setPaper("paper");
            check(until([&] { return look() == "rgb(241, 234, 217)"; }), "paper", look());
            QTest::qWait(300);
            QColor drawn = t->view->grab().toImage().pixelColor(12, 200);
            check(drawn.lightness() > 200, "light also where pages are made dark", drawn.name());
            shot(w, "reading-paper");
            w->setPaper("amber");
            check(until([&] { return look() == "rgb(12, 8, 0)"; }), "amber", look());
            shot(w, "reading-amber");
            w->setPaper("desktop");
            check(w->escape->isEnabled(), "Escape is ours while it is open");
            w->onEscape();
            check(until([&] { return !t->reading; }) && js(t, "!document.querySelector('trawl-reader') && getComputedStyle(document.body).visibility").toString() == "visible", "Escape brings the page back as it was");
            check(t->view->settings()->testAttribute(QWebEngineSettings::ForceDarkMode), "and dark, if it was");
            S.setSite("darkSites", t->url.host(), QJsonValue(QJsonValue::Undefined)), w->applyDark(t);
            w->read();
            until([&] { return t->reading; });
            js(t, "history.pushState({}, '', '/story?2')");
            check(until([&] { return !t->reading; }) && until([&] { return js(t, "!document.querySelector('trawl-reader')").toBool(); }), "a page that turns into another closes it");
            w->go(QUrl(at("/a")));
            until([&] { return t->title == "page A" && !t->loading; });
            w->read();
            QTest::qWait(300);
            check(!t->reading && js(t, "!document.querySelector('trawl-reader')").toBool(), "a page without a text is left alone");
            w->removeTab(t);
        }

        // ---- the start page: the moon, the buttons, the sea
        {
            auto utc = [](int y, int m, int d, int h) { return port::moon(QDateTime(QDate(y, m, d), QTime(h, 0), QTimeZone::UTC)); };
            check(std::abs(utc(2024, 4, 8, 18).age - 0) < 1 || std::abs(utc(2024, 4, 8, 18).age - 29.53) < 1, "the moon is new at the eclipse of 8 April 2024", QString::number(utc(2024, 4, 8, 18).age));
            check(utc(2025, 3, 14, 7).toFull == 0 && std::abs(utc(2025, 3, 14, 7).phase - .5) < .04, "and full at the eclipse of 14 March 2025", QString::number(utc(2025, 3, 14, 7).phase));
            auto l = port::lines("Moon rabbit - Wikipedia", QUrl("https://en.wikipedia.org/wiki/Moon_rabbit"));
            check(l.first == "Moon" && l.second == "rabbit", "a button has the page's name in two lines", l.first + "/" + l.second);
            check(port::lines("Radio", QUrl("https://www.fale.example/")) == qMakePair(QString("Radio"), QString("fale")), "or the name and the site");
            check(port::lines("Radio", QUrl("https://radio.example/")).second.isEmpty(), "but not the same word twice");
            check(port::lines("A", QUrl("http://127.0.0.1:80/a")).second == "127.0.0.1", "and a bare number whole");
            check(plainTip("a < b & c") == "a < b & c" && plainTip("<b>x</b>\ny") == "<span>&lt;b&gt;x&lt;/b&gt;<br>y</span>", "a title in a tooltip is only its letters", plainTip("<b>x</b>\ny"));
            QList<port::Cell> cells;
            check(port::cells(QString::fromUtf8("Żółć ß’–"), cells) && cells.size() == 8 && cells[0].base == 'Z' && cells[0].marks == QList<char16_t>{0x307}, "Polish letters are written with their marks");
            check(!port::cells(QString::fromUtf8("月兎"), cells) && !port::button(QString::fromUtf8("月兎"), QUrl("https://a.example/"), {}, true).isNull(), "other scripts by a font");
            const QString before = readText(bookmarksFile());
            Marks m{{root + "/a", "Field Notes"}, {root + "/article", QString::fromUtf8("Tablice pływów")}, {"https://seed.example/", "Seed catalogue"}, {"https://kernel.example/", QString::fromUtf8("Źródła jądra")},
                    {"https://radio.example/", "Radio"}, {"https://maps.example/\"><b id=evil>", "@SEA@ <b id=evil>"}, {"https://atlas.example/", QString::fromUtf8("月兎")}, {"https://library.example/", "Library, open"}};
            saveBookmarks(m);
            Tab* t = w->newTab(QUrl(HOME_URL));
            until([&] { return !t->loading && t->title == "TRAWL"; });
            QTest::qWait(300);
            check(js(t, "document.querySelectorAll('.mark img').length").toInt() == 8 && js(t, "[...document.querySelectorAll('.mark img')].every(i=>i.naturalWidth==88&&i.naturalHeight==31)").toBool(), "each bookmark is a button of 88 by 31");
            check(js(t, "!document.getElementById('evil') && document.body.className").toString() == "sea", "a bookmark's name is only a name");
            check(js(t, "(c=>{const d=c.getContext('2d').getImageData(0,0,c.width,c.height).data,s=new Set;for(let i=0;i<d.length;i+=4)s.add(d[i]);return s.size})(document.getElementById('sea'))").toInt() == 2, "the sea is drawn in two colours");
            check(w->status->words().contains("ready") && w->status->words().contains("this week") && w->status->words().contains("moon"), "the line at the foot says so", w->status->words());
            shot(w, "port");
            QSize was = w->size();
            w->resize(1360, 790);
            QTest::qWait(500);
            shot(w, "port-wide");
            w->resize(was);
            S.set("port", "plain");
            t->view->reload();
            until([&] { return js(t, "document.body.className").toString() == "plain"; });
            check(js(t, "document.querySelector('form').getBoundingClientRect().top > 60").toBool(), "or without the sea");
            shot(w, "port-plain");
            S.set("port", "sea");
            writeText(bookmarksFile(), before);
            w->removeTab(t);
        }

        // ---- the line at the foot, the trawler, the years
        {
            Tab* t = w->newTab(at("/ads"));
            check(until([&] { return w->trawler->hauling(); }, 3000), "the trawler hauls while a page loads");
            until([&] { return t->title == "with ads" && !t->loading; });
            check(!w->trawler->hauling(), "and rests when it is there");
            check(until([&] { return w->status->words().contains("▣ 1 stopped"); }) && w->status->words().contains("things") && w->status->words().contains("this machine") && w->status->words().contains(" s"), "the line at the foot counts", w->status->words());
            const int week = Window::stoppedThisWeek();
            check(week > 0 && Window::stoppedThisWeek(true) == week && Window::stoppedThisWeek() == week && S.o["stoppedDays"].toObject().size() == 1, "the week's number is kept, by the day");
            S.o["stoppedDays"] = QJsonObject{{"2020-01-01", 500}, {QDate::currentDate().toString(Qt::ISODate), 3}};
            check(Window::stoppedThisWeek(true) == 3 && !S.o["stoppedDays"].toObject().contains("2020-01-01"), "and older days are forgotten");
            S.set("status", false), w->layoutTabs();
            check(w->status->isHidden(), "it can be put away");
            S.set("status", true), w->layoutTabs();

            check(!Years::may(at("/a")) && !Years::may(QUrl("http://router.lan/")) && !Years::may(QUrl("http://192.168.1.1/")) && !Years::may(QUrl("http://nas/")) && !Years::may(QUrl("https://me:pw@a.example/")) && !Years::may(QUrl("file:///etc")) && Years::may(QUrl("https://a.example/x")), "the archive is never told of one's own network");
            w->toggleYears();
            check(w->years->isHidden() && !asked.contains("/cdx/search/cdx"), "nor asked about it");
            S.set("archive", root);
            w->years->open(QUrl("http://old.example/page?key=1#x"));
            check(w->years->asks && w->years->words.contains("http://old.example/page?key=1") && w->years->copies.isEmpty(), "an address with more in it is shown before it is told", w->years->words);
            w->years->open(QUrl("http://old.example/page"));
            check(until([&] { return w->years->copies.size() == 5; }), "its copies come", QString::number(w->years->copies.size()));
            w->placeOver();
            w->years->pick(1);
            check(until([&] { return t->title == "an old copy" && !t->loading; }) && t->url.toString() == root + "/web/20030314120000if_/http://old.example/page", "a year is a copy of the page", t->url.toString());
            check(!w->years->isHidden() && w->years->at == 1 && w->status->words().contains("a copy of old.example from 2003"), "and the window says which", w->status->words());
            check(w->address->url == QUrl("http://old.example/page") && w->address->chip == "2003" && w->address->warn.isEmpty(), "the address is the page's own, with the year beside it", w->address->url.toString() + " " + w->address->chip);
            QTest::mouseClick(w->address, Qt::LeftButton, {}, w->address->chipRect().center());
            check(w->years->isHidden(), "a press on the year puts the dial away");
            QTest::mouseClick(w->address, Qt::LeftButton, {}, w->address->chipRect().center());
            check(!w->years->isHidden() && w->years->at == 1, "and brings it back");
            check(Years::copyAt(t->url) && Years::copyAt(t->url)->page == QUrl("http://old.example/page"), "it knows of what");
            shot(w, "years");
            QTest::keyClick(w->years, Qt::Key_Right);
            check(until([&] { return t->url.toString().contains("/web/20030902"); }) && w->years->at == 2, "the arrows go from copy to copy");
            w->go(at("/b"));
            check(until([&] { return w->years->isHidden(); }), "another page puts it away");
            check(until([&] { return w->address->chip.isEmpty() && w->address->url == at("/b"); }), "and the year goes");
            w->years->open(QUrl("http://nowhere.example/"));
            check(until([&] { return w->years->words.contains("no copy"); }), "or there is none", w->years->words);
            w->closeYears(false);
            S.o.remove("archive");
            w->removeTab(t);
        }

        // ---- two pages side by side
        {
            Tab* one = w->newTab(at("/a"));
            until([&] { return one->title == "page A" && !one->loading; });
            Tab* two = w->newTab(at("/article"));
            until([&] { return two->title.startsWith("The hare") && !two->loading; });
            w->select(one);
            w->togglePair();
            QTest::qWait(300);
            check(w->left == one && w->right == two && one->view->isVisible() && two->view->isVisible() && std::abs(one->view->width() - two->view->width()) < 6, "two pages side by side, half and half",
                  QString("%1 %2").arg(one->view->width()).arg(two->view->width()));
            QTest::mouseClick(two->view->focusProxy(), Qt::LeftButton, {}, QPoint(20, 20));
            check(w->now == two && w->address->url == two->url && one->view->isVisible(), "a press in the other brings it in front, both stay");
            shot(w, "pair");
            QJsonObject kept = w->session();
            {
                Window again(&b);
                again.restore(kept);
                check(again.left && again.right && again.left->url == one->url && again.now == again.right, "the session keeps them together");
            }
            w->select(w->tabs().first());
            check(!one->view->isVisible() && !two->view->isVisible(), "another tab is shown alone");
            w->select(one);
            check(one->view->isVisible() && two->view->isVisible(), "going back to one of them shows both");
            w->removeTab(two);
            check(!w->left && w->now == one && one->view->isVisible() && w->stack2->isHidden(), "closing one leaves the other");
            Tab* three = w->newTab(at("/b"), false);
            w->beside(three);
            w->togglePair();
            check(!w->left && !three->view->isVisible() && w->stack->indexOf(three->view) >= 0, "and they are taken apart");
        }

        // ---- the start page's own address
        w->newTab(at("/bad"));
        until([&] { return w->now->title == "bad" && !w->now->loading; });
        js(w->now, "document.getElementById('l').click()");
        js(w->now, "location.href='" APP ":go?q=x';1");
        QTest::qWait(500);
        check(w->now->url == at("/bad"), "a web page cannot go to TRAWL's own pages", w->now->url.toString());
        w->go(QUrl(HOME_URL));
        check(until([&] { return w->now->title == "TRAWL"; }), "the start page");
        QTest::qWait(300);
        shot(w, "start");
        js(w->now, QString("q.value='%1/b';document.querySelector('button').click();1").arg(root));
        check(until([&] { return w->now->title == "page B"; }), "an address typed in its field is opened, not searched for", w->now->url.toString());

        // ---- a page that dies
        until([&] { return !w->now->loading && w->view()->page()->renderProcessPid() > 1; });
        qint64 pid = w->view()->page()->renderProcessPid();
        if (pid > 1) ::kill(pid_t(pid), SIGKILL);
        check(until([&] { return !w->noticeBar->isHidden() && w->noticeText->text().contains("stopped working"); }), "a page that stopped working says so", w->noticeText->text());
        w->go(at("/a"));
        check(until([&] { return w->now->title == "page A" && !w->now->loading && w->noticeBar->isHidden(); }), "and another page loads in its place");

        // ---- a certificate nobody vouches for
        QFile crt(qEnvironmentVariable("TEST_CERT")), key(qEnvironmentVariable("TEST_KEY"));
        if (crt.open(QIODevice::ReadOnly) && key.open(QIODevice::ReadOnly)) {
            QSslServer tls;
            QSslConfiguration conf = QSslConfiguration::defaultConfiguration();
            conf.setLocalCertificate(QSslCertificate(crt.readAll()));
            conf.setPrivateKey(QSslKey(key.readAll(), QSsl::Rsa));
            tls.setSslConfiguration(conf);
            serve(&tls);
            tls.listen(QHostAddress::LocalHost);
            QUrl there(QString("https://127.0.0.1:%1/b").arg(tls.serverPort()));
            w->go(there);
            check(until([&] { return !w->noticeBar->isHidden(); }) && w->noticeText->text().contains("certificate"), "a bad certificate stops at a question", w->noticeText->text());
            check(w->now->title != "page B" && w->address->url != there, "with nothing of it shown yet", w->address->url.toString());
            shot(w, "certificate");
            w->answer(0);
            QTest::qWait(700);
            check(w->now->title == "page A" && w->now->url == at("/a") && w->noticeBar->isHidden(), "going back leaves the page before", w->now->url.toString() + " " + w->now->title);
            w->go(there);
            until([&] { return !w->noticeBar->isHidden(); });
            w->answer(1);
            check(until([&] { return w->now->url == there && w->now->title == "page B" && !w->now->loading; }), "opened when told to", w->now->url.toString());
            check(AddressBox::lockWord(w->address->url, w->address->bad) == "not safe", "and marked");
        } else check(false, "no certificate to test with");

        // ---- private
        auto known = b.history.pages.size();
        int times = b.history.pages[root + "/article"].visits;
        Window* q = w->newWindow(true);
        q->newTab(at("/a"));
        until([&] { return q->now->title == "page A" && !q->now->loading; });
        q->go(at("/article"));
        until([&] { return q->now->title.startsWith("The hare") && !q->now->loading; });
        check(b.history.pages.size() == known && b.history.pages[root + "/article"].visits == times, "a private window leaves no history");
        w->go(at("/bad"));
        until([&] { return w->now->title == "bad" && !w->now->loading; });
        shot(q, "private");
        writeSession();
        check(!readText(configDir() + "/state.json").contains("private") && readJson(configDir() + "/state.json").value("windows").toArray().size() == 1, "nor its tabs");
        QPointer<QWebEngineProfile> prof = q->profile;
        q->close();
        check(until([&] { return Window::all.size() == 1 && !prof; }), "and with it everything it kept is gone");

        // ---- with a whole list of the usual kind (BENCH_LIST=FILE): what hiding costs a page
        if (qEnvironmentVariableIsSet("BENCH_LIST")) {
            QFile f(qEnvironmentVariable("BENCH_LIST"));
            if (f.open(QIODevice::ReadOnly)) writeText(Browser::listFile(root + "/list.txt"), QString::fromUtf8(f.readAll()));
            b.loadLists();
            for (int i = 0; i < 3; i++) {
                QElapsedTimer t;
                t.start();
                w->go(QUrl(QString("http://bench.localhost:%1/%2").arg(http.serverPort()).arg(i % 2 ? "a" : "article")));     // lists spare 127.0.0.1
                until([&] { return w->now->loading; });
                until([&] { return !w->now->loading; });
                printf("      a page with %zu rules: %lld ms", b.lists->count(), (long long)t.elapsed());
                bool h = false;
                w->view()->page()->runJavaScript("(()=>{globalThis.__done=0;const t=performance.now();globalThis.__hide();return (performance.now()-t).toFixed(1)+' ms to hide by '+[...document.adoptedStyleSheets].map(s=>s.cssRules.length)+' of '+(globalThis.__all||[]).length})()", QWebEngineScript::ApplicationWorld, [&](const QVariant& x) { printf(", %s\n", qPrintable(x.toString())); h = true; });
                until([&] { return h; });
            }
        }

        // ---- how it looks
        for (Tab* t : w->tabs()) if (t != w->now) w->removeTab(t);
        w->resize(1360, 790);
        S.o["dark"] = "never";
        Tab* first = w->newTab(at("/article"));
        w->removeTab(w->tabs().first());
        w->newGroup(first, "moon");
        Tab* under = w->newTab(at("/a"), false, first);
        w->newTab(at("/b"), false, under);
        Tab* pin1 = w->newTab(at("/article"), false);
        w->pin(pin1, true);
        w->newTab(at("/bad"), false);
        w->newTab(at("/ads"), false);
        w->select(first);
        until([&] { for (Tab* t : w->tabs()) if (t->loading) return false; return true; });
        QTest::qWait(500);
        shot(w, "side");
        w->openField(false);
        QTest::keyClicks(w->field, "pa");
        shot(w, "field");
        w->closeField();
        S.o["tabs"] = "top";
        w->layoutTabs();
        w->layoutTabs();
        check(w->strip->count() == w->tabs().size() && w->side->isHidden(), "the tabs above instead");
        w->strip->setCurrentIndex(0);
        check(w->now == w->tabs().first(), "and a press there changes the tab");
        shot(w, "top");
        S.o["tabs"] = "side";
        w->layoutTabs();

        while (!Window::all.isEmpty()) delete Window::all.last();
    }
    QString own = readText(configDir() + "/settings.json");
    check(!own.isEmpty(), "the settings are written down");
    puts(bad ? "TRAWL'S WINDOW FAILED" : "TRAWL's window passed");
    return bad ? 1 : 0;
}
