# MIT License - see LICENSE
"""Icons of NtIcons that follow Lucide's strokes (ISC License, see assets/icons/NOTICE.md), drawn with the strokes and
weights of Nt: tools, chips, buildings, a briefcase, a standing person and thumbs. Where an icon has a body, Solid
fills it."""
import shapes
from shapes import *
from lucide import scaled, subpaths
from lucide_data import DATA


def stroke_width(solid):
    return 1.5 if solid else min(shapes.STROKE * 0.72, 1.45)


def paths(name):
    """Each path of the icon as a list of its (scaled points, closed) subpaths."""
    out = []
    for d in DATA[name]:
        out.append([(scaled(pts), closed) for pts, closed in subpaths(d)])
    return out


def lucide(name, solid, fill=(), skip=(), holes=()):
    w = stroke_width(solid)
    out = []
    for i, subs in enumerate(paths(name)):
        for pts, closed in subs:
            if solid and i in fill:
                out += polygon(pts)
            if solid and i in skip:
                continue
            out += line(pts, w, close=closed)
    return out + (sum(holes, []) if solid else [])


def at(x, y):
    return 0.6 * x + 0.8, 0.6 * y + 0.8


def thumbs_up(solid):
    return lucide("thumbs-up", solid, fill=(0,), skip=(1,), holes=(rect(4.5, 7.2, 1.0, 6.4, hole=True),))


def thumbs_down(solid):
    return lucide("thumbs-down", solid, fill=(0,), skip=(1,), holes=(rect(10.5, 2.4, 1.0, 6.4, hole=True),))


def wrench(solid):
    return lucide("wrench", solid, fill=(0,))


def hammer(solid):
    return lucide("hammer", solid, fill=(2,))


def screwdriver(solid):
    return lucide("screwdriver", solid, fill=(0, 1))


def microchip(solid):
    holes = tuple(rect(at(10, y)[0], at(10, y)[1] - 0.5, 2.4, 1.0, hole=True) for y in (7, 12, 17))
    return lucide("microchip", solid, fill=(9,), skip=(0, 1, 2), holes=holes)


def building(solid):
    dots = [at(x, y) for y in (6, 10, 14) for x in (8, 12, 16)]
    door = [(x, min(y, 13.5)) for x, y in paths("building")[9][0][0]]
    holes = tuple(circle(x, y, 0.65, hole=True) for x, y in dots) + (polygon(door, hole=True),)
    return lucide("building", solid, fill=(10,), skip=tuple(range(0, 10)), holes=holes)


def briefcase(solid):
    return lucide("briefcase-business", solid, fill=(3,), skip=(0, 2))


def person(solid):
    return lucide("person-standing", solid)


ICONS = {
    "thumbs-up": thumbs_up, "thumbs-down": thumbs_down, "wrench": wrench, "hammer": hammer,
    "screwdriver": screwdriver, "microchip": microchip, "building": building, "briefcase": briefcase, "person": person,
}
