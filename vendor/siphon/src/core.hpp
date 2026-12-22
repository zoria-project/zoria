// core.hpp — SIPHON's queue: what is fetched, a few at a time, by yt-dlp, aria2 or curl. No window here; whoever shows it
// or asks for it is told through `changed`. Each downloader is a process group of its own, so stopping one stops
// what it started too (ffmpeg), and none outlives SIPHON.
#pragma once
#include "rules.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>

#include <csignal>
#include <functional>
#include <memory>
#include <vector>

#include <sys/prctl.h>
#include <unistd.h>

namespace siphon {

struct Settings {
    QString dir;                                                      // "": the desktop's Downloads
    int parallel = 2;
    static QString path() { return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/siphon/siphon.json"; }
    void take(const QJsonObject& o) {
        if (o["dir"].isString()) dir = o["dir"].toString();
        if (o["parallel"].isDouble()) parallel = std::clamp(o["parallel"].toInt(), 1, 16);
    }
    void load() { QFile f(path()); if (f.open(QIODevice::ReadOnly)) take(QJsonDocument::fromJson(f.readAll()).object()); }
    bool save() const {
        QDir().mkpath(QFileInfo(path()).path());
        QSaveFile f(path());
        return f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(QJsonObject{{"dir", dir}, {"parallel", parallel}}).toJson()) > 0 && f.commit();
    }
    QString folder() const {
        if (dir.isEmpty()) return QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
        return QDir::cleanPath(dir.startsWith("~/") ? QDir::homePath() + dir.mid(1) : QDir::isAbsolutePath(dir) ? dir : QDir::homePath() + "/" + dir);
    }
};

struct Job {
    int id = 0;
    QString key, url, mode = "auto", tool, title, speed, eta, size, file, status = "queued";      // running, stopping, done, failed, cancelled
    rules::Part part;
    double pct = -1;
    QStringList lines;                                                // the last ones it said that are no progress
    QProcess* proc = nullptr;
    bool active() const { return status == "running" || status == "stopping"; }
    bool pending() const { return active() || status == "queued"; }
    QJsonObject json() const {
        return {{"id", id}, {"key", key}, {"url", url}, {"mode", mode}, {"tool", tool}, {"title", title}, {"pct", pct}, {"speed", speed}, {"eta", eta}, {"size", size},
                {"file", file}, {"status", status}, {"part", part.label}, {"said", rules::why(lines)}};
    }
};

// What a pasted link leads to, asked of its site before anything is fetched: a recording's title and how long it is.
class Probe {
public:
    std::function<void(const QString& url, const QString& title, qint64 ms)> found;      // ms 0: no recording with a length
    Probe() { m_wait.setSingleShot(true); m_wait.setInterval(500); QObject::connect(&m_wait, &QTimer::timeout, &m_wait, [this] { start(); }); }
    ~Probe() { stop(); }
    bool asking() const { return m_proc || m_wait.isActive(); }
    void ask(const QString& url) { stop(); m_url = url; m_wait.start(); }
    void stop() {
        m_wait.stop();
        if (!m_proc) return;
        QProcess* p = std::exchange(m_proc, nullptr);
        p->disconnect();
        if (p->processId() > 0) ::kill(-pid_t(p->processId()), SIGKILL);
        p->waitForFinished(500);
        p->deleteLater();
    }
private:
    QTimer m_wait;
    QString m_url;
    QProcess* m_proc = nullptr;
    void start() {
        auto* p = m_proc = new QProcess;
        const pid_t me = getpid();
        p->setChildProcessModifier([me] { setpgid(0, 0); prctl(PR_SET_PDEATHSIG, SIGTERM); if (getppid() != me) _exit(1); });
        p->setStandardInputFile(QProcess::nullDevice());
        p->setStandardErrorFile(QProcess::nullDevice());
        auto over = [this, p] {
            if (m_proc != p) return;
            const QJsonObject o = QJsonDocument::fromJson(p->readAllStandardOutput().trimmed()).object();
            m_proc = nullptr;
            p->deleteLater();
            const double s = o["is_live"].toBool() ? 0 : o["duration"].toDouble();
            if (found) found(m_url, o["title"].toString(), s > 0 && s < 360000000 ? qint64(s * 1000) : 0);
        };
        QObject::connect(p, &QProcess::finished, p, over);
        QObject::connect(p, &QProcess::errorOccurred, p, [p, over](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) QTimer::singleShot(0, p, over); });
        QTimer::singleShot(30000, p, [p] { ::kill(-pid_t(p->processId()), SIGKILL); });
        p->start("yt-dlp", {"--no-playlist", "--skip-download", "--no-warnings", "--print", "%(.{title,duration,is_live})j", m_url});
    }
};

