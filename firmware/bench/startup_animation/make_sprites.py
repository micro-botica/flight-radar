#!/usr/bin/env python3
"""Makes the airplane images for the startup animation test program.

Writes sprites.bin and sprites.h next to this file. Needs cairosvg, numpy,
scipy and pillow. The shapes and colors come from the design canvas
(OpstartThuiskomen); docs/design/opstartanimatie/bron/ has the same airplane.

Every image is 4 bits per pixel. The palettes are kept apart from the pixels:
one color table for day with the navigation lights on, one with the lights off
and one for night, all for the same pixels.
"""
import io
import math
import os

import cairosvg
import numpy as np
from PIL import Image
from scipy.cluster.vq import kmeans2

HERE = os.path.dirname(os.path.abspath(__file__))
SS = 4  # supersampling

DAY = dict(BODY='#E8EEF5', WING='#C9D3DE', LOW='#7C8B9C', FLAP='#7C8B9C', FIN='#4CC9F0',
           GLASS='#0A0E13', RED='#FF6B6B', GRN='#7BE07B')
OFF = dict(DAY, RED='none', GRN='none')
NIGHT = dict(BODY='#8E97A3', WING='#6E7785', LOW='#4A5462', FLAP='#4A5462', FIN='#1D3A4A',
             GLASS='#000000', RED='#8A5130', GRN='#467A49')


def svg(c, heading, size):
    """Banked airplane (right turn) in a size x size box, turned to heading."""
    return f'''<svg xmlns="http://www.w3.org/2000/svg" width="{size * SS}" height="{size * SS}" viewBox="0 0 120 120">
<g transform="rotate({heading} 60 60)">
<g transform="translate(60 0) scale(1.05 1) translate(-60 0)"><rect x="28" y="46" width="8" height="16" rx="4" fill="{c['FLAP']}"/>
<path d="M55 40 L7 71 L5.5 78 L36 67 L55 65 Z" fill="{c['WING']}"/><path d="M5.5 78 L36 67 L55 65 L55 60 L36 62 L6.5 74.5 Z" fill="{c['FLAP']}"/>
<circle cx="7.5" cy="74" r="4" fill="{c['RED']}"/></g>
<g transform="translate(60 0) scale(0.78 1) translate(-60 0)"><rect x="84" y="46" width="8" height="16" rx="4" fill="{c['FLAP']}"/>
<path d="M65 40 L113 71 L114.5 78 L84 67 L65 65 Z" fill="{c['LOW']}"/><path d="M114.5 78 L84 67 L65 65 L65 60 L84 62 L113.5 74.5 Z" fill="{c['WING']}"/>
<circle cx="112.5" cy="74" r="4" fill="{c['GRN']}"/></g>
<path d="M57 92 L37 105 L37 110 L57 106 Z" fill="{c['WING']}"/><path d="M63 92 L83 105 L83 110 L63 106 Z" fill="{c['LOW']}"/>
<path d="M60 4 C64.6 4 67 12 67 23 L67 84 C67 97 63 108 60 115 C57 108 53 97 53 84 L53 23 C53 12 55.4 4 60 4 Z" fill="{c['BODY']}"/>
<path d="M60 86 L62 92 L61.2 113 L58.8 113 L58 92 Z" fill="{c['FIN']}"/>
<path d="M55.6 14 Q60 10 64.4 14 L64.8 18 Q60 15.5 55.2 18 Z" fill="{c['GLASS']}"/></g></svg>'''


def render(c, heading, size):
    """Premultiplied RGBA, 0..255, averaged down from the supersampled drawing."""
    png = cairosvg.svg2png(bytestring=svg(c, heading, size).encode())
    a = np.asarray(Image.open(io.BytesIO(png)).convert('RGBA'), dtype=np.float32).copy()
    a[..., :3] *= a[..., 3:] / 255
    return a.reshape(size, SS, size, SS, 4).mean(axis=(1, 3))


def straight(p):
    """Premultiplied RGBA to normal RGBA."""
    out = p.copy()
    alpha = np.maximum(p[..., 3:], 1e-6)
    out[..., :3] = np.where(p[..., 3:] > 0, p[..., :3] * 255 / alpha, 0)
    return np.clip(np.round(out), 0, 255).astype(np.uint8)


# Route of "Thuiskomen", only what is needed to know which images are used.
V0, V1, V2, LE = 420, 760, 160, 230
LR = 2 * math.pi * 179
PARTS = [(LE, 0), (LR, 1 / 179), (math.pi * 117.5, 1 / 117.5), (math.pi * 48, 1 / 96),
         (math.pi * 48, 1 / 48), (40, 0)]
TOTAL = sum(p[0] for p in PARTS)
TE = 2 * LE / (V0 + V1)
TR = TE + LR / V1
TL = TR + 2 * (TOTAL - LE - LR) / (V1 + V2)


def distance(t):
    if t < TE:
        return V0 * t + (V1 - V0) * t * t / (2 * TE)
    if t < TR:
        return LE + V1 * (t - TE)
    u = min(t, TL) - TR
    return LE + LR + V1 * u - (V1 - V2) * u * u / (2 * (TL - TR))


