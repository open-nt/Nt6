#!/usr/bin/env python3
# MIT License - see LICENSE
"""Writes doc/images/icons/pack-<id>.svg: a sheet of common icons of each pack of third_party/icon-packs, for the docs.

Usage: tools/nticons/packsheet.py     (needs fontTools)
"""
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.ttLib import TTFont
from sheet import sheet_svg

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
PACKS = os.path.join(ROOT, "third_party", "icon-packs")
OUT = os.path.join(ROOT, "doc", "images", "icons")

# The icons that everybody needs, by the words that the packs use; the first name that matches a word is taken.
WORDS = ["house", "home", "magnifying-glass", "search", "user", "gear", "settings", "cog", "heart", "star", "bell", "envelope", "mail",
         "calendar", "camera", "cloud", "download", "upload", "trash", "pencil", "edit", "lock", "eye", "folder", "file", "image",
         "music", "play", "pause", "plus", "minus", "check", "x", "close", "arrow-right", "chevron-right", "list", "menu",
         "info", "warning", "question", "link", "share", "copy", "save", "printer", "phone", "map-pin", "globe", "sun", "moon",
         "wifi", "bluetooth", "battery", "code", "terminal", "bug", "git-branch", "package"]


def pick(names, count=48):
    chosen, seen = [], set()
    for w in WORDS:
        for n in (w, w + "-simple", w + "-outline"):
            if n in names and n not in seen:
                chosen.append(n)
                seen.add(n)
                break
        if len(chosen) == count:
            break
    return chosen


def main():
    os.makedirs(OUT, exist_ok=True)
    packs = json.load(open(os.path.join(PACKS, "packs.json")))
    for pid, info in packs.items():
        names = json.load(open(os.path.join(PACKS, info["names"])))
        font = TTFont(os.path.join(PACKS, info["font"]))
        cmap = font.getBestCmap()
        gs = font.getGlyphSet()
        upm = font["head"].unitsPerEm
        asc, desc = font["hhea"].ascent, font["hhea"].descent
        entries = []
        for n in pick(names):
            code = int(names[n], 16)
            gname = cmap.get(code)
            if not gname:
                continue
            pen = SVGPathPen(gs)
            gs[gname].draw(pen)
            width = gs[gname].width or upm
            side = max(upm, asc - desc, width)
            # a box of `side` units around the glyph: its line box (descent to ascent) centered, the glyph centered
            dx = (side - width) / 2
            top = (asc + desc) / 2 + side / 2
            d = pen.getCommands()
            entries.append((n[:18], side, d, dx, top))
        # one SVG path per entry needs the transform folded in: scale, flip and shift by hand in a group
        out = []
        cols, cw, ch, icon = 8, 104, 88, 48
        rows = (len(entries) + cols - 1) // cols
        out.append('<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" viewBox="0 0 %d %d" role="img">'
                   % (cols * cw, rows * ch, cols * cw, rows * ch))
        out.append('<style>.i{fill:#2e3436}.t{fill:#5e5c64;font:10px sans-serif}.c{fill:none;stroke:#e1e1e3}'
                   '@media (prefers-color-scheme:dark){.i{fill:#eeeeec}.t{fill:#a0a0a8}.c{stroke:#3a3a40}}</style>')
        for i, (label, side, d, dx, top) in enumerate(entries):
            x, y = (i % cols) * cw, (i // cols) * ch
            k = icon / side
            out.append('<rect class="c" x="%g" y="%g" width="%d" height="%d" rx="6"/>' % (x + (cw - icon) / 2 - 4, y + 4, icon + 8, icon + 8))
            out.append('<path class="i" transform="translate(%g %g) scale(%g %g) translate(%g %g)" d="%s"/>'
                       % (x + (cw - icon) / 2, y + 8, k, -k, dx, -top, d))
            out.append('<text class="t" x="%g" y="%g" text-anchor="middle">%s</text>' % (x + cw / 2, y + icon + 28, label))
        out.append('</svg>')
        with open(os.path.join(OUT, "pack-%s.svg" % pid), "w") as f:
            f.write("\n".join(out) + "\n")
        print(pid, len(entries))


main()
