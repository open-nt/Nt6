# MIT License - see LICENSE
"""A seventh batch of icons of NtIcons, named after the Font Awesome icon that they match: sign in and out, media,
maps, faces, home, food, sport, shopping, code and symbols. Each is drawn for Nt (nothing is traced)."""
import shapes
from shapes import *
from icons import shrink
from icons2 import pts_arc, outline
from icons3 import cloud_points
from icons5 import bez
from icons6 import ellipse, poly, battery_level, S, W


def sector(cx, cy, r0, r1, a0, a1, n=16):
    """A ring sector as one polygon (a thick arc, with flat ends)."""
    outer = pts_arc(cx, cy, r1, a0, a1, n)
    inner = pts_arc(cx, cy, r0, a1, a0, n)
    return outer + inner


def arrow_bracket(out):
    if out:
        return (line([(6.4, 2.6), (3.4, 2.6), (3.4, 13.4), (6.4, 13.4)]) + line([(6.8, 8), (14, 8)])
                + line([(11, 5), (14, 8), (11, 11)]))
    return (line([(9.6, 2.6), (12.6, 2.6), (12.6, 13.4), (9.6, 13.4)]) + line([(2, 8), (9.2, 8)])
            + line([(6.2, 5), (9.2, 8), (6.2, 11)]))


def move_all(solid):
    s = line([(8, 2), (8, 14)]) + line([(2, 8), (14, 8)])
    for a in (0, 90, 180, 270):
        s += rotate(line([(5.8, 4.2), (8, 2), (10.2, 4.2)]), a)
    return s


def share_square(solid):
    return (line([(7, 3), (3.6, 3), (2.2, 4.4), (2.2, 12.4), (3.6, 13.8), (11.6, 13.8), (13, 12.4), (13, 10)])
            + line([(6.4, 9.6), (13.6, 2.4)]) + line([(9.4, 2.4), (13.6, 2.4), (13.6, 6.6)]))


def circle_media(kind):
    def f(solid):
        if solid:
            s = circle(8, 8, 7)
            if kind == "play":
                return s + polygon([(6, 4.6), (11.6, 8), (6, 11.4)], hole=True)
            if kind == "pause":
                return s + rect(5.4, 5, 1.9, 6, hole=True) + rect(8.7, 5, 1.9, 6, hole=True)
            return s + rect(5.2, 5.2, 5.6, 5.6, hole=True)
        s = ring(8, 8, 6.2)
        if kind == "play":
            return s + line([(6.4, 5.4), (10.8, 8), (6.4, 10.6)], S(), close=True)
        if kind == "pause":
            return s + line([(6.2, 5.4), (6.2, 10.6)], S()) + line([(9.8, 5.4), (9.8, 10.6)], S())
        return s + rect(5.6, 5.6, 4.8, 4.8)
    return f


def volume_off(solid):
    pts = [(1.6, 5.6), (5.2, 5.6), (9.6, 1.8), (9.6, 14.2), (5.2, 10.4), (1.6, 10.4)]
    return poly(pts, solid, 0.8)


def user_tie(solid):
    tie = [(7.3, 9.6), (8.7, 9.6), (9.1, 12.2), (8, 14), (6.9, 12.2)]
    if solid:
        return (circle(8, 4.6, 2.8) + polygon([(2, 14.4), (2.6, 11.2), (4.6, 9), (11.4, 9), (13.4, 11.2), (14, 14.4)])
                + polygon(tie, hole=True))
    body = [(8 + 5.4 * math.cos(math.radians(a)), 14.2 + 4.4 * math.sin(math.radians(a))) for a in range(180, 361, 10)]
    return ring(8, 4.4, 2.1, S()) + line(body, S()) + line([(2.6, 14.2), (13.4, 14.2)], S()) + polygon(tie)


