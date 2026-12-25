#!/usr/bin/env python3
"""Earth textures for the Space page (client/space3d.c): equirectangular NASA images -> octahedral
maps, so the mirror finds a texel with one division and no trigonometry.

  python3 tools/space_earth.py DAY.jpg NIGHT.jpg     (needs Pillow and numpy)

Sources, both NASA and public domain:
  day    Blue Marble "Land_ocean_ice_2048.jpg"  (commons.wikimedia.org/wiki/File:Land_ocean_ice_2048.jpg)
  night  Black Marble 2016 "BlackMarble20161km.jpg" at 1920 px (city lights, kept as gray)
Writes worker/assets/earth_day.jpg and earth_night.jpg (N x N). Texel (u, v) is the direction
(x, y, z) with x to lat 0 lon 0, y to lon 90 E, z to the north pole; see oct_dir().
"""
import sys
from pathlib import Path
import numpy as np
from PIL import Image

N, SS = 1024, 3

def oct_dir(n):
    c = (np.arange(n) + 0.5) / n * 2 - 1
    u, v = np.meshgrid(c, c)
    z = 1 - abs(u) - abs(v)
    x = np.where(z < 0, (1 - abs(v)) * np.where(u < 0, -1, 1), u)
    y = np.where(z < 0, (1 - abs(u)) * np.where(v < 0, -1, 1), v)
    r = np.sqrt(x * x + y * y + z * z)
    return x / r, y / r, z / r

def remap(img):
    a = np.asarray(img, dtype=np.float32)
    h, w = a.shape[:2]
    x, y, z = oct_dir(N * SS)
    px = (np.arctan2(y, x) / (2 * np.pi) + 0.5) * w - 0.5
    py = (0.5 - np.arcsin(np.clip(z, -1, 1)) / np.pi) * h - 0.5
    x0, y0 = np.floor(px).astype(int), np.floor(py).astype(int)
    fx, fy = (px - x0)[..., None], (py - y0)[..., None]
    X = lambda k: k % w
    Y = lambda k: np.clip(k, 0, h - 1)
    s = (a[Y(y0), X(x0)] * (1 - fx) + a[Y(y0), X(x0 + 1)] * fx) * (1 - fy) + (a[Y(y0 + 1), X(x0)] * (1 - fx) + a[Y(y0 + 1), X(x0 + 1)] * fx) * fy
    return s.reshape(N, SS, N, SS, -1).mean(axis=(1, 3))

day, night = (Image.open(p).convert("RGB") for p in sys.argv[1:3])
out = Path(__file__).resolve().parent.parent / "worker" / "assets"
d = remap(day)
Image.fromarray(np.clip(d + 0.5, 0, 255).astype(np.uint8)).save(out / "earth_day.jpg", quality=86, optimize=True)
# City lights are yellow, the moonlit ground blue: red minus blue keeps the lights.
n = remap(night)
g = np.clip((n[..., 0] * 1.0 + n[..., 1] * 0.5 - n[..., 2] * 0.9 - 8) * 1.9, 0, 255)
Image.fromarray(g.astype(np.uint8)).save(out / "earth_night.jpg", quality=84, optimize=True)
for f in ("earth_day.jpg", "earth_night.jpg"):
    print(f, (out / f).stat().st_size)
