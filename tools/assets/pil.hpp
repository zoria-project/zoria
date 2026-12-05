// pil.hpp — the part of Pillow the asset builders draw with, ported from Pillow 13's C (libImaging: Draw.c, BoxBlur.c,
// RankFilter.c, AlphaComposite.c, Chops.c, Effects.c, Geometry.c, and the argument handling of _imaging.c and
// ImageDraw.py), so that a picture drawn here is the picture the Python builders drew, pixel for pixel.
//
// Images are "L" (one byte a pixel) or "RGB"/"RGBA" (four bytes a pixel, as Pillow stores them). Drawing never blends:
// Pillow only blends when RGBA is drawn onto RGB, which the builders never do.
#pragma once
#include "../imaging/resample.hpp"

#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <utility>
#include <vector>

namespace pil {

enum Mode { L, RGB, RGBA };
using Ink = std::array<uint8_t, 4>;                           // r, g, b, a (an L image uses the first byte)
using Pts = std::vector<std::pair<double, double>>;

inline uint8_t clip8i(long long v) { return uint8_t(v <= 0 ? 0 : v < 256 ? v : 255); }
inline Ink ink(int r, int g, int b, int a = 255) { return {clip8i(r), clip8i(g), clip8i(b), clip8i(a)}; }
inline Ink gray(int v) { return {clip8i(v), 0, 0, 0}; }

struct Image {
    Mode mode = L;
    int w = 0, h = 0;
    std::vector<uint8_t> px;
    int bpp() const { return mode == L ? 1 : 4; }
    uint8_t* at(int x, int y) { return &px[(size_t(y) * w + x) * bpp()]; }
    const uint8_t* at(int x, int y) const { return &px[(size_t(y) * w + x) * bpp()]; }
};

inline Image make(Mode m, int w, int h, Ink c = {0, 0, 0, 0}) {
    Image im;
    im.mode = m, im.w = w, im.h = h;
    if (m == L) im.px.assign(size_t(w) * h, c[0]);
    else {
        im.px.resize(size_t(w) * h * 4);
        for (size_t i = 0; i < im.px.size(); i += 4) memcpy(&im.px[i], c.data(), 4);
    }
    return im;
}

// ------------------------------------------------------------------------------------------- Draw.c: primitives
inline void point(Image& im, int x, int y, const Ink& ink) {
    if (x >= 0 && x < im.w && y >= 0 && y < im.h) {
        if (im.mode == L) *im.at(x, y) = ink[0];
        else memcpy(im.at(x, y), ink.data(), 4);
    }
}

inline void hline(Image& im, int x0, int y0, int x1, const Ink& ink) {
    if (y0 >= 0 && y0 < im.h) {
        if (x0 < 0) x0 = 0;
        else if (x0 >= im.w) return;
        if (x1 < 0) return;
        else if (x1 >= im.w) x1 = im.w - 1;
        for (; x0 <= x1; x0++) {
            if (im.mode == L) *im.at(x0, y0) = ink[0];
            else memcpy(im.at(x0, y0), ink.data(), 4);
        }
    }
}

inline void line(Image& im, int x0, int y0, int x1, int y1, const Ink& ink) {
    int i, n, e, dx, dy, xs, ys;
    dy = y1 - y0;
    if (dy < 0) {
        dy = -dy, ys = -1;
    } else if (dy == 0) {                                     // horizontal
        if (x1 > x0) hline(im, x0, y0, x1 - 1, ink);
        else if (x0 > x1) hline(im, x1 + 1, y0, x0, ink);
        return;
    } else {
        ys = 1;
    }
    dx = x1 - x0;
    if (dx < 0) dx = -dx, xs = -1;
    else xs = 1;
    n = (dx > dy) ? dx : dy;
    if (dx == 0) {                                            // vertical
        for (i = 0; i < dy; i++) { point(im, x0, y0, ink); y0 += ys; }
    } else if (dx > dy) {                                     // bresenham, horizontal slope
        n = dx;
        dy += dy;
        e = dy - dx;
        dx += dx;
        for (i = 0; i < n; i++) {
            point(im, x0, y0, ink);
            if (e >= 0) { y0 += ys; e -= dx; }
            e += dy;
            x0 += xs;
        }
    } else {                                                  // bresenham, vertical slope
        n = dy;
        dx += dx;
        e = dx - dy;
        dy += dy;
        for (i = 0; i < n; i++) {
            point(im, x0, y0, ink);
            if (e >= 0) { x0 += xs; e -= dy; }
            e += dx;
            y0 += ys;
        }
    }
}

// ROUND_UP / ROUND_DOWN: in the float type they are given (float in the polygon filler, double for wide lines)
template <class T> int roundUp(T f) { return (int)(f >= 0.0 ? std::floor(f + 0.5F) : -std::floor(std::fabs(f) + 0.5F)); }
template <class T> int roundDown(T f) { return (int)(f >= 0.0 ? std::ceil(f - 0.5F) : -std::ceil(std::fabs(f) - 0.5F)); }

struct Edge { int d; int x0, y0; int xmin, ymin, xmax, ymax; float dx; };

inline void addEdge(Edge* e, int x0, int y0, int x1, int y1) {
    if (x0 <= x1) e->xmin = x0, e->xmax = x1;
    else e->xmin = x1, e->xmax = x0;
    if (y0 <= y1) e->ymin = y0, e->ymax = y1;
    else e->ymin = y1, e->ymax = y0;
    if (y0 == y1) {
        e->d = 0;
        e->dx = 0.0;
    } else {
        e->dx = ((float)(x1 - x0)) / (y1 - y0);
        e->d = y0 == e->ymin ? 1 : -1;
    }
    e->x0 = x0;
    e->y0 = y0;
}

// the scan line filler (no alpha blending: the hline32rgba branch is never taken)
inline void polygonGeneric(Image& im, int n, Edge* e, const Ink& ink) {
    if (n <= 0) return;
    std::vector<Edge*> table;
    int ymin = im.h - 1, ymax = 0;
    for (int i = 0; i < n; i++) {
        if (ymin > e[i].ymin) ymin = e[i].ymin;
        if (ymax < e[i].ymax) ymax = e[i].ymax;
        if (e[i].ymin == e[i].ymax) { hline(im, e[i].xmin, e[i].ymin, e[i].xmax, ink); continue; }
        table.push_back(e + i);
    }
    if (ymin < 0) ymin = 0;
    if (ymax > im.h) ymax = im.h;
    int count = int(table.size());
    std::vector<float> xx(size_t(count) * 2 + 1);
    for (; ymin <= ymax; ymin++) {
        int j = 0;
        for (int i = 0; i < count; i++) {
            Edge* current = table[i];
            if (ymin >= current->ymin && ymin <= current->ymax) {
                xx[j++] = (ymin - current->y0) * current->dx + current->x0;
                if (ymin == current->ymax && ymin < ymax) {   // needed to draw consistent polygons
                    xx[j] = xx[j - 1];
                    j++;
                } else if ((ymin == current->ymin || ymin == current->ymax) && current->dx != 0) {
                    for (int k = 0; k < i; k++) {             // connect discontiguous corners
                        Edge* other = table[k];
                        if ((ymin != other->ymin && ymin != other->ymax) || other->dx == 0) continue;
                        if (roundf(xx[j - 1]) == roundf((ymin - other->y0) * other->dx + other->x0)) {
                            int offset = ymin == current->ymax ? -1 : 1;
                            float adjacent = (ymin + offset - current->y0) * current->dx + current->x0;
                            if (ymin + offset >= other->ymin && ymin + offset <= other->ymax) {
                                float adjacentOther = (ymin + offset - other->y0) * other->dx + other->x0;
                                if (xx[j - 1] > adjacent + 1 && xx[j - 1] > adjacentOther + 1)
                                    xx[j - 1] = roundf((float)fmax(adjacent, adjacentOther)) + 1;
                                else if (xx[j - 1] < adjacent - 1 && xx[j - 1] < adjacentOther - 1)
                                    xx[j - 1] = roundf((float)fmin(adjacent, adjacentOther)) - 1;
                                break;
                            }
                        }
                    }
                }
            }
        }
        std::sort(xx.begin(), xx.begin() + j);
        for (int i = 1; i < j; i += 2) hline(im, roundUp(xx[i - 1]), ymin, roundDown(xx[i]), ink);
    }
}

inline void wideLine(Image& im, int x0, int y0, int x1, int y1, const Ink& ink, int width) {
    int dx = x1 - x0, dy = y1 - y0;
    if (dx == 0 && dy == 0) { point(im, x0, y0, ink); return; }
    double big = hypot(dx, dy), small = (width - 1) / 2.0;
    double ratioMax = roundUp(small) / big, ratioMin = roundDown(small) / big;
    int dxmin = roundDown(ratioMin * dy), dxmax = roundDown(ratioMax * dy);
    int dymin = roundDown(ratioMin * dx), dymax = roundDown(ratioMax * dx);
    int v[4][2] = {{x0 - dxmin, y0 + dymax}, {x1 - dxmin, y1 + dymax}, {x1 + dxmax, y1 - dymin}, {x0 + dxmax, y0 - dymin}};
    Edge e[4];
    for (int i = 0; i < 4; i++) addEdge(e + i, v[i][0], v[i][1], v[(i + 1) % 4][0], v[(i + 1) % 4][1]);
    polygonGeneric(im, 4, e, ink);
}

inline void rectangle(Image& im, int x0, int y0, int x1, int y1, const Ink& ink, bool fill, int width) {
    if (y0 > y1) std::swap(y0, y1);
    if (fill) {
        if (y0 < 0) y0 = 0;
        else if (y0 >= im.h) return;
        if (y1 < 0) return;
        else if (y1 > im.h) y1 = im.h;
        for (int y = y0; y <= y1; y++) hline(im, x0, y, x1, ink);
    } else {
        if (width == 0) width = 1;
        for (int i = 0; i < width; i++) {
            hline(im, x0, y0 + i, x1, ink);
            hline(im, x0, y1 - i, x1, ink);
            line(im, x1 - i, y0 + width, x1 - i, y1 - width + 1, ink);
            line(im, x0 + i, y0 + width, x0 + i, y1 - width + 1, ink);
        }
    }
}

inline void polygonFill(Image& im, const std::vector<int>& xy, const Ink& ink) {
    int count = int(xy.size() / 2);
    if (count <= 0) return;
    std::vector<Edge> e(count);
    int i, n;
    for (i = n = 0; i < count - 1; i++) {
        int x0 = xy[i * 2], y0 = xy[i * 2 + 1], x1 = xy[i * 2 + 2], y1 = xy[i * 2 + 3];
        if (y0 == y1 && i != 0 && y0 == xy[i * 2 - 1]) {    // a horizontal line right after another one
            Edge* last = &e[n - 1];
            if (x1 > x0 && x0 > xy[i * 2 - 2]) { last->xmax = x1; continue; }
            else if (x1 < x0 && x0 < xy[i * 2 - 2]) { last->xmin = x1; continue; }
        }
        addEdge(&e[n++], x0, y0, x1, y1);
    }
    if (xy[i * 2] != xy[0] || xy[i * 2 + 1] != xy[1]) addEdge(&e[n++], xy[i * 2], xy[i * 2 + 1], xy[0], xy[1]);
    polygonGeneric(im, n, e.data(), ink);
}

// ------------------------------------------------------------------------------------- Draw.c: ellipses and arcs
// Points on the grid {(2x+x0, 2y+y0)} approximating a quarter of an ellipse with semi-axes a, b.
struct QuarterState { int32_t a, b, cx, cy, ex, ey; int64_t a2, b2, a2b2; int8_t finished; };

inline void quarterInit(QuarterState* s, int32_t a, int32_t b) {
    if (a < 0 || b < 0) {
        s->finished = 1;
    } else {
        s->a = a, s->b = b, s->cx = a, s->cy = b % 2, s->ex = a % 2, s->ey = b;
        s->a2 = (int64_t)a * a, s->b2 = (int64_t)b * b, s->a2b2 = s->a2 * s->b2;
        s->finished = 0;
    }
}
inline int64_t quarterDelta(QuarterState* s, int64_t x, int64_t y) { return llabs(s->a2 * y * y + s->b2 * x * x - s->a2b2); }
inline int8_t quarterNext(QuarterState* s, int32_t* rx, int32_t* ry) {
    if (s->finished) return -1;
    *rx = s->cx, *ry = s->cy;
    if (s->cx == s->ex && s->cy == s->ey) {
        s->finished = 1;
    } else {
        int32_t nx = s->cx, ny = s->cy + 2;
        int64_t nd = quarterDelta(s, nx, ny);
        if (nx > 1) {
            int64_t d = quarterDelta(s, s->cx - 2, s->cy + 2);
            if (nd > d) { nx = s->cx - 2; ny = s->cy + 2; nd = d; }
            d = quarterDelta(s, s->cx - 2, s->cy);
            if (nd > d) { nx = s->cx - 2; ny = s->cy; }
        }
        s->cx = nx, s->cy = ny;
    }
    return 0;
}

struct EllipseState {
    QuarterState o, i;
    int32_t py, pl, pr;
    int32_t cy[4], cl[4], cr[4];
    int8_t bufcnt, finished, leftmost;
};
inline void ellipseInit(EllipseState* s, int32_t a, int32_t b, int32_t w) {
    s->bufcnt = 0;
    s->leftmost = a % 2;
    quarterInit(&s->o, a, b);
    if (w < 1 || quarterNext(&s->o, &s->pr, &s->py) == -1) {
        s->finished = 1;
    } else {
        s->finished = 0;
        quarterInit(&s->i, a - 2 * (w - 1), b - 2 * (w - 1));
        s->pl = s->leftmost;
    }
}
inline int8_t ellipseNext(EllipseState* s, int32_t* rx0, int32_t* ry, int32_t* rx1) {
    if (s->bufcnt == 0) {
        if (s->finished) return -1;
        int32_t y = s->py, l = s->pl, r = s->pr, cx = 0, cy = 0;
        int8_t next;
        while ((next = quarterNext(&s->o, &cx, &cy)) != -1 && cy <= y) {}
        if (next == -1) s->finished = 1;
        else s->pr = cx, s->py = cy;
        while ((next = quarterNext(&s->i, &cx, &cy)) != -1 && cy <= y) l = cx;
        s->pl = next == -1 ? s->leftmost : cx;
        if ((l > 0 || l < r) && y > 0) { s->cl[s->bufcnt] = l == 0 ? 2 : l; s->cy[s->bufcnt] = y; s->cr[s->bufcnt] = r; ++s->bufcnt; }
        if (y > 0) { s->cl[s->bufcnt] = -r; s->cy[s->bufcnt] = y; s->cr[s->bufcnt] = -l; ++s->bufcnt; }
        if (l > 0 || l < r) { s->cl[s->bufcnt] = l == 0 ? 2 : l; s->cy[s->bufcnt] = -y; s->cr[s->bufcnt] = r; ++s->bufcnt; }
        s->cl[s->bufcnt] = -r; s->cy[s->bufcnt] = -y; s->cr[s->bufcnt] = -l; ++s->bufcnt;
    }
    --s->bufcnt;
    *rx0 = s->cl[s->bufcnt], *ry = s->cy[s->bufcnt], *rx1 = s->cr[s->bufcnt];
    return 0;
}

// the clipping tree: half-planes combined by AND / OR, through which each horizontal span is cut
enum ClipType { CT_AND, CT_OR, CT_CLIP };
struct ClipNode { ClipType type; double a, b, c; ClipNode* l; ClipNode* r; };
struct Event { int32_t x; int8_t type; };                     // 1 the left end, -1 the right end

inline void clipTreeTranspose(ClipNode* root) {
    if (!root) return;
    if (root->type == CT_CLIP) std::swap(root->a, root->b);
    clipTreeTranspose(root->l);
    clipTreeTranspose(root->r);
}
inline std::vector<Event> clipTreeDoClip(ClipNode* root, int32_t x0, int32_t y, int32_t x1) {
    if (!root) return {{x0, 1}, {x1, -1}};
    if (root->type == CT_CLIP) {
        double eps = 1e-9, A = root->a, B = root->b, C = root->c;
        if (fabs(A) < eps) {
            if (B * y + C < -eps) { x0 = 1; x1 = 0; }
        } else {
            double ix = -(B * y + C) / A;
            if (A * x0 + B * y + C < eps) x0 = (int32_t)lround(fmax(x0, ix));
            if (A * x1 + B * y + C < eps) x1 = (int32_t)lround(fmin(x1, ix));
        }
        if (x0 <= x1) return {{x0, 1}, {x1, -1}};
        return {};
    }
    std::vector<Event> l1 = clipTreeDoClip(root->l, x0, y, x1), l2 = clipTreeDoClip(root->r, x0, y, x1), out;
    size_t i1 = 0, i2 = 0;
    int32_t k1 = 0, k2 = 0;
    while (i1 < l1.size() || i2 < l2.size()) {
        Event t;
        if (i2 >= l2.size() || (i1 < l1.size() && (l1[i1].x < l2[i2].x || (l1[i1].x == l2[i2].x && l1[i1].type > l2[i2].type)))) {
            t = l1[i1++];
            k1 += t.type;
        } else {
            t = l2[i2++];
            k2 += t.type;
        }
        bool tailOpen = !out.empty() && out.back().type == 1, tailNone = out.empty() || out.back().type == -1;
        bool keep = root->type == CT_OR
            ? ((t.type == 1 && tailNone) || (t.type == -1 && k1 == 0 && k2 == 0))
            : ((t.type == 1 && tailNone && k1 > 0 && k2 > 0) || (t.type == -1 && tailOpen && (k1 == 0 || k2 == 0)));
        if (keep) out.push_back(t);
    }
    return out;
}

struct ClipEllipseState {
    EllipseState st{};
    ClipNode* root;
    ClipNode nodes[7];
    int32_t nodeCount;
    std::vector<Event> head;
    size_t at;
    int32_t y;
};
using ClipEllipseInit = void (*)(ClipEllipseState*, int32_t, int32_t, int32_t, float, float);

// resulting angles satisfy 0 <= al < 360, al <= ar <= al + 360
inline void normalizeAngles(float* al, float* ar) {
    if (*ar - *al >= 360) {
        *al = 0;
        *ar = 360;
    } else {
        *al = (float)fmod(*al < 0 ? 360 - fmod(-(double)*al, 360.0) : (double)*al, 360.0);
        *ar = (float)((double)*al + fmod(*ar < *al ? 360 - fmod((double)(*al - *ar), 360.0) : (double)(*ar - *al), 360.0));
    }
}

// an arc with caps orthogonal to the ellipse curve
inline void arcInit(ClipEllipseState* s, int32_t a, int32_t b, int32_t w, float al, float ar) {
    if (a < b) {                                              // transpose the coordinate system
        arcInit(s, b, a, w, 90 - ar, 90 - al);
        ellipseInit(&s->st, a, b, w);
        clipTreeTranspose(s->root);
        return;
    }
    ellipseInit(&s->st, a, b, w);
    s->head.clear(), s->at = 0;
    s->nodeCount = 0;
    normalizeAngles(&al, &ar);
    if (ar == al + 360) {
        s->root = nullptr;
        return;
    }
    ClipNode* lc = s->nodes + s->nodeCount++;
    ClipNode* rc = s->nodes + s->nodeCount++;
    lc->l = lc->r = rc->l = rc->r = nullptr;
    lc->type = rc->type = CT_CLIP;
    lc->a = -a * sin(al * M_PI / 180.0);
    lc->b = b * cos(al * M_PI / 180.0);
    lc->c = (a * a - b * b) * sin(al * M_PI / 90.0) / 2.0;
    rc->a = a * sin(ar * M_PI / 180.0);
    rc->b = -b * cos(ar * M_PI / 180.0);
    rc->c = (b * b - a * a) * sin(ar * M_PI / 90.0) / 2.0;
    if (fmod((double)al, 180.0) == 0 || fmod((double)ar, 180.0) == 0) {
        s->root = s->nodes + s->nodeCount++;
        s->root->l = lc;
        s->root->r = rc;
        s->root->type = ar - al < 180 ? CT_AND : CT_OR;
    } else if (((int)(al / 180) + (int)(ar / 180)) % 2 == 1) {
        s->root = s->nodes + s->nodeCount++;
        s->root->l = s->nodes + s->nodeCount++;
        s->root->l->l = s->nodes + s->nodeCount++;
        s->root->l->r = lc;
        s->root->r = s->nodes + s->nodeCount++;
        s->root->r->l = s->nodes + s->nodeCount++;
        s->root->r->r = rc;
        s->root->type = CT_OR;
        s->root->l->type = CT_AND;
        s->root->r->type = CT_AND;
        s->root->l->l->type = CT_CLIP;
        s->root->r->l->type = CT_CLIP;
        s->root->l->l->l = s->root->l->l->r = nullptr;
        s->root->r->l->l = s->root->r->l->r = nullptr;
        s->root->l->l->a = s->root->l->l->c = 0;
        s->root->r->l->a = s->root->r->l->c = 0;
        s->root->l->l->b = (int)(al / 180) % 2 == 0 ? 1 : -1;
        s->root->r->l->b = (int)(ar / 180) % 2 == 0 ? 1 : -1;
    } else {
        s->root = s->nodes + s->nodeCount++;
        s->root->l = s->nodes + s->nodeCount++;
        s->root->r = s->nodes + s->nodeCount++;
        s->root->type = s->root->l->type = ar - al < 180 ? CT_AND : CT_OR;
        s->root->l->l = lc;
        s->root->l->r = rc;
        s->root->r->type = CT_CLIP;
        s->root->r->l = s->root->r->r = nullptr;
        s->root->r->a = s->root->r->c = 0;
        s->root->r->b = ar < 180 || ar > 540 ? 1 : -1;
    }
}

// a pie; also an arc with sharp caps
inline void pieInit(ClipEllipseState* s, int32_t a, int32_t b, int32_t w, float al, float ar) {
    ellipseInit(&s->st, a, b, w);
    s->head.clear(), s->at = 0;
    s->nodeCount = 0;
    double xl = a * cos(al * M_PI / 180.0), xr = a * cos(ar * M_PI / 180.0);
    double yl = b * sin(al * M_PI / 180.0), yr = b * sin(ar * M_PI / 180.0);
    ClipNode* lc = s->nodes + s->nodeCount++;
    ClipNode* rc = s->nodes + s->nodeCount++;
    lc->l = lc->r = rc->l = rc->r = nullptr;
    lc->type = rc->type = CT_CLIP;
    lc->a = -yl, lc->b = xl, lc->c = 0;
    rc->a = yr, rc->b = -xr, rc->c = 0;
    s->root = s->nodes + s->nodeCount++;
    s->root->l = lc;
    s->root->r = rc;
    s->root->type = ar - al < 180 ? CT_AND : CT_OR;
    if (ar - al < 90) {                                       // one more half-plane against spikes
        ClipNode* old = s->root;
        ClipNode* spike = s->nodes + s->nodeCount++;
        s->root = s->nodes + s->nodeCount++;
        s->root->l = old;
        s->root->r = spike;
        s->root->type = CT_AND;
        spike->l = spike->r = nullptr;
        spike->type = CT_CLIP;
        spike->a = (xl + xr) / 2.0;
        spike->b = (yl + yr) / 2.0;
        spike->c = 0;
    }
}

inline int8_t clipEllipseNext(ClipEllipseState* s, int32_t* rx0, int32_t* ry, int32_t* rx1) {
    int32_t x0, y, x1;
    while (s->at >= s->head.size() && ellipseNext(&s->st, &x0, &y, &x1) >= 0) {
        s->head = clipTreeDoClip(s->root, x0, y, x1);
        s->at = 0;
        s->y = y;
    }
    if (s->at < s->head.size()) {
        *ry = s->y;
        *rx0 = s->head[s->at++].x;
        assert(s->at < s->head.size());
        *rx1 = s->head[s->at++].x;
        return 0;
    }
    return -1;
}

inline void ellipseNew(Image& im, int x0, int y0, int x1, int y1, const Ink& ink, bool fill, int width) {
    int a = x1 - x0, b = y1 - y0;
    if (a < 0 || b < 0) return;
    if (fill) width = a + b;
    EllipseState st{};
    ellipseInit(&st, a, b, width);
    int32_t X0, Y, X1;
    while (ellipseNext(&st, &X0, &Y, &X1) != -1) hline(im, x0 + (X0 + a) / 2, y0 + (Y + b) / 2, x0 + (X1 + a) / 2, ink);
}

inline void clipEllipseNew(Image& im, int x0, int y0, int x1, int y1, float start, float end, const Ink& ink, int width, ClipEllipseInit init) {
    int a = x1 - x0, b = y1 - y0;
    if (a < 0 || b < 0) return;
    ClipEllipseState st{};
    init(&st, a, b, width, start, end);
    int32_t X0, Y, X1;
    while (clipEllipseNext(&st, &X0, &Y, &X1) >= 0) hline(im, x0 + (X0 + a) / 2, y0 + (Y + b) / 2, x0 + (X1 + a) / 2, ink);
}

inline void drawArc(Image& im, int x0, int y0, int x1, int y1, float start, float end, const Ink& ink, int width) {
    normalizeAngles(&start, &end);
    if (start + 360 == end) { ellipseNew(im, x0, y0, x1, y1, ink, false, width); return; }
    if (start == end) return;
    clipEllipseNew(im, x0, y0, x1, y1, start, end, ink, width, arcInit);
}

inline void drawPiesliceFill(Image& im, int x0, int y0, int x1, int y1, float start, float end, const Ink& ink) {
    normalizeAngles(&start, &end);
    if (start + 360 == end) { ellipseNew(im, x0, y0, x1, y1, ink, true, 0); return; }
    if (start == end) return;
    clipEllipseNew(im, x0, y0, x1, y1, start, end, ink, x1 + y1 - x0 - y0, pieInit);
}

// ------------------------------------------------------------------------- ImageDraw.py and _imaging.c's glue
// Coordinates arrive as Python floats and are cut to int with a C cast, as _imaging.c does.
struct Draw {
    Image& im;
    explicit Draw(Image& im) : im(im) {}

