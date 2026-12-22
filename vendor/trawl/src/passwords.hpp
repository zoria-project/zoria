// passwords.hpp — sign-in passwords. TRAWL keeps none of its own: it asks the desktop's keyring (org.freedesktop.secrets:
// LOCKET, or whatever answers there), and fills a page only after a name was picked in the list under the field.
//
// What it holds to:
//   - offered for the exact origin a password was saved for, on https and this machine's own addresses, in the page itself
//     and not in a frame inside it; never on a page let past a certificate warning;
//   - the list opens at a press on the field or a Tab into it, both the user's own: a script's focus() opens nothing.
//     It opens the same whether or not anything is kept, so the page cannot tell, and it takes no focus from the page;
//   - our code runs in the page's application world; the password goes in there at the pick and nowhere else.
// After a sign-in that was typed by hand the window asks once whether to keep it. What was typed waits in memory for that one
// answer, two minutes at the most; what a script or TRAWL itself put in the field is not "typed" and is not asked about.
// Every call is asynchronous: a keyring that is locked, slow or not there is a sentence in the list.
#pragma once
#include "rows.hpp"
#include "store.hpp"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusVariant>
#include <QElapsedTimer>
#include <QFile>
#include <QFrame>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QPointer>
#include <QRegularExpression>
#include <QTimer>
#include <QVBoxLayout>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineScript>
#include <QWebEngineScriptCollection>
#include <QWebEngineView>

#include <gcrypt.h>

#include <functional>
#include <memory>
#include <optional>

namespace keyring {

using Attributes = QMap<QString, QString>;
struct Secret { QDBusObjectPath session; QByteArray parameters, value; QString type; };
inline QDBusArgument& operator<<(QDBusArgument& a, const Secret& s) { a.beginStructure(); a << s.session << s.parameters << s.value << s.type; a.endStructure(); return a; }
inline const QDBusArgument& operator>>(const QDBusArgument& a, Secret& s) { a.beginStructure(); a >> s.session >> s.parameters >> s.value >> s.type; a.endStructure(); return a; }

inline void wipe(QByteArray& b) { if (!b.isEmpty()) gcry_create_nonce(b.data(), size_t(b.size())); b.clear(); }
inline void wipe(QString& s) { s.fill(QChar(' ')); s.clear(); }

// The way over the bus, so that another program listening there reads nothing: the key agreement the standard names
// (Diffie-Hellman in its 1024-bit group, HKDF-SHA256, AES-128-CBC), all of it libgcrypt's. An empty key is "plain".
struct Way {
    static constexpr const char* Name = "dh-ietf1024-sha256-aes128-cbc-pkcs7";
    QByteArray key;
    static void ready() { static const bool once = [] { gcry_check_version(nullptr); gcry_control(GCRYCTL_INITIALIZATION_FINISHED, 0); return true; }(); (void)once; }
    static QByteArray noise(int n) { ready(); QByteArray b(n, 0); gcry_randomize(b.data(), size_t(n), GCRY_STRONG_RANDOM); return b; }
    static gcry_mpi_t number(const QByteArray& b) { gcry_mpi_t n = nullptr; gcry_mpi_scan(&n, GCRYMPI_FMT_USG, b.constData(), size_t(b.size()), nullptr); return n; }
    static gcry_mpi_t prime() {
        gcry_mpi_t p = nullptr;
        gcry_mpi_scan(&p, GCRYMPI_FMT_HEX, "00FFFFFFFFFFFFFFFFC90FDAA22168C234C4C6628B80DC1CD129024E088A67CC74020BBEA63B139B22514A08798E3404DDEF9519B3CD3A431B302B0A6DF25F14374FE1356D6D51C245"
                      "E485B576625E7EC6F44C42E9A637ED6B0BFF5CB6F406B7EDEE386BFB5A899FA5AE9F24117C4B1FE649286651ECE65381FFFFFFFFFFFFFFFF", 0, nullptr);
        return p;
    }
    static QByteArray power(gcry_mpi_t base, const QByteArray& e) {      // 128 bytes, the leading noughts kept
        gcry_mpi_t p = prime(), x = number(e), r = gcry_mpi_new(1024);
        gcry_mpi_powm(r, base, x, p);
        QByteArray out(128, 0);
        size_t n = 0;
        gcry_mpi_print(GCRYMPI_FMT_USG, nullptr, 0, &n, r);
        if (n <= 128) gcry_mpi_print(GCRYMPI_FMT_USG, reinterpret_cast<unsigned char*>(out.data()) + 128 - n, n, &n, r);
        gcry_mpi_release(p), gcry_mpi_release(x), gcry_mpi_release(r);
        return out;
    }
    static QByteArray open(const QByteArray& mine) { ready(); gcry_mpi_t two = gcry_mpi_set_ui(nullptr, 2); QByteArray o = power(two, mine); gcry_mpi_release(two); return o; }
    static QByteArray hmac(const QByteArray& key, const QByteArray& data) {
        gcry_md_hd_t h = nullptr;
        gcry_md_open(&h, GCRY_MD_SHA256, GCRY_MD_FLAG_HMAC);
        gcry_md_setkey(h, key.constData(), size_t(key.size()));
        gcry_md_write(h, data.constData(), size_t(data.size()));
        QByteArray out(reinterpret_cast<const char*>(gcry_md_read(h, GCRY_MD_SHA256)), 32);
        gcry_md_close(h);
        return out;
    }
    // the key both ends come to; false when the other end's number would make it a known one
    bool agree(const QByteArray& mine, const QByteArray& theirs) {
        ready();
        if (theirs.isEmpty() || theirs.size() > 128) return false;
        gcry_mpi_t t = number(theirs), top = prime();
        gcry_mpi_sub_ui(top, top, 1);
        const bool fair = gcry_mpi_cmp_ui(t, 1) > 0 && gcry_mpi_cmp(t, top) < 0;
        if (fair) {
            QByteArray shared = power(t, mine);
            key = hmac(hmac(QByteArray(32, 0), shared), QByteArray(1, 1)).left(16);
            wipe(shared);
        }
        gcry_mpi_release(t), gcry_mpi_release(top);
        return fair;
    }
    static bool cbc(const QByteArray& key, const QByteArray& iv, QByteArray& data, bool shut) {
        gcry_cipher_hd_t h = nullptr;
        if (gcry_cipher_open(&h, GCRY_CIPHER_AES128, GCRY_CIPHER_MODE_CBC, 0)) return false;
        gcry_cipher_setkey(h, key.constData(), 16);
        gcry_cipher_setiv(h, iv.constData(), 16);
        const bool good = !(shut ? gcry_cipher_encrypt(h, data.data(), size_t(data.size()), nullptr, 0) : gcry_cipher_decrypt(h, data.data(), size_t(data.size()), nullptr, 0));
        gcry_cipher_close(h);
        return good;
    }
    Secret wrap(const QString& session, QByteArray value) const {
        Secret s{QDBusObjectPath(session), {}, value, "text/plain; charset=utf8"};
        if (key.isEmpty()) return s;
        const int pad = 16 - int(value.size()) % 16;
        s.value.append(pad, char(pad));
        s.parameters = noise(16);
        cbc(key, s.parameters, s.value, true);
        wipe(value);
        return s;
    }
    bool unwrap(const Secret& s, QByteArray& out) const {
        out = s.value;
        if (key.isEmpty()) return true;
        if (s.parameters.size() != 16 || out.isEmpty() || out.size() % 16 || !cbc(key, s.parameters, out, false)) return false;
        const int pad = uchar(out.back());
        if (pad < 1 || pad > 16) return false;
        out.chop(pad);
        return true;
    }
};

struct Account { QString path, user; };
struct Found { QList<Account> accounts; QStringList locked; QString trouble; };     // trouble: a sentence, when nothing could be asked

class Keyring : public QObject {
public:
    static constexpr const char* Service = "org.freedesktop.secrets";
    static constexpr const char* Base = "/org/freedesktop/secrets";
    static constexpr const char* Schema = "io.github.zoria_project.trawl.password";
    static constexpr const char* Nobody = "no keyring answers";
    QString name = "the keyring";                              // LOCKET, when it is the one that answers
    int patience = 6000;                                       // ms, for an answer that needs nobody at the keyboard
    QDBusConnection bus = QDBusConnection::sessionBus();