class Core {
public:
    Settings set;
    QStringList has;
    std::vector<std::unique_ptr<Job>> jobs;
    std::function<void()> changed = [] {};
    std::function<void(const Job&)> ended = [](const Job&) {};        // done or failed

    Core() {
        set.load();
        look();
        m_soon.setSingleShot(true);
        m_soon.setInterval(250);                                      // a downloader talks faster than anyone reads
        QObject::connect(&m_soon, &QTimer::timeout, &m_soon, [this] { changed(); });
    }
    ~Core() {
        changed = [] {};
        for (auto& j : jobs) if (j->proc) { j->proc->disconnect(); end(*j, SIGTERM); }
        for (auto& j : jobs) if (j->proc) { if (!j->proc->waitForFinished(2000)) end(*j, SIGKILL); j->proc->waitForFinished(500); delete j->proc; }
    }
    void look() { has.clear(); for (const char* t : {"yt-dlp", "aria2c", "curl", "ffmpeg"}) if (!QStandardPaths::findExecutable(t).isEmpty()) has << t; }

    rules::Part part(const QString& from, const QString& to) const {
        if (!has.contains("yt-dlp") || !has.contains("ffmpeg")) { rules::Part p; p.error = "A part needs yt-dlp and ffmpeg"; return p; }
        return rules::part(from, to);
    }
    // the job's number; 0 when the link or the part is no good
    int add(const QString& link, const QString& mode = "auto", const QString& from = {}, const QString& to = {}) {
        const QString url = link.trimmed(), m = QStringList{"video", "audio", "file"}.contains(mode) ? mode : QString("auto");
        if (!rules::link(url)) return 0;
        auto j = std::make_unique<Job>();
        if (!from.trimmed().isEmpty() || !to.trimmed().isEmpty()) {
            j->part = part(from, to);
            if (!j->part.error.isEmpty() || m == "file" || !url.startsWith("http", Qt::CaseInsensitive)) return 0;
        }
        const int id = j->id = ++m_last;
        j->url = url, j->mode = m;
        j->title = QString(url).remove(QRegularExpression("^https?://", QRegularExpression::CaseInsensitiveOption)).left(80);
        jobs.push_back(std::move(j));
        ready(*jobs.back());
        pump();
        return id;
    }
    void cancel(int id) {
        Job* j = byId(id);
        if (!j || !j->key.isEmpty()) return;                          // another program's: only listed here
        if (j->status == "queued") j->status = "cancelled";
        else if (j->status == "running" && j->proc) {
            j->status = "stopping", j->speed.clear(), j->eta.clear();
            end(*j, SIGTERM);
            QTimer::singleShot(2000, j->proc, [this, id] { if (Job* k = byId(id); k && k->status == "stopping") end(*k, SIGKILL); });
        } else return;
        changed();
    }
    void retry(int id) {
        Job* j = byId(id);
        if (!j || (j->status != "failed" && j->status != "cancelled")) return;
        j->key.clear();                                               // reported by another program: fetched here now
        j->status = "queued", j->pct = -1, j->speed = j->eta = j->size = j->file = QString(), j->lines.clear();
        look();
        ready(*j);
        pump();
    }
    void forget(int id) { drop([id](const Job& j) { return j.id == id; }); }
    void clearFinished() { drop([](const Job&) { return true; }); }
    // a download another program runs and tells of (key "dragnet:3"), listed with the others
    void report(const QJsonObject& o) {
        const QString key = o["key"].toString(), status = o["status"].toString();
        if (key.isEmpty() || !QStringList{"running", "done", "failed", "cancelled"}.contains(status)) return;
        Job* j = nullptr;
        for (auto& k : jobs) if (k->key == key) j = k.get();
        if (!j) {
            jobs.push_back(std::make_unique<Job>());
            j = jobs.back().get();
            j->id = ++m_last, j->key = key, j->url = o["url"].toString(), j->tool = key.section(':', 0, 0), j->status = "running";
            j->title = j->url;
        }
        if (const QString t = o["title"].toString(); !t.isEmpty()) j->title = t;
        if (const QString s = o["size"].toString(); !s.isEmpty()) j->size = s;
        if (const QString f = o["file"].toString(); !f.isEmpty()) j->file = f;
        j->pct = status == "done" ? 1 : rules::share(o["pct"].toDouble(-1));
        const bool over = j->status != status && (status == "done" || status == "failed");
        j->status = status;
        if (over) ended(*j);
        changed();
    }
    Job* byId(int id) { for (auto& j : jobs) if (j->id == id) return j.get(); return nullptr; }
    int running() const { return int(std::count_if(jobs.begin(), jobs.end(), [](const auto& j) { return j->active(); })); }
    int waiting() const { return int(std::count_if(jobs.begin(), jobs.end(), [](const auto& j) { return j->status == "queued"; })); }
    bool busy() const { return running() + waiting() > 0; }
    // one thing asked for, as the desktop and a second SIPHON say it
    QJsonObject ask(const QJsonObject& o) {
        const QString d = o["do"].toString();
        const int id = o["id"].toInt();
        if (d == "add") return {{"id", add(o["url"].toString(), o["mode"].toString(), o["from"].toString(), o["to"].toString())}};
        if (d == "cancel") cancel(id);
        else if (d == "retry") retry(id);
        else if (d == "forget") forget(id);
        else if (d == "clear") clearFinished();
        else if (d == "report") report(o);
        else if (d == "set") setSettings(o);
        else if (d != "state") return {{"error", "not known: " + d}};
        return json();
    }
    void setSettings(const QJsonObject& o) { set.take(o); set.save(); pump(); }
    QJsonObject json() const {
        QJsonArray list;
        for (auto& j : jobs) list.append(j->json());
        return {{"jobs", list}, {"running", running()}, {"queued", waiting()}, {"dir", set.folder()}, {"tools", QJsonArray::fromStringList(has)}};
    }

private:
    int m_last = 0;
    QTimer m_soon;

