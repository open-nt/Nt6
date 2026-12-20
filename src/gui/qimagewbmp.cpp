// MIT License - see LICENSE
//
// Wireless bitmaps (WBMP), level 0: a black and white image of the WAP Wireless Application Environment.
#include "qimagecodecs_p.h"

#include <algorithm>
#include <vector>

namespace NtImageCodecs {

namespace {

// Reads a multi-byte integer (seven bits a byte, most significant first, the top bit set on all but the last byte)
// at \a pos into \a value; false if it runs past the data or exceeds 31 bits.
bool readMultiByte(const uchar *data, std::size_t size, std::size_t *pos, quint32 *value) {
    quint32 v = 0;
    for (int i = 0; i < 5; ++i) {
        if (*pos >= size || v > (0x7fffffffu >> 7))
            return false;
        const uchar byte = data[(*pos)++];
        v = (v << 7) | (byte & 0x7fu);
        if ((byte & 0x80) == 0) {
            *value = v;
            return true;
        }
    }
    return false;
}

// Appends \a value as a multi-byte integer.
void putMultiByte(QByteArray *out, quint32 value) {
    char bytes[5];
    int n = 0;
    do {
        bytes[n++] = static_cast<char>(value & 0x7f);
        value >>= 7;
    } while (value != 0);
    while (n-- > 0)
        out->append(static_cast<char>(static_cast<uchar>(bytes[n]) | (n > 0 ? 0x80u : 0u)));
}

} // namespace

QImage readWbmp(const uchar *data, std::size_t size) {
    // Type 0 (one byte), a fix header field of 0 (no extension headers), the width and the height.
    if (size < 4 || data[0] != 0 || data[1] != 0)
        return QImage();
    std::size_t pos = 2;
    quint32 width = 0;
    quint32 height = 0;
    if (!readMultiByte(data, size, &pos, &width) || !readMultiByte(data, size, &pos, &height))
        return QImage();
    if (!sizeAllowed(width, height))
        return QImage();
    const std::size_t rowBytes = (static_cast<std::size_t>(width) + 7) / 8;
    if ((size - pos) / rowBytes < height)
        return QImage();

    QImage image(static_cast<int>(width), static_cast<int>(height), QImage::Format_RGB32);
    if (image.isNull())
        return QImage();
    for (std::size_t y = 0; y < height; ++y) {
        const uchar *src = data + pos + y * rowBytes;
        QRgb *dst = reinterpret_cast<QRgb *>(image.scanLine(static_cast<int>(y)));
        for (std::size_t x = 0; x < width; ++x)
            dst[x] = (src[x >> 3] & (0x80u >> (x & 7))) ? qRgb(255, 255, 255) : qRgb(0, 0, 0);
    }
    return image;
}

bool writeWbmp(const QImage &image, QByteArray *out, int /*quality*/) {
    if (image.isNull())
        return false;
    out->clear();
    out->append('\0');
    out->append('\0');
    putMultiByte(out, static_cast<quint32>(image.width()));
    putMultiByte(out, static_cast<quint32>(image.height()));
    const std::size_t w = static_cast<std::size_t>(image.width());
    std::vector<char> row((w + 7) / 8);
    for (int y = 0; y < image.height(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        std::fill(row.begin(), row.end(), 0);
        for (std::size_t x = 0; x < w; ++x) {
            QRgb px = line[x];
            if (image.format() == QImage::Format_ARGB32_Premultiplied)
                px = qUnpremultiply(px);
            if (qGray(px) >= 128)
                row[x >> 3] = static_cast<char>(static_cast<uchar>(row[x >> 3]) | (0x80u >> (x & 7)));
        }
        out->append(row.data(), static_cast<qsizetype>(row.size()));
    }
    return true;
}

} // namespace NtImageCodecs
