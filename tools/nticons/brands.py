#!/usr/bin/env python3
# MIT License - see LICENSE
"""Builds the NtBrands font from third_party/simple-icons.

Usage: tools/nticons/brands.py [output directory]   (default: third_party/simple-icons/font)

Writes NtBrands.ttf and codepoints.json (slug -> code point, from U+F000, never reused). Needs fontTools.
"""
import json
import os
import sys

from fontTools.fontBuilder import FontBuilder
from fontTools.pens.cu2quPen import Cu2QuPen
from fontTools.pens.transformPen import TransformPen
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.svgLib.path import parse_path
import re

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from sheet import sheet_svg
import fa as fontawesome

UPM = 1024
DESCENT = 128
FIRST = 0xF000
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "third_party", "simple-icons")


def lsb(glyph):
    """The left side bearing that TrueType wants: the x minimum of the outline."""
    if glyph.numberOfContours == 0:
        return 0
    glyph.recalcBounds(None)
    return glyph.xMin


def main():
    out = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "font"))
    os.makedirs(out, exist_ok=True)
    cp_file = os.path.join(out, "codepoints.json")
    cps = json.load(open(cp_file)) if os.path.exists(cp_file) else {}
    slugs = sorted(f[:-4] for f in os.listdir(os.path.join(ROOT, "icons")) if f.endswith(".svg"))
    nxt = max(list(cps.values()) + [FIRST - 1]) + 1
    for s in slugs:
        if s not in cps:
            cps[s] = nxt
            nxt += 1
    # Font Awesome names and code points of the logos that Font Awesome Brands has too.
    fa = fontawesome.load()
    brands_fa = {norm: n for n, e in fa.items() if "brands" in e["s"] for norm in [fontawesome.norm(n)]}
    aliases, extra = {}, {}
    for s in slugs:
        fa_name = fontawesome.BRANDS.get(s) or brands_fa.get(fontawesome.norm(s))
        if not fa_name or fa_name not in fa:
            continue
        for alias in fontawesome.alias_names(fa, fa_name):
            aliases[alias] = s
        extra[int(fa[fa_name]["u"], 16)] = s
    json.dump(dict(sorted(aliases.items())), open(os.path.join(out, "aliases.json"), "w"), indent=1)
    open(os.path.join(out, "aliases.json"), "a").write("\n")
    s24 = UPM / 24
    glyphs = {".notdef": TTGlyphPen(None).glyph()}
    cmap = {}
    for s in slugs:
        svg = open(os.path.join(ROOT, "icons", s + ".svg")).read()
        d = re.search(r'<path[^>]* d="([^"]+)"', svg).group(1)
        pen = TTGlyphPen(None)
        # Simple Icons paths are 24 x 24, y down; flip and scale into the em box.
        parse_path(d, TransformPen(Cu2QuPen(pen, 1.0, reverse_direction=False), (s24, 0, 0, -s24, 0, UPM - DESCENT)))
        glyphs[s] = pen.glyph()
        cmap[cps[s]] = s
    cmap.update({c: n for c, n in extra.items() if c not in cmap})
    order = [".notdef"] + slugs
    fb = FontBuilder(UPM, isTTF=True)
    fb.setupGlyphOrder(order)
    fb.setupCharacterMap(cmap)
    fb.setupGlyf(glyphs)
    fb.setupHorizontalMetrics({g: (UPM, lsb(glyphs[g])) for g in order})
    fb.setupHorizontalHeader(ascent=UPM - DESCENT, descent=-DESCENT)
    fb.setupNameTable({"familyName": "NtBrands", "styleName": "Regular", "uniqueFontIdentifier": "NtBrands-Regular",
                       "fullName": "NtBrands Regular", "psName": "NtBrands-Regular",
                       "licenseDescription": "Glyphs: Simple Icons, CC0 1.0. The logos are trademarks of their owners."})
    fb.setupOS2(sTypoAscender=UPM - DESCENT, sTypoDescender=-DESCENT, usWinAscent=UPM - DESCENT, usWinDescent=DESCENT,
                achVendID="NT  ")
    fb.setupPost(keepGlyphNames=True)
    fb.save(os.path.join(out, "NtBrands.ttf"))
    json.dump(dict(sorted(cps.items(), key=lambda kv: kv[1])), open(cp_file, "w"), indent=1)
    open(cp_file, "a").write("\n")
    entries = []
    titles = json.load(open(os.path.join(ROOT, "brands.json")))
    for s in slugs:
        svg = open(os.path.join(ROOT, "icons", s + ".svg")).read()
        entries.append((titles.get(s, {}).get("title", s)[:16], re.search(r'<path[^>]* d="([^"]+)"', svg).group(1), 24))
    doc = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "doc", "images", "icons")
    os.makedirs(doc, exist_ok=True)
    with open(os.path.join(doc, "ntbrands.svg"), "w") as f:
        f.write(sheet_svg(entries, 24, cols=8))
    try:
        from PIL import Image, ImageDraw, ImageFont
    except ImportError:
        return
    f = ImageFont.truetype(os.path.join(out, "NtBrands.ttf"), 48)
    cols = 14
    rows = (len(slugs) + cols - 1) // cols
    im = Image.new("RGB", (cols * 64, rows * 64), "#fafafb")
    dr = ImageDraw.Draw(im)
    for i, s in enumerate(slugs):
        dr.text(((i % cols) * 64 + 8, (i // cols) * 64 + 4), chr(cps[s]), font=f, fill="#2e3436")
    im.save(os.path.join(out, "preview.png"))


main()
