// sprite.hpp: from the letters of art.hpp to a picture, in the colours asked for.
#pragma once
#include "art.hpp"
#include "flock.hpp"

#include <QColor>
#include <QHash>
#include <QImage>
#include <QStringList>
#include <QTransform>

namespace sprite {

constexpr int Dots = 26;                                              // a penguin is so many dots wide and high

struct Colours {
    QHash<char, QRgb> of;
    bool operator==(const Colours&) const = default;
};
inline const QStringList& names() { static const QStringList n{"plain", "ghost", "redline", "saccharin", "cirrus"}; return n; }

// a name, or the letters by hand: "K=#0b0d10,W=#fff" over the plain ones. Nothing (an empty set) when it is neither.
inline Colours colours(const QString& said) {
    static const char* const table[] = {
        "K=#0b0d10,D=#4a5663,W=#f6f4ee,S=#d9d3c4,O=#f39a1e,Y=#ffd84a,R=#d8433b,P=#f3b3ab",
        "K=#08090a,D=#55595e,W=#f2f2f2,S=#c9c9c9,O=#ff3b30,Y=#ff8a80,R=#ff3b30,P=#ffffff",
        "K=#0b0306,D=#7a1f36,W=#ffd7df,S=#e0a9b4,O=#e6c531,Y=#fff08a,R=#ff2c55,P=#ffd7df",
        "K=#2a0620,D=#8c2f72,W=#fbe3f4,S=#e9c0dc,O=#ffd166,Y=#ffe9a8,R=#ffd1ec,P=#ff4fa3",
        "K=#0f2b46,D=#4f8fc4,W=#ffffff,S=#cfe0f0,O=#ffb02e,Y=#ffd98a,R=#3aa0f0,P=#cfe9ff"};
    const int known = int(names().indexOf(said.toLower()));
    Colours c;
    if (known < 0 && !said.contains('=')) return c;
    const auto put = [&c](const QString& list) {
        for (const QString& one : list.split(',', Qt::SkipEmptyParts)) {
            const QString k = one.section('=', 0, 0).trimmed(), v = one.section('=', 1).trimmed();
            const QColor q(v);
            if (k.size() != 1 || !QString("KDWSOYRP").contains(k[0]) || !q.isValid()) return false;
            c.of[k[0].toLatin1()] = q.rgba();
        }
        return true;
    };
    put(table[std::max(0, known)]);
    if (known < 0 && !put(said)) return {};
    return c;
}

inline QImage dots(const art::Rows& rows, const Colours& c) {
    int w = 0, h = 0;
    for (const auto& r : rows) if (!r.empty()) w = std::max(w, int(r.size())), ++h;
    QImage im(w, h, QImage::Format_ARGB32);
    im.fill(0);
    for (int y = 0; y < h; ++y) for (int x = 0; x < int(rows[y].size()); ++x) if (rows[y][x] != '.') im.setPixel(x, y, c.of.value(rows[y][x]));
    return im;
}
// one dot of thin light around it, so that a black bird is seen on a black wall
inline QImage lit(const QImage& in) {
    QImage im(in.width() + 2, in.height() + 2, QImage::Format_ARGB32);
    im.fill(0);
    const auto solid = [&](int x, int y) { return x >= 0 && y >= 0 && x < in.width() && y < in.height() && qAlpha(in.pixel(x, y)); };
    for (int y = 0; y < im.height(); ++y) for (int x = 0; x < im.width(); ++x) {
        const int a = x - 1, b = y - 1;
        if (solid(a, b)) im.setPixel(x, y, in.pixel(a, b));
        else if (solid(a - 1, b) || solid(a + 1, b) || solid(a, b - 1) || solid(a, b + 1)) im.setPixel(x, y, qRgba(255, 255, 255, 60));
    }
    return im;
}

struct Pose {
    const art::Rows* rows = nullptr;
    bool mirror = false, umbrella = false;
    int turn = 0;                                                     // degrees, clockwise, in steps of 45
    bool operator==(const Pose&) const = default;
};
inline size_t qHash(const Pose& p, size_t seed = 0) { return qHashMulti(seed, quintptr(p.rows), p.mirror, p.umbrella, p.turn); }

inline Pose pose(const flock::Bird& b) {
    using flock::Does;
    const bool left = b.dir < 0;
    const auto walking = [&b]() -> const art::Rows* { const art::Rows* const step[] = {&art::walk0, &art::walk1, &art::walk2, &art::walk1}; return step[int(b.way / 7) % 4]; };
    switch (b.does) {
    case Does::Float: return {std::fmod(b.age, .8) < .4 ? &art::fall0 : &art::fall1, left, true, 0};
    case Does::Tumble: return {&art::fall0, left, false, ((int(std::lround(b.turn / 45)) * 45) % 360 + 360) % 360};
    case Does::Walk: return {walking(), left, false, 0};
    case Does::Climb: return {walking(), (b.up < 0) == (b.side > 0), false, b.side > 0 ? 90 : 270};
    case Does::Slide: return {&art::slide, left, false, 0};
    case Does::Daze: return {std::fmod(b.age, .7) < .35 ? &art::blink : &art::stand, left, false, 0};
    case Does::Sit: return {b.until > 1e8 ? &art::nap : std::fmod(b.age, 3.1) > 2.95 ? &art::nap : &art::sit, left, false, 0};
    }
    return {&art::stand, left, false, 0};
}

class Box {                                                           // the pictures that were made once
public:
    void set(const Colours& c, int px) { if (c == m_colours && px == m_px) return; m_colours = c, m_px = px, m_made.clear(); }
    int px() const { return m_px; }
    const QImage& of(const Pose& p) {
        auto it = m_made.find(p);
        if (it != m_made.end()) return *it;
        QImage im = dots(*p.rows, m_colours);
        if (p.umbrella) {
            const QImage u = dots(art::umbrella, m_colours);
            QImage both(im.width(), im.height() + u.height(), QImage::Format_ARGB32);
            both.fill(0);
            for (int y = 0; y < u.height(); ++y) for (int x = 0; x < u.width(); ++x) both.setPixel(x, y, u.pixel(x, y));
            for (int y = 0; y < im.height(); ++y) for (int x = 0; x < im.width(); ++x) both.setPixel(x, y + u.height(), im.pixel(x, y));
            im = both;
        }
        if (p.mirror) im = im.flipped(Qt::Horizontal);
        if (p.turn) im = im.transformed(QTransform().rotate(p.turn), Qt::FastTransformation).convertToFormat(QImage::Format_ARGB32);
        im = lit(im);
        return *m_made.insert(p, im.scaled(im.size() * m_px, Qt::IgnoreAspectRatio, Qt::FastTransformation).convertToFormat(QImage::Format_ARGB32_Premultiplied));
    }

private:
    Colours m_colours;
    int m_px = 0;                                                     // of the screen, to a dot
    QHash<Pose, QImage> m_made;
};

// where the corner of its picture goes, in the pixels of the screen; feet at `feet`
inline QPoint corner(const flock::Bird& b, const QSize& im, int px, QPointF feet) {
    const int x = int(std::lround(feet.x())), y = int(std::lround(feet.y()));
    if (b.does == flock::Does::Climb) return {b.side > 0 ? x - px : x - im.width() + px, y - im.height() / 2};
    if (b.does == flock::Does::Tumble) return {x - im.width() / 2, y - Dots * px / 2 - im.height() / 2};
    return {x - im.width() / 2, y - im.height() + px};
}

}  // namespace sprite
