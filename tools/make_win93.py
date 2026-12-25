#!/usr/bin/env python3
"""The Windows 3.1 look's lettering (win31.mjs): Liberation Sans as an old screen showed it. Each size
is drawn by its own hints without smoothing, and those pixels become a font of little squares, so it
stays sharp when the page is drawn at half size and doubled (raster.mjs).

  make_win93.py SRC_DIR     (LiberationSans-{Regular,Bold}.ttf, LiberationMono-Regular.ttf 2.1.5, github.com/liberationfonts)

Writes fonts/Dash93.ttc (families R10 ... B125) and win93.mjs (how wide every letter is).
"Liberation" is a reserved name, so this has its own. Needs fonttools and Pillow."""
import json, os, sys
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib import TTCollection
from PIL import Image, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ASCII = [chr(c) for c in range(32, 127)]
MORE = ASCII + [chr(c) for c in range(0xA1, 0x180) if c != 0xAD] + list("‘’“”–—•…−")
DIGITS = list("0123456789:.%-—° ")
STRIKES = {"R": {10: MORE, 11: MORE, 12: MORE, 13: MORE, 14: MORE, 16: MORE},
           "M": {11: ASCII + list("…")},  # Liberation Mono, for the log
           "B": {10: MORE, 11: MORE, 12: MORE, 13: MORE, 14: MORE, 16: MORE, 20: ASCII + list("—°…"), 22: ASCII + list("—°…"), 32: DIGITS, 38: ASCII + list("—°…"), 64: DIGITS, 88: DIGITS, 125: DIGITS}}
U = 16  # units to a pixel

def squares(mask, w, h, left, top):  # runs of pixels, joined downward while they stay the same
    open_, done = {}, []
    for y in range(h + 1):
        runs, x = set(), 0
        while y < h and x < w:
            if mask.getpixel((x, y)):
                a = x
                while x < w and mask.getpixel((x, y)): x += 1
                runs.add((a, x))
            else: x += 1
        for r in [r for r in open_ if r not in runs]: done.append((r[0], open_.pop(r), r[1], y))
        for r in runs: open_.setdefault(r, y)
    return [((a + left) * U, (top - y0) * U, (b + left) * U, (top - y1) * U) for a, y0, b, y1 in done]

def strike(src, family, ppem, chars, twice=False):  # twice: bold as Windows made it, the letter struck again one pixel over
    f = ImageFont.truetype(src, ppem)
    glyphs, metrics, cmap, adv = {".notdef": TTGlyphPen(None).glyph()}, {".notdef": (ppem * U // 2, 0)}, {}, {}
    for ch in chars:
        name = f"u{ord(ch):04X}"
        mask, (ox, oy) = f.getmask2(ch, mode="1", anchor="ls")
        w, h = mask.size
        if twice and ch != " ":
            m2 = Image.new("1", (w + 1, h)); bits = [(x, y) for y in range(h) for x in range(w) if mask.getpixel((x, y))]
            for x, y in bits: m2.putpixel((x, y), 1), m2.putpixel((x + 1, y), 1)
            mask, w = m2, w + 1
        pen = TTGlyphPen(None)
        for x0, y0, x1, y1 in squares(mask, w, h, ox, -oy) if ch != " " else []:
            pen.moveTo((x0, y0)), pen.lineTo((x1, y0)), pen.lineTo((x1, y1)), pen.lineTo((x0, y1)), pen.closePath()
        a = round(f.getlength(ch, mode="1")) + twice
        glyphs[name], metrics[name], cmap[ord(ch)], adv[ch] = pen.glyph(), (a * U, 0), name, a
    b = FontBuilder(ppem * U, isTTF=True)
    b.setupGlyphOrder(list(glyphs)), b.setupCharacterMap(cmap), b.setupGlyf(glyphs)
    b.setupHorizontalMetrics({n: (m[0], glyphs[n].xMin if getattr(glyphs[n], "numberOfContours", 0) else 0) for n, m in metrics.items()})
    b.setupHorizontalHeader(ascent=ppem * U, descent=-ppem * U // 4)
    b.setupNameTable({"familyName": f"Dash93 {family}", "styleName": "Regular", "fullName": f"Dash93 {family}", "psName": f"Dash93-{family}"}), b.setupOS2(), b.setupPost(keepGlyphNames=False)
    return b.font, adv

if __name__ == "__main__":
    if len(sys.argv) != 2: sys.exit(__doc__)
    ttc, table = TTCollection(), {}
    for w, sizes in STRIKES.items():
        for ppem, chars in sizes.items():
            font, adv = strike(os.path.join(sys.argv[1], f"Liberation{'Mono' if w == 'M' else 'Sans'}-{'Bold' if w == 'B' and ppem > 12 else 'Regular'}.ttf"), f"{w}{ppem}", ppem, chars, w == "B" and ppem <= 12)
            ttc.fonts.append(font)
            wide = max(adv.values())
            table[f"{w}{ppem}"] = ["".join(chr(48 + adv.get(c, 0)) for c in ASCII), {c: a for c, a in adv.items() if c in "—°…·–"}]
    out = os.path.join(HERE, "..", "fonts", "Dash93.ttc")
    ttc.save(out)
    with open(os.path.join(HERE, "..", "win93.mjs"), "w") as f:
        f.write("// Made by tools/make_win93.py. For each lettering in fonts/Dash93.ttc: the width in pixels of the characters\n// from the space up (as a character: 48 + the width; 48 = not in it), and of a few others.\nexport default {\n")
        f.writelines(f"  {k}: [{json.dumps(a)}, {json.dumps(m, ensure_ascii=True)}],\n" for k, (a, m) in table.items())
        f.write("};\n")
    print(os.path.getsize(out), "bytes,", len(ttc.fonts), "letterings")
