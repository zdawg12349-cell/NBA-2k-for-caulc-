// RetroHoops45 - TI-Nspire display (Ndless lcd_blit API)
#ifdef _TINSPIRE
#include "display.h"
#include <libndls.h>
#include <string.h>

namespace display {

static uint16_t s_fb[W * H] __attribute__((aligned(32)));
static bool s_init = false;

bool init() {
    // SCR_320x240_565: Ndless (>= r2004) blits and rotates for HW-W 240x320 panels.
    s_init = lcd_init(SCR_320x240_565);
    memset(s_fb, 0, sizeof(s_fb));
    return s_init;
}

void shutdown() {
    if (s_init) lcd_init(SCR_TYPE_INVALID);
    s_init = false;
}

uint16_t* buffer() { return s_fb; }

void present() { lcd_blit(s_fb, SCR_320x240_565); }

} // namespace display
#endif
