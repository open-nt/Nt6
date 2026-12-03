# MIT License - see LICENSE
"""A sixth batch of icons of NtIcons, named after the Font Awesome icon that they match: money, people, weather, maps,
travel, tools, code, food and a few more. Each is drawn for Nt (nothing is traced), in the style of icons.py."""
import shapes
from shapes import *
from icons import shrink
from icons2 import pts_arc, outline
from icons3 import cloud_points
from icons5 import bez


def W():
    return shapes.STROKE


def S():
    return min(shapes.STROKE, 1.6)


def poly(pts, solid, d=None):
    """A closed shape: filled, or as a stroke inside the same box (the polygon moved inward by half the stroke)."""
    if solid:
        return polygon(pts)
    w = S()
    return line(inset(pts, w / 2 if d is None else d), w, close=True)


def ellipse(cx, cy, rx, ry, a0=0, a1=360, n=32):
    return [(cx + rx * math.cos(math.radians(a0 + (a1 - a0) * i / n)), cy + ry * math.sin(math.radians(a0 + (a1 - a0) * i / n)))
            for i in range(n + 1)]


def wallet(solid):
    if solid:
        return rrect(1.2, 3.6, 13.6, 10, 2) + rrect(9.2, 7.2, 5.6, 3.4, 1.4, hole=True) + circle(11.2, 8.9, 0.7)
    return frame(1.4, 3.6, 13.2, 9.8, 2, S()) + frame(9.2, 7.2, 5.4, 3.4, 1.4, S()) + circle(11.3, 8.9, 0.7)


def coins(solid):
    """Three coins stacked with a gap between them (a database is one tall cylinder)."""
    out = []
    for y in (2.4, 6.4, 10.4):
        top = ellipse(8, y + 1.8, 5.2, 1.8, 180, 360, 18)
        bot = ellipse(8, y + 3.4, 5.2, 1.8, 0, 180, 18)
        if solid:
            out += polygon(top + bot)
        else:
            w = min(W(), 1.4)
            out += line(ellipse(8, y + 1.8, 4.8, 1.5, 0, 360, 24), w, close=True) + line(ellipse(8, y + 3.2, 4.8, 1.5, 0, 180, 14), w)
            out += line([(3.2, y + 1.8), (3.2, y + 3.2)], w) + line([(12.8, y + 1.8), (12.8, y + 3.2)], w)
    return out


def receipt(solid):
    zig = [(3.4, 1.6), (12.6, 1.6), (12.6, 14.4), (11.1, 13.2), (9.6, 14.4), (8.1, 13.2), (6.6, 14.4), (5.1, 13.2), (3.4, 14.4)]
    if solid:
        return polygon(zig) + rect(5.4, 4.4, 5.2, 1.1, hole=True) + rect(5.4, 7, 5.2, 1.1, hole=True) + rect(5.4, 9.6, 3, 1.1, hole=True)
    return poly(zig, False) + line([(5.8, 5), (10.2, 5)], 1.2) + line([(5.8, 7.8), (10.2, 7.8)], 1.2) + line([(5.8, 10.6), (8.4, 10.6)], 1.2)


def percent(solid):
    return line([(12.6, 3.4), (3.4, 12.6)]) + (circle(4.6, 4.6, 2.2) + circle(11.4, 11.4, 2.2) if solid else ring(4.6, 4.6, 1.5, S()) + ring(11.4, 11.4, 1.5, S()))


def calculator(solid):
    keys = [(x, y) for y in (7.2, 9.6, 12) for x in (5.2, 7.4, 9.6)]
    if solid:
        s = rrect(2.8, 1.2, 10.4, 13.6, 1.8) + rect(4.6, 3, 6.8, 2.4, hole=True)
        for x, y in keys:
            s += rect(x, y, 1.2, 1.2, hole=True)
        return s
    s = frame(3, 1.4, 10, 13.2, 1.8, min(W(), 1.5)) + rect(5, 3.4, 6, 2.2)
    for x, y in keys:
        s += rect(x, y, 1.2, 1.2)
    return s


