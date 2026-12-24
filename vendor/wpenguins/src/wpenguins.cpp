// WPenguins: penguins on the windows of a Wayland desktop.
//
//   wpenguins [-n COUNT] [--colours NAME | K=#0b0d10,W=…] [--scale DOT] [--battery rest|play]
//       lets them out, or tells the ones that are out already
//   wpenguins --stop | --toggle
//   wpenguins --keeper [OPTIONS]     for a desktop that keeps them: takes the place of one that runs, ends with its input, and
//       reads lines of JSON there: {"args": ["-n", "12"], "still": false, "hidden": false}. It ends with 0 when they were
//       called in (--stop, --toggle), with 4 when another keeper took them over.
//   wpenguins --picture OUT.png [--colours …] [--scale DOT]      every pose on one sheet, with no screen
#include "sky.hpp"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusReply>
#include <QDBusVariant>
#include <QDir>
#include <QGuiApplication>
#include <QSocketNotifier>
#include <QThread>

#include <cstdio>
#include <memory>
#include <unistd.h>

constexpr const char* Bus = "io.github.zoria_project.wpenguins";
constexpr const char* Usage =
    "wpenguins [OPTIONS]        lets penguins out on your windows, or tells the ones that are out\n"
    "  -n, --count COUNT        how many on each screen, 0 to 40 (8)\n"
    "  --colours NAME           plain, ghost, redline, saccharin, cirrus, or by hand: K=#0b0d10,W=#ffffff,…\n"
    "                           (K black, D its light, W belly, S its shade, O beak, Y its light, R and P umbrella)\n"
    "  --scale DOT              how big: pixels to a dot, 1 to 6 (2)\n"
    "  --battery rest|play      on battery they sit and stay (rest), or do as always\n"
    "wpenguins --stop           calls them in\n"
    "wpenguins --toggle         out, or in\n"
    "wpenguins --keeper         for a desktop's shell: reads what to do from its input, ends with it\n"
    "wpenguins --picture FILE   all their poses, drawn into a PNG";

// the options over what there is; says what is wrong, or nothing
static QString read(const QStringList& args, sky::Settings& s) {
    sky::Settings t = s;
    for (qsizetype i = 0; i < args.size(); ++i) {
        QString key = args[i], value;
        if (const auto eq = key.indexOf('='); key.startsWith("--") && eq > 0) value = key.mid(eq + 1), key.truncate(eq);
        else if (++i < args.size()) value = args[i];
        else return key + " needs a value, or is not known";
        bool ok = true;
        if (key == "-n" || key == "--count") { t.count = value.toInt(&ok); ok = ok && t.count >= 0 && t.count <= 40; }
        else if (key == "--scale") { t.scale = value.toInt(&ok); ok = ok && t.scale >= 1 && t.scale <= 6; }
        else if (key == "--colours" || key == "--colors") { t.colours = sprite::colours(value); ok = !t.colours.of.isEmpty(); }
        else if (key == "--battery") { ok = value == "rest" || value == "play"; t.restOnBattery = value != "play"; }
        else return key + " is not known";
        if (!ok) return key + ": " + value + " will not do";
    }
    s = t;
    return {};
}

static bool onBattery() {
    QDir d(qEnvironmentVariable("WPENGUINS_POWER", "/sys/class/power_supply"));
    bool cell = false;
    for (const QString& n : d.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const auto say = [&](const char* f) { QFile q(d.filePath(n + "/" + f)); return q.open(QIODevice::ReadOnly) ? QString::fromLatin1(q.readAll()).trimmed() : QString(); };
        if (say("scope") == "Device") continue;                       // the battery of a mouse
        if (say("type") == "Battery") cell |= say("status") == "Discharging";
        else if (say("online") == "1") return false;
    }
    return cell;
}

