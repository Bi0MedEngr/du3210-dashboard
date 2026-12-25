#!/usr/bin/env python3
"""The Moon for the Space page: its color and its relief, on the client's octahedral map (space3d.c).

  python3 tools/space_moon.py COLOR.tif HEIGHT.tif      (needs Pillow, numpy)

Sources: NASA's CGI Moon Kit (svs.gsfc.nasa.gov/4720, public domain): lroc_color_poles_4k.tif from the
Lunar Reconnaissance Orbiter's camera, ldem_16_uint.tif from its laser altimeter (half meters).
Writes worker/assets/moon.jpg and relief.jpg, SIZE squared. Relief is how steeply the ground climbs to
the east: 128 = level, 127 more = SLOPE. The Sun always stands near the Moon's equator, so by the day's
edge, where relief shows, it shines from due east or west: the other slope would hardly add anything.
"""
import sys
from pathlib import Path
import numpy as np
from PIL import Image

SIZE, SS, SLOPE, R = 1024, 4, 0.5, 1737400.0
out = Path(__file__).resolve().parent.parent / "worker" / "assets"
Image.MAX_IMAGE_PIXELS = None
c = (np.arange(SIZE * SS) + 0.5) / (SIZE * SS) * 2 - 1
u, v = np.meshgrid(c, c)
z = 1 - abs(u) - abs(v)
x, y = np.where(z < 0, (1 - abs(v)) * np.where(u < 0, -1, 1), u), np.where(z < 0, (1 - abs(u)) * np.where(v < 0, -1, 1), v)
lat, lon = np.arcsin(z / np.sqrt(x * x + y * y + z * z)), np.arctan2(y, x)

def octa(a):  # a: rows from the north pole down, columns from 180 W
    h, w = a.shape[:2]
    a = a[np.clip(((0.5 - lat / np.pi) * h).astype(int), 0, h - 1), ((lon / (2 * np.pi) + 0.5) * w).astype(int) % w]
    return a.reshape(SIZE, SS, SIZE, SS, -1).mean(axis=(1, 3))

color = octa(np.asarray(Image.open(sys.argv[1]).convert("RGB"), np.float32))
Image.fromarray(np.clip(color * 1.15, 0, 255).round().astype(np.uint8)).save(out / "moon.jpg", quality=80, optimize=True)
h = np.asarray(Image.open(sys.argv[2]), np.float32) * 0.5
cosl = np.cos((0.5 - (np.arange(h.shape[0]) + 0.5) / h.shape[0]) * np.pi)[:, None]
east = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) / (4 * np.pi / h.shape[1] * R * np.maximum(cosl, 0.03))
s = octa(east)[:, :, 0]
Image.fromarray(np.clip(128 + s / SLOPE * 127, 0, 255).round().astype(np.uint8)).save(out / "relief.jpg", quality=82, optimize=True)
for f in ("moon.jpg", "relief.jpg"):
    print(f, (out / f).stat().st_size)
print("slope: middle 98%", np.percentile(s, [1, 99]).round(3), "steepest", s.min().round(2), s.max().round(2))
