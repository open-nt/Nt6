// MIT License - see LICENSE
//
// The fonts that a Zephyr build embeds into the program (CONFIG_NT_GUI_NOTO_SANS and CONFIG_NT_GUI_FONTS). The table is
// generated at build time by nt_zephyr_embed_fonts() in CMakeLists.txt; the font engine lists these fonts as the fonts
// of the system (src/gui/qfontengine.cpp).
#ifndef QZEPHYRFONTS_P_H
#define QZEPHYRFONTS_P_H

#include <cstddef>

namespace QtZephyrPrivate {

struct EmbeddedFont {
    const char *name; // the name of the font file, which tells its weight ("NotoSans-Bold.ttf")
    const unsigned char *data;
    std::size_t size;
};

extern const EmbeddedFont embeddedFonts[];
extern const int embeddedFontCount;

} // namespace QtZephyrPrivate

#endif // QZEPHYRFONTS_P_H
