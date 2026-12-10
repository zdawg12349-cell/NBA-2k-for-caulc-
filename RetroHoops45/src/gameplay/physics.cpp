// RetroHoops45 - basketball physics implementation
#include "physics.h"
#include "court.h"
#include "net.h"

using namespace m3d;

namespace phys {

static const float R = court::BALL_R;

void integrateFlight(BallState& b, float dt) {
    float sp = b.vel.len();
    Vec3 acc(0, -GRAVITY, 0);
    acc -= b.vel * (sp * DRAG_K);
    acc += b.spin.cross(b.vel) * MAGNUS_K;
    b.vel += acc * dt;
    b.pos += b.vel * dt;
    b.spin *= (1.0f - 0.04f * dt);
}

// Impulse response at a contact with unit normal n (pointing out of the
// obstacle toward the ball centre). Velocities are per unit mass.
static float contact(BallState& b, const Vec3& n, float e, float mu) {
    float vn = b.vel.dot(n);
    if (vn >= 0) return 0;
    float impact = -vn;
    if (impact < 0.35f) e = 0.0f;          // resting contact: no micro-bounces
    float jn = -(1.0f + e) * vn;
    Vec3 r = n * -R;                        // centre -> contact point
    Vec3 vc = b.vel + b.spin.cross(r);
    Vec3 vt = vc - n * vc.dot(n);
    float vtl = vt.len();
    b.vel += n * jn;
    if (vtl > 1e-4f) {
        // hollow sphere: I = 2/3 m R^2 -> slip change per unit impulse 1 + 1.5 = 2.5
        float jt = vtl / 2.5f;
        if (jt > mu * jn) jt = mu * jn;
        Vec3 J = vt * (-jt / vtl);
        b.vel += J;
        b.spin += r.cross(J) * (1.5f / (R * R));
    }
    return impact;
}

// sphere vs axis aligned box; returns impact speed (0 if no hit)
static float sphereBox(BallState& b, const Vec3& mn, const Vec3& mx, float e, float mu, const Vec3& fallbackN) {
    Vec3 q(clampf(b.pos.x, mn.x, mx.x), clampf(b.pos.y, mn.y, mx.y), clampf(b.pos.z, mn.z, mx.z));
    Vec3 d = b.pos - q;
    float d2 = d.len2();
    if (d2 >= R * R) return -1;
    Vec3 n;
    float dl = fsqrt(d2);
    if (dl > 1e-5f) n = d * (1.0f / dl);
    else { n = fallbackN; dl = 0; }
    b.pos = q + n * R;
    float imp = contact(b, n, e, mu);
    return imp > 0 ? imp : 0.001f;
}

static void collideHoop(BallState& b, int h, StepResult* res) {
    const float s = court::hoopSign(h);
    const Vec3 c = court::basketPos(h);
    // quick reject: hoop structure lives in |x| > 12.2, y > 0
    if (s * b.pos.x < court::BASKET_X - court::RIM_RC - 0.5f) return;
    // ---- rim (torus)
    float dy = b.pos.y - court::RIM_H;
    const float reach = R + court::RIM_TUBE;
    if (dy > -reach - 0.01f && dy < reach + 0.01f) {
        float dx = b.pos.x - c.x, dz = b.pos.z - c.z;
        float hl = fsqrt(dx * dx + dz * dz);
        if (hl > court::RIM_RC - reach - 0.01f && hl < court::RIM_RC + reach + 0.01f) {
            float ux = 1, uz = 0;
            if (hl > 1e-5f) { ux = dx / hl; uz = dz / hl; }
            Vec3 ring(c.x + ux * court::RIM_RC, court::RIM_H, c.z + uz * court::RIM_RC);
            Vec3 d = b.pos - ring;
            float dl = d.len();
            if (dl < reach) {
                Vec3 n = dl > 1e-5f ? d * (1.0f / dl) : Vec3(0, 1, 0);
                b.pos = ring + n * reach;
                float imp = contact(b, n, E_RIM, MU_RIM);
                res->contacts |= C_RIM;
                res->rimHoop = (int8_t)h;
                if (imp > res->rimImpact) res->rimImpact = imp;
            }
        }
    }
    // ---- backboard
    {
        float x0 = s > 0 ? court::BOARD_FACE : -court::BOARD_FACE - court::BOARD_THICK;
        Vec3 mn(x0, court::BOARD_BOTTOM, -court::BOARD_HALF_W), mx(x0 + court::BOARD_THICK, court::BOARD_TOP, court::BOARD_HALF_W);
        float imp = sphereBox(b, mn, mx, E_BOARD, MU_BOARD, Vec3(-s, 0, 0));
        if (imp >= 0) {
            res->contacts |= C_BOARD;
            res->rimHoop = (int8_t)h;
            if (imp > res->boardImpact) res->boardImpact = imp;
        }
    }
    // ---- rim bracket (between ring and glass)
    {
        float a = s * (court::BASKET_X + court::RIM_RC + court::RIM_TUBE), bb = s * court::BOARD_FACE;
        Vec3 mn(fmin_(a, bb), court::RIM_H - 0.07f, -0.06f), mx(fmax_(a, bb), court::RIM_H - 0.004f, 0.06f);
        if (sphereBox(b, mn, mx, 0.45f, 0.3f, Vec3(0, -1, 0)) >= 0) { res->contacts |= C_SUPPORT; res->rimHoop = (int8_t)h; }
    }
    // ---- support arm, pole and padded base (behind the baseline)
    {
        float a = s * (court::BOARD_FACE + court::BOARD_THICK), bb = s * (court::HALF_LEN + 1.45f);
        Vec3 mn(fmin_(a, bb), 3.35f, -0.15f), mx(fmax_(a, bb), 3.62f, 0.15f);
        if (sphereBox(b, mn, mx, 0.5f, 0.3f, Vec3(0, 1, 0)) >= 0) res->contacts |= C_SUPPORT;
        float p0 = s * (court::HALF_LEN + 1.25f), p1 = s * (court::HALF_LEN + 1.6f);
        Vec3 pmn(fmin_(p0, p1), 1.1f, -0.15f), pmx(fmax_(p0, p1), 3.62f, 0.15f);
        if (sphereBox(b, pmn, pmx, 0.5f, 0.3f, Vec3(-s, 0, 0)) >= 0) res->contacts |= C_SUPPORT;
        float q0 = s * (court::HALF_LEN + 0.9f), q1 = s * (court::HALF_LEN + 2.2f);
        Vec3 qmn(fmin_(q0, q1), 0.0f, -0.75f), qmx(fmax_(q0, q1), 1.1f, 0.75f);
        if (sphereBox(b, qmn, qmx, 0.35f, 0.4f, Vec3(-s, 0, 0)) >= 0) res->contacts |= C_SUPPORT;
    }
}

void step(BallState& b, ScoreTracker& st, const World& w, StepResult* res) {
    const Vec3 from = b.pos;
    for (int s = 0; s < SUBSTEPS; ++s) {
        float prevY = b.pos.y;
        integrateFlight(b, SUB_DT);
        // floor
        if (b.pos.y < R) {
            b.pos.y = R;
            float imp = contact(b, Vec3(0, 1, 0), E_FLOOR, MU_FLOOR);
            if (imp > 0) {
                res->contacts |= C_FLOOR;
                if (imp > res->floorImpact) res->floorImpact = imp;
                res->floorPoint = b.pos;
            }
            // rolling resistance once the ball stays on the floor
            if (b.vel.y < 0.05f && b.vel.y > -0.05f) {
                float k = 1.0f - 0.45f * SUB_DT;
                b.vel.x *= k; b.vel.z *= k;
                b.spin *= k;
                res->contacts |= C_FLOOR;
                res->floorPoint = b.pos;
            }
        }
        if (w.hoops) { collideHoop(b, 0, res); collideHoop(b, 1, res); }
        if (w.walls) {
            const float WX = 17.0f - R, WZ = 10.2f - R;
            if (b.pos.x > WX && b.vel.x > 0) { b.pos.x = WX; b.vel.x *= -0.45f; res->contacts |= C_WALL; }
            if (b.pos.x < -WX && b.vel.x < 0) { b.pos.x = -WX; b.vel.x *= -0.45f; res->contacts |= C_WALL; }
            if (b.pos.z > WZ && b.vel.z > 0) { b.pos.z = WZ; b.vel.z *= -0.45f; res->contacts |= C_WALL; }
            if (b.pos.z < -WZ && b.vel.z < 0) { b.pos.z = -WZ; b.vel.z *= -0.45f; res->contacts |= C_WALL; }
            if (b.pos.y > 20.0f && b.vel.y > 0) { b.vel.y *= -0.3f; res->contacts |= C_WALL; }
        }
        // basket detection: through the ring from above, then down into the net
        for (int h = 0; h < 2; ++h) {
            Vec3 c = court::basketPos(h);
            float dx = b.pos.x - c.x, dz = b.pos.z - c.z;
            float hd2 = dx * dx + dz * dz;
            const float inR2 = court::RIM_R * court::RIM_R;
            if (prevY > court::RIM_H && b.pos.y <= court::RIM_H && hd2 < inR2 && b.vel.y < 0) st.entered[h] = 1;
            else if (prevY < court::RIM_H && b.pos.y >= court::RIM_H && hd2 < inR2 && b.vel.y > 0 && !st.entered[h])
                res->upThroughHoop = (int8_t)h;
            if (st.entered[h]) {
                if (b.pos.y > court::RIM_H + R) st.entered[h] = 0;
                else if (b.pos.y < court::RIM_H - 0.20f) { st.entered[h] = 0; res->scoredHoop = (int8_t)h; }
            }
        }
    }
    for (int h = 0; h < 2; ++h) {
        net::Net* n = w.nets[h];
        if (!n) continue;
        if (net::step(*n, from, &b)) res->contacts |= C_NET;
    }
    if (res->rimImpact > 0.3f && res->rimHoop >= 0 && w.nets[res->rimHoop]) net::shake(*w.nets[res->rimHoop], res->rimImpact);
}

// ------------------------------------------------------------------ solver
static Vec3 sideAxis(const Vec3& dirH) { return dirH.cross(Vec3(0, 1, 0)); }

// Simulate flight (optionally bouncing off one backboard) until the ball
// descends through height y. Returns false if it never does.
static bool crossing(const Vec3& from, const Vec3& vel, const Vec3& spin, float y, int boardHoop, Vec3* at, float* time) {
    BallState b; b.pos = from; b.vel = vel; b.spin = spin;
    float t = 0;
    StepResult dummy;
    for (int i = 0; i < 4 * 240; ++i) {
        Vec3 prev = b.pos;
        integrateFlight(b, SUB_DT);
        if (boardHoop >= 0) {
            float s = court::hoopSign(boardHoop);
            float x0 = s > 0 ? court::BOARD_FACE : -court::BOARD_FACE - court::BOARD_THICK;
            Vec3 mn(x0, court::BOARD_BOTTOM, -court::BOARD_HALF_W), mx(x0 + court::BOARD_THICK, court::BOARD_TOP, court::BOARD_HALF_W);
            sphereBox(b, mn, mx, E_BOARD, MU_BOARD, Vec3(-s, 0, 0));
        }
        t += SUB_DT;
        if (b.vel.y < 0 && prev.y > y && b.pos.y <= y) {
            float k = (prev.y - y) / (prev.y - b.pos.y);
            *at = lerp3(prev, b.pos, k);
            *time = t - SUB_DT * (1.0f - k);
            return true;
        }
        if (b.pos.y < y - 2.0f && b.vel.y < 0) return false;
    }
    (void)dummy;
    return false;
}

static bool solveTo(const Vec3& from, const Vec3& target, Vec3 aim, float angle, float backspin, int boardHoop, ShotPlan* out) {
    float scale = 1.0f;
    for (int it = 0; it < 12; ++it) {
        Vec3 d(aim.x - from.x, 0, aim.z - from.z);
        float D = d.len();
        if (D < 0.05f) { aim = aim + Vec3(0.05f, 0, 0); continue; }
        Vec3 dir = d * (1.0f / D);
        float H = target.y - from.y;
        float th = angle;
        float tn = fsin(th) / fcos(th);
        if (D * tn <= H + 0.05f) {
            th = fatan2(H + 0.4f, D);
            th += 0.12f;
            tn = fsin(th) / fcos(th);
        }
        float t2 = 2.0f * (D * tn - H) / GRAVITY;
        float v0 = D / (fcos(th) * fsqrt(t2)) * scale;
        Vec3 vel = dir * (v0 * fcos(th)) + Vec3(0, v0 * fsin(th), 0);
        Vec3 spin = sideAxis(dir) * backspin;
        Vec3 at; float tt;
        if (!crossing(from, vel, spin, target.y, boardHoop, &at, &tt)) { scale *= 1.04f; continue; }
        Vec3 err(at.x - target.x, 0, at.z - target.z);
        out->vel = vel; out->spin = spin; out->launchAngle = th; out->flightTime = tt;
        float tol = boardHoop >= 0 ? 0.008f : 0.0015f;
        if (err.len2() < tol * tol) { out->valid = true; return true; }
        // after a glass bounce the board-normal axis is mirrored and scaled by
        // the restitution: correct that component the other way
        if (boardHoop >= 0) aim = aim + Vec3(err.x * 1.3f, 0, -err.z);
        else aim = aim - err;
    }
    out->valid = false;
    return false;
}

bool solveLaunch(const Vec3& from, const Vec3& target, float angle, float backspin, ShotPlan* out) {
    return solveTo(from, target, target, angle, backspin, -1, out);
}

int dryRun(const Vec3& from, const ShotPlan& p, float maxTime, bool* touchedRim) {
    BallState b; b.pos = from; b.vel = p.vel; b.spin = p.spin;
    ScoreTracker st; World w;
    if (touchedRim) *touchedRim = false;
    int ticks = (int)(maxTime * 60.0f);
    for (int i = 0; i < ticks; ++i) {
        StepResult r;
        step(b, st, w, &r);
        if (r.contacts & (C_RIM | C_BOARD | C_SUPPORT)) { if (touchedRim) *touchedRim = true; }
        if (r.scoredHoop >= 0) return r.scoredHoop;
        if (r.contacts & C_FLOOR) return -1;
    }
    return -1;
}

static bool tryBank(const Vec3& from, int hoop, float angle, ShotPlan* out) {
    const Vec3 c = court::basketPos(hoop);
    float s = court::hoopSign(hoop);
    // mirror the ring centre through the glass (ball centre plane)
    float plane = s * (court::BOARD_FACE - court::BALL_R);
    Vec3 mirror(2.0f * plane - c.x, c.y, c.z);
    Vec3 target(c.x, court::RIM_H, c.z);
    ShotPlan p;
    // the iteration moves the aim until the post-bounce crossing hits the centre
    if (!solveTo(from, target, mirror, angle, 6.0f, hoop, &p)) return false;
    bool touched;
    if (dryRun(from, p, 4.0f, &touched) != hoop) return false;
    p.scores = true;
    *out = p;
    return true;
}

bool planShot(const Vec3& from, int hoop, bool make, float angle, int missKind, float sev, bool bank, ShotPlan* out) {
    const Vec3 c = court::basketPos(hoop);
    Vec3 u(c.x - from.x, 0, c.z - from.z);
    float D = u.len();
    u = D > 1e-3f ? u * (1.0f / D) : Vec3(-court::hoopSign(hoop), 0, 0);
    Vec3 v = sideAxis(u);
    float backspin = 14.0f;
    if (make) {
        if (bank && tryBank(from, hoop, angle, out)) return true;
        static const float deltas[] = {0.0f, 0.07f, 0.14f, -0.07f, 0.21f, -0.12f, 0.28f, 0.35f};
        for (int i = 0; i < 8; ++i) {
            ShotPlan p;
            float a = clampf(angle + deltas[i], 0.5f, 1.35f);
            if (!solveLaunch(from, Vec3(c.x, court::RIM_H, c.z), a, backspin, &p)) continue;
            bool touched;
            if (dryRun(from, p, 4.0f, &touched) == hoop) { p.scores = true; *out = p; return true; }
        }
        out->valid = false;
        return false;
    }
    Vec3 off;
    sev = clampf(sev, 0, 1);
    switch (missKind) {
    case 0: off = u * -(0.17f + 0.16f * sev); break;
    case 1: off = u * (0.19f + 0.14f * sev); break;
    case 2: off = v * (0.19f + 0.14f * sev) + u * 0.03f; break;
    case 3: off = v * -(0.19f + 0.14f * sev) + u * 0.03f; break;
    default: off = u * -(0.45f + 0.65f * sev); break;
    }
    for (int i = 0; i < 7; ++i) {
        ShotPlan p;
        if (solveLaunch(from, Vec3(c.x + off.x, court::RIM_H, c.z + off.z), angle, backspin, &p)) {
            bool touched;
            if (dryRun(from, p, 4.0f, &touched) != hoop) { p.scores = false; *out = p; return true; }
        }
        off = off * 1.3f; // went in anyway (lucky roll): miss by more
    }
    out->valid = false;
    return false;
}

} // namespace phys
