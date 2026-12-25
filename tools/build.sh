#!/bin/sh
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: CC0-1.0
# A build on two cores, with only the lines that matter: tools/build.sh [RELEASE=1]
cd "$(dirname "$0")/.."; NINJAFLAGS=-j2 MAKEFLAGS= taskset -c 2,3 make build DEVICE=tanmatsu "$@" > build.log 2>&1; r=$?
grep -E "error:|third-core/(main|src|lp).*warning:|undefined ref|overflowed|binary size|will not fit" build.log | sort -u | head -40; exit $r
