// RetroHoops45 - soft-body basketball net (fixed-point Verlet cloth)
#include "net.h"
#include "physics.h"
#include "court.h"

using namespace m3d;

namespace net {

// ---------------------------------------------------------------- tuning
static const float QF = 1048576.0f;            // Q20: 1 unit = 0.95 micrometre
static const float IQF = 1.0f / 1048576.0f;
static const float NDT = phys::TICK / (float)SUBSTEPS;
static const float DEPTH0 = 0.432f;             // depth of the knot layout before it settles
static const float STIFF = 1.0f;                // share of a cord's stretch removed per pass
static const int32_t CORD_DAMP_Q8 = 224;        // rope friction: share of a hard yank not returned as speed (/256)
static const int32_t QDRAG_Q8 = 256;            // quadratic air drag of the cords (1/m, Q8)
static const int32_t KICK_Q8 = 128;             // share of the ball's push that becomes knot speed (/256)
static const uint32_t FRICTION_U = 1311;        // u = 0.02 (1 % stretch)
static const int32_t MAX_STEP = (int32_t)(9.0f / 240.0f * 1048576.0f); // knot speed limit (9 m/s)
static const int32_t DRAG_Q16 = 300;            // velocity lost to air drag per sub-step (0.46 %)
static const int32_t SETTLE_DRAG_Q16 = 9000;    // heavy damping used only to pre-settle the hang
static const float NODE_MASS_RATIO = 0.0040f;   // knot mass / ball mass (84 knots ~ 0.2 kg)
static const float NODE_R = 0.012f;             // cord thickness margin
static const float MAX_BALL_DV = 2.5f;          // most speed the net can take off the ball per tick
static const float RIM_W = 2.0f * 3.14159265f * 4.5f;   // breakaway rim: 4.5 Hz spring
static const float RIM_ZETA = 0.16f;            // lightly damped: it rings a few times

static const int32_t GRAV_Q = (int32_t)(phys::GRAVITY * NDT * NDT * 1048576.0f + 0.5f); // per sub-step, Q20
static const int32_t TOP_Y = -(int32_t)(0.010f * 1048576.0f);   // knots stay below the ring
static const int32_t SLEEP_MOTION = (int32_t)(0.00030f * 1048576.0f);

// Exact length projection as a table: a cord stretched to d = r*sqrt(1+u)
// moves each end by d * (1 - 1/sqrt(1+u)) / 2. u in [0, 4] in steps of 1/16.
static const int F_STEPS = 64;
static int32_t s_f[F_STEPS + 2];
static int32_t s_shape[NODES][3];               // settled hang (same for every hoop)
static bool s_ready = false;

static float frand(Net& n) {
    n.rng = n.rng * 1664525u + 1013904223u;
    return (float)((n.rng >> 9) & 0x3FFF) / 16383.0f * 2.0f - 1.0f;
}

static uint32_t isqrt32(uint32_t v) {
    uint32_t r = 0, bit = 1u << 30;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
        bit >>= 2;
    }
    return r;
}

static void buildTable() {
    for (int k = 0; k <= F_STEPS; ++k) {
        float u = (float)k / 16.0f;
        s_f[k] = (int32_t)(STIFF * 0.5f * (1.0f - 1.0f / fsqrt(1.0f + u)) * 65536.0f + 0.5f);
    }
    s_f[F_STEPS + 1] = s_f[F_STEPS];
}

// ---------------------------------------------------------------- solver
static void integrate(Net& n, int32_t drag) {
    const int32_t g = GRAV_Q;
    for (int i = COLS; i < NODES; ++i) {
        int32_t* q = n.q[i];
        int32_t* p = n.qp[i];
        // air drag: linear plus quadratic (thin cords are light for their area)
        int32_t sp = 0;
        for (int c = 0; c < 3; ++c) { int32_t v = q[c] - p[c]; sp += v < 0 ? -v : v; }
        int32_t dr = drag + ((QDRAG_Q8 * (sp > MAX_STEP * 2 ? MAX_STEP * 2 : sp)) >> 12);
        if (dr > 16384) dr = 16384;
        for (int c = 0; c < 3; ++c) {
            int32_t cur = q[c];
            int32_t v = cur - p[c];
            if (v > MAX_STEP) v = MAX_STEP; else if (v < -MAX_STEP) v = -MAX_STEP;
            v -= (v * dr + 32768) >> 16;
            p[c] = cur;
            q[c] = cur + v;
        }
        q[1] -= g;
    }
}

