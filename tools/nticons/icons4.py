# MIT License - see LICENSE
"""A fourth batch of icons of NtIcons, in the same style as icons.py: interface controls, presence, media and text."""
import shapes
from shapes import *
from icons import shrink
from icons2 import pts_arc, outline


def W():
    return shapes.STROKE


def S():
    return min(shapes.STROKE, 1.6)


def head(cx, cy, r, a_end, size=3.2):
    """A triangular arrow head at the end (angle a_end, clockwise) of the arc of radius r around (cx, cy)."""
    end = (cx + r * math.cos(math.radians(a_end)), cy + r * math.sin(math.radians(a_end)))
    t = (-math.sin(math.radians(a_end)), math.cos(math.radians(a_end)))
    n = (t[1], -t[0])
    tip = (end[0] + t[0] * size * 0.9, end[1] + t[1] * size * 0.9)
    b1 = (end[0] + n[0] * size * 0.85 - t[0] * 0.3, end[1] + n[1] * size * 0.85 - t[1] * 0.3)
    b2 = (end[0] - n[0] * size * 0.85 - t[0] * 0.3, end[1] - n[1] * size * 0.85 - t[1] * 0.3)
    return polygon([tip, b1, b2])


def more_vertical(solid):
    return circle(8, 3, 1.4) + circle(8, 8, 1.4) + circle(8, 13, 1.4)


def go_top(solid, bottom=False):
    s = line([(3, 2.5), (13, 2.5)]) + line([(8, 13.5), (8, 6)]) + line([(4.6, 9), (8, 5.6), (11.4, 9)])
    return rotate(s, 180) if bottom else s


def sidebar(solid):
    if solid:
        return rrect(1.3, 2.3, 13.4, 11.4, 1.7) + rect(7.4, 3.8, 6, 8.4, hole=True)
    return frame(1.5, 2.5, 13, 11, 1.6) + line([(6, 2.8), (6, 13.2)], S())


def dual(solid):
    if solid:
        return rrect(1.3, 2.3, 13.4, 11.4, 1.7) + rect(7.2, 2.3, 1.6, 11.4, hole=True) * 0 + rect(7.3, 3.8, 1.4, 8.4, hole=True)
    return frame(1.5, 2.5, 13, 11, 1.6) + line([(8, 2.8), (8, 13.2)], S())


def working(solid):
    s = []
    for i in range(8):
        w = 2.0 - i * 0.12
        s += rotate(capsule((8, 1.8), (8, 4.2), w), i * 45)
    return s


def sync(solid):
    return (arc(8, 8, 5, 205, 340, S()) + head(8, 8, 5, 340) + arc(8, 8, 5, 25, 160, S()) + head(8, 8, 5, 160))


def flip(solid, vertical=False):
    left = polygon([(1.2, 13.4), (6.9, 13.4), (6.9, 2.8)])
    right = line(inset([(9.1, 13.4), (14.8, 13.4), (9.1, 2.8)], 0.8), 1.4, close=True)
    mid = line([(8, 1.6), (8, 3.2)], S()) + line([(8, 6), (8, 10)], S()) + line([(8, 12.8), (8, 14.4)], S())
    s = left + right + mid
    return rotate(s, 90) if vertical else s


def fit(solid):
    s = []
    for sx, sy in ((1, 1), (-1, 1), (1, -1), (-1, -1)):
        x, y = (2 if sx > 0 else 14), (2 if sy > 0 else 14)
        s += line([(x, y + sy * 3.4), (x, y), (x + sx * 3.4, y)])
    return s + (rect(5.6, 5.6, 4.8, 4.8) if solid else frame(5.6, 5.6, 4.8, 4.8, 0.6, min(W(), 1.5)))


