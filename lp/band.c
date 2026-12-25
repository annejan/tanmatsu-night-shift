// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The band: runs on the ESP32-P4's third core, the low-power one (RV32IMAC, 40 MHz from the crystal, no
// cache, no FPU), out of the 32 KB LP RAM. The score (score.h), the sequencer, eight kinds of voices, the
// filters and the echo are all here; no HP core makes a sample. It works in blocks of 64 frames at
// 22050 Hz: 2.9 ms, which is 116100 of its cycles.
//
// It stays ahead of the codec by a full ring (93 ms) and then waits. When nobody takes samples for some
// seconds, the app is gone (a crash, or a restart into the launcher): the LP core then goes to sleep for
// good. Until then it writes nothing but its cycle counter, because the ring is full. This matters: a
// restart of the HP cores does not stop the LP core, and the next app owns this memory.
#pragma GCC optimize("O2")
#include "band.h"
#include "tables.h"
#include "score.h"
#ifdef PC
#define cycles() 0u
#define FENCE()
#else
#include "ulp_lp_core_utils.h"
#define cycles() ulp_lp_core_get_cpu_cycles()
#define FENCE() __asm__ volatile("fence" ::: "memory")
#endif

band_t band;

static uint32_t pos;                    // the song's frame that is made next
static uint32_t row_left;               // frames until the next step
static int bar, step;
static uint32_t noise = 0x1234567;
static int32_t mix[BLOCK * 2], send[BLOCK];

// ---- the voices ----
static struct { uint32_t ph[8], inc[8]; int32_t l1, l2, r1, r2, gain, want, lfo; } pad;
static struct { uint32_t ph; int32_t e, pitch; } kick;
static struct { uint32_t ph; int32_t e, tone, lp; } snare;
static struct { int32_t e, was; int fall; } hat;
static struct { uint32_t ph, inc; int32_t e, lp, lp2, cut, loud; } bass;
static struct { uint32_t ph, inc; int32_t e, lp, pan; } arp[3];
static struct { uint32_t ph, mod, inc; int32_t e, m, pan; } bell[4];
static struct { uint32_t ph; int32_t e; } tick;
static int arp_at, bell_at, duck, echo_at, filt[2];

