// smallnet.hpp — gemini:// and gopher://, the small nets without scripts and advertisements.
//
// What comes from a server is text. TRAWL makes the page of it: every character escaped, a policy that lets no script run
// and nothing be loaded from anywhere, the colours of the theme. Pictures are shown alone, other files are downloaded.
// Nothing here is a part of a web page: a page of the web cannot show or read these addresses, a link pressed goes there.
//
// A gemini server shows a certificate nobody signed. Its key is remembered at the first visit; a server with another key is
// asked about before anything is sent to it. Gopher is not encrypted, and says so.
#pragma once
#include "store.hpp"

#include <QApplication>
#include <QBuffer>
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QMouseEvent>
#include <QMultiMap>
#include <QPointer>
#include <QRandomGenerator>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSslKey>
#include <QSslSocket>
#include <QStringDecoder>
#include <QTimer>
#include <QWebEnginePage>
#include <QWebEngineUrlRequestJob>
#include <QWebEngineUrlScheme>
#include <QWebEngineUrlSchemeHandler>

namespace smallnet {

inline bool ours(const QUrl& u) { return u.scheme() == "gemini" || u.scheme() == "gopher"; }

inline void declare() {                                          // before the application is made
    for (auto [name, port] : {std::pair{"gemini", 1965}, std::pair{"gopher", 70}}) {
        QWebEngineUrlScheme s(name);
        s.setSyntax(QWebEngineUrlScheme::Syntax::HostAndPort);
        s.setDefaultPort(port);
        QWebEngineUrlScheme::registerScheme(s);                  // no flags: not to be fetched, not trusted, not local
    }
}

struct Limits { qint64 text = 4 << 20, file = 64 << 20; int connect = 10000, idle = 20000, whole = 180000, hops = 5; };
inline Limits limits;

// ---------------------------------------------------------------- the servers' keys
inline QString keysFile() { return dataDir() + "/gemini-keys.json"; }
struct Keys {
    QJsonObject kept, unwritten;                                 // unwritten: a private window's
    bool read = false;
    void load() { if (!read) kept = QJsonDocument::fromJson(readText(keysFile()).toUtf8()).object(), read = true; }
    QString of(const QString& server, bool priv) { load(); return priv && unwritten.contains(server) ? unwritten[server].toString() : kept[server].toString(); }
    bool keep(const QString& server, const QString& key, bool priv) {
        load();
        if (priv) { unwritten[server] = key; return true; }
        kept[server] = key;
        return writeJson(keysFile(), kept);                      // for its owner's eyes only: it says where one has been
    }
};
inline Keys keys;
inline QHash<QString, QString> said;                             // of a server: what its key was, the last time
inline QString serverOf(const QUrl& u) { return u.host(QUrl::FullyEncoded).toLower() + ":" + QString::number(u.port(u.scheme() == "gopher" ? 70 : 1965)); }

// for the right of the address: what is known of the way to this page
inline QString words(const QUrl& u) { return u.scheme() == "gopher" ? QString("not encrypted") : u.scheme() == "gemini" ? said.value(serverOf(u)) : QString(); }

// ---------------------------------------------------------------- who may go there
inline QUrl plain(QUrl u) { u.setFragment(QString()); if (u.path().isEmpty()) u.setPath("/"); return u; }
struct Grant { int hops; qint64 till; };
inline QHash<QByteArray, Grant> grants;                          // addresses a page is on its way to, let by for a moment
inline void grant(const QUrl& u, int hops) {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    grants.removeIf([&](const auto& g) { return g.value().till < now; });
    grants[plain(u).toEncoded()] = {hops, now + 15000};
}
struct Asked { bool key, secret; QUrl url; QString what; };      // a page of ours that waits for an answer: of a changed key, or for a line of text
inline QHash<QString, Asked> asked;
inline QString remember(const Asked& a) {
    if (asked.size() > 200) asked.clear();
    QByteArray n(16, 0);
    QRandomGenerator::system()->generate(n.begin(), n.end());
    const QString id = QString::fromLatin1(n.toHex());
    asked[id] = a;
    return id;
}
inline QHash<QByteArray, QByteArray> unseen;                     // an answer not to be in the address: sent once

struct Presses : QObject {                                       // when the user last pressed something
    QElapsedTimer last;
    Presses() { qApp->installEventFilter(this); }
    bool eventFilter(QObject*, QEvent* e) override {
        if (e->type() == QEvent::MouseButtonPress || e->type() == QEvent::MouseButtonRelease || e->type() == QEvent::KeyPress) last.start();
        return false;
    }
};
inline Presses* presses = nullptr;

// Page::acceptNavigationRequest asks this first
inline bool lets(QWebEnginePage* page, const QUrl& to, QWebEnginePage::NavigationType type, bool mainFrame) {
    if (!ours(to)) return true;
    if (!mainFrame) return false;
    const QString from = page->url().scheme();
    static const QRegularExpression answer("^trawl-([0-9a-f]{32})=(.*)$");
    if (auto m = answer.match(to.query(QUrl::FullyEncoded)); m.hasMatch()) {
        if (!ours(page->url()) || !asked.contains(m.captured(1))) return false;
        const Asked a = asked[m.captured(1)];
        QUrl next = a.url;
        if (a.key) keys.keep(serverOf(a.url), a.what.section(' ', 0, 0), a.what.endsWith(" private"));
        else {
            const QByteArray line = QByteArray::fromPercentEncoding(m.captured(2).toLatin1().replace('+', ' ')).toPercentEncoding();
            if (a.secret) unseen[plain(next).toEncoded()] = line;
            else if (next.scheme() == "gopher") next = QUrl(QString::fromLatin1(plain(next).toEncoded() + "%09" + line));
            else next.setQuery(QString::fromLatin1(line), QUrl::StrictMode);
        }
        QTimer::singleShot(0, page, [page, next] { page->load(next); });
        return false;
    }
    if (grants.contains(plain(to).toEncoded())) return true;     // sent on by a server of these nets
    const bool web = !from.isEmpty() && !ours(page->url()) && from != APP && from != "about";
    const bool byUser = type == QWebEnginePage::NavigationTypeTyped || type == QWebEnginePage::NavigationTypeBackForward || type == QWebEnginePage::NavigationTypeReload;
    if (web && !byUser && !(type == QWebEnginePage::NavigationTypeLinkClicked && presses && presses->last.isValid() && presses->last.elapsed() < 1500)) return false;
    grant(to, 0);
    return true;
}

// ---------------------------------------------------------------- the page
inline QString esc(const QString& s) {
    QString out;
    for (QChar c : s) if (c >= ' ' || c == '\t') out += c;
    return out.toHtmlEscaped();
}
inline const char* POLICY = "default-src 'none'; style-src 'unsafe-inline'; form-action gemini: gopher:; base-uri 'none'; frame-ancestors 'none'";
inline QByteArray page(const QString& title, const QString& body) {
    const QString font = QString(T.font).remove('\''), big = QString(T.fontDisplay).remove('\'');
    return QString(R"(<!doctype html><html><head><meta charset="utf-8"><meta http-equiv="Content-Security-Policy" content="default-src 'none'; style-src 'unsafe-inline'; form-action gemini: gopher:; base-uri 'none'">
<meta name="referrer" content="no-referrer"><title>%1</title><style>
:root { color-scheme: %7; }
body { margin: 0; background: %2; color: %3; font: 16px/1.6 '%8', monospace; scrollbar-color: %5 %2; }
main { max-width: 46rem; margin: 0 auto; padding: 40px 32px 96px; overflow-wrap: break-word; }
h1, h2, h3 { font-family: '%9', '%8', monospace; font-weight: normal; line-height: 1.25; margin: 1.2em 0 .7em; }
h1 { font-size: 27px; } h2 { font-size: 21px; } h3 { font-size: 17px; }
main > :first-child { margin-top: 0; }
p { margin: 0 0 1em; min-height: 1em; } p.l { margin: 0; padding-left: 1.5em; text-indent: -1.5em; } p.l + :not(.l) { margin-top: 1em; }
a { color: inherit; text-decoration: underline; text-decoration-color: %5; text-underline-offset: .2em; } a:hover, a:focus { text-decoration-color: currentColor; }
i { font-style: normal; color: %4; } blockquote { margin: 0 0 1em; padding-left: 1em; border-left: 2px solid %5; color: %4; }
ul { margin: 0 0 1em; padding-left: 1.5em; } pre { margin: 0 0 1em; font: inherit; line-height: 1.35; white-space: pre; overflow-x: auto; } pre.w { white-space: pre-wrap; }
input, button { font: inherit; color: %3; background: %2; border: 1px solid %6; padding: 7px 11px; border-radius: 0; } input { width: 100%; box-sizing: border-box; margin: 0 0 12px; }
button { background: %3; color: %2; } :focus-visible { outline: 1px solid %3; outline-offset: 2px; }
</style></head><body><main>)")
        .replace("%2", T.bg).replace("%3", T.fg).replace("%4", T.fgDim).replace("%5", T.fgFaint).replace("%6", T.line).replace("%7", T.dark ? "dark" : "only light")
        .replace("%8", font).replace("%9", big).replace("%1", esc(title).left(300)).toUtf8() + body.toUtf8() + "</main></body></html>";
}
inline QByteArray sentence(const QUrl& u, const QString& head, const QString& text, const QString& more = {}) { return page(u.host(), "<h1>" + esc(head) + "</h1><p>" + esc(text) + "</p>" + more); }

// a link of the page at BASE; one that TRAWL does not follow is only its words
inline QString link(const QUrl& base, const QUrl& to, const QString& label) {
    const QString kind = to.scheme(), text = esc(label.trimmed().isEmpty() ? to.toDisplayString() : label.trimmed());
    const bool goes = to.isValid() && !to.host().isEmpty() && (ours(to) || kind == "https" || kind == "http");
    return "<p class=l><i>⇒</i> " + (goes ? "<a href=\"" + QString::fromLatin1(to.toEncoded()).toHtmlEscaped() + "\">" + text + "</a>" : text) + (kind == base.scheme() ? QString() : " <i>" + esc(kind.left(20)) + "</i>") + "</p>";
}
inline QString form(const QUrl& u, const Asked& a, const QString& button) {
    QUrl to = plain(u);
    to.setQuery(QString());
    const QString id = remember(a);
    return "<form method=get action=\"" + QString::fromLatin1(to.toEncoded()).toHtmlEscaped() + "\"><input " + (a.key ? "type=hidden value=yes" : a.secret ? "type=password autofocus autocomplete=off" : "type=text autofocus autocomplete=off") +
           " name=trawl-" + id + "><button>" + button + "</button></form>";
}
inline QByteArray gemtext(const QUrl& u, const QString& text) {
    QString out, title;
    bool pre = false, list = false;
    for (QString l : text.split('\n')) {
        if (l.endsWith('\r')) l.chop(1);
        if (l.startsWith("```")) { if (list) out += "</ul>", list = false; pre = !pre, out += pre ? "<pre>" : "</pre>"; continue; }
        if (pre) { out += esc(l) + "\n"; continue; }
        const bool item = l.startsWith("* ");
        if (item != list) out += item ? "<ul>" : "</ul>", list = item;
        if (item) out += "<li>" + esc(l.mid(2)) + "</li>";
        else if (l.startsWith("=>")) {
            const QString r = l.mid(2).trimmed();
            const auto at = r.indexOf(QRegularExpression("\\s"));
            if (!r.isEmpty()) out += link(u, u.resolved(QUrl(at < 0 ? r : r.left(at))), at < 0 ? QString() : r.mid(at));
        } else if (l.startsWith("#")) {
            const int n = l.startsWith("###") ? 3 : l.startsWith("##") ? 2 : 1;
            const QString h = l.mid(n).trimmed();
            if (title.isEmpty()) title = h;
            out += QString("<h%1>%2 %3</h%1>").arg(QString::number(n), QString(n, '#'), esc(h).replace('%', "&#37;"));
        } else if (l.startsWith(">")) out += "<blockquote>" + esc(l.mid(1).trimmed()) + "</blockquote>";
        else if (!l.trimmed().isEmpty()) out += "<p>" + esc(l) + "</p>";
    }
    out += pre ? "</pre>" : list ? "</ul>" : "";
    return page(title.isEmpty() ? u.host() + u.path() : title, out);
}
inline QByteArray plainText(const QUrl& u, const QString& text) {
    QString out;
    for (const QString& l : text.split('\n')) out += esc(l) + "\n";
    return page(u.fileName().isEmpty() ? u.host() : u.fileName(), "<pre class=w>" + out + "</pre>");
}
inline QUrl gopherUrl(const QString& host, int port, QChar type, const QString& selector) {
    QUrl u;
    u.setScheme("gopher"), u.setHost(host);
    if (port != 70) u.setPort(port);
    return QUrl(QString::fromLatin1(u.toEncoded() + "/" + QString(type).toLatin1() + selector.toUtf8().toPercentEncoding("/:,;@!$&'()*+=~")));
}
inline QByteArray gopherMenu(const QUrl& u, const QString& text) {
    QString out;
    bool lines = false;                                          // the plain lines keep their columns
    auto ends = [&] { if (lines) out += "</pre>", lines = false; };
    for (QString l : text.split('\n')) {
        if (l.endsWith('\r')) l.chop(1);
        if (l == ".") break;
        if (l.isEmpty()) continue;
        const QChar type = l[0];
        const QStringList f = l.mid(1).split('\t');
        if (type == 'i' || type == '3' || f.size() < 4) { if (!lines) out += "<pre>", lines = true; out += esc(f[0]) + "\n"; continue; }
        ends();
        const QString words = f[0].trimmed().isEmpty() ? f[1] : f[0];
        const int port = f[3].trimmed().toInt();
        if (type == 'h' && f[1].startsWith("URL:")) out += link(u, QUrl(f[1].mid(4)), words);
        else if (QString("017gI9").contains(type) && port > 0 && port < 65536)
            out += link(u, gopherUrl(f[2].trimmed(), port, type, f[1]), words).replace("</p>", type == '1' ? "</p>" : type == '0' ? " <i>text</i></p>" : type == '7' ? " <i>search</i></p>" : type == '9' ? " <i>file</i></p>" : " <i>picture</i></p>");
        else out += "<p class=l><i>⇒</i> " + esc(words) + " <i>not opened here</i></p>";
    }
    ends();
    return page(u.host(), out);
}

// ---------------------------------------------------------------- one address, asked for
class Fetch : public QObject {                                   // the job's own: given up when the page is
public:
    Fetch(QWebEngineUrlRequestJob* job, bool priv, int hops) : QObject(job), job(job), url(plain(job->requestUrl())), priv(priv), hops(hops) {
        whole.setSingleShot(true), idle.setSingleShot(true);
        connect(&whole, &QTimer::timeout, this, [this] { trouble("Too slow", "The server took too long, so TRAWL stopped waiting."); });
        connect(&idle, &QTimer::timeout, this, [this] { trouble("No answer", socket.state() == QAbstractSocket::ConnectedState ? "The server stopped answering." : "The server did not answer."); });
        connect(&socket, &QSslSocket::readyRead, this, [this] { more(); });
        connect(&socket, &QSslSocket::disconnected, this, [this] { ended(); });
        connect(&socket, &QSslSocket::errorOccurred, this, [this](QAbstractSocket::SocketError e) {
            if (e == QAbstractSocket::RemoteHostClosedError && sent) return;      // how these servers say that this was all
            trouble("Not reached", e == QAbstractSocket::HostNotFoundError ? "There is no server by this name." : "The server could not be reached: " + socket.errorString() + ".");
        });
        whole.start(limits.whole), idle.start(limits.connect);
        if (!url.userInfo().isEmpty()) { trouble("Not asked", "An address with a name or a password in it is not sent."); return; }
        url.scheme() == "gemini" ? gemini() : gopher();
    }

private:
    QWebEngineUrlRequestJob* job;
    QUrl url;
    bool priv, sent = false, done = false;
    int hops;
    QSslSocket socket;
    QTimer whole, idle;
    QByteArray got, meta;
    int status = 0;
    QChar type;

