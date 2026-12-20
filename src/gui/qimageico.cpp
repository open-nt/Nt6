// MIT License - see LICENSE
#include "qimagecodecs_p.h"

#include <algorithm>
#include <cstring>
#include <vector>

// Windows icons (ICO) and cursors (CUR): a directory of images, each a BMP DIB with an AND mask or a PNG file.
namespace NtImageCodecs {

namespace {

constexpr uchar kPngSignature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
constexpr std::size_t kHeaderSize = 6;
constexpr std::size_t kEntrySize = 16;
constexpr std::size_t kInfoHeaderSize = 40;

// One image of the directory.
struct Entry {
    const uchar *data;
    std::size_t size;
    qint64 pixels; // width x height, from the image's own header
    quint32 bits;  // bits per pixel, 32 for PNG images
};

void putLe16(QByteArray *out, quint32 v) {
    const char bytes[2] = {static_cast<char>(v), static_cast<char>(v >> 8)};
    out->append(bytes, 2);
}

void putLe32(QByteArray *out, quint32 v) {
    putLe16(out, v & 0xffff);
    putLe16(out, v >> 16);
}

// Returns true if \a data starts with an icon directory header of the given \a type (1 icon, 2 cursor).
bool probeType(const uchar *data, std::size_t size, quint16 type) {
    return size >= kHeaderSize && le16(data) == 0 && le16(data + 2) == type && le16(data + 4) > 0;
}

// Returns true if the image data \a p of \a size bytes is a PNG file.
bool isPng(const uchar *p, std::size_t size) { return size >= 24 && std::memcmp(p, kPngSignature, 8) == 0; }

// Reads the directory of the ICO or CUR file \a data into \a entries, in file order, leaving out the entries whose
// data is outside the file or has no recognisable header. Returns false if the file is not an icon or cursor.
bool readDirectory(const uchar *data, std::size_t size, std::vector<Entry> *entries) {
    if (!probeType(data, size, 1) && !probeType(data, size, 2))
        return false;
    const std::size_t count = le16(data + 4);
    if ((size - kHeaderSize) / kEntrySize < count)
        return false;
    for (std::size_t i = 0; i < count; ++i) {
        const uchar *e = data + kHeaderSize + i * kEntrySize;
        const std::size_t length = le32(e + 8);
        const std::size_t offset = le32(e + 12);
        if (offset >= size)
            continue;
        // Some writers get the length wrong; never read past the end of the file.
        const std::size_t available = std::min(length, size - offset);
        const uchar *p = data + offset;
        Entry entry{p, available, 0, 0};
        if (isPng(p, available)) {
            entry.pixels = static_cast<qint64>(std::min<quint32>(be32(p + 16), 0x7fffffff)) *
                           static_cast<qint64>(std::min<quint32>(be32(p + 20), 0x7fffffff));
            entry.bits = 32;
        } else if (available >= kInfoHeaderSize && le32(p) >= kInfoHeaderSize) {
            const qint64 width = static_cast<qint32>(le32(p + 4));
            const qint64 height = static_cast<qint32>(le32(p + 8)) / 2;
            if (width <= 0 || height <= 0)
                continue;
            entry.pixels = width * height;
            entry.bits = le16(p + 14);
        } else {
            continue;
        }
        entries->push_back(entry);
    }
    return true;
}

// Decodes the BMP DIB of an icon entry: a BITMAPINFOHEADER whose height counts the colour bitmap and the AND mask,
// the palette, the colour bitmap and the mask. Returns a Format_ARGB32 image, or a null image.
QImage decodeDib(const uchar *p, std::size_t size) {
    const std::size_t headerSize = le32(p);
    if (headerSize < kInfoHeaderSize || headerSize > size)
        return QImage();
    const qint64 width = static_cast<qint32>(le32(p + 4));
    const qint64 height = static_cast<qint32>(le32(p + 8)) / 2;
    const quint32 bits = le16(p + 14);
    const quint32 compression = le32(p + 16);
    const quint32 colors = le32(p + 32);
    if (!sizeAllowed(width, height) || compression != 0)
        return QImage();
    if (bits != 1 && bits != 4 && bits != 8 && bits != 24 && bits != 32)
        return QImage();

    std::size_t pos = headerSize;
    std::vector<QRgb> palette;
    if (bits <= 8) {
        const std::size_t count = colors != 0 ? colors : (std::size_t(1) << bits);
        if (count > 256 || (size - pos) / 4 < count)
            return QImage();
        for (std::size_t i = 0; i < count; ++i) {
            const uchar *e = p + pos + i * 4;
            palette.push_back(qRgb(e[2], e[1], e[0]));
        }
        pos += count * 4;
    }

    const std::size_t w = static_cast<std::size_t>(width);
    const std::size_t h = static_cast<std::size_t>(height);
    const std::size_t colorRow = ((w * bits + 31) / 32) * 4;
    const std::size_t maskRow = ((w + 31) / 32) * 4;
    if ((size - pos) / colorRow < h)
        return QImage();
    const uchar *colorData = p + pos;
    pos += colorRow * h;
    // The mask is required below 32 bits; a 32-bit image carries its own alpha and may leave the mask out.
    const bool hasMask = (size - pos) / maskRow >= h;
    if (!hasMask && bits != 32)
        return QImage();
    const uchar *maskData = p + pos;

    QImage image(static_cast<int>(width), static_cast<int>(height), QImage::Format_ARGB32);
    if (image.isNull())
        return QImage();
    bool anyAlpha = false;
    for (std::size_t y = 0; y < h; ++y) {
        const uchar *src = colorData + (h - 1 - y) * colorRow; // bottom-up
        QRgb *dst = reinterpret_cast<QRgb *>(image.scanLine(static_cast<int>(y)));
        for (std::size_t x = 0; x < w; ++x) {
            switch (bits) {
            case 24:
                dst[x] = qRgb(src[x * 3 + 2], src[x * 3 + 1], src[x * 3]);
                break;
            case 32:
                dst[x] = qRgba(src[x * 4 + 2], src[x * 4 + 1], src[x * 4], src[x * 4 + 3]);
                anyAlpha = anyAlpha || src[x * 4 + 3] != 0;
                break;
            default: {
                const std::size_t bit = x * bits;
                const unsigned index = (src[bit >> 3] >> (8 - bits - (bit & 7))) & ((1u << bits) - 1);
                dst[x] = index < palette.size() ? palette[index] : qRgb(0, 0, 0);
                break;
            }
            }
        }
    }

    // Below 32 bits, and for 32-bit images whose alpha is all zero (older icons), the mask says what is transparent.
    if (bits != 32 || (!anyAlpha && hasMask)) {
        for (std::size_t y = 0; y < h; ++y) {
            const uchar *mask = maskData + (h - 1 - y) * maskRow;
            QRgb *dst = reinterpret_cast<QRgb *>(image.scanLine(static_cast<int>(y)));
            for (std::size_t x = 0; x < w; ++x) {
                const bool transparent = (mask[x >> 3] & (0x80 >> (x & 7))) != 0;
                dst[x] = transparent ? 0 : (dst[x] | 0xff000000u);
            }
        }
    }
    return image;
}

// Decodes the image of \a entry, a PNG file or a DIB, as a Format_ARGB32 image, or returns a null image.
QImage decodeEntry(const Entry &entry) {
    if (isPng(entry.data, entry.size)) {
        QImage image = readPng(entry.data, entry.size);
        if (image.isNull() || image.format() == QImage::Format_ARGB32)
            return image;
        return image.convertToFormat(QImage::Format_ARGB32);
    }
    return decodeDib(entry.data, entry.size);
}

} // namespace

// Returns true if \a data starts with an icon (ICO) directory header.
bool probeIco(const uchar *data, std::size_t size) { return probeType(data, size, 1); }

// Returns true if \a data starts with a cursor (CUR) directory header.
bool probeCur(const uchar *data, std::size_t size) { return probeType(data, size, 2); }

// Returns the best image of the ICO or CUR file \a data, the one with the most pixels and then the most bits per
// pixel that can be decoded, or a null image.
QImage readIco(const uchar *data, std::size_t size) {
    std::vector<Entry> entries;
    if (!readDirectory(data, size, &entries))
        return QImage();
    std::stable_sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) {
        return a.pixels != b.pixels ? a.pixels > b.pixels : a.bits > b.bits;
    });
    for (const Entry &entry : entries) {
        QImage image = decodeEntry(entry);
        if (!image.isNull())
            return image;
    }
    return QImage();
}