class Keeper : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.zoria_project.wpenguins")
public:
    explicit Keeper(const sky::Settings& s) : m_set(s) {
        for (QScreen* x : qGuiApp->screens()) add(x);
        connect(qGuiApp, &QGuiApplication::screenAdded, this, [this](QScreen* x) { add(x); });
        connect(qGuiApp, &QGuiApplication::screenRemoved, this, [this](QScreen* x) { std::erase_if(m_skies, [x](const auto& k) { return k->name() == x->name(); }); });
        if (const QString p = windows::Wayfire::socket(); !p.isEmpty()) {
            m_source = std::make_unique<windows::Wayfire>(p);
            m_source->tell = [this](const windows::Screens& all) { m_all = all; for (auto& k : m_skies) if (all.contains(k->name())) k->take(all[k->name()]); };
        } else fprintf(stderr, "wpenguins: this compositor does not tell where its windows are (Wayfire does); they have the bottom of the screen\n");
        connect(&m_power, &QTimer::timeout, this, [this] { mood(); });
        m_power.start(20000);
        // less motion, when the desktop says so
        auto call = QDBusMessage::createMethodCall("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop", "org.freedesktop.portal.Settings", "ReadOne");
        call << "org.freedesktop.appearance" << "reduced-motion";
        auto* w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call, 3000), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] { const QDBusPendingReply<QDBusVariant> r = *w; if (!r.isError()) m_less = r.value().variant().toUInt() == 1, mood(); w->deleteLater(); });
        QDBusConnection::sessionBus().connect("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop", "org.freedesktop.portal.Settings", "SettingChanged", this, SLOT(portal(QString, QString, QDBusVariant)));
        mood();
    }
    // the desktop that keeps them speaks through a pipe: a line at a time, and its end is theirs
    void listen() {
        auto* n = new QSocketNotifier(0, QSocketNotifier::Read, this);
        connect(n, &QSocketNotifier::activated, this, [this, n] {
            char b[4096];
            const ssize_t got = ::read(0, b, sizeof b);
            if (got <= 0) { n->setEnabled(false); qApp->quit(); return; }
            m_said.append(b, got);
            for (qsizetype e; (e = m_said.indexOf('\n')) >= 0; m_said.remove(0, e + 1)) told(QJsonDocument::fromJson(m_said.left(e)).object());
        });
    }
public slots:
    Q_SCRIPTABLE QString Tell(const QStringList& args) {
        const QString wrong = read(args, m_set);
        if (wrong.isEmpty()) { for (auto& k : m_skies) k->set(m_set); mood(); }
        return wrong;
    }
    Q_SCRIPTABLE void Stop() { QMetaObject::invokeMethod(qApp, &QCoreApplication::quit, Qt::QueuedConnection); }
    Q_SCRIPTABLE void Yield() { QMetaObject::invokeMethod(qApp, [] { QCoreApplication::exit(4); }, Qt::QueuedConnection); }
    // where each of them is, for tests and for the curious
    Q_SCRIPTABLE QString Where() const {
        static const char* const does[] = {"float", "tumble", "walk", "climb", "sit", "slide", "daze"};
        QJsonObject all;
        for (const auto& k : m_skies) {
            QJsonArray birds;
            for (const flock::Bird& b : k->flock().birds()) birds << QJsonObject{{"does", does[int(b.does)]}, {"x", b.x}, {"y", b.y}, {"on", qint64(b.on)}};
            all[k->name()] = QJsonObject{{"birds", birds}, {"windows", qint64(k->flock().world().windows.size())}, {"seen", k->isVisible()}, {"moving", k->moving()}, {"ground", k->flock().world().ground}};
        }
        return QString::fromUtf8(QJsonDocument(all).toJson(QJsonDocument::Compact));
    }
private slots:
    void portal(const QString& space, const QString& key, const QDBusVariant& v) { if (space == "org.freedesktop.appearance" && key == "reduced-motion") m_less = v.variant().toUInt() == 1, mood(); }

private:
    void told(const QJsonObject& o) {
        if (o.contains("args")) {
            QStringList args;
            for (const auto& a : o["args"].toArray()) args << a.toString();
            if (const QString wrong = Tell(args); !wrong.isEmpty()) fprintf(stderr, "wpenguins: %s\n", qPrintable(wrong));
        }
        if (o.contains("still")) m_still = o["still"].toBool(), mood();
        if (o.contains("hidden")) { m_hidden = o["hidden"].toBool(); for (auto& k : m_skies) k->hide(m_hidden); }
    }
    void add(QScreen* x) {
        if (x->name().isEmpty() || x->size().isEmpty()) return;       // Qt's stand-in while there is no screen
        auto k = std::make_unique<sky::Sky>(x, std::random_device{}());
        if (m_all.contains(k->name())) k->take(m_all[k->name()]);
        k->hide(m_hidden), k->rest(m_rest, m_less || m_still), k->set(m_set);
        m_skies.push_back(std::move(k));
    }
    void mood() { m_rest = m_set.restOnBattery && onBattery(); for (auto& k : m_skies) k->rest(m_rest, m_less || m_still); }

    sky::Settings m_set;
    windows::Screens m_all;
    std::vector<std::unique_ptr<sky::Sky>> m_skies;
    std::unique_ptr<windows::Wayfire> m_source;
    QTimer m_power;
    QByteArray m_said;
    bool m_rest = false, m_less = false, m_still = false, m_hidden = false;   // still, hidden: the keeper's word
};

