// RetroHoops45 - raw keypad input
// Only keys that exist on the TI-Nspire CX II keypad (Ndless keys.h, touchpad
// layout column) are listed. The touchpad/clickpad is scanned ONCE per frame.
#pragma once
#include <stdint.h>

namespace input {

enum Key : uint8_t {
    K_UP, K_DOWN, K_LEFT, K_RIGHT,         // touchpad edges (incl. diagonals)
    K_CLICK,                               // touchpad centre click
    K_ESC, K_SCRATCHPAD, K_TAB, K_HOME, K_DOC, K_MENU,
    K_CTRL, K_SHIFT, K_VAR, K_DEL,
    K_EQU, K_TRIG, K_EXP, K_SQU, K_EEXP, K_TENX, K_LP, K_RP,
    K_CAT, K_FRAC,
    K_0, K_1, K_2, K_3, K_4, K_5, K_6, K_7, K_8, K_9,
    K_PERIOD, K_NEGATIVE, K_ENTER, K_RET,
    K_PLUS, K_MINUS, K_MULTIPLY, K_DIVIDE, K_COMMA,
    K_A, K_B, K_C, K_D, K_E, K_F, K_G, K_H, K_I, K_J, K_K, K_L, K_M,
    K_N, K_O, K_P, K_Q, K_R, K_S, K_T, K_U, K_V, K_W, K_X, K_Y, K_Z,
    K_SPACE, K_EE, K_PI, K_FLAG, K_QUESEXCL,
    KEY_COUNT
};

// Read all keys (call once per rendered frame).
void poll();
bool down(Key k);
bool pressed(Key k);   // went down since previous poll
bool released(Key k);  // went up since previous poll
bool anyPressed();
// Touchpad analog position when a finger rests on it (-1..1), false if none.
bool touchVector(float* x, float* y);
const char* keyName(Key k);

// Host builds: feed key state directly (tests / scripted demo / SDL window)
void hostSetKey(Key k, bool isDown);
void hostClear();

} // namespace input
