// RetroHoops45 - 2D menu toolkit
#include "ui.h"
#include "engine/rasterizer.h"
#include "engine/font.h"
#include "platform/display.h"
#include "platform/input.h"
#include "teams/teams.h"
#include <stdio.h>
#include <string.h>

namespace ui {

static float s_time = 0, s_dt = 0;
static uint16_t s_depthDummy[1];
static float s_hold[4] = {0, 0, 0, 0};    // repeat timers: up, down, left, right

void begin(float dt) {
    s_dt = dt;
    s_time += dt;
    raster::setTarget(display::buffer(), s_depthDummy, display::W, display::H);
}
float time() { return s_time; }

// key repeat: fires on press, then every 0.09 s after 0.35 s
static bool repeatKey(int idx, bool isDown, bool pressed) {
    if (!isDown) { s_hold[idx] = 0; return false; }
    if (pressed) { s_hold[idx] = 0.0001f; return true; }
    float before = s_hold[idx];
    s_hold[idx] += s_dt;
    if (s_hold[idx] < 0.35f) return false;
    int a = (int)((before - 0.35f) / 0.09f), b = (int)((s_hold[idx] - 0.35f) / 0.09f);
    return before < 0.35f || b > a;
}

static bool dn(input::Key a, input::Key b) { return input::down(a) || input::down(b); }
static bool pr(input::Key a, input::Key b) { return input::pressed(a) || input::pressed(b); }

bool up() { return repeatKey(0, dn(input::K_UP, input::K_8), pr(input::K_UP, input::K_8)); }
bool down() { return repeatKey(1, dn(input::K_DOWN, input::K_2), pr(input::K_DOWN, input::K_2)); }
bool left() { return repeatKey(2, dn(input::K_LEFT, input::K_4), pr(input::K_LEFT, input::K_4)); }
bool right() { return repeatKey(3, dn(input::K_RIGHT, input::K_6), pr(input::K_RIGHT, input::K_6)); }
bool confirm() { return input::pressed(input::K_ENTER) || input::pressed(input::K_CLICK) || input::pressed(input::K_RET); }
bool back() { return input::pressed(input::K_ESC); }

int vertical(int sel, int count) {
    if (count <= 0) return 0;
    if (up()) sel = (sel + count - 1) % count;
    if (down()) sel = (sel + 1) % count;
    return sel;
}

int horizontal() {
    int d = 0;
    if (left()) --d;
    if (right()) ++d;
    return d;
}

uint16_t mix(uint16_t a, uint16_t b, int t) {
    int ar = (a >> 11) & 31, ag = (a >> 5) & 63, ab = a & 31;
    int br = (b >> 11) & 31, bg = (b >> 5) & 63, bb = b & 31;
    int r = ar + (((br - ar) * t) >> 8), g = ag + (((bg - ag) * t) >> 8), bl = ab + (((bb - ab) * t) >> 8);
    return (uint16_t)((r << 11) | (g << 5) | bl);
}

void background(uint16_t a, uint16_t b) {
    uint16_t* fb = display::buffer();
    int shift = (int)(s_time * 18.0f);
    for (int y = 0; y < display::H; ++y) {
        uint16_t c = mix(a, b, y * 256 / display::H);
        uint16_t c2 = mix(c, 0xFFFF, 22);
        uint16_t* row = fb + y * display::W;
        for (int x = 0; x < display::W; ++x) {
            // diagonal stripes drifting slowly: late-90s menu style
            row[x] = (((x + y + shift) >> 4) & 3) == 0 ? c2 : c;
        }
    }
}

void panel(int x, int y, int w, int h, uint16_t fill, uint16_t border) {
    raster::fillRect(x + 3, y + 3, w, h, 0x0000);            // drop shadow
    raster::fillRect(x, y, w, h, fill);
    raster::rect(x, y, w, h, border);
    raster::hline(x + 1, x + w - 2, y + 1, mix(fill, 0xFFFF, 70));
}

void title(const char* s, uint16_t color) {
    raster::fillRect(0, 0, display::W, 24, 0x0000);
    raster::hline(0, display::W - 1, 24, ORANGE);
    font::textCenteredShadow(display::W / 2, 4, s, color, 0x0000, 2);
}

void subtitle(const char* s, int y, uint16_t color) { font::textCenteredShadow(display::W / 2, y, s, color, 0x0000, 1); }

void footer(const char* help) {
    raster::fillRect(0, display::H - 12, display::W, 12, 0x0000);
    raster::hline(0, display::W - 1, display::H - 13, ORANGE);
    font::textCentered(display::W / 2, display::H - 10, help, 0xC618, 1);
}

void row(int x, int y, int w, const char* label, const char* value, bool selected, bool enabled) {
    uint16_t fill = selected ? mix(ORANGE, 0x0000, 60) : 0x18C3;
    raster::fillRect(x, y, w, 13, fill);
    if (selected) {
        raster::rect(x, y, w, 13, YELLOW);
        // blinking cursor
        if (((int)(s_time * 4.0f)) & 1) font::text(x + 3, y + 3, GLYPH_RIGHT, YELLOW);
    }
    uint16_t tc = !enabled ? 0x6B4D : (selected ? WHITE : 0xC618);
    font::text(x + 12, y + 3, label, tc);
    if (value) {
        char buf[48];
        if (selected && enabled) snprintf(buf, sizeof(buf), GLYPH_LEFT " %s " GLYPH_RIGHT, value);
        else snprintf(buf, sizeof(buf), "%s", value);
        font::textRight(x + w - 4, y + 3, buf, selected ? YELLOW : tc);
    }
}

// ---- emblem cache (procedural emblems are evaluated once per team/size)
struct EmblemCache { int team, r; uint16_t px[41 * 41]; uint8_t mask[41 * 41]; };
static EmblemCache s_cache[4];
static int s_cacheNext = 0;

void emblem(int team, int cx, int cy, int r) {
    if (r > 20) r = 20;
    if (r < 2) r = 2;
    EmblemCache* c = 0;
    for (int i = 0; i < 4; ++i)
        if (s_cache[i].team == team && s_cache[i].r == r && s_cache[i].r > 0) c = &s_cache[i];
    if (!c) {
        c = &s_cache[s_cacheNext];
        s_cacheNext = (s_cacheNext + 1) & 3;
        c->team = team; c->r = r;
        const TeamDef& d = teams::def(team);
        uint16_t cols[5] = {0, teams::color565(teams::primary(team)), teams::color565(teams::secondary(team)),
                            teams::color565(teams::accent(team)), 0xFFFF};
        int n = 2 * r + 1;
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                int s = teams::emblemSample(d.emblem, (float)(x - r) / r, -(float)(y - r) / r);
                c->mask[y * n + x] = (uint8_t)(s != 0);
                c->px[y * n + x] = cols[s];
            }
    }
    int n = 2 * r + 1;
    uint16_t* fb = display::buffer();
    for (int y = 0; y < n; ++y) {
        int py = cy - r + y;
        if ((unsigned)py >= (unsigned)display::H) continue;
        for (int x = 0; x < n; ++x) {
            int px = cx - r + x;
            if ((unsigned)px >= (unsigned)display::W || !c->mask[y * n + x]) continue;
            fb[py * display::W + px] = c->px[y * n + x];
        }
    }
}

uint16_t teamColor(int team, int which) {
    teams::RGB c = which == 0 ? teams::primary(team) : (which == 1 ? teams::secondary(team) : teams::accent(team));
    return teams::color565(c);
}

void bar(int x, int y, int w, int h, int value, int maxv, uint16_t c) {
    raster::fillRect(x, y, w, h, 0x18C3);
    int f = maxv > 0 ? w * (value < 0 ? 0 : (value > maxv ? maxv : value)) / maxv : 0;
    if (f > 0) raster::fillRect(x, y, f, h, c);
    raster::rect(x - 1, y - 1, w + 2, h + 2, 0x0000);
}

void fmtClock(char* buf, int len, float s) {
    if (s < 0) s = 0;
    if (s < 60.0f) {
        int t = (int)(s * 10.0f);
        snprintf(buf, (size_t)len, "%d.%d", t / 10, t % 10);
    } else {
        int t = (int)(s + 0.999f);
        snprintf(buf, (size_t)len, "%d:%02d", t / 60, t % 60);
    }
}

} // namespace ui