static void event(int voice, int note, int loud) {
    band_event_t* e = &band.ev[band.events % EVENTS];
    e->frame = pos; e->voice = (uint8_t)voice; e->note = (uint8_t)note; e->loud = (uint8_t)loud; e->step = (uint8_t)step;
    FENCE(); band.events = band.events + 1;
}
static uint32_t inc_of(int note) { return steps[note < 24 ? 0 : note > 107 ? 83 : note - 24]; }
static int digit(char c) { return c == '.' ? 0 : c - '0'; }
static void bell_on(int note, int loud) {
    const int i = bell_at++ & 3; bell[i].ph = 0; bell[i].mod = 0; bell[i].inc = inc_of(note); bell[i].e = loud << 26; bell[i].m = loud << 26; bell[i].pan = (note * 37 & 63) + 96;
    event(V_BELL, note, loud);
}
static void on_step(void) {
    const uint8_t* c = chords[song_chord[bar]]; const int who = song_plays[bar], odd = bar & 1; const int dream = bar >= 28 && bar < 44; int k;
    if (!step) {
        // two saws a voice, a little apart: the first four go left, the other four right
        for (int i = 0; i < 4; i++) { const uint32_t n = inc_of(c[i]); pad.inc[i] = n - (n >> 8); pad.inc[i + 4] = n + (n >> 8) + (n >> 10); }
        pad.want = who & P ? (bar == BARS - 1 ? 0 : dream ? 13000 : bar < 8 || bar > 51 ? 15000 : 9500) : 0;
        event(V_CHORD, c[0], 6);
    }
    if (who & K && (k = digit((dream ? dream_kick : kick_[odd])[step]))) { kick.ph = 0; kick.e = k << 26; kick.pitch = 1 << 24; duck = k << 11; event(V_KICK, 0, k); }
    if (who & S) {
        k = digit((dream ? dream_snare : snare_[odd])[step]);
        if ((bar == 27 || bar == 43) && step >= 8) k = 2 + (step - 8) * 3 / 4;                      // a roll into the next part
        if (k) { snare.e = k << 26; snare.tone = k << 26; snare.ph = 0; event(V_SNARE, 0, k); }
    }
    if (who & H && (k = digit((dream ? dream_hat : hat_[odd])[step]))) { hat.e = k << 26; hat.fall = step == 14 && odd ? 11 : 9; event(V_HAT, 0, k); }
    if (who & T && (k = digit(tick_[step]))) { tick.ph = 0; tick.e = k << 26; event(V_TICK, step & 8 ? 1 : 0, k); }
    if (who & B) {
        const char b = bar > 51 ? (step ? '.' : '1') : (dream ? dream_bass : bass_[odd])[step];
        if (b != '.') {
            const int root = c[4], next = chords[song_chord[bar + 1 < BARS ? bar + 1 : bar]][4], n = b == '1' ? root : b == '5' ? root + 7 : b == '8' ? root + 12 : next - 1;
            bass.inc = inc_of(n); bass.e = 1 << 30; bass.cut = 15000; event(V_BASS, n, 7);
        }
    }
    if (who & A) {
        const char a = arp_[dream ? 1 : 0][step];
        if (a != '.') { const int i = arp_at++ % 3, n = c[a - '0'] + (dream ? 24 : 12); arp[i].ph = 0; arp[i].inc = inc_of(n); arp[i].e = (step & 3 ? 5 : 8) << 26; arp[i].pan = step & 1 ? 200 : 56; event(V_ARP, n, step & 3 ? 5 : 8); }
    }
    if (who & L) {
        const uint8_t* m = bar > 51 ? last : dream ? lullaby[bar - 28 & 7] : tune[bar & 7];
        if (bar < 8 && step > 7 && !odd) m = 0;                                                     // at first the tune has holes in it
        if (m && m[step]) bell_on(m[step], step ? 6 : 8);
        if (m && m[step] && dream && bar >= 36 && !(step & 7)) bell_on(m[step] - 12, 4);
    }
}
static void start(uint32_t at) {        // the first bar to play
    bar = (int)at % BARS; step = 0; pos = (uint32_t)bar * BAR_FRAMES; row_left = 0;
    for (int i = 0; i < 4; i++) bell[i].e = 0;
    for (int i = 0; i < 3; i++) arp[i].e = 0;
    for (int i = 0; i < 8; i++) pad.ph[i] = (uint32_t)i * 0x2f3a5c71u;
    kick.e = snare.e = snare.tone = hat.e = bass.e = tick.e = 0; pad.gain = 0; duck = 0; echo_at = 0; pad.lfo = 0;
    if (band.echo) for (int i = 0; i < ECHO * 2; i++) band.echo[i] = 0;
}
static inline int32_t fall(int32_t e, int k) { return e - (e >> k); }
static inline int32_t clip(int32_t x) { return x > 32767 ? 32767 : x < -32768 ? -32768 : x; }

