# MIT License - see LICENSE
"""More icons of NtIcons, in the same style as icons.py: the tools of an everyday application."""
import shapes
from shapes import *
from icons import shrink


def W():
    return shapes.STROKE


def pts_arc(cx, cy, r, a0, a1, n=24, ry=None):
    ry = r if ry is None else ry
    return [(cx + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)), cy + ry * math.sin(math.radians(a0 + (a1 - a0) * i / n)))
            for i in range(n + 1)]


def outline(points, solid, inset=0.9, w=None, raw=None):
    """A closed polygon: filled, or as a stroke inside the same box (the points moved in, or `raw` as given)."""
    if solid:
        return polygon(points)
    return line(raw if raw else shrink(points, inset), w, close=True)


def copy_(solid):
    back = line([(10, 2.5), (3.8, 2.5), (2.5, 3.8), (2.5, 9.5)])
    if solid:
        return rrect(5, 5, 9.5, 9.5, 1.5) + back
    return frame(5.3, 5.3, 8.7, 9, 1.5) + back


def paste(solid):
    clip = rrect(5.3, 1.3, 5.4, 3.2, 1)
    if solid:
        return rrect(2.3, 2.8, 11.4, 12, 1.5) + clip + rrect(5.3, 1.3, 5.4, 3.2, 1) * 0 + rect(5.2, 8, 5.6, 1.2, hole=True) + rect(5.2, 10.5, 5.6, 1.2, hole=True)
    return frame(2.5, 2.8, 11, 11.7, 1.5) + clip + line([(5.5, 8.5), (10.5, 8.5)], 1.4) + line([(5.5, 11), (9, 11)], 1.4)


def cut(solid):
    return (ring(4.3, 11.6, 2.1) + ring(11.7, 11.6, 2.1) + line([(5.6, 9.9), (12.3, 2.5)]) + line([(10.4, 9.9), (3.7, 2.5)]))


def download(solid):
    return (line([(8, 2), (8, 10)]) + line([(4.7, 7), (8, 10.3), (11.3, 7)])
            + line([(2.5, 10.5), (2.5, 13.5), (13.5, 13.5), (13.5, 10.5)]))


def upload(solid):
    return (line([(8, 10), (8, 2)]) + line([(4.7, 5), (8, 1.9), (11.3, 5)])
            + line([(2.5, 10.5), (2.5, 13.5), (13.5, 13.5), (13.5, 10.5)]))


def printer(solid):
    if solid:
        return (rrect(1.5, 5.5, 13, 6, 1.5) + rect(4, 1.5, 8, 3.5) + rect(4, 9.5, 8, 5, hole=True) * 0
                + rect(4.2, 9, 7.6, 5.5) + rect(5.3, 10.5, 5.4, 1, hole=True) * 0)
    return (frame(1.5, 5.5, 13, 6, 1.5) + line([(4.5, 5), (4.5, 2), (11.5, 2), (11.5, 5)])
            + line([(4.5, 9.5), (11.5, 9.5), (11.5, 14), (4.5, 14)], close=True))


def phone(solid):
    if solid:
        return rrect(3.8, 1, 8.4, 14, 1.8) + rect(5.2, 3, 5.6, 7.5, hole=True) + circle(8, 12.6, 0.9, hole=True)
    return frame(3.8, 1.2, 8.4, 13.6, 1.8) + circle(8, 12.2, 0.9)


def comment(solid):
    pts = [(2, 2.5), (14, 2.5), (14, 11), (8.8, 11), (5, 14.5), (5, 11), (2, 11)]
    return outline(pts, solid, raw=[(3, 3.5), (13, 3.5), (13, 10), (8.4, 10), (6, 12.2), (6, 10), (3, 10)])


def bell(solid):
    dome = pts_arc(8, 7, 4.6, 180, 360, 20)
    pts = dome + [(12.6, 10.4), (14, 12), (2, 12), (3.4, 10.4)]
    return outline(pts, solid, 0.8) + circle(8, 14.1, 1.1)


def share(solid):
    nodes = [(12.5, 3.5), (3.5, 8), (12.5, 12.5)]
    s = line([(5, 7.3), (11, 4.2)]) + line([(5, 8.7), (11, 11.8)])
    for x, y in nodes:
        s += circle(x, y, 2.0) if solid else ring(x, y, 1.4, min(W(), 1.6))
    return s


def link(solid):
    left = line([(7, 5.4), (4.6, 5.4)]) + arc(4.6, 8, 2.6, 90, 270) + line([(4.6, 10.6), (7, 10.6)])
    right = line([(9, 5.4), (11.4, 5.4)]) + arc(11.4, 8, 2.6, -90, 90) + line([(11.4, 10.6), (9, 10.6)])
    return rotate(left + right + line([(6, 8), (10, 8)]), -45)


