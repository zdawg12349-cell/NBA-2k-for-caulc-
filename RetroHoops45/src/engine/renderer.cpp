// RetroHoops45 - renderer implementation
#include "renderer.h"
#include <string.h>
#include <stdlib.h>

using namespace m3d;

namespace gfx {

FrameStats g_frame;

// ---------------------------------------------------------------- ramps
static inline uint16_t pack565(int r, int g, int b) {
    r = clampi(r, 0, 255); g = clampi(g, 0, 255); b = clampi(b, 0, 255);
    return (uint16_t)((((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)) & raster::SCENE_MASK);
}

Ramp makeRamp(int r, int g, int b) {
    Ramp rp;
    for (int i = 0; i < 16; ++i) {
        // 0.22 .. 1.18 brightness; top shades get a slight warm specular lift
        float k = 0.22f + 0.96f * (float)i / 15.0f;
        float spec = i > 12 ? (float)(i - 12) * 10.0f : 0.0f;
        rp.c[i] = pack565((int)(r * k + spec), (int)(g * k + spec * 0.9f), (int)(b * k + spec * 0.7f));
    }
    return rp;
}

Ramp makeRampFlat(int r, int g, int b) {
    Ramp rp;
    for (int i = 0; i < 16; ++i) {
        float k = 0.8f + 0.25f * (float)i / 15.0f;
        rp.c[i] = pack565((int)(r * k), (int)(g * k), (int)(b * k));
    }
    return rp;
}

// ---------------------------------------------------------------- arena
static uint8_t* s_arena = 0;
static uint32_t s_arenaUsed = 0, s_arenaCap = 0;

void* arenaAlloc(uint32_t bytes) {
    if (!s_arena) {
        s_arenaCap = 640 * 1024;
        s_arena = (uint8_t*)malloc(s_arenaCap);
        if (!s_arena) { s_arenaCap = 0; return 0; }
    }
    bytes = (bytes + 7) & ~7u;
    if (s_arenaUsed + bytes > s_arenaCap) return 0;
    void* p = s_arena + s_arenaUsed;
    s_arenaUsed += bytes;
    return p;
}
uint32_t arenaMark() { return s_arenaUsed; }
void arenaReset(uint32_t mark) { if (mark <= s_arenaUsed) s_arenaUsed = mark; }
uint32_t arenaUsed() { return s_arenaUsed; }
uint32_t arenaCapacity() { return s_arenaCap; }

// -------------------------------------------------------------- builder
void MeshBuilder::begin() { m_nv = 0; m_nf = 0; m_bone = 0; }

int MeshBuilder::vert(const Vec3& p) {
    if (m_nv >= MAXV) return 0;
    m_v[m_nv] = p;
    m_vb[m_nv] = m_bone;
    return m_nv++;
}

void MeshBuilder::tri(int a, int b, int c, int mat, int flags) {
    if (m_nf >= MAXF) return;
    MFace& f = m_f[m_nf++];
    f.a = (uint16_t)a; f.b = (uint16_t)b; f.c = (uint16_t)c;
    f.mat = (uint8_t)mat; f.flags = (uint8_t)flags;
    f.nx = f.ny = f.nz = 0;
}

void MeshBuilder::quad(int a, int b, int c, int d, int mat, int flags) {
    tri(a, b, c, mat, flags);
    tri(a, c, d, mat, flags);
}

void MeshBuilder::box(const Vec3& mn, const Vec3& mx, int mat, int flags, const int* fm) {
    int v[8];
    for (int i = 0; i < 8; ++i)
        v[i] = vert(Vec3((i & 1) ? mx.x : mn.x, (i & 2) ? mx.y : mn.y, (i & 4) ? mx.z : mn.z));
    int m0 = fm ? fm[0] : mat, m1 = fm ? fm[1] : mat, m2 = fm ? fm[2] : mat;
    int m3 = fm ? fm[3] : mat, m4 = fm ? fm[4] : mat, m5 = fm ? fm[5] : mat;
    // CCW seen from outside
    if (m0 >= 0) quad(v[0], v[4], v[6], v[2], m0, flags); // -X
    if (m1 >= 0) quad(v[1], v[3], v[7], v[5], m1, flags); // +X
    if (m2 >= 0) quad(v[0], v[1], v[5], v[4], m2, flags); // -Y
    if (m3 >= 0) quad(v[2], v[6], v[7], v[3], m3, flags); // +Y
    if (m4 >= 0) quad(v[0], v[2], v[3], v[1], m4, flags); // -Z
    if (m5 >= 0) quad(v[4], v[5], v[7], v[6], m5, flags); // +Z
}

void MeshBuilder::taper(float cx, float cz, float y0, float y1, float w0, float d0, float w1, float d1,
                        int mat, int flags, int topMat, int botMat) {
    int b0 = vert(Vec3(cx - w0 * 0.5f, y0, cz - d0 * 0.5f));
    int b1 = vert(Vec3(cx + w0 * 0.5f, y0, cz - d0 * 0.5f));
    int b2 = vert(Vec3(cx + w0 * 0.5f, y0, cz + d0 * 0.5f));
    int b3 = vert(Vec3(cx - w0 * 0.5f, y0, cz + d0 * 0.5f));
    int t0 = vert(Vec3(cx - w1 * 0.5f, y1, cz - d1 * 0.5f));
    int t1 = vert(Vec3(cx + w1 * 0.5f, y1, cz - d1 * 0.5f));
    int t2 = vert(Vec3(cx + w1 * 0.5f, y1, cz + d1 * 0.5f));
    int t3 = vert(Vec3(cx - w1 * 0.5f, y1, cz + d1 * 0.5f));
    bool up = y1 > y0;
    // sides (CCW from outside when y1 > y0)
    if (up) {
        quad(b0, t0, t1, b1, mat, flags);
        quad(b1, t1, t2, b2, mat, flags);
        quad(b2, t2, t3, b3, mat, flags);
        quad(b3, t3, t0, b0, mat, flags);
        if (topMat != -2) quad(t0, t3, t2, t1, topMat >= 0 ? topMat : mat, flags);
        if (botMat != -2) quad(b0, b1, b2, b3, botMat >= 0 ? botMat : mat, flags);
    } else {
        quad(b0, b1, t1, t0, mat, flags);
        quad(b1, b2, t2, t1, mat, flags);
        quad(b2, b3, t3, t2, mat, flags);
        quad(b3, b0, t0, t3, mat, flags);
        if (topMat != -2) quad(t0, t1, t2, t3, topMat >= 0 ? topMat : mat, flags);
        if (botMat != -2) quad(b0, b3, b2, b1, botMat >= 0 ? botMat : mat, flags);
    }
}

void MeshBuilder::cylinder(const Vec3& base, float r0, float r1, float h, int sides, int mat,
                           int flags, bool caps, int capMat) {
    int first = m_nv;
    for (int i = 0; i < sides; ++i) {
        float a = TWO_PI * (float)i / (float)sides;
        float s = fsin(a), c = fcos(a);
        vert(Vec3(base.x + c * r0, base.y, base.z + s * r0));
        vert(Vec3(base.x + c * r1, base.y + h, base.z + s * r1));
    }
    for (int i = 0; i < sides; ++i) {
        int j = (i + 1) % sides;
        int b0 = first + i * 2, t0 = b0 + 1, b1 = first + j * 2, t1 = b1 + 1;
        quad(b0, t0, t1, b1, mat, flags);
    }
    if (caps) {
        int cm = capMat >= 0 ? capMat : mat;
        int cb = vert(Vec3(base.x, base.y, base.z));
        int ct = vert(Vec3(base.x, base.y + h, base.z));
        for (int i = 0; i < sides; ++i) {
            int j = (i + 1) % sides;
            tri(ct, first + j * 2 + 1, first + i * 2 + 1, cm, flags);
            tri(cb, first + i * 2, first + j * 2, cm, flags);
        }
    }
}

void MeshBuilder::sphere(const Vec3& c, float r, int lat, int lon, int mat, int altMat, int altEvery) {
    int top = vert(Vec3(c.x, c.y + r, c.z));
    int first = m_nv;
    for (int i = 1; i < lat; ++i) {
        float phi = PI * (float)i / (float)lat;
        float y = fcos(phi) * r, rr = fsin(phi) * r;
        for (int j = 0; j < lon; ++j) {
            float th = TWO_PI * (float)j / (float)lon;
            vert(Vec3(c.x + fcos(th) * rr, c.y + y, c.z + fsin(th) * rr));
        }
    }
    int bot = vert(Vec3(c.x, c.y - r, c.z));
    for (int j = 0; j < lon; ++j) {
        int j1 = (j + 1) % lon;
        int m = (altEvery && altMat >= 0 && (j % altEvery) == 0) ? altMat : mat;
        tri(top, first + j1, first + j, m);
    }
    for (int i = 0; i < lat - 2; ++i) {
        for (int j = 0; j < lon; ++j) {
            int j1 = (j + 1) % lon;
            int a = first + i * lon + j, b = first + i * lon + j1;
            int cc = first + (i + 1) * lon + j1, d = first + (i + 1) * lon + j;
            int m = (altEvery && altMat >= 0 && ((j % altEvery) == 0 || i == (lat - 2) / 2)) ? altMat : mat;
            quad(a, b, cc, d, m);
        }
    }
    int last = first + (lat - 2) * lon;
    for (int j = 0; j < lon; ++j) {
        int j1 = (j + 1) % lon;
        int m = (altEvery && altMat >= 0 && (j % altEvery) == 0) ? altMat : mat;
        tri(bot, last + j, last + j1, m);
    }
}

void MeshBuilder::torus(const Vec3& c, float R, float r, int segs, int sides, int mat) {
    int first = m_nv;
    for (int i = 0; i < segs; ++i) {
        float a = TWO_PI * (float)i / (float)segs;
        float ca = fcos(a), sa = fsin(a);
        for (int j = 0; j < sides; ++j) {
            float b = TWO_PI * (float)j / (float)sides;
            float rr = R + fcos(b) * r;
            vert(Vec3(c.x + ca * rr, c.y + fsin(b) * r, c.z + sa * rr));
        }
    }
    for (int i = 0; i < segs; ++i) {
        int i1 = (i + 1) % segs;
        for (int j = 0; j < sides; ++j) {
            int j1 = (j + 1) % sides;
            quad(first + i * sides + j, first + i * sides + j1, first + i1 * sides + j1, first + i1 * sides + j, mat);
        }
    }
}

void MeshBuilder::transformFrom(int from, const Mat34& m) {
    for (int i = from; i < m_nv; ++i) m_v[i] = m.transform(m_v[i]);
}

Mesh MeshBuilder::build() {
    Mesh mesh;
    mesh.nv = (uint16_t)m_nv;
    mesh.nf = (uint16_t)m_nf;
    mesh.v = (MVert*)arenaAlloc(sizeof(MVert) * m_nv);
    mesh.f = (MFace*)arenaAlloc(sizeof(MFace) * m_nf);
    if (!mesh.v || !mesh.f) { mesh.nv = mesh.nf = 0; return mesh; }
    Vec3 mn(1e9f, 1e9f, 1e9f), mx(-1e9f, -1e9f, -1e9f);
    for (int i = 0; i < m_nv; ++i) {
        const Vec3& p = m_v[i];
        mesh.v[i].x = toQ10(p.x); mesh.v[i].y = toQ10(p.y); mesh.v[i].z = toQ10(p.z);
        if (p.x < mn.x) mn.x = p.x;
        if (p.y < mn.y) mn.y = p.y;
        if (p.z < mn.z) mn.z = p.z;
        if (p.x > mx.x) mx.x = p.x;
        if (p.y > mx.y) mx.y = p.y;
        if (p.z > mx.z) mx.z = p.z;
    }
    mesh.center = (mn + mx) * 0.5f;
    float r2 = 0;
    for (int i = 0; i < m_nv; ++i) {
        float d = (m_v[i] - mesh.center).len2();
        if (d > r2) r2 = d;
    }
    mesh.radius = fsqrt(r2);
    for (int i = 0; i < m_nf; ++i) {
        MFace f = m_f[i];
        Vec3 n = (m_v[f.b] - m_v[f.a]).cross(m_v[f.c] - m_v[f.a]).norm();
        f.nx = (int16_t)(n.x * 16383.0f);
        f.ny = (int16_t)(n.y * 16383.0f);
        f.nz = (int16_t)(n.z * 16383.0f);
        mesh.f[i] = f;
    }
    return mesh;
}

SkinMesh MeshBuilder::buildSkin() {
    SkinMesh sm;
    sm.nv = (uint16_t)m_nv;
    sm.nf = (uint16_t)m_nf;
    sm.v = (MVert*)arenaAlloc(sizeof(MVert) * m_nv);
    sm.vb = (uint8_t*)arenaAlloc(m_nv);
    sm.f = (MFace*)arenaAlloc(sizeof(MFace) * m_nf);
    if (!sm.v || !sm.vb || !sm.f) { sm.nv = sm.nf = 0; return sm; }
    for (int i = 0; i < m_nv; ++i) {
        sm.v[i].x = toQ10(m_v[i].x); sm.v[i].y = toQ10(m_v[i].y); sm.v[i].z = toQ10(m_v[i].z);
        sm.vb[i] = m_vb[i];
    }
    for (int i = 0; i < m_nf; ++i) {
        MFace f = m_f[i];
        Vec3 n = (m_v[f.b] - m_v[f.a]).cross(m_v[f.c] - m_v[f.a]).norm();
        f.nx = (int16_t)(n.x * 16383.0f);
        f.ny = (int16_t)(n.y * 16383.0f);
        f.nz = (int16_t)(n.z * 16383.0f);
        sm.f[i] = f;
    }
    return sm;
}

// ------------------------------------------------------------- frame state
static Camera s_cam;
static int s_W = 320, s_H = 220;
static Vec3 s_light(0.35f, 0.85f, 0.4f);
static int32_t s_ambQ8 = 0, s_keyQ8 = 0, s_skyQ8 = 0;
static int32_t s_cxq4, s_cyq4, s_f16;

const Camera& camera() { return s_cam; }

void setLight(const Vec3& dir, float ambient, float key, float sky) {
    s_light = dir.norm();
    s_ambQ8 = (int32_t)(ambient * 15.0f * 256.0f);
    s_keyQ8 = (int32_t)(key * 15.0f * 256.0f);
    s_skyQ8 = (int32_t)(sky * 15.0f * 256.0f);
}

void beginFrame(const Camera& cam, uint16_t* color, uint16_t* depth, int w, int h) {
    s_cam = cam;
    s_cam.vw = w; s_cam.vh = h;
    s_cam.update();
    s_W = w; s_H = h;
    raster::setTarget(color, depth, w, h);
    s_cxq4 = (int32_t)(s_cam.cx * 16.0f);
    s_cyq4 = (int32_t)(s_cam.cy * 16.0f);
    s_f16 = (int32_t)(s_cam.focal * 16.0f);
    if (s_ambQ8 == 0 && s_keyQ8 == 0) setLight(s_light, 0.38f, 0.55f, 0.22f);
    memset(&g_frame, 0, sizeof(g_frame));
    raster::resetStats();
}

void clearBackground(uint16_t top, uint16_t bottom) {
    int tr = (top >> 11) & 31, tg = (top >> 5) & 63, tb = top & 31;
    int br = (bottom >> 11) & 31, bg = (bottom >> 5) & 63, bb = bottom & 31;
    uint16_t* c = raster::g_rt.color;
    for (int y = 0; y < s_H; ++y) {
        int r = tr + (br - tr) * y / s_H, g = tg + (bg - tg) * y / s_H, b = tb + (bb - tb) * y / s_H;
        uint16_t col = (uint16_t)(((r << 11) | (g << 5) | b) & raster::SCENE_MASK);
        uint32_t v = col | ((uint32_t)col << 16);
        uint32_t* p = (uint32_t*)(c + y * s_W);
        for (int x = 0; x < s_W / 2; ++x) p[x] = v;
    }
    memset(raster::g_rt.depth, 0, sizeof(uint16_t) * s_W * s_H);
}

// --------------------------------------------------------- vertex pipeline
enum { OC_NEAR = 1, OC_GUARD = 2, OC_L = 4, OC_R = 8, OC_T = 16, OC_B = 32 };
static const int MAXTV = 1400;
static int32_t s_vx[MAXTV], s_vy[MAXTV], s_vz[MAXTV];
static raster::SV s_sv[MAXTV];
static uint8_t s_oc[MAXTV];

static const int32_t NEAR_Q10 = 256; // 0.25 m

static inline void projectView(int32_t x, int32_t y, int32_t z, raster::SV* out, uint8_t* oc) {
    if (z < NEAR_Q10) { *oc = OC_NEAR; return; }
    uint32_t inv = (1u << 30) / (uint32_t)z;
    int32_t sx = s_cxq4 + (int32_t)(((int64_t)(x * s_f16) * inv) >> 30);
    int32_t sy = s_cyq4 - (int32_t)(((int64_t)(y * s_f16) * inv) >> 30);
    int32_t w = (int32_t)(inv << 2);
    if (w > (65000 << 8)) w = 65000 << 8;
    out->x = sx; out->y = sy; out->w = w;
    uint8_t c = 0;
    const int32_t G = (raster::GUARD - 4) << 4;
    if (sx < -G || sx > G || sy < -G || sy > G) c |= OC_GUARD;
    if (sx < 0) c |= OC_L;
    if (sx > (s_W << 4)) c |= OC_R;
    if (sy < 0) c |= OC_T;
    if (sy > (s_H << 4)) c |= OC_B;
    *oc = c;
}

// Float clipping path for faces crossing the near plane / guard band.
struct CV { float x, y, z; };
static void clipAndDraw(const CV* in, int n, uint16_t color, int mode, bool doubleSided) {
    CV a[12], b[12];
    for (int i = 0; i < n; ++i) a[i] = in[i];
    int na = n;
    const float G = (float)(raster::GUARD - 8);
    const float f = s_cam.focal, cx = s_cam.cx, cy = s_cam.cy;
    // plane: px*x + py*y + pz*z + pw >= 0
    const float planes[5][4] = {
        {0, 0, 1, -(NEAR_Z + 0.002f)},
        {-f, 0, G - cx, 0},
        {f, 0, G + cx, 0},
        {0, -f, cy + G, 0},
        {0, f, G - cy, 0},
    };
    for (int p = 0; p < 5 && na >= 3; ++p) {
        const float* pl = planes[p];
        int nb = 0;
        for (int i = 0; i < na; ++i) {
            const CV& s = a[i];
            const CV& e = a[(i + 1) % na];
            float ds = pl[0] * s.x + pl[1] * s.y + pl[2] * s.z + pl[3];
            float de = pl[0] * e.x + pl[1] * e.y + pl[2] * e.z + pl[3];
            if (ds >= 0) { if (nb < 12) b[nb++] = s; }
            if ((ds >= 0) != (de >= 0)) {
                float t = ds / (ds - de);
                CV v = {s.x + (e.x - s.x) * t, s.y + (e.y - s.y) * t, s.z + (e.z - s.z) * t};
                if (nb < 12) b[nb++] = v;
            }
        }
        for (int i = 0; i < nb; ++i) a[i] = b[i];
        na = nb;
    }
    if (na < 3) return;
    raster::SV sv[12];
    for (int i = 0; i < na; ++i) {
        float iz = 1.0f / a[i].z;
        sv[i].x = (int32_t)((cx + f * a[i].x * iz) * 16.0f);
        sv[i].y = (int32_t)((cy - f * a[i].y * iz) * 16.0f);
        float w = 16776960.0f * NEAR_Z * iz; // 65535*256 * near/z
        if (w > 16640000.0f) w = 16640000.0f;
        sv[i].w = (int32_t)w;
    }
    // orientation from the whole polygon (shoelace)
    int64_t area = 0;
    for (int i = 0; i < na; ++i) {
        const raster::SV& p = sv[i];
        const raster::SV& q = sv[(i + 1) % na];
        area += (int64_t)p.x * q.y - (int64_t)q.x * p.y;
    }
    if (!doubleSided && area >= 0) return;
    ++raster::g_stats.clipped;
    for (int i = 1; i + 1 < na; ++i) raster::triangle(sv[0], sv[i], sv[i + 1], color, mode);
}

static void drawMeshInternal(const Mesh& m, const Mat34& world, MatTable mats, int forcedMode) {
    if (!m.nv) return;
    ++g_frame.meshes;
    // bounding sphere cull
    float sc = fsqrt(world.m[0][0] * world.m[0][0] + world.m[1][0] * world.m[1][0] + world.m[2][0] * world.m[2][0]);
    float sc2 = fsqrt(world.m[0][1] * world.m[0][1] + world.m[1][1] * world.m[1][1] + world.m[2][1] * world.m[2][1]);
    if (sc2 > sc) sc = sc2;
    Vec3 wc = world.transform(m.center);
    if (!s_cam.sphereVisible(wc, m.radius * sc * 1.05f)) { ++g_frame.meshesCulled; return; }

    Mat34 mv = s_cam.view * world;
    FxMat fx = toFx(mv);
    int nv = m.nv < MAXTV ? m.nv : MAXTV;
    g_frame.verts += nv;
    for (int i = 0; i < nv; ++i) {
        const MVert& v = m.v[i];
        int32_t x = (int32_t)(((int64_t)fx.r[0][0] * v.x + (int64_t)fx.r[0][1] * v.y + (int64_t)fx.r[0][2] * v.z) >> 16) + fx.t[0];
        int32_t y = (int32_t)(((int64_t)fx.r[1][0] * v.x + (int64_t)fx.r[1][1] * v.y + (int64_t)fx.r[1][2] * v.z) >> 16) + fx.t[1];
        int32_t z = (int32_t)(((int64_t)fx.r[2][0] * v.x + (int64_t)fx.r[2][1] * v.y + (int64_t)fx.r[2][2] * v.z) >> 16) + fx.t[2];
        s_vx[i] = x; s_vy[i] = y; s_vz[i] = z;
        projectView(x, y, z, &s_sv[i], &s_oc[i]);
    }
    // light vectors in model space (R^T * L), Q14
    Vec3 lm(world.m[0][0] * s_light.x + world.m[1][0] * s_light.y + world.m[2][0] * s_light.z,
            world.m[0][1] * s_light.x + world.m[1][1] * s_light.y + world.m[2][1] * s_light.z,
            world.m[0][2] * s_light.x + world.m[1][2] * s_light.y + world.m[2][2] * s_light.z);
    Vec3 um(world.m[1][0], world.m[1][1], world.m[1][2]);
    lm = lm.norm(); um = um.norm();
    int32_t lx = (int32_t)(lm.x * 16384), ly = (int32_t)(lm.y * 16384), lz = (int32_t)(lm.z * 16384);
    int32_t ux = (int32_t)(um.x * 16384), uy = (int32_t)(um.y * 16384), uz = (int32_t)(um.z * 16384);
    // mirrored transforms flip winding
    float det = world.m[0][0] * (world.m[1][1] * world.m[2][2] - world.m[1][2] * world.m[2][1])
              - world.m[0][1] * (world.m[1][0] * world.m[2][2] - world.m[1][2] * world.m[2][0])
              + world.m[0][2] * (world.m[1][0] * world.m[2][1] - world.m[1][1] * world.m[2][0]);
    bool mirrored = det < 0;

    for (int i = 0; i < m.nf; ++i) {
        const MFace& f = m.f[i];
        uint8_t oa = s_oc[f.a], ob = s_oc[f.b], oc = s_oc[f.c];
        uint8_t all = oa & ob & oc;
        if (all & OC_NEAR) continue;
        uint8_t any = oa | ob | oc;
        if (!(any & OC_NEAR) && (all & (OC_L | OC_R | OC_T | OC_B))) continue;
        ++g_frame.faces;
        // shading
        int shade;
        if (f.flags & F_EMISSIVE) shade = 13;
        else {
            int32_t d = (f.nx * lx + f.ny * ly + f.nz * lz) >> 14;
            int32_t du = (f.nx * ux + f.ny * uy + f.nz * uz) >> 14;
            int32_t s = s_ambQ8 + ((s_keyQ8 * (d > 0 ? d : 0)) >> 14) + ((s_skyQ8 * (du + 16384)) >> 15);
            shade = s >> 8;
            if (f.flags & F_DARK) shade >>= 1;
            if (shade < 0) shade = 0;
            if (shade > 15) shade = 15;
        }
        uint16_t color = mats[f.mat] ? mats[f.mat]->c[shade] : 0xF81F;
        int mode = forcedMode >= 0 ? forcedMode : ((f.flags & F_GLASS) ? raster::M_GLASS : ((f.flags & F_NOZWRITE) ? raster::M_TEST : raster::M_SOLID));
        bool dbl = (f.flags & F_DOUBLE) != 0;
        if (any & (OC_NEAR | OC_GUARD)) {
            CV cv[3];
            const uint16_t idx[3] = {f.a, f.b, f.c};
            for (int k = 0; k < 3; ++k) {
                cv[k].x = (float)s_vx[idx[k]] * (1.0f / 1024.0f);
                cv[k].y = (float)s_vy[idx[k]] * (1.0f / 1024.0f);
                cv[k].z = (float)s_vz[idx[k]] * (1.0f / 1024.0f);
            }
            if (mirrored) { CV t = cv[1]; cv[1] = cv[2]; cv[2] = t; }
            clipAndDraw(cv, 3, color, mode, dbl);
            continue;
        }
        const raster::SV& A = s_sv[f.a];
        const raster::SV& B = mirrored ? s_sv[f.c] : s_sv[f.b];
        const raster::SV& C = mirrored ? s_sv[f.b] : s_sv[f.c];
        int32_t cross = (B.x - A.x) * (C.y - A.y) - (B.y - A.y) * (C.x - A.x);
        if (cross >= 0 && !dbl) { ++g_frame.facesBack; continue; }
        raster::triangle(A, B, C, color, mode);
    }
}

void drawMesh(const Mesh& m, const Mat34& world, MatTable mats) { drawMeshInternal(m, world, mats, -1); }
void drawMeshMode(const Mesh& m, const Mat34& world, MatTable mats, int mode) { drawMeshInternal(m, world, mats, mode); }

static inline FxMat fxMul(const FxMat& a, const FxMat& b) {
    // (Ra, ta) * (Rb, tb) = (Ra*Rb, Ra*tb + ta) in Q16 / Q10
    FxMat r;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j)
            r.r[i][j] = (int32_t)(((int64_t)a.r[i][0] * b.r[0][j] + (int64_t)a.r[i][1] * b.r[1][j] + (int64_t)a.r[i][2] * b.r[2][j]) >> 16);
        r.t[i] = (int32_t)(((int64_t)a.r[i][0] * b.t[0] + (int64_t)a.r[i][1] * b.t[1] + (int64_t)a.r[i][2] * b.t[2]) >> 16) + a.t[i];
    }
    return r;
}

