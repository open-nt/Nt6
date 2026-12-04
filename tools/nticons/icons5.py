# MIT License - see LICENSE
"""A fifth batch of icons of NtIcons, named after the Font Awesome icon that they match: arrows, charts, text, files,
messages, design and a few more. Each is drawn for Nt (nothing is traced), in the style of icons.py."""
import shapes
from shapes import *
from icons import shrink
from icons2 import pts_arc, outline


def W():
    return shapes.STROKE


def S():
    return min(shapes.STROKE, 1.6)


def bez(start, segments, n=14):
    """Points of a path of cubic segments [(c1, c2, end), ...] from `start`, for a closed outline."""
    pts, p0 = [start], start
    for c1, c2, p3 in segments:
        for i in range(1, n + 1):
            t = i / n
            u = 1 - t
            pts.append((u ** 3 * p0[0] + 3 * u * u * t * c1[0] + 3 * u * t * t * c2[0] + t ** 3 * p3[0],
                        u ** 3 * p0[1] + 3 * u * u * t * c1[1] + 3 * u * t * t * c2[1] + t ** 3 * p3[1]))
        p0 = p3
    return pts[:-1]


def tri(pts, solid, raw_inset=0.9):
    return polygon(pts) if solid else line(inset(pts, raw_inset), S(), close=True)


def diag(angle):
    """An arrow along a diagonal: angle in degrees, 0 pointing right."""
    s = line([(3, 13), (13, 3)]) + line([(6.2, 3), (13, 3), (13, 9.8)])
    return rotate(s, angle + 0)


def both(vertical=False):
    s = line([(2.5, 8), (13.5, 8)]) + line([(5.2, 4.8), (2.3, 8), (5.2, 11.2)]) + line([(10.8, 4.8), (13.7, 8), (10.8, 11.2)])
    return rotate(s, 90) if vertical else s


def angles(angle):
    s = line([(3.6, 2.8), (8.2, 8), (3.6, 13.2)]) + line([(8.6, 2.8), (13.2, 8), (8.6, 13.2)])
    return rotate(s, angle)


def caret(angle):
    def f(solid):
        pts = [(3.6, 2.2), (13, 8), (3.6, 13.8)]
        s = tri(pts, solid, 0.8)
        return rotate(s, angle)
    return f


def circle_arrow(angle):
    def f(solid):
        if solid:
            s = circle(8, 8, 7) + polygon([(4.4, 7.2), (8, 7.2), (8, 5), (12, 8), (8, 11), (8, 8.8), (4.4, 8.8)], hole=True)
        else:
            s = ring(8, 8, 6.2) + line([(4.8, 8), (10.8, 8)], S()) + line([(8.4, 5.2), (11.2, 8), (8.4, 10.8)], S())
        return rotate(s, angle)
    return f


def trend(down=False):
    s = line([(2, 11), (6, 7), (9, 10), (14, 4.5)]) + line([(10.4, 4), (14.2, 4), (14.2, 7.8)], S())
    return mirror_v(s) if down else s


def mirror_v(shape):
    return rotate(mirror(shape), 180)


def chart_simple(solid):
    return rrect(2, 8, 3, 6, 0.8) + rrect(6.5, 3, 3, 11, 0.8) + rrect(11, 6, 3, 8, 0.8)


def chart_line(solid):
    return line([(2, 2), (2, 14), (14, 14)]) + line([(4.6, 10.4), (7.6, 6.8), (10, 9), (13.6, 4.4)], S())


def chart_pie(solid):
    if solid:
        body = [(7, 9)] + pts_arc(7, 9, 6, 0, 270, 36)[::-1][::-1]
        body = [(7, 9)] + pts_arc(7, 9, 6.2, 0, 270, 40)
        wedge = [(8.4, 7.6), (8.4, 1.4)] + pts_arc(8.4, 7.6, 6.2, -90, 0, 14)[1:] + [(8.4, 7.6)]
        return polygon(body) + polygon([(8.6, 7.4)] + pts_arc(8.6, 7.4, 6.0, -90, 0, 14))
    return (line([(7, 9), (7, 3), ] , S()) + arc(7, 9, 6, 0, 270, S()) * 0 + line(pts_arc(7, 9, 5.4, 0, 270, 30), S()) + line([(7, 9), (12.4, 9)], S()) * 0
            + line([(7, 3.6), (7, 9), (12.4, 9)], S()) + line([(8.8, 7.2), (8.8, 2), (14, 2)], S()) * 0 + line(pts_arc(8.8, 7.2, 5.2, -90, 0, 12), S()) + line([(8.8, 7.2), (8.8, 2), ], S()) + line([(8.8, 7.2), (14, 7.2)], S()))


