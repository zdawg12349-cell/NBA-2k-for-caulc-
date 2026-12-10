// RetroHoops45 - match presentation: character meshes, referees, cameras and
// the 3D scene render.
#include "match_internal.h"
#include "../entities/stadium.h"
#include "../entities/hoop.h"
#include "../entities/indicator.h"
#include "../platform/display.h"

using namespace m3d;

namespace game {

static uint16_t s_depth[display::W * display::H];

// ------------------------------------------------------------------ meshes
void buildMatchMeshes(Match& m) {
    for (int t = 0; t < 2; ++t) {
        int league = t == 0 ? m.cfg.home : m.cfg.away;
        bool homeKit = t == 0 ? m.cfg.homeUniformHome : m.cfg.awayUniformHome;
        teams::Uniform u = teams::uniform(league, homeKit);
        teams::RGB band = teams::accent(league);
        for (int s = 0; s < m.rosterN[t]; ++s) {
            GPlayer& p = m.pl[playerId(t, s)];
            const roster::Player& info = *p.info;
            pmodel::BodySpec spec;
            spec.build = info.build;
            spec.hair = info.hair;
            spec.number = (int8_t)info.number;
            spec.headband = (info.flags & roster::PF_HEADBAND) != 0;
            spec.sleeve = (info.flags & roster::PF_SLEEVE) != 0;
            p.mesh = pmodel::buildMesh(spec, true);
            p.meshLo = pmodel::buildMesh(spec, false);
            pmodel::makePlayerLook(p.look, u, info.skin % pmodel::SKIN_TONES, info.hairColor % pmodel::HAIR_COLORS, band);
        }
    }
    pmodel::BodySpec rs;
    rs.referee = true;
    rs.hair = pmodel::H_SHORT;
    m.refMesh = pmodel::buildMesh(rs, true);
    pmodel::makeRefereeLook(m.refLook, 1, 1);
}

// ------------------------------------------------------------------ referees
void refSignal(Match& m, int clip, const Vec2& lookAt) {
    int best = 0; float bd = 1e9f;
    for (int r = 0; r < NUM_REFS; ++r) {
        float d = (m.refs[r].pos - lookAt).len2();
        if (d < bd) { bd = d; best = r; }
    }
    Referee& ref = m.refs[best];
    ref.signalClip = clip;
    ref.an.play(clip, 0.1f);
    // fouls are reported toward the scorer's table, violations point at the spot
    Vec2 face = (clip == CLIP_REF_FOUL || clip == CLIP_REF_BLOCKING || clip == CLIP_REF_CHARGE || clip == CLIP_REF_INTENTIONAL)
                    ? Vec2(0, -9.6f) : lookAt;
    if ((face - ref.pos).len2() > 0.01f) ref.facing = facingOf(face - ref.pos);
}

void updateRefs(Match& m) {
    Vec2 b = m.ball.ph.pos.xz();
    int hoop = m.attack[m.poss];
    float sg = court::hoopSign(hoop);
    for (int r = 0; r < NUM_REFS; ++r) {
        Referee& ref = m.refs[r];
        ref.an.update(DT);
        if (m.phase == PH_JUMPBALL && r == 0) continue;
        Vec2 tgt;
        switch (r) {
        case 0:   // lead: baseline under the attacked basket
            tgt = Vec2(sg * (court::HALF_LEN + 0.7f), clampf(b.z * 0.5f - 1.5f, -5.0f, 3.5f));
            break;
        case 1:   // trail: far sideline, behind the play
            tgt = Vec2(clampf(b.x - sg * 4.0f, -10.0f, 10.0f), -(court::HALF_WID + 0.75f));
            break;
        default:  // slot: near sideline
            tgt = Vec2(clampf(b.x * 0.7f + sg * 2.5f, -11.0f, 11.0f), court::HALF_WID + 0.75f);
            break;
        }
        if (m.phase == PH_TIMEOUT || m.phase == PH_QUARTER_END || m.phase == PH_HALFTIME || m.phase == PH_GAME_OVER)
            tgt = Vec2(-2.0f + 2.0f * (float)r, -6.5f);
        if (m.phase == PH_INTRO) tgt = Vec2(r == 0 ? 0.0f : (r == 1 ? -3.0f : 3.0f), r == 0 ? 0.75f : (r == 1 ? -8.3f : 8.3f));
        ref.target = tgt;
        Vec2 d = tgt - ref.pos;
        float dist = d.len();
        bool signalling = ref.signalClip >= 0 && !ref.an.finished;
        float speed = 0;
        if (!signalling && dist > 0.25f) {
            speed = clampf(dist * 1.5f, 0.0f, 5.0f);
            ref.pos += d * (speed * DT / dist);
        }
        if (signalling) continue;
        ref.signalClip = -1;
        if (speed > 0.4f) ref.facing = approachAngle(ref.facing, facingOf(d), 8.0f * DT);
        else if ((b - ref.pos).len2() > 0.01f) ref.facing = approachAngle(ref.facing, facingOf(b - ref.pos), 4.0f * DT);
        if (speed > 0.4f) {
            int a = speed > 3.0f ? CLIP_RUN : CLIP_WALK;
            float rate = clampf(speed / (a == CLIP_RUN ? 4.0f : 1.4f), 0.5f, 1.5f);
            ref.an.setLoco(a, -1, 0, rate);
        } else if (ref.an.clip != CLIP_IDLE || ref.an.finished) {
            ref.an.play(CLIP_IDLE, 0.25f);
        }
    }
}

// ------------------------------------------------------------------ cameras
static Vec3 focusPoint(const Match& m) {
    if (m.ball.holder >= 0) {
        const GPlayer& h = m.pl[m.ball.holder];
        return Vec3(h.pos.x, 1.0f, h.pos.z);
    }
    Vec3 b = m.ball.ph.pos;
    return Vec3(b.x, clampf(b.y, 0.5f, 3.0f), b.z);
}

void updateCamera(Match& m, float dt) {
    int mode = m.userCam;
    if (m.replayActive) mode = CAM_REPLAY;
    else if (m.phase == PH_FREETHROW && m.ftShooter >= 0 && m.userCam == CAM_BROADCAST) mode = CAM_FREETHROW;
    if (m.cfg.humanTeam < 0 && mode == CAM_FOLLOW && m.ball.holder < 0 && m.human < 0) mode = CAM_BROADCAST;
    m.camMode = (uint8_t)mode;
    Vec3 f = focusPoint(m);
    Vec3 eye, tgt;
    float k = 3.2f;
    switch (mode) {
    case CAM_FOLLOW: {
        int sid = m.ball.holder >= 0 ? m.ball.holder : m.human;
        Vec3 s = sid >= 0 ? Vec3(m.pl[sid].pos.x, 0, m.pl[sid].pos.z) : Vec3(f.x, 0, f.z);
        int team = sid >= 0 ? m.pl[sid].team : m.poss;
        Vec3 h = hoopPos(m, team);
        Vec2 dir = (Vec2(h.x, h.z) - s.xz()).norm();
        if (dir.len2() < 0.5f) dir = Vec2(1, 0);
        eye = s + Vec3(-dir.x * 6.2f, 3.6f, -dir.z * 6.2f) + Vec3(0, 0, 1.2f);
        tgt = s + Vec3(dir.x * 3.5f, 1.2f, dir.z * 3.5f);
        k = 4.5f;
        break;
    }
    case CAM_BASKET: {
        int hoop = m.attack[m.poss];
        float sg = court::hoopSign(hoop);
        eye = Vec3(sg * (court::BASKET_X + 4.2f), 5.4f, f.z * 0.25f + 1.0f);
        tgt = Vec3(f.x * 0.75f + sg * 2.0f, 1.1f, f.z * 0.8f);
        k = 3.0f;
        break;
    }
    case CAM_FREETHROW: {
        const GPlayer& s = m.pl[m.ftShooter];
        Vec3 h = hoopPos(m, s.team);
        Vec2 dir = (Vec2(h.x, h.z) - s.pos).norm();
        Vec2 perp(dir.z, -dir.x);
        eye = Vec3(s.pos.x - dir.x * 3.4f + perp.x * 0.9f, 2.5f, s.pos.z - dir.z * 3.4f + perp.z * 0.9f);
        tgt = Vec3(h.x * 0.65f + s.pos.x * 0.35f, 2.1f, h.z * 0.65f + s.pos.z * 0.35f);
        k = 2.5f;
        break;
    }
    case CAM_REPLAY: {
        Vec3 s = replaySubjectPos(m);
        float a = m.time * 0.45f;
        eye = Vec3(s.x + fcos(a) * 5.2f, 2.3f, s.z + fsin(a) * 5.2f);
        eye.z = clampf(eye.z, -9.5f, 9.5f);
        tgt = Vec3(s.x, clampf(s.y + 1.3f, 1.0f, 3.2f), s.z);
        k = 6.0f;
        break;
    }
    default: {
        // broadcast: high sideline camera that pans with the play
        float lead = m.poss >= 0 && m.poss <= 1 ? court::hoopSign(m.attack[m.poss]) * 1.6f : 0.0f;
        float fx = clampf(f.x + lead, -10.2f, 10.2f);
        eye = Vec3(fx * 0.86f, 6.4f, 13.6f);
        tgt = Vec3(fx, 0.9f, clampf(f.z * 0.35f, -2.8f, 2.8f) - 0.4f);
        k = 2.6f;
        break;
    }
    }
    if (!m.camInit) {
        m.camEye = eye; m.camTarget = tgt; m.camInit = true;
    } else {
        float a = clampf(dt * k, 0, 1);
        m.camEye += (eye - m.camEye) * a;
        m.camTarget += (tgt - m.camTarget) * clampf(dt * k * 1.4f, 0, 1);
    }
    if (m.shake > 0) m.shake = fmax_(0.0f, m.shake - dt);
}

// ------------------------------------------------------------------ render
static void drawPlayer(const GPlayer& p, const gfx::Camera& cam, bool shadow) {
    Vec3 c(p.pos.x, p.y + 1.0f * p.scale, p.pos.z);
    if (!cam.sphereVisible(c, 1.35f * p.scale)) return;
    float d = (c - cam.eye).len();
    // small on screen: low-detail mesh (no numbers / fewer facets)
    bool lo = d * 1.0f > cam.focal * 0.085f;
    pmodel::draw(lo ? p.meshLo : p.mesh, p.bones, p.look, shadow && d < 30.0f);
}

void render(Match& m, float alpha) {
    (void)alpha;
    gfx::Camera cam;
    cam.vw = display::W;
    cam.vh = display::H - 18;
    cam.fovY = m.camMode == CAM_BROADCAST ? 0.74f : 0.92f;
    Vec3 eye = m.camEye;
    if (m.shake > 0) {
        float s = m.shake * 0.05f;
        eye += Vec3(fsin(m.time * 61.0f) * s, fsin(m.time * 47.0f) * s, 0);
    }
    cam.lookAt(eye, m.camTarget);
    gfx::beginFrame(cam, display::buffer(), s_depth, cam.vw, cam.vh);
    gfx::setLight(Vec3(0.25f, 0.9f, 0.35f), 0.40f, 0.55f, 0.22f);
    gfx::clearBackground(0x10A4, 0x2126);
    stadium::renderFloor();
    stadium::renderStatic();
    hoop::renderOpaque();
    hoop::renderRims(m.nets);
    const gfx::Camera& c = gfx::camera();
    bool shadows = m.cfg.quality >= 1;
    if (m.replayActive) {
        replayRender(m);
        for (int i = 0; i < MAX_PLAYERS; ++i)
            if (m.pl[i].active && !m.pl[i].onCourt) drawPlayer(m.pl[i], c, false);
        Mat34 ori = m.ball.orient;
        ballmodel::draw(replayBallPos(m), ori, true);
    } else {
        // 2K-style floor rings: gold under the ball handler, cyan under the
        // player you control when a team-mate (or the defence) has the ball
        const int holder = m.ball.holder;
        if (holder >= 0 && m.pl[holder].onCourt) {
            const GPlayer& h = m.pl[holder];
            indicator::draw(Vec3(h.pos.x, 0, h.pos.z), h.facing, h.scale, indicator::K_BALL, m.time);
        }
        if (m.human >= 0 && m.human != holder && m.pl[m.human].onCourt) {
            const GPlayer& u = m.pl[m.human];
            indicator::draw(Vec3(u.pos.x, 0, u.pos.z), u.facing, u.scale, indicator::K_USER, m.time);
        }
        for (int i = 0; i < MAX_PLAYERS; ++i) {
            const GPlayer& p = m.pl[i];
            if (!p.active) continue;
            drawPlayer(p, c, shadows && p.onCourt);
        }
        ballmodel::draw(m.ball.ph.pos, m.ball.orient, true);
    }
    for (int r = 0; r < NUM_REFS; ++r) {
        Referee& ref = m.refs[r];
        Vec3 rc(ref.pos.x, 1.0f, ref.pos.z);
        if (!c.sphereVisible(rc, 1.3f)) continue;
        anim::Pose pose;
        ref.an.evaluate(pose);
        Mat34 w = Mat34::translation(Vec3(ref.pos.x, 0, ref.pos.z)) * Mat34::rotY(ref.facing) * Mat34::scale(0.95f, 0.95f, 0.95f);
        anim::computeMatrices(pose, w, ref.bones);
        pmodel::draw(m.refMesh, ref.bones, m.refLook, shadows);
    }
    stadium::renderCrowd(m.time);
    hoop::renderNet(m.nets[0]);
    hoop::renderNet(m.nets[1]);
    hoop::renderGlass();
}

} // namespace game