    void point(double x, double y, const Ink& ink) { pil::point(im, (int)x, (int)y, ink); }
    void line(const Pts& xy, const Ink& ink, int width = 1) {
        if (width == 0) return;
        size_t n = xy.size();
        if (width == 1) {
            for (size_t i = 0; i + 1 < n; i++) pil::line(im, (int)xy[i].first, (int)xy[i].second, (int)xy[i + 1].first, (int)xy[i + 1].second, ink);
            if (n >= 2) pil::point(im, (int)xy[n - 1].first, (int)xy[n - 1].second, ink);   // the last point
        } else {
            for (size_t i = 0; i + 1 < n; i++)
                wideLine(im, (int)xy[i].first, (int)xy[i].second, (int)xy[i + 1].first, (int)xy[i + 1].second, ink, width);
        }
    }
    void polygon(const Pts& xy, const Ink& fill) {
        std::vector<int> ixy;
        for (auto& [x, y] : xy) ixy.push_back((int)x), ixy.push_back((int)y);
        polygonFill(im, ixy, fill);
    }
    void rectangle(double x0, double y0, double x1, double y1, std::optional<Ink> fill, std::optional<Ink> outline = std::nullopt, int width = 1) {
        if (fill) pil::rectangle(im, (int)x0, (int)y0, (int)x1, (int)y1, *fill, true, 0);
        if (outline && outline != fill && width != 0) pil::rectangle(im, (int)x0, (int)y0, (int)x1, (int)y1, *outline, false, width);
    }
    void ellipse(double x0, double y0, double x1, double y1, std::optional<Ink> fill, std::optional<Ink> outline = std::nullopt, int width = 1) {
        if (fill) ellipseNew(im, (int)x0, (int)y0, (int)x1, (int)y1, *fill, true, 0);
        if (outline && outline != fill && width != 0) ellipseNew(im, (int)x0, (int)y0, (int)x1, (int)y1, *outline, false, width);
    }
    void arc(double x0, double y0, double x1, double y1, float start, float end, const Ink& ink, int width = 1) {
        if (width != 0) drawArc(im, (int)x0, (int)y0, (int)x1, (int)y1, start, end, ink, width);
    }
    // ImageDraw.rounded_rectangle, filled, all four corners
    void roundedRectangle(double fx0, double fy0, double fx1, double fy1, double radius, const Ink& fill) {
        double d = std::min({fx1 - fx0, fy1 - fy0, radius * 2});
        int x0 = (int)nearbyint(fx0), y0 = (int)nearbyint(fy0), x1 = (int)nearbyint(fx1), y1 = (int)nearbyint(fy1);
        bool fullX = d >= x1 - x0 - 1;
        if (fullX) d = x1 - x0;
        bool fullY = d >= y1 - y0 - 1;
        if (fullY) d = y1 - y0;
        if (fullX && fullY) { ellipse(fx0, fy0, fx1, fy1, fill); return; }
        if (d == 0) { rectangle(fx0, fy0, fx1, fy1, fill); return; }
        int r = int(std::floor(d / 2));
        int di = int(d);
        auto pie = [&](int a0, int b0, int a1, int b1, float s, float e) { drawPiesliceFill(im, a0, b0, a1, b1, s, e, fill); };
        if (fullX) {
            pie(x0, y0, x0 + di, y0 + di, 180, 360);
            pie(x0, y1 - di, x0 + di, y1, 0, 180);
        } else if (fullY) {
            pie(x0, y0, x0 + di, y0 + di, 90, 270);
            pie(x1 - di, y0, x1, y0 + di, 270, 90);
        } else {
            pie(x0, y0, x0 + di, y0 + di, 180, 270);
            pie(x1 - di, y0, x1, y0 + di, 270, 360);
            pie(x1 - di, y1 - di, x1, y1, 0, 90);
            pie(x0, y1 - di, x0 + di, y1, 90, 180);
        }
        if (fullX) pil::rectangle(im, x0, y0 + r + 1, x1, y1 - r - 1, fill, true, 0);
        else if (x1 - r - 1 >= x0 + r + 1) pil::rectangle(im, x0 + r + 1, y0, x1 - r - 1, y1, fill, true, 0);
        if (!fullX && !fullY) {
            pil::rectangle(im, x0, y0 + r + 1, x0 + r, y1 - r - 1, fill, true, 0);
            pil::rectangle(im, x1 - r, y0 + r + 1, x1, y1 - r - 1, fill, true, 0);
        }
    }
};

// ------------------------------------------------------------------------------------------ Image operations
inline Image convert(const Image& in, Mode to) {
    Image out = in;
    out.mode = to;
    if (in.mode == RGBA && to == RGB) for (size_t i = 3; i < out.px.size(); i += 4) out.px[i] = 255;
    else if (in.mode == RGB && to == RGBA) for (size_t i = 3; i < out.px.size(); i += 4) out.px[i] = 255;
    return out;
}
inline Image channel(const Image& in, int c) {
    Image out = make(L, in.w, in.h);
    for (size_t i = 0; i < out.px.size(); i++) out.px[i] = in.px[i * 4 + c];
    return out;
}
inline void putalpha(Image& im, const Image& alpha) {
    for (size_t i = 0; i < alpha.px.size(); i++) im.px[i * 4 + 3] = alpha.px[i];
}
inline Image merge3(const Image& l) {                         // Image.merge("RGB", (l, l, l))
    Image out = make(RGB, l.w, l.h, {0, 0, 0, 255});
    for (size_t i = 0; i < l.px.size(); i++) out.px[i * 4] = out.px[i * 4 + 1] = out.px[i * 4 + 2] = l.px[i];
    return out;
}
// Image.paste(im, (x, y)): the part that lands inside
inline void paste(Image& dst, const Image& src, int dx, int dy) {
    int n = dst.bpp();
    for (int y = 0; y < src.h; y++) {
        int ty = y + dy;
        if (ty < 0 || ty >= dst.h) continue;
        for (int x = 0; x < src.w; x++) {
            int tx = x + dx;
            if (tx >= 0 && tx < dst.w) memcpy(dst.at(tx, ty), src.at(x, y), n);
        }
    }
}

inline constexpr unsigned shiftForDiv255(unsigned a) { return ((a >> 8) + a) >> 8; }
inline void compositePixel(uint8_t* out, const uint8_t* dst, const uint8_t* src) {
    if (src[3] == 0) { memcpy(out, dst, 4); return; }
    const unsigned P = 7;
    unsigned blend = dst[3] * (255u - src[3]);
    unsigned outa255 = src[3] * 255u + blend;
    unsigned coef1 = src[3] * 255u * 255u * (1u << P) / outa255;
    unsigned coef2 = 255u * (1u << P) - coef1;
    for (int c = 0; c < 3; c++) out[c] = uint8_t(shiftForDiv255(src[c] * coef1 + dst[c] * coef2 + (0x80u << P)) >> P);
    out[3] = uint8_t(shiftForDiv255(outa255 + 0x80));
}
inline Image alphaComposite(const Image& dst, const Image& src) {    // Image.alpha_composite(dst, src)
    Image out = make(RGBA, dst.w, dst.h);
    for (size_t i = 0; i < out.px.size(); i += 4) compositePixel(&out.px[i], &dst.px[i], &src.px[i]);
    return out;
}
inline void alphaCompositeAt(Image& im, const Image& src, int dx, int dy) {   // im.alpha_composite(src, (dx, dy))
    for (int y = 0; y < src.h; y++) {
        int ty = y + dy;
        if (ty < 0 || ty >= im.h) continue;
        for (int x = 0; x < src.w; x++) {
            int tx = x + dx;
            if (tx < 0 || tx >= im.w) continue;
            uint8_t out[4];
            compositePixel(out, im.at(tx, ty), src.at(x, y));
            memcpy(im.at(tx, ty), out, 4);
        }
    }
}
inline Image multiply(const Image& a, const Image& b) {       // ImageChops.multiply (every byte, as Chops.c does)
    Image out = a;
    for (size_t i = 0; i < out.px.size(); i++) out.px[i] = uint8_t((int)a.px[i] * (int)b.px[i] / 255);
    return out;
}
inline Image overlay(const Image& a, const Image& b) {        // ImageChops.overlay
    Image out = a;
    for (size_t i = 0; i < out.px.size(); i++) {
        int x = a.px[i], y = b.px[i];
        out.px[i] = uint8_t(x < 128 ? (x * y) / 127 : 255 - ((255 - x) * (255 - y)) / 127);
    }
    return out;
}
template <class F> Image point(const Image& in, F fn) {       // Image.point(fn) on L: a table of round(fn(v)), clipped
    uint8_t lut[256];
    for (int v = 0; v < 256; v++) lut[v] = clip8i((long long)nearbyint(double(fn(v))));
    Image out = in;
    for (auto& p : out.px) p = lut[p];
    return out;
}
inline Image linearGradientL() {
    Image out = make(L, 256, 256);
    for (int y = 0; y < 256; y++) memset(out.at(0, y), y, 256);
    return out;
}
// Image.effect_noise: Gaussian noise from the C library's rand(), in the order Pillow draws it (one stream per process)
inline Image effectNoise(int w, int h, float sigma) {
    Image out = make(L, w, h);
    int nextok = 0;
    double thisv = 0, next = 0.0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            if (nextok) {
                thisv = next;
                nextok = 0;
            } else {
                double v1, v2, radius, factor;
                do {
                    v1 = rand() * (2.0 / RAND_MAX) - 1.0;
                    v2 = rand() * (2.0 / RAND_MAX) - 1.0;
                    radius = v1 * v1 + v2 * v2;
                } while (radius >= 1.0);
                factor = sqrt(-2.0 * log(radius) / radius);
                thisv = factor * v1;
                next = factor * v2;
            }
            double v = 128 + sigma * thisv;
            *out.at(x, y) = (uint8_t)(v <= 0 ? 0 : v < 256 ? v : 255);
        }
    return out;
}

