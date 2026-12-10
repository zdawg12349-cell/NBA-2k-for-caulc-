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
#include "teams/roster.h"
#include "gameplay/match.h"
#include "gameplay/physics.h"
#include "platform/display.h"
#include "platform/input.h"
#include "platform/nspire_platform.h"
#include "interface/app.h"
#include "interface/hud.h"
#include "system/franchise.h"
#include "system/settings.h"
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
    hoop::renderRims(nets);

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

// Run an AI-vs-AI match and save frames: rh45_host match <prefix> <first_s> <count> <step_s> [cam] [home] [away] [lebon]
static int matchShots(const char* prefix, float first, int count, float step, int camMode, int home, int away, bool lebon) {
    static roster::Player league[roster::LEAGUE_SIZE];
    static game::Match m;
    roster::generateLeague(league, roster::DEFAULT_SEED);
    display::init();
    game::Config cfg;
    cfg.home = home; cfg.away = away;
    cfg.humanTeam = getenv("RH_HUMAN") ? atoi(getenv("RH_HUMAN")) : -1;   // a human side (idle pad) shows the user ring
    cfg.quarterSec = 4 * 60;
    cfg.league = league;
    cfg.seed = 77;
    cfg.quality = getenv("RH_Q") ? atoi(getenv("RH_Q")) : 2;
    cfg.allowLebon = lebon;
    cfg.mode = lebon ? game::MODE_QUICK : game::MODE_FRANCHISE;
    teams::chooseUniforms(home, away, &cfg.homeUniformHome, &cfg.awayUniformHome);
    game::init(m, cfg);
    m.userCam = (uint8_t)camMode;
    float t = 0;
    for (int i = 0; i < count; ++i) {
        float target = first + step * i;
        while (t < target && !m.finished) { game::tick(m); t += phys::TICK; }
        game::render(m, 1.0f);
        if (getenv("RH_HUD")) { hud::Options ho; hud::draw(m, ho); }   // scoreboard + notifications (videos)
        char path[256];
        snprintf(path, sizeof(path), "%s_%02d.png", prefix, i);
        hostshot::savePng(path, display::buffer(), 320, 240, 2);
        printf("%s: t=%.1f q%d %.1f  %d-%d  phase %d  tris %u ball (%.1f %.1f %.1f) mode %d holder %d\n", path, t, m.quarter, m.clock, m.score[0], m.score[1], m.phase,
               (unsigned)raster::g_stats.tris, m.ball.ph.pos.x, m.ball.ph.pos.y, m.ball.ph.pos.z, m.ball.mode, m.ball.holder);
        if (getenv("RH_DUMP")) for (int k = 0; k < 10; ++k) { const game::GPlayer& p = m.pl[m.lineup[k / 5][k % 5]]; printf("   p%d (%.1f %.1f) st %d\n", k, p.pos.x, p.pos.z, p.state); }
    }
    return 0;
}

// Close-up net physics: rh45_host netlab <outdir> [slow]
// Real ball physics with live nets, found with the game's own shot solver:
// swish, rim-in, front-rim miss and a slam. One PNG per 60 Hz tick.
struct NetScenario { const char* name; int kind; };   // kind: 0 swish, 1 rim-in, 2 miss, 3 slam

static bool runShot(const Vec3& from, const phys::ShotPlan& plan, net::Net* nets, int* scored, bool* rim, int maxTicks) {
    phys::BallState b; b.pos = from; b.vel = plan.vel; b.spin = plan.spin;
    phys::ScoreTracker st; phys::World w; w.nets[0] = &nets[0]; w.nets[1] = &nets[1];
    *scored = -1; *rim = false;
    for (int i = 0; i < maxTicks; ++i) {
        phys::StepResult r; phys::step(b, st, w, &r);
        if (r.contacts & (phys::C_RIM)) *rim = true;
        if (r.scoredHoop >= 0) *scored = r.scoredHoop;
    }
    return true;
}

