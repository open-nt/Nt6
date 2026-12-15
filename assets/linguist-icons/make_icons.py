#!/usr/bin/env python3
# MIT License - see LICENSE
#
# Draws the tool bar icons of Nt Linguist in the style of Nt Designer's (assets/designer-icons/make_icons.py, whose
# helpers and palette it uses): teal bodies lit from the upper left, neon highlights, white marks. One 32x32 SVG for
# each action, named after its object name without "action" (Open.svg for actionOpen). Run it in this directory; with
# --sheet it also writes a preview sheet to /tmp/linguist-icons-sheet.svg.
import importlib.util
import os
import sys

_here = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location('designer_icons', os.path.join(_here, '..', 'designer-icons', 'make_icons.py'))
d = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(d)

P, DT, T, N, W, M = d.P, d.DT, d.T, d.N, d.W, d.M
r, bar, circ, poly, line, path = d.r, d.bar, d.circ, d.poly, d.line, d.path

ICONS = {}


def icon(name):
    def deco(fn):
        ICONS[name] = fn
        return fn
    return deco


# ---- the same pictures as Nt Designer's
for ours, theirs in (('Open', 'Action_Open'), ('Undo', 'Action_Undo'), ('Redo', 'Action_Redo'), ('Cut', 'Action_Cut'),
                     ('Copy', 'Action_Copy'), ('Paste', 'Action_Paste')):
    ICONS[ours] = d.ICONS[theirs]


def save_body():
    return d.ICONS['Action_Save']()


@icon('Save')
def _():
    return save_body()


@icon('SaveAll')
def _():
    # Two disks, one behind the other.
    return (f'<g transform="translate(6,0) scale(0.8)" opacity="0.85">{save_body()}</g>'
            f'<g transform="translate(0,6.5) scale(0.8)">{save_body()}</g>')


@icon('Print')
def _():
    return (r(8, 3, 16, 10, 1.5, 'url(#w)', stroke=DT) + r(3, 11, 26, 13, 3, 'url(#t)', stroke=DT) + circ(25, 15.5, 1.4, N) +
            r(8, 19, 16, 11, 1.5, 'url(#w)', stroke=DT) + bar(11, 23, 10, 2, T, 0.8) + bar(11, 26.5, 7, 2, T, 0.6))


def book():
    return (r(6, 3, 21, 26, 3, 'url(#t)', stroke=DT) + r(9, 24, 18, 5, 1.5, 'url(#w)', stroke=DT) + r(6, 3, 4, 26, 2, 'url(#p)') +
            bar(13, 9, 10, 2) + bar(13, 13.5, 7, 2, W, 0.8) + poly([(19, 3), (24, 3), (24, 11), (21.5, 9), (19, 11)], 'url(#n)'))


@icon('OpenPhraseBook')
def _():
    return book()


@icon('PhraseMatches')
def _():
    # The phrase book with a tick: the translation uses its phrases.
    return (book() + circ(23.5, 23.5, 7, 'url(#n)', DT, 1.2) + path('M20 23.8 L22.6 26.4 L27.2 21', P, 2.2))


@icon('Find')
def _():
    return (line(19.5, 19.5, 28, 28, DT, 6.4) + line(19.5, 19.5, 28, 28, 'url(#t)', 4) + circ(13, 13, 9.5, 'url(#w)', DT, 1.3) +
            circ(13, 13, 7.2, 'none', N, 2.4) + path('M9 11 A4.5 4.5 0 0 1 13 8.2', W, 1.6))


# ---- moving through the messages: plain arrows for every message, neon ones with a trail for the unfinished ones
ARROW = [(16, 2.5), (28.5, 15), (21, 15), (21, 29.5), (11, 29.5), (11, 15), (3.5, 15)]


def arrow(angle, fill, trail=False):
    pts = ' '.join(f'{a},{b}' for a, b in ARROW)
    body = f'<polygon points="{pts}" fill="{fill}" stroke="{DT}" stroke-width="1.3" stroke-linejoin="round"/>'
    if trail:
        body += ''.join(circ(16, y, 1.5, P) for y in (18.5, 22.5, 26.5))
    else:
        body += bar(14.6, 17, 2.8, 10, W, 0.55)
    return f'<g transform="rotate({angle} 16 16)">{body}</g>'


