// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
// The score as pins: the notes that are still to come, for the picture of the cylinder. The LP core reads the
// same score.h; nothing here makes a sound.
#include "demo.h"
#pragma GCC diagnostic ignored "-Wunused-const-variable"
#pragma GCC diagnostic ignored "-Wunused-variable"
#undef W
#undef H
#include "../lp/score.h"
int pins_at(int bar, int step, pin_t* o) {
    if (bar < 0 || bar >= BARS) return 0;
    const int who = song_plays[bar], odd = bar & 1, dream = bar >= 28 && bar < 44; int n = 0; const uint8_t* c = chords[song_chord[bar]];
    #define DIGIT(s) ((s)[step] == '.' ? 0 : (s)[step] - '0')
    int k;
    if (who & K && (k = DIGIT(dream ? dream_kick : kick_[odd]))) o[n++] = (pin_t){V_KICK, 0, (uint8_t)k};
    if (who & S && (k = DIGIT(dream ? dream_snare : snare_[odd]))) o[n++] = (pin_t){V_SNARE, 0, (uint8_t)k};
    if (who & H && (k = DIGIT(dream ? dream_hat : hat_[odd]))) o[n++] = (pin_t){V_HAT, 0, (uint8_t)k};
    if (who & B && bar < 52) { const char b = (dream ? dream_bass : bass_[odd])[step]; if (b != '.') o[n++] = (pin_t){V_BASS, (uint8_t)(c[4] + (b == '5' ? 7 : b == '8' ? 12 : b == '7' ? -1 : 0)), 7}; }
    if (who & A) { const char a = arp_[dream ? 1 : 0][step]; if (a != '.') o[n++] = (pin_t){V_ARP, (uint8_t)(c[a - '0'] + (dream ? 24 : 12)), 5}; }
    if (who & L) { const uint8_t* m = bar > 51 ? last : dream ? lullaby[bar - 28 & 7] : tune[bar & 7]; if (m[step]) o[n++] = (pin_t){V_BELL, m[step], 7}; }
    return n;
}
