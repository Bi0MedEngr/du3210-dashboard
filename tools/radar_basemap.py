#!/usr/bin/env python3
"""Draw the radar page's dark basemap (Web Mercator) from US Census shapefiles.

  radar_basemap.py CENSUS_DIR OUT_DIR

CENSUS_DIR holds the unzipped cb_2023_us_county_500k, cb_2023_us_state_500k and
tl_2023_us_primaryroads shapefiles (www2.census.gov). Writes OUT_DIR/radar_base.png,
OUT_DIR/radar_base_win31.png (the same map in sixteen colors, two pixels for one, for that look)
and OUT_DIR/radar_area.json (the EPSG:3857 bbox the radar frames are requested for).
Needs pyshp and Pillow. Colors match the dashboard (and the earlier dark NWS map).
"""
import json, math, os, sys
import shapefile
from PIL import Image, ImageDraw, ImageFilter, ImageFont

W, H, SS = 1044, 564, 3                      # output size (dashboard.mjs RADAR box), supersampling
WEST, EAST, NORTH = -99.0, -93.8, 31.45      # San Antonio .. Beaumont, top just above Lufkin
LAND, WATER, COUNTY, BORDER, ROAD, INK = (24, 32, 48), (14, 30, 56), (50, 60, 80), (120, 134, 160), (178, 60, 64), (168, 182, 206)
CITIES = [("San Antonio", -98.49, 29.42), ("Austin", -97.74, 30.27), ("Bryan", -96.37, 30.67),
          ("Huntsville", -95.55, 30.72), ("Lufkin", -94.73, 31.34), ("Houston", -95.37, 29.76),
          ("Katy", -95.82, 29.79), ("Galveston", -94.80, 29.30), ("Beaumont", -94.10, 30.08),
          ("Columbus", -96.54, 29.71),
          ("Seguin", -97.96, 29.57), ("La Grange", -96.88, 29.91)]

R = 6378137.0
mx = lambda lon: math.radians(lon) * R
my = lambda lat: math.log(math.tan(math.pi / 4 + math.radians(lat) / 2)) * R
X0, X1, Y1 = mx(WEST), mx(EAST), my(NORTH)
Y0 = Y1 - (X1 - X0) * H / W
SOUTH = math.degrees(2 * math.atan(math.exp(Y0 / R)) - math.pi / 2)

def px(lon, lat, s=SS):
    return ((mx(lon) - X0) / (X1 - X0) * W * s, (Y1 - my(lat)) / (Y1 - Y0) * H * s)

def near(b, pad=1.0):
    return not (b[2] < WEST - pad or b[0] > EAST + pad or b[3] < SOUTH - pad or b[1] > NORTH + pad)

def rings(sh):
    p = list(sh.parts) + [len(sh.points)]
    return [sh.points[p[i]:p[i + 1]] for i in range(len(p) - 1)]

def sixteen(counties, states, roads):  # as a program of 1993 would draw it
    w, h, s = W // 2, H // 2, 0.5
    img = Image.new("RGB", (w, h), (255, 255, 255))
    img.putdata([(0, 255, 255) if (x + y) % 2 else (255, 255, 255) for y in range(h) for x in range(w)])  # the sea, dithered
    d = ImageDraw.Draw(img)
    d.fontmode = "1"
    line = lambda sh, c, k=1: [d.line([px(*p, s) for p in r], fill=c, width=k) for r in rings(sh)]
    for sh in counties: [d.polygon([px(*p, s) for p in r], fill=(255, 255, 255)) for r in rings(sh)]
    for sh in counties: line(sh, (192, 192, 192))
    for sh in roads: line(sh, (128, 0, 0))
    for sh in states: line(sh, (0, 0, 0))
    path = os.path.join(os.path.dirname(__file__), "..", "fonts", "Dash93.ttc")
    font = next(f for f in (ImageFont.truetype(path, 11, index=i) for i in range(40)) if f.getname()[0] == "Dash93 R11")
    for name, lon, lat in CITIES:
        x, y = (round(v) for v in px(lon, lat, s))
        if not (3 < x < w - 3 and 3 < y < h - 3): continue
        tw = round(d.textlength(name, font=font))
        tx = x + 5 if x + 5 + tw < w - 2 else x - 4 - tw
        ty = max(9, y + 4)
        d.rectangle((tx - 1, ty - 9, tx + tw, ty + 2), fill=(255, 255, 255))
        d.text((tx, ty), name, font=font, fill=(0, 0, 0), anchor="ls")
        d.rectangle((x - 2, y - 2, x + 2, y + 2), fill=(0, 0, 0)), d.rectangle((x - 1, y - 1, x + 1, y + 1), fill=(255, 255, 0))
    return img.resize((W, H), Image.NEAREST)

