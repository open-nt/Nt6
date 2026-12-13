#!/usr/bin/env python3
# MIT License - see LICENSE
"""Writes ntlinguist.svg, the application icon of Nt Linguist: the Nt nut, a teal hexagon with a bevel, carrying two
speech bubbles, a pine one for the source text and a neon one in front for its translation. The palette and the
light (upper left, mint rim on the right) follow the Nt icon style. Run it from anywhere; the SVG is written next to
this script. It is installed in the hicolor theme as scalable/apps/ntlinguist.svg."""

import math
import os

PINE, DEEP_PINE = "#0B2E27", "#06201B"
TEAL, DEEP_TEAL = "#13977F", "#0C6655"
NEON, NEON_DEEP = "#3FD9B4", "#2BB894"

HERE = os.path.dirname(os.path.abspath(__file__))


def hexagon(cx, cy, r, corner):
    """A pointy-top hexagon of circumradius r with rounded corners, as a path."""
    pts = [(cx + r * math.cos(math.radians(-90 + 60 * i)), cy + r * math.sin(math.radians(-90 + 60 * i)))
           for i in range(6)]
    d = []
    for i in range(6):
        p0, p1, p2 = pts[i - 1], pts[i], pts[(i + 1) % 6]

        def toward(a, b, t):
            length = math.dist(a, b)
            return (a[0] + (b[0] - a[0]) * t / length, a[1] + (b[1] - a[1]) * t / length)

        a = toward(p1, p0, corner)
        b = toward(p1, p2, corner)
        d.append(("M" if i == 0 else "L") + f"{a[0]:.2f},{a[1]:.2f}")
        d.append(f"Q{p1[0]:.2f},{p1[1]:.2f} {b[0]:.2f},{b[1]:.2f}")
    return " ".join(d) + " Z"


def bubble(x, y, w, h, r, tail_x, tail_dir):
    """A rounded rectangle with a tail under it at tail_x, pointing left (-1) or right (+1)."""
    tw = 16
    tip = (tail_x + tail_dir * 14, y + h + 18)
    left, right = (tail_x - tw / 2, tail_x + tw / 2)
    return (f"M{x + r},{y} H{x + w - r} Q{x + w},{y} {x + w},{y + r} V{y + h - r} Q{x + w},{y + h} {x + w - r},{y + h} "
            f"H{right} L{tip[0]},{tip[1]} L{left},{y + h} H{x + r} Q{x},{y + h} {x},{y + h - r} V{y + r} "
            f"Q{x},{y} {x + r},{y} Z")


def bars(x, y, widths, color, opacity=1.0):
    out = []
    for i, w in enumerate(widths):
        out.append(f'<rect x="{x}" y="{y + i * 15}" width="{w}" height="8" rx="4" fill="{color}" '
                   f'fill-opacity="{opacity}"/>')
    return "\n  ".join(out)


def svg():
    return f'''<svg xmlns="http://www.w3.org/2000/svg" width="256" height="256" viewBox="0 0 256 256">
  <defs>
    <linearGradient id="rim" x1="0.15" y1="0.05" x2="0.85" y2="0.95">
      <stop offset="0" stop-color="{NEON}"/>
      <stop offset="0.45" stop-color="{TEAL}"/>
      <stop offset="1" stop-color="{DEEP_TEAL}"/>
    </linearGradient>
    <linearGradient id="face" x1="0.2" y1="0" x2="0.8" y2="1">
      <stop offset="0" stop-color="{TEAL}"/>
      <stop offset="1" stop-color="{DEEP_TEAL}"/>
    </linearGradient>
    <linearGradient id="front" x1="0.1" y1="0" x2="0.9" y2="1">
      <stop offset="0" stop-color="{NEON}"/>
      <stop offset="1" stop-color="{NEON_DEEP}"/>
    </linearGradient>
    <linearGradient id="back" x1="0" y1="0" x2="1" y2="1">
      <stop offset="0" stop-color="{PINE}"/>
      <stop offset="1" stop-color="{DEEP_PINE}"/>
    </linearGradient>
    <radialGradient id="shine" cx="0.32" cy="0.22" r="0.5">
      <stop offset="0" stop-color="#FFFFFF" stop-opacity="0.28"/>
      <stop offset="1" stop-color="#FFFFFF" stop-opacity="0"/>
    </radialGradient>
    <radialGradient id="shadow" cx="0.5" cy="0.5" r="0.5">
      <stop offset="0" stop-color="{DEEP_PINE}" stop-opacity="0.55"/>
      <stop offset="1" stop-color="{DEEP_PINE}" stop-opacity="0"/>
    </radialGradient>
  </defs>
  <path d="{hexagon(128, 128, 116, 18)}" fill="url(#rim)"/>
  <path d="{hexagon(128, 130, 100, 14)}" fill="url(#face)"/>
  <path d="{hexagon(128, 130, 100, 14)}" fill="url(#shine)"/>
  <path d="{bubble(52, 66, 104, 64, 16, 80, -1)}" fill="url(#back)"/>
  {bars(68, 82, [72, 52, 62], NEON, 0.9)}
  <ellipse cx="148" cy="174" rx="62" ry="40" fill="url(#shadow)"/>
  <path d="{bubble(98, 116, 110, 66, 16, 180, 1)}" fill="url(#front)"/>
  <path d="M{98 + 16},{117} H{208 - 16}" stroke="#FFFFFF" stroke-opacity="0.45" stroke-width="2" stroke-linecap="round"/>
  {bars(114, 132, [78, 58, 68], PINE)}
</svg>
'''


def main():
    path = os.path.join(HERE, "ntlinguist.svg")
    with open(path, "w", encoding="utf-8") as f:
        f.write(svg())


if __name__ == "__main__":
    main()
