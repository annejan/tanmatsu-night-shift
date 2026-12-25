# Night Shift: notes

Folder and working title: "Third Core". Begun 2026-12-25.

## State

- **Runs on the badge since 2026-12-25, 09:38.** The whole film played three times, the crash test and two short runs
  went as meant, and every run ended in the launcher. The release build is 806544 bytes, 13 pages.
- In the night before, AppFS had no free page, so the first run had to wait until the owner had apps removed.
- `make build TEST=1` is the build for measuring: the log on the card, 823696 bytes, also 13 pages.
- **1.0.0 is released** (2026-12-25, tag v1.0.0, 173ba49) and in the store (Nicolai-Electronics/app-repository pull request 363).
  The binary that GitHub Actions built ran on the badge from start to end: 30.0 pictures a second, 0 of 3898 late, LP core 29 % busy,
  then the launcher. AppFS had the same CRC-32 as the file.
- The owner watched it that day: "that was fun", "it looks great". Nothing was said about the sound. The first run by hand left a
  picture-card.jpg on the card, so the S key works; the other keys and headphones are not confirmed.

## Decisions

- Title "Night Shift": the two HP cores sleep, the LP core works. That is the story and also what the chip does with the sound.
- The LP core makes every sample; the HP side has no fallback. Without the LP core the film is silent, and says so in the log.
- 22050 Hz stereo on the LP core; the HP side doubles it (src/rate2.c). Blocks of 64 frames, a ring of 93 ms in the LP RAM.
- The echo's memory (32 KB) is in the HP cores' internal RAM: the LP RAM has no room for it. The LP core reads and writes it.
- The samples taken by the codec are the film's clock. Each note goes to the pictures as an event with its frame number.
- 40 MHz from the crystal (`CONFIG_RTC_FAST_CLK_SRC_XTAL`) instead of the RC clock's 20.
- A dead man's switch: when nobody takes samples for 3 s the LP core halts itself. `leave()` also stops it.
- The house is 800x2880 and the camera only goes up and down, so the background is one contiguous copy, which suits the DMA.
- `hw_fill()` takes the PPA from 32000 pixels up and the CPU below: the two are even between 24000 and 48000 pixels when the
  CPU's write back is counted (below). The first guess was 24000.
- A picture for every second refresh (30 a second), as First Light does.
- "And stuff": the hardware JPEG encoder, for screenshots.

## Measured on the badge

All with the panel on, 360 MHz, builds of 2026-12-25 (TEST=1). The benches ran on core 0 with nothing else drawing and no music.

**The LP core** makes every sample of the music (sequencer, voices, filters, echo). The HP side doubles the rate and feeds I2S.

| | |
|---|---|
| Clock | 40.00 MHz (its counter against esp_timer) |
| Busy, mean of the whole film | 29.3 % |
| Busiest block of 64 frames | 43.1 % of its 2.9 ms |
| Lead on the codec | 81 to 93 ms |
| Gaps in the ring, three whole films | 0 |
| Cycles for an instruction | about 1.6 (the simulator counts 18.5 % and 27.8 % at one cycle each) |

**JPEG decoder**, mean of 5, the file in the app's flash, the picture to PSRAM:

| Picture | Size | File | to RGB565 | to RGB888 |
|---|---|---|---|---|
| night0, night1, night2, cellar, dawn1, dawn2 | 800x480 | 12 to 41 KB | 3.98 to 4.07 ms | 4.10 to 4.14 ms |
| wall_night, wall_dawn | 800x240 | 31, 47 KB | 2.12 ms | 2.19 ms |
| dream | 400x240 | 9 KB | 1.21 ms | 1.24 ms |
| quilt0 to 3, brass | 256x256 | 12 to 25 KB | 0.91 to 0.96 ms | 0.90 to 0.95 ms |
| the quilts, live in the film (13 and 21 of them) | 256x256 | 23 to 25 KB | 1.25 to 1.29 ms | |

There was no software decoder to compare with. The time follows the number of pixels, hardly the size of the file.

**PPA fill against the CPU**, mean of 20, RGB565 in an 800x480 picture. "With write back" is the fair one when a DMA reads the picture next.
The CPU column repeats on the same memory, so up to 256 KB it is a cached time:

| Block | PPA | CPU | CPU with write back |
|---|---|---|---|
| 800x480 | 2.20 ms | 4.46 ms | 4.90 ms |
| 800x240 | 1.14 ms | 2.17 ms | 2.71 ms |
| 800x120 | 0.60 ms | 0.34 ms | 0.76 ms |
| 800x60 | 0.33 ms | 0.17 ms | 0.38 ms |
| 800x30 | 0.19 ms | 0.06 ms | 0.18 ms |
| 400x240 | 0.60 ms | 0.36 ms | 0.83 ms |
| 200x120 | 0.20 ms | 0.09 ms | 0.23 ms |
| 32x62 (a window) | 0.082 ms | 0.011 ms | 0.034 ms |

