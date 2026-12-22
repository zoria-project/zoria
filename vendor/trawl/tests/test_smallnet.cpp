// test_smallnet.cpp — gemini:// and gopher:// (src/smallnet.hpp) against servers of its own on this machine. Run by
// test_window.sh. SHOTS=DIR keeps pictures.
#define main trawl_main
#include "../src/trawl.cpp"
#undef main

#include <QSslServer>
#include <QTcpServer>
#include <QTest>

static int bad = 0;
static void check(bool good, const QString& what, const QString& got = {}) {
    printf("%s  %s%s\n", good ? "ok  " : "FAIL", qPrintable(what), good || got.isEmpty() ? "" : qPrintable("   (" + got.left(300) + ")"));
    fflush(stdout);
    if (!good) bad++;
}
static bool until(std::function<bool()> done, int ms = 6000) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) { if (done()) return true; QTest::qWait(15); }      // once is enough: the next page may already be on its way
    return done();
}
static QByteArray PNG;

// one line in, an answer out; what was asked is written down
struct Server {
    QSslServer tls;
    QTcpServer open;
    QStringList asked;
    std::function<QByteArray(const QString&)> answer;
    int met = 0;
    void listen(QTcpServer* s, quint16 port = 0) {
        QObject::connect(s, &QTcpServer::pendingConnectionAvailable, s, [this, s] {
            while (auto* c = s->nextPendingConnection()) {
                met++;
                QObject::connect(c, &QTcpSocket::disconnected, c, &QObject::deleteLater);
                auto read = [this, c] {
                    QByteArray in = c->property("in").toByteArray() + c->readAll();
                    c->setProperty("in", in);
                    if (!in.endsWith("\r\n") || c->property("told").toBool()) return;
                    c->setProperty("told", true);
                    in.chop(2);
                    asked << QString::fromUtf8(in);
                    const QByteArray out = answer(asked.last());
                    if (out == "silence") return;
                    c->write(out);
                    c->disconnectFromHost();
                };
                QObject::connect(c, &QTcpSocket::readyRead, c, read);
                read();
            }
        });
        s->listen(QHostAddress::LocalHost, port);
    }
    void key(const char* crt, const char* k) {
        QFile a(qEnvironmentVariable(crt)), b(qEnvironmentVariable(k));
        check(a.open(QIODevice::ReadOnly) && b.open(QIODevice::ReadOnly), "a certificate to test with");
        QSslConfiguration c = QSslConfiguration::defaultConfiguration();
        c.setLocalCertificate(QSslCertificate(a.readAll())), c.setPrivateKey(QSslKey(b.readAll(), QSsl::Rsa));
        tls.setSslConfiguration(c);
    }
};