def align_justify(solid):
    return line([(2, 3), (14, 3)]) + line([(2, 6.4), (14, 6.4)]) + line([(2, 9.8), (14, 9.8)]) + line([(2, 13.2), (14, 13.2)])


def indent(solid, out=False):
    s = line([(7, 3), (14, 3)]) + line([(7, 8), (14, 8)]) + line([(2, 13), (14, 13)])
    head = polygon([(2, 4.2), (5.2, 6.4), (2, 8.6)]) if not out else polygon([(5.2, 4.2), (2, 6.4), (5.2, 8.6)])
    return s + head


def heading(solid):
    return line([(3.4, 2.4), (3.4, 13.6)]) + line([(12.6, 2.4), (12.6, 13.6)]) + line([(3.4, 8), (12.6, 8)])


def font_a(solid):
    return line([(2.4, 14), (8, 2.4), (13.6, 14)]) + line([(4.6, 10), (11.4, 10)], S())


def quote_left(solid):
    def mark(x):
        return circle(x + 2.2, 6.6, 2.3) + polygon([(x + 4.2, 6.6), (x + 4.5, 8.6), (x + 2.2, 13), (x + 0.6, 12.2), (x + 2.2, 8.4)])
    return rotate(mark(1.6) + mark(8.1), 180)


def eraser(solid):
    body = rrect(1.2, 6.2, 13.6, 5.6, 1.4) if solid else frame(1.4, 6.4, 13.2, 5.2, 1.4, min(W(), 1.6))
    s = rotate(body, -35)
    cut = rotate(line([(7.6, 6.6), (7.6, 11.4)], S()), -35)
    base = line([(2, 14.2), (14, 14.2)], S())
    return s + (cut if not solid else []) + base


def file_page(solid, kind):
    pts = [(3, 1), (9.5, 1), (13, 4.5), (13, 15), (3, 15)]
    inner = {
        "lines": [[(5.5, 8), (10.5, 8)], [(5.5, 10.6), (10.5, 10.6)], [(5.5, 13), (8.5, 13)]],
        "code": [[(6.4, 8.2), (5, 9.8), (6.4, 11.4)], [(9.6, 8.2), (11, 9.8), (9.6, 11.4)]],
        "zip": [[(8, 5.4), (8, 6.6)], [(8, 8), (8, 9.2)], [(8, 10.6), (8, 11.8)]],
        "up": [[(8, 12.4), (8, 7.6)], [(5.8, 9.6), (8, 7.4), (10.2, 9.6)]],
        "down": [[(8, 7.6), (8, 12.4)], [(5.8, 10.4), (8, 12.6), (10.2, 10.4)]],
    }[kind]
    if solid:
        s = polygon(pts)
        w = 1.2
        # the inner marks are holes made of thin rectangles and chevrons would overlap: draw lines as thin gaps
        for run in inner:
            if len(run) == 2:
                (x0, y0), (x1, y1) = run
                if x0 == x1:
                    s += rect(x0 - w / 2, min(y0, y1), w, abs(y1 - y0), hole=True)
                else:
                    s += rect(min(x0, x1), y0 - w / 2, abs(x1 - x0), w, hole=True)
        if kind == "code":
            s = polygon(pts) + polygon([(5.8, 8.6), (6.7, 7.8), (5.0, 9.8), (6.7, 11.8), (5.8, 11.0), (4.2, 9.8)], hole=True) + polygon([(10.2, 8.6), (9.3, 7.8), (11.0, 9.8), (9.3, 11.8), (10.2, 11.0), (11.8, 9.8)], hole=True)
        if kind in ("up", "down"):
            tip = [(8, 7.2), (11, 10.2), (9, 10.2), (9, 13), (7, 13), (7, 10.2), (5, 10.2)]
            if kind == "down":
                tip = [(x, 20.2 - y) for x, y in tip]
            s = polygon(pts) + polygon(tip, hole=True)
        return s
    s = line([(4, 2), (9, 2), (12, 5), (12, 14), (4, 14)], close=True) + line([(9, 2), (9, 5), (12, 5)], S())
    for run in inner:
        s += line(run, min(W(), 1.4))
    return s


