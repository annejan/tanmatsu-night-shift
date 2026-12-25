# Night Shift, on the Tanmatsu

A demo of two minutes and ten seconds for the Tanmatsu badge (ESP32-P4, no GPU). It is night. The two large
cores of the chip are in bed in the cellar. The small one, the low-power core that nobody asks for anything,
has the night shift: it plays all of the music.

**State:** version 1.0.0, in the badge's app repository as "Night Shift". It runs on the badge at 30 pictures a second, and the LP core is 29 % busy with the music.
NOTES.md has what was measured and how, and what was not tested.

| | |
|---|---|
| ![The house at night: a floor is a voice, a window is a 16th](docs/still-2.png) | ![The cellar: two cores in bed, one at work](docs/still-3.png) |
| ![The music box: every pin is a note](docs/still-4.png) | ![Falling asleep through a tunnel of quilts](docs/still-5.png) |
| ![Counting sheep](docs/still-6.png) | ![Morning](docs/still-7.png) |

Pictures made on a PC by the same code.

| Seconds | Picture |
|---|---|
| 0 | sky, moon and roofs; the title |
| 19 | the house: each floor is a voice of the music, each window a 16th note |
| 37 | the cellar |
| 46 | the music box: the pins are the notes that sound |
| 65 | a tunnel of quilts |
| 84 | the sheep |
| 102 | morning, up along the house to the sky; the names |
| 130 | a page with the run's numbers |

## Who does what

- **LP core**: the score, the sequencer, every voice, the filters and the echo (`lp/`). The HP cores double the
  sample rate and hand the samples to the codec (`main/band_hp.c`).
- **JPEG decoder**: all 14 pictures and cloths, some of them during the film.
- **AXI DMA**: the copy of the house behind everything.
- **PPA**: fill for the blinds and other large flat areas, blend for the fade and the words, and the turn to the panel.
- **JPEG encoder**: screenshots on the card (`S`).
- **The two HP cores**: snow, pins, tunnel, sheep and all small things.

## Build and run

- Get the code with its submodule: `git clone --recursive https://github.com/annejan/tanmatsu-night-shift`.
- Or take `nightshift-tanmatsu.bin` from the releases: `badgelink.sh appfs upload com.annejan.nightshift "Night Shift" 1 nightshift-tanmatsu.bin`.
- `make build DEVICE=tanmatsu` (ESP-IDF v6.0.2), `make install DEVICE=tanmatsu`, `make run DEVICE=tanmatsu`. `RELEASE=1` has no log, `TEST=1` is as small and logs to the card.
- `make -C desktop`: the same code on a PC. `desktop/shift FPS OUT.raw [FROM TO]` writes pictures, `desktop/wav OUT.wav` the music, `tools/sheet.sh` a sheet of pictures.
- `tools/lpsim.sh`: runs the LP core's binary in a small simulator and holds its samples against the PC build.

Keys: F1 plays it again, S takes a picture, the volume keys work, Esc leaves.

A run with nobody at the badge: a line in `/sd/thirdcore/autorun.txt`, see the top of `main/main.c`.

## Licence

MIT. The binary also has parts of tanmatsu-port-kit under BSD-2-Clause (`metadata/LICENSE`).
