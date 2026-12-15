#!/usr/bin/env python3
# MIT License - see LICENSE
"""Writes the application icons of the Nt desktop tools that have one of their own, drawn like the Nt logo
(assets/nt-logo.svg): its teal hexagon with rounded corners, flat, with a white symbol where the logo has "Nt".

    ntdesigner.svg  a form window: its title bar, two rows of a label and a field, and a button
    ntlinguist.svg  two speech bubbles, one behind the other, the front one with lines of text
    nttsnplanner.svg  three gate lanes whose open windows step across the cycle, and a clock in front

The symbols keep to the area the logo's letters fill (x 57 to 199, y 76 to 181) and use strokes of 12 units or more,
so that they still read at 16 pixels. Run it from anywhere; the SVGs are written next to this script and installed in
the hicolor theme as scalable/apps/org.open_nt.<tool>.svg. Copies drawn at 96 pixels go to doc/images/tools/ for the
tool's page in the documentation, with the Nt logo for ntgltfview, which has no icon of its own."""

import os

TEAL = "#13977f"
WHITE = "#ffffff"
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
DOC_IMAGES = os.path.join(ROOT, "doc", "images", "tools")
DOC_SIZE = 'width="96" height="96"'

# The hexagon of the Nt logo, exactly as assets/nt-logo.svg draws it.
HEXAGON = (f'<polygon points="128,24 218,76 218,180 128,232 38,180 38,76" fill="{TEAL}" stroke="{TEAL}" '
           f'stroke-width="24" stroke-linejoin="round"/>')


def icon(title, body):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 256 256" width="256" height="256" role="img" '
            f'aria-label="{title}">\n<title>{title}</title>\n{HEXAGON}\n{body}\n</svg>\n')


def designer():
    """A form window: the outline and title bar of a window, a label and a field on each of two rows, and a button."""
    return "\n".join([
        # The window, its title bar filled.
        f'<rect x="60" y="72" width="136" height="112" rx="12" fill="none" stroke="{WHITE}" stroke-width="12"/>',
        f'<path d="M60 84a12 12 0 0 1 12-12h112a12 12 0 0 1 12 12v16H60z" fill="{WHITE}"/>',
        # Two rows: a short label bar and a field.
        f'<rect x="76" y="114" width="26" height="12" rx="4" fill="{WHITE}"/>',
        f'<rect x="110" y="111" width="70" height="18" rx="5" fill="none" stroke="{WHITE}" stroke-width="7"/>',
        f'<rect x="76" y="141" width="26" height="12" rx="4" fill="{WHITE}"/>',
        f'<rect x="110" y="138" width="70" height="18" rx="5" fill="none" stroke="{WHITE}" stroke-width="7"/>',
        # The button, bottom right, filled.
        f'<rect x="138" y="162" width="42" height="12" rx="4" fill="{WHITE}"/>',
    ])


def linguist():
    """Two speech bubbles: one behind, drawn as an outline, and one in front, filled, with two lines of text cut out
    of it in the teal of the hexagon."""
    back = ("M70 74h70a14 14 0 0 1 14 14v42a14 14 0 0 1-14 14H96l-20 18v-18h-6a14 14 0 0 1-14-14V88a14 14 0 0 1 "
            "14-14z")
    front = ("M118 112h68a14 14 0 0 1 14 14v40a14 14 0 0 1-14 14h-6v18l-20-18h-42a14 14 0 0 1-14-14v-40a14 14 0 0 1 "
             "14-14z")
    return "\n".join([
        f'<path d="{back}" fill="none" stroke="{WHITE}" stroke-width="12" stroke-linejoin="round"/>',
        # The front bubble with a teal rim, so that it sits clearly over the one behind.
        f'<path d="{front}" fill="{WHITE}" stroke="{TEAL}" stroke-width="8" stroke-linejoin="round"/>',
        f'<rect x="120" y="132" width="64" height="11" rx="5.5" fill="{TEAL}"/>',
        f'<rect x="120" y="152" width="44" height="11" rx="5.5" fill="{TEAL}"/>',
    ])


def tsnplanner():
    """A gate schedule: three lanes, a thin rail each, with the window in which each lane's gate is open, one after the
    other across the cycle; in front, bottom right, a clock with a teal rim and hands, for the time every device
    shares."""
    rails = [f'<rect x="58" y="{y + 7}" width="140" height="6" rx="3" fill="{WHITE}"/>' for y in (78, 108, 138)]
    windows = [
        f'<rect x="58" y="78" width="40" height="20" rx="6" fill="{WHITE}"/>',
        f'<rect x="102" y="108" width="52" height="20" rx="6" fill="{WHITE}"/>',
        f'<rect x="158" y="138" width="40" height="20" rx="6" fill="{WHITE}"/>',
    ]
    clock = [
        f'<circle cx="166" cy="166" r="32" fill="{WHITE}" stroke="{TEAL}" stroke-width="9"/>',
        f'<path d="M166 166V146M166 166h14" fill="none" stroke="{TEAL}" stroke-width="8" stroke-linecap="round" '
        f'stroke-linejoin="round"/>',
    ]
    return "\n".join(rails + windows + clock)


def main():
    for name, title, body in (("ntdesigner", "Nt Designer", designer()), ("ntlinguist", "Nt Linguist", linguist()),
                              ("nttsnplanner", "Nt TSN Planner", tsnplanner())):
        with open(os.path.join(HERE, name + ".svg"), "w", encoding="utf-8") as f:
            f.write(icon(title, body))
    # The documentation's copies: the same drawings, shown at 96 pixels.
    os.makedirs(DOC_IMAGES, exist_ok=True)
    sources = {name: os.path.join(HERE, name + ".svg") for name in ("ntdesigner", "ntlinguist", "nttsnplanner")}
    sources["ntgltfview"] = os.path.join(ROOT, "assets", "nt-logo.svg")
    for name, source in sources.items():
        with open(source, encoding="utf-8") as f:
            svg = f.read()
        if 'width="256" height="256"' not in svg:
            raise SystemExit(f"{source}: no 256-pixel size to replace")
        with open(os.path.join(DOC_IMAGES, name + ".svg"), "w", encoding="utf-8") as f:
            f.write(svg.replace('width="256" height="256"', DOC_SIZE, 1))


if __name__ == "__main__":
    main()
