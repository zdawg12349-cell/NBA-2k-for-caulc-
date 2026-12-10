// RetroHoops45 - deterministic player generation
#include "roster.h"
#include "teams.h"
#include "../generated/names_data.h"
#include "../entities/player_model.h"
#include <string.h>

namespace roster {

static const char* const POS_NAMES[NUM_POS] = {"PG", "SG", "SF", "PF", "C"};
const char* posName(int p) { return (p >= 0 && p < NUM_POS) ? POS_NAMES[p] : "?"; }

static const char* const ATTR_NAMES[NUM_ATTR] = {"SPD", "ACC", "HND", "3PT", "MID", "LAY", "DNK", "PAS",
                                                 "STL", "BLK", "REB", "DEF", "STA", "JMP", "STR"};
const char* attrName(int a) { return (a >= 0 && a < NUM_ATTR) ? ATTR_NAMES[a] : "?"; }

// attribute offsets per position (relative to the player's overall target)
static const int8_t TEMPLATE[NUM_POS][NUM_ATTR] = {
    // SPD ACC HND 3PT MID LAY DNK PAS STL BLK REB DEF STA JMP STR
    {12, 12, 14, 4, 2, 2, -16, 14, 6, -18, -16, 0, 4, -2, -14},   // PG
    {8, 8, 6, 10, 6, 2, -4, 2, 4, -12, -10, 0, 2, 2, -8},         // SG
    {4, 4, 0, 2, 4, 6, 4, -2, 2, -4, -2, 4, 2, 6, 0},             // SF
    {-4, -4, -8, -6, 0, 4, 8, -6, -4, 6, 10, 4, 0, 4, 10},        // PF
    {-10, -10, -16, -20, -6, 6, 12, -8, -8, 14, 16, 6, -2, 2, 16}, // C
};
static const uint8_t HEIGHT_MIN[NUM_POS] = {183, 192, 198, 203, 208};
static const uint8_t HEIGHT_RANGE[NUM_POS] = {10, 8, 8, 8, 11};

// overall weights per position (sum 100)
static const uint8_t WEIGHT[NUM_POS][NUM_ATTR] = {
    {10, 8, 14, 10, 8, 8, 1, 14, 6, 1, 2, 7, 5, 3, 3},
    {9, 8, 9, 14, 11, 8, 3, 6, 6, 2, 3, 8, 5, 4, 4},
    {7, 7, 6, 9, 9, 9, 6, 5, 6, 4, 6, 9, 5, 6, 6},
    {5, 5, 3, 5, 8, 9, 9, 4, 4, 8, 12, 9, 5, 6, 8},
    {4, 4, 2, 2, 5, 9, 11, 3, 3, 12, 15, 10, 5, 5, 10},
};

struct Rng {
    uint32_t s;
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    int range(int n) { return (int)(next() % (uint32_t)n); }
    int noise(int amp) { return range(2 * amp + 1) - amp; }
};

uint8_t computeOverall(const Player& p) {
    int sum = 0;
    for (int a = 0; a < NUM_ATTR; ++a) sum += WEIGHT[p.pos][a] * p.attr[a];
    int ovr = sum / 100;
    // elite skills lift the overall a little (stars)
    int top = 0;
    for (int a = 0; a < NUM_ATTR; ++a) if (WEIGHT[p.pos][a] >= 9 && p.attr[a] > top) top = p.attr[a];
    ovr += (top - ovr) / 8;
    return (uint8_t)(ovr < 30 ? 30 : (ovr > 99 ? 99 : ovr));
}

static void styleMods(int style, int8_t* m) {
    memset(m, 0, NUM_ATTR);
    switch (style) {
    case STYLE_THREE: m[A_THREE] = 8; m[A_MID] = 3; m[A_DUNK] = -3; m[A_STRENGTH] = -2; break;
    case STYLE_POWER: m[A_STRENGTH] = 7; m[A_REBOUND] = 6; m[A_DUNK] = 5; m[A_THREE] = -5; m[A_SPEED] = -2; break;
    case STYLE_PACE: m[A_SPEED] = 6; m[A_ACCEL] = 6; m[A_STAMINA] = 7; m[A_STRENGTH] = -3; break;
    case STYLE_DEFENSE: m[A_DEFENSE] = 8; m[A_STEAL] = 5; m[A_BLOCK] = 5; m[A_THREE] = -3; m[A_MID] = -2; break;
    case STYLE_SLASH: m[A_LAYUP] = 7; m[A_DUNK] = 6; m[A_HANDLE] = 4; m[A_SPEED] = 3; m[A_THREE] = -4; break;
    default: m[A_PASS] = 3; m[A_MID] = 2; break;
    }
}

void generateLeague(Player* out, uint32_t seed) {
    Rng r; r.s = seed ? seed : 1;
    for (int t = 0; t < NUM_TEAMS; ++t) {
        const TeamDef& td = teams::def(t);
        int8_t sm[NUM_ATTR];
        styleMods(td.style, sm);
        int star = r.range(5);                      // franchise player slot
        uint8_t usedNum[100] = {0};
        for (int s = 0; s < PER_TEAM; ++s) {
            Player& p = out[index(t, s)];
            memset(&p, 0, sizeof(p));
            p.team = (uint8_t)t;
            static const uint8_t BENCH_POS[3] = {SG, SF, C};
            p.pos = (uint8_t)(s < 5 ? s : BENCH_POS[s - 5]);
            if (s >= 5 && r.range(3) == 0) p.pos = (uint8_t)(s == 5 ? PG : (s == 6 ? PF : PF));
            int target = td.level - 4 + r.noise(3);
            if (s == star) target += 7;
            if (s >= 5) target -= 7 + r.range(5);
            for (int a = 0; a < NUM_ATTR; ++a) {
                int v = target + TEMPLATE[p.pos][a] + sm[a] + r.noise(7);
                if (a == A_THREE || a == A_MID || a == A_LAYUP) v += (a == A_THREE ? td.off : td.off / 2);
                if (a == A_DEFENSE || a == A_STEAL || a == A_BLOCK) v += td.def;
                p.attr[a] = (uint8_t)(v < 25 ? 25 : (v > 99 ? 99 : v));
            }
            p.ovr = computeOverall(p);
            p.height = (uint8_t)(HEIGHT_MIN[p.pos] + r.range(HEIGHT_RANGE[p.pos]) - 150);
            p.age = (uint8_t)(20 + r.range(15));
            p.potential = (uint8_t)(p.ovr + (p.age < 25 ? 3 + r.range(9) : r.range(4)));
            if (p.potential > 99) p.potential = 99;
            // unique jersey number on the team
            int num;
            do { num = r.range(56); } while (usedNum[num]);
            usedNum[num] = 1;
            p.number = (uint8_t)num;
            // names: deterministic, avoid exact duplicates in the league
            for (int tries = 0; tries < 40; ++tries) {
                const char* f = FIRST_NAMES[r.range(NUM_FIRST_NAMES)];
                const char* l = LAST_NAMES[r.range(NUM_LAST_NAMES)];
                bool dup = false;
                for (int q = 0; q < index(t, s) && !dup; ++q)
                    dup = !strcmp(out[q].first, f) && !strcmp(out[q].last, l);
                strncpy(p.first, f, sizeof(p.first) - 1);
                strncpy(p.last, l, sizeof(p.last) - 1);
                if (!dup) break;
            }
            // appearance
            p.skin = (uint8_t)r.range(pmodel::SKIN_TONES);
            p.hairColor = (uint8_t)(p.skin >= 3 ? (r.range(5) == 0 ? 1 : 0) : r.range(5));
            p.hair = (uint8_t)r.range(pmodel::H_COUNT);
            p.build = (uint8_t)(p.pos >= PF ? (r.range(3) ? pmodel::B_STRONG : pmodel::B_NORMAL)
                                           : (r.range(3) == 0 ? pmodel::B_SLIM : pmodel::B_NORMAL));
            if (r.range(7) == 0) p.flags |= PF_HEADBAND;
            if (r.range(6) == 0) p.flags |= PF_SLEEVE;
            if (r.range(9) == 0) p.flags |= PF_LEFTY;
        }
    }
}

static const Player LEBON = {
    "", "LEBON", SF, 45, 206 - 150, 29,
    // SPD ACC HND 3PT MID LAY DNK PAS STL BLK REB DEF STA JMP STR
    {94, 93, 95, 99, 99, 99, 99, 96, 90, 88, 92, 93, 99, 97, 96},
    99, 99, pmodel::B_STRONG, pmodel::H_BUZZ, 3, 0, PF_HEADBAND | PF_LEBON, 0,
};

const Player& lebon() { return LEBON; }
bool isLebon(const Player* p) { return p == &LEBON; }

} // namespace roster
