// core.hpp — what LACQUER knows and keeps, without a window (ui.hpp draws it): the library read
// from the tags (ffmpeg's libavformat), ratings and play counts, playlists (plain M3U files any
// player reads, and automatic ones made by a rule), and the equaliser with its profiles. Everything is a file of the
// user's own: nothing is sent anywhere.
//
//   library cache   $XDG_CACHE_HOME/lacquer/library.json      path -> tags, read again only when the file changed
//   ratings, plays  $XDG_STATE_HOME/lacquer/stats.json         path -> { rating 0..5, plays, last (unix seconds), added }
//   playlists       $XDG_DATA_HOME/lacquer/playlists/NAME.m3u8
//   automatic ones  $XDG_CONFIG_HOME/lacquer/auto.json         [{ name, field, op, value, sort, limit }]
//   equaliser       $XDG_CONFIG_HOME/lacquer/eq.json           { current, profiles: { NAME: [10 gains in dB] } }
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
inline QString cacheDir() { return envDir("XDG_CACHE_HOME", QDir::homePath() + "/.cache") + "/lacquer"; }
inline QString dataDir() { return envDir("XDG_DATA_HOME", QDir::homePath() + "/.local/share") + "/lacquer"; }
// Settings are the user's, not a look's. A ZORIA session points XDG_CONFIG_HOME at a private folder it keeps the look's
// files in and names the real one in ZORIA_BASE_CONFIG_HOME (REVISH_ or ZAIAC_BASE_CONFIG_HOME under the shell's
// earlier names): that one is LACQUER's, so its stations, podcasts and equaliser are the same under every look and
// outside the shell.
inline QString configHome() {
    QString base = qEnvironmentVariable("ZORIA_BASE_CONFIG_HOME");
    if (base.isEmpty()) base = qEnvironmentVariable("REVISH_BASE_CONFIG_HOME");
    if (base.isEmpty()) base = qEnvironmentVariable("ZAIAC_BASE_CONFIG_HOME");
    return base.isEmpty() ? envDir("XDG_CONFIG_HOME", QDir::homePath() + "/.config") : base;
}
inline QString configDir() { return configHome() + "/lacquer"; }
// so are the ratings, the plays and the queue: one set, whether the program was started inside the session or outside it
inline QString stateHome() {
    for (const char* var : {"ZORIA_BASE_STATE_HOME", "REVISH_BASE_STATE_HOME", "ZAIAC_BASE_STATE_HOME"})
        if (const QString base = qEnvironmentVariable(var); !base.isEmpty()) return base;
    return envDir("XDG_STATE_HOME", QDir::homePath() + "/.local/state");
}
inline QString stateDir() { return stateHome() + "/lacquer"; }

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

// Whether a folder is already read as part of the library: the same folder (links resolved) or one inside a folder of it.
inline bool coveredBy(const QString& folder, const QStringList& roots) {
    const QString f = QFileInfo(folder).canonicalFilePath();
    if (f.isEmpty()) return false;
    for (const QString& r : roots) {
        const QString c = QFileInfo(r).canonicalFilePath();
        if (!c.isEmpty() && (f == c || f.startsWith(c.endsWith('/') ? c : c + '/'))) return true;
    }
    return false;
}

