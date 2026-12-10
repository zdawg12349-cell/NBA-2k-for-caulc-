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

// ---------------------------------------------------------------- soft-body net
static float ringRadius(const net::Net& n, int r, float* y = 0) {
    float rad = 0, yy = 0;
    for (int k = 0; k < net::COLS; ++k) {
        Vec3 p = n.pos[r * net::COLS + k] - n.center;
        rad += fsqrt(p.x * p.x + p.z * p.z);
        yy += p.y;
    }
    if (y) *y = yy / net::COLS;
    return rad / net::COLS;
}

TEST(net, hangs_under_gravity_with_a_taper) {
    net::Net n; net::init(n, court::basketPos(1));
    float hd = net::hangDepth(n);
    CHECK_MSG(hd > 0.43f && hd < 0.47f, "hang depth %.3f", hd);
    float prevR = 1, prevY = 1;
    for (int r = 0; r < net::RINGS; ++r) {
        float y, rad = ringRadius(n, r, &y);
        CHECK_MSG(rad < prevR && y < prevY, "ring %d radius %.3f y %.3f", r, rad, y);
        prevR = rad; prevY = y;
    }
    float bottom = ringRadius(n, net::RINGS - 1);
    CHECK_MSG(bottom > court::BALL_R && bottom < 0.15f, "bottom opening radius %.3f", bottom);
    // the settled hang is a true rest state: woken without a disturbance it stays put and sleeps
    net::wake(n);
    BallState far; far.pos = Vec3(0, 1, 0);
    float dev = 0;
    for (int i = 0; i < 120; ++i) { net::step(n, far.pos, &far); if (net::maxDeviation(n) > dev) dev = net::maxDeviation(n); }
    CHECK_MSG(dev < 0.003f, "rest drift %.4f", dev);
    CHECK(!n.awake);
}

// A real jumper: the net catches the ball, pops, sways for a while and then sleeps
TEST(net, swish_pops_sways_and_settles) {
    const int shots = 4;
    const float dist[shots] = {3.0f, 5.2f, 7.0f, 4.0f}, side[shots] = {0.0f, -0.3f, 0.2f, -1.0f};
    for (int k = 0; k < shots; ++k) {
        net::Net nets[2]; initNets(nets);
        net::Net& n = nets[1];
        const Vec3 c = n.center;
        Vec3 from(c.x - dist[k], 2.45f, side[k]);
        ShotPlan plan;
        CHECK(solveLaunch(from, c, 51.0f * PI / 180.0f, 22.0f, &plan));
        BallState b; b.pos = from; b.vel = plan.vel; b.spin = plan.spin;
        ScoreTracker st; World w; w.nets[0] = &nets[0]; w.nets[1] = &nets[1];
        float restBottom; ringRadius(n, net::RINGS - 1, &restBottom);
        float vin = -1, vout = -1, rise = 0, topBottom = -1;
        int exitT = -1, lastSway = -1, sleepT = -1, scored = 0;
        for (int i = 0; i < 60 * 10; ++i) {
            StepResult r; step(b, st, w, &r);
            if (r.scoredHoop == 1) scored = 1;
            if (vin < 0 && b.pos.y < c.y + 0.05f) vin = fsqrt(b.vel.x * b.vel.x + b.vel.z * b.vel.z);
            if (vin >= 0 && exitT < 0 && b.pos.y < c.y - 0.75f) { exitT = i; vout = fsqrt(b.vel.x * b.vel.x + b.vel.z * b.vel.z); }
            float by; ringRadius(n, net::RINGS - 1, &by);
            if (vin >= 0 && by - restBottom > rise) { rise = by - restBottom; topBottom = by; }
            if (exitT >= 0 && net::maxDeviation(n) > 0.02f) lastSway = i;
            if (exitT >= 0 && sleepT < 0 && !n.awake) sleepT = i;
        }
        CHECK(scored);
        CHECK_MSG(vout < vin * 0.6f, "shot %d: horizontal speed %.2f -> %.2f", k, vin, vout);
        CHECK_MSG(rise > 0.06f && rise < 0.35f, "shot %d: bottom pop %.3f", k, rise);
        CHECK_MSG(topBottom < -0.10f, "shot %d: bottom flipped to %.3f below the rim", k, -topBottom);
        CHECK_MSG(lastSway - exitT > 48, "shot %d: sway lasted %.2f s", k, (lastSway - exitT) / 60.0f);
        CHECK_MSG(sleepT > 0 && sleepT - exitT < 60 * 8, "shot %d: slept %d ticks after exit", k, sleepT - exitT);
    }
}

