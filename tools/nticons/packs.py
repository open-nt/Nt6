#!/usr/bin/env python3
# MIT License - see LICENSE
"""Imports the icon fonts of third_party/icon-packs from their npm packages.

Usage: tools/nticons/packs.py <directory with the unpacked npm packages: x-<name>-<version>/package/...>

For each pack it copies the TrueType font and the license files unchanged, reads the names and code points from the CSS
(or JSON) that the package ships, and writes <source>/<id>.json (name -> hex code point) and packs.json. The npm packages
are fetched with `npm pack <name>` and unpacked into a directory each.
"""
import glob
import json
import os
import re
import shutil
import sys

DEST = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "third_party", "icon-packs")

# source dir name -> (npm package folder prefix, title, license, url, license files)
SOURCES = {
    "lucide": ("x-lucide-static", "Lucide", "ISC", "https://lucide.dev", ["LICENSE"]),
    "material-design-icons": ("x-mdi-font", "Material Design Icons", "Apache-2.0", "https://pictogrammers.com/library/mdi/", ["LICENSE"]),
    "phosphor": ("x-phosphor-icons-web", "Phosphor Icons", "MIT", "https://phosphoricons.com", ["LICENSE"]),
    "tabler": ("x-tabler-icons-webfont", "Tabler Icons", "MIT", "https://tabler.io/icons", ["LICENSE"]),
    "codicons": ("x-vscode-codicons", "Codicons", "CC-BY-4.0 (icons), MIT (code)", "https://github.com/microsoft/vscode-codicons", ["LICENSE", "LICENSE-CODE"]),
    "eva-icons": ("y-eva-icons", "Eva Icons", "MIT", "https://akveo.github.io/eva-icons/", ["LICENSE.txt"]),
    "simple-line-icons": ("y-simple-line-icons", "Simple Line Icons", "MIT", "https://simplelineicons.github.io", ["LICENSE.md"]),
    "bootstrap-icons": ("x-bootstrap-icons", "Bootstrap Icons", "MIT", "https://icons.getbootstrap.com", ["LICENSE"]),
}

# id, source, title, font (relative to the package), css (relative; None to use a JSON of name -> decimal), regex of the
# class of an icon in the CSS (group 1 the name, group 2 the code point)
PACKS = [
    ("lucide", "lucide", "Lucide", "font/lucide.ttf", "font/codepoints.json", None),
    ("material-design", "material-design-icons", "Material Design Icons", "fonts/materialdesignicons-webfont.ttf",
     "css/materialdesignicons.css", r'\.mdi-([a-z0-9-]+)::before\s*\{\s*content:\s*"\\([0-9A-Fa-f]+)"'),
    ("phosphor", "phosphor", "Phosphor", "src/regular/Phosphor.ttf", "src/regular/style.css",
     r'\.ph\.ph-([a-z0-9-]+):before\s*\{\s*content:\s*"\\([0-9A-Fa-f]+)"'),
    ("phosphor-bold", "phosphor", "Phosphor Bold", "src/bold/Phosphor-Bold.ttf", "src/bold/style.css",
     r'\.ph-bold\.ph-([a-z0-9-]+):before\s*\{\s*content:\s*"\\([0-9A-Fa-f]+)"'),
    ("phosphor-light", "phosphor", "Phosphor Light", "src/light/Phosphor-Light.ttf", "src/light/style.css",
     r'\.ph-light\.ph-([a-z0-9-]+):before\s*\{\s*content:\s*"\\([0-9A-Fa-f]+)"'),
    ("phosphor-thin", "phosphor", "Phosphor Thin", "src/thin/Phosphor-Thin.ttf", "src/thin/style.css",
     r'\.ph-thin\.ph-([a-z0-9-]+):before\s*\{\s*content:\s*"\\([0-9A-Fa-f]+)"'),
    ("phosphor-fill", "phosphor", "Phosphor Fill", "src/fill/Phosphor-Fill.ttf", "src/fill/style.css",
     r'\.ph-fill\.ph-([a-z0-9-]+):before\s*\{\s*content:\s*"\\([0-9A-Fa-f]+)"'),
    ("tabler", "tabler", "Tabler", "dist/fonts/tabler-icons.ttf", "dist/tabler-icons.css",
     r'\.ti-([a-z0-9-]+):before\s*\{\s*content:\s*"\\([0-9A-Fa-f]+)"'),
    ("tabler-filled", "tabler", "Tabler Filled", "dist/fonts/tabler-icons-filled.ttf", "dist/tabler-icons-filled.css",
     r'\.ti-([a-z0-9-]+):before\s*\{\s*content:\s*"\\([0-9A-Fa-f]+)"'),
    ("codicons", "codicons", "Codicons", "dist/codicon.ttf", "dist/codicon.css",
     r'\.codicon-([a-z0-9-]+):before\s*\{\s*content:\s*"\\([0-9A-Fa-f]+)"'),
    ("eva-icons", "eva-icons", "Eva Icons", "style/fonts/Eva-Icons.ttf", "style/eva-icons.css",
     r'\.eva-([a-z0-9-]+)::before\s*\{\s*content:\s*"\\([0-9A-Fa-f]+)"'),
    ("simple-line-icons", "simple-line-icons", "Simple Line Icons", "fonts/Simple-Line-Icons.ttf", "css/simple-line-icons.css",
     r'\.icon-([a-z0-9-]+):before\s*\{\s*content:\s*"\\([0-9A-Fa-f]+)"'),
    ("bootstrap-icons", "bootstrap-icons", "Bootstrap Icons", "font/fonts/bootstrap-icons.woff", "font/bootstrap-icons.json", None),
]


