// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
// The HP side of the band: starts the LP core with its program (lp/band.c), carries its samples to the
// codec, and says where the music is and which notes were struck.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "../lp/band.h"
void  band_left(void);                      // logs what an earlier run left in the LP core: 3 is asleep by itself (STATE_GONE)
bool  band_init(void);                      // loads and starts the LP core, then the sound's task
void  band_play(int bar);                   // from the first beat of that bar; waits until there is sound
void  band_quiet(void);
void  band_stop(void);                      // before the way out: the LP core would run on through a restart
float band_time(void);                      // the film's clock: the place in the song that sounds now, seconds
void  band_events(float until, void (*f)(const band_event_t*));     // the notes up to that time that were not given yet
bool  band_sounds(void);
typedef struct { uint32_t gaps, blocks; float load, worst, mhz, lead_ms; uint32_t state, events, lost; } band_numbers_t;       // load, worst: of one LP core, 0 to 1; since the last call. lost: events that were overwritten before they were read
void  band_numbers(band_numbers_t* n);
