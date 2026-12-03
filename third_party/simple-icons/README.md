# Simple Icons

The icons in `icons/` are **Simple Icons**: logos of social networks, operating systems, Linux distributions,
desktops and a few programs, as single-path SVG files. The SVG files are dedicated to the public domain under
**CC0 1.0 Universal** (the text is in [LICENSE](LICENSE)). The **logos themselves are trademarks** of their owners:
read [DISCLAIMER.md](DISCLAIMER.md), which Simple Icons asks every user to do, before shipping one in a product.

- Source: <https://github.com/simple-icons/simple-icons>
- Commit: `94f1d4f0b5290f62551268b1283b5a120c135763` (version 16.39.0)
- Files: `icons/<slug>.svg`, and `brands.json`, which holds the title and brand color (`hex`) of each icon taken from
  `data/simple-icons.json`.
- Changes: none. The files are exactly as published.

A selection of 134 icons is included, not the whole set. Simple Icons removes a logo when its owner asks, so some
well known brands are not in it (Windows, LinkedIn, Slack, Tux under its own name: `linux` is the penguin).

## The package

These icons are the data of **Nt Brand Icons** (`Nt::BrandIcons`), an optional library of its own. No other part of
Nt uses or links to it. Its C++ code is MIT licensed like the rest of Nt; the icons stay public domain, and the logos
stay the trademarks of their owners. Configure with `-DNT_BUILD_BRAND_ICONS=OFF` to leave it out. It is packaged on
its own as `nt6-brand-icons`. The font `NtBrands.ttf` is made from these files by `tools/nticons/brands.py`.

Nt is not affiliated with or endorsed by any of the brands. A logo says where something comes from or what it works
with; it must not suggest that Nt or your program is endorsed by its owner.

## Adding or updating icons

Take the files, unchanged, from a commit of the upstream repository, put them in `icons/`, add the entry to
`brands.json` and record the commit above. Run `tools/nticons/brands.py` to rebuild the font; names keep their code
points.
