# Font Awesome Free

The fonts in `fonts/` are **Font Awesome Free** 7.3.1 by Fonticons, Inc.: the Solid, Regular and Brands fonts. They
are **not** part of what is MIT licensed in this repository. The fonts are under the **SIL Open Font License 1.1**
and the icons they hold under **Creative Commons Attribution 4.0** (CC BY 4.0), as [LICENSE](LICENSE) says in full.
The license of Font Awesome Free asks for attribution; a program that ships the fonts keeps the copyright notice and
this README's source line in its about box or documentation.

- Source: <https://github.com/FortAwesome/Font-Awesome> (version 7.3.1)
- Commit: `14c65a3747d0f3b751f15831fc719236aea8729d`
- Files: `otfs/Font Awesome 7 Free-Solid-900.otf`, `Font Awesome 7 Free-Regular-400.otf` and
  `Font Awesome 7 Brands-Regular-400.otf`.
- Changes: the files are byte for byte as published, only renamed to `FontAwesome7Free-Solid-900.otf` and so on
  (without spaces), so that a build tool takes them. They are not modified, which the Reserved Font Name "Font
  Awesome" asks for. `names.json` is made from `metadata/icons.json` of that commit: for each icon of the Free
  download, its code point (`u`), the families that have it (`s`), its label (`l`) and its alias names
  (`a`). It has no drawings.

Font Awesome Pro (Light, Thin, Duotone, Sharp and the Pro icons) is not included and not part of this license.

## The package

These fonts are the data of **Nt Font Awesome** (`Nt::FontAwesome`), an optional library of its own. No other part of
Nt uses or links to it. Its C++ code is MIT licensed like the rest of Nt. Configure with
`-DNT_BUILD_FONTAWESOME=OFF` to leave it out. It is installed as the CMake component `FontAwesome`, and packaged on
its own as `nt6-fontawesome`.

"Font Awesome" and "Fonticons" are names of Fonticons, Inc., used here to say where the fonts come from. Nt is not
affiliated with or endorsed by Fonticons, Inc.

## Updating

Take the three `.otf` files and `LICENSE.txt` unchanged from a commit of the upstream repository, regenerate
`names.json` from `metadata/icons.json` (the free icons only), and record the commit above.
