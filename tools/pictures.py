#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# The demo's pictures, all made by this code: tools/pictures.py writes pictures/*.jpg (baseline JPEG, sides a
# multiple of 16, as the badge's hardware decoder wants them) and, for the PC, pictures/*.rgb is not made:
# desktop/ asks ffmpeg. Pages of the tall world, 800x480 each, from the stars down to the cellar.
import numpy as np, os, math, sys
from PIL import Image, ImageDraw, ImageFilter
W, H = 800, 480
out = os.path.join(os.path.dirname(__file__), "..", "pictures"); os.makedirs(out, exist_ok=True)
rng = np.random.default_rng(7)

def noise(w, h, cell, seed, wrap=False):
    r = np.random.default_rng(seed); gw, gh = int(math.ceil(w / cell)) + (0 if wrap else 2), int(math.ceil(h / cell)) + (0 if wrap else 2); g = r.random((gh, gw))
    x = np.arange(w) / cell; y = np.arange(h) / cell; xi = x.astype(int); yi = y.astype(int); fx = x - xi; fy = (y - yi)[:, None]; fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy)
    a = lambda j, i: g[np.ix_((yi + j) % gh, (xi + i) % gw)]
    return (a(0, 0) * (1 - fx) + a(0, 1) * fx) * (1 - fy) + (a(1, 0) * (1 - fx) + a(1, 1) * fx) * fy
def fbm(w, h, cell, seed, n=5, wrap=False):
    s = 0; k = 1; t = 0
    for i in range(n): s = s + k * noise(w, h, max(cell / 2 ** i, 1), seed + i, wrap); t += k; k *= .5
    return s / t
def ramp(stops, v):
    v = np.clip(v, 0, 1); xs = [s[0] for s in stops]
    return np.stack([np.interp(v, xs, [s[1][c] for s in stops]) for c in range(3)], -1)
def save(name, a, q=84, sub=2):
    im = a if isinstance(a, Image.Image) else Image.fromarray(np.clip(a + .5, 0, 255).astype(np.uint8))
    p = os.path.join(out, name + ".jpg"); im.convert("RGB").save(p, "JPEG", quality=q, subsampling=sub, progressive=False, optimize=False); print(name, im.size, os.path.getsize(p))
