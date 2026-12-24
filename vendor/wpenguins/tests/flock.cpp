// flock.cpp: the penguins' ways, without a screen: they come down, stand on what is there, and never on what is not.
#include "../src/flock.hpp"
#include <cstdio>
#include <map>
using namespace flock;

static int bad = 0;
static void check(bool ok, const char* what) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
static World desk() { return {1920, 1080, 50, 1080, {{1, {900, 330, 640, 390}}, {2, {150, 470, 900, 440}}, {3, {0, 50, 1920, 1030}}}}; }
static bool stands(const Flock& f, const Bird& b) {
    if (b.does == Does::Float || b.does == Does::Tumble) return true;
    if (!b.on) return std::abs(b.y - f.world().ground) < .01;
    for (const Window& w : f.world().windows) if (w.id == b.on) {
        if (b.does == Does::Climb) return (std::abs(b.x - w.r.x) < .01 || std::abs(b.x - w.r.right()) < .01) && b.y > w.r.y && b.y <= w.r.bottom();
        return std::abs(b.y - w.r.y) < .01 && b.x >= w.r.x - .01 && b.x <= w.r.right() + .01;
    }
    return false;
}

int main() {
    std::map<Does, int> did;
    std::map<std::int64_t, int> stood;
    bool held = true, inside = true;
    int late = 0, up = 0;
    for (std::uint32_t seed = 1; seed <= 12; ++seed) {
        Flock f(seed);
        f.setWorld(desk()), f.setCount(12);
        for (int i = 0; i < 20 * 240; ++i) {
            f.step(.05);
            for (const Bird& b : f.birds()) {
                held &= stands(f, b), inside &= b.x >= -40 && b.x <= 1960 && b.y <= 1080.01, late += i > 20 * 200, up += i > 20 * 200 && b.on;
                did[b.does]++;
                if (b.on) stood[b.on]++;
            }
        }
    }
    check(held, "each stands on an edge, a side or the ground, all the time");
    check(inside, "none goes further than behind the side of the screen");
    std::printf("       after a while %.0f%% are on the windows\n", up * 100.0 / late);
    check(up * 5 > late, "and the windows never empty: who went out at the side comes down again");
    check(did.size() == 6 || did.size() == 7, "they float, walk, climb, sit, slide and tumble");
    for (auto [d, n] : did) std::printf("       %d: %.1f%%\n", int(d), n * 100.0 / (12.0 * 12 * 20 * 240));
    check(stood[1] > 0 && stood[2] > 0 && stood[3] == 0, "both windows are walked on, the one that fills the screen is not");

    Flock f(7);
    World w = desk();
    f.setWorld(w), f.setCount(20);
    for (int i = 0; i < 20 * 60; ++i) f.step(.05);
    const auto on = [&](std::int64_t id) { int n = 0; for (const Bird& b : f.birds()) n += b.on == id; return n; };
    std::int64_t busy = on(1) >= on(2) ? 1 : 2;
    const int had = on(busy);
    check(had > 0, "some stand on a window after a minute");
    for (Window& x : w.windows) if (x.id == busy) x.r.x += 2;
    f.setWorld(w);
    check(on(busy) >= had - 1, "a window that shifts by two pixels keeps them");
    for (Window& x : w.windows) if (x.id == busy) x.r.x += 80, x.r.y += 20;
    f.setWorld(w);
    check(on(busy) == 0, "one that is moved throws them off");
    int tumbling = 0;
    for (const Bird& b : f.birds()) tumbling += b.does == Does::Tumble;
    check(tumbling >= had - 1, "and they tumble");
    for (int i = 0; i < 20 * 60; ++i) f.step(.05);
    w.windows.clear();
    f.setWorld(w);
    check(on(1) + on(2) == 0, "with the windows closed nobody stands in the air");
    for (int i = 0; i < 20 * 25; ++i) f.step(.05);
    bool down = true;
    int grounded = 0;
    const auto air = [](const Bird& b) { return b.does == Does::Float || b.does == Does::Tumble; };      // who went out at the side comes from above
    for (const Bird& b : f.birds()) if (!air(b)) down &= std::abs(b.y - 1080) < .01, ++grounded;
    check(down && grounded >= 10, "they end on the ground, but for those on their way down again");
    w.ground = 1000;
    f.setWorld(w);
    bool lifted = true;
    for (const Bird& b : f.birds()) if (!air(b)) lifted &= b.y <= 1000.01;
    for (int i = 0; i < 20; ++i) f.step(.05);
    for (const Bird& b : f.birds()) lifted &= b.y <= 1000.01;
    check(lifted, "a bar that comes at the bottom lifts them");

    f.setCalm(true);
    int n = 0;
    while (!f.settled() && n < 20 * 60) f.step(.05), ++n;
    check(f.settled(), "told to rest, they all come down and sit");
    std::vector<double> at;
    for (const Bird& b : f.birds()) at.push_back(b.x);
    for (int i = 0; i < 400; ++i) f.step(.05);
    bool still = f.settled();
    for (std::size_t i = 0; i < at.size(); ++i) still &= at[i] == f.birds()[i].x;
    check(still, "and stay where they are");
    f.setCalm(false);
    for (int i = 0; i < 200; ++i) f.step(.05);
    check(!f.settled(), "and get up again");

    Flock a(3), b(3);
    for (Flock* x : {&a, &b}) { x->setWorld(desk()); x->setCount(9); for (int i = 0; i < 900; ++i) x->step(.05); }
    bool same = true;
    for (int i = 0; i < 9; ++i) same &= a.birds()[i].x == b.birds()[i].x && a.birds()[i].y == b.birds()[i].y;
    check(same, "the same seed is the same evening");
    a.setCount(100);
    check(a.birds().size() == 40, "never more than forty");
    std::puts(bad ? "FAILED" : "PASS");
    return bad != 0;
}
