// RetroHoops45 - focused gameplay tests: rules and officiating, the shooting
// model (green window, make chance, green releases, LEBON), animation data and
// playback, and memory budgets. Every test drives the real match engine.
#include "testfw.h"
#include "../src/gameplay/match_internal.h"
#include "../src/teams/roster.h"
#include "../src/teams/teams.h"
#include "../src/animation/animator.h"
#include "../src/entities/stadium.h"
#include "../src/engine/renderer.h"
#include "../src/system/franchise.h"
#include "../src/system/settings.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

using namespace game;
using m3d::Vec2;
using m3d::Vec3;

static roster::Player s_league[roster::LEAGUE_SIZE];
static bool s_leagueReady = false;
static Match s_m;

static void ensureLeague() {
    if (s_leagueReady) return;
    roster::generateLeague(s_league, roster::DEFAULT_SEED);
    s_leagueReady = true;
}

static Config makeCfg(uint32_t seed, int difficulty, int home = 3, int away = 8, int mode = MODE_QUICK) {
    ensureLeague();
    Config cfg;
    cfg.home = home; cfg.away = away;
    cfg.humanTeam = 0;
    cfg.quarterSec = 4 * 60;
    cfg.league = s_league;
    cfg.seed = seed;
    cfg.mode = mode;
    cfg.difficulty = difficulty;
    cfg.quality = 0;
    cfg.allowLebon = mode == MODE_QUICK;
    teams::chooseUniforms(home, away, &cfg.homeUniformHome, &cfg.awayUniformHome);
    return cfg;
}

static Vec2 hoopXZ(const Match& m, int team) {
    Vec3 h = court::basketPos(m.attack[team]);
    return Vec2(h.x, h.z);
}

// Everybody except the players under test is parked well away from the action,
// so a test isolates one rule instead of depending on what the AI happens to do.
static void park(Match& m, int keepA, int keepB = -1) {
    for (int t = 0; t < 2; ++t)
        for (int i = 0; i < 5; ++i) {
            int id = m.lineup[t][i];
            if (id == keepA || id == keepB) continue;
            GPlayer& p = m.pl[id];
            if (p.hasBall) continue;
            // team 0 attacks +x: its teammates wait on the far wings, the defence in the other backcourt
            Vec2 spot = t == 0 ? Vec2(-2.0f - (float)(i & 1) * 2.5f, i < 3 ? 6.6f : -6.6f) : Vec2(-12.5f, -6.0f + (float)i * 3.0f);
            if (m.attack[0] != 1) spot.x = -spot.x;
            setState(p, PS_FREE);
            placePlayer(p, spot, 0.0f);
        }
}

// Live possession: `ballTeam` holds the ball at `at` (live dribble available).
// The human is always team 0's point guard. Returns the ball handler.
static GPlayer& setupLive(Match& m, const Config& cfg, int ballTeam, const Vec2& at) {
    init(m, cfg);
    setPhase(m, PH_LIVE);
    newPossession(m, ballTeam, true);
    int hid = m.lineup[0][0];
    m.human = hid;
    GPlayer& h = m.pl[ballTeam == 0 ? hid : m.lineup[1][0]];
    setState(h, PS_FREE);
    placePlayer(h, at, facingOf(hoopXZ(m, ballTeam) - at));
    park(m, hid, (int)(&h - m.pl));
    if (ballTeam != 0) {
        // the human defends: between the ball handler and the basket
        GPlayer& d = m.pl[hid];
        Vec2 toHoop = (hoopXZ(m, ballTeam) - at).norm();
        setState(d, PS_FREE);
        placePlayer(d, at + toHoop * 0.75f, facingOf(at - (at + toHoop * 0.75f)));
    }
    giveBall(m, h, false);
    startClock(m);
    return h;
}

// Stick values that move the human along world direction d with the current camera.
static void stickToward(const Match& m, const Vec2& d, Input& in) {
    Vec2 cf = (m.camTarget - m.camEye).xz();
    if (cf.len2() < 1e-4f) cf = Vec2(0, -1);
    cf = cf.norm();
    Vec2 cr(-cf.z, cf.x);
    in.mx = d.dot(cr);
    in.my = d.dot(cf);
}

// Ticks with the given input until the live phase ends (a whistle) or maxSec passes.
static int runUntilWhistle(Match& m, const Input& in, float maxSec, int keepA, int keepB = -1, float* elapsed = 0) {
    int n = (int)(maxSec * 60.0f);
    int i = 0;
    for (; i < n && m.phase == PH_LIVE; ++i) {
        setInput(m, in);
        tick(m);
        park(m, keepA, keepB);
    }
    if (elapsed) *elapsed = (float)i * DT;
    return m.phase == PH_LIVE ? (int)WH_NONE : (int)m.whistle;
}

static void idleTicks(Match& m, int n, int keepA, int keepB = -1) {
    Input none;
    for (int i = 0; i < n && m.phase == PH_LIVE; ++i) { setInput(m, none); tick(m); park(m, keepA, keepB); }
}

// =========================================================================
// rules
// =========================================================================

TEST(rules, three_seconds_called_in_the_paint_only) {
    // standing in the lane with the ball: whistled once three seconds have passed
    Config cfg = makeCfg(101, DIFF_NORMAL);
    GPlayer& p = setupLive(s_m, cfg, 0, Vec2(11.0f, 1.0f));
    int id = (int)(&p - s_m.pl);
    CHECK(court::inPaint(p.pos.x, p.pos.z, s_m.attack[0]));
    float t = 0;
    Input none;
    int wh = runUntilWhistle(s_m, none, 5.0f, id, -1, &t);
    CHECK_MSG(wh == WH_THREE_SECONDS, "whistle %d (%s) after %.2f s", wh, whistleName(wh), t);
    CHECK_MSG(t > 2.95f && t < 3.4f, "called after %.2f s", t);
    // leaving the lane resets the count: 2.5 s in, a step out, 2.5 s in again
    GPlayer& q = setupLive(s_m, cfg, 0, Vec2(11.0f, 1.0f));
    id = (int)(&q - s_m.pl);
    idleTicks(s_m, 150, id);
    CHECK(s_m.phase == PH_LIVE);
    placePlayer(q, Vec2(7.0f, 1.0f), q.facing);
    idleTicks(s_m, 3, id);
    CHECK(q.paintT == 0.0f);
    placePlayer(q, Vec2(11.0f, 1.0f), q.facing);
    idleTicks(s_m, 150, id);
    CHECK_MSG(s_m.phase == PH_LIVE, "whistle %s", whistleName(s_m.whistle));
    // outside the lane nobody is ever whistled for it
    GPlayer& r = setupLive(s_m, cfg, 0, Vec2(6.5f, 3.0f));
    wh = runUntilWhistle(s_m, none, 6.0f, (int)(&r - s_m.pl));
    CHECK(wh != WH_THREE_SECONDS);
}

