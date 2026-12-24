// flock.hpp: what the penguins do. No screen, no Wayland, no clock of its own: the world is told (where the windows stand,
// where the ground is), time is told, and the same seed gives the same evening.
//
// A window is a shelf: its top edge is walked on, its sides are climbed. A penguin lives in one plane, that of what it stands
// on: a window in front of that hides it (drawing asks hiddenBy), one behind it does not concern it. In the air and on the
// ground it is behind every window.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <utility>
#include <vector>

namespace flock {

struct Rect {
    double x = 0, y = 0, w = 0, h = 0;
    double right() const { return x + w; }
    double bottom() const { return y + h; }
    bool operator==(const Rect&) const = default;
};
struct Window { std::int64_t id = 0; Rect r; bool operator==(const Window&) const = default; };
struct World {
    double width = 0, height = 0;                                     // of the screen
    double top = 0, ground = 0;                                       // where a bar at the top ends, where one at the bottom begins
    std::vector<Window> windows;                                      // the one in front first
    bool operator==(const World&) const = default;
};

enum class Does { Float, Tumble, Walk, Climb, Sit, Slide, Daze };

struct Bird {
    Does does = Does::Float;
    double x = 0, y = 0;                                              // the middle of its feet
    double vx = 0, vy = 0;
    int dir = 1;                                                      // looks and goes to the right (1) or to the left (-1)
    std::int64_t on = 0;                                              // the window it stands on or climbs, 0: none
    int side = 0;                                                     // climbing: the right side (1) or the left one (-1) of it
    int up = -1;                                                      // climbing: up (-1) or down (1)
    double age = 0, until = 0;                                        // seconds since it began, and when it is done with it
    double turn = 0;                                                  // tumbling: degrees
    double way = 0;                                                   // how far it went, for its feet
    bool leaves = false;                                              // on the ground: goes out at the side, to come down again
};

class Flock {
public:
    explicit Flock(std::uint32_t seed = 1, double size = 52) : m_size(size), m_dice(seed) {}

    const std::vector<Bird>& birds() const { return m_birds; }
    const World& world() const { return m_world; }
    double size() const { return m_size; }

    void setCount(int n) {
        n = std::clamp(n, 0, 40);
        while (int(m_birds.size()) > n) m_birds.pop_back();
        while (int(m_birds.size()) < n) m_birds.push_back(born());
    }
    void setSize(double s) { m_size = s; }

    // at rest they come down, sit and stay; what they sit on may still be taken away from under them
    void setCalm(bool on) {
        if (on == m_calm) return;
        m_calm = on;
        for (Bird& b : m_birds) {
            if (b.does == Does::Sit) b.until = on ? 1e9 : b.age + real(.2, 3);
            if (on && b.leaves) b.leaves = false, b.x = std::clamp(b.x, m_size * .5, std::max(m_size * .5, m_world.width - m_size * .5));
        }
    }
    bool calm() const { return m_calm; }
    bool settled() const { return m_calm && std::all_of(m_birds.begin(), m_birds.end(), [](const Bird& b) { return b.does == Does::Sit; }); }

    void setWorld(const World& w) {
        const World was = std::exchange(m_world, w);
        for (Bird& b : m_birds) {
            b.x = std::clamp(b.x, 0.0, std::max(0.0, w.width));
            if (!b.on) {
                if (b.does != Does::Float && b.does != Does::Tumble) { if (b.y > w.ground + .5) b.y = w.ground; else if (b.y < w.ground - .5) fall(b); }
                continue;
            }
            const Window *old = find(was, b.on), *now = find(w, b.on);
            if (!now || !old) { fall(b); continue; }                   // closed, put away, on another workspace
            const Rect &a = old->r, &n = now->r;
            const double dx = b.does == Does::Climb && b.side > 0 ? n.right() - a.right() : n.x - a.x, dy = n.y - a.y;
            const bool there = b.does == Does::Climb ? b.y > n.y && b.y < n.bottom() : b.x >= n.x && b.x <= n.right() && standable(n);
            if (std::abs(dx) <= 3 && std::abs(dy) <= 3 && there) { b.x += b.does == Does::Climb ? dx : 0; b.y += dy; continue; }
            thrown(b, dx, dy);
        }
    }

    void step(double dt) {
        for (Bird& b : m_birds) { b.age += dt; one(b, dt); }
    }

    // the windows a penguin is behind of: all of them for one in the air or on the ground, otherwise those before its own
    std::size_t hiddenBy(const Bird& b) const {
        if (!b.on) return m_world.windows.size();
        for (std::size_t i = 0; i < m_world.windows.size(); ++i) if (m_world.windows[i].id == b.on) return i;
        return m_world.windows.size();
    }

