// find.hpp — what a launcher asks TRAWL: which open tabs and bookmarks have these words. Never a private window's, and the
// history is told to nobody (the user, 2026-12-22). The running TRAWL answers on a socket of its own (one question a line,
// one answer a line, as many as one likes); `trawl --find WORDS` asks it, or reads the bookmarks when none runs. The
// questions have their own socket because an earlier TRAWL takes what it does not know on the other one for a call to come forward.
//
//   {"words": "hare"}  ->  {"words": "hare", "found": [{"kind": "tab" | "bookmark", "title", "url", "host"}]}
#pragma once
#include "window.hpp"

#include <QLocalServer>
#include <QLocalSocket>

namespace find {

static QString socketPath() {
    const QString run = QString::fromLocal8Bit(qgetenv("XDG_RUNTIME_DIR"));
    return run.isEmpty() ? QString() : run + "/" APP ".find.sock";
}

static QJsonObject answer(const QString& asked) {
    const QString words = asked.simplified().left(200);
    QJsonArray found;
    QSet<QString> seen;
    int n = 0;
    auto add = [&](const char* kind, const QString& url, const QString& title) {
        if (seen.contains(url)) return;
        seen << url, n++;
        found.append(QJsonObject{{"kind", kind}, {"title", (title.isEmpty() ? shownUrl(QUrl(url)) : title).left(200)}, {"url", url}, {"host", shownHost(QUrl(url))}});
    };
    if (!words.isEmpty()) {
        QList<Tab*> open;
        for (Window* w : Window::all) if (!w->priv) for (Tab* t : w->tabs()) if (!t->url.isEmpty() && t->url.toString() != HOME_URL && hasWords(words, t->label(), t->url.toString())) open << t;
        std::sort(open.begin(), open.end(), [](Tab* a, Tab* b) { return a->used > b->used; });
        for (Tab* t : open) if (n < 5) add("tab", t->url.toString(), t->label());
        n = 0;
        for (auto& [u, t] : loadBookmarks()) if (n < 3 && History::worth(u) && hasWords(words, t, u)) add("bookmark", u, t);
    }
    return {{"words", asked}, {"found", found}};
}
static QByteArray line(const QJsonObject& o) { return QJsonDocument(o).toJson(QJsonDocument::Compact) + "\n"; }

// the running one's ear
static void listen(QLocalServer* server) {
    if (socketPath().isEmpty()) return;
    QLocalServer::removeServer(socketPath());
    server->setSocketOptions(QLocalServer::UserAccessOption);
    server->listen(socketPath());
    QObject::connect(server, &QLocalServer::newConnection, server, [server] {
        while (QLocalSocket* c = server->nextPendingConnection()) {
            QObject::connect(c, &QLocalSocket::disconnected, c, &QObject::deleteLater);
            QObject::connect(c, &QLocalSocket::readyRead, server, [c] {
                while (c->canReadLine()) c->write(line(answer(QJsonDocument::fromJson(c->readLine()).object().value("words").toString())));
                if (c->bytesAvailable() > 65536) c->abort();             // no question is that long
            });
        }
    });
}

// trawl --find WORDS
static int ask(const QString& words) {
    QByteArray got;
    QLocalSocket sock;
    if (!socketPath().isEmpty()) sock.connectToServer(socketPath());
    if (sock.state() != QLocalSocket::UnconnectedState && sock.waitForConnected(300)) {
        sock.write(line({{"words", words}}));
        while (!got.endsWith('\n') && (sock.bytesAvailable() || sock.waitForReadyRead(1500))) got += sock.readAll();
    }
    if (!got.endsWith('\n')) got = line(answer(words));
    fwrite(got.constData(), 1, size_t(got.size()), stdout);
    return 0;
}

// trawl --go ADDRESS: the tab that has it, the one last used if several, else a new one. A new one is for web pages only:
// asked from outside, anything else (file:, javascript:, words) just brings the window forward
static void go(Window* w, const QString& text) {
    const QUrl url(text.trimmed());
    Tab* best = nullptr;
    Window* in = nullptr;
    for (Window* x : Window::all) if (!x->priv) for (Tab* t : x->tabs()) if (t->url.toString() == url.toString() && (!best || t->used > best->used)) best = t, in = x;
    if (best) in->select(best);
    else if (in = w; (url.scheme() == "http" || url.scheme() == "https") && !url.host().isEmpty()) w->newTab(url);
    in->present();
}

}