TEST(rules, travel_called_when_walking_after_the_dribble) {
    Config cfg = makeCfg(102, DIFF_NORMAL);
    // picked up the dribble, then walks: traveling
    GPlayer& p = setupLive(s_m, cfg, 0, Vec2(3.0f, -4.0f));
    int id = (int)(&p - s_m.pl);
    p.dribbleUsed = true;
    idleTicks(s_m, 2, id);
    Input in;
    stickToward(s_m, Vec2(0, 1), in);
    float t = 0;
    int wh = runUntilWhistle(s_m, in, 2.5f, id, -1, &t);
    CHECK_MSG(wh == WH_TRAVEL, "whistle %d (%s)", wh, whistleName(wh));
    CHECK_MSG(t < 1.5f, "travel took %.2f s", t);
    CHECK(s_m.pl[id].box.tov == 1);
    // pivoting in place with a dead dribble is legal
    GPlayer& q = setupLive(s_m, cfg, 0, Vec2(3.0f, -4.0f));
    id = (int)(&q - s_m.pl);
    q.dribbleUsed = true;
    Input none;
    wh = runUntilWhistle(s_m, none, 2.0f, id);
    CHECK(wh == WH_NONE);
    // moving with a live dribble puts the ball on the floor: no violation
    GPlayer& r = setupLive(s_m, cfg, 0, Vec2(3.0f, -4.0f));
    id = (int)(&r - s_m.pl);
    idleTicks(s_m, 2, id);
    stickToward(s_m, Vec2(0, 1), in);
    wh = runUntilWhistle(s_m, in, 1.2f, id);
    CHECK_MSG(wh == WH_NONE, "whistle %s", whistleName(wh));
    CHECK(s_m.ball.mode == BM_DRIBBLE);
    CHECK(r.pos.z > -2.0f);
}

TEST(rules, double_dribble_called) {
    Config cfg = makeCfg(103, DIFF_NORMAL);
    GPlayer& p = setupLive(s_m, cfg, 0, Vec2(3.0f, 0.0f));
    int id = (int)(&p - s_m.pl);
    idleTicks(s_m, 20, id);
    // first press starts the dribble: legal
    Input in;
    in.movePressed = true;
    setInput(s_m, in); tick(s_m); park(s_m, id);
    CHECK(s_m.phase == PH_LIVE);
    CHECK(s_m.ball.mode == BM_DRIBBLE);
    // picked up, then dribbles again: double dribble
    GPlayer& q = setupLive(s_m, cfg, 0, Vec2(3.0f, 0.0f));
    id = (int)(&q - s_m.pl);
    q.dribbleUsed = true;
    idleTicks(s_m, 20, id);
    setInput(s_m, in); tick(s_m);
    CHECK_MSG(s_m.phase == PH_WHISTLE && s_m.whistle == WH_DOUBLE_DRIBBLE, "phase %d whistle %s", s_m.phase, whistleName(s_m.whistle));
}

TEST(rules, backcourt_called_after_reaching_the_frontcourt) {
    Config cfg = makeCfg(104, DIFF_NORMAL);
    // team 0 attacks +x: bring the ball over, then dribble back
    GPlayer& p = setupLive(s_m, cfg, 0, Vec2(1.2f, 0.0f));
    int id = (int)(&p - s_m.pl);
    idleTicks(s_m, 2, id);
    CHECK(s_m.frontcourt);
    Input in;
    stickToward(s_m, Vec2(-1, 0), in);
    float t = 0;
    int wh = runUntilWhistle(s_m, in, 2.5f, id, -1, &t);
    CHECK_MSG(wh == WH_BACKCOURT, "whistle %d (%s) after %.2f s", wh, whistleName(wh), t);
    CHECK(p.pos.x < 0.0f);
    // the defence gets the ball
    for (int i = 0; i < 600 && s_m.phase == PH_WHISTLE; ++i) { Input none; setInput(s_m, none); tick(s_m); }
    CHECK(s_m.poss == 1);
    // never in the frontcourt: moving around the backcourt is legal
    GPlayer& q = setupLive(s_m, cfg, 0, Vec2(-6.0f, 0.0f));
    id = (int)(&q - s_m.pl);
    idleTicks(s_m, 2, id);
    CHECK(!s_m.frontcourt);
    stickToward(s_m, Vec2(-1, 0), in);
    wh = runUntilWhistle(s_m, in, 1.0f, id);
    CHECK(wh == WH_NONE);
}

TEST(rules, shot_clock_violation_and_reset_on_new_possession) {
    Config cfg = makeCfg(105, DIFF_NORMAL);
    GPlayer& p = setupLive(s_m, cfg, 0, Vec2(4.0f, 0.0f));
    int id = (int)(&p - s_m.pl);
    CHECK(s_m.shotClockOn);
    CHECK(s_m.shotClock == 24.0f);
    s_m.shotClock = 0.5f;
    float gameClock = s_m.clock;
    Input none;
    float t = 0;
    int wh = runUntilWhistle(s_m, none, 2.0f, id, -1, &t);
    CHECK_MSG(wh == WH_SHOT_CLOCK, "whistle %d (%s)", wh, whistleName(wh));
    CHECK_MSG(t > 0.45f && t < 0.6f, "violation after %.2f s", t);
    // the game clock ran with the shot clock and stops on the whistle
    CHECK(fabsf((gameClock - s_m.clock) - t) < 0.05f);
    CHECK(!s_m.clockRun);
    for (int i = 0; i < 900 && s_m.phase != PH_LIVE; ++i) { setInput(s_m, none); tick(s_m); }
    CHECK(s_m.poss == 1);
    CHECK(s_m.shotClock > 23.0f);
    // with less game time left than shot time, the shot clock is switched off
    s_m.clock = 10.0f;
    resetShotClock(s_m, 24.0f);
    CHECK(!s_m.shotClockOn);
}

TEST(rules, dribbling_out_of_bounds_turns_the_ball_over) {
    Config cfg = makeCfg(106, DIFF_NORMAL);
    GPlayer& p = setupLive(s_m, cfg, 0, Vec2(4.0f, 6.4f));
    int id = (int)(&p - s_m.pl);
    idleTicks(s_m, 2, id);
    Input in;
    stickToward(s_m, Vec2(0, 1), in);
    int wh = runUntilWhistle(s_m, in, 3.0f, id);
    CHECK_MSG(wh == WH_OUT_OF_BOUNDS, "whistle %d (%s)", wh, whistleName(wh));
    for (int i = 0; i < 900 && s_m.phase != PH_LIVE; ++i) { Input none; setInput(s_m, none); tick(s_m); }
    CHECK(s_m.poss == 1);
}

TEST(rules, team_fouls_bonus_and_foul_out) {
    Config cfg = makeCfg(107, DIFF_NORMAL);
    GPlayer& v = setupLive(s_m, cfg, 0, Vec2(3.0f, 0.0f));
    int victim = (int)(&v - s_m.pl);
    int fouler = s_m.lineup[1][2];
    for (int k = 1; k <= 6; ++k) {
        setPhase(s_m, PH_LIVE);
        giveBall(s_m, s_m.pl[victim], false);
        callFoul(s_m, fouler, victim, FK_REACH, 1.0f);
        CHECK(s_m.phase == PH_WHISTLE && s_m.whistle == WH_FOUL);
        CHECK(s_m.teamFouls[1] == k);
        CHECK(s_m.pl[fouler].fouls == k);
        CHECK(s_m.pl[fouler].box.pf == k);
        if (k <= 4) {
            CHECK(!inBonus(s_m, 1));
            CHECK(s_m.restart == RS_INBOUND && s_m.restartTeam == 0);
        } else {
            CHECK(inBonus(s_m, 1));
            CHECK(s_m.restart == RS_FREETHROWS && s_m.restartCount == 2 && s_m.restartShooter == victim);
        }
    }
    // the sixth personal foul: off the floor at the dead ball, and he cannot return
    for (int i = 0; i < 60 * 30 && s_m.pl[fouler].onCourt; ++i) { Input none; setInput(s_m, none); tick(s_m); }
    CHECK(!s_m.pl[fouler].onCourt);
    int onFloor = 0;
    for (int i = 0; i < MAX_PLAYERS; ++i)
        if (s_m.pl[i].active && s_m.pl[i].team == 1 && s_m.pl[i].onCourt) ++onFloor;
    CHECK(onFloor == 5);
    autoSubs(s_m, true);
    CHECK(!s_m.pl[fouler].onCourt);
    // overtime: the bonus starts one foul earlier
    s_m.quarter = 4; s_m.teamFouls[1] = 4;
    CHECK(!inBonus(s_m, 1));
    s_m.quarter = 5;
    CHECK(inBonus(s_m, 1));
    s_m.teamFouls[1] = 3;
    CHECK(!inBonus(s_m, 1));
}

