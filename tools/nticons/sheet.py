# MIT License - see LICENSE
"""Contact sheets of icons as SVG, for the documentation."""
from html import escape


def sheet_svg(entries, size, cols=6, cell_w=104, cell_h=88, icon=48):
    """A contact sheet as one SVG: entries are (label, path data, grid size). It follows a dark color scheme."""
    rows = (len(entries) + cols - 1) // cols
    out = ['<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" viewBox="0 0 %d %d" role="img">'
           % (cols * cell_w, rows * cell_h, cols * cell_w, rows * cell_h),
           '<style>.i{fill:#2e3436}.t{fill:#5e5c64;font:10px sans-serif}.c{fill:none;stroke:#e1e1e3}'
           '@media (prefers-color-scheme:dark){.i{fill:#eeeeec}.t{fill:#a0a0a8}.c{stroke:#3a3a40}}</style>']
    for i, (label, d, grid) in enumerate(entries):
        x, y = (i % cols) * cell_w, (i // cols) * cell_h
        k = icon / grid
        out.append('<rect class="c" x="%g" y="%g" width="%d" height="%d" rx="6"/>' % (x + (cell_w - icon) / 2 - 4, y + 4, icon + 8, icon + 8))
        out.append('<path class="i" transform="translate(%g %g) scale(%g)" d="%s"/>' % (x + (cell_w - icon) / 2, y + 8, k, d))
        size = min(10, 10 * (cell_w - 4) / max(len(label) * 5.6, 1))  # a long name is set smaller, not cut
        out.append('<text class="t" style="font-size:%gpx" x="%g" y="%g" text-anchor="middle">%s</text>'
                   % (round(size, 1), x + cell_w / 2, y + icon + 28, escape(label)))
    out.append('</svg>')
    return "\n".join(out) + "\n"
