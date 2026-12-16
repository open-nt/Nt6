#!/usr/bin/env python3
# MIT License - see LICENSE
"""Writes the application icons of the Nt desktop tools that have one of their own, drawn like the Nt logo
(assets/nt-logo.svg): its teal hexagon with rounded corners, flat, with a white symbol where the logo has "Nt".

    ntdesigner.svg  a form window: its title bar, two rows of a label and a field, and a button
    ntlinguist.svg  two speech bubbles, one behind the other, the front one with lines of text
    nttsnplanner.svg  three gate lanes whose open windows step across the cycle, and a clock in front
    ntmarkdown.svg  ".md" in the letters of the logo's "Nt" (Titillium Web SemiBold, as outlines), smaller to fit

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


# ".md" in Titillium Web SemiBold, the face of the logo's "Nt" (assets/brand/OFL-TitilliumWeb.txt), as outlines: the
# glyphs at 0.0955 units per font unit (the logo's letters are at 0.15; ".md" is wider, so it is scaled to the same
# x 57 to 199) and centred on the hexagon's middle line, y 94 to 162.
MARKDOWN_PATH = ("M56.85 161.3V147.55H68.03V161.3ZM90.56 161.3H80.15V113.55H90.47V116.51Q97.25 112.5 102.88 112.5"
                 "Q111.19 112.5 115.01 117.18Q123.7 112.5 132.3 112.5Q140.89 112.5 144.43 117.8"
                 "Q147.96 123.1 147.96 135.71V161.3H137.65V135.99Q137.65 128.26 136.07 125.01"
                 "Q134.49 121.76 129.53 121.76Q125.23 121.76 120.26 123.67L118.64 124.34Q119.4 126.25 119.4 136.57"
                 "V161.3H109.09V136.76Q109.09 128.26 107.56 125.01Q106.03 121.76 100.88 121.76Q96.1 121.76 92 123.67"
                 "L90.56 124.25ZM199.15 93.69V161.3H188.83V158.82Q181.86 162.35 176.04 162.35"
                 "Q166.68 162.35 162.33 156.72Q157.99 151.08 157.99 137.81Q157.99 124.53 162.81 118.52"
                 "Q167.63 112.5 177.85 112.5Q181.29 112.5 188.74 113.74V93.69ZM187.11 151.37 188.74 150.7V122.43"
                 "Q183.01 121.48 178.14 121.48Q168.49 121.48 168.49 137.52Q168.49 146.31 170.74 149.7"
                 "Q172.98 153.09 177.85 153.09Q182.72 153.09 187.11 151.37Z")


def markdown():
    """The name ending of a Markdown file, ".md", lettered like the "Nt" of the logo."""
    return f'<path fill="{WHITE}" d="{MARKDOWN_PATH}"/>'


def main():
    for name, title, body in (("ntdesigner", "Nt Designer", designer()), ("ntlinguist", "Nt Linguist", linguist()),
                              ("nttsnplanner", "Nt TSN Planner", tsnplanner()),
                              ("ntmarkdown", "Nt Markdown Viewer", markdown())):
        with open(os.path.join(HERE, name + ".svg"), "w", encoding="utf-8") as f:
            f.write(icon(title, body))
    # The documentation's copies: the same drawings, shown at 96 pixels.
    os.makedirs(DOC_IMAGES, exist_ok=True)
    sources = {name: os.path.join(HERE, name + ".svg") for name in ("ntdesigner", "ntlinguist", "nttsnplanner",
                                                                  "ntmarkdown")}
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
