// draw.hpp — SCRIM on the desktop itself: a surface of its own under every window, one for each screen, that takes no
// clicks. A scene moves at its own pace and stands still while told to rest; a plain picture is drawn once.
//
//   scrim --draw            shows what $XDG_STATE_HOME/scrim/now names, and follows it
//   scrim --draw --pipe     is told on its standard input, one JSON object a line, and answers in the same way:
//                           {"show": "/a/scene/or/picture"}  {"rest": true}  {"quit": true}
//                           {"up": "/path"} once it stands on the screen, {"trouble": "why", "path": "…"} when it cannot
#pragma once
#include "place.hpp"
#include "scene.hpp"

#include <LayerShellQt/Window>
#include <QElapsedTimer>
#include <QFileSystemWatcher>
#include <QGuiApplication>
#include <QImageReader>
#include <QLockFile>
#include <QOpenGLWindow>
#include <QProcess>
#include <QScreen>
#include <QSocketNotifier>
#include <QTimer>

#include <memory>
#include <unistd.h>

namespace draw {

// a picture is a scene of one layer that never moves: the same way onto the screen for both
inline scene::Scene still(const QString& path) {
    scene::Scene s;
    QImageReader r(path);
    QSize size = r.size();
    if (r.transformation() & QImageIOHandler::TransformationRotate90) size.transpose();
    if (!size.isValid() || size.isEmpty()) { s.trouble = "not a picture"; return s; }
    s.folder = path, s.size = size, s.pixel = false, s.fps = 0, s.code = "void main() { color = vec4(texture(layer0, p / size).rgb, 1); }\n", s.layers = {{path, QRectF(QPointF(0, 0), size)}};
    return s;
}

class Surface : public QOpenGLWindow {
public:
    std::function<void(QString)> up;
    std::function<void(QString, QString)> trouble;
    explicit Surface(QScreen* screen) {
        QSurfaceFormat f;
        f.setRenderableType(QSurfaceFormat::OpenGLES), f.setVersion(3, 0), f.setAlphaBufferSize(0), f.setDepthBufferSize(0), f.setStencilBufferSize(0), f.setSwapInterval(0);
        setFormat(f), setScreen(screen), setFlags(Qt::FramelessWindowHint | Qt::WindowTransparentForInput);
        using L = LayerShellQt::Window;
        L* l = L::get(this);
        l->setScope("scrim-wallpaper"), l->setLayer(L::LayerBackground), l->setExclusiveZone(-1), l->setKeyboardInteractivity(L::KeyboardInteractivityNone);
        l->setAnchors(L::Anchors(L::AnchorTop | L::AnchorBottom | L::AnchorLeft | L::AnchorRight));
        m_tick.setTimerType(Qt::PreciseTimer);
        connect(&m_tick, &QTimer::timeout, this, [this] { update(); });
    }
    void take(const scene::Scene& s) { m_next = s, m_fresh = true; pace(); update(); }
    void rest(bool on) { if (on == m_rest) return; m_rest = on; if (on) m_gone = m_drawn, m_clock.invalidate(); else m_clock.start(); pace(); }

protected:
    void paintGL() override {
        const qreal r = devicePixelRatio();
        const QSize size(int(std::lround(width() * r)), int(std::lround(height() * r)));
        const bool resized = size != m_size && !m_next.folder.isEmpty();
        bool answer = false;
        if (m_fresh || resized) {
            answer = m_fresh, m_fresh = false, m_size = size;
            const bool ok = m_painter.take(m_next, size);
            if (!ok) { if (trouble) trouble(m_next.folder, m_painter.trouble); if (answer && !m_painter.now().folder.isEmpty()) m_next = m_painter.now(); pace(); answer = false; }      // the one before stays
        }
        if (!m_clock.isValid() && !m_rest) m_clock.start();
        m_drawn = m_gone + (m_clock.isValid() ? m_clock.elapsed() : 0);
        m_painter.frame(m_drawn / 1000.0, size, defaultFramebufferObject());
        if (answer) { const QString p = m_next.folder; QMetaObject::invokeMethod(this, [this, p] { if (up) up(p); }, Qt::QueuedConnection); }
    }

private:
    void pace() { if (m_rest || m_next.fps == 0) m_tick.stop(); else m_tick.start(1000 / m_next.fps); }
    scene::Painter m_painter;
    scene::Scene m_next;
    QTimer m_tick;
    QElapsedTimer m_clock;
    qint64 m_gone = 0, m_drawn = 0;                                   // milliseconds of the scene: before this run of the clock, and in the last frame
    QSize m_size;
    bool m_fresh = false, m_rest = false;
};

class Desk : public QObject {
public:
    explicit Desk(bool pipe) : m_pipe(pipe) {
        for (QScreen* s : qGuiApp->screens()) add(s);
        connect(qGuiApp, &QGuiApplication::screenAdded, this, [this](QScreen* s) { add(s); });
        connect(qGuiApp, &QGuiApplication::screenRemoved, this, [this](QScreen* s) { std::erase_if(m_all, [&](const std::unique_ptr<Surface>& w) { return w->screen() == s || w->property("of").value<QScreen*>() == s; }); });
        if (pipe) {
            auto* in = new QSocketNotifier(0, QSocketNotifier::Read, this);
            connect(in, &QSocketNotifier::activated, this, [this, in] {
                char buf[4096];
                const ssize_t n = ::read(0, buf, sizeof buf);
                if (n <= 0) { in->setEnabled(false); qApp->quit(); return; }                 // whoever told us is gone
                m_line.append(buf, n);
                for (qsizetype i; (i = m_line.indexOf('\n')) >= 0; m_line.remove(0, i + 1)) told(QJsonDocument::fromJson(m_line.left(i)).object());
                if (m_line.size() > 65536) m_line.clear();
            });
        } else {
            m_watch.addPath(QFileInfo(place::now()).path());
            connect(&m_watch, &QFileSystemWatcher::directoryChanged, this, [this] { follow(); });
            follow();
            auto* t = new QTimer(this);                               // with no desktop to do it, the change by itself is ours
            connect(t, &QTimer::timeout, this, [] { if (place::Settings::load().due(QDateTime::currentSecsSinceEpoch())) QProcess::startDetached(QCoreApplication::applicationFilePath(), {"--next"}); });
            t->start(60000);
        }
    }
    void told(const QJsonObject& o) {
        if (o["quit"].toBool()) { qApp->quit(); return; }
        if (o.contains("rest")) { m_rest = o["rest"].toBool(); for (auto& w : m_all) w->rest(m_rest); }
        if (const QString p = o["show"].toString(); !p.isEmpty()) show(p);
    }
    void show(const QString& path) {
        const scene::Scene s = scene::isScene(path) ? scene::load(path) : still(path);
        if (!s.ok()) { say({{"trouble", s.trouble}, {"path", path}}); return; }
        m_scene = s;
        m_scene.folder = path;                                        // named as it was asked for
        for (auto& w : m_all) w->take(m_scene);
    }

private:
    void follow() {
        QFile f(place::now());
        if (!f.open(QIODevice::ReadOnly)) return;
        const QString p = QString::fromUtf8(f.readAll()).trimmed();
        if (!p.isEmpty() && p != m_scene.folder) show(p);
    }
    void add(QScreen* s) {
        if (s->name().isEmpty() && s->geometry().isEmpty()) return;   // Qt's stand-in while no screen is there
        auto w = std::make_unique<Surface>(s);
        w->setProperty("of", QVariant::fromValue(s));
        w->up = [this](const QString& p) { say({{"up", p}}); };
        w->trouble = [this](const QString& p, const QString& why) { say({{"trouble", why}, {"path", p}}); };
        w->rest(m_rest);
        if (!m_scene.folder.isEmpty()) w->take(m_scene);
        w->show();
        m_all.push_back(std::move(w));
    }
    void say(const QJsonObject& o) {
        const QByteArray l = QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n';
        if (m_pipe) { fwrite(l.constData(), 1, size_t(l.size()), stdout), fflush(stdout); }
        else if (o.contains("trouble")) fprintf(stderr, "scrim: %s: %s\n", qPrintable(o["path"].toString()), qPrintable(o["trouble"].toString()));
    }
    bool m_pipe, m_rest = false;
    QByteArray m_line;
    scene::Scene m_scene;
    QFileSystemWatcher m_watch;
    std::vector<std::unique_ptr<Surface>> m_all;
};

inline int run(int argc, char** argv, bool pipe) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("scrim"), app.setQuitOnLastWindowClosed(false);
    if (app.platformName() != "wayland") { fprintf(stderr, "scrim: only a Wayland desktop with layer-shell can be drawn on\n"); return 1; }
    QDir().mkpath(QFileInfo(place::now()).path());
    QLockFile one(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/scrim-draw-" + qEnvironmentVariable("WAYLAND_DISPLAY", "0").replace('/', '_') + ".lock");
    if (!pipe && !one.tryLock(100)) return 0;                         // one already draws, and follows the same file
    Desk desk(pipe);
    return app.exec();
}

}  // namespace draw