def lock(solid, open_=False):
    shackle = arc(8, 6.2, 3.2, 180, 360) + line([(4.8, 6.2), (4.8, 8)]) + (line([(11.2, 6.2), (11.2, 4)]) if open_ else line([(11.2, 6.2), (11.2, 8)]))
    if open_:
        shackle = arc(8, 4.8, 3.2, 180, 360) + line([(4.8, 4.8), (4.8, 8)])
    body = rrect(2.8, 7.2, 10.4, 7.6, 1.5) if solid else frame(2.8, 7.2, 10.4, 7.6, 1.5)
    return body + shackle + (circle(8, 10.6, 1.2, hole=True) if solid else circle(8, 11, 1.0))


def key(solid):
    return (ring(4.9, 11.1, 2.6) + line([(6.8, 9.2), (13.5, 2.5)]) + line([(11.3, 4.7), (13.2, 6.6)])
            + line([(9.3, 6.7), (10.9, 8.3)]))


def eye(solid, slash=False):
    top = pts_arc(8, 8, 6.4, 180, 360, 16, 4.2)
    bottom = pts_arc(8, 8, 6.4, 0, 180, 16, 4.2)
    lens = top[:-1] + bottom[:-1]
    if not slash:
        return polygon(lens) + circle(8, 8, 2.2, hole=True) if solid else line(shrink(lens, 0.8), close=True) + circle(8, 8, 1.7)
    a, b = (2.4, 2.2), (13.6, 13.8)
    gap = 1.5 + W() / 2
    mark = line([a, b], min(W(), 2.0))
    if solid:
        return polygon(clip_convex(lens, a, b, gap, 1)) + polygon(clip_convex(lens, a, b, gap, -1)) + mark
    return stroke_runs(cut_runs(shrink(lens, 0.8), a, b, gap, close=True)) + mark


def bookmark(solid):
    return outline([(3.5, 1.5), (12.5, 1.5), (12.5, 14.5), (8, 10.5), (3.5, 14.5)], solid)


def flag(solid):
    return line([(3.5, 1.5), (3.5, 14.5)]) + outline([(3.5, 2.6), (13, 2.6), (10.8, 6.2), (13, 9.8), (3.5, 9.8)], solid, 0.4, min(W(), 1.6))


def calendar(solid):
    top = line([(5.2, 1.6), (5.2, 4.2)]) + line([(10.8, 1.6), (10.8, 4.2)])
    if solid:
        return rrect(1.8, 2.8, 12.4, 11.8, 1.5) + top + rect(3.5, 7, 9, 5.5, hole=True)
    return frame(1.8, 2.8, 12.4, 11.8, 1.5) + top + line([(2.5, 6.6), (13.5, 6.6)])


def location(solid):
    pts = pts_arc(8, 6, 4.9, 150, 390, 20) + [(8, 15)]
    s = polygon(pts) + circle(8, 6, 1.9, hole=True) if solid else line(shrink(pts, 0.9), close=True) + circle(8, 6, 1.2)
    return s


def globe(solid):
    return (ring(8, 8, 6.2) + line(pts_arc(8, 8, 2.9, 0, 360, 24, 6.2), min(W(), 1.4), close=True)
            + line([(2, 8), (14, 8)], min(W(), 1.4)))


def camera(solid):
    bump = line([(5.2, 4.6), (6.4, 2.6), (9.6, 2.6), (10.8, 4.6)]) if not solid else polygon([(5, 4.8), (6.3, 2.5), (9.7, 2.5), (11, 4.8)])
    if solid:
        return rrect(1.3, 4.5, 13.4, 9.5, 1.5) + bump + circle(8, 9.2, 2.6, hole=True)
    return frame(1.5, 4.5, 13, 9.5, 1.5) + bump + ring(8, 9.2, 1.9)


def microphone(solid):
    cap = rrect(5.6, 1.3, 4.8, 8.4, 2.4) if solid else frame(5.6, 1.3, 4.8, 8.4, 2.4)
    return cap + arc(8, 8, 4.8, 0, 180) + line([(8, 12.8), (8, 14.5)]) + line([(5.5, 14.5), (10.5, 14.5)])


def speaker_points():
    return [(1.8, 6), (4.8, 6), (8.2, 2.8), (8.2, 13.2), (4.8, 10), (1.8, 10)]


def volume(solid, muted=False):
    s = outline(speaker_points(), solid, 0.5, min(W(), 1.6))
    if muted:
        return s + line([(10.5, 6), (14, 10)]) + line([(14, 6), (10.5, 10)])
    return s + arc(8.4, 8, 3.2, -48, 48) + arc(8.4, 8, 5.8, -48, 48)