// ---------------------------------------------------------------------------------- BoxBlur.c: GaussianBlur
inline void boxBlurLine(const uint8_t* in, uint8_t* out, int n, int lastx, int radius, int edgeA, int edgeB, uint32_t ww, uint32_t fw) {
    for (int c = 0; c < n; c++) {
        auto I = [&](int x) -> int { return in[x * n + c]; };
        uint32_t acc = I(0) * (radius + 1), bulk;
        for (int x = 0; x < edgeA - 1; x++) acc += I(x);
        acc += I(lastx) * (radius - edgeA + 1);
        auto move = [&](int sub, int add) { acc += I(add) - I(sub); };
        auto save = [&](int x, int left, int right) {
            bulk = (acc * ww) + (I(left) + I(right)) * fw;
            out[x * n + c] = (uint8_t)((bulk + (1u << 23)) >> 24);
        };
        if (edgeA <= edgeB) {
            for (int x = 0; x < edgeA; x++) { move(0, x + radius); save(x, 0, x + radius + 1); }
            for (int x = edgeA; x < edgeB; x++) { move(x - radius - 1, x + radius); save(x, x - radius - 1, x + radius + 1); }
            for (int x = edgeB; x <= lastx; x++) { move(x - radius - 1, lastx); save(x, x - radius - 1, lastx); }
        } else {
            for (int x = 0; x < edgeB; x++) { move(0, x + radius); save(x, 0, x + radius + 1); }
            for (int x = edgeB; x < edgeA; x++) { move(0, lastx); save(x, 0, lastx); }
            for (int x = edgeA; x <= lastx; x++) { move(x - radius - 1, lastx); save(x, x - radius - 1, lastx); }
        }
    }
}
inline void horizontalBoxBlur(Image& im, float floatRadius) {
    int radius = (int)floatRadius;
    uint32_t ww = (uint32_t)((float)(uint32_t)(1 << 24) / (floatRadius * 2 + 1));
    uint32_t fw = ((1 << 24) - (radius * 2 + 1) * ww) / 2;
    int edgeA = std::min(radius + 1, im.w), edgeB = std::max(im.w - radius - 1, 0);
    int n = im.bpp();
    std::vector<uint8_t> line(size_t(im.w) * n);
    for (int y = 0; y < im.h; y++) {
        boxBlurLine(im.at(0, y), line.data(), n, im.w - 1, radius, edgeA, edgeB, ww, fw);
        memcpy(im.at(0, y), line.data(), line.size());
    }
}
inline Image transpose(const Image& in) {
    Image out;
    out.mode = in.mode, out.w = in.h, out.h = in.w;
    out.px.resize(in.px.size());
    int n = in.bpp();
    for (int y = 0; y < in.h; y++)
        for (int x = 0; x < in.w; x++) memcpy(out.at(y, x), in.at(x, y), n);
    return out;
}
inline float gaussianBlurRadius(float radius, int passes) {
    float sigma2, Lf, l, a;
    sigma2 = radius * radius / passes;
    Lf = sqrt(12.0 * sigma2 + 1.0);
    l = floor((Lf - 1.0) / 2.0);
    a = (2 * l + 1) * (l * (l + 1) - 3 * sigma2);
    a /= 6 * (sigma2 - (l + 1) * (l + 1));
    return l + a;
}
inline Image gaussianBlur(const Image& in, float radius) {    // ImageFilter.GaussianBlur(radius), three box passes
    if (radius == 0) return in;
    float r = gaussianBlurRadius(radius, 3);
    Image out = in;
    if (r != 0) {
        for (int i = 0; i < 3; i++) horizontalBoxBlur(out, r);
        Image t = transpose(out);
        for (int i = 0; i < 3; i++) horizontalBoxBlur(t, r);
        out = transpose(t);
    }
    return out;
}

