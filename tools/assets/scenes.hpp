// scenes.hpp — the pixel-art scenes (ROADMAP 20): one scene per preset family, drawn at 320 x 180 and scaled x6 to the
// nearest pixel. Each preset gets two pictures: <preset>-<scene>.png, the playful one the login screen (SDDM) shows, and
// <preset>-<scene>-quiet.png, the same place with no one in it, the preset's default desktop picture.
//
//   VESPER     supper     the count at the middle of a long candlelit table with his twelve apostles
//   STANDARD   servers    a server room after hours: the cat asleep on a warm rack, a robot vacuum dragging a cable
//   PORCELAIN  teahouse   a tea house of cats; the black one has just pawed the raku cup off the table
//   CIRRUS  ridges     ridge after ridge in the Appalachians: a bear with a picnic basket, the cat in a balloon
//   GHOST      neon       a neon city in the rain: the cat's noodle stall, a slurping robot, a koi airship
//   SLAB       workshop   the robots' coffee break: one oils another's knee, the cat in a crate of spare parts
//   ATTACHE    office     an office after hours: the black laptop under the lamp, the tabby on the folders at its keys
//   BENTO      train      a train's table at dusk: the grey laptop charging, the tabby watching a bird keep pace
//   MEMO       cubicle    a cubicle by day: the laptop docked by a beige monitor, the tabby asleep on top of it
//   HALCYON    lab        a workstation room by day: a deep monitor on a beige desk, tapes and a printer, the cat on the monitor
//   REDLINE    rooftop    a rooftop in the rain under a big red sign: a robot holds its umbrella over the cat, not itself
//              DAWNWATCH: the same roof at sunrise, the signs off; MIASMA: the roof in a fog the signs' colour bleeds into
//
// Everything is original; signs are made-up strokes, no words, no one else's names or characters. The centre stays free
// for the login panel (Main.qml: 440 px wide, centred). Python's random numbers (pyrandom.hpp), rounding (half to even)
// and floor division are kept, so the pictures are the sketches the user chose, pixel for pixel.
#pragma once
#include "pil.hpp"
#include "pyrandom.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace scenes {

using RGB = std::array<int, 3>;
using Rows = std::vector<std::string>;
using Pal = std::map<char, RGB>;
const int SW = 320, SH = 180;
const int BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
const double PI = 3.141592653589793;
const RGB WHITE{255, 255, 255};

inline int pyround(double v) { return int(std::nearbyint(v)); }    // Python's round(): half to even
inline long long fdiv(long long a, long long b) { long long q = a / b; return (a % b != 0 && ((a < 0) != (b < 0))) ? q - 1 : q; }
inline long long pmod(long long a, long long b) { long long r = a % b; return (r != 0 && ((r < 0) != (b < 0))) ? r + b : r; }
inline double radians(double d) { return d * (PI / 180.0); }

inline RGB hx(const std::string& s) {
    std::string h = s[0] == '#' ? s.substr(1) : s;
    return {std::stoi(h.substr(0, 2), nullptr, 16), std::stoi(h.substr(2, 2), nullptr, 16), std::stoi(h.substr(4, 2), nullptr, 16)};
}
inline RGB mix(const RGB& a, const RGB& b, double t) {
    t = std::max(0.0, std::min(1.0, t));
    return {pyround(a[0] + (b[0] - a[0]) * t), pyround(a[1] + (b[1] - a[1]) * t), pyround(a[2] + (b[2] - a[2]) * t)};
}

struct Canvas {
    std::vector<RGB> px;
    explicit Canvas(const RGB& fill = {0, 0, 0}) : px(size_t(SW) * SH, fill) {}
    RGB& at(int x, int y) { return px[size_t(y) * SW + x]; }
    RGB get(int x, int y) const { return px[size_t(y) * SW + x]; }
    static bool in(double x, double y) { return 0 <= x && x < SW && 0 <= y && y < SH; }
    void p(double x, double y, const RGB& c) { if (in(x, y)) at(int(x), int(y)) = c; }
    void blend(double x, double y, const RGB& c, double t) {
        if (!in(x, y)) return;
        RGB& q = at(int(x), int(y));
        q = mix(q, c, t);
    }
    void rect(double x0, double y0, double x1, double y1, const RGB& c) {
        for (int y = int(y0); y <= int(y1); y++)
            for (int x = int(x0); x <= int(x1); x++) p(x, y, c);
    }
    void frame(int x0, int y0, int x1, int y1, const RGB& c) {
        rect(x0, y0, x1, y0, c); rect(x0, y1, x1, y1, c);
        rect(x0, y0, x0, y1, c); rect(x1, y0, x1, y1, c);
    }
    void sprite(int x0, int y0, const Rows& rows, const Pal& pal) {
        for (size_t j = 0; j < rows.size(); j++)
            for (size_t i = 0; i < rows[j].size(); i++) {
                auto it = pal.find(rows[j][i]);
                if (it != pal.end()) p(x0 + int(i), y0 + int(j), it->second);
            }
    }
    void disc(int cx, int cy, int r, const RGB& c) {
        for (int y = cy - r; y <= cy + r; y++)
            for (int x = cx - r; x <= cx + r; x++)
                if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r + r * 0.6) p(x, y, c);
    }
    void glow(int x0, int y0, int x1, int y1, const RGB& c, int reach = 3, double t = 0.22) {      // a stepped halo, no dots
        for (int y = y0 - reach; y <= y1 + reach; y++)
            for (int x = x0 - reach; x <= x1 + reach; x++) {
                int dx = std::max({x0 - x, 0, x - x1}), dy = std::max({y0 - y, 0, y - y1}), d = std::max(dx, dy);
                if (0 < d && d <= reach) blend(x, y, c, t * (1 - double(d - 1) / reach));
            }
    }
    void sky(const RGB& top, const RGB& low, double yLow = 110, int steps = 8) {
        for (int y = 0; y < SH; y++) {
            double t = y / yLow;
            for (int x = 0; x < SW; x++) {
                double band = t + (BAYER[y % 4][x % 4] / 16.0 - 0.5) * 0.08;
                p(x, y, mix(top, low, pyround(band * steps) / double(steps)));
            }
        }
    }
    pil::Image image() const {                                    // x6, to the nearest pixel
        pil::Image im = pil::make(pil::RGB, SW * 6, SH * 6, {0, 0, 0, 255});
        for (int y = 0; y < SH * 6; y++)
            for (int x = 0; x < SW * 6; x++) {
                const RGB& c = px[size_t(y / 6) * SW + x / 6];
                uint8_t* q = im.at(x, y);
                q[0] = uint8_t(c[0]); q[1] = uint8_t(c[1]); q[2] = uint8_t(c[2]);
            }
        return im;
    }
};

// a line of points the way the sketches step along one: round(a + (b - a) * k / n)
inline void steps(const std::vector<std::pair<int, int>>& pts, const std::function<void(int, int)>& at) {
    for (size_t s = 0; s + 1 < pts.size(); s++) {
        auto [ax, ay] = pts[s];
        auto [bx, by] = pts[s + 1];
        int n = std::max({std::abs(bx - ax), std::abs(by - ay), 1});
        for (int k = 0; k <= n; k++) at(pyround(ax + double((bx - ax) * k) / n), pyround(ay + double((by - ay) * k) / n));
    }
}

// ================================================================================================ VESPER: the supper
inline Canvas supper(const RGB& bg, const RGB& fg, const RGB& accent, bool quiet) {
    RGB night = mix(bg, {58, 74, 122}, 0.32);
    Canvas c(bg);
    RGB wall_line = mix(bg, fg, 0.05), stone = mix(bg, fg, 0.16), stone_dk = mix(bg, fg, 0.09);
    RGB cloth = mix(fg, bg, 0.34), cloth_sh = mix(fg, bg, 0.5), cloth_dk = mix(fg, bg, 0.66);
    RGB wood = mix(bg, {90, 60, 40}, 0.55), wood_dk = mix(bg, {90, 60, 40}, 0.3);
    RGB flame{241, 194, 122}, flame_hot{255, 236, 190}, flame_out{224, 128, 70};
    RGB wax = mix(fg, {255, 250, 235}, 0.4), gold = mix(fg, {212, 172, 80}, 0.65), halo = mix(bg, gold, 0.75);
    RGB wine = mix(accent, {120, 10, 30}, 0.45), glass = mix(fg, bg, 0.25), black = mix(bg, {0, 0, 0}, 0.6);
    auto hline = [&](int x0, int x1, int y, const RGB& col) { c.rect(x0, y, x1, y, col); };
    auto vline = [&](int x, int y0, int y1, const RGB& col) { c.rect(x, y0, x, y1, col); };

    // the wall: stone courses
    for (int y = 0; y < 156; y += 8) {
        hline(0, SW - 1, y, wall_line);
        int off = (y / 8) % 2 == 0 ? 0 : 8;
        for (int x = off; x < SW; x += 16) vline(x, y, std::min(y + 7, 155), wall_line);
    }
    // three lancet windows
    auto lancet = [&](int cx, int w, int y_top, int y_bot) {
        int half = w / 2, spring = y_top + half;
        for (int y = y_top; y <= y_bot; y++) {
            int hw;
            if (y >= spring) hw = half;
            else {
                int dy = spring - y;
                hw = w * w - dy * dy > 0 ? int(std::pow(double(w * w - dy * dy), 0.5) - half) : 0;
            }
            if (hw <= 0) continue;
            hline(cx - hw - 2, cx + hw + 2, y, stone);
            hline(cx - hw, cx + hw, y, night);
        }
        vline(cx, spring - 2, y_bot, stone_dk);
        hline(cx - half, cx + half, spring + (y_bot - spring) / 2, stone_dk);
        hline(cx - half - 3, cx + half + 3, y_bot + 1, stone);
        hline(cx - half - 3, cx + half + 3, y_bot + 2, stone_dk);
    };
    lancet(70, 38, 26, 128);
    lancet(250, 38, 26, 128);
    lancet(160, 58, 10, 128);
    for (auto [x, y] : std::vector<std::pair<int, int>>{{58, 52}, {77, 40}, {64, 74}, {82, 66}, {61, 98}, {79, 110}, {240, 82}, {262, 96},
                                                        {244, 110}, {140, 60}, {178, 70}, {149, 82}, {186, 50}, {171, 88}, {137, 44},
                                                        {144, 104}, {181, 112}})
        if (c.get(x, y) == night) c.p(x, y, mix(night, fg, 0.7));
    RGB moon = mix(fg, {255, 255, 240}, 0.3), moon_sh = mix(fg, bg, 0.2);
    c.disc(254, 56, 10, moon);                                    // in the right window: the login covers the middle one
    c.disc(250, 52, 2, moon_sh); c.disc(258, 61, 1, moon_sh); c.disc(257, 51, 1, moon_sh);
    c.sprite(243, 44, {"B...B.B...B", "BB..BBB..BB", "BBBBBBBBBBB", ".BBB.B.BBB.", "..B.....B.."}, {{'B', black}});
    vline(250, 20, 128, stone_dk);                                // the mullion again, in front of the moon
    for (int x : {22, 112, 208, 296}) {                           // bats hanging from the vault
        c.sprite(x, 2, {"..B..", ".BBB.", "BBBBB", "B.B.B"}, {{'B', black}});
        c.p(x + 1, 3, accent); c.p(x + 3, 3, accent);
    }

    // the figures behind the table
    const int TABLE = 156;                                        // low: the login sits above the count, not on him
    std::vector<RGB> skins = {hx("#c9a184"), hx("#b88a6a"), hx("#d8b89a"), hx("#9c7458"), hx("#c49478"), hx("#a77c5e")};
    std::vector<RGB> robes = {hx("#4a3f5c"), hx("#3d4a3f"), hx("#5b4636"), hx("#3b4656"), hx("#5a3a3a"), hx("#6b6250")};
    std::map<std::string, RGB> hairs = {{"brown", hx("#5a3d2b")}, {"black", hx("#1e1a18")}, {"grey", hx("#8b8680")},
                                        {"ginger", hx("#9a5a32")}, {"white", hx("#cfcac0")}};
    auto apostle = [&](int x, int i, const std::string& hair, const std::string& beard, const std::string& eyes, const std::string& gag, int lean) {
        RGB skin = skins[i % skins.size()];
        RGB robe = mix(robes[i % robes.size()], bg, 0.25);
        RGB sash = mix(robe, fg, 0.25);
        int hx_ = x + lean, top = TABLE - 26;
        hline(hx_ - 3, hx_ + 3, top - 3, halo);
        c.p(hx_ - 4, top - 2, halo); c.p(hx_ + 4, top - 2, halo);
        for (int y = top + 9; y <= TABLE; y++) {
            int wdt = y < top + 11 ? 5 : 7;
            hline(x - wdt, x + wdt, y, robe);
        }
        for (int k = 0; k < 12; k++) c.p(x - 5 + k, top + 10 + k <= TABLE ? top + 10 + k : TABLE, sash);
        c.rect(hx_ - 1, top + 7, hx_ + 1, top + 8, skin);
        c.rect(hx_ - 3, top, hx_ + 3, top + 6, skin);
        if (hair == "bald") {
            c.p(hx_ - 3, top + 1, hairs["grey"]); c.p(hx_ + 3, top + 1, hairs["grey"]);
        } else if (hairs.count(hair)) {
            RGB hcol = hairs[hair];
            hline(hx_ - 3, hx_ + 3, top - 1, hcol);
            hline(hx_ - 4, hx_ + 4, top, hcol);
            vline(hx_ - 4, top, top + 4, hcol); vline(hx_ + 4, top, top + 4, hcol);
        }
        if (!beard.empty()) {
            RGB bcol = hairs[beard];
            hline(hx_ - 3, hx_ + 3, top + 5, bcol); c.rect(hx_ - 2, top + 6, hx_ + 2, top + 8, bcol);
        }
        RGB eye = mix(bg, {0, 0, 0}, 0.3);
        if (eyes == "open") {
            c.p(hx_ - 1, top + 3, eye); c.p(hx_ + 1, top + 3, eye);
        } else if (eyes == "closed") {
            hline(hx_ - 2, hx_ - 1, top + 3, eye); hline(hx_ + 1, hx_ + 2, top + 3, eye);
            c.sprite(hx_ + 5, top - 4, {"ZZ", ".Z", "ZZ"}, {{'Z', mix(fg, bg, 0.3)}});
            c.sprite(hx_ + 8, top - 7, {"ZZZ", "..Z", ".Z.", "ZZZ"}, {{'Z', mix(fg, bg, 0.3)}});
        } else if (eyes == "wide") {
            c.rect(hx_ - 2, top + 2, hx_ - 1, top + 3, fg); c.rect(hx_ + 1, top + 2, hx_ + 2, top + 3, fg);
            c.p(hx_ - 1, top + 3, eye); c.p(hx_ + 1, top + 3, eye);
            if (beard.empty()) c.rect(hx_, top + 5, hx_, top + 6, eye);
        }
        c.rect(x - 6, TABLE - 1, x - 5, TABLE, skin); c.rect(x + 5, TABLE - 1, x + 6, TABLE, skin);   // hands on the table
        if (gag == "garlic") {                                    // a clove held out toward the count
            int side = x < 160 ? 1 : -1, hx2 = x + 8 * side;
            c.rect(std::min(x, hx2), top + 10, std::max(x, hx2), top + 11, robe);
            c.rect(hx2 - 1, top + 7, hx2 + 1, top + 10, skin);
            c.sprite(hx2 - 2, top + 2, {"..W..", ".WWW.", "WWGWW", "WWGWW", ".WWW."}, {{'W', hx("#f2eee2")}, {'G', hx("#b9c9a0")}});
        } else if (gag == "purse") {
            c.sprite(x - 9, TABLE - 5, {".Y.", "YYY", "YYY", "YYY"}, {{'Y', gold}});
        } else if (gag == "wave") {
            int side = x < 160 ? -1 : 1;
            vline(x + 7 * side, top + 2, top + 10, robe);
            c.rect(x + 7 * side - 1, top, x + 7 * side + 1, top + 2, skin);
        } else if (gag == "bread") {
            c.sprite(hx_ - 2, top + 6, {"BBBB", "bbbb"}, {{'B', hx("#c08a4a")}, {'b', hx("#8a5a2a")}});
        }
    };
    auto count = [&](int x) {
        int top = TABLE - 31;
        RGB pale = mix(hx("#d9dcd0"), fg, 0.2), hair = hx("#07070b"), sheen = mix(hair, fg, 0.38);
        c.sprite(x - 6, top - 7, {"B...........B", "BB..B...B..BB", "BBBBBBBBBBBBB", ".BBBB...BBBB.", "..B.......B.."}, {{'B', mix(bg, black, 0.5)}});
        Rows rows = {"K...................K", "KK.................KK", "KRK...............KRK", "KRRK.............KRRK",
                     ".KRRK.HhhhhhhhH.KRRK.", ".KRRK.HHHhhhHHH.KRRK.", "..KRRKHPPPHPPPHKRRK..", "..KRRKHPPPPPPPHKRRK..",
                     "...KRRKPEPPPEPKRRK...", "...KRRKPPPPPPPKRRK...", "....KRKPPMMMPPKRK....", "....KRKPPFMFPPKRK....",
                     ".....KKKPPPPPKKK.....", "....KKKKKSSSKKKKK....", "..KKKKKKSSSSSKKKKKK..", ".KKKKKKKSSASSKKKKKKK.",
                     "KKKKKKKKSAGASKKKKKKKK", "KKKKKKKKSSASSKKKKKKKK"};
        for (int n = TABLE - top + 1 - 18; n > 0; n--) rows.push_back("KKKKKKKKSSSSSKKKKKKKK");
        c.sprite(x - 10, top, rows, {{'K', black}, {'R', accent}, {'H', hair}, {'h', sheen}, {'P', pale}, {'E', accent},
                                     {'M', mix(pale, bg, 0.6)}, {'F', hx("#ffffff")}, {'S', mix(fg, bg, 0.12)}, {'A', accent}, {'G', gold}});
        for (int k = 0; k < 6; k++) c.rect(x + 9 + k / 2, top + 14 - k, x + 10 + k / 2, top + 14 - k, black);   // the arm raised
        c.rect(x + 12, top + 7, x + 13, top + 8, pale);
        c.sprite(x + 10, top + 2, {"GWWWG", "GWWWG", ".GWG.", "..G..", ".GGG."}, {{'G', glass}, {'W', wine}});
        c.rect(x - 9, TABLE - 1, x - 8, TABLE, pale);
    };
    struct Spot { int x; std::string hair, beard, eyes, gag; int lean; };
    std::vector<Spot> spots = {{26, "white", "white", "open", "", 0},   {48, "brown", "brown", "open", "bread", 0},
                               {70, "ginger", "", "closed", "", 0},     {92, "black", "black", "open", "purse", 0},
                               {114, "grey", "grey", "open", "", 1},    {136, "brown", "", "wide", "garlic", 0},
                               {184, "black", "", "wide", "", 0},       {206, "bald", "white", "open", "", -1},
                               {228, "brown", "brown", "open", "wave", 0}, {250, "grey", "", "open", "", 0},
                               {272, "ginger", "ginger", "closed", "", 0}, {294, "black", "black", "open", "bread", 0}};
    auto chair = [&](int x, bool tall) {                          // the quiet hall: the chairs they sat on
        int h = tall ? 30 : 18, wdt = tall ? 7 : 5, y0 = TABLE - h;
        for (int y = y0; y <= TABLE; y++) {
            int k = y - y0;
            int hw = k < wdt ? std::min(wdt, 1 + k) : wdt;       // a pointed top
            hline(x - hw, x + hw, y, wood_dk);
            if (k > 2 && hw > 2) hline(x - hw + 2, x + hw - 2, y, tall ? mix(accent, bg, 0.55) : wood);
        }
        if (tall) c.sprite(x - 3, y0 + 7, {"...G...", "..GRG..", ".GRRRG.", "..GRG..", "...G..."}, {{'G', gold}, {'R', accent}});
    };
    if (quiet) {
        for (auto& s : spots) chair(s.x, false);
        chair(160, true);
        c.sprite(174, 131, {"..B..", ".BBB.", "BBBBB", "B.B.B"}, {{'B', black}});   // someone stayed, upside down
        c.p(175, 133, accent); c.p(177, 133, accent);
    } else {
        for (size_t i = 0; i < spots.size(); i++) {
            const Spot& s = spots[i];
            apostle(s.x, int(i), s.hair, s.beard, s.eyes, s.gag, s.lean);
        }
        count(160);
    }

    // the table, the cloth in folds, the floor
    c.rect(10, TABLE + 1, SW - 11, TABLE + 4, cloth);
    hline(10, SW - 11, TABLE + 4, cloth_sh);
    for (int y = TABLE + 5; y < TABLE + 18; y++)
        for (int x = 12; x < SW - 12; x++) {
            int fold = (x * 7) % 23;
            RGB col = fold < 2 ? cloth_sh : cloth;
            if (y > TABLE + 15) col = (x / 3) % 2 == 0 ? cloth_dk : cloth_sh;
            c.p(x, y, col);
        }
    hline(12, SW - 13, TABLE + 13, accent);
    for (int y = TABLE + 18; y < SH; y++)
        for (int x = 0; x < SW; x++) c.p(x, y, ((x / 10) + (y / 5)) % 2 == 0 ? stone_dk : mix(bg, fg, 0.04));
    for (size_t i = 0; i < spots.size(); i++) {                   // goblets and plates
        int x = spots[i].x, gx = x + (i % 2 ? 4 : -4);
        c.sprite(gx - 1, TABLE - 3, {"GGG", "GWG", ".G.", "GGG"}, {{'G', glass}, {'W', wine}});
        hline(x - 3, x + 3, TABLE + 2, cloth_sh);
    }
    c.sprite(146, TABLE - 3, {"..WW.WW..", ".WWWWWWW.", "WWGWWWGWW", ".bbbbbbb."},
             {{'W', hx("#f2eee2")}, {'G', hx("#b9c9a0")}, {'b', hx("#a87a4a")}});   // garlic bread, pushed his way
    auto candelabrum = [&](int x) {
        vline(x, TABLE - 14, TABLE, gold);
        hline(x - 6, x + 6, TABLE - 9, gold);
        vline(x - 6, TABLE - 12, TABLE - 9, gold); vline(x + 6, TABLE - 12, TABLE - 9, gold);
        hline(x - 3, x + 3, TABLE, gold);
        for (int cx : {x - 6, x, x + 6}) {
            int base = cx != x ? TABLE - 13 : TABLE - 15;
            c.rect(cx, base - 5, cx, base, wax);
            c.sprite(cx - 1, base - 10, {".o.", ".f.", "fhf", "fhf", ".f."}, {{'o', flame_out}, {'f', flame}, {'h', flame_hot}});
            for (int dy = -6; dy < 4; dy++)                       // a warm glow on the wall behind
                for (int dx = -6; dx < 7; dx++) {
                    int xx = cx + dx, yy = base - 7 + dy;
                    if (0 <= xx && xx < SW && 0 <= yy && yy < SH && dx * dx + dy * dy < 30 && (c.get(xx, yy) == bg || c.get(xx, yy) == wall_line))
                        if (BAYER[yy % 4][xx % 4] < 6) c.p(xx, yy, mix(bg, flame_out, 0.18));
                }
        }
    };
    candelabrum(103);
    candelabrum(217);
    for (int y = 0; y < SH; y++)                                  // a vignette, dithered
        for (int x = 0; x < SW; x++) {
            double d = std::max(std::abs(x - SW / 2.0) / (SW / 2.0), std::abs(y - SH / 2.0) / (SH / 2.0));
            if (d > 0.9 && BAYER[y % 4][x % 4] < (d - 0.9) * 150) c.p(x, y, mix(c.get(x, y), {0, 0, 0}, 0.55));
        }
    return c;
}

// ================================================================================================ CIRRUS: the ridges
struct RidgePalette { RGB top, low, far, near, ink, accent, sun; bool night; };

