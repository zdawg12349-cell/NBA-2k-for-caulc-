// RetroHoops45 - team database access, uniforms and procedural emblems
#include "teams.h"
#include "../engine/math3d.h"
#include "../engine/rasterizer.h"

using namespace m3d;

namespace teams {

const TeamDef& def(int t) { return TEAM_DEFS[(t >= 0 && t < NUM_TEAMS) ? t : 0]; }
const char* abbr(int t) { return def(t).abbr; }
const char* name(int t) { return def(t).name; }
const char* city(int t) { return def(t).city; }
RGB primary(int t) { const TeamDef& d = def(t); RGB c = {d.pr, d.pg, d.pb}; return c; }
RGB secondary(int t) { const TeamDef& d = def(t); RGB c = {d.sr, d.sg, d.sb}; return c; }
RGB accent(int t) { const TeamDef& d = def(t); RGB c = {d.ar, d.ag, d.ab}; return c; }
uint16_t color565(RGB c) { return (uint16_t)(((c.r & 0xF8) << 8) | ((c.g & 0xFC) << 3) | (c.b >> 3)); }

const char* styleName(int s) {
    static const char* const n[] = {"BALANCED", "3PT SHOOTING", "POWER BIGS", "FAST PACE", "DEFENSIVE", "SLASHERS"};
    return (s >= 0 && s < 6) ? n[s] : "?";
}

static int lum(RGB c) { return (c.r * 3 + c.g * 6 + c.b) / 10; }
static int dist(RGB a, RGB b) {
    int dr = a.r - b.r, dg = a.g - b.g, db = a.b - b.b;
    return (dr < 0 ? -dr : dr) + (dg < 0 ? -dg : dg) + (db < 0 ? -db : db);
}

Uniform uniform(int t, bool home) {
    Uniform u;
    RGB p = primary(t), s = secondary(t), a = accent(t);
    RGB white = {242, 242, 238}, black = {24, 24, 28};
    if (home) {
        u.jersey = p; u.trim = s; u.shorts = p; u.shortsTrim = s;
        u.number = lum(p) > 150 ? s : a;
        u.socks = lum(p) > 170 ? s : white;
    } else {
        // away: light jersey (accent if it is light, else white), trimmed in primary
        RGB light = lum(a) > 180 ? a : white;
        if (lum(p) > 185) light = s;          // very light primaries go dark away
        u.jersey = light; u.trim = p; u.shorts = light; u.shortsTrim = p;
        u.number = p;
        u.socks = p;
    }
    u.shoes = lum(s) < 90 ? s : black;
    return u;
}

void chooseUniforms(int homeTeam, int awayTeam, bool* homeUsesHome, bool* awayUsesHome) {
    *homeUsesHome = true;
    *awayUsesHome = false;
    Uniform h = uniform(homeTeam, true), a = uniform(awayTeam, false);
    if (dist(h.jersey, a.jersey) < 140) {
        Uniform a2 = uniform(awayTeam, true);
        if (dist(h.jersey, a2.jersey) >= 140) *awayUsesHome = true;
        else *homeUsesHome = false; // home switches to its light set
    }
}

// ------------------------------------------------------------------ emblems
static bool inPoly(float u, float v, const float* p, int n) {
    bool in = false;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        float xi = p[i * 2], yi = p[i * 2 + 1], xj = p[j * 2], yj = p[j * 2 + 1];
        if (((yi > v) != (yj > v)) && (u < (xj - xi) * (v - yi) / (yj - yi) + xi)) in = !in;
    }
    return in;
}
static bool inRect(float u, float v, float x0, float x1, float y0, float y1) { return u >= x0 && u <= x1 && v >= y0 && v <= y1; }
static float dist2(float u, float v, float x, float y) { return (u - x) * (u - x) + (v - y) * (v - y); }
static float segDist(float u, float v, float ax, float ay, float bx, float by) {
    float dx = bx - ax, dy = by - ay;
    float t = ((u - ax) * dx + (v - ay) * dy) / (dx * dx + dy * dy);
    t = clampf(t, 0, 1);
    return fsqrt(dist2(u, v, ax + dx * t, ay + dy * t));
}

