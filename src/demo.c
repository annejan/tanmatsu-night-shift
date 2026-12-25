// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The film. The house is a world of 800 x 2880, six pages from the stars down to the cellar, made of JPEG
// pictures that the hardware decoder unpacks at the start. The eye moves only up and down: then the part it
// sees is one piece of memory, and a picture of the house begins with one DMA copy. The lit windows are
// rectangles; blinds cut from scene to scene. The CPU draws what is left: snow, stars, a clock's hands.
#include "demo.h"
#include "words.h"
#include "scenes.h"

stats_t stats;
uint8_t curve[1025];
#define PAGES 6
#define WORLD_H (PAGES * BIG_H)
static uint16_t *world_night, *world_dawn;
#define FLOOR0 (3 * BIG_H - 120 + 0)        // the first floor's top (the page of the roofs shows a part of it); floors are 120 rows
#define FLOORS 9
// What a floor of the house plays, from the roof down
static const uint8_t floor_voice[FLOORS] = {V_HAT, V_CHORD, V_KICK, V_BASS, V_ARP, V_SNARE, V_KICK, V_HAT, V_BELL};
static float lit[VOICES][16];               // when the voice last played on that 16th
static float struck[VOICES]; static uint8_t struck_loud[VOICES], struck_note[VOICES], struck_step[VOICES]; static int count_[VOICES];

void demo_restart(void) { for (int v = 0; v < VOICES; v++) { struck[v] = -99; count_[v] = 0; for (int s = 0; s < 16; s++) lit[v][s] = -99; } }
void demo_note(const band_event_t* e) {
    const float t = (float)e->frame / RATE; if (e->voice >= VOICES) return;
    lit[e->voice][e->step & 15] = t; struck[e->voice] = t; struck_loud[e->voice] = e->loud; struck_note[e->voice] = e->note; struck_step[e->voice] = e->step; count_[e->voice]++;
}
float since(int voice, float t) { return t - struck[voice] < 0 ? 99 : t - struck[voice]; }
float hit(int voice, float t, float fall) { const float a = since(voice, t); return a > 9 ? 0 : expf(-a / fall); }
int last_note(int voice) { return struck_note[voice]; }

void add_word(frame_t* f, const char* s, int x, int y, int size, int alpha, int align, int reveal, int spread, uint32_t rgb) {
    if (f->nwords < WORDS && alpha > 0) f->words[f->nwords++] = (word_t){s, (int16_t)x, (int16_t)y, (uint8_t)size, (uint8_t)(alpha > 255 ? 255 : alpha), (uint8_t)align, (uint8_t)(reveal > 255 ? 255 : reveal < 0 ? 0 : reveal), (uint8_t)spread, rgb};
}
// A line of words that writes itself at bar a and is gone at bar b
static void say(frame_t* f, float bar, float a, float b, const char* s, int x, int y, int size, int align, int spread, uint32_t rgb) {
    if (bar < a || bar > b) return;
    add_word(f, s, x, y, size, (int)(255 * smooth(b, b - .35f, bar)), align, (int)(255 * (bar - a) / .7f), spread, rgb);
}

bool demo_init(void) {
    for (int i = 0; i < 1025; i++) { float v = (float)i / 512.0f; v = v / (1 + .28f * v) * 1.15f; curve[i] = (uint8_t)(255 * powf(clampf(v, 0, 1), .62f) + .5f); }
    world_night = plat_big(BIG_W * WORLD_H * 2); world_dawn = plat_big(BIG_W * WORLD_H * 2); if (!world_night || !world_dawn) return false;
    const size_t page = BIG_W * BIG_H; bool ok = true;
    for (int i = 0; i < 3; i++) ok &= hw_jpeg_fine(PIC_NIGHT0 + i, world_night + page * (size_t)i, BIG_W, BIG_H);
    for (int i = 0; i < 4; i++) ok &= hw_jpeg(PIC_WALL_NIGHT, world_night + page * 3 + page / 2 * (size_t)i, BIG_W, BIG_H / 2);
    ok &= hw_jpeg_fine(PIC_CELLAR, world_night + page * 5, BIG_W, BIG_H);
    ok &= hw_jpeg_fine(PIC_DAWN1, world_dawn + page, BIG_W, BIG_H) && hw_jpeg_fine(PIC_DAWN2, world_dawn + page * 2, BIG_W, BIG_H);
    for (int i = 0; i < 4; i++) ok &= hw_jpeg(PIC_WALL_DAWN, world_dawn + page * 3 + page / 2 * (size_t)i, BIG_W, BIG_H / 2);
    demo_restart();
    return ok && box_init() && dream_init();
}

