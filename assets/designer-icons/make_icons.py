#!/usr/bin/env python3
# MIT License - see LICENSE
#
# Draws the widget box icons of Nt Designer: one 32x32 SVG for each class, in the Nt palette (see the nt-icon-style
# skill): teal bodies lit from the upper left, neon highlights, white marks, nothing brown, orange, yellow, red or
# blue. Run it in this directory; it writes <ClassName>.svg and, with --sheet, a preview sheet (sheet.svg).
import math
import sys

P, DP, T, DT, N, ND, W, M = '#0B2E27', '#06201B', '#13977F', '#0C6655', '#3FD9B4', '#2BB894', '#FFFFFF', '#A6CDC3'
PALE = '#E3F4EF'
DEFS = ('<defs>'
        f'<linearGradient id="t" x1="0" y1="0" x2="0.4" y2="1"><stop offset="0" stop-color="{N}"/><stop offset="0.35" stop-color="{T}"/><stop offset="1" stop-color="{DT}"/></linearGradient>'
        f'<linearGradient id="n" x1="0" y1="0" x2="0.3" y2="1"><stop offset="0" stop-color="#7DEBD0"/><stop offset="1" stop-color="{ND}"/></linearGradient>'
        f'<linearGradient id="p" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#16463C"/><stop offset="1" stop-color="{P}"/></linearGradient>'
        f'<linearGradient id="w" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="{W}"/><stop offset="1" stop-color="#CFE9E2"/></linearGradient>'
 f'<linearGradient id="c" x1="0" y1="0" x2="0.3" y2="1"><stop offset="0" stop-color="#F2A49C"/><stop offset="1" stop-color="#B83A2E"/></linearGradient>'
        f'<pattern id="h" width="5" height="5" patternUnits="userSpaceOnUse" patternTransform="rotate(45)"><rect width="5" height="5" fill="{PALE}"/><rect width="2.2" height="5" fill="{T}"/></pattern>'
        '</defs>')


def r(x, y, w, h, rad=2, fill='url(#t)', stroke=None, sw=1, op=1):
    s = f' stroke="{stroke}" stroke-width="{sw}"' if stroke else ''
    o = f' opacity="{op}"' if op != 1 else ''
    return f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{rad}" fill="{fill}"{s}{o}/>'


def bar(x, y, w, h=2, c=W, op=0.95):
    return r(x, y, w, h, h / 2, c, op=op)


def circ(cx, cy, rad, fill='url(#t)', stroke=None, sw=1):
    s = f' stroke="{stroke}" stroke-width="{sw}"' if stroke else ''
    return f'<circle cx="{cx}" cy="{cy}" r="{rad}" fill="{fill}"{s}/>'


def poly(pts, fill=W, op=1):
    return f'<polygon points="{" ".join(f"{a},{b}" for a, b in pts)}" fill="{fill}" opacity="{op}"/>'


def line(x1, y1, x2, y2, c=W, w=1.6, op=1):
    return f'<line x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}" stroke="{c}" stroke-width="{w}" stroke-linecap="round" opacity="{op}"/>'


def path(d, c=W, w=1.8, fill='none'):
    return f'<path d="{d}" fill="{fill}" stroke="{c}" stroke-width="{w}" stroke-linecap="round" stroke-linejoin="round"/>'


def shine(x, y, w, rad=2):
    return r(x + 1, y + 1, w - 2, 3, rad, W, op=0.22)


def panel(x=3, y=4, w=26, h=24, fill='url(#w)'):
    return r(x, y, w, h, 3, fill, stroke=DT, sw=1)


def field(x=2, y=10, w=28, h=12):
    return r(x, y, w, h, 3, 'url(#w)', stroke=DT, sw=1.2)


def arrow_down(cx, cy, s=3, c=W):
    return poly([(cx - s, cy - s / 2), (cx + s, cy - s / 2), (cx, cy + s)], c)


def arrow_up(cx, cy, s=3, c=W):
    return poly([(cx - s, cy + s / 2), (cx + s, cy + s / 2), (cx, cy - s)], c)


ICONS = {}


def icon(name):
    def deco(fn):
        ICONS[name] = fn
        return fn
    return deco


# ---- layouts and spacers
@icon('QVBoxLayout')
def _():
    return [r(4, y, 24, 6, 2) + shine(4, y, 24) for y in (3, 13, 23)][0] + ''.join(r(4, y, 24, 6, 2) + shine(4, y, 24) for y in (13, 23))


@icon('QHBoxLayout')
def _():
    return ''.join(r(x, 4, 6, 24, 2) + shine(x, 4, 6, 2) for x in (3, 13, 23))


@icon('QGridLayout')
def _():
    return ''.join(r(3 + 9 * i, 3 + 9 * j, 7, 7, 2) for i in range(3) for j in range(3))


@icon('QFormLayout')
def _():
    out = ''
    for j in range(3):
        y = 4 + 9 * j
        out += r(3, y, 8, 6, 2, 'url(#n)') + r(14, y, 15, 6, 2)
    return out


@icon('HorizontalSpacer')
def _():
    return (r(3, 7, 3, 18, 1.5, 'url(#t)') + r(26, 7, 3, 18, 1.5, 'url(#t)') +
            path('M7 16 L10 11 L14 21 L18 11 L22 21 L25 16', N, 2))


@icon('VerticalSpacer')
def _():
    return (r(7, 3, 18, 3, 1.5, 'url(#t)') + r(7, 26, 18, 3, 1.5, 'url(#t)') +
            path('M16 7 L11 10 L21 14 L11 18 L21 22 L16 25', N, 2))


# ---- buttons
@icon('QPushButton')
def _():
    return r(2, 8, 28, 16, 5) + shine(2, 8, 28, 5) + bar(9, 15, 14, 2.4)


