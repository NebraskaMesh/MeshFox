#!/usr/bin/env python3
"""Make the MeshFox expression sprites from assets/fox/idle.png (80x80 RGBA):
blink, happy, bored, sad, sleep and excited only change the eyes (and add a
tear for sad), so every pose is clearly the same character.
Run from the repo root: python3 tools/fox_expressions.py, then tools/gen_fox.py.
The eye positions below match the current idle.png; adjust them for new art.
"""
from PIL import Image, ImageDraw
import numpy as np
base = Image.open('assets/fox/idle.png').convert('RGBA')
a = np.asarray(base)
reg = a[18:30, 14:46, :3].reshape(-1, 3).astype(int)
lum = reg.mean(axis=1)
sel = reg[(lum > 170) & (lum < 245) & (reg[:, 0] - reg[:, 2] > 25)]
FUR = tuple(int(v) for v in np.median(sel, axis=0))
INK = (24, 20, 20)
L = (19.5, 36.0, 6.5, 8.5)   # cx, cy, rx, ry
R = (36.5, 35.0, 8.0, 8.5)

def cover(d, e, top_frac=1.0):
    cx, cy, rx, ry = e
    y1 = cy + ry if top_frac >= 1 else cy - ry + 2 * ry * top_frac
    d.ellipse([cx - rx, cy - ry, cx + rx, cy + ry], fill=FUR + (255,))
    return y1

def closed(d, e, up=False):  # sleepy curve (u) or happy (^)
    cx, cy, rx, ry = e
    box = [cx - rx + 1, cy - 3, cx + rx - 1, cy + 3]
    d.arc(box, 180 if up else 0, 360 if up else 180, fill=INK + (255,), width=2)

def make(kind):
    im = base.copy()
    d = ImageDraw.Draw(im)
    if kind in ('blink', 'sleep'):
        for e in (L, R): cover(d, e); closed(d, e)
    elif kind == 'happy':
        for e in (L, R): cover(d, e); closed(d, e, up=True)
    elif kind == 'bored':
        # heavy lids: the top half of each eye becomes fur, with a lid line
        for cx, cy, rx, ry in (L, R):
            d.chord([cx - rx, cy - ry, cx + rx, cy + ry], 180, 360, fill=FUR + (255,))
            d.line([(cx - rx + 1, cy), (cx + rx - 1, cy)], fill=INK + (255,), width=2)
    elif kind == 'sad':
        cx, cy, rx, ry = R
        d.ellipse([cx + 3, cy + ry - 1, cx + 7, cy + ry + 5], fill=(90, 170, 255, 255))  # tear
        for cx, cy, rx, ry in (L, R):  # worried brows
            d.line([(cx - rx + 1, cy - ry - 2), (cx + rx - 2, cy - ry - 5)] if cx < 28 else
                   [(cx - rx + 2, cy - ry - 5), (cx + rx - 1, cy - ry - 2)], fill=INK + (255,), width=1)
    elif kind == 'excited':
        for cx, cy, rx, ry in (L, R):  # big sparkles in the eyes
            d.rectangle([cx - 3, cy - 4, cx - 2, cy - 3], fill=(255, 255, 255, 255))
            d.point([(cx - 4, cy - 3.5), (cx - 1, cy - 3.5), (cx - 2.5, cy - 5), (cx - 2.5, cy - 2)], fill=(255, 255, 255, 255))
            d.point((cx + 3, cy + 3), fill=(255, 255, 255, 255))
    # keep the outside transparent where the original was
    out = np.asarray(im).copy()
    out[..., 3] = a[..., 3]
    return Image.fromarray(out, 'RGBA')

kinds = ['idle', 'blink', 'happy', 'bored', 'sad', 'sleep', 'excited']
for k in kinds:
    (base if k == 'idle' else make(k)).save('assets/fox/%s.png' % k)
print('wrote assets/fox/*.png')
