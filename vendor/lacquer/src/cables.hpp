// cables.hpp — the library as albums patched together (the user's pick, 2026-12-22): one album in the middle, and from
// its sides a cord to each of those nearest to it, by the same artist, of the same genre, often played after it, of
// the same years; from those, thinner ones to theirs. A click on another album puts that one in the middle and the
// cords go over to it. A click on the one in the middle opens its songs. While it plays, its cords carry a signal.
// What is typed in the search is patched the same way: the best match in the middle, the others around it.
// The same picture shows artists, with an artist where an album would be.
#pragma once

#include "play.hpp"
#include "tone.hpp"

#include <QCache>
#include <QContextMenuEvent>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRandomGenerator>
#include <QThreadPool>
#include <QTimer>
#include <QWidget>

#include <functional>
#include <map>
#include <set>

namespace music {

// ---- an album of the library (or an artist, as one: `artist`)
struct Album {
    QString key, name, by, genre;
    int year = 0;
    double length = 0;
    bool artist = false;
    QStringList paths;
};
inline QString albumKey(const Track& t) { return t.album + "\n" + t.artist; }
inline std::vector<Album> albumsOf(const std::vector<Track>& tracks, bool artists) {
    std::vector<Album> out;
    QHash<QString, size_t> at;
    QHash<QString, QSet<QString>> records;
    for (auto& t : tracks) {
        if (Engine::isStream(t.path)) continue;
        const QString key = artists ? "\n" + t.artist : albumKey(t);
        if (!at.contains(key)) {
            at[key] = out.size();
            Album a;
            a.key = key, a.name = artists ? t.artist : t.album, a.by = t.artist, a.genre = t.genre, a.artist = artists;
            out.push_back(a);
        }
        Album& a = out[at[key]];
        a.paths << t.path;
        a.length += t.length;
        if (const int y = leadingNumber(t.year); y > 0 && (!a.year || y < a.year)) a.year = y;
        records[key].insert(t.album);
    }
    if (artists)
        for (auto& a : out) { const auto n = records[a.key].size(); a.by = QString("%1 %2").arg(n).arg(n == 1 ? "album" : "albums"); }
    std::stable_sort(out.begin(), out.end(), [artists](const Album& a, const Album& b) {
        const int c = (artists ? a.name : a.by).localeAwareCompare(artists ? b.name : b.by);
        return c ? c < 0 : a.year != b.year ? a.year < b.year : a.name.localeAwareCompare(b.name) < 0;
    });
    return out;
}

// ---- which album was heard after which: counted when a song of another album has been heard (half of it), and kept in
// a file of the player's own. This is where "often next" comes from; nothing else is written down.
class After {
public:
    QString file = stateDir() + "/after.json";
    void load() { all = readObject(file); }
    void heard(const QString& key) {
        if (!last.isEmpty() && last != key) {
            QJsonObject o = all.value(last).toObject();
            o[key] = o.value(key).toInt() + 1;
            all[last] = o;
            writeObject(file, all);
        }
        last = key;
    }
    int times(const QString& a, const QString& b) const { return all.value(a).toObject().value(b).toInt() + all.value(b).toObject().value(a).toInt(); }
private:
    QJsonObject all;
    QString last;
};

// ---- the covers, read in the background as they are asked for; the least used go when there are many
class Covers : public QObject {
public:
    std::function<void()> ready;
    Covers() { pool.setMaxThreadCount(2); kept.setMaxCost(48 * 1024); }       // kilobytes
    ~Covers() override { pool.clear(); pool.waitForDone(); }
    // the picture of that song's album (null: there is none, or not yet), at most 440 a side
    const QImage* of(const QString& key, const QString& path) {
        if (const QImage* i = kept.object(key)) return i->isNull() ? nullptr : i;
        if (asked.contains(key)) return nullptr;
        asked.insert(key);
        pool.start([this, key, path] {
            QImage img = coverOf(path);
            if (!img.isNull()) {
                const int side = std::min(img.width(), img.height());
                img = img.copy((img.width() - side) / 2, (img.height() - side) / 2, side, side);
                if (side > 440) img = img.scaled(440, 440, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
                img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
            }
            QMetaObject::invokeMethod(this, [this, key, img] {
                asked.remove(key);
                kept.insert(key, new QImage(img), std::max<qsizetype>(1, img.sizeInBytes() / 1024));
                if (ready) ready();
            });
        });
        return nullptr;
    }
    bool known(const QString& key) const { return kept.contains(key); }
private:
    QCache<QString, QImage> kept;
    QSet<QString> asked;
    QThreadPool pool;
};

class Cables : public QWidget {
public:
    struct Link { double weight = 0; QString why; int kind = 0; };
    struct Node { int album; QPointF at; double size, alpha; int ring; QPointF from; double fromSize, fromAlpha; };
    struct Cord { int p, q; Link link; int sideP = 1, sideQ = -1; double fracP = 0.5, fracQ = 0.5; };

