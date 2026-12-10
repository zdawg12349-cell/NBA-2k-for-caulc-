// RetroHoops45 - match lifecycle, phases, clocks, possessions, substitutions
#include "match_internal.h"
#include "../entities/stadium.h"
#include "../entities/hoop.h"
#include <string.h>
#include <stdio.h>
#include <new>

using namespace m3d;

namespace game {

// ------------------------------------------------------------------ helpers
int playerId(int team, int slot) { return team * MAX_ROSTER + slot; }
int teamOf(int id) { return id / MAX_ROSTER; }

uint32_t rnd(Match& m) {
    m.rng ^= m.rng << 13; m.rng ^= m.rng >> 17; m.rng ^= m.rng << 5;
    return m.rng;
}
float rndf(Match& m) { return (float)(rnd(m) & 0xFFFFFF) / 16777216.0f; }

Vec3 hoopPos(const Match& m, int team) { return court::basketPos(m.attack[team]); }

float distToOwnTarget(const Match& m, const GPlayer& p) {
    Vec3 h = hoopPos(m, p.team);
    float dx = p.pos.x - h.x, dz = p.pos.z - h.z;
    return fsqrt(dx * dx + dz * dz);
}

bool isOffense(const Match& m, const GPlayer& p) { return p.team == m.poss; }

GPlayer* ballHandler(Match& m) {
    if (m.ball.holder < 0) return 0;
    return &m.pl[m.ball.holder];
}

const char* playerName(const GPlayer& p) {
    static char buf[4][20];
    static int k = 0;
    if (!p.info) return "";
    char* b = buf[k = (k + 1) & 3];
    if (!p.info->first[0]) snprintf(b, 20, "%s", p.info->last);
    else snprintf(b, 20, "%c. %s", p.info->first[0], p.info->last);
    return b;
}

bool isHuman(const Match& m, const GPlayer& p) { return m.human >= 0 && &m.pl[m.human] == &p; }
bool humanTeamIs(const Match& m, int team) { return m.cfg.humanTeam == team; }

int onCourtIndex(const Match& m, int id) {
    int t = teamOf(id);
    for (int i = 0; i < 5; ++i) if (m.lineup[t][i] == id) return i;
    return -1;
}

GPlayer* onCourt(Match& m, int team, int i) { return &m.pl[m.lineup[team][i]]; }

bool isDeadBall(const Match& m) { return m.phase != PH_LIVE && m.phase != PH_JUMPBALL; }

static const char* const WHISTLES[] = {
    "", "FOUL", "SHOOTING FOUL", "OFFENSIVE FOUL", "INTENTIONAL FOUL", "OUT OF BOUNDS", "TRAVELING",
    "DOUBLE DRIBBLE", "BACKCOURT", "3 SECONDS", "SHOT CLOCK", "GOALTENDING", "BASKET INTERFERENCE",
    "LANE VIOLATION", "ILLEGAL BASKET", "TIMEOUT", "JUMP BALL"};
const char* whistleName(int w) { return (w >= 0 && w <= WH_JUMP) ? WHISTLES[w] : ""; }

static const char* const FOULS[] = {"REACH-IN", "BLOCKING", "SHOOTING", "CHARGE", "PUSHING", "INTENTIONAL", "ILLEGAL SCREEN"};
const char* foulName(int k) { return (k >= 0 && k <= FK_ILLEGAL_SCREEN) ? FOULS[k] : "FOUL"; }

static const char* const SHOTS[NUM_SHOT_TYPES] = {
    "JUMPER", "MOVING JUMPER", "PULL-UP", "STEP-BACK", "FADEAWAY", "THREE", "MID-RANGE", "CLOSE SHOT",
    "LAYUP", "REVERSE LAYUP", "DUNK", "STANDING DUNK", "FREE THROW", "ALLEY-OOP", "TIP-IN"};
const char* shotTypeName(int t) { return (t >= 0 && t < NUM_SHOT_TYPES) ? SHOTS[t] : ""; }

void notify(Match& m, int type, const char* text) {
    static const char* const DEF[] = {
        "", "GREEN RELEASE", "PERFECT", "THREE!", "DUNK!", "BLOCK!", "STEAL!", "REBOUND", "FOUL", "AND ONE!",
        "TURNOVER", "GOOD", "EARLY", "LATE", "VIOLATION", "SHOT CLOCK", "GAME WINNER!", "BUZZER BEATER!",
        "OUT OF BOUNDS", "TIMEOUT", "SUBSTITUTION", "FOULED OUT", "BONUS", "JUMP BALL", "OVERTIME", "FINAL",
        "GOALTENDING", "ALLEY-OOP!", "HALFTIME", "END OF QUARTER", ""};
    // shift older notes down, newest on top
    for (int i = MAX_NOTES - 1; i > 0; --i) m.notes[i] = m.notes[i - 1];
    Notification& n = m.notes[0];
    n.type = (uint8_t)type;
    n.t = 0;
    const char* s = text ? text : (type < (int)(sizeof(DEF) / sizeof(DEF[0])) ? DEF[type] : "");
    strncpy(n.text, s, sizeof(n.text) - 1);
    n.text[sizeof(n.text) - 1] = 0;
}

void updateNotes(Match& m, float dt) {
    for (int i = 0; i < MAX_NOTES; ++i) {
        if (m.notes[i].type == N_NONE) continue;
        m.notes[i].t += dt;
        if (m.notes[i].t > 2.2f) m.notes[i].type = N_NONE;
    }
    if (m.meter.showT > 0) m.meter.showT -= dt;
}

// ------------------------------------------------------------------ setup
static void setupPlayer(Match& m, GPlayer& p, const roster::Player* info, int team, int slot) {
    p.info = info;
    p.team = (uint8_t)team;
    p.slot = (uint8_t)slot;
    p.active = true;
    p.onCourt = false;
    p.scale = (150.0f + (float)info->height) / 200.0f;
    p.energy = 100;
    p.state = PS_BENCH;
    p.an.reset(CLIP_IDLE);
    // small per-player animation personality
    uint32_t h = (uint32_t)(info->number * 2654435761u) ^ (uint32_t)(info->last[0] * 40503u) ^ (uint32_t)slot;
    p.an.lean = ((float)((h >> 4) & 15) - 7.5f) * 0.006f;
    p.an.armSwing = 0.9f + (float)((h >> 9) & 15) * 0.014f;
    p.an.headTilt = ((float)((h >> 14) & 15) - 7.5f) * 0.008f;
    p.aiReact = (float)((h >> 20) & 31) * 0.01f;
}

int buildRoster(Match& m, int team, int leagueTeam) {
    const roster::Player* L = m.cfg.league;
    int n = 0;
    for (int s = 0; s < roster::PER_TEAM; ++s) {
        int slot = m.cfg.useOrder ? (m.cfg.order[team][s] % roster::PER_TEAM) : s;
        GPlayer& p = m.pl[playerId(team, n)];
        setupPlayer(m, p, &L[roster::index(leagueTeam, slot)], team, n);
        if (m.cfg.useOrder) p.energy = (float)(m.cfg.energy[team][s] > 100 ? 100 : (m.cfg.energy[team][s] < 20 ? 20 : m.cfg.energy[team][s]));
        ++n;
    }
    for (int i = 0; i < 5; ++i) m.lineup[team][i] = (int8_t)playerId(team, i);
    if (m.cfg.allowLebon && m.cfg.mode == MODE_QUICK && leagueTeam == teams::CAKERS) {
        // LEBON joins the Quick Play Cakers and starts at small forward
        setupPlayer(m, m.pl[playerId(team, n)], &roster::lebon(), team, n);
        m.lineup[team][roster::SF] = (int8_t)playerId(team, n);
        ++n;
    }
    for (int i = n; i < MAX_ROSTER; ++i) m.pl[playerId(team, i)].active = false;
    m.rosterN[team] = n;
    for (int i = 0; i < 5; ++i) { m.pl[m.lineup[team][i]].onCourt = true; m.pl[m.lineup[team][i]].started = true; }
    return n;
}

bool init(Match& m, const Config& cfg) {
    Replay* keepReplay = m.replay;
    m.~Match();
    new (&m) Match();
    m.replay = keepReplay ? keepReplay : replayCreate();
    m.cfg = cfg;
    m.rng = cfg.seed ? cfg.seed : 0x1234567u;
    memset(m.qscore, 0, sizeof(m.qscore));
    memset(m.subQ, 0, sizeof(m.subQ));
    if (!cfg.league) return false;
    buildRoster(m, 0, cfg.home);
    buildRoster(m, 1, cfg.away);
    m.practice = cfg.mode == MODE_PRACTICE;
    // presentation resources: everything per game lives in the renderer arena
    gfx::arenaReset(0);
    if (!stadium::build(cfg.home, cfg.away, cfg.quality)) return false;
    hoop::build(cfg.home);
    ballmodel::build();
    buildMatchMeshes(m);
    net::init(m.nets[0], court::basketPos(0));
    net::init(m.nets[1], court::basketPos(1));
    m.ball.orient = Mat34::identity();
    m.quarter = 1;
    m.clock = cfg.quarterSec;
    m.shotClock = 24;
    m.attack[0] = 1; m.attack[1] = 0;
    m.timeouts[0] = m.timeouts[1] = 7;
    m.human = -1;
    if (cfg.humanTeam >= 0) m.human = m.lineup[cfg.humanTeam][0];
    // starters walk out to the jump ball circle
    for (int t = 0; t < 2; ++t)
        for (int i = 0; i < m.rosterN[t]; ++i) {
            GPlayer& p = m.pl[playerId(t, i)];
            float s = t == 0 ? -1.0f : 1.0f;
            if (p.onCourt) {
                placePlayer(p, Vec2(s * (2.0f + (float)i * 1.2f), (float)(i - 2) * 1.6f), t == 0 ? PI * 0.5f : -PI * 0.5f);
                p.state = PS_FREE;
                p.an.reset(CLIP_IDLE);
            } else {
                placePlayer(p, Vec2(s * (4.4f + (float)i * 0.75f), -9.6f), 0);
                p.state = PS_BENCH;
                p.an.reset(CLIP_SIT);
            }
        }
    for (int r = 0; r < NUM_REFS; ++r) {
        m.refs[r].pos = Vec2(-4.0f + 4.0f * (float)r, r == 1 ? -7.9f : 7.9f);
        m.refs[r].target = m.refs[r].pos;
        m.refs[r].facing = r == 1 ? 0 : PI;
        m.refs[r].an.reset(CLIP_IDLE);
    }
    recomputeMarks(m);
    if (m.practice) {
        // practice: one team on the floor, ball in hand at the top of the key
        for (int i = 0; i < 5; ++i) {
            GPlayer* d = onCourt(m, 1, i);
            d->onCourt = false; d->active = false;
        }
        m.clock = 9999;
        m.poss = cfg.humanTeam >= 0 ? cfg.humanTeam : 0;
        setPhase(m, PH_LIVE);
        GPlayer& pg = *onCourt(m, m.poss, 0);
        Vec3 h = hoopPos(m, m.poss);
        placePlayer(pg, Vec2(h.x - court::hoopSign(m.attack[m.poss]) * 7.5f, 0), m.attack[m.poss] ? PI * 0.5f : -PI * 0.5f);
        giveBall(m, pg, false);
        m.clockRun = false;
        m.shotClockOn = false;
    } else {
        setPhase(m, PH_INTRO);
    }
    m.camInit = false;
    return true;
}

void releaseResources(Match& m) { stadium::release(); (void)m; }

// ------------------------------------------------------------------ phases
void setPhase(Match& m, int ph) {
    m.phase = (uint8_t)ph;
    m.phaseT = 0;
    m.stallT = 0;
    // after a made basket the game clock keeps running through the inbound
    // (except in the last two minutes, handled by the rules)
    bool keep = m.afterScore && (ph == PH_WHISTLE || ph == PH_INBOUND);
    if (ph != PH_LIVE && ph != PH_JUMPBALL && !keep) stopClock(m);
}

void startClock(Match& m) {
    if (m.practice) return;
    m.clockRun = true;
}
void stopClock(Match& m) { m.clockRun = false; }

void resetShotClock(Match& m, float secs) {
    m.shotClock = secs;
    // the shot clock is switched off when less game time than shot time remains
    m.shotClockOn = !m.practice && m.clock > secs;
}

void newPossession(Match& m, int team, bool resetShot) {
    m.poss = team;
    m.frontcourt = false;
    if (resetShot) resetShotClock(m, 24);
    for (int i = 0; i < MAX_PLAYERS; ++i) { m.pl[i].paintT = 0; }
    humanAutoSwitch(m);
}

void humanAutoSwitch(Match& m) {
    if (m.cfg.humanTeam < 0) return;
    int t = m.cfg.humanTeam;
    GPlayer* bh = ballHandler(m);
    if (bh && bh->team == t && bh->onCourt) { m.human = m.ball.holder; return; }
    if (m.human >= 0 && m.pl[m.human].onCourt && m.pl[m.human].team == t) return;
    // pick the on-court player nearest the ball
    float best = 1e9f; int bi = m.lineup[t][0];
    for (int i = 0; i < 5; ++i) {
        GPlayer* p = onCourt(m, t, i);
        float d = (p->pos - m.ball.ph.pos.xz()).len2();
        if (d < best) { best = d; bi = m.lineup[t][i]; }
    }
    m.human = bi;
}

void recomputeMarks(Match& m) {
    for (int t = 0; t < 2; ++t)
        for (int i = 0; i < 5; ++i) {
            GPlayer* p = onCourt(m, t, i);
            p->mark = m.lineup[1 - t][i];
        }
}

// ------------------------------------------------------------------ subs
bool substitute(Match& m, int team, int outId, int inId) {
    if (teamOf(outId) != team || teamOf(inId) != team) return false;
    if (!m.pl[outId].onCourt || m.pl[inId].onCourt || !m.pl[inId].active) return false;
    if (m.pl[inId].fouls >= 6) return false;
    for (int i = 0; i < m.subQN[team]; ++i)
        if (m.subQ[team][i][0] == outId || m.subQ[team][i][1] == inId) return false;
    if (m.subQN[team] >= 5) return false;
    m.subQ[team][m.subQN[team]][0] = (int8_t)outId;
    m.subQ[team][m.subQN[team]][1] = (int8_t)inId;
    ++m.subQN[team];
    if (isDeadBall(m)) applyQueuedSubs(m);
    return true;
}

void applyQueuedSubs(Match& m) {
    bool any = false;
    for (int t = 0; t < 2; ++t) {
        for (int k = 0; k < m.subQN[t]; ++k) {
            int out = m.subQ[t][k][0], in = m.subQ[t][k][1];
            int idx = onCourtIndex(m, out);
            if (idx < 0 || m.pl[in].onCourt) continue;
            GPlayer& po = m.pl[out];
            GPlayer& pi = m.pl[in];
            if (po.hasBall) continue;  // never pull the player holding the ball mid-restart
            m.lineup[t][idx] = (int8_t)in;
            pi.onCourt = true;
            pi.state = PS_FREE;
            pi.an.reset(CLIP_IDLE);
            placePlayer(pi, Vec2(po.pos.x, clampf(po.pos.z, -court::HALF_WID + 0.5f, court::HALF_WID - 0.5f)), po.facing);
            po.onCourt = false;
            po.state = PS_BENCH;
            po.an.reset(CLIP_SIT);
            placePlayer(po, Vec2((t == 0 ? -1.0f : 1.0f) * (4.4f + (float)po.slot * 0.75f), -9.6f), 0);
            if (m.human == out) m.human = in;
            if (m.ftShooter == out) m.ftShooter = in;
            any = true;
        }
        m.subQN[t] = 0;
    }
    if (any) { recomputeMarks(m); notify(m, N_SUB); }
}

void autoSubs(Match& m, bool force) {
    for (int t = 0; t < 2; ++t) {
        bool humanTeam = m.cfg.humanTeam == t;
        for (int i = 0; i < 5; ++i) {
            GPlayer* p = onCourt(m, t, i);
            bool fouledOut = p->fouls >= 6;
            if (humanTeam && !m.cfg.autoSubs && !fouledOut) continue;
            bool tired = p->energy < 52.0f;
            bool foulTrouble = !force && m.quarter <= 2 && p->fouls >= (uint8_t)(m.quarter + 2);
            if (!fouledOut && !tired && !foulTrouble) continue;
            if (!fouledOut && roster::isLebon(p->info) && p->energy > 30.0f) continue;
            // best rested bench player, preferring the same position
            int best = -1; float bestScore = -1e9f;
            for (int s = 0; s < m.rosterN[t]; ++s) {
                GPlayer& b = m.pl[playerId(t, s)];
                if (b.onCourt || !b.active || b.fouls >= 6) continue;
                bool queued = false;
                for (int q = 0; q < m.subQN[t]; ++q) if (m.subQ[t][q][1] == playerId(t, s)) queued = true;
                if (queued) continue;
                float sc = b.energy + (float)b.info->ovr * 0.6f + (b.info->pos == p->info->pos ? 15.0f : 0.0f);
                if (!fouledOut && b.energy < p->energy + 18.0f) continue;
                if (sc > bestScore) { bestScore = sc; best = playerId(t, s); }
            }
            if (best >= 0) substitute(m, t, m.lineup[t][i], best);
        }
        // bring rested starters back late in the game
        if (!humanTeam || m.cfg.autoSubs) {
            for (int s = 0; s < m.rosterN[t]; ++s) {
                GPlayer& b = m.pl[playerId(t, s)];
                if (b.onCourt || !b.active || b.fouls >= 6 || b.energy < 88.0f) continue;
                if (b.info->ovr < 74 && !roster::isLebon(b.info)) continue;
                // replace the weakest on-court player at the same position group
                for (int i = 0; i < 5; ++i) {
                    GPlayer* p = onCourt(m, t, i);
                    if (p->info->ovr + 6 < b.info->ovr && p->energy < 85.0f &&
                        (p->info->pos <= roster::SG) == (b.info->pos <= roster::SG)) {
                        substitute(m, t, m.lineup[t][i], playerId(t, s));
                        break;
                    }
                }
            }
        }
    }
}

bool callTimeout(Match& m, int team) {
    if (m.timeouts[team] <= 0 || m.practice) return false;
    // a team may call timeout when it has the ball or the ball is dead
    bool own = (m.ball.holder >= 0 && teamOf(m.ball.holder) == team) || isDeadBall(m);
    if (!own || m.phase == PH_FREETHROW || m.phase == PH_GAME_OVER || m.phase == PH_HALFTIME) return false;
    if (m.ball.mode == BM_SHOT || m.ball.mode == BM_PASS) return false;
    --m.timeouts[team];
    m.timeoutTeam = team;
    // restart: the team keeps the ball, inbounding from the sideline
    Vec2 spot = m.ball.ph.pos.xz();
    if (m.phase == PH_LIVE) {
        m.restart = RS_INBOUND;
        m.restartTeam = teamOf(m.ball.holder);
        m.restartSpot = sidelineSpot(m, spot);
        m.restartBaseline = false;
    } else if (m.phase == PH_INBOUND) {
        m.restart = RS_INBOUND;
        m.restartTeam = m.inboundTeam;
        m.restartSpot = m.inboundSpot;
        m.inbounder = -1;
    }   // PH_WHISTLE: keep the restart the whistle already decided
    m.afterScore = false;
    for (int i = 0; i < MAX_PLAYERS; ++i) {
        GPlayer& p = m.pl[i];
        if (!p.active) continue;
        p.energy = clampf(p.energy + 8.0f, 0, 100);
        if (p.hasBall) { p.hasBall = false; }
    }
    m.ball.holder = -1;
    m.ball.mode = BM_DEAD;
    m.whistle = WH_TIMEOUT;
    snprintf(m.whistleText, sizeof(m.whistleText), "TIMEOUT %s", teams::abbr(team == 0 ? m.cfg.home : m.cfg.away));
    notify(m, N_TIMEOUT, m.whistleText);
    setPhase(m, PH_TIMEOUT);
    return true;
}

void addStatSeconds(Match& m, float dt) {
    // energy: drains with activity on court (scaled to the quarter length so a
    // starter tires over a quarter in any game length), recovers on the bench
    float drainBase = 40.0f / (m.cfg.quarterSec > 60 ? m.cfg.quarterSec : 60.0f);
    bool live = m.phase == PH_LIVE;
    for (int i = 0; i < MAX_PLAYERS; ++i) {
        GPlayer& p = m.pl[i];
        if (!p.active) continue;
        if (p.onCourt) {
            if (m.clockRun) {
                p.secAccum += dt;
                if (p.secAccum >= 1.0f) { p.secAccum -= 1.0f; if (p.box.sec < 65000) ++p.box.sec; }
            }
            if (live && !m.practice) {
                float act = 0.55f + 0.5f * clampf(p.speedNow / 6.5f, 0, 1.2f) + (p.wantSprint ? 0.35f : 0.0f);
                float sta = 1.35f - (float)p.info->attr[roster::A_STAMINA] / 99.0f * 0.7f;
                p.energy -= dt * drainBase * act * sta;
            } else {
                p.energy += dt * drainBase * 0.4f;
            }
        } else {
            p.energy += dt * drainBase * 1.6f;
        }
        p.energy = clampf(p.energy, 5.0f, 100.0f);
    }
}

// ------------------------------------------------------------------ periods
void endOfPeriod(Match& m) {
    m.periodEndPending = false;
    stopClock(m);
    m.clock = 0;
    m.ball.mode = BM_DEAD;
    for (int i = 0; i < MAX_PLAYERS; ++i) m.pl[i].hasBall = false;
    m.ball.holder = -1;
    bool regulationOver = m.quarter >= 4;
    if (regulationOver && m.score[0] != m.score[1]) {
        m.finished = true;
        m.winner = m.score[0] > m.score[1] ? 0 : 1;
        notify(m, N_FINAL);
        setPhase(m, PH_GAME_OVER);
        return;
    }
    if (m.quarter == 2) {
        notify(m, N_HALFTIME);
        setPhase(m, PH_HALFTIME);
    } else {
        notify(m, regulationOver ? N_OVERTIME : N_QUARTER);
        setPhase(m, PH_QUARTER_END);
    }
}

static void beginPeriod(Match& m) {
    ++m.quarter;
    m.teamFouls[0] = m.teamFouls[1] = 0;
    m.clock = m.quarter > 4 ? 120.0f : m.cfg.quarterSec;
    m.shotClock = 24;
    m.periodEndPending = false;
    if (m.quarter == 3) {           // teams switch baskets at halftime
        m.attack[0] = 0; m.attack[1] = 1;
        m.firstHalfDone = true;
    }
    if (m.quarter == 4 && m.timeouts[0] > 4) m.timeouts[0] = 4;
    if (m.quarter == 4 && m.timeouts[1] > 4) m.timeouts[1] = 4;
    if (m.quarter > 4) { m.timeouts[0] = m.timeouts[0] < 2 ? 2 : m.timeouts[0]; m.timeouts[1] = m.timeouts[1] < 2 ? 2 : m.timeouts[1]; }
    applyQueuedSubs(m);
    autoSubs(m, true);
    applyQueuedSubs(m);
    if (m.quarter > 4) { startJumpBall(m); return; }
    // opening-tip loser starts Q2 and Q3, winner starts Q4
    int loser = m.tipWinner >= 0 ? 1 - m.tipWinner : 1;
    int team = (m.quarter == 4) ? 1 - loser : loser;
    newPossession(m, team);
    Vec3 own = hoopPos(m, 1 - team);  // the basket the team defends
    setupInbound(m, team, Vec2(0, court::HALF_WID + 0.55f), false);
    (void)own;
}

void skipHalftime(Match& m) {
    if (m.phase == PH_HALFTIME && m.cfg.halftimeSkippable && m.phaseT < m.cfg.halftimeSec) m.phaseT = m.cfg.halftimeSec;
}

void enableReplays(Match& m, bool on) {
    if (on && !m.replay) m.replay = replayCreate();
    m.replays = on && m.replay;
}

void skipReplay(Match& m) {
    if (m.replayActive) replaySkip(m);
}

static void updatePhaseTimers(Match& m) {
    switch (m.phase) {
    case PH_INTRO:
        aiDeadBallPositions(m);
        if (m.phaseT > 2.5f) startJumpBall(m);
        break;
    case PH_QUARTER_END:
        if (m.phaseT > 3.0f) beginPeriod(m);
        break;
    case PH_HALFTIME:
        if (m.phaseT >= m.cfg.halftimeSec) {
            for (int i = 0; i < MAX_PLAYERS; ++i) m.pl[i].energy = clampf(m.pl[i].energy + 45.0f, 0, 100);
            beginPeriod(m);
        }
        break;
    case PH_TIMEOUT:
        aiDeadBallPositions(m);
        if (m.phaseT > 5.0f) {
            applyQueuedSubs(m);
            autoSubs(m, false);
            applyQueuedSubs(m);
            setPhase(m, PH_WHISTLE);
            m.phaseT = 1.0f;
        }
        break;
    case PH_GAME_OVER:
        break;
    default: break;
    }
}

// ------------------------------------------------------------------ tick
void tick(Match& m) {
    if (m.paused) return;
    ++m.frame;
    m.time += DT;
    if (m.replayActive) {
        if (!replayStep(m)) m.replayActive = false;
        updateNotes(m, DT);
        updateCamera(m, DT);
        return;
    }
    m.phaseT += DT;
    m.deadT = isDeadBall(m) ? m.deadT + DT : 0;
    applyHumanInput(m);
    updateAI(m);
    updatePlayers(m);
    updateBall(m);
    if (m.phase == PH_LIVE) {
        checkContacts(m);
        updateRules(m);
    }
    switch (m.phase) {
    case PH_JUMPBALL: updateJumpBall(m); break;
    case PH_WHISTLE: updateWhistle(m); break;
    case PH_INBOUND: updateInbound(m); break;
    case PH_FREETHROW: updateFreeThrows(m); break;
    default: updatePhaseTimers(m); break;
    }
    // clocks
    bool clockPhase = m.phase == PH_LIVE || (m.afterScore && (m.phase == PH_WHISTLE || m.phase == PH_INBOUND));
    if (m.clockRun && clockPhase) {
        m.clock -= DT;
        if (m.shotClockOn && m.phase == PH_LIVE) m.shotClock -= DT;
        if (m.clock <= 0) {
            m.clock = 0;
            stopClock(m);
            if (m.ball.mode == BM_SHOT && m.ball.shotBeforeBuzzer) m.periodEndPending = true;
            else { notify(m, N_BUZZER, "END OF PERIOD"); endOfPeriod(m); }
        }
    }
    // keep sleeping nets settling when the ball is not in free flight
    if (m.ball.mode == BM_HELD || m.ball.mode == BM_DRIBBLE) {
        for (int h = 0; h < 2; ++h) if (m.nets[h].awake) net::step(m.nets[h], m.ball.ph.pos, 0);
    }
    addStatSeconds(m, DT);
    stadium::update(DT);
    if (m.switchCooldown > 0) m.switchCooldown -= DT;
    updateRefs(m);
    updateNotes(m, DT);
    replayRecord(m);
    updateCamera(m, DT);
}

} // namespace game
