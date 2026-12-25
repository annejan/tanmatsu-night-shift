// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
// The badge's own code on a PC. shift FPS OUT.raw [FROM TO]: the film, 800x480 rgb565le with its words; "-": to stdout.
// The chip's machines (hw_*) are plain loops here; pictures/ is unpacked by ffmpeg.
#include <pthread.h>
#include <stdio.h>
#include <time.h>
#include "../src/demo.h"
#include "../src/words.h"
extern band_t band; void band_start(uint32_t); void band_make(int16_t*);
void* plat_big(size_t n) { return calloc(1, n); }
void* plat_fast(size_t n) { return calloc(1, n); }
int64_t plat_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000ll + t.tv_nsec / 1000; }
static void* other(void* f) { ((void (*)(int))f)(1); return NULL; }
void plat_both(void (*f)(int)) { pthread_t p; pthread_create(&p, NULL, other, (void*)f); f(0); pthread_join(p, NULL); }
static const char* names[PICTURES] = {"night0", "night1", "night2", "wall_night", "cellar", "dawn1", "dawn2", "wall_dawn", "quilt0", "quilt1", "quilt2", "quilt3", "brass", "dream"};
bool hw_jpeg(int k, uint16_t* out, int w, int h) {
    static uint16_t* kept[PICTURES]; const size_t n = (size_t)(w * h);
    if (!kept[k]) { char c[200]; snprintf(c, sizeof c, "ffmpeg -v error -i pictures/%s.jpg -f rawvideo -pix_fmt rgb565le -", names[k]); FILE* f = popen(c, "r"); kept[k] = malloc(n * 2); if (!f || fread(kept[k], 2, n, f) != n) { fprintf(stderr, "no picture %s\n", names[k]); return false; } pclose(f); }
    memcpy(out, kept[k], n * 2); return true;
}
bool hw_jpeg_fine(int k, uint16_t* out, int w, int h) { return hw_jpeg(k, out, w, h); }
void hw_copy(void* o, const void* i, size_t n) { memcpy(o, i, n); }
void hw_wait(void) {}
void hw_fill(uint16_t* p, int pw, int ph, int x, int y, int w, int h, uint16_t c) { if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > pw || y + h > ph) { fprintf(stderr, "bad fill %d,%d %dx%d in %dx%d\n", x, y, w, h, pw, ph); return; } for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) p[j * pw + i] = c; }
void hw_fade(uint16_t* p, int w, int h, int a) { for (int i = 0; i < w * h; i++) p[i] = dark565(p[i], (uint32_t)(32 - a * 32 / 255)); }
static void twice(const uint16_t* p, uint16_t* o) {     // the PPA's scaler blends between pixels
    static const int sh[3] = {11, 5, 0}, mask[3] = {31, 63, 31};
    for (int y = 0; y < BIG_H; y++) for (int x = 0; x < BIG_W; x++) {
        const int fx = x * 2 - 1, fy = y * 2 - 1, x0 = fx < 0 ? 0 : fx >> 2, y0 = fy < 0 ? 0 : fy >> 2, x1 = x0 + 1 < W ? x0 + 1 : x0, y1 = y0 + 1 < H ? y0 + 1 : y0, kx = fx < 0 ? 0 : fx & 3, ky = fy < 0 ? 0 : fy & 3; const uint16_t a = p[y0 * W + x0], b = p[y0 * W + x1], c = p[y1 * W + x0], d = p[y1 * W + x1]; uint16_t r = 0;
        for (int i = 0; i < 3; i++) { const int A = a >> sh[i] & mask[i], B = b >> sh[i] & mask[i], C = c >> sh[i] & mask[i], D = d >> sh[i] & mask[i]; r |= (uint16_t)(((A * (4 - kx) + B * kx) * (4 - ky) + (C * (4 - kx) + D * kx) * ky + 8) >> 4 << sh[i]); }
        o[y * BIG_W + x] = r;
    }
}
int main(int n, char** a) {
    if (n < 3) return 1;
    static int16_t echo[ECHO * 2], junk[BLOCK * 2]; static uint16_t p[BIG_W * BIG_H], panel[BIG_W * BIG_H]; band.echo = echo; if (!demo_init() || !words_init()) return 1;
    const float fps = (float)atof(a[1]), from = n > 4 ? (float)atof(a[3]) : 0, to = n > 4 ? (float)atof(a[4]) : T_END; FILE* f = strcmp(a[2], "-") ? fopen(a[2], "wb") : stdout; uint32_t seen = 0, made = 0; int64_t us = 0; int k = 0; frame_t fr; if (!f) return 1;
    band_start(0);
    for (int i = 0; (float)i / fps < to; i++) {
        const float t = (float)i / fps;
        while ((float)made / RATE <= t && made < BARS * BAR_FRAMES) { band_make(junk); made += BLOCK; for (; seen < band.events; seen++) demo_note(&band.ev[seen % EVENTS]); }
        if (t < from) continue;
        const int64_t b = plat_us(); demo_frame(p, t, &fr); us += plat_us() - b; k++;
        if (fr.w == BIG_W) memcpy(panel, p, sizeof panel); else twice(p, panel);
        words_draw(panel, &fr); fwrite(panel, 2, BIG_W * BIG_H, f);
    }
    fclose(f); fprintf(stderr, "%d pictures, %.2f ms each here\n", k, (double)us / 1e3 / k); return 0;
}
