// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// What the two large cores dream. First a fall down a tunnel of quilts: the cloth comes out of the JPEG
// decoder while one falls, a new piece for each 256 rows, into the slot that one has left behind. Then the
// sheep: one over the fence on every half bar, over fields of the same cloth. Both cores draw, 400x240.
#include "scenes.h"
#define SLOTS 8
#define DEEP 34000.0f
#define TW (W * 2)
#define TH (H * 2)
static uint32_t* tube;              // for each pixel: bits 0-7 round the tube, 8-19 how deep, 20-25 its light
static uint16_t* cloth[SLOTS]; static int cloth_at[SLOTS];      // which piece of the tunnel a slot holds
static uint16_t* sky;
#define SW 112
#define SH 84
static uint16_t* wool[2]; static uint8_t* wool_a[2];
static float circle(float x, float y, float cx, float cy, float r) { return hypotf(x - cx, y - cy) - r; }
static void shear(int k) {          // a sheep, from circles; k: which way its legs go
    static const float puff[][3] = {{30, 40, 15}, {40, 28, 15}, {54, 24, 16}, {68, 28, 15}, {77, 39, 14}, {70, 50, 14}, {55, 54, 15}, {39, 51, 14}, {54, 39, 22}, {24, 44, 7}};
    for (int y = 0; y < SH; y++) for (int x = 0; x < SW; x++) {
        float r = 0, g = 0, b = 0, a = 0;
        for (int s = 0; s < 9; s++) {
            const float px = (float)x + ((float)(s % 3) + .5f) / 3, py = (float)y + ((float)(s / 3) + .5f) / 3; float c[3] = {0}; bool in = false;
            for (int i = 0; i < 4 && !in; i++) { const float hx = (float[]){34, 42, 66, 74}[i], sw = (k ? 1 : -1) * ((i & 1) ? 13.0f : -13.0f) + (i > 1 ? (k ? 5 : -5) : 0), u = (py - 52) / 26; if (u > 0 && u < 1 && fabsf(px - (hx + sw * u)) < 3) { in = true; const float d = u > .82f ? .5f : 1; c[0] = .24f * d; c[1] = .19f * d; c[2] = .26f * d; } }
            for (int i = 0; i < 10; i++) if (circle(px, py, puff[i][0], puff[i][1], puff[i][2]) < 0) { in = true; const float l = clampf(1.12f - (py - 14) / 95 - .10f * (circle(px, py, puff[i][0], puff[i][1], puff[i][2]) > -2.2f), 0, 1); c[0] = l; c[1] = l * .96f; c[2] = l * .95f + .03f; }
            const float hx = px - 90, hy = py - 34, rx = hx * .9f + hy * .43f, ry = -hx * .43f + hy * .9f;
            if (rx * rx / 150 + ry * ry / 74 < 1) { in = true; c[0] = .27f; c[1] = .21f; c[2] = .30f; }
            if (hypotf((px - 79) * .55f - (py - 28) * .2f, py - 28 - (px - 79) * .1f) < 4.4f && px < 84) { in = true; c[0] = .20f; c[1] = .15f; c[2] = .24f; }
            if (circle(px, py, 84, 22, 7) < 0) { in = true; c[0] = 1; c[1] = .97f; c[2] = .97f; }
            if (circle(px, py, 93, 31, 2.2f) < 0) { in = true; c[0] = c[1] = c[2] = 1; } if (circle(px, py, 93.8f, 31.2f, 1.1f) < 0) c[0] = c[1] = c[2] = .05f;
            if (in) { a++; r += c[0]; g += c[1]; b += c[2]; }
        }
        wool_a[k][y * SW + x] = (uint8_t)(a * 32 / 9); wool[k][y * SW + x] = a > 0 ? rgb565((int)(r / a * 255), (int)(g / a * 255), (int)(b / a * 255)) : 0;
    }
}
bool dream_init(void) {
    tube = plat_big(TW * TH * 4); sky = plat_big(W * H * 2); if (!tube || !sky || !hw_jpeg_fine(PIC_DREAM, sky, W, H)) return false;
    for (int i = 0; i < SLOTS; i++) { if (!(cloth[i] = plat_big(256 * 256 * 2)) || !hw_jpeg(PIC_QUILT0 + (i & 3), cloth[i], 256, 256)) return false; cloth_at[i] = i; }
    for (int y = 0; y < TH; y++) for (int x = 0; x < TW; x++) {
        const float dx = (float)(x - W) + .5f, dy = (float)(y - H) + .5f, r = sqrtf(dx * dx + dy * dy); const uint32_t u = (uint32_t)((atan2f(dy, dx) / (2 * PI) + 1) * 768) & 255, v = (uint32_t)minf(DEEP / r, 4095);
        tube[y * TW + x] = u | v << 8 | (uint32_t)(clampf(powf(r / 150, .8f) - .06f, 0, 1) * 25) << 20;
    }
    for (int k = 0; k < 2; k++) { wool[k] = plat_big(SW * SH * 2); wool_a[k] = plat_big(SW * SH); if (!wool[k] || !wool_a[k]) return false; shear(k); }
    return true;
}
static void sheep(uint16_t* p, float cx, float cy, float size, int k, int light) {      // cx, cy: its middle
    const int w = (int)(SW * size), h = (int)(SH * size), x0 = (int)(cx - (float)w / 2), y0 = (int)(cy - (float)h / 2), st = (int)(65536 / size);
    for (int y = y0 < 0 ? -y0 : 0; y < h && y0 + y < H; y++) {
        const int sy = y * st >> 16; if (sy >= SH) break;
        const uint16_t* c = wool[k] + sy * SW; const uint8_t* a = wool_a[k] + sy * SW; uint16_t* o = p + (y0 + y) * W + x0;
        for (int x = x0 < 0 ? -x0 : 0; x < w && x0 + x < W; x++) { const int sx = x * st >> 16; if (sx < SW && a[sx]) o[x] = mix565(o[x], light < 32 ? dark565(c[sx], (uint32_t)light) : c[sx], a[sx]); }
    }
}
// ---- the fall ----
static uint16_t* out; static int scroll, twist, eye_x, eye_y; static uint8_t ring[128];
static HOT void tunnel(int core) {
    for (int y = core * H / 2; y < (core + 1) * H / 2; y++) {
        const uint32_t* q = tube + (y + eye_y) * TW + eye_x; uint16_t* o = out + y * W; const uint32_t tw = (uint32_t)twist, sc = (uint32_t)scroll;
        for (int x = 0; x < W; x++) {
            const uint32_t e = q[x], deep = e >> 8 & 4095, v = deep + sc, u = (e + tw) & 255; uint32_t k = (e >> 20) + ring[deep >> 3 & 127]; if (k > 32) k = 32;
            o[x] = (uint16_t)(dark565(cloth[v >> 8 & (SLOTS - 1)][(v & 255) << 8 | u], k) + ((32 - k) >> 2) + (((32 - k) >> 3) << 11));      // far away it is not black but a dark violet
        }
    }
}
void fall_draw(uint16_t* p, float t, float bar, frame_t* f) {
    (void)f; const float in = t - BAR_FALL * BAR; const int64_t a = plat_us();
    scroll = (int)(in * 190 + 30 * sinf(in * .9f)) & 0xffffff; twist = (int)(in * 22 + 40 * sinf(in * .45f)); eye_x = W / 2 + (int)(70 * sinf(in * .7f) * smooth(0, 3, in)); eye_y = H / 2 + (int)(44 * sinf(in * .53f + 1) * smooth(0, 3, in));
    // the cloth that will come: piece n lies in slot n & 7; what lies behind the eye makes room for what is far ahead
    for (int i = 0; i < SLOTS; i++) { int n = scroll >> 8; n += (i - n) & (SLOTS - 1); if (cloth_at[i] != n) { const int64_t j = plat_us(); hw_jpeg(PIC_QUILT0 + (n + n / 4) % 4, cloth[i], 256, 256); cloth_at[i] = n; stats.jpeg = (uint32_t)(plat_us() - j); break; } }
    const float r = since(V_BELL, t), at = 20 + r * 120; for (int i = 0; i < 128; i++) { const float d = ((float)i - (90 - at)) / 7; ring[i] = r < 2 ? (uint8_t)(14 * expf(-d * d) * expf(-r / .7f)) : 0; }      // a note is a ring of light that comes up
    out = p; plat_both(tunnel);
    for (int i = 5; i >= 0; i--) {      // sheep fall too
        const float z = in * .16f + (float)i * .37f, u = z - floorf(z); if (z < 1.0f && bar < 29) continue;
        const float size = .06f + 1.0f * u * u * u, an = (float)i * 2.4f + in * .3f, d = 20 + 190 * u * u; sheep(p, (float)(W - eye_x) + d * cosf(an), (float)(H - eye_y) + d * .7f * sinf(an), size, (int)(in * 3 + (float)i) & 1, (int)(32 * smooth(0, .4f, u)));
    }
    stats.draw = (uint32_t)(plat_us() - a);
}
// ---- the sheep ----
static float field;
#define EDGE 128
static HOT void fields(int core) {
    for (int y = EDGE + core; y < H; y += 2) {
        const float d = (float)(y - EDGE) + .5f, z = 5200 / (d + 7); int half = (int)sqrtf(d * 2900); if (half > W / 2) half = W / 2;
        const int32_t du = (int32_t)(z * 256 / 92); int32_t u = -half * du + (512 << 8) * 256; const int v = (int)(z * 2.6f + field), k = (int)clampf(34 - z * .040f, 3, 32); const uint32_t kk = (uint32_t)k; const uint16_t haze = rgb565(236, 160, 168); uint16_t* o = out + y * W;
        for (int x = W / 2 - half; x < W / 2 + half; x++, u += du) { const uint32_t ui = (uint32_t)(u >> 8); o[x] = mix565(haze, cloth[(ui >> 8 ^ (uint32_t)v >> 8) & 3][((uint32_t)v & 255) << 8 | (ui & 255)], kk); }
    }
}
static void rect(uint16_t* p, int x, int y, int w, int h, uint16_t c) { for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) p[j * W + i] = c; }
void sheep_draw(uint16_t* p, float t, float bar, frame_t* f) {
    static const char* number[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16"};
    const int64_t a = plat_us(); hw_copy(p, sky, W * H * 2); hw_wait(); stats.copy = (uint32_t)(plat_us() - a); const int64_t b = plat_us();
    out = p; field = (t - BAR_SHEEP * BAR) * 26; plat_both(fields);
    const float half = BAR / 2, h = (t - BAR_SHEEP * BAR) / half;
    for (int i = 0; i < 7; i++) { const float x = fmodf((float)i * 83 + t * 5, 460) - 30, d = (x - 200) * (x - 200) / 2900; sheep(p, x, 128 + d + 10 + (float)(i % 3) * 5, .20f + .03f * (float)(i % 3), 0, 28); }
    const uint16_t wood = rgb565(150, 92, 74), dark = rgb565(98, 56, 62), top = rgb565(236, 180, 150);
    const int hy = 168; for (int k = 0; k < 2; k++) { rect(p, 172, hy + k * 18, 56, 7, wood); rect(p, 172, hy + k * 18, 56, 2, top); rect(p, 172, hy + 6 + k * 18, 56, 1, dark); }
    for (int k = 0; k < 2; k++) { rect(p, 176 + k * 40, hy - 10, 8, 54, wood); rect(p, 176 + k * 40, hy - 10, 2, 54, top); rect(p, 183 + k * 40, hy - 10, 1, 54, dark); }
    for (int n = (int)floorf(h) - 2; n <= (int)floorf(h) + 3; n++) {
        if (n < 0 || n > 15) continue;
        const float u = h - (float)n, x = 200 + u * 144, j = u > -.46f && u < .46f ? 1 - u * u / .2116f : 0, y = 184 - 76 * j, trot = j > 0 ? 0 : 3 * fabsf(sinf(u * 14));
        const float s = 1 - .3f * j; for (int k = 0; k < 6; k++) { const int w = (int)(38 * s * sqrtf(1 - (float)((k - 3) * (k - 3)) / 12)); for (int i = -w; i < w; i++) { const int X = (int)x + i; if (X >= 0 && X < W) { uint16_t* q = p + (216 + k) * W + X; *q = dark565(*q, 20); } } }      // its shadow
        sheep(p, x, y - trot, 1, j > 0 ? 1 : (int)floorf(u * 7) & 1, 32);
    }
    const int n = (int)floorf(h + .12f); if (n >= 0 && n < 16) add_word(f, number[n], 60, 40, 64, (int)(255 * smooth(.95f, .7f, h + .12f - (float)n)), ALIGN_LEFT, 255, 0, 0xfff0d8);
    (void)bar; stats.draw = (uint32_t)(plat_us() - b);
}