def person_plus(mark):
    def f(solid):
        if solid:
            s = circle(6, 4.8, 2.8) + polygon([(0.8, 14.2), (1.4, 11.2), (3.4, 9), (8.6, 9), (10.6, 11.2), (11.2, 14.2)])
        else:
            s = ring(6, 4.8, 2.0, S()) + arc(6, 14, 4.6, 180, 360, S()) + line([(1.4, 14), (10.6, 14)], S())
        cx, cy = 13, 7
        if mark == "plus":
            s += line([(cx, cy - 2.2), (cx, cy + 2.2)], S()) + line([(cx - 2.2, cy), (cx + 2.2, cy)], S())
        elif mark == "minus":
            s += line([(cx - 2.2, cy), (cx + 2.2, cy)], S())
        elif mark == "check":
            s += line([(cx - 2.2, cy + 0.2), (cx - 0.6, cy + 1.8), (cx + 2.4, cy - 1.6)], S())
        else:
            s += line([(cx - 1.8, cy - 1.8), (cx + 1.8, cy + 1.8)], S()) + line([(cx + 1.8, cy - 1.8), (cx - 1.8, cy + 1.8)], S())
        return s
    return f


def person(solid):
    head = circle(8, 2.8, 1.8)
    if solid:
        return head + rrect(4.6, 5.4, 6.8, 5.2, 1.4) + rrect(5.4, 10, 2.2, 5, 1) + rrect(8.4, 10, 2.2, 5, 1)
    return ring(8, 2.9, 1.3, S()) + frame(4.8, 5.4, 6.4, 5, 1.4, S()) + line([(6.4, 10.4), (6.4, 14.4)], S()) + line([(9.6, 10.4), (9.6, 14.4)], S())


def cloud_sun(solid):
    c = [(x + 2.2, y + 1.6) for x, y in cloud_points(0, 0.78)]
    if solid:
        s = polygon(c)
        sun = circle(5.2, 5, 2.4)
    else:
        w = S()
        c = [(x + 2.2, y + 1.6) for x, y in cloud_points(0, 0.78, w / 2 / 0.78)]
        s = line(c, w, close=True)
        sun = arc(5.2, 5, 2.2, 90, 330, w)
    rays = sum((rotate(line([(5.2, 0.8), (5.2, 1.8)], S()), a, 5.2, 5) for a in (-45, 0, 45, 90, -90)), [])
    rays += rotate(line([(5.2, 0.8), (5.2, 1.8)], S()), -135, 5.2, 5)
    return s + sun + rays


def snowflake(solid):
    s = []
    for a in (0, 60, 120):
        s += rotate(line([(8, 1.4), (8, 14.6)]), a)
    for a in range(0, 360, 60):
        s += rotate(line([(6.6, 3.4), (8, 2.2), (9.4, 3.4)], S()), a)
    return s


def wind(solid):
    w = S()
    return (line([(1.8, 6.4), (9, 6.4)], w) + arc(9, 4.2, 2.2, 90, -90, w) + line([(1.8, 9.8), (12, 9.8)], w) + arc(12, 12, 2.2, -90, 90, w) * 0
            + arc(12, 11.8, 2.0, -90, 120, w) + line([(3.6, 13.2), (7.6, 13.2)], w))


def umbrella(solid):
    canopy = ellipse(8, 8, 6.6, 6, 180, 360, 24)
    if solid:
        return polygon(canopy) + line([(8, 8), (8, 13)], S()) + arc(6.6, 13, 1.4, 0, 180, S())
    return line(canopy + [(14.6, 8)], close=True, w=S()) if False else line(canopy, S()) + line([(1.4, 8), (14.6, 8)], S()) + line([(8, 8), (8, 13)], S()) + arc(6.6, 13, 1.4, 0, 180, S())


def thermometer(solid):
    tube = ellipse(8, 3.4, 1.7, 1.7, 180, 360, 10)
    pts = tube + ellipse(8, 11.4, 3.3, 3.3, -61, 241, 36)
    if solid:
        return polygon(pts) + rect(7.45, 6.2, 1.1, 3.6, hole=True) + circle(8, 11.4, 1.2, hole=True)
    return line(shrink(pts, 0.7), S(), close=True) + line([(8, 6.4), (8, 11.4)], S()) + circle(8, 11.6, 1.5)


