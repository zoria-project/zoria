// store.hpp — what TRAWL keeps: where its files are, its settings, the pages visited, the bookmarks.
//
//   ~/.config/trawl      settings.json   state.json (the windows and tabs)   bookmarks.txt (one a line: address title)
//   ~/.local/share/trawl history.json {address: [title, visits, last visit]}   downloads.json   lists/ (the ad blocker's)
//                        storage/ (cookies and the like)   cache/
#pragma once
#include "apptheme.hpp"

#include <QTextDocument>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUrl>

#include <algorithm>

static const QString HOME_URL = APP ":home";
static const QStringList OLD_HOME_URLS = {"gits:home", "sextant:home"};

static apptheme::Theme T;

// in this session's own runtime folder: a bare name would be /tmp/NAME, one for every session and every test on the machine
static QString socketPath() {
    const QString run = QString::fromLocal8Bit(qgetenv("XDG_RUNTIME_DIR"));
    return run.isEmpty() ? QString(APP) : run + "/" APP ".sock";
}
static QString configDir() { QString c = qEnvironmentVariable("XDG_CONFIG_HOME"); return (c.isEmpty() ? QDir::homePath() + "/.config" : c) + "/" APP; }
static QString dataDir() { QString d = qEnvironmentVariable("XDG_DATA_HOME"); return (d.isEmpty() ? QDir::homePath() + "/.local/share" : d) + "/" APP; }

static QString readText(const QString& path, bool* ok = nullptr) {
    QFile f(path);
    bool good = f.open(QIODevice::ReadOnly);
    if (ok) *ok = good;
    return good ? QString::fromUtf8(f.readAll()) : QString();
}
// whole or not at all: a crash or a full disk leaves the earlier file
static bool writeText(const QString& path, const QString& text) {
    QDir().mkpath(QFileInfo(path).path());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);      // where one has been is nobody else's business
    f.write(text.toUtf8());
    return f.commit();
}
static QJsonObject readJson(const QString& path) { return QJsonDocument::fromJson(readText(path).toUtf8()).object(); }
static bool writeJson(const QString& path, const QJsonObject& o) { return writeText(path, QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact))); }

static QString downloadsDir() {
    QString c = qEnvironmentVariable("XDG_CONFIG_HOME");
    QString text = readText((c.isEmpty() ? QDir::homePath() + "/.config" : c) + "/user-dirs.dirs");
    static const QRegularExpression line("^XDG_DOWNLOAD_DIR=\"(.*)\"");
    for (const QString& l : text.split('\n')) {
        auto m = line.match(l.trimmed());
        if (m.hasMatch()) return m.captured(1).replace("$HOME", QDir::homePath());
    }
    return QDir::homePath() + "/Downloads";
}

// ---------------------------------------------------------------- settings
struct Engine { const char *name, *url; };
static const Engine ENGINES[] = {
    {"DuckDuckGo", "https://duckduckgo.com/?q=%s"},
    {"Startpage", "https://www.startpage.com/sp/search?query=%s"},
    {"Brave Search", "https://search.brave.com/search?q=%s"},
    {"Google", "https://www.google.com/search?q=%s"},
    {"Bing", "https://www.bing.com/search?q=%s"},
    {"Wikipedia", "https://en.wikipedia.org/w/index.php?search=%s"},
};
static const QStringList DEFAULT_LISTS = {"https://easylist.to/easylist/easylist.txt", "https://easylist.to/easylist/easyprivacy.txt"};

