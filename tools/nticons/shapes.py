# MIT License - see LICENSE
"""Shape primitives for the NtIcons font, on a 16 x 16 grid with y pointing down.

A shape is a list of contours; a contour is a list of segments ("M", p), ("L", p), ("C", p1, p2, p3), closed
implicitly. Fills share one winding direction and overlap freely (non-zero winding makes their union). A hole has
the opposite direction and must lie where exactly one fill lies.
"""
import math

K = 0.5522847498  # cubic Bezier circle constant
STROKE = 2.0  # the stroke width that line(), arc() and ring() use unless given one; the builder sets it per weight


def circle(cx, cy, r, hole=False):
    k = K * r
    pts = [(cx + r, cy), (cx, cy + r), (cx - r, cy), (cx, cy - r)]  # clockwise on screen
    c = [("M", pts[0]),
         ("C", (cx + r, cy + k), (cx + k, cy + r), pts[1]),
         ("C", (cx - k, cy + r), (cx - r, cy + k), pts[2]),
         ("C", (cx - r, cy - k), (cx - k, cy - r), pts[3]),
         ("C", (cx + k, cy - r), (cx + r, cy - k), pts[0])]
    return [reverse(c) if hole else c]


def ring(cx, cy, r, w=None):
    w = STROKE if w is None else w
    return circle(cx, cy, r + w / 2) + circle(cx, cy, r - w / 2, hole=True)


def polygon(points, hole=False):
    pts = list(points)
    if len(pts) < 3:
        return []  # nothing is left, for instance of a shape that was clipped away
    if (area(pts) < 0) != hole:
        pts.reverse()
    return [[("M", pts[0])] + [("L", p) for p in pts[1:]]]


def rect(x, y, w, h, hole=False):
    return polygon([(x, y), (x + w, y), (x + w, y + h), (x, y + h)], hole)


def rrect(x, y, w, h, r, hole=False):
    r = min(r, w / 2, h / 2)
    k = r * (1 - K)
    c = [("M", (x + r, y)), ("L", (x + w - r, y)),
         ("C", (x + w - k, y), (x + w, y + k), (x + w, y + r)), ("L", (x + w, y + h - r)),
         ("C", (x + w, y + h - k), (x + w - k, y + h), (x + w - r, y + h)), ("L", (x + r, y + h)),
         ("C", (x + k, y + h), (x, y + h - k), (x, y + h - r)), ("L", (x, y + r)),
         ("C", (x, y + k), (x + k, y), (x + r, y))]
    return [reverse(c) if hole else c]


def frame(x, y, w, h, r, t=None):
    """A rounded rectangle outline of thickness t."""
    t = STROKE if t is None else t
    t = max(0.2, min(t, w / 2 - 0.25, h / 2 - 0.25))  # a stroke wider than half the shape would turn the hole inside out
    return rrect(x, y, w, h, r) + rrect(x + t, y + t, w - 2 * t, h - 2 * t, max(r - t, 0.3), hole=True)


def capsule(p1, p2, w):
    """A stroked segment with round caps."""
    (x1, y1), (x2, y2) = p1, p2
    r = w / 2
    a = math.atan2(y2 - y1, x2 - x1)
    nx, ny = -math.sin(a) * r, math.cos(a) * r
    tx, ty = math.cos(a) * r, math.sin(a) * r
    k = K
    c = [("M", (x1 + nx, y1 + ny)), ("L", (x2 + nx, y2 + ny)),
         ("C", (x2 + nx + tx * k, y2 + ny + ty * k), (x2 + tx + nx * k, y2 + ty + ny * k), (x2 + tx, y2 + ty)),
         ("C", (x2 + tx - nx * k, y2 + ty - ny * k), (x2 - nx + tx * k, y2 - ny + ty * k), (x2 - nx, y2 - ny)),
         ("L", (x1 - nx, y1 - ny)),
         ("C", (x1 - nx - tx * k, y1 - ny - ty * k), (x1 - tx - nx * k, y1 - ty - ny * k), (x1 - tx, y1 - ty)),
         ("C", (x1 - tx + nx * k, y1 - ty + ny * k), (x1 + nx - tx * k, y1 + ny - ty * k), (x1 + nx, y1 + ny))]
    return [c if area(flat(c)) >= 0 else reverse(c)]


def line(points, w=None, close=False):
    w = STROKE if w is None else w
    pts = list(points) + ([points[0]] if close else [])
    out = []
    for a, b in zip(pts, pts[1:]):
        out += capsule(a, b, w)
    return out


def arc(cx, cy, r, a0, a1, w=None, step=8):
    """A stroked circular arc from angle a0 to a1 in degrees (0 = right, 90 = down)."""
    n = max(1, int(abs(a1 - a0) / step))
    pts = [(cx + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)),
            cy + r * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]
    return line(pts, w)


