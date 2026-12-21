// web.hpp — music from outside the library, through yt-dlp (the user's wish, 2026-12-21): a search on the sites it
// knows, or a link pasted (a song, a set, a playlist). What is found plays at once as a stream (mpv asks yt-dlp for the
// sound: the queue keeps it as "ytdl://" and the page's address), or is saved into the library as a file of its own,
// tagged, in a folder "From the web" under the first library folder. Nothing is asked of any site until the user
// searches, plays or saves. LACQUER_YTDLP names another yt-dlp (the tests give one that answers from files).
#pragma once

#include "core.hpp"

#include <QJsonArray>
#include <QProcess>
#include <QStandardPaths>

namespace music {

struct WebItem { QString url, title, by, site, thumb; double length = 0; bool list = false; int count = 0; };

inline QString ytdlp() {
    QString own = qEnvironmentVariable("LACQUER_YTDLP");
    if (!own.isEmpty()) return own;
    return QStandardPaths::findExecutable("yt-dlp");
}
inline bool isWeb(const QString& path) { return path.startsWith("ytdl://"); }
inline QString webPage(const QString& path) { return isWeb(path) ? path.mid(7) : path; }
inline bool isLink(const QString& q) { return q.startsWith("http://") || q.startsWith("https://"); }

// what to ask: twelve hits of a search, or what a link holds (a playlist's songs listed, not opened one by one)
inline QStringList searchArgs(const QString& query) {
    QString what = isLink(query) ? query : "ytsearch12:" + query;
    return {"--flat-playlist", "--dump-single-json", "--no-warnings", "--ignore-config", "--", what};
}
inline WebItem webItem(const QJsonObject& o) {
    WebItem w;
    w.url = o.value("webpage_url").toString(o.value("url").toString());
    if (!isLink(w.url) && o.value("ie_key").toString() == "Youtube" && !o.value("id").toString().isEmpty())
        w.url = "https://www.youtube.com/watch?v=" + o.value("id").toString();
    w.title = o.value("title").toString(w.url);
    w.by = o.value("uploader").toString(o.value("channel").toString(o.value("artist").toString()));
    w.site = o.value("extractor_key").toString(o.value("ie_key").toString());
    w.length = o.value("duration").toDouble();
    const QJsonArray th = o.value("thumbnails").toArray();
    if (!th.isEmpty()) w.thumb = th.first().toObject().value("url").toString();           // the smallest comes first
    if (w.thumb.isEmpty()) w.thumb = o.value("thumbnail").toString();
    return w;
}
// yt-dlp's answer: a search or a playlist gives its entries, one song gives itself
inline std::vector<WebItem> parseWeb(const QByteArray& json, WebItem* whole = nullptr) {
    std::vector<WebItem> out;
    const QJsonObject o = QJsonDocument::fromJson(json).object();
    if (o.isEmpty()) return out;
    if (o.value("_type").toString() == "playlist") {
        for (const QJsonValue& v : o.value("entries").toArray()) {
            WebItem w = webItem(v.toObject());
            if (isLink(w.url)) out.push_back(w);
        }
        if (whole) {
            *whole = webItem(o);
            whole->list = !o.value("webpage_url").toString().contains("ytsearch") && !o.value("id").toString().startsWith("ytsearch")
                          && o.value("extractor_key").toString() != "YoutubeSearch";
            whole->count = int(out.size());
        }
    } else {
        WebItem w = webItem(o);
        if (isLink(w.url)) out.push_back(w);
    }
    return out;
}

inline QString webFolder(const QStringList& libraryFolders) {
    QString root = libraryFolders.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::MusicLocation) : libraryFolders.first();
    return root + "/From the web";
}
// a song saved: the sound alone in the format asked, the page's tags and picture in it, under the uploader's name;
// a playlist: in a folder of its own, numbered. The finished files are printed, one a line.
inline QStringList saveArgs(const QString& url, const QString& folder, const QString& format, bool list) {
    QString name = list ? "%(playlist_title)s/%(playlist_index)02d %(title)s.%(ext)s" : "%(uploader,channel|Unknown)s/%(title)s.%(ext)s";
    QStringList a = {"--ignore-config", "--no-warnings", "--newline", "-x", "--audio-format", format.isEmpty() ? "opus" : format,
                     "--embed-metadata", "--embed-thumbnail", "--convert-thumbnails", "jpg",
                     "--parse-metadata", "%(uploader,channel)s:%(artist)s",
                     "--progress-template", "download:lacquer-progress %(progress._percent_str)s",
                     "--print", "after_move:filepath", "-P", folder, "-o", name};
    if (!list) a << "--no-playlist";
    a << "--" << url;
    return a;
}

// what a web stream is called in the bar and the lists, kept between runs (the queue may hold them)
inline QString webNamesFile() { return stateDir() + "/web.json"; }
inline void keepWebName(const WebItem& w) {
    QJsonObject all = readObject(webNamesFile());
    all.insert("ytdl://" + w.url, QJsonObject{{"title", w.title}, {"by", w.by}, {"site", w.site}, {"length", w.length}});
    writeObject(webNamesFile(), all);
}
inline Track webTrack(const WebItem& w) {
    Track t;
    t.path = "ytdl://" + w.url, t.title = w.title, t.artist = t.trackartist = w.by.isEmpty() ? w.site : w.by;
    t.album = w.site, t.genre = "Web", t.length = w.length;
    return t;
}
inline std::vector<Track> webNames() {
    std::vector<Track> out;
    const QJsonObject all = readObject(webNamesFile());
    for (auto it = all.begin(); it != all.end(); ++it) {
        QJsonObject o = it.value().toObject();
        WebItem w{webPage(it.key()), o.value("title").toString(), o.value("by").toString(), o.value("site").toString(), {}, o.value("length").toDouble()};
        out.push_back(webTrack(w));
    }
    return out;
}

}  // namespace music