    // a shelf needs room for a penguin above it: a window that fills the screen has none
    bool standable(const Rect& r) const { return r.y - m_world.top >= m_size * .9 && r.y < m_world.ground - 4 && r.w >= m_size; }

private:
    double real(double a, double b) { return std::uniform_real_distribution<double>(a, b)(m_dice); }
    bool chance(double p) { return real(0, 1) < p; }
    static const Window* find(const World& w, std::int64_t id) {
        for (const Window& x : w.windows) if (x.id == id) return &x;
        return nullptr;
    }
    Bird born() {
        Bird b;
        b.x = real(m_size, std::max(m_size + 1, m_world.width - m_size));
        b.y = -real(0, m_size * 6);
        b.dir = chance(.5) ? 1 : -1, b.age = real(0, 4);
        return b;
    }
    static void begin(Bird& b, Does d, double secs = 1e9) { b.does = d, b.age = 0, b.until = secs; }
    void fall(Bird& b) {
        const double drop = m_world.ground - b.y;
        b.on = 0, b.vx = b.dir * real(10, 50), b.vy = 0;
        begin(b, drop > m_size * 2 && chance(.7) ? Does::Float : Does::Tumble, real(.5, 1.1));
    }
    void thrown(Bird& b, double dx, double dy) {
        b.on = 0, b.turn = 0;
        b.vx = std::clamp(dx * 4, -260.0, 260.0) + real(-40, 40), b.vy = -real(120, 260) + std::clamp(dy * 2, -120.0, 0.0);
        if (b.vx != 0) b.dir = b.vx > 0 ? 1 : -1;
        begin(b, Does::Tumble, real(.7, 1.4));
    }
    void walk(Bird& b) { b.way = 0; begin(b, m_calm ? Does::Sit : Does::Walk, m_calm ? 1e9 : real(3, 14)); }
    void sit(Bird& b) { begin(b, Does::Sit, m_calm ? 1e9 : real(3, 9)); }

    // is this place on a window's edge hidden by a window before it
    bool covered(double x, double y, std::size_t before) const {
        for (std::size_t i = 0; i < before && i < m_world.windows.size(); ++i) {
            const Rect& r = m_world.windows[i].r;
            if (x > r.x && x < r.right() && y > r.y && y < r.bottom()) return true;
        }
        return false;
    }

    // from y0 down to y1 at x: the first shelf that is met
    bool land(Bird& b, double y0, double y1) {
        const Window* best = nullptr;
        for (std::size_t i = 0; i < m_world.windows.size(); ++i) {
            const Window& w = m_world.windows[i];
            if (w.r.y < y0 || w.r.y > y1 || b.x < w.r.x + 4 || b.x > w.r.right() - 4 || !standable(w.r) || covered(b.x, w.r.y - 1, i)) continue;
            if (!best || w.r.y < best->r.y) best = &w;
        }
        if (best) b.y = best->r.y, b.on = best->id;
        else if (y1 >= m_world.ground) b.y = m_world.ground, b.on = 0;
        else return false;
        return true;
    }

    // a side of a window within its reach, not hidden by another
    const Window* wall(const Bird& b, double reach, int& side) const {
        for (std::size_t i = 0; i < m_world.windows.size(); ++i) {
            const Window& w = m_world.windows[i];
            if (w.id == b.on || !standable(w.r) || b.y < w.r.y + m_size || b.y > w.r.bottom() - 4) continue;
            for (int s : {-1, 1}) {
                const double at = s < 0 ? w.r.x : w.r.right();
                if ((s < 0 ? b.x <= at + 1 && b.x >= at - reach : b.x >= at - 1 && b.x <= at + reach) && at > m_size * .5 && at < m_world.width - m_size * .5 && !covered(at + s * 2, b.y, i)) { side = s; return &w; }
            }
        }
        return nullptr;
    }
    void climb(Bird& b, const Window& w, int side, int up) {
        b.on = w.id, b.side = side, b.up = up, b.x = side < 0 ? w.r.x : w.r.right(), b.way = 0;
        begin(b, Does::Climb, real(4, 20));
    }