// ImageFilter.MinFilter(size): the image expanded by its edge pixels, then each window's smallest value
inline Image minFilter(const Image& in, int size) {
    int m = size / 2;
    Image out = make(L, in.w, in.h);
    for (int y = 0; y < in.h; y++)
        for (int x = 0; x < in.w; x++) {
            uint8_t v = 255;
            for (int j = -m; j <= m; j++) {
                int yy = std::clamp(y + j, 0, in.h - 1);
                const uint8_t* row = in.at(0, yy);
                for (int i = -m; i <= m; i++) v = std::min(v, row[std::clamp(x + i, 0, in.w - 1)]);
            }
            *out.at(x, y) = v;
        }
    return out;
}

// ------------------------------------------------------------------------------------------------- resize
enum Resample { NEAREST, BICUBIC_, LANCZOS_ };
inline Bands toBands(const Image& im) {
    Bands b;
    b.w = im.w, b.h = im.h, b.n = im.bpp();
    b.px = im.px;
    return b;
}
inline Image fromBands(const Bands& b, Mode m) {
    Image im;
    im.mode = m, im.w = b.w, im.h = b.h, im.px = b.px;
    return im;
}
inline Image resize(const Image& in, int w, int h, Resample f = BICUBIC_) {
    if (in.w == w && in.h == h) return in;
    if (f == NEAREST) {                                       // Geometry.c's ImagingScaleAffine
        double a0 = (double)(float)in.w / w, a4 = (double)(float)in.h / h;
        Image out = make(in.mode, w, h);
        std::vector<int> xin(w, -1);
        double xo = a0 * 0.5, yo = a4 * 0.5;
        int n = in.bpp();
        for (int x = 0; x < w; x++) {
            int xi = xo < 0.0 ? -1 : (int)xo;
            if (xi >= 0 && xi < in.w) xin[x] = xi;
            xo += a0;
        }
        for (int y = 0; y < h; y++) {
            int yi = yo < 0.0 ? -1 : (int)yo;
            if (yi >= 0 && yi < in.h)
                for (int x = 0; x < w; x++) if (xin[x] >= 0) memcpy(out.at(x, y), in.at(xin[x], yi), n);
            yo += a4;
        }
        return out;
    }
    const Filter& filter = f == LANCZOS_ ? LANCZOS : BICUBIC;
    if (in.mode == RGBA) return fromBands(resizeRgba(toBands(in), w, h, filter), RGBA);
    return fromBands(resample(toBands(in), w, h, filter), in.mode);
}

}  // namespace pil
