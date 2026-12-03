#!/usr/bin/env python3
# MIT License - see LICENSE
"""Builds the NtIcons font and its SVGs from icons.py.

Usage: tools/nticons/build.py [output directory]   (default: assets/icons)

Writes, for the documentation, doc/images/icons/nticons-*.svg. Writes four fonts that share their code points: NtIcons.ttf (outline, regular weight), NtIcons-Light.ttf (outline,
thin strokes), NtIcons-Thin.ttf (hairlines) and NtIcons-Solid.ttf (filled shapes, heavier strokes); icons/<name>.svg (outline) and
icons/<name>-solid.svg; codepoints.json; and a contact sheet, preview.png, when Pillow is installed.
Needs fontTools (pip install fonttools). A name keeps its code point forever: new names are appended after the
highest one in codepoints.json, which is checked in.
"""
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.cu2quPen import Cu2QuPen
from fontTools.pens.ttGlyphPen import TTGlyphPen

import icons
import shapes
import fa as fontawesome
from sheet import sheet_svg

UPM = 1024
SCALE = UPM / 16
DESCENT = 128  # design y = 0 sits at 896 above the baseline, y = 16 at -128
FIRST = 0xE000


def pen_draw(shape, pen, tx):
    for c in shape:
        for s in c:
            pts = [tx(p) for p in s[1:]]
            if s[0] == "M":
                pen.moveTo(*pts)
            elif s[0] == "L":
                pen.lineTo(*pts)
            else:
                pen.curveTo(*pts)
        pen.closePath()


def svg_path(shape):
    d = []
    for c in shape:
        for s in c:
            d.append(s[0] + " ".join("%g %g" % (round(x, 3), round(y, 3)) for x, y in s[1:]))
        d.append("Z")
    return "".join(d)


VARIANTS = [
    # file, family, style, solid, stroke width
    ("NtIcons.ttf", "NtIcons", "Regular", False, 2.0),
    ("NtIcons-Light.ttf", "NtIcons Light", "Regular", False, 1.2),
    ("NtIcons-Solid.ttf", "NtIcons Solid", "Regular", True, 2.4),
    ("NtIcons-Thin.ttf", "NtIcons Thin", "Regular", False, 0.8),
]


def lsb(glyph):
    """The left side bearing that TrueType wants: the x minimum of the outline."""
    if glyph.numberOfContours == 0:
        return 0
    glyph.recalcBounds(None)
    return glyph.xMin


def build_font(path, family, style, names, cps, solid, stroke, svg_dir, extra_cmap):
    shapes.STROKE = stroke
    glyphs = {".notdef": TTGlyphPen(None).glyph()}
    cmap = {}
    for n in names:
        shape = icons.ICONS[n](solid)
        pen = TTGlyphPen(None)
        pen_draw(shape, Cu2QuPen(pen, 1.0, reverse_direction=False),
                 lambda p: (round(p[0] * SCALE), round((16 - p[1]) * SCALE - DESCENT)))
        glyphs[n] = pen.glyph()
        cmap[cps[n]] = n
        if svg_dir and (stroke == 2.0 or solid):
            with open(os.path.join(svg_dir, n + ("-solid" if solid else "") + ".svg"), "w") as f:
                f.write('<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16" viewBox="0 0 16 16">'
                        '<path fill="#222" d="%s"/></svg>\n' % svg_path(shape))
    cmap.update(extra_cmap)
    order = [".notdef"] + list(names)
    fb = FontBuilder(UPM, isTTF=True)
    fb.setupGlyphOrder(order)
    fb.setupCharacterMap(cmap)
    fb.setupGlyf(glyphs)
    fb.setupHorizontalMetrics({g: (UPM, lsb(glyphs[g])) for g in order})
    fb.setupHorizontalHeader(ascent=UPM - DESCENT, descent=-DESCENT)
    full = family.replace(" ", "")
    fb.setupNameTable({"familyName": family, "styleName": style, "uniqueFontIdentifier": full + "-" + style,
                       "fullName": family + " " + style, "psName": full + "-" + style,
                       "licenseDescription": "MIT License - see LICENSE"})
    fb.setupOS2(sTypoAscender=UPM - DESCENT, sTypoDescender=-DESCENT, usWinAscent=UPM - DESCENT, usWinDescent=DESCENT,
                achVendID="NT  ")
    fb.setupPost(keepGlyphNames=True)
    fb.save(path)