inline Canvas ridges(const RidgePalette& P, bool quiet) {
    bool night = P.night;
    Canvas c;
    PyRandom rnd(7);
    for (int y = 0; y < SH; y++) {                                // the sky, in dithered bands
        double t = y / 110.0;
        for (int x = 0; x < SW; x++) {
            double band = t + (BAYER[y % 4][x % 4] / 16.0 - 0.5) * 0.08;
            c.p(x, y, mix(P.top, P.low, pyround(band * 8) / 8.0));
        }
    }
    if (night) {
        const std::vector<double> bright = {0.5, 0.7, 1.0};
        for (int n = 0; n < 120; n++) {
            int x = int(rnd.randrange(SW)), y = int(rnd.randrange(95));
            c.p(x, y, mix(P.low, P.sun, rnd.choice(bright)));
        }
        c.disc(262, 28, 7, P.sun);
        c.disc(265, 26, 6, P.top);                                // a crescent
    } else {
        c.disc(262, 30, 8, P.sun);
        for (auto [cx, cy, w] : std::vector<std::array<int, 3>>{{60, 24, 26}, {210, 16, 20}, {292, 54, 18}, {112, 40, 14}})
            for (int k = 0; k < w; k++) {                         // flat-bottomed clouds
                int hgt = int(3 + 3 * std::sin(double(k) / w * PI) + (k % 7 < 3 ? 2 : 0));
                for (int j = 0; j < hgt; j++) c.p(cx - w / 2 + k, cy - j, mix(P.low, WHITE, 0.7));
            }
    }
    // the ridges, far to near: rounded old mountains, haze between them
    const int layers = 6;
    for (int i = 0; i < layers; i++) {
        double t = double(i) / (layers - 1);
        double base = 78 + i * 15, amp = 7 + i * 2.5;
        double ph[3];
        for (double& v : ph) v = rnd.random() * 6.28;
        RGB col = mix(P.far, P.near, std::pow(t, 1.15));
        std::vector<int> prof;
        for (int x = 0; x < SW; x++) {
            double y = base - amp * (0.6 * std::sin(x * 0.018 + ph[0]) + 0.3 * std::sin(x * 0.047 + ph[1]) + 0.1 * std::sin(x * 0.11 + ph[2]));
            if (i >= 2) {                                         // tree crowns along the crest
                int a = (x * 7 + i * 3) % 5 < 2 ? 1 : 0;
                int b = rnd.random() < 0.15 * t ? 1 : 0;
                y -= a + b;
            }
            prof.push_back(int(y));
        }
        RGB tree = mix(col, P.ink, 0.28 + 0.1 * t);
        for (int x = 0; x < SW; x++)
            for (int y = prof[x]; y < SH; y++) c.p(x, y, col);
        if (i >= 2) {                                             // pines along the crest and down the slope
            int size = 1 + (i - 2);
            int x = int(rnd.randrange(3));
            while (x < SW) {
                int y = prof[x] + int(rnd.randrange(0, 2));
                for (int k = 0; k <= size; k++) c.rect(x - k / 2, y - size + k, x + k / 2, y - size + k, tree);
                x += int(rnd.randrange(2 + size, 4 + size * 2));
            }
            for (int n = int(SW * (i - 1) * 0.9); n > 0; n--) {
                int xx = int(rnd.randrange(SW));
                int yy = prof[xx] + 3 + int(rnd.randrange(0, 22));
                if (yy < SH && c.get(xx, yy) == col) {
                    c.p(xx, yy, tree);
                    if (i >= 4) c.p(xx, yy - 1, tree);
                }
            }
        }
        if (i < 4) {                                              // mist out of the valley: soft wisps, in patches
            RGB mist = !night ? mix(P.low, WHITE, 0.2) : mix(P.far, P.low, 0.6);
            for (int x = 0; x < SW; x++) {
                double patch = std::max(0.0, 0.55 + 0.45 * std::sin(x * 0.021 + i * 1.7) + 0.25 * std::sin(x * 0.067 + i));
                for (int k = 0; k < 7; k++) {
                    int y = prof[x] + 5 + k;
                    double d = patch * (1 - std::abs(k - 3) / 4.0) * (0.7 - 0.12 * i);
                    double a = pyround(d * 3) / 3.0 * 0.5;
                    if (y < SH && a > 0) c.p(x, y, mix(c.get(x, y), mist, a));
                }
            }
        }
        if (i == 3) {                                             // the fire lookout, before the nearer ridges hide its feet
            int lx = 228, ly = prof[lx] + 2;
            for (int k = 0; k < 14; k++) { c.p(lx - 3 + k / 5, ly - k, P.ink); c.p(lx + 3 - k / 5, ly - k, P.ink); }
            c.rect(lx - 3, ly - 19, lx + 3, ly - 14, P.ink);
            c.rect(lx - 2, ly - 18, lx + 2, ly - 16, night ? mix(P.sun, P.accent, 0.4) : mix(P.low, P.accent, 0.5));
            c.rect(lx - 4, ly - 20, lx + 4, ly - 20, P.ink);
        }
    }
    // the foreground: a rock on the left, the meadow, the cabin on the right
    RGB rock = mix(P.near, {140, 140, 140}, 0.45), rock_sh = mix(P.near, {60, 60, 60}, 0.4);
    RGB grass = mix(P.near, {60, 120, 60}, 0.35);
    for (int x = 0; x < SW; x++) {
        int y0 = int(150 + 4 * std::sin(x * 0.03) + 2 * std::sin(x * 0.09));
        for (int y = y0; y < SH; y++) c.p(x, y, grass);
        c.p(x, y0, mix(grass, WHITE, 0.12));
    }
    for (int n = 0; n < 420; n++) {                               // tufts
        int x = int(rnd.randrange(SW)), y = int(rnd.randrange(152, SH));
        if (c.get(x, y) == grass) { c.p(x, y, mix(grass, P.ink, 0.35)); c.p(x, y - 1, mix(grass, WHITE, 0.1)); }
    }
    const std::vector<RGB> flowers = {P.accent, {250, 240, 200}, {230, 120, 140}};
    for (int n = 0; n < 30; n++) {
        int x = int(rnd.randrange(100, SW)), y = int(rnd.randrange(156, SH));
        c.p(x, y, rnd.choice(flowers));
    }
    for (int x = 0; x < 92; x++) {
        int top = int(126 + (x - 40) * (x - 40) / 90.0);
        for (int y = top; y < SH; y++) {
            double d = (y - top) + std::max(0, x - 40) * 0.4;     // lit from the upper left
            c.p(x, y, d < 10 || BAYER[y % 4][x % 4] > d - 10 ? rock : rock_sh);
        }
        c.p(x, top, mix(rock, WHITE, 0.3));
    }
    for (auto& [start, path] : std::vector<std::pair<std::pair<int, int>, std::vector<std::pair<int, int>>>>{
             {{20, 140}, {{1, 1}, {1, 2}, {0, 1}, {1, 1}}}, {{62, 150}, {{-1, 1}, {0, 2}, {-1, 1}}}}) {
        auto [x, y] = start;
        for (auto [dx, dy] : path)
            for (int n = 0; n < 3; n++) { c.p(x, y, rock_sh); x += dx; y += dy; }
    }
    int cx0 = 252, cy0 = 136;                                     // the cabin
    RGB wood = mix(P.near, {120, 80, 50}, 0.55), wood_dk = mix(P.near, {70, 45, 30}, 0.6);
    c.rect(cx0, cy0, cx0 + 30, cy0 + 16, wood);
    for (int y = cy0 + 2; y < cy0 + 16; y += 3) c.rect(cx0, y, cx0 + 30, y, wood_dk);
    for (int k = 0; k < 10; k++) c.rect(cx0 - 3 + k, cy0 - 1 - k, cx0 + 33 - k, cy0 - 1 - k, P.ink);
    c.rect(cx0 + 24, cy0 - 14, cx0 + 27, cy0 - 6, wood_dk);
    RGB win = night ? mix(P.sun, {255, 180, 80}, 0.6) : mix(P.low, P.accent, 0.6);
    c.rect(cx0 + 5, cy0 + 4, cx0 + 10, cy0 + 9, win);
    c.rect(cx0 + 17, cy0 + 5, cx0 + 22, cy0 + 16, wood_dk);
    for (int k = 0; k < 9; k++) {                                 // smoke
        int sx = cx0 + 26 + int(4 * std::sin(k * 0.8)) + k, sy = cy0 - 16 - k * 4;
        for (int dy = -1; dy < 2; dy++)
            for (int dx = -1; dx < 2 + k / 3; dx++)
                if (BAYER[pmod(sy + dy, 4)][pmod(sx + dx, 4)] < 10 - k) c.p(sx + dx, sy + dy, mix(c.get(sx + dx, sy + dy), {230, 230, 230}, 0.6));
    }
    if (!quiet) {
        int bx = 52, by = 44;                                     // the balloon, the cat in its basket (goggles on)
        for (int y = -11; y < 9; y++) {
            int hw = y < 0 ? int(9 * std::sqrt(std::max(0.0, 1 - (y / 11.0) * (y / 11.0)))) : int(9 - y * 0.9);
            for (int x = -hw; x <= hw; x++) {
                RGB col = ((x + 20) / 3) % 2 == 0 ? P.accent : RGB{250, 248, 240};
                if (std::abs(x) == hw) col = mix(col, P.ink, 0.4);
                c.p(bx + x, by + y, col);
            }
        }
        for (int k = 0; k < 5; k++) { c.p(bx - 3 + k / 4, by + 9 + k, P.ink); c.p(bx + 3 - k / 4, by + 9 + k, P.ink); }
        c.sprite(bx - 3, by + 9, {"B...B..", "BB.BB..", "BBBBB..", "GGBGG..", "BBWBB..", ".BWB..."},
                 {{'B', {15, 15, 18}}, {'W', {240, 240, 235}}, {'G', mix(P.accent, P.ink, 0.3)}});
        c.rect(bx - 5, by + 14, bx + 5, by + 19, mix({150, 100, 60}, P.near, 0.2));
        c.rect(bx - 5, by + 14, bx + 5, by + 14, mix({110, 70, 40}, P.near, 0.2));
        if (night) c.rect(bx - 1, by + 8, bx + 1, by + 8, {255, 190, 90});
        c.sprite(34, 113, {"..BB....BB....", ".BBBBBBBBBB...", "BBBBBBBBBBBB..", "BBeBBBBeBBBB..", "BBBBBMMMBBBB..", ".BBBBMNMBBB...",
                           "..BBBBBBBB....", ".BBBBBBBBBBB..", "BBBBBBBBBBBBB.", "BBBBBBBBBBBBBHH", "BBBBBBBBBBBBBHH", "BBBBBBBBBBBBB.",
                           ".BBBB...BBBB..", "BBBBB...BBBBB."},
                 {{'B', {22, 20, 20}}, {'e', {230, 230, 220}}, {'M', {150, 115, 80}}, {'N', {5, 5, 5}}, {'H', {240, 170, 40}}});
        c.sprite(49, 121, {"..wwwww..", ".w.....w.", "RWRWRWRWR", "WRWRWRWRW", "RWRWRWRWR", ".RRRRRRR."},
                 {{'w', {120, 80, 40}}, {'R', {200, 60, 60}}, {'W', {245, 240, 230}}});
        int hk = 160;                                             // the hiker, reading his map upside down
        c.sprite(hk - 4, 150, {"..hhh...", "..sss...", ".PJJJP..", "PPJJJPMM", "PPJJJ.MM", "..JJJ...", "..L.L...", "..L.L...", ".BB.BB.."},
                 {{'h', {180, 60, 40}}, {'s', {220, 180, 140}}, {'P', {90, 110, 70}}, {'J', {60, 90, 140}}, {'M', {245, 240, 225}},
                  {'L', {70, 60, 50}}, {'B', {40, 30, 25}}});
        c.p(hk + 3, 154, {200, 60, 60});
        if (night)
            for (int n = 0; n < 26; n++) {                        // fireflies
                int x = int(rnd.randrange(90, 250)), y = int(rnd.randrange(140, 176));
                c.p(x, y, mix(P.accent, {255, 255, 160}, 0.6));
            }
    }
    return c;
}

// the four colours of a preset the other scenes are drawn from (presets/<preset>.json: bg, fg, accent, critical)
struct Colours { RGB bg, fg, ac, cr; };

// ================================================================================================ GHOST: the neon city
inline Canvas neon(const std::string& name, const Colours& k, bool quiet) {
    const RGB &bg = k.bg, &fg = k.fg, &ac = k.ac, &cr = k.cr;
    const int STREET = 128, ROAD = 136;
    static const std::vector<Rows> GLYPHS = {
        {"###", ".#.", "###", "#.#"}, {"#.#", "###", "..#", "###"}, {".#.", "###", ".#.", "#.#"}, {"###", "#..", "###", "..#"},
        {"#..", "###", "#.#", "###"}, {"###", "..#", ".#.", "#.."}, {"#.#", "#.#", "###", ".#."}, {".##", "#..", "###", ".#."}};
    PyRandom rnd(11);
    Canvas c;
    struct Light { int x0, x1; RGB col; };
    auto signV = [&](int x, int y0, int h, const RGB& col) {
        c.glow(x, y0, x + 6, y0 + h, col, 4, 0.18);
        c.rect(x, y0, x + 6, y0 + h, mix(bg, col, 0.10));
        c.frame(x, y0, x + 6, y0 + h, col);
        for (int gy = y0 + 2; gy + 4 < y0 + h; gy += 6) c.sprite(x + 2, gy, rnd.choice(GLYPHS), {{'#', col}});
        return Light{x, x + 6, col};
    };
    auto signH = [&](int x0, int y0, int x1, int y1, const RGB& col, const std::function<void(int, int, const RGB&)>& icon) {
        c.glow(x0, y0, x1, y1, col, 4, 0.18);
        c.rect(x0, y0, x1, y1, mix(bg, col, 0.10));
        c.frame(x0, y0, x1, y1, col);
        if (icon) icon(x0, y0, col);
        else
            for (int gx = x0 + 2; gx + 3 < x1; gx += 5) c.sprite(gx, y0 + 2, rnd.choice(GLYPHS), {{'#', col}});
        return Light{x0, x1, col};
    };
    auto iconCat = [&](int x0, int y0, const RGB& col) {          // a cat's face in neon tube, and a fish
        c.sprite(x0 + 3, y0 + 1, {"#...#", "##.##", "#####", "#.#.#", "#####"}, {{'#', col}});
        c.sprite(x0 + 11, y0 + 2, {"..#..#", ".####.", "######", ".####.", "..#..#"}, {{'#', col}});
    };
    auto iconBowl = [&](int x0, int y0, const RGB& col) {         // a bowl with chopsticks and steam
        c.sprite(x0 + 3, y0 + 1, {"..#.#...#", ".#.#...#.", "........#", "#########", ".#######.", "..#####.."}, {{'#', col}});
    };
    auto building = [&](int x0, int x1, int top, const RGB& body, const RGB& lit, const RGB& dark, double density) {
        int bottom = ROAD;
        c.rect(x0, top, x1, bottom, body);
        c.rect(x0, top, x1, top, mix(body, lit, 0.15));
        for (int wy = top + 3; wy < bottom - 4; wy += 4)
            for (int wx = x0 + 2; wx < x1 - 1; wx += 3) {
                if (rnd.random() < density) { c.p(wx, wy, lit); c.p(wx, wy + 1, lit); }
                else if (rnd.random() < 0.5) { c.p(wx, wy, dark); c.p(wx, wy + 1, dark); }
            }
    };

    // the sky, a pale moon behind the haze
    c.sky(bg, mix(bg, ac, 0.16), 120);
    c.disc(56, 30, 11, mix(bg, fg, 0.22));
    c.disc(52, 27, 3, mix(bg, fg, 0.17)); c.disc(61, 34, 2, mix(bg, fg, 0.17));
    // far towers, dim, across the whole width (low in the middle, behind the login)
    RGB far = mix(bg, fg, 0.07);
    for (int x = 0; x < SW;) {
        int w = int(rnd.randrange(10, 22));
        bool mid = std::abs((x + w / 2.0) - 160) < 60;
        int top = mid ? int(rnd.randrange(62, 84)) : int(rnd.randrange(34, 66));
        building(x, x + w, top, far, mix(far, fg, 0.22), mix(far, bg, 0.5), 0.18);
        x += w + int(rnd.randrange(0, 3));
    }
    int tx = 294;                                                 // the broadcast tower, its light
    for (int y = 8; y < 60; y++) {
        int hw = std::max(0, (y - 8) / 12);
        c.rect(tx - hw, y, tx + hw, y, y % 6 ? far : mix(far, fg, 0.2));
    }
    c.rect(tx - 4, 30, tx + 4, 32, far);
    c.p(tx, 6, cr); c.p(tx, 7, cr);
    c.glow(tx, 6, tx, 7, cr, 2, 0.3);
    // near buildings, left and right; the middle stays open
    RGB near = mix(bg, fg, 0.11), lit = mix(ac, fg, 0.5), dark = mix(bg, fg, 0.04), warm = mix(fg, cr, 0.25);
    const std::vector<RGB> litOrWarm = {lit, warm};
    for (auto [x0, x1, top] : std::vector<std::array<int, 3>>{{0, 38, 22}, {39, 76, 46}, {77, 112, 34}, {208, 240, 40}, {241, 275, 20}, {276, 320, 32}}) {
        RGB l = rnd.choice(litOrWarm);
        building(x0, x1, top, near, l, dark, 0.28);
        for (int n = 0; n < 3; n++) {                             // air conditioners
            int ax = int(rnd.randrange(x0 + 2, x1 - 5)), ay = int(rnd.randrange(top + 8, STREET - 20));
            c.rect(ax, ay, ax + 4, ay + 2, mix(near, fg, 0.18)); c.p(ax + 1, ay + 1, mix(near, bg, 0.6));
        }
        int px_ = int(rnd.randrange(x0 + 2, x1 - 2));             // a pipe
        c.rect(px_, top + 2, px_, STREET, mix(near, fg, 0.08));
    }
    c.rect(86, 26, 96, 33, mix(near, fg, 0.12)); c.rect(88, 34, 88, 34, near); c.rect(94, 34, 94, 34, near);   // a water tank
    c.rect(85, 25, 97, 25, mix(near, fg, 0.2));
    for (int fy = 50; fy < 120; fy += 10) {                       // a fire escape
        c.rect(209, fy, 222, fy, mix(near, fg, 0.25));
        for (int k = 0; k < 9; k++) c.p(211 + k, fy + 1 + k, mix(near, fg, 0.18));
    }
    // the signs (the street reflects them)
    std::vector<Light> lights;
    lights.push_back(signV(28, 34, 40, ac));
    lights.push_back(signH(43, 56, 72, 64, cr, iconCat));
    lights.push_back(signV(100, 44, 46, ac));
    lights.push_back(signV(224, 52, 34, cr));
    lights.push_back(signH(247, 30, 269, 39, ac, iconBowl));
    lights.push_back(signV(300, 40, 52, ac));
    lights.push_back(signH(246, 96, 272, 104, cr, nullptr));
    for (int k = 0; k < 86; k += 2) {                             // a string of paper lanterns over the street
        int y = 98 + int(5 * std::sin(double(k) / 85 * PI));
        c.p(6 + k, y, mix(near, fg, 0.3));
        if (k % 12 == 6) {
            RGB col = (k / 12) % 2 ? cr : ac;
            c.rect(5 + k, y + 1, 7 + k, y + 4, col); c.p(6 + k, y + 5, mix(col, bg, 0.4));
            c.glow(5 + k, y + 1, 7 + k, y + 4, col, 2, 0.2);
        }
    }
    // the street: a kerb, a wet road that mirrors the signs, a crossing in the middle
    c.rect(0, STREET, SW, ROAD - 1, mix(bg, fg, 0.09));
    c.rect(0, STREET, SW, STREET, mix(bg, fg, 0.14));
    c.rect(0, ROAD - 1, SW, ROAD - 1, mix(bg, fg, 0.05));
    RGB road = mix(bg, fg, 0.035);
    c.rect(0, ROAD, SW, SH - 1, road);
    for (auto& l : lights)                                        // reflections, broken by ripples
        for (int y = ROAD + 1; y < SH; y++) {
            if (y % 3 == 2) continue;
            double fade = pyround((0.34 * (1 - double(y - ROAD) / (SH - ROAD)) + 0.06) * 6) / 6.0;
            int shift = int(1.5 * std::sin(y * 1.3));
            for (int x = l.x0 + shift; x < l.x1 + 1 + shift; x++) c.blend(x, y, l.col, fade);
        }
    for (int k = -3; k < 4; k++)                                  // the crossing: stripes towards the viewer
        for (int y = ROAD + 3; y < SH; y++) {
            double t = double(y - ROAD) / (SH - ROAD);
            double xc = 160 + k * (9 + 9 * t), hw = 2 + 2.5 * t;
            for (int x = int(xc - hw); x < int(xc + hw) + 1; x++) c.blend(x, y, fg, 0.13);
        }
    // the noodle stall on the left
    RGB wood = mix(bg, {150, 95, 55}, 0.55), wood_dk = mix(bg, {100, 60, 35}, 0.55);
    if (name == "ghost") { wood = mix(bg, fg, 0.3); wood_dk = mix(bg, fg, 0.18); }
    c.rect(10, 106, 74, 109, wood_dk);
    c.rect(8, 105, 76, 105, wood);
    for (int k = 0; k < 64; k += 8) {                             // the curtain, in flaps
        c.rect(12 + k, 110, 18 + k, 117, (k / 8) % 2 == 0 ? mix(ac, bg, 0.15) : mix(ac, bg, 0.4));
        c.rect(12 + k, 110, 18 + k, 110, ac);
    }
    c.rect(12, 110, 12, 146, wood_dk); c.rect(72, 110, 72, 146, wood_dk);
    c.rect(13, 118, 71, 130, mix(bg, warm, 0.22));
    c.rect(10, 131, 74, 133, wood);
    c.rect(12, 134, 72, 147, wood_dk);
    for (int y = 136; y < 147; y += 3) c.rect(13, y, 71, y, mix(wood_dk, bg, 0.3));
    c.rect(20, 125, 28, 130, mix(fg, bg, 0.55)); c.rect(21, 124, 27, 124, mix(fg, bg, 0.4));    // the pot
    for (int n = 0; n < 10; n++) {
        int sx = 24 + int(2 * std::sin(n * 0.9)), sy = 122 - n * 2;
        if (sy > 110) { c.blend(sx, sy, fg, 0.45); c.blend(sx + 1, sy - 1, fg, 0.3); }
    }
    for (int lx : {8, 76}) {                                      // red lanterns at its corners
        c.rect(lx - 2, 111, lx + 2, 117, cr); c.rect(lx - 1, 110, lx + 1, 110, mix(cr, bg, 0.3));
        c.rect(lx - 2, 114, lx + 2, 114, mix(cr, bg, 0.35)); c.p(lx, 118, mix(cr, bg, 0.4));
        c.glow(lx - 2, 111, lx + 2, 117, cr, 3, 0.25);
    }
    for (int sx : {48, 62}) { c.rect(sx - 3, 142, sx + 3, 143, wood); c.rect(sx, 144, sx, 152, wood_dk); }   // stools
    int vx = 282, vy = 110;                                       // the vending machine, humming
    c.glow(vx, vy, vx + 14, vy + 24, ac, 4, 0.2);
    c.rect(vx, vy, vx + 14, vy + 24, mix(bg, fg, 0.2));
    c.rect(vx + 2, vy + 2, vx + 12, vy + 14, mix(ac, fg, 0.6));
    for (auto& [ry, cols] : std::vector<std::pair<int, std::vector<RGB>>>{{4, {cr, ac, fg, cr}}, {8, {ac, fg, cr, ac}}, {12, {fg, cr, ac, fg}}})
        for (int n = 0; n < 4; n++) c.rect(vx + 3 + n * 2 + n / 2, vy + ry - 1, vx + 3 + n * 2 + n / 2, vy + ry, mix(cols[n], bg, 0.25));
    c.rect(vx + 3, vy + 17, vx + 11, vy + 19, mix(bg, fg, 0.08));
    c.rect(vx + 12, vy + 16, vx + 12, vy + 18, cr);

    if (!quiet) {
        RGB black{14, 14, 16}, white{240, 240, 236};
        c.sprite(34, 119, {"B.....B.", "BB...BB.", "BBBBBBB.", "HHHHHHHH", "BeBBBeB.", "BBBpBBB.", ".BBWBB..", "BBWWWBB.",
                           "BBWWWBB.", "BBWWWBB.", "BBWWWBB."},
                 {{'B', black}, {'W', white}, {'e', mix(ac, fg, 0.4)}, {'p', {230, 140, 150}}, {'H', cr}});   // the cat, a headband on
        c.rect(40, 128, 44, 128, wood);                           // a ladle
        c.p(45, 127, wood);
        RGB robot = mix(bg, fg, 0.55), screen = mix(bg, ac, 0.3);  // the robot at the counter, slurping
        c.sprite(56, 117, {"....a....", "....|....", ".RRRRRRR.", "RSSSSSSSR", "RSeSSSeSR", "RSSSmSSSR", ".RRRRRRR.",
                           "..RRRRR..", ".RRRRRRR.", "RR.RRR.RR", "R..RRR..R", "...R.R...", "...R.R...", "..RR.RR.."},
                 {{'R', robot}, {'S', screen}, {'e', ac}, {'m', ac}, {'a', cr}, {'|', robot}});
        c.rect(52, 129, 57, 130, mix(fg, bg, 0.3)); c.rect(53, 131, 56, 131, mix(fg, bg, 0.45));
        for (int n = 0; n < 5; n++) c.p(55 + n / 2, 128 - n, mix(fg, {250, 220, 140}, 0.5));
        c.rect(58, 122, 58, 124, mix(fg, {250, 220, 140}, 0.5));
        int ux = 212, uy = 118;                                   // someone under an umbrella with a lit rim
        for (int n = -7; n < 8; n++) {
            int h = int(5 * std::sqrt(std::max(0.0, 1 - (n / 7.5) * (n / 7.5))));
            for (int j = 0; j < h; j++) c.blend(ux + n, uy + 5 - j, fg, 0.18);
            c.p(ux + n, uy + 5 - h, mix(fg, ac, 0.4));
            if (pmod(n, 2) == 0) c.p(ux + n, uy + 5, ac);
        }
        c.rect(ux, uy + 1, ux, uy + 10, mix(fg, bg, 0.3));
        c.sprite(ux - 3, uy + 6, {"..hh...", ".hssh..", "..CC...", ".CCCCh.", ".CCCC..", ".CCCC..", "..L.L..", ".BB.BB."},
                 {{'h', mix(cr, bg, 0.2)}, {'s', {225, 190, 160}}, {'C', mix(ac, bg, 0.35)}, {'L', mix(fg, bg, 0.6)}, {'B', mix(cr, bg, 0.1)}});
        c.p(ux + 3, uy + 10, mix(ac, fg, 0.7));
        c.glow(ux + 3, uy + 10, ux + 3, uy + 10, ac, 1, 0.3);
        int dx = 262, dy = 80;                                    // the drone with a take-away
        c.sprite(dx, dy, {"RRR.....RRR", ".+.......+.", ".DDDDDDDDD.", "..DDDlDDD..", "...D...D...", ".....|.....", ".....|.....",
                          "...BBBBB...", "...BBxBB...", "...BBBBB..."},
                 {{'R', mix(fg, bg, 0.5)}, {'+', mix(fg, bg, 0.4)}, {'D', mix(bg, fg, 0.45)}, {'l', cr}, {'|', mix(fg, bg, 0.5)},
                  {'B', mix({210, 180, 140}, bg, 0.2)}, {'x', cr}});
        c.glow(dx + 5, dy + 3, dx + 5, dy + 3, cr, 1, 0.35);
        int kx = 232, ky = 14;                                    // the koi airship, its banner of lights
        for (int y = -5; y < 6; y++) {
            int hw = int(16 * std::sqrt(std::max(0.0, 1 - (y / 5.5) * (y / 5.5))));
            for (int x = -hw; x <= hw; x++) {
                bool patch = (x - 3) * (x - 3) / 30.0 + (y + 2) * (y + 2) / 9.0 < 1 || (x + 9) * (x + 9) / 12.0 + (y - 1) * (y - 1) / 6.0 < 1 ||
                             (x - 11) * (x - 11) / 8.0 + (y - 2) * (y - 2) / 5.0 < 1;
                c.p(kx + x, ky + y, patch ? cr : mix(fg, bg, 0.08));
            }
        }
        c.sprite(kx + 15, ky - 5, {"##..", "###.", ".###", "..##", ".###", "###.", "##.."}, {{'#', mix(cr, bg, 0.15)}});
        c.sprite(kx + 15, ky - 2, {".", ".", "#", "#", "#"}, {{'#', mix(cr, bg, 0.15)}});
        c.rect(kx - 2, ky - 7, kx + 4, ky - 6, mix(cr, bg, 0.15));
        c.p(kx - 12, ky - 1, bg); c.p(kx - 13, ky - 1, bg);
        c.rect(kx - 16, ky + 1, kx - 15, ky + 1, mix(fg, bg, 0.5));
        c.p(kx - 17, ky + 2, mix(fg, bg, 0.5));
        c.rect(kx - 8, ky + 7, kx + 8, ky + 10, mix(bg, fg, 0.18));
        for (int n = -7; n < 8; n += 2) c.p(kx + n, ky + 8 + pmod(fdiv(n, 2), 2), ac);
        c.glow(kx - 8, ky + 7, kx + 8, ky + 10, ac, 2, 0.15);
    }
    RGB rain = mix(bg, fg, 0.38);                                 // the rain, over everything
    for (int n = 0; n < 260; n++) {
        int x = int(rnd.randrange(-20, SW)), y = int(rnd.randrange(-6, SH));
        for (int j = 0; j < 4; j++) c.blend(x + j / 3, y + j, rain, 0.55);
    }
    for (int n = 0; n < 40; n++) {                                // splashes on the road
        int x = int(rnd.randrange(SW)), y = int(rnd.randrange(ROAD + 2, SH));
        c.blend(x - 1, y, fg, 0.3); c.blend(x + 1, y, fg, 0.3);
    }
    return c;
}

