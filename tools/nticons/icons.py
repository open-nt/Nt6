# MIT License - see LICENSE
"""The icons of NtIcons, drawn for this project on a 16 x 16 grid, in an outline and a solid form.

The look follows the GNOME symbolic icons so that they sit well beside the Adwaita style: one colour, round-ended
strokes, a 1 px margin. Nothing is copied from Adwaita or any other set. Names are those of the freedesktop icon
naming specification where there is one (without "-symbolic"), so that they can stand in for a theme icon.

Each icon is a function of `solid`. The strokes of an icon (line(), arc(), ring()) take their width from the weight
that is being built, so a Light font is the same drawing with thinner strokes.
"""
import shapes
from shapes import *


def chevron(dx, dy):
    return rotate(line([(6, 3), (11, 8), (6, 13)]), math.degrees(math.atan2(dy, dx)))


def arrow(dx, dy):
    s = line([(2.5, 8), (13.5, 8)]) + line([(8, 2.5), (13.5, 8), (8, 13.5)])
    return rotate(s, math.degrees(math.atan2(dy, dx)))


def gear(solid):
    if solid:
        teeth = []
        for i in range(8):
            teeth += rotate(capsule((8, 2), (8, 3.5), 2.6), i * 45)
        return circle(8, 8, 5.2) + teeth + circle(8, 8, 2.2, hole=True)
    # An outlined gear: the profile of eight teeth drawn as a closed stroke, and a ring for the axle.
    w = min(shapes.STROKE, 1.5)
    r_out, r_in = 7.2 - w / 2, 5.2 - w / 2
    pts = []
    for i in range(8):
        a = i * 45
        for da, r in ((-13, r_in), (-8, r_out), (8, r_out), (13, r_in)):
            t = math.radians(a + da)
            pts.append((8 + r * math.sin(t), 8 - r * math.cos(t)))
    return line(pts, w, close=True) + ring(8, 8, 1.9, w)


def star(solid):
    pts = [(8 + r * math.sin(math.radians(i * 36)), 8.7 - r * math.cos(math.radians(i * 36)))
           for i, r in [(i, 7 if i % 2 == 0 else 3.2) for i in range(10)]]
    return polygon(pts) if solid else line(shrink(pts, 0.8), max(shapes.STROKE * 0.8, 1.0), close=True)


def shrink(pts, d):
    """The points moved towards their centre by d, so that a stroke of width 2d stays inside the box."""
    cx = sum(p[0] for p in pts) / len(pts)
    cy = sum(p[1] for p in pts) / len(pts)
    out = []
    for x, y in pts:
        n = math.hypot(x - cx, y - cy)
        out.append((x - (x - cx) / n * d, y - (y - cy) / n * d))
    return out


def heart_points(n=72):
    pts = []
    for i in range(n):
        t = 2 * math.pi * i / n
        x = 16 * math.sin(t) ** 3
        y = 13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t)
        pts.append((8 + x * 0.43, 7.6 - y * 0.43))
    return pts


def heart(solid):
    pts = heart_points()
    return polygon(pts) if solid else line(shrink(pts, 0.9), close=True)


def folder(solid):
    pts = [(1, 3), (6, 3), (7.5, 4.5), (15, 4.5), (15, 13), (1, 13)]
    return polygon(pts) if solid else line([(2, 4), (5.6, 4), (7.1, 5.5), (14, 5.5), (14, 12), (2, 12)], close=True)


def page(solid):
    if solid:
        fold = [(8.5, 2.6), (8.5, 5.5), (11.4, 5.5), (11.4, 4.7), (9.3, 4.7), (9.3, 2.6)]
        return (polygon([(3, 1), (9.5, 1), (13, 4.5), (13, 15), (3, 15)]) + polygon(fold, hole=True)
                + rect(5.2, 8.2, 5.6, 1.3, hole=True) + rect(5.2, 11, 5.6, 1.3, hole=True))
    return line([(4, 2), (9, 2), (12, 5), (12, 14), (4, 14)], close=True) + line([(9, 2), (9, 5), (12, 5)], shapes.STROKE * 0.8)


