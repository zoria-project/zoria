// assets.cpp — revish-assets: ReviSH's own pictures, drawn procedurally (nothing copied from any game, vendor or stock
// library). The successor of scripts/build-wallpapers.py, build-cursor.py and build-pixel-icons.py (PRESETS D32, phase
// three): the same drawing, through Pillow's own algorithms (pil.hpp) and Python's random numbers (pyrandom.hpp), so
// every picture comes out pixel for pixel as the Python drew it.
//
//   revish-assets wallpapers [OUT_DIR] [NAME ...]    default assets/wallpapers; NAME e.g. sky-glass.png
//   revish-assets cursor [OUT_DIR]                   SKY GLASS's cursors, default assets/cursors/revish-sky-glass
//   revish-assets cursor NAME [OUT_DIR]              a plain theme (porcelain, progman, ...), default assets/cursors/revish-NAME
//   revish-assets pixel-icons [OUT_DIR]              default assets/pixel-icons
//   revish-assets app-icons [OUT_DIR]               NOX's pixel logo, default assets/app-icons
//   revish-assets nox-cat [OUT_DIR]                 NOX's mascot, four 32 x 32 frames, default assets/nox
//   revish-assets sounds [OUT_DIR]                   the interface sounds (sounds.hpp), default assets/sounds
//   revish-assets sound-demo FILE.wav                all of them in a row, to listen to
//   --force                                          write every file, also those whose pixels are already the same
//   --check                                          write nothing: say which files differ from what would be drawn
//
// A picture whose pixels equal the file already there is left alone, so a rebuild does not touch what did not change.
// The wallpapers' grain is Pillow's effect_noise, which draws from the C library's rand(). In the Python builder that was
// one stream for the whole run, so a picture's grain depended on which others were drawn with it; here each picture
// starts the stream where the run that drew the picture in the tree had it (NOISE_BEFORE), so every picture comes out
// the same whichever are drawn.
#include "pil.hpp"
#include "pyrandom.hpp"
#include "scenes.hpp"
#include "sounds.hpp"

#include <QImage>

#include <unistd.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <string>

namespace fs = std::filesystem;
using namespace pil;

static bool force = false, checkOnly = false;
static int mismatches = 0;
static void mismatch(const fs::path& path) { printf("DIFF %s\n", path.c_str()); mismatches++; }
static void makeDirs(const fs::path& dir) { if (!checkOnly) fs::create_directories(dir); }
static const int W = 1920, H = 1080;
using C3 = std::array<int, 3>;
static Ink rgba(const C3& c, int a = 255) { return ink(c[0], c[1], c[2], a); }

