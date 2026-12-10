// RetroHoops45 - basket structures, net drawing and the ball model
#include "hoop.h"
#include "../gameplay/court.h"
#include "../teams/teams.h"
#include <stdlib.h>

using namespace m3d;
using namespace gfx;

namespace hoop {

enum { M_PAD, M_STEEL, M_GLASS, M_FRAME, M_RIM, M_DARK, M_PADTOP, M_COUNT };
static Ramp s_ramps[M_COUNT];
static const Ramp* s_tab[MAX_MATS];
static Mesh s_opaque, s_glass, s_rim[2];
static uint8_t s_netA[net::NODES * 3], s_netB[net::NODES * 3];
static int16_t s_netDir[net::NODES * 3][2];    // horizontal direction of each cord from the rim axis, Q14
static int s_netLines = 0;
static uint16_t s_netColor;
static uint16_t s_netShade[4];                 // back .. front of the net

void build(int home) {
    teams::RGB p = teams::primary(home);
    s_ramps[M_PAD] = makeRamp(p.r, p.g, p.b);
    s_ramps[M_PADTOP] = makeRamp(p.r * 3 / 4, p.g * 3 / 4, p.b * 3 / 4);
    s_ramps[M_STEEL] = makeRamp(70, 74, 82);
    s_ramps[M_GLASS] = makeRampFlat(150, 196, 220);
    s_ramps[M_FRAME] = makeRamp(240, 240, 236);
    s_ramps[M_RIM] = makeRamp(244, 92, 18);
    s_ramps[M_DARK] = makeRamp(26, 26, 30);
    for (int i = 0; i < MAX_MATS; ++i) s_tab[i] = &s_ramps[i < M_COUNT ? i : M_STEEL];
    s_netColor = (uint16_t)(0xF79E & raster::SCENE_MASK);
    for (int k = 0; k < 4; ++k) {
        // cords on the far side of the net read darker, which shows its shape
        float sh = 0.52f + 0.16f * (float)k;
        int r = (int)(31.0f * sh), g = (int)(62.0f * sh), b = (int)(30.0f * sh);
        s_netShade[k] = (uint16_t)(((r << 11) | (g << 5) | b) & raster::SCENE_MASK);
    }

    MeshBuilder* mb = (MeshBuilder*)malloc(sizeof(MeshBuilder));
    if (!mb) return;
    const float HL = court::HALF_LEN, BF = court::BOARD_FACE, BT = court::BOARD_THICK;
    // ---- opaque parts, both baskets
    mb->begin();
    for (int h = 0; h < 2; ++h) {
        float s = court::hoopSign(h);
        auto X = [s](float a, float b, float* lo, float* hi) { float x0 = s * a, x1 = s * b; *lo = fmin_(x0, x1); *hi = fmax_(x0, x1); };
        float a, b;
        int padF[6] = {M_PAD, M_PAD, M_DARK, M_PADTOP, M_PAD, M_PAD};
        X(HL + 0.9f, HL + 2.2f, &a, &b);  mb->box(Vec3(a, 0, -0.75f), Vec3(b, 1.1f, 0.75f), M_PAD, 0, padF);
        X(HL + 1.25f, HL + 1.6f, &a, &b); mb->box(Vec3(a, 1.1f, -0.15f), Vec3(b, 3.62f, 0.15f), M_STEEL);
        X(HL + 1.22f, HL + 1.63f, &a, &b); mb->box(Vec3(a, 1.1f, -0.18f), Vec3(b, 2.3f, 0.18f), M_PAD);
        X(BF + BT, HL + 1.45f, &a, &b);   mb->box(Vec3(a, 3.35f, -0.15f), Vec3(b, 3.62f, 0.15f), M_STEEL);
        X(BF + BT, HL + 1.3f, &a, &b);    mb->box(Vec3(a, 2.98f, -0.07f), Vec3(b, 3.10f, 0.07f), M_STEEL);
        // glass frame (white border, sticks out slightly front and back)
        X(BF - 0.004f, BF + BT + 0.004f, &a, &b);
        mb->box(Vec3(a, court::BOARD_TOP - 0.05f, -court::BOARD_HALF_W), Vec3(b, court::BOARD_TOP, court::BOARD_HALF_W), M_FRAME);
        mb->box(Vec3(a, court::BOARD_BOTTOM, -court::BOARD_HALF_W), Vec3(b, court::BOARD_BOTTOM + 0.05f, court::BOARD_HALF_W), M_FRAME);
        mb->box(Vec3(a, court::BOARD_BOTTOM, -court::BOARD_HALF_W), Vec3(b, court::BOARD_TOP, -court::BOARD_HALF_W + 0.05f), M_FRAME);
        mb->box(Vec3(a, court::BOARD_BOTTOM, court::BOARD_HALF_W - 0.05f), Vec3(b, court::BOARD_TOP, court::BOARD_HALF_W), M_FRAME);
        // shooter's square: 0.61 x 0.457, bottom at rim height, on the front face
        X(BF - 0.006f, BF - 0.002f, &a, &b);
        const float sq0 = court::RIM_H + 0.02f, sq1 = sq0 + 0.457f, hw = 0.305f, t = 0.045f;
        mb->box(Vec3(a, sq1 - t, -hw), Vec3(b, sq1, hw), M_FRAME);
        mb->box(Vec3(a, sq0, -hw), Vec3(b, sq0 + t, hw), M_FRAME);
        mb->box(Vec3(a, sq0, -hw), Vec3(b, sq1, -hw + t), M_FRAME);
        mb->box(Vec3(a, sq0, hw - t), Vec3(b, sq1, hw), M_FRAME);
        // padding along the bottom edge of the board
        X(BF - 0.035f, BF + BT + 0.035f, &a, &b);
        mb->box(Vec3(a, court::BOARD_BOTTOM - 0.07f, -0.96f), Vec3(b, court::BOARD_BOTTOM + 0.01f, 0.96f), M_PAD);
    }
    s_opaque = mb->build();
    // ---- rims: bracket + ring, separate so they can flex on their breakaway hinge
    for (int h = 0; h < 2; ++h) {
        float s = court::hoopSign(h);
        float a = fmin_(s * (court::BASKET_X + court::RIM_RC), s * BF), b = fmax_(s * (court::BASKET_X + court::RIM_RC), s * BF);
        mb->begin();
        mb->box(Vec3(a, court::RIM_H - 0.07f, -0.06f), Vec3(b, court::RIM_H - 0.006f, 0.06f), M_RIM);
        mb->torus(court::basketPos(h), court::RIM_RC, 0.0165f, 16, 4, M_RIM);
        s_rim[h] = mb->build();
    }
    // ---- glass (blended, drawn last)
    mb->begin();
    for (int h = 0; h < 2; ++h) {
        float s = court::hoopSign(h);
        float a = fmin_(s * BF, s * (BF + BT)), b = fmax_(s * BF, s * (BF + BT));
        int gf[6] = {M_GLASS, M_GLASS, -1, -1, -1, -1};
        mb->box(Vec3(a, court::BOARD_BOTTOM + 0.05f, -court::BOARD_HALF_W + 0.05f),
                Vec3(b, court::BOARD_TOP - 0.05f, court::BOARD_HALF_W - 0.05f), M_GLASS, F_GLASS, gf);
    }
    s_glass = mb->build();
    for (int i = 0; i < s_glass.nf; ++i) s_glass.f[i].flags |= F_GLASS | F_DOUBLE;
    free(mb);

    // ---- net line topology: diamond cords + hooks to the ring
    net::Net tmp;
    net::init(tmp, Vec3(0, 3, 0));
    s_netLines = 0;
    for (int k = 0; k < tmp.ncons && s_netLines < net::NODES * 3; ++k) {
        s_netA[s_netLines] = tmp.ca[k]; s_netB[s_netLines] = tmp.cb[k]; ++s_netLines;
    }
    for (int c = 0; c < net::COLS; ++c) {
        s_netA[s_netLines] = (uint8_t)c; s_netB[s_netLines] = (uint8_t)((c + 1) % net::COLS); ++s_netLines;
    }
    for (int k = 0; k < s_netLines; ++k) {
        Vec3 m = (tmp.pos[s_netA[k]] + tmp.pos[s_netB[k]]) * 0.5f - tmp.center;
        float l = fsqrt(m.x * m.x + m.z * m.z);
        if (l < 1e-4f) l = 1e-4f;
        s_netDir[k][0] = (int16_t)(m.x / l * 16383.0f);
        s_netDir[k][1] = (int16_t)(m.z / l * 16383.0f);
    }
}

void renderOpaque() { drawMesh(s_opaque, Mat34::identity(), s_tab); }

void renderRim(int h, float flex) {
    if (flex == 0) { drawMesh(s_rim[h], Mat34::identity(), s_tab); return; }
    // rotate about the hinge at the board: + flex dips the front of the ring
    const float s = court::hoopSign(h);
    const Vec3 hinge(s * court::BOARD_FACE, court::RIM_H, 0);
    Mat34 w = Mat34::translation(hinge) * Mat34::rotZ(s * flex) * Mat34::translation(hinge * -1.0f);
    drawMesh(s_rim[h], w, s_tab);
}

void renderRims(const net::Net* nets) {
    for (int h = 0; h < 2; ++h) renderRim(h, nets ? net::rimFlex(nets[h]) : 0.0f);
}
void renderGlass() { drawMesh(s_glass, Mat34::identity(), s_tab); }
void renderNet(const net::Net& n) {
    float sx, sy, ppm;
    uint16_t d;
    if (!projectPoint(n.center - Vec3(0, net::LENGTH * 0.5f, 0), &sx, &sy, &d, &ppm)) return;
    if (sx < -160 || sx > 480 || sy < -160 || sy > 400) return;
    // shade each cord by which side of the net it is on, seen from the camera
    const Camera& cam = camera();
    float ex = cam.eye.x - n.center.x, ez = cam.eye.z - n.center.z;
    float el = fsqrt(ex * ex + ez * ez);
    if (el < 1e-3f) el = 1e-3f;
    const int32_t cx = (int32_t)(ex / el * 16383.0f), cz = (int32_t)(ez / el * 16383.0f);
    uint16_t col[net::NODES * 3];
    for (int k = 0; k < s_netLines; ++k) {
        int32_t dot = (s_netDir[k][0] * cx + s_netDir[k][1] * cz) >> 14;   // -16383..16383
        int lv = ((dot + 16384) * 4) >> 15;
        col[k] = s_netShade[lv > 3 ? 3 : (lv < 0 ? 0 : lv)];
    }
    // up close the cords get two pixels so the motion reads clearly
    int width = ppm * net::LENGTH > 64.0f ? 2 : 1;
    drawLines(n.pos, net::NODES, s_netA, s_netB, s_netLines, s_netColor, col, width);
}

} // namespace hoop

