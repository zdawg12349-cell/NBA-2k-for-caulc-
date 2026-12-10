// RetroHoops45 - arena implementation
#include "stadium.h"
#include "../gameplay/court.h"
#include "../teams/teams.h"
#include "../engine/font.h"
#include "../generated/font_data.h"
#include <stdlib.h>
#include <string.h>

using namespace m3d;
using namespace gfx;

namespace stadium {

// ------------------------------------------------------------------ state
static FloorTexture s_floor;
static uint16_t* s_texMem = 0;
static uint32_t s_texBytes = 0;

enum { MAT_RISER, MAT_SEAT_HOME, MAT_SEAT_N1, MAT_SEAT_N2, MAT_WALL, MAT_LED_A, MAT_LED_B,
       MAT_TABLE, MAT_CHAIR, MAT_WHITE, MAT_GLASS, MAT_RIM, MAT_PAD, MAT_STEEL, MAT_BLACK,
       MAT_SCREEN, MAT_LIGHT, MAT_FLOORDARK, MAT_LED_AWAY, MAT_LED_C, MAT_COUNT };
static Ramp s_ramps[MAT_COUNT];
static const Ramp* s_mats[MAX_MATS];

static const int MAX_STAND_MESHES = 24;
static Mesh s_stands[MAX_STAND_MESHES];
static int s_numStands = 0;
static Mesh s_furniture;
static Mesh s_jumbo;

// Crowd: 8 bytes per spectator (position in cm, colour index, phase)
struct Spectator { int16_t x, y, z; uint8_t col; uint8_t phase; };
static const int MAX_CROWD = 3600;
static Spectator* s_crowd = 0;
static int s_crowdN = 0;
static uint16_t s_crowdPal[16];
static uint16_t s_skinPal[4];
// sections for coarse culling of crowd groups
struct CrowdSection { uint16_t first, count; float cx, cy, cz, r; };
static int8_t s_standSide[MAX_STAND_MESHES]; // +1 near side (z > 0) stand, 0 other
static const int MAX_SECTIONS = 40;
static CrowdSection s_sections[MAX_SECTIONS];
static int s_numSections = 0;

static int s_quality = Q_MEDIUM;
static float s_excite = 0.15f;     // 0 calm .. 1 roaring
static int s_react = R_NONE;
static float s_reactT = 0;
static int s_reactSide = -1;
static int s_home = 0, s_away = 1;

static uint32_t s_rng = 12345;
static uint32_t rnd() { s_rng = s_rng * 1103515245u + 12345u; return (s_rng >> 8) & 0xFFFFFF; }
static float rndf() { return (float)rnd() / 16777216.0f; }

const FloorTexture& floorTexture() { return s_floor; }
MatTable materials() { return s_mats; }

// ------------------------------------------------------- court texture painting
static const float TEXEL = 0.05f;
static const float TX0 = -17.0f, TZ0 = -10.2f;
static const int TW = 680, TH = 408;
static uint16_t* s_L0 = 0;

static inline uint16_t pack(int r, int g, int b) {
    r = clampi(r, 0, 255); g = clampi(g, 0, 255); b = clampi(b, 0, 255);
    return (uint16_t)((((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)) & raster::SCENE_MASK);
}
static inline void unpack(uint16_t c, int* r, int* g, int* b) {
    *r = ((c >> 11) & 31) * 255 / 31; *g = ((c >> 5) & 63) * 255 / 63; *b = (c & 31) * 255 / 31;
}
static inline int tu(float x) { return (int)((x - TX0) / TEXEL); }
static inline int tv(float z) { return (int)((z - TZ0) / TEXEL); }
static inline float wx(int u) { return TX0 + ((float)u + 0.5f) * TEXEL; }
static inline float wz(int v) { return TZ0 + ((float)v + 0.5f) * TEXEL; }
static inline void put(int u, int v, uint16_t c) { if ((unsigned)u < (unsigned)TW && (unsigned)v < (unsigned)TH) s_L0[v * TW + u] = c; }

// stroke centre-line distance test in a bounding box
static void paintSeg(float ax, float az, float bx, float bz, float w, uint16_t c) {
    float mnx = fmin_(ax, bx) - w, mxx = fmax_(ax, bx) + w, mnz = fmin_(az, bz) - w, mxz = fmax_(az, bz) + w;
    float dx = bx - ax, dz = bz - az, l2 = dx * dx + dz * dz;
    for (int v = tv(mnz); v <= tv(mxz); ++v)
        for (int u = tu(mnx); u <= tu(mxx); ++u) {
            float px = wx(u), pz = wz(v);
            float t = l2 > 0 ? ((px - ax) * dx + (pz - az) * dz) / l2 : 0;
            t = clampf(t, 0, 1);
            float qx = ax + dx * t - px, qz = az + dz * t - pz;
            if (qx * qx + qz * qz <= w * w * 0.25f) put(u, v, c);
        }
}
// arc: ring of radius r, angles a0..a1 (radians, atan2(z,x)); dash = 0 solid else dash count
static void paintArc(float cx, float cz, float r, float a0, float a1, float w, uint16_t c, int dashes) {
    float R = r + w;
    for (int v = tv(cz - R); v <= tv(cz + R); ++v)
        for (int u = tu(cx - R); u <= tu(cx + R); ++u) {
            float px = wx(u) - cx, pz = wz(v) - cz;
            float d = fsqrt(px * px + pz * pz);
            if (fabs_(d - r) > w * 0.5f) continue;
            float a = fatan2(pz, px);
            float aa = a;
            while (aa < a0) aa += TWO_PI;
            if (aa > a1) continue;
            if (dashes) {
                float f = (aa - a0) / (a1 - a0) * (float)dashes;
                if ((f - (float)(int)f) > 0.55f) continue;
            }
            put(u, v, c);
        }
}
// text painted with the 5x7 font; 'along' = reading direction, 'up' = glyph up
static void paintText(float x, float z, const char* s, float px, float alx, float alz, float upx, float upz, uint16_t c, bool centered) {
    int n = (int)strlen(s);
    if (centered) { float half = (float)n * 6 * px * 0.5f; x -= alx * half; z -= alz * half; }
    for (int i = 0; i < n; ++i) {
        unsigned char ch = (unsigned char)s[i];
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        int gi = (ch >= 32 && ch < 96) ? ch - 32 : 0;
        const uint8_t* g = FONT_SMALL[gi];
        for (int row = 0; row < 7; ++row)
            for (int col = 0; col < 5; ++col) {
                if (!(g[row] & (0x10 >> col))) continue;
                float ox = ((float)(i * 6 + col)) * px, oy = (float)(6 - row) * px;
                float cx = x + alx * ox + upx * oy, cz = z + alz * ox + upz * oy;
                // fill one font pixel (px x px metres)
                int steps = (int)(px / TEXEL) + 1;
                for (int a = 0; a < steps; ++a)
                    for (int b = 0; b < steps; ++b) {
                        float fx = cx + alx * (a * TEXEL) + upx * (b * TEXEL);
                        float fz = cz + alz * (a * TEXEL) + upz * (b * TEXEL);
                        put(tu(fx), tv(fz), c);
                    }
            }
    }
}

static void buildCourtTexture(int home, int away) {
    const TeamDef& td = teams::def(home);
    teams::RGB P = teams::primary(home), S = teams::secondary(home), A = teams::accent(home);
    // wood base colours by stain
    int wr, wg, wb;
    if (td.wood == 0) { wr = 226; wg = 184; wb = 128; }
    else if (td.wood == 1) { wr = 206; wg = 150; wb = 88; }
    else { wr = 168; wg = 108; wb = 62; }
    // planks: run along x, 0.15 m (3 texels) wide, staggered joints
    s_rng = 777u + (uint32_t)home * 31u;
    for (int v = 0; v < TH; ++v) {
        int plank = v / 3;
        uint32_t seed = (uint32_t)plank * 2654435761u;
        int seg = 0, segLen = 0, tint = 0;
        int startOff = (int)(seed >> 20) % 50;
        for (int u = 0; u < TW; ++u) {
            if (u == 0 || u - seg >= segLen) {
                seg = u;
                seed = seed * 1664525u + 1013904223u;
                segLen = 30 + (int)((seed >> 16) % 50) + (u == 0 ? -startOff : 0);
                if (segLen < 8) segLen = 8;
                tint = (int)((seed >> 8) % 23) - 11;
            }
            int grain = ((u * 7 + plank * 13) % 11 == 0) ? -6 : 0;
            int edge = (v % 3 == 0) ? -10 : 0;
            int joint = (u == seg) ? -14 : 0;
            int t = tint + grain + edge + joint;
            s_L0[v * TW + u] = pack(wr + t, wg + t * 3 / 4, wb + t / 2);
        }
    }
    // apron (out of bounds band) in team secondary, outer floor dark
    uint16_t apron = pack(S.r * 3 / 4 + 20, S.g * 3 / 4 + 20, S.b * 3 / 4 + 20);
    uint16_t outer = pack(34, 34, 40);
    for (int v = 0; v < TH; ++v)
        for (int u = 0; u < TW; ++u) {
            float x = wx(u), z = wz(v);
            bool inCourt = fabs_(x) < court::HALF_LEN && fabs_(z) < court::HALF_WID;
            if (inCourt) continue;
            bool inApron = fabs_(x) < court::HALF_LEN + 1.9f && fabs_(z) < court::HALF_WID + 1.8f;
            if (inApron) {
                // stained apron keeps a hint of the wood grain
                int r, g, b; unpack(s_L0[v * TW + u], &r, &g, &b);
                int ar, ag, ab; unpack(apron, &ar, &ag, &ab);
                s_L0[v * TW + u] = pack((ar * 3 + r) / 4, (ag * 3 + g) / 4, (ab * 3 + b) / 4);
            } else {
                s_L0[v * TW + u] = outer;
            }
        }
    // painted lanes (team primary, blended into the wood)
    for (int side = 0; side < 2; ++side) {
        float sg = side ? 1.0f : -1.0f;
        float x0 = sg > 0 ? court::FT_LINE : -court::HALF_LEN, x1 = sg > 0 ? court::HALF_LEN : -court::FT_LINE;
        for (int v = tv(-court::LANE_HALF); v <= tv(court::LANE_HALF); ++v)
            for (int u = tu(x0); u <= tu(x1); ++u) {
                int r, g, b; unpack(s_L0[v * TW + u], &r, &g, &b);
                put(u, v, pack((P.r * 11 + r * 9) / 20, (P.g * 11 + g * 9) / 20, (P.b * 11 + b * 9) / 20));
            }
    }
    // centre-court logo inside the centre circle
    {
        uint16_t cols[5] = {0, pack(P.r, P.g, P.b), pack(S.r, S.g, S.b), pack(A.r, A.g, A.b), pack(245, 245, 240)};
        float R = 1.72f;
        for (int v = tv(-R); v <= tv(R); ++v)
            for (int u = tu(-R); u <= tu(R); ++u) {
                float x = wx(u), z = wz(v);
                // emblem "up" points away from the broadcast camera (-z)
                int sidx = teams::emblemSample(td.emblem, x / R, -z / R);
                if (sidx) put(u, v, cols[sidx]);
            }
    }
    // ---- court lines (10 cm, white)
    uint16_t L = pack(250, 250, 246);
    const float W = 0.10f;
    float hl = court::HALF_LEN, hw = court::HALF_WID;
    paintSeg(-hl, -hw, hl, -hw, W, L); paintSeg(-hl, hw, hl, hw, W, L);
    paintSeg(-hl, -hw, -hl, hw, W, L); paintSeg(hl, -hw, hl, hw, W, L);
    paintSeg(0, -hw, 0, hw, W, L);
    paintArc(0, 0, court::CENTER_R, -PI, PI, W, L, 0);
    paintArc(0, 0, court::CENTER_R_IN, -PI, PI, W, L, 0);
    for (int side = 0; side < 2; ++side) {
        float sg = side ? 1.0f : -1.0f;
        float bx = sg * court::BASKET_X;
        float ft = sg * court::FT_LINE;
        // lane outline
        paintSeg(ft, -court::LANE_HALF, ft, court::LANE_HALF, W, L);
        paintSeg(ft, -court::LANE_HALF, sg * hl, -court::LANE_HALF, W, L);
        paintSeg(ft, court::LANE_HALF, sg * hl, court::LANE_HALF, W, L);
        // FT circle: solid half toward centre court, dashed inside the lane
        if (side) { paintArc(ft, 0, court::FT_R, PI * 0.5f, PI * 1.5f, W, L, 0); paintArc(ft, 0, court::FT_R, -PI * 0.5f, PI * 0.5f, W, L, 7); }
        else { paintArc(ft, 0, court::FT_R, -PI * 0.5f, PI * 0.5f, W, L, 0); paintArc(ft, 0, court::FT_R, PI * 0.5f, PI * 1.5f, W, L, 7); }
        // three point line: corners + arc
        float cr = 2.72f;
        paintSeg(sg * hl, -court::THREE_CORNER, bx - sg * cr, -court::THREE_CORNER, W, L);
        paintSeg(sg * hl, court::THREE_CORNER, bx - sg * cr, court::THREE_CORNER, W, L);
        float ae = fatan2(court::THREE_CORNER, -cr); // angle where arc meets corner line
        if (side) paintArc(bx, 0, court::THREE_R, ae, TWO_PI - ae, W, L, 0);
        else paintArc(bx, 0, court::THREE_R, -(PI - ae), PI - ae, W, L, 0);
        // restricted area arc
        if (side) paintArc(bx, 0, court::RESTRICTED_R, PI * 0.5f, PI * 1.5f, W, L, 0);
        else paintArc(bx, 0, court::RESTRICTED_R, -PI * 0.5f, PI * 0.5f, W, L, 0);
        // lane hash marks
        for (int k = 0; k < 4; ++k) {
            float hx = sg * (hl - 2.13f - 0.91f * (float)k);
            paintSeg(hx, -court::LANE_HALF - 0.15f, hx, -court::LANE_HALF, W, L);
            paintSeg(hx, court::LANE_HALF, hx, court::LANE_HALF + 0.15f, W, L);
        }
        // coach box / 28 ft marks on sidelines
        float cb = sg * (hl - 8.53f);
        paintSeg(cb, -hw, cb, -hw + 0.9f, W, L);
        paintSeg(cb, hw - 0.9f, cb, hw, W, L);
        // baseline apron text (reads from the court)
        paintText(sg * (hl + 0.75f), 0, "RETRO HOOPS 45", 0.11f, 0, sg > 0 ? 1.0f : -1.0f, sg, 0, pack(A.r, A.g, A.b), true);
    }
    // far sideline apron text: team city + name (reads from the broadcast camera)
    char buf[48];
    strcpy(buf, teams::city(home)); strcat(buf, " "); strcat(buf, teams::name(home));
    paintText(0, -hw - 1.45f, buf, 0.16f, 1.0f, 0, 0, -1.0f, pack(A.r, A.g, A.b), true);
    paintText(0, hw + 0.45f, teams::name(home), 0.16f, 1.0f, 0, 0, -1.0f, pack(A.r, A.g, A.b), true);
    (void)away;
    // ---- baked arena lighting: bright centre, soft falloff, faint light pools
    for (int v = 0; v < TH; ++v)
        for (int u = 0; u < TW; ++u) {
            float x = wx(u) / 17.0f, z = wz(v) / 10.2f;
            float k = 1.12f - 0.30f * (x * x * 0.7f + z * z * 0.6f);
            float px = fabs_(wx(u)) - 7.0f, pz = wz(v);
            k += 0.05f * (1.0f - clampf((px * px + pz * pz) / 30.0f, 0, 1));
            int r, g, b; unpack(s_L0[v * TW + u], &r, &g, &b);
            s_L0[v * TW + u] = pack((int)(r * k), (int)(g * k), (int)(b * k));
        }
}

static void buildMips() {
    for (int L = 1; L < 3; ++L) {
        uint16_t* src = s_floor.level[L - 1];
        uint16_t* dst = s_floor.level[L];
        int sw = s_floor.w[L - 1], dw = s_floor.w[L], dh = s_floor.h[L];
        for (int y = 0; y < dh; ++y)
            for (int x = 0; x < dw; ++x) {
                int r = 0, g = 0, b = 0;
                for (int k = 0; k < 4; ++k) {
                    uint16_t c = src[(y * 2 + (k >> 1)) * sw + x * 2 + (k & 1)];
                    r += (c >> 11) & 31; g += (c >> 5) & 63; b += c & 31;
                }
                dst[y * dw + x] = (uint16_t)((((r >> 2) << 11) | ((g >> 2) << 5) | (b >> 2)) & raster::SCENE_MASK);
            }
    }
}

// ----------------------------------------------------------------- stands
// A straight stand: rows rise away from the court. 'o' = front-left corner at
// floor level, 'along' = direction along the rows, 'back' = away from court.
static void addCrowdRow(const Vec3& a, const Vec3& b, float seatY, int colourBias) {
    Vec3 d = b - a;
    float len = d.len();
    int seats = (int)(len / 0.56f);
    for (int i = 0; i < seats && s_crowdN < MAX_CROWD; ++i) {
        if (rndf() > 0.86f) continue; // empty seat
        float t = ((float)i + 0.5f + (rndf() - 0.5f) * 0.25f) / (float)seats;
        Vec3 p = a + d * t;
        Spectator& s = s_crowd[s_crowdN++];
        s.x = (int16_t)(p.x * 100); s.y = (int16_t)(seatY * 100); s.z = (int16_t)(p.z * 100);
        float r = rndf();
        int col;
        if (r < 0.42f) col = 0 + (int)(rndf() * 3);          // home colours 0..2
        else if (r < 0.49f + colourBias * 0.1f) col = 3 + (int)(rndf() * 2); // away 3..4
        else col = 5 + (int)(rndf() * 11);                    // neutrals 5..15
        s.col = (uint8_t)(col | ((rnd() & 3) << 4));          // skin tone in high bits
        s.phase = (uint8_t)(rnd() & 255);
    }
}

static void buildStand(MeshBuilder& mb, const Vec3& o, const Vec3& along, const Vec3& back, float length,
                       int tiers, float depth, float rise, float startH, int seatMat, bool crowd) {
    mb.begin();
    Vec3 front = o;
    float h = startH;
    int firstCrowd = s_crowdN;
    // front wall (riser 0)
    for (int t = 0; t < tiers; ++t) {
        Vec3 p0 = front, p1 = front + along * length;
        Vec3 up(0, 1, 0);
        float riseH = (t == 0) ? h : rise;
        float baseY = (t == 0) ? 0.0f : h - rise;
        // riser (faces the court = -back)
        int a = mb.vert(Vec3(p0.x, baseY, p0.z)), b = mb.vert(Vec3(p1.x, baseY, p1.z));
        int c = mb.vert(Vec3(p1.x, baseY + riseH, p1.z)), d = mb.vert(Vec3(p0.x, baseY + riseH, p0.z));
        // winding: CCW seen from the court side
        Vec3 nTest = (Vec3(p1.x, baseY, p1.z) - Vec3(p0.x, baseY, p0.z)).cross(up);
        bool flip = nTest.dot(back) > 0;
        if (flip) mb.quad(a, d, c, b, (t == 0) ? MAT_WALL : MAT_RISER);
        else mb.quad(a, b, c, d, (t == 0) ? MAT_WALL : MAT_RISER);
        // tread
        Vec3 q0 = p0 + back * depth, q1 = p1 + back * depth;
        int e = mb.vert(Vec3(p0.x, h, p0.z)), f = mb.vert(Vec3(p1.x, h, p1.z));
        int g = mb.vert(Vec3(q1.x, h, q1.z)), k = mb.vert(Vec3(q0.x, h, q0.z));
        int mat = (t % 2) ? seatMat : MAT_SEAT_N1;
        Vec3 n2 = (Vec3(p1.x, h, p1.z) - Vec3(p0.x, h, p0.z)).cross(back);
        if (n2.y < 0) mb.quad(e, f, g, k, mat); else mb.quad(e, k, g, f, mat);
        if (crowd) {
            // two rows of spectators per tread
            for (int r = 0; r < 2; ++r) {
                float off = depth * (0.3f + 0.4f * (float)r);
                Vec3 ra = p0 + back * off + along * 0.3f, rb = p1 + back * off - along * 0.3f;
                addCrowdRow(ra, rb, h, 0);
            }
        }
        front = front + back * depth;
        h += rise;
    }
    // back wall
    {
        Vec3 p0 = front, p1 = front + along * length;
        int a = mb.vert(Vec3(p0.x, h - rise, p0.z)), b = mb.vert(Vec3(p1.x, h - rise, p1.z));
        int c = mb.vert(Vec3(p1.x, h + 2.5f, p1.z)), d = mb.vert(Vec3(p0.x, h + 2.5f, p0.z));
        Vec3 nTest = (Vec3(p1.x, 0, p1.z) - Vec3(p0.x, 0, p0.z)).cross(Vec3(0, 1, 0));
        if (nTest.dot(back) > 0) mb.quad(a, d, c, b, MAT_WALL); else mb.quad(a, b, c, d, MAT_WALL);
    }
    if (s_numStands < MAX_STAND_MESHES) { s_standSide[s_numStands] = (o.z > 10.0f && back.z > 0.5f) ? 1 : 0; s_stands[s_numStands++] = mb.build(); }
    // crowd section bounds
    if (crowd && s_crowdN > firstCrowd && s_numSections < MAX_SECTIONS) {
        CrowdSection& cs = s_sections[s_numSections++];
        cs.first = (uint16_t)firstCrowd; cs.count = (uint16_t)(s_crowdN - firstCrowd);
        Vec3 c = o + along * (length * 0.5f) + back * (depth * tiers * 0.5f);
        cs.cx = c.x; cs.cz = c.z; cs.cy = startH + rise * tiers * 0.5f;
        cs.r = fsqrt(length * length * 0.25f + (depth * tiers) * (depth * tiers) * 0.25f + (rise * tiers) * (rise * tiers) * 0.25f) + 1.0f;
    }
}

static void buildArena(int home) {
    MeshBuilder* mb = (MeshBuilder*)malloc(sizeof(MeshBuilder));
    if (!mb) return;
    s_numStands = 0; s_numSections = 0; s_crowdN = 0;
    s_rng = 4242u + (uint32_t)home;
    bool crowd = true;
    const float fz = 10.2f, fx = 17.0f;
    int tiersLow = s_quality == Q_LOW ? 5 : 7;
    // Far side (z < -fz) lower + upper bowl, split into sections for culling
    for (int s = 0; s < 6; ++s) {
        float x0 = -27.0f + 9.0f * (float)s;
        buildStand(*mb, Vec3(x0, 0, -fz), Vec3(1, 0, 0), Vec3(0, 0, -1), 9.0f, tiersLow, 1.5f, 0.85f, 1.1f,
                   (s % 2) ? MAT_SEAT_HOME : MAT_SEAT_N2, crowd);
        buildStand(*mb, Vec3(x0, 0, -fz - 1.5f * tiersLow - 2.0f), Vec3(1, 0, 0), Vec3(0, 0, -1), 9.0f, 5, 1.6f, 1.1f,
                   1.1f + 0.85f * tiersLow + 1.8f, MAT_SEAT_HOME, crowd && s_quality != Q_LOW);
    }
    // Near side (behind the broadcast camera; seen by other cameras)
    for (int s = 0; s < 6; ++s) {
        float x0 = 27.0f - 9.0f * (float)s;
        buildStand(*mb, Vec3(x0, 0, fz), Vec3(-1, 0, 0), Vec3(0, 0, 1), 9.0f, tiersLow, 1.5f, 0.85f, 1.1f,
                   (s % 2) ? MAT_SEAT_HOME : MAT_SEAT_N2, crowd && s_quality == Q_HIGH);
    }
    // Ends (|x| > fx)
    for (int side = 0; side < 2; ++side) {
        float sg = side ? 1.0f : -1.0f;
        for (int s = 0; s < 2; ++s) {
            float z0 = side ? (-fz + 10.2f * (float)s) : (fz - 10.2f * (float)s);
            Vec3 along = side ? Vec3(0, 0, 1) : Vec3(0, 0, -1);
            buildStand(*mb, Vec3(sg * fx, 0, z0), along, Vec3(sg, 0, 0), 10.2f, tiersLow, 1.5f, 0.85f, 1.1f,
                       s ? MAT_SEAT_HOME : MAT_SEAT_N2, crowd);
            buildStand(*mb, Vec3(sg * (fx + 1.5f * tiersLow + 2.0f), 0, z0), along, Vec3(sg, 0, 0), 10.2f, 5, 1.6f, 1.1f,
                       1.1f + 0.85f * tiersLow + 1.8f, MAT_SEAT_HOME, crowd && s_quality != Q_LOW);
        }
    }

    // Courtside furniture: scorer's table, benches, LED boards
    mb->begin();
    {
        int ledFront[6] = {MAT_TABLE, MAT_TABLE, MAT_TABLE, MAT_TABLE, MAT_TABLE, MAT_LED_A};
        mb->box(Vec3(-3.0f, 0, -9.95f), Vec3(3.0f, 0.82f, -9.25f), MAT_TABLE, 0, ledFront);
        for (int s = 0; s < 2; ++s) {
            float sg = s ? 1.0f : -1.0f;
            // bench + chair backs
            mb->box(Vec3(sg * 4.2f, 0, -9.9f), Vec3(sg * 12.0f, 0.45f, -9.4f), MAT_CHAIR);
            if (s) mb->box(Vec3(4.2f, 0.45f, -9.95f), Vec3(12.0f, 0.95f, -9.85f), MAT_CHAIR);
            else mb->box(Vec3(-12.0f, 0.45f, -9.95f), Vec3(-4.2f, 0.95f, -9.85f), MAT_CHAIR);
            // baseline LED boards behind the hoops
            int f6[6] = {MAT_BLACK, MAT_BLACK, MAT_BLACK, MAT_BLACK, MAT_BLACK, MAT_BLACK};
            f6[s ? 0 : 1] = (s ? MAT_LED_B : MAT_LED_A);
            mb->box(Vec3(sg > 0 ? 16.3f : -16.6f, 0, -6.5f), Vec3(sg > 0 ? 16.6f : -16.3f, 0.9f, 6.5f), MAT_BLACK, 0, f6);
        }
        // LED ribbon along the far stands' front wall
        int rib[6] = {-1, -1, -1, -1, -1, MAT_LED_C};
        mb->box(Vec3(-26.9f, 0.2f, -10.22f), Vec3(26.9f, 0.95f, -10.2f), MAT_LED_C, F_EMISSIVE, rib);
    }
    s_furniture = mb->build();
    for (int i = 0; i < s_furniture.nf; ++i) {
        int m = s_furniture.f[i].mat;
        if (m == MAT_LED_A || m == MAT_LED_B || m == MAT_LED_C) s_furniture.f[i].flags |= F_EMISSIVE;
    }

    // Centre-hung scoreboard + light rigs
    mb->begin();
    {
        int scr[6] = {MAT_SCREEN, MAT_SCREEN, MAT_BLACK, MAT_BLACK, MAT_SCREEN, MAT_SCREEN};
        mb->box(Vec3(-3.0f, 14.0f, -2.2f), Vec3(3.0f, 17.0f, 2.2f), MAT_SCREEN, 0, scr);
        int ring[6] = {MAT_LED_A, MAT_LED_A, MAT_BLACK, MAT_BLACK, MAT_LED_A, MAT_LED_A};
        mb->box(Vec3(-3.1f, 13.4f, -2.3f), Vec3(3.1f, 13.9f, 2.3f), MAT_LED_A, 0, ring);
        mb->box(Vec3(-0.1f, 17.0f, -0.1f), Vec3(0.1f, 24.0f, 0.1f), MAT_STEEL);
        // light fixtures over the court
        for (int i = -2; i <= 2; ++i)
            for (int j = -1; j <= 1; j += 2) {
                Vec3 c((float)i * 6.0f, 21.5f, (float)j * 6.0f);
                mb->box(c - Vec3(0.6f, 0.25f, 0.6f), c + Vec3(0.6f, 0.25f, 0.6f), MAT_LIGHT);
            }
    }
    s_jumbo = mb->build();
    for (int i = 0; i < s_jumbo.nf; ++i) {
        int m = s_jumbo.f[i].mat;
        if (m == MAT_SCREEN || m == MAT_LED_A || m == MAT_LIGHT) s_jumbo.f[i].flags |= F_EMISSIVE;
    }
    free(mb);
}

static void buildMaterials(int home, int away) {
    teams::RGB P = teams::primary(home), S = teams::secondary(home), A = teams::accent(home);
    teams::RGB AP = teams::primary(away);
    s_ramps[MAT_RISER] = makeRamp(52, 52, 60);
    s_ramps[MAT_SEAT_HOME] = makeRamp(P.r * 3 / 5 + 20, P.g * 3 / 5 + 20, P.b * 3 / 5 + 20);
    s_ramps[MAT_SEAT_N1] = makeRamp(70, 64, 72);
    s_ramps[MAT_SEAT_N2] = makeRamp(S.r / 2 + 40, S.g / 2 + 40, S.b / 2 + 40);
    s_ramps[MAT_WALL] = makeRamp(40, 40, 48);
    s_ramps[MAT_LED_A] = makeRampFlat(P.r, P.g, P.b);
    s_ramps[MAT_LED_B] = makeRampFlat(A.r, A.g, A.b);
    s_ramps[MAT_LED_C] = makeRampFlat((P.r + S.r) / 2 + 30, (P.g + S.g) / 2 + 30, (P.b + S.b) / 2 + 30);
    s_ramps[MAT_TABLE] = makeRamp(36, 36, 44);
    s_ramps[MAT_CHAIR] = makeRamp(P.r * 3 / 4, P.g * 3 / 4, P.b * 3 / 4);
    s_ramps[MAT_WHITE] = makeRamp(235, 235, 232);
    s_ramps[MAT_GLASS] = makeRampFlat(170, 205, 225);
    s_ramps[MAT_RIM] = makeRamp(240, 96, 20);
    s_ramps[MAT_PAD] = makeRamp(P.r, P.g, P.b);
    s_ramps[MAT_STEEL] = makeRamp(120, 124, 132);
    s_ramps[MAT_BLACK] = makeRamp(22, 22, 26);
    s_ramps[MAT_SCREEN] = makeRampFlat(30, 50, 90);
    s_ramps[MAT_LIGHT] = makeRampFlat(255, 245, 210);
    s_ramps[MAT_FLOORDARK] = makeRamp(30, 30, 34);
    s_ramps[MAT_LED_AWAY] = makeRampFlat(AP.r, AP.g, AP.b);
    for (int i = 0; i < MAX_MATS; ++i) s_mats[i] = i < MAT_COUNT ? &s_ramps[i] : &s_ramps[MAT_WHITE];
    // crowd palette: 0-2 home, 3-4 away, 5-15 neutral shirts
    teams::RGB AS = teams::secondary(away);
    s_crowdPal[0] = pack(P.r, P.g, P.b); s_crowdPal[1] = pack(S.r, S.g, S.b); s_crowdPal[2] = pack(A.r, A.g, A.b);
    s_crowdPal[3] = pack(AP.r, AP.g, AP.b); s_crowdPal[4] = pack(AS.r, AS.g, AS.b);
    static const uint8_t neutrals[11][3] = {{230, 230, 230}, {40, 40, 45}, {70, 90, 150}, {150, 40, 40}, {60, 120, 70},
                                            {200, 180, 60}, {110, 70, 140}, {180, 110, 60}, {90, 90, 95}, {220, 120, 150}, {60, 150, 170}};
    for (int i = 0; i < 11; ++i) s_crowdPal[5 + i] = pack(neutrals[i][0], neutrals[i][1], neutrals[i][2]);
    s_skinPal[0] = pack(240, 200, 165); s_skinPal[1] = pack(200, 150, 110);
    s_skinPal[2] = pack(150, 100, 70); s_skinPal[3] = pack(100, 66, 45);
}

bool build(int homeTeam, int awayTeam, int quality) {
    release();
    s_home = homeTeam; s_away = awayTeam; s_quality = quality;
    // floor texture (3 mip levels, RGB565)
    s_floor.w[0] = TW; s_floor.h[0] = TH;
    s_floor.w[1] = TW / 2; s_floor.h[1] = TH / 2;
    s_floor.w[2] = TW / 4; s_floor.h[2] = TH / 4;
    uint32_t texels = (uint32_t)(TW * TH + (TW / 2) * (TH / 2) + (TW / 4) * (TH / 4));
    s_texBytes = texels * 2;
    s_texMem = (uint16_t*)malloc(s_texBytes);
    if (!s_texMem) return false;
    s_floor.level[0] = s_texMem;
    s_floor.level[1] = s_texMem + TW * TH;
    s_floor.level[2] = s_floor.level[1] + (TW / 2) * (TH / 2);
    s_floor.x0 = TX0; s_floor.z0 = TZ0; s_floor.texel = TEXEL;
    s_L0 = s_floor.level[0];
    buildMaterials(homeTeam, awayTeam);
    buildCourtTexture(homeTeam, awayTeam);
    buildMips();
    if (!s_crowd) s_crowd = (Spectator*)malloc(sizeof(Spectator) * MAX_CROWD);
    if (!s_crowd) return false;
    // meshes are allocated from the renderer arena once; rebuilding for another
    // team only changes materials/texture, so geometry is created on first build
    static bool geometryBuilt = false;
    static int builtQuality = -1;
    if (!geometryBuilt || builtQuality != quality) {
        buildArena(homeTeam);
        geometryBuilt = true;
        builtQuality = quality;
    } else {
        // re-colour the crowd for the new home team (positions unchanged)
        s_rng = 999u + (uint32_t)homeTeam;
        for (int i = 0; i < s_crowdN; ++i) {
            float r = rndf();
            int col = r < 0.42f ? (int)(rndf() * 3) : (r < 0.52f ? 3 + (int)(rndf() * 2) : 5 + (int)(rndf() * 11));
            s_crowd[i].col = (uint8_t)((s_crowd[i].col & 0x30) | col);
        }
    }
    s_excite = 0.2f;
    return true;
}

void release() {
    if (s_texMem) { free(s_texMem); s_texMem = 0; }
}

// ---------------------------------------------------------------- render
void renderFloor() { drawFloor(s_floor); }

// The broadcast camera sits up in the near-side stands: geometry on its own
// side would only block the view, so it is skipped while the camera is there.
static bool cameraInNearStands() { return camera().eye.z > 11.0f; }

void renderStatic() {
    bool skipNear = cameraInNearStands();
    for (int i = 0; i < s_numStands; ++i) {
        if (skipNear && s_standSide[i]) continue;
        drawMesh(s_stands[i], Mat34::identity(), s_mats);
    }
    drawMesh(s_furniture, Mat34::identity(), s_mats);
    drawMesh(s_jumbo, Mat34::identity(), s_mats);
}

void renderCrowd(float time) {
    const Camera& cam = camera();
    FxMat v = toFx(cam.view);
    const int W = raster::g_rt.w, H = raster::g_rt.h;
    const float focal = cam.focal;
    int32_t f16 = (int32_t)(focal * 16.0f);
    int32_t cx16 = (int32_t)(cam.cx * 16.0f), cy16 = (int32_t)(cam.cy * 16.0f);
    // animation state
    float wave = time * 9.0f;
    bool standing = (s_react == R_DUNK || s_react == R_BIGSHOT) && s_reactT > 0;
    float bounceAmp = 0.03f + s_excite * 0.10f;
    int step = (s_quality == Q_LOW) ? 2 : 1;
    bool skipNear = cameraInNearStands();
    for (int si = 0; si < s_numSections; ++si) {
        const CrowdSection& cs = s_sections[si];
        if (skipNear && cs.cz > 10.5f) continue;
        if (!cam.sphereVisible(Vec3(cs.cx, cs.cy, cs.cz), cs.r)) continue;
        int end = cs.first + cs.count;
        for (int i = cs.first; i < end; i += step) {
            const Spectator& s = s_crowd[i];
            // integer transform (cm -> Q10 approx: *1024/100 ~ *10.24)
            int32_t px = (s.x * 1311) >> 7, py = (s.y * 1311) >> 7, pz = (s.z * 1311) >> 7; // cm -> Q10 metres (x10.24)
            int32_t z = (int32_t)(((int64_t)v.r[2][0] * px + (int64_t)v.r[2][1] * py + (int64_t)v.r[2][2] * pz) >> 16) + v.t[2];
            if (z < 1024) continue; // nearer than 1 m: skip
            int32_t x = (int32_t)(((int64_t)v.r[0][0] * px + (int64_t)v.r[0][1] * py + (int64_t)v.r[0][2] * pz) >> 16) + v.t[0];
            int32_t y = (int32_t)(((int64_t)v.r[1][0] * px + (int64_t)v.r[1][1] * py + (int64_t)v.r[1][2] * pz) >> 16) + v.t[1];
            uint32_t inv = (1u << 30) / (uint32_t)z;
            int32_t sx = (cx16 + (int32_t)(((int64_t)(x * f16) * inv) >> 30)) >> 4;
            int32_t sy = (cy16 - (int32_t)(((int64_t)(y * f16) * inv) >> 30)) >> 4;
            if (sx < -8 || sx > W + 8 || sy < -8 || sy > H + 30) continue;
            // pixels per metre * 16
            int32_t ppm16 = (int32_t)(((int64_t)f16 * inv) >> 20); // focal*16*1024/z_q10 /1024... => px/m *16
            uint16_t depth = (uint16_t)((inv >> 6) > 65000 ? 65000 : (inv >> 6)); // 65535*0.25/z
            int col = s.col & 15;
            uint16_t shirt = s_crowdPal[col];
            uint16_t skin = s_skinPal[(s.col >> 4) & 3];
            // animation: phase-shifted bounce, arms up when cheering
            float ph = (float)s.phase * (TWO_PI / 256.0f);
            float bob = fsin(wave + ph) * bounceAmp;
            bool cheering = s_react != R_NONE && s_reactT > 0 && ((s.phase & 3) != 0 || standing);
            bool partisan = (s_reactSide < 0) || (s_reactSide == 0 ? col <= 2 || col >= 5 : (col == 3 || col == 4));
            float lift = (standing && partisan) ? 0.35f : 0.0f;
            int dy = (int)((bob + lift) * (float)ppm16 / 16.0f);
            int hs = ppm16 / 16; // pixels per metre
            if (hs < 3) {
                // tiny: 1x2 shirt + 1 px head
                int yy = sy - dy;
                raster::rectDepth(sx, yy - 1, sx + 1, yy + 1, depth, shirt);
                raster::rectDepth(sx, yy - 2, sx + 1, yy - 1, depth, skin);
                if (cheering && partisan && ((int)(wave * 0.5f + ph) & 1)) raster::rectDepth(sx, yy - 3, sx + 1, yy - 2, depth, skin);
                continue;
            }
            int bw = (hs * 42) >> 7;   // ~0.33 m wide torso
            if (bw < 2) bw = 2;
            int bh = (hs * 5) >> 3;    // ~0.62 m seated torso
            int hw = (hs * 22) >> 7;   // head
            if (hw < 1) hw = 1;
            int yy = sy - dy;
            raster::rectDepth(sx - bw / 2, yy - bh, sx - bw / 2 + bw, yy, depth, shirt);
            raster::rectDepth(sx - hw / 2, yy - bh - hw - 1, sx - hw / 2 + hw + 1, yy - bh, depth, skin);
            if (cheering && partisan && s_quality != Q_LOW) {
                int armH = hw + 2;
                int flap = ((int)(wave + ph * 2.0f) & 1) ? 1 : 0;
                raster::rectDepth(sx - bw / 2 - 1, yy - bh - armH - flap, sx - bw / 2, yy - bh + 1, depth, skin);
                raster::rectDepth(sx + bw - bw / 2, yy - bh - armH - (1 - flap), sx + bw - bw / 2 + 1, yy - bh + 1, depth, skin);
            }
        }
    }
}

void crowdReact(int type, int side) {
    s_react = type;
    s_reactSide = side;
    s_reactT = (type == R_DUNK || type == R_BIGSHOT) ? 3.0f : (type == R_CLAP ? 1.5f : 2.2f);
    float boost = type == R_DUNK ? 0.6f : type == R_BIGSHOT ? 0.8f : type == R_CHEER ? 0.35f : 0.15f;
    s_excite = clampf(s_excite + boost, 0, 1);
}

void update(float dt) {
    if (s_reactT > 0) { s_reactT -= dt; if (s_reactT <= 0) s_react = R_NONE; }
    s_excite = approach(s_excite, 0.18f, dt * 0.05f);
}

float excitement() { return s_excite; }
uint32_t crowdMemoryBytes() {
    return (uint32_t)(sizeof(Spectator) * MAX_CROWD + sizeof(s_sections) + sizeof(s_crowdPal) + sizeof(s_skinPal));
}
uint32_t crowdCount() { return (uint32_t)s_crowdN; }
uint32_t textureMemoryBytes() { return s_texBytes; }

} // namespace stadium
