// files_thumbs.hpp — thumbnails for INDEX, the file manager (ROADMAP 40): pictures and films show themselves instead of
// their type's icon. They are kept where the desktop's thumbnail standard says ($XDG_CACHE_HOME/thumbnails/large, a PNG
// named after the MD5 of the file's URI, carrying Thumb::URI and Thumb::MTime), so the ones other programs made are
// used and the ones made here serve them too. Nothing is written beside the file itself.
//
// Pictures are read by Qt's own image readers, scaled while reading. A film's frame comes from ffmpegthumbnailer, or
// ffmpeg when that is not there; without either, films keep their icon. The work is done by one thread, newest request
// first (the folder you are looking at now), and the window collects what is ready on its timer: no signals.
#pragma once

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QMimeDatabase>
#include <QMutex>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QThread>
#include <QUrl>
#include <QWaitCondition>

#include <algorithm>
#include <atomic>
#include <memory>

namespace thumbs {

constexpr int Edge = 256;       // the standard's "large"

inline QString cacheDir() {
    QString cache = qEnvironmentVariable("XDG_CACHE_HOME");
    if (cache.isEmpty()) cache = QDir::homePath() + "/.cache";
    return cache + "/thumbnails/large";
}
inline QString uriOf(const QString& path) { return QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath()).toString(QUrl::FullyEncoded); }
inline QString fileFor(const QString& path) {
    return cacheDir() + "/" + QString::fromLatin1(QCryptographicHash::hash(uriOf(path).toUtf8(), QCryptographicHash::Md5).toHex()) + ".png";
}

enum class Kind { None, Picture, Film };

// by the name alone, without a look at the file: for places where every look costs (a server)
inline bool likelyByName(const QString& fileName) {
    static const QSet<QByteArray> known = [] {
        QSet<QByteArray> s = {"mp4", "mkv", "webm", "avi", "mov", "m4v", "mpg", "mpeg", "wmv", "flv", "ogv", "ts", "m2ts", "3gp"};
        for (const QByteArray& f : QImageReader::supportedImageFormats()) s.insert(f.toLower());
        return s;
    }();
    return known.contains(QFileInfo(fileName).suffix().toLower().toLatin1());
}

inline Kind kindOf(const QFileInfo& fi) {
    static const QSet<QByteArray> readable = [] {
        QSet<QByteArray> s;
        for (const QByteArray& f : QImageReader::supportedImageFormats()) s.insert(f.toLower());
        return s;
    }();
    if (!fi.isFile() || fi.size() == 0) return Kind::None;
    if (fi.absoluteFilePath().startsWith(QFileInfo(cacheDir()).absolutePath() + "/")) return Kind::None;   // never a thumbnail of a thumbnail
    QByteArray suffix = fi.suffix().toLower().toLatin1();
    if (readable.contains(suffix)) return Kind::Picture;
    static const QSet<QByteArray> films = {"mp4", "mkv", "webm", "avi", "mov", "m4v", "mpg", "mpeg", "wmv", "flv", "ogv", "ts", "m2ts", "3gp"};
    if (films.contains(suffix)) return Kind::Film;
    if (suffix.isEmpty() || suffix.size() > 5) {                    // no telling by the name: by what it is
        static QMimeDatabase db;
        QString mime = db.mimeTypeForFile(fi).name();
        if (mime.startsWith("video/")) return Kind::Film;
    }
    return Kind::None;
}

struct Ready { QString path; QImage image; };

class Maker {
public:
    Maker() {
        m_thread.reset(QThread::create([this] { run(); }));
        m_thread->start(QThread::LowPriority);
    }
    ~Maker() {
        { QMutexLocker lock(&m_mutex); m_quit = true; m_wanted.clear(); m_wake.wakeAll(); }
        m_thread->wait();
    }
    // ask for a file's thumbnail; true when it is one that can have one
    bool want(const QString& path) {
        QFileInfo fi(path);
        if (kindOf(fi) == Kind::None) return false;
        QMutexLocker lock(&m_mutex);
        if (m_failed.contains(path)) return false;
        m_wanted.removeAll(path);
        m_wanted.append(path);                                      // the newest is done first
        m_wake.wakeAll();
        return true;
    }
    void forget() { QMutexLocker lock(&m_mutex); m_wanted.clear(); }   // another folder now: what was asked is not needed
    // only these are still wanted: the folders on screen changed, and what was asked for the ones left is dropped
    void keep(const QSet<QString>& paths) {
        QMutexLocker lock(&m_mutex);
        QStringList still;
        for (const QString& p : m_wanted) if (paths.contains(p)) still.append(p);
        m_wanted = still;
    }
    // how big the window shows a thumbnail: what is handed over is made that size here, in the worker, so the full-size
    // ones never pile up on their way to the window (the cache keeps its 256 all the same)
    void setEdge(int edge) { m_edge = std::clamp(edge, 16, Edge); }
    int waiting() { QMutexLocker lock(&m_mutex); return int(m_wanted.size()); }
    QList<Ready> collect() { QMutexLocker lock(&m_mutex); QList<Ready> out; out.swap(m_ready); return out; }
    bool idle() { QMutexLocker lock(&m_mutex); return m_wanted.isEmpty() && !m_busy; }