// ================================================================================================ STANDARD: the server room
inline Canvas servers(const Colours& k, bool quiet) {
    const RGB &bg = k.bg, &fg = k.fg, &ac = k.ac, &cr = k.cr;
    const int FLOOR = 140, VPX = 160, VPY = 98, NEAR_L = 112, NEAR_R = 208, TOPY = 34, FAR_L = 146, FAR_R = 174, FAR_T = 78, FAR_B = 118;
    PyRandom rnd(23);
    Canvas c(bg);
    auto lerp = [](double a, double b, double t) { return a + (b - a) * t; };
    const std::vector<int> heights = {2, 2, 3, 3, 4, 6};
    // a rack: servers of random heights with their lights; returns where a pulled cable leaves the dead one
    auto rack = [&](int x0, int y0, int x1, int y1, bool hot, int deadAt, std::pair<int, int>* end) {
        RGB frame = mix(bg, fg, 0.16);
        c.rect(x0, y0, x1, y1, frame);
        c.rect(x0 + 2, y0 + 3, x1 - 2, y1 - 1, mix(bg, {0, 0, 0}, 0.4));
        c.rect(x0, y0, x1, y0, mix(frame, fg, 0.2));
        c.rect(x0 + 3, y0 + 1, x0 + 9, y0 + 1, mix(bg, fg, 0.35));
        int y = y0 + 4;
        std::vector<std::pair<int, int>> slots;
        while (y < y1 - 3) {
            int h = rnd.choice(heights);
            if (y + h > y1 - 2) break;
            RGB face = mix(bg, fg, 0.20 + rnd.random() * 0.07);
            c.rect(x0 + 3, y, x1 - 3, y + h - 1, face);
            c.rect(x0 + 3, y, x1 - 3, y, mix(face, fg, 0.15));
            double kind = rnd.random();
            if (kind < 0.35 && h >= 3) {
                for (int bx = x0 + 4; bx < x1 - 8; bx += 3) c.rect(bx, y + 1, bx + 1, y + h - 2, mix(face, bg, 0.35));
            } else if (kind < 0.7) {
                for (int bx = x0 + 4; bx < x1 - 7; bx += 2) c.p(bx, y + h / 2, mix(face, bg, 0.5));
            }
            RGB led = rnd.random() < 0.75 ? ac : mix(fg, ac, 0.4);
            c.p(x1 - 5, y + h / 2, led);
            if (rnd.random() < 0.5) c.p(x1 - 7, y + h / 2, mix(led, bg, 0.3));
            slots.push_back({y, h});
            y += h + (rnd.random() < 0.3 ? 1 : 0);
        }
        if (hot)                                                  // warm air over a hard-working box
            for (int n = 0; n < 14; n++)
                for (int j = 0; j < 3; j++) {
                    int xx = x0 + 3 + n * (x1 - x0 - 6) / 14;
                    int yy = y0 - 2 - j * 2 + int(std::sin(n * 0.9 + j) * 1);
                    c.blend(xx, yy, cr, 0.22 - j * 0.06);
                }
        if (deadAt >= 0) {
            auto [sy, sh] = slots[deadAt];
            c.p(x1 - 5, sy + sh / 2, cr); c.p(x1 - 7, sy + sh / 2, cr);
            c.glow(x1 - 7, sy + sh / 2, x1 - 5, sy + sh / 2, cr, 2, 0.3);
            *end = {x1 - 9, sy + sh / 2};
            return true;
        }
        const std::vector<RGB> cables = {ac, mix(fg, bg, 0.3), mix(cr, bg, 0.2)};
        for (auto [sy, sh] : slots)                               // patch cables at the front of a few
            if (rnd.random() < 0.25) {
                RGB col = rnd.choice(cables);
                for (int n = 0; n < 5; n++) c.p(x0 + 5 + n * 2, sy + sh / 2 + (n >= 1 && n <= 3 ? 1 : 0), col);
            }
        return false;
    };

    RGB wall = mix(bg, fg, 0.05);                                 // the walls and ceiling
    c.rect(0, 0, SW - 1, FLOOR, wall);
    for (int x = 0; x < SW; x += 24) c.rect(x, 0, x, FLOOR, mix(wall, bg, 0.5));
    RGB ceil = mix(bg, fg, 0.03);                                 // the cold aisle running away in the middle
    for (int x = NEAR_L; x <= NEAR_R; x++)
        for (int y = 0; y <= FLOOR; y++) c.p(x, y, y < 80 ? ceil : mix(bg, fg, 0.06));
    RGB side = mix(bg, fg, 0.09);
    for (int x = NEAR_L; x <= FAR_L; x++) {
        double t = double(x - NEAR_L) / (FAR_L - NEAR_L);
        int top = int(lerp(TOPY, FAR_T, t)), bot = int(lerp(FLOOR, FAR_B, t));
        for (int xx : {x, NEAR_R - (x - NEAR_L)}) { c.rect(xx, top, xx, bot, side); c.p(xx, top, mix(side, fg, 0.15)); }
    }
    for (int n = 1; n < 9; n++) {                                 // where one rack ends and the next begins
        double t = 1 - 1 / (1 + n * 0.45);
        int x = int(lerp(NEAR_L, FAR_L, t));
        int top = int(lerp(TOPY, FAR_T, t)), bot = int(lerp(FLOOR, FAR_B, t));
        for (int xx : {x, NEAR_R - (x - NEAR_L)}) c.rect(xx, top, xx, bot, mix(side, bg, 0.45));
    }
    for (int n = 0; n < 9; n++) {                                 // their lights: a column in each rack
        double t = 1 - 1 / (1 + (n + 0.6) * 0.45);
        int x = int(lerp(NEAR_L, FAR_L, t));
        double top = lerp(TOPY, FAR_T, t), bot = lerp(FLOOR, FAR_B, t);
        int step = std::max(2, int(6 * (1 - t)));
        for (int y = int(top) + 3; y < int(bot) - 1; y += step)
            for (int xx : {x, NEAR_R - (x - NEAR_L)})
                if (rnd.random() < 0.7) c.p(xx, y, rnd.random() < 0.9 ? mix(ac, side, 0.3 + 0.45 * t) : mix(cr, side, 0.35));
    }
    c.rect(FAR_L + 1, FAR_T, FAR_R - 1, FAR_B, mix(bg, fg, 0.12));   // the door at the far end
    c.rect(FAR_L + 9, FAR_T + 6, FAR_R - 9, FAR_T + 16, mix(bg, ac, 0.22));
    c.rect(FAR_L + 1, FAR_T, FAR_R - 1, FAR_T, mix(bg, fg, 0.2));
    for (int n = 1; n < 3; n++) {                                 // the lights along the aisle's ceiling
        double t = 1 - 1 / (1 + n * 0.35);
        int y = int(lerp(6, FAR_T - 4, t)), hw = int(lerp(10, 2, t));
        c.rect(160 - hw, y, 160 + hw, y, mix(mix(fg, ac, 0.15), bg, 0.35));
    }
    for (int y = FAR_B; y <= FLOOR; y++) {                        // the aisle's floor tiles
        double t = double(FLOOR - y) / (FLOOR - FAR_B);
        double hw = lerp(NEAR_R - 160, FAR_R - 160, t);
        for (int x = int(160 - hw); x < int(160 + hw) + 1; x++) c.p(x, y, mix(bg, fg, (y % 4 && pmod(x - 160, 6)) ? 0.10 : 0.06));
    }
    RGB tray = mix(bg, fg, 0.22);                                 // the cable tray, its bundles hanging
    for (auto [x0, x1] : std::vector<std::pair<int, int>>{{0, NEAR_L}, {NEAR_R, SW - 1}}) {
        c.rect(x0, 11, x1, 11, tray); c.rect(x0, 15, x1, 15, tray);
        for (int x = x0; x <= x1; x += 4) c.rect(x, 11, x, 15, tray);
        for (auto& [x, col] : std::vector<std::pair<int, RGB>>{{x0 + 12, ac}, {x0 + 42, mix(fg, bg, 0.35)}, {x0 + 88, mix(cr, bg, 0.3)}})
            for (int j = 0; j < 3; j++) {
                RGB cc = mix(col, bg, 0.2 * j);
                for (int y = 16; y < TOPY; y++) {
                    double t = double(y - 16) / (TOPY - 16);
                    c.p(x + j + int(4 * t * t), y, cc);
                }
            }
    }
    for (auto [x0, x1] : std::vector<std::pair<int, int>>{{18, 92}, {228, 302}}) {   // tube lights
        c.rect(x0, 3, x1, 4, mix(fg, ac, 0.1));
        c.glow(x0, 3, x1, 4, fg, 3, 0.12);
        for (int y = 6; y < TOPY; y++)
            for (int x = x0 - (y - 6) / 2; x < x1 + (y - 6) / 2; x++) c.blend(x, y, fg, 0.04);
    }
    std::pair<int, int> end{0, 0};                                // the near racks
    bool pulled = false;
    int i = 0;
    for (int x0 = 2; x0 < NEAR_L - 20; x0 += 27, i++) rack(x0, TOPY, x0 + 25, FLOOR, i == 2, -1, &end);
    i = 0;
    for (int x0 = NEAR_R + 2; x0 < SW - 20; x0 += 27, i++)
        if (rack(x0, TOPY, x0 + 25, FLOOR, false, i == 1 && !quiet ? 9 : -1, &end)) pulled = true;
    RGB fl = mix(bg, fg, 0.10);                                   // the raised floor
    c.rect(0, FLOOR + 1, SW - 1, SH - 1, fl);
    for (int y = FLOOR + 1; y < SH; y++) {
        double d = double(y - VPY) / (SH - VPY);
        if (int(std::pow(double(y - FLOOR), 0.75) * 2) % 4 == 0) c.rect(0, y, SW - 1, y, mix(fl, bg, 0.35));
        for (int n = -9; n < 10; n++) {
            int x = int(VPX + n * 26 * d);
            c.p(x, y, mix(fl, bg, 0.35));
            if ((n == -5 || n == -2 || n == 3 || n == 6) && y % 2 == 0)   // perforated tiles
                for (int xx = int(VPX + n * 26 * d) + 2; xx < int(VPX + (n + 1) * 26 * d) - 1; xx += 2) c.p(xx, y, mix(fl, bg, 0.22));
        }
    }
    c.rect(0, FLOOR + 1, SW - 1, FLOOR + 1, mix(fl, fg, 0.12));
    int kx = 262, ky = 126;                                       // the crash cart, its old monitor
    RGB metal = mix(bg, fg, 0.3);
    c.rect(kx, ky + 10, kx + 22, ky + 11, metal); c.rect(kx, ky + 26, kx + 22, ky + 27, metal);
    c.rect(kx + 1, ky + 10, kx + 1, ky + 32, metal); c.rect(kx + 21, ky + 10, kx + 21, ky + 32, metal);
    for (int wx : {kx + 1, kx + 21}) c.rect(wx - 1, ky + 33, wx + 1, ky + 34, mix(bg, fg, 0.15));
    c.rect(kx + 3, ky - 4, kx + 17, ky + 9, mix(bg, fg, 0.38));
    c.rect(kx + 5, ky - 2, kx + 15, ky + 6, mix(bg, ac, 0.25));
    const int lens[3] = {9, 5, 7};
    for (int j = 0; j < 3; j++) c.rect(kx + 6, ky - 1 + j * 2, kx + 6 + lens[j], ky - 1 + j * 2, mix(ac, fg, 0.3));
    c.p(kx + 6 + 8, ky + 3, mix(ac, fg, 0.6));
    c.glow(kx + 5, ky - 2, kx + 15, ky + 6, ac, 2, 0.12);
    c.rect(kx + 3, ky + 20, kx + 19, ky + 22, mix(bg, fg, 0.25));

    if (!quiet) {
        RGB black{16, 16, 18}, white{238, 238, 232};
        c.sprite(58, TOPY - 11, {"..............B...B.", "..............BB.BB.", "....BBBBBBBB..BBBBB.", "..BBBBBBBBBBBBBBBBBB",
                                 ".BBBBBBBBBBBBBB-B-BB", "BBBBBBBBBBBBBBBBpBBB", "BBBBBBBBBBBWWWWWWBB.", "BBBBBBBBBBWWWWWWWB..",
                                 ".BBBBBBBBBBBBBBBBB..", "TTTTTTTTTTTTTTTT....", ".TT................."},
                 {{'B', black}, {'W', white}, {'-', {70, 70, 74}}, {'p', {220, 140, 150}}, {'T', black}});   // the cat, asleep
        RGB z = mix(fg, bg, 0.25);
        c.sprite(79, TOPY - 14, {"##", ".#", "##"}, {{'#', z}});
        c.sprite(83, TOPY - 18, {"###", "..#", ".#.", "###"}, {{'#', mix(z, bg, 0.25)}});
        int vx = 228, vy = 166;                                   // the vacuum, the cable it pulled out
        RGB body = mix(bg, fg, 0.42);
        c.sprite(vx - 2, vy - 3, {".....TTTTTTTT.....", "...DDDDDDDDDDDD...", ".DDDDDDDDlDDDDDDD.", "DDDDDDDDDDDDDDDDDD",
                                  "bbbbbbbbbbbbbbbbbb", ".kkkkkkkkkkkkkkkk.", "#.#..........#.#.."},
                 {{'T', mix(body, fg, 0.35)}, {'D', body}, {'l', ac}, {'b', mix(body, bg, 0.45)}, {'k', mix(bg, fg, 0.12)}, {'#', mix(fg, bg, 0.5)}});
        c.glow(vx + 7, vy - 1, vx + 7, vy - 1, ac, 1, 0.4);
        if (pulled) {
            auto [ex, ey] = end;
            RGB col = mix(ac, fg, 0.3);
            steps({{ex, ey}, {ex - 4, ey + 6}, {ex - 2, FLOOR + 4}, {vx + 16, vy - 2}, {vx + 13, vy + 2}}, [&](int x, int y) { c.p(x, y, col); });
            c.rect(vx + 13, vy + 2, vx + 14, vy + 3, mix(ac, bg, 0.3));
        }
        c.sprite(kx + 6, ky + 6 + 16, {"..YY..", ".YYeYo", "YYYY..", "YYYYY.", ".YYYY."},
                 {{'Y', {245, 205, 60}}, {'e', {20, 20, 20}}, {'o', {240, 130, 40}}});   // the rubber duck
    }
    return c;
}