    QString host() const { QString h = url.host(QUrl::FullyEncoded); return h.startsWith('[') ? h.mid(1, h.size() - 2) : h; }
    void answer(const QByteArray& mime, const QByteArray& data) {
        if (done) return;
        done = true;
        whole.stop(), idle.stop();
        socket.disconnect(this);
        socket.abort();
        job->setAdditionalResponseHeaders({{"Content-Security-Policy", POLICY}, {"X-Content-Type-Options", "nosniff"}, {"Referrer-Policy", "no-referrer"}});
        auto* b = new QBuffer(job);
        b->setData(data);
        b->open(QIODevice::ReadOnly);
        job->reply(mime, b);
    }
    void show(const QByteArray& html) { answer("text/html", html); }
    void trouble(const QString& head, const QString& text, const QString& more = {}) { show(sentence(url, head, text, more)); }
    static QString decoded(const QByteArray& b, const QByteArray& charset = {}) {
        if (!charset.isEmpty() && charset.toLower() != "utf-8") {
            QStringDecoder named(charset.constData());
            if (named.isValid()) return named(b);
        }
        QStringDecoder utf8(QStringDecoder::Utf8);
        const QString s = utf8(b);
        return utf8.hasError() ? QString::fromLatin1(b) : s;
    }
    void picture(const QByteArray& mime) {                       // only kinds that are nothing but a picture; the rest is a file
        const QByteArray m = got.startsWith("\x89PNG") ? "image/png" : got.startsWith("\xff\xd8\xff") ? "image/jpeg" : got.startsWith("GIF8") ? "image/gif" : got.startsWith("RIFF") && got.mid(8, 4) == "WEBP" ? "image/webp" : "";
        answer(mime.startsWith("image/") && !m.isEmpty() ? m : QByteArray("application/octet-stream"), got);
    }

