// RetroHoops45 - full match simulation tests (headless, AI vs AI)
#include "testfw.h"
#include "../src/gameplay/match_internal.h"
#include "../src/teams/roster.h"
#include <stdio.h>
#include <string.h>

using namespace game;

static roster::Player g_league[roster::LEAGUE_SIZE];
static Match g_match;

static const char* phaseName(int p) {
    static const char* N[] = {"INTRO", "JUMPBALL", "LIVE", "WHISTLE", "INBOUND", "FREETHROW", "TIMEOUT", "QEND", "HALF", "OVER"};
    return (p >= 0 && p <= PH_GAME_OVER) ? N[p] : "?";
}

struct SimResult {
    bool finished;
    bool stuck;
    int score[2];
    int fga[2], fgm[2], tpa[2], tpm[2], fta[2], ftm[2], tov[2], pf[2], reb[2], stl[2], blk[2], ast[2];
    int quarters;
    float maxStall;
};

static void dumpState(const Match& m) {
    printf("    phase %s t=%.1f clock %.1f q%d ball mode %d holder %d pos (%.2f %.2f %.2f) vel (%.2f %.2f %.2f) poss %d restart %d\n",
           phaseName(m.phase), m.phaseT, m.clock, m.quarter, m.ball.mode, m.ball.holder, m.ball.ph.pos.x, m.ball.ph.pos.y,
           m.ball.ph.pos.z, m.ball.ph.vel.x, m.ball.ph.vel.y, m.ball.ph.vel.z, m.poss, m.restart);
    for (int t = 0; t < 2; ++t)
        for (int i = 0; i < 5; ++i) {
            const GPlayer& p = m.pl[m.lineup[t][i]];
            printf("      t%d #%d st %d pos (%.1f %.1f) y %.2f hasBall %d anim %s t %.2f\n", t, p.info->number, p.state, p.pos.x,
                   p.pos.z, p.y, p.hasBall, anim::clipName(p.an.clip), p.an.t);
        }
}

static SimResult simulate(int home, int away, float quarterSec, uint32_t seed, int humanTeam, bool lebon, bool verbose) {
    Match& m = g_match;
    Config cfg;
    cfg.home = home; cfg.away = away;
    cfg.humanTeam = humanTeam;
    cfg.quarterSec = quarterSec;
    cfg.halftimeSec = 45;
    cfg.league = g_league;
    cfg.seed = seed;
    cfg.quality = 0;
    cfg.allowLebon = lebon;
    cfg.mode = lebon ? MODE_QUICK : MODE_FRANCHISE;
    teams::chooseUniforms(home, away, &cfg.homeUniformHome, &cfg.awayUniformHome);
    init(m, cfg);
    SimResult r;
    memset(&r, 0, sizeof(r));
    const int MAX_TICKS = 60 * 60 * 90;
    float lastClock = m.clock;
    int lastPhase = m.phase;
    int lastScore = 0;
    float stall = 0;
    for (int t = 0; t < MAX_TICKS && !m.finished; ++t) {
        tick(m);
        int sc = m.score[0] + m.score[1];
        if (m.clock != lastClock || m.phase != lastPhase || sc != lastScore) { stall = 0; }
        else stall += DT;
        if (stall > r.maxStall && m.phase != PH_HALFTIME) r.maxStall = stall;
        lastClock = m.clock; lastPhase = m.phase; lastScore = sc;
        if (stall > 40.0f && m.phase != PH_HALFTIME) {
            r.stuck = true;
            printf("  STUCK:\n");
            dumpState(m);
            break;
        }
        if (verbose && m.phase == PH_WHISTLE && m.phaseT == 0 && m.whistle != WH_NONE) {
            static int counts[20][8];
            static int total = 0;
            ++counts[m.whistle][m.whistle == WH_FOUL || m.whistle == WH_OFFENSIVE_FOUL || m.whistle == WH_SHOOTING_FOUL ? m.foulKind : 0];
            if (++total % 40 == 0) {
                printf("    whistles:");
                for (int w = 1; w < 17; ++w) for (int k = 0; k < 8; ++k) if (counts[w][k]) printf(" %s/%d=%d", whistleName(w), k, counts[w][k]);
                printf("\n");
            }
        }
        if (verbose && (t % (60 * 30)) == 0) printf("    [%5.0fs] q%d %5.1f  %3d-%3d  %s\n", t * DT, m.quarter, m.clock, m.score[0], m.score[1], phaseName(m.phase));
    }
    r.finished = m.finished;
    r.quarters = m.quarter;
    for (int t = 0; t < 2; ++t) {
        r.score[t] = m.score[t];
        for (int s = 0; s < m.rosterN[t]; ++s) {
            const Box& b = m.pl[playerId(t, s)].box;
            r.fga[t] += b.fga; r.fgm[t] += b.fgm; r.tpa[t] += b.tpa; r.tpm[t] += b.tpm;
            r.fta[t] += b.fta; r.ftm[t] += b.ftm; r.tov[t] += b.tov; r.pf[t] += b.pf;
            r.reb[t] += b.oreb + b.dreb; r.stl[t] += b.stl; r.blk[t] += b.blk; r.ast[t] += b.ast;
        }
    }
    return r;
}

