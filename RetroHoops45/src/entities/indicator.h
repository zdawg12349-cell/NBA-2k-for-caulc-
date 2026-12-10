// RetroHoops45 - player indicator: a glowing ring on the floor around a
// player's feet (gold under the ball handler, cyan under the player you
// control when someone else has the ball), with a chevron that points where
// the player is facing. Flat fixed-point meshes drawn as floor decals.
#pragma once
#include "../engine/math3d.h"

namespace indicator {

enum Kind { K_BALL = 0, K_USER = 1, KINDS };

// Build the ring meshes (in the per-match arena, after hoop::build)
void build();
// feet = player's floor position, facing = rotY angle, scale = body scale, t = game time (s)
void draw(const m3d::Vec3& feet, float facing, float scale, int kind, float t);

} // namespace indicator