def crosshairs(solid):
    s = ring(8, 8, 4.2, S()) + circle(8, 8, 1.1)
    for a in (0, 90, 180, 270):
        s += rotate(line([(8, 1.4), (8, 3.6)], S()), a)
    return s


def route(solid):
    path = bez((3.8, 10.8), [((3.8, 5.6), (12.2, 9.6), (12.2, 5.4))], 24)
    return (line(path, S()) + (circle(3.8, 12.4, 1.8) + circle(12.2, 3.6, 1.8) if solid else ring(3.8, 12.4, 1.3, S()) + ring(12.2, 3.6, 1.3, S())))


def signs(solid):
    a = [(8, 2.8), (12.6, 2.8), (14.4, 4.6), (12.6, 6.4), (8, 6.4)]
    b = [(8, 8.2), (3.4, 8.2), (1.6, 10), (3.4, 11.8), (8, 11.8)]
    return line([(8, 1.4), (8, 14.6)], S() if not solid else 1.6) + poly(a, solid, 0.8) + poly(b, solid, 0.8)


def mountain(solid):
    pts = [(1, 13.4), (5.8, 3.8), (8.6, 8.4), (10.6, 5.8), (15, 13.4)]
    return poly(pts, solid, 0.9)


def tree(solid):
    pts = [(8, 1.2), (12.4, 6.6), (10.4, 6.6), (13.6, 11.2), (2.4, 11.2), (5.6, 6.6), (3.6, 6.6)]
    pts = [(8, 1.2), (12.2, 6.4), (10.4, 6.4), (13.6, 11.4), (2.4, 11.4), (5.6, 6.4), (3.8, 6.4)]
    return poly(pts, solid, 0.8) + (rect(7.1, 11.4, 1.8, 3.2) if solid else line([(8, 11.8), (8, 14.4)], S()))


def gas_pump(solid):
    body = rrect(2.4, 1.8, 7.4, 12.6, 1) if solid else frame(2.6, 2, 7, 12.2, 1, S())
    win = rect(4, 3.6, 4, 3, hole=True) if solid else rect(4.2, 3.8, 3.6, 2.6)
    return body + win + line([(9.6, 5), (12.6, 5), (12.6, 10.6), (14, 10.6)], S()) + line([(1.6, 14.6), (10.8, 14.6)], S())


def traffic_light(solid):
    ys = (4.8, 8, 11.2)
    if solid:
        s = rrect(4.4, 1.2, 7.2, 13.6, 2.4)
        for y in ys:
            s += circle(8, y, 1.2, hole=True)
        return s
    s = frame(4.6, 1.4, 6.8, 13.2, 2.4, S())
    for y in ys:
        s += circle(8, y, 0.9)
    return s


def face(kind):
    def f(solid):
        eyes = [(5.7, 6.4), (10.3, 6.4)]
        if solid:
            s = circle(8, 8, 7)
            for x, y in eyes:
                s += circle(x, y, 0.95, hole=True)
            if kind == "smile":
                s += polygon(sector(8, 7.8, 2.2, 3.7, 25, 155), hole=True)
            elif kind == "frown":
                s += polygon(sector(8, 13.2, 2.2, 3.7, 205, 335), hole=True)
            elif kind == "meh":
                s += rect(5.4, 10, 5.2, 1.3, hole=True)
            elif kind == "laugh":
                s += polygon([(4.6, 9.2), (11.4, 9.2)] + pts_arc(8, 9.2, 3.4, 0, 180, 14)[1:-1], hole=True)
            elif kind == "surprise":
                s += circle(8, 10.6, 1.5, hole=True)
            else:
                s += polygon(sector(8, 13.4, 2.0, 3.4, 205, 335), hole=True)
            return s
        s = ring(8, 8, 6.2)
        for x, y in eyes:
            s += circle(x, y, 0.85)
        w = min(W(), 1.5)
        if kind == "smile":
            s += arc(8, 7.6, 3.2, 28, 152, w)
        elif kind == "frown":
            s += arc(8, 13, 3.2, 208, 332, w)
        elif kind == "meh":
            s += line([(5.6, 10.6), (10.4, 10.6)], w)
        elif kind == "laugh":
            s += polygon([(4.8, 9.2), (11.2, 9.2)] + pts_arc(8, 9.2, 3.2, 0, 180, 14)[1:-1])
        elif kind == "surprise":
            s += ring(8, 10.8, 1.1, w)
        else:
            s += arc(8, 13.2, 3, 208, 332, w)
        return s
    return f