// ================================================================================================ PORCELAIN: the tea house
inline Canvas teahouse(const Colours& k, bool quiet) {
    const RGB &bg = k.bg, &fg = k.fg, &ac = k.ac;
    const int FLOOR = 128, OPEN_L = 116, OPEN_R = 204;
    bool dark = bg[0] + bg[1] + bg[2] < 300;
    PyRandom rnd(31);
    Canvas c(bg);
    RGB paper = !dark ? mix(bg, WHITE, 0.45) : mix(bg, {245, 205, 150}, 0.30);
    RGB lattice = !dark ? mix(fg, bg, 0.55) : mix(bg, {110, 75, 45}, 0.6);
    RGB wood = !dark ? mix(bg, {140, 95, 58}, 0.55) : mix(bg, {120, 80, 50}, 0.5);
    RGB wood_dk = mix(wood, !dark ? fg : bg, 0.35);
    // the back wall: shoji panels, lit from behind
    c.rect(0, 0, SW - 1, FLOOR, paper);
    for (int x0 = 0; x0 < SW; x0 += 32) {
        if (OPEN_L <= x0 + 16 && x0 + 16 <= OPEN_R) continue;
        for (int x = x0; x < x0 + 32; x += 6) c.rect(x, 8, x, FLOOR, lattice);
        for (int y = 8; y < FLOOR; y += 9) c.rect(x0, y, x0 + 31, y, lattice);
        c.rect(x0, 8, x0 + 1, FLOOR, wood); c.rect(x0 + 30, 8, x0 + 31, FLOOR, wood);
    }
    if (dark)                                                     // lamplight warmer near the lanterns
        for (int y = 8; y < FLOOR; y++)
            for (int x = 0; x < SW; x++) {
                double d = std::min(std::sqrt(double((x - 60) * (x - 60) + (y - 20) * (y - 20))), std::sqrt(double((x - 260) * (x - 260) + (y - 20) * (y - 20))));
                if (d < 70) c.blend(x, y, {255, 200, 130}, 0.12 * (1 - d / 70));
            }
    // the open middle: the garden, quiet (the login sits here)
    RGB sky = !dark ? mix(bg, {200, 225, 240}, 0.35) : mix(bg, {30, 40, 70}, 0.6);
    for (int y = 8; y < FLOOR; y++)
        for (int x = OPEN_L; x <= OPEN_R; x++) {
            double t = double(y - 8) / (FLOOR - 8);
            c.p(x, y, mix(sky, mix(bg, {120, 150, 110}, !dark ? 0.3 : 0.15), pyround(t * 6) / 6.0 * 0.8));
        }
    if (dark) {
        c.disc(186, 26, 6, mix(fg, {255, 240, 210}, 0.5));
        for (int n = 0; n < 30; n++) {
            int x = int(rnd.randrange(OPEN_L, OPEN_R)), y = int(rnd.randrange(10, 60));
            c.p(x, y, mix(sky, fg, 0.5));
        }
    }
    RGB hill = !dark ? mix(bg, {110, 140, 100}, 0.35) : mix(bg, {40, 55, 50}, 0.7);
    for (int x = OPEN_L; x <= OPEN_R; x++) {
        int y0 = int(96 + 6 * std::sin(x * 0.05) + 3 * std::sin(x * 0.13));
        c.rect(x, y0, x, FLOOR, hill);
    }
    RGB bark = !dark ? mix(fg, bg, 0.35) : mix(bg, {70, 50, 40}, 0.7);
    std::vector<std::pair<int, int>> pts;
    for (int n = 0; n < 60; n++) {                                // a maple branch from the top right of the view
        int x = OPEN_R - n, y = 9 + int(n * 0.32 + 2 * std::sin(n * 0.12));
        c.p(x, y, bark); c.p(x, y + 1, bark);
        if (n < 30) c.p(x, y + 2, bark);
        pts.push_back({x, y});
    }
    for (auto [n, dy] : std::vector<std::pair<int, int>>{{14, 1}, {30, -1}, {44, 1}, {52, 1}}) {   // twigs
        auto [x, y] = pts[n];
        for (int j = 0; j < 6; j++) c.p(x - j / 2, y + dy * j, bark);
        pts.push_back({x - 3, y + dy * 6});
    }
    const Rows leaf = {".#.", "###", "#.#"};
    const std::pair<int, int> offs[4] = {{0, 2}, {-3, 3}, {3, 4}, {-1, 5}};
    const double shades[3] = {0.05, 0.2, 0.35};
    for (size_t j = 6, i = 0; j < pts.size(); j += 5, i++) {
        auto [x, y] = pts[j];
        for (size_t o = 0; o < 2 + i % 3; o++) {
            auto [dx, dy] = offs[o];
            c.sprite(x + dx - 1, y + dy, leaf, {{'#', mix(ac, bg, shades[pmod(int(i) + dx, 3)])}});
        }
    }
    for (int n = 0; n < 4; n++) c.p(130 + n * 17, 40 + n * 7, mix(ac, bg, 0.25));   // a few leaves falling
    c.rect(OPEN_L - 2, 8, OPEN_L, FLOOR, wood); c.rect(OPEN_R, 8, OPEN_R + 2, FLOOR, wood);
    // the beam, the lanterns
    c.rect(0, 0, SW - 1, 6, wood_dk);
    c.rect(0, 7, SW - 1, 7, wood);
    for (int lx : {60, 260}) {
        c.rect(lx, 7, lx, 11, wood_dk);
        RGB glow = dark ? mix(paper, {255, 220, 160}, 0.5) : mix(paper, WHITE, 0.6);
        c.rect(lx - 4, 12, lx + 4, 24, glow);
        for (int y : {14, 17, 20, 23}) c.rect(lx - 4, y, lx + 4, y, mix(glow, lattice, 0.4));
        c.rect(lx - 3, 11, lx + 3, 11, wood_dk); c.rect(lx - 3, 25, lx + 3, 25, wood_dk);
        if (dark) c.glow(lx - 4, 12, lx + 4, 24, {255, 210, 140}, 4, 0.25);
    }
    // the alcove: a scroll with a brush circle, a vase with a branch
    c.rect(10, 18, 34, 84, mix(paper, bg, 0.3));
    c.rect(12, 20, 32, 74, !dark ? mix(bg, WHITE, 0.7) : mix(paper, WHITE, 0.25));
    c.rect(11, 18, 33, 19, wood_dk); c.rect(11, 75, 33, 76, wood_dk);
    RGB brush = !dark ? fg : mix(fg, bg, 0.2);
    for (int a = 0; a < 330; a += 4) {                            // the circle, open at the top right
        int r = 7 + (60 < a && a < 200 ? 1 : 0);
        double x = 22 + r * std::cos(radians(a + 60)), y = 44 + r * std::sin(radians(a + 60));
        c.p(pyround(x), pyround(y), brush);
        if (90 < a && a < 250) c.p(pyround(x) + 1, pyround(y), brush);
    }
    c.p(28, 62, ac); c.p(29, 62, ac); c.p(28, 63, ac); c.p(29, 63, ac);           // its seal
    c.rect(4, 100, 40, 103, wood);
    c.rect(18, 88, 24, 99, mix(fg, bg, 0.35));
    c.rect(19, 87, 23, 87, mix(fg, bg, 0.2));
    for (int n = 0; n < 16; n++) c.p(21 + n / 2, 86 - n, wood_dk);
    for (auto [x, y] : std::vector<std::pair<int, int>>{{25, 80}, {28, 75}, {24, 74}, {29, 71}}) { c.p(x, y, ac); c.p(x + 1, y, mix(ac, bg, 0.3)); }
    // the tatami
    RGB mat = !dark ? mix(bg, {175, 170, 115}, 0.35) : mix(bg, {120, 110, 70}, 0.4);
    RGB edge = !dark ? mix(fg, bg, 0.55) : mix(bg, {60, 40, 30}, 0.5);
    c.rect(0, FLOOR, SW - 1, SH - 1, mat);
    c.rect(0, FLOOR, SW - 1, FLOOR + 1, wood);
    for (int y = FLOOR + 3; y < SH; y += 2) c.rect(0, y, SW - 1, y, mix(mat, bg, 0.12));
    for (auto [x0, y0, x1, y1] : std::vector<std::array<int, 4>>{{0, 130, 106, 156}, {106, 130, 214, 156}, {214, 130, 320, 156},
                                                                 {-40, 156, 70, 190}, {70, 156, 250, 190}, {250, 156, 360, 190}}) {
        c.frame(x0, y0, x1, y1, edge);
        c.rect(x0, y0, x1, y0 + 1, edge);
    }
    // the kettle on its brazier, steaming
    c.rect(6, 150, 28, 166, !dark ? mix(fg, bg, 0.45) : mix(bg, fg, 0.25));
    c.rect(6, 150, 28, 151, !dark ? mix(fg, bg, 0.3) : mix(bg, fg, 0.35));
    if (dark) c.rect(9, 152, 25, 153, mix(k.cr, ac, 0.4));
    c.rect(9, 140, 25, 149, !dark ? mix(fg, bg, 0.15) : mix(bg, fg, 0.45));
    c.rect(11, 138, 23, 139, !dark ? mix(fg, bg, 0.25) : mix(bg, fg, 0.55));
    c.rect(15, 136, 19, 137, !dark ? mix(fg, bg, 0.25) : mix(bg, fg, 0.55));
    c.rect(26, 142, 28, 143, !dark ? mix(fg, bg, 0.15) : mix(bg, fg, 0.45));
    for (int n = 0; n < 14; n++) {
        int sx = 29 + int(2 * std::sin(n * 0.7)) + n / 3, sy = 140 - n * 2;
        c.blend(sx, sy, WHITE, 0.55 - n * 0.03); c.blend(sx + 1, sy - 1, WHITE, 0.35 - n * 0.02);
    }
    // the tables, the tea things
    for (auto [x0, x1, top] : std::vector<std::array<int, 3>>{{36, 96, 140}, {226, 298, 142}}) {
        c.rect(x0, top, x1, top + 2, wood);
        c.rect(x0, top, x1, top, mix(wood, WHITE, 0.15));
        c.rect(x0 + 3, top + 3, x0 + 5, top + 14, wood_dk); c.rect(x1 - 5, top + 3, x1 - 3, top + 14, wood_dk);
    }
    RGB bowlInk = !dark ? mix(fg, bg, 0.25) : mix(fg, bg, 0.1);
    c.sprite(58, 135, {".BBBBB.", "BBBBBBB", ".BBBBB.", "..BBB.."}, {{'B', bowlInk}});
    c.rect(59, 135, 63, 135, {120, 170, 80});
    c.rect(78, 139, 92, 139, wood_dk);                            // sweets on a stick
    const RGB sweets[3] = {ac, WHITE, {130, 180, 90}};
    for (int n = 0; n < 3; n++) c.disc(81 + n * 4, 137, 1, mix(sweets[n], bg, 0.1));
    c.rect(240, 140, 252, 141, mix(fg, bg, 0.3));
    c.rect(242, 138, 250, 139, mix(WHITE, mix(bg, ac, 0.3), 0.3));
    c.rect(242, 138, 250, 138, mix(ac, bg, 0.1));
    RGB cup = !dark ? mix(ac, {60, 40, 30}, 0.35) : ac;          // the raku cup
    Pal cupPal = {{'C', cup}, {'H', mix(cup, WHITE, 0.4)}};
    for (auto& [x, y, col] : std::vector<std::tuple<int, int, RGB>>{{96, 150, mix(ac, bg, 0.25)}, {222, 152, mix(ac, bg, 0.45)}, {40, 150, mix(ac, bg, 0.45)}}) {
        c.rect(x - 9, y, x + 9, y + 4, col); c.rect(x - 9, y, x + 9, y, mix(col, WHITE, 0.2));   // cushions
    }
    if (quiet) {
        c.sprite(284, 136, {".CCCC.", "CCCCCC", "CHCCCC", "CCCCCC", ".CCCC."}, cupPal);
        return c;
    }
    RGB black{18, 18, 20}, white{240, 240, 236}, ginger{225, 140, 60}, ginger_dk{180, 95, 40}, grey{150, 150, 155}, grey_dk{110, 110, 116};
    RGB pink{230, 140, 150};
    const Rows sit = {"E........E..", "EE......EE..", "BEB....BEB..", "BBBBBBBBBB..", "BBeeBBeeBB..", "BBBBBBBBBB..", "BBBBnnBBBB..",
                      ".BBBBBBBB...", "..BBBBBB....", ".BBBWWBBB...", "BBBWWWWBBB..", "BBBWWWWBBB.T", "BBBWWWWBBBTT", "BBBBWWBBBBT.",
                      "BB.BBBB.BB.."};
    // the ginger cat whisking behind the left table (the table hides its lower half)
    c.sprite(64, 126, Rows(sit.begin(), sit.begin() + 13), {{'B', ginger}, {'E', ginger_dk}, {'W', {245, 220, 190}}, {'e', {40, 30, 20}}, {'n', pink}, {'T', ginger}});
    for (int y : {129, 132, 135}) { c.rect(64, y, 65, y, ginger_dk); c.rect(72, y, 73, y, ginger_dk); }
    c.rect(59, 134, 64, 135, ginger);
    c.sprite(58, 130, {"W", "W", "W", "W"}, {{'W', mix(wood, WHITE, 0.3)}});
    for (int n = 0; n < 3; n++) c.blend(56 + n, 133 - n * 2, WHITE, 0.6);
    c.rect(36, 140, 96, 142, wood); c.rect(36, 140, 96, 140, mix(wood, WHITE, 0.15));
    c.sprite(52, 135, {".BBBBB.", "BBBBBBB", ".BBBBB.", "..BBB.."}, {{'B', bowlInk}});
    c.rect(53, 135, 57, 135, {120, 170, 80});
    // the grey cat asleep on a cushion, curled
    c.sprite(86, 144, {"..............E.E.", "....BBBBBBBB..BBB.", "..BBBBBBBBBBBBB-BB", ".BBBEBBBEBBBBBBBnB", "BBBBBBBBBBBBBBBBB.",
                       "BBBBBBBBBBBBBBBB..", ".TTTTTTTTTTTT....."},
             {{'B', grey}, {'E', grey_dk}, {'-', {60, 60, 64}}, {'n', pink}, {'T', grey_dk}});
    c.sprite(104, 137, {"##.", ".#.", "##."}, {{'#', mix(fg, bg, 0.4)}});
    c.sprite(108, 133, {"###", "..#", ".#.", "###"}, {{'#', mix(fg, bg, 0.55)}});
    // the calico on her cushion, staring at the cup
    c.sprite(216, 137, sit, {{'B', white}, {'E', black}, {'W', white}, {'e', black}, {'n', pink}, {'T', ginger}});
    c.rect(222, 137, 225, 142, black); c.rect(217, 144, 219, 148, ginger); c.rect(223, 146, 225, 150, black);
    c.rect(218, 141, 219, 141, white); c.rect(222, 141, 223, 141, white);
    c.sprite(220, 128, {"#.#", "#.#", "#.#", "...", "#.#"}, {{'#', mix(fg, bg, 0.25)}});
    // the black cat with a white belly on the table's end, a paw out to where the cup was
    c.sprite(278, 133, {"...........E.E..", "...........BBBB.", "T..........BeBB.", "T..........BBBBn", "TT..BBBBBBBBBB..",
                        ".TBBBBBBBBBBBBPP", "..BBBWWWWWWBB...", "..BB......BB....", "..BB......BB...."},
             {{'B', black}, {'E', black}, {'W', white}, {'e', mix(ac, {240, 240, 120}, 0.5)}, {'n', pink}, {'T', black}, {'P', black}});
    // the cup in mid-air, turning, the tea leaving it
    c.sprite(298, 120, {"..CCC...", ".CCCCC..", "CHCCCCC.", "CCCCCCCC", ".CCCCCCC", "..CCCCC.", "...CCC.."}, cupPal);
    RGB tea = !dark ? RGB{120, 170, 80} : RGB{150, 190, 100};
    for (int n = 0; n < 9; n++) {
        int x = 305 + n, y = 120 - int(7 * std::sin(double(n) / 8 * PI)) + n / 2;
        c.p(x, y, tea);
        if (n % 3 == 1) c.p(x, y + 2, mix(tea, bg, 0.2));
    }
    for (auto [x, y] : std::vector<std::pair<int, int>>{{296, 114}, {306, 110}, {300, 112}}) {   // motion marks
        c.p(x, y, mix(fg, bg, 0.5)); c.p(x + 1, y - 1, mix(fg, bg, 0.5));
    }
    return c;
}

// ================================================================================================ SLAB: the workshop
inline Canvas workshop(const Colours& k, bool quiet) {
    const RGB &bg = k.bg, &fg = k.fg, &ac = k.ac, &cr = k.cr;
    const int FLOOR = 134;
    PyRandom rnd(53);
    Canvas c(bg);
    auto tone = [&](double t) { return mix(bg, fg, t); };
    // the wall: concrete slabs, their seams and form-tie holes
    c.rect(0, 0, SW - 1, FLOOR, tone(0.07));
    for (int y0 = 0; y0 < FLOOR; y0 += 30) {
        c.rect(0, y0, SW - 1, y0, tone(0.03));
        for (int x0 = (y0 / 30) % 2 == 0 ? 0 : -30; x0 < SW; x0 += 60) {
            c.rect(x0, y0, x0, y0 + 29, tone(0.03));
            for (auto [dx, dy] : std::vector<std::pair<int, int>>{{10, 8}, {50, 8}, {10, 22}, {50, 22}}) c.p(x0 + dx, y0 + dy, tone(0.02));
        }
    }
    for (int n = 0; n < 500; n++) {
        int x = int(rnd.randrange(SW)), y = int(rnd.randrange(FLOOR));
        c.p(x, y, tone(rnd.random() < 0.5 ? 0.09 : 0.05));
    }
    c.rect(118, 10, 202, 26, mix(bg, ac, 0.18));                  // a high strip window, the evening outside
    for (int x = 118; x < 203; x += 12) c.rect(x, 10, x, 26, tone(0.2));
    c.frame(117, 9, 203, 27, tone(0.22));
    for (int y = 28; y < FLOOR; y++) {
        int n = y - 28;
        for (int x = 118 + n / 2; x < 203 + n / 2; x++)
            if (BAYER[y % 4][x % 4] < 2) c.blend(x, y, ac, 0.1);
    }
    for (int lx : {60, 262}) {                                    // hanging lamps
        c.rect(lx, 0, lx, 14, tone(0.25));
        c.sprite(lx - 6, 15, {"...#####...", ".#########.", "###########"}, {{'#', tone(0.3)}});
        c.rect(lx - 3, 18, lx + 3, 18, mix(ac, WHITE, 0.5));
        for (int y = 19; y < FLOOR; y++) {
            int hw = (y - 19) / 2 + 4;
            for (int x = lx - hw; x <= lx + hw; x++) c.blend(x, y, mix(ac, WHITE, 0.6), 0.05);
        }
    }
    // the pegboard with its tools, the workbench below
    c.rect(6, 34, 100, 96, tone(0.15));
    for (int y = 36; y < 96; y += 4)
        for (int x = 8; x < 100; x += 4) c.p(x, y, tone(0.08));
    c.frame(6, 34, 100, 96, tone(0.25));
    RGB tool = tone(0.5);
    c.sprite(12, 40, {"###", "###", ".#.", ".#.", ".#.", ".#.", ".#.", ".#."}, {{'#', tool}});
    c.sprite(22, 40, {"#.#", "#.#", "###", ".#.", ".#.", ".#.", ".#.", ".#.", ".#.", ".#."}, {{'#', tool}});
    c.sprite(32, 40, {".#.", ".#.", ".#.", ".#.", "###", "###", "###", "###"}, {{'#', tool}});
    c.rect(33, 44, 33, 47, ac);
    c.sprite(42, 40, {"#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#"}, {{'#', tool}});
    c.sprite(54, 40, {".###.", "#...#", "#...#", ".###."}, {{'#', ac}});
    c.rect(66, 40, 94, 42, tool); c.rect(70, 43, 70, 46, tool); c.rect(90, 43, 90, 46, tool);
    c.p(80, 41, ac);
    const RGB spools[4] = {ac, cr, tool, mix(ac, fg, 0.4)};
    for (int n = 0; n < 4; n++) { c.disc(16 + n * 12, 70, 4, spools[n]); c.disc(16 + n * 12, 70, 1, tone(0.15)); }
    c.rect(60, 62, 96, 64, tone(0.3));
    const std::vector<RGB> tins = {tone(0.35), mix(ac, bg, 0.3), tone(0.25)};
    for (int n = 0; n < 5; n++) c.rect(62 + n * 7, 56, 66 + n * 7, 61, rnd.choice(tins));
    c.rect(2, 108, 108, 111, mix(tone(0.32), {120, 90, 60}, 0.3));
    c.rect(2, 108, 108, 108, mix(tone(0.45), {140, 110, 70}, 0.3));
    c.rect(6, 112, 9, FLOOR - 1, tone(0.25)); c.rect(100, 112, 103, FLOOR - 1, tone(0.25));
    c.rect(10, 120, 98, 121, tone(0.2));
    c.sprite(16, 100, {".###.", "#####", "#####", "#...#", "#####"}, {{'#', tone(0.35)}});   // a vice
    c.rect(18, 105, 18, 107, tone(0.45));
    for (int n = 0; n < 4; n++) c.p(30 + n * 3, 107, tone(0.55));
    // the floor: poured concrete, a yellow-black edge line, oil stains
    RGB fl = tone(0.13);
    c.rect(0, FLOOR, SW - 1, SH - 1, fl);
    c.rect(0, FLOOR, SW - 1, FLOOR, tone(0.2));
    for (int x = 0; x < SW; x++) {
        RGB stripe = (x / 5) % 2 == 0 ? RGB{230, 190, 40} : tone(0.05);
        c.p(x, FLOOR + 3, stripe); c.p(x, FLOOR + 4, stripe);
    }
    for (int y = FLOOR + 6; y < SH; y++)
        for (int x = 0; x < SW; x++)
            if (BAYER[y % 4][x % 4] == 0 && (x * 7 + y * 3) % 5 == 0) c.p(x, y, tone(0.17));
    for (auto [cx, cy, r] : std::vector<std::array<int, 3>>{{150, 162, 9}, {190, 170, 5}, {60, 168, 6}})
        for (int y = cy - r / 2; y <= cy + r / 2; y++)
            for (int x = cx - r; x <= cx + r; x++) {
                double a = double(x - cx) / r, b = (y - cy) / (r / 2.0);
                if (a * a + b * b <= 1) c.p(x, y, mix(fl, bg, 0.45));
            }
    c.disc(146, 160, 1, mix(fl, ac, 0.3));
    // the coffee machine on a cart, steaming
    int mx = 240, my = 102;
    c.rect(mx - 6, 128, mx + 30, 130, tone(0.3));
    c.rect(mx - 4, 131, mx - 2, 150, tone(0.22)); c.rect(mx + 26, 131, mx + 28, 150, tone(0.22));
    c.rect(mx - 4, 142, mx + 28, 143, tone(0.22));
    c.rect(mx - 6, 151, mx + 30, 151, mix(tone(0.13), bg, 0.4));
    c.rect(mx, my, mx + 24, 127, tone(0.38));
    c.rect(mx, my, mx + 24, my + 1, tone(0.5));
    c.rect(mx + 3, my + 4, mx + 12, my + 9, tone(0.2));
    c.disc(mx + 7, my + 6, 2, mix(WHITE, fg, 0.3)); c.p(mx + 8, my + 5, cr);
    c.rect(mx + 16, my + 4, mx + 21, my + 5, ac); c.rect(mx + 16, my + 7, mx + 21, my + 8, tone(0.25));
    c.rect(mx + 6, my + 14, mx + 18, my + 15, tone(0.25));
    c.rect(mx + 11, my + 16, mx + 13, my + 17, tone(0.25));
    c.rect(mx + 4, 125, mx + 20, 126, tone(0.25));
    for (int n = 0; n < 10; n++) {
        int sx = mx + 22 + int(2 * std::sin(n * 0.8)) + n / 3, sy = my - 2 - n * 2;
        c.blend(sx, sy, WHITE, 0.45 - n * 0.03);
    }
    for (auto [x0, y0] : std::vector<std::pair<int, int>>{{282, 112}, {300, 112}, {290, 92}}) {   // crates
        c.rect(x0, y0, x0 + 17, y0 + 20, mix(tone(0.25), {130, 100, 60}, 0.35));
        c.frame(x0, y0, x0 + 17, y0 + 20, mix(tone(0.15), {90, 70, 40}, 0.3));
        for (int n = 1; n < 4; n++) c.rect(x0, y0 + n * 5, x0 + 17, y0 + n * 5, mix(tone(0.15), {90, 70, 40}, 0.3));
    }
    if (quiet) {
        c.sprite(mx + 9, 121, {"####", "#..#", "####", ".##."}, {{'#', tone(0.6)}});   // a mug left under the spout
        return c;
    }
    RGB metal = tone(0.48), metal_dk = tone(0.32), metal_lt = tone(0.65);
    RGB line = mix(bg, {0, 0, 0}, 0.3);
    const RGB& eye = ac;
    auto part = [&](int x0, int y0, int x1, int y1, const RGB& col) {    // a plate of a robot, outlined so it reads
        c.rect(x0 - 1, y0 - 1, x1 + 1, y1 + 1, line);
        c.rect(x0, y0, x1, y1, col);
        c.rect(x0, y0, x1, y0, mix(col, WHITE, 0.25));
    };
    auto limb = [&](const std::vector<std::pair<int, int>>& pts, const RGB& col, int wdt = 2) {
        steps(pts, [&](int x, int y) { c.rect(x - 1, y - 1, x + wdt, y + wdt, line); });
        steps(pts, [&](int x, int y) { c.rect(x, y, x + wdt - 1, y + wdt - 1, col); });
    };
    c.rect(34, 169, 96, 169, mix(fl, bg, 0.4)); c.rect(208, 151, 236, 151, mix(fl, bg, 0.4));   // shadows
    // the tall one, oiling the short one's knee from a can
    RGB T = metal_lt, Td = metal;
    limb({{42, 155}, {42, 168}}, Td, 3); limb({{49, 155}, {50, 168}}, Td, 3);
    c.rect(40, 167, 45, 168, metal_dk); c.rect(48, 167, 53, 168, metal_dk);
    part(38, 140, 54, 155, T);
    c.rect(41, 144, 46, 148, metal_dk); c.p(43, 146, cr); c.p(45, 146, ac);
    limb({{46, 136}, {46, 139}}, Td);
    part(40, 126, 54, 135, T);
    c.rect(44, 129, 45, 130, eye); c.rect(50, 129, 51, 130, eye);
    c.rect(43, 133, 51, 133, metal_dk);
    limb({{47, 120}, {47, 125}}, metal_dk, 1); c.rect(46, 118, 48, 119, cr);
    limb({{38, 143}, {34, 150}, {36, 156}}, Td);
    limb({{54, 143}, {60, 150}, {63, 152}}, Td);
    part(62, 150, 67, 156, mix(ac, bg, 0.25));                    // the oil can
    limb({{67, 152}, {71, 155}}, metal_dk, 1);
    c.p(72, 157, {230, 190, 60}); c.p(73, 160, {230, 190, 60});
    // the short one on an upturned bucket, a knee out, a mug, pleased
    c.rect(80, 156, 94, 168, mix(ac, bg, 0.55)); c.frame(80, 156, 94, 168, line);
    c.rect(81, 159, 93, 159, mix(ac, bg, 0.35));
    RGB S = mix(metal, ac, 0.22), Sd = mix(metal_dk, ac, 0.2);
    part(80, 142, 94, 155, S);
    c.rect(84, 146, 90, 149, Sd); c.p(86, 147, ac);
    limb({{81, 154}, {74, 157}, {73, 167}}, Sd, 3);
    c.rect(71, 167, 76, 168, metal_dk);
    limb({{90, 156}, {91, 167}}, Sd, 3); c.rect(89, 167, 94, 168, metal_dk);
    part(80, 131, 94, 140, S);
    c.sprite(83, 134, {".#....#.", "#.#..#.#"}, {{'#', eye}});
    c.rect(85, 138, 89, 138, metal_dk);
    limb({{94, 145}, {99, 141}}, Sd);
    c.sprite(98, 136, {"####", "#..#", "####", ".##."}, {{'#', mix(WHITE, fg, 0.3)}});
    for (int n = 0; n < 4; n++) c.blend(99 + (n % 2), 134 - n * 2, WHITE, 0.4);
    // the third at the coffee machine, its mug under the spout
    RGB K = mix(metal_lt, cr, 0.12), Kd = mix(metal, cr, 0.12);
    limb({{219, 138}, {219, 150}}, Kd, 3); limb({{226, 138}, {227, 150}}, Kd, 3);
    c.rect(217, 149, 222, 150, metal_dk); c.rect(225, 149, 230, 150, metal_dk);
    part(215, 124, 231, 138, K);
    c.rect(218, 128, 223, 131, metal_dk); c.p(220, 129, ac);
    part(217, 111, 231, 120, K);
    c.rect(226, 114, 227, 115, eye); c.rect(229, 114, 230, 115, eye);
    c.rect(221, 118, 229, 118, metal_dk);
    limb({{222, 106}, {222, 110}}, metal_dk, 1); c.rect(221, 104, 223, 105, ac);
    limb({{231, 127}, {238, 125}, {246, 124}}, Kd);
    c.sprite(mx + 9, 121, {"####", "#..#", "####", ".##."}, {{'#', mix(WHITE, fg, 0.3)}});
    c.rect(mx + 11, 119, mx + 11, 120, {110, 70, 40});
    c.sprite(212, 99, {".#.", "#.#", "..#", ".#.", "...", ".#."}, {{'#', tone(0.55)}});   // ? (it has waited a while)
    // the small one asleep on the bench, plugged in to charge
    c.sprite(44, 100, {".RRRRRR...", "RR-RR-RR..", "RRRRRRRR..", "PPPPPPPPP.", "PPPPPPPPPP", ".P..P..P.."},
             {{'R', mix(metal_lt, ac, 0.35)}, {'-', metal_dk}, {'P', mix(metal, ac, 0.3)}});
    for (int n = 0; n < 14; n++) c.p(54 + n, 106 - n / 4, tone(0.4));
    c.rect(68, 101, 70, 103, tone(0.4)); c.p(69, 100, ac);
    c.sprite(42, 93, {"###", "..#", ".#.", "###"}, {{'#', tone(0.45)}});
    c.sprite(36, 89, {"##", ".#", "##"}, {{'#', tone(0.35)}});
    c.rect(46, 99, 51, 99, mix(ac, bg, 0.2)); c.rect(46, 99, 49, 99, ac);
    // the cat in the crate of spare parts
    RGB black{16, 16, 18}, white{240, 240, 236};
    c.sprite(292, 84, {"B.....B.", "BB...BB.", "BBBBBBB.", "BeBBBeB.", "BBBpBBB.", ".BWWWB..", "BBWWWBB."},
             {{'B', black}, {'W', white}, {'e', mix(ac, {240, 240, 120}, 0.5)}, {'p', {230, 140, 150}}});
    c.rect(290, 91, 307, 92, mix(tone(0.25), {130, 100, 60}, 0.35));
    c.frame(290, 91, 307, 92, mix(tone(0.15), {90, 70, 40}, 0.3));
    c.sprite(300, 86, {"#.#", ".#.", "#.#"}, {{'#', tone(0.55)}});
    c.p(296, 89, tone(0.6));
    return c;
}

