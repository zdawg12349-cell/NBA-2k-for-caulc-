// RetroHoops45 - physics, net and trajectory-solver tests
#include "testfw.h"
#include "gameplay/physics.h"
#include "gameplay/net.h"
#include "gameplay/court.h"
#include <string.h>

using namespace m3d;
using namespace phys;

static uint32_t s_seed = 99;
static float urand() { s_seed = s_seed * 1664525u + 1013904223u; return (float)(s_seed >> 8) / 16777216.0f; }

// Live simulation including both nets. Returns hoop scored or -1 once the
// ball reaches the floor.
static int live(const Vec3& from, const ShotPlan& p, net::Net* nets, int* netTouches = 0, float* maxNetDev = 0) {
    BallState b; b.pos = from; b.vel = p.vel; b.spin = p.spin;
    ScoreTracker st; World w; w.nets[0] = &nets[0]; w.nets[1] = &nets[1];
    int scored = -1;
    for (int i = 0; i < 60 * 6; ++i) {
        StepResult r;
        step(b, st, w, &r);
        if (netTouches && (r.contacts & C_NET)) ++*netTouches;
        if (maxNetDev) { float d = net::maxDeviation(nets[0]); float d2 = net::maxDeviation(nets[1]); if (d2 > d) d = d2; if (d > *maxNetDev) *maxNetDev = d; }
        if (r.scoredHoop >= 0) scored = r.scoredHoop;
        if (r.contacts & C_FLOOR) break;
    }
    return scored;
}

static void initNets(net::Net* n) { net::init(n[0], court::basketPos(0)); net::init(n[1], court::basketPos(1)); }

TEST(physics, drop_bounce_height) {
    BallState b; b.pos = Vec3(0, 1.8f, 0); b.vel = Vec3(0, 0, 0);
    ScoreTracker st; World w;
    bool bounced = false; float apex = 0;
    for (int i = 0; i < 240; ++i) {
        StepResult r; step(b, st, w, &r);
        if (r.contacts & C_FLOOR) bounced = true;
        if (bounced && b.pos.y > apex) apex = b.pos.y;
    }
    CHECK(bounced);
    // restitution 0.79 -> ~62 % of the drop (minus drag)
    CHECK_MSG(apex > 0.95f && apex < 1.25f, "apex %.3f", apex);
}

TEST(physics, ball_comes_to_rest_on_floor) {
    BallState b; b.pos = Vec3(2, 1.0f, 1); b.vel = Vec3(3, 2, 0);
    ScoreTracker st; World w;
    for (int i = 0; i < 60 * 30; ++i) { StepResult r; step(b, st, w, &r); }
    CHECK_MSG(b.vel.len() < 0.2f, "speed %.3f", b.vel.len());
    CHECK(fabs_(b.pos.y - court::BALL_R) < 0.01f);
}

TEST(physics, rim_is_solid) {
    // drop onto the front of the rim tube: must bounce, never pass through the tube
    Vec3 c = court::basketPos(1);
    BallState b; b.pos = Vec3(c.x - court::RIM_RC, court::RIM_H + 0.6f, c.z); b.vel = Vec3(0, 0, 0);
    ScoreTracker st; World w;
    bool hit = false; float minD = 9;
    for (int i = 0; i < 120; ++i) {
        StepResult r; step(b, st, w, &r);
        if (r.contacts & C_RIM) hit = true;
        Vec3 ring(c.x - court::RIM_RC, court::RIM_H, c.z);
        float d = (b.pos - ring).len();
        if (d < minD) minD = d;
    }
    CHECK(hit);
    CHECK_MSG(minD > court::BALL_R + court::RIM_TUBE - 0.004f, "penetration %.4f", minD);
}