    std::vector<Album> albums;
    std::vector<Node> nodes;
    std::vector<Cord> cords;
    Covers* covers;
    After* after;
    QColor ground, text, dim, accent;
    int corner = 6;
    bool dark = true;
    QString empty, note;                        // said when there is nothing to show; over the cords, when a search found nothing
    std::function<QString()> playing;           // the key of what plays ("" for nothing), and whether it sounds
    std::function<bool()> sounding;
    std::function<void(int)> opened, played;    // the album in the middle clicked; its button, or a double click on any
    std::function<void(int, const QPoint&)> menu;
    std::function<void()> moved;                // another one is in the middle

    Cables(Covers* c, After* a) : covers(c), after(a) {
        setMouseTracking(true);
        setFocusPolicy(Qt::StrongFocus);
        setAccessibleName("Albums, patched together");
        tick.setInterval(33);
        QObject::connect(&tick, &QTimer::timeout, this, [this] { update(); if (!moving() && !live()) tick.stop(); });
    }
    int middle() const { return nodes.empty() ? -1 : nodes[0].album; }
    int indexOf(const QString& key) const { for (size_t i = 0; i < albums.size(); i++) if (albums[i].key == key) return int(i); return -1; }

    void fill(std::vector<Album> with, const QString& middleKey) {
        albums = std::move(with);
        nodes.clear(), cords.clear(), found.clear();
        looks.clear();
        hover = -1;
        const int i = indexOf(middleKey);
        if (!albums.empty()) go(i >= 0 ? i : 0, false);
        update();
    }
    // another album into the middle; those shown before and after glide to their new places
    void go(int album, bool glide = true) {
        if (album < 0 || album >= int(albums.size())) return;
        std::vector<Node> was = nodes;
        lay(album);
        const double k = glide ? eased() : 1;
        for (Node& n : nodes) {
            n.from = QPointF(width() * 0.5 + (n.at.x() - width() * 0.5) * 1.15, n.at.y()), n.fromSize = n.size * 0.7, n.fromAlpha = 0;
            for (const Node& o : was) if (o.album == n.album) { n.from = o.from + (o.at - o.from) * k, n.fromSize = o.fromSize + (o.size - o.fromSize) * k, n.fromAlpha = o.fromAlpha + (o.alpha - o.fromAlpha) * k; break; }
        }
        since.start();
        if (!glide) still = true; else still = false, tick.start();
        setAccessibleDescription(albums[size_t(album)].name + ", " + albums[size_t(album)].by);
        if (moved) moved();
        update();
    }
    // the albums a search finds, best first; none given: the library as it is
    void match(const std::vector<std::pair<int, QString>>& hits) {
        const int keep = middle();
        const bool had = !found.empty();
        found = hits;
        if (!hits.empty()) go(hits[0].first);
        else if (had && keep >= 0) go(keep);
    }
    void wake() { if (isVisible() && !tick.isActive() && (moving() || live())) tick.start(); update(); }
    void restyled() { looks.clear(); labels.clear(); tones.clear(); update(); }
    Tone tone(int album) {
        const Album& a = albums[size_t(album)];
        auto it = tones.constFind(a.key);
        if (it != tones.constEnd()) return *it;
        const QImage* img = covers->of(a.key, a.paths.first());
        const Tone t = toneOf(img ? *img : QImage(), dark, accent, ground);
        if (covers->known(a.key)) tones.insert(a.key, t);
        return t;
    }
    // how near two albums are, and by what
    Link link(int i, int j) const {
        const Album &a = albums[size_t(i)], &b = albums[size_t(j)];
        const int apart = a.year && b.year ? std::abs(a.year - b.year) : 99, times = after ? after->times(a.key, b.key) : 0;
        if (!a.artist && a.by == b.by && a.by != "Various Artists" && a.by != "Unknown artist") return {3.0 - std::min(0.3, apart * 0.02), a.by, 1};
        if (times >= 2) return {2.0 + std::min(0.9, times * 0.12), "often next", 2};
        if (!a.genre.isEmpty() && !a.genre.startsWith("Unknown") && a.genre.compare(b.genre, Qt::CaseInsensitive) == 0) return {2.4 - std::min(0.9, apart * 0.03), a.genre, 3};
        if (apart <= 3) return {1.2 - apart * 0.1, QString::number(b.year), 4};
        return {};
    }