@icon('QToolButton')
def _():
    return (r(4, 4, 24, 24, 6) + shine(4, 4, 24, 6) + circ(11, 16, 1.8, W) + circ(16, 16, 1.8, W) + circ(21, 16, 1.8, W) +
            poly([(19, 22), (25, 22), (22, 25.5)], N))


@icon('QRadioButton')
def _():
    return circ(9, 16, 6, 'url(#w)', DT, 1.6) + circ(9, 16, 3, 'url(#n)') + bar(18, 14.8, 11, 2.4, T)


@icon('QCheckBox')
def _():
    return r(3, 9, 14, 14, 4) + shine(3, 9, 14, 4) + path('M6.5 16 L9.5 19.2 L14.5 12.6', W, 2.2) + bar(20, 14.8, 9, 2.4, T)


@icon('QCommandLinkButton')
def _():
    return (r(2, 6, 28, 20, 5, 'url(#p)', stroke=N, sw=1) + circ(10, 16, 5.5, 'url(#n)') + path('M7.5 16 H12.5 M10.5 13.5 L13 16 L10.5 18.5', P, 1.8) +
            bar(18, 12.6, 9, 2.2, W) + bar(18, 17.4, 7, 1.8, M))


@icon('QDialogButtonBox')
def _():
    return r(2, 9, 13, 14, 4) + shine(2, 9, 13, 4) + path('M5.5 16 L7.8 18.4 L11.6 13.4', W, 2) + r(17, 9, 13, 14, 4, 'url(#p)', stroke=N, sw=1) + path('M21.5 13.5 L25.5 18.5 M25.5 13.5 L21.5 18.5', N, 1.8)


# ---- item views and widgets
def list_rows(y0, n, sel, w=18, x=7):
    out = ''
    for i in range(n):
        y = y0 + i * 6
        if i == sel:
            out += r(x - 2, y - 1.6, w + 4, 5.2, 2, 'url(#n)')
            out += bar(x, y, w, 2, W)
        else:
            out += bar(x, y, w - (i % 3) * 3, 2, T, 0.8)
    return out


@icon('QListView')
def _():
    return panel() + list_rows(8, 4, 1)


@icon('QListWidget')
def _():
    return panel(fill='url(#w)') + list_rows(8, 4, 1) + poly([(22, 3), (28, 3), (28, 9)], N)


@icon('QTreeView')
def _():
    return (panel() + r(6, 7, 5, 4, 1, 'url(#t)') + line(8.5, 11, 8.5, 22, T, 1.2) + line(8.5, 16, 13, 16, T, 1.2) + line(8.5, 22, 13, 22, T, 1.2) +
            r(13, 14, 5, 4, 1, 'url(#n)') + r(13, 20, 5, 4, 1, 'url(#t)') + bar(13, 8, 12, 2, T, 0.8) + bar(20, 15, 6, 2, T, 0.7) + bar(20, 21, 7, 2, T, 0.7))


@icon('QTreeWidget')
def _():
    return ICONS['QTreeView']() + poly([(22, 3), (28, 3), (28, 9)], N)


def table(x=3, y=4, w=26, h=24, cols=3, rows=4, widget=False):
    out = panel(x, y, w, h) + r(x, y, w, 6, 3, 'url(#t)') + r(x, y + 3, w, 3, 0, 'url(#t)')
    for i in range(1, cols):
        cx = x + w * i / cols
        out += line(cx, y + 6, cx, y + h, DT, 0.9, 0.7)
    for j in range(1, rows):
        cy = y + 6 + (h - 6) * j / rows
        out += line(x, cy, x + w, cy, DT, 0.9, 0.7)
    out += r(x + w / cols + 1, y + 6 + (h - 6) / rows + 1, w / cols - 2, (h - 6) / rows - 2, 1, 'url(#n)', op=0.9)
    if widget:
        out += poly([(23, 3), (29, 3), (29, 9)], N)
    return out


@icon('QTableView')
def _():
    return table()


@icon('QTableWidget')
def _():
    return table(widget=True)


@icon('QColumnView')
def _():
    out = panel()
    for i in range(3):
        x = 3 + i * 8.7
        out += line(x + 8.7, 4, x + 8.7, 28, DT, 0.9, 0.7) if i < 2 else ''
        out += bar(x + 2, 9, 4.5, 2, T, 0.85) + bar(x + 2, 15, 4.5, 2, T if i != 1 else W, 0.85)
    out += r(11.7, 13.2, 8, 5.6, 2, 'url(#n)') + bar(13.2, 15, 4.5, 2, W)
    return out


@icon('QUndoView')
def _():
    return panel() + list_rows(8, 3, 2) + path('M20 21 A4 4 0 1 1 22 26', T, 1.8) + poly([(17.5, 18.5), (21.5, 17), (21, 22)], T)


# ---- containers
@icon('QGroupBox')
def _():
    return r(3, 8, 26, 20, 4, 'none', stroke=T, sw=2) + r(6, 4, 13, 8, 3, 'url(#n)') + bar(8, 7, 9, 2, P) + circ(11, 20, 2, 'url(#t)') + bar(16, 19, 8, 2, T, 0.8)


@icon('QScrollArea')
def _():
    return panel(3, 4, 26, 24) + r(24, 6, 3, 20, 1.5, 'url(#t)', op=0.35) + r(24, 8, 3, 9, 1.5, 'url(#n)') + bar(7, 9, 12, 2, T, 0.8) + bar(7, 15, 9, 2, T, 0.8) + bar(7, 21, 13, 2, T, 0.8)


@icon('QToolBox')
def _():
    return (r(4, 3, 24, 7, 2.5) + bar(8, 5.8, 10, 2) + r(4, 12, 24, 10, 2, 'url(#w)', stroke=DT) + bar(8, 15, 12, 2, T, 0.8) + bar(8, 18, 8, 2, T, 0.6) +
            r(4, 24, 24, 5, 2.5, 'url(#n)'))


