// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
// The P4's machines that the film uses (src/demo.h has the calls it makes): see hw.c.
#pragma once
#include "../src/demo.h"
bool hw_init(void);
void hw_bench(void);            // what each costs next to the CPU: log lines "BENCH ..."
// The panel's picture (480x800, a quarter turn) turned the right way up by the PPA, packed by the hardware JPEG encoder, into a file. Not while the film runs: it takes its time.
bool hw_shot(const uint16_t* panel, const char* name);