Mat34 shadowFlatten(float h) {
    Vec3 L = s_light;
    if (L.y < 0.25f) L.y = 0.25f;
    float kx = L.x / L.y, kz = L.z / L.y;
    Mat34 m = Mat34::identity();
    m.m[0][1] = -kx; m.m[0][3] = kx * h;
    m.m[1][1] = 0.0f; m.m[1][3] = h;
    m.m[2][1] = -kz; m.m[2][3] = kz * h;
    return m;
}

void drawSkinned(const SkinMesh& m, const Mat34* bones, int nb, const Vec3& cc, float cr, MatTable mats, int forcedMode) {
    if (!m.nv || nb > 24) return;
    ++g_frame.meshes;
    if (!s_cam.sphereVisible(cc, cr)) { ++g_frame.meshesCulled; return; }
    FxMat viewFx = toFx(s_cam.view);
    FxMat bfx[24];
    int32_t lx[24], ly[24], lz[24], ux[24], uy[24], uz[24];
    bool lit = forcedMode < 0;
    for (int b = 0; b < nb; ++b) {
        bfx[b] = fxMul(viewFx, toFx(bones[b]));
        if (!lit) continue;
        const Mat34& w = bones[b];
        Vec3 lm(w.m[0][0] * s_light.x + w.m[1][0] * s_light.y + w.m[2][0] * s_light.z,
                w.m[0][1] * s_light.x + w.m[1][1] * s_light.y + w.m[2][1] * s_light.z,
                w.m[0][2] * s_light.x + w.m[1][2] * s_light.y + w.m[2][2] * s_light.z);
        Vec3 um(w.m[1][0], w.m[1][1], w.m[1][2]);
        // bones carry a uniform scale: normalise by the column length
        float inv = finvsqrt(w.m[0][0] * w.m[0][0] + w.m[1][0] * w.m[1][0] + w.m[2][0] * w.m[2][0]);
        lm *= inv; um *= inv;
        lx[b] = (int32_t)(lm.x * 16384); ly[b] = (int32_t)(lm.y * 16384); lz[b] = (int32_t)(lm.z * 16384);
        ux[b] = (int32_t)(um.x * 16384); uy[b] = (int32_t)(um.y * 16384); uz[b] = (int32_t)(um.z * 16384);
    }
    int nv = m.nv < MAXTV ? m.nv : MAXTV;
    g_frame.verts += nv;
    for (int i = 0; i < nv; ++i) {
        const MVert& v = m.v[i];
        const FxMat& fx = bfx[m.vb[i]];
        int32_t x = (int32_t)(((int64_t)fx.r[0][0] * v.x + (int64_t)fx.r[0][1] * v.y + (int64_t)fx.r[0][2] * v.z) >> 16) + fx.t[0];
        int32_t y = (int32_t)(((int64_t)fx.r[1][0] * v.x + (int64_t)fx.r[1][1] * v.y + (int64_t)fx.r[1][2] * v.z) >> 16) + fx.t[1];
        int32_t z = (int32_t)(((int64_t)fx.r[2][0] * v.x + (int64_t)fx.r[2][1] * v.y + (int64_t)fx.r[2][2] * v.z) >> 16) + fx.t[2];
        s_vx[i] = x; s_vy[i] = y; s_vz[i] = z;
        projectView(x, y, z, &s_sv[i], &s_oc[i]);
    }
    for (int i = 0; i < m.nf; ++i) {
        const MFace& f = m.f[i];
        uint8_t oa = s_oc[f.a], ob = s_oc[f.b], oc = s_oc[f.c];
        uint8_t all = oa & ob & oc;
        if (all & OC_NEAR) continue;
        uint8_t any = oa | ob | oc;
        if (!(any & OC_NEAR) && (all & (OC_L | OC_R | OC_T | OC_B))) continue;
        ++g_frame.faces;
        uint16_t color = 0;
        int mode = forcedMode;
        if (lit) {
            int b = m.vb[f.a];
            int shade;
            if (f.flags & F_EMISSIVE) shade = 13;
            else {
                int32_t d = (f.nx * lx[b] + f.ny * ly[b] + f.nz * lz[b]) >> 14;
                int32_t du = (f.nx * ux[b] + f.ny * uy[b] + f.nz * uz[b]) >> 14;
                int32_t s = s_ambQ8 + ((s_keyQ8 * (d > 0 ? d : 0)) >> 14) + ((s_skyQ8 * (du + 16384)) >> 15);
                shade = clampi(s >> 8, 0, 15);
                if (f.flags & F_DARK) shade >>= 1;
            }
            color = mats[f.mat] ? mats[f.mat]->c[shade] : 0xF81E;
            mode = (f.flags & F_GLASS) ? raster::M_GLASS : raster::M_SOLID;
        }
        bool dbl = (f.flags & F_DOUBLE) != 0;
        if (any & (OC_NEAR | OC_GUARD)) {
            CV cv[3];
            const uint16_t idx[3] = {f.a, f.b, f.c};
            for (int k = 0; k < 3; ++k) {
                cv[k].x = (float)s_vx[idx[k]] * (1.0f / 1024.0f);
                cv[k].y = (float)s_vy[idx[k]] * (1.0f / 1024.0f);
                cv[k].z = (float)s_vz[idx[k]] * (1.0f / 1024.0f);
            }
            clipAndDraw(cv, 3, color, mode, dbl);
            continue;
        }
        const raster::SV& A = s_sv[f.a];
        const raster::SV& B = s_sv[f.b];
        const raster::SV& C = s_sv[f.c];
        int32_t cross = (B.x - A.x) * (C.y - A.y) - (B.y - A.y) * (C.x - A.x);
        if (cross >= 0 && !dbl) { ++g_frame.facesBack; continue; }
        raster::triangle(A, B, C, color, mode);
    }
}

