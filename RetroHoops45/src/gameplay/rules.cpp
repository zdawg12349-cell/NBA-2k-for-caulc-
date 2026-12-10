// RetroHoops45 - rules: contact fouls, violations, scoring, restarts (inbounds,
// free throws, jump balls) and the referee's whistle.
// Every foul comes from a physical contact between two bodies (or a hand and a
// body); the referee only decides whether a contact is worth a whistle.
#include "match_internal.h"
#include "../entities/stadium.h"
#include <stdio.h>
#include <string.h>

using namespace m3d;

namespace game {

static int teamOfHoop(const Match& m, int hoop) { return m.attack[0] == hoop ? 0 : 1; }
bool inBonus(const Match& m, int team) { return m.teamFouls[team] > (m.quarter > 4 ? 3 : 4); }
static bool lastTwoMinutes(const Match& m) { return m.quarter >= 4 && m.clock <= 120.0f; }
static float playerMass(const GPlayer& p) { return 0.6f + p.info->attr[roster::A_STRENGTH] * 0.008f + p.scale * 0.6f; }

static bool inShootingMotion(const Match& m, const GPlayer& p) {
    if (p.state == PS_SHOOT || p.state == PS_FT) return !p.released || isAirborne(p);
    if (p.state == PS_DRIVE_FINISH || p.state == PS_ALLEYOOP) return p.jumpH > 0 && (!p.released || isAirborne(p));
    (void)m;
    return false;
}

Vec2 sidelineSpot(const Match& m, const Vec2& near) {
    (void)m;
    float x = clampf(near.x, -court::HALF_LEN + 1.0f, court::HALF_LEN - 1.0f);
    float z = near.z >= 0 ? court::HALF_WID + 0.4f : -(court::HALF_WID + 0.4f);
    // the far sideline hosts the benches and the scorer's table: inbound from the near side
    // there unless the ball went out right there
    return Vec2(x, z);
}

static Vec2 inboundSpotFor(const Match& m, const Vec2& at) {
    if (fabs_(at.x) > court::HALF_LEN - 0.4f && fabs_(at.z) < court::HALF_WID - 0.4f) {
        float sg = at.x > 0 ? 1.0f : -1.0f;
        float z = clampf(at.z, -court::LANE_HALF - 1.5f, court::LANE_HALF + 1.5f);
        if (fabs_(z) < 1.4f) z = z < 0 ? -1.4f : 1.4f;    // not behind the backboard
        return Vec2(sg * (court::HALF_LEN + 0.4f), z);
    }
    return sidelineSpot(m, at);
}

// ------------------------------------------------------------------ scoring
static void addPoints(Match& m, int team, int pts) {
    int before = m.score[team] - m.score[1 - team];
    m.score[team] += pts;
    int q = m.quarter - 1;
    if (q > 9) q = 9;
    m.qscore[team][q] = (uint8_t)(m.qscore[team][q] + pts);
    int after = m.score[team] - m.score[1 - team];
    if (before <= 0 && after > 0 && m.score[0] + m.score[1] > 4) ++m.leadChanges;
    if (after > m.biggestLead[team]) m.biggestLead[team] = after;
    m.runPoints[team] += pts;
    m.runPoints[1 - team] = 0;
    // game winner: the go-ahead basket in the final seconds
    if (m.quarter >= 4 && m.clock < 5.0f && before <= 0 && after > 0) {
        notify(m, N_GAME_WINNER);
        stadium::crowdReact(stadium::R_BIGSHOT, team);
        if (m.replays && m.ball.shooter >= 0) { m.replayPending = true; m.replayForce = true; m.replaySubject = m.ball.shooter; }
    }
}

static void creditFG(Match& m, int scorer, int pts, bool three) {
    GPlayer& s = m.pl[scorer];
    s.box.pts = (uint8_t)(s.box.pts + pts);
    ++s.box.fgm;
    if (three) ++s.box.tpm;
    m.lastScorer = scorer;
}

static void afterMadeBasketRestart(Match& m, int scoringTeam, int hoop) {
    // the other team inbounds from the baseline under the basket it defends
    int team = 1 - scoringTeam;
    Vec3 hp = court::basketPos(hoop);
    float sg = court::hoopSign(hoop);
    m.afterScore = true;
    if (lastTwoMinutes(m)) stopClock(m);
    deadBall(m, m.ball.ph.pos);
    m.restart = RS_INBOUND;
    m.restartTeam = team;
    m.restartSpot = Vec2(sg * (court::HALF_LEN + 0.45f), hp.z + 1.6f);
    m.restartBaseline = true;
    setPhase(m, PH_WHISTLE);       // short pause while the ball drops through the net
    m.whistle = WH_NONE;
    m.phaseT = 0.35f;
    if (m.clockRun) { /* the clock keeps running after a basket (outside the last 2 minutes) */ }
}

void onBasket(Match& m, int hoop) {
    Ball& b = m.ball;
    int team = teamOfHoop(m, hoop);
    // free throws
    if (m.phase == PH_FREETHROW && b.shotType == SH_FREE_THROW && b.shooter >= 0) {
        GPlayer& s = m.pl[b.shooter];
        addPoints(m, team, 1);
        ++s.box.ftm;
        s.box.pts = (uint8_t)(s.box.pts + 1);
        ++m.ftMade;
        b.mode = BM_DEAD;
        notify(m, N_GOOD, "FREE THROW GOOD");
        stadium::crowdReact(stadium::R_CLAP, team);
        return;   // updateFreeThrows advances
    }
    bool clockWasRunning = m.clockRun;
    int pts = 2;
    int scorer = -1;
    bool three = false;
    if (b.lastTouch >= 0 && b.lastTouch != b.shooter && teamOf(b.lastTouch) == team && b.mode == BM_LOOSE) {
        // tipped in by a teammate
        scorer = b.lastTouch;
        pts = 2; three = false;
        ++m.pl[scorer].box.fga;
        b.shotAssister = -1;
    } else if (b.shooter >= 0 && teamOf(b.shooter) == team) {
        pts = b.shotPts == 3 ? 3 : 2;
        three = pts == 3;
        scorer = b.shooter;
    }
    if (scorer < 0) {
        // knocked in by the defense: credit the nearest attacking player
        float best = 1e9f;
        for (int i = 0; i < 5; ++i) {
            int id = m.lineup[team][i];
            float d = (m.pl[id].pos - b.ph.pos.xz()).len2();
            if (d < best) { best = d; scorer = id; }
        }
        ++m.pl[scorer].box.fga;
    }
    if (m.periodEndPending && !b.shotBeforeBuzzer) {
        // released after the horn: no basket
        endOfPeriod(m);
        return;
    }
    addPoints(m, team, pts);
    creditFG(m, scorer, pts, three);
    if (b.shotAssister >= 0 && b.shooter == scorer && teamOf(b.shotAssister) == team) ++m.pl[b.shotAssister].box.ast;
    bool dunk = b.dunker == scorer && b.dunker >= 0;
    if (dunk) notify(m, b.shotType == SH_ALLEYOOP ? N_ALLEYOOP : N_DUNK);
    else if (three) { notify(m, N_THREE); stadium::crowdReact(stadium::R_BIGSHOT, team); }
    else { stadium::crowdReact(stadium::R_CHEER, team); }
    GPlayer& sp = m.pl[scorer];
    if (m.periodEndPending || (m.clock <= 0.05f && clockWasRunning)) {
        notify(m, N_BUZZER);
        if (m.replays) { m.replayPending = true; m.replayForce = true; m.replaySubject = (int8_t)scorer; }
    }
    // reactions (never a "miss" reaction for a make)
    if ((three || dunk) && !sp.hasBall) sp.contactThisAction = sp.contactThisAction;  // celebration starts on landing
    b.reboundable = false;
    if (b.tryCounts && m.phase == PH_WHISTLE) {
        // the foul away from the ball keeps its own restart (inbound / free throws)
        b.tryCounts = false;
        b.mode = BM_DEAD;
        return;
    }
    m.afterScore = true;
    if (b.shotFouled && b.shooter == scorer) {
        // and-one
        b.shotFouled = false;
        notify(m, N_AND_ONE);
        stadium::crowdReact(stadium::R_BIGSHOT, team);
        m.restart = RS_FREETHROWS;
        m.restartShooter = scorer;
        m.restartCount = 1;
        m.restartPossAfter = false;
        deadBall(m, b.ph.pos);
        if (m.phase != PH_WHISTLE) setPhase(m, PH_WHISTLE);
        return;
    }
    if (m.periodEndPending) { endOfPeriod(m); return; }
    afterMadeBasketRestart(m, team, hoop);
}

// ------------------------------------------------------------------ whistles
static void blowWhistle(Match& m, int wh, const char* text) {
    m.whistle = (uint8_t)wh;
    strncpy(m.whistleText, text, sizeof(m.whistleText) - 1);
    m.whistleText[sizeof(m.whistleText) - 1] = 0;
    stopClock(m);
    m.clockStartsOnTouch = false;
    setPhase(m, PH_WHISTLE);
}

void callFoul(Match& m, int fouler, int fouled, int kind, float severity) {
    if (m.phase != PH_LIVE) return;
    (void)severity;
    GPlayer& f = m.pl[fouler];
    GPlayer& v = m.pl[fouled];
    int ft = f.team;
    ++f.fouls;
    ++f.box.pf;
    bool offensive = kind == FK_CHARGE || kind == FK_ILLEGAL_SCREEN || (kind == FK_PUSH && ft == m.poss);
    bool bonusBefore = inBonus(m, ft);
    ++m.teamFouls[ft];
    m.fouler = (int8_t)fouler;
    m.fouled = (int8_t)fouled;
    m.foulKind = (uint8_t)kind;
    char txt[28];
    snprintf(txt, sizeof(txt), "%s #%d", offensive ? "OFFENSIVE FOUL" : foulName(kind), f.info->number);
    int wh = offensive ? WH_OFFENSIVE_FOUL : (kind == FK_SHOOTING ? WH_SHOOTING_FOUL : (kind == FK_INTENTIONAL ? WH_INTENTIONAL : WH_FOUL));
    Vec2 spot = v.pos;
    Ball& b = m.ball;
    bool shotLive = kind == FK_SHOOTING && (b.mode == BM_SHOT || (v.hasBall && inShootingMotion(m, v)));
    // a foul away from the ball while a try is in the air
    bool tryInAir = b.mode == BM_SHOT && b.shooter >= 0 && !b.shotBlocked && kind != FK_SHOOTING;
    b.tryCounts = false;
    if (tryInAir) {
        if (offensive) {
            // the basket cannot count, and the try is not a field goal attempt
            GPlayer& s = m.pl[b.shooter];
            if (s.box.fga) --s.box.fga;
            if (b.shotPts == 3 && s.box.tpa) --s.box.tpa;
            b.shooter = -1;
            b.reboundable = false;
        } else {
            b.tryCounts = true;
        }
    }
    blowWhistle(m, wh, txt);
    notify(m, N_FOUL, txt);
    int sig = kind == FK_CHARGE ? CLIP_REF_CHARGE : (kind == FK_BLOCKING ? CLIP_REF_BLOCKING : (kind == FK_INTENTIONAL ? CLIP_REF_INTENTIONAL : CLIP_REF_FOUL));
    refSignal(m, sig, spot);
    if (f.fouls >= 6) { notify(m, N_FOULOUT); }
    if (!bonusBefore && inBonus(m, ft) && !offensive) notify(m, N_BONUS);
    if (offensive) {
        ++f.box.tov;
        if (b.holder >= 0) deadBall(m, b.ph.pos);
        else if (b.mode != BM_SHOT) deadBall(m, b.ph.pos);
        b.shotFouled = false;
        m.restart = RS_INBOUND;
        m.restartTeam = 1 - ft;
        m.restartSpot = inboundSpotFor(m, spot);
        m.restartBaseline = false;
        return;
    }
    if (kind == FK_SHOOTING) {
        m.restart = RS_FREETHROWS;
        m.restartShooter = fouled;
        m.restartPossAfter = false;
        if (shotLive) {
            b.shotFouled = true;
            m.restartCount = -1;          // decided when the shot comes down (and-one?)
        } else {
            m.restartCount = isThreeAt(m, v) ? 3 : 2;
            if (b.holder >= 0) deadBall(m, b.ph.pos);
        }
        return;
    }
    // common / intentional fouls: the ball is dead
    if (b.holder >= 0) deadBall(m, b.ph.pos);
    else if (b.mode != BM_SHOT) deadBall(m, b.ph.pos);
    if (kind == FK_INTENTIONAL || inBonus(m, ft)) {
        m.restart = RS_FREETHROWS;
        m.restartShooter = fouled;
        m.restartCount = 2;
        m.restartPossAfter = false;
    } else {
        m.restart = RS_INBOUND;
        m.restartTeam = v.team;
        m.restartSpot = sidelineSpot(m, spot);
        m.restartBaseline = false;
        if (v.team == m.poss && m.shotClock < 14) m.shotClock = 14;
    }
}

void callViolation(Match& m, int wh, int offendingTeam, const Vec2& spot) {
    if (m.phase != PH_LIVE && m.phase != PH_INBOUND && !(m.phase == PH_FREETHROW && wh == WH_FT_VIOLATION)) return;
    Ball& b = m.ball;
    // turnover credited to the player responsible
    int culprit = b.holder >= 0 ? b.holder : b.lastTouch;
    if (culprit >= 0 && teamOf(culprit) == offendingTeam && wh != WH_FT_VIOLATION) ++m.pl[culprit].box.tov;
    const char* name = whistleName(wh);
    blowWhistle(m, wh, name);
    notify(m, wh == WH_SHOT_CLOCK ? N_SHOTCLOCK : (wh == WH_OUT_OF_BOUNDS ? N_OUT : N_VIOLATION), name);
    if (wh != WH_OUT_OF_BOUNDS) notify(m, N_TURNOVER);
    int sig = wh == WH_SHOT_CLOCK ? CLIP_REF_SHOTCLOCK : (wh == WH_OUT_OF_BOUNDS ? CLIP_REF_POINT : CLIP_REF_VIOLATION);
    refSignal(m, sig, spot);
    deadBall(m, b.ph.pos);
    b.shotFouled = false;
    b.tryCounts = false;
    m.restart = RS_INBOUND;
    m.restartTeam = 1 - offendingTeam;
    m.restartSpot = inboundSpotFor(m, spot);
    m.restartBaseline = fabs_(m.restartSpot.x) > court::HALF_LEN;
    if (wh == WH_FT_VIOLATION) {
        float sg = m.restartSpot.x > 0 ? 1.0f : -1.0f;
        m.restartSpot = Vec2(sg * (court::HALF_LEN + 0.45f), 1.6f);
        m.restartBaseline = true;
    }
}

void checkOutOfBounds(Match& m) {
    if (m.phase != PH_LIVE) return;
    Ball& b = m.ball;
    int team;
    Vec2 at;
    if (b.holder >= 0) { team = m.pl[b.holder].team; at = m.pl[b.holder].pos; }
    else { team = b.lastTeam >= 0 ? b.lastTeam : m.poss; at = b.ph.pos.xz(); }
    at.x = clampf(at.x, -court::HALF_LEN - 0.1f, court::HALF_LEN + 0.1f);
    at.z = clampf(at.z, -court::HALF_WID - 0.1f, court::HALF_WID + 0.1f);
    if (b.mode == BM_SHOT && b.shotClockViolationPending) {
        callViolation(m, WH_SHOT_CLOCK, m.poss, at);
        return;
    }
    callViolation(m, WH_OUT_OF_BOUNDS, team, at);
}

// ------------------------------------------------------------------ contacts
void checkContacts(Match& m) {
    for (int k = 0; k < m.ncontacts && m.phase == PH_LIVE; ++k) {
        ContactEv c = m.contacts[k];
        GPlayer& a = m.pl[c.a];
        GPlayer& b = m.pl[c.b];
        float ma = playerMass(a), mb = playerMass(b);
        // who drove into whom: velocity along the contact normal
        float va = a.vel.dot(c.n), vb = -b.vel.dot(c.n);
        GPlayer& hitter = va >= vb ? a : b;
        GPlayer& victim = va >= vb ? b : a;
        float mh = &hitter == &a ? ma : mb, mv = &hitter == &a ? mb : ma;
        Vec2 pushDir = &hitter == &a ? c.n : c.n * -1.0f;
        float sevV = c.closing * 1.6f * fsqrt(mh / mv);
        float sevH = c.closing * 0.9f * fsqrt(mv / mh);
        if (a.team == b.team) {
            if (sevV > 2.8f) startFall(m, victim, sevV * 0.8f, pushDir);
            continue;
        }
        GPlayer& off = a.team == m.poss ? a : b;
        GPlayer& def = a.team == m.poss ? b : a;
        int offId = (int)(&off - m.pl), defId = (int)(&def - m.pl);
        float callP = clampf((c.closing - 1.9f) / 2.2f, 0.0f, 0.95f);
        bool call = rndf(m) < callP;
        Vec3 hp = hoopPos(m, off.team);
        float defToHoop = (def.pos - Vec2(hp.x, hp.z)).len();
        bool defSet = def.speedNow < 1.0f && !isAirborne(def) && def.beatenT <= 0 && defToHoop > court::RESTRICTED_R + 0.1f;
        Vec2 offDir = off.vel.len2() > 0.1f ? off.vel.norm() : dirOf(off.facing);
        bool defInPath = (def.pos - off.pos).norm().dot(offDir) > 0.5f;
        bool defIntoOff = def.vel.dot((off.pos - def.pos).norm()) > 1.4f;
        if (off.hasBall || (m.ball.mode == BM_SHOT && m.ball.shooter == offId && isAirborne(off))) {
            bool shooting = inShootingMotion(m, off);
            if (shooting) {
                // contact on a shooter: charge only if the defender was set before the takeoff
                bool takeoffCharge = defSet && defInPath && !defIntoOff && off.state == PS_DRIVE_FINISH && off.an.t < off.jt0 + 0.05f && off.speedNow > 2.5f;
                if (takeoffCharge && call) {
                    callFoul(m, offId, defId, FK_CHARGE, sevV);
                    startFall(m, def, sevV, offDir);
                } else if (call || defIntoOff) {
                    callFoul(m, defId, offId, FK_SHOOTING, sevV);
                    if (sevV > 3.0f && !roster::isLebon(off.info)) off.an.playUpper(CLIP_HIT_REACT, false, 0.05f);
                }
                continue;
            }
            if (defSet && defInPath && off.speedNow > 2.5f) {
                // offensive foul: running over a set defender
                if (call) callFoul(m, offId, defId, FK_CHARGE, sevV);
                startFall(m, def, sevV * 1.15f, offDir);
                startFall(m, off, sevH, offDir * -1.0f);
                continue;
            }
            if (defIntoOff) {
                if (call) callFoul(m, defId, offId, FK_BLOCKING, sevV);
                startFall(m, off, sevV, (off.pos - def.pos).norm());
                continue;
            }
            // incidental contact: play on
            startFall(m, victim, sevV * 0.7f, pushDir);
            continue;
        }
        // off the ball: pushing (rebounds, cuts)
        bool fromBehind = pushDir.dot(dirOf(victim.facing)) > 0.6f;
        float pushP = clampf((c.closing - 3.3f) / 2.4f, 0.0f, 0.85f);
        bool drove = hitter.vel.dot(pushDir) > 2.0f;   // the hitter moved into him, not a mutual bump
        if (drove && (isAirborne(victim) || (fromBehind && victim.state == PS_REBOUND)) && rndf(m) < pushP) {
            int fid = (int)(&hitter - m.pl), vid = (int)(&victim - m.pl);
            callFoul(m, fid, vid, FK_PUSH, sevV);
            startFall(m, victim, sevV, pushDir);
            continue;
        }
        startFall(m, victim, sevV * 0.7f, pushDir);
    }
    m.ncontacts = 0;
}

void stealContact(Match& m, GPlayer& thief) {
    GPlayer* h = ballHandler(m);
    if (!h || h->team == thief.team || m.phase != PH_LIVE) { thief.beatenT = 0.25f; return; }
    Ball& b = m.ball;
    Vec3 hand = handPos(thief, thief.an.mirror);
    float dBall = (hand - b.ph.pos).len();
    Vec2 toBody = h->pos - hand.xz();
    float dBody = toBody.len();
    float reach = 0.36f + thief.info->attr[roster::A_STEAL] * 0.002f;
    bool shooting = inShootingMotion(m, *h);
    if (dBall < reach && !roster::isLebon(h->info)) {
        float chance = 0.30f + thief.info->attr[roster::A_STEAL] * 0.005f - h->info->attr[roster::A_HANDLE] * 0.0032f;
        if (b.mode == BM_DRIBBLE && b.ph.pos.y < 0.7f) chance += 0.12f;      // low in the dribble
        if (h->an.clip == CLIP_DRIBBLE_PROTECT) chance -= 0.18f;
        if (b.mode == BM_HELD) chance *= 0.55f;
        if (shooting) chance *= 0.5f;
        if (m.cfg.humanTeam >= 0 && thief.team != m.cfg.humanTeam) {
            static const float D[3] = {0.65f, 1.0f, 1.2f};
            chance *= D[m.cfg.difficulty];
        }
        if (rndf(m) < chance) {
            Vec2 dir = (thief.pos - h->pos).norm();
            Vec2 side(dir.z, -dir.x);
            float s = (rndf(m) - 0.5f) * 1.6f;
            Vec3 v(dir.x * 2.6f + side.x * s, 0.8f + rndf(m) * 1.2f, dir.z * 2.6f + side.z * s);
            ++thief.box.stl;
            ++h->box.tov;
            if (shooting) { ++h->box.fga; }
            makeLoose(m, v);
            b.lastTouch = (int8_t)(&thief - m.pl);
            b.lastTeam = (int8_t)thief.team;
            b.reboundable = false;
            m.frontcourt = false;
            notify(m, N_STEAL);
            stadium::crowdReact(stadium::R_DEFENSE, thief.team);
            return;
        }
    }
    // the hand came down on the body / arm instead: reach-in
    if (dBody < BODY_R * h->scale + 0.04f || (dBall < reach + 0.05f && shooting)) {
        float callP = shooting ? 0.75f : 0.55f;
        if (rndf(m) < callP) {
            callFoul(m, (int)(&thief - m.pl), (int)(h - m.pl), shooting ? FK_SHOOTING : FK_REACH, 2.0f);
            return;
        }
        h->an.playUpper(CLIP_HIT_REACT, false, 0.05f);
        return;
    }
    // whiff: off balance for a moment
    thief.beatenT = 0.45f;
}

void foulGrabContact(Match& m, GPlayer& p) {
    if (m.phase != PH_LIVE || p.actionTarget < 0) return;
    GPlayer& t = m.pl[p.actionTarget];
    if (t.team == p.team || !t.onCourt) return;
    float d = (t.pos - p.pos).len();
    if (d > 1.2f) return;      // grabbed air
    // deliberate fouls are obvious: the referee calls ~93% of them
    if (rndf(m) < 0.93f) {
        callFoul(m, (int)(&p - m.pl), p.actionTarget, inShootingMotion(m, t) ? FK_SHOOTING : FK_INTENTIONAL, 2.5f);
    } else {
        t.an.playUpper(CLIP_HIT_REACT, false, 0.05f);
    }
}

void blockOrGoaltend(Match& m, GPlayer& blocker, const Vec3& hand) {
    if (m.phase != PH_LIVE || blocker.contactThisAction) return;
    Ball& b = m.ball;
    int shooter = b.shooter;
    if (b.mode == BM_SHOT && shooter >= 0 && teamOf(shooter) != blocker.team) {
        if (roster::isLebon(m.pl[shooter].info)) return;    // LEBON is unblockable
        float d = (hand - b.ph.pos).len();
        if (d > court::BALL_R + 0.22f) return;
        Vec3 rim = court::basketPos(b.shotHoop);
        float hd = (b.ph.pos.xz() - Vec2(rim.x, rim.z)).len();
        if (b.ph.vel.y < 0 && b.ph.pos.y > court::RIM_H && hd < 1.4f) {
            // touching a descending shot above the rim: goaltending, the basket counts
            blocker.contactThisAction = true;
            int team = teamOfHoop(m, b.shotHoop);
            int pts = b.shotPts == 3 ? 3 : 2;
            addPoints(m, team, pts);
            creditFG(m, shooter, pts, pts == 3);
            if (b.shotAssister >= 0) ++m.pl[b.shotAssister].box.ast;
            blowWhistle(m, WH_GOALTEND, "GOALTENDING");
            notify(m, N_GOALTEND);
            refSignal(m, CLIP_REF_GOALTEND, blocker.pos);
            b.ph.vel = Vec3((rim.x - b.ph.pos.x) * 0.5f, -1.5f, -b.ph.vel.z * 0.3f);
            b.mode = BM_DEAD;
            m.afterScore = true;
            m.restart = RS_INBOUND;
            m.restartTeam = 1 - team;
            m.restartSpot = Vec2(court::hoopSign(b.shotHoop) * (court::HALF_LEN + 0.45f), 1.6f);
            m.restartBaseline = true;
            return;
        }
        if (b.flightT > 0.9f && b.ph.vel.y < 0) return;        // too late to reach it legally
        float chance = 0.55f + blocker.info->attr[roster::A_BLOCK] * 0.0042f - (b.shotGreen ? 0.08f : 0.0f);
        blocker.contactThisAction = true;
        if (rndf(m) > chance) return;      // fingertips missed it
        Vec2 away = (b.ph.pos.xz() - blocker.pos).norm();
        Vec3 v(away.x * 4.2f + (rndf(m) - 0.5f) * 2.5f, 1.0f + rndf(m) * 2.5f, away.z * 4.2f + (rndf(m) - 0.5f) * 2.5f);
        b.ph.vel = v;
        b.ph.spin = Vec3(rndf(m) * 20 - 10, rndf(m) * 20 - 10, rndf(m) * 20 - 10);
        b.mode = BM_LOOSE;
        b.shotBlocked = true;
        b.reboundable = true;
        b.looseT = 0;
        b.lastTouch = (int8_t)(&blocker - m.pl);
        b.lastTeam = (int8_t)blocker.team;
        ++blocker.box.blk;
        notify(m, N_BLOCK);
        stadium::crowdReact(stadium::R_DEFENSE, blocker.team);
        if (m.replays) { m.replayPending = true; m.replaySubject = (int8_t)(&blocker - m.pl); }
        return;
    }
    // block at the release: ball still in the shooter's hands
    if ((b.mode == BM_HELD) && b.holder >= 0) {
        GPlayer& s = m.pl[b.holder];
        if (s.team == blocker.team || !inShootingMotion(m, s) || s.state == PS_FT) return;
        if (roster::isLebon(s.info)) return;
        float d = (hand - b.ph.pos).len();
        if (d > court::BALL_R + 0.20f) return;
        blocker.contactThisAction = true;
        float chance = (0.45f + blocker.info->attr[roster::A_BLOCK] * 0.004f) * (s.state == PS_DRIVE_FINISH && (s.sub == SH_DUNK || s.sub == SH_STANDING_DUNK) ? 0.55f : 1.0f);
        if (rndf(m) > chance) return;
        Vec2 away = (b.ph.pos.xz() - blocker.pos).norm();
        ++s.box.fga;
        if (isThreeAt(m, s)) ++s.box.tpa;
        s.released = true;
        m.meter.active = false;
        makeLoose(m, Vec3(away.x * 3.5f, 0.5f + rndf(m) * 2.0f, away.z * 3.5f));
        b.shotBlocked = true;
        b.reboundable = true;
        b.shooter = (int8_t)(&s - m.pl);
        b.lastTouch = (int8_t)(&blocker - m.pl);
        b.lastTeam = (int8_t)blocker.team;
        ++blocker.box.blk;
        notify(m, N_BLOCK);
        stadium::crowdReact(stadium::R_DEFENSE, blocker.team);
    }
}

// ------------------------------------------------------------------ live-ball rules
void updateRules(Match& m) {
    Ball& b = m.ball;
    // a defensive touch resets the backcourt status
    if (b.holder < 0 && b.lastTeam >= 0 && b.lastTeam != m.poss) m.frontcourt = false;
    // shot clock
    if (m.shotClockOn && m.shotClock <= 0) {
        m.shotClock = 0;
        if (b.mode == BM_SHOT && !b.shotTouchedRim) b.shotClockViolationPending = true;
        else if (b.mode != BM_SHOT && !(b.mode == BM_LOOSE && b.reboundable && m.lastRimTouchTeam >= 0)) {
            callViolation(m, WH_SHOT_CLOCK, m.poss, b.ph.pos.xz());
            return;
        }
    }
    GPlayer* h = ballHandler(m);
    if (h) {
        // out of bounds with the ball
        if (fabs_(h->pos.x) > court::HALF_LEN + 0.02f || fabs_(h->pos.z) > court::HALF_WID + 0.02f) {
            if (!isAirborne(*h)) { checkOutOfBounds(m); return; }
        }
        // traveling: more than a gather's worth of steps after picking up the dribble
        if (h->dribbleUsed && (h->state == PS_HOLD || h->state == PS_FREE) && h->travelDist > 1.3f) {
            callViolation(m, WH_TRAVEL, h->team, h->pos);
            return;
        }
        // backcourt
        bool front = m.attack[h->team] == 1 ? h->pos.x > 0.05f : h->pos.x < -0.05f;
        bool back = m.attack[h->team] == 1 ? h->pos.x < -0.05f : h->pos.x > 0.05f;
        if (h->team == m.poss) {
            if (front && b.mode != BM_PASS) m.frontcourt = true;
            else if (back && m.frontcourt) { callViolation(m, WH_BACKCOURT, h->team, h->pos); return; }
        }
    }
    // three seconds
    if (m.frontcourt && b.mode != BM_SHOT && !(b.mode == BM_LOOSE && b.reboundable)) {
        int hoop = m.attack[m.poss];
        for (int i = 0; i < 5; ++i) {
            GPlayer* p = onCourt(m, m.poss, i);
            if (court::inPaint(p->pos.x, p->pos.z, hoop)) {
                // a knocked-down player is given time to get up and leave
                if (p->state == PS_FALL || p->state == PS_GETUP || p->state == PS_STUMBLE) p->paintT = fmin_(p->paintT, 1.0f);
                else p->paintT += DT;
                if (p->paintT > 3.0f && p->state != PS_SHOOT && p->state != PS_DRIVE_FINISH && p->state != PS_ALLEYOOP) {
                    callViolation(m, WH_THREE_SECONDS, m.poss, p->pos);
                    return;
                }
            } else p->paintT = 0;
        }
    } else {
        for (int i = 0; i < 5; ++i) onCourt(m, m.poss, i)->paintT = 0;
    }
    // a loose ball nobody can reach for a long time: held ball, jump it up
    if (b.mode == BM_LOOSE && b.looseT > 7.0f) {
        blowWhistle(m, WH_JUMP, "JUMP BALL");
        notify(m, N_JUMPBALL);
        refSignal(m, CLIP_REF_JUMPBALL, b.ph.pos.xz());
        deadBall(m, b.ph.pos);
        m.restart = RS_JUMPBALL;
    }
}

// ------------------------------------------------------------------ inbounds
void setupInbound(Match& m, int team, const Vec2& spot, bool baseline) {
    Ball& b = m.ball;
    if (team != m.poss) newPossession(m, team, true);
    else m.frontcourt = m.frontcourt && !baseline;
    m.inboundTeam = team;
    m.inboundSpot = spot;
    m.restartBaseline = baseline;
    m.restart = RS_NONE;
    // inbounder: a big after a basket, otherwise a wing; never the point guard
    int pick = baseline ? 4 : 2;
    int best = m.lineup[team][pick];
    if (!baseline) {
        float bd = 1e9f;
        for (int i = 1; i < 5; ++i) {
            GPlayer* p = onCourt(m, team, i);
            float d = (p->pos - spot).len2();
            if (d < bd) { bd = d; best = m.lineup[team][i]; }
        }
    }
    m.inbounder = (int8_t)best;
    GPlayer& ib = m.pl[best];
    if (ib.state != PS_FREE && ib.state != PS_HOLD) setState(ib, PS_FREE);
    // walk-in distance: snap if far so restarts never drag on
    if ((ib.pos - spot).len() > 4.0f) placePlayer(ib, spot, facingOf(Vec2(0, 0) - spot));
    for (int i = 0; i < MAX_PLAYERS; ++i) m.pl[i].hasBall = false;
    b.holder = (int8_t)best;
    b.mode = BM_HELD;
    ib.hasBall = true;
    ib.dribbleUsed = true;      // an inbounder must pass
    ib.travelDist = 0;
    setState(ib, PS_HOLD);
    ib.an.playUpper(CLIP_INBOUND, false, 0.15f);
    b.lastTouch = (int8_t)best;
    b.lastTeam = (int8_t)team;
    b.reboundable = false;
    b.shotFouled = false;
    b.tryCounts = false;
    m.inboundT = 0;
    setPhase(m, PH_INBOUND);
    if (m.afterScore && !lastTwoMinutes(m) && m.clock > 0 && !m.practice) m.clockRun = true;
    m.clockStartsOnTouch = !m.clockRun;
    if (m.cfg.humanTeam == team) m.human = best;
    else humanAutoSwitch(m);
}

void updateInbound(Match& m) {
    m.inboundT += DT;
    if (m.inbounder < 0) { setPhase(m, PH_LIVE); return; }
    GPlayer& ib = m.pl[m.inbounder];
    aiDeadBallPositions(m);
    Ball& b = m.ball;
    if (ib.hasBall && b.holder == m.inbounder && (ib.pos - m.inboundSpot).len() > 0.3f && ib.state != PS_PASS) {
        // walk out to the spot (snap after a moment so restarts never stall)
        if (m.inboundT > 2.5f) placePlayer(ib, m.inboundSpot, ib.facing);
        else walkTo(ib, m.inboundSpot, 0.8f);
        return;
    }
    if (ib.hasBall && b.holder == m.inbounder) {
        Vec2 toCourt = Vec2(clampf(ib.pos.x, -court::HALF_LEN + 2, court::HALF_LEN - 2), clampf(ib.pos.z, -court::HALF_WID + 2, court::HALF_WID - 2)) - ib.pos;
        ib.facing = approachAngle(ib.facing, facingOf(toCourt), 6.0f * DT);
        ib.wantMove = Vec2();
        ib.vel = Vec2();
        if (ib.state == PS_PASS) return;
        bool humanInbounds = m.cfg.humanTeam == ib.team && m.human == m.inbounder;
        float wait = m.afterScore ? 0.8f : 1.3f;
        bool go = false;
        int target = -1;
        if (humanInbounds) {
            if (m.in.passPressed && m.inboundT > 0.35f) {
                go = true;
                // stick picks the receiver relative to the camera
                Vec2 cf = (m.camTarget - m.camEye).xz().norm();
                Vec2 cr(-cf.z, cf.x);
                Vec2 dir = cr * m.in.mx + cf * m.in.my;
                target = choosePassTarget(m, ib, dir, false);
            }
            if (m.inboundT > 5.0f) {
                callViolation(m, WH_OUT_OF_BOUNDS, ib.team, ib.pos);   // 5-second inbound
                notify(m, N_VIOLATION, "5 SECONDS");
                return;
            }
        } else if (m.inboundT > wait + (float)(m.inbounder % 3) * 0.15f) {
            go = true;
            target = choosePassTarget(m, ib, Vec2(), false);
        }
        if (go) {
            if (target < 0) {
                float bd = 1e9f;
                for (int i = 0; i < 5; ++i) {
                    int id = m.lineup[ib.team][i];
                    if (id == m.inbounder) continue;
                    float d = (m.pl[id].pos - ib.pos).len2();
                    if (d < bd) { bd = d; target = id; }
                }
            }
            startPass(m, ib, target, PT_INBOUND);
        }
        return;
    }
    if (b.mode == BM_PASS || b.holder != m.inbounder) {
        // the ball is in play once it leaves the inbounder's hands
        m.afterScore = false;
        m.inbounder = -1;
        setPhase(m, PH_LIVE);
        if (m.clockRun) m.clockStartsOnTouch = false;
        else m.clockStartsOnTouch = true;
        m.clockRun = m.clockRun && true;
    }
}

// ------------------------------------------------------------------ free throws
static void ftLineup(Match& m) {
    GPlayer& s = m.pl[m.ftShooter];
    int team = s.team;
    int hoop = m.attack[team];
    float sg = court::hoopSign(hoop);
    Vec3 hp = court::basketPos(hoop);
    placePlayer(s, Vec2(sg * (court::FT_LINE - 0.25f), 0), facingOf(Vec2(hp.x, hp.z) - Vec2(sg * court::FT_LINE, 0)));
    // lane spots: defense on the blocks, offense next, defense, then perimeter
    static const float LANE_D[3] = {2.05f, 3.0f, 3.95f};   // distance from the baseline
    int di = 0, oi = 0;
    for (int t = 0; t < 2; ++t) {
        bool def = t != team;
        for (int i = 0; i < 5; ++i) {
            GPlayer* p = onCourt(m, t, i);
            if (p == &s) continue;
            Vec2 spot;
            int k = def ? di++ : oi++;
            if (def && k < 4) {
                int slot = k < 2 ? 0 : 2;
                float side = (k & 1) ? 1.0f : -1.0f;
                spot = Vec2(sg * (court::HALF_LEN - LANE_D[slot]), side * (court::LANE_HALF + 0.42f));
            } else if (!def && k < 2) {
                float side = (k & 1) ? -1.0f : 1.0f;
                spot = Vec2(sg * (court::HALF_LEN - LANE_D[1]), side * (court::LANE_HALF + 0.42f));
            } else {
                float side = (k & 1) ? 1.0f : -1.0f;
                spot = Vec2(sg * (court::HALF_LEN - 8.6f), side * 3.2f * (def ? 0.7f : 1.0f));
            }
            p->ftSlot = (int8_t)k;
            placePlayer(*p, spot, facingOf(Vec2(hp.x, hp.z) - spot));
            if (p->state != PS_FREE) setState(*p, PS_FREE);
            p->aiSpot = spot;
        }
    }
}

static void ftGiveBall(Match& m) {
    GPlayer& s = m.pl[m.ftShooter];
    Ball& b = m.ball;
    for (int i = 0; i < MAX_PLAYERS; ++i) m.pl[i].hasBall = false;
    b.holder = (int8_t)m.ftShooter;
    b.mode = BM_HELD;
    s.hasBall = true;
    s.dribbleUsed = true;
    s.travelDist = 0;
    setState(s, PS_HOLD);
    s.an.play(CLIP_IDLE_BALL, 0.2f);
    b.lastTouch = (int8_t)m.ftShooter;
    b.lastTeam = (int8_t)s.team;
    b.shotFouled = false;
    b.tryCounts = false;
    b.reboundable = false;
    m.phaseT = 0;
    m.ftResolveT = 0;
}

void setupFreeThrows(Match& m, int shooter, int count, bool possAfter) {
    // a player who fouled out / was subbed: the shooter must be on the floor
    if (!m.pl[shooter].onCourt) shooter = m.lineup[teamOf(shooter)][0];
    m.ftShooter = shooter;
    m.ftTotal = count;
    m.ftDone = 0;
    m.ftMade = 0;
    m.ftAfterPossession = possAfter;
    m.ftViolation = false;
    m.ftLaneHuman = 0;
    int team = teamOf(shooter);
    if (team != m.poss) { m.poss = team; m.frontcourt = true; }
    ftLineup(m);
    ftGiveBall(m);
    setPhase(m, PH_FREETHROW);
    if (m.cfg.humanTeam == team) m.human = shooter;
    else humanAutoSwitch(m);
    m.humanShotKeyBlocked = m.in.shootDown;
}

void updateFreeThrows(Match& m) {
    Ball& b = m.ball;
    if (m.ftShooter < 0) { setPhase(m, PH_LIVE); return; }
    GPlayer& s = m.pl[m.ftShooter];
    bool last = m.ftDone + 1 >= m.ftTotal;
    // everybody else holds their lane spot
    for (int t = 0; t < 2; ++t)
        for (int i = 0; i < 5; ++i) {
            GPlayer* p = onCourt(m, t, i);
            if (p == &s) continue;
            bool released = s.released && s.state == PS_FT;
            if (!(last && released)) {
                walkTo(*p, p->aiSpot, 0.5f);
                Vec3 hp = hoopPos(m, s.team);
                if ((p->pos - p->aiSpot).len2() < 0.05f) faceToward(*p, Vec2(hp.x, hp.z), 6.0f * DT);
            }
        }
    if (s.hasBall && b.holder == m.ftShooter && s.state != PS_FT) {
        bool human = m.cfg.humanTeam == s.team && m.human == m.ftShooter;
        if (!m.in.shootDown) m.humanShotKeyBlocked = false;
        bool go = human ? ((m.in.shootPressed || (m.in.shootDown && !m.humanShotKeyBlocked)) && m.phaseT > 0.5f) : m.phaseT > 1.4f;
        if (human && m.phaseT > 10.0f) go = true;
        if (go) startFreeThrow(m, s, human && m.phaseT <= 10.0f);
        return;
    }
    if (s.state == PS_FT && !s.released) return;
    // ball in the air (or dropped through the net)
    if (b.mode == BM_SHOT) {
        if (b.flightT > 4.0f) b.mode = BM_DEAD;
        else return;
    }
    if (b.mode == BM_LOOSE && last) return;   // the live-ball code takes over (rim touched)
    // resolved: made (BM_DEAD from onBasket) or missed (loose but not last)
    if (b.mode == BM_DEAD || b.mode == BM_LOOSE) {
        m.ftResolveT += DT;
        if (m.ftResolveT < 0.9f) return;
        ++m.ftDone;
        if (m.ftDone < m.ftTotal) {
            ftGiveBall(m);
            return;
        }
        // made last free throw
        int team = s.team;
        int hoop = m.attack[team];
        m.ftShooter = -1;
        if (m.ftAfterPossession) {
            setupInbound(m, team, sidelineSpot(m, Vec2(0, court::HALF_WID)), false);
        } else {
            m.afterScore = true;
            setupInbound(m, 1 - team, Vec2(court::hoopSign(hoop) * (court::HALF_LEN + 0.45f), 1.6f), true);
            m.afterScore = false;
            m.clockStartsOnTouch = true;
            stopClock(m);
        }
    }
}

// ------------------------------------------------------------------ jump ball
void startJumpBall(Match& m) {
    setPhase(m, PH_JUMPBALL);
    m.tipped = false;
    m.tipJumped[0] = m.tipJumped[1] = false;
    m.jumpBallTipTo = -1;
    for (int t = 0; t < 2; ++t) {
        // the tallest player on the floor jumps
        int best = m.lineup[t][4]; float bh = -1;
        for (int i = 0; i < 5; ++i) {
            GPlayer* p = onCourt(m, t, i);
            float h = p->scale * 100.0f + p->info->attr[roster::A_JUMP] * 0.1f;
            if (h > bh) { bh = h; best = m.lineup[t][i]; }
        }
        m.jumper[t] = (int8_t)best;
        GPlayer& j = m.pl[best];
        // each jumper stands on the half of the basket he defends
        float s = m.attack[t] == 1 ? -1.0f : 1.0f;
        setState(j, PS_JUMPBALL);
        placePlayer(j, Vec2(s * 0.42f, 0), s > 0 ? -PI * 0.5f : PI * 0.5f);
        j.an.play(CLIP_DEF_STANCE, 0.2f);
    }
    for (int i = 0; i < MAX_PLAYERS; ++i) m.pl[i].hasBall = false;
    m.ball.holder = -1;
    m.ball.mode = BM_TOSS;
    m.ball.ph.pos = Vec3(0, 1.3f, 0.6f);
    m.ball.ph.vel = Vec3();
    m.ball.ph.spin = Vec3();
    m.ball.tracker.reset();
    m.ball.reboundable = false;
    m.ball.shooter = -1;
    Referee& r = m.refs[0];
    r.pos = Vec2(0, 0.75f);
    r.target = r.pos;
    r.facing = PI;
    r.an.play(CLIP_IDLE, 0.1f);
    r.signalClip = -1;
    stopClock(m);
    notify(m, N_JUMPBALL);
    aiDeadBallPositions(m);
}

static void tipBall(Match& m, int team) {
    GPlayer& j = m.pl[m.jumper[team]];
    // tap it back to a teammate behind the jumper
    int to = -1; float bd = 1e9f;
    float s = m.attack[team] == 1 ? -1.0f : 1.0f;   // own (defensive) side
    for (int i = 0; i < 5; ++i) {
        int id = m.lineup[team][i];
        if (id == m.jumper[team]) continue;
        GPlayer& p = m.pl[id];
        float d = (p.pos - j.pos).len2() + (p.pos.x * s < 0 ? 30.0f : 0.0f);
        if (d < bd) { bd = d; to = id; }
    }
    Vec3 v;
    if (to >= 0) {
        Vec2 d = m.pl[to].pos - m.ball.ph.pos.xz();
        float D = d.len();
        float T = clampf(D / 5.0f, 0.4f, 1.0f);
        v = Vec3(d.x / T, (1.0f - m.ball.ph.pos.y + 0.5f * phys::GRAVITY * T * T) / T, d.z / T);
    } else v = Vec3(s * -3.0f, 1.0f, 0);
    m.ball.ph.vel = v;
    m.ball.mode = BM_LOOSE;
    m.ball.looseT = 0;
    m.ball.lastTouch = m.jumper[team];
    m.ball.lastTeam = (int8_t)team;
    m.ball.passer = -1;
    m.tipped = true;
    if (m.tipWinner < 0) { m.tipWinner = (int8_t)team; m.arrow = 1 - team; }
    m.poss = team;
    m.frontcourt = false;
    resetShotClock(m, 24);
    setPhase(m, PH_LIVE);
    startClock(m);
    m.jumpBallTipTo = (int8_t)to;
}

void updateJumpBall(Match& m) {
    Referee& r = m.refs[0];
    Ball& b = m.ball;
    aiDeadBallPositions(m);
    if (b.mode == BM_TOSS && b.ph.vel.len2() < 0.01f && b.ph.pos.y < 2.0f) {
        // the referee holds the ball, then tosses it
        b.ph.pos = Vec3(r.pos.x, 1.3f, r.pos.z - 0.25f);
        b.ph.vel = Vec3();
        if (m.phaseT > 1.2f && r.an.clip != CLIP_REF_TOSS) { r.an.play(CLIP_REF_TOSS, 0.1f); r.signalClip = CLIP_REF_TOSS; }
        if (r.an.clip == CLIP_REF_TOSS && r.an.t >= 0.4f) {
            b.ph.pos = Vec3(0, 2.1f, 0.05f);
            b.ph.vel = Vec3(0, 6.1f, -0.08f);
            m.phaseT = 0;
            m.phaseT = 0.0001f;
        }
        return;
    }
    // ball in the air: jumpers time their leap
    float tossT = m.phaseT;
    for (int t = 0; t < 2; ++t) {
        GPlayer& j = m.pl[m.jumper[t]];
        if (m.tipJumped[t]) continue;
        bool human = m.cfg.humanTeam == t && m.human == m.jumper[t];
        float when;
        if (human) when = m.in.shootPressed ? tossT : 1.15f;
        else {
            static const float ERR[3] = {0.16f, 0.09f, 0.05f};
            float e = (m.cfg.humanTeam >= 0 && t != m.cfg.humanTeam) ? ERR[m.cfg.difficulty] : 0.09f;
            when = 0.48f + ((float)((m.frame * 7 + t * 13) % 17) / 17.0f - 0.5f) * 2.0f * e - j.info->attr[roster::A_JUMP] * 0.0006f;
        }
        if (tossT >= when) {
            m.tipJumped[t] = true;
            j.an.play(CLIP_JUMPBALL, 0.05f, false, 1.0f);
            j.jumpH = jumpVelocity(j, 1.0f); j.jt0 = 0.30f; j.jta = 0.45f; j.jt1 = 0.88f;
            j.state = PS_JUMPBALL; j.st = 0;
        }
    }
    if (!m.tipped && b.ph.vel.y < 1.0f) {
        // who gets a hand on it first (both hands' height, reach, timing)
        int winner = -1; float best = 0.55f;
        for (int t = 0; t < 2; ++t) {
            GPlayer& j = m.pl[m.jumper[t]];
            if (!m.tipJumped[t]) continue;
            Vec3 hl = handPos(j, true), hr = handPos(j, false);
            float d = fmin_((hl - b.ph.pos).len(), (hr - b.ph.pos).len());
            if (d < best) { best = d; winner = t; }
        }
        if (winner >= 0) { tipBall(m, winner); return; }
    }
    if (!m.tipped && b.ph.pos.y < 1.7f && b.ph.vel.y < 0) {
        // nobody touched it: re-toss
        b.ph.pos = Vec3(r.pos.x, 1.3f, r.pos.z - 0.25f);
        b.ph.vel = Vec3();
        r.an.play(CLIP_IDLE, 0.1f);
        m.phaseT = 0.6f;
        m.tipJumped[0] = m.tipJumped[1] = false;
        for (int t = 0; t < 2; ++t) {
            GPlayer& j = m.pl[m.jumper[t]];
            j.jumpH = 0; j.y = 0;
            setState(j, PS_JUMPBALL);
            j.an.play(CLIP_DEF_STANCE, 0.2f);
        }
    }
}

// ------------------------------------------------------------------ whistle phase
void updateWhistle(Match& m) {
    aiDeadBallPositions(m);
    Ball& b = m.ball;
    // a fouled shot still in the air decides between an and-one and 2/3 shots
    if (m.restart == RS_FREETHROWS && m.restartCount < 0) {
        GPlayer& s = m.pl[m.restartShooter];
        bool shotPending = (s.hasBall && inShootingMotion(m, s)) || b.mode == BM_SHOT;
        if (shotPending && m.phaseT < 4.0f) return;
        m.restartCount = b.shotPts == 3 ? 3 : 2;
        b.shotFouled = false;
        b.tryCounts = false;
    }
    // a defensive foul away from the ball: let the try come down first
    if (b.tryCounts) {
        if (b.mode == BM_SHOT && m.phaseT < 4.0f) return;
        b.tryCounts = false;
    }
    float hold = m.whistle == WH_NONE ? 1.1f : 1.7f;
    if (m.phaseT < hold) return;
    if (m.replayPending && m.replays && m.replay && (m.replayForce || m.time - m.lastReplayT > 40.0f)) {
        m.replayPending = false;
        m.replayForce = false;
        m.lastReplayT = m.time;
        replayBegin(m, m.replaySubject);
        return;
    }
    m.replayPending = false;
    m.replayForce = false;
    applyQueuedSubs(m);
    autoSubs(m, false);
    applyQueuedSubs(m);
    for (int i = 0; i < MAX_PLAYERS; ++i) {
        GPlayer& p = m.pl[i];
        if (p.onCourt && (p.state == PS_REACT || p.state == PS_STUMBLE) ) setState(p, PS_FREE);
    }
    int r = m.restart;
    m.restart = RS_NONE;
    m.whistle = WH_NONE;
    switch (r) {
    case RS_FREETHROWS: setupFreeThrows(m, m.restartShooter, m.restartCount > 0 ? m.restartCount : 2, m.restartPossAfter); break;
    case RS_JUMPBALL: startJumpBall(m); break;
    case RS_PERIOD_END: endOfPeriod(m); break;
    case RS_INBOUND:
    default:
        setupInbound(m, m.restartTeam, m.restartSpot, m.restartBaseline);
        break;
    }
}

} // namespace game
