// test_feeds.cpp — the sites one follows (feeds.hpp): every kind of feed, strangers' titles, files made to do harm, a
// server that is dead, slow, or says "nothing new", and the rows on the start page. Run by test_window.sh; its server is its own.
#define main trawl_main
#include "../src/trawl.cpp"
#undef main

#include <QElapsedTimer>
#include <QTcpServer>
#include <QTest>

static int bad = 0;
static void check(bool good, const QString& what, const QString& got = {}) {
    printf("%s  %s%s\n", good ? "ok  " : "FAIL", qPrintable(what), good || got.isEmpty() ? "" : qPrintable("   (" + got.left(600) + ")"));
    fflush(stdout);
    if (!good) bad++;
}
static bool until(const std::function<bool()>& so, int ms = 8000) {
    QElapsedTimer t;
    t.start();
    while (!so() && t.elapsed() < ms) QTest::qWait(15);
    return so();
}
static QString said(const feeds::Parsed& p) {
    QStringList s{p.title + " <" + p.site + ">" + p.wrong};
    for (auto& i : p.items) s << i.title + " @" + i.url + " " + (i.when ? QDateTime::fromSecsSinceEpoch(i.when, QTimeZone::UTC).toString("MMdd-HHmm") : "-");
    return s.join(" | ");
}
static QVariant js(Window* w, const QString& code) {
    QVariant out;
    bool done = false;
    w->view()->page()->runJavaScript(code, QWebEngineScript::ApplicationWorld, [&](const QVariant& v) { out = v, done = true; });
    until([&] { return done; });
    return out;
}

struct Answer { int code = 200; QByteArray body, type = "application/xml", more; bool silent = false; };
static QHash<QString, Answer> pages;
static QHash<QString, QList<QByteArray>> asked;                   // path → the requests as they came
static void serve(QTcpServer* s) {
    QObject::connect(s, &QTcpServer::pendingConnectionAvailable, s, [s] {
        while (QTcpSocket* c = s->nextPendingConnection()) {
            auto in = std::make_shared<QByteArray>();
            QObject::connect(c, &QTcpSocket::disconnected, c, &QObject::deleteLater);
            QObject::connect(c, &QTcpSocket::readyRead, c, [c, in] {
                *in += c->readAll();
                if (!in->contains("\r\n\r\n")) return;
                const QString path = QString::fromLatin1(in->split(' ').value(1));
                asked[path] << *in;
                in->clear();
                const Answer a = pages.value(path, Answer{404, "no", "text/plain", "", false});
                if (a.silent) return;
                c->write("HTTP/1.1 " + QByteArray::number(a.code) + " So\r\nConnection: close\r\nContent-Type: " + a.type + "\r\n" + a.more + "Content-Length: " + QByteArray::number(a.body.size()) + "\r\n\r\n" + a.body);
                c->disconnectFromHost();
            });
        }
    });
}
static QByteArray rss(const QByteArray& items, const QByteArray& title = "Field Notes") {
    return "<?xml version=\"1.0\"?><rss version=\"2.0\"><channel><title>" + title + "</title><link>http://127.0.0.1/</link>" + items + "</channel></rss>";
}
static QByteArray item(const QByteArray& title, const QByteArray& link, qint64 when = 0) {
    return "<item><title>" + title + "</title><link>" + link + "</link>" + (when ? "<pubDate>" + QDateTime::fromSecsSinceEpoch(when, QTimeZone::UTC).toString(Qt::RFC2822Date).toLatin1() + "</pubDate>" : QByteArray()) + "</item>";
}

