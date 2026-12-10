// RetroHoops45 - low-poly articulated character model (players and referees)
#pragma once
#include <stdint.h>
#include "../engine/renderer.h"
#include "../animation/skeleton.h"
#include "../teams/teams.h"

namespace pmodel {

enum Slot {
    S_SKIN, S_HAIR, S_JERSEY, S_TRIM, S_SHORTS, S_SHORTS_TRIM, S_SOCKS, S_SHOES, S_SOLE,
    S_NUMBER, S_BAND, S_EYES, S_UPPERARM, S_LEG, S_STRIPE, S_MOUTH, S_COUNT
};

enum Build { B_SLIM = 0, B_NORMAL = 1, B_STRONG = 2 };
enum Hair { H_BUZZ = 0, H_SHORT, H_TALL, H_BRAIDS, H_BALD, H_COUNT };

struct BodySpec {
    uint8_t build = B_NORMAL;
    uint8_t hair = H_SHORT;
    int8_t number = -1;       // jersey number (-1 none)
    bool referee = false;
    bool headband = false;
    bool sleeve = false;      // shooting sleeve on the right arm
};

// Build a full-detail mesh for one character (allocated from the renderer arena)
gfx::SkinMesh buildMesh(const BodySpec& spec, bool hiDetail);

// Colour sets. Ramps are owned by the Look so MatTables stay valid.
struct Look {
    gfx::Ramp ramps[S_COUNT];
    const gfx::Ramp* table[gfx::MAX_MATS];
};
void makePlayerLook(Look& out, const teams::Uniform& u, int skinTone, int hairColor, const teams::RGB& band);
void makeRefereeLook(Look& out, int skinTone, int hairColor);

constexpr int SKIN_TONES = 6;
constexpr int HAIR_COLORS = 6;

// Draw a posed character; bones from anim::computeMatrices. Also draws the
// projected floor shadow when shadow is true.
void draw(const gfx::SkinMesh& mesh, const m3d::Mat34* bones, const Look& look, bool shadow);

} // namespace pmodel
