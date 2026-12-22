// test_passwords.cpp — the list under a sign-in field (src/passwords.hpp), against pages of its own on this machine and a
// stand-in keyring on a bus of its own. Run by test_window.sh. With TEST_REAL_KEYRING=1 whatever answers on that bus is
// used instead of the stand-in, and only what holds for any keyring is checked.
#define main trawl_main
#include "../src/trawl.cpp"
#undef main

#include <QDBusConnectionInterface>
#include <QDBusVirtualObject>
#include <QDirIterator>
#include <QSslKey>
#include <QSslServer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>

using namespace keyring;

static int bad = 0;
static void check(bool good, const QString& what, const QString& got = {}) {
    printf("%s  %s%s\n", good ? "ok  " : "FAIL", qPrintable(what), good || got.isEmpty() ? "" : qPrintable("   (" + got + ")"));
    fflush(stdout);
    if (!good) bad++;
}
static bool until(std::function<bool()> done, int ms = 6000) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) { if (done()) return true; QTest::qWait(15); }      // once is enough: the next page may already be on its way
    return done();
}

struct StandIn : QDBusVirtualObject {
    struct Item { Attributes at; QByteArray secret; QString label; };
    QDBusConnection bus;
    QMap<QString, Item> items;
    QMap<QString, Way> sessions;
    bool locked = false, silent = false, plainOnly = false, dismiss = false;
    int next = 0, given = 0, searches = 0, plain = 0;
    QStringList seen;
    Item one(const QString& user = "ala") const { for (auto& i : items) if (i.at.value("username") == user) return i; return {}; }
    explicit StandIn(const QDBusConnection& b) : bus(b) {}
    QString introspect(const QString&) const override { return {}; }
    static QVariant obj(const QString& p) { return QVariant::fromValue(QDBusObjectPath(p)); }
    static QVariant objs(const QStringList& l) { QList<QDBusObjectPath> o; for (auto& p : l) o << QDBusObjectPath(p); return QVariant::fromValue(o); }
    QString put(const QString& origin, const QString& user, const QByteArray& secret) {
        QString p = QString("/org/freedesktop/secrets/collection/login/i%1").arg(++next);
        items[p] = {{{"xdg:schema", Keyring::Schema}, {"origin", origin}, {"username", user}}, secret, origin};
        return p;
    }
    bool handleMessage(const QDBusMessage& m, const QDBusConnection&) override {
        const QString what = m.member(), at = m.path();
        const QVariantList a = m.arguments();
        seen << what;
        if (silent) return true;
        auto say = [&](const QVariantList& v) { bus.send(m.createReply(v)); return true; };
        auto refuse = [&](const char* e) { bus.send(m.createErrorReply(e, "no")); return true; };
        if (what == "OpenSession") {
            const QString s = QString("/org/freedesktop/secrets/session/s%1").arg(++next);
            if (a[0].toString() == "plain") { plain++; sessions[s] = {}; return say({QVariant::fromValue(QDBusVariant(QString())), obj(s)}); }
            if (plainOnly) return refuse("org.freedesktop.DBus.Error.NotSupported");
            const QByteArray mine = Way::noise(128);
            Way w;
            w.agree(mine, qdbus_cast<QDBusVariant>(a[1]).variant().toByteArray());
            sessions[s] = w;
            return say({QVariant::fromValue(QDBusVariant(Way::open(mine))), obj(s)});
        }
        if (what == "Close") { sessions.remove(at); return say({}); }
        if (what == "SearchItems") {
            searches++;
            const Attributes want = qdbus_cast<Attributes>(a[0]);
            QStringList l;
            for (auto i = items.begin(); i != items.end(); ++i) if (i->at.value("origin") == want.value("origin")) l << i.key();
            return say({objs(locked ? QStringList() : l), objs(locked ? l : QStringList())});
        }
        if (what == "Get") return say({QVariant::fromValue(QDBusVariant(QVariant::fromValue(locked ? Attributes() : items.value(at).at)))});
        if (what == "GetSecret") {
            if (locked) return refuse("org.freedesktop.Secret.Error.IsLocked");
            given++;
            const QString s = qdbus_cast<QDBusObjectPath>(a[0]).path();
            return say({QVariant::fromValue(sessions.value(s).wrap(s, items.value(at).secret))});
        }
        if (what == "ReadAlias") return say({obj("/org/freedesktop/secrets/collection/login")});
        if (what == "Unlock") return say({objs({}), obj(locked ? "/org/freedesktop/secrets/prompt/p1" : "/")});
        if (what == "Prompt") {
            say({});
            QTimer::singleShot(200, this, [this] {
                if (!dismiss) locked = false;
                QDBusMessage s = QDBusMessage::createSignal("/org/freedesktop/secrets/prompt/p1", "org.freedesktop.Secret.Prompt", "Completed");
                s << dismiss << QVariant::fromValue(QDBusVariant(objs({})));
                bus.send(s);
            });
            return true;
        }
        if (what == "CreateItem") {
            const Attributes n = qdbus_cast<Attributes>(qdbus_cast<QVariantMap>(a[0]).value("org.freedesktop.Secret.Item.Attributes"));
            const Secret s = qdbus_cast<Secret>(a[1]);
            QByteArray v;
            sessions.value(s.session.path()).unwrap(s, v);
            QString p;
            for (auto i = items.begin(); i != items.end(); ++i) if (i->at == n) p = i.key();
            if (p.isEmpty()) p = put(n.value("origin"), n.value("username"), v); else items[p].secret = v;
            return say({obj(p), obj("/")});
        }
        return refuse("org.freedesktop.DBus.Error.UnknownMethod");
    }
};