def file_image(solid):
    pts = [(3, 1), (9.5, 1), (13, 4.5), (13, 15), (3, 15)]
    if solid:
        return polygon(pts) + circle(6.4, 8.4, 1.1, hole=True) + polygon([(4.6, 13), (7.2, 10.2), (8.8, 12), (10, 10.8), (11.6, 13)], hole=True)
    return (line([(4, 2), (9, 2), (12, 5), (12, 14), (4, 14)], close=True) + line([(9, 2), (9, 5), (12, 5)], S())
            + circle(6.5, 8, 0.8) + line([(5, 12.4), (7.4, 10), (9, 11.6), (10.2, 10.6), (11, 11.6)], min(W(), 1.3)))


def folder_tree(solid):
    def box(x, y):
        return rrect(x, y, 5, 3.2, 0.9) if solid else frame(x, y, 5, 3.2, 0.9, min(W(), 1.4))
    return (box(1.2, 1.6) + box(9.8, 6.6) + box(9.8, 11.6)
            + line([(3.7, 4.8), (3.7, 13.2), (9.6, 13.2)], S()) + line([(3.7, 8.2), (9.6, 8.2)], S()))


def archive_box(solid):
    lid = rrect(1.5, 2.2, 13, 3.4, 1) if solid else frame(1.6, 2.2, 12.8, 3.4, 1, min(W(), 1.5))
    body = rrect(2.6, 6.4, 10.8, 7.6, 1) if solid else frame(2.6, 5.8, 10.8, 8.2, 1, min(W(), 1.5))
    return lid + body + (rect(6.2, 8.2, 3.6, 1.2, hole=True) if solid else line([(6.2, 8.8), (9.8, 8.8)], S()))


def clipboard_list(solid):
    clip = rrect(5.3, 1.3, 5.4, 3.2, 1)
    if solid:
        return rrect(2.3, 2.8, 11.4, 12, 1.5) + clip + rect(5, 7.6, 1.2, 1.2, hole=True) + rect(7.4, 7.6, 3.6, 1.2, hole=True) + rect(5, 10.6, 1.2, 1.2, hole=True) + rect(7.4, 10.6, 3.6, 1.2, hole=True)
    return frame(2.5, 2.8, 11, 11.7, 1.5, min(W(), 1.6)) + clip + circle(5.6, 8.2, 0.7) + line([(7.6, 8.2), (10.6, 8.2)], S()) + circle(5.6, 11, 0.7) + line([(7.6, 11), (10.6, 11)], S())


def bubble(points, solid, raw):
    return outline(points, solid, raw=raw)


def comment_dots(solid):
    pts = [(2, 2.5), (14, 2.5), (14, 11), (8.8, 11), (5, 14.5), (5, 11), (2, 11)]
    s = outline(pts, solid, raw=[(3, 3.5), (13, 3.5), (13, 10), (8.4, 10), (6, 12.2), (6, 10), (3, 10)])
    dots = [(5.2, 6.7), (8, 6.7), (10.8, 6.7)]
    if solid:
        return s + sum((circle(x, y, 0.95, hole=True) for x, y in dots), [])
    return s + sum((circle(x, y, 0.75) for x, y in dots), [])


def comments(solid):
    if solid:
        return (rrect(6.2, 1.4, 8.8, 5.6, 1.6) + polygon([(11.6, 6.8), (13.6, 6.8), (13.6, 9.2)])
                + rrect(1, 7.8, 8.8, 5.6, 1.6) + polygon([(2.6, 13.2), (4.6, 13.2), (2.6, 15.2)]))
    w = min(W(), 1.5)
    return (frame(6.4, 1.6, 8.4, 5.2, 1.5, w) + line([(12, 6.6), (12, 8.8), (13.6, 6.6)], w)
            + frame(1.2, 7.8, 8.4, 5.2, 1.5, w) + line([(3.2, 12.8), (3.2, 14.8), (5, 12.8)], w))