static bool findScenario(int kind, Vec3* from, phys::ShotPlan* plan) {
    const Vec3 rim = court::basketPos(1);
    net::Net nets[2];
    for (int attempt = 0; attempt < 400; ++attempt) {
        float sideZ = -0.6f + 0.003f * (float)attempt;
        *from = Vec3(rim.x - 5.2f, 2.45f, sideZ);
        Vec3 dir = Vec3(rim.x - from->x, 0, rim.z - from->z).norm();
        float off;
        if (kind == 0) off = -0.02f + 0.0002f * (float)attempt;
        else if (kind == 1) off = 0.125f + 0.0004f * (float)(attempt % 150);
        else off = -0.17f - 0.0003f * (float)(attempt % 100);
        Vec3 target = rim + dir * off;
        float ang = (kind == 1 ? 47.0f : 51.0f) * PI / 180.0f;
        if (!phys::solveLaunch(*from, target, ang, 22.0f, plan)) continue;
        net::init(nets[0], court::basketPos(0)); net::init(nets[1], rim);
        int sc; bool touched;
        runShot(*from, *plan, nets, &sc, &touched, 240);
        if (kind == 0 && sc == 1 && !touched) return true;
        if (kind == 1 && sc == 1 && touched) return true;
        if (kind == 2 && sc < 0 && touched) return true;
    }
    return false;
}

static int netLab(const char* outdir, bool slow) {
    stadium::build(0, 5, stadium::Q_HIGH);
    hoop::build(0);
    ballmodel::build();
    const Vec3 rim = court::basketPos(1);
    static const NetScenario sc[] = {{"SWISH", 0}, {"RIM IN", 1}, {"FRONT RIM - NO GOOD", 2}, {"SLAM", 3}};
    char path[512];
    int frameNo = 0;
    for (int s = 0; s < 4; ++s) {
        net::Net nets[2];
        net::init(nets[0], court::basketPos(0));
        net::init(nets[1], rim);
        phys::BallState b;
        Vec3 from;
        phys::ShotPlan plan;
        if (sc[s].kind < 3) {
            if (!findScenario(sc[s].kind, &from, &plan)) { printf("%s: no trajectory found\n", sc[s].name); continue; }
            b.pos = from; b.vel = plan.vel; b.spin = plan.spin;
        } else {
            // the game's dunk: ball driven down through the ring, hands rip the front cords
            b.pos = rim + Vec3(-0.03f, 0.60f, 0.0f);
            b.vel = Vec3(0.25f, -4.2f, 0);
            b.spin = Vec3();
        }
        phys::ScoreTracker st; phys::World w; w.nets[0] = &nets[0]; w.nets[1] = &nets[1];
        Mat34 ori = Mat34::identity();
        bool started = false, pulled = false;
        int after = -1, ticks = 0, netTicks = 0, scored = 0;
        float maxDev = 0;
        while (ticks < 900) {
            phys::StepResult r; phys::step(b, st, w, &r);
            ballmodel::spinOrientation(ori, b.spin, phys::TICK);
            ++ticks;
            if (sc[s].kind == 3 && !pulled && b.pos.y < rim.y + 0.17f) {
                net::dunkPull(nets[1], rim + Vec3(-0.15f, 0.05f, 0.0f), 1.0f);
                pulled = true;
            }
            if (r.scoredHoop == 1) scored = 1;
            if (r.contacts & phys::C_NET) ++netTicks;
            float d = net::maxDeviation(nets[1]); if (d > maxDev) maxDev = d;
            float dist = (b.pos - rim).len();
            if (!started && (dist < 2.2f || sc[s].kind == 3)) started = true;
            if (!started) continue;
            if (after < 0 && (b.pos.y < rim.y - 0.9f || (dist > 1.6f && b.vel.y < 0 && b.pos.y < rim.y))) after = 0;
            if (after >= 0 && ++after > 110) break;
            // render
            gfx::Camera cam; cam.vw = 320; cam.vh = 240; cam.fovY = 0.62f;
            cam.lookAt(Vec3(rim.x - 1.30f, 2.98f, 1.62f), Vec3(rim.x - 0.06f, 2.80f, 0.0f));
            gfx::beginFrame(cam, s_color, s_depth, 320, 240);
            gfx::setLight(Vec3(0.25f, 0.9f, 0.35f), 0.40f, 0.55f, 0.22f);
            gfx::clearBackground(0x10A4, 0x2126);
            stadium::renderFloor();
            stadium::renderStatic();
            hoop::renderOpaque();
            hoop::renderRims(nets);
            ballmodel::draw(b.pos, ori, true);
            stadium::renderCrowd((float)ticks * phys::TICK);
            hoop::renderNet(nets[0]);
            hoop::renderNet(nets[1]);
            hoop::renderGlass();
            font::textShadow(6, 6, sc[s].name, 0xFFE0, 0);
            font::textShadow(6, 18, slow ? "1/3 SPEED" : "REAL TIME", 0xFFFF, 0);
            char buf[96];
            snprintf(buf, sizeof(buf), "NET: 84 KNOTS 156 CORDS  240 HZ  DEV %2d CM", (int)(net::maxDeviation(nets[1]) * 100.0f + 0.5f));
            font::textShadow(6, 228, buf, 0xC618, 0);
            int reps = slow ? 3 : 1;
            for (int k = 0; k < reps; ++k) {
                snprintf(path, sizeof(path), "%s/f_%05d.png", outdir, frameNo++);
                hostshot::savePng(path, s_color, 320, 240, 2);
            }
        }
        printf("%s: %d ticks, scored %d, net contact ticks %d, max net deviation %.3f m, frames to %d\n", sc[s].name, ticks, scored, netTicks, maxDev, frameNo);
    }
    printf("%d frames\n", frameNo);
    return 0;
}