def doc_sheets(out, names, cps, Image, ImageDraw, ImageFont):
    """The sheets of the documentation: PNG in parts of 96 icons (an SVG of every stroke would be megabytes)."""
    doc = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "doc", "images", "icons")
    os.makedirs(doc, exist_ok=True)
    for old in os.listdir(doc):
        if old.startswith("nticons-"):
            os.remove(os.path.join(doc, old))
    label = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 9)
    ordered = sorted(names, key=lambda n: cps[n])
    cols, cw, ch, per = 6, 104, 88, 96
    for file, family, style, solid, stroke in VARIANTS:
        kind = "solid" if solid else "thin" if stroke < 1 else "light" if stroke < 2 else "regular"
        font = ImageFont.truetype(os.path.join(out, file), 48)
        for part in range(0, len(ordered), per):
            chunk = ordered[part:part + per]
            rows = (len(chunk) + cols - 1) // cols
            im = Image.new("RGBA", (cols * cw, rows * ch), (0, 0, 0, 0))
            d = ImageDraw.Draw(im)
            for i, n in enumerate(chunk):
                x, y = (i % cols) * cw, (i // cols) * ch
                d.rounded_rectangle([x + 22, y + 4, x + 82, y + 64], radius=6, outline=(150, 150, 160, 120))
                d.text((x + 28, y + 10), chr(cps[n]), font=font, fill=(120, 120, 132, 255))
                text = n if len(n) <= 17 else n[:16] + "."
                w = d.textlength(text, font=label)
                d.text((x + (cw - w) / 2, y + 68), text, font=label, fill=(120, 120, 132, 255))
            im.save(os.path.join(doc, "nticons-%s-%d.png" % (kind, part // per + 1)), optimize=True)


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..", "..", "assets", "icons")
    out = os.path.abspath(out)
    svg_dir = os.path.join(out, "icons")
    os.makedirs(svg_dir, exist_ok=True)
    cp_file = os.path.join(out, "codepoints.json")
    cps = json.load(open(cp_file)) if os.path.exists(cp_file) else {}
    nxt = max(list(cps.values()) + [FIRST - 1]) + 1
    names = list(icons.ICONS)
    cps = {k: v for k, v in cps.items() if k in icons.ICONS}  # an icon that was dropped before a release gives its number up
    for name in names:
        if name not in cps:
            cps[name] = nxt
            nxt += 1
    # Font Awesome names and code points: the same glyphs answer to them.
    fa = fontawesome.load()
    aliases, extra = {}, {}
    taken = set(cps.values())
    for name, fa_name in fontawesome.ICONS.items():
        if name not in cps or (fa and fa_name not in fa):
            continue
        for alias in fontawesome.alias_names(fa, fa_name):
            aliases[alias] = name
        code = fontawesome.code_of(fa, fa_name)
        if code is not None and code >= 0xE000:
            if code in taken and code != cps[name]:
                print("note: Font Awesome U+%04X (%s) is the code point of another icon; not added" % (code, fa_name))
            else:
                extra[code] = name
    for name, pro_names in fontawesome.PRO.items():
        if name in cps:
            for alias in pro_names:
                aliases.setdefault(alias, name)
    for name in names:
        if name in fa and name not in fontawesome.ICONS:
            code = fontawesome.code_of(fa, name)
            if code is not None and code >= 0xE000 and code not in taken:
                extra[code] = name
    json.dump(dict(sorted(aliases.items())), open(os.path.join(out, "aliases.json"), "w"), indent=1)
    open(os.path.join(out, "aliases.json"), "a").write("\n")
    for file, family, style, solid, stroke in VARIANTS:
        build_font(os.path.join(out, file), family, style, names, cps, solid, stroke, svg_dir, extra)
    json.dump(dict(sorted(cps.items(), key=lambda kv: kv[1])), open(cp_file, "w"), indent=1)
    open(cp_file, "a").write("\n")
    try:
        from PIL import Image, ImageDraw, ImageFont
    except ImportError:
        return
    cols = 12
    rows = (len(names) + cols - 1) // cols
    im = Image.new("RGB", (cols * 56, rows * len(VARIANTS) * 56 + 8), "#fafafb")
    d = ImageDraw.Draw(im)
    for v, (file, *_rest) in enumerate(VARIANTS):
        f = ImageFont.truetype(os.path.join(out, file), 40)
        for i, n in enumerate(names):
            d.text(((i % cols) * 56 + 8, (v * rows + i // cols) * 56 + 8), chr(cps[n]), font=f, fill="#2e3436")
    im.save(os.path.join(out, "preview.png"))
    doc_sheets(out, names, cps, Image, ImageDraw, ImageFont)


main()