@icon('QTabWidget')
def _():
    return r(3, 11, 26, 17, 3, 'url(#w)', stroke=DT) + r(3, 4, 10, 9, 3, 'url(#n)') + r(15, 6, 9, 7, 3, 'url(#t)') + bar(6, 7.5, 5, 2, P) + bar(8, 17, 14, 2, T, 0.8) + bar(8, 22, 10, 2, T, 0.6)


@icon('QStackedWidget')
def _():
    return r(9, 3, 20, 17, 3, 'url(#t)', op=0.55) + r(6, 7, 20, 17, 3, 'url(#t)', op=0.8) + r(3, 11, 20, 17, 3, 'url(#n)', stroke=W, sw=1) + bar(7, 17, 11, 2, W) + bar(7, 22, 7, 2, W, 0.7)


@icon('QFrame')
def _():
    return r(3, 4, 26, 24, 3, 'url(#h)', stroke=DT, sw=1.6)


@icon('QWidget')
def _():
    return r(3, 4, 26, 24, 1, 'url(#h)', stroke=DT, sw=1.6) + poly([(3, 4), (10, 4), (3, 11)], N)


@icon('QMdiArea')
def _():
    return (r(3, 4, 26, 24, 3, 'url(#p)') + r(5, 7, 15, 12, 2, 'url(#w)', stroke=N) + r(5, 7, 15, 4, 2, 'url(#t)') + r(12, 15, 15, 11, 2, 'url(#w)', stroke=N) + r(12, 15, 15, 4, 2, 'url(#n)') +
            bar(15, 21, 9, 2, T, 0.8))


@icon('QDockWidget')
def _():
    return r(3, 4, 26, 24, 3, 'url(#p)') + r(5, 6, 9, 20, 2, 'url(#w)', stroke=N) + r(5, 6, 9, 4, 2, 'url(#n)') + bar(7, 13, 5, 2, T, 0.8) + bar(7, 18, 5, 2, T, 0.8) + r(16, 6, 11, 20, 2, 'none', stroke=N, sw=1) + poly([(18, 12), (25, 12), (21.5, 16)], N, 0.5)


# ---- input widgets
@icon('QComboBox')
def _():
    return field() + r(21, 10, 9, 12, 3) + arrow_down(25.5, 16, 3) + bar(6, 14.8, 11, 2.4, T, 0.85)


@icon('QFontComboBox')
def _():
    return field() + r(21, 10, 9, 12, 3) + arrow_down(25.5, 16, 3) + path('M12 20 L8 20 M10 20 L11.5 12.5 C12 10.5 13.5 10.5 14 11.5', T, 1.8)


@icon('QLineEdit')
def _():
    return field() + bar(6, 14.8, 11, 2.4, T, 0.85) + r(19.5, 12.4, 1.8, 7.2, 0.9, 'url(#n)')


@icon('QTextEdit')
def _():
    return panel() + bar(7, 8, 18, 2, T, 0.85) + bar(7, 13, 14, 2, T, 0.7) + bar(7, 18, 17, 2, T, 0.7) + bar(7, 23, 9, 2, T, 0.5) + r(21, 20.5, 6, 6, 2, 'url(#n)')


@icon('QPlainTextEdit')
def _():
    return panel() + ''.join(bar(7, 8 + 5 * i, w, 2, DT, 0.75) for i, w in enumerate((16, 11, 18, 7)))


def spin(dot):
    out = field(2, 8, 28, 16) + r(21, 8, 9, 16, 3) + arrow_up(25.5, 13, 2.5) + arrow_down(25.5, 19.2, 2.5) + bar(6, 15, 4, 2.4, T, 0.85)
    out += circ(13.5, 16.2, 1.2, T) + bar(16, 15, 2, 2.4, T, 0.85) if dot else bar(12, 15, 5, 2.4, T, 0.85)
    return out


@icon('QSpinBox')
def _():
    return spin(False)


@icon('QDoubleSpinBox')
def _():
    return spin(True)


def clock(cx, cy, rad):
    return circ(cx, cy, rad, 'url(#w)', T, 1.8) + path(f'M{cx} {cy - rad * 0.55} V{cy} L{cx + rad * 0.45} {cy + rad * 0.3}', DT, 1.6)


def calendar(x, y, w, h, day=True):
    out = r(x, y, w, h, 2.5, 'url(#w)', stroke=DT) + r(x, y, w, h * 0.32, 2.5, 'url(#t)') + r(x, y + h * 0.18, w, h * 0.14, 0, 'url(#t)')
    out += r(x + w * 0.22, y - 2, 2, 4, 1, N) + r(x + w * 0.7, y - 2, 2, 4, 1, N)
    for i in range(3):
        for j in range(2):
            c = 'url(#n)' if (day and i == 1 and j == 1) else T
            out += r(x + w * (0.14 + 0.28 * i), y + h * (0.46 + 0.27 * j), w * 0.2, h * 0.17, 1, c, op=1 if c != T else 0.6)
    return out


@icon('QTimeEdit')
def _():
    return clock(16, 16, 12)


@icon('QDateEdit')
def _():
    return calendar(4, 6, 24, 22)


@icon('QDateTimeEdit')
def _():
    return calendar(2, 5, 22, 20) + circ(23, 23, 7, 'url(#w)', T, 1.6) + path('M23 19 V23 L26 24.6', DT, 1.5)


