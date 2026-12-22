// bring.hpp — bookmarks and history out of another browser on this machine: Firefox and its kin, Chromium and its kin,
// and the bookmarks.html every one of them can write. Only when asked. The other browser may be running and hold its
// files, so they are copied, the copy is read, and the copy goes when this is done; nothing of the other's is written to.
#pragma once
#include "store.hpp"

#include <QSet>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTextDocumentFragment>

#include <functional>

namespace bring {

struct Source { QString name, profile, dir; bool fox = false; };
struct Found { Marks marks; QList<Visit> pages; QStringList missed; };       // missed: what could not be read
struct Sum { int marks = 0, pages = 0, had = 0; };                // came over; and how many were here before

static const int ROOM = 10000;                                   // pages the history is filled up to (it is cut at 12000)

// the address as TRAWL itself writes it down, so one page is not kept under two spellings
static QString address(const QString& raw) {
    QUrl u(raw);
    return u.isValid() && History::worth(u.toString()) ? u.toString() : QString();
}

// ---------------------------------------------------------------- which there are
static QList<Source> sources() {
    struct Kin { const char *name, *dir; bool fox; };              // ~ home, @ the configuration folder
    static const Kin kin[] = {
        {"Firefox", "~/.mozilla/firefox", true}, {"Firefox", "@/mozilla/firefox", true}, {"Firefox", "~/snap/firefox/common/.mozilla/firefox", true},
        {"Firefox", "~/.var/app/org.mozilla.firefox/.mozilla/firefox", true}, {"Firefox", "~/.var/app/org.mozilla.firefox/config/mozilla/firefox", true},
        {"LibreWolf", "~/.librewolf", true}, {"LibreWolf", "@/librewolf/librewolf", true}, {"LibreWolf", "~/.var/app/io.gitlab.librewolf-community/.librewolf", true},
        {"Zen", "~/.zen", true}, {"Zen", "@/zen", true}, {"Zen", "~/.var/app/app.zen_browser.zen/.zen", true},
        {"Floorp", "~/.floorp", true}, {"Floorp", "~/.var/app/one.ablaze.floorp/.floorp", true}, {"Waterfox", "~/.waterfox", true},
        {"Chromium", "@/chromium", false}, {"Chromium", "~/.var/app/org.chromium.Chromium/config/chromium", false}, {"Chromium", "~/snap/chromium/common/chromium", false},
        {"Chrome", "@/google-chrome", false}, {"Chrome", "~/.var/app/com.google.Chrome/config/google-chrome", false},
        {"Brave", "@/BraveSoftware/Brave-Browser", false}, {"Brave", "~/.var/app/com.brave.Browser/config/BraveSoftware/Brave-Browser", false},
        {"Vivaldi", "@/vivaldi", false}, {"Vivaldi", "~/.var/app/com.vivaldi.Vivaldi/config/vivaldi", false},
        {"Edge", "@/microsoft-edge", false}, {"Edge", "~/.var/app/com.microsoft.Edge/config/microsoft-edge", false},
        {"Opera", "@/opera", false}, {"Opera", "~/.var/app/com.opera.Opera/config/opera", false},
    };
    QString config = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (config.isEmpty()) config = QDir::homePath() + "/.config";
    QList<Source> out;
    QSet<QString> seen;                                            // ~/.mozilla may be a link to the other place
    for (const Kin& k : kin) {
        QString root = QString(k.dir).replace("~", QDir::homePath()).replace("@", config);
        if (!QFileInfo(root).isDir()) continue;
        QStringList dirs = QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        dirs.prepend(".");                                         // Opera keeps its one profile in the folder itself
        for (const QString& d : dirs) {
            QString dir = QDir::cleanPath(root + "/" + d);
            bool there = k.fox ? QFile::exists(dir + "/places.sqlite") : QFile::exists(dir + "/Bookmarks") || QFile::exists(dir + "/History");
            QString real = QFileInfo(dir).canonicalFilePath();
            if (!there || seen.contains(real)) continue;
            seen << real;
            QString p = d == "." || d == "Default" ? QString() : k.fox && d.contains('.') ? d.section('.', 1) : d;       // x1y2z3.default-release
            out << Source{k.name, p, dir, k.fox};
        }
    }
    return out;
}

// ---------------------------------------------------------------- reading them
// Rows of a database that another program may be writing to; false when it could not be read.
static bool ask(const QString& file, const QString& query, const std::function<void(const QSqlQuery&)>& row) {
    static int nth = 0;
    QTemporaryDir room;                                            // for its owner only
    if (!room.isValid() || !QFile::copy(file, room.filePath("db"))) return false;
    for (const char* more : {"-wal", "-journal"})                  // the latest is in there, or how to undo what was begun
        if (QFile::exists(file + more)) QFile::copy(file + more, room.filePath(QString("db") + more));
    QString name = QString("bring%1").arg(++nth);
    bool good = false;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", name);
        db.setDatabaseName(room.filePath("db"));
        if (db.open()) {
            QSqlQuery q(db);
            q.setForwardOnly(true);
            good = q.exec(query);
            while (good && q.next()) row(q);
            good = good && !q.lastError().isValid();
        }
        db.close();
    }
    QSqlDatabase::removeDatabase(name);
    return good;
}

