// library.hpp — what is on this computer: the scenes, ZORIA's own pictures, your folders; and putting one up.
#pragma once
#include "scene.hpp"
#include "sources.hpp"

#include <QBuffer>
#include <QCoreApplication>
#include <QImageReader>
#include <QProcess>
#include <QRandomGenerator>

namespace library {

using sources::Pic;
using sources::Pics;

// The program that draws, as `scrim` itself names it at its start. Empty in anything else built from these files: a test
// that started "itself" with --draw started itself again and again (2026-12-23, 136 copies).
inline QString drawer;
inline QString program() { return QCoreApplication::applicationDirPath(); }
// ZORIA, when SCRIM is a part of it: a checkout around the program, or the package
inline QString zoria() {
#ifdef SCRIM_ZORIA
    if (const QString e = qEnvironmentVariable("SCRIM_ROOT"); !e.isEmpty()) return e;
    for (const QString& d : {program() + "/..", QString("/usr/share/zoria")}) if (QFileInfo::exists(d + "/scripts/scrim-set.sh")) return QDir(d).canonicalPath();
#endif
    return {};
}
inline QStringList sceneFolders() {                                   // the first of a name is the one: the program's own before what lies elsewhere
    QStringList all;
    if (!zoria().isEmpty()) for (const QFileInfo& i : QDir(zoria() + "/vendor/scrim/scenes").entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) if (scene::isScene(i.filePath())) all << i.canonicalFilePath();
    all += scene::folders(program());
    QStringList l;
    QSet<QString> names;
    for (const QString& f : all) if (const QString n = QFileInfo(f).fileName(); !names.contains(n)) names << n, l << f;
    return l;
}
// "lagoon-ridges-quiet.png" -> "Lagoon ridges, quiet"
inline QString nameOf(const QString& file) {
    QString n = QFileInfo(file).completeBaseName();
    const bool quiet = n.endsWith("-quiet");
    if (quiet) n.chop(6);
    n.replace('-', ' ').replace('_', ' ');
    n = n.simplified();
    if (!n.isEmpty()) n[0] = n[0].toUpper();
    return n + (quiet ? ", quiet" : "");
}

inline Pics scenes() {
    Pics out;
    for (const QString& f : sceneFolders()) {
        const scene::Scene s = scene::load(f);
        if (!s.ok()) continue;
        Pic p;
        p.id = f, p.source = "scenes", p.title = s.name, p.author = s.author, p.licence = s.licence, p.preset = s.preset, p.scene = f, p.file = s.still, p.size = s.size;
        out << p;
    }
    return out;
}
// ZORIA's set (github.com/zoria-project/zoria-set): in ZORIA the copy it carries and its presets' own pictures; elsewhere
// where the set's install.sh puts it
inline QStringList setFolders() {
    if (!zoria().isEmpty()) return {zoria() + "/vendor/zoria-set", zoria() + "/assets/wallpapers"};
    return QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, "zoria-set", QStandardPaths::LocateDirectory);
}
inline Pics own() {
    Pics out;
    for (const QString& f : place::picturesIn(setFolders())) {
        Pic p;
        p.id = f, p.source = "zoria", p.title = nameOf(f), p.author = "ZORIA Project", p.licence = "MPL-2.0", p.file = f;
        if (QFileInfo(f).dir().dirName() == "presets") p.preset = QFileInfo(f).baseName().section('-', 0, 0).toUpper();
        out << p;
    }
    return out;
}
inline Pics yours(const place::Settings& s) {
    Pics out;
    const QJsonObject from = place::object(place::pictures());
    for (const QString& f : place::picturesIn(s.folders)) {
        const QJsonObject o = from[QFileInfo(f).fileName()].toObject();
        Pic p;
        p.id = f, p.source = "yours", p.file = f, p.title = o["title"].toString(QFileInfo(f).completeBaseName()), p.author = o["author"].toString(), p.licence = o["licence"].toString(), p.page = o["page"].toString();
        out << p;
    }
    return out;
}

