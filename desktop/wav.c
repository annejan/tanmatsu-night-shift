// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
// The LP core's band on a PC: wav OUT.wav [BAR BARS]. 22050 Hz stereo, as the LP core makes it. stderr: every event.
#include <stdio.h>
#include <stdlib.h>
#include "../lp/band.h"
extern band_t band; void band_start(uint32_t); void band_make(int16_t*);
int main(int n, char** a) {
    static int16_t echo[ECHO * 2]; band.echo = echo; const int from = n > 2 ? atoi(a[2]) : 0, bars = n > 3 ? atoi(a[3]) : BARS; const uint32_t bytes = (uint32_t)bars * BAR_FRAMES * 4;
    FILE* f = fopen(a[1], "wb"); if (!f) return 1;
    const uint32_t h[11] = {0x46464952, 36 + bytes, 0x45564157, 0x20746d66, 16, 2 << 16 | 1, RATE, RATE * 4, 16 << 16 | 4, 0x61746164, bytes}; fwrite(h, 4, 11, f);
    band_start((uint32_t)from); uint32_t seen = 0; int16_t b[BLOCK * 2];
    for (int i = 0; i < bars * BAR_FRAMES / BLOCK; i++) { band_make(b); fwrite(b, 4, BLOCK, f); for (; seen < band.events; seen++) { const band_event_t* e = &band.ev[seen % EVENTS]; if (n > 4) fprintf(stderr, "%u %d %d %d\n", (unsigned)e->frame, e->voice, e->note, e->loud); } }
    return fclose(f);
}
