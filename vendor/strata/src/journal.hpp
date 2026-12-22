// journal.hpp — what STRATA shows, read from the files where it is kept, on this computer only:
//   $XDG_STATE_HOME/zoria/strata/YYYY-MM-DD.json   the record of a day: which application was in front and when, what played,
//                                                  the notes saved. A desktop writes it (ZORIA's shell); STRATA only forgets
//   $XDG_STATE_HOME/zoria/strata/duties.json       tasks and habits. Both write it, so it is read again before each change
//   ~/Documents/Journal/YYYY-MM-DD.md              your own words for a day
// Times are seconds since that day's midnight; days are "YYYY-MM-DD".
#pragma once
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QTimer>
#include <algorithm>
#include <functional>
#include <optional>

namespace strata {

inline QString keyOf(QDate d) { return d.toString("yyyy-MM-dd"); }
inline QDate dateOf(const QString& k) { return QDate::fromString(k, "yyyy-MM-dd"); }
inline bool isDay(const QString& k) { return k.size() == 10 && dateOf(k).isValid(); }
inline int secs(QTime t = QTime::currentTime()) { return t.msecsSinceStartOfDay() / 1000; }
inline QString hm(int s) { return QString("%1:%2").arg(s / 3600 % 24, 2, 10, QChar('0')).arg(s % 3600 / 60, 2, 10, QChar('0')); }
inline QString mins(int s) { int m = qRound(s / 60.0); if (m < 60) return QString("%1 min").arg(std::max(1, m)); return QString("%1 h %2 min").arg(m / 60).arg(m % 60); }
inline QString brief(int s) { const int m = qRound(s / 60.0); return s <= 0 ? QString() : m >= 60 ? QString("%1 h %2").arg(m / 60).arg(m % 60, 2, 10, QChar('0')) : QString::number(m); }

struct Span { QString app; int s = 0, e = 0; };
struct Play { QString text, artist, track; int s = 0, e = 0; };
struct Note { QString name; int s = 0; };
struct Event { QString title, place; QDateTime start, end; bool allDay = false; };
struct Lane { QString app; int s = 0; bool rest = false; QStringList apps; };
struct Block { QString app; int s = 0, e = 0, lane = 0; };

// The applications as rows: the five with the most time each have one, whatever else was in front shares the last.
inline QList<Lane> lanesOf(const QHash<QString, int>& t) {
    QList<Lane> all;
    for (auto i = t.begin(); i != t.end(); ++i) all << Lane{i.key(), i.value(), false, {i.key()}};
    std::sort(all.begin(), all.end(), [](const Lane& a, const Lane& b) { return a.s != b.s ? a.s > b.s : a.app < b.app; });
    if (all.size() <= 6) return all;
    Lane rest{QString("other (%1)").arg(all.size() - 5), 0, true, {}};
    for (int i = 5; i < all.size(); ++i) rest.s += all[i].s, rest.apps << all[i].app;
    return all.mid(0, 5) << rest;
}

struct Day {
    QList<Span> apps;
    QList<Play> music;
    QList<Note> notes;
    static Day of(const QJsonObject& o) {
        Day d;
        for (const auto& v : o["apps"].toArray()) { const auto x = v.toObject(); d.apps << Span{x["a"].toString(), x["s"].toInt(), std::max(x["s"].toInt(), x["e"].toInt())}; }
        for (const auto& v : o["music"].toArray()) {
            const auto x = v.toObject();
            const QString t = x["t"].toString();
            const int cut = int(t.indexOf(" — "));                    // an older record has only "artist — title"
            Play p{t, x["artist"].toString(), x["track"].toString(), x["s"].toInt(), std::max(x["s"].toInt(), x["e"].toInt())};
            if (p.artist.isEmpty() && cut > 0) p.artist = t.left(cut);
            if (p.track.isEmpty()) p.track = cut > 0 ? t.mid(cut + 3) : t;
            d.music << p;
        }
        for (const auto& v : o["notes"].toArray()) { const auto x = v.toObject(); d.notes << Note{x["n"].toString(), x["s"].toInt()}; }
        return d;
    }
    QHash<QString, int> totals() const { QHash<QString, int> t; for (const Span& a : apps) t[a.app] += a.e - a.s; return t; }
    int active() const { int n = 0; for (const Span& a : apps) n += a.e - a.s; return n; }
    // an application's spans less than five minutes apart are one sitting
    QList<Block> blocks(const QList<Lane>& lanes) const {
        QMap<QString, QList<Span>> by;
        for (const Span& a : apps) by[a.app] << a;
        QList<Block> out;
        for (auto i = by.begin(); i != by.end(); ++i) {
            int lane = 0;
            while (lane < lanes.size() && !lanes[lane].apps.contains(i.key())) ++lane;
            std::sort(i->begin(), i->end(), [](const Span& a, const Span& b) { return a.s < b.s; });
            Block cur{i.key(), i->first().s, i->first().e, lane};
            for (const Span& a : *i) if (a.s - cur.e <= 300) cur.e = std::max(cur.e, a.e); else { out << cur; cur.s = a.s, cur.e = a.e; }
            out << cur;
        }
        return out;
    }
};

// What played, looked through: every play with the hours between, or each song (artist) once with how often and how long.
struct PlayRow { enum Kind { Hour, One, Sum } kind; QString text, artist; int s = 0, secs = 0, n = 0, index = -1; bool again = false; };
inline QList<PlayRow> playRows(const QList<Play>& all, const QString& mode, const QString& filter) {
    const QString want = filter.trimmed();
    QList<PlayRow> plays;
    for (int i = 0; i < all.size(); ++i) {
        const Play& p = all[i];
        if (!want.isEmpty() && !p.track.contains(want, Qt::CaseInsensitive) && !p.artist.contains(want, Qt::CaseInsensitive)) continue;
        plays << PlayRow{PlayRow::One, p.track, p.artist, p.s, p.e - p.s, 1, i, i > 0 && all[i - 1].text == p.text};
    }
    QList<PlayRow> out;
    if (mode == "order") {
        int hour = -1;
        for (const PlayRow& p : plays) { if (p.s / 3600 != hour) { hour = p.s / 3600; out << PlayRow{PlayRow::Hour, hm(hour * 3600), {}, hour * 3600}; } out << p; }
        return out;
    }
    const bool song = mode == "song";
    QHash<QString, int> at;
    QHash<QString, QSet<QString>> songs;
    for (const PlayRow& p : plays) {
        const QString key = song ? p.text + "\n" + p.artist : p.artist;
        if (!at.contains(key)) { at[key] = int(out.size()); out << PlayRow{PlayRow::Sum, song ? p.text : p.artist.isEmpty() ? QString("unknown artist") : p.artist, song ? p.artist : QString()}; }
        PlayRow& r = out[at[key]];
        ++r.n, r.secs += p.secs;
        songs[key] << p.text;
    }
    if (!song) for (auto i = at.begin(); i != at.end(); ++i) { const auto n = songs[i.key()].size(); out[i.value()].artist = QString("%1 song%2").arg(n).arg(n == 1 ? "" : "s"); }
    std::stable_sort(out.begin(), out.end(), [](const PlayRow& a, const PlayRow& b) { return a.n != b.n ? a.n > b.n : a.secs != b.secs ? a.secs > b.secs : a.text.localeAwareCompare(b.text) < 0; });
    return out;
}

// ---- tasks and habits
struct When { QString at, day; bool tomorrow = false; };
// "+5", "+120": minutes from now; "22:40", "22.40", "2240", "9:05": that time
inline std::optional<When> when(const QString& raw, const QDateTime& now = QDateTime::currentDateTime()) {
    static const QRegularExpression plus("^\\+\\s*(\\d{1,4})$"), clock("^(\\d{1,2})[:.]?(\\d{2})$");
    const QString t = raw.trimmed();
    if (const auto m = plus.match(t); m.hasMatch()) { const QDateTime then = now.addSecs(m.captured(1).toInt() * 60); return When{then.toString("HH:mm"), keyOf(then.date()), then.date() != now.date()}; }
    const auto m = clock.match(t);
    if (!m.hasMatch() || m.captured(1).toInt() > 23 || m.captured(2).toInt() > 59) return {};
    return When{m.captured(1).rightJustified(2, '0') + ":" + m.captured(2), {}, false};
}
// "water the plants 7:30": the words, and the time they end with
inline std::pair<QString, QString> wordsAndTime(const QString& raw) {
    static const QRegularExpression re("^(.*?)[\\s,@]+(\\d{1,2})[:.](\\d{2})$");
    const auto m = re.match(raw.trimmed());
    if (!m.hasMatch() || m.captured(2).toInt() > 23 || m.captured(3).toInt() > 59 || m.captured(1).trimmed().isEmpty()) return {raw.trimmed(), {}};
    return {m.captured(1).trimmed(), m.captured(2).rightJustified(2, '0') + ":" + m.captured(3)};
}
struct Duty { QString id, text, at, note, file; bool done = false, habit = false, late = false; };

class Journal {
public:
    std::function<void()> changed = [] {};
    QString stateDir, entryDir;
    QString today = keyOf(QDate::currentDate()), shown = today;
    Day day;                                                          // the one shown
    QString entry;                                                    // your words for it, as they are in its file
    QSet<QString> known;                                              // the days that have something
    QList<Event> events;                                              // the calendars', given by the desktop

