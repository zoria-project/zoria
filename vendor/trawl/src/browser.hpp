// browser.hpp — what every window shares: the engine's profile, the ad blocker and its lists, the downloads, the start
// page. A window tells it nothing; it tells the windows through the two callbacks at the top.
#pragma once
#include "blocker.hpp"
#include "feeds.hpp"
#include "port.hpp"
#include "smallnet.hpp"
#include "store.hpp"

#include <QBuffer>
#include <QCryptographicHash>
#include <QLibraryInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QTimer>
#include <QWebEngineCookieStore>
#include <QWebEngineDownloadRequest>
#include <QWebEngineNotification>
#include <QWebEngineProfile>
#include <QWebEngineProfileBuilder>
#include <QWebEngineScript>
#include <QWebEngineScriptCollection>
#include <QWebEngineSettings>
#include <QWebEngineUrlRequestInfo>
#include <QWebEngineUrlRequestInterceptor>
#include <QWebEngineUrlRequestJob>
#include <QWebEngineUrlScheme>
#include <QWebEngineUrlSchemeHandler>
#include <QNetworkCookie>

#include <unistd.h>

#include <functional>
#include <memory>

// APP:home, a page with an address like any other, so going back to it works. No web page may read or frame it.
class HomeScheme : public QWebEngineUrlSchemeHandler {
public:
    HomeScheme(bool priv, QWebEngineProfile* p) : QWebEngineUrlSchemeHandler(p), priv(priv), profile(p) {}
    void requestStarted(QWebEngineUrlRequestJob* job) override {
        QUrl from = job->initiator();
        if (!from.isEmpty() && from.toString() != "null" && from.scheme() != APP) { job->fail(QWebEngineUrlRequestJob::RequestDenied); return; }
        if (job->requestUrl().path() != "home") { job->fail(QWebEngineUrlRequestJob::UrlNotFound); return; }
        // the icons of the bookmarks first, as many as come within a moment
        struct Wait { QHash<QString, QImage> icons; int left = 0; bool sent = false; };
        auto w = std::make_shared<Wait>();
        QPointer<QWebEngineUrlRequestJob> to = job;
        auto send = [w, to, priv = priv] {
            if (w->sent || !to) return;
            w->sent = true;
            auto* b = new QBuffer(to);
            b->setData(port::html(priv, w->icons).toUtf8());
            b->open(QIODevice::ReadOnly);
            to->reply("text/html", b);
        };
        const Marks marks = priv ? Marks() : port::shown();
        w->left = int(marks.size()) + 1;
        for (auto& m : marks)
            profile->requestIconForPageURL(QUrl(m.first), 32, [w, send, u = m.first](const QIcon& i, const QUrl&, const QUrl&) {
                if (!i.isNull()) w->icons[u] = i.pixmap(32, 32).toImage();
                if (!--w->left) send();
            });
        if (!--w->left) send(); else QTimer::singleShot(150, job, send);
    }
    static void declare() {                                    // before the application is made
        QWebEngineUrlScheme s(APP);
        s.setSyntax(QWebEngineUrlScheme::Syntax::Path);
        s.setFlags(QWebEngineUrlScheme::SecureScheme);
        QWebEngineUrlScheme::registerScheme(s);
        smallnet::declare();
    }
private:
    bool priv;
    QWebEngineProfile* profile;
};

