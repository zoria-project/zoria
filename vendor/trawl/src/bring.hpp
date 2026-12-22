// bring.hpp — bookmarks out of a Firefox on this machine, only when asked. Firefox may be running and hold its file, so the
// file is copied, the copy is read, and the copy goes when this is done. Nothing else of its profile is opened.
#pragma once
#include "store.hpp"

#include <QSet>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>

#include <functional>

namespace bring {

struct Profile { QString name, file; };                          // file: its places.sqlite
struct Sum { int came = 0, had = 0; };                           // had: kept here before

static QList<Profile> firefox() {
    QString config = qEnvironmentVariable("XDG_CONFIG_HOME"), home = QDir::homePath();
    if (config.isEmpty()) config = home + "/.config";
    QList<Profile> out;
    QSet<QString> seen;                                            // one of these may be a link to another
    for (const QString& root : {home + "/.mozilla/firefox", config + "/mozilla/firefox", home + "/snap/firefox/common/.mozilla/firefox",
                                home + "/.var/app/org.mozilla.firefox/.mozilla/firefox", home + "/.var/app/org.mozilla.firefox/config/mozilla/firefox"})
        for (const QString& d : QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            QString file = root + "/" + d + "/places.sqlite", real = QFileInfo(file).canonicalFilePath();
            if (real.isEmpty() || seen.contains(real)) continue;
            seen << real;
            out << Profile{d.contains('.') ? d.section('.', 1) : d, file};       // x1y2z3.default-release
        }
    return out;
}

// Its bookmarks in their order; false when they could not be read.
static bool read(const QString& file, Marks& out) {
    QTemporaryDir room;                                            // for its owner only
    if (!room.isValid() || !QFile::copy(file, room.filePath("db"))) return false;
    for (const char* more : {"-wal", "-journal"})                  // the latest is in there, or how to undo what was begun
        if (QFile::exists(file + more)) QFile::copy(file + more, room.filePath(QString("db") + more));
    bool good = false;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "bring");
        db.setDatabaseName(room.filePath("db"));
        if (db.open()) {
            QSqlQuery q(db);
            // what is under the root of the tags is not a bookmark, only a tag's list of them
            good = q.exec("SELECT p.url, COALESCE(NULLIF(b.title, ''), p.title, '') FROM moz_bookmarks b JOIN moz_places p ON p.id = b.fk WHERE b.type = 1 AND b.parent NOT IN "
                          "(SELECT id FROM moz_bookmarks WHERE parent IN (SELECT id FROM moz_bookmarks WHERE guid = 'tags________')) ORDER BY b.parent, b.position");
            while (good && q.next()) out.append({q.value(0).toString(), q.value(1).toString()});
            good = good && !q.lastError().isValid();
        }
        db.close();
    }
    QSqlDatabase::removeDatabase("bring");
    return good;
}

// After one's own, which stay as they are; web pages only, an address once, a title on one line.
static Sum keep(const Marks& found) {
    Sum sum;
    Marks marks = loadBookmarks();
    QSet<QString> have, came;
    for (auto& m : marks) have << m.first;
    for (auto& [raw, title] : found) {
        QString u = QUrl(raw).toString();                          // as TRAWL itself writes it down
        if (!History::worth(u) || came.contains(u)) continue;
        came << u;
        if (have.contains(u)) { sum.had++; continue; }
        marks.append({u, title.simplified().isEmpty() ? u : title.simplified()});
        sum.came++;
    }
    if (sum.came) saveBookmarks(marks);
    return sum;
}

}
