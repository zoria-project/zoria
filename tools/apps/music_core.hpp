// music_core.hpp — what the music player knows and keeps, without a window (music.cpp draws it): the library read
// from the tags (ffmpeg's libavformat, as GLOAM read them), ratings and play counts, playlists (plain M3U files any
// player reads, and automatic ones made by a rule), and the equaliser with its profiles. Everything is a file of the
// user's own: nothing is sent anywhere.
//
//   library cache   $XDG_CACHE_HOME/revish-music/library.json      path -> tags, read again only when the file changed
//   ratings, plays  $XDG_STATE_HOME/revish-music/stats.json         path -> { rating 0..5, plays, last (unix seconds), added }
//   playlists       $XDG_DATA_HOME/revish-music/playlists/NAME.m3u8
//   automatic ones  $XDG_CONFIG_HOME/revish-music/auto.json         [{ name, field, op, value, sort, limit }]
//   equaliser       $XDG_CONFIG_HOME/revish-music/eq.json           { current, profiles: { NAME: [10 gains in dB] } }
#pragma once

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QString>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

extern "C" {
#include <libavformat/avformat.h>
#include <libavutil/dict.h>
}

namespace music {

inline const QSet<QString> AUDIO_EXT = {"mp3", "flac", "ogg", "opus", "m4a", "aac", "wav", "wv", "ape", "alac", "aiff", "mka", "wma"};

inline QString envDir(const char* var, const QString& fallback) { QString v = qEnvironmentVariable(var); return v.isEmpty() ? fallback : v; }
inline QString cacheDir() { return envDir("XDG_CACHE_HOME", QDir::homePath() + "/.cache") + "/revish-music"; }
inline QString stateDir() { return envDir("XDG_STATE_HOME", QDir::homePath() + "/.local/state") + "/revish-music"; }
inline QString dataDir() { return envDir("XDG_DATA_HOME", QDir::homePath() + "/.local/share") + "/revish-music"; }
inline QString configDir() { return envDir("XDG_CONFIG_HOME", QDir::homePath() + "/.config") + "/revish-music"; }

inline QJsonObject readObject(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}
// whole or not at all: a file half written is never left behind
inline bool writeWhole(const QString& path, const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).path());
    QSaveFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit();
}
inline bool writeObject(const QString& path, const QJsonObject& o) { return writeWhole(path, QJsonDocument(o).toJson(QJsonDocument::Indented)); }

// ================================================================== a track and its tags
struct Track {
    QString path, title, artist, trackartist, albumartist, album, genre, year;
    int track = 0, disc = 0;
    double length = 0;
    qint64 m = 0;                                              // the file's modification time: the tags are read again when it changes
    QJsonObject json() const {
        return {{"path", path}, {"title", title}, {"artist", artist}, {"trackartist", trackartist}, {"albumartist", albumartist}, {"album", album},
                {"genre", genre}, {"track", track}, {"disc", disc}, {"year", year}, {"length", length}, {"m", m}};
    }
    static Track from(const QJsonObject& o) {
        Track t;
        t.path = o.value("path").toString(), t.title = o.value("title").toString(), t.artist = o.value("artist").toString();
        t.trackartist = o.value("trackartist").toString(), t.albumartist = o.value("albumartist").toString(), t.album = o.value("album").toString();
        t.genre = o.value("genre").toString(), t.year = o.value("year").toVariant().toString();
        t.track = o.value("track").toInt(), t.disc = o.value("disc").toInt();
        t.length = o.value("length").toDouble(), t.m = o.value("m").toInteger();
        return t;
    }
};

inline QString stemOf(const QString& path) {
    QString name = QFileInfo(path).fileName();
    int i = name.lastIndexOf('.');
    return i > 0 && i < name.size() - 1 ? name.left(i) : name;
}
inline int leadingNumber(const QString& s) {                  // "3/12" -> 3
    static const QRegularExpression re("^\\s*(\\d+)");
    auto m = re.match(s);
    return m.hasMatch() ? m.captured(1).toInt() : 0;
}

