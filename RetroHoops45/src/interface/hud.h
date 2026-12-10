// RetroHoops45 - in-game HUD: bottom scoreboard, shot meter, notifications,
// controlled-player marker, phase banners, replay label, FPS counter.
#pragma once
#include <stdint.h>

namespace game { struct Match; }

namespace hud {

struct Options {
    bool showFps = false;
    int fps = 0;
    float frameMs = 0;
    bool franchise = false;
    const char* matchLabel = 0;     // e.g. "ROUND 12" / "FINALS G2"
};

void draw(const game::Match& m, const Options& o);
// Box score page for one team (pause menu, halftime, final screen). y0: top.
void boxScore(const game::Match& m, int team, int y0, int highlightId);
// Team totals comparison table (final screen).
void teamTotals(const game::Match& m, int y0);

} // namespace hud
