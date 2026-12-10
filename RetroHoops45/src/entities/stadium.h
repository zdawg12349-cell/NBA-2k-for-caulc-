// RetroHoops45 - arena: procedural court texture, stands, courtside furniture, crowd
#pragma once
#include <stdint.h>
#include "../engine/renderer.h"

namespace stadium {

enum Quality { Q_LOW = 0, Q_MEDIUM = 1, Q_HIGH = 2 };

// Build everything for a game hosted by homeTeam (away team colours a few fans).
bool build(int homeTeam, int awayTeam, int quality);
void release();

// Draw floor, stands, furniture (static) and the crowd.
void renderFloor();
void renderStatic();
void renderCrowd(float time);

// Crowd reactions (cheap, deterministic animation patterns)
enum React { R_NONE = 0, R_CLAP, R_CHEER, R_DUNK, R_BIGSHOT, R_DEFENSE };
void crowdReact(int type, int favourTeamSide /*0 home,1 away,-1 none*/);
void update(float dt);
float excitement();

// Memory accounting (reported in PERFORMANCE.md / benchmarks)
uint32_t crowdMemoryBytes();
uint32_t crowdCount();
uint32_t textureMemoryBytes();

const gfx::FloorTexture& floorTexture();
// Shared static material table (wood, seats, LED colours...)
gfx::MatTable materials();

} // namespace stadium