def bubble_points(x, y, w, h, r, tail_x, tail_w, tail_h, n=8):
    """A speech bubble: a rounded rectangle with a tail down from its bottom edge at tail_x."""
    pts = []
    for cx, cy, a0 in ((x + w - r, y + r, -90), (x + w - r, y + h - r, 0)):
        pts += [(cx + r * math.cos(math.radians(a0 + 90 * i / n)), cy + r * math.sin(math.radians(a0 + 90 * i / n))) for i in range(n + 1)]
    pts += [(x + tail_x + tail_w, y + h), (x + tail_x, y + h + tail_h), (x + tail_x, y + h)]
    for cx, cy, a0 in ((x + r, y + h - r, 90), (x + r, y + r, 180)):
        pts += [(cx + r * math.cos(math.radians(a0 + 90 * i / n)), cy + r * math.sin(math.radians(a0 + 90 * i / n))) for i in range(n + 1)]
    return pts


def message(solid):
    if solid:
        return polygon(bubble_points(1.2, 1.4, 13.6, 10.2, 2.4, 3.2, 3.6, 3.0))
    d = min(W(), 1.6) / 2
    return line(bubble_points(1.2 + d, 1.4 + d, 13.6 - 2 * d, 10.2 - 2 * d, 2.4 - d, 3.2, 3.4, 2.6), 2 * d, close=True)


def envelope_open(solid):
    if solid:
        return polygon([(8, 1.6), (14.6, 6.2), (14.6, 13), (1.4, 13), (1.4, 6.2)]) + polygon([(3.2, 7.2), (8, 10.4), (12.8, 7.2), (12.8, 6.4), (8, 3.4), (3.2, 6.4)], hole=True) * 0 + polygon([(3.6, 8), (8, 10.8), (12.4, 8), (12.4, 11.6), (3.6, 11.6)], hole=True)
    return line([(2.2, 6.4), (8, 2.4), (13.8, 6.4), (13.8, 12.6), (2.2, 12.6)], close=True) + line([(2.6, 6.8), (8, 10.2), (13.4, 6.8)], S())


def inbox(solid):
    if solid:
        return polygon([(2.4, 2), (13.6, 2), (15, 9.6), (15, 13.4), (1, 13.4), (1, 9.6)]) + polygon([(3.6, 3.4), (12.4, 3.4), (13.2, 9.4), (10.4, 9.4), (9.4, 11), (6.6, 11), (5.6, 9.4), (2.8, 9.4)], hole=True)
    return line([(3.2, 2.6), (12.8, 2.6), (14.2, 9.4), (14.2, 13), (1.8, 13), (1.8, 9.4)], close=True) + line([(1.8, 9.4), (5.4, 9.4), (6.4, 11), (9.6, 11), (10.6, 9.4), (14.2, 9.4)], S())


def at_sign(solid):
    return ring(8, 8, 2.4) + arc(8, 8, 6.2, 40, 330, S()) * 0 + line(pts_arc(8, 8, 6.4, 330, 330 + 300, 40), S()) * 0 + ring(8, 8, 6.2) * 0 + arc(8, 8, 6.2, 20, 360, S()) + line([(10.4, 5.6), (10.4, 9.4), (12.6, 9.6), (13.8, 8)], S())


def bullhorn(solid):
    """A megaphone: a mouthpiece, a cone that opens to the right with a rim, a handle and two sound arcs."""
    body = [(1.4, 6.2), (4.4, 6.2), (11, 2.4), (11, 13.4), (4.4, 9.8), (1.4, 9.8)]
    sound = arc(11.2, 7.9, 3.2, -48, 48, S()) + arc(11.2, 7.9, 5.4, -40, 40, S()) * 0
    handle = line([(5.2, 10.2), (6.4, 14)], S() if not solid else 2.0)
    if solid:
        return polygon(body) + handle + arc(11.4, 7.9, 3.4, -50, 50, 1.6)
    return line(inset(body, S() / 2), S(), close=True) + handle + arc(11.4, 7.9, 3.4, -50, 50, S())