def main():
    src = os.path.abspath(sys.argv[1])
    info = {}
    for pid, source, title, font, css, rx in PACKS:
        prefix, stitle, lic, url, licenses = SOURCES[source]
        package = glob.glob(os.path.join(src, prefix + "-*", "package"))[0]
        version = re.sub(r"^" + re.escape(prefix) + "-", "", os.path.basename(os.path.dirname(package)))
        out = os.path.join(DEST, source)
        os.makedirs(out, exist_ok=True)
        if font.endswith(".woff"):
            from fontTools.ttLib import TTFont  # the same tables, unwrapped from WOFF
            f = TTFont(os.path.join(package, font))
            f.flavor = None
            f.save(os.path.join(out, pid + ".ttf"))
        else:
            shutil.copyfile(os.path.join(package, font), os.path.join(out, pid + ".ttf"))
        for l in licenses:
            shutil.copyfile(os.path.join(package, l), os.path.join(out, "LICENSE" if l.startswith("LICENSE.") else l))
        names = {}
        if rx is None:
            for k, v in json.load(open(os.path.join(package, css))).items():
                names[k] = "%x" % v
        elif rx == "BOXICONS":
            # bx- regular, bxs- solid and bxl- logos, in one font: the names keep the kind as a prefix
            kinds = {"bx": "", "bxs": "solid-", "bxl": "logo-"}
            for m in re.finditer(r'\.(bx|bxs|bxl)-([a-z0-9-]+):before\s*\{\s*content:\s*"\\([0-9A-Fa-f]+)"', open(os.path.join(package, css)).read()):
                names.setdefault(kinds[m.group(1)] + m.group(2), m.group(3).lower())
        else:
            for m in re.finditer(rx, open(os.path.join(package, css)).read()):
                names.setdefault(m.group(1), m.group(2).lower())
        json.dump(dict(sorted(names.items())), open(os.path.join(out, pid + ".json"), "w"), separators=(",", ":"))
        info[pid] = {"title": title, "source": source, "license": lic, "version": version, "url": url,
                     "font": "%s/%s.ttf" % (source, pid), "names": "%s/%s.json" % (source, pid), "count": len(names)}
        print(pid, version, len(names))
    json.dump(info, open(os.path.join(DEST, "packs.json"), "w"), indent=1)
    open(os.path.join(DEST, "packs.json"), "a").write("\n")


main()