// Everything any page asks for passes here, and is stopped or let by. One for the whole profile: the engine does not
// call a page's own interceptor for every load (6.140), and requests of service workers belong to no page.
class Guard : public QWebEngineUrlRequestInterceptor {
public:
    std::shared_ptr<blocker::Lists> lists;
    std::function<void(const QUrl&)> counted, asked;           // something was stopped, was asked for: by which page
    using QWebEngineUrlRequestInterceptor::QWebEngineUrlRequestInterceptor;
    void interceptRequest(QWebEngineUrlRequestInfo& i) override {
        using I = QWebEngineUrlRequestInfo;
        if (asked && i.resourceType() != I::ResourceTypeMainFrame && i.resourceType() != I::ResourceTypeNavigationPreloadMainFrame) asked(i.firstPartyUrl());
        if (!lists || !S.on("block", true)) return;
        uint32_t kind;
        switch (i.resourceType()) {
            case I::ResourceTypeMainFrame: case I::ResourceTypeNavigationPreloadMainFrame: return;
            case I::ResourceTypeSubFrame: case I::ResourceTypeNavigationPreloadSubFrame: kind = blocker::Frame; break;
            case I::ResourceTypeStylesheet: kind = blocker::Style; break;
            case I::ResourceTypeScript: case I::ResourceTypeWorker: case I::ResourceTypeSharedWorker: case I::ResourceTypeServiceWorker: kind = blocker::Script; break;
            case I::ResourceTypeImage: case I::ResourceTypeFavicon: kind = blocker::Image; break;
            case I::ResourceTypeFontResource: kind = blocker::Font; break;
            case I::ResourceTypeObject: case I::ResourceTypePluginResource: kind = blocker::Object; break;
            case I::ResourceTypeMedia: kind = blocker::Media; break;
            case I::ResourceTypeXhr: case I::ResourceTypeJson: kind = blocker::Xhr; break;
            case I::ResourceTypePing: case I::ResourceTypeCspReport: kind = blocker::Ping; break;
            case I::ResourceTypeWebSocket: kind = blocker::Socket; break;
            default: kind = blocker::Other;
        }
        QByteArray url = i.requestUrl().toEncoded(), page = i.firstPartyUrl().toEncoded();
        if (!url.startsWith("http") && !url.startsWith("ws")) return;
        QString host = i.firstPartyUrl().host();
        if (S.site("blockOff", host).toBool(false)) return;
        if (lists->blocks(blocker::Request({url.constData(), size_t(url.size())}, {page.constData(), size_t(page.size())}, kind))) {
            if (lists->pageExcepted({page.constData(), size_t(page.size())}, blocker::Document)) return;
            i.block(true);
            if (counted) counted(i.firstPartyUrl());
        }
    }
};

// ---------------------------------------------------------------- downloads
struct Download {
    QPointer<QWebEngineDownloadRequest> req;                    // while it runs
    QString key, name, dir, url, state;                         // state: running, paused, broken (cut off, can go on), done, failed, cancelled
    qint64 got = 0, size = 0, when = 0;
    bool priv = false, kept = false;                            // kept: a program the user said to keep
    QString path() const { return dir + "/" + name; }
    bool program() const {
        static const QSet<QString> kinds{"sh", "bash", "run", "bin", "appimage", "deb", "rpm", "exe", "msi", "bat", "cmd", "ps1", "jar", "desktop", "py", "pl", "scr", "com", "vbs", "apk", "flatpakref"};
        return kinds.contains(QFileInfo(name).suffix().toLower());
    }
};

class Browser : public QObject {
public:
    std::function<void()> downloadsChanged, listsChanged;
    std::function<void(const QString&)> say;                    // a line for the window in front
    std::function<void(const QUrl&)> bringUp;                   // a notification of this site was pressed

    QWebEngineProfile* profile = nullptr;
    std::shared_ptr<blocker::Lists> lists = std::make_shared<blocker::Lists>();
    Guard guard;
    History history;
    QList<std::shared_ptr<Download>> downloads;                 // the newest first
    QString downloadDir = downloadsDir();
    feeds::Feeds news;                                          // of the sites one follows
    bool fetching = false, selftest = false;

    Browser() {
        S.load();
        history.load();
        loadDownloads();
        historySave.setSingleShot(true), historySave.setInterval(3000);
        connect(&historySave, &QTimer::timeout, this, [this] { history.save(); });
        // asked for on an earlier day: what sites kept, all of it, before the engine opens it
        if (QFile::exists(clearMark())) { QDir(dataDir() + "/storage").removeRecursively(); QFile::remove(clearMark()); }
        QWebEngineProfileBuilder b;
        b.setPersistentStoragePath(dataDir() + "/storage").setCachePath(dataDir() + "/cache").setHttpCacheType(QWebEngineProfile::DiskHttpCache)
            .setPersistentCookiesPolicy(QWebEngineProfile::AllowPersistentCookies).setPersistentPermissionsPolicy(QWebEngineProfile::PersistentPermissionsPolicy::AskEveryTime);
        profile = b.createProfile(APP);
        if (!profile) profile = new QWebEngineProfile;           // its folder is in another program's hands: work, keep nothing
        setUp(profile, false);
        loadLists();
        auto* daily = new QTimer(this);
        connect(daily, &QTimer::timeout, this, [this] { refreshLists(false); });
        daily->start(6 * 3600 * 1000);
        QTimer::singleShot(3000, this, [this] { refreshLists(false); });
    }
    ~Browser() override { history.save(); saveDownloads(); delete profile; }