// ================================================================================================ every preset's two pictures
// ================================================================================================ ATTACHE: the office
// An office after hours: a matte black business laptop open on the desk under a lamp, its one red pointing stick and its
// blue Enter key; blinds and the city at night; the clock at a minute to twelve. The playful one: the tabby has taken
// the chair's place on the folders and works the keyboard, its chart going up. No maker's name or mark anywhere.
inline Canvas attache(bool quiet) {
    const RGB bg = hx("#0e0e0f"), s1 = hx("#151516"), s2 = hx("#1b1b1d"), s3 = hx("#242427"), ink = hx("#dcdcd6"),
              red = hx("#d6261e"), blue = hx("#2f6fd6");
    auto g = [&](double t) { return mix(bg, ink, t); };
    const int FLOOR = 140;
    PyRandom rnd(87);
    Canvas c(bg);
    // the wall, the skirting, the carpet tiles
    for (int y = 0; y < FLOOR - 3; y++)
        for (int x = 0; x < SW; x++) {
            double band = double(y) / FLOOR + (BAYER[y % 4][x % 4] / 16.0 - 0.5) * 0.1;
            c.p(x, y, mix(bg, s2, pyround(band * 4) / 4.0));
        }
    c.rect(0, FLOOR - 3, SW - 1, FLOOR, s3);
    c.rect(0, FLOOR - 3, SW - 1, FLOOR - 3, g(0.22));
    for (int y = FLOOR + 1; y < SH; y++)
        for (int x = 0; x < SW; x++) {
            int row = (y - FLOOR - 1) / 8, col = (x + (row % 2) * 8) / 16;
            c.p(x, y, (row + col) % 2 ? bg : mix(bg, s1, 0.7));
        }
    // the window on the left: the city at night, the blinds two-thirds down
    int wx0 = 14, wx1 = 106, wy0 = 14, wy1 = 100;
    c.rect(wx0 - 3, wy0 - 3, wx1 + 3, wy1 + 3, s3);
    c.frame(wx0 - 3, wy0 - 3, wx1 + 3, wy1 + 3, g(0.28));
    for (int y = wy0; y <= wy1; y++)
        for (int x = wx0; x <= wx1; x++) {
            double band = double(y - wy0) / (wy1 - wy0) + (BAYER[y % 4][x % 4] / 16.0 - 0.5) * 0.15;
            c.p(x, y, mix(hx("#08090d"), hx("#161b29"), pyround(band * 5) / 5.0));
        }
    for (int x = wx0; x <= wx1;) {
        int w = int(rnd.randrange(7, 17)), top = int(rnd.randrange(wy0 + 22, wy0 + 64));
        RGB tc = rnd.random() < 0.5 ? hx("#0b0c10") : hx("#101218");
        c.rect(x, top, std::min(x + w - 1, wx1), wy1, tc);
        for (int yy = top + 3; yy < wy1 - 1; yy += 4)
            for (int xx = x + 2; xx < x + w - 2 && xx < wx1; xx += 3) {
                double r = rnd.random();
                if (r < 0.16) c.p(xx, yy, mix(tc, ink, 0.4));
                else if (r < 0.2) c.p(xx, yy, mix(tc, blue, 0.75));
            }
        x += w + 1;
    }
    c.rect(60, wy0, 61, wy1, s3);                                 // the mullion
    int blindsEnd = 70;
    c.rect(wx0, wy0, wx1, wy0 + 5, s3);                           // the blinds' head
    c.rect(wx0, wy0 + 5, wx1, wy0 + 5, g(0.3));
    for (int y = wy0 + 6; y < blindsEnd; y++) {
        int k = (y - wy0 - 6) % 4;
        if (k == 0) c.rect(wx0, y, wx1, y, g(0.25));
        else if (k == 1) c.rect(wx0, y, wx1, y, s3);
    }
    c.rect(wx0, blindsEnd, wx1, blindsEnd + 1, g(0.3));           // the bottom rail, the cord
    c.rect(wx0, blindsEnd + 2, wx1, blindsEnd + 2, bg);
    c.rect(wx1 - 5, wy0 + 6, wx1 - 5, 86, g(0.35));
    c.rect(wx1 - 6, 87, wx1 - 4, 89, g(0.45));
    c.rect(wx0 - 6, wy1 + 4, wx1 + 6, wy1 + 6, s3);              // the sill
    c.rect(wx0 - 6, wy1 + 4, wx1 + 6, wy1 + 4, g(0.3));
    // the credenza under it: a plant, a tray of papers
    c.rect(10, 112, 110, FLOOR - 4, s2);
    c.frame(10, 112, 110, FLOOR - 4, g(0.2));
    c.rect(10, 112, 110, 112, g(0.32));
    c.rect(60, 114, 60, FLOOR - 6, bg);
    c.rect(55, 122, 56, 126, g(0.4)); c.rect(64, 122, 65, 126, g(0.4));
    RGB leaf = hx("#27302a"), leafLit = hx("#3a463d");
    for (auto [dx, top] : std::vector<std::pair<int, int>>{{-4, 86}, {-1, 80}, {2, 84}, {5, 90}, {-6, 93}}) {
        steps({{27, 104}, {27 + dx, top}}, [&](int x, int y) { c.p(x, y, leaf); c.p(x + 1, y, leafLit); });
    }
    c.rect(21, 102, 34, 111, s3); c.frame(21, 102, 34, 111, g(0.3)); c.rect(21, 102, 34, 102, g(0.4));
    c.rect(72, 108, 98, 111, s3); c.frame(72, 108, 98, 111, g(0.3));
    for (int n = 0; n < 3; n++) c.rect(74 + n, 106 - n, 95 + n, 106 - n, g(0.6 + n * 0.08));
    // the clock over everything: a minute to twelve
    c.disc(160, 22, 10, s3);
    c.disc(160, 22, 8, s1);
    for (auto [tx, ty] : std::vector<std::pair<int, int>>{{160, 15}, {167, 22}, {160, 29}, {153, 22}}) c.p(tx, ty, g(0.5));
    steps({{160, 22}, {160, 17}}, [&](int x, int y) { c.p(x, y, g(0.8)); });
    steps({{160, 22}, {158, 15}}, [&](int x, int y) { c.p(x, y, g(0.8)); });
    c.p(160, 22, ink);
    // the desk on the right: the top seen from a little above, a pedestal of drawers, a panel at the left end
    int dx0 = 192, dx1 = 318, dtop = 112, dfront = 128;
    c.rect(dx0, dtop, dx1, dfront - 1, s3);
    c.rect(dx0, dtop, dx1, dtop, g(0.2));
    c.rect(dx0, dfront, dx1, dfront + 3, s2);
    c.rect(dx0, dfront, dx1, dfront, g(0.32));
    for (int y = dfront + 4; y < 172; y++)
        for (int x = dx0 + 6; x < 278; x++) c.blend(x, y, {0, 0, 0}, 0.45);
    c.rect(dx0 + 2, dfront + 4, dx0 + 6, 171, s2); c.rect(dx0 + 2, dfront + 4, dx0 + 2, 171, g(0.2));
    c.rect(278, dfront + 4, 314, 171, s2); c.frame(278, dfront + 4, 314, 171, g(0.18));
    for (int y : {144, 157}) c.rect(279, y, 313, y, bg);
    for (int y : {138, 150, 163}) c.rect(292, y, 300, y, g(0.38));
    // the waste-paper basket
    for (int y = 152; y <= 171; y++) {
        int inset = (171 - y) / 6;
        int xa = 206 - inset, xb = 222 + inset;
        c.rect(xa, y, xb, y, s2);
        c.p(xa, y, g(0.25)); c.p(xb, y, g(0.25));
        if (y % 3 == 0) for (int x = xa + 2; x < xb; x += 3) c.p(x, y, s3);
    }
    c.rect(203, 152, 225, 152, g(0.3));
    // the folders at the left of the desk
    const std::vector<RGB> folders = {g(0.16), mix(bg, blue, 0.32), g(0.26)};
    for (int n = 0; n < 3; n++) {
        int y = 113 - n * 3;
        c.rect(198 + n, y - 2, 218 - n, y, folders[size_t(n)]);
        c.rect(198 + n, y - 2, 218 - n, y - 2, mix(folders[size_t(n)], ink, 0.25));
        c.rect(213 - n, y - 3, 216 - n, y - 3, folders[size_t(n)]);   // the tab
    }
    // the laptop: matte black, square edges, the lid up, the deck in perspective
    RGB matte = hx("#121213"), deck = hx("#161617"), key = hx("#303034");
    int lx0 = 224, lx1 = 276, ly0 = 78, ly1 = 113;
    c.rect(lx0, ly0, lx1, ly1, matte);
    c.rect(lx0, ly0, lx1, ly0, g(0.16)); c.rect(lx0, ly0, lx0, ly1, g(0.12)); c.rect(lx1, ly0, lx1, ly1, bg);
    int sx0 = 228, sx1 = 272, sy0 = 82, sy1 = 109;
    RGB screen = quiet ? hx("#0a0b0d") : mix(bg, blue, 0.22);
    c.rect(sx0, sy0, sx1, sy1, screen);
    c.frame(sx0 - 1, sy0 - 1, sx1 + 1, sy1 + 1, bg);
    c.rect(lx0 + 22, ly1 - 2, lx0 + 30, ly1 - 2, g(0.1));          // a blank badge where a name would be: none
    if (quiet) {
        for (int n = 0; n < 14; n++) c.blend(sx0 + 6 + n, sy0 + 2 + n * 2, ink, 0.06);   // the dark glass, a reflection
        for (int n = 0; n < 10; n++) c.blend(sx0 + 12 + n, sy0 + 2 + n * 2, ink, 0.04);
        c.p(lx1 - 4, ly1 - 2, g(0.55));                             // asleep: one pale light
    } else {
        c.rect(sx0, sy0, sx1, sy0 + 2, mix(screen, ink, 0.3));      // a title bar, then the spreadsheet
        for (int y = sy0 + 6; y < sy1; y += 4) c.rect(sx0 + 1, y, sx0 + 26, y, mix(screen, ink, 0.12));
        for (int x = sx0 + 1; x < sx0 + 27; x += 9) c.rect(x, sy0 + 3, x, sy1 - 1, mix(screen, ink, 0.12));
        for (int y = sy0 + 8; y < sy1 - 1; y += 4)
            for (int x0 = sx0 + 3; x0 < sx0 + 26; x0 += 9) c.rect(x0, y, x0 + int(rnd.randrange(2, 6)), y, mix(screen, ink, 0.5));
        c.rect(sx0 + 1, sy0 + 15, sx0 + 26, sy0 + 17, mix(screen, blue, 0.7));   // the row it is on
        int bars[5] = {6, 10, 9, 15, 24};
        for (int n = 0; n < 5; n++) c.rect(sx0 + 31 + n * 3, sy1 - 3 - bars[n], sx0 + 32 + n * 3, sy1 - 3, n == 4 ? mix(blue, ink, 0.35) : blue);
        c.rect(sx0 + 29, sy1 - 2, sx1 - 1, sy1 - 2, mix(screen, ink, 0.4));
        c.sprite(sx0 + 34, sy0 + 5, {".##.#", "#####", ".##.#"}, {{'#', mix(screen, ink, 0.8)}});   // a fish over the top bar
        c.glow(sx0, sy0, sx1, sy1, blue, 4, 0.1);
    }
    c.rect(lx0, ly1 + 1, lx1, ly1 + 1, bg);                         // the hinge
    for (int y = 115; y <= 124; y++) {
        double t = (y - 115) / 9.0;
        int xl = pyround(lx0 - 6 * t), xr = pyround(lx1 + 6 * t);
        c.rect(xl, y, xr, y, deck);
        c.p(xl, y, g(0.14)); c.p(xr, y, bg);
        if (y == 116 || y == 118 || y == 120)
            for (int x = xl + 3; x <= xr - 3; x++) if ((x - xl) % 3 != 2) c.p(x, y, key);
        if (y == 122) c.rect(240, y, 260, y, key);                  // the space bar
        if (y == 124) {                                             // the three buttons under the space bar
            c.rect(240, 123, 246, 123, key); c.rect(248, 123, 252, 123, key); c.rect(254, 123, 260, 123, key);
        }
    }
    c.rect(219, 125, 281, 126, hx("#0b0b0c"));
    c.rect(219, 125, 281, 125, g(0.18));
    c.rect(lx1 - 1, 116, lx1 + 1, 118, blue);                       // the blue Enter key
    c.rect(lx1 - 3, 116, lx1 - 2, 116, blue);
    c.p(250, 119, red);                                             // the one red dot
    // the lamp at the right: base, arm, shade, its light down over the laptop
    c.rect(296, 121, 308, 124, s3); c.rect(296, 121, 308, 121, g(0.32));
    for (int y = 84; y < dfront; y++) {                           // the light first: a soft cone, a pool on the desk
        double t = (y - 84) / double(dfront - 84);
        int xa = pyround(283 - t * 50), xb = pyround(292 + t * 8);
        for (int x = xa; x <= xb; x++) c.blend(x, y, ink, y >= dtop ? 0.11 : 0.07 - 0.03 * t);
    }
    steps({{302, 121}, {308, 95}, {294, 80}}, [&](int x, int y) { c.p(x, y, g(0.4)); c.p(x + 1, y, g(0.22)); });
    c.disc(308, 95, 1, g(0.5));
    c.sprite(280, 75, {".....######.", "...########.", ".##########.", "###########.", "##########.."}, {{'#', s3}});
    c.sprite(280, 75, {".....######.", "...##.......", ".##.........", "#..........."}, {{'#', g(0.42)}});
    c.rect(281, 80, 290, 80, ink);
    c.rect(282, 81, 289, 81, mix(ink, s3, 0.4));
    // a mug under the lamp
    c.rect(284, 104, 289, 111, g(0.55)); c.frame(284, 104, 289, 111, g(0.3));
    c.rect(285, 104, 288, 104, hx("#2a221c"));
    c.frame(290, 106, 291, 109, g(0.5));
    if (quiet) return c;
    // the playful one: steam off the mug, the tabby on the folders working the keyboard, paper that missed the basket
    for (int n = 0; n < 9; n++) c.p(286 + pyround(std::sin(n * 0.9)), 102 - n, g(n % 2 ? 0.3 : 0.4));
    RGB fur = g(0.42), stripe = g(0.27), white = g(0.88), eye = mix(blue, ink, 0.5);
    steps({{207, 122}, {200, 124}, {197, 128}, {197, 136}, {200, 141}}, [&](int x, int y) {   // its tail over the edge
        c.p(x, y, (y / 3) % 2 ? fur : stripe); c.p(x + 1, y, fur);
    });
    c.sprite(205, 105, {"..G.......G...", "..GG.....GG...", "..GGG...GGG...", "..GGGGGGGGG...", ".GGSGGSGGSGG..", ".GGeeGGGeeGG..",
                        ".GGekGGGekGG..", ".GGGGGwwGGGG..", "..GGGWWWWGG...", "...GGWWWWG....", "..GGGWWWWGG...", ".GGGWWWWWWGG..",
                        ".GGSWWWWWWSGG.", "GGGGWWWWWWGGG.", "GGSGGWWWWGGSGG", "GGGGGGGGGGGGGG", "GSGGGGGGGGGGSG", "GGGGGGGGGGGGGG",
                        ".WW.WW...WW..."},
             {{'G', fur}, {'S', stripe}, {'W', white}, {'w', white}, {'e', eye}, {'k', bg}});
    steps({{216, 117}, {221, 117}, {226, 118}}, [&](int x, int y) { c.p(x, y, fur); c.p(x, y + 1, stripe); });
    c.rect(226, 117, 228, 118, white);                              // its paw on the keys
    for (auto [bx, by] : std::vector<std::pair<int, int>>{{210, 150}, {216, 149}, {234, 168}, {246, 173}}) {
        c.disc(bx, by, 2, g(0.72)); c.p(bx + 1, by + 1, g(0.5)); c.p(bx - 1, by, g(0.85));
    }
    return c;
}

// ================================================================================================ BENTO: the train
// ATTACHE in titanium grey: a later model on a train's table at dusk, its amber charging light the one accent; the land
// going by in the windows, a seat back with its tray. The playful one: the tabby on the table watching a bird keep pace
// with the train, a map on the screen. The quiet one: the carriage empty, the laptop asleep and charging.
inline Canvas bento(bool quiet) {
    const RGB bg = hx("#1f2124"), s1 = hx("#26282c"), s2 = hx("#2d3034"), s3 = hx("#34373c"), ink = hx("#e4e6e8"),
              amber = hx("#e0a030"), red = hx("#d6261e"), blue = hx("#2f6fd6");
    auto g = [&](double t) { return mix(bg, ink, t); };
    PyRandom rnd(23);
    Canvas c(bg);
    for (int y = 0; y < SH; y++)                                  // the carriage wall: panels
        for (int x = 0; x < SW; x++) c.p(x, y, (x % 40 == 0) ? s1 : bg);
    // the land going by: one view across both windows
    auto view = [&](int x, int y) -> RGB {
        int horizon = 66;
        RGB sky = mix(hx("#1a1d25"), hx("#3b4150"), std::min(1.0, (y - 18) / 46.0));
        if (y > 52 && y <= horizon) sky = mix(sky, amber, (y - 52) / 14.0 * 0.35);
        int hill = horizon - int(6 + 4 * std::sin(x * 0.045) + 3 * std::sin(x * 0.13 + 1));
        if (y >= hill && y < horizon + 4) return hx("#24262c");
        if (y >= horizon + 4) return y % 5 == 0 && (x + y * 7) % 11 < 6 ? hx("#26282d") : hx("#1b1d21");
        return sky;
    };
    auto pane = [&](int x0, int y0, int x1, int y1) {
        c.rect(x0 - 4, y0 - 4, x1 + 4, y1 + 4, s3);
        c.frame(x0 - 4, y0 - 4, x1 + 4, y1 + 4, g(0.3));
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) {
                bool corner = (x - x0 < 2 || x1 - x < 2) && (y - y0 < 2 || y1 - y < 2) && !((x - x0 == 1 || x1 - x == 1) && (y - y0 == 1 || y1 - y == 1));
                c.p(x, y, corner ? s3 : view(x, y));
            }
        c.p(x0 + 1, y0 + 1, s3); c.p(x1 - 1, y0 + 1, s3); c.p(x0 + 1, y1 - 1, s3); c.p(x1 - 1, y1 - 1, s3);
    };
    pane(12, 18, 116, 92);
    pane(204, 18, 308, 92);
    c.disc(64, 66, 4, mix(amber, ink, 0.3));                       // the sun going down behind the hills
    for (int x = 58; x <= 70; x++) for (int y = 64; y <= 71; y++) if (y >= 66 - int(6 + 4 * std::sin(x * 0.045) + 3 * std::sin(x * 0.13 + 1))) c.p(x, y, view(x, y));
    for (int n = 0; n < 9; n++) {                                  // a far town's lights
        int x = int(rnd.randrange(20, 110)), y = int(rnd.randrange(60, 66));
        if (view(x, y) == hx("#24262c")) c.p(x, y, mix(amber, bg, 0.3));
    }
    for (int px : {238, 292}) c.rect(px, 44, px, 92, hx("#141619"));  // telegraph poles and the wire between
    for (int px : {238, 292}) c.rect(px - 3, 47, px + 3, 47, hx("#141619"));
    steps({{238, 48}, {252, 53}, {265, 55}, {278, 53}, {292, 48}}, [&](int x, int y) { c.p(x, y, hx("#141619")); });
    for (int n = 0; n < 10; n++) {                                 // the speed in the near field
        int x = int(rnd.randrange(14, 300)), y = int(rnd.randrange(74, 92)), w = int(rnd.randrange(6, 18));
        for (int k = 0; k < w; k++) if ((x + k < 116 && x + k > 12) || (x + k > 204 && x + k < 308)) c.p(x + k, y, hx("#2a2c31"));
    }
    // the luggage rack, a case on it
    c.rect(0, 8, SW - 1, 9, s3); c.rect(0, 12, SW - 1, 12, g(0.25));
    for (int x = 20; x < SW; x += 60) c.rect(x, 8, x + 1, 13, g(0.3));
    c.rect(30, 0, 72, 7, s2); c.frame(30, -1, 72, 7, g(0.3)); c.rect(46, 4, 56, 4, g(0.4));
    // under the windows: the heater grille, the floor
    c.rect(0, 100, SW - 1, 101, s2);
    for (int x = 4; x < SW; x += 3) c.rect(x, 104, x, 108, s1);
    c.rect(0, 160, SW - 1, SH - 1, hx("#18191c"));
    for (int y = 162; y < SH; y += 4) for (int x = (y / 4) % 2 * 4; x < SW; x += 8) c.p(x, y, s1);
    // the seat back in front, on the left: its headrest cover and its tray
    c.rect(20, 104, 104, 179, s2); c.frame(20, 104, 104, 179, g(0.25));
    c.rect(22, 104, 102, 105, g(0.32));
    c.rect(32, 106, 92, 118, mix(ink, bg, 0.2)); c.frame(32, 106, 92, 118, g(0.5));
    c.rect(34, 130, 90, 150, s3); c.frame(34, 130, 90, 150, g(0.35));
    c.rect(58, 127, 66, 129, g(0.45));                             // the tray's latch
    c.rect(40, 160, 84, 179, s1); c.frame(40, 160, 84, 179, g(0.2));   // the pocket, a folded timetable in it
    c.rect(50, 156, 66, 160, g(0.7)); c.rect(52, 158, 62, 158, g(0.45));
    // the table on the right, the seat beyond it
    c.rect(296, 54, 319, 179, s2); c.frame(296, 54, 320, 179, g(0.25));
    c.rect(298, 54, 319, 64, mix(ink, bg, 0.2));
    int dtop = 112, dfront = 124;
    c.rect(188, dtop, 319, dfront - 1, s3);
    c.rect(188, dtop, 319, dtop, g(0.34));
    c.rect(188, dfront, 319, dfront + 3, s1);
    c.rect(188, dfront, 319, dfront, g(0.3));
    c.rect(248, dfront + 4, 256, 159, s1); c.rect(248, dfront + 4, 248, 159, g(0.2));
    c.rect(240, 158, 264, 160, s1);
    // the laptop: magnesium grey
    RGB lid = hx("#5a5e64"), deck = hx("#4c4f55"), key = hx("#2c2e32");
    int lx0 = 224, lx1 = 276, ly0 = 78, ly1 = 111;
    c.rect(lx0, ly0, lx1, ly1, lid);
    c.rect(lx0, ly0, lx1, ly0, hx("#7a7e84")); c.rect(lx0, ly0, lx0, ly1, hx("#6c7076")); c.rect(lx1, ly0, lx1, ly1, hx("#3e4146"));
    int sx0 = 228, sx1 = 272, sy0 = 82, sy1 = 107;
    RGB screen = quiet ? hx("#15171a") : hx("#2a3038");
    c.rect(sx0, sy0, sx1, sy1, screen);
    c.frame(sx0 - 1, sy0 - 1, sx1 + 1, sy1 + 1, hx("#2a2c30"));
    if (quiet) {
        for (int n = 0; n < 12; n++) c.blend(sx0 + 4 + n, sy0 + 2 + n * 2, ink, 0.05);
    } else {                                                       // a map: land, a river, the line and where we are
        for (int y = sy0; y <= sy1; y++)
            for (int x = sx0; x <= sx1; x++)
                if (std::sin(x * 0.3) + std::cos(y * 0.4 + x * 0.1) > 0.8) c.p(x, y, hx("#333a43"));
        steps({{sx0, sy1 - 4}, {sx0 + 12, sy1 - 8}, {sx0 + 20, sy0 + 10}, {sx1, sy0 + 6}}, [&](int x, int y) { c.p(x, y, mix(screen, blue, 0.7)); });
        int n = 0;
        steps({{sx0 + 3, sy0 + 4}, {sx0 + 16, sy0 + 14}, {sx0 + 30, sy0 + 16}, {sx1 - 3, sy1 - 4}}, [&](int x, int y) {
            if (n++ % 3 != 2) c.p(x, y, mix(screen, ink, 0.75));
        });
        c.disc(sx0 + 22, sy0 + 15, 1, blue); c.p(sx0 + 22, sy0 + 15, ink);
        c.glow(sx0, sy0, sx1, sy1, ink, 3, 0.05);
    }
    c.rect(lx0, ly1 + 1, lx1, ly1 + 1, hx("#2a2c30"));
    for (int y = 113; y <= 121; y++) {
        double t = (y - 113) / 8.0;
        int xl = pyround(lx0 - 6 * t), xr = pyround(lx1 + 6 * t);
        c.rect(xl, y, xr, y, deck);
        c.p(xl, y, hx("#6c7076")); c.p(xr, y, hx("#3e4146"));
        if (y == 114 || y == 116 || y == 118)
            for (int x = xl + 3; x <= xr - 3; x++) if ((x - xl) % 3 != 2) c.p(x, y, key);
        if (y == 120) c.rect(240, y, 260, y, key);
    }
    c.rect(219, 122, 281, 123, hx("#3a3d42")); c.rect(219, 122, 281, 122, hx("#62666c"));
    c.rect(lx1 - 1, 114, lx1 + 1, 116, blue); c.rect(lx1 - 3, 114, lx1 - 2, 114, blue);
    c.p(250, 117, red);
    c.p(278, 122, amber); c.glow(278, 122, 278, 122, amber, 2, 0.35);   // charging
    steps({{282, 118}, {290, 119}, {300, 121}, {306, 124}, {308, 130}}, [&](int x, int y) { c.p(x, y, hx("#141619")); });
    // a paper cup, the ticket
    c.rect(286, 102, 292, 111, g(0.85)); c.rect(286, 105, 292, 108, s3); c.rect(285, 101, 293, 101, g(0.6));
    c.rect(198, 117, 212, 120, g(0.8)); c.rect(200, 118, 206, 118, g(0.45)); c.rect(208, 119, 210, 119, amber);
    if (quiet) return c;
    // the playful one: the tabby on the table at the window, a bird keeping pace outside, steam off the cup
    for (int n = 0; n < 7; n++) c.p(289 + pyround(std::sin(n * 0.9)), 99 - n, g(n % 2 ? 0.35 : 0.45));
    RGB fur = g(0.5), stripe = g(0.32), white = g(0.9);
    c.sprite(196, 92, {".G........G.", ".GG......GG.", ".GGGGGGGGGG.", "GGGGSSGGGGGG", "GGGGGGGGGGGG", ".GGGGGGGGGG.", "..GGGGGGGG..",
                       ".GGGSSSSGGG.", "GGGGGGGGGGGG", "GGGSSSSSSGGG", "GGGGGGGGGGGG", "GGGSSSSSSGGG", "GGGGGGGGGGGG", ".GGGGGGGGGG.",
                       "..WW....WW.."},
             {{'G', fur}, {'S', stripe}, {'W', white}});
    steps({{207, 104}, {212, 103}, {215, 99}, {214, 96}}, [&](int x, int y) { c.p(x, y, fur); c.p(x + 1, y, stripe); });
    c.sprite(218, 34, {"#.....#", ".#...#.", "..#.#..", "...#..."}, {{'#', hx("#121317")}});   // the bird, wings up
    c.sprite(230, 40, {"#...#", ".#.#.", "..#.."}, {{'#', hx("#121317")}});
    return c;
}