static void kinds() {
    const QUrl at("https://hare.example/feeds/all.xml");
    auto p = feeds::parse(R"(<?xml version="1.0" encoding="UTF-8"?>
<rss version="2.0" xmlns:atom="http://www.w3.org/2005/Atom" xmlns:media="http://search.yahoo.com/mrss/" xmlns:dc="http://purl.org/dc/elements/1.1/"><channel>
<atom:link href="https://hare.example/feeds/all.xml" rel="self"/><title>Field &amp; Notes</title><link>https://hare.example/</link>
<image><title>An image</title><link>https://image.example/</link></image>
<item><media:title>Not this</media:title><title><![CDATA[Why the hare <b>pounds</b> herbs]]></title><link>/herbs?a=1&amp;b=2</link><pubDate>Tue, 22 Dec 2026 05:10:00 GMT</pubDate></item>
<item><title>By its guid</title><guid>https://hare.example/guid</guid><pubDate>Tue, 22 Dec 2026 06:10:00 +0100</pubDate></item>
<item><title>No address</title><guid isPermaLink="false">https://hare.example/no</guid></item>
<item><title>Only a number</title><guid>12345</guid></item>
<item><description>&lt;p&gt;Only a text, no name&lt;/p&gt;</description><link>https://hare.example/text</link><dc:date>2026-12-21T10:00:00Z</dc:date></item>
</channel></rss>)", at);
    check(said(p) == "Field & Notes <https://hare.example/> | Why the hare pounds herbs @https://hare.example/herbs?a=1&b=2 1222-0510 | By its guid @https://hare.example/guid 1222-0510 | Only a text, no name @https://hare.example/text 1221-1000",
          "RSS 2.0: names, addresses, dates; an image's name is not the site's", said(p));
    p = feeds::parse(R"(<rdf:RDF xmlns:rdf="http://www.w3.org/1999/02/22-rdf-syntax-ns#" xmlns="http://purl.org/rss/1.0/" xmlns:dc="http://purl.org/dc/elements/1.1/">
<channel rdf:about="x"><title>Old kind</title><link>https://old.example/</link></channel>
<item rdf:about="y"><title>An item</title><link>https://old.example/1</link><dc:date>2026-12-22T07:00:00+01:00</dc:date></item></rdf:RDF>)", at);
    check(said(p) == "Old kind <https://old.example/> | An item @https://old.example/1 1222-0600", "RSS 1.0 (RDF)", said(p));
    p = feeds::parse(R"(<feed xmlns="http://www.w3.org/2005/Atom"><title type="html">Kernel &amp;amp; notes</title><link rel="self" href="https://k.example/atom"/><link href="https://k.example/"/>
<entry><title type="xhtml"><div xmlns="http://www.w3.org/1999/xhtml">What <i>changed</i> this week</div></title><link rel="edit" href="https://k.example/edit"/><link rel="alternate" href="/week"/>
<published>2026-12-22T06:32:00Z</published><updated>2026-12-22T09:00:00Z</updated><source><title>Another</title><link href="https://another.example/"/></source></entry>
<entry><title>Only changed</title><link href="https://k.example/c"/><updated>2026-12-20T06:32:00.123Z</updated></entry></feed>)", at);
    check(said(p) == "Kernel & notes <https://k.example/> | What changed this week @https://hare.example/week 1222-0632 | Only changed @https://k.example/c 1220-0632", "Atom: the right one of several links, the day it was written", said(p));
    p = feeds::parse(R"J({"version":"https://jsonfeed.org/version/1.1","title":"Tides","home_page_url":"https://t.example/","items":[{"id":"1","url":"https://t.example/1","title":"Spring tide","date_published":"2026-12-22T01:02:00Z"},
{"id":"2","url":"https://t.example/2","content_text":"A word without a name"},{"id":"3","title":"nowhere","url":"javascript:alert(1)"},{"id":"4","title":"a number"},{"id":"https://t.example/5","title":"by its id"}]})J", at);
    check(said(p) == "Tides <https://t.example/> | Spring tide @https://t.example/1 1222-0102 | A word without a name @https://t.example/2 - | by its id @https://t.example/5 -", "JSON Feed", said(p));
    p = feeds::parse("<rss version=\"0.91\"><channel><title>Caf&eacute;&nbsp;&mdash; &nosuch; tides</title><item><title>One</title><link>https://c.example/1</link></item><item><title>cut o", at);
    check(said(p) == QString::fromUtf8("Café —  tides <> | One @https://c.example/1 -").replace("  ", " ") || said(p).startsWith(QString::fromUtf8("Café — tides")), "names of letters only HTML knows, and a file cut short: what there is of it", said(p));
    QStringList none;
    for (const char* s : {"", "<html><body>try later</body></html>", "{}", "{\"version\":1}", "plain words", "<rss", "<!DOCTYPE html><html>"}) none << feeds::parse(s, at).wrong;
    check(none.count("not a feed") == none.size(), "what is no feed is called that", none.join(","));
    QStringList times;
    for (const char* s : {"Tue, 22 Dec 2026 05:10:00 GMT", "22 Dec 2026 05:10 +0000", "Tue, 22 Dec 2026 00:10:00 EST", "2026-12-22T05:10:00Z", "2026-12-22T06:10:00+01:00", "Tue, 22 Dec 2026 05:10:00 UT"}) times << QString::number(feeds::moment(s) - 1797916200);
    check(times.count("0") == times.size() && feeds::moment("tomorrow") == 0 && feeds::moment("") == 0, "dates as feeds write them", times.join(","));
}