static void marksIn(const QJsonObject& o, Marks& out) {          // Chromium's: folders in folders
    if (o.value("type").toString() == "url") { out.append({o.value("url").toString(), o.value("name").toString()}); return; }
    for (const auto& c : o.value("children").toArray()) marksIn(c.toObject(), out);
}

static Found read(const Source& s) {
    Found f;
    auto page = [&](const QSqlQuery& q, qint64 last) { f.pages << Visit{q.value(0).toString(), q.value(1).toString(), std::max(1, q.value(2).toInt()), last}; };
    if (s.fox) {
        QString db = s.dir + "/places.sqlite";
        // what is under the root of the tags is not a bookmark, only a tag's list of them
        if (!ask(db, "SELECT p.url, COALESCE(NULLIF(b.title, ''), p.title, '') FROM moz_bookmarks b JOIN moz_places p ON p.id = b.fk WHERE b.type = 1 AND b.parent NOT IN "
                     "(SELECT id FROM moz_bookmarks WHERE parent IN (SELECT id FROM moz_bookmarks WHERE guid = 'tags________')) ORDER BY b.parent, b.position",
                 [&](const QSqlQuery& q) { f.marks.append({q.value(0).toString(), q.value(1).toString()}); })) f.missed << "bookmarks";
        if (!ask(db, QString("SELECT url, title, visit_count, last_visit_date FROM moz_places WHERE visit_count > 0 AND hidden = 0 AND last_visit_date IS NOT NULL ORDER BY last_visit_date DESC LIMIT %1").arg(ROOM),
                 [&](const QSqlQuery& q) { page(q, q.value(3).toLongLong() / 1000000); })) f.missed << "history";
        return f;
    }
    if (QFile::exists(s.dir + "/Bookmarks")) {
        QJsonObject roots = readJson(s.dir + "/Bookmarks").value("roots").toObject();
        if (roots.isEmpty()) f.missed << "bookmarks";
        for (const char* r : {"bookmark_bar", "other", "synced"}) marksIn(roots.value(r).toObject(), f.marks);
    }
    // its clock starts in 1601
    if (QFile::exists(s.dir + "/History") && !ask(s.dir + "/History", QString("SELECT url, title, visit_count, last_visit_time FROM urls WHERE hidden = 0 AND visit_count > 0 ORDER BY last_visit_time DESC LIMIT %1").arg(ROOM),
                                                 [&](const QSqlQuery& q) { page(q, q.value(3).toLongLong() / 1000000 - 11644473600LL); })) f.missed << "history";
    return f;
}

// ---------------------------------------------------------------- bookmarks.html
static Marks fromHtml(const QString& text) {
    static const QRegularExpression link("<a\\s[^>]*?href\\s*=\\s*\"([^\"]*)\"[^>]*>(.*?)</a>", QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    Marks out;
    for (auto it = link.globalMatch(text); it.hasNext();) {
        auto m = it.next();
        out.append({QTextDocumentFragment::fromHtml(m.captured(1)).toPlainText(), QTextDocumentFragment::fromHtml(m.captured(2)).toPlainText()});
    }
    return out;
}
static QString toHtml(const Marks& marks) {
    QString s = "<!DOCTYPE NETSCAPE-Bookmark-file-1>\n<META HTTP-EQUIV=\"Content-Type\" CONTENT=\"text/html; charset=UTF-8\">\n<TITLE>Bookmarks</TITLE>\n<H1>Bookmarks</H1>\n<DL><p>\n";
    for (auto& [u, t] : marks) s += "    <DT><A HREF=\"" + QString::fromLatin1(QUrl(u).toEncoded()).toHtmlEscaped() + "\">" + t.toHtmlEscaped() + "</A>\n";
    return s + "</DL><p>\n";
}

// ---------------------------------------------------------------- keeping them
// What is here already stays as it is; asked twice, nothing is there twice.
static Sum keep(const Found& f, History& history) {
    Sum sum;
    Marks marks = loadBookmarks();
    QSet<QString> have, came;
    for (auto& m : marks) have << m.first;
    for (auto& [raw, title] : f.marks) {
        QString u = address(raw);
        if (u.isEmpty() || came.contains(u)) continue;
        came << u;
        if (have.contains(u)) { sum.had++; continue; }
        marks.append({u, title.simplified().isEmpty() ? u : title.simplified()});
        sum.marks++;
    }
    if (sum.marks) saveBookmarks(marks);

    const qint64 now = QDateTime::currentSecsSinceEpoch();
    QList<Visit> pages = f.pages;
    std::sort(pages.begin(), pages.end(), [now](const Visit& a, const Visit& b) { return History::weight(a, now) > History::weight(b, now); });
    for (const Visit& v : pages) {
        QString u = address(v.url);
        if (u.isEmpty()) continue;
        if (auto it = history.pages.find(u); it != history.pages.end()) {
            it->visits = std::max(it->visits, v.visits), it->last = std::max(it->last, std::min(v.last, now));
            if (it->title.isEmpty()) it->title = v.title;
            sum.had++;
            continue;
        }
        if (history.pages.size() >= ROOM) continue;
        history.pages[u] = {u, v.title, v.visits, std::min(v.last, now)};
        sum.pages++;
    }
    return sum;
}

}