// ================================================================================================ MEMO: the cubicle
// ATTACHE in office putty, by day: the laptop in its putty docking station beside a big beige monitor, a putty keyboard,
// a desk phone and a pinboard of papers; the green power lights the one accent. The playful one: the tabby asleep on the
// warm monitor, a paper aeroplane over the partition. The quiet one: lunch time, no one there.
inline Canvas memo(bool quiet) {
    const RGB bg = hx("#d9d4c6"), s1 = hx("#e6e1d4"), s2 = hx("#f2eee3"), ink = hx("#1c1c1a"), green = hx("#1f7a45"),
              red = hx("#d6261e"), blue = hx("#2f6fd6");
    auto g = [&](double t) { return mix(bg, ink, t); };
    PyRandom rnd(5);
    Canvas c(bg);
    // the ceiling: tiles and two lights
    c.rect(0, 0, SW - 1, 18, s1);
    for (int x = 0; x < SW; x += 32) c.rect(x, 0, x, 18, g(0.12));
    c.rect(0, 9, SW - 1, 9, g(0.12)); c.rect(0, 18, SW - 1, 18, g(0.2));
    for (int lx : {40, 232}) { c.rect(lx, 2, lx + 46, 7, WHITE); c.frame(lx, 2, lx + 46, 7, g(0.2)); c.glow(lx, 2, lx + 46, 7, WHITE, 3, 0.25); }
    // the far wall: windows with the day in them, the tops of other cubicles
    for (int wx : {12, 96, 208}) {
        c.rect(wx, 24, wx + 60, 50, mix(s2, blue, 0.18)); c.frame(wx - 1, 23, wx + 61, 51, g(0.3));
        c.rect(wx + 30, 24, wx + 30, 50, g(0.3));
        for (int n = 0; n < 3; n++) c.rect(wx + 4 + n * 18, 44 - n * 4, wx + 14 + n * 18, 50, mix(s2, blue, 0.3));   // the town
    }
    c.rect(0, 50, SW - 1, 55, mix(bg, ink, 0.18));
    for (int x = 0; x < SW; x += 50) c.rect(x, 50, x + 1, 55, g(0.3));
    // the partition: fabric, its trim
    for (int y = 56; y < 128; y++)
        for (int x = 0; x < SW; x++) c.p(x, y, BAYER[y % 4][x % 4] < 3 ? mix(bg, ink, 0.17) : mix(bg, ink, 0.13));
    c.rect(0, 56, SW - 1, 58, s2); c.rect(0, 58, SW - 1, 58, g(0.3));
    // the pinboard on the left: a calendar, notes, a chart, a photograph of a cat
    auto pin = [&](int x, int y) { c.p(x, y, green); };
    c.rect(14, 64, 50, 98, s2); c.frame(14, 64, 50, 98, g(0.3)); c.rect(14, 64, 50, 70, g(0.55));
    for (int y = 73; y < 97; y += 5) for (int x = 16; x < 49; x += 5) c.frame(x, y, x + 4, y + 4, g(0.2));
    c.frame(31, 78, 35, 82, red); pin(32, 66);
    c.rect(58, 66, 74, 80, hx("#efe3a2")); c.rect(60, 70, 70, 70, g(0.4)); c.rect(60, 73, 68, 73, g(0.4)); pin(66, 67);
    c.rect(80, 64, 108, 86, s2); c.frame(80, 64, 108, 86, g(0.3)); pin(94, 65);
    for (int n = 0; n < 5; n++) c.rect(84 + n * 5, 82 - (n + 1) * 3, 86 + n * 5, 82, n == 4 ? green : g(0.5));
    c.rect(60, 86, 76, 100, s2); c.frame(60, 86, 76, 100, g(0.3)); c.rect(62, 88, 74, 96, g(0.2)); pin(68, 87);
    c.sprite(64, 90, {"#...#", "#####", "#.#.#", "#####"}, {{'#', s2}});
    // the desk across the cubicle
    int dtop = 112, dfront = 126;
    c.rect(0, dtop, SW - 1, dfront - 1, s1);
    c.rect(0, dtop, SW - 1, dtop, s2);
    c.rect(0, dfront, SW - 1, dfront + 3, g(0.12)); c.rect(0, dfront, SW - 1, dfront, g(0.3));
    c.rect(0, dfront + 4, SW - 1, SH - 1, mix(bg, hx("#7d8290"), 0.45));           // the carpet, in the desk's shadow
    for (int y = dfront + 6; y < SH; y += 3) for (int x = (y % 2) * 2; x < SW; x += 4) c.p(x, y, mix(bg, hx("#7d8290"), 0.55));
    c.rect(10, dfront + 4, 56, SH - 1, s1); c.frame(10, dfront + 4, 56, SH - 1, g(0.3));   // a pedestal of drawers
    for (int y : {148, 166}) c.rect(11, y, 55, y, g(0.3));
    for (int y : {138, 157, 173}) c.rect(28, y, 38, y, g(0.45));
    // the desk phone, an in-tray
    c.rect(24, 103, 52, 117, s2); c.frame(24, 103, 52, 117, g(0.35));
    c.rect(26, 100, 36, 104, s1); c.frame(26, 100, 36, 104, g(0.35));              // the handset
    for (int y = 107; y < 116; y += 3) for (int x = 40; x < 50; x += 3) c.rect(x, y, x + 1, y + 1, g(0.4));
    steps({{26, 104}, {22, 110}, {24, 118}, {20, 122}}, [&](int x, int y) { c.p(x, y, g(0.45)); });
    c.rect(66, 108, 100, 117, g(0.3)); c.rect(67, 108, 99, 116, s1);
    for (int n = 0; n < 4; n++) c.rect(68 + n, 106 - n, 97 - n, 106 - n, n % 2 ? s2 : WHITE);
    // the docking station, the laptop in it (black, the red dot, the blue key), the green light
    c.rect(200, 110, 258, 119, s2); c.frame(200, 110, 258, 119, g(0.35)); c.rect(201, 117, 257, 118, s1);
    c.p(254, 115, green); c.glow(254, 115, 254, 115, green, 2, 0.3);
    RGB matte = hx("#121213"), deck = hx("#1a1a1b"), key = hx("#303034");
    int lx0 = 206, lx1 = 252, ly0 = 76, ly1 = 106;
    c.rect(lx0, ly0, lx1, ly1, matte);
    c.rect(lx0, ly0, lx1, ly0, hx("#3a3a3c")); c.rect(lx0, ly0, lx0, ly1, hx("#2a2a2c"));
    c.rect(210, 80, 248, 103, hx("#cfd6d0"));                        // a letter being written
    c.rect(210, 80, 248, 82, mix(hx("#cfd6d0"), blue, 0.5));
    for (int y = 86; y < 102; y += 3) c.rect(213, y, 213 + int(rnd.randrange(18, 33)), y, g(0.6));
    c.rect(lx0, ly1 + 1, lx1, ly1 + 1, ink);
    for (int y = 107; y <= 112; y++) {
        int xl = lx0 - (y - 107), xr = lx1 + (y - 107);
        c.rect(xl, y, xr, y, deck);
        if (y == 108 || y == 110) for (int x = xl + 3; x <= xr - 3; x++) if ((x - xl) % 3 != 2) c.p(x, y, key);
    }
    c.p(229, 109, red); c.rect(lx1 - 1, 108, lx1 + 1, 109, blue);
    // the big beige monitor on the right
    int mx0 = 262, mx1 = 316, my0 = 62, my1 = 108;
    c.rect(276, my1 + 1, 302, dtop + 2, s1); c.frame(276, my1 + 1, 302, dtop + 2, g(0.35));
    c.rect(mx0, my0, mx1, my1, s1); c.frame(mx0, my0, mx1, my1, g(0.4));
    c.rect(mx0 + 1, my0 + 1, mx1 - 1, my0 + 1, s2); c.rect(mx0 + 1, my1 - 1, mx1 - 1, my1 - 1, g(0.18));
    int cx0 = 268, cx1 = 310, cy0 = 68, cy1 = 99;
    c.rect(cx0, cy0, cx1, cy1, hx("#3b4440"));
    c.p(cx0, cy0, s1); c.p(cx1, cy0, s1); c.p(cx0, cy1, s1); c.p(cx1, cy1, s1);
    c.rect(cx0 + 2, cy0 + 2, cx1 - 2, cy1 - 2, hx("#e8ece6"));       // a spreadsheet, a total in green
    for (int y = cy0 + 5; y < cy1 - 2; y += 4) c.rect(cx0 + 2, y, cx1 - 2, y, hx("#c8cec8"));
    for (int x = cx0 + 12; x < cx1 - 2; x += 10) c.rect(x, cy0 + 2, x, cy1 - 2, hx("#c8cec8"));
    for (int y = cy0 + 7; y < cy1 - 4; y += 4) for (int x = cx0 + 4; x < cx1 - 4; x += 10) c.rect(x, y, x + int(rnd.randrange(2, 7)), y, g(0.55));
    c.rect(cx1 - 18, cy1 - 5, cx1 - 6, cy1 - 5, green);
    c.p(mx1 - 6, my1 - 4, green); c.rect(mx1 - 14, my1 - 4, mx1 - 10, my1 - 4, g(0.35));
    c.rect(mx0 + 4, my1 - 4, mx0 + 14, my1 - 4, g(0.25));          // a blank badge where a name would be: none
    c.rect(mx0 + 40, my0 + 2, mx0 + 50, my0 + 8, hx("#efe3a2"));    // a note stuck to it
    // the keyboard, the mouse, a mug
    c.rect(204, 121, 262, 125, s2); c.frame(204, 120, 262, 125, g(0.35));
    for (int y = 121; y <= 124; y += 2) for (int x = 206; x < 261; x += 3) c.rect(x, y, x + 1, y, g(0.22));
    c.rect(270, 119, 275, 124, s2); c.frame(270, 119, 275, 124, g(0.35)); c.rect(272, 119, 272, 121, g(0.35));
    steps({{272, 119}, {274, 114}, {280, 112}}, [&](int x, int y) { c.p(x, y, g(0.4)); });
    c.rect(300, 114, 306, 123, WHITE); c.frame(300, 114, 306, 123, g(0.35)); c.frame(307, 116, 308, 120, g(0.35));
    c.rect(301, 114, 305, 114, hx("#5a3c28"));
    if (quiet) {                                                  // lunch: the laptop's screen gone to its saver
        c.rect(210, 80, 248, 103, hx("#141618"));
        c.sprite(224, 88, {".#.", "###", ".#."}, {{'#', green}});
        return c;
    }
    // the playful one: the tabby asleep on the warm monitor, a paper aeroplane over the partition, steam
    RGB fur = mix(bg, ink, 0.45), stripe = mix(bg, ink, 0.65), white = s2;
    c.sprite(276, 54, {"..G.G..............", "..GGG..........SS..", ".GGGGGGSGGSGGSGGGG.", "GG-GGGGGGGGGGGGGGGG", "GWWGGGSGGSGGSGGGGGG",
                       "GWWWGGGGGGGGGGGGGGG", ".WW.GGGGGGGGGGGGGTT", "...........WW...TTT"},
             {{'G', fur}, {'S', stripe}, {'W', white}, {'-', ink}, {'T', fur}});
    steps({{294, 61}, {297, 64}, {297, 70}}, [&](int x, int y) { c.p(x, y, fur); c.p(x + 1, y, stripe); });   // its tail down the front
    c.sprite(146, 34, {"###.....", ".######.", "..######", ".####...", "##......"}, {{'#', WHITE}});
    c.sprite(146, 34, {"###.....", "........", "........", ".####...", "##......"}, {{'#', g(0.4)}});
    for (int n = 0; n < 6; n++) c.p(140 - n * 4, 37 + n * n / 3, g(0.35));
    for (int n = 0; n < 6; n++) c.p(303 + pyround(std::sin(n)), 111 - n, g(0.3));
    return c;
}

// ------------------------------------------------------------------- WONDERLAND / TEA PARTY / RED COURT: wonderland garden
inline Canvas wonderland(const Colours& col, const RGB& brass, bool daylight, bool quiet) {
    PyRandom rnd(1865);
    RGB bg = col.bg, fg = col.fg, ac = col.ac, cr = col.cr;
    RGB skyTop = daylight ? mix(bg, hx("#d8cbe8"), 0.45) : mix(bg, hx("#07050d"), 0.55);
    RGB skyLow = daylight ? mix(bg, ac, 0.14) : mix(bg, ac, 0.22);
    Canvas c(bg);
    c.sky(skyTop, skyLow, 122, 10);

    // Swirling dream stars / floating motes in the sky
    for (int i = 0; i < 68; i++) {
        int sx = int(rnd.randrange(6, SW - 6));
        int sy = int(rnd.randrange(6, 110));
        if (sx > 112 && sx < 208 && sy > 44 && sy < 134) continue;   // keep login centre serene
        c.p(sx, sy, (i % 3 == 0) ? brass : mix(skyLow, fg, daylight ? 0.35 : 0.65));
    }

    // Oversized crescent moon / gilded looking-glass ring high in the sky (upper left-of-centre)
    int mcx = 96, mcy = 28;
    c.disc(mcx, mcy, 13, daylight ? mix(brass, WHITE, 0.35) : mix(fg, brass, 0.35));
    c.disc(mcx + 5, mcy - 3, 11, c.get(mcx + 5, 18));

    // Distant hedged horizon & surreal arched looking-glass doorway silhouettes
    RGB hedgeFar = daylight ? mix(bg, hx("#3a5a46"), 0.55) : mix(bg, hx("#1e3632"), 0.55);
    RGB hedgeNear = daylight ? mix(bg, hx("#244232"), 0.72) : mix(bg, hx("#122624"), 0.75);
    for (int x = 0; x < SW; x++) {
        int h1 = 108 - int(5 * std::sin(x * 0.055) + 3 * std::cos(x * 0.13));
        c.rect(x, h1, x, 118, hedgeFar);
        int h2 = 113 - int(4 * std::cos(x * 0.08 + 1.1));
        c.rect(x, h2, x, 118, hedgeNear);
    }

    // Warped perspective chessboard floor (y = 118..179): curved looking-glass grid
    RGB tileDark = daylight ? mix(fg, bg, 0.18) : mix(bg, hx("#050308"), 0.6);
    RGB tileLight = daylight ? mix(bg, WHITE, 0.55) : mix(bg, fg, 0.24);
    RGB tileTint = mix(tileLight, ac, 0.18);
    for (int y = 118; y < SH; y++) {
        double v = (y - 118.0) / double(SH - 118);                  // 0 at horizon .. 1 at front
        int rowIdx = int(std::pow(v, 0.62) * 8.0);
        double spread = 1.0 + v * 1.85;
        double warp = std::sin(v * PI) * 9.0;                       // surreal mirror bend
        for (int x = 0; x < SW; x++) {
            double u = ((x - SW / 2.0 + warp) / (15.0 * spread));
            int colIdx = int(std::floor(u));
            bool even = ((rowIdx + colIdx) & 1) == 0;
            RGB tc = even ? tileDark : ((rowIdx % 3 == 0) ? tileTint : tileLight);
            if (y == 118) tc = mix(tc, brass, 0.45);
            c.p(x, y, tc);
        }
    }

    // Floating impossible steps & tiny keyhole door suspended in mid-air on the upper left
    RGB stone = mix(bg, fg, daylight ? 0.35 : 0.42);
    for (int s = 0; s < 5; s++) {
        int sx = 54 + s * 5, sy = 54 - s * 4;
        c.rect(sx, sy, sx + 7, sy + 2, stone);
        c.rect(sx, sy, sx + 7, sy, mix(stone, fg, 0.4));
    }
    c.rect(79, 25, 88, 39, brass);
    c.rect(80, 26, 87, 38, mix(bg, ac, 0.38));
    c.disc(83, 31, 1, brass); c.rect(83, 32, 83, 35, brass);        // keyhole

    // Gnarled branch from the left frame & tilted melting brass pocket watch on a chain
    RGB bark = daylight ? hx("#3e2a28") : hx("#241722");
    RGB barkHi = mix(bark, fg, 0.22);
    c.rect(0, 14, 7, 134, bark);
    steps({{4, 34}, {22, 30}, {42, 33}, {58, 29}}, [&](int x, int y) {
        c.rect(x, y, x + 2, y + 3, bark);
        c.p(x, y, barkHi);
    });
    // Chain & elongated pocket watch hanging at x = 24, y = 48
    for (int y = 32; y <= 43; y += 2) c.p(24, y, brass);
    c.frame(22, 41, 26, 44, brass);                                 // watch bow
    for (int dy = -11; dy <= 12; dy++) {                            // slightly stretched surreal watch case
        for (int dx = -9; dx <= 9; dx++) {
            double r2 = (dx * dx) / 81.0 + (dy * dy) / 132.0;
            if (r2 <= 1.0) c.p(24 + dx, 56 + dy, r2 > 0.74 ? brass : hx("#f7f0dc"));
        }
    }
    c.p(24, 48, hx("#181219")); c.p(24, 65, hx("#181219"));         // 12, 6, 9, 3 ticks
    c.p(17, 56, hx("#181219")); c.p(31, 56, hx("#181219"));
    steps({{24, 56}, {24, 50}}, [&](int x, int y) { c.p(x, y, hx("#181219")); }); // frozen at six/tea-time!
    steps({{24, 56}, {28, 59}}, [&](int x, int y) { c.p(x, y, cr); });

    // Giant spotted Wonderland mushrooms on the left (x = 18..96)
    auto mushroom = [&](int cx, int baseY, int stemH, int capRx, int capRy, const RGB& capCol) {
        RGB stem = mix(fg, bg, daylight ? 0.12 : 0.22);
        RGB stemSh = mix(stem, bg, 0.35);
        for (int y = baseY - stemH; y <= baseY; y++) {
            int bend = pyround(std::sin((baseY - y) * 0.14) * 2.0);
            int hw = std::max(2, capRx / 4 - (baseY - y) / 16);
            c.rect(cx + bend - hw, y, cx + bend + hw, y, stem);
            c.p(cx + bend + hw, y, stemSh);
        }
        int topY = baseY - stemH;
        // Glowing gills
        c.rect(cx - capRx + 2, topY, cx + capRx - 2, topY + 2, mix(capCol, brass, 0.45));
        for (int dy = -capRy; dy <= 0; dy++) {
            int hw = int(std::sqrt(std::max(0.0, 1.0 - double(dy * dy) / (capRy * capRy))) * capRx);
            c.rect(cx - hw, topY + dy, cx + hw, topY + dy, dy < -capRy / 2 ? mix(capCol, WHITE, 0.22) : capCol);
        }
        // Surreal ivory spots
        for (int dx : {-capRx / 2, 0, capRx / 2})
            c.disc(cx + dx, topY - capRy / 2 + (dx == 0 ? -2 : 1), std::max(1, capRx / 7), hx("#faf3e3"));
    };
    mushroom(52, 146, 36, 22, 11, mix(ac, cr, 0.25));
    mushroom(82, 152, 22, 13, 7, mix(ac, brass, 0.35));
    mushroom(26, 156, 18, 11, 6, cr);

    // Standing gilded Looking-Glass Mirror Arch on the chessboard terrace (x = 97..113, y = 84..128)
    RGB giltDark = mix(brass, bark, 0.38);
    c.rect(96, 127, 114, 129, giltDark);
    c.rect(98, 90, 112, 127, brass);
    c.disc(105, 90, 7, brass);
    c.rect(100, 91, 110, 125, mix(skyTop, ac, 0.42));
    c.disc(105, 91, 5, mix(skyTop, ac, 0.42));
    // Diagonal mirror reflection glint & mini reflected chessboard inside the portal
    for (int ry = 116; ry <= 125; ry++)
        for (int rx = 100; rx <= 110; rx++)
            c.p(rx, ry, (((rx + ry) / 2) & 1) ? mix(ac, WHITE, 0.35) : mix(bg, ac, 0.28));
    steps({{101, 95}, {108, 88}}, [&](int x, int y) { c.blend(x, y, WHITE, 0.55); });
    steps({{102, 106}, {109, 99}}, [&](int x, int y) { c.blend(x, y, WHITE, 0.40); });

    // Croquet wickets & golden hedgehog/croquet sphere on the right terrace (x = 200..215)
    c.frame(201, 132, 208, 140, hx("#faf3e3"));
    c.rect(202, 140, 207, 140, c.get(204, 140));                    // open bottom arch
    c.disc(211, 139, 2, brass);
    // Glowing garden lantern hanging beside the rose tree
    c.rect(275, 86, 275, 92, brass);
    c.rect(273, 92, 277, 98, mix(brass, WHITE, 0.35));
    c.glow(273, 92, 277, 98, brass, 3, 0.25);

    // Right side (x = 214..306): sculpted topiary rose tree with half-painted white & crimson roses + mad tea table
    int tx = 292;
    c.rect(tx - 2, 92, tx + 2, 134, bark);
    c.disc(tx, 78, 16, hedgeNear);
    c.disc(tx - 6, 74, 11, mix(hedgeNear, fg, 0.12));
    // Roses: half crimson, half unpainted white!
    const std::pair<int, int> roses[] = {{283, 71}, {296, 68}, {301, 78}, {287, 83}, {295, 86}, {279, 80}};
    for (size_t i = 0; i < 6; i++) {
        RGB rc = (i % 2 == 0) ? cr : hx("#fbf7ee");
        c.rect(roses[i].first - 1, roses[i].second - 1, roses[i].first + 1, roses[i].second + 1, rc);
        if (i == 2) c.p(roses[i].first + 1, roses[i].second + 1, cr);   // half-painted!
    }
    // Little red paint pot on the chessboard below the rose tree
    c.rect(297, 131, 303, 137, hx("#d8d4cc")); c.rect(298, 131, 302, 132, cr);
    c.p(300, 133, cr); c.p(300, 134, cr);

    // Crooked Mad Tea-Party table (x = 218..282, y = 122..154)
    RGB wood = daylight ? hx("#5e3c2c") : hx("#3a2428");
    RGB cloth = daylight ? hx("#fffaf0") : mix(fg, bg, 0.14);
    RGB clothSh = mix(cloth, ac, 0.22);
    c.rect(223, 128, 226, 152, wood);
    c.rect(274, 130, 277, 154, wood);
    for (int x = 218; x <= 283; x++) {
        int tilt = (x - 218) / 22;                                  // slightly crooked table top
        c.rect(x, 122 + tilt, x, 127 + tilt, cloth);
        if ((x / 4) % 2 == 0) c.p(x, 128 + tilt, clothSh);          // scalloped tablecloth fringe
    }
    // Stacked mismatched teacups & crooked teapot on the table
    c.rect(226, 118, 233, 121, ac); c.rect(225, 122, 234, 122, brass);            // cup 1
    c.rect(228, 114, 235, 117, brass); c.p(236, 115, brass);                      // cup 2 tilted on top!
    c.rect(230, 110, 236, 113, cr);                                               // cup 3!
    // Teapot at x = 258
    c.disc(262, 118, 5, ac);
    c.rect(259, 112, 265, 113, brass); c.p(262, 111, brass);                      // lid
    steps({{256, 118}, {252, 114}}, [&](int x, int y) { c.p(x, y, brass); });     // spout
    c.frame(267, 115, 270, 120, brass);                                           // handle

    if (quiet) {
        // Only a faint disembodied Cheshire crescent grin glow above the left mushroom & quiet steam from the teapot
        steps({{47, 89}, {52, 91}, {57, 89}}, [&](int x, int y) { c.blend(x, y, ac, 0.55); });
        for (int n = 0; n < 5; n++) c.blend(252 + (n % 2), 111 - n * 2, fg, 0.35);
        return c;
    }

    // Playful login greeter:
    // 1. Striped Cheshire cat materializing atop the big mushroom (x = 43, y = 84) with glowing eyes & wide grin
    Pal catPal = {
        {'P', ac}, {'S', mix(ac, bg, 0.48)}, {'Y', brass}, {'W', WHITE}, {'K', hx("#120916")}
    };
    c.sprite(43, 83, {
        "..P........P......",
        ".PPP......PPP.....",
        ".PSPPPPPPPPSP.....",
        "PPSSPPPPPPSSPP..PP",
        "PPYYKPPPPYYKPP.PSS",
        "PPPPPPPPPPPPPP.PP.",
        "PPWWWWWWWWWWPP.SP.",
        ".PPWKWWWWKWPP..PP.",
        "..PSSPPPPSSPP.PSS.",
        "..PPPPPPPPPPP.PP..",
        ".PSSPPPPPPPSSPPP..",
        "..PP..PPP..PPPP..."
    }, catPal);

    // 2. Gravity-defying floating teacup & glowing arc of tea poured through mid-air!
    c.rect(241, 102, 248, 105, hx("#fbf7ee"));
    c.rect(240, 106, 249, 106, brass);
    c.p(249, 103, brass);
    steps({{252, 114}, {249, 106}, {245, 101}}, [&](int x, int y) {
        c.p(x, y, brass);
        c.blend(x, y - 1, ac, 0.5);
    });

    // 3. Miniature ivory playing cards (hearts & spades) drifting upward into the dream sky
    auto card = [&](int x, int y, bool heart) {
        c.rect(x, y, x + 6, y + 8, hx("#fcf8ee"));
        c.frame(x, y, x + 6, y + 8, brass);
        RGB pip = heart ? cr : hx("#181219");
        c.p(x + 2, y + 3, pip); c.p(x + 4, y + 3, pip);
        c.rect(x + 2, y + 4, x + 4, y + 4, pip);
        c.p(x + 3, y + 5, pip);
    };
    card(91, 64, true);
    card(101, 46, false);
    card(214, 58, true);
    card(226, 39, false);
    return c;
}