def headset(solid):
    return arc(8, 8.4, 5.6, 180, 360) + (rrect(1.4, 8.4, 3.2, 4.2, 1.2) + rrect(11.4, 8.4, 3.2, 4.2, 1.2) if solid else frame(1.4, 8.4, 3.2, 4.2, 1.2, min(W(), 1.4)) + frame(11.4, 8.4, 3.2, 4.2, 1.2, min(W(), 1.4))) + line([(13, 12.6), (13, 13.6), (9.6, 14.4)], S())


def rss(solid):
    return circle(3.4, 12.6, 1.5) + arc(3.4, 12.6, 5.2, -90, 0) + arc(3.4, 12.6, 9.6, -90, 0)


def palette(solid):
    body = pts_arc(8, 8, 6.8, 62, 392, 44) + [(11.2, 9.2), (10.6, 10.4), (9.6, 10.8), (9.8, 12.4), (11.2, 13.6)]
    body = pts_arc(8, 8, 6.8, 75, 400, 44) + [(14.5, 9.8), (12.6, 10.2), (11.4, 11.4), (11.6, 12.8)]
    d = [(4.8, 7.6), (7.6, 4.8), (11, 5.8)]
    if solid:
        return polygon(pts_arc(8, 8, 6.8, 75, 400, 44) + [(13, 9.6), (11, 10.2), (10.6, 11.8)]) + sum((circle(x, y, 1.0, hole=True) for x, y in d), [])
    return line(pts_arc(8, 8, 5.9, 75, 400, 44) + [(12.8, 9.4), (10.8, 10.2), (10.4, 11.6)], close=False) + sum((circle(x, y, 0.8) for x, y in d), [])


def crop(solid):
    return line([(4.6, 1.6), (4.6, 11.4), (14.4, 11.4)]) + line([(1.6, 4.6), (11.4, 4.6), (11.4, 14.4)])


def droplet(solid):
    pts = [(8, 1.5)] + pts_arc(8, 9.6, 4.8, -45, 225, 22)[::-1] if False else None
    ang = [(8 + 4.8 * math.cos(math.radians(a)), 9.4 + 4.8 * math.sin(math.radians(a))) for a in range(-40, 221, 10)]
    pts = [(8, 1.4)] + ang[::-1][:0] + [(8 + 4.8 * math.cos(math.radians(a)), 9.4 + 4.8 * math.sin(math.radians(a))) for a in range(-40, 221, 10)]
    pts = [(8, 1.4)] + [(8 + 4.8 * math.cos(math.radians(a)), 9.4 + 4.8 * math.sin(math.radians(a))) for a in range(-35, 216, 10)]
    return outline(pts, solid, 0.9)


def layer_group(solid):
    top = [(8, 1.8), (14.6, 5), (8, 8.2), (1.4, 5)]
    mid = line([(1.8, 8.2), (8, 11.2), (14.2, 8.2)], S())
    low = line([(1.8, 11.2), (8, 14.2), (14.2, 11.2)], S())
    return tri(top, solid) + mid + low


def ruler(solid):
    body = rotate(frame(0.5, 5.6, 15, 4.8, 1, min(W(), 1.6)) if not solid else rrect(0.5, 5.6, 15, 4.8, 1), -45)
    ticks = sum((rotate(line([(x, 5.8), (x, 7.6)], 1.0), -45) for x in (3.5, 6, 8.5, 11, 13.5)), []) if not solid else []
    return body + ticks


def pen_nib(solid):
    pts = [(8, 1.6), (13, 7), (11, 12), (8, 14.4), (5, 12), (3, 7)]
    s = tri(pts, solid)
    return s + (circle(8, 8.4, 1.1, hole=True) + rect(7.5, 9.4, 1, 4.4, hole=True) * 0 if solid else circle(8, 8.4, 0.9) + line([(8, 9.4), (8, 14.4)], S()))


def wand(solid):
    return line([(2.4, 13.6), (9.6, 6.4)], 2.0 if solid else W()) + polygon([(11, 1.6), (11.9, 4.1), (14.4, 5), (11.9, 5.9), (11, 8.4), (10.1, 5.9), (7.6, 5), (10.1, 4.1)])


def fingerprint(solid):
    from lucide import LUCIDE_FINGERPRINT, scaled, svg_points
    w = min(W() * 0.75, 1.5) if not solid else 1.6
    out = []
    for d in LUCIDE_FINGERPRINT:
        out += line(scaled(svg_points(d)[0]), w)
    return out