@icon('QDial')
def _():
    out = circ(16, 16, 13, 'url(#p)', N, 1)
    for k in range(9):
        a = math.radians(135 + k * 33.75)
        out += line(16 + 10 * math.cos(a), 16 + 10 * math.sin(a), 16 + 12 * math.cos(a), 16 + 12 * math.sin(a), N if k < 6 else M, 1.4)
    a = math.radians(135 + 6 * 33.75)
    return out + circ(16, 16, 7, 'url(#t)') + line(16, 16, 16 + 6 * math.cos(a), 16 + 6 * math.sin(a), W, 2.2)


@icon('QScrollBar')
def _():
    return r(2, 11, 28, 10, 5, 'url(#w)', stroke=DT) + r(9, 12.5, 13, 7, 3.5, 'url(#t)') + poly([(7, 16), (4.5, 13.8), (4.5, 18.2)], T) + poly([(25, 16), (27.5, 13.8), (27.5, 18.2)], T)


@icon('QSlider')
def _():
    return r(2, 14, 28, 4, 2, 'url(#w)', stroke=DT) + r(2, 14, 16, 4, 2, 'url(#t)') + circ(18, 16, 6, 'url(#n)', W, 1.6)


@icon('QKeySequenceEdit')
def _():
    return field() + r(5, 12, 10, 8, 2.5, 'url(#t)') + bar(7.5, 14.6, 5, 2, W) + bar(18, 14.8, 8, 2.4, T, 0.7)


# ---- display widgets
@icon('QLabel')
def _():
    return poly([(3, 16), (11, 6), (29, 6), (29, 26), (11, 26)], 'url(#n)') + circ(11, 16, 2.2, P) + bar(15, 11, 10, 2.2, P, 0.9) + bar(15, 17, 8, 2.2, P, 0.9)


@icon('QTextBrowser')
def _():
    return panel() + bar(7, 8, 16, 2, T, 0.85) + bar(7, 14, 18, 2, T, 0.7) + bar(7, 20, 10, 2.4, N, 1) + line(7, 23.5, 17, 23.5, N, 1.2)


@icon('QGraphicsView')
def _():
    return panel(3, 4, 26, 24, 'url(#p)') + circ(11, 13, 4.5, 'url(#n)') + r(16, 15, 9, 9, 2, 'url(#t)') + poly([(6, 25), (12, 17), (16.5, 25)], N, 0.9)


@icon('QCalendarWidget')
def _():
    return calendar(3, 5, 26, 23)


@icon('QLCDNumber')
def _():
    seg = lambda x, y, w, h, on=True: r(x, y, w, h, 1, N if on else '#16463C')
    out = r(2, 6, 28, 20, 3, 'url(#p)', stroke=N, sw=1)
    # "4" at x=6, "2" at x=18; segments 2.4 thick, 7 wide, 5 high
    out += seg(6, 9, 2.4, 6) + seg(6, 15, 7, 2.4) + seg(11, 9, 2.4, 14) + seg(11, 20, 2.4, 3)  # a four
    out += seg(18, 9, 8, 2.4) + seg(24, 9, 2.4, 7) + seg(18, 15, 8, 2.4) + seg(18, 15, 2.4, 8) + seg(18, 21, 8, 2.4)  # a two
    return out


@icon('QProgressBar')
def _():
    return r(2, 11, 28, 10, 5, 'url(#w)', stroke=DT) + r(3.5, 12.5, 17, 7, 3.5, 'url(#n)') + bar(22, 15, 4, 2, T, 0.6)


@icon('QOpenGLWidget')
def _():
    return poly([(16, 3), (28, 10), (28, 22), (16, 29), (4, 22), (4, 10)], 'url(#t)') + poly([(16, 3), (28, 10), (16, 16), (4, 10)], 'url(#n)') + poly([(16, 16), (28, 10), (28, 22), (16, 29)], DT, 0.85)


# ---- widgets of Nt's own modules
@icon('QSvgWidget')
def _():
    return panel() + path('M7 22 C9 8 14 8 16 16 C18 24 23 24 25 10', N, 2.2) + circ(7, 22, 2, T) + circ(25, 10, 2, T)


@icon('QChartView')
def _():
    return panel() + r(7, 17, 4, 8, 1, 'url(#t)') + r(13, 12, 4, 13, 1, 'url(#n)') + r(19, 8, 4, 17, 1, 'url(#t)') + path('M7 14 L13 10 L19 13 L25 6', DT, 1.4)


@icon('QVideoWidget')
def _():
    return r(3, 5, 26, 22, 4, 'url(#p)', stroke=N) + circ(16, 16, 7, 'url(#n)') + poly([(14, 12.5), (20, 16), (14, 19.5)], P)


@icon('QGeoMapWidget')
def _():
    return (r(3, 4, 26, 24, 3, 'url(#w)', stroke=DT) + path('M5 22 L12 17 L18 21 L27 12', ND, 2) + path('M10 28 L11 20', T, 1.4, 'none') +
            path('M20 9 a4.5 4.5 0 1 1 9 0 c0 4 -4.5 8 -4.5 8 c0 0 -4.5 -4 -4.5 -8z', DT, 0.8, 'url(#n)') + circ(24.5, 9, 1.6, P))


@icon('QWizard')
def _():
    return r(3, 4, 26, 24, 3, 'url(#w)', stroke=DT) + r(3, 4, 7, 24, 3, 'url(#t)') + bar(13, 9, 12, 2, T, 0.8) + bar(13, 14, 9, 2, T, 0.6) + r(14, 21, 6, 4, 2, 'url(#n)') + r(22, 21, 5, 4, 2, 'url(#t)')


@icon('QWizardPage')
def _():
    return r(3, 4, 26, 24, 3, 'url(#w)', stroke=DT) + r(3, 4, 26, 6, 3, 'url(#t)') + r(3, 7, 26, 3, 0, 'url(#t)') + bar(6, 6, 10, 2, W) + bar(7, 15, 16, 2, T, 0.7) + bar(7, 20, 11, 2, T, 0.5)


