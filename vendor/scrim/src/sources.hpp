// sources.hpp — where pictures are looked for on the net. Every one is off until it is turned on, is asked only when you
// search, and gives its pictures away for nothing with no key; what each says about itself was read on 2026-12-23:
//   Wallhaven           API open to programs, 45 questions a minute; pictures belong to their authors; only its SFW part is asked
//   Wikimedia Commons   each file has a licence of its own, shown with it
//   NASA                free to use with NASA named; no logos, no endorsement
//   The Met             works in the public domain (CC0) only
//   Wellcome Collection public domain and CC BY only
// Not here, and why: Unsplash and Pexels forbid wallpaper programs; Pixabay wants a key and gives 1280 pixels; Openverse
// answers a program with no key ten searches a day; the Art Institute of Chicago refuses programs its picture files.
#pragma once
#include "place.hpp"

#include <QCryptographicHash>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QRegularExpression>
#include <QSize>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>

#include <functional>
#include <memory>

namespace sources {

struct Pic {
    QString id, source, title, author, licence, page, preset;
    QUrl thumb, full;
    QString file, scene;                                              // on this computer: a picture, or a scene's folder
    QSize size;
    bool operator==(const Pic& o) const { return id == o.id; }
    QString path() const { return scene.isEmpty() ? file : scene; }
};
using Pics = QList<Pic>;

struct Source { QString key, name, about, first; };                   // first: what is shown when nothing was typed
inline const QList<Source>& all() {
    static const QList<Source> l{
        {"wallhaven", "Wallhaven", "Pictures people uploaded; they belong to their authors", ""},
        {"commons", "Wikimedia Commons", "Photographs and art, each with its own licence", "mountain landscape panorama"},
        {"nasa", "NASA", "Free to use, with NASA named", "nebula"},
        {"met", "The Met", "Paintings in the public domain", "landscape"},
        {"wellcome", "Wellcome Collection", "Old medicine, alchemy, astronomy: public domain and CC BY", "alchemy"},
    };
    return l;
}
inline const Source* byKey(const QString& k) { for (const Source& s : all()) if (s.key == k) return &s; return nullptr; }

inline QString plain(QString html) {                                  // Commons writes its authors as HTML
    html.remove(QRegularExpression("<[^>]*>"));
    html.replace("&amp;", "&").replace("&quot;", "\"").replace("&#039;", "'").replace("&lt;", "<").replace("&gt;", ">").replace("&nbsp;", " ");
    return html.simplified().left(200);
}
inline QUrl https(QString u) { if (u.startsWith("//")) u.prepend("https:"); if (u.startsWith("http://")) u.replace(0, 7, "https://"); const QUrl q(u); return q.isValid() && q.scheme() == "https" ? q : QUrl(); }

// ---------------------------------------------------------------- the questions, and what the answers mean
inline QUrl question(const QString& key, const QString& words, int page) {
    QUrl u;
    QUrlQuery q;
    if (key == "wallhaven") {
        u = QUrl("https://wallhaven.cc/api/v1/search");
        q.addQueryItem("categories", "110"), q.addQueryItem("purity", "100"), q.addQueryItem("atleast", "1920x1080"), q.addQueryItem("page", QString::number(page));
        if (words.isEmpty()) q.addQueryItem("sorting", "toplist"), q.addQueryItem("topRange", "1M"); else q.addQueryItem("q", QUrl::toPercentEncoding(words)), q.addQueryItem("sorting", "relevance");
    } else if (key == "commons") {
        u = QUrl("https://commons.wikimedia.org/w/api.php");
        for (const auto& [k, v] : {std::pair{"action", "query"}, {"format", "json"}, {"formatversion", "2"}, {"generator", "search"}, {"gsrnamespace", "6"}, {"gsrlimit", "30"}, {"prop", "imageinfo"}, {"iiprop", "url%7Csize%7Cmime%7Cextmetadata"}, {"iiurlwidth", "500"}, {"iiextmetadatafilter", "LicenseShortName%7CArtist%7CObjectName"}}) q.addQueryItem(k, v);
        q.addQueryItem("gsroffset", QString::number((page - 1) * 30)), q.addQueryItem("gsrsearch", QUrl::toPercentEncoding(words + " filetype:bitmap filew:>1919"));
    } else if (key == "nasa") {
        u = QUrl("https://images-api.nasa.gov/search");
        q.addQueryItem("q", QUrl::toPercentEncoding(words)), q.addQueryItem("media_type", "image"), q.addQueryItem("page_size", "40"), q.addQueryItem("page", QString::number(page));
    } else if (key == "met") {
        u = QUrl("https://collectionapi.metmuseum.org/public/collection/v1.1/search");
        q.addQueryItem("hasImages", "true"), q.addQueryItem("medium", "Paintings"), q.addQueryItem("limit", "24"), q.addQueryItem("offset", QString::number((page - 1) * 24)), q.addQueryItem("q", QUrl::toPercentEncoding(words));
    } else if (key == "wellcome") {
        u = QUrl("https://api.wellcomecollection.org/catalogue/v2/images");
        q.addQueryItem("query", QUrl::toPercentEncoding(words)), q.addQueryItem("locations.license", "pdm,cc-0,cc-by"), q.addQueryItem("pageSize", "40"), q.addQueryItem("page", QString::number(page));
    }
    u.setQuery(q);
    return u;
}

inline Pics wallhaven(const QJsonObject& o) {
    Pics out;
    for (const QJsonValue& v : o["data"].toArray()) {
        if (v["purity"].toString() != "sfw") continue;                // asked for nothing else; and believed only when it says so
        Pic p;
        p.source = "wallhaven", p.id = "wallhaven:" + v["id"].toString(), p.title = "Wallhaven " + v["id"].toString(), p.licence = "Not stated; it is its author's";
        p.page = https(v["url"].toString()).toString(), p.thumb = https(v["thumbs"]["large"].toString()), p.full = https(v["path"].toString()), p.size = {v["dimension_x"].toInt(), v["dimension_y"].toInt()};
        if (p.full.isValid() && p.thumb.isValid()) out << p;
    }
    return out;
}
inline Pics commons(const QJsonObject& o) {
    QList<std::pair<int, Pic>> found;
    for (const QJsonValue& v : o["query"]["pages"].toArray()) {
        const QJsonObject i = v["imageinfo"][0].toObject(), m = i["extmetadata"].toObject();
        const QString mime = i["mime"].toString();
        Pic p;
        p.size = {i["width"].toInt(), i["height"].toInt()};
        if ((mime != "image/jpeg" && mime != "image/png" && mime != "image/webp") || p.size.width() < p.size.height() * 6 / 5 || p.size.width() > p.size.height() * 4) continue;
        p.source = "commons", p.id = "commons:" + QString::number(v["pageid"].toInteger());
        p.title = plain(v["title"].toString()).remove(QRegularExpression("^File:|\\.[A-Za-z]{3,4}$")), p.author = plain(m["Artist"]["value"].toString()), p.licence = plain(m["LicenseShortName"]["value"].toString());
        p.page = https(i["descriptionurl"].toString()).toString(), p.thumb = https(i["thumburl"].toString()), p.full = https(i["url"].toString());
        if (p.licence.isEmpty()) continue;                            // with no licence said, it is not offered
        // a picture of a hundred megapixels is no use on a screen: Commons makes one 3840 wide
        if (p.size.width() > 5000) { QString t = p.thumb.toString(); t.replace(QRegularExpression("/\\d+px-"), "/3840px-"); if (t != p.thumb.toString()) p.full = QUrl(t); }
        if (p.full.isValid() && p.thumb.isValid()) found << std::pair{v["index"].toInt(), p};
    }
    std::stable_sort(found.begin(), found.end(), [](auto& a, auto& b) { return a.first < b.first; });
    Pics out;
    for (auto& f : found) out << f.second;
    return out;
}
inline Pics nasa(const QJsonObject& o) {
    Pics out;
    for (const QJsonValue& v : o["collection"]["items"].toArray()) {
        const QJsonObject d = v["data"][0].toObject();
        Pic p;
        p.source = "nasa", p.id = "nasa:" + d["nasa_id"].toString(), p.title = d["title"].toString().simplified().left(200), p.licence = "Free to use, credit NASA";
        p.author = d["secondary_creator"].toString(d["photographer"].toString("NASA")).simplified().left(200);
        p.page = "https://images.nasa.gov/details/" + QUrl::toPercentEncoding(d["nasa_id"].toString());
        for (const QJsonValue& l : v["links"].toArray()) {
            const QString h = l["href"].toString(), low = h.toLower();
            if (!low.endsWith(".jpg") && !low.endsWith(".jpeg") && !low.endsWith(".png")) continue;
            const QSize s(l["width"].toInt(), l["height"].toInt());
            if (s.width() > p.size.width()) p.size = s, p.full = https(h);
            if (l["rel"].toString() == "preview" || p.thumb.isEmpty()) p.thumb = https(h);
        }
        if (p.full.isValid() && p.thumb.isValid() && p.size.width() >= 1600 && p.size.width() * 5 >= p.size.height() * 6) out << p;
    }
    return out;
}
inline Pic met(const QJsonObject& o) {
    Pic p;
    if (!o["isPublicDomain"].toBool()) return p;
    p.full = https(o["primaryImage"].toString()), p.thumb = https(o["primaryImageSmall"].toString());
    if (!p.full.isValid() || !p.thumb.isValid()) return p;
    p.source = "met", p.id = "met:" + QString::number(o["objectID"].toInteger()), p.title = o["title"].toString().simplified().left(200), p.licence = "Public domain (CC0)";
    p.author = QStringList{o["artistDisplayName"].toString(), o["objectDate"].toString()}.filter(QRegularExpression(".")).join(", "), p.page = https(o["objectURL"].toString()).toString();
    return p;
}
inline Pics wellcome(const QJsonObject& o) {
    Pics out;
    for (const QJsonValue& v : o["results"].toArray()) {
        const QJsonObject l = v["locations"][0].toObject();
        const QString info = l["url"].toString(), lic = l["license"]["id"].toString();
        const double shape = v["aspectRatio"].toDouble();
        if (!info.endsWith("/info.json") || (lic != "pdm" && lic != "cc-0" && lic != "cc-by") || shape < 1.2 || shape > 4) continue;
        const QString base = info.chopped(10);
        Pic p;
        p.source = "wellcome", p.id = "wellcome:" + v["id"].toString(), p.title = v["source"]["title"].toString().simplified().left(200), p.author = l["credit"].toString("Wellcome Collection"), p.licence = l["license"]["label"].toString();
        p.page = "https://wellcomecollection.org/works/" + v["source"]["id"].toString(), p.thumb = https(base + "/full/500,/0/default.jpg"), p.full = https(base + "/full/max/0/default.jpg");
        if (p.full.isValid() && p.thumb.isValid()) out << p;
    }
    return out;
}

// ---------------------------------------------------------------- the net itself: one door, with limits
class Net : public QObject {
public:
    using Done = std::function<void(QByteArray, QString)>;            // the answer, or why there is none
    explicit Net(QObject* parent = nullptr) : QObject(parent) {
        m_net.setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
        // the tests answer in the sources' place, on this computer
        const QUrl u(qEnvironmentVariable("SCRIM_NET"));
        if (u.scheme() == "http" && u.host() == "127.0.0.1") m_stand = u.toString(QUrl::StripTrailingSlash);
        trim();
    }
    // `keep`: seconds an answer on the disk is good for (0: neither read nor written); `most`: bytes
    QNetworkReply* get(const QUrl& url, qint64 keep, qint64 most, Done done, std::function<void(qint64, qint64)> part = {}) {
        const QString file = place::cache() + "/" + QString::fromLatin1(QCryptographicHash::hash(url.toEncoded(), QCryptographicHash::Sha256).toHex().left(40));
        if (keep > 0)
            if (const QFileInfo i(file); i.exists() && i.lastModified().secsTo(QDateTime::currentDateTime()) < keep)
                if (QFile f(file); f.open(QIODevice::ReadOnly)) { const QByteArray b = f.readAll(); QTimer::singleShot(0, this, [done, b] { done(b, {}); }); return nullptr; }
        if (url.scheme() != "https") { QTimer::singleShot(0, this, [done] { done({}, "only https addresses are fetched"); }); return nullptr; }
        QNetworkRequest r(m_stand.isEmpty() ? url : QUrl(m_stand + "/" + url.host() + url.path(QUrl::FullyEncoded) + (url.hasQuery() ? "?" + url.query(QUrl::FullyEncoded) : QString())));
        r.setHeader(QNetworkRequest::UserAgentHeader, "SCRIM/0.1 (desktop wallpaper program; Qt)");
        r.setTransferTimeout(20000), r.setMaximumRedirectsAllowed(4);
        QNetworkReply* a = m_net.get(r);
        connect(a, &QNetworkReply::downloadProgress, a, [a, most, part](qint64 n, qint64 of) { if (n > most || of > most) a->setProperty("large", true), a->abort(); else if (part) part(n, of); });
        connect(a, &QNetworkReply::finished, this, [=] {
            a->deleteLater();
            const int code = a->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (a->property("large").toBool()) { done({}, "too large"); return; }
            if (a->error() == QNetworkReply::OperationCanceledError) { done({}, a->property("stopped").toBool() ? "stopped" : "no answer in time"); return; }
            if (code == 429) { done({}, "asked too often; try again in a minute"); return; }
            if (a->error() != QNetworkReply::NoError) { done({}, code ? "it answered " + QString::number(code) : a->errorString()); return; }
            const QByteArray b = a->readAll();
            if (keep > 0) QDir().mkpath(place::cache()), place::write(file, b);
            done(b, {});
        });
        return a;
    }
private:
    static void trim() {                                              // the oldest go once there is more than 150 MB
        qint64 sum = 0;
        for (const QFileInfo& i : QDir(place::cache()).entryInfoList(QDir::Files, QDir::Time)) if ((sum += i.size()) > 150 << 20) QFile::remove(i.filePath());
    }
    QNetworkAccessManager m_net;
    QString m_stand;
};

// one search over the sources that are on; every source adds its page as it comes
class Search : public QObject {
public:
    std::function<void(const Pics&)> found;
    std::function<void(QString key, QString why)> silent;
    std::function<void()> settled;                                    // nobody is being waited for
    explicit Search(Net& n) : m_net(n) {}
    void ask(const QStringList& keys, const QString& words) { ++m_round, m_keys = keys, m_words = words.simplified().left(100), m_page = 0, m_open = 0; more(); }
    void stop() { ++m_round, m_keys.clear(), m_open = 0; }
    bool busy() const { return m_open > 0; }
    void more() {
        if (m_open > 0 || m_keys.isEmpty()) return;
        ++m_page;
        for (const QString& k : m_keys) {
            const Source* s = byKey(k);
            const QString w = m_words.isEmpty() && s ? s->first : m_words;
            if (!s || (w.isEmpty() && k != "wallhaven")) continue;
            one(question(k, w, m_page), k, [this, k](const QJsonObject& o) {
                if (k == "commons" && o.contains("error")) { miss(k, "its search is too busy; try again in a moment"); return; }
                if (k == "met") { for (const QJsonValue& id : o["objectIDs"].toArray()) one(QUrl("https://collectionapi.metmuseum.org/public/collection/v1/objects/" + QString::number(id.toInteger())), k, [this](const QJsonObject& w) { if (const Pic p = met(w); p.full.isValid()) give({p}); }, 7 * 86400); return; }
                const Pics l = k == "wallhaven" ? wallhaven(o) : k == "commons" ? commons(o) : k == "nasa" ? nasa(o) : wellcome(o);
                if (l.isEmpty()) end(k); else give(l);
            });
        }
        if (m_open == 0 && settled) settled();
    }
private:
    void one(const QUrl& u, const QString& key, std::function<void(const QJsonObject&)> then, qint64 keep = 3600) {
        const int round = m_round;
        ++m_open;
        m_net.get(u, keep, 8 << 20, [=, this](const QByteArray& b, const QString& why) {
            if (round != m_round) return;
            const QJsonDocument d = QJsonDocument::fromJson(b);
            if (!why.isEmpty()) miss(key, why); else if (!d.isObject()) miss(key, "it answered something else"); else then(d.object());
            if (--m_open == 0 && settled) settled();
        });
    }
    void give(const Pics& l) { if (found) found(l); }
    void end(const QString& k) { m_keys.removeAll(k); }               // no more pages there
    void miss(const QString& k, const QString& why) { end(k); if (silent) silent(k, why); }
    Net& m_net;
    QStringList m_keys;
    QString m_words;
    int m_round = 0, m_page = 0, m_open = 0;
};

}  // namespace sources
