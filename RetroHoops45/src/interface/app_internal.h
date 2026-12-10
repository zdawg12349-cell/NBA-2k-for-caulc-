// RetroHoops45 - application screens (shared between app.cpp and franchise_ui.cpp)
#pragma once
#include "app.h"
#include "ui.h"
#include "hud.h"
#include "gameplay/match.h"
#include "system/settings.h"
#include "system/franchise.h"
#include "teams/roster.h"
#include "teams/teams.h"

namespace app {

enum Screen : uint8_t {
    S_TITLE, S_MAIN, S_QUICK, S_CONTROLS, S_SETTINGS, S_HELP,
    S_FR_MENU, S_FR_NEW, S_FR_HUB, S_FR_SCHEDULE, S_FR_STANDINGS, S_FR_TEAMSTATS, S_FR_PLAYERS,
    S_FR_ROSTER, S_FR_BRACKET, S_FR_CHAMPION,
    S_MATCH, S_PAUSE, S_SUBS, S_SIMREST, S_POSTGAME, S_QUIT_CONFIRM,
    S_MESSAGE
};

struct QuickSetup {
    int home = teams::CAKERS, away = 1;
    int side = 0;              // 0 play home, 1 play away, 2 watch CPU vs CPU
    int homeUni = 0, awayUni = 1;   // 0 home jersey, 1 away jersey
};

struct Ctx {
    settings::Settings cfg;
    QuickSetup quick;
    Screen screen = S_TITLE;
    Screen back = S_MAIN;      // where the shared screens (controls, settings) return to
    int sel = 0, scroll = 0, page = 0, aux = -1;
    bool franchiseGame = false;
    bool demo = false;         // attract-mode match behind the title / main menu
    bool quit = false;
    float fpsAcc = 0;
    int fpsFrames = 0, fps = 0;
    float frameMs = 0;
    float tickAcc = 0;
    bool remapWaiting = false;
    char message[96];
    Screen messageNext = S_MAIN;
    int subOut = -1;
    char label[40];
};

extern Ctx g;
extern game::Match g_match;
extern roster::Player g_league[roster::LEAGUE_SIZE];   // Quick Play league (generated, never modified)
extern franchise::State g_fr;

void go(Screen s);
void showMessage(const char* text, Screen next);
void startMatch(const game::Config& cfg, bool franchiseGame);
void startDemo();
// franchise_ui.cpp
void franchiseFrame(float dt);
void startFranchiseGame();
void franchiseGameFinished();
const char* teamLine(int team, char* buf, int len);     // "CAKERS (12-4)"

} // namespace app
