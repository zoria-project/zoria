// sky.hpp: a clear sheet over the windows of one screen, that takes no clicks and no keys, and the flock on it. Only what a
// penguin leaves and where it comes is drawn again; when all of them sit still, nothing is.
#pragma once
#include "sprite.hpp"
#include "windows.hpp"

#include <LayerShellQt/Window>
#include <QPainter>
#include <QPaintEvent>
#include <QRasterWindow>
#include <QScreen>
#include <QTimer>

namespace sky {

struct Settings {
    int count = 8;
    int scale = 2;                                                    // pixels to a dot, before the scale of the screen
    sprite::Colours colours = sprite::colours("plain");
    bool restOnBattery = true;
};

class Sky : public QRasterWindow {
public:
    Sky(QScreen* screen, std::uint32_t seed) : m_flock(seed), m_name(screen->name()) {
        QSurfaceFormat f;
        f.setAlphaBufferSize(8);
        setFormat(f), setScreen(screen), setFlags(Qt::FramelessWindowHint | Qt::WindowTransparentForInput);
        using L = LayerShellQt::Window;
        L* l = L::get(this);
        l->setScope("wpenguins"), l->setLayer(L::LayerTop), l->setExclusiveZone(-1), l->setKeyboardInteractivity(L::KeyboardInteractivityNone);
        l->setAnchors(L::Anchors(L::AnchorTop | L::AnchorBottom | L::AnchorLeft | L::AnchorRight));
        m_tick.setInterval(50);
        connect(&m_tick, &QTimer::timeout, this, [this] { m_flock.step(.05); drawn(); });
        flock::World w;
        w.width = screen->size().width(), w.height = w.ground = screen->size().height();
        m_flock.setWorld(w);
    }
    const QString& name() const { return m_name; }
    const flock::Flock& flock() const { return m_flock; }
    bool moving() const { return m_tick.isActive(); }

    void set(const Settings& s) {
        m_set = s;
        m_flock.setSize(sprite::Dots * s.scale), m_flock.setCount(s.count);
        drawn(), pace();
    }
    void take(const windows::Screen& s) {
        const bool other = !(s.world == m_flock.world());
        if (other) m_flock.setWorld(s.world);
        m_full = s.full;
        if (other && !m_full) drawn();                                // a window before a sleeping one hides it at once
        pace();
    }
    void hide(bool on) { m_hidden = on; pace(); }                      // behind the lock screen
    // rest: they come down, sit and stay. at once: without being seen on their way (less motion was asked for)
    void rest(bool on, bool atOnce) { m_atOnce = atOnce; m_flock.setCalm(on || atOnce); pace(); }

protected:
    // draws what was laid out, not where they are by now: only what was laid out is cleared away the next time
    void paintEvent(QPaintEvent* e) override {
        QPainter p(this);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        for (const QRect& r : e->region()) p.fillRect(r, Qt::transparent);
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        for (const Shown& b : m_shown) {
            if (!e->region().intersects(b.where.toAlignedRect())) continue;
            p.setClipRegion(e->region() - b.behind);
            p.drawImage(b.where, b.im);
        }
    }
    bool event(QEvent* e) override {
        if (e->type() == QEvent::DevicePixelRatioChange || e->type() == QEvent::Resize) QMetaObject::invokeMethod(this, [this] { drawn(); update(); }, Qt::QueuedConnection);
        return QRasterWindow::event(e);
    }

private:
    struct Shown { QImage im; QRectF where; QRegion behind; };
    void drawn() {
        const qreal dpr = devicePixelRatio();
        m_box.set(m_set.colours, std::max(1, int(std::lround(m_set.scale * dpr))));
        m_shown.clear();
        QRegion now;
        for (const flock::Bird& b : m_flock.birds()) {
            const QImage& im = m_box.of(sprite::pose(b));
            Shown s{im, QRectF(QPointF(sprite::corner(b, im.size(), m_box.px(), QPointF(b.x, b.y) * dpr)) / dpr, QSizeF(im.size()) / dpr), {}};
            const QRect box = s.where.toAlignedRect();
            now += box;
            const std::size_t n = m_flock.hiddenBy(b);
            for (std::size_t i = 0; i < n; ++i) { const flock::Rect& r = m_flock.world().windows[i].r; if (const QRect w = QRectF(r.x, r.y, r.w, r.h).toRect(); w.intersects(box)) s.behind += w; }
            m_shown.push_back(std::move(s));
        }
        update(now + m_was);
        m_was = now;
        if (m_flock.settled()) m_tick.stop();
    }
    void pace() {
        const bool away = m_full || m_hidden || !m_set.count;          // behind a full screen there is nobody to see them
        if (isVisible() == away) setVisible(!away);
        if (away) { m_tick.stop(); return; }
        if (m_atOnce && !m_flock.settled()) { for (int i = 0; i < 4000 && !m_flock.settled(); ++i) m_flock.step(.05); drawn(); }
        if (m_flock.settled()) { m_tick.stop(); return; }
        if (!m_tick.isActive()) m_tick.start();
    }

    flock::Flock m_flock;
    QString m_name;
    Settings m_set;
    sprite::Box m_box;
    std::vector<Shown> m_shown;
    QRegion m_was;                                                    // where they were laid out the last time
    QTimer m_tick;
    bool m_full = false, m_hidden = false, m_atOnce = false;
};

}  // namespace sky
