// RetroHoops45 - real-time soft-body basketball net
//
// 12 loops around the rim x 7 knot rings, tied in the classic diamond pattern:
// every knot hangs from the two nearest knots of the ring above, and the
// bottom ring is cinched by its own cords. The cords are slightly elastic
// ropes (they pull when stretched and go slack when compressed). The net hangs
// under gravity alone; its rest shape is the settled hang.
//
// Integration is position Verlet at 240 Hz (4 sub-steps per 60 Hz tick, the
// ball's own physics rate) with light air drag. Each sub-step relaxes the cords
// 4 times with an exact length projection, so the net swings, ripples and
// snaps back the way a nylon net does instead of easing back to a fixed shape.
// The ball collides with every knot and with the middle of every cord, and
// the momentum the net takes is removed from the ball.
//
// The solver runs in 32-bit fixed point (Q20 metres relative to the rim
// centre, 64-bit products, no division in the cord loop), because the
// calculator's ARM9 has no floating-point unit. pos[] is a float mirror of
// the knots for rendering and tests. A settled net sleeps until the ball, the
// rim or a dunk disturbs it.
#pragma once
#include <stdint.h>
#include "../engine/math3d.h"

namespace phys { struct BallState; }

namespace net {

constexpr int COLS = 12;          // loops on the rim (a regulation net has 12)
constexpr int RINGS = 7;          // ring 0 = tied to the rim hooks
constexpr int NODES = COLS * RINGS;
constexpr int MAX_CONS = COLS * (RINGS - 1) * 2 + COLS;
constexpr float LENGTH = 0.45f;   // hang depth of the settled net (m)
constexpr float BOTTOM_R = 0.150f;   // bottom opening of the knot layout (settles ~0.14)
constexpr int SUBSTEPS = 4;
constexpr int ITERATIONS = 4;

struct Net {
    int32_t q[NODES][3];           // knots, Q20 metres relative to the rim centre
    int32_t qp[NODES][3];          // previous sub-step (Verlet velocity = q - qp)
    m3d::Vec3 pos[NODES];          // world-space mirror of q
    m3d::Vec3 rest[NODES];         // settled hang, world space
    uint8_t ca[MAX_CONS];          // cord endpoints (ca is the upper knot)
    uint8_t cb[MAX_CONS];
    int64_t r2[MAX_CONS];          // rest length squared, Q40 m^2
    int32_t inv[MAX_CONS];         // 2^46 / (r2 >> 8): turns stretch into a Q16 ratio
    int ncons = 0;
    m3d::Vec3 center;              // rim centre
    int32_t boardX = 0;            // backboard plane (relative x, Q20, signed toward the board)
    int32_t boardY = 0;            // knots above this (relative y) can reach the board
    int32_t hingeX = 0;            // breakaway hinge at the board (relative x, Q20)
    float flex = 0;                // rim flex (rad, + = front of the rim dips)
    float flexVel = 0;
    int sleepTicks = 0;
    bool awake = false;
    float lastMotion = 0;          // largest knot movement of the last sub-step (m)
    uint32_t rng = 1;
};

void init(Net& n, const m3d::Vec3& rimCenter);
// Advance one 60 Hz tick (4 sub-steps), colliding with the ball at
// interpolated positions between ballFrom and ball (the ball's end-of-tick
// state). Returns true if the ball touched the net.
bool step(Net& n, const m3d::Vec3& ballFrom, phys::BallState* ball);
// Rim was struck: the rim rings, the hooks jerk and the net jumps (impact in m/s)
void shake(Net& n, float impact);
// Dunk: the rim bends down and snaps back, hands drag the front cords down and out
void dunkPull(Net& n, const m3d::Vec3& handPos, float strength);
void wake(Net& n);
// Breakaway rim: a damped spring hinged at the board. Dunks bend it down and
// hard rim hits make it ring; the net's top loops ride on it.
float rimFlex(const Net& n);
// Distance of the lowest knot below the rim (settled ~ LENGTH)
float hangDepth(const Net& n);
// Max displacement of any knot from its settled position
float maxDeviation(const Net& n);

} // namespace net
