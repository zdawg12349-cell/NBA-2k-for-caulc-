// RetroHoops45 - players, attributes and the league player pool
//
// The league is ONE array of players (45 teams x 8); teams reference players by
// index, matches by pointer. Franchise mode mutates this same array (progression),
// Quick Play reads it. Lebon is a separate constant that only the Quick Play
// roster builder can insert into the Cakers' lineup.
#pragma once
#include <stdint.h>

namespace roster {

enum Pos { PG = 0, SG, SF, PF, C, NUM_POS };
const char* posName(int p);

enum AttrId {
    A_SPEED, A_ACCEL, A_HANDLE, A_THREE, A_MID, A_LAYUP, A_DUNK, A_PASS, A_STEAL,
    A_BLOCK, A_REBOUND, A_DEFENSE, A_STAMINA, A_JUMP, A_STRENGTH, NUM_ATTR
};
const char* attrName(int a);       // short, e.g. "SPD"

enum PlayerFlags : uint8_t { PF_HEADBAND = 1, PF_SLEEVE = 2, PF_LEFTY = 4, PF_LEBON = 8 };

struct Player {
    char first[12];
    char last[14];
    uint8_t pos;
    uint8_t number;
    uint8_t height;      // cm - 150
    uint8_t age;
    uint8_t attr[NUM_ATTR];
    uint8_t ovr;
    uint8_t potential;
    uint8_t build, hair, skin, hairColor;
    uint8_t flags;
    uint8_t team;        // league team index
};

constexpr int PER_TEAM = 8;
constexpr int NUM_TEAMS = 45;
constexpr int LEAGUE_SIZE = NUM_TEAMS * PER_TEAM;

// Deterministic league generation (same seed -> same league)
void generateLeague(Player* out, uint32_t seed);
uint8_t computeOverall(const Player& p);
// Player 'slot' of team t in a league array (slot 0..4 starters PG..C, 5..7 bench)
inline int index(int team, int slot) { return team * PER_TEAM + slot; }

// The one and only LEBON. Never part of any league array.
const Player& lebon();
bool isLebon(const Player* p);

// Default league seed used for new franchises and Quick Play
constexpr uint32_t DEFAULT_SEED = 0x45C0FFEEu;

} // namespace roster
