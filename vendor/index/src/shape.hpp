// shape.hpp — a preset's shape, not only its colours: raised keys and sunken wells where the desktop is bevelled (HALCYON,
// KILN, VERDIGRIS), square plates with a lit top edge where it is made of slabs (SLAB, BRASS, ATTACHE), and folders in the
// preset's accent. Everywhere else the window keeps its own rounded cards.
#pragma once
#include <QHash>
#include <QIcon>
#include <QIconEngine>
#include <QImage>
#include <QPainter>
#include <algorithm>
#include <cmath>
#include "apptheme.hpp"

namespace shape {

enum class Kind { Round, Bevel, Slab };
inline Kind of(const apptheme::Theme& t) {
    if (t.preset.isEmpty()) return Kind::Round;                      // no ZORIA here
    return t.surfaceStyle == "bevel" ? Kind::Bevel : t.surfaceStyle == "slab" ? Kind::Slab : Kind::Round;
}

inline double luminance(const QColor& c) {
    auto f = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * f(c.redF()) + 0.7152 * f(c.greenF()) + 0.0722 * f(c.blueF());
}
inline double contrast(const QColor& a, const QColor& b) {
    const double x = luminance(a), y = luminance(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}
// the accent as a folder's colour: moved away from the ground it lies on until it can be told from it (CIRRUS's pale blue)
inline QColor folderTone(const apptheme::Theme& t) {
    QColor c(t.accent);
    const QColor ground(t.bg);
    for (int i = 0; i < 24 && contrast(c, ground) < 1.9; ++i) {
        const double l = std::clamp(c.lightnessF() + (t.dark ? 0.04 : -0.04), 0.0, 1.0);
        c = QColor::fromHslF(std::max(0.f, c.hslHueF()), c.hslSaturationF(), float(l));
    }
    return c;
}
// a drawing in one hue, its own lights and darks kept about their middle
inline QPixmap dyed(const QPixmap& from, const QColor& tone) {
    QImage im = from.toImage().convertToFormat(QImage::Format_ARGB32);
    double sum = 0, weight = 0;
    for (int y = 0; y < im.height(); ++y) {
        const auto* row = reinterpret_cast<const QRgb*>(im.constScanLine(y));
        for (int x = 0; x < im.width(); ++x) { const double a = qAlpha(row[x]); sum += QColor(row[x]).lightnessF() * a; weight += a; }
    }
    const double middle = weight > 0 ? sum / weight : 0.5;
    const float hue = std::max(0.f, float(tone.hslHueF())), full = float(tone.hslSaturationF() * 0.9);
    for (int y = 0; y < im.height(); ++y) {
        auto* row = reinterpret_cast<QRgb*>(im.scanLine(y));
        for (int x = 0; x < im.width(); ++x) {
            if (!qAlpha(row[x])) continue;
            const double l = std::clamp(tone.lightnessF() + (QColor(row[x]).lightnessF() - middle) * 0.9, 0.0, 1.0);
            QColor c = QColor::fromHslF(hue, full, float(l));
            c.setAlpha(qAlpha(row[x]));
            row[x] = c.rgba();
        }
    }
    QPixmap out = QPixmap::fromImage(im);
    out.setDevicePixelRatio(from.devicePixelRatio());
    return out;
}

// the icon theme's folder at whatever size is asked for, in the preset's accent; on a picked row in that row's own ink
class Folder : public QIconEngine {
public:
    Folder(const QIcon& from, const QColor& tone, const QColor& picked) : m_from(from), m_tone(tone), m_picked(picked) {}
    QIconEngine* clone() const override { return new Folder(m_from, m_tone, m_picked); }
    QString iconName() override { return m_from.name(); }
    bool isNull() override { return m_from.isNull(); }
    QList<QSize> availableSizes(QIcon::Mode mode, QIcon::State state) override { return m_from.availableSizes(mode, state); }
    QSize actualSize(const QSize& size, QIcon::Mode, QIcon::State state) override { return m_from.actualSize(size, QIcon::Normal, state); }
    void paint(QPainter* g, const QRect& r, QIcon::Mode mode, QIcon::State state) override {
        const QPixmap p = scaledPixmap(r.size() * g->device()->devicePixelRatio(), mode, state, g->device()->devicePixelRatio());
        const QSizeF s = p.deviceIndependentSize();
        g->drawPixmap(QPointF(r.x() + (r.width() - s.width()) / 2, r.y() + (r.height() - s.height()) / 2), p);
    }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override { return scaledPixmap(size, mode, state, 1.0); }
    QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal scale) override {     // size in device pixels
        static QHash<QString, QPixmap> made;                         // a window full of folders is one drawing
        const QColor tone = mode == QIcon::Selected ? m_picked : m_tone;
        const QString key = QString("%1 %2 %3x%4 %5 %6 %7").arg(QIcon::themeName(), m_from.name().isEmpty() ? QString::number(m_from.cacheKey()) : m_from.name())
                                .arg(size.width()).arg(size.height()).arg(scale).arg(tone.name()).arg(mode == QIcon::Disabled);
        if (auto it = made.constFind(key); it != made.constEnd()) return *it;
        if (made.size() > 200) made.clear();
        const QPixmap from = m_from.pixmap(size / scale, scale, mode == QIcon::Disabled ? mode : QIcon::Normal, state);
        return made[key] = from.isNull() ? from : dyed(from, tone);
    }

private:
    QIcon m_from;
    QColor m_tone, m_picked;
};
// a folder painted a colour by hand ("folder-red") keeps it, and so does everything that is no folder
inline bool isFolder(const QString& name) {
    static const QStringList colours{"black", "blue", "brown", "cyan", "darkcyan", "green", "grey", "gray", "magenta", "orange", "pink", "purple", "red",
                                     "teal", "violet", "white", "yellow", "bluegrey", "carmine", "deeporange", "indigo", "nordic", "paleorange", "palebrown"};
    if (name == "user-home" || name == "user-desktop" || name == "folder") return true;
    return name.startsWith("folder-") && !colours.contains(name.section('-', 1, 1));
}
inline QIcon worn(const QIcon& icon, const QString& name, const apptheme::Theme& t) {
    if (t.preset.isEmpty() || icon.isNull() || !isFolder(name)) return icon;
    const QColor tone = folderTone(t);
    return QIcon(new Folder(icon, tone, of(t) == Kind::Round ? tone : QColor(t.onAccent)));
}

// what the style sheet gets on top; `ground` is the window's own tone, px a size at the desktop's scale
template <class Px> QString sheet(const apptheme::Theme& t, const QString& ground, Px px) {
    const Kind kind = of(t);
    if (kind == Kind::Round) return {};
    const bool bevel = kind == Kind::Bevel;
    using apptheme::mix;
    const QString light = mix(ground, "#ffffff", t.dark ? 0.22 : 0.75), dark = mix(ground, "#000000", t.dark ? 0.55 : 0.42);
    const QString key = mix(ground, "#ffffff", t.dark ? 0.05 : 0.18), well = mix(t.bg, t.dark ? "#000000" : "#ffffff", t.dark ? 0.28 : 0.42);
    auto edge = [&](const QString& a, const QString& b) { return QString("border: %1px solid %2; border-right-color: %3; border-bottom-color: %3;").arg(px(2)).arg(a, b); };
    const QString plate = QString("border: 1px solid %1; border-top-color: %2;").arg(t.lineDim, light);
    const QString up = bevel ? edge(light, dark) : plate;
    const QString down = bevel ? edge(dark, light) : QString("border: 1px solid %1;").arg(t.lineDim);
    const QString card = bevel ? down : plate + QString(" border-bottom: %1px solid %2;").arg(px(2)).arg(t.accent);
    QString q = R"(
        QToolButton, QPushButton, QLineEdit, QMenu, QMenu::item, QProgressBar, QProgressBar::chunk, QTabBar::tab, QCheckBox::indicator, QListView::indicator,
        QScrollBar::handle:vertical, QScrollBar::handle:horizontal, #fmPath, #fmCrumbs, #fmCrumb, #fmCrumbLast, #fmCrumb:hover, #fmPlaces::item, #fmCard, #fmInfo,
        #fmDetails, #fmQueueRow, #fmQueueRow QToolButton, #fmQueueRow QProgressBar, #fmGrid::item { border-radius: 0px; }
        #fmTree::item:first { border-top-left-radius: 0px; border-bottom-left-radius: 0px; }
        #fmTree::item:last { border-top-right-radius: 0px; border-bottom-right-radius: 0px; }
        QToolButton, QPushButton { background-color: @key; @up }
        QToolButton:hover, QPushButton:hover { background-color: @lit; }
        QToolButton:pressed, QToolButton:checked, QPushButton:pressed { background-color: @low; @down }
        QPushButton:default { border: @twopx solid @accent; }
        #fmPath { background-color: @well; @down }
        #fmCrumbs { background-color: @well; }
        QLineEdit { background-color: @well; @down }
        QLineEdit:focus { border-color: @accent; }
        #fmCard, #fmInfo { background-color: @well; @card }
        #fmCard QWidget, #fmTree, #fmGrid { background-color: @well; }
        QTabBar, #fmCard QTabBar { background-color: @well; }
        QTabBar::tab { background-color: @key; @up }
        #fmPlaces::item:selected, #fmTree::item:selected, #fmGrid::item:selected, QMenu::item:selected, QTabBar::tab:selected { background-color: @accent; color: @onaccent; }
        QHeaderView, #fmCard QHeaderView { background-color: @key; }
        QHeaderView::section { background-color: @key; @up padding: @threepx 8px; }
        QMenu { background-color: @key; @up }
        QScrollBar::handle:vertical, QScrollBar::handle:horizontal { background-color: @key; @up }
        #fmCard QScrollBar { background-color: @well; }
    )";
    for (const auto& [name, value] : std::initializer_list<std::pair<const char*, QString>>{
             {"@key", key}, {"@well", well}, {"@up", up}, {"@down", down}, {"@card", card}, {"@lit", mix(key, "#ffffff", 0.12)}, {"@low", mix(ground, "#000000", 0.08)},
             {"@accent", t.accent}, {"@onaccent", t.onAccent}, {"@twopx", QString("%1px").arg(px(2))}, {"@threepx", QString("%1px").arg(px(3))}})
        q.replace(name, value);
    return q;
}

}  // namespace shape
