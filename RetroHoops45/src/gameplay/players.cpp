// RetroHoops45 - player kinematics, locomotion animation and action states
#include "match_internal.h"

using namespace m3d;
using namespace anim;

namespace game {

// ------------------------------------------------------------------ basics
void placePlayer(GPlayer& p, const Vec2& pos, float facing) {
    p.pos = pos;
    p.vel = Vec2();
    p.y = 0; p.vy = 0;
    p.facing = facing;
    p.speedNow = 0;
    p.wantMove = Vec2();
    p.wantSprint = false;
}

void setState(GPlayer& p, int s) {
    p.state = (uint8_t)s;
    p.st = 0;
    p.released = false;
    p.contactThisAction = false;
    p.jumpH = 0;
    p.lockT = 0;
}

bool isAirborne(const GPlayer& p) { return p.y > 0.03f; }

bool canAct(const GPlayer& p) {
    return (p.state == PS_FREE || p.state == PS_HOLD) && p.lockT <= 0 && !isAirborne(p) && p.onCourt;
}

float maxSpeed(const Match& m, const GPlayer& p) {
    const uint8_t* a = p.info->attr;
    float spd = 3.3f + (float)a[roster::A_SPEED] * 0.034f;             // 3.3 .. 6.7 m/s
    if (!p.wantSprint) spd *= 0.74f;
    if (p.hasBall) spd *= 0.86f + (float)a[roster::A_HANDLE] * 0.0014f;
    if (p.energy < 60) spd *= 0.80f + 0.20f * p.energy / 60.0f;
    if (m.cfg.humanTeam >= 0 && p.team != m.cfg.humanTeam) {
        static const float DIFF[3] = {0.93f, 1.0f, 1.03f};
        spd *= DIFF[m.cfg.difficulty];
    }
    if (p.beatenT > 0) spd *= 0.55f;
    return spd;
}

float jumpVelocity(const GPlayer& p, float effort) {
    // returns the jump HEIGHT (m) of the centre of mass for this effort
    float h = 0.34f + (float)p.info->attr[roster::A_JUMP] * 0.0066f;   // 0.34 .. 1.0 m
    h *= 0.86f + 0.14f * p.energy / 100.0f;
    return h * effort;
}

float standingReach(const GPlayer& p) { return 2.0f * p.scale * 1.335f; }

Vec3 handPos(const GPlayer& p, bool left) { return handPoint(p.bones, left); }
Vec3 handsCenter(const GPlayer& p) { return (handPoint(p.bones, true) + handPoint(p.bones, false)) * 0.5f; }

void faceToward(GPlayer& p, const Vec2& target, float maxStep) {
    Vec2 d = target - p.pos;
    if (d.len2() < 1e-4f) return;
    p.facing = approachAngle(p.facing, facingOf(d), maxStep);
}

void walkTo(GPlayer& p, const Vec2& spot, float urgency) {
    Vec2 d = spot - p.pos;
    float dist = d.len();
    if (dist < 0.15f) { p.wantMove = Vec2(); p.wantSprint = false; return; }
    float k = clampf(dist / 1.2f, 0.25f, 1.0f) * clampf(urgency, 0.2f, 1.0f);
    p.wantMove = d * (k / dist);
    p.wantSprint = urgency > 0.85f && dist > 3.0f;
}

static void setJump(GPlayer& p, float h, float t0, float ta, float t1) {
    p.jumpH = h; p.jt0 = t0; p.jta = ta; p.jt1 = t1;
}

static float arcHeight(const GPlayer& p, float t) {
    if (p.jumpH <= 0 || t <= p.jt0 || t >= p.jt1) return 0;
    if (t < p.jta) {
        float u = (t - p.jt0) / (p.jta - p.jt0);
        return p.jumpH * (1 - (1 - u) * (1 - u));
    }
    float v = (t - p.jta) / (p.jt1 - p.jta);
    return p.jumpH * (1 - v * v);
}

// ------------------------------------------------------------------ actions
// Dribble move kinematics: bounce time, catch time, floor offset (forward, side
// factor toward the NEW hand), lateral burst, forward burst, hands switch.
struct MoveDef { int clip; float tb, tc, fwd, side, lat, ahead; bool swap; };
static const MoveDef MOVES[NUM_DMOVES] = {
    {CLIP_CROSSOVER, 0.50f, 0.85f, 0.38f, 0.00f, 3.6f, 1.2f, true},
    {CLIP_BETWEEN_LEGS, 0.50f, 0.85f, 0.06f, 0.00f, 1.8f, 0.4f, true},
    {CLIP_BEHIND_BACK, 0.50f, 0.85f, -0.30f, 0.00f, 3.0f, 1.8f, true},
    {CLIP_SPIN, 0.50f, 0.90f, 0.20f, 0.45f, 0.0f, 3.4f, false},
    {CLIP_HESITATION, 0.50f, 0.95f, 0.40f, 0.30f, 0.0f, 0.0f, false},
    {CLIP_STEPBACK, 0.40f, 0.80f, 0.32f, 0.30f, 0.0f, -2.6f, false},
};

void dribbleMovePath(int move, float* tb, float* tc, float* fwd, float* side, bool* swap) {
    const MoveDef& d = MOVES[move];
    *tb = d.tb; *tc = d.tc; *fwd = d.fwd; *side = d.side; *swap = d.swap;
}

Vec2 benchSpot(int team, int slot) {
    float sg = team == 0 ? -1.0f : 1.0f;
    return Vec2(sg * (4.7f + (float)slot * 0.78f), -9.62f);
}

void startDribbleMove(Match& m, GPlayer& p, int move) {
    if (!p.hasBall || m.ball.mode != BM_DRIBBLE) return;
    setState(p, PS_DRIBBLE_MOVE);
    p.sub = (uint8_t)move;
    const MoveDef& d = MOVES[move];
    // crossover moves the ball from the current hand to the other one: mirror the
    // clip when the ball starts in the left hand (the clips are authored right->left)
    p.mirror = p.ballLeft;
    float rate = 0.9f + (float)p.info->attr[roster::A_HANDLE] * 0.0025f;
    p.an.play(d.clip, 0.08f, p.mirror, rate);
    p.an.stopUpper(0.05f);
    Vec2 fwd = dirOf(p.facing);
    Vec2 left(fwd.z, -fwd.x);   // player space +x (the player's left) in world space
    Vec2 toNew = p.ballLeft ? left * -1.0f : left;  // toward the hand that receives the ball
    p.actionDir = toNew;
    p.from = p.pos;
    m.ball.dribbleMove = true;
    m.ball.dribbleT = 0;
    m.ball.ballLeftAtMove = p.ballLeft;
    m.ball.drRel = m.ball.ph.pos - v3(p.pos, 0);
    p.contactThisAction = false;
    // a move against a defender in front: decide the outcome at the cross
}

static void resolveDribbleMove(Match& m, GPlayer& p) {
    // nearest defender in front within 2.4 m
    GPlayer* best = 0; float bd = 2.4f;
    Vec2 fwd = dirOf(p.facing);
    for (int i = 0; i < 5; ++i) {
        GPlayer* d = onCourt(m, 1 - p.team, i);
        Vec2 r = d->pos - p.pos;
        float dist = r.len();
        if (dist < bd && r.dot(fwd) > -0.3f * dist) { bd = dist; best = d; }
    }
    if (!best || best->state == PS_FALL || best->state == PS_STUMBLE) return;
    const uint8_t* a = p.info->attr;
    const uint8_t* b = best->info->attr;
    float off = a[roster::A_HANDLE] * 0.6f + a[roster::A_SPEED] * 0.15f + a[roster::A_ACCEL] * 0.25f;
    float def = b[roster::A_DEFENSE] * 0.65f + b[roster::A_SPEED] * 0.15f + b[roster::A_ACCEL] * 0.20f;
    float moveBonus = (p.sub == DM_SPIN || p.sub == DM_CROSSOVER) ? 0.06f : (p.sub == DM_HESITATION ? -0.04f : 0.0f);
    float margin = (off - def) / 100.0f + moveBonus + (rndf(m) - 0.5f) * 0.6f - (best->energy < 40 ? -0.08f : 0.0f);
    if (roster::isLebon(p.info)) margin += 0.25f;
    if (m.cfg.humanTeam >= 0 && best->team == m.cfg.humanTeam && m.human == (int)(best - m.pl)) margin -= 0.08f;
    if (margin > 0.30f) {
        best->beatenT = 0.45f + margin;
        if (margin > 0.62f && bd < 1.6f && (p.sub == DM_CROSSOVER || p.sub == DM_SPIN || p.sub == DM_STEPBACK)) {
            // ankle breaker: the defender loses balance
            startFall(m, *best, margin > 0.8f ? 5.0f : 3.2f, p.actionDir * -1.0f);
        }
    } else if (margin < -0.42f && bd < 1.3f && p.sub != DM_HESITATION && p.sub != DM_STEPBACK) {
        // the defender pokes the ball away during the move
        float chance = 0.55f * (1.0f - a[roster::A_HANDLE] / 120.0f);
        if (rndf(m) < chance) {
            Vec2 dir = (best->pos - p.pos).norm();
            Vec3 v(dir.x * 2.5f + (rndf(m) - 0.5f) * 2.0f, 1.2f, dir.z * 2.5f + (rndf(m) - 0.5f) * 2.0f);
            ++best->box.stl; ++p.box.tov;
            notify(m, N_STEAL);
            makeLoose(m, v);
            m.ball.lastTouch = (int8_t)(best - m.pl);
            m.ball.lastTeam = (int8_t)best->team;
        }
    }
}

void startSteal(Match& m, GPlayer& p) {
    if (!canAct(p) || p.cooldown > 0) return;
    setState(p, PS_STEAL);
    GPlayer* bh = ballHandler(m);
    Vec2 dir = dirOf(p.facing);
    if (bh) {
        Vec3 bp = m.ball.ph.pos;
        Vec2 d = Vec2(bp.x, bp.z) - p.pos;
        if (d.len2() > 1e-3f) dir = d.norm();
        p.actionTarget = (int8_t)(bh - m.pl);
    } else p.actionTarget = -1;
    p.facing = facingOf(dir);
    p.actionDir = dir;
    p.an.play(CLIP_STEAL_REACH, 0.06f, rndf(m) < 0.3f, 1.0f + p.info->attr[roster::A_STEAL] * 0.002f);
    p.cooldown = 0.9f;
}

void startBlock(Match& m, GPlayer& p, bool contestOnly) {
    if (!canAct(p) && !(p.state == PS_FREE && p.lockT <= 0.05f)) return;
    if (isAirborne(p) || p.cooldown > 0) return;
    setState(p, PS_BLOCK);
    p.sub = contestOnly ? 1 : 0;
    float effort = contestOnly ? 0.55f : 1.0f;
    float h = jumpVelocity(p, effort);
    if (contestOnly) {
        p.an.play(CLIP_CONTEST, 0.06f, false, 1.0f);
        setJump(p, h, 0.28f, 0.45f, 0.88f);
    } else {
        p.an.play(CLIP_BLOCK_JUMP, 0.06f, false, 1.0f);
        setJump(p, h, 0.22f, 0.50f, 0.88f);
    }
    p.vel *= 0.5f;
    p.cooldown = 1.0f;
    (void)m;
}

void startBlockToward(Match& m, GPlayer& p, bool contestOnly, const Vec2& target) {
    startBlock(m, p, contestOnly);
    if (p.state != PS_BLOCK) return;
    Vec2 d = target - p.pos;
    float dist = d.len();
    if (dist < 0.05f) return;
    p.facing = facingOf(d);
    // lunge so the hands arrive at the ball (but never through the shooter's body)
    float reach = fmax_(0.0f, dist - 0.45f);
    float airT = (p.jt1 - p.jt0) * anim::clipDuration(p.an.clip) * 0.55f;
    p.vel = d * (clampf(reach / fmax_(airT, 0.15f), 0.0f, 3.2f) / dist);
}

void startRebound(Match& m, GPlayer& p) {
    if (isAirborne(p) || !p.onCourt) return;
    if (p.state != PS_FREE && p.state != PS_HOLD) return;
    setState(p, PS_REBOUND);
    p.an.play(CLIP_REBOUND, 0.06f, false, 1.0f);
    setJump(p, jumpVelocity(p, 0.9f), 0.25f, 0.48f, 0.88f);
    p.vel *= 0.7f;
    (void)m;
}

void startFoulGrab(Match& m, GPlayer& p) {
    if (!canAct(p) || p.cooldown > 0) return;
    setState(p, PS_FOUL_GRAB);
    GPlayer* bh = ballHandler(m);
    Vec2 dir = dirOf(p.facing);
    if (bh && bh->team != p.team) {
        Vec2 d = bh->pos - p.pos;
        if (d.len2() > 1e-3f) dir = d.norm();
        p.actionTarget = (int8_t)(bh - m.pl);
    } else p.actionTarget = -1;
    p.facing = facingOf(dir);
    p.actionDir = dir;
    p.an.play(CLIP_FOUL_GRAB, 0.06f, false, 1.0f);
    p.cooldown = 1.2f;
}

void startFall(Match& m, GPlayer& p, float severity, const Vec2& pushDir) {
    if (!p.onCourt) return;
    bool hadBall = p.hasBall;
    Vec2 d = pushDir.len2() > 1e-4f ? pushDir.norm() : dirOf(p.facing) * -1.0f;
    if (severity > 4.5f) {
        setState(p, PS_FALL);
        // fall backwards along the push: face against it
        p.facing = facingOf(d * -1.0f);
        p.an.play(CLIP_FALL, 0.08f, false, 1.0f);
        p.vel = d * (1.2f + severity * 0.15f);
    } else if (severity > 2.8f) {
        setState(p, PS_STUMBLE);
        p.an.play(CLIP_STUMBLE, 0.08f, rndf(m) < 0.5f, 1.0f);
        p.vel = d * (0.8f + severity * 0.2f);
    } else {
        if (severity > 1.5f) p.an.playUpper(CLIP_HIT_REACT, rndf(m) < 0.5f, 0.05f);
        return;
    }
    p.actionDir = d;
    p.y = 0; p.jumpH = 0;
    if (hadBall && p.state == PS_FALL && m.phase == PH_LIVE) {
        // a falling ball handler loses the ball (unless a whistle follows)
        makeLoose(m, Vec3(d.x * 1.5f, 1.0f, d.z * 1.5f));
    }
}

void startReaction(Match& m, GPlayer& p, bool celebrate) {
    if (!p.onCourt || isAirborne(p) || p.state != PS_FREE || p.hasBall) return;
    setState(p, PS_REACT);
    p.an.play(celebrate ? CLIP_CELEBRATE : CLIP_FRUSTRATED, 0.15f, rndf(m) < 0.5f, 0.9f + rndf(m) * 0.25f);
}

// ------------------------------------------------------------------ locomotion animation
static bool isGuarding(Match& m, const GPlayer& p, Vec2* look) {
    if (p.team == m.poss || p.mark < 0 || m.phase != PH_LIVE) return false;
    const GPlayer& man = m.pl[p.mark];
    Vec2 d = man.pos - p.pos;
    if (d.len2() > 4.8f * 4.8f) return false;
    *look = man.pos;
    if (m.ball.holder >= 0 && m.ball.holder != p.mark) {
        // off-ball defenders open up toward the ball
        Vec2 b = m.ball.ph.pos.xz();
        *look = man.pos * 0.6f + b * 0.4f;
    }
    return true;
}

static void locomotion(Match& m, GPlayer& p) {
    Animator& an = p.an;
    float s = p.speedNow;
    bool dribbling = p.hasBall && m.ball.mode == BM_DRIBBLE;
    bool holding = p.hasBall && !dribbling;
    Vec2 look;
    bool guard = !p.hasBall && isGuarding(m, p, &look);
    if (an.clip == CLIP_BOX_OUT && m.ball.mode == BM_SHOT && s < 1.2f) return;
    if (an.clip == CLIP_PUMP_FAKE && !an.finished) return;
    if (s < 0.3f) {
        int c;
        if (dribbling) {
            bool pressure = false;
            for (int i = 0; i < 5; ++i) {
                GPlayer* d = onCourt(m, 1 - p.team, i);
                if ((d->pos - p.pos).len2() < 1.3f * 1.3f) pressure = true;
            }
            c = pressure ? CLIP_DRIBBLE_PROTECT : CLIP_DRIBBLE;
        } else if (holding) c = CLIP_IDLE_BALL;
        else if (guard) {
            const GPlayer& man = m.pl[p.mark];
            c = (man.hasBall && (man.pos - p.pos).len2() < 2.2f * 2.2f) ? CLIP_DEF_HANDS_UP : CLIP_DEF_STANCE;
        } else if (p.energy < 35 && m.phase != PH_LIVE) c = CLIP_TIRED;
        else c = CLIP_IDLE;
        if (an.clip != c || an.finished) an.play(c, 0.2f, dribbling && p.ballLeft, 1.0f);
        an.clip2 = -1;
        if (!dribbling && an.upper == CLIP_DRIBBLE_RUN) an.stopUpper();
        if (dribbling && an.upper == CLIP_DRIBBLE_RUN) an.stopUpper(0.1f);
        if (holding && c != CLIP_IDLE_BALL) an.playUpper(CLIP_HOLD_BALL);
        return;
    }
    // defensive slides
    if (guard && s < 4.6f) {
        Vec2 f = dirOf(p.facing);
        float fwd = p.vel.dot(f), side = p.vel.cross(f);
        if (fabs_(side) > fabs_(fwd) * 0.9f) {
            an.setLoco(CLIP_SHUFFLE, -1, 0, clampf(s / 2.0f, 0.5f, 1.8f), side < 0);
            return;
        }
        if (fwd < -0.4f) {
            an.setLoco(CLIP_BACKPEDAL, -1, 0, clampf(s / 2.5f, 0.5f, 1.7f));
            return;
        }
    }
    // walk / run / sprint with stride-matched playback
    int a, b = -1; float w = 0, strideA, strideB = 0;
    if (s < 2.0f) { a = CLIP_WALK; strideA = 1.4f; }
    else if (s < 3.0f) { a = CLIP_WALK; b = CLIP_RUN; w = s - 2.0f; strideA = 1.4f; strideB = 2.48f; }
    else if (s < 5.0f) { a = CLIP_RUN; strideA = 2.48f; }
    else if (s < 6.0f) { a = CLIP_RUN; b = CLIP_SPRINT; w = s - 5.0f; strideA = 2.48f; strideB = 3.1f; }
    else { a = CLIP_SPRINT; strideA = 3.1f; }
    float stride = b >= 0 ? lerpf(strideA, strideB, w) : strideA;
    stride *= p.scale;
    float freq = s / stride;
    float rate = clampf(freq * clipDuration(a), 0.45f, 1.8f);
    an.setLoco(a, b, w, rate);
    if (dribbling) {
        float urate = clampf(clipDuration(CLIP_DRIBBLE_RUN) * rate / clipDuration(a), 0.6f, 1.6f);
        if (an.upper != CLIP_DRIBBLE_RUN) an.playUpper(CLIP_DRIBBLE_RUN, p.ballLeft, 0.12f, urate);
        else { an.urate = urate; an.umirror = p.ballLeft; }
    } else if (holding) {
        if (an.upper != CLIP_HOLD_BALL) an.playUpper(CLIP_HOLD_BALL, false, 0.1f);
    } else if (an.upper == CLIP_DRIBBLE_RUN || an.upper == CLIP_HOLD_BALL) {
        an.stopUpper();
    }
}

// ------------------------------------------------------------------ per state update
static void updateFacingFree(Match& m, GPlayer& p) {
    float s = p.speedNow;
    float turn = (s > 4.5f ? 7.0f : 11.0f) * DT;
    Vec2 look;
    if (p.hasBall) {
        if (s > 0.6f) p.facing = approachAngle(p.facing, facingOf(p.vel), turn);
        else if (p.wantMove.len2() > 0.04f) p.facing = approachAngle(p.facing, facingOf(p.wantMove), turn * 0.8f);
        else {
            Vec3 h = hoopPos(m, p.team);
            faceToward(p, Vec2(h.x, h.z), 4.0f * DT);
        }
    } else if (isGuarding(m, p, &look) && s < 5.0f) {
        faceToward(p, look, 8.0f * DT);
    } else if (s > 0.5f) {
        p.facing = approachAngle(p.facing, facingOf(p.vel), turn);
    } else if (m.phase == PH_LIVE || m.phase == PH_INBOUND || m.phase == PH_FREETHROW) {
        Vec3 b = m.ball.ph.pos;
        faceToward(p, Vec2(b.x, b.z), 5.0f * DT);
    }
}

static void integrate(Match& m, GPlayer& p, bool control, float friction) {
    if (control) {
        Vec2 desired = p.wantMove;
        float l2 = desired.len2();
        if (l2 > 1.0f) desired = desired * (1.0f / fsqrt(l2));
        float vmax = maxSpeed(m, p);
        Vec2 look;
        if (!p.hasBall && isGuarding(m, p, &look)) {
            // lateral / backward slides are slower than running forward
            Vec2 f = dirOf(p.facing);
            float fwd = desired.dot(f);
            if (fwd < 0.7f * desired.len()) vmax *= 0.86f;
        }
        desired *= vmax;
        float acc = 7.0f + (float)p.info->attr[roster::A_ACCEL] * 0.11f;
        if (p.energy < 40) acc *= 0.85f;
        if (desired.len2() < p.vel.len2()) acc *= 1.5f;
        Vec2 dv = desired - p.vel;
        float dl = dv.len();
        float maxDv = acc * DT;
        if (dl > maxDv) dv *= maxDv / dl;
        p.vel += dv;
    } else {
        float k = 1.0f - friction * DT;
        if (k < 0) k = 0;
        p.vel *= k;
    }
    p.pos += p.vel * DT;
    // arena limits (players can step on/over the lines; walls stop them)
    p.pos.x = clampf(p.pos.x, -court::HALF_LEN - 1.6f, court::HALF_LEN + 1.6f);
    p.pos.z = clampf(p.pos.z, -court::HALF_WID - 1.4f, court::HALF_WID + 1.4f);
    p.speedNow = p.vel.len();
}

static void updateBench(Match& m, GPlayer& p) {
    p.an.update(DT);
    if (p.an.clip != CLIP_SIT && p.an.clip != CLIP_CLAP) p.an.play(CLIP_SIT, 0.3f);
    // bench claps after big plays
    if (m.notes[0].type != N_NONE && m.notes[0].t < DT * 1.5f && p.an.upper < 0 && (rnd(m) & 3) == 0)
        p.an.playUpper(CLIP_CLAP, false, 0.2f, 1.0f);
    if (p.an.upper == CLIP_CLAP && p.an.ut > 0.95f && (rnd(m) & 1)) p.an.stopUpper(0.3f);
    if (((m.frame + p.slot) & 3) == 0) {
        Pose pose;
        p.an.evaluate(pose);
        Mat34 w = Mat34::translation(Vec3(p.pos.x, 0, p.pos.z)) * Mat34::rotY(p.facing) * Mat34::scale(p.scale, p.scale, p.scale);
        computeMatrices(pose, w, p.bones);
    }
}

static void updateOne(Match& m, GPlayer& p) {
    p.st += DT;
    if (p.lockT > 0) p.lockT -= DT;
    if (p.beatenT > 0) p.beatenT -= DT;
    if (p.cooldown > 0) p.cooldown -= DT;
    if (p.boxOut > 0) p.boxOut = fmax_(0.0f, p.boxOut - DT * 1.5f);   // a seal fades ~0.7 s after it is released
    if (p.wantBallT > 0) p.wantBallT -= DT;
    p.an.update(DT);
    Animator& an = p.an;
    bool control = false;
    switch (p.state) {
    case PS_FREE:
    case PS_HOLD:
        control = true;
        if (p.state == PS_HOLD && p.hasBall) {
            p.holdT += DT;
            if (!p.dribbleUsed && p.wantMove.len2() > 0.06f && m.phase == PH_LIVE && m.ball.mode == BM_HELD) {
                // first step: put the ball on the floor
                m.ball.mode = BM_DRIBBLE;
                m.ball.dribbleT = 0;
                ++p.dribbles;
                setState(p, PS_FREE);
            } else if (p.dribbleUsed) {
                // pivoting is legal; real steps after picking up the dribble count toward travel
                p.travelDist += p.speedNow * DT;
            }
        }
        if (p.hasBall && m.ball.mode == BM_DRIBBLE && p.state == PS_HOLD) setState(p, PS_FREE);
        locomotion(m, p);
        updateFacingFree(m, p);
        break;
    case PS_DRIBBLE_MOVE: {
        const MoveDef& d = MOVES[p.sub];
        float t = an.t;
        Vec2 fwd = dirOf(p.facing);
        // movement profile
        Vec2 v = p.vel * 0.0f;
        if (t > 0.25f && t < 0.9f) v = p.actionDir * d.lat + fwd * d.ahead;
        if (p.sub == DM_HESITATION) v = fwd * (t < 0.5f ? 0.6f : 4.8f);
        if (!isHuman(m, p) && v.len2() > 1.0f) {
            // the CPU attacks the defender's shoulder, not his chest
            Vec2 dir = v.norm();
            float mag = v.len();
            for (int k = 0; k < 5; ++k) {
                GPlayer* o = onCourt(m, 1 - p.team, k);
                Vec2 r = o->pos - p.pos;
                float dist = r.len();
                if (dist > 1.6f || dist < 0.01f || r.dot(dir) < 0.55f * dist) continue;
                Vec2 side(dir.z, -dir.x);
                float sg = r.dot(side) > 0 ? -1.0f : 1.0f;
                dir = (dir + side * (sg * (1.7f - dist) * 1.6f)).norm();
            }
            v = dir * mag;
        }
        Vec2 dv = v - p.vel;
        float lim = 22.0f * DT;
        float dl = dv.len();
        if (dl > lim) dv *= lim / dl;
        p.vel += dv;
        p.pos += p.vel * DT;
        p.speedNow = p.vel.len();
        if (p.sub == DM_SPIN && t > 0.2f && t < 0.85f) p.facing = wrapAngle(p.facing + (p.mirror ? -1.0f : 1.0f) * TWO_PI * DT / (clipDuration(d.clip) * 0.65f / an.rate));
        if (!p.contactThisAction && t >= d.tb) {
            p.contactThisAction = true;
            resolveDribbleMove(m, p);
        }
        if (d.swap && an.event(EV_CROSS)) p.ballLeft = !p.ballLeft;
        if (an.finished || !p.hasBall) {
            setState(p, PS_FREE);
            m.ball.dribbleMove = false;
            if (p.sub == DM_SPIN) p.facing = facingOf(p.vel.len2() > 0.1f ? p.vel : dirOf(p.facing));
        }
        break;
    }
    case PS_SHOOT:
    case PS_DRIVE_FINISH:
    case PS_FT:
    case PS_ALLEYOOP:
        updateShot(m, p, m.human == (int)(&p - m.pl) ? m.in.shootDown : false);
        p.y = arcHeight(p, an.t);
        if (p.state == PS_ALLEYOOP && p.jumpH <= 0) {
            // cutting to the rim, waiting for the lob
            control = true;
            locomotion(m, p);
            updateFacingFree(m, p);
        } else if (p.state == PS_DRIVE_FINISH || p.state == PS_ALLEYOOP) {
            // follow the planned path from the gather to the release point
            if (an.t < p.jta) {
                float u = clampf(an.t / p.jta, 0, 1);
                Vec2 np = p.from + (p.to - p.from) * smooth01(u);
                p.vel = (np - p.pos) * (1.0f / DT);
                p.pos = np;
            } else if (isAirborne(p)) {
                p.vel *= 1.0f - 2.0f * DT;
                p.pos += p.vel * DT;
            } else {
                integrate(m, p, false, 7.0f);
            }
            p.speedNow = p.vel.len();
        } else if (p.state == PS_SHOOT) {
            // fadeaway drifts back, stepback / pull-up keep a little momentum
            if (p.sub == SH_FADEAWAY && isAirborne(p)) p.vel = dirOf(p.facing) * -1.1f;
            integrate(m, p, false, isAirborne(p) ? 0.5f : 9.0f);
        } else if (p.state == PS_FT) {
            p.vel = Vec2();
        }
        break;
    case PS_PASS:
        if (an.event(EV_RELEASE) && !p.released) {
            p.released = true;
            if (p.hasBall) throwPass(m, p);
        }
        integrate(m, p, false, 5.0f);
        if (an.finished) {
            setState(p, p.hasBall ? PS_HOLD : PS_FREE);
        }
        break;
    case PS_STEAL:
        if (an.t < 0.45f) p.vel = p.actionDir * 2.2f;
        integrate(m, p, false, 8.0f);
        if (an.event(EV_CONTACT) && !p.contactThisAction) {
            p.contactThisAction = true;
            stealContact(m, p);
        }
        if (an.finished) { setState(p, PS_FREE); p.lockT = p.contactThisAction ? 0.12f : 0.25f; }
        break;
    case PS_BLOCK:
        p.y = arcHeight(p, an.t);
        integrate(m, p, false, isAirborne(p) ? 0.6f : (an.t < p.jt0 ? 1.0f : 6.0f));
        if (isAirborne(p)) {
            Vec3 hl = handPos(p, true), hr = handPos(p, false);
            Vec3 bp = m.ball.ph.pos;
            Vec3 hand = (hl - bp).len2() < (hr - bp).len2() ? hl : hr;
            blockOrGoaltend(m, p, hand);
        }
        if (an.finished) { setState(p, PS_FREE); p.lockT = 0.1f; }
        break;
    case PS_REBOUND:
        p.y = arcHeight(p, an.t);
        integrate(m, p, false, isAirborne(p) ? 0.6f : 6.0f);
        if (m.ball.holder < 0 && (m.ball.mode == BM_LOOSE || (m.ball.mode == BM_SHOT && m.ball.shotTouchedRim))) {
            if (an.t > 0.25f && an.t < 0.85f) tryCatch(m, p, 0.42f, false);
        }
        if (an.finished) { setState(p, p.hasBall ? PS_HOLD : PS_FREE); }
        break;
    case PS_STUMBLE:
        integrate(m, p, false, 3.0f);
        if (an.finished) setState(p, PS_FREE);
        break;
    case PS_FALL:
        integrate(m, p, false, an.t < 0.55f ? 2.0f : 9.0f);
        if (an.finished) { setState(p, PS_GETUP); an.play(CLIP_GETUP, 0.05f); }
        break;
    case PS_GETUP:
        integrate(m, p, false, 10.0f);
        if (an.finished) setState(p, PS_FREE);
        break;
    case PS_REACT:
        integrate(m, p, false, 6.0f);
        if (an.finished || m.phase == PH_LIVE) setState(p, PS_FREE);
        break;
    case PS_FOUL_GRAB:
        if (an.t < 0.42f) p.vel = p.actionDir * 2.0f;
        integrate(m, p, false, 8.0f);
        if (an.event(EV_CONTACT) && !p.contactThisAction) {
            p.contactThisAction = true;
            foulGrabContact(m, p);
        }
        if (an.finished) setState(p, PS_FREE);
        break;
    case PS_JUMPBALL:
        // jump arc handled with the clip (rules.cpp starts it)
        p.y = arcHeight(p, an.t);
        p.vel = Vec2();
        if (an.finished && an.clip == CLIP_JUMPBALL) { setState(p, PS_FREE); }
        break;
    default:
        integrate(m, p, false, 6.0f);
        break;
    }
    if (control) integrate(m, p, true, 0);
    // pose -> bones
    Pose pose;
    an.evaluate(pose);
    Mat34 w = Mat34::translation(Vec3(p.pos.x, p.y, p.pos.z)) * Mat34::rotY(p.facing) * Mat34::scale(p.scale, p.scale, p.scale);
    computeMatrices(pose, w, p.bones);
}

void updatePlayerAnim(Match& m, GPlayer& p, float dt) {
    (void)dt;
    updateOne(m, p);
}

void updatePlayers(Match& m) {
    for (int i = 0; i < MAX_PLAYERS; ++i) {
        GPlayer& p = m.pl[i];
        if (!p.active) continue;
        if (!p.onCourt) { updateBench(m, p); continue; }
        updateOne(m, p);
    }
    separatePlayers(m);
}

// ------------------------------------------------------------------ collisions
// Extra body mass while sealing a box-out (rebounding technique and strength).
static float boxOutHold(const GPlayer& p) {
    return 0.8f + p.info->attr[roster::A_REBOUND] * 0.012f + p.info->attr[roster::A_STRENGTH] * 0.006f;
}

void separatePlayers(Match& m) {
    m.ncontacts = 0;
    int ids[10];
    int n = 0;
    for (int t = 0; t < 2; ++t)
        for (int i = 0; i < 5; ++i) {
            GPlayer* p = onCourt(m, t, i);
            if (p->active && p->onCourt) ids[n++] = m.lineup[t][i];
        }
    for (int i = 0; i < n; ++i) {
        GPlayer& a = m.pl[ids[i]];
        for (int j = i + 1; j < n; ++j) {
            GPlayer& b = m.pl[ids[j]];
            // airborne players only collide with players at similar heights
            if (fabs_(a.y - b.y) > 0.9f) continue;
            float ra = BODY_R * a.scale * 1.0f, rb = BODY_R * b.scale * 1.0f;
            if (a.state == PS_FALL) ra *= 0.6f;
            if (b.state == PS_FALL) rb *= 0.6f;
            Vec2 d = b.pos - a.pos;
            float dist2 = d.len2();
            float rr = ra + rb;
            if (dist2 >= rr * rr) continue;
            float dist = fsqrt(dist2);
            Vec2 nrm = dist > 1e-4f ? d * (1.0f / dist) : Vec2(1, 0);
            float overlap = rr - dist;
            // mass: strength and size; a player sealing a box-out is much harder to move
            float ma = 0.6f + a.info->attr[roster::A_STRENGTH] * 0.008f + a.scale * 0.6f;
            float mb = 0.6f + b.info->attr[roster::A_STRENGTH] * 0.008f + b.scale * 0.6f;
            if (a.boxOut > 0) ma *= 1.0f + a.boxOut * boxOutHold(a);
            if (b.boxOut > 0) mb *= 1.0f + b.boxOut * boxOutHold(b);
            float wa = mb / (ma + mb), wb = ma / (ma + mb);
            a.pos -= nrm * (overlap * wa);
            b.pos += nrm * (overlap * wb);
            float closing = (a.vel - b.vel).dot(nrm);
            if (closing > 0) {
                // inelastic: remove the closing velocity, shared by mass
                a.vel -= nrm * (closing * wa);
                b.vel += nrm * (closing * wb);
            }
            int ia = ids[i], ib = ids[j];
            if (closing > 0.9f && m.frame - m.pairFrame[ia][ib] > 30 && m.ncontacts < MAX_CONTACTS) {
                m.pairFrame[ia][ib] = m.frame;
                ContactEv& c = m.contacts[m.ncontacts++];
                c.a = (int8_t)ia; c.b = (int8_t)ib; c.closing = closing; c.n = nrm;
            }
        }
    }
}

} // namespace game