def map_fold(solid):
    pts = [(1.4, 3.6), (5.4, 2), (10.6, 3.8), (14.6, 2.2), (14.6, 12.4), (10.6, 14), (5.4, 12.2), (1.4, 13.8)]
    if solid:
        return polygon(pts) + polygon([(5.4, 2.6), (6.2, 2.9), (6.2, 12.6), (5.4, 12.2)], hole=True) * 0
    return line([(2.2, 4.2), (5.4, 3), (10.6, 4.8), (13.8, 3.4), (13.8, 11.8), (10.6, 13), (5.4, 11.2), (2.2, 12.8)], close=True, w=S()) + line([(5.4, 3.2), (5.4, 11.4)], S()) + line([(10.6, 4.8), (10.6, 13)], S())


def location_arrow(solid):
    pts = [(14.6, 1.4), (9.4, 14.6), (7.2, 8.8), (1.4, 6.6)]
    return poly(pts, solid, 1.0)


def compass(solid):
    needle = rotate([[("M", (8, 3.6)), ("L", (9.5, 8)), ("L", (8, 12.4)), ("L", (6.5, 8))]], 45)
    if solid:
        return circle(8, 8, 7) + polygon([(8, 3.6), (9.6, 8), (8, 12.4), (6.4, 8)], hole=True) * 0 + [rotate_contour(c) for c in []]
    return ring(8, 8, 6.2) + line([(10.8, 5.2), (9, 9), (5.2, 10.8), (7, 7), (10.8, 5.2)], S())


def rotate_contour(c):
    return c


def building(solid):
    wins = [(x, y) for y in (3.8, 6.6, 9.4) for x in (5.4, 9)]
    if solid:
        s = rrect(3.2, 1.2, 9.6, 13.6, 1) + rect(6.8, 11.4, 2.4, 3.4, hole=True) * 0
        for x, y in wins:
            s += rect(x, y, 1.6, 1.4, hole=True)
        return s + rect(6.9, 12, 2.2, 2.8, hole=True)
    s = frame(3.4, 1.4, 9.2, 13.2, 1, min(W(), 1.5))
    for x, y in wins:
        s += rect(x, y, 1.6, 1.4)
    return s + line([(8, 11.6), (8, 14.4)], 1.6)


def landmark(solid):
    roof = [(8, 1.4), (14.6, 5.2), (1.4, 5.2)]
    cols = [3.4, 6.2, 9.8, 12.6]
    s = poly(roof, solid, 0.9)
    for x in cols:
        s += rect(x - 0.7, 6.6, 1.4, 5.2) if solid else line([(x, 6.8), (x, 11.6)], S())
    return s + rrect(1.4, 12.6, 13.2, 2, 0.6) if solid else s + line([(1.8, 13.6), (14.2, 13.6)], S())


def shop(solid):
    awning = [(2, 2), (14, 2), (15, 6.2), (1, 6.2)]
    if solid:
        return polygon(awning) + polygon([(2.4, 7.2), (13.6, 7.2), (13.6, 14.4), (2.4, 14.4)]) + rect(6.8, 10, 2.4, 4.4, hole=True)
    return poly(awning, False) + frame(2.6, 7.4, 10.8, 7, 0.6, S()) + line([(8, 14.2), (8, 10.6)], S())


def plane(solid):
    half = [(8, 1.2), (9.1, 3), (9.1, 6.2), (14.8, 10.4), (14.8, 12), (9.1, 10), (9.1, 12.6), (11.2, 14), (11.2, 15), (8, 14.2)]
    pts = half + [(16 - x, y) for x, y in reversed(half[1:-1])]
    shape = poly(pts, solid, 0.9)
    return rotate(shape, 45)


def car(solid):
    body = [(1.2, 10), (1.2, 7.6), (3.2, 6.6), (4.8, 3.8), (11.2, 3.8), (12.8, 6.6), (14.8, 7.6), (14.8, 10)]
    win = [(5.6, 4.8), (7.6, 4.8), (7.6, 6.4), (4.8, 6.4)], [(8.4, 4.8), (10.4, 4.8), (11.2, 6.4), (8.4, 6.4)]
    wheels = circle(4.6, 10.6, 1.9) + circle(11.4, 10.6, 1.9)
    if solid:
        return polygon(body) + sum((polygon(w, hole=True) for w in win), []) + wheels
    return poly(body, False) + line([(3.2, 6.8), (12.8, 6.8)], min(W(), 1.2)) + wheels


