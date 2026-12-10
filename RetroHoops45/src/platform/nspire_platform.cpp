// RetroHoops45 - TI-Nspire CX II platform services (Ndless)
//
// Timer: the Ndless SDK's own msleep() (libndls/sleep.c) documents that on CX/CX II
// the SP804 dual timer at 0x900D0000 is clocked at 32 kHz. Timer 1 (0x900D0000) is
// the OS tick, so we use timer 2 (0x900D0020, standard SP804 layout:
// LOAD +0x00, VALUE +0x04, CONTROL +0x08, INTCLR +0x0C, BGLOAD +0x18) as a 32-bit
// free-running down counter with its interrupt disabled. Original register values
// are saved and restored on exit. A self test verifies the counter moves; the rate
// is re-calibrated against the RTC (0x90090000, 1 Hz, also used by libsyscalls'
// gettimeofday) during the first seconds of play. If the timer does not tick the
// game uses RTC + frame counting.
#ifdef _TINSPIRE
#include "nspire_platform.h"
#include <libndls.h>
#include <string.h>

namespace platform {

static volatile uint32_t* const T2_LOAD = (volatile uint32_t*)0x900D0020;
static volatile uint32_t* const T2_VALUE = (volatile uint32_t*)0x900D0024;
static volatile uint32_t* const T2_CTRL = (volatile uint32_t*)0x900D0028;
static volatile uint32_t* const T2_INTCLR = (volatile uint32_t*)0x900D002C;
static volatile uint32_t* const T2_BGLOAD = (volatile uint32_t*)0x900D0038;
static volatile uint32_t* const RTC_SEC = (volatile uint32_t*)0x90090000;

static uint32_t s_savedLoad, s_savedCtrl, s_savedBg;
static bool s_tookTimer = false;
static bool s_precise = false;
static uint32_t s_lastRaw = 0;
static uint64_t s_ticks = 0;      // accumulated timer ticks
static uint32_t s_hz = 32768;     // calibrated rate
// calibration
static uint32_t s_calSec = 0;
static uint64_t s_calTicks = 0;
static int s_calStage = 0;
// RTC fallback
static uint32_t s_rtcBase = 0;

static char s_dir[256];

static void timerTakeOver() {
    uint32_t ctrl = *T2_CTRL;
    // bit7 enable, bit6 periodic, bit5 int enable, bit1 32-bit, bit0 one-shot
    bool alreadyFree = (ctrl & 0x80) && !(ctrl & 0x40) && !(ctrl & 0x01) && (ctrl & 0x02) && !(ctrl & 0x20);
    if (alreadyFree) { s_tookTimer = false; return; }
    s_savedLoad = *T2_LOAD;
    s_savedCtrl = ctrl;
    s_savedBg = *T2_BGLOAD;
    *T2_CTRL = 0;
    *T2_INTCLR = 1;
    *T2_LOAD = 0xFFFFFFFFu;
    *T2_CTRL = 0x82; // enable, free-running, no interrupt, prescale 1, 32-bit
    s_tookTimer = true;
}

static void timerRestore() {
    if (!s_tookTimer) return;
    *T2_CTRL = 0;
    *T2_INTCLR = 1;
    *T2_LOAD = s_savedLoad;
    *T2_BGLOAD = s_savedBg;
    *T2_CTRL = s_savedCtrl;
    s_tookTimer = false;
}

bool init(int argc, char** argv) {
    s_dir[0] = 0;
    if (argc > 0 && argv && argv[0]) {
        strncpy(s_dir, argv[0], sizeof(s_dir) - 1);
        s_dir[sizeof(s_dir) - 1] = 0;
        char* p = strrchr(s_dir, '/');
        if (p) p[1] = 0; else s_dir[0] = 0;
    }
    if (!s_dir[0]) strcpy(s_dir, "/documents/");

    timerTakeOver();
    // self test: counter must move within a short busy loop
    uint32_t a = *T2_VALUE;
    for (volatile int i = 0; i < 200000; ++i) {}
    uint32_t b = *T2_VALUE;
    s_precise = (a != b);
    s_lastRaw = *T2_VALUE;
    s_rtcBase = *RTC_SEC;
    s_calSec = s_rtcBase;
    return true;
}

void shutdown() { timerRestore(); }

static void calibrate() {
    // Count timer ticks across two RTC second boundaries.
    uint32_t sec = *RTC_SEC;
    if (s_calStage == 0) {
        if (sec != s_calSec) { s_calSec = sec; s_calTicks = s_ticks; s_calStage = 1; }
    } else if (s_calStage == 1) {
        if (sec - s_calSec >= 3) {
            uint64_t d = (s_ticks - s_calTicks) / (sec - s_calSec);
            if (d > 1000 && d < 200000000ULL) {
                // accept measured rate if it disagrees with 32768 by > 5 %
                if (d < 31130 || d > 34406) s_hz = (uint32_t)d;
            }
            s_calStage = 2;
        }
    }
}

uint64_t timeUs() {
    if (s_precise) {
        uint32_t raw = *T2_VALUE;
        s_ticks += (uint32_t)(s_lastRaw - raw); // down counter, wrap-safe
        s_lastRaw = raw;
        if (s_calStage < 2) calibrate();
        return s_ticks * 1000000ULL / s_hz;
    }
    return (uint64_t)(*RTC_SEC - s_rtcBase) * 1000000ULL;
}

bool hasPreciseTimer() { return s_precise; }
const char* dataDir() { return s_dir; }
bool isCalculator() { return true; }
uint32_t freeMemoryEstimate() { return 0; }
bool quitRequested() { return on_key_pressed(); }

} // namespace platform
#endif
