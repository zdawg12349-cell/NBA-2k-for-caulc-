// RetroHoops45 - user settings and key bindings (saved with save::write)
#pragma once
#include <stdint.h>
#include "platform/input.h"

namespace settings {

// Remappable game actions. Movement always works on the touchpad AND on the
// number keys 8/4/6/2 (7/9/1/3 diagonals); it is not remappable.
enum Action : uint8_t {
    ACT_SHOOT,     // hold + release: shot meter / block / rebound jump
    ACT_PASS,      // pass (stick picks the receiver) / steal
    ACT_SPRINT,    // hold: turbo
    ACT_MOVE,      // dribble move (with ball) / switch player (defense) / call for ball
    ACT_LOB,       // lob pass / alley-oop
    ACT_FOUL,      // intentional foul (defense)
    ACT_CAMERA,    // cycle camera
    ACT_PAUSE,     // pause menu
    NUM_ACTIONS
};
const char* actionName(int a);
const char* actionHelp(int a);

constexpr int NUM_QUARTER_CHOICES = 10;   // 1 2 3 4 5 6 8 10 12 CUSTOM
extern const uint8_t QUARTER_MINUTES[NUM_QUARTER_CHOICES - 1];

struct Settings {
    uint8_t difficulty;        // 0 easy, 1 normal, 2 hard
    uint8_t quarterChoice;     // index; NUM_QUARTER_CHOICES-1 = custom
    uint8_t customMinutes;     // 1..20 for the custom choice
    uint8_t quality;           // 0 low, 1 medium, 2 high
    uint8_t showFps;
    uint8_t shotMeter;
    uint8_t replays;
    uint8_t camera;            // default camera (game::CameraMode)
    uint8_t autoSubs;
    uint8_t keys[NUM_ACTIONS]; // input::Key per action
    uint8_t reserved[7];
};

constexpr uint16_t VERSION = 1;

void defaults(Settings& s);
void defaultKeys(Settings& s);
// Clamp every field into range (used after loading).
void sanitize(Settings& s);
float quarterSeconds(const Settings& s);
const char* quarterLabel(const Settings& s, char* buf, int len);

bool load(Settings& s);        // false: defaults were used
bool store(const Settings& s);

// Keys reserved for the system: never accepted when remapping.
bool keyReserved(input::Key k);

} // namespace settings