void drawLine3D(const Vec3& a, const Vec3& b, uint16_t color) {
    Vec3 va = s_cam.view.transform(a), vb = s_cam.view.transform(b);
    const float nz = NEAR_Z + 0.01f;
    if (va.z < nz && vb.z < nz) return;
    if (va.z < nz) { float t = (nz - va.z) / (vb.z - va.z); va = va + (vb - va) * t; }
    if (vb.z < nz) { float t = (nz - vb.z) / (va.z - vb.z); vb = vb + (va - vb) * t; }
    raster::SV sa, sb;
    float f = s_cam.focal;
    float ia = 1.0f / va.z, ib = 1.0f / vb.z;
    float ax = s_cam.cx + f * va.x * ia, ay = s_cam.cy - f * va.y * ia;
    float bx = s_cam.cx + f * vb.x * ib, by = s_cam.cy - f * vb.y * ib;
    if ((ax < 0 && bx < 0) || (ay < 0 && by < 0) || (ax > s_W && bx > s_W) || (ay > s_H && by > s_H)) return;
    if (ax < -400 || ax > 720 || bx < -400 || bx > 720 || ay < -400 || ay > 620 || by < -400 || by > 620) return;
    sa.x = (int32_t)(ax * 16); sa.y = (int32_t)(ay * 16); sa.w = (int32_t)(16776960.0f * NEAR_Z * ia);
    sb.x = (int32_t)(bx * 16); sb.y = (int32_t)(by * 16); sb.w = (int32_t)(16776960.0f * NEAR_Z * ib);
    raster::line(sa, sb, color);
}

