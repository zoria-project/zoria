// feeds.hpp — the sites one follows: what is new on them, from their feeds (RSS 2.0, RSS 1.0, Atom, JSON Feed). Nothing is
// followed by itself. Only followed feeds are asked, once an hour at most and only while TRAWL runs, without cookies, and
// with "only if it changed". What a feed says is a stranger's: titles become plain text, links only lead to web pages.
//
//   ~/.config/trawl/feeds.txt       one a line: address title      ~/.local/share/trawl/feeds.json   what they said last
#pragma once
#include "port.hpp"

#include <QJsonArray>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTextDocumentFragment>
#include <QTimer>
#include <QXmlStreamReader>

#include <functional>

namespace feeds {

static constexpr int HOUR = 3600, MOST = 200, KEPT = 60, ROWS = 6;   // seconds between two asks; items read of a feed, and kept; rows on the start page
static constexpr qint64 LARGEST = 2 * 1024 * 1024;

struct Item { QString title, url; qint64 when = 0; };             // when: 0 when nobody can say
struct Parsed { QString title, site, wrong; QList<Item> items; }; // wrong: why it is no feed

static bool web(const QUrl& u) { return (u.scheme() == "http" || u.scheme() == "https") && !u.host().isEmpty(); }
// where an item leads: its link, or its id when that is a whole address; else nowhere
static QUrl leads(const QUrl& base, const QString& link, const QString& id) {
    if (!link.trimmed().isEmpty()) return base.resolved(QUrl(link.trimmed()));
    return QUrl(id.trimmed());
}

// one line of plain text, whatever it was: markup, a mark that turns the writing round, a page of it
static QString plain(QString s, int most = 200) {
    static const QRegularExpression html("<[a-zA-Z/!]|&(#\\d+|#x[0-9a-fA-F]+|[a-zA-Z]+);"), odd("[\\x{200E}\\x{200F}\\x{202A}-\\x{202E}\\x{2066}-\\x{2069}\\x{FFFC}\\x{0000}-\\x{0008}]");
    s = s.left(4000);
    if (s.contains(html)) s = QTextDocumentFragment::fromHtml(s).toPlainText();
    s = s.remove(odd).simplified();
    return s.size() > most ? s.left(most - 1).trimmed() + "…" : s;
}

static qint64 moment(QString s) {
    s = s.trimmed().left(80);
    QDateTime t = QDateTime::fromString(s, Qt::ISODateWithMs);
    if (!t.isValid()) {                                             // "Tue, 22 Dec 2026 05:10:00 GMT": the zone as numbers
        static const QHash<QString, QString> zones{{"GMT", "+0000"}, {"UTC", "+0000"}, {"UT", "+0000"}, {"Z", "+0000"}, {"EST", "-0500"}, {"EDT", "-0400"}, {"CST", "-0600"},
                                                   {"CDT", "-0500"}, {"MST", "-0700"}, {"MDT", "-0600"}, {"PST", "-0800"}, {"PDT", "-0700"}, {"CET", "+0100"}, {"CEST", "+0200"}, {"BST", "+0100"}};
        const int at = int(s.lastIndexOf(' '));
        if (auto z = zones.find(s.mid(at + 1).toUpper()); z != zones.end()) s = s.left(at + 1) + *z;
        t = QDateTime::fromString(s, Qt::RFC2822Date);
    }
    return t.isValid() ? std::max<qint64>(0, t.toSecsSinceEpoch()) : 0;
}

// names of letters from HTML that XML does not know, which feeds use all the same
struct Names : QXmlStreamEntityResolver {
    QHash<QString, QString> known;
    QString resolveUndeclaredEntity(const QString& name) override {
        if (auto it = known.constFind(name); it != known.constEnd()) return *it;
        if (known.size() >= 300) return " ";                        // HTML has some 250; more are made up to keep one busy
        const QString mark = "&" + name.left(12) + ";", is = QTextDocumentFragment::fromHtml(mark).toPlainText();
        return known[name] = is == mark ? QString(" ") : is;
    }
};

// the text of the element one is at, and of all in it. Counted, not recursed: a stranger's file may be nested without end
static QString textOf(QXmlStreamReader& x) {
    QString out;
    for (int depth = 1; depth > 0 && !x.atEnd();) {
        switch (x.readNext()) {
            case QXmlStreamReader::StartElement: depth++; break;
            case QXmlStreamReader::EndElement: depth--; break;
            case QXmlStreamReader::Characters: case QXmlStreamReader::EntityReference: if (out.size() < 4000) out += x.text().left(4000); break;
            default: break;
        }
    }
    return out;
}

static Parsed fromJson(const QByteArray& data, const QUrl& base) {
    Parsed p;
    const QJsonObject o = QJsonDocument::fromJson(data).object();
    if (!o.value("version").toString().contains("jsonfeed.org")) { p.wrong = "not a feed"; return p; }
    p.title = plain(o.value("title").toString(), 80);
    if (QUrl u = base.resolved(QUrl(o.value("home_page_url").toString())); web(u)) p.site = u.toString();
    for (const auto& v : o.value("items").toArray()) {
        const QJsonObject i = v.toObject();
        auto first = [&](std::initializer_list<const char*> keys) { for (const char* k : keys) if (QString s = i.value(k).toString(); !s.trimmed().isEmpty()) return s; return QString(); };
        const QUrl u = leads(base, first({"url", "external_url"}), i.value("id").toString());
        if (!web(u) || p.items.size() >= MOST) continue;
        QString t = plain(i.value("title").toString());
        if (t.isEmpty()) t = plain(first({"summary", "content_text", "content_html"}), 90);
        p.items << Item{t.isEmpty() ? shownHost(u) : t, u.toString(), moment(first({"date_published", "date_modified"}))};
    }
    return p;
}

static Parsed parse(const QByteArray& raw, const QUrl& base) {
    const QByteArray data = raw.trimmed();
    if (data.startsWith('{')) return fromJson(data, base);
    Parsed p;
    Names names;
    QXmlStreamReader x(data);
    x.setEntityResolver(&names);
    x.setEntityExpansionLimit(4096);
    static const QStringList own{"", "http://purl.org/rss/1.0/", "http://my.netscape.com/rdf/simple/0.9/", "http://www.w3.org/2005/Atom", "http://purl.org/atom/ns#"};
    struct { QString title, link, guid, about, made, changed; } now;
    bool rooted = false, in = false;
    while (!x.atEnd() && p.items.size() < MOST) {
        const auto token = x.readNext();
        const QString name = x.name().toString().toLower();
        if (token == QXmlStreamReader::EndElement && in && (name == "item" || name == "entry")) {
            in = false;
            const QUrl u = leads(base, now.link, now.guid);
            if (!web(u)) continue;
            QString t = plain(now.title);
            if (t.isEmpty()) t = plain(now.about, 90);
            p.items << Item{t.isEmpty() ? shownHost(u) : t, u.toString(), moment(now.made.isEmpty() ? now.changed : now.made)};
        }
        if (token != QXmlStreamReader::StartElement) continue;
        if (!rooted) {
            if (name != "rss" && name != "rdf" && name != "feed") { p.wrong = "not a feed"; return p; }
            rooted = true;
            continue;
        }
        const bool ours = own.contains(x.namespaceUri().toString());
        if (ours && !in && name == "channel") continue;
        if (ours && (name == "item" || name == "entry")) { in = true, now = {}; continue; }
        if (ours && name == "link") {
            const auto at = x.attributes();
            const QString rel = at.value("rel").toString(), href = at.value("href").toString(), said = textOf(x), link = href.isEmpty() ? said : rel.isEmpty() || rel == "alternate" ? href : QString();
            if (in) { if (now.link.isEmpty()) now.link = link; }
            else if (QUrl u = base.resolved(QUrl(link.trimmed())); p.site.isEmpty() && !link.trimmed().isEmpty() && web(u)) p.site = u.toString();
        } else if (ours && name == "title") { if (in) now.title = textOf(x); else if (p.title.isEmpty()) p.title = plain(textOf(x), 80); else textOf(x); }
        else if (in && ours && name == "guid") { const bool address = x.attributes().value("isPermaLink") != QLatin1String("false"); const QString g = textOf(x); if (address) now.guid = g; }
        else if (in && ours && (name == "description" || name == "summary" || name == "content")) { const QString s = textOf(x); if (now.about.isEmpty()) now.about = s; }
        else if (in && ((ours && (name == "pubdate" || name == "published" || name == "issued")) || (name == "date" && x.namespaceUri() == QLatin1String("http://purl.org/dc/elements/1.1/")))) now.made = textOf(x);
        else if (in && ours && (name == "updated" || name == "modified")) now.changed = textOf(x);
        else x.skipCurrentElement();                                // an image's own title, a media:title, an entry's source…
    }
    if (!rooted || (x.hasError() && p.items.isEmpty())) p.wrong = "not a feed";
    return p;
}

// what a page says of its feeds: [[address, title], …]
static const char* const FINDER = "(()=>{const kinds=['application/rss+xml','application/atom+xml','application/feed+json'],l=[...document.querySelectorAll('link[rel~=\"alternate\" i][type][href]')]"
    ".filter(e=>kinds.includes(e.type.trim().toLowerCase())).map(e=>[e.href,e.title]);if(/xml/.test(document.contentType)&&document.querySelector('rss>channel,feed>entry,RDF>item'))l.unshift([location.href,'']);return l.slice(0,8)})()";
static Marks found(const QVariant& said) {
    Marks out;
    for (const QVariant& v : said.toList()) {
        const QVariantList l = v.toList();
        const QUrl u(l.value(0).toString().left(2000));
        if (!web(u) || std::any_of(out.begin(), out.end(), [&](auto& m) { return m.first == u.toString(); })) continue;
        out.append({u.toString(), plain(l.value(1).toString(), 80)});
    }
    return out;
}

class Feeds : public QObject {
public:
    struct State { QString etag, modified, site, wrong; qint64 asked = 0; bool read = false; QList<Item> items; };
    Marks followed;                                                 // address, title
    QHash<QString, State> states;
    std::function<void()> changed;

