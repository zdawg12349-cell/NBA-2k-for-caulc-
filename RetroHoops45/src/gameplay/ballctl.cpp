// RetroHoops45 - ball ownership, dribbling path, passing, catching, loose balls
#include "match_internal.h"
#include "../entities/hoop.h"
#include "../entities/stadium.h"

using namespace m3d;

namespace game {

static const float BR = court::BALL_R;

// ------------------------------------------------------------------ ownership
void giveBall(Match& m, GPlayer& p, bool caught) {
    Ball& b = m.ball;
    int id = (int)(&p - m.pl);
    bool wasLive = m.phase == PH_LIVE;
    bool fromShot = b.reboundable;
    int prevTeam = m.poss;
    if (b.holder >= 0 && b.holder != id) m.pl[b.holder].hasBall = false;
    b.holder = (int8_t)id;
    b.mode = BM_HELD;
    b.lastTouch = (int8_t)id;
    b.lastTeam = (int8_t)p.team;
    b.looseT = 0;
    b.dribbleMove = false;
    p.hasBall = true;
    p.dribbleUsed = false;
    p.holdT = 0;
    p.travelDist = 0;
    p.dribbles = 0;
    p.paintT = 0;
    if (p.state == PS_FREE || p.state == PS_REBOUND || p.state == PS_HOLD) {
        if (!isAirborne(p)) setState(p, PS_HOLD);
    }
    if (caught && (p.state == PS_HOLD || p.state == PS_FREE)) p.an.playUpper(CLIP_CATCH, false, 0.05f);
    if (m.clockStartsOnTouch && wasLive) {
        m.clockStartsOnTouch = false;
        startClock(m);
    }
    if (wasLive) {
        if (fromShot) {
            b.reboundable = false;
            bool off = p.team == teamOf(b.shooter >= 0 ? b.shooter : id);
            if (off) {
                ++p.box.oreb;
                // offensive rebound after the ball hit the rim: 14-second shot clock
                if (b.shotTouchedRim) resetShotClock(m, 14);
            } else {
                ++p.box.dreb;
            }
            notify(m, N_REBOUND);
        }
        if (p.team != prevTeam) newPossession(m, p.team, true);
        else if (!m.shotClockOn && m.shotClock >= 24 && !fromShot) resetShotClock(m, 24);
    }
    if (m.cfg.humanTeam == p.team) m.human = id;
    // pass bookkeeping for assists
    if (caught && b.passer >= 0 && teamOf(b.passer) == p.team && b.passer != id) {
        m.lastPasser = b.passer;
        m.lastPassTime = m.time;
    } else if (!caught || (b.passer >= 0 && teamOf(b.passer) != p.team)) {
        m.lastPasser = -1;
    }
    b.passer = -1;
    b.passTarget = -1;
}

void makeLoose(Match& m, const Vec3& vel) {
    Ball& b = m.ball;
    if (b.holder >= 0) {
        GPlayer& h = m.pl[b.holder];
        h.hasBall = false;
        if (h.state == PS_HOLD) setState(h, PS_FREE);
        b.lastTouch = b.holder;
        b.lastTeam = (int8_t)h.team;
    }
    b.holder = -1;
    b.mode = BM_LOOSE;
    b.ph.vel = vel;
    b.ph.spin = Vec3(rndf(m) * 6 - 3, rndf(m) * 6 - 3, rndf(m) * 6 - 3);
    b.looseT = 0;
    b.dribbleMove = false;
    humanAutoSwitch(m);
}

void deadBall(Match& m, const Vec3& at) {
    Ball& b = m.ball;
    if (b.holder >= 0) m.pl[b.holder].hasBall = false;
    b.holder = -1;
    b.mode = BM_DEAD;
    b.deadPos = at;
    b.reboundable = false;
    b.dribbleMove = false;
}

// ------------------------------------------------------------------ held / dribbled ball
static Vec3 oneHandBall(const GPlayer& p, bool left) {
    Vec3 h = handPos(p, left);
    return h + Vec3(0, BR * 0.85f, 0);
}

static Vec3 heldBallPos(const GPlayer& p) {
    switch (p.state) {
    case PS_DRIVE_FINISH:
    case PS_ALLEYOOP:
        if (p.sub == SH_DUNK || p.sub == SH_STANDING_DUNK || p.sub == SH_ALLEYOOP) {
            if (p.an.clip == CLIP_DUNK_2H || p.an.clip == CLIP_DUNK_POWER) {
                Vec3 c = handsCenter(p);
                return c + Vec3(0, 0.04f, 0);
            }
        }
        if (p.an.t > 0.18f) return oneHandBall(p, p.mirror);
        break;
    case PS_SHOOT:
    case PS_FT: {
        Vec3 c = handsCenter(p);
        Vec2 f = dirOf(p.facing);
        return c + Vec3(f.x * 0.03f, 0.07f, f.z * 0.03f);
    }
    default: break;
    }
    Vec3 c = handsCenter(p);
    Vec2 f = dirOf(p.facing);
    return c + Vec3(f.x * 0.07f, 0.02f, f.z * 0.07f);
}

static float frac(float x) { return x - (float)(int)x; }

static Vec3 dribbleFloorPoint(const GPlayer& p, bool left, float fwdOff, float sideOff) {
    Vec2 fwd = dirOf(p.facing);
    Vec2 lft(fwd.z, -fwd.x);
    float side = (left ? 1.0f : -1.0f) * sideOff;
    Vec2 q = p.pos + fwd * (fwdOff * p.scale) + lft * (side * p.scale) + p.vel * 0.10f;
    return Vec3(q.x, BR, q.z);
}

static void dribblePath(Match& m, GPlayer& p) {
    Ball& b = m.ball;
    Vec3 base = v3(p.pos, 0);
    if (p.state == PS_DRIBBLE_MOVE && b.dribbleMove) {
        float tb, tc, fo, so; bool swap;
        dribbleMovePath(p.sub, &tb, &tc, &fo, &so, &swap);
        float t = p.an.t;
        bool startLeft = b.ballLeftAtMove;
        bool endLeft = swap ? !startLeft : startLeft;
        Vec3 F = dribbleFloorPoint(p, endLeft, fo, so);
        if (t < tb) {
            float s = t / tb;
            Vec3 A = base + b.drRel;
            Vec3 pos = lerp3(A, F, s);
            pos.y = A.y + (BR - A.y) * (0.3f * s + 0.7f * s * s);
            b.ph.pos = pos;
        } else if (t < tc) {
            float s = (t - tb) / (tc - tb);
            Vec3 H = handPos(p, endLeft) - Vec3(0, BR + 0.015f, 0);
            Vec3 pos = lerp3(F, H, s);
            float k = 1.0f - s;
            pos.y = BR + (H.y - BR) * (1.0f - k * k * 0.7f - k * 0.3f);
            b.ph.pos = pos;
        } else {
            b.ph.pos = handPos(p, endLeft) - Vec3(0, BR + 0.015f, 0);
            b.drRel = b.ph.pos - base;
        }
        b.lastU = 0.9f;
        return;
    }
    float u;
    if (p.an.clip == CLIP_DRIBBLE || p.an.clip == CLIP_DRIBBLE_PROTECT) u = frac(p.an.t + 0.7f);
    else if (p.an.upper == CLIP_DRIBBLE_RUN && p.an.uw > 0.5f) u = frac(p.an.ut + 0.7f);
    else { b.dribbleT += DT / 0.55f; u = frac(b.dribbleT + 0.7f); }
    bool left = p.ballLeft;
    Vec3 H = handPos(p, left) - Vec3(0, BR + 0.015f, 0);
    float protectSide = (p.an.clip == CLIP_DRIBBLE_PROTECT) ? 0.34f : 0.24f;
    Vec3 F = dribbleFloorPoint(p, left, p.an.clip == CLIP_DRIBBLE_PROTECT ? 0.12f : 0.32f, protectSide);
    if (u < 0.4f) {
        float s = u / 0.4f;
        Vec3 A = base + b.drRel;
        Vec3 pos = lerp3(A, F, s);
        pos.y = A.y + (BR - A.y) * (0.3f * s + 0.7f * s * s);
        b.ph.pos = pos;
    } else if (u < 0.75f) {
        float s = (u - 0.4f) / 0.35f;
        Vec3 pos = lerp3(F, H, s);
        float k = 1.0f - s;
        pos.y = BR + (H.y - BR) * (1.0f - k * k * 0.7f - k * 0.3f);
        b.ph.pos = pos;
        if (b.lastU < 0.4f) {
            // the bounce: a dribble on or beyond the line is out of bounds
            if (!court::inBounds(F.x, F.z) && m.phase == PH_LIVE) checkOutOfBounds(m);
        }
    } else {
        b.ph.pos = H;
        b.drRel = H - base;
        if (b.lastU < 0.75f) ++p.dribbles;
    }
    b.lastU = u;
}

void ballPositionFromHolder(Match& m) {
    Ball& b = m.ball;
    if (b.holder < 0) return;
    GPlayer& p = m.pl[b.holder];
    Vec3 prev = b.ph.pos;
    if (b.mode == BM_DRIBBLE) dribblePath(m, p);
    else b.ph.pos = heldBallPos(p);
    b.ph.vel = (b.ph.pos - prev) * (1.0f / DT);
    if (b.ph.vel.len2() > 400.0f) b.ph.vel = b.ph.vel.norm() * 20.0f;
    b.ph.spin = Vec3();
}

// ------------------------------------------------------------------ catching
bool tryCatch(Match& m, GPlayer& p, float radius, bool intended) {
    Ball& b = m.ball;
    if (b.holder >= 0 || !p.onCourt || p.hasBall) return false;
    if (p.state == PS_FALL || p.state == PS_GETUP || p.state == PS_STUMBLE || p.state == PS_BENCH) return false;
    if (p.state == PS_SHOOT || p.state == PS_DRIVE_FINISH || p.state == PS_FT) return false;
    if (b.mode == BM_SHOT && !b.shotTouchedRim) return false;
    Vec3 bp = b.ph.pos;
    // hands
    Vec3 hc = handsCenter(p);
    float d2 = (bp - hc).len2();
    bool ok = d2 < radius * radius;
    if (!ok) {
        // body cylinder: a ball arriving at the body is gathered too
        float top = p.y + 2.0f * p.scale * 1.05f;
        Vec2 r = bp.xz() - p.pos;
        float rad = BODY_R * p.scale + BR + (intended ? 0.18f : 0.04f);
        if (bp.y > p.y + 0.15f && bp.y < top && r.len2() < rad * rad) ok = true;
        // a slow ball near the floor: bend down and scoop it
        if (!ok && bp.y < 0.6f && b.ph.vel.len2() < 6.0f * 6.0f && r.len2() < 0.62f * 0.62f && !isAirborne(p)) ok = true;
    }
    if (!ok) return false;
    // fast balls can be fumbled by players who did not expect them
    float speed = (b.ph.vel - v3(p.vel, p.vy)).len();
    if (!intended && speed > 11.0f && rndf(m) < 0.45f) {
        // deflection
        Vec3 n = (bp - hc).norm();
        b.ph.vel = b.ph.vel * 0.35f + n * 3.0f;
        b.lastTouch = (int8_t)(&p - m.pl);
        b.lastTeam = (int8_t)p.team;
        if (b.mode == BM_PASS) b.mode = BM_LOOSE;
        return false;
    }
    giveBall(m, p, true);
    return true;
}

// ------------------------------------------------------------------ passing
float passLaneRisk(Match& m, const GPlayer& from, const GPlayer& to) {
    Vec2 a = from.pos, c = to.pos;
    Vec2 ab = c - a;
    float L2 = ab.len2();
    if (L2 < 1e-3f) return 0;
    float risk = 0;
    for (int i = 0; i < 5; ++i) {
        GPlayer* d = onCourt(m, 1 - from.team, i);
        float t = clampf((d->pos - a).dot(ab) / L2, 0.08f, 0.95f);
        Vec2 q = a + ab * t;
        float dist = (d->pos - q).len();
        float reach = 0.9f + d->info->attr[roster::A_STEAL] * 0.006f;
        if (dist < reach * 1.6f) {
            float r = 1.0f - dist / (reach * 1.6f);
            if (r > risk) risk = r;
        }
    }
    return risk;
}

static float openness(Match& m, const GPlayer& p) {
    float best = 99;
    for (int i = 0; i < 5; ++i) {
        GPlayer* d = onCourt(m, 1 - p.team, i);
        float dd = (d->pos - p.pos).len();
        if (dd < best) best = dd;
    }
    return best;
}

int choosePassTarget(Match& m, GPlayer& p, const Vec2& dir, bool lob) {
    int best = -1;
    float bestScore = -1e9f;
    Vec3 h = hoopPos(m, p.team);
    Vec2 hv(h.x, h.z);
    bool hasDir = dir.len2() > 0.04f;
    Vec2 nd = hasDir ? dir.norm() : Vec2();
    for (int i = 0; i < 5; ++i) {
        int id = m.lineup[p.team][i];
        if (id == (int)(&p - m.pl)) continue;
        GPlayer& t = m.pl[id];
        if (t.state == PS_FALL || t.state == PS_GETUP) continue;
        Vec2 d = t.pos - p.pos;
        float dist = d.len();
        if (dist < 1.2f) continue;
        float score = 0;
        if (hasDir) {
            float al = d.dot(nd) / (dist > 0.01f ? dist : 0.01f);
            score += al * 6.0f;
        }
        score += clampf(openness(m, t), 0, 5) * 0.9f;
        score -= passLaneRisk(m, p, t) * 4.0f;
        score -= dist * 0.12f;
        float toHoop = (t.pos - hv).len();
        if (lob) score += (toHoop < 4.0f ? 4.0f : 0.0f) - toHoop * 0.4f + (float)t.info->attr[roster::A_DUNK] * 0.02f;
        if (t.wantBallT > 0) score += 3.0f;
        // never throw into the backcourt once the frontcourt is established
        if (m.frontcourt && m.phase == PH_LIVE) {
            bool back = (m.attack[p.team] == 1) ? (t.pos.x < 0) : (t.pos.x > 0);
            if (back) score -= 50.0f;
        }
        if (score > bestScore) { bestScore = score; best = id; }
    }
    return best;
}

void startPass(Match& m, GPlayer& p, int target, int type) {
    if (!p.hasBall || target < 0) return;
    Ball& b = m.ball;
    GPlayer& r = m.pl[target];
    if (b.mode == BM_DRIBBLE) { b.mode = BM_HELD; p.dribbleUsed = true; }
    setState(p, PS_PASS);
    p.actionTarget = (int8_t)target;
    p.sub = (uint8_t)type;
    b.passTarget = (int8_t)target;
    b.passType = (uint8_t)type;
    int clip;
    switch (type) {
    case PT_BOUNCE: clip = CLIP_PASS_BOUNCE; break;
    case PT_OVERHEAD: case PT_LOB: case PT_INBOUND: clip = CLIP_PASS_OVERHEAD; break;
    case PT_QUICK: clip = CLIP_PASS_QUICK; break;
    default: clip = CLIP_PASS_CHEST; break;
    }
    float rate = 1.0f + p.info->attr[roster::A_PASS] * 0.003f;
    p.an.play(clip, 0.07f, false, rate);
    p.an.stopUpper(0.05f);
    // quick passes are thrown without turning all the way (no-look)
    float turn = type == PT_QUICK ? 0.6f : 1.0f;
    float want = facingOf(r.pos - p.pos);
    p.facing = wrapAngle(p.facing + wrapAngle(want - p.facing) * turn);
}

// Simulate free flight from 'from' with velocity v for time T (no contacts)
static Vec3 simulate(const Vec3& from, const Vec3& v, float T) {
    phys::BallState s;
    s.pos = from; s.vel = v; s.spin = Vec3();
    int n = (int)(T / phys::SUB_DT + 0.5f);
    for (int i = 0; i < n; ++i) phys::integrateFlight(s, phys::SUB_DT);
    return s.pos;
}

// launch velocity reaching 'target' after T seconds (drag-corrected)
static Vec3 aimVelocity(const Vec3& from, const Vec3& target, float T) {
    Vec3 d = target - from;
    Vec3 v(d.x / T, (d.y + 0.5f * phys::GRAVITY * T * T) / T, d.z / T);
    Vec3 aim = target;
    for (int it = 0; it < 3; ++it) {
        Vec3 got = simulate(from, v, T);
        Vec3 err = target - got;
        aim += err;
        Vec3 dd = aim - from;
        v = Vec3(dd.x / T, (dd.y + 0.5f * phys::GRAVITY * T * T) / T, dd.z / T);
    }
    return v;
}

void throwPass(Match& m, GPlayer& p) {
    Ball& b = m.ball;
    int target = b.passTarget >= 0 ? b.passTarget : p.actionTarget;
    if (target < 0) target = choosePassTarget(m, p, Vec2(), false);
    if (target < 0) return;
    GPlayer& r = m.pl[target];
    int type = b.passType;
    Vec3 from = handsCenter(p) + v3(dirOf(p.facing) * 0.15f, 0.05f);
    float pass = p.info->attr[roster::A_PASS];
    float speed;
    switch (type) {
    case PT_BOUNCE: speed = 7.5f + pass * 0.02f; break;
    case PT_OVERHEAD: speed = 8.5f + pass * 0.025f; break;
    case PT_QUICK: speed = 10.0f + pass * 0.03f; break;
    case PT_LOB: speed = 7.0f; break;
    case PT_INBOUND: speed = 8.0f + pass * 0.02f; break;
    default: speed = 9.0f + pass * 0.03f; break;
    }
    // lead the receiver
    Vec2 rp = r.pos;
    float T = 0.3f;
    for (int it = 0; it < 3; ++it) {
        rp = r.pos + r.vel * T;
        float D = (rp - from.xz()).len();
        T = clampf(D / speed, 0.15f, 1.6f);
    }
    // pressure on the passer
    float pressure = 0;
    for (int i = 0; i < 5; ++i) {
        GPlayer* d = onCourt(m, 1 - p.team, i);
        float dd = (d->pos - p.pos).len();
        if (dd < 1.6f) pressure = fmax_(pressure, 1.0f - dd / 1.6f);
    }
    float D = (rp - from.xz()).len();
    float typeErr = type == PT_QUICK ? 1.5f : (type == PT_LOB ? 1.3f : (type == PT_BOUNCE ? 1.15f : 1.0f));
    float err = (0.04f + (100.0f - pass) * 0.0055f) * (1.0f + pressure * 0.9f) * (0.5f + D / 10.0f) * typeErr;
    if (p.energy < 40) err *= 1.25f;
    if (roster::isLebon(p.info)) err *= 0.5f;
    // occasional bad pass when pressured
    if (pressure > 0.5f && rndf(m) < (100.0f - pass) * 0.0025f) err *= 3.5f;
    float ex = (rndf(m) + rndf(m) - 1.0f) * err, ez = (rndf(m) + rndf(m) - 1.0f) * err, ey = (rndf(m) - 0.5f) * err;
    Vec3 tgt(rp.x + ex, 1.15f * r.scale + ey, rp.z + ez);
    Vec3 v;
    if (type == PT_BOUNCE) {
        // aim at the floor ~60% of the way, the bounce carries it to the receiver's waist
        Vec3 f = from + (tgt - from) * 0.6f;
        f.y = BR;
        float T1 = T * 0.55f;
        v = aimVelocity(from, f, T1);
    } else if (type == PT_LOB) {
        tgt.y = r.state == PS_ALLEYOOP ? tgt.y : 2.6f;
        T = clampf(0.55f + D * 0.055f, 0.6f, 1.25f);
        if (r.state == PS_ALLEYOOP) {
            // to the cutter's hands above the ring at the moment of the slam
            Vec3 hp = hoopPos(m, r.team);
            Vec2 toH = (Vec2(hp.x, hp.z) - r.to).norm();
            tgt = Vec3(r.to.x + toH.x * 0.28f, court::RIM_H + 0.26f, r.to.z + toH.z * 0.28f);
            T = fmax_(r.actionPower - m.time, 0.35f);
        }
        v = aimVelocity(from, tgt, T);
    } else if (type == PT_OVERHEAD || type == PT_INBOUND) {
        tgt.y = 1.55f * r.scale + ey;
        v = aimVelocity(from, tgt, T * 1.08f);
    } else {
        v = aimVelocity(from, tgt, T);
    }
    b.mode = BM_PASS;
    b.holder = -1;
    p.hasBall = false;
    b.passer = (int8_t)(&p - m.pl);
    b.passTarget = (int8_t)target;
    b.flightT = 0;
    b.lastTouch = b.passer;
    b.lastTeam = (int8_t)p.team;
    b.ph.pos = from;
    b.ph.vel = v;
    Vec2 side = Vec2(v.z, -v.x).norm();
    b.ph.spin = Vec3(side.x * -8.0f, 0, side.z * -8.0f);
    b.reboundable = false;
    b.tracker.reset();
    b.passAim = Vec3(rp.x, 0, rp.z);
    b.triedMask = 0;
    if (m.cfg.humanTeam == p.team && m.human == b.passer) m.passFakeTarget = (int8_t)target;
}

// ------------------------------------------------------------------ out of bounds helpers
static bool ballOutOfBoundsPoint(const Vec3& p) { return !court::inBounds(p.x, p.z); }

// ------------------------------------------------------------------ main update
static void looseCatches(Match& m, bool pass) {
    Ball& b = m.ball;
    // intended receiver first, then everybody else by distance
    if (pass && b.passTarget >= 0) {
        GPlayer& r = m.pl[b.passTarget];
        if (r.onCourt && tryCatch(m, r, 0.62f, true)) return;
    }
    int order[10]; float dist[10]; int n = 0;
    for (int t = 0; t < 2; ++t)
        for (int i = 0; i < 5; ++i) {
            int id = m.lineup[t][i];
            if (pass && id == b.passTarget) continue;
            if (pass && id == b.passer && b.flightT < 0.35f) continue;
            GPlayer& p = m.pl[id];
            float d = (b.ph.pos.xz() - p.pos).len2();
            if (d > 2.2f * 2.2f) continue;
            order[n] = id; dist[n] = d; ++n;
        }
    for (int i = 1; i < n; ++i)
        for (int j = i; j > 0 && dist[j] < dist[j - 1]; --j) {
            float tf = dist[j]; dist[j] = dist[j - 1]; dist[j - 1] = tf;
            int ti = order[j]; order[j] = order[j - 1]; order[j - 1] = ti;
        }
    for (int k = 0; k < n; ++k) {
        GPlayer& p = m.pl[order[k]];
        if (pass && p.team != teamOf(b.passer)) {
            // interception: needs the hands in the lane and a good read
            float reach = 0.42f + p.info->attr[roster::A_STEAL] * 0.0035f;
            Vec3 hc = handsCenter(p);
            if ((b.ph.pos - hc).len2() > reach * reach) continue;
            uint32_t bit = 1u << order[k];
            if (b.triedMask & bit) continue;       // one try per defender per pass
            b.triedMask |= bit;
            float chance = 0.05f + p.info->attr[roster::A_STEAL] * 0.0035f - b.ph.vel.len() * 0.012f;
            if (m.cfg.humanTeam >= 0 && p.team != m.cfg.humanTeam) {
                static const float D[3] = {0.6f, 1.0f, 1.25f};
                chance *= D[m.cfg.difficulty];
            }
            if (rndf(m) < chance) {
                int passer = b.passer;
                if (tryCatch(m, p, reach + 0.1f, false) || b.holder == (int)(&p - m.pl)) {
                    if (passer >= 0) ++m.pl[passer].box.tov;
                    ++p.box.stl;
                    notify(m, N_STEAL);
                    stadium::crowdReact(stadium::R_DEFENSE, p.team);
                    return;
                }
            } else if (rndf(m) < 0.3f) {
                // tipped
                Vec3 n = (b.ph.pos - hc).norm();
                b.ph.vel = b.ph.vel * 0.45f + n * 2.0f + Vec3(0, 1.0f, 0);
                b.lastTouch = (int8_t)(&p - m.pl);
                b.lastTeam = (int8_t)p.team;
                b.mode = BM_LOOSE;
                b.looseT = 0;
                return;
            }
            continue;
        }
        if (tryCatch(m, p, pass ? 0.5f : 0.46f, false)) {
            if (pass && b.holder >= 0 && m.pl[b.holder].team != teamOf(b.passer)) {
                if (b.passer >= 0) ++m.pl[b.passer].box.tov;
                ++p.box.stl;
                notify(m, N_STEAL);
            }
            return;
        }
    }
}

void updateBall(Match& m) {
    Ball& b = m.ball;
    b.prevPos = b.ph.pos;
    if (b.mode == BM_HELD || b.mode == BM_DRIBBLE) {
        ballPositionFromHolder(m);
        ballmodel::spinOrientation(b.orient, b.mode == BM_DRIBBLE ? Vec3(-b.ph.vel.z * 3, 0, b.ph.vel.x * 3) : Vec3(), DT);
        return;
    }
    phys::World w;
    w.nets[0] = &m.nets[0];
    w.nets[1] = &m.nets[1];
    phys::StepResult res;
    phys::step(b.ph, b.tracker, w, &res);
    ballmodel::spinOrientation(b.orient, b.ph.spin, DT);
    b.flightT += DT;
    if (b.mode == BM_DEAD) {
        // keep the dead ball inside the arena, stop scoring
        b.tracker.reset();
        return;
    }
    bool live = m.phase == PH_LIVE;
    if (b.mode == BM_TOSS) {
        if (res.scoredHoop >= 0) b.tracker.reset();
        return;
    }
    if (res.contacts & (phys::C_RIM | phys::C_BOARD)) {
        if (b.mode == BM_SHOT) {
            if (!b.shotTouchedRim && (res.contacts & phys::C_RIM)) aiReactToMiss(m);
            if (res.contacts & phys::C_RIM) b.shotTouchedRim = true;
            else if (res.contacts & phys::C_BOARD) b.shotTouchedRim = b.shotTouchedRim || false;
        }
        if (res.contacts & phys::C_RIM) {
            m.lastRimTouchTeam = b.lastTeam;
            if (b.mode == BM_SHOT) {
                // a shot that hits the rim resets the shot clock (paused until possession)
                b.shotClockViolationPending = false;
                m.shotClock = 24;
                m.shotClockOn = false;
            }
        }
    }
    if (res.scoredHoop >= 0) {
        if (live || m.phase == PH_FREETHROW || (m.phase == PH_WHISTLE && (b.shotFouled || b.tryCounts))) onBasket(m, res.scoredHoop);
        b.tracker.reset();
        return;
    }
    if (res.upThroughHoop >= 0 && live) {
        callViolation(m, WH_BASKET_FROM_BELOW, b.lastTeam, b.ph.pos.xz());
        return;
    }
    if (!live && m.phase != PH_FREETHROW && m.phase != PH_JUMPBALL) return;
    if (res.contacts & (phys::C_SUPPORT | phys::C_WALL)) {
        if (live) { checkOutOfBounds(m); return; }
    }
    if ((res.contacts & phys::C_FLOOR) && ballOutOfBoundsPoint(res.floorPoint)) {
        if (live) { checkOutOfBounds(m); return; }
    }
    switch (b.mode) {
    case BM_SHOT: {
        Vec3 hp = court::basketPos(b.shotHoop);
        Vec2 r = b.ph.pos.xz() - Vec2(hp.x, hp.z);
        float hd = r.len();
        bool descendingLow = b.ph.vel.y < 0 && b.ph.pos.y < court::RIM_H - 0.45f;
        bool awayAfterRim = b.shotTouchedRim && (hd > court::RIM_R + 0.45f || b.ph.pos.y < court::RIM_H - 0.25f);
        if ((res.contacts & phys::C_FLOOR) || descendingLow || awayAfterRim) {
            // missed shot: live rebound
            b.mode = BM_LOOSE;
            b.looseT = 0;
            b.reboundable = true;
            if (m.phase == PH_FREETHROW) {
                bool lastFt = m.ftDone + 1 >= m.ftTotal;
                if (!lastFt) { b.mode = BM_DEAD; b.reboundable = false; break; }
                // last free throw missed: the ball becomes live when it hits the rim
                if (b.shotTouchedRim) { m.ftShooter = -1; setPhase(m, PH_LIVE); m.clockStartsOnTouch = true; }
                else { callViolation(m, WH_FT_VIOLATION, teamOf(b.shooter), Vec2(hp.x, hp.z)); return; }
            }
            if (!b.shotTouchedRim && m.shotClock <= 0 && m.shotClockOn) {
                b.shotClockViolationPending = true;
            }
            if (m.periodEndPending) { endOfPeriod(m); return; }
        }
        break;
    }
    case BM_PASS:
        looseCatches(m, true);
        if (b.mode == BM_PASS && (b.flightT > 2.2f || (res.contacts & phys::C_FLOOR && b.passType != PT_BOUNCE) ||
                                  ((res.contacts & phys::C_FLOOR) && b.passType == PT_BOUNCE && b.flightT > 1.6f)))
            b.mode = BM_LOOSE;
        break;
    case BM_LOOSE:
        b.looseT += DT;
        looseCatches(m, false);
        break;
    default: break;
    }
    if (b.shotClockViolationPending && b.mode == BM_LOOSE && (res.contacts & phys::C_FLOOR) && live) {
        b.shotClockViolationPending = false;
        callViolation(m, WH_SHOT_CLOCK, m.poss, b.ph.pos.xz());
    }
}

} // namespace game
