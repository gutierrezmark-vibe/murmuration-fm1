#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Nick Culbertson (Mighty Arp's tool this grew from)
# Copyright (C) 2026 Mark Gutierrez (Murmuration 2's night sky)
"""Murmuration 2's boot screen: MURMUR in pale sky blue under a night sky, a thin pentagon with a few glowing balls
bouncing inside (the bounce screen's look), drawn with Barlow (base/assets/fonts, OFL) and written as app/splash.h,
run-length RGB565 (app.c app_splash). build.sh runs it before every build (it needs Pillow, as the build does):

  python3 tools/make_splash.py [preview.png]
"""
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parents[1]
FONTS = ROOT / "base/assets/fonts"
S = 3                                     # drawn at 3x, then brought down: smooth edges
W = H = 240 * S
NAVY_TOP, NAVY_LOW = (6, 9, 26), (16, 22, 54)        # the ground: deep navy, a little lighter low down
SKY = (150, 205, 255)                    # labels: pale sky blue
GOLD = (255, 196, 92)                    # values and "now": warm gold
VIOLET = (150, 128, 210)                 # dim things: soft violet
KEYBALL = (120, 230, 210)                # a key ball: sea green, as on the bounce screen


def font(name, px):
    return ImageFont.truetype(str(FONTS / name), px * S)


def text_mask(txt, f, spacing=0):
    """the text's coverage, white on black, letters spacing px (x S) apart beyond the font's own"""
    widths = [f.getbbox(ch)[2] - f.getbbox(ch)[0] for ch in txt]
    l, t, r, b = f.getbbox(txt)
    w = sum(int(f.getlength(ch)) for ch in txt) + spacing * S * (len(txt) - 1) + 20 * S
    h = b - t + 20 * S
    m = Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(m)
    x = 10 * S
    for ch in txt:
        d.text((x, 10 * S - t), ch, font=f, fill=255)
        x += int(f.getlength(ch)) + spacing * S
    del widths
    return m.crop(m.getbbox())


def paste_mask(img, colour, mask, xy):
    img.paste(Image.new("RGB", mask.size, colour), xy, mask)


def glow(img, colour, mask, xy, radius, strength):
    """a soft halo of colour round the mask: blurred, weaker"""
    pad = radius * 3
    big = Image.new("L", (mask.size[0] + 2 * pad, mask.size[1] + 2 * pad), 0)
    big.paste(mask, (pad, pad))
    big = big.filter(ImageFilter.GaussianBlur(radius)).point(lambda v: int(v * strength))
    img.paste(Image.new("RGB", big.size, colour), (xy[0] - pad, xy[1] - pad), big)


def dot(img, colour, cx, cy, r, halo):
    m = Image.new("L", (int(r * 2 + halo * 6) + 2, int(r * 2 + halo * 6) + 2), 0)
    c = m.size[0] / 2
    ImageDraw.Draw(m).ellipse((c - r, c - r, c + r, c + r), fill=255)
    glow(img, colour, m, (int(cx - c), int(cy - c)), halo, 0.8)
    paste_mask(img, colour, m, (int(cx - c), int(cy - c)))