def angry_brows(base):
    def f(solid):
        s = base(solid)
        if solid:
            return s
        return s + line([(4.2, 4.2), (6.8, 5.4)], min(W(), 1.4)) + line([(11.8, 4.2), (9.2, 5.4)], min(W(), 1.4))
    return f


def bed(solid):
    w = S()
    return (line([(1.8, 2.8), (1.8, 13.6)], w) + (rrect(1.8, 8.6, 12.6, 3.4, 0.8) if solid else frame(2.2, 8.4, 12.2, 3.6, 0.8, w))
            + line([(14.2, 12), (14.2, 13.6)], w) + (rrect(3.6, 5.2, 3.8, 2.6, 1.1) if solid else frame(3.8, 5.4, 3.4, 2.4, 1.1, w)))


def couch(solid):
    w = S()
    return ((rrect(2.6, 3.4, 10.8, 5.6, 1.8) + rrect(1, 7.6, 14, 5, 1.6) if solid else frame(2.8, 3.6, 10.4, 5.4, 1.8, w) + frame(1.2, 7.6, 13.6, 4.8, 1.6, w))
            + line([(3, 12.6), (3, 14.2)], w) + line([(13, 12.6), (13, 14.2)], w))


def bath(solid):
    w = S()
    tub = [(1.4, 8.2), (14.6, 8.2), (13.6, 11.2), (11.8, 12.8), (4.2, 12.8), (2.4, 11.2)]
    return (poly(tub, solid, 0.8) + arc(4.2, 4.6, 1.8, 180, 360, w) * 0 + line([(3.6, 8), (3.6, 3.6), (5, 2.4), (6.6, 2.4)], w)
            + line([(4.2, 13), (3.4, 14.6)], w) + line([(11.8, 13), (12.6, 14.6)], w))


def door(open_):
    def f(solid):
        w = S()
        if not open_:
            body = rrect(3.2, 1.4, 9.6, 13.2, 0.8) if solid else frame(3.4, 1.6, 9.2, 12.8, 0.8, w)
            return body + (circle(10, 8.4, 0.9, hole=True) if solid else circle(10.2, 8.4, 0.8)) + line([(1.8, 14.6), (14.2, 14.6)], w)
        d = [(3.6, 1.6), (10, 3), (10, 13), (3.6, 14.4)]
        if solid:
            return polygon(d) + line([(11.4, 2), (11.4, 14)], w) * 0 + rect(11.6, 1.6, 1.6, 12.8) + circle(8.4, 8.4, 0.7, hole=True)
        return line(d, w, close=True) + line([(11.6, 14.4), (11.6, 2), (14, 2)], w) * 0 + line([(1.8, 14.6), (14.2, 14.6)], w) + circle(8.2, 8.4, 0.7)
    return f


def apple(solid):
    body = bez((8, 4.8), [((6.4, 3.4), (2.8, 4.2), (2.8, 8.8)), ((2.8, 12), (5.2, 14.8), (6.8, 14.8)),
                          ((7.4, 14.8), (7.8, 14.4), (8, 14.4)), ((8.2, 14.4), (8.6, 14.8), (9.2, 14.8)),
                          ((10.8, 14.8), (13.2, 12), (13.2, 8.8)), ((13.2, 4.2), (9.6, 3.4), (8, 4.8))], 14)
    s = polygon(body) if solid else line(shrink(body, 0.8), S(), close=True)
    return s + line([(8, 4.6), (8.8, 2.2)], S()) + polygon([(9, 2.6), (12.4, 1.8), (11.6, 4.6)])


