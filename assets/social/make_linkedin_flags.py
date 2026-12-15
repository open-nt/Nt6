#!/usr/bin/env python3
"""Builds the LinkedIn post about Nt Flags (1080 x 1350, 4:5) into the directory given as argv[1], in a folder of its own.

It reuses the helpers of make_linkedin.py (everything above its first post), so it looks like the other posts.
Needs Pillow, rsvg-convert and the Titillium Web fonts (see tilelib.py). The flags are the pictures of doc/images/flags,
which the Nt Flags tests write; the ones shown are those QCountryFlag constructs from the official specification.
"""
import sys

_src = open(__import__("os").path.join(__import__("os").path.dirname(__import__("os").path.abspath(__file__)), "make_linkedin.py")).read()
exec(compile(_src.split("# 1 ----")[0], "make_linkedin.py", "exec"))  # noqa: S102

FLAGS = f"{tilelib.REPO}/doc/images/flags"
CPP_TYPES |= {"QCountryFlag", "QImage", "QByteArray"}
CALLS |= {"toImage", "toSvg"}
NAME = "nt-flags-1-country-flags"

t, y = lesson(1, ["Every flag,", "one class."], label="NT ONLY  ·  NT FLAGS")
t.d.rectangle((PAD * S, 200 * S, (W - PAD) * S, 250 * S), fill=t.img.getpixel((PAD * S, 252 * S)))  # over "LESSON 01"
t.text(PAD, 214, "A MODULE QT DOES NOT HAVE", FONT("SemiBold", 26), NEON)

# twelve flags, each fitted into its cell and framed
codes = ["no", "jp", "fr", "de", "gb", "ch", "au", "us", "ua", "se", "it", "nz"]
cols, gap, top = 6, 16, 500
cw = (W - 2 * PAD - (cols - 1) * gap) / cols
ch = 84
for i, code in enumerate(codes):
    flag = svg_to_image(open(f"{FLAGS}/{code}.svg").read(), cw * S)
    if flag.height > ch * S:
        flag = flag.resize((int(flag.width * ch * S / flag.height), ch * S), Image.LANCZOS)
    x = PAD + (i % cols) * (cw + gap) + (cw - flag.width / S) / 2
    yy = top + (i // cols) * (ch + gap + 26) + (ch - flag.height / S) / 2
    t.rrect((x - 2, yy - 2, x + flag.width / S + 2, yy + flag.height / S + 2), 4, fill=LINE)
    t.paste(flag, x, yy)
    t.text(PAD + (i % cols) * (cw + gap) + cw / 2, top + (i // cols) * (ch + gap + 26) + ch + 16, code.upper(), FONT("SemiBold", 18), MUTED, "mm")
y = top + 2 * (ch + gap + 26)

y = code_panel(t, y + 4, [
    'QCountryFlag flag("NO");',
    "QImage icon = flag.toImage(32);  // 44 x 32",
    "QByteArray svg = flag.toSvg();   // any size",
], size=27, tag="Nt::Flags")
y = bullet(t, PAD, y + 22, "Look a flag up by its ISO 3166 code or a QLocale::Territory.", 28)
y = bullet(t, PAD, y + 10, "Sharp at every size: as an image, as SVG or with QPainter.", 28)
takeaway(t, "More than 200 flags, and none of them approximated.")
t.save(f"{NAME}/{NAME}.png")