inline Track readTags(const QString& p) {
    Track t;
    t.path = p, t.title = stemOf(p), t.album = QFileInfo(QFileInfo(p).path()).fileName();
    AVFormatContext* ctx = nullptr;
    if (avformat_open_input(&ctx, QFile::encodeName(p).constData(), nullptr, nullptr) == 0) {
        int audio = -1;
        for (unsigned i = 0; i < ctx->nb_streams; i++)
            if (ctx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO && !(ctx->streams[i]->disposition & AV_DISPOSITION_ATTACHED_PIC)) { audio = int(i); break; }
        auto g = [&](const char* k) -> QString {              // the file's tags, or (Ogg, Opus) the audio stream's
            AVDictionaryEntry* e = av_dict_get(ctx->metadata, k, nullptr, 0);
            if (!e && audio >= 0) e = av_dict_get(ctx->streams[audio]->metadata, k, nullptr, 0);
            return e && e->value ? QString::fromUtf8(e->value).trimmed() : QString();
        };
        if (!g("title").isEmpty()) t.title = g("title");
        t.trackartist = g("artist");
        t.albumartist = g("album_artist");
        t.artist = t.albumartist.isEmpty() ? t.trackartist : t.albumartist;
        if (!g("album").isEmpty()) t.album = g("album");
        t.genre = g("genre");
        t.track = leadingNumber(g("track")), t.disc = leadingNumber(g("disc"));
        t.year = g("date").left(4);
        if (audio >= 0 && ctx->streams[audio]->duration != AV_NOPTS_VALUE && ctx->streams[audio]->duration > 0)
            t.length = double(ctx->streams[audio]->duration) * av_q2d(ctx->streams[audio]->time_base);
        else if (ctx->duration > 0)
            t.length = double(ctx->duration) / AV_TIME_BASE;
        else if (avformat_find_stream_info(ctx, nullptr) >= 0 && ctx->duration > 0)
            t.length = double(ctx->duration) / AV_TIME_BASE;
        avformat_close_input(&ctx);
    }
    if (t.artist.isEmpty()) {
        QString grand = QFileInfo(QFileInfo(QFileInfo(p).path()).path()).fileName();
        t.artist = grand.isEmpty() ? "Unknown artist" : grand;
    }
    if (t.trackartist.isEmpty()) t.trackartist = t.artist;
    if (t.genre.isEmpty()) t.genre = "Unknown";
    if (!t.track) {                                           // untagged: "01 Song.flac", "1. Song", "03-song"
        static const QRegularExpression re("^\\s*(\\d{1,3})(?:\\s*[-._)]\\s*|\\s+)\\S");
        auto m = re.match(stemOf(p));
        if (m.hasMatch()) t.track = m.captured(1).toInt();
    }
    return t;
}

// An album in one folder whose tracks name different artists and no album artist is a compilation: one album (by
// "Various Artists"), not one per artist.
inline void groupCompilations(std::vector<Track>& tracks) {
    std::map<std::pair<QString, QString>, std::vector<Track*>> groups;
    for (auto& t : tracks) groups[{t.album, QFileInfo(t.path).path()}].push_back(&t);
    for (auto& [key, ts] : groups) {
        if (ts.size() < 2) continue;
        bool anyAlbumArtist = false;
        QSet<QString> artists;
        for (auto* t : ts) { anyAlbumArtist |= !t->albumartist.isEmpty(); artists.insert(t->trackartist); }
        if (!anyAlbumArtist && artists.size() > 1)
            for (auto* t : ts) t->artist = "Various Artists";
    }
}

inline bool trackLess(const Track& a, const Track& b) {       // artist, album (by year), disc, number, title
    if (int c = a.artist.localeAwareCompare(b.artist)) return c < 0;
    if (a.year != b.year && a.album != b.album) return a.year < b.year;
    if (int c = a.album.localeAwareCompare(b.album)) return c < 0;
    if (a.disc != b.disc) return a.disc < b.disc;
    if (a.track != b.track) return a.track < b.track;
    return a.title.localeAwareCompare(b.title) < 0;
}