def picture(solid):
    mountain = [(2.8, 13), (6, 9.3), (8.8, 12.2), (10.8, 10.2), (13.2, 13)]
    if solid:
        return rrect(1.3, 2.3, 13.4, 11.4, 1.5) + circle(5.4, 6.2, 1.4, hole=True) + polygon(mountain, hole=True)
    return frame(1.5, 2.5, 13, 11, 1.5) + circle(5.5, 6.3, 1.2) + line([(3, 12), (6, 9), (8.8, 11.6), (10.8, 9.6), (13, 12)], min(W(), 1.6))


def pencil(solid):
    body = [(11.6, 1.8), (14.2, 4.4), (5.6, 13), (3, 10.4)]
    tip = [(2.7, 10.7), (5.3, 13.3), (1.6, 14.4)]
    return outline(body, solid, raw=[(11.4, 2.7), (13.3, 4.6), (5.4, 12.5), (3.5, 10.6)]) + polygon(tip)


def funnel(solid):
    return outline([(1.5, 2.5), (14.5, 2.5), (9.6, 8.4), (9.6, 13.5), (6.4, 12), (6.4, 8.4)], solid,
                   raw=[(2.8, 3.6), (13.2, 3.6), (8.9, 8.8), (8.9, 12.2), (7.1, 11.3), (7.1, 8.8)])


def sliders(solid):
    s = []
    for y, x in ((3.5, 10.5), (8, 5), (12.5, 9)):
        s += line([(2, y), (14, y)], min(W(), 1.6))
        s += circle(x, y, 2.3) if solid else ring(x, y, 1.5, min(W(), 1.6))
    return s


def sun(solid):
    s = circle(8, 8, 3.2) if solid else ring(8, 8, 2.6)
    for i in range(8):
        s += rotate(line([(8, 1.5), (8, 3)], min(W(), 1.8)), i * 45)
    return s


def moon(solid):
    c1, r1 = (8, 8), 6.6
    c2, r2 = (11.6, 4.8), 5.3
    d1 = lambda p: math.hypot(p[0] - c1[0], p[1] - c1[1])
    d2 = lambda p: math.hypot(p[0] - c2[0], p[1] - c2[1])
    outer = pts_arc(c1[0], c1[1], r1, 0, 360, 144)[:-1]
    # start the list where the circle comes out of the cutter, so that the kept points are one run
    start = next(i for i in range(len(outer)) if d2(outer[i - 1]) <= r2 < d2(outer[i]))
    outer = outer[start:] + outer[:start]
    keep = [p for p in outer if d2(p) > r2]
    inner = [p for p in pts_arc(c2[0], c2[1], r2, 0, 360, 144)[:-1] if d1(p) < r1]
    # order the inner arc to run from the end of the kept run back to its start
    inner.sort(key=lambda p: math.atan2(p[1] - c2[1], p[0] - c2[0]))
    gaps = [(math.hypot(inner[i][0] - inner[i - 1][0], inner[i][1] - inner[i - 1][1]), i) for i in range(len(inner))]
    inner = inner[max(gaps)[1]:] + inner[:max(gaps)[1]]
    end = keep[-1]
    if math.hypot(inner[0][0] - end[0], inner[0][1] - end[1]) > math.hypot(inner[-1][0] - end[0], inner[-1][1] - end[1]):
        inner.reverse()
    pts = keep + inner
    return polygon(pts) if solid else line(shrink(pts, 0.8), close=True)


def battery(solid):
    if solid:
        return rrect(1.3, 4.3, 11.8, 7.4, 1.6) + rect(13.6, 6.6, 1.4, 2.8) + rect(3, 6, 8.6, 4, hole=True)
    return frame(1.5, 4.5, 11.5, 7, 1.5) + rect(13.6, 6.6, 1.2, 2.8) + rect(3.8, 6.6, 6.2, 2.8)


def circle_check(solid):
    if solid:
        return circle(8, 8, 7) + polygon([(4.3, 8.4), (5.4, 7.3), (7, 8.9), (10.7, 5.2), (11.8, 6.3), (7, 11.1)], hole=True)
    return ring(8, 8, 6.2) + line([(4.9, 8.3), (7, 10.4), (11.1, 5.9)], min(W(), 1.8))


def bolt(solid):
    return outline([(9.6, 1), (3.4, 9), (7.4, 9), (6.4, 15), (12.6, 6.6), (8.6, 6.6)], solid, 0.8)


def code(solid):
    return line([(5, 3.8), (1.5, 8), (5, 12.2)]) + line([(11, 3.8), (14.5, 8), (11, 12.2)]) + line([(9.3, 2.5), (6.7, 13.5)])


