#!/bin/sh
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: CC0-1.0
# A sheet of pictures from the film, made on the PC: tools/sheet.sh FROM TO COUNT OUT.png [COLUMNS [WIDTH]] (seconds)
set -e
cd "$(dirname "$0")/.."; from=$1; to=$2; n=$3; out=$4; cols=${5:-4}; w=${6:-400}
fps=$(awk "BEGIN { printf \"%.6f\", $n / ($to - $from) }"); rows=$(( (n + cols - 1) / cols ))
desktop/shift "$fps" - "$from" "$to" | ffmpeg -v error -y -f rawvideo -pix_fmt rgb565le -s 800x480 -i - -vf "scale=$w:-1:flags=area,tile=${cols}x${rows}:padding=2" -frames:v 1 "$out"
