// gloam.cpp — GLOAM, Gallery of Local & Online Audio and Movies: a media gallery in the shell's look (Qt Widgets, libmpv).
// The successor of scripts/gloam.py (kept in .work/removed-python; PRESETS D32, phase two).
//
// A separate process like DRAGNET (a crashing decoder can never take the shell down), with libmpv rendered straight
// into the window (its render API), its own image viewer, a tag-based music library and link playback (anything mpv
// with yt-dlp opens).
//
//   revish-gloam                      start (or show)
//   revish-gloam --toggle | --show | --hide | --quit
//   revish-gloam --search TEXT        aggregated search (library, YouTube, PeerTube, Archive, …)
//   revish-gloam --open PATH|URL      play a file / link, browse a folder, view an image
//   revish-gloam --tab video|music|images|stream
//   revish-gloam --vidsearch TEXT [--limit N] [--offset N] [--sources a,b]   the search's JSON (no window)
//   revish-gloam --vidsearch-check    which search sources answer here
//
// Library   Enter/double-click open · Backspace up · ^F filter · ^1-4 tabs · Esc hide
// Player    Space pause · ←/→ 5 s (Shift 30 s) · ↑/↓ volume · N/P next/prev · S subs · A audio
//           [ ] speed · L loop · M mute · F / double-click fullscreen · Esc stop · Tab mini
// Images    ←/→ previous/next · Home/End · F fit · 1 real size · +/- zoom · R rotate · S slideshow
//
// Needs libmpv (mpv) and ffmpeg's libavformat (music tags; mpv brings it). Optional: ffmpegthumbnailer, yt-dlp, mpv-mpris.
// Config: ~/.config/gloam/config.json (library folders, mpv)   Cache: ~/.cache/gloam (the same files as gloam.py's)
#include "apptheme.hpp"
#include "vidsearch.hpp"

#include <QAbstractItemView>
#include <QApplication>
#include <QBuffer>
#include <QButtonGroup>
#include <QClipboard>
#include <QComboBox>
#include <QCryptographicHash>
#include <QEventLoop>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QImage>
#include <QImageReader>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMainWindow>
#include <QMenu>
#include <QMouseEvent>
#include <QMovie>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QOpenGLWidget>
#include <QPainter>
#include <QPixmap>
#include <QProgressBar>
#include <QRunnable>
#include <QScreen>
#include <QScrollBar>
#include <QShortcut>
#include <QSizeGrip>
#include <QSlider>
#include <QSplitter>
#include <QStackedWidget>
#include <QSurfaceFormat>
#include <QThread>
#include <QThreadPool>
#include <QToolButton>
#include <QTransform>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QWindow>
#include <QtGui/qguiapplication_platform.h>

#include <mpv/client.h>
#include <mpv/render_gl.h>
extern "C" {
#include <libavformat/avformat.h>
#include <libavutil/dict.h>
#include <libavutil/log.h>
}

#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <clocale>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <set>

static const QString APP = "gloam";
static QString RUNTIME, SOCKET, CONFIG_DIR, CACHE_DIR, CONFIG, STATE, THUMBS, MUSIC_DB, SELF;
static qint64 SELF_MTIME = 0;

static const QSet<QString> VIDEO_EXT = {".mkv", ".mp4", ".m4v", ".webm", ".avi", ".mov", ".wmv", ".flv", ".mpg", ".mpeg", ".ts", ".m2ts", ".ogv", ".3gp"};
static const QSet<QString> AUDIO_EXT = {".mp3", ".flac", ".ogg", ".opus", ".m4a", ".aac", ".wav", ".wv", ".ape", ".alac", ".aiff", ".mka", ".wma"};
static const QSet<QString> IMAGE_EXT = {".jpg", ".jpeg", ".png", ".webp", ".gif", ".bmp", ".tif", ".tiff", ".avif", ".heic", ".jxl", ".svg", ".ico"};
static const QStringList COVER_NAMES = {"cover", "folder", "front", "album", "albumart"};

static const int ROLE_PATH = Qt::UserRole + 1, ROLE_DIR = Qt::UserRole + 2, ROLE_DONE = Qt::UserRole + 3, ROLE_KEY = Qt::UserRole + 4;

static apptheme::Theme T;
static QJsonObject cfg, state;

// ================================================================== small things
static QString home() { return QDir::homePath(); }
static QString envDir(const char* var, const QString& fallback) { QString v = qEnvironmentVariable(var); return v.isEmpty() ? fallback : v; }
static QString suffixOf(const QString& path) { return vidsearch::suffixOf(QFileInfo(path).fileName()); }
static QString stemOf(const QString& path) {                 // pathlib's stem
    QString name = QFileInfo(path).fileName();
    int i = name.lastIndexOf('.');
    return i > 0 && i < name.size() - 1 ? name.left(i) : name;
}
static QString nameOf(const QString& path) { return QFileInfo(path).fileName(); }
static QString parentOf(const QString& path) { return QFileInfo(path).path(); }
static QString tilde(const QString& path) { QString p = path; return p.replace(home(), "~"); }
static QString kindOf(const QString& p) {
    QString ext = suffixOf(p);
    if (VIDEO_EXT.contains(ext)) return "video";
    if (AUDIO_EXT.contains(ext)) return "audio";
    if (IMAGE_EXT.contains(ext)) return "image";
    return "";
}
static bool isUrl(const QString& t) {
    static const QRegularExpression re("^[a-zA-Z][a-zA-Z0-9+.-]*://");
    return re.match(t).hasMatch();
}
static QString fmtTime(double secs) {
    qint64 s = std::max<qint64>(0, qint64(secs));
    qint64 h = s / 3600, m = s % 3600 / 60, sec = s % 60;
    return h ? QString("%1:%2:%3").arg(h).arg(m, 2, 10, QChar('0')).arg(sec, 2, 10, QChar('0'))
             : QString("%1:%2").arg(m).arg(sec, 2, 10, QChar('0'));
}
static QString fmtTime(const QVariant& v) {
    bool ok;
    double d = v.toDouble(&ok);
    return ok && v.isValid() ? fmtTime(d) : "--:--";
}
static int num(const QString& s) {
    static const QRegularExpression re("^\\s*(\\d+)");
    auto m = re.match(s);
    return m.hasMatch() ? m.captured(1).left(9).toInt() : 0;
}
static bool truthy(const QVariant& v) {
    if (!v.isValid() || v.isNull()) return false;
    switch (v.typeId()) {
    case QMetaType::Bool: return v.toBool();
    case QMetaType::QString: return !v.toString().isEmpty();
    case QMetaType::QVariantList: return !v.toList().isEmpty();
    case QMetaType::QVariantMap: return !v.toMap().isEmpty();
    default: return v.toDouble() != 0;
    }
}
static bool truthy(const QJsonValue& v) { return truthy(v.toVariant()); }
static void notify(const QString& title, const QString& body, const QString& urgency = "normal") {
    QProcess::startDetached("notify-send", {"-a", APP, "-u", urgency, title, body});
}
static QString readText(const QString& path, bool* ok = nullptr) {
    QFile f(path);
    bool good = f.open(QIODevice::ReadOnly);
    if (ok) *ok = good;
    return good ? QString::fromUtf8(f.readAll()) : QString();
}
static bool writeText(const QString& path, const QByteArray& data) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    return f.write(data) == data.size();
}
// json.dumps(..., indent=2): Qt writes four spaces a level
static QByteArray indented(const QJsonObject& o) {
    QByteArray out;
    for (const QByteArray& line : QJsonDocument(o).toJson(QJsonDocument::Indented).split('\n')) {
        int n = 0;
        while (n < line.size() && line[n] == ' ') n++;
        out += QByteArray(n / 2, ' ') + line.mid(n) + "\n";
    }
    while (out.endsWith("\n\n")) out.chop(1);
    return out;
}
static qint64 mtimeNs(const QString& path, qint64* size = nullptr) {
    struct stat st;
    if (stat(QFile::encodeName(path).constData(), &st) != 0) return -1;
    if (size) *size = st.st_size;
    return qint64(st.st_mtim.tv_sec) * 1000000000LL + st.st_mtim.tv_nsec;
}
// os.path.expandvars and expanduser
static QString expandUser(QString p) {
    static const QRegularExpression var("\\$(\\w+|\\{([^}]*)\\})");
    QString out;
    int at = 0;
    for (auto it = var.globalMatch(p); it.hasNext();) {
        auto m = it.next();
        QString name = m.captured(2).isEmpty() ? m.captured(1) : m.captured(2);
        out += p.mid(at, m.capturedStart() - at);
        out += qEnvironmentVariableIsSet(name.toUtf8().constData()) ? qEnvironmentVariable(name.toUtf8().constData()) : m.captured(0);
        at = m.capturedEnd();
    }
    p = out + p.mid(at);
    if (p == "~" || p.startsWith("~/")) p = home() + p.mid(1);
    return p;
}

// ================================================================== the look
static QString sheet() {
    int r = std::min(8, T.radius), size = T.fontSmall;
    QString s = R"(
        * { font-family: '@MONO'; font-size: @SIZEpx; color: @FG; }
        #frame { background: @BG; border: 1px solid @LINE; border-radius: @Rpx; }
        #bar { background: @BG; border-bottom: 1px solid @LINE_DIM; }
        #nowbar { background: @BG_ALT; border-top: 1px solid @LINE_DIM; }
        #controls { background: @BG_ALT; border-top: 1px solid @LINE_DIM; }
        QLineEdit { background: @BG_ALT; border: 1px solid @LINE_DIM; border-radius: @Rpx; padding: 4px 8px; selection-background-color: @ACCENT; selection-color: @ON_ACCENT; }
        QLineEdit:focus { border: 1px solid @LINE; }
        QToolButton { background: transparent; border: 1px solid transparent; border-radius: @Rpx; padding: 3px 8px; font-weight: bold; }
        QToolButton:hover { background: @BG_RAISED; border-color: @LINE_DIM; }
        QToolButton:checked { border: 1px solid @LINE; background: @BG_RAISED; }
        QToolButton:disabled { color: @FG_FAINT; }
        QToolButton#mode { color: @FG_DIM; border: 1px solid @LINE_DIM; padding: 3px 12px; }
        QToolButton#mode:checked { color: @ON_ACCENT; background: @ACCENT; border-color: @ACCENT; }
        QListWidget, QTreeWidget { background: @BG; border: 1px solid @LINE_DIM; outline: 0; }
        QListWidget::item { color: @FG_DIM; border: 1px solid transparent; padding: 2px; }
        QListWidget::item:hover { color: @FG; border: 1px solid @LINE_DIM; }
        QListWidget::item:selected { color: @FG; background: @BG_RAISED; border: 1px solid @LINE; }
        QListWidget#list::item { padding: 4px 6px; }
        QListWidget#eps::item { color: @FG; border: 1px solid @LINE_DIM; margin: 2px; }
        QListWidget#eps::item:hover { border: 1px solid @LINE; }
        QListWidget#eps::item:selected { color: @BG; background: @AMBER; border: 1px solid @AMBER; }
        QListWidget#list::item:selected { color: @ON_ACCENT; background: @ACCENT; }
        QTreeWidget::item { color: @FG_DIM; padding: 3px 2px; }
        QTreeWidget::item:hover { color: @FG; }
        QTreeWidget::item:selected { color: @ON_ACCENT; background: @ACCENT; }
        QHeaderView::section { background: @BG; color: @FG_FAINT; border: 0; border-bottom: 1px solid @LINE_DIM; padding: 3px 6px; font-weight: bold; }
        QScrollBar:vertical { background: @BG; width: 8px; margin: 0; }
        QScrollBar::handle:vertical { background: @LINE_DIM; min-height: 28px; }
        QScrollBar:horizontal { background: @BG; height: 8px; margin: 0; }
        QScrollBar::handle:horizontal { background: @LINE_DIM; min-width: 28px; }
        QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { width: 0; height: 0; background: none; }
        QSlider::groove:horizontal { height: 4px; background: @BG_RAISED; }
        QSlider::sub-page:horizontal { background: @ACCENT; }
        QSlider::handle:horizontal { background: @AMBER; width: 10px; margin: -4px 0; }
        QComboBox { background: @BG_ALT; border: 1px solid @LINE_DIM; padding: 3px 8px; }
        QComboBox::drop-down { border: 0; width: 14px; }
        QComboBox QAbstractItemView { background: @BG_ALT; border: 1px solid @LINE; selection-background-color: @ACCENT; selection-color: @ON_ACCENT; }
        QMenu { background: @BG_ALT; border: 1px solid @LINE; padding: 2px; }
        QMenu::item { padding: 4px 18px; }
        QMenu::item:selected { background: @ACCENT; color: @ON_ACCENT; }
        QSplitter::handle { background: @BG; }
        QSplitter::handle:hover { background: @LINE_DIM; }
        QProgressBar { background: transparent; border: 0; max-height: 2px; }
        QProgressBar::chunk { background: @AMBER; }
        #title { font-family: '@DISPLAY'; font-size: @SIZE4px; color: @FG; padding: 0 6px; }
        #big { font-family: '@DISPLAY'; font-size: 22px; color: @FG; }
        #section { color: @FG_FAINT; font-weight: bold; font-size: 10px; padding: 2px; }
        #status, #dim { color: @FG_FAINT; padding: 0 6px; }
        #amber { color: @AMBER; }
        QToolTip { background: @BG_RAISED; color: @FG; border: 1px solid @LINE_DIM; }
    )";
    // the longer names first: @BG_ALT before @BG
    std::vector<std::pair<QString, QString>> tokens = {
        {"@ON_ACCENT", T.onAccent}, {"@BG_RAISED", T.bgRaised}, {"@LINE_DIM", T.lineDim}, {"@FG_FAINT", T.fgFaint}, {"@DISPLAY", T.fontDisplay},
        {"@BG_ALT", T.bgAlt}, {"@FG_DIM", T.fgDim}, {"@ACCENT", T.accent}, {"@SIZE4", QString::number(size + 4)}, {"@AMBER", T.amber},
        {"@SIZE", QString::number(size)}, {"@MONO", T.font}, {"@LINE", T.line}, {"@BG", T.bg}, {"@FG", T.fg}, {"@R", QString::number(r)}};
    for (auto& [k, v] : tokens) s.replace(k, v);
    return s;
}

// ================================================================== configuration
static QString xdgDir(const QString& name, const QString& fallback) {
    QString text = readText(envDir("XDG_CONFIG_HOME", home() + "/.config") + "/user-dirs.dirs");
    QRegularExpression re("^XDG_" + name + "_DIR=\"(.*)\"");
    for (const QString& line : text.split('\n')) {
        auto m = re.match(line.trimmed());
        if (m.hasMatch()) return m.captured(1).replace("$HOME", home());
    }
    return home() + "/" + fallback;
}

static QJsonObject defaultConfig() {
    return {
        {"roots", QJsonObject{{"video", QJsonArray{xdgDir("VIDEOS", "Videos")}}, {"music", QJsonArray{xdgDir("MUSIC", "Music")}},
                              {"image", QJsonArray{xdgDir("PICTURES", "Pictures")}}}},
        {"mpv_config", true},          // read ~/.config/mpv/mpv.conf — output is forced to GLOAM
        {"mpv_scripts", false},        // your mpv Lua scripts (OSC skins, autoload, thumbfast) fight the panel
        // GPU decoding with the frames copied back; vulkan-copy (what "auto" picks on NVIDIA) corrupts frames
        {"hwdec", "nvdec-copy,vaapi-copy,no"},
        {"resume", true},              // remember where local videos stopped
        {"slideshow_seconds", 5},
        {"mpv_options", QJsonArray()}, // extra "key=value" mpv options just for GLOAM
        // yt, peertube, dailymotion, odysee, archive, ccc, commons, soundcloud, links
        {"search_sources", vidsearch::DEFAULT_SOURCES},
        {"search_limit", 25},          // per source, per page
    };
}

// Repair missing legacy default folders from a copied account, preserving custom roots.
static QJsonObject portableRoots(const QJsonObject& roots) {
    QJsonObject defaults = defaultConfig().value("roots").toObject(), out;
    static const QMap<QString, QString> names = {{"video", "Videos"}, {"music", "Music"}, {"image", "Pictures"}};
    for (auto it = roots.begin(); it != roots.end(); ++it) {
        QJsonArray values = it.value().isArray() ? it.value().toArray() : QJsonArray{it.value()}, kept;
        for (auto v : values) {
            QString value = expandUser(v.isString() ? v.toString() : v.toVariant().toString());
            if (names.contains(it.key()) && !QFileInfo::exists(value) &&
                QRegularExpression("^/home/[^/]+/" + names[it.key()] + "$").match(value).hasMatch())
                value = defaults.value(it.key()).toArray().at(0).toString();
            kept.append(value);
        }
        out[it.key()] = kept;
    }
    return out;
}