static int picture(const QString& to, const sky::Settings& s) {
    using namespace flock;
    std::vector<Bird> all;
    const auto one = [&all](Does d, auto... set) { Bird b; b.does = d, b.until = 9; (set(b), ...); all.push_back(b); };
    one(Does::Float), one(Does::Float, [](Bird& b) { b.age = .5; });
    for (int i = 0; i < 4; ++i) one(Does::Walk, [i](Bird& b) { b.way = i * 7 + 1; });
    one(Does::Walk, [](Bird& b) { b.dir = -1; });
    for (int side : {1, -1}) for (int up : {-1, 1}) one(Does::Climb, [=](Bird& b) { b.side = side, b.up = up; });
    one(Does::Sit), one(Does::Sit, [](Bird& b) { b.until = 1e9; }), one(Does::Slide), one(Does::Daze, [](Bird& b) { b.age = .5; });
    for (int a : {0, 45, 90, 180, 225}) one(Does::Tumble, [a](Bird& b) { b.turn = a; });
    sprite::Box box;
    box.set(s.colours, s.scale);
    const int cell = 42 * s.scale, across = 5, down = int(all.size() + across - 1) / across;
    QImage im(cell * across, cell * down, QImage::Format_ARGB32_Premultiplied);
    im.fill(Qt::transparent);
    QPainter p(&im);
    for (int i = 0; i < int(all.size()); ++i) {
        const QImage& b = box.of(sprite::pose(all[i]));
        p.drawImage(cell * (i % across) + (cell - b.width()) / 2, cell * (i / across) + (cell - b.height()) / 2, b);
    }
    p.end();
    return im.save(to) ? 0 : (fprintf(stderr, "wpenguins: cannot write %s\n", qPrintable(to)), 1);
}

int main(int argc, char** argv) {
    QStringList args;
    for (int i = 1; i < argc; ++i) args << QString::fromLocal8Bit(argv[i]);
    if (args.contains("-h") || args.contains("--help")) { puts(Usage); return 0; }
    sky::Settings s;
    QString to;
    if (args.value(0) == "--picture") { to = args.value(1); args = args.mid(2); if (to.isEmpty()) { fprintf(stderr, "%s\n", Usage); return 2; } }
    const bool stop = args.removeAll("--stop") > 0, toggle = args.removeAll("--toggle") > 0, keeper = args.removeAll("--keeper") > 0;
    if (const QString wrong = read(args, s); !wrong.isEmpty()) { fprintf(stderr, "wpenguins: %s\n\n%s\n", qPrintable(wrong), Usage); return 2; }
    if (!to.isEmpty()) return picture(to, s);

    {
        QCoreApplication early(argc, argv);                           // before any window: is there one already?
        auto bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, "early");      // of its own: it ends with this block
        if (!bus.isConnected()) { fprintf(stderr, "wpenguins: there is no session bus\n"); return 1; }
        if (bus.interface()->isServiceRegistered(Bus)) {
            QDBusInterface it(Bus, "/", Bus, bus);
            if (keeper) {
                it.call("Yield");
                for (int i = 0; i < 60 && bus.interface()->isServiceRegistered(Bus); ++i) QThread::msleep(50);
            } else {
            if (stop || toggle) { it.call("Stop"); return 0; }
            const QDBusReply<QString> r = it.call("Tell", args);
            if (r.isValid() && r.value().isEmpty()) return 0;
            fprintf(stderr, "wpenguins: %s\n", qPrintable(r.isValid() ? r.value() : r.error().message()));
            return 1;
            }
        }
        if (stop) return 0;
        bus = QDBusConnection(QString());
        QDBusConnection::disconnectFromBus("early");
    }
    qputenv("QT_QPA_PLATFORM", "wayland");
    QGuiApplication app(argc, argv);
    app.setApplicationName("wpenguins"), app.setQuitOnLastWindowClosed(false);
    auto bus = QDBusConnection::sessionBus();
    Keeper keeper_(s);
    if (!bus.registerObject("/", &keeper_, QDBusConnection::ExportScriptableSlots) || !bus.registerService(Bus)) { fprintf(stderr, "wpenguins: another one was faster\n"); return 1; }
    if (keeper) keeper_.listen();
    return app.exec();
}