void drawLines(const Vec3* pts, int np, const uint8_t* ia, const uint8_t* ib, int nl, uint16_t color,
               const uint16_t* lineColor, int width) {
    if (np > 128) np = 128;
    raster::SV sv[128];
    uint8_t ok[128];
    const float f = s_cam.focal;
    for (int i = 0; i < np; ++i) {
        Vec3 v = s_cam.view.transform(pts[i]);
        ok[i] = 0;
        if (v.z < NEAR_Z + 0.05f) continue;
        float iz = 1.0f / v.z;
        float x = s_cam.cx + f * v.x * iz, y = s_cam.cy - f * v.y * iz;
        if (x < -300 || x > 620 || y < -300 || y > 540) continue;
        sv[i].x = (int32_t)(x * 16); sv[i].y = (int32_t)(y * 16);
        sv[i].w = (int32_t)(16776960.0f * NEAR_Z * iz);
        ok[i] = 1;
    }
    for (int k = 0; k < nl; ++k) {
        int a = ia[k], b = ib[k];
        if (a >= np || b >= np || !ok[a] || !ok[b]) continue;
        raster::line(sv[a], sv[b], lineColor ? lineColor[k] : color, width);
    }
}

void drawFloorPoly(const Vec3* pts, int n, uint16_t color, int mode) {
    if (n < 3 || n > 10) return;
    CV cv[10];
    for (int i = 0; i < n; ++i) {
        Vec3 v = s_cam.view.transform(pts[i]);
        cv[i].x = v.x; cv[i].y = v.y; cv[i].z = v.z;
    }
    clipAndDraw(cv, n, color, mode, true);
}