// Drive the real application with a key script and save screenshots:
//   rh45_host app <outdir> tokens...
//   K:NAME  press key NAME for one frame     H:NAME / U:NAME  hold / release
//   W:n     run n frames (1/30 s each)       S:name  screenshot <outdir>/name.png
static input::Key keyByName(const char* n) {
    for (int k = 0; k < input::KEY_COUNT; ++k)
        if (!strcmp(input::keyName((input::Key)k), n)) return (input::Key)k;
    printf("unknown key %s\n", n);
    return input::KEY_COUNT;
}

static int appScript(const char* outdir, int argc, char** argv) {
    platform::init(0, 0);
    display::init();
    app::init();
    const float dt = 1.0f / 30.0f;
    auto step = [&]() { input::poll(); app::frame(dt); };
    for (int i = 0; i < argc; ++i) {
        const char* t = argv[i];
        if (!strncmp(t, "K:", 2)) {
            input::Key k = keyByName(t + 2);
            input::hostSetKey(k, true); step();
            input::hostSetKey(k, false); step();
        } else if (!strncmp(t, "H:", 2)) {
            input::hostSetKey(keyByName(t + 2), true);
        } else if (!strncmp(t, "U:", 2)) {
            input::hostSetKey(keyByName(t + 2), false);
        } else if (!strncmp(t, "W:", 2)) {
            int n = atoi(t + 2);
            for (int f = 0; f < n; ++f) step();
        } else if (!strncmp(t, "S:", 2)) {
            char path[512];
            snprintf(path, sizeof(path), "%s/%s.png", outdir, t + 2);
            hostshot::savePng(path, display::buffer(), 320, 240, 2);
            printf("saved %s\n", path);
        }
    }
    return 0;
}

