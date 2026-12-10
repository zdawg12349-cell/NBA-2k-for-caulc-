// RetroHoops45 - 45-team league database
#pragma once
#include <stdint.h>
#include "../generated/teams_data.h"

namespace teams {

constexpr int NUM_TEAMS = 45;
constexpr int CAKERS = 0;    // team index of the Cakers

struct RGB { uint8_t r, g, b; };

const TeamDef& def(int team);
const char* abbr(int team);
const char* name(int team);   // nickname, e.g. "CAKERS"
const char* city(int team);
RGB primary(int team);
RGB secondary(int team);
RGB accent(int team);
uint16_t color565(RGB c);
const char* styleName(int style);

// Team uniform: home (primary jersey) or away (light/alternate jersey).
struct Uniform { RGB jersey, trim, shorts, shortsTrim, socks, shoes, number; };
Uniform uniform(int team, bool home);
// Pick a uniform pairing with enough contrast between the two teams.
void chooseUniforms(int homeTeam, int awayTeam, bool* homeUsesHome, bool* awayUsesHome);

// Procedural emblem: (u,v) in [-1,1] (v up). Returns 0 = transparent,
// 1 = primary, 2 = secondary, 3 = accent, 4 = white.
int emblemSample(int emblem, float u, float v);
// Draw the team emblem into the current raster target (2D, no depth)
void drawEmblem2D(int team, int cx, int cy, int radius);

} // namespace teams
