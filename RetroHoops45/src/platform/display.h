// RetroHoops45 - display abstraction
// Device: Ndless lcd_init(SCR_320x240_565) + lcd_blit() (handles the rotated
// 240x320 HW-W panels of newer CX II units). Host: in-memory buffer.
#pragma once
#include <stdint.h>

namespace display {

constexpr int W = 320;
constexpr int H = 240;

bool init();
void shutdown();
// The single RGB565 back buffer (W*H) the game renders into.
uint16_t* buffer();
// Copy the back buffer to the LCD.
void present();

inline uint16_t rgb(int r, int g, int b) {
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | ((b & 0xF8) >> 3));
}

} // namespace display
