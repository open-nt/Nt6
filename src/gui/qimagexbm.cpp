// MIT License - see LICENSE
//
// X11 bitmaps (XBM): C source with the width and height as #defines and the bits as an array.
#include "qimagecodecs_p.h"

#include <cstring>

namespace NtImageCodecs {

namespace {

bool isSpace(uchar c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f'; }

bool isIdentifier(uchar c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

// The position of \a needle in \a data[from, size), or size if it is not there.
std::size_t find(const uchar *data, std::size_t size, std::size_t from, const char *needle) {
    const std::size_t n = std::strlen(needle);
    for (std::size_t i = from; i + n <= size; ++i) {
        if (std::memcmp(data + i, needle, n) == 0)
            return i;
    }
    return size;
}

// The value of a "#define <name><suffix> <number>" line in \a data; -1 if there is none.
qint64 defineValue(const uchar *data, std::size_t size, const char *suffix) {
    const std::size_t suffixLength = std::strlen(suffix);
    for (std::size_t pos = find(data, size, 0, "#define"); pos < size; pos = find(data, size, pos + 1, "#define")) {
        std::size_t p = pos + 7;
        if (p >= size || !isSpace(data[p]))
            continue;
        while (p < size && isSpace(data[p]))
            ++p;
        const std::size_t nameStart = p;
        while (p < size && isIdentifier(data[p]))
            ++p;
        if (p - nameStart < suffixLength || std::memcmp(data + p - suffixLength, suffix, suffixLength) != 0)
            continue;
        while (p < size && isSpace(data[p]))
            ++p;
        qint64 value = 0;
        const std::size_t digits = p;
        while (p < size && data[p] >= '0' && data[p] <= '9' && value <= 0x7fffffff)
            value = value * 10 + (data[p++] - '0');
        if (p > digits)
            return value;
    }
    return -1;
}

int hexDigit(uchar c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

// Reads the next number of the bits array, in C syntax (0x1f or 31), starting at \a pos; false at the closing brace,
// at the end of the data or on anything that is not a number.
bool nextNumber(const uchar *data, std::size_t size, std::size_t *pos, quint32 *value) {
    std::size_t p = *pos;
    while (p < size && (isSpace(data[p]) || data[p] == ','))
        ++p;
    if (p >= size || data[p] < '0' || data[p] > '9')
        return false;
    quint32 v = 0;
    if (data[p] == '0' && p + 1 < size && (data[p + 1] == 'x' || data[p + 1] == 'X')) {
        p += 2;
        const std::size_t digits = p;
        while (p < size && hexDigit(data[p]) >= 0 && p - digits < 8)
            v = (v << 4) | static_cast<quint32>(hexDigit(data[p++]));
        if (p == digits)
            return false;
    } else {
        while (p < size && data[p] >= '0' && data[p] <= '9' && v < 0x10000)
            v = v * 10 + static_cast<quint32>(data[p++] - '0');
    }
    *pos = p;
    *value = v;
    return true;
}

} // namespace

bool probeXbm(const uchar *data, std::size_t size) {
    // A "#define <name>_width" among the first lines, in text.
    const std::size_t limit = size < 1024 ? size : 1024;
    for (std::size_t i = 0; i < limit; ++i) {
        if (data[i] == 0)
            return false;
    }
    const std::size_t pos = find(data, limit, 0, "#define");
    if (pos >= limit)
        return false;
    std::size_t p = pos + 7;
    if (p >= limit || !isSpace(data[p]))
        return false;
    while (p < limit && isSpace(data[p]))
        ++p;
    const std::size_t nameStart = p;
    while (p < limit && isIdentifier(data[p]))
        ++p;
    return p - nameStart >= 6 && std::memcmp(data + p - 6, "_width", 6) == 0;
}

QImage readXbm(const uchar *data, std::size_t size) {
    if (!probeXbm(data, size))
        return QImage();
    const qint64 width = defineValue(data, size, "_width");
    const qint64 height = defineValue(data, size, "_height");
    if (!sizeAllowed(width, height))
        return QImage();
    // The array: "static [unsigned] char <name>_bits[] = {...}", or X10's "static short" with 16-bit values.
    const std::size_t bits = find(data, size, 0, "_bits");
    if (bits >= size)
        return QImage();
    std::size_t declaration = bits;
    while (declaration > 0 && data[declaration - 1] != '\n' && data[declaration - 1] != ';')
        --declaration;
    const bool shorts = find(data, bits, declaration, "short") < bits;
    std::size_t pos = find(data, size, bits, "{");
    if (pos >= size)
        return QImage();
    ++pos;

    const std::size_t w = static_cast<std::size_t>(width);
    const std::size_t h = static_cast<std::size_t>(height);
    const std::size_t rowBytes = shorts ? (w + 15) / 16 * 2 : (w + 7) / 8;
    // Each value takes at least two characters ("0,") but the last, so a short file cannot hold the rows.
    const std::size_t values = shorts ? rowBytes * h / 2 : rowBytes * h;
    if (size - pos < values * 2 - 1)
        return QImage();

    QImage image(static_cast<int>(width), static_cast<int>(height), QImage::Format_RGB32);
    if (image.isNull())
        return QImage();
    uchar row[2] = {0, 0};
    for (std::size_t y = 0; y < h; ++y) {
        QRgb *dst = reinterpret_cast<QRgb *>(image.scanLine(static_cast<int>(y)));
        for (std::size_t b = 0; b < rowBytes; ++b) {
            if (!shorts || (b & 1) == 0) {
                quint32 v = 0;
                if (!nextNumber(data, size, &pos, &v))
                    return QImage();
                row[0] = static_cast<uchar>(v);
                row[1] = static_cast<uchar>(v >> 8);
            }
            const uchar byte = shorts ? row[b & 1] : row[0];
            for (std::size_t i = 0; i < 8 && b * 8 + i < w; ++i)
                dst[b * 8 + i] = (byte >> i) & 1 ? qRgb(0, 0, 0) : qRgb(255, 255, 255);
        }
    }
    // The array must be complete.
    while (pos < size && (isSpace(data[pos]) || data[pos] == ','))
        ++pos;
    if (pos >= size || data[pos] != '}')
        return QImage();
    return image;
}

bool writeXbm(const QImage &image, QByteArray *out, int /*quality*/) {
    if (image.isNull())
        return false;
    out->clear();
    out->append("#define image_width ");
    out->append(QByteArray::number(image.width()));
    out->append("\n#define image_height ");
    out->append(QByteArray::number(image.height()));
    out->append("\nstatic char image_bits[] = {\n");
    static const char hex[] = "0123456789abcdef";
    const std::size_t w = static_cast<std::size_t>(image.width());
    const std::size_t rowBytes = (w + 7) / 8;
    const std::size_t total = rowBytes * static_cast<std::size_t>(image.height());
    std::size_t written = 0;
    for (int y = 0; y < image.height(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (std::size_t b = 0; b < rowBytes; ++b) {
            unsigned byte = 0;
            for (std::size_t i = 0; i < 8 && b * 8 + i < w; ++i) {
                QRgb px = line[b * 8 + i];
                if (image.format() == QImage::Format_ARGB32_Premultiplied)
                    px = qUnpremultiply(px);
                if (qGray(px) < 128)
                    byte |= 1u << i;
            }
            // Twelve values a line, as X11 writes them.
            out->append(written % 12 == 0 ? "   0x" : " 0x");
            out->append(hex[byte >> 4]);
            out->append(hex[byte & 15]);
            ++written;
            if (written == total)
                out->append(" };\n");
            else
                out->append(written % 12 == 0 ? ",\n" : ",");
        }
    }
    return true;
}

} // namespace NtImageCodecs