static int shape(int e, float u, float v) {
    float r = fsqrt(u * u + v * v);
    switch (e) {
    case EMBLEM_CAKE: {
        if (inRect(u, v, -0.64f, 0.64f, -0.52f, -0.43f)) return 4;
        if (inRect(u, v, -0.52f, 0.52f, -0.43f, -0.04f)) {
            if (v > -0.13f) return 1;
            if (v > -0.27f && fsin(u * 17.0f) > 0.25f) return 1;
            if (dist2(u, v, -0.3f, -0.33f) < 0.0025f || dist2(u, v, 0.05f, -0.36f) < 0.0025f || dist2(u, v, 0.34f, -0.31f) < 0.0025f) return 4;
            return 3;
        }
        if (inRect(u, v, -0.32f, 0.32f, -0.04f, 0.29f)) {
            if (v > 0.2f) return 1;
            if (v > 0.07f && fsin(u * 21.0f + 1.0f) > 0.35f) return 1;
            return 3;
        }
        if (inRect(u, v, -0.035f, 0.035f, 0.29f, 0.5f)) return 4;
        if (dist2(u, v, 0, 0.58f) < 0.0049f) return 1;
        if (dist2(u, v, 0, 0.6f) < 0.012f) return 3;
        return 0;
    }
    case EMBLEM_RING:
        if (r > 0.43f && r < 0.62f) return 1;
        if (r < 0.22f) return 3;
        return 0;
    case EMBLEM_STAR: {
        float p[20];
        for (int i = 0; i < 10; ++i) {
            float a = PI * 0.5f + (float)i * PI / 5.0f, rr = (i & 1) ? 0.3f : 0.72f;
            p[i * 2] = fcos(a) * rr; p[i * 2 + 1] = fsin(a) * rr;
        }
        if (inPoly(u, v, p, 10)) return r < 0.18f ? 3 : 1;
        return 0;
    }
    case EMBLEM_SHIELD: {
        static const float p[] = {-0.55f, 0.58f, 0.55f, 0.58f, 0.55f, 0.0f, 0.0f, -0.66f, -0.55f, 0.0f};
        if (!inPoly(u, v, p, 5)) return 0;
        float d = v - (0.15f - 0.55f * fabs_(u));
        if (d > 0 && d < 0.17f) return 3;
        if (u > -0.05f && u < 0.05f) return 4;
        return 1;
    }
    case EMBLEM_DIAMOND: {
        float m = fabs_(u) + fabs_(v);
        if (m < 0.34f) return 3;
        if (m < 0.42f) return 0;
        if (m < 0.72f) return 1;
        return 0;
    }
    case EMBLEM_BOLT: {
        static const float p[] = {0.18f, 0.72f, -0.38f, 0.0f, -0.03f, 0.0f, -0.22f, -0.72f, 0.4f, 0.12f, 0.04f, 0.12f};
        return inPoly(u, v, p, 6) ? 1 : 0;
    }
    case EMBLEM_CROWN: {
        if (inRect(u, v, -0.56f, 0.56f, -0.47f, -0.27f)) return 3;
        static const float p[] = {-0.56f, -0.27f, 0.56f, -0.27f, 0.64f, 0.42f, 0.3f, 0.06f, 0.0f, 0.52f, -0.3f, 0.06f, -0.64f, 0.42f};
        if (dist2(u, v, 0, 0.56f) < 0.006f || dist2(u, v, 0.64f, 0.45f) < 0.005f || dist2(u, v, -0.64f, 0.45f) < 0.005f) return 4;
        return inPoly(u, v, p, 7) ? 1 : 0;
    }
    case EMBLEM_FLAME: {
        float uu = u - 0.1f * fsin(v * 4.0f);
        bool outer = (v <= -0.15f) ? (dist2(uu, v, 0, -0.15f) < 0.2f) : (v < 0.75f && fabs_(uu) < 0.447f * (1.0f - (v + 0.15f) / 0.9f));
        if (!outer) return 0;
        float vi = (v + 0.6f) / 0.62f - 0.6f;
        bool inner = (vi <= -0.15f) ? (dist2(uu / 0.62f, vi, 0, -0.15f) < 0.2f) : (vi < 0.75f && fabs_(uu / 0.62f) < 0.447f * (1.0f - (vi + 0.15f) / 0.9f));
        return inner ? 3 : 1;
    }
    case EMBLEM_WAVE: {
        if (r > 0.72f) return 0;
        for (int k = 0; k < 4; ++k) {
            float base = -0.48f + 0.26f * (float)k + 0.09f * fsin(u * 6.5f + (float)k);
            float d = v - base;
            if (d > 0 && d < 0.12f) return (k & 1) ? 3 : 1;
        }
        return 0;
    }
    case EMBLEM_PEAK: {
        static const float big[] = {-0.62f, -0.45f, 0.68f, -0.45f, 0.08f, 0.58f};
        static const float sm[] = {-0.72f, -0.45f, 0.05f, -0.45f, -0.36f, 0.2f};
        if (inPoly(u, v, big, 3)) return v > 0.22f ? 4 : 1;
        if (inPoly(u, v, sm, 3)) return v > 0.0f ? 4 : 3;
        return 0;
    }
    case EMBLEM_ANCHOR: {
        if (inRect(u, v, -0.06f, 0.06f, -0.52f, 0.45f)) return 1;
        float rt = fsqrt(dist2(u, v, 0, 0.56f));
        if (rt > 0.07f && rt < 0.15f) return 1;
        if (inRect(u, v, -0.32f, 0.32f, 0.24f, 0.33f)) return 1;
        float rb = fsqrt(dist2(u, v, 0, -0.02f));
        if (v < -0.12f && rb > 0.44f && rb < 0.54f) return 1;
        static const float fl[] = {-0.62f, -0.05f, -0.42f, -0.12f, -0.56f, -0.26f};
        static const float fr[] = {0.62f, -0.05f, 0.42f, -0.12f, 0.56f, -0.26f};
        if (inPoly(u, v, fl, 3) || inPoly(u, v, fr, 3)) return 3;
        return 0;
    }
    case EMBLEM_WINGS: {
        if (r < 0.16f) return 3;
        float s = u < 0 ? -1.0f : 1.0f;
        float au = u * s;
        if (au < 0.12f) return 0;
        float ex = (au - 0.42f) / 0.42f, ey = (v - 0.1f) / 0.32f;
        if (ex * ex + ey * ey > 1.0f) return 0;
        // scalloped feathers along the bottom
        for (int k = 0; k < 4; ++k) {
            float fx = 0.2f + 0.16f * (float)k;
            if (dist2(au, v, fx, -0.23f) < 0.009f) return 0;
        }
        return v > 0.18f ? 1 : 4;
    }
    case EMBLEM_CHEVRON: {
        if (fabs_(u) > 0.6f) return 0;
        for (int k = 0; k < 3; ++k) {
            float vk = -0.55f + 0.33f * (float)k;
            float d = v - (vk + 0.45f - 0.75f * fabs_(u));
            if (d > 0 && d < 0.17f) return (k == 1) ? 3 : 1;
        }
        return 0;
    }
    case EMBLEM_SUN: {
        if (r < 0.34f) return r < 0.2f ? 3 : 1;
        if (r > 0.42f && r < 0.74f) {
            float a = fatan2(v, u);
            float f = a * 12.0f / TWO_PI + 12.0f;
            f = f - (float)(int)f;
            if (f < 0.42f) return 1;
        }
        return 0;
    }
    case EMBLEM_HEX: {
        float h = fmax_(fabs_(u) * 0.866f + fabs_(v) * 0.5f, fabs_(v));
        if (h < 0.15f) return 4;
        if (h < 0.35f) return 3;
        if (h < 0.42f) return 0;
        if (h < 0.66f) return 1;
        return 0;
    }
    case EMBLEM_CLAW: {
        for (int k = -1; k <= 1; ++k) {
            float d = segDist(u, v, (float)k * 0.3f - 0.16f, 0.58f, (float)k * 0.3f + 0.16f, -0.58f);
            float th = 0.075f * (1.0f - fabs_(v) * 0.6f);
            if (d < th) return 1;
        }
        return 0;
    }
    case EMBLEM_MOON: {
        if (dist2(u, v, 0.36f, 0.36f) < 0.006f || (fabs_(u - 0.36f) < 0.015f && fabs_(v - 0.36f) < 0.13f) ||
            (fabs_(v - 0.36f) < 0.015f && fabs_(u - 0.36f) < 0.13f)) return 4;
        if (r < 0.62f && dist2(u, v, 0.26f, 0.14f) > 0.25f) return 1;
        return 0;
    }
    case EMBLEM_GEAR: {
        float a = fatan2(v, u);
        float f = a * 8.0f / TWO_PI + 8.0f;
        f = f - (float)(int)f;
        float outer = f < 0.5f ? 0.68f : 0.52f;
        if (r < 0.18f) return 0;
        if (r > 0.27f && r < 0.34f) return 3;
        return r < outer ? 1 : 0;
    }
    case EMBLEM_ARROW: {
        static const float head[] = {0.64f, 0.64f, 0.12f, 0.5f, 0.5f, 0.12f};
        if (inPoly(u, v, head, 3)) return 1;
        if (segDist(u, v, -0.5f, -0.5f, 0.32f, 0.32f) < 0.08f) return 1;
        static const float f1[] = {-0.5f, -0.5f, -0.62f, -0.26f, -0.42f, -0.34f};
        static const float f2[] = {-0.5f, -0.5f, -0.26f, -0.62f, -0.34f, -0.42f};
        if (inPoly(u, v, f1, 3) || inPoly(u, v, f2, 3)) return 3;
        return 0;
    }
    }
    return 0;
}

int emblemSample(int emblem, float u, float v) {
    float r = fsqrt(u * u + v * v);
    if (r > 1.0f) return 0;
    if (r > 0.9f) return 3;
    if (r > 0.84f) return 1;
    int s = shape(emblem, u * 1.12f, v * 1.12f);
    return s ? s : 2;
}

void drawEmblem2D(int team, int cx, int cy, int radius) {
    const TeamDef& d = def(team);
    uint16_t cols[5] = {0, color565(primary(team)), color565(secondary(team)), color565(accent(team)), 0xFFFF};
    for (int y = -radius; y <= radius; ++y) {
        for (int x = -radius; x <= radius; ++x) {
            int s = emblemSample(d.emblem, (float)x / radius, -(float)y / radius);
            if (s) {
                int px = cx + x, py = cy + y;
                if ((unsigned)px < (unsigned)raster::g_rt.w && (unsigned)py < (unsigned)raster::g_rt.h)
                    raster::g_rt.color[py * raster::g_rt.w + px] = cols[s];
            }
        }
    }
}

} // namespace teams