static void harm() {
    const QUrl at("https://bad.example/feed");
    auto p = feeds::parse(rss(item("&lt;script&gt;alert(1)&lt;/script&gt;&lt;img src=x onerror=alert(2)&gt;Hi &amp;lt;b&amp;gt; \xE2\x80\xAE" "evil", "https://bad.example/1\"onmouseover=\"alert(3)")
        + item("to a file", "file:///etc/passwd") + item("to a script", "javascript:alert(4)") + item("to data", "data:text/html,x") + item("two\n lines", "https://bad.example/2")), at);
    check(p.items.size() == 2 && p.items[1].title == "two lines" && !p.items[0].title.contains(QChar(0x202E)) && !p.items[0].title.contains("script") && p.items[0].title.contains("Hi <b>"),
          "a title is plain text on one line; links to files, scripts and data are left out", said(p));
    QElapsedTimer t;
    auto quick = [&](const QByteArray& s, const QString& what) {
        t.start();
        const auto r = feeds::parse(s, at);
        check(t.elapsed() < 700, what, QString("%1 ms, %2 items").arg(t.elapsed()).arg(r.items.size()));
        return r;
    };
    QByteArray laughs = "<?xml version=\"1.0\"?><!DOCTYPE rss [<!ENTITY a \"hahahahaha\">";
    for (char c = 'b'; c <= 'j'; c++) { laughs += QByteArray("<!ENTITY ") + c + " \""; for (int i = 0; i < 10; i++) laughs += QByteArray("&") + char(c - 1) + ";"; laughs += "\">"; }
    auto l = quick(laughs + "]><rss><channel><title>&j;</title>" + item("&j;", "https://bad.example/1") + "</channel></rss>", "a billion laughs");
    check(l.title.size() <= 80 && std::all_of(l.items.begin(), l.items.end(), [](auto& i) { return i.title.size() <= 200; }), "none of which is told");
    quick("<!DOCTYPE rss [<!ENTITY x SYSTEM \"file:///etc/passwd\">]>" + rss(item("&x;", "https://bad.example/1")), "an entity from a file");
    const auto x = feeds::parse("<!DOCTYPE rss [<!ENTITY x SYSTEM \"file:///etc/passwd\">]><rss><channel><title>t</title>" + item("&x; so", "https://bad.example/1") + "</channel></rss>", at);
    check(!said(x).contains("root:"), "is not read", said(x));
    quick("<rss><channel>" + QByteArray("<a>").repeated(600000), "600,000 tags inside one another");
    quick("<rss><channel><item><title>" + QByteArray("<b>").repeated(600000), "the same in a title");
    quick("<rss><channel><item><title>" + QByteArray("&nbsp;").repeated(300000) + "</title><link>https://bad.example/</link></item></channel></rss>", "300,000 names of letters");
    QByteArray made = "<rss><channel><item><title>";
    for (int i = 0; i < 150000; i++) made += "&e" + QByteArray::number(i) + ";";
    quick(made + "</title></item></channel></rss>", "150,000 of them made up");
    QByteArray many;
    for (int i = 0; i < 12000; i++) many += item("&lt;b&gt;" + QByteArray("x &amp;amp; ").repeated(6) + QByteArray::number(i), "https://bad.example/" + QByteArray::number(i));
    check(quick(rss(many), "12,000 items").items.size() == feeds::MOST, "of which the first are read");
    quick("{\"version\":\"https://jsonfeed.org/version/1\",\"items\":" + QByteArray("[").repeated(900000), "JSON nested 900,000 deep");
}

