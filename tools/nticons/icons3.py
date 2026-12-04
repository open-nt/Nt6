# MIT License - see LICENSE
"""A third batch of icons of NtIcons, in the same style as icons.py: media, devices, files, weather and views."""
import shapes
from shapes import *
from icons import shrink
from icons2 import pts_arc, outline


def W():
    return shapes.STROKE


def S():
    """A thinner stroke for small details."""
    return min(shapes.STROKE, 1.6)


def undo(solid, mirrored=False):
    s = (line([(5, 6.5), (9.5, 6.5)]) + arc(9.5, 10, 3.5, -90, 90) + line([(9.5, 13.5), (5, 13.5)])
         + polygon([(1.6, 6.5), (5.8, 3.2), (5.8, 9.8)]))
    return mirror(s) if mirrored else s


def clear(solid):
    body = [(5.4, 2.8), (14.2, 2.8), (14.2, 13.2), (5.4, 13.2), (1.6, 8)]
    if solid:
        x = [(9.4 + (px - 8) * 0.7, 8 + (py - 8) * 0.7) for px, py in
             [(5.2, 4.4), (8, 7.2), (10.8, 4.4), (11.6, 5.2), (8.8, 8), (11.6, 10.8), (10.8, 11.6), (8, 8.8),
              (5.2, 11.6), (4.4, 10.8), (7.2, 8), (4.4, 5.2)]]
        return polygon(body) + polygon(x, hole=True)
    return line([(5.4, 3.8), (13.2, 3.8), (13.2, 12.2), (5.4, 12.2), (2.8, 8)], close=True) \
        + line([(7.6, 6.2), (10.8, 9.8)], S()) + line([(10.8, 6.2), (7.6, 9.8)], S())


def select_all(solid):
    s = []
    for a, b in ((3.4, 6.4), (9.6, 12.6)):
        s += line([(a, 2.6), (b, 2.6)]) + line([(a, 13.4), (b, 13.4)]) + line([(2.6, a), (2.6, b)]) + line([(13.4, a), (13.4, b)])
    return s


def folder_open(solid):
    back = [(1, 3), (6, 3), (7.5, 4.5), (13, 4.5), (13, 6.6), (3.4, 6.6), (1, 13)]
    front = [(3.9, 7.8), (15, 7.8), (12.6, 13.4), (1.5, 13.4)]
    if solid:
        return polygon(back) + polygon(front)
    return (line([(2, 12), (2, 3.8), (5.6, 3.8), (7, 5.2), (12.2, 5.2), (12.2, 6.6)], S())
            + line([(4.6, 9), (14, 9), (11.9, 12.6), (2.7, 12.6)], close=True, w=S()))


def folder_new(solid):
    pts = [(1, 3), (6, 3), (7.5, 4.5), (15, 4.5), (15, 13), (1, 13)]
    plus = [(7.3, 6.8), (8.7, 6.8), (8.7, 8.3), (10.2, 8.3), (10.2, 9.7), (8.7, 9.7), (8.7, 11.2), (7.3, 11.2),
            (7.3, 9.7), (5.8, 9.7), (5.8, 8.3), (7.3, 8.3)]
    if solid:
        return polygon(pts) + polygon([(x + 0.7, y) for x, y in plus], hole=True)
    return (line([(2, 4), (5.6, 4), (7.1, 5.5), (14, 5.5), (14, 12), (2, 12)], close=True)
            + line([(8, 7.2), (8, 10.6)], S()) + line([(6.3, 8.9), (9.7, 8.9)], S()))


def fullscreen(solid, restore=False):
    if restore:
        return (line([(2, 5.5), (5.5, 5.5), (5.5, 2)]) + line([(10.5, 2), (10.5, 5.5), (14, 5.5)])
                + line([(14, 10.5), (10.5, 10.5), (10.5, 14)]) + line([(5.5, 14), (5.5, 10.5), (2, 10.5)]))
    return (line([(2, 6), (2, 2), (6, 2)]) + line([(10, 2), (14, 2), (14, 6)]) + line([(14, 10), (14, 14), (10, 14)])
            + line([(6, 14), (2, 14), (2, 10)]))