static QByteArray page(const QString& path) {
    const QByteArray css = "<style>body{margin:0}input{position:absolute;left:20px;width:300px;height:30px;padding:0;border:1px solid}</style>";
    const QByteArray log = "<script>window.log=[];for(const k of ['keydown','keyup','input','change','blur','focusout'])addEventListener(k,e=>log.push(k+(e.key||'')),true)</script>";
    if (path == "/login") return "<title>login</title>" + css + log + "<form><input id=q name=q style='top:300px' type=checkbox><input id=u style='top:20px'><input id=p type=password style='top:70px'></form>";
    if (path == "/name") return "<title>name</title>" + css + "<input id=u autocomplete=username style='top:20px'>";
    if (path == "/plain") return "<title>plain</title>" + css + "<input id=u type=email autocomplete=email style='top:20px'>";
    if (path == "/lure") return "<title>lure</title>" + css + "<input id=u style='top:20px'><input id=p type=password style='top:70px'><script>onmousedown=e=>{if(e.target.tagName!='INPUT'){e.preventDefault();p.focus()}}</script>";
    if (path == "/outer") return "<title>outer</title><style>body{margin:0}iframe{border:0;width:600px;height:200px}</style><iframe src=/login></iframe>";
    // sign-ins that go somewhere
    auto form = [&](const char* title, const char* to) { return "<title>" + QByteArray(title) + "</title>" + css + "<form method=post action=" + to + "><input id=u name=u style='top:20px'><input id=p name=p type=password style='top:70px'><input id=go type=submit style='top:120px'><a id=l href=/in style='position:absolute;left:20px;top:170px;width:300px;height:30px'>elsewhere</a></form>"; };
    if (path == "/signin") return form("signin", "/in");
    if (path == "/hops") return form("hops", "/hop");
    if (path == "/fails") return form("fails", "/again");
    if (path == "/again") return form("again", "/in");
    if (path == "/in") return "<title>in</title><p>welcome";
    if (path == "/hop") return "<title>hop</title><script>setTimeout(()=>location='/in',500)</script>";
    if (path == "/first") return "<title>first</title>" + css + "<form method=post action=/second><input id=u name=u autocomplete=username style='top:20px'></form>";
    if (path == "/second") return "<title>second</title>" + css + "<form method=post action=/in><input id=p name=p type=password style='top:70px'></form>";
    if (path == "/spa") return "<title>spa</title>" + css + "<div id=box><input id=u style='top:20px'><input id=p type=password style='top:70px'><input id=go type=button value=go style='top:120px' onclick=\"p.value='';setTimeout(()=>box.remove(),200)\"></div>";
    if (path == "/boxed") return "<title>boxed</title>" + css + "<input id=u style='top:20px'><input id=p type=password style='top:70px'>";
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
                const QString path = QString::fromLatin1(all.split(' ').value(1));
                const QByteArray body = page(path);
                const auto say = [=] {
                c->write("HTTP/1.1 " + QByteArray(body.isEmpty() ? "404 Not Found" : "200 OK") + "\r\nContent-Type: text/html\r\nContent-Length: " + QByteArray::number(body.size()) +
                         (path == "/boxed" ? "\r\nContent-Security-Policy: sandbox allow-scripts allow-forms" : "") + "\r\nConnection: close\r\n\r\n" + body);
                c->disconnectFromHost();
                };
                if (all.startsWith("POST")) QTimer::singleShot(40, c, say); else say();       // a sign-in takes a server a moment
            });
        }
    });
}