# ---- the actions of the tool bars that have no widget of their own: splitters, breaking and sizing layouts, and the
# four editing modes. The layouts themselves use the widget box's pictures, as in Qt's Designer.
def grip(cx, cy, vertical):
    dots = [(cx, cy + d) if vertical else (cx + d, cy) for d in (-4, 0, 4)]
    return ''.join(circ(x, y, 1.1, W) for x, y in dots)


@icon('ActionSplitterH')
def _():
    return (r(3, 4, 10, 24, 2) + shine(3, 4, 10) + r(19, 4, 10, 24, 2) + shine(19, 4, 10) +
            r(14.25, 6, 3.5, 20, 1.75, 'url(#n)') + grip(16, 16, True))


@icon('ActionSplitterV')
def _():
    return (r(4, 3, 24, 10, 2) + shine(4, 3, 24) + r(4, 19, 24, 10, 2) + shine(4, 19, 24) +
            r(6, 14.25, 20, 3.5, 1.75, 'url(#n)') + grip(16, 16, False))


@icon('ActionBreakLayout')
def _():
    cols = ''.join(r(x, 4, 6, 24, 2, op=0.45) for x in (3, 13, 23))
    return cols + path('M6 27 L26 5', P, 5.2) + path('M6 27 L26 5', N, 2.6)


@icon('ActionAdjustSize')
def _():
    dashed = (f'<rect x="3.5" y="3.5" width="25" height="25" rx="3" fill="none" stroke="{ND}" stroke-width="1.4" '
              'stroke-dasharray="3 2.2"/>')
    return (dashed + r(3, 3, 15, 13, 3, 'url(#t)') + shine(3, 3, 15) + path('M20 18 L27 25', N, 2.2) +
            poly([(27.8, 26.8), (27.8, 20.4), (21.4, 26.8)], N))


@icon('ActionEditWidgets')
def _():
    cursor = 'M13 9 L13 27 L17.4 22.6 L20.4 29 L23.4 27.6 L20.4 21.4 L26.4 21.4 Z'
    return (r(3, 3, 20, 14, 3, 'url(#t)') + shine(3, 3, 20) +
            f'<path d="{cursor}" fill="{W}" stroke="{P}" stroke-width="1.4" stroke-linejoin="round"/>')


@icon('ActionEditSignals')
def _():
    return (r(2, 4, 11, 9, 3, 'url(#t)') + shine(2, 4, 11) + r(19, 19, 11, 9, 3, 'url(#t)') + shine(19, 19, 11) +
            path('M13 8.5 C21 8.5 24 11 24.5 16.5', N, 2.2) + poly([(20.8, 15.4), (28.2, 15.4), (24.5, 19.6)], N) +
            circ(13, 8.5, 2.2, W, stroke=DT, sw=1))


@icon('ActionEditBuddies')
def _():
    return (r(2, 8, 10, 16, 3, 'url(#n)') + bar(4.5, 12, 5, 2, P, 0.8) + bar(4.5, 17, 5, 2, P, 0.6) +
            r(17, 6, 13, 20, 3, 'url(#w)', stroke=DT, sw=1.3) + line(20.5, 11, 20.5, 21, T, 1.6) +
            path('M12 16 H17', N, 2.6) + circ(12, 16, 2.2, W, stroke=DT, sw=0.8) + circ(17, 16, 2.2, W, stroke=DT, sw=0.8))


def digit(cx, cy, n):
    d = {1: f'M{cx - 0.9} {cy - 1.6} L{cx + 0.3} {cy - 2.6} L{cx + 0.3} {cy + 2.6}',
         2: f'M{cx - 1.6} {cy - 1.4} Q{cx - 1.2} {cy - 2.8} {cx} {cy - 2.8} Q{cx + 1.7} {cy - 2.8} {cx + 1.4} {cy - 0.8}'
            f' L{cx - 1.7} {cy + 2.6} L{cx + 1.8} {cy + 2.6}',
         3: f'M{cx - 1.6} {cy - 2.6} L{cx + 1.6} {cy - 2.6} L{cx - 0.2} {cy - 0.4} Q{cx + 1.9} {cy - 0.4} {cx + 1.7}'
            f' {cy + 1.2} Q{cx + 1.2} {cy + 2.9} {cx - 0.2} {cy + 2.8} Q{cx - 1.4} {cy + 2.7} {cx - 1.8} {cy + 1.9}'}[n]
    return path(d, W, 1.25)


@icon('ActionEditTabOrder')
def _():
    out = ''
    for i in range(3):
        y = 3 + 9.5 * i
        out += r(13, y, 17, 7, 2, 'url(#w)', stroke=DT, sw=1.1) + circ(6.5, y + 3.5, 4.2, 'url(#t)') + digit(6.5, y + 3.5, i + 1)
    return out


# ---- the file actions
def page(x=6, y=3, w=18, h=24, fold=6):
    d = f'M{x + 2} {y} H{x + w - fold} L{x + w} {y + fold} V{y + h - 2} Q{x + w} {y + h} {x + w - 2} {y + h} H{x + 2} Q{x} {y + h} {x} {y + h - 2} V{y + 2} Q{x} {y} {x + 2} {y} Z'
    corner = f'M{x + w - fold} {y} V{y + fold - 1.5} Q{x + w - fold} {y + fold} {x + w - fold + 1.5} {y + fold} H{x + w}'
    return (f'<path d="{d}" fill="url(#w)" stroke="{DT}" stroke-width="1.2" stroke-linejoin="round"/>' +
            f'<path d="{corner}" fill="{PALE}" stroke="{DT}" stroke-width="1.2" stroke-linejoin="round"/>')


def badge(cx, cy, rad=6.5):
    return circ(cx, cy, rad, 'url(#t)', stroke=W, sw=1.2) + path(f'M{cx - 3} {cy} H{cx + 3} M{cx} {cy - 3} V{cy + 3}', W, 2)