    static void end(const Job& j, int sig) { if (const qint64 p = j.proc->processId(); p > 0) ::kill(-pid_t(p), sig); }
    template <class F> void drop(F which) {
        const size_t was = jobs.size();
        jobs.erase(std::remove_if(jobs.begin(), jobs.end(), [&](const auto& j) { return !j->pending() && which(*j); }), jobs.end());
        if (jobs.size() != was) changed();
    }
    void ready(Job& j) {
        j.tool = j.part.whole() ? rules::toolFor(j.url, j.mode, has) : QString("yt-dlp");
        if (j.tool.isEmpty()) j.status = "failed", j.lines = QStringList{"Nothing here can fetch this link: install yt-dlp or aria2"};
    }
    void pump() {
        int own = 0;                                                  // another program's downloads take no place here
        for (auto& j : jobs) own += j->active() && j->key.isEmpty();
        for (size_t i = 0; i < jobs.size() && own < set.parallel; ++i) if (jobs[i]->status == "queued") { start(*jobs[i]); own += jobs[i]->active(); }
        changed();
    }
    void start(Job& j) {
        const QString dir = set.folder();
        if (!QDir().mkpath(dir)) { j.status = "failed", j.lines = QStringList{"The folder cannot be made: " + dir}; ended(j); return; }
        j.status = "running";
        auto* p = j.proc = new QProcess;
        const int id = j.id;
        const pid_t me = getpid();
        p->setChildProcessModifier([me] { setpgid(0, 0); prctl(PR_SET_PDEATHSIG, SIGTERM); if (getppid() != me) _exit(1); });
        p->setWorkingDirectory(dir);
        p->setStandardInputFile(QProcess::nullDevice());
        p->setProcessChannelMode(QProcess::MergedChannels);
        auto rest = std::make_shared<QByteArray>();
        auto read = [this, p, id, rest](bool last) {
            *rest += p->readAll();
            for (;;) {                                                // curl's bar comes line by line on \r
                const auto at = std::find_if(rest->begin(), rest->end(), [](char c) { return c == '\n' || c == '\r'; });
                if (at == rest->end()) break;
                const qsizetype n = at - rest->begin();
                said(id, QString::fromUtf8(rest->left(n)));
                rest->remove(0, n + 1);
            }
            if (last || rest->size() > 65536) { said(id, QString::fromUtf8(*rest)); rest->clear(); }
        };
        QObject::connect(p, &QProcess::readyRead, p, [read] { read(false); });
        QObject::connect(p, &QProcess::finished, p, [this, p, id, read](int code, QProcess::ExitStatus how) { read(true); over(id, p, how == QProcess::NormalExit ? code : 128); });
        QObject::connect(p, &QProcess::errorOccurred, p, [this, p, id](QProcess::ProcessError e) {
            if (e == QProcess::FailedToStart) { said(id, p->errorString()); QTimer::singleShot(0, p, [this, p, id] { over(id, p, 127); }); }
        });
        QStringList argv = rules::command(j.tool, j.url, j.mode, j.part, dir);
        const QString program = argv.takeFirst();
        p->start(program, argv);
    }
    void said(int id, QString line) {
        Job* j = byId(id);
        if (!j || j->status != "running") return;
        static const QRegularExpression colour("\x1b\\[[0-9;]*[A-Za-z]"), complete(R"(Download complete:\s+(.+)$)");
        line = line.remove(colour).trimmed();
        if (line.isEmpty()) return;
        if (const auto p = rules::progress(line); p.is) {
            j->pct = p.pct;
            if (p.sized) j->speed = p.speed, j->eta = p.eta, j->size = p.size;
        } else if (line.startsWith("TITLE ")) j->title = line.mid(6);
        else if (line.startsWith("FILE ")) {
            const QString f = line.mid(5);
            j->file = QDir::isAbsolutePath(f) ? f : set.folder() + "/" + f;
            if (j->tool != "yt-dlp") j->title = QFileInfo(f).fileName();
        } else if (const auto m = complete.match(line); m.hasMatch()) j->file = m.captured(1), j->title = QFileInfo(j->file).fileName();
        else {
            j->lines << line.left(400);
            if (j->lines.size() > 60) j->lines.removeFirst();
        }
        if (!m_soon.isActive()) m_soon.start();
    }
    void over(int id, QProcess* p, int code) {
        Job* j = byId(id);
        p->deleteLater();
        if (!j || j->proc != p) return;
        if (p->processId() > 0) end(*j, SIGTERM);
        j->proc = nullptr, j->speed.clear(), j->eta.clear();
        if (j->status == "stopping") j->status = "cancelled", j->pct = -1;
        else if (code == 0) j->status = "done", j->pct = 1;
        else { j->status = "failed"; if (j->lines.isEmpty()) j->lines << QString("%1 ended with %2").arg(j->tool).arg(code); }
        if (j->status != "cancelled") ended(*j);
        pump();
    }
};

}  // namespace siphon