int main(int argc, char** argv) {
    HomeScheme::declare();
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QApplication app(argc, argv);
    app.setApplicationName(APP);
    app.setQuitOnLastWindowClosed(false);
    kinds();
    harm();

    QTcpServer s;
    serve(&s);
    s.listen(QHostAddress::LocalHost);
    const QString base = QString("http://127.0.0.1:%1").arg(s.serverPort());
    const qint64 now = QDateTime::currentSecsSinceEpoch(), today = std::max(QDate::currentDate().startOfDay().toSecsSinceEpoch(), now - 60), last = feeds::Feeds::yesterday() + 5 * 3600;
    const QByteArray here = base.toLatin1();
    pages["/notes.xml"] = {200, rss(item("Why the &lt;b&gt;hare&lt;/b&gt; &amp;lt;i&amp;gt;pounds&amp;lt;/i&amp;gt;", here + "/n1", today) + item("Of yesterday", here + "/n2", last) + item("Long ago", here + "/n3", now - 9 * 86400)
                                + item("No date", here + "/n4")), "application/rss+xml", "ETag: \"one\"\r\nLast-Modified: Tue, 22 Dec 2026 05:10:00 GMT\r\nSet-Cookie: who=me\r\n", false};
    QByteArray much;
    for (int i = 0; i < 20; i++) much += item("Much " + QByteArray::number(i), here + "/m" + QByteArray::number(i), today - 1 - i);
    pages["/much.xml"] = {200, rss(much, "Speaks much"), "application/xml", "", false};
    pages["/huge.xml"] = {200, rss(QByteArray("<item></item>").repeated(300000)), "application/xml", "", false};
    pages["/slow.xml"] = {200, "", "", "", true};
    pages["/page"] = {200, "<!doctype html><title>Notes</title><link rel=\"stylesheet alternate\" type=\"text/css\" href=\"/x.css\"><link rel=\"alternate\" type=\"application/rss+xml\" title=\"All <b>notes</b>\" href=\"/notes.xml\">"
                           "<link rel=\"Alternate\" type=\"application/atom+xml\" title=\"Comments\" href=\"/much.xml\"><link rel=\"alternate\" type=\"application/rss+xml\" href=\"javascript:alert(1)\"><p>a page", "text/html", "", false};
    pages["/bare"] = {200, "<!doctype html><title>Bare</title><p>no feed", "text/html", "", false};
    {
        Browser b;
        b.selftest = true;
        b.news.changed = [&b] { Window::newsCame(b.news.news()); };
        auto* w = new Window(&b, false);
        auto* hidden = new Window(&b, true);
        w->show();
        check(b.news.news().isEmpty() && !port::html(false, {}).contains("class=\"news\""), "nothing is followed by itself, and the start page says nothing of it");
        auto open = [&](Window* in, const QString& url) {
            Tab* t = in->newTab(QUrl(url));
            until([&] { return !t->loading && !t->title.isEmpty() && t->view && !t->view->title().isEmpty(); });
            QTest::qWait(150);
            return t;
        };
        Tab* home = open(w, HOME_URL);
        Tab* dark = open(hidden, HOME_URL);
        js(w, "document.getElementById('q').value='half a wo'");

        // ---- the page's feed, found and followed
        open(w, base + "/bare");
        w->followHere();
        until([&] { return w->toast->text().contains("no feed"); });
        check(w->toast->text().contains("no feed") && b.news.followed.isEmpty(), "a page without one is said to have none", w->toast->text());
        open(w, base + "/page");
        check(asked.value("/notes.xml").isEmpty(), "a page's feed is not asked for until it is followed");
        w->toggleSitePanel();
        until([&] { return w->pageFeeds.second.size() == 2; });
        auto row = [&](Rows* in, const QString& text) -> Row* { for (Row& r : in->rows) if (r.text.contains(text)) return &r; return nullptr; };
        Row* f = row(w->siteRows, "follow: All notes");
        check(f && f->sw == 0 && row(w->siteRows, "follow: Comments") && w->pageFeeds.second.size() == 2, "the page's panel offers both, and no style sheet or script");
        if (f) { auto run = f->run; run(); }
        f = row(w->siteRows, "follow: All notes");
        check(f && f->sw == 1 && b.news.followed.size() == 1, "one press follows it");
        w->toggleSitePanel();
        const QString notes = base + "/notes.xml";
        check(until([&] { return b.news.states.value(notes).read; }), "it is asked at once", b.news.states.value(notes).wrong);
        const QByteArray first = asked.value("/notes.xml").value(0).toLower();
        check(!first.contains("cookie") && !first.contains("trawl") && !first.contains("dragnet") && !first.contains("qt") && first.contains("user-agent: mozilla/5.0\r\n"), "the question says nothing of who asks", first);
        check(readText(feeds::Feeds::file()).contains(notes + " Field Notes\n"), "the file has a line for it, with the feed's own name", readText(feeds::Feeds::file()));

        // ---- the start page
        const QString rows = b.news.news();
        check(rows.count("<a ") == 2 && rows.indexOf("Why the hare") < rows.indexOf("Of yesterday") && rows.contains("<small>yesterday</small>") && rows.contains("1 of 1 feed<") && !rows.contains("Long ago") && !rows.contains("No date"),
              "what came since yesterday, the newest first; what has no date is not called new at the first reading", rows);
        check(rows.contains("&lt;i&gt;pounds&lt;/i&gt;") && !rows.contains("<i>"), "a title's markup is shown, not obeyed", rows);
        w->select(home);
        until([&] { return js(w, "document.querySelectorAll('.news a').length").toInt() == 2; });
        const QString seen = js(w, "document.querySelectorAll('.news a').length+' '+document.querySelector('.news a span')?.textContent+' '+document.getElementById('q').value").toString();
        check(seen == "2 Why the hare <i>pounds</i> half a wo", "an open start page has it too, and what was being typed there is still there", seen);
        check(js(hidden, "document.querySelectorAll('.news').length").toInt() == 0 && !port::html(true, {}).contains("class=\"news\""), "a private window never shows it");
        Q_UNUSED(dark);

        // ---- one that speaks much, one too large, a dead one, a silent one
        QTcpServer gone;
        gone.listen(QHostAddress::LocalHost);
        const QString dead = QString("http://127.0.0.1:%1/feed").arg(gone.serverPort());
        gone.close();
        const QString huge = base + "/huge.xml", lost = base + "/lost.xml", page = base + "/bare", slow = base + "/slow.xml", muchAt = base + "/much.xml";
        for (const QString& u : {muchAt, huge, dead, lost, page, slow}) b.news.follow(u, "");
        b.news.follow("file:///etc/passwd", "no"), b.news.follow("javascript:alert(1)", "no"), b.news.follow(huge, "twice");
        check(b.news.followed.size() == 7, "only addresses of the web are followed, each once", QString::number(b.news.followed.size()));
        auto wrong = [&](const QString& u) { return b.news.states.value(u).wrong; };
        until([&] { return !wrong(huge).isEmpty() && !wrong(dead).isEmpty() && !wrong(lost).isEmpty() && !wrong(page).isEmpty() && b.news.states.value(muchAt).read; });
        check(wrong(huge) == "larger than 2 MB" && wrong(dead) == "cannot be reached" && wrong(lost) == "answers 404" && wrong(page) == "not a feed",
              "what is wrong with a feed is said in words", wrong(huge) + "," + wrong(dead) + "," + wrong(lost) + "," + wrong(page));
        until([&] { return !asked.value("/slow.xml").isEmpty(); });
        check(asked.value("/slow.xml").size() == 1, "a silent server holds nobody else up");
        const QString both = b.news.news();
        check(both.count("<a ") <= feeds::ROWS && both.count("Much ") == 3 && both.contains("Of yesterday") && both.contains("2 of 7 feeds"), "one that says much leaves room for the others", both);
        w->toast->hide();
        w->openDrawer("feeds");
        int marked = 0, broken = 0;
        for (Row& r : w->drawerRows->rows) marked += r.warn, broken += r.warn && r.dim.contains("cannot be reached");
        check(w->drawerRows->rows.size() == 7 && marked == 4 && broken == 1 && w->toast->isHidden(), "the drawer lists them all, the broken ones marked; no toast", QString("%1 rows, %2 marked").arg(w->drawerRows->rows.size()).arg(marked));

        if (const QString to = qEnvironmentVariable("SHOTS"); !to.isEmpty()) { w->resize(1300, 860); w->select(home); QTest::qWait(700); w->grab().save(to + "/feeds.png"); }

        // ---- once an hour, and only if it changed
        const int before = int(asked.value("/notes.xml").size());
        b.news.refresh();
        QTest::qWait(300);
        check(asked.value("/notes.xml").size() == before && asked.value("/lost.xml").size() == 1, "within the hour nobody is asked again, a broken one neither");
        auto later = [&](const QString& u) { b.news.states[u].asked -= feeds::HOUR + 1; b.news.refresh(); };
        const Answer kept = pages["/notes.xml"];
        pages["/notes.xml"] = {304, "", "application/xml", "", false};
        later(notes);
        until([&] { return asked.value("/notes.xml").size() == before + 1; });
        QTest::qWait(200);
        const QByteArray again = asked.value("/notes.xml").last().toLower();
        check(again.contains("if-none-match: \"one\"") && again.contains("if-modified-since: tue, 22 dec 2026 05:10:00 gmt") && !again.contains("cookie"), "an hour later: only if it changed, and the cookie it gave is not brought back", again);
        check(b.news.states.value(notes).items.size() == 4 && wrong(notes).isEmpty() && b.news.news().contains("Of yesterday"), "\"nothing new\" leaves what there was");
        pages["/notes.xml"] = {500, "", "text/plain", "", false};
        later(notes);
        until([&] { return !wrong(notes).isEmpty(); });
        check(wrong(notes) == "answers 500" && b.news.states.value(notes).items.size() == 4, "and so does a bad day of the server's");
        pages["/notes.xml"] = kept;
        pages["/notes.xml"].body.replace("<item><title>No date", item("New without a date", here + "/n5") + item("From the future", here + "/n6", now + 9 * 86400) + "<item><title>No date");
        later(notes);
        until([&] { return b.news.states.value(notes).items.size() == 6; });
        QStringList fresh;
        for (auto& n : b.news.fresh()) if (n.site == "Field Notes") fresh << n.item.title;
        check(wrong(notes).isEmpty() && fresh.contains("New without a date") && fresh.contains("From the future") && !fresh.contains("No date"), "without a date, or with one to come: new when first seen", fresh.join(","));
        qint64 most = 0;
        for (auto& n : b.news.fresh()) most = std::max(most, n.item.when);
        check(most <= QDateTime::currentSecsSinceEpoch(), "nothing is from tomorrow");

        // ---- kept, turned off, let go
        {
            feeds::Feeds other;
            check(other.followed == b.news.followed && other.states.value(notes).items.size() == 6 && other.states.value(notes).etag == "\"one\"" && other.states.value(huge).wrong == "larger than 2 MB", "after a restart it all is there");
        }
        port::news = [&b] { return b.news.news(); };              // which that one took with it
        S.set("feeds", false);
        const int off = int(asked.value("/notes.xml").size());
        later(notes);
        QTest::qWait(300);
        w->fillDrawer();
        check(asked.value("/notes.xml").size() == off && row(w->drawerRows, "nothing is fetched"), "turned off, nothing is asked, and the drawer says so");
        S.set("feeds", true);
        Row* d = row(w->drawerRows, "Field Notes");
        if (d && !d->acts.empty()) { auto run = d->acts[0].run; run(); }
        check(!b.news.follows(notes) && !readText(feeds::Feeds::file()).contains(notes) && !readText(feeds::Feeds::stateFile()).contains("n5") && !b.news.news().contains("hare"), "let go with a press, and nothing of it is kept");
        const Marks all = b.news.followed;
        for (auto& m : all) b.news.stop(m.first);
        until([&] { return js(w, "document.querySelectorAll('.news').length").toInt() == 0; });
        check(b.news.news().isEmpty() && js(w, "document.querySelectorAll('.news').length").toInt() == 0 && js(w, "document.getElementById('q').value").toString() == "half a wo", "with the last of them the rows leave the start page");

        // ---- the command
        Tab* site = open(w, base + "/page");
        Q_UNUSED(site);
        w->followHere();
        until([&] { return b.news.followed.size() == 1; });
        const bool on = b.news.follows(notes);
        w->followHere();
        until([&] { return b.news.followed.isEmpty(); });
        check(on && b.news.followed.isEmpty() && w->toast->text().startsWith("not followed any more"), "the command follows the first, and lets go of it", w->toast->text());
        while (!Window::all.isEmpty()) delete Window::all.last();
        b.news.follow(slow, "");
        until([&] { return asked.value("/slow.xml").size() > 1; }, 3000);
    }                                                             // the program ends while one is being asked
    puts(bad ? "TRAWL'S FEEDS FAILED" : "TRAWL's feeds passed");
    return bad ? 1 : 0;
}