def presence(kind):
    def f(solid):
        if kind == "offline":
            return ring(8, 8, 5.2)
        if kind == "available":
            return circle(8, 8, 6) if solid else ring(8, 8, 5) + circle(8, 8, 2.2)
        if kind == "busy":
            return (circle(8, 8, 6.4) + rect(4.4, 7, 7.2, 2, hole=True)) if solid else ring(8, 8, 5.6) + line([(5, 8), (11, 8)], S())
        if solid:
            return circle(8, 8, 6.4) + polygon([(7.1, 4), (8.9, 4), (8.9, 7.4), (11, 8.6), (10.1, 10.1), (7.1, 8.4)], hole=True)
        return ring(8, 8, 5.6) + line([(8, 5), (8, 8), (10.2, 9.4)], S())
    return f


def wifi_off(solid):
    return (arc(8, 12.6, 9, -130, -50) + arc(8, 12.6, 5.4, -130, -50) + circle(8, 12.6, 1.5) + line([(2.2, 2.2), (13.8, 13.8)], S()))


def cellular(solid):
    s = []
    for i, (x, y, h) in enumerate(((2, 10, 4), (5.2, 7.4, 6.6), (8.4, 4.8, 9.2), (11.6, 2, 12))):
        s += rrect(x, y, 2.4, h, 0.9)
    return s


def volume_low(solid):
    pts = [(1.8, 6), (4.8, 6), (8.2, 2.8), (8.2, 13.2), (4.8, 10), (1.8, 10)]
    return outline(pts, solid, 0.5, S()) + arc(8.6, 8, 3.4, -45, 45)


def rrect_points(x, y, w, h, r, n=8):
    pts = []
    for cx, cy, a0 in ((x + w - r, y + r, -90), (x + w - r, y + h - r, 0), (x + r, y + h - r, 90), (x + r, y + r, 180)):
        pts += [(cx + r * math.cos(math.radians(a0 + 90 * i / n)), cy + r * math.sin(math.radians(a0 + 90 * i / n)))
                for i in range(n + 1)]
    return pts


def mic_off(solid):
    a, b = (2.6, 1.8), (13.4, 14.2)
    gap = 1.4 + W() / 2
    body = rrect_points(5.6, 1.3, 4.8, 8.4, 2.4)
    rest = [pts_arc(8, 8, 4.8, 0, 180, 24), [(8, 12.8), (8, 14.5)], [(5.5, 14.5), (10.5, 14.5)]]
    s = []
    for r in rest:
        s += stroke_runs(cut_runs(r, a, b, gap))
    if solid:
        s += polygon(clip_convex(body, a, b, gap, 1)) + polygon(clip_convex(body, a, b, gap, -1))
    else:
        s += stroke_runs(cut_runs(shrink(body, 0.9), a, b, gap, close=True))
    return s + line([a, b], min(W(), 2.0))


def camera_video(solid):
    lens = polygon([(11.6, 7), (14.8, 4.6), (14.8, 11.4), (11.6, 9)])
    return (rrect(1.2, 3.6, 10.4, 8.8, 1.6) if solid else frame(1.4, 3.8, 10, 8.4, 1.6)) + lens


def film(solid):
    if solid:
        s = rrect(1.3, 1.6, 13.4, 12.8, 1.6) + rect(5.6, 3.6, 4.8, 8.8, hole=True)
        for y in (3.4, 6.2, 9, 11.8):
            s += rect(2.6, y, 1.5, 1.2, hole=True) + rect(11.9, y, 1.5, 1.2, hole=True)
        return s
    return frame(1.5, 1.8, 13, 12.4, 1.6, min(W(), 1.7)) + line([(5, 2), (5, 14)], S()) + line([(11, 2), (11, 14)], S())


def note(solid):
    return (circle(5.4, 12, 2.4) if solid else ring(5.4, 12, 1.5, S())) + line([(7.8, 12), (7.8, 2.6)]) + line([(7.8, 2.6), (12.6, 5.2), (12.6, 7.4)], S())


def repeat(solid):
    return (line([(3.4, 8), (3.4, 6), (5.4, 4.2), (11, 4.2)]) + polygon([(10.4, 1.6), (14.4, 4.2), (10.4, 6.8)])
            + line([(12.6, 8), (12.6, 10), (10.6, 11.8), (5, 11.8)]) + polygon([(5.6, 9.2), (1.6, 11.8), (5.6, 14.4)]))