static QJsonObject loadConfig() {
    QJsonObject c = defaultConfig();
    bool ok;
    QString original = readText(CONFIG, &ok);
    if (!ok) {
        if (!QFileInfo::exists(CONFIG)) { QDir().mkpath(CONFIG_DIR); writeText(CONFIG, indented(c)); }
        return c;
    }
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(original.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        fprintf(stderr, "gloam: bad %s: %s\n", qPrintable(CONFIG), err.error ? qPrintable(err.errorString()) : "not an object");
        return c;
    }
    QJsonObject user = doc.object();
    if (user.value("roots").isObject()) {
        QJsonObject migrated = portableRoots(user.value("roots").toObject());
        if (migrated != user.value("roots").toObject()) {
            QString backup = CONFIG.chopped(5) + ".json.before-home-migration";
            if (!QFileInfo::exists(backup)) writeText(backup, original.toUtf8());
            user["roots"] = migrated;
            QString tmp = CONFIG.chopped(5) + ".json.tmp";
            if (writeText(tmp, indented(user))) { QFile::remove(CONFIG); QFile::rename(tmp, CONFIG); }
        }
    }
    for (auto it = user.begin(); it != user.end(); ++it) {
        if (it.key() == "roots" && it.value().isObject()) {
            QJsonObject roots = c.value("roots").toObject(), fixed = portableRoots(it.value().toObject());
            for (auto r = fixed.begin(); r != fixed.end(); ++r) roots[r.key()] = r.value();
            c["roots"] = roots;
        } else c[it.key()] = it.value();
    }
    return c;
}
static QStringList roots(const QString& kind) {
    QStringList out;
    for (auto v : cfg.value("roots").toObject().value(kind).toArray()) out << QFileInfo(expandUser(v.toVariant().toString())).filePath();
    return out;
}
static int cfgInt(const char* key, int fallback) { QJsonValue v = cfg.value(key); return v.isDouble() ? int(v.toDouble()) : v.isString() ? v.toString().toInt() : fallback; }
static QString cfgString(const char* key, const QString& fallback) { QJsonValue v = cfg.value(key); return v.isString() ? v.toString() : fallback; }

static void migrateOldDirs() {                                // GLOAM was called ZOETROPE: keep its folders, resume points, thumbnails
    for (const QString& now : {CONFIG_DIR, CACHE_DIR}) {
        QDir parent = QFileInfo(now).dir();
        if (QFileInfo(parent.filePath("zoetrope")).isDir() && !QFileInfo::exists(now)) parent.rename("zoetrope", QFileInfo(now).fileName());
    }
}

// Hand the command line to a running instance over its unix socket. True if one answered.
static bool sendToRunning(const QStringList& args) {
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return false;
    struct timeval tv{0, 600000};
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    QByteArray path = QFile::encodeName(SOCKET);
    if (path.size() >= int(sizeof addr.sun_path)) { close(fd); return false; }
    memcpy(addr.sun_path, path.constData(), path.size());
    bool ok = ::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof addr) == 0;
    if (ok) {
        QByteArray data = QJsonDocument(QJsonArray::fromStringList(args)).toJson(QJsonDocument::Compact);
        ok = ::write(fd, data.constData(), data.size()) == data.size();
    }
    close(fd);
    return ok;
}

// ================================================================== music tags (ffmpeg's libavformat)
struct Track {
    QString path, title, artist, trackartist, albumartist, album, year;
    int track = 0, disc = 0;
    double length = 0;
    qint64 m = 0;
    QJsonObject json() const {
        return {{"path", path}, {"title", title}, {"artist", artist}, {"trackartist", trackartist}, {"albumartist", albumartist}, {"album", album},
                {"track", track}, {"disc", disc}, {"year", year}, {"length", length}, {"m", m}};
    }
    static Track from(const QJsonObject& o) {
        Track t;
        t.path = o.value("path").toString(), t.title = o.value("title").toString(), t.artist = o.value("artist").toString();
        t.trackartist = o.value("trackartist").toString(), t.albumartist = o.value("albumartist").toString(), t.album = o.value("album").toString();
        t.year = o.value("year").toVariant().toString(), t.track = o.value("track").toInt(), t.disc = o.value("disc").toInt();
        t.length = o.value("length").toDouble(), t.m = o.value("m").toInteger();
        return t;
    }
};

static Track readTags(const QString& p) {
    Track t;
    t.path = p, t.title = stemOf(p), t.album = QFileInfo(parentOf(p)).fileName();
    AVFormatContext* ctx = nullptr;
    if (avformat_open_input(&ctx, QFile::encodeName(p).constData(), nullptr, nullptr) == 0) {
        int audio = -1;
        for (unsigned i = 0; i < ctx->nb_streams; i++)
            if (ctx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO && !(ctx->streams[i]->disposition & AV_DISPOSITION_ATTACHED_PIC)) { audio = int(i); break; }
        // the tags: the file's, or (Ogg, Opus) the audio stream's
        auto g = [&](const char* k) -> QString {
            AVDictionaryEntry* e = av_dict_get(ctx->metadata, k, nullptr, 0);
            if (!e && audio >= 0) e = av_dict_get(ctx->streams[audio]->metadata, k, nullptr, 0);
            return e && e->value ? QString::fromUtf8(e->value) : QString();
        };
        QString title = g("title");
        if (!title.isEmpty()) t.title = title;
        t.trackartist = g("artist");
        t.albumartist = g("album_artist");
        t.artist = t.albumartist.isEmpty() ? t.trackartist : t.albumartist;
        QString album = g("album");
        if (!album.isEmpty()) t.album = album;
        t.track = num(g("track")), t.disc = num(g("disc"));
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
        QString grand = QFileInfo(QFileInfo(parentOf(p)).path()).fileName();
        t.artist = grand.isEmpty() ? "unknown artist" : grand;
    }
    if (t.trackartist.isEmpty()) t.trackartist = t.artist;
    if (!t.track) {                                           // untagged: "01 Song.flac", "1. Song", "03-song"
        static const QRegularExpression re("^\\s*(\\d{1,3})(?:\\s*[-._)]\\s*|\\s+)\\S");
        auto m = re.match(stemOf(p));
        if (m.hasMatch()) t.track = m.captured(1).toInt();
    }
    return t;
}

// An album in one folder whose tracks name different artists and no album artist is a compilation: one album (by
// "Various Artists"), not one per artist.
static void groupCompilations(std::vector<Track>& tracks) {
    std::map<std::pair<QString, QString>, std::vector<Track*>> groups;
    for (auto& t : tracks) groups[{t.album, parentOf(t.path)}].push_back(&t);
    for (auto& [key, ts] : groups) {
        if (ts.size() < 2) continue;
        bool anyAlbumArtist = false;
        QSet<QString> artists;
        for (auto* t : ts) { anyAlbumArtist |= !t->albumartist.isEmpty(); artists.insert(t->trackartist); }
        if (!anyAlbumArtist && artists.size() > 1)
            for (auto* t : ts) t->artist = "Various Artists";
    }
}

// ================================================================== background work
static QObject* hub;                                          // the main thread's mailbox
template <class F> static void toMain(F fn) { QMetaObject::invokeMethod(hub, std::move(fn), Qt::QueuedConnection); }
static std::vector<std::function<void(const QString&, const QString&)>> thumbListeners;   // source, thumbnail ('' = none)
static std::vector<std::function<void(int, const QStringList&)>> foundListeners;          // token, paths
static std::function<void(const std::vector<Track>&)> musicListener;
static std::function<void(const QString&)> progressListener;
static QThreadPool* pool;
static QHash<QString, QString> thumbDone;                     // source -> thumbnail file ('' = failed)
static QSet<QString> thumbBusy;
static int findToken = 0;

static QString thumbFile(const QString& src, int size) {
    QString key;
    if (src.startsWith("http://") || src.startsWith("https://")) {
        key = QString("%1|%2").arg(src).arg(size);
        return THUMBS + "/web-" + QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha1).toHex() + ".png";
    }
    qint64 bytes = 0, ns = mtimeNs(src, &bytes);
    if (ns < 0) return "";
    key = QString("%1|%2|%3|%4").arg(src).arg(ns).arg(bytes).arg(size);
    return THUMBS + "/" + QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha1).toHex() + ".png";
}

static bool runQuiet(const QString& program, const QStringList& args, int timeoutS = 25) {
    QProcess p;
    p.setStandardOutputFile(QProcess::nullDevice());
    p.setStandardErrorFile(QProcess::nullDevice());
    p.start(program, args);
    if (!p.waitForStarted(5000)) return false;
    if (!p.waitForFinished(timeoutS * 1000)) { p.kill(); p.waitForFinished(2000); return false; }
    return p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
}

static bool imageThumb(QImageReader& r, const QString& out, int size) {
    r.setAutoTransform(true);
    QSize sz = r.size();
    if (sz.isValid() && (sz.width() > size || sz.height() > size)) r.setScaledSize(sz.scaled(size, size, Qt::KeepAspectRatio));
    QImage img = r.read();
    return !img.isNull() && img.save(out, "PNG");
}
static bool imageThumb(const QString& src, const QString& out, int size) { QImageReader r(src); return imageThumb(r, out, size); }

// the poster of a search result: fetched once, then cached like any other thumbnail
static bool webThumb(const QString& url, const QString& out, int size) {
    QNetworkAccessManager nam;
    QNetworkRequest req{QUrl(url)};
    req.setRawHeader("User-Agent", "gloam/1.0");
    req.setTransferTimeout(10000);
    QNetworkReply* r = nam.get(req);
    QEventLoop loop;
    QObject::connect(r, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();
    QByteArray data = r->error() == QNetworkReply::NoError ? r->read(4 * 1024 * 1024) : QByteArray();
    delete r;
    if (data.isEmpty()) return false;
    QBuffer buf(&data);
    QImageReader reader(&buf);
    return imageThumb(reader, out, size);
}

static bool videoThumb(const QString& src, const QString& out, int size) {
    if (!QStandardPaths::findExecutable("ffmpegthumbnailer").isEmpty() &&
        runQuiet("ffmpegthumbnailer", {"-i", src, "-o", out, "-s", QString::number(size), "-t", "12%", "-q", "7", "-c", "png"}))
        return QFileInfo::exists(out);
    for (const char* ss : {"45", "3", "0"})
        if (runQuiet("ffmpeg", {"-v", "error", "-y", "-ss", ss, "-i", src, "-frames:v", "1", "-vf", QString("thumbnail=40,scale=%1:-2").arg(size), out}) &&
            QFileInfo::exists(out))
            return true;
    return false;
}

static bool audioThumb(const QString& src, const QString& out, int size) {
    QDir d(parentOf(src));
    QStringList names = d.entryList(QDir::Files | QDir::Hidden | QDir::System, QDir::NoSort);
    std::sort(names.begin(), names.end());
    for (const QString& f : names) {
        QString ext = suffixOf(f);
        if ((ext == ".jpg" || ext == ".jpeg" || ext == ".png" || ext == ".webp") && COVER_NAMES.contains(stemOf(f).toLower()) &&
            imageThumb(d.filePath(f), out, size))
            return true;
    }
    return runQuiet("ffmpeg", {"-v", "error", "-y", "-i", src, "-an", "-frames:v", "1", "-vf", QString("scale=%1:-2").arg(size), out}) && QFileInfo::exists(out);
}

class ThumbJob : public QRunnable {
public:
    ThumbJob(const QString& src, const QString& kind, int size) : src(src), kind(kind), size(size) {}
    void run() override {
        QString out = thumbFile(src, size);
        bool ok = false;
        if (!out.isEmpty()) {
            if (QFileInfo::exists(out)) ok = true;
            else if (src.startsWith("http://") || src.startsWith("https://")) ok = webThumb(src, out, size);
            else {
                QString k = kind != "web" ? kind : (kindOf(src).isEmpty() ? "video" : kindOf(src));
                ok = k == "image" ? imageThumb(src, out, size) : k == "video" ? videoThumb(src, out, size) : audioThumb(src, out, size);
            }
        }
        QString file = ok ? out : "", s = src;
        toMain([s, file] {
            thumbBusy.remove(s);
            thumbDone[s] = file;
            for (auto& l : thumbListeners) l(s, file);
        });
    }
private:
    QString src, kind;
    int size;
};

static void requestThumb(const QString& src, const QString& kind) {
    if (thumbDone.contains(src) || thumbBusy.contains(src)) return;
    thumbBusy.insert(src);
    pool->start(new ThumbJob(src, kind, kind == "video" || kind == "web" ? 320 : 256));
}

// os.walk(root): each folder top-down, its sub-folders (not hidden, sorted, links not followed) and files sorted
static void walk(const QString& dir, const std::function<bool(const QString&, const QStringList&)>& visit) {
    QDir d(dir);
    if (!d.exists()) return;
    QStringList names = d.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDir::NoSort), dirs, files;
    for (const QString& n : names) (QFileInfo(d.filePath(n)).isDir() ? dirs : files) << n;
    std::sort(files.begin(), files.end());
    if (!visit(dir, files)) return;
    dirs.erase(std::remove_if(dirs.begin(), dirs.end(), [](const QString& n) { return n.startsWith('.'); }), dirs.end());
    std::sort(dirs.begin(), dirs.end());
    for (const QString& n : dirs) {
        QString sub = d.filePath(n);
        if (!QFileInfo(sub).isSymLink()) walk(sub, visit);
    }
}

class FindJob : public QRunnable {
public:
    FindJob(int token, const QStringList& roots, const QSet<QString>& exts, const QString& needle)
        : token(token), roots(roots), exts(exts), words(needle.toLower().split(QRegularExpression("\\s+"), Qt::SkipEmptyParts)) {}
    void run() override {
        QStringList out;
        bool full = false;
        for (const QString& root : roots) {
            if (full) break;
            walk(root, [&](const QString& dp, const QStringList& files) {
                for (const QString& f : files) {
                    if (!exts.contains(suffixOf(f))) continue;
                    QString path = dp + "/" + f, low = path.toLower();
                    if (std::all_of(words.begin(), words.end(), [&](const QString& w) { return low.contains(w); })) {
                        out << path;
                        if (out.size() >= 3000) { full = true; return false; }
                    }
                }
                return true;
            });
        }
        int t = token;
        toMain([t, out] { for (auto& l : foundListeners) l(t, out); });
    }
private:
    int token;
    QStringList roots;
    QSet<QString> exts;
    QStringList words;
};

class MusicScan : public QRunnable {
public:
    explicit MusicScan(const QStringList& roots) : roots(roots) {}
    void run() override {
        QJsonObject db = QJsonDocument::fromJson(readText(MUSIC_DB).toUtf8()).object();
        if (db.value("_v").toInt() != 2) db = {};             // tags read by an older GLOAM lack the album artist
        QJsonObject fresh{{"_v", 2}};
        std::vector<Track> out;
        int n = 0;
        for (const QString& root : roots)
            walk(root, [&](const QString& dp, const QStringList& files) {
                for (const QString& f : files) {
                    if (!AUDIO_EXT.contains(suffixOf(f))) continue;
                    QString p = dp + "/" + f;
                    qint64 mt = mtimeNs(p);
                    if (mt < 0) continue;
                    QJsonObject old = db.value(p).toObject();
                    Track t;
                    if (!old.isEmpty() && old.value("m").toInteger() == mt) t = Track::from(old);
                    else { t = readTags(p); t.m = mt; }
                    fresh[p] = t.json();
                    out.push_back(t);
                    if (++n % 250 == 0) {
                        QString msg = QString("scanning music… %1 tracks").arg(n);
                        toMain([msg] { if (progressListener) progressListener(msg); });
                    }
                }
                return true;
            });
        QDir().mkpath(CACHE_DIR);
        writeText(MUSIC_DB, QJsonDocument(fresh).toJson(QJsonDocument::Compact));
        groupCompilations(out);
        toMain([out] { if (musicListener) musicListener(out); });
    }
private:
    QStringList roots;
};

// ================================================================== mpv
static QVariant nodeToVariant(const mpv_node& n) {
    switch (n.format) {
    case MPV_FORMAT_STRING: return QString::fromUtf8(n.u.string);
    case MPV_FORMAT_FLAG: return bool(n.u.flag);
    case MPV_FORMAT_INT64: return qint64(n.u.int64);
    case MPV_FORMAT_DOUBLE: return n.u.double_;
    case MPV_FORMAT_NODE_ARRAY: {
        QVariantList l;
        for (int i = 0; i < n.u.list->num; i++) l << nodeToVariant(n.u.list->values[i]);
        return l;
    }
    case MPV_FORMAT_NODE_MAP: {
        QVariantMap m;
        for (int i = 0; i < n.u.list->num; i++) m[QString::fromUtf8(n.u.list->keys[i])] = nodeToVariant(n.u.list->values[i]);
        return m;
    }
    default: return QVariant();
    }
}

class Player {
public:
    mpv_handle* mpv = nullptr;
    QString error;
    QVariantMap p;
    QStringList pendingSubs;
    bool renderReady = false;                                 // libmpv can only open video once the GL widget exists
    std::function<void()> deferred;
    std::vector<std::function<void(const QString&, const QVariant&)>> changed;
    std::vector<std::function<void(const QString&)>> ended;