    void one(Bird& b, double dt) {
        switch (b.does) {
        case Does::Float: {
            const double y0 = b.y;
            b.vy += (96 - b.vy) * std::min(1.0, dt * 3);
            b.x += (b.vx * std::exp(-b.age) + std::sin(b.age * 2.1) * 26) * dt, b.y += b.vy * dt;
            edges(b);
            int side = 0;
            if (!m_calm && b.age > .6 && chance(dt * 1.6)) if (const Window* w = wall(b, m_size * .8, side)) { climb(b, *w, side, -1); return; }
            if (b.vy > 0 && land(b, y0, b.y)) { b.dir = chance(.5) ? 1 : -1; walk(b); }
            return;
        }
        case Does::Tumble: {
            const double y0 = b.y;
            b.vy = std::min(820.0, b.vy + 900 * dt), b.x += b.vx * dt, b.y += b.vy * dt, b.turn += b.dir * 420 * dt;
            edges(b);
            if (b.vy > 0 && land(b, y0, b.y)) { b.turn = 0; begin(b, Does::Daze, real(1.2, 2.4)); }
            else if (b.age > b.until && m_world.ground - b.y > m_size * 3) { b.turn = 0, b.vy = std::min(b.vy, 200.0); begin(b, Does::Float); }
            return;
        }
        case Does::Walk:
        case Does::Slide: {
            const double step = (b.does == Does::Walk ? 46 : 190 * std::max(.25, 1 - b.age / b.until)) * dt, x0 = b.x;
            b.x += b.dir * step, b.way += step;
            const Window* w = b.on ? find(m_world, b.on) : nullptr;
            if (b.on && !w) { fall(b); return; }
            // a window that stands before this one and rises over the edge is a wall
            const std::size_t mine = hiddenBy(b);
            for (std::size_t i = 0; b.on && i < mine; ++i) {
                const Window& o = m_world.windows[i];
                const double at = b.dir > 0 ? o.r.x : o.r.right();
                if (o.r.y > b.y - 12 || o.r.bottom() < b.y || (b.dir > 0 ? x0 > at || b.x < at : x0 < at || b.x > at)) continue;
                b.x = x0;
                if (standable(o.r) && b.does == Does::Walk && chance(.55)) climb(b, o, -b.dir, -1); else { b.dir = -b.dir; if (b.does == Does::Slide) walk(b); }
                return;
            }
            if (b.leaves && !w) { if (b.x < -m_size * .6 || b.x > m_world.width + m_size * .6) b = born(); return; }
            const double lo = w ? w->r.x : m_size * .5, hi = w ? w->r.right() : m_world.width - m_size * .5;
            if (b.x < lo || b.x > hi) {
                b.x = std::clamp(b.x, lo, hi);
                if (!w) { if (chance(.6)) b.leaves = true; else b.dir = -b.dir; if (b.does == Does::Slide) walk(b); return; }
                if (b.does == Does::Slide) { b.x += b.dir * 6; b.vx = b.dir * 150, b.vy = -60, b.on = 0, b.turn = 0; begin(b, Does::Tumble, real(.4, .9)); return; }
                const double d = real(0, 1);
                if (d < .42) b.dir = -b.dir;
                else if (d < .72) { b.x += b.dir * m_size * .4; fall(b); }
                else if (d < .88 && w->r.h > m_size * 2 && b.x > m_size * .6 && b.x < m_world.width - m_size * .6) { b.y = w->r.y + m_size * .6; climb(b, *w, b.dir, 1); }
                else sit(b);
                return;
            }
            if (b.age > b.until) {
                if (b.does == Does::Slide) { walk(b); return; }
                const double d = real(0, 1);
                if (d < .34) sit(b); else if (d < .55) begin(b, Does::Slide, real(.9, 1.9)); else { if (d < (w ? .8 : .6)) b.dir = -b.dir; walk(b); }
            }
            return;
        }
        case Does::Climb: {
            const Window* w = find(m_world, b.on);
            if (!w) { fall(b); return; }
            b.y += b.up * 34 * dt, b.way += 34 * dt;
            if (b.up < 0 && b.y <= w->r.y + m_size * .35) {             // over the edge, and in from it
                b.y = w->r.y, b.dir = -b.side, b.x = b.side < 0 ? w->r.x + 6 : w->r.right() - 6;
                walk(b);
            } else if ((b.up > 0 && b.y > w->r.bottom() - m_size * .3) || (b.age > b.until && chance(.5)) || m_calm) {
                b.x += b.side * m_size * .5, b.dir = b.side;
                fall(b);
            } else if (b.age > b.until) b.until = b.age + real(2, 8);
            return;
        }
        case Does::Sit:
        case Does::Daze:
            if (m_calm && b.does == Does::Daze) sit(b);
            if (b.age > b.until) { if (chance(.5)) b.dir = -b.dir; walk(b); }
            return;
        }
    }
    void edges(Bird& b) {
        const double lo = m_size * .5, hi = std::max(lo, m_world.width - m_size * .5);
        if (b.x < lo) b.x = lo, b.vx = std::abs(b.vx), b.dir = 1;
        if (b.x > hi) b.x = hi, b.vx = -std::abs(b.vx), b.dir = -1;
    }

    double m_size;
    bool m_calm = false;
    World m_world;
    std::vector<Bird> m_birds;
    std::mt19937 m_dice;
};

}  // namespace flock