TEST(rules, shooting_fouls_award_two_or_three_free_throws) {
    Config cfg = makeCfg(108, DIFF_NORMAL);
    // fouled while gathering inside the arc: two shots
    GPlayer& a = setupLive(s_m, cfg, 0, Vec2(9.0f, 1.0f));
    callFoul(s_m, s_m.lineup[1][1], (int)(&a - s_m.pl), FK_SHOOTING, 1.0f);
    CHECK(s_m.whistle == WH_SHOOTING_FOUL);
    CHECK(s_m.restart == RS_FREETHROWS && s_m.restartCount == 2);
    // behind the arc: three shots
    GPlayer& b = setupLive(s_m, cfg, 0, Vec2(4.6f, 0.0f));
    CHECK(isThreeAt(s_m, b));
    callFoul(s_m, s_m.lineup[1][1], (int)(&b - s_m.pl), FK_SHOOTING, 1.0f);
    CHECK(s_m.restart == RS_FREETHROWS && s_m.restartCount == 3);
    // offensive foul: turnover, no free throws, ball to the defence
    GPlayer& c = setupLive(s_m, cfg, 0, Vec2(9.0f, 1.0f));
    int cid = (int)(&c - s_m.pl);
    callFoul(s_m, cid, s_m.lineup[1][1], FK_CHARGE, 1.0f);
    CHECK(s_m.whistle == WH_OFFENSIVE_FOUL);
    CHECK(s_m.restart == RS_INBOUND && s_m.restartTeam == 1);
    CHECK(s_m.pl[cid].box.tov == 1);
}

TEST(rules, intentional_foul_called_about_93_percent_of_the_time) {
    int trials = 80, called = 0, wrongCall = 0;
    for (int t = 0; t < trials; ++t) {
        Config cfg = makeCfg(2000 + t, DIFF_NORMAL);
        GPlayer& h = setupLive(s_m, cfg, 1, Vec2(-7.5f, 1.5f));
        int hid = (int)(&h - s_m.pl);
        int me = s_m.human;
        Input in;
        in.foulPressed = true;
        setInput(s_m, in); tick(s_m); park(s_m, me, hid);
        Input none;
        int wh = runUntilWhistle(s_m, none, 0.8f, me, hid);
        if (wh == WH_INTENTIONAL || wh == WH_SHOOTING_FOUL) {
            ++called;
            if (s_m.fouler != me) ++wrongCall;
        } else if (wh != WH_NONE) ++wrongCall;
    }
    float rate = (float)called / (float)trials;
    printf("    intentional fouls called: %d / %d (%.0f%%)\n", called, trials, rate * 100.0);
    CHECK(wrongCall == 0);
    CHECK_MSG(rate >= 0.84f && rate <= 1.0f, "rate %.2f", rate);
    // a grab that never reaches the ball handler is not a foul
    int phantom = 0;
    for (int t = 0; t < 12; ++t) {
        Config cfg = makeCfg(3000 + t, DIFF_NORMAL);
        GPlayer& h = setupLive(s_m, cfg, 1, Vec2(-7.5f, 1.5f));
        int hid = (int)(&h - s_m.pl);
        int me = s_m.human;
        placePlayer(s_m.pl[me], h.pos + Vec2(0.0f, 4.5f), 0.0f);
        Input in;
        in.foulPressed = true;
        setInput(s_m, in); tick(s_m); park(s_m, me, hid);
        Input none;
        if (runUntilWhistle(s_m, none, 0.8f, me, hid) == WH_INTENTIONAL) ++phantom;
    }
    CHECK(phantom == 0);
}

// =========================================================================
// shooting
// =========================================================================

static int highestShooter(Match& m, int team, bool best) {
    int pick = -1, ps = best ? -1 : 1000;
    for (int i = 0; i < MAX_PLAYERS; ++i) {
        GPlayer& p = m.pl[i];
        if (!p.active || p.team != team) continue;
        int s = shotSkill(p, SH_MID, false);
        if (best ? s > ps : s < ps) { ps = s; pick = i; }
    }
    return pick;
}

