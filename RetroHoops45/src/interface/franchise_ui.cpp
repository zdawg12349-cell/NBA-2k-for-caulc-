// RetroHoops45 - Franchise screens: new/continue, hub, schedule, standings,
// team stats, player stats/leaders, roster & lineup, playoff bracket, champion.
#include "app_internal.h"
#include "engine/rasterizer.h"
#include "engine/font.h"
#include "platform/display.h"
#include "platform/input.h"
#include "platform/nspire_platform.h"
#include "system/save.h"
#include <stdio.h>
#include <string.h>

namespace app {

using namespace franchise;

static int s_newTeam = teams::CAKERS;
static int s_newDiff = 1;
static bool s_deleteArmed = false;
static int s_hubSel = 0;            // hub cursor, kept while visiting sub-screens

const char* teamLine(int team, char* buf, int len) {
    snprintf(buf, (size_t)len, "%s (%d-%d)", teams::name(team), g_fr.rec[team].w, g_fr.rec[team].l);
    return buf;
}

static int rankOf(int team) {
    uint8_t order[TEAMS];
    sortedStandings(g_fr, order);
    for (int i = 0; i < TEAMS; ++i) if (order[i] == team) return i + 1;
    return TEAMS;
}

static void autosave() {
    if (!saveState(g_fr)) showMessage("SAVE FAILED - CHECK FREE SPACE", S_FR_HUB);
}

// ------------------------------------------------------------------ menu / new
static void frMenu() {
    ui::begin(0);
    ui::background(0x0006, 0x2000);
    ui::title("FRANCHISE");
    bool has = hasSave();
    enum { F_CONT, F_NEW, F_DEL, F_BACK, F_N };
    g.sel = ui::vertical(g.sel, F_N);
    ui::row(70, 60, 180, "CONTINUE", 0, g.sel == F_CONT, has);
    ui::row(70, 78, 180, "NEW FRANCHISE", 0, g.sel == F_NEW);
    ui::row(70, 96, 180, s_deleteArmed ? "PRESS AGAIN TO DELETE" : "DELETE SAVE", 0, g.sel == F_DEL, has);
    ui::row(70, 114, 180, "BACK", 0, g.sel == F_BACK);
    font::textCentered(160, 150, "45 TEAMS  88 GAMES  TOP 16 PLAYOFFS", ui::WHITE);
    font::textCentered(160, 162, "BEST-OF-3 SERIES  4-MINUTE QUARTERS", ui::WHITE);
    font::textCentered(160, 174, "AUTOSAVES AFTER EVERY GAME DAY", 0xC618);
    ui::footer("ENTER: SELECT   ESC: BACK");
    if (g.sel != F_DEL) s_deleteArmed = false;
    if (ui::back()) { go(S_MAIN); return; }
    if (!ui::confirm()) return;
    switch (g.sel) {
    case F_CONT:
        if (has) {
            int r = loadState(g_fr);
            if (r == save::OK) s_hubSel = 0;
            if (r == save::OK) go(g_fr.phase == PH_CHAMPION ? S_FR_CHAMPION : S_FR_HUB);
            else showMessage(save::resultName((save::Result)r), S_FR_MENU);
        }
        break;
    case F_NEW: go(S_FR_NEW); break;
    case F_DEL:
        if (has) {
            if (s_deleteArmed) { eraseSave(); s_deleteArmed = false; showMessage("FRANCHISE SAVE DELETED", S_FR_MENU); }
            else s_deleteArmed = true;
        }
        break;
    case F_BACK: go(S_MAIN); break;
    }
}

static void frNew() {
    ui::begin(0);
    ui::background(0x0006, 0x2000);
    ui::title("NEW FRANCHISE");
    g.sel = ui::vertical(g.sel, 3);
    int d = ui::horizontal();
    if (d && g.sel == 0) s_newTeam = (s_newTeam + TEAMS + d) % TEAMS;
    if (d && g.sel == 1) s_newDiff = (s_newDiff + 3 + d) % 3;
    int t = s_newTeam;
    ui::panel(40, 30, 240, 104, 0x10A2, ui::teamColor(t, 0));
    ui::emblem(t, 76, 70, 20);
    font::textShadow(106, 38, teams::city(t), ui::WHITE, 0);
    font::textShadow(106, 48, teams::name(t), ui::YELLOW, 0, 2);
    char buf[48];
    int ovr = 0;
    for (int i = 0; i < 5; ++i) ovr += g_league[roster::index(t, i)].ovr;
    snprintf(buf, sizeof(buf), "STARTERS OVR %d", ovr / 5);
    font::text(106, 70, buf, ui::WHITE);
    snprintf(buf, sizeof(buf), "STYLE: %s", teams::styleName(teams::def(t).style));
    font::text(106, 80, buf, ui::WHITE);
    for (int i = 0; i < 5; ++i) {
        const roster::Player& p = g_league[roster::index(t, i)];
        snprintf(buf, sizeof(buf), "%-2s %-12s %d", roster::posName(p.pos), p.last, p.ovr);
        font::text(106, 90 + i * 8, buf, 0xC618);
    }
    static const char* const DIFF[3] = {"EASY", "NORMAL", "HARD"};
    ui::row(50, 144, 220, "TEAM", teams::name(t), g.sel == 0);
    ui::row(50, 160, 220, "DIFFICULTY", DIFF[s_newDiff], g.sel == 1);
    ui::row(50, 176, 220, hasSave() ? "START (REPLACES SAVE)" : "START", 0, g.sel == 2);
    ui::footer(GLYPH_LEFT GLYPH_RIGHT ": CHANGE   ENTER: START   ESC: BACK");
    if (ui::back()) { go(S_FR_MENU); return; }
    if (ui::confirm()) {
        if (g.sel != 2) { g.sel = 2; return; }
        create(g_fr, s_newTeam, s_newDiff, (uint32_t)(platform::timeUs() & 0x7FFFFFFF) | 1);
        s_hubSel = 0;
        if (!saveState(g_fr)) { showMessage("SAVE FAILED - CHECK FREE SPACE", S_FR_HUB); return; }
        go(S_FR_HUB);
    }
}

// ------------------------------------------------------------------ hub
void startFranchiseGame() {
    int home, away;
    if (!userGameToday(g_fr, &home, &away)) return;
    game::Config c;
    c.mode = game::MODE_FRANCHISE;
    c.home = home;
    c.away = away;
    c.humanTeam = home == g_fr.userTeam ? 0 : 1;
    c.league = g_fr.league;
    c.difficulty = g_fr.difficulty;
    c.quality = g.cfg.quality;
    c.shotMeter = g.cfg.shotMeter != 0;
    c.autoSubs = g.cfg.autoSubs != 0;
    c.quarterSec = QUARTER_SEC;            // always 4-minute quarters
    c.halftimeSec = HALFTIME_SEC;          // exactly 45 s
    c.halftimeSkippable = false;
    c.allowLebon = false;                  // never in Franchise
    c.useOrder = true;
    lineupFor(g_fr, home, c.order[0], c.energy[0]);
    lineupFor(g_fr, away, c.order[1], c.energy[1]);
    c.seed = (uint32_t)(platform::timeUs() & 0x7FFFFFFF) | 1;
    teams::chooseUniforms(home, away, &c.homeUniformHome, &c.awayUniformHome);
    dayLabel(g_fr, g.label, sizeof(g.label));
    startMatch(c, true);
}

void franchiseGameFinished() {
    recordPlayedGame(g_fr, g_match);
    g.franchiseGame = false;
    autosave();
    startDemo();
    if (g.screen == S_MESSAGE) return;     // save failure message shown
    go(g_fr.phase == PH_CHAMPION ? S_FR_CHAMPION : S_FR_HUB);
}

static void simDays(int n) {
    for (int i = 0; i < n && g_fr.phase != PH_CHAMPION; ++i) {
        int h, a;
        bool userHad = userGameToday(g_fr, &h, &a);
        simDay(g_fr, true);
        (void)userHad;
    }
    autosave();
}

static void frHub() {
    int& sel = s_hubSel;   // survives trips into the sub-screens
    if (sel < 0 || sel >= 11) sel = 0;
    ui::begin(0);
    int u = g_fr.userTeam;
    ui::background(ui::mix(ui::teamColor(u, 0), 0x0000, 200), 0x0841);
    char buf[96], b2[48];
    // header
    raster::fillRect(0, 0, display::W, 40, 0x0000);
    raster::hline(0, display::W - 1, 40, ui::teamColor(u, 0));
    ui::emblem(u, 20, 20, 16);
    font::textShadow(42, 4, teams::city(u), ui::WHITE, 0);
    font::textShadow(42, 13, teams::name(u), ui::YELLOW, 0, 2);
    snprintf(buf, sizeof(buf), "%d-%d  #%d", g_fr.rec[u].w, g_fr.rec[u].l, rankOf(u));
    font::textRight(316, 6, buf, ui::WHITE);
    dayLabel(g_fr, b2, sizeof(b2));
    font::textRight(316, 18, b2, 0xC618);
    if (g_fr.rec[u].streak) {
        snprintf(buf, sizeof(buf), "STREAK %c%d", g_fr.rec[u].streak > 0 ? 'W' : 'L', g_fr.rec[u].streak > 0 ? g_fr.rec[u].streak : -g_fr.rec[u].streak);
        font::textRight(316, 28, buf, g_fr.rec[u].streak > 0 ? ui::GREEN : ui::RED);
    }
    // next game
    int home, away;
    bool game = userGameToday(g_fr, &home, &away);
    ui::panel(8, 46, 304, 38, 0x10A2, ui::ORANGE);
    if (game) {
        int opp = home == u ? away : home;
        ui::emblem(opp, 28, 65, 12);
        snprintf(buf, sizeof(buf), "NEXT: %s %s", home == u ? "VS" : "AT", teamLine(opp, b2, sizeof(b2)));
        font::textShadow(46, 52, buf, ui::WHITE, 0);
        if (g_fr.phase == PH_PLAYOFFS) {
            for (int i = 0; i < 8; ++i) {
                const Series& s = g_fr.pr[g_fr.playoffRound][i];
                if (s.hi == u || s.lo == u) {
                    int my = s.hi == u ? s.wHi : s.wLo, their = s.hi == u ? s.wLo : s.wHi;
                    snprintf(buf, sizeof(buf), "%s  GAME %d  SERIES %d-%d", roundName(g_fr.playoffRound), s.wHi + s.wLo + 1, my, their);
                }
            }
        } else {
            snprintf(buf, sizeof(buf), "GAME %d OF %d  %s", teamGamesPlayed(g_fr, u) + 1, GAMES_PER_TEAM, home == u ? "HOME" : "AWAY");
        }
        font::text(46, 64, buf, 0xC618);
    } else if (g_fr.phase == PH_REGULAR) {
        font::textShadow(20, 52, "BYE DAY - YOUR TEAM RESTS", ui::WHITE, 0);
        font::text(20, 64, "SIM THE DAY TO CONTINUE", 0xC618);
    } else if (g_fr.phase == PH_PLAYOFFS) {
        font::textShadow(20, 52, g_fr.userEliminated ? "ELIMINATED FROM THE PLAYOFFS" : "WAITING FOR THE NEXT ROUND", ui::WHITE, 0);
        font::text(20, 64, "SIM THE DAY TO FOLLOW THE PLAYOFFS", 0xC618);
    } else {
        snprintf(buf, sizeof(buf), "CHAMPIONS: %s", teams::name(g_fr.champion));
        font::textShadow(20, 52, buf, ui::YELLOW, 0);
    }
    if (g_fr.hasLast) {
        bool won = (g_fr.lastHome == u) == (g_fr.lastHs > g_fr.lastAs);
        snprintf(buf, sizeof(buf), "LAST: %s %d - %d %s  %s", teams::abbr(g_fr.lastHome), g_fr.lastHs, g_fr.lastAs, teams::abbr(g_fr.lastAway), won ? "W" : "L");
        font::text(46, 74, buf, won ? ui::GREEN : ui::RED);
    }
    // menu
    enum { H_PLAY, H_SIM, H_SIM7, H_SCHED, H_STAND, H_TSTATS, H_PSTATS, H_ROSTER, H_BRACKET, H_NEXT, H_EXIT, H_N };
    const char* L[H_N] = {"PLAY GAME", game ? "SIM GAME" : "SIM DAY", "SIM 7 DAYS", "SCHEDULE", "STANDINGS", "TEAM STATS",
                          "PLAYER STATS", "ROSTER + LINEUP", "PLAYOFF BRACKET", "NEXT SEASON", "SAVE + EXIT"};
    bool en[H_N] = {game, g_fr.phase != PH_CHAMPION, g_fr.phase != PH_CHAMPION, true, true, true, true, true,
                    g_fr.phase != PH_REGULAR, g_fr.phase == PH_CHAMPION, true};
    // two-column grid: up/down move by row, left/right by column
    if (ui::up()) sel = sel >= 2 ? sel - 2 : sel + ((H_N - 1 - sel) / 2) * 2;
    if (ui::down()) sel = sel + 2 < H_N ? sel + 2 : sel % 2;
    if (ui::left() && (sel & 1)) --sel;
    if (ui::right() && !(sel & 1) && sel + 1 < H_N) ++sel;
    for (int i = 0; i < H_N; ++i) {
        int col = i % 2, rowi = i / 2;
        ui::row(8 + col * 156, 90 + rowi * 16, 150, L[i], 0, sel == i, en[i]);
    }
    ui::footer(GLYPH_UP GLYPH_DOWN GLYPH_LEFT GLYPH_RIGHT ": MOVE   ENTER: SELECT   ESC: SAVE + EXIT");
    if (ui::back()) { autosave(); go(S_MAIN); return; }
    if (!ui::confirm() || !en[sel]) return;
    switch (sel) {
    case H_PLAY: startFranchiseGame(); break;
    case H_SIM: simDays(1); if (g_fr.phase == PH_CHAMPION && g.screen == S_FR_HUB) go(S_FR_CHAMPION); break;
    case H_SIM7: simDays(7); if (g_fr.phase == PH_CHAMPION && g.screen == S_FR_HUB) go(S_FR_CHAMPION); break;
    case H_SCHED: go(S_FR_SCHEDULE); g.scroll = g_fr.phase == PH_REGULAR ? g_fr.round : ROUNDS - 1; break;
    case H_STAND: go(S_FR_STANDINGS); break;
    case H_TSTATS: go(S_FR_TEAMSTATS); break;
    case H_PSTATS: go(S_FR_PLAYERS); break;
    case H_ROSTER: go(S_FR_ROSTER); break;
    case H_BRACKET: go(S_FR_BRACKET); break;
    case H_NEXT: startNextSeason(g_fr); autosave(); if (g.screen != S_MESSAGE) go(S_FR_HUB); break;
    case H_EXIT: autosave(); if (g.screen != S_MESSAGE) go(S_MAIN); break;
    }
}

// ------------------------------------------------------------------ list helpers
static int scrollList(int count, int visible) {
    if (ui::up()) --g.scroll;
    if (ui::down()) ++g.scroll;
    if (ui::left()) g.scroll -= visible;
    if (ui::right()) g.scroll += visible;
    int maxs = count - visible;
    if (maxs < 0) maxs = 0;
    if (g.scroll > maxs) g.scroll = maxs;
    if (g.scroll < 0) g.scroll = 0;
    return g.scroll;
}

static void listFrame(const char* title) {
    ui::begin(0);
    ui::background(0x0841, 0x0006);
    ui::title(title);
}

// ------------------------------------------------------------------ schedule
static void frSchedule() {
    listFrame("SCHEDULE");
    int u = g_fr.userTeam;
    const int VIS = 15;
    int top = g.scroll - VIS / 2;
    if (top < 0) top = 0;
    if (top > ROUNDS - VIS) top = ROUNDS - VIS;
    if (ui::up() && g.scroll > 0) --g.scroll;
    if (ui::down() && g.scroll < ROUNDS - 1) ++g.scroll;
    if (ui::left()) g.scroll = g.scroll > VIS ? g.scroll - VIS : 0;
    if (ui::right()) g.scroll = g.scroll + VIS < ROUNDS ? g.scroll + VIS : ROUNDS - 1;
    font::text(12, 30, "RND  OPPONENT              RESULT", ui::ORANGE);
    char buf[64];
    for (int i = 0; i < VIS; ++i) {
        int r = top + i;
        int y = 42 + i * 11;
        bool cur = g_fr.phase == PH_REGULAR && r == g_fr.round;
        if (r == g.scroll) raster::fillRect(8, y - 2, 304, 11, 0x3186);
        if (g_fr.bye[r] == u) {
            snprintf(buf, sizeof(buf), "%2d   BYE", r + 1);
            font::text(12, y, buf, 0x8C71);
            continue;
        }
        for (int k = 0; k < GAMES_PER_ROUND; ++k) {
            const Game& G = g_fr.sched[r][k];
            if (G.home != u && G.away != u) continue;
            bool home = G.home == u;
            int opp = home ? G.away : G.home;
            snprintf(buf, sizeof(buf), "%2d   %s %-11s %-6s", r + 1, home ? "VS" : "AT", teams::name(opp), teams::abbr(opp));
            font::text(12, y, buf, cur ? ui::YELLOW : ui::WHITE);
            if (G.flags & GF_PLAYED) {
                int my = home ? G.hs : G.as, th = home ? G.as : G.hs;
                snprintf(buf, sizeof(buf), "%c %d-%d%s%s", my > th ? 'W' : 'L', my, th, (G.flags & GF_OT) ? " OT" : "", (G.flags & GF_USER) ? " *" : "");
                font::text(210, y, buf, my > th ? ui::GREEN : ui::RED);
            } else if (cur) font::text(210, y, "NEXT", ui::YELLOW);
            break;
        }
    }
    ui::footer("* = PLAYED BY YOU   " GLYPH_UP GLYPH_DOWN GLYPH_LEFT GLYPH_RIGHT ": SCROLL   ESC: BACK");
    if (ui::back() || ui::confirm()) go(S_FR_HUB);
}

// ------------------------------------------------------------------ standings
static void frStandings() {
    listFrame("STANDINGS");
    uint8_t order[TEAMS];
    sortedStandings(g_fr, order);
    const int VIS = 16;
    int top = scrollList(TEAMS, VIS);
    // fixed columns: team nicknames run up to 12 characters
    static const int CX_RANK = 20, CX_TEAM = 26, CX_WL = 130, CX_PCT = 166, CX_HOME = 202, CX_AWAY = 238, CX_STK = 250, CX_DIFF = 312;
    font::textRight(CX_RANK, 29, "#", ui::ORANGE);
    font::text(CX_TEAM, 29, "TEAM", ui::ORANGE);
    font::textRight(CX_WL, 29, "W-L", ui::ORANGE);
    font::textRight(CX_PCT, 29, "PCT", ui::ORANGE);
    font::textRight(CX_HOME, 29, "HOME", ui::ORANGE);
    font::textRight(CX_AWAY, 29, "AWAY", ui::ORANGE);
    font::text(CX_STK, 29, "STK", ui::ORANGE);
    font::textRight(CX_DIFF, 29, "DIFF", ui::ORANGE);
    char buf[80];
    for (int i = 0; i < VIS && top + i < TEAMS; ++i) {
        int r = top + i;
        int t = order[r];
        const TeamRec& R = g_fr.rec[t];
        int y = 40 + i * 11;
        if (t == g_fr.userTeam) raster::fillRect(4, y - 2, 312, 11, 0x3186);
        if (r == PLAYOFF_TEAMS) raster::hline(4, 315, y - 3, ui::ORANGE);
        int pct = (int)(winPct(R) * 1000.0f + 0.5f);
        char stk[8];
        if (R.streak) snprintf(stk, sizeof(stk), "%c%d", R.streak > 0 ? 'W' : 'L', R.streak > 0 ? R.streak : -R.streak);
        else snprintf(stk, sizeof(stk), "-");
        uint16_t col = r < PLAYOFF_TEAMS ? ui::WHITE : 0xAD55;
        snprintf(buf, sizeof(buf), "%d", r + 1);
        font::textRight(CX_RANK, y, buf, col);
        font::text(CX_TEAM, y, teams::name(t), col);
        snprintf(buf, sizeof(buf), "%d-%d", R.w, R.l);
        font::textRight(CX_WL, y, buf, col);
        if (pct >= 1000) snprintf(buf, sizeof(buf), "1.000");
        else snprintf(buf, sizeof(buf), ".%03d", pct);
        font::textRight(CX_PCT, y, buf, col);
        snprintf(buf, sizeof(buf), "%d-%d", R.hw, R.hl);
        font::textRight(CX_HOME, y, buf, col);
        snprintf(buf, sizeof(buf), "%d-%d", R.aw, R.al);
        font::textRight(CX_AWAY, y, buf, col);
        font::text(CX_STK, y, stk, R.streak > 0 ? ui::GREEN : (R.streak < 0 ? ui::RED : col));
        snprintf(buf, sizeof(buf), "%+d", (int)R.pf - (int)R.pa);
        font::textRight(CX_DIFF, y, buf, col);
    }
    ui::footer("TOP 16 MAKE THE PLAYOFFS   ESC: BACK");
    if (ui::back() || ui::confirm()) go(S_FR_HUB);
}

// ------------------------------------------------------------------ team stats
static void frTeamStats() {
    listFrame("TEAM STATS");
    uint8_t order[TEAMS];
    for (int i = 0; i < TEAMS; ++i) order[i] = (uint8_t)i;
    // sort by points per game
    for (int i = 1; i < TEAMS; ++i) {
        uint8_t v = order[i];
        int gv = teamGamesPlayed(g_fr, v);
        float pv = gv ? (float)g_fr.rec[v].pf / gv : 0;
        int j = i - 1;
        while (j >= 0) {
            int gj = teamGamesPlayed(g_fr, order[j]);
            float pj = gj ? (float)g_fr.rec[order[j]].pf / gj : 0;
            if (pj >= pv) break;
            order[j + 1] = order[j];
            --j;
        }
        order[j + 1] = v;
    }
    const int VIS = 16;
    int top = scrollList(TEAMS, VIS);
    static const char* HDR[7] = {"PPG", "OPP", "FG%", "3P%", "REB", "AST", "TOV"};
    static const int CX[7] = {118, 152, 184, 216, 248, 280, 312};
    font::text(8, 29, "TEAM", ui::ORANGE);
    for (int c = 0; c < 7; ++c) font::textRight(CX[c], 29, HDR[c], ui::ORANGE);
    char buf[80];
    for (int i = 0; i < VIS && top + i < TEAMS; ++i) {
        int t = order[top + i];
        const TeamRec& R = g_fr.rec[t];
        int gp = teamGamesPlayed(g_fr, t);
        float d = gp ? 1.0f / gp : 0;
        int y = 40 + i * 11;
        if (t == g_fr.userTeam) raster::fillRect(4, y - 2, 312, 11, 0x3186);
        const float v[7] = {R.pf * d, R.pa * d, R.fga ? 100.0f * R.fgm / R.fga : 0, R.tpa ? 100.0f * R.tpm / R.tpa : 0, R.reb * d, R.ast * d, R.tov * d};
        font::text(8, y, teams::name(t), ui::WHITE);
        for (int c = 0; c < 7; ++c) {
            snprintf(buf, sizeof(buf), "%.1f", (double)v[c]);
            font::textRight(CX[c], y, buf, ui::WHITE);
        }
    }
    ui::footer("SORTED BY POINTS PER GAME   ESC: BACK");
    if (ui::back() || ui::confirm()) go(S_FR_HUB);
}

// ------------------------------------------------------------------ player stats
static float perGame(const PStat& p, int what) {
    if (!p.gp) return 0;
    float v = 0;
    switch (what) {
    case 0: v = p.pts; break;
    case 1: v = p.oreb + p.dreb; break;
    case 2: v = p.ast; break;
    case 3: v = p.stl; break;
    default: v = p.blk; break;
    }
    return v / p.gp;
}

static void frPlayers() {
    listFrame(g.page == 0 ? "YOUR PLAYERS" : "LEAGUE LEADERS");
    static const char* const CAT[5] = {"POINTS", "REBOUNDS", "ASSISTS", "STEALS", "BLOCKS"};
    int d = ui::horizontal();
    if (d) g.page = (g.page + 6 + d) % 6;
    char buf[80];
    int u = g_fr.userTeam;
    if (g.page == 0) {
        font::text(6, 29, "PLAYER        POS GP  MIN  PTS  REB  AST  FG%  3P%", ui::ORANGE);
        for (int i = 0; i < roster::PER_TEAM; ++i) {
            int slot = g_fr.order[u][i];
            int li = roster::index(u, slot);
            const roster::Player& pl = g_fr.league[li];
            const PStat& p = g_fr.ps[li];
            float gp = p.gp ? (float)p.gp : 1.0f;
            snprintf(buf, sizeof(buf), "%-12s  %-3s %2d %4.1f %4.1f %4.1f %4.1f %4.1f %4.1f", pl.last, roster::posName(pl.pos), p.gp,
                     (double)(p.sec / 60.0f / gp), (double)(p.pts / gp), (double)((p.oreb + p.dreb) / gp), (double)(p.ast / gp),
                     (double)(p.fga ? 100.0f * p.fgm / p.fga : 0), (double)(p.tpa ? 100.0f * p.tpm / p.tpa : 0));
            font::text(6, 42 + i * 13, buf, i < 5 ? ui::WHITE : 0xC618);
        }
    } else {
        int cat = g.page - 1;
        snprintf(buf, sizeof(buf), "%s PER GAME", CAT[cat]);
        font::textCentered(160, 29, buf, ui::ORANGE);
        // top 15 by per-game value (at least a quarter of the team's games)
        static int idx[roster::LEAGUE_SIZE];
        int n = 0;
        for (int i = 0; i < roster::LEAGUE_SIZE; ++i) {
            int team = i / roster::PER_TEAM;
            int need = teamGamesPlayed(g_fr, team) / 4;
            if (g_fr.ps[i].gp > 0 && g_fr.ps[i].gp >= need) idx[n++] = i;
        }
        for (int a = 0; a < 15 && a < n; ++a) {
            int best = a;
            for (int b = a + 1; b < n; ++b) if (perGame(g_fr.ps[idx[b]], cat) > perGame(g_fr.ps[idx[best]], cat)) best = b;
            int t = idx[a]; idx[a] = idx[best]; idx[best] = t;
            const roster::Player& pl = g_fr.league[idx[a]];
            int team = idx[a] / roster::PER_TEAM;
            snprintf(buf, sizeof(buf), "%2d  %-12s %-4s %-3s  %5.1f", a + 1, pl.last, teams::abbr(team), roster::posName(pl.pos), (double)perGame(g_fr.ps[idx[a]], cat));
            font::text(50, 42 + a * 11, buf, team == u ? ui::YELLOW : ui::WHITE);
        }
        if (n == 0) font::textCentered(160, 100, "NO GAMES PLAYED YET", ui::WHITE);
    }
    snprintf(buf, sizeof(buf), GLYPH_LEFT GLYPH_RIGHT ": PAGE %d/6   ESC: BACK", g.page + 1);
    ui::footer(buf);
    if (ui::back() || ui::confirm()) go(S_FR_HUB);
}

// ------------------------------------------------------------------ roster + lineup
static void frRoster() {
    listFrame("ROSTER + LINEUP");
    int u = g_fr.userTeam;
    int n = roster::PER_TEAM + 1;           // + AUTO LINEUP
    g.sel = ui::vertical(g.sel, n);
    char buf[64];
    font::text(14, 29, "POS", ui::ORANGE);
    font::text(36, 29, "NAME", ui::ORANGE);
    font::textRight(122, 29, "OVR", ui::ORANGE);
    font::textRight(146, 29, "AGE", ui::ORANGE);
    font::text(152, 29, "NRG", ui::ORANGE);
    for (int i = 0; i < roster::PER_TEAM; ++i) {
        int slot = g_fr.order[u][i];
        int li = roster::index(u, slot);
        const roster::Player& p = g_fr.league[li];
        int y = 40 + i * 14 + (i >= 5 ? 4 : 0);
        bool sel = g.sel == i, marked = g.aux == i;
        raster::fillRect(4, y - 2, 176, 13, marked ? 0x6180 : (sel ? 0x4208 : 0x18C3));
        if (sel) raster::rect(4, y - 2, 176, 13, ui::YELLOW);
        uint16_t col = i < 5 ? ui::WHITE : 0xC618;
        if (i < 5) font::text(7, y + 1, "S", ui::YELLOW);
        font::text(14, y + 1, i < 5 ? roster::posName(i) : roster::posName(p.pos), col);
        font::text(36, y + 1, p.last, col);
        snprintf(buf, sizeof(buf), "%d", p.ovr);
        font::textRight(122, y + 1, buf, col);
        snprintf(buf, sizeof(buf), "%d", p.age);
        font::textRight(146, y + 1, buf, col);
        int e = g_fr.energy[li];
        ui::bar(152, y + 2, 24, 5, e, 100, e > 70 ? ui::GREEN : (e > 45 ? ui::YELLOW : ui::RED));
    }
    raster::hline(4, 180, 40 + 5 * 14, ui::GREY);
    ui::row(4, 40 + 8 * 14 + 8, 176, "AUTO LINEUP", 0, g.sel == roster::PER_TEAM);
    // attributes of the highlighted player
    int show = g.sel < roster::PER_TEAM ? g.sel : 0;
    const roster::Player& p = g_fr.league[roster::index(u, g_fr.order[u][show])];
    ui::panel(186, 30, 130, 186, 0x10A2, ui::ORANGE);
    snprintf(buf, sizeof(buf), "%s %s", p.first, p.last);
    font::text(190, 34, buf, ui::YELLOW);
    int inches = (150 + p.height) * 100 / 254;
    snprintf(buf, sizeof(buf), "#%d %s  %d'%d\"  %dCM", p.number, roster::posName(p.pos), inches / 12, inches % 12, 150 + p.height);
    font::text(190, 44, buf, ui::WHITE);
    snprintf(buf, sizeof(buf), "OVR %d  POT %d", p.ovr, p.potential);
    font::text(190, 54, buf, ui::WHITE);
    for (int a = 0; a < roster::NUM_ATTR; ++a) {
        int y = 66 + a * 10;
        font::text(190, y, roster::attrName(a), 0xC618);
        ui::bar(220, y + 1, 64, 5, p.attr[a], 99, p.attr[a] >= 80 ? ui::GREEN : (p.attr[a] >= 60 ? ui::YELLOW : ui::ORANGE));
        snprintf(buf, sizeof(buf), "%d", p.attr[a]);
        font::textRight(312, y, buf, ui::WHITE);
    }
    ui::footer(g.aux >= 0 ? "PICK A PLAYER TO SWAP WITH   ESC: CANCEL" : "ENTER: PICK TWO TO SWAP   ESC: BACK");
    if (ui::back()) { if (g.aux >= 0) g.aux = -1; else { autosave(); if (g.screen != S_MESSAGE) go(S_FR_HUB); } return; }
    if (!ui::confirm()) return;
    if (g.sel == roster::PER_TEAM) { autoLineup(g_fr, u); g.aux = -1; return; }
    if (g.aux < 0) g.aux = g.sel;
    else { swapLineup(g_fr, u, g.aux, g.sel); g.aux = -1; }
}

// ------------------------------------------------------------------ bracket
static void frBracket() {
    listFrame("PLAYOFFS");
    if (g_fr.phase == PH_REGULAR) {
        font::textCentered(160, 100, "THE PLAYOFFS START AFTER ROUND 90", ui::WHITE);
    } else {
        char buf[32];
        for (int r = 0; r < PLAYOFF_ROUNDS; ++r) {
            int ns = 8 >> r;
            int colX = 4 + r * 79;
            font::text(colX, 28, r == 0 ? "ROUND 1" : (r == 1 ? "QUARTERS" : (r == 2 ? "SEMIS" : "FINALS")), ui::ORANGE);
            bool reached = r < g_fr.playoffRound || (r == g_fr.playoffRound) || g_fr.phase == PH_CHAMPION;
            for (int i = 0; i < ns; ++i) {
                int slotH = 184 / ns;
                int y = 40 + i * slotH + slotH / 2 - 10;
                const Series& s = g_fr.pr[r][i];
                if (!reached || (s.hi == 0 && s.lo == 0 && r > 0 && r > g_fr.playoffRound)) {
                    raster::rect(colX, y, 74, 20, 0x4208);
                    continue;
                }
                raster::fillRect(colX, y, 74, 20, 0x18C3);
                raster::rect(colX, y, 74, 20, (s.hi == g_fr.userTeam || s.lo == g_fr.userTeam) ? ui::YELLOW : 0x6B4D);
                for (int k = 0; k < 2; ++k) {
                    int t = k == 0 ? s.hi : s.lo, w = k == 0 ? s.wHi : s.wLo;
                    int seed = 0;
                    for (int q = 0; q < PLAYOFF_TEAMS; ++q) if (g_fr.seeds[q] == t) seed = q + 1;
                    snprintf(buf, sizeof(buf), "%2d %s %d", seed, teams::abbr(t), w);
                    bool won = w >= SERIES_WINS;
                    font::text(colX + 3, y + 2 + k * 9, buf, won ? ui::GREEN : ui::WHITE);
                }
            }
        }
        if (g_fr.phase == PH_CHAMPION) {
            snprintf(buf, sizeof(buf), "CHAMPION: %s", teams::name(g_fr.champion));
            font::textCenteredShadow(160, 214, buf, ui::YELLOW, 0, 1);
        }
    }
    ui::footer("BEST OF 3 - HIGHER SEED HOSTS GAMES 1 AND 3   ESC: BACK");
    if (ui::back() || ui::confirm()) go(g_fr.phase == PH_CHAMPION ? S_FR_CHAMPION : S_FR_HUB);
}

// ------------------------------------------------------------------ champion
static void frChampion() {
    ui::begin(0);
    int c = g_fr.champion;
    ui::background(ui::teamColor(c, 0), 0x0000);
    ui::title("CHAMPIONS!");
    // trophy
    int cx = 160;
    float t = ui::time();
    uint16_t gold = ((int)(t * 4.0f) & 1) ? 0xFEA0 : 0xFE60;
    raster::fillRect(cx - 18, 40, 36, 30, gold);
    raster::fillCircle(cx, 70, 18, gold);
    raster::fillRect(cx - 5, 84, 10, 16, gold);
    raster::fillRect(cx - 16, 100, 32, 8, 0x8200);
    raster::rect(cx - 26, 46, 8, 16, gold);
    raster::rect(cx + 18, 46, 8, 16, gold);
    ui::emblem(c, cx, 62, 11);
    char buf[64];
    snprintf(buf, sizeof(buf), "%s %s", teams::city(c), teams::name(c));
    font::textCenteredShadow(160, 118, buf, ui::YELLOW, 0, 2);
    snprintf(buf, sizeof(buf), "SEASON %d CHAMPIONS", g_fr.season);
    font::textCenteredShadow(160, 140, buf, ui::WHITE, 0, 1);
    int u = g_fr.userTeam;
    if (c == u) font::textCenteredShadow(160, 156, "YOU WON THE TITLE!", ui::GREEN, 0, 2);
    else {
        snprintf(buf, sizeof(buf), "YOUR %s: %d-%d, #%d", teams::name(u), g_fr.rec[u].w, g_fr.rec[u].l, rankOf(u));
        font::textCentered(160, 160, buf, ui::WHITE);
    }
    g.sel = ui::vertical(g.sel, 3);
    ui::row(60, 178, 200, "START NEXT SEASON", 0, g.sel == 0);
    ui::row(60, 192, 200, "VIEW BRACKET", 0, g.sel == 1);
    ui::row(60, 206, 200, "BACK TO HUB", 0, g.sel == 2);
    if (ui::back()) { go(S_FR_HUB); return; }
    if (!ui::confirm()) return;
    if (g.sel == 0) { startNextSeason(g_fr); autosave(); if (g.screen != S_MESSAGE) go(S_FR_HUB); }
    else if (g.sel == 1) go(S_FR_BRACKET);
    else go(S_FR_HUB);
}

void franchiseFrame(float dt) {
    (void)dt;
    switch (g.screen) {
    case S_FR_MENU: frMenu(); break;
    case S_FR_NEW: frNew(); break;
    case S_FR_HUB: frHub(); break;
    case S_FR_SCHEDULE: frSchedule(); break;
    case S_FR_STANDINGS: frStandings(); break;
    case S_FR_TEAMSTATS: frTeamStats(); break;
    case S_FR_PLAYERS: frPlayers(); break;
    case S_FR_ROSTER: frRoster(); break;
    case S_FR_BRACKET: frBracket(); break;
    case S_FR_CHAMPION: frChampion(); break;
    default: go(S_MAIN); break;
    }
}

} // namespace app
