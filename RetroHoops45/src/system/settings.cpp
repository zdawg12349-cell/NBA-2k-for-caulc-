// RetroHoops45 - user settings and key bindings
#include "settings.h"
#include "save.h"
#include <stdio.h>
#include <string.h>

namespace settings {

const uint8_t QUARTER_MINUTES[NUM_QUARTER_CHOICES - 1] = {1, 2, 3, 4, 5, 6, 8, 10, 12};

const char* actionName(int a) {
    static const char* const N[NUM_ACTIONS] = {"SHOOT/BLOCK", "PASS/STEAL", "SPRINT", "MOVE/SWITCH", "LOB/ALLEY-OOP",
                                               "FOUL", "CAMERA", "PAUSE"};
    return (a >= 0 && a < NUM_ACTIONS) ? N[a] : "?";
}

const char* actionHelp(int a) {
    static const char* const H[NUM_ACTIONS] = {
        "HOLD+RELEASE: SHOT METER. DEF: BLOCK",
        "TAP: PASS TO STICK DIR. DEF: STEAL",
        "HOLD: TURBO (DRAINS ENERGY)",
        "BALL: DRIBBLE MOVE. DEF: SWITCH MAN",
        "LOB PASS / ALLEY-OOP TO A CUTTER",
        "DEF: INTENTIONAL FOUL",
        "CYCLE CAMERAS",
        "PAUSE MENU"};
    return (a >= 0 && a < NUM_ACTIONS) ? H[a] : "";
}

void defaultKeys(Settings& s) {
    // left-hand cluster beside the touchpad (thumb), right hand on the touchpad
    s.keys[ACT_SHOOT] = input::K_CTRL;
    s.keys[ACT_PASS] = input::K_SHIFT;
    s.keys[ACT_SPRINT] = input::K_TAB;
    s.keys[ACT_MOVE] = input::K_VAR;
    s.keys[ACT_LOB] = input::K_DEL;
    s.keys[ACT_FOUL] = input::K_EQU;
    s.keys[ACT_CAMERA] = input::K_DOC;
    s.keys[ACT_PAUSE] = input::K_ESC;
}

void defaults(Settings& s) {
    memset(&s, 0, sizeof(s));
    s.difficulty = 1;
    s.quarterChoice = 3;      // 4 minutes
    s.customMinutes = 7;
    s.quality = 1;
    s.showFps = 0;
    s.shotMeter = 1;
    s.replays = 1;
    s.camera = 0;
    s.autoSubs = 1;
    defaultKeys(s);
}

bool keyReserved(input::Key k) {
    // movement keys and the number pad stay movement keys
    switch (k) {
    case input::K_UP: case input::K_DOWN: case input::K_LEFT: case input::K_RIGHT:
    case input::K_1: case input::K_2: case input::K_3: case input::K_4:
    case input::K_6: case input::K_7: case input::K_8: case input::K_9:
        return true;
    default:
        return k >= input::KEY_COUNT;
    }
}

void sanitize(Settings& s) {
    if (s.difficulty > 2) s.difficulty = 1;
    if (s.quarterChoice >= NUM_QUARTER_CHOICES) s.quarterChoice = 3;
    if (s.customMinutes < 1 || s.customMinutes > 20) s.customMinutes = 7;
    if (s.quality > 2) s.quality = 1;
    s.showFps = s.showFps ? 1 : 0;
    s.shotMeter = s.shotMeter ? 1 : 0;
    s.replays = s.replays ? 1 : 0;
    if (s.camera > 2) s.camera = 0;
    s.autoSubs = s.autoSubs ? 1 : 0;
    bool bad = false;
    for (int a = 0; a < NUM_ACTIONS; ++a) {
        if (keyReserved((input::Key)s.keys[a])) bad = true;
        for (int b = 0; b < a; ++b)
            if (s.keys[a] == s.keys[b]) bad = true;
    }
    if (bad) defaultKeys(s);
}

float quarterSeconds(const Settings& s) {
    if (s.quarterChoice >= NUM_QUARTER_CHOICES - 1) return (float)s.customMinutes * 60.0f;
    return (float)QUARTER_MINUTES[s.quarterChoice] * 60.0f;
}

const char* quarterLabel(const Settings& s, char* buf, int len) {
    if (s.quarterChoice >= NUM_QUARTER_CHOICES - 1) snprintf(buf, (size_t)len, "CUSTOM %d MIN", s.customMinutes);
    else snprintf(buf, (size_t)len, "%d MIN", QUARTER_MINUTES[s.quarterChoice]);
    return buf;
}

static const char* FILE_BASE = "rh45cfg";

bool load(Settings& s) {
    Settings tmp;
    if (save::read(FILE_BASE, "CNFG", VERSION, &tmp, sizeof(tmp)) != save::OK) {
        defaults(s);
        return false;
    }
    s = tmp;
    sanitize(s);
    return true;
}

bool store(const Settings& s) {
    return save::write(FILE_BASE, "CNFG", VERSION, &s, sizeof(s)) == save::OK;
}

} // namespace settings