    // the thumbnail the cache holds for a file as it is now, or nothing
    static QImage cached(const QString& path) {
        QFileInfo fi(path);
        QImageReader reader(fileFor(path), "png");
        if (!reader.canRead()) return QImage();
        QImage img = reader.read();
        if (img.isNull() || img.text("Thumb::MTime") != QString::number(fi.lastModified().toSecsSinceEpoch())) return QImage();
        return img;
    }

private:
    QMutex m_mutex;
    QWaitCondition m_wake;
    QStringList m_wanted;
    QList<Ready> m_ready;
    QSet<QString> m_failed;
    std::unique_ptr<QThread> m_thread;
    bool m_quit = false, m_busy = false;
    std::atomic<int> m_edge{Edge};

    static QImage picture(const QString& path) {
        QImageReader reader(path);
        reader.setAutoTransform(true);
        QSize size = reader.size();
        if (size.isValid() && (size.width() > Edge || size.height() > Edge)) reader.setScaledSize(size.scaled(Edge, Edge, Qt::KeepAspectRatio));
        QImage img = reader.read();
        if (!img.isNull() && (img.width() > Edge || img.height() > Edge)) img = img.scaled(Edge, Edge, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        return img;
    }
    static QImage film(const QString& path) {
        QString out = cacheDir() + "/.making-" + QString::number(quintptr(QThread::currentThreadId())) + ".png";
        QFile::remove(out);
        auto ran = [&](const QString& program, const QStringList& args) {
            if (QStandardPaths::findExecutable(program).isEmpty()) return false;
            QProcess p;
            p.setStandardErrorFile(QProcess::nullDevice());
            p.setStandardOutputFile(QProcess::nullDevice());
            p.start(program, args);
            if (!p.waitForFinished(15000)) { p.kill(); p.waitForFinished(2000); return false; }
            return p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0 && QFileInfo(out).size() > 0;
        };
        bool ok = ran("ffmpegthumbnailer", {"-i", path, "-o", out, "-s", QString::number(Edge), "-t", "10%", "-q", "8"}) ||
                  ran("ffmpeg", {"-loglevel", "error", "-y", "-ss", "1", "-i", path, "-frames:v", "1", "-vf", QString("scale=%1:-2").arg(Edge), out}) ||
                  ran("ffmpeg", {"-loglevel", "error", "-y", "-i", path, "-frames:v", "1", "-vf", QString("scale=%1:-2").arg(Edge), out});   // shorter than a second
        QImage img = ok ? QImage(out) : QImage();
        QFile::remove(out);
        if (!img.isNull() && (img.width() > Edge || img.height() > Edge)) img = img.scaled(Edge, Edge, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        return img;
    }

    void run() {
        for (;;) {
            QString path;
            {
                QMutexLocker lock(&m_mutex);
                m_busy = false;
                while (m_wanted.isEmpty() && !m_quit) m_wake.wait(&m_mutex);
                if (m_quit) return;
                path = m_wanted.takeLast();
                m_busy = true;
            }
            QFileInfo fi(path);
            QImage img = cached(path);
            if (img.isNull()) {
                QDir().mkpath(cacheDir());
                QFile::setPermissions(QFileInfo(cacheDir()).absolutePath(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
                img = kindOf(fi) == Kind::Film ? film(path) : picture(path);
                if (!img.isNull()) {                                 // kept the standard's way: its URI and time inside, then renamed into place
                    img.setText("Thumb::URI", uriOf(path));
                    img.setText("Thumb::MTime", QString::number(fi.lastModified().toSecsSinceEpoch()));
                    img.setText("Software", "ReviSH INDEX");
                    QString tmp = fileFor(path) + ".part";
                    if (img.save(tmp, "png")) {
                        QFile::setPermissions(tmp, QFile::ReadOwner | QFile::WriteOwner);
                        QFile::remove(fileFor(path));
                        if (!QFile::rename(tmp, fileFor(path))) QFile::remove(tmp);
                    }
                }
            }
            int edge = m_edge;
            if (!img.isNull() && (img.width() > edge || img.height() > edge)) img = img.scaled(edge, edge, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            QMutexLocker lock(&m_mutex);
            if (img.isNull()) m_failed.insert(path);
            else m_ready.append({path, img});
        }
    }
};

}  // namespace thumbs
