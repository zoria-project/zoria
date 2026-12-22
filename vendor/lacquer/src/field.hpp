// field.hpp — "now playing" (the user's pick, 2026-12-22): a field of points the sound carries. Nothing in it stands for
// the music; it only moves by it, faster with what is loud and with every beat, and comes to rest when nothing plays.
// Over it the song's title, the one before it falling apart into noise, and the one after it coming out of the noise
// letter by letter, as far as this song has got. One look for every music; the colours are the cover's (tone.hpp).
// The seven other pictures (viz.hpp) can stand in its place: a right click.
#pragma once

#include "viz.hpp"

#include <QRandomGenerator>
#include <QResizeEvent>

namespace music {

// s as far as it is known: a part `known` (0..1) of its letters, the rest noise that changes with `turn`
inline QString outOfNoise(const QString& s, double known, int seed, int turn) {
    static const QList<uint> noise = QStringLiteral("░▒▓▚▞▙▟▛▜∴∵ΣΔΞ01/\\|<>").toUcs4();
    QString out;
    const QList<uint> in = s.toUcs4();
    for (qsizetype i = 0; i < in.size(); i++) {
        const char32_t c = in[i];
        if (c == U' ' || known >= 1 || double((quint64(i) * 7919u + quint64(seed) * 104729u) % 97u) / 97.0 < known) out += QString::fromUcs4(&c, 1);
        else { const char32_t n = noise[qsizetype((quint64(turn) + quint64(i) * 3u + quint64(seed)) % quint64(noise.size()))]; out += QString::fromUcs4(&n, 1); }
    }
    return out;
}

class Stage : public Visual {
public:
    QColor a, b;                                // the cover's two colours
    QString now, by, meta, next, was;           // what plays, whose, its album; what follows; what was before
    std::function<double()> progress;           // 0..1 of the song; under 0: it has no known end
    QWidget* panel = nullptr;                   // the queue, at the right
    QString mono;
    explicit Stage(Tap* t) : Visual(t, true) { setMode(FIELD); }

    int panelWidth() const { return panel && width() >= 720 ? std::clamp(int(width() * 0.32), 270, 380) : 0; }
    void resizeEvent(QResizeEvent* ev) override {
        Visual::resizeEvent(ev);
        const int w = panelWidth();
        if (panel) { panel->setVisible(w > 0); panel->setGeometry(width() - w, 0, w, height()); }
        shade = QPixmap();
        scatter();
    }
    void scatter() {
        // drawn at the screen's own fineness, but never more than two million points a frame
        fine = devicePixelRatioF();
        if (width() * height() * fine * fine > 2e6) fine = std::sqrt(2e6 / std::max(1, width() * height()));
        trail = QImage(QSize(std::max(1, int(width() * fine)), std::max(1, int(height() * fine))), QImage::Format_RGB32);
        trail.fill(ground);
        auto* r = QRandomGenerator::global();
        points.resize(size_t(std::clamp(width() * height() / 150, 1500, 9000)));
        for (auto& p : points) p = {float(r->generateDouble() * width()), float(r->generateDouble() * height()), float(r->generateDouble())};
        for (int i = 0; i < 30; i++) move(0.8);                         // the field is there at once, not only after a second
    }
    void wheelEvent(QWheelEvent* ev) override { ev->accept(); }         // the wheel is the queue's here: past its end it must not change the picture
    void recolour() { shade = QPixmap(); if (!trail.isNull()) update(); }

    void step() override {
        Visual::step();
        const bool on = sounding && sounding();
        going += ((on ? 1.0 : 0.0) - going) * 0.06;
        if (!on && going < 0.01) { if (going > 0) { going = 0; update(); } return; }
        double low = 0, whole = 0;
        for (int i = 0; i < N; i++) { whole += lvl[size_t(i)]; if (i < 9) low += lvl[size_t(i)]; }
        low /= 9, whole /= N;
        beat = std::max(beat * 0.80, std::clamp((low - calm) * 4.0, 0.0, 1.0));      // louder below than it has been: a beat
        calm += (low - calm) * 0.08;
        push = 0.35 + 1.1 * whole + 1.5 * beat;
        turn += going;
        if (mode == FIELD) move(going * push);
        update();
    }
    void paintEvent(QPaintEvent* ev) override {
        if (mode != FIELD) Visual::paintEvent(ev);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform, fine != devicePixelRatioF());
        if (mode == FIELD) p.drawImage(rect(), trail);
        p.drawPixmap(0, 0, shadow());
        words(p);
    }

private:
    struct Point { float x, y, h; };
    std::vector<Point> points;
    QImage trail;                               // where the points have been, fading
    QPixmap shade;                              // the ground let through behind the words and the queue
    double fine = 1, time = 0, going = 0, beat = 0, calm = 0, push = 0.35, turn = 0;

