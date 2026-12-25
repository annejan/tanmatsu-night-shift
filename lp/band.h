// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// What the LP core and the two HP cores share. The LP core (lp/band.c) plays the whole song: it reads the
// score, runs every voice and the echo, and puts finished stereo samples in `ring`, which is in the LP RAM.
// The HP cores only carry the samples to the codec, and read which notes were struck and when, for the
// pictures. The PC builds the same band.c (desktop/).
#pragma once
#include <stdint.h>
#define RATE 22050              // the LP core's samples a second; the HP side doubles it for the codec
#define BLOCK 64                // frames made at a time
#define RING 2048               // stereo frames, 93 ms
#define ROW_LONG (56 * BLOCK)   // the even 16ths are longer than the odd ones: the groove swings
#define ROW_SHORT (44 * BLOCK)
#define BAR_FRAMES (8 * (ROW_LONG + ROW_SHORT))   // 51200 frames: 2.322 s, 103.4 beats a minute
#define BARS 56                 // 130.0 s
#define ECHO 8192               // samples a side, in the HP cores' internal RAM

enum { V_KICK, V_SNARE, V_HAT, V_BASS, V_CHORD, V_ARP, V_BELL, V_TICK, VOICES };
enum { STATE_OFF, STATE_READY, STATE_PLAYS, STATE_GONE };       // GONE: nobody took samples for some seconds, the LP core went to sleep
enum { ASK_NOTHING, ASK_PLAY, ASK_QUIET };
typedef struct { uint32_t frame; uint8_t voice, note, loud, step; } band_event_t;     // frame: of the song
#define EVENTS 64
typedef struct {
    volatile uint32_t state;
    volatile uint32_t ask, ask_bar;             // written by the HP side; the LP core sets ask back to ASK_NOTHING when it has done it
    volatile uint32_t wr, rd;                   // frames put into the ring and taken from it, since the last ASK_PLAY
    volatile uint32_t first;                    // the song's frame that was number 0 of the ring
    volatile uint32_t events;                   // how many were written, ever
    volatile uint32_t blocks, busy, worst;      // blocks made; the LP core's cycles in them; the most for one block
    volatile uint32_t hz_cycles;                // its cycle counter, to measure its clock against the HP side's
    int16_t* echo;                              // 2 * ECHO samples in the HP cores' internal RAM, or 0: no echo. The LP core alone uses them
    band_event_t ev[EVENTS];
    int16_t ring[RING * 2];
} band_t;
