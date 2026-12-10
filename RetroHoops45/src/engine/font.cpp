// RetroHoops45 - bitmap text implementation
#include "font.h"
#include "rasterizer.h"
#include "../generated/font_data.h"

namespace font {

static int glyphIndex(unsigned char c) {
    if (c >= 'a' && c <= 'z') c = (unsigned char)(c - 32);
    if (c >= 32 && c < 96) return c - 32;
    if (c >= 1 && c <= 8) return 64 + (c - 1);
    if (c == '{') return '(' - 32;
    if (c == '}') return ')' - 32;
    if (c == '|') return '!' - 32;
    return '?' - 32;
}

int width(const char* s, int scale) {
    int n = 0;
    while (*s) { if (*s != '\n') ++n; ++s; }
    return n * CW * scale;
}

void text(int x, int y, const char* s, uint16_t color, int scale) {
    const raster::Target& rt = raster::g_rt;
    int x0 = x;
    for (; *s; ++s) {
        if (*s == '\n') { y += CH * scale; x = x0; continue; }
        const uint8_t* g = FONT_SMALL[glyphIndex((unsigned char)*s)];
        for (int r = 0; r < 7; ++r) {
            uint8_t bits = g[r];
            if (!bits) continue;
            for (int c = 0; c < 5; ++c) {
                if (!(bits & (0x10 >> c))) continue;
                for (int sy = 0; sy < scale; ++sy) {
                    int py = y + r * scale + sy;
                    if ((unsigned)py >= (unsigned)rt.h) continue;
                    uint16_t* row = rt.color + py * rt.w;
                    for (int sx = 0; sx < scale; ++sx) {
                        int px = x + c * scale + sx;
                        if ((unsigned)px < (unsigned)rt.w) row[px] = color;
                    }
                }
            }
        }
        x += CW * scale;
    }
}

void textShadow(int x, int y, const char* s, uint16_t color, uint16_t shadow, int scale) {
    text(x + scale, y + scale, s, shadow, scale);
    text(x, y, s, color, scale);
}
void textCentered(int cx, int y, const char* s, uint16_t color, int scale) {
    text(cx - width(s, scale) / 2, y, s, color, scale);
}
void textCenteredShadow(int cx, int y, const char* s, uint16_t color, uint16_t shadow, int scale) {
    textShadow(cx - width(s, scale) / 2, y, s, color, shadow, scale);
}
void textRight(int rx, int y, const char* s, uint16_t color, int scale) {
    text(rx - width(s, scale), y, s, color, scale);
}

static int bigIndex(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c == ':') return 10;
    if (c == '.') return 11;
    if (c == '-') return 12;
    return -1;
}

int bigWidth(const char* s, int scale) {
    int n = 0;
    for (; *s; ++s) n += (*s == ':' || *s == '.') ? 5 : (*s == ' ' ? 4 : BW);
    return n * scale;
}

void big(int x, int y, const char* s, uint16_t color, int scale) {
    const raster::Target& rt = raster::g_rt;
    for (; *s; ++s) {
        int gi = bigIndex(*s);
        int adv = (*s == ':' || *s == '.') ? 5 : (*s == ' ' ? 4 : BW);
        int shift = (*s == ':' || *s == '.') ? -1 : 0;
        if (gi >= 0) {
            const uint8_t* g = FONT_BIG[gi];
            for (int r = 0; r < BH; ++r) {
                uint8_t bits = g[r];
                for (int c = 0; c < 7; ++c) {
                    if (!(bits & (0x40 >> c))) continue;
                    for (int sy = 0; sy < scale; ++sy) {
                        int py = y + r * scale + sy;
                        if ((unsigned)py >= (unsigned)rt.h) continue;
                        for (int sx = 0; sx < scale; ++sx) {
                            int px = x + (c + shift) * scale + sx;
                            if ((unsigned)px < (unsigned)rt.w) rt.color[py * rt.w + px] = color;
                        }
                    }
                }
            }
        }
        x += adv * scale;
    }
}

void bigShadow(int x, int y, const char* s, uint16_t color, uint16_t shadow, int scale) {
    big(x + 1, y + 1, s, shadow, scale);
    big(x, y, s, color, scale);
}

} // namespace font