def sort(solid, up=True):
    ys = [(3.5, 5), (8, 9), (12.5, 13)]
    if not up:
        ys = [(3.5, 13), (8, 9), (12.5, 5)]
    return sum((line([(2, y), (x, y)]) for y, x in ys), [])


def first(solid, last=False):
    s = line([(3.2, 3), (3.2, 13)]) + line([(11, 3.5), (6.5, 8), (11, 12.5)])
    return mirror(s) if last else s


def skip(solid, backward=False):
    tri = [(3, 2.8), (11, 8), (3, 13.2)]
    s = (polygon(tri) if solid else line([(4.2, 4.8), (9.2, 8), (4.2, 11.2)], S(), close=True)) + rrect(11.6, 2.8, 2, 10.4, 0.9)
    return mirror(s) if backward else s


def seek(solid, backward=False):
    a, b = [(1.5, 3.2), (8, 8), (1.5, 12.8)], [(8, 3.2), (14.5, 8), (8, 12.8)]
    if solid:
        s = polygon(a) + polygon(b)
    else:
        s = (line([(3, 5.4), (6.1, 8), (3, 10.6)], close=True) + line([(9.5, 5.4), (12.6, 8), (9.5, 10.6)], close=True))
    return mirror(s) if backward else s


def eject(solid):
    tri = [(1.8, 9.3), (8, 2.4), (14.2, 9.3)]
    return (polygon(tri) if solid else line([(3.8, 8), (8, 3.8), (12.2, 8)], close=True)) + rrect(2, 11, 12, 2.8, 0.9)


def headphones(solid):
    cup = (lambda x: rrect(x, 8.4, 3.4, 6, 1.3)) if solid else (lambda x: frame(x, 8.4, 3.4, 6, 1.3, min(W(), 1.5)))
    return arc(8, 8.6, 5.4, 180, 360) + line([(2.6, 8.6), (2.6, 10)]) + line([(13.4, 8.6), (13.4, 10)]) + cup(1.3) + cup(11.3)


def monitor(solid):
    body = rrect(1.3, 2, 13.4, 9.2, 1.4) if solid else frame(1.5, 2.2, 13, 8.8, 1.4)
    return body + line([(8, 11), (8, 13.6)]) + line([(5, 14), (11, 14)])


def laptop(solid):
    screen = rrect(3, 2.5, 10, 7.5, 1) if solid else frame(3, 2.5, 10, 7.5, 1)
    base = [(1.2, 11.2), (14.8, 11.2), (13.6, 13.6), (2.4, 13.6)]
    return screen + (polygon(base) if solid else line([(2.4, 12.2), (13.6, 12.2)], S()) + line([(2, 12.2), (2, 12.2)], S()))


def keyboard(solid):
    """A keyboard seen from above: three rows of keys and a space bar."""
    k = 1.3  # the width of a key
    row1 = [3.4 + 2.15 * i for i in range(5)]   # centers of the keys of the top row
    row2 = [4.45 + 2.15 * i for i in range(4)]  # the second row is shifted by half a key
    keys = [(x - k / 2, 5.4, k, k) for x in row1] + [(x - k / 2, 7.9, k, k) for x in row2]
    space = (5.2, 10.1, 5.6, k)
    if solid:
        s = rrect(0.9, 2.8, 14.2, 10.4, 1.8)
        for x, y, w, h in keys + [space]:
            s += rect(x, y, w, h, hole=True)
        return s
    s = frame(1.2, 3.1, 13.6, 9.8, 1.7, min(W(), 1.3))
    for x, y, w, h in keys + [space]:
        s += rect(x, y, w, h)
    return s


def mouse(solid):
    if solid:
        return rrect(3.8, 1.2, 8.4, 13.6, 4.2) + rect(7.2, 3.2, 1.6, 3.2, hole=True)
    return frame(4, 1.4, 8, 13.2, 4, min(W(), 1.8)) + line([(8, 3.4), (8, 6.2)], min(W(), 1.6))