struct Settings {
    QJsonObject o;
    static QString file() { return configDir() + "/settings.json"; }
    void load() {
        o = readJson(file());
        if (o.isEmpty()) {                                     // before 0.2 these were kept with the tabs
            QJsonObject st = readJson(configDir() + "/state.json");
            if (st.contains("dark")) o["dark"] = st.value("dark").toBool() ? "always" : "never";
            if (!st.value("zoom").toObject().isEmpty()) o["zoom"] = st.value("zoom");
        }
    }
    void save() const { writeJson(file(), o); }
    template <class V> void set(const QString& key, const V& v) { o[key] = v; save(); }
    bool on(const QString& key, bool other) const { return o.value(key).toBool(other); }
    QString text(const QString& key, const QString& other) const { QString s = o.value(key).toString(); return s.isEmpty() ? other : s; }
    int number(const QString& key, int other) const { return o.value(key).toInt(other); }
    // a value kept for one site: {"zoom": {"example.org": 1.2}}
    QJsonValue site(const QString& key, const QString& host) const { return o.value(key).toObject().value(host); }
    void setSite(const QString& key, const QString& host, const QJsonValue& v) {       // undefined takes it away
        if (host.isEmpty()) return;
        QJsonObject all = o.value(key).toObject();
        if (v.isUndefined()) all.remove(host); else all[host] = v;
        set(key, all);
    }
    QString search() const { QString s = text("search", ENGINES[0].url); return s.contains("%s") ? s : s + "%s"; }
    QString engineName() const {
        for (auto& e : ENGINES) if (search() == e.url) return e.name;
        return QUrl(search().replace("%s", "")).host();
    }
    QStringList lists() const {
        if (!o.value("lists").isArray()) return DEFAULT_LISTS;
        QStringList out;
        for (auto v : o.value("lists").toArray()) if (!v.toString().trimmed().isEmpty()) out << v.toString().trimmed();
        return out;
    }
    bool darkOn(const QString& host) const {
        QJsonValue v = site("darkSites", host);
        if (v.isBool()) return v.toBool();
        QString d = text("dark", "desktop");
        return d == "desktop" ? T.dark : d == "always";
    }
};
static Settings S;

// ---------------------------------------------------------------- addresses
static QString quotePlus(const QString& text) {
    QString out;
    for (unsigned char c : text.toUtf8()) {
        if ((c < 128 && isalnum(c)) || c == '_' || c == '.' || c == '-' || c == '~') out += QChar(c);
        else if (c == ' ') out += '+';
        else out += "%" + QString("%1").arg(int(c), 2, 16, QChar('0')).toUpper();
    }
    return out;
}
static QString searchUrl(const QString& words) { return S.search().replace("%s", quotePlus(words.trimmed())); }

// the address the text means, or empty when it is words to search for
static QString asAddress(const QString& text) {
    QString t = text.trimmed();
    if (t.isEmpty()) return {};
    static const QRegularExpression scheme("^[a-zA-Z][a-zA-Z0-9+.-]*://\\S");
    if (t == HOME_URL || scheme.match(t).hasMatch() || t.startsWith("about:") || t.startsWith("file:") || t.startsWith("data:") || t.startsWith("view-source:")) return t;
    if (t.startsWith("/") && QFileInfo::exists(t)) return QUrl::fromLocalFile(t).toString();
    static const QRegularExpression local("^(localhost|[\\w-]+\\.localhost|\\d{1,3}(\\.\\d{1,3}){3}|\\[[0-9a-fA-F:]+\\])(:\\d+)?([/?#]\\S*)?$");
    if (local.match(t).hasMatch()) return "http://" + t;         // a machine of one's own has no certificate as a rule
    static const QRegularExpression host("^[\\w-]+(\\.[\\w-]+)*\\.[^\\W\\d_][\\w-]+(:\\d+)?([/?#]\\S*)?$", QRegularExpression::UseUnicodePropertiesOption);
    return host.match(t).hasMatch() ? "https://" + t : QString();
}
static QString toUrl(const QString& text) {
    if (text.trimmed().isEmpty()) return HOME_URL;
    QString a = asAddress(text);
    return a.isEmpty() ? searchUrl(text) : a;
}

// A host as shown. Letters of other alphabets can be made to look like a Latin name, so those are shown as they are sent (xn--…).
static QString shownHost(const QUrl& u) {
    QString h = u.host();
    for (QChar c : h) if (c.unicode() > 0x24f) return QString::fromLatin1(QUrl::toAce(h));
    return h;
}
static QString shownUrl(const QUrl& u) {
    if (u.toString() == HOME_URL) return {};
    if (u.scheme() == "data") return u.toString().left(200);
    QString s = u.toDisplayString(), h = u.host();
    if (!h.isEmpty() && shownHost(u) != h) s.replace(s.indexOf(h), h.size(), shownHost(u));
    return s;
}

// for a tooltip, which takes what looks like markup for markup: a page's title is only its letters
static QString plainTip(const QString& s) { return Qt::mightBeRichText(s) ? "<span>" + s.toHtmlEscaped().replace('\n', "<br>") + "</span>" : s; }