    static QString clearMark() { return dataDir() + "/clear-storage"; }

    std::shared_ptr<QWebEngineProfile> privateProfile() {        // one for all private windows, gone with the last of them
        auto p = privately.lock();
        if (!p) {
            p = std::shared_ptr<QWebEngineProfile>(new QWebEngineProfile);
            setUp(p.get(), true);
            privately = p;
        }
        return p;
    }

    void setUp(QWebEngineProfile* p, bool priv) {
        p->setPersistentPermissionsPolicy(QWebEngineProfile::PersistentPermissionsPolicy::AskEveryTime);
        p->setDownloadPath(downloadDir);
        // sites sort browsers by this line, and turn away ones they do not know; the engine is Chromium's
        static const QRegularExpression own("\\s*QtWebEngine/\\S+");
        p->setHttpUserAgent(p->httpUserAgent().remove(own));
        QStringList langs;
        for (QString l : QLocale::system().uiLanguages()) { l.replace('_', '-'); if (l != "C" && !langs.contains(l) && l.count('-') < 2) langs << l; }
        if (!langs.contains("en")) langs << "en";
        QString accept;
        for (int i = 0; i < langs.size() && i < 6; i++) accept += (i ? "," : "") + langs[i] + (i ? QString(";q=%1").arg(1.0 - i * 0.1, 0, 'f', 1) : QString());
        p->setHttpAcceptLanguage(accept);
        auto* s = p->settings();
        for (auto a : {QWebEngineSettings::ScrollAnimatorEnabled, QWebEngineSettings::FullScreenSupportEnabled, QWebEngineSettings::PdfViewerEnabled, QWebEngineSettings::ScreenCaptureEnabled,
                       QWebEngineSettings::BackForwardCacheEnabled})
            s->setAttribute(a, true);
        s->setAttribute(QWebEngineSettings::JavascriptCanPaste, false);      // reading the clipboard is asked about
        p->installUrlSchemeHandler(APP, new HomeScheme(priv, p));
        for (const char* s : {"gemini", "gopher"}) p->installUrlSchemeHandler(s, new smallnet::Handler(priv, p));
        p->setUrlRequestInterceptor(&guard);
        watchCookies(p);
        spelling(p);
        hideEverywhere(p);
        connect(p, &QWebEngineProfile::downloadRequested, this, [this, priv](QWebEngineDownloadRequest* r) { take(r, priv); });
        p->setNotificationPresenter([this](std::unique_ptr<QWebEngineNotification> n) { notify(std::shared_ptr<QWebEngineNotification>(std::move(n))); });
    }
    void spelling(QWebEngineProfile* p) {
        QStringList have;
        for (const QString& f : QDir(QLibraryInfo::path(QLibraryInfo::DataPath) + "/qtwebengine_dictionaries").entryList({"*.bdic"})) have << QFileInfo(f).completeBaseName();
        p->setSpellCheckLanguages(have);
        p->setSpellCheckEnabled(!have.isEmpty() && S.on("spelling", true));
    }