    void start() {
        mpv = mpv_create();
        if (!mpv) { error = "libmpv failed to start: mpv_create"; return; }
        bool debug = !qEnvironmentVariableIsEmpty("GLOAM_DEBUG") || truthy(cfg.value("debug"));
        auto opt = [this](const char* k, const QString& v) { mpv_set_option_string(mpv, k, v.toUtf8().constData()); };
        opt("vo", "libmpv"), opt("idle", "yes"), opt("keep-open", "no"), opt("hwdec", cfgString("hwdec", "auto"));
        opt("config", truthy(cfg.value("mpv_config")) ? "yes" : "no");
        opt("load-scripts", truthy(cfg.value("mpv_scripts")) ? "yes" : "no");
        opt("log-file", CONFIG_DIR + "/mpv.log");
        if (mpv_initialize(mpv) < 0) {
            error = "libmpv failed to start: mpv_initialize";
            mpv_terminate_destroy(mpv);
            mpv = nullptr;
            return;
        }
        mpv_request_log_messages(mpv, debug ? "v" : "warn");
        // set one by one (some only exist with lua / newer mpv); mpv.conf may also have picked another output or an
        // on-screen controller — this window is the output
        QList<QPair<QString, QString>> opts = {
            {"vo", "libmpv"}, {"hwdec", cfgString("hwdec", "auto")}, {"force-window", "no"}, {"input-ipc-server", ""},
            {"osd-level", "0"}, {"load-console", "no"}, {"load-stats-overlay", "no"},
            // decoding straight into mapped GPU buffers corrupts rows of the picture with libmpv's render API on some
            // drivers (seen on NVIDIA): decode into RAM, then upload
            {"vd-lavc-dr", "no"},
            {"ytdl", "yes"}, {"osc", "no"}, {"input-default-bindings", "no"}, {"input-vo-keyboard", "no"},
            {"resume-playback", truthy(cfg.value("resume")) ? "yes" : "no"}, {"background-color", T.bg}, {"osd-font", T.font}};
        for (auto v : cfg.value("mpv_options").toArray()) {
            QString kv = v.toString();
            int eq = kv.indexOf('=');
            if (eq >= 0) opts.append({kv.left(eq), kv.mid(eq + 1)});
        }
        for (auto& [k, v] : opts) mpv_set_property_string(mpv, k.toUtf8().constData(), v.toUtf8().constData());
        loadMpris();
        for (const char* name : {"time-pos", "duration", "pause", "media-title", "volume", "mute", "playlist-pos", "playlist-count", "playlist",
                                 "idle-active", "track-list", "speed", "loop-file", "paused-for-cache", "path", "sid", "aid"})
            mpv_observe_property(mpv, 0, name, MPV_FORMAT_NODE);
        mpv_set_wakeup_callback(mpv, [](void*) { toMain([] { player().drain(); }); }, nullptr);
    }
    static Player& player() { static Player p; return p; }

    void drain() {
        while (mpv) {
            mpv_event* ev = mpv_wait_event(mpv, 0);
            if (ev->event_id == MPV_EVENT_NONE) break;
            if (ev->event_id == MPV_EVENT_PROPERTY_CHANGE) {
                auto* prop = static_cast<mpv_event_property*>(ev->data);
                QVariant v = prop->format == MPV_FORMAT_NODE ? nodeToVariant(*static_cast<mpv_node*>(prop->data)) : QVariant();
                QString name = QString::fromUtf8(prop->name);
                p[name] = v;
                for (auto& l : changed) l(name, v);
            } else if (ev->event_id == MPV_EVENT_END_FILE) {
                auto* end = static_cast<mpv_event_end_file*>(ev->data);
                static const QMap<int, QString> reasons = {{0, "eof"}, {2, "stop"}, {3, "quit"}, {4, "error"}, {5, "redirect"}};
                QString reason = reasons.value(int(end->reason), QString::number(int(end->reason)));
                for (auto& l : ended) l(reason);
            } else if (ev->event_id == MPV_EVENT_FILE_LOADED) {
                QStringList subs = pendingSubs;
                pendingSubs.clear();
                for (const QString& s : subs) cmd({"sub-add", s, "select"});
            } else if (ev->event_id == MPV_EVENT_LOG_MESSAGE) {
                auto* m = static_cast<mpv_event_log_message*>(ev->data);
                QByteArray text(m->text);
                while (text.endsWith('\n')) text.chop(1);
                fprintf(stderr, "mpv[%s] %s: %s\n", m->level, m->prefix, text.constData());
            } else if (ev->event_id == MPV_EVENT_SHUTDOWN) {
                break;
            }
        }
    }

    void loadMpris() {
        QString home = envDir("XDG_CONFIG_HOME", ::home() + "/.config") + "/mpv/scripts/mpris.so";
        QStringList autoloaded = {home, "/etc/mpv/scripts/mpris.so"};
        if (truthy(cfg.value("mpv_config")) && truthy(cfg.value("mpv_scripts")) &&
            std::any_of(autoloaded.begin(), autoloaded.end(), [](const QString& f) { return QFileInfo::exists(f); }))
            return;
        for (const QString& c : autoloaded + QStringList{"/usr/lib/mpv-mpris/mpris.so", "/usr/share/mpv/scripts/mpris.so"})
            if (QFileInfo::exists(c)) { cmd({"load-script", c}); return; }
    }

    bool ok() {
        if (!mpv) notify("GLOAM", error, "critical");
        return mpv != nullptr;
    }
    void cmd(const QStringList& a) {
        if (!mpv || a.isEmpty()) return;
        std::vector<QByteArray> bytes;
        for (const QString& s : a) bytes.push_back(s.toUtf8());
        std::vector<const char*> argv;
        for (auto& b : bytes) argv.push_back(b.constData());
        argv.push_back(nullptr);
        int r = mpv_command(mpv, argv.data());
        static const QStringList quiet = {"seek", "add", "cycle", "multiply", "playlist-next", "playlist-prev"};
        if (r < 0 && !(quiet.contains(a[0]) && !active()))
            fprintf(stderr, "gloam: mpv %s: %s\n", qPrintable(a.join(' ')), mpv_error_string(r));
    }
    void set(const char* k, const QString& v) {
        if (!mpv) return;
        int r = mpv_set_property_string(mpv, k, v.toUtf8().constData());
        if (r < 0) fprintf(stderr, "gloam: mpv %s=%s: %s\n", k, qPrintable(v), mpv_error_string(r));
    }
    void setFlag(const char* k, bool v) { int f = v; if (mpv) mpv_set_property(mpv, k, MPV_FORMAT_FLAG, &f); }
    void setDouble(const char* k, double v) { if (mpv) mpv_set_property(mpv, k, MPV_FORMAT_DOUBLE, &v); }
    void setInt(const char* k, qint64 v) { int64_t x = v; if (mpv) mpv_set_property(mpv, k, MPV_FORMAT_INT64, &x); }

    QVariant get(const QString& k) const { return p.value(k); }
    double num(const QString& k, double fallback = 0) const { QVariant v = p.value(k); bool ok; double d = v.toDouble(&ok); return v.isValid() && ok ? d : fallback; }
    bool flag(const QString& k, bool fallback = false) const { QVariant v = p.value(k); return v.isValid() && !v.isNull() ? truthy(v) : fallback; }
    bool active() const { return mpv && !flag("idle-active", true); }
    bool hasVideo() const {
        for (const QVariant& t : p.value("track-list").toList()) {
            QVariantMap m = t.toMap();
            if (m.value("type") == "video" && !truthy(m.value("albumart"))) return true;
        }
        return false;
    }
    void savePosition() {
        QString path = p.value("path").toString();
        if (truthy(cfg.value("resume")) && !path.isEmpty() && !isUrl(path) && num("time-pos") > 20 && num("duration") - num("time-pos") > 30)
            cmd({"write-watch-later-config"});
    }
    void ready() {
        renderReady = true;
        set("audio-display", "embedded-first");
        if (deferred) { auto d = std::move(deferred); deferred = nullptr; d(); }
    }
    bool load(const QStringList& items, int start = 0, bool append = false, const QString& title = "", const QString& referrer = "",
              const QStringList& subs = {}, bool video = true) {
        if (items.isEmpty() || !ok()) return false;
        if (!renderReady) {
            if (video) {                                      // the player page is being shown now; its GL context comes in a moment
                deferred = [=, this] { load(items, start, append, title, referrer, subs); };
                return true;
            }
            set("audio-display", "no");                      // no cover art until there is somewhere to draw it
        }
        if (append && active()) {
            for (const QString& it : items) cmd({"loadfile", it, "append"});
            return true;
        }
        savePosition();
        set("force-media-title", title);
        set("referrer", referrer);
        pendingSubs = subs;
        start = std::max(0, std::min(start, int(items.size()) - 1));
        // the chosen item starts right away, the rest of the folder / album is queued around it
        cmd({"loadfile", items[start], "replace"});
        for (int i = 0; i < items.size(); i++) if (i != start) cmd({"loadfile", items[i], "append"});
        if (start > 0) cmd({"playlist-move", "0", QString::number(start + 1)});
        setFlag("pause", false);
        return true;
    }
    void stop() { savePosition(); cmd({"stop"}); }
};
static Player& player = Player::player();

// ================================================================== helpers for widgets
static QToolButton* button(const QString& text, const QString& tip, std::function<void()> fn, bool checkable = false, const QString& name = {}) {
    auto* b = new QToolButton;
    b->setText(text);
    b->setToolTip(tip);
    b->setCursor(Qt::PointingHandCursor);
    b->setFocusPolicy(Qt::NoFocus);
    b->setCheckable(checkable);
    if (!name.isEmpty()) b->setObjectName(name);
    if (fn) QObject::connect(b, &QToolButton::clicked, b, [fn] { fn(); });
    return b;
}
static QLabel* label(const QString& text = {}, const QString& name = {}) {
    auto* l = new QLabel(text);
    if (!name.isEmpty()) l->setObjectName(name);
    return l;
}
static QLabel* section(const QString& text) { return label(text, "section"); }
static QIcon stillIcon(const QPixmap& pm) {
    QIcon ic(pm);
    ic.addPixmap(pm, QIcon::Selected);
    ic.addPixmap(pm, QIcon::Active);
    return ic;
}
static QIcon placeholder(int w, int h, const QString& glyph) {
    QPixmap pm(w, h);
    pm.fill(QColor(T.bgRaised));
    QPainter p(&pm);
    QFont f(T.font);
    f.setPixelSize(std::max(12, int(std::min(w, h) * 0.32)));
    p.setFont(f);
    p.setPen(QColor(T.fgFaint));
    p.drawText(pm.rect(), Qt::AlignCenter, glyph);
    p.setPen(QColor(T.lineDim));
    p.drawRect(0, 0, w - 1, h - 1);
    p.end();
    return stillIcon(pm);
}
static QHash<QString, QIcon> iconCache;
static QIcon fitIcon(const QString& file, int w, int h) {
    QString key = QString("%1|%2|%3").arg(file).arg(w).arg(h);
    auto it = iconCache.find(key);
    if (it != iconCache.end()) return *it;
    QPixmap src(file);
    if (src.isNull()) return {};
    QPixmap pm(w, h);
    pm.fill(QColor(T.bg));
    QPixmap s = src.scaled(w, h, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QPainter p(&pm);
    p.drawPixmap((w - s.width()) / 2, (h - s.height()) / 2, s);
    p.end();
    QIcon ic = stillIcon(pm);
    if (iconCache.size() > 4000) iconCache.clear();
    iconCache.insert(key, ic);
    return ic;
}
static void openExternally(const QString& path) { QProcess::startDetached("xdg-open", {path}); }

// natural order: "ep2" before "ep10"
static bool naturalLess(const QString& a, const QString& b) {
    static const QRegularExpression digits("(\\d+)");
    auto split = [](const QString& s) {
        QStringList parts;
        int at = 0;
        for (auto it = digits.globalMatch(s); it.hasNext();) {
            auto m = it.next();
            parts << s.mid(at, m.capturedStart() - at) << m.captured(1);
            at = m.capturedEnd();
        }
        parts << s.mid(at);
        return parts;
    };
    QStringList x = split(a), y = split(b);
    for (int i = 0; i < std::min(x.size(), y.size()); i++) {
        if (i % 2) {                                          // numbers, by value
            QString p = x[i], q = y[i];
            while (p.size() > 1 && p[0] == '0') p.remove(0, 1);
            while (q.size() > 1 && q[0] == '0') q.remove(0, 1);
            if (p.size() != q.size()) return p.size() < q.size();
            if (p != q) return p < q;
        } else {
            QString p = x[i].toLower(), q = y[i].toLower();
            if (p != q) return p < q;
        }
    }
    return x.size() < y.size();
}

// What the pages need from the window.
class Host {
public:
    virtual ~Host() = default;
    virtual void status(const QString& text) = 0;
    virtual void playVideos(const QStringList& files, int i, bool resume = true) = 0;
    virtual void playAudio(const QStringList& files, int i) = 0;
    virtual void viewImages(const QStringList& files, int i, bool slideshow = false) = 0;
    virtual void openTarget(const QString& t) = 0;
    virtual void addRecent(const QVariantMap& entry) = 0;
    virtual void toggleFullscreen() = 0;
    virtual void showLibrary() = 0;
    virtual void showPlayer() = 0;
    virtual bool full() const = 0;
    virtual QLineEdit* filterBox() const = 0;
    virtual void next() = 0;
    virtual void prev() = 0;
};

// ================================================================== the video
class VideoWidget : public QOpenGLWidget {
public:
    mpv_render_context* ctx = nullptr;
    std::function<void()> onPoke, onDouble, onFocus;

    VideoWidget() {
        setMouseTracking(true);
        setFocusPolicy(Qt::NoFocus);                          // keys go to the page
        // tell mpv when a frame really reached the screen: its frame timing depends on it
        connect(this, &QOpenGLWidget::frameSwapped, this, [this] { if (ctx) mpv_render_context_report_swap(ctx); });
    }
    static void* procAddress(void*, const char* name) {
        QOpenGLContext* c = QOpenGLContext::currentContext();
        return c ? reinterpret_cast<void*>(c->getProcAddress(name)) : nullptr;
    }
    void initializeGL() override {
        if (!player.mpv || ctx) return;
        clearGlErrors();
        const char* renderer = reinterpret_cast<const char*>(context()->functions()->glGetString(GL_RENDERER));
        if (renderer && QRegularExpression("llvmpipe|softpipe|swrast", QRegularExpression::CaseInsensitiveOption).match(renderer).hasMatch())
            player.set("gpu-dumb-mode", "yes");               // software GL chokes on mpv's float textures; the simple path works there
        mpv_opengl_init_params gl{procAddress, nullptr};
        int advanced = 0;
        void* display = nullptr;
#if QT_CONFIG(wayland)
        if (auto* wl = qApp->nativeInterface<QNativeInterface::QWaylandApplication>()) display = wl->display();
#endif
        std::vector<mpv_render_param> params = {{MPV_RENDER_PARAM_API_TYPE, const_cast<char*>(MPV_RENDER_API_TYPE_OPENGL)},
                                                {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &gl}, {MPV_RENDER_PARAM_ADVANCED_CONTROL, &advanced}};
        if (display) params.push_back({MPV_RENDER_PARAM_WL_DISPLAY, display});
        params.push_back({MPV_RENDER_PARAM_INVALID, nullptr});
        int r = mpv_render_context_create(&ctx, player.mpv, params.data());
        if (r < 0 && display) {
            params.erase(params.end() - 2);
            r = mpv_render_context_create(&ctx, player.mpv, params.data());
        }
        if (r < 0) {
            ctx = nullptr;
            player.error = QString("mpv render context failed: %1").arg(mpv_error_string(r));
            fprintf(stderr, "gloam: %s\n", qPrintable(player.error));
            return;
        }
        mpv_render_context_set_update_callback(ctx, [](void* self) {
            auto* w = static_cast<VideoWidget*>(self);
            QMetaObject::invokeMethod(w, [w] { w->update(); }, Qt::QueuedConnection);
        }, this);
        QTimer::singleShot(0, hub, [] { player.ready(); });
    }
    // errors Qt left behind would be blamed on (and break) mpv's next texture upload
    void clearGlErrors() {
        auto* f = context()->functions();
        for (int i = 0; i < 16 && f->glGetError() != GL_NO_ERROR; i++) {}
    }
    void paintGL() override {
        if (!ctx) return;
        clearGlErrors();
        auto* f = context()->functions();                     // pixel-transfer state Qt may leave behind breaks frame uploads
        f->glBindBuffer(0x88EC, 0);                           // GL_PIXEL_UNPACK_BUFFER
        f->glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        qreal ratio = devicePixelRatioF();
        mpv_opengl_fbo fbo{int(defaultFramebufferObject()), int(width() * ratio), int(height() * ratio), 0};
        int flip = 1;
        mpv_render_param params[] = {{MPV_RENDER_PARAM_OPENGL_FBO, &fbo}, {MPV_RENDER_PARAM_FLIP_Y, &flip}, {MPV_RENDER_PARAM_INVALID, nullptr}};
        mpv_render_context_render(ctx, params);
    }
    void release() {
        if (!ctx) return;
        makeCurrent();
        mpv_render_context_free(ctx);
        ctx = nullptr;
        doneCurrent();
    }
    void mouseDoubleClickEvent(QMouseEvent*) override { if (onDouble) onDouble(); }
    void mouseMoveEvent(QMouseEvent* e) override { if (onPoke) onPoke(); QOpenGLWidget::mouseMoveEvent(e); }
    void mousePressEvent(QMouseEvent* e) override {
        if (e->button() == Qt::RightButton) player.cmd({"cycle", "pause"});
        if (onFocus) onFocus();
    }
    void wheelEvent(QWheelEvent* e) override { player.cmd({"add", "volume", e->angleDelta().y() > 0 ? "5" : "-5"}); }
};

// ================================================================== widgets
struct Entry { QString path; bool dir; QString text; QVariant key; };

class Grid : public QListWidget {
public:
    QString kind;
    int iw, ih;
    QIcon ph, phDir;
    QHash<QString, QList<QListWidgetItem*>> items;
    QStringList order;
    QTimer* vis;
    std::function<void(QListWidgetItem*)> opened;

    Grid(const QString& kind, int w, int h, const QString& glyph) : kind(kind), iw(w), ih(h) {
        setViewMode(QListView::IconMode);
        setResizeMode(QListView::Adjust);
        setMovement(QListView::Static);
        setIconSize(QSize(w, h));
        setGridSize(QSize(w + 16, h + 40));
        setUniformItemSizes(true);
        setWordWrap(true);
        setTextElideMode(Qt::ElideMiddle);
        setSelectionMode(QAbstractItemView::ExtendedSelection);
        setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        verticalScrollBar()->setSingleStep(24);
        ph = placeholder(w, h, glyph);
        phDir = placeholder(w, h, "▤");
        connect(this, &QListWidget::itemActivated, this, [this](QListWidgetItem* it) { if (opened) opened(it); });
        vis = new QTimer(this);
        vis->setSingleShot(true);
        vis->setInterval(80);
        connect(vis, &QTimer::timeout, this, [this] { requestVisible(); });
        connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this] { vis->start(); });
        thumbListeners.push_back([this](const QString& src, const QString& file) { onThumb(src, file); });
    }
    void populate(const QList<Entry>& entries) {
        clear();
        items.clear();
        order.clear();
        for (const Entry& e : entries) {
            auto* it = new QListWidgetItem(e.dir ? phDir : ph, e.text);
            it->setData(ROLE_PATH, e.path);
            it->setData(ROLE_DIR, e.dir);
            it->setData(ROLE_KEY, e.key);
            it->setToolTip(e.path);
            it->setTextAlignment(Qt::AlignHCenter | Qt::AlignTop);
            addItem(it);
            if (!e.dir && !e.path.isEmpty()) {
                if (!items.contains(e.path)) order << e.path;
                items[e.path] << it;
                QString f = thumbDone.value(e.path);
                if (!f.isEmpty()) {
                    QIcon ic = fitIcon(f, iw, ih);
                    if (!ic.isNull()) it->setIcon(ic);
                    it->setData(ROLE_DONE, true);
                }
            }
        }
        vis->start();
    }
    void resizeEvent(QResizeEvent* e) override { QListWidget::resizeEvent(e); vis->start(); }
    void showEvent(QShowEvent* e) override { QListWidget::showEvent(e); vis->start(); }
    void requestVisible() {
        if (!isVisible()) return;
        QRect vr = viewport()->rect().adjusted(0, -ih, 0, ih * 2);
        for (const QString& path : order) {
            QListWidgetItem* it = items[path].first();
            if (!it->data(ROLE_DONE).toBool() && visualItemRect(it).intersects(vr)) {
                it->setData(ROLE_DONE, true);
                requestThumb(path, kind);
            }
        }
    }
    void onThumb(const QString& src, const QString& file) {
        if (file.isEmpty() || !items.contains(src)) return;
        QIcon ic = fitIcon(file, iw, ih);
        if (!ic.isNull()) for (auto* it : items[src]) it->setIcon(ic);
    }
};

