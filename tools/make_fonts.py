#!/usr/bin/env python3
"""Make the dashboard's selectable fonts: static Regular + Bold, subset to Latin-1.

  make_fonts.py SRC_DIR OUT_DIR

SRC_DIR holds the OFL originals from github.com/google/fonts (variable fonts are
instanced at wght 400/700) and DejaVuSans{,-Bold}.ttf. Output: OUT_DIR/<Family>-{Regular,Bold}.ttf, small enough
to bundle every family into the Worker. Needs fonttools.
"""
import os, sys
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer
from fontTools import subset

FAMILIES = {  # family: (source(s), extra axes to pin)
    "Inter": ("Inter[opsz,wght].ttf", {"opsz": 14}),
    "Nunito": ("Nunito[wght].ttf", {}),
    "JetBrains Mono": ("JetBrainsMono[wght].ttf", {}),
    "Barlow": (("Barlow-Regular.ttf", "Barlow-Bold.ttf"), {}),
    "Rajdhani": (("Rajdhani-Regular.ttf", "Rajdhani-Bold.ttf"), {}),
    "DejaVu Sans": (("DejaVuSans.ttf", "DejaVuSans-Bold.ttf"), {}),  # the default, and the fallback
}
UNICODES = list(range(0x20, 0x7F)) + list(range(0xA0, 0x100)) + [0x2013, 0x2014, 0x2022, 0x2026, 0x2212]

def name(font, family, style):
    t = font["name"]
    for rec in list(t.names):
        if rec.nameID in (16, 17, 21, 22, 25):
            t.removeNames(nameID=rec.nameID)
    full, ps = f"{family} {style}", f"{family.replace(' ', '')}-{style}"
    for nid, val in ((1, family), (2, style), (4, full), (6, ps), (3, ps)):
        t.setName(val, nid, 3, 1, 0x409)
        t.setName(val, nid, 1, 0, 0)
    font["OS/2"].usWeightClass = 700 if style == "Bold" else 400
    font["OS/2"].fsSelection = (font["OS/2"].fsSelection & ~0b1100001) | (0b100000 if style == "Bold" else 0b1000000)
    font["head"].macStyle = 1 if style == "Bold" else 0

def main(src, out):
    os.makedirs(out, exist_ok=True)
    for family, (files, pins) in FAMILIES.items():
        for i, style in enumerate(("Regular", "Bold")):
            if isinstance(files, tuple):
                font = TTFont(os.path.join(src, files[i]))
            else:
                font = instancer.instantiateVariableFont(TTFont(os.path.join(src, files)), {"wght": 700 if style == "Bold" else 400, **pins})
            opts = subset.Options()
            opts.layout_features = ["kern", "liga", "tnum", "lnum"]
            opts.name_IDs = ["*"]
            opts.notdef_outline = True
            s = subset.Subsetter(opts)
            s.populate(unicodes=UNICODES)
            s.subset(font)
            name(font, family, style)
            p = os.path.join(out, f"{family.replace(' ', '')}-{style}.ttf")
            font.save(p)
            print(p, os.path.getsize(p))

if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
