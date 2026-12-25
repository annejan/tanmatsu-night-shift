// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// "Night Shift", the song: 56 bars of 16 steps, in C. Written for this demo.
// 0-7 the night falls; 8-15 the house: drums and bass come in; 16-27 the porter: the tune; 28-43 the dream:
// a lullaby that is allowed its minor fourth chord; 44-51 the morning: the tune again, with all; 52-55 the end.
#define _ 0
enum { B_C4 = 60, Cs4, D4, Ds4, E4, F4, Fs4, G4, Gs4, A4, As4, B4, C5, Cs5, D5, Ds5, E5, F5, Fs5, G5, Gs5, A5, As5, B5, C6, Cs6, D6, Ds6, E6, F6, Fs6, G6, Gs6, A6 };
// ---- chords: four voices and a bass note ----
static const uint8_t chords[][5] = {
    {53, 57, 60, 64, 38},   // 0 Dm9
    {53, 57, 59, 64, 43},   // 1 G13
    {52, 55, 59, 62, 36},   // 2 Cmaj9
    {55, 58, 61, 64, 45},   // 3 A7 flat 9
    {57, 60, 64, 67, 41},   // 4 Fmaj9
    {56, 60, 62, 67, 41},   // 5 Fm6/9
    {55, 59, 62, 64, 36},   // 6 Cmaj9, higher
    {55, 59, 60, 64, 45},   // 7 Am9
    {56, 59, 62, 64, 40},   // 8 E7
};
static const uint8_t song_chord[BARS] = {
    0, 1, 2, 3, 0, 1, 2, 3,
    0, 1, 2, 3, 0, 1, 2, 3,
    0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 7, 8,
    4, 5, 6, 7, 4, 5, 6, 7, 4, 5, 6, 7, 4, 5, 8, 3,
    0, 1, 2, 3, 0, 1, 2, 3,
    0, 1, 2, 2};
// ---- who plays, a bit a voice ----
enum { P = 1 << V_CHORD, K = 1 << V_KICK, S = 1 << V_SNARE, H = 1 << V_HAT, B = 1 << V_BASS, A = 1 << V_ARP, L = 1 << V_BELL, T = 1 << V_TICK };
static const uint8_t song_plays[BARS] = {
    P | T, P | T, P | T | L, P | T | L, P | T | L, P | T | L, P | T | L, P | T | L,
    P | K | H, P | K | H, P | K | H | B, P | K | H | B, P | K | H | B | S, P | K | H | B | S, P | K | H | B | S | A, P | K | H | B | S | A,
    P | K | H | B | S | L, P | K | H | B | S | L, P | K | H | B | S | L, P | K | H | B | S | L, P | K | H | B | S | L, P | K | H | B | S | L, P | K | H | B | S | L, P | K | H | B | S | L,
    P | K | H | B | S | L | A, P | K | H | B | S | L | A, P | K | H | B | S | A, P | S | A,
    P | L, P | L, P | L, P | L, P | L | A, P | L | A, P | L | A, P | L | A,
    P | L | A | K | B | H, P | L | A | K | B | H, P | L | A | K | B | H, P | L | A | K | B | H, P | L | A | K | B | H | S, P | L | A | K | B | H | S, P | L | A | K | B | H | S, P | A | S,
    P | K | H | B | S | L | A, P | K | H | B | S | L | A, P | K | H | B | S | L | A, P | K | H | B | S | L | A, P | K | H | B | S | L | A, P | K | H | B | S | L | A, P | K | H | B | S | L | A, P | K | H | B | S | L | A,
    P | L | T | B, P | L | T | B, P | L | T | B, P | T};
// ---- drums and bass: a digit a step is how loud ----
static const char kick_[2][17] = {"9.....4.8.......", "9.....4.8..5...3"};
static const char snare_[2][17] = {"....8.......8..2", "....8..2....8.3."};
static const char hat_[2][17] = {"5.3.6.3.5.3.6.32", "5.336.3.5.3.6.53"};
static const char dream_kick[17] = "8.........5.....", dream_snare[17] = "........7.......", dream_hat[17] = "3...4...3...4...";
static const char tick_[17] = "8...4...7...4...";
// the bass: 1 the root, 5 its fifth, 8 its octave, 7 the note under it
static const char bass_[2][17] = {"1.....1.5..8..7.", "1..1..8...5.1.7."};
static const char dream_bass[17] = "1.......5.......";
// ---- the arpeggio: which of the chord's four voices, an octave up ----
static const char arp_[2][17] = {"0123212301232123", "0.2.1.3.2.3.1.2."};
// ---- the tune, 8 bars ----
static const uint8_t tune[8][16] = {
    {E5, _, _, D5, _, _, A4, _, C5, _, _, _, _, _, A4, _},
    {B4, _, _, D5, _, _, E5, _, _, _, _, _, G5, _, E5, _},
    {D5, _, _, B4, _, _, G4, _, _, _, _, _, A4, _, B4, _},
    {Cs5, _, _, E5, _, _, As5, _, A5, _, _, _, G5, _, E5, _},
    {F5, _, _, E5, _, _, D5, _, A5, _, _, _, _, _, F5, _},
    {E5, _, _, D5, _, _, B4, _, D5, _, _, _, _, _, _, _},
    {G5, _, _, _, D5, _, B4, _, E5, _, _, _, _, _, D5, _},
    {Cs5, _, _, _, As4, _, _, _, A4, _, _, _, _, _, _, _}};
// ---- the lullaby, 4 bars and their other ending ----
static const uint8_t lullaby[8][16] = {
    {C6, _, _, _, A5, _, G5, _, A5, _, _, _, E5, _, _, _},
    {C6, _, _, _, Gs5, _, G5, _, Gs5, _, _, _, D5, _, _, _},
    {B5, _, _, _, G5, _, E5, _, G5, _, _, _, D5, _, E5, _},
    {C6, _, B5, _, A5, _, _, _, E5, _, _, _, G5, _, _, _},
    {A5, _, _, _, C6, _, D6, _, E6, _, _, _, C6, _, _, _},
    {D6, _, _, _, C6, _, Gs5, _, G5, _, _, _, F5, _, _, _},
    {E5, _, G5, _, B5, _, D6, _, B5, _, _, _, G5, _, _, _},
    {A5, _, _, _, G5, _, E5, _, C5, _, _, _, _, _, _, _}};
static const uint8_t last[16] = {E5, _, _, _, D5, _, _, _, B4, _, _, _, G4, _, _, _};
#undef _