def heading_at(s):
    h = 270.0
    for length, k in PARTS:
        step = min(s, length)
        h += math.degrees(step * k)
        s -= step
        if s <= 0:
            break
    return h


def size_at(s):
    left = TOTAL - s
    return 96 if left > 560 else 80 if left > 400 else 64 if left > 240 else 48 if left > 90 else 32


def used_images():
    used = set()
    t = 0.395
    while t <= 2.72:
        s = distance(t)
        used.add((size_at(s), int(math.floor(heading_at(s) / 5 + 0.5)) % 72))
        t += 0.0005
    return sorted(used, key=lambda x: (-x[0], x[1]))


def vector(name):
    """One color in all three versions, as 3 x premultiplied RGBA."""
    v = []
    for c in (DAY, OFF, NIGHT):
        col = c[name] if c[name] != 'none' else c['FLAP']  # Light off: the wing shows
        v += [int(col[i:i + 2], 16) for i in (1, 3, 5)] + [255]
    return np.array(v, dtype=np.float32)


def fit_palette(feats):
    """16 entries that serve day, lights off and night with the same pixels."""
    px = np.concatenate([f.reshape(-1, 12) for f in feats])
    px = px[px[:, 3] > 6]
    rng = np.random.default_rng(1)
    sample = px[rng.choice(len(px), min(60000, len(px)), replace=False)]
    weight = np.array([1, 1, 1, 1.2, .7, .7, .7, .8, .9, .9, .9, .9], dtype=np.float32)
    red, green = vector('RED'), vector('GRN')
    light = ((np.linalg.norm((sample - red)[:, :3], axis=1) < 90) |
             (np.linalg.norm((sample - green)[:, :3], axis=1) < 70))
    centers, _ = kmeans2(sample[~light] * weight, 13, minit='++', seed=3, iter=40)
    return np.vstack([np.zeros(12), red, green, centers / weight]).astype(np.float32), weight


def write_header(pal, table, live):
    out = ['// Made by make_sprites.py, do not edit.\n\n#pragma once\n\n#include <stdint.h>\n\n',
           '// Palettes in LVGL order: blue, green, red, alpha.\n']
    for i, name in enumerate(('kPaletteDay', 'kPaletteDayLightsOff', 'kPaletteNight')):
        out.append(f'constexpr uint8_t {name}[64] = {{\n')
        out += [f'    {b}, {g}, {r}, {a},\n' for r, g, b, a in pal[:, i]]
        out.append('};\n')
    out.append('\n// One 4 bit image: box size, heading in steps of 5 degrees, place in sprites.bin.\n'
               'struct Sprite {\n  uint8_t size;\n  uint8_t heading5;\n  uint32_t offset;\n};\n'
               f'constexpr int kSpriteCount = {len(table)};\n'
               'constexpr Sprite kSprites[kSpriteCount] = {\n')
    out += ['    {%d, %d, %d},\n' % row for row in table]
    out.append('};\n\n// One 16 bit image with alpha per size, heading 0, for live turning.\n'
               'struct LiveSprite {\n  uint8_t size;\n  uint32_t offset;\n};\n'
               f'constexpr int kLiveSpriteCount = {len(live)};\n'
               'constexpr LiveSprite kLiveSprites[kLiveSpriteCount] = {\n')
    out += ['    {%d, %d},\n' % row for row in live]
    out.append('};\n')
    with open(os.path.join(HERE, 'sprites.h'), 'w') as fh:
        fh.write(''.join(out))


def main():
    used = used_images()
    feats = [np.concatenate([render(c, h5 * 5, size) for c in (DAY, OFF, NIGHT)], axis=2)
             for size, h5 in used]
    centers, weight = fit_palette(feats)

    blob = bytearray()
    table = []
    worst = 0.0
    for (size, h5), f in zip(used, feats):
        flat = f.reshape(-1, 12)
        d = (((flat[:, None, :] - centers[None]) * weight) ** 2).sum(axis=2)
        idx = d.argmin(axis=1).astype(np.uint8)
        worst = max(worst, float(np.sqrt(((centers[idx] - flat)[:, :3] ** 2).mean())))
        idx = idx.reshape(size, size)
        table.append((size, h5, len(blob)))
        blob += ((idx[:, 0::2] << 4) | idx[:, 1::2]).tobytes()

    # Same airplane as one 16 bit image with alpha per size, for live turning.
    live = []
    for size in (96, 80, 64, 48):
        rgba = straight(render(DAY, 0, size)).reshape(-1, 4).astype(np.uint32)
        c = ((rgba[:, 0] >> 3) << 11) | ((rgba[:, 1] >> 2) << 5) | (rgba[:, 2] >> 3)
        blob += bytes(-len(blob) % 4)
        live.append((size, len(blob)))
        blob += np.stack([c & 255, c >> 8, rgba[:, 3]], axis=1).astype(np.uint8).tobytes()

    with open(os.path.join(HERE, 'sprites.bin'), 'wb') as fh:
        fh.write(blob)
    write_header(straight(centers.reshape(16, 3, 4)), table, live)
    print(f'{len(table)} images, {len(blob)} bytes, worst image error {worst:.1f} of 255')


if __name__ == '__main__':
    main()