TEST(shooting, green_window_scales_with_skill_contest_distance_difficulty) {
    Config cfg = makeCfg(201, DIFF_NORMAL);
    GPlayer& h = setupLive(s_m, cfg, 0, Vec2(8.0f, 2.5f));
    int hid = (int)(&h - s_m.pl);
    // skill: same spot, every rostered player; the window grows with shooting skill
    int n = 0;
    float ws[MAX_PLAYERS]; int sk[MAX_PLAYERS];
    for (int i = 0; i < MAX_PLAYERS; ++i) {
        GPlayer& p = s_m.pl[i];
        if (!p.active || p.team != 0) continue;
        Vec2 keep = p.pos;
        p.pos = Vec2(8.0f, 2.5f);
        ws[n] = greenWindow(s_m, p, SH_MID);
        sk[n] = shotSkill(p, SH_MID, false);
        p.pos = keep;
        ++n;
    }
    CHECK(n >= 8);
    for (int a = 0; a < n; ++a)
        for (int b = 0; b < n; ++b)
            if (sk[a] > sk[b]) CHECK(ws[a] > ws[b]);
    float open = greenWindow(s_m, h, SH_MID);
    CHECK(open > 0.03f && open < 0.2f);
    // contest: a defender 0.8 m in front closes the window
    GPlayer& d = s_m.pl[s_m.lineup[1][0]];
    Vec2 toHoop = (hoopXZ(s_m, 0) - h.pos).norm();
    placePlayer(d, h.pos + toHoop * 0.8f, facingOf(toHoop * -1.0f));
    float nd = 0;
    float c = contestFactor(s_m, h, &nd);
    CHECK(c > 0.3f && nd < 0.85f);
    float contested = greenWindow(s_m, h, SH_MID);
    CHECK(contested < open * 0.9f);
    CHECK(fabsf(contested - open * (1.0f - 0.45f * c)) < 1e-4f);
    // a defender behind the shooter contests less than one in front
    placePlayer(d, h.pos - toHoop * 0.8f, 0.0f);
    CHECK(contestFactor(s_m, h, 0) < c);
    park(s_m, hid);
    // distance: the window closes quickly beyond 8 m
    placePlayer(h, hoopXZ(s_m, 0) - Vec2(7.5f, 0.0f), 0.0f);
    float w75 = greenWindow(s_m, h, SH_THREE);
    placePlayer(h, hoopXZ(s_m, 0) - Vec2(10.0f, 0.0f), 0.0f);
    float w10 = greenWindow(s_m, h, SH_THREE);
    placePlayer(h, hoopXZ(s_m, 0) - Vec2(13.0f, 0.0f), 0.0f);
    float w13 = greenWindow(s_m, h, SH_THREE);
    CHECK(w10 < w75 * 0.65f);
    CHECK(w13 < w10 * 0.5f);
    // difficulty (human side only): EASY 1.4x, HARD 0.72x
    placePlayer(h, Vec2(8.0f, 2.5f), 0.0f);
    s_m.cfg.difficulty = DIFF_NORMAL;
    float wn = greenWindow(s_m, h, SH_MID);
    s_m.cfg.difficulty = DIFF_EASY;
    float we = greenWindow(s_m, h, SH_MID);
    s_m.cfg.difficulty = DIFF_HARD;
    float wh = greenWindow(s_m, h, SH_MID);
    CHECK(fabsf(we / wn - 1.4f) < 1e-3f);
    CHECK(fabsf(wh / wn - 0.72f) < 1e-3f);
    GPlayer& cpu = s_m.pl[s_m.lineup[1][3]];
    Vec2 cpuSpot = hoopXZ(s_m, 1) + Vec2(4.5f, 2.0f) * (s_m.attack[1] == 0 ? 1.0f : -1.0f);
    placePlayer(cpu, cpuSpot, 0.0f);
    s_m.cfg.difficulty = DIFF_EASY;
    float ce = greenWindow(s_m, cpu, SH_MID);
    s_m.cfg.difficulty = DIFF_HARD;
    float ch = greenWindow(s_m, cpu, SH_MID);
    CHECK(ce == ch);
    s_m.cfg.difficulty = DIFF_NORMAL;
    // fatigue: an exhausted shooter has a smaller window
    h.energy = 30.0f;
    CHECK(greenWindow(s_m, h, SH_MID) < wn * 0.95f);
    h.energy = 100.0f;
    // shot type: layups are easier to time than fadeaways
    CHECK(greenWindow(s_m, h, SH_LAYUP) > greenWindow(s_m, h, SH_JUMPER));
    CHECK(greenWindow(s_m, h, SH_FADEAWAY) < greenWindow(s_m, h, SH_JUMPER));
}

TEST(shooting, make_chance_depends_on_timing_distance_fatigue_contest) {
    Config cfg = makeCfg(202, DIFF_NORMAL);
    GPlayer& h = setupLive(s_m, cfg, 0, Vec2(8.0f, 2.5f));
    int hid = (int)(&h - s_m.pl);
    Vec2 hoop = hoopXZ(s_m, 0);
    float good = shotMakeChance(s_m, h, SH_MID, 1.0f);
    float poor = shotMakeChance(s_m, h, SH_MID, 0.3f);
    float awful = shotMakeChance(s_m, h, SH_MID, 0.0f);
    CHECK(good > poor && poor > awful);
    CHECK(good <= 0.97f && awful >= 0.02f);
    // distance
    placePlayer(h, hoop - Vec2(4.5f, 0.0f), 0.0f);
    float mid45 = shotMakeChance(s_m, h, SH_MID, 1.0f);
    placePlayer(h, hoop - Vec2(6.8f, 0.0f), 0.0f);
    float mid68 = shotMakeChance(s_m, h, SH_MID, 1.0f);
    CHECK(mid68 < mid45);
    placePlayer(h, hoop - Vec2(7.4f, 0.0f), 0.0f);
    CHECK(isThreeAt(s_m, h));
    float three74 = shotMakeChance(s_m, h, SH_THREE, 1.0f);
    placePlayer(h, hoop - Vec2(9.5f, 0.0f), 0.0f);
    float three95 = shotMakeChance(s_m, h, SH_THREE, 1.0f);
    CHECK(three95 < three74 - 0.1f);
    CHECK(three74 < mid45);
    // layups beat jumpers from the same player
    placePlayer(h, hoop - Vec2(1.5f, 0.5f), 0.0f);
    CHECK(shotMakeChance(s_m, h, SH_LAYUP, 1.0f) > mid45);
    // fatigue
    placePlayer(h, hoop - Vec2(4.5f, 0.0f), 0.0f);
    h.energy = 35.0f;
    CHECK(shotMakeChance(s_m, h, SH_MID, 1.0f) < mid45 * 0.95f);
    h.energy = 100.0f;
    // contest
    GPlayer& d = s_m.pl[s_m.lineup[1][0]];
    placePlayer(d, h.pos + Vec2(0.7f, 0.0f), 0.0f);
    float contested = shotMakeChance(s_m, h, SH_MID, 1.0f);
    CHECK(contested < mid45 * 0.85f);
    park(s_m, hid);
    // movement: moving and fadeaway jumpers are harder than a set shot
    CHECK(shotMakeChance(s_m, h, SH_MOVING_JUMPER, 1.0f) < mid45);
    CHECK(shotMakeChance(s_m, h, SH_FADEAWAY, 1.0f) < mid45);
    // free throws ignore defenders; better shooters make more
    int best = highestShooter(s_m, 0, true), worst = highestShooter(s_m, 0, false);
    CHECK(best >= 0 && worst >= 0);
    if (best >= 0 && worst >= 0 && shotSkill(s_m.pl[best], SH_FREE_THROW, false) > shotSkill(s_m.pl[worst], SH_FREE_THROW, false))
        CHECK(shotMakeChance(s_m, s_m.pl[best], SH_FREE_THROW, 1.0f) > shotMakeChance(s_m, s_m.pl[worst], SH_FREE_THROW, 1.0f));
}

// Human jumper with the meter. releaseFill < 0: release at the ideal moment.
struct ShotOut { bool started, released, green, scored, missed; int pts; float err, window; };

static ShotOut humanJumper(Match& m, GPlayer& p, float releaseFill, float shotClockAfterRelease = -1, bool waitResult = true) {
    ShotOut o;
    memset(&o, 0, sizeof(o));
    int id = (int)(&p - m.pl);
    idleTicks(m, 3, id);
    Input in;
    in.shootPressed = true; in.shootDown = true;
    setInput(m, in); tick(m); park(m, id);
    o.started = p.state == PS_SHOOT && m.meter.active && m.meter.player == id;
    if (!o.started) return o;
    o.window = m.meter.green;
    float prev = m.meter.fill, step = 0.03f;
    int score0 = m.score[0];
    for (int i = 0; i < 180 && !p.released; ++i) {
        float f = m.meter.fill;
        if (f > prev) step = f - prev;
        prev = f;
        bool hold = releaseFill < 0 ? f + 1.5f * step < 1.0f : f < releaseFill;
        Input k;
        k.shootDown = hold;
        k.shootReleased = !hold;
        setInput(m, k); tick(m); park(m, id);
    }
    o.released = p.released && m.ball.mode == BM_SHOT;
    if (!o.released) return o;
    o.err = m.meter.result;
    o.green = m.ball.shotGreen;
    o.pts = m.ball.shotPts;
    if (shotClockAfterRelease >= 0) m.shotClock = shotClockAfterRelease;
    if (!waitResult) return o;
    Input none;
    for (int i = 0; i < 60 * 5; ++i) {
        setInput(m, none); tick(m); park(m, id);
        if (m.score[0] != score0) { o.scored = true; break; }
        if (m.ball.mode == BM_LOOSE || m.ball.holder >= 0 || m.ball.mode == BM_DEAD) { o.missed = true; break; }
    }
    if (o.scored) o.pts = m.score[0] - score0;
    return o;
}