    void resizeEvent(QResizeEvent*) override { back = QPixmap(); if (!nodes.empty()) { lay(nodes[0].album); still = true; for (Node& n : nodes) n.from = n.at, n.fromSize = n.size, n.fromAlpha = n.alpha; } }
    void showEvent(QShowEvent*) override { wake(); }
    void changeEvent(QEvent* ev) override { if (ev->type() == QEvent::FontChange) labels.clear(), looks.clear(), update(); QWidget::changeEvent(ev); }
    void hideEvent(QHideEvent*) override { tick.stop(); }
    void leaveEvent(QEvent*) override { hover = -1; setCursor(Qt::ArrowCursor); update(); }
    void mouseMoveEvent(QMouseEvent* ev) override {
        const int h = hit(ev->position());
        overPlay = h >= 0 && button(h).adjusted(-3, -3, 3, 3).contains(ev->position());
        if (h != hover) hover = h, setCursor(h >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
        update();
    }
    void mousePressEvent(QMouseEvent* ev) override {
        setFocus();
        if (ev->button() != Qt::LeftButton) return;
        const int h = hit(ev->position());
        if (h < 0) return;
        const int album = nodes[size_t(h)].album;
        if (h == hover && overPlay) { if (played) played(album); return; }
        if (h == 0) { if (opened) opened(album); }
        else found.clear(), go(album);
    }
    void mouseDoubleClickEvent(QMouseEvent*) override {}                // the first click has done it
    void contextMenuEvent(QContextMenuEvent* ev) override {
        const int h = ev->reason() == QContextMenuEvent::Mouse ? hit(QPointF(ev->pos())) : 0;
        if (h >= 0 && h < int(nodes.size()) && menu) menu(nodes[size_t(h)].album, ev->reason() == QContextMenuEvent::Mouse ? ev->globalPos() : mapToGlobal(nodes[0].at.toPoint()));
    }
    void wheelEvent(QWheelEvent* ev) override {                         // the wheel goes through the whole library, in order
        turned += ev->angleDelta().y();
        while (std::abs(turned) >= 120 && !albums.empty()) {
            const int by = turned > 0 ? -1 : 1, n = int(albums.size());
            turned += turned > 0 ? -120 : 120;
            found.clear();
            go((middle() + by + n) % n);
        }
        ev->accept();
    }
    void keyPressEvent(QKeyEvent* ev) override {
        const QPointF way = ev->key() == Qt::Key_Left ? QPointF(-1, 0) : ev->key() == Qt::Key_Right ? QPointF(1, 0) : ev->key() == Qt::Key_Up ? QPointF(0, -1) : ev->key() == Qt::Key_Down ? QPointF(0, 1) : QPointF();
        const bool plain = !(ev->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier));
        if (!nodes.empty() && plain && !way.isNull()) {
            int best = -1;
            double least = 1e9;
            for (size_t i = 1; i < nodes.size(); i++) {
                const QPointF d = nodes[i].at - nodes[0].at;
                const double along = d.x() * way.x() + d.y() * way.y(), off = std::abs(d.x() * way.y()) + std::abs(d.y() * way.x());
                if (along <= 0 || off > along * 2.2) continue;
                if (const double c = along + off * 1.5; c < least) least = c, best = int(i);
            }
            if (best > 0) { found.clear(); go(nodes[size_t(best)].album); }
            return;
        }
        if (!nodes.empty() && plain && (ev->key() == Qt::Key_Return || ev->key() == Qt::Key_Enter)) { if (opened) opened(middle()); return; }
        QWidget::keyPressEvent(ev);
    }

    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.fillRect(rect(), ground);
        if (nodes.empty()) {
            p.setPen(dim);
            p.drawText(rect().adjusted(40, 0, -40, 0), Qt::AlignCenter | Qt::TextWordWrap, empty);
            return;
        }
        const Tone mid = tone(nodes[0].album);
        if (back.isNull() || backFor != mid.deep.rgb()) {               // the middle album's own light on the ground
            backFor = mid.deep.rgb();
            QImage lay(size(), QImage::Format_RGB32);
            lay.fill(ground);
            QPainter b(&lay);
            b.translate(width() * 0.5, height() * 0.5);                 // gone before the edges: the page has no frame
            b.scale(width() * 0.5, height() * 0.5);
            QRadialGradient g(0, 0, 1);
            QColor lit = mid.deep, none = mid.deep;
            lit.setAlphaF(0.8f), none.setAlphaF(0);
            g.setColorAt(0, lit), g.setColorAt(1, none);
            b.fillRect(QRectF(-1, -1, 2, 2), g);
            b.end();
            auto* r = QRandomGenerator::global();                       // a grain of one shade, so that no rings show in it
            for (int y = 0; y < lay.height(); y++) {
                uchar* q = lay.scanLine(y);
                for (int x = 0; x < lay.width(); x++, q += 4) { const int n = int(r->bounded(3)) - 1; for (int c = 0; c < 3; c++) q[c] = uchar(std::clamp(q[c] + n, 0, 255)); }
            }
            back = QPixmap::fromImage(lay);
        }
        p.drawPixmap(0, 0, back);
        const double k = eased();
        for (size_t i = cords.size(); i-- > 0;) cord(p, cords[i], k);
        for (size_t i = nodes.size(); i-- > 0;) cover(p, int(i), k);
        for (auto& c : cords) if (c.p == 0 && !c.link.why.isEmpty()) tag(p, c, k);
        if (!note.isEmpty()) { p.setPen(dim); p.drawText(QRectF(0, 6, width() - 8, 24), Qt::AlignRight | Qt::AlignVCenter, note); }
    }

private:
    QTimer tick;
    QElapsedTimer since;
    bool still = true, overPlay = false;
    int hover = -1, turned = 0;
    std::vector<std::pair<int, QString>> found;
    QHash<QString, std::pair<int, QPixmap>> looks;                       // a cover at the size it is shown at
    QHash<QString, QPixmap> labels;
    QHash<QString, Tone> tones;
    QPixmap back;
    QRgb backFor = 0;

