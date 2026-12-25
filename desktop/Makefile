# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: CC0-1.0
FLAGS = -O2 -g $(SAN) -DPC -ffast-math -fno-finite-math-only -Wall -Wextra -Wno-misleading-indentation -Wno-parentheses
all: wav shift
wav: wav.c ../lp/band.c $(wildcard ../lp/*.h)
	$(CC) $(FLAGS) -o $@ wav.c ../lp/band.c
shift: main.c $(wildcard ../src/*.c ../src/*.h ../lp/*)
	$(CC) $(FLAGS) -o $@ main.c $(wildcard ../src/*.c) ../lp/band.c -lm -lpthread
lpsim: lpsim.c ../lp/band.c $(wildcard ../lp/*.h)
	$(CC) $(FLAGS) -o $@ lpsim.c ../lp/band.c