namespace game { extern float g_dbgBlk[4]; extern int g_dbgOOB[8]; extern int g_dbgShot[NUM_SHOT_TYPES][3]; }
static void printResult(const SimResult& r) {
    printf("    block ticks %.0f near1m %.0f near0.5 %.0f scheduled %.0f\n", g_dbgBlk[0], g_dbgBlk[1], g_dbgBlk[2], g_dbgBlk[3]);
    for (int t = 0; t < NUM_SHOT_TYPES; ++t) if (g_dbgShot[t][0]) printf("    %-14s %3d att %3d made %3d green\n", shotTypeName(t), g_dbgShot[t][0], g_dbgShot[t][1], g_dbgShot[t][2]);
    printf("    OOB holder %d dribble %d loose %d pass %d shot %d reb %d\n", g_dbgOOB[0], g_dbgOOB[1], g_dbgOOB[2], g_dbgOOB[3], g_dbgOOB[4], g_dbgOOB[5]);
    for (int t = 0; t < 2; ++t)
        printf("    team %d: %3d pts  FG %d/%d  3P %d/%d  FT %d/%d  REB %d AST %d STL %d BLK %d TOV %d PF %d\n", t, r.score[t],
               r.fgm[t], r.fga[t], r.tpm[t], r.tpa[t], r.ftm[t], r.fta[t], r.reb[t], r.ast[t], r.stl[t], r.blk[t], r.tov[t], r.pf[t]);
    printf("    quarters %d, longest stall %.1fs\n", r.quarters, r.maxStall);
}

static void ensureLeague() {
    static bool done = false;
    if (!done) { roster::generateLeague(g_league, roster::DEFAULT_SEED); done = true; }
}

TEST(match, ai_full_game_completes_franchise_length) {
    ensureLeague();
    SimResult r = simulate(0, 5, 4 * 60, 7, -1, false, true);
    printResult(r);
    CHECK(!r.stuck);
    CHECK(r.finished);
    CHECK(r.score[0] != r.score[1]);
    CHECK(r.quarters >= 4);
    // plausible basketball: both teams score and shoot
    CHECK(r.score[0] > 15 && r.score[1] > 15);
    CHECK(r.fga[0] > 20 && r.fga[1] > 20);
    // points add up: 2*FGM + 3PM + FTM
    for (int t = 0; t < 2; ++t) CHECK(r.score[t] == 2 * r.fgm[t] + r.tpm[t] + r.ftm[t]);
}

TEST(match, many_seeds_never_stuck) {
    ensureLeague();
    int games = 6;
    for (int g = 0; g < games; ++g) {
        SimResult r = simulate((g * 7) % 45, (g * 11 + 3) % 45, 2 * 60, 100 + g * 31, -1, false, false);
        printf("    game %d: %d-%d (q%d) stall %.1fs\n", g, r.score[0], r.score[1], r.quarters, r.maxStall);
        CHECK(!r.stuck);
        CHECK(r.finished);
        for (int t = 0; t < 2; ++t) CHECK(r.score[t] == 2 * r.fgm[t] + r.tpm[t] + r.ftm[t]);
    }
}
