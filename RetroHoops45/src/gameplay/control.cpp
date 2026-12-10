// RetroHoops45 - human control: camera-relative movement and context-sensitive
// buttons (offense: shoot / pass / dribble move / lob; defense: block / steal /
// switch / intentional foul).
#include "match_internal.h"

using namespace m3d;

namespace game {

void setInput(Match& m, const Input& in) { m.in = in; }

static Vec2 stickWorld(const Match& m) {
    Vec2 cf = (m.camTarget - m.camEye).xz();
    if (cf.len2() < 1e-4f) cf = Vec2(0, -1);
    cf = cf.norm();
    Vec2 cr(-cf.z, cf.x);
    Vec2 v = cr * m.in.mx + cf * m.in.my;
    float l = v.len();
    if (l > 1.0f) v *= 1.0f / l;
    return v;
}

static int pickPassType(Match& m, GPlayer& p, GPlayer& r) {
    float dist = (r.pos - p.pos).len();
    if (dist > 10.0f) return PT_OVERHEAD;
    if (passLaneRisk(m, p, r) > 0.35f && dist < 7.5f) return PT_BOUNCE;
    if (m.in.sprint && dist < 6.0f) return PT_QUICK;
    return PT_CHEST;
}

static int dribbleMoveFor(const GPlayer& p, const Vec2& stick, bool sprint) {
    if (stick.len2() < 0.05f) return DM_HESITATION;
    Vec2 f = dirOf(p.facing);
    Vec2 left(f.z, -f.x);
    float fwd = stick.dot(f), side = stick.dot(left);
    if (fwd < -0.55f) return DM_STEPBACK;
    bool towardOtherHand = p.ballLeft ? side < -0.3f : side > 0.3f;
    if (towardOtherHand) return sprint ? DM_BEHIND_BACK : DM_CROSSOVER;
    if (fwd > 0.6f) return sprint ? DM_SPIN : DM_BETWEEN_LEGS;
    return DM_BETWEEN_LEGS;
}

static void switchDefender(Match& m) {
    if (m.switchCooldown > 0) return;
    int t = m.cfg.humanTeam;
    Vec2 b = m.ball.ph.pos.xz();
    int best = -1; float bd = 1e9f;
    for (int i = 0; i < 5; ++i) {
        int id = m.lineup[t][i];
        if (id == m.human) continue;
        float d = (m.pl[id].pos - b).len2();
        if (d < bd) { bd = d; best = id; }
    }
    if (best >= 0) { m.human = best; m.switchCooldown = 0.25f; }
}

void applyHumanInput(Match& m) {
    if (m.cfg.humanTeam < 0) return;
    const Input& in = m.in;
    if (in.cameraPressed) m.userCam = (uint8_t)((m.userCam + 1) % CAM_FREETHROW);
    if (!in.shootDown) m.humanShotKeyBlocked = false;
    if (m.phase != PH_LIVE) return;
    if (m.human < 0 || !m.pl[m.human].onCourt || m.pl[m.human].team != m.cfg.humanTeam) humanAutoSwitch(m);
    if (m.human < 0) return;
    GPlayer& p = m.pl[m.human];
    Vec2 mv = stickWorld(m);
    if (p.state == PS_FREE || p.state == PS_HOLD) {
        p.wantMove = mv;
        p.wantSprint = in.sprint;
    }
    Ball& b = m.ball;
    if (p.hasBall) {
        bool ready = canAct(p) || (p.state == PS_DRIBBLE_MOVE && p.an.t > 0.6f);
        if (!ready) return;
        if (in.shootPressed && !m.humanShotKeyBlocked) { startShot(m, p, true); return; }
        if (in.passPressed) {
            int t = choosePassTarget(m, p, mv, false);
            if (t >= 0) startPass(m, p, t, pickPassType(m, p, m.pl[t]));
            return;
        }
        if (in.lobPressed) {
            int t = choosePassTarget(m, p, mv, true);
            if (t >= 0) {
                startAlleyOop(m, p, m.pl[t]);
                startPass(m, p, t, PT_LOB);
            }
            return;
        }
        if (in.movePressed && canAct(p)) {
            if (b.mode == BM_HELD && p.dribbleUsed) {
                // dribbling again after picking it up
                callViolation(m, WH_DOUBLE_DRIBBLE, p.team, p.pos);
                return;
            }
            if (b.mode == BM_HELD) { b.mode = BM_DRIBBLE; b.dribbleT = 0; setState(p, PS_FREE); return; }
            startDribbleMove(m, p, dribbleMoveFor(p, mv, in.sprint));
        }
        return;
    }
    bool defense = p.team != m.poss;
    bool looseBall = b.holder < 0 && (b.mode == BM_LOOSE || (b.mode == BM_SHOT && b.shotTouchedRim));
    // box-out: standing still between your man and the rim while a shot is up seals him
    if (defense && b.mode == BM_SHOT && !b.shotTouchedRim && p.mark >= 0 && p.state == PS_FREE && mv.len2() < 0.04f && canAct(p)) {
        GPlayer& man = m.pl[p.mark];
        Vec3 rim = court::basketPos(b.shotHoop);
        Vec2 r(rim.x, rim.z);
        if ((man.pos - p.pos).len() < 1.3f && (p.pos - r).len() < (man.pos - r).len() && (p.pos - r).len() < 6.0f) {
            p.boxOut = 1.0f;
            if (p.an.clip != CLIP_BOX_OUT) {
                p.facing = facingOf(man.pos - p.pos) + PI;
                p.an.play(CLIP_BOX_OUT, 0.12f);
            }
        }
    }
    if (in.movePressed) {
        if (defense) switchDefender(m);
        else if (b.holder >= 0 && b.holder != m.human) { m.human = b.holder; }
    }
    if (!canAct(p)) return;
    if (in.shootPressed) {
        Vec3 bp = b.ph.pos;
        float hd = (bp.xz() - p.pos).len();
        if (looseBall && hd < 2.5f) startRebound(m, p);
        else if (defense) startBlock(m, p, false);
        else if (hd < 2.0f && b.holder < 0) startRebound(m, p);
        return;
    }
    if (in.passPressed) {
        if (defense) startSteal(m, p);
        else p.wantBallT = 1.5f;       // call for the ball
        return;
    }
    if (in.foulPressed && defense) { startFoulGrab(m, p); return; }
}

} // namespace game