static void satisfy(Net& n) {
    for (int k = 0; k < n.ncons; ++k) {
        const int a = n.ca[k], b = n.cb[k];
        int32_t* qa = n.q[a];
        int32_t* qb = n.q[b];
        const int32_t dx = qb[0] - qa[0], dy = qb[1] - qa[1], dz = qb[2] - qa[2];
        const int64_t d2 = (int64_t)dx * dx + (int64_t)dy * dy + (int64_t)dz * dz;
        const int64_t diff = d2 - n.r2[k];
        if (diff <= 0) continue;                      // ropes go slack under compression
        int32_t f;
        uint32_t u;                                   // (d^2 - r^2) / r^2, Q16
        if (diff >= (n.r2[k] << 2)) { f = s_f[F_STEPS]; u = 4u << 16; }
        else {
            u = (uint32_t)(((int64_t)(int32_t)(diff >> 8) * n.inv[k]) >> 30);
            const uint32_t idx = u >> 12, frac = u & 4095;
            f = s_f[idx] + (((s_f[idx + 1] - s_f[idx]) * (int32_t)frac) >> 12);
        }
        const int32_t cx = (int32_t)(((int64_t)dx * f) >> 16);
        const int32_t cy = (int32_t)(((int64_t)dy * f) >> 16);
        const int32_t cz = (int32_t)(((int64_t)dz * f) >> 16);
        if (a < COLS) {                               // ring 0 is tied to the rim hooks
            qb[0] -= cx << 1; qb[1] -= cy << 1; qb[2] -= cz << 1;
        } else {
            qa[0] += cx; qa[1] += cy; qa[2] += cz;
            qb[0] -= cx; qb[1] -= cy; qb[2] -= cz;
        }
        // rope friction: a cord yanked past ~1 % stretch (a ball squeezing through,
        // a dunk) gives back only part of that energy, so the recoil pops the net
        // instead of flinging it. A hanging net never reaches this strain, so its
        // rest state is untouched.
        if (u > FRICTION_U) {
            const int32_t px = (cx * CORD_DAMP_Q8) >> 8, py = (cy * CORD_DAMP_Q8) >> 8, pz = (cz * CORD_DAMP_Q8) >> 8;
            int32_t* pb = n.qp[b];
            if (a < COLS) { pb[0] -= px << 1; pb[1] -= py << 1; pb[2] -= pz << 1; }
            else {
                int32_t* pa = n.qp[a];
                pa[0] += px; pa[1] += py; pa[2] += pz;
                pb[0] -= px; pb[1] -= py; pb[2] -= pz;
            }
        }
    }
}

// knots stay below the ring and in front of the backboard and its padding
static void clampSolids(Net& n) {
    const int32_t bx = n.boardX, by = n.boardY;
    for (int i = COLS; i < NODES; ++i) {
        int32_t* q = n.q[i];
        if (q[1] > TOP_Y) q[1] = TOP_Y;
        if (q[1] > by) {
            if (bx > 0) { if (q[0] > bx) q[0] = bx; }
            else if (q[0] < bx) q[0] = bx;
        }
    }
}

