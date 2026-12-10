// RetroHoops45 - Franchise mode (see franchise.h)
#include "franchise.h"
#include "save.h"
#include "teams/teams.h"
#include "gameplay/match.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

namespace franchise {

using roster::PER_TEAM;

// ------------------------------------------------------------------ rng
struct Rng {
    uint32_t s;
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float f() { return (float)(next() >> 8) * (1.0f / 16777216.0f); }
    int range(int n) { return n > 0 ? (int)(next() % (uint32_t)n) : 0; }
};

static uint32_t mix(uint32_t a, uint32_t b) {
    uint32_t h = a * 2654435761u ^ (b + 0x9E3779B9u + (a << 6) + (a >> 2));
    h ^= h >> 15; h *= 0x85EBCA6Bu; h ^= h >> 13;
    return h ? h : 1;
}

static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static const roster::Player& player(const State& s, int team, int slot) { return s.league[roster::index(team, slot)]; }

// ------------------------------------------------------------------ schedule
void generateSchedule(State& s) {
    // circle method over 46 entries (45 teams + a "bye" marker)
    const int N = TEAMS + 1;
    uint8_t arr[N];
    for (int i = 0; i < N; ++i) arr[i] = (uint8_t)i;
    Rng r; r.s = mix(s.seed, 0x5C4ED + s.season);
    for (int i = N - 1; i > 0; --i) {           // deterministic shuffle
        int j = r.range(i + 1);
        uint8_t t = arr[i]; arr[i] = arr[j]; arr[j] = t;
    }
    const int half = ROUNDS / 2;                // 45 single round-robin rounds
    for (int rd = 0; rd < half; ++rd) {
        int g = 0;
        for (int i = 0; i < N / 2; ++i) {
            int a = arr[i], b = arr[N - 1 - i];
            if (a == TEAMS || b == TEAMS) {
                s.bye[rd] = (uint8_t)(a == TEAMS ? b : a);
                s.bye[rd + half] = s.bye[rd];
                continue;
            }
            // Berger tables: the upper-half team hosts in even rounds, so venues alternate
            bool aHome = (rd & 1) == 0;
            Game& G = s.sched[rd][g];
            G.home = (uint8_t)(aHome ? a : b);
            G.away = (uint8_t)(aHome ? b : a);
            G.hs = G.as = 0; G.flags = 0;
            Game& R = s.sched[rd + half][g];    // return fixture, venues swapped
            R.home = G.away; R.away = G.home; R.hs = R.as = 0; R.flags = 0;
            ++g;
        }
        // rotate everything but the first entry
        uint8_t last = arr[N - 1];
        for (int i = N - 1; i > 1; --i) arr[i] = arr[i - 1];
        arr[1] = last;
    }
}

bool scheduleValid(const State& s, char* why, int whyLen) {
    static uint8_t meet[TEAMS][TEAMS];
    memset(meet, 0, sizeof(meet));
    int games[TEAMS] = {0}, home[TEAMS] = {0}, byes[TEAMS] = {0};
    for (int rd = 0; rd < ROUNDS; ++rd) {
        uint8_t seen[TEAMS] = {0};
        if (s.bye[rd] >= TEAMS) { snprintf(why, (size_t)whyLen, "round %d bad bye", rd); return false; }
        seen[s.bye[rd]] = 1;
        ++byes[s.bye[rd]];
        for (int g = 0; g < GAMES_PER_ROUND; ++g) {
            const Game& G = s.sched[rd][g];
            if (G.home >= TEAMS || G.away >= TEAMS || G.home == G.away) { snprintf(why, (size_t)whyLen, "round %d game %d bad teams", rd, g); return false; }
            if (seen[G.home] || seen[G.away]) { snprintf(why, (size_t)whyLen, "round %d team twice", rd); return false; }
            seen[G.home] = seen[G.away] = 1;
            ++games[G.home]; ++games[G.away]; ++home[G.home];
            ++meet[G.home][G.away];
        }
    }
    for (int t = 0; t < TEAMS; ++t) {
        if (games[t] != GAMES_PER_TEAM) { snprintf(why, (size_t)whyLen, "team %d plays %d", t, games[t]); return false; }
        if (home[t] != GAMES_PER_TEAM / 2) { snprintf(why, (size_t)whyLen, "team %d home %d", t, home[t]); return false; }
        if (byes[t] != 2) { snprintf(why, (size_t)whyLen, "team %d byes %d", t, byes[t]); return false; }
        for (int u = 0; u < TEAMS; ++u)
            if (u != t && meet[t][u] != 1) { snprintf(why, (size_t)whyLen, "%d hosts %d %d times", t, u, meet[t][u]); return false; }
    }
    return true;
}

// ------------------------------------------------------------------ lineups
void autoLineup(State& s, int team) {
    uint8_t used[PER_TEAM] = {0};
    uint8_t* o = s.order[team];
    for (int pos = 0; pos < 5; ++pos) {
        int best = -1, bo = -1;
        for (int k = 0; k < PER_TEAM; ++k) {
            if (used[k]) continue;
            const roster::Player& p = player(s, team, k);
            int score = p.ovr + (p.pos == pos ? 40 : (abs(p.pos - pos) == 1 ? 10 : 0));
            if (score > bo) { bo = score; best = k; }
        }
        used[best] = 1;
        o[pos] = (uint8_t)best;
    }
    int n = 5;
    for (int pass = 0; pass < PER_TEAM; ++pass) {
        int best = -1, bo = -1;
        for (int k = 0; k < PER_TEAM; ++k)
            if (!used[k] && player(s, team, k).ovr > bo) { bo = player(s, team, k).ovr; best = k; }
        if (best < 0) break;
        used[best] = 1;
        o[n++] = (uint8_t)best;
    }
}

void swapLineup(State& s, int team, int a, int b) {
    if (a < 0 || b < 0 || a >= PER_TEAM || b >= PER_TEAM) return;
    uint8_t t = s.order[team][a];
    s.order[team][a] = s.order[team][b];
    s.order[team][b] = t;
}

void lineupFor(const State& s, int team, uint8_t* order8, uint8_t* energy8) {
    for (int i = 0; i < PER_TEAM; ++i) {
        order8[i] = s.order[team][i];
        energy8[i] = s.energy[roster::index(team, s.order[team][i])];
    }
}

// ------------------------------------------------------------------ create
void create(State& s, int userTeam, int difficulty, uint32_t seed) {
    memset(&s, 0, sizeof(s));
    s.season = 1;
    s.userTeam = (uint8_t)clampi(userTeam, 0, TEAMS - 1);
    s.difficulty = (uint8_t)clampi(difficulty, 0, 2);
    s.seed = seed ? seed : 1;
    s.phase = PH_REGULAR;
    // the franchise league is a private copy of the generated league array
    // (LEBON is never part of it)
    roster::generateLeague(s.league, roster::DEFAULT_SEED);
    for (int i = 0; i < roster::LEAGUE_SIZE; ++i) s.energy[i] = 100;
    for (int t = 0; t < TEAMS; ++t)
        for (int k = 0; k < PER_TEAM; ++k) s.order[t][k] = (uint8_t)k;   // generated rosters are already PG..C + bench
    generateSchedule(s);
}

// ------------------------------------------------------------------ views
float winPct(const TeamRec& r) { int g = r.w + r.l; return g ? (float)r.w / (float)g : 0.0f; }
int teamGamesPlayed(const State& s, int team) { return s.rec[team].w + s.rec[team].l; }

int sortedStandings(const State& s, uint8_t* out) {
    for (int i = 0; i < TEAMS; ++i) out[i] = (uint8_t)i;
    // insertion sort: win% desc, point differential desc, wins desc, team index asc
    for (int i = 1; i < TEAMS; ++i) {
        uint8_t v = out[i];
        int j = i - 1;
        while (j >= 0) {
            const TeamRec& a = s.rec[out[j]];
            const TeamRec& b = s.rec[v];
            float pa = winPct(a), pb = winPct(b);
            int da = (int)a.pf - (int)a.pa, db = (int)b.pf - (int)b.pa;
            bool bBetter = pb > pa + 1e-6f || (pb > pa - 1e-6f && (db > da || (db == da && (b.w > a.w || (b.w == a.w && v < out[j])))));
            if (!bBetter) break;
            out[j + 1] = out[j];
            --j;
        }
        out[j + 1] = v;
    }
    return TEAMS;
}

const char* roundName(int r) {
    static const char* const N[PLAYOFF_ROUNDS] = {"FIRST ROUND", "QUARTERFINALS", "SEMIFINALS", "FINALS"};
    return (r >= 0 && r < PLAYOFF_ROUNDS) ? N[r] : "";
}

bool seasonOver(const State& s) { return s.phase == PH_CHAMPION; }

static bool seriesDone(const Series& sr) { return sr.wHi >= SERIES_WINS || sr.wLo >= SERIES_WINS; }
static int seriesWinner(const Series& sr) { return sr.wHi >= SERIES_WINS ? sr.hi : sr.lo; }
static int numSeries(int round) { return (PLAYOFF_TEAMS / 2) >> round; }

const char* dayLabel(const State& s, char* buf, int len) {
    if (s.phase == PH_REGULAR) snprintf(buf, (size_t)len, "SEASON %d  ROUND %d/%d", s.season, s.round + 1, ROUNDS);
    else if (s.phase == PH_PLAYOFFS) snprintf(buf, (size_t)len, "SEASON %d  %s", s.season, roundName(s.playoffRound));
    else snprintf(buf, (size_t)len, "SEASON %d  COMPLETE", s.season);
    return buf;
}

bool userGameToday(const State& s, int* home, int* away) {
    int u = s.userTeam;
    if (s.phase == PH_REGULAR) {
        for (int g = 0; g < GAMES_PER_ROUND; ++g) {
            const Game& G = s.sched[s.round][g];
            if ((G.home == u || G.away == u) && !(G.flags & GF_PLAYED)) { *home = G.home; *away = G.away; return true; }
        }
        return false;
    }
    if (s.phase == PH_PLAYOFFS) {
        for (int i = 0; i < numSeries(s.playoffRound); ++i) {
            const Series& sr = s.pr[s.playoffRound][i];
            if (seriesDone(sr) || (sr.hi != u && sr.lo != u)) continue;
            int g = sr.wHi + sr.wLo;          // 0,1,2 -> games 1,2,3
            *home = g == 1 ? sr.lo : sr.hi;
            *away = g == 1 ? sr.hi : sr.lo;
            return true;
        }
    }
    return false;
}

// ------------------------------------------------------------------ possession simulation
namespace {
struct SimP {
    const roster::Player* p;
    int slot;
    float energy;
    BoxLine* bl;
};
struct SimTeam {
    int team;
    SimP pl[PER_TEAM];
    int n;
    int on[5];          // indices into pl
    int style;
    int teamFoulsPeriod;
};

float attr(const SimP& p, int a) { return (float)p.p->attr[a]; }
float efac(const SimP& p) { return 0.82f + 0.18f * p.energy / 100.0f; }

int pickWeighted(Rng& r, const float* w, int n) {
    float tot = 0;
    for (int i = 0; i < n; ++i) tot += w[i];
    if (tot <= 0) return r.range(n);
    float x = r.f() * tot;
    for (int i = 0; i < n; ++i) { x -= w[i]; if (x <= 0) return i; }
    return n - 1;
}

void chooseCourt(SimTeam& T) {
    // starters unless tired; the freshest bench player covers a tired position
    bool used[PER_TEAM] = {false};
    for (int k = 0; k < 5; ++k) {
        int st = k;
        int pick = st;
        if (T.pl[st].energy < 68.0f || T.pl[st].bl->pf >= 6) {
            float best = -1;
            for (int b = 5; b < T.n; ++b) {
                if (used[b] || T.pl[b].bl->pf >= 6) continue;
                float sc = T.pl[b].energy + (T.pl[b].p->pos == k ? 25.0f : 0.0f) + T.pl[b].p->ovr * 0.3f;
                if (T.pl[b].energy > T.pl[st].energy + 12.0f && sc > best) { best = sc; pick = b; }
            }
        }
        if (used[pick]) pick = st;
        used[pick] = true;
        T.on[k] = pick;
    }
    // a fouled-out starter that could not be replaced above: any free player
    for (int k = 0; k < 5; ++k) {
        if (T.pl[T.on[k]].bl->pf < 6) continue;
        for (int b = 0; b < T.n; ++b) {
            bool inUse = false;
            for (int j = 0; j < 5; ++j) if (T.on[j] == b) inUse = true;
            if (!inUse && T.pl[b].bl->pf < 6) { T.on[k] = b; break; }
        }
    }
}

void drain(SimTeam& T, float secs) {
    bool onc[PER_TEAM] = {false};
    for (int k = 0; k < 5; ++k) onc[T.on[k]] = true;
    for (int i = 0; i < T.n; ++i) {
        SimP& p = T.pl[i];
        float rate = (34.0f / 240.0f) * (1.25f - attr(p, roster::A_STAMINA) / 200.0f);
        if (onc[i]) { p.energy -= rate * secs; p.bl->sec = (uint16_t)(p.bl->sec + (uint16_t)(secs + 0.5f)); }
        else p.energy += rate * 1.6f * secs;
        p.energy = clampf(p.energy, 5.0f, 100.0f);
    }
}

float avgOn(const SimTeam& T, int a) {
    float s = 0;
    for (int k = 0; k < 5; ++k) s += attr(T.pl[T.on[k]], a);
    return s / 5.0f;
}

int shooterIndex(Rng& r, const SimTeam& T) {
    static const float POSW[5] = {1.0f, 1.1f, 1.05f, 0.95f, 0.9f};
    float w[5];
    for (int k = 0; k < 5; ++k) {
        const SimP& p = T.pl[T.on[k]];
        float o = (float)p.p->ovr - 40.0f;
        w[k] = o * o * POSW[k] * efac(p);
    }
    return T.on[pickWeighted(r, w, 5)];
}

int weightedOn(Rng& r, const SimTeam& T, int a, int exclude) {
    float w[5];
    for (int k = 0; k < 5; ++k) {
        int i = T.on[k];
        float v = attr(T.pl[i], a) - 30.0f;
        w[k] = i == exclude ? 0.0f : (v > 1 ? v * v : 1.0f);
    }
    return T.on[pickWeighted(r, w, 5)];
}

float ftChance(const SimP& p) {
    float s = (attr(p, roster::A_MID) * 6 + attr(p, roster::A_THREE) * 4) / 10.0f;
    return clampf((0.45f + s * 0.0045f) * 0.96f, 0.3f, 0.95f);
}

void freeThrows(Rng& r, SimTeam& O, int shooter, int n, int* score) {
    SimP& s = O.pl[shooter];
    for (int i = 0; i < n; ++i) {
        ++s.bl->fta;
        if (r.f() < ftChance(s) * efac(s)) { ++s.bl->ftm; ++s.bl->pts; ++*score; }
    }
}

// One possession; returns seconds used.
float possession(Rng& r, SimTeam& O, SimTeam& D, bool home, int* score) {
    float secs = 0;
    int pace = O.style == STYLE_PACE ? -2 : (O.style == STYLE_DEFENSE ? 1 : 0);
    int dpace = D.style == STYLE_DEFENSE ? 1 : 0;
    for (int attempt = 0; attempt < 4; ++attempt) {
        secs += (attempt == 0 ? 11.0f : 5.0f) + (float)(pace + dpace) + r.f() * 5.0f;
        // turnover
        int handler = O.on[0];
        float ball = (attr(O.pl[handler], roster::A_HANDLE) + attr(O.pl[handler], roster::A_PASS)) * 0.5f;
        float pTO = 0.12f + (62.0f - ball) * 0.0016f + (avgOn(D, roster::A_STEAL) - 60.0f) * 0.0013f;
        if (r.f() < clampf(pTO, 0.05f, 0.25f)) {
            int loser = weightedOn(r, O, roster::A_SPEED, -1);
            if (r.f() < 0.35f) loser = handler;
            ++O.pl[loser].bl->tov;
            if (r.f() < 0.55f) ++D.pl[weightedOn(r, D, roster::A_STEAL, -1)].bl->stl;
            return secs;
        }
        // non-shooting defensive foul
        if (r.f() < 0.06f) {
            int f = weightedOn(r, D, roster::A_STRENGTH, -1);
            ++D.pl[f].bl->pf;
            if (++D.teamFoulsPeriod > 4) freeThrows(r, O, weightedOn(r, O, roster::A_SPEED, -1), 2, score);
            else secs += 3.0f;
            if (D.teamFoulsPeriod > 4) return secs;
            continue;
        }
        int si = shooterIndex(r, O);
        SimP& s = O.pl[si];
        int k = 0;
        for (int j = 0; j < 5; ++j) if (O.on[j] == si) k = j;
        SimP& d = D.pl[D.on[k]];
        // shot selection
        float st = O.style == STYLE_THREE ? 1.4f : (O.style == STYLE_POWER ? 0.7f : 1.0f);
        float sr = (O.style == STYLE_SLASH || O.style == STYLE_POWER) ? 1.3f : 1.0f;
        float rimSkill = attr(s, roster::A_LAYUP) > attr(s, roster::A_DUNK) ? attr(s, roster::A_LAYUP) : attr(s, roster::A_DUNK);
        float w[3] = {clampf((attr(s, roster::A_THREE) - 40.0f) / 60.0f, 0.02f, 1.0f) * st * 1.05f,
                      clampf((attr(s, roster::A_MID) - 40.0f) / 60.0f, 0.02f, 1.0f) * 0.6f,
                      clampf((rimSkill - 35.0f) / 60.0f, 0.02f, 1.0f) * sr * 0.95f};
        int type = pickWeighted(r, w, 3);    // 0 three, 1 mid, 2 rim
        float dd = attr(d, roster::A_DEFENSE);
        float c;
        if (type == 0) c = (0.18f + attr(s, roster::A_THREE) * 0.0036f) * 0.74f * (1.05f - dd * 0.0012f);
        else if (type == 1) c = (0.28f + attr(s, roster::A_MID) * 0.0035f) * 0.76f * (1.05f - dd * 0.0012f);
        else c = (0.55f + rimSkill * 0.0035f) * 0.82f * (1.06f - (avgOn(D, roster::A_BLOCK) + dd) * 0.0007f);
        if (home) c += 0.015f;
        c *= efac(s);
        int pts = type == 0 ? 3 : 2;
        ++s.bl->fga;
        if (type == 0) ++s.bl->tpa;
        float pFoul = type == 2 ? 0.11f : (type == 1 ? 0.04f : 0.025f);
        bool fouled = r.f() < pFoul;
        if (fouled) ++d.bl->pf;
        bool made = r.f() < clampf(c, 0.05f, 0.92f);
        if (made) {
            ++s.bl->fgm;
            if (type == 0) ++s.bl->tpm;
            s.bl->pts = (uint8_t)(s.bl->pts + pts);
            *score += pts;
            float pa = type == 0 ? 0.75f : (type == 1 ? 0.55f : 0.5f);
            if (r.f() < pa) ++O.pl[weightedOn(r, O, roster::A_PASS, si)].bl->ast;
            if (fouled) freeThrows(r, O, si, 1, score);
            return secs;
        }
        if (fouled) {
            // a missed shot that was fouled is not a field goal attempt
            --s.bl->fga;
            if (type == 0) --s.bl->tpa;
            freeThrows(r, O, si, pts, score);
            return secs;
        }
        // blocked?
        if (type != 0 && r.f() < clampf((attr(d, roster::A_BLOCK) - 40.0f) * (type == 2 ? 0.0028f : 0.0012f), 0.0f, 0.2f))
            ++D.pl[r.f() < 0.7f ? D.on[k] : weightedOn(r, D, roster::A_BLOCK, -1)].bl->blk;
        // rebound
        float pO = 0.22f + (avgOn(O, roster::A_REBOUND) - avgOn(D, roster::A_REBOUND)) * 0.004f;
        if (r.f() < clampf(pO, 0.1f, 0.4f)) {
            ++O.pl[weightedOn(r, O, roster::A_REBOUND, -1)].bl->oreb;
            continue;                       // second chance
        }
        ++D.pl[weightedOn(r, D, roster::A_REBOUND, -1)].bl->dreb;
        return secs;
    }
    return secs;
}
} // namespace

void simulateGame(const State& s, int home, int away, uint32_t seed, GameResult& out) {
    memset(&out, 0, sizeof(out));
    out.home = home; out.away = away;
    Rng r; r.s = seed ? seed : 1;
    SimTeam T[2];
    for (int t = 0; t < 2; ++t) {
        int team = t == 0 ? home : away;
        SimTeam& S = T[t];
        S.team = team;
        S.n = PER_TEAM;
        S.style = teams::def(team).style;
        S.teamFoulsPeriod = 0;
        out.n[t] = PER_TEAM;
        for (int i = 0; i < PER_TEAM; ++i) {
            int slot = s.order[team][i];
            BoxLine& bl = out.box[t][i];
            bl.slot = (uint8_t)slot;
            bl.started = i < 5;
            S.pl[i].p = &player(s, team, slot);
            S.pl[i].slot = slot;
            S.pl[i].energy = s.energy[roster::index(team, slot)];
            S.pl[i].bl = &bl;
        }
        for (int k = 0; k < 5; ++k) S.on[k] = k;
    }
    int score[2] = {0, 0};
    int off = r.range(2);
    for (int period = 0; period < 4 || score[0] == score[1]; ++period) {
        float left = period < 4 ? QUARTER_SEC : 120.0f;
        if (period >= 4) out.ot = true;
        T[0].teamFoulsPeriod = T[1].teamFoulsPeriod = 0;
        float sinceRot = 999;
        while (left > 0) {
            if (sinceRot > 110.0f) { chooseCourt(T[0]); chooseCourt(T[1]); sinceRot = 0; }
            float used = possession(r, T[off], T[1 - off], off == 0, &score[off]);
            if (used > left) used = left;
            drain(T[0], used); drain(T[1], used);
            left -= used;
            sinceRot += used;
            off = 1 - off;
        }
        // breaks: quarter rest, longer at the half
        float rest = period == 1 ? HALFTIME_SEC + 60.0f : 40.0f;
        for (int t = 0; t < 2; ++t)
            for (int i = 0; i < PER_TEAM; ++i) T[t].pl[i].energy = clampf(T[t].pl[i].energy + rest * 0.12f, 0, 100);
        if (period > 12) break;    // safety: never loop forever
    }
    if (score[0] == score[1]) ++score[r.range(2)];   // unreachable in practice (12 OTs)
    out.score[0] = score[0];
    out.score[1] = score[1];
    for (int t = 0; t < 2; ++t)
        for (int i = 0; i < PER_TEAM; ++i) out.energyEnd[t][i] = (uint8_t)clampf(T[t].pl[i].energy, 0, 100);
}

// ------------------------------------------------------------------ results
static void addTeam(TeamRec& R, const GameResult& g, int t, bool isHome) {
    bool win = g.score[t] > g.score[1 - t];
    if (win) { ++R.w; if (isHome) ++R.hw; else ++R.aw; R.streak = R.streak > 0 ? (int8_t)(R.streak + 1) : 1; }
    else { ++R.l; if (isHome) ++R.hl; else ++R.al; R.streak = R.streak < 0 ? (int8_t)(R.streak - 1) : -1; }
    R.pf = (uint16_t)(R.pf + g.score[t]);
    R.pa = (uint16_t)(R.pa + g.score[1 - t]);
    for (int i = 0; i < g.n[t]; ++i) {
        const BoxLine& b = g.box[t][i];
        R.fgm += b.fgm; R.fga += b.fga; R.tpm += b.tpm; R.tpa += b.tpa; R.ftm += b.ftm; R.fta += b.fta;
        R.reb += b.oreb + b.dreb; R.ast += b.ast; R.stl += b.stl; R.blk += b.blk; R.tov += b.tov;
    }
}

void applyResult(State& s, const GameResult& g, bool userPlayed) {
    int teamIdx[2] = {g.home, g.away};
    addTeam(s.rec[g.home], g, 0, true);
    addTeam(s.rec[g.away], g, 1, false);
    for (int t = 0; t < 2; ++t) {
        for (int i = 0; i < g.n[t]; ++i) {
            const BoxLine& b = g.box[t][i];
            int li = roster::index(teamIdx[t], b.slot);
            PStat& p = s.ps[li];
            if (b.sec > 0 || b.started) ++p.gp;
            if (b.started) ++p.gs;
            p.sec += b.sec;
            p.pts += b.pts; p.oreb += b.oreb; p.dreb += b.dreb; p.ast += b.ast; p.stl += b.stl; p.blk += b.blk;
            p.tov += b.tov; p.pf += b.pf; p.fgm += b.fgm; p.fga += b.fga; p.tpm += b.tpm; p.tpa += b.tpa;
            p.ftm += b.ftm; p.fta += b.fta;
            s.energy[li] = g.energyEnd[t][i];
        }
    }
    if (s.phase == PH_REGULAR) {
        for (int k = 0; k < GAMES_PER_ROUND; ++k) {
            Game& G = s.sched[s.round][k];
            if (G.home == g.home && G.away == g.away) {
                G.hs = (uint8_t)clampi(g.score[0], 0, 255);
                G.as = (uint8_t)clampi(g.score[1], 0, 255);
                G.flags = (uint8_t)(GF_PLAYED | (g.ot ? GF_OT : 0) | (userPlayed ? GF_USER : 0));
                break;
            }
        }
    } else if (s.phase == PH_PLAYOFFS) {
        for (int i = 0; i < numSeries(s.playoffRound); ++i) {
            Series& sr = s.pr[s.playoffRound][i];
            if (seriesDone(sr)) continue;
            bool match = (sr.hi == g.home && sr.lo == g.away) || (sr.hi == g.away && sr.lo == g.home);
            if (!match) continue;
            int winner = g.score[0] > g.score[1] ? g.home : g.away;
            if (winner == sr.hi) ++sr.wHi; else ++sr.wLo;
            break;
        }
    }
    if (g.home == s.userTeam || g.away == s.userTeam) {
        s.lastHome = (uint8_t)g.home; s.lastAway = (uint8_t)g.away;
        s.lastHs = (uint8_t)clampi(g.score[0], 0, 255); s.lastAs = (uint8_t)clampi(g.score[1], 0, 255);
        s.hasLast = 1;
    }
}

// ------------------------------------------------------------------ progression
static void progressPlayer(roster::Player& p, Rng& r, int scale) {
    int delta;
    if (p.age <= 23) delta = p.ovr < p.potential ? r.range(3) : r.range(2) - (r.range(4) == 0);
    else if (p.age <= 29) delta = r.range(3) - 1;
    else if (p.age <= 32) delta = -(r.range(3) == 0);
    else delta = -r.range(3);
    delta *= scale;
    if (delta == 0) return;
    // spread over a few attributes (athletic ones decline first with age)
    for (int n = 0; n < 3; ++n) {
        int a = r.range(roster::NUM_ATTR);
        if (delta < 0 && p.age > 30 && r.range(2)) {
            static const int ATH[5] = {roster::A_SPEED, roster::A_ACCEL, roster::A_JUMP, roster::A_STAMINA, roster::A_DUNK};
            a = ATH[r.range(5)];
        }
        p.attr[a] = (uint8_t)clampi((int)p.attr[a] + delta * (1 + r.range(2)), 25, 99);
    }
    p.ovr = roster::computeOverall(p);
}

static void progression(State& s, int scale, uint32_t salt) {
    Rng r; r.s = mix(s.seed, salt);
    for (int i = 0; i < roster::LEAGUE_SIZE; ++i) progressPlayer(s.league[i], r, scale);
    for (int t = 0; t < TEAMS; ++t)
        if (t != s.userTeam) autoLineup(s, t);
}

// ------------------------------------------------------------------ playoffs
static int seedOf(const State& s, int team) {
    for (int i = 0; i < PLAYOFF_TEAMS; ++i) if (s.seeds[i] == team) return i;
    return 99;
}

static void beginPlayoffs(State& s) {
    uint8_t order[TEAMS];
    sortedStandings(s, order);
    for (int i = 0; i < PLAYOFF_TEAMS; ++i) s.seeds[i] = order[i];
    static const int PAIRS[8][2] = {{0, 15}, {7, 8}, {4, 11}, {3, 12}, {2, 13}, {5, 10}, {6, 9}, {1, 14}};
    memset(s.pr, 0, sizeof(s.pr));
    for (int i = 0; i < 8; ++i) {
        s.pr[0][i].hi = s.seeds[PAIRS[i][0]];
        s.pr[0][i].lo = s.seeds[PAIRS[i][1]];
    }
    s.phase = PH_PLAYOFFS;
    s.playoffRound = 0;
    s.playoffDay = 0;
    bool in = false;
    for (int i = 0; i < PLAYOFF_TEAMS; ++i) if (s.seeds[i] == s.userTeam) in = true;
    s.userEliminated = in ? 0 : 1;
}

static void advancePlayoffs(State& s) {
    int r = s.playoffRound;
    for (int i = 0; i < numSeries(r); ++i) if (!seriesDone(s.pr[r][i])) return;
    for (int i = 0; i < numSeries(r); ++i) {
        const Series& sr = s.pr[r][i];
        int loser = seriesWinner(sr) == sr.hi ? sr.lo : sr.hi;
        if (loser == s.userTeam) s.userEliminated = 1;
    }
    if (r == PLAYOFF_ROUNDS - 1) {
        s.champion = (uint8_t)seriesWinner(s.pr[r][0]);
        s.phase = PH_CHAMPION;
        return;
    }
    for (int i = 0; i < numSeries(r + 1); ++i) {
        int a = seriesWinner(s.pr[r][2 * i]), b = seriesWinner(s.pr[r][2 * i + 1]);
        Series& n = s.pr[r + 1][i];
        bool aBetter = seedOf(s, a) < seedOf(s, b);
        n.hi = (uint8_t)(aBetter ? a : b);
        n.lo = (uint8_t)(aBetter ? b : a);
        n.wHi = n.wLo = 0;
    }
    s.playoffRound = (uint8_t)(r + 1);
}

// ------------------------------------------------------------------ days
static void endOfDay(State& s) {
    // recovery between games (a bye day is a full rest day)
    for (int i = 0; i < roster::LEAGUE_SIZE; ++i) s.energy[i] = (uint8_t)clampi(s.energy[i] + 22, 0, 100);
    if (s.phase == PH_REGULAR) {
        ++s.round;
        if (s.round % 15 == 0 && s.round < ROUNDS) progression(s, 1, 0xA11CE + s.round + s.season * 131u);
        if (s.round >= ROUNDS) beginPlayoffs(s);
    } else if (s.phase == PH_PLAYOFFS) {
        ++s.playoffDay;
        advancePlayoffs(s);
    }
}

void simDay(State& s, bool simUser) {
    if (s.phase == PH_REGULAR) {
        for (int k = 0; k < GAMES_PER_ROUND; ++k) {
            Game& G = s.sched[s.round][k];
            if (G.flags & GF_PLAYED) continue;
            bool user = G.home == s.userTeam || G.away == s.userTeam;
            if (user && !simUser) continue;
            GameResult res;
            simulateGame(s, G.home, G.away, mix(s.seed, (uint32_t)(s.season * 100000 + s.round * 64 + k)), res);
            applyResult(s, res, false);
        }
    } else if (s.phase == PH_PLAYOFFS) {
        int r = s.playoffRound;
        for (int i = 0; i < numSeries(r); ++i) {
            Series& sr = s.pr[r][i];
            if (seriesDone(sr)) continue;
            int g = sr.wHi + sr.wLo;
            int home = g == 1 ? sr.lo : sr.hi, away = g == 1 ? sr.hi : sr.lo;
            bool user = home == s.userTeam || away == s.userTeam;
            if (user && !simUser) continue;
            // the user's game of the day was already recorded if it was played
            GameResult res;
            simulateGame(s, home, away, mix(s.seed, (uint32_t)(s.season * 7919 + 50000 + r * 997 + i * 31 + g)), res);
            applyResult(s, res, false);
        }
    } else {
        return;
    }
    endOfDay(s);
}

void recordPlayedGame(State& s, const game::Match& m) {
    GameResult g;
    memset(&g, 0, sizeof(g));
    g.home = m.cfg.home;
    g.away = m.cfg.away;
    g.score[0] = m.score[0];
    g.score[1] = m.score[1];
    g.ot = m.quarter > 4;
    for (int t = 0; t < 2; ++t) {
        int n = 0;
        for (int i = 0; i < game::MAX_ROSTER && n < PER_TEAM; ++i) {
            const game::GPlayer& p = m.pl[game::playerId(t, i)];
            if (!p.active || !p.info) continue;
            int li = (int)(p.info - s.league);
            if (li < 0 || li >= roster::LEAGUE_SIZE) continue;      // never true: the match used this league
            BoxLine& b = g.box[t][n];
            b.slot = (uint8_t)(li % PER_TEAM);
            b.sec = p.box.sec;
            b.pts = p.box.pts; b.fgm = p.box.fgm; b.fga = p.box.fga; b.tpm = p.box.tpm; b.tpa = p.box.tpa;
            b.ftm = p.box.ftm; b.fta = p.box.fta; b.oreb = p.box.oreb; b.dreb = p.box.dreb; b.ast = p.box.ast;
            b.stl = p.box.stl; b.blk = p.box.blk; b.tov = p.box.tov; b.pf = p.box.pf;
            b.started = p.started;
            g.energyEnd[t][n] = (uint8_t)clampf(p.energy, 0, 100);
            ++n;
        }
        g.n[t] = n;
    }
    applyResult(s, g, true);
    simDay(s, false);
}

void startNextSeason(State& s) {
    // offseason: everyone ages a year and develops (or declines)
    for (int i = 0; i < roster::LEAGUE_SIZE; ++i) {
        roster::Player& p = s.league[i];
        if (p.age < 40) ++p.age;
        if (p.potential < p.ovr) p.potential = p.ovr;
    }
    progression(s, 2, 0x0FF5EA5u + s.season);
    ++s.season;
    s.seed = mix(s.seed, s.season);
    s.phase = PH_REGULAR;
    s.round = 0;
    s.playoffRound = 0;
    s.playoffDay = 0;
    s.champion = 0;
    s.userEliminated = 0;
    s.hasLast = 0;
    memset(s.rec, 0, sizeof(s.rec));
    memset(s.ps, 0, sizeof(s.ps));
    memset(s.pr, 0, sizeof(s.pr));
    for (int i = 0; i < roster::LEAGUE_SIZE; ++i) s.energy[i] = 100;
    generateSchedule(s);
}

// ------------------------------------------------------------------ persistence
static const char* FILE_BASE = "rh45fran";

bool saveState(const State& s) { return save::write(FILE_BASE, "FRAN", VERSION, &s, sizeof(State)) == save::OK; }

int loadState(State& s) {
    save::Result r = save::read(FILE_BASE, "FRAN", VERSION, &s, sizeof(State));
    if (r == save::OK) {
        // sanity: a valid CRC with impossible contents is still rejected
        if (s.userTeam >= TEAMS || s.phase > PH_CHAMPION || s.round > ROUNDS || s.playoffRound >= PLAYOFF_ROUNDS) return save::CORRUPT;
        for (int i = 0; i < roster::LEAGUE_SIZE; ++i)
            if (s.league[i].flags & roster::PF_LEBON) return save::CORRUPT;
    }
    return r;
}

bool hasSave() { return save::exists(FILE_BASE); }
void eraseSave() { save::erase(FILE_BASE); }

} // namespace franchise