def gamepad(solid):
    body = rrect(1, 4.2, 14, 8, 3.8)
    if solid:
        return (body + rect(4.2, 6.6, 3.2, 1.2, hole=True) * 0 + polygon([(4.3, 7.4), (5.4, 7.4), (5.4, 6.3), (6.4, 6.3),
                (6.4, 7.4), (7.5, 7.4), (7.5, 8.4), (6.4, 8.4), (6.4, 9.5), (5.4, 9.5), (5.4, 8.4), (4.3, 8.4)], hole=True)
                + circle(10.4, 7.1, 0.9, hole=True) + circle(12, 8.8, 0.9, hole=True))
    return (frame(1.3, 4.4, 13.4, 7.6, 3.6, min(W(), 1.6)) + line([(5.6, 6.6), (5.6, 9.6)], min(W(), 1.5))
            + line([(4.1, 8.1), (7.1, 8.1)], min(W(), 1.5)) + circle(10.4, 7.2, 0.9) + circle(12, 8.9, 0.9))


def harddisk(solid):
    if solid:
        return rrect(1.2, 4.6, 13.6, 7, 1.5) + circle(11.6, 8.1, 0.9, hole=True) + rect(3, 7.5, 5.5, 1.2, hole=True)
    return frame(1.5, 4.8, 13, 6.6, 1.5) + circle(11.4, 8.1, 0.8) + line([(3.6, 8.1), (7.6, 8.1)], min(W(), 1.5))


def usbstick(solid):
    body = rrect(3.8, 5.4, 8.4, 9, 1.4) if solid else frame(3.8, 5.4, 8.4, 9, 1.4)
    plug = rect(5.4, 1.4, 5.2, 4.2) if solid else frame(5.4, 1.4, 5.2, 4.2, 0.4, min(W(), 1.4))
    return body + plug + (circle(8, 10, 1.1, hole=True) if solid else circle(8, 10, 0.9))


def wired(solid):
    def box(x, y, w, h):
        return rrect(x, y, w, h, 0.9) if solid else frame(x, y, w, h, 0.9, min(W(), 1.5))
    return (box(5.4, 1.4, 5.2, 3.8) + box(1.2, 11, 4.4, 3.6) + box(10.4, 11, 4.4, 3.6)
            + line([(8, 5.2), (8, 8)], min(W(), 1.6)) + line([(3.4, 11), (3.4, 8), (12.6, 8), (12.6, 11)], min(W(), 1.6)))


def server(solid):
    def row(y):
        if solid:
            return rrect(1.5, y, 13, 5, 1.2) + circle(4.2, y + 2.5, 0.8, hole=True) + rect(7, y + 2, 5.2, 1, hole=True)
        return frame(1.7, y, 12.6, 5, 1.2, min(W(), 1.6)) + circle(4.4, y + 2.5, 0.75) + line([(7, y + 2.5), (11.6, y + 2.5)], min(W(), 1.4))
    return row(2) + row(9)


def bluetooth(solid):
    return line([(4.2, 5), (11.6, 11), (8, 14.4), (8, 1.6), (11.6, 5), (4.2, 11)])


def battery_charging(solid):
    body = rrect(1.3, 4.3, 11.8, 7.4, 1.6) + rect(13.6, 6.6, 1.4, 2.8) if solid else frame(1.5, 4.5, 11.5, 7, 1.5) + rect(13.6, 6.6, 1.2, 2.8)
    bolt = [(7.9, 5.2), (4.9, 8.5), (7.1, 8.5), (6.3, 10.9), (9.4, 7.4), (7.2, 7.4)]
    return body + (polygon(bolt, hole=True) if solid else polygon(bolt))


def _upper_intersection(c1, c2):
    """The intersection of two circles (x, y, r) that is higher on the screen."""
    (x1, y1, r1), (x2, y2, r2) = c1, c2
    d = math.hypot(x2 - x1, y2 - y1)
    a = (r1 * r1 - r2 * r2 + d * d) / (2 * d)
    h = math.sqrt(max(r1 * r1 - a * a, 0))
    mx, my = x1 + a * (x2 - x1) / d, y1 + a * (y2 - y1) / d
    p = (mx + h * (y2 - y1) / d, my - h * (x2 - x1) / d)
    q = (mx - h * (y2 - y1) / d, my + h * (x2 - x1) / d)
    return p if p[1] < q[1] else q


def _angle(c, p):
    return math.degrees(math.atan2(p[1] - c[1], p[0] - c[0]))