    // ---- gemini
    void gemini() {
        QSslConfiguration c = QSslConfiguration::defaultConfiguration();
        c.setPeerVerifyMode(QSslSocket::VerifyNone);             // nobody signs for these: the key itself is what is known
        c.setProtocol(QSsl::TlsV1_2OrLater);
        socket.setSslConfiguration(c);
        connect(&socket, &QSslSocket::encrypted, this, [this] { met(); });
        socket.connectToHostEncrypted(host(), quint16(url.port(1965)));
    }
    void met() {                                                 // nothing has been sent yet
        const QSslCertificate c = socket.peerCertificate();
        const QString key = c.isNull() ? QString() : QString::fromLatin1(QCryptographicHash::hash(c.publicKey().toDer(), QCryptographicHash::Sha256).toHex());
        const QString server = serverOf(url), known = keys.of(server, priv);
        if (key.isEmpty() || c.publicKey().isNull()) { trouble("No key", "The server showed no key to know it by."); return; }
        if (!known.isEmpty() && known != key) {
            said[server] = "another key";
            trouble("Another key", url.host() + " shows another key than the last time. Its owner may have changed it, or somebody else answers in its place. Nothing was sent.",
                    "<p><i>then " + known.left(16) + "…<br>now&nbsp; " + key.left(16) + "…</i></p>" + form(url, {true, false, url, key + (priv ? " private" : "")}, "Trust the new key"));
            return;
        }
        if (known.isEmpty()) keys.keep(server, key, priv);
        said[server] = known.isEmpty() ? "key seen for the first time" : "key seen before";
        QUrl ask = url;
        QByteArray line = ask.toEncoded();
        if (unseen.contains(line)) { const QByteArray kept = unseen.take(line); ask.setQuery(QString::fromLatin1(kept), QUrl::StrictMode); line = ask.toEncoded(); }
        if (line.size() > 1024) { trouble("Too long", "The address is longer than a gemini server takes."); return; }
        sent = true;
        idle.start(limits.idle);
        socket.write(line + "\r\n");
    }
    void head(const QByteArray& line) {
        status = line.left(2).toInt();
        meta = line.mid(3).trimmed();
        if (line.size() < 2 || status < 10 || status > 69 || (line.size() > 2 && line[2] != ' ')) { trouble("Not understood", "The server did not answer the way gemini servers do."); return; }
        const QString words = decoded(meta);
        switch (status / 10) {
            case 1: show(sentence(url, url.host() + " asks", words, form(url, {false, status == 11, url, {}}, "Send"))); return;
            case 2: return;
            case 3: {
                const QUrl to = plain(url.resolved(QUrl(words)));
                if (!to.isValid() || to.host().isEmpty()) trouble("Sent on", "The server sends you on to an address that is not one.");
                else if (to.scheme() != "gemini") show(sentence(url, "Sent on", "The server sends you on, out of gemini:", link(url, to, {})));
                else if (hops >= limits.hops) trouble("Sent on", QString("Servers sent you on %1 times in a row, so TRAWL stopped there.").arg(limits.hops));
                else {
                    done = true;
                    whole.stop(), idle.stop();
                    socket.disconnect(this), socket.abort();
                    grant(to, hops + 1);
                    job->redirect(to);
                }
                return;
            }
            case 6: trouble("A certificate wanted", "The server wants to know you by a certificate of yours. TRAWL has none to give yet." + (words.isEmpty() ? "" : " It says: " + words)); return;
            default: trouble(status == 51 ? "Not found" : status == 44 ? "Not so fast" : status / 10 == 4 ? "Not now" : "Not given", words.isEmpty() ? QString("The server gave no reason (%1).").arg(status) : "The server says: " + words);
        }
    }