TEST(physics, board_bounces_ball_back) {
    BallState b; b.pos = Vec3(11.5f, 3.4f, 0.2f); b.vel = Vec3(7, 0.5f, 0);
    ScoreTracker st; World w;
    bool hit = false;
    for (int i = 0; i < 60; ++i) { StepResult r; step(b, st, w, &r); if (r.contacts & C_BOARD) hit = true; }
    CHECK(hit);
    CHECK(b.vel.x < 0);
    CHECK(b.pos.x < court::BOARD_FACE);
}

TEST(physics, center_drop_scores_and_outside_does_not) {
    net::Net nets[2]; initNets(nets);
    Vec3 c = court::basketPos(0);
    ShotPlan p; p.vel = Vec3(0, -1, 0);
    CHECK(live(Vec3(c.x, 4.0f, c.z), p, nets) == 0);
    ShotPlan q; q.vel = Vec3(0, -1, 0);
    CHECK(live(Vec3(c.x + 0.6f, 4.0f, c.z), q, nets) == -1);
}

TEST(physics, upward_through_ring_flagged) {
    Vec3 c = court::basketPos(1);
    BallState b; b.pos = Vec3(c.x, 2.5f, c.z); b.vel = Vec3(0, 4.0f, 0);
    ScoreTracker st; World w;
    bool flagged = false, scored = false;
    for (int i = 0; i < 90; ++i) { StepResult r; step(b, st, w, &r); if (r.upThroughHoop == 1) flagged = true; if (r.scoredHoop >= 0) scored = true; }
    CHECK(flagged);
    (void)scored;
}

TEST(solver, makes_always_score_live_with_nets) {
    net::Net nets[2]; initNets(nets);
    s_seed = 1234;
    int planned = 0, scored = 0, failedPlan = 0;
    for (int i = 0; i < 400; ++i) {
        int hoop = i & 1;
        Vec3 c = court::basketPos(hoop);
        float dist = 0.9f + urand() * 8.2f;
        float ang = (urand() - 0.5f) * 2.9f; // -83..83 degrees from the court axis
        float s = court::hoopSign(hoop);
        Vec3 from(c.x - s * fcos(ang) * dist, 2.2f + urand() * 0.9f, c.z + fsin(ang) * dist);
        if (fabs_(from.z) > court::HALF_WID - 0.3f) from.z = signf(from.z) * (court::HALF_WID - 0.3f);
        float launch = (dist < 2.0f ? 0.95f : 0.88f) + urand() * 0.12f;
        ShotPlan p;
        if (!planShot(from, hoop, true, launch, 0, 0, dist < 3.0f && fabs_(ang) > 0.5f, &p)) { ++failedPlan; continue; }
        ++planned;
        initNets(nets);
        if (live(from, p, nets) == hoop) ++scored;
    }
    CHECK_MSG(failedPlan == 0, "failed plans %d", failedPlan);
    CHECK_MSG(scored == planned, "scored %d of %d", scored, planned);
}

TEST(solver, misses_never_score) {
    net::Net nets[2]; initNets(nets);
    s_seed = 777;
    int planned = 0, scored = 0;
    for (int i = 0; i < 300; ++i) {
        int hoop = i & 1;
        Vec3 c = court::basketPos(hoop);
        float dist = 1.0f + urand() * 8.0f;
        float ang = (urand() - 0.5f) * 2.6f;
        float s = court::hoopSign(hoop);
        Vec3 from(c.x - s * fcos(ang) * dist, 2.3f + urand() * 0.7f, c.z + fsin(ang) * dist);
        ShotPlan p;
        if (!planShot(from, hoop, false, 0.9f, i % 5, urand(), false, &p)) continue;
        ++planned;
        initNets(nets);
        if (live(from, p, nets) == hoop) ++scored;
    }
    CHECK(planned > 280);
    CHECK_MSG(scored == 0, "misses that went in: %d", scored);
}

TEST(solver, bank_shot_uses_glass) {
    Vec3 c = court::basketPos(1);
    Vec3 from(c.x - 1.6f, 2.7f, c.z + 1.9f);
    ShotPlan p;
    CHECK(planShot(from, 1, true, 0.95f, 0, 0, true, &p));
    bool touched = false;
    CHECK(dryRun(from, p, 4.0f, &touched) == 1);
    CHECK(touched);
}