    explicit Journal(const QString& entries = {}) {
        const QString state = qEnvironmentVariable("XDG_STATE_HOME", QDir::homePath() + "/.local/state");
        stateDir = state + "/zoria/strata";
        entryDir = !qEnvironmentVariable("ZORIA_JOURNAL_DIR").isEmpty() ? qEnvironmentVariable("ZORIA_JOURNAL_DIR") : !entries.isEmpty() ? entries : QDir::homePath() + "/Documents/Journal";
        QDir().mkpath(stateDir);
        m_soon.setSingleShot(true), m_soon.setInterval(60);
        QObject::connect(&m_soon, &QTimer::timeout, &m_soon, [this] { read(); });
        QObject::connect(&m_watch, &QFileSystemWatcher::fileChanged, &m_soon, qOverload<>(&QTimer::start));
        QObject::connect(&m_watch, &QFileSystemWatcher::directoryChanged, &m_soon, qOverload<>(&QTimer::start));
        m_write.setSingleShot(true), m_write.setInterval(800);
        QObject::connect(&m_write, &QTimer::timeout, &m_write, [this] { flush(); });
        m_turn.setInterval(30000);                                    // midnight passes while it is open
        QObject::connect(&m_turn, &QTimer::timeout, &m_turn, [this] { if (const QString k = keyOf(QDate::currentDate()); k != today) { const bool follow = shown == today; today = k; if (follow) show(k); else read(); } });
        m_turn.start();
        read();
    }
    ~Journal() { changed = [] {}; flush(); }