def disk(x=3, y=3, s=26):
    body = f'M{x + 3} {y} H{x + s - 5} L{x + s} {y + 5} V{y + s - 3} Q{x + s} {y + s} {x + s - 3} {y + s} H{x + 3} Q{x} {y + s} {x} {y + s - 3} V{y + 3} Q{x} {y} {x + 3} {y} Z'
    return (f'<path d="{body}" fill="url(#t)"/>' + shine(x, y, s - 5) +
            r(x + 6, y, s - 13, 8, 1.5, PALE) + r(x + s - 11, y + 1.5, 3, 5, 1, DT) +
            r(x + 4, y + 13, s - 8, s - 15, 2, 'url(#w)') + bar(x + 7, y + 17, s - 14, 1.6, T, 0.7) +
            bar(x + 7, y + 21, s - 17, 1.6, T, 0.5))


@icon('ActionNew')
def _():
    return page(5, 2, 19, 26) + bar(9, 11, 9, 1.8, T, 0.6) + bar(9, 15, 11, 1.8, T, 0.45) + badge(23, 23)


@icon('ActionOpen')
def _():
    back = 'M3 9 Q3 6 6 6 H12 L15 9 H25 Q28 9 28 12 V25 Q28 27 26 27 H5 Q3 27 3 25 Z'
    front = 'M8.5 14 H30 Q31.2 14 30.8 15.3 L27.6 25.8 Q27.2 27 26 27 H4.6 Q3.4 27 3.8 25.8 L6.8 15.3 Q7.2 14 8.5 14 Z'
    return (f'<path d="{back}" fill="url(#p)" stroke="{DT}" stroke-width="1"/>' + r(7, 10, 17, 6, 1.5, 'url(#w)') +
            f'<path d="{front}" fill="url(#t)"/>' + path('M9 16 H29', N, 1.4))


@icon('ActionSave')
def _():
    return disk()


@icon('ActionSaveAs')
def _():
    pencil = 'M18.5 29.5 L19.6 24.6 L28.2 16 L31.6 19.4 L23 28 Z'
    return disk(2, 2, 24) + f'<path d="{pencil}" fill="{N}" stroke="{P}" stroke-width="1.2" stroke-linejoin="round"/>'


# ---- actions of the program (tool bars and menus): the same look; pale bodies edged in deep teal read on dark and light
def thick(d, color='url(#w)', w=5, edge=DT):
    return path(d, edge, w + 2.4) + path(d, color, w)


CORAL, BRICK = '#E5736A', '#B83A2E'


def flip(body):
    return f'<g transform="translate(32,0) scale(-1,1)">{body}</g>'


def undo_body():
    # An arc over the top, counter-clockwise, ending in a head: the ribbon pale, the head neon.
    cx, cy, rad = 17.8, 17.5, 10.2
    t0, t1 = math.radians(40), math.radians(-198)
    p0 = (cx + rad * math.cos(t0), cy + rad * math.sin(t0))
    p1 = (cx + rad * math.cos(t1), cy + rad * math.sin(t1))
    d = f'M{p0[0]:.2f} {p0[1]:.2f} A{rad} {rad} 0 1 0 {p1[0]:.2f} {p1[1]:.2f}'
    # the head points along the motion at the end of the arc
    ux, uy = math.sin(t1), -math.cos(t1)
    nx, ny = -uy, ux
    tip = (p1[0] + ux * 8, p1[1] + uy * 6.5)
    b1 = (p1[0] + nx * 6.4, p1[1] + ny * 5.2)
    b2 = (p1[0] - nx * 6.4, p1[1] - ny * 5.2)
    head = poly([tip, b1, b2], 'url(#n)') + path(f'M{tip[0]:.2f} {tip[1]:.2f} L{b1[0]:.2f} {b1[1]:.2f} L{b2[0]:.2f} {b2[1]:.2f} Z', DT, 1.3)
    return thick(d, 'url(#w)', 4.2) + head


@icon('Action_Undo')
def _():
    return undo_body()


@icon('Action_Redo')
def _():
    return flip(undo_body())


@icon('Action_Cut')
def _():
    # The anatomy of a scissors pictogram: two straight blades that cross and run into the rim of their rings; the
    # blade from the left tip ends in the right ring. Outlines first, then the fills, so the joins have no seams.
    rl, rr, ry, rad = (9.0, 25.0, 24.6, 4.3)
    tips = [((8.0, 3.6), (rr, ry)), ((24.0, 3.6), (rl, ry))]

    def end(tip, c):
        dx, dy = tip[0] - c[0], tip[1] - c[1]
        n = math.hypot(dx, dy)
        return (c[0] + dx / n * rad, c[1] + dy / n * rad)
    blades = [(tip, end(tip, c)) for tip, c in tips]
    out = ''
    for cx in (rl, rr):
        out += circ(cx, ry, rad, 'none', DT, 3.4 + 2.4)
    for (x1, y1), (x2, y2) in blades:
        out += line(x1, y1, x2, y2, DT, 3.8 + 2.4)
    for cx in (rl, rr):
        out += circ(cx, ry, rad, 'none', N, 3.4)
    for (x1, y1), (x2, y2) in blades:
        out += line(x1, y1, x2, y2, '#EAF8F4', 3.8)
    out += line(blades[0][0][0] + 0.8, blades[0][0][1] + 1, 13.5, 11.4, W, 1.2, 0.9) + line(blades[1][0][0] - 0.8, blades[1][0][1] + 1, 18.5, 11.4, W, 1.2, 0.9)
    return out + circ(16, 14, 2.1, 'url(#t)', DT, 1.2) + circ(16, 14, 0.7, W)