    static QString file() { return configDir() + "/feeds.txt"; }
    static QString stateFile() { return dataDir() + "/feeds.json"; }

    Feeds() {
        followed = readMarks(file());
        followed.removeIf([](auto& m) { return !web(QUrl(m.first)); });
        const QJsonObject all = readJson(stateFile());
        for (auto& m : followed) {
            const QJsonObject o = all.value(m.first).toObject();
            State s{o.value("etag").toString(), o.value("modified").toString(), o.value("site").toString(), o.value("wrong").toString(), o.value("asked").toInteger(), o.value("read").toBool(), {}};
            for (const auto& v : o.value("items").toArray()) { const QJsonArray a = v.toArray(); if (web(QUrl(a.at(1).toString()))) s.items << Item{a.at(0).toString(), a.at(1).toString(), a.at(2).toInteger()}; }
            states[m.first] = s;
        }
        connect(&often, &QTimer::timeout, this, [this] { refresh(); });
        often.start(5 * 60 * 1000);
        QTimer::singleShot(5000, this, [this] { refresh(); });
        port::news = [this] { return news(); };
    }
    ~Feeds() override { port::news = {}; for (auto* r : net.findChildren<QNetworkReply*>()) r->disconnect(this); }

    bool follows(const QString& url) const { return std::any_of(followed.begin(), followed.end(), [&](auto& m) { return m.first == url; }); }
    void follow(const QString& url, const QString& title) {
        if (follows(url) || !web(QUrl(url))) return;
        followed.append({url, title.isEmpty() ? shownHost(QUrl(url)) : title});
        writeMarks(file(), followed);
        refresh();
        if (changed) changed();
    }
    void stop(const QString& url) {
        followed.removeIf([&](auto& m) { return m.first == url; });
        states.remove(url), waiting.removeAll(url);
        writeMarks(file(), followed);
        save();
        if (changed) changed();
    }