// every audio file under the roots; tags come from the cache while the file has not changed. `progress` is told now and then.
template <class Progress>
inline std::vector<Track> scan(const QStringList& roots, Progress progress) {
    const QString cache = cacheDir() + "/library.json";
    QJsonObject db = readObject(cache);
    if (db.value("_v").toInt() != 1) db = {};
    QJsonObject fresh{{"_v", 1}};
    std::vector<Track> out;
    QSet<QString> seen;
    for (const QString& root : roots) {
        QDirIterator it(root, QDir::Files | QDir::Readable, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
        while (it.hasNext()) {
            QString p = it.next();
            QFileInfo fi(p);
            if (!AUDIO_EXT.contains(fi.suffix().toLower()) || fi.fileName().startsWith('.')) continue;
            p = fi.absoluteFilePath();
            if (seen.contains(p)) continue;
            seen.insert(p);
            qint64 mt = fi.lastModified().toMSecsSinceEpoch();
            QJsonObject old = db.value(p).toObject();
            Track t;
            if (!old.isEmpty() && old.value("m").toInteger() == mt) t = Track::from(old);
            else { t = readTags(p); t.m = mt; }
            fresh[p] = t.json();
            out.push_back(t);
            if (out.size() % 250 == 0) progress(int(out.size()));
        }
    }
    writeWhole(cache, QJsonDocument(fresh).toJson(QJsonDocument::Compact));
    groupCompilations(out);
    std::sort(out.begin(), out.end(), trackLess);
    return out;
}
inline std::vector<Track> scan(const QStringList& roots) { return scan(roots, [](int) {}); }

// ================================================================== ratings and plays
struct Stats {
    QJsonObject all;
    QString file = stateDir() + "/stats.json";
    void load() { all = readObject(file); }
    bool save() const { return writeObject(file, all); }
    QJsonObject of(const QString& path) const { return all.value(path).toObject(); }
    int rating(const QString& path) const { return of(path).value("rating").toInt(); }
    int plays(const QString& path) const { return of(path).value("plays").toInt(); }
    qint64 last(const QString& path) const { return of(path).value("last").toInteger(); }
    qint64 added(const QString& path) const { return of(path).value("added").toInteger(); }
    void rate(const QString& path, int stars) { QJsonObject o = of(path); o["rating"] = std::clamp(stars, 0, 5); all[path] = o; }
    void played(const QString& path, qint64 when) { QJsonObject o = of(path); o["plays"] = o.value("plays").toInt() + 1; o["last"] = when; all[path] = o; }
    // the first time a track is seen is when it was added (the file's own time for what was there before the first scan)
    bool noteAdded(const Track& t) {
        QJsonObject o = of(t.path);
        if (o.contains("added")) return false;
        o["added"] = t.m / 1000;
        all[t.path] = o;
        return true;
    }
};

// ================================================================== playlists
inline QString safeName(const QString& name) {                // a name that is a file name: no folders, nothing hidden
    QString n = name.trimmed();
    n.replace(QRegularExpression("[/\\\\\\x00-\\x1f]"), " ");
    while (n.startsWith('.')) n.remove(0, 1);
    return n.left(120).trimmed();
}
inline QString playlistFile(const QString& name) { return dataDir() + "/playlists/" + safeName(name) + ".m3u8"; }
inline QStringList playlists() {
    QStringList out;
    for (const QString& f : QDir(dataDir() + "/playlists").entryList({"*.m3u8"}, QDir::Files, QDir::Name | QDir::IgnoreCase)) out << f.left(f.size() - 5);
    return out;
}
inline QStringList readPlaylist(const QString& name) {
    QStringList out;
    QFile f(playlistFile(name));
    if (!f.open(QIODevice::ReadOnly)) return out;
    for (const QString& line : QString::fromUtf8(f.readAll()).split('\n')) {
        QString l = line.trimmed();
        if (!l.isEmpty() && !l.startsWith('#')) out << l;
    }
    return out;
}
inline bool writePlaylist(const QString& name, const QStringList& paths) {
    if (safeName(name).isEmpty()) return false;
    QByteArray text = "#EXTM3U\n";
    for (const QString& p : paths) text += p.toUtf8() + "\n";
    return writeWhole(playlistFile(name), text);
}
inline bool removePlaylist(const QString& name) {             // to the side, never deleted: NAME.m3u8.removed
    QString f = playlistFile(name);
    if (!QFile::exists(f)) return false;
    QFile::remove(f + ".removed");
    return QFile::rename(f, f + ".removed");
}

// An automatic playlist is a rule, kept as { name, field, op, value, sort, limit }:
//   field  rating | plays | added (days ago) | last (days ago) | genre | artist | album | year | title
//   op     >= | <= | = | contains | never (for last: not played yet)
//   sort   rating | plays | added | last | random-free "title"; a leading "-" turns it round
struct Auto { QString name, field, op, value, sort; int limit = 0; };
inline QJsonObject autoJson(const Auto& a) { return {{"name", a.name}, {"field", a.field}, {"op", a.op}, {"value", a.value}, {"sort", a.sort}, {"limit", a.limit}}; }
inline Auto autoFrom(const QJsonObject& o) {
    return {o.value("name").toString(), o.value("field").toString(), o.value("op").toString(), o.value("value").toVariant().toString(), o.value("sort").toString(), o.value("limit").toInt()};
}
inline std::vector<Auto> builtinAutos() {
    return {{"Top rated", "rating", ">=", "4", "-rating", 0}, {"Recently added", "added", "<=", "30", "-added", 100},
            {"Recently played", "last", "<=", "14", "-last", 100}, {"Most played", "plays", ">=", "1", "-plays", 50}, {"Never played", "last", "never", "", "artist", 0}};
}
inline std::vector<Auto> autos() {                            // the user's, else the built-in five
    QFile f(configDir() + "/auto.json");
    if (!f.open(QIODevice::ReadOnly)) return builtinAutos();
    std::vector<Auto> out;
    for (const QJsonValue& v : QJsonDocument::fromJson(f.readAll()).array()) out.push_back(autoFrom(v.toObject()));
    return out;
}
inline bool saveAutos(const std::vector<Auto>& list) {
    QJsonArray a;
    for (auto& x : list) a.append(autoJson(x));
    return writeWhole(configDir() + "/auto.json", QJsonDocument(a).toJson(QJsonDocument::Indented));
}
inline double fieldNumber(const Track& t, const Stats& s, const QString& field, qint64 now) {
    if (field == "rating") return s.rating(t.path);
    if (field == "plays") return s.plays(t.path);
    if (field == "added") return s.added(t.path) > 0 ? double(now - s.added(t.path)) / 86400.0 : 1e9;
    if (field == "last") return s.last(t.path) > 0 ? double(now - s.last(t.path)) / 86400.0 : 1e9;
    if (field == "year") return t.year.toDouble();
    return 0;
}
inline QString fieldText(const Track& t, const QString& field) {
    return field == "genre" ? t.genre : field == "artist" ? t.artist : field == "album" ? t.album : field == "title" ? t.title : field == "year" ? t.year : QString();
}
inline bool matches(const Track& t, const Stats& s, const Auto& a, qint64 now) {
    if (a.op == "never") return a.field == "last" ? s.last(t.path) == 0 : s.plays(t.path) == 0;
    if (a.op == "contains") return fieldText(t, a.field).contains(a.value, Qt::CaseInsensitive);
    static const QStringList numeric = {"rating", "plays", "added", "last", "year"};
    if (!numeric.contains(a.field)) return a.op == "=" && fieldText(t, a.field).compare(a.value, Qt::CaseInsensitive) == 0;
    double have = fieldNumber(t, s, a.field, now), want = a.value.toDouble();
    return a.op == ">=" ? have >= want : a.op == "<=" ? have <= want : a.op == "=" ? have == want : false;
}
inline std::vector<Track> autoTracks(const std::vector<Track>& library, const Stats& s, const Auto& a, qint64 now) {
    std::vector<Track> out;
    for (auto& t : library) if (matches(t, s, a, now)) out.push_back(t);
    bool down = a.sort.startsWith('-');
    QString key = down ? a.sort.mid(1) : a.sort;
    static const QStringList numeric = {"rating", "plays", "added", "last", "year"};
    if (numeric.contains(key)) {
        // "added" and "last" are ages: the newest is the smallest number, so "-added" (newest first) sorts them upward
        bool age = key == "added" || key == "last";
        std::stable_sort(out.begin(), out.end(), [&](const Track& x, const Track& y) {
            double a1 = fieldNumber(x, s, key, now), b1 = fieldNumber(y, s, key, now);
            return (down != age) ? a1 > b1 : a1 < b1;
        });
    }
    if (a.limit > 0 && int(out.size()) > a.limit) out.resize(size_t(a.limit));
    return out;
}

// ================================================================== the equaliser
// Ten bands an octave apart, each a gain in dB (-12..12). A profile is ten gains under a name; the built-in ones cannot
// be overwritten (a changed one is saved under a name of its own).
inline const int BANDS = 10;
inline const int FREQ[BANDS] = {31, 62, 125, 250, 500, 1000, 2000, 4000, 8000, 16000};
struct Profile { QString name; double gain[BANDS]; };
inline std::vector<Profile> builtinProfiles() {
    return {
        {"Flat", {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
        {"Headphones", {4, 5, 3, 0, -2, -1.5, 0, 3, 5, 4}},
        {"Bass", {7, 6, 4, 2, 0, 0, 0, 0, 0, 0}},
        {"Treble", {0, 0, 0, 0, 0, 0, 2, 4, 6, 7}},
        {"Vocal", {-3, -2, 0, 2, 4, 4, 3, 1, 0, -1}},
        {"Rock", {5, 4, 2, -1, -2, -1, 1, 3, 4, 5}},
        {"Classical", {3, 2, 1, 0, 0, 0, 0, 1, 2, 3}},
        {"Night", {-6, -4, -2, 0, 1, 2, 2, 1, 0, -2}},
        {"Small speakers", {-8, -2, 3, 4, 2, 0, 1, 2, 3, 2}},
    };
}
struct Equaliser {
    std::vector<Profile> custom;
    QString current = "Flat";
    bool on = true;
    QString file = configDir() + "/eq.json";

    void load() {
        QJsonObject o = readObject(file);
        custom.clear();
        QJsonObject ps = o.value("profiles").toObject();
        for (auto it = ps.begin(); it != ps.end(); ++it) {
            QJsonArray g = it.value().toArray();
            if (g.size() != BANDS || isBuiltin(it.key())) continue;
            Profile p{it.key(), {}};
            for (int i = 0; i < BANDS; i++) p.gain[i] = std::clamp(g[i].toDouble(), -12.0, 12.0);
            custom.push_back(p);
        }
        if (o.contains("on")) on = o.value("on").toBool();
        QString c = o.value("current").toString();
        if (find(c)) current = c;
    }
    bool save() const {
        QJsonObject ps;
        for (auto& p : custom) { QJsonArray g; for (double v : p.gain) g.append(v); ps[p.name] = g; }
        return writeObject(file, {{"current", current}, {"on", on}, {"profiles", ps}});
    }
    static bool isBuiltin(const QString& name) {
        for (auto& p : builtinProfiles()) if (p.name.compare(name, Qt::CaseInsensitive) == 0) return true;
        return false;
    }
    std::vector<Profile> all() const { auto out = builtinProfiles(); out.insert(out.end(), custom.begin(), custom.end()); return out; }
    bool find(const QString& name, Profile* into = nullptr) const {
        for (auto& p : all()) if (p.name.compare(name, Qt::CaseInsensitive) == 0) { if (into) *into = p; return true; }
        return false;
    }
    bool store(const QString& name, const double gain[BANDS]) {       // a profile of the user's own; false for a built-in name
        QString n = safeName(name);
        if (n.isEmpty() || isBuiltin(n)) return false;
        Profile p{n, {}};
        for (int i = 0; i < BANDS; i++) p.gain[i] = std::clamp(gain[i], -12.0, 12.0);
        for (auto& c : custom) if (c.name.compare(n, Qt::CaseInsensitive) == 0) { c = p; return true; }
        custom.push_back(p);
        return true;
    }
    bool forget(const QString& name) {
        for (size_t i = 0; i < custom.size(); i++)
            if (custom[i].name.compare(name, Qt::CaseInsensitive) == 0) {
                custom.erase(custom.begin() + long(i));
                if (current.compare(name, Qt::CaseInsensitive) == 0) current = "Flat";
                return true;
            }
        return false;
    }
};
// what mpv is given (its --af): nothing for a flat or switched-off equaliser; else the level taken down by the largest
// boost first, so that no band can clip, then one peaking filter a band (an octave wide)
inline QString filterChain(const Profile& p, bool on = true) {
    double top = 0;
    bool flat = true;
    for (double g : p.gain) { top = std::max(top, g); flat = flat && std::fabs(g) < 0.05; }
    if (!on || flat) return QString();
    QStringList parts;
    if (top > 0) parts << QString("volume=%1dB").arg(-top, 0, 'f', 1);
    for (int i = 0; i < BANDS; i++)
        if (std::fabs(p.gain[i]) >= 0.05) parts << QString("equalizer=f=%1:t=o:w=1:g=%2").arg(FREQ[i]).arg(p.gain[i], 0, 'f', 1);
    return "lavfi=[" + parts.join(',') + "]";
}

}  // namespace music
