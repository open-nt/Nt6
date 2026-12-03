# MIT License - see LICENSE
"""Icons of NtIcons that follow Lucide's strokes (ISC License, see assets/icons/NOTICE.md), drawn with the strokes and
weights of Nt, named after the Font Awesome icon that they match: money, computing and offices. Solid is a bolder
stroke."""
import math
import shapes
from shapes import *
from lucide import scaled, subpaths
from lucide_data import DATA

# The Font Awesome name -> the Lucide icon that the strokes come from.
MAP = {
    # money
    "dollar-sign": "dollar-sign", "euro-sign": "euro", "sterling-sign": "pound-sterling", "yen-sign": "japanese-yen",
    "indian-rupee-sign": "indian-rupee", "ruble-sign": "russian-ruble", "franc-sign": "swiss-franc",
    "bitcoin-sign": "bitcoin", "piggy-bank": "piggy-bank", "vault": "vault", "scale-balanced": "scale", "stamp": "stamp",
    # computing
    "tv": "tv", "tablet": "tablet", "desktop": "monitor", "computer": "computer", "mobile-screen": "smartphone",
    "memory": "memory-stick", "satellite-dish": "satellite-dish", "tower-cell": "radio-tower",
    "code-commit": "git-commit-horizontal", "code-fork": "git-fork", "code-merge": "git-merge",
    "code-compare": "git-compare", "cube": "box", "cubes": "boxes", "sitemap": "network", "chart-gantt": "chart-gantt",
    "chart-area": "chart-area", "chart-column": "chart-column", "chart-bar": "chart-bar", "bug-slash": "bug-off",
    "folder-closed": "folder-closed", "file-audio": "file-audio", "file-video": "file-video", "file-pen": "file-pen",
    "file-circle-check": "file-check", "file-circle-xmark": "file-x", "file-export": "file-output",
    "file-import": "file-input", "clone": "copy", "list-ol": "list-ordered", "paragraph": "pilcrow",
    "strikethrough": "strikethrough", "subscript": "subscript", "superscript": "superscript", "highlighter": "highlighter",
    "table": "table",
    # offices
    "book": "book", "address-book": "contact", "calendar-days": "calendar-days", "clipboard": "clipboard",
    "clipboard-check": "clipboard-check", "glasses": "glasses", "note-sticky": "sticky-note", "paperclip": "paperclip",
    "pen": "pen", "industry": "factory", "city": "building-2", "signature": "signature", "chalkboard": "presentation",
}


def width(solid):
    return 1.7 if solid else min(shapes.STROKE * 0.72, 1.45)


def draw(lucide_name, solid):
    w = width(solid)
    out = []
    for d in DATA[lucide_name]:
        for pts, closed in subpaths(d):
            out += line(scaled(pts), w, close=closed)
    return out


def at(x, y):
    return 0.6 * x + 0.8, 0.6 * y + 0.8


def bar(p, q, t=1.0):
    """A thin straight hole from p to q (in Lucide's coordinates) as one polygon."""
    (x0, y0), (x1, y1) = at(*p), at(*q)
    n = math.hypot(x1 - x0, y1 - y0)
    nx, ny = -(y1 - y0) / n * t / 2, (x1 - x0) / n * t / 2
    return polygon([(x0 + nx, y0 + ny), (x1 + nx, y1 + ny), (x1 - nx, y1 - ny), (x0 - nx, y0 - ny)], hole=True)


def dot(p, r=0.7):
    x, y = at(*p)
    return circle(x, y, r, hole=True)


def sub(lucide_name, i):
    """The scaled points of the first subpath of path i of an icon."""
    return scaled(subpaths(DATA[lucide_name][i])[0][0])


def strokes(lucide_name, indices):
    out = []
    for i in indices:
        for pts, closed in subpaths(DATA[lucide_name][i]):
            out += line(scaled(pts), width(True), close=closed)
    return out


def body(lucide_name, fill, stroke=(), holes=()):
    """Solid: the body filled, a few strokes outside it, and the details cut out of the body."""
    out = []
    for i in fill:
        out += polygon(sub(lucide_name, i))
        out += line(sub(lucide_name, i), 0.8, close=True)  # as wide as the outline weights
    return out + strokes(lucide_name, stroke) + sum(holes, [])


SOLID = {
    "tv": lambda: body("tv", (1,), (0,)),
    "tablet": lambda: body("tablet", (0,), holes=(dot((12, 18)),)),
    "monitor": lambda: body("monitor", (0,), (1, 2)),
    "smartphone": lambda: body("smartphone", (0,), holes=(dot((12, 18)),)),
    "computer": lambda: body("computer", (3, 4), holes=(bar((12, 18), (18, 18)), dot((6, 18)), bar((8, 6), (9, 6)))),
    "folder-closed": lambda: body("folder-closed", (0,), holes=(bar((3.5, 10), (20.5, 10)),)),
    "book": lambda: body("book", (0,), holes=(bar((8, 17.6), (18, 17.6), 0.9), bar((8, 5.6), (17, 5.6), 0.9))),
    "clipboard": lambda: body("clipboard", (0, 1), holes=(bar((7.4, 6.6), (16.6, 6.6), 0.8),)),
    "clipboard-check": lambda: body("clipboard-check", (0, 1), holes=(polygon([at(8.6, 14), at(9.6, 13), at(11, 14.4), at(14.4, 11), at(15.4, 12), at(11, 16.4)], hole=True),)),
    "sticky-note": lambda: body("sticky-note", (0,), holes=(bar((15.4, 4.4), (15.4, 7.8), 0.9), bar((16.8, 8.6), (20, 8.6), 0.9))),
    "calendar-days": lambda: body("calendar-days", (2,), (0, 1), holes=(bar((4.2, 9), (19.8, 9)),) + tuple(dot(p, 0.95) for p in ((8, 13), (12, 13), (16, 13), (8, 17), (12, 17), (16, 17)))),
    "factory": lambda: body("factory", (2,), holes=tuple(dot(p, 0.9) for p in ((8, 16), (12, 16), (16, 16)))),
    "piggy-bank": lambda: body("piggy-bank", (0,), (2,), holes=(dot((16, 10), 0.8),)),
    "contact": lambda: body("contact", (4,), (0, 2), holes=(circle(*at(12, 10), 1.9, hole=True), bar((9, 17), (15, 17), 1.0))),
    "vault": lambda: body("vault", (0,), holes=(circle(*at(12, 12), 1.4, hole=True),) + tuple(dot(p, 0.8) for p in ((7.5, 7.5), (16.5, 7.5), (7.5, 16.5), (16.5, 16.5)))
                          + tuple(bar(a, b) for a, b in (((7.9, 7.9), (10.6, 10.6)), ((13.4, 10.6), (16.1, 7.9)), ((7.9, 16.1), (10.6, 13.4)), ((13.4, 13.4), (16.1, 16.1))))),
}


def make(lucide_name):
    def f(solid):
        if solid and lucide_name in SOLID:
            return SOLID[lucide_name]()
        return draw(lucide_name, solid)
    return f


ICONS = {fa: make(lucide) for fa, lucide in MAP.items()}