    // ---- gopher
    void gopher() {
        const QByteArray path = url.path(QUrl::FullyEncoded).toLatin1() + (url.hasQuery() ? "?" + url.query(QUrl::FullyEncoded).toLatin1() : QByteArray());
        QByteArray selector = QByteArray::fromPercentEncoding(path.mid(1));
        type = selector.isEmpty() ? QChar('1') : QChar::fromLatin1(selector[0]);
        selector = selector.mid(1);
        const int port = url.port(70);
        static const QSet<int> others{1080, 1433, 2049, 3128, 3306, 5060, 5061, 5432, 5900, 6000, 6379, 6566, 6665, 6666, 6667, 6668, 6669, 6697, 9200, 10080, 11211, 27017};
        const auto tab = selector.indexOf('\t');
        if (!QString("017gI9").contains(type)) { trouble("Not opened here", "TRAWL opens gopher's menus, texts, searches, pictures and files, and this is none of them."); return; }
        if ((port < 1024 && port != 70) || others.contains(port)) { trouble("Not asked", "Another kind of server lives at this port, so nothing is sent there."); return; }
        if (selector.contains('\r') || selector.contains('\n') || selector.contains('\0') || (tab >= 0 && (type != '7' || selector.indexOf('\t', tab + 1) >= 0)) || selector.size() > 1024) { trouble("Not asked", "This is not an address a gopher server is asked for."); return; }
        if (type == '7' && tab < 0) { show(sentence(url, "Search", "Words to look for at " + url.host() + ":", form(url, {false, false, url, {}}, "Search"))); return; }
        connect(&socket, &QSslSocket::connected, this, [this, selector] { sent = true; idle.start(limits.idle); socket.write(selector + "\r\n"); });
        status = 20;
        socket.connectToHost(host(), quint16(port));
    }

