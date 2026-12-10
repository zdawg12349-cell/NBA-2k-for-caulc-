// RetroHoops45 - entry point
// Owns the frame loop: input poll -> app frame (logic + render) -> LCD present.
// Gameplay runs on fixed 1/60 s steps inside the app (see app.cpp simulate()).
#include "platform/display.h"
#include "platform/input.h"
#include "platform/nspire_platform.h"
#include "interface/app.h"

int main(int argc, char** argv) {
    if (!platform::init(argc, argv)) return 1;
    if (!display::init()) { platform::shutdown(); return 1; }
    app::init();
    uint64_t last = platform::timeUs();
    while (!platform::quitRequested()) {
        input::poll();
        uint64_t now = platform::timeUs();
        float dt = (float)(now - last) / 1000000.0f;
        last = now;
        if (!app::frame(dt)) break;
        display::present();
    }
    display::shutdown();
    platform::shutdown();
    return 0;
}
