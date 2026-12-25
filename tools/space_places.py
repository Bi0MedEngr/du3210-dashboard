#!/usr/bin/env python3
"""What the space station is flying over, for the Space page: a half-degree map of place numbers and
the list of names.

  python3 tools/space_places.py COUNTRIES.zip STATES.zip MARINE.zip   (needs pyshp, Pillow, numpy)

Sources: Natural Earth 1:110m countries and US states, 1:50m marine areas (naturalearthdata.com, public
domain).
Writes worker/assets/places.png (720 x 360 grays, row 0 at the north pole, column 0 at 180 W),
and places.txt (one name a line, the first is number 0).
"""
import sys, unicodedata
from pathlib import Path
import numpy as np
import shapefile
from PIL import Image, ImageDraw

W, H, SS = 720, 360, 4
out = Path(__file__).resolve().parent.parent / "worker" / "assets"
names, grid = ["the open ocean"], np.zeros((H, W), np.uint8)
SMALL = {"of", "the", "and"}
KEEP = {"the Caspian Sea", "the Black Sea", "the Red Sea", "the Baltic Sea", "the Persian Gulf"}  # small, but worth naming
plain = lambda s: unicodedata.normalize("NFD", s).encode("ascii", "ignore").decode().strip()

def number(name):
    if name not in names:
        names.append(name)
    return names.index(name)

def paint(path, name_of, least=1):  # least: half-degree cells, or it isn't worth a name
    r = shapefile.Reader(path, encoding="utf-8")
    f = [x[0].lower() for x in r.fields[1:]]
    for s in r.iterShapeRecords():
        name = name_of(dict(zip(f, s.record)))
        if not name:
            continue
        m = Image.new("L", (W * SS, H * SS))
        d, parts = ImageDraw.Draw(m), list(s.shape.parts) + [len(s.shape.points)]
        for a, b in zip(parts, parts[1:]):
            p = [((x + 180) / 360 * W * SS, (90 - y) / 180 * H * SS) for x, y in s.shape.points[a:b]]
            area = sum(p[i][0] * p[i - 1][1] - p[i - 1][0] * p[i][1] for i in range(len(p)))
            if len(p) > 2:  # shapefiles wind holes the other way
                d.polygon(p, fill=255 if area < 0 else 0) if area < 0 or m.getbbox() else d.polygon(p, fill=255)
        a = np.asarray(m, np.float32).reshape(H, SS, W, SS).mean(axis=(1, 3)) >= 127
        if a.sum() >= least or name in KEEP:
            grid[a] = number(name)

def sea(r):
    n = plain(r["name"])
    if not n:
        return None
    n = " ".join(w if w.isupper() and len(w) < 3 else w.lower() if w.lower() in SMALL else w.capitalize() for w in n.split())
    n = n.removeprefix("the ").replace("North Western Passages", "Northwest Passage")
    return n if n.split()[0] in ("Hudson", "Baffin", "James") else "the " + n

def country(r):
    n = plain(r["name_long"])
    if r["admin"] == "United States of America":
        return "the United States"
    fix = {"Russian Federation": "Russia", "Republic of Korea": "South Korea", "Dem. Rep. Korea": "North Korea", "Lao PDR": "Laos", "Brunei Darussalam": "Brunei",
           "Democratic Republic of the Congo": "the DR Congo", "Republic of the Congo": "the Congo", "The Gambia": "Gambia", "Czech Republic": "Czechia",
           "French Southern and Antarctic Lands": "the Kerguelen Islands", "Falkland Islands / Malvinas": "the Falkland Islands", "Kingdom of eSwatini": "Eswatini"}
    n = fix.get(n, n)
    return "the " + n if n in ("Netherlands", "Philippines", "United Kingdom", "United Arab Emirates", "Bahamas", "Solomon Islands", "Central African Republic", "Dominican Republic") else n

paint(sys.argv[3], sea, 220)
paint(sys.argv[1], country, 12)
paint(sys.argv[2], lambda r: plain(r["name"]) + ("" if r["name"] == "District of Columbia" else ", USA") if r["iso_a2"] == "US" else None, 3)
assert len(names) < 256
while (grid == 0).any():  # the gaps: inland seas, waters too small to name, coasts drawn too coarsely
    for n in (np.roll(grid, 1, 1), np.roll(grid, -1, 1), np.vstack([grid[:1], grid[:-1]]), np.vstack([grid[1:], grid[-1:]])):
        grid = np.where(grid == 0, n, grid)
Image.fromarray(grid).save(out / "places.png", optimize=True)
(out / "places.txt").write_text("\n".join(names) + "\n")

for f in ("places.png", "places.txt"):
    print(f, (out / f).stat().st_size)
print(len(names), "places")
