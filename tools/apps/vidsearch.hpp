// vidsearch.hpp — one query, several video sources, one list (GLOAM's SEARCH page): the successor of scripts/vidsearch.py,
// now inside GLOAM (no process of its own; `revish-gloam --vidsearch …` prints the same JSON for a look).
//
// Sources, in this order in the results (the `sources` list picks them):
//   yt          YouTube through yt-dlp (ytsearch, no API key, no scraping of our own)
//   peertube    SepiaSearch — the federated PeerTube index (sepiasearch.org)
//   dailymotion Dailymotion public API
//   odysee      Odysee / LBRY (lighthouse index)
//   archive     Internet Archive moving images (public domain films, talks, shows)
//   ccc         media.ccc.de — CCC and other conference talks
//   commons     Wikimedia Commons video files (CC / public domain)
//   soundcloud  SoundCloud through yt-dlp (audio)
//   links       "open in the browser" rows: where a film or series streams legally (JustWatch), plus Filmweb / IMDb /
//               the YouTube results page
//
// Everything playable is handed to mpv (which uses yt-dlp), so GLOAM plays it inline.
// Result: {"query", "offset", "items": [{source, title, subtitle, duration, url, thumb, kind}], "errors": {source: why}}
// kind: "play" = open in the player · "open" = open in a browser
#pragma once
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

#include <cctype>
#include <functional>