def id_card(solid):
    if solid:
        return rrect(1, 3, 14, 10, 1.7) + circle(5.4, 7, 1.4, hole=True) + polygon([(3.4, 11), (7.4, 11), (7.4, 9.6), (3.4, 9.6)], hole=True) + rect(9, 6, 4, 1.1, hole=True) + rect(9, 8.6, 4, 1.1, hole=True)
    return frame(1.3, 3.2, 13.4, 9.6, 1.8, min(W(), 1.6)) + ring(5.4, 7, 1.1, S()) + line([(3.6, 10.6), (7.2, 10.6)], S()) + line([(9, 6.4), (12.6, 6.4)], S()) + line([(9, 9), (12.6, 9)], S())


def ban(solid):
    return ring(8, 8, 6.2) + line([(3.6, 3.6), (12.4, 12.4)], S()) if not solid else circle(8, 8, 7) + polygon([(3.2, 4.4), (4.4, 3.2), (12.8, 11.6), (11.6, 12.8)], hole=True)


def flame(solid):
    pts = bez((8, 1.0), [((9, 4.2), (12.8, 6), (12.8, 10)), ((12.8, 12.8), (10.6, 15), (8, 15)),
                         ((5.4, 15), (3.2, 12.8), (3.2, 10)), ((3.2, 8.4), (4.2, 7), (5, 5.8)),
                         ((5.4, 7.2), (6, 8), (6.8, 8.2)), ((6.4, 5.4), (7, 3), (8, 1.0))])
    if solid:
        return polygon(pts)
    return line(shrink(pts, 0.8), S(), close=True)


def lightbulb(solid):
    """A light bulb: a round glass, a neck, and two lines of screw base."""
    arc_pts = [(8 + 4.7 * math.cos(math.radians(a)), 6.2 + 4.7 * math.sin(math.radians(a))) for a in range(128, 413, 8)]
    sil = arc_pts + [(9.8, 11.6), (6.2, 11.6)]
    if solid:
        return polygon(sil) + rrect(5.8, 12.6, 4.4, 1.3, 0.6) + rrect(6.6, 14.4, 2.8, 1.1, 0.5)
    d = min(W(), 1.6) / 2
    arc_in = [(8 + (4.7 - d) * math.cos(math.radians(a)), 6.2 + (4.7 - d) * math.sin(math.radians(a))) for a in range(128, 413, 8)]
    return (line(arc_in + [(9.8 - d, 11.6), (6.2 + d, 11.6)], 2 * d, close=True)
            + line([(5.9, 13.4), (10.1, 13.4)], S()) + line([(6.8, 15), (9.2, 15)], min(W(), 1.4)))


def plug(solid):
    """A mains plug seen from the front: two pins, a rounded body and the cable."""
    pins = line([(5.8, 1.6), (5.8, 5.2)], S()) + line([(10.2, 1.6), (10.2, 5.2)], S())
    body = [(3.6, 5.2), (12.4, 5.2), (12.4, 8.2)] + [(8 + 4.4 * math.cos(math.radians(a)), 8.2 + 4.4 * math.sin(math.radians(a))) for a in range(0, 181, 10)][1:-1] + [(3.6, 8.2)]
    cable = line([(8, 12.4), (8, 14.8)], min(W(), 2.0))
    if solid:
        return pins + polygon(body) + cable
    return pins + line(inset(body, S() / 2), S(), close=True) + cable


def gift(solid):
    """A wrapped present: a lid, a box, a ribbon down the middle and a bow of two loops."""
    w = min(W(), 1.5)
    loops = (line(bez((8, 4.6), [((7, 2.2), (4.2, 1.4), (4.2, 3)), ((4.2, 4.2), (6.4, 4.6), (8, 4.6))], 10), w, close=True)
             + line(bez((8, 4.6), [((9, 2.2), (11.8, 1.4), (11.8, 3)), ((11.8, 4.2), (9.6, 4.6), (8, 4.6))], 10), w, close=True))
    if solid:
        return (rrect(1.4, 5, 13.2, 3.4, 0.8) + rrect(2.4, 9, 11.2, 5.4, 0.8) + loops
                + rect(7.2, 5, 1.6, 3.4, hole=True) + rect(7.2, 9, 1.6, 5.4, hole=True))
    return (frame(1.6, 5, 12.8, 3.4, 0.8, w) + frame(2.6, 8.4, 10.8, 5.8, 0.8, w) + line([(8, 5.2), (8, 14)], w) + loops)


