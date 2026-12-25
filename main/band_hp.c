// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
#include "band_hp.h"
#include <math.h>
#include <string.h>
#include "../src/rate2.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "tpk_audio.h"
#include "ulp_band.h"
#include "ulp_lp_core.h"

static const char TAG[] = "band";
extern const uint8_t bin_a[] asm("_binary_ulp_band_bin_start"), bin_b[] asm("_binary_ulp_band_bin_end");
#define LP ((band_t*)&ulp_band)             // in the LP RAM. The HP cores reach it without a cache: nothing to write back
static volatile bool playing; static bool sound, runs; static volatile uint32_t taken, gaps; static volatile int64_t taken_us;
static uint32_t first, seen, lost; static int64_t began_us; static float began_t;
#define EDGE (RATE2_BEFORE + RATE2_AFTER)

// The codec's task asks for frames at 44100 Hz. The LP core made them at 22050: take half as many from its ring
// and put a new sample between each two (src/rate2.c). This and the I2S driver are all that the HP cores do for the sound.
static void IRAM_ATTR fill(int16_t* out, int frames) {
    static int16_t in[(EDGE + 512) * 2]; const uint32_t n = (uint32_t)frames / 2;
    if (!playing) { memset(out, 0, (size_t)frames * 4); memset(in, 0, EDGE * 4); return; }
    const uint32_t rd = LP->rd; taken_us = esp_timer_get_time();
    if (LP->wr - rd < n) { memset(out, 0, (size_t)frames * 4); gaps++; return; }
    const uint32_t* from = (const uint32_t*)LP->ring; uint32_t* to = (uint32_t*)in + EDGE;
    for (uint32_t i = 0; i < n; i++) to[i] = from[(rd + i) % RING];
    __asm__ volatile("fence" ::: "memory"); LP->rd = rd + n; taken = rd + n;
    rate2(in + RATE2_BEFORE * 2, out, (int)n); memmove(in, in + n * 2, EDGE * 4);
}
static bool ask(uint32_t what, uint32_t bar) {
    LP->ask_bar = bar; __asm__ volatile("fence" ::: "memory"); LP->ask = what;
    for (int i = 0; i < 50 && LP->ask != ASK_NOTHING; i++) vTaskDelay(1);
    return LP->ask == ASK_NOTHING;
}
static bool load(void) {        // the LP core with its program, from its reset
    int16_t* echo = LP->echo; ulp_lp_core_cfg_t c = {.wakeup_source = ULP_LP_CORE_WAKEUP_SOURCE_HP_CPU, .skip_lp_rom_boot = true};
    esp_err_t r = ulp_lp_core_load_binary(bin_a, (size_t)(bin_b - bin_a)); LP->echo = echo; if (r == ESP_OK) r = ulp_lp_core_run(&c);
    if (r != ESP_OK) { ESP_LOGE(TAG, "The LP core did not start: %s", esp_err_to_name(r)); return false; }
    for (int i = 0; i < 50 && LP->state != STATE_READY; i++) vTaskDelay(1);
    return LP->state == STATE_READY;
}
void band_left(void) {
    const uint32_t c = LP->hz_cycles, st = LP->state, b = LP->blocks; vTaskDelay(pdMS_TO_TICKS(20));
    ESP_LOGI(TAG, "From before this start: LP core state %u, %u blocks, its counter %s", (unsigned)st, (unsigned)b, LP->hz_cycles == c ? "stands still" : "RUNS");
}
bool band_init(void) {
    LP->echo = heap_caps_aligned_calloc(128, 1, ECHO * 4, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    runs = load(); ESP_LOGI(TAG, "LP core: a program of %u bytes, state %u, its echo at %p in the HP RAM", (unsigned)(bin_b - bin_a), (unsigned)LP->state, LP->echo);
    if (!runs) { ESP_LOGE(TAG, "The LP core does not answer"); return false; }
    sound = tpk_audio_start(fill) == ESP_OK; return sound;
}
void band_play(int bar) {
    playing = false; vTaskDelay(pdMS_TO_TICKS(40)); if (runs && LP->state == STATE_GONE) runs = load();      // it slept in, on the card
    began_t = (float)(bar * BAR_FRAMES) / RATE; lost = 0;
    if (runs) { seen = LP->events; if (!ask(ASK_PLAY, (uint32_t)bar)) { ESP_LOGE(TAG, "The LP core does not play"); runs = false; } }
    for (int i = 0; runs && i < 50 && LP->wr < RING / 2; i++) vTaskDelay(1);
    first = LP->first; taken = 0; taken_us = began_us = esp_timer_get_time(); gaps = 0; playing = runs && sound; band_time();
}
void band_quiet(void) { playing = false; vTaskDelay(pdMS_TO_TICKS(20)); if (runs && LP->state != STATE_GONE) ask(ASK_QUIET, 0); }
void band_stop(void) { playing = false; tpk_audio_stop(); if (runs) ask(ASK_QUIET, 0); ulp_lp_core_stop(); runs = false; }
bool band_sounds(void) { return playing; }
// The codec's task asks in steps and not evenly, so the clock runs on the badge's own and follows the sound's place slowly.
float band_time(void) {
    static float was, ref_t; static int64_t ref_us; const int64_t n = esp_timer_get_time();
    if (!playing) return began_t + (float)(n - began_us) / 1e6f;
    uint32_t p; int64_t u; do { p = taken; u = taken_us; } while (p != taken);
    float ago = (float)(n - u) / 1e6f; if (ago > .012f) ago = .012f;
    const float heard = (float)(first + p) / RATE - .035f + ago, even = ref_t + (float)(n - ref_us) / 1e6f, off = heard - even;
    ref_t = fabsf(off) > .05f ? heard : even + off * .05f; ref_us = n; if (ref_t > was || ref_t < was - 1) was = ref_t;
    return was;
}
void band_events(float until, void (*f)(const band_event_t*)) {
    if (!runs) return;
    const uint32_t all = LP->events; if (all - seen > EVENTS) { lost += all - seen - EVENTS; seen = all - EVENTS; }
    while (seen != all) { band_event_t e = LP->ev[seen % EVENTS]; if ((float)e.frame / RATE > until && (float)e.frame / RATE < until + 2) break; f(&e); seen++; }
}
void band_numbers(band_numbers_t* o) {
    static uint32_t blocks, busy, cyc; static int64_t us; const uint32_t b = LP->blocks, y = LP->busy, c = LP->hz_cycles; const int64_t n = esp_timer_get_time();
    memset(o, 0, sizeof *o); o->gaps = gaps; o->blocks = b - blocks; o->mhz = (float)(c - cyc) / (float)(n - us); const float each = 40e6f * BLOCK / RATE;
    o->load = o->blocks ? (float)(y - busy) / (float)o->blocks / each : 0; o->worst = (float)LP->worst / each; LP->worst = 0; o->lead_ms = (float)(LP->wr - LP->rd) * 1e3f / RATE; o->state = LP->state; o->events = LP->events; o->lost = lost;
    blocks = b; busy = y; cyc = c; us = n;
}
