#!/usr/bin/env python3
"""Draw the artwork of the made-up sample games:  sample_art.py <out folder>

Needs Pillow. Everything is generated, so the browser version contains no
artwork of real games.
"""
import math
import pathlib
import random
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = pathlib.Path(__file__).resolve().parent.parent
N, K = 512, 2                       # final size, supersampling
S = N * K


def gradient(top, bottom):
    im = Image.new("RGB", (1, S))
    for y in range(S):
        t = y / S
        im.putpixel((0, y), tuple(int(a + (b - a) * t) for a, b in zip(top, bottom)))
    return im.resize((S, S))


def glow(im, xy, r, color, blur):
    layer = Image.new("RGB", (S, S))
    ImageDraw.Draw(layer).ellipse([xy[0] - r, xy[1] - r, xy[0] + r, xy[1] + r], fill=color)
    layer = layer.filter(ImageFilter.GaussianBlur(blur))
    from PIL import ImageChops
    return ImageChops.screen(im, layer)


def hills(d, base, amp, color, seed):
    a = random.Random(seed)
    p = [(a.uniform(.6, 2.2), a.uniform(0, 6.3), a.uniform(.3, 1)) for _ in range(3)]
    pts = [(x, base * S + amp * S * sum(w * math.sin(f * x / S * 6.3 + o) for f, o, w in p) / 2) for x in range(0, S + 8, 8)]
    d.polygon(pts + [(S, S), (0, S)], fill=color)