// every audio file under the roots; tags come from the cache while the file has not changed. `progress` is told now and then.
template <class Progress>
inline std::vector<Track> scan(const QStringList& roots, Progress progress) {
    const QString cache = cacheDir() + "/library.json";
    QJsonObject db = readObject(cache);
    if (db.value("_v").toInt() != 1) db = {};
    QJsonObject fresh{{"_v", 1}};
    std::vector<Track> out;
    // a file is known by where it really is (links resolved): the same folder reached twice, through a link to it or as
    // a folder inside another one already read, adds nothing a second time
    QSet<QString> seen;
    for (const QString& root : roots) {
        QDirIterator it(root, QDir::Files | QDir::Readable, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
        while (it.hasNext()) {
            QString p = it.next();
            QFileInfo fi(p);
            if (!AUDIO_EXT.contains(fi.suffix().toLower()) || fi.fileName().startsWith('.')) continue;
            p = fi.absoluteFilePath();
            const QString real = fi.canonicalFilePath();
            if (seen.contains(real.isEmpty() ? p : real)) continue;
            seen.insert(real.isEmpty() ? p : real);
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

// ================================================================== two sets of what is remembered, made one
// What `from` holds goes into `into`: plays added up (a row that is the same in both is one row, not two), the rating of
// the later play where both have one, the queue that was left last. False when anything could not be written: then
// nothing is to be done with `from`.
inline bool mergeState(const QString& from, const QString& into) {
    bool ok = QDir().mkpath(into);
    QJsonObject a = readObject(into + "/stats.json"), b = readObject(from + "/stats.json");
    for (auto it = b.begin(); it != b.end(); ++it) {
        const QJsonObject y = it.value().toObject();
        QJsonObject x = a.value(it.key()).toObject();
        if (x == y) continue;
        const qint64 lx = x.value("last").toInteger(), ly = y.value("last").toInteger();
        const int px = x.value("plays").toInt(), py = y.value("plays").toInt(), rx = x.value("rating").toInt(), ry = y.value("rating").toInt();
        if (const int n = lx == ly && px == py ? px : px + py) x["plays"] = n;
        if (std::max(lx, ly) > 0) x["last"] = std::max(lx, ly);
        if (const int r = !rx ? ry : !ry ? rx : ly > lx ? ry : rx) x["rating"] = r;
        if (y.contains("added")) x["added"] = x.contains("added") ? std::min(x.value("added").toInteger(), y.value("added").toInteger()) : y.value("added").toInteger();
        a[it.key()] = x;
    }
    if (!b.isEmpty()) ok = writeObject(into + "/stats.json", a) && ok;
    a = readObject(into + "/after.json"), b = readObject(from + "/after.json");
    if (a != b && !b.isEmpty()) {
        for (auto it = b.begin(); it != b.end(); ++it) {
            QJsonObject x = a.value(it.key()).toObject();
            const QJsonObject y = it.value().toObject();
            for (auto k = y.begin(); k != y.end(); ++k) x[k.key()] = x.value(k.key()).toInt() + k.value().toInt();
            a[it.key()] = x;
        }
        ok = writeObject(into + "/after.json", a) && ok;
    }
    a = readObject(into + "/web.json"), b = readObject(from + "/web.json");
    if (!b.isEmpty()) {
        for (auto it = b.begin(); it != b.end(); ++it) if (!a.contains(it.key())) a[it.key()] = it.value();
        ok = writeObject(into + "/web.json", a) && ok;
    }
    const QFileInfo mine(into + "/session.json"), other(from + "/session.json");
    if (other.exists() && (!mine.exists() || other.lastModified() > mine.lastModified())) ok = writeObject(into + "/session.json", readObject(other.filePath())) && ok;
    return ok;
}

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

// ================================================================== radio stations
// Streams by their address: $XDG_CONFIG_HOME/lacquer/stations.json, [{ name, url }]: the user's own, and a few that
// come with the program (the user, 2026-12-10: "a few radio stations that send FLAC, good jazz among them").
struct Station { QString name, url; };
// The ones that come along: lossless streams, each heard to play through this program (--stream-check) on 2026-12-10
// before it was put here. They are offered once: written into the user's list the first time, and noted in
// stations-offered.json, so one the user removes stays away and a later version can bring a new one. Nothing is
// fetched from any of them until it is played.
inline const std::vector<Station>& shippedStations() {
    static const std::vector<Station> list = {
        {"Naim Jazz  ·  FLAC", "http://mscp3.live-streams.nl:8340/jazz-flac.flac"},
        {"ČRo Jazz  ·  FLAC", "http://amp.cesnet.cz:8000/cro-jazz.flac"},
        {"Radio Paradise: Mellow Mix  ·  FLAC", "https://stream.radioparadise.com/mellow-flac"},
        {"Radio Paradise: Main Mix  ·  FLAC", "https://stream.radioparadise.com/flac"},
        {"Radio Paradise: Global Mix  ·  FLAC", "https://stream.radioparadise.com/global-flac"},
        {"Radio Paradise: Rock Mix  ·  FLAC", "https://stream.radioparadise.com/rock-flac"},
        {"Naim Radio  ·  FLAC", "http://mscp3.live-streams.nl:8360/flac.flac"},
        {"Naim Classical  ·  FLAC", "http://mscp3.live-streams.nl:8250/class-flac.flac"},
        {"ČRo D-dur (classical)  ·  FLAC", "http://amp.cesnet.cz:8000/cro-d-dur.flac"},
        {"ČRo Vltava  ·  FLAC", "http://amp.cesnet.cz:8000/cro3.flac"},
    };
    return list;
}
inline std::vector<Station> readStations() {
    std::vector<Station> out;
    QFile f(configDir() + "/stations.json");
    if (!f.open(QIODevice::ReadOnly)) return out;
    for (const QJsonValue& v : QJsonDocument::fromJson(f.readAll()).array()) {
        QJsonObject o = v.toObject();
        if (!o.value("url").toString().isEmpty()) out.push_back({o.value("name").toString(), o.value("url").toString()});
    }
    return out;
}
inline bool saveStations(const std::vector<Station>& list) {
    QJsonArray a;
    for (auto& s : list) a.append(QJsonObject{{"name", s.name}, {"url", s.url}});
    return writeWhole(configDir() + "/stations.json", QJsonDocument(a).toJson(QJsonDocument::Indented));
}
inline std::vector<Station> stations() {
    std::vector<Station> list = readStations();
    static bool looked = false;                                 // once a run is enough
    if (looked) return list;
    looked = true;
    QStringList offered;
    QFile f(configDir() + "/stations-offered.json");
    if (f.open(QIODevice::ReadOnly)) for (const QJsonValue& v : QJsonDocument::fromJson(f.readAll()).array()) offered << v.toString();
    bool fresh = false;
    for (auto& s : shippedStations()) {
        if (offered.contains(s.url)) continue;
        offered << s.url;
        fresh = true;
        if (std::none_of(list.begin(), list.end(), [&](const Station& have) { return have.url == s.url; })) list.push_back(s);
    }
    if (fresh && saveStations(list)) writeWhole(configDir() + "/stations-offered.json", QJsonDocument(QJsonArray::fromStringList(offered)).toJson(QJsonDocument::Indented));
    return list;
}
inline bool streamAddress(const QString& url) {                // only what a stream can be: http or https, nothing local
    static const QRegularExpression re("^https?://[^\\s/]+\\S*$");
    return re.match(url.trimmed()).hasMatch();
}
inline bool addStation(const QString& name, const QString& url) {
    if (!streamAddress(url)) return false;
    auto list = stations();
    for (auto& s : list) if (s.url == url.trimmed()) { s.name = name.trimmed().isEmpty() ? s.name : name.trimmed(); return saveStations(list); }
    list.push_back({name.trimmed().isEmpty() ? url.trimmed() : name.trimmed(), url.trimmed()});
    return saveStations(list);
}
inline bool removeStation(const QString& url) {
    auto list = stations();
    size_t before = list.size();
    list.erase(std::remove_if(list.begin(), list.end(), [&](const Station& s) { return s.url == url; }), list.end());
    return list.size() != before && saveStations(list);
}

}  // namespace music

#include <QCryptographicHash>
#include <QProcess>
#include <QXmlStreamReader>

namespace music {

// ================================================================== podcasts
// A feed is an RSS file somewhere: its address is kept ($XDG_CONFIG_HOME/lacquer/podcasts.json, [{ title, url }])
// and what it listed when last asked ($XDG_CACHE_HOME/lacquer/podcasts/<hash>.json). An episode is played from
// where the feed says it is; nothing is fetched until the user adds a feed or asks for it again.
struct Episode { QString title, url, date; double length = 0; };
struct Feed { QString title, url; std::vector<Episode> episodes; };
inline double clockSeconds(const QString& s) {                 // "1:02:03", "62:03" or plain seconds
    double total = 0;
    for (const QString& part : s.trimmed().split(':')) total = total * 60 + part.toDouble();
    return total;
}
inline Feed parseFeed(const QByteArray& xml, const QString& url) {
    Feed feed;
    feed.url = url;
    QXmlStreamReader r(xml);
    bool inItem = false;
    Episode e;
    while (!r.atEnd()) {
        r.readNext();
        if (r.isStartElement()) {
            const QString name = r.qualifiedName().toString();
            if (name == "item") { inItem = true; e = Episode(); }
            else if (name == "title") { QString t = r.readElementText(QXmlStreamReader::IncludeChildElements).trimmed(); if (inItem) e.title = t; else if (feed.title.isEmpty()) feed.title = t; }
            else if (inItem && name == "enclosure") e.url = r.attributes().value("url").toString();
            else if (inItem && name == "pubDate") e.date = r.readElementText().trimmed();
            else if (inItem && name == "itunes:duration") e.length = clockSeconds(r.readElementText());
        } else if (r.isEndElement() && r.qualifiedName() == QLatin1String("item")) {
            inItem = false;
            if (streamAddress(e.url)) feed.episodes.push_back(e);          // an episode with nothing to play is no episode
        }
    }
    if (feed.title.isEmpty()) feed.title = url;
    return feed;
}
inline QString feedCache(const QString& url) {
    return cacheDir() + "/podcasts/" + QString::fromLatin1(QCryptographicHash::hash(url.toUtf8(), QCryptographicHash::Sha1).toHex().left(16)) + ".json";
}
inline bool saveFeed(const Feed& f) {
    QJsonArray eps;
    for (auto& e : f.episodes) eps.append(QJsonObject{{"title", e.title}, {"url", e.url}, {"date", e.date}, {"length", e.length}});
    return writeObject(feedCache(f.url), {{"title", f.title}, {"url", f.url}, {"episodes", eps}});
}
inline Feed loadFeed(const QString& url) {
    QJsonObject o = readObject(feedCache(url));
    Feed f{o.value("title").toString(), url, {}};
    for (const QJsonValue& v : o.value("episodes").toArray()) {
        QJsonObject e = v.toObject();
        f.episodes.push_back({e.value("title").toString(), e.value("url").toString(), e.value("date").toString(), e.value("length").toDouble()});
    }
    return f;
}
inline std::vector<Station> feeds() {                          // { name: the feed's title, url }
    std::vector<Station> out;
    QFile f(configDir() + "/podcasts.json");
    if (!f.open(QIODevice::ReadOnly)) return out;
    for (const QJsonValue& v : QJsonDocument::fromJson(f.readAll()).array())
        out.push_back({v.toObject().value("title").toString(), v.toObject().value("url").toString()});
    return out;
}
inline bool saveFeeds(const std::vector<Station>& list) {
    QJsonArray a;
    for (auto& s : list) a.append(QJsonObject{{"title", s.name}, {"url", s.url}});
    return writeWhole(configDir() + "/podcasts.json", QJsonDocument(a).toJson(QJsonDocument::Indented));
}
inline bool keepFeed(const Feed& f) {                          // a feed just read: listed (once) and its episodes cached
    if (!streamAddress(f.url)) return false;
    auto list = feeds();
    bool known = false;
    for (auto& s : list) if (s.url == f.url) { s.name = f.title; known = true; }
    if (!known) list.push_back({f.title, f.url});
    return saveFeeds(list) && saveFeed(f);
}
inline bool removeFeed(const QString& url) {
    auto list = feeds();
    size_t before = list.size();
    list.erase(std::remove_if(list.begin(), list.end(), [&](const Station& s) { return s.url == url; }), list.end());
    QFile::remove(feedCache(url));
    return list.size() != before && saveFeeds(list);
}

// ================================================================== writing tags
// ffmpeg writes them (it reads every format the library holds): the sound is copied as it is into a new file beside
// the old one, the new file is checked to be a song of the same length, and only then takes the old one's place; the
// old one goes to the Trash (gio), so a tag written wrong can always be taken back.
inline const QStringList TAGS = {"title", "artist", "album_artist", "album", "genre", "track", "disc", "date"};
inline QString retag(const QString& path, const QMap<QString, QString>& tags) {      // "" when done, else what went wrong
    QFileInfo fi(path);
    if (!fi.isFile() || !fi.isWritable()) return "that file cannot be written";
    for (auto it = tags.begin(); it != tags.end(); ++it) if (!TAGS.contains(it.key())) return it.key() + " is not a tag this writes";
    const Track before = readTags(path);
    const QString tmp = fi.path() + "/." + fi.completeBaseName() + ".lacquer-tags." + fi.suffix();
    QStringList args = {"-v", "error", "-y", "-i", path, "-map", "0", "-c", "copy", "-map_metadata", "0"};
    for (auto it = tags.begin(); it != tags.end(); ++it) args << "-metadata" << it.key() + "=" + it.value();
    args << tmp;
    QProcess ff;
    ff.start("ffmpeg", args);
    if (!ff.waitForStarted(5000)) return "ffmpeg is not installed";
    ff.waitForFinished(120000);
    if (ff.exitStatus() != QProcess::NormalExit || ff.exitCode() != 0) { QFile::remove(tmp); return "ffmpeg could not write the tags: " + QString::fromUtf8(ff.readAllStandardError()).trimmed().left(200); }
    const Track after = readTags(tmp);
    if (before.length > 0 && std::fabs(after.length - before.length) > std::max(1.0, before.length * 0.02)) { QFile::remove(tmp); return "the rewritten file is not the same song: left as it was"; }
    QProcess trash;
    trash.start("gio", {"trash", "--", path});
    bool trashed = trash.waitForStarted(3000) && trash.waitForFinished(15000) && trash.exitCode() == 0;
    if (!trashed) {                                            // no Trash here: the old file is kept beside the new one
        QString keep = fi.path() + "/" + fi.completeBaseName() + ".before-tags." + fi.suffix();
        QFile::remove(keep);
        if (!QFile::rename(path, keep)) { QFile::remove(tmp); return "the old file could not be put aside: left as it was"; }
    }
    if (!QFile::rename(tmp, path)) return "the new file could not take the old one's place: it is " + tmp;
    return QString();
}

}  // namespace music
