// tone.hpp — the two colours a cover gives the window (the user's pick, 2026-12-22): its strongest colour, made light
// enough (on a light look: dark enough) to be read on the look's own ground, and a second one far from it for what has
// been. A cover with no colour of its own (black and white) gives greys. No cover: the look's own accent.
#pragma once

#include <QColor>
#include <QImage>

#include <algorithm>
#include <array>
#include <cmath>

namespace music {

struct Tone { QColor a, b, deep; };             // a: signs, the wave, the field; b: what has been; deep: washes behind

inline QColor mixed(const QColor& x, const QColor& y, double k) {       // k of y in x
    return QColor::fromRgbF(float(x.redF() * (1 - k) + y.redF() * k), float(x.greenF() * (1 - k) + y.greenF() * k), float(x.blueF() * (1 - k) + y.blueF() * k));
}
inline QColor readable(QColor c, bool dark) {
    float h, s, l;
    c.getHslF(&h, &s, &l);
    return QColor::fromHslF(std::max(0.f, h), std::min(s, 0.82f), dark ? std::clamp(l, 0.66f, 0.80f) : std::clamp(l, 0.26f, 0.38f));
}
inline Tone toneOf(const QImage& cover, bool dark, const QColor& accent, const QColor& ground) {
    auto made = [&](const QColor& one, const QColor& two) { return Tone{readable(one, dark), readable(two, dark), mixed(ground, one, dark ? 0.42 : 0.30)}; };
    if (cover.isNull()) {
        float h, s, l;
        accent.getHslF(&h, &s, &l);
        return {accent, s < 0.08f ? accent.darker(150) : readable(QColor::fromHslF(std::fmod(std::max(0.f, h) + 0.5f, 1.f), s * 0.7f, l), dark), mixed(ground, accent, 0.12)};
    }
    const QImage im = cover.scaled(40, 40, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
    constexpr int BINS = 24;
    std::array<double, BINS> weight{}, r{}, g{}, b{};
    double all = 0, grey = 0;
    for (int y = 0; y < im.height(); y++)
        for (int x = 0; x < im.width(); x++) {
            const QColor c(im.pixel(x, y));
            float h, s, v;
            c.getHsvF(&h, &s, &v);
            all += 1, grey += v;
            if (h < 0) continue;
            const double w = double(s) * s * v;                         // what is vivid and lit counts, not what is large and dull
            const size_t i = size_t(std::min(BINS - 1, int(h * BINS)));
            weight[i] += w, r[i] += w * c.redF(), g[i] += w * c.greenF(), b[i] += w * c.blueF();
        }
    auto of = [&](size_t i) { return QColor::fromRgbF(float(r[i] / weight[i]), float(g[i] / weight[i]), float(b[i] / weight[i])); };
    const size_t best = size_t(std::max_element(weight.begin(), weight.end()) - weight.begin());
    if (weight[best] < all * 0.004) {                                   // no colour in it
        const QColor c = QColor::fromRgbF(float(grey / all), float(grey / all), float(grey / all));
        return {readable(c, dark), readable(c, dark).darker(dark ? 145 : 70), mixed(ground, c, 0.22)};
    }
    size_t second = BINS;
    for (size_t i = 0; i < BINS; i++) {
        const int off = std::abs(int(i) - int(best)), apart = std::min(off, BINS - off);
        if (apart >= 4 && weight[i] > weight[best] * 0.12 && (second == BINS || weight[i] > weight[second])) second = i;
    }
    float h, s, l;
    of(best).getHslF(&h, &s, &l);
    const QColor other = second < BINS ? of(second) : QColor::fromHslF(std::fmod(std::max(0.f, h) + 0.45f, 1.f), s * 0.6f, l);
    return made(of(best), other);
}

}  // namespace music