@icon('Action_Copy')
def _():
    return (r(4, 3, 17, 21, 3, 'url(#t)', stroke=DT) + r(11, 8, 17, 21, 3, 'url(#w)', stroke=DT) + bar(14.5, 14, 10, 2, T, 0.85) + bar(14.5, 19, 10, 2, T, 0.7) + bar(14.5, 24, 6, 2, T, 0.55))


@icon('Action_Paste')
def _():
    return (r(4, 5, 24, 24, 3.5, 'url(#t)', stroke=DT) + r(10, 2, 12, 7, 2.5, 'url(#n)', stroke=DT) + r(8, 11, 16, 16, 2.5, 'url(#w)', stroke=DT) +
            bar(11, 16, 10, 2, T, 0.85) + bar(11, 21, 7, 2, T, 0.65))


@icon('Action_Delete')
def _():
    return r(7, 8, 18, 21, 3, f'url(#c)', stroke=BRICK) + r(5, 4.5, 22, 4, 2, 'url(#c)', stroke=BRICK) + r(12, 2, 8, 4, 2, 'url(#c)', stroke=BRICK) + line(12, 13, 12, 24, W, 2) + line(16, 13, 16, 24, W, 2) + line(20, 13, 20, 24, W, 2)


@icon('Action_New')
def _():
    return (poly([(6, 3), (20, 3), (26, 9), (26, 29), (6, 29)], 'url(#w)') + path('M6 3 H20 L26 9 V29 H6 Z', DT, 1.4) + poly([(20, 3), (26, 9), (20, 9)], 'url(#n)') +
            bar(10, 15, 12, 2, T, 0.75) + bar(10, 20, 8, 2, T, 0.55) + circ(23.5, 24.5, 6, 'url(#n)', P, 1.2) + line(23.5, 21.5, 23.5, 27.5, P, 2) + line(20.5, 24.5, 26.5, 24.5, P, 2))


@icon('Action_Open')
def _():
    return (r(2, 6, 28, 21, 3, 'url(#t)', stroke=DT) + poly([(2, 12), (6, 7), (14, 7), (17, 10), (30, 10), (30, 12)], 'url(#n)') +
            poly([(5, 14), (31, 14), (27, 28), (1, 28)], 'url(#n)', 1) + path('M5 14 H31 L27 28 H1 Z', DT, 1.2))


@icon('Action_Save')
def _():
    return (poly([(4, 3), (24, 3), (29, 8), (29, 29), (4, 29)], 'url(#t)') + path('M4 3 H24 L29 8 V29 H4 Z', DT, 1.4) + r(9, 3, 13, 8, 1.5, 'url(#w)') + r(18, 4.5, 2.6, 5, 1, P) +
            r(8, 17, 16, 12, 2, 'url(#w)') + bar(11, 21, 10, 2, T, 0.8) + bar(11, 25, 7, 2, T, 0.6))


@icon('Action_Preview')
def _():
    return circ(16, 16, 13, 'url(#n)', DT, 1.4) + poly([(12.5, 9.5), (23, 16), (12.5, 22.5)], W)


# ---- layout, arrange and mode actions: the same pictures as the widget box where the thing is the same
ICONS['Action_LayoutH'] = ICONS['QHBoxLayout']
ICONS['Action_LayoutV'] = ICONS['QVBoxLayout']
ICONS['Action_LayoutGrid'] = ICONS['QGridLayout']
ICONS['Action_LayoutForm'] = ICONS['QFormLayout']


def grip(cx, cy, vertical):
    out = ''
    for k in (-4, 0, 4):
        out += circ(cx + (0 if vertical else k), cy + (k if vertical else 0), 1.3, 'url(#n)')
    return out


@icon('Action_SplitterH')
def _():
    return r(3, 5, 11, 22, 3, 'url(#t)') + r(18, 5, 11, 22, 3, 'url(#t)') + r(14, 5, 4, 22, 1.5, 'url(#p)') + grip(16, 16, True)


@icon('Action_SplitterV')
def _():
    return r(5, 3, 22, 11, 3, 'url(#t)') + r(5, 18, 22, 11, 3, 'url(#t)') + r(5, 14, 22, 4, 1.5, 'url(#p)') + grip(16, 16, False)


@icon('Action_BreakLayout')
def _():
    return (r(3, 4, 6, 24, 2) + r(12, 4, 6, 24, 2) + r(21.5, 8, 6, 22, 2, 'url(#n)') + path('M2 20 L9 14 L14 19 L21 12 L30 18', W, 1.8, 'none') +
            path('M2 20 L9 14 L14 19 L21 12 L30 18', DT, 0.8, 'none'))


@icon('Action_AdjustSize')
def _():
    out = r(10, 10, 12, 12, 3, 'url(#t)')
    out += poly([(16, 1.5), (21, 7), (11, 7)], 'url(#n)') + poly([(16, 30.5), (21, 25), (11, 25)], 'url(#n)')
    out += poly([(1.5, 16), (7, 11), (7, 21)], 'url(#n)') + poly([(30.5, 16), (25, 11), (25, 21)], 'url(#n)')
    return out


@icon('Action_Raise')
def _():
    return r(3, 12, 17, 17, 3, 'url(#t)', stroke=DT) + r(11, 4, 17, 17, 3, 'url(#n)', stroke=DT) + poly([(19.5, 8), (24.5, 14), (14.5, 14)], W)


@icon('Action_Lower')
def _():
    return r(11, 4, 17, 17, 3, 'url(#n)', stroke=DT) + r(3, 12, 17, 17, 3, 'url(#t)', stroke=DT) + poly([(11.5, 25.5), (6.5, 19.5), (16.5, 19.5)], W)