TEST(shooting, green_release_always_scores) {
    static const Vec2 SPOTS[] = {Vec2(8.0f, 2.5f), Vec2(7.6f, -3.2f), Vec2(9.6f, 4.6f), Vec2(6.4f, 0.4f),
                                 Vec2(5.3f, 0.0f), Vec2(6.4f, -4.4f), Vec2(11.6f, 6.95f), Vec2(10.2f, -2.9f)};
    int greens = 0, made = 0, threes = 0;
    for (int s = 0; s < 8; ++s)
        for (int r = 0; r < 2; ++r) {
            Config cfg = makeCfg(300 + s * 13 + r, r ? DIFF_HARD : DIFF_NORMAL, 3 + s, 20 + s);
            GPlayer& p = setupLive(s_m, cfg, 0, SPOTS[s]);
            ShotOut o = humanJumper(s_m, p, -1, s == 3 ? 0.4f : -1.0f);
            CHECK_MSG(o.started && o.released, "spot %d: shot did not start/release", s);
            CHECK_MSG(o.green, "spot %d: timing err %.3f window %.3f", s, o.err, o.window);
            CHECK(fabsf(o.err) <= o.window);
            CHECK_MSG(o.scored, "spot %d run %d: green release did not score (missed %d)", s, r, o.missed);
            if (o.green) ++greens;
            if (o.scored) { ++made; if (o.pts == 3) ++threes; }
            CHECK(o.pts == (isThreeAt(s_m, p) ? 3 : 2));
            // the shot clock ran out with the ball in the air: the basket still counts
            if (s == 3) CHECK(s_m.whistle != WH_SHOT_CLOCK);
        }
    printf("    green releases: %d, made %d (threes %d)\n", greens, made, threes);
    CHECK(greens == 16 && made == 16 && threes >= 4);
}

TEST(shooting, badly_timed_release_is_not_green) {
    int greens = 0, makes = 0, n = 0;
    for (int r = 0; r < 12; ++r) {
        Config cfg = makeCfg(400 + r, DIFF_NORMAL, 5 + r, 30 + r);
        GPlayer& p = setupLive(s_m, cfg, 0, Vec2(7.0f, 3.0f + (float)(r % 3) - 1.0f));
        ShotOut o = humanJumper(s_m, p, r & 1 ? 0.62f : 1.38f);
        CHECK(o.started && o.released);
        if (!o.released) continue;
        ++n;
        CHECK_MSG(fabsf(o.err) > o.window, "err %.3f window %.3f", o.err, o.window);
        if (o.green) ++greens;
        if (o.scored) ++makes;
        CHECK(o.scored || o.missed);
    }
    printf("    mistimed releases: %d, green %d, made %d\n", n, greens, makes);
    CHECK(greens == 0);
    CHECK(makes < n);
}

TEST(shooting, lebon_window_is_total_and_unblockable) {
    Config cfg = makeCfg(501, DIFF_HARD, teams::CAKERS, 11, MODE_QUICK);
    init(s_m, cfg);
    int lebon = -1;
    for (int i = 0; i < MAX_PLAYERS; ++i)
        if (s_m.pl[i].active && roster::isLebon(s_m.pl[i].info)) lebon = i;
    CHECK(lebon >= 0 && s_m.pl[lebon].team == 0);
    if (lebon < 0) return;
    int made = 0, tries = 0, blocked = 0;
    for (int r = 0; r < 6; ++r) {
        init(s_m, cfg);
        setPhase(s_m, PH_LIVE);
        newPossession(s_m, 0, true);
        s_m.human = lebon;
        GPlayer& L = s_m.pl[lebon];
        Vec2 spot = r < 3 ? Vec2(5.0f, (float)r - 1.0f) : Vec2(8.0f, 4.0f);
        setState(L, PS_FREE);
        placePlayer(L, spot, facingOf(hoopXZ(s_m, 0) - spot));
        park(s_m, lebon);
        giveBall(s_m, L, false);
        startClock(s_m);
        CHECK(greenWindow(s_m, L, SH_THREE) == 1.0f);
        CHECK(greenWindow(s_m, L, SH_FADEAWAY) == 1.0f);
        // wildly early or late releases are still green
        ShotOut o;
        memset(&o, 0, sizeof(o));
        int id = lebon;
        idleTicks(s_m, 3, id);
        Input in;
        in.shootPressed = true; in.shootDown = true;
        setInput(s_m, in); tick(s_m); park(s_m, id);
        for (int i = 0; i < 180 && !L.released; ++i) {
            Input k;
            k.shootDown = s_m.meter.fill < (r & 1 ? 0.5f : 1.4f);
            setInput(s_m, k); tick(s_m); park(s_m, id);
        }
        CHECK(L.released && s_m.ball.mode == BM_SHOT);
        CHECK(s_m.ball.shotGreen);
        ++tries;
        // a defender's hand right on the ball, many times: never a block
        GPlayer& d = s_m.pl[s_m.lineup[1][4]];
        placePlayer(d, s_m.ball.ph.pos.xz() + Vec2(0.3f, 0.0f), 0.0f);
        for (int k = 0; k < 40; ++k) {
            d.contactThisAction = false;
            blockOrGoaltend(s_m, d, s_m.ball.ph.pos);
        }
        if (s_m.ball.shotBlocked) ++blocked;
        CHECK(s_m.ball.mode == BM_SHOT);
        park(s_m, lebon);
        int score0 = s_m.score[0];
        for (int i = 0; i < 60 * 5 && s_m.score[0] == score0; ++i) { Input none; setInput(s_m, none); tick(s_m); park(s_m, id); }
        if (s_m.score[0] > score0) ++made;
    }
    printf("    LEBON: %d / %d with mistimed releases, blocked %d\n", made, tries, blocked);
    CHECK(blocked == 0);
    CHECK(made == tries);
}

TEST(shooting, regular_shots_can_be_blocked_on_the_way_up) {
    int blocked = 0, n = 0;
    for (int r = 0; r < 10; ++r) {
        Config cfg = makeCfg(600 + r, DIFF_NORMAL, 6 + r, 26 + r);
        GPlayer& p = setupLive(s_m, cfg, 0, Vec2(7.5f, 1.0f));
        int id = (int)(&p - s_m.pl);
        idleTicks(s_m, 3, id);
        Input in;
        in.shootPressed = true; in.shootDown = true;
        setInput(s_m, in); tick(s_m); park(s_m, id);
        for (int i = 0; i < 180 && !p.released; ++i) {
            Input k;
            k.shootDown = s_m.meter.fill < 0.98f;
            setInput(s_m, k); tick(s_m); park(s_m, id);
        }
        if (!p.released || s_m.ball.mode != BM_SHOT) continue;
        ++n;
        GPlayer& d = s_m.pl[s_m.lineup[1][4]];
        placePlayer(d, s_m.ball.ph.pos.xz() + Vec2(0.3f, 0.0f), 0.0f);
        for (int k = 0; k < 40 && !s_m.ball.shotBlocked; ++k) {
            d.contactThisAction = false;
            blockOrGoaltend(s_m, d, s_m.ball.ph.pos);
        }
        if (s_m.ball.shotBlocked) {
            ++blocked;
            CHECK(s_m.ball.mode == BM_LOOSE && s_m.ball.reboundable);
            CHECK(d.box.blk == 1);
        }
    }
    CHECK(n == 10);
    CHECK(blocked == n);
}

