// RetroHoops45 - in-game HUD
#include "hud.h"
#include "ui.h"
#include "gameplay/match.h"
#include "engine/renderer.h"
#include "engine/rasterizer.h"
#include "engine/font.h"
#include "platform/display.h"
#include "teams/teams.h"
#include "teams/roster.h"
#include <stdio.h>
#include <string.h>

namespace hud {

using namespace game;
using m3d::Vec3;

static const int BAR_Y = 222;

static const char* periodName(int q, char* buf, int len) {
    static const char* const N[4] = {"1ST", "2ND", "3RD", "4TH"};
    if (q >= 1 && q <= 4) snprintf(buf, (size_t)len, "%s", N[q - 1]);
    else if (q == 5) snprintf(buf, (size_t)len, "OT");
    else snprintf(buf, (size_t)len, "%dOT", q - 4);
    return buf;
}

static int teamIndex(const Match& m, int side) { return side == 0 ? m.cfg.home : m.cfg.away; }

// ------------------------------------------------------------------ scoreboard
static void scoreboard(const Match& m) {
    raster::fillRect(0, BAR_Y, display::W, display::H - BAR_Y, 0x0841);
    raster::hline(0, display::W - 1, BAR_Y, 0xFD20);
    char buf[32];
    for (int side = 0; side < 2; ++side) {
        int team = teamIndex(m, side);
        int x0 = side * 98;
        uint16_t pc = ui::teamColor(team, 0);
        raster::fillRect(x0, BAR_Y + 1, 96, display::H - BAR_Y - 1, ui::mix(pc, 0x0000, 110));
        raster::fillRect(x0, BAR_Y + 1, 3, display::H - BAR_Y - 1, pc);
        ui::emblem(team, x0 + 12, BAR_Y + 9, 7);
        font::textShadow(x0 + 22, BAR_Y + 3, teams::abbr(team), 0xFFFF, 0x0000);
        // team fouls / bonus and timeouts on the second line
        bool bonus = inBonus(m, 1 - side);
        snprintf(buf, sizeof(buf), "F%d T%d", m.teamFouls[side], m.timeouts[side]);
        font::text(x0 + 22, BAR_Y + 11, buf, bonus ? 0xFFE0 : 0xAD55);
        snprintf(buf, sizeof(buf), "%d", m.score[side]);
        font::bigShadow(x0 + 90 - font::bigWidth(buf), BAR_Y + 4, buf, 0xFFFF, 0x0000);
        // possession marker
        if (m.poss == side && (m.phase == PH_LIVE || m.phase == PH_INBOUND))
            raster::fillRect(x0 + 52, BAR_Y + 4, 4, 4, 0xFD20);
    }
    // period + game clock
    int cx = 196;
    raster::fillRect(cx, BAR_Y + 1, 72, display::H - BAR_Y - 1, 0x0000);
    periodName(m.quarter, buf, sizeof(buf));
    font::text(cx + 3, BAR_Y + 6, buf, 0xFD20);
    ui::fmtClock(buf, sizeof(buf), m.clock);
    uint16_t cc = m.clockRun ? 0xFFFF : 0xC618;
    font::bigShadow(cx + 69 - font::bigWidth(buf), BAR_Y + 4, buf, cc, 0x0000);
    // shot clock
    int sx = 272;
    raster::fillRect(sx, BAR_Y + 1, display::W - sx, display::H - BAR_Y - 1, 0x2000);
    if (m.shotClockOn && m.shotClock < m.clock + 0.05f) {
        int sc = (int)(m.shotClock + 0.999f);
        if (m.shotClock < 5.0f) {
            int t = (int)(m.shotClock * 10.0f);
            snprintf(buf, sizeof(buf), "%d.%d", t / 10, t % 10);
        } else snprintf(buf, sizeof(buf), "%d", sc);
        uint16_t c = m.shotClock < 5.0f ? 0xF800 : 0xFFE0;
        font::bigShadow(sx + 24 - font::bigWidth(buf) / 2, BAR_Y + 4, buf, c, 0x0000);
    } else {
        font::text(sx + 12, BAR_Y + 6, "--", 0x8410);
    }
}

// ------------------------------------------------------------------ notifications
static bool bigNotice(int type) {
    return type == N_DUNK || type == N_THREE || type == N_BLOCK || type == N_GAME_WINNER || type == N_BUZZER ||
           type == N_AND_ONE || type == N_ALLEYOOP || type == N_STEAL;
}

static uint16_t noticeColor(int type) {
    switch (type) {
    case N_GREEN: case N_PERFECT: return 0x07E0;
    case N_EARLY: case N_LATE: return 0xFD20;
    case N_FOUL: case N_TURNOVER: case N_VIOLATION: case N_SHOTCLOCK: case N_OUT: case N_FOULOUT: case N_GOALTEND: return 0xF8A0;
    case N_GAME_WINNER: case N_BUZZER: return 0xFFE0;
    default: return 0xFFFF;
    }
}

static void notifications(const Match& m) {
    int y = 4;
    for (int i = 0; i < MAX_NOTES; ++i) {
        const Notification& n = m.notes[i];
        if (n.type == N_NONE || !n.text[0]) continue;
        bool big = bigNotice(n.type) && i == 0;
        int scale = big ? 2 : 1;
        int w = font::width(n.text, scale) + 12;
        int h = big ? 20 : 11;
        // slide in from the right during the first 0.15 s
        int x = (display::W - w) / 2;
        if (n.t < 0.15f) x += (int)((0.15f - n.t) * 900.0f);
        if (n.t > 1.9f && ((int)(n.t * 16.0f) & 1)) continue;      // blink out
        raster::fillRectBlend(x, y, w, h, 0x0000);
        raster::hline(x, x + w - 1, y + h - 1, noticeColor(n.type));
        font::textShadow(x + 6, y + (big ? 3 : 2), n.text, noticeColor(n.type), 0x0000, scale);
        y += h + 2;
        if (i >= 1) break;
    }
}

// ------------------------------------------------------------------ shot meter
static bool projectPoint(const Vec3& p, int* sx, int* sy) {
    float x, y, z;
    if (!gfx::camera().project(p, &x, &y, &z)) return false;
    *sx = (int)x; *sy = (int)y;
    return true;
}

static void shotMeter(const Match& m) {
    const Meter& mt = m.meter;
    if (!(mt.active || mt.showT > 0) || mt.player < 0) return;
    const GPlayer& p = m.pl[mt.player];
    int sx, sy;
    if (!projectPoint(Vec3(p.pos.x, p.y + 2.2f * p.scale, p.pos.z), &sx, &sy)) return;
    const int H = 46, W = 7;
    int x = sx + 14, y = sy - H / 2;
    if (x + W + 2 > display::W) x = sx - 14 - W;
    if (y < 2) y = 2;
    if (y + H > BAR_Y - 2) y = BAR_Y - 2 - H;
    const float TOP = 1.3f;      // meter shows fill 0..1.3
    raster::fillRect(x - 2, y - 2, W + 4, H + 4, 0x0000);
    raster::fillRect(x, y, W, H, 0x3186);
    // green window around the ideal release (fill 1.0)
    float g0 = 1.0f - mt.green, g1 = 1.0f + mt.green;
    int gy0 = y + H - (int)(g1 / TOP * H), gy1 = y + H - (int)(g0 / TOP * H);
    if (gy0 < y) gy0 = y;
    if (gy1 > y + H) gy1 = y + H;
    raster::fillRect(x, gy0, W, gy1 - gy0 + 1, 0x07E0);
    // ideal line
    int iy = y + H - (int)(1.0f / TOP * H);
    raster::hline(x - 2, x + W + 1, iy, 0xFFFF);
    float f = mt.active ? mt.fill : (1.0f + mt.result);
    if (f > TOP) f = TOP;
    if (f < 0) f = 0;
    int fy = y + H - (int)(f / TOP * H);
    uint16_t fc = 0xFFE0;
    if (!mt.active) {
        float e = mt.result < 0 ? -mt.result : mt.result;
        fc = e <= mt.green ? 0x07E0 : (e < mt.green * 2.5f ? 0xFD20 : 0xF800);
    }
    raster::fillRect(x + 1, fy, W - 2, y + H - fy, fc);
    raster::hline(x - 3, x + W + 2, fy, 0xFFFF);
}

// ------------------------------------------------------------------ controlled player
static void humanMarker(const Match& m) {
    if (m.human < 0 || m.replayActive) return;
    const GPlayer& p = m.pl[m.human];
    if (!p.onCourt) return;
    int sx, sy;
    if (!projectPoint(Vec3(p.pos.x, p.y + 2.35f * p.scale, p.pos.z), &sx, &sy)) return;
    if (sy < 2 || sy > BAR_Y - 6 || sx < 4 || sx > display::W - 4) return;
    uint16_t c = ui::teamColor(teamIndex(m, p.team), 0);
    if (c == 0xFFFF || (c & 0xE79C) == 0) c = 0xFFE0;
    int bob = ((int)(m.time * 6.0f) & 1);
    for (int i = 0; i < 5; ++i) raster::hline(sx - 4 + i, sx + 4 - i, sy - 6 + i + bob, i == 0 ? 0xFFFF : c);
    if (m.ball.holder == m.human) font::text(sx - 2, sy - 15 + bob, GLYPH_BALL, 0xFD20);
}

// ------------------------------------------------------------------ banners
static void banner(const char* big, const char* small, uint16_t c) {
    int y = 70;
    raster::fillRectBlend(0, y, display::W, small ? 42 : 30, 0x0000);
    raster::hline(0, display::W - 1, y, c);
    raster::hline(0, display::W - 1, y + (small ? 41 : 29), c);
    font::textCenteredShadow(display::W / 2, y + 6, big, c, 0x0000, 2);
    if (small) font::textCenteredShadow(display::W / 2, y + 28, small, 0xFFFF, 0x0000, 1);
}

static void phaseBanners(const Match& m) {
    char a[48], b[64];
    int home = m.cfg.home, away = m.cfg.away;
    switch (m.phase) {
    case PH_INTRO:
        snprintf(a, sizeof(a), "%s VS %s", teams::name(away), teams::name(home));
        snprintf(b, sizeof(b), "%s %s AT %s %s", teams::city(away), teams::name(away), teams::city(home), teams::name(home));
        banner(a, b, 0xFFE0);
        break;
    case PH_QUARTER_END: {
        char per[8];
        periodName(m.quarter, per, sizeof(per));
        snprintf(a, sizeof(a), "END OF %s", per);
        snprintf(b, sizeof(b), "%s %d - %d %s", teams::abbr(home), m.score[0], m.score[1], teams::abbr(away));
        banner(a, b, 0xFD20);
        break;
    }
    case PH_HALFTIME: {
        float left = m.cfg.halftimeSec - m.phaseT;
        if (left < 0) left = 0;
        snprintf(a, sizeof(a), "HALFTIME  %d:%02d", (int)left / 60, (int)left % 60);
        if (m.cfg.halftimeSkippable) snprintf(b, sizeof(b), "%s %d - %d %s   ENTER: SKIP", teams::abbr(home), m.score[0], m.score[1], teams::abbr(away));
        else snprintf(b, sizeof(b), "%s %d - %d %s", teams::abbr(home), m.score[0], m.score[1], teams::abbr(away));
        banner(a, b, 0x07FF);
        break;
    }
    case PH_TIMEOUT:
        snprintf(a, sizeof(a), "%s", m.whistleText[0] ? m.whistleText : "TIMEOUT");
        banner(a, 0, 0xFFFF);
        break;
    case PH_GAME_OVER:
        snprintf(a, sizeof(a), "FINAL%s", m.quarter > 4 ? (m.quarter == 5 ? " / OT" : " / MULTI-OT") : "");
        snprintf(b, sizeof(b), "%s %d - %d %s", teams::abbr(home), m.score[0], m.score[1], teams::abbr(away));
        banner(a, b, 0xFFE0);
        break;
    case PH_FREETHROW:
        if (m.ftShooter >= 0 && m.ftTotal > 0) {
            snprintf(b, sizeof(b), "FREE THROW %d OF %d  %s", m.ftDone + 1 > m.ftTotal ? m.ftTotal : m.ftDone + 1, m.ftTotal,
                     playerName(m.pl[m.ftShooter]));
            raster::fillRectBlend(0, 30, display::W, 11, 0x0000);
            font::textCentered(display::W / 2, 32, b, 0xFFFF);
        }
        break;
    case PH_WHISTLE:
        if (m.whistle != 0 && m.whistleText[0] && m.phaseT < 1.6f) {
            raster::fillRectBlend(0, 30, display::W, 11, 0x0000);
            font::textCentered(display::W / 2, 32, m.whistleText, 0xFD20);
        }
        break;
    case PH_INBOUND:
        if (m.cfg.humanTeam >= 0 && m.inbounder == m.human && m.human >= 0) {
            raster::fillRectBlend(0, 30, display::W, 11, 0x0000);
            font::textCentered(display::W / 2, 32, "INBOUND: AIM + PASS", 0xFFFF);
        }
        break;
    default: break;
    }
}

// ------------------------------------------------------------------ main
void draw(const Match& m, const Options& o) {
    raster::setTarget(display::buffer(), 0, display::W, display::H);
    if (!m.replayActive) {
        humanMarker(m);
        shotMeter(m);
        notifications(m);
        phaseBanners(m);
    } else {
        // replay: letterbox bars + blinking label
        raster::fillRect(0, 0, display::W, 14, 0x0000);
        if (((int)(m.time * 3.0f)) & 1) raster::fillCircle(10, 7, 4, 0xF800);
        font::text(18, 3, "REPLAY", 0xFFFF);
        font::textRight(display::W - 4, 3, "ANY KEY: SKIP", 0xAD55);
    }
    scoreboard(m);
    if (o.matchLabel && m.phase == PH_INTRO) font::textCenteredShadow(display::W / 2, 120, o.matchLabel, 0xFFFF, 0x0000);
    if (o.showFps) {
        char buf[32];
        snprintf(buf, sizeof(buf), "%d FPS %.1fMS", o.fps, (double)o.frameMs);
        raster::fillRect(0, m.replayActive ? 14 : 0, font::width(buf) + 4, 9, 0x0000);
        font::text(2, (m.replayActive ? 14 : 0) + 1, buf, 0x07E0);
    }
}

// ------------------------------------------------------------------ box score
void boxScore(const Match& m, int side, int y0, int highlightId) {
    int team = teamIndex(m, side);
    char buf[64];
    raster::fillRect(4, y0, display::W - 8, 11, ui::mix(ui::teamColor(team, 0), 0x0000, 90));
    snprintf(buf, sizeof(buf), "%s %s  %d", teams::city(team), teams::name(team), m.score[side]);
    font::textShadow(8, y0 + 2, buf, 0xFFFF, 0x0000);
    int y = y0 + 13;
    font::text(8, y, "PLAYER", 0xFD20);
    font::text(110, y, "MIN PTS REB AST STL BLK  FG   PF", 0xFD20);
    y += 9;
    for (int i = 0; i < m.rosterN[side]; ++i) {
        const GPlayer& p = m.pl[playerId(side, i)];
        if (!p.active) continue;
        const Box& b = p.box;
        uint16_t c = (playerId(side, i) == highlightId) ? 0xFFE0 : (p.onCourt ? 0xFFFF : 0xAD55);
        if (p.fouls >= 6) c = 0xF800;
        snprintf(buf, sizeof(buf), "%s%s", p.onCourt ? GLYPH_BALL : " ", playerName(p));
        if (roster::isLebon(p.info)) c = 0xFD20;
        font::text(8, y, buf, c);
        snprintf(buf, sizeof(buf), "%2d  %2d  %2d  %2d  %2d  %2d %2d/%-2d  %d", b.sec / 60, b.pts, b.oreb + b.dreb, b.ast, b.stl, b.blk,
                 b.fgm, b.fga, b.pf);
        font::text(110, y, buf, c);
        y += 9;
    }
}

void teamTotals(const Match& m, int y0) {
    int tot[2][10];
    memset(tot, 0, sizeof(tot));
    for (int side = 0; side < 2; ++side)
        for (int i = 0; i < m.rosterN[side]; ++i) {
            const Box& b = m.pl[playerId(side, i)].box;
            tot[side][0] += b.fgm; tot[side][1] += b.fga; tot[side][2] += b.tpm; tot[side][3] += b.tpa;
            tot[side][4] += b.ftm; tot[side][5] += b.fta; tot[side][6] += b.oreb + b.dreb; tot[side][7] += b.ast;
            tot[side][8] += b.tov; tot[side][9] += b.stl;
        }
    static const char* const L[] = {"FIELD GOALS", "THREES", "FREE THROWS", "REBOUNDS", "ASSISTS", "TURNOVERS", "STEALS"};
    char a[24], b[24];
    int y = y0;
    font::textCentered(display::W / 2, y, "TEAM STATS", 0xFD20);
    font::text(40, y, teams::abbr(m.cfg.home), 0xFFFF);
    font::textRight(display::W - 40, y, teams::abbr(m.cfg.away), 0xFFFF);
    y += 11;
    for (int r = 0; r < 7; ++r) {
        if (r < 3) {
            int mm = r * 2;
            snprintf(a, sizeof(a), "%d/%d", tot[0][mm], tot[0][mm + 1]);
            snprintf(b, sizeof(b), "%d/%d", tot[1][mm], tot[1][mm + 1]);
        } else {
            snprintf(a, sizeof(a), "%d", tot[0][r + 3]);
            snprintf(b, sizeof(b), "%d", tot[1][r + 3]);
        }
        font::text(40, y, a, 0xFFFF);
        font::textCentered(display::W / 2, y, L[r], 0xC618);
        font::textRight(display::W - 40, y, b, 0xFFFF);
        y += 10;
    }
}

} // namespace hud
