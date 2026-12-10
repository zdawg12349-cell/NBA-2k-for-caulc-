// RetroHoops45 - host tool: renders test scenes to PNG (visual verification)
//   rh45_host scene <out.png> [cam 0..3]
#include "engine/renderer.h"
#include "engine/font.h"
#include "entities/stadium.h"
#include "entities/hoop.h"
#include "entities/player_model.h"
#include "animation/skeleton.h"
#include "animation/animator.h"
#include "gameplay/court.h"
#include "gameplay/net.h"
#include "teams/teams.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

namespace hostshot { bool savePng(const char* path, const uint16_t* fb, int w, int h, int scale); }

using namespace m3d;

static uint16_t s_color[320 * 240];
static uint16_t s_depth[320 * 240];

static int sceneShot(const char* out, int camMode) {
    stadium::build(0, 5, stadium::Q_HIGH);
    hoop::build(0);
    ballmodel::build();
    net::Net nets[2];
    net::init(nets[0], court::basketPos(0));
    net::init(nets[1], court::basketPos(1));

    teams::Uniform uh = teams::uniform(0, true), ua = teams::uniform(5, false);
    pmodel::Look lh, la, lr;
    teams::RGB band = {255, 255, 255};
    pmodel::makePlayerLook(lh, uh, 2, 0, band);
    pmodel::makePlayerLook(la, ua, 4, 0, band);
    pmodel::makeRefereeLook(lr, 1, 1);
    pmodel::BodySpec sp; sp.number = 23;
    gfx::SkinMesh mh = pmodel::buildMesh(sp, true);
    sp.number = 7; sp.hair = pmodel::H_TALL; sp.build = pmodel::B_STRONG;
    gfx::SkinMesh ma = pmodel::buildMesh(sp, true);
    pmodel::BodySpec rs; rs.referee = true; rs.hair = pmodel::H_BALD;
    gfx::SkinMesh mr = pmodel::buildMesh(rs, true);

    gfx::Camera cam;
    cam.vw = 320; cam.vh = 240;
    if (camMode == 0) cam.lookAt(Vec3(4.0f, 9.5f, 21.0f), Vec3(4.0f, 1.0f, 0.0f));
    else if (camMode == 1) cam.lookAt(Vec3(6.0f, 2.6f, 4.5f), Vec3(10.5f, 1.4f, 0.0f));
    else if (camMode == 2) cam.lookAt(Vec3(court::BASKET_X - 4.0f, 3.8f, 0.6f), court::basketPos(1));
    else cam.lookAt(Vec3(9.2f, 1.6f, 2.6f), Vec3(9.2f, 1.1f, 0.0f));
    gfx::beginFrame(cam, s_color, s_depth, 320, 240);
    gfx::setLight(Vec3(0.25f, 0.9f, 0.35f), 0.40f, 0.55f, 0.22f);
    gfx::clearBackground(0x10A4, 0x2126);
    stadium::renderFloor();
    stadium::renderStatic();
    hoop::renderOpaque();

    // players in a few test poses
    struct P { Vec3 pos; float face; const gfx::SkinMesh* m; const pmodel::Look* l; int pose; } ps[] = {
        {Vec3(9.2f, 0, 0.0f), PI * 0.5f, &mh, &lh, 1},
        {Vec3(10.4f, 0, 0.3f), -PI * 0.5f, &ma, &la, 2},
        {Vec3(7.0f, 0, -2.5f), PI * 0.8f, &mh, &lh, 0},
        {Vec3(5.5f, 0, 2.0f), PI * 0.3f, &ma, &la, 3},
        {Vec3(8.0f, 0, 5.8f), PI, &mr, &lr, 0},
    };
    for (unsigned i = 0; i < sizeof(ps) / sizeof(ps[0]); ++i) {
        anim::Pose pose; anim::neutral(pose);
        using namespace anim;
        if (ps[i].pose == 1) { // jumpshot set point
            pose.rot[R_UARM][0] = -2.6f; pose.rot[R_FARM][0] = -1.6f; pose.rot[R_HAND][0] = 0.6f;
            pose.rot[L_UARM][0] = -2.3f; pose.rot[L_UARM][2] = -0.3f; pose.rot[L_FARM][0] = -1.5f;
            pose.rot[L_THIGH][0] = -0.3f; pose.rot[L_SHIN][0] = 0.4f; pose.rot[R_THIGH][0] = -0.2f; pose.rot[R_SHIN][0] = 0.3f;
        } else if (ps[i].pose == 2) { // defensive stance, hands up
            pose.root.y = -0.14f; pose.rot[CHEST][0] = 0.25f;
            pose.rot[L_THIGH][0] = -0.6f; pose.rot[L_THIGH][2] = 0.25f; pose.rot[L_SHIN][0] = 0.9f; pose.rot[L_FOOT][0] = -0.3f;
            pose.rot[R_THIGH][0] = -0.6f; pose.rot[R_THIGH][2] = -0.25f; pose.rot[R_SHIN][0] = 0.9f; pose.rot[R_FOOT][0] = -0.3f;
            pose.rot[L_UARM][0] = -2.8f; pose.rot[L_FARM][0] = -0.2f; pose.rot[R_UARM][0] = -1.2f; pose.rot[R_UARM][2] = -0.9f; pose.rot[R_FARM][0] = -0.6f;
        } else if (ps[i].pose == 3) { // running stride
            pose.rot[CHEST][0] = 0.18f;
            pose.rot[L_THIGH][0] = -0.9f; pose.rot[L_SHIN][0] = 0.6f; pose.rot[R_THIGH][0] = 0.5f; pose.rot[R_SHIN][0] = 1.3f;
            pose.rot[L_UARM][0] = 0.7f; pose.rot[L_FARM][0] = -1.4f; pose.rot[R_UARM][0] = -0.8f; pose.rot[R_FARM][0] = -1.5f;
        } else {
            pose.rot[L_UARM][2] = 0.12f; pose.rot[R_UARM][2] = -0.12f; pose.rot[L_FARM][0] = -0.2f; pose.rot[R_FARM][0] = -0.2f;
        }
        Mat34 world = Mat34::translation(ps[i].pos) * Mat34::rotY(ps[i].face);
        Mat34 bones[NUM_BONES];
        computeMatrices(pose, world, bones);
        pmodel::draw(*ps[i].m, bones, *ps[i].l, true);
    }
    Mat34 ori = Mat34::identity();
    ballmodel::draw(Vec3(9.9f, 3.3f, 0.1f), ori, true);
    stadium::renderCrowd(0.3f);
    hoop::renderNet(nets[0]);
    hoop::renderNet(nets[1]);
    hoop::renderGlass();
    font::textShadow(4, 4, "RETRO HOOPS 45 - RENDER TEST", 0xFFFF, 0);
    char buf[96];
    snprintf(buf, sizeof(buf), "TRIS %u PIX %u CROWD %u", (unsigned)raster::g_stats.tris, (unsigned)raster::g_stats.pixels,
             (unsigned)stadium::crowdCount());
    font::textShadow(4, 230, buf, 0xFFE0, 0);
    hostshot::savePng(out, s_color, 320, 240, 2);
    printf("arena %u / %u bytes, crowd mem %u, tex %u\n", (unsigned)gfx::arenaUsed(), (unsigned)gfx::arenaCapacity(),
           (unsigned)stadium::crowdMemoryBytes(), (unsigned)stadium::textureMemoryBytes());
    return 0;
}


