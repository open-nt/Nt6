#!/usr/bin/env python3
# MIT License - see LICENSE
"""Writes nttsnplanner.svg, the application icon of the TSN Planner: the Nt nut, a teal hexagon with a bevel,
carrying a pine card with three gate lanes whose open windows step across the cycle, a dashed line where the cycle
repeats, and a neon clock in front for the time every device shares. The palette and the light (upper left, mint rim
on the right) follow the Nt icon style; it is drawn as a pair to ntlinguist.svg. Run it from anywhere; the SVG is
written next to this script. It is installed in the hicolor theme as scalable/apps/org.open_nt.nttsnplanner.svg."""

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


def lanes(x, y, width):
    """Three gate lanes: a faint track each, and the windows in which the lane's gate is open, one after another
    across the cycle, as in the planner's schedule view."""
    out = []
    windows = [[(0.0, 0.16)], [(0.16, 0.52)], [(0.52, 1.0)]]
    colours = [NEON, TEAL, NEON_DEEP]
    for row, spans in enumerate(windows):
        top = y + row * 19
        out.append(f'<rect x="{x}" y="{top}" width="{width}" height="11" rx="5.5" fill="{TEAL}" fill-opacity="0.22"/>')
        for start, end in spans:
            out.append(f'<rect x="{x + start * width:.1f}" y="{top}" width="{(end - start) * width:.1f}" height="11" '
                       f'rx="5.5" fill="{colours[row]}"/>')
    return "\n  ".join(out)


def clock(cx, cy, r):
    """A neon clock face with pine hands at ten past two, and a soft shadow under it."""
    ticks = []
    for i in range(12):
        a = math.radians(30 * i)
        inner = r - (7 if i % 3 == 0 else 4)
        ticks.append(f'<line x1="{cx + inner * math.sin(a):.1f}" y1="{cy - inner * math.cos(a):.1f}" '
                     f'x2="{cx + (r - 1.5) * math.sin(a):.1f}" y2="{cy - (r - 1.5) * math.cos(a):.1f}" '
                     f'stroke="{PINE}" stroke-width="{2.4 if i % 3 == 0 else 1.4}" stroke-linecap="round"/>')
    hour = math.radians(60 + 5)
    minute = math.radians(60)
    return f'''<ellipse cx="{cx + 4}" cy="{cy + 8}" rx="{r + 4}" ry="{r - 2}" fill="url(#shadow)"/>
  <circle cx="{cx}" cy="{cy}" r="{r + 4}" fill="{PINE}"/>
  <circle cx="{cx}" cy="{cy}" r="{r}" fill="url(#front)"/>
  <circle cx="{cx}" cy="{cy}" r="{r}" fill="url(#shine)"/>
  {"".join(ticks)}
  <line x1="{cx}" y1="{cy}" x2="{cx + r * 0.48 * math.sin(hour):.1f}" y2="{cy - r * 0.48 * math.cos(hour):.1f}" stroke="{PINE}" stroke-width="4" stroke-linecap="round"/>
  <line x1="{cx}" y1="{cy}" x2="{cx + r * 0.72 * math.sin(-minute + math.pi * 2 - math.pi / 3):.1f}" y2="{cy - r * 0.72 * math.cos(-minute + math.pi * 2 - math.pi / 3):.1f}" stroke="{PINE}" stroke-width="3" stroke-linecap="round"/>
  <circle cx="{cx}" cy="{cy}" r="3.2" fill="{PINE}"/>'''


def svg():
    card_x, card_y, card_w, card_h = 50, 74, 156, 92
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
  <ellipse cx="132" cy="{card_y + card_h + 4}" rx="80" ry="12" fill="url(#shadow)"/>
  <rect x="{card_x}" y="{card_y}" width="{card_w}" height="{card_h}" rx="16" fill="url(#back)"/>
  <path d="M{card_x + 16},{card_y + 1} H{card_x + card_w - 16}" stroke="{NEON}" stroke-opacity="0.35" stroke-width="2" stroke-linecap="round"/>
  {lanes(card_x + 16, card_y + 20, card_w - 32)}
  <line x1="{card_x + card_w - 16}" y1="{card_y + 12}" x2="{card_x + card_w - 16}" y2="{card_y + card_h - 12}" stroke="{NEON}" stroke-opacity="0.7" stroke-width="2" stroke-dasharray="4 4" stroke-linecap="round"/>
  {clock(170, 176, 26)}
</svg>
'''


def main():
    path = os.path.join(HERE, "nttsnplanner.svg")
    with open(path, "w", encoding="utf-8") as f:
        f.write(svg())


if __name__ == "__main__":
    main()
