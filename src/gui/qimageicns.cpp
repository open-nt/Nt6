// MIT License - see LICENSE
#include "qimagecodecs_p.h"

#include <algorithm>
#include <cstring>
#include <vector>

// Apple Icon Image (ICNS) files: "icns", the file's length, then entries of a four-character type, their length and
// their data. Modern entries hold PNG (or JPEG 2000, which is not read); older ones hold run-length encoded RGB
// channels with a separate 8-bit mask, or ARGB channels.

namespace NtImageCodecs {

namespace {

constexpr uchar kPngSignature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};

// A legacy entry type and the side of its square image.
struct LegacyType {
    const char *type;
    const char *mask; // the type of its 8-bit mask, for RGB entries; null for ARGB entries
    int side;
};

constexpr LegacyType kLegacyTypes[] = {
    {"is32", "s8mk", 16},  {"il32", "l8mk", 32},  {"ih32", "h8mk", 48},
    {"it32", "t8mk", 128}, {"ic04", nullptr, 16}, {"ic05", nullptr, 32},
};

// A PNG entry type the writer uses and the side of its square image.
struct PngType {
    const char *type;
    int side;
};

constexpr PngType kPngTypes[] = {
    {"icp4", 16}, {"icp5", 32}, {"icp6", 64}, {"ic07", 128}, {"ic08", 256}, {"ic09", 512}, {"ic10", 1024},
};

// One entry of the file.
struct Entry {
    const uchar *type;
    const uchar *data;
    std::size_t size;
};

// The entries of the file in \a data, in file order; false if it is not an ICNS file. Entries that leave the data end
// the list.
bool entriesOf(const uchar *data, std::size_t size, std::vector<Entry> *entries) {
    if (!probeIcns(data, size))
        return false;
    const std::size_t total = std::min<std::size_t>(be32(data + 4), size);
    std::size_t pos = 8;
    while (pos + 8 <= total) {
        const std::size_t length = be32(data + pos + 4);
        if (length < 8 || length > total - pos)
            break;
        entries->push_back({data + pos, data + pos + 8, length - 8});
        pos += length;
    }
    return true;
}

// Decodes the icon run-length encoding into \a expected bytes at \a out: a byte below 0x80 is followed by that many
// plus one literal bytes, a byte from 0x80 by one byte repeated that many minus 125 times. False if it gives fewer.
bool unpackRle(const uchar *in, std::size_t n, uchar *out, std::size_t expected) {
    std::size_t i = 0;
    std::size_t o = 0;
    while (o < expected && i < n) {
        const unsigned c = in[i++];
        if (c < 0x80) {
            const std::size_t len = c + 1;
            if (len > n - i || len > expected - o)
                return false;
            std::memcpy(out + o, in + i, len);
            i += len;
            o += len;
        } else {
            const std::size_t len = c - 125;
            if (i >= n || len > expected - o)
                return false;
            std::memset(out + o, in[i++], len);
            o += len;
        }
    }
    return o == expected;
}

// The entry of type \a type in \a entries, or null.
const Entry *findEntry(const std::vector<Entry> &entries, const char *type) {
    for (const Entry &e : entries) {
        if (std::memcmp(e.type, type, 4) == 0)
            return &e;
    }
    return nullptr;
}

// Decodes the legacy entry \a e of type \a legacy, with its mask from \a entries, or returns a null image.
QImage decodeLegacy(const Entry &e, const LegacyType &legacy, const std::vector<Entry> &entries) {
    const std::size_t pixels = static_cast<std::size_t>(legacy.side) * static_cast<std::size_t>(legacy.side);
    const uchar *in = e.data;
    std::size_t n = e.size;
    const bool argb = legacy.mask == nullptr;
    if (argb) {
        if (n < 4 || std::memcmp(in, "ARGB", 4) != 0)
            return QImage();
        in += 4;
        n -= 4;
    } else if (std::memcmp(e.type, "it32", 4) == 0) {
        if (n < 4)
            return QImage();
        in += 4; // it32 data starts with four zero bytes
        n -= 4;
    }
    const std::size_t channels = argb ? 4 : 3;
    std::vector<uchar> planes(channels * pixels);
    if (n == planes.size() && !argb)
        std::memcpy(planes.data(), in, n); // some small RGB entries are not compressed
    else if (!unpackRle(in, n, planes.data(), planes.size()))
        return QImage();

    const uchar *mask = nullptr;
    if (!argb) {
        const Entry *m = findEntry(entries, legacy.mask);
        if (m && m->size >= pixels)
            mask = m->data;
    }
    QImage image(legacy.side, legacy.side, argb || mask ? QImage::Format_ARGB32 : QImage::Format_RGB32);
    if (image.isNull())
        return QImage();
    const uchar *r = planes.data() + (argb ? pixels : 0);
    const uchar *g = r + pixels;
    const uchar *b = g + pixels;
    for (int y = 0; y < legacy.side; ++y) {
        QRgb *dst = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < legacy.side; ++x) {
            const std::size_t k =
                static_cast<std::size_t>(y) * static_cast<std::size_t>(legacy.side) + static_cast<std::size_t>(x);
            const int a = argb ? planes[k] : mask ? mask[k] : 255;
            dst[x] = qRgba(r[k], g[k], b[k], a);
        }
    }
    return image;
}