// Contact sheet: 8 x 6 cells, clip 'first'.. at normalised time t (or several
// times of one clip when 'one' >= 0).
static int clipSheet(const char* out, int first, float tFixed, int one) {
    const int CW = 160, CH = 160, COLS = 8, ROWS = 6;
    static uint16_t sheet[CW * COLS * CH * ROWS];
    static uint16_t cc[CW * CH], cd[CW * CH];
    teams::Uniform uh = teams::uniform(0, true);
    pmodel::Look lh; teams::RGB band = {255, 255, 255};
    pmodel::makePlayerLook(lh, uh, 2, 0, band);
    pmodel::BodySpec sp; sp.number = 23;
    gfx::SkinMesh mh = pmodel::buildMesh(sp, true);
    for (int cell = 0; cell < COLS * ROWS; ++cell) {
        int clip = one >= 0 ? one : first + cell;
        float t = one >= 0 ? (float)cell / (COLS * ROWS - 1) : tFixed;
        if (clip >= NUM_CLIPS) break;
        gfx::Camera cam; cam.vw = CW; cam.vh = CH; cam.fovY = 0.8f;
        // three-quarter view from the player's front-right
        cam.lookAt(Vec3(-1.7f, 1.25f, 2.3f), Vec3(0, 1.0f, 0));
        gfx::beginFrame(cam, cc, cd, CW, CH);
        gfx::clearBackground(0x3186, 0x5AEB);
        Vec3 g[4] = {Vec3(-1.5f, 0, -1.5f), Vec3(-1.5f, 0, 1.5f), Vec3(1.5f, 0, 1.5f), Vec3(1.5f, 0, -1.5f)};
        gfx::drawFloorPoly(g, 4, 0x8C50 & raster::SCENE_MASK, raster::M_SOLID);
        anim::Pose pose;
        anim::sampleClip(clip, t, false, pose);
        Mat34 bones[anim::NUM_BONES];
        anim::computeMatrices(pose, Mat34::identity(), bones);
        pmodel::draw(mh, bones, lh, true);
        char buf[40];
        snprintf(buf, sizeof(buf), "%s", anim::clipName(clip));
        font::textShadow(2, 2, buf, 0xFFFF, 0);
        snprintf(buf, sizeof(buf), "T %.2f", t);
        font::textShadow(2, CH - 9, buf, 0xFFE0, 0);
        int cx = (cell % COLS) * CW, cy = (cell / COLS) * CH;
        for (int y = 0; y < CH; ++y)
            for (int x = 0; x < CW; ++x) sheet[(cy + y) * CW * COLS + cx + x] = cc[y * CW + x];
    }
    hostshot::savePng(out, sheet, CW * COLS, CH * ROWS, 1);
    return 0;
}

int main(int argc, char** argv) {
    if (argc >= 3 && !strcmp(argv[1], "scene")) return sceneShot(argv[2], argc > 3 ? atoi(argv[3]) : 0);
    if (argc >= 3 && !strcmp(argv[1], "clips"))
        return clipSheet(argv[2], argc > 3 ? atoi(argv[3]) : 0, argc > 4 ? (float)atof(argv[4]) : 0.5f, argc > 5 ? atoi(argv[5]) : -1);
    printf("usage: rh45_host scene <out.png> [cam]\n");
    return 1;
}
