// RetroHoops45 - software rasterizer (flat shaded triangles, lines, sprites)
//
// Coordinates: screen x/y in 28.4 fixed point (1/16 pixel), pixel centres at
// +0.5. Depth: w = (1/z) scaled so the near plane (0.25 m) maps to 65535<<8;
// the 16-bit depth buffer stores w>>8, larger = closer, cleared to 0.
// All per-pixel / per-edge work is integer only (no FPU on the ARM926EJ-S).
#pragma once
#include <stdint.h>

namespace raster {

struct Target {
    uint16_t* color;
    uint16_t* depth;
    int w, h;       // pixels
};
extern Target g_rt;

void setTarget(uint16_t* color, uint16_t* depth, int w, int h);

struct SV {          // screen vertex
    int32_t x, y;    // 28.4
    int32_t w;       // depth key (Q8 of 16-bit depth)
};

enum Mode : uint8_t {
    M_SOLID = 0,     // depth test + write
    M_TEST = 1,      // depth test, no write
    M_GLASS = 2,     // depth test, 50 % blend, no write
    M_DARKEN = 3,    // depth test (>= ), darken existing pixel (blob shadows)
    M_OVERLAY = 4,   // no depth test, no write
    M_SHADOW = 5,    // like DARKEN but each pixel is darkened only once per frame:
                     // scene colours keep blue bit 0 clear, shadowed pixels set it
    M_DECAL = 6,     // floor decal: biased depth test (no fighting with the floor), no write
    M_DECAL_GLOW = 7,// floor decal, 50 % blend
};
// Every colour written by scene geometry must have bit 0 clear (see M_SHADOW).
constexpr uint16_t SCENE_MASK = 0xFFFE;

// Guard band: callers must clip so |x|,|y| (pixels) stay below this.
constexpr int GUARD = 500; // keeps 28.4 edge math inside int32

void triangle(const SV& a, const SV& b, const SV& c, uint16_t color, int mode);
// width 2 doubles the line across its minor axis (close-up cords)
void line(const SV& a, const SV& b, uint16_t color, int width = 1);
// Depth tested axis aligned rectangle at constant depth (crowd impostors).
void rectDepth(int x0, int y0, int x1, int y1, uint16_t depth16, uint16_t color);

// 2D helpers (no depth)
void fillRect(int x, int y, int w, int h, uint16_t c);
void fillRectBlend(int x, int y, int w, int h, uint16_t c); // 50 % blend
void darkenRect(int x, int y, int w, int h);
void hline(int x0, int x1, int y, uint16_t c);
void vline(int x, int y0, int y1, uint16_t c);
void rect(int x, int y, int w, int h, uint16_t c);
void line2D(int x0, int y0, int x1, int y1, uint16_t c);
void fillCircle(int cx, int cy, int r, uint16_t c);

inline uint16_t blend50(uint16_t a, uint16_t b) {
    return (uint16_t)(((a & 0xF7DE) >> 1) + ((b & 0xF7DE) >> 1));
}
inline uint16_t darken(uint16_t a) { // ~60 %
    uint16_t h = (uint16_t)((a & 0xF7DE) >> 1);
    return (uint16_t)(h + ((h & 0xE79C) >> 2));
}

// Statistics for the performance overlay / benchmarks
struct Stats { uint32_t tris, pixels, culled, clipped; };
extern Stats g_stats;
void resetStats();

} // namespace raster