    // ---- both
    bool isText() const { return url.scheme() == "gopher" ? QString("017").contains(type) : meta.isEmpty() || meta.toLower().startsWith("text/"); }
    void more() {
        if (done || !sent) return;
        idle.start(limits.idle);
        got += socket.read(limits.file + 2048 - got.size());
        if (!status) {
            const auto end = got.indexOf("\r\n");
            if (end < 0) { if (got.size() > 1100) trouble("Not understood", "The server did not answer the way gemini servers do."); return; }
            const QByteArray line = got.left(end);
            got.remove(0, end + 2);
            head(line);
            if (done) return;
        }
        if (got.size() > (isText() ? limits.text : limits.file)) trouble("Too large", QString("This is larger than TRAWL takes from here (%1 MB).").arg((isText() ? limits.text : limits.file) >> 20));
        else if (socket.bytesAvailable()) QTimer::singleShot(0, this, [this] { more(); });
    }
    void ended() {
        if (done) return;
        more();
        if (done) return;
        if (!status) { trouble("No answer", "The server closed without a word."); return; }
        if (url.scheme() == "gopher") {
            if (type == '0') { QString t = decoded(got); if (t.endsWith("\r\n.\r\n")) t.chop(3); show(plainText(url, t.remove('\r'))); }
            else if (type == '1' || type == '7') show(gopherMenu(url, decoded(got)));
            else if (type == '9') answer("application/octet-stream", got);
            else picture("image/");
            return;
        }
        const QList<QByteArray> parts = meta.split(';');
        const QByteArray mime = parts[0].trimmed().toLower();
        QByteArray charset;
        for (const QByteArray& p : parts.mid(1)) if (p.trimmed().toLower().startsWith("charset=")) charset = p.trimmed().mid(8).replace("\"", "");
        if (mime.isEmpty() || mime == "text/gemini") show(gemtext(url, decoded(got, charset)));
        else if (mime.startsWith("text/")) show(plainText(url, decoded(got, charset).remove('\r')));       // also text/html: as it is written
        else picture(mime);
    }
};

class Handler : public QWebEngineUrlSchemeHandler {
public:
    Handler(bool priv, QObject* parent) : QWebEngineUrlSchemeHandler(parent), priv(priv) { if (!presses) presses = new Presses; }
    void requestStarted(QWebEngineUrlRequestJob* job) override {
        const QByteArray to = plain(job->requestUrl()).toEncoded();
        const bool let = grants.contains(to);
        const int hops = grants.take(to).hops;
        // a picture, a frame or a script of a web page comes without having been let by; what TRAWL itself opens has nobody behind it
        if ((!let && !job->initiator().isEmpty()) || job->requestMethod() != "GET") { job->fail(QWebEngineUrlRequestJob::RequestDenied); return; }
        new Fetch(job, priv, let ? hops : 0);
    }
private:
    bool priv;
};
}  // namespace smallnet