// ================================================================================================ HALCYON: the lab
// A workstation room of the early nineties, by day: a deep monitor on a beige desk with its flat base unit, a keyboard
// and a three-button mouse, manuals in ring binders on the shelf above; across the room a cabinet with a tape drive and
// a row of lights, a line printer with its fanfold paper. The playful one: the cat on top of the warm monitor with its
// tail down over the screen, a pair of eyes on the screen watching it, a mug, a real mouse by the mouse. The quiet one:
// the room alone, the screen showing its clock. Nothing of anyone's own marks, names or pictures.
inline Canvas halcyon(bool quiet) {
    const RGB bg = hx("#c9c5bb"), alt = hx("#bcb8ad"), raised = hx("#d2cec4"), ink = hx("#1c1f24"), dim = hx("#55585e"), faint = hx("#a39f95"),
              light = hx("#f3f1ea"), teal = hx("#2f6f73"), red = hx("#a8322a"), amber = hx("#8a5a12"), putty = hx("#d8d0bc"), puttyDark = hx("#b3aa94");
    const int FLOOR = 140;
    PyRandom rnd(66);
    Canvas c(bg);
    // a bevelled box the way the preset draws its own: light above and left, dark below and right
    auto box = [&](int x0, int y0, int x1, int y1, const RGB& fill) {
        c.rect(x0, y0, x1, y1, fill);
        c.rect(x0, y0, x1, y0, mix(fill, light, 0.7)); c.rect(x0, y0, x0, y1, mix(fill, light, 0.7));
        c.rect(x0, y1, x1, y1, mix(fill, ink, 0.45)); c.rect(x1, y0, x1, y1, mix(fill, ink, 0.45));
    };
    // the wall: a faint dither towards the ceiling, a dado rail, the skirting; the floor in big tiles
    for (int y = 0; y < FLOOR; y++)
        for (int x = 0; x < SW; x++)
            if (y < 40 && BAYER[y % 4][x % 4] < 4 - y / 10) c.p(x, y, mix(bg, raised, 0.8));
    c.rect(0, 96, SW - 1, 97, alt); c.rect(0, 98, SW - 1, 98, faint);
    for (int y = 99; y < FLOOR - 3; y++) for (int x = 0; x < SW; x++) c.p(x, y, mix(bg, alt, 0.55));
    c.rect(0, FLOOR - 3, SW - 1, FLOOR, alt); c.rect(0, FLOOR - 3, SW - 1, FLOOR - 3, dim);
    for (int y = FLOOR + 1; y < SH; y++) {
        int row = (y - FLOOR - 1) / 10;
        for (int x = 0; x < SW; x++) {
            int col = (x + (row % 2) * 12) / 24;
            c.p(x, y, (row + col) % 2 ? mix(bg, alt, 0.9) : mix(alt, dim, 0.18));
        }
    }
    // the window in the middle of the wall, high: slatted light across the floor below it
    int wx0 = 132, wx1 = 188, wy0 = 12, wy1 = 46;
    box(wx0 - 3, wy0 - 3, wx1 + 3, wy1 + 3, alt);
    c.rect(wx0, wy0, wx1, wy1, light);
    for (int y = wy0 + 2; y <= wy1; y += 4) c.rect(wx0, y, wx1, y + 1, mix(light, teal, 0.22));   // the blinds, half turned
    c.rect(160, wy0, 160, wy1, dim); c.frame(wx0, wy0, wx1, wy1, dim);
    for (int y = FLOOR + 2; y < SH; y++) {
        int n = y - FLOOR;
        for (int x = wx0 - 6 + n / 2; x < wx1 - 6 + n / 2; x++)
            if (((y / 3) % 2) == 0) c.blend(x, y, light, 0.35);
    }
    // ---------------------------------------------------------------- left: the desk and the workstation
    int dx0 = 6, dx1 = 126, dtop = 108;
    box(dx0, dtop, dx1, dtop + 5, putty);
    box(dx0 + 3, dtop + 6, dx0 + 30, FLOOR - 1, puttyDark);                       // a pedestal of drawers
    for (int n = 0; n < 3; n++) { box(dx0 + 5, dtop + 8 + n * 8, dx0 + 28, dtop + 14 + n * 8, putty); c.rect(dx0 + 14, dtop + 11 + n * 8, dx0 + 19, dtop + 11 + n * 8, dim); }
    c.rect(dx1 - 6, dtop + 6, dx1 - 3, FLOOR - 1, puttyDark); c.rect(dx1 - 6, dtop + 6, dx1 - 6, FLOOR - 1, dim);
    // the shelf above, the manuals in ring binders, a box of tapes
    box(8, 42, 104, 45, puttyDark);
    c.rect(12, 46, 13, 50, dim); c.rect(98, 46, 99, 50, dim);                     // its brackets
    const std::vector<RGB> spines = {light, mix(light, teal, 0.5), mix(light, amber, 0.4), raised, mix(light, red, 0.35), mix(light, ink, 0.25)};
    for (int x = 11; x < 76;) {
        int w = int(rnd.randrange(5, 9)), hgt = int(rnd.randrange(20, 27));
        RGB spine = rnd.choice(spines);
        if (rnd.random() < 0.15 && x < 66) {                                      // one leaning on the next
            for (int n = 0; n < hgt; n++) { c.rect(x + n / 6, 41 - n, x + w + n / 6, 41 - n, spine); c.p(x + n / 6, 41 - n, dim); c.p(x + w + n / 6, 41 - n, dim); }
            x += w + 5;
            continue;
        }
        c.rect(x, 42 - hgt, x + w, 41, spine); c.frame(x, 42 - hgt, x + w, 41, dim);
        c.rect(x + 1, 46 - hgt, x + w - 1, 50 - hgt, mix(spine, ink, 0.25));        // the label, strokes for a title
        c.p(x + w / 2, 37, dim); c.p(x + w / 2, 39, dim);                           // the ring's rivets
        x += w + 1;
    }
    box(80, 30, 100, 41, alt); c.rect(82, 33, 98, 33, dim); c.rect(82, 36, 98, 36, dim); c.rect(82, 39, 98, 39, dim);   // tapes in their cases
    // the base unit, flat, the monitor on it: deep, its back running off behind
    box(34, 100, 96, 107, putty);
    c.rect(38, 103, 60, 104, ink);                                                // the drive's slot
    c.p(90, 103, hx("#2f9f5a")); c.rect(64, 105, 84, 105, puttyDark);
    int mx0 = 40, mx1 = 90, my0 = 60, my1 = 98;
    for (int n = 0; n < 12; n++) c.rect(mx1 + 1 + n, my0 + 3 + n / 2, mx1 + 1 + n, my1 - 3 - n / 2, mix(puttyDark, ink, 0.1 + n * 0.01));   // the tube's back
    box(mx0, my0, mx1, my1, putty);
    c.rect(mx0 + 16, my1 + 1, mx1 - 16, my1 + 1, puttyDark);                       // its foot
    int sx0 = mx0 + 5, sx1 = mx1 - 5, sy0 = my0 + 4, sy1 = my1 - 8;
    c.rect(sx0 - 1, sy0 - 1, sx1 + 1, sy1 + 1, ink);
    for (int y = sy0; y <= sy1; y++) for (int x = sx0; x <= sx1; x++) c.p(x, y, (x + y) % 2 ? hx("#5a6a6c") : hx("#3f4c4e"));   // the root's grey weave
    c.p(sx0, sy0, ink); c.p(sx1, sy0, ink); c.p(sx0, sy1, ink); c.p(sx1, sy1, ink);   // the glass's round corners
    c.p(mx1 - 6, my1 - 4, hx("#2f9f5a")); c.rect(mx0 + 5, my1 - 4, mx0 + 12, my1 - 4, puttyDark);
    auto window = [&](int x0, int y0, int x1, int y1) {                           // a window on the screen: a title bar, a white page
        c.rect(x0, y0, x1, y1, light); c.frame(x0, y0, x1, y1, ink);
        c.rect(x0 + 1, y0 + 1, x1 - 1, y0 + 2, teal);
    };
    window(sx0 + 2, sy0 + 2, sx0 + 22, sy0 + 17);                                 // a terminal: lines of made-up strokes, a cursor
    for (int n = 0; n < 4; n++) c.rect(sx0 + 4, sy0 + 6 + n * 3, sx0 + 6 + int(rnd.randrange(5, 15)), sy0 + 6 + n * 3, dim);
    c.rect(sx0 + 4, sy0 + 15, sx0 + 5, sy0 + 15, ink);
    window(sx1 - 14, sy0 + 2, sx1 - 2, sy0 + 15);                                 // the clock: a round face, its hands at ten past ten
    c.disc(sx1 - 8, sy0 + 10, 4, light);
    for (auto [tx, ty] : std::vector<std::pair<int, int>>{{sx1 - 8, sy0 + 6}, {sx1 - 4, sy0 + 10}, {sx1 - 8, sy0 + 14}, {sx1 - 12, sy0 + 10}}) c.p(tx, ty, dim);
    steps({{sx1 - 8, sy0 + 10}, {sx1 - 10, sy0 + 8}}, [&](int x, int y) { c.p(x, y, ink); });
    steps({{sx1 - 8, sy0 + 10}, {sx1 - 6, sy0 + 7}}, [&](int x, int y) { c.p(x, y, ink); });
    // the keyboard, the mouse on its pad with three buttons, its tail to the base unit
    box(36, 111, 84, 115, raised);
    for (int y = 112; y <= 114; y++) for (int x = 38; x < 83; x += 2) c.p(x + (y % 2), y, puttyDark);
    c.rect(96, 110, 116, 116, mix(teal, bg, 0.55)); c.frame(96, 110, 116, 116, mix(teal, ink, 0.3));
    box(102, 111, 109, 115, raised);
    c.p(103, 112, dim); c.p(105, 112, dim); c.p(107, 112, dim);                   // one, two, three
    steps({{105, 110}, {104, 108}, {98, 107}}, [&](int x, int y) { c.p(x, y, dim); });
    // the chair, pushed back, seen from behind
    box(52, 118, 78, 134, mix(teal, ink, 0.35));
    c.rect(63, 135, 66, 150, dim);
    c.rect(52, 151, 78, 152, dim);
    for (int wx : {52, 65, 78}) c.disc(wx, 154, 1, ink);
    // ---------------------------------------------------------------- right: the cabinet with its tape, the printer
    int cx0 = 250, cx1 = 312, cy0 = 34;
    box(cx0, cy0, cx1, FLOOR - 1, alt);
    box(cx0 + 4, cy0 + 4, cx1 - 4, cy0 + 40, mix(alt, ink, 0.55));               // the tape drive's dark window
    for (int cxr : {cx0 + 18, cx1 - 18}) {                                        // two reels, the tape between them
        c.disc(cxr, cy0 + 18, 10, mix(light, ink, 0.2)); c.disc(cxr, cy0 + 18, 7, mix(amber, ink, 0.5)); c.disc(cxr, cy0 + 18, 2, light);
        for (auto [ox, oy] : std::vector<std::pair<int, int>>{{0, -5}, {4, 3}, {-4, 3}}) c.p(cxr + ox, cy0 + 18 + oy, light);
    }
    steps({{cx0 + 18, cy0 + 28}, {cx0 + 26, cy0 + 35}, {cx1 - 26, cy0 + 35}, {cx1 - 18, cy0 + 28}}, [&](int x, int y) { c.p(x, y, mix(amber, ink, 0.6)); });
    box(cx0 + 4, cy0 + 44, cx1 - 4, cy0 + 56, raised);                           // the panel of lights and switches
    for (int n = 0; n < 12; n++) {
        RGB lamp = rnd.random() < 0.55 ? hx("#2f9f5a") : rnd.random() < 0.6 ? mix(amber, light, 0.3) : mix(alt, ink, 0.4);
        c.rect(cx0 + 8 + n * 4, cy0 + 47, cx0 + 9 + n * 4, cy0 + 48, lamp);
        c.rect(cx0 + 8 + n * 4, cy0 + 52, cx0 + 9 + n * 4, cy0 + 53, dim);
    }
    c.p(cx1 - 8, cy0 + 47, red);
    for (int y = cy0 + 62; y < FLOOR - 6; y += 3) c.rect(cx0 + 6, y, cx1 - 6, y, mix(alt, ink, 0.3));   // the vents below
    c.rect(cx0, FLOOR, cx1, FLOOR, dim);
    // the line printer beside it, fanfold paper out of its top and down into a box
    int px0 = 204, px1 = 244, py0 = 96;
    box(px0, py0, px1, FLOOR - 1, putty);
    box(px0 + 3, py0 + 3, px1 - 3, py0 + 12, mix(putty, ink, 0.6));              // its smoked lid
    c.rect(px0 + 5, py0 + 16, px0 + 12, py0 + 17, dim); c.p(px1 - 6, py0 + 16, hx("#2f9f5a"));
    RGB paper = light, bar = mix(light, hx("#7fb08a"), 0.45);
    for (int y = py0 - 16; y <= py0 + 2; y++) {
        c.rect(px0 + 7, y, px1 - 7, y, (y / 3) % 2 ? bar : paper);
        c.p(px0 + 7, y, faint); c.p(px1 - 7, y, faint);
        if (y % 2 == 0) { c.p(px0 + 8, y, faint); c.p(px1 - 8, y, faint); }      // the sprocket holes
    }
    c.rect(px0 + 7, py0 - 17, px1 - 7, py0 - 17, faint);
    box(px0 + 4, FLOOR + 6, px1 - 4, FLOOR + 22, mix(amber, light, 0.55));       // the box the paper folds into
    for (int n = 0; n < 5; n++) c.rect(px0 + 7, FLOOR + 4 - n, px1 - 7, FLOOR + 4 - n, n % 2 ? bar : paper);
    if (quiet) return c;
    // ---------------------------------------------------------------- the playful one
    // a pair of eyes on the screen, looking up at the cat
    window(sx0 + 3, sy1 - 12, sx0 + 19, sy1 - 2);
    for (int ex : {sx0 + 8, sx0 + 14}) { c.disc(ex, sy1 - 6, 2, light); c.frame(ex - 2, sy1 - 8, ex + 2, sy1 - 4, ink); c.p(ex + 1, sy1 - 8, ink); c.p(ex + 1, sy1 - 7, ink); }
    // the cat on top of the warm monitor, its tail down over the glass
    RGB black{24, 24, 27}, white{240, 240, 236};
    c.sprite(mx0 + 14, my0 - 12, {"..B.....B..", "..BB...BB..", "..BBBBBBB..", ".BBeBBBeBB.", ".BBBBpBBBB.", "..BBWWWBB..", "..BBWWWBB..", ".BBBWWWBBB.",
                                  ".BBBWWWBBB.", "BBBBWWWBBBB", "BBBBBBBBBBB", "BWWBBBBBWWB"},
             {{'B', black}, {'W', white}, {'e', hx("#9fd8a0")}, {'p', {230, 140, 150}}});
    steps({{mx0 + 25, my0 - 2}, {mx0 + 29, my0 + 2}, {mx0 + 30, my0 + 9}, {mx0 + 28, my0 + 15}, {mx0 + 30, my0 + 19}}, [&](int x, int y) { c.p(x, y, black); c.p(x + 1, y, black); });
    // a mug with steam, and a real mouse come to look at the other one
    box(88, 111, 93, 116, light); c.rect(89, 111, 92, 111, hx("#5a3c28")); c.frame(94, 112, 95, 115, faint);
    for (int n = 0; n < 6; n++) c.p(90 + pyround(std::sin(n * 1.1)), 109 - n, mix(bg, light, n % 2 ? 0.9 : 0.6));
    c.sprite(118, 113, {"..GG.", ".GGGG", "GGGGG"}, {{'G', mix(dim, bg, 0.2)}});
    c.p(123, 114, ink); c.p(117, 115, {230, 140, 150});
    steps({{118, 115}, {114, 117}, {111, 116}}, [&](int x, int y) { c.p(x, y, mix(dim, bg, 0.2)); });
    // a printout torn off, on the floor, and a moth at the window's light
    c.rect(196, FLOOR + 26, 214, FLOOR + 30, paper); c.rect(196, FLOOR + 28, 214, FLOOR + 28, bar); c.p(215, FLOOR + 30, faint);
    c.sprite(176, 52, {"#.#", "###", ".#."}, {{'#', dim}});
    return c;
}

// ================================================================================================ REDLINE: the rooftop
// A rooftop at night in the rain, the city below it: a big sign on a lattice of girders, its tubes in crimson strokes
// (made up, no words), a stairwell hut with a warm door and a yellow lamp, a water tank on stilts, an antenna with its red
// light, a line of washing, an air conditioner breathing; puddles on the tar that mirror the sign. The playful one: a
// robot on the parapet holds its umbrella over the cat beside it and gets rained on itself, a kitten looks out of a box
// by the warm vent, a pigeon sits on the sign. The quiet one: the roof alone, the umbrella left leaning on the parapet.
// The same roof at REDLINE's two sub-presets' hours (PRESETS D39): DAWNWATCH, sunrise, the rain over and the signs
// switched off, the robot folding its umbrella while the cat watches the sun come up; MIASMA, a fog over everything that
// only the signs' colour reaches through, the robot and the cat as silhouettes under the umbrella. REDLINE stays the
// picture the user chose, pixel for pixel (the night draws exactly what it drew before the other hours came).
enum class RoofHour { Night, Dawn, Fog };
struct Roof { RoofHour hour; RGB bg, fg, red, teal, yellow, cyan; };