namespace vidsearch {

inline const QByteArray UA = "gloam/1.0 (+revish shell)";
inline const int TIMEOUT_MS = 12000;
inline const QString DEFAULT_SOURCES = "yt,peertube,dailymotion,odysee,archive,ccc,links";
inline const QStringList SOURCES = {"yt", "peertube", "dailymotion", "odysee", "archive", "ccc", "commons", "soundcloud"};

// urllib.parse.quote_plus
inline QString quotePlus(const QString& text) {
    QString out;
    for (unsigned char c : text.toUtf8()) {
        if (isalnum(c) || c == '_' || c == '.' || c == '-' || c == '~') out += QChar(c);
        else if (c == ' ') out += '+';
        else out += QString("%%1").arg(int(c), 2, 16, QChar('0')).toUpper();
    }
    return out;
}
inline QString urlencode(const QList<QPair<QString, QString>>& pairs) {
    QStringList parts;
    for (auto& [k, v] : pairs) parts << quotePlus(k) + "=" + quotePlus(v);
    return parts.join("&");
}

// Python's `value or ""` for a JSON value shown as text
inline QString text(const QJsonValue& v) {
    if (v.isString()) return v.toString();
    if (v.isDouble() && v.toDouble() != 0) return v.toVariant().toString();
    return "";
}
inline QString joinDot(const QStringList& parts) {
    QStringList kept;
    for (const QString& p : parts) if (!p.isEmpty()) kept << p;
    return kept.join(" · ");
}
inline bool toInt(const QJsonValue& v, qint64& n) {
    if (v.isDouble()) { n = qint64(v.toDouble()); return true; }
    if (v.isString()) { bool ok; n = v.toString().trimmed().toLongLong(&ok); return ok; }
    if (v.isBool()) { n = v.toBool(); return true; }
    return false;
}
inline QString fmtDuration(const QJsonValue& v) {
    qint64 s;
    if (v.isDouble()) s = qint64(v.toDouble());
    else if (v.isString()) { bool ok; double d = v.toString().trimmed().toDouble(&ok); if (!ok) return ""; s = qint64(d); }
    else return "";
    if (s <= 0) return "";
    qint64 h = s / 3600, m = s % 3600 / 60, sec = s % 60;
    return h ? QString("%1:%2:%3").arg(h).arg(m, 2, 10, QChar('0')).arg(sec, 2, 10, QChar('0'))
             : QString("%1:%2").arg(m).arg(sec, 2, 10, QChar('0'));
}
inline QString compact(const QJsonValue& v) {
    qint64 n;
    if (!toInt(v, n)) return "";
    for (auto [div, suf] : {std::pair<qint64, const char*>{1000000000, "B"}, {1000000, "M"}, {1000, "k"}})
        if (n >= div) {
            QString s = QString::number(double(n) / double(div), 'f', 1);
            while (s.endsWith('0')) s.chop(1);
            if (s.endsWith('.')) s.chop(1);
            return s + suf;
        }
    return QString::number(n);
}
inline QString suffixOf(const QString& name) {               // pathlib's suffix
    int i = name.lastIndexOf('.');
    return i > 0 && i < name.size() - 1 ? name.mid(i).toLower() : "";
}
inline QJsonObject item(const QString& source, const QString& title, const QString& subtitle, const QString& duration,
                        const QString& url, const QString& thumb, const QString& kind = "play") {
    return {{"source", source}, {"title", title}, {"subtitle", subtitle}, {"duration", duration}, {"url", url}, {"thumb", thumb}, {"kind", kind}};
}

// Films and series: where they legally stream, plus the usual databases.
inline QJsonArray linkRows(const QString& q) {
    QString e = quotePlus(q);
    return {
        item("WATCH ON", QString("JustWatch — where “%1” streams (PL)").arg(q), "Netflix / Max / Disney+ / Prime / free services, all at once",
             "", "https://www.justwatch.com/pl/szukaj?q=" + e, "", "open"),
        item("WATCH ON", QString("Filmweb — “%1”").arg(q), "opinie, obsada, gdzie obejrzeć", "", "https://www.filmweb.pl/search?q=" + e, "", "open"),
        item("WATCH ON", QString("IMDb — “%1”").arg(q), "ratings, cast, trailers", "", "https://www.imdb.com/find/?q=" + e, "", "open"),
        item("WATCH ON", QString("YouTube — full results for “%1”").arg(q), "the results page in the browser", "",
             "https://www.youtube.com/results?search_query=" + e, "", "open"),
    };
}

// ----------------------------------------------------------------- the sources' answers, as items
inline QJsonArray dailymotion(const QJsonDocument& d, int limit) {
    QJsonArray out;
    for (auto x : d.object().value("list").toArray()) {
        if (out.size() >= limit) break;
        QJsonObject v = x.toObject();
        QString views = compact(v.value("views_total"));
        out.append(item("DAILYMOTION", text(v.value("title")), joinDot({text(v.value("owner.screenname")), views.isEmpty() ? "" : views + " views"}),
                        fmtDuration(v.value("duration")),
                        text(v.value("url")).isEmpty() ? "https://www.dailymotion.com/video/" + v.value("id").toVariant().toString() : text(v.value("url")),
                        text(v.value("thumbnail_240_url"))));
    }
    return out;
}
inline QJsonArray odysee(const QJsonDocument& d, int limit) {
    QJsonArray out;
    QJsonArray all = d.isArray() ? d.array() : QJsonArray();
    for (int i = 0; i < all.size() && i < limit; i++) {
        QJsonObject v = all[i].toObject();
        QString name = text(v.value("name")), claim = text(v.value("claimId"));
        QString media = text(v.value("mediaType"));
        if (media.isEmpty()) media = text(v.value("media_type"));
        if (media.isEmpty()) media = text(v.value("value_type"));
        media = media.toLower();
        bool kindOk = (media.isEmpty() || media == "video" || media == "audio" || media == "stream") && !media.startsWith("image");
        static const QStringList images = {".jpg", ".jpeg", ".png", ".gif", ".webp", ".avif", ".bmp", ".svg", ".tif", ".tiff"};
        if (images.contains(suffixOf(name))) kindOk = false;  // a claim name like "my-photo.jpg" is not something to play either
        if (name.isEmpty() || claim.isEmpty() || !kindOk) continue;
        QString title = text(v.value("title"));
        out.append(item("ODYSEE", title.isEmpty() ? name : title, text(v.value("channel")), fmtDuration(v.value("duration")),
                        QString("https://odysee.com/%1:%2").arg(name, claim), text(v.value("thumbnail_url"))));
    }
    return out;
}
inline QJsonArray ccc(const QJsonDocument& d, int limit, int offset) {
    QJsonArray out, events = d.object().value("events").toArray();
    for (int i = offset; i < events.size() && i < offset + limit; i++) {
        QJsonObject e = events[i].toObject();
        QStringList persons;
        for (auto p : e.value("persons").toArray()) persons << p.toVariant().toString();
        QString url = text(e.value("frontend_link"));
        if (url.isEmpty()) url = text(e.value("url"));
        QString thumb = text(e.value("thumb_url"));
        if (thumb.isEmpty()) thumb = text(e.value("poster_url"));
        if (url.isEmpty()) continue;
        out.append(item("CCC", text(e.value("title")), joinDot({text(e.value("conference_title")), persons.join(", ")}),
                        fmtDuration(e.value("length")), url, thumb));
    }
    return out;
}
inline QJsonArray commons(const QJsonDocument& d, int limit) {
    QJsonArray out, pages = d.object().value("query").toObject().value("pages").toArray();
    for (int i = 0; i < pages.size() && i < limit; i++) {
        QJsonObject pg = pages[i].toObject();
        QJsonArray infos = pg.value("imageinfo").toArray();
        QJsonObject info = infos.isEmpty() ? QJsonObject() : infos[0].toObject();
        if (text(info.value("url")).isEmpty()) continue;
        out.append(item("COMMONS", text(pg.value("title")).replace("File:", ""), "Wikimedia Commons · " + text(info.value("mime")),
                        fmtDuration(info.value("duration")), info.value("url").toString(), text(info.value("thumburl"))));
    }
    return out;
}
inline QJsonArray peertube(const QJsonDocument& d, int limit) {
    QJsonArray out, data = d.object().value("data").toArray();
    for (int i = 0; i < data.size() && i < limit; i++) {
        QJsonObject v = data[i].toObject(), account = v.value("account").toObject();
        QString who = text(account.value("displayName")), host = text(account.value("host"));
        QString path = text(v.value("thumbnailPath"));
        QString url = text(v.value("url"));
        if (url.isEmpty()) continue;
        out.append(item("PEERTUBE", text(v.value("name")), joinDot({who, host}), fmtDuration(v.value("duration")), url,
                        path.isEmpty() ? "" : "https://" + account.value("host").toString() + path));
    }
    return out;
}
inline QJsonArray archive(const QJsonDocument& d, int limit) {
    QJsonArray out, docs = d.object().value("response").toObject().value("docs").toArray();
    for (int i = 0; i < docs.size() && i < limit; i++) {
        QJsonObject x = docs[i].toObject();
        QString who;
        if (x.value("creator").isArray()) {
            QStringList all;
            for (auto c : x.value("creator").toArray()) all << c.toVariant().toString();
            who = all.join(", ");
        } else who = text(x.value("creator"));
        QString id = x.value("identifier").toVariant().toString();
        QString downloads = text(x.value("downloads")).isEmpty() ? "" : compact(x.value("downloads")) + " dl";
        QString title = text(x.value("title"));
        out.append(item("ARCHIVE", title.isEmpty() ? id : title, joinDot({who, text(x.value("year")), downloads}), "",
                        "https://archive.org/details/" + id, "https://archive.org/services/img/" + id));
    }
    return out;
}
inline QJsonArray ytdlp(const QJsonDocument& d, const QString& source, int limit, int offset) {
    QJsonArray out, entries = d.object().value("entries").toArray();
    for (int i = offset; i < entries.size() && i < offset + limit; i++) {
        QJsonObject e = entries[i].toObject();
        QString url = text(e.value("url")), id = text(e.value("id"));
        if (url.isEmpty() && id.isEmpty()) continue;
        QString views = compact(e.value("view_count"));
        QString who = text(e.value("uploader"));
        if (who.isEmpty()) who = text(e.value("channel"));
        QJsonArray thumbs = e.value("thumbnails").toArray();
        QString thumb = text(e.value("thumbnail"));
        if (thumb.isEmpty() && !thumbs.isEmpty()) thumb = text(thumbs[0].toObject().value("url"));
        if (thumb.isEmpty() && source == "YOUTUBE" && !id.isEmpty()) thumb = "https://i.ytimg.com/vi/" + id + "/mqdefault.jpg";
        QString title = text(e.value("title"));
        out.append(item(source, title.isEmpty() ? id : title, joinDot({who, views.isEmpty() ? "" : views + " views"}),
                        fmtDuration(e.value("duration")), url.isEmpty() ? "https://www.youtube.com/watch?v=" + id : url, thumb));
    }
    return out;
}

// One search: every source at once, the answer when the last one is in (at most a minute). Deletes itself afterwards;
// abort() drops it without an answer (a newer search took over).
class Search : public QObject {
public:
    using Done = std::function<void(const QJsonObject&)>;
    Search(QNetworkAccessManager* nam, const QString& query, int limit, int offset, const QString& sources, Done done)
        : nam(nam), q(query), limit(std::max(1, limit)), offset(std::max(0, offset)), done(std::move(done)) {
        for (const QString& s : sources.split(',')) if (!s.trimmed().isEmpty()) wanted << s.trimmed();
    }
    void start() {
        guard.setSingleShot(true);
        connect(&guard, &QTimer::timeout, this, [this] {
            for (const QString& s : running) errors[s] = "timed out";
            running.clear();
            finish();
        });
        guard.start(60000);
        for (const QString& s : wanted) {
            if (!SOURCES.contains(s) || running.contains(s)) continue;
            running << s;
            if (s == "yt") ytdlpSearch(s, "ytsearch", "YOUTUBE");
            else if (s == "soundcloud") ytdlpSearch(s, "scsearch", "SOUNDCLOUD");
            else if (s == "dailymotion")
                get(s, "https://api.dailymotion.com/videos?" + urlencode({{"search", q}, {"limit", QString::number(std::min(limit, 100))},
                        {"page", QString::number(offset / limit + 1)}, {"sort", "relevance"},
                        {"fields", "id,title,duration,url,views_total,thumbnail_240_url,owner.screenname"}}),
                    [this](const QJsonDocument& d) { return dailymotion(d, limit); });
            else if (s == "odysee")       // without claimType/mediaType the index also returns pictures, posts and channels
                get(s, "https://lighthouse.odysee.tv/search?" + urlencode({{"s", q}, {"size", QString::number(std::min(limit, 20))},
                        {"from", QString::number(offset)}, {"nsfw", "false"}, {"claimType", "file"}, {"mediaType", "video"}}),
                    [this](const QJsonDocument& d) { return odysee(d, limit); });
            else if (s == "ccc")
                get(s, "https://api.media.ccc.de/public/events/search?" + urlencode({{"q", q}}),
                    [this](const QJsonDocument& d) { return ccc(d, limit, offset); });
            else if (s == "commons")
                get(s, "https://commons.wikimedia.org/w/api.php?" + urlencode({{"action", "query"}, {"format", "json"}, {"formatversion", "2"},
                        {"generator", "search"}, {"gsrsearch", "filetype:video " + q}, {"gsrlimit", QString::number(std::min(limit, 20))},
                        {"gsroffset", QString::number(offset)}, {"gsrnamespace", "6"}, {"prop", "imageinfo"}, {"iiprop", "url|size|mime"},
                        {"iiurlwidth", "320"}}),
                    [this](const QJsonDocument& d) { return commons(d, limit); });
            else if (s == "peertube")
                get(s, "https://sepiasearch.org/api/v1/search/videos?" + urlencode({{"search", q}, {"count", QString::number(std::min(limit, 20))},
                        {"start", QString::number(offset)}, {"sort", "-match"}}),
                    [this](const QJsonDocument& d) { return peertube(d, limit); });
            else if (s == "archive")
                get(s, "https://archive.org/advancedsearch.php?" + urlencode({{"q", "(" + q + ") AND mediatype:(movies)"},
                        {"rows", QString::number(std::min(limit, 50))}, {"page", QString::number(offset / limit + 1)}, {"output", "json"},
                        {"sort[]", "downloads desc"}}) + "&fl%5B%5D=identifier&fl%5B%5D=title&fl%5B%5D=year&fl%5B%5D=creator&fl%5B%5D=downloads",
                    [this](const QJsonDocument& d) { return archive(d, limit); });
        }
        if (running.isEmpty()) QTimer::singleShot(0, this, [this] { finish(); });
    }
    void abort() {
        aborted = true;
        for (auto& p : procs) if (p) { p->disconnect(this); p->kill(); }
        for (auto& r : replies) if (r) { r->disconnect(this); r->abort(); r->deleteLater(); }
        deleteLater();
    }

private:
    QNetworkAccessManager* nam;
    QString q;
    int limit, offset;
    Done done;
    QStringList wanted, running;
    QMap<QString, QJsonArray> bySource;
    QJsonObject errors;
    QTimer guard;
    bool finished = false, aborted = false;
    QList<QPointer<QProcess>> procs;
    QList<QPointer<QNetworkReply>> replies;