    // those not asked within the hour, four at a time
    void refresh() {
        if (!S.on("feeds", true)) return;
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        for (auto& m : followed) {
            const qint64 ago = now - states.value(m.first).asked;
            if ((ago < 0 || ago >= HOUR) && !waiting.contains(m.first) && !asking.contains(m.first)) waiting << m.first;     // a clock put back is no reason to wait for years
        }
        while (asking.size() < 4 && !waiting.isEmpty()) ask(waiting.takeFirst());
    }

    // what came since yesterday, the newest first
    struct News { QString site; Item item; };
    static qint64 yesterday() { return QDate::currentDate().addDays(-1).startOfDay().toSecsSinceEpoch(); }
    QList<News> fresh(int* sites = nullptr) const {
        QList<News> out;
        QSet<QString> seen;
        int n = 0;
        for (auto& [url, name] : followed) {
            bool any = false;
            for (const Item& i : states.value(url).items) if (i.when >= yesterday() && !seen.contains(i.url)) seen << i.url, out << News{name, i}, any = true;
            n += any;
        }
        std::stable_sort(out.begin(), out.end(), [](const News& a, const News& b) { return a.item.when > b.item.when; });
        if (sites) *sites = n;
        return out;
    }
    static QString hour(qint64 when) {
        const QDateTime t = QDateTime::fromSecsSinceEpoch(when);
        return t.date() == QDate::currentDate() ? t.toString("HH:mm") : dayName(when);
    }
    // the start page's rows; one that says much leaves room for the others
    QString news() const {
        if (followed.isEmpty()) return {};
        int sites = 0, rows = 0;
        const QList<News> all = fresh(&sites);
        QHash<QString, int> of;
        QString s = QString("<div class=\"news\"><h2><span>NEW SINCE YESTERDAY</span><span>%1 of %2 %3</span></h2>").arg(sites).arg(followed.size()).arg(followed.size() == 1 ? "feed" : "feeds");
        for (const News& n : all) {
            if (rows == ROWS) break;
            if (sites > 1 && ++of[n.site] > ROWS / 2) continue;
            rows++;
            s += "<a href=\"" + QString::fromLatin1(QUrl(n.item.url).toEncoded()).toHtmlEscaped() + "\"><b>" + n.site.toHtmlEscaped() + "</b><span>" + n.item.title.toHtmlEscaped() + "</span><small>" + hour(n.item.when) + "</small></a>";
        }
        return s + "</div>";
    }

private:
    QNetworkAccessManager net;
    QTimer often;
    QStringList waiting;
    QSet<QString> asking;