// Offset of length rr from the ball centre through point d (d2 = |d|^2, Q40)
static void pushOut(const Net& n, int i, int32_t dx, int32_t dy, int32_t dz, int64_t d2, int32_t rrQ, int32_t* o) {
    const int32_t dl = (int32_t)(isqrt32((uint32_t)(d2 >> 8)) << 4);   // Q20
    if (dl < 512) {
        // the knot sits on the ball centre: push it out sideways, away from the axis
        float rx = (float)n.q[i][0], rz = (float)n.q[i][2];
        float l = fsqrt(rx * rx + rz * rz);
        if (l < 1.0f) { rx = 1.0f; rz = 0; l = 1.0f; }
        o[0] = (int32_t)(rx / l * (float)rrQ); o[1] = 0; o[2] = (int32_t)(rz / l * (float)rrQ);
        return;
    }
    const uint32_t s = ((uint32_t)rrQ << 12) / (uint32_t)dl;           // Q12 scale >= 1
    o[0] = (int32_t)(((int64_t)dx * s) >> 12);
    o[1] = (int32_t)(((int64_t)dy * s) >> 12);
    o[2] = (int32_t)(((int64_t)dz * s) >> 12);
}

static bool collideBall(Net& n, const int32_t* bp, int32_t rrQ, int64_t* push) {
    const int64_t rr2 = (int64_t)rrQ * rrQ;
    bool hit = false;
    int32_t o[3];
    // knots
    for (int i = COLS; i < NODES; ++i) {
        int32_t* q = n.q[i];
        const int32_t dx = q[0] - bp[0]; if (dx >= rrQ || dx <= -rrQ) continue;
        const int32_t dy = q[1] - bp[1]; if (dy >= rrQ || dy <= -rrQ) continue;
        const int32_t dz = q[2] - bp[2]; if (dz >= rrQ || dz <= -rrQ) continue;
        const int64_t d2 = (int64_t)dx * dx + (int64_t)dy * dy + (int64_t)dz * dz;
        if (d2 >= rr2) continue;
        pushOut(n, i, dx, dy, dz, d2, rrQ, o);
        int32_t* p = n.qp[i];
        for (int c = 0; c < 3; ++c) {
            const int32_t m = bp[c] + o[c] - q[c];
            q[c] += m;
            p[c] += (m * (256 - KICK_Q8)) >> 8;      // the knot slides off the ball: part of the push is not kept as speed
            push[c] += m;
        }
        hit = true;
    }
    // cords: the middle of each cord is pushed out by moving both ends
    for (int k = 0; k < n.ncons; ++k) {
        const int a = n.ca[k], b = n.cb[k];
        int32_t* qa = n.q[a];
        int32_t* qb = n.q[b];
        const int32_t mx = (qa[0] + qb[0]) >> 1, my = (qa[1] + qb[1]) >> 1, mz = (qa[2] + qb[2]) >> 1;
        const int32_t dx = mx - bp[0]; if (dx >= rrQ || dx <= -rrQ) continue;
        const int32_t dy = my - bp[1]; if (dy >= rrQ || dy <= -rrQ) continue;
        const int32_t dz = mz - bp[2]; if (dz >= rrQ || dz <= -rrQ) continue;
        const int64_t d2 = (int64_t)dx * dx + (int64_t)dy * dy + (int64_t)dz * dz;
        if (d2 >= rr2) continue;
        pushOut(n, b, dx, dy, dz, d2, rrQ, o);
        const int32_t m[3] = {bp[0] + o[0] - mx, bp[1] + o[1] - my, bp[2] + o[2] - mz};
        int32_t* pa = n.qp[a];
        int32_t* pb = n.qp[b];
        if (a < COLS) {
            for (int c = 0; c < 3; ++c) {
                qb[c] += m[c] << 1; pb[c] += ((m[c] << 1) * (256 - KICK_Q8)) >> 8; push[c] += m[c] << 1;
            }
        } else {
            for (int c = 0; c < 3; ++c) {
                const int32_t keep = (m[c] * (256 - KICK_Q8)) >> 8;
                qa[c] += m[c]; qb[c] += m[c]; pa[c] += keep; pb[c] += keep; push[c] += m[c] << 1;
            }
        }
        hit = true;
    }
    return hit;
}

static void mirror(Net& n) {
    for (int i = 0; i < NODES; ++i)
        n.pos[i] = Vec3(n.center.x + (float)n.q[i][0] * IQF, n.center.y + (float)n.q[i][1] * IQF,
                        n.center.z + (float)n.q[i][2] * IQF);
}

