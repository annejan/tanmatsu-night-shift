// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Night Shift on the badge. The LP core makes the music (lp/, band_hp.c); its place in the song is the film's
// clock. The film's task (core 0) makes a picture, with a second task on core 1 for the scenes that are drawn
// pixel by pixel; the port kit's task (core 1) turns it onto the panel with the PPA, puts the words over it
// (ppa_words.c) and flips at the refresh. A picture shows for two refreshes: 30 a second.
// F1 plays the film again, S takes a screenshot (a JPEG on the card), the volume keys work, Esc leaves.
//
// /sd/thirdcore/autorun.txt makes one run with nobody at the badge: "FROMBAR TOBAR VOLUME WHAT TIMES".
// WHAT is "-" or some of these with a + between: "bench" (hw_bench() first), "shot" (the panel's picture at the
// TIMES, up to 12 bars as "2,9.5,21", and the card's, as shot-*.jpg), "twice" (the whole film after the part, as F1 does),
// "crash" (a fault after the part: does the LP core stop by itself?), "fast" (a picture at every refresh).
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "../src/demo.h"
#include "band_hp.h"
#include "bsp/device.h"
#include "bsp/display.h"
#include "bsp/input.h"
#include "bsp/led.h"
#include "bsp/storage.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hw.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "ppa_words.h"
#include "tpk_audio.h"
#include "tpk_crashlog.h"
#include "tpk_display.h"
#include "tpk_panel_refresh.h"
#include "tpk_sdlog.h"

static const char TAG[] = "nightshift";
#define DATA_DIR "/sd/thirdcore"
INLINE int64_t now_us(void) { return esp_timer_get_time(); }

