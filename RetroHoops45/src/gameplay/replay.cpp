// RetroHoops45 - instant replay ("moment cam"): the last 3 seconds of the ten
// players on the floor (quantised poses) and the ball, recorded at 30 Hz and
// replayed in slow motion around the player who made the play.
#include "match_internal.h"
#include <string.h>

using namespace m3d;

namespace game {

constexpr int RP_FRAMES = 90;          // 3 s at 30 Hz
constexpr int RP_PLAY = 72;            // frames shown (2.4 s of action)
constexpr float RP_SPEED = 0.30f;      // recorded frames per 60 Hz tick (0.6x)

struct RPlayer {
    int16_t x, z, y;                   // cm
    uint8_t face;                      // 256 steps per turn
    int8_t root[3];                    // cm
    int8_t rot[anim::NUM_BONES][3];    // 2 degree units
};

struct RFrame {
    RPlayer p[10];
    int16_t bx, by, bz;                // cm
};

struct Replay {
    RFrame frames[RP_FRAMES];
    int8_t ids[10];
    int head = 0, count = 0;
    float play = 0;
    int start = 0, length = 0;
    int8_t subject = -1;
    bool idsValid = false;
};

static Replay s_replay;

Replay* replayCreate() {
    s_replay.head = s_replay.count = 0;
    return &s_replay;
}

static int8_t qAngle(float a) {
    int v = (int)(wrapAngle(a) * (90.0f / PI) + (a >= 0 ? 0.5f : -0.5f));
    return (int8_t)clampi(v, -90, 90);
}
static float dqAngle(int8_t q) { return (float)q * (PI / 90.0f); }
static int16_t cm(float v) { return (int16_t)clampi((int)(v * 100.0f + (v >= 0 ? 0.5f : -0.5f)), -32000, 32000); }

void replayRecord(Match& m) {
    Replay* r = m.replay;
    if (!r || (m.frame & 1)) return;
    // the lineup may change at dead balls: restart the buffer when it does
    bool same = r->idsValid;
    for (int t = 0; t < 2 && same; ++t)
        for (int i = 0; i < 5; ++i) if (r->ids[t * 5 + i] != m.lineup[t][i]) same = false;
    if (!same) {
        for (int t = 0; t < 2; ++t) for (int i = 0; i < 5; ++i) r->ids[t * 5 + i] = m.lineup[t][i];
        r->idsValid = true;
        r->count = 0;
    }
    RFrame& f = r->frames[r->head];
    for (int k = 0; k < 10; ++k) {
        GPlayer& p = m.pl[r->ids[k]];
        RPlayer& q = f.p[k];
        q.x = cm(p.pos.x); q.z = cm(p.pos.z); q.y = cm(p.y);
        q.face = (uint8_t)((int)(wrapAngle(p.facing) * (128.0f / PI)) & 255);
        const anim::Pose& pose = p.an.last;
        for (int a = 0; a < 3; ++a) q.root[a] = (int8_t)clampi((int)((a == 0 ? pose.root.x : a == 1 ? pose.root.y : pose.root.z) * 100.0f), -127, 127);
        for (int bn = 0; bn < anim::NUM_BONES; ++bn)
            for (int a = 0; a < 3; ++a) q.rot[bn][a] = qAngle(pose.rot[bn][a]);
    }
    f.bx = cm(m.ball.ph.pos.x); f.by = cm(m.ball.ph.pos.y); f.bz = cm(m.ball.ph.pos.z);
    r->head = (r->head + 1) % RP_FRAMES;
    if (r->count < RP_FRAMES) ++r->count;
}

void replayBegin(Match& m, int subject) {
    Replay* r = m.replay;
    if (!r || r->count < 24) return;
    r->length = r->count < RP_PLAY ? r->count : RP_PLAY;
    r->start = (r->head - r->length + RP_FRAMES) % RP_FRAMES;
    r->play = 0;
    r->subject = -1;
    for (int k = 0; k < 10; ++k) if (r->ids[k] == subject) r->subject = (int8_t)k;
    m.replayActive = true;
    m.camInit = false;
}

static const RFrame& frameAt(const Replay* r, int i) { return r->frames[(r->start + clampi(i, 0, r->length - 1)) % RP_FRAMES]; }

bool replayStep(Match& m) {
    Replay* r = m.replay;
    if (!r || !m.replayActive) return false;
    r->play += RP_SPEED;
    // the net reacts to the replayed ball
    int i = (int)r->play;
    const RFrame& a = frameAt(r, i);
    const RFrame& b = frameAt(r, i + 1);
    float u = r->play - (float)i;
    phys::BallState bs;
    bs.pos = Vec3(lerpf(a.bx, b.bx, u), lerpf(a.by, b.by, u), lerpf(a.bz, b.bz, u)) * 0.01f;
    bs.vel = (Vec3((float)(b.bx - a.bx), (float)(b.by - a.by), (float)(b.bz - a.bz)) * 0.01f) * 30.0f;
    bs.spin = Vec3();
    Vec3 from = bs.pos - bs.vel * (DT * RP_SPEED * 2.0f);
    for (int h = 0; h < 2; ++h) {
        Vec3 c = court::basketPos(h);
        if ((bs.pos - c).len2() < 1.5f * 1.5f || m.nets[h].awake) {
            phys::BallState copy = bs;
            net::step(m.nets[h], from, &copy);
        }
    }
    if (r->play >= (float)(r->length - 1)) { m.replayActive = false; m.camInit = false; return false; }
    return true;
}

void replaySkip(Match& m) {
    if (!m.replayActive) return;
    m.replayActive = false;
    m.camInit = false;
}

static void decode(const RPlayer& a, const RPlayer& b, float u, Vec3* pos, float* face, anim::Pose* pose) {
    *pos = Vec3(lerpf(a.x, b.x, u), lerpf(a.y, b.y, u), lerpf(a.z, b.z, u)) * 0.01f;
    float fa = (float)(int8_t)a.face * (PI / 128.0f), fb = (float)(int8_t)b.face * (PI / 128.0f);
    *face = fa + wrapAngle(fb - fa) * u;
    pose->root = Vec3(lerpf(a.root[0], b.root[0], u), lerpf(a.root[1], b.root[1], u), lerpf(a.root[2], b.root[2], u)) * 0.01f;
    for (int bn = 0; bn < anim::NUM_BONES; ++bn)
        for (int k = 0; k < 3; ++k) {
            float x = dqAngle(a.rot[bn][k]), y = dqAngle(b.rot[bn][k]);
            pose->rot[bn][k] = x + wrapAngle(y - x) * u;
        }
}

Vec3 replaySubjectPos(const Match& m) {
    const Replay* r = m.replay;
    if (!r || !m.replayActive) return m.ball.ph.pos;
    int i = (int)r->play;
    float u = r->play - (float)i;
    const RFrame& a = frameAt(r, i);
    const RFrame& b = frameAt(r, i + 1);
    if (r->subject >= 0) {
        const RPlayer& pa = a.p[r->subject];
        const RPlayer& pb = b.p[r->subject];
        return Vec3(lerpf(pa.x, pb.x, u), lerpf(pa.y, pb.y, u), lerpf(pa.z, pb.z, u)) * 0.01f;
    }
    return Vec3(lerpf(a.bx, b.bx, u), lerpf(a.by, b.by, u), lerpf(a.bz, b.bz, u)) * 0.01f;
}

Vec3 replayBallPos(const Match& m) {
    const Replay* r = m.replay;
    if (!r || !m.replayActive) return m.ball.ph.pos;
    int i = (int)r->play;
    float u = r->play - (float)i;
    const RFrame& a = frameAt(r, i);
    const RFrame& b = frameAt(r, i + 1);
    return Vec3(lerpf(a.bx, b.bx, u), lerpf(a.by, b.by, u), lerpf(a.bz, b.bz, u)) * 0.01f;
}

void replayRender(Match& m) {
    Replay* r = m.replay;
    if (!r) return;
    int i = (int)r->play;
    float u = r->play - (float)i;
    const RFrame& a = frameAt(r, i);
    const RFrame& b = frameAt(r, i + 1);
    const gfx::Camera& cam = gfx::camera();
    for (int k = 0; k < 10; ++k) {
        GPlayer& p = m.pl[r->ids[k]];
        Vec3 pos; float face; anim::Pose pose;
        decode(a.p[k], b.p[k], u, &pos, &face, &pose);
        if (!cam.sphereVisible(pos + Vec3(0, 1.0f, 0), 1.4f)) continue;
        Mat34 w = Mat34::translation(pos) * Mat34::rotY(face) * Mat34::scale(p.scale, p.scale, p.scale);
        Mat34 bones[anim::NUM_BONES];
        anim::computeMatrices(pose, w, bones);
        float d = (pos - cam.eye).len();
        pmodel::draw(d > 16.0f ? p.meshLo : p.mesh, bones, p.look, true);
    }
}

} // namespace game
