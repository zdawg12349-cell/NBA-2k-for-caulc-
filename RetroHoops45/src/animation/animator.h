// RetroHoops45 - keyframe clip playback, cross-fades, locomotion blending,
// upper-body layering, mirroring (left-handed variants) and animation events.
#pragma once
#include <stdint.h>
#include "skeleton.h"
#include "../generated/anim_data.h"

namespace anim {

float clipDuration(int clip);           // seconds
bool clipLoops(int clip);
uint32_t clipMask(int clip);            // bone mask of the clip
float eventTime(int clip, int ev);      // normalised time, -1 if the clip has no such event
const char* clipName(int clip);
// Sample a clip at normalised time t (Catmull-Rom between keys).
void sampleClip(int clip, float t, bool mirror, Pose& out);

struct Animator {
    // base (full body) layer
    int16_t clip = CLIP_IDLE;
    float t = 0;                // normalised
    float rate = 1;
    bool mirror = false;
    bool finished = false;
    // optional second loop blended with the base (speed-driven locomotion)
    int16_t clip2 = -1;
    float w2 = 0;
    // upper-body layer (dribbling while running, catching, reactions)
    int16_t upper = -1;
    float ut = 0, urate = 1, uw = 0, uwTarget = 0;
    bool umirror = false;
    bool ufinished = false;
    // cross-fade from the pose at the moment of the last play()
    Pose from;
    float fade = 0, fadeDur = 0;
    Pose last;
    // per-player variation
    float lean = 0;             // radians added to chest pitch
    float armSwing = 1;         // scales locomotion amplitude
    float headTilt = 0;
    uint32_t fired = 0;         // events crossed during the last update (bit per AnimEvent)
    uint32_t ufired = 0;

    void reset(int clip);
    void play(int clip, float fadeSec = 0.12f, bool mirrored = false, float playRate = 1.0f);
    // Locomotion: base loop a blended with loop b by w (phase shared, normalised)
    void setLoco(int a, int b, float w, float playRate, bool mirrored = false);
    void playUpper(int clip, bool mirrored = false, float fadeSec = 0.1f, float playRate = 1.0f);
    void stopUpper(float fadeSec = 0.15f);
    void update(float dt);
    void evaluate(Pose& out);
    bool event(int ev) const { return (fired >> ev) & 1u; }
    bool upperEvent(int ev) const { return (ufired >> ev) & 1u; }
    bool isPlaying(int c) const { return clip == c && !finished; }
};

} // namespace anim