// a library page: VIDEO, MUSIC, IMAGES, SEARCH
class LibraryPage : public QWidget {
public:
    virtual QString filterText() const { return {}; }
    virtual void filter(const QString&) {}
};

class FolderBrowser : public LibraryPage {
public:
    Host* win;
    QString kind;
    QSet<QString> exts;
    QStringList rootList, files;
    int token = 0;
    QComboBox *rootBox, *sort;
    QLabel *crumb, *count;
    Grid* grid;
    QString cwd, filterTextValue;

    FolderBrowser(Host* win, const QString& kind) : win(win), kind(kind), exts(kind == "video" ? VIDEO_EXT : IMAGE_EXT) {
        rootList = roots(kind);
        if (rootList.isEmpty()) rootList << home();
        auto* col = new QVBoxLayout(this);
        col->setContentsMargins(8, 6, 8, 6);
        col->setSpacing(6);
        auto* row = new QHBoxLayout;
        row->setSpacing(4);
        row->addWidget(button("‹ UP", "parent folder  Backspace", [this] { up(); }));
        rootBox = new QComboBox;
        rootBox->setFocusPolicy(Qt::NoFocus);
        for (const QString& r : rootList) rootBox->addItem(tilde(r), r);
        connect(rootBox, QOverload<int>::of(&QComboBox::activated), this, [this](int i) { go(rootBox->itemData(i).toString()); });
        row->addWidget(rootBox);
        crumb = label("", "dim");
        row->addWidget(crumb, 1);
        count = label("", "dim");
        row->addWidget(count);
        sort = new QComboBox;
        sort->setFocusPolicy(Qt::NoFocus);
        sort->addItems({"NAME", "NEWEST", "LARGEST"});
        sort->setCurrentText(state.value("sort_" + kind).toString("NAME"));
        connect(sort, &QComboBox::currentTextChanged, this, [this] { refresh(); });
        row->addWidget(sort);
        if (kind == "video") row->addWidget(button("▶ PLAY ALL", "play every video in this folder", [this] { if (!files.isEmpty()) this->win->playVideos(files, 0); }));
        else row->addWidget(button("▶ SLIDESHOW", "slideshow of this folder", [this] { if (!files.isEmpty()) this->win->viewImages(files, 0, true); }));
        row->addWidget(button("↻", "reload folder", [this] { refresh(); }));
        col->addLayout(row);
        grid = kind == "video" ? new Grid(kind, 256, 144, "▶") : new Grid(kind, 176, 176, "▣");
        grid->opened = [this](QListWidgetItem* it) { activate(it); };
        grid->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(grid, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) { menu(pos); });
        grid->installEventFilter(this);
        col->addWidget(grid, 1);
        QString start = state.value("cwd_" + kind).toString();
        cwd = !start.isEmpty() && QFileInfo(start).isDir() ? start : rootList.first();
        foundListeners.push_back([this](int t, const QStringList& paths) { onFound(t, paths); });
    }
    QString filterText() const override { return filterTextValue; }
    bool eventFilter(QObject* obj, QEvent* ev) override {
        if (ev->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(ev)->key() == Qt::Key_Backspace) { up(); return true; }
        return LibraryPage::eventFilter(obj, ev);
    }
    QString rootOf(const QString& d) const {
        for (const QString& r : rootList) {
            QString base = r;
            while (base.endsWith('/')) base.chop(1);
            if (d == r || d.startsWith(base + "/")) return r;
        }
        return {};
    }
    void go(const QString& d) {
        if (d.isEmpty() || !QFileInfo(d).isDir()) return;
        cwd = d;
        filterTextValue.clear();
        QSignalBlocker block(win->filterBox());
        win->filterBox()->clear();
        refresh();
    }
    void up() {
        if (!filterTextValue.isEmpty()) { go(cwd); return; }
        QString r = rootOf(cwd);
        if (!r.isEmpty() && QDir::cleanPath(cwd) != QDir::cleanPath(r)) go(QFileInfo(cwd).path());
    }
    void refresh() {
        state["sort_" + kind] = sort->currentText();
        if (!filterTextValue.isEmpty()) { filter(filterTextValue); return; }
        QStringList dirs, found;
        QDir d(cwd);
        if (!d.exists() || !d.isReadable()) win->status(QString("cannot read %1: %2").arg(cwd, d.exists() ? "Permission denied" : "No such file or directory"));
        for (const QString& n : d.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDir::NoSort)) {
            if (n.startsWith('.')) continue;
            QString path = d.filePath(n);
            if (QFileInfo(path).isDir()) dirs << path;
            else if (exts.contains(suffixOf(n))) found << path;
        }
        files = sorted(found);
        std::stable_sort(dirs.begin(), dirs.end(), [](const QString& a, const QString& b) { return nameOf(a).toLower() < nameOf(b).toLower(); });
        QString r = rootOf(cwd);
        if (r.isEmpty()) r = cwd;
        int idx = rootBox->findData(r);
        if (idx >= 0) rootBox->setCurrentIndex(idx);
        QString rel = QDir(r).relativeFilePath(cwd);
        crumb->setText("/ " + (rel == "." || rel.isEmpty() ? QString() : rel.replace("/", " / ")));
        count->setText(QString("%1 dirs · %2 files").arg(dirs.size()).arg(files.size()));
        QList<Entry> entries;
        for (const QString& x : dirs) entries << Entry{x, true, nameOf(x) + "/", ""};
        for (const QString& x : files) entries << Entry{x, false, nameOf(x), ""};
        grid->populate(entries);
        if (!entries.isEmpty()) grid->setCurrentRow(0);
    }
    QStringList sorted(QStringList list) const {
        QString mode = sort->currentText();
        auto stat = [](const QString& p, bool size) { qint64 bytes = 0, ns = mtimeNs(p, &bytes); return ns < 0 ? 0 : size ? bytes : ns; };
        if (mode == "NEWEST") std::stable_sort(list.begin(), list.end(), [&](const QString& a, const QString& b) { return stat(a, false) > stat(b, false); });
        else if (mode == "LARGEST") std::stable_sort(list.begin(), list.end(), [&](const QString& a, const QString& b) { return stat(a, true) > stat(b, true); });
        else std::stable_sort(list.begin(), list.end(), [](const QString& a, const QString& b) { return naturalLess(nameOf(a), nameOf(b)); });
        return list;
    }
    void filter(const QString& text) override {
        filterTextValue = text.trimmed();
        if (filterTextValue.isEmpty()) { refresh(); return; }
        token = ++findToken;
        count->setText("searching…");
        crumb->setText("search: " + filterTextValue);
        QString r = rootOf(cwd);
        pool->start(new FindJob(token, {r.isEmpty() ? cwd : r}, exts, filterTextValue));
    }
    void onFound(int t, const QStringList& paths) {
        if (t != token) return;
        files = paths;
        count->setText(QString("%1 matches").arg(paths.size()) + (paths.size() >= 3000 ? " (first 3000)" : ""));
        QList<Entry> entries;
        for (const QString& p : paths) entries << Entry{p, false, nameOf(p), ""};
        grid->populate(entries);
    }
    QStringList selectedFiles() const {
        QStringList out;
        for (auto* it : grid->selectedItems()) if (!it->data(ROLE_DIR).toBool()) out << it->data(ROLE_PATH).toString();
        return out;
    }
    void activate(QListWidgetItem* it) {
        QString path = it->data(ROLE_PATH).toString();
        if (it->data(ROLE_DIR).toBool()) go(path);
        else if (files.contains(path)) {
            if (kind == "video") win->playVideos(files, files.indexOf(path));
            else win->viewImages(files, files.indexOf(path));
        }
    }
    void menu(const QPoint& pos) {
        QListWidgetItem* it = grid->itemAt(pos);
        if (!it) return;
        QString path = it->data(ROLE_PATH).toString();
        bool dir = it->data(ROLE_DIR).toBool();
        QMenu m(this);
        if (dir) m.addAction("OPEN", this, [this, path] { go(path); });
        else if (kind == "video") {
            m.addAction("PLAY", this, [this, it] { activate(it); });
            m.addAction("ENQUEUE", this, [this, path] { QStringList s = selectedFiles(); player.load(s.isEmpty() ? QStringList{path} : s, 0, true); });
            m.addAction("PLAY FROM START (no resume)", this, [this, path] { win->playVideos({path}, 0, false); });
        } else {
            m.addAction("VIEW", this, [this, it] { activate(it); });
            m.addAction("COPY IMAGE", this, [path] { QGuiApplication::clipboard()->setImage(QImage(path)); });
        }
        m.addSeparator();
        m.addAction("COPY PATH", this, [path] { QGuiApplication::clipboard()->setText(path); });
        m.addAction("OPEN WITH DEFAULT APP", this, [path] { openExternally(path); });
        m.addAction("SHOW IN FOLDER", this, [path, dir] { openExternally(dir ? path : parentOf(path)); });
        m.exec(grid->viewport()->mapToGlobal(pos));
    }
};

class MusicPage : public LibraryPage {
public:
    Host* win;
    std::vector<Track> tracks;
    bool scanned = false;
    QString filterTextValue;
    QLabel* info;
    QListWidget* artists;
    Grid* albums;
    QTreeWidget* tree;