    void moveEntries(const QString& dir) { if (dir.isEmpty() || dir == entryDir || !qEnvironmentVariable("ZORIA_JOURNAL_DIR").isEmpty()) return; flush(); entryDir = dir; read(); }
    void show(const QString& k) { if (!isDay(k)) return; flush(); shown = k; read(); }
    void step(int days) { show(keyOf(dateOf(shown).addDays(days))); }

    void read() {
        const QString record = recordOf(shown);
        day = Day::of(object(record));
        if (m_pending.isNull()) entry = text(entryOf(shown));
        known.clear();
        static const QRegularExpression name("^(\\d{4}-\\d{2}-\\d{2})\\.(json|md)$");
        for (const QString& dir : {stateDir, entryDir})
            for (const QString& f : QDir(dir).entryList(QDir::Files)) if (const auto m = name.match(f); m.hasMatch()) known << m.captured(1);
        const QJsonObject d = object(stateDir + "/duties.json");
        m_tasks = d["tasks"].toArray(), m_habits = d["habits"].toArray();
        const QStringList before = m_watch.files() + m_watch.directories();
        if (!before.isEmpty()) m_watch.removePaths(before);
        for (const QString& p : {stateDir, entryDir, record, recordOf(today), stateDir + "/duties.json", entryOf(shown)}) if (QFileInfo::exists(p)) m_watch.addPath(p);
        changed();
    }

    // ---- days in numbers: each file read once, again when it changed
    QHash<QString, int> totalsOf(const QString& k) const {
        if (!known.contains(k)) return {};
        const QFileInfo f(recordOf(k));
        auto& c = m_totals[k];
        const qint64 stamp = f.exists() ? f.lastModified().toMSecsSinceEpoch() * 31 + f.size() : -1;
        if (c.first != stamp || !stamp) c = {stamp, Day::of(object(f.filePath())).totals()};
        return c.second;
    }
    static int sum(const QHash<QString, int>& t) { int n = 0; for (int s : t) n += s; return n; }
    QStringList week() const { const QDate d = dateOf(shown); QStringList out; for (int i = 0; i < 7; ++i) out << keyOf(d.addDays(1 - d.dayOfWeek() + i)); return out; }
    QList<Event> eventsOn(const QString& k) const {
        const QDateTime a = dateOf(k).startOfDay(), b = dateOf(k).addDays(1).startOfDay();
        QList<Event> out;
        for (const Event& e : events) if (e.start < b && e.end > a) out << e;
        return out;
    }

