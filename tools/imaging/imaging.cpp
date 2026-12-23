// imaging.cpp — zoria-imaging: the picture work the shell needs, in C++ with QtGui's image readers (Qt is already
// ZORIA's own toolkit; no window, no QGuiApplication). The successor of scripts/palette.py --wallpaper and mono-icons.py.
//
//   zoria-imaging palette FILE        colours pulled out of a picture: one JSON object of Theme keys plus "_source"
//   zoria-imaging mono-icons [THEME]  masks for the applications' plate icons (the mono icon style); prints the index file
//
// Resampling follows Pillow's filters (the same kernels, the same fixed point, premultiplied alpha), so the masks and the
// thumbnails come out as the Python forerunner made them; the median cut is the same idea as Pillow's, not its code.
#include <QCoreApplication>
#include <QImage>
#include <QImageReader>
#include <QBuffer>
#include <QFile>

#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <clocale>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

// ------------------------------------------------------------------------------------------------- small helpers
static std::string env(const char* k, const std::string& def = "") { const char* v = getenv(k); return v && *v ? v : def; }
static std::string home() { return env("HOME"); }
static std::string trim(const std::string& s) {
    size_t b = s.find_first_not_of(" \t\r\n"), e = s.find_last_not_of(" \t\r\n");
    return b == std::string::npos ? "" : s.substr(b, e - b + 1);
}
static std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) { if (c == sep) { out.push_back(cur); cur.clear(); } else cur += c; }
    out.push_back(cur);
    return out;
}
static bool readFile(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}
static std::string jsonString(const std::string& s) {        // json.dumps of a string: ASCII only
    std::string out = "\"";
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        uint32_t cp;
        int len;
        if (c < 0x80) { cp = c; len = 1; }
        else if ((c >> 5) == 6 && i + 1 < s.size()) { cp = ((c & 0x1F) << 6) | (s[i + 1] & 0x3F); len = 2; }
        else if ((c >> 4) == 14 && i + 2 < s.size()) { cp = ((c & 0x0F) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F); len = 3; }
        else if ((c >> 3) == 30 && i + 3 < s.size()) { cp = ((c & 0x07) << 18) | ((s[i + 1] & 0x3F) << 12) | ((s[i + 2] & 0x3F) << 6) | (s[i + 3] & 0x3F); len = 4; }
        else { cp = 0xFFFD; len = 1; }
        i += len;
        char b[16];
        if (cp == '"') out += "\\\"";
        else if (cp == '\\') out += "\\\\";
        else if (cp == '\n') out += "\\n";
        else if (cp == '\r') out += "\\r";
        else if (cp == '\t') out += "\\t";
        else if (cp < 0x20 || (cp >= 0x7F && cp < 0x10000)) { snprintf(b, sizeof b, "\\u%04x", cp); out += cp == 0x7F ? std::string(1, char(0x7F)) : std::string(b); }
        else if (cp >= 0x10000) { cp -= 0x10000; snprintf(b, sizeof b, "\\u%04x\\u%04x", 0xD800 + (cp >> 10), 0xDC00 + (cp & 0x3FF)); out += b; }
        else out += char(cp);
    }
    return out + "\"";
}

#include "resample.hpp"

// Pillow's reduce(): the average of each fx × fy block (a partial block at the right or bottom edge averages what it has)
static Bands reduceBy(const Bands& in, int fx, int fy) {
    Bands out;
    out.w = (in.w + fx - 1) / fx, out.h = (in.h + fy - 1) / fy, out.n = in.n;
    out.px.assign(size_t(out.w) * out.h * out.n, 0);
    for (int y = 0; y < out.h; y++)
        for (int x = 0; x < out.w; x++) {
            int x0 = x * fx, x1 = std::min(in.w, x0 + fx), y0 = y * fy, y1 = std::min(in.h, y0 + fy);
            uint32_t n = uint32_t((x1 - x0) * (y1 - y0));
            uint32_t multiplier = (uint32_t)(4294967296.0f / (float)(256u * n)), amend = n / 2;
            for (int c = 0; c < in.n; c++) {
                uint32_t ss = amend;
                for (int yy = y0; yy < y1; yy++) for (int xx = x0; xx < x1; xx++) ss += in.px[(size_t(yy) * in.w + xx) * in.n + c];
                out.at(x, y, c) = uint8_t((uint64_t(ss) * multiplier) >> 24);
            }
        }
    return out;
}

// Pillow's thumbnail() of an RGB picture: an integer reduce first (reducing_gap 2), then bicubic to the exact size
static Bands thumbnail(const Bands& in, int w, int h) {
    int fx = int(double(in.w) / w / 2.0), fy = int(double(in.h) / h / 2.0);
    if (fx < 1) fx = 1;
    if (fy < 1) fy = 1;
    if (fx > 1 || fy > 1) {
        Bands r = reduceBy(in, fx, fy);
        return resample(r, w, h, BICUBIC, 0, 0, float(double(in.w) / fx), float(double(in.h) / fy));
    }
    return resample(in, w, h, BICUBIC);
}

static Bands bandsOf(const QImage& src, int n) {         // n = 3 (RGB) or 4 (RGBA, straight alpha)
    Bands b;
    if (src.depth() == 64) {                                // 16 bits a channel: Pillow keeps the high byte, Qt would round
        QImage wide = src.convertToFormat(QImage::Format_RGBA64);
        b.w = wide.width(), b.h = wide.height(), b.n = n;
        b.px.resize(size_t(b.w) * b.h * n);
        for (int y = 0; y < b.h; y++) {
            const quint16* line = reinterpret_cast<const quint16*>(wide.constScanLine(y));
            for (int x = 0; x < b.w; x++)
                for (int c = 0; c < n; c++) b.px[(size_t(y) * b.w + x) * n + c] = uint8_t(line[x * 4 + c] >> 8);
        }
        return b;
    }
    QImage img = src.convertToFormat(n == 4 ? QImage::Format_RGBA8888 : QImage::Format_RGB888);
    b.w = img.width(), b.h = img.height(), b.n = n;
    b.px.resize(size_t(b.w) * b.h * n);
    for (int y = 0; y < b.h; y++) memcpy(&b.px[size_t(y) * b.w * n], img.constScanLine(y), size_t(b.w) * n);
    return b;
}

