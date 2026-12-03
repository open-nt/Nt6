# MIT License - see LICENSE
"""The icons of NtIcons that are not drawn from scratch: their center lines are the paths of the "phone", "bug", "bold" and
"fingerprint" icons of Lucide (https://lucide.dev, ISC License, Copyright (c) Lucide Icons and Contributors; see assets/icons/
NOTICE.md), drawn with the strokes of Nt. A handset, a beetle, a bold B and a fingerprint are shapes that are hard to do better.

Lucide draws on a grid of 24 with its center line 2 from the edge; ours has 16 with a margin of 1: x' = 0.6 x + 0.8.
"""

LUCIDE_PHONE = ("M13.832 16.568a1 1 0 0 0 1.213-.303l.355-.465A2 2 0 0 1 17 15h3a2 2 0 0 1 2 2v3a2 2 0 0 1-2 2A18 18 0 0 1 2 4a2 2 0 0 1 2-2h3a2 2 0 0 1 2 2v3a2 2 0 0 1-.8 1.6l-.468.351a1 1 0 0 0-.292 1.233 14 14 0 0 0 6.392 6.384")


def svg_points(d, steps=32):
    """The points of an SVG path, curves flattened: a list of subpaths of points."""
    from fontTools.pens.recordingPen import RecordingPen
    from fontTools.svgLib.path import parse_path
    pen = RecordingPen()
    parse_path(d, pen)
    subpaths, cur, last = [], [], None
    for op, args in pen.value:
        if op == "moveTo":
            if cur:
                subpaths.append(cur)
            cur = [args[0]]
            last = args[0]
        elif op == "lineTo":
            cur.append(args[0])
            last = args[0]
        elif op == "curveTo":
            p0, (p1, p2, p3) = last, args
            for i in range(1, steps + 1):
                t = i / steps
                u = 1 - t
                cur.append((u ** 3 * p0[0] + 3 * u * u * t * p1[0] + 3 * u * t * t * p2[0] + t ** 3 * p3[0],
                            u ** 3 * p0[1] + 3 * u * u * t * p1[1] + 3 * u * t * t * p2[1] + t ** 3 * p3[1]))
            last = p3
        elif op == "qCurveTo":
            p0, (p1, p2) = last, args
            for i in range(1, steps + 1):
                t = i / steps
                u = 1 - t
                cur.append((u * u * p0[0] + 2 * u * t * p1[0] + t * t * p2[0], u * u * p0[1] + 2 * u * t * p1[1] + t * t * p2[1]))
            last = p2
    if cur:
        subpaths.append(cur)
    return subpaths

# The "bold" icon: a letter B drawn as one stroke.
LUCIDE_BOLD = "M6 12h9a4 4 0 010 8H7a1 1 0 01-1-1V5a1 1 0 011-1h7a4 4 0 010 8"

# The "fingerprint" icon: one path for each stroke (the fifth is a dot).
LUCIDE_FINGERPRINT = [
    "M12 10a2 2 0 0 0-2 2c0 1.02-.1 2.51-.26 4",
    "M14 13.12c0 2.38 0 6.38-1 8.88",
    "M17.29 21.02c.12-.6.43-2.3.5-3.02",
    "M2 12a10 10 0 0 1 18-6",
    "M2 16h.01",
    "M21.8 16c.2-2 .131-5.354 0-6",
    "M5 19.5C5.5 18 6 15 6 12a6 6 0 0 1 .34-2",
    "M8.65 22c.21-.66.45-1.32.57-2",
    "M9 6.8a6 6 0 0 1 9 5.2v2",
]

# The "bug" icon: one path for each stroke of it. The second is the closed body and the last the head.
LUCIDE_BUG = [
    "M12 20v-9",
    "M14 7a4 4 0 0 1 4 4v3a6 6 0 0 1-12 0v-3a4 4 0 0 1 4-4z",
    "M14.12 3.88 16 2",
    "M21 21a4 4 0 0 0-3.81-4",
    "M21 5a4 4 0 0 1-3.55 3.97",
    "M22 13h-4",
    "M3 21a4 4 0 0 1 3.81-4",
    "M3 5a4 4 0 0 0 3.55 3.97",
    "M6 13H2",
    "m8 2 1.88 1.88",
    "M9 7.13V6a3 3 0 1 1 6 0v1.13",
]


def scaled(points):
    return [(0.6 * x + 0.8, 0.6 * y + 0.8) for x, y in points]


def subpaths(d, steps=32):
    """The subpaths of an SVG path as (points, closed) pairs, curves flattened."""
    from fontTools.pens.recordingPen import RecordingPen
    from fontTools.svgLib.path import parse_path
    pen = RecordingPen()
    parse_path(d, pen)
    out, cur, last = [], [], None

    def flush(closed):
        nonlocal cur
        if len(cur) > 1:
            out.append((cur, closed))
        cur = []

    for op, args in pen.value:
        if op == "moveTo":
            flush(False)
            cur = [args[0]]
            last = args[0]
        elif op == "lineTo":
            cur.append(args[0])
            last = args[0]
        elif op in ("curveTo", "qCurveTo"):
            if op == "curveTo":
                p0, (p1, p2, p3) = last, args
                f = lambda t: tuple((1 - t) ** 3 * p0[i] + 3 * (1 - t) ** 2 * t * p1[i] + 3 * (1 - t) * t * t * p2[i] + t ** 3 * p3[i] for i in (0, 1))
                end = p3
            else:
                p0, (p1, p2) = last, args
                f = lambda t: tuple((1 - t) ** 2 * p0[i] + 2 * (1 - t) * t * p1[i] + t * t * p2[i] for i in (0, 1))
                end = p2
            cur += [f(i / steps) for i in range(1, steps + 1)]
            last = end
        elif op in ("closePath", "endPath"):
            if cur and op == "closePath" and cur[0] == cur[-1]:
                cur.pop()
            flush(op == "closePath")
    flush(False)
    return out
