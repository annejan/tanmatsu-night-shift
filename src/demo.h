// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Night Shift: what the parts share. A house at night; its two large cores sleep, and the small one in the
// cellar plays. The music is lp/ (on the badge the LP core makes it), the pictures are here.
#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "../lp/band.h"
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#define HOT IRAM_ATTR __attribute__((noinline))
#else
#define HOT __attribute__((noinline))
#endif
#define INLINE static inline __attribute__((always_inline))
#define BIG_W 800               // the panel's own size: the house
#define BIG_H 480
#define W 400                   // half of it: the cylinder and the dream, which the CPU draws pixel by pixel
#define H 240
#define PI 3.14159265f
#define BAR ((float)BAR_FRAMES / RATE)
#define T_END (BARS * BAR)
#define BAR_HOUSE 8
#define BAR_CELLAR 16
#define BAR_BOX 20
#define BAR_FALL 28
#define BAR_SHEEP 36
#define BAR_MORNING 44
#define BAR_LAST 52

// ---- what the PC and the badge each bring along ----
void*   plat_big(size_t size);               // zeroed, on 128 bytes; PSRAM on the badge
void*   plat_fast(size_t size);              // zeroed; internal RAM on the badge (PSRAM when that is full)
void    plat_both(void (*work)(int core));   // on both HP cores, and waits
int64_t plat_us(void);
// The chip's own machines (main/hw.c; a PC does it by hand, desktop/). Buffers on 128 bytes.
bool    hw_jpeg(int picture, uint16_t* out, int w, int h);                      // the hardware JPEG decoder: straight to RGB565
bool    hw_jpeg_fine(int picture, uint16_t* out, int w, int h);                 // the same through 24 bits, with a dither: no bands in a dark sky. Slower, for the start
void    hw_copy(void* out, const void* in, size_t bytes);                       // a DMA copy; starts it. The CPU must leave both alone until
void    hw_wait(void);                                                          // it is done
void    hw_fill(uint16_t* pic, int pw, int ph, int x, int y, int w, int h, uint16_t c);     // the PPA's fill, or the CPU when the rectangle is small. Before any drawing of the CPU's in that picture
void    hw_fade(uint16_t* pic, int pw, int ph, int alpha);                      // 0 to 255: to black, a PPA blend
enum { PIC_NIGHT0, PIC_NIGHT1, PIC_NIGHT2, PIC_WALL_NIGHT, PIC_CELLAR, PIC_DAWN1, PIC_DAWN2, PIC_WALL_DAWN, PIC_QUILT0, PIC_QUILT1, PIC_QUILT2, PIC_QUILT3, PIC_BRASS, PIC_DREAM, PICTURES };

// ---- what goes with a picture ----
enum { ALIGN_MID, ALIGN_LEFT, ALIGN_RIGHT };
typedef struct { const char* s; int16_t x, y; uint8_t size, alpha, align, reveal, spread; uint32_t rgb; } word_t;
#define WORDS 12
typedef struct { int w, h; int nwords; word_t words[WORDS]; uint8_t led[6][3], keys; } frame_t;
void add_word(frame_t* f, const char* s, int x, int y, int size, int alpha, int align, int reveal, int spread, uint32_t rgb);

bool demo_init(void);
void demo_frame(uint16_t* out, float t, frame_t* f);        // out: room for 800x480; lines f->w apart
void demo_note(const band_event_t* e);                      // every note the band struck, in order, before the picture of its time
void demo_restart(void);                                    // the film starts again
typedef struct { uint32_t all, copy, fill, draw, jpeg; int fills; } stats_t;       // microseconds of the last picture; jpeg: the last decode in the film
extern stats_t stats;
// pins.c: the score on the music box's cylinder
typedef struct { uint8_t voice, note, loud; } pin_t;
int  pins_at(int bar, int step, pin_t* out);                // up to 8

#ifdef __riscv                  // one instruction each; the compiler's own comparisons save and restore the FPU's flags
INLINE float maxf(float a, float b) { __asm__("fmax.s %0, %1, %2" : "=f"(a) : "f"(a), "f"(b)); return a; }
INLINE float minf(float a, float b) { __asm__("fmin.s %0, %1, %2" : "=f"(a) : "f"(a), "f"(b)); return a; }
#else
INLINE float maxf(float a, float b) { return a > b ? a : b; }
INLINE float minf(float a, float b) { return a < b ? a : b; }
#endif
INLINE float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
INLINE float smooth(float a, float b, float x) { x = clampf((x - a) / (b - a), 0, 1); return x * x * (3 - 2 * x); }
INLINE float mixf(float a, float b, float t) { return a + (b - a) * t; }
INLINE uint32_t hash(uint32_t a) { a ^= a >> 16; a *= 0x7feb352d; a ^= a >> 15; a *= 0x846ca68b; a ^= a >> 16; return a; }
INLINE float unit(uint32_t h) { return (float)(int)(h & 0xffffff) * (1 / 16777216.0f); }
INLINE uint16_t rgb565(int r, int g, int b) { return (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | b >> 3); }
INLINE uint16_t mix565(uint32_t a, uint32_t b, uint32_t k) {   // k: 0 (all a) to 32 (all b)
    return (uint16_t)((((a & 0xf81f) * (32 - k) + (b & 0xf81f) * k) >> 5 & 0xf81f) | (((a & 0x07e0) * (32 - k) + (b & 0x07e0) * k) >> 5 & 0x07e0));
}
INLINE uint16_t dark565(uint32_t a, uint32_t k) { return (uint16_t)(((a & 0xf81f) * k >> 5 & 0xf81f) | ((a & 0x07e0) * k >> 5 & 0x07e0)); }      // k: 0 (black) to 32
extern uint8_t curve[1025];
INLINE uint16_t tone(float r, float g, float b) { return rgb565(curve[(int)(clampf(r, 0, 1.999f) * 512)], curve[(int)(clampf(g, 0, 1.999f) * 512)], curve[(int)(clampf(b, 0, 1.999f) * 512)]); }
// the song's time of a step: the even 16ths are longer
INLINE float step_time(int bar, int step) { return (float)(bar * BAR_FRAMES + (step >> 1) * (ROW_LONG + ROW_SHORT) + (step & 1) * ROW_LONG) / RATE; }
