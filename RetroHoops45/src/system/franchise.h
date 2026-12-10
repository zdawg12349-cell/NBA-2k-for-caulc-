// RetroHoops45 - Franchise mode
//
// 45 teams, deterministic double round-robin (circle method; one team has a
// bye each round): 90 rounds, 88 games per team. The user's games are played
// with the full match engine (always 4-minute quarters, 45-second halftime);
// every other game is resolved by a possession-level simulation driven by the
// same 15 player attributes. Top 16 records make the playoffs: best-of-3
// series, higher seed at home in games 1 and 3. LEBON never exists here: the
// franchise league is a copy of the generated league array, which never
// contains him.
#pragma once
#include <stdint.h>
#include "teams/roster.h"

namespace game { struct Match; }

namespace franchise {

constexpr int TEAMS = roster::NUM_TEAMS;
constexpr int ROUNDS = 90;
constexpr int GAMES_PER_ROUND = TEAMS / 2;          // 22 (one bye)
constexpr int GAMES_PER_TEAM = 88;
constexpr int PLAYOFF_TEAMS = 16;
constexpr int PLAYOFF_ROUNDS = 4;
constexpr int SERIES_WINS = 2;                       // best of 3
constexpr float QUARTER_SEC = 240.0f;               // always 4-minute quarters
constexpr float HALFTIME_SEC = 45.0f;               // always 45 s
constexpr uint16_t VERSION = 1;

enum Phase : uint8_t { PH_REGULAR, PH_PLAYOFFS, PH_CHAMPION };
enum GameFlags : uint8_t { GF_PLAYED = 1, GF_OT = 2, GF_USER = 4 };

struct Game { uint8_t home, away, hs, as, flags; };

struct TeamRec {
    uint8_t w, l, hw, hl, aw, al;
    int8_t streak;                 // +n wins / -n losses
    uint8_t pad;
    uint16_t pf, pa;               // points for / against
    uint16_t fgm, fga, tpm, tpa, ftm, fta, reb, ast, stl, blk, tov;
};

struct PStat {
    uint16_t gp, gs;
    uint32_t sec;
    uint16_t pts, oreb, dreb, ast, stl, blk, tov, pf, fgm, fga, tpm, tpa, ftm, fta;
};

struct Series { uint8_t hi, lo, wHi, wLo; };        // team indices (hi = better seed)

struct State {
    uint16_t season;
    uint8_t userTeam;
    uint8_t difficulty;
    uint8_t phase;
    uint8_t playoffRound;          // 0..3 while in the playoffs
    uint16_t round;                // regular-season round 0..ROUNDS-1
    uint32_t seed;
    uint8_t champion;              // valid in PH_CHAMPION
    uint8_t userEliminated;
    uint16_t playoffDay;
    roster::Player league[roster::LEAGUE_SIZE];
    uint8_t order[TEAMS][roster::PER_TEAM];   // lineup order: league slots, starters first
    uint8_t energy[roster::LEAGUE_SIZE];      // fatigue carried between games (0..100)
    Game sched[ROUNDS][GAMES_PER_ROUND];
    uint8_t bye[ROUNDS];
    TeamRec rec[TEAMS];
    PStat ps[roster::LEAGUE_SIZE];
    uint8_t seeds[PLAYOFF_TEAMS];             // team index by seed (0 = #1)
    Series pr[PLAYOFF_ROUNDS][PLAYOFF_TEAMS / 2];
    uint8_t lastHome, lastAway, lastHs, lastAs; // last user result (for the hub)
    uint8_t hasLast;
    uint8_t reserved[15];
};

// Result of one simulated or played game (box scores for both teams).
struct BoxLine {
    uint8_t slot;                  // league slot of the player on his team
    uint16_t sec;
    uint8_t pts, fgm, fga, tpm, tpa, ftm, fta, oreb, dreb, ast, stl, blk, tov, pf;
    bool started;
};
struct GameResult {
    int home, away;
    int score[2];
    bool ot;
    int n[2];
    BoxLine box[2][roster::PER_TEAM];
    uint8_t energyEnd[2][roster::PER_TEAM];   // by league slot
};

// ---- lifecycle
void create(State& s, int userTeam, int difficulty, uint32_t seed);
void generateSchedule(State& s);
void startNextSeason(State& s);

// ---- the current day
// The user's game today: true with home/away set; false = user has a bye or
// is out of the playoffs (the day can still be simulated).
bool userGameToday(const State& s, int* home, int* away);
// Simulate every remaining game of the day (the user's too when simUser) and advance.
void simDay(State& s, bool simUser);
// Record a game the user played with the match engine, then sim the rest of the day.
void recordPlayedGame(State& s, const game::Match& m);
bool seasonOver(const State& s);
const char* dayLabel(const State& s, char* buf, int len);   // "ROUND 12/90", "QUARTERFINALS G2"

// ---- simulation (exposed for tests)
void simulateGame(const State& s, int home, int away, uint32_t seed, GameResult& out);
void applyResult(State& s, const GameResult& r, bool userPlayed);

// ---- views
int sortedStandings(const State& s, uint8_t* out);           // all 45, best first
float winPct(const TeamRec& r);
int teamGamesPlayed(const State& s, int team);
const char* roundName(int playoffRound);
// Lineup helpers for the match engine: league slot order and start energy for a team.
void lineupFor(const State& s, int team, uint8_t* order8, uint8_t* energy8);
void swapLineup(State& s, int team, int a, int b);           // positions in the order list
void autoLineup(State& s, int team);                         // best players start by position

// ---- persistence (save.h, A/B slots)
bool saveState(const State& s);
int loadState(State& s);                                      // save::Result
bool hasSave();
void eraseSave();

// ---- integrity checks (tests)
bool scheduleValid(const State& s, char* why, int whyLen);

} // namespace franchise
