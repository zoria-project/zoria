// zoria-cart — CART's helpers (services/Cart.qml, ROADMAP 180 and Open work 7.7), one small program, Qt Core and D-Bus
// only, no window. It replaces CART's Python (ROADMAP 199); each part prints what the script it replaces printed.
//
//   zoria-cart steam [STEAM_ROOT]           the Steam library: [{ appid, name, last, tall, wide }], most recently played first
//   zoria-cart steam command APPID [OPTS]   how CART starts a game: { argv, gamescope, hint }; nothing is started
//   zoria-cart files pictures|videos|music  the newest pictures / videos ([{ path, name, when, thumb }], 48 at most), or the
//                                           music in folder order ([{ path, name, album, when, thumb }], 500 at most)
//   zoria-cart files search WORDS           [{ path, name, kind, when, thumb }]: names holding all the words, 30 at most
//   zoria-cart thumbs PATH...               a thumbnail for each video, one JSON line as each is done: { path, thumb } or
//                                           { path, fail: true } (the freedesktop cache, large/MD5(URI).png)
//   zoria-cart queue BUS_NAME               an MPRIS player's "up next": { has, current, tracks: [{ id, title, artist, length }] }
//   zoria-cart pad [--guide]                the game controllers' presses as words, one a line (see pad below)
//   zoria-cart mpris                        CART's own music player as an MPRIS player while stdin is open (see mpris below)
//
// The environment the scripts read is read the same: ZORIA_CART_STEAM, ZORIA_CART_GAMESCOPE, ZORIA_CART_STEAM_RUNNING,
// ZORIA_CART_PICTURES / _VIDEOS / _MUSIC, ZORIA_CART_SEARCH_DIRS, ZORIA_CART_THUMBNAILER, ZORIA_CART_PAD_STUB.
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QDBusVirtualObject>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <functional>
#include <linux/input.h>
#include <map>
#include <set>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <unistd.h>

static void out(const QByteArray& line) {
    fwrite(line.constData(), 1, size_t(line.size()), stdout);
    fputc('\n', stdout);
    fflush(stdout);
}
static void outJson(const QJsonValue& v) {
    out(v.isArray() ? QJsonDocument(v.toArray()).toJson(QJsonDocument::Compact) : QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact));
}
static QString env(const char* name) { return qEnvironmentVariable(name); }
static QString home() { return QDir::homePath(); }
static QString readText(const QString& p) {
    QFile f(p);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}
static bool isFile(const QString& p) { return QFileInfo(p).isFile(); }
static bool isDir(const QString& p) { return QFileInfo(p).isDir(); }
static QString expand(QString p) { return p.startsWith("~/") ? home() + p.mid(1) : p == "~" ? home() : p; }
static QString clean(const QString& p) { return QDir::cleanPath(p); }

// the freedesktop thumbnail name: MD5 of the file's URI (file:// and the absolute path, quoted as Python's quote() does)
static QString fileUri(const QString& path) {
    QString abs = QDir::cleanPath(QFileInfo(path).isAbsolute() ? path : QDir::current().absoluteFilePath(path));
    return "file://" + QString::fromLatin1(abs.toUtf8().toPercentEncoding("/"));
}
static QString thumbName(const QString& path) {
    return QString::fromLatin1(QCryptographicHash::hash(fileUri(path).toUtf8(), QCryptographicHash::Md5).toHex()) + ".png";
}
static QString thumbCache() {
    QString c = env("XDG_CACHE_HOME");
    return (c.isEmpty() ? home() + "/.cache" : c) + "/thumbnails";
}
static QString existingThumb(const QString& path, const QString& cache) {
    const QString n = thumbName(path);
    for (const char* size : {"x-large", "large", "normal"})
        if (isFile(cache + "/" + size + "/" + n)) return cache + "/" + size + "/" + n;
    return "";
}