// ===================================================================== ball
namespace ballmodel {

static Ramp s_r[2];
static const Ramp* s_t[MAX_MATS];
static Mesh s_mesh;
// seams: two meridians + equator, drawn as lines in ball space
static const int SEG = 12;
static Vec3 s_seam[SEG * 3];
static uint8_t s_sa[SEG * 3], s_sb[SEG * 3];

void build() {
    s_r[0] = makeRamp(214, 98, 32);
    s_r[1] = makeRamp(40, 22, 14);
    for (int i = 0; i < MAX_MATS; ++i) s_t[i] = &s_r[i == 1 ? 1 : 0];
    MeshBuilder* mb = (MeshBuilder*)malloc(sizeof(MeshBuilder));
    if (!mb) return;
    mb->begin();
    mb->sphere(Vec3(0, 0, 0), court::BALL_R, 6, 10, 0);
    s_mesh = mb->build();
    free(mb);
    const float r = court::BALL_R * 1.02f;
    for (int i = 0; i < SEG; ++i) {
        float a = TWO_PI * (float)i / (float)SEG;
        s_seam[i] = Vec3(fcos(a) * r, 0, fsin(a) * r);               // equator
        s_seam[SEG + i] = Vec3(fcos(a) * r, fsin(a) * r, 0);         // meridian 1
        s_seam[2 * SEG + i] = Vec3(0, fsin(a) * r, fcos(a) * r);     // meridian 2
        for (int k = 0; k < 3; ++k) { s_sa[k * SEG + i] = (uint8_t)(k * SEG + i); s_sb[k * SEG + i] = (uint8_t)(k * SEG + (i + 1) % SEG); }
    }
}

void spinOrientation(Mat34& R, const Vec3& w, float dt) {
    // R' = (I + [w]x dt) R, then Gram-Schmidt to stay orthonormal
    Vec3 c0(R.m[0][0], R.m[1][0], R.m[2][0]), c1(R.m[0][1], R.m[1][1], R.m[2][1]);
    Vec3 wd = w * dt;
    c0 = c0 + wd.cross(c0);
    c1 = c1 + wd.cross(c1);
    c0 = c0.norm();
    c1 = (c1 - c0 * c0.dot(c1)).norm();
    Vec3 c2 = c0.cross(c1);
    R.m[0][0] = c0.x; R.m[1][0] = c0.y; R.m[2][0] = c0.z;
    R.m[0][1] = c1.x; R.m[1][1] = c1.y; R.m[2][1] = c1.z;
    R.m[0][2] = c2.x; R.m[1][2] = c2.y; R.m[2][2] = c2.z;
}

void draw(const Vec3& pos, const Mat34& orient, bool shadow) {
    if (shadow) {
        // soft blob straight below, shrinking as the ball rises
        float h = pos.y;
        float r = court::BALL_R * (1.15f - clampf(h / 6.0f, 0, 0.6f));
        Vec3 pts[8];
        for (int i = 0; i < 8; ++i) {
            float a = TWO_PI * (float)i / 8.0f;
            pts[i] = Vec3(pos.x + fcos(a) * r, 0.006f, pos.z - fsin(a) * r);
        }
        drawFloorPoly(pts, 8, 0, raster::M_SHADOW);
    }
    Mat34 w = orient;
    w.setOrigin(pos);
    drawMesh(s_mesh, w, s_t);
    float sx, sy, ppm;
    uint16_t d;
    if (projectPoint(pos, &sx, &sy, &d, &ppm) && ppm * court::BALL_R > 4.0f) {
        Vec3 pts[SEG * 3];
        for (int i = 0; i < SEG * 3; ++i) pts[i] = w.transform(s_seam[i]);
        drawLines(pts, SEG * 3, s_sa, s_sb, SEG * 3, s_r[1].c[6]);
    }
}

} // namespace ballmodel
