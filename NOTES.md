# Night Shift: notes

Folder and working title: "Third Core". Begun 2026-12-25.

## State

- **Never ran on a badge.** On 2026-12-25 at 03:07 the badge was claimed and `appfs_list` gave
  "8128K of 8128K used, 0 pages of 64K free". The release build needs 787K (13 pages), the build with a log 949K
  (15 pages). The orders were: write only in the own SD folder, delete nobody's app, and stop the badge part when
  AppFS has no room. The badge was released at once. The only trace on it is the empty folder `/sd/thirdcore`.
- In AppFS then: kingdoms 1574K, jediknight 1342K, darkforces 1245K, pop 911K, freesynd 1617K, graceloader 1278K.
- The way through the card (`/sd/apps/com.annejan.nightshift/`) was not taken: it is outside the own SD folder, and the
  launcher may drop another session's app to make room for its copy.
- Done: the film, the music, the app for the badge (debug and release build), all of it built without warnings in own code.

## Decisions

- Title "Night Shift": the two HP cores sleep, the LP core works. That is the story and also what the chip does with the sound.
- The LP core makes every sample; the HP side has no fallback. Without the LP core the film is silent, and says so in the log.
- 22050 Hz stereo on the LP core; the HP side doubles it (src/rate2.c). Blocks of 64 frames, a ring of 93 ms in the LP RAM.
- The echo's memory (32 KB) is in the HP cores' internal RAM: the LP RAM has no room for it. The LP core reads and writes it.
- The samples taken by the codec are the film's clock. Each note goes to the pictures as an event with its frame number.
- 40 MHz from the crystal (`CONFIG_RTC_FAST_CLK_SRC_XTAL`) instead of the RC clock's 20.
- A dead man's switch: when nobody takes samples for 3 s the LP core halts itself. `leave()` also stops it.
- The house is 800x2880 and the camera only goes up and down, so the background is one contiguous copy, which suits the DMA.
- `hw_fill()` takes the PPA from 24000 pixels up and the CPU below. **That threshold is a guess** until `hw_bench()` has run.
- A picture for every second refresh (30 a second), as First Light does.
- "And stuff": the hardware JPEG encoder, for screenshots.

## Measured on the badge

Nothing. All of these are open; each has its log line ready:

| What | Log line |
|---|---|
| LP core's clock, load, worst block, gaps in the sound | `RESULT LP core` |
| JPEG decode time for each picture and size | `BENCH jpeg` |
| PPA fill against a CPU clear, ten sizes | `BENCH fill` |
| DMA copy against memcpy, four burst sizes | `BENCH copy` |
| Frame times for each scene | `RESULT scene` |

## Measured on a PC (not the badge)

- The LP core's own binary, run by `tools/lpsim.sh` over the whole song: 44800 blocks, every sample equal to the PC
  build's, 1296 notes. The stack goes 160 bytes deep.
- Instructions for a block: 21430 in the mean, 32313 at most (bar 52), of a budget of 116100 cycles. That is 18.5 % and
  27.8 % if every instruction took one cycle. They do not all: the load on the badge will be higher, how much is not known.
  The simulator has no peripherals, no waits for memory and not the real start-up.
- The music's peak is 0.81 of full scale, no clipping. Nobody has listened to it.
- The film was drawn at 6 pictures a second with the address and undefined-behaviour checks on: no report. Contact sheets were looked at for all scenes.

## First run on a badge

1. `appfs_list`: 13 free pages for the release build, 15 for the build with a log.
2. Claim, `appfs_install` of `build/tanmatsu/application.bin` as `com.annejan.nightshift`.
3. `/sd/thirdcore/autorun.txt`: `0 3 15 bench+shot 1.5` for the benches and a short part. Set `FILL_CPU` and the DMA's burst in main/hw.c from the result.
4. `0 56 15 shot 2,6,10,14,18,22,30,34,38,46,50,54`: the whole film. Look for gaps in the sound, late pictures and `lost` events.
5. `0 2 15 crash`: the LP core must stop by itself; then start any other app.
6. `0 2 15 twice`: the second pass must start with sound (the LP program is loaded again if it had gone to sleep).
7. Put the numbers here and in the README, look at the panel, listen at volume 60.

## Open questions

- Is the LP core fast enough with real memory waits, also for the echo in the HP RAM?
- Do the PPA, the DMA and the panel's scan-out leave each other enough PSRAM bandwidth?
- The colour order of the decoder's output (BGR element order, as Kingdoms uses it) and the direction of the screenshot's turn.
- Does the LP core keep running correctly through `ulp_lp_core_stop()` and a second load?
- Words on the brass (seconds 46 to 60) are readable on the PC, but pins pass behind them.

## Faults in the port kit

None found. Nothing of it ran, so this says little.

## Lessons for the skill

- An LP core program needs `ulp` and also `esp_driver_uart` in the main component's REQUIRES: `ulp_lp_core_lp_uart_shared.h` includes `driver/uart_wakeup.h`, and the build stops with "BUG: component_requirements.py". Source: main/CMakeLists.txt. Badge: no. Belongs: port-game/references/scaffold.md
- `CONFIG_ULP_COPROC_RESERVE_MEM=24576` links next to tpk_crashlog's records, which are RTC no-init data in the same LP RAM (4856 bytes in that section). Source: sdkconfigs/general, the section list of application.elf. Badge: no. Belongs: port-game/references/storage-memory.md
- An LP core binary can be tested without a badge: a simulator of 100 lines runs the .bin, compares it with a PC build of the same source and counts instructions. `memset` is in the LP ROM and must be supplied; the program is loaded 0x200 bytes into the LP RAM. Source: desktop/lpsim.c, tools/lpsim.sh. Badge: no. Belongs: port-game/references/diagnostics.md
- An RV32IMAC program of eight kinds of synth voices with filters and an echo takes about 21400 instructions for 64 stereo frames at 22050 Hz, 18.5 % of a 40 MHz core at one cycle each (simulated; the real load is not measured). Source: tools/lpsim.sh. Badge: no. Belongs: port-game/references/audio.md
- AppFS was full (0 pages of 64K free) with five ports and Graceloader, so a new app had no way onto the badge in an unattended night. Read `appfs_list` before the work is planned around a badge run. Source: appfs_list, 2026-12-25 03:07. Badge: yes. Belongs: port-game/references/shared-badge.md