// =============================================================================================================== steam
struct Vdf {
    QString value;
    std::map<QString, Vdf> kids;
    bool dict = false;
    const Vdf& get(const QString& k) const {
        static const Vdf none;
        auto it = kids.find(k);
        return it == kids.end() ? none : it->second;
    }
    QString str(const QString& k) const {
        auto it = kids.find(k);
        return it == kids.end() || it->second.dict ? QString() : it->second.value;
    }
};
// Valve's KeyValues text as nested dicts (keys lower-cased; the last of a repeated key wins), as steam.py read it
static Vdf vdf(const QString& text) {
    static const QRegularExpression token(R"re("((?:[^"\\]|\\.)*)"|([{}]))re");
    Vdf root;
    std::vector<Vdf*> stack;
    Vdf* cur = &root;
    bool haveKey = false;
    QString key;
    auto it = token.globalMatch(text);
    while (it.hasNext()) {
        auto m = it.next();
        const QString brace = m.captured(2);
        if (brace == "{") {
            Vdf& n = cur->kids[haveKey ? key.toLower() : QString()];
            n = Vdf();
            n.dict = true;
            stack.push_back(cur);
            cur = &n;
            haveKey = false;
        } else if (brace == "}") {
            if (!stack.empty()) { cur = stack.back(); stack.pop_back(); } else cur = &root;
            haveKey = false;
        } else if (!haveKey) {
            key = m.captured(1);
            haveKey = true;
        } else {
            Vdf& n = cur->kids[key.toLower()];
            n = Vdf();
            n.value = m.captured(1);
            haveKey = false;
        }
    }
    return root;
}
static bool toInt(const QString& s, qlonglong* v) {          // Python's int(): spaces around, a sign, digits
    bool ok = false;
    qlonglong n = s.trimmed().toLongLong(&ok);
    if (ok) *v = n;
    return ok;
}
static QString steamRoot(const QString& arg) {
    for (QString c : {arg, env("ZORIA_CART_STEAM"), QString("~/.local/share/Steam"), QString("~/.steam/steam"),
                      QString("~/.var/app/com.valvesoftware.Steam/.local/share/Steam")})
        if (!c.isEmpty() && isDir(expand(c) + "/steamapps")) return expand(c);
    return "";
}
static std::map<QString, qlonglong> lastPlayed(const QString& root) {   // appid -> epoch seconds, from every user's localconfig.vdf
    std::map<QString, qlonglong> out;
    QDir users(root + "/userdata");
    for (const QString& u : users.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden, QDir::Name)) {
        const QString f = root + "/userdata/" + u + "/config/localconfig.vdf";
        if (!isFile(f)) continue;
        const Vdf doc = vdf(readText(f));
        const Vdf& apps = doc.get("userlocalconfigstore").get("software").get("valve").get("steam").get("apps");
        for (const auto& [appid, v] : apps.kids) {
            if (!v.dict) continue;
            QString s = v.str("lastplayed");
            qlonglong n = 0;
            if (s.isEmpty()) s = "0";
            if (toInt(s, &n)) out[appid] = std::max(out.count(appid) ? out[appid] : 0, n);
        }
    }
    return out;
}
static QString picture(const QString& cache, const QString& appid, const QStringList& names) {
    const QString d = cache + "/" + appid;
    for (const QString& n : names) {
        if (isFile(d + "/" + n)) return d + "/" + n;
        if (isDir(d)) {
            QStringList hits;
            for (const QString& sub : QDir(d).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
                if (QFileInfo::exists(d + "/" + sub + "/" + n)) hits << d + "/" + sub + "/" + n;
            std::sort(hits.begin(), hits.end());
            if (!hits.isEmpty()) return hits.first();
        }
    }
    for (const QString& n : names) {                     // the older flat cache: 1234_header.jpg
        const int dot = n.lastIndexOf('.');
        const QString flat = cache + "/" + appid + "_" + n.left(dot) + "." + n.mid(dot + 1);
        if (isFile(flat)) return flat;
    }
    return "";
}
static bool steamRunning() {                             // a Steam client up already? (ZORIA_CART_STEAM_RUNNING 0 / 1 decides for the tests)
    const QString force = env("ZORIA_CART_STEAM_RUNNING");
    if (force == "0" || force == "1") return force == "1";
    for (const QString& d : QDir("/proc").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool num = false;
        d.toInt(&num);
        if (!num) continue;
        const QString comm = readText("/proc/" + d + "/comm").trimmed();
        if (comm == "steam" || comm == "steamwebhelper") return true;
    }
    return false;
}
static QString gamescopePath() {                         // ZORIA_CART_GAMESCOPE ("none", or a path not there: as if missing)
    const QString force = env("ZORIA_CART_GAMESCOPE");
    if (!force.isEmpty()) return force != "none" && access(force.toLocal8Bit().constData(), X_OK) == 0 ? force : QString();
    return QStandardPaths::findExecutable("gamescope");
}
static int optInt(const QJsonObject& o, const char* k) {   // int(opts.get(k) or 0)
    QJsonValue v = o.value(k);
    if (v.isDouble()) return int(v.toDouble());
    if (v.isString()) return v.toString().trimmed().toInt();
    if (v.isBool()) return v.toBool() ? 1 : 0;
    return 0;
}
static bool truthy(const QJsonValue& v, bool dflt) {
    if (v.isUndefined()) return dflt;
    if (v.isBool()) return v.toBool();
    if (v.isDouble()) return v.toDouble() != 0;
    if (v.isString()) return !v.toString().isEmpty();
    if (v.isArray()) return !v.toArray().isEmpty();
    if (v.isObject()) return !v.toObject().isEmpty();
    return false;
}
// In gamescope Steam itself starts inside it (-silent: no library window), so the game gets gamescope's output size,
// scaling and frame limit. A Steam already running would start the game outside gamescope, so then it starts as usual.
static QJsonObject steamCommand(const QString& appid, const QJsonObject& opts) {
    const QString url = "steam://rungameid/" + appid;
    const QJsonArray plain{"steam", url};
    if (!truthy(opts.value("gamescope"), false)) return {{"argv", plain}, {"gamescope", false}, {"hint", ""}};
    const QString gs = gamescopePath();
    if (gs.isEmpty())
        return {{"argv", plain}, {"gamescope", false}, {"hint", "gamescope is not installed: the game starts without it (install the gamescope package)"}};
    if (steamRunning())
        return {{"argv", plain}, {"gamescope", false},
                {"hint", "Steam is already running, so it starts the game outside gamescope: quit Steam first, "
                         "or put  gamescope -- %command%  in the game's launch options"}};
    QJsonArray argv{gs};
    const int w = optInt(opts, "width"), h = optInt(opts, "height");
    if (w > 0 && h > 0)
        for (const QString& a : {QString("-W"), QString::number(w), QString("-H"), QString::number(h), QString("-w"), QString::number(w),
                                 QString("-h"), QString::number(h)})
            argv.append(a);
    if (truthy(opts.value("full"), true)) argv.append("-f");
    QString scale = truthy(opts.value("scale"), false) ? (opts.value("scale").isString() ? opts.value("scale").toString() : QString()) : "fit";
    if (scale != "fit" && scale != "stretch" && scale != "integer") scale = "fit";
    argv.append("-S");
    argv.append(scale);
    const int fps = optInt(opts, "fps");
    if (fps > 0) { argv.append("-r"); argv.append(QString::number(fps)); }
    for (const QString& a : {QString("--"), QString("steam"), QString("-silent"), url}) argv.append(a);
    return {{"argv", argv}, {"gamescope", true}, {"hint", ""}};
}
static int steam(const QStringList& a) {
    if (!a.isEmpty() && a[0] == "command") {
        QJsonObject opts;
        if (a.size() > 2) {
            QJsonParseError e;
            QJsonDocument d = QJsonDocument::fromJson(a[2].toUtf8(), &e);
            if (e.error == QJsonParseError::NoError && d.isObject()) opts = d.object();
        }
        outJson(steamCommand(a.size() > 1 ? a[1] : QString(), opts));
        return 0;
    }
    const QString root = steamRoot(a.isEmpty() ? QString() : a[0]);
    if (root.isEmpty()) { out("[]"); return 0; }
    QStringList folders{clean(root)};
    const Vdf libDoc = vdf(readText(root + "/steamapps/libraryfolders.vdf"));
    const Vdf& lib = libDoc.get("libraryfolders");
    std::vector<std::pair<QString, const Vdf*>> entries;                // in file order, as Python's dict kept them
    {
        // std::map orders the keys; the library folders' own keys are "0", "1", ...: order them as numbers, then as text
        for (const auto& kv : lib.kids) entries.push_back({kv.first, &kv.second});
        std::stable_sort(entries.begin(), entries.end(), [](const auto& x, const auto& y) {
            bool ax = false, ay = false;
            const long nx = x.first.toLong(&ax), ny = y.first.toLong(&ay);
            if (ax && ay) return nx < ny;
            return ax && !ay;
        });
    }
    for (const auto& [k, v] : entries) {
        if (!v->dict) continue;
        const QString p = v->str("path");
        if (!p.isEmpty() && !folders.contains(clean(p))) folders << clean(p);
    }
    const auto played = lastPlayed(root);
    const QString cache = root + "/appcache/librarycache";
    static const QRegularExpression skip(R"(^(Steamworks Common Redistributables|Steam Linux Runtime.*|Proton.*|Steam ?VR.*)$)",
                                         QRegularExpression::CaseInsensitiveOption);
    struct Game { QString appid, name; qlonglong last; QString tall, wide; };
    std::vector<Game> games;
    std::set<QString> seen;
    for (const QString& folder : folders) {
        QStringList acfs = QDir(folder + "/steamapps").entryList({"appmanifest_*.acf"}, QDir::Files | QDir::Hidden);
        std::sort(acfs.begin(), acfs.end());
        for (const QString& acf : acfs) {
            const Vdf doc = vdf(readText(folder + "/steamapps/" + acf));
            const Vdf& st = doc.get("appstate");
            const QString appid = st.str("appid"), name = st.str("name");
            if (appid.isEmpty() || name.isEmpty() || seen.count(appid) || skip.match(name).hasMatch()) continue;
            seen.insert(appid);
            const qlonglong p = played.count(appid) ? played.at(appid) : 0;
            QString s = st.str("lastplayed");
            if (s.isEmpty()) s = "0";
            qlonglong n = 0;
            const qlonglong last = toInt(s, &n) ? std::max(n, p) : p;
            games.push_back({appid, name, last, picture(cache, appid, {"library_600x900.jpg", "library_capsule.jpg"}),
                             picture(cache, appid, {"header.jpg", "library_hero.jpg"})});
        }
    }
    std::stable_sort(games.begin(), games.end(), [](const Game& x, const Game& y) {
        if (x.last != y.last) return x.last > y.last;
        return x.name.toLower() < y.name.toLower();
    });
    QJsonArray list;
    for (const Game& g : games)
        list.append(QJsonObject{{"appid", g.appid}, {"name", g.name}, {"last", double(g.last)}, {"tall", g.tall}, {"wide", g.wide}});
    outJson(list);
    return 0;
}

// =============================================================================================================== files
struct Kind { const char* envName; const char* xdg; const char* fallback; QStringList exts; };
static const std::map<QString, Kind>& kinds() {
    static const std::map<QString, Kind> k{
        {"pictures", {"ZORIA_CART_PICTURES", "PICTURES", "Pictures", {".jpg", ".jpeg", ".png", ".webp", ".gif", ".bmp"}}},
        {"videos", {"ZORIA_CART_VIDEOS", "VIDEOS", "Videos", {".mkv", ".mp4", ".webm", ".avi", ".mov", ".m4v"}}},
        {"music", {"ZORIA_CART_MUSIC", "MUSIC", "Music", {".mp3", ".flac", ".ogg", ".opus", ".m4a", ".wav", ".aac"}}},
    };
    return k;
}
static QString xdgUserDir(const char* name) {
    QProcess p;
    p.start("xdg-user-dir", {name});
    if (!p.waitForFinished(3000)) { p.kill(); p.waitForFinished(1000); return ""; }
    return QString::fromLocal8Bit(p.readAllStandardOutput()).trimmed();
}
static QString folder(const QString& kind) {
    const Kind& k = kinds().at(kind);
    QString d = env(k.envName);
    if (d.isEmpty()) d = xdgUserDir(k.xdg);
    if (d.isEmpty() || clean(d) == clean(home())) d = home() + "/" + k.fallback;
    return clean(d);
}
static QString suffix(const QString& name) {             // Path.suffix, lower-cased: ".tar.gz" -> ".gz", ".x" for "a.x", "" for ".bashrc"
    const int dot = name.lastIndexOf('.');
    return dot <= 0 || dot == name.size() - 1 ? QString() : name.mid(dot).toLower();
}
static QString stem(const QString& name) {
    const QString s = suffix(name);
    return s.isEmpty() ? name : name.left(name.size() - s.size());
}
static QString kindOf(const QString& name) {
    const QString ext = suffix(name);
    for (const auto& [k, word] : std::vector<std::pair<QString, QString>>{{"pictures", "picture"}, {"videos", "video"}, {"music", "music"}})
        if (kinds().at(k).exts.contains(ext)) return word;
    return "file";
}
// os.walk without following links into folders: `visit(dir, depth, files)` for each folder; returns false to stop
static void walk(const QString& base, int maxDepth, bool sortDirs, const std::function<bool(const QString&, const QStringList&)>& visit) {
    std::function<bool(const QString&, int)> go = [&](const QString& dir, int depth) -> bool {
        QStringList files, dirs;
        for (const QFileInfo& fi : QDir(dir).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDir::NoSort)) {
            if (fi.isDir()) { if (!fi.isSymLink()) dirs << fi.fileName(); }
            else files << fi.fileName();
        }
        if (!visit(dir, files)) return false;
        if (depth >= maxDepth) return true;
        if (sortDirs) std::sort(dirs.begin(), dirs.end());
        for (const QString& d : dirs)
            if (!d.startsWith('.') && !go(dir + "/" + d, depth + 1)) return false;
        return true;
    };
    if (isDir(base)) go(base, 0);
}
static QStringList searchDirs() {
    const QString e = env("ZORIA_CART_SEARCH_DIRS");
    QStringList out;
    if (!e.isEmpty()) {
        for (const QString& d : e.split(':', Qt::SkipEmptyParts)) out << clean(expand(d));
        return out;
    }
    for (const char* k : {"pictures", "videos", "music"}) out << folder(k);
    for (const auto& [xdg, fallback] : std::vector<std::pair<const char*, const char*>>{{"DOCUMENTS", "Documents"}, {"DOWNLOAD", "Downloads"}, {"DESKTOP", "Desktop"}}) {
        const QString d = xdgUserDir(xdg);
        out << (!d.isEmpty() && clean(d) != clean(home()) ? clean(d) : home() + "/" + fallback);
    }
    QStringList uniq;
    for (const QString& d : out)
        if (!uniq.contains(d) && isDir(d)) uniq << d;
    return uniq;
}
static int files(const QStringList& a) {
    const QString kind = a.isEmpty() ? QString() : a[0];
    const QString cache = thumbCache();
    if (kind == "search") {
        // every file whose name holds all the words (no case), four levels down; it stops after 4 s or 50 000 names
        QStringList words = a.mid(1).join(' ').toLower().split(' ', Qt::SkipEmptyParts);
        if (words.isEmpty()) { out("[]"); return 0; }
        QElapsedTimer t0;
        t0.start();
        struct Hit { bool later; double negWhen; QString path; };
        std::vector<Hit> hits;
        std::set<QString> seen;
        qlonglong looked = 0;
        for (const QString& base : searchDirs()) {
            walk(base, 4, true, [&](const QString& dir, const QStringList& names) {
                for (const QString& f : names) {
                    looked++;
                    const QString low = f.toLower();
                    if (f.startsWith('.')) continue;
                    bool all = true;
                    for (const QString& w : words) all = all && low.contains(w);
                    if (!all) continue;
                    const QString p = dir + "/" + f;
                    if (seen.count(p)) continue;
                    seen.insert(p);
                    struct stat sb;
                    if (stat(p.toLocal8Bit().constData(), &sb) == 0)
                        hits.push_back({!low.startsWith(words[0]), -(double(sb.st_mtim.tv_sec) + sb.st_mtim.tv_nsec / 1e9), p});
                }
                return !(looked > 50000 || t0.elapsed() > 4000);
            });
        }
        std::stable_sort(hits.begin(), hits.end(), [](const Hit& x, const Hit& y) {
            return x.later != y.later ? !x.later : x.negWhen < y.negWhen;
        });
        QJsonArray list;
        for (size_t i = 0; i < hits.size() && i < 30; i++) {
            const QString name = QFileInfo(hits[i].path).fileName(), k = kindOf(name);
            list.append(QJsonObject{{"path", hits[i].path}, {"name", name}, {"kind", k}, {"when", double(qlonglong(-hits[i].negWhen))},
                                    {"thumb", k == "picture" ? hits[i].path : k == "video" ? existingThumb(hits[i].path, cache) : QString()}});
        }
        outJson(list);
        return 0;
    }
    if (!kinds().count(kind)) { out("[]"); return 0; }
    const QString base = folder(kind);
    const QStringList exts = kinds().at(kind).exts;
    struct Found { double when; QString path; };
    std::vector<Found> found;
    walk(base, 2, false, [&](const QString& dir, const QStringList& names) {
        for (const QString& f : names) {
            if (f.startsWith('.') || !exts.contains(suffix(f))) continue;
            const QString p = dir + "/" + f;
            struct stat sb;
            if (stat(p.toLocal8Bit().constData(), &sb) == 0) found.push_back({double(sb.st_mtim.tv_sec) + sb.st_mtim.tv_nsec / 1e9, p});
        }
        return true;
    });
    QJsonArray list;
    if (kind == "music") {
        std::stable_sort(found.begin(), found.end(), [](const Found& x, const Found& y) { return x.path.toLower() < y.path.toLower(); });
        for (size_t i = 0; i < found.size() && i < 500; i++) {
            const QFileInfo fi(found[i].path);
            const QString parent = fi.path();
            list.append(QJsonObject{{"path", found[i].path}, {"name", stem(fi.fileName())}, {"album", parent != base ? QFileInfo(parent).fileName() : QString()},
                                    {"when", double(qlonglong(found[i].when))}, {"thumb", ""}});
        }
    } else {
        std::stable_sort(found.begin(), found.end(), [](const Found& x, const Found& y) { return x.when > y.when; });
        for (size_t i = 0; i < found.size() && i < 48; i++)
            list.append(QJsonObject{{"path", found[i].path}, {"name", stem(QFileInfo(found[i].path).fileName())}, {"when", double(qlonglong(found[i].when))},
                                    {"thumb", kind == "videos" ? existingThumb(found[i].path, cache) : QString()}});
    }
    outJson(list);
    return 0;
}

// ============================================================================================================== thumbs
static quint32 crc32(const QByteArray& d) {
    static quint32 table[256];
    static bool made = false;
    if (!made) {
        for (quint32 i = 0; i < 256; i++) {
            quint32 c = i;
            for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        made = true;
    }
    quint32 c = 0xFFFFFFFFu;
    for (unsigned char b : d) c = table[(c ^ b) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}
static QByteArray be32(quint32 v) {
    QByteArray b(4, 0);
    b[0] = char(v >> 24), b[1] = char(v >> 16), b[2] = char(v >> 8), b[3] = char(v);
    return b;
}
static quint32 rd32(const QByteArray& d, int i) {
    return quint32(uchar(d[i])) << 24 | quint32(uchar(d[i + 1])) << 16 | quint32(uchar(d[i + 2])) << 8 | quint32(uchar(d[i + 3]));
}
static QByteArray chunk(const QByteArray& kind, const QByteArray& data) { return be32(quint32(data.size())) + kind + data + be32(crc32(kind + data)); }
static const QByteArray PNG_SIG("\x89PNG\r\n\x1a\n", 8);
// the PNG with our tEXt keys right after IHDR (and any older Thumb:: keys left out)
static bool tagPng(const QByteArray& data, const std::vector<std::pair<QString, QString>>& keys, QByteArray* result) {
    if (data.left(8) != PNG_SIG) return false;
    QByteArray o = data.left(8);
    int i = 8;
    bool done = false;
    while (i + 8 <= data.size()) {
        const quint32 n = rd32(data, i);
        if (qint64(n) + 12 > data.size() - i) return false;                // cut off, or a length that is no length
        const QByteArray kind = data.mid(i + 4, 4), body = data.mid(i + 8, int(n)), whole = data.mid(i, int(12 + n));
        i += int(12 + n);
        if (kind == "tEXt" && body.left(body.indexOf('\0') < 0 ? body.size() : body.indexOf('\0')).startsWith("Thumb::")) continue;
        o += whole;
        if (kind == "IHDR" && !done) {
            done = true;
            for (const auto& [k, v] : keys) {
                QByteArray val;
                for (QChar c : v) val += c.unicode() < 256 ? char(c.unicode()) : '?';
                o += chunk("tEXt", k.toLatin1() + QByteArray(1, '\0') + val);
            }
        }
    }
    *result = o;
    return true;
}
static std::map<QString, QString> textKeys(const QByteArray& data) {
    std::map<QString, QString> keys;
    if (data.left(8) != PNG_SIG) return keys;
    int i = 8;
    while (i + 8 <= data.size()) {
        const quint32 n = rd32(data, i);
        if (qint64(n) + 12 > data.size() - i) break;
        if (data.mid(i + 4, 4) == "tEXt") {
            const QByteArray body = data.mid(i + 8, int(n));
            const int z = body.indexOf('\0');
            keys[QString::fromLatin1(z < 0 ? body : body.left(z))] = QString::fromLatin1(z < 0 ? QByteArray() : body.mid(z + 1));
        }
        i += int(12 + n);
    }
    return keys;
}
static bool run(const QString& prog, const QStringList& args, int ms, QByteArray* stdoutData = nullptr) {
    QProcess p;
    p.setProcessChannelMode(QProcess::SeparateChannels);
    p.start(prog, args);
    if (!p.waitForStarted(5000)) return false;
    if (!p.waitForFinished(ms)) { p.kill(); p.waitForFinished(2000); return false; }
    if (stdoutData) *stdoutData = p.readAllStandardOutput();
    return p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
}
static bool nonEmpty(const QString& p) { QFileInfo fi(p); return fi.isFile() && fi.size() > 0; }
static bool grab(const QString& path, const QString& outPng) {           // one frame of the video, 256 px at most
    const int SIZE = 256;
    if (env("ZORIA_CART_THUMBNAILER") != "ffmpeg" && !QStandardPaths::findExecutable("ffmpegthumbnailer").isEmpty())
        if (run("ffmpegthumbnailer", {"-i", path, "-o", outPng, "-s", QString::number(SIZE), "-c", "png", "-t", "10%"}, 60000) && nonEmpty(outPng))
            return true;
    if (QStandardPaths::findExecutable("ffmpeg").isEmpty()) return false;
    double d = 0;
    if (!QStandardPaths::findExecutable("ffprobe").isEmpty()) {
        QByteArray o;
        if (run("ffprobe", {"-v", "error", "-show_entries", "format=duration", "-of", "default=nw=1:nk=1", path}, 20000, &o)) {
            bool ok = false;
            d = QString::fromLatin1(o).trimmed().toDouble(&ok);
            if (!ok) d = 0;
        }
    }
    QList<double> ats;
    ats << (d > 0 ? std::min(d * 0.1, 30.0) : 3.0) << 0.0;
    for (double at : ats)
        if (run("ffmpeg", {"-loglevel", "error", "-y", "-ss", QString::number(at, 'f', 2), "-i", path, "-frames:v", "1", "-vf",
                           QString("scale=%1:%1:force_original_aspect_ratio=decrease").arg(SIZE), "-f", "image2", "-c:v", "png", outPng}, 60000)
            && nonEmpty(outPng))
            return true;
    return false;
}
static bool writeFile(const QString& target, const QByteArray& data) {   // 0600 in a 0700 folder, whole or not at all
    const QString dir = QFileInfo(target).path();
    QDir().mkpath(dir);
    chmod(dir.toLocal8Bit().constData(), 0700);
    QByteArray tmpl = (dir + "/.cart-XXXXXX").toLocal8Bit();
    const int fd = mkstemp(tmpl.data());
    if (fd < 0) return false;
    bool ok = write(fd, data.constData(), size_t(data.size())) == ssize_t(data.size());
    ok = (fchmod(fd, 0600) == 0) && ok;
    ok = (close(fd) == 0) && ok;
    if (!ok || rename(tmpl.constData(), target.toLocal8Bit().constData()) != 0) { unlink(tmpl.constData()); return false; }
    return true;
}
static QJsonObject makeThumb(const QString& path, const QString& cache) {
    struct stat sb;
    if (stat(path.toLocal8Bit().constData(), &sb) != 0) return {{"path", path}, {"fail", true}};
    const QString mtime = QString::number(qlonglong(sb.st_mtim.tv_sec));
    const QString have = existingThumb(path, cache);
    if (!have.isEmpty()) return {{"path", path}, {"thumb", have}};
    const QString fail = cache + "/fail/zoria-cart/" + thumbName(path);
    if (isFile(fail)) {
        QFile f(fail);
        if (f.open(QIODevice::ReadOnly)) {
            auto keys = textKeys(f.readAll());
            if (keys.count("Thumb::MTime") && keys["Thumb::MTime"] == mtime) return {{"path", path}, {"fail", true}};
        }
    }
    const std::vector<std::pair<QString, QString>> keys{{"Thumb::URI", fileUri(path)}, {"Thumb::MTime", mtime}, {"Software", "zoria CART"}};
    QByteArray tdir = (QDir::tempPath() + "/zoria-thumb-XXXXXX").toLocal8Bit();
    if (mkdtemp(tdir.data())) {
        const QString png = QString::fromLocal8Bit(tdir) + "/t.png";
        QByteArray tagged;
        bool done = false;
        if (grab(path, png)) {
            QFile f(png);
            const QString target = cache + "/large/" + thumbName(path);
            if (f.open(QIODevice::ReadOnly) && tagPng(f.readAll(), keys, &tagged) && writeFile(target, tagged)) done = true;
            if (done) { QDir(QString::fromLocal8Bit(tdir)).removeRecursively(); return {{"path", path}, {"thumb", target}}; }
        }
        QDir(QString::fromLocal8Bit(tdir)).removeRecursively();
    }
    // the spec's record of a failure: a 1x1 PNG with the same keys, so the next look skips this file until it changes
    static const char idat[] = {120, char(156), 99, 96, 96, 96, 96, 0, 0, 0, 5, 0, 1};       // zlib.compress(b"\0" * 5)
    const QByteArray ihdr = be32(1) + be32(1) + QByteArray("\x08\x06\x00\x00\x00", 5);
    const QByteArray blank = PNG_SIG + chunk("IHDR", ihdr) + chunk("IDAT", QByteArray(idat, sizeof idat)) + chunk("IEND", QByteArray());
    QByteArray tagged;
    if (tagPng(blank, keys, &tagged)) writeFile(fail, tagged);
    return {{"path", path}, {"fail", true}};
}
static int thumbs(const QStringList& a) {
    if (nice(10) == -1 && errno) {}
    const QString cache = thumbCache();
    for (const QString& p : a) outJson(makeThumb(p, cache));
    return 0;
}

// =============================================================================================================== queue
static QVariant unwrap(QVariant v) {
    while (v.userType() == qMetaTypeId<QDBusVariant>()) v = v.value<QDBusVariant>().variant();
    return v;
}
static QString asText(const QVariant& in) {
    QVariant v = unwrap(in);
    if (v.userType() == qMetaTypeId<QDBusObjectPath>()) return v.value<QDBusObjectPath>().path();
    if (v.userType() == QMetaType::QStringList) return v.toStringList().join(", ");
    return v.toString();
}
static QVariantMap asMap(const QVariant& in) {
    QVariant v = unwrap(in);
    if (v.userType() == qMetaTypeId<QDBusArgument>()) return qdbus_cast<QVariantMap>(v.value<QDBusArgument>());
    return v.toMap();
}
static int queue(const QStringList& a) {
    QJsonObject o{{"has", false}, {"current", ""}, {"tracks", QJsonArray()}};
    const QString bus = a.isEmpty() ? QString() : a[0];
    QDBusConnection c = QDBusConnection::sessionBus();
    if (bus.isEmpty() || !c.isConnected()) { outJson(o); return 0; }
    const QString path = "/org/mpris/MediaPlayer2", tl = "org.mpris.MediaPlayer2.TrackList";
    auto get = [&](const QString& iface, const QString& prop, bool* ok) -> QVariant {
        QDBusMessage m = QDBusMessage::createMethodCall(bus, path, "org.freedesktop.DBus.Properties", "Get");
        m << iface << prop;
        QDBusMessage r = c.call(m, QDBus::Block, 2000);
        *ok = r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty();
        return *ok ? unwrap(r.arguments().first()) : QVariant();
    };
    bool ok = false;
    const QVariant has = get("org.mpris.MediaPlayer2", "HasTrackList", &ok);
    if (!ok || !has.toBool()) { outJson(o); return 0; }
    const QVariant tracks = get(tl, "Tracks", &ok);
    if (!ok) { outJson(o); return 0; }
    QList<QDBusObjectPath> ids;
    if (tracks.userType() == qMetaTypeId<QDBusArgument>()) ids = qdbus_cast<QList<QDBusObjectPath>>(tracks.value<QDBusArgument>());
    else { outJson(o); return 0; }
    o["has"] = true;
    QList<QVariantMap> rows;
    if (!ids.isEmpty()) {
        QDBusMessage m = QDBusMessage::createMethodCall(bus, path, tl, "GetTracksMetadata");
        m << QVariant::fromValue(ids);
        QDBusMessage r = c.call(m, QDBus::Block, 2000);
        if (r.type() == QDBusMessage::ReplyMessage && !r.arguments().isEmpty() && r.arguments().first().userType() == qMetaTypeId<QDBusArgument>())
            rows = qdbus_cast<QList<QVariantMap>>(r.arguments().first().value<QDBusArgument>());
    }
    const QVariantMap cur = asMap(get("org.mpris.MediaPlayer2.Player", "Metadata", &ok));
    o["current"] = asText(cur.value("mpris:trackid"));
    QJsonArray list;
    for (int i = 0; i < rows.size() && i < 60; i++) {
        const QVariantMap& t = rows[i];
        list.append(QJsonObject{{"id", asText(t.value("mpris:trackid"))}, {"title", asText(t.value("xesam:title"))},
                                {"artist", asText(t.value("xesam:artist"))}, {"length", double(unwrap(t.value("mpris:length")).toLongLong() / 1000000)}});
    }
    o["tracks"] = list;
    outJson(o);
    return 0;
}

// ================================================================================================================= pad
// The game controllers under /dev/input, read only while CART is open (or, --guide, while it is closed: the guide
// button alone, printed as "guide"). One word a press: up down left right (the D-pad, or the left stick past half way;
// repeated while held), accept back x y (by the button's place), prev next, menu select, leave and guidelong (the guide
// button, short and held 0.8 s). Lines for the shell: pad NAME / unpad, hold 1 / hold 0 (something is held: a key that
// arrives meanwhile is Steam's echo of the pad), wake enabled|disabled|blocked|unknown, resumed. Steam's virtual pad is
// read only while no real pad is there; the same word from two pads within 60 ms counts once.
static bool g_guide = false;
static void say(const QString& word) {
    if (g_guide) {
        if (word != "leave") return;
        out("guide");
        return;
    }
    out(word.toUtf8());
}
static double monotonic() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static double bootOffset() {
    timespec b, m;
    if (clock_gettime(CLOCK_BOOTTIME, &b) != 0) return 0;
    clock_gettime(CLOCK_MONOTONIC, &m);
    return (b.tv_sec - m.tv_sec) + (b.tv_nsec - m.tv_nsec) / 1e9;
}
static const double REPEAT_FIRST = 0.42, REPEAT_NEXT = 0.14, GUIDE_LONG = 0.8, SAME_WORD = 0.06;
static QString sysDevice(const QString& path, const QString& sysfs = "/sys") {      // /dev/input/eventN -> its folder under /sys/devices
    return QFileInfo(sysfs + "/class/input/" + QFileInfo(path).fileName() + "/device").canonicalFilePath();
}
static bool isVirtual(const QString& path, const QString& name) {
    return sysDevice(path).contains("/devices/virtual/") || name.toLower().contains("steam virtual");
}
static QString readWakeup(const QString& d) { return readText(d + "/power/wakeup").trimmed(); }
// whether the USB device the pad hangs on may wake the machine: the nearest power/wakeup up the tree; "blocked" when it
// may but the USB host controller above it (a PCI device of class 0x0c03xx) may not
static QString wakeState(const QString& path, const QString& sysfs = "/sys") {
    const QString top = QFileInfo(sysfs).canonicalFilePath() + "/devices";
    QString d = sysDevice(path, sysfs);
    if (d.contains("/bluetooth/")) return "unknown";
    while (d.startsWith(top + "/")) {
        if (isFile(d + "/idVendor") && isFile(d + "/power/wakeup")) {
            QString state = readWakeup(d);
            if (state.isEmpty()) state = "unknown";
            if (state != "enabled") return state;
            QString up = QFileInfo(d).path();
            while (up.startsWith(top + "/")) {
                if (readText(up + "/class").trimmed().startsWith("0x0c03")) return readWakeup(up) == "disabled" ? "blocked" : "enabled";
                up = QFileInfo(up).path();
            }
            return "enabled";
        }
        d = QFileInfo(d).path();
    }
    return "unknown";
}
static bool namedLayout(int vendor, const QString& path) {      // the pad reports X/Y by name (BTN_X = north) rather than by place
    if (vendor == 0x045E || vendor == 0x28DE) return true;        // Microsoft, Valve
    if (path.isEmpty()) return false;
    QString d = sysDevice(path);
    static const QStringList drivers{"xpad", "xone", "hid-steam", "steam", "microsoft"};
    while (d.startsWith("/sys/devices/") && d != "/sys/devices") {
        QFileInfo drv(d + "/driver");
        if (drv.isSymLink() && drivers.contains(QFileInfo(drv.symLinkTarget()).fileName())) return true;
        d = QFileInfo(d).path();
    }
    return false;
}
static std::map<int, QString> buttonMap(bool named) {
    const QString west = named ? "y" : "x", north = named ? "x" : "y";
    return {{BTN_SOUTH, "accept"}, {BTN_EAST, "back"}, {BTN_WEST, west}, {BTN_NORTH, north}, {BTN_TL, "prev"}, {BTN_TR, "next"},
            {BTN_START, "menu"}, {BTN_SELECT, "select"}, {BTN_DPAD_UP, "up"}, {BTN_DPAD_DOWN, "down"}, {BTN_DPAD_LEFT, "left"},
            {BTN_DPAD_RIGHT, "right"}};
}
struct Pad {
    std::function<void(const QString&)> tell;
    std::function<double()> clock;
    std::map<int, QString> map;
    std::map<int, std::pair<int, int>> ranges;
    std::map<QString, double> held;          // direction -> next repeat time
    std::set<int> pressed;                   // buttons down (not the directions)
    bool guideDown = false;
    double guideAt = 0;
    int fd = -1;
    bool isVirtualPad = false;
    bool busy() const { return !held.empty() || !pressed.empty(); }
    double norm(int code, int value) const {
        auto it = ranges.find(code);
        const int lo = it == ranges.end() ? -1 : it->second.first, hi = it == ranges.end() ? 1 : it->second.second;
        return hi == lo ? 0.0 : 2.0 * (value - lo) / double(hi - lo) - 1.0;
    }
    void direction(const QString& name, bool on) {
        if (on && !held.count(name)) { tell(name); held[name] = clock() + REPEAT_FIRST; }
        else if (!on) held.erase(name);
    }
    void event(int type, int code, int value) {
        static const QStringList dirs{"up", "down", "left", "right"};
        if (type == EV_KEY && code == BTN_MODE) {
            if (value == 1) { pressed.insert(code); guideDown = true; guideAt = clock(); }
            else if (value == 0) { pressed.erase(code); if (guideDown) tell("leave"); guideDown = false; }
        } else if (type == EV_KEY && map.count(code)) {
            const QString word = map[code];
            if (dirs.contains(word)) direction(word, value != 0);
            else if (value == 1) { pressed.insert(code); tell(word); }
            else if (value == 0) pressed.erase(code);
        } else if (type == EV_ABS) {
            if (code == ABS_HAT0X) { direction("left", value < 0); direction("right", value > 0); }
            else if (code == ABS_HAT0Y) { direction("up", value < 0); direction("down", value > 0); }
            else if (code == ABS_X || code == ABS_Y) {
                const double v = norm(code, value);
                direction(code == ABS_X ? "left" : "up", v < -0.5);
                direction(code == ABS_X ? "right" : "down", v > 0.5);
            }
        }
    }
    void repeat(double now) {
        for (auto& [name, at] : held)
            if (now >= at) { tell(name); at = now + REPEAT_NEXT; }
        if (guideDown && now - guideAt >= GUIDE_LONG) { guideDown = false; tell("guidelong"); }
    }
};
struct Words {                       // one word for a press however many pads saw it; hold 1 / hold 0 as the pads go busy
    std::function<void(const QString&)> tell;
    std::function<double()> clock;
    QString lastWord, lastSource;
    double lastAt = 0;
    bool busy = false;
    void word(const QString& w, const QString& source) {
        const double now = clock();
        if (w == lastWord && source != lastSource && now - lastAt < SAME_WORD) return;
        lastWord = w, lastAt = now, lastSource = source;
        tell(w);
    }
    void hold(bool b) {
        if (b != busy) { busy = b; tell(b ? "hold 1" : "hold 0"); }
    }
};
static bool testBit(const unsigned long* bits, int n) { return bits[n / (8 * sizeof(long))] >> (n % (8 * sizeof(long))) & 1; }
// The tests' pretend pad (ZORIA_CART_PAD_STUB). How far it has read is kept in FILE.read, so a pad that starts again
// (CART opened again, or the shell reloaded) goes on where the last one stopped; lines older than 5 s are skipped. A
// file that appears anew is read from its start.
static int padStub(const QString& path) {
    const QString mark = path + ".read";
    bool there = false;
    qint64 pos = 0;
    for (;;) {
        QFileInfo fi(path);
        if (fi.exists()) {
            if (!there) {
                there = true;
                bool ok = false;
                pos = readText(mark).trimmed().toLongLong(&ok);
                if (!ok) pos = 0;
                fi.refresh();
                if (pos > fi.size()) pos = 0;
                else if (QDateTime::currentSecsSinceEpoch() - fi.lastModified().toSecsSinceEpoch() > 5) pos = fi.size();
                say("pad Stub Pad");
                say("wake unknown");
            }
            QFile f(path);
            if (f.open(QIODevice::ReadOnly)) {
                f.seek(pos);
                const QByteArray chunk = f.readAll();
                const int done = chunk.lastIndexOf('\n') + 1;                 // whole lines only; a line half written waits
                if (done) {
                    pos += done;
                    QFile m(mark);
                    if (m.open(QIODevice::WriteOnly | QIODevice::Truncate)) m.write(QByteArray::number(pos));
                    for (const QByteArray& line : chunk.left(done).split('\n'))
                        if (!line.trimmed().isEmpty()) say(QString::fromUtf8(line.trimmed()));
                }
            }
        } else if (there) {
            there = false;
            QFile::remove(mark);
            say("unpad");
        }
        usleep(50000);
    }
}
// zoria-cart pad-test: Pad and Words driven from stdin, on a clock of its own (the tests' stand-in for a device):
//   pad named|place   a new pad;   key CODE VALUE / abs CODE VALUE   an event (codes as numbers);   time SECONDS   the clock
//   repeat            Pad.repeat;  busy   prints busy 1|0;   map CODE   the word for a button;   word W SOURCE / hold 1|0   Words
//   virtual PATH NAME   prints virtual 1|0;   wake PATH SYSFS   prints wake STATE for a made-up /sys (tests/test_pad_wake.py)
static int padTest() {
    double now = 100.0;
    auto clock = [&] { return now; };
    auto tell = [](const QString& w) { out(w.toUtf8()); };
    Pad p;
    p.tell = tell, p.clock = clock, p.map = buttonMap(false);
    Words w;
    w.tell = tell, w.clock = clock;
    char buf[512];
    while (fgets(buf, sizeof buf, stdin)) {
        const QStringList f = QString::fromUtf8(buf).trimmed().split(' ', Qt::SkipEmptyParts);
        if (f.isEmpty()) continue;
        if (f[0] == "pad") { p = Pad(); p.tell = tell, p.clock = clock, p.map = buttonMap(f.value(1) == "named"); }
        else if (f[0] == "key" && f.size() == 3) p.event(EV_KEY, f[1].toInt(nullptr, 0), f[2].toInt());
        else if (f[0] == "abs" && f.size() == 3) p.event(EV_ABS, f[1].toInt(nullptr, 0), f[2].toInt());
        else if (f[0] == "time") now = f.value(1).toDouble();
        else if (f[0] == "repeat") p.repeat(now);
        else if (f[0] == "busy") out(p.busy() ? "busy 1" : "busy 0");
        else if (f[0] == "map") out(("map " + p.map[f.value(1).toInt(nullptr, 0)]).toUtf8());
        else if (f[0] == "word") w.word(f.value(1), f.value(2));
        else if (f[0] == "hold") w.hold(f.value(1) == "1");
        else if (f[0] == "virtual") out(isVirtual(f.value(1), f.mid(2).join(' ')) ? "virtual 1" : "virtual 0");
        else if (f[0] == "wake") out(("wake " + wakeState(f.value(1), f.mid(2).join(' '))).toUtf8());
    }
    return 0;
}
static int pad(const QStringList& a) {
    g_guide = a == QStringList{"--guide"};
    if (!env("ZORIA_CART_PAD_STUB").isEmpty()) return padStub(env("ZORIA_CART_PAD_STUB"));
    Words words;
    words.tell = say, words.clock = monotonic;
    std::map<QString, Pad> pads;
    double lastScan = 0, offset = bootOffset();
    bool had = false;
    auto closeAll = [&] { for (auto& kv : pads) if (kv.second.fd >= 0) close(kv.second.fd); pads.clear(); };
    for (;;) {
        double now = monotonic();
        const double off = bootOffset();
        if (std::abs(off - offset) > 2.0) {               // the machine slept: the old handles may be dead, open them all again
            offset = off;
            closeAll();
            lastScan = 0;
            say("resumed");
        }
        if (now - lastScan > 2.0) {
            lastScan = now;
            QStringList devs = QDir("/dev/input").entryList({"event*"}, QDir::System | QDir::Files);
            std::sort(devs.begin(), devs.end());
            for (const QString& n : devs) {
                const QString path = "/dev/input/" + n;
                if (pads.count(path)) continue;
                const int fd = open(path.toLocal8Bit().constData(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
                if (fd < 0) continue;
                unsigned long keys[KEY_MAX / (8 * sizeof(long)) + 1] = {};
                if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys) < 0 || !testBit(keys, BTN_SOUTH)) { close(fd); continue; }
                char name[256] = {};
                ioctl(fd, EVIOCGNAME(sizeof name - 1), name);
                input_id id{};
                ioctl(fd, EVIOCGID, &id);
                const QString path2 = path;
                Pad p;
                p.fd = fd;
                p.clock = monotonic;
                p.tell = [&words, path2](const QString& w) { words.word(w, path2); };
                p.map = buttonMap(namedLayout(id.vendor, path));
                unsigned long absBits[ABS_MAX / (8 * sizeof(long)) + 1] = {};
                if (ioctl(fd, EVIOCGBIT(EV_ABS, sizeof absBits), absBits) >= 0)
                    for (int c = 0; c <= ABS_MAX; c++)
                        if (testBit(absBits, c)) {
                            input_absinfo ai{};
                            if (ioctl(fd, EVIOCGABS(c), &ai) >= 0) p.ranges[c] = {ai.minimum, ai.maximum};
                        }
                const QString nm = QString::fromUtf8(name);
                p.isVirtualPad = isVirtual(path, nm);
                pads[path] = std::move(p);
                bool allVirtual = true;
                for (const auto& kv : pads) allVirtual = allVirtual && kv.second.isVirtualPad;
                if (!pads[path].isVirtualPad || allVirtual) {
                    say("pad " + QString(nm).replace('\n', ' '));
                    say("wake " + wakeState(path));
                }
                had = true;
            }
        }
        bool real = false;
        for (const auto& kv : pads) real = real || !kv.second.isVirtualPad;
        auto live = [&](const Pad& p) { return !(real && p.isVirtualPad); };
        fd_set set;
        FD_ZERO(&set);
        int maxfd = -1;
        for (const auto& kv : pads) { FD_SET(kv.second.fd, &set); maxfd = std::max(maxfd, kv.second.fd); }
        if (maxfd >= 0) {
            timeval tv{0, 50000};
            if (select(maxfd + 1, &set, nullptr, nullptr, &tv) > 0) {
                std::vector<QString> gone;
                for (auto& [path, p] : pads) {
                    if (!FD_ISSET(p.fd, &set)) continue;
                    input_event ev[64];
                    for (;;) {
                        const ssize_t n = read(p.fd, ev, sizeof ev);
                        if (n < 0) { if (errno != EAGAIN && errno != EINTR) gone.push_back(path); break; }   // unplugged
                        if (n == 0) break;
                        for (size_t i = 0; i < size_t(n) / sizeof(input_event); i++)
                            if (live(p)) p.event(ev[i].type, ev[i].code, ev[i].value);
                        if (size_t(n) < sizeof ev) break;
                    }
                }
                for (const QString& g : gone) { close(pads[g].fd); pads.erase(g); }
            }
        }
        now = monotonic();
        bool busy = false;
        for (auto& [path, p] : pads)
            if (live(p)) { p.repeat(now); busy = busy || p.busy(); }
        words.hold(busy);
        if (had && pads.empty()) { had = false; words.hold(false); say("unpad"); }
        if (maxfd < 0) usleep(200000);
    }
}

// =============================================================================================================== mpris
// CART's own music player, seen from outside: org.mpris.MediaPlayer2.zoria_cart.instance<PID> while stdin is open. The
// shell writes one JSON line each time something changes ({title, artist, album, path, length (µs), position (µs),
// status, canNext, canPrevious, seeked}) and reads one word a line for what came over the bus: play pause toggle stop
// next previous raise, seek <µs> (relative), setpos <µs> (absolute), ready NAME (the face is up), nompris (no bus).
class Face : public QDBusVirtualObject {
public:
    QJsonObject state{{"title", ""}, {"artist", ""}, {"album", ""}, {"path", ""}, {"length", 0}, {"position", 0}, {"status", "Stopped"},
                      {"canNext", false}, {"canPrevious", false}};
    double at = monotonic();
    qlonglong num(const char* k) const { return qlonglong(state.value(k).toDouble()); }
    qlonglong position() const {
        qlonglong p = num("position");
        if (state.value("status").toString() == "Playing") p += qlonglong((monotonic() - at) * 1e6);
        const qlonglong n = num("length");
        return std::max(0LL, n > 0 ? std::min(p, n) : p);
    }
    QString trackId() const {
        const QByteArray h = QCryptographicHash::hash(state.value("path").toString().toUtf8(), QCryptographicHash::Md5);
        quint64 v = 0;
        for (int i = 0; i < 8; i++) v = v << 8 | uchar(h[i]);
        return "/org/zoria/cart/track/" + QString::number(v % 1000000000000ULL);
    }
    QVariantMap metadata() const {
        QVariantMap m{{"mpris:trackid", QVariant::fromValue(QDBusObjectPath(trackId()))}, {"xesam:title", state.value("title").toString()}};
        if (!state.value("artist").toString().isEmpty()) m["xesam:artist"] = QStringList{state.value("artist").toString()};
        if (!state.value("album").toString().isEmpty()) m["xesam:album"] = state.value("album").toString();
        if (num("length") > 0) m["mpris:length"] = num("length");
        if (!state.value("path").toString().isEmpty()) m["xesam:url"] = QUrl::fromLocalFile(state.value("path").toString()).toString(QUrl::FullyEncoded);
        return m;
    }
    QVariantMap root() const {
        return {{"CanQuit", false}, {"CanRaise", true}, {"HasTrackList", false}, {"Identity", "CART"}, {"DesktopEntry", ""},
                {"SupportedUriSchemes", QStringList()}, {"SupportedMimeTypes", QStringList()}};
    }
    QVariantMap player(bool withPosition = true) const {
        const bool has = !state.value("path").toString().isEmpty();
        QString st = state.value("status").toString();
        if (st.isEmpty()) st = "Stopped";
        QVariantMap m{{"PlaybackStatus", st}, {"Rate", 1.0}, {"Metadata", metadata()}, {"Volume", 1.0}, {"MinimumRate", 1.0},
                      {"MaximumRate", 1.0}, {"CanGoNext", truthy(state.value("canNext"), false)}, {"CanGoPrevious", truthy(state.value("canPrevious"), false)},
                      {"CanPlay", has}, {"CanPause", has}, {"CanSeek", has && num("length") > 0}, {"CanControl", true}};
        if (withPosition) m["Position"] = position();
        return m;
    }
    static QString fingerprint(const QVariant& v) {           // to tell what changed, whatever the type
        if (v.userType() == qMetaTypeId<QDBusObjectPath>()) return "o:" + v.value<QDBusObjectPath>().path();
        if (v.userType() == QMetaType::QVariantMap) {
            QString s;
            const QVariantMap m = v.toMap();
            for (auto it = m.begin(); it != m.end(); ++it) s += it.key() + "=" + fingerprint(it.value()) + ";";
            return "{" + s + "}";
        }
        if (v.userType() == QMetaType::QStringList) return "[" + v.toStringList().join("\x1f") + "]";
        return QString(v.typeName()) + ":" + v.toString();
    }
    void line(const QByteArray& text) {
        QJsonParseError e;
        const QJsonDocument d = QJsonDocument::fromJson(text, &e);
        if (e.error != QJsonParseError::NoError || !d.isObject()) return;
        const QVariantMap old = player(false);
        QJsonObject n = d.object();
        const bool seeked = truthy(n.value("seeked"), false);
        n.remove("seeked");
        for (auto it = n.begin(); it != n.end(); ++it) state[it.key()] = it.value();
        at = monotonic();
        const QVariantMap now = player(false);
        QVariantMap diff;
        for (auto it = now.begin(); it != now.end(); ++it)
            if (!old.contains(it.key()) || fingerprint(old[it.key()]) != fingerprint(it.value())) diff[it.key()] = it.value();
        if (!diff.isEmpty()) {
            QDBusMessage sig = QDBusMessage::createSignal("/org/mpris/MediaPlayer2", "org.freedesktop.DBus.Properties", "PropertiesChanged");
            sig << QString("org.mpris.MediaPlayer2.Player") << diff << QStringList();
            QDBusConnection::sessionBus().send(sig);
        }
        if (seeked) {
            QDBusMessage sig = QDBusMessage::createSignal("/org/mpris/MediaPlayer2", "org.mpris.MediaPlayer2.Player", "Seeked");
            sig << position();
            QDBusConnection::sessionBus().send(sig);
        }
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
<property name="PlaybackStatus" type="s" access="read"/><property name="Rate" type="d" access="readwrite"/>
<property name="Metadata" type="a{sv}" access="read"/><property name="Volume" type="d" access="readwrite"/>
<property name="Position" type="x" access="read"/><property name="MinimumRate" type="d" access="read"/><property name="MaximumRate" type="d" access="read"/>
<property name="CanGoNext" type="b" access="read"/><property name="CanGoPrevious" type="b" access="read"/><property name="CanPlay" type="b" access="read"/>
<property name="CanPause" type="b" access="read"/><property name="CanSeek" type="b" access="read"/><property name="CanControl" type="b" access="read"/></interface>)";
    }
    bool handleMessage(const QDBusMessage& msg, const QDBusConnection& bus) override {
        const QString iface = msg.interface(), member = msg.member();
        const QVariantList a = msg.arguments();
        if (iface == "org.freedesktop.DBus.Properties") {
            if (member == "GetAll" && a.size() == 1) {
                const QString which = a[0].toString();
                bus.send(msg.createReply(QVariant(which == "org.mpris.MediaPlayer2" ? root() : which == "org.mpris.MediaPlayer2.Player" ? player() : QVariantMap())));
                return true;
            }
            if (member == "Get" && a.size() == 2) {
                const QVariantMap m = a[0].toString() == "org.mpris.MediaPlayer2" ? root() : player();
                if (!m.contains(a[1].toString())) { bus.send(msg.createErrorReply(QDBusError::UnknownProperty, a[1].toString())); return true; }
                bus.send(msg.createReply(QVariant::fromValue(QDBusVariant(m.value(a[1].toString())))));
                return true;
            }
            if (member == "Set") { bus.send(msg.createReply()); return true; }      // Rate and Volume stay as they are
            return false;
        }
        static const std::map<QString, QString> words{{"Next", "next"}, {"Previous", "previous"}, {"Pause", "pause"}, {"PlayPause", "toggle"},
                                                      {"Stop", "stop"}, {"Play", "play"}, {"Raise", "raise"}};
        if (iface == "org.mpris.MediaPlayer2" || iface == "org.mpris.MediaPlayer2.Player" || iface.isEmpty()) {
            if (words.count(member)) out(words.at(member).toUtf8());
            else if (member == "Seek" && a.size() == 1) out("seek " + QByteArray::number(a[0].toLongLong()));
            else if (member == "SetPosition" && a.size() == 2) {
                if (a[0].value<QDBusObjectPath>().path() == trackId()) out("setpos " + QByteArray::number(a[1].toLongLong()));
            } else if (member != "Quit" && member != "OpenUri") return false;
            bus.send(msg.createReply());
            return true;
        }
        return false;
    }
};
static int mpris(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QDBusConnection bus = QDBusConnection::sessionBus();
    const QString name = QString("org.mpris.MediaPlayer2.zoria_cart.instance%1").arg(getpid());
    Face face;
    if (!bus.isConnected() || !bus.registerVirtualObject("/org/mpris/MediaPlayer2", &face) || !bus.registerService(name)) {
        out("nompris");
        return 0;
    }
    out(("ready " + name).toUtf8());
    QObject::connect(bus.interface(), &QDBusConnectionInterface::serviceUnregistered, &app, [&](const QString& s) {
        if (s == name) app.quit();               // the name was taken away
    });
    QSocketNotifier in(0, QSocketNotifier::Read);
    QByteArray pending;
    QObject::connect(&in, &QSocketNotifier::activated, &app, [&] {
        char buf[4096];
        const ssize_t n = read(0, buf, sizeof buf);
        if (n <= 0) { app.quit(); return; }              // CART's player has no track any more: the name goes with us
        pending.append(buf, int(n));
        int nl;
        while ((nl = pending.indexOf('\n')) >= 0) {
            face.line(pending.left(nl));
            pending.remove(0, nl + 1);
        }
    });
    return app.exec();
}

int main(int argc, char** argv) {
    const QString part = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QString();
    if (part == "mpris") return mpris(argc, argv);
    QCoreApplication app(argc, argv);                    // QProcess and QtDBus want one; nothing here waits on its loop
    QStringList a = app.arguments().mid(2);
    if (part == "steam") return steam(a);
    if (part == "files") return files(a);
    if (part == "thumbs") return thumbs(a);
    if (part == "queue") return queue(a);
    if (part == "pad") return pad(a);
    if (part == "pad-test") return padTest();
    fprintf(stderr, "usage: zoria-cart steam|files|thumbs|queue|pad|mpris ...\n");
    return 2;
}
