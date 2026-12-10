// RetroHoops45 - shooting: shot selection, the hold/release meter with its green
// window, make probability, physically planned trajectories, layups, dunks,
// alley-oops and free throws. LEBON's shots are planned as makes, always.
#include "match_internal.h"
#include "../entities/stadium.h"

using namespace m3d;

namespace game {

static bool isJumperType(int t) { return t <= SH_CLOSE; }

int shotSkill(const GPlayer& p, int type, bool three) {
    const uint8_t* a = p.info->attr;
    switch (type) {
    case SH_LAYUP: case SH_REVERSE_LAYUP: case SH_TIP: return a[roster::A_LAYUP];
    case SH_DUNK: case SH_STANDING_DUNK: case SH_ALLEYOOP: return a[roster::A_DUNK];
    case SH_CLOSE: return (a[roster::A_LAYUP] + a[roster::A_MID]) / 2;
    case SH_FREE_THROW: return (a[roster::A_MID] * 6 + a[roster::A_THREE] * 4) / 10;
    default: return three ? a[roster::A_THREE] : a[roster::A_MID];
    }
}

bool isThreeAt(const Match& m, const GPlayer& p) { return court::isThree(p.pos.x, p.pos.z, m.attack[p.team]); }

bool canDunk(const GPlayer& p) {
    if (roster::isLebon(p.info)) return true;
    if (p.info->attr[roster::A_DUNK] < 40) return false;
    return standingReach(p) + jumpVelocity(p, 1.0f) >= court::RIM_H + 0.16f;
}

// ------------------------------------------------------------------ evaluation
float contestFactor(Match& m, const GPlayer& s, float* nearest) {
    Vec3 h = hoopPos(m, s.team);
    Vec2 toHoop = (Vec2(h.x, h.z) - s.pos).norm();
    float best = 0, nd = 99;
    for (int i = 0; i < 5; ++i) {
        GPlayer* d = onCourt(m, 1 - s.team, i);
        if (d->state == PS_FALL || d->state == PS_GETUP) continue;
        Vec2 r = d->pos - s.pos;
        float dist = r.len();
        if (dist < nd) nd = dist;
        if (dist > 2.4f) continue;
        float front = dist > 0.01f ? r.dot(toHoop) / dist : 1.0f;           // -1 behind .. 1 in front
        float c = clampf((2.4f - dist) / 1.7f, 0, 1);
        c *= 0.45f + 0.55f * clampf(front * 0.5f + 0.5f, 0, 1);
        c *= 0.8f + 0.2f * clampf(d->scale / s.scale, 0.85f, 1.2f);
        if (d->state == PS_BLOCK || isAirborne(*d)) c *= 1.25f;
        c *= 0.7f + d->info->attr[roster::A_DEFENSE] / 330.0f;
        if (d->beatenT > 0) c *= 0.5f;
        if (c > best) best = c;
    }
    if (nearest) *nearest = nd;
    return clampf(best, 0, 1);
}

float greenWindow(const Match& m, const GPlayer& p, int type) {
    if (roster::isLebon(p.info)) return 1.0f;
    bool three = type != SH_FREE_THROW && isJumperType(type) && isThreeAt(m, p);
    float s = (float)shotSkill(p, type, three);
    float w = 0.03f + s * 0.00055f;
    switch (type) {
    case SH_THREE: w *= 0.85f; break;
    case SH_MOVING_JUMPER: case SH_PULLUP: w *= 0.85f; break;
    case SH_STEPBACK: w *= 0.80f; break;
    case SH_FADEAWAY: w *= 0.75f; break;
    case SH_CLOSE: w *= 1.15f; break;
    case SH_LAYUP: w *= 1.40f; break;
    case SH_REVERSE_LAYUP: w *= 1.25f; break;
    case SH_FREE_THROW: w *= 1.25f; break;
    default: break;
    }
    if (three && type != SH_THREE) w *= 0.92f;
    // deep shots: the window closes quickly beyond NBA range (no green half-court heaves)
    if (type != SH_FREE_THROW) {
        float d = distToOwnTarget(m, p);
        if (d > 8.0f) w *= fmax_(0.12f, 1.0f - (d - 8.0f) * 0.2f);
    }
    if (m.cfg.humanTeam >= 0 && p.team == m.cfg.humanTeam) {
        static const float D[3] = {1.4f, 1.0f, 0.72f};
        w *= D[m.cfg.difficulty];
    }
    if (type != SH_FREE_THROW) {
        Match& mm = const_cast<Match&>(m);
        float c = contestFactor(mm, p, 0);
        w *= 1.0f - 0.45f * c;
    }
    if (p.energy < 50) w *= 0.75f + 0.5f * p.energy / 100.0f;
    return w;
}

float shotMakeChance(Match& m, const GPlayer& p, int type, float q) {
    bool three = type != SH_FREE_THROW && isJumperType(type) && isThreeAt(m, p);
    float s = (float)shotSkill(p, type, three);
    float d = distToOwnTarget(m, p);
    float c;
    switch (type) {
    case SH_LAYUP: c = 0.55f + s * 0.0035f; break;
    case SH_REVERSE_LAYUP: c = (0.55f + s * 0.0035f) * 0.92f; break;
    case SH_CLOSE: c = 0.40f + s * 0.0030f; break;
    case SH_FREE_THROW: c = 0.45f + s * 0.0045f; break;
    case SH_TIP: c = 0.35f + s * 0.003f; break;
    default:
        if (three) {
            c = 0.18f + s * 0.0036f;
            if (d > 7.6f) c -= (d - 7.6f) * 0.06f;   // deep threes
        } else {
            c = 0.28f + s * 0.0035f;
            if (d > 5.5f) c -= (d - 5.5f) * 0.015f;
        }
        break;
    }
    float contestW = 0.55f;
    switch (type) {
    case SH_MOVING_JUMPER: c *= 0.90f; break;
    case SH_PULLUP: c *= 0.93f; break;
    case SH_STEPBACK: c *= 0.90f; contestW = 0.42f; break;
    case SH_FADEAWAY: c *= 0.86f; contestW = 0.35f; break;
    case SH_LAYUP: case SH_REVERSE_LAYUP: contestW = 0.50f; break;
    case SH_FREE_THROW: contestW = 0; break;
    default: break;
    }
    if (contestW > 0) c *= 1.0f - contestW * contestFactor(m, p, 0);
    if (p.energy < 70) c *= 0.8f + 0.2f * p.energy / 70.0f;
    c *= 0.52f + 0.48f * clampf(q, 0, 1);
    if (m.cfg.humanTeam >= 0) {
        bool humanSide = p.team == m.cfg.humanTeam;
        static const float CPU[3] = {0.88f, 1.0f, 1.08f};
        static const float HUM[3] = {1.08f, 1.0f, 0.94f};
        c *= humanSide ? HUM[m.cfg.difficulty] : CPU[m.cfg.difficulty];
    }
    return clampf(c, 0.02f, 0.97f);
}

float aiTimingError(Match& m, const GPlayer& p, int type) {
    bool three = isJumperType(type) && type != SH_FREE_THROW && isThreeAt(m, p);
    float s = (float)shotSkill(p, type, three);
    float sigma = 0.10f + (99.0f - s) * 0.002f;
    if (m.cfg.humanTeam >= 0 && p.team != m.cfg.humanTeam) {
        static const float D[3] = {1.35f, 1.0f, 0.82f};
        sigma *= D[m.cfg.difficulty];
    }
    float g = (rndf(m) + rndf(m) + rndf(m) - 1.5f) * 2.0f;   // ~N(0,1)
    return clampf(g * sigma, -0.45f, 0.45f);
}

// ------------------------------------------------------------------ selection
int pickShotType(Match& m, GPlayer& p, bool* drive) {
    float d = distToOwnTarget(m, p);
    Vec3 h = hoopPos(m, p.team);
    Vec2 toHoop = Vec2(h.x, h.z) - p.pos;
    Vec2 th = toHoop.norm();
    float toward = p.vel.dot(th);
    float spd = p.speedNow;
    *drive = false;
    if (d < 3.4f && (toward > 1.4f || d < 1.7f)) {
        *drive = true;
        float traffic = contestFactor(m, p, 0);
        if (canDunk(p) && d < 3.0f && (spd > 2.3f || d < 1.5f)) {
            bool want = roster::isLebon(p.info) || p.info->attr[roster::A_DUNK] > 60 || p.wantSprint;
            // only the best dunkers try to dunk over a rim protector
            if (!roster::isLebon(p.info) && traffic > 0.7f && p.info->attr[roster::A_DUNK] < 82) want = false;
            if (want) return spd > 2.0f ? SH_DUNK : SH_STANDING_DUNK;
        }
        // reverse layup: arriving from the baseline side past the rim
        float baseline = court::hoopSign(m.attack[p.team]);
        bool behind = (p.pos.x - h.x) * baseline > -0.25f;
        if (behind && fabs_(p.pos.z - h.z) < 2.2f && spd > 1.0f) return SH_REVERSE_LAYUP;
        // floater over a big standing in the lane
        if (traffic > 0.6f && d > 2.3f && !roster::isLebon(p.info)) { *drive = false; return SH_CLOSE; }
        return SH_LAYUP;
    }
    if (d < 3.0f) return SH_CLOSE;
    bool three = isThreeAt(m, p);
    if (p.state == PS_DRIBBLE_MOVE && p.sub == DM_STEPBACK) return SH_STEPBACK;
    if (spd > 2.4f) return toward > 1.0f ? SH_PULLUP : SH_MOVING_JUMPER;
    // fadeaway when a defender is right in the shooter's face inside the arc
    float nd;
    contestFactor(m, p, &nd);
    if (!three && nd < 1.1f && d < 6.5f && (p.wantMove.dot(th) < -0.3f || (rnd(m) & 3) == 0)) return SH_FADEAWAY;
    if (three) return SH_THREE;
    return d > 4.6f ? SH_MID : SH_JUMPER;
}

static void beginMeter(Match& m, GPlayer& p, int type, bool ft) {
    m.meter.active = true;
    m.meter.fill = 0;
    m.meter.green = greenWindow(m, p, type);
    m.meter.result = -99;
    m.meter.showT = 0;
    m.meter.player = (int8_t)(&p - m.pl);
    m.meter.ft = ft;
}

static void setArc(GPlayer& p, float h, float t0, float ta, float t1) { p.jumpH = h; p.jt0 = t0; p.jta = ta; p.jt1 = t1; }

static void startDriveFinish(Match& m, GPlayer& p, int type, bool human) {
    Ball& b = m.ball;
    int hoop = m.attack[p.team];
    Vec3 rim = court::basketPos(hoop);
    Vec2 rimXZ(rim.x, rim.z);
    Vec2 dir = rimXZ - p.pos;
    float dist = dir.len();
    dir = dist > 0.05f ? dir * (1.0f / dist) : dirOf(p.facing);
    setState(p, PS_DRIVE_FINISH);
    p.sub = (uint8_t)type;
    int clip;
    bool dunk = type == SH_DUNK || type == SH_STANDING_DUNK;
    if (dunk) {
        int dk = p.info->attr[roster::A_DUNK], st = p.info->attr[roster::A_STRENGTH];
        uint32_t r = rnd(m);
        if (type == SH_STANDING_DUNK) clip = st > 70 ? CLIP_DUNK_POWER : CLIP_DUNK_2H;
        else if (dk > 82 && (r & 3) == 0) clip = CLIP_DUNK_REVERSE;
        else if (st > 78 && (r & 3) == 1) clip = CLIP_DUNK_POWER;
        else if ((r & 1) || dk < 60) clip = CLIP_DUNK_1H;
        else clip = CLIP_DUNK_2H;
    } else {
        clip = type == SH_REVERSE_LAYUP ? CLIP_REVERSE_LAYUP : CLIP_LAYUP;
    }
    // finishing hand: left hand when attacking the left side of the rim
    Vec2 lft(dir.z, -dir.x);
    p.mirror = (p.pos - rimXZ).dot(lft) > 0.25f && !dunk;
    if (p.info->flags & roster::PF_LEFTY) p.mirror = !p.mirror && !dunk ? true : p.mirror;
    float tRel = anim::eventTime(clip, EV_RELEASE);
    float dur = anim::clipDuration(clip);
    // arrival spot under the rim (dunk: hand over the ring at release)
    float reachOff = dunk ? 0.40f * p.scale : 0.70f;
    Vec2 to = rimXZ - dir * reachOff;
    if (type == SH_REVERSE_LAYUP) {
        // pass under the rim and lay it up from the far side
        Vec2 along = p.vel.len2() > 0.5f ? p.vel.norm() : lft;
        to = rimXZ + along * 0.55f;
        p.facing = facingOf(along);
    } else {
        p.facing = facingOf(dir);
    }
    float travel = (to - p.pos).len();
    float spd = fmax_(p.speedNow, 3.0f);
    float need = travel / spd;
    float rate = clampf(tRel * dur / fmax_(need, 0.2f), 0.85f, 1.3f);
    p.an.play(clip, 0.07f, p.mirror, rate);
    p.an.stopUpper(0.05f);
    p.from = p.pos;
    p.to = to;
    float h;
    if (dunk) {
        float needH = court::RIM_H + 0.18f - standingReach(p);
        h = fmax_(needH, jumpVelocity(p, 0.85f));
        if (roster::isLebon(p.info)) h = fmax_(needH, 0.8f);
    } else {
        h = jumpVelocity(p, 0.7f);
    }
    float t1 = anim::eventTime(clip, EV_LAND);
    setArc(p, h, 0.3f, tRel, t1 > 0 ? t1 : 0.9f);
    if (b.mode == BM_DRIBBLE) b.mode = BM_HELD;
    p.dribbleUsed = true;
    if (human && !dunk && m.cfg.shotMeter) beginMeter(m, p, type, false);
    else p.actionPower = dunk ? 0 : aiTimingError(m, p, type);
    if (human && dunk) m.meter.active = false;
    aiReactToShot(m, p);
}

void startShot(Match& m, GPlayer& p, bool human) {
    if (!p.hasBall) return;
    if (!(canAct(p) || (p.state == PS_DRIBBLE_MOVE && p.an.t > 0.6f))) return;
    bool drive;
    int type = pickShotType(m, p, &drive);
    if (drive) { startDriveFinish(m, p, type, human); return; }
    Ball& b = m.ball;
    setState(p, PS_SHOOT);
    p.sub = (uint8_t)type;
    int clip = type == SH_FADEAWAY ? CLIP_FADEAWAY : CLIP_JUMPSHOT;
    bool three = isThreeAt(m, p);
    float s = (float)shotSkill(p, type, three);
    float rate = 0.92f + s * 0.0014f;
    if (type == SH_PULLUP || type == SH_STEPBACK) rate *= 1.06f;
    p.an.play(clip, 0.07f, (p.info->flags & roster::PF_LEFTY) != 0, rate);
    p.an.stopUpper(0.05f);
    float effort = type == SH_CLOSE ? 0.30f : (type == SH_FADEAWAY ? 0.48f : 0.40f);
    setArc(p, jumpVelocity(p, effort), 0.25f, 0.52f, 0.86f);
    if (b.mode == BM_DRIBBLE) b.mode = BM_HELD;
    p.dribbleUsed = true;
    if (human && m.cfg.shotMeter) beginMeter(m, p, type, false);
    else { p.actionPower = aiTimingError(m, p, type); if (human) m.meter.active = false; }
    aiReactToShot(m, p);
}

void startFreeThrow(Match& m, GPlayer& p, bool human) {
    setState(p, PS_FT);
    p.sub = SH_FREE_THROW;
    p.an.play(CLIP_FREE_THROW, 0.1f, (p.info->flags & roster::PF_LEFTY) != 0, 1.0f);
    p.an.stopUpper(0.05f);
    Vec3 h = hoopPos(m, p.team);
    p.facing = facingOf(Vec2(h.x, h.z) - p.pos);
    if (human && m.cfg.shotMeter) beginMeter(m, p, SH_FREE_THROW, true);
    else p.actionPower = aiTimingError(m, p, SH_FREE_THROW);
}

// ------------------------------------------------------------------ release
static void slam(Match& m, GPlayer& p, bool oop) {
    Ball& b = m.ball;
    int hoop = m.attack[p.team];
    Vec3 rim = court::basketPos(hoop);
    Vec2 dir = (Vec2(rim.x, rim.z) - p.pos).norm();
    if (dir.len2() < 0.5f) dir = dirOf(p.facing);
    int id = (int)(&p - m.pl);
    bool lebon = roster::isLebon(p.info);
    float contest = contestFactor(m, p, 0);
    float fail = lebon ? 0.0f : clampf((62.0f - p.info->attr[roster::A_DUNK]) * 0.004f + contest * 0.24f - 0.01f + (oop ? 0.05f : 0.0f), 0.0f, 0.38f);
    bool make = lebon || rndf(m) >= fail;
    b.mode = BM_SHOT;
    b.holder = -1;
    p.hasBall = false;
    p.released = true;
    b.shooter = (int8_t)id;
    b.lastTouch = (int8_t)id;
    b.lastTeam = (int8_t)p.team;
    if (m.phase == PH_LIVE) { b.shotFouled = false; b.tryCounts = false; }
    b.shotHoop = (int8_t)hoop;
    b.shotType = oop ? (uint8_t)SH_ALLEYOOP : p.sub;
    b.shotPts = 2;
    b.shotGreen = make;
    b.shotTouchedRim = false;
    b.shotBlocked = false;
    b.shotBeforeBuzzer = !(m.clock <= 0 && m.quarter >= 1);
    b.shotAssister = (m.lastPasser >= 0 && teamOf(m.lastPasser) == p.team && m.time - m.lastPassTime < 3.5f && p.dribbles <= 2) ? m.lastPasser : -1;
    b.tracker.reset();
    b.reboundable = false;
    b.flightT = 0;
    b.dunker = (int8_t)id;
    ++p.box.fga;
    m.lastShotT = m.time;
    if (make) {
        b.ph.pos = rim + Vec3(-dir.x * 0.03f, 0.17f, -dir.z * 0.03f);
        b.ph.vel = Vec3(dir.x * 0.25f, -4.2f, dir.z * 0.25f);
        b.ph.spin = Vec3();
    } else {
        // rattled out: the ball is jammed off the back of the rim
        b.ph.pos = rim + Vec3(-dir.x * court::RIM_R, 0.13f, -dir.z * court::RIM_R);
        b.ph.vel = Vec3(dir.x * 2.2f, -1.2f, dir.z * 2.2f);
        b.ph.spin = Vec3(dir.z * 10.0f, 0, -dir.x * 10.0f);
    }
    net::dunkPull(m.nets[hoop], handPos(p, p.mirror), make ? 1.0f : 0.5f);
    m.shake = make ? 0.35f : 0.15f;
    if (make) {
        stadium::crowdReact(stadium::R_DUNK, p.team);
    }
    for (int i = 0; i < 5; ++i) onCourt(m, p.team, i)->paintT = 0;
    if (m.replays && make && (oop || (rnd(m) % 3) == 0)) { m.replayPending = true; m.replaySubject = (int8_t)id; }
}

void finishShotRelease(Match& m, GPlayer& p, float err) {
    Ball& b = m.ball;
    if (!p.hasBall || b.holder != (int)(&p - m.pl)) { p.released = true; return; }
    int type = p.sub;
    if (type == SH_DUNK || type == SH_STANDING_DUNK || type == SH_ALLEYOOP) { slam(m, p, type == SH_ALLEYOOP); return; }
    int id = (int)(&p - m.pl);
    int hoop = m.attack[p.team];
    bool ft = type == SH_FREE_THROW;
    bool three = !ft && isJumperType(type) && isThreeAt(m, p);
    bool lebon = roster::isLebon(p.info);
    float w = greenWindow(m, p, type);
    bool humanMeter = m.meter.active && m.meter.player == id;
    float wJudge = humanMeter ? w : w * 0.35f;     // AI greens are rarer than the window suggests
    bool green = lebon || fabs_(err) <= wJudge;
    float q = green ? 1.0f : clampf(1.0f - (fabs_(err) - wJudge) / 0.35f, 0, 1);
    float chance = shotMakeChance(m, p, type, q);
    bool make = green || rndf(m) < chance;
    if (lebon) make = true;
    // meter feedback
    if (humanMeter) {
        m.meter.active = false;
        m.meter.result = lebon ? 0.0f : err;
        m.meter.showT = 1.3f;
        if (green) notify(m, fabs_(err) < w * 0.3f || lebon ? N_PERFECT : N_GREEN, fabs_(err) < w * 0.3f || lebon ? "PERFECT" : "GREEN RELEASE");
        else notify(m, err < 0 ? N_EARLY : N_LATE);
    }
    // the ball leaves the hand
    Vec3 from = b.ph.pos;
    b.mode = BM_SHOT;
    b.holder = -1;
    p.hasBall = false;
    p.released = true;
    b.shooter = (int8_t)id;
    b.lastTouch = (int8_t)id;
    b.lastTeam = (int8_t)p.team;
    if (m.phase == PH_LIVE) { b.shotFouled = false; b.tryCounts = false; }
    b.shotHoop = (int8_t)hoop;
    b.shotType = (uint8_t)type;
    b.shotPts = ft ? 1 : (three ? 3 : 2);
    b.shotGreen = green;
    b.shotTouchedRim = false;
    b.shotBlocked = false;
    b.shotQuality = chance;
    b.shotBeforeBuzzer = m.clock > 0 || !m.clockRun;
    b.shotAssister = (!ft && m.lastPasser >= 0 && teamOf(m.lastPasser) == p.team && m.time - m.lastPassTime < 3.5f && p.dribbles <= 2) ? m.lastPasser : -1;
    b.tracker.reset();
    b.reboundable = false;
    b.flightT = 0;
    b.dunker = -1;
    m.lastShotT = m.time;
    if (ft) ++p.box.fta;
    else { ++p.box.fga; if (three) ++p.box.tpa; }
    for (int i = 0; i < 5; ++i) onCourt(m, p.team, i)->paintT = 0;
    // trajectory
    float angle;
    bool bank = false;
    Vec3 rim = court::basketPos(hoop);
    switch (type) {
    case SH_LAYUP: case SH_REVERSE_LAYUP: {
        angle = 62.0f * DEG;
        Vec2 r = from.xz() - Vec2(rim.x, rim.z);
        float sideAng = fabs_(fatan2(r.z, -court::hoopSign(hoop) * r.x));   // 0 = straight on
        bank = sideAng > 0.35f && sideAng < 1.25f;
        break;
    }
    case SH_CLOSE: angle = 57.0f * DEG; bank = rnd(m) & 1; break;
    case SH_FREE_THROW: angle = 52.0f * DEG; break;
    case SH_THREE: angle = 49.0f * DEG; break;
    case SH_FADEAWAY: angle = 54.0f * DEG; break;
    default: angle = 51.0f * DEG; break;
    }
    angle += ((float)(p.info->number % 5) - 2.0f) * 0.6f * DEG;   // personal arc
    phys::ShotPlan plan;
    bool ok;
    if (make) {
        ok = phys::planShot(from, hoop, true, angle, 0, 0, bank, &plan);
        if (!ok) ok = phys::planShot(from, hoop, true, angle + 6 * DEG, 0, 0, false, &plan);
    } else {
        int kind;
        float sev = clampf(fabs_(err) * 1.6f + (1.0f - chance) * 0.45f, 0.1f, 1.0f);
        if (err < -0.25f) kind = 4;
        else if (err < -wJudge) kind = 0;
        else if (err > wJudge) kind = 1;
        else kind = 2 + (int)(rnd(m) & 1);
        if (contestFactor(m, p, 0) > 0.7f && (rnd(m) & 3) == 0) kind = 4;
        ok = phys::planShot(from, hoop, false, angle, kind, sev, false, &plan);
        if (!ok) ok = phys::planShot(from, hoop, false, angle, 0, 0.5f, false, &plan);
    }
    if (!ok) {
        // no verified path (extreme positions): plain lob at the ring
        phys::solveLaunch(from, rim, 55.0f * DEG, 0, &plan);
    }
    b.ph.vel = plan.vel;
    b.ph.spin = plan.spin;
    if (!ft) {
        if (type == SH_LAYUP || type == SH_REVERSE_LAYUP || type == SH_CLOSE) stadium::crowdReact(stadium::R_CHEER, p.team);
        if (m.clock < 3.0f && m.clockRun && m.quarter >= 4) stadium::crowdReact(stadium::R_BIGSHOT, -1);
    }
}

void updateShot(Match& m, GPlayer& p, bool keyDown) {
    anim::Animator& an = p.an;
    int id = (int)(&p - m.pl);
    Vec3 h = hoopPos(m, p.team);
    if (p.state == PS_ALLEYOOP) {
        Ball& b = m.ball;
        float tRelN = anim::eventTime(CLIP_DUNK_2H, EV_RELEASE);
        float relSec = tRelN * anim::clipDuration(CLIP_DUNK_2H);
        if (p.jumpH <= 0) {
            // cut toward the takeoff spot until it is time to leave the floor
            walkTo(p, p.to, 1.0f);
            p.wantSprint = true;
            float remain = p.actionPower - m.time;
            if (remain <= relSec * 1.05f || remain < 0.1f) {
                float rate = clampf(relSec / fmax_(remain, 0.05f), 0.8f, 1.35f);
                p.an.play(CLIP_DUNK_2H, 0.06f, false, rate);
                p.an.stopUpper(0.05f);
                p.from = p.pos;
                p.facing = facingOf(Vec2(h.x, h.z) - p.pos);
                float needH = court::RIM_H + 0.25f - standingReach(p);
                setArc(p, fmax_(needH, jumpVelocity(p, 0.9f)), 0.3f, tRelN, 0.92f);
            }
            bool lobComing = b.mode == BM_PASS && b.passTarget == id;
            bool winding = b.mode == BM_HELD && b.holder >= 0 && m.pl[b.holder].team == p.team && m.pl[b.holder].state == PS_PASS;
            if (!lobComing && !winding && p.jumpH <= 0) setState(p, PS_FREE);
            return;
        }
        if (!p.hasBall && b.mode == BM_PASS && b.passTarget == id && an.t > tRelN - 0.2f && an.t < tRelN + 0.12f) {
            if ((b.ph.pos - handsCenter(p)).len2() < 0.8f * 0.8f) giveBall(m, p, true);
        }
        if (p.hasBall && an.t >= tRelN && !p.released) {
            p.sub = SH_ALLEYOOP;
            finishShotRelease(m, p, 0);
            notify(m, N_ALLEYOOP);
        }
        if (an.finished) setState(p, p.hasBall ? PS_HOLD : PS_FREE);
        return;
    }
    int clip = an.clip;
    float tRel = anim::eventTime(clip, EV_RELEASE);
    if (tRel <= 0) tRel = 0.45f;
    if (p.state == PS_SHOOT || p.state == PS_FT) {
        // square up to the basket
        faceToward(p, Vec2(h.x, h.z), 12.0f * DT);
    }
    if (!p.released && p.hasBall) {
        float fill = an.t / tRel;
        bool dunk = p.state == PS_DRIVE_FINISH && (p.sub == SH_DUNK || p.sub == SH_STANDING_DUNK);
        bool meter = m.meter.active && m.meter.player == id;
        if (meter && !keyDown && fill < 0.22f && p.state == PS_SHOOT && p.st > 0.03f) {
            // a quick tap is a pump fake: the ball stays in the hands, the dribble is gone
            m.meter.active = false;
            setState(p, PS_HOLD);
            p.an.play(CLIP_PUMP_FAKE, 0.06f, false, 1.1f);
            p.lockT = 0.35f;
            p.jumpH = 0;
            p.y = 0;
            return;
        }
        if (meter) {
            m.meter.fill = fill;
            float lateCap = p.state == PS_DRIVE_FINISH ? 1.25f : 1.45f;
            if ((!keyDown && p.st > 0.06f) || fill >= lateCap) finishShotRelease(m, p, fill - 1.0f);
        } else if (dunk) {
            if (an.t >= tRel) finishShotRelease(m, p, 0);
        } else {
            float target = 1.0f + p.actionPower;
            if (p.state == PS_DRIVE_FINISH && target > 1.2f) target = 1.2f;
            if (fill >= target) finishShotRelease(m, p, p.actionPower);
        }
    }
    if (an.finished) {
        if (p.state == PS_FT) setState(p, PS_FREE);
        else setState(p, p.hasBall ? PS_HOLD : PS_FREE);
        p.y = 0;
    }
}

// ------------------------------------------------------------------ alley-oop
bool startAlleyOop(Match& m, GPlayer& passer, GPlayer& r) {
    if (!r.onCourt || r.hasBall || !canDunk(r) || r.info->attr[roster::A_DUNK] < 55) return false;
    if (r.state != PS_FREE) return false;
    int hoop = m.attack[r.team];
    Vec3 rim = court::basketPos(hoop);
    Vec2 rimXZ(rim.x, rim.z);
    Vec2 dir = rimXZ - r.pos;
    float dist = dir.len();
    if (dist < 1.2f || dist > 8.5f) return false;
    dir = dir * (1.0f / dist);
    Vec2 to = rimXZ - dir * (0.42f * r.scale);
    float D = (to - passer.pos).len();
    float windup = anim::eventTime(CLIP_PASS_OVERHEAD, EV_RELEASE) * anim::clipDuration(CLIP_PASS_OVERHEAD) /
                   (1.0f + passer.info->attr[roster::A_PASS] * 0.003f);
    float T0 = clampf(0.55f + D * 0.055f, 0.6f, 1.25f);
    float total = windup + T0;
    // can the cutter get there?
    float run = (to - r.pos).len();
    if (run / maxSpeed(m, r) > total + 0.35f) return false;
    setState(r, PS_ALLEYOOP);
    r.sub = SH_ALLEYOOP;
    r.to = to;
    r.actionPower = m.time + total;
    return true;
}

} // namespace game
