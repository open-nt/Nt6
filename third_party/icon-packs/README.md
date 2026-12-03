# Icon packs

Icon fonts of other projects, as published, each under its own license. They are **not** part of what is MIT licensed in
this repository. Every folder has the `LICENSE` of its project.

| Folder | Project | Version | License | Packs (ids) |
|---|---|---|---|---|
| `lucide` | [Lucide](https://lucide.dev) | 1.86.0 | ISC | `lucide` |
| `material-design-icons` | [Material Design Icons](https://pictogrammers.com/library/mdi/) (Pictogrammers) | 7.4.47 | Apache-2.0 (see `LICENSE`: some icons keep their own licenses) | `material-design` |
| `phosphor` | [Phosphor Icons](https://phosphoricons.com) | 2.1.2 | MIT | `phosphor`, `phosphor-bold`, `phosphor-light`, `phosphor-thin`, `phosphor-fill` |
| `tabler` | [Tabler Icons](https://tabler.io/icons) | 3.55.0 | MIT | `tabler`, `tabler-filled` |
| `codicons` | [Codicons](https://github.com/microsoft/vscode-codicons) (Microsoft) | 0.0.46-24 | CC-BY-4.0 (the icons), MIT (`LICENSE-CODE`) | `codicons` |
| `eva-icons` | [Eva Icons](https://akveo.github.io/eva-icons/) (Akveo) | 1.1.3 | MIT | `eva-icons` (fill and outline in one font) |
| `simple-line-icons` | [Simple Line Icons](https://simplelineicons.github.io) | 2.5.5 | MIT | `simple-line-icons` |
| `bootstrap-icons` | [Bootstrap Icons](https://icons.getbootstrap.com) | 1.13.2 | MIT | `bootstrap-icons` |

- Source: the npm packages `lucide-static`, `@mdi/font`, `@phosphor-icons/web`, `@tabler/icons-webfont`,
  `@vscode/codicons`, `eva-icons`, `simple-line-icons` and `bootstrap-icons`, fetched with `npm pack` on 2026-12-03.
- Files: the TrueType font of each pack and the `LICENSE` file(s), byte for byte, the font renamed to `<id>.ttf`. The
  Phosphor duotone and the Tabler 200 and 300 weights are not included.
- Changes: the font of Bootstrap Icons is published as WOFF only; `tools/nticons/packs.py` unwraps it to TrueType
  (the same tables, no change to the glyphs). The npm package of Eva Icons has no license file, so `eva-icons/LICENSE`
  is the `LICENSE.txt` of its repository (<https://github.com/akveo/eva-icons>, MIT). `<id>.json` holds the names and code points of a pack (name -> hex), read by `tools/nticons/packs.py` from
  the CSS or JSON that the package ships; `packs.json` lists the packs. They have no drawings.

The fonts are the data of **Nt Icon Packs** (`Nt::IconPacks`, class `QIconPacks`), an optional library of its own. No
other part of Nt uses or links to it. Its C++ code is MIT licensed like the rest of Nt. Configure with
`-DNT_BUILD_ICON_PACKS=OFF` to leave it out, or `-DNT_ICON_PACKS="lucide;phosphor"` to compile in only some of the
packs (folder names: the packs of one project go together; by default all of them). It is installed as the CMake component
`IconPacks`, and packaged on its own as `nt6-icon-packs`.

A program that ships a pack follows its license: the ISC and MIT licenses ask for the copyright notice and the license
text to be kept, Apache-2.0 (section 4) asks for a copy of the license and the attribution, and CC-BY-4.0 asks for
attribution to the authors of the icons (Microsoft, for Codicons). "Lucide", "Phosphor", "Tabler", "Pictogrammers",
"Material Design Icons" and "Codicons" are names of their projects, used here to say where the fonts come from. Nt is
not affiliated with or endorsed by any of them.

## Not included

- **Remix Icon**: its license (v1.0, 2026) forbids distributing the icons as a standalone icon library or font, which
  this package would be.
- **Boxicons**: the fonts are SIL OFL 1.1 and the icons CC-BY-4.0, but the package carries only the MIT text of its
  code, so the license text that the OFL asks to travel with the font is missing.
- **Typicons** (CC-BY-SA, copyleft), **Line Awesome** and **Themify** (license unclear), and the sets that publish no
  font (Feather, Heroicons, Ionicons, Octicons, Fluent).

## Updating

`npm pack <package>`, unpack each into a folder of its own, and run `tools/nticons/packs.py <folder>`; then record the
versions above. The build picks up every pack that `packs.json` lists.
