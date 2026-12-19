// MIT License - see LICENSE
#pragma once

#include <platforminterface/texture.h>

#include <cstdint>

// The fonts and images that ntqmltocpp bakes into the program, as constant data in flash.

namespace Qul {
namespace Private {

// One glyph of a baked font: its alpha map is width x height bytes at offset in the font's bitmap.
struct GlyphData {
    uint32_t codePoint;
    int16_t advance;
    int16_t left; // from the pen position to the left edge of the alpha map
    int16_t top;  // from the baseline up to the top edge of the alpha map
    uint16_t width;
    uint16_t height;
    uint32_t offset;
};

// A font at one pixel size, with the glyphs that the program can show.
struct FontData {
    const char *family;
    int pixelSize;
    bool bold;
    bool italic;
    int ascent;
    int descent;
    int lineSpacing;
    const GlyphData *glyphs; // sorted by codePoint
    int glyphCount;
    const unsigned char *bitmap;

    // The glyph for codePoint, or nullptr.
    const GlyphData *glyph(uint32_t codePoint) const;
};

// An image, decoded at build time.
struct ImageData {
    const char *name; // the source as QML names it, "images/logo.png"
    PixelFormat format;
    int width;
    int height;
    int bytesPerLine;
    const unsigned char *data;

    PlatformInterface::Texture texture() const {
        return PlatformInterface::Texture(format, PlatformInterface::Size(width, height), data, bytesPerLine);
    }
};

// Makes images known to the program; the generated code calls them before the root item is made.
void registerImages(const ImageData *images, int count);
void registerFonts(const FontData *const *fonts, int count);

// The image named source, or nullptr. "qrc:/", "qrc:" and "./" in front of the name are ignored.
const ImageData *findImage(const char *source);
// The baked font nearest to what QML asked for; nullptr only if no font was baked.
const FontData *findFont(const char *family, int pixelSize, bool bold, bool italic);

} // namespace Private
} // namespace Qul