    // ---------------------------------------------------------------- the ad blocker
    static QString listsDir() { return dataDir() + "/lists"; }
    static QString listFile(const QString& url) { return listsDir() + "/" + QString::fromLatin1(QCryptographicHash::hash(url.toUtf8(), QCryptographicHash::Sha1).toHex().left(16)) + ".txt"; }
    void loadLists() {
        auto fresh = std::make_shared<blocker::Lists>();
        for (const QString& url : S.lists()) {
            QFile f(listFile(url));
            if (f.open(QIODevice::ReadOnly)) fresh->add(f.readAll());
        }
        lists = guard.lists = fresh;
        if (profile) hideEverywhere(profile);
        if (auto p = privately.lock()) hideEverywhere(p.get());
        if (listsChanged) listsChanged();
    }
    qint64 listsAge() const {                                    // seconds since the oldest was fetched; -1 when one is missing
        qint64 age = 0;
        for (const QString& url : S.lists()) {
            QFileInfo f(listFile(url));
            if (!f.exists()) return -1;
            age = std::max(age, f.lastModified().secsTo(QDateTime::currentDateTime()));
        }
        return age;
    }
    void refreshLists(bool now) {
        if (fetching || !S.on("block", true) || (selftest && S.lists() == DEFAULT_LISTS)) return;
        auto left = std::make_shared<int>(0);
        for (const QString& url : S.lists()) {
            QFileInfo f(listFile(url));
            if (!now && f.exists() && f.lastModified().secsTo(QDateTime::currentDateTime()) < 4 * 86400) continue;
            QNetworkRequest q((QUrl(url)));
            q.setHeader(QNetworkRequest::UserAgentHeader, "Mozilla/5.0");
            q.setTransferTimeout(60000);
            ++*left, fetching = true;
            QNetworkReply* r = net.get(q);
            connect(r, &QNetworkReply::downloadProgress, r, [r](qint64 got, qint64) { if (got > 40 * 1048576) r->abort(); });
            connect(r, &QNetworkReply::finished, this, [this, r, url, left] {
                QByteArray text = r->error() == QNetworkReply::NoError ? r->readAll() : QByteArray();
                r->deleteLater();
                // a page saying "try later" is not a list
                if (text.size() > 20 && !text.trimmed().startsWith('<')) writeText(listFile(url), QString::fromUtf8(text));
                else if (say) say("could not fetch " + QUrl(url).host() + "'s list");
                if (--*left == 0) { fetching = false; loadLists(); }
            });
        }
        if (listsChanged) listsChanged();
    }
    static bool blocksOn(const QString& host) { return S.on("block", true) && !S.site("blockOff", host).toBool(false); }

