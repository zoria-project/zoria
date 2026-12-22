// viz.hpp — the pictures of what is sounding (the user's pick, 2026-12-21): beside the cover in the playing bar, and
// large in "now playing" for who prefers one to its field (field.hpp). Seven of them: bars, mirror, scope, curve, waterfall, horizon (a sun over a grid,
// the spectrum standing on its edge as mountains) and binary (the samples themselves, sixteen bits each, as they
// pass). All drawn from the real samples (tap.hpp), in the look's own colours; still while nothing plays.
#pragma once

#include "tap.hpp"

#include <QContextMenuEvent>
#include <QLinearGradient>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QWidget>

#include <deque>
#include <functional>

namespace music {

struct VisualMode { const char* id; const char* name; char32_t glyph; };
inline const std::vector<VisualMode>& visualModes() {
    static const std::vector<VisualMode> m = {
        {"bars", "Bars", 0xF0128}, {"mirror", "Mirror", 0xF0E95}, {"scope", "Scope", 0xF095B}, {"curve", "Curve", 0xF0C50},
        {"waterfall", "Waterfall", 0xF0729}, {"horizon", "Horizon", 0xF059A}, {"binary", "Binary", 0xF12A7},
        {"field", "Field", 0}};                                     // the last only large, as "now playing" (field.hpp)
    return m;
}
constexpr int FIELD = 7;
inline int visualIndex(const QString& id) {
    for (size_t i = 0; i < visualModes().size(); i++) if (id == visualModes()[i].id) return int(i);
    return 0;
}

class Visual : public QWidget {
public:
    static constexpr int N = 48;              // bands
    static constexpr int WIN = 2048;          // samples in a window
    Tap* tap;
    std::function<double()> place;            // where the song is (seconds)
    std::function<bool()> sounding;           // something plays (not paused)
    std::function<void()> clicked;            // a left click (the bar's small one opens the large)
    std::function<void(int)> picked;          // a mode chosen from its menu
    int mode = 0;
    bool large = false;
    QColor ink, warm, text, dim, faint, ground;
    std::vector<float> lvl = std::vector<float>(N, 0.f), peak = std::vector<float>(N, 0.f), wave = std::vector<float>(WIN, 0.f);
    std::deque<std::vector<float>> fall;
    struct Line { int64_t offset; std::vector<int16_t> v; };
    std::deque<Line> lines;
    double grid = 0;                          // the horizon's grid, travelled
    QTimer tick;

    Visual(Tap* t, bool big) : tap(t), large(big) {
        setAttribute(Qt::WA_OpaquePaintEvent);
        setCursor(big ? Qt::ArrowCursor : Qt::PointingHandCursor);
        tick.setInterval(33);
        QObject::connect(&tick, &QTimer::timeout, this, [this] { step(); });
    }
    void showEvent(QShowEvent*) override { tick.start(); }
    void hideEvent(QHideEvent*) override { tick.stop(); }
    int kinds() const { return large ? FIELD + 1 : FIELD; }
    void setMode(int m) { mode = std::clamp(m, 0, kinds() - 1); fall.clear(); lines.clear(); update(); }

    virtual void step() {
        const bool on = sounding && sounding();
        float b[N];
        bool got = false;
        if (on && tap) {
            got = tap->samples(place ? place() : 0, WIN, wave.data());
            if (got) Tap::bands(wave.data(), WIN, N, b);
        }
        if (!got) { std::fill(b, b + N, 0.f); for (float& w : wave) w *= 0.6f; }
        for (int i = 0; i < N; i++) {
            lvl[size_t(i)] = b[i] > lvl[size_t(i)] ? b[i] : std::max(0.f, lvl[size_t(i)] - 0.045f);       // up at once, down slowly
            peak[size_t(i)] = std::max(lvl[size_t(i)], peak[size_t(i)] - 0.012f);
        }
        if (mode == 4) { fall.push_front(lvl); while (int(fall.size()) > height() / (large ? 4 : 2) + 1) fall.pop_back(); }
        if (mode == 5) grid = std::fmod(grid + (on ? 0.012 + 0.05 * lvl[1] : 0.0), 1.0);
        if (mode == 6 && got) {
            const int per = large ? 6 : 3;
            Line l{tap->offsetAt(place ? place() : 0), {}};
            for (int k = 0; k < per; k++) l.v.push_back(int16_t(std::clamp(wave[size_t(WIN - 1 - (per - 1 - k) * 37)], -1.f, 1.f) * 32767));
            lines.push_front(l);
            while (int(lines.size()) > 64) lines.pop_back();
        }
        bool still = !on && std::all_of(lvl.begin(), lvl.end(), [](float v) { return v <= 0.f; });
        if (!still || mode == 6) update();
    }

