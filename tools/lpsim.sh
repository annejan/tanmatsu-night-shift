#!/bin/sh
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: CC0-1.0
# The LP core's binary of the last build, run on the PC (desktop/lpsim.c): tools/lpsim.sh [BARS]
cd "$(dirname "$0")/.." || exit 1; d=build/tanmatsu/esp-idf/main/ulp_band; nm=$(ls ~/.espressif/tools/riscv32-esp-elf/*/riscv32-esp-elf/bin/riscv32-esp-elf-nm | tail -1)
at() { "$nm" $d/ulp_band.elf | awk -v n="$1" '$3 == n { print $1 }'; }
make -s -C desktop lpsim && desktop/lpsim $d/ulp_band.bin "$(at main)" "$(at __stack_top)" "$(at band)" "$(at memset)" "$@"
