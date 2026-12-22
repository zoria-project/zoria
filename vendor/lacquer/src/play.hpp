// play.hpp — LACQUER's sound: libmpv plays (sound only, no window of its own), the equaliser is mpv's
// filter chain set while it plays, the levels shown are the real ones (ffmpeg's astats, read back from mpv), and the
// desktop's media keys and panels reach it over MPRIS (org.mpris.MediaPlayer2.lacquer) like any other player.
#pragma once

#include "core.hpp"
#include "web.hpp"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusVirtualObject>
#include <QImage>
#include <QRandomGenerator>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

#include <clocale>
#include <functional>
#include <mpv/client.h>

extern "C" {
#include <libavcodec/packet.h>
}

namespace music {

// the picture of an album: the one inside the file, else cover/folder/front in its folder
inline QImage coverOf(const QString& path) {
    QImage img;
    AVFormatContext* ctx = nullptr;
    if (avformat_open_input(&ctx, QFile::encodeName(path).constData(), nullptr, nullptr) == 0) {
        for (unsigned i = 0; i < ctx->nb_streams && img.isNull(); i++)
            if (ctx->streams[i]->disposition & AV_DISPOSITION_ATTACHED_PIC) {
                const AVPacket& p = ctx->streams[i]->attached_pic;
                if (p.data && p.size > 0) img.loadFromData(p.data, p.size);
            }
        avformat_close_input(&ctx);
    }
    if (!img.isNull()) return img;
    QDir dir = QFileInfo(path).dir();
    for (const QString& f : dir.entryList({"cover.*", "folder.*", "front.*", "album.*", "albumart.*"}, QDir::Files, QDir::Name | QDir::IgnoreCase))
        if (img.load(dir.filePath(f))) return img;
    return img;
}

// the same picture as a file other programs can show (a desktop's media panel is given its address over MPRIS): kept in
// the cache under a name made of the song's path and time, so it is made once; "" when the song has no picture
inline QString coverFile(const QString& path) {
    QFileInfo fi(path);
    if (!fi.isFile()) return QString();
    const QString key = QString::fromLatin1(QCryptographicHash::hash((fi.absoluteFilePath() + ":" + QString::number(fi.lastModified().toSecsSinceEpoch())).toUtf8(),
                                                                     QCryptographicHash::Sha1).toHex().left(20));
    const QString dir = cacheDir() + "/covers", file = dir + "/" + key + ".jpg", none = dir + "/" + key + ".none";
    if (QFileInfo::exists(file)) return file;
    if (QFileInfo::exists(none)) return QString();
    QDir().mkpath(dir);
    QImage img = coverOf(path);
    if (img.isNull()) { QFile f(none); (void)f.open(QIODevice::WriteOnly); return QString(); }       // remembered: not looked for again
    if (img.width() > 640 || img.height() > 640) img = img.scaled(640, 640, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return img.convertToFormat(QImage::Format_RGB888).save(file, "JPEG", 90) ? file : QString();
}

class Engine {
public:
    mpv_handle* mpv = nullptr;
    QString error;
    Equaliser eq;
    Stats stats;
    std::vector<Track> library;                 // what the queue's paths are looked up in
    QStringList queue;
    int at = -1;
    int turn = 0;                                // goes up whenever the queue is another one than it was
    bool shuffle = false;
    int repeat = 0;                              // 0 off, 1 the whole queue, 2 this one
    double position = 0, length = 0, volume = 100;
    bool paused = true, idle = true;
    double level[2] = {0, 0};                    // left and right, 0..1 (from RMS in dB)
    bool counted = false;                        // this play already counted
    int pendingNext = -1;                        // the queue's index mpv already holds after the playing one (played without a gap)
    double resumeAt = 0;                         // where the song left off last time (sought once it is loaded)
    QString streamTitle;                         // what a stream says is on (a radio's "now playing")
    QString opened;                              // what mpv really opened for the playing one (a web page: its sound's own address)
    QString gain = "no";                         // volume levelling from the files' ReplayGain tags: no | track | album
    QString sessionFile = stateDir() + "/session.json";
    std::vector<std::function<void()>> changed;  // anything the window shows changed
    std::vector<std::function<void()>> trackChanged;
    std::vector<std::function<void(const QString&)>> heard;       // a song has been half heard
    QTimer poll;

    const Track* current() const {
        if (at < 0 || at >= queue.size()) return nullptr;
        for (auto& t : library) if (t.path == queue[at]) return &t;
        return nullptr;
    }
    QString currentPath() const { return at >= 0 && at < queue.size() ? queue[at] : QString(); }

    bool start() {
        setlocale(LC_NUMERIC, "C");              // libmpv insists
        mpv = mpv_create();
        if (!mpv) { error = "libmpv did not start"; return false; }
        auto opt = [this](const char* k, const QByteArray& v) { mpv_set_option_string(mpv, k, v.constData()); };
        opt("config", "no"), opt("load-scripts", "no"), opt("vo", "null"), opt("vid", "no"), opt("audio-display", "no");
        opt("idle", "yes"), opt("keep-open", "no"), opt("terminal", "no"), opt("input-default-bindings", "no");
        // a "ytdl://" address is opened through yt-dlp (web.hpp); any other is opened as it is, yt-dlp asked only when
        // that fails (mpv's ytdl hook, its own default)
        opt("ytdl", "yes"), opt("ytdl-format", "bestaudio/best");
        if (!ytdlp().isEmpty()) opt("script-opts", "ytdl_hook-ytdl_path=" + ytdlp().toUtf8());
        opt("audio-client-name", "LACQUER");
        opt("gapless-audio", "yes"), opt("prefetch-playlist", "yes");          // the next song is opened before this one ends
        QByteArray ao = qgetenv("LACQUER_AO");               // the tests play into nothing
        if (ao.isEmpty()) ao = qgetenv("SHELLAC_AO");        // its name until 2026-12-19
        if (ao.isEmpty()) ao = qgetenv("ZORIA_MUSIC_AO");
        if (ao.isEmpty()) ao = qgetenv("ZAIAC_MUSIC_AO");
        if (ao.isEmpty()) ao = qgetenv("REVISH_MUSIC_AO");
        if (!ao.isEmpty()) opt("ao", ao);
        if (mpv_initialize(mpv) < 0) { error = "libmpv did not start"; mpv_terminate_destroy(mpv); mpv = nullptr; return false; }
        for (const char* name : {"time-pos", "duration", "pause", "idle-active", "volume"}) mpv_observe_property(mpv, 0, name, MPV_FORMAT_DOUBLE);
        mpv_observe_property(mpv, 0, "pause", MPV_FORMAT_FLAG);
        mpv_observe_property(mpv, 0, "idle-active", MPV_FORMAT_FLAG);
        mpv_observe_property(mpv, 0, "playlist-pos", MPV_FORMAT_INT64);
        mpv_observe_property(mpv, 0, "media-title", MPV_FORMAT_STRING);
        eq.load();
        stats.load();
        applyEq();
        poll.setInterval(33);
        QObject::connect(&poll, &QTimer::timeout, &poll, [this] { drain(); readLevels(); });
        poll.start();
        return true;
    }
    ~Engine() { if (mpv) mpv_terminate_destroy(mpv); }

    void cmd(const QStringList& a) {
        if (!mpv) return;
        std::vector<QByteArray> bytes;
        for (const QString& s : a) bytes.push_back(s.toUtf8());
        std::vector<const char*> argv;
        for (auto& b : bytes) argv.push_back(b.constData());
        argv.push_back(nullptr);
        mpv_command(mpv, argv.data());
    }
    void tell() { for (auto& f : changed) f(); }

    // the filter chain: the equaliser's profile (nothing when it is flat or off), then the meter
    QString chain() const {
        Profile p;
        QString e = eq.find(eq.current, &p) ? filterChain(p, eq.on) : QString();
        QString meter = "@levels:lavfi=[astats=metadata=1:reset=1:measure_perchannel=RMS_level:measure_overall=none]";
        return e.isEmpty() ? meter : "@eq:" + e + "," + meter;
    }
    void applyEq() { if (mpv) mpv_set_property_string(mpv, "af", chain().toUtf8().constData()); }
    void useProfile(const QString& name) { if (eq.find(name)) { eq.current = name; eq.save(); applyEq(); tell(); } }
    // gains being dragged: heard at once, under the name "(yours)" until saved
    void preview(const double gain[BANDS]) {
        Profile p{"preview", {}};
        for (int i = 0; i < BANDS; i++) p.gain[i] = gain[i];
        QString e = filterChain(p, eq.on);
        QString meter = "@levels:lavfi=[astats=metadata=1:reset=1:measure_perchannel=RMS_level:measure_overall=none]";
        if (mpv) mpv_set_property_string(mpv, "af", (e.isEmpty() ? meter : "@eq:" + e + "," + meter).toUtf8().constData());
    }

    void drain() {
        bool any = false, ended = false, advanced = false;
        while (mpv) {
            mpv_event* ev = mpv_wait_event(mpv, 0);
            if (ev->event_id == MPV_EVENT_NONE) break;
            if (ev->event_id == MPV_EVENT_PROPERTY_CHANGE) {
                auto* prop = static_cast<mpv_event_property*>(ev->data);
                QByteArray name(prop->name);
                if (prop->format == MPV_FORMAT_DOUBLE) {
                    double v = *static_cast<double*>(prop->data);
                    if (name == "time-pos") position = v;
                    else if (name == "duration") length = v;
                    else if (name == "volume") volume = v;
                } else if (prop->format == MPV_FORMAT_FLAG) {
                    bool v = *static_cast<int*>(prop->data);
                    if (name == "pause") paused = v;
                    else if (name == "idle-active") idle = v;
                } else if (prop->format == MPV_FORMAT_INT64 && name == "playlist-pos") {
                    if (*static_cast<int64_t*>(prop->data) == 1 && pendingNext >= 0) advanced = true;    // mpv went on to the song it held ready
                } else if (prop->format == MPV_FORMAT_STRING && name == "media-title") {
                    streamTitle = QString::fromUtf8(*static_cast<char**>(prop->data));
                } else if (name == "time-pos") position = 0;
                any = true;
            } else if (ev->event_id == MPV_EVENT_END_FILE) {
                auto* end = static_cast<mpv_event_end_file*>(ev->data);
                if (end->reason == MPV_END_FILE_REASON_ERROR) { error = "that could not be played"; ended = true; }
            } else if (ev->event_id == MPV_EVENT_FILE_LOADED) {
                if (char* s = mpv_get_property_string(mpv, "stream-open-filename")) { opened = QString::fromUtf8(s); mpv_free(s); any = true; }
                if (resumeAt > 0) { cmd({"seek", QString::number(resumeAt, 'f', 2), "absolute"}); resumeAt = 0; }
            }
        }
        // a play counts once the song is half heard (or four minutes of it), as most players count it
        if (!counted && !currentPath().isEmpty() && length > 0 && position > std::min(length / 2, 240.0)) {
            counted = true;
            stats.played(currentPath(), QDateTime::currentSecsSinceEpoch());
            stats.save();
            for (auto& fn : heard) fn(currentPath());
            any = true;
        }
        if (advanced) {                                        // the next song began by itself, without a gap
            at = pendingNext;
            pendingNext = -1;
            opened.clear();
            counted = false;
            position = 0;
            cmd({"playlist-remove", "0"});                     // what played is done with: the playing one is first again
            holdNext();
            for (auto& fn : trackChanged) fn();
        }
        if (ended) next(true);
        if (any || advanced) tell();
    }
    void readLevels() {
        if (!mpv || paused || idle) { level[0] *= 0.8; level[1] *= 0.8; return; }
        mpv_node node;
        if (mpv_get_property(mpv, "af-metadata/levels", MPV_FORMAT_NODE, &node) < 0) return;
        if (node.format == MPV_FORMAT_NODE_MAP)
            for (int i = 0; i < node.u.list->num; i++) {
                QByteArray k(node.u.list->keys[i]);
                const mpv_node& v = node.u.list->values[i];
                if (v.format != MPV_FORMAT_STRING) continue;
                int ch = k == "lavfi.astats.1.RMS_level" ? 0 : k == "lavfi.astats.2.RMS_level" ? 1 : -1;
                if (ch < 0) continue;
                double db = QByteArray(v.u.string).toDouble();          // -inf for silence parses as 0 with ok=false: treat as silence
                double lin = QByteArray(v.u.string).startsWith("-inf") ? 0 : std::clamp((db + 54.0) / 54.0, 0.0, 1.0);
                level[ch] = std::max(lin, level[ch] * 0.85);
            }
        mpv_free_node_contents(&node);
        if (level[1] == 0 && level[0] > 0) level[1] = level[0];        // one channel: both bars move
    }

    // ---- the queue
    void playAt(int i) {
        if (!mpv || i < 0 || i >= queue.size()) return;
        if (i != at) resumeAt = 0;                             // the remembered place belongs to the song that was left
        at = i;
        counted = false;
        position = 0;
        error.clear();
        streamTitle.clear();
        opened.clear();
        cmd({"loadfile", queue[at], "replace"});
        int f = 0;
        mpv_set_property(mpv, "pause", MPV_FORMAT_FLAG, &f);
        holdNext();
        for (auto& fn : trackChanged) fn();
        tell();
    }
    // which song follows the playing one by itself (-1: none: the queue ends)
    int following() const {
        if (queue.isEmpty() || at < 0) return -1;
        if (repeat == 2) return at;
        if (shuffle && queue.size() > 1) { int n; do n = int(QRandomGenerator::global()->bounded(quint32(queue.size()))); while (n == at); return n; }
        return at + 1 < queue.size() ? at + 1 : (repeat == 1 ? 0 : -1);
    }
    // mpv is given the following song now, so that it opens it before this one ends (no gap between the two)
    void holdNext() {
        if (!mpv) return;
        cmd({"playlist-clear"});                               // everything but the playing one
        pendingNext = following();
        if (pendingNext >= 0) cmd({"loadfile", queue[pendingNext], "append"});
    }
    void setShuffle(bool on) { shuffle = on; holdNext(); tell(); }
    void setRepeat(int mode) { repeat = mode; holdNext(); tell(); }
    void setGain(const QString& mode) {                        // no | track | album
        gain = mode == "track" || mode == "album" ? mode : "no";
        if (mpv) mpv_set_property_string(mpv, "replaygain", gain.toUtf8().constData());
        tell();
    }
    static bool isStream(const QString& p) { return p.startsWith("http://") || p.startsWith("https://") || isWeb(p); }
    // ---- what was playing, kept between runs: the queue, the place in it and in the song
    void saveSession() const {
        writeObject(sessionFile, {{"queue", QJsonArray::fromStringList(queue)}, {"at", at}, {"position", idle ? 0.0 : position}});
    }
    void restoreSession() {
        QJsonObject o = readObject(sessionFile);
        QStringList q;
        for (const QJsonValue& v : o.value("queue").toArray()) if (isStream(v.toString()) || QFile::exists(v.toString())) q << v.toString();
        if (q.isEmpty() || q.size() != o.value("queue").toArray().size()) { if (!q.isEmpty()) { queue = q; at = 0; } return; }
        queue = q;
        at = std::clamp(o.value("at").toInt(), 0, int(q.size()) - 1);
        resumeAt = isStream(queue[at]) ? 0 : std::max(0.0, o.value("position").toDouble());
    }
    void play(const QStringList& paths, int start) { queue = paths; turn++; playAt(std::clamp(start, 0, int(paths.size()) - 1)); }
    void enqueue(const QStringList& paths, bool next) {
        if (next && at >= 0) for (int i = 0; i < paths.size(); i++) queue.insert(at + 1 + i, paths[i]);
        else queue += paths;
        turn++;
        if (at < 0 && !queue.isEmpty()) playAt(0);
        else holdNext();
        tell();
    }
    void dequeue(const QList<int>& rows) {                     // out of the queue (the playing one stays until it ends)
        QList<int> r = rows;
        std::sort(r.begin(), r.end(), std::greater<int>());
        for (int i : r) {
            if (i < 0 || i >= queue.size() || i == at) continue;
            queue.removeAt(i);
            if (i < at) at--;
        }
        turn++;
        holdNext();
        tell();
    }
    void moveInQueue(int row, int by) {
        const int to = row + by;
        if (row < 0 || to < 0 || row >= queue.size() || to >= queue.size()) return;
        queue.move(row, to);
        if (at == row) at = to;                                // the playing one stays the playing one, wherever it now is
        else { if (row < at) at--; if (to <= at) at++; }
        turn++;
        holdNext();
        tell();
    }
    void next(bool byItself = false) {
        if (queue.isEmpty()) return;
        int n = byItself ? following() : (pendingNext >= 0 && repeat != 2 ? pendingNext : at + 1 < queue.size() ? at + 1 : (repeat == 1 ? 0 : -1));
        if (n < 0) { stop(); return; }
        playAt(n);
    }
    void previous() {
        if (queue.isEmpty()) return;
        if (position > 4) { seek(0); return; }                 // back to the start of this one first
        playAt(at > 0 ? at - 1 : (repeat == 1 ? int(queue.size()) - 1 : 0));
    }
    void toggle() {
        if (!mpv) return;
        if (idle && at >= 0) { playAt(at); return; }
        if (idle && at < 0 && !queue.isEmpty()) { playAt(0); return; }
        cmd({"cycle", "pause"});
    }
    void pause(bool on) { int f = on; if (mpv) mpv_set_property(mpv, "pause", MPV_FORMAT_FLAG, &f); }
    void stop() { cmd({"stop"}); position = 0; level[0] = level[1] = 0; tell(); }
    void seek(double seconds) { if (mpv && !idle) cmd({"seek", QString::number(seconds, 'f', 2), "absolute"}); }
    void setVolume(double v) { volume = std::clamp(v, 0.0, 130.0); if (mpv) mpv_set_property(mpv, "volume", MPV_FORMAT_DOUBLE, &volume); tell(); }
    bool playing() const { return !idle && !paused; }
};

// ================================================================== MPRIS: the desktop's media keys, panels and journal
class Mpris : public QDBusVirtualObject {
public:
    Engine* e;
    std::function<void()> raise;
    std::function<void(const QString&)> openUri;
    QString lastStatus, lastTrack;
    explicit Mpris(Engine* engine) : e(engine) {}

    bool start() {
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (!bus.isConnected() || !bus.registerService("org.mpris.MediaPlayer2.lacquer")) return false;
        bus.registerVirtualObject("/org/mpris/MediaPlayer2", this);
        e->changed.push_back([this] { announce(); });
        return true;
    }
    QString status() const { return e->idle ? "Stopped" : e->paused ? "Paused" : "Playing"; }
    QVariantMap metadata() const {
        QVariantMap m;
        const Track* t = e->current();
        m["mpris:trackid"] = QVariant::fromValue(QDBusObjectPath(t ? QString("/org/lacquer/track/%1").arg(e->at) : "/org/mpris/MediaPlayer2/TrackList/NoTrack"));
        if (!t && e->at >= 0 && e->at < e->queue.size()) {           // a stream: what it says is on
            m["xesam:title"] = e->streamTitle.isEmpty() ? e->queue[e->at] : e->streamTitle;
            m["xesam:url"] = e->queue[e->at];
        }
        if (!t) return m;
        m["xesam:title"] = t->title, m["xesam:album"] = t->album, m["xesam:artist"] = QStringList{t->trackartist};
        m["xesam:albumArtist"] = QStringList{t->artist}, m["xesam:genre"] = QStringList{t->genre};
        m["xesam:url"] = QUrl::fromLocalFile(t->path).toString();
        m["mpris:length"] = qlonglong((e->length > 0 ? e->length : t->length) * 1e6);
        if (t->track) m["xesam:trackNumber"] = t->track;
        QString art = coverFile(t->path);                      // the album's picture, for whoever shows what plays
        if (!art.isEmpty()) m["mpris:artUrl"] = QUrl::fromLocalFile(art).toString();
        return m;
    }
    QVariantMap root() const {
        return {{"CanQuit", true}, {"CanRaise", true}, {"HasTrackList", false}, {"Identity", "LACQUER"}, {"DesktopEntry", "lacquer"},
                {"SupportedUriSchemes", QStringList{"file"}}, {"SupportedMimeTypes", QStringList{"audio/mpeg", "audio/flac", "audio/ogg"}}};
    }
    QVariantMap player() const {
        bool some = !e->queue.isEmpty();
        return {{"PlaybackStatus", status()}, {"LoopStatus", e->repeat == 2 ? "Track" : e->repeat == 1 ? "Playlist" : "None"}, {"Rate", 1.0},
                {"Shuffle", e->shuffle}, {"Metadata", metadata()}, {"Volume", e->volume / 100.0}, {"Position", qlonglong(e->position * 1e6)},
                {"MinimumRate", 1.0}, {"MaximumRate", 1.0}, {"CanGoNext", some}, {"CanGoPrevious", some}, {"CanPlay", some}, {"CanPause", some},
                {"CanSeek", !e->idle}, {"CanControl", true}};
    }
    void announce() {                                          // PropertiesChanged, only when what a listener sees changed
        QString st = status(), tr = e->currentPath() + "\n" + e->streamTitle;
        if (st == lastStatus && tr == lastTrack) return;
        lastStatus = st, lastTrack = tr;
        QDBusMessage sig = QDBusMessage::createSignal("/org/mpris/MediaPlayer2", "org.freedesktop.DBus.Properties", "PropertiesChanged");
        sig << QString("org.mpris.MediaPlayer2.Player") << QVariantMap{{"PlaybackStatus", st}, {"Metadata", metadata()}, {"CanGoNext", !e->queue.isEmpty()}} << QStringList();
        QDBusConnection::sessionBus().send(sig);
    }
    QString introspect(const QString&) const override {
        return R"(<interface name="org.mpris.MediaPlayer2"><method name="Raise"/><method name="Quit"/>
<property name="CanQuit" type="b" access="read"/><property name="CanRaise" type="b" access="read"/><property name="HasTrackList" type="b" access="read"/>
<property name="Identity" type="s" access="read"/><property name="DesktopEntry" type="s" access="read"/>
<property name="SupportedUriSchemes" type="as" access="read"/><property name="SupportedMimeTypes" type="as" access="read"/></interface>
<interface name="org.mpris.MediaPlayer2.Player"><method name="Next"/><method name="Previous"/><method name="Pause"/><method name="PlayPause"/><method name="Stop"/><method name="Play"/>
<method name="Seek"><arg name="Offset" type="x" direction="in"/></method>
<method name="SetPosition"><arg name="TrackId" type="o" direction="in"/><arg name="Position" type="x" direction="in"/></method>
<method name="OpenUri"><arg name="Uri" type="s" direction="in"/></method>
<signal name="Seeked"><arg name="Position" type="x"/></signal>
<property name="PlaybackStatus" type="s" access="read"/><property name="LoopStatus" type="s" access="readwrite"/><property name="Rate" type="d" access="readwrite"/>
<property name="Shuffle" type="b" access="readwrite"/><property name="Metadata" type="a{sv}" access="read"/><property name="Volume" type="d" access="readwrite"/>
<property name="Position" type="x" access="read"/><property name="MinimumRate" type="d" access="read"/><property name="MaximumRate" type="d" access="read"/>
<property name="CanGoNext" type="b" access="read"/><property name="CanGoPrevious" type="b" access="read"/><property name="CanPlay" type="b" access="read"/>
<property name="CanPause" type="b" access="read"/><property name="CanSeek" type="b" access="read"/><property name="CanControl" type="b" access="read"/></interface>)";
    }
    bool handleMessage(const QDBusMessage& msg, const QDBusConnection& bus) override {
        const QString iface = msg.interface(), member = msg.member();
        const QVariantList a = msg.arguments();
        if (iface == "org.freedesktop.DBus.Properties") {
            if (member == "GetAll" && a.size() == 1) {
                bus.send(msg.createReply(QVariant(a[0].toString() == "org.mpris.MediaPlayer2" ? root() : player())));
                return true;
            }
            if (member == "Get" && a.size() == 2) {
                QVariantMap m = a[0].toString() == "org.mpris.MediaPlayer2" ? root() : player();
                if (!m.contains(a[1].toString())) { bus.send(msg.createErrorReply(QDBusError::UnknownProperty, a[1].toString())); return true; }
                bus.send(msg.createReply(QVariant::fromValue(QDBusVariant(m.value(a[1].toString())))));
                return true;
            }
            if (member == "Set" && a.size() == 3) {
                QVariant v = a[2].value<QDBusVariant>().variant();
                QString name = a[1].toString();
                if (name == "Volume") e->setVolume(v.toDouble() * 100);
                else if (name == "Shuffle") e->setShuffle(v.toBool());
                else if (name == "LoopStatus") e->setRepeat(v.toString() == "Track" ? 2 : v.toString() == "Playlist" ? 1 : 0);
                bus.send(msg.createReply());
                return true;
            }
            return false;
        }
        if (iface == "org.mpris.MediaPlayer2") {
            if (member == "Raise") { if (raise) raise(); }
            else if (member == "Quit") QCoreApplication::quit();
            else return false;
            bus.send(msg.createReply());
            return true;
        }
        if (iface == "org.mpris.MediaPlayer2.Player") {
            if (member == "Next") e->next();
            else if (member == "Previous") e->previous();
            else if (member == "Pause") e->pause(true);
            else if (member == "Play") { if (e->idle) e->toggle(); else e->pause(false); }
            else if (member == "PlayPause") e->toggle();
            else if (member == "Stop") e->stop();
            else if (member == "Seek" && a.size() == 1) e->seek(e->position + double(a[0].toLongLong()) / 1e6);
            else if (member == "SetPosition" && a.size() == 2) e->seek(double(a[1].toLongLong()) / 1e6);
            else if (member == "OpenUri" && a.size() == 1) {      // a file handed over by a second start of the program
                QUrl u(a[0].toString());
                QString path = u.isLocalFile() ? u.toLocalFile() : a[0].toString();
                if (openUri) openUri(path);
            }
            else return false;
            bus.send(msg.createReply());
            return true;
        }
        return false;
    }
};

}  // namespace music
