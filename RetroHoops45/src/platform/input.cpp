// RetroHoops45 - keypad input (device + shared logic)
#include "input.h"
#include <string.h>

#ifdef _TINSPIRE
#include <libndls.h>
#include <keys.h>
#endif

namespace input {

static uint8_t s_cur[KEY_COUNT];
static uint8_t s_prev[KEY_COUNT];
static uint8_t s_host[KEY_COUNT];
static float s_touchX = 0, s_touchY = 0;
static bool s_touch = false;

static const char* const s_names[KEY_COUNT] = {
    "UP", "DOWN", "LEFT", "RIGHT", "CLICK",
    "ESC", "PAD", "TAB", "ON", "DOC", "MENU",
    "CTRL", "SHIFT", "VAR", "DEL",
    "=", "TRIG", "^", "X2", "E^X", "10^X", "(", ")",
    "CATLG", "TMPL",
    "0", "1", "2", "3", "4", "5", "6", "7", "8", "9",
    ".", "(-)", "ENTER", "RET",
    "+", "-", "*", "/", ",",
    "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M",
    "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z",
    "SPACE", "EE", "PI", "FLAG", "?!",
};

const char* keyName(Key k) { return (k < KEY_COUNT) ? s_names[k] : "?"; }

#ifdef _TINSPIRE
// Map (non-arrow) keys to Ndless key descriptors.
static const t_key* keyDesc(int k) {
    switch (k) {
    case K_ESC: return &KEY_NSPIRE_ESC;
    case K_SCRATCHPAD: return &KEY_NSPIRE_SCRATCHPAD;
    case K_TAB: return &KEY_NSPIRE_TAB;
    case K_HOME: return &KEY_NSPIRE_HOME;
    case K_DOC: return &KEY_NSPIRE_DOC;
    case K_MENU: return &KEY_NSPIRE_MENU;
    case K_CTRL: return &KEY_NSPIRE_CTRL;
    case K_SHIFT: return &KEY_NSPIRE_SHIFT;
    case K_VAR: return &KEY_NSPIRE_VAR;
    case K_DEL: return &KEY_NSPIRE_DEL;
    case K_EQU: return &KEY_NSPIRE_EQU;
    case K_TRIG: return &KEY_NSPIRE_TRIG;
    case K_EXP: return &KEY_NSPIRE_EXP;
    case K_SQU: return &KEY_NSPIRE_SQU;
    case K_EEXP: return &KEY_NSPIRE_eEXP;
    case K_TENX: return &KEY_NSPIRE_TENX;
    case K_LP: return &KEY_NSPIRE_LP;
    case K_RP: return &KEY_NSPIRE_RP;
    case K_CAT: return &KEY_NSPIRE_CAT;
    case K_FRAC: return &KEY_NSPIRE_FRAC;
    case K_0: return &KEY_NSPIRE_0;
    case K_1: return &KEY_NSPIRE_1;
    case K_2: return &KEY_NSPIRE_2;
    case K_3: return &KEY_NSPIRE_3;
    case K_4: return &KEY_NSPIRE_4;
    case K_5: return &KEY_NSPIRE_5;
    case K_6: return &KEY_NSPIRE_6;
    case K_7: return &KEY_NSPIRE_7;
    case K_8: return &KEY_NSPIRE_8;
    case K_9: return &KEY_NSPIRE_9;
    case K_PERIOD: return &KEY_NSPIRE_PERIOD;
    case K_NEGATIVE: return &KEY_NSPIRE_NEGATIVE;
    case K_ENTER: return &KEY_NSPIRE_ENTER;
    case K_RET: return &KEY_NSPIRE_RET;
    case K_PLUS: return &KEY_NSPIRE_PLUS;
    case K_MINUS: return &KEY_NSPIRE_MINUS;
    case K_MULTIPLY: return &KEY_NSPIRE_MULTIPLY;
    case K_DIVIDE: return &KEY_NSPIRE_DIVIDE;
    case K_COMMA: return &KEY_NSPIRE_COMMA;
    case K_A: return &KEY_NSPIRE_A; case K_B: return &KEY_NSPIRE_B; case K_C: return &KEY_NSPIRE_C;
    case K_D: return &KEY_NSPIRE_D; case K_E: return &KEY_NSPIRE_E; case K_F: return &KEY_NSPIRE_F;
    case K_G: return &KEY_NSPIRE_G; case K_H: return &KEY_NSPIRE_H; case K_I: return &KEY_NSPIRE_I;
    case K_J: return &KEY_NSPIRE_J; case K_K: return &KEY_NSPIRE_K; case K_L: return &KEY_NSPIRE_L;
    case K_M: return &KEY_NSPIRE_M; case K_N: return &KEY_NSPIRE_N; case K_O: return &KEY_NSPIRE_O;
    case K_P: return &KEY_NSPIRE_P; case K_Q: return &KEY_NSPIRE_Q; case K_R: return &KEY_NSPIRE_R;
    case K_S: return &KEY_NSPIRE_S; case K_T: return &KEY_NSPIRE_T; case K_U: return &KEY_NSPIRE_U;
    case K_V: return &KEY_NSPIRE_V; case K_W: return &KEY_NSPIRE_W; case K_X: return &KEY_NSPIRE_X;
    case K_Y: return &KEY_NSPIRE_Y; case K_Z: return &KEY_NSPIRE_Z;
    case K_SPACE: return &KEY_NSPIRE_SPACE;
    case K_EE: return &KEY_NSPIRE_EE;
    case K_PI: return &KEY_NSPIRE_PI;
    case K_FLAG: return &KEY_NSPIRE_FLAG;
    case K_QUESEXCL: return &KEY_NSPIRE_QUESEXCL;
    default: return 0;
    }
}

void poll() {
    memcpy(s_prev, s_cur, sizeof(s_cur));
    for (int k = K_ESC; k < KEY_COUNT; ++k) {
        const t_key* d = keyDesc(k);
        s_cur[k] = d ? (isKeyPressed(*d) ? 1 : 0) : 0;
    }
    // Arrows: one touchpad scan per frame (each isKeyPressed() on an arrow
    // would trigger its own I2C read on touchpad models).
    s_cur[K_UP] = s_cur[K_DOWN] = s_cur[K_LEFT] = s_cur[K_RIGHT] = s_cur[K_CLICK] = 0;
    s_touch = false;
    if (is_touchpad) {
        touchpad_report_t rep;
        if (touchpad_scan(&rep) == 0) {
            touchpad_info_t* info = touchpad_getinfo();
            if (rep.contact && info && info->width && info->height) {
                s_touchX = (float)rep.x / (float)info->width * 2.0f - 1.0f;
                s_touchY = (float)rep.y / (float)info->height * 2.0f - 1.0f;
                s_touch = true;
            }
            if (rep.pressed) {
                switch (rep.arrow) {
                case TPAD_ARROW_UP: s_cur[K_UP] = 1; break;
                case TPAD_ARROW_DOWN: s_cur[K_DOWN] = 1; break;
                case TPAD_ARROW_LEFT: s_cur[K_LEFT] = 1; break;
                case TPAD_ARROW_RIGHT: s_cur[K_RIGHT] = 1; break;
                case TPAD_ARROW_UPRIGHT: s_cur[K_UP] = s_cur[K_RIGHT] = 1; break;
                case TPAD_ARROW_RIGHTDOWN: s_cur[K_DOWN] = s_cur[K_RIGHT] = 1; break;
                case TPAD_ARROW_DOWNLEFT: s_cur[K_DOWN] = s_cur[K_LEFT] = 1; break;
                case TPAD_ARROW_LEFTUP: s_cur[K_UP] = s_cur[K_LEFT] = 1; break;
                case TPAD_ARROW_CLICK: s_cur[K_CLICK] = 1; break;
                default: break;
                }
            }
        }
    } else {
        // clickpad: arrows are ordinary keys
        s_cur[K_UP] = isKeyPressed(KEY_NSPIRE_UP) ? 1 : 0;
        s_cur[K_DOWN] = isKeyPressed(KEY_NSPIRE_DOWN) ? 1 : 0;
        s_cur[K_LEFT] = isKeyPressed(KEY_NSPIRE_LEFT) ? 1 : 0;
        s_cur[K_RIGHT] = isKeyPressed(KEY_NSPIRE_RIGHT) ? 1 : 0;
        s_cur[K_CLICK] = isKeyPressed(KEY_NSPIRE_CLICK) ? 1 : 0;
    }
}
#else
void poll() {
    memcpy(s_prev, s_cur, sizeof(s_cur));
    memcpy(s_cur, s_host, sizeof(s_cur));
}
#endif

bool down(Key k) { return k < KEY_COUNT && s_cur[k]; }
bool pressed(Key k) { return k < KEY_COUNT && s_cur[k] && !s_prev[k]; }
bool released(Key k) { return k < KEY_COUNT && !s_cur[k] && s_prev[k]; }
bool anyPressed() {
    for (int k = 0; k < KEY_COUNT; ++k)
        if (s_cur[k] && !s_prev[k]) return true;
    return false;
}
bool touchVector(float* x, float* y) {
    if (!s_touch) return false;
    *x = s_touchX; *y = s_touchY;
    return true;
}
void hostSetKey(Key k, bool isDown) { if (k < KEY_COUNT) s_host[k] = isDown ? 1 : 0; }
void hostClear() { memset(s_host, 0, sizeof(s_host)); }

} // namespace input