    // The rules for every page go in once, as a script of the profile; which of them a page wants it is told as soon as
    // it is there (pageScript, run by the window: a script added to a page is in time only for the load after). Its sheet
    // is in a world of its own, which the page's scripts do not see into.
    static QString applyScript() {
        return "globalThis.__hide=()=>{const p=globalThis.__page,a=globalThis.__all||[];if(!p||globalThis.__done)return;globalThis.__done=1;"
               "const keep=new Set(p.keep),all=(p.general?a:[]).concat(p.hide).filter(s=>!keep.has(s));if(!all.length)return;"
               "try{const c=new CSSStyleSheet();c.replaceSync(all.map(s=>s+'{display:none!important}').join('\\n'));document.adoptedStyleSheets=[...document.adoptedStyleSheets,c]}catch(e){}};";
    }
    static QWebEngineScript script(const QString& name, const QString& source) {
        QWebEngineScript s;
        s.setName(name);
        s.setSourceCode(source);
        s.setInjectionPoint(QWebEngineScript::DocumentCreation);
        s.setWorldId(QWebEngineScript::ApplicationWorld);
        s.setRunsOnSubFrames(false);
        return s;
    }
    // the cookies of a profile, kept count of: the engine tells of each once, when it comes
    QHash<QWebEngineProfile*, QList<QNetworkCookie>> cookies;
    void watchCookies(QWebEngineProfile* p) {
        auto* store = p->cookieStore();
        connect(store, &QWebEngineCookieStore::cookieAdded, this, [this, p](const QNetworkCookie& c) {
            auto& l = cookies[p];
            l.removeIf([&](const QNetworkCookie& k) { return k.hasSameIdentifier(c); });
            l << c;
        });
        connect(store, &QWebEngineCookieStore::cookieRemoved, this, [this, p](const QNetworkCookie& c) { cookies[p].removeIf([&](const QNetworkCookie& k) { return k.hasSameIdentifier(c); }); });
        connect(p, &QObject::destroyed, this, [this, p] { cookies.remove(p); });
        store->loadAllCookies();
    }
    void hideEverywhere(QWebEngineProfile* p) {
        for (auto& old : p->scripts()->find("hide-everywhere")) p->scripts()->remove(old);
        QStringList all = lists->hideEverywhere();
        if (all.isEmpty()) return;
        p->scripts()->insert(script("hide-everywhere", "globalThis.__all=" + QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(all)).toJson(QJsonDocument::Compact)) + ";" + applyScript()));
    }
    // what this address wants hidden; empty when nothing is to be done there
    QString pageScript(const QUrl& url) const {
        QString host = url.host();
        if (!History::worth(url.toString()) || !blocksOn(host)) return {};
        std::string u = url.toString().toLower().toStdString();
        if (lists->pageExcepted(u, blocker::Document) || lists->pageExcepted(u, blocker::ElemHide)) return {};
        std::string h = host.toLower().toStdString();
        QJsonObject o{{"general", !lists->pageExcepted(u, blocker::GenericHide)}, {"hide", QJsonArray::fromStringList(lists->hideOn(h))}, {"keep", QJsonArray::fromStringList(lists->keepOn(h))}};
        return "if(!globalThis.__done&&location.hostname===" + QString::fromUtf8(QJsonDocument(QJsonArray{host}).toJson(QJsonDocument::Compact)) + "[0]){globalThis.__page=" +
               QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)) + ";" + applyScript() + "globalThis.__hide()}";
    }

    // ---------------------------------------------------------------- history
    void visited(const QString& url, const QString& title) { history.add(url, title); historySave.start(); }
    void historyChanged() { historySave.start(); }

    // ---------------------------------------------------------------- downloads
    static QString downloadsFile() { return dataDir() + "/downloads.json"; }
    void loadDownloads() {
        for (auto v : readJson(downloadsFile()).value("done").toArray()) {
            QJsonObject o = v.toObject();
            auto d = std::make_shared<Download>();
            d->name = o.value("name").toString(), d->dir = o.value("dir").toString(), d->url = o.value("url").toString(), d->state = o.value("state").toString();
            d->size = d->got = o.value("size").toInteger(), d->when = o.value("when").toInteger(), d->kept = o.value("kept").toBool();
            downloads << d;
        }
    }
    void saveDownloads() const {
        QJsonArray a;
        for (auto& d : downloads) if (!d->priv && a.size() < 200)
            a.append(QJsonObject{{"name", d->name}, {"dir", d->dir}, {"url", d->url}, {"state", d->state == "running" || d->state == "paused" || d->state == "broken" ? "failed" : d->state}, {"size", d->size}, {"when", d->when}, {"kept", d->kept}});
        writeJson(downloadsFile(), {{"done", a}});
    }
    int running() const { return int(std::count_if(downloads.begin(), downloads.end(), [](auto& d) { return d->state == "running"; })); }
    std::function<QString(const QString&)> askWhere;            // the window's file dialog

    void take(QWebEngineDownloadRequest* req, bool priv) {
        auto d = std::make_shared<Download>();
        req->setDownloadDirectory(downloadDir);
        if (S.on("askWhere", false) && askWhere) {
            QString to = askWhere(downloadDir + "/" + req->downloadFileName());
            if (to.isEmpty()) { req->cancel(); return; }
            req->setDownloadDirectory(QFileInfo(to).path());
            req->setDownloadFileName(QFileInfo(to).fileName());
        }
        if (req->isSavePageDownload() && req->savePageFormat() == QWebEngineDownloadRequest::UnknownSaveFormat) req->setSavePageFormat(QWebEngineDownloadRequest::MimeHtmlSaveFormat);
        req->accept();
        d->req = req, d->priv = priv, d->state = "running", d->when = QDateTime::currentSecsSinceEpoch(), d->key = QString(APP ":%1-%2").arg(getpid()).arg(++counter);
        auto look = [d](QWebEngineDownloadRequest* r) { d->name = r->downloadFileName(), d->dir = r->downloadDirectory(), d->url = r->url().toString().left(4000), d->got = r->receivedBytes(), d->size = r->totalBytes(); };
        look(req);
        downloads.prepend(d);
        if (say) say("downloading " + d->name + " …");
        tell(*d, "running");
        auto last = std::make_shared<qint64>(0);
        connect(req, &QWebEngineDownloadRequest::receivedBytesChanged, this, [=] {
            look(req);
            qint64 now = QDateTime::currentMSecsSinceEpoch();
            if (now - *last > 1000) { *last = now; tell(*d, "running"); }
            if (downloadsChanged) downloadsChanged();
        });
        connect(req, &QWebEngineDownloadRequest::isPausedChanged, this, [=] { if (!req->isFinished()) d->state = req->isPaused() ? "paused" : "running"; if (downloadsChanged) downloadsChanged(); });
        // cut off, and the engine's own second try came to nothing: it is not over for the engine, and not said by isFinishedChanged
        connect(req, &QWebEngineDownloadRequest::stateChanged, this, [=](QWebEngineDownloadRequest::DownloadState) {
            QTimer::singleShot(0, req, [=] {
                if (req->isFinished()) return;
                const bool broken = req->state() == QWebEngineDownloadRequest::DownloadInterrupted;
                if (broken == (d->state == "broken")) return;
                look(req);
                d->state = broken ? "broken" : req->isPaused() ? "paused" : "running";
                if (broken && say) say(d->name + ": " + req->interruptReasonString());
                tell(*d, broken ? "failed" : "running");
                saveDownloads();                                // TRAWL may be closed before it goes on: then it can be fetched again
                if (downloadsChanged) downloadsChanged();
            });
        });
        connect(req, &QWebEngineDownloadRequest::isFinishedChanged, this, [=] {
            if (!req->isFinished()) return;
            look(req);
            auto st = req->state();
            d->state = st == QWebEngineDownloadRequest::DownloadCompleted ? "done" : st == QWebEngineDownloadRequest::DownloadCancelled ? "cancelled" : "failed";
            if (d->state == "done") {
                d->size = std::max(d->size, d->got);
                QString where = d->dir;
                if (say) say("saved " + where.replace(QDir::homePath(), "~") + "/" + d->name);
                QProcess::startDetached("notify-send", {"-a", "TRAWL", "-i", "folder-download", "--", "DOWNLOADED", d->name});
            } else if (d->state == "failed" && say) say(d->name + ": " + req->interruptReasonString());
            tell(*d, d->state);
            saveDownloads();
            if (downloadsChanged) downloadsChanged();
        });
        if (downloadsChanged) downloadsChanged();
    }