    explicit MusicPage(Host* win) : win(win) {
        auto* col = new QVBoxLayout(this);
        col->setContentsMargins(8, 6, 8, 6);
        col->setSpacing(6);
        auto* row = new QHBoxLayout;
        row->addWidget(section("LIBRARY"));
        info = label("", "dim");
        row->addWidget(info, 1);
        row->addWidget(button("▶ PLAY", "play the selection  Enter", [this] { playSelection(); }));
        row->addWidget(button("⤮ SHUFFLE", "shuffle the selection", [this] { playSelection(true); }));
        row->addWidget(button("+ QUEUE", "add the selection to the queue", [this] { playSelection(false, true); }));
        row->addWidget(button("↻ RESCAN", "re-read tags", [this] { scan(); }));
        col->addLayout(row);

        auto* split = new QSplitter(Qt::Horizontal);
        auto* left = new QWidget;
        auto* ll = new QVBoxLayout(left);
        ll->setContentsMargins(0, 0, 0, 0);
        ll->addWidget(section("ARTISTS"));
        artists = new QListWidget;
        artists->setObjectName("list");
        connect(artists, &QListWidget::currentRowChanged, this, [this] { showAlbums(); });
        connect(artists, &QListWidget::itemActivated, this, [this] { playSelection(); });
        ll->addWidget(artists);
        auto* mid = new QWidget;
        auto* ml = new QVBoxLayout(mid);
        ml->setContentsMargins(0, 0, 0, 0);
        ml->addWidget(section("ALBUMS"));
        albums = new Grid("audio", 140, 140, "♪");
        albums->setSelectionMode(QAbstractItemView::SingleSelection);
        connect(albums, &QListWidget::currentItemChanged, this, [this] { showTracks(); });
        albums->opened = [this](QListWidgetItem*) { playSelection(); };
        ml->addWidget(albums);
        auto* right = new QWidget;
        auto* rl = new QVBoxLayout(right);
        rl->setContentsMargins(0, 0, 0, 0);
        rl->addWidget(section("TRACKS"));
        tree = new QTreeWidget;
        tree->setRootIsDecorated(false);
        tree->setUniformRowHeights(true);
        tree->setAlternatingRowColors(false);
        tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
        tree->setHeaderLabels({"#", "TITLE", "ARTIST", "TIME"});
        QHeaderView* hh = tree->header();
        hh->setSectionResizeMode(0, QHeaderView::ResizeToContents);
        hh->setSectionResizeMode(1, QHeaderView::Stretch);
        hh->setSectionResizeMode(2, QHeaderView::Interactive);
        hh->setSectionResizeMode(3, QHeaderView::ResizeToContents);
        hh->setStretchLastSection(false);
        connect(tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem* it) { playTrack(it); });
        rl->addWidget(tree);
        for (QWidget* w : {left, mid, right}) split->addWidget(w);
        split->setSizes({180, 420, 460});
        col->addWidget(split, 1);
        musicListener = [this](const std::vector<Track>& t) { onMusic(t); };
        progressListener = [this](const QString& t) { if (tracks.empty()) info->setText(t); };
    }
    QString filterText() const override { return filterTextValue; }
    void scan() {
        scanned = true;
        info->setText("scanning music…");
        pool->start(new MusicScan(roots("music")));
    }
    void showEvent(QShowEvent* e) override { LibraryPage::showEvent(e); if (!scanned) scan(); }
    void onMusic(const std::vector<Track>& t) {
        tracks = t;
        QSet<QString> arts, albs;
        double total = 0;
        for (auto& x : tracks) { arts.insert(x.artist); albs.insert(x.artist + "\x1f" + x.album); total += x.length; }
        QStringList where;
        for (auto v : cfg.value("roots").toObject().value("music").toArray()) where << v.toVariant().toString();
        info->setText(QString("%1 tracks · %2 albums · %3 artists · %4").arg(tracks.size()).arg(albs.size()).arg(arts.size()).arg(fmtTime(total)) +
                      (tracks.empty() ? "   — nothing in " + where.join(", ") : ""));
        fillArtists();
    }
    std::vector<const Track*> matching() const {
        std::vector<const Track*> out;
        QStringList words = filterTextValue.toLower().split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        for (auto& t : tracks) {
            QString hay = QString("%1 %2 %3 %4").arg(t.title, t.artist, t.trackartist, t.album).toLower();
            if (std::all_of(words.begin(), words.end(), [&](const QString& w) { return hay.contains(w); })) out.push_back(&t);
        }
        return out;
    }
    void fillArtists() {
        QString cur = artists->currentItem() ? artists->currentItem()->text() : QString();
        {
            QSignalBlocker block(artists);
            artists->clear();
            artists->addItem("* ALL ARTISTS");
            QSet<QString> seen;
            QStringList names;
            for (auto* t : matching()) if (!seen.contains(t->artist)) { seen.insert(t->artist); names << t->artist; }
            std::stable_sort(names.begin(), names.end(), [](const QString& a, const QString& b) { return a.toLower() < b.toLower(); });
            for (const QString& n : names) artists->addItem(n);
            auto found = cur.isEmpty() ? QList<QListWidgetItem*>() : artists->findItems(cur, Qt::MatchExactly);
            artists->setCurrentItem(found.isEmpty() ? artists->item(0) : found.first());
        }
        showAlbums();
    }
    QString artist() const {
        QListWidgetItem* it = artists->currentItem();
        return !it || artists->row(it) == 0 ? QString() : it->text();
    }
    void showAlbums() {
        QString a = artist();
        std::map<std::pair<QString, QString>, std::vector<const Track*>> groups;
        for (auto* t : matching()) if (a.isNull() || t->artist == a) groups[{t->artist, t->album}].push_back(t);
        struct G { QString ar, al, year; const Track* first; };
        std::vector<G> gs;
        for (auto& [key, ts] : groups) {
            QString year;
            for (auto* t : ts) year = std::max(year, t->year);
            gs.push_back({key.first, key.second, year, ts.front()});
        }
        std::stable_sort(gs.begin(), gs.end(), [](const G& x, const G& y) {
            QString xa = x.ar.toLower(), ya = y.ar.toLower();
            if (xa != ya) return xa < ya;
            if (x.year != y.year) return x.year < y.year;
            return x.al.toLower() < y.al.toLower();
        });
        QList<Entry> entries;
        for (auto& g : gs) entries << Entry{g.first->path, false, g.al + "\n" + (a.isNull() ? g.ar : g.year), g.ar + "\x1f" + g.al};
        if (!entries.isEmpty()) entries.prepend(Entry{"", false, "* ALL", ""});
        albums->populate(entries);
        {
            QSignalBlocker block(albums);
            albums->setCurrentRow(0);
        }
        showTracks();
    }
    std::vector<const Track*> currentTracks() const {
        QString a = artist();
        QListWidgetItem* it = albums->currentItem();
        QString key = it ? it->data(ROLE_KEY).toString() : QString();
        std::vector<const Track*> ts;
        for (auto* t : matching()) if (a.isNull() || t->artist == a) ts.push_back(t);
        if (!key.isEmpty()) {
            QString ar = key.section('\x1f', 0, 0), al = key.section('\x1f', 1);
            ts.erase(std::remove_if(ts.begin(), ts.end(), [&](const Track* t) { return t->artist != ar || t->album != al; }), ts.end());
        }
        std::stable_sort(ts.begin(), ts.end(), [](const Track* x, const Track* y) {
            QString xa = x->artist.toLower(), ya = y->artist.toLower();
            if (xa != ya) return xa < ya;
            if (x->year != y->year) return x->year < y->year;
            QString xl = x->album.toLower(), yl = y->album.toLower();
            if (xl != yl) return xl < yl;
            if (x->disc != y->disc) return x->disc < y->disc;
            if (x->track != y->track) return x->track < y->track;
            return x->title.toLower() < y->title.toLower();
        });
        return ts;
    }
    void showTracks() {
        tree->clear();
        QList<QTreeWidgetItem*> rows;
        auto ts = currentTracks();
        for (size_t i = 0; i < ts.size() && i < 5000; i++) {
            const Track* t = ts[i];
            auto* it = new QTreeWidgetItem(QStringList{t->track ? QString::number(t->track) : "", t->title, t->trackartist, t->length ? fmtTime(t->length) : ""});
            it->setData(0, ROLE_PATH, t->path);
            it->setTextAlignment(0, Qt::AlignRight);
            it->setTextAlignment(3, Qt::AlignRight);
            rows << it;
        }
        tree->addTopLevelItems(rows);
    }
    QStringList paths() const {
        QStringList out;
        for (int i = 0; i < tree->topLevelItemCount(); i++) out << tree->topLevelItem(i)->data(0, ROLE_PATH).toString();
        return out;
    }
    void playTrack(QTreeWidgetItem* it) {
        QStringList ps = paths();
        QString path = it->data(0, ROLE_PATH).toString();
        win->playAudio(ps, std::max<int>(0, ps.indexOf(path)));
    }
    void playSelection(bool shuffle = false, bool append = false) {
        QStringList sel;
        for (auto* it : tree->selectedItems()) sel << it->data(0, ROLE_PATH).toString();
        QStringList ps = sel.size() > 1 ? sel : paths();
        if (ps.isEmpty()) return;
        if (shuffle) std::shuffle(ps.begin(), ps.end(), std::mt19937(std::random_device{}()));
        if (append) {
            player.load(ps, 0, true, "", "", {}, false);
            win->status(QString("queued %1 tracks").arg(ps.size()));
        } else win->playAudio(ps, 0);
    }
    void filter(const QString& text) override { filterTextValue = text.trimmed(); fillArtists(); }
};

// Aggregated video search: your own library, YouTube, PeerTube, the Internet Archive, plus one-click "where does this
// film stream legally". A link or a path just plays.
class StreamPage : public LibraryPage {
public:
    Host* win;
    QNetworkAccessManager* nam;
    QList<QVariantMap> items, localItems;
    QString filterSrc = "ALL", queryText;
    QPointer<vidsearch::Search> search;
    int page = 0, localToken = 0;
    QSet<QString> seen;
    bool exhausted = true, loading = false;
    QLineEdit* box;
    QHBoxLayout* filterRow;
    QList<QPair<QString, QToolButton*>> filterButtons;
    QLabel *statusLabel, *empty;
    QToolButton *moreBtn, *viewBtn;
    QStackedWidget* stack;
    QTreeWidget* results;
    Grid* grid;
    QListWidget* recent;

    StreamPage(Host* win, QNetworkAccessManager* nam) : win(win), nam(nam) {
        auto* col = new QVBoxLayout(this);
        col->setContentsMargins(10, 8, 10, 8);
        col->setSpacing(6);
        col->addWidget(section("SEARCH  //  a title searches every source · a link or a path plays straight away"));
        auto* row = new QHBoxLayout;
        box = new QLineEdit;
        box->setPlaceholderText("blade runner · lofi mix · https://…  ·  ~/Videos/file.mkv        Enter");
        connect(box, &QLineEdit::returnPressed, this, [this] { go(); });
        row->addWidget(box, 1);
        row->addWidget(button("⌕ SEARCH", "search every source  Enter", [this] { runSearch(); }));
        row->addWidget(button("▶ PLAY", "play the link / path in the box", [this] { playBox(); }));
        row->addWidget(button("+ QUEUE", "add the link / path to the queue", [this] { playBox(true); }));
        row->addWidget(button("⎘ PASTE", "play the link in the clipboard", [this] { box->setText(QGuiApplication::clipboard()->text().trimmed()); go(); }));
        col->addLayout(row);

        filterRow = new QHBoxLayout;
        filterRow->setSpacing(4);
        filterRow->addStretch(1);
        statusLabel = label("", "dim");
        filterRow->addWidget(statusLabel);
        moreBtn = button("MORE ↓", "load the next page (scrolling down does it too)", [this] { loadMore(); });
        moreBtn->setVisible(false);
        filterRow->addWidget(moreBtn);
        viewBtn = button("▦ GRID", "thumbnails or a compact list", [this] { toggleView(); }, true);
        viewBtn->setChecked(state.value("search_grid").toBool(true));
        filterRow->addWidget(viewBtn);
        col->addLayout(filterRow);
        rebuildFilters();

        auto* split = new QSplitter(Qt::Horizontal);
        auto* left = new QWidget;
        auto* ll = new QVBoxLayout(left);
        ll->setContentsMargins(0, 0, 0, 0);
        ll->addWidget(section("RESULTS  //  click to play · right-click for more"));
        stack = new QStackedWidget;
        results = new QTreeWidget;
        results->setRootIsDecorated(false);
        results->setUniformRowHeights(true);
        results->setHeaderLabels({"SRC", "TITLE", "WHO", "TIME"});
        QHeaderView* h = results->header();
        h->setSectionResizeMode(0, QHeaderView::ResizeToContents);
        h->setSectionResizeMode(1, QHeaderView::Stretch);
        h->setSectionResizeMode(2, QHeaderView::Interactive);
        h->setSectionResizeMode(3, QHeaderView::ResizeToContents);
        h->setStretchLastSection(false);
        results->setColumnWidth(2, 190);
        connect(results, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* it) { activateItem(it->data(0, ROLE_KEY).toMap()); });
        connect(results, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem* it) { activateItem(it->data(0, ROLE_KEY).toMap()); });
        results->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(results, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
            if (auto* it = results->itemAt(pos)) menuFor(it->data(0, ROLE_KEY).toMap(), results->viewport()->mapToGlobal(pos));
        });
        grid = new Grid("web", 256, 144, "▶");
        grid->setSelectionMode(QAbstractItemView::SingleSelection);
        grid->opened = [this](QListWidgetItem* it) { activateItem(it->data(ROLE_KEY).toMap()); };
        grid->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(grid, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
            if (auto* it = grid->itemAt(pos)) menuFor(it->data(ROLE_KEY).toMap(), grid->viewport()->mapToGlobal(pos));
        });
        stack->addWidget(grid);
        stack->addWidget(results);
        empty = label("", "dim");
        empty->setAlignment(Qt::AlignCenter);
        empty->setWordWrap(true);
        empty->setText("Nothing searched yet.\n\n"
                       "A title looks in your library and on YouTube, PeerTube and the Internet Archive:\n"
                       "blade runner  ·  lofi mix  ·  amen break\n\n"
                       "A link or a path plays straight away:\n"
                       "https://…  ·  ~/Videos/file.mkv\n\n"
                       "PASTE plays what is on the clipboard. What you played comes back on the right.");
        stack->addWidget(empty);
        for (QAbstractScrollArea* w : {static_cast<QAbstractScrollArea*>(grid), static_cast<QAbstractScrollArea*>(results)})
            connect(w->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int v) { onScroll(v); });
        stack->setCurrentWidget(empty);
        viewBtn->setText(viewBtn->isChecked() ? "▦ GRID" : "☰ LIST");
        ll->addWidget(stack);
        auto* right = new QWidget;
        auto* rl = new QVBoxLayout(right);
        rl->setContentsMargins(0, 0, 0, 0);
        rl->addWidget(section("RECENT"));
        recent = new QListWidget;
        recent->setObjectName("list");
        connect(recent, &QListWidget::itemClicked, this, [this](QListWidgetItem* it) { this->win->openTarget(it->data(ROLE_KEY).toMap().value("url").toString()); });
        recent->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(recent, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) { recentMenu(pos); });
        rl->addWidget(recent);
        split->addWidget(left);
        split->addWidget(right);
        split->setSizes({820, 280});
        col->addWidget(split, 1);
        foundListeners.push_back([this](int t, const QStringList& paths) { onLocal(t, paths); });
        fillRecent();
    }
    void showEvent(QShowEvent* e) override { LibraryPage::showEvent(e); if (box->text().isEmpty()) box->setFocus(); }

    // ---------------------------------------------------------- the box
    void go() {
        QString t = box->text().trimmed();
        if (t.isEmpty()) return;
        if (isUrl(t) || t.startsWith("/") || t.startsWith("~") || t.startsWith("./")) playBox();
        else runSearch();
    }
    void playBox(bool append = false) {
        QString t = box->text().trimmed();
        if (t.isEmpty()) return;
        QString target = isUrl(t) ? t : expandUser(t);
        if (!isUrl(t) && !QFileInfo::exists(target)) { win->status("no such file: " + target); return; }
        if (append) { player.load({target}, 0, true); win->status("queued"); return; }
        win->openTarget(target);
        win->addRecent({{"kind", "url"}, {"url", target}, {"title", isUrl(target) ? target : nameOf(target)}});
    }

    // ---------------------------------------------------------- search
    void runSearch() {
        QString q = box->text().trimmed();
        if (q.isEmpty()) return;
        queryText = q;
        items.clear();
        localItems.clear();
        seen.clear();
        page = 0;
        exhausted = false;
        fill();
        statusLabel->setText("searching…");
        // own library first: instant, no network
        localToken = ++findToken;
        pool->start(new FindJob(localToken, roots("video") + roots("music"), VIDEO_EXT + AUDIO_EXT, q));
        fetch(0);
    }
    // one page of web results; the sources themselves know how to skip
    void fetch(int offset) {
        if (search) search->abort();
        loading = true;
        moreBtn->setEnabled(false);
        search = new vidsearch::Search(nam, queryText, cfgInt("search_limit", 25), offset, cfgString("search_sources", vidsearch::DEFAULT_SOURCES),
                                       [this](const QJsonObject& data) { onWeb(data); });
        search->start();
    }
    void loadMore() {
        if (loading || exhausted || queryText.isEmpty()) return;
        page++;
        statusLabel->setText(QString("loading more… (page %1)").arg(page + 1));
        fetch(page * cfgInt("search_limit", 25));
    }
    void onScroll(int value) {
        auto* area = qobject_cast<QAbstractScrollArea*>(stack->currentWidget());
        if (!area) return;
        QScrollBar* bar = area->verticalScrollBar();
        if (bar->maximum() > 0 && value >= bar->maximum() - 240) loadMore();
    }
    void onLocal(int token, const QStringList& paths) {
        if (token != localToken) return;
        localItems.clear();
        for (int i = 0; i < paths.size() && i < 40; i++)
            localItems << QVariantMap{{"source", "LOCAL"}, {"title", nameOf(paths[i])}, {"subtitle", tilde(parentOf(paths[i]))},
                                      {"duration", ""}, {"url", paths[i]}, {"kind", "play"}};
        fill();
    }
    void onWeb(const QJsonObject& data) {
        loading = false;
        moreBtn->setEnabled(true);
        QList<QVariantMap> fresh;
        for (auto x : data.value("items").toArray()) {
            QVariantMap r = x.toObject().toVariantMap();
            QString url = r.value("url").toString();
            if (url.isEmpty() || seen.contains(url)) continue;
            seen.insert(url);
            fresh << r;
        }
        items += fresh;
        QJsonObject errors = data.value("errors").toObject();
        if (fresh.isEmpty() && data.value("offset").toInt() > 0) exhausted = true;
        moreBtn->setVisible(!exhausted && !queryText.isEmpty());
        fill();
        int n = items.size() + localItems.size();
        statusLabel->setText(QString("%1 results").arg(n) + (exhausted ? "" : "  ·  scroll for more") +
                             (errors.isEmpty() ? "" : "  ·  " + errors.keys().join(", ") + " unavailable"));
        if (!errors.isEmpty()) fprintf(stderr, "gloam: vidsearch errors: %s\n", QJsonDocument(errors).toJson(QJsonDocument::Compact).constData());
    }
    void toggleView() {
        bool g = viewBtn->isChecked();
        state["search_grid"] = g;
        viewBtn->setText(g ? "▦ GRID" : "☰ LIST");
        stack->setCurrentIndex(g ? 0 : 1);
        fill();
    }
    void setFilter(const QString& name) {
        filterSrc = name;
        for (auto& [k, b] : filterButtons) b->setChecked(k == name);
        fill();
    }
    // one button per source that actually returned something
    void rebuildFilters() {
        QStringList names{"ALL"};
        for (auto& r : localItems + items) {
            QString s = r.value("source").toString();
            if (!s.isEmpty() && !names.contains(s)) names << s;
        }
        QStringList now;
        for (auto& [k, b] : filterButtons) now << k;
        if (now == names) return;
        for (auto& [k, b] : filterButtons) { filterRow->removeWidget(b); b->deleteLater(); }
        filterButtons.clear();
        for (int i = 0; i < names.size(); i++) {
            QString name = names[i];
            auto* b = button(name, "show only: " + name.toLower(), [this, name] { setFilter(name); }, true, "mode");
            b->setChecked(name == filterSrc);
            filterButtons.append({name, b});
            filterRow->insertWidget(i, b);
        }
        if (!names.contains(filterSrc)) setFilter("ALL");
    }
    QList<QVariantMap> rows() const {
        QList<QVariantMap> out;
        for (auto& r : localItems + items) if (filterSrc == "ALL" || r.value("source") == filterSrc) out << r;
        return out;
    }
    void fill() {
        rebuildFilters();
        QList<QVariantMap> rs = rows();
        if (stack->currentWidget() == empty && (!rs.isEmpty() || !items.isEmpty() || !localItems.isEmpty()))
            stack->setCurrentIndex(viewBtn->isChecked() ? 0 : 1);
        int keepList = results->verticalScrollBar()->value(), keepGrid = grid->verticalScrollBar()->value();
        results->clear();
        QList<Entry> entries;
        for (auto& r : rs) {
            auto* it = new QTreeWidgetItem(QStringList{r.value("source").toString(), r.value("title").toString(), r.value("subtitle").toString(), r.value("duration").toString()});
            it->setData(0, ROLE_KEY, r);
            it->setToolTip(1, r.value("url").toString() + "\n" + r.value("subtitle").toString());
            it->setTextAlignment(3, Qt::AlignRight);
            results->addTopLevelItem(it);
            QString d = r.value("duration").toString();
            QString sub = vidsearch::joinDot({r.value("source").toString(), d.isEmpty() ? r.value("subtitle").toString() : d});
            QString thumb = r.value("thumb").toString();
            if (thumb.isEmpty() && r.value("source") == "LOCAL") thumb = r.value("url").toString();
            entries << Entry{thumb, false, r.value("title").toString() + "\n" + sub, r};
        }
        grid->populate(entries);
        results->verticalScrollBar()->setValue(keepList);
        grid->verticalScrollBar()->setValue(keepGrid);
        if (rs.isEmpty() && (!items.isEmpty() || !localItems.isEmpty())) statusLabel->setText("nothing in this source");
    }
    void activateItem(const QVariantMap& r) {
        if (r.isEmpty()) return;
        QString url = r.value("url").toString();
        if (r.value("kind") == "open") { openInBrowser(url); return; }
        win->status("opening " + r.value("title").toString() + " …");
        win->openTarget(url);
        if (isUrl(url)) {
            QString title = r.value("title").toString();
            win->addRecent({{"kind", "url"}, {"url", url}, {"title", title.isEmpty() ? url : title}});
        }
    }
    void openInBrowser(const QString& url) {
        QString shell = QFileInfo(SELF).dir().filePath("../scripts/app.sh");
        if (QFileInfo::exists(shell)) QProcess::startDetached("sh", {QDir::cleanPath(shell), "dragnet", "--open", url});
        else if (QFileInfo::exists("/usr/share/revish/scripts/app.sh")) QProcess::startDetached("sh", {"/usr/share/revish/scripts/app.sh", "dragnet", "--open", url});
        else openExternally(url);
        win->status("opened in the browser");
    }
    void menuFor(const QVariantMap& r, const QPoint& gpos) {
        if (r.isEmpty()) return;
        QString url = r.value("url").toString();
        QMenu m(this);
        if (r.value("kind") == "play") {
            m.addAction("PLAY", this, [this, r] { activateItem(r); });
            m.addAction("QUEUE", this, [this, url] { player.load({url}, 0, true); win->status("queued"); });
        }
        m.addAction("OPEN IN BROWSER", this, [this, url] { openInBrowser(url); });
        m.addAction("COPY LINK", this, [url] { QGuiApplication::clipboard()->setText(url); });
        if (r.value("source") == "LOCAL") m.addAction("SHOW IN FOLDER", this, [url] { openExternally(parentOf(url)); });
        m.exec(gpos);
    }

    // ---------------------------------------------------------- recent
    void fillRecent() {
        recent->clear();
        for (auto x : state.value("recent").toArray()) {
            QVariantMap r = x.toObject().toVariantMap();
            if (r.value("kind") != "url" || r.value("url").toString().isEmpty()) continue;
            auto* it = new QListWidgetItem("↗ " + r.value("title", r.value("url")).toString());
            it->setData(ROLE_KEY, r);
            it->setToolTip(r.value("url").toString());
            recent->addItem(it);
        }
    }
    void recentMenu(const QPoint& pos) {
        QListWidgetItem* it = recent->itemAt(pos);
        if (!it) return;
        QVariantMap r = it->data(ROLE_KEY).toMap();
        QMenu m(this);
        m.addAction("PLAY", this, [this, r] { win->openTarget(r.value("url").toString()); });
        m.addAction("COPY LINK", this, [r] { QGuiApplication::clipboard()->setText(r.value("url").toString()); });
        m.addAction("FORGET", this, [this, r] {
            QJsonArray kept;
            for (auto x : state.value("recent").toArray()) if (x.toObject().toVariantMap() != r) kept.append(x);
            state["recent"] = kept;
            fillRecent();
        });
        m.exec(recent->viewport()->mapToGlobal(pos));
    }
};

