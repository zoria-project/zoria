// files_queue.hpp — the file manager's action queue (ROADMAP 40). Copying, moving, trashing, deleting, restoring,
// extracting and compressing never happen in the window's own thread: each is a job in a queue, done one after another
// by one worker, shown with its progress, and can be cancelled. Rules the queue keeps:
//
//   - Nothing is overwritten silently. When the place is taken the job stops and asks (Policy::Ask), or does what it was
//     told: skip, keep both (a numbered name), or replace, and replace moves the old one to the Trash first.
//   - A copy appears under its real name only when it is whole: it is written beside it as .NAME.zoria-part-PID-N and
//     renamed at the end, so a cancelled or failed copy leaves nothing half-made.
//   - A move across filesystems removes the original only after the copy is whole.
//   - An archive is unpacked into a folder of its own beside it and moved into place afterwards, so it cannot write over
//     what is there.
//
// No signals: the window asks for a snapshot on a timer (Queue::snapshot), a headless run does the same (files.cpp,
// --run-ops), so the tests drive the very queue the window uses.
#pragma once

#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QMutex>
#include <QProcess>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QThread>
#include <QUrl>
#include <QWaitCondition>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <vector>

#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace fq {

inline QString dataHome() {
    QString data = qEnvironmentVariable("XDG_DATA_HOME");
    return data.isEmpty() ? QDir::homePath() + "/.local/share" : data;
}
inline QString trashFilesDir() { return dataHome() + "/Trash/files"; }
inline QString trashInfoDir() { return dataHome() + "/Trash/info"; }

// What is mounted where, read from the kernel's own table and never found out by touching paths. A drive the system
// mounts by itself on first use (an fstab line with x-systemd.automount) leaves a mount point of type autofs behind
// when it is unmounted: looking at anything under it, even asking whether it exists, makes the system mount the drive
// again, which must not happen to a drive that was just unmounted or is being powered off. So such a place is
// "asleep", and a path under it is never looked at. ZORIA_FILES_MOUNTINFO and ZORIA_FILES_FSTAB (tests) name files
// to read instead of the real ones.
struct Mount { QString point, type, source; };
inline QString mountText(const QString& escaped) {                  // "\040" is a space, the table's way
    QString out;
    for (int i = 0; i < escaped.size(); ++i) {
        bool ok = false;
        int code = escaped[i] == '\\' && i + 3 < escaped.size() ? escaped.mid(i + 1, 3).toInt(&ok, 8) : 0;
        if (ok) { out += QChar(code); i += 3; } else out += escaped[i];
    }
    return out;
}
// after mounting or unmounting something oneself: the table is read anew at the next asking
inline std::atomic<bool>& mountsChanged() { static std::atomic<bool> changed{false}; return changed; }
// the mounts that count: for each mount point the one on top (the last line that names it)
inline QList<Mount> mountTable() {
    static QMutex mutex;
    static QList<Mount> kept;
    static QElapsedTimer age;
    QMutexLocker lock(&mutex);
    if (age.isValid() && age.elapsed() < 250 && !mountsChanged().exchange(false)) return kept;
    age.start();
    kept.clear();
    QString from = qEnvironmentVariable("ZORIA_FILES_MOUNTINFO");
    QFile f(from.isEmpty() ? QString("/proc/self/mountinfo") : from);
    if (!f.open(QIODevice::ReadOnly)) return kept;
    const QStringList lines = QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts);
    for (const QString& line : lines) {
        int dash = int(line.indexOf(" - "));
        QStringList head = line.left(dash).split(' ', Qt::SkipEmptyParts), tail = line.mid(dash + 3).split(' ', Qt::SkipEmptyParts);
        if (dash < 0 || head.size() < 5 || tail.size() < 2) continue;
        Mount m{QDir::cleanPath(mountText(head[4])), tail[0], mountText(tail[1])};
        for (int i = 0; i < kept.size(); ++i) if (kept[i].point == m.point) { kept.removeAt(i); break; }
        kept.append(m);
    }
    return kept;
}
// the mount a path lies on (the deepest mount point that is the path or above it); read from the path's text alone
inline Mount mountOf(const QString& path) {
    QString clean = QDir::cleanPath(path);
    Mount best;
    for (const Mount& m : mountTable())
        if ((clean == m.point || m.point == "/" || clean.startsWith(m.point + "/")) && m.point.size() >= best.point.size()) best = m;
    return best;
}
// the mount point a path sleeps under ("" when what it lies on is mounted): such a path is not to be touched
inline QString asleepUnder(const QString& path) {
    if (!path.startsWith('/')) return QString();
    Mount m = mountOf(path);
    return m.type == "autofs" ? m.point : QString();
}
inline bool awake(const QString& path) { return asleepUnder(path).isEmpty(); }
// what the system's own list of drives says is to be mounted there: "UUID=…", "LABEL=…", "PARTUUID=…", "/dev/…" or ""
inline QString fstabSpec(const QString& point) {
    QString from = qEnvironmentVariable("ZORIA_FILES_FSTAB");
    QFile f(from.isEmpty() ? QString("/etc/fstab") : from);
    if (!f.open(QIODevice::ReadOnly)) return QString();
    const QStringList lines = QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts);
    for (const QString& line : lines) {
        QStringList parts = line.simplified().split(' ', Qt::SkipEmptyParts);
        if (parts.size() >= 2 && !parts[0].startsWith('#') && QDir::cleanPath(mountText(parts[1])) == point) return parts[0];
    }
    return QString();
}

