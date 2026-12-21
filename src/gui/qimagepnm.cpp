// MIT License - see LICENSE
//
// The Netpbm formats: PBM (P1, P4), PGM (P2, P5) and PPM (P3, P6).
#include "qimagecodecs_p.h"

#include <algorithm>
#include <vector>

namespace NtImageCodecs {

namespace {

bool isSpace(uchar c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f'; }

// Reads the text parts of a Netpbm file: header numbers and the samples of the plain formats.
struct PnmReader {
    const uchar *data;
    std::size_t size;
    std::size_t pos;

    // Skips white space and comments, which run from '#' to the end of the line.
    void skipSpace() {
        while (pos < size) {
            if (isSpace(data[pos])) {
                ++pos;
            } else if (data[pos] == '#') {
                while (pos < size && data[pos] != '\n' && data[pos] != '\r')
                    ++pos;
            } else {
                break;
            }
        }
    }

    // Reads an unsigned decimal number into \a value; false if there is none or it exceeds \a max.
    bool number(quint32 max, quint32 *value) {
        skipSpace();
        if (pos >= size || data[pos] < '0' || data[pos] > '9')
            return false;
        quint64 v = 0;
        while (pos < size && data[pos] >= '0' && data[pos] <= '9') {
            v = v * 10 + static_cast<quint64>(data[pos] - '0');
            if (v > max)
                return false;
            ++pos;
        }
        *value = static_cast<quint32>(v);
        return true;
    }

    // Reads one plain PBM pixel, '0' or '1', which need no white space between them; false if there is none.
    bool bit(bool *value) {
        skipSpace();
        if (pos >= size || (data[pos] != '0' && data[pos] != '1'))
            return false;
        *value = data[pos++] == '1';
        return true;
    }
};

// Scales the sample \a value of range 0..\a maxval to 0..255.
int scale(quint32 value, quint32 maxval) {
    if (value >= maxval)
        return 255;
    return maxval == 255 ? static_cast<int>(value) : static_cast<int>((value * 255u + maxval / 2) / maxval);
}

// True if \a data starts with 'P' and one of the digits \a a or \a b, followed by white space.
bool probeMagic(const uchar *data, std::size_t size, uchar a, uchar b) {
    return size >= 3 && data[0] == 'P' && (data[1] == a || data[1] == b) && (isSpace(data[2]) || data[2] == '#');
}

// The pixel \a px of a writer's input with its alpha unpremultiplied.
QRgb straight(const QImage &image, QRgb px) {
    return image.format() == QImage::Format_ARGB32_Premultiplied ? qUnpremultiply(px) : px;
}

// Appends the header of a raw Netpbm file of type \a type ("P4"...), with \a maxval unless it is 0.
void putHeader(QByteArray *out, const char *type, const QImage &image, int maxval) {
    out->clear();
    out->append(type);
    out->append('\n');
    out->append(QByteArray::number(image.width()));
    out->append(' ');
    out->append(QByteArray::number(image.height()));
    out->append('\n');
    if (maxval > 0) {
        out->append(QByteArray::number(maxval));
        out->append('\n');
    }
}

} // namespace

bool probePbm(const uchar *data, std::size_t size) { return probeMagic(data, size, '1', '4'); }

bool probePgm(const uchar *data, std::size_t size) { return probeMagic(data, size, '2', '5'); }

bool probePpm(const uchar *data, std::size_t size) { return probeMagic(data, size, '3', '6'); }

QImage readPnm(const uchar *data, std::size_t size) {
    if (size < 3 || data[0] != 'P' || data[1] < '1' || data[1] > '6')
        return QImage();
    const int type = data[1] - '0';
    PnmReader in{data, size, 2};
    if (in.pos < size && !isSpace(data[in.pos]) && data[in.pos] != '#')
        return QImage();
    quint32 width = 0;
    quint32 height = 0;
    quint32 maxval = 1;
    if (!in.number(0x7fffffff, &width) || !in.number(0x7fffffff, &height))
        return QImage();
    const bool bitmap = type == 1 || type == 4;
    if (!bitmap && (!in.number(65535, &maxval) || maxval == 0))
        return QImage();
    if (!sizeAllowed(width, height))
        return QImage();
    const bool raw = type >= 4;
    if (raw) {
        // Exactly one white space character separates the header from the samples.
        if (in.pos >= size || !isSpace(data[in.pos]))
            return QImage();
        ++in.pos;
    }

    const std::size_t w = width;
    const std::size_t h = height;
    const std::size_t channels = (type == 3 || type == 6) ? 3 : 1;
    const std::size_t sampleBytes = maxval > 255 ? 2 : 1;
    if (raw) {
        // Check that the file holds every row before allocating the image.
        const std::size_t rowBytes = bitmap ? (w + 7) / 8 : w * channels * sampleBytes;
        if ((size - in.pos) / rowBytes < h)
            return QImage();
    } else {
        // A plain sample takes at least one character, and all but PBM's are separated by white space.
        const std::size_t samples = w * h * channels;
        const std::size_t minimum = bitmap ? samples : samples * 2 - 1;
        if (size - in.pos < minimum)
            return QImage();
    }

    QImage image(static_cast<int>(width), static_cast<int>(height), QImage::Format_RGB32);
    if (image.isNull())
        return QImage();
    for (std::size_t y = 0; y < h; ++y) {
        QRgb *dst = reinterpret_cast<QRgb *>(image.scanLine(static_cast<int>(y)));
        if (type == 4) {
            const uchar *src = data + in.pos + y * ((w + 7) / 8);
            for (std::size_t x = 0; x < w; ++x)
                dst[x] = (src[x >> 3] & (0x80u >> (x & 7))) ? qRgb(0, 0, 0) : qRgb(255, 255, 255);
            continue;
        }
        for (std::size_t x = 0; x < w; ++x) {
            if (type == 1) {
                bool black = false;
                if (!in.bit(&black))
                    return QImage();
                dst[x] = black ? qRgb(0, 0, 0) : qRgb(255, 255, 255);
                continue;
            }
            int samples[3] = {0, 0, 0};
            for (std::size_t c = 0; c < channels; ++c) {
                quint32 v = 0;
                if (raw) {
                    const uchar *p = data + in.pos;
                    v = sampleBytes == 2 ? be16(p) : p[0];
                    in.pos += sampleBytes;
                } else if (!in.number(0xffffffffu, &v)) {
                    return QImage();
                }
                samples[c] = scale(v, maxval);
            }
            dst[x] =
                channels == 3 ? qRgb(samples[0], samples[1], samples[2]) : qRgb(samples[0], samples[0], samples[0]);
        }
    }
    return image;
}

bool writePbm(const QImage &image, QByteArray *out, int /*quality*/) {
    if (image.isNull())
        return false;
    putHeader(out, "P4", image, 0);
    const std::size_t w = static_cast<std::size_t>(image.width());
    std::vector<char> row((w + 7) / 8);
    for (int y = 0; y < image.height(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        std::fill(row.begin(), row.end(), 0);
        for (std::size_t x = 0; x < w; ++x) {
            if (qGray(straight(image, line[x])) < 128)
                row[x >> 3] = static_cast<char>(static_cast<uchar>(row[x >> 3]) | (0x80u >> (x & 7)));
        }
        out->append(row.data(), static_cast<qsizetype>(row.size()));
    }
    return true;
}

bool writePgm(const QImage &image, QByteArray *out, int /*quality*/) {
    if (image.isNull())
        return false;
    putHeader(out, "P5", image, 255);
    const std::size_t w = static_cast<std::size_t>(image.width());
    std::vector<char> row(w);
    for (int y = 0; y < image.height(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (std::size_t x = 0; x < w; ++x)
            row[x] = static_cast<char>(qGray(straight(image, line[x])));
        out->append(row.data(), static_cast<qsizetype>(row.size()));
    }
    return true;
}

bool writePpm(const QImage &image, QByteArray *out, int /*quality*/) {
    if (image.isNull())
        return false;
    putHeader(out, "P6", image, 255);
    const std::size_t w = static_cast<std::size_t>(image.width());
    std::vector<char> row(w * 3);
    for (int y = 0; y < image.height(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (std::size_t x = 0; x < w; ++x) {
            const QRgb px = straight(image, line[x]);
            row[x * 3] = static_cast<char>(qRed(px));
            row[x * 3 + 1] = static_cast<char>(qGreen(px));
            row[x * 3 + 2] = static_cast<char>(qBlue(px));
        }
        out->append(row.data(), static_cast<qsizetype>(row.size()));
    }
    return true;
}

} // namespace NtImageCodecs