// ---- what the drawing code needs ----
void* plat_big(size_t n) {
    void* p = heap_caps_aligned_calloc(128, 1, (n + 127) & ~(size_t)127, MALLOC_CAP_SPIRAM);
    if (!p) ESP_LOGE(TAG, "%u bytes did not fit in PSRAM: %u free", (unsigned)n, (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    return p;
}
void* plat_fast(size_t n) { void* p = heap_caps_aligned_calloc(128, 1, (n + 127) & ~(size_t)127, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT); return p ? p : plat_big(n); }
int64_t plat_us(void) { return esp_timer_get_time(); }
static TaskHandle_t helper, film; static void (*volatile job)(int);
static void helper_task(void* arg) { (void)arg; for (;;) { ulTaskNotifyTake(pdTRUE, portMAX_DELAY); job(1); xTaskNotifyGive(film); } }
void plat_both(void (*work)(int)) { job = work; xTaskNotifyGive(helper); work(0); ulTaskNotifyTake(pdTRUE, portMAX_DELAY); }

// ---- the six LEDs and the light behind the keys: from a task of their own, they hang on a slow bus ----
static uint8_t leds_rgb[6][3]; static volatile uint8_t leds_keys; static volatile int leds_run;     // 1: runs, 2: must stop, 0: gone
static void leds_task(void* arg) {
    (void)arg; uint8_t shown[18] = {1}, own = 0; const bool have_keys = bsp_input_get_backlight_brightness(&own) == ESP_OK; uint8_t keys_shown = own;
    bsp_led_set_mode(false);
    while (leds_run == 1) {
        const uint8_t k = leds_keys; uint8_t n[18]; memcpy(n, leds_rgb, 18);
        if (have_keys && k != keys_shown && bsp_input_set_backlight_brightness(k) == ESP_OK) keys_shown = k;
        if (memcmp(n, shown, 18)) { for (int i = 0; i < 6; i++) bsp_led_set_pixel_rgb((uint32_t)i, n[i * 3], n[i * 3 + 1], n[i * 3 + 2]); if (bsp_led_send() != ESP_OK) break; memcpy(shown, n, 18); }
        vTaskDelay(pdMS_TO_TICKS(30));
    }
    bsp_led_clear(); bsp_led_send(); bsp_led_set_mode(true); if (have_keys) bsp_input_set_backlight_brightness(own);
    leds_run = 0; vTaskDeleteWithCaps(NULL);
}
static void leave(void) {
    tpk_crashlog_progress(); ESP_LOGI(TAG, "Leaving");
    band_stop(); if (leds_run == 1) { leds_run = 2; for (int i = 0; i < 40 && leds_run; i++) vTaskDelay(pdMS_TO_TICKS(10)); }
    tpk_display_present_wait_ms(500); tpk_sdlog_flush(); tpk_sdlog_stop(); bsp_device_restart_to_launcher();
    for (;;) vTaskDelay(1000);
}

// ---- pictures to the panel, each for `every` refreshes: the way of First Light (tanmatsu-first-light main/main.c) ----
static uint16_t* pics[3]; static uint32_t every = 2;
static uint16_t* free_picture(const uint16_t* last) { for (;;) { for (int i = 0; i < 3; i++) if (pics[i] != last && !tpk_display_picture_busy(pics[i])) return pics[i]; vTaskDelay(1); } }
#define PANEL_WORK 9000                             // microseconds: the turn and the words of one picture
static SemaphoreHandle_t flipped;
static uint16_t* volatile shot_to; static volatile int shot_ask;      // the panel's task copies its framebuffer to shot_to when shot_ask is 1, and makes it 2
static volatile uint32_t slot_us, refresh_us = 16700, late; static volatile bool locked;
static void panel_hook(const uint16_t* picture, uint16_t* panel, size_t pw, size_t ph, int rotation, void* ctx) {
    ppa_words_draw(picture, panel, pw, ph, rotation, ctx);
    if (shot_ask == 1) { memcpy(shot_to, panel, pw * ph * 2); shot_ask = 2; }
    const uint32_t P = refresh_us, last = slot_us, due = last + every * P; uint32_t n = (uint32_t)now_us();
    if (!tpk_panel_refresh_available()) { while ((int32_t)((uint32_t)now_us() - due) < -10000 && locked) vTaskDelay(1); slot_us = (uint32_t)now_us(); locked = true; }
    else if (!locked || (int32_t)(n - due) > 200000) { tpk_panel_refresh_wait(40); slot_us = (uint32_t)now_us(); locked = true; }
    else if ((int32_t)(n - (due - 1500)) < 0) {
        while ((int32_t)((n = (uint32_t)now_us()) - (due - 1500)) < 0) if (!tpk_panel_refresh_wait(40)) break;
        const uint32_t d = n - last; if (d > every * P - 1500 && d < every * P + 1500) refresh_us = (uint32_t)((int32_t)P + ((int32_t)(d / every) - (int32_t)P) / 8);
        slot_us = n;
    } else { const uint32_t k = (n + 2000 - last) / P; if (k > every) late++; slot_us = last + k * P; }
    xSemaphoreGive(flipped);
}
static float ahead(void) {      // seconds from now until the picture that is made next shows. Right after show()
    const uint32_t P = refresh_us, last = slot_us, n = (uint32_t)now_us(); uint32_t e = n;
    if (!locked || (int32_t)(n - last) > 200000) return (float)(PANEL_WORK + (every + 1) * P + P / 2) / 1e6f;
    if ((int32_t)(e - (last + P)) < 0) e = last + P;
    e += PANEL_WORK; const uint32_t slot = (int32_t)(e - (last + every * P - 1500)) < 0 ? last + every * P : last + (e + 2000 - last) / P * P;
    return (float)(int32_t)(slot + (every + 1) * P - n) / 1e6f;
}
static bool offered, words_ok; static int64_t volume_us; static uint16_t* shot;
static void flip_wait(void) { if (offered) { xSemaphoreTake(flipped, pdMS_TO_TICKS(150)); offered = false; } }
static const char line40[] = "________________________________________";
static void show(uint16_t* p, frame_t* f) {
    static char bar[41]; const float age = (float)(now_us() - volume_us) / 1e6f;
    if (volume_us && age < 1.4f) { const int a = (int)(255 * (1 - smooth(1, 1.4f, age))), n = tpk_audio_get_volume() * 40 / 100, w = words_width(line40, 16, 0); memset(bar, '_', 40); bar[n] = 0; add_word(f, line40, 400 - w / 2, 8, 16, a / 3, ALIGN_LEFT, 255, 0, 0xffffff); if (n) add_word(f, bar, 400 - w / 2, 8, 16, a, ALIGN_LEFT, 255, 0, 0xffd890); }
    if (words_ok) ppa_words_set(p, f->words, f->nwords);
    xSemaphoreTake(flipped, 0); tpk_display_present_async_sized(p, (size_t)f->w, (size_t)f->h, (size_t)f->w); offered = true; memcpy(leds_rgb, f->led, 18); leds_keys = f->keys;
}

// ---- the keys ----
static bool again, back_key, shot_key;
static void keys(QueueHandle_t q) {
    bsp_input_event_t e;
    while (q && xQueueReceive(q, &e, 0) == pdTRUE) {
        if (e.type == INPUT_EVENT_TYPE_ACTION && e.args_action.type == BSP_INPUT_ACTION_TYPE_POWER_BUTTON && e.args_action.state) leave();
        if (e.type == INPUT_EVENT_TYPE_SCANCODE && e.args_scancode.scancode == BSP_INPUT_SCANCODE_S) shot_key = true;
        if (e.type != INPUT_EVENT_TYPE_NAVIGATION || !e.args_navigation.state) continue;
        switch (e.args_navigation.key) {
            case BSP_INPUT_NAVIGATION_KEY_ESC: back_key = true; break;
            case BSP_INPUT_NAVIGATION_KEY_F1: again = true; break;
            case BSP_INPUT_NAVIGATION_KEY_VOLUME_UP: tpk_audio_set_volume(tpk_audio_get_volume() + 5); volume_us = now_us(); break;
            case BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN: tpk_audio_set_volume(tpk_audio_get_volume() - 5); volume_us = now_us(); break;
            default: break;
        }
    }
    tpk_crashlog_progress();
}
static int launcher_volume(void) {      // the launcher's own setting; 75 when it was never set
    bool phones = false; nvs_handle_t h; uint8_t v = 75; bsp_input_read_action(BSP_INPUT_ACTION_TYPE_AUDIO_JACK, &phones);
    if (nvs_open("system", NVS_READONLY, &h) == ESP_OK) { nvs_get_u8(h, phones ? "hp.volume" : "speaker.volume", &v); nvs_close(h); } return v > 100 ? 100 : v;
}

// ---- the numbers, a set for each scene ----
enum { SCENES = 6 }; static const char* scene_name[SCENES] = {"house at night", "music box", "fall", "sheep", "morning", "card"};
static int scene_of(float bar) { return bar < BAR_BOX ? 0 : bar < BAR_FALL ? 1 : bar < BAR_SHEEP ? 2 : bar < BAR_MORNING ? 3 : 4; }
static struct { uint32_t n, all, worst, copy, fill, draw, fills, late, jpeg, jpegs, words; } sum[SCENES];
static char card_line[6][80];
static bool timed, timed_card, timed_twice, timed_crash; static float stops[12]; static int nstops; static uint16_t* kept[12];

static void card(uint16_t* p, frame_t* f, float t) {        // flat rectangles: the PPA's fill, and a night's worth of windows
    f->w = BIG_W; f->h = BIG_H; f->nwords = 0; hw_fill(p, BIG_W, BIG_H, 0, 0, BIG_W, BIG_H, rgb565(18, 20, 48)); hw_fill(p, BIG_W, BIG_H, 0, 400, BIG_W, 80, rgb565(30, 28, 62));
    for (int i = 0; i < 16; i++) { const float k = .5f + .5f * sinf(t * 1.1f + (float)(hash((uint32_t)i) & 7)); const int g = hash((uint32_t)i + 5) & 1; hw_fill(p, BIG_W, BIG_H, 9 + i * 50, 409, 32, 62, g ? mix565(rgb565(24, 26, 58), rgb565(255, 200, 110), (uint32_t)(28 * k)) : rgb565(13, 17, 40)); hw_fill(p, BIG_W, BIG_H, 24 + i * 50, 409, 2, 62, rgb565(30, 28, 62)); hw_fill(p, BIG_W, BIG_H, 9 + i * 50, 433, 32, 2, rgb565(30, 28, 62)); }
    add_word(f, "NIGHT SHIFT", 400, 34, 44, 255, ALIGN_MID, (int)(255 * t / 1.4f), 80, 0xfff0d0 | WORD_PLAIN);
    for (int i = 0; i < 6; i++) add_word(f, card_line[i], 400, 116 + i * 34, i ? 16 : 20, (int)(255 * smooth(.8f + .25f * (float)i, 1.4f + .25f * (float)i, t)), ALIGN_MID, 255, 40, (i ? 0xc0ccff : 0xffd890) | WORD_PLAIN);
    add_word(f, "F1: AGAIN      S: PICTURE      ESC: LAUNCHER", 400, 352, 15, (int)(190 * smooth(2.6f, 3.4f, t)), ALIGN_MID, 255, 50, 0xffffff | WORD_PLAIN);
    for (int i = 0; i < 6; i++) { f->led[i][0] = 24; f->led[i][1] = 15; f->led[i][2] = 4; } f->keys = 14;
}
static void take_shot(const char* name) {       // of the picture that is shown next
    if (!shot && !(shot = plat_big(BIG_W * BIG_H * 2))) return;
    for (int i = 0; i < 30 && shot_ask == 1; i++) vTaskDelay(1);
    if (shot_ask == 2) hw_shot(shot, name);
    shot_ask = 0;
}
static void film_task(void* arg) {
    (void)arg; QueueHandle_t q = NULL; bsp_input_get_queue(&q); uint16_t* last = NULL; const int64_t a = now_us(); int vol = -1, from = 0, to = BARS;
    ESP_LOGI(TAG, "Start; internal %u free, largest %u; PSRAM %u free", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    for (int i = 0; i < 3; i++) if (!(pics[i] = tpk_display_alloc_buffer(BIG_W, BIG_H))) { ESP_LOGE(TAG, "No memory for the pictures"); leave(); }
    if (tpk_display_init(BIG_W, BIG_H) != ESP_OK || !(flipped = xSemaphoreCreateBinary())) { ESP_LOGE(TAG, "The screen failed"); leave(); }
    words_ok = ppa_words_init(); tpk_display_set_overlay(panel_hook, NULL); words_budget(12000);
    if (!hw_init()) { ESP_LOGE(TAG, "The JPEG decoder or the memory failed"); leave(); }
    { frame_t f = {.w = BIG_W, .h = BIG_H}; hw_fill(pics[0], BIG_W, BIG_H, 0, 0, BIG_W, BIG_H, rgb565(6, 8, 24)); show(pics[0], &f); flip_wait(); last = pics[0]; }
    { FILE* f = fopen(DATA_DIR "/autorun.txt", "r"); int b = 0, c = BARS, v = 15; char what[40] = "", list[96] = "";
      if (f) { const int k = fscanf(f, "%d %d %d %39s %95s", &b, &c, &v, what, list); fclose(f); remove(DATA_DIR "/autorun.txt");
        if (k >= 2 && c > b) { timed = true; from = b; to = c; vol = v; timed_card = strstr(what, "shot"); timed_twice = strstr(what, "twice"); timed_crash = strstr(what, "crash"); if (strstr(what, "fast")) every = 1;
            ESP_LOGI(TAG, "AUTORUN bars %d to %d, volume %d, %s", b, c, v, what);
            for (char* at = list; timed_card && *at && nstops < 12;) { char* end; stops[nstops] = strtof(at, &end); if (end == at) break; nstops++; at = *end == ',' ? end + 1 : end; }
            if (strstr(what, "bench")) hw_bench(); } } }
    tpk_audio_set_volume(vol >= 0 ? vol : launcher_volume());
    if (!band_init()) ESP_LOGE(TAG, "No music");
    leds_run = 1; if (xTaskCreatePinnedToCoreWithCaps(leds_task, "leds", 3072, NULL, 2, NULL, 0, MALLOC_CAP_SPIRAM) != pdPASS) leds_run = 0;
    const int64_t d = now_us(); if (!demo_init()) { ESP_LOGE(TAG, "The film did not start"); leave(); }
    for (int i = 0; i < nstops; i++) kept[i] = plat_big(BIG_W * BIG_H * 2);
    ESP_LOGI(TAG, "Ready in %d ms, the pictures %d ms of it; internal %u free, largest %u; PSRAM %u free", (int)((now_us() - a) / 1000), (int)((now_us() - d) / 1000), (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    snprintf(card_line[0], sizeof card_line[0], "NO FILM YET");
    for (;;) {
        frame_t fr; memset(sum, 0, sizeof sum); again = back_key = false; demo_restart(); band_numbers_t b, all = {0}; float load = 0, mhz = 0; int secs = 0, stop_i = 0; uint32_t missed = 0;
        band_play(from); band_numbers(&b); locked = false; float t, lead = 2.5f * (float)refresh_us / 1e6f; const float t0 = (float)from * BAR, t1 = (float)to * BAR; int64_t began = now_us(), beat = began; uint32_t pictures = 0, sec = 0, late0 = late, was_late = late, us, items, failed, making; float slowest = 99; ppa_words_take_stats(&us, &items, &failed, &making);
        while ((t = maxf(band_time() + lead, t0)) < t1 - .005f && !again && !back_key) {
            keys(q); uint16_t* p = free_picture(last); band_events(t, demo_note); demo_frame(p, t, &fr);
            const int s = scene_of(t / BAR); if (sum[s].n > 1) { sum[s].worst = stats.all > sum[s].worst ? stats.all : sum[s].worst; } sum[s].n++; sum[s].all += stats.all; sum[s].copy += stats.copy; sum[s].fill += stats.fill; sum[s].draw += stats.draw; sum[s].fills += (uint32_t)stats.fills; if (stats.jpeg) { sum[s].jpeg += stats.jpeg; sum[s].jpegs++; stats.jpeg = 0; }
            flip_wait(); if (late != was_late) { sum[s].late += late - was_late; was_late = late; }
            if (stop_i < nstops && t >= stops[stop_i] * BAR) { if (kept[stop_i]) { shot_to = kept[stop_i]; shot_ask = 1; } stop_i++; }
            else if (shot_key && !shot_ask) { if (shot || (shot = plat_big(BIG_W * BIG_H * 2))) { shot_to = shot; shot_ask = 1; } }
            show(p, &fr); last = p; lead = ahead(); pictures++; sec++;
            if (shot_key) { shot_key = false; static int k; char name[48]; snprintf(name, sizeof name, DATA_DIR "/picture-%d.jpg", ++k); take_shot(name); }
            const int64_t n = now_us(); if (n - beat >= 1000000) {
                const float fps = (float)sec * 1e6f / (float)(n - beat); if (fps < slowest && pictures > 40) slowest = fps; beat = n; sec = 0; band_numbers(&b); load += b.load; mhz += b.mhz; secs++; if (b.worst > all.worst) all.worst = b.worst; missed = b.gaps; ppa_words_take_stats(&us, &items, &failed, &making); sum[s].words += us;
                ESP_LOGI(TAG, "bar %.1f: %.1f fps, picture %.1f ms (copy %.1f fill %.1f draw %.1f, %d fills), late %u | LP %.1f MHz, %.0f %% busy, worst block %.0f %%, %.0f ms ahead, %u gaps, %u events, %u lost | words %u us", t / BAR, fps, stats.all / 1e3f, stats.copy / 1e3f, stats.fill / 1e3f, stats.draw / 1e3f, stats.fills, (unsigned)(late - late0), b.mhz, b.load * 100, b.worst * 100, b.lead_ms, (unsigned)b.gaps, (unsigned)b.events, (unsigned)b.lost, (unsigned)us);
            }
        }
        const float took = (float)(now_us() - began) / 1e6f; if (back_key) leave();
        if (again) { again = false; from = 0; to = BARS; continue; }
        band_quiet(); if (secs) { load /= (float)secs; mhz /= (float)secs; } if (slowest > 98) slowest = (float)pictures / took;
        ESP_LOGI(TAG, "RESULT %u pictures in %.1f s: %.2f a second, %u late, the slowest second %.1f; refresh %u us", (unsigned)pictures, took, (float)pictures / took, (unsigned)(late - late0), slowest, (unsigned)refresh_us);
        ESP_LOGI(TAG, "RESULT LP core: %.2f MHz, busy %.1f %% in the mean, the worst block %.1f %%, %u gaps in the sound", mhz, load * 100, all.worst * 100, (unsigned)missed);
        for (int s = 0; s < SCENES; s++) if (sum[s].n) { const float n = (float)sum[s].n * 1e3f; ESP_LOGI(TAG, "RESULT scene %s: %u pictures, mean %.2f ms, worst %.2f (copy %.2f, fills %.2f for %.1f, draw %.2f, words %.2f), %u late, %u JPEGs in the film of %.2f ms", scene_name[s], (unsigned)sum[s].n, sum[s].all / n, sum[s].worst / 1e3f, sum[s].copy / n, sum[s].fill / n, (float)sum[s].fills / (float)sum[s].n, sum[s].draw / n, sum[s].words / n, (unsigned)sum[s].late, (unsigned)sum[s].jpegs, sum[s].jpegs ? sum[s].jpeg / 1e3f / (float)sum[s].jpegs : 0); }
        ESP_LOGI(TAG, "RESULT internal RAM %u free, %u at the least; PSRAM %u free; stacks never used: film %u, helper %u", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), (unsigned)uxTaskGetStackHighWaterMark(film), (unsigned)uxTaskGetStackHighWaterMark(helper)); tpk_sdlog_sync();
        for (int i = 0; i < stop_i; i++) if (kept[i]) { char name[48]; snprintf(name, sizeof name, DATA_DIR "/shot-%04d.jpg", (int)(stops[i] * 10 + .5f)); hw_shot(kept[i], name); tpk_crashlog_progress(); }
        nstops = 0;
        if (timed_crash) { ESP_LOGI(TAG, "AUTORUN a crash on purpose"); tpk_sdlog_flush(); band_play(0); vTaskDelay(20); *(volatile int*)0 = 1; }
        if (timed_twice) { timed_twice = false; from = 0; to = BARS; continue; }
        snprintf(card_line[0], sizeof card_line[0], "%.1f PICTURES A SECOND, %u OF %u LATE", (float)pictures / took, (unsigned)(late - late0), (unsigned)pictures);
        snprintf(card_line[1], sizeof card_line[1], "THE MUSIC: ALL ON THE LP CORE, %.0f MHZ, %.0f PER CENT BUSY", mhz, load * 100); strcpy(card_line[2], "THE PICTURES: 14 JPEGS, UNPACKED BY THE HARDWARE");
        strcpy(card_line[3], "THE HOUSE BEHIND THE WINDOWS: A DMA COPY"); strcpy(card_line[4], "THE BLINDS AND THIS PAGE: THE PPA'S FILL"); strcpy(card_line[5], "SNOW, SHEEP AND BRASS: THE TWO LARGE CORES");
        const int64_t c0 = now_us(); again = back_key = shot_key = false; bool cut = false;
        while (!again && !back_key) {
            keys(q); uint16_t* p = free_picture(last); const float ct = (float)(now_us() - c0) / 1e6f; card(p, &fr, ct); flip_wait();
            const bool mine = timed_card && !cut && ct > 4; if ((mine || shot_key) && (shot || (shot = plat_big(BIG_W * BIG_H * 2)))) { shot_to = shot; shot_ask = 1; }
            show(p, &fr); last = p; if (mine) { cut = true; take_shot(DATA_DIR "/shot-card.jpg"); } else if (shot_key) { shot_key = false; take_shot(DATA_DIR "/picture-card.jpg"); }
            if (timed && ct > 5) { ESP_LOGI(TAG, "AUTORUN done"); tpk_sdlog_flush(); vTaskDelay(pdMS_TO_TICKS(1500)); leave(); }
        }
        if (back_key) leave();
        from = 0; to = BARS;
    }
}
void app_main(void) {
    esp_log_level_set("*", ESP_LOG_INFO);      // a TEST=1 build starts at errors only
    const bool crashed = tpk_crashlog_pending(); esp_err_t r = nvs_flash_init(); (void)r;
    const bsp_configuration_t cfg = {.display = {.requested_color_format = BSP_DISPLAY_COLOR_FORMAT_16_565RGB, .num_fbs = 2}};
    if ((r = bsp_device_initialize(&cfg)) != ESP_OK) { ESP_LOGE(TAG, "BSP: %s", esp_err_to_name(r)); return; }
    bool disk = false; for (int i = 0; i < 3 && !disk; i++) { disk = bsp_storage_mount(BSP_STORAGE_TYPE_SDCARD, "/sd") == ESP_OK; if (!disk) vTaskDelay(pdMS_TO_TICKS(300)); }
    if (disk) { mkdir(DATA_DIR, 0777); tpk_sdlog_start(DATA_DIR "/log.txt", DATA_DIR "/log.old.txt"); }
    char elf[17]; esp_app_get_elf_sha256(elf, sizeof elf); ESP_LOGI(TAG, "Night Shift %s, ELF %s, card %d", esp_app_get_description()->version, elf, disk);
    tpk_crashlog_report(); band_left(); tpk_sdlog_flush();
    if (crashed) { ESP_LOGW(TAG, "The last run crashed: back to the launcher"); tpk_sdlog_stop(); bsp_device_restart_to_launcher(); return; }
    tpk_crashlog_watch();
    if (xTaskCreatePinnedToCore(helper_task, "helper", 8192, NULL, 5, &helper, 1) != pdPASS || xTaskCreatePinnedToCore(film_task, "film", 12288, NULL, 5, &film, 0) != pdPASS) ESP_LOGE(TAG, "No memory for the tasks");
}
