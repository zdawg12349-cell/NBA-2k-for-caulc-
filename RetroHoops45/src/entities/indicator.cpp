// RetroHoops45 - player indicator ring
#include "indicator.h"
#include "../engine/renderer.h"
#include <stdlib.h>

using namespace m3d;
using namespace gfx;

namespace indicator {

static Mesh s_core, s_glow;
static Ramp s_ramp[KINDS][2];                     // [kind][core, glow]
static const Ramp* s_tab[KINDS][2][MAX_MATS];
static bool s_built = false;

static const float R_IN = 0.47f, R_OUT = 0.56f;   // crisp ring (m, at body scale 1)
static const int SEG = 24;

// base colours: core and glow for each kind
// (the halo is blended 50 % over the floor, so a pale halo lifts the ring off the warm wood)
static const uint8_t COL[KINDS][2][3] = {
    {{255, 222, 40}, {255, 250, 210}},             // ball handler: bright gold, pale halo
    {{30, 196, 255}, {200, 240, 255}},             // controlled player: cyan, pale halo
};

static uint16_t pack(int r, int g, int b) {
    r = r < 0 ? 0 : (r > 255 ? 255 : r); g = g < 0 ? 0 : (g > 255 ? 255 : g); b = b < 0 ? 0 : (b > 255 ? 255 : b);
    return (uint16_t)((((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)) & raster::SCENE_MASK);
}

static void band(MeshBuilder* mb, float r0, float r1) {
    for (int i = 0; i < SEG; ++i) {
        float a0 = TWO_PI * (float)i / (float)SEG, a1 = TWO_PI * (float)(i + 1) / (float)SEG;
        int v0 = mb->vert(Vec3(fsin(a0) * r0, 0, fcos(a0) * r0));
        int v1 = mb->vert(Vec3(fsin(a0) * r1, 0, fcos(a0) * r1));
        int v2 = mb->vert(Vec3(fsin(a1) * r1, 0, fcos(a1) * r1));
        int v3 = mb->vert(Vec3(fsin(a1) * r0, 0, fcos(a1) * r0));
        mb->quad(v0, v1, v2, v3, 0, F_EMISSIVE | F_DOUBLE);
    }
}

void build() {
    MeshBuilder* mb = (MeshBuilder*)malloc(sizeof(MeshBuilder));
    if (!mb) { s_built = false; return; }
    // crisp ring + a chevron in front (model +z = facing direction)
    mb->begin();
    band(mb, R_IN, R_OUT);
    int a = mb->vert(Vec3(-0.12f, 0, R_OUT + 0.04f));
    int b = mb->vert(Vec3(0.12f, 0, R_OUT + 0.04f));
    int c = mb->vert(Vec3(0.0f, 0, R_OUT + 0.21f));
    mb->tri(a, b, c, 0, F_EMISSIVE | F_DOUBLE);
    s_core = mb->build();
    // soft halo on both sides of the ring
    mb->begin();
    band(mb, R_IN - 0.06f, R_IN);
    band(mb, R_OUT, R_OUT + 0.09f);
    s_glow = mb->build();
    free(mb);
    for (int k = 0; k < KINDS; ++k)
        for (int j = 0; j < 2; ++j) {
            s_ramp[k][j] = makeRampFlat(COL[k][j][0], COL[k][j][1], COL[k][j][2]);
            for (int i = 0; i < MAX_MATS; ++i) s_tab[k][j][i] = &s_ramp[k][j];
        }
    s_built = true;
}

void draw(const Vec3& feet, float facing, float scale, int kind, float t) {
    if (!s_built || kind < 0 || kind >= KINDS) return;
    // gentle pulse: the ring breathes and the glow brightens
    const float pulse = 0.5f + 0.5f * fsin(t * 6.0f);
    const float s = scale * (1.0f + 0.035f * pulse);
    const uint8_t* cc = COL[kind][0];
    const uint8_t* gc = COL[kind][1];
    const float k = 0.85f + 0.25f * pulse;
    s_ramp[kind][0].c[13] = pack((int)(cc[0] * k), (int)(cc[1] * k), (int)(cc[2] * k));
    s_ramp[kind][1].c[13] = pack((int)(gc[0] * k), (int)(gc[1] * k), (int)(gc[2] * k));
    Mat34 w = Mat34::translation(Vec3(feet.x, 0.012f, feet.z)) * Mat34::rotY(facing) * Mat34::scale(s, 1.0f, s);
    drawMeshMode(s_glow, w, s_tab[kind][1], raster::M_DECAL_GLOW);
    drawMeshMode(s_core, w, s_tab[kind][0], raster::M_DECAL);
}

} // namespace indicator
