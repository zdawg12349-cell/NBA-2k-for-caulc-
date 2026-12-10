// RetroHoops45 - bitmap text (5x7 UI font, 7x10 scoreboard digits)
#pragma once
#include <stdint.h>

namespace font {

constexpr int CW = 6;   // small font advance (5 + 1)
constexpr int CH = 8;   // small font line height
constexpr int BW = 8;   // big digit advance
constexpr int BH = 10;

int width(const char* s, int scale = 1);
void text(int x, int y, const char* s, uint16_t color, int scale = 1);
void textShadow(int x, int y, const char* s, uint16_t color, uint16_t shadow, int scale = 1);
void textCentered(int cx, int y, const char* s, uint16_t color, int scale = 1);
void textCenteredShadow(int cx, int y, const char* s, uint16_t color, uint16_t shadow, int scale = 1);
void textRight(int rx, int y, const char* s, uint16_t color, int scale = 1);

int bigWidth(const char* s, int scale = 1);
void big(int x, int y, const char* s, uint16_t color, int scale = 1);
void bigShadow(int x, int y, const char* s, uint16_t color, uint16_t shadow, int scale = 1);

// Custom glyph codes usable inside strings
#define GLYPH_UP "\x01"
#define GLYPH_DOWN "\x02"
#define GLYPH_LEFT "\x03"
#define GLYPH_RIGHT "\x04"
#define GLYPH_BALL "\x05"
#define GLYPH_STAR "\x06"
#define GLYPH_BLOCK "\x07"
#define GLYPH_CURSOR "\x08"

} // namespace font
