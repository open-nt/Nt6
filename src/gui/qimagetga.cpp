// MIT License - see LICENSE
//
// Truevision TGA images: color-mapped, true-color and grayscale, uncompressed or run-length encoded.
#include "qimagecodecs_p.h"

#include <algorithm>
#include <cstring>
#include <vector>

namespace NtImageCodecs {

namespace {

constexpr std::size_t kHeaderSize = 18;
constexpr std::size_t kFooterSize = 26;

// What the bytes of a pixel (or of a color map entry) mean.
struct PixelFormat {
    unsigned bits = 0;  // 8 (gray), 15, 16, 24 or 32
    bool gray = false;  // 8 bits of gray, or 16 bits of gray and alpha
    bool alpha = false; // the alpha bits are used
    std::size_t bytes() const { return (bits + 7) / 8; }
};

// Scales the 5-bit \a v to 8 bits.
int expand5(unsigned v) { return static_cast<int>((v << 3) | (v >> 2)); }

// The color of the pixel at \a p.
QRgb toRgb(const uchar *p, const PixelFormat &format) {
    if (format.gray) {
        const int alpha = format.bits == 16 && format.alpha ? p[1] : 255;
        return qRgba(p[0], p[0], p[0], alpha);
    }
    switch (format.bits) {
    case 15:
    case 16: {
        const unsigned v = le16(p);
        const int alpha = format.alpha ? ((v & 0x8000) ? 255 : 0) : 255;
        return qRgba(expand5((v >> 10) & 31), expand5((v >> 5) & 31), expand5(v & 31), alpha);
    }
    case 24:
        return qRgb(p[2], p[1], p[0]);
    default:
        return qRgba(p[2], p[1], p[0], format.alpha ? p[3] : 255);
    }
}

} // namespace

QImage readTga(const uchar *data, std::size_t size) {
    if (size < kHeaderSize)
        return QImage();
    const std::size_t idLength = data[0];
    const unsigned colorMapType = data[1];
    const unsigned imageType = data[2];
    const std::size_t mapFirst = le16(data + 3);
    const std::size_t mapLength = le16(data + 5);
    const unsigned mapEntryBits = data[7];
    const qint64 width = le16(data + 12);
    const qint64 height = le16(data + 14);
    const unsigned depth = data[16];
    const unsigned descriptor = data[17];
    const unsigned alphaBits = descriptor & 0x0f;
    const bool rightToLeft = (descriptor & 0x10) != 0;
    const bool topDown = (descriptor & 0x20) != 0;

    if (colorMapType > 1 || (descriptor & 0xc0) != 0 || !sizeAllowed(width, height))
        return QImage();
    const bool rle = imageType >= 9;
    const unsigned baseType = rle ? imageType - 8 : imageType;
    if (imageType != 1 && imageType != 2 && imageType != 3 && imageType != 9 && imageType != 10 && imageType != 11)
        return QImage();
    if (colorMapType == 1 && mapEntryBits != 15 && mapEntryBits != 16 && mapEntryBits != 24 && mapEntryBits != 32)
        return QImage();

    // TGA 2.0's extension area says whether the alpha is useful: 3 straight, 4 premultiplied, 0 to 2 not.
    int attributes = -1;
    if (size >= kHeaderSize + kFooterSize && std::memcmp(data + size - 18, "TRUEVISION-XFILE.", 18) == 0) {
        const std::size_t extension = le32(data + size - kFooterSize);
        if (extension != 0 && extension <= size - kFooterSize && size - kFooterSize - extension >= 495 &&
            le16(data + extension) >= 495)
            attributes = data[extension + 494];
    }
    const bool alpha = alphaBits > 0 && attributes != 0 && attributes != 1 && attributes != 2;
    const bool premultiplied = alpha && attributes == 4;

    PixelFormat format;
    format.bits = depth;
    std::vector<QRgb> palette;
    std::size_t pos = kHeaderSize + idLength;
    if (colorMapType == 1) {
        PixelFormat entry;
        entry.bits = mapEntryBits;
        entry.alpha = alpha && (mapEntryBits == 32 || mapEntryBits == 16);
        const std::size_t mapBytes = mapLength * entry.bytes();
        if (pos > size || size - pos < mapBytes)
            return QImage();
        if (baseType == 1) {
            palette.resize(mapLength);
            for (std::size_t i = 0; i < mapLength; ++i)
                palette[i] = toRgb(data + pos + i * entry.bytes(), entry);
        }
        pos += mapBytes;
    }
    switch (baseType) {
    case 1:
        if (colorMapType != 1 || (depth != 8 && depth != 16))
            return QImage();
        break;
    case 2:
        if (depth != 15 && depth != 16 && depth != 24 && depth != 32)
            return QImage();
        format.alpha = alpha && (depth == 16 || depth == 32);
        break;
    default:
        if (depth != 8 && depth != 16)
            return QImage();
        format.gray = true;
        format.alpha = alpha && depth == 16;
        break;
    }
    if (pos > size)
        return QImage();

    const std::size_t w = static_cast<std::size_t>(width);
    const std::size_t h = static_cast<std::size_t>(height);
    const std::size_t pixels = w * h;
    const std::size_t bpp = format.bytes();
    // Check that the data can hold the pixels before allocating the image: a run-length packet holds at most 128.
    if (rle ? (size - pos) / (bpp + 1) < (pixels + 127) / 128 : (size - pos) / bpp < pixels)
        return QImage();

    const bool hasAlpha = baseType == 1 ? (alpha && (mapEntryBits == 32 || mapEntryBits == 16)) : format.alpha;
    QImage image(static_cast<int>(width), static_cast<int>(height),
                 hasAlpha ? (premultiplied ? QImage::Format_ARGB32_Premultiplied : QImage::Format_ARGB32)
                          : QImage::Format_RGB32);
    if (image.isNull())
        return QImage();

    // The color of the pixel at \a p, through the color map for color-mapped images.
    const auto color = [&](const uchar *p) -> QRgb {
        if (baseType != 1)
            return toRgb(p, format);
        const std::size_t index = depth == 16 ? le16(p) : p[0];
        return index >= mapFirst && index - mapFirst < palette.size() ? palette[index - mapFirst] : qRgb(0, 0, 0);
    };
    // Stores \a rgb as the pixel number \a i of the file, which runs along the rows from the origin's corner.
    const auto store = [&](std::size_t i, QRgb rgb) {
        const std::size_t row = i / w;
        const std::size_t col = i % w;
        const int y = static_cast<int>(topDown ? row : h - 1 - row);
        const std::size_t x = rightToLeft ? w - 1 - col : col;
        reinterpret_cast<QRgb *>(image.scanLine(y))[x] = rgb;
    };

    if (!rle) {
        for (std::size_t i = 0; i < pixels; ++i)
            store(i, color(data + pos + i * bpp));
        return image;
    }
    // Packets may run across rows, as older writers made them.
    std::size_t i = 0;
    while (i < pixels) {
        if (pos >= size)
            return QImage();
        const uchar header = data[pos++];
        const std::size_t count = std::min<std::size_t>((header & 0x7fu) + 1, pixels - i);
        if (header & 0x80) {
            if (size - pos < bpp)
                return QImage();
            const QRgb rgb = color(data + pos);
            pos += bpp;
            for (std::size_t k = 0; k < count; ++k)
                store(i++, rgb);
        } else {
            if ((size - pos) / bpp < count)
                return QImage();
            for (std::size_t k = 0; k < count; ++k, pos += bpp)
                store(i++, color(data + pos));
        }
    }
    return image;
}

} // namespace NtImageCodecs
