// MIT License - see LICENSE
//
// Overview page about Nt Icons and Nt Brand Icons for the NDoc documentation. This file holds only a
// documentation comment and is not part of the library. The images in doc/images/icons are written by
// tools/nticons/build.py and tools/nticons/brands.py.

/*!
    \page nt-icons.html
    \title Nt Icons and Brand Icons
    \ingroup guides
    \brief The icon font of Nt, the brand logos and the icon packs, with their glyphs shown.

    Nt has icon fonts of its own and packages the fonts of other open projects. \b{Nt Icons} (\c Nt::Icons, MIT) is
    drawn for Nt in the look of the GNOME symbolic icons, so that it sits well beside the NtAdwaita style: one color,
    round-ended strokes, a grid of 16 with a margin of one pixel. It has some 550 icons in four weights (regular, light,
    thin and solid), and answers to the names and code points of Font Awesome. \b{Nt Brand Icons} (\c Nt::BrandIcons)
    holds logos of social networks, operating systems and Linux distributions from Simple Icons. \b{Nt Font Awesome}
    (\c Nt::FontAwesome) packages the Font Awesome Free fonts, and \b{Nt Icon Packs} (\c Nt::IconPacks) the fonts of
    Lucide, Material Design Icons, Phosphor, Tabler, Codicons, Eva, Simple Line and Bootstrap Icons. Each of the last
    three is a package of its own, under the licenses of the projects (not MIT). Qt has none of them.

    \code
    find_package(Nt6 REQUIRED COMPONENTS Widgets Icons BrandIcons FontAwesome IconPacks)
    target_link_libraries(app PRIVATE Nt6::Widgets Nt6::Icons Nt6::BrandIcons Nt6::FontAwesome Nt6::IconPacks)
    \endcode

    \section1 Using the Icons

    A glyph takes the color of the text it is drawn in, so one font serves a light and a dark style. Use it as text:

    \code
    auto *label = new QLabel(QIconFont::glyph("dialog-warning"));
    label->setFont(QIconFont::font(24, QIconFont::Solid));
    \endcode

    or as an icon, in the color of the button's text, with a faded picture for the disabled state:

    \code
    button->setIcon(QIconFont::icon("edit-find", button->palette().color(QPalette::ButtonText)));
    logo->setPixmap(QBrandIcons::pixmap("debian", 48, QBrandIcons::brandColor("debian")));
    \endcode

    The icons come in four styles. A name keeps its code point (from U+E000) in every release, so a stored glyph
    stays valid. The names are those of the freedesktop icon naming specification (without \c -symbolic) where there
    is one, so that an icon can stand in for a theme icon that a system lacks.

    \section1 Font Awesome

    The icons that Font Awesome has too answer to its names: \c{QIconFont::icon("magnifying-glass")} and
    \c{QIconFont::glyph("fa-house")} give our \c edit-find and \c user-home, and so do the names of older versions
    (\c home). The fonts also draw them at Font Awesome's code points, so text that holds \c U+F015 shows our house.
    The brand logos answer to the names of Font Awesome Brands (\c x-twitter, \c weixin) in the same way. For the
    icons that Nt Icons lacks, \l{Nt Font Awesome} packages the Font Awesome Free fonts themselves (SIL OFL 1.1 and
    CC BY 4.0, not MIT), as \c Nt::FontAwesome and \l QFontAwesome; the library is separate, and it needs attribution to
    Fonticons, Inc. in the program that ships it.

    \section1 Regular

    Outlines with strokes of two pixels on the grid of 16. See \l QIconFont::Regular. The icons are in the order of their
    code points, which is the order in which they were added: the first are the plain interface symbols, the later ones
    follow the names of Font Awesome.

    \image icons/nticons-regular-1.png The icons of Nt Icons, regular, part 1 of 6

    \image icons/nticons-regular-2.png The icons of Nt Icons, regular, part 2 of 6

    \image icons/nticons-regular-3.png The icons of Nt Icons, regular, part 3 of 6

    \image icons/nticons-regular-4.png The icons of Nt Icons, regular, part 4 of 6

    \image icons/nticons-regular-5.png The icons of Nt Icons, regular, part 5 of 6

    \image icons/nticons-regular-6.png The icons of Nt Icons, regular, part 6 of 6

    \section1 Light

    The same drawings with thinner strokes (\l QIconFont::Light). The first part is shown; the others differ from
    Regular only in the weight.

    \image icons/nticons-light-1.png The icons of Nt Icons, light, part 1 of 1

    \section1 Thin

    Hairlines, thinner still (\l QIconFont::Thin). The first part is shown.

    \image icons/nticons-thin-1.png The icons of Nt Icons, thin, part 1 of 1

    \section1 Solid

    Filled shapes, with heavier strokes where an icon has only strokes (\l QIconFont::Solid).

    \image icons/nticons-solid-1.png The icons of Nt Icons, solid, part 1 of 6

    \image icons/nticons-solid-2.png The icons of Nt Icons, solid, part 2 of 6

    \image icons/nticons-solid-3.png The icons of Nt Icons, solid, part 3 of 6

    \image icons/nticons-solid-4.png The icons of Nt Icons, solid, part 4 of 6

    \image icons/nticons-solid-5.png The icons of Nt Icons, solid, part 5 of 6

    \image icons/nticons-solid-6.png The icons of Nt Icons, solid, part 6 of 6

    \section1 Brand Icons

    Logos from \l{https://simpleicons.org}{Simple Icons}. The SVG files are in the public domain (CC0 1.0), but
    \b{the logos are trademarks of their owners}: use one to say where something comes from or what it works with,
    never to suggest that your program is endorsed by its owner. Names are the slugs of Simple Icons (\c debian,
    \c archlinux, \c github); \l QBrandIcons::brandColor() gives the color of a brand, and a logo can also be drawn in
    the text color of the style.

    \image icons/ntbrands.svg The logos of Nt Brand Icons

    Logos that Simple Icons no longer publishes, such as Windows, LinkedIn and Slack, are not in the package.

    \section1 Icon Packs

    \l{Nt Icon Packs} (\c Nt::IconPacks, class \l QIconPacks) holds the icon fonts of other open projects in a package of
    their own, each under its own license (not MIT): Lucide, Material Design Icons, Phosphor, Tabler, Codicons, Eva, Simple Line and Bootstrap Icons. A
    pack is chosen by its id and an icon by the name that its project uses, for instance
    \c{QIconPacks::icon("lucide", "house")}. The sheets show 40 to 50 common icons of each pack; the packs have some
    18,000 icons between them.

    \section2 Lucide (\c lucide, ISC)

    About 2,500 line icons.

    \image icons/pack-lucide.svg Common icons of Lucide

    \section2 Material Design Icons (\c material-design, Apache-2.0)

    About 7,400 icons, filled.

    \image icons/pack-material-design.svg Common icons of Material Design Icons

    \section2 Phosphor Regular (\c phosphor, MIT)

    About 1,500 icons.

    \image icons/pack-phosphor.svg Common icons of Phosphor Regular

    \section2 Phosphor Bold (\c phosphor-bold, MIT)

    The same icons, heavy.

    \image icons/pack-phosphor-bold.svg Common icons of Phosphor Bold

    \section2 Phosphor Light (\c phosphor-light, MIT)

    The same icons, light.

    \image icons/pack-phosphor-light.svg Common icons of Phosphor Light

    \section2 Phosphor Thin (\c phosphor-thin, MIT)

    The same icons, hairline.

    \image icons/pack-phosphor-thin.svg Common icons of Phosphor Thin

    \section2 Phosphor Fill (\c phosphor-fill, MIT)

    The same icons, filled.

    \image icons/pack-phosphor-fill.svg Common icons of Phosphor Fill

    \section2 Tabler (\c tabler, MIT)

    About 5,600 line icons.

    \image icons/pack-tabler.svg Common icons of Tabler

    \section2 Tabler Filled (\c tabler-filled, MIT)

    About 1,400 filled icons.

    \image icons/pack-tabler-filled.svg Common icons of Tabler Filled

    \section2 Codicons (\c codicons, CC-BY-4.0)

    About 750 icons of code and tools, from Microsoft.

    \image icons/pack-codicons.svg Common icons of Codicons

    \section2 Bootstrap Icons (\c bootstrap-icons, MIT)

    About 2,000 icons.

    \image icons/pack-bootstrap-icons.svg Common icons of Bootstrap Icons

    \section2 Eva Icons (\c eva-icons, MIT)

    About 490 icons, filled and outlined (names ending in -outline).

    \image icons/pack-eva-icons.svg Common icons of Eva Icons

    \section2 Simple Line Icons (\c simple-line-icons, MIT)

    About 190 thin line icons.

    \image icons/pack-simple-line-icons.svg Common icons of Simple Line Icons

    \sa QIconFont, QBrandIcons, QFontAwesome, QIconPacks
*/