    // ---- your words: kept a moment after the last key, in the file of the day they were written for
    void write(const QString& t) { m_pending = t.isNull() ? QString("") : t; m_day = shown; entry = m_pending; m_write.start(); }
    bool flush() {
        m_write.stop();
        if (m_pending.isNull()) return true;
        QDir().mkpath(entryDir);
        if (!put(entryOf(m_day), m_pending.toUtf8())) { m_write.start(5000); return false; }       // a full or missing disk: kept here, tried again
        known << m_day;
        m_pending = QString();
        return true;
    }
    bool unsaved() const { return !m_pending.isNull(); }

    // ---- forgetting: "play:N", "music", or "all" (the file goes to the Trash; your own words are never touched)
    static bool forgettable(const QString& what) { static const QRegularExpression re("^(music|apps|all|play:\\d+)$"); return re.match(what).hasMatch(); }
    bool forget(const QString& k, const QString& what) {
        if (!isDay(k) || !forgettable(what)) return false;
        const QString f = recordOf(k);
        bool ok = false;
        if (what == "all") ok = !QFile::exists(f) || QFile::moveToTrash(f) || QFile::remove(f);
        else {
            QJsonObject o = object(f);
            if (o.isEmpty()) return false;                            // unreadable: nothing is written over it
            QJsonArray music = o["music"].toArray();
            if (what == "music") music = {};
            else if (what == "apps") o["apps"] = QJsonArray();
            else if (const int i = what.mid(5).toInt(); i < music.size()) music.removeAt(i);
            o["music"] = music;
            ok = put(f, QJsonDocument(o).toJson(QJsonDocument::Compact) + "\n");
        }
        read();
        return ok;
    }

    // ---- tasks and habits
    QList<Duty> duties(const QString& k) const {
        QList<QJsonObject> t;
        for (const auto& v : m_tasks) {
            const QJsonObject o = v.toObject();
            const QString done = o["done"].toString(), d = o["day"].toString();
            if (!done.isEmpty() ? done == k : d.isEmpty() ? k == today : d == k || (d < k && k <= today)) t << o;
        }
        auto rank = [](const QJsonObject& o) { return std::tuple(!o["done"].toString().isEmpty(), o["day"].toString(), o["at"].toString().isEmpty() ? QString("99") : o["at"].toString()); };
        std::stable_sort(t.begin(), t.end(), [&](const QJsonObject& a, const QJsonObject& b) { return rank(a) < rank(b); });
        QList<Duty> out;
        for (const QJsonObject& o : t) {
            Duty d{o["id"].toString(), o["text"].toString(), o["at"].toString(), {}, o["file"].toString(), !o["done"].toString().isEmpty()};
            d.late = !d.done && !o["day"].toString().isEmpty() && o["day"].toString() < k;
            QStringList n;
            if (o["spent"].toInt() > 0) n << QString("%1 min").arg(o["spent"].toInt());
            if (d.late) n << "since " + QLocale::c().toString(dateOf(o["day"].toString()), "d MMM");
            d.note = n.join(" · ");
            out << d;
        }
        for (const auto& v : m_habits) {
            const QJsonObject o = v.toObject(), c = o["checks"].toObject();
            if (o["since"].toString() > k) continue;
            Duty d{o["id"].toString(), o["text"].toString(), o["at"].toString(), {}, {}, c[k].toBool(), true};
            int run = 0;                                              // a day not ticked yet does not break the run that reaches the day before
            for (QDate at = dateOf(k).addDays(d.done ? 0 : -1); c[keyOf(at)].toBool(); at = at.addDays(-1)) ++run;
            if (run) d.note = QString("%1 d").arg(run);
            out << d;
        }
        return out;
    }
    QSet<QString> owed() const { QSet<QString> out; for (const auto& v : m_tasks) if (const auto o = v.toObject(); o["done"].toString().isEmpty() && !o["day"].toString().isEmpty()) out << o["day"].toString(); return out; }
    QString addTask(const QString& raw, const QString& file = {}) {
        const auto [words, at] = wordsAndTime(raw);
        if (words.isEmpty()) return {};
        QJsonObject o{{"id", uid()}, {"text", words}, {"day", shown}, {"at", at}, {"done", ""}, {"made", keyOf(QDate::currentDate())}};
        if (!file.isEmpty()) o["file"] = file;
        return change([&](QJsonObject& d) { QJsonArray a = d["tasks"].toArray(); a << o; d["tasks"] = a; }) ? o["id"].toString() : QString();
    }
    QString addHabit(const QString& raw) {
        const auto [words, at] = wordsAndTime(raw);
        if (words.isEmpty()) return {};
        const QJsonObject o{{"id", uid()}, {"text", words}, {"at", at}, {"since", today}, {"checks", QJsonObject()}};
        return change([&](QJsonObject& d) { QJsonArray a = d["habits"].toArray(); a << o; d["habits"] = a; }) ? o["id"].toString() : QString();
    }
    bool toggle(const QString& id) {
        return each(id, [this](QJsonObject& o, bool habit) {
            if (!habit) { o["done"] = o["done"].toString().isEmpty() ? shown : QString(); return; }
            QJsonObject c = o["checks"].toObject();
            if (c.contains(shown)) c.remove(shown); else c[shown] = true;
            o["checks"] = c;
        });
    }
    bool setFile(const QString& id, const QString& path) { return each(id, [&](QJsonObject& o, bool habit) { if (!habit) o["file"] = path; }); }
    // a reminder as typed, or "" for none; "+N" past midnight moves a task to the day it falls on
    bool remind(const QString& id, const QString& raw) {
        const auto w = when(raw);
        if (!w && !raw.trimmed().isEmpty()) return false;
        return change([&](QJsonObject& d) {
            edit(d, id, [&](QJsonObject& o, bool habit) {
                o["at"] = w ? w->at : QString();
                if (w && !habit && !w->day.isEmpty() && !o["day"].toString().isEmpty() && o["done"].toString().isEmpty()) o["day"] = w->day;
            });
            QJsonObject said = d["reminded"].toObject();              // set again, it may be said again today
            for (const QString& k : said.keys()) if (k.startsWith(id + "@")) said.remove(k);
            d["reminded"] = said;
        });
    }
    bool remove(const QString& id) {
        return change([&](QJsonObject& d) {
            for (const char* list : {"tasks", "habits"}) { QJsonArray a; for (const auto& v : d[list].toArray()) if (v.toObject()["id"].toString() != id) a << v; d[list] = a; }
        });
    }