@icon('Prev')
def _():
    return arrow(0, 'url(#t)')


@icon('Next')
def _():
    return arrow(180, 'url(#t)')


@icon('PrevUnfinished')
def _():
    return arrow(-90, 'url(#n)', True)


@icon('NextUnfinished')
def _():
    return arrow(90, 'url(#n)', True)


@icon('Done')
def _():
    return circ(16, 16, 13, 'url(#n)', DT, 1.4) + path('M9.5 16.5 L14 21 L23 11.5', P, 3.4)


@icon('DoneAndNext')
def _():
    return (circ(16, 16, 13, 'url(#n)', DT, 1.4) + path('M6.8 16.8 L10.8 20.8 L18.5 12', P, 2.8) +
            path('M14.5 19.5 L15.8 20.8 L25.2 12', P, 2.8))


# ---- the validations
@icon('Accelerators')
def _():
    out = r(2, 7, 28, 19, 3.5, 'url(#t)', stroke=DT)
    for row, (y, n, x0) in enumerate(((10.5, 6, 5), (14.5, 6, 6.5), (18.5, 5, 8))):
        for k in range(n):
            out += r(x0 + k * 3.8, y, 2.6, 2.6, 0.7, W, op=0.95 if row else 0.8)
    return out + bar(10, 22.3, 12, 2.2, 'url(#n)', 1)


@icon('SurroundingWhitespace')
def _():
    # Lines of text with the spaces around them shown as neon dots.
    out = r(3, 4, 26, 24, 3, 'url(#w)', stroke=DT)
    for y, w in ((9, 14), (14.5, 10), (20, 14)):
        x = 16 - w / 2
        out += bar(x, y, w, 2.4, T, 0.85) + circ(x - 3, y + 1.2, 1.4, N) + circ(x + w + 3, y + 1.2, 1.4, N)
    return out


@icon('EndingPunctuation')
def _():
    # A page whose last line ends in a full stop.
    return (d.poly([(6, 3), (20, 3), (26, 9), (26, 29), (6, 29)], 'url(#w)') + path('M6 3 H20 L26 9 V29 H6 Z', DT, 1.4) +
            poly([(20, 3), (26, 9), (20, 9)], 'url(#n)') + bar(10, 14, 12, 2, T, 0.8) + bar(10, 19, 12, 2, T, 0.7) +
            bar(10, 24, 7, 2, T, 0.6) + circ(21, 24.8, 2.6, 'url(#t)', DT, 1))


@icon('PlaceMarkerMatches')
def _():
    return (r(3, 3, 26, 26, 5, 'url(#t)', stroke=DT) + circ(11, 11, 3.4, 'none', W, 2.4) + circ(21, 21, 3.4, 'none', W, 2.4) +
            line(22, 8.5, 10, 23.5, 'url(#n)', 2.8))


@icon('WhatsThis')
def _():
    return (circ(16, 16, 13, 'url(#n)', DT, 1.4) + path('M11.8 12.2 A4.3 4.3 0 1 1 17.6 16.2 C16.4 16.8 16 17.6 16 19', P, 3) +
            circ(16, 23.4, 1.9, P))


def svg(name):
    return f'<svg xmlns="http://www.w3.org/2000/svg" width="32" height="32" viewBox="0 0 32 32">{d.DEFS}{ICONS[name]()}</svg>\n'


if __name__ == '__main__':
    for n in ICONS:
        with open(os.path.join(_here, f'{n}.svg'), 'w') as f:
            f.write(svg(n))
    if '--sheet' in sys.argv:
        cols, cell = 6, 120
        names = list(ICONS)
        rows = (len(names) + cols - 1) // cols
        out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{cols * cell}" height="{rows * cell}"><rect width="100%" height="100%" fill="{P}"/>' + d.DEFS]
        for i, n in enumerate(names):
            x, y = (i % cols) * cell, (i // cols) * cell
            out.append(f'<g transform="translate({x + 20},{y + 8}) scale(2.5)">{ICONS[n]()}</g>')
            out.append(f'<text x="{x + cell / 2}" y="{y + 108}" font-size="11" text-anchor="middle" fill="{M}" font-family="sans-serif">{n}</text>')
        out.append('</svg>')
        with open('/tmp/linguist-icons-sheet.svg', 'w') as f:
            f.write(''.join(out))