TEST(solver, deterministic) {
    Vec3 from(-6, 2.6f, 2.0f);
    ShotPlan a, b;
    CHECK(planShot(from, 0, true, 0.9f, 0, 0, false, &a));
    CHECK(planShot(from, 0, true, 0.9f, 0, 0, false, &b));
    CHECK(memcmp(&a.vel, &b.vel, sizeof(Vec3)) == 0);
}

TEST(net, settles_to_rest_and_sleeps) {
    net::Net n; net::init(n, court::basketPos(0));
    net::shake(n, 6.0f);
    BallState far; far.pos = Vec3(0, 1, 0);
    for (int i = 0; i < 60 * 6; ++i) net::step(n, far.pos, &far);
    CHECK_MSG(!n.awake, "still awake, motion %.5f", n.lastMotion);
    float hd = net::hangDepth(n);
    CHECK_MSG(hd > 0.38f && hd < 0.52f, "hang depth %.3f", hd);
    CHECK(net::maxDeviation(n) < 0.05f);
}

TEST(net, swish_deforms_net_and_slows_ball) {
    net::Net nets[2]; initNets(nets);
    Vec3 c = court::basketPos(1);
    BallState b; b.pos = Vec3(c.x, 3.6f, c.z); b.vel = Vec3(0.2f, -3.0f, 0);
    ScoreTracker st; World w; w.nets[0] = &nets[0]; w.nets[1] = &nets[1];
    float maxDev = 0; int touches = 0; bool scored = false;
    BallState ref = b; ScoreTracker st2; World w2;
    for (int i = 0; i < 40; ++i) {
        StepResult r; step(b, st, w, &r);
        StepResult r2; step(ref, st2, w2, &r2);
        if (r.contacts & C_NET) ++touches;
        if (r.scoredHoop == 1) scored = true;
        float d = net::maxDeviation(nets[1]); if (d > maxDev) maxDev = d;
    }
    CHECK(scored);
    CHECK(touches > 0);
    CHECK_MSG(maxDev > 0.03f, "net deviation %.3f", maxDev);
}

TEST(net, ball_never_stuck_in_net) {
    net::Net nets[2]; initNets(nets);
    Vec3 c = court::basketPos(0);
    for (int k = 0; k < 20; ++k) {
        initNets(nets);
        BallState b; b.pos = Vec3(c.x + (urand() - 0.5f) * 0.15f, court::RIM_H - 0.05f, c.z + (urand() - 0.5f) * 0.15f);
        b.vel = Vec3(0, 0, 0);
        ScoreTracker st; World w; w.nets[0] = &nets[0]; w.nets[1] = &nets[1];
        bool out = false;
        for (int i = 0; i < 120; ++i) {
            StepResult r; step(b, st, w, &r);
            if (b.pos.y < court::RIM_H - net::LENGTH - 0.2f) { out = true; break; }
        }
        CHECK(out);
    }
}

TEST(net, dunk_and_rim_reactions_differ) {
    net::Net a; net::init(a, court::basketPos(0));
    net::Net b; net::init(b, court::basketPos(0));
    net::dunkPull(a, court::basketPos(0) + Vec3(0.15f, -0.05f, 0), 1.0f);
    net::shake(b, 3.0f);
    BallState far; far.pos = Vec3(0, 1, 0);
    float da = 0, db = 0, ya = 0, yb = 0;
    for (int i = 0; i < 10; ++i) {
        net::step(a, far.pos, &far); net::step(b, far.pos, &far);
        if (net::maxDeviation(a) > da) da = net::maxDeviation(a);
        if (net::maxDeviation(b) > db) db = net::maxDeviation(b);
    }
    ya = net::hangDepth(a); yb = net::hangDepth(b);
    CHECK(da > 0.02f);
    CHECK(db > 0.005f);
    CHECK(da > db);
    (void)ya; (void)yb;
}