    Keyring() { qDBusRegisterMetaType<Attributes>(); qDBusRegisterMetaType<Secret>(); }

    void find(const QString& origin, std::function<void(Found)> done) {
        QDBusMessage who = QDBusMessage::createMethodCall("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "GetConnectionUnixProcessID");
        who.setArguments({QString(Service)});
        if (bus.isConnected()) {                                // asked first, so answered before the keyring is
            auto* w = new QDBusPendingCallWatcher(bus.asyncCall(who, patience), this);
            connect(w, &QDBusPendingCallWatcher::finished, this, [=] {
                w->deleteLater();
                const QString exe = failed(w->reply()) ? QString() : QFile::symLinkTarget(QString("/proc/%1/exe").arg(w->reply().arguments().value(0).toUInt()));
                name = exe.section('/', -1).contains("locket") ? "LOCKET" : "the keyring";
            });
        }
        call(Base, "org.freedesktop.Secret.Service", "SearchItems", {QVariant::fromValue(Attributes{{"xdg:schema", Schema}, {"origin", origin}})}, [=](const QDBusMessage& r) {
            auto f = std::make_shared<Found>();
            if (failed(r)) { f->trouble = sentence(r); done(*f); return; }
            const QStringList open = paths(r.arguments().value(0)).mid(0, 40);
            f->locked = paths(r.arguments().value(1));
            if (open.isEmpty()) { done(*f); return; }
            auto left = std::make_shared<int>(int(open.size()));
            for (const QString& p : open)
                call(p, "org.freedesktop.DBus.Properties", "Get", {QString("org.freedesktop.Secret.Item"), QString("Attributes")}, [=](const QDBusMessage& a) {
                    const Attributes at = failed(a) ? Attributes() : qdbus_cast<Attributes>(qdbus_cast<QDBusVariant>(a.arguments().value(0)).variant());
                    if (at.value("origin") == origin) f->accounts << Account{p, at.value("username")};     // what it says of itself, not only what was asked for
                    if (--*left) return;
                    std::sort(f->accounts.begin(), f->accounts.end(), [](auto& x, auto& y) { return x.user.localeAwareCompare(y.user) < 0; });
                    done(*f);
                });
        });
    }
    // the keyring's own window asks for its password; however it ends, DONE is told and looks again
    void unlock(const QStringList& what, std::function<void()> done) {
        QList<QDBusObjectPath> l;
        for (const QString& p : what) l << QDBusObjectPath(p);
        call(Base, "org.freedesktop.Secret.Service", "Unlock", {QVariant::fromValue(l)}, [=](const QDBusMessage& r) { prompt(failed(r) ? QString() : path(r.arguments().value(1)), done); });
    }
    void secret(const QString& item, std::function<void(bool, QByteArray)> done) {
        session([=](bool good, const QString& s, const Way& way) {
            if (!good) { done(false, {}); return; }
            call(item, "org.freedesktop.Secret.Item", "GetSecret", {QVariant::fromValue(QDBusObjectPath(s))}, [=](const QDBusMessage& r) {
                QByteArray value;
                const bool had = !failed(r) && way.unwrap(qdbus_cast<Secret>(r.arguments().value(0)), value);
                close(s);
                done(had, value);
                wipe(value);
            });
        });
    }
    // the collection new things go to, unlocked first; "" when there is none
    void place(std::function<void(QString)> done) {
        call(Base, "org.freedesktop.Secret.Service", "ReadAlias", {QString("default")}, [=](const QDBusMessage& r) {
            const QString p = failed(r) ? QString() : path(r.arguments().value(0));
            if (p.isEmpty()) { done({}); return; }
            unlock({p}, [=] { done(p); });
        });
    }
    void save(const QString& collection, const QString& origin, const QString& user, QByteArray password, std::function<void(bool)> done) {
        session([=](bool good, const QString& s, const Way& way) mutable {
            if (!good) { done(false); return; }
            const QString label = origin.section("://", 1) + (user.isEmpty() ? "" : " (" + user + ")");
            const QVariantMap about{{"org.freedesktop.Secret.Item.Label", label},
                                    {"org.freedesktop.Secret.Item.Attributes", QVariant::fromValue(Attributes{{"xdg:schema", Schema}, {"origin", origin}, {"username", user}})}};
            const Secret wrapped = way.wrap(s, password);
            wipe(password);
            call(collection, "org.freedesktop.Secret.Collection", "CreateItem", {about, QVariant::fromValue(wrapped), true}, [=](const QDBusMessage& r) {
                close(s);
                const QString item = failed(r) ? QString() : path(r.arguments().value(0));
                if (failed(r) || !item.isEmpty()) { done(!item.isEmpty()); return; }
                const QString p = path(r.arguments().value(1));
                if (p.isEmpty()) { done(false); return; }
                prompt(p, [=] {                             // it wanted a word with the user first: is it there now?
                    find(origin, [=](const Found& f) { done(std::any_of(f.accounts.begin(), f.accounts.end(), [&](auto& a) { return a.user == user; })); });
                });
            });
        });
    }

private:
    static bool failed(const QDBusMessage& r) { return r.type() != QDBusMessage::ReplyMessage; }
    static QString sentence(const QDBusMessage& r) {
        const QString n = r.errorName();
        return n.endsWith(".NoReply") || n.endsWith(".Timeout") || n.endsWith(".TimedOut") ? QString("the keyring does not answer") : n.endsWith(".IsLocked") ? QString("the keyring is locked") : QString(Nobody);
    }
    static QString path(const QVariant& v) { const QString p = qdbus_cast<QDBusObjectPath>(v).path(); return p == "/" ? QString() : p; }
    static QStringList paths(const QVariant& v) { QStringList out; for (auto& p : qdbus_cast<QList<QDBusObjectPath>>(v)) out << p.path(); return out; }
    void call(const QString& at, const QString& face, const QString& what, const QVariantList& args, std::function<void(const QDBusMessage&)> done) {
        QDBusMessage m = QDBusMessage::createMethodCall(Service, at, face, what);
        m.setArguments(args);
        if (!bus.isConnected()) { QTimer::singleShot(0, this, [=] { done(m.createErrorReply("org.freedesktop.DBus.Error.Disconnected", "")); }); return; }
        auto* w = new QDBusPendingCallWatcher(bus.asyncCall(m, patience), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [=] { w->deleteLater(); done(w->reply()); });
    }
    void session(std::function<void(bool, QString, Way)> done) {          // one for each errand: a keyring started again knows none of the old ones
        const QByteArray mine = Way::noise(128);
        call(Base, "org.freedesktop.Secret.Service", "OpenSession", {QString(Way::Name), QVariant::fromValue(QDBusVariant(Way::open(mine)))}, [=](const QDBusMessage& r) {
            if (!failed(r)) {
                Way w;
                const bool good = w.agree(mine, qdbus_cast<QDBusVariant>(r.arguments().value(0)).variant().toByteArray());
                done(good, path(r.arguments().value(1)), w);
                return;
            }
            if (!r.errorName().endsWith(".NotSupported")) { done(false, {}, {}); return; }
            call(Base, "org.freedesktop.Secret.Service", "OpenSession", {QString("plain"), QVariant::fromValue(QDBusVariant(QString()))},
                 [=](const QDBusMessage& p) { done(!failed(p), failed(p) ? QString() : path(p.arguments().value(1)), Way()); });
        });
    }
    void close(const QString& s) { call(s, "org.freedesktop.Secret.Session", "Close", {}, [](const QDBusMessage&) {}); }
    void prompt(const QString& p, std::function<void()> done) {
        if (p.isEmpty()) { done(); return; }
        auto* over = new QTimer(this);                          // a slot of Qt's own to end at: there is no moc here
        over->setSingleShot(true);
        bus.connect(Service, p, "org.freedesktop.Secret.Prompt", "Completed", over, SLOT(start()));
        connect(over, &QTimer::timeout, this, [=] { over->deleteLater(); done(); });
        call(p, "org.freedesktop.Secret.Prompt", "Prompt", {QString()}, [over](const QDBusMessage& r) { if (failed(r)) over->start(); });
    }
};
}  // namespace keyring

// The list under a sign-in field, for the pages of one window.
class Passwords : public QObject {
public:
    std::function<bool(const QUrl&)> distrusted;               // a page let past a certificate warning
    std::function<void(const QString&)> tell;
    using Choices = QList<QPair<QString, std::function<void()>>>;
    std::function<void(QWebEngineView*, const QString&, const Choices&, std::function<void()> dropped)> question;   // the window's bar
    std::function<void(QWebEngineView*, const QString&)> withdraw;
    bool offers = true;                                        // to keep what was typed: not in a private window
    int waits = 120000;                                        // ms, for an answer
    keyring::Keyring keys;
    QPointer<QFrame> frame;
    Rows* list;