def road(sky, sun, ground, line):
    im = glow(gradient(*sky), (S // 2, int(S * .50)), int(S * .30), sun, S // 14)
    d = ImageDraw.Draw(im)
    d.ellipse([S * .30, S * .22, S * .70, S * .62], fill=sun)
    for i in range(6):
        y = S * (.40 + i * .034)
        d.rectangle([S * .28, y, S * .72, y + S * (.004 + i * .002)], fill=sky[1])
    d.rectangle([0, S * .56, S, S], fill=ground)
    for i in range(-9, 10):
        d.line([S / 2 + i * S * .035, S * .56, S / 2 + i * S * .30, S], fill=line, width=3)
    for i in range(9):
        y = S * (.56 + .44 * (i / 8) ** 2.1)
        d.line([0, y, S, y], fill=line, width=3)
    d.polygon([(S * .485, S * .56), (S * .515, S * .56), (S * .80, S), (S * .20, S)], fill=(16, 12, 34))
    for i in range(5):
        a, b = .58 + .42 * (i / 5) ** 1.6, .58 + .42 * ((i + .5) / 5) ** 1.6
        w = lambda t: S * .02 * (t - .54)
        d.polygon([(S / 2 - w(a), S * a), (S / 2 + w(a), S * a), (S / 2 + w(b), S * b), (S / 2 - w(b), S * b)], fill=(250, 240, 255))
    return im


def land(sky, moon, at, layers, seed):
    im = glow(gradient(*sky), (int(S * at[0]), int(S * at[1])), int(S * .15), moon, S // 12)
    d = ImageDraw.Draw(im)
    x, y, r = S * at[0], S * at[1], S * .11
    d.ellipse([x - r, y - r, x + r, y + r], fill=moon)
    for i, c in enumerate(layers):
        hills(d, .52 + i * .13, .07, c, seed + i)
    return im


def space(sky, planet, ship):
    im = glow(gradient(*sky), (int(S * .74), int(S * .30)), int(S * .22), planet, S // 9)
    d = ImageDraw.Draw(im)
    a = random.Random(4)
    for _ in range(170):
        x, y, r = a.random() * S, a.random() * S, a.choice([1, 1, 2, 3])
        d.ellipse([x - r, y - r, x + r, y + r], fill=(235, 230, 255))
    d.ellipse([S * .56, S * .12, S * .92, S * .48], fill=planet)
    d.arc([S * .46, S * .22, S * 1.02, S * .38], 20, 200, fill=(255, 235, 250), width=9)
    d.polygon([(S * .20, S * .86), (S * .52, S * .54), (S * .44, S * .84)], fill=ship)
    d.polygon([(S * .52, S * .54), (S * .44, S * .84), (S * .36, S * .75)], fill=tuple(int(c * .6) for c in ship))
    return im


def blocks(sky, colors):
    im = gradient(*sky)
    d = ImageDraw.Draw(im)
    a, u = random.Random(11), S // 10
    for x in range(10):
        for y in range(10 - a.choice([2, 3, 3, 4, 5, 6]), 10):
            c = a.choice(colors)
            d.rounded_rectangle([x * u + 5, y * u + 5, (x + 1) * u - 5, (y + 1) * u - 5], 16, fill=c)
            d.rounded_rectangle([x * u + 16, y * u + 14, (x + 1) * u - 16, y * u + 32], 8, fill=tuple(min(255, v + 60) for v in c))
    return im


def cave(rock, light, seed):
    im = glow(Image.new("RGB", (S, S), tuple(c // 3 for c in rock)), (S // 2, int(S * .56)), int(S * .24), light, S // 9)
    d = ImageDraw.Draw(im)
    a = random.Random(seed)
    for side in (0, 1):
        for i in range(9):
            x, w, h = (i - .2) * S / 8, S * a.uniform(.05, .09), S * a.uniform(.10, .30)
            d.polygon([(x - w, side * S), (x + w, side * S), (x, h if not side else S - h)], fill=tuple(int(c * a.uniform(.5, .9)) for c in rock))
    return im


def title(im, text):
    d = ImageDraw.Draw(im)
    words, size = text.upper().split(), S // 6
    while True:
        f = ImageFont.truetype(str(ROOT / "shell/assets/Inter-Bold.otf"), size)
        lines, cur = [], ""
        for w in words:
            t = (cur + " " + w).strip()
            if d.textlength(t, f) > S * .84 and cur:
                lines.append(cur)
                cur = w
            else:
                cur = t
        lines.append(cur)
        if len(lines) <= 2 and max(d.textlength(x, f) for x in lines) <= S * .86:
            break
        size -= 6
    # Wide tiles show the middle of the picture, so the title stays there.
    y = S * .5 - len(lines) * size * .54
    shade = Image.new("L", (S, S))
    sd = ImageDraw.Draw(shade)
    for i, x in enumerate(lines):
        sd.text((S / 2, y + i * size * 1.08), x, 190, f, anchor="ma", stroke_width=size // 5)
    im.paste((10, 5, 26), mask=shade.filter(ImageFilter.GaussianBlur(size // 7)))
    for i, x in enumerate(lines):
        d.text((S / 2, y + i * size * 1.08), x, (255, 255, 255), f, anchor="ma", stroke_width=size // 26, stroke_fill=(24, 10, 52))
    return im


ART = {
    "0100000000010000": ("Nova Kart Deluxe", lambda: road(((40, 10, 90), (236, 64, 150)), (255, 206, 92), (28, 12, 66), (190, 70, 240))),
    "0100000000020000": ("Chronicles of the Wild Horizon", lambda: land(((38, 74, 168), (250, 176, 130)), (255, 240, 200), (.70, .26), [(86, 98, 170), (52, 104, 120), (24, 74, 74), (10, 40, 48)], 3)),
    "0100000000030000": ("Metro Drift", lambda: road(((4, 26, 60), (0, 150, 170)), (150, 255, 226), (4, 26, 44), (0, 190, 200))),
    "0100000000040000": ("Starfall Odyssey", lambda: space(((10, 6, 40), (84, 24, 130)), (232, 96, 170), (150, 220, 255))),
    "snes-0000a001": ("Block Tower", lambda: blocks(((56, 28, 120), (18, 10, 52)), [(236, 72, 110), (252, 176, 52), (64, 186, 240), (130, 96, 246)])),
    "nes-0000a002": ("Cave Runner", lambda: cave((120, 74, 60), (255, 150, 50), 5)),
    "gba-0000a003": ("Pocket Voyager", lambda: land(((22, 130, 170), (190, 240, 214)), (255, 255, 240), (.28, .24), [(70, 180, 160), (30, 134, 130), (16, 84, 104)], 21)),
    "md-0000a004": ("Turbo Falcon", lambda: space(((60, 6, 20), (222, 78, 32)), (255, 190, 90), (240, 244, 255))),
}

if __name__ == "__main__":
    out = pathlib.Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    for name, (text, draw) in ART.items():
        title(draw(), text).resize((N, N), Image.LANCZOS).save(out / f"{name}.jpg", quality=88)