def terminal(solid):
    body = rrect(1.3, 2.3, 13.4, 11.4, 1.6) if solid else frame(1.5, 2.5, 13, 11, 1.5)
    sw = min(W(), 1.6)
    if solid:
        # drawn as holes: the prompt and the cursor
        prompt = polygon([(4.2, 5.2), (5, 4.5), (8, 7.5), (5, 10.5), (4.2, 9.8), (6.6, 7.5)], hole=True)
        return body + prompt + rect(8.6, 9.6, 3.4, 1.2, hole=True)
    return body + line([(4.7, 5.9), (7, 8), (4.7, 10.1)], sw) + line([(8.6, 10.4), (11.4, 10.4)], sw)


def paper_plane(solid):
    s = outline([(1.5, 7.4), (14.5, 1.6), (10.6, 14.4), (7.4, 9.2)], solid, 0.9)
    return s if solid else s + line([(14.3, 1.8), (7.6, 9)], min(W(), 1.4))


def bug(solid):
    from lucide import LUCIDE_BUG, scaled, svg_points
    paths = [scaled(svg_points(d)[0]) for d in LUCIDE_BUG]
    if solid:
        out = polygon(paths[1]) + polygon(paths[10]) + polygon([(7.65, 7.6), (8.35, 7.6), (8.35, 12.2), (7.65, 12.2)], hole=True)
        for i in (2, 3, 4, 5, 6, 7, 8, 9):
            out += line(paths[i], min(W(), 1.25))
        return out
    out = line(paths[1] + [paths[1][0]], min(W(), 1.25)) + line(paths[10], min(W(), 1.25))
    for i in (0, 2, 3, 4, 5, 6, 7, 8, 9):
        out += line(paths[i], min(W(), 1.25))
    return out


def zoom(sign):
    def f(solid):
        s = ring(6.5, 6.5, 4.2) + line([(9.8, 9.8), (13.8, 13.8)]) + line([(4.4, 6.5), (8.6, 6.5)], min(W(), 1.6))
        return s + (line([(6.5, 4.4), (6.5, 8.6)], min(W(), 1.6)) if sign > 0 else [])
    return f


def view_list(solid):
    s = []
    for y in (3.5, 8, 12.5):
        s += circle(2.8, y, 1.2) + line([(6, y), (14, y)])
    return s


def view_grid(solid):
    s = []
    for x in (1.8, 9.0):
        for y in (1.8, 9.0):
            s += rrect(x, y, 5.2, 5.2, 1.2) if solid else frame(x, y, 5.2, 5.2, 1.2, min(W(), 1.6))
    return s


def window_maximize(solid):
    return frame(2, 2, 12, 12, 1.5) + rect(2, 2, 12, 3.6)


def window_minimize(solid):
    return line([(3, 12.5), (13, 12.5)])


def media_record(solid):
    return circle(8, 8, 5.5) if solid else ring(8, 8, 5)


def document_new(solid):
    page = outline([(3.3, 1.5), (9.5, 1.5), (12.7, 4.7), (12.7, 14.5), (3.3, 14.5)], solid,
                   raw=[(4, 2), (9, 2), (12, 5), (12, 14), (4, 14)])
    plus = line([(8, 6.8), (8, 11.8)], min(W(), 1.6)) + line([(5.5, 9.3), (10.5, 9.3)], min(W(), 1.6))
    if solid:
        return page + polygon([(7.3, 6.5), (8.7, 6.5), (8.7, 8.6), (10.8, 8.6), (10.8, 10), (8.7, 10), (8.7, 12.1), (7.3, 12.1), (7.3, 10), (5.2, 10), (5.2, 8.6), (7.3, 8.6)], hole=True)
    return page + plus


ICONS = {
    "edit-copy": copy_, "edit-paste": paste, "edit-cut": cut, "document-save-as": download, "document-send": upload,
    "document-print": printer, "smartphone": phone, "comment": comment, "bell": bell, "emblem-shared": share,
    "insert-link": link, "system-lock-screen": lock, "unlock": lambda s: lock(s, True), "key": key,
    "view-reveal": eye, "view-conceal": lambda s: eye(s, True), "bookmark-new": bookmark, "flag": flag,
    "x-office-calendar": calendar, "mark-location": location, "globe": globe, "camera-photo": camera,
    "audio-input-microphone": microphone, "audio-volume-high": volume,
    "audio-volume-muted": lambda s: volume(s, True), "image-x-generic": picture, "document-edit": pencil,
    "view-filter": funnel, "preferences-other": sliders, "weather-clear": sun, "weather-clear-night": moon,
    "battery": battery, "emblem-ok": circle_check, "weather-storm": bolt, "code": code, "utilities-terminal": terminal,
    "mail-send": paper_plane, "bug": bug, "zoom-in": zoom(1), "zoom-out": zoom(-1), "view-list": view_list,
    "view-grid": view_grid, "window-maximize": window_maximize, "window-minimize": window_minimize,
    "media-record": media_record, "document-new": document_new,
}