    explicit Passwords(QWidget* window) : over(window) {
        frame = new QFrame(over);
        frame->setObjectName("box");
        frame->setFocusPolicy(Qt::NoFocus);
        auto* c = new QVBoxLayout(frame);
        c->setContentsMargins(1, 1, 1, 1);
        list = new Rows;
        c->addWidget(list);
        frame->hide();
        qApp->installEventFilter(this);
    }
    void attach(QWebEngineView* v) {
        views.removeAll(QPointer<QWebEngineView>());
        views << v;
        connect(v, &QWebEngineView::loadStarted, this, [this, v] { if (v == on) hide(); trips[v].began++; leaving(v); });
        connect(v, &QWebEngineView::loadFinished, this, [this, v](bool ok) { if (ok) { trips[v].ended = trips[v].began; arrived(v); } });
        connect(v, &QObject::destroyed, this, [this, v] { sent.remove(v), names.remove(v), trips.remove(v); });
        auto* all = v->page()->profile()->scripts();            // the profile's: a page's own ones miss the first page of a new process
        if (offers && all->find("trawl-typed").isEmpty()) {
            QWebEngineScript s;
            s.setName("trawl-typed"), s.setSourceCode(Watch);
            s.setWorldId(QWebEngineScript::ApplicationWorld), s.setInjectionPoint(QWebEngineScript::DocumentCreation), s.setRunsOnSubFrames(false);
            all->insert(s);
        }
        connect(v, &QWebEngineView::urlChanged, this, [this, v] { if (v == on) hide(); });
    }
    bool isOpen() const { return frame && !frame->isHidden(); }
    void hide() { turn++; if (frame) frame->hide(); }

