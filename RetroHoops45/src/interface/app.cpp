// RetroHoops45 - application: title, menus, Quick Play setup, settings,
// controls/remapping, match session (pause, subs, timeouts, sim-to-end,
// final box score). Franchise screens live in franchise_ui.cpp.
#include "app_internal.h"
#include "engine/rasterizer.h"
#include "engine/font.h"
#include "engine/renderer.h"
#include "gameplay/physics.h"
#include "platform/display.h"
#include "platform/input.h"
#include "platform/nspire_platform.h"
#include <stdio.h>
#include <string.h>

namespace app {

Ctx g;
game::Match g_match;
roster::Player g_league[roster::LEAGUE_SIZE];
franchise::State g_fr;

static uint16_t s_frozen[display::W * display::H];   // last match frame (pause / menus over the game)
static game::Input s_pending;                         // button edges not yet consumed by a tick
static float s_demoT = 0;

void go(Screen s) {
    g.screen = s;
    g.sel = 0;
    g.scroll = 0;
    g.page = 0;
    g.aux = -1;
}

void showMessage(const char* text, Screen next) {
    snprintf(g.message, sizeof(g.message), "%s", text);
    g.messageNext = next;
    go(S_MESSAGE);
}

static input::Key key(int action) { return (input::Key)g.cfg.keys[action]; }

// ------------------------------------------------------------------ input
static void readStick(float* mx, float* my) {
    float x = 0, y = 0;
    if (!input::touchVector(&x, &y)) {
        x = (float)((input::down(input::K_RIGHT) ? 1 : 0) - (input::down(input::K_LEFT) ? 1 : 0));
        y = (float)((input::down(input::K_UP) ? 1 : 0) - (input::down(input::K_DOWN) ? 1 : 0));
    }
    // number pad: 8/2/4/6 and diagonals 7/9/1/3
    float nx = 0, ny = 0;
    if (input::down(input::K_8) || input::down(input::K_7) || input::down(input::K_9)) ny += 1;
    if (input::down(input::K_2) || input::down(input::K_1) || input::down(input::K_3)) ny -= 1;
    if (input::down(input::K_6) || input::down(input::K_9) || input::down(input::K_3)) nx += 1;
    if (input::down(input::K_4) || input::down(input::K_7) || input::down(input::K_1)) nx -= 1;
    if (nx != 0 || ny != 0) { x = nx; y = ny; }
    float l2 = x * x + y * y;
    if (l2 > 1.0f) { float inv = 1.0f / m3d::fsqrt(l2); x *= inv; y *= inv; }
    *mx = x; *my = y;
}

static void gatherInput() {
    game::Input& in = s_pending;
    readStick(&in.mx, &in.my);
    in.sprint = input::down(key(settings::ACT_SPRINT));
    in.shootDown = input::down(key(settings::ACT_SHOOT));
    in.passDown = input::down(key(settings::ACT_PASS));
    // edges accumulate until a simulation tick consumes them
    in.shootPressed |= input::pressed(key(settings::ACT_SHOOT));
    in.shootReleased |= input::released(key(settings::ACT_SHOOT));
    in.passPressed |= input::pressed(key(settings::ACT_PASS));
    in.movePressed |= input::pressed(key(settings::ACT_MOVE));
    in.lobPressed |= input::pressed(key(settings::ACT_LOB));
    in.foulPressed |= input::pressed(key(settings::ACT_FOUL));
    in.cameraPressed |= input::pressed(key(settings::ACT_CAMERA));
}

static void consumeEdges() {
    game::Input& in = s_pending;
    in.shootPressed = in.shootReleased = in.passPressed = in.movePressed = in.lobPressed = in.foulPressed = in.cameraPressed = false;
}

// ------------------------------------------------------------------ match session
static game::Config baseConfig() {
    game::Config c;
    c.league = g_league;
    c.difficulty = g.cfg.difficulty;
    c.quality = g.cfg.quality;
    c.shotMeter = g.cfg.shotMeter != 0;
    c.autoSubs = g.cfg.autoSubs != 0;
    c.seed = (uint32_t)(platform::timeUs() & 0x7FFFFFFF) | 1;
    return c;
}

void startMatch(const game::Config& cfg, bool franchiseGame) {
    game::init(g_match, cfg);
    game::enableReplays(g_match, g.cfg.replays && cfg.humanTeam >= 0);
    g_match.userCam = g.cfg.camera;
    g.franchiseGame = franchiseGame;
    g.demo = false;
    g.tickAcc = 0;
    s_pending = game::Input();
    go(S_MATCH);
}

void startDemo() {
    game::Config c = baseConfig();
    uint32_t r = c.seed;
    c.home = (int)(r % teams::NUM_TEAMS);
    c.away = (int)((r / 45 + 1 + c.home) % teams::NUM_TEAMS);
    if (c.away == c.home) c.away = (c.home + 1) % teams::NUM_TEAMS;
    c.humanTeam = -1;
    c.mode = game::MODE_DEMO;
    c.quarterSec = 120;
    c.halftimeSec = 5;
    teams::chooseUniforms(c.home, c.away, &c.homeUniformHome, &c.awayUniformHome);
    game::init(g_match, c);
    game::enableReplays(g_match, false);
    g_match.userCam = game::CAM_BROADCAST;
    g.demo = true;
    g.tickAcc = 0;
    s_demoT = 0;
}

// Advance the simulation by real time (fixed 60 Hz steps, at most 4 per frame:
// a slow frame slows the game down instead of skipping physics).
static void simulate(float dt, bool interactive) {
    game::Match& m = g_match;
    if (interactive) gatherInput();
    g.tickAcc += dt;
    const float T = phys::TICK;
    if (g.tickAcc > 4 * T) g.tickAcc = 4 * T;
    while (g.tickAcc >= T) {
        if (interactive) { game::setInput(m, s_pending); consumeEdges(); }
        else { game::Input none; game::setInput(m, none); }
        game::tick(m);
        g.tickAcc -= T;
    }
}

static void drawMatch(bool withHud) {
    game::render(g_match, 1.0f);
    if (withHud) {
        hud::Options o;
        o.showFps = g.cfg.showFps != 0;
        o.fps = g.fps;
        o.frameMs = g.frameMs;
        o.franchise = g.franchiseGame;
        o.matchLabel = g.label[0] ? g.label : 0;
        hud::draw(g_match, o);
    }
}

static void freezeFrame() { memcpy(s_frozen, display::buffer(), sizeof(s_frozen)); }
static void drawFrozen(bool dim) {
    memcpy(display::buffer(), s_frozen, sizeof(s_frozen));
    ui::begin(0);
    if (dim) raster::fillRectBlend(0, 0, display::W, display::H, 0x0000);
}

static void matchScreen(float dt) {
    game::Match& m = g_match;
    if (input::pressed(key(settings::ACT_PAUSE)) || input::pressed(input::K_ESC)) {
        drawMatch(true);
        freezeFrame();
        go(S_PAUSE);
        return;
    }
    if (m.replayActive && input::anyPressed()) game::skipReplay(m);
    if (m.phase == game::PH_HALFTIME && ui::confirm()) game::skipHalftime(m);
    // watching CPU vs CPU: the camera key still cycles cameras
    if (m.cfg.humanTeam < 0 && input::pressed(key(settings::ACT_CAMERA)))
        m.userCam = (uint8_t)((m.userCam + 1) % game::CAM_FREETHROW);
    simulate(dt, true);
    drawMatch(true);
    if (m.finished && m.phase == game::PH_GAME_OVER && m.phaseT > 3.0f) {
        freezeFrame();
        go(S_POSTGAME);
    }
}

static const char* camName(int c) {
    static const char* const N[] = {"BROADCAST", "FOLLOW", "BASKET"};
    return (c >= 0 && c < 3) ? N[c] : "BROADCAST";
}

static void pauseScreen() {
    game::Match& m = g_match;
    drawFrozen(true);
    int human = m.cfg.humanTeam;
    enum { P_RESUME, P_SUBS, P_TIMEOUT, P_CAMERA, P_BOX, P_CONTROLS, P_SIMREST, P_QUIT, P_N };
    static const char* const L[P_N] = {"RESUME", "SUBSTITUTIONS", "CALL TIMEOUT", "CAMERA", "BOX SCORE", "CONTROLS", "SIM TO END", "QUIT GAME"};
    ui::panel(70, 30, 180, 150, 0x1082, ui::ORANGE);
    font::textCenteredShadow(160, 36, "PAUSED", ui::YELLOW, 0, 2);
    char val[24];
    g.sel = ui::vertical(g.sel, P_N);
    for (int i = 0; i < P_N; ++i) {
        const char* v = 0;
        bool en = true;
        if (i == P_CAMERA) v = camName(m.userCam);
        if (i == P_TIMEOUT) {
            snprintf(val, sizeof(val), "%d LEFT", human >= 0 ? m.timeouts[human] : 0);
            v = val;
            en = human >= 0 && m.timeouts[human] > 0;
        }
        if (i == P_SUBS) en = human >= 0;
        ui::row(76, 56 + i * 15, 168, L[i], v, g.sel == i, en);
    }
    char per[40];
    snprintf(per, sizeof(per), "%s %d - %d %s", teams::abbr(m.cfg.home), m.score[0], m.score[1], teams::abbr(m.cfg.away));
    font::textCentered(160, 188, per, ui::WHITE);
    ui::footer("ENTER: SELECT   ESC: RESUME");
    if (g.sel == P_CAMERA && ui::horizontal() != 0) m.userCam = (uint8_t)((m.userCam + 1) % game::CAM_FREETHROW);
    if (ui::back()) { g.screen = S_MATCH; return; }
    if (!ui::confirm()) return;
    switch (g.sel) {
    case P_RESUME: g.screen = S_MATCH; break;
    case P_SUBS: if (human >= 0) { go(S_SUBS); g.subOut = -1; } break;
    case P_TIMEOUT:
        if (human >= 0) {
            if (game::callTimeout(m, human)) g.screen = S_MATCH;
            else showMessage("TIMEOUT NOT AVAILABLE RIGHT NOW", S_PAUSE);
        }
        break;
    case P_CAMERA: m.userCam = (uint8_t)((m.userCam + 1) % game::CAM_FREETHROW); break;
    case P_BOX: g.page = 0; g.screen = S_POSTGAME; g.aux = 1; break;   // aux 1: view only, back to pause
    case P_CONTROLS: g.back = S_PAUSE; go(S_HELP); g.page = 1; break;
    case P_SIMREST: g.sel = 0; g.screen = S_SIMREST; g.aux = 0; break;
    case P_QUIT: g.sel = 1; g.screen = S_QUIT_CONFIRM; break;
    }
}

static void quitConfirm() {
    drawFrozen(true);
    ui::panel(50, 70, 220, 80, 0x1082, ui::RED);
    font::textCenteredShadow(160, 78, "QUIT THIS GAME?", ui::WHITE, 0, 1);
    font::textCentered(160, 92, g.franchiseGame ? "THE GAME WILL STAY UNPLAYED" : "THE RESULT IS LOST", 0xC618);
    g.sel = ui::vertical(g.sel, 2);
    ui::row(80, 108, 160, "YES, QUIT", 0, g.sel == 0);
    ui::row(80, 124, 160, "NO, KEEP PLAYING", 0, g.sel == 1);
    if (ui::back()) { go(S_PAUSE); return; }
    if (ui::confirm()) {
        if (g.sel == 1) { go(S_PAUSE); return; }
        if (g.franchiseGame) { g.franchiseGame = false; startDemo(); go(S_FR_HUB); }
        else { startDemo(); go(S_MAIN); }
    }
}

static void subsScreen() {
    game::Match& m = g_match;
    int side = m.cfg.humanTeam;
    if (side < 0) { go(S_PAUSE); return; }
    drawFrozen(true);
    ui::panel(10, 8, 300, 206, 0x1082, ui::ORANGE);
    font::textCenteredShadow(160, 13, g.subOut < 0 ? "SUB OUT: PICK A PLAYER" : "SUB IN: PICK FROM BENCH", ui::YELLOW, 0, 1);
    int ids[game::MAX_ROSTER], n = 0;
    for (int i = 0; i < 5; ++i) ids[n++] = m.lineup[side][i];
    for (int i = 0; i < m.rosterN[side]; ++i) {
        int id = game::playerId(side, i);
        if (m.pl[id].active && !m.pl[id].onCourt) ids[n++] = id;
    }
    g.sel = ui::vertical(g.sel, n);
    font::text(20, 26, "PLAYER", ui::ORANGE);
    font::text(150, 26, "POS OVR  PTS PF ENERGY", ui::ORANGE);
    for (int i = 0; i < n; ++i) {
        const game::GPlayer& p = m.pl[ids[i]];
        int y = 36 + i * 15 + (i >= 5 ? 6 : 0);
        bool queued = false;
        for (int q = 0; q < m.subQN[side]; ++q) if (m.subQ[side][q][0] == ids[i] || m.subQ[side][q][1] == ids[i]) queued = true;
        char buf[48];
        snprintf(buf, sizeof(buf), "%s%s", ids[i] == g.subOut ? "> " : "", game::playerName(p));
        ui::row(16, y, 288, buf, 0, g.sel == i, !(g.subOut >= 0 && i < 5) && p.fouls < 6);
        snprintf(buf, sizeof(buf), "%-3s %2d  %3d  %d", roster::posName(p.info->pos), p.info->ovr, p.box.pts, p.fouls);
        font::text(150, y + 3, buf, queued ? ui::CYAN : ui::WHITE);
        uint16_t ec = p.energy > 70 ? ui::GREEN : (p.energy > 45 ? ui::YELLOW : ui::RED);
        ui::bar(254, y + 4, 44, 5, (int)p.energy, 100, ec);
    }
    raster::hline(16, 303, 36 + 5 * 15 + 2, ui::GREY);
    ui::footer(m.phase == game::PH_LIVE ? "SUBS ENTER AT THE NEXT DEAD BALL   ESC: BACK" : "ENTER: PICK   ESC: BACK");
    if (ui::back()) { if (g.subOut >= 0) g.subOut = -1; else go(S_PAUSE); return; }
    if (!ui::confirm()) return;
    int id = ids[g.sel];
    if (g.subOut < 0) {
        if (g.sel < 5) { g.subOut = id; g.sel = 5 < n ? 5 : 0; }
    } else if (g.sel >= 5 && m.pl[id].fouls < 6) {
        game::substitute(m, side, g.subOut, id);
        g.subOut = -1;
        g.sel = 0;
    }
}

static void simRestScreen() {
    game::Match& m = g_match;
    if (g.aux == 0) {
        drawFrozen(true);
        ui::panel(40, 70, 240, 80, 0x1082, ui::ORANGE);
        font::textCenteredShadow(160, 78, "SIM TO THE END?", ui::WHITE, 0, 1);
        font::textCentered(160, 92, "THE CPU PLAYS THE REST WITH THE", 0xC618);
        font::textCentered(160, 101, "SAME MATCH ENGINE", 0xC618);
        g.sel = ui::vertical(g.sel, 2);
        ui::row(80, 114, 160, "SIM", 0, g.sel == 0);
        ui::row(80, 130, 160, "CANCEL", 0, g.sel == 1);
        if (ui::back() || (ui::confirm() && g.sel == 1)) { go(S_PAUSE); return; }
        if (ui::confirm()) {
            m.cfg.humanTeam = -1;
            m.human = -1;
            m.meter.active = false;
            game::enableReplays(m, false);
            g.aux = 1;
        }
        return;
    }
    // headless engine ticks, about 0.12 s of CPU per frame
    uint64_t t0 = platform::timeUs();
    int n = 0;
    while (!m.finished && (platform::timeUs() - t0 < 120000 || n < 60)) {
        game::Input none;
        game::setInput(m, none);
        game::tick(m);
        if (m.replayActive) game::skipReplay(m);
        if (m.phase == game::PH_HALFTIME) m.phaseT = m.cfg.halftimeSec;   // nobody is watching the break
        ++n;
        if (n > 20000) break;
    }
    drawFrozen(true);
    ui::panel(40, 80, 240, 60, 0x1082, ui::ORANGE);
    font::textCenteredShadow(160, 88, "SIMULATING...", ui::YELLOW, 0, 1);
    char buf[48], clk[12];
    ui::fmtClock(clk, sizeof(clk), m.clock);
    snprintf(buf, sizeof(buf), "Q%d %s   %s %d - %d %s", m.quarter, clk, teams::abbr(m.cfg.home), m.score[0], m.score[1], teams::abbr(m.cfg.away));
    font::textCentered(160, 104, buf, ui::WHITE);
    float total = m.cfg.quarterSec * 4;
    float done = m.quarter > 4 ? total : (m.quarter - 1) * m.cfg.quarterSec + (m.cfg.quarterSec - m.clock);
    ui::bar(60, 120, 200, 6, (int)done, (int)total, ui::GREEN);
    if (m.finished) {
        m.phaseT = 10;
        drawMatch(false);
        freezeFrame();
        go(S_POSTGAME);
    }
}

static int playerOfGame(const game::Match& m) {
    int winner = m.score[0] > m.score[1] ? 0 : 1;
    int best = -1, bv = -1;
    for (int i = 0; i < m.rosterN[winner]; ++i) {
        const game::GPlayer& p = m.pl[game::playerId(winner, i)];
        if (!p.active) continue;
        int v = p.box.pts * 2 + (p.box.oreb + p.box.dreb) + p.box.ast + p.box.stl * 2 + p.box.blk * 2 - p.box.tov;
        if (v > bv) { bv = v; best = game::playerId(winner, i); }
    }
    return best;
}

static void postgameScreen() {
    game::Match& m = g_match;
    bool viewOnly = g.aux == 1;
    ui::begin(0);
    ui::background(0x0841, 0x18E6);
    int pages = 3;
    int d = ui::horizontal();
    if (d) g.page = (g.page + pages + d) % pages;
    char buf[64];
    int potg = m.finished ? playerOfGame(m) : -1;
    if (g.page == 0) {
        ui::title(m.finished ? "FINAL" : "BOX SCORE");
        // big score with emblems
        for (int side = 0; side < 2; ++side) {
            int team = side == 0 ? m.cfg.home : m.cfg.away;
            int cx = side == 0 ? 70 : 250;
            ui::emblem(team, cx, 42, 14);
            font::textCenteredShadow(cx, 59, teams::name(team), ui::WHITE, 0, 1);
            snprintf(buf, sizeof(buf), "%d", m.score[side]);
            font::bigShadow(cx - font::bigWidth(buf, 3) / 2, 68, buf, (m.finished && m.score[side] > m.score[1 - side]) ? ui::YELLOW : ui::WHITE, 0, 3);
        }
        if (m.quarter > 4) font::textCentered(160, 80, m.quarter > 5 ? "MULTIPLE OT" : "OVERTIME", ui::ORANGE);
        // quarter scores (left) and player of the game (right)
        int nq = m.quarter < 4 ? 4 : m.quarter;
        if (nq > 7) nq = 7;
        int qx = 12, qw = nq > 4 ? 19 : 24;
        for (int q = 0; q < nq; ++q) {
            if (q < 4) snprintf(buf, sizeof(buf), "Q%d", q + 1); else snprintf(buf, sizeof(buf), "O%d", q - 3);
            font::textRight(qx + 44 + q * qw, 106, buf, ui::ORANGE);
        }
        for (int side = 0; side < 2; ++side) {
            font::text(qx, 115 + side * 9, teams::abbr(side == 0 ? m.cfg.home : m.cfg.away), ui::WHITE);
            for (int q = 0; q < nq; ++q) {
                snprintf(buf, sizeof(buf), "%d", m.qscore[side][q < 10 ? q : 9]);
                font::textRight(qx + 44 + q * qw, 115 + side * 9, buf, ui::WHITE);
            }
        }
        if (potg >= 0) {
            const game::GPlayer& p = m.pl[potg];
            font::textCentered(250, 104, "PLAYER OF THE GAME", ui::ORANGE);
            font::textCenteredShadow(250, 113, game::playerName(p), ui::YELLOW, 0, 1);
            snprintf(buf, sizeof(buf), "%d PTS  %d REB  %d AST", p.box.pts, p.box.oreb + p.box.dreb, p.box.ast);
            font::textCentered(250, 122, buf, ui::WHITE);
            snprintf(buf, sizeof(buf), "%d STL  %d BLK  %d/%d FG", p.box.stl, p.box.blk, p.box.fgm, p.box.fga);
            font::textCentered(250, 131, buf, ui::WHITE);
        }
        raster::hline(10, display::W - 11, 141, ui::GREY);
        hud::teamTotals(m, 146);
    } else {
        ui::title(g.page == 1 ? "HOME BOX SCORE" : "AWAY BOX SCORE");
        hud::boxScore(m, g.page - 1, 30, potg);
    }
    snprintf(buf, sizeof(buf), GLYPH_LEFT GLYPH_RIGHT ": PAGE %d/3   ENTER: %s", g.page + 1, viewOnly ? "BACK" : "CONTINUE");
    ui::footer(buf);
    if (viewOnly && (ui::back() || ui::confirm())) { go(S_PAUSE); return; }
    if (!viewOnly && ui::confirm()) {
        if (g.franchiseGame) franchiseGameFinished();
        else { startDemo(); go(S_MAIN); }
    }
}

// ------------------------------------------------------------------ title / main
static void demoBackground(float dt, bool dim) {
    game::Match& m = g_match;
    if (!g.demo) startDemo();
    s_demoT += dt;
    simulate(dt, false);
    if (m.finished || s_demoT > 240.0f) startDemo();
    game::render(m, 1.0f);
    ui::begin(dt);
    if (dim) raster::fillRectBlend(0, 0, display::W, display::H, 0x0000);
}

static void logo(int y) {
    font::textCenteredShadow(162, y + 2, "RETRO HOOPS", 0x0000, 0x0000, 3);
    font::textCenteredShadow(160, y, "RETRO HOOPS", ui::ORANGE, 0x7800, 3);
    font::textCenteredShadow(160, y + 26, "4 5", ui::YELLOW, 0x0000, 3);
    // little bouncing ball
    float t = ui::time();
    float h = (float)(t * 3.0f - (int)(t * 3.0f));
    int by = y + 32 - (int)(14.0f * 4.0f * h * (1.0f - h));
    raster::fillCircle(110, by, 6, ui::ORANGE);
    raster::hline(104, 116, by, 0x0000);
    raster::vline(110, by - 6, by + 6, 0x0000);
}

static void titleScreen(float dt) {
    demoBackground(dt, false);
    raster::fillRectBlend(0, 40, display::W, 80, 0x0000);
    logo(48);
    if (((int)(ui::time() * 2.0f)) & 1) font::textCenteredShadow(160, 150, "PRESS ENTER", ui::WHITE, 0, 2);
    font::textCenteredShadow(160, 228, "ORIGINAL RETRO BASKETBALL FOR TI-NSPIRE CX II", 0xC618, 0, 1);
    if (ui::confirm() || input::pressed(input::K_ESC) || input::pressed(key(settings::ACT_SHOOT))) go(S_MAIN);
}

static void mainScreen(float dt) {
    demoBackground(dt, true);
    logo(12);
    enum { M_QUICK, M_FRAN, M_CONTROLS, M_SETTINGS, M_HELP, M_QUIT, M_N };
    static const char* const L[M_N] = {"QUICK PLAY", "FRANCHISE", "CONTROLS", "SETTINGS", "HOW TO PLAY", "QUIT"};
    g.sel = ui::vertical(g.sel, M_N);
    for (int i = 0; i < M_N; ++i) ui::row(90, 84 + i * 17, 140, L[i], 0, g.sel == i);
    ui::footer("ENTER: SELECT   " GLYPH_UP GLYPH_DOWN ": MOVE");
    if (ui::back()) { go(S_TITLE); return; }
    if (!ui::confirm()) return;
    switch (g.sel) {
    case M_QUICK: go(S_QUICK); break;
    case M_FRAN: go(S_FR_MENU); break;
    case M_CONTROLS: g.back = S_MAIN; go(S_CONTROLS); break;
    case M_SETTINGS: g.back = S_MAIN; go(S_SETTINGS); break;
    case M_HELP: g.back = S_MAIN; go(S_HELP); break;
    case M_QUIT: g.quit = true; break;
    }
}

// ------------------------------------------------------------------ quick play setup
static int teamOvr(const roster::Player* league, int team) {
    int s = 0;
    for (int i = 0; i < 5; ++i) s += league[roster::index(team, i)].ovr;
    return s / 5;
}

static void teamCard(int team, int x, const char* tag, bool uniHome) {
    ui::panel(x, 28, 136, 72, 0x10A2, ui::teamColor(team, 0));
    ui::emblem(team, x + 20, 54, 16);
    font::text(x + 40, 31, tag, ui::ORANGE);
    font::textShadow(x + 40, 40, teams::city(team), ui::WHITE, 0);
    font::textShadow(x + 40, 49, teams::name(team), ui::YELLOW, 0);
    char buf[32];
    snprintf(buf, sizeof(buf), "OVR %d", teamOvr(g_league, team));
    font::text(x + 40, 59, buf, 0xC618);
    font::text(x + 40, 68, teams::styleName(teams::def(team).style), 0xC618);
    // uniform swatch
    teams::Uniform u = teams::uniform(team, uniHome);
    raster::fillRect(x + 40, 81, 16, 11, teams::color565(u.jersey));
    raster::fillRect(x + 58, 81, 16, 11, teams::color565(u.shorts));
    raster::rect(x + 40, 81, 34, 11, 0x0000);
    font::text(x + 78, 83, uniHome ? "HOME" : "AWAY", ui::WHITE);
}

static void quickScreen() {
    QuickSetup& q = g.quick;
    ui::begin(0);
    ui::background(0x0006, 0x3000);
    ui::title("QUICK PLAY");
    bool custom = g.cfg.quarterChoice == settings::NUM_QUARTER_CHOICES - 1;
    enum { Q_HOME, Q_AWAY, Q_SIDE, Q_HUNI, Q_AUNI, Q_DIFF, Q_QLEN, Q_CUSTOM, Q_START, Q_N };
    int rows[Q_N], nr = 0;
    for (int i = 0; i < Q_N; ++i) if (i != Q_CUSTOM || custom) rows[nr++] = i;
    if (g.sel >= nr) g.sel = nr - 1;
    g.sel = ui::vertical(g.sel, nr);
    int cur = rows[g.sel];
    int d = ui::horizontal();
    bool teamsChanged = false;
    if (d) {
        switch (cur) {
        case Q_HOME: q.home = (q.home + teams::NUM_TEAMS + d) % teams::NUM_TEAMS; if (q.home == q.away) q.home = (q.home + teams::NUM_TEAMS + d) % teams::NUM_TEAMS; teamsChanged = true; break;
        case Q_AWAY: q.away = (q.away + teams::NUM_TEAMS + d) % teams::NUM_TEAMS; if (q.home == q.away) q.away = (q.away + teams::NUM_TEAMS + d) % teams::NUM_TEAMS; teamsChanged = true; break;
        case Q_SIDE: q.side = (q.side + 3 + d) % 3; break;
        case Q_HUNI: q.homeUni ^= 1; break;
        case Q_AUNI: q.awayUni ^= 1; break;
        case Q_DIFF: g.cfg.difficulty = (uint8_t)((g.cfg.difficulty + 3 + d) % 3); break;
        case Q_QLEN: g.cfg.quarterChoice = (uint8_t)((g.cfg.quarterChoice + settings::NUM_QUARTER_CHOICES + d) % settings::NUM_QUARTER_CHOICES); break;
        case Q_CUSTOM: { int v = g.cfg.customMinutes + d; g.cfg.customMinutes = (uint8_t)(v < 1 ? 20 : (v > 20 ? 1 : v)); break; }
        default: break;
        }
    }
    if (teamsChanged) {
        bool hh, ah;
        teams::chooseUniforms(q.home, q.away, &hh, &ah);
        q.homeUni = hh ? 0 : 1;
        q.awayUni = ah ? 0 : 1;
    }
    teamCard(q.away, 6, "AWAY", q.awayUni == 0);
    teamCard(q.home, 178, "HOME", q.homeUni == 0);
    font::textCenteredShadow(160, 56, "AT", ui::WHITE, 0, 2);
    static const char* const SIDE[3] = {"HOME TEAM", "AWAY TEAM", "WATCH CPU VS CPU"};
    static const char* const DIFF[3] = {"EASY", "NORMAL", "HARD"};
    char qlen[24], cm[16];
    settings::quarterLabel(g.cfg, qlen, sizeof(qlen));
    snprintf(cm, sizeof(cm), "%d MIN", g.cfg.customMinutes);
    int y = 104;
    for (int i = 0; i < nr; ++i) {
        const char* label = "";
        const char* val = 0;
        switch (rows[i]) {
        case Q_HOME: label = "HOME TEAM"; val = teams::name(q.home); break;
        case Q_AWAY: label = "AWAY TEAM"; val = teams::name(q.away); break;
        case Q_SIDE: label = "YOU PLAY"; val = SIDE[q.side]; break;
        case Q_HUNI: label = "HOME UNIFORM"; val = q.homeUni == 0 ? "HOME" : "AWAY"; break;
        case Q_AUNI: label = "AWAY UNIFORM"; val = q.awayUni == 0 ? "HOME" : "AWAY"; break;
        case Q_DIFF: label = "DIFFICULTY"; val = DIFF[g.cfg.difficulty]; break;
        case Q_QLEN: label = "QUARTER LENGTH"; val = qlen; break;
        case Q_CUSTOM: label = "CUSTOM MINUTES"; val = cm; break;
        case Q_START: label = "START GAME"; break;
        }
        ui::row(30, y, 260, label, val, g.sel == i);
        y += 13;
    }
    ui::footer(GLYPH_LEFT GLYPH_RIGHT ": CHANGE   ENTER: START   ESC: BACK");
    if (ui::back()) { settings::store(g.cfg); go(S_MAIN); return; }
    if (ui::confirm()) {
        if (cur != Q_START) { g.sel = nr - 1; return; }
        settings::store(g.cfg);
        game::Config c = baseConfig();
        c.mode = game::MODE_QUICK;
        c.home = q.home;
        c.away = q.away;
        c.humanTeam = q.side == 2 ? -1 : q.side;
        c.homeUniformHome = q.homeUni == 0;
        c.awayUniformHome = q.awayUni == 0;
        c.quarterSec = settings::quarterSeconds(g.cfg);
        c.halftimeSec = 45;
        c.halftimeSkippable = true;
        c.allowLebon = true;          // the secret: only the Quick Play Cakers
        snprintf(g.label, sizeof(g.label), "QUICK PLAY");
        startMatch(c, false);
    }
}

// ------------------------------------------------------------------ settings
static void settingsScreen() {
    settings::Settings& s = g.cfg;
    ui::begin(0);
    ui::background(0x0841, 0x0010);
    ui::title("SETTINGS");
    enum { T_GFX, T_FPS, T_METER, T_REPLAY, T_SUBS, T_CAM, T_DIFF, T_QLEN, T_CUSTOM, T_CONTROLS, T_BACK, T_N };
    g.sel = ui::vertical(g.sel, T_N);
    int d = ui::horizontal();
    if (d) {
        switch (g.sel) {
        case T_GFX: s.quality = (uint8_t)((s.quality + 3 + d) % 3); break;
        case T_FPS: s.showFps ^= 1; break;
        case T_METER: s.shotMeter ^= 1; break;
        case T_REPLAY: s.replays ^= 1; break;
        case T_SUBS: s.autoSubs ^= 1; break;
        case T_CAM: s.camera = (uint8_t)((s.camera + 3 + d) % 3); break;
        case T_DIFF: s.difficulty = (uint8_t)((s.difficulty + 3 + d) % 3); break;
        case T_QLEN: s.quarterChoice = (uint8_t)((s.quarterChoice + settings::NUM_QUARTER_CHOICES + d) % settings::NUM_QUARTER_CHOICES); break;
        case T_CUSTOM: { int v = s.customMinutes + d; s.customMinutes = (uint8_t)(v < 1 ? 20 : (v > 20 ? 1 : v)); break; }
        default: break;
        }
    }
    static const char* const Q[3] = {"LOW", "MEDIUM", "HIGH"};
    static const char* const DIFF[3] = {"EASY", "NORMAL", "HARD"};
    char qlen[24], cm[16];
    settings::quarterLabel(s, qlen, sizeof(qlen));
    snprintf(cm, sizeof(cm), "%d MIN", s.customMinutes);
    const char* labels[T_N] = {"GRAPHICS", "FPS COUNTER", "SHOT METER", "REPLAYS", "AUTO SUBSTITUTIONS", "DEFAULT CAMERA",
                               "DIFFICULTY", "QUICK PLAY QUARTER", "CUSTOM MINUTES", "CONTROLS / REMAP", "BACK"};
    const char* vals[T_N] = {Q[s.quality], s.showFps ? "ON" : "OFF", s.shotMeter ? "ON" : "OFF", s.replays ? "ON" : "OFF",
                             s.autoSubs ? "ON" : "OFF", camName(s.camera), DIFF[s.difficulty], qlen, cm, 0, 0};
    for (int i = 0; i < T_N; ++i) ui::row(30, 32 + i * 16, 260, labels[i], vals[i], g.sel == i);
    font::textCentered(160, 212, "FRANCHISE ALWAYS USES 4-MINUTE QUARTERS", 0x8C71);
    ui::footer(GLYPH_LEFT GLYPH_RIGHT ": CHANGE   ESC: SAVE + BACK");
    bool leave = ui::back() || (ui::confirm() && g.sel == T_BACK);
    if (ui::confirm() && g.sel == T_CONTROLS) { go(S_CONTROLS); g.back = S_SETTINGS; return; }
    if (leave) {
        settings::sanitize(s);
        if (!settings::store(s)) { showMessage("COULD NOT SAVE SETTINGS", g.back == S_SETTINGS ? S_MAIN : g.back); return; }
        Screen b = g.back == S_SETTINGS ? S_MAIN : g.back;
        go(b);
    }
}

// ------------------------------------------------------------------ controls + remap
static void controlsScreen() {
    settings::Settings& s = g.cfg;
    ui::begin(0);
    ui::background(0x0841, 0x0010);
    ui::title("CONTROLS");
    int n = settings::NUM_ACTIONS + 2;
    if (g.remapWaiting) {
        // capture the next key press
        for (int k = 0; k < input::KEY_COUNT; ++k) {
            if (!input::pressed((input::Key)k)) continue;
            input::Key key = (input::Key)k;
            if (key == input::K_ESC && g.sel != settings::ACT_PAUSE) { g.remapWaiting = false; break; }
            if (settings::keyReserved(key) || key == input::K_ENTER || key == input::K_CLICK) continue;
            for (int a = 0; a < settings::NUM_ACTIONS; ++a)
                if (a != g.sel && s.keys[a] == k) s.keys[a] = s.keys[g.sel];   // swap with the old owner
            s.keys[g.sel] = (uint8_t)k;
            g.remapWaiting = false;
            break;
        }
    } else {
        g.sel = ui::vertical(g.sel, n);
    }
    font::text(30, 30, "MOVE: TOUCHPAD OR 8 4 6 2 (7 9 1 3 DIAGONALS)", ui::CYAN);
    for (int a = 0; a < settings::NUM_ACTIONS; ++a) {
        const char* v = (g.remapWaiting && g.sel == a) ? "PRESS A KEY..." : input::keyName((input::Key)s.keys[a]);
        ui::row(30, 42 + a * 15, 260, settings::actionName(a), v, g.sel == a);
    }
    ui::row(30, 42 + settings::NUM_ACTIONS * 15, 260, "RESET TO DEFAULTS", 0, g.sel == settings::NUM_ACTIONS);
    ui::row(30, 42 + (settings::NUM_ACTIONS + 1) * 15, 260, "BACK", 0, g.sel == settings::NUM_ACTIONS + 1);
    if (g.sel < settings::NUM_ACTIONS) font::textCentered(160, 200, settings::actionHelp(g.sel), ui::YELLOW);
    font::textCentered(160, 212, "ESC ALWAYS PAUSES. MENUS: ENTER / CLICK", 0x8C71);
    ui::footer(g.remapWaiting ? "PRESS THE NEW KEY (ESC: CANCEL)" : "ENTER: REMAP   ESC: SAVE + BACK");
    if (g.remapWaiting) return;
    if (ui::back() || (ui::confirm() && g.sel == settings::NUM_ACTIONS + 1)) {
        settings::sanitize(s);
        settings::store(s);
        Screen b = g.back;
        go(b);
        if (b == S_SETTINGS) g.back = S_MAIN;
        return;
    }
    if (ui::confirm()) {
        if (g.sel == settings::NUM_ACTIONS) settings::defaultKeys(s);
        else g.remapWaiting = true;
    }
}

// ------------------------------------------------------------------ how to play
static void helpScreen() {
    ui::begin(0);
    ui::background(0x0841, 0x2000);
    static const char* const PAGES[3][14] = {
        {"SHOOTING",
         "HOLD SHOOT TO RISE, RELEASE AT THE TOP.",
         "THE METER FILLS AS YOU HOLD: LET GO IN THE",
         "GREEN WINDOW FOR A GUARANTEED BASKET",
         "(UNLESS IT IS LEGALLY BLOCKED).",
         "GREEN SIZE: SHOOTING SKILL, CONTEST, ENERGY.",
         "OUTSIDE THE GREEN: SKILL, DISTANCE, SHOT",
         "TYPE, TIMING, DEFENDER AND MOVEMENT DECIDE.",
         "QUICK TAP = PUMP FAKE (USES YOUR DRIBBLE).",
         "SHOOT WHILE DRIVING NEAR THE RIM = LAYUP",
         "OR DUNK. LOB + A CUTTER = ALLEY-OOP.",
         "FREE THROWS USE THE SAME METER.",
         "", ""},
        {"CONTROLS",
         "MOVE    TOUCHPAD / 8 4 6 2 (+7 9 1 3)",
         "", "", "", "", "", "", "", "", "",
         "ESC     PAUSE (ALWAYS)",
         "", ""},
        {"RULES + TIPS",
         "24 SHOT CLOCK (14 AFTER AN OFFENSIVE BOARD).",
         "TRAVEL, DOUBLE DRIBBLE, BACKCOURT, 3 SECONDS,",
         "GOALTENDING AND 5-SECOND INBOUNDS ARE CALLED.",
         "BODY CONTACT DECIDES FOULS: CHARGES, BLOCKS,",
         "REACH-INS, PUSHES. 5 TEAM FOULS = BONUS.",
         "6 PERSONAL FOULS = FOULED OUT.",
         "SPRINTING DRAINS ENERGY: TIRED PLAYERS",
         "SHOOT WORSE AND MOVE SLOWER. USE SUBS.",
         "STEAL FROM THE SIDE, NOT THROUGH THE BODY.",
         "BLOCK BY JUMPING WITH THE SHOOTER.",
         "TRAILING LATE? PRESS FOUL TO STOP THE CLOCK.",
         "", ""}};
    int d = ui::horizontal();
    if (d) g.page = (g.page + 3 + d) % 3;
    ui::title(PAGES[g.page][0]);
    for (int i = 1; i < 14; ++i) font::text(16, 28 + i * 12, PAGES[g.page][i], ui::WHITE);
    if (g.page == 1) {
        for (int a = 0; a < settings::NUM_ACTIONS - 1; ++a) {
            char buf[64];
            snprintf(buf, sizeof(buf), "%-7s %s", input::keyName((input::Key)g.cfg.keys[a]), settings::actionHelp(a));
            font::text(16, 28 + (2 + a) * 12, buf, a % 2 ? 0xC618 : ui::WHITE);
        }
        font::text(16, 28 + 10 * 12, "MENUS   ENTER / TOUCHPAD CLICK, ESC = BACK", 0xC618);
    }
    char f[48];
    snprintf(f, sizeof(f), GLYPH_LEFT GLYPH_RIGHT ": PAGE %d/3   ESC: BACK", g.page + 1);
    ui::footer(f);
    if (ui::back() || ui::confirm()) go(g.back);
}

static void messageScreen() {
    ui::begin(0);
    ui::background(0x0841, 0x0010);
    ui::panel(30, 80, 260, 60, 0x1082, ui::ORANGE);
    font::textCenteredShadow(160, 96, g.message, ui::WHITE, 0, 1);
    font::textCentered(160, 120, "PRESS ENTER", 0xC618);
    if (ui::confirm() || ui::back()) go(g.messageNext);
}

// ------------------------------------------------------------------ main loop
void init() {
    settings::load(g.cfg);
#ifdef RH_DEBUG
    g.cfg.showFps = 1;          // debug build: FPS / frame-time overlay always on
#endif
    roster::generateLeague(g_league, roster::DEFAULT_SEED);
    bool hh, ah;
    teams::chooseUniforms(g.quick.home, g.quick.away, &hh, &ah);
    g.quick.homeUni = hh ? 0 : 1;
    g.quick.awayUni = ah ? 0 : 1;
    g.label[0] = 0;
    startDemo();
    go(S_TITLE);
}

bool frame(float dt) {
    if (dt > 0.25f) dt = 0.25f;
    uint64_t t0 = platform::timeUs();
    switch (g.screen) {
    case S_TITLE: titleScreen(dt); break;
    case S_MAIN: mainScreen(dt); break;
    case S_QUICK: quickScreen(); break;
    case S_CONTROLS: controlsScreen(); break;
    case S_SETTINGS: settingsScreen(); break;
    case S_HELP: helpScreen(); break;
    case S_MATCH: matchScreen(dt); break;
    case S_PAUSE: pauseScreen(); break;
    case S_SUBS: subsScreen(); break;
    case S_SIMREST: simRestScreen(); break;
    case S_POSTGAME: postgameScreen(); break;
    case S_QUIT_CONFIRM: quitConfirm(); break;
    case S_MESSAGE: messageScreen(); break;
    default: franchiseFrame(dt); break;
    }
    // FPS counter (whole frame including present is measured by the caller's dt)
    g.fpsAcc += dt;
    ++g.fpsFrames;
    if (g.fpsAcc >= 1.0f) { g.fps = g.fpsFrames; g.fpsFrames = 0; g.fpsAcc -= 1.0f; }
    g.frameMs = (float)(platform::timeUs() - t0) / 1000.0f;
    return !g.quit;
}

} // namespace app
