// RetroHoops45 - platform services (timer, files, lifecycle)
#pragma once
#include <stdint.h>

namespace platform {

// Called first / last by main().
bool init(int argc, char** argv);
void shutdown();

// Monotonic microsecond clock. On the calculator this is derived from the second
// SP804 timer at 0x900D0020 (32768 Hz, configured free-running and restored on
// exit); if that timer does not tick, the RTC is used and the game falls back to
// frame-count based pacing (see nspire_platform.cpp).
uint64_t timeUs();
bool hasPreciseTimer();

// Directory holding the game's .tns (ends with '/'), used for save files.
const char* dataDir();

// True on the real calculator build.
bool isCalculator();

// Optional: free heap estimate in bytes (0 if unknown).
uint32_t freeMemoryEstimate();

// Host only: request exit (window closed). Device: ON key acts as emergency exit.
bool quitRequested();

} // namespace platform
