// RetroHoops45 - animation playback
#include "animator.h"

using namespace m3d;

namespace anim {

static const float UNIT = 2.0f * DEG;  // key angle unit (2 degrees)

float clipDuration(int c) { return (c >= 0 && c < NUM_CLIPS) ? CLIP_DEFS[c].durMs * 0.001f : 1.0f; }
bool clipLoops(int c) { return c >= 0 && c < NUM_CLIPS && CLIP_DEFS[c].loop; }
const char* clipName(int c) { return (c >= 0 && c < NUM_CLIPS) ? CLIP_DEFS[c].name : "?"; }

uint32_t clipMask(int c) {
    if (c < 0 || c >= NUM_CLIPS) return MASK_ALL;
    switch (CLIP_DEFS[c].mask) {
    case CM_UPPER: return MASK_UPPER;
    case CM_ARMS: return MASK_ARMS;
    default: return MASK_ALL;
    }
}

float eventTime(int c, int ev) {
    if (c < 0 || c >= NUM_CLIPS) return -1;
    const ClipDef& d = CLIP_DEFS[c];
    for (int i = 0; i < d.numEvents; ++i) {
        const ClipEvent& e = CLIP_EVENTS[d.firstEvent + i];
        if (e.type == ev) return (float)e.t / 255.0f;
    }
    return -1;
}

void sampleClip(int c, float t, bool mirror, Pose& out) {
    if (c < 0 || c >= NUM_CLIPS) { neutral(out); return; }
    const ClipDef& d = CLIP_DEFS[c];
    const ClipKey* K = CLIP_KEYS + d.firstKey;
    const int n = d.numKeys;
    if (d.loop) { t -= (float)(int)t; if (t < 0) t += 1.0f; }
    else t = clampf(t, 0, 1);
    // segment
    int i = 0;
    float tt = t * 255.0f;
    while (i < n - 2 && tt > (float)K[i + 1].t) ++i;
    float t1 = (float)K[i].t, t2 = (float)K[i + 1].t;
    float u = t2 > t1 ? clampf((tt - t1) / (t2 - t1), 0, 1) : 0;
    // neighbours (wrap for loops; first/last key repeats the t=0 pose)
    int i0, i3;
    float t0, t3;
    bool hasPrev, hasNext;
    if (i > 0) { i0 = i - 1; t0 = (float)K[i0].t; hasPrev = true; }
    else if (d.loop) { i0 = n - 2; t0 = (float)K[i0].t - 255.0f; hasPrev = true; }
    else { i0 = i; t0 = t1; hasPrev = false; }
    if (i + 2 < n) { i3 = i + 2; t3 = (float)K[i3].t; hasNext = true; }
    else if (d.loop) { i3 = 1; t3 = (float)K[1].t + 255.0f; hasNext = true; }
    else { i3 = i + 1; t3 = t2; hasNext = false; }
    // cubic Hermite with Catmull-Rom tangents, folded into 4 weights
    float u2 = u * u, u3 = u2 * u;
    float h00 = 2 * u3 - 3 * u2 + 1, h10 = u3 - 2 * u2 + u, h01 = -2 * u3 + 3 * u2, h11 = u3 - u2;
    float dd = t2 - t1;
    float a = hasPrev ? h10 * dd / (t2 - t0) : 0;
    float b = hasNext ? h11 * dd / (t3 - t1) : 0;
    int32_t c0 = (int32_t)(-a * 4096.0f), c1 = (int32_t)((h00 - b) * 4096.0f);
    int32_t c2 = (int32_t)((h01 + a) * 4096.0f), c3 = (int32_t)(b * 4096.0f);
    const ClipKey& k0 = K[i0]; const ClipKey& k1 = K[i]; const ClipKey& k2 = K[i + 1]; const ClipKey& k3 = K[i3];
    const float rs = UNIT / 4096.0f;
    for (int j = 0; j < NUM_BONES * 3; ++j) {
        int32_t v = c0 * k0.rot[j] + c1 * k1.rot[j] + c2 * k2.rot[j] + c3 * k3.rot[j];
        out.rot[j / 3][j % 3] = (float)v * rs;
    }
    const float cs = 0.01f / 4096.0f;
    out.root.x = (float)(c0 * k0.root[0] + c1 * k1.root[0] + c2 * k2.root[0] + c3 * k3.root[0]) * cs;
    out.root.y = (float)(c0 * k0.root[1] + c1 * k1.root[1] + c2 * k2.root[1] + c3 * k3.root[1]) * cs;
    out.root.z = (float)(c0 * k0.root[2] + c1 * k1.root[2] + c2 * k2.root[2] + c3 * k3.root[2]) * cs;
    if (mirror) mirrorPose(out);
}

static uint32_t crossed(int c, float a, float b, bool loop) {
    if (c < 0 || c >= NUM_CLIPS) return 0;
    const ClipDef& d = CLIP_DEFS[c];
    uint32_t bits = 0;
    for (int i = 0; i < d.numEvents; ++i) {
        const ClipEvent& e = CLIP_EVENTS[d.firstEvent + i];
        float et = (float)e.t / 255.0f;
        bool hit;
        if (loop && b < a) hit = et > a || et <= b;   // wrapped
        else hit = et > a && et <= b;
        if (a == 0 && et == 0 && b > 0) hit = true;
        if (hit) bits |= 1u << e.type;
    }
    return bits;
}

void Animator::reset(int c) {
    clip = (int16_t)c; t = 0; rate = 1; mirror = false; finished = false;
    clip2 = -1; w2 = 0; upper = -1; uw = uwTarget = 0;
    fade = 1; fadeDur = 0;          // no cross-fade: the clip shows from the first evaluate()
    fired = ufired = 0;
    sampleClip(c, 0, false, last);
    from = last;
}

void Animator::play(int c, float fadeSec, bool mirrored, float playRate) {
    from = last;
    fadeDur = fadeSec; fade = fadeSec > 0 ? 0 : 1;
    clip = (int16_t)c; t = 0; mirror = mirrored; rate = playRate; finished = false;
    clip2 = -1; w2 = 0;
}

void Animator::setLoco(int a, int b, float w, float playRate, bool mirrored) {
    if (clip != a || finished || !clipLoops(clip)) {
        float keep = clipLoops(clip) ? t : 0;  // keep the stride phase between loops
        play(a, 0.16f, mirrored, playRate);
        t = keep;
    }
    mirror = mirrored;
    clip2 = (int16_t)b;
    w2 = clampf(w, 0, 1);
    rate = playRate;
}

void Animator::playUpper(int c, bool mirrored, float fadeSec, float playRate) {
    if (upper != c || ufinished) ut = 0;
    upper = (int16_t)c; umirror = mirrored; urate = playRate; ufinished = false;
    uwTarget = 1;
    if (fadeSec <= 0) uw = 1;
}

void Animator::stopUpper(float fadeSec) {
    uwTarget = 0;
    if (fadeSec <= 0) { uw = 0; upper = -1; }
}

void Animator::update(float dt) {
    fired = ufired = 0;
    float dur = clipDuration(clip);
    float prev = t;
    if (!finished) {
        t += dt * rate / dur;
        bool loop = clipLoops(clip);
        if (loop) { if (t >= 1.0f) t -= (float)(int)t; }
        else if (t >= 1.0f) { t = 1.0f; finished = true; }
        fired = crossed(clip, prev, t, loop);
    }
    if (fade < 1.0f) { fade += fadeDur > 0 ? dt / fadeDur : 1.0f; if (fade > 1.0f) fade = 1.0f; }
    if (upper >= 0) {
        float up = ut;
        if (!ufinished) {
            ut += dt * urate / clipDuration(upper);
            bool loop = clipLoops(upper);
            if (loop) { if (ut >= 1.0f) ut -= (float)(int)ut; }
            else if (ut >= 1.0f) { ut = 1.0f; ufinished = true; uwTarget = 0; }
            ufired = crossed(upper, up, ut, loop);
        }
        uw = approach(uw, uwTarget, dt * 7.0f);
        if (uw <= 0 && uwTarget <= 0) upper = -1;
    }
}

void Animator::evaluate(Pose& out) {
    sampleClip(clip, t, mirror, out);
    if (clip2 >= 0 && w2 > 0.001f) {
        Pose b;
        sampleClip(clip2, t, mirror, b);
        blend(out, out, b, w2);
    }
    if (clipLoops(clip) && armSwing != 1.0f) {
        for (int i = L_UARM; i <= R_HAND; ++i) out.rot[i][0] *= armSwing;
    }
    out.rot[CHEST][0] += lean;
    out.rot[HEAD][2] += headTilt;
    if (upper >= 0 && uw > 0.001f) {
        Pose u;
        sampleClip(upper, ut, umirror, u);
        blendMasked(out, out, u, smooth01(uw), clipMask(upper));
    }
    if (fade < 1.0f) blend(out, from, out, smooth01(fade));
    last = out;
}

} // namespace anim