def shuffle(solid):
    return (line([(1.8, 4.4), (4.6, 4.4), (10.6, 11.6), (12, 11.6)]) + line([(1.8, 11.6), (4.6, 11.6), (6.2, 9.7)])
            + line([(8.6, 6.6), (10.6, 4.4), (12, 4.4)]) + polygon([(11.6, 2), (14.8, 4.4), (11.6, 6.8)])
            + polygon([(11.6, 9.2), (14.8, 11.6), (11.6, 14)]))


from lucide import LUCIDE_PHONE, scaled, svg_points


def call(solid):
    pts = scaled(svg_points(LUCIDE_PHONE)[0])
    return polygon(pts) if solid else line(pts)


def package(solid):
    if solid:
        return (polygon([(8, 1.5), (13.6, 4.7), (8, 7.9), (2.4, 4.7)]) + polygon([(2.4, 5.8), (7.6, 8.9), (7.6, 14.5), (2.4, 11.3)])
                + polygon([(13.6, 5.8), (8.4, 8.9), (8.4, 14.5), (13.6, 11.3)]))
    return (line([(8, 2), (13.2, 5), (13.2, 11), (8, 14), (2.8, 11), (2.8, 5)], close=True)
            + line([(2.8, 5), (8, 8), (13.2, 5)], S()) + line([(8, 8), (8, 14)], S()))


def card(solid):
    if solid:
        return rrect(1.2, 3, 13.6, 10, 1.7) + rect(2.4, 5.4, 11.2, 1.8, hole=True) + rect(2.4, 9.4, 4, 1.2, hole=True)
    w = min(W(), 1.6)
    return frame(1.4, 3.2, 13.2, 9.6, 1.8, w) + line([(3, 6.8), (13, 6.8)], w) + line([(3.6, 10), (6.6, 10)], w)


def banknote(solid):
    """A banknote: a rectangle with a round mark in the middle and a dot in each corner."""
    if solid:
        return (rrect(1, 3.2, 14, 9.6, 1.6) + circle(8, 8, 2.5, hole=True) + circle(3.7, 8, 0.8, hole=True)
                + circle(12.3, 8, 0.8, hole=True))
    w = min(W(), 1.6)
    return frame(1.3, 3.4, 13.4, 9.2, 1.6, w) + ring(8, 8, 1.8, w) + circle(3.9, 8, 0.65) + circle(12.1, 8, 0.65)


def alarm(solid):
    bells = line([(2.2, 4), (4.6, 1.8)], S()) + line([(13.8, 4), (11.4, 1.8)], S())
    if solid:
        return circle(8, 9, 5.8) + polygon([(7.2, 5.4), (8.8, 5.4), (8.8, 8.4), (10.6, 9.5), (9.8, 10.8), (7.2, 9.2)], hole=True) + bells
    return ring(8, 9, 5) + line([(8, 6), (8, 9), (10, 10.2)], S()) + bells


def pin(solid):
    pts = [(5.2, 1.8), (10.8, 1.8), (10.2, 3.2), (10.2, 6.4), (12.4, 8.6), (3.6, 8.6), (5.8, 6.4), (5.8, 3.2)]
    return outline(pts, solid, raw=[(6, 2.8), (10, 2.8), (9.4, 3.6), (9.4, 6.8), (11, 7.8), (5, 7.8), (6.6, 6.8), (6.6, 3.6)]) + line([(8, 8.8), (8, 14.4)])


def optical(solid):
    if solid:
        return circle(8, 8, 7) + circle(8, 8, 1.9, hole=True)
    return ring(8, 8, 6.2) + ring(8, 8, 1.4, S())


def drag(solid):
    s = []
    for x in (5.6, 10.4):
        for y in (3.6, 8, 12.4):
            s += circle(x, y, 1.3)
    return s