// Desktop benchmark of the real engine: rh45_host bench [seconds]
// For each graphics quality: an AI-vs-AI match, rendered every other tick
// (the device targets 30 FPS with 60 Hz physics). Reports host CPU time per
// rendered frame and per physics tick, triangle and pixel counts, and the
// sizes of the big runtime structures. Host numbers are NOT device numbers.
static int bench(float seconds) {
    static roster::Player league[roster::LEAGUE_SIZE];
    static game::Match m;
    roster::generateLeague(league, roster::DEFAULT_SEED);
    display::init();
    static const char* QN[3] = {"LOW", "MED", "HIGH"};
    printf("RETRO HOOPS 45 host benchmark (%.0f s of game time per quality)\n", (double)seconds);
    for (int q = 0; q < 3; ++q) {
        game::Config cfg;
        cfg.home = 0; cfg.away = 5;
        cfg.humanTeam = -1;
        cfg.quarterSec = 4 * 60;
        cfg.league = league;
        cfg.seed = 77;
        cfg.quality = q;
        cfg.mode = game::MODE_FRANCHISE;
        teams::chooseUniforms(cfg.home, cfg.away, &cfg.homeUniformHome, &cfg.awayUniformHome);
        // the arena's own share of the mesh arena (stands, furniture, LED boards)
        gfx::arenaReset(0);
        stadium::build(cfg.home, cfg.away, q);
        uint32_t stadiumMesh = gfx::arenaUsed();
        uint32_t arenaTotal = stadiumMesh + stadium::textureMemoryBytes() + stadium::crowdMemoryBytes();
        printf("  %-4s  ARENA + CROWD: meshes %u B + court textures %u B + crowd %u B = %u B (%.2f MB)\n", QN[q], (unsigned)stadiumMesh,
               (unsigned)stadium::textureMemoryBytes(), (unsigned)stadium::crowdMemoryBytes(), (unsigned)arenaTotal, arenaTotal / 1048576.0);
        game::init(m, cfg);
        int ticks = (int)(seconds * 60.0f), frames = 0;
        uint64_t tickUs = 0, drawUs = 0, worstDraw = 0;
        uint64_t tris = 0, pixels = 0, maxTris = 0;
        hud::Options ho;
        for (int i = 0; i < ticks && !m.finished; ++i) {
            uint64_t t0 = platform::timeUs();
            game::tick(m);
            uint64_t t1 = platform::timeUs();
            tickUs += t1 - t0;
            if (i & 1) continue;
            game::render(m, 1.0f);
            hud::draw(m, ho);
            uint64_t t2 = platform::timeUs();
            uint64_t d = t2 - t1;
            drawUs += d;
            if (d > worstDraw) worstDraw = d;
            tris += raster::g_stats.tris;
            pixels += raster::g_stats.pixels;
            if (raster::g_stats.tris > maxTris) maxTris = raster::g_stats.tris;
            ++frames;
        }
        if (!frames) frames = 1;
        double fms = drawUs / 1000.0 / frames, tms = tickUs / 1000.0 / (ticks ? ticks : 1);
        printf("  %-4s  mesh arena %u of %u B (arena + players + hoops), crowd %u spectators (%u B), court textures %u B\n", QN[q], (unsigned)gfx::arenaUsed(),
               (unsigned)gfx::arenaCapacity(), (unsigned)stadium::crowdCount(), (unsigned)stadium::crowdMemoryBytes(),
               (unsigned)stadium::textureMemoryBytes());
        printf("  %-4s  frame %.3f ms (worst %.3f)  tick %.3f ms  tris avg %llu max %llu  pixels avg %llu  -> host %.0f FPS\n", QN[q], fms,
               worstDraw / 1000.0, tms, (unsigned long long)(tris / frames), (unsigned long long)maxTris,
               (unsigned long long)(pixels / frames), 1000.0 / (fms + 2 * tms));
    }
    printf("sizes: MeshBuilder (build-time scratch) %u B, Match %u B, franchise::State %u B, league %u B, Settings %u B, framebuffer %u B, depth %u B\n",
           (unsigned)sizeof(gfx::MeshBuilder), (unsigned)sizeof(game::Match), (unsigned)sizeof(franchise::State), (unsigned)sizeof(league), (unsigned)sizeof(settings::Settings),
           (unsigned)(320 * 240 * 2), (unsigned)(320 * 240 * 2));
    return 0;
}

int main(int argc, char** argv) {
    if (argc >= 2 && !strcmp(argv[1], "bench")) return bench(argc > 2 ? (float)atof(argv[2]) : 60.0f);
    if (argc >= 3 && !strcmp(argv[1], "app")) return appScript(argv[2], argc - 3, argv + 3);
    if (argc >= 3 && !strcmp(argv[1], "match"))
        return matchShots(argv[2], argc > 3 ? (float)atof(argv[3]) : 5, argc > 4 ? atoi(argv[4]) : 4, argc > 5 ? (float)atof(argv[5]) : 2,
                          argc > 6 ? atoi(argv[6]) : 0, argc > 7 ? atoi(argv[7]) : 0, argc > 8 ? atoi(argv[8]) : 5, argc > 9 && atoi(argv[9]));
    if (argc >= 3 && !strcmp(argv[1], "scene")) return sceneShot(argv[2], argc > 3 ? atoi(argv[3]) : 0);
    if (argc >= 3 && !strcmp(argv[1], "netlab")) return netLab(argv[2], argc > 3 && atoi(argv[3]));
    if (argc >= 3 && !strcmp(argv[1], "clips"))
        return clipSheet(argv[2], argc > 3 ? atoi(argv[3]) : 0, argc > 4 ? (float)atof(argv[4]) : 0.5f, argc > 5 ? atoi(argv[5]) : -1);
    printf("usage: rh45_host bench [seconds]\n"
           "       rh45_host scene <out.png> [cam]\n"
           "       rh45_host netlab <outdir> [slow]\n"
           "       rh45_host clips <out.png> [first] [t] [one]\n"
           "       rh45_host match <prefix> <first_s> <count> <step_s> [cam] [home] [away] [lebon]\n"
           "       rh45_host app <outdir> K:KEY H:KEY U:KEY W:frames S:name ...\n");
    return 1;
}