    bool holdsAny() const { return !sent.isEmpty(); }           // something typed waits for an answer
    static bool neverAt(const QString& o) { return S.site("passwordsOff", o).toBool(false); }
    static void setNever(const QString& o, bool never) { S.setSite("passwordsOff", o, never ? QJsonValue(true) : QJsonValue(QJsonValue::Undefined)); }

    // the origin a password belongs to, as the engine writes it; "" where none is offered
    static QString originOf(const QUrl& u) {
        QString host = u.host(QUrl::FullyEncoded).toLower();
        const bool here = host == "localhost" || host.endsWith(".localhost") || host == "::1" || QRegularExpression("^127(\\.\\d{1,3}){3}$").match(host).hasMatch();
        if (host.isEmpty() || !(u.scheme() == "https" || (u.scheme() == "http" && here))) return {};
        if (host.contains(':')) host = "[" + host + "]";
        const int port = u.port(-1);
        return u.scheme() + "://" + host + (port < 0 || port == (u.scheme() == "https" ? 443 : 80) ? QString() : ":" + QString::number(port));
    }

protected:
    bool eventFilter(QObject* o, QEvent* e) override {
        switch (e->type()) {
            case QEvent::MouseButtonPress: case QEvent::MouseButtonRelease: case QEvent::KeyPress: case QEvent::KeyRelease: case QEvent::ShortcutOverride: case QEvent::Wheel: case QEvent::Resize: break;
            default: return false;
        }
        auto* w = qobject_cast<QWidget*>(o);
        if (!w || !frame) return false;
        if (e->type() == QEvent::Resize) { if (w == over) hide(); return false; }
        if (isOpen() && (w == frame || frame->isAncestorOf(w))) return false;
        if (isOpen() && w->window() == over->window() && (e->type() == QEvent::MouseButtonPress || e->type() == QEvent::Wheel)) hide();
        QWebEngineView* v = nullptr;
        for (auto& x : views) if (x && x->isVisible() && w == x->focusProxy()) v = x;
        if (!v) return false;
        if (e->type() == QEvent::MouseButtonPress && static_cast<QMouseEvent*>(e)->button() == Qt::LeftButton) take(v);
        if (e->type() == QEvent::KeyPress) { const int c = static_cast<QKeyEvent*>(e)->key(); if (c == Qt::Key_Return || c == Qt::Key_Enter || c == Qt::Key_Space) take(v); }
        if (e->type() == QEvent::MouseButtonRelease) {
            auto* m = static_cast<QMouseEvent*>(e);
            if (m->button() == Qt::LeftButton) look(v, w->mapTo(v, m->position().toPoint()));
            return false;
        }
        if (e->type() != QEvent::KeyPress && e->type() != QEvent::KeyRelease && e->type() != QEvent::ShortcutOverride) return false;
        return key(v, static_cast<QKeyEvent*>(e));
    }

private:
    QWidget* over;
    QList<QPointer<QWebEngineView>> views;
    QPointer<QWebEngineView> on;                               // the page the list is open for
    QString origin;
    bool nameOnly = false;
    QRect field;
    keyring::Found found;
    int turn = 0;                                              // an answer to an earlier question is not listened to
    int eaten = 0;                                             // a key the list took: the page is not told of its release either
    QElapsedTimer since;

