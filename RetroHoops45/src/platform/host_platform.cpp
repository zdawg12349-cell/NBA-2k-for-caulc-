// RetroHoops45 - host (Linux/desktop) platform: used for automated tests,
// benchmarks, screenshots and an optional SDL2 window (make desktop).
#ifndef _TINSPIRE
#include "display.h"
#include "input.h"
#include "nspire_platform.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <zlib.h>

#ifdef RH_SDL
#include <SDL2/SDL.h>
#endif

namespace display {
static uint16_t s_fb[W * H];
#ifdef RH_SDL
static SDL_Window* s_win = 0;
static SDL_Renderer* s_ren = 0;
static SDL_Texture* s_tex = 0;
#endif
static bool s_window = false;

bool init() {
    memset(s_fb, 0, sizeof(s_fb));
#ifdef RH_SDL
    if (getenv("RH_HEADLESS") == 0) {
        if (SDL_Init(SDL_INIT_VIDEO) == 0) {
            s_win = SDL_CreateWindow("RETRO HOOPS 45", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, W * 3, H * 3, 0);
            s_ren = SDL_CreateRenderer(s_win, -1, SDL_RENDERER_PRESENTVSYNC);
            s_tex = SDL_CreateTexture(s_ren, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, W, H);
            s_window = (s_win && s_ren && s_tex);
        }
    }
#endif
    return true;
}
void shutdown() {
#ifdef RH_SDL
    if (s_tex) SDL_DestroyTexture(s_tex);
    if (s_ren) SDL_DestroyRenderer(s_ren);
    if (s_win) SDL_DestroyWindow(s_win);
    if (s_window) SDL_Quit();
#endif
}
uint16_t* buffer() { return s_fb; }
void present() {
#ifdef RH_SDL
    if (s_window) {
        SDL_UpdateTexture(s_tex, 0, s_fb, W * 2);
        SDL_RenderClear(s_ren);
        SDL_RenderCopy(s_ren, s_tex, 0, 0);
        SDL_RenderPresent(s_ren);
    }
#endif
    (void)s_window;
}
} // namespace display

namespace platform {
static char s_dir[512] = "./";
static uint64_t s_t0 = 0;
static bool s_quit = false;

static uint64_t rawUs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)(ts.tv_nsec / 1000);
}

bool init(int argc, char** argv) {
    (void)argc; (void)argv;
    const char* d = getenv("RH_DATA_DIR");
    if (d) { snprintf(s_dir, sizeof(s_dir), "%s/", d); }
    s_t0 = rawUs();
    return true;
}
void shutdown() {}
uint64_t timeUs() { return rawUs() - s_t0; }
bool hasPreciseTimer() { return true; }
const char* dataDir() { return s_dir; }
bool isCalculator() { return false; }
uint32_t freeMemoryEstimate() { return 0; }

#ifdef RH_SDL
static input::Key mapSdl(SDL_Keycode k) {
    using namespace input;
    switch (k) {
    case SDLK_UP: return K_UP; case SDLK_DOWN: return K_DOWN;
    case SDLK_LEFT: return K_LEFT; case SDLK_RIGHT: return K_RIGHT;
    case SDLK_RETURN: return K_ENTER; case SDLK_ESCAPE: return K_ESC;
    case SDLK_TAB: return K_TAB; case SDLK_LCTRL: case SDLK_RCTRL: return K_CTRL;
    case SDLK_LSHIFT: case SDLK_RSHIFT: return K_SHIFT;
    case SDLK_BACKSPACE: return K_DEL; case SDLK_v: return K_VAR;
    case SDLK_d: return K_DOC; case SDLK_m: return K_MENU;
    case SDLK_SPACE: return K_CLICK;
    case SDLK_0: case SDLK_KP_0: return K_0; case SDLK_1: case SDLK_KP_1: return K_1;
    case SDLK_2: case SDLK_KP_2: return K_2; case SDLK_3: case SDLK_KP_3: return K_3;
    case SDLK_4: case SDLK_KP_4: return K_4; case SDLK_5: case SDLK_KP_5: return K_5;
    case SDLK_6: case SDLK_KP_6: return K_6; case SDLK_7: case SDLK_KP_7: return K_7;
    case SDLK_8: case SDLK_KP_8: return K_8; case SDLK_9: case SDLK_KP_9: return K_9;
    case SDLK_EQUALS: return K_EQU;
    default: return KEY_COUNT;
    }
}
#endif

bool quitRequested() {
#ifdef RH_SDL
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) s_quit = true;
        if (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) {
            input::Key k = mapSdl(e.key.keysym.sym);
            if (k != input::KEY_COUNT) input::hostSetKey(k, e.type == SDL_KEYDOWN);
        }
    }
#endif
    return s_quit;
}
} // namespace platform

// --------------------------------------------------------------- screenshots
// Minimal PNG writer (zlib) used by the host tools to produce screenshots.
namespace hostshot {
static void put32(unsigned char* p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void chunk(FILE* f, const char* type, const unsigned char* data, uint32_t len) {
    unsigned char hdr[8];
    put32(hdr, len); memcpy(hdr + 4, type, 4);
    fwrite(hdr, 1, 8, f);
    if (len) fwrite(data, 1, len, f);
    uint32_t crc = crc32(0, hdr + 4, 4);
    if (len) crc = crc32(crc, data, len);
    unsigned char c[4]; put32(c, crc); fwrite(c, 1, 4, f);
}
bool savePng(const char* path, const uint16_t* fb, int w, int h, int scale) {
    int W2 = w * scale, H2 = h * scale;
    size_t rawLen = (size_t)(W2 * 3 + 1) * H2;
    unsigned char* raw = (unsigned char*)malloc(rawLen);
    if (!raw) return false;
    for (int y = 0; y < H2; ++y) {
        unsigned char* row = raw + (size_t)y * (W2 * 3 + 1);
        row[0] = 0;
        const uint16_t* src = fb + (y / scale) * w;
        for (int x = 0; x < W2; ++x) {
            uint16_t c = src[x / scale];
            int r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
            row[1 + x * 3 + 0] = (unsigned char)((r << 3) | (r >> 2));
            row[1 + x * 3 + 1] = (unsigned char)((g << 2) | (g >> 4));
            row[1 + x * 3 + 2] = (unsigned char)((b << 3) | (b >> 2));
        }
    }
    uLongf zLen = compressBound(rawLen);
    unsigned char* z = (unsigned char*)malloc(zLen);
    if (!z) { free(raw); return false; }
    compress2(z, &zLen, raw, rawLen, 6);
    FILE* f = fopen(path, "wb");
    if (!f) { free(raw); free(z); return false; }
    static const unsigned char sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    fwrite(sig, 1, 8, f);
    unsigned char ihdr[13];
    put32(ihdr, W2); put32(ihdr + 4, H2);
    ihdr[8] = 8; ihdr[9] = 2; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    chunk(f, "IHDR", ihdr, 13);
    chunk(f, "IDAT", z, (uint32_t)zLen);
    chunk(f, "IEND", 0, 0);
    fclose(f);
    free(raw); free(z);
    return true;
}
} // namespace hostshot
#endif