// Decodes the entry \a e of the file whose entries are \a entries, or returns a null image if it holds no image this
// reader knows.
QImage decodeEntry(const Entry &e, const std::vector<Entry> &entries) {
    if (e.size >= 8 && std::memcmp(e.data, kPngSignature, 8) == 0)
        return readPng(e.data, e.size);
    for (const LegacyType &legacy : kLegacyTypes) {
        if (std::memcmp(e.type, legacy.type, 4) == 0)
            return decodeLegacy(e, legacy, entries);
    }
    return QImage(); // JPEG 2000, masks, 1-, 4- and 8-bit icons, the table of contents, names and so on
}

void putBe32(QByteArray *out, quint32 v) {
    const char bytes[4] = {static_cast<char>(v >> 24), static_cast<char>(v >> 16), static_cast<char>(v >> 8),
                           static_cast<char>(v)};
    out->append(bytes, 4);
}

} // namespace

bool probeIcns(const uchar *data, std::size_t size) {
    return size >= 8 && std::memcmp(data, "icns", 4) == 0 && be32(data + 4) >= 8;
}

QImage readIcns(const uchar *data, std::size_t size) {
    std::vector<Entry> entries;
    if (!entriesOf(data, size, &entries))
        return QImage();
    QImage best;
    for (const Entry &e : entries) {
        QImage image = decodeEntry(e, entries);
        if (!image.isNull() && (best.isNull() || static_cast<qint64>(image.width()) * image.height() >
                                                     static_cast<qint64>(best.width()) * best.height()))
            best = image;
    }
    return best;
}

bool readIcnsFrames(const uchar *data, std::size_t size, QList<Frame> *frames, int *loopCount) {
    frames->clear();
    if (loopCount)
        *loopCount = 0;
    std::vector<Entry> entries;
    if (!entriesOf(data, size, &entries))
        return false;
    for (const Entry &e : entries) {
        QImage image = decodeEntry(e, entries);
        if (!image.isNull()) {
            Frame frame;
            frame.image = image;
            frames->append(frame);
        }
    }
    return !frames->isEmpty();
}

bool writeIcns(const QImage &image, QByteArray *out, int quality) {
    if (image.isNull())
        return false;
    // A non-square image is centred in a transparent square.
    QImage square = image;
    const int side = std::max(image.width(), image.height());
    if (image.width() != image.height()) {
        const QImage src = image.convertToFormat(QImage::Format_ARGB32);
        square = QImage(side, side, QImage::Format_ARGB32);
        if (square.isNull())
            return false;
        square.fill(0u);
        const int left = (side - src.width()) / 2;
        const int top = (side - src.height()) / 2;
        for (int y = 0; y < src.height(); ++y)
            std::memcpy(square.scanLine(top + y) + 4 * left, src.constScanLine(y),
                        4 * static_cast<std::size_t>(src.width()));
    }

    QByteArray body;
    for (const PngType &t : kPngTypes) {
        if (t.side > side && t.side != 16)
            break;
        const QImage scaled = square.width() == t.side
                                  ? square
                                  : square.scaled(t.side, t.side, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        QByteArray png;
        if (scaled.isNull() || !writePng(scaled, &png, quality))
            return false;
        body.append(t.type, 4);
        putBe32(&body, static_cast<quint32>(png.size() + 8));
        body.append(png);
    }
    out->clear();
    out->append("icns", 4);
    putBe32(out, static_cast<quint32>(body.size() + 8));
    out->append(body);
    return true;
}

} // namespace NtImageCodecs
