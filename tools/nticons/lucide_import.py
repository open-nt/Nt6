#!/usr/bin/env python3
# MIT License - see LICENSE
"""Writes lucide_data.py: the strokes of some Lucide icons (ISC License, see assets/icons/NOTICE.md) as SVG path data.

Usage: tools/nticons/lucide_import.py <lucide-static icons directory> name...

rect, circle, line, polyline and ellipse elements are turned into paths so that every icon is a list of path strings on
a grid of 24. A circle that Lucide fills becomes a dot (a zero-length stroke).
"""
import os
import re
import sys
import xml.etree.ElementTree as ET


def num(e, name, default=0.0):
    return float(e.get(name, default))


def rect_path(e):
    x, y, w, h = num(e, "x"), num(e, "y"), num(e, "width"), num(e, "height")
    r = num(e, "rx", num(e, "ry", 0))
    if r <= 0:
        return "M%g %gH%gV%gH%gZ" % (x, y, x + w, y + h, x)
    return ("M%g %gH%gA%g %g 0 0 1 %g %gV%gA%g %g 0 0 1 %g %gH%gA%g %g 0 0 1 %g %gV%gA%g %g 0 0 1 %g %gZ"
            % (x + r, y, x + w - r, r, r, x + w, y + r, y + h - r, r, r, x + w - r, y + h, x + r, r, r, x, y + h - r, y + r, r, r, x + r, y))


def main():
    src = sys.argv[1]
    names = sys.argv[2:]
    out = ['# MIT License - see LICENSE', '"""Strokes of Lucide icons (ISC License, see assets/icons/NOTICE.md), made by lucide_import.py."""', "", "DATA = {"]
    for name in names:
        tree = ET.parse(os.path.join(src, name + ".svg"))
        paths = []
        for e in tree.getroot().iter():
            tag = e.tag.split("}")[-1]
            if tag == "path":
                paths.append(e.get("d"))
            elif tag == "rect":
                paths.append(rect_path(e))
            elif tag == "circle":
                cx, cy, r = num(e, "cx"), num(e, "cy"), num(e, "r")
                if e.get("fill", "none") != "none":
                    paths.append("M%g %gh.01" % (cx, cy))
                else:
                    paths.append("M%g %ga%g %g 0 1 0 %g 0a%g %g 0 1 0 %g 0Z" % (cx - r, cy, r, r, 2 * r, r, r, -2 * r))
            elif tag == "line":
                paths.append("M%g %gL%g %g" % (num(e, "x1"), num(e, "y1"), num(e, "x2"), num(e, "y2")))
            elif tag == "polyline" or tag == "polygon":
                pts = re.findall(r"[-\d.]+", e.get("points"))
                pairs = list(zip(pts[0::2], pts[1::2]))
                paths.append("M" + "L".join("%s %s" % p for p in pairs) + ("Z" if tag == "polygon" else ""))
            elif tag == "ellipse":
                cx, cy, rx, ry = num(e, "cx"), num(e, "cy"), num(e, "rx"), num(e, "ry")
                paths.append("M%g %ga%g %g 0 1 0 %g 0a%g %g 0 1 0 %g 0Z" % (cx - rx, cy, rx, ry, 2 * rx, rx, ry, -2 * rx))
        out.append("    %r: [" % name)
        for p in paths:
            out.append("        %r," % p)
        out.append("    ],")
    out.append("}")
    sys.stdout.write("\n".join(out) + "\n")


main()
