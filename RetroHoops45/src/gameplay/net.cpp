// RetroHoops45 - Verlet basketball net
#include "net.h"
#include "physics.h"
#include "court.h"

using namespace m3d;

namespace net {

static const float DAMP = 0.982f;       // velocity retention per sub-step
static const float K_REST = 0.010f;     // pull toward rest shape per sub-step
static const float NODE_MASS_RATIO = 0.0045f; // knot mass / ball mass
static const float SUBS = 2;
static const float NDT = phys::TICK / 2.0f;
static const float NODE_R = 0.012f;     // cord thickness margin

static float frand(Net& n) {
    n.rng = n.rng * 1664525u + 1013904223u;
    return (float)((n.rng >> 9) & 0x3FFF) / 16383.0f * 2.0f - 1.0f;
}

void init(Net& n, const Vec3& c) {
    n.center = c;
    n.rng = 0x1234567u ^ (uint32_t)(c.x * 1000.0f);
    for (int r = 0; r < RINGS; ++r) {
        float t = (float)r / (float)(RINGS - 1);
        float rad = lerpf(court::RIM_RC - 0.004f, BOTTOM_R, t * (2.0f - t) * 0.85f + t * 0.15f);
        float y = c.y - 0.012f - LENGTH * t;
        for (int col = 0; col < COLS; ++col) {
            float a = TWO_PI * ((float)col + ((r & 1) ? 0.5f : 0.0f)) / (float)COLS;
            Vec3 p(c.x + fcos(a) * rad, y, c.z + fsin(a) * rad);
            int i = r * COLS + col;
            n.pos[i] = n.prev[i] = n.rest[i] = p;
        }
    }
    n.ncons = 0;
    for (int r = 0; r + 1 < RINGS; ++r)
        for (int col = 0; col < COLS; ++col) {
            int a = r * COLS + col;
            int b0, b1;
            if (r & 1) { b0 = (r + 1) * COLS + col; b1 = (r + 1) * COLS + (col + 1) % COLS; }
            else { b0 = (r + 1) * COLS + col; b1 = (r + 1) * COLS + (col + COLS - 1) % COLS; }
            const int bs[2] = {b0, b1};
            for (int k = 0; k < 2; ++k) {
                n.ca[n.ncons] = (uint8_t)a; n.cb[n.ncons] = (uint8_t)bs[k];
                n.clen2[n.ncons] = (n.rest[bs[k]] - n.rest[a]).len2();
                ++n.ncons;
            }
        }
    // bottom ring keeps its opening (the cords are knotted there)
    for (int col = 0; col < COLS; ++col) {
        int a = (RINGS - 1) * COLS + col, b = (RINGS - 1) * COLS + (col + 1) % COLS;
        n.ca[n.ncons] = (uint8_t)a; n.cb[n.ncons] = (uint8_t)b;
        n.clen2[n.ncons] = (n.rest[b] - n.rest[a]).len2();
        ++n.ncons;
    }
    n.awake = false;
    n.sleepTicks = 0;
}

void wake(Net& n) { n.awake = true; n.sleepTicks = 0; }

static void satisfy(Net& n) {
    for (int k = 0; k < n.ncons; ++k) {
        int a = n.ca[k], b = n.cb[k];
        Vec3 d = n.pos[b] - n.pos[a];
        float d2 = d.len2();
        float r2 = n.clen2[k];
        if (d2 <= r2) continue;              // cords are ropes: slack under compression
        // Jakobsen: sqrt-free first order correction
        float f = r2 / (d2 + r2) - 0.5f;
        Vec3 corr = d * f;
        bool pa = a < COLS, pb = b < COLS;   // ring 0 is pinned to the rim hooks
        if (pa && !pb) n.pos[b] += corr * 2.0f;
        else if (pb && !pa) n.pos[a] -= corr * 2.0f;
        else if (!pa && !pb) { n.pos[a] -= corr; n.pos[b] += corr; }
    }
}

bool step(Net& n, const Vec3& ballFrom, phys::BallState* ball) {
    bool touched = false;
    Vec3 bc = ball ? ball->pos : Vec3(0, -10, 0);
    float near2 = (bc - n.center).len2();
    if (ball && near2 < 0.65f * 0.65f) wake(n);
    if (!n.awake) return false;
    const Vec3 g(0, -phys::GRAVITY * NDT * NDT, 0);
    Vec3 push(0, 0, 0);
    const float rr = court::BALL_R + NODE_R;
    for (int s = 0; s < (int)SUBS; ++s) {
        for (int i = COLS; i < NODES; ++i) {
            Vec3 v = (n.pos[i] - n.prev[i]) * DAMP;
            n.prev[i] = n.pos[i];
            n.pos[i] += v + g + (n.rest[i] - n.pos[i]) * K_REST;
        }
        for (int it = 0; it < 3; ++it) satisfy(n);
        if (ball) {
            Vec3 bp = lerp3(ballFrom, ball->pos, (float)(s + 1) / SUBS);
            for (int i = COLS; i < NODES; ++i) {
                Vec3 d = n.pos[i] - bp;
                float d2 = d.len2();
                if (d2 >= rr * rr) continue;
                float dl = fsqrt(d2);
                Vec3 nrm = dl > 1e-5f ? d * (1.0f / dl) : Vec3(n.pos[i].x - n.center.x, 0, n.pos[i].z - n.center.z).norm();
                Vec3 target = bp + nrm * rr;
                push += target - n.pos[i];
                n.pos[i] = target;
                touched = true;
            }
        }
        // knots never rise above the ring
        for (int i = COLS; i < NODES; ++i)
            if (n.pos[i].y > n.center.y - 0.01f) n.pos[i].y = n.center.y - 0.01f;
    }
    if (ball && touched) {
        // momentum given to the knots is taken from the ball
        Vec3 dv = push * (-NODE_MASS_RATIO / NDT);
        float l = dv.len();
        if (l > 2.5f) dv = dv * (2.5f / l);
        ball->vel += dv;
        // the net funnels a ball that is inside it downward: never let it hang
        float dx = ball->pos.x - n.center.x, dz = ball->pos.z - n.center.z;
        if (dx * dx + dz * dz < court::RIM_R * court::RIM_R && ball->pos.y < n.center.y &&
            ball->pos.y > n.center.y - LENGTH - 0.15f && ball->vel.y > -1.2f)
            ball->vel.y = -1.2f;
    }
    // sleep detection
    float motion = 0;
    for (int i = COLS; i < NODES; ++i) {
        Vec3 d = n.pos[i] - n.prev[i];
        float m = fabs_(d.x) + fabs_(d.y) + fabs_(d.z);
        if (m > motion) motion = m;
    }
    n.lastMotion = motion;
    if (motion < 0.0006f && near2 > 0.7f * 0.7f) {
        if (++n.sleepTicks > 45) n.awake = false;
    } else n.sleepTicks = 0;
    return touched;
}

void shake(Net& n, float impact) {
    wake(n);
    float amp = clampf(impact, 0, 8.0f) * 0.0022f;
    for (int i = COLS; i < NODES; ++i) {
        int ring = i / COLS;
        float k = amp * (1.2f - 0.18f * (float)ring);
        n.prev[i] -= Vec3(frand(n) * k, (frand(n) * 0.5f + 0.4f) * k, frand(n) * k);
    }
}

void dunkPull(Net& n, const Vec3& hand, float strength) {
    wake(n);
    for (int i = COLS; i < 3 * COLS; ++i) {
        Vec3 d = n.pos[i] - hand;
        float h2 = d.x * d.x + d.z * d.z;
        if (h2 > 0.30f * 0.30f) continue;
        float k = (1.0f - h2 / (0.09f)) * strength;
        Vec3 out = Vec3(n.pos[i].x - n.center.x, 0, n.pos[i].z - n.center.z).norm();
        // pos - prev is the velocity: move prev up/in to make the knot move down/out
        n.prev[i] -= Vec3(out.x * 0.010f * k, -0.035f * k, out.z * 0.010f * k);
    }
}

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
