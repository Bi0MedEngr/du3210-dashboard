#!/usr/bin/env python3
"""Make the dashboard's selectable fonts: static Regular + Bold, subset to Latin-1.

  make_fonts.py SRC_DIR OUT_DIR [FAMILY ...]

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
    "DejaVu Sans": (("DejaVuSans.ttf", "DejaVuSans-Bold.ttf"), {}),  # the fallback
    # The goofy ones. A one-weight family serves as its own Bold.
    "Comic Neue": (("ComicNeue-Regular.ttf", "ComicNeue-Bold.ttf"), {}),
    "Monsieur La Doulaise": (("MonsieurLaDoulaise-Regular.ttf",) * 2, {}),
    "Flow Circular": (("FlowCircular-Regular.ttf",) * 2, {}),
    "Creepster": (("Creepster-Regular.ttf",) * 2, {}),
    "Press Start 2P": (("PressStart2P-Regular.ttf",) * 2, {}),
    "UnifrakturMaguntia": (("UnifrakturMaguntia-Book.ttf",) * 2, {}),
    "Monoton": (("Monoton-Regular.ttf",) * 2, {}),
    "Antonio": ("Antonio[wght].ttf", {}),  # the LCARS skin (lcars.mjs)
    "Oxanium": ("Oxanium[wght].ttf", {}),  # the TRON skin (tron.mjs)
    # One weight, and only one file: the Regular. "Share" is a reserved name, so the cut-down copy has its own.
    "Dash Terminal": (("ShareTechMono-Regular.ttf",), {}),  # the Pip-Boy skin (pipboy.mjs)
    "Jersey 10": (("Jersey10-Regular.ttf",), {}),  # the Winamp skin (winamp.mjs)
}
WEIGHTS = {"Oxanium": (340, 600)}  # not 400 and 700: thin lines for the big digits
SAMPLE = "7:42 PM Saturday, December 5  Partly cloudy 76 Feels Humidity Wind 11 mph"

def width(font):  # advance of SAMPLE in em
    cmap, hmtx, upm = font.getBestCmap(), font["hmtx"], font["head"].unitsPerEm
    return sum(hmtx[cmap[ord(c)]][0] for c in SAMPLE if ord(c) in cmap) / upm
UNICODES = list(range(0x20, 0x7F)) + list(range(0xA0, 0x250)) + list(range(0x2010, 0x2027)) + [0x2032, 0x2033, 0x2122, 0x2212]  # Latin + Latin Extended, dashes, quotes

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

def main(src, out, only=()):
    os.makedirs(out, exist_ok=True)
    ref = width(TTFont(os.path.join(out if only else src, "DejaVuSans-Bold.ttf")))
    for family, (files, pins) in FAMILIES.items():
        if only and family not in only:
            continue
        for i, style in enumerate(("Regular", "Bold")):
            if isinstance(files, tuple) and i >= len(files):
                continue
            if isinstance(files, tuple):
                font = TTFont(os.path.join(src, files[i]))
            else:
                font = instancer.instantiateVariableFont(TTFont(os.path.join(src, files)), {"wght": WEIGHTS.get(family, (400, 700))[i], **pins})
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
            # scale: font sizes multiplier so text is no wider than DejaVu Sans (see FONTS)
            print(f"{p} {os.path.getsize(p)} bytes, scale {min(1.0, ref / width(font)):.2f}")

if __name__ == "__main__":
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2], sys.argv[3:])