def checkbox(kind):
    def f(solid):
        if kind == "off" or not solid:
            box = frame(2, 2, 12, 12, 2.4)
            if kind == "on":
                return box + line([(4.8, 8.2), (7, 10.4), (11.2, 5.8)], S())
            if kind == "mixed":
                return box + line([(5.8, 8), (10.2, 8)], S())
            return box
        box = rrect(1.6, 1.6, 12.8, 12.8, 2.6)
        if kind == "on":
            return box + polygon([(4.2, 8.3), (5.3, 7.2), (7, 8.9), (10.7, 5.2), (11.8, 6.3), (7, 11.1)], hole=True)
        return box + rect(4.4, 7.1, 7.2, 1.8, hole=True)
    return f


def radio(kind):
    def f(solid):
        if kind == "off":
            return ring(8, 8, 6)
        return circle(8, 8, 7) + circle(8, 8, 3.1, hole=True) if solid else ring(8, 8, 6) + circle(8, 8, 2.8)
    return f


def switch(on):
    def f(solid):
        if on:
            return (rrect(1.2, 4.2, 13.6, 7.6, 3.8) + circle(10.8, 8, 2.6, hole=True)) if solid else frame(1.3, 4.3, 13.4, 7.4, 3.7) + circle(11, 8, 1.2)
        return frame(1.3, 4.3, 13.4, 7.4, 3.7) + circle(5, 8, 1.2)
    return f


def bold(solid):
    """A bold B. Solid is drawn here: even bars and counters of the same height, the lower bowl a little wider. The
    other weights follow Lucide's B (see lucide.py) with a stroke that keeps the bowls open."""
    if solid:
        def bowl(x, y, w, h):  # square on the left, a half circle on the right
            r = h / 2
            pts = [(x, y), (x + w - r, y)] + pts_arc(x + w - r, y + r, r, -90, 90, 20)[1:-1] + [(x + w - r, y + h), (x, y + h)]
            return polygon(pts)
        return (bowl(3.4, 2, 8.8, 7.4) + bowl(3.4, 6.6, 9.3, 7.4)
                + rrect(6.2, 4.3, 3.6, 2.3, 1.15, hole=True) + rrect(6.2, 9.4, 4.3, 2.3, 1.15, hole=True))
    from lucide import LUCIDE_BOLD, scaled, svg_points
    return line(scaled(svg_points(LUCIDE_BOLD)[0]), min(W() * 0.75, 1.6))


def italic(solid):
    return (polygon([(7.2, 2.4), (11.6, 2.4), (8.8, 13.6), (4.4, 13.6)]) + polygon([(6.2, 2), (12.6, 2), (12.3, 3.5), (5.9, 3.5)])
            + polygon([(3.4, 12.5), (9.8, 12.5), (9.5, 14), (3.1, 14)]))


def underline(solid):
    return line([(3.8, 2), (3.8, 7)]) + line([(12.2, 2), (12.2, 7)]) + arc(8, 7, 4.2, 0, 180) + line([(2.6, 14.2), (13.4, 14.2)], S())


ICONS = {
    "view-more-vertical": more_vertical, "go-top": go_top, "go-bottom": lambda s: go_top(s, True),
    "sidebar-show": sidebar, "view-dual": dual, "process-working": working, "emblem-synchronizing": sync,
    "object-flip-horizontal": flip, "object-flip-vertical": lambda s: flip(s, True), "zoom-fit-best": fit,
    "user-available": presence("available"), "user-away": presence("away"), "user-busy": presence("busy"),
    "user-offline": presence("offline"), "network-offline": wifi_off, "network-cellular-signal-good": cellular,
    "audio-volume-low": volume_low, "microphone-sensitivity-muted": mic_off, "camera-video": camera_video,
    "video-x-generic": film, "audio-x-generic": note, "media-playlist-repeat": repeat, "media-playlist-shuffle": shuffle,
    "call-start": call, "package-x-generic": package, "emblem-money": banknote, "credit-card": card, "alarm": alarm, "emblem-pinned": pin,
    "media-optical": optical, "list-drag-handle": drag, "checkbox": checkbox("off"),
    "checkbox-checked": checkbox("on"), "checkbox-mixed": checkbox("mixed"), "radio": radio("off"),
    "radio-checked": radio("on"), "switch-off": switch(False), "switch-on": switch(True),
    "format-text-bold": bold, "format-text-italic": italic, "format-text-underline": underline,
}