private:
    // QtWebEngine fetches the files (with the cookies of its page); SIPHON, the shell's download list, shows them too.
    // One report at a time for a download, the newest waiting for the answer to the one before. Without a shell nothing
    // answers: the first that fails stops the rest for that download, and the line at the foot says so. A download
    // started later asks again.
    void tell([[maybe_unused]] const Download& d, [[maybe_unused]] const QString& state) {
#ifdef TRAWL_ZORIA
        if (unheard.contains(d.key)) return;
        QString shell = QFileInfo(QCoreApplication::applicationDirPath()).path();      // bin/zoria-dragnet in a checkout
        if (!QFileInfo::exists(shell + "/shell.qml")) shell = "/usr/share/zoria";       // /usr/lib/zoria, installed
        QString text = d.size > 0 ? QString::number(double(d.size) / 1048576.0, 'f', 1) + " MiB" : "";
        waiting[d.key] = {"-p", shell, "ipc", "call", "download", "report", d.key, d.name, d.url, QString::number(d.size > 0 ? double(d.got) / double(d.size) : 0.0, 'f', 3), text, state,
                          state == "done" ? d.path() : QString()};
        if (!telling.contains(d.key)) tellNext(d.key, d.name);
#endif
    }
    [[maybe_unused]] void tellNext(const QString& key, const QString& name) {
        QStringList args = waiting.take(key);
        if (args.isEmpty()) return;
        telling.insert(key);
        auto* p = new QProcess(this);
        p->setStandardOutputFile(QProcess::nullDevice());
        p->setStandardErrorFile(QProcess::nullDevice());
        connect(p, &QProcess::finished, this, [this, p, key, name](int code, QProcess::ExitStatus exit) {
            p->deleteLater();
            telling.remove(key);
            if (code || exit != QProcess::NormalExit) { unheard.insert(key), waiting.remove(key); if (say) say(name + "  (no shell: not in SIPHON)"); }
            else tellNext(key, name);
        });
        connect(p, &QProcess::errorOccurred, this, [this, p, key](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) { unheard.insert(key), telling.remove(key), waiting.remove(key); p->deleteLater(); } });
        p->start("qs", args);
    }
    void notify(std::shared_ptr<QWebEngineNotification> n) {
        n->show();
        auto* p = new QProcess(this);
        connect(p, &QProcess::finished, this, [this, p, n] {
            if (p->readAllStandardOutput().trimmed() == "default") { n->click(); if (bringUp) bringUp(n->origin()); }
            n->close();
            p->deleteLater();
        });
        connect(p, &QProcess::errorOccurred, p, [p](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) p->deleteLater(); });
        connect(n.get(), &QWebEngineNotification::closed, p, [p] { p->terminate(); });
        p->start("notify-send", {"-a", "TRAWL · " + n->origin().host(), "-A", "default=Open", "--", n->title(), n->message()});
    }

    QNetworkAccessManager net;
    QTimer historySave;
    QSet<QString> unheard, telling;
    QHash<QString, QStringList> waiting;
    int counter = 0;
    std::weak_ptr<QWebEngineProfile> privately;
};