    void settle(const QString& s, const QJsonArray& items, const QString& error) {
        if (!running.contains(s)) return;
        running.removeAll(s);
        if (error.isEmpty()) bySource[s] = items; else errors[s] = error.left(200);
        if (running.isEmpty()) finish();
    }
    void finish() {
        if (finished || aborted) return;
        finished = true;
        guard.stop();
        QJsonArray items = wanted.contains("links") && offset == 0 ? linkRows(q) : QJsonArray();
        for (const QString& s : wanted)                      // in the order asked for
            for (auto x : bySource.value(s)) items.append(x);
        QJsonObject out{{"query", q}, {"offset", offset}, {"items", items}, {"errors", errors}};
        if (done) done(out);
        for (auto& p : procs) if (p) { p->disconnect(this); p->kill(); }
        for (auto& r : replies) if (r) { r->disconnect(this); r->abort(); r->deleteLater(); }
        deleteLater();
    }
    void get(const QString& s, const QString& url, std::function<QJsonArray(const QJsonDocument&)> parse) {
        QNetworkRequest req{QUrl(url)};
        req.setRawHeader("User-Agent", UA);
        req.setRawHeader("Accept", "application/json");
        req.setTransferTimeout(TIMEOUT_MS);
        QNetworkReply* r = nam->get(req);
        replies << r;
        connect(r, &QNetworkReply::finished, this, [this, s, r, parse] {
            r->deleteLater();
            if (r->error() != QNetworkReply::NoError) {
                int code = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                settle(s, {}, code ? QString("HTTPError: HTTP Error %1: %2").arg(code).arg(r->attribute(QNetworkRequest::HttpReasonPhraseAttribute).toString())
                                   : "URLError: " + r->errorString());
                return;
            }
            QJsonParseError err;
            QJsonDocument d = QJsonDocument::fromJson(r->readAll(), &err);
            if (err.error != QJsonParseError::NoError) { settle(s, {}, "JSONDecodeError: " + err.errorString()); return; }
            settle(s, parse(d), "");
        });
    }
    // yt-dlp has no offset: ask for everything up to this page and cut the earlier results off
    void ytdlpSearch(const QString& s, const QString& key, const QString& source) {
        QString exe = QStandardPaths::findExecutable("yt-dlp");
        if (exe.isEmpty()) { QTimer::singleShot(0, this, [this, s] { settle(s, {}, "RuntimeError: yt-dlp not installed"); }); return; }
        auto* p = new QProcess(this);
        procs << p;
        QTimer::singleShot(90000, p, [p] { p->kill(); });
        connect(p, &QProcess::finished, this, [this, s, p, source](int code, QProcess::ExitStatus status) {
            p->deleteLater();
            QByteArray out = p->readAllStandardOutput();
            if (status != QProcess::NormalExit || code != 0) {
                QStringList lines = QString::fromUtf8(p->readAllStandardError()).trimmed().split('\n', Qt::SkipEmptyParts);
                settle(s, {}, "RuntimeError: " + (lines.isEmpty() ? QString("yt-dlp failed") : lines.last().left(200)));
                return;
            }
            QJsonParseError err;
            QJsonDocument d = QJsonDocument::fromJson(out.isEmpty() ? QByteArray("{}") : out, &err);
            if (err.error != QJsonParseError::NoError) { settle(s, {}, "JSONDecodeError: " + err.errorString()); return; }
            settle(s, ytdlp(d, source, limit, offset), "");
        });
        p->start(exe, {"--ignore-config", "--no-warnings", "--flat-playlist", "-J", QString("%1%2:%3").arg(key).arg(limit + offset).arg(q)});
    }
};

}  // namespace vidsearch