// ---------------------------------------------------------------- bookmarks
using Marks = QList<QPair<QString, QString>>;
static QString bookmarksFile() { return configDir() + "/bookmarks.txt"; }
static Marks readMarks(const QString& file) {                    // a line each: address title
    Marks out;
    for (QString line : readText(file).split('\n')) {
        line = line.trimmed();
        if (line.isEmpty() || line.startsWith('#')) continue;
        int sp = line.indexOf(' ');
        QString url = sp < 0 ? line : line.left(sp), title = sp < 0 ? QString() : line.mid(sp + 1).trimmed();
        url.replace("%20", " ");                               // as QUrl::toString spells it
        out.append({url, title.isEmpty() ? url : title});
    }
    return out;
}
static void writeMarks(const QString& file, const Marks& marks) {
    QString text = "# url title\n";
    for (auto& [u, t] : marks) text += QString(u).replace(' ', "%20") + " " + QString(t).replace('\n', ' ') + "\n";
    writeText(file, text);
}
static Marks loadBookmarks() { return readMarks(bookmarksFile()); }
static void saveBookmarks(const Marks& marks) { writeMarks(bookmarksFile(), marks); }

// ---------------------------------------------------------------- history
struct Visit { QString url, title; int visits = 0; qint64 last = 0; };

struct History {
    QHash<QString, Visit> pages;
    static QString file() { return dataDir() + "/history.json"; }
    void load() {
        QJsonObject o = readJson(file());
        for (auto it = o.begin(); it != o.end(); ++it) {
            QJsonArray a = it.value().toArray();
            pages[it.key()] = {it.key(), a.at(0).toString(), a.at(1).toInt(), a.at(2).toInteger()};
        }
    }
    void save() const {
        QJsonObject o;
        for (const Visit& v : pages) o[v.url] = QJsonArray{v.title, v.visits, v.last};
        writeJson(file(), o);
    }
    static bool worth(const QString& url) { return url.startsWith("http://") || url.startsWith("https://"); }
    void add(const QString& url, const QString& title) {
        if (!worth(url)) return;
        Visit& v = pages[url];
        v.url = url, v.visits++, v.last = QDateTime::currentSecsSinceEpoch();
        if (!title.isEmpty()) v.title = title;
        if (pages.size() > 12000) {                             // the most visited and the most recent stay
            QList<Visit> all = ranked();
            for (int i = 10000; i < all.size(); i++) pages.remove(all[i].url);
        }
    }
    void retitle(const QString& url, const QString& title) { if (auto it = pages.find(url); it != pages.end() && !title.isEmpty()) it->title = title; }
    // how much a page is worth offering: its visits, less the longer ago the last one was
    static double weight(const Visit& v, qint64 now) { return double(v.visits) / (1.0 + double(now - v.last) / 86400.0 / 14.0); }
    QList<Visit> ranked() const {
        qint64 now = QDateTime::currentSecsSinceEpoch();
        QList<Visit> all = pages.values();
        std::sort(all.begin(), all.end(), [now](const Visit& a, const Visit& b) {
            double x = weight(a, now), y = weight(b, now);
            return x != y ? x > y : a.url < b.url;
        });
        return all;
    }
    QList<Visit> recent() const {
        QList<Visit> all = pages.values();
        std::sort(all.begin(), all.end(), [](const Visit& a, const Visit& b) { return a.last != b.last ? a.last > b.last : a.url < b.url; });
        return all;
    }
};

// every word is somewhere in the title or the address
static bool hasWords(const QString& words, const QString& title, const QString& url) {
    for (const QString& w : words.split(' ', Qt::SkipEmptyParts))
        if (!title.contains(w, Qt::CaseInsensitive) && !url.contains(w, Qt::CaseInsensitive)) return false;
    return true;
}
static QString dayName(qint64 secs) {
    QDate d = QDateTime::fromSecsSinceEpoch(secs).date(), now = QDate::currentDate();
    if (d == now) return "today";
    if (d == now.addDays(-1)) return "yesterday";
    return QLocale(QLocale::English).toString(d, d.year() == now.year() ? "dddd, d MMMM" : "d MMMM yyyy");
}
static QString sizeText(qint64 b) {
    if (b < 1024) return QString::number(b) + " B";
    if (b < 1048576) return QString::number(double(b) / 1024, 'f', 0) + " KiB";
    if (b < 1073741824) return QString::number(double(b) / 1048576, 'f', 1) + " MiB";
    return QString::number(double(b) / 1073741824, 'f', 2) + " GiB";
}