// ---- small things the CPU draws ----
INLINE void dot(uint16_t* p, int x, int y, uint16_t c, int k) { if (x >= 0 && x < BIG_W && y >= 0 && y < BIG_H) { uint16_t* q = p + y * BIG_W + x; *q = mix565(*q, c, (uint32_t)k); } }
static void line(uint16_t* p, float x0, float y0, float x1, float y1, float r, uint16_t c) {        // round, thin
    const int xa = (int)(minf(x0, x1) - r - 1), xb = (int)(maxf(x0, x1) + r + 2), ya = (int)(minf(y0, y1) - r - 1), yb = (int)(maxf(y0, y1) + r + 2); const float dx = x1 - x0, dy = y1 - y0, inv = 1 / maxf(dx * dx + dy * dy, 1e-6f);
    for (int y = ya; y < yb; y++) for (int x = xa; x < xb; x++) { const float px = (float)x - x0, py = (float)y - y0, u = clampf((px * dx + py * dy) * inv, 0, 1), d = r + .5f - hypotf(px - u * dx, py - u * dy); if (d > 0) dot(p, x, y, c, (int)(32 * minf(d, 1))); }
}
static void snow(uint16_t* p, float t, float cam, float much) {
    static const uint8_t soft[3][3] = {{8, 18, 8}, {18, 30, 18}, {8, 18, 8}};
    const int n = (int)(380 * much);
    for (int i = 0; i < n; i++) {
        const uint32_t h = hash((uint32_t)i + 77); const float z = .35f + .65f * unit(h), fall = 60 + 70 * z, sway = sinf(t * (.6f + z) + (float)i) * 14 * z;
        float x = unit(hash(h)) * 860 - 30 + sway + t * 9 * z, y = unit(hash(h + 1)) * 520 + t * fall - cam * z; x -= floorf(x / 860) * 860; y -= floorf(y / 520) * 520; const int X = (int)x - 30, Y = (int)y - 20;
        if (z > .72f) for (int j = 0; j < 3; j++) for (int k = 0; k < 3; k++) dot(p, X + k, Y + j, 0xffff, soft[j][k]);
        else { dot(p, X, Y, 0xdf1f, (int)(30 * z)); if (z > .5f) dot(p, X + 1, Y, 0xdf1f, 12); }
    }
}
static void stars(uint16_t* p, float t, int cam) {      // some of them twinkle
    for (int i = 0; i < 46; i++) {
        const uint32_t h = hash((uint32_t)i + 900); const int x = (int)(unit(h) * 790) + 5, y = (int)(unit(hash(h)) * 760) + 5 - cam; if (y < 4 || y > BIG_H - 5) continue;
        const float k = maxf(0, sinf(t * (1.2f + 2 * unit(h >> 3)) + (float)i * 1.7f)); const int a = (int)(31 * k * k);
        dot(p, x, y, 0xffff, a); for (int r = 1; r < 4; r++) { const int b = a >> r; dot(p, x + r, y, 0xdf7f, b); dot(p, x - r, y, 0xdf7f, b); dot(p, x, y + r, 0xdf7f, b); dot(p, x, y - r, 0xdf7f, b); }
    }
}
// ---- the blinds: eight slats, over the whole picture when k is 1. Flat and wide: work for the PPA ----
static void blinds(uint16_t* p, int w, int h, float k, uint16_t c, uint16_t edge) {
    if (k <= 0) return;
    const int n = 8, pitch = h / n, tall = k >= 1 ? pitch : (int)((float)pitch * k);
    if (tall == pitch) { hw_fill(p, w, h, 0, 0, w, h, c); stats.fills++; return; }
    for (int i = 0; i < n; i++) { if (tall > 0) { hw_fill(p, w, h, 0, i * pitch, w, tall, c); stats.fills++; } if (tall > 2) hw_fill(p, w, h, 0, i * pitch + tall - 2, w, 2, edge); }
}
#define SLAT rgb565(24, 26, 58)
#define SLAT_EDGE rgb565(70, 76, 128)

