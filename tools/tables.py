#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
# The LP core's two tables: a sine, and the phase step of each note at 22050 Hz. tools/tables.py > lp/tables.h
import math
print("// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer\n// SPDX-License-Identifier: MIT\n// Made by tools/tables.py.")
print("static const int16_t sine[256] = {" + ",".join(str(round(32767 * math.sin(2 * math.pi * i / 256))) for i in range(256)) + "};")
print("// of the notes 24 (C1) to 107 (B7), a whole turn is 2^32")
print("static const uint32_t steps[84] = {" + ",".join(str(round(2**32 * 440 * 2 ** ((n - 69) / 12) / 22050)) + "u" for n in range(24, 108)) + "};")
