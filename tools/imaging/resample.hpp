// resample.hpp — Pillow's resampling (Resample.c: its kernels, fixed point and pass order) and its resize of an RGBA
// image (premultiplied while filtered), on plain byte buffers. Shared by revish-imaging and revish-assets.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

// ------------------------------------------------------------------------------------------- Pillow's resampling
struct Filter { double (*fn)(double); double support; };
static double sinc(double x) { if (x == 0.0) return 1.0; x *= M_PI; return std::sin(x) / x; }
static double lanczos(double x) { return -3.0 <= x && x < 3.0 ? sinc(x) * sinc(x / 3) : 0.0; }
static double bicubic(double x) {
    const double a = -0.5;
    if (x < 0.0) x = -x;
    if (x < 1.0) return ((a + 2.0) * x - (a + 3.0)) * x * x + 1;
    if (x < 2.0) return (((x - 5) * x + 8) * x - 4) * a;
    return 0.0;
}
static const Filter LANCZOS = {lanczos, 3.0}, BICUBIC = {bicubic, 2.0};
static const int PRECISION_BITS = 32 - 8 - 2;

struct Coeffs { int ksize; std::vector<int> bounds; std::vector<int> kk; };
static Coeffs precompute(int inSize, float in0, float in1, int outSize, const Filter& f) {
    double scale = (double)(in1 - in0) / outSize, filterscale = scale < 1.0 ? 1.0 : scale;
    double support = f.support * filterscale;
    Coeffs c;
    c.ksize = (int)std::ceil(support) * 2 + 1;
    c.bounds.assign(size_t(outSize) * 2, 0);
    std::vector<double> pre(size_t(outSize) * c.ksize, 0.0);
    for (int xx = 0; xx < outSize; xx++) {
        double center = in0 + (xx + 0.5) * scale, ww = 0.0, ss = 1.0 / filterscale;
        int xmin = (int)(center - support + 0.5);
        if (xmin < 0) xmin = 0;
        int xmax = (int)(center + support + 0.5);
        if (xmax > inSize) xmax = inSize;
        xmax -= xmin;
        double* k = &pre[size_t(xx) * c.ksize];
        for (int x = 0; x < xmax; x++) { double w = f.fn((x + xmin - center + 0.5) * ss); k[x] = w; ww += w; }
        for (int x = 0; x < xmax; x++) if (ww != 0.0) k[x] /= ww;
        c.bounds[xx * 2] = xmin;
        c.bounds[xx * 2 + 1] = xmax;

    }
    c.kk.resize(pre.size());
    for (size_t i = 0; i < pre.size(); i++)
        c.kk[i] = pre[i] < 0 ? (int)(-0.5 + pre[i] * (1 << PRECISION_BITS)) : (int)(0.5 + pre[i] * (1 << PRECISION_BITS));
    return c;
}
static inline uint8_t clip8(long long v) {
    v >>= PRECISION_BITS;
    return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
}

// an image as channels of bytes (Pillow's 8-bit bands): w × h × n
struct Bands { int w = 0, h = 0, n = 0; std::vector<uint8_t> px; uint8_t& at(int x, int y, int c) { return px[(size_t(y) * w + x) * n + c]; } };

// one pass of Pillow's resampling along x (horizontal) or y, over rows / columns [first, first + count) of the other axis
static Bands pass(const Bands& in, bool horizontal, int outSize, const Coeffs& c, int first, int count) {
    Bands t;
    t.n = in.n;
    t.w = horizontal ? outSize : count;
    t.h = horizontal ? count : outSize;
    t.px.assign(size_t(t.w) * t.h * t.n, 0);
    for (int o = 0; o < outSize; o++) {
        int min = c.bounds[o * 2], len = c.bounds[o * 2 + 1];
        const int* k = &c.kk[size_t(o) * c.ksize];
        for (int j = 0; j < count; j++)
            for (int ch = 0; ch < in.n; ch++) {
                long long ss = 1LL << (PRECISION_BITS - 1);
                for (int i = 0; i < len; i++) {
                    size_t at = horizontal ? (size_t(j + first) * in.w + min + i) : (size_t(min + i) * in.w + j + first);
                    ss += (long long)in.px[at * in.n + ch] * k[i];
                }
                (horizontal ? t.at(o, j, ch) : t.at(j, o, ch)) = clip8(ss);
            }
    }
    return t;
}

static Bands resample(const Bands& in, int w, int h, const Filter& f, float bx0 = 0, float by0 = 0, float bx1 = -1, float by1 = -1) {
    if (bx1 < 0) bx1 = float(in.w);
    if (by1 < 0) by1 = float(in.h);
    Coeffs ch = precompute(in.w, bx0, bx1, w, f), cv = precompute(in.h, by0, by1, h, f);
    bool needH = w != in.w || bx0 != 0 || bx1 != float(w), needV = h != in.h || by0 != 0 || by1 != float(h);
    Bands cur = in;
    // Pillow's order: vertical first only when the height shrinks by more than twice what the width does
    bool horizontalFirst = !((in.h - h) > 0 && (in.h - h) > (in.w - w) * 2);
    if (horizontalFirst) {
        if (needH) {                                        // only over the rows the vertical pass reads
            int first = cv.bounds[0], last = cv.bounds[h * 2 - 2] + cv.bounds[h * 2 - 1];
            for (int i = 0; i < h; i++) cv.bounds[i * 2] -= first;
            cur = pass(cur, true, w, ch, first, last - first);
        }
        if (needV) cur = pass(cur, false, h, cv, 0, cur.w);
    } else {
        if (needV) cur = pass(cur, false, h, cv, 0, cur.w);
        if (needH) cur = pass(cur, true, w, ch, 0, cur.h);
    }
    return cur;
}


static inline uint8_t muldiv255(unsigned a, unsigned b) { unsigned t = a * b + 128; return uint8_t(((t >> 8) + t) >> 8); }

// Pillow's resize of an RGBA image: premultiplied while it is filtered
static Bands resizeRgba(Bands im, int w, int h, const Filter& f) {
    for (size_t i = 0; i < im.px.size(); i += 4) {
        unsigned a = im.px[i + 3];
        for (int c = 0; c < 3; c++) im.px[i + c] = muldiv255(im.px[i + c], a);
    }
    Bands out = resample(im, w, h, f);
    for (size_t i = 0; i < out.px.size(); i += 4) {
        unsigned a = out.px[i + 3];
        if (a == 0 || a == 255) continue;
        for (int c = 0; c < 3; c++) out.px[i + c] = (uint8_t)std::min(255u, (255u * out.px[i + c]) / a);
    }
    return out;
}
