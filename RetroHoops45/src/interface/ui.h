// RetroHoops45 - 2D menu toolkit (panels, lists, key navigation, emblems)
#pragma once
#include <stdint.h>

namespace ui {

constexpr uint16_t WHITE = 0xFFFF, BLACK = 0x0000, YELLOW = 0xFFE0, ORANGE = 0xFD20, RED = 0xF800,
                   GREEN = 0x07E0, CYAN = 0x07FF, GREY = 0x8410, DARK = 0x2104, NAVY = 0x0010;

// Call once per frame before drawing menus (targets the display back buffer).
void begin(float dt);
float time();

// ---- navigation (touchpad arrows, 8/2/4/6, ENTER/click, ESC)
bool up();
bool down();
bool left();
bool right();
bool confirm();
bool back();
int vertical(int sel, int count);     // up/down with wrap-around and key repeat
int horizontal();                     // -1, 0, +1 (with key repeat)

// ---- drawing
void background(uint16_t a, uint16_t b);                  // animated retro gradient + stripes
void panel(int x, int y, int w, int h, uint16_t fill, uint16_t border);
void title(const char* s, uint16_t color = YELLOW);
void subtitle(const char* s, int y, uint16_t color = WHITE);
void footer(const char* help);
// One menu row; returns its height. 'value' (may be 0) is drawn right aligned with arrows.
void row(int x, int y, int w, const char* label, const char* value, bool selected, bool enabled = true);
void emblem(int team, int cx, int cy, int r);              // cached procedural team emblem
uint16_t teamColor(int team, int which);                   // 0 primary, 1 secondary, 2 accent
uint16_t mix(uint16_t a, uint16_t b, int t256);
void bar(int x, int y, int w, int h, int value, int maxv, uint16_t c);
void fmtClock(char* buf, int len, float seconds);          // "3:07" / "12.4"

} // namespace ui
