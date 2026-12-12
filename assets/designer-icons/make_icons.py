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