def pizza(solid):
    pts = [(1.8, 3.4), (8, 2), (14.2, 3.4), (8, 14.6)]
    s = poly(pts, solid, 1.0)
    dots = [(6.6, 6.4), (9.8, 6.8), (8, 10)]
    return s + (sum((circle(x, y, 0.9, hole=True) for x, y in dots), []) if solid else sum((circle(x, y, 0.8) for x, y in dots), []))


def cake(solid):
    w = S()
    if solid:
        return (rrect(1.8, 9, 12.4, 5.4, 1) + rrect(3.4, 5.4, 9.2, 3.2, 1) + rect(5.6, 3, 1.2, 2.2) + rect(9.2, 3, 1.2, 2.2)
                + circle(6.2, 2, 0.9) + circle(9.8, 2, 0.9))
    return (frame(1.9, 9, 12.2, 5.2, 1, w) + frame(3.5, 5.6, 9, 3.4, 0.8, w) + line([(6.2, 3.2), (6.2, 5.6)], w) + line([(9.8, 3.2), (9.8, 5.6)], w)
            + circle(6.2, 2, 0.8) + circle(9.8, 2, 0.8))


def ice_cream(solid):
    cone = [(4.4, 8.4), (11.6, 8.4), (8, 15)]
    scoop = pts_arc(8, 7.2, 4.2, 180, 360, 20) + [(12.2, 8.4), (3.8, 8.4)]
    return poly(cone, solid, 0.8) + poly(scoop, solid, 0.8)


def egg(solid):
    pts = []
    for i in range(0, 361, 10):
        t = math.radians(i)
        y = 9 + 5.8 * math.sin(t)
        k = 1.0 - 0.22 * max(0.0, -math.sin(t))
        pts.append((8 + 4.8 * k * math.cos(t), y))
    return polygon(pts) if solid else line(shrink(pts, 0.8), S(), close=True)


def dumbbell(solid):
    w = S()
    plates = [rrect(1.4, 4.6, 2.4, 6.8, 0.8), rrect(12.2, 4.6, 2.4, 6.8, 0.8), rrect(3.8, 6, 1.6, 4, 0.6), rrect(10.6, 6, 1.6, 4, 0.6)]
    if solid:
        return sum(plates, []) + rect(5.4, 7.4, 5.2, 1.4)
    return (frame(1.6, 4.8, 2.2, 6.4, 0.8, w) + frame(12.2, 4.8, 2.2, 6.4, 0.8, w) + line([(3.8, 8), (12.2, 8)], w))


def soccer(solid):
    pent = [(8, 5.4), (10.4, 7.2), (9.5, 10), (6.5, 10), (5.6, 7.2)]
    s = ring(8, 8, 6.2, S())
    for i, (x, y) in enumerate(pent):
        dx, dy = x - 8, y - 8
        n = math.hypot(dx, dy)
        s += line([(x, y), (8 + dx / n * 5.6, 8 + dy / n * 5.6)], 1.1)
    return s + (polygon(pent) if solid else line(pent, 1.1, close=True))


def basketball(solid):
    s = ring(8, 8, 6.2, S()) + line([(8, 1.8), (8, 14.2)], 1.2) + line([(1.8, 8), (14.2, 8)], 1.2)
    return s + arc(0.4, 8, 6.6, -52, 52, 1.2) + arc(15.6, 8, 6.6, 128, 232, 1.2)


def medal(solid):
    s = line([(4.6, 1.6), (7.2, 6.4)], S()) + line([(11.4, 1.6), (8.8, 6.4)], S())
    return s + (circle(8, 10.4, 4) if solid else ring(8, 10.4, 3.2, S()))


