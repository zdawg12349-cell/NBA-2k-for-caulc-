// RetroHoops45 - team AI: 5-out spacing offense with cuts, ball screens and shot
// selection by expected value; man-to-man defense with help, switches, contests,
// box-outs, rebounding and late-game intentional fouls. Difficulty changes
// reaction time, decision quality and how aggressively the AI gambles.
#include "match_internal.h"

using namespace m3d;

namespace game {

enum AiRole { AR_NONE = 0, AR_CRASH, AR_RETREAT, AR_CUT, AR_SCREEN, AR_ROLL, AR_BOXOUT };

float aiReaction(const Match& m) {
    static const float R[3] = {0.55f, 0.35f, 0.2f};
    return R[m.cfg.difficulty];
}

static bool isCpu(const Match& m, const GPlayer& p) { return m.cfg.humanTeam < 0 || p.team != m.cfg.humanTeam; }

static float reactFor(const Match& m, const GPlayer& p) {
    float base = isCpu(m, p) ? aiReaction(m) : 0.3f;
    return base * (0.75f + p.aiReact) ;
}

// hoop-local frame: f = distance from the basket toward mid-court, l = lateral
static Vec2 hoopLocal(const Match& m, int team, float f, float l) {
    int hoop = m.attack[team];
    Vec3 h = court::basketPos(hoop);
    float sg = court::hoopSign(hoop);
    return Vec2(h.x - sg * f, l);
}

static Vec2 basketXZ(const Match& m, int team) {
    Vec3 h = hoopPos(m, team);
    return Vec2(h.x, h.z);
}

static float nearestOpp(Match& m, const GPlayer& p, GPlayer** who = 0) {
    float best = 99;
    for (int i = 0; i < 5; ++i) {
        GPlayer* d = onCourt(m, 1 - p.team, i);
        float dd = (d->pos - p.pos).len();
        if (dd < best) { best = dd; if (who) *who = d; }
    }
    return best;
}

static bool inFrontcourt(const Match& m, int team, const Vec2& p) {
    return m.attack[team] == 1 ? p.x > 0.3f : p.x < -0.3f;
}

// ------------------------------------------------------------------ offense spots
static Vec2 formationSpot(Match& m, const GPlayer& p, int idx) {
    int style = teams::def(p.team == 0 ? m.cfg.home : m.cfg.away).style;
    // ball side: keep the weak side spaced
    GPlayer* bh = ballHandler(m);
    float ballL = 0;
    if (bh) {
        Vec2 b = bh->pos;
        ballL = b.z;
    }
    Vec2 s;
    switch (idx) {
    case 0: s = hoopLocal(m, p.team, 7.8f, 0.0f); break;
    case 1: s = (style == STYLE_THREE) ? hoopLocal(m, p.team, 0.3f, 6.9f) : hoopLocal(m, p.team, 5.4f, 5.6f); break;
    case 2: s = hoopLocal(m, p.team, 5.4f, -5.6f); break;
    case 3: s = (style == STYLE_THREE || style == STYLE_PACE) ? hoopLocal(m, p.team, 0.3f, -6.9f) : hoopLocal(m, p.team, 4.4f, 2.6f); break;
    default: {
        // the big works the low post on the ball side
        float side = ballL >= 0 ? 1.0f : -1.0f;
        s = (style == STYLE_THREE) ? hoopLocal(m, p.team, 4.6f, -side * 2.8f) : hoopLocal(m, p.team, 1.0f, side * 2.75f);
        break;
    }
    }
    // spacing: move away from the ball handler if he is standing on this spot
    if (bh && bh != &p && (bh->pos - s).len() < 3.2f) {
        Vec2 alt = hoopLocal(m, p.team, idx <= 2 ? 0.4f : 4.6f, s.z >= 0 ? -6.0f : 6.0f);
        if (idx == 0) alt = hoopLocal(m, p.team, 6.6f, bh->pos.z > 0 ? -4.2f : 4.2f);
        s = alt;
    }
    return s;
}

// ------------------------------------------------------------------ evaluation
static float expectedShotValue(Match& m, GPlayer& p) {
    bool drive;
    int type = pickShotType(m, p, &drive);
    float c = shotMakeChance(m, p, type, 0.85f);
    float pts = isThreeAt(m, p) && !drive ? 3.0f : 2.0f;
    int style = teams::def(p.team == 0 ? m.cfg.home : m.cfg.away).style;
    if (style == STYLE_THREE && pts == 3.0f) c *= 1.08f;
    if (style == STYLE_POWER && pts == 3.0f) c *= 0.85f;
    if (roster::isLebon(p.info)) c = 1.0f;
    return c * pts;
}

static bool laneOpen(Match& m, const GPlayer& p) {
    Vec2 b = basketXZ(m, p.team);
    Vec2 ab = b - p.pos;
    float L2 = ab.len2();
    if (L2 < 1e-3f) return true;
    for (int i = 0; i < 5; ++i) {
        GPlayer* d = onCourt(m, 1 - p.team, i);
        float t = clampf((d->pos - p.pos).dot(ab) / L2, 0, 1);
        if (t < 0.05f) continue;
        Vec2 q = p.pos + ab * t;
        float dd = (d->pos - q).len();
        if (dd < 1.15f && d->beatenT <= 0) return false;
    }
    return true;
}

static float driveValue(Match& m, GPlayer& p) {
    float d = distToOwnTarget(m, p);
    if (d > 9.0f || !laneOpen(m, p)) return 0;
    const uint8_t* a = p.info->attr;
    float fin = canDunk(p) ? fmax_(a[roster::A_LAYUP], a[roster::A_DUNK]) : a[roster::A_LAYUP];
    float v = (0.38f + fin * 0.0038f) * 2.0f;
    v *= 0.85f + a[roster::A_SPEED] * 0.0016f;
    int style = teams::def(p.team == 0 ? m.cfg.home : m.cfg.away).style;
    if (style == STYLE_SLASH || style == STYLE_POWER) v *= 1.08f;
    int protect = 0;
    Vec2 b = basketXZ(m, p.team);
    Vec2 th = (b - p.pos).norm();
    for (int i = 0; i < 5; ++i) {
        GPlayer* df = onCourt(m, 1 - p.team, i);
        if (df->beatenT > 0) continue;
        Vec2 r = df->pos - p.pos;
        float rl = r.len();
        if (rl < 2.0f && r.dot(th) > 0.4f * rl) {
            // a set defender in front: the drive only works with a handle edge
            float edge = (a[roster::A_HANDLE] + a[roster::A_SPEED] - df->info->attr[roster::A_DEFENSE] - df->info->attr[roster::A_SPEED]) / 80.0f;
            v *= clampf(0.68f + edge, 0.4f, 1.0f);
        }
        if ((df->pos - b).len() < 3.2f) ++protect;
    }
    v *= fmax_(0.3f, 1.0f - 0.2f * (float)protect);
    if (roster::isLebon(p.info)) v = 2.2f;
    return v - d * 0.04f;
}

// ------------------------------------------------------------------ ball handler
static int choosePassType(Match& m, GPlayer& p, GPlayer& r) {
    float dist = (r.pos - p.pos).len();
    float risk = passLaneRisk(m, p, r);
    if (dist > 10.0f) return PT_OVERHEAD;
    if (risk > 0.35f && dist < 7.5f) return PT_BOUNCE;
    if (dist < 4.5f && (rnd(m) & 3) == 0) return PT_QUICK;
    return PT_CHEST;
}

static void ballHandlerAI(Match& m, GPlayer& p) {
    Ball& b = m.ball;
    Vec2 hoop = basketXZ(m, p.team);
    float d = distToOwnTarget(m, p);
    bool front = inFrontcourt(m, p.team, p.pos);
    float sc = m.shotClockOn ? m.shotClock : 24.0f;
    bool lebon = roster::isLebon(p.info);
    // keep driving if committed
    if (canAct(p) && ((m.shotClockOn && sc < 1.3f) || (p.paintT > 1.6f && d < 4.6f))) {
        startShot(m, p, false);
        p.aiRole = AR_NONE;
        return;
    }
    if (p.aiRole == AR_CUT && b.mode == BM_DRIBBLE) {
        walkTo(p, hoop, 1.0f);
        p.wantSprint = true;
        if (d < 3.2f) { startShot(m, p, false); p.aiRole = AR_NONE; }
        else if (!laneOpen(m, p) && d > 4.5f && (rnd(m) & 7) == 0) p.aiRole = AR_NONE;
        return;
    }
    p.aiT -= DT;
    if (p.paintT > 1.9f) p.aiT = 0;      // three-second awareness: decide now
    if (p.aiT > 0) {
        // keep moving toward the current spot while thinking
        if (b.mode == BM_DRIBBLE) walkTo(p, p.aiSpot, front ? 0.55f : 0.9f);
        else p.wantMove = Vec2();
        return;
    }
    p.aiT = reactFor(m, p) * (0.8f + rndf(m) * 0.6f);
    bool holding = b.mode == BM_HELD;
    // backcourt: bring it up (fast break when the defense is behind the ball)
    if (!front && b.mode == BM_DRIBBLE) {
        int ahead = 0;
        for (int i = 0; i < 5; ++i) {
            GPlayer* df = onCourt(m, 1 - p.team, i);
            if ((df->pos - hoop).len() < (p.pos - hoop).len()) ++ahead;
        }
        p.aiSpot = hoopLocal(m, p.team, 7.6f, clampf(p.pos.z, -3.0f, 3.0f));
        walkTo(p, p.aiSpot, ahead <= 2 ? 1.0f : 0.8f);
        p.wantSprint = ahead <= 2;
        // hit a teammate who is already ahead and open
        int t = choosePassTarget(m, p, (hoop - p.pos).norm(), false);
        if (t >= 0 && ahead <= 3) {
            GPlayer& r = m.pl[t];
            if (inFrontcourt(m, p.team, r.pos) && (r.pos - hoop).len() < (p.pos - hoop).len() - 4.0f &&
                nearestOpp(m, r) > 3.0f && passLaneRisk(m, p, r) < 0.25f) {
                startPass(m, p, t, choosePassType(m, p, r));
            }
        }
        return;
    }
    if (!front && holding) {
        // got it in the backcourt after an inbound: dribble up
        p.wantMove = (hoop - p.pos).norm();
        return;
    }
    // ---- frontcourt decision
    float nd;
    GPlayer* closest = 0;
    nd = nearestOpp(m, p, &closest);
    float shootV = expectedShotValue(m, p);
    float driveV = b.mode == BM_DRIBBLE || !p.dribbleUsed ? driveValue(m, p) : 0;
    // best pass
    int bestT = -1; float passV = 0;
    for (int i = 0; i < 5; ++i) {
        int id = m.lineup[p.team][i];
        if (id == (int)(&p - m.pl)) continue;
        GPlayer& r = m.pl[id];
        if (r.state != PS_FREE && r.state != PS_ALLEYOOP) continue;
        float risk = passLaneRisk(m, p, r);
        if (risk > 0.45f) continue;
        float v = expectedShotValue(m, r) * clampf(nearestOpp(m, r) / 2.5f, 0.4f, 1.15f) - risk * 0.8f;
        if (r.wantBallT > 0) v += 0.6f;
        if (!inFrontcourt(m, p.team, r.pos)) v -= 2.0f;
        if (v > passV) { passV = v; bestT = id; }
    }
    float openness = clampf(nd / 2.5f, 0.3f, 1.2f);
    shootV *= openness;
    float early = (sc > 18.0f && d > 3.0f) ? 0.25f : 0.0f;   // don't jack the first look
    // urgency ramps up as the shot clock runs: take the decent look at 8 s
    // rather than the contested heave at the horn
    float hurry = (sc < 11.0f ? (11.0f - sc) * 0.07f : 0.0f) + (sc < 5.0f ? (5.0f - sc) * 0.2f : 0.0f);
    // difficulty: easy AI takes worse shots
    static const float Q[3] = {0.82f, 1.0f, 1.1f};
    float sel = isCpu(m, p) ? Q[m.cfg.difficulty] : 1.0f;
    if (lebon) { shootV = d < 8.4f ? 2.6f : 0.4f; }
    // late-game clock management: leading team with the shot clock off milks the clock
    bool milk = m.quarter >= 4 && m.clock < 24.0f && !m.shotClockOn && m.score[p.team] > m.score[1 - p.team] && m.clock > 4.0f;
    if (milk) { shootV = 0; driveV = 0; }
    // trailing at the end: launch it
    if (m.quarter >= 4 && m.clock < 4.0f && m.clockRun && m.score[p.team] <= m.score[1 - p.team]) hurry += 3.0f;
    if (p.paintT > 1.9f && d < 3.5f) { startShot(m, p, false); return; }
    if (holding && p.dribbleUsed) {
        // picked up: pass or shoot now
        if (bestT >= 0 && (passV > shootV + 0.1f || shootV < 0.7f) && hurry < 2.0f) startPass(m, p, bestT, choosePassType(m, p, m.pl[bestT]));
        else startShot(m, p, false);
        return;
    }
    float shootT = (0.86f + early) / sel - hurry;
    if (shootV >= shootT && (driveV <= shootV + 0.15f || d > 7.0f)) { startShot(m, p, false); return; }
    // lob to a cutter for the alley-oop: only a cutter who has beaten his man,
    // with no help defender at the rim, and only now and then
    if (m.time - m.lastOopT > 50.0f && p.info->attr[roster::A_PASS] > 60) {
        for (int i = 0; i < 5; ++i) {
            int id = m.lineup[p.team][i];
            GPlayer& r = m.pl[id];
            if (&r == &p || r.aiRole != AR_CUT || r.state != PS_FREE) continue;
            if (r.info->attr[roster::A_DUNK] < 70 && !roster::isLebon(r.info)) continue;
            float rh = (r.pos - hoop).len();
            if (rh > 7.0f || nearestOpp(m, r) < 2.2f) continue;
            bool helped = false;
            for (int k = 0; k < 5; ++k) {
                GPlayer* df = onCourt(m, 1 - p.team, k);
                if ((df->pos - hoop).len() < rh - 0.5f || (df->pos - hoop).len() < 2.0f) helped = true;
            }
            if (helped) continue;
            int style = teams::def(p.team == 0 ? m.cfg.home : m.cfg.away).style;
            if ((rnd(m) % (style == STYLE_SLASH || style == STYLE_PACE ? 3 : 5)) != 0) continue;
            if (startAlleyOop(m, p, r)) { m.lastOopT = m.time; startPass(m, p, id, PT_LOB); return; }
        }
    }
    // the ball stuck in one player's hands: swing it before the clock forces a bad shot
    float stag = clampf(((float)p.dribbles - 5.0f) * 0.07f, 0.0f, 0.5f) * (nd < 1.3f ? 1.3f : 1.0f);
    if (bestT >= 0 && passV > fmax_(shootV, driveV) + 0.22f - hurry * 0.2f - stag) {
        startPass(m, p, bestT, choosePassType(m, p, m.pl[bestT]));
        return;
    }
    if (driveV > 1.0f / sel && driveV >= shootV + 0.05f) {
        p.aiRole = AR_CUT;      // attack the rim
        if (holding && !p.dribbleUsed) p.wantMove = (hoop - p.pos).norm();
        return;
    }
    if (hurry > 1.5f || sc < 1.6f) { startShot(m, p, false); return; }
    // create: dribble move against a tight defender
    if (b.mode == BM_DRIBBLE && closest && nd < 1.5f && p.info->attr[roster::A_HANDLE] > 45 && (rnd(m) % (p.dribbles > 4 || sc < 10.0f ? 2 : 4)) == 0) {
        int mv;
        uint32_t r = rnd(m) % 10;
        float sh = p.info->attr[roster::A_THREE] > 75 || p.info->attr[roster::A_MID] > 78 ? 1.0f : 0.0f;
        if (r < 3) mv = DM_CROSSOVER;
        else if (r < 5) mv = DM_BETWEEN_LEGS;
        else if (r < 6) mv = DM_BEHIND_BACK;
        else if (r < 7) mv = DM_SPIN;
        else if (r < 8 || sh == 0) mv = DM_HESITATION;
        else mv = DM_STEPBACK;
        startDribbleMove(m, p, mv);
        return;
    }
    if (holding && !p.dribbleUsed) {
        // triple threat: jab into a dribble toward space
        Vec2 side(-(hoop - p.pos).z, (hoop - p.pos).x);
        p.wantMove = side.norm() * ((rnd(m) & 1) ? 1.0f : -1.0f);
        return;
    }
    // probe: wander between the top and the wings
    Vec2 spot = formationSpot(m, p, onCourtIndex(m, (int)(&p - m.pl)));
    float jitter = (rndf(m) - 0.5f) * 5.0f;
    p.aiSpot = Vec2(spot.x, clampf(spot.z + jitter, -court::HALF_WID + 1.0f, court::HALF_WID - 1.0f));
    walkTo(p, p.aiSpot, 0.5f);
}

// ------------------------------------------------------------------ off-ball offense
static void offBallAI(Match& m, GPlayer& p, int idx) {
    Ball& b = m.ball;
    Vec2 hoop = basketXZ(m, p.team);
    GPlayer* bh = ballHandler(m);
    p.aiCutT -= DT;
    // three-second awareness: step out of the lane the short way
    if (p.paintT > 1.1f) {
        p.aiRole = AR_NONE;
        float side = p.pos.z >= 0 ? 1.0f : -1.0f;
        walkTo(p, Vec2(p.pos.x, side * (court::LANE_HALF + 1.2f)), 1.0f);
        p.wantSprint = p.paintT > 2.0f;
        return;
    }
    if (p.aiRole == AR_CRASH) {
        if (b.mode == BM_SHOT || b.mode == BM_LOOSE) return;   // rebounding code runs
        p.aiRole = AR_NONE;
    }
    if (p.aiRole == AR_CUT) {
        if (p.aiCutT <= 0 || (p.pos - hoop).len() < 1.4f) {
            p.aiRole = AR_NONE;
            p.aiNextCut = 5.0f + rndf(m) * 6.0f;
        } else {
            Vec2 tgt = hoop + (p.pos - hoop).norm() * 1.1f;
            walkTo(p, tgt, 1.0f);
            p.wantSprint = true;
            return;
        }
    }
    if (p.aiRole == AR_SCREEN) {
        if (!bh || p.aiCutT <= 0) { p.aiRole = AR_ROLL; p.aiCutT = 1.6f; }
        else {
            GPlayer& dm = m.pl[bh->mark >= 0 ? bh->mark : 0];
            GPlayer* guard = 0;
            for (int i = 0; i < 5; ++i) { GPlayer* d = onCourt(m, 1 - p.team, i); if (d->mark == (int)(bh - m.pl)) guard = d; }
            (void)dm;
            if (guard) {
                Vec2 side = (guard->pos - bh->pos);
                Vec2 perp(-side.z, side.x);
                Vec2 tgt = guard->pos + perp.norm() * 0.6f * (idx & 1 ? 1.0f : -1.0f);
                walkTo(p, tgt, 0.9f);
                if ((p.pos - tgt).len() < 0.4f) p.wantMove = Vec2();
            }
            return;
        }
    }
    if (p.aiRole == AR_ROLL) {
        if (p.aiCutT <= 0) p.aiRole = AR_NONE;
        else { walkTo(p, hoop + (p.pos - hoop).norm() * 1.6f, 1.0f); return; }
    }
    p.aiNextCut -= DT;
    if (bh && p.aiNextCut <= 0 && inFrontcourt(m, p.team, bh->pos) && b.mode != BM_SHOT) {
        int style = teams::def(p.team == 0 ? m.cfg.home : m.cfg.away).style;
        if (idx >= 3 && (rnd(m) % 3) == 0 && (bh->pos - p.pos).len() < 9.0f) {
            p.aiRole = AR_SCREEN;
            p.aiCutT = 2.2f;
        } else if (style != STYLE_THREE || (rnd(m) & 1)) {
            p.aiRole = AR_CUT;
            p.aiCutT = 2.0f;
        }
        p.aiNextCut = 5.0f + rndf(m) * 7.0f;
        return;
    }
    // transition: run the floor
    Vec2 spot = formationSpot(m, p, idx);
    bool far = (p.pos - spot).len() > 6.0f;
    walkTo(p, spot, far ? 1.0f : 0.55f);
    p.wantSprint = far;
}

// ------------------------------------------------------------------ defense
static void updateSwitches(Match& m, int team) {
    GPlayer* bh = ballHandler(m);
    if (!bh || bh->team == team) return;
    int bhId = (int)(bh - m.pl);
    GPlayer* guard = 0;
    for (int i = 0; i < 5; ++i) { GPlayer* d = onCourt(m, team, i); if (d->mark == bhId) guard = d; }
    if (!guard) return;
    float gd = (guard->pos - bh->pos).len();
    if (gd < 2.6f) return;
    // a teammate much closer to the ball takes him; trade assignments
    GPlayer* best = 0; float bd = gd - 1.2f;
    for (int i = 0; i < 5; ++i) {
        GPlayer* d = onCourt(m, team, i);
        if (d == guard) continue;
        float dd = (d->pos - bh->pos).len();
        if (dd < bd && dd < 1.8f) { bd = dd; best = d; }
    }
    if (best) {
        int8_t t = best->mark;
        best->mark = guard->mark;
        guard->mark = t;
    }
}

static void defenseAI(Match& m, GPlayer& p) {
    Ball& b = m.ball;
    if (p.mark < 0) return;
    GPlayer& man = m.pl[p.mark];
    Vec2 hoop = basketXZ(m, man.team);
    Vec2 ballP = b.ph.pos.xz();
    GPlayer* bh = ballHandler(m);
    bool onBall = bh == &man;
    bool cpu = isCpu(m, p);
    p.aiT -= DT;
    // late game: trailing defense fouls on purpose
    if (cpu && onBall && m.quarter >= 4 && m.clock < 40.0f && m.clock > 0.5f && m.clockRun) {
        int diff = m.score[man.team] - m.score[p.team];
        if (diff >= 1 && diff <= 8 && (man.pos - p.pos).len() < 1.2f && canAct(p)) { startFoulGrab(m, p); return; }
    }
    Vec2 target;
    if (onBall) {
        const uint8_t* ma = man.info->attr;
        float gap = 1.15f - p.info->attr[roster::A_DEFENSE] * 0.003f;
        if (ma[roster::A_THREE] < 60 && ma[roster::A_MID] < 62) gap += 0.6f;           // sag off non-shooters
        if (ma[roster::A_SPEED] > 85) gap += 0.25f;
        float md = (man.pos - hoop).len();
        if (md > 9.5f) gap += (md - 9.5f) * 0.5f;                                        // pick him up at the arc
        if (!inFrontcourt(m, man.team, man.pos)) gap = 3.0f;
        Vec2 dir = (hoop - man.pos).norm();
        target = man.pos + dir * gap;
        // steal attempt
        if (cpu && p.aiT <= 0 && canAct(p) && (man.pos - p.pos).len() < 1.35f && p.info->attr[roster::A_STEAL] > 50) {
            p.aiT = reactFor(m, p);
            static const float G[3] = {0.010f, 0.022f, 0.032f};
            float g = G[m.cfg.difficulty] * (p.info->attr[roster::A_STEAL] - 40) / 60.0f;
            if (b.mode == BM_DRIBBLE && b.ph.pos.y < 0.6f) g *= 1.6f;
            if (rndf(m) < g) { startSteal(m, p); p.aiT = 0.8f; return; }
        }
    } else {
        float bd = (man.pos - ballP).len();
        float sag = clampf(bd / 14.0f, 0.12f, 0.45f);
        target = man.pos * (1.0f - sag - 0.12f) + ballP * 0.12f + hoop * sag;
        // help on drives
        if (bh && bh->team != p.team) {
            float bhd = (bh->pos - hoop).len();
            GPlayer* bg = 0;
            for (int i = 0; i < 5; ++i) { GPlayer* d = onCourt(m, p.team, i); if (d->mark == (int)(bh - m.pl)) bg = d; }
            bool beaten = !bg || bg->beatenT > 0 || (bg->pos - hoop).len() > bhd + 0.4f;
            if (bhd < 5.0f && beaten && (p.pos - bh->pos).len() < 4.0f) target = bh->pos + (hoop - bh->pos).norm() * 0.9f;
        }
    }
    // ball in the air on a pass to my man: jump the lane
    if (b.mode == BM_PASS && b.passTarget == p.mark && p.info->attr[roster::A_STEAL] > 60) {
        Vec2 to = b.ph.pos.xz() + Vec2(b.ph.vel.x, b.ph.vel.z) * 0.25f;
        if ((to - p.pos).len() < 2.0f) target = to;
    }
    float urg = (p.pos - target).len() > 4.0f ? 1.0f : 0.85f;
    if (p.beatenT > 0) urg *= 0.4f;
    walkTo(p, target, urg);
    p.wantSprint = (p.pos - target).len() > 5.0f;
}

// ------------------------------------------------------------------ rebounds / loose balls
static Vec2 predictBall(const Match& m, float t) {
    const Ball& b = m.ball;
    Vec2 p = b.ph.pos.xz() + Vec2(b.ph.vel.x, b.ph.vel.z) * t;
    p.x = clampf(p.x, -court::HALF_LEN + 0.3f, court::HALF_LEN - 0.3f);
    p.z = clampf(p.z, -court::HALF_WID + 0.3f, court::HALF_WID - 0.3f);
    return p;
}

static void chaseBall(Match& m, GPlayer& p, bool chaser) {
    Ball& b = m.ball;
    if (!chaser) return;
    float dist = (b.ph.pos.xz() - p.pos).len();
    Vec2 tgt = predictBall(m, clampf(dist / 6.0f, 0.15f, 0.8f));
    walkTo(p, tgt, 1.0f);
    p.wantSprint = (p.pos - tgt).len() > 2.5f;
    // jump for a high ball within reach
    float hd = (b.ph.pos.xz() - p.pos).len();
    float top = standingReach(p) + jumpVelocity(p, 0.9f);
    if (canAct(p) && hd < 1.25f && b.ph.pos.y > standingReach(p) - 0.1f && b.ph.pos.y < top + 0.3f && b.ph.vel.y < 1.0f)
        startRebound(m, p);
}

static void reboundAI(Match& m, GPlayer& p, int rank) {
    Ball& b = m.ball;
    Vec3 rim = court::basketPos(b.shotHoop);
    Vec2 rimXZ(rim.x, rim.z);
    bool offTeam = b.shooter >= 0 && teamOf(b.shooter) == p.team;
    if (b.mode == BM_SHOT && !b.shotTouchedRim) {
        // ball still in the air: bigs crash / box out, guards get back
        if (offTeam && p.aiRole == AR_RETREAT) {
            Vec2 back = hoopLocal(m, 1 - p.team, 9.0f, 0);
            walkTo(p, Vec2(-back.x * 0.15f, p.pos.z * 0.5f), 0.8f);
            return;
        }
        if (!offTeam && p.mark >= 0) {
            GPlayer& man = m.pl[p.mark];
            if ((man.pos - rimXZ).len() < 5.5f) {
                // box out: get between my man and the rim
                Vec2 tgt = man.pos + (rimXZ - man.pos).norm() * 0.75f;
                walkTo(p, tgt, 1.0f);
                if ((p.pos - tgt).len() < 0.6f && canAct(p)) {
                    p.boxOut = 1.0f;             // sealed: holds the spot in body contact
                    if (p.an.clip != CLIP_BOX_OUT) {
                        p.facing = facingOf(man.pos - p.pos) + PI;
                        p.an.play(CLIP_BOX_OUT, 0.12f);
                    }
                }
                return;
            }
        }
        Vec2 dir = (rimXZ - (b.shooter >= 0 ? m.pl[b.shooter].pos : p.pos)).norm();
        float longR = b.shotPts == 3 ? 2.2f : 1.3f;
        Vec2 spot = rimXZ + dir * longR * 0.6f + Vec2(dir.z, -dir.x) * ((float)((int)(&p - m.pl) % 3) - 1.0f) * 1.2f;
        walkTo(p, spot, 0.9f);
        return;
    }
    // loose / bouncing: the two nearest of each team go get it
    chaseBall(m, p, rank < 2);
    if (rank >= 2) {
        // others: offense spots, defense picks up its man
        if (p.team == m.poss) walkTo(p, formationSpot(m, p, onCourtIndex(m, (int)(&p - m.pl))), 0.6f);
        else if (p.mark >= 0) walkTo(p, m.pl[p.mark].pos * 0.7f + basketXZ(m, m.pl[p.mark].team) * 0.3f, 0.8f);
    }
}

void aiReactToShot(Match& m, GPlayer& s) {
    // defenders nearby plan a block or a contest, offensive bigs crash
    int sid = (int)(&s - m.pl);
    (void)sid;
    float tRel = anim::eventTime(s.an.clip, EV_RELEASE) * anim::clipDuration(s.an.clip) / (s.an.rate > 0 ? s.an.rate : 1.0f);
    bool drive = s.state == PS_DRIVE_FINISH;
    Vec2 rel = drive ? s.to : s.pos + dirOf(s.facing) * 0.35f;
    for (int i = 0; i < 5; ++i) {
        GPlayer* d = onCourt(m, 1 - s.team, i);
        if (!d->onCourt || isHuman(m, *d)) continue;
        float dist = (d->pos - rel).len();
        if (dist > (drive ? 3.6f : 2.6f)) continue;
        bool cpu = isCpu(m, *d);
        float react = reactFor(m, *d) * (cpu ? 0.7f : 0.6f);
        bool block = (dist < 1.9f || drive) && d->info->attr[roster::A_BLOCK] > 45;
        d->aiSpot = rel;
        // jump so the hands peak around the release
        float apex = (block ? 0.50f : 0.45f) * anim::clipDuration(block ? CLIP_BLOCK_JUMP : CLIP_CONTEST);
        float when = m.time + fmax_(react, tRel - apex + (rndf(m) - 0.5f) * 0.12f);
        d->aiJumpAt = when;
        d->aiJumpKind = block ? 0 : 1;
    }
    for (int i = 0; i < 5; ++i) {
        GPlayer* o = onCourt(m, s.team, i);
        if (o == &s) continue;
        int idx = i;
        o->aiRole = (idx >= 3 || o->info->attr[roster::A_REBOUND] > 70) ? AR_CRASH : AR_RETREAT;
        o->aiT = 0;
    }
}

void aiReactToMiss(Match& m) {
    for (int i = 0; i < MAX_PLAYERS; ++i) if (m.pl[i].onCourt) m.pl[i].aiT = 0;
}

// ------------------------------------------------------------------ dead balls
void aiDeadBallPositions(Match& m) {
    for (int t = 0; t < 2; ++t)
        for (int i = 0; i < 5; ++i) {
            GPlayer& p = *onCourt(m, t, i);
            int id = m.lineup[t][i];
            if (p.state != PS_FREE && p.state != PS_HOLD) continue;
            if (id == m.inbounder || (m.phase == PH_FREETHROW)) continue;
            Vec2 spot = p.pos;
            float urg = 0.5f;
            switch (m.phase) {
            case PH_INTRO:
            case PH_JUMPBALL: {
                if (id == m.jumper[0] || id == m.jumper[1]) continue;
                // around the centre circle, each team on the half it defends
                float s = m.attack[t] == 1 ? -1.0f : 1.0f;
                static const float ANG[4] = {-1.15f, 1.15f, -0.45f, 0.45f};
                int k = i < 4 ? i : 3;
                if (i == 4) k = 3;
                float a = ANG[k];
                spot = Vec2(s * 2.9f * fcos(a), 2.9f * fsin(a) * (t == 0 ? 1.0f : -1.0f));
                if (m.phase == PH_INTRO) urg = 0.7f;
                break;
            }
            case PH_INBOUND: {
                if (t == m.inboundTeam) {
                    if (i == 0) {
                        // the point guard comes to the ball
                        Vec2 in = m.inboundSpot;
                        Vec2 c(clampf(in.x * 0.85f, -court::HALF_LEN + 1.5f, court::HALF_LEN - 1.5f), clampf(in.z, -court::HALF_WID + 2.5f, court::HALF_WID - 2.5f));
                        spot = c + (Vec2(0, 0) - c).norm() * 1.5f;
                        urg = 0.9f;
                    } else spot = formationSpot(m, p, i);
                } else if (p.mark >= 0) {
                    GPlayer& man = m.pl[p.mark];
                    Vec2 hoop = basketXZ(m, man.team);
                    spot = man.pos + (hoop - man.pos).norm() * 1.2f;
                    urg = 0.8f;
                }
                break;
            }
            case PH_WHISTLE: {
                // drift toward the restart
                if (m.restart == RS_INBOUND) {
                    if (t == m.restartTeam) spot = formationSpot(m, p, i);
                    else if (p.mark >= 0) spot = m.pl[p.mark].pos;
                } else if (m.restart == RS_FREETHROWS) {
                    int st = teamOf(m.restartShooter >= 0 ? m.restartShooter : 0);
                    Vec3 h = hoopPos(m, st);
                    spot = Vec2(h.x * 0.8f, (float)(i - 2) * 1.8f);
                }
                urg = 0.35f;
                break;
            }
            case PH_TIMEOUT:
            case PH_QUARTER_END:
            case PH_HALFTIME: {
                Vec2 bench = benchSpot(t, 2);
                spot = Vec2(bench.x + (float)(i - 2) * 0.7f, -7.4f + (float)(i & 1) * 0.6f);
                urg = 0.45f;
                break;
            }
            case PH_GAME_OVER:
                if (t == m.winner && p.state == PS_FREE && m.phaseT < 0.2f) startReaction(m, p, true);
                spot = p.pos;
                break;
            default: break;
            }
            walkTo(p, spot, urg);
            if ((p.pos - spot).len2() < 0.1f) {
                Vec3 b = m.ball.ph.pos;
                faceToward(p, Vec2(b.x, b.z), 4.0f * DT);
            }
        }
}

// ------------------------------------------------------------------ main
void updateAI(Match& m) {
    if (m.phase != PH_LIVE) {
        if (m.phase != PH_FREETHROW && m.phase != PH_JUMPBALL && m.phase != PH_INBOUND) aiDeadBallPositions(m);
        return;
    }
    Ball& b = m.ball;
    // rank players by distance to the ball for loose-ball chasing
    float d2[MAX_PLAYERS];
    for (int i = 0; i < MAX_PLAYERS; ++i) d2[i] = (m.pl[i].pos - b.ph.pos.xz()).len2();
    if ((m.frame & 15) == 0) { updateSwitches(m, 0); updateSwitches(m, 1); }
    for (int t = 0; t < 2; ++t)
        for (int i = 0; i < 5; ++i) {
            int id = m.lineup[t][i];
            GPlayer& p = m.pl[id];
            // scheduled jumps (block / contest) fire even for a busy defender
            if (p.aiJumpAt > 0 && m.time >= p.aiJumpAt) {
                p.aiJumpAt = -1;
                if (!isHuman(m, p) && canAct(p)) startBlockToward(m, p, p.aiJumpKind == 1, p.aiSpot);
            }
            if (isHuman(m, p)) continue;
            if (p.state == PS_ALLEYOOP) continue;
            if (!canAct(p)) {
                if (p.state != PS_FREE && p.state != PS_HOLD) continue;
            }
            p.wantSprint = false;
            int rank = 0;
            for (int j = 0; j < 5; ++j) {
                int o = m.lineup[t][j];
                if (o != id && d2[o] < d2[id]) ++rank;
            }
            bool loose = b.holder < 0 && (b.mode == BM_LOOSE || b.mode == BM_SHOT);
            if (b.holder == id) {
                ballHandlerAI(m, p);
                // steer around defenders instead of running through them
                if (p.wantMove.len2() > 0.04f && (p.state == PS_FREE || p.state == PS_HOLD)) {
                    Vec2 dir = p.wantMove.norm();
                    float mag = p.wantMove.len();
                    for (int k = 0; k < 5; ++k) {
                        GPlayer* d = onCourt(m, 1 - p.team, k);
                        Vec2 r = d->pos - p.pos;
                        float dist = r.len();
                        if (dist > 1.5f || dist < 0.01f) continue;
                        float ahead = r.dot(dir) / dist;
                        if (ahead < 0.5f) continue;
                        Vec2 side(dir.z, -dir.x);
                        float s = r.dot(side) > 0 ? -1.0f : 1.0f;
                        dir = (dir + side * (s * (1.6f - dist) * 1.4f)).norm();
                        // a set defender square in the lane: gather instead of
                        // running him over (a charge costs the possession)
                        if (dist < 1.25f && ahead > 0.8f && d->speedNow < 1.2f && !isAirborne(*d)) {
                            mag *= 0.4f + (dist - 0.6f) * 0.5f;
                            p.wantSprint = false;
                        }
                    }
                    p.wantMove = dir * mag;
                }
                continue;
            }
            if (b.mode == BM_PASS && b.passTarget == id) {
                // meet the pass where it was aimed, then step to the ball
                Vec2 aim = b.passAim.xz();
                Vec2 to = (b.ph.pos.xz() - p.pos).len() < 2.0f ? b.ph.pos.xz() : aim;
                walkTo(p, to, 0.9f);
                continue;
            }
            if (loose) {
                if (b.mode == BM_SHOT && p.team == teamOf(b.shooter >= 0 ? b.shooter : id) && p.aiRole == AR_RETREAT) {
                    reboundAI(m, p, rank + 2);
                    continue;
                }
                reboundAI(m, p, rank);
                continue;
            }
            if (p.team == m.poss) offBallAI(m, p, i);
            else defenseAI(m, p);
        }
}

} // namespace game