    void save() const {
        QJsonObject all;
        for (auto& m : followed) {
            const State s = states.value(m.first);
            QJsonArray items;
            for (const Item& i : s.items) items.append(QJsonArray{i.title, i.url, i.when});
            all[m.first] = QJsonObject{{"etag", s.etag}, {"modified", s.modified}, {"site", s.site}, {"wrong", s.wrong}, {"asked", s.asked}, {"read", s.read}, {"items", items}};
        }
        writeJson(stateFile(), all);
    }

    void ask(const QString& url) {
        asking << url;
        State& s = states[url];
        s.asked = QDateTime::currentSecsSinceEpoch();
        QNetworkRequest q((QUrl(url)));
        q.setHeader(QNetworkRequest::UserAgentHeader, "Mozilla/5.0");
        q.setRawHeader("Accept", "application/rss+xml, application/atom+xml, application/feed+json, application/xml;q=0.9, */*;q=0.5");
        if (!s.etag.isEmpty()) q.setRawHeader("If-None-Match", s.etag.toUtf8());
        if (!s.modified.isEmpty()) q.setRawHeader("If-Modified-Since", s.modified.toUtf8());
        for (auto a : {QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::AuthenticationReuseAttribute}) q.setAttribute(a, QNetworkRequest::Manual);
        q.setMaximumRedirectsAllowed(5);
        q.setTransferTimeout(20000);                                // of silence
        q.setDecompressedSafetyCheckThreshold(LARGEST);
        QNetworkReply* r = net.get(q);
        QTimer::singleShot(60000, r, [r] { r->abort(); });          // and of a drop now and then
        auto body = std::make_shared<QByteArray>();
        connect(r, &QNetworkReply::readyRead, this, [r, body] { *body += r->read(LARGEST + 1 - body->size()); if (body->size() > LARGEST) r->abort(); });
        connect(r, &QNetworkReply::finished, this, [this, r, url, body] {
            if (r->isOpen() && body->size() <= LARGEST) *body += r->read(LARGEST + 1 - body->size());
            r->deleteLater();
            asking.remove(url);
            if (follows(url)) { answered(url, r, *body); save(); if (changed) changed(); }      // it may have been let go of meanwhile
            if (!waiting.isEmpty()) ask(waiting.takeFirst());
        });
    }
    void answered(const QString& url, QNetworkReply* r, const QByteArray& body) {
        State& s = states[url];
        const int code = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (body.size() > LARGEST) { s.wrong = "larger than 2 MB"; return; }
        if (code == 304) { s.wrong.clear(); return; }
        if (code >= 400) { s.wrong = QString("answers %1").arg(code); return; }
        if (r->error() != QNetworkReply::NoError) { s.wrong = r->error() == QNetworkReply::OperationCanceledError || r->error() == QNetworkReply::TimeoutError ? "does not answer" : "cannot be reached"; return; }
        const Parsed p = parse(body, r->url());
        s.wrong = p.wrong;
        if (!p.wrong.isEmpty()) return;                             // what it said before stays
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        QHash<QString, qint64> known;
        for (const Item& i : s.items) known[i.url] = i.when;
        QList<Item> items;
        QSet<QString> seen;
        for (Item i : p.items) {
            if (seen.contains(i.url)) continue;
            seen << i.url;
            // no date, or one yet to come: when it was first seen, and at the first reading that says nothing
            if (i.when == 0 || i.when > now) i.when = known.contains(i.url) ? known[i.url] : (s.read || i.when > now) ? now : 0;
            items << i;
        }
        std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.when > b.when; });
        s.items = items.mid(0, KEPT);
        s.site = p.site, s.etag = QString::fromUtf8(r->rawHeader("ETag")).left(500), s.modified = QString::fromUtf8(r->rawHeader("Last-Modified")).left(100);
        if (!s.read && !p.title.isEmpty()) { for (auto& m : followed) if (m.first == url) m.second = p.title; writeMarks(file(), followed); }
        s.read = true;
    }
};

}  // namespace feeds