class PlayerPage : public QWidget {
public:
    Host* win;
    bool seeking = false;
    VideoWidget* video;
    QListWidget* queue;
    QWidget* controls;
    QLabel *pos, *dur, *title;
    QSlider *slider, *vol;
    QToolButton *playB, *subB, *audB, *spdB, *loopB, *muteB;
    QTimer* hideTimer;

    explicit PlayerPage(Host* win) : win(win) {
        setFocusPolicy(Qt::StrongFocus);
        auto* col = new QVBoxLayout(this);
        col->setContentsMargins(0, 0, 0, 0);
        col->setSpacing(0);
        auto* body = new QHBoxLayout;
        body->setSpacing(0);
        video = new VideoWidget;
        video->onPoke = [this] { poke(); };
        video->onDouble = [this] { this->win->toggleFullscreen(); };
        video->onFocus = [this] { setFocus(); };
        body->addWidget(video, 1);
        queue = new QListWidget;
        queue->setObjectName("list");
        queue->setFixedWidth(280);
        queue->hide();
        connect(queue, &QListWidget::itemActivated, this, [this](QListWidgetItem* it) { player.setInt("playlist-pos", queue->row(it)); });
        body->addWidget(queue);
        col->addLayout(body, 1);

        controls = new QWidget;
        controls->setObjectName("controls");
        auto* cl = new QVBoxLayout(controls);
        cl->setContentsMargins(8, 4, 8, 4);
        cl->setSpacing(2);
        auto* srow = new QHBoxLayout;
        pos = label("0:00", "dim");
        slider = new QSlider(Qt::Horizontal);
        slider->setRange(0, 10000);
        slider->setFocusPolicy(Qt::NoFocus);
        connect(slider, &QSlider::sliderPressed, this, [this] { seeking = true; });
        connect(slider, &QSlider::sliderReleased, this, [this] { seekRelease(); });
        connect(slider, &QSlider::sliderMoved, this, [this](int v) { double d = player.num("duration"); pos->setText(d ? fmtTime(v / 10000.0 * d) : "0:00"); });
        dur = label("0:00", "dim");
        srow->addWidget(pos);
        srow->addWidget(slider, 1);
        srow->addWidget(dur);
        cl->addLayout(srow);
        auto* brow = new QHBoxLayout;
        brow->setSpacing(2);
        brow->addWidget(button("⏮", "previous  P", [this] { prev(); }));
        brow->addWidget(button("⏪", "back 10 s  ←", [] { player.cmd({"seek", "-10"}); }));
        playB = button("⏯", "play / pause  Space", [] { player.cmd({"cycle", "pause"}); });
        brow->addWidget(playB);
        brow->addWidget(button("⏩", "forward 10 s  →", [] { player.cmd({"seek", "10"}); }));
        brow->addWidget(button("⏭", "next  N", [this] { next(); }));
        title = label("", "dim");
        title->setMinimumWidth(80);
        brow->addWidget(title, 1);
        subB = button("SUB —", "cycle subtitles  S", [] { player.cmd({"cycle", "sub"}); });
        audB = button("AUD —", "cycle audio track  A", [] { player.cmd({"cycle", "audio"}); });
        spdB = button("1.00×", "speed  [ ]  (click resets)", [] { player.setDouble("speed", 1.0); });
        loopB = button("LOOP", "loop this file  L", [] { player.cmd({"cycle-values", "loop-file", "inf", "no"}); }, true);
        for (auto* b : {subB, audB, spdB, loopB}) brow->addWidget(b);
        muteB = button("VOL", "mute  M", [] { player.cmd({"cycle", "mute"}); });
        brow->addWidget(muteB);
        vol = new QSlider(Qt::Horizontal);
        vol->setRange(0, 130);
        vol->setFixedWidth(110);
        vol->setFocusPolicy(Qt::NoFocus);
        connect(vol, &QSlider::sliderMoved, this, [](int v) { player.setDouble("volume", double(v)); });
        brow->addWidget(vol);
        brow->addWidget(button("≡", "queue", [this] { queue->setVisible(!queue->isVisible()); }));
        brow->addWidget(button("⛶", "fullscreen  F", [this] { this->win->toggleFullscreen(); }));
        brow->addWidget(button("▼ MINI", "back to the library, keep playing  Tab", [this] { this->win->showLibrary(); }));
        brow->addWidget(button("■ STOP", "stop and go back  Esc", [this] { stop(); }));
        cl->addLayout(brow);
        col->addWidget(controls);

        hideTimer = new QTimer(this);
        hideTimer->setSingleShot(true);
        hideTimer->setInterval(2200);
        connect(hideTimer, &QTimer::timeout, this, [this] { autohide(); });
        player.changed.push_back([this](const QString& n, const QVariant& v) { onProp(n, v); });
        QTimer::singleShot(0, this, [this] { for (auto it = player.p.begin(); it != player.p.end(); ++it) onProp(it.key(), it.value()); });
    }
    void onProp(const QString& name, const QVariant& v) {
        if (name == "time-pos") {
            if (!seeking) {
                pos->setText(fmtTime(v.toDouble()));
                double d = player.num("duration");
                slider->setValue(d ? int(v.toDouble() / d * 10000) : 0);
            }
        } else if (name == "duration") dur->setText(truthy(v) ? fmtTime(v.toDouble()) : "live");
        else if (name == "pause") playB->setText(truthy(v) ? "▶" : "❚❚");
        else if (name == "media-title") title->setText(v.toString());
        else if (name == "volume" || name == "mute") {
            if (!vol->isSliderDown()) vol->setValue(int(player.num("volume", 100)));
            muteB->setText(player.flag("mute") ? "MUTE" : "VOL");
        } else if (name == "speed") spdB->setText(QString::number(truthy(v) ? v.toDouble() : 1.0, 'f', 2) + "×");
        else if (name == "loop-file") loopB->setChecked(v.isValid() && !v.isNull() && !(v.typeId() == QMetaType::Bool && !v.toBool()) && v.toString() != "no");
        else if (name == "track-list" || name == "sid" || name == "aid") tracksLabel();
        else if (name == "playlist") {
            queue->clear();
            for (const QVariant& x : v.toList()) {
                QVariantMap e = x.toMap();
                QString t = e.value("title").toString();
                if (t.isEmpty()) t = nameOf(e.value("filename").toString());
                queue->addItem((truthy(e.value("current")) ? "▶ " : "  ") + t);
            }
        } else if (name == "paused-for-cache" && truthy(v)) win->status("buffering…");
    }
    void tracksLabel() {
        QVariantList tl = player.get("track-list").toList();
        auto lab = [&](const QString& kind, const QString& prefix) {
            QVariantMap cur;
            int n = 0;
            for (const QVariant& x : tl) {
                QVariantMap t = x.toMap();
                if (t.value("type") != kind) continue;
                n++;
                if (cur.isEmpty() && truthy(t.value("selected"))) cur = t;
            }
            if (cur.isEmpty()) return prefix + (n ? " —" : " ·");
            QString name = cur.value("lang").toString();
            if (name.isEmpty()) name = cur.value("title").toString();
            if (name.isEmpty()) name = cur.value("id").toString();
            return prefix + " " + name.left(10);
        };
        subB->setText(lab("sub", "SUB"));
        audB->setText(lab("audio", "AUD"));
    }
    void seekRelease() {
        double d = player.num("duration");
        if (d) player.cmd({"seek", QString::number(slider->value() / 10000.0 * d, 'f', 3), "absolute"});
        seeking = false;
    }
    void next() { if (player.num("playlist-pos") + 1 < player.num("playlist-count")) player.cmd({"playlist-next"}); }
    void prev() {
        if (player.num("time-pos") > 5) player.cmd({"seek", "0", "absolute"});
        else if (player.num("playlist-pos") > 0) player.cmd({"playlist-prev"});
    }
    void stop() {
        player.stop();
        if (win->full()) win->toggleFullscreen();
        win->showLibrary();
    }
    void poke() {
        if (!win->full()) return;
        controls->show();
        video->unsetCursor();
        hideTimer->start();
    }
    void autohide() {
        if (win->full() && !controls->underMouse()) {
            controls->hide();
            video->setCursor(Qt::BlankCursor);
        }
    }
    void keyPressEvent(QKeyEvent* e) override {
        int k = e->key();
        bool shift = e->modifiers() & Qt::ShiftModifier;
        if (k == Qt::Key_Space) player.cmd({"cycle", "pause"});
        else if (k == Qt::Key_Right) player.cmd({"seek", shift ? "30" : "5"});
        else if (k == Qt::Key_Left) player.cmd({"seek", shift ? "-30" : "-5"});
        else if (k == Qt::Key_Up) player.cmd({"add", "volume", "5"});
        else if (k == Qt::Key_Down) player.cmd({"add", "volume", "-5"});
        else if (k == Qt::Key_N) next();
        else if (k == Qt::Key_P) prev();
        else if (k == Qt::Key_S) player.cmd({"cycle", "sub"});
        else if (k == Qt::Key_A) player.cmd({"cycle", "audio"});
        else if (k == Qt::Key_M) player.cmd({"cycle", "mute"});
        else if (k == Qt::Key_L) player.cmd({"cycle-values", "loop-file", "inf", "no"});
        else if (k == Qt::Key_BracketLeft) player.cmd({"multiply", "speed", QString::number(1 / 1.1, 'g', 17)});
        else if (k == Qt::Key_BracketRight) player.cmd({"multiply", "speed", "1.1"});
        else if (k == Qt::Key_Backspace) player.setDouble("speed", 1.0);
        else if (k == Qt::Key_F || k == Qt::Key_Return || k == Qt::Key_Enter) win->toggleFullscreen();
        else if (k == Qt::Key_Tab) win->showLibrary();
        else if (k >= Qt::Key_0 && k <= Qt::Key_9 && !shift) {
            double d = player.num("duration");
            if (d) player.cmd({"seek", QString::number((k - Qt::Key_0) / 10.0 * d, 'f', 3), "absolute"});
        } else { QWidget::keyPressEvent(e); return; }
        poke();
        e->accept();
    }
    bool event(QEvent* e) override {
        if (e->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(e)->key() == Qt::Key_Tab) { keyPressEvent(static_cast<QKeyEvent*>(e)); return true; }
        return QWidget::event(e);
    }
};

class Canvas : public QWidget {
public:
    QPixmap pm;
    double zoom = 0;                                          // 0 = fit (never upscaled)
    QPointF pan{0, 0};
    bool dragging = false;
    QPointF dragFrom, panFrom;
    std::function<void()> onInfo;
    std::function<void(int)> onStep;

    Canvas() {
        setMouseTracking(true);
        setFocusPolicy(Qt::StrongFocus);
    }
    void setPixmap(const QPixmap& p, bool keep = false) {
        pm = p;
        if (!keep) { zoom = 0; pan = {0, 0}; }
        update();
        if (onInfo) onInfo();
    }
    double fit() const {
        if (pm.isNull()) return 1.0;
        return std::min({double(width()) / pm.width(), double(height()) / pm.height(), 1.0});
    }
    double scale() const { return zoom ? zoom : fit(); }
    void setZoom(double z, std::optional<QPointF> anchor = std::nullopt) {
        double old = scale();
        z = std::max(0.02, std::min(40.0, z));
        QPointF c(width() / 2.0, height() / 2.0);
        QPointF a = (anchor ? *anchor : c) - c;
        QPointF img = (a - pan) / old;
        pan = a - img * z;
        zoom = z;
        update();
        if (onInfo) onInfo();
    }
    void reset() { zoom = 0; pan = {0, 0}; update(); if (onInfo) onInfo(); }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(), QColor(T.bg));
        if (pm.isNull()) {
            p.setPen(QColor(T.fgFaint));
            p.drawText(rect(), Qt::AlignCenter, "-- no image --");
            return;
        }
        double s = scale(), w = pm.width() * s, h = pm.height() * s;
        double x = width() / 2.0 - w / 2 + pan.x(), y = height() / 2.0 - h / 2 + pan.y();
        p.setRenderHint(QPainter::SmoothPixmapTransform, s < 3);
        p.drawPixmap(QRectF(x, y, w, h), pm, QRectF(pm.rect()));
    }
    void wheelEvent(QWheelEvent* e) override { setZoom(scale() * std::pow(1.18, e->angleDelta().y() / 120.0), e->position()); }
    void mousePressEvent(QMouseEvent* e) override {
        setFocus();
        if (e->button() == Qt::LeftButton) { dragging = true; dragFrom = e->position(); panFrom = pan; setCursor(Qt::ClosedHandCursor); }
        else if (e->button() == Qt::BackButton && onStep) onStep(-1);
        else if (e->button() == Qt::ForwardButton && onStep) onStep(1);
    }
    void mouseMoveEvent(QMouseEvent* e) override { if (dragging) { pan = panFrom + (e->position() - dragFrom); update(); } }
    void mouseReleaseEvent(QMouseEvent*) override { dragging = false; unsetCursor(); }
    void mouseDoubleClickEvent(QMouseEvent* e) override { if (!zoom) setZoom(1.0, e->position()); else reset(); }
    void resizeEvent(QResizeEvent* e) override { QWidget::resizeEvent(e); if (onInfo) onInfo(); }
};