// ---------------------------------------------------------------- setup
static int32_t toQ(float v) { return (int32_t)(v * QF + (v >= 0 ? 0.5f : -0.5f)); }

void init(Net& n, const Vec3& c) {
    if (!s_ready) buildTable();
    n.center = c;
    n.rng = 0x1234567u ^ (uint32_t)(int32_t)(c.x * 1000.0f);
    // the board is 15 cm behind the ring; its padded bottom edge hangs ~22 cm below the rim
    const float boardRel = court::BOARD_FACE - court::BASKET_X - NODE_R;
    n.boardX = toQ(c.x >= 0 ? boardRel : -boardRel);
    n.boardY = toQ(court::BOARD_BOTTOM - 0.07f - court::RIM_H - NODE_R);
    n.hingeX = toQ(c.x >= 0 ? court::BOARD_FACE - court::BASKET_X : court::BASKET_X - court::BOARD_FACE);
    n.flex = n.flexVel = 0;
    // knot layout: a tapered tube, odd rings offset half a loop
    for (int r = 0; r < RINGS; ++r) {
        float t = (float)r / (float)(RINGS - 1);
        float rad = lerpf(court::RIM_RC - 0.004f, BOTTOM_R, t * (2.0f - t) * 0.85f + t * 0.15f);
        float y = -0.012f - DEPTH0 * t;
        for (int col = 0; col < COLS; ++col) {
            float a = TWO_PI * ((float)col + ((r & 1) ? 0.5f : 0.0f)) / (float)COLS;
            int i = r * COLS + col;
            n.q[i][0] = toQ(fcos(a) * rad);
            n.q[i][1] = toQ(y);
            n.q[i][2] = toQ(fsin(a) * rad);
        }
    }
    // diamond cords: every knot hangs from the two nearest knots above
    n.ncons = 0;
    for (int r = 0; r + 1 < RINGS; ++r)
        for (int col = 0; col < COLS; ++col) {
            int a = r * COLS + col;
            int b0 = (r + 1) * COLS + col;
            int b1 = (r & 1) ? (r + 1) * COLS + (col + 1) % COLS : (r + 1) * COLS + (col + COLS - 1) % COLS;
            n.ca[n.ncons] = (uint8_t)a; n.cb[n.ncons] = (uint8_t)b0; ++n.ncons;
            n.ca[n.ncons] = (uint8_t)a; n.cb[n.ncons] = (uint8_t)b1; ++n.ncons;
        }
    // the bottom loops are cinched: they keep the opening narrow
    for (int col = 0; col < COLS; ++col) {
        n.ca[n.ncons] = (uint8_t)((RINGS - 1) * COLS + col);
        n.cb[n.ncons] = (uint8_t)((RINGS - 1) * COLS + (col + 1) % COLS);
        ++n.ncons;
    }
    for (int k = 0; k < n.ncons; ++k) {
        const int32_t* qa = n.q[n.ca[k]];
        const int32_t* qb = n.q[n.cb[k]];
        int64_t dx = qb[0] - qa[0], dy = qb[1] - qa[1], dz = qb[2] - qa[2];
        n.r2[k] = dx * dx + dy * dy + dz * dz;
        n.inv[k] = (int32_t)(((int64_t)1 << 46) / (n.r2[k] >> 8));
    }
    // let the net fall into its natural hang once, then reuse that shape
    if (!s_ready) {
        for (int i = 0; i < NODES; ++i)
            for (int k = 0; k < 3; ++k) n.qp[i][k] = n.q[i][k];
        for (int s = 0; s < 1500; ++s) {
            integrate(n, SETTLE_DRAG_Q16);
            for (int it = 0; it < ITERATIONS; ++it) satisfy(n);
            clampSolids(n);
        }
        for (int s = 0; s < 240; ++s) {        // finish with the live drag so it is a true rest state
            integrate(n, DRAG_Q16);
            for (int it = 0; it < ITERATIONS; ++it) satisfy(n);
            clampSolids(n);
        }
        for (int i = 0; i < NODES; ++i)
            for (int k = 0; k < 3; ++k) s_shape[i][k] = n.q[i][k];
        s_ready = true;
    }
    for (int i = 0; i < NODES; ++i)
        for (int k = 0; k < 3; ++k) n.q[i][k] = n.qp[i][k] = s_shape[i][k];
    mirror(n);
    for (int i = 0; i < NODES; ++i) n.rest[i] = n.pos[i];
    n.awake = false;
    n.sleepTicks = 0;
    n.lastMotion = 0;
}