TEST(rules, goaltending_counts_the_basket) {
    // a mistimed (missing) shot touched on its way down above the rim: the basket counts
    int counted = 0, n = 0;
    for (int r = 0; r < 6; ++r) {
        Config cfg = makeCfg(900 + r, DIFF_NORMAL, 4 + r, 33 - r);
        GPlayer& p = setupLive(s_m, cfg, 0, Vec2(7.2f, 1.0f - (float)r * 0.4f));
        int id = (int)(&p - s_m.pl);
        ShotOut o = humanJumper(s_m, p, 0.62f, -1, false);
        CHECK(o.released && !o.green);
        if (!o.released) continue;
        Vec3 rim = court::basketPos(s_m.attack[0]);
        bool reached = false;
        for (int i = 0; i < 180 && s_m.ball.mode == BM_SHOT; ++i) {
            const Vec3& bp = s_m.ball.ph.pos;
            float hd = (bp.xz() - Vec2(rim.x, rim.z)).len();
            if (s_m.ball.ph.vel.y < 0 && bp.y > court::RIM_H + 0.15f && hd < 1.2f && !s_m.ball.shotTouchedRim) { reached = true; break; }
            Input none; setInput(s_m, none); tick(s_m); park(s_m, id);
        }
        if (!reached) continue;
        ++n;
        int score0 = s_m.score[0], pts = s_m.ball.shotPts;
        GPlayer& d = s_m.pl[s_m.lineup[1][4]];
        placePlayer(d, s_m.ball.ph.pos.xz(), 0.0f);
        d.contactThisAction = false;
        blockOrGoaltend(s_m, d, s_m.ball.ph.pos);
        CHECK(s_m.whistle == WH_GOALTEND);
        CHECK(s_m.score[0] == score0 + pts);
        CHECK(!s_m.ball.shotBlocked);
        if (s_m.score[0] == score0 + pts) ++counted;
    }
    CHECK(n >= 4);
    CHECK(counted == n);
}

TEST(rules, free_throws_use_the_meter_and_stop_the_clock) {
    Config cfg = makeCfg(110, DIFF_NORMAL);
    GPlayer& p = setupLive(s_m, cfg, 0, Vec2(3.0f, 0.0f));
    int id = (int)(&p - s_m.pl);
    setupFreeThrows(s_m, id, 2, false);
    CHECK(s_m.phase == PH_FREETHROW && s_m.human == id);
    CHECK(!s_m.clockRun);
    float clock0 = s_m.clock;
    int score0 = s_m.score[0];
    int greens = 0;
    for (int k = 0; k < 2; ++k) {
        Input none;
        for (int i = 0; i < 600 && !(s_m.phase == PH_FREETHROW && p.hasBall && p.state != PS_FT && s_m.phaseT > 0.6f); ++i) {
            setInput(s_m, none); tick(s_m);
        }
        // hold the key: the free-throw motion starts with the meter
        bool started = false;
        for (int i = 0; i < 60 && !started; ++i) {
            Input in;
            in.shootPressed = i == 0; in.shootDown = true;
            setInput(s_m, in); tick(s_m);
            started = s_m.meter.active && s_m.meter.ft && s_m.meter.player == id;
        }
        CHECK_MSG(started, "free throw %d did not start the meter", k + 1);
        if (!started) return;
        float prev = s_m.meter.fill, step = 0.03f;
        for (int i = 0; i < 180 && !p.released; ++i) {
            float f = s_m.meter.fill;
            if (f > prev) step = f - prev;
            prev = f;
            Input in;
            in.shootDown = f + 1.5f * step < 1.0f;
            setInput(s_m, in); tick(s_m);
        }
        CHECK(p.released);
        if (s_m.ball.shotGreen) ++greens;
        int before = s_m.score[0];
        for (int i = 0; i < 60 * 4 && s_m.score[0] == before; ++i) { setInput(s_m, none); tick(s_m); }
        CHECK(s_m.score[0] == before + 1);
    }
    CHECK(greens == 2);
    CHECK(s_m.score[0] == score0 + 2);
    CHECK(p.box.ftm == 2 && p.box.fta == 2);
    CHECK(p.box.fga == 0);
    CHECK_MSG(s_m.clock == clock0, "clock ran during free throws: %.2f -> %.2f", clock0, s_m.clock);
}

// =========================================================================
// rebounding
// =========================================================================

TEST(rebound, box_out_seal_holds_position) {
    Config cfg = makeCfg(120, DIFF_NORMAL);
    init(s_m, cfg);
    setPhase(s_m, PH_LIVE);
    int did = s_m.lineup[1][4], aid = s_m.lineup[0][4];
    park(s_m, did, aid);
    float moved[2];
    for (int mode = 0; mode < 2; ++mode) {
        GPlayer& D = s_m.pl[did];
        GPlayer& A = s_m.pl[aid];
        setState(D, PS_FREE); setState(A, PS_FREE);
        placePlayer(D, Vec2(11.0f, 0.0f), 0.0f);
        placePlayer(A, Vec2(10.55f, 0.0f), 0.0f);
        A.vel = Vec2(3.0f, 0.0f);            // driving into the defender toward the rim
        D.boxOut = mode ? 1.0f : 0.0f;
        A.boxOut = 0.0f;
        separatePlayers(s_m);
        moved[mode] = D.pos.x - 11.0f;
        CHECK((D.pos - A.pos).len() > 0.5f);  // bodies no longer overlap
    }
    printf("    defender pushed %.3f m without a box-out, %.3f m sealed\n", moved[0], moved[1]);
    CHECK(moved[0] > 0.0f);
    CHECK(moved[1] < moved[0] * 0.6f);
}

TEST(rebound, ai_defenders_box_out_in_real_games) {
    ensureLeague();
    Config cfg = makeCfg(121, DIFF_NORMAL, 2, 17, MODE_FRANCHISE);
    cfg.humanTeam = -1;
    cfg.quarterSec = 120;
    init(s_m, cfg);
    int sealTicks = 0, shotTicks = 0;
    Input none;
    for (int i = 0; i < 60 * 240 && !s_m.finished; ++i) {
        setInput(s_m, none);
        tick(s_m);
        if (s_m.ball.mode != BM_SHOT) continue;
        ++shotTicks;
        for (int t = 0; t < 2; ++t)
            for (int k = 0; k < 5; ++k)
                if (onCourt(s_m, t, k)->boxOut > 0.9f) { ++sealTicks; t = 2; break; }
    }
    printf("    shots in the air %d ticks, a defender sealed in %d of them\n", shotTicks, sealTicks);
    CHECK(shotTicks > 300);
    CHECK(sealTicks > shotTicks / 10);
}