def rotate(shape, deg, cx=8, cy=8):
    s, c = math.sin(math.radians(deg)), math.cos(math.radians(deg))
    return mapped(shape, lambda p: (cx + (p[0] - cx) * c - (p[1] - cy) * s, cy + (p[0] - cx) * s + (p[1] - cy) * c))


def mirror(shape, cx=8):
    out = mapped(shape, lambda p: (2 * cx - p[0], p[1]))
    return [reverse(c) for c in out]


def mapped(shape, f):
    return [[(s[0],) + tuple(f(p) for p in s[1:]) for s in c] for c in shape]


def ends(c):
    return [s[-1] for s in c]


def flat(c):
    return ends(c)


def area(pts):
    return sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(pts, pts[1:] + pts[:1])) / 2


def reverse(c):
    """The same closed contour in the opposite direction."""
    c = list(c)
    p0 = c[0][1]
    if c[-1][-1] != p0:
        c.append(("L", p0))
    segs = c[1:]
    pts = [p0] + [s[-1] for s in segs]  # pts[i] is where segment i (0-based) starts; pts[-1] == p0
    out = [("M", p0)]
    for i in range(len(segs) - 1, -1, -1):
        s = segs[i]
        out.append(("L", pts[i]) if s[0] == "L" else ("C", s[2], s[1], pts[i]))
    return out


def inset(points, d):
    """A convex polygon moved inward by d: every edge slides along its normal and neighbors are joined again."""
    pts = [p for i, p in enumerate(points) if i == 0 or p != points[i - 1]]
    if len(pts) > 1 and pts[0] == pts[-1]:
        pts.pop()
    sign = 1 if area(pts) > 0 else -1
    lines = []
    for a, b in zip(pts, pts[1:] + pts[:1]):
        dx, dy = b[0] - a[0], b[1] - a[1]
        n = math.hypot(dx, dy)
        nx, ny = -dy / n * sign, dx / n * sign  # inward normal when the winding is positive (y down)
        lines.append(((a[0] + nx * d, a[1] + ny * d), (dx, dy)))
    out = []
    for i in range(len(lines)):
        (p1, d1), (p2, d2) = lines[i - 1], lines[i]
        det = d1[0] * d2[1] - d1[1] * d2[0]
        t = ((p2[0] - p1[0]) * d2[1] - (p2[1] - p1[1]) * d2[0]) / det
        out.append((p1[0] + d1[0] * t, p1[1] + d1[1] * t))
    return out


def dist_to_segment(p, a, b):
    """The distance from point p to the segment a-b."""
    dx, dy = b[0] - a[0], b[1] - a[1]
    t = max(0.0, min(1.0, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / (dx * dx + dy * dy)))
    return math.hypot(p[0] - (a[0] + t * dx), p[1] - (a[1] + t * dy))


def cut_runs(points, a, b, gap, close=False, step=0.25):
    """The runs of a polyline that stay at least `gap` away from the segment a-b (the polyline is resampled)."""
    pts = list(points) + ([points[0]] if close else [])
    dense = []
    for p, q in zip(pts, pts[1:]):
        n = max(1, int(math.hypot(q[0] - p[0], q[1] - p[1]) / step))
        dense += [(p[0] + (q[0] - p[0]) * i / n, p[1] + (q[1] - p[1]) * i / n) for i in range(n)]
    dense.append(pts[-1])
    runs, cur = [], []
    for p in dense:
        if dist_to_segment(p, a, b) >= gap:
            cur.append(p)
        elif cur:
            runs.append(cur)
            cur = []
    if cur:
        if close and runs and dist_to_segment(dense[0], a, b) >= gap:
            runs[0] = cur + runs[0]  # the polyline is a loop: the last run continues into the first
        else:
            runs.append(cur)
    return [r for r in runs if len(r) > 1]


def stroke_runs(runs, w=None):
    out = []
    for r in runs:
        out += line(r, w)
    return out


def clip_convex(points, a, b, gap, side):
    """A convex polygon cut to the part that lies at least `gap` from the line a-b on one side (+1 or -1)."""
    dx, dy = b[0] - a[0], b[1] - a[1]
    n = math.hypot(dx, dy)

    def d(p):
        return side * ((p[0] - a[0]) * dy - (p[1] - a[1]) * dx) / n - gap

    out = []
    for p, q in zip(points, points[1:] + points[:1]):
        dp, dq = d(p), d(q)
        if dp >= 0:
            out.append(p)
        if (dp >= 0) != (dq >= 0):
            t = dp / (dp - dq)
            out.append((p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t))
    return out