    void mousePressEvent(QMouseEvent* ev) override { if (ev->button() == Qt::LeftButton && clicked) clicked(); }
    void contextMenuEvent(QContextMenuEvent* ev) override {
        QMenu menu(this);
        for (size_t i = 0; i < size_t(kinds()); i++) {
            QAction* a = menu.addAction(visualModes()[i].name);
            a->setCheckable(true);
            a->setChecked(int(i) == mode);
            QObject::connect(a, &QAction::triggered, this, [this, i] { setMode(int(i)); if (picked) picked(int(i)); });
        }
        menu.exec(ev->globalPos());
    }
    void wheelEvent(QWheelEvent* ev) override {                     // the wheel goes through the pictures
        int n = kinds();
        setMode((mode + (ev->angleDelta().y() < 0 ? 1 : n - 1)) % n);
        if (picked) picked(mode);
        ev->accept();
    }

    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const double W = width(), H = height(), bw = W / N;
        p.fillRect(rect(), ground);
        auto alpha = [](QColor c, double a) { c.setAlphaF(float(std::clamp(a, 0.0, 1.0))); return c; };
        switch (mode) {
        case 0:                                                     // bars, with the peaks falling behind
            for (int i = 0; i < N; i++) {
                double h = lvl[size_t(i)] * (H - 4);
                p.fillRect(QRectF(i * bw + 1, H - h, bw - 2, h), alpha(ink, 0.35 + 0.65 * lvl[size_t(i)]));
                if (peak[size_t(i)] > 0.01f) p.fillRect(QRectF(i * bw + 1, H - peak[size_t(i)] * (H - 4) - 2, bw - 2, 2), ink);
            }
            break;
        case 1:                                                     // mirror: about the middle
            for (int i = 0; i < N; i++) {
                double h = lvl[size_t(i)] * (H / 2 - 2);
                p.fillRect(QRectF(i * bw + 1, H / 2 - h, bw - 2, 2 * h + 1), alpha(ink, 0.4 + 0.6 * lvl[size_t(i)]));
            }
            break;
        case 2: {                                                   // scope: the wave itself
            QPainterPath path;
            const int n = WIN / 2;
            for (int k = 0; k <= int(W); k += 2) {
                double y = H / 2 - wave[size_t(WIN - n + k * (n - 1) / std::max(1, int(W)))] * (H / 2 - 2);
                if (k == 0) path.moveTo(k, y); else path.lineTo(k, y);
            }
            p.setPen(QPen(ink, large ? 2.2 : 1.5));
            p.drawPath(path);
            break;
        }
        case 3: {                                                   // curve: the spectrum as one line, filled under
            QPainterPath path;
            path.moveTo(0, H);
            for (int i = 0; i < N; i++) path.lineTo(i * bw + bw / 2, H - lvl[size_t(i)] * (H - 6));
            path.lineTo(W, H);
            p.fillPath(path, alpha(ink, 0.22));
            QPainterPath line;
            for (int i = 0; i < N; i++) { QPointF pt(i * bw + bw / 2, H - lvl[size_t(i)] * (H - 6)); if (i == 0) line.moveTo(pt); else line.lineTo(pt); }
            p.setPen(QPen(ink, large ? 2.4 : 1.6));
            p.drawPath(line);
            break;
        }
        case 4: {                                                   // waterfall: the newest on top, the past running down
            const double rh = large ? 4 : 2;
            for (size_t r = 0; r < fall.size(); r++)
                for (int i = 0; i < N; i++) {
                    double v = fall[r][size_t(i)] * (1.0 - double(r) / std::max<size_t>(1, fall.size()));
                    if (v > 0.02) p.fillRect(QRectF(i * bw, r * rh, bw - 0.5, rh), alpha(ink, v));
                }
            break;
        }
        case 5: {                                                   // horizon
            const double hz = H * 0.56, sr = H * (large ? 0.34 : 0.4), sx = W / 2;
            QLinearGradient sky(0, 0, 0, hz);
            sky.setColorAt(0, ground), sky.setColorAt(1, alpha(ink, 0.18));
            p.fillRect(QRectF(0, 0, W, hz), sky);
            QLinearGradient sun(0, hz - sr, 0, hz);
            sun.setColorAt(0, warm), sun.setColorAt(1, ink);
            p.save();
            QPainterPath disc;
            disc.addEllipse(QPointF(sx, hz), sr, sr);
            QPainterPath upper;
            upper.addRect(QRectF(0, 0, W, hz));
            p.setClipPath(disc.intersected(upper));
            p.fillRect(QRectF(sx - sr, hz - sr, 2 * sr, sr), sun);
            for (int k = 0; k < 6; k++) {                           // the sun's cuts, wider towards the horizon
                double y = hz - sr * 0.55 + k * sr * 0.095;
                p.fillRect(QRectF(sx - sr, y, 2 * sr, 0.8 + k * sr * 0.022), ground);
            }
            p.restore();
            QPainterPath hills;                                     // the spectrum from the middle out, both ways
            hills.moveTo(0, hz);
            const int M = 2 * N - 1;
            for (int i = 0; i < M; i++) {
                int j = std::abs(i - (N - 1));
                double out = double(j) / (N - 1);
                hills.lineTo(W * i / (M - 1), hz - lvl[size_t(j)] * H * 0.4 * (0.25 + 0.75 * out));
            }
            hills.lineTo(W, hz);
            hills.closeSubpath();
            p.fillPath(hills, ground);
            p.setPen(QPen(warm, large ? 1.8 : 1.1));
            p.drawPath(hills);
            QLinearGradient floor(0, hz, 0, H);
            floor.setColorAt(0, alpha(ink, 0.22)), floor.setColorAt(1, ground);
            p.fillRect(QRectF(0, hz, W, H - hz), floor);
            p.setPen(QPen(alpha(ink, 0.8), 1));
            for (int k = 0; k < 10; k++) {                          // the grid, coming on
                double d = (k + grid) / 10.0, y = hz + (H - hz) * d * d;
                p.setPen(QPen(alpha(ink, 0.15 + 0.7 * d), 1));
                p.drawLine(QPointF(0, y), QPointF(W, y));
            }
            p.setPen(QPen(alpha(ink, 0.45), 1));
            for (int k = -12; k <= 12; k++) p.drawLine(QPointF(sx + k * W * 0.012, hz), QPointF(sx + k * W * 0.17, H));
            break;
        }
        case 6: {                                                   // binary: each sample's sixteen bits, newest on top
            QFont f("monospace");
            f.setStyleHint(QFont::Monospace);
            f.setPixelSize(large ? 15 : 8);
            p.setFont(f);
            const QFontMetricsF fm(f);
            const double lh = fm.height() * (large ? 1.1 : 1.0), cw = fm.horizontalAdvance('0');
            for (size_t r = 0; r < lines.size() && r * lh < H; r++) {
                const double y = r * lh + fm.ascent() + 1, fade = 1.0 - r * lh / H;
                double x = 3;
                if (large || W > 260) {
                    p.setPen(alpha(dim, 0.8 * fade));
                    QString off = QString("%1").arg(lines[r].offset, 8, 16, QChar('0'));
                    p.drawText(QPointF(x, y), off);
                    x += cw * 9.5;
                }
                for (int16_t v : lines[r].v) {
                    if (x + cw * 17 > W) break;
                    const quint16 u = quint16(v);
                    const double level = std::abs(int(v)) / 32768.0;
                    for (int q = 15; q >= 0; q--) {
                        bool one = (u >> q) & 1;
                        p.setPen(one ? alpha(ink, (0.4 + 0.6 * level) * fade) : alpha(faint, 0.9 * fade));
                        p.drawText(QPointF(x, y), one ? "1" : "0");
                        x += cw;
                        if (q == 8) x += cw * 0.4;
                    }
                    x += cw;
                }
                if (large && x + cw * 30 < W) {
                    p.setPen(alpha(text, 0.55 * fade));
                    QStringList nums;
                    for (int16_t v : lines[r].v) nums << QString("%1%2").arg(v >= 0 ? "+" : "").arg(v);
                    p.drawText(QPointF(x + cw, y), nums.join(" "));
                }
            }
            if (!lines.empty()) p.fillRect(QRectF(0, 0, W, lh + 1), alpha(ink, 0.10));
            break;
        }
        }
    }
};

}  // namespace music