TEST(rebound, human_boxes_out_by_standing_between_man_and_rim) {
    Config cfg = makeCfg(122, DIFF_NORMAL);
    GPlayer& shooter = setupLive(s_m, cfg, 1, Vec2(-8.0f, 1.0f));
    int sid = (int)(&shooter - s_m.pl);
    int me = s_m.human;
    GPlayer& h = s_m.pl[me];
    CHECK(h.mark == sid);
    // the human stands 1 m off the shooter on the rim side: inside the reach of a box-out, outside a contest
    Vec2 toRim = (hoopXZ(s_m, 1) - shooter.pos).norm();
    placePlayer(h, shooter.pos + toRim * 1.0f, facingOf(toRim * -1.0f));
    startShot(s_m, shooter, false);
    Input none;
    bool sealed = false;
    for (int i = 0; i < 180 && !sealed; ++i) {
        setInput(s_m, none); tick(s_m); park(s_m, me, sid);
        if (s_m.ball.mode == BM_SHOT && h.boxOut > 0.9f) sealed = true;
    }
    CHECK(sealed);
    CHECK(h.an.clip == CLIP_BOX_OUT);
    // moving the stick is not a box-out
    GPlayer& s2 = setupLive(s_m, cfg, 1, Vec2(-8.0f, 1.0f));
    sid = (int)(&s2 - s_m.pl);
    GPlayer& h2 = s_m.pl[me];
    placePlayer(h2, s2.pos + toRim * 1.0f, 0.0f);
    startShot(s_m, s2, false);
    Input in;
    stickToward(s_m, Vec2(0, 1), in);
    sealed = false;
    for (int i = 0; i < 120; ++i) {
        setInput(s_m, in); tick(s_m); park(s_m, me, sid);
        if (h2.boxOut > 0.0f) sealed = true;
    }
    CHECK(!sealed);
}

// =========================================================================
// animation
// =========================================================================

static bool poseFinite(const anim::Pose& p) {
    for (int b = 0; b < anim::NUM_BONES; ++b)
        for (int k = 0; k < 3; ++k)
            if (!isfinite(p.rot[b][k]) || fabsf(p.rot[b][k]) > 6.3f) return false;
    return isfinite(p.root.x) && isfinite(p.root.y) && isfinite(p.root.z) && fabsf(p.root.x) < 3 && fabsf(p.root.y) < 3 && fabsf(p.root.z) < 3;
}

static float poseDiff(const anim::Pose& a, const anim::Pose& b) {
    float d = 0;
    for (int i = 0; i < anim::NUM_BONES; ++i)
        for (int k = 0; k < 3; ++k) d = fmaxf(d, fabsf(a.rot[i][k] - b.rot[i][k]));
    d = fmaxf(d, fabsf(a.root.x - b.root.x));
    d = fmaxf(d, fabsf(a.root.y - b.root.y));
    return fmaxf(d, fabsf(a.root.z - b.root.z));
}

TEST(animation, every_clip_is_valid) {
    anim::Pose p;
    for (int c = 0; c < NUM_CLIPS; ++c) {
        const char* nm = anim::clipName(c);
        CHECK(nm && nm[0]);
        float dur = anim::clipDuration(c);
        CHECK_MSG(dur > 0.2f && dur < 3.0f, "%s duration %.2f", nm, dur);
        for (int e = 0; e < NUM_EVENTS; ++e) {
            float t = anim::eventTime(c, e);
            CHECK(t == -1.0f || (t > 0.0f && t < 1.0f));
        }
        for (int k = 0; k <= 8; ++k)
            for (int mir = 0; mir < 2; ++mir) {
                anim::sampleClip(c, (float)k / 8.0f, mir != 0, p);
                CHECK_MSG(poseFinite(p), "%s t=%d/8 mirror %d", nm, k, mir);
            }
        // the pose changes over the clip (nothing is a frozen still)
        anim::Pose a, b;
        anim::sampleClip(c, 0.0f, false, a);
        float maxD = 0;
        for (int k = 1; k <= 8; ++k) { anim::sampleClip(c, (float)k / 8.0f, false, b); maxD = fmaxf(maxD, poseDiff(a, b)); }
        CHECK_MSG(maxD > 0.02f, "%s does not move (%.3f)", nm, maxD);
        // looping clips end where they start
        if (anim::clipLoops(c)) {
            anim::sampleClip(c, 1.0f, false, b);
            CHECK_MSG(poseDiff(a, b) < 0.03f, "%s loop seam %.3f", nm, poseDiff(a, b));
        }
    }
}

TEST(animation, action_clips_carry_their_events) {
    static const int RELEASE[] = {CLIP_JUMPSHOT, CLIP_FREE_THROW, CLIP_FADEAWAY, CLIP_LAYUP, CLIP_REVERSE_LAYUP, CLIP_DUNK_1H,
                                  CLIP_DUNK_2H, CLIP_DUNK_REVERSE, CLIP_DUNK_POWER, CLIP_PASS_CHEST, CLIP_PASS_BOUNCE,
                                  CLIP_PASS_OVERHEAD, CLIP_PASS_QUICK, CLIP_REF_TOSS};
    static const int CONTACT[] = {CLIP_STEAL_REACH, CLIP_BLOCK_JUMP, CLIP_CONTEST, CLIP_REBOUND, CLIP_JUMPBALL, CLIP_PUSH, CLIP_FOUL_GRAB, CLIP_CATCH};
    static const int BOUNCE[] = {CLIP_CROSSOVER, CLIP_BETWEEN_LEGS, CLIP_BEHIND_BACK, CLIP_SPIN};
    for (int c : RELEASE) CHECK_MSG(anim::eventTime(c, EV_RELEASE) > 0.0f, "%s has no release", anim::clipName(c));
    for (int c : CONTACT) CHECK_MSG(anim::eventTime(c, EV_CONTACT) > 0.0f, "%s has no contact", anim::clipName(c));
    for (int c : BOUNCE) {
        CHECK(anim::eventTime(c, EV_BOUNCE) > 0.0f);
        CHECK(anim::eventTime(c, EV_CROSS) > anim::eventTime(c, EV_BOUNCE));
    }
    // jumps: the ball leaves / the hand arrives before the feet come down
    for (int c = 0; c < NUM_CLIPS; ++c) {
        float land = anim::eventTime(c, EV_LAND);
        if (land < 0) continue;
        float rel = anim::eventTime(c, EV_RELEASE), con = anim::eventTime(c, EV_CONTACT), hang = anim::eventTime(c, EV_HANG);
        if (rel > 0) CHECK(rel < land);
        if (con > 0) CHECK(con < land);
        if (hang > 0) CHECK(hang > rel && hang < land);
    }
    // only the moves meant to be left/right variants are layered on the upper body
    CHECK(anim::clipMask(CLIP_DRIBBLE_RUN) != anim::clipMask(CLIP_RUN));
}

