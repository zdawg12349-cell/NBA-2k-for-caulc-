// RetroHoops45 - software rasterizer implementation
#include "rasterizer.h"
#include <string.h>

namespace raster {

Target g_rt = {0, 0, 0, 0};
Stats g_stats = {0, 0, 0, 0};

void resetStats() { memset(&g_stats, 0, sizeof(g_stats)); }

void setTarget(uint16_t* color, uint16_t* depth, int w, int h) {
    g_rt.color = color; g_rt.depth = depth; g_rt.w = w; g_rt.h = h;
}

// ----------------------------------------------------------------- spans
static inline void spanSolid(uint16_t* cp, uint16_t* zp, int n, int32_t w, int32_t dw, uint16_t col) {
    while (n >= 2) {
        int32_t z0 = w >> 8; w += dw;
        int32_t z1 = w >> 8; w += dw;
        if (z0 > (int32_t)zp[0]) { zp[0] = (uint16_t)z0; cp[0] = col; }
        if (z1 > (int32_t)zp[1]) { zp[1] = (uint16_t)z1; cp[1] = col; }
        zp += 2; cp += 2; n -= 2;
    }
    if (n) {
        int32_t z0 = w >> 8;
        if (z0 > (int32_t)zp[0]) { zp[0] = (uint16_t)z0; cp[0] = col; }
    }
}
static inline void spanTest(uint16_t* cp, uint16_t* zp, int n, int32_t w, int32_t dw, uint16_t col) {
    for (int i = 0; i < n; ++i) { if ((w >> 8) > (int32_t)zp[i]) cp[i] = col; w += dw; }
}
static inline void spanGlass(uint16_t* cp, uint16_t* zp, int n, int32_t w, int32_t dw, uint16_t col) {
    for (int i = 0; i < n; ++i) { if ((w >> 8) > (int32_t)zp[i]) cp[i] = blend50(cp[i], col); w += dw; }
}
static inline void spanDarken(uint16_t* cp, uint16_t* zp, int n, int32_t w, int32_t dw) {
    for (int i = 0; i < n; ++i) { if ((w >> 8) + 48 >= (int32_t)zp[i]) cp[i] = darken(cp[i]); w += dw; }
}

static inline void spanDecal(uint16_t* cp, uint16_t* zp, int n, int32_t w, int32_t dw, uint16_t col) {
    for (int i = 0; i < n; ++i) { if ((w >> 8) + 64 >= (int32_t)zp[i]) cp[i] = col; w += dw; }
}
static inline void spanDecalGlow(uint16_t* cp, uint16_t* zp, int n, int32_t w, int32_t dw, uint16_t col) {
    for (int i = 0; i < n; ++i) { if ((w >> 8) + 64 >= (int32_t)zp[i]) cp[i] = blend50(cp[i], col); w += dw; }
}

static inline void spanShadow(uint16_t* cp, uint16_t* zp, int n, int32_t w, int32_t dw) {
    for (int i = 0; i < n; ++i) {
        uint16_t c = cp[i];
        if (!(c & 1) && (w >> 8) + 64 >= (int32_t)zp[i]) cp[i] = darken(c) | 1;
        w += dw;
    }
}

void triangle(const SV& a0, const SV& b0, const SV& c0, uint16_t color, int mode) {
    const SV* a = &a0; const SV* b = &b0; const SV* c = &c0;
    const SV* t;
    if (a->y > b->y) { t = a; a = b; b = t; }
    if (b->y > c->y) { t = b; b = c; c = t; }
    if (a->y > b->y) { t = a; a = b; b = t; }

    const int W = g_rt.w, H = g_rt.h;
    int yStart = (a->y + 7) >> 4;
    int yMid = (b->y + 7) >> 4;
    int yEnd = (c->y + 7) >> 4;
    if (yEnd <= 0 || yStart >= H || yStart >= yEnd) return;

    int32_t dx1 = b->x - a->x, dy1 = b->y - a->y;
    int32_t dx2 = c->x - a->x, dy2 = c->y - a->y;
    int32_t area = dx1 * dy2 - dx2 * dy1; // |coords| < 2^13.1 -> fits in int32
    if (area == 0) return;

    // Depth plane gradients (per pixel, Q8 depth units). One float divide per triangle.
    float inv = 16.0f / (float)area;
    float dw1 = (float)(b->w - a->w), dw2 = (float)(c->w - a->w);
    float gx = (dw1 * (float)dy2 - dw2 * (float)dy1) * inv;
    float gy = (dw2 * (float)dx1 - dw1 * (float)dx2) * inv;
    if (gx > 4194304.f) gx = 4194304.f; else if (gx < -4194304.f) gx = -4194304.f;
    if (gy > 4194304.f) gy = 4194304.f; else if (gy < -4194304.f) gy = -4194304.f;
    int32_t dwdx = (int32_t)gx, dwdy = (int32_t)gy;

    // Long edge a->c
    int32_t slopeAC = (int32_t)((dx2 << 16) / dy2);
    bool longLeft = area > 0;

    int y = yStart < 0 ? 0 : yStart;
    // w at (x = a.x, row centre)
    int32_t wAnchor = a->w + (int32_t)(((int64_t)dwdy * ((y << 4) + 8 - a->y)) >> 4);
    int32_t xAC = (a->x << 12) + (int32_t)(((int64_t)slopeAC * ((y << 4) + 8 - a->y)) >> 4);

    uint16_t* colRow = g_rt.color + y * W;
    uint16_t* zRow = g_rt.depth + y * W;
    ++g_stats.tris;

    for (int part = 0; part < 2; ++part) {
        const SV* e0 = part == 0 ? a : b;
        const SV* e1 = part == 0 ? b : c;
        int yLimit = part == 0 ? yMid : yEnd;
        if (yLimit > H) yLimit = H;
        if (y >= yLimit) continue;
        int32_t edy = e1->y - e0->y;
        if (edy <= 0) continue;
        int32_t slopeE = (int32_t)(((e1->x - e0->x) << 16) / edy);
        int32_t xE = (e0->x << 12) + (int32_t)(((int64_t)slopeE * ((y << 4) + 8 - e0->y)) >> 4);
        for (; y < yLimit; ++y) {
            int32_t xl = longLeft ? xAC : xE;
            int32_t xr = longLeft ? xE : xAC;
            int xs = (xl + 0x7FFF) >> 16;
            int xe = (xr + 0x7FFF) >> 16;
            if (xs < 0) xs = 0;
            if (xe > W) xe = W;
            int n = xe - xs;
            if (n > 0) {
                int32_t w = wAnchor + (int32_t)(((int64_t)dwdx * ((xs << 4) + 8 - a->x)) >> 4);
                g_stats.pixels += n;
                switch (mode) {
                case M_SOLID: spanSolid(colRow + xs, zRow + xs, n, w, dwdx, color); break;
                case M_TEST: spanTest(colRow + xs, zRow + xs, n, w, dwdx, color); break;
                case M_GLASS: spanGlass(colRow + xs, zRow + xs, n, w, dwdx, color); break;
                case M_DARKEN: spanDarken(colRow + xs, zRow + xs, n, w, dwdx); break;
                case M_SHADOW: spanShadow(colRow + xs, zRow + xs, n, w, dwdx); break;
                case M_DECAL: spanDecal(colRow + xs, zRow + xs, n, w, dwdx, color); break;
                case M_DECAL_GLOW: spanDecalGlow(colRow + xs, zRow + xs, n, w, dwdx, color); break;
                default: for (int i = 0; i < n; ++i) colRow[xs + i] = color; break;
                }
            }
            xAC += slopeAC; xE += slopeE; wAnchor += dwdy;
            colRow += W; zRow += W;
        }
    }
}

void line(const SV& a, const SV& b, uint16_t color, int width) {
    const int W = g_rt.w, H = g_rt.h;
    int32_t dx = b.x - a.x, dy = b.y - a.y;
    int32_t adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    int steps = (adx > ady ? adx : ady) >> 4;
    if (steps < 1) steps = 1;
    if (steps > 600) return;
    int32_t x = (a.x << 12) + 0x8000 - (8 << 12), y = (a.y << 12) + 0x8000 - (8 << 12);
    int32_t sx = (dx << 12) / steps, sy = (dy << 12) / steps;
    int32_t w = a.w, sw = (b.w - a.w) / steps;
    // second pixel for width 2: beside a steep line, below a shallow one
    const int ox = (width > 1 && ady > adx) ? 1 : 0, oy = (width > 1 && ady <= adx) ? 1 : 0;
    for (int i = 0; i <= steps; ++i) {
        int px = x >> 16, py = y >> 16;
        int32_t z = w >> 8;
        if ((unsigned)px < (unsigned)W && (unsigned)py < (unsigned)H) {
            int idx = py * W + px;
            if (z + 24 >= (int32_t)g_rt.depth[idx]) { g_rt.color[idx] = color; }
        }
        if (ox | oy) {
            int qx = px + ox, qy = py + oy;
            if ((unsigned)qx < (unsigned)W && (unsigned)qy < (unsigned)H) {
                int idx = qy * W + qx;
                if (z + 24 >= (int32_t)g_rt.depth[idx]) { g_rt.color[idx] = color; }
            }
        }
        x += sx; y += sy; w += sw;
    }
}

void rectDepth(int x0, int y0, int x1, int y1, uint16_t depth16, uint16_t color) {
    const int W = g_rt.w, H = g_rt.h;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > W) x1 = W;
    if (y1 > H) y1 = H;
    for (int y = y0; y < y1; ++y) {
        uint16_t* zp = g_rt.depth + y * W;
        uint16_t* cp = g_rt.color + y * W;
        for (int x = x0; x < x1; ++x)
            if (depth16 > zp[x]) { zp[x] = depth16; cp[x] = color; }
    }
}