    void move(double by) {
        time += 0.033 * std::min(1.6, 0.4 + by * 0.5);
        // what is there fades to the ground, by at least one shade a frame, so nothing is left standing
        const int g[3] = {ground.blue(), ground.green(), ground.red()};
        for (int y = 0; y < trail.height(); y++) {
            uchar* q = trail.scanLine(y);
            for (int x = 0; x < trail.width(); x++, q += 4)
                for (int k = 0; k < 3; k++) { const int d = g[k] - q[k]; q[k] = uchar(q[k] + ((d * 17 + (d > 0 ? 255 : 0)) >> 8)); }
        }
        const float W = float(width()), H = float(height()), t = float(time);
        const int dot = std::max(1, int(std::lround(1.4 * fine)));
        auto* r = QRandomGenerator::global();
        for (auto& p : points) {
            const float way = std::sin(p.x * 0.0058f + t * 0.21f) * 2.1f + std::cos(p.y * 0.0079f - t * 0.17f) * 1.7f + std::sin((p.x + p.y) * 0.0032f + t * 0.11f) * 1.3f;
            const float far = float(by) * 2.3f * (0.5f + p.h);
            p.x += std::cos(way) * far, p.y += std::sin(way) * far;
            if (p.x < 0 || p.x >= W || p.y < 0 || p.y >= H || r->bounded(500) == 0) p.x = float(r->generateDouble()) * W, p.y = float(r->generateDouble()) * H;
            const bool second = p.h < 0.17f;
            const QColor& c = second ? b : a;
            const int al = int(256 * (second ? 0.60 : std::min(0.95, 0.30 + 0.55 * std::min(1.3, 0.35 + by) * double(p.h))));
            const int in[3] = {c.blue(), c.green(), c.red()};
            const int X = int(double(p.x) * fine), Y = int(double(p.y) * fine);
            for (int y = Y; y < std::min(Y + dot, trail.height()); y++) {
                uchar* q = trail.scanLine(y) + std::min(X, trail.width() - 1) * 4;
                for (int x = X; x < std::min(X + dot, trail.width()); x++, q += 4)
                    for (int k = 0; k < 3; k++) q[k] = uchar(q[k] + (((in[k] - q[k]) * al) >> 8));
            }
        }
    }
    const QPixmap& shadow() {
        if (!shade.isNull()) return shade;
        const qreal d = devicePixelRatioF();
        shade = QPixmap(size() * d);
        shade.setDevicePixelRatio(d);
        shade.fill(Qt::transparent);
        QPainter p(&shade);
        auto with = [&](double al) { QColor c = ground; c.setAlphaF(float(al)); return c; };
        const double W = width(), H = height(), pw = panelWidth();
        p.save();                                                       // an oval behind the words, soft at its edge
        p.translate((W - pw) * 0.40, H * 0.5);
        p.scale((W - pw) * 0.68, H * 0.42);
        QRadialGradient g(0, 0, 1);
        g.setColorAt(0, with(0.74)), g.setColorAt(0.5, with(0.52)), g.setColorAt(1, with(0));
        p.fillRect(QRectF(-1, -1, 2, 2), g);
        p.restore();
        if (pw > 0) {                                                   // and the queue's side, coming in from nothing
            QLinearGradient l(W - pw - 90, 0, W - pw + 40, 0);
            l.setColorAt(0, with(0)), l.setColorAt(1, with(0.72));
            p.fillRect(QRectF(W - pw - 90, 0, pw + 90, H), l);
        }
        return shade;
    }
    void words(QPainter& p) {
        const double pad = std::clamp(width() * 0.05, 24.0, 64.0), wide = width() - panelWidth() - 2 * pad;
        if (wide < 80) return;
        QFont big = font();
        big.setWeight(QFont::Bold);
        QRectF box;
        int px = std::clamp(int(height() / 9), 26, 66);
        for (;; px -= 4) {                                              // as large as fits on two lines
            big.setPixelSize(px);
            box = QFontMetricsF(big).boundingRect(QRectF(0, 0, wide, 1e4), Qt::TextWordWrap, now);
            if (px <= 24 || (box.height() < px * 2.9 && box.width() <= wide)) break;
        }
        QFont small = font(), line(mono.isEmpty() ? QString("monospace") : mono);
        small.setPixelSize(17);
        line.setPixelSize(16);
        line.setStyleHint(QFont::Monospace);
        const QFontMetricsF lm(line);
        const double done = progress ? progress() : -1, titled = std::min(box.height(), px * 2.9);
        double y = std::max(34.0, (height() - titled - 130) / 2);
        const int spin = int(turn / 4);
        auto let = [&](const QString& s, double known, int seed) { return outOfNoise(lm.elidedText(s, Qt::ElideRight, wide), known, seed, spin); };
        if (!was.isEmpty() && done >= 0) { p.setFont(line); p.setPen(b); p.drawText(QPointF(pad, y), let(was, std::max(0.0, 1 - done * 3), 7)); }
        y += 14;
        QString title = now;
        if (beat > 0.55)                                                // a hard beat: a letter gives way for a moment
            for (qsizetype i = 0; i < title.size(); i++) if (!title[i].isSpace() && !title[i].isSurrogate() && QRandomGenerator::global()->bounded(160) == 0) title[i] = u'▒';
        p.setFont(big);
        p.setPen(text);
        p.drawText(QRectF(pad, y, wide, px * 2.9), Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, title);
        y += titled + 26;
        p.setFont(small);
        const QFontMetricsF sm(small);
        const QString who = sm.elidedText(by, Qt::ElideRight, wide);
        p.setPen(a);
        p.drawText(QPointF(pad, y), who);
        if (!meta.isEmpty()) {
            const double x = pad + sm.horizontalAdvance(who) + 14, left = wide - (x - pad);
            p.setPen(dim);
            if (left > 60) p.drawText(QPointF(x, y), sm.elidedText(meta, Qt::ElideRight, left));
        }
        if (next.isEmpty() || done < 0) return;
        QColor c = text;
        c.setAlphaF(float(0.45 + 0.5 * std::clamp(done, 0.0, 1.0)));
        p.setFont(line);
        p.setPen(c);
        p.drawText(QPointF(pad, y + 56), let(next, done, 3));
    }
};

}  // namespace music