// ------------------------------------------------------------------------------------------------ output
static QImage toQImage(const Image& im) {
    if (im.mode == L) {
        QImage q(im.w, im.h, QImage::Format_Grayscale8);
        for (int y = 0; y < im.h; y++) memcpy(q.scanLine(y), im.at(0, y), im.w);
        return q;
    }
    QImage q(im.w, im.h, im.mode == RGBA ? QImage::Format_RGBA8888 : QImage::Format_RGB888);
    for (int y = 0; y < im.h; y++) {
        uchar* line = q.scanLine(y);
        for (int x = 0; x < im.w; x++) {
            const uint8_t* p = im.at(x, y);
            if (im.mode == RGBA) memcpy(line + x * 4, p, 4);
            else memcpy(line + x * 3, p, 3);
        }
    }
    return q;
}
// writes the PNG unless the file there already has exactly these pixels
static void save(const Image& im, const fs::path& path) {
    QImage q = toQImage(im);
    if (checkOnly) {
        QImage old(QString::fromStdString(path.string()));
        if (old.isNull() || old.convertToFormat(q.format()) != q) mismatch(path);
        return;
    }
    if (!force && fs::exists(path)) {
        QImage old(QString::fromStdString(path.string()));
        if (!old.isNull() && old.convertToFormat(q.format()) == q) { printf("%s  (unchanged)\n", path.c_str()); return; }
    }
    if (!q.save(QString::fromStdString(path.string()), "PNG")) { fprintf(stderr, "revish-assets: cannot write %s\n", path.c_str()); exit(1); }
    printf("%s\n", path.c_str());
}
static void saveBytes(const std::string& data, const fs::path& path) {
    if ((!force || checkOnly) && fs::exists(path)) {
        std::ifstream f(path, std::ios::binary);
        std::string old((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        if (old == data) return;
    }
    if (checkOnly) { mismatch(path); return; }
    std::ofstream(path, std::ios::binary | std::ios::trunc).write(data.data(), data.size());
}
static void link(const fs::path& dir, const std::string& alias, const std::string& target) {
    fs::path p = dir / alias;
    std::error_code ec;
    if (fs::is_symlink(p) && fs::read_symlink(p, ec) == target) return;
    if (checkOnly) { mismatch(p); return; }
    if (fs::is_symlink(p) || fs::exists(p)) fs::remove(p);
    fs::create_symlink(target, p);
}

// ============================================================================================== wallpapers
static Ink lerp(const C3& a, const C3& b, double t) {
    int c[3];
    for (int i = 0; i < 3; i++) c[i] = (int)nearbyint(a[i] + (b[i] - a[i]) * t);
    return ink(c[0], c[1], c[2]);
}

static Image vgradient(const std::vector<std::pair<double, C3>>& stops) {
    Image img = make(RGB, W, H);
    Draw d(img);
    for (int y = 0; y < H; y++) {
        double t = double(y) / (H - 1);
        for (size_t i = 0; i + 1 < stops.size(); i++) {
            double t0 = stops[i].first, t1 = stops[i + 1].first;
            if (t0 <= t && t <= t1) {
                d.line({{0, y}, {W, y}}, lerp(stops[i].second, stops[i + 1].second, (t - t0) / (t1 - t0)));
                break;
            }
        }
    }
    return img;
}

// soft radial light as an RGBA layer
static Image glow(int cx, int cy, int R, const C3& color, double strength) {
    Image layer = make(RGBA, W, H);
    Draw d(layer);
    for (int r = R; r > 0; r -= 6) {
        int a = int(255 * strength * std::pow(1 - double(r) / R, 2.0));
        d.ellipse(cx - r, cy - r, cx + r, cy + r, rgba(color, a));
    }
    return gaussianBlur(layer, 14);
}

static Image hills(const Image& img, double base, int amp, const C3& color, int seed, int wl) {
    PyRandom rnd(seed);
    double ph[3];
    for (double& p : ph) p = rnd.uniform(0, 6.28);
    Image layer = make(RGBA, W, H);
    Draw d(layer);
    Pts pts;
    for (int x = 0; x < W + 8; x += 8) {
        double y = base + amp * (std::sin(double(x) / wl + ph[0]) * 0.6 + std::sin(double(x) / (wl * 0.43) + ph[1]) * 0.3 +
                                 std::sin(double(x) / (wl * 2.1) + ph[2]) * 0.4);
        pts.push_back({x, y});
    }
    Pts poly = pts;
    poly.push_back({W, H});
    poly.push_back({0, H});
    d.polygon(poly, rgba(color));
    // lit crest: a lighter band along the top edge
    Image crest = make(L, W, H);
    Draw(crest).line(pts, gray(255), 26);
    crest = gaussianBlur(crest, 14);
    Image light = make(RGBA, W, H, ink(std::min(255, color[0] + 55), std::min(255, color[1] + 55), std::min(255, color[2] + 55)));
    putalpha(light, point(multiply(crest, channel(layer, 3)), [](int v) { return v / 2; }));
    Image out = alphaComposite(convert(img, RGBA), layer);
    return alphaComposite(out, light);
}

static void bubble(Image& img, int x, int y, int r, const C3& tint) {
    Image layer = make(RGBA, r * 2 + 8, r * 2 + 8);
    Draw d(layer);
    int c = r + 4;
    d.ellipse(c - r, c - r, c + r, c + r, rgba(tint, 36), ink(255, 255, 255, 140), 2);
    d.ellipse(c - r * 0.62, c - r * 0.78, c - r * 0.1, c - r * 0.36, ink(255, 255, 255, 120));    // highlight
    d.arc(c - r * 0.8, c - r * 0.8, c + r * 0.8, c + r * 0.8, 20, 110, ink(255, 255, 255, 90), 2);
    alphaCompositeAt(img, gaussianBlur(layer, 0.7f), int(x - c), int(y - c));
}

// a soft coloured light; only the mask is blurred (blurring RGBA would drag the colour towards black)
static Image blob(const Image& img, int cx, int cy, int r, const C3& color, int alpha) {
    Image mask = make(L, W, H);
    Draw(mask).ellipse(cx - r, cy - r, cx + r, cy + r, gray(alpha));
    mask = gaussianBlur(mask, float(r * 0.55));
    Image layer = make(RGBA, W, H, rgba(color));
    putalpha(layer, mask);
    return alphaComposite(convert(img, RGBA), layer);
}

// a whisper of noise, so wide soft gradients do not band on an 8-bit screen
static Image grain(const Image& img, int amount) {
    Image noise = point(resize(effectNoise(W / 2, H / 2, 64), W, H), [amount](int v) { return 128 + double((v - 128) * amount) / 64; });
    return overlay(convert(img, RGB), merge3(noise));
}

static Image aero() {
    Image img = vgradient({{0, {28, 112, 214}}, {0.45, {92, 172, 240}}, {0.62, {190, 228, 250}}, {1, {230, 245, 255}}});
    img = alphaComposite(convert(img, RGBA), glow(1500, 230, 420, {255, 255, 255}, 0.85));
    img = alphaComposite(img, glow(1500, 230, 120, {255, 244, 200}, 0.9));
    PyRandom rnd(7);                                          // soft clouds
    Image clouds = make(RGBA, W, H);
    Draw cd(clouds);
    for (int i = 0; i < 26; i++) {
        long long cx = rnd.randint(0, W);
        long long cy = rnd.randint(60, 520);
        for (int k = 0; k < 7; k++) {
            long long r = rnd.randint(40, 120);
            long long ox = rnd.randint(-120, 120);
            long long oy = rnd.randint(-22, 22);
            cd.ellipse(cx + ox - r, cy + oy - r * 0.45, cx + ox + r, cy + oy + r * 0.45, ink(255, 255, 255, 40));
        }
    }
    img = alphaComposite(img, gaussianBlur(clouds, 26));
    img = hills(img, 720, 70, {122, 196, 86}, 1, 260);
    img = hills(img, 800, 60, {82, 164, 64}, 2, 200);
    img = hills(img, 900, 50, {46, 126, 52}, 3, 330);
    for (int i = 0; i < 46; i++) {
        int size = rnd.choice(std::vector<int>{8, 10, 14, 18, 26, 38, 56});
        int r = int(size * rnd.uniform(0.8, 1.3));
        long long x = rnd.randint(40, W - 40);
        long long y = rnd.randint(120, H - 60);
        C3 tint = rnd.choice(std::vector<C3>{{120, 200, 255}, {140, 255, 220}, {255, 255, 255}});
        bubble(img, int(x), int(y), r, tint);
    }
    return convert(img, RGB);
}

// PORCELAIN: pale cool paper with a few large, soft pastel lights (blue, pink, peach); no objects
static Image porcelain() {
    Image img = convert(vgradient({{0, {240, 242, 248}}, {1, {222, 227, 238}}}), RGBA);
    struct B { int cx, cy, r; C3 c; int a; };
    for (const B& b : {B{1500, 260, 520, {150, 190, 255}, 150}, B{360, 780, 560, {255, 190, 215}, 120}, B{1180, 900, 480, {255, 214, 170}, 110},
                       B{700, 200, 360, {190, 170, 255}, 90}})
        img = blob(img, b.cx, b.cy, b.r, b.c, b.a);
    return convert(img, RGB);
}

// AURORA GLASS: deep indigo night with faint stars and two curtains of green and violet light
static Image aurora() {
    Image img = convert(vgradient({{0, {8, 12, 38}}, {0.6, {16, 24, 72}}, {1, {11, 16, 48}}}), RGBA);
    PyRandom rnd(8);
    Draw d(img);
    for (int i = 0; i < 260; i++) {
        long long x = rnd.randrange(W);
        long long y = rnd.randrange(int(H * 0.7));
        long long a = rnd.randrange(60, 200);
        d.point(x, y, ink(220, 230, 255, int(a)));
    }
    struct Curtain { C3 hue; double base, phase; };
    for (const Curtain& c : {Curtain{{92, 255, 195}, 0.46, 0.0}, Curtain{{181, 124, 255}, 0.58, 1.7}}) {
        Image layer = make(RGBA, W, H);
        Draw ld(layer);
        for (int x = -30; x < W + 30; x += 4) {
            double t = double(x) / W;
            double y = H * c.base + std::sin(t * 6.3 + c.phase) * 70 + std::sin(t * 15 + c.phase) * 22;
            ld.line({{x, y - 330}, {x, y + 80}}, rgba(c.hue, 64), 5);
            ld.line({{x, y - 90}, {x, y + 40}}, rgba(c.hue, 96), 5);
        }
        img = alphaComposite(img, gaussianBlur(layer, 26));
    }
    return convert(img, RGB);
}

// NEON NOIR: dark violet city at night, a magenta-to-cyan horizon, a receding grid, wet streaks of rain
static Image neon() {
    Image img = convert(vgradient({{0, {9, 4, 22}}, {0.55, {20, 8, 44}}, {1, {11, 6, 20}}}), RGBA);
    img = alphaComposite(img, glow(W / 2, int(H * 0.56), 760, {255, 43, 214}, 0.5));
    img = alphaComposite(img, glow(int(W * 0.72), int(H * 0.5), 520, {0, 240, 255}, 0.35));
    PyRandom rnd(9);
    Image sky = make(RGBA, W, H);
    Draw d(sky);
    const int ground = int(H * 0.62);
    long long x = 0;
    while (x < W) {                                           // a skyline of plain towers with lit edges
        long long w = rnd.randrange(60, 150);
        long long h = rnd.randrange(160, 520);
        long long top = ground - h;
        d.rectangle(x, top, x + w, ground, ink(12, 6, 26, 255));
        d.line({{double(x), double(top)}, {double(x + w), double(top)}}, ink(255, 43, 214, 200), 2);
        d.line({{double(x + w), double(top)}, {double(x + w), double(ground)}}, ink(0, 240, 255, 110), 1);
        for (long long wy = top + 18; wy < ground - 12; wy += 26)
            for (long long wx = x + 10; wx < x + w - 10; wx += 20)
                if (rnd.random() < 0.18) {
                    Ink lit = rnd.random() < 0.5 ? ink(255, 214, 120, 200) : ink(0, 240, 255, 200);
                    d.rectangle(wx, wy, wx + 7, wy + 10, lit);
                }
        x += w + rnd.randrange(4, 22);
    }
    img = alphaComposite(img, sky);
    Image street = make(RGBA, W, H);
    Draw s(street);
    s.rectangle(0, ground, W, H, ink(10, 4, 20, 255));
    for (int i = -18; i < 19; i++)                            // converging grid
        s.line({{W / 2.0 + i * 60, double(ground)}, {W / 2.0 + i * 340, double(H)}}, ink(255, 43, 214, 70), 1);
    for (int k = 1; k < 14; k++) {
        double y = ground + (H * 0.38) * std::pow(k / 13.0, 2.0);
        s.line({{0, y}, {W, y}}, ink(0, 240, 255, 55), 1);
    }
    img = alphaComposite(img, street);
    Image rain = make(RGBA, W, H);
    Draw r(rain);
    for (int i = 0; i < 420; i++) {
        long long x0 = rnd.randrange(W);
        long long y0 = rnd.randrange(H);
        long long a = rnd.randrange(14, 40);
        r.line({{double(x0), double(y0)}, {double(x0 - 9), double(y0 + 54)}}, ink(190, 200, 255, int(a)), 1);
    }
    return convert(alphaComposite(img, rain), RGB);
}

// POLAR LIGHT: a pale arctic morning: haze, three soft ridges in blue-grey, a faint low sun
static Image polar() {
    Image img = convert(vgradient({{0, {236, 243, 249}}, {0.6, {226, 236, 244}}, {1, {214, 227, 238}}}), RGBA);
    img = alphaComposite(img, glow(int(W * 0.78), int(H * 0.34), 420, {255, 255, 255}, 0.7));
    struct R { double base; int amp; C3 col; int seed, wl; };
    for (const R& r : {R{0.62, 70, {214, 226, 237}, 1, 900}, R{0.72, 90, {200, 216, 231}, 2, 700}, R{0.84, 60, {186, 205, 224}, 3, 520}})
        img = hills(img, r.base * H, r.amp, r.col, r.seed, r.wl);
    return convert(img, RGB);
}

// BLACK/RED: near-black with a quiet vertical vignette and one thin red rule low on the screen
static Image bsd() {
    Image img = convert(vgradient({{0, {14, 14, 14}}, {1, {8, 8, 8}}}), RGBA);
    Draw d(img);
    d.line({{0, int(H * 0.86)}, {W, int(H * 0.86)}}, ink(171, 43, 40, 90), 1);
    d.rectangle(int(W * 0.08), int(H * 0.86) - 6, int(W * 0.08) + 64, int(H * 0.86) + 6, ink(171, 43, 40, 255));
    return convert(img, RGB);
}

// STANDARD: a quiet dusk in the preset's own blues
static Image standard() {
    Image img = convert(vgradient({{0, {26, 31, 44}}, {0.55, {20, 23, 31}}, {1, {14, 16, 21}}}), RGBA);
    struct B { int cx, cy, r; C3 c; int a; };
    for (const B& b : {B{1480, 230, 620, {110, 150, 235}, 120}, B{1700, 80, 300, {160, 195, 255}, 80}, B{330, 860, 560, {96, 86, 190}, 70},
                       B{900, 520, 700, {40, 60, 110}, 60}})
        img = blob(img, b.cx, b.cy, b.r, b.c, b.a);
    return grain(img, 5);
}

// MAXIMALIST (now GHOST's former look): the monochrome deck with a sighting reticle and a column of data bars
static Image maximalist() {
    Image img = make(RGB, W, H, ink(5, 5, 5));
    Draw d(img);
    for (int x = 0; x < W; x += 40) d.line({{x, 0}, {x, H}}, x % 200 ? ink(13, 13, 13) : ink(21, 21, 21));
    for (int y = 0; y < H; y += 40) d.line({{0, y}, {W, y}}, y % 200 ? ink(13, 13, 13) : ink(21, 21, 21));
    const int cx = 1360, cy = 470;
    struct Ring { int r; C3 c; };
    for (const Ring& g : {Ring{90, {58, 58, 58}}, Ring{150, {40, 40, 40}}, Ring{240, {34, 34, 34}}, Ring{370, {26, 26, 26}}})
        d.ellipse(cx - g.r, cy - g.r, cx + g.r, cy + g.r, std::nullopt, rgba(g.c), 1);
    const double tau = 6.283185307179586;
    for (int i = 0; i < 72; i++) {                            // ticks round the second ring, every ninth longer
        double a = i * tau / 72;
        int r0 = 150, r1 = i % 9 == 0 ? 172 : 158;
        d.line({{cx + r0 * std::cos(a), cy + r0 * std::sin(a)}, {cx + r1 * std::cos(a), cy + r1 * std::sin(a)}}, ink(70, 70, 70));
    }
    struct Arc { int start, end, r; };
    for (const Arc& a : {Arc{200, 285, 240}, Arc{20, 70, 240}, Arc{110, 160, 370}, Arc{300, 330, 370}})
        d.arc(cx - a.r - 6, cy - a.r - 6, cx + a.r + 6, cy + a.r + 6, float(a.start), float(a.end), ink(120, 120, 120), 2);
    d.line({{cx - 420, cy}, {cx - 100, cy}}, ink(48, 48, 48));
    d.line({{cx + 100, cy}, {cx + 420, cy}}, ink(48, 48, 48));
    d.line({{cx, cy - 420}, {cx, cy - 100}}, ink(48, 48, 48));
    d.line({{cx, cy + 100}, {cx, cy + 420}}, ink(48, 48, 48));
    d.rectangle(cx - 3, cy - 3, cx + 3, cy + 3, std::nullopt, ink(200, 200, 200));
    PyRandom rnd(27);
    for (int i = 0; i < 26; i++) {                            // a column of short data bars
        int y = 230 + i * 18;
        int w = rnd.choice(std::vector<int>{24, 40, 64, 96, 130, 180});
        int shade = i % 7 ? 70 : 150;
        d.rectangle(120, y, 120 + w, y + 7, ink(shade, shade, shade));
    }
    struct Corner { int x, y, sx, sy; };
    for (const Corner& c : {Corner{40, 40, 1, 1}, Corner{W - 41, 40, -1, 1}, Corner{40, H - 41, 1, -1}, Corner{W - 41, H - 41, -1, -1}}) {
        d.line({{c.x, c.y}, {c.x + 36 * c.sx, c.y}}, ink(90, 90, 90), 2);
        d.line({{c.x, c.y}, {c.x, c.y + 36 * c.sy}}, ink(90, 90, 90), 2);
    }
    return img;
}

// PROGMAN: a small repeating weave in slate greys, crisp to the pixel
static Image progman() {
    Image tile = make(RGB, 16, 16, ink(132, 140, 158));
    Draw d(tile);
    Ink hi = ink(152, 160, 178), lo = ink(112, 120, 138);
    for (int k = 0; k < 16; k += 4) {                         // an over-under weave of two-pixel threads
        d.line({{0, k}, {7, k}}, hi);
        d.line({{8, k + 2}, {15, k + 2}}, hi);
        d.line({{k, 8}, {k, 15}}, lo);
        d.line({{k + 2, 0}, {k + 2, 7}}, lo);
    }
    Image img = make(RGB, W, H);
    for (int x = 0; x < W; x += 16)
        for (int y = 0; y < H; y += 16) paste(img, tile, x, y);
    return img;
}

// SLAB WORKSPACE (former): graphite slabs leaning on one another, light upper-left edges and dark lower-right ones
static Image slab() {
    Image img = vgradient({{0, {92, 92, 92}}, {1, {58, 58, 58}}});
    Draw d(img);
    struct S { int x0, y0, x1, y1; C3 f; };
    for (const S& s : {S{1180, 210, 1620, 860, {78, 78, 78}}, S{1380, 330, 1800, 940, {70, 70, 70}}, S{1020, 420, 1360, 900, {84, 84, 84}}}) {
        d.rectangle(s.x0, s.y0, s.x1, s.y1, rgba(s.f));
        d.line({{s.x0, s.y0}, {s.x1, s.y0}}, ink(118, 118, 118), 3);
        d.line({{s.x0, s.y0}, {s.x0, s.y1}}, ink(118, 118, 118), 3);
        d.line({{s.x0, s.y1}, {s.x1, s.y1}}, ink(40, 40, 40), 3);
        d.line({{s.x1, s.y0}, {s.x1, s.y1}}, ink(40, 40, 40), 3);
    }
    return img;
}

// ----------------------------------------------------------------- the retrofuture families (PRESETS D34)
// STANDARD, mission console: a blue-black field, three faint orbits, one orange marker, a warm planet's rim low right
static Image mission() {
    Image img = convert(vgradient({{0, {24, 27, 34}}, {0.6, {20, 22, 28}}, {1, {14, 15, 19}}}), RGBA);
    img = blob(img, 1750, 1180, 700, {240, 138, 36}, 46);
    Draw d(img);
    struct O { int cx, cy, rx, ry; C3 c; };
    for (const O& o : {O{1180, 420, 900, 260, {44, 49, 60}}, O{1100, 470, 640, 180, {52, 58, 70}}, O{1240, 380, 1180, 360, {36, 40, 50}}})
        d.ellipse(o.cx - o.rx, o.cy - o.ry, o.cx + o.rx, o.cy + o.ry, std::nullopt, rgba(o.c), 2);
    double a = 208 * (M_PI / 180.0);
    double mx = 1100 + 640 * std::cos(a), my = 470 + 180 * std::sin(a);
    d.ellipse(mx - 7, my - 7, mx + 7, my + 7, ink(240, 138, 36, 255));
    d.ellipse(mx - 15, my - 15, mx + 15, my + 15, std::nullopt, ink(240, 138, 36, 120), 2);
    return grain(img, 5);
}

// PORCELAIN, a ceramic appliance: warm glazed white, a panel of soft vertical ribs, one small orange signal dot
static Image ceramic() {
    Image img = convert(vgradient({{0, {246, 242, 235}}, {1, {230, 224, 212}}}), RGBA);
    Draw d(img);
    const int x0 = 1260, y0 = 140, y1 = 940;
    for (int i = 0; i < 22; i++) {
        int x = x0 + i * 26;
        d.roundedRectangle(x, y0, x + 14, y1, 7, ink(236, 230, 219, 255));
        d.line({{x + 1, y0 + 8}, {x + 1, y1 - 8}}, ink(250, 248, 243, 255), 2);
        d.line({{x + 13, y0 + 8}, {x + 13, y1 - 8}}, ink(214, 207, 193, 255), 2);
    }
    d.ellipse(170, 160, 196, 186, ink(196, 66, 10, 255));
    return grain(img, 3);
}

// SKY GLASS, liquid sky: a deep sky, two great glass bubbles with light rims, smaller ones rising, light on the water
static Image liquidSky() {
    Image img = convert(vgradient({{0, {8, 52, 98}}, {0.55, {24, 110, 186}}, {0.82, {104, 178, 230}}, {1, {40, 120, 190}}}), RGBA);
    img = alphaComposite(img, glow(1500, 160, 420, {230, 246, 255}, 0.55));
    struct G { int cx, cy, r; };
    for (const G& g : {G{420, 360, 300}, G{1580, 760, 220}}) {
        Image layer = make(RGBA, W, H);
        Draw d(layer);
        d.ellipse(g.cx - g.r, g.cy - g.r, g.cx + g.r, g.cy + g.r, ink(150, 210, 250, 60), ink(230, 246, 255, 200), 3);
        d.arc(g.cx - g.r + 30, g.cy - g.r + 30, g.cx + g.r - 30, g.cy + g.r - 30, 200, 260, ink(255, 255, 255, 220), 10);
        img = alphaComposite(img, gaussianBlur(layer, 1));
    }
    PyRandom rnd(14);
    for (int i = 0; i < 26; i++) {
        long long x = rnd.randint(80, W - 80);
        long long y = rnd.randint(500, H - 60);
        long long r = rnd.randint(8, 34);
        bubble(img, int(x), int(y), int(r), {220, 240, 255});
    }
    Image band = make(RGBA, W, H);
    Draw(band).rectangle(0, 930, W, 960, ink(230, 246, 255, 70));
    img = alphaComposite(img, gaussianBlur(band, 10));
    return grain(img, 4);
}

// PROGMAN, Program Manager 3000: deep teal space ruled into a crisp grid, a few cyan and magenta crossings
static Image gridSpace() {
    Image img = make(RGB, W, H, ink(6, 54, 58));
    Draw d(img);
    for (int x = 0; x < W; x += 24) d.line({{x, 0}, {x, H}}, x % 120 == 0 ? ink(18, 92, 98) : ink(11, 72, 77));
    for (int y = 0; y < H; y += 24) d.line({{0, y}, {W, y}}, y % 120 == 0 ? ink(18, 92, 98) : ink(11, 72, 77));
    PyRandom rnd(31);
    for (int i = 0; i < 40; i++) {
        long long x = rnd.randrange(0, W, 24);
        long long y = rnd.randrange(0, H, 24);
        C3 c = rnd.choice(std::vector<C3>{{127, 246, 255}, {255, 79, 176}, {127, 246, 255}});
        d.rectangle(x - 2, y - 2, x + 2, y + 2, rgba(c));
    }
    return img;
}

// GHOST, vector deck: black, a white horizon, a wireframe floor to a vanishing point, a faint grid and one sighting mark
static Image wireframe() {
    Image img = make(RGB, W, H, ink(5, 5, 5));
    Draw d(img);
    const int hy = 700, vx = 1180;
    for (int x = 0; x < W; x += 60) d.line({{x, 0}, {x, hy}}, ink(14, 14, 14));
    for (int y = 0; y < hy; y += 60) d.line({{0, y}, {W, y}}, ink(14, 14, 14));
    for (int i = -30; i < 31; i++) d.line({{vx, hy}, {vx + i * 140, H + 400}}, ink(46, 46, 46));   // the floor's rays
    int y = hy, step = 6;
    while (y < H) {                                           // its cross lines, wider apart as they come closer
        d.line({{0, y}, {W, y}}, ink(46, 46, 46));
        y += step;
        step = int(step * 1.35) + 1;
    }
    d.line({{0, hy}, {W, hy}}, ink(240, 240, 240), 2);
    const int cx = 1460, cy = 330;
    d.ellipse(cx - 70, cy - 70, cx + 70, cy + 70, std::nullopt, ink(90, 90, 90), 1);
    d.line({{cx - 110, cy}, {cx - 80, cy}}, ink(140, 140, 140));
    d.line({{cx + 80, cy}, {cx + 110, cy}}, ink(140, 140, 140));
    d.line({{cx, cy - 110}, {cx, cy - 80}}, ink(140, 140, 140));
    d.line({{cx, cy + 80}, {cx, cy + 110}}, ink(140, 140, 140));
    d.rectangle(cx - 2, cy - 2, cx + 2, cy + 2, ink(240, 240, 240));
    return img;
}

// SLAB WORKSPACE, the next workstation: matte magnesium with a brushed grain, three slabs with machined top edges, one
// violet status light
static Image magnesium() {
    Image img = vgradient({{0, {32, 32, 36}}, {1, {22, 22, 25}}});
    Image brushed = gaussianBlur(resize(effectNoise(W / 8, H, 22), W, H), 0.6f);
    img = overlay(img, merge3(brushed));
    Draw d(img);
    struct S { int x0, y0, x1, y1; C3 f; };
    for (const S& s : {S{1160, 230, 1600, 870, {38, 38, 43}}, S{1380, 340, 1800, 950, {34, 34, 39}}, S{1010, 430, 1350, 910, {42, 42, 47}}}) {
        d.rectangle(s.x0, s.y0, s.x1, s.y1, rgba(s.f));
        d.line({{s.x0, s.y0}, {s.x1, s.y0}}, ink(139, 139, 147), 2);
    }
    d.rectangle(1572, 840, 1580, 848, ink(143, 123, 255));
    return img;
}

// VESPER and its two hours (PRESETS D38): night stone. A lancet window drawn in hairlines like a mason's elevation (three
// arches one inside the other, a mullion and two lights under it), a moon in its head, a band of fog along the floor and one
// small mark: quiet enough that the user's own gothic pictures can stand in for it. The same nave at three hours: VESPER's
// dusk with a garnet mark, LANTERN's cold moonlight before dawn, ASHEN's ash at the end of the day.
struct NaveLight { C3 top, mid, low, halo; double haloStrength; C3 moon, fog, outer, inner, mark; };
static Image nave(const NaveLight& l) {
    Image img = convert(vgradient({{0, l.top}, {0.6, l.mid}, {1, l.low}}), RGBA);
    const int cx = 1290, spring = 520, moonY = 330, floorY = 968;
    img = alphaComposite(img, glow(cx, moonY, 320, l.halo, l.haloStrength));     // the moon's halo
    Image fog = make(RGBA, W, H);
    Draw(fog).rectangle(0, floorY - 70, W, floorY + 40, rgba(l.fog, 34));
    img = alphaComposite(img, gaussianBlur(fog, 46));
    Draw d(img);
    d.ellipse(cx - 74, moonY - 74, cx + 74, moonY + 74, rgba(l.moon));
    // a pointed arch: two arcs, each centred on the other springing point (an equilateral lancet)
    auto arch = [&](int a, int b, int y, const Ink& line) {
        const int s = b - a;
        d.arc(b - s, y - s, b + s, y + s, 180, 240, line);
        d.arc(a - s, y - s, a + s, y + s, 300, 360, line);
    };
    for (int k = 0; k < 3; k++) {                                               // the window, three orders deep
        const int a = cx - 220 + k * 26, b = cx + 220 - k * 26;
        const Ink line = rgba(k == 0 ? l.outer : l.inner);
        arch(a, b, spring, line);
        d.line({{a, spring}, {a, floorY}}, line);
        d.line({{b, spring}, {b, floorY}}, line);
    }
    const Ink thin = lerp(l.inner, l.low, 0.25);
    d.line({{cx, 640}, {cx, floorY}}, thin);                                    // the mullion
    arch(cx - 168, cx, 640, thin);                                              // and the two lights under the head
    arch(cx, cx + 168, 640, thin);
    d.line({{0, floorY}, {W, floorY}}, lerp(l.inner, l.low, 0.4));              // the floor
    d.rectangle(cx - 12, floorY + 34, cx + 12, floorY + 37, rgba(l.mark));      // one small mark
    return grain(img, 4);
}
static Image vesper() {
    return nave({{20, 21, 25}, {14, 15, 18}, {9, 9, 11}, {150, 157, 170}, 0.2, {70, 72, 78}, {120, 126, 138}, {104, 106, 114}, {58, 60, 66},
                 {176, 84, 78}});
}
static Image lantern() {                                                         // before dawn: a cold moon, brighter, bluer
    return nave({{17, 20, 26}, {12, 14, 19}, {8, 9, 12}, {150, 175, 210}, 0.3, {108, 120, 138}, {110, 128, 152}, {104, 114, 130}, {56, 62, 72},
                 {143, 163, 189}});
}
static Image ashen() {                                                       // the last hour: ash, the moon barely there
    return nave({{18, 18, 19}, {13, 13, 14}, {8, 8, 9}, {140, 138, 134}, 0.12, {48, 48, 49}, {110, 108, 104}, {96, 95, 92}, {54, 54, 53},
                 {168, 162, 154}});
}

// every wallpaper, by file name, in the order they are drawn (presets/<preset>.json names one with config.presetWallpaper);
// the pixel-art scenes (scenes.hpp, scenes::all()) are drawn after them
static const std::vector<std::pair<std::string, std::function<Image()>>> WALLPAPERS = {
    {"sky-glass.png", aero}, {"porcelain-light.png", porcelain}, {"aurora-night.png", aurora}, {"neon-city.png", neon},
    {"polar-frost.png", polar}, {"black-red-void.png", bsd}, {"standard-dusk.png", standard}, {"maximalist-deck.png", maximalist},
    {"progman-weave.png", progman}, {"slab-graphite.png", slab}, {"mission-dusk.png", mission}, {"ceramic-glaze.png", ceramic},
    {"liquid-sky.png", liquidSky}, {"grid-space.png", gridSpace}, {"wireframe-horizon.png", wireframe}, {"magnesium-slab.png", magnesium},
    {"vesper-nave.png", vesper}, {"lantern-nave.png", lantern}, {"ashen-nave.png", ashen}};

// The noise drawn before each grained picture in the run that made the tree's copy: STANDARD's dusk was drawn first in a
// full run; the D34 pictures in one run of their own, in the list's order (rand() is spent per pixel, not per value).
static const std::map<std::string, std::vector<std::pair<int, int>>> NOISE_BEFORE = {
    {"standard-dusk.png", {}},
    {"mission-dusk.png", {}},
    {"ceramic-glaze.png", {{W / 2, H / 2}}},
    {"liquid-sky.png", {{W / 2, H / 2}, {W / 2, H / 2}}},
    {"magnesium-slab.png", {{W / 2, H / 2}, {W / 2, H / 2}, {W / 2, H / 2}}}};

static int wallpapers(const fs::path& out, const std::vector<std::string>& names) {
    std::vector<std::pair<std::string, std::function<Image()>>> all = WALLPAPERS;
    for (auto& scene : scenes::all()) all.push_back(scene);
    for (const std::string& n : names)
        if (std::none_of(all.begin(), all.end(), [&](auto& w) { return w.first == n; })) {
            fprintf(stderr, "revish-assets: no wallpaper called %s\n", n.c_str());
            return 2;
        }
    makeDirs(out);
    for (auto& [name, fn] : all) {
        if (!names.empty() && std::find(names.begin(), names.end(), name) == names.end()) continue;
        srand(1);                                             // where a new process starts the stream
        auto before = NOISE_BEFORE.find(name);
        if (before != NOISE_BEFORE.end())
            for (auto [w, h] : before->second) effectNoise(w, h, 64);
        save(fn(), out / name);
    }
    return 0;
}

// ================================================================================================ cursors
static const int SIZES[] = {24, 32, 48, 64};
static const int SS = 8;                                      // supersampling factor
static const Pts ARROW = {{0.10, 0.06}, {0.10, 0.80}, {0.30, 0.62}, {0.44, 0.92}, {0.56, 0.86}, {0.43, 0.58}, {0.68, 0.58}};
struct Frame { Image img; int hx, hy, nominal, delay; };

static Image shadowed(const Image& layer, int size) {
    Image shadow = make(L, layer.w, layer.h);
    paste(shadow, channel(layer, 3), int(size * 0.04 * SS), int(size * 0.06 * SS));
    shadow = gaussianBlur(shadow, float(size * 0.04 * SS));
    Image base = make(RGBA, layer.w, layer.h, ink(20, 40, 70, 0));
    putalpha(base, point(shadow, [](int v) { return int(v * 0.45); }));
    return alphaComposite(base, layer);
}
static Pts arrowPoints(int w) {
    Pts pts;
    for (auto& [x, y] : ARROW) pts.push_back({x * w, y * w});
    return pts;
}
static Frame arrow(int size) {
    int w = size * SS;
    Pts pts = arrowPoints(w);
    Image layer = make(RGBA, w, w);
    Draw(layer).polygon(pts, ink(88, 112, 144, 255));         // blue-grey outline
    Image inner = make(L, w, w);
    Draw(inner).polygon(pts, gray(255));
    inner = minFilter(inner, int(size * 0.09 * SS) | 1);
    Image fill = make(RGBA, w, w, ink(255, 255, 255, 255));
    Image grad = point(resize(linearGradientL(), w, w), [](int v) { return 255 - v / 6; });
    putalpha(fill, multiply(inner, grad));
    layer = alphaComposite(layer, fill);
    return {resize(shadowed(layer, size), size, size, LANCZOS_), (int)nearbyint(0.10 * size), (int)nearbyint(0.06 * size), size, 0};
}
static Frame ring(int size, int phase) {
    int w = size * SS;
    Image layer = make(RGBA, w, w);
    Draw d(layer);
    double c = w / 2.0, r = w * 0.36, t = w * 0.11;
    d.ellipse(c - r, c - r, c + r, c + r, std::nullopt, ink(207, 225, 244, 255), int(t));
    d.arc(c - r, c - r, c + r, c + r, float(phase), float(phase + 100), ink(30, 115, 216, 255), int(t));
    return {resize(shadowed(layer, size), size, size, LANCZOS_), size / 2, size / 2, size, 70};
}

// the Xcursor file format (no xcursorgen needed): a table of contents, then one image chunk a frame
static void put32(std::string& out, uint32_t v) { for (int i = 0; i < 4; i++) out += char((v >> (8 * i)) & 0xff); }
static std::string chunk(const Frame& f) {
    std::string out;
    for (uint32_t v : {36u, 0xFFFD0002u, uint32_t(f.nominal), 1u, uint32_t(f.img.w), uint32_t(f.img.h), uint32_t(f.hx), uint32_t(f.hy), uint32_t(f.delay)})
        put32(out, v);
    for (int y = 0; y < f.img.h; y++)
        for (int x = 0; x < f.img.w; x++) {
            const uint8_t* p = f.img.at(x, y);
            uint32_t r = p[0], g = p[1], b = p[2], a = p[3];
            put32(out, (a << 24) | ((r * a / 255) << 16) | ((g * a / 255) << 8) | (b * a / 255));
        }
    return out;
}
static void writeCursor(const fs::path& path, const std::vector<Frame>& frames) {
    std::vector<std::string> chunks;
    for (auto& f : frames) chunks.push_back(chunk(f));
    std::string out = "Xcur";
    put32(out, 16), put32(out, 0x10000), put32(out, uint32_t(chunks.size()));
    uint32_t pos = 16 + 12 * uint32_t(chunks.size());
    for (size_t i = 0; i < frames.size(); i++) {
        put32(out, 0xFFFD0002u), put32(out, uint32_t(frames[i].nominal)), put32(out, pos);
        pos += uint32_t(chunks[i].size());
    }
    for (auto& c : chunks) out += c;
    saveBytes(out, path);
}
static void finishTheme(const fs::path& out, const std::string& name, const std::string& comment) {
    fs::path cur = out / "cursors";
    for (auto [alias, target] : std::vector<std::pair<const char*, const char*>>{
             {"default", "left_ptr"}, {"arrow", "left_ptr"}, {"top_left_arrow", "left_ptr"}, {"progress", "wait"}, {"watch", "wait"}, {"left_ptr_watch", "wait"}})
        link(cur, alias, target);
    saveBytes("[Icon Theme]\nName=" + name + "\nComment=" + comment + "\nInherits=Adwaita\n", out / "index.theme");
    if (!checkOnly) printf("%s\n", out.c_str());
}

// SKY GLASS: a white arrow with a blue-grey outline and a soft shadow; busy is a spinning blue ring
static void skyGlass(const fs::path& out) {
    makeDirs(out / "cursors");
    std::vector<Frame> arrows, rings;
    for (int s : SIZES) arrows.push_back(arrow(s));
    for (int s : SIZES) for (int p = 0; p < 360; p += 30) rings.push_back(ring(s, p));
    writeCursor(out / "cursors/left_ptr", arrows);
    writeCursor(out / "cursors/wait", rings);
    finishTheme(out, "revish-sky-glass", "ReviSH SKY GLASS cursors: white arrow, blue-grey outline");
}

// the glass, modern, retro and text-mode presets: a plain arrow and a ring in the preset's accent
struct Look { C3 body, outline, accent; bool hard = false, block = false; };
static const std::map<std::string, Look> PLAIN = {
    {"porcelain", {{12, 12, 14}, {255, 255, 255}, {0, 112, 240}}},            // black arrow, white outline
    {"aurora", {{255, 255, 255}, {92, 100, 232}, {92, 255, 195}}},             // white arrow, soft indigo outline
    {"neon", {{255, 255, 255}, {0, 240, 255}, {255, 43, 214}}},                // white arrow, cyan outline
    {"polar", {{20, 35, 46}, {255, 255, 255}, {23, 105, 201}}},
    {"black-red", {{10, 10, 10}, {255, 255, 255}, {224, 68, 62}}},
    // retro and text mode: no shadow, hard pixels
    {"slab-workspace", {{255, 255, 255}, {0, 0, 0}, {85, 85, 85}, true}},      // white arrow, black outline
    {"progman", {{255, 255, 255}, {0, 0, 0}, {0, 0, 128}, true}},
    {"drawers", {{255, 136, 0}, {0, 0, 0}, {102, 136, 187}, true}},           // an orange pointer
    {"mainframe-green", {{51, 255, 51}, {51, 255, 51}, {184, 255, 184}, true, true}},
    {"vga-blue", {{255, 255, 255}, {255, 255, 255}, {85, 255, 255}, true, true}},
};

static Frame plainBlock(int size, const Look& look) {         // a solid character cell, hot spot at its top left
    int w = size * SS;
    Image layer = make(RGBA, w, w);
    Draw(layer).rectangle(int(w * 0.1), int(w * 0.06), int(w * 0.1 + w * 0.36), int(w * 0.06 + w * 0.72), rgba(look.body));
    return {resize(layer, size, size, NEAREST), (int)nearbyint(0.10 * size), (int)nearbyint(0.06 * size), size, 0};
}
static Frame plainArrow(int size, const Look& look) {
    if (look.block) return plainBlock(size, look);
    int w = size * SS;
    Pts pts = arrowPoints(w);
    Image layer = make(RGBA, w, w);
    Draw(layer).polygon(pts, rgba(look.outline));
    Image inner = make(L, w, w);
    Draw(inner).polygon(pts, gray(255));
    inner = minFilter(inner, int(size * 0.08 * SS) | 1);
    Image body = make(RGBA, w, w, rgba(look.body));
    putalpha(body, inner);
    layer = alphaComposite(layer, body);
    int hx = (int)nearbyint(0.10 * size), hy = (int)nearbyint(0.06 * size);
    if (look.hard) return {resize(layer, size, size, NEAREST), hx, hy, size, 0};
    return {resize(shadowed(layer, size), size, size, LANCZOS_), hx, hy, size, 0};
}
static Frame plainRing(int size, int phase, const Look& look) {
    int w = size * SS;
    Image layer = make(RGBA, w, w);
    Draw d(layer);
    double c = w / 2.0, r = w * 0.36, t = w * 0.11;
    d.ellipse(c - r, c - r, c + r, c + r, std::nullopt, rgba(look.outline, 140), int(t));
    d.arc(c - r, c - r, c + r, c + r, float(phase), float(phase + 100), rgba(look.accent), int(t));
    if (look.hard) return {resize(layer, size, size, NEAREST), size / 2, size / 2, size, 70};
    return {resize(shadowed(layer, size), size, size, LANCZOS_), size / 2, size / 2, size, 70};
}
static void plainTheme(const fs::path& out, const std::string& name) {
    const Look& look = PLAIN.at(name);
    makeDirs(out / "cursors");
    std::vector<Frame> arrows, rings;
    for (int s : SIZES) arrows.push_back(plainArrow(s, look));
    for (int s : SIZES) for (int p = 0; p < 360; p += 30) rings.push_back(plainRing(s, p, look));
    writeCursor(out / "cursors/left_ptr", arrows);
    writeCursor(out / "cursors/wait", rings);
    finishTheme(out, "revish-" + name, "ReviSH " + name + " cursors: a plain arrow");
}

// ============================================================================================ pixel icons
// 16 × 16 in the 16 VGA colours, hand-placed pixels (WINDOWS 3.1 / AMIGA presets, iconStyle `pixel`)
static const std::map<char, std::optional<C3>> PAL = {
    {'.', std::nullopt}, {'K', C3{0, 0, 0}}, {'W', C3{255, 255, 255}}, {'g', C3{192, 192, 192}}, {'G', C3{128, 128, 128}}, {'Y', C3{255, 255, 0}},
    {'y', C3{128, 128, 0}}, {'R', C3{255, 0, 0}}, {'r', C3{128, 0, 0}}, {'B', C3{0, 0, 128}}, {'b', C3{0, 0, 255}}, {'C', C3{0, 128, 128}},
    {'c', C3{0, 255, 255}}, {'N', C3{0, 128, 0}}, {'n', C3{0, 255, 0}}, {'M', C3{255, 0, 255}}};

static const std::vector<std::pair<std::string, std::vector<std::string>>> ICONS = {
    {"folder", {"................", "................", "..KKKKK.........", ".KYYYYYK........", ".KYYYYYYKKKKKK..", ".KYyyyyyyyyyyyK.",
                ".KYYYYYYYYYYYyK.", ".KYYYYYYYYYYYyK.", ".KYYYYYYYYYYYyK.", ".KYYYYYYYYYYYyK.", ".KYYYYYYYYYYYyK.",
                ".KYYYYYYYYYYYyK.", ".KyyyyyyyyyyyyK.", "..KKKKKKKKKKKKK.", "................", "................"}},
    {"terminal", {"................", "KKKKKKKKKKKKKKKK", "KBBBBBBBBBBBBBGK", "KWWWWWWWWWWWWWWK", "KKKKKKKKKKKKKKKK", "KKnKKKKKKKKKKKKK",
                  "KKKnKKKKKKKKKKKK", "KKnKKKKKKKKKKKKK", "KKKKKKKKKKKKKKKK", "KKKKnnnnKKKKKKKK", "KKKKKKKKKKKKKKKK",
                  "KKKKKKKKKKKKKKKK", "KKKKKKKKKKKKKKKK", "KKKKKKKKKKKKKKKK", "KKKKKKKKKKKKKKKK", "................"}},
    {"globe", {"................", "....KKKKKKKK....", "..KKbbbbbbbbKK..", ".KbbbNNbbbbbbbK.", ".KbbNNNNbbbNNbK.", "KbbbNNNNNbbNNNbK",
               "KbbbbNNNbbbbNNbK", "KbbbbbbbbbbbbbbK", "KbbbbbNNNNbbbbbK", "KbbbbNNNNNNbbbbK", ".KbbbbNNNNbbbbK.", ".KbbbbbNNbbbbbK.",
               "..KKbbbbbbbbKK..", "....KKKKKKKK....", "................", "................"}},
    {"document", {"................", "..KKKKKKKKKK....", "..KWWWWWWWWKK...", "..KWWWWWWWWKWK..", "..KWKKKKKKWKKKK.", "..KWWWWWWWWWWWK.",
                  "..KWKKKKKKKKWWK.", "..KWWWWWWWWWWWK.", "..KWKKKKKKKKWWK.", "..KWWWWWWWWWWWK.", "..KWKKKKKKWWWWK.", "..KWWWWWWWWWWWK.",
                  "..KWWWWWWWWWWWK.", "..KKKKKKKKKKKKK.", "................", "................"}},
    {"gear", {"................", "......KKKK......", "...KK.KGGK.KK...", "..KGGKKGGKKGGK..", "..KGggggggggGK..", "...KgggKKgggK...",
              ".KKggKKKKKKggKK.", "KGGggKK..KKggGGK", "KGGggKK..KKggGGK", ".KKggKKKKKKggKK.", "...KgggKKgggK...", "..KGggggggggGK..",
              "..KGGKKGGKKGGK..", "...KK.KGGK.KK...", "......KKKK......", "................"}},
    {"note", {"................", "......KKKKKKKK..", "......KMMMMMMK..", "......KMKKKKMK..", "......KMK..KMK..", "......KMK..KMK..",
              "......KMK..KMK..", "......KMK..KMK..", "...KKKKMK.KKKMK.", "..KMMMMMK.KMMMK.", "..KMMMMMK.KMMMK.", "..KMMMMK...KKK..",
              "...KKKK.........", "................", "................", "................"}},
    {"mail", {"................", "................", "KKKKKKKKKKKKKKKK", "KWWWWWWWWWWWWWWK", "KWKWWWWWWWWWWKWK", "KWWKWWWWWWWWKWWK",
              "KWWWKWWWWWWKWWWK", "KWWWWKKWWKKWWWWK", "KWWWWWWKKWWWWWWK", "KWWWWWWWWWWWWWWK", "KWWWWWWWWWWWWWWK", "KWWWWWWWWWWWWWWK",
              "KKKKKKKKKKKKKKKK", "................", "................", "................"}},
    {"disk", {"................", ".KKKKKKKKKKKKKK.", ".KGWWWWWWWWWWGKK", ".KGWWWWWWWWWWGGK", ".KGWWWWWWWWWWGGK", ".KGGGGGGGGGGGGGK",
              ".KGGKKKKKKKKGGGK", ".KGGKggggggKGGGK", ".KGGKggggggKGGGK", ".KGGKggggggKGGGK", ".KGGKggggggKGGGK", ".KGGKggggggKGGGK",
              ".KGGKKKKKKKKGGGK", ".KKKKKKKKKKKKKKK", "................", "................"}},
    {"monitor", {"................", ".KKKKKKKKKKKKKK.", ".KgggggggggggGK.", ".KgKKKKKKKKKKGK.", ".KgKccccccccKGK.", ".KgKccWWccccKGK.",
                 ".KgKccccccccKGK.", ".KgKccccccccKGK.", ".KgKKKKKKKKKKGK.", ".KGGGGGGGGGGGGK.", ".KKKKKKKKKKKKKK.", ".....KKggKK.....",
                 "...KKKggggKKK...", "...KKKKKKKKKK...", "................", "................"}},
    {"gamepad", {"................", "................", "................", "..KKKKKKKKKKKK..", ".KGGGGGGGGGGGGK.", "KGGGKGGGGGGRGGGK",
                 "KGGKKKGGGGRGRGGK", "KGGGKGGGGGGRGGGK", "KGGGGGGGGGGGGGGK", "KGGGGKKKKKKGGGGK", ".KGGGK....KGGGK.", "..KKK......KKK..",
                 "................", "................", "................", "................"}},
    {"palette", {"................", "....KKKKKKKK....", "..KKYYYYYYYYKK..", ".KYYYYRRYYYYYYK.", ".KYYYYRRYYYbbYK.", "KYYYYYYYYYYbbYYK",
                 "KYYYYYYYYYYYYYYK", "KYNNYYYYYYYKKYYK", "KYNNYYYYYYKKKKYK", ".KYYYYYYYYYKKYK.", ".KYYYYYYYYYYYYK.", "..KKYYYYYYYYKK..",
                 "....KKKKKKKK....", "................", "................", "................"}},
    {"calculator", {"................", "..KKKKKKKKKKKK..", "..KgggggggggGK..", "..KgKKKKKKKKGK..", "..KgKcccccKKGK..", "..KgKKKKKKKKGK..",
                    "..KgggggggggGK..", "..KgWgWgWgRgGK..", "..KgggggggggGK..", "..KgWgWgWgRgGK..", "..KgggggggggGK..", "..KgWgWgWgBgGK..",
                    "..KGGGGGGGGGGK..", "..KKKKKKKKKKKK..", "................", "................"}},
    {"trash", {"................", ".....KKKKKK.....", "..KKKKKKKKKKKK..", "..KGGGGGGGGGGK..", "...KggKggKggK...", "...KgGKgGKgGK...",
               "...KgGKgGKgGK...", "...KgGKgGKgGK...", "...KgGKgGKgGK...", "...KgGKgGKgGK...", "...KgGKgGKgGK...", "...KgGKgGKgGK...",
               "...KGGGGGGGGK...", "....KKKKKKKK....", "................", "................"}},
    {"app", {"................", ".KKKKKKKKKKKKKK.", ".KBBBBBBBBBBGGK.", ".KWWWWWWWWWWWWK.", ".KWKKKKKKKKKKWK.", ".KWKggggggggKWK.",
             ".KWKggggggggKWK.", ".KWKggbbbbggKWK.", ".KWKggbbbbggKWK.", ".KWKggggggggKWK.", ".KWKKKKKKKKKKWK.", ".KWWWWWWWWWWWWK.",
             ".KKKKKKKKKKKKKK.", "................", "................", "................"}},
};

static int pixelIcons(const fs::path& out) {
    makeDirs(out);
    for (auto& [name, rows] : ICONS) {
        if (rows.size() != 16) { fprintf(stderr, "revish-assets: %s is not 16 x 16\n", name.c_str()); return 1; }
        Image img = make(RGBA, 16, 16);
        for (int y = 0; y < 16; y++) {
            if (rows[y].size() != 16) { fprintf(stderr, "revish-assets: %s is not 16 x 16\n", name.c_str()); return 1; }
            for (int x = 0; x < 16; x++)
                if (auto c = PAL.at(rows[y][x])) point(img, x, y, rgba(*c));
        }
        save(img, out / (name + ".png"));
    }
    return 0;
}

// ===================================================================================================== app icons
// NOX's logo (PRESETS D40): the user's own drawing (a black cat peering over a wizard's hat, its tail curled, one paw on the
// brim, a star hanging from the hat's tip) as 48 × 48 pixel art, at the user's request. Written as the shell's pixel icons
// are: one character a pixel. Out come an SVG of square runs (crisp at any size) and PNGs at 48 and at × 4.
static const std::map<char, std::optional<C3>> NOX_PAL = {
    {'.', std::nullopt}, {'C', C3{247, 234, 212}}, {'K', C3{20, 16, 22}}, {'P', C3{46, 27, 83}}, {'L', C3{106, 70, 178}},
    {'Y', C3{245, 183, 0}}, {'W', C3{255, 255, 255}}};
static const std::vector<std::string> NOX_LOGO = {
    "................................................",
    "................................................",
    "......................................C.........",
    "..................................CCCCCCCC......",
    ".................CC..............CCPPPPPPCC.....",
    "..............CCCCCCC..........CCPPPPPPPPPC.....",
    ".............CCKKKKKCC........CCPPPPPPPPPPPC....",
    "............CCKKKKKKKKC......CCPPPLPPPPPPPPC....",
    "...........CCKKKCCCKKKC.....CCPLLLPPPPCCCPPC....",
    "...........CKKKCCCCKKKC.....CPLLPPPPPC..CPPC....",
    "...........CKKKC.CCKKKC....CCLPPPPPPCC..CCC.....",
    "...........CCKCC.CCKKKC....CLPPPPPPPC....CC.....",
    "............CCC.CCKKKKC...CPPPYPPPPC.....K......",
    "..............CCKKKKKC...CCPPYYPPPPC.....YK.....",
    "............CCCKKKKKCC...CPPYYYYPPPC.....YY.....",
    "...........CCKKKKKCC....CCPPPYPPPPPC....YYYY....",
    "..........CKKKKKCC.CCC..CPPPPPPCPPPC....YYYY....",
    ".........CKKKKCC..CCKCC.CPPPPPCPPPPC.....YY.....",
    "........CCKKKCC..CCKKKCCPPPPPCCPPPPCC....K......",
    "......CCCKKKCC...CKKCKKCPPPPPCCCPPPPC...........",
    ".....CCCCCKKC....KKCCCKCPPPPPPCCCCCPC...........",
    ".....CKKKKCKCCCCKKCCCKKPPPPPPPPCCCPPCC..........",
    ".....CKCCKKCCCCKKKKKKKKPPPPYPPPPPPPPPC..........",
    ".....CKCCCKKKKKKKKKKKKKPPPYYYPPPPPPPPC..........",
    ".....CKCCKKKKKKKKKKKKKKPPPPYPPPPPPPPPCC.........",
    ".....CKCKKKKKKKKKKKKKKKPPPPPPPPPPLLLPPC.........",
    "......CKKKKKKKKKYYKWKKPPPPPPPLLLLLPPPPC.........",
    "......CKYYKWKKKKYYKYKCPPPPPLLPPPPPPPPPC.........",
    "....CCKKYYKYKKCKKKKKCCCCPLPPPPPPPPPPPPCC........",
    "..CCCCKKKKKKKCKCKKKKCCPPPPPPPPPPPPPPPPCC........",
    "....CCKKKKKKKKKKKKKKCCPPYYYYYYYPPPPPCCCC........",
    "...CCCCKKKKKKKKKKKKCCCCCYKKKKKYCCCCKKKKCC.......",
    "....CCCCCCCKKKKKKKCKKYKKYKKYYYYKKKKKYKKKC.......",
    ".....CCKCKCKKKKKKCCKKKKKYKKKKYYKKYKKKKCCCCC.....",
    ".....CCCCCCCCCCCCCCCCCCKYYYYYYYKKKCCCCPPPPCC....",
    ".....CCCCCCCCPPPPPPPPPPPYYYYYYYPCPPPPPPPPPPCC...",
    "....CCCPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPPCC..",
    "...CCPPPPPPLLLLLLLLLLLLLLLLLLLLLLLLLPPPPPPPPCC..",
    "..CCPPPLLLLPPPPPPPPPPPPPPPPPPPPPPPPLLLLLLPPPCC..",
    "..CCPPPPPPPPPPPPPPPPPPPPYPPPPPPPPPPPPPPPPPPPC...",
    "...CPPPPPPPPPPYYPPPPPPPYYYYPPPPPYYPPPPPPPPCC....",
    "....CCPPPPPPPPPYPPPPPPPYYYPPPPPPYYPPPPPPCCC.....",
    ".....CCCPPPPPPPPPPPPPPPPYPPPPPPPPPPPPPCCC.......",
    ".......CCCCCPPPPPPPPPPPPPPPPPPPPPCCCCC..........",
    "............CCCCCCCCCCCCCCCCCCCCCC..............",
    "...................CCCCCCC......................",
    "................................................",
    "................................................"};

static std::string hex(const C3& c) {
    char b[8];
    snprintf(b, sizeof b, "#%02x%02x%02x", c[0], c[1], c[2]);
    return b;
}
static int appIcons(const fs::path& out) {
    makeDirs(out);
    const int n = int(NOX_LOGO.size());
    std::string svg = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" + std::to_string(n) + "\" height=\"" + std::to_string(n) +
        "\" viewBox=\"0 0 " + std::to_string(n) + " " + std::to_string(n) + "\" shape-rendering=\"crispEdges\">\n"
        "  <!-- NOX: the user's drawing as pixel art (revish-assets app-icons; tools/assets/assets.cpp). -->\n";
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n;) {
            const char c = NOX_LOGO[y][x];
            int run = 1;
            while (x + run < n && NOX_LOGO[y][x + run] == c) run++;
            if (auto col = NOX_PAL.at(c))
                svg += "  <rect x=\"" + std::to_string(x) + "\" y=\"" + std::to_string(y) + "\" width=\"" + std::to_string(run) +
                       "\" height=\"1\" fill=\"" + hex(*col) + "\"/>\n";
            x += run;
        }
    svg += "</svg>\n";
    saveBytes(svg, out / "revish-nox.svg");
    for (int scale : {1, 4}) {
        Image img = make(RGBA, n * scale, n * scale);
        for (int y = 0; y < n; y++)
            for (int x = 0; x < n; x++)
                if (auto col = NOX_PAL.at(NOX_LOGO[y][x]))
                    for (int dy = 0; dy < scale; dy++)
                        for (int dx = 0; dx < scale; dx++) point(img, x * scale + dx, y * scale + dy, rgba(*col));
        save(img, out / ("revish-nox-" + std::to_string(n * scale) + ".png"));
    }
    return 0;
}

// NOX's mascot (PRESETS D40): a black cat with a white belly, sitting, 32 x 32, in the logo's colours (C cream outline,
// K black, W white, Y the eyes, R pink). Four frames for the panel (components/NoxCat.qml): resting, a blink, at work
// (the tail along the floor, swished against the resting one) and a glance down at what waits for a click.
static const std::map<char, std::optional<C3>> CAT_PAL = {
    {'.', std::nullopt}, {'C', C3{247, 234, 212}}, {'K', C3{20, 16, 22}}, {'W', C3{255, 255, 255}}, {'Y', C3{245, 183, 0}},
    {'R', C3{232, 150, 170}}};
static const std::vector<std::pair<std::string, std::vector<std::string>>> CAT_FRAMES = {
    {"idle", {
        "................................",
        "................................",
        "......CC..........CC............",
        ".....CKKC........CKKC...........",
        ".....CKRKC......CKRKC...........",
        ".....CKRKKCCCCCCKKRKC...........",
        "....CKKKKKKKKKKKKKKKKC..........",
        "....CKKKKKKKKKKKKKKKKC..........",
        "....CKKYKYKKKKKKYKYKKC...CCCC...",
        "....CKKYKYKKKKKKYKYKKC..CKKKKC..",
        "..CCCKKKKKKKRRKKKKKKKCCCKKCCKKC.",
        "....CKKKKKKWWWWKKKKKKC.CKC..CKKC",
        "..CC.CKKKKWWWWWWKKKKC.CCC...CKKC",
        "......CCKKWWWWWWKKCC........CKKC",
        ".......CKKWWWWWWKKC.........CKKC",
        "......CKKKWWWWWWKKKC........CKKC",
        "......CKKKWWWWWWKKKC........CKKC",
        ".....CKKKWWWWWWWWKKKC......CKKC.",
        ".....CKKKWWWWWWWWKKKC......CKKC.",
        "....CKKKKWWWWWWWWKKKKC.....CKKC.",
        "....CKKKKWWWWWWWWKKKKC....CKKC..",
        "....CKKKKWWWWWWWWKKKKC....CKKC..",
        "...CKKKKKWWWWWWWWKKKKKC..CKKC...",
        "...CKKKKKKWWWWWWKKKKKKCCCKKC....",
        "...CKKKKKKKWWWWKKKKKKKKKKKC.....",
        "...CKKKKWWWKKKKWWWKKKKKKKC......",
        "...CKKKWWWWKKKKWWWWKKKCCC.......",
        "...CCCCCCCCCCCCCCCCCCCC.........",
        "................................",
        "................................",
        "................................",
        "................................"}},
    {"blink", {
        "................................",
        "................................",
        "......CC..........CC............",
        ".....CKKC........CKKC...........",
        ".....CKRKC......CKRKC...........",
        ".....CKRKKCCCCCCKKRKC...........",
        "....CKKKKKKKKKKKKKKKKC..........",
        "....CKKKKKKKKKKKKKKKKC..........",
        "....CKKKKKKKKKKKKKKKKC...CCCC...",
        "....CKKCCCKKKKKKCCCKKC..CKKKKC..",
        "..CCCKKKKKKKRRKKKKKKKCCCKKCCKKC.",
        "....CKKKKKKWWWWKKKKKKC.CKC..CKKC",
        "..CC.CKKKKWWWWWWKKKKC.CCC...CKKC",
        "......CCKKWWWWWWKKCC........CKKC",
        ".......CKKWWWWWWKKC.........CKKC",
        "......CKKKWWWWWWKKKC........CKKC",
        "......CKKKWWWWWWKKKC........CKKC",
        ".....CKKKWWWWWWWWKKKC......CKKC.",
        ".....CKKKWWWWWWWWKKKC......CKKC.",
        "....CKKKKWWWWWWWWKKKKC.....CKKC.",
        "....CKKKKWWWWWWWWKKKKC....CKKC..",
        "....CKKKKWWWWWWWWKKKKC....CKKC..",
        "...CKKKKKWWWWWWWWKKKKKC..CKKC...",
        "...CKKKKKKWWWWWWKKKKKKCCCKKC....",
        "...CKKKKKKKWWWWKKKKKKKKKKKC.....",
        "...CKKKKWWWKKKKWWWKKKKKKKC......",
        "...CKKKWWWWKKKKWWWWKKKCCC.......",
        "...CCCCCCCCCCCCCCCCCCCC.........",
        "................................",
        "................................",
        "................................",
        "................................"}},
    {"work", {
        "................................",
        "................................",
        "......CC..........CC............",
        ".....CKKC........CKKC...........",
        ".....CKRKC......CKRKC...........",
        ".....CKRKKCCCCCCKKRKC...........",
        "....CKKKKKKKKKKKKKKKKC..........",
        "....CKKKKKKKKKKKKKKKKC..........",
        "....CKKYKYKKKKKKYKYKKC..........",
        "....CKKYKYKKKKKKYKYKKC..........",
        "..CCCKKKKKKKRRKKKKKKKCCC........",
        "....CKKKKKKWWWWKKKKKKC..........",
        "..CC.CKKKKWWWWWWKKKKC.CC........",
        "......CCKKWWWWWWKKCC............",
        ".......CKKWWWWWWKKC.............",
        "......CKKKWWWWWWKKKC............",
        "......CKKKWWWWWWKKKC............",
        ".....CKKKWWWWWWWWKKKC...........",
        ".....CKKKWWWWWWWWKKKC...........",
        "....CKKKKWWWWWWWWKKKKC.......CC.",
        "....CKKKKWWWWWWWWKKKKC......CKKC",
        "....CKKKKWWWWWWWWKKKKC......CKKC",
        "...CKKKKKWWWWWWWWKKKKKC.....CKKC",
        "...CKKKKKKWWWWWWKKKKKKCCCCCCKKC.",
        "...CKKKKKKKWWWWKKKKKKKKKKKKKKKC.",
        "...CKKKKWWWKKKKWWWKKKKKKKKKKKC..",
        "...CKKKWWWWKKKKWWWWKKKCCCCCCC...",
        "...CCCCCCCCCCCCCCCCCCCC.........",
        "................................",
        "................................",
        "................................",
        "................................"}},
    {"glance", {
        "................................",
        "................................",
        "......CC..........CC............",
        ".....CKKC........CKKC...........",
        ".....CKRKC......CKRKC...........",
        ".....CKRKKCCCCCCKKRKC...........",
        "....CKKKKKKKKKKKKKKKKC..........",
        "....CKKKKKKKKKKKKKKKKC..........",
        "....CKKYYYKKKKKKYYYKKC...CCCC...",
        "....CKKYKYKKKKKKYKYKKC..CKKKKC..",
        "..CCCKKKKKKKRRKKKKKKKCCCKKCCKKC.",
        "....CKKKKKKWWWWKKKKKKC.CKC..CKKC",
        "..CC.CKKKKWWWWWWKKKKC.CCC...CKKC",
        "......CCKKWWWWWWKKCC........CKKC",
        ".......CKKWWWWWWKKC.........CKKC",
        "......CKKKWWWWWWKKKC........CKKC",
        "......CKKKWWWWWWKKKC........CKKC",
        ".....CKKKWWWWWWWWKKKC......CKKC.",
        ".....CKKKWWWWWWWWKKKC......CKKC.",
        "....CKKKKWWWWWWWWKKKKC.....CKKC.",
        "....CKKKKWWWWWWWWKKKKC....CKKC..",
        "....CKKKKWWWWWWWWKKKKC....CKKC..",
        "...CKKKKKWWWWWWWWKKKKKC..CKKC...",
        "...CKKKKKKWWWWWWKKKKKKCCCKKC....",
        "...CKKKKKKKWWWWKKKKKKKKKKKC.....",
        "...CKKKKWWWKKKKWWWKKKKKKKC......",
        "...CKKKWWWWKKKKWWWWKKKCCC.......",
        "...CCCCCCCCCCCCCCCCCCCC.........",
        "................................",
        "................................",
        "................................",
        "................................"}},
};
static int noxCat(const fs::path& out) {
    makeDirs(out);
    for (const auto& [name, grid] : CAT_FRAMES) {
        const int n = int(grid.size());
        Image img = make(RGBA, n, n);
        for (int y = 0; y < n; y++)
            for (int x = 0; x < n; x++)
                if (auto col = CAT_PAL.at(grid[y][x])) point(img, x, y, rgba(*col));
        save(img, out / ("cat-" + name + ".png"));
    }
    return 0;
}

// ===================================================================================================== sounds
static bool sameBytes(const fs::path& path, const std::string& bytes) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::string have((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return have == bytes;
}
static void writeBytes(const fs::path& path, const std::string& bytes) {
    if (!force && sameBytes(path, bytes)) return;
    if (checkOnly) return mismatch(path);
    std::ofstream(path, std::ios::binary | std::ios::trunc) << bytes;
}
static int soundFiles(const fs::path& out) {
    makeDirs(out);
    for (auto& [name, buf] : sounds::all()) writeBytes(out / (name + ".wav"), sounds::wav(buf));
    return 0;
}

// ===================================================================================================== main
static int run(const std::string& cmd, std::vector<std::string> args, const fs::path& root);

int main(int argc, char** argv) {
    std::vector<std::string> args;
    for (int i = 1; i < argc; i++) {
        if (std::string(argv[i]) == "--force") force = true;
        else if (std::string(argv[i]) == "--check") checkOnly = true;
        else args.push_back(argv[i]);
    }
    fs::path root = fs::weakly_canonical(fs::path(argv[0])).parent_path().parent_path();   // bin/revish-assets in a checkout
    if (args.empty()) {
        fprintf(stderr, "usage: revish-assets wallpapers [OUT_DIR] [NAME ...] | cursor [NAME] [OUT_DIR] | pixel-icons [OUT_DIR] | app-icons [OUT_DIR] | nox-cat [OUT_DIR] | sounds [OUT_DIR] | sound-demo FILE  [--force|--check]\n");
        return 2;
    }
    std::string cmd = args[0];
    args.erase(args.begin());
    int code = run(cmd, args, root);
    if (checkOnly) printf("%s\n", mismatches ? (std::to_string(mismatches) + " differ").c_str() : "all equal");
    return code ? code : mismatches ? 1 : 0;
}

static int run(const std::string& cmd, std::vector<std::string> args, const fs::path& root) {
    if (cmd == "wallpapers") {
        fs::path out = args.empty() ? root / "assets/wallpapers" : fs::path(args[0]);
        std::vector<std::string> names(args.size() > 1 ? args.begin() + 1 : args.end(), args.end());
        return wallpapers(out, names);
    }
    if (cmd == "cursor") {
        if (!args.empty() && PLAIN.count(args[0])) {
            plainTheme(args.size() > 1 ? fs::path(args[1]) : root / ("assets/cursors/revish-" + args[0]), args[0]);
            return 0;
        }
        skyGlass(args.empty() ? root / "assets/cursors/revish-sky-glass" : fs::path(args[0]));
        return 0;
    }
    if (cmd == "pixel-icons") return pixelIcons(args.empty() ? root / "assets/pixel-icons" : fs::path(args[0]));
    if (cmd == "app-icons") return appIcons(args.empty() ? root / "assets/app-icons" : fs::path(args[0]));
    if (cmd == "nox-cat") return noxCat(args.empty() ? root / "assets/nox" : fs::path(args[0]));
    if (cmd == "sounds") return soundFiles(args.empty() ? root / "assets/sounds" : fs::path(args[0]));
    if (cmd == "sound-demo" && args.size() == 1) { std::ofstream(args[0], std::ios::binary | std::ios::trunc) << sounds::wav(sounds::demo()); return 0; }
    fprintf(stderr, "revish-assets: unknown command %s\n", cmd.c_str());
    return 2;
}