int main(int argc, char** argv) {
    HomeScheme::declare();
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QApplication app(argc, argv);
    app.setApplicationName(APP);
    app.setQuitOnLastWindowClosed(false);
    T = apptheme::load();
    QDir().mkpath(configDir()), QDir().mkpath(dataDir());
    app.setStyleSheet(sheet());
    { QImage i(40, 30, QImage::Format_RGB32); i.fill(Qt::red); QBuffer b(&PNG); b.open(QIODevice::WriteOnly); i.save(&b, "PNG"); }

    Server gem, go;
    int web = 0;
    gem.key("TEST_CERT", "TEST_KEY");
    gem.listen(&gem.tls), go.listen(&go.open);
    const QString G = QString("gemini://127.0.0.1:%1").arg(gem.tls.serverPort()), P = QString("gopher://127.0.0.1:%1").arg(go.open.serverPort());
    QTcpServer http;
    QObject::connect(&http, &QTcpServer::newConnection, [&] {
        while (auto* c = http.nextPendingConnection()) QObject::connect(c, &QTcpSocket::readyRead, c, [&, c] {
            const QByteArray in = c->readAll(), path = in.split(' ').value(1);
            web++;
            QByteArray body = "<title>web</title><style>a{position:absolute;left:20px;top:20px;width:300px;height:40px}</style><a id=l href='" + G.toUtf8() + "/'>to gemini</a>";
            if (path == "/parts") body = "<title>parts</title><img src='" + G.toUtf8() + "/pic.png'><iframe src='" + G.toUtf8() + "/'></iframe><iframe src='" + P.toUtf8() + "/1/'></iframe><script src='" + P.toUtf8() + "/0/x.js'></script><script>window.got=[];fetch('" + G.toUtf8() + "/').then(r=>got.push('fetched'),e=>got.push('refused'))</script>";
            if (path == "/jump") body = "<title>jump</title><script>setTimeout(()=>location.href='" + G.toUtf8() + "/',100)</script>";
            c->write(path == "/away" ? "HTTP/1.1 302 Found\r\nLocation: " + G.toUtf8() + "/\r\nContent-Length: 0\r\nConnection: close\r\n\r\n" : "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
            c->disconnectFromHost();
        });
    });
    http.listen(QHostAddress::LocalHost);
    const QString W = QString("http://127.0.0.1:%1").arg(http.serverPort());

    gem.answer = [&](const QString& a) -> QByteArray {
        const QUrl u(a);
        const QString p = u.path();
        if (p == "/") return "20 text/gemini\r\n# Harbour log\n\nA small place for tides, nets and weather. No scripts, no pictures that follow you.\n\n=> /log/22 22 December, fog until noon\n=> log/19\t19 December, a new net\n=> " + P.toUtf8() + "/0/lighthouse The old lighthouse, a history\n=> " + W.toUtf8() + "/ Our web page\n";
        if (p == "/log/22") return "20 text/gemini; charset=utf-8\r\n# Fog — gęsta mgła\n";
        if (p == "/evil") return "20 text/gemini\r\n# <script>window.hacked=1</script>\n<img src=x onerror=window.hacked=2>\n=> javascript:window.hacked=3 press\n=> data:text/html,<script>1</script> data\n=> trawl:home home\n=> file:///etc/passwd file\n=> /a\"onmouseover=\"window.hacked=4 quote\n```\n</pre><script>window.hacked=5</script>\n```\n* one\n* two\n> said\n## Two\n";
        if (p == "/html") return "20 text/html\r\n<script>window.hacked=1</script><h1>hi</h1>";
        if (p == "/svg") return "20 image/svg+xml\r\n<svg xmlns='http://www.w3.org/2000/svg'><script>window.hacked=1</script></svg>";
        if (p == "/pic.png") return "20 image/png\r\n" + PNG;
        if (p == "/latin") return "20 text/plain; charset=iso-8859-1\r\ncaf\xe9";
        if (p == "/ask") return u.hasQuery() ? "20 text/plain\r\nyou said " + u.query(QUrl::FullyEncoded).toUtf8() : QByteArray("10 What is the word?\r\n");
        if (p == "/secret") return u.hasQuery() ? "20 text/plain\r\nyou whispered " + u.query(QUrl::FullyEncoded).toUtf8() : QByteArray("11 The password?\r\n");
        if (p.startsWith("/hop")) { const int n = p.mid(4).toInt(); return n ? "30 /hop" + QByteArray::number(n - 1) + "\r\n" : QByteArray("20 text/plain\r\narrived"); }
        if (p == "/loop") return "31 /loop\r\n";
        if (p == "/out") return "30 " + W.toUtf8() + "/\r\n";
        if (p == "/cert") return "60 Who are you?\r\n";
        if (p == "/gone") return "51 <b>No such page</b>\r\n";
        if (p == "/big") return "20 text/plain\r\n" + QByteArray(300000, 'x');
        if (p == "/slow") return "silence";
        if (p == "/junk") return "HTTP/1.1 400 Bad Request\r\n\r\n";
        return "51 none\r\n";
    };
    go.answer = [&](const QString& a) -> QByteArray {
        const QByteArray here = "\t127.0.0.1\t" + QByteArray::number(go.open.serverPort()) + "\r\n";
        if (a.isEmpty() || a == "/") return "iWelcome to   the <b>lighthouse</b>\t\t\t\r\n0A history\t/lighthouse" + here + "1More\t/more" + here + "7Look for\t/find" + here + "IPicture\t/pic" + here + "9A file\t/file.bin" + here + "hWeb\tURL:" + W.toUtf8() + "/" + here + "hBad\tURL:javascript:alert(1)" + here + "8Telnet\t/" + here + ".\r\n";
        if (a == "/lighthouse") return "Built in 1802.\r\n<script>window.hacked=1</script>\r\n.\r\n";
        if (a.startsWith("/find\t")) return "iYou looked for " + a.section('\t', 1).toUtf8() + "\t\t\t\r\n.\r\n";
        if (a == "/pic") return PNG;
        if (a == "/file.bin") return "\x01\x02\x03";
        return "3nothing here\t\t\t\r\n.\r\n";
    };

    {
        Browser b;
        b.selftest = true;
        S.o["lists"] = QJsonArray{};
        openWindows(&b);
        Window* w = Window::all.value(0);
        w->resize(1100, 700);
        w->show();
        auto js = [&](const QString& code) {
            auto got = std::make_shared<QVariant>();
            auto have = std::make_shared<bool>(false);
            w->view()->page()->runJavaScript(code, QWebEngineScript::ApplicationWorld, [got, have](const QVariant& v) { *got = v, *have = true; });
            until([have] { return *have; }, 800);      // a page being changed for another never answers: asked again by whoever waits
            return *got;
        };
        auto text = [&] { return js("document.body?document.body.innerText:''").toString(); };
        auto shows = [&](const char* s) { return until([&] { return !w->now->loading && text().contains(QString::fromUtf8(s)); }, 5000); };
        auto open = [&](const QString& u, const char* s) {      // of the new page, not of the one before it
            bool began = false;
            auto c = QObject::connect(w->view(), &QWebEngineView::loadStarted, w, [&] { began = true; });
            w->navigate(u);
            until([&] { return began; }, 2000);
            QObject::disconnect(c);
            return shows(s);
        };
        auto shot = [&](const char* n) { if (qEnvironmentVariableIsSet("SHOTS")) { QTest::qWait(500); w->grab().save(qEnvironmentVariable("SHOTS") + "/" + n + ".png"); } };
        auto hacked = [&] {
            auto got = std::make_shared<QVariant>();
            auto have = std::make_shared<bool>(false);
            w->view()->page()->runJavaScript("window.hacked||0", [got, have](const QVariant& v) { *got = v, *have = true; });
            until([have] { return *have; }, 1500);
            return got->toInt();
        };

        auto press = [&](int n) {                                // with the mouse: the engine skips on the way back what a script opened
            const QStringList at = js(QString("(r=>r.left+20+','+(r.top+r.height/2))(document.links[%1].getBoundingClientRect())").arg(n)).toString().split(',');
            QTest::qWait(700);                                   // no press is taken before the first picture
            QTest::mouseClick(w->view()->focusProxy(), Qt::LeftButton, {}, QPoint(int(at.value(0).toDouble()), int(at.value(1).toDouble())));
        };

        // ---- gemini
        check(open(G, "Harbour log"), "a gemini page is shown", text());
        check(w->now->title == "Harbour log" && w->now->url.scheme() == "gemini", "with its first heading as the title", w->now->title);
        check(smallnet::words(w->now->url) == "key seen for the first time", "the key is new", smallnet::words(w->now->url));
        check(gem.asked.last() == G + "/", "the server gets the whole address", gem.asked.last());
        check(js("[...document.links].map(a=>a.parentNode.innerText).join('|')").toString() == "⇒ 22 December, fog until noon|⇒ 19 December, a new net|⇒ The old lighthouse, a history gopher|⇒ Our web page http", "links out of gemini say where to", js("[...document.links].map(a=>a.parentNode.innerText).join('|')").toString());
        shot("gemini");
        w->view()->reload();
        check(until([&] { return smallnet::words(w->now->url) == "key seen before"; }), "at the second visit it is known", smallnet::words(w->now->url));
        check(until([&] { return w->address->note == "key seen before" && !w->now->loading; }) && w->status->words().contains("encrypted"), "and the window says so beside the address", w->address->note + " " + w->status->words());
        shows("Harbour log");
        press(0);
        check(shows("gęsta mgła"), "a link inside goes on", text());
        w->view()->back();
        check(shows("Harbour log"), "and back", text());
        press(2);
        check(shows("Built in 1802.") && w->now->url.scheme() == "gopher", "from gemini to gopher", text());
        w->view()->back();
        shows("Harbour log");
        press(3);
        check(until([&] { return w->now->title == "web"; }), "and to the web");

        check(open(G + "/evil", "said"), "a page that tries things", text());
        QTest::qWait(300);
        check(hacked() == 0 && js("document.scripts.length+document.images.length").toInt() == 0, "runs nothing of its own", QString::number(hacked()));
        check(js("[...document.links].map(a=>a.protocol).join()").toString() == "gemini:", "and links only where TRAWL goes", js("[...document.links].map(a=>a.href).join()").toString());
        check(js("document.querySelectorAll('ul li').length+','+document.querySelectorAll('blockquote').length+','+document.querySelectorAll('h2').length+','+document.querySelectorAll('pre').length").toString() == "2,1,1,1", "lists, quotes, headings and drawings");
        check(open(G + "/html", "<h1>hi</h1>") && hacked() == 0, "HTML from there is shown as it is written", text());
        check(open(G + "/latin", "café"), "another alphabet", text());
        w->navigate(G + "/pic.png");
        check(until([&] { return js("document.images.length?document.images[0].naturalWidth:0").toInt() == 40; }), "a picture is shown alone");
        const auto had = b.downloads.size();
        w->navigate(G + "/svg");
        check(until([&] { return b.downloads.size() > had; }) && hacked() == 0, "a drawing that could hold scripts is a file, not a page", QString::number(b.downloads.size()));

        // ---- asked for a line
        check(open(G + "/ask", "What is the word?"), "a server that asks", text());
        js("document.querySelector('input').value='two words & 1+1=żółć'");
        shot("gemini-ask");
        js("document.querySelector('button').click()");
        check(shows("you said two%20words%20%26%201%2B1%3D%C5%BC%C3%B3%C5%82%C4%87"), "gets the line, encoded once", text());
        open(G + "/secret", "The password?");
        check(js("document.querySelector('input').type").toString() == "password", "a secret one is typed unseen");
        js("document.querySelector('input').value='hush now'"), js("document.querySelector('button').click()");
        check(shows("you whispered hush%20now") && !w->now->url.toString().contains("hush"), "and is not in the address", w->now->url.toString());
        bool kept = false;
        for (auto i = b.history.pages.begin(); i != b.history.pages.end(); ++i) if (i.key().contains("hush") || i.key().contains("trawl-")) kept = true;
        check(!kept, "nor in the history");

        // ---- sent on
        check(open(G + "/hop5", "arrived") && w->now->url.path() == "/hop0", "five times sent on is fine", w->now->url.toString() + text());
        check(open(G + "/hop6", "sent you on 5 times"), "the sixth is not", text());
        const int before = web;
        check(open(G + "/out", "out of gemini") && web == before && js("document.links.length").toInt() == 1, "out of gemini nobody is sent without a press", text());

        // ---- what does not go well
        check(open(G + "/cert", "TRAWL has none to give yet"), "a server that wants a certificate gets a sentence", text());
        check(open(G + "/gone", "<b>No such page</b>"), "an error in the server's words", text());
        check(open(G + "/junk", "did not answer the way"), "something else at that port", text());
        check(open("gemini://127.0.0.1:1/", "could not be reached"), "nobody there", text());
        smallnet::limits.text = 100000;
        check(open(G + "/big", "larger than TRAWL takes"), "too large", text().left(80));
        smallnet::limits.text = 4 << 20, smallnet::limits.idle = 700;
        check(open(G + "/slow", "stopped answering"), "too slow", text());
        smallnet::limits.idle = 20000;
        check(open(G + "/" + QString(1100, 'a'), "longer than a gemini server takes"), "too long an address", text());
        const auto told = gem.asked.size();
        w->navigate("gemini://me:pw@127.0.0.1:" + QString::number(gem.tls.serverPort()) + "/");
        QTest::qWait(700);
        check(gem.asked.size() == told || !gem.asked.last().contains("pw"), "a name and a password are not sent", gem.asked.last());

        // ---- another key
        gem.tls.close();
        const quint16 port = quint16(QUrl(G).port());
        Server other;
        other.key("TEST_CERT2", "TEST_KEY2");
        other.answer = gem.answer;
        other.listen(&other.tls, port);
        check(open(G + "/log/22", "shows another key") && other.asked.isEmpty(), "another key: asked about, with nothing sent", text());
        check(smallnet::words(w->now->url) == "another key", "and said beside the address");
        shot("gemini-key");
        open(G + "/evil", "shows another key");
        check(other.asked.isEmpty(), "asking again changes nothing");
        open(G + "/log/22", "shows another key");
        js("document.querySelector('button').click()");
        check(shows("gęsta mgła") && other.asked.size() == 1, "trusted when told to", text());
        check(readText(smallnet::keysFile()).contains("127.0.0.1") && !readText(smallnet::keysFile()).contains("gopher"), "and remembered");

        // ---- gopher
        check(open(P, "Welcome to   the <b>lighthouse</b>"), "a gopher menu", text());
        shot("gopher");
        check(js("[...document.links].map(a=>a.parentNode.innerText).join('|')").toString() == "⇒ A history text|⇒ More|⇒ Look for search|⇒ Picture picture|⇒ A file file|⇒ Web http" && !text().contains("alert(1) http"), "with its links", js("[...document.links].map(a=>a.parentNode.innerText).join('|')").toString());
        check(smallnet::words(w->now->url) == "not encrypted", "it says it is not encrypted");
        check(w->address->warn == "not encrypted" && w->status->words().contains("not encrypted"), "in the window too", w->address->warn + " " + w->status->words());
        js("document.links[0].click()");
        check(shows("Built in 1802.") && text().contains("<script>") && !text().contains("\n.") && hacked() == 0, "a text", text());
        w->navigate(P);
        shows("Welcome"), js("document.links[2].click()"), shows("Words to look for");
        js("document.querySelector('input').value='fog & sea'"), js("document.querySelector('button').click()");
        check(shows("You looked for fog & sea"), "a search", text());
        w->navigate(P + "/I/pic");
        check(until([&] { return js("document.images.length?document.images[0].naturalWidth:0").toInt() == 40; }), "a picture");
        const auto files = b.downloads.size();
        w->navigate(P + "/9/file.bin");
        check(until([&] { return b.downloads.size() > files; }), "a file is downloaded");
        const auto spoken = go.asked.size();
        const bool one = open(P + "/0/a%0d%0aFLUSHALL", "not an address"), two = open(P + "/0/a%09b", "not an address");
        check(one && two && go.asked.size() == spoken, "no second line can be slipped in", QString("%1 %2, asked %3 then %4: ").arg(one).arg(two).arg(spoken).arg(go.asked.size()) + go.asked.mid(spoken).join('|') + " " + text());
        check(open("gopher://127.0.0.1:6379/0FLUSHALL", "Another kind of server") && open("gopher://127.0.0.1:25/0x", "Another kind of server"), "nor another service be spoken to", text());

        auto connection = [&](const QString& u, const char* s) { open(u, s), w->fillSitePanel(); for (auto& r : w->siteRows->rows) if (r.text.startsWith("connection")) return r.text + " " + r.right; return QString(); };
        const QString plainly = connection(P, "Welcome"), known = connection(G + "/log/22", "gęsta");
        check(plainly.trimmed() == "connection: not encrypted" && known == "connection encrypted", "the site panel says whether it is encrypted", plainly + ", " + known);

        // ---- from the web
        const int met = other.met, heard = go.met;
        w->navigate(W + "/parts");
        until([&] { return w->now->title == "parts" && !w->now->loading; });
        QTest::qWait(900);
        check(other.met == met && go.met == heard, "a web page has nothing from there in it", QString("%1 %2").arg(other.met - met).arg(go.met - heard));
        QTest::qWait(700);
        w->navigate(W + "/jump");
        QTest::qWait(2200);
        check(other.met == met && w->now->url.scheme() == "http", "nor goes there by itself", w->now->url.toString());
        w->navigate(W + "/away");
        QTest::qWait(900);
        check(other.met == met, "nor is sent there by its server");
        w->navigate(W + "/");
        until([&] { return w->now->title == "web" && !w->now->loading; });
        QTest::qWait(700);
        QTest::mouseClick(w->view()->focusProxy(), Qt::LeftButton, {}, QPoint(100, 40));
        check(shows("Harbour log") && w->now->url.scheme() == "gemini", "a link pressed goes", w->now->url.toString());

        // ---- a private window
        const QString file = readText(smallnet::keysFile());
        Server third;
        third.key("TEST_CERT2", "TEST_KEY2");
        third.answer = gem.answer;
        third.listen(&third.tls);
        const QString H = QString("gemini://127.0.0.1:%1/").arg(third.tls.serverPort());
        Window* q = w->newWindow(true);
        q->newTab(QUrl(H));
        check(until([&] { return q->now->title == "Harbour log"; }) && readText(smallnet::keysFile()) == file, "a private window opens it and writes no key down");
        q->close();
    }
    printf("%s\n", bad ? "failed" : "all good");
    fflush(stdout);
    _exit(bad ? 1 : 0);
}