// Reads every image of the ICO or CUR file \a data that can be decoded, in file order, into \a frames; \a loopCount
// is set to 0. Returns false if there is none.
bool readIcoFrames(const uchar *data, std::size_t size, QList<Frame> *frames, int *loopCount) {
    frames->clear();
    *loopCount = 0;
    std::vector<Entry> entries;
    if (!readDirectory(data, size, &entries))
        return false;
    for (const Entry &entry : entries) {
        QImage image = decodeEntry(entry);
        if (!image.isNull())
            frames->append(Frame{image, 0});
    }
    return !frames->isEmpty();
}

// Writes \a source to \a out as an icon of one 32-bit image with an AND mask. Returns false if the image is null or
// larger than 256 x 256. The \a quality is ignored.
bool writeIco(const QImage &source, QByteArray *out, int quality) {
    (void)quality;
    if (source.isNull() || source.width() > 256 || source.height() > 256)
        return false;
    const QImage image = source.format() == QImage::Format_RGB32 || source.format() == QImage::Format_ARGB32 ||
                                 source.format() == QImage::Format_ARGB32_Premultiplied
                             ? source
                             : source.convertToFormat(QImage::Format_ARGB32);
    const std::size_t width = static_cast<std::size_t>(image.width());
    const std::size_t height = static_cast<std::size_t>(image.height());
    const std::size_t colorBytes = width * height * 4;
    const std::size_t maskRow = ((width + 31) / 32) * 4;
    const std::size_t imageSize = kInfoHeaderSize + colorBytes + maskRow * height;
    const bool premultiplied = image.format() == QImage::Format_ARGB32_Premultiplied;
    const bool opaque = !image.hasAlphaChannel();

    out->clear();
    const std::size_t fileSize = kHeaderSize + kEntrySize + imageSize;
    out->reserve(static_cast<qsizetype>(fileSize));
    putLe16(out, 0);                                                                          // reserved
    putLe16(out, 1);                                                                          // icon
    putLe16(out, 1);                                                                          // one image
    const char size[2] = {static_cast<char>(width & 0xff), static_cast<char>(height & 0xff)}; // 256 is written as 0
    out->append(size, 2);
    putLe16(out, 0); // no palette, reserved
    putLe16(out, 1); // planes
    putLe16(out, 32);
    putLe32(out, static_cast<quint32>(imageSize));
    putLe32(out, static_cast<quint32>(kHeaderSize + kEntrySize));

    putLe32(out, static_cast<quint32>(kInfoHeaderSize));
    putLe32(out, static_cast<quint32>(width));
    putLe32(out, static_cast<quint32>(height * 2)); // the colour bitmap and the mask
    putLe16(out, 1);
    putLe16(out, 32);
    putLe32(out, 0); // BI_RGB
    putLe32(out, static_cast<quint32>(imageSize - kInfoHeaderSize));
    for (int i = 0; i < 4; ++i)
        putLe32(out, 0); // resolution and palette counts

    std::vector<char> mask(maskRow * height, 0);
    for (std::size_t row = 0; row < height; ++row) {
        const std::size_t y = height - 1 - row; // bottom-up
        const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(static_cast<int>(y)));
        for (std::size_t x = 0; x < width; ++x) {
            QRgb px = line[x];
            if (premultiplied)
                px = qUnpremultiply(px);
            const int alpha = opaque ? 255 : qAlpha(px);
            const char bgra[4] = {static_cast<char>(qBlue(px)), static_cast<char>(qGreen(px)),
                                  static_cast<char>(qRed(px)), static_cast<char>(alpha)};
            out->append(bgra, 4);
            if (alpha == 0)
                mask[row * maskRow + (x >> 3)] = static_cast<char>(mask[row * maskRow + (x >> 3)] | (0x80 >> (x & 7)));
        }
    }
    out->append(mask.data(), static_cast<qsizetype>(mask.size()));
    return true;
}

} // namespace NtImageCodecs
