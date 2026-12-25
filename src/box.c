// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Inside the music box: the cylinder turns, its pins are the score that is still to come, and each pin
// reaches the comb when the LP core plays its note. The brass is a JPEG; the rows of the picture are rows
// of the cylinder, so a row costs one lookup of its angle.
#include "scenes.h"
#define R 122.0f
#define MID 112.0f
#define TURN 1.25f                  // seconds for a radian
#define HIT .30f                    // the angle at which a pin meets the comb
#define TEETH 46
#define TIP 150
static uint16_t* brass;
static struct { float angle; } row_[H];
static struct { float t; } now;
bool box_init(void) {
    brass = plat_big(256 * 256 * 2); if (!brass || !hw_jpeg(PIC_BRASS, brass, 256, 256)) return false;
    for (int y = 0; y < H; y++) row_[y].angle = asinf(clampf(((float)y - MID) / R, -1, 1));
    return true;
}
static uint16_t* out;
static HOT void rows(int core) {
    for (int y = core * H / 2; y < (core + 1) * H / 2; y++) {
        const float a = row_[y].angle, s = cosf(a + .55f), shine = maxf(0, cosf(a + .72f)), sh = shine * shine * shine * shine; const float light = clampf(.10f + .82f * maxf(s, 0), 0, 1);
        const int turn = (int)((now.t / TURN + 40 - a) * R * 1.0f), k = (int)(light * 32); const uint32_t w = (uint32_t)(sh * sh * sh * 15); const uint16_t *b = brass + (turn & 255) * 256; uint16_t* o = out + y * W;
        for (int x = 0; x < W; x++) { const uint16_t c = dark565(b[x & 255], (uint32_t)k); o[x] = w ? mix565(c, 0xffdc, w) : c; }
    }
}
static void disc(uint16_t* p, float cx, float cy, float rx, float ry, uint16_t c, int k) {
    const int y0 = (int)maxf(cy - ry, 0), y1 = (int)minf(cy + ry + 1, H);
    for (int y = y0; y < y1; y++) {
        const float d = ((float)y - cy) / ry, q = 1 - d * d; if (q <= 0) continue;
        const float w = rx * sqrtf(q); const int x0 = (int)maxf(cx - w + .5f, 0), x1 = (int)minf(cx + w + .5f, W); for (int x = x0; x < x1; x++) p[y * W + x] = mix565(p[y * W + x], c, (uint32_t)k);
    }
}
static int lane(const pin_t* q) {
    switch (q->voice) {
        case V_KICK: return 30; case V_SNARE: return 46; case V_HAT: return 374;
        case V_BASS: return 62 + (q->note - 35) * 7 / 2; case V_ARP: return 150 + (q->note - 64) * 6; default: return 238 + (q->note - 67) * 8;
    }
}
static const uint8_t metal[VOICES][3] = {[V_KICK] = {255, 150, 90}, [V_SNARE] = {255, 236, 200}, [V_HAT] = {180, 220, 255}, [V_BASS] = {255, 130, 110}, [V_ARP] = {170, 245, 200}, [V_BELL] = {255, 240, 180}};
void box_draw(uint16_t* p, float t, float bar, frame_t* f) {
    (void)f; now.t = t; out = p; const int64_t a0 = plat_us(); plat_both(rows);
    static float plucked[TEETH]; static uint8_t by[TEETH]; for (int i = 0; i < TEETH; i++) plucked[i] = 9;
    const int b0 = (int)bar;
    for (int b = b0 - 1; b <= b0 + 1; b++) for (int s = 0; s < 16; s++) {
        pin_t pins[8]; const float ts = step_time(b, s), dt = ts - t, a = HIT - dt / TURN; if (a < -1.5f || a > 1.5f || b < BAR_BOX - 1) continue;
        const int n = pins_at(b, s, pins); const float c = cosf(a), y = MID + (R + 3) * sinf(a), light = clampf(.35f + .8f * cosf(a + .55f), 0, 1);
        for (int i = 0; i < n; i++) {
            const int x = lane(&pins[i]), k = (x - 16) / 8; const float r = pins[i].voice <= V_SNARE ? 6 : 4.6f, ry = maxf(r * c, 1.2f); const uint8_t* m = metal[pins[i].voice];
            if (dt <= 0 && k >= 0 && k < TEETH && -dt < plucked[k]) { plucked[k] = -dt; by[k] = pins[i].voice; }
            disc(p, (float)x + 2.5f, y + 4 * c + 2, r + .5f, ry + .5f, 0, 17);
            disc(p, (float)x, y, r, ry, rgb565((int)(m[0] * light * .72f), (int)(m[1] * light * .72f), (int)(m[2] * light * .72f)), 32); disc(p, (float)x - .8f, y - 1.2f * c, r * .55f, ry * .55f, rgb565((int)(m[0] * light), (int)(m[1] * light), (int)(m[2] * light)), 32);
        }
    }
    for (int i = 0; i < TEETH; i++) {       // the comb: a tooth for every lane, the longer the lower
        const float age = plucked[i], k = age < 3 ? expf(-age / .22f) : 0; const int x0 = 13 + i * 8, bend = (int)(3.6f * k * sinf(age * 75)), tip = TIP - (int)(4 * k); const uint8_t* m = metal[by[i]];
        for (int y = tip; y < 216; y++) {
            const float u = (float)(y - tip) / (float)(216 - tip); const int dx = (int)((float)bend * (1 - u) * (1 - u)), v = 96 + (int)(84 * u), l = (int)(v + 60 * k); const float g = k * (1 - u);
            const uint16_t c = rgb565((int)mixf((float)l, m[0], g), (int)mixf((float)l + 6, m[1], g), (int)mixf((float)(l + 18 > 255 ? 255 : l + 18), m[2], g)), e = dark565(c, 18), h = mix565(c, 0xffff, 10);
            uint16_t* q = p + y * W + x0 + dx; q[-1] = dark565(q[-1], 14); q[0] = h; q[1] = q[2] = q[3] = q[4] = c; q[5] = e; q[6] = dark565(q[6], 16);
        }
        if (k > .1f) disc(p, (float)x0 + 3, (float)tip, 15, 15, rgb565(m[0], m[1], m[2]), (int)(13 * k));
    }
    stats.draw = (uint32_t)(plat_us() - a0);
    hw_fill(p, W, H, 0, 216, W, 24, rgb565(120, 126, 146)); hw_fill(p, W, H, 0, 216, W, 2, rgb565(206, 212, 228)); hw_fill(p, W, H, 0, 236, W, 4, rgb565(54, 56, 74)); stats.fills += 3;
    for (int i = 0; i < 5; i++) { const float x = 40 + (float)i * 80; disc(p, x, 227, 6, 6, rgb565(70, 72, 92), 32); disc(p, x - .5f, 226.5f, 5, 5, rgb565(176, 182, 202), 32); for (int d = -3; d <= 3; d++) { p[(227 + d * (i & 1 ? 1 : -1)) * W + (int)x + d] = rgb565(60, 60, 80); } }
}