def barcode(solid):
    s = []
    x = 1.8
    pattern = ((1, 0.8), (2, 0.9), (1, 0.8), (1, 0.9), (2, 0.8), (1, 0.9), (2, 0.8), (1, 0.8), (1, 0))
    total = sum(w + g for w, g in pattern)
    k = 12.4 / total
    for wdt, gap in pattern:
        s += rect(x, 2.6, wdt * k, 10.8)
        x += (wdt + gap) * k
    return s


def qrcode(solid):
    def finder(x, y):
        if solid:
            return rrect(x, y, 5, 5, 0.8) + rect(x + 1.2, y + 1.2, 2.6, 2.6, hole=True) + rect(x + 1.8, y + 1.8, 1.4, 1.4)
        return frame(x, y, 5, 5, 0.6, 1.2) + rect(x + 1.7, y + 1.7, 1.6, 1.6)
    return (finder(1.4, 1.4) + finder(9.6, 1.4) + finder(1.4, 9.6) + rect(9.8, 9.8, 1.6, 1.6) + rect(12.6, 9.8, 1.8, 1.8)
            + rect(9.8, 12.6, 1.8, 1.8) + rect(12.6, 12.8, 1.8, 1.6))


def tags(solid):
    front = [(1.4, 5), (7.2, 5), (12.4, 10.2), (8.2, 14.4), (1.4, 8.4)]
    back = line([(5.2, 2.4), (9.6, 2.4), (14.8, 7.6), (13, 9.4)], S())
    if solid:
        return polygon(front) + circle(4.2, 7.8, 1.1, hole=True) + back
    return poly(front, False) + circle(4.2, 7.6, 0.9) + back


def bag(solid):
    body = [(2.4, 5.2), (13.6, 5.2), (14.2, 14.4), (1.8, 14.4)]
    return poly(body, solid, 0.9) + arc(8, 5.6, 2.8, 180, 360, S())


def cart_plus(solid):
    s = line([(1.2, 2.2), (3.2, 2.2), (5, 10.6), (12.6, 10.6)]) + circle(6, 13.2, 1.3) + circle(11.6, 13.2, 1.3)
    basket = [(3.4, 4.4), (14.6, 4.4), (13.2, 9.6), (4.9, 9.6)]
    plus = [(8.6, 5.4), (9.8, 5.4), (9.8, 6.4), (10.8, 6.4), (10.8, 7.6), (9.8, 7.6), (9.8, 8.6), (8.6, 8.6), (8.6, 7.6), (7.6, 7.6), (7.6, 6.4), (8.6, 6.4)]
    plus = [(x + 0.2, y - 0.2) for x, y in plus]
    if solid:
        return s + polygon(basket) + polygon(plus, hole=True)
    return s + line([(4.6, 5.6), (13.2, 5.6), (12.2, 8.6), (5.5, 8.6)], min(W(), 1.6), close=True) + line([(9, 5.9), (9, 8.3)], 1.3) + line([(7.8, 7.1), (10.2, 7.1)], 1.3)


def list_check(solid):
    s = []
    for y in (3.6, 8, 12.4):
        s += line([(1.8, y), (2.8, y + 1), (4.6, y - 1.2)], S()) + line([(7, y), (14, y)], S())
    return s


def table_list(solid):
    w = min(W(), 1.4)
    return frame(1.6, 2, 12.8, 12, 1.4, w) + line([(2, 6), (14, 6)], w) + line([(2, 10), (14, 10)], w) + line([(6, 6.2), (6, 13.8)], w)


def folder_minus(solid):
    pts = [(1, 3), (6, 3), (7.5, 4.5), (15, 4.5), (15, 13), (1, 13)]
    if solid:
        return polygon(pts) + rect(5.4, 8.1, 5.2, 1.4, hole=True)
    return line([(2, 4), (5.6, 4), (7.1, 5.5), (14, 5.5), (14, 12), (2, 12)], close=True, w=S()) + line([(5.8, 8.8), (10.2, 8.8)], S())