    QString recordOf(const QString& k) const { return stateDir + "/" + k + ".json"; }
    QString entryOf(const QString& k) const { return entryDir + "/" + k + ".md"; }
private:
    QJsonArray m_tasks, m_habits;
    QFileSystemWatcher m_watch;
    QTimer m_soon, m_write, m_turn;
    QString m_pending, m_day;                                         // null: nothing waits to be written
    mutable QHash<QString, std::pair<qint64, QHash<QString, int>>> m_totals;

    static QString uid() { return QString::number(QDateTime::currentMSecsSinceEpoch(), 36) + QString::number(QRandomGenerator::global()->bounded(1296), 36); }
    static QString text(const QString& p) { QFile f(p); return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString(); }
    static QJsonObject object(const QString& p) { QFile f(p); return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject(); }
    static bool put(const QString& p, const QByteArray& b) { QSaveFile f(p); f.setDirectWriteFallback(true); return f.open(QIODevice::WriteOnly) && f.write(b) == b.size() && f.commit(); }
    template <class F> static void edit(QJsonObject& d, const QString& id, F f) {
        for (const char* list : {"tasks", "habits"}) {
            QJsonArray a = d[list].toArray();
            for (int i = 0; i < a.size(); ++i) if (QJsonObject o = a[i].toObject(); o["id"].toString() == id) { f(o, list[0] == 'h'); a[i] = o; }
            d[list] = a;
        }
    }
    template <class F> bool each(const QString& id, F f) { return change([&](QJsonObject& d) { edit(d, id, f); }); }
    template <class F> bool change(F f) {
        const QString p = stateDir + "/duties.json";
        QFile was(p);
        QJsonObject d;
        if (was.exists()) {
            QJsonParseError bad;
            if (!was.open(QIODevice::ReadOnly)) return false;
            d = QJsonDocument::fromJson(was.readAll(), &bad).object();
            if (bad.error != QJsonParseError::NoError) return false;  // a list that cannot be read is not written over
        }
        was.close();
        f(d);
        const bool ok = put(p, QJsonDocument(d).toJson());
        read();
        return ok;
    }
};

}  // namespace strata