**DMA copy against memcpy**, PSRAM to PSRAM, `esp_async_memcpy` on the AXI GDMA:

| 768000 bytes | |
|---|---|
| DMA, burst 128 (used) | 5.09 ms; the call itself takes 0.21 ms, the rest needs no core |
| DMA, burst 64 / 32 / 16 | 6.57 / 8.80 / 12.62 ms |
| memcpy | 9.39 ms, with the write back 9.53 ms |
| 192000 bytes | DMA 1.36 ms, memcpy 2.27 ms |

A source that begins on another row (a multiple of 1600 bytes) costs the same. In the film the copy takes 5.0 to 6.8 ms.

**PPA blend** for the fade of 800x480: 7.15 ms, a CPU loop 19.45 ms. **JPEG encoder**, 800x480 at quality 88: 5.5 to 5.8 ms, 6.2 to 6.4 with the write back that it needs (below).

**The film**, three times: 3897, 3899 and 3898 pictures in 130.0 s, 30 a second; 1, 0 and 0 late. Third-run values:

| Scene | Mean picture | Worst | Of it |
|---|---|---|---|
| House at night | 8.02 ms | 11.98 ms | copy 5.39, fills 0.90 for 10.4 |
| Music box | 7.56 ms | 8.88 ms | drawn on both cores |
| Quilt tunnel | 16.62 ms | 21.69 ms | drawn on both cores, with 21 JPEGs of 1.29 ms |
| Sheep | 6.05 ms | 7.16 ms | copy 1.32 |
| Morning | 7.56 ms | 13.20 ms | copy 5.53, fills 0.94 for 12.9; the worst is the fade |

A picture may take 33 ms. The turn to the panel is not in these times. Ready 2.2 s after the start, 2.1 of it for the pictures.
Internal RAM 296 KB free (287 KB at the least), PSRAM 15 MB free without screenshots.

**Crash and exit**: after a fault on purpose the P4 restarted and the app went to the launcher. In that restart the LP core ran on
(state 2, counter running). At the next start of the app it was asleep by itself (state 3, counter still): the dead man's switch works.
Esc and the other keys were not pressed: nobody was there, all runs were autorun. F1's way was run by `twice`.

## Seen and heard

- **Pictures**: screenshots of the panel's own framebuffer, 21 of them, all scenes and the last page, looked at on the PC: colours, words
  and direction are right. The laptop's camera gave black pictures. The owner has seen the glass since: "it looks great".
- **Sound**: recorded with the laptop's microphone at volume 60 and 85, and held against `desktop/wav`'s rendering by their spectrograms
  (450 to 3000 Hz). At 85 five recordings of 30 s each match at one place: r 0.32 to 0.46, the next best place 0.13 to 0.35; the
  empty room gives 0.08. Three that follow each other lie at 25.60, 57.20 and 88.80 s of the song. The first third and the last third
  of a recording lie at the same place to 0.02 s, so the tempo is right to about 0.1 %. The pitch fits best at 0 cents (steps of 5; one
  recording said +5). At 60 the match is weak (r 0.05 to 0.12) but lands on the same places.
- **What the microphone cannot tell**: if it sounds good, the stereo, the bass (the speaker has none), distortion, and gaps of a few
  milliseconds. That there are no gaps comes from the ring's counter on the badge, not from the recording. The recording has no hole that shifts the song.

## Measured on a PC (not the badge)

- The LP core's own binary, run by `tools/lpsim.sh` over the whole song: 44800 blocks, every sample equal to the PC
  build's, 1296 notes. The stack goes 160 bytes deep.
- Instructions for a block: 21430 in the mean, 32313 at most (bar 52), of a budget of 116100 cycles. That is 18.5 % and
  27.8 % if every instruction took one cycle. The badge says 29.3 % and 43.1 %.
- The music's peak is 0.81 of full scale, no clipping.
- The film was drawn at 6 pictures a second with the address and undefined-behaviour checks on: no report. Contact sheets were looked at for all scenes.

## Open questions

- How it sounds, to a person. Headphones were not tried.
- Words on the brass (seconds 46 to 60) and "MORNING" over the windows are readable, but not calm.
- F1, Esc and the volume keys on the badge itself (S works).

## Faults found

- **ESP-IDF v6.0.2, `jpeg_encoder_process()`**: it invalidates the output buffer only after the DMA has written it, not before (the decoder
  does both, jpeg_decode.c:330). `jpeg_alloc_encoder_mem()` hands out memory that it has just cleared, so its zeros can still be in the
  cache; a line that is written back in between wipes part of the file. Two of the 11 screenshots of the film that were looked at had 256 and 384 zero bytes on a border of 128
  bytes, and a wrong picture from there on. With `esp_cache_msync(C2M | INVALIDATE)` before the call the 8 that were fetched are good,
  the same two moments among them (the other 5 of that run were not fetched).