// ---- the windows: a floor is a voice of the band, a window is a 16th of the bar ----
static const uint8_t lamp[VOICES][3] = {[V_KICK] = {255, 150, 70}, [V_SNARE] = {255, 226, 170}, [V_HAT] = {160, 214, 255}, [V_BASS] = {255, 110, 96}, [V_CHORD] = {255, 190, 110}, [V_ARP] = {150, 235, 190}, [V_BELL] = {255, 214, 96}, [V_TICK] = {200, 200, 255}};
static void windows(uint16_t* p, int cam, float t, bool night) {
    for (int f = 0; f < FLOORS; f++) {
        const int top = FLOOR0 + f * 120 + 30 - cam; if (top + 62 <= 0 || top >= BIG_H) continue;
        const int v = floor_voice[f];
        for (int s = 0; s < 16; s++) {
            const float at = v == V_CHORD ? struck[V_CHORD] + (float)s * .05f : lit[v][s], a = t - at; if (a < 0 || a > 2 * BAR) continue;
            const float k = expf(-a / .28f), rest = v == V_CHORD ? .16f + .2f * expf(-a / .8f) : .34f * smooth(1.25f * BAR, .9f * BAR, a), light = minf(1, k + rest); if (light < .03f) continue;
            const uint8_t* c = lamp[v]; const int gl[3] = {night ? 13 : 96, night ? 17 : 122, night ? 40 : 160}; int m[3]; for (int i = 0; i < 3; i++) m[i] = (int)mixf((float)gl[i], (float)c[i], light);
            int y0 = top < 0 ? 0 : top, y1 = top + 62 > BIG_H ? BIG_H : top + 62; const int x = s * 50 + 9; if (y1 <= y0) continue;
            hw_fill(p, BIG_W, BIG_H, x, y0, 32, y1 - y0, rgb565(m[0], m[1], m[2])); stats.fills++;
            // the cross of the frame, a curtain to one side, and in some windows somebody
            const uint16_t bar = night ? rgb565(32, 28, 48) : rgb565(236, 226, 214), cloth = rgb565(m[0] * 5 / 8, m[1] / 2, m[2] * 5 / 8); const uint32_t who = hash((uint32_t)(f * 16 + s));
            for (int y = y0; y < y1; y++) {
                uint16_t* r = p + y * BIG_W + x; const int d = y - top;
                if (who & 1) { const int n = 4 + (d * d >> 9); for (int i = 0; i < n; i++) r[i] = cloth; }
                if (who & 2) { const int n = 4 + (d * d >> 9); for (int i = 32 - n; i < 32; i++) r[i] = cloth; }
                if ((who >> 2 & 7) == 3 && d > 22) { const float bob = k * 3; const float h = (float)d - 32 + bob, b = (float)d - 62; const int n = h * h < 49 ? (int)sqrtf(49 - h * h) : d > 40 - (int)bob ? (int)minf(10, 3 + (22 + b) * .8f) : 0; for (int i = 17 - n; i < 17 + n; i++) if (i >= 0 && i < 32) r[i] = rgb565(m[0] / 5, m[1] / 5, m[2] / 4); }
                r[15] = r[16] = bar; if (d == 24 || d == 25) for (int i = 0; i < 32; i++) r[i] = bar;
            }
            // light on the snow of the sill
            const int sy = top + 65; if (night && sy >= 0 && sy + 3 < BIG_H) for (int y = 0; y < 3; y++) { uint16_t* r = p + (sy + y) * BIG_W + x - 4; for (int i = 0; i < 40; i++) r[i] = mix565(r[i], rgb565(m[0], m[1], m[2]), (uint32_t)(22 * light)); }
        }
    }
}
static int smooth_cam(float bar) {      // the eye's way down, rows of the world
    static const float way[][2] = {{0, 0}, {1.6f, 0}, {8, 1010}, {10, 1130}, {15.2f, 1800}, {16.6f, 2400}, {60, 2400}};
    int i = 0; while (bar >= way[i + 1][0]) i++;
    const int j0 = i ? i - 1 : 0, j3 = i + 2 < 7 ? i + 2 : 6; const float h = way[i + 1][0] - way[i][0], u = (bar - way[i][0]) / h;
    #define SLOPE(a, b) ((way[b][1] - way[a][1]) / maxf(way[b][0] - way[a][0], .01f))
    float s0 = i == 0 || i >= 5 ? 0 : SLOPE(j0, i + 1), s1 = i + 1 >= 5 || i == 0 ? 0 : SLOPE(i, j3); const float d = SLOPE(i, i + 1); s0 = minf(s0, 3 * d); s1 = minf(s1, 3 * d);
    const float u2 = u * u, u3 = u2 * u; return (int)(way[i][1] * (2 * u3 - 3 * u2 + 1) + way[i + 1][1] * (3 * u2 - 2 * u3) + h * (s0 * (u3 - 2 * u2 + u) + s1 * (u3 - u2)) + .5f);
}
static void behind(uint16_t* p, const uint16_t* world, int cam) { const int64_t a = plat_us(); hw_copy(p, world + (size_t)cam * BIG_W, BIG_W * BIG_H * 2); hw_wait(); stats.copy = (uint32_t)(plat_us() - a); }