def draw():
    img = Image.new("RGB", (W, H), NAVY_TOP)
    d = ImageDraw.Draw(img)
    for y in range(0, H, S * 4):          # the ground: navy, lighter toward the bottom, in steps of 4 rows (few runs)
        t = (y / H) ** 1.6
        c = tuple(int(a + (b - a) * t) for a, b in zip(NAVY_TOP, NAVY_LOW))
        d.rectangle((0, y, W, y + S * 4), fill=c)
    rng = random.Random(6876)             # the stars: the same every build
    for _ in range(70):
        x, y = rng.randrange(W), rng.randrange(int(H * 0.95))
        b = rng.random()
        c = tuple(int(v * (0.35 + 0.65 * b)) for v in (205, 225, 255))
        r = S * (0.5 if b < 0.8 else 0.9)
        d.ellipse((x - r, y - r, x + r, y + r), fill=c)
        if b > 0.93:                       # a few bright ones glint
            d.line((x - 4 * S, y, x + 4 * S, y), fill=tuple(v // 2 for v in c), width=1)
            d.line((x, y - 4 * S, x, y + 4 * S), fill=tuple(v // 2 for v in c), width=1)
    # the pentagon, thin and pale, turned a little, one wall lit gold (struck)
    cx, cy, R = W / 2, H * 0.36, H * 0.25
    a0 = -math.pi / 2 + 0.22
    pts = [(cx + R * math.cos(a0 + k * 2 * math.pi / 5), cy + R * math.sin(a0 + k * 2 * math.pi / 5)) for k in range(6)]
    for k in range(5):
        col = GOLD if k == 1 else tuple(int(v * 0.55) for v in SKY)
        d.line((pts[k], pts[k + 1]), fill=col, width=S * (2 if k == 1 else 1))
    # the balls, with short fading trails
    for (bx, by, vx, vy, r, col) in ((0.47, 0.30, -1.0, 0.6, 5.5, GOLD), (0.60, 0.43, 0.8, -0.9, 4.0, GOLD),
                                     (0.40, 0.45, 0.5, 1.0, 4.5, KEYBALL)):
        for i in range(6, 0, -1):
            tx, ty = (bx - vx * i * 0.012) * W, (by - vy * i * 0.012) * H
            tr = r * S * (1 - i / 8)
            tc = tuple(int(v * (0.5 - i * 0.06)) for v in col)
            d.ellipse((tx - tr, ty - tr, tx + tr, ty + tr), fill=tc)
        dot(img, col, bx * W, by * H, r * S, 4 * S)
    # the name
    mur = text_mask("MURMUR", font("BarlowSemiCondensed-Bold.ttf", 54), spacing=3)
    top = int(H * 0.66)
    xy = ((W - mur.size[0]) // 2, top)
    glow(img, (60, 110, 200), mur, xy, 6 * S, 0.55)
    paste_mask(img, SKY, mur, xy)
    d = ImageDraw.Draw(img)
    tag = "BOUNCING NOTES"
    f = font("BarlowSemiCondensed-SemiBold.ttf", 13)
    tw = d.textlength(tag, font=f)
    d.text(((W - tw) / 2, top + mur.size[1] + 8 * S), tag, font=f, fill=GOLD)
    tag2 = "MURMURATION 2"
    f2 = font("BarlowSemiCondensed-Medium.ttf", 10)
    tw = d.textlength(tag2, font=f2)
    d.text(((W - tw) / 2, H * 0.93), tag2, font=f2, fill=VIOLET)
    return img.resize((240, 240), Image.LANCZOS)


def rgb565(c):
    r, g, b = c[:3]
    return (r >> 3) << 11 | (g >> 2) << 5 | (b >> 3)


def main():
    img = draw()
    if len(sys.argv) > 1:
        Path(sys.argv[1]).parent.mkdir(parents=True, exist_ok=True)
        img.save(sys.argv[1])
    px = [rgb565(img.getpixel((x, y))) for y in range(240) for x in range(240)]
    runs, i = [], 0
    while i < len(px):                    # (colour, run) pairs, a run at most 65535
        j = i
        while j < len(px) and px[j] == px[i] and j - i < 65535:
            j += 1
        runs += [px[i], j - i]
        i = j
    out = ["/* SPDX-License-Identifier: MPL-2.0 */",
           "/* Murmuration 2's boot screen, made by tools/make_splash.py (do not edit; build.sh remakes it): 240 x 240",
           " * RGB565 as (colour, run) pairs, row after row. Drawn with Barlow (OFL, base/assets/fonts/Barlow-OFL.txt) */",
           "#pragma once", f"#define SPLASH_RUNS {len(runs) // 2}u", "static const uint16_t SPLASH_RLE[] = {"]
    for k in range(0, len(runs), 12):
        out.append("    " + ", ".join(f"0x{v:04x}" for v in runs[k:k + 12]) + ",")
    out.append("};")
    (ROOT / "app/splash.h").write_text("\n".join(out) + "\n")
    print(f"app/splash.h: {len(runs) // 2} runs, {len(runs) * 2} bytes")


main()