- Port kit: none found. `tpk_display`, `tpk_audio`, `tpk_sdlog` and `tpk_crashlog` did what they should.
- Not a fault, but know it: without `CONFIG_FREERTOS_USE_TRACE_FACILITY` `tpk_crashlog` has no stall detector, so TEST and release builds have none.

## Lessons for the skill

- The LP core can play a whole song: sequencer, eight kinds of voices, filters and an echo in 22050 Hz stereo take 29 % of it (43 % in the busiest block) at 40 MHz, with 0 gaps in three films of 130 s. The HP side only doubles the rate and feeds I2S. Source: lp/band.c, main/band_hp.c. Badge: yes. Belongs: port-game/references/audio.md
- `CONFIG_RTC_FAST_CLK_SRC_XTAL=y` gives the LP core 40.00 MHz with the launcher's bootloader. Source: sdkconfigs/general, NOTES.md. Badge: yes. Belongs: port-game/references/audio.md
- A restart of the HP cores does not stop the LP core: after a crash it ran on in the next start. Let its program halt itself when nobody takes its data (3 s here), and call `ulp_lp_core_stop()` on the way out. Source: lp/band.c main(), main/band_hp.c band_left(). Badge: yes. Belongs: port-game/references/storage-memory.md
- LP core code took about 1.6 cycles for an instruction (integer synthesis, code and data in the LP RAM, echo in the HP RAM). Source: tools/lpsim.sh against the RESULT lines. Badge: yes. Belongs: port-game/references/symptoms/6-slow.md
- An LP core binary can be tested without a badge: a simulator of 100 lines runs the .bin, compares it with a PC build of the same source and counts instructions. `memset` is in the LP ROM and must be supplied; the program is loaded 0x200 bytes into the LP RAM. It then ran on the badge the first time. Source: desktop/lpsim.c, tools/lpsim.sh. Badge: yes. Belongs: port-game/references/diagnostics.md
- An LP core program needs `ulp` and also `esp_driver_uart` in the main component's REQUIRES: `ulp_lp_core_lp_uart_shared.h` includes `driver/uart_wakeup.h`, and the build stops with "BUG: component_requirements.py". Source: main/CMakeLists.txt. Badge: no (a build fault). Belongs: port-game/references/scaffold.md
- `CONFIG_ULP_COPROC_RESERVE_MEM=24576` works next to tpk_crashlog's records, which are RTC no-init data in the same LP RAM: a crash record survived with the LP core running. Source: sdkconfigs/general. Badge: yes. Belongs: port-game/references/storage-memory.md
- Hardware JPEG decode: 4.0 ms for 800x480, 0.95 ms for 256x256; the size of the file hardly matters. Source: main/hw.c hw_bench(). Badge: yes. Belongs: port-game/references/display.md
- The hardware JPEG encoder packs an 800x480 screenshot in 6 ms (30 to 146 KB), but write back and invalidate its output buffer first, or zeros from the cache wipe pieces of the file (ESP-IDF v6.0.2). Source: main/hw.c hw_shot(). Badge: yes. Belongs: port-game/references/diagnostics.md
- PPA fill beats a CPU fill from about 32000 pixels up, with the CPU's write back counted; for a whole 800x480 picture 2.2 ms against 4.9. A call costs at least 0.08 ms. Source: main/hw.c hw_bench(). Badge: yes. Belongs: port-game/references/display.md
- `esp_async_memcpy` on the AXI GDMA copies 768000 bytes of PSRAM in 5.1 ms with a burst of 128 (12.6 with 16), memcpy in 9.4; the call returns after 0.2 ms. Source: main/hw.c hw_bench(). Badge: yes. Belongs: port-game/references/display.md
- The error texts of all of ESP-IDF take 58 KB. `CONFIG_LOG_DEFAULT_LEVEL_NONE` with `LOG_LOCAL_LEVEL=3` for the own components, and `esp_log_level_set("*", ESP_LOG_INFO)` at the start, keeps the own log on the card in a build only 17 KB larger than the release. Source: sdkconfigs/test, main/CMakeLists.txt. Badge: yes. Belongs: port-game/references/scaffold.md
- A laptop's microphone can prove a tune at volume 85: match the spectrogram (450 to 3000 Hz, each band against its own mean of 3 s) with the PC rendering, r 0.32 to 0.46 against 0.08 for the room, and read pitch and tempo from the same match. At volume 60 it was at the edge. Source: NOTES.md "Seen and heard". Badge: yes. Belongs: tanmatsu/references/unattended.md
- AppFS was full in the unattended night (0 pages of 64K). Read `appfs_list` before work is planned around a badge run. Source: appfs_list, 2026-12-25 03:07. Badge: yes. Belongs: port-game/references/shared-badge.md
