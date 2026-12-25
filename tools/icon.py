#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# The app's icons, made by code: a house at night under a moon, one window lit. tools/icon.py [FOLDER]
# writes icon16.png, icon32.png and icon64.png there (metadata/ if none is given). Each is drawn on its
# own, 8 times as large, and scaled down; the smallest has fewer windows.
import sys
from PIL import Image, ImageDraw

def icon(size):
    n = size * 8; img = Image.new("RGB", (n, n)); d = ImageDraw.Draw(img); u = n / 64; small = size <= 16
    for y in range(n): v = y / n; d.line((0, y, n, y), fill=(int(14 + 50 * v), int(18 + 32 * v), int(58 + 62 * v)))
    def box(x, y, w, h, c): d.rectangle((x * u, y * u, (x + w) * u - 1, (y + h) * u - 1), fill=c)
    r = 9 if small else 7.5; d.ellipse(((49 - r) * u, (13 - r) * u, (49 + r) * u, (13 + r) * u), fill=(255, 240, 200)); sky = (20, 24, 68); d.ellipse(((45 - r) * u, (10 - r) * u, (45 + r) * u, (10 + r) * u), fill=sky)
    if not small:
        for x, y in ((9, 8), (25, 5), (33, 15), (58, 30), (5, 22)): box(x, y, 1.4, 1.4, (220, 226, 255))
    box(8, 25, 48, 39, (112, 52, 58)); box(5, 21, 54, 5, (236, 240, 255)); box(14, 13, 7, 9, (84, 40, 50)); box(13, 11, 9, 3, (236, 240, 255))
    cols, rows, w, h = (2, 1, 15, 22) if small else (3, 2, 10, 13)
    for j in range(rows):
        for i in range(cols):
            x = 8 + (48 - cols * w) / (cols + 1) * (i + 1) + w * i; y = 26 + (38 - rows * h) / (rows + 1) * (j + 1) + h * j; lit = (i, j) == (cols - 1, rows - 1)
            box(x - 1.2, y - 1.2, w + 2.4, h + 2.4, (220, 210, 214)); box(x, y, w, h, (255, 204, 96) if lit else (28, 34, 84))
            if not small: box(x + w / 2 - .6, y, 1.2, h, (220, 210, 214))
    return img.resize((size, size), Image.LANCZOS)

folder = sys.argv[1] if len(sys.argv) > 1 else "metadata"
for s in (16, 32, 64): icon(s).save(f"{folder}/icon{s}.png", optimize=True)