def trophy(solid):
    cup = [(4, 2), (12, 2), (11.2, 7.4), (8, 9.6), (4.8, 7.4)]
    return (tri(cup, solid, 0.9) + line([(8, 9.6), (8, 12.4)], S()) + line([(5, 14), (11, 14)]) + line([(4, 3.6), (2.2, 3.6), (2.6, 6), (4.6, 6.8)], S()) + line([(12, 3.6), (13.8, 3.6), (13.4, 6), (11.4, 6.8)], S()))


def leaf(solid):
    a, b = (3.2, 12.8), (13, 3)
    dx, dy = b[0] - a[0], b[1] - a[1]
    n = math.hypot(dx, dy)
    nx, ny = -dy / n, dx / n
    top = [(a[0] + dx * t / 20 + nx * 3.4 * math.sin(math.pi * t / 20), a[1] + dy * t / 20 + ny * 3.4 * math.sin(math.pi * t / 20)) for t in range(21)]
    bot = [(a[0] + dx * t / 20 - nx * 3.4 * math.sin(math.pi * t / 20), a[1] + dy * t / 20 - ny * 3.4 * math.sin(math.pi * t / 20)) for t in range(20, -1, -1)]
    pts = top + bot[1:-1]
    s = polygon(pts) if solid else line(shrink(pts, 0.8), S(), close=True)
    return s + line([(2, 14), (7.4, 8.6)], S())


def heart_pulse(solid):
    from icons import heart_points
    pts = heart_points()
    s = line(shrink(pts, 0.9), S(), close=True)
    ecg = line([(3.6, 8.2), (6, 8.2), (7.2, 5.8), (9, 11), (10.2, 8.2), (12.4, 8.2)], S())
    return s + ecg


def trend_up(solid):
    return trend(False)


def trend_down(solid):
    return trend(True)


def expand_arrows(solid):
    return both(False) + both(True)


ICONS = {
    "arrow-up-right": lambda s: diag(0), "arrow-down-right": lambda s: diag(90), "arrow-down-left": lambda s: diag(180),
    "arrow-up-left": lambda s: diag(270), "arrows-left-right": lambda s: both(False), "arrows-up-down": lambda s: both(True),
    "angles-right": lambda s: angles(0), "angles-down": lambda s: angles(90), "angles-left": lambda s: angles(180),
    "angles-up": lambda s: angles(270), "caret-right": caret(0), "caret-down": caret(90), "caret-left": caret(180),
    "caret-up": caret(270), "circle-arrow-right": circle_arrow(0), "circle-arrow-down": circle_arrow(90),
    "circle-arrow-left": circle_arrow(180), "circle-arrow-up": circle_arrow(270), "arrow-trend-up": trend_up,
    "arrow-trend-down": trend_down, "chart-simple": chart_simple, "chart-line": chart_line, "chart-pie": chart_pie,
    "align-justify": align_justify, "indent": indent, "outdent": lambda s: indent(s, True), "heading": heading,
    "font": font_a, "quote-left": quote_left, "eraser": eraser,
    "file-lines": lambda s: file_page(s, "lines"), "file-code": lambda s: file_page(s, "code"),
    "file-zipper": lambda s: file_page(s, "zip"), "file-arrow-up": lambda s: file_page(s, "up"),
    "file-arrow-down": lambda s: file_page(s, "down"), "file-image": file_image, "folder-tree": folder_tree,
    "box-archive": archive_box, "clipboard-list": clipboard_list, "comment-dots": comment_dots, "comments": comments,
    "message": message, "envelope-open": envelope_open, "inbox": inbox, "bullhorn": bullhorn, "headset": headset,
    "rss": rss, "palette": palette, "crop": crop, "droplet": droplet, "layer-group": layer_group, "pen-nib": pen_nib,
    "wand-magic-sparkles": wand, "fingerprint": fingerprint, "id-card": id_card, "ban": ban, "fire": flame,
    "lightbulb": lightbulb, "plug": plug, "gift": gift, "trophy": trophy, "leaf": leaf, "heart-pulse": heart_pulse,
}