def cloud_points(cy=0.0, k=1.0, inset=0.0, step=6):
    """A cloud: a small lobe on the left, a big one on top, a medium one on the right, and a flat base.

    The outline is three circular arcs that meet where the circles cross, then the base: the circles shrunk by `inset`
    give the center line of a stroke. The result is scaled by k about the middle of the grid and moved down by cy."""
    c1 = (4.4, 9.7, 3.1 - inset)
    c2 = (8.2, 6.5, 4.3 - inset)
    c3 = (11.8, 9.7, 3.1 - inset)
    p12 = _upper_intersection(c1, c2)
    p23 = _upper_intersection(c2, c3)
    a12 = _angle(c1, p12)
    b12 = _angle(c2, p12)
    b23 = _angle(c2, p23)
    a23 = _angle(c3, p23)
    # clockwise on the screen is the direction of growing angle
    pts = pts_arc(c1[0], c1[1], c1[2], 90, a12 + (360 if a12 < 90 else 0), max(int((a12 % 360 - 90) % 360 / step), 6))
    pts += pts_arc(c2[0], c2[1], c2[2], b12 % 360, b23 + (360 if b23 < b12 % 360 else 0),
                   max(int(((b23 - b12) % 360) / step), 6))
    pts += pts_arc(c3[0], c3[1], c3[2], a23 % 360, 450, max(int((450 - a23 % 360) / step), 6))
    return [(8 + (x - 8) * k, 8 + (y - 8) * k + cy) for x, y in pts]


def cloud_shape(solid, cy=0.0, k=1.0):
    if solid:
        return polygon(cloud_points(cy, k))
    w = min(shapes.STROKE, 1.7) * (0.9 if k < 1 else 1.0)
    return line(cloud_points(cy, k, w / 2 / k), w, close=True)


def cloud(solid):
    return cloud_shape(solid)


def rain(solid):
    return (cloud_shape(solid, -2.2, 0.82)
            + line([(4.8, 10.6), (3.8, 13.6)], S()) + line([(8.4, 10.6), (7.4, 13.6)], S()) + line([(12, 10.6), (11, 13.6)], S()))


def snow(solid):
    return cloud_shape(solid, -2.2, 0.82) + circle(4.6, 11.8, 1.0) + circle(8.2, 13.6, 1.0) + circle(11.8, 11.8, 1.0)


def cart(solid):
    basket = [(3.4, 4.4), (14.6, 4.4), (13.2, 9.6), (4.9, 9.6)]
    s = line([(1.2, 2.2), (3.2, 2.2), (5, 10.6), (12.6, 10.6)]) + circle(6, 13.2, 1.3) + circle(11.6, 13.2, 1.3)
    return s + (polygon(basket) if solid else line([(4.6, 5.6), (13.2, 5.6), (12.2, 8.6), (5.5, 8.6)], min(W(), 1.6), close=True))


def tag(solid):
    pts = [(1.5, 2.4), (8.4, 2.4), (14.6, 8.6), (8.8, 14.4), (1.5, 7.2)]
    if solid:
        return polygon(pts) + circle(4.9, 5.7, 1.3, hole=True)
    return line([(2.5, 3.4), (8, 3.4), (13.2, 8.6), (8.8, 13), (2.5, 7.6)], close=True) + circle(5, 5.8, 1.0)


def half_ellipse(cx, cy, rx, ry, flat=0.0):
    pts = [(cx + rx * math.cos(math.radians(a)), cy - ry * math.sin(math.radians(a))) for a in range(0, 181, 8)]
    return pts + [(cx - rx, cy + flat), (cx + rx, cy + flat)] if flat else pts


def users(solid):
    if solid:
        return (circle(5.2, 4.6, 2.5) + circle(11.8, 5.2, 2.0)
                + polygon(half_ellipse(5.2, 14.2, 4.4, 5.2)) + polygon(half_ellipse(12, 14.2, 2.7, 4.2)))
    return (ring(5.2, 4.6, 1.8, S()) + ring(11.8, 5.4, 1.4, S()) + arc(5.2, 13.4, 3.6, 180, 360, S()) + line([(1.6, 13.4), (8.8, 13.4)], S())
            + arc(11.9, 13.4, 2.5, 180, 360, S()) + line([(9.4, 13.4), (14.4, 13.4)], S()))