TEST(animation, animator_fires_events_once_and_crossfades_smoothly) {
    anim::Animator a;
    a.reset(CLIP_IDLE_BALL);
    for (int i = 0; i < 20; ++i) a.update(DT);
    anim::Pose before, after;
    a.evaluate(before);
    a.play(CLIP_JUMPSHOT, 0.12f, false, 1.0f);
    a.update(DT);
    a.evaluate(after);
    CHECK_MSG(poseDiff(before, after) < 0.12f, "pop at cross-fade start %.3f", poseDiff(before, after));
    int releases = 0, lands = 0, ticks = 1;
    float relAt = -1;
    if (a.event(EV_RELEASE)) { ++releases; relAt = a.t; }
    while (!a.finished && ticks < 600) {
        a.update(DT);
        ++ticks;
        if (a.event(EV_RELEASE)) { ++releases; relAt = a.t; }
        if (a.event(EV_LAND)) ++lands;
    }
    CHECK(a.finished);
    CHECK(releases == 1 && lands == 1);
    CHECK(fabsf(relAt - anim::eventTime(CLIP_JUMPSHOT, EV_RELEASE)) < 0.03f);
    CHECK_MSG(fabsf(ticks * DT - anim::clipDuration(CLIP_JUMPSHOT)) < 0.05f, "finished after %.2f s", ticks * DT);
    // playback rate scales the duration
    a.play(CLIP_JUMPSHOT, 0.0f, false, 1.25f);
    ticks = 0;
    while (!a.finished && ticks < 600) { a.update(DT); ++ticks; }
    CHECK(fabsf(ticks * DT - anim::clipDuration(CLIP_JUMPSHOT) / 1.25f) < 0.05f);
    // loops never finish
    a.play(CLIP_RUN, 0.1f);
    for (int i = 0; i < 300; ++i) a.update(DT);
    CHECK(!a.finished);
    // successive frames stay continuous through a whole move
    a.reset(CLIP_DRIBBLE);
    a.play(CLIP_CROSSOVER, 0.08f);
    anim::Pose prev, cur;
    a.evaluate(prev);
    float worst = 0;
    while (!a.finished) {
        a.update(DT);
        a.evaluate(cur);
        worst = fmaxf(worst, poseDiff(prev, cur));
        prev = cur;
    }
    CHECK_MSG(worst < 0.35f, "largest per-frame jump %.3f rad", worst);
}

TEST(animation, mirroring_is_symmetric) {
    static const int CLIPS[] = {CLIP_JUMPSHOT, CLIP_LAYUP, CLIP_CROSSOVER, CLIP_RUN, CLIP_PASS_CHEST, CLIP_DUNK_1H};
    for (int c : CLIPS)
        for (int k = 0; k <= 4; ++k) {
            anim::Pose a, b;
            anim::sampleClip(c, k / 4.0f, false, a);
            anim::sampleClip(c, k / 4.0f, true, b);
            anim::mirrorPose(b);
            CHECK_MSG(poseDiff(a, b) < 1e-4f, "%s mirror %.5f", anim::clipName(c), poseDiff(a, b));
        }
    // a one-handed move really differs from its mirror
    anim::Pose a, b;
    anim::sampleClip(CLIP_DUNK_1H, 0.4f, false, a);
    anim::sampleClip(CLIP_DUNK_1H, 0.4f, true, b);
    CHECK(poseDiff(a, b) > 0.1f);
}

TEST(animation, players_move_with_individual_variation) {
    Config cfg = makeCfg(701, DIFF_NORMAL);
    init(s_m, cfg);
    int distinct = 0;
    for (int i = 0; i < MAX_PLAYERS; ++i) {
        if (!s_m.pl[i].active) continue;
        bool dup = false;
        for (int j = 0; j < i; ++j) {
            if (!s_m.pl[j].active) continue;
            const anim::Animator &a = s_m.pl[i].an, &b = s_m.pl[j].an;
            if (a.lean == b.lean && a.armSwing == b.armSwing && a.headTilt == b.headTilt) dup = true;
        }
        if (!dup) ++distinct;
        CHECK(fabsf(s_m.pl[i].an.lean) < 0.06f);
        CHECK(s_m.pl[i].an.armSwing >= 0.9f && s_m.pl[i].an.armSwing <= 1.12f);
    }
    CHECK_MSG(distinct >= 14, "only %d distinct movement styles", distinct);
    // the same clip at the same moment looks different on two players with different styles
    int pi = -1, pj = -1;
    for (int i = 0; i < MAX_PLAYERS && pj < 0; ++i)
        for (int j = i + 1; j < MAX_PLAYERS; ++j)
            if (s_m.pl[i].active && s_m.pl[j].active && s_m.pl[i].an.lean != s_m.pl[j].an.lean) { pi = i; pj = j; break; }
    CHECK(pi >= 0);
    if (pi < 0) return;
    anim::Pose a, b;
    s_m.pl[pi].an.reset(CLIP_RUN);
    s_m.pl[pj].an.reset(CLIP_RUN);
    s_m.pl[pi].an.evaluate(a);
    s_m.pl[pj].an.evaluate(b);
    CHECK_MSG(poseDiff(a, b) >= 0.005f, "pose difference %.4f", poseDiff(a, b));
}

// =========================================================================
// memory
// =========================================================================

TEST(memory, arena_and_crowd_under_one_megabyte) {
    for (int q = 0; q < 3; ++q) {
        gfx::arenaReset(0);
        CHECK(stadium::build(0, 5, q));
        uint32_t total = gfx::arenaUsed() + stadium::textureMemoryBytes() + stadium::crowdMemoryBytes();
        printf("    quality %d: arena + crowd %u B (%.2f MB), %u spectators\n", q, (unsigned)total, total / 1048576.0, (unsigned)stadium::crowdCount());
        CHECK(total < 1024u * 1024u);
        CHECK(stadium::crowdCount() > 500);
    }
}

TEST(memory, match_meshes_fit_the_arena_and_never_leak) {
    uint32_t first[3] = {0, 0, 0};
    for (int round = 0; round < 3; ++round)
        for (int q = 0; q < 3; ++q) {
            Config cfg = makeCfg(800 + round, DIFF_NORMAL, round * 7, 44 - round * 5);
            cfg.quality = q;
            CHECK(init(s_m, cfg));
            uint32_t used = gfx::arenaUsed();
            CHECK(used > 0 && used <= gfx::arenaCapacity());
            if (round == 0) first[q] = used;
            // a new game reuses the same memory: nothing accumulates between games
            else CHECK_MSG(used <= first[q] + 16 * 1024, "q%d round %d: %u vs %u", q, round, (unsigned)used, (unsigned)first[q]);
        }
}

TEST(memory, static_structures_stay_within_budget) {
    printf("    Match %u B, franchise::State %u B, league %u B, Settings %u B\n", (unsigned)sizeof(Match),
           (unsigned)sizeof(franchise::State), (unsigned)sizeof(s_league), (unsigned)sizeof(settings::Settings));
    CHECK(sizeof(Match) < 64u * 1024u);
    CHECK(sizeof(franchise::State) < 48u * 1024u);
    CHECK(sizeof(s_league) < 24u * 1024u);
    CHECK(sizeof(settings::Settings) < 256u);
    // two 320x240 16-bit buffers plus the paused-frame copy
    uint32_t screens = 3u * 320u * 240u * 2u;
    uint32_t staticTotal = screens + (uint32_t)sizeof(Match) + (uint32_t)sizeof(franchise::State) + (uint32_t)sizeof(s_league);
    uint32_t heapPeak = gfx::arenaCapacity() + stadium::textureMemoryBytes() + stadium::crowdMemoryBytes() + 2u * (uint32_t)sizeof(gfx::MeshBuilder);
    printf("    static %u B + heap peak %u B = %.2f MB (of ~64 MB)\n", (unsigned)staticTotal, (unsigned)heapPeak, (staticTotal + heapPeak) / 1048576.0);
    CHECK(staticTotal + heapPeak < 4u * 1024u * 1024u);
}