def bus(solid):
    if solid:
        return rrect(1.6, 1.6, 12.8, 10.8, 1.8) + rect(3, 3.4, 10, 3.6, hole=True) + circle(4.8, 14.2, 1.2) + circle(11.2, 14.2, 1.2) + circle(4.6, 9.8, 0.7, hole=True) + circle(11.4, 9.8, 0.7, hole=True)
    return frame(1.8, 1.8, 12.4, 10.4, 1.8, S()) + line([(2, 7), (14, 7)], S()) + circle(4.8, 14.2, 1.1) + circle(11.2, 14.2, 1.1) + circle(4.8, 9.6, 0.6) + circle(11.2, 9.6, 0.6)


def bicycle(solid):
    return (ring(3.8, 10.8, 2.6, S()) + ring(12.2, 10.8, 2.6, S())
            + line([(3.8, 10.8), (6.6, 5.6), (10.4, 5.6), (12.2, 10.8)], S()) + line([(6.6, 5.6), (8.4, 10.8), (3.8, 10.8)], S())
            + line([(10.4, 5.6), (11.4, 3.2), (9.8, 3.2)], S()) + line([(5.6, 4.4), (7.6, 4.4)], S()))


def truck(solid):
    cab = [(9.8, 5.4), (12.8, 5.4), (14.8, 8.4), (14.8, 11), (9.8, 11)]
    if solid:
        return rrect(1, 2.8, 8.6, 8.2, 1) + polygon(cab) + circle(4.6, 12.2, 1.9) + circle(11.6, 12.2, 1.9) + polygon([(10.8, 6.4), (12.4, 6.4), (13.4, 8.2), (10.8, 8.2)], hole=True)
    return frame(1.2, 3, 8.4, 7.6, 1, min(W(), 1.5)) + poly(cab, False) + ring(4.6, 12.2, 1.2, S()) + ring(11.6, 12.2, 1.2, S())


def briefcase(solid):
    handle = line([(5.8, 4.4), (5.8, 2.8), (10.2, 2.8), (10.2, 4.4)], S())
    if solid:
        return rrect(1.2, 4.4, 13.6, 9.6, 1.6) + handle + rect(7, 7.6, 2, 1.6, hole=True)
    return frame(1.4, 4.4, 13.2, 9.4, 1.6, S()) + handle + line([(1.6, 9), (14.4, 9)], S())


def hammer(solid):
    w = 2.2 if solid else W()
    head = rotate(rrect(6.2, 2, 8.4, 3.4, 0.9) if solid else frame(6.2, 2, 8.4, 3.4, 0.9, min(W(), 1.5)), 45, 10.4, 3.7)
    return head + line([(2.6, 13.6), (9.6, 6.6)], w)


def wrench(solid):
    w = 2.2 if solid else W()
    return arc(10.4, 5.6, 3.5, -15, 285, S()) + line([(7.8, 8.2), (2.4, 13.6)], w) + line([(11.6, 5.4), (13.4, 3.6)], S()) * 0


def screwdriver(solid):
    return (capsule((2.2, 13.8), (5, 11), 3.2 if solid else max(W() * 1.5, 2.4)) + line([(5.6, 10.4), (13, 3)], 1.2) + polygon([(13, 1.6), (14.6, 3.2), (13.4, 4.4), (11.8, 2.8)]))


def gear_shape(cx, cy, r, teeth, solid, w):
    pts = []
    for i in range(teeth):
        a = i * 360 / teeth
        for da, rr in ((-0.32, r - 1.4), (-0.18, r), (0.18, r), (0.32, r - 1.4)):
            t = math.radians(a + da * 360 / teeth)
            pts.append((cx + rr * math.sin(t), cy - rr * math.cos(t)))
    if solid:
        return polygon(pts) + circle(cx, cy, r * 0.32, hole=True)
    return line(inset(pts, w / 2), w, close=True) + ring(cx, cy, r * 0.3, w)


def gears(solid):
    return gear_shape(5.4, 5.8, 4.4, 8, solid, 1.3) + gear_shape(11.4, 11.2, 3.4, 6, solid, 1.3)


def database(solid):
    top = ellipse(8, 3.6, 5.4, 2, 0, 360, 24)
    if solid:
        s = polygon(top)
        for y in (6.6, 10.6):
            s += polygon(ellipse(8, y - 0.6, 5.4, 2, 180, 360, 16) + ellipse(8, y + 2.2, 5.4, 2, 0, 180, 16))
        return s
    w = S()
    return (line(ellipse(8, 3.6, 5.2, 1.9, 0, 360, 24), w, close=True) + line([(2.8, 3.6), (2.8, 12.4)], w) + line([(13.2, 3.6), (13.2, 12.4)], w)
            + line(ellipse(8, 7.6, 5.2, 1.9, 0, 180, 14), w) + line(ellipse(8, 12.4, 5.2, 1.9, 0, 180, 14), w))