def main(census, out):
    img = Image.new("RGB", (W * SS, H * SS), WATER)
    d = ImageDraw.Draw(img)
    counties = [s for s in shapefile.Reader(os.path.join(census, "cb_2023_us_county_500k")).shapes() if near(s.bbox)]
    states = [s for s in shapefile.Reader(os.path.join(census, "cb_2023_us_state_500k")).shapes() if near(s.bbox)]
    for s in counties:                       # land; holes (lakes) are rare at this scale
        for r in rings(s):
            d.polygon([px(*p) for p in r], fill=LAND)
    for s in counties:
        for r in rings(s):
            d.line([px(*p) for p in r], fill=COUNTY, width=SS)
    rd = shapefile.Reader(os.path.join(census, "tl_2023_us_primaryroads"))
    roads = [sr.shape for sr in rd.iterShapeRecords() if near(sr.shape.bbox, 0.2) and sr.record["MTFCC"] == "S1100"]
    for s in roads:
        for r in rings(s):
            d.line([px(*p) for p in r], fill=ROAD, width=2 * SS, joint="curve")
    for s in states:                          # coastline + state lines over everything
        for r in rings(s):
            d.line([px(*p) for p in r], fill=BORDER, width=2 * SS, joint="curve")
    img = img.resize((W, H), Image.LANCZOS)

    font = ImageFont.truetype(os.path.join(os.path.dirname(__file__), "..", "fonts", "DejaVuSans-Regular.ttf"), 17)
    halo = Image.new("L", (W, H), 0)
    hd, td = ImageDraw.Draw(halo), []
    for name, lon, lat in CITIES:
        x, y = px(lon, lat, 1)
        if not (6 < x < W - 6 and 6 < y < H - 6):
            continue
        tw = hd.textlength(name, font=font)
        tx = x + 7 if x + 7 + tw < W - 4 else x - 7 - tw
        td.append((x, y, tx, y - 11, name))
        hd.text((tx, y - 11), name, font=font, fill=255)
        hd.ellipse((x - 5, y - 5, x + 5, y + 5), fill=255)
    halo = halo.filter(ImageFilter.MaxFilter(5)).filter(ImageFilter.GaussianBlur(1.5))
    img.paste(Image.new("RGB", (W, H), LAND), (0, 0), halo.point(lambda v: v * 0.85))
    d = ImageDraw.Draw(img)
    for x, y, tx, ty, name in td:
        d.ellipse((x - 3, y - 3, x + 3, y + 3), fill=INK)
        d.text((tx, ty), name, font=font, fill=INK)

    os.makedirs(out, exist_ok=True)
    img.save(os.path.join(out, "radar_base.png"), optimize=True)
    sixteen(counties, states, roads).quantize(16).save(os.path.join(out, "radar_base_win31.png"), optimize=True)
    area = {"crs": "EPSG:3857", "bbox": [round(X0), round(Y0), round(X1), round(Y1)], "width": W, "height": H,
            "lon": [WEST, EAST], "lat": [round(SOUTH, 3), NORTH]}
    json.dump(area, open(os.path.join(out, "radar_area.json"), "w"), indent=1)
    print(area)

if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