def save(solid):
    if solid:
        return rrect(1.5, 1.5, 13, 13, 1.5) + rect(4.5, 1.5, 6, 4, hole=True) + rect(4, 9, 8, 5.5, hole=True)
    return frame(1.5, 1.5, 13, 13, 1.5) + rect(4.5, 1.5, 6, 3.6) + rect(4.2, 8.6, 7.6, 1.6)


def trash(solid):
    s = line([(2.5, 3.5), (13.5, 3.5)]) + line([(6, 1.8), (10, 1.8)])
    if solid:
        return (s + polygon([(3.5, 5), (12.5, 5), (11.7, 14.5), (4.3, 14.5)])
                + rect(5.9, 6.6, 1.2, 6.4, hole=True) + rect(8.9, 6.6, 1.2, 6.4, hole=True))
    return s + line([(4, 5.5), (4.6, 14), (11.4, 14), (12, 5.5)]) + line([(8, 7), (8, 11.5)], 1.4)


def person(solid):
    if solid:
        body = [(8 + 6 * math.cos(math.radians(a)), 14.6 - 5.6 * math.sin(math.radians(a))) for a in range(0, 181, 6)]
        return circle(8, 4.6, 3) + polygon(body)
    shoulders = [(8 + 5.2 * math.cos(math.radians(a)), 14 + 3.9 * math.sin(math.radians(a))) for a in range(180, 361, 10)]
    return ring(8, 4.3, 2.2) + line(shoulders + [shoulders[0]], close=False) + line([(2.8, 14), (13.2, 14)])


def home(solid):
    if solid:
        return polygon([(8, 1.5), (15, 8), (13, 8), (13, 14.5), (9.5, 14.5), (9.5, 10), (6.5, 10), (6.5, 14.5),
                        (3, 14.5), (3, 8), (1, 8)])
    return line([(1.8, 8), (8, 2.4), (14.2, 8)]) + line([(3.5, 7), (3.5, 14), (12.5, 14), (12.5, 7)]) \
        + line([(6.5, 14), (6.5, 10), (9.5, 10), (9.5, 14)])


def info(solid):
    if solid:
        return circle(8, 8, 7) + circle(8, 4.6, 1.1, hole=True) + rrect(7, 7, 2, 5, 0.6, hole=True)
    return ring(8, 8, 6.2) + circle(8, 4.9, 1.0) + line([(8, 7.4), (8, 11.4)])


def warning(solid):
    if solid:
        return (polygon([(8, 1), (15.2, 14), (0.8, 14)]) + rrect(7, 5.6, 2, 4.6, 0.6, hole=True)
                + circle(8, 12, 1.0, hole=True))
    return line([(8, 2.6), (14.2, 13.4), (1.8, 13.4)], close=True) + line([(8, 6.3), (8, 9.3)], 1.6) + circle(8, 11.4, 0.9)


X_HOLE = [(5.2, 4.4), (8, 7.2), (10.8, 4.4), (11.6, 5.2), (8.8, 8), (11.6, 10.8), (10.8, 11.6), (8, 8.8),
          (5.2, 11.6), (4.4, 10.8), (7.2, 8), (4.4, 5.2)]


def error(solid):
    if solid:
        return circle(8, 8, 7) + polygon(X_HOLE, hole=True)
    return ring(8, 8, 6.2) + line([(5.6, 5.6), (10.4, 10.4)], 1.6) + line([(10.4, 5.6), (5.6, 10.4)], 1.6)


def play(solid):
    return polygon([(3.5, 1.8), (13.5, 8), (3.5, 14.2)]) if solid else line([(5, 3.4), (12.2, 8), (5, 12.6)], close=True)


def pause(solid):
    if solid:
        return rrect(3, 2, 3.8, 12, 1) + rrect(9.2, 2, 3.8, 12, 1)
    t = min(shapes.STROKE, 1.5)
    return frame(2.6, 2, 4.4, 12, 1, t) + frame(9, 2, 4.4, 12, 1, t)


def stop(solid):
    return rrect(2.5, 2.5, 11, 11, 1.5) if solid else frame(2.5, 2.5, 11, 11, 1.5)


def mail(solid):
    if solid:
        return rrect(1, 3, 14, 10, 1.5) + rrect(2.8, 4.8, 10.4, 6.4, 0.5, hole=True) + line([(2.5, 4.5), (8, 9), (13.5, 4.5)], 1.6)
    return frame(1.5, 3, 13, 10, 1.5) + line([(2.5, 4.5), (8, 9), (13.5, 4.5)], min(shapes.STROKE, 1.6))