def microchip(solid):
    s = rrect(4.2, 4.2, 7.6, 7.6, 1.2) if solid else frame(4.2, 4.2, 7.6, 7.6, 1.2, S())
    for t in (6, 8, 10):
        s += line([(t, 1.6), (t, 4)], 1.2) + line([(t, 12), (t, 14.4)], 1.2) + line([(1.6, t), (4, t)], 1.2) + line([(12, t), (14.4, t)], 1.2)
    return s + (rect(6.6, 6.6, 2.8, 2.8, hole=True) if solid else [])


def code_branch(solid):
    return (circle(4.6, 3.2, 1.6) + circle(4.6, 12.8, 1.6) + circle(11.4, 5, 1.6) * 0 + ring(11.4, 4.8, 1.2, S()) + line([(4.6, 4.8), (4.6, 11.2)], S())
            + line([(11.4, 6), (11.4, 7.6), (9.6, 9.4), (4.6, 9.4)], S()))


def dice(solid):
    pips = [(5, 5), (11, 5), (8, 8), (5, 11), (11, 11)]
    if solid:
        s = rrect(1.4, 1.4, 13.2, 13.2, 2.6)
        for x, y in pips:
            s += circle(x, y, 1.0, hole=True)
        return s
    s = frame(1.6, 1.6, 12.8, 12.8, 2.6, S())
    for x, y in pips:
        s += circle(x, y, 0.9)
    return s


def utensils(solid):
    fork = line([(3.6, 1.8), (3.6, 5.8), (5.4, 7), (7.2, 5.8), (7.2, 1.8)], S()) + line([(5.4, 7), (5.4, 14.4)], S()) + line([(5.4, 1.8), (5.4, 5.6)], S())
    knife = line([(10.8, 14.4), (10.8, 2)], S()) + (polygon([(10.8, 2), (13, 4.6), (13, 9), (10.8, 9)]) if solid else line([(10.8, 2), (13, 4.6), (13, 9), (10.8, 9)], S()))
    return fork + knife


def mug_hot(solid):
    body = rrect(2.2, 6, 8.8, 8, 1.8) if solid else frame(2.4, 6.2, 8.4, 7.6, 1.8, S())
    return (body + arc(11, 9.6, 2.4, -90, 90, S()) + line([(4.8, 4.6), (4.2, 3.4), (4.8, 2.2)], S()) + line([(8, 4.6), (7.4, 3.4), (8, 2.2)], S()))


def wine_glass(solid):
    bowl = [(4.2, 1.8), (11.8, 1.8), (10.8, 6.4), (8, 8.6), (5.2, 6.4)]
    return poly(bowl, solid) + line([(8, 8.6), (8, 13.6)], S()) + line([(5, 14.4), (11, 14.4)], S())


def flask(solid):
    pts = [(6.2, 1.6), (9.8, 1.6), (9.8, 6.4), (14, 13), (14, 14.4), (2, 14.4), (2, 13), (6.2, 6.4)]
    if solid:
        return polygon(pts) + polygon([(4.4, 11.6), (11.6, 11.6), (12.4, 12.8), (3.6, 12.8)], hole=True)
    return poly(pts, False) + line([(4.2, 11), (11.8, 11)], S())


def atom(solid):
    s = []
    for a in (0, 60, 120):
        s += rotate(line(ellipse(8, 8, 6.6, 2.6, 0, 360, 36), min(W(), 1.4), close=True), a)
    return s + circle(8, 8, 1.4)


def pills(solid):
    """A capsule, tilted, with one half filled."""
    outer = rotate(rrect(0.8, 5.4, 14.4, 5.2, 2.6) if solid else frame(0.8, 5.4, 14.4, 5.2, 2.6, S()), -45)
    half = [(3.4, 5.4)] + [(3.4 - 2.6 * math.sin(math.radians(a)), 8 - 2.6 * math.cos(math.radians(a))) for a in range(0, 181, 15)][1:-1] + [(3.4, 10.6), (8, 10.6), (8, 5.4)]
    left = rotate(polygon(half), -45)
    if solid:
        return outer + rotate(rect(7.7, 5.4, 0.6, 5.2, hole=True), -45)
    return outer + left