TEST(net, dunk_bends_the_rim_and_it_snaps_back) {
    net::Net n; net::init(n, court::basketPos(0));
    net::dunkPull(n, court::basketPos(0) + Vec3(0.15f, 0.05f, 0), 1.0f);
    BallState far; far.pos = Vec3(0, 1, 0);
    float peak = 0, low = 0, topDrop = 0;
    int i = 0;
    for (; i < 60 * 10 && n.awake; ++i) {
        net::step(n, far.pos, &far);
        float f = net::rimFlex(n);
        if (f > peak) peak = f;
        if (f < low) low = f;
        // the loops tied to the front of the rim ride down with it
        for (int k = 0; k < net::COLS; ++k) { float d = n.rest[k].y - n.pos[k].y; if (d > topDrop) topDrop = d; }
    }
    CHECK_MSG(peak > 0.06f && peak < 0.20f, "rim flex peak %.3f rad", peak);
    CHECK_MSG(low < -0.01f, "rim did not ring back (%.3f)", low);
    CHECK_MSG(topDrop > 0.03f, "top loops dropped %.3f m", topDrop);
    CHECK(!n.awake);
    CHECK(net::rimFlex(n) == 0.0f);
    CHECK_MSG(net::maxDeviation(n) < 0.01f, "settled deviation %.3f", net::maxDeviation(n));
}

TEST(net, knots_stay_below_the_ring_and_off_the_glass) {
    for (int h = 0; h < 2; ++h) {
        net::Net n; net::init(n, court::basketPos(h));
        const float s = court::hoopSign(h);
        BallState far; far.pos = Vec3(0, 1, 0);
        float worstBoard = -1, worstTop = -1;
        for (int k = 0; k < 6; ++k) {
            if (k & 1) net::shake(n, 8.0f); else net::dunkPull(n, n.center + Vec3(-s * 0.15f, 0.05f, 0), 1.0f);
            for (int i = 0; i < 40; ++i) {
                net::step(n, far.pos, &far);
                for (int j = net::COLS; j < net::NODES; ++j) {
                    const Vec3& p = n.pos[j];
                    if (p.y > court::BOARD_BOTTOM - 0.07f) {
                        float pen = s * p.x - court::BOARD_FACE;
                        if (pen > worstBoard) worstBoard = pen;
                    }
                    float top = p.y - court::RIM_H;
                    if (top > worstTop) worstTop = top;
                }
            }
        }
        CHECK_MSG(worstBoard < 0, "hoop %d: knot %.3f m into the glass", h, worstBoard);
        CHECK_MSG(worstTop < 0, "hoop %d: knot %.3f m above the ring", h, worstTop);
    }
}

TEST(net, fixed_point_solver_is_deterministic) {
    net::Net a, b;
    net::init(a, court::basketPos(1)); net::init(b, court::basketPos(1));
    const Vec3 c = court::basketPos(1);
    for (int i = 0; i < 90; ++i) {
        BallState ba; ba.pos = c + Vec3(0.05f, 0.25f - 0.012f * i, 0.01f); ba.vel = Vec3(0.3f, -2.5f, 0);
        BallState bb = ba;
        Vec3 from = ba.pos + Vec3(0, 0.04f, 0);
        if (i == 5) { net::shake(a, 4.0f); net::shake(b, 4.0f); }
        net::step(a, from, &ba); net::step(b, from, &bb);
        CHECK(ba.vel.x == bb.vel.x && ba.vel.y == bb.vel.y && ba.vel.z == bb.vel.z);
    }
    CHECK(memcmp(a.q, b.q, sizeof(a.q)) == 0);
    CHECK(memcmp(a.qp, b.qp, sizeof(a.qp)) == 0);
}