    bool moving() const { return !still && since.isValid() && since.elapsed() < 460; }
    bool live() const { return isVisible() && sounding && sounding() && playing && !nodes.empty() && std::any_of(nodes.begin(), nodes.end(), [&](const Node& n) { return albums[size_t(n.album)].key == playing(); }); }
    double eased() const { if (!moving()) return 1; const double u = 1 - since.elapsed() / 460.0; return 1 - u * u * u; }
    QPointF placeOf(const Node& n, double k) const { return n.from + (n.at - n.from) * k; }
    double sizeOf(const Node& n, double k) const { return n.fromSize + (n.size - n.fromSize) * k; }
    QRectF boxOf(const Node& n, double k) const { const double s = sizeOf(n, k); const QPointF c = placeOf(n, k); return {c.x() - s / 2, c.y() - s / 2, s, s}; }
    int hit(const QPointF& at) const { const double k = eased(); for (size_t i = 0; i < nodes.size(); i++) if (boxOf(nodes[i], k).contains(at)) return int(i); return -1; }
    QRectF button(int i) const { const QRectF b = boxOf(nodes[size_t(i)], eased()); const double d = std::clamp(b.width() * 0.27, 22.0, 38.0); return {b.right() - d - 6, b.bottom() - d - 6, d, d}; }