def clock(solid):
    if solid:
        return circle(8, 8, 7) + polygon([(7.1, 3.6), (8.9, 3.6), (8.9, 7.4), (11.2, 8.8), (10.3, 10.3), (7.1, 8.4)], hole=True)
    return ring(8, 8, 6) + line([(8, 4.5), (8, 8), (10.5, 9.5)], min(shapes.STROKE, 1.6))


def refresh():
    cx = cy = 8
    r = 5.2
    a_end = 215
    end = (cx + r * math.cos(math.radians(a_end)), cy + r * math.sin(math.radians(a_end)))
    t = (-math.sin(math.radians(a_end)), math.cos(math.radians(a_end)))  # direction of travel
    n = (t[1], -t[0])
    tip = (end[0] + t[0] * 3.4, end[1] + t[1] * 3.4)
    b1 = (end[0] + n[0] * 3.0 - t[0] * 0.4, end[1] + n[1] * 3.0 - t[1] * 0.4)
    b2 = (end[0] - n[0] * 3.0 - t[0] * 0.4, end[1] - n[1] * 3.0 - t[1] * 0.4)
    return arc(cx, cy, r, -55, a_end - 6) + polygon([tip, b1, b2])


ICONS = {
    "list-add": lambda s: line([(2.5, 8), (13.5, 8)]) + line([(8, 2.5), (8, 13.5)]),
    "list-remove": lambda s: line([(2.5, 8), (13.5, 8)]),
    "window-close": lambda s: line([(3.5, 3.5), (12.5, 12.5)]) + line([(12.5, 3.5), (3.5, 12.5)]),
    "object-select": lambda s: line([(2.5, 8.5), (6, 12), (13.5, 4)]),
    "go-previous": lambda s: arrow(-1, 0),
    "go-next": lambda s: arrow(1, 0),
    "go-up": lambda s: arrow(0, -1),
    "go-down": lambda s: arrow(0, 1),
    "pan-start": lambda s: chevron(-1, 0),
    "pan-end": lambda s: chevron(1, 0),
    "pan-up": lambda s: chevron(0, -1),
    "pan-down": lambda s: chevron(0, 1),
    "open-menu": lambda s: line([(2.5, 3.5), (13.5, 3.5)]) + line([(2.5, 8), (13.5, 8)]) + line([(2.5, 12.5), (13.5, 12.5)]),
    "view-more": lambda s: circle(3, 8, 1.4) + circle(8, 8, 1.4) + circle(13, 8, 1.4),
    "edit-find": lambda s: ring(6.5, 6.5, 4.2) + line([(9.8, 9.8), (13.8, 13.8)]),
    "folder": folder,
    "text-x-generic": page,
    "document-save": save,
    "user-trash": trash,
    "emblem-system": gear,
    "avatar-default": person,
    "user-home": home,
    "starred": star,
    "emblem-favorite": heart,
    "dialog-information": info,
    "dialog-warning": warning,
    "dialog-error": error,
    "media-playback-start": play,
    "media-playback-pause": pause,
    "media-playback-stop": stop,
    "view-refresh": lambda s: refresh(),
    "network-wireless": lambda s: arc(8, 12.6, 9, -130, -50) + arc(8, 12.6, 5.4, -130, -50) + circle(8, 12.6, 1.5),
    "system-shutdown": lambda s: arc(8, 8.5, 5.8, -50, 230) + line([(8, 1.5), (8, 7.5)]),
    "preferences-system-time": clock,
    "mail-unread": mail,
}


try:  # the second batch is drawn in icons2.py
    import icons2
    ICONS.update(icons2.ICONS)
    import icons3
    ICONS.update(icons3.ICONS)
    import icons4
    ICONS.update(icons4.ICONS)
    import icons5
    ICONS.update(icons5.ICONS)
    import icons6
    ICONS.update(icons6.ICONS)
    import icons7
    ICONS.update(icons7.ICONS)
    import icons8
    ICONS.update(icons8.ICONS)
    import icons9
    ICONS.update(icons9.ICONS)
    import icons10
    ICONS.update(icons10.ICONS)
except ImportError:
    pass