class ImageView : public QWidget {
public:
    Host* win;
    QStringList files;
    int i = 0, rot = 0;
    QMovie* movie = nullptr;
    QSize size;
    QPixmap base;
    Canvas* canvas;
    QWidget* bar;
    QLabel *name, *meta;
    QToolButton* slideB;
    QTimer* timer;

    explicit ImageView(Host* win) : win(win) {
        auto* col = new QVBoxLayout(this);
        col->setContentsMargins(0, 0, 0, 0);
        col->setSpacing(0);
        canvas = new Canvas;
        canvas->onInfo = [this] { info(); };
        canvas->onStep = [this](int d) { step(d); };
        canvas->installEventFilter(this);
        col->addWidget(canvas, 1);
        bar = new QWidget;
        bar->setObjectName("controls");
        auto* bl = new QHBoxLayout(bar);
        bl->setContentsMargins(8, 4, 8, 4);
        bl->setSpacing(2);
        bl->addWidget(button("‹", "previous  ←", [this] { step(-1); }));
        bl->addWidget(button("›", "next  →", [this] { step(1); }));
        name = label("");
        bl->addWidget(name, 1);
        meta = label("", "dim");
        bl->addWidget(meta);
        bl->addWidget(button("FIT", "fit  F", [this] { canvas->reset(); }));
        bl->addWidget(button("1:1", "real size  1", [this] { canvas->setZoom(1.0); }));
        bl->addWidget(button("⟲", "rotate left  Shift+R", [this] { rotate(-90); }));
        bl->addWidget(button("⟳", "rotate right  R", [this] { rotate(90); }));
        slideB = button("SLIDE", "slideshow  S", [this] { toggleSlide(); }, true);
        bl->addWidget(slideB);
        bl->addWidget(button("⎘ COPY", "copy the image  Ctrl+C", [this] { copy(); }));
        bl->addWidget(button("⛶", "fullscreen  F11", [this] { this->win->toggleFullscreen(); }));
        bl->addWidget(button("■ BACK", "back to the grid  Esc", [this] { this->win->showLibrary(); }));
        col->addWidget(bar);
        timer = new QTimer(this);
        timer->setInterval(std::max(1, cfgInt("slideshow_seconds", 5)) * 1000);
        connect(timer, &QTimer::timeout, this, [this] { step(1, true); });
    }
    void open(const QStringList& list, int at, bool slideshow = false) {
        files = list, i = at;
        load();
        slideB->setChecked(slideshow);
        toggleSlide();
        canvas->setFocus();
    }
    void load() {
        if (movie) { movie->stop(); movie->deleteLater(); movie = nullptr; }
        if (files.isEmpty()) { canvas->setPixmap({}); return; }
        QString path = files[i];
        rot = 0;
        QImageReader probe(path);
        if (probe.supportsAnimation() && probe.imageCount() != 1) {
            auto* mv = new QMovie(path, {}, this);
            movie = mv;
            connect(mv, &QMovie::frameChanged, this, [this, mv] { canvas->setPixmap(transformed(mv->currentPixmap()), true); });
            mv->start();
            QPixmap first = mv->currentPixmap();
            size = first.size();
            canvas->setPixmap(first);
        } else {
            QImageReader r(path);
            r.setAutoTransform(true);
            QImage img = r.read();
            if (img.isNull()) win->status("cannot open " + nameOf(path) + ": " + r.errorString());
            size = img.size();
            base = QPixmap::fromImage(img);
            canvas->setPixmap(base);
        }
        info();
    }
    QPixmap transformed(const QPixmap& pm) const { return rot ? pm.transformed(QTransform().rotate(rot), Qt::SmoothTransformation) : pm; }
    void rotate(int deg) {
        rot = ((rot + deg) % 360 + 360) % 360;
        if (!movie && !base.isNull()) canvas->setPixmap(transformed(base));
    }
    void step(int d, bool wrap = false) {
        if (files.isEmpty()) return;
        int j = i + d;
        if (wrap) j = ((j % files.size()) + files.size()) % files.size();
        if (j >= 0 && j < files.size()) { i = j; load(); }
    }
    void toggleSlide() { if (slideB->isChecked()) timer->start(); else timer->stop(); }
    void copy() {
        if (canvas->pm.isNull()) return;
        QGuiApplication::clipboard()->setPixmap(canvas->pm);
        win->status("image copied");
    }
    void info() {
        if (files.isEmpty()) return;
        QString path = files[i];
        name->setText(nameOf(path));
        double bytes = QFileInfo(path).size();
        QString human = bytes > 1e6 ? QString::number(bytes / 1e6, 'f', 1) + " MB" : QString::number(bytes / 1e3, 'f', 0) + " kB";
        meta->setText(QString("%1/%2 · %3×%4 · %5 · %6%").arg(i + 1).arg(files.size()).arg(size.width()).arg(size.height()).arg(human).arg(int(canvas->scale() * 100)));
    }
    bool eventFilter(QObject* obj, QEvent* e) override {
        if (e->type() != QEvent::KeyPress) return QWidget::eventFilter(obj, e);
        auto* ke = static_cast<QKeyEvent*>(e);
        int k = ke->key();
        bool shift = ke->modifiers() & Qt::ShiftModifier;
        if (k == Qt::Key_Right || k == Qt::Key_PageDown || k == Qt::Key_Space) step(1);
        else if (k == Qt::Key_Left || k == Qt::Key_PageUp || k == Qt::Key_Backspace) step(-1);
        else if (k == Qt::Key_Home) { i = 0; load(); }
        else if (k == Qt::Key_End) { i = std::max<int>(0, files.size() - 1); load(); }
        else if (k == Qt::Key_F) canvas->reset();
        else if (k == Qt::Key_1) canvas->setZoom(1.0);
        else if (k == Qt::Key_Plus || k == Qt::Key_Equal) canvas->setZoom(canvas->scale() * 1.25);
        else if (k == Qt::Key_Minus) canvas->setZoom(canvas->scale() / 1.25);
        else if (k == Qt::Key_R) rotate(shift ? -90 : 90);
        else if (k == Qt::Key_S) { slideB->setChecked(!slideB->isChecked()); toggleSlide(); }
        else if (k == Qt::Key_C && (ke->modifiers() & Qt::ControlModifier)) copy();
        else if (k == Qt::Key_Return || k == Qt::Key_Enter) win->toggleFullscreen();
        else return false;
        return true;
    }
};

class NowBar : public QWidget {
public:
    QProgressBar* progress;
    QToolButton* playB;
    QLabel *title, *time;

    explicit NowBar(Host* win) {
        setObjectName("nowbar");
        auto* col = new QVBoxLayout(this);
        col->setContentsMargins(0, 0, 0, 0);
        col->setSpacing(0);
        progress = new QProgressBar;
        progress->setTextVisible(false);
        progress->setRange(0, 1000);
        col->addWidget(progress);
        auto* row = new QHBoxLayout;
        row->setContentsMargins(6, 2, 6, 2);
        row->setSpacing(2);
        row->addWidget(button("⏮", "previous", [win] { win->prev(); }));
        playB = button("❚❚", "play / pause", [] { player.cmd({"cycle", "pause"}); });
        row->addWidget(playB);
        row->addWidget(button("⏭", "next", [win] { win->next(); }));
        title = label("");
        row->addWidget(title, 1);
        time = label("", "dim");
        row->addWidget(time);
        row->addWidget(button("▲ OPEN", "open the player", [win] { win->showPlayer(); }));
        row->addWidget(button("■", "stop", [] { player.stop(); }));
        col->addLayout(row);
        player.changed.push_back([this](const QString& n, const QVariant& v) { onProp(n, v); });
        QTimer::singleShot(0, this, [this] { for (auto it = player.p.begin(); it != player.p.end(); ++it) onProp(it.key(), it.value()); });
    }
    void onProp(const QString& name, const QVariant& v) {
        if (name == "pause") playB->setText(truthy(v) ? "▶" : "❚❚");
        else if (name == "media-title") title->setText(v.toString());
        else if (name == "time-pos") {
            double d = player.num("duration");
            time->setText(fmtTime(v.toDouble()) + " / " + fmtTime(player.get("duration")));
            progress->setValue(d ? int(v.toDouble() / d * 1000) : 0);
        }
    }
};

// ================================================================== the window
class Window : public QMainWindow, public Host {
public:
    static constexpr int EDGE = 6;
    inline static const QList<QPair<QString, QString>> MODES = {{"video", "VIDEO"}, {"music", "MUSIC"}, {"images", "IMAGES"}, {"stream", "SEARCH"}};
    bool wasMaximized = false;
    QString mode;
    QWidget *head, *foot;
    QButtonGroup* group;
    QMap<QString, QToolButton*> modeButtons;
    QLineEdit* filter;
    QTimer *filterTimer, *statusTimer;
    QStackedWidget *stage, *library;
    FolderBrowser *videoPage, *imagePage;
    MusicPage* musicPage;
    StreamPage* streamPage;
    QMap<QString, LibraryPage*> pages;
    PlayerPage* playerPage;
    ImageView* imageView;
    NowBar* nowbar;
    QLabel* statusLabel;

    explicit Window(QNetworkAccessManager* nam) {
        setWindowTitle("GLOAM");
        setWindowFlag(Qt::FramelessWindowHint, true);
        setMinimumSize(640, 420);
        auto* frame = new QWidget;
        frame->setObjectName("frame");
        setCentralWidget(frame);
        auto* col = new QVBoxLayout(frame);
        col->setContentsMargins(1, 1, 1, 1);
        col->setSpacing(0);

        head = new QWidget;
        head->setObjectName("bar");
        head->installEventFilter(this);
        auto* hl = new QHBoxLayout(head);
        hl->setContentsMargins(6, 4, 6, 4);
        hl->setSpacing(4);
        QLabel* t = label("// GLOAM", "title");
        t->installEventFilter(this);
        hl->addWidget(t);
        hl->addSpacing(8);
        group = new QButtonGroup(this);
        group->setExclusive(true);
        for (int i = 0; i < MODES.size(); i++) {
            QString key = MODES[i].first, text = MODES[i].second;
            auto* b = button(text, QString("%1  Ctrl+%2").arg(text.toLower()).arg(i + 1), [this, key] { setMode(key); }, true, "mode");
            group->addButton(b);
            modeButtons[key] = b;
            hl->addWidget(b);
        }
        hl->addStretch(1);
        filter = new QLineEdit;
        filter->setPlaceholderText("filter   ^F");
        filter->setFixedWidth(260);
        hl->addWidget(filter);
        hl->addWidget(button("—", "hide  Esc", [this] { hide(); }));
        col->addWidget(head);
        filterTimer = new QTimer(this);
        filterTimer->setSingleShot(true);
        filterTimer->setInterval(280);
        connect(filterTimer, &QTimer::timeout, this, [this] { if (auto* p = pages.value(mode)) p->filter(filter->text()); });
        connect(filter, &QLineEdit::textChanged, this, [this] { filterTimer->start(); });

        stage = new QStackedWidget;
        library = new QStackedWidget;
        videoPage = new FolderBrowser(this, "video");
        musicPage = new MusicPage(this);
        imagePage = new FolderBrowser(this, "image");
        streamPage = new StreamPage(this, nam);
        pages = {{"video", videoPage}, {"music", musicPage}, {"images", imagePage}, {"stream", streamPage}};
        for (LibraryPage* p : {static_cast<LibraryPage*>(videoPage), static_cast<LibraryPage*>(musicPage), static_cast<LibraryPage*>(imagePage),
                               static_cast<LibraryPage*>(streamPage)})
            library->addWidget(p);
        playerPage = new PlayerPage(this);
        imageView = new ImageView(this);
        stage->addWidget(library);
        stage->addWidget(playerPage);
        stage->addWidget(imageView);
        col->addWidget(stage, 1);

        nowbar = new NowBar(this);
        nowbar->hide();
        col->addWidget(nowbar);

        foot = new QWidget;
        foot->setObjectName("bar");
        auto* fl = new QHBoxLayout(foot);
        fl->setContentsMargins(6, 2, 2, 2);
        statusLabel = label("", "status");
        fl->addWidget(statusLabel, 1);
        statusTimer = new QTimer(this);
        statusTimer->setSingleShot(true);
        statusTimer->setInterval(6000);
        connect(statusTimer, &QTimer::timeout, this, [this] { statusLabel->clear(); });
        if (!player.mpv) status(player.error);
        fl->addWidget(new QSizeGrip(foot), 0, Qt::AlignBottom | Qt::AlignRight);
        col->addWidget(foot);

        frame->setMouseTracking(true);
        frame->installEventFilter(this);
        shortcuts();
        player.changed.push_back([this](const QString& n, const QVariant& v) { onProp(n, v); });
        player.ended.push_back([this](const QString& reason) { if (reason == "error") status("mpv could not play that (see ~/.config/gloam/gloam.log)"); });
        QScreen* s = screen() ? screen() : QGuiApplication::primaryScreen();
        QRect room = s ? s->availableGeometry() : QRect(0, 0, 1920, 1080);
        resize(std::max(640, std::min(state.value("w").toInt(1180), room.width() - 32)), std::max(420, std::min(state.value("h").toInt(760), room.height() - 32)));
        setMode(state.value("mode").toString("video"));
        videoPage->refresh();
        imagePage->refresh();
        if (state.contains("volume")) player.setDouble("volume", state.value("volume").toDouble());
    }

    // -------- basics
    void status(const QString& text) override { statusLabel->setText(text); statusTimer->start(); }
    bool full() const override { return isFullScreen(); }
    QLineEdit* filterBox() const override { return filter; }
    void next() override { playerPage->next(); }
    void prev() override { playerPage->prev(); }
    template <class F> void sc(const QString& key, F fn) { connect(new QShortcut(QKeySequence(key), this), &QShortcut::activated, this, fn); }
    void shortcuts() {
        for (int i = 0; i < MODES.size(); i++) { QString key = MODES[i].first; sc(QString("Ctrl+%1").arg(i + 1), [this, key] { setMode(key); }); }
        sc("Ctrl+F", [this] { showLibrary(); filter->setFocus(); filter->selectAll(); });
        sc("F11", [this] { toggleFullscreen(); });
        sc("Escape", [this] { escape(); });
        sc("Ctrl+L", [this] { setMode("stream"); streamPage->box->setFocus(); streamPage->box->selectAll(); });
    }
    void setMode(QString key) {
        if (!pages.contains(key)) key = "video";
        mode = key;
        modeButtons[key]->setChecked(true);
        library->setCurrentWidget(pages[key]);
        filter->setVisible(key != "stream");
        {
            QSignalBlocker block(filter);
            filter->setText(pages[key]->filterText());
        }
        showLibrary();
    }
    void showLibrary() override {
        if (isFullScreen()) toggleFullscreen();
        imageView->timer->stop();
        stage->setCurrentWidget(library);
        updateNowbar();
        if (mode == "video") videoPage->grid->setFocus();
        else if (mode == "images") imagePage->grid->setFocus();
    }
    void showPlayer() override {
        if (isFullScreen() && stage->currentWidget() != playerPage) toggleFullscreen();
        stage->setCurrentWidget(playerPage);
        updateNowbar();
        playerPage->setFocus();
    }
    void updateNowbar() { nowbar->setVisible(player.active() && stage->currentWidget() == library && !isFullScreen()); }
    void escape() {
        if (isFullScreen()) toggleFullscreen();
        else if (stage->currentWidget() == playerPage) playerPage->stop();
        else if (stage->currentWidget() == imageView) showLibrary();
        else if (filter->hasFocus() && !filter->text().isEmpty()) filter->clear();
        else if (focusWidget() == streamPage->box) focusWidget()->clearFocus();
        else hide();
    }
    void toggleFullscreen() override {
        bool full = !isFullScreen();
        bool immersive = stage->currentWidget() != library;
        for (QWidget* w : {head, foot}) w->setVisible(!(full && immersive));
        playerPage->controls->setVisible(true);
        imageView->bar->setVisible(!full);
        if (full) {
            wasMaximized = isMaximized();
            showFullScreen();
            playerPage->poke();
        } else {
            if (wasMaximized) showMaximized(); else showNormal();
            playerPage->video->unsetCursor();
        }
        updateNowbar();
    }

