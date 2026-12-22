// test_find.cpp — what a launcher is told (find.hpp): open tabs and bookmarks by words, over the socket and from the
// file, and never a word of a private window or of the history. Run by test_window.sh.
#define main trawl_main
#include "../src/trawl.cpp"
#undef main

#include <QElapsedTimer>
#include <QTest>

static int bad = 0;
static void check(bool good, const QString& what, const QString& got = {}) {
    printf("%s  %s%s\n", good ? "ok  " : "FAIL", qPrintable(what), good || got.isEmpty() ? "" : qPrintable("   (" + got + ")"));
    fflush(stdout);
    if (!good) bad++;
}
static QString said(const QJsonObject& o) {
    QStringList s;
    for (auto v : o.value("found").toArray()) s << v.toObject().value("kind").toString() + " " + v.toObject().value("title").toString();
    return s.join(" | ");
}

int main(int argc, char** argv) {
    HomeScheme::declare();
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QApplication app(argc, argv);
    app.setApplicationName(APP);
    app.setQuitOnLastWindowClosed(false);
    {
        Browser b;
        b.selftest = true;
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        for (int i = 0; i < 9; i++) b.history.pages[QString("https://field.example/%1").arg(i)] = {QString("https://field.example/%1").arg(i), QString("Hare field %1").arg(i), 1 + i, now - 60};
        b.history.pages["https://moon.example/"] = {"https://moon.example/", "The hare in the moon", 50, now - 86400};
        saveBookmarks({{"https://moon.example/", "Moon hare"}, {"https://fox.example/", "Fox"}, {"file:///home/hare.txt", "Hare file"}});

        // pages of their own, nothing is asked of the network
        auto tab = [](Window* w, const QString& title, const QString& url, qint64 used) {
            Tab* t = w->newTab(QUrl(HOME_URL), false);
            for (int i = 0; i < 200 && (t->loading || t->title.isEmpty()); i++) QTest::qWait(20);        // what it loads comes with a name and an address too
            QTest::qWait(100);
            t->title = title, t->url = QUrl(url), t->used = used;
            return t;
        };
        auto* one = new Window(&b, false);
        auto* two = new Window(&b, false);
        auto* hidden = new Window(&b, true);
        one->show();
        one->newTab(QUrl(HOME_URL));
        Tab* burrow = tab(one, "Hare burrow", "http://127.0.0.1:9/burrow/a b?q=ą", now - 9);
        Tab* late = tab(two, "Hare, lately", "http://127.0.0.1:9/late", now - 1);
        tab(two, "Hare burrow", "http://127.0.0.1:9/burrow/a b?q=ą", now - 90);
        tab(hidden, "Secret hare", "http://127.0.0.1:9/secret", now);

        QJsonObject got = find::answer("hare");
        check(said(got) == "tab Hare, lately | tab Hare burrow | bookmark Moon hare",
              "tabs by when they were used, then a bookmark of the web; an address once", said(got));
        check(!QJsonDocument(got).toJson().contains("ecret"), "the private window is not in it");
        check(!QJsonDocument(got).toJson().contains("field") && said(find::answer("field")).isEmpty(), "nor is the history, not even when asked for by name");
        check(said(find::answer("secret")).isEmpty() && said(find::answer("")).isEmpty() && said(find::answer("  ")).isEmpty(), "not when asked for by name; no words, no answer");
        check(said(find::answer("127 burrow")) == "tab Hare burrow", "every word, in the title or the address");

        // ---- over the socket
        QLocalServer questions;
        find::listen(&questions);
        check((QFileInfo(find::socketPath()).permissions() & (QFile::ReadGroup | QFile::WriteGroup | QFile::ReadOther | QFile::WriteOther)) == 0, "the socket is its owner's alone");
        QLocalSocket sock;
        sock.connectToServer(find::socketPath());
        QElapsedTimer t;
        auto ask = [&](const QByteArray& lines, int answers) {
            sock.write(lines);
            QByteArray in;
            t.start();
            while (in.count('\n') < answers && t.elapsed() < 4000) { QTest::qWait(1); in += sock.readAll(); }
            return in.split('\n').mid(0, answers);
        };
        auto a = ask("{\"words\":\"fox\"}\n{\"words\":\"mo", 1);
        auto c = ask("on\"}\nnonsense\n{\"words\":\"lately\"}\n", 3);
        check(said(QJsonDocument::fromJson(a.value(0)).object()) == "bookmark Fox", "a question is answered", a.value(0));
        check(QJsonDocument::fromJson(c.value(0)).object().value("words") == "moon" && said(QJsonDocument::fromJson(c.value(1)).object()).isEmpty() && said(QJsonDocument::fromJson(c.value(2)).object()) == "tab Hare, lately",
              "one cut in two, one that is none, several at once: each has its line and its words", c.join(" / "));
        Marks many = loadBookmarks();
        for (int i = 0; i < 5000; i++) many.append({QString("https://many.example/%1/some/longer/address").arg(i), "One of very many"});
        saveBookmarks(many);
        ask("{\"words\":\"moon hare\"}\n", 1);
        check(t.elapsed() < 150, "with very many bookmarks too, before the next key is pressed", QString("%1 ms").arg(t.elapsed()));
        printf("      %lld ms with %lld bookmarks\n", (long long)t.elapsed(), (long long)many.size());

        // ---- going there
        const int tabs = one->tabs().size();
        find::go(one, "http://127.0.0.1:9/burrow/a%20b?q=%C4%85");
        check(one->now == burrow && one->tabs().size() == tabs && two->tabs().size() == 2, "the open tab is gone to, the one last used");
        find::go(one, "http://127.0.0.1:9/late");
        check(two->now == late && two->isVisible(), "in the window it is in, which comes forward");
        find::go(one, "http://127.0.0.1:9/secret");
        check(one->tabs().size() == tabs + 1 && one->now->url.toString() == "http://127.0.0.1:9/secret" && hidden->tabs().size() == 1, "a private tab is not known: a new one instead");
        const int all = one->tabs().size();
        for (const char* odd : {"file:///etc/hostname", "javascript:alert(1)", "data:text/html,x", "view-source:http://127.0.0.1:9/", "two words", "http://", APP ":home2"}) find::go(one, odd);
        check(one->tabs().size() == all && two->tabs().size() == 2 && hidden->tabs().size() == 1, "nothing but a web page is opened from outside", QString::number(one->tabs().size() - all));
        while (!Window::all.isEmpty()) delete Window::all.last();
    }
    puts(bad ? "TRAWL'S FINDING FAILED" : "TRAWL's finding passed");
    return bad ? 1 : 0;
}