    // ---- who stands where: the middle, up to six around it, and what those lead to at the edges
    void lay(int album) {
        nodes.clear(), cords.clear();
        const double W = width(), H = height(), unit = std::clamp(std::min(W / 840.0, H / 560.0), 0.6, 1.7);
        auto add = [&](int a, double x, double y, double size, double alpha, int ring) { nodes.push_back({a, QPointF(W * x, H * y), size * unit, alpha, ring, {}, 0, 0}); };
        static const double NEAR[6][2] = {{0.205, 0.285}, {0.785, 0.255}, {0.765, 0.735}, {0.235, 0.745}, {0.475, 0.115}, {0.535, 0.835}};
        static const double FAR_[8][2] = {{0.065, 0.105}, {0.055, 0.525}, {0.075, 0.905}, {0.945, 0.090}, {0.950, 0.500}, {0.935, 0.910}, {0.335, 0.075}, {0.650, 0.075}};
        const double fit = H < 430 ? 0.85 : 1;
        add(album, 0.5, 0.465, 150 * fit, 1, 0);
        // the sixth stands under the middle one's name, when there is room for it and its own name
        const double side = 102 * fit * unit, sixth = nodes[0].at.y() + nodes[0].size / 2 + 52 + side / 2;
        const size_t most = sixth + side / 2 + 44 <= H ? 6 : 5;
        std::set<int> taken{album};
        std::vector<std::pair<int, Link>> near;
        if (!found.empty()) {                                           // a search: what it found, in its order
            for (size_t i = 0; i < found.size() && near.size() < most; i++) if (taken.insert(found[i].first).second) near.push_back({found[i].first, {1.6, found[i].second, 5}});
        } else {
            std::vector<std::pair<int, Link>> all;
            for (int j = 0; j < int(albums.size()); j++) if (j != album) if (Link l = link(album, j); l.weight > 0) all.push_back({j, l});
            std::stable_sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.second.weight > b.second.weight; });
            std::map<int, int> kinds;                                   // no more than three for one reason while there are others
            for (int pass = 0; pass < 2; pass++)
                for (auto& [j, l] : all) if (near.size() < most && !taken.count(j) && (pass || kinds[l.kind] < 3)) { kinds[l.kind]++; taken.insert(j); near.push_back({j, l}); }
            const int n = int(albums.size());                           // one near to nothing still has its neighbours on the shelf
            for (int d = 1; d < n && near.size() < 4; d++) for (int s : {d, -d}) if (const int j = ((album + s) % n + n) % n; near.size() < 4 && taken.insert(j).second) near.push_back({j, {0.8, QString(), 0}});
        }
        for (size_t i = 0; i < near.size(); i++) {
            add(near[i].first, NEAR[i][0], i == 5 ? sixth / H : NEAR[i][1], 102 * fit, 1, 1);
            cords.push_back({0, int(nodes.size()) - 1, near[i].second});
        }
        const size_t inner = nodes.size();
        std::vector<int> loose;                                         // what a search found beyond the six
        for (auto& f : found) if (!taken.count(f.first)) loose.push_back(f.first);
        size_t nextLoose = 0;
        for (auto& slot : FAR_) {
            const QPointF at(W * slot[0], H * slot[1]);
            size_t by = 0;
            double least = 1e9;
            for (size_t i = 1; i < inner; i++) if (const QPointF d = nodes[i].at - at; std::hypot(d.x(), d.y()) < least) least = std::hypot(d.x(), d.y()), by = i;
            if (!by) continue;
            int pick = -1;
            Link best;
            if (!found.empty()) { if (nextLoose < loose.size()) pick = loose[nextLoose++], best = {1, QString(), 5}; }
            else for (int j = 0; j < int(albums.size()); j++) if (!taken.count(j)) if (Link l = link(nodes[by].album, j); l.weight > best.weight) best = l, pick = j;
            if (pick < 0) continue;
            taken.insert(pick);
            add(pick, slot[0], slot[1], 58 * fit, 0.8, 2);
            cords.push_back({int(by), int(nodes.size()) - 1, best});
        }
        // which side each cord goes in by, and where on it: those on one side in the order of where they lead
        std::map<std::pair<int, int>, std::vector<std::pair<double, double*>>> sides;
        for (Cord& c : cords) {
            const Node &a = nodes[size_t(c.p)], &b = nodes[size_t(c.q)];
            const double dx = b.at.x() - a.at.x();
            if (std::abs(dx) > (a.size + b.size) * 0.5) c.sideP = dx > 0 ? 1 : -1, c.sideQ = -c.sideP;
            else c.sideP = c.sideQ = c.p == 0 ? (b.at.y() < a.at.y() ? -1 : 1) : (a.at.x() < W / 2 ? 1 : -1);        // one above the other: a loop at the side
            sides[{c.p, c.sideP}].push_back({b.at.y(), &c.fracP});
            sides[{c.q, c.sideQ}].push_back({a.at.y(), &c.fracQ});
        }
        for (auto& [_, ends] : sides) {
            std::sort(ends.begin(), ends.end());
            for (size_t i = 0; i < ends.size(); i++) *ends[i].second = 0.18 + 0.64 * (double(i) + 0.5) / double(ends.size());
        }
    }

    // ---- a cord: out of a cover's side by a plug, hanging a little, into the other's
    struct Run { QPointF a, b, c, d; QPointF at(double t) const { const double u = 1 - t; return a * (u * u * u) + b * (3 * u * u * t) + c * (3 * u * t * t) + d * (t * t * t); } };
    double plug(const Cord& c) const { return c.p == 0 ? 17 : 12; }
    Run run(const Cord& c, double k) const {
        const Node &p = nodes[size_t(c.p)], &q = nodes[size_t(c.q)];
        const QRectF P = boxOf(p, k), Q = boxOf(q, k);
        const double out = plug(c);
        const QPointF a((c.sideP > 0 ? P.right() : P.left()) + c.sideP * out, P.top() + P.height() * c.fracP), d((c.sideQ > 0 ? Q.right() : Q.left()) + c.sideQ * out, Q.top() + Q.height() * c.fracQ);
        const double far = std::hypot(d.x() - a.x(), d.y() - a.y());
        const double pull = c.sideP == c.sideQ ? std::max(30.0, far * 0.24) : std::max(26.0, std::abs(d.x() - a.x()) * 0.5 + far * 0.10), hang = far * 0.09;
        return {a, a + QPointF(c.sideP * pull, hang), d + QPointF(c.sideQ * pull, hang), d};
    }
    void cord(QPainter& p, const Cord& c, double k) {
        const Run r = run(c, k);
        const Node &from = nodes[size_t(c.p)], &to = nodes[size_t(c.q)];
        const bool inner = c.p == 0, lit = hover >= 0 && (hover == c.q || (hover == c.p && !inner));
        const double wide = inner ? 3.4 + c.link.weight * 0.8 : 2.8, seen = std::min(to.fromAlpha + (to.alpha - to.fromAlpha) * k, from.fromAlpha + (from.alpha - from.fromAlpha) * k);
        QPainterPath path(r.a);
        path.cubicTo(r.b, r.c, r.d);
        QColor ink = tone(to.album).a;
        p.setOpacity(seen * (inner || lit ? 1 : 0.62));
        p.setBrush(Qt::NoBrush);
        p.save();                                                       // its shadow on the ground
        p.translate(0, wide * 0.9);
        p.setPen(QPen(QColor(0, 0, 0, dark ? 105 : 40), wide + 1.5, Qt::SolidLine, Qt::FlatCap));
        p.drawPath(path);
        p.restore();
        p.setPen(QPen(mixed(ink, dark ? QColor(Qt::black) : QColor(Qt::white), lit ? 0.08 : 0.30), wide, Qt::SolidLine, Qt::FlatCap));
        p.drawPath(path);
        QColor shine = mixed(ink, Qt::white, 0.45);
        shine.setAlphaF(0.75f);
        p.save();                                                       // and the light along its back
        p.translate(0, -wide * 0.24);
        p.setPen(QPen(shine, std::max(0.8, wide * 0.22), Qt::SolidLine, Qt::FlatCap));
        p.drawPath(path);
        p.restore();
        for (auto [end, side, node] : {std::tuple{r.a, c.sideP, c.p}, std::tuple{r.d, c.sideQ, c.q}}) { Q_UNUSED(node); plugAt(p, end, side, plug(c), wide, ink); }
        // the signal: only along the cords of what plays, only while it sounds
        const QString now = playing ? playing() : QString();
        if (!now.isEmpty() && sounding && sounding() && k >= 1 && (albums[size_t(from.album)].key == now || albums[size_t(to.album)].key == now)) {
            const bool away = albums[size_t(from.album)].key == now;
            const double t = std::fmod(QDateTime::currentMSecsSinceEpoch() % 1000000 / 1000.0 * 0.42 + c.q * 0.37, 1.0);
            p.setPen(Qt::NoPen);
            for (int i = 0; i < 7; i++) {
                const double u = t - i * 0.018;
                if (u < 0) break;
                QColor glow = mixed(ink, Qt::white, 0.75);
                glow.setAlphaF(float((1 - i / 7.0) * std::min(1.0, std::min(u, 1 - u) * 8)));
                p.setBrush(glow);
                p.drawEllipse(r.at(away ? u : 1 - u), wide * 0.62, wide * 0.62);
            }
        }
        p.setOpacity(1);
    }
    void plugAt(QPainter& p, const QPointF& end, int side, double out, double wide, const QColor& ink) {
        const double tip = out * 0.30, thick = wide + (out > 14 ? 5 : 3.4);
        const double edge = end.x() - side * out;                       // where the cover ends
        auto box = [&](double from, double to, double high) { return QRectF(std::min(edge + side * from, edge + side * to), end.y() - high / 2, std::abs(to - from), high); };
        p.setPen(Qt::NoPen);
        p.setBrush(dark ? QColor("#c4c8cf") : QColor("#7d828c"));       // the metal that goes in
        p.drawRect(box(0, tip + 1, thick * 0.55));
        p.setBrush(mixed(ink, dark ? QColor("#0a0a0c") : QColor("#f4f4f4"), 0.62));     // the grip, a shade of the cord
        p.drawRoundedRect(box(tip, out, thick), 1.6, 1.6);
        p.setBrush(ink);                                                // and its ring
        p.drawRect(box(out * 0.66, out * 0.80, thick));
    }

    // ---- a cover, its name under it, and a play button while the pointer is on it
    void cover(QPainter& p, int i, double k) {
        const Node& n = nodes[size_t(i)];
        const Album& a = albums[size_t(n.album)];
        const QRectF b = boxOf(n, k);
        const double seen = n.fromAlpha + (n.alpha - n.fromAlpha) * k;
        const bool over = i == hover, now = playing && playing() == a.key;
        p.setOpacity(over ? 1 : seen);
        const QPixmap& pm = look(a, int(std::lround(n.size)));
        p.drawPixmap(b, pm, QRectF(pm.rect()));
        const double r = std::min<double>(corner, n.size * 0.08);
        if (i == 0 || over || now) {
            p.setPen(QPen(tone(n.album).a, i == 0 ? 2 : 1.6));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(b.adjusted(-1.5, -1.5, 1.5, 1.5), r + 1, r + 1);
        }
        if (n.ring < 2 || over) {
            const QPixmap& l = label(a.name, a.by, n.ring == 0 ? 2 : 1, int(n.size * (n.ring == 0 ? 1.7 : n.ring == 1 ? 1.45 : 2.6)));
            const double w = l.width() / l.devicePixelRatio(), h = l.height() / l.devicePixelRatio();
            // under the cover; over it where there is no room below; never out of the window
            const double x = std::clamp(b.center().x() - w / 2, 2.0, std::max(2.0, width() - w - 2)), y = b.bottom() + 5 + h > height() ? b.top() - h - 3 : b.bottom() + 5;
            p.drawPixmap(QPointF(x, y), l);
        }
        if (over || (hasFocus() && i == 0 && hover < 0)) {
            const QRectF d = button(i);
            p.setPen(Qt::NoPen);
            p.setBrush(overPlay && over ? tone(n.album).a.lighter(115) : tone(n.album).a);
            p.drawEllipse(d);
            const QPointF c = d.center();
            const double s = d.width() * 0.2;
            p.setBrush(dark ? QColor("#14100e") : QColor(Qt::white));
            p.drawPolygon(QPolygonF({{c.x() - s * 0.75, c.y() - s}, {c.x() + s * 1.1, c.y()}, {c.x() - s * 0.75, c.y() + s}}));
        }
        p.setOpacity(1);
    }
    const QPixmap& look(const Album& a, int size) {
        const QImage* img = covers->of(a.key, a.paths.first());
        const int px = int(size * devicePixelRatioF()), want = img ? px : -px;
        auto& l = looks[a.key];
        if (l.first == want) return l.second;
        l.first = want;
        l.second = QPixmap(px, px);
        l.second.fill(Qt::transparent);
        QPainter p(&l.second);
        p.setRenderHint(QPainter::Antialiasing);
        const double r = std::min<double>(corner, size * 0.08) * devicePixelRatioF();
        QPainterPath clip;
        clip.addRoundedRect(QRectF(0, 0, px, px), r, r);
        if (img) { p.setClipPath(clip); p.drawImage(0, 0, img->scaled(px, px, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)); }
        else {                                                          // no picture: the album's first letters
            p.fillPath(clip, mixed(ground, dim, 0.22));
            QFont f = font();
            f.setPixelSize(std::max(9, px / 3));
            f.setWeight(QFont::Bold);
            p.setFont(f);
            p.setPen(dim);
            QString first;
            for (const QString& w : a.name.split(' ', Qt::SkipEmptyParts)) if (first.size() < 2) first += w.left(1).toUpper();
            p.drawText(QRectF(0, 0, px, px), Qt::AlignCenter, first);
        }
        return l.second;
    }
    // words with the ground's colour round them, so that a cord behind does not cut through them
    const QPixmap& label(const QString& one, const QString& two, int large, int widest) {
        const QString key = QString("%1\n%2\n%3\n%4").arg(one, two).arg(large).arg(widest);
        auto it = labels.constFind(key);
        if (it != labels.constEnd()) return *it;
        if (labels.size() > 300) labels.clear();
        QFont f = font(), g = font();
        f.setPixelSize(large == 2 ? 17 : large == 1 ? 13 : 11);
        if (large) f.setWeight(QFont::DemiBold);
        g.setPixelSize(12);
        const QFontMetricsF fm(f), gm(g);
        const QString a = fm.elidedText(one, Qt::ElideRight, widest), b = gm.elidedText(two, Qt::ElideRight, widest);
        const double w = std::ceil(std::max(fm.horizontalAdvance(a), b.isEmpty() ? 0 : gm.horizontalAdvance(b))) + 10, h = std::ceil(fm.height() + (b.isEmpty() ? 0 : gm.height())) + 6;
        const qreal d = devicePixelRatioF();
        QPixmap pm(QSizeF(w * d, h * d).toSize());
        pm.setDevicePixelRatio(d);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath path, under;
        path.addText(QPointF((w - fm.horizontalAdvance(a)) / 2, 3 + fm.ascent()), f, a);
        if (!b.isEmpty()) under.addText(QPointF((w - gm.horizontalAdvance(b)) / 2, 3 + fm.height() + gm.ascent()), g, b);
        QColor halo = ground;
        halo.setAlphaF(0.82f);
        p.setPen(QPen(halo, 5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(path + under);
        p.setPen(large ? text : dim);
        p.setFont(f);
        p.drawText(QPointF((w - fm.horizontalAdvance(a)) / 2, 3 + fm.ascent()), a);
        p.setPen(dim);
        p.setFont(g);
        if (!b.isEmpty()) p.drawText(QPointF((w - gm.horizontalAdvance(b)) / 2, 3 + fm.height() + gm.ascent()), b);
        return *labels.insert(key, pm);
    }
    // what two albums have in common, written on the cord between them
    void tag(QPainter& p, const Cord& c, double k) {
        const Run r = run(c, k);
        const QPixmap& l = label(c.link.why, QString(), 0, 110);
        const double w = l.width() / l.devicePixelRatio(), h = l.height() / l.devicePixelRatio();
        const QPointF m = r.at(0.5);
        p.setOpacity(std::clamp(k * 2 - 1, 0.0, 1.0));
        p.drawPixmap(QPointF(std::clamp(m.x() - w / 2, 2.0, std::max(2.0, width() - w - 2)), m.y() - h - 2), l);
        p.setOpacity(1);
    }
};

}  // namespace music
