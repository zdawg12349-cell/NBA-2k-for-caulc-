// RetroHoops45 - real-time basketball net (Verlet cloth)
//
// 12 cords around the rim x 5 knot rings, connected in the classic diamond
// pattern (every knot hangs from the two nearest knots of the ring above).
// Integration: position Verlet with damping, distance constraints solved with
// Jakobsen's square-root-free approximation, a weak pull toward the rest shape
// so the net settles, and sphere collision against the ball with momentum fed
// back into the ball. The net sleeps when settled and the ball is away.
#pragma once
#include <stdint.h>
#include "../engine/math3d.h"

namespace phys { struct BallState; }

namespace net {

constexpr int COLS = 12;
constexpr int RINGS = 5;          // ring 0 = attached to the rim hooks
constexpr int NODES = COLS * RINGS;
constexpr float LENGTH = 0.45f;   // rest depth of the net (m)
constexpr float BOTTOM_R = 0.135f;

struct Net {
    m3d::Vec3 pos[NODES];
    m3d::Vec3 prev[NODES];
    m3d::Vec3 rest[NODES];
    uint8_t ca[COLS * RINGS * 3];  // constraint endpoints
    uint8_t cb[COLS * RINGS * 3];
    float clen2[COLS * RINGS * 3]; // rest length squared
    int ncons = 0;
    m3d::Vec3 center;              // rim centre
    int sleepTicks = 0;
    bool awake = false;
    float lastMotion = 0;
    uint32_t rng = 1;
};

void init(Net& n, const m3d::Vec3& rimCenter);
// Advance one 60 Hz tick (2 internal sub-steps), colliding with the ball at
// interpolated positions between ballFrom and ball (the ball's end-of-tick
// state). Returns true if the ball touched the net.
bool step(Net& n, const m3d::Vec3& ballFrom, phys::BallState* ball);
// Rim was struck: shake the net (impact in m/s)
void shake(Net& n, float impact);
// Dunk: hands drag the front cords down and the ball is forced through
void dunkPull(Net& n, const m3d::Vec3& handPos, float strength);
void wake(Net& n);
// Distance of the lowest node below the rim (for tests: settled ~ LENGTH)
float hangDepth(const Net& n);
// Max displacement of any node from its rest position
float maxDeviation(const Net& n);

} // namespace net