// where a fetched picture goes, under a name of its own; an existing file is never written over
inline QString keep(const Pic& p, const QByteArray& bytes, const QString& folder, QString* why) {
    QBuffer b;
    b.setData(bytes), b.open(QIODevice::ReadOnly);
    QImageReader r(&b);
    const QByteArray kind = r.format();
    static const QHash<QByteArray, QString> ends{{"jpeg", "jpg"}, {"png", "png"}, {"webp", "webp"}, {"avif", "avif"}, {"jxl", "jxl"}};
    if (!ends.contains(kind) || !r.size().isValid()) { *why = "that is not a picture"; return {}; }
    if (r.size().width() < 640 || r.size().height() < 360) { *why = "too small for a wallpaper"; return {}; }
    QString n = p.title.isEmpty() ? QString("picture") : p.title;
    n.replace(QRegularExpression("[^\\p{L}\\p{N} ._()-]+"), " ");
    n = n.simplified().left(80);
    while (n.startsWith('.')) n.remove(0, 1);
    if (n.isEmpty()) n = "picture";
    QDir().mkpath(folder);
    QString path = folder + "/" + n + "." + ends[kind];
    for (int i = 2; QFileInfo::exists(path); ++i) {
        QFile f(path);
        if (f.size() == bytes.size() && f.open(QIODevice::ReadOnly) && f.readAll() == bytes) return path;      // fetched before
        path = folder + "/" + n + " " + QString::number(i) + "." + ends[kind];
    }
    if (!place::write(path, bytes)) { *why = "it could not be written to " + folder; return {}; }
    bool bad = false;
    QJsonObject all = place::object(place::pictures(), &bad);
    if (bad) place::keepBroken(place::pictures());
    all[QFileInfo(path).fileName()] = QJsonObject{{"title", p.title}, {"author", p.author}, {"licence", p.licence}, {"page", p.page}, {"source", p.source}};
    place::write(place::pictures(), QJsonDocument(all).toJson());
    return path;
}

// Put it behind everything. In ZORIA the shell is told (it keeps the choice, and the palette may follow); elsewhere the
// choice is a file, and one `scrim --draw` follows it.
inline bool put(const QString& path, bool colours, QString* why) {
    const bool living = scene::isScene(path);
    if (!living && !QImageReader(path).canRead()) { *why = "it cannot be read"; return false; }
    if (!zoria().isEmpty()) {
        QProcess p;
        p.start("sh", {zoria() + "/scripts/scrim-set.sh", living ? "scene" : "picture", path, colours ? "colours" : "as-is"});
        if (!p.waitForFinished(8000) || p.exitCode()) { *why = QString::fromUtf8(p.readAllStandardOutput()).simplified(); if (why->isEmpty()) *why = "the desktop did not take it"; return false; }
    } else if (!place::write(place::now(), path.toUtf8() + '\n')) { *why = "it could not be remembered"; return false; }
    else if (!drawer.isEmpty()) QProcess::startDetached(drawer, {"--draw"});
    place::Settings s = place::Settings::load();                      // the time to the next change starts over
    s.changed = QDateTime::currentSecsSinceEpoch(), s.save();
    return true;
}
// what stands there now
inline QString shown() {
    if (!zoria().isEmpty()) {
        QProcess p;
        p.start("sh", {zoria() + "/scripts/scrim-set.sh", "now"});
        return p.waitForFinished(4000) ? QString::fromUtf8(p.readAllStandardOutput()).trimmed() : QString();
    }
    QFile f(place::now());
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
}
// the next one by itself: from what you kept, or your folders when nothing is kept; never the one that is there
inline bool next(QString* why) {
    const place::Settings s = place::Settings::load();
    QStringList from;
    for (const QString& k : s.kept) if (scene::isScene(k) || QFileInfo(k).isFile()) from << k;
    if (from.size() < 2) from = place::picturesIn(s.folders);
    from.removeAll(shown());
    if (from.isEmpty()) { *why = "there is nothing to choose from"; return false; }
    return put(from[QRandomGenerator::global()->bounded(from.size())], false, why);
}

}  // namespace library