// --------------------------------------------------------------------------------------------- wallpaper palette
using RGB = std::array<double, 3>;
static std::string hexc(const RGB& c) {
    char b[8];
    auto ch = [](double v) { long long r = (long long)std::nearbyint(v); return std::max(0LL, std::min(255LL, r)); };
    snprintf(b, sizeof b, "#%02llx%02llx%02llx", ch(c[0]), ch(c[1]), ch(c[2]));
    return b;
}
static RGB mix(const RGB& a, const RGB& b, double t) { return {a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t}; }
static double lum(const RGB& c) { return (0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2]) / 255.0; }
static double saturation(const RGB& c) { return (std::max({c[0], c[1], c[2]}) - std::min({c[0], c[1], c[2]})) / 255.0; }
// ---- contrast (WCAG 2: relative luminance of linear light; the ratio runs from 1 to 21)
static double linear(double v) { v /= 255.0; return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); }
static double relLum(const RGB& c) { return 0.2126 * linear(c[0]) + 0.7152 * linear(c[1]) + 0.0722 * linear(c[2]); }
static double contrast(const RGB& a, const RGB& b) {
    double x = relLum(a), y = relLum(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}
static void toHsl(const RGB& c, double& h, double& s, double& l) {
    double r = c[0] / 255.0, g = c[1] / 255.0, b = c[2] / 255.0, mx = std::max({r, g, b}), mn = std::min({r, g, b}), d = mx - mn;
    l = (mx + mn) / 2;
    s = d == 0 ? 0 : d / (1 - std::fabs(2 * l - 1));
    h = d == 0 ? 0 : mx == r ? std::fmod((g - b) / d, 6.0) : mx == g ? (b - r) / d + 2 : (r - g) / d + 4;
    h /= 6;
    if (h < 0) h += 1;
}
static RGB fromHsl(double h, double s, double l) {
    h = h - std::floor(h);
    double c = (1 - std::fabs(2 * l - 1)) * s, x = c * (1 - std::fabs(std::fmod(h * 6, 2.0) - 1)), m = l - c / 2, r = 0, g = 0, b = 0;
    int seg = int(h * 6) % 6;
    if (seg == 0) r = c, g = x; else if (seg == 1) r = x, g = c; else if (seg == 2) g = c, b = x;
    else if (seg == 3) g = x, b = c; else if (seg == 4) r = x, b = c; else r = c, b = x;
    return {std::clamp((r + m) * 255, 0.0, 255.0), std::clamp((g + m) * 255, 0.0, 255.0), std::clamp((b + m) * 255, 0.0, 255.0)};
}
// `c` moved along its own hue, lighter or darker (whichever way is away from `against`), until it stands `ratio`
// apart from it; when the hue runs out of room at full saturation, the saturation gives way (towards white or black).
// awayFrom: `against` is the colour drawn on `c` (text on an accent), so `c` moves away from it the same way.
static RGB ensure(RGB c, const RGB& against, double ratio, bool awayFrom = false) {
    (void)awayFrom;
    if (contrast(c, against) >= ratio) return c;
    double h, s, l;
    toHsl(c, h, s, l);
    bool lighter = relLum(against) < 0.18;                   // on a dark ground go up, on a light one go down
    for (int step = 0; step < 200 && contrast(c, against) < ratio; step++) {
        l += lighter ? 0.005 : -0.005;
        if (l > 0.97 || l < 0.03) { l = std::clamp(l, 0.03, 0.97); s *= 0.9; if (s < 0.01) break; }
        c = fromHsl(h, s, l);
    }
    if (contrast(c, against) < ratio) c = lighter ? RGB{255, 255, 255} : RGB{0, 0, 0};
    return c;
}

// the thumbnail's size the way Pillow's thumbnail() picks it: the aspect kept, inside 200 × 200
static std::pair<int, int> thumbSize(int w, int h, int x, int y) {
    if (x >= w && y >= h) return {w, h};
    double aspect = double(w) / h;
    auto roundAspect = [](double number, const std::function<double(double)>& key) {
        double lo = std::floor(number), hi = std::ceil(number);
        double pick = key(lo) <= key(hi) ? lo : hi;
        return std::max((int)pick, 1);
    };
    if (double(x) / y >= aspect) x = roundAspect(y * aspect, [&](double n) { return std::fabs(aspect - n / y); });
    else y = roundAspect(x / aspect, [&](double n) { return n == 0 ? 0 : std::fabs(aspect - x / n); });
    return {x, y};
}

// Pillow's median cut (Quant.c): a tree of boxes, the box with the most pixels split first (its own heap order kept),
// on the widest weighted axis; the high side takes the median colour and every colour equal to it on that axis. The
// palette is each leaf's average, left to right, and every pixel then goes to its nearest palette colour.
struct CBox {
    std::vector<std::pair<std::array<int, 3>, long long>> colours;
    long long count = 0, vol = -1;
    int l = -1, r = -1, index = -1;
};
static long long volumeOf(CBox& b) {
    if (b.vol >= 0) return b.vol;
    if (b.colours.empty()) return b.vol = 0;
    long long v = 1;
    for (int a = 0; a < 3; a++) {
        int lo = 255, hi = 0;
        for (auto& [c, n] : b.colours) lo = std::min(lo, c[a]), hi = std::max(hi, c[a]);
        v *= hi - lo + 1;
    }
    return b.vol = v;
}

// Pillow keys a colour by this hash and compares the hash, not the colour: colours that collide count as one, the first
// seen standing for them
static inline uint32_t pixelHash(int r, int g, int b) { return (uint32_t(r) * 463u) ^ ((uint32_t(g) << 8) * 10069u) ^ ((uint32_t(b) << 16) * 64997u); }

static std::vector<std::pair<long long, RGB>> medianCut(const Bands& img, int wanted) {
    std::map<uint32_t, size_t> keyIndex;                    // hash -> its entry in the root box
    std::vector<CBox> nodes(1);
    for (size_t i = 0; i < img.px.size(); i += 3) {
        uint32_t h = pixelHash(img.px[i], img.px[i + 1], img.px[i + 2]);
        auto it = keyIndex.find(h);
        if (it == keyIndex.end()) {
            keyIndex[h] = nodes[0].colours.size();
            nodes[0].colours.push_back({{img.px[i], img.px[i + 1], img.px[i + 2]}, 1});
        } else {
            nodes[0].colours[it->second].second++;
        }
        nodes[0].count++;
    }
    // QuantHeap: a max-heap by pixel count, 1-based, exactly as Pillow adds and removes
    std::vector<int> heap(1, -1);
    auto cmp = [&](int a, int b) { return nodes[a].count - nodes[b].count; };   // box_heap_cmp: the most pixels first
    auto add = [&](int v) {
        heap.push_back(-1);
        size_t k = heap.size() - 1;
        while (k != 1) {
            if (cmp(v, heap[k / 2]) <= 0) break;
            heap[k] = heap[k / 2];
            k >>= 1;
        }
        heap[k] = v;
    };
    auto removeTop = [&](int& out) {
        if (heap.size() <= 1) return false;
        out = heap[1];
        int v = heap.back();
        heap.pop_back();
        size_t count = heap.size() - 1, k = 1, l;
        if (count == 0) return true;
        for (; k * 2 <= count; k = l) {
            l = k * 2;
            if (l < count && cmp(heap[l], heap[l + 1]) < 0) l++;
            if (cmp(v, heap[l]) > 0) break;
            heap[k] = heap[l];
        }
        heap[k] = v;
        return true;
    };
    add(0);
    for (int left = wanted; --left > 0;) {
        int node;
        do { if (!removeTop(node)) goto done; } while (volumeOf(nodes[node]) == 1);
        {
            CBox& b = nodes[node];
            int lo[3] = {255, 255, 255}, hi[3] = {0, 0, 0};
            for (auto& [c, n] : b.colours) for (int a = 0; a < 3; a++) lo[a] = std::min(lo[a], c[a]), hi[a] = std::max(hi[a], c[a]);
            int f[3] = {(hi[0] - lo[0]) * 77, (hi[1] - lo[1]) * 150, (hi[2] - lo[2]) * 29}, axis = 0, best = f[0];
            for (int i = 1; i < 3; i++) if (best < f[i]) best = f[i], axis = i;
            auto sorted = b.colours;                         // the axis's list, highest value first
            std::stable_sort(sorted.begin(), sorted.end(), [&](auto& x, auto& y) { return x.first[axis] > y.first[axis]; });
            std::vector<char> right(sorted.size(), 0);
            long long acc = 0;
            size_t i = 0;
            while (i < sorted.size()) {                      // the high side takes the colour that crosses half the pixels
                acc += sorted[i].second;
                i++;
                if (acc * 2 > b.count) break;
            }
            if (i < sorted.size()) {                         // and every colour equal to it on this axis
                int split = sorted[i - 1].first[axis];
                while (i < sorted.size() && sorted[i].first[axis] == split) i++;
            }
            size_t nRight = 0;
            for (size_t j = i; j < sorted.size(); j++) right[j] = 1, nRight++;
            if (nRight == 0) {                               // nothing left below: the lowest group goes over instead
                int lowest = sorted.back().first[axis];
                for (size_t j = sorted.size(); j-- > 0 && sorted[j].first[axis] == lowest;) right[j] = 1;
            }
            CBox L, R;
            for (size_t j = 0; j < sorted.size(); j++) {
                CBox& side = right[j] ? R : L;
                side.colours.push_back(sorted[j]);
                side.count += sorted[j].second;
            }
            int li = int(nodes.size());
            nodes.push_back(std::move(L));
            nodes.push_back(std::move(R));
            nodes[node].l = li, nodes[node].r = li + 1;
            add(li);
            add(li + 1);
        }
    }
done:
    // the leaves, high side first, are the palette
    std::vector<int> leaves;
    std::function<void(int)> walk = [&](int n) {
        if (nodes[n].l < 0) { if (!nodes[n].colours.empty()) leaves.push_back(n); return; }
        walk(nodes[n].l);
        walk(nodes[n].r);
    };
    walk(0);
    size_t np = leaves.size();
    std::map<uint32_t, int> boxOf;                           // hash -> palette index
    for (size_t p = 0; p < np; p++)
        for (auto& [c, n] : nodes[leaves[p]].colours) boxOf[pixelHash(c[0], c[1], c[2])] = int(p);
    std::vector<std::array<int, 3>> pal(np);
    {
        std::vector<std::array<double, 3>> sum(np, {0, 0, 0});
        std::vector<long long> cnt(np, 0);
        for (size_t i = 0; i < img.px.size(); i += 3) {      // every pixel, its own values, in the box its key went to
            int p = boxOf[pixelHash(img.px[i], img.px[i + 1], img.px[i + 2])];
            for (int a = 0; a < 3; a++) sum[p][a] += img.px[i + a];
            cnt[p]++;
        }
        for (size_t p = 0; p < np; p++) for (int a = 0; a < 3; a++) pal[p][a] = cnt[p] ? (int)(.5 + sum[p][a] / double(cnt[p])) : 0;
    }
    auto dist = [](const std::array<int, 3>& x, const std::array<int, 3>& y) {
        long long d = 0;
        for (int a = 0; a < 3; a++) d += (long long)(x[a] - y[a]) * (x[a] - y[a]);
        return d;
    };
    std::vector<std::vector<int>> nearOrder(np);             // each palette colour's others, nearest first, then by index
    for (size_t i = 0; i < np; i++) {
        for (size_t j = 0; j < np; j++) nearOrder[i].push_back(int(j));
        std::stable_sort(nearOrder[i].begin(), nearOrder[i].end(), [&](int x, int y) { return dist(pal[i], pal[x]) < dist(pal[i], pal[y]); });
    }
    std::vector<long long> counts(np, 0);
    std::map<std::array<int, 3>, int> cache;
    for (size_t i = 0; i < img.px.size(); i += 3) {
        std::array<int, 3> c = {img.px[i], img.px[i + 1], img.px[i + 2]};
        auto hit = cache.find(c);
        if (hit != cache.end()) { counts[hit->second]++; continue; }
        int own = boxOf[pixelHash(c[0], c[1], c[2])], bestIdx = own;
        long long d0 = dist(pal[own], c), bestDist = d0, thr = d0 << 2;
        for (int j : nearOrder[own]) {
            if (dist(pal[own], pal[j]) > thr) break;
            long long d = dist(pal[j], c);
            if (d < bestDist) bestDist = d, bestIdx = j;
        }
        cache[c] = bestIdx;
        counts[bestIdx]++;
    }
    std::vector<std::pair<long long, int>> used;
    for (size_t p = 0; p < np; p++) if (counts[p]) used.push_back({counts[p], int(p)});
    std::sort(used.rbegin(), used.rend());                  // sorted(getcolors(), reverse=True)
    std::vector<std::pair<long long, RGB>> out;
    for (auto& [n, p] : used) out.push_back({n, RGB{double(pal[p][0]), double(pal[p][1]), double(pal[p][2])}});
    return out;
}

static void printJson(const std::vector<std::pair<std::string, std::string>>& kv) {
    printf("{\n");
    for (size_t i = 0; i < kv.size(); i++) printf("  %s: %s%s\n", jsonString(kv[i].first).c_str(), jsonString(kv[i].second).c_str(), i + 1 < kv.size() ? "," : "");
    printf("}\n");
}

static int palette(const std::string& path, bool opposite = false) {
    QImage src(QString::fromStdString(path));
    if (src.isNull()) {
        printJson({{"error", "cannot read " + fs::path(path).filename().string() + " (not a picture Qt can read)"}});
        return 1;
    }
    Bands rgb = bandsOf(src, 3);
    auto [tw, th] = thumbSize(rgb.w, rgb.h, 200, 200);
    if (tw != rgb.w || th != rgb.h) rgb = thumbnail(rgb, tw, th);
    auto cols = medianCut(rgb, 12);
    if (cols.empty()) { printJson({{"error", "the wallpaper has no colours to read"}}); return 1; }
    auto byLum = cols;
    std::stable_sort(byLum.begin(), byLum.end(), [](auto& a, auto& b) { return lum(a.second) < lum(b.second); });
    RGB darkest = byLum.front().second, brightest = byLum.back().second;
    double top = double(std::max(1LL, cols[0].first));
    auto vividList = cols;
    std::stable_sort(vividList.begin(), vividList.end(), [&](auto& a, auto& b) {
        return saturation(a.second) * (0.4 + a.first / top) < saturation(b.second) * (0.4 + b.first / top);
    });
    RGB vivid = vividList.back().second;
    // The shell is to stand out from the picture, not to melt into it (the user, 2026-12-10: "more contrast with the
    // wallpaper than one to one"). So first what the picture is as a whole: its mean colour and how light it is.
    RGB mean{0, 0, 0};
    RGB darkMean{0, 0, 0};                                    // the dark part of the picture, on average
    double wallLum = 0, darkShare = 0;                       // darkShare: how much of the picture is as dark as a dark ground
    const size_t count = size_t(rgb.w) * rgb.h;
    for (size_t i = 0; i < count; i++) {
        RGB c{double(rgb.px[i * 3]), double(rgb.px[i * 3 + 1]), double(rgb.px[i * 3 + 2])};
        for (int k = 0; k < 3; k++) mean[k] += c[k] / count;
        wallLum += relLum(c) / count;
        if (relLum(c) < 0.05) { darkShare += 1.0 / count; for (int k = 0; k < 3; k++) darkMean[k] += c[k]; }
    }
    double meanHue = 0, meanSat = 0, meanL = 0;
    toHsl(mean, meanHue, meanSat, meanL);
    const bool wallHasHue = saturation(mean) > 0.06;
    // The accent is the colour that stands apart in the picture: every vivid pixel votes for its hue, a hue far from
    // the picture's own counts for more, and a small patch can win (the blue hair on a wall of dark wine), which the
    // twelve averaged swatches above lose.
    const int BINS = 36;
    double votes[BINS] = {}, chroma[BINS] = {};
    RGB sum[BINS] = {};
    for (size_t i = 0; i < count; i++) {
        RGB c{double(rgb.px[i * 3]), double(rgb.px[i * 3 + 1]), double(rgb.px[i * 3 + 2])};
        double h, sat, l;
        toHsl(c, h, sat, l);
        if (sat < 0.3 || l < 0.18 || l > 0.88) continue;
        int b = int(h * BINS) % BINS;
        votes[b] += 1;
        chroma[b] += sat * (1 - std::fabs(2 * l - 1));
        for (int k = 0; k < 3; k++) sum[b][k] += c[k];
    }
    int bestBin = -1;
    double bestScore = 0;
    for (int b = 0; b < BINS; b++) {
        int lo = (b + BINS - 1) % BINS, hi = (b + 1) % BINS;
        double n = votes[lo] + votes[b] + votes[hi];
        if (votes[b] == 0 || n / count < 0.003) continue;
        double away = 1;
        if (wallHasHue) {
            double d = std::fabs((b + 0.5) / BINS - meanHue);
            away = std::min(d, 1 - d) / 0.5;                  // 0: the picture's own hue, 1: across the wheel
        }
        double score = std::sqrt(n / count) * ((chroma[lo] + chroma[b] + chroma[hi]) / n) * (0.3 + 0.7 * away);
        if (score > bestScore) bestScore = score, bestBin = b;
    }
    if (bestBin >= 0) vivid = {sum[bestBin][0] / votes[bestBin], sum[bestBin][1] / votes[bestBin], sum[bestBin][2] / votes[bestBin]};
    // Dark or light: as the picture is, or (asked for) the other way round, so that the panels lie on it like paper
    // on a dark desk or slate on a light one.
    // (By the picture as a whole, not by its two extremes: a white figure on a dark wall is a dark picture.)
    bool darkDesktop = (wallLum < 0.18) != opposite;
    // The picture gives the hues; the lightness is ours (the user, 2026-12-09: not one to one, with contrast). A colour
    // lifted straight out of a wallpaper is whatever the photograph happened to hold: a mid-grey background, an accent
    // one cannot read on it. So the background keeps the picture's tint but is taken to the dark or the light end,
    // and every colour drawn on it is moved along its own hue until it has the contrast its job needs (WCAG's ratio):
    // text 12 and more, dim text 5.5, faint text 3.2, the accent and the warning colours 4.5 (they are used as text),
    // frames 3; the text on the accent 4.5 against the accent.
    auto tinted = [&](const RGB& from, double lightness, double maxSat) {
        double h, sat, l;
        toHsl(from, h, sat, l);
        return fromHsl(h, std::min(sat, maxSat), lightness);
    };
    // The ground takes the accent's hue, not the picture's own, and where the picture is as dark as the ground would
    // be, the ground is a step lighter: an edge one can see against the wallpaper.
    const bool vividFound = saturation(vivid) > 0.12;
    const RGB& groundFrom = vividFound ? vivid : (darkDesktop ? darkest : brightest);
    RGB bg = darkDesktop ? tinted(groundFrom, 0.075, vividFound ? 0.3 : 0.38) : tinted(groundFrom, 0.945, vividFound ? 0.34 : 0.42);
    if (darkDesktop && darkShare > 0.5) {
        for (int k = 0; k < 3; k++) darkMean[k] /= darkShare * count;
        // up to a contrast of 1.3 with the wall, and never past what still counts as a dark ground
        for (double l = 0.08; l <= 0.24 && contrast(bg, darkMean) < 1.3; l += 0.005) {
            RGB next = tinted(groundFrom, l, vividFound ? 0.3 : 0.38);
            if (relLum(next) > 0.028) break;
            if (relLum(next) > relLum(darkMean)) bg = next;
        }
    }
    RGB fg = ensure(darkDesktop ? tinted(brightest, 0.93, 0.16) : tinted(darkest, 0.09, 0.22), bg, 12.0);
    RGB accent = saturation(vivid) > 0.12 ? vivid : fg;
    {
        double h, sat, l;
        toHsl(accent, h, sat, l);
        if (saturation(vivid) > 0.12) accent = fromHsl(h, std::max(sat, 0.5), l);     // a washed-out swatch is no accent
    }
    accent = ensure(accent, bg, 4.5);
    RGB onAccent = contrast(RGB{12, 12, 14}, accent) >= contrast(RGB{250, 250, 250}, accent) ? RGB{12, 12, 14} : RGB{250, 250, 250};
    if (contrast(onAccent, accent) < 4.5) accent = ensure(accent, onAccent, 4.5, /*awayFrom*/ true);
    // the semantic colours come from the picture too: a reddish swatch for errors, a warm one for warnings
    auto best = [&](const std::function<double(const RGB&)>& key) {
        RGB pick = cols[0].second;
        double v = key(pick);
        for (auto& [n, c] : cols) if (key(c) > v) v = key(c), pick = c;
        return pick;
    };
    RGB critical = best([](const RGB& c) { return (c[0] - std::max(c[1], c[2])) * (0.5 + saturation(c)); });
    RGB amber = best([](const RGB& c) { return (std::min(c[0], c[1]) - c[2]) * (0.5 + saturation(c)); });
    if (saturation(critical) < 0.12 || critical[0] <= std::max(critical[1], critical[2])) critical = mix(accent, {255, 72, 72}, 0.65);
    if (saturation(amber) < 0.12 || std::min(amber[0], amber[1]) <= amber[2]) amber = mix(accent, {255, 196, 72}, 0.65);
    // an error must not be mistaken for the accent or for a warning: red stays red (hue within 20° of it), amber stays
    // amber (25°..50°), each vivid, each readable
    auto held = [&](const RGB& c, double lo, double hi) {
        double h, sat, l;
        toHsl(c, h, sat, l);
        double deg = h * 360;
        if (deg > 180) deg -= 360;
        return fromHsl(std::clamp(deg, lo, hi) / 360.0 + (std::clamp(deg, lo, hi) < 0 ? 1 : 0), std::max(sat, 0.7), l);
    };
    critical = ensure(held(critical, -8, 12), bg, 4.5);
    amber = ensure(held(amber, 28, 48), bg, 4.5);
    RGB fgDim = ensure(mix(bg, fg, 0.55), bg, 5.5), fgFaint = ensure(mix(bg, fg, 0.3), bg, 3.2);
    RGB line = ensure(mix(mix(bg, fg, 0.62), accent, 0.45), bg, 3.0), lineDim = ensure(mix(bg, fg, 0.18), bg, 1.45);
    printJson({{"theme.bg", hexc(bg)}, {"theme.bgAlt", hexc(ensure(mix(bg, fg, 0.06), bg, 1.1))}, {"theme.bgRaised", hexc(ensure(mix(bg, fg, 0.13), bg, 1.22))}, {"theme.fg", hexc(fg)},
               {"theme.fgDim", hexc(fgDim)}, {"theme.fgFaint", hexc(fgFaint)},
               {"theme.line", hexc(line)}, {"theme.lineDim", hexc(lineDim)},
               {"theme.accent", hexc(accent)}, {"theme.onAccent", hexc(onAccent)},
               {"theme.critical", hexc(critical)}, {"theme.amber", hexc(amber)}, {"theme.scrim", "#b8" + hexc(mix(bg, {0, 0, 0}, 0.5)).substr(1)},
               {"_source", "wallpaper: " + fs::path(path).filename().string()}});
    return 0;
}

// ------------------------------------------------------------------------------------------------- mono icons
static const int SIZE = 128;

static std::string dataHome() { return env("XDG_DATA_HOME", home() + "/.local/share"); }
static std::vector<std::string> dataDirs() {
    std::vector<std::string> out;
    for (auto& d : split(env("XDG_DATA_DIRS", "/usr/local/share:/usr/share"), ':')) if (!d.empty()) out.push_back(d);
    return out;
}
static std::vector<std::string> roots() {
    std::vector<std::string> r = {dataHome() + "/icons", home() + "/.icons"};
    for (auto& d : dataDirs()) r.push_back(d + "/icons");
    return r;
}

// configparser.get(section, key): keys compared without case, "=" or ":" between key and value
static std::string iniValue(const std::string& path, const std::string& section, const std::string& key) {
    std::string text, cur, want = key;
    if (!readFile(path, text)) return "";
    std::transform(want.begin(), want.end(), want.begin(), ::tolower);
    std::string found;
    for (auto& raw : split(text, '\n')) {
        std::string line = trim(raw);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        if (line[0] == '[' && line.rfind(']') != std::string::npos && line.rfind(']') > 1) { cur = line.substr(1, line.rfind(']') - 1); continue; }
        if (cur != section) continue;
        size_t d = line.find_first_of("=:");
        if (d == std::string::npos) continue;
        std::string k = trim(line.substr(0, d));
        std::transform(k.begin(), k.end(), k.begin(), ::tolower);
        if (k == want) found = trim(line.substr(d + 1));
    }
    return found;
}

static std::string currentTheme() {                       // the shell's own (QS_ICON_THEME), then the platform theme's
    if (!env("QS_ICON_THEME").empty()) return env("QS_ICON_THEME");
    std::string config = env("XDG_CONFIG_HOME", home() + "/.config");
    std::vector<std::array<std::string, 3>> sources = {{config + "/qt6ct/qt6ct.conf", "Appearance", "icon_theme"}, {config + "/kdeglobals", "Icons", "Theme"}};
    if (env("QT_QPA_PLATFORMTHEME").rfind("kde", 0) == 0) std::reverse(sources.begin(), sources.end());
    for (auto& [path, section, key] : sources) {
        std::string v = iniValue(path, section, key);
        if (!v.empty()) return v;
    }
    return "hicolor";
}

static void chain(const std::string& theme, std::vector<std::string>& seen) {   // the theme, what it inherits, then hicolor
    if (theme.empty() || std::find(seen.begin(), seen.end(), theme) != seen.end()) return;
    seen.push_back(theme);
    for (auto& root : roots()) {
        std::string index = root + "/" + theme + "/index.theme";
        std::error_code ec;
        if (!fs::is_regular_file(index, ec)) continue;
        for (auto& parent : split(iniValue(index, "Icon Theme", "Inherits"), ',')) chain(trim(parent), seen);
        break;
    }
}

static int dirScore(const std::string& dirpath) {
    if (dirpath.find("scalable") != std::string::npos) return 1000;
    int best = 1;
    bool any = false;
    for (auto& part : fs::path(dirpath)) {
        std::string p = part.string();
        if (p.find('x') == std::string::npos) continue;
        std::string head = p.substr(0, p.find('x'));
        if (head.empty() || head.find_first_not_of("0123456789") != std::string::npos) continue;
        int v = atoi(head.c_str());
        best = any ? std::max(best, v) : v;
        any = true;
    }
    return any ? best : 1;
}

// os.walk(top, followlinks=True): a folder's files, then each of its folders in turn
static void walk(const std::string& top, const std::function<void(const std::string&, const std::vector<std::string>&)>& visit, std::set<std::string>& been) {
    std::error_code ec;
    std::string real = fs::canonical(top, ec).string();
    if (ec || been.count(real)) return;
    been.insert(real);
    std::vector<std::string> dirs, files;
    for (auto& e : fs::directory_iterator(top, ec)) {
        std::error_code e2;
        if (e.is_directory(e2)) dirs.push_back(e.path().filename().string());
        else files.push_back(e.path().filename().string());
    }
    visit(top, files);
    for (auto& d : dirs) walk(top + "/" + d, visit, been);
}

static std::map<std::string, std::string> lookup(const std::vector<std::string>& themes, std::vector<std::string>& order) {
    std::map<std::string, std::string> found;
    auto setDefault = [&](const std::string& k, const std::string& v) { if (!found.count(k)) { found[k] = v; order.push_back(k); } };
    for (auto& theme : themes) {
        std::map<std::string, std::pair<std::string, int>> here;
        std::vector<std::string> hereOrder;
        for (auto& root : roots()) {
            std::string top = root + "/" + theme;
            std::error_code ec;
            if (!fs::is_directory(top, ec)) continue;
            std::set<std::string> been;
            walk(top, [&](const std::string& dirpath, const std::vector<std::string>& files) {
                int score = dirScore(dirpath);
                for (auto& f : files) {
                    fs::path p(f);
                    std::string ext = p.extension().string(), name = p.stem().string();
                    if ((ext != ".svg" && ext != ".png") || found.count(name)) continue;
                    auto it = here.find(name);
                    if (it == here.end()) { here[name] = {dirpath + "/" + f, score}; hereOrder.push_back(name); }
                    else if (score > it->second.second) it->second = {dirpath + "/" + f, score};
                }
            }, been);
        }
        for (auto& n : hereOrder) setDefault(n, here[n].first);
    }
    for (auto& d : dataDirs()) {
        std::string pix = d + "/pixmaps";
        std::error_code ec;
        if (!fs::is_directory(pix, ec)) continue;
        for (auto& e : fs::directory_iterator(pix, ec)) {
            std::string ext = e.path().extension().string();
            if (ext == ".png" || ext == ".svg" || ext == ".xpm") setDefault(e.path().stem().string(), e.path().string());
        }
    }
    return found;
}

static std::set<std::string> appIcons() {
    std::set<std::string> names;
    std::vector<std::string> dirs = {dataHome() + "/applications"};
    for (auto& d : dataDirs()) dirs.push_back(d + "/applications");
    dirs.push_back(dataHome() + "/flatpak/exports/share/applications");
    dirs.push_back("/var/lib/flatpak/exports/share/applications");
    for (auto& d : dirs) {
        std::error_code ec;
        if (!fs::is_directory(d, ec)) continue;
        for (auto it = fs::recursive_directory_iterator(d, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (ec) break;
            if (it->path().extension() != ".desktop") continue;
            std::string text;
            if (!readFile(it->path().string(), text)) continue;
            for (auto& line : split(text, '\n'))
                if (line.rfind("Icon=", 0) == 0) { std::string n = trim(line.substr(5)); if (!n.empty()) names.insert(n); break; }
        }
    }
    return names;
}

static bool raster(const std::string& path, Bands& canvas) {
    QImage img;
    if (fs::path(path).extension() == ".svg") {
        std::string cmd = "timeout 10 rsvg-convert -w " + std::to_string(SIZE) + " -h " + std::to_string(SIZE) + " -a '";
        for (char c : path) cmd += c == '\'' ? std::string("'\\''") : std::string(1, c);
        cmd += "' 2>/dev/null";
        FILE* p = popen(cmd.c_str(), "r");
        if (!p) return false;
        std::string png;
        char buf[65536];
        size_t n;
        while ((n = fread(buf, 1, sizeof buf, p)) > 0) png.append(buf, n);
        if (pclose(p) != 0) return false;
        img.loadFromData(reinterpret_cast<const uchar*>(png.data()), int(png.size()));
    } else {
        img.load(QString::fromStdString(path));
    }
    if (img.isNull()) return false;
    Bands im = bandsOf(img, 4);
    double scale = double(SIZE) / std::max(im.w, im.h);     // small pictures too: up to the canvas, keeping the shape
    int w = std::max(1, (int)std::nearbyint(im.w * scale)), h = std::max(1, (int)std::nearbyint(im.h * scale));
    if (w != im.w || h != im.h) im = resizeRgba(im, w, h, LANCZOS);
    canvas = Bands();
    canvas.w = canvas.h = SIZE, canvas.n = 4;
    canvas.px.assign(size_t(SIZE) * SIZE * 4, 0);
    int ox = (SIZE - im.w) / 2, oy = (SIZE - im.h) / 2;
    for (int y = 0; y < im.h; y++)
        for (int x = 0; x < im.w; x++)
            for (int c = 0; c < 4; c++) canvas.at(ox + x, oy + y, c) = im.at(x, y, c);
    return true;
}

// the mask of a plate icon, or nothing when the icon is not one (its own silhouette is then the right glyph)
static bool plateMask(Bands& im, Bands& out) {
    std::vector<std::pair<int, int>> solid;
    for (int y = 0; y < SIZE; y++) for (int x = 0; x < SIZE; x++) if (im.at(x, y, 3) > 128) solid.push_back({x, y});
    if (solid.empty()) return false;
    int x0 = SIZE, x1 = -1, y0 = SIZE, y1 = -1;
    for (auto& [x, y] : solid) x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
    int box = (x1 - x0 + 1) * (y1 - y0 + 1);
    if (box < 0.35 * SIZE * SIZE || solid.size() < 0.80 * box) return false;
    auto lumAt = [&](int x, int y) { return (0.299 * im.at(x, y, 0) + 0.587 * im.at(x, y, 1) + 0.114 * im.at(x, y, 2)) / 255; };
    std::vector<double> ring;                               // the plate's own colour, a few pixels inside its edge
    for (auto& [x, y] : solid) {
        int d = std::min({x - x0, x1 - x, y - y0, y1 - y});
        if (d >= 3 && d <= 5) ring.push_back(lumAt(x, y));
    }
    if (ring.empty()) return false;
    std::sort(ring.begin(), ring.end());
    double base = ring[ring.size() / 2];
    out = Bands();
    out.w = out.h = SIZE, out.n = 4;
    out.px.assign(size_t(SIZE) * SIZE * 4, 0);
    for (int y = 0; y < SIZE; y++)
        for (int x = 0; x < SIZE; x++) {
            out.at(x, y, 0) = out.at(x, y, 1) = out.at(x, y, 2) = 255;
            int a = im.at(x, y, 3);
            if (!a) continue;
            double detail = std::min(1.0, std::max(0.0, (std::fabs(lumAt(x, y) - base) - 0.10) / 0.30));
            out.at(x, y, 3) = (uint8_t)(int)(a * std::max(detail, 0.22));
        }
    // a plate all of one colour inside has no picture to show: its outline then, two pixels wide, over the faint plate
    long long strong = 0;
    for (int y = 0; y < SIZE; y++)
        for (int x = 0; x < SIZE; x++) {
            double half = 0.5 * im.at(x, y, 3);
            if (out.at(x, y, 3) > half && half > 60) strong++;
        }
    if (strong < 0.03 * solid.size()) {
        for (auto& [x, y] : solid) {
            bool edge = false;
            for (int dx = -2; dx <= 2 && !edge; dx++)
                for (int dy = -2; dy <= 2 && !edge; dy++) {
                    int nx = x + dx, ny = y + dy;
                    edge = nx < 0 || nx >= SIZE || ny < 0 || ny >= SIZE || im.at(nx, ny, 3) <= 128;
                }
            if (edge) out.at(x, y, 3) = im.at(x, y, 3);
        }
    }
    return true;
}

// the index file as json.dumps writes a dict of strings
static std::string dumpIndex(const std::vector<std::pair<std::string, std::string>>& index, const std::vector<std::pair<std::string, std::string>>& seen) {
    std::string out = "{";
    bool first = true;
    for (auto& [k, v] : index) { out += (first ? "" : ", ") + jsonString(k) + ": " + jsonString(v); first = false; }
    out += std::string(first ? "" : ", ") + "\"_seen\": {";
    for (size_t i = 0; i < seen.size(); i++) out += (i ? ", " : "") + jsonString(seen[i].first) + ": " + jsonString(seen[i].second);
    return out + "}}";
}

// a flat JSON object of strings (the old index), in order; anything else is nothing
static std::vector<std::pair<std::string, std::string>> parseSeen(const std::string& text);

static int monoIcons(std::string theme) {
    if (theme.empty()) theme = currentTheme();
    std::string safe = theme;
    std::replace(safe.begin(), safe.end(), '/', '_');
    if (safe == "." || safe == "..") safe = "_";
    std::string cache = env("XDG_CACHE_HOME", home() + "/.cache") + "/zoria/mono-icons/" + safe;
    std::error_code ec;
    fs::create_directories(cache, ec);
    std::string indexFile = cache + "/index.json", old;
    std::vector<std::pair<std::string, std::string>> seen;
    if (readFile(indexFile, old)) seen = parseSeen(old);
    auto setSeen = [&](const std::string& k, const std::string& v) {
        for (auto& p : seen) if (p.first == k) { p.second = v; return; }
        seen.push_back({k, v});
    };
    auto getSeen = [&](const std::string& k) -> std::string { for (auto& p : seen) if (p.first == k) return p.second; return "\x01"; };
    std::vector<std::string> themes, order;
    chain(theme, themes);
    if (std::find(themes.begin(), themes.end(), "hicolor") == themes.end()) themes.push_back("hicolor");
    auto files = lookup(themes, order);
    std::vector<std::pair<std::string, std::string>> index;
    for (auto& name : appIcons()) {
        std::string path = name[0] == '/' ? name : files.count(name) ? files[name] : "";
        struct stat st;
        if (path.empty() || stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) continue;
        std::string stamp = path + ":" + std::to_string((long long)st.st_mtim.tv_sec * 1000000000LL + st.st_mtim.tv_nsec);
        std::string flat = name;
        std::replace(flat.begin(), flat.end(), '/', '_');
        std::string target = cache + "/" + flat + ".png";
        if (getSeen(name) == stamp) {
            if (fs::is_regular_file(target, ec)) index.push_back({name, "file://" + target});
            continue;
        }
        setSeen(name, stamp);
        Bands im, mask;
        if (raster(path, im) && plateMask(im, mask)) {
            QImage q(mask.px.data(), SIZE, SIZE, SIZE * 4, QImage::Format_RGBA8888);
            q.save(QString::fromStdString(target), "PNG");
            index.push_back({name, "file://" + target});
        } else {
            unlink(target.c_str());
        }
    }
    std::ofstream(indexFile, std::ios::trunc) << dumpIndex(index, seen);
    printf("%s\n", indexFile.c_str());
    return 0;
}

// the "_seen" object of an old index: {"name": "path:mtime", …}, read with a small JSON string scanner
static std::vector<std::pair<std::string, std::string>> parseSeen(const std::string& text) {
    std::vector<std::pair<std::string, std::string>> out;
    size_t at = text.find("\"_seen\"");
    if (at == std::string::npos) return out;
    at = text.find('{', at);
    if (at == std::string::npos) return out;
    auto str = [&](size_t& i, std::string& s) {
        if (i >= text.size() || text[i] != '"') return false;
        i++;
        s.clear();
        while (i < text.size() && text[i] != '"') {
            if (text[i] == '\\' && i + 1 < text.size()) {
                char e = text[++i];
                if (e == 'u' && i + 4 < text.size()) {
                    uint32_t cp = uint32_t(strtoul(text.substr(i + 1, 4).c_str(), nullptr, 16));
                    i += 4;
                    if (cp >= 0xD800 && cp < 0xDC00 && i + 6 < text.size() && text.compare(i + 1, 2, "\\u") == 0) {
                        uint32_t lo = uint32_t(strtoul(text.substr(i + 3, 4).c_str(), nullptr, 16));
                        cp = lo >= 0xDC00 && lo < 0xE000 ? 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00) : 0xFFFD;
                        i += 6;
                    }
                    if (cp < 0x80) s += char(cp);
                    else if (cp < 0x800) { s += char(0xC0 | (cp >> 6)); s += char(0x80 | (cp & 0x3F)); }
                    else if (cp < 0x10000) { s += char(0xE0 | (cp >> 12)); s += char(0x80 | ((cp >> 6) & 0x3F)); s += char(0x80 | (cp & 0x3F)); }
                    else { s += char(0xF0 | (cp >> 18)); s += char(0x80 | ((cp >> 12) & 0x3F)); s += char(0x80 | ((cp >> 6) & 0x3F)); s += char(0x80 | (cp & 0x3F)); }
                } else s += e == 'n' ? '\n' : e == 't' ? '\t' : e == 'r' ? '\r' : e;
            } else s += text[i];
            i++;
        }
        i++;
        return true;
    };
    size_t i = at + 1;
    for (;;) {
        while (i < text.size() && (isspace((unsigned char)text[i]) || text[i] == ',')) i++;
        if (i >= text.size() || text[i] == '}') break;
        std::string k, v;
        if (!str(i, k)) break;
        while (i < text.size() && (isspace((unsigned char)text[i]) || text[i] == ':')) i++;
        if (!str(i, v)) break;
        out.push_back({k, v});
    }
    return out;
}

// One raster frame from the history provider. Never save clipboard previews to disk.
static int clipThumbnail() {
    QFile input;
    if (!input.open(stdin, QIODevice::ReadOnly)) return 1;
    constexpr int limit = 16 * 1024 * 1024;
    QByteArray bytes;
    while (bytes.size() <= limit) {
        const auto chunk = input.read(65536);
        if (chunk.isEmpty()) break;
        bytes.append(chunk);
    }
    if (bytes.isEmpty() || bytes.size() > limit) return 1;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    const QByteArray format = reader.format().toLower();
    if (format != "png" && format != "jpeg" && format != "gif" && format != "webp"
        && format != "bmp" && format != "tiff" && format != "tif") return 1;
    const QSize size = reader.size();
    if (size.isEmpty() || qint64(size.width()) * size.height() > 16000000) return 1;
    reader.setAutoTransform(true);
    if (size.width() > 112 || size.height() > 112)
        reader.setScaledSize(size.scaled(112, 112, Qt::KeepAspectRatio).expandedTo(QSize(1,1)));
    const QImage frame = reader.read();
    if (frame.isNull() || frame.width() > 112 || frame.height() > 112) return 1;
    QBuffer png;
    if (!png.open(QIODevice::WriteOnly) || !frame.save(&png, "PNG")) return 1;
    puts(png.data().toBase64().constData());
    return 0;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);                       // image format plugins (JPEG, WebP, …) are found through it
    setlocale(LC_NUMERIC, "C");                             // Qt took the user's locale: numbers are read and written the C way
    std::string cmd = argc > 1 ? argv[1] : "";
    if (cmd == "clip-thumbnail") return clipThumbnail();
    if (cmd == "palette" && argc > 2) return palette(argv[2], (argc > 3 && std::string(argv[3]) == "opposite") || env("ZORIA_PALETTE_SIDE", "") == "opposite");   // the setting comes by the environment (through zoria-helper)
    // crop FILE X Y SIDE OUT.png [SIZE]: the square at (X, Y) with that side, in the picture's own pixels (as it is shown:
    // a camera's turn is applied first), scaled to SIZE x SIZE (512) and written as a PNG; the square is kept inside
    // the picture. `size FILE` prints "WIDTH HEIGHT" as shown. Your account picture, chosen and cropped (ROADMAP 44).
    if ((cmd == "crop" && argc > 6) || (cmd == "size" && argc > 2)) {
        QImageReader reader(QString::fromLocal8Bit(argv[2]));
        reader.setAutoTransform(true);
        QImage img = reader.read();
        if (img.isNull()) { fprintf(stderr, "zoria-imaging: %s is no picture this can read\n", argv[2]); return 1; }
        if (cmd == "size") { printf("%d %d\n", img.width(), img.height()); return 0; }
        int side = std::max(1, std::min({atoi(argv[5]), img.width(), img.height()}));
        int x = std::max(0, std::min(atoi(argv[3]), img.width() - side)), y = std::max(0, std::min(atoi(argv[4]), img.height() - side));
        int out = argc > 7 ? std::max(16, std::min(2048, atoi(argv[7]))) : 512;
        QImage cut = img.copy(x, y, side, side).scaled(out, out, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        if (!cut.save(QString::fromLocal8Bit(argv[6]), "PNG")) { fprintf(stderr, "zoria-imaging: cannot write %s\n", argv[6]); return 1; }
        printf("%d %d %d\n", x, y, side);
        return 0;
    }
    if (cmd == "debug-reduce" && argc > 4) {                 // Pillow's reduce() alone, raw RGB
        Bands r = reduceBy(bandsOf(QImage(QString::fromLocal8Bit(argv[2])), 3), atoi(argv[3]), atoi(argv[4]));
        fwrite(r.px.data(), 1, r.px.size(), stdout);
        return 0;
    }
    if (cmd == "debug-resample" && argc > 6) {               // FILE W H X1 Y1: bicubic from the box (0, 0, X1, Y1), raw RGB
        Bands r = resample(bandsOf(QImage(QString::fromLocal8Bit(argv[2])), 3), atoi(argv[3]), atoi(argv[4]), BICUBIC, 0, 0, float(atof(argv[5])), float(atof(argv[6])));
        fwrite(r.px.data(), 1, r.px.size(), stdout);
        return 0;
    }
    if (cmd == "debug-thumb" && argc > 2) {                  // the 200 px thumbnail, raw RGB (a parity check against Pillow)
        Bands rgb = bandsOf(QImage(QString::fromLocal8Bit(argv[2])), 3);
        auto [tw, th] = thumbSize(rgb.w, rgb.h, 200, 200);
        if (tw != rgb.w || th != rgb.h) rgb = thumbnail(rgb, tw, th);
        if (argc > 3) { for (auto& [n, c] : medianCut(rgb, 12)) printf("%lld %d %d %d\n", n, int(c[0]), int(c[1]), int(c[2])); return 0; }
        fwrite(rgb.px.data(), 1, rgb.px.size(), stdout);
        return 0;
    }
    if (cmd == "mono-icons") return monoIcons(argc > 2 ? argv[2] : "");
    fprintf(stderr, "usage: zoria-imaging palette FILE | mono-icons [THEME]\n");
    return 2;
}
