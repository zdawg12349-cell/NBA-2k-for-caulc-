// RetroHoops45 - basketball physics
//
// Fixed 60 Hz game tick, ball integrated with 4 sub-steps (240 Hz):
//   gravity, quadratic air drag, Magnus lift from spin, and impulse-based
//   contacts (restitution + Coulomb friction coupled to spin, hollow-sphere
//   inertia) against the floor, the torus-shaped rims, the backboards (boxes),
//   rim brackets, the support arms/stanchions and the arena walls.
// A basket only counts when the ball centre crosses the rim plane downward
// inside the ring and then continues down into the net (ScoreTracker).
#pragma once
#include <stdint.h>
#include "../engine/math3d.h"

namespace net { struct Net; }

namespace phys {

constexpr float TICK = 1.0f / 60.0f;
constexpr int SUBSTEPS = 4;
constexpr float SUB_DT = TICK / SUBSTEPS;
constexpr float GRAVITY = 9.81f;
constexpr float DRAG_K = 0.0206f;    // 0.5*rho*Cd*A/m  (Cd 0.47, A 0.0452 m^2, m 0.62 kg)
constexpr float MAGNUS_K = 0.0045f;  // lift per (rad/s * m/s)
constexpr float E_FLOOR = 0.79f;
constexpr float E_RIM = 0.58f;
constexpr float E_BOARD = 0.64f;
constexpr float MU_FLOOR = 0.55f;
constexpr float MU_RIM = 0.30f;
constexpr float MU_BOARD = 0.28f;

struct BallState {
    m3d::Vec3 pos, vel;
    m3d::Vec3 spin;            // angular velocity (rad/s), world space
};

enum Contact : uint8_t { C_FLOOR = 1, C_RIM = 2, C_BOARD = 4, C_NET = 8, C_SUPPORT = 16, C_WALL = 32 };

struct StepResult {
    uint8_t contacts = 0;      // OR of Contact during this tick
    int8_t rimHoop = -1;       // hoop whose rim/board was touched
    int8_t scoredHoop = -1;    // ball went through this hoop during this tick
    int8_t upThroughHoop = -1; // ball passed upward through a ring (violation)
    float rimImpact = 0;       // strongest normal speed into the rim (m/s)
    float boardImpact = 0;
    float floorImpact = 0;
    m3d::Vec3 floorPoint;      // last floor contact point
};

struct ScoreTracker {
    int8_t entered[2] = {0, 0};
    void reset() { entered[0] = entered[1] = 0; }
};

struct World {
    bool hoops = true;         // collide with rims/boards/supports
    bool walls = true;
    net::Net* nets[2] = {0, 0};// optional nets (two-way coupling)
};

// Advance one 60 Hz tick.
void step(BallState& b, ScoreTracker& st, const World& w, StepResult* res);
// One sub-step of free flight without any contacts (used by the solver).
void integrateFlight(BallState& b, float dt);

// --------------------------------------------------------------- shot solver
struct ShotPlan {
    m3d::Vec3 vel;             // launch velocity
    m3d::Vec3 spin;            // launch spin (backspin around the shot's side axis)
    float launchAngle = 0;
    float flightTime = 0;      // time until the ball descends through rim height
    bool scores = false;       // verified by a collision dry run
    bool valid = false;
};

// Velocity that sends a ball released at 'from' through the horizontal point
// 'target' (descending through target.y), with launch angle 'angle' (radians)
// and backspin 'backspin' (rad/s), using the exact in-game flight model.
bool solveLaunch(const m3d::Vec3& from, const m3d::Vec3& target, float angle, float backspin, ShotPlan* out);

// Full collision dry run (rims, boards, floor) for up to maxTime seconds:
// returns the hoop index scored (-1 none). touchedRim reports any rim/board hit.
int dryRun(const m3d::Vec3& from, const ShotPlan& p, float maxTime, bool* touchedRim);

// High level: plan a shot at 'hoop' from 'from'. make=true aims at the ring centre
// and searches arcs until the dry run confirms the make. make=false picks a miss
// of type missKind (0 front rim, 1 back rim, 2 left, 3 right, 4 short/airball)
// with severity 0..1 and confirms that the ball does NOT go in. 'bank' tries a
// glass-assisted path first (layups from the side). Returns false only if no
// valid trajectory exists (caller then falls back to a lob).
bool planShot(const m3d::Vec3& from, int hoop, bool make, float preferredAngle, int missKind,
              float severity, bool bank, ShotPlan* out);

} // namespace phys