bool projectPoint(const Vec3& p, float* sx, float* sy, uint16_t* depth16, float* pxPerMeter) {
    Vec3 v = s_cam.view.transform(p);
    if (v.z < NEAR_Z) return false;
    float iz = 1.0f / v.z;
    *sx = s_cam.cx + s_cam.focal * v.x * iz;
    *sy = s_cam.cy - s_cam.focal * v.y * iz;
    if (depth16) {
        float d = 65535.0f * NEAR_Z * iz;
        *depth16 = (uint16_t)(d > 65000.0f ? 65000.0f : d);
    }
    if (pxPerMeter) *pxPerMeter = s_cam.focal * iz;
    return true;
}

// -------------------------------------------------------------- the floor
// Perspective-correct plane rendering: without camera roll every screen row
// maps to a line of constant view depth on the floor, so texture coordinates
// step linearly along the row and the depth is constant per row.
void drawFloor(const FloorTexture& tex) {
    const Camera& c = s_cam;
    if (c.eye.y <= 0.05f) return;
    const float invF = 1.0f / c.focal;
    uint16_t* colBase = raster::g_rt.color;
    uint16_t* zBase = raster::g_rt.depth;
    for (int y = 0; y < s_H; ++y) {
        float dy = -((float)y + 0.5f - c.cy) * invF;
        float dirY = c.up.y * dy + c.fwd.y;
        if (dirY > -0.004f) continue;
        float t = -c.eye.y / dirY;
        if (t > 110.0f) continue;
        // world point at pixel x = 0.5
        float dx0 = (0.5f - c.cx) * invF;
        float px = c.eye.x + t * (c.fwd.x + c.up.x * dy + c.right.x * dx0);
        float pz = c.eye.z + t * (c.fwd.z + c.up.z * dy + c.right.z * dx0);
        float sx = t * c.right.x * invF, sz = t * c.right.z * invF;
        // footprint for mip selection (horizontal + to next row)
        float dyn = dy - invF;
        float dirYn = c.up.y * dyn + c.fwd.y;
        float tn = dirYn < -0.004f ? -c.eye.y / dirYn : t * 2.0f;
        float vstep = (tn - t) * fsqrt(c.fwd.x * c.fwd.x + c.fwd.z * c.fwd.z);
        float hstep = fsqrt(sx * sx + sz * sz);
        float fp = (vstep > hstep ? vstep : hstep) / tex.texel;
        int L = fp < 1.7f ? 0 : (fp < 3.4f ? 1 : 2);
        float texelL = tex.texel * (float)(1 << L);
        int TW = tex.w[L], TH = tex.h[L];
        float u0 = (px - tex.x0) / texelL, v0 = (pz - tex.z0) / texelL;
        float du = sx / texelL, dv = sz / texelL;
        // clip span to texture rectangle: 0 <= u0 + du*x < TW, same for v
        float xa = 0.0f, xb = (float)s_W;
        const float eps = 0.001f;
        if (du > eps) { xa = fmax_(xa, (0.0f - u0) / du); xb = fmin_(xb, ((float)TW - 0.01f - u0) / du); }
        else if (du < -eps) { xa = fmax_(xa, ((float)TW - 0.01f - u0) / du); xb = fmin_(xb, (0.0f - u0) / du); }
        else if (u0 < 0 || u0 >= TW) continue;
        if (dv > eps) { xa = fmax_(xa, (0.0f - v0) / dv); xb = fmin_(xb, ((float)TH - 0.01f - v0) / dv); }
        else if (dv < -eps) { xa = fmax_(xa, ((float)TH - 0.01f - v0) / dv); xb = fmin_(xb, (0.0f - v0) / dv); }
        else if (v0 < 0 || v0 >= TH) continue;
        int xs = (int)(xa + 0.999f), xe = (int)xb;
        if (xs < 0) xs = 0;
        if (xe > s_W) xe = s_W;
        if (xs >= xe) continue;
        int32_t u = (int32_t)((u0 + du * (float)xs) * 65536.0f);
        int32_t v = (int32_t)((v0 + dv * (float)xs) * 65536.0f);
        int32_t dU = (int32_t)(du * 65536.0f), dV = (int32_t)(dv * 65536.0f);
        float dd = 65535.0f * NEAR_Z / t;
        uint16_t d16 = (uint16_t)(dd > 65000.0f ? 65000.0f : dd);
        uint16_t* cp = colBase + y * s_W;
        uint16_t* zp = zBase + y * s_W;
        const uint16_t* tx = tex.level[L];
        for (int x = xs; x < xe; ++x) {
            int tu = u >> 16, tv = v >> 16;
            if ((unsigned)tu >= (unsigned)TW) tu = tu < 0 ? 0 : TW - 1;
            if ((unsigned)tv >= (unsigned)TH) tv = tv < 0 ? 0 : TH - 1;
            cp[x] = tx[tv * TW + tu];
            zp[x] = d16;
            u += dU; v += dV;
        }
        raster::g_stats.pixels += xe - xs;
    }
}

} // namespace gfx