static void night(uint16_t* p, float t, float bar, frame_t* f) {
    const int cam = smooth_cam(bar); f->w = BIG_W; f->h = BIG_H;
    behind(p, world_night, cam); int64_t a = plat_us();
    if (bar >= 7) windows(p, cam, t, true);
    blinds(p, BIG_W, BIG_H, smooth(19.72f, 19.98f, bar), SLAT, SLAT_EDGE); stats.fill = (uint32_t)(plat_us() - a);
    if (bar > 19.9f) return;
    if (cam < 760) stars(p, t, cam);
    if (cam > 2280) {       // in the cellar: the clock goes with the ticking band, the lamp with the kick
        const float top = 5 * BIG_H - (float)cam, beat = bar * 4, whole = floorf(beat), snap = whole + smooth(0, .12f, beat - whole), s = snap / 60 * 2 * PI * 5, m = (3 * 60 + 12 + bar) / 60 * 2 * PI, h = m / 12; const uint16_t ink = rgb565(50, 36, 40);
        line(p, 410, 206 + top, 410 + 11 * sinf(h), 206 + top - 11 * cosf(h), 1.6f, ink); line(p, 410, 206 + top, 410 + 18 * sinf(m), 206 + top - 18 * cosf(m), 1.1f, ink); line(p, 410, 206 + top, 410 + 20 * sinf(s), 206 + top - 20 * cosf(s), .5f, rgb565(200, 60, 50));
        const float k = hit(V_BELL, t, .25f); const int gx = 606, gy = 316 + (int)top;       // the music box shines when it plays
        for (int y = -26; y < 14; y++) for (int x = -54; x < 54; x++) { const float d = (float)(x * x) / 2900 + (float)(y * y) / 500; if (d < 1) dot(p, gx + x, gy + y, rgb565(255, 220, 130), (int)(20 * k * (1 - d))); }
        for (int i = 0; i < 3; i++) { const float z = bar * .5f + (float)i / 3, u = z - floorf(z); const int size = 12 + (int)(u * 14); for (int b = 0; b < 2; b++) { const float zx = 170 + u * 40 + 8 * sinf(u * 9 + (float)i) + (float)b * 12, zy = (b ? 318 : 222) + top - u * 42; const float w = (float)size * .32f; const uint16_t c = mix565(rgb565(60, 44, 44), rgb565(190, 200, 240), (uint32_t)(32 * sinf(u * PI))); line(p, zx, zy, zx + w, zy, .7f, c); line(p, zx + w, zy, zx, zy + w * 1.2f, .7f, c); line(p, zx, zy + w * 1.2f, zx + w, zy + w * 1.2f, .7f, c); } }
        for (int i = 0; i < 24; i++) { const float u = bar * .7f + (float)i / 24, v = u - floorf(u); dot(p, 508 + (int)(3.5f * sinf(v * 8 + t)), 320 + (int)top - (int)(v * 30), 0xffff, (int)(9 * (1 - v))); }     // the mug steams
    }
    if (cam < 2380) snow(p, t, (float)cam, smooth(2, 5, bar) * (cam > 1900 ? smooth(2380, 1900, (float)cam) : 1));
    say(f, bar, .6f, 3.3f, "NIGHT SHIFT", 400, 190, 60, ALIGN_MID, 80, 0xfff0d0);
    say(f, bar, 1.2f, 3.3f, "A DEMO FOR THREE CORES", 400, 290, 18, ALIGN_MID, 110, 0xa8b8f0);
    say(f, bar, 4.0f, 6.0f, "THE CITY GOES TO SLEEP", 60, 64, 22, ALIGN_LEFT, 80, 0xd8e0ff);
    say(f, bar, 6.2f, 7.9f, "SOMEBODY STAYS UP", 60, 64, 22, ALIGN_LEFT, 80, 0xffd890);
    say(f, bar, 16.7f, 18.1f, "TWO LARGE CORES LIE DOWN", 400, 40, 22, ALIGN_MID, 70, 0xd8e0ff | WORD_PLAIN);
    say(f, bar, 18.2f, 19.6f, "THE SMALL ONE KEEPS THE TUNE", 400, 40, 22, ALIGN_MID, 70, 0xffd890 | WORD_PLAIN);
}
static void morning(uint16_t* p, float t, float bar, frame_t* f) {      // the same way up, into the day
    const float u = clampf((bar - BAR_MORNING) / 7.2f, 0, 1), e = u * u * (3 - 2 * u); const int cam = (int)mixf(1920, 640, e); f->w = BIG_W; f->h = BIG_H;
    behind(p, world_dawn, cam); int64_t a = plat_us();
    windows(p, cam, t, false); blinds(p, BIG_W, BIG_H, smooth(BAR_MORNING + .3f, BAR_MORNING, bar), SLAT, SLAT_EDGE); stats.fill = (uint32_t)(plat_us() - a);
    if (bar > BAR_MORNING + .02f) for (int i = 0; i < 9; i++) {      // birds
        const float z = t * .55f + (float)i * 1.7f, x = 900 - fmodf((bar - 47.5f) * 105 + 1200 - (float)i * 26 * ((i & 1) ? 1 : -1), 1300), y = 210 + (float)i * 9 + 16 * sinf(z) + (1000 - (float)cam) * .55f, w = 6 * sinf(t * 9 + (float)i); if (bar < 47.5f || x < -20 || x > 820 || y < 10 || y > 470) continue;
        line(p, x, y, x - 9, y - w, 1, rgb565(80, 56, 92)); line(p, x, y, x + 9, y - w, 1, rgb565(80, 56, 92));
    }
    const uint32_t ink = 0x4a2648 | WORD_PLAIN;
    say(f, bar, 45, 47, "MORNING", 400, 30, 40, ALIGN_MID, 120, ink);
    say(f, bar, 48.2f, 50.2f, "PLAYED BY THE LP CORE, 40 MHZ", 400, 60, 22, ALIGN_MID, 70, ink);
    say(f, bar, 50.4f, 52.2f, "DRAWN WHILE IT PLAYED", 400, 60, 22, ALIGN_MID, 70, ink);
    say(f, bar, 52.5f, 55.4f, "NIGHT SHIFT", 400, 110, 60, ALIGN_MID, 80, ink);
    say(f, bar, 53.2f, 55.4f, "ANNE JAN BROUWER AND CLAUDE", 400, 206, 20, ALIGN_MID, 80, ink);
    say(f, bar, 53.8f, 55.4f, "SLEEP WELL, LARGE ONES", 400, 246, 16, ALIGN_MID, 80, ink);
    if (bar > 55) hw_fade(p, BIG_W, BIG_H, (int)(255 * smooth(55.1f, 55.95f, bar)));
}
static void lights(frame_t* f, float t, float bar) {
    static const uint8_t v[6] = {V_KICK, V_BASS, V_CHORD, V_ARP, V_BELL, V_SNARE};
    for (int i = 0; i < 6; i++) { const float k = hit(v[i], t, v[i] == V_CHORD ? .9f : .16f) * (v[i] == V_CHORD ? .35f : 1); for (int c = 0; c < 3; c++) f->led[i][c] = (uint8_t)(minf(k, 1) * (float)lamp[v[i]][c] * .3f); }
    f->keys = (uint8_t)(bar < 8 ? 8 : 10 + 24 * hit(V_KICK, t, .2f));
}
void demo_frame(uint16_t* p, float t, frame_t* f) {
    const int64_t a = plat_us(); memset(&stats, 0, offsetof(stats_t, jpeg)); stats.fills = 0; f->nwords = 0; const float bar = t / BAR;
    if (bar < BAR_BOX) night(p, t, bar, f);
    else if (bar < BAR_FALL) { f->w = W; f->h = H; box_draw(p, t, bar, f); if (bar < BAR_BOX + .3f || bar > BAR_FALL - .3f) blinds(p, W, H, bar < BAR_FALL - 1 ? smooth(BAR_BOX + .3f, BAR_BOX, bar) : smooth(BAR_FALL - .28f, BAR_FALL - .02f, bar), SLAT, SLAT_EDGE);
        say(f, bar, 21, 23, "EVERY PIN IS A NOTE", 400, 26, 22, ALIGN_MID, 70, 0x2a1404 | WORD_PLAIN); say(f, bar, 23.6f, 26, "THE SMALL CORE PLAYS THEM ALL", 400, 26, 22, ALIGN_MID, 70, 0x2a1404 | WORD_PLAIN); }
    else if (bar < BAR_SHEEP) { f->w = W; f->h = H; fall_draw(p, t, bar, f); if (bar < BAR_FALL + .3f) blinds(p, W, H, smooth(BAR_FALL + .3f, BAR_FALL, bar), SLAT, SLAT_EDGE);
        say(f, bar, 29, 31, "MEANWHILE THE LARGE ONES DREAM", 400, 30, 22, ALIGN_MID, 80, 0xffffff); }
    else if (bar < BAR_MORNING) { f->w = W; f->h = H; sheep_draw(p, t, bar, f); if (bar > BAR_MORNING - .3f) blinds(p, W, H, smooth(BAR_MORNING - .28f, BAR_MORNING - .02f, bar), SLAT, SLAT_EDGE); }
    else morning(p, t, bar, f);
    lights(f, t, bar); stats.all = (uint32_t)(plat_us() - a);
}
