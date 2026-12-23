// place.hpp — SCRIM's own files, and its settings.
//
//   $XDG_CONFIG_HOME/scrim/scrim.json     folders, sources that are on, what was kept, how often to change, when to rest
//   $XDG_STATE_HOME/scrim/now             what `scrim --draw` shows (a picture or a scene's folder), one line
//   $XDG_DATA_HOME/scrim/pictures.json    where a fetched picture came from: author, licence, page
//   $XDG_CACHE_HOME/scrim/                answers and thumbnails of the sources
#pragma once
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>

namespace place {

inline QString under(QStandardPaths::StandardLocation l) { return QStandardPaths::writableLocation(l) + "/scrim"; }
inline QString config() {                                             // a ZORIA session gives its programs a folder of its own: the user's is this one
    const QString base = qEnvironmentVariable("ZORIA_BASE_CONFIG_HOME");
    return (base.startsWith('/') ? base + "/scrim" : under(QStandardPaths::GenericConfigLocation)) + "/scrim.json";
}
inline QString now() { return under(QStandardPaths::GenericStateLocation) + "/now"; }
inline QString pictures() { return under(QStandardPaths::GenericDataLocation) + "/pictures.json"; }
inline QString cache() { return under(QStandardPaths::GenericCacheLocation); }

inline bool write(const QString& path, const QByteArray& text) {
    QDir().mkpath(QFileInfo(path).path());
    QSaveFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(text) == text.size() && f.commit();
}
// a file that is there but cannot be read is set aside before anything is written over it
inline QJsonObject object(const QString& path, bool* bad = nullptr) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    QJsonParseError e;
    const QJsonDocument d = QJsonDocument::fromJson(f.readAll(), &e);
    if (e.error == QJsonParseError::NoError && d.isObject()) return d.object();
    if (bad) *bad = true;
    return {};
}
inline void keepBroken(const QString& path) { QFile::rename(path, path + ".broken-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss")); }

struct Settings {
    QStringList folders, on, kept;
    QString every = "off";                                            // off | hour | day
    qint64 changed = 0;                                               // seconds since the epoch, when the last change by itself was
    bool restBattery = true, restFull = true, restLocked = true, restStill = true;

    static QString home() {                                           // where pictures are and where fetched ones go
        const QString p = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        return (p.isEmpty() || p == QDir::homePath() ? QDir::homePath() + "/Pictures" : p) + "/Wallpapers";
    }
    static Settings load() {
        Settings s;
        bool bad = false;
        const QJsonObject o = object(config(), &bad);
        if (bad) keepBroken(config());
        auto list = [&](const char* k) { QStringList l; for (const QJsonValue& v : o[k].toArray()) if (v.isString() && !l.contains(v.toString())) l << v.toString(); return l; };
        s.folders = list("folders"), s.on = list("sources"), s.kept = list("kept");
        if (s.folders.isEmpty()) s.folders << home();
        if (const QString e = o["every"].toString(); e == "hour" || e == "day") s.every = e;
        s.changed = qint64(o["changed"].toDouble());
        const QJsonObject r = o["rest"].toObject();
        s.restBattery = r["battery"].toBool(true), s.restFull = r["fullscreen"].toBool(true), s.restLocked = r["locked"].toBool(true), s.restStill = r["reducedMotion"].toBool(true);
        return s;
    }
    void save() const {
        QJsonObject o = object(config());                             // what a newer SCRIM wrote stays
        o["folders"] = QJsonArray::fromStringList(folders), o["sources"] = QJsonArray::fromStringList(on), o["kept"] = QJsonArray::fromStringList(kept);
        o["every"] = every, o["changed"] = double(changed);
        o["rest"] = QJsonObject{{"battery", restBattery}, {"fullscreen", restFull}, {"locked", restLocked}, {"reducedMotion", restStill}};
        write(config(), QJsonDocument(o).toJson());
    }
    bool due(qint64 at) const { return every != "off" && at - changed >= (every == "hour" ? 3600 : 86400); }
};

inline QStringList picturesIn(const QStringList& folders) {
    static const QStringList kinds{"*.jpg", "*.jpeg", "*.png", "*.webp", "*.avif", "*.jxl"};
    QStringList out;
    QSet<QString> seen;
    auto add = [&](const QString& dir) {
        for (const QFileInfo& i : QDir(dir).entryInfoList(kinds, QDir::Files | QDir::Readable, QDir::Name | QDir::IgnoreCase))
            if (const QString c = i.canonicalFilePath(); !seen.contains(c)) seen << c, out << i.filePath();
    };
    for (const QString& f : folders) {
        add(f);
        for (const QFileInfo& d : QDir(f).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name | QDir::IgnoreCase)) add(d.filePath());
    }
    return out;
}

}  // namespace place