def thumbs(up=True):
    def f(solid):
        pts = [(6, 6.8), (8.6, 1.8), (10.2, 2.4), (9.6, 6), (13.6, 6), (14.4, 7), (13.2, 13.4), (12.4, 14.2), (6, 14.2)]
        s = poly(pts, solid, 0.9) + (rrect(1.4, 6.6, 3.2, 7.6, 0.8) if solid else frame(1.6, 6.8, 2.8, 7.2, 0.8, S()))
        return s if up else rotate(s, 180)
    return f


def table_cells(solid):
    if solid:
        s = []
        for x in (1.6, 5.9, 10.2):
            for y in (1.6, 5.9, 10.2):
                s += rrect(x, y, 4.2, 4.2, 0.8)
        return s
    w = min(W() * 0.7, 1.2)
    return frame(1.6, 1.6, 12.8, 12.8, 2.2, w) + line([(5.9, 1.8), (5.9, 14.2)], w) + line([(10.1, 1.8), (10.1, 14.2)], w) + line([(1.8, 5.9), (14.2, 5.9)], w) + line([(1.8, 10.1), (14.2, 10.1)], w)


def gauge(solid):
    return arc(8, 10, 6.2, 180, 360) + line([(8, 10), (11.2, 5.6)], S()) + (circle(8, 10, 1.6) if solid else ring(8, 10, 1.0, S())) + line([(1.8, 10), (3, 10)], S()) + line([(13, 10), (14.2, 10)], S())


def cloud_arrow(up=True):
    def f(solid):
        w = S()
        pts = cloud_points(-0.6, 0.94)
        arrow = [(8, 12.2), (8, 6)] if up else [(8, 6), (8, 12.2)]
        head = [(5.8, 8.2), (8, 6), (10.2, 8.2)] if up else [(5.8, 10), (8, 12.2), (10.2, 10)]
        if solid:
            hole = [(8, 5.6), (11, 8.6), (9, 8.6), (9, 12), (7, 12), (7, 8.6), (5, 8.6)]
            if not up:
                hole = [(x, 17.6 - y) for x, y in hole]
            return polygon(pts) + polygon(hole, hole=True)
        return line(cloud_points(-0.6, 0.94, w / 2 / 0.94), w, close=True) + line(arrow, w) + line(head, w)
    return f


def battery_level(level):
    def f(solid):
        body = (rrect(1.3, 4.3, 11.8, 7.4, 1.6) + rect(13.6, 6.6, 1.4, 2.8)) if solid else frame(1.5, 4.5, 11.5, 7, 1.5) + rect(13.6, 6.6, 1.2, 2.8)
        width = 8.4 * level
        if solid:
            return body + (rect(3, 6, 8.4, 4, hole=True)) + (rect(3, 6, width, 4) if width > 0 else [])
        return body + (rect(3.8, 6.6, 6.4 * level, 2.8) if level > 0 else [])
    return f


ICONS = {
    "wallet": wallet, "coins": coins, "receipt": receipt, "percent": percent, "calculator": calculator,
    "user-plus": person_plus("plus"), "user-minus": person_plus("minus"), "user-check": person_plus("check"),
    "user-xmark": person_plus("x"), "person": person, "cloud-sun": cloud_sun, "snowflake": snowflake, "wind": wind,
    "umbrella": umbrella, "temperature-half": thermometer, "map": map_fold, "location-arrow": location_arrow,
    "compass": compass, "building": building, "landmark": landmark, "shop": shop, "plane": plane, "car": car,
    "bus": bus, "bicycle": bicycle, "truck": truck, "briefcase": briefcase, "hammer": hammer, "wrench": wrench,
    "screwdriver": screwdriver, "gears": gears, "database": database, "microchip": microchip,
    "code-branch": code_branch, "dice": dice, "utensils": utensils, "mug-hot": mug_hot, "wine-glass": wine_glass,
    "flask": flask, "atom": atom, "pills": pills, "thumbs-up": thumbs(True), "thumbs-down": thumbs(False),
    "table-cells": table_cells, "gauge": gauge, "cloud-arrow-up": cloud_arrow(True), "cloud-arrow-down": cloud_arrow(False),
    "battery-half": battery_level(0.5), "battery-quarter": battery_level(0.25), "battery-empty": battery_level(0),
}