// Every drive has a Trash of its own, the way the desktop's Trash standard says: what is thrown away on another drive
// than your home's goes to TOP/.Trash-UID on that drive (a rename, no copying across), with its place written relative
// to the top of the drive. The home Trash is $XDG_DATA_HOME/Trash.
struct TrashPlace { QString files, info, top; };                   // top: the drive's top folder; empty for the home Trash
inline QString uidText() { return QString::number(getuid()); }
// the top folder of the drive a path is on ("" when that is the home Trash's drive). When ZORIA_FILES_DRIVES is set
// (tests), only the folders it names count as drives' tops and the real drives are left alone; set but empty: none.
inline QString driveTopOf(const QString& path) {
    if (!awake(path)) return QString();
    QString real = QFileInfo(path).isSymLink() ? QFileInfo(path).absolutePath() : QFileInfo(path).canonicalFilePath();
    if (real.isEmpty()) real = QFileInfo(path).absoluteFilePath();
    QString best;
    for (const QString& top : qEnvironmentVariable("ZORIA_FILES_DRIVES").split(':', Qt::SkipEmptyParts))
        if ((real == top || real.startsWith(top + "/")) && top.size() > best.size()) best = top;
    if (!best.isEmpty() || qEnvironmentVariableIsSet("ZORIA_FILES_DRIVES")) return best;
    QDir().mkpath(dataHome());
    QString mine = QStorageInfo(dataHome()).rootPath(), its = QStorageInfo(QFileInfo(real).absolutePath()).rootPath();
    return its.isEmpty() || its == mine ? QString() : its;
}
inline TrashPlace homeTrash() { return {trashFilesDir(), trashInfoDir(), QString()}; }
inline TrashPlace driveTrash(const QString& top) { QString t = top + "/.Trash-" + uidText(); return {t + "/files", t + "/info", top}; }
// where a path goes when it is thrown away: its drive's Trash when that can be made, else the home Trash
inline TrashPlace trashFor(const QString& path) {
    QString top = driveTopOf(path);
    if (top.isEmpty()) return homeTrash();
    TrashPlace place = driveTrash(top);
    if (QDir().mkpath(place.files) && QDir().mkpath(place.info)) {
        QFile::setPermissions(top + "/.Trash-" + uidText(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        return place;
    }
    return homeTrash();
}
// every Trash there is to look into: the home one, and each mounted drive's (and each of ZORIA_FILES_DRIVES) that exists
inline QList<TrashPlace> allTrashes() {
    QList<TrashPlace> out{homeTrash()};
    QStringList tops = qEnvironmentVariable("ZORIA_FILES_DRIVES").split(':', Qt::SkipEmptyParts);
    if (!qEnvironmentVariableIsSet("ZORIA_FILES_DRIVES"))
        for (const Mount& m : mountTable())                           // from the table: an unmounted drive's place is not asked
            if (m.type != "autofs" && (m.source.startsWith("/dev/") || m.type.startsWith("fuse") || m.type == "nfs" || m.type == "nfs4" || m.type == "cifs")
                && !tops.contains(m.point)) tops.append(m.point);
    for (const QString& top : tops) {
        TrashPlace place = driveTrash(top);
        if (QFileInfo(place.files).isDir() && place.files != out.first().files) out.append(place);
    }
    return out;
}
// the Trash's record beside a thing that lies in a Trash's files folder ("" when it does not lie in one)
inline QString trashInfoOf(const QString& trashed) {
    QFileInfo fi(trashed);
    QDir files(fi.absolutePath());
    if (files.dirName() != "files") return QString();
    QString info = QDir::cleanPath(files.filePath("../info/" + fi.fileName() + ".trashinfo"));
    return QFileInfo::exists(info) ? info : QString();
}

inline bool there(const QString& path) { QFileInfo fi(path); return fi.exists() || fi.isSymLink(); }

// a name cut to so many bytes, whole letters only: a file system takes 255 for one name
inline QString cutTo(QString name, int bytes) {
    while (!name.isEmpty() && QFile::encodeName(name).size() > bytes) {
        name.chop(1);
        if (!name.isEmpty() && name.back().isHighSurrogate()) name.chop(1);
    }
    return name;
}
constexpr int NameMax = 255;
// STEM + TAIL as one name that fits: the stem gives way, the tail (a number, an ending) stays
inline QString fitted(const QString& stem, const QString& tail, int room = NameMax) {
    return cutTo(stem, std::max(1, room - int(QFile::encodeName(tail).size()))) + tail;
}
// the name a thing has while it is being made: hidden, short enough whatever the real name, and of this program and job
// alone, so two windows (two programs) at work in one folder never take each other's
inline QString madeAs(const QString& fileName, const char* what, int job) {
    return fitted("." + fileName, QString(".zoria-%1-%2-%3").arg(what).arg(getpid()).arg(job));
}

// NAME, then "NAME (2).ext", "NAME (3).ext" …: the first one that is free
inline QString uniqueSibling(const QString& dir, const QString& baseName) {
    QDir d(dir);
    if (!there(d.filePath(baseName))) return d.filePath(baseName);
    int dot = baseName.lastIndexOf('.');
    for (const char* two : {".tar.gz", ".tar.xz", ".tar.bz2", ".tar.zst"})
        if (baseName.endsWith(two, Qt::CaseInsensitive)) dot = baseName.size() - int(qstrlen(two));
    QString stem = dot > 0 ? baseName.left(dot) : baseName;
    QString ext = dot > 0 ? baseName.mid(dot) : QString();
    for (int i = 2; i < 100000; ++i) {
        QString cand = d.filePath(fitted(stem, QString(" (%1)").arg(i) + ext));
        if (!there(cand)) return cand;
    }
    return d.filePath(baseName + "." + QString::number(QDateTime::currentMSecsSinceEpoch()));
}

// a folder of yours that is read-only lets nothing in it be removed, nor itself be moved to another folder
inline bool makeWritable(const QString& dir) {
    struct stat st;
    const QByteArray raw = QFile::encodeName(dir);
    if (lstat(raw.constData(), &st) != 0 || !S_ISDIR(st.st_mode) || st.st_uid != geteuid()) return false;
    return (st.st_mode & S_IRWXU) == S_IRWXU || chmod(raw.constData(), (st.st_mode & 07777) | S_IRWXU) == 0;
}
// Only for what is ours to clear away: something half made, or an original whose copy is whole. Read-only folders in it
// are no hindrance.
inline bool removeTree(const QString& path) {
    QFileInfo fi(path);
    if (!fi.exists() && !fi.isSymLink()) return true;
    if (!fi.isDir() || fi.isSymLink()) return QFile::remove(path);
    makeWritable(path);
    const auto entries = QDir(path).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System | QDir::NoSymLinks);
    for (const QFileInfo& child : entries) removeTree(child.absoluteFilePath());
    return QDir(path).removeRecursively();
}

// A rename and nothing else. QFile::rename would, across two drives, copy a single file by itself: with no progress and
// no way to cancel, a link turned into what it points at, and the file's time lost. Never over anything that is there.
inline bool moveTo(const QString& from, const QString& to) {
    const QByteArray a = QFile::encodeName(from), b = QFile::encodeName(to);
    auto once = [&] {
        if (syscall(SYS_renameat2, AT_FDCWD, a.constData(), AT_FDCWD, b.constData(), 1u /* RENAME_NOREPLACE */) == 0) return true;
        if (errno != EINVAL && errno != ENOSYS && errno != EOPNOTSUPP) return false;   // a file system that does not know the flag:
        if (there(to)) { errno = EEXIST; return false; }
        return ::rename(a.constData(), b.constData()) == 0;
    };
    if (once()) return true;
    if (errno != EACCES) return false;
    // a read-only folder of yours: moving it to another folder needs a write in it (its ".."), so it is let for the moment
    struct stat st;
    if (lstat(a.constData(), &st) != 0 || !S_ISDIR(st.st_mode) || (st.st_mode & S_IWUSR) || !makeWritable(from)) return false;
    const bool ok = once();
    const int why = errno;
    chmod(ok ? b.constData() : a.constData(), st.st_mode & 07777);
    errno = why;
    return ok;
}

// After a rename that did not go: whether a copy and a removal can do it instead (another drive, a server that renames
// no folders), or they would only fail later and leave two of it.
inline bool copyInstead(int why) {
    for (int no : {EACCES, EPERM, EROFS, ENOENT, EEXIST, EBUSY, ENAMETOOLONG}) if (why == no) return false;
    return true;
}

// Why a folder cannot be copied whole ("" when it can): it does not open, or a name in it is not in UTF-8, which the
// lists here pass over in silence. Said rather than leaving it out without a word.
inline QString notWhole(const QString& dir) {
    DIR* d = opendir(QFile::encodeName(dir).constData());
    if (!d) return "Cannot read the folder " + dir;
    int strange = 0;
    while (dirent* e = readdir(d)) {
        const QByteArray raw(e->d_name);
        if (QString::fromUtf8(raw).toUtf8() != raw) strange++;
    }
    closedir(d);
    return strange ? QString("%1 in %2 cannot be copied: a name that is not in UTF-8").arg(strange == 1 ? QString("A file") : QString("%1 files").arg(strange), dir) : QString();
}

enum class Kind { Copy, Move, Trash, Delete, Restore, Extract, Compress, Download };   // Download: a link, when no shell takes it
enum class State { Held, Pending, Running, Conflict, Done, Failed, Cancelled };   // Held: waiting to be looked at and let go
enum class Policy { Ask, Skip, KeepBoth, Replace };

inline const char* name(Kind k) {
    switch (k) {
        case Kind::Copy: return "copy"; case Kind::Move: return "move"; case Kind::Trash: return "trash";
        case Kind::Delete: return "delete"; case Kind::Restore: return "restore"; case Kind::Extract: return "extract";
        case Kind::Compress: return "compress"; case Kind::Download: return "download";
    }
    return "";
}
inline const char* name(State s) {
    switch (s) {
        case State::Held: return "held"; case State::Pending: return "pending"; case State::Running: return "running"; case State::Conflict: return "conflict";
        case State::Done: return "done"; case State::Failed: return "failed"; case State::Cancelled: return "cancelled";
    }
    return "";
}
inline bool kindOf(const QString& s, Kind* out) {
    for (Kind k : {Kind::Copy, Kind::Move, Kind::Trash, Kind::Delete, Kind::Restore, Kind::Extract, Kind::Compress, Kind::Download})
        if (s == name(k)) { *out = k; return true; }
    return false;
}
inline Policy policyOf(const QString& s) {
    return s == "skip" ? Policy::Skip : s == "keep-both" ? Policy::KeepBoth : s == "replace" ? Policy::Replace : Policy::Ask;
}

// the name a link's file would have: the last part of its path, or the host when the path has none
inline QString linkName(const QString& link) {
    const QUrl u(link);
    const QString n = u.fileName(QUrl::FullyDecoded);
    return n.isEmpty() ? u.host() : n;
}

struct Job {
    int id = 0;
    Kind kind = Kind::Copy;
    QStringList sources;            // what it works on
    QString dest;                   // copy, move, extract: the folder; compress: the archive to make
    QStringList extra;              // delete: Trash info files that go with the sources; restore: where each goes back
    Policy policy = Policy::Ask;
    qint64 cancelAtBytes = -1;      // tests: cancel itself once this much is written
    // what the worker reports
    State state = State::Pending;
    qint64 total = 0, done = 0;     // bytes, when they can be known (0: no measure, a busy bar)
    int items = 0, itemsDone = 0;
    QString current;                // the file in hand
    bool paused = false;            // stopped where it is until it is let go on
    QString conflict;               // the place that is taken, while it asks
    QString message;                // how it ended
    QStringList results, skipped, errors;
    QStringList moves;              // what went where, in pairs (from, to): what an undo needs
    QStringList replaced;           // what a Replace put in the Trash, in pairs (where it is now, where it was)

    bool finished() const { return state == State::Done || state == State::Failed || state == State::Cancelled; }
    QString title() const {
        QString what = sources.size() == 1 ? QFileInfo(sources.first()).fileName() : QString("%1 items").arg(sources.size());
        switch (kind) {
            case Kind::Copy: return "Copy " + what + " to " + QFileInfo(dest).fileName();
            case Kind::Move: return "Move " + what + " to " + QFileInfo(dest).fileName();
            case Kind::Trash: return "Move " + what + " to the Trash";
            case Kind::Delete: return "Delete " + what;
            case Kind::Restore: return "Restore " + what;
            case Kind::Extract: return "Extract " + what;
            case Kind::Compress: return "Compress " + what + " to " + QFileInfo(dest).fileName();
            case Kind::Download: return "Download " + linkName(sources.value(0)) + " to " + QFileInfo(dest).fileName();
        }
        return what;
    }
    QJsonObject toJson() const {
        return QJsonObject{{"id", id}, {"kind", name(kind)}, {"state", name(state)}, {"total", total}, {"done", done},
                           {"items", items}, {"itemsDone", itemsDone}, {"message", message}, {"conflict", conflict},
                           {"results", QJsonArray::fromStringList(results)}, {"skipped", QJsonArray::fromStringList(skipped)},
                           {"errors", QJsonArray::fromStringList(errors)}, {"moves", QJsonArray::fromStringList(moves)}, {"replaced", QJsonArray::fromStringList(replaced)},
                           {"paused", paused}};
    }
};

class Queue {
public:
    Queue() {
        bool ok = false;
        int chunk = qEnvironmentVariableIntValue("ZORIA_FILES_CHUNK", &ok);
        if (ok && chunk > 0) m_chunk = chunk;
        m_thread.reset(QThread::create([this] { run(); }));
        m_thread->start();
    }
    ~Queue() {
        {
            QMutexLocker lock(&m_mutex);
            m_quit = true;
            for (auto& s : m_slots) s->cancel = true;
            m_wake.wakeAll();
        }
        m_thread->wait();
    }

    // held: the job waits, untouched, until release() lets it go (the window's review mode)
    int add(Job job, bool held = false) {
        // "/a/folder/", as links to folders are often written, is the folder: with the slash left on, its name reads as
        // empty, and the place it would take is then the whole folder it goes to
        for (QString& p : job.sources) while (p.size() > 1 && p.endsWith('/')) p.chop(1);
        QMutexLocker lock(&m_mutex);
        job.id = m_nextId++;
        job.state = held ? State::Held : State::Pending;
        auto slot = std::make_unique<Slot>();
        slot->job = job;
        m_slots.push_back(std::move(slot));
        m_wake.wakeAll();
        return job.id;
    }
    void cancel(int id) {
        QMutexLocker lock(&m_mutex);
        for (auto& s : m_slots)
            if (s->job.id == id && !s->job.finished()) {
                s->cancel = true;
                if (s->job.state == State::Pending || s->job.state == State::Held) {
                    s->job.state = State::Cancelled;
                    s->job.message = "Cancelled before it started";
                    m_serial++;
                }
            }
        m_wake.wakeAll();
    }
    // stop a running job where it is, or let it go on; what it has written stays as it is meanwhile
    void pause(int id, bool on) {
        QMutexLocker lock(&m_mutex);
        for (auto& s : m_slots)
            if (s->job.id == id && !s->job.finished()) { s->paused = on; s->job.paused = on; }
        m_wake.wakeAll();
    }
    // let a held job go (id), or all of them (0); they run in the order they were added
    void release(int id = 0) {
        QMutexLocker lock(&m_mutex);
        for (auto& s : m_slots)
            if (s->job.state == State::Held && (id == 0 || s->job.id == id)) s->job.state = State::Pending;
        m_wake.wakeAll();
    }
    // the answer to a job that asked: what to do with the place that is taken, for this one or for the rest of the job
    void resolve(int id, Policy answer, bool forTheRest) {
        QMutexLocker lock(&m_mutex);
        for (auto& s : m_slots)
            if (s->job.id == id && s->job.state == State::Conflict) {
                s->answer = answer;
                s->answered = true;
                if (forTheRest) s->job.policy = answer;
            }
        m_wake.wakeAll();
    }
    QList<Job> snapshot() {
        QMutexLocker lock(&m_mutex);
        QList<Job> out;
        for (auto& s : m_slots) out.append(s->job);
        return out;
    }
    void forget(int id) {                                           // one finished job, out of the list
        QMutexLocker lock(&m_mutex);
        m_slots.erase(std::remove_if(m_slots.begin(), m_slots.end(), [id](const std::unique_ptr<Slot>& s) { return s->job.id == id && s->job.finished(); }),
                      m_slots.end());
    }
    void clearFinished() {
        QMutexLocker lock(&m_mutex);
        m_slots.erase(std::remove_if(m_slots.begin(), m_slots.end(), [](const std::unique_ptr<Slot>& s) { return s->job.finished(); }),
                      m_slots.end());
    }
    bool idle() {
        QMutexLocker lock(&m_mutex);
        for (auto& s : m_slots) if (!s->job.finished() && s->job.state != State::Held) return false;   // a held job is not work under way
        return true;
    }
    int serial() { QMutexLocker lock(&m_mutex); return m_serial; }      // goes up whenever a job ends

private:
    struct Slot {
        Job job;
        std::atomic<bool> cancel{false}, paused{false};
        Policy answer = Policy::Skip;
        bool answered = false;
    };
    QMutex m_mutex;
    QWaitCondition m_wake;
    std::vector<std::unique_ptr<Slot>> m_slots;
    std::unique_ptr<QThread> m_thread;
    int m_nextId = 1, m_serial = 0;
    qint64 m_chunk = 1 << 20;
    bool m_quit = false;

    void run() {
        for (;;) {
            Slot* slot = nullptr;
            {
                QMutexLocker lock(&m_mutex);
                for (;;) {
                    if (m_quit) return;
                    for (auto& s : m_slots) if (s->job.state == State::Pending) { slot = s.get(); break; }
                    if (slot) break;
                    m_wake.wait(&m_mutex);
                }
                slot->job.state = State::Running;
            }
            execute(*slot);
            QMutexLocker lock(&m_mutex);
            Job& j = slot->job;
            if (slot->cancel) {
                j.state = State::Cancelled;
                j.message = j.results.isEmpty() ? "Cancelled" : QString("Cancelled; %1 already done").arg(j.results.size());
            } else if (!j.errors.isEmpty()) {
                j.state = State::Failed;
                j.message = j.errors.first() + (j.errors.size() > 1 ? QString(" (and %1 more)").arg(j.errors.size() - 1) : QString());
            } else {
                j.state = State::Done;
                j.message = j.skipped.isEmpty() ? "Done" : QString("Done; %1 skipped").arg(j.skipped.size());
            }
            j.current.clear();
            j.conflict.clear();
            m_serial++;
        }
    }

    // ------------------------------------------------------------------------------------------ reporting
    void with(Slot& s, const std::function<void(Job&)>& change) { QMutexLocker lock(&m_mutex); change(s.job); }
    void error(Slot& s, const QString& text) { with(s, [&](Job& j) { j.errors.append(text); }); }
    void advance(Slot& s, qint64 bytes, const QString& current = QString()) {
        QMutexLocker lock(&m_mutex);
        s.job.done += bytes;
        if (!current.isEmpty()) s.job.current = current;
        if (s.job.cancelAtBytes >= 0 && s.job.done >= s.job.cancelAtBytes) s.cancel = true;
    }
    // the place is taken: what now. Asks the window when the job has no standing answer.
    Policy decide(Slot& s, const QString& target) {
        QMutexLocker lock(&m_mutex);
        if (s.job.policy != Policy::Ask) return s.job.policy;
        s.job.state = State::Conflict;
        s.job.conflict = target;
        s.answered = false;
        while (!s.answered && !s.cancel && !m_quit) m_wake.wait(&m_mutex);
        s.job.state = State::Running;
        s.job.conflict.clear();
        return s.answered ? s.answer : Policy::Skip;
    }

    // ------------------------------------------------------------------------------------------ the work
    static qint64 measure(const QString& path, int* items, const std::atomic<bool>& cancel) {
        QFileInfo fi(path);
        (*items)++;
        if (fi.isSymLink() || !fi.isDir()) return fi.isSymLink() ? 0 : fi.size();
        qint64 sum = 0;
        const auto entries = QDir(path).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        for (const QFileInfo& child : entries) {
            if (cancel) break;
            sum += measure(child.absoluteFilePath(), items, cancel);
        }
        return sum;
    }

    // a paused job waits here, between two pieces of work, until it is let go on or cancelled
    static void rest(Slot& s) { while (s.paused && !s.cancel) QThread::msleep(30); }
    // how much room a folder's drive has left; ZORIA_FILES_FREE (tests) says it instead
    static qint64 roomIn(const QString& dir) {
        bool told = false;
        qint64 pretend = qEnvironmentVariable("ZORIA_FILES_FREE").toLongLong(&told);
        if (told) return pretend;
        QStorageInfo vol(dir);
        return vol.isValid() && vol.bytesTotal() > 0 ? vol.bytesAvailable() : -1;      // -1: not known, so not judged
    }
    static bool sameDrive(const QString& a, const QString& b) {
        struct stat x, y;
        return lstat(QFile::encodeName(a).constData(), &x) == 0 && stat(QFile::encodeName(b).constData(), &y) == 0 && x.st_dev == y.st_dev;
    }
    static QString sizeText(qint64 n) {
        if (n >= 1073741824LL) return QString::number(double(n) / 1073741824.0, 'f', 1) + " GB";
        if (n >= 1048576LL) return QString::number(double(n) / 1048576.0, 'f', 1) + " MB";
        if (n >= 1024LL) return QString::number(double(n) / 1024.0, 'f', 1) + " kB";
        return QString::number(n) + " B";
    }

    bool copyFile(Slot& s, const QString& src, const QString& dst) {
        QFile in(src), out(dst);
        if (!in.open(QIODevice::ReadOnly)) { error(s, "Cannot read " + src + ": " + in.errorString()); return false; }
        if (!out.open(QIODevice::WriteOnly | QIODevice::NewOnly)) { error(s, "Cannot write " + dst + ": " + out.errorString()); return false; }
        QByteArray buffer(int(m_chunk), Qt::Uninitialized);
        advance(s, 0, src);
        for (;;) {
            rest(s);
            if (s.cancel) { out.close(); QFile::remove(dst); return false; }
            qint64 n = in.read(buffer.data(), buffer.size());
            if (n < 0) { error(s, "Reading " + src + " failed: " + in.errorString()); out.close(); QFile::remove(dst); return false; }
            if (n == 0) break;
            if (out.write(buffer.constData(), n) != n) {
                error(s, "Writing " + dst + " failed: " + out.errorString());
                out.close(); QFile::remove(dst);
                return false;
            }
            advance(s, n);
        }
        // small files are only written here: a drive that filled up says so now, and not above
        if (!out.flush()) {
            error(s, "Writing " + dst + " failed: " + out.errorString());
            out.close(); QFile::remove(dst);
            return false;
        }
        out.setPermissions(in.permissions());
        out.setFileTime(QFileInfo(src).lastModified(), QFileDevice::FileModificationTime);
        out.close();
        if (out.error() != QFileDevice::NoError) {                  // a server may only say it at the end
            error(s, "Writing " + dst + " failed: " + out.errorString());
            QFile::remove(dst);
            return false;
        }
        return true;
    }

    // src to dst, which does not exist yet. Links stay links; what is neither a file, a folder nor a link is left out.
    bool copyTree(Slot& s, const QString& src, const QString& dst) {
        if (s.cancel) return false;
        QFileInfo fi(src);
        if (fi.isSymLink()) {
            std::error_code ec;
            auto to = std::filesystem::read_symlink(src.toStdString(), ec);
            if (!ec) std::filesystem::create_symlink(to, dst.toStdString(), ec);
            if (ec) { error(s, "Cannot copy the link " + src); return false; }
            with(s, [](Job& j) { j.itemsDone++; });
            return true;
        }
        if (fi.isDir()) {
            const QString why = notWhole(src);
            if (!why.isEmpty()) { error(s, why); return false; }
            if (!QDir().mkdir(dst)) { error(s, "Cannot make the folder " + dst); return false; }
            const auto entries = QDir(src).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
            for (const QFileInfo& child : entries)
                if (!copyTree(s, child.absoluteFilePath(), QDir(dst).filePath(child.fileName()))) return false;
            struct stat st;
            if (stat(QFile::encodeName(src).constData(), &st) == 0) {   // its time too: writing into it has changed that
                const timespec times[2] = {st.st_atim, st.st_mtim};
                utimensat(AT_FDCWD, QFile::encodeName(dst).constData(), times, 0);
            }
            QFile::setPermissions(dst, fi.permissions());
            with(s, [](Job& j) { j.itemsDone++; });
            return true;
        }
        if (!fi.isFile()) {
            // a copy may leave it out; anything else removes the original afterwards, and it would be gone
            if (s.job.kind != Kind::Copy) { error(s, src + " is not a file and cannot go to another drive"); return false; }
            with(s, [&](Job& j) { j.skipped.append(src + " (not a file)"); j.itemsDone++; });
            return true;
        }
        if (!copyFile(s, src, dst)) return false;
        with(s, [](Job& j) { j.itemsDone++; });
        return true;
    }

    bool toTrash(Slot& s, const QString& srcPath, QString* where = nullptr) {
        QFileInfo fi(srcPath);
        if (!fi.exists() && !fi.isSymLink()) { error(s, srcPath + " is not there any more"); return false; }
        TrashPlace place = trashFor(srcPath);                       // its own drive's Trash: a rename, nothing copied across
        QString filesDir = place.files, infoDir = place.info;
        QDir().mkpath(filesDir);
        QDir().mkpath(infoDir);
        // the Trash cannot go into itself, nor anything it lies in
        if (fi.isDir() && !fi.isSymLink() && (QFileInfo(filesDir).canonicalFilePath() + "/").startsWith(fi.canonicalFilePath() + "/")) {
            error(s, srcPath + " holds the Trash itself");
            return false;
        }
        // on a drive's Trash the place is written from the top of the drive, so it still holds when the drive is
        // mounted somewhere else
        QString was = fi.isSymLink() ? fi.absoluteFilePath() : QFileInfo(fi.absolutePath()).canonicalFilePath() + "/" + fi.fileName();
        QString written = place.top.isEmpty() ? fi.absoluteFilePath() : QDir(place.top).relativeFilePath(was);
        QString base = fi.fileName(), chosen = base;
        int dot = base.lastIndexOf('.');
        QString stem = dot > 0 ? base.left(dot) : base, ext = dot > 0 ? base.mid(dot) : QString();
        const int room = NameMax - int(qstrlen(".trashinfo"));      // the record's name is this one and its ending
        if (QFile::encodeName(ext).size() > 40) stem = base, ext.clear();
        chosen = fitted(stem, ext, room);
        for (int i = 2; there(filesDir + "/" + chosen) || there(infoDir + "/" + chosen + ".trashinfo"); ++i)
            chosen = fitted(stem, "." + QString::number(i) + ext, room);
        QString infoPath = infoDir + "/" + chosen + ".trashinfo";
        QFile info(infoPath);
        if (!info.open(QIODevice::WriteOnly | QIODevice::NewOnly)) { error(s, "Cannot write the Trash's record for " + base); return false; }
        info.write("[Trash Info]\nPath=" + QUrl::toPercentEncoding(written, "/") + "\nDeletionDate=" +
                   QDateTime::currentDateTime().toString("yyyy-MM-ddTHH:mm:ss").toUtf8() + "\n");
        info.close();
        QString dstPath = filesDir + "/" + chosen;
        if (where) *where = dstPath;
        if (moveTo(srcPath, dstPath)) return true;
        if (copyInstead(errno) && copyTree(s, srcPath, dstPath)) {      // another filesystem
            if (removeTree(srcPath)) return true;
            // part of it may be gone already: what the Trash has is whole, and stays
            error(s, base + " is in the Trash, but the original could not be removed");
            return false;
        }
        removeTree(dstPath);
        QFile::remove(infoPath);
        if (!s.cancel) error(s, "Cannot move " + base + " to the Trash");
        return false;
    }

    // one of a copy's or a move's sources into the folder
    void place(Slot& s, const QString& src, qint64 size, bool move) {
        const QString destDir = s.job.dest;
        QFileInfo sfi(src);
        if (!sfi.exists() && !sfi.isSymLink()) { error(s, src + " is not there any more"); return; }
        const QString fileName = sfi.fileName();
        if (fileName.isEmpty() || fileName == "." || fileName == "..") { error(s, "\"" + src + "\" is not a file or a folder by name"); return; }
        QString target = QDir(destDir).filePath(fileName);
        const bool sameFolder = QFileInfo(sfi.absolutePath()).canonicalFilePath() == QFileInfo(destDir).canonicalFilePath();
        if (move && sameFolder) { with(s, [&](Job& j) { j.skipped.append(fileName + " (already here)"); j.done += size; }); return; }
        if (sfi.isDir() && !sfi.isSymLink()) {
            QString inner = QFileInfo(destDir).canonicalFilePath() + "/", outer = sfi.canonicalFilePath() + "/";
            if (inner.startsWith(outer)) { error(s, "Cannot put the folder " + fileName + " inside itself"); return; }
        }
        bool replace = false;
        if (there(target)) {
            Policy p = (!move && sameFolder) ? Policy::KeepBoth : decide(s, target);     // a copy beside itself: a duplicate
            if (s.cancel) return;
            if (p == Policy::Skip || p == Policy::Ask) { with(s, [&](Job& j) { j.skipped.append(fileName); j.done += size; }); return; }
            if (p == Policy::KeepBoth) target = uniqueSibling(destDir, fileName);
            else replace = true;
        }
        // The new one is made whole beside its place first (a rename when it is a move within one filesystem, a copy
        // otherwise). Only then does a replaced one go to the Trash, so a copy that fails or is cancelled has cost nothing.
        const QString part = uniqueSibling(destDir, madeAs(fileName, "part", s.job.id));   // what is there already is never ours to remove
        const bool renamed = move && moveTo(src, part);
        if (renamed) with(s, [&](Job& j) { j.done += size; });
        else if (move && !copyInstead(errno)) { error(s, "Cannot move " + fileName + ": " + QString::fromLocal8Bit(strerror(errno))); return; }
        else if (!copyTree(s, src, part)) { removeTree(part); return; }
        auto undo = [&] { if (renamed) moveTo(part, src); else removeTree(part); };
        if (s.cancel) { undo(); return; }
        QString old;                                                // where the replaced one is, once it is in the Trash
        if (replace && there(target)) {
            if (!toTrash(s, target, &old)) { undo(); return; }
        }
        const QString oldPlace = target;
        if (there(target)) target = uniqueSibling(destDir, fileName);                   // taken in the meantime: both stay
        if (!moveTo(part, target)) {
            undo();
            const QString record = old.isEmpty() ? QString() : trashInfoOf(old);
            if (!old.isEmpty() && moveTo(old, oldPlace) && !record.isEmpty()) QFile::remove(record);   // the replaced one is back as it was
            error(s, "Cannot finish " + target);
            return;
        }
        if (!old.isEmpty()) with(s, [&](Job& j) { j.replaced.append(old); j.replaced.append(oldPlace); });
        if (move && !renamed && !removeTree(src)) error(s, fileName + " was copied, but the original could not be removed");
        with(s, [&](Job& j) { j.results.append(target); j.moves.append(src); j.moves.append(target); });
    }

    // what no job may move away, trash or delete: the root, your home, and anything your home is inside
    static bool guarded(const QString& path) {
        QFileInfo fi(path);
        if (fi.isSymLink()) return false;                           // a link is only a link
        QString real = fi.canonicalFilePath(), home = QFileInfo(QDir::homePath()).canonicalFilePath();
        if (real.isEmpty()) return false;
        return real == "/" || real == home || home.startsWith(real + "/");
    }

    bool erase(Slot& s, const QString& path, bool fromTrash = false) {
        rest(s);
        if (s.cancel) return false;
        QFileInfo fi(path);
        if (fi.isDir() && !fi.isSymLink()) {
            if (fromTrash) makeWritable(path);                      // thrown away already: a read-only folder does not keep the Trash full
            const auto entries = QDir(path).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
            for (const QFileInfo& child : entries)
                if (!erase(s, child.absoluteFilePath(), fromTrash)) return false;
            if (!QDir().rmdir(path)) { error(s, "Cannot remove the folder " + path); return false; }
        } else if ((fi.exists() || fi.isSymLink()) && !QFile::remove(path)) {
            error(s, "Cannot remove " + path);
            return false;
        }
        with(s, [&](Job& j) { j.itemsDone++; j.current = path; });
        return true;
    }

    // a program, waited for; cancelling ends it
    bool runProgram(Slot& s, const QString& program, const QStringList& args, const QString& cwd) {
        QProcess p;
        p.setWorkingDirectory(cwd);
        p.setProcessChannelMode(QProcess::MergedChannels);
        // no one is there to answer: a locked archive's question must fail, not wait for ever (in a session of its own
        // the program finds no terminal to ask at either)
        p.setStandardInputFile(QProcess::nullDevice());
        p.setUnixProcessParameters(QProcess::UnixProcessFlag::CreateNewSession);
        p.start(program, args);
        if (!p.waitForStarted(5000)) { error(s, "Cannot start " + program); return false; }
        while (!p.waitForFinished(100)) {
            if (s.cancel) { p.kill(); p.waitForFinished(3000); return false; }
            if (p.state() == QProcess::NotRunning) break;
        }
        if (p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0) return true;
        const QString said = QString::fromUtf8(p.readAll()).trimmed();
        if (said.contains("passphrase", Qt::CaseInsensitive) || said.contains("password", Qt::CaseInsensitive)) {
            error(s, "The archive is locked with a password: open it in an archive program");
            return false;
        }
        QString tail = said.right(240);
        error(s, program + " failed" + (tail.isEmpty() ? QString() : ": " + tail));
        return false;
    }
    static bool have(const char* program) { return !QStandardPaths::findExecutable(program).isEmpty(); }

    void extract(Slot& s) {
        const QString archive = s.job.sources.value(0), destDir = s.job.dest;
        QString stem = QFileInfo(archive).fileName();
        for (const char* ext : {".tar.gz", ".tar.xz", ".tar.bz2", ".tar.zst", ".tgz", ".txz", ".tbz2", ".tzst", ".zip", ".tar", ".7z", ".rar", ".iso"})
            if (stem.endsWith(ext, Qt::CaseInsensitive)) { stem.chop(int(qstrlen(ext))); break; }
        if (stem.isEmpty()) stem = "archive";
        const QString work = uniqueSibling(destDir, madeAs(stem, "extract", s.job.id));
        if (!QDir().mkdir(work)) { error(s, "Cannot write in " + destDir); return; }
        with(s, [&](Job& j) { j.current = archive; });
        bool zip = archive.endsWith(".zip", Qt::CaseInsensitive), ok = false;
        if (have("bsdtar")) ok = runProgram(s, "bsdtar", {"-xf", archive, "-C", work}, destDir);
        else if (zip && have("unzip")) ok = runProgram(s, "unzip", {"-q", archive, "-d", work}, destDir);
        else if ((archive.endsWith(".7z", Qt::CaseInsensitive) || archive.endsWith(".rar", Qt::CaseInsensitive)) && have("7z"))
            ok = runProgram(s, "7z", {"x", "-y", "-o" + work, archive}, destDir);
        else if (!zip && have("tar")) ok = runProgram(s, "tar", {"-xf", archive, "-C", work}, destDir);
        else if (have("ark")) ok = runProgram(s, "ark", {"--batch", "--destination", work, archive}, destDir);
        else error(s, "No program here can unpack " + QFileInfo(archive).fileName());
        if (!ok) { removeTree(work); return; }
        // one thing inside: that thing, under its own name; otherwise a folder named after the archive
        const auto entries = QDir(work).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        QString target;
        if (entries.size() == 1) {
            target = uniqueSibling(destDir, entries.first().fileName());
            if (!moveTo(entries.first().absoluteFilePath(), target)) { error(s, "Cannot finish " + target); removeTree(work); return; }
            removeTree(work);
        } else {
            target = uniqueSibling(destDir, stem);
            if (!moveTo(work, target)) { error(s, "Cannot finish " + target); removeTree(work); return; }
        }
        with(s, [&](Job& j) { j.results.append(target); });
    }

    void compress(Slot& s) {
        QFileInfo out(s.job.dest);
        const QString destDir = out.absolutePath();
        if (s.job.sources.isEmpty()) return;
        const QString base = QFileInfo(s.job.sources.first()).absolutePath();
        QStringList rels;
        for (const QString& p : s.job.sources) rels.append(QDir(base).relativeFilePath(p));
        // in a hidden folder of its own: zip keeps a file of its own beside the archive while it works, and one that is
        // stopped leaves it there
        const QString work = uniqueSibling(destDir, madeAs(out.fileName(), "part", s.job.id));
        if (!QDir().mkdir(work)) { error(s, "Cannot write in " + destDir); return; }
        const QString part = QDir(work).filePath(out.fileName());
        with(s, [&](Job& j) { j.current = out.fileName(); });
        bool ok = false;
        if (out.fileName().endsWith(".zip", Qt::CaseInsensitive)) {
            if (have("zip")) ok = runProgram(s, "zip", QStringList{"-q", "-r", "-y", part, "--"} + rels, base);
            else if (have("bsdtar")) ok = runProgram(s, "bsdtar", QStringList{"-a", "-cf", part, "--format", "zip", "--"} + rels, base);
            else error(s, "No program here can make a zip archive");
        } else {
            QString how = out.fileName().endsWith(".tar", Qt::CaseInsensitive) ? "-cf" :
                          out.fileName().endsWith("xz", Qt::CaseInsensitive) ? "-cJf" :
                          out.fileName().endsWith("zst", Qt::CaseInsensitive) ? "--zstd -cf" : "-czf";
            ok = runProgram(s, "tar", how.split(' ') + QStringList{part, "--"} + rels, base);
        }
        if (!ok || !there(part)) { removeTree(work); return; }
        QString target = uniqueSibling(destDir, out.fileName());
        const bool placed = moveTo(part, target);
        removeTree(work);
        if (!placed) { error(s, "Cannot finish " + target); return; }
        with(s, [&](Job& j) { j.results.append(target); });
    }

    // a link fetched by curl into a hidden folder of its own (curl names the file, after the server's word if it gives
    // one), then moved beside the rest under a name nothing has: never over a file, never half a file in view
    void download(Slot& s) {
        const QString link = s.job.sources.value(0), destDir = s.job.dest;
        const QUrl url(link);
        if (!url.isValid() || (url.scheme() != "http" && url.scheme() != "https")) { error(s, "Not an HTTP or HTTPS link: " + link); return; }
        if (!have("curl")) { error(s, "Downloading needs curl"); return; }
        if (!QFileInfo(destDir).isDir() && !QDir().mkpath(destDir)) { error(s, "Cannot write in " + destDir); return; }
        const QString work = uniqueSibling(destDir, madeAs(QString(), "download", s.job.id));
        if (!QDir().mkdir(work)) { error(s, "Cannot write in " + destDir); return; }
        const QString named = linkName(link);
        with(s, [&](Job& j) { j.current = named; j.items = 1; });
        QStringList args{"-fsSL", "--proto", "=http,https", "--proto-redir", "=http,https", "--max-redirs", "10"};
        if (url.fileName().isEmpty()) args << "-o" << (named.isEmpty() ? QString("download") : named);
        else args << "-O" << "-J";
        args << "--" << link;
        QProcess p;
        p.setWorkingDirectory(work);
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start("curl", args);
        if (!p.waitForStarted(5000)) { error(s, "Cannot start curl"); removeTree(work); return; }
        auto got = [&] {
            qint64 n = 0;
            for (const QFileInfo& f : QDir(work).entryInfoList(QDir::Files | QDir::Hidden)) n += f.size();
            return n;
        };
        while (!p.waitForFinished(200)) {
            if (s.cancel) { p.kill(); p.waitForFinished(3000); removeTree(work); return; }
            if (p.state() == QProcess::NotRunning) break;
            const qint64 n = got();
            with(s, [&](Job& j) { j.done = n; });
        }
        if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
            QString tail = QString::fromUtf8(p.readAll()).trimmed().right(240);
            error(s, "The download failed" + (tail.isEmpty() ? QString() : ": " + tail));
            removeTree(work);
            return;
        }
        const auto files = QDir(work).entryInfoList(QDir::Files | QDir::Hidden);
        if (files.size() != 1) { error(s, "The download left nothing to keep"); removeTree(work); return; }
        const QString target = uniqueSibling(destDir, files.first().fileName());
        if (!moveTo(files.first().absoluteFilePath(), target)) { error(s, "Cannot finish " + target); removeTree(work); return; }
        removeTree(work);
        with(s, [&](Job& j) { j.done = j.total = QFileInfo(target).size(); j.itemsDone = 1; j.results.append(target); });
    }

    void execute(Slot& s) {
        const Job job = s.job;        // what was asked; the slot's copy takes the reports
        switch (job.kind) {
            case Kind::Copy:
            case Kind::Move: {
                if (!QFileInfo(job.dest).isDir()) { error(s, job.dest + " is not a folder"); return; }
                QList<qint64> sizes;
                qint64 total = 0;
                int items = 0;
                for (const QString& src : job.sources) {            // what may not be moved is not even walked
                    sizes.append(job.kind == Kind::Move && guarded(src) ? 0 : measure(src, &items, s.cancel));
                    total += sizes.last();
                }
                with(s, [&](Job& j) { j.total = total; j.items = items; });
                // Is there room? Asked before anything is written, so a copy that cannot fit does not fill the drive and
                // then fail. A move within one drive needs none.
                qint64 need = 0;
                for (int i = 0; i < job.sources.size(); ++i)
                    if (job.kind == Kind::Copy || !sameDrive(job.sources[i], job.dest)) need += sizes[i];
                qint64 room = need > 0 ? roomIn(job.dest) : -1;
                if (room >= 0 && need > room) {
                    error(s, QString("Not enough room in %1: %2 needed, %3 free").arg(QFileInfo(job.dest).fileName().isEmpty() ? job.dest : QFileInfo(job.dest).fileName(),
                                                                                    sizeText(need), sizeText(room)));
                    return;
                }
                for (int i = 0; i < job.sources.size() && !s.cancel; ++i) {
                    if (job.kind == Kind::Move && guarded(job.sources[i])) { error(s, job.sources[i] + " is not to be moved"); continue; }
                    place(s, job.sources[i], sizes[i], job.kind == Kind::Move);
                }
                return;
            }
            case Kind::Trash:
                with(s, [&](Job& j) { j.items = int(job.sources.size()); });
                for (const QString& src : job.sources) {
                    if (s.cancel) return;
                    with(s, [&](Job& j) { j.current = src; });
                    if (guarded(src)) { error(s, src + " is not to be trashed"); continue; }
                    QString where;
                    if (toTrash(s, src, &where)) with(s, [&](Job& j) { j.results.append(src); j.moves.append(src); j.moves.append(where); });
                    with(s, [](Job& j) { j.itemsDone = int(j.results.size()); });
                }
                return;
            case Kind::Delete: {
                int items = 0;
                for (const QString& src : job.sources) if (!guarded(src)) measure(src, &items, s.cancel);
                with(s, [&](Job& j) { j.items = items; });
                for (int i = 0; i < job.sources.size() && !s.cancel; ++i)
                    if (guarded(job.sources[i]) || job.sources[i].trimmed().isEmpty()) error(s, "\"" + job.sources[i] + "\" is not to be deleted");
                    else if (erase(s, job.sources[i], !job.extra.value(i).isEmpty())) {
                        if (!job.extra.value(i).isEmpty()) QFile::remove(job.extra[i]);
                        with(s, [&](Job& j) { j.results.append(job.sources[i]); });
                    }
                return;
            }
            case Kind::Restore:
                with(s, [&](Job& j) { j.items = int(job.sources.size()); });
                for (int i = 0; i < job.sources.size() && !s.cancel; ++i) {
                    QFileInfo home(job.extra.value(i));
                    if (job.extra.value(i).isEmpty()) { error(s, QFileInfo(job.sources[i]).fileName() + " has no record of where it was"); continue; }
                    QDir().mkpath(home.absolutePath());
                    QString target = uniqueSibling(home.absolutePath(), home.fileName());      // its place taken since: both stay
                    QString infoBefore = trashInfoOf(job.sources[i]);                          // looked up before it moves away
                    bool ok = moveTo(job.sources[i], target);
                    if (!ok) {
                        const bool across = copyInstead(errno);
                        const QString part = uniqueSibling(home.absolutePath(), madeAs(home.fileName(), "part", job.id));
                        ok = across && copyTree(s, job.sources[i], part) && moveTo(part, target);
                        if (!ok) { removeTree(part); if (!s.cancel) error(s, "Cannot restore " + home.fileName()); }
                        else if (!removeTree(job.sources[i])) { error(s, home.fileName() + " is back, but the one it was copied from could not be removed"); infoBefore.clear(); }
                    }
                    if (ok) {
                        // the Trash's record goes with what came out of the Trash, and only then: a restore is also how
                        // an undo puts a moved file back, and that has no record to lose
                        QFile::remove(infoBefore);
                        with(s, [&](Job& j) { j.results.append(target); j.itemsDone++; j.moves.append(job.sources[i]); j.moves.append(target); });
                    }
                }
                return;
            case Kind::Extract: extract(s); return;
            case Kind::Compress: compress(s); return;
            case Kind::Download: download(s); return;
        }
    }
};

}  // namespace fq
