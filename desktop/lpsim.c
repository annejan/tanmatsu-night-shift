// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Runs the LP core's own binary (RV32IMAC) on a PC, without a badge: lpsim BAND.bin MAIN STACK BAND MEMSET [BARS]
// (the four addresses in hex, from nm: tools/lpsim.sh does it). It plays the HP side: asks for the song,
// takes blocks from the ring, and holds each sample against the PC build of the same source. It counts
// instructions, which is NOT the cycle count: the core's waits for memory, jumps and multiplications are not in it.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include "../lp/band.h"
extern band_t band; void band_start(uint32_t); void band_make(int16_t*);
#define LP 0x50108000u              // the program begins 0x200 bytes in (_rtc_ulp_memory_start)
#define HP 0x4ff40000u
typedef struct { uint32_t state, ask, ask_bar, wr, rd, first, events, blocks, busy, worst, hz, echo; band_event_t ev[EVENTS]; int16_t ring[RING * 2]; } lp_band_t;     // band_t with 32-bit pointers
static uint8_t lp[32768], hp[ECHO * 4]; static uint32_t x[32], pc; static uint64_t count, loads, stores, taken, muls;
static uint8_t* at(uint32_t a, uint32_t n) { if (a >= LP && a + n <= LP + sizeof lp) return lp + (a - LP); if (a >= HP && a + n <= HP + sizeof hp) return hp + (a - HP); fprintf(stderr, "address %08x at pc %08x: not the LP RAM, not the echo\n", a, pc); exit(1); }
static uint32_t rd(uint32_t a, int n) { uint32_t v = 0; if (a & (uint32_t)(n - 1)) { fprintf(stderr, "crooked read %08x at %08x\n", a, pc); exit(1); } memcpy(&v, at(a, (uint32_t)n), (size_t)n); loads++; return v; }
static void wr(uint32_t a, uint32_t v, int n) { if (a & (uint32_t)(n - 1)) { fprintf(stderr, "crooked write %08x at %08x\n", a, pc); exit(1); } memcpy(at(a, (uint32_t)n), &v, (size_t)n); stores++; }
static void bad(uint32_t i) { fprintf(stderr, "instruction %08x at %08x is not known here\n", i, pc); exit(1); }
#define S(v, b) ((int32_t)((uint32_t)(v) << (32 - (b))) >> (32 - (b)))
#define B(i, h, l) ((i) >> (l) & ((1u << ((h) - (l) + 1)) - 1))
static void go(int32_t off) { pc += (uint32_t)off; taken++; }
static void step16(uint32_t i) {
    const uint32_t r = B(i, 11, 7), r2 = B(i, 6, 2), a = 8 + B(i, 9, 7), b = 8 + B(i, 4, 2); const int32_t im = S(B(i, 12, 12) << 5 | r2, 6); uint32_t n = pc + 2;
    const int32_t j = S(B(i, 12, 12) << 11 | B(i, 11, 11) << 4 | B(i, 10, 9) << 8 | B(i, 8, 8) << 10 | B(i, 7, 7) << 6 | B(i, 6, 6) << 7 | B(i, 5, 3) << 1 | B(i, 2, 2) << 5, 12), br = S(B(i, 12, 12) << 8 | B(i, 11, 10) << 3 | B(i, 6, 5) << 6 | B(i, 4, 3) << 1 | B(i, 2, 2) << 5, 9);
    const uint32_t lw = B(i, 12, 10) << 3 | B(i, 6, 6) << 2 | B(i, 5, 5) << 6;
    switch ((i & 3) << 3 | B(i, 15, 13)) {
        case 0: { const uint32_t u = B(i, 12, 11) << 4 | B(i, 10, 7) << 6 | B(i, 6, 6) << 2 | B(i, 5, 5) << 3; if (!u) bad(i); x[b] = x[2] + u; break; }
        case 2: x[b] = rd(x[a] + lw, 4); break;
        case 6: wr(x[a] + lw, x[b], 4); break;
        case 8: x[r] += (uint32_t)im; break;
        case 9: x[1] = n; go(j); return;
        case 10: x[r] = (uint32_t)im; break;
        case 11: if (r == 2) x[2] += (uint32_t)S(B(i, 12, 12) << 9 | B(i, 6, 6) << 4 | B(i, 5, 5) << 6 | B(i, 4, 3) << 7 | B(i, 2, 2) << 5, 10); else x[r] = (uint32_t)im << 12; break;
        case 12: switch (B(i, 11, 10)) { case 0: x[a] >>= r2; break; case 1: x[a] = (uint32_t)((int32_t)x[a] >> r2); break; case 2: x[a] &= (uint32_t)im; break; default: if (i >> 12 & 1) bad(i); switch (B(i, 6, 5)) { case 0: x[a] -= x[b]; break; case 1: x[a] ^= x[b]; break; case 2: x[a] |= x[b]; break; default: x[a] &= x[b]; } } break;
        case 13: go(j); return;
        case 14: if (!x[a]) { go(br); return; } break;
        case 15: if (x[a]) { go(br); return; } break;
        case 16: x[r] <<= r2; break;
        case 18: x[r] = rd(x[2] + (B(i, 12, 12) << 5 | B(i, 6, 4) << 2 | B(i, 3, 2) << 6), 4); break;
        case 20: if (!r2) { if (!r) bad(i); const uint32_t t = x[r]; if (i >> 12 & 1) x[1] = n; pc = t & ~1u; taken++; return; } x[r] = (i >> 12 & 1 ? x[r] : 0) + x[r2]; break;
        case 22: wr(x[2] + (B(i, 12, 9) << 2 | B(i, 8, 7) << 6), x[r2], 4); break;
        default: bad(i);
    }
    pc = n;
}
static void step32(uint32_t i) {
    const uint32_t d = B(i, 11, 7), f = B(i, 14, 12), a = x[B(i, 19, 15)], b = x[B(i, 24, 20)], n = pc + 4; const int32_t im = (int32_t)i >> 20; uint32_t v = 0;
    switch (i & 127) {
        case 0x37: v = i & 0xfffff000; break;
        case 0x17: v = pc + (i & 0xfffff000); break;
        case 0x6f: x[d] = d ? n : 0; go(S(B(i, 31, 31) << 20 | B(i, 19, 12) << 12 | B(i, 20, 20) << 11 | B(i, 30, 21) << 1, 21)); return;
        case 0x67: x[d] = d ? n : 0; pc = (a + (uint32_t)im) & ~1u; taken++; return;
        case 0x63: { const int t = f == 0 ? a == b : f == 1 ? a != b : f == 4 ? (int32_t)a < (int32_t)b : f == 5 ? (int32_t)a >= (int32_t)b : f == 6 ? a < b : a >= b; if (t) { go(S(B(i, 31, 31) << 12 | B(i, 7, 7) << 11 | B(i, 30, 25) << 5 | B(i, 11, 8) << 1, 13)); return; } pc = n; return; }
        case 0x03: { const uint32_t p = a + (uint32_t)im; v = f == 0 ? (uint32_t)S(rd(p, 1), 8) : f == 1 ? (uint32_t)S(rd(p, 2), 16) : f == 2 ? rd(p, 4) : f == 4 ? rd(p, 1) : rd(p, 2); break; }
        case 0x23: wr(a + (uint32_t)S(B(i, 31, 25) << 5 | d, 12), b, 1 << f); pc = n; return;
        case 0x13: case 0x33: {
            const int reg = i >> 5 & 1; const uint32_t o = reg ? b : (uint32_t)im;
            if (reg && i >> 25 == 1) { muls++; const int64_t sa = (int32_t)a, sb = (int32_t)b; switch (f) { case 0: v = a * b; break; case 1: v = (uint32_t)((uint64_t)(sa * sb) >> 32); break; case 2: v = (uint32_t)((uint64_t)(sa * (int64_t)(uint64_t)b) >> 32); break; case 3: v = (uint32_t)((uint64_t)a * b >> 32); break;
                case 4: v = !b ? ~0u : (uint32_t)(sa / sb); break; case 5: v = !b ? ~0u : a / b; break; case 6: v = !b ? a : (uint32_t)(sa % sb); break; default: v = !b ? a : a % b; } break; }
            switch (f) { case 0: v = reg && i >> 30 & 1 ? a - o : a + o; break; case 1: v = a << (o & 31); break; case 2: v = (int32_t)a < (int32_t)o; break; case 3: v = a < o; break; case 4: v = a ^ o; break; case 5: v = i >> 30 & 1 ? (uint32_t)((int32_t)a >> (o & 31)) : a >> (o & 31); break; case 6: v = a | o; break; default: v = a & o; } break; }
        case 0x0f: break;
        case 0x73: if (f == 2 && !B(i, 19, 15)) { v = (uint32_t)count; break; } bad(i); break;       // a counter register: the instructions so far
        default: bad(i);
    }
    if (d) x[d] = v;
    pc = n;
}
int main(int n, char** v) {
    if (n < 6) return 2;
    FILE* f = fopen(v[1], "rb"); if (!f || !fread(lp + 0x200, 1, sizeof lp - 0x200, f)) return 2; fclose(f);
    const uint32_t bars = n > 6 ? (uint32_t)atoi(v[6]) : BARS; pc = (uint32_t)strtoul(v[2], 0, 16); x[2] = (uint32_t)strtoul(v[3], 0, 16); lp_band_t* b = (lp_band_t*)at((uint32_t)strtoul(v[4], 0, 16), sizeof *b);
    b->echo = HP; b->ask = ASK_PLAY; static int16_t echo[ECHO * 2], want[BLOCK * 2]; band.echo = echo; band_start(0); uint32_t got = 0, low = x[2], blocks = 0, worst_at = 0, worst = 0; uint64_t wrong = 0;
    const uint32_t clear = (uint32_t)strtoul(v[5], 0, 16);      // memset is in the LP core's ROM, which is not here
    while (got < bars * BAR_FRAMES) {
        if (pc == clear) { memset(at(x[10], x[12]), (int)x[11], x[12]); pc = x[1]; continue; }
        const uint16_t h = (uint16_t)(lp[pc - LP] | lp[pc - LP + 1] << 8); if (pc < LP || pc >= LP + sizeof lp) { fprintf(stderr, "ran away to %08x\n", pc); return 1; }
        count++; if ((h & 3) == 3) step32(h | (uint32_t)(lp[pc - LP + 2] | lp[pc - LP + 3] << 8) << 16); else step16(h);
        x[0] = 0; if (x[2] < low) low = x[2];
        if (b->blocks != blocks) { blocks = b->blocks; if (b->worst > worst) { worst = b->worst; worst_at = got; }
            band_make(want); if (memcmp(want, b->ring + got % RING * 2, sizeof want) && !wrong++) fprintf(stderr, "the first block that differs: frame %u\n", got); got += BLOCK; b->rd = got; }
    }
    const double each = 40e6 * BLOCK / RATE, k = (double)blocks;
    printf("%u blocks, %llu not as on the PC; %u notes here, %u there; the stack went %u bytes deep\n", blocks, (unsigned long long)wrong, b->events, band.events, (uint32_t)strtoul(v[3], 0, 16) - low);
    printf("instructions a block: mean %.0f, the most %u (bar %.2f); the budget is %.0f cycles: %.1f %% and %.1f %% if each took one cycle\n", b->busy / k, worst, (double)worst_at / BAR_FRAMES, each, 100.0 * b->busy / k / each, 100.0 * worst / each);
    printf("a block, the waiting loop included: %.0f loads, %.0f stores, %.0f jumps taken, %.0f multiplications\n", loads / k, stores / k, taken / k, muls / k);
    return wrong != 0;
}
