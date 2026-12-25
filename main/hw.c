// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The parts of the P4 that draw for the film without a core: the JPEG decoder (every picture in the film),
// the PPA's fill (blinds, lit windows, the card), the AXI DMA (the house behind it all) and the PPA's blend
// (the fade at the end). The JPEG encoder makes the screenshots. NOTES.md has what each costs.
//
// Caches: the PPA, JPEG and DMA drivers write back what they read and invalidate what they write, for whole
// lines of 128 bytes. All pictures here begin and end on such a line.
#include "hw.h"
#include <stdio.h>
#include "driver/jpeg_decode.h"
#include "driver/jpeg_encode.h"
#include "driver/ppa.h"
#include "esp_async_memcpy.h"
#include "esp_cache.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char TAG[] = "hw";
#define ROOM(n) (((n) + 127) & ~(size_t)127)
#define FILL_CPU 32000          // pixels: under this the CPU fills faster than the PPA, its write back counted (hw_bench(): even between 24000 and 48000)
static jpeg_decoder_handle_t unpack; static ppa_client_handle_t fill, blend; static async_memcpy_handle_t dma; static SemaphoreHandle_t copied; static bool copying;
static uint8_t* veil;           // the fade's foreground: its bytes do not count, but it must be there

#define FILE_OF(n) extern const uint8_t n##_a[] asm("_binary_" #n "_jpg_start"), n##_b[] asm("_binary_" #n "_jpg_end")
FILE_OF(night0); FILE_OF(night1); FILE_OF(night2); FILE_OF(wall_night); FILE_OF(cellar); FILE_OF(dawn1); FILE_OF(dawn2); FILE_OF(wall_dawn); FILE_OF(quilt0); FILE_OF(quilt1); FILE_OF(quilt2); FILE_OF(quilt3); FILE_OF(brass); FILE_OF(dream);
#define PIC(n) {n##_a, n##_b, #n}
static const struct { const uint8_t *a, *b; const char* name; } pics[PICTURES] = {PIC(night0), PIC(night1), PIC(night2), PIC(wall_night), PIC(cellar), PIC(dawn1), PIC(dawn2), PIC(wall_dawn), PIC(quilt0), PIC(quilt1), PIC(quilt2), PIC(quilt3), PIC(brass), PIC(dream)};