int main(int argc, char** argv) {
    HomeScheme::declare();
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QApplication app(argc, argv);
    app.setApplicationName(APP);
    app.setQuitOnLastWindowClosed(false);
    T = apptheme::load();
    QDir().mkpath(configDir()), QDir().mkpath(dataDir());
    app.setStyleSheet(sheet());
    const bool real = qEnvironmentVariableIsSet("TEST_REAL_KEYRING");

    // ---- which origins
    auto o = [](const char* u) { return Passwords::originOf(QUrl(u)); };
    check(o("https://Radio.example/x?y#z") == "https://radio.example" && o("https://radio.example:443/") == "https://radio.example" && o("https://radio.example:8443/") == "https://radio.example:8443", "the exact origin", o("https://Radio.example/x"));
    check(o("http://radio.example/").isEmpty() && o("http://127.0.0.1.radio.example/").isEmpty() && o("http://localhost.radio.example/").isEmpty() && o("file:///etc/passwd").isEmpty() && o("view-source:https://a.example/").isEmpty() && o("data:text/html,x").isEmpty() && o("about:blank").isEmpty(), "nothing on an open connection, a file or a made-up page");
    check(o("http://127.0.0.1:80/") == "http://127.0.0.1" && o("http://[::1]:8080/") == "http://[::1]:8080" && o("http://a.localhost/") == "http://a.localhost", "this machine's own addresses are fine", o("http://[::1]:8080/"));
    check(o("https://bücher.example/") == "https://xn--bcher-kva.example", "a name in other letters is written the way the engine does", o("https://bücher.example/"));

    QTcpServer http, other;
    serve(&http), serve(&other);
    http.listen(QHostAddress::LocalHost), other.listen(QHostAddress::LocalHost);
    const QString root = QString("http://127.0.0.1:%1").arg(http.serverPort());
    auto at = [&](const char* p) { return QUrl(root + p); };

    const QString address = qEnvironmentVariable("DBUS_SESSION_BUS_ADDRESS");
    QDBusConnection theirs = QDBusConnection::connectToBus(address, "stand-in");
    StandIn k(theirs);
    const QString odd = QString::fromUtf8("pa'ss\"\\ </script>\u2028 zażółć");
    {
        Browser b;
        b.selftest = true;
        S.o["lists"] = QJsonArray{};
        openWindows(&b);
        Window* w = Window::all.value(0);
        w->resize(1100, 760);
        w->show();
        Passwords* P = w->passwords;
        auto js = [&](const QString& code) {
            auto got = std::make_shared<QVariant>();
            auto have = std::make_shared<bool>(false);
            w->view()->page()->runJavaScript(code, [got, have](const QVariant& v) { *got = v, *have = true; });
            until([have] { return *have; }, 4000);
            return *got;
        };
        auto go = [&](const QUrl& u, const QString& title) {
            auto ended = std::make_shared<int>(0);               // the same address again looks loaded before it begins
            auto c = QObject::connect(w->view(), &QWebEngineView::loadFinished, w, [ended] { ++*ended; });
            w->go(u);
            const bool there = until([&] { return *ended > 0 && w->now->url == u && w->now->title == title && !w->now->loading; }, 9000);
            QObject::disconnect(c);
            until([&] { return js("performance.getEntriesByType('paint').length").toInt() > 0; }, 3000);     // the engine takes no press before the first picture
            QTest::qWait(100);
            return there;
        };
        auto press = [&](int x, int y) { QTest::mouseClick(w->view()->focusProxy(), Qt::LeftButton, {}, QPoint(x, y)); };
        auto keyTo = [&](Qt::Key c) { QTest::keyClick(w->view()->focusProxy(), c); };
        auto opens = [&] { return until([&] { return P->isOpen() && !P->list->rows[0].text.startsWith("asking"); }, 3000); };
        auto stays = [&] { QTest::qWait(700); return !P->isOpen(); };
        auto text = [&] { QStringList l; for (auto& r : P->list->rows) l << r.text + (r.right.isEmpty() ? "" : " [" + r.right + "]"); return l.join(" | "); };
        auto take = [&](int i) { QTest::qWait(400); QTest::mouseClick(P->list->viewport(), Qt::LeftButton, {}, P->list->visualItemRect(P->list->item(i)).center()); };
        auto values = [&] { return js("[u.value,typeof p=='undefined'||!p?'':p.value]").toStringList(); };
        auto shot = [&](const char* n) { if (qEnvironmentVariableIsSet("SHOTS")) { QTest::qWait(300); w->grab().save(qEnvironmentVariable("SHOTS") + "/" + n + ".png"); } };

        // ---- a sign-in typed by hand (this program under the name "offer")
        if (QString(argv[0]).endsWith("/offer")) {
            theirs.registerVirtualObject("/org/freedesktop/secrets", &k, QDBusConnection::SubPath);
            theirs.registerService(Keyring::Service);
            const QString port = QString("127.0.0.1:%1").arg(http.serverPort());
            auto type = [&](int y, const char* what) { press(300, y); QTest::keyClicks(w->view()->focusProxy(), what); };
            auto asks = [&] { return until([&] { return !w->noticeBar->isHidden(); }, 4000) ? w->noticeText->text() : QString("nothing"); };
            auto quiet = [&] { QTest::qWait(1500); return w->noticeBar->isHidden(); };
            auto title = [&](const char* t) { return until([&] { return w->now->title == t && !w->now->loading; }, 5000); };
            auto signIn = [&](const char* path, const char* name, const char* user, const char* pass) { go(at(path), name); type(35, user); type(85, pass); keyTo(Qt::Key_Return); };

            signIn("/signin", "signin", "ala", "first one");
            const QString one = asks();
            check(one == "Save the password for ala at " + port + "?", "a sign-in by Enter: asked on the next page", one + ", on " + w->now->title + " " + values().join("/"));
            shot("offer");
            check(title("in") && k.items.isEmpty() && P->holdsAny(), "nothing is kept before the answer");
            w->answer(0);
            check(until([&] { return k.items.size() == 1; }) && k.one().secret == "first one" && k.one().at.value("username") == "ala" && until([&] { return w->toast->text() == "saved in the keyring"; }) && !P->holdsAny(), "Save keeps it, whole, to the last key");
            signIn("/signin", "signin", "ala", "first one");
            check(title("in") && quiet() && !P->holdsAny(), "the same again: nothing to ask, and nothing is held");
            go(at("/signin"), "signin");
            press(300, 35), opens(), take(0);
            until([&] { return values().value(1) == "first one"; });
            press(300, 135);
            check(title("in") && quiet(), "nor for what TRAWL filled in");
            go(at("/signin"), "signin");
            js("u.value='eve';p.value='by a script';for(const e of [u,p])e.dispatchEvent(new InputEvent('input',{bubbles:true}));1");
            press(300, 135);
            check(title("in") && quiet(), "nor for what a script put there");
            go(at("/signin"), "signin");
            type(35, "ala"), type(85, "second one");
            keyTo(Qt::Key_Escape);
            press(300, 135);
            check(asks() == "Replace the password kept for ala at " + port + "?", "another password, by the button: asked to replace", w->noticeText->text());
            w->answer(1);
            QTest::qWait(300);
            check(k.items.size() == 1 && k.one().secret == "first one" && !P->holdsAny() && w->noticeBar->isHidden(), "Not now leaves the old one, and lets go of the new");
            signIn("/signin", "signin", "ala", "second one");
            asks(), w->answer(0);
            check(until([&] { return k.one().secret == "second one"; }) && k.items.size() == 1, "Replace replaces");

            signIn("/fails", "fails", "bea", "wrong");
            check(title("again") && quiet() && !P->holdsAny(), "asked for the password again by the page: it was wrong, so no question");
            go(at("/signin"), "signin");
            type(35, "bea"), type(85, "half typed");
            keyTo(Qt::Key_Escape);
            press(100, 185);
            check(title("in") && quiet(), "a link pressed instead is no sign-in");
            signIn("/hops", "hops", "bea", "hopping");
            check(title("in") && asks().startsWith("Save the password for bea"), "a page that hops on takes the question along", w->noticeText->text());
            w->answer(1);
            go(at("/first"), "first");
            type(35, "cleo"), keyTo(Qt::Key_Return);
            title("second");
            until([&] { return js("performance.getEntriesByType('paint').length").toInt() > 0; }, 3000);
            QTest::qWait(300);
            type(85, "in two steps"), keyTo(Qt::Key_Return);
            const QString two = asks();
            check(two == "Save the password for cleo at " + port + "?", "the name on one page, the password on the next", two + ", on " + w->now->title + " " + js("window.p?p.value:'-'").toString());
            w->answer(1);
            go(at("/spa"), "spa");
            type(35, "dana"), type(85, "no new page");
            keyTo(Qt::Key_Escape);
            press(300, 135);
            check(asks() == "Save the password for dana at " + port + "?", "a page that signs in without leaving, and empties the field first", w->noticeText->text());
            w->answer(0);
            check(until([&] { return k.items.size() == 2; }) && k.one("dana").secret == "no new page", "is kept whole too");
            press(500, 400);
            check(quiet(), "and is not asked about twice");

            // locked: known only once it is open
            k.locked = true;
            signIn("/signin", "signin", "ala", "third one");
            check(asks().startsWith("Save the password for ala"), "a locked keyring: asked all the same", w->noticeText->text());
            w->answer(0);
            check(until([&] { return w->noticeText->text().startsWith("Replace") && !w->noticeBar->isHidden(); }), "and once it is open, about replacing", w->noticeText->text());
            w->answer(1);
            k.silent = true, P->keys.patience = 600;
            signIn("/signin", "signin", "ala", "third one");
            check(title("in") && quiet() && !P->holdsAny(), "with no keyring to keep it in there is no question");
            k.silent = false, P->keys.patience = 6000;

            // two minutes, and the tab
            P->waits = 2500;
            signIn("/signin", "signin", "ala", "third one");
            asks();
            check(until([&] { return w->noticeBar->isHidden(); }, 4000) && !P->holdsAny() && w->notices.isEmpty(), "unanswered, it goes away with what it held");
            P->waits = 120000;
            Tab* old = w->now;
            w->newTab(at("/signin"));
            title("signin");
            QTest::qWait(900);
            type(35, "ala"), type(85, "third one"), keyTo(Qt::Key_Return);
            asks();
            w->removeTab(w->now);
            check(until([&] { return !P->holdsAny(); }, 2000) && w->notices.isEmpty(), "and with its tab");
            w->select(old);

            // never here
            signIn("/signin", "signin", "ala", "third one");
            asks(), w->answer(2);
            check(Passwords::neverAt(root) && !P->holdsAny(), "Never here is kept for the site");
            signIn("/signin", "signin", "ala", "fourth one");
            check(title("in") && quiet() && !P->holdsAny(), "and holds");
            w->fillSitePanel();
            auto row = [&]() -> Row { for (auto& r : w->siteRows->rows) if (r.text == "saving passwords") return r; return {}; };
            check(row().right == "never", "the site panel shows it", row().right);
            row().run();
            check(row().right == "ask" && !Passwords::neverAt(root), "and takes it back");

            // not in a private window, nor past a certificate warning
            Window* q = w->newWindow(true);
            q->resize(1100, 760);
            q->newTab(at("/signin"));
            until([&] { return q->now->title == "signin" && !q->now->loading; });
            QTest::qWait(1200);
            auto* z = q->view()->focusProxy();
            QTest::mouseClick(z, Qt::LeftButton, {}, QPoint(300, 85)), QTest::keyClicks(z, "a secret one"), QTest::keyClick(z, Qt::Key_Return);
            check(until([&] { return q->now->title == "in"; }) && (QTest::qWait(1500), q->noticeBar->isHidden()) && !q->passwords->holdsAny(), "a private window does not ask");
            q->close();
            Window::passedHosts << "127.0.0.1";
            signIn("/signin", "signin", "ala", "fifth one");
            check(title("in") && quiet() && !P->holdsAny(), "nor a page let past a certificate warning");
            QFile state(configDir() + "/state.json");
            QTest::qWait(1500);
            check(state.open(QIODevice::ReadOnly) && !state.readAll().contains(" one"), "and state.json has no password in it");
            printf("%s\n", bad ? "failed" : "all good");
            fflush(stdout);
            _exit(bad ? 1 : 0);
        }

        // ---- no keyring at all
        if (!real) {
            check(go(at("/login"), "login"), "the page is there");
            press(100, 35);
            check(opens() && text() == Keyring::Nobody, "without a keyring there is a sentence", text());
            keyTo(Qt::Key_Escape);
            check(!P->isOpen(), "Escape puts it away");
            theirs.registerVirtualObject("/org/freedesktop/secrets", &k, QDBusConnection::SubPath);
            check(theirs.registerService(Keyring::Service), "the stand-in keyring answers");
        }

        // ---- saving
        go(at("/login"), "login");
        press(100, 35);
        check(opens() && text() == "save a new one in the keyring", "nothing kept: only the row that saves", text());
        take(0);
        check(until([&] { return text().startsWith("type the name"); }, 2000), "with nothing typed it says so", text());
        js("u.value='ala';p.value=" + QString::fromUtf8(QJsonDocument(QJsonArray{odd}).toJson(QJsonDocument::Compact)) + "[0]");
        take(1);
        check(until([&] { return w->toast->text() == "saved in the keyring"; }) && !P->isOpen(), "what is typed is saved", w->toast->text() + " / " + text());
        if (!real) check(k.items.size() == 1 && k.one().secret == odd.toUtf8() && k.one().at.value("origin") == root && k.one().at.value("username") == "ala", "whole, for this origin and name");
        go(at("/login"), "login");
        press(100, 35);
        check(opens() && text() == "ala [fill] | save a new one in the keyring", "and offered the next time", text());
        shot("passwords");
        check(values() == QStringList({"", ""}), "nothing is filled before the pick");
        take(0);
        check(until([&] { return values() == QStringList({"ala", odd}); }), "the pick fills both, whatever is in the password", values().join("/"));
        check(js("log.filter(x=>x=='input').length").toInt() == 2 && js("log.filter(x=>x=='change').length").toInt() == 2, "and the page hears it as typing");

        // ---- one that is kept already
        js("p.value='new one'");
        press(100, 35);
        opens();
        take(1);
        check(until([&] { return text().contains("replace the one kept for ala"); }, 2500), "over one that is kept it asks first", text());
        shot("passwords-replace");
        take(0);
        go(at("/login"), "login");
        press(100, 35), opens(), take(0);
        check(until([&] { return values().value(1) == odd; }), "left as it is, it is the old one", values().join("/"));
        js("p.value='new one'");
        press(100, 35), opens(), take(1);
        until([&] { return text().contains("replace the one kept"); }, 2500);
        w->toast->setText("");
        take(1);
        check(until([&] { return w->toast->text() == "saved in the keyring"; }), "replaced when told to");
        go(at("/login"), "login");
        press(100, 85), opens(), take(0);
        check(until([&] { return values() == QStringList({"ala", "new one"}); }), "and from the password's own field too", values().join("/"));

        // ---- another origin
        const QUrl far(QString("http://127.0.0.1:%1/login").arg(other.serverPort()));
        go(far, "login");
        press(100, 35);
        check(opens() && text() == "save a new one in the keyring", "another port is another origin", text());
        if (real) { printf("%s\n", bad ? "failed" : "all good"); fflush(stdout); _exit(bad ? 1 : 0); }

        // ---- the page cannot open it, nor tell
        k.items.clear();
        k.put(root, "ala", "one"), k.put(root, "zoe", "two");
        go(at("/login"), "login");
        k.searches = k.given = 0;
        js("p.focus();u.focus();u.click();for(const t of ['mousedown','mouseup','click','keydown','keyup'])u.dispatchEvent(new MouseEvent(t,{bubbles:true,clientX:50,clientY:35}))");
        check(stays() && k.searches == 0, "a script's focus and clicks open nothing, and the keyring is not asked");
        go(at("/lure"), "lure");
        press(500, 400);
        check(stays() && k.searches == 0 && js("document.activeElement.id").toString() == "p", "nor does a press elsewhere that the page turns into a focus");
        go(at("/plain"), "plain");
        press(100, 35);
        check(stays() && k.searches == 0, "a field that signs nobody in has no list");
        go(at("/outer"), "outer");
        press(100, 35);
        check(stays() && k.searches == 0, "nor has one in a frame");
        go(at("/boxed"), "boxed");
        press(100, 35);
        check(stays() && k.searches == 0, "nor one in a page its server put in a sandbox");
        auto told = [&](bool some) {                             // what a page sees of the list, with names kept and without
            if (!some) k.items.clear();
            go(at("/login"), "login");
            press(100, 35);
            opens();
            js("log.length=0");
            keyTo(Qt::Key_Down), keyTo(Qt::Key_Up), keyTo(Qt::Key_Escape);
            QTest::qWait(150);
            return js("JSON.stringify([log,document.activeElement.id,document.hasFocus(),Object.keys(window).filter(k=>/trawl/i.test(k)).length,'__trawl' in window])").toString();
        };
        const auto keep = k.items;
        const QString with = told(true), without = told(false);
        check(with == without && with.startsWith("[[],\"u\"") && with.endsWith("0,false]"), "a page is told the same with names kept and without: nothing", with + " " + without);
        k.items = keep;
        check(k.given == 0, "and no password left the keyring in all this", QString::number(k.given));

        // ---- the keyboard
        go(at("/login"), "login");
        press(400, 200);
        keyTo(Qt::Key_Tab), keyTo(Qt::Key_Tab);
        js("q.blur()");
        press(100, 35), opens();
        QTest::qWait(400);
        keyTo(Qt::Key_Down), keyTo(Qt::Key_Down), keyTo(Qt::Key_Return);
        check(until([&] { return values() == QStringList({"zoe", "two"}); }), "picked with the arrows and Enter", values().join("/"));
        go(at("/login"), "login");
        press(100, 35), opens();
        keyTo(Qt::Key_Tab);
        check(until([&] { return js("document.activeElement.id").toString() == "p"; }, 1500) && opens(), "a Tab into the next field opens it there");
        keyTo(Qt::Key_X);
        check(!P->isOpen() && until([&] { return values().value(1) == "x"; }, 1500), "typing by hand puts it away");
        press(100, 35);
        opens();
        QTest::mouseClick(P->list->viewport(), Qt::LeftButton, {}, P->list->visualItemRect(P->list->item(0)).center());
        QTest::qWait(300);
        check(values().value(1) == "x" && P->isOpen(), "a press as it appears picks nothing");
        w->newTab(at("/plain"));
        check(!P->isOpen(), "another tab puts it away");
        w->removeTab(w->now);

        // ---- two pages side by side
        go(at("/login"), "login");
        Tab* first = w->now;
        Tab* next = w->newTab(at("/login"), false);
        w->beside(next);
        until([&] { return next->view && next->view->isVisible() && next->title == "login" && !next->loading; });
        QTest::qWait(1200);
        for (Tab* t : {next, first}) {
            QTest::mouseClick(t->view->focusProxy(), Qt::LeftButton, {}, QPoint(100, 35));
            const bool there = opens();
            const QPoint corner = P->frame->mapTo(w, QPoint(0, 0)) - t->view->mapTo(w, QPoint(0, 0));
            check(there && w->now == t && corner.x() >= 0 && corner.x() < 40 && corner.y() > 40 && corner.y() < 70, "side by side, the list is under the field that was pressed", QString("%1 %2,%3").arg(there).arg(corner.x()).arg(corner.y()));
        }
        w->removeTab(next);
        w->select(first);

        // ---- the page goes on while the keyring thinks
        go(at("/login"), "login");
        press(100, 35), opens();
        QTest::qWait(400);
        P->list->rows[0].run();
        w->go(far);
        until([&] { return w->now->url == far && !w->now->loading; });
        QTest::qWait(500);
        check(values() == QStringList({"", ""}), "a pick does not follow to another origin", values().join("/"));

        // ---- the name first, the password on the next page
        k.given = 0;
        go(at("/name"), "name");
        press(100, 35), opens(), take(0);
        check(until([&] { return js("u.value").toString() == "ala"; }) && k.given == 0, "a page that asks for the name gets only that", js("u.value").toString());

        // ---- locked, slow, old
        k.locked = true;
        go(at("/login"), "login");
        press(100, 35);
        check(opens() && text().startsWith("the keyring is locked [unlock]"), "locked: a sentence, and a way to unlock", text());
        shot("passwords-locked");
        k.dismiss = true;
        take(0);
        check(until([&] { return text().startsWith("unlock it"); }, 1000) && until([&] { return text().startsWith("the keyring is locked"); }, 2500), "left locked, it says so again", text());
        k.dismiss = false;
        QTest::qWait(300);
        P->list->rows[0].run();
        check(until([&] { return text().startsWith("ala [fill] | zoe [fill]"); }, 2500), "unlocked, the names are there", text());
        keyTo(Qt::Key_Escape);
        k.silent = true, P->keys.patience = 900;
        press(100, 35);
        check(until([&] { return P->isOpen() && text().startsWith("asking"); }, 1500), "a slow keyring: it says it is asking", text());
        check(js("1+1").toInt() == 2 && until([&] { return text() == "the keyring does not answer"; }, 2500), "and then that nothing came", text());
        k.silent = false, k.plainOnly = true, k.plain = 0;
        press(100, 35), opens(), take(0);
        check(until([&] { return values() == QStringList({"ala", "one"}); }) && k.plain == 1, "a keyring without the key agreement is asked the plain way", values().join("/"));
        k.plainOnly = false;

        // ---- a private window
        Window* q = w->newWindow(true);
        q->resize(1100, 760);
        q->newTab(at("/login"));
        until([&] { return q->now->title == "login" && !q->now->loading; });
        QTest::qWait(1200);
        const auto before = k.items.size();
        QTest::mouseClick(q->view()->focusProxy(), Qt::LeftButton, {}, QPoint(100, 35));
        check(until([&] { return q->passwords->isOpen() && q->passwords->list->rows.size() == 3; }, 3000) && k.items.size() == before, "a private window offers what is kept, and saves nothing by itself");
        q->close();

        // ---- a certificate let past
        QFile crt(qEnvironmentVariable("TEST_CERT")), key(qEnvironmentVariable("TEST_KEY"));
        if (crt.open(QIODevice::ReadOnly) && key.open(QIODevice::ReadOnly)) {
            QSslServer tls;
            QSslConfiguration conf = QSslConfiguration::defaultConfiguration();
            conf.setLocalCertificate(QSslCertificate(crt.readAll()));
            conf.setPrivateKey(QSslKey(key.readAll(), QSsl::Rsa));
            tls.setSslConfiguration(conf);
            serve(&tls);
            tls.listen(QHostAddress::LocalHost);
            const QString there = QString("https://127.0.0.1:%1").arg(tls.serverPort());
            k.put(there, "ala", "never");
            k.searches = 0;
            w->go(QUrl(there + "/login"));
            until([&] { return !w->noticeBar->isHidden(); });
            w->answer(1);
            check(until([&] { return w->now->url.scheme() == "https" && w->now->title == "login" && !w->now->loading; }), "a page past a certificate warning");
            QTest::qWait(200);
            press(100, 35);
            check(stays() && k.searches == 0, "has no list, and its origin is not even asked about");
            Window* r = w->newWindow(false);                      // the engine remembers the answer for every window
            r->resize(1100, 760);
            r->newTab(QUrl(there + "/login"));
            until([&] { return (r->now->title == "login" && !r->now->loading) || !r->noticeBar->isHidden(); });
            if (!r->noticeBar->isHidden()) r->answer(1);
            QTest::qWait(300);
            QTest::mouseClick(r->view()->focusProxy(), Qt::LeftButton, {}, QPoint(100, 35));
            QTest::qWait(700);
            check(!r->passwords->isOpen() && k.searches == 0, "nor in another window");
        } else check(false, "no certificate to test with");

        // ---- a window closed while the page is still being asked about its field
        for (int wait : {0, 61, 63, 70, 90}) {
            Window* c = new Window(&b);
            c->show();
            c->newTab(at("/login"));
            until([&] { return c->now->title == "login" && !c->now->loading; });
            QTest::qWait(400);
            QTest::mouseClick(c->view()->focusProxy(), Qt::LeftButton, {}, QPoint(100, 35));
            QTest::qWait(wait);
            delete c;
            QTest::qWait(50);
        }
        check(true, "a window can be closed in the middle of it");
    }

    // ---- nothing of it stays with TRAWL
    QStringList left;
    QDirIterator files(QDir::homePath(), QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (files.hasNext()) {
        QFile f(files.next());
        if (!f.open(QIODevice::ReadOnly)) continue;
        const QByteArray all = f.readAll();
        for (const QByteArray& s : {odd.toUtf8(), QByteArray("new one")}) if (all.contains(s) && !f.fileName().contains("/run/")) left << f.fileName();
    }
    check(left.isEmpty(), "no file of TRAWL's has a password in it", left.join(" "));
    printf("%s\n", bad ? "failed" : "all good");
    fflush(stdout);
    _exit(bad ? 1 : 0);                                          // the engine's own ending is not what is tested here
}