static void make(int16_t* out) {
    if (!row_left) { on_step(); row_left = step & 1 ? ROW_SHORT : ROW_LONG; if (++step == 16) { step = 0; if (++bar == BARS) bar = 0; } }
    for (int i = 0; i < BLOCK; i++) { mix[i * 2] = mix[i * 2 + 1] = 0; send[i] = 0; }

    // The pad: eight saws through two filters. The kick pushes it down for a moment.
    const int dream = bar >= 28 && bar < 44; pad.lfo++; const int swing = sine[pad.lfo >> 4 & 255] >> 4, cut = (bar >= 44 && bar < 52 ? 13000 : bar < 8 ? 5000 + (bar << 9) : dream ? 7500 : 9000) + swing;
    duck -= duck >> 5; pad.gain += (pad.want - pad.gain) >> 6;
    const int32_t g = pad.gain * (32768 - duck) >> 15;
    for (int side = 0; side < 2; side++) {
        uint32_t a = pad.ph[side * 4], b = pad.ph[side * 4 + 1], c = pad.ph[side * 4 + 2], d = pad.ph[side * 4 + 3];
        const uint32_t ia = pad.inc[side * 4], ib = pad.inc[side * 4 + 1], ic = pad.inc[side * 4 + 2], id = pad.inc[side * 4 + 3];
        int32_t l1 = side ? pad.r1 : pad.l1, l2 = side ? pad.r2 : pad.l2; int32_t* m = mix + side;
        for (int i = 0; i < BLOCK; i++, m += 2) {
            const int32_t s = ((int32_t)a >> 18) + ((int32_t)b >> 18) + ((int32_t)c >> 18) + ((int32_t)d >> 18); a += ia; b += ib; c += ic; d += id;
            l1 += (s - l1) * cut >> 15; l2 += (l1 - l2) * cut >> 15; *m = l2 * g >> 15;
        }
        pad.ph[side * 4] = a; pad.ph[side * 4 + 1] = b; pad.ph[side * 4 + 2] = c; pad.ph[side * 4 + 3] = d;
        if (side) { pad.r1 = l1; pad.r2 = l2; } else { pad.l1 = l1; pad.l2 = l2; }
    }
    if (bass.e > 1 << 16) {     // a saw and a square under it, through a filter that closes. The badge's speaker has nothing under 300 Hz: it lives on the overtones
        uint32_t ph = bass.ph; const uint32_t inc = bass.inc; int32_t lp = bass.lp, l2 = bass.lp2, e = bass.e; const int32_t f = 2600 + bass.cut; bass.cut -= bass.cut >> 6;
        for (int i = 0; i < BLOCK; i++) {
            const int32_t s = ((int32_t)ph >> 17) + ((ph & 0x80000000u) ? 6000 : -6000); ph += inc;
            lp += (s - lp) * f >> 15; l2 += (lp - l2) * f >> 15; const int32_t v = l2 * (e >> 16) >> 14; e = fall(e, 13); mix[i * 2] += v; mix[i * 2 + 1] += v;
        }
        bass.ph = ph; bass.lp = lp; bass.lp2 = l2; bass.e = e;
    }
    if (kick.e > 1 << 16) {
        uint32_t ph = kick.ph; int32_t e = kick.e, p = kick.pitch;
        for (int i = 0; i < BLOCK; i++) {
            ph += 9500000u + ((uint32_t)p << 2) + ((uint32_t)p); p = fall(p, 8); const int32_t v = sine[ph >> 24] * (e >> 16) >> 14; e = fall(e, 11); mix[i * 2] += v; mix[i * 2 + 1] += v;
        }
        kick.ph = ph; kick.e = e; kick.pitch = p;
    }
    if (snare.e > 1 << 16) {
        uint32_t ph = snare.ph, n = noise; int32_t e = snare.e, t = snare.tone, lp = snare.lp;
        for (int i = 0; i < BLOCK; i++) {
            n = n * 1664525u + 1013904223u; const int32_t w = (int32_t)n >> 17; lp += (w - lp) >> 1; ph += 38000000u;
            const int32_t v = ((lp * (e >> 16)) >> 14) + (sine[ph >> 24] * (t >> 16) >> 16); e = fall(e, 10); t = fall(t, 9); mix[i * 2] += v; mix[i * 2 + 1] += v; send[i] += v >> 3;
        }
        noise = n; snare.ph = ph; snare.e = e; snare.tone = t; snare.lp = lp;
    }
    if (hat.e > 1 << 16) {
        uint32_t n = noise; int32_t e = hat.e, was = hat.was; const int k = hat.fall;
        for (int i = 0; i < BLOCK; i++) { n = n * 1664525u + 1013904223u; const int32_t w = (int32_t)n >> 18, v = (w - was) * (e >> 16) >> 14; was = w; e = fall(e, k); mix[i * 2] += v; mix[i * 2 + 1] += v >> 1; }
        noise = n; hat.e = e; hat.was = was;
    }
    if (tick.e > 1 << 14) {     // a clock on the wall
        uint32_t ph = tick.ph; int32_t e = tick.e; const uint32_t inc = step & 8 ? 340000000u : 430000000u;
        for (int i = 0; i < BLOCK; i++) { ph += inc; const int32_t v = sine[ph >> 24] * (e >> 16) >> 15; e = fall(e, 7); mix[i * 2] += v >> 1; mix[i * 2 + 1] += v; send[i] += v >> 2; }
        tick.ph = ph; tick.e = e;
    }
    for (int k = 0; k < 3; k++) if (arp[k].e > 1 << 16) {       // a thin pulse
        uint32_t ph = arp[k].ph; const uint32_t inc = arp[k].inc; int32_t e = arp[k].e, lp = arp[k].lp; const int32_t r = arp[k].pan, l = 256 - r;
        for (int i = 0; i < BLOCK; i++) {
            const int32_t s = ph < 0x50000000u ? 5200 : -2600; ph += inc; lp += (s - lp) >> 2; const int32_t v = lp * (e >> 16) >> 14; e = fall(e, 11);
            mix[i * 2] += v * l >> 8; mix[i * 2 + 1] += v * r >> 8; send[i] += v >> 1;
        }
        arp[k].ph = ph; arp[k].e = e; arp[k].lp = lp;
    }
    for (int k = 0; k < 4; k++) if (bell[k].e > 1 << 16) {      // the music box: one sine bends another
        uint32_t ph = bell[k].ph, mo = bell[k].mod; const uint32_t inc = bell[k].inc, im = inc * 4 + (inc >> 6); int32_t e = bell[k].e, m = bell[k].m; const int32_t r = bell[k].pan, l = 256 - r;
        for (int i = 0; i < BLOCK; i++) {
            mo += im; ph += inc; const int32_t b = sine[mo >> 24] * (m >> 16); int32_t v = sine[(ph + ((uint32_t)b << 1)) >> 24] * (e >> 16) >> 15; v += v >> 1; m = fall(m, 11); e = fall(e, 13);
            mix[i * 2] += v * l >> 8; mix[i * 2 + 1] += v * r >> 8; send[i] += v >> 1;
        }
        bell[k].ph = ph; bell[k].mod = mo; bell[k].e = e; bell[k].m = m;
    }
    { uint32_t n = noise; if ((n = n * 1664525u + 1013904223u) >> 25 == 7) { mix[14] += 1500; mix[17] -= 1100; } if (n >> 24 == 9) mix[41] += 2000; noise = n; }       // dust on the record

    // The echo goes from one side to the other. Its memory is the HP cores' RAM: 0.33 s back is three 16ths.
    int16_t* e = band.echo; const int far = ROW_LONG * 2 + ROW_SHORT - 2560; int at = echo_at;
    if (e) for (int i = 0; i < BLOCK; i++) {
        const int from = (at - far) & (ECHO - 1); const int32_t a = e[from], b = e[ECHO + from];
        filt[0] += (send[i] + (b * 13 >> 5) - filt[0]) >> 1; filt[1] += (a - filt[1]) >> 1;
        e[at] = (int16_t)clip(filt[0]); e[ECHO + at] = (int16_t)clip(filt[1]); mix[i * 2] += a; mix[i * 2 + 1] += b; at = (at + 1) & (ECHO - 1);
    }
    echo_at = at;
    for (int i = 0; i < BLOCK * 2; i++) {       // round off the peaks, then put it in the ring
        int32_t x = mix[i], y = x < 0 ? -x : x;
        if (y > 20000) { y = 20000 + ((y - 20000) >> 1); if (y > 26000) y = 26000 + ((y - 26000) >> 2); if (y > 32700) y = 32700; x = x < 0 ? -y : y; }
        out[i] = (int16_t)x;
    }
    pos += BLOCK; if (pos >= BARS * BAR_FRAMES) pos = 0; row_left -= BLOCK;
}
#ifdef PC
void band_start(uint32_t at) { start(at); }
void band_make(int16_t* out) { make(out); }
#else
int main(void) {
    uint32_t idle = cycles(); bool plays = false; band.state = STATE_READY;
    for (;;) {
        const uint32_t now = cycles(); band.hz_cycles = now;
        if (band.ask == ASK_PLAY) { start(band.ask_bar); band.wr = 0; band.rd = 0; band.first = pos; plays = true; band.state = STATE_PLAYS; FENCE(); band.ask = ASK_NOTHING; idle = cycles(); }
        else if (band.ask == ASK_QUIET) { plays = false; band.state = STATE_READY; band.ask = ASK_NOTHING; idle = now; }
        if (plays && band.wr - band.rd <= RING - BLOCK) {
            make(&band.ring[(band.wr % RING) * 2]); FENCE(); band.wr = band.wr + BLOCK;
            const uint32_t took = cycles() - now; band.busy = band.busy + took; if (took > band.worst) band.worst = took; band.blocks = band.blocks + 1; idle = now;
        } else {
            if (now - idle > 120000000u) { band.state = STATE_GONE; ulp_lp_core_stop_lp_core(); }       // 3 s: nobody listens
            for (volatile int i = 0; i < 40; i++) {}        // the HP cores want this memory too
        }
    }
}
#endif