inline Canvas rooftop(const Roof& L, bool quiet) {
    const RGB bg = L.bg, fg = L.fg, red = L.red, teal = L.teal, yellow = L.yellow, cyan = L.cyan;
    const bool dawn = L.hour == RoofHour::Dawn, fog = L.hour == RoofHour::Fog;
    const RGB sun = hx("#fff1d6"), peach = hx("#f4cdb8");
    const int WALL = 108, FLOOR = 124;
    PyRandom rnd(52);
    Canvas c(bg);
    auto hline = [&](int x0, int x1, int y, const RGB& col) { c.rect(x0, y, x1, y, col); };
    auto vline = [&](int x, int y0, int y1, const RGB& col) { c.rect(x, y0, x, y1, col); };
    // the sky: violet-black above, the city's crimson haze low down; at dawn lilac over peach and the sun coming up
    // over the far towers; in the fog a thicker haze of the signs' colour
    if (dawn) {
        c.sky(hx("#aea5c6"), peach, 112, 7);
        c.glow(106, 38, 114, 46, sun, 12, 0.22);                                  // left of the login panel, clear of the signs
        c.disc(110, 42, 10, mix(sun, peach, 0.25));
        c.disc(110, 42, 7, sun);
    } else
        c.sky(mix(bg, hx(fog ? "#2a2034" : "#1a0f24"), 0.6), mix(bg, red, fog ? 0.3 : 0.2), 112, 7);
    // the far city: towers across the whole width, low behind the middle, their windows in the four colours
    RGB far = mix(bg, hx("#2a1d38"), 0.55), farLit = mix(far, fg, 0.35);
    const std::vector<RGB> windows = {farLit, mix(far, cyan, 0.5), mix(far, teal, 0.5), mix(far, yellow, 0.45), mix(far, red, 0.5)};
    for (int x = -4; x < SW;) {
        int w = int(rnd.randrange(9, 20));
        bool mid = std::abs((x + w / 2.0) - 160) < 56;
        int top = mid ? int(rnd.randrange(72, 92)) : int(rnd.randrange(46, 80));
        c.rect(x, top, x + w, WALL, far);
        c.rect(x, top, x + w, top, mix(far, red, 0.25));
        for (int wy = top + 3; wy < WALL - 2; wy += 3)
            for (int wx = x + 2; wx < x + w - 1; wx += 2)
                if (rnd.random() < 0.16) c.p(wx, wy, rnd.choice(windows));
        x += w + int(rnd.randrange(0, 3));
    }
    // small far signs: vertical strips in teal, cyan and yellow
    const std::vector<std::tuple<int, int, int, RGB>> farSigns = {{132, 80, 14, teal}, {176, 84, 10, cyan}, {196, 70, 18, yellow}, {112, 76, 12, red}};
    for (auto [sx, sy, h, col] : farSigns) {                                       // off at dawn: no light, the tubes grey
        if (!dawn) c.glow(sx, sy, sx + 2, sy + h, col, 2, 0.2);
        c.rect(sx, sy, sx + 2, sy + h, dawn ? mix(far, col, 0.2) : mix(bg, col, 0.25));
        for (int y = sy + 1; y < sy + h; y += 2) c.p(sx + 1, y, dawn ? mix(far, col, 0.45) : col);
    }
    // the parapet: a low wall with a coping, wet on top
    c.rect(0, WALL, SW - 1, FLOOR - 1, mix(bg, fg, 0.09));
    hline(0, SW - 1, WALL, mix(bg, fg, 0.22));
    hline(0, SW - 1, WALL + 1, mix(bg, fg, 0.14));
    for (int x = 0; x < SW; x += 16) vline(x, WALL + 2, FLOOR - 1, mix(bg, fg, 0.06));
    // the roof: tar in big squares, a sheen of water
    RGB tar = mix(bg, fg, 0.045), seam = mix(bg, fg, 0.075);
    c.rect(0, FLOOR, SW - 1, SH - 1, tar);
    for (int y = FLOOR; y < SH; y++) {
        int row = (y - FLOOR) / 14;
        if ((y - FLOOR) % 14 == 0) hline(0, SW - 1, y, seam);
        for (int x = (row % 2) * 18; x < SW; x += 36) c.p(x, y, seam);
    }
    hline(0, SW - 1, FLOOR, mix(bg, fg, 0.03));
    // ---------------------------------------------------------------- left: the big sign on its lattice
    int bx0 = 16, bx1 = 96, by0 = 18, by1 = 74;
    RGB steel = mix(bg, fg, dawn ? 0.42 : 0.2), steelDk = mix(bg, fg, dawn ? 0.32 : 0.12);   // girders dark against a light sky
    for (int lx : {bx0 + 6, bx1 - 6}) {                                           // two legs down to the roof, braced
        c.rect(lx - 1, by1, lx + 1, FLOOR + 10, steelDk);
        vline(lx - 1, by1, FLOOR + 10, steel);
    }
    for (int y = by1 + 2; y < FLOOR + 4; y += 12) {
        steps({{bx0 + 7, y}, {bx1 - 7, y + 10}}, [&](int x, int yy) { c.p(x, yy, steelDk); });
        steps({{bx1 - 7, y}, {bx0 + 7, y + 10}}, [&](int x, int yy) { c.p(x, yy, steelDk); });
    }
    hline(bx0 + 4, bx1 - 4, by1 + 1, steel);
    const RGB board = dawn ? mix(mix(bg, fg, 0.62), red, 0.1) : mix(bg, red, 0.06);
    const RGB unlit = mix(board, red, 0.42);                                        // a tube switched off, in daylight
    c.rect(bx0, by0, bx1, by1, board);                                            // the board, dark, the tubes on it
    if (!dawn) c.glow(bx0, by0, bx1, by1, red, 5, 0.16);
    c.frame(bx0, by0, bx1, by1, dawn ? unlit : red);
    c.frame(bx0 + 2, by0 + 2, bx1 - 2, by1 - 2, dawn ? mix(board, red, 0.3) : mix(red, bg, 0.45));
    static const std::vector<Rows> TUBES = {                                       // made-up strokes, no letters: a bolt, a heart, a moon
        {"...##", "..##.", ".##..", "#####", "..##.", ".##..", "##..."},
        {".#.#.", "#####", "#####", ".###.", "..#..", ".....", "#####"},
        {"..###", ".##..", "##...", "##..#", "##...", ".##..", "..###"}};
    // a neon tube: each mark of the strokes k x k with a soft halo round it and a hot core
    auto tube = [&](int x0, int y0, const Rows& rows, const RGB& col, int k, bool lit = true) {
        auto on = [&](int i, int j) { return j >= 0 && j < int(rows.size()) && i >= 0 && i < int(rows[j].size()) && rows[j][i] == '#'; };
        if (lit)
            for (int j = 0; j < int(rows.size()); j++)
                for (int i = 0; i < int(rows[j].size()); i++)
                    if (on(i, j)) c.glow(x0 + i * k, y0 + j * k, x0 + i * k + k - 1, y0 + j * k + k - 1, col, 2, 0.12);
        for (int j = 0; j < int(rows.size()); j++)
            for (int i = 0; i < int(rows[j].size()); i++)
                if (on(i, j)) {
                    c.rect(x0 + i * k, y0 + j * k, x0 + i * k + k - 1, y0 + j * k + k - 1, col);
                    if (lit) c.p(x0 + i * k + k / 2, y0 + j * k + k / 2, mix(col, fg, 0.45));
                }
    };
    auto tubes = [&](const RGB& col, const RGB& flicker, bool lit) {
        for (int n = 0; n < 3; n++) {
            int gx = bx0 + 12 + n * 22, gy = by0 + 9;
            tube(gx, gy, TUBES[n], n == 1 && !quiet ? flicker : col, 3, lit);      // one tube flickers in the playful one
        }
    };
    if (dawn) tubes(unlit, unlit, false);
    else tubes(red, mix(red, bg, 0.4), true);
    for (int x = bx0 + 10; x < bx1 - 10; x += 5) c.rect(x, by1 - 9, x + 2, by1 - 8, dawn ? mix(board, red, 0.3) : mix(red, bg, 0.2));   // a line of small strokes below
    // ---------------------------------------------------------------- right: the stairwell hut, the tank, the antenna
    int hx0 = 250, hx1 = 302, hy0 = 82;
    RGB hut = mix(bg, fg, 0.13), hutDk = mix(bg, fg, 0.08);
    c.rect(hx0, hy0, hx1, FLOOR + 6, hut);
    c.rect(hx0 - 2, hy0 - 2, hx1 + 2, hy0, mix(bg, fg, 0.2));
    for (int y = hy0 + 4; y < FLOOR + 6; y += 5) hline(hx0 + 1, hx1 - 1, y, hutDk);
    int dx0 = 262, dx1 = 276;                                                     // the door, ajar, warm light spilling out
    c.rect(dx0, hy0 + 14, dx1, FLOOR + 6, hutDk);
    c.rect(dx0 + 2, hy0 + 16, dx1, FLOOR + 6, mix(yellow, bg, 0.35));
    c.rect(dx0 + 2, hy0 + 16, dx0 + 4, FLOOR + 6, mix(yellow, fg, 0.3));
    if (!dawn)                                                                    // in daylight the door's light does not reach the roof
        for (int y = FLOOR + 7; y < SH; y++) {
            int n = y - FLOOR - 7;
            for (int x = dx0 + 2 - n / 3; x <= dx1 + n / 2; x++) c.blend(x, y, yellow, 0.11 * (1 - double(n) / (SH - FLOOR - 7)));
        }
    c.rect(dx0 + 4, hy0 + 8, dx0 + 10, hy0 + 10, mix(bg, fg, 0.3));               // the lamp over the door, off at dawn
    c.rect(dx0 + 6, hy0 + 11, dx0 + 8, hy0 + 11, dawn ? mix(hut, yellow, 0.4) : yellow);
    if (!dawn) c.glow(dx0 + 6, hy0 + 11, dx0 + 8, hy0 + 11, yellow, 4, 0.22);
    int sx0 = 284, sx1 = 298;                                                     // a small cyan sign by the door: an arrow and a cup
    const RGB small = dawn ? mix(hut, cyan, 0.45) : cyan;
    if (!dawn) c.glow(sx0, hy0 + 14, sx1, hy0 + 24, cyan, 3, 0.2);
    c.frame(sx0, hy0 + 14, sx1, hy0 + 24, small);
    c.sprite(sx0 + 3, hy0 + 17, {"..#....", "####.##", "..#..#."}, {{'#', small}});
    // the water tank on its stilts, on the hut's roof
    int tx0 = 268, tx1 = 300, ty0 = 34, ty1 = 64;
    for (int lx : {tx0 + 3, tx1 - 3}) c.rect(lx, ty1, lx + 1, hy0 - 2, steelDk);
    steps({{tx0 + 4, ty1 + 2}, {tx1 - 3, hy0 - 3}}, [&](int x, int y) { c.p(x, y, steelDk); });
    c.rect(tx0, ty0, tx1, ty1, mix(bg, hx("#5a3a2a"), 0.6));
    for (int x = tx0 + 3; x < tx1; x += 4) vline(x, ty0 + 2, ty1, mix(bg, hx("#5a3a2a"), 0.4));
    for (int y : {ty0 + 6, ty1 - 6}) hline(tx0 - 1, tx1 + 1, y, steel);
    for (int k = 0; k <= 6; k++) hline(tx0 + 6 - k + 6, tx1 - 12 + k, ty0 - 6 + k, mix(bg, hx("#5a3a2a"), 0.5));   // its cone of a roof
    // the antenna, its light, and a line of washing from it to the tank
    int ax = 232;
    vline(ax, 18, WALL, steel);
    for (int y = 30; y < WALL; y += 14) hline(ax - 3, ax + 3, y, steelDk);
    c.rect(ax - 1, 15, ax + 1, 17, red);                                          // the one light still on at dawn
    c.glow(ax - 1, 15, ax + 1, 17, red, 4, dawn ? 0.14 : 0.3);
    std::vector<std::pair<int, int>> line;
    for (int x = ax + 1; x <= tx0 + 3; x++) line.push_back({x, 52 + int(4 * std::sin(double(x - ax) / (tx0 + 3 - ax) * PI))});
    for (auto [x, y] : line) c.p(x, y, mix(bg, fg, 0.3));
    const std::vector<RGB> cloths = {mix(teal, bg, 0.2), mix(yellow, bg, 0.25), mix(cyan, bg, 0.2), mix(fg, bg, 0.25)};
    for (size_t k = 4; k + 4 < line.size(); k += 8) {
        auto [x, y] = line[k];
        RGB col = cloths[(k / 8) % cloths.size()];
        c.rect(x, y + 1, x + 3, y + 5 + int(k / 8) % 2 * 2, col);
    }
    // the air conditioner on the roof, breathing
    int ux0 = 200, ux1 = 222, uy0 = 128, uy1 = 142;
    c.rect(ux0, uy0, ux1, uy1, mix(bg, fg, 0.2));
    c.frame(ux0, uy0, ux1, uy1, mix(bg, fg, 0.3));
    c.disc(ux0 + 8, uy0 + 7, 5, mix(bg, fg, 0.08));
    steps({{ux0 + 4, uy0 + 4}, {ux0 + 12, uy0 + 10}}, [&](int x, int y) { c.p(x, y, mix(bg, fg, 0.3)); });
    steps({{ux0 + 12, uy0 + 4}, {ux0 + 4, uy0 + 10}}, [&](int x, int y) { c.p(x, y, mix(bg, fg, 0.3)); });
    for (int y = uy0 + 3; y < uy1 - 1; y += 2) hline(ux0 + 15, ux1 - 2, y, mix(bg, fg, 0.12));
    for (int n = 0; n < 7; n++) c.blend(ux0 + 18 + pyround(1.5 * std::sin(n * 0.9)), uy0 - 2 - n * 2, fg, 0.18);   // steam off it
    // puddles that mirror the sign and the lamp, broken by the rain
    auto puddle = [&](int x0, int x1, int y0, int y1, const RGB& col, double t) {
        int cx = (x0 + x1) / 2, rx = (x1 - x0) / 2, cy = (y0 + y1) / 2, ry = std::max(1, (y1 - y0) / 2);
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) {
                double d = double((x - cx) * (x - cx)) / (rx * rx) + double((y - cy) * (y - cy)) / (ry * ry);
                if (d > 1) continue;
                c.blend(x, y, bg, 0.5);
                if (y % 3 != 1) c.blend(x + int(1.2 * std::sin(y * 1.7)), y, col, t);
            }
    };
    if (dawn) {                                                                   // the morning sky in them, and the sun
        puddle(18, 100, 136, 152, peach, 0.5);
        puddle(118, 170, 158, 168, hx("#aea5c6"), 0.4);
        puddle(240, 296, 150, 160, sun, 0.45);
    } else {
        puddle(18, 100, 136, 152, red, 0.34);
        puddle(118, 170, 158, 168, red, 0.14);
        puddle(240, 296, 150, 160, yellow, 0.2);
    }
    // the umbrella: open over the cat in the playful one, closed against the parapet in the quiet one
    RGB canopy = mix(red, bg, 0.1), canopyDk = mix(red, bg, 0.45);
    if (quiet) {
        steps({{186, FLOOR + 2}, {190, WALL + 2}}, [&](int x, int y) { c.p(x, y, canopyDk); c.p(x + 1, y, canopy); });
        c.p(190, WALL + 1, steel); c.p(185, FLOOR + 3, steel); c.p(184, FLOOR + 2, steel);
    }
    // the rain over everything: short slanted streaks, splashes on the roof; over at dawn, a drizzle in the fog
    RGB drop = mix(bg, hx("#c8b8e8"), 0.38);
    if (!dawn) {
        for (int n = 0; n < 260; n++) {
            int x = int(rnd.randrange(0, SW + 20)), y = int(rnd.randrange(0, SH));
            for (int k = 0; k < 4; k++) c.blend(x - k / 2, y + k, drop, fog ? 0.25 : 0.55);
        }
        for (int n = 0; n < 40; n++) {
            int x = int(rnd.randrange(4, SW - 4)), y = int(rnd.randrange(FLOOR + 4, SH - 2));
            if (fog) { c.blend(x, y - 1, drop, 0.4); continue; }
            c.p(x - 1, y, drop); c.p(x + 1, y, drop); c.p(x, y - 1, mix(drop, fg, 0.3));
        }
    }
    if (fog) {
        // the fog: thick over the city, thinner on the roof, in slow wisps; then the signs' light reaches through it
        const RGB mist = mix(bg, hx("#9a88ac"), 0.5);
        for (int y = 0; y < SH; y++)
            for (int x = 0; x < SW; x++) {
                double a = y < WALL ? 0.5 - 0.16 * double(y) / WALL : 0.3 - 0.18 * double(y - WALL) / (SH - WALL);
                a += 0.1 * std::sin(x * 0.045 + y * 0.11) * std::sin(y * 0.07 + x * 0.013);
                c.blend(x, y, mist, std::max(0.0, std::min(0.6, a)));
            }
        c.glow(bx0, by0, bx1, by1, red, 16, 0.1);
        tubes(mix(red, mist, 0.2), mix(red, mist, 0.55), false);
        c.frame(bx0, by0, bx1, by1, mix(red, mist, 0.3));
        for (auto [sx, sy, h, col] : farSigns) c.glow(sx, sy, sx + 2, sy + h, col, 6, 0.12);
        c.glow(ax - 1, 15, ax + 1, 17, red, 9, 0.22);
        c.glow(dx0 + 6, hy0 + 11, dx0 + 8, hy0 + 11, yellow, 9, 0.18);
        c.glow(sx0, hy0 + 14, sx1, hy0 + 24, cyan, 7, 0.12);
    }
    if (quiet) return c;
    // ---------------------------------------------------------------- the playful one
    RGB metal = fog ? mix(bg, fg, 0.05) : hx("#8c94a8"), metalDk = fog ? bg : hx("#565c6e");   // in the fog, silhouettes
    // the robot on the parapet, seen from behind, a drip on its head; its umbrella held out over the cat
    int rx = 198, ry = WALL - 16;
    c.sprite(rx, ry, {"....a....", "...aaa...", ".MMMMMMM.", ".MmmmmmM.", ".MMMMMMM.", "..MMMMM..", "MMMMMMMMM", "MMmmmmmMM", "MMMMMMMMM", "M.MMMMM.M", "M.MMMMM.M", "..MM.MM..",
                      "..MM.MM.."},
             {{'M', metal}, {'m', metalDk}, {'a', cyan}});
    c.glow(rx + 3, ry, rx + 5, ry + 1, cyan, 2, 0.3);
    if (!dawn) { c.p(rx + 2, ry + 1, drop); c.p(rx + 2, ry + 3, mix(drop, fg, 0.5)); }   // rain running off it
    steps({{rx + 9, ry + 7}, {rx + 14, ry + 2}, {rx + 20, ry - 6}}, [&](int x, int y) { c.p(x, y, metal); });   // its arm, out to the side
    int ux = rx + 26, uy = ry - 14;                                                // the canopy, a dome over the cat
    if (dawn) {
        // the rain is over: the umbrella held up beside it, half folded, the last drops falling off its tip
        int fx = rx + 20;
        vline(fx, ry - 30, ry - 4, steel);                                         // the shaft, its crook at the bottom
        c.p(fx + 1, ry - 3, steel); c.p(fx + 2, ry - 4, steel);
        for (int k = 0; k <= 16; k++) {                                            // the canopy, wrapped tight: a long thin spindle
            int y = ry - 27 + k, hw = k < 3 ? 0 : (k < 13 ? 1 : 0);
            hline(fx - hw, fx + hw, y, k % 4 == 1 ? canopyDk : canopy);
        }
        c.p(fx + 2, ry - 15, canopy); c.p(fx + 2, ry - 14, canopyDk);              // the strap not yet done up
        const RGB wet = mix(bg, hx("#6f86c8"), 0.6);
        c.p(fx, ry - 1, wet); c.p(fx + 1, ry + 3, wet);
    } else {
        for (int k = 0; k <= 12; k++) {
            int hw = int(std::sqrt(double(144 - (12 - k) * (12 - k))) * 1.3);
            hline(ux - hw, ux + hw, uy + k / 2, k % 4 == 3 ? canopyDk : canopy);
        }
        for (int x = ux - 15; x <= ux + 15; x += 5) c.p(x, uy + 7, canopyDk);
        vline(ux, uy - 2, uy + 14, steel);
        steps({{rx + 20, ry - 6}, {ux, uy + 14}}, [&](int x, int y) { c.p(x, y, steel); });
    }
    // the cat beside it, dry, from behind: ears, its back, the tail curled on the coping (at dawn, facing the sun)
    RGB ginger = fog ? mix(bg, fg, 0.07) : hx("#d8893a"), gingerDk = fog ? bg : hx("#9a5524");
    c.sprite(ux - 5, WALL - 13, {"B...B.", "BB.BB.", "BBBBB.", "BdBdB.", ".BBB..", "BBBBB.", "BdddBB", "BBBBBB", "BdddBB", "BBBBBB", ".BdddB", "BBBBBB", "BBBBBB"},
             {{'B', ginger}, {'d', gingerDk}});
    steps({{ux + 1, WALL - 1}, {ux + 5, WALL - 1}, {ux + 7, WALL - 3}, {ux + 6, WALL - 5}}, [&](int x, int y) { c.p(x, y, ginger); });
    const RGB rim = dawn ? sun : red;                                              // the sign's light on its ears, or the sun's
    c.p(ux - 4, WALL - 12, mix(rim, ginger, 0.5)); c.p(ux, WALL - 12, mix(rim, ginger, 0.5));
    // a kitten in a box by the warm vent, its eyes catching the lamp
    int kx = 180, ky = 134;
    c.rect(kx, ky, kx + 14, ky + 10, hx("#7a5a3a")); c.frame(kx, ky, kx + 14, ky + 10, hx("#5a4028"));
    c.rect(kx - 2, ky - 2, kx + 2, ky - 1, hx("#8a6a48")); c.rect(kx + 12, ky - 2, kx + 16, ky - 1, hx("#8a6a48"));   // its flaps
    c.sprite(kx + 4, ky - 5, {"G...G", "GGGGG", "GyGyG", "GGGGG"}, {{'G', hx("#8a8a92")}, {'y', yellow}});
    // a pigeon on the sign's top edge
    c.sprite(70, by0 - 5, {".gg..", "gggg.", ".gggg", "..g.g"}, {{'g', hx("#9aa0ac")}});
    c.p(70, by0 - 4, hx("#d08a3a"));
    return c;
}

inline Colours colours(const std::string& bg, const std::string& fg, const std::string& ac, const std::string& cr) { return {hx(bg), hx(fg), hx(ac), hx(cr)}; }
inline RidgePalette ridgePalette(const std::string& top, const std::string& low, const std::string& far, const std::string& near,
                                 const std::string& ink, const std::string& accent, const std::string& sun, bool night) {
    return {hx(top), hx(low), hx(far), hx(near), hx(ink), hx(accent), hx(sun), night};
}

// file name -> how to draw it, in family order: <stem>.png, the playful one (assets/locks.json names it with "greeter"),
// and <stem>-quiet.png, the preset's desktop picture (presets/<preset>.json, config.presetWallpaper). The colours are the
// presets' own (bg, fg, accent, critical); the stems are literal so tests/test_complete.py can read them.
inline std::vector<std::pair<std::string, std::function<pil::Image()>>> all() {
    std::vector<std::pair<std::string, std::function<pil::Image()>>> out;
    auto add = [&](const std::string& stem, const std::function<Canvas(bool)>& draw) {
        out.push_back({stem + ".png", [draw] { return draw(false).image(); }});
        out.push_back({stem + "-quiet.png", [draw] { return draw(true).image(); }});
    };
    add("vesper-supper", [](bool q) { return supper(hx("#111216"), hx("#e3ded4"), hx("#c2625c"), q); });
    add("lantern-supper", [](bool q) { return supper(hx("#0f1115"), hx("#dfe3e8"), hx("#8fa3bd"), q); });
    add("ashen-supper", [](bool q) { return supper(hx("#0c0c0d"), hx("#dedad3"), hx("#a8a29a"), q); });
    add("standard-servers", [](bool q) { return servers(colours("#16181d", "#ece6d8", "#f08a24", "#ff6b5e"), q); });
    add("warden-servers", [](bool q) { return servers(colours("#12131b", "#e6e7f2", "#8e9cff", "#ff6b7a"), q); });
    add("carbon-servers", [](bool q) { return servers(colours("#141516", "#e7e8e6", "#4fd1a1", "#ff6b5e"), q); });
    add("porcelain-teahouse", [](bool q) { return teahouse(colours("#ede8df", "#2b2924", "#c4420a", "#c62828"), q); });
    add("lichen-teahouse", [](bool q) { return teahouse(colours("#e2e9e5", "#1f2b28", "#1f6f66", "#c62828"), q); });
    add("raku-teahouse", [](bool q) { return teahouse(colours("#1d1b19", "#f0ebe2", "#e0662a", "#ff6b5e"), q); });
    add("sky-glass-ridges", [](bool q) {
        return ridges(ridgePalette("#8cc8ef", "#eaf4fc", "#b4cfe6", "#21445a", "#0f2236", "#9fd3f5", "#fff6d8", false), q);
    });
    add("lagoon-ridges", [](bool q) {
        return ridges(ridgePalette("#a8dccb", "#eef9f5", "#b2d8cc", "#174a40", "#0e2b27", "#8ee6cf", "#fffbe6", false), q);
    });
    add("starglass-ridges", [](bool q) {
        return ridges(ridgePalette("#0b1228", "#1f3160", "#2a3d70", "#0a1326", "#060b18", "#7fd0ff", "#e8f1ff", true), q);
    });
    add("ghost-neon", [](bool q) { return neon("ghost", colours("#050505", "#ececec", "#f0f0f0", "#ff3b3b"), q); });
    add("abyssal-neon", [](bool q) { return neon("abyssal", colours("#030809", "#c9fff1", "#3cffd0", "#ff4b4b"), q); });
    add("tungsten-neon", [](bool q) { return neon("tungsten", colours("#080604", "#ffe2b0", "#ffb000", "#ff3b3b"), q); });
    add("slab-workspace-workshop", [](bool q) { return workshop(colours("#1b1b1e", "#d7d7dc", "#8f7bff", "#ff5c5c"), q); });
    add("oxide-workshop", [](bool q) { return workshop(colours("#111112", "#dcdcdf", "#e5483f", "#ffb020"), q); });
    add("brass-workshop", [](bool q) { return workshop(colours("#26241f", "#efe7cc", "#4fb8ac", "#ff5c5c"), q); });
    add("looking-glass-garden", [](bool q) { return wonderland(colours("#120d1d", "#f4ecd8", "#e87bf2", "#ff4769"), hx("#e6b84d"), false, q); });
    add("tea-party-garden", [](bool q) { return wonderland(colours("#0b1918", "#f3efe2", "#4be3b5", "#ff5470"), hx("#f0be52"), false, q); });
    add("red-court-garden", [](bool q) { return wonderland(colours("#f4eee1", "#181219", "#b81d3a", "#d41936"), hx("#c9962c"), true, q); });
    add("attache-office", [](bool q) { return attache(q); });
    add("bento-train", [](bool q) { return bento(q); });
    add("memo-cubicle", [](bool q) { return memo(q); });
    add("halcyon-lab", [](bool q) { return halcyon(q); });
    add("redline-rooftop", [](bool q) {
        return rooftop({RoofHour::Night, hx("#0c0a10"), hx("#f2eef6"), hx("#ff2a55"), hx("#19b39b"), hx("#f2d43a"), hx("#46b8ff")}, q);
    });
    add("dawnwatch-rooftop", [](bool q) {
        return rooftop({RoofHour::Dawn, hx("#d3cad8"), hx("#1a1420"), hx("#c4123f"), hx("#0c7f6e"), hx("#c8962a"), hx("#2f5fa8")}, q);
    });
    add("miasma-rooftop", [](bool q) {
        return rooftop({RoofHour::Fog, hx("#17131c"), hx("#ddd3e6"), hx("#e040fb"), hx("#b8e04a"), hx("#f0a35e"), hx("#8fa8ff")}, q);
    });
    return out;
}

}  // namespace scenes