static bool IRAM_ATTR copy_done(async_memcpy_handle_t h, async_memcpy_event_t* e, void* arg) { (void)h; (void)e; BaseType_t up = pdFALSE; xSemaphoreGiveFromISR((SemaphoreHandle_t)arg, &up); return up == pdTRUE; }
static bool dma_open(size_t burst) {
    async_memcpy_config_t c = ASYNC_MEMCPY_DEFAULT_CONFIG(); c.backlog = 2; c.dma_burst_size = burst;
    const esp_err_t r = esp_async_memcpy_install_gdma_axi(&c, &dma); if (r != ESP_OK) { dma = NULL; ESP_LOGE(TAG, "No DMA copy with a burst of %u: %s", (unsigned)burst, esp_err_to_name(r)); } return r == ESP_OK;
}
bool hw_init(void) {
    const jpeg_decode_engine_cfg_t j = {.timeout_ms = 200}; const ppa_client_config_t f = {.oper_type = PPA_OPERATION_FILL}, b = {.oper_type = PPA_OPERATION_BLEND};
    copied = xSemaphoreCreateBinary(); veil = plat_big(BIG_W * BIG_H / 2);
    if (jpeg_new_decoder_engine(&j, &unpack) != ESP_OK) { ESP_LOGE(TAG, "No JPEG decoder"); return false; }
    if (ppa_register_client(&f, &fill) != ESP_OK) { ESP_LOGE(TAG, "No PPA fill"); fill = NULL; }
    if (ppa_register_client(&b, &blend) != ESP_OK) blend = NULL;
    dma_open(128);
    return copied && veil;
}
static bool decode(int k, void* out, size_t room, bool fine) {
    const jpeg_decode_cfg_t c = {.output_format = fine ? JPEG_DECODE_OUT_FORMAT_RGB888 : JPEG_DECODE_OUT_FORMAT_RGB565, .rgb_order = JPEG_DEC_RGB_ELEMENT_ORDER_BGR, .conv_std = JPEG_YUV_RGB_CONV_STD_BT601}; uint32_t made = 0;
    const esp_err_t r = jpeg_decoder_process(unpack, &c, pics[k].a, (uint32_t)(pics[k].b - pics[k].a), out, room, &made);
    if (r != ESP_OK) ESP_LOGE(TAG, "Picture %s did not unpack: %s", pics[k].name, esp_err_to_name(r));
    return r == ESP_OK;
}
bool hw_jpeg(int k, uint16_t* out, int w, int h) { return decode(k, out, ROOM((size_t)(w * h * 2)), false); }
bool hw_jpeg_fine(int k, uint16_t* out, int w, int h) {
    static const uint8_t bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}}; const size_t n = ROOM((size_t)(w * h * 3)); uint8_t* t = plat_big(n); if (!t) return hw_jpeg(k, out, w, h);
    const bool ok = decode(k, t, n, true); const uint8_t* p = t;
    if (ok) for (int y = 0; y < h; y++) for (int x = 0; x < w; x++, p += 3) { const int d = bayer[y & 3][x & 3]; int b = p[0] + (d >> 1), g = p[1] + (d >> 2), r = p[2] + (d >> 1); *out++ = rgb565(r > 255 ? 255 : r, g > 255 ? 255 : g, b > 255 ? 255 : b); }
    heap_caps_free(t); return ok;
}
void hw_copy(void* out, const void* in, size_t n) {
    hw_wait(); if (dma && esp_async_memcpy(dma, out, (void*)in, n, copy_done, copied) == ESP_OK) { copying = true; return; }
    static bool told; if (!told) { told = true; ESP_LOGE(TAG, "The DMA did not copy: the CPU does"); } memcpy(out, in, n);
}
void hw_wait(void) { if (copying) { xSemaphoreTake(copied, portMAX_DELAY); copying = false; } }
static void cpu_fill(uint16_t* p, int pw, int x, int y, int w, int h, uint16_t c) {
    const uint32_t c2 = (uint32_t)c << 16 | c;
    for (int j = y; j < y + h; j++) { uint16_t* q = p + j * pw + x; int n = w; if ((uintptr_t)q & 2) { *q++ = c; n--; } uint32_t* r = (uint32_t*)q; for (; n >= 8; n -= 8, r += 4) { r[0] = c2; r[1] = c2; r[2] = c2; r[3] = c2; } q = (uint16_t*)r; while (n-- > 0) *q++ = c; }
}
static bool ppa_fill(uint16_t* p, int pw, int ph, int x, int y, int w, int h, uint16_t c) {
    const ppa_fill_oper_config_t o = {.out = {.buffer = p, .buffer_size = ROOM((size_t)(pw * ph * 2)), .pic_w = (uint32_t)pw, .pic_h = (uint32_t)ph, .block_offset_x = (uint32_t)x, .block_offset_y = (uint32_t)y, .fill_cm = PPA_FILL_COLOR_MODE_RGB565}, .fill_block_w = (uint32_t)w, .fill_block_h = (uint32_t)h,
        .fill_argb_color = {.a = 255, .r = (uint8_t)(c >> 11 << 3 | c >> 13), .g = (uint8_t)((c >> 5 & 63) << 2 | (c >> 9 & 3)), .b = (uint8_t)((c & 31) << 3 | (c >> 2 & 7))}, .mode = PPA_TRANS_MODE_BLOCKING};
    return fill && ppa_do_fill(fill, &o) == ESP_OK;
}
void hw_fill(uint16_t* p, int pw, int ph, int x, int y, int w, int h, uint16_t c) { if (w <= 0 || h <= 0) return; if (w * h < FILL_CPU || !ppa_fill(p, pw, ph, x, y, w, h, c)) cpu_fill(p, pw, x, y, w, h, c); }
void hw_fade(uint16_t* p, int w, int h, int alpha) {
    if (alpha <= 0 || !blend) return;
    const ppa_blend_oper_config_t b = {.in_bg = {.buffer = p, .pic_w = (uint32_t)w, .pic_h = (uint32_t)h, .block_w = (uint32_t)w, .block_h = (uint32_t)h, .blend_cm = PPA_BLEND_COLOR_MODE_RGB565}, .in_fg = {.buffer = veil, .pic_w = (uint32_t)w, .pic_h = (uint32_t)h, .block_w = (uint32_t)w, .block_h = (uint32_t)h, .blend_cm = PPA_BLEND_COLOR_MODE_A4},
        .out = {.buffer = p, .buffer_size = ROOM((size_t)(w * h * 2)), .pic_w = (uint32_t)w, .pic_h = (uint32_t)h, .blend_cm = PPA_BLEND_COLOR_MODE_RGB565}, .fg_alpha_update_mode = PPA_ALPHA_FIX_VALUE, .fg_alpha_fix_val = (uint32_t)(alpha > 255 ? 255 : alpha), .mode = PPA_TRANS_MODE_BLOCKING};
    ppa_do_blend(blend, &b);
}
bool hw_shot(const uint16_t* panel, const char* name) {
    static jpeg_encoder_handle_t pack; static ppa_client_handle_t turn; const jpeg_encode_engine_cfg_t e = {.timeout_ms = 400}; const ppa_client_config_t c = {.oper_type = PPA_OPERATION_SRM};
    if (!pack && jpeg_new_encoder_engine(&e, &pack) != ESP_OK) { pack = NULL; ESP_LOGE(TAG, "No JPEG encoder"); return false; }
    if (!turn && ppa_register_client(&c, &turn) != ESP_OK) { turn = NULL; return false; }
    const size_t raw = ROOM(BIG_W * BIG_H * 2); size_t room = 0; const jpeg_encode_memory_alloc_cfg_t m = {.buffer_direction = JPEG_ENC_ALLOC_OUTPUT_BUFFER}; uint16_t* up = plat_big(raw); uint8_t* out = jpeg_alloc_encoder_mem(400000, &m, &room); uint32_t n = 0; bool ok = up && out;
    const ppa_srm_oper_config_t t = {.in = {.buffer = panel, .pic_w = BIG_H, .pic_h = BIG_W, .block_w = BIG_H, .block_h = BIG_W, .srm_cm = PPA_SRM_COLOR_MODE_RGB565}, .out = {.buffer = up, .buffer_size = raw, .pic_w = BIG_W, .pic_h = BIG_H, .srm_cm = PPA_SRM_COLOR_MODE_RGB565}, .rotation_angle = PPA_SRM_ROTATION_ANGLE_90, .scale_x = 1, .scale_y = 1, .mode = PPA_TRANS_MODE_BLOCKING};
    ok = ok && ppa_do_scale_rotate_mirror(turn, &t) == ESP_OK; const int64_t a = plat_us();
    const jpeg_encode_cfg_t q = {.src_type = JPEG_ENCODE_IN_FORMAT_RGB565, .sub_sample = JPEG_DOWN_SAMPLING_YUV420, .image_quality = 88, .width = BIG_W, .height = BIG_H};
    // The buffer comes cleared, with its zeros still in the cache, and the driver throws them away only after the encoder has written:
    // a line that leaves the cache in between wipes 128 bytes of the file. So write them back first.
    if (ok) { esp_cache_msync(out, room, ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_INVALIDATE | ESP_CACHE_MSYNC_FLAG_UNALIGNED); const esp_err_t r = jpeg_encoder_process(pack, &q, (const uint8_t*)up, BIG_W * BIG_H * 2, out, room, &n); ok = r == ESP_OK; if (!ok) ESP_LOGE(TAG, "The screenshot did not pack: %s", esp_err_to_name(r)); }
    const int us = (int)(plat_us() - a); if (ok) { FILE* f = fopen(name, "wb"); ok = f && fwrite(out, 1, n, f) == n; if (f) fclose(f); ESP_LOGI(TAG, "Screenshot %s: %u bytes, packed in %d us%s", name, (unsigned)n, us, ok ? "" : ", not written"); }
    free(up); free(out); return ok;
}