void wake(Net& n) { n.awake = true; n.sleepTicks = 0; }

// ---------------------------------------------------------------- tick
// Advance the rim spring one sub-step and move the top loops with it
static void rimStep(Net& n) {
    n.flexVel += (-RIM_W * RIM_W * n.flex - 2.0f * RIM_ZETA * RIM_W * n.flexVel) * NDT;
    n.flex += n.flexVel * NDT;
    const int32_t fl = (int32_t)(n.flex * 65536.0f);              // Q16 radians
    for (int i = 0; i < COLS; ++i) {
        int32_t dist = n.hingeX - s_shape[i][0];
        if (dist < 0) dist = -dist;
        n.q[i][1] = s_shape[i][1] - (int32_t)(((int64_t)dist * fl) >> 16);
    }
}

static bool rimMoving(const Net& n) { return fabs_(n.flex) > 0.0015f || fabs_(n.flexVel) > 0.03f; }

float rimFlex(const Net& n) { return n.flex; }

bool step(Net& n, const Vec3& ballFrom, phys::BallState* ball) {
    const Vec3 bc = ball ? ball->pos : Vec3(0, -10, 0);
    const float near2 = (bc - n.center).len2();
    if (ball && near2 < 0.70f * 0.70f) wake(n);
    if (!n.awake) return false;

    // can the ball reach the net during this tick? (generous box around the net)
    bool collide = false;
    if (ball) {
        for (int e = 0; e < 2 && !collide; ++e) {
            const Vec3 p = (e ? ball->pos : ballFrom) - n.center;
            collide = p.x * p.x + p.z * p.z < 0.45f * 0.45f && p.y < 0.20f && p.y > -(LENGTH + 0.45f);
        }
    }
    const int32_t rrQ = toQ(court::BALL_R + NODE_R);
    int64_t push[3] = {0, 0, 0};
    bool touched = false;
    const bool rim = rimMoving(n);
    for (int s = 0; s < SUBSTEPS; ++s) {
        if (rim) rimStep(n);
        integrate(n, DRAG_Q16);
        if (collide) {
            // cords and ball contact are relaxed together, so a taut net holds
            // the ball back (the push it takes is the cords' tension)
            const Vec3 b = lerp3(ballFrom, ball->pos, (float)(s + 1) / (float)SUBSTEPS) - n.center;
            const int32_t bp[3] = {toQ(b.x), toQ(b.y), toQ(b.z)};
            for (int it = 0; it < ITERATIONS; ++it) {
                satisfy(n);
                if (collideBall(n, bp, rrQ, push)) touched = true;
            }
        } else {
            for (int it = 0; it < ITERATIONS; ++it) satisfy(n);
        }
        clampSolids(n);
    }
    if (ball && touched) {
        // the momentum the knots took is removed from the ball
        Vec3 dv = Vec3((float)push[0], (float)push[1], (float)push[2]) * (-NODE_MASS_RATIO * IQF / NDT);
        float l = dv.len();
        if (l > MAX_BALL_DV) dv = dv * (MAX_BALL_DV / l);
        ball->vel += dv;
        // the net funnels a ball that is inside it downward: never let it hang
        float dx = ball->pos.x - n.center.x, dz = ball->pos.z - n.center.z;
        if (dx * dx + dz * dz < court::RIM_R * court::RIM_R && ball->pos.y < n.center.y &&
            ball->pos.y > n.center.y - LENGTH - 0.15f && ball->vel.y > -1.2f)
            ball->vel.y = -1.2f;
    }
    // motion of the last sub-step, for sleeping
    int32_t motion = 0;
    for (int i = COLS; i < NODES; ++i) {
        int32_t dx = n.q[i][0] - n.qp[i][0], dy = n.q[i][1] - n.qp[i][1], dz = n.q[i][2] - n.qp[i][2];
        int32_t m = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy) + (dz < 0 ? -dz : dz);
        if (m > motion) motion = m;
    }
    n.lastMotion = (float)motion * IQF;
    if (!rim && n.flex != 0) {
        // the rim has settled: put it (and the top loops) exactly back on the bracket
        n.flex = n.flexVel = 0;
        for (int i = 0; i < COLS; ++i) n.q[i][1] = s_shape[i][1];
    }
    if (motion < SLEEP_MOTION && !rim && near2 > 0.75f * 0.75f) {
        if (++n.sleepTicks > 45) n.awake = false;
    } else n.sleepTicks = 0;
    mirror(n);
    return touched;
}