    // where the user is: the field itself, the one for the name and the one for the password with it. Both are kept in our
    // world of the page, which its own scripts cannot see into.
    static constexpr const char* Probe = R"js((()=>{
        globalThis.__trawl=null;
        let a=document.activeElement;
        while(a&&a.shadowRoot&&a.shadowRoot.activeElement)a=a.shadowRoot.activeElement;
        if(!(a instanceof HTMLInputElement)||a.disabled||a.readOnly)return null;
        const seen=e=>{const r=e.getBoundingClientRect(),s=getComputedStyle(e);return r.width>8&&r.height>8&&s.visibility==='visible'&&+s.opacity>0.1&&!e.disabled&&!e.readOnly};
        if(!seen(a))return null;
        const named=e=>['text','email','tel'].includes(e.type),all=[...(a.form?a.form.elements:a.getRootNode().querySelectorAll('input'))].filter(e=>e instanceof HTMLInputElement&&(e===a||seen(e)));
        let user=null,pass=null;
        if(a.type==='password'){pass=a;for(const e of all){if(e===a)break;if(named(e))user=e}}
        else if(named(a)){
            pass=all.slice(all.indexOf(a)+1).find(e=>e.type==='password')||null;
            if(pass&&all.slice(all.indexOf(a)+1,all.indexOf(pass)).some(named))return null;
            if(!pass&&!/\busername\b/.test(a.autocomplete))return null;
            user=a;
        }else return null;
        globalThis.__trawl={user,pass};
        const r=a.getBoundingClientRect();
        return [self.origin===location.origin?self.origin:'',r.left,r.top,r.width,r.height,!pass];
    })())js";
    static constexpr const char* Typed = "(()=>{const f=globalThis.__trawl;return f&&self.origin===%1[0]?[f.user?f.user.value:'',f.pass?f.pass.value:'']:null})()";
    static constexpr const char* Fill = R"js((()=>{
        const [origin,user,password]=%1,f=globalThis.__trawl;
        if(!f||self.origin!==origin||location.origin!==origin)return false;
        const put=(e,v)=>{if(!e||!e.isConnected||e.disabled||e.readOnly)return;e.value=v;e.dispatchEvent(new InputEvent('input',{bubbles:true,composed:true}));e.dispatchEvent(new Event('change',{bubbles:true}))};
        if(user!=='')put(f.user,user);
        if(f.pass)put(f.pass,password);
        return true;
    })())js";
    static QString with(const char* code, const QJsonArray& a) { return QString(code).replace("%1", QString::fromUtf8(QJsonDocument(a).toJson(QJsonDocument::Compact))); }

    bool offeredOn(const QUrl& u) const { return !originOf(u).isEmpty() && !(distrusted && distrusted(u)); }
    // still the page and the origin the list was opened for
    bool stillThere(const QPointer<QWebEngineView>& v, const QString& o) const { return v && offeredOn(v->page()->url()) && originOf(v->page()->url()) == o; }

    bool key(QWebEngineView* v, QKeyEvent* k) {
        const int c = k->key();
        if (k->type() == QEvent::KeyRelease) {
            if (c == eaten) { if (!k->isAutoRepeat()) eaten = 0; return true; }
            if (c == Qt::Key_Tab || c == Qt::Key_Backtab) look(v, {});
            return false;
        }
        if (!isOpen() && k->type() == QEvent::KeyPress && !k->text().isEmpty() && c != Qt::Key_Tab) turn++;      // typing already: a list on its way comes too late
        if (!isOpen() || v != on) return false;
        const bool enter = c == Qt::Key_Return || c == Qt::Key_Enter;
        const bool ours = c == Qt::Key_Down || c == Qt::Key_Up || c == Qt::Key_Escape || (enter && list->pick >= 0);
        if (k->type() == QEvent::ShortcutOverride) { if (ours) k->accept(); return ours; }
        if (ours) {
            eaten = c;
            if (c == Qt::Key_Escape) hide(); else if (enter) list->choose(); else list->move(c == Qt::Key_Down ? 1 : -1);
            return true;
        }
        if (c != Qt::Key_Shift && c != Qt::Key_Control && c != Qt::Key_Alt && c != Qt::Key_Meta && c != Qt::Key_AltGr) hide();       // typing it by hand
        return false;
    }

    // after a press at AT, or a Tab: is a sign-in field under it?
    void look(QWebEngineView* v, std::optional<QPoint> at, int tries = 3) {
        if (!offeredOn(v->page()->url())) return;
        const int mine = ++turn;
        QPointer<QWebEngineView> view = v;
        QTimer::singleShot(tries == 3 ? 60 : 150, this, [=] {      // the page has the press by now; a busy one a little later
            if (mine != turn || !view) return;
            view->page()->runJavaScript(Probe, QWebEngineScript::ApplicationWorld, [=](const QVariant& got) {
                if (mine != turn || !view || !view->isVisible()) return;
                const QVariantList g = got.toList();
                const QString o = originOf(view->page()->url());
                if (g.size() != 6 && tries > 0) { look(view, at, tries - 1); return; }
                if (g.size() != 6 || !stillThere(view, o) || g[0].toString() != o) { hide(); return; }
                const double z = view->zoomFactor();
                const QRect r = QRectF(g[1].toDouble() * z, g[2].toDouble() * z, g[3].toDouble() * z, g[4].toDouble() * z).toAlignedRect();
                if (at && !r.adjusted(-2, -2, 2, 2).contains(*at)) { hide(); return; }      // a press elsewhere, which the page answered by moving the focus
                on = view, origin = o, field = r, nameOnly = g[5].toBool();
                ask();
            });
        });
    }
    void ask() {
        const int mine = ++turn;
        QTimer::singleShot(400, this, [=] { if (mine == turn && !isOpen()) say("asking the keyring…"); });
        keys.find(origin, [=](const keyring::Found& f) { if (mine == turn) { found = f; offer(); } });
    }
    void offer() {
        std::vector<Row> rows;
        for (auto& a : found.accounts) {
            Row r;
            r.text = a.user.isEmpty() ? QString("(no name)") : a.user, r.right = "fill", r.glyph = "⚿";
            r.run = pressed([this, a] { fill(a); });
            rows.push_back(r);
        }
        if (!found.locked.isEmpty()) {
            Row r;
            r.text = "the keyring is locked", r.right = "unlock", r.glyph = "⚿";
            r.run = pressed([this] { unlock(); });
            rows.push_back(r);
        }
        if (!found.trouble.isEmpty()) { Row r; r.text = found.trouble; rows.push_back(r); } else rows.push_back(saveRow());
        show(std::move(rows));
    }
    Row saveRow() { Row r; r.text = "save a new one in " + keys.name, r.glyph = "+"; r.run = pressed([this] { save(false); }); return r; }
    void say(const QString& s) { Row r; r.text = s; show({r}); }
    // a row answers only once the list has been there to be seen: the second press of two meant for the page picks nothing
    std::function<void()> pressed(std::function<void()> f) { return [this, f = std::move(f)] { if (since.elapsed() > 350) f(); }; }
    void show(std::vector<Row> rows) {
        if (!on || !frame) return;
        list->set(std::move(rows));
        list->scrollToTop();
        const QPoint top = on->mapTo(over, QPoint(0, 0)), low = top + QPoint(on->width(), on->height());
        const int w = std::min(std::clamp(field.width(), 300, 460), on->width() - 8), need = list->allHeight() + 4;
        const int below = low.y() - (top.y() + field.bottom() + 4), above = field.top() - 4;
        const bool under = need <= below || below >= above;
        const int h = std::min(need, std::max(40, std::min(300, under ? below : above)));
        list->setVerticalScrollBarPolicy(h < need ? Qt::ScrollBarAsNeeded : Qt::ScrollBarAlwaysOff);
        const int x = std::clamp(top.x() + field.left(), top.x() + 4, std::max(top.x() + 4, low.x() - w - 4));
        frame->setGeometry(x, top.y() + (under ? field.bottom() + 3 : field.top() - h - 3), w, h);
        if (!isOpen()) since.start();
        frame->show();
        frame->raise();
    }

    // ---------------------------------------------------------------- a sign-in that was typed by hand
    struct Sent {
        QPointer<QWebEngineView> view;
        QString origin, user, password, asked;                 // asked: the question in the bar now
        QElapsedTimer age, askedFor;
        bool away = false;                                     // the page is on its way to another
        int gone = 0, turn = 0;
        ~Sent() { keyring::wipe(password); }
    };
    using Sending = std::shared_ptr<Sent>;
    QHash<QObject*, Sending> sent;
    struct Trips { int began = 0, ended = 0; };                 // pages the view set out for, and the last it reached
    QHash<QObject*, Trips> trips;
    QHash<QObject*, QPair<QString, QString>> names;            // origin and name, from a page that asked for the name alone

    // In our world of the page: the last password whose keys were the user's own, and the name with it.
    static constexpr const char* Watch = R"js((()=>{
        let pass=null,value='',name='',under=null,landed=false;
        const named=e=>['text','email','tel'].includes(e.type),seen=e=>{const r=e.getBoundingClientRect();return e.isConnected&&r.width>8&&r.height>8&&getComputedStyle(e).visibility==='visible'};
        addEventListener('mousedown',e=>{if(e.isTrusted){under=e.composedPath()[0];landed=true}},true);
        addEventListener('keydown',e=>{if(e.isTrusted&&(e.key==='Enter'||e.key===' '&&!named(e.composedPath()[0])&&e.composedPath()[0].type!=='password')){under=null;landed=true}},true);
        addEventListener('input',e=>{
            const a=e.composedPath()[0];
            if(!e.isTrusted||!(a instanceof HTMLInputElement)||/\b(cc-|one-time-code)/.test(a.autocomplete))return;
            landed=false;
            if(a.type==='password'||a===pass){pass=a;value=a.value}
            else if(named(a)&&(a.type==='email'||/\b(username|email)\b/.test(a.autocomplete)))name=a.value;
        },true);
        globalThis.__trawlTyped={
            take(){                                             // only once the press has landed: before that the last letters may be missing
                if(!landed||under instanceof Element&&under.closest('a[href]:not([href^="#"]):not([href^="javascript:"])'))return null;
                if(self.origin!==location.origin||!(value||name))return null;
                landed=false;
                let user='';
                if(pass)for(const e of pass.form?pass.form.elements:pass.getRootNode().querySelectorAll('input')){
                    if(e===pass||e.type==='password')break;
                    if(e instanceof HTMLInputElement&&e.value&&(named(e)&&seen(e)||/\busername\b/.test(e.autocomplete)))user=e.value;
                }
                return [self.origin,user||name,value];
            },
            gone:()=>!!value&&!(pass&&seen(pass)),
            forget(){pass=null;value=''},
            again:()=>[...document.querySelectorAll('input[type=password]')].some(seen),
        };
    })())js";
    static bool holds(const QHash<QObject*, Sending>& h, const Sending& s) { return s->view && h.value(s->view.data()) == s; }

    // At a press or an Enter. The page may be gone a moment later, and the press comes to it on another road than our question:
    // so it is asked a few times, close together at first.
    void take(QWebEngineView* v) {
        if (!offers || !offeredOn(v->page()->url())) return;
        QPointer<QWebEngineView> view = v;
        const int before = trips.value(v).began;
        for (int ms : {0, 5, 12, 25, 60, 150})
            QTimer::singleShot(ms, this, [=] {
                if (view) view->page()->runJavaScript("globalThis.__trawlTyped?.take()", QWebEngineScript::ApplicationWorld, [=](const QVariant& got) { if (view) typedIn(view, got.toList(), before); });
            });
    }
    void typedIn(QWebEngineView* v, const QVariantList& g, int before) {
        if (g.size() != 3) return;
        const QString o = g[0].toString();
        QString user = g[1].toString().trimmed();
        if (originOf(QUrl(o)) != o || (distrusted && distrusted(QUrl(o))) || neverAt(o)) return;
        if (g[2].toString().isEmpty()) { names[v] = {o, user}; return; }
        if (user.isEmpty() && names.value(v).first == o) user = names.value(v).second;
        Sending old = sent.value(v);
        if (old && !old->asked.isEmpty()) return;               // one question at a time
        if (old && old->origin == o && old->password == g[2].toString()) { old->user = user; return; }
        auto s = std::make_shared<Sent>();
        s->view = v, s->origin = o, s->user = user, s->password = g[2].toString();
        s->away = trips.value(v).began != before;               // a quick page: it left before it answered, or is there already
        s->age.start();
        sent[v] = s;
        QTimer::singleShot(waits, this, [this, w = std::weak_ptr<Sent>(s)] { if (auto s = w.lock()) letGo(s); });
        if (!s->away) watch(s); else if (trips.value(v).ended == trips.value(v).began) arrived(v);
    }
    void letGo(const Sending& s) {
        if (holds(sent, s)) sent.remove(s->view.data());
        const QString q = s->asked;
        s->asked.clear();
        keyring::wipe(s->password);
        if (!q.isEmpty() && s->view && withdraw) withdraw(s->view, q);
    }
    static constexpr int Soon = 10000;                         // ms from the press to the page's answer: later than that it was not a sign-in
    // a page that signs in without leaving: its password field goes away, and stays away
    void watch(const Sending& s) {
        QTimer::singleShot(400, this, [this, w = std::weak_ptr<Sent>(s)] {
            const Sending s = w.lock();
            if (!s || !holds(sent, s) || s->away || !s->asked.isEmpty()) return;
            if (s->age.elapsed() > Soon) { letGo(s); return; }
            s->view->page()->runJavaScript("!!globalThis.__trawlTyped?.gone()", QWebEngineScript::ApplicationWorld, [=](const QVariant& g) {
                if (!holds(sent, s) || s->away || !s->asked.isEmpty()) return;
                s->gone = g.toBool() ? s->gone + 1 : 0;
                if (s->gone >= 2) consider(s); else watch(s);
            });
        });
    }
    void leaving(QWebEngineView* v) {
        const Sending s = sent.value(v);
        if (!s || s->away || !s->asked.isEmpty()) return;
        if (s->age.elapsed() > Soon) letGo(s); else s->away = true;
    }
    void arrived(QWebEngineView* v) {
        const Sending s = sent.value(v);
        if (!s || !s->away) return;
        v->page()->runJavaScript("globalThis.__trawlTyped?.again()?self.origin:''", QWebEngineScript::ApplicationWorld, [=](const QVariant& g) {
            if (!holds(sent, s) || !s->away) return;
            if (g.toString() == s->origin) letGo(s); else consider(s);          // asked for the password again: that one was not right
        });
    }
    QString whose(const Sending& s) const { return (s->user.isEmpty() ? QString() : " for " + s->user.simplified().left(60)) + " at " + s->origin.section("://", 1); }
    // is there anything to ask? Not when it is kept already
    void consider(const Sending& s) {
        const int mine = ++s->turn;
        keys.find(s->origin, [=](const keyring::Found& f) {
            if (!holds(sent, s) || mine != s->turn) return;
            if (!f.trouble.isEmpty()) { letGo(s); return; }     // nowhere to keep it
            compare(s, f, [=](bool same, bool other) {
                if (!holds(sent, s) || mine != s->turn) return;
                if (same) letGo(s); else pose(s, other);
            });
        });
    }
    // SAME: this name has this password already; OTHER: it has another one
    void compare(const Sending& s, const keyring::Found& f, std::function<void(bool, bool)> done) {
        for (auto& a : f.accounts) if (a.user == s->user) {
            keys.secret(a.path, [=](bool good, const QByteArray& kept) {
                QByteArray typed = s->password.toUtf8();
                const bool same = good && kept == typed;
                keyring::wipe(typed);
                done(same, !same);
            });
            return;
        }
        done(false, false);
    }
    void pose(const Sending& s, bool other) {
        if (!question || neverAt(s->origin)) { letGo(s); return; }
        s->away = false;
        s->view->page()->runJavaScript("globalThis.__trawlTyped?.forget()", QWebEngineScript::ApplicationWorld);
        if (!s->askedFor.isValid()) s->askedFor.start();
        s->asked = (other ? "Replace the password kept" : "Save the password") + whose(s) + "?";
        question(s->view, s->asked, {{other ? "Replace" : "Save", [=] { s->asked.clear(); keep(s, other); }},
                                     {"Not now", [=] { s->asked.clear(); letGo(s); }},
                                     {"Never here", [=] { s->asked.clear(); setNever(s->origin, true); letGo(s); }}},
                 [=] {                                          // the page went on by itself, as after many a sign-in: asked again there
                     s->asked.clear();
                     if (holds(sent, s) && s->askedFor.elapsed() < 15000) s->away = true; else letGo(s);
                 });
    }
    void keep(const Sending& s, bool sure) {
        if (s->view) sent.remove(s->view.data());               // answered: what the page does now is no matter
        auto say = [=](const QString& t) { keyring::wipe(s->password); if (tell) tell(t); };
        keys.place([=](const QString& where) {
            if (where.isEmpty()) { say(keyring::Keyring::Nobody); return; }
            keys.find(s->origin, [=](const keyring::Found& f) {
                if (!f.trouble.isEmpty() || !f.locked.isEmpty()) { say(f.trouble.isEmpty() ? "the keyring is locked: nothing was saved" : f.trouble); return; }
                compare(s, f, [=](bool same, bool other) {
                    if (same) { say("kept already"); return; }
                    if (other && !sure) {                       // it was locked, so this could not be known before
                        if (s->view && !sent.contains(s->view.data())) { sent[s->view.data()] = s; pose(s, true); } else say("nothing was saved");
                        return;
                    }
                    keys.save(where, s->origin, s->user, s->password.toUtf8(), [=](bool good) { say(good ? "saved in " + keys.name : "the keyring did not take it: nothing was saved"); });
                });
            });
        });
    }

    void unlock() {
        const int mine = ++turn;
        const QStringList what = found.locked;
        say("unlock it in the keyring's own window");
        keys.unlock(what, [=] { if (mine == turn && stillThere(on, origin)) ask(); });
    }
    void fill(const keyring::Account& a) {
        const QPointer<QWebEngineView> v = on;
        const QString o = origin;
        const bool nameIsAll = nameOnly;
        hide();
        auto put = [=](QString password) {
            if (!stillThere(v, o)) return;
            QString code = with(Fill, {o, a.user, password});
            wipe(password);
            v->page()->runJavaScript(code, QWebEngineScript::ApplicationWorld);
            keyring::wipe(code);
        };
        if (nameIsAll) { names[v] = {o, a.user}; put({}); return; }                     // the password's turn is on the next page
        keys.secret(a.path, [=](bool good, const QByteArray& s) { if (good) put(QString::fromUtf8(s)); else if (tell) tell("the keyring did not give the password"); });
    }
    static void wipe(QString& s) { keyring::wipe(s); }

    // what is typed in the page now goes to the keyring; SURE: also over a password it has for the same name
    void save(bool sure) {
        const int mine = ++turn;
        const QPointer<QWebEngineView> v = on;
        const QString o = origin;
        auto stop = [=](const QString& why) { if (mine == turn) { Row r; r.text = why; show({r}); } };
        auto typed = [=](std::function<void(QString, QString)> then) {
            if (mine != turn || !stillThere(v, o)) return;
            v->page()->runJavaScript(with(Typed, {o}), QWebEngineScript::ApplicationWorld, [=](const QVariant& g) {
                if (mine == turn && stillThere(v, o)) then(g.toList().value(0).toString().trimmed(), g.toList().value(1).toString());
            });
        };
        typed([=](const QString&, const QString& first) {
            if (first.isEmpty()) { Row r; r.text = "type the name and the password in the page first"; show({r, saveRow()}); return; }
            say("asking the keyring…");
            keys.place([=](const QString& where) {
                if (mine != turn) return;
                if (where.isEmpty()) { stop(keyring::Keyring::Nobody); return; }
                keys.find(o, [=](const keyring::Found& f) {
                    if (mine != turn) return;
                    if (!f.trouble.isEmpty() || !f.locked.isEmpty()) { stop(f.trouble.isEmpty() ? QString("the keyring is locked") : f.trouble); return; }
                    typed([=](const QString& user, QString password) {        // read again: it may have been a while at the keyring's window
                        if (password.isEmpty()) { hide(); return; }
                        if (!sure && std::any_of(f.accounts.begin(), f.accounts.end(), [&](auto& a) { return a.user == user; })) {
                            Row yes, no;
                            yes.text = "replace the one kept for " + (user.isEmpty() ? QString("(no name)") : user), yes.right = "replace", yes.glyph = "⚿";
                            yes.run = pressed([this] { save(true); });
                            no.text = "leave it as it is", no.glyph = "✕", no.run = pressed([this] { hide(); });
                            show({no, yes});
                            since.start();
                            return;
                        }
                        keys.save(where, o, user, password.toUtf8(), [=](bool good) {
                            if (mine == turn) hide();
                            if (tell) tell(good ? "saved in " + keys.name : "the keyring did not take it: nothing was saved");
                        });
                        wipe(password);
                    });
                });
            });
        });
    }
};