@icon('Action_ModeWidgets')
def _():
    return (r(3, 4, 22, 20, 3, 'url(#w)', stroke=DT) + r(3, 4, 22, 6, 3, 'url(#t)') + bar(7, 14, 12, 2, T, 0.8) + bar(7, 19, 8, 2, T, 0.6) +
            poly([(16, 15), (16, 30), (20, 26), (23.5, 31.5), (26, 30), (22.5, 24.5), (28, 24)], 'url(#n)') + path('M16 15 V30 L20 26 L23.5 31.5 L26 30 L22.5 24.5 L28 24 Z', DT, 1.1))


@icon('Action_ModeSignals')
def _():
    return (r(2, 4, 11, 9, 3, 'url(#t)', stroke=DT) + r(19, 19, 11, 9, 3, 'url(#t)', stroke=DT) + path('M13 8.5 C22 8.5 10 23.5 19 23.5', N, 2.6) +
            poly([(19, 23.5), (13.6, 19.8), (13.6, 27.2)], 'url(#n)') + path('M19 23.5 L13.6 19.8 L13.6 27.2 Z', DT, 0.8))


@icon('Action_ModeBuddies')
def _():
    return (r(2, 5, 11, 9, 3, 'url(#t)', stroke=DT) + bar(4.5, 8.5, 6, 2) + r(15, 18, 15, 9, 3, 'url(#w)', stroke=DT) + bar(18, 21.5, 9, 2, T, 0.8) +
            circ(13, 16, 3.2, 'none', N, 2.2) + circ(17.5, 11.6, 3.2, 'none', N, 2.2) + line(8, 14, 12, 16, N, 2) )


@icon('Action_ModeTabOrder')
def _():
    return (r(2, 5, 12, 12, 3, 'url(#t)', stroke=DT) + path('M5.5 9 L8 7.2 V14', W, 1.9) + r(18, 15, 12, 12, 3, 'url(#t)', stroke=DT) +
            path('M21.5 18.8 a2.4 2.4 0 1 1 3.7 2 L21.4 24.6 H26.6', W, 1.9) + path('M14.5 11 C18.5 11 14 21 17.5 21', N, 2.2) + poly([(19, 21), (15.6, 18.2), (15.6, 23.8)], 'url(#n)'))


@icon('Action_Close')
def _():
    return circ(16, 16, 13, 'url(#c)', BRICK, 1.2) + path('M10.5 10.5 L21.5 21.5 M21.5 10.5 L10.5 21.5', W, 3)


@icon('Status_NoLayout')
def _():
    # A coral no-entry sign, nothing around it: the container has no layout.
    return circ(16, 16, 13.5, 'url(#c)', BRICK, 1.4) + path('M9 16 H23', W, 3.6)


@icon('Action_Plus')
def _():
    # A teal plus with a neon highlight: add a row.
    return (r(12, 3, 8, 26, 3, 'url(#t)', stroke=DT, sw=1.2) + r(3, 12, 26, 8, 3, 'url(#t)', stroke=DT, sw=1.2) +
            r(12.6, 3.6, 6.8, 25, 2.4, 'url(#t)') + r(3.6, 12.6, 25, 6.8, 2.4, 'url(#t)') + bar(14, 5, 1.6, 8, W, 0.45))


@icon('Action_Minus')
def _():
    # A coral minus: remove a row.
    return r(3, 12, 26, 8, 3, 'url(#c)', stroke=BRICK, sw=1.2) + bar(6, 14, 14, 1.6, W, 0.5)


@icon('Action_Edit')
def _():
    # A pencil on a slant, with a line under its tip.
    return (poly([(6, 26), (7.5, 19), (21, 5.5), (26.5, 11), (13, 24.5)], 'url(#w)') + path('M6 26 L7.5 19 L21 5.5 L26.5 11 L13 24.5 Z', DT, 1.4) +
            poly([(21, 5.5), (24, 2.5), (29.5, 8), (26.5, 11)], 'url(#n)') + path('M21 5.5 L24 2.5 L29.5 8 L26.5 11 Z', DT, 1.2) +
            poly([(6, 26), (7.5, 19), (13, 24.5)], 'url(#t)') + line(15, 28.5, 28, 28.5, N, 2))


@icon('Action_AddTo')
def _():
    # An arrow dropping into a tray.
    return (path('M5 19 V27 H27 V19', 'url(#t)', 3.4) + path('M5 19 V27 H27 V19', DT, 0.9) +
            poly([(16, 22), (8.5, 12.5), (13.2, 12.5), (13.2, 3), (18.8, 3), (18.8, 12.5), (23.5, 12.5)], 'url(#n)') +
            path('M16 22 L8.5 12.5 H13.2 V3 H18.8 V12.5 H23.5 Z', DT, 1.1))


def svg(name):
    body = ICONS[name]()
    return f'<svg xmlns="http://www.w3.org/2000/svg" width="32" height="32" viewBox="0 0 32 32">{DEFS}{body}</svg>\n'


if __name__ == '__main__':
    for n in ICONS:
        open(f'{n}.svg', 'w').write(svg(n))
    if '--sheet' in sys.argv:
        cols = 8
        names = list(ICONS)
        rows = (len(names) + cols - 1) // cols
        cell = 120
        out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{cols * cell}" height="{rows * cell}" viewBox="0 0 {cols * cell} {rows * cell}"><rect width="100%" height="100%" fill="{P}"/>' + DEFS]
        for i, n in enumerate(names):
            x, y = (i % cols) * cell, (i // cols) * cell
            out.append(f'<g transform="translate({x + 20},{y + 8}) scale(2.5)">{ICONS[n]()}</g>')
            out.append(f'<text x="{x + cell / 2}" y="{y + 108}" font-size="11" text-anchor="middle" fill="{M}" font-family="Titillium Web, Ubuntu, sans-serif">{n}</text>')
        out.append('</svg>')
        open('/tmp/designer-icons-sheet.svg', 'w').write(''.join(out))