// ------------------------------------------------------------------- 2D
void fillRect(int x, int y, int w, int h, uint16_t c) {
    int x1 = x + w, y1 = y + h;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x1 > g_rt.w) x1 = g_rt.w;
    if (y1 > g_rt.h) y1 = g_rt.h;
    for (int yy = y; yy < y1; ++yy) {
        uint16_t* p = g_rt.color + yy * g_rt.w;
        for (int xx = x; xx < x1; ++xx) p[xx] = c;
    }
}
void fillRectBlend(int x, int y, int w, int h, uint16_t c) {
    int x1 = x + w, y1 = y + h;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x1 > g_rt.w) x1 = g_rt.w;
    if (y1 > g_rt.h) y1 = g_rt.h;
    for (int yy = y; yy < y1; ++yy) {
        uint16_t* p = g_rt.color + yy * g_rt.w;
        for (int xx = x; xx < x1; ++xx) p[xx] = blend50(p[xx], c);
    }
}
void darkenRect(int x, int y, int w, int h) {
    int x1 = x + w, y1 = y + h;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x1 > g_rt.w) x1 = g_rt.w;
    if (y1 > g_rt.h) y1 = g_rt.h;
    for (int yy = y; yy < y1; ++yy) {
        uint16_t* p = g_rt.color + yy * g_rt.w;
        for (int xx = x; xx < x1; ++xx) p[xx] = darken(p[xx]);
    }
}
void hline(int x0, int x1, int y, uint16_t c) {
    if (y < 0 || y >= g_rt.h) return;
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (x0 < 0) x0 = 0;
    if (x1 >= g_rt.w) x1 = g_rt.w - 1;
    uint16_t* p = g_rt.color + y * g_rt.w;
    for (int x = x0; x <= x1; ++x) p[x] = c;
}
void vline(int x, int y0, int y1, uint16_t c) {
    if (x < 0 || x >= g_rt.w) return;
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    if (y0 < 0) y0 = 0;
    if (y1 >= g_rt.h) y1 = g_rt.h - 1;
    for (int y = y0; y <= y1; ++y) g_rt.color[y * g_rt.w + x] = c;
}
void rect(int x, int y, int w, int h, uint16_t c) {
    hline(x, x + w - 1, y, c); hline(x, x + w - 1, y + h - 1, c);
    vline(x, y, y + h - 1, c); vline(x + w - 1, y, y + h - 1, c);
}
void line2D(int x0, int y0, int x1, int y1, uint16_t c) {
    int dx = x1 - x0, dy = y1 - y0;
    int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    int sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1;
    int err = adx - ady;
    for (int i = 0; i < 2000; ++i) {
        if ((unsigned)x0 < (unsigned)g_rt.w && (unsigned)y0 < (unsigned)g_rt.h) g_rt.color[y0 * g_rt.w + x0] = c;
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 > -ady) { err -= ady; x0 += sx; }
        if (e2 < adx) { err += adx; y0 += sy; }
    }
}
void fillCircle(int cx, int cy, int r, uint16_t c) {
    for (int dy = -r; dy <= r; ++dy) {
        int dx = 0;
        while ((dx + 1) * (dx + 1) + dy * dy <= r * r + r) ++dx;
        hline(cx - dx, cx + dx, cy + dy, c);
    }
}

} // namespace raster