def paintbrush(solid):
    handle = line([(13.8, 2.2), (8, 8)], 2.0 if solid else min(W(), 1.8))
    bristles = [(7.4, 8.6), (9, 10.2), (6.4, 13.8), (2.6, 14.2), (3.2, 10.4)]
    return handle + poly(bristles, solid, 0.8)


def edit_square(solid):
    w = S()
    frame_ = line([(7, 3), (3.6, 3), (2.2, 4.4), (2.2, 12.4), (3.6, 13.8), (11.6, 13.8), (13, 12.4), (13, 9)], w)
    pen = line([(13.8, 2.2), (7.6, 8.4)], 2.0 if solid else w) + polygon([(7, 7.8), (8.2, 9), (5.8, 10.2)])
    return frame_ + pen


def hashtag(solid):
    return (line([(6, 2.4), (4.8, 13.6)]) + line([(11.2, 2.4), (10, 13.6)]) + line([(2.6, 6), (13.6, 6)]) + line([(2.4, 10.2), (13.4, 10.2)]))


def pull_request(solid):
    return (ring(4.2, 3.4, 1.4, S()) + ring(4.2, 12.6, 1.4, S()) + line([(4.2, 5.2), (4.2, 10.8)], S()) + ring(11.8, 12.6, 1.4, S())
            + line([(11.8, 10.8), (11.8, 6.4), (10.4, 4.4), (7.6, 4.4)], S()) + polygon([(8.6, 2.6), (6, 4.4), (8.6, 6.2)]))


def tower(solid):
    s = line([(8, 7.2), (8, 14.4)]) + circle(8, 5.6, 1.5)
    for r in (3.4, 5.8):
        s += arc(8, 5.6, r, 148, 212, S()) + arc(8, 5.6, r, -32, 32, S())
    return s


def voicemail(solid):
    return ring(4.4, 8, 2.4, S()) + ring(11.6, 8, 2.4, S()) + line([(4.4, 10.4), (11.6, 10.4)], S())


def equals(solid):
    return line([(2.6, 5.6), (13.4, 5.6)]) + line([(2.6, 10.4), (13.4, 10.4)])


def divide(solid):
    return line([(2.6, 8), (13.4, 8)]) + circle(8, 3.6, 1.4) + circle(8, 12.4, 1.4)


def hourglass(solid):
    top = [(3.6, 1.8), (12.4, 1.8), (8.4, 8), (7.6, 8)]
    bot = [(7.6, 8), (8.4, 8), (12.4, 14.2), (3.6, 14.2)]
    if solid:
        return polygon([(3.4, 1.4), (12.6, 1.4), (12.6, 3), (9.2, 8), (12.6, 13), (12.6, 14.6), (3.4, 14.6), (3.4, 13), (6.8, 8), (3.4, 3)]) + polygon([(6.4, 11.6), (9.6, 11.6), (10.6, 13), (5.4, 13)], hole=True)
    return (line([(3.6, 1.8), (12.4, 1.8)]) + line([(3.6, 14.2), (12.4, 14.2)])
            + line([(4.6, 1.8), (4.6, 3), (8, 8), (4.6, 13), (4.6, 14.2)], S()) + line([(11.4, 1.8), (11.4, 3), (8, 8), (11.4, 13), (11.4, 14.2)], S()))


def contrast(solid):
    half = pts_arc(8, 8, 6.2, -90, 90, 20)
    return ring(8, 8, 6.2) + polygon(half)


def bullseye(solid):
    if solid:
        return circle(8, 8, 7) + circle(8, 8, 4.6, hole=True) + circle(8, 8, 2.6) + circle(8, 8, 1.2, hole=True) * 0
    return ring(8, 8, 6.2, S()) + ring(8, 8, 3.2, S()) + circle(8, 8, 0.9)