    // -------- opening things
    void playVideos(const QStringList& files, int i, bool resume = true) override {
        if (mode != "video" && mode != "stream") {
            mode = "video";
            modeButtons["video"]->setChecked(true);
            library->setCurrentWidget(videoPage);
        }
        if (!resume) {
            player.set("resume-playback", "no");
            QTimer::singleShot(3000, this, [] { player.set("resume-playback", truthy(cfg.value("resume")) ? "yes" : "no"); });
        }
        if (player.load(files, i)) showPlayer();
    }
    void playAudio(const QStringList& files, int i) override {
        if (player.load(files, i, false, "", "", {}, false)) {
            status(QString("playing %1 tracks").arg(files.size()));
            updateNowbar();
        }
    }
    void viewImages(const QStringList& files, int i, bool slideshow = false) override {
        if (isFullScreen()) toggleFullscreen();
        mode = "images";
        modeButtons["images"]->setChecked(true);
        library->setCurrentWidget(imagePage);
        stage->setCurrentWidget(imageView);
        imageView->open(files, i, slideshow);
        updateNowbar();
    }
    void playStream(const QString& url, const QString& title = "", const QString& referrer = "", const QStringList& subs = {}) {
        if (player.load({url}, 0, false, title, referrer, subs)) {
            status("opening " + (title.isEmpty() ? url : title) + " …");
            showPlayer();
        }
    }
    void openTarget(const QString& target) override {
        QString t = target.trimmed();
        if (t.isEmpty()) return;
        if (isUrl(t) && !t.startsWith("file://")) { playStream(t); return; }
        QString p = expandUser(t.startsWith("file://") ? t.mid(7) : t);
        p = QFileInfo(p).filePath();
        QString k = kindOf(p);
        if (QFileInfo(p).isDir()) {
            QSet<QString> kinds;
            for (const QString& n : QDir(p).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System)) kinds.insert(kindOf(n));
            FolderBrowser* page = kinds.contains("image") && !kinds.contains("video") ? imagePage : videoPage;
            setMode(page == imagePage ? "images" : "video");
            page->go(p);
        } else if (k == "video") playVideos({p}, 0);
        else if (k == "audio") playAudio({p}, 0);
        else if (k == "image") {
            QDir d(parentOf(p));
            QStringList all;
            for (const QString& n : d.entryList(QDir::Files | QDir::Hidden | QDir::System)) if (kindOf(n) == "image") all << d.filePath(n);
            all = imagePage->sorted(all);
            viewImages(all, std::max<int>(0, all.indexOf(p)));
        } else status("cannot open " + t);
    }
    void addRecent(const QVariantMap& entry) override {
        QJsonArray rec{QJsonObject::fromVariantMap(entry)};
        for (auto x : state.value("recent").toArray()) {
            QJsonObject r = x.toObject();
            if (r.value("kind").toString() == entry.value("kind").toString() && r.value("url").toString() == entry.value("url").toString()) continue;
            if (rec.size() < 30) rec.append(r);
        }
        state["recent"] = rec;
        streamPage->fillRecent();
        saveState();
    }

    // -------- player events
    void onProp(const QString& name, const QVariant& v) {
        if (name == "idle-active") {
            updateNowbar();
            if (truthy(v) && stage->currentWidget() == playerPage) QTimer::singleShot(400, this, [this] { backIfIdle(); });
        } else if (name == "media-title" && truthy(v)) setWindowTitle(v.toString() + " — GLOAM");
        else if (name == "volume" && v.isValid() && !v.isNull()) state["volume"] = v.toDouble();
    }
    void backIfIdle() {
        if (player.active() || stage->currentWidget() != playerPage) return;
        if (isFullScreen()) toggleFullscreen();
        showLibrary();
        setWindowTitle("GLOAM");
    }

    // -------- window chrome (as DRAGNET's)
    Qt::Edges edgesAt(const QPoint& global) const {
        QPoint p = mapFromGlobal(global);
        Qt::Edges e;
        if (p.x() <= EDGE) e |= Qt::LeftEdge;
        if (p.x() >= width() - EDGE) e |= Qt::RightEdge;
        if (p.y() <= EDGE) e |= Qt::TopEdge;
        if (p.y() >= height() - EDGE) e |= Qt::BottomEdge;
        return e;
    }
    bool eventFilter(QObject* obj, QEvent* ev) override {
        auto t = ev->type();
        bool chrome = obj == head || qobject_cast<QLabel*>(obj);
        if (t == QEvent::MouseButtonPress && static_cast<QMouseEvent*>(ev)->button() == Qt::LeftButton && !isFullScreen()) {
            Qt::Edges edges = edgesAt(static_cast<QMouseEvent*>(ev)->globalPosition().toPoint());
            if (edges) { windowHandle()->startSystemResize(edges); return true; }
            if (chrome) { windowHandle()->startSystemMove(); return true; }
        } else if (t == QEvent::MouseButtonDblClick && chrome) {
            if (isMaximized()) showNormal(); else showMaximized();
            return true;
        } else if (t == QEvent::MouseMove && !isFullScreen()) {
            Qt::Edges e = edgesAt(static_cast<QMouseEvent*>(ev)->globalPosition().toPoint());
            if (e == (Qt::TopEdge | Qt::LeftEdge) || e == (Qt::BottomEdge | Qt::RightEdge)) setCursor(Qt::SizeFDiagCursor);
            else if (e == (Qt::TopEdge | Qt::RightEdge) || e == (Qt::BottomEdge | Qt::LeftEdge)) setCursor(Qt::SizeBDiagCursor);
            else if (e == Qt::LeftEdge || e == Qt::RightEdge) setCursor(Qt::SizeHorCursor);
            else if (e == Qt::TopEdge || e == Qt::BottomEdge) setCursor(Qt::SizeVerCursor);
            else unsetCursor();
        }
        return QMainWindow::eventFilter(obj, ev);
    }
    void hideEvent(QHideEvent* e) override {
        if (player.active() && player.hasVideo() && !player.flag("pause")) player.setFlag("pause", true);
        saveState();
        QMainWindow::hideEvent(e);
    }
    void closeEvent(QCloseEvent* e) override { e->ignore(); hide(); }
    void present() { show(); raise(); activateWindow(); }
    void saveState() {
        if (!isFullScreen() && !isMaximized()) { state["w"] = width(); state["h"] = height(); }
        state["mode"] = mode;
        state["cwd_video"] = videoPage->cwd;
        state["cwd_image"] = imagePage->cwd;
        writeText(STATE, QJsonDocument(state).toJson(QJsonDocument::Indented));
    }
};

// ================================================================== the command line without a window
static int vidsearchMain(const QStringList& args) {
    int argc = 1;
    char name[] = "revish-gloam";
    char* argv[] = {name, nullptr};
    QCoreApplication app(argc, argv);
    QNetworkAccessManager nam;
    if (args.first() == "--vidsearch-check") {
        QJsonObject out{{"yt-dlp", !QStandardPaths::findExecutable("yt-dlp").isEmpty()}, {"mpv", !QStandardPaths::findExecutable("mpv").isEmpty()}};
        int left = vidsearch::SOURCES.size();
        for (const QString& s : vidsearch::SOURCES) {
            auto* search = new vidsearch::Search(&nam, "test", 1, 0, s, [&, s](const QJsonObject& r) {
                QJsonObject errors = r.value("errors").toObject();
                out[s] = errors.contains(s) ? QJsonValue(errors.value(s).toString().left(120)) : QJsonValue(true);
                if (--left == 0) app.quit();
            });
            search->start();
        }
        app.exec();
        printf("%s", QJsonDocument(out).toJson(QJsonDocument::Indented).constData());
        return 0;
    }
    int limit = 25, offset = 0;
    QString sources = vidsearch::DEFAULT_SOURCES;
    QStringList words;
    for (int i = 1; i < args.size(); i++) {
        if (args[i] == "--limit" && i + 1 < args.size()) limit = args[++i].toInt();
        else if (args[i] == "--offset" && i + 1 < args.size()) offset = args[++i].toInt();
        else if (args[i] == "--sources" && i + 1 < args.size()) sources = args[++i];
        else words << args[i];
    }
    QString q = words.join(" ").trimmed();
    if (q.isEmpty()) { printf("{\"query\": \"\", \"items\": [], \"errors\": {}}\n"); return 0; }
    QJsonObject result;
    auto* search = new vidsearch::Search(&nam, q, limit, offset, sources, [&](const QJsonObject& r) { result = r; app.quit(); });
    search->start();
    app.exec();
    printf("%s\n", QJsonDocument(result).toJson(QJsonDocument::Compact).constData());
    return 0;
}

// ================================================================== main
static void initPaths() {
    QString rt = qEnvironmentVariable("XDG_RUNTIME_DIR");
    RUNTIME = rt.isEmpty() ? QString("/tmp/gloam-%1").arg(getuid()) : rt;
    SOCKET = RUNTIME + "/gloam.sock";
    CONFIG_DIR = envDir("XDG_CONFIG_HOME", home() + "/.config") + "/" + APP;
    CACHE_DIR = envDir("XDG_CACHE_HOME", home() + "/.cache") + "/" + APP;
    CONFIG = CONFIG_DIR + "/config.json";
    STATE = CONFIG_DIR + "/state.json";
    THUMBS = CACHE_DIR + "/thumbs";
    MUSIC_DB = CACHE_DIR + "/music.json";
}

int main(int argc, char** argv) {
    QStringList args;
    for (int i = 1; i < argc; i++) args << QString::fromLocal8Bit(argv[i]);
    initPaths();
    if (!args.isEmpty() && (args.first() == "--vidsearch" || args.first() == "--vidsearch-check")) return vidsearchMain(args);
    if (!args.isEmpty() && args.first() == "--debug-roots" && args.size() > 1) {      // the copied-account repair, for the tests
        printf("%s\n", QJsonDocument(portableRoots(QJsonDocument::fromJson(args[1].toUtf8()).object())).toJson(QJsonDocument::Compact).constData());
        return 0;
    }
    if (!args.isEmpty() && args.first() == "--debug-theme") {                         // the apps' look (apptheme.hpp), for the tests
        if (args.size() == 4 && args[1] == "mix") printf("%s\n", qPrintable(apptheme::mix(args[2], args[3].section(',', 0, 0), args[3].section(',', 1).toDouble())));
        else if (args.size() == 4 && args[1] == "rgba") printf("%s\n", qPrintable(apptheme::rgba(args[2], args[3].toDouble())));
        else printf("%s\n", QJsonDocument(apptheme::json(apptheme::load())).toJson(QJsonDocument::Compact).constData());
        return 0;
    }
    if (!args.isEmpty() && args.first() == "--debug-tags") {                          // what the music library reads from files
        av_log_set_level(AV_LOG_QUIET);
        QJsonArray out;
        std::vector<Track> ts;
        for (int i = 1; i < args.size(); i++) ts.push_back(readTags(args[i]));
        groupCompilations(ts);
        for (auto& t : ts) { QJsonObject o = t.json(); o.remove("m"); out.append(o); }
        printf("%s\n", QJsonDocument(out).toJson(QJsonDocument::Indented).constData());
        return 0;
    }
    if (sendToRunning(args.isEmpty() ? QStringList{"--show"} : args)) return 0;
    if (!args.isEmpty() && (args.first() == "--hide" || args.first() == "--quit")) return 0;
    migrateOldDirs();

    // started from the shell nobody sees stderr: keep the last run's output in ~/.config/gloam/gloam.log
    if (!isatty(2)) {
        QDir().mkpath(CONFIG_DIR);
        if (FILE* log = fopen(QFile::encodeName(CONFIG_DIR + "/gloam.log").constData(), "w")) {
            setvbuf(log, nullptr, _IOLBF, 0);
            dup2(fileno(log), 2);
            dup2(fileno(log), 1);
        }
    }
    fprintf(stderr, "gloam: start [%s]\n", qPrintable(args.join(", ")));
    av_log_set_level(AV_LOG_QUIET);

    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QString gl = qEnvironmentVariable("GLOAM_GL");                 // e.g. 3.3.core
    if (!gl.isEmpty()) {
        QStringList parts = gl.split('.');
        if (parts.size() == 3) {
            QSurfaceFormat f;
            f.setVersion(parts[0].toInt(), parts[1].toInt());
            f.setProfile(parts[2] == "core" ? QSurfaceFormat::CoreProfile : QSurfaceFormat::CompatibilityProfile);
            QSurfaceFormat::setDefaultFormat(f);
        }
    }
    int one = 1;
    QApplication app(one, argv);
    app.setApplicationName(APP);
    app.setDesktopFileName(APP);                              // the Wayland app id: compositor rules, the dock's filter
    setlocale(LC_NUMERIC, "C");                               // libmpv refuses to start otherwise
    SELF = QCoreApplication::applicationFilePath();
    SELF_MTIME = mtimeNs(SELF);
    hub = new QObject(&app);
    pool = new QThreadPool(&app);
    pool->setMaxThreadCount(std::max(2, std::min(4, QThread::idealThreadCount())));

    for (const QString& d : {RUNTIME, CONFIG_DIR, THUMBS}) QDir().mkpath(d);
    T = apptheme::load();
    cfg = loadConfig();
    state = QJsonDocument::fromJson(readText(STATE).toUtf8()).object();
    app.setStyleSheet(sheet());
    player.start();
    fprintf(stderr, "gloam: mpv %s\n", player.mpv ? "ready" : qPrintable(player.error));

    QNetworkAccessManager nam;
    Window win(&nam);

    // the desktop's look changed: the window, the video's backdrop and the drawn thumbnails follow it
    apptheme::watch(&win, [&app](const apptheme::Theme& theme) {
        T = theme;
        app.setStyleSheet(sheet());
        iconCache.clear();
        player.set("background-color", T.bg);
        for (QWidget* w : QApplication::allWidgets()) w->update();
    });

    // ================================================================== single instance
    QLocalServer server;
    QLocalServer::removeServer(SOCKET);
    if (!server.listen(SOCKET)) fprintf(stderr, "gloam: cannot listen on %s: %s\n", qPrintable(SOCKET), qPrintable(server.errorString()));

    auto shutdown = [&] {
        win.saveState();
        player.savePosition();
        win.playerPage->video->release();
        if (player.mpv) { mpv_terminate_destroy(player.mpv); player.mpv = nullptr; }
        server.close();
    };
    bool shutDown = false;
    // a newer revish-gloam was built or installed: restart into it when nothing is playing
    auto restartIfUpdated = [&](const QStringList& cmd) {
        qint64 now = mtimeNs(SELF);
        if (now < 0 || now == SELF_MTIME || player.active()) return false;
        fprintf(stderr, "gloam: program updated on disk, restarting\n");
        shutdown();
        shutDown = true;
        QList<QByteArray> keep{QFile::encodeName(SELF)};
        for (const QString& a : cmd) if (a != "--toggle") keep << a.toLocal8Bit();
        std::vector<char*> av;
        for (auto& k : keep) av.push_back(k.data());
        av.push_back(nullptr);
        execv(av[0], av.data());
        return false;
    };
    auto handle = [&](QStringList cmd) {
        if (cmd.isEmpty()) cmd = {"--show"};
        QString head = cmd.first();
        static const QStringList restartable = {"--show", "--toggle", "--open", "--tab", "--search"};
        if (restartable.contains(head) && !win.isVisible() && restartIfUpdated(cmd)) return;
        if (head == "--hide") win.hide();
        else if (head == "--quit") app.quit();
        else if (head == "--toggle") { if (win.isVisible() && win.isActiveWindow()) win.hide(); else win.present(); }
        else if (head == "--open" && cmd.size() > 1) { win.present(); win.openTarget(cmd.mid(1).join(" ")); }
        else if (head == "--search") {
            win.setMode("stream");
            win.present();
            QString q = cmd.mid(1).join(" ").trimmed();
            win.streamPage->box->setText(q);
            if (!q.isEmpty()) win.streamPage->runSearch(); else win.streamPage->box->setFocus();
        } else if (head == "--tab" && cmd.size() > 1) {
            static const QMap<QString, QString> tabs = {{"images", "images"}, {"image", "images"}, {"pictures", "images"}, {"music", "music"},
                                                        {"stream", "stream"}, {"link", "stream"}};
            win.setMode(tabs.value(cmd[1], "video"));
            win.present();
        } else win.present();
    };
    QObject::connect(&server, &QLocalServer::newConnection, &win, [&] {
        QLocalSocket* c = server.nextPendingConnection();
        auto buf = std::make_shared<QByteArray>();
        auto fired = std::make_shared<bool>(false);
        auto read = [c, buf, fired, handle] {
            buf->append(c->readAll());
            QJsonParseError err;
            QJsonDocument d = QJsonDocument::fromJson(*buf, &err);
            if (err.error != QJsonParseError::NoError || *fired) return;   // not complete yet
            *fired = true;
            QStringList cmd;
            for (auto v : d.array()) cmd << v.toString();
            handle(cmd);
        };
        QObject::connect(c, &QLocalSocket::readyRead, c, read);
        QObject::connect(c, &QLocalSocket::disconnected, c, [c, read, buf, fired] {
            read();
            if (!*fired && !buf->isEmpty()) fprintf(stderr, "gloam: bad request\n");
            *fired = true;
            c->deleteLater();
        });
        QTimer::singleShot(0, c, read);
    });
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &app, [&] { if (!shutDown) { shutDown = true; shutdown(); } });
    app.setQuitOnLastWindowClosed(false);

    handle(args);
    fprintf(stderr, "gloam: window ready\n");
    if (!qEnvironmentVariableIsEmpty("GLOAM_SELFTEST")) QTimer::singleShot(qEnvironmentVariableIntValue("GLOAM_SELFTEST"), &app, &QApplication::quit);
    int code = app.exec();
    pool->waitForDone(3000);
    return code;
}