// ---- what it costs. The panel is on: it reads the PSRAM all the time, as in the film ----
#define TIMES(n, what) ({ const int64_t a_ = plat_us(); for (int i_ = 0; i_ < (n); i_++) { what; } (int)((plat_us() - a_) / (n)); })
void hw_bench(void) {
    const size_t n = BIG_W * BIG_H * 2; uint16_t *a = plat_big(n * 2), *b = plat_big(n * 2); if (!a || !b) return;
    for (int i = 0; i < PICTURES; i++) {
        jpeg_decode_picture_info_t w; if (jpeg_decoder_get_info(pics[i].a, 1024, &w) != ESP_OK) continue;
        const size_t px = w.width * w.height; const int t = TIMES(5, decode(i, a, ROOM(px * 2), false)), t3 = TIMES(5, decode(i, a, ROOM(px * 3), true));
        ESP_LOGI(TAG, "BENCH jpeg %s %ux%u, %u bytes: %d us to RGB565, %d us to RGB888", pics[i].name, (unsigned)w.width, (unsigned)w.height, (unsigned)(pics[i].b - pics[i].a), t, t3);
    }
    static const uint16_t size[][2] = {{800, 480}, {800, 240}, {800, 120}, {800, 60}, {800, 30}, {800, 12}, {400, 240}, {200, 120}, {100, 60}, {32, 62}};
    for (unsigned i = 0; i < sizeof size / sizeof size[0]; i++) {
        const int w = size[i][0], h = size[i][1], p = TIMES(20, ppa_fill(a, BIG_W, BIG_H, 0, 0, w, h, (uint16_t)i_)), c = TIMES(20, cpu_fill(a, BIG_W, 0, 0, w, h, (uint16_t)i_)), cs = TIMES(20, (cpu_fill(a, BIG_W, 0, 0, w, h, (uint16_t)i_), esp_cache_msync(a, ROOM((size_t)(BIG_W * h * 2)), ESP_CACHE_MSYNC_FLAG_DIR_C2M)));
        ESP_LOGI(TAG, "BENCH fill %dx%d: PPA %d us, CPU %d us, CPU and write back %d us", w, h, p, c, cs);
    }
    ppa_fill(a, BIG_W, BIG_H, 0, 0, BIG_W, BIG_H, 0x1234); ESP_LOGI(TAG, "BENCH fill check: %04x %04x (1234)", a[0], a[BIG_W * BIG_H - 1]);
    static const size_t burst[] = {16, 32, 64, 128};
    for (unsigned i = 0; i < 4; i++) {
        hw_wait(); if (dma) esp_async_memcpy_uninstall(dma);
        if (!dma_open(burst[i])) continue;
        for (int k = 0; k < 8; k++) a[k * 40000 + 7] = (uint16_t)(k + i);
        int64_t s0 = plat_us(); hw_copy(b, a, n); const int go = (int)(plat_us() - s0); hw_wait(); bool ok = true; for (int k = 0; k < 8; k++) ok &= b[k * 40000 + 7] == (uint16_t)(k + i);
        ESP_LOGI(TAG, "BENCH copy %u bytes, DMA burst %u: %d us, of which the call takes %d; an odd row offset %d us; %s", (unsigned)n, (unsigned)burst[i], TIMES(10, (hw_copy(b, a, n), hw_wait())), go, TIMES(10, (hw_copy(b, a + BIG_W * 3, n), hw_wait())), ok ? "right" : "WRONG");
    }
    ESP_LOGI(TAG, "BENCH copy %u bytes, memcpy %d us, with the write back %d us", (unsigned)n, TIMES(10, memcpy(b, a, n)), TIMES(10, (memcpy(b, a, n), esp_cache_msync(b, n, ESP_CACHE_MSYNC_FLAG_DIR_C2M))));
    ESP_LOGI(TAG, "BENCH copy 192000 bytes, DMA %d us, memcpy %d us", TIMES(10, (hw_copy(b, a, 192000), hw_wait())), TIMES(10, memcpy(b, a, 192000)));
    ESP_LOGI(TAG, "BENCH fade 800x480: PPA blend %d us, CPU %d us", TIMES(10, hw_fade(a, BIG_W, BIG_H, 100)), TIMES(5, for (int k = 0; k < BIG_W * BIG_H; k++) a[k] = dark565(a[k], 20)));
    heap_caps_free(a); heap_caps_free(b);
}