def magnet(solid):
    left = rrect(2.4, 1.6, 3.2, 6, 0.6) if solid else frame(2.6, 1.8, 2.8, 5.6, 0.6, S())
    right = rrect(10.4, 1.6, 3.2, 6, 0.6) if solid else frame(10.6, 1.8, 2.8, 5.6, 0.6, S())
    return left + right + arc(8, 7.6, 4.4, 0, 180, 3.2 if solid else W() * 1.4)


def bell_slash(solid):
    dome = pts_arc(8, 7, 4.6, 180, 360, 20)
    pts = dome + [(12.6, 10.4), (14, 12), (2, 12), (3.4, 10.4)]
    a, b = (2.4, 2.2), (13.6, 13.8)
    gap = 1.5 + S() / 2
    out = stroke_runs(cut_runs(shrink(pts, 0.8), a, b, gap, close=True), S()) + stroke_runs(cut_runs([(6.9, 14.1), (9.1, 14.1)], a, b, 0.3), S())
    return out + line([a, b], S())


def crown(solid):
    pts = [(1.4, 12), (2.4, 4.6), (5.6, 8), (8, 3), (10.4, 8), (13.6, 4.6), (14.6, 12)]
    return poly(pts, solid, 0.8) + (rrect(1.4, 12.6, 13.2, 1.8, 0.6) if solid else line([(2, 13.6), (14, 13.6)], S()))


def gem(solid):
    top = [(4, 2.4), (12, 2.4), (14.8, 6), (1.2, 6)]
    bot = [(1.6, 7), (14.4, 7), (8, 14.6)]
    return poly(top, solid, 0.8) + poly(bot, solid, 0.9)


def award(solid):
    ribbons = [(5.4, 9), (4, 14.4), (8, 12.4), (12, 14.4), (10.6, 9)]
    return (circle(8, 5.6, 4.4) if solid else ring(8, 5.6, 3.6, S())) + poly(ribbons, solid, 0.7)


ICONS = {
    "arrow-right-to-bracket": lambda s: arrow_bracket(False), "arrow-right-from-bracket": lambda s: arrow_bracket(True),
    "up-down-left-right": move_all, "share-from-square": share_square, "circle-play": circle_media("play"),
    "circle-pause": circle_media("pause"), "circle-stop": circle_media("stop"), "volume-off": volume_off,
    "user-tie": user_tie, "location-crosshairs": crosshairs, "route": route, "signs-post": signs,
    "mountain": mountain, "tree": tree, "gas-pump": gas_pump, "traffic-light": traffic_light,
    "face-smile": face("smile"), "face-frown": face("frown"), "face-meh": face("meh"), "face-laugh": face("laugh"),
    "face-surprise": face("surprise"), "face-angry": angry_brows(face("angry")), "bed": bed, "couch": couch, "bath": bath,
    "door-closed": door(False), "door-open": door(True), "apple-whole": apple, "pizza-slice": pizza,
    "cake-candles": cake, "ice-cream": ice_cream, "egg": egg, "dumbbell": dumbbell, "futbol": soccer,
    "basketball": basketball, "medal": medal, "barcode": barcode, "qrcode": qrcode, "tags": tags,
    "bag-shopping": bag, "cart-plus": cart_plus, "list-check": list_check, "table-list": table_list,
    "folder-minus": folder_minus, "paintbrush": paintbrush, "pen-to-square": edit_square, "hashtag": hashtag,
    "code-pull-request": pull_request, "tower-broadcast": tower, "voicemail": voicemail, "equals": equals,
    "divide": divide, "hourglass-half": hourglass, "circle-half-stroke": contrast, "bullseye": bullseye,
    "magnet": magnet, "bell-slash": bell_slash, "crown": crown, "gem": gem, "award": award,
    "battery-three-quarters": battery_level(0.75),
}