def contact_new(solid):
    if solid:
        return (circle(6, 4.6, 2.8) + polygon([(1, 14), (1.5, 11), (3.5, 8.8), (8.5, 8.8), (10.5, 11), (11, 14)])
                + polygon([(12.2, 6), (13.4, 6), (13.4, 7.6), (15, 7.6), (15, 8.8), (13.4, 8.8), (13.4, 10.4), (12.2, 10.4),
                           (12.2, 8.8), (10.6, 8.8), (10.6, 7.6), (12.2, 7.6)]))
    return (ring(6, 4.6, 2.0, S()) + arc(6, 14, 4.6, 180, 360, S()) + line([(1.4, 14), (10.6, 14)], S())
            + line([(12.8, 5.2), (12.8, 9.4)], S()) + line([(10.7, 7.3), (14.9, 7.3)], S()))


def question(solid):
    if solid:
        return ring(8, 8, 6.2, 2.6) + arc(8, 6.6, 1.9, 180, 400, S()) + line([(9.4, 8.1), (8, 9.3), (8, 10)], S()) + circle(8, 11.9, 0.8)
    return ring(8, 8, 6.2) + arc(8, 6.6, 1.9, 180, 400, S()) + line([(9.4, 8.1), (8, 9.3), (8, 10)], S()) + circle(8, 11.9, 0.8)


def important(solid):
    if solid:
        return circle(8, 8, 7) + rrect(7, 3.6, 2, 5.6, 0.7, hole=True) + circle(8, 11.8, 1.1, hole=True)
    return ring(8, 8, 6.2) + line([(8, 4.6), (8, 8.6)], min(W(), 1.8)) + circle(8, 11.4, 0.95)


def shield(solid):
    pts = [(8, 1.2), (13.6, 3.2), (13.6, 8.2), (8, 14.8), (2.4, 8.2), (2.4, 3.2)]
    if solid:
        return polygon(pts) + polygon([(5, 7.4), (6, 6.4), (7.4, 7.8), (10.2, 5), (11.2, 6), (7.4, 9.8)], hole=True)
    return line([(8, 2.4), (12.4, 3.9), (12.4, 7.9), (8, 13.2), (3.6, 7.9), (3.6, 3.9)], close=True) + line([(5.6, 7.6), (7.4, 9.4), (10.6, 5.8)], S())


def justify(kind):
    def f(solid):
        w = [(2, 14), (2, 10), (2, 14), (2, 12)]
        ys = [3, 6.4, 9.8, 13.2]
        s = []
        for i, y in enumerate(ys):
            x0, x1 = 2, [14, 10, 14, 11][i]
            if kind == "center":
                x0, x1 = 8 - (x1 - 2) / 2, 8 + (x1 - 2) / 2
            elif kind == "right":
                x0, x1 = 16 - x1, 14
            s += line([(x0, y), (x1, y)])
        return s
    return f


def maximize(solid):
    return (frame(2, 2, 12, 12, 1.5) + rect(2, 2, 12, 3.4)) if True else None


ICONS = {
    "edit-undo": undo, "edit-redo": lambda s: undo(s, True), "edit-clear": clear, "edit-select-all": select_all,
    "folder-open": folder_open, "folder-new": folder_new, "view-fullscreen": fullscreen,
    "view-restore": lambda s: fullscreen(s, True), "view-sort-ascending": sort,
    "view-sort-descending": lambda s: sort(s, False), "go-first": first, "go-last": lambda s: first(s, True),
    "media-skip-forward": skip, "media-skip-backward": lambda s: skip(s, True), "media-seek-forward": seek,
    "media-seek-backward": lambda s: seek(s, True), "media-eject": eject, "audio-headphones": headphones,
    "video-display": monitor, "computer-laptop": laptop, "input-keyboard": keyboard, "input-mouse": mouse,
    "input-gaming": gamepad, "drive-harddisk": harddisk, "drive-removable-media": usbstick, "network-wired": wired,
    "network-server": server, "bluetooth": bluetooth, "battery-charging": battery_charging,
    "weather-overcast": cloud, "weather-showers": rain, "weather-snow": snow, "emblem-shopping-cart": cart,
    "tag": tag, "system-users": users, "contact-new": contact_new, "help-about": question,
    "emblem-important": important, "security-high": shield, "format-justify-left": justify("left"),
    "format-justify-center": justify("center"), "format-justify-right": justify("right"),
}