// ---------------------------------------------------------------- impulses
// Give knot i a velocity v (m/s) by moving its previous position
static void kick(Net& n, int i, float vx, float vy, float vz) {
    const float k = NDT * QF;
    n.qp[i][0] -= (int32_t)(vx * k);
    n.qp[i][1] -= (int32_t)(vy * k);
    n.qp[i][2] -= (int32_t)(vz * k);
}

void shake(Net& n, float impact) {
    wake(n);
    // the rim rings and jerks the hooks: the top of the net jumps up and out,
    // the jolt fading toward the bottom loops
    const float v = clampf(impact, 0, 8.0f) * 0.26f;
    n.flexVel += clampf(impact, 0, 8.0f) * 0.09f;   // ~6 mm of ring at the front for a 4 m/s hit
    for (int i = COLS; i < NODES; ++i) {
        const int ring = i / COLS;
        const float k = v * (1.30f - 0.16f * (float)ring);
        float rx = (float)n.q[i][0], rz = (float)n.q[i][2];
        float l = fsqrt(rx * rx + rz * rz);
        if (l < 1.0f) l = 1.0f;
        rx /= l; rz /= l;
        kick(n, i, (rx * 0.45f + frand(n) * 0.35f) * k, (0.75f + frand(n) * 0.35f) * k, (rz * 0.45f + frand(n) * 0.35f) * k);
    }
}

void dunkPull(Net& n, const Vec3& hand, float strength) {
    wake(n);
    n.flexVel += 4.5f * strength;                   // the front of the rim dips ~7 cm and snaps back
    const Vec3 h = hand - n.center;
    for (int i = COLS; i < 5 * COLS; ++i) {
        const float x = (float)n.q[i][0] * IQF, z = (float)n.q[i][2] * IQF;
        const float ex = x - h.x, ez = z - h.z;
        const float h2 = ex * ex + ez * ez;
        if (h2 > 0.36f * 0.36f) continue;
        const float k = (1.0f - h2 / (0.36f * 0.36f)) * strength * (1.2f - 0.17f * (float)(i / COLS));
        float l = fsqrt(x * x + z * z);
        if (l < 1e-4f) l = 1e-4f;
        // the hands and wrists rip the front cords down and out
        kick(n, i, x / l * 1.5f * k, -6.0f * k, z / l * 1.5f * k);
    }
}

// ---------------------------------------------------------------- queries
float hangDepth(const Net& n) {
    float mn = n.center.y;
    for (int i = 0; i < NODES; ++i) if (n.pos[i].y < mn) mn = n.pos[i].y;
    return n.center.y - mn;
}

float maxDeviation(const Net& n) {
    float mx = 0;
    for (int i = 0; i < NODES; ++i) {
        float d = (n.pos[i] - n.rest[i]).len();
        if (d > mx) mx = d;
    }
    return mx;
}

} // namespace net
