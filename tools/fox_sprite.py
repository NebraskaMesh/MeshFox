#!/usr/bin/env python3
"""Turn a full-size MeshFox pose (plain light background) into a small sprite.

Steps: cut out the background (flood fill from the border, so white fur inside
the outline stays), drop stray specks, crop to the fox, scale to fit SIZE x SIZE
on a shared baseline, reduce colours, and keep a dark 1 px edge so it reads on
any theme. Output: RGBA PNG (transparent background).
"""
import sys
import numpy as np
from PIL import Image, ImageFilter
from scipy import ndimage

SIZE = 80


def cutout(img, tol=38):
    a = np.asarray(img.convert("RGB")).astype(np.int16)
    h, w, _ = a.shape
    # Background colour: median of the border pixels.
    border = np.concatenate([a[0], a[-1], a[:, 0], a[:, -1]])
    bg = np.median(border, axis=0)
    near = np.abs(a - bg).max(axis=2) <= tol
    # Only background connected to the border counts (white fur inside stays).
    lab, _ = ndimage.label(near)
    edge_labels = set(np.unique(np.concatenate([lab[0], lab[-1], lab[:, 0], lab[:, -1]]))) - {0}
    bgmask = np.isin(lab, list(edge_labels))
    fg = ~bgmask
    # Keep the biggest blob (the fox); drop props and specks.
    lab2, n = ndimage.label(fg)
    if n > 1:
        sizes = ndimage.sum(fg, lab2, range(1, n + 1))
        keep = 1 + int(np.argmax(sizes))
        fg = lab2 == keep
    fg = ndimage.binary_fill_holes(fg)
    rgba = np.dstack([a.astype(np.uint8), (fg * 255).astype(np.uint8)])
    return Image.fromarray(rgba, "RGBA")


def to_sprite(rgba, size=SIZE, colors=24):
    bbox = rgba.getbbox()
    rgba = rgba.crop(bbox)
    w, h = rgba.size
    scale = (size - 2) / max(w, h)
    nw, nh = max(1, round(w * scale)), max(1, round(h * scale))
    # Downscale colour and alpha separately (premultiplied) for clean edges.
    small = rgba.resize((nw, nh), Image.LANCZOS)
    arr = np.asarray(small).astype(np.float32)
    alpha = arr[..., 3]
    solid = alpha >= 110
    rgb = Image.fromarray(arr[..., :3].clip(0, 255).astype(np.uint8), "RGB")
    rgb = rgb.filter(ImageFilter.UnsharpMask(radius=1, percent=60, threshold=2))
    q = rgb.quantize(colors=colors, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE).convert("RGB")
    out = np.zeros((size, size, 4), np.uint8)
    ox, oy = (size - nw) // 2, size - 1 - nh  # bottom-aligned: all poses share the floor
    qa = np.asarray(q)
    out[oy:oy + nh, ox:ox + nw, :3] = qa
    out[oy:oy + nh, ox:ox + nw, 3] = np.where(solid, 255, 0)
    # Dark 1 px rim where the fox meets transparency (keeps the outline after shrinking).
    m = out[..., 3] > 0
    inner = ndimage.binary_erosion(m)
    rim = m & ~inner
    dark = np.array([24, 20, 20], np.uint8)
    rimc = out[rim, :3].astype(np.int16)
    lum = rimc.mean(axis=1)
    out[rim, :3] = np.where((lum > 90)[:, None], dark, rimc.astype(np.uint8))
    return Image.fromarray(out, "RGBA")


if __name__ == "__main__":
    # python3 tools/fox_sprite.py big_pose.png assets/fox/<pose>.png
    src, dst = sys.argv[1], sys.argv[2]
    to_sprite(cutout(Image.open(src))).save(dst)
