// RetroHoops45 - character mesh construction and drawing
#include "player_model.h"
#include <stdlib.h>

using namespace m3d;
using namespace gfx;
using namespace anim;

namespace pmodel {

// Superelliptic prism between y0 (w0 x d0) and y1 (w1 x d1), centred on (cx, cz).
// power < 1 gives a boxier cross-section; offset rotates the profile so that
// a flat facet faces +z. matAlt/altEvery stripe facets (braids, etc).
static void prism(MeshBuilder& mb, float cx, float cz, float y0, float y1, float w0, float d0, float w1, float d1,
                  int sides, int mat, float power = 1.0f, bool capTop = true, bool capBot = true,
                  int capMat = -1, int matAlt = -1, int altEvery = 0) {
    int first = mb.vertexCount();
    float off = PI / (float)sides; // facet centred on +z and +x
    for (int i = 0; i < sides; ++i) {
        float a = TWO_PI * (float)i / (float)sides + off;
        float c = fcos(a), s = fsin(a);
        if (power != 1.0f) {
            float ac = fabs_(c), as = fabs_(s);
            // |c|^p via sqrt approximation of the common p = 0.5 / 0.75 cases
            float pc = power == 0.5f ? fsqrt(ac) : fsqrt(ac) * fsqrt(fsqrt(ac));
            float ps = power == 0.5f ? fsqrt(as) : fsqrt(as) * fsqrt(fsqrt(as));
            c = c < 0 ? -pc : pc; s = s < 0 ? -ps : ps;
        }
        mb.vert(Vec3(cx + c * w0 * 0.5f, y0, cz + s * d0 * 0.5f));
        mb.vert(Vec3(cx + c * w1 * 0.5f, y1, cz + s * d1 * 0.5f));
    }
    for (int i = 0; i < sides; ++i) {
        int j = (i + 1) % sides;
        int b0 = first + i * 2, t0 = b0 + 1, b1 = first + j * 2, t1 = b1 + 1;
        int m = (altEvery && (i % altEvery) == 0 && matAlt >= 0) ? matAlt : mat;
        if (y1 > y0) mb.quad(b0, t0, t1, b1, m);
        else mb.quad(b0, b1, t1, t0, m);
    }
    int cm = capMat >= 0 ? capMat : mat;
    float yt = y1 > y0 ? y1 : y0, yb = y1 > y0 ? y0 : y1;
    int topOff = y1 > y0 ? 1 : 0, botOff = 1 - topOff;
    if (capTop) {
        int ct = mb.vert(Vec3(cx, yt, cz));
        for (int i = 0; i < sides; ++i) { int j = (i + 1) % sides; mb.tri(ct, first + j * 2 + topOff, first + i * 2 + topOff, cm); }
    }
    if (capBot) {
        int cb = mb.vert(Vec3(cx, yb, cz));
        for (int i = 0; i < sides; ++i) { int j = (i + 1) % sides; mb.tri(cb, first + i * 2 + botOff, first + j * 2 + botOff, cm); }
    }
}

// Vertex i of the prism cross-section (same formula as prism())
static Vec3 profile(int i, int sides, float w, float d, float power) {
    float a = TWO_PI * (float)i / (float)sides + PI / (float)sides;
    float c = fcos(a), s = fsin(a);
    if (power != 1.0f) {
        float ac = fabs_(c), as = fabs_(s);
        float pc = power == 0.5f ? fsqrt(ac) : fsqrt(ac) * fsqrt(fsqrt(ac));
        float ps = power == 0.5f ? fsqrt(as) : fsqrt(as) * fsqrt(fsqrt(as));
        c = c < 0 ? -pc : pc; s = s < 0 ? -ps : ps;
    }
    return Vec3(c * w * 0.5f, 0, s * d * 0.5f);
}

// Quad centred at c spanning right (w) and up (h); faces right x up.
static void plate(MeshBuilder& mb, const Vec3& c, const Vec3& right, const Vec3& up, float w, float h, int mat) {
    Vec3 r = right * (w * 0.5f), u = up * (h * 0.5f);
    int a = mb.vert(c - r - u), b = mb.vert(c + r - u), cc = mb.vert(c + r + u), d = mb.vert(c - r + u);
    mb.quad(a, b, cc, d, mat);
}

// 7-segment digit on a plane: centre c, 'right' = reading direction.
static void digit(MeshBuilder& mb, int dgt, const Vec3& c, const Vec3& right, const Vec3& up, float w, float h, float t, int mat) {
    static const uint8_t SEG[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
    uint8_t m = SEG[dgt % 10];
    float hw = w * 0.5f - t * 0.5f, hh = h * 0.5f - t * 0.5f;
    // a top, b top-right, c bottom-right, d bottom, e bottom-left, f top-left, g middle
    if (m & 0x01) plate(mb, c + up * hh, right, up, w, t, mat);
    if (m & 0x02) plate(mb, c + right * hw + up * (hh * 0.5f), right, up, t, hh + t, mat);
    if (m & 0x04) plate(mb, c + right * hw - up * (hh * 0.5f), right, up, t, hh + t, mat);
    if (m & 0x08) plate(mb, c - up * hh, right, up, w, t, mat);
    if (m & 0x10) plate(mb, c - right * hw - up * (hh * 0.5f), right, up, t, hh + t, mat);
    if (m & 0x20) plate(mb, c - right * hw + up * (hh * 0.5f), right, up, t, hh + t, mat);
    if (m & 0x40) plate(mb, c, right, up, w, t, mat);
}

static void number(MeshBuilder& mb, int num, const Vec3& c, const Vec3& right, float h, int mat) {
    Vec3 up(0, 1, 0);
    float w = h * 0.52f, t = h * 0.17f, gap = h * 0.14f;
    if (num < 10) digit(mb, num, c, right, up, w, h, t, mat);
    else {
        digit(mb, num / 10, c - right * ((w + gap) * 0.5f), right, up, w, h, t, mat);
        digit(mb, num % 10, c + right * ((w + gap) * 0.5f), right, up, w, h, t, mat);
    }
}

SkinMesh buildMesh(const BodySpec& sp, bool hi) {
    static MeshBuilder* s_mb = 0;
    if (!s_mb) s_mb = (MeshBuilder*)malloc(sizeof(MeshBuilder));
    if (!s_mb) return SkinMesh();
    MeshBuilder& mb = *s_mb;
    mb.begin();
    const float wf = sp.build == B_SLIM ? 0.92f : (sp.build == B_STRONG ? 1.12f : 1.0f);
    const float lf = sp.build == B_SLIM ? 0.90f : (sp.build == B_STRONG ? 1.16f : 1.0f);
    const int LS = hi ? 6 : 4;      // limb sides
    const int TS = hi ? 8 : 4;      // torso sides
    const int armMatR = sp.sleeve ? S_BAND : S_UPPERARM;

    // ---- pelvis: shorts + waistband
    mb.setBone(PELVIS);
    prism(mb, 0, 0, -0.17f, 0.08f, 0.40f * wf, 0.25f * wf, 0.36f * wf, 0.23f * wf, TS, S_SHORTS, 0.5f, false, true);
    prism(mb, 0, 0, 0.06f, 0.12f, 0.365f * wf, 0.235f * wf, 0.35f * wf, 0.225f * wf, TS, S_SHORTS_TRIM, 0.5f, true, false);

    // ---- chest: jersey torso, trim, shoulders, neck, numbers
    mb.setBone(CHEST);
    const float tw0 = 0.32f * wf, td0 = 0.21f * wf, tw1 = 0.44f * wf, td1 = 0.25f * wf;
    prism(mb, 0, 0, -0.03f, 0.40f, tw0, td0, tw1, td1, TS, S_JERSEY, 0.5f, false, false);
    if (hi) prism(mb, 0, 0, 0.355f, 0.395f, tw0 + (tw1 - tw0) * 0.88f + 0.006f, td0 + (td1 - td0) * 0.88f + 0.006f,
                  tw1 + 0.006f, td1 + 0.006f, TS, S_TRIM, 0.5f, false, false);
    prism(mb, 0, 0, 0.40f, 0.505f, tw1, td1, 0.25f * wf, 0.15f * wf, TS, S_UPPERARM, 0.5f, true, false);
    prism(mb, 0, 0, 0.47f, 0.60f, 0.12f * lf, 0.12f * lf, 0.11f * lf, 0.115f * lf, LS, S_SKIN, 1.0f, false, false);
    if (hi && sp.number >= 0) {
        // front facet z of the superellipse profile: 0.961 * d/2
        float yb = 0.21f, kb = (yb + 0.03f) / 0.43f;
        float zBack = -(td0 + (td1 - td0) * kb) * 0.5f * 0.961f - 0.004f;
        number(mb, sp.number, Vec3(0, yb, zBack), Vec3(-1, 0, 0), 0.15f, S_NUMBER);
        float yf = 0.26f, kf = (yf + 0.03f) / 0.43f;
        float zFront = (td0 + (td1 - td0) * kf) * 0.5f * 0.961f + 0.004f;
        number(mb, sp.number, Vec3(0, yf, zFront), Vec3(1, 0, 0), 0.085f, S_NUMBER);
    }
    if (sp.referee) {
        // vertical black stripes, one down the middle of every torso facet
        for (int i = 0; i < TS; ++i) {
            Vec3 b0 = profile(i, TS, tw0, td0, 0.5f), b1 = profile(i + 1, TS, tw0, td0, 0.5f);
            Vec3 t0 = profile(i, TS, tw1, td1, 0.5f), t1 = profile(i + 1, TS, tw1, td1, 0.5f);
            Vec3 bm = (b0 + b1) * 0.5f, tm = (t0 + t1) * 0.5f;
            Vec3 be = (b1 - b0).norm(), te = (t1 - t0).norm();
            Vec3 nb(be.z, 0, -be.x), nt(te.z, 0, -te.x); // up x edge = outward
            const float hw = 0.017f, out = 0.004f;
            int a = mb.vert(Vec3(bm.x - be.x * hw + nb.x * out, -0.03f, bm.z - be.z * hw + nb.z * out));
            int b = mb.vert(Vec3(bm.x + be.x * hw + nb.x * out, -0.03f, bm.z + be.z * hw + nb.z * out));
            int c = mb.vert(Vec3(tm.x + te.x * hw + nt.x * out, 0.40f, tm.z + te.z * hw + nt.z * out));
            int d = mb.vert(Vec3(tm.x - te.x * hw + nt.x * out, 0.40f, tm.z - te.z * hw + nt.z * out));
            mb.quad(a, d, c, b, S_STRIPE);
        }
    }

    // ---- head
    mb.setBone(HEAD);
    const bool bald = sp.hair == H_BALD;
    prism(mb, 0, 0.01f, 0.0f, 0.12f, 0.13f, 0.15f, 0.172f, 0.20f, TS, S_SKIN, 0.75f, false, true);
    if (hi) {
        prism(mb, 0, 0.0f, 0.12f, 0.19f, 0.172f, 0.20f, 0.170f, 0.198f, TS, S_SKIN, 0.75f, false, false);
        int hm = bald ? S_SKIN : S_HAIR;
        int alt = sp.hair == H_BRAIDS ? S_SKIN : -1;
        float grow = sp.hair == H_SHORT || sp.hair == H_BRAIDS ? 1.06f : 1.03f;
        prism(mb, 0, -0.004f, 0.19f, 0.235f, 0.170f * grow, 0.198f * grow, 0.163f * grow, 0.19f * grow, TS, hm, 0.75f, false, false, -1, alt, 2);
        if (sp.hair == H_TALL) {
            prism(mb, 0, -0.01f, 0.225f, 0.36f, 0.165f, 0.18f, 0.17f, 0.17f, TS, S_HAIR, 0.5f, true, false);
        } else {
            prism(mb, 0, -0.004f, 0.235f, 0.275f, 0.163f * grow, 0.19f * grow, 0.10f, 0.12f, TS, hm, 0.75f, true, false, -1, alt, 2);
        }
        // face: eyes, nose, mouth, ears
        float zf = 0.198f * 0.5f * 0.96f + 0.004f;
        plate(mb, Vec3(0.038f, 0.145f, zf), Vec3(1, 0, 0), Vec3(0, 1, 0), 0.03f, 0.018f, S_EYES);
        plate(mb, Vec3(-0.038f, 0.145f, zf), Vec3(1, 0, 0), Vec3(0, 1, 0), 0.03f, 0.018f, S_EYES);
        plate(mb, Vec3(0, 0.072f, 0.20f * 0.5f * 0.92f), Vec3(1, 0, 0), Vec3(0, 1, 0), 0.05f, 0.012f, S_MOUTH);
        mb.box(Vec3(-0.013f, 0.095f, zf - 0.01f), Vec3(0.013f, 0.135f, zf + 0.018f), S_SKIN);
        mb.box(Vec3(0.083f, 0.10f, -0.02f), Vec3(0.096f, 0.16f, 0.02f), S_SKIN);
        mb.box(Vec3(-0.096f, 0.10f, -0.02f), Vec3(-0.083f, 0.16f, 0.02f), S_SKIN);
        if (sp.headband) prism(mb, 0, -0.002f, 0.18f, 0.215f, 0.182f, 0.21f, 0.18f, 0.208f, TS, S_BAND, 0.75f, false, false);
    } else {
        prism(mb, 0, 0.0f, 0.12f, 0.26f, 0.172f, 0.20f, 0.12f, 0.15f, TS, bald ? S_SKIN : S_HAIR, 0.75f, true, false);
        if (sp.hair == H_TALL) mb.box(Vec3(-0.08f, 0.24f, -0.09f), Vec3(0.08f, 0.35f, 0.08f), S_HAIR);
    }

    // ---- arms
    for (int side = 0; side < 2; ++side) {
        bool left = side == 0;
        float sx = left ? 1.0f : -1.0f;
        int armMat = left ? S_UPPERARM : armMatR;
        int foreMat = (!left && sp.sleeve) ? S_BAND : S_SKIN;
        mb.setBone(left ? L_UARM : R_UARM);
        prism(mb, 0, 0, -0.07f, 0.05f, 0.125f * lf, 0.12f * lf, 0.13f * lf, 0.125f * lf, LS, armMat, 1.0f, true, false);
        prism(mb, 0, 0, -0.33f, -0.04f, 0.084f * lf, 0.088f * lf, 0.112f * lf, 0.114f * lf, LS, armMat, 1.0f, false, false);
        mb.setBone(left ? L_FARM : R_FARM);
        prism(mb, 0, 0, -0.275f, 0.02f, 0.066f * lf, 0.064f * lf, 0.088f * lf, 0.09f * lf, LS, foreMat, 1.0f, false, true);
        if (hi && sp.headband && !sp.referee) prism(mb, 0, 0, -0.27f, -0.21f, 0.078f * lf, 0.076f * lf, 0.08f * lf, 0.078f * lf, LS, S_BAND, 1.0f, false, false);
        mb.setBone(left ? L_HAND : R_HAND);
        if (hi) {
            mb.box(Vec3(-0.034f, -0.105f, -0.024f), Vec3(0.034f, 0.0f, 0.024f), S_SKIN);
            mb.box(Vec3(-0.031f, -0.18f, -0.02f), Vec3(0.031f, -0.105f, 0.018f), S_SKIN);
            mb.box(Vec3(-sx * 0.012f - 0.011f, -0.095f, 0.02f), Vec3(-sx * 0.012f + 0.011f, -0.03f, 0.048f), S_SKIN);
        } else {
            mb.box(Vec3(-0.033f, -0.17f, -0.022f), Vec3(0.033f, 0.0f, 0.022f), S_SKIN);
        }
    }

    // ---- legs
    for (int side = 0; side < 2; ++side) {
        bool left = side == 0;
        mb.setBone(left ? L_THIGH : R_THIGH);
        prism(mb, 0, 0, -0.37f, 0.07f, 0.205f * wf, 0.205f * wf, 0.22f * wf, 0.22f * wf, TS, S_SHORTS, 0.75f, false, true);
        if (hi) prism(mb, 0, 0, -0.375f, -0.335f, 0.21f * wf, 0.21f * wf, 0.212f * wf, 0.212f * wf, TS, S_SHORTS_TRIM, 0.75f, false, false);
        prism(mb, 0, 0, -0.48f, -0.30f, 0.105f * lf, 0.11f * lf, 0.135f * lf, 0.14f * lf, LS, S_LEG, 1.0f, false, false);
        mb.setBone(left ? L_SHIN : R_SHIN);
        prism(mb, 0, 0.005f, -0.30f, 0.03f, 0.084f * lf, 0.088f * lf, 0.11f * lf, 0.112f * lf, LS, S_LEG, 1.0f, false, false);
        prism(mb, 0, 0, -0.44f, -0.27f, 0.09f * lf, 0.092f * lf, 0.092f * lf, 0.094f * lf, LS, S_SOCKS, 1.0f, false, false);
        mb.setBone(left ? L_FOOT : R_FOOT);
        if (hi) {
            int sh[6] = {S_SHOES, S_SHOES, S_SOLE, S_SHOES, S_SHOES, S_SHOES};
            mb.box(Vec3(-0.052f, -0.036f, -0.075f), Vec3(0.052f, 0.075f, 0.05f), S_SHOES, 0, sh);
            mb.box(Vec3(-0.049f, -0.036f, 0.05f), Vec3(0.049f, 0.035f, 0.20f), S_SHOES, 0, sh);
            mb.box(Vec3(-0.056f, -0.052f, -0.08f), Vec3(0.056f, -0.036f, 0.205f), S_SOLE);
        } else {
            mb.box(Vec3(-0.052f, -0.052f, -0.075f), Vec3(0.052f, 0.06f, 0.20f), S_SHOES);
        }
    }
    return mb.buildSkin();
}

static const uint8_t SKIN[SKIN_TONES][3] = {{241, 196, 162}, {226, 174, 132}, {192, 138, 98}, {152, 102, 70}, {114, 76, 52}, {84, 56, 40}};
static const uint8_t HAIRC[HAIR_COLORS][3] = {{22, 18, 16}, {62, 40, 26}, {112, 74, 42}, {205, 166, 96}, {150, 62, 30}, {160, 160, 160}};

static void finishTable(Look& o) {
    for (int i = 0; i < MAX_MATS; ++i) o.table[i] = &o.ramps[i < S_COUNT ? i : S_JERSEY];
}

void makePlayerLook(Look& o, const teams::Uniform& u, int skin, int hair, const teams::RGB& band) {
    skin = clampi(skin, 0, SKIN_TONES - 1); hair = clampi(hair, 0, HAIR_COLORS - 1);
    o.ramps[S_SKIN] = makeRamp(SKIN[skin][0], SKIN[skin][1], SKIN[skin][2]);
    o.ramps[S_HAIR] = makeRamp(HAIRC[hair][0], HAIRC[hair][1], HAIRC[hair][2]);
    o.ramps[S_JERSEY] = makeRamp(u.jersey.r, u.jersey.g, u.jersey.b);
    o.ramps[S_TRIM] = makeRamp(u.trim.r, u.trim.g, u.trim.b);
    o.ramps[S_SHORTS] = makeRamp(u.shorts.r, u.shorts.g, u.shorts.b);
    o.ramps[S_SHORTS_TRIM] = makeRamp(u.shortsTrim.r, u.shortsTrim.g, u.shortsTrim.b);
    o.ramps[S_SOCKS] = makeRamp(u.socks.r, u.socks.g, u.socks.b);
    o.ramps[S_SHOES] = makeRamp(u.shoes.r, u.shoes.g, u.shoes.b);
    o.ramps[S_SOLE] = makeRamp(236, 236, 230);
    o.ramps[S_NUMBER] = makeRamp(u.number.r, u.number.g, u.number.b);
    o.ramps[S_BAND] = makeRamp(band.r, band.g, band.b);
    o.ramps[S_EYES] = makeRampFlat(26, 22, 22);
    o.ramps[S_UPPERARM] = o.ramps[S_SKIN];
    o.ramps[S_LEG] = o.ramps[S_SKIN];
    o.ramps[S_STRIPE] = o.ramps[S_JERSEY];
    o.ramps[S_MOUTH] = makeRamp(SKIN[skin][0] * 3 / 5, SKIN[skin][1] / 2, SKIN[skin][2] / 2);
    finishTable(o);
}

void makeRefereeLook(Look& o, int skin, int hair) {
    teams::Uniform u;
    u.jersey = {186, 188, 192}; u.trim = {30, 30, 34}; u.shorts = {26, 26, 30}; u.shortsTrim = {26, 26, 30};
    u.socks = {20, 20, 24}; u.shoes = {16, 16, 18}; u.number = {20, 20, 22};
    teams::RGB band = {20, 20, 22};
    makePlayerLook(o, u, skin, hair, band);
    o.ramps[S_UPPERARM] = o.ramps[S_JERSEY];
    o.ramps[S_LEG] = o.ramps[S_SHORTS];
    o.ramps[S_STRIPE] = makeRamp(24, 24, 28);
    o.ramps[S_SOLE] = makeRamp(30, 30, 32);
    finishTable(o);
}

void draw(const SkinMesh& mesh, const Mat34* bones, const Look& look, bool shadow) {
    Vec3 c = bones[PELVIS].origin();
    float sc = fsqrt(bones[PELVIS].m[0][0] * bones[PELVIS].m[0][0] + bones[PELVIS].m[1][0] * bones[PELVIS].m[1][0] +
                     bones[PELVIS].m[2][0] * bones[PELVIS].m[2][0]);
    float r = 1.35f * sc;
    if (shadow) {
        Mat34 flat = shadowFlatten(0.004f);
        Mat34 sb[NUM_BONES];
        for (int i = 0; i < NUM_BONES; ++i) sb[i] = flat * bones[i];
        Vec3 sc0 = flat.transform(c);
        drawSkinned(mesh, sb, NUM_BONES, sc0, r * 1.4f, look.table, raster::M_SHADOW);
    }
    drawSkinned(mesh, bones, NUM_BONES, c, r, look.table);
}

} // namespace pmodel