def big(size): return Image.new("RGBA", (size[0] * 3, size[1] * 3), (0, 0, 0, 0))
def down(im): return np.asarray(im.resize((im.width // 3, im.height // 3), Image.LANCZOS)).astype(float)
def over(a, im):
    r = down(im); k = r[..., 3:] / 255; return a * (1 - k) + r[..., :3] * k

# ---- the sky, two pages high plus the one of the roofs ----
SKY = 3 * H
night = [(0, (5, 7, 22)), (.3, (9, 13, 38)), (.62, (20, 26, 64)), (.85, (46, 44, 92)), (1, (108, 74, 104))]
dawn = [(0, (52, 74, 138)), (.3, (92, 116, 178)), (.55, (170, 158, 196)), (.75, (244, 176, 160)), (.9, (255, 204, 140)), (1, (255, 226, 170))]
def sky(day):
    v = np.linspace(0, 1, SKY)[:, None] ** .9; a = np.repeat(ramp(dawn if day else night, v), W, 1)
    c = fbm(W, SKY, 260, 50 if day else 11, 6); st = np.linspace(0, 1, SKY)[:, None]
    warp = fbm(W, SKY, 120, 90, 4); c = c * .7 + warp * .3
    if day:
        k = np.clip((c - .47) * 5, 0, 1) * np.clip((st - .12) * 3, 0, 1); lit = ramp([(0, (150, 140, 190)), (.5, (250, 190, 180)), (1, (255, 236, 200))], (st + (c - .5)) * 1.0); a = a * (1 - k[..., None] * .75) + lit * k[..., None] * .75
        yy, xx = np.mgrid[0:SKY, 0:W]; d = np.hypot(xx - 560, yy - 1130); g = np.exp(-d / 260)[..., None]; a = a + np.array([150, 105, 50]) * g; disc = np.clip(46 - d, 0, 1)[..., None]; a = a * (1 - disc) + np.array([255, 250, 226]) * disc
    else:
        yy, xx = np.mgrid[0:SKY, 0:W]
        band = np.exp(-((yy - 250 - (xx - 400) * .45) / 95) ** 2) * (fbm(W, SKY, 90, 21, 5) * 1.6 - .35); a = a + np.clip(band, 0, 1)[..., None] * np.array([46, 44, 74])
        n = 900; sx = rng.random(n) * W; sy = rng.random(n) ** 1.3 * 1000; m = rng.random(n) ** 5
        for x, y, b in zip(sx, sy, m):
            r = .55 + 1.1 * b; x0, y0 = int(x) - 3, int(y) - 3; s = np.s_[max(y0, 0):y0 + 7, max(x0, 0):x0 + 7]; d = np.hypot(xx[s] - x, yy[s] - y); a[s] += (np.exp(-(d / r) ** 2) * (90 + 165 * b) * (1 - y / 1150))[..., None] * np.array([1, .96, 1.0 if b > .3 else .85])
        d = np.hypot(xx - 590, yy - 690); a += np.exp(-d / 150)[..., None] * np.array([60, 58, 70]); disc = np.clip(74 - d, 0, 1)[..., None]
        mx, my = (xx - 590) / 74, (yy - 690) / 74; crater = fbm(W, SKY, 34, 33, 4); face = 232 - 62 * np.clip((crater - .5) * 4, 0, 1); limb = np.sqrt(np.clip(1 - mx * mx - my * my, 0, 1)) ** .35
        a = a * (1 - disc) + (face * limb)[..., None] * np.array([1, .96, .86]) * disc
        k = np.clip((c - .5) * 5, 0, 1) * np.clip((st - .38) * 4, 0, 1) * .8; near = np.exp(-d / 230)[..., None]; a = a * (1 - k[..., None]) + (np.array([34, 38, 78]) + near * np.array([96, 90, 92]) + np.clip(st - .7, 0, 1)[..., None] * np.array([130, 60, 60])) * k[..., None]
    return a
def skyline(a, base, seed, lo, hi, col, win, wmin=34, wmax=80, snow=None):       # houses against the sky; base: the row they stand on
    r = np.random.default_rng(seed); im = big((W, SKY)); d = ImageDraw.Draw(im); x = -20
    while x < W:
        w = int(r.integers(wmin, wmax)); h = int(r.integers(lo, hi)); y = base - h; kind = r.integers(0, 3)
        d.rectangle([x * 3, y * 3, (x + w) * 3, SKY * 3], fill=col + (255,))
        if kind == 1: d.polygon([(x * 3 - 6, y * 3), ((x + w / 2) * 3, (y - w * .42) * 3), ((x + w) * 3 + 6, y * 3)], fill=col + (255,))
        if snow is not None:
            if kind == 1: d.line([(x * 3 - 6, y * 3), ((x + w / 2) * 3, (y - w * .42) * 3), ((x + w) * 3 + 6, y * 3)], fill=snow + (255,), width=9)
            else: d.rounded_rectangle([x * 3 - 6, y * 3 - 9, (x + w) * 3 + 6, y * 3 + 6], 7, fill=snow + (255,))
        if kind == 2: d.line([((x + w * .3) * 3, y * 3), ((x + w * .3) * 3, (y - 26) * 3)], fill=col + (255,), width=5)
        for yy in range(y + 12, base, 15):
            for xx in range(x + 7, x + w - 9, 12):
                if r.random() < win[1]: d.rectangle([xx * 3, yy * 3, (xx + 5) * 3, (yy + 7) * 3], fill=tuple(int(c * (.55 + .45 * r.random())) for c in win[0]) + (255,))
        x += w + int(r.integers(-6, 5))
    return over(a, im)
# ---- the house: 16 windows wide, a floor is 120 rows. Its roof edge is at row 380 of the page of the roofs ----
ROOF = 2 * H + 380
def bricks(w, h, day):
    a = np.zeros((h, w, 3)); r = np.random.default_rng(5); base = np.array([118, 74, 70]) if not day else np.array([206, 128, 104]); mortar = base * .62
    a[:] = mortar
    for j, y in enumerate(range(0, h, 10)):
        for i in range(-1, w // 20 + 1):
            x = i * 20 + (10 if j & 1 else 0); a[y + 1:y + 10, max(x + 1, 0):max(x + 20, 0)] = base * (.84 + .3 * r.random()) + r.normal(0, 3, 3)
    return a * (.9 + .25 * fbm(w, h, 160, 71, 4))[..., None]
def facade(day):
    a = bricks(W, H, day)
    if not day: a = a * np.array([.42, .44, .74])
    im = big((W, H)); d = ImageDraw.Draw(im); q = lambda x0, y0, x1, y1, c, r=0: d.rounded_rectangle([x0 * 3, y0 * 3, x1 * 3 - 1, y1 * 3 - 1], r * 3, fill=c)
    for f in range(4):
        y = f * 120
        q(0, y + 106, W, y + 112, (44, 38, 62, 255) if not day else (150, 104, 96, 255)); q(0, y + 103, W, y + 107, (176, 186, 224, 255) if not day else (255, 246, 240, 255), 2)      # a ledge, snow on it
        for i in range(16):
            x = i * 50 + 9; q(x - 4, y + 26, x + 36, y + 96, (32, 28, 48, 255) if not day else (236, 226, 214, 255)); q(x, y + 30, x + 32, y + 92, (13, 17, 40, 255) if not day else (96, 122, 160, 255))
            d.polygon([((x + 3) * 3, (y + 60) * 3), ((x + 20) * 3, (y + 32) * 3), ((x + 27) * 3, (y + 32) * 3), ((x + 3) * 3, (y + 72) * 3)], fill=(28, 36, 74, 255) if not day else (170, 196, 226, 255))
            q(x - 6, y + 94, x + 38, y + 99, (188, 198, 232, 255) if not day else (255, 250, 246, 255), 2)
    return over(a, im)
def roofs(day):
    a = sky(day)
    a = skyline(a, SKY - 40, 3, 90, 210, (36, 36, 78) if not day else (196, 150, 176), ((150, 120, 110), .10 if not day else 0), 26, 60)
    a = skyline(a, SKY - 10, 4, 60, 170, (22, 23, 54) if not day else (150, 112, 150), ((255, 196, 110), .16 if not day else .03), 40, 90, (120, 130, 180) if not day else (255, 232, 226))
    im = big((W, SKY)); d = ImageDraw.Draw(im); R = ROOF; dark = (16, 15, 36, 255) if not day else (110, 76, 96, 255); snow = (196, 206, 238, 255) if not day else (255, 246, 240, 255)
    q = lambda x0, y0, x1, y1, c, r=0: d.rounded_rectangle([x0 * 3, y0 * 3, x1 * 3 - 1, y1 * 3 - 1], r * 3, fill=c)
    for x in (118, 150): q(x, R - 62, x + 22, R, dark); q(x - 3, R - 68, x + 25, R - 58, snow, 4)                         # chimneys
    for x in (636, 700): d.line([(x * 3, (R - 74) * 3), ((x + (668 - x) * .35) * 3, R * 3)], fill=dark, width=12)            # the water tank
    q(626, R - 150, 710, R - 70, dark); d.polygon([(618 * 3, (R - 148) * 3), (668 * 3, (R - 186) * 3), (718 * 3, (R - 148) * 3)], fill=dark); d.line([(618 * 3, (R - 149) * 3), (668 * 3, (R - 187) * 3), (718 * 3, (R - 149) * 3)], fill=snow, width=15)
    d.line([(420 * 3, R * 3), (420 * 3, (R - 130) * 3)], fill=dark, width=8)                                                   # an aerial
    for i, w in enumerate((40, 32, 25, 18)): d.line([((420 - w) * 3, (R - 124 + i * 16) * 3), ((420 + w) * 3, (R - 124 + i * 16) * 3)], fill=dark, width=6)
    q(268, R - 58, 344, R, dark); d.polygon([(258 * 3, (R - 56) * 3), (306 * 3, (R - 92) * 3), (354 * 3, (R - 56) * 3)], fill=dark); d.line([(258 * 3, (R - 57) * 3), (306 * 3, (R - 93) * 3), (354 * 3, (R - 57) * 3)], fill=snow, width=13); q(290, R - 46, 322, R - 12, (255, 206, 120, 255), 2); d.line([(306 * 3, (R - 46) * 3), (306 * 3, (R - 12) * 3)], fill=dark, width=7); d.line([(290 * 3, (R - 29) * 3), (322 * 3, (R - 29) * 3)], fill=dark, width=7)     # the attic: somebody is up
    cx = 545; d.ellipse([(cx - 13) * 3, (R - 34) * 3, (cx + 13) * 3, (R + 2) * 3], fill=dark); d.ellipse([(cx - 9) * 3, (R - 50) * 3, (cx + 9) * 3, (R - 31) * 3], fill=dark)       # a cat
    for s in (-1, 1): d.polygon([((cx + s * 8.5) * 3, (R - 42) * 3), ((cx + s * 7.5) * 3, (R - 56) * 3), ((cx + s * 1.5) * 3, (R - 48) * 3)], fill=dark)
    d.arc([(cx + 4) * 3, (R - 26) * 3, (cx + 36) * 3, (R + 0) * 3], 60, 270, fill=dark, width=13)
    q(-5, R - 8, W + 5, R + 4, snow, 5); q(0, R + 3, W, R + 20, dark)
    a = over(a, im); f = facade(day); a[R + 20:] = f[H - (SKY - R - 20):]; return a
for day, tag in ((False, "night"), (True, "dawn")):
    a = roofs(day)
    for i in range(3):
        if day and i == 0: continue
        save(f"{tag}{i}", a[i * H:(i + 1) * H], 80 if i < 2 else 84)
    save(f"wall_{tag}", facade(day)[:240], 74 if day else 80)

# ---- the street and the cellar ----
def cellar():
    a = facade(False) * 1.0; im = big((W, H)); d = ImageDraw.Draw(im); q = lambda x0, y0, x1, y1, c, r=0: d.rounded_rectangle([x0 * 3, y0 * 3, x1 * 3 - 1, y1 * 3 - 1], r * 3, fill=c)
    q(0, 100, W, H, (24, 20, 34, 255)); q(-9, 92, W + 9, 112, (200, 208, 240, 255), 8)                                       # the street under snow, the earth under it
    r = np.random.default_rng(9)
    for i in range(150): x, y = r.integers(0, W), r.integers(116, H); s = r.integers(3, 9); d.ellipse([x * 3, y * 3, (x + s) * 3, (y + s * .7) * 3], fill=(36, 30, 48, 255))
    a = over(a, im)
    # the room, lit by the lamp over the bench
    x0, y0, x1, y1 = 60, 150, 740, 446; yy, xx = np.mgrid[y0:y1, x0:x1]; lamp = (540, 236); dd = np.hypot(xx - lamp[0], (yy - lamp[1]) * 1.15)
    wall = np.where((((xx - x0) // 34) & 1)[..., None] == 0, np.array([104, 74, 66]), np.array([96, 67, 62])).astype(float); wall *= (.9 + .2 * fbm(x1 - x0, y1 - y0, 60, 3, 4))[..., None]
    floor = yy > 402; wall[floor] = np.array([86, 58, 46]); wall[(yy > 400) & (yy < 404)] = np.array([46, 32, 34])
    light = .26 + 1.55 * np.exp(-dd / 150); a[y0:y1, x0:x1] = np.clip(wall * light[..., None] * np.array([1.08, 1.0, .84]), 0, 255)
    im = big((W, H)); d = ImageDraw.Draw(im); wood = (112, 72, 44, 255); woodd = (66, 42, 34, 255)
    d.rounded_rectangle([x0 * 3 - 15, y0 * 3 - 15, x1 * 3 + 15, y1 * 3 + 15], 12, outline=(58, 48, 66, 255), width=18)
    # two bunks: the large cores sleep
    for b, (yb, blanket, hat) in enumerate(((252, (72, 96, 170, 255), (214, 84, 84, 255)), (350, (166, 84, 108, 255), (92, 170, 150, 255)))):
        q(92, yb + 28, 330, yb + 38, woodd); q(100, yb + 14, 322, yb + 30, (190, 184, 196, 255), 5); q(104, yb - 2, 148, yb + 18, (226, 222, 232, 255), 8)       # board, mattress, pillow
        d.ellipse([122 * 3, (yb - 16) * 3, 154 * 3, (yb + 14) * 3], fill=(216, 160, 128, 255))                                     # a head
        d.polygon([(118 * 3, (yb + 2) * 3), (128 * 3, (yb - 20) * 3), (152 * 3, (yb - 14) * 3), (150 * 3, (yb - 7) * 3)], fill=hat); d.ellipse([108 * 3, (yb - 2) * 3, 120 * 3, (yb + 10) * 3], fill=(240, 236, 240, 255)); d.line([(124 * 3, (yb - 14) * 3), (114 * 3, (yb + 3) * 3)], fill=hat, width=24)
        d.line([(139 * 3, (yb + 1) * 3), (147 * 3, (yb + 2) * 3)], fill=(90, 56, 50, 255), width=5)                               # shut eye
        d.chord([(140) * 3, (yb - 22) * 3, 330 * 3, (yb + 66) * 3], 180, 360, fill=blanket); q(146, yb + 12, 324, yb + 24, blanket, 4)
        for k in range(5): xk = 178 + k * 30; d.line([(xk * 3, (yb - 10 if 0 < k < 4 else yb - 2) * 3), (xk * 3, (yb + 22) * 3)], fill=tuple(int(c * 1.22) if i < 3 else c for i, c in enumerate(blanket)), width=8)
    for x in (88, 326): q(x, 222, x + 9, 404, wood)
    # the bench, the lamp, the music box, the small one on a stool
    q(470, 340, 706, 350, wood); q(482, 350, 491, 404, woodd); q(686, 350, 695, 404, woodd)
    d.line([(540 * 3, 150 * 3), (540 * 3, 214 * 3)], fill=(30, 26, 34, 255), width=6); d.polygon([(512 * 3, 236 * 3), (528 * 3, 212 * 3), (552 * 3, 212 * 3), (568 * 3, 236 * 3)], fill=(56, 110, 92, 255)); d.ellipse([530 * 3, 228 * 3, 550 * 3, 246 * 3], fill=(255, 244, 200, 255))
    q(560, 304, 668, 341, (150, 96, 52, 255), 3); q(566, 310, 662, 335, (92, 56, 38, 255), 2)                                    # the box: a cylinder with pins, its comb
    q(572, 314, 640, 331, (226, 178, 84, 255), 3)
    for i in range(26): x = 575 + (i * 37) % 62; y = 315 + (i * 11) % 14; q(x, y, x + 1.6, y + 1.6, (255, 240, 190, 255))
    q(572, 331, 640, 334, (206, 212, 226, 255)); d.line([(668 * 3, 322 * 3), (684 * 3, 322 * 3), (684 * 3, 308 * 3)], fill=(206, 212, 226, 255), width=8); d.ellipse([680 * 3, 300 * 3, 690 * 3, 310 * 3], fill=(190, 60, 60, 255))
    q(500, 322, 516, 340, (222, 226, 236, 255), 3); d.arc([511 * 3, 325 * 3, 522 * 3, 337 * 3], 270, 90, fill=(222, 226, 236, 255), width=6)     # a mug
    q(428, 372, 464, 379, wood, 2); q(433, 379, 438, 404, woodd); q(454, 379, 459, 404, woodd)                                  # stool
    skin = (232, 176, 138, 255); coat = (54, 116, 128, 255); coatd = (40, 88, 102, 255)
    d.line([(452 * 3, 366 * 3), (478 * 3, 372 * 3), (480 * 3, 400 * 3)], fill=(48, 44, 66, 255), width=33, joint="curve"); q(474, 396, 494, 404, (34, 28, 36, 255), 3)
    q(430, 318, 466, 374, coat, 13); d.ellipse([430 * 3, 284 * 3, 466 * 3, 322 * 3], fill=skin); d.ellipse([462 * 3, 300 * 3, 471 * 3, 309 * 3], fill=skin)
    q(427, 283, 466, 298, (38, 48, 92, 255), 6); q(452, 293, 476, 299, (24, 30, 62, 255), 3); q(440, 285, 450, 292, (240, 196, 80, 255), 2)      # a porter's cap with its badge
    d.ellipse([454 * 3, 301 * 3, 458 * 3, 306 * 3], fill=(40, 28, 34, 255)); d.arc([452 * 3, 304 * 3, 465 * 3, 315 * 3], 20, 130, fill=(130, 70, 60, 255), width=5)
    d.line([(448 * 3, 334 * 3), (482 * 3, 350 * 3), (520 * 3, 336 * 3)], fill=coatd, width=27, joint="curve"); d.ellipse([514 * 3, 329 * 3, 528 * 3, 343 * 3], fill=skin)
    q(380, 176, 440, 236, woodd, 3); q(384, 180, 436, 232, (236, 226, 204, 255), 2)                                              # the clock's place: its hands are drawn live
    for i in range(12): c, s = math.cos(i * math.pi / 6), math.sin(i * math.pi / 6); d.line([((410 + c * 21) * 3, (206 + s * 21) * 3), ((410 + c * 24) * 3, (206 + s * 24) * 3)], fill=(60, 44, 44, 255), width=5)
    q(600, 176, 690, 226, (30, 26, 40, 255), 2)                                                                                 # a window at the ceiling: the night, snow on its sill
    for x in range(600, 690, 30): q(x + 3, 179, x + 28, 223, (22, 28, 62, 255))
    q(604, 214, 688, 223, (180, 190, 226, 255), 4)
    a2 = over(a, im); glow = np.zeros((H, W, 3)); yy, xx = np.mgrid[0:H, 0:W]; dd = np.hypot(xx - 540, yy - 238); glow += (np.exp(-dd / 60) * 70)[..., None] * np.array([1, .8, .45]); m = np.zeros((H, W, 1)); m[y0:y1, x0:x1] = 1
    dim = .55 + .6 * np.exp(-np.hypot(xx - 560, yy - 300) / 210); a2 = np.where(m > 0, a2 * np.where(xx < 340, .62 + .25 * (xx / 340), 1)[..., None], a2)
    return a2 + glow * m
save("cellar", cellar(), 86)

# ---- the dream's cloth: four quilts, 256x256, each goes on at its edges ----
def quilt(k):
    n = 256; pal = [[(58, 70, 138), (232, 196, 120), (196, 88, 96), (240, 232, 214)], [(38, 92, 106), (236, 150, 104), (244, 226, 190), (120, 60, 104)], [(92, 56, 122), (120, 176, 170), (244, 206, 200), (226, 108, 128)], [(34, 44, 92), (250, 214, 132), (108, 132, 196), (214, 226, 244)]][k]
    im = Image.new("RGB", (n * 3, n * 3)); d = ImageDraw.Draw(im); s = 64 * 3; r = np.random.default_rng(40 + k)
    for j in range(4):
        for i in range(4):
            x, y = i * s, j * s; c = [pal[(i + j * 3 + m) % 4] for m in range(4)]; kind = (i * 2 + j + k) % 4; d.rectangle([x, y, x + s, y + s], fill=c[0]); m = s // 2; g = s // 4
            if kind == 0:       # a star
                for q in range(4):
                    a = lambda px, py: [(x + m + (px * [1, 0, -1, 0][q] - py * [0, 1, 0, -1][q]) * g, y + m + (px * [0, 1, 0, -1][q] + py * [1, 0, -1, 0][q]) * g)][0]
                    d.polygon([a(1, -1), a(2, 0), a(1, 0)], fill=c[1]); d.polygon([a(1, 1), a(2, 0), a(1, 0)], fill=c[2])
                d.rectangle([x + g, y + g, x + 3 * g, y + 3 * g], fill=c[1]); d.polygon([(x + m, y + g), (x + 3 * g, y + m), (x + m, y + 3 * g), (x + g, y + m)], fill=c[3])
            elif kind == 1:     # stripes
                for q in range(0, 8, 2): d.rectangle([x, y + q * s // 8, x + s, y + (q + 1) * s // 8], fill=c[1])
            elif kind == 2:     # triangles
                for q in range(16): px, py = x + (q & 3) * g, y + (q >> 2) * g; d.polygon([(px, py), (px + g, py), (px, py + g)], fill=c[1 + (q + (q >> 2)) % 3])
            else:               # rings
                for q, w in enumerate((1.9, 1.35, .8, .35)): d.ellipse([x + m - w * g, y + m - w * g, x + m + w * g, y + m + w * g], fill=c[(q + 1) % 4])
    a = np.asarray(im.resize((n, n), Image.LANCZOS)).astype(float); yy, xx = np.mgrid[0:n, 0:n]
    puff = np.abs(np.sin(xx * np.pi / 64) * np.sin(yy * np.pi / 64)) ** .3; stitch = ((np.minimum(xx % 64, 63 - xx % 64) == 4) & (yy % 6 < 3)) | ((np.minimum(yy % 64, 63 - yy % 64) == 4) & (xx % 6 < 3))
    a *= (.62 + .42 * puff)[..., None] * (.92 + .16 * noise(n, n, 2, 60 + k, True))[..., None]; a[stitch] = a[stitch] * .4 + np.array([255, 250, 236]) * .6
    return a
for k in range(4): save(f"quilt{k}", quilt(k), 82)
# ---- the cylinder's brass, 256x256 ----
n = 256; b = fbm(n, n, 64, 81, 5, True) * .5 + np.repeat(noise(n, n, 2, 82, True)[:, :1], n, 1) * .35 + noise(n, n, 4, 83, True) * .15; save("brass", ramp([(0, (120, 80, 34)), (.5, (206, 154, 74)), (1, (255, 222, 140))], .5 + (b - .5) * 1.5), 80)
# ---- the dream's sky, 400x240 ----
v = np.linspace(0, 1, 240)[:, None]; a = np.repeat(ramp([(0, (26, 18, 66)), (.35, (74, 44, 122)), (.62, (190, 104, 150)), (1, (255, 190, 160))], v), 400, 1); yy, xx = np.mgrid[0:240, 0:400]
c = fbm(400, 240, 110, 95, 5); k = np.clip((c - .52) * 5, 0, 1) * .6; a = a * (1 - k[..., None]) + np.array([236, 170, 196]) * k[..., None]; d = np.hypot(xx - 300, yy - 56); a += (np.exp(-d / 50) * 70)[..., None]; bite = np.hypot(xx - 312, yy - 48); m = (np.clip(27 - d, 0, 1) * np.clip(bite - 24, 0, 1))[..., None]; a = a * (1 - m) + np.array([255, 244, 214]) * m
for i in range(120): x, y = rng.integers(2, 398), int(rng.random() ** 1.6 * 110) + 2; a[y, x] += 60 + 130 * rng.random()
save("dream", a, 84)
