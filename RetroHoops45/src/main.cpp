// RetroHoops45 - entry point (phase-1 bring-up: colour screen + key test)
#include "platform/display.h"
#include "platform/input.h"
#include "platform/nspire_platform.h"
#include "engine/rasterizer.h"
#include "engine/font.h"
#include <stdio.h>

static uint16_t s_depth[display::W * display::H];

int main(int argc, char** argv) {
    platform::init(argc, argv);
    display::init();
    raster::setTarget(display::buffer(), s_depth, display::W, display::H);
    uint64_t t0 = platform::timeUs();
    int frames = 0, fps = 0;
    while (!platform::quitRequested()) {
        input::poll();
        if (input::pressed(input::K_ESC)) break;
        for (int y = 0; y < display::H; ++y)
            raster::hline(0, display::W - 1, y, display::rgb(y / 2, 40 + y / 3, 120 + y / 2));
        font::textCenteredShadow(160, 30, "RETRO HOOPS 45", 0xFFE0, 0, 3);
        font::textCentered(160, 70, "KEY TEST - ESC TO QUIT", 0xFFFF, 1);
        char buf[64];
        int line = 0;
        for (int k = 0; k < input::KEY_COUNT; ++k) {
            if (input::down((input::Key)k)) {
                snprintf(buf, sizeof(buf), "%s", input::keyName((input::Key)k));
                font::text(20 + (line % 6) * 48, 100 + (line / 6) * 10, buf, 0x07E0);
                ++line;
            }
        }
        ++frames;
        uint64_t t = platform::timeUs();
        if (t - t0 >= 1000000) { fps = frames; frames = 0; t0 = t; }
        snprintf(buf, sizeof(buf), "FPS %d  TIMER %s", fps, platform::hasPreciseTimer() ? "SP804" : "RTC");
        font::text(4, 228, buf, 0xFFFF);
        display::present();
    }
    display::shutdown();
    platform::shutdown();
    return 0;
}
