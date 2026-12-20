// MIT License - see LICENSE
#include "qimagecodecs_p.h"

#ifdef NT_HAVE_ZLIB
#include <zlib.h>
#endif

#include <algorithm>
#include <cstring>
#include <limits>
#include <vector>

// TIFF, from the TIFF 6.0 specification and Adobe's technical notes on Deflate compression and the predictor.

namespace NtImageCodecs {

namespace {

constexpr quint16 kTagImageWidth = 256;
constexpr quint16 kTagImageLength = 257;
constexpr quint16 kTagBitsPerSample = 258;
constexpr quint16 kTagCompression = 259;
constexpr quint16 kTagPhotometric = 262;
constexpr quint16 kTagStripOffsets = 273;
constexpr quint16 kTagSamplesPerPixel = 277;
constexpr quint16 kTagRowsPerStrip = 278;
constexpr quint16 kTagStripByteCounts = 279;
constexpr quint16 kTagXResolution = 282;
constexpr quint16 kTagYResolution = 283;
constexpr quint16 kTagPlanarConfiguration = 284;
constexpr quint16 kTagResolutionUnit = 296;
constexpr quint16 kTagPredictor = 317;
constexpr quint16 kTagColorMap = 320;
constexpr quint16 kTagTileWidth = 322;
constexpr quint16 kTagTileLength = 323;
constexpr quint16 kTagTileOffsets = 324;
constexpr quint16 kTagTileByteCounts = 325;
constexpr quint16 kTagInkSet = 332;
constexpr quint16 kTagExtraSamples = 338;
constexpr quint16 kTagSampleFormat = 339;

constexpr quint32 kCompressionNone = 1;
constexpr quint32 kCompressionLzw = 5;
constexpr quint32 kCompressionDeflate = 8;
constexpr quint32 kCompressionPackBits = 32773;
constexpr quint32 kCompressionDeflateOld = 32946;

constexpr quint32 kPhotometricMinIsWhite = 0;
constexpr quint32 kPhotometricMinIsBlack = 1;
constexpr quint32 kPhotometricRgb = 2;
constexpr quint32 kPhotometricPalette = 3;
constexpr quint32 kPhotometricSeparated = 5;

constexpr quint16 kTypeShort = 3;
constexpr quint16 kTypeLong = 4;
constexpr quint16 kTypeRational = 5;

constexpr int kLzwClear = 256;
constexpr int kLzwEnd = 257;
constexpr int kLzwFirst = 258;

// At most this many images (IFDs) are read from one file.
constexpr std::size_t kMaxPages = 4096;
// At most this many values are read from one entry; enough for the strips of the largest allowed image.
constexpr std::size_t kMaxValues = kMaxPixels;

// The file's bytes and byte order.
struct Source {
    const uchar *data = nullptr;
    std::size_t size = 0;
    bool bigEndian = false;

    // True if the \a n bytes at \a offset are in the data.
    bool has(quint64 offset, quint64 n) const { return offset <= size && n <= size - offset; }
    // The 16-bit value at \a offset, which the caller has checked.
    quint16 u16(std::size_t offset) const { return bigEndian ? be16(data + offset) : le16(data + offset); }
    // The 32-bit value at \a offset, which the caller has checked.
    quint32 u32(std::size_t offset) const { return bigEndian ? be32(data + offset) : le32(data + offset); }
};

// One entry of an image file directory.
struct Entry {
    quint16 tag = 0;
    quint16 type = 0;
    quint32 count = 0;
    std::size_t valueOffset = 0; // where the values are: in the entry, or elsewhere in the file
};

// An image file directory: the tags of one image, and where the next directory is.
struct Directory {
    std::vector<Entry> entries;
    quint32 next = 0;

    // The entry for \a tag, or null.
    const Entry *find(quint16 tag) const {
        for (const Entry &e : entries) {
            if (e.tag == tag)
                return &e;
        }
        return nullptr;
    }
};

// The size of one value of the field type \a type, or 0 for an unknown type.
std::size_t typeSize(quint16 type) {
    switch (type) {
    case 1: // BYTE
    case 2: // ASCII
    case 6: // SBYTE
    case 7: // UNDEFINED
        return 1;
    case 3: // SHORT
    case 8: // SSHORT
        return 2;
    case 4:  // LONG
    case 9:  // SLONG
    case 11: // FLOAT
        return 4;
    case 5:  // RATIONAL
    case 10: // SRATIONAL
    case 12: // DOUBLE
        return 8;
    default:
        return 0;
    }
}

// Reads the directory at \a offset into \a dir; false if it leaves the data.
bool readDirectory(const Source &src, quint32 offset, Directory *dir) {
    if (!src.has(offset, 2))
        return false;
    const std::size_t count = src.u16(offset);
    if (!src.has(static_cast<quint64>(offset) + 2, count * 12 + 4))
        return false;
    dir->entries.clear();
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t pos = offset + 2 + i * 12;
        Entry e;
        e.tag = src.u16(pos);
        e.type = src.u16(pos + 2);
        e.count = src.u32(pos + 4);
        const std::size_t unit = typeSize(e.type);
        if (unit == 0)
            continue; // a type this reader does not know: skip the entry
        const quint64 bytes = static_cast<quint64>(unit) * e.count;
        e.valueOffset = bytes <= 4 ? pos + 8 : src.u32(pos + 8);
        dir->entries.push_back(e);
    }
    dir->next = src.u32(offset + 2 + count * 12);
    return true;
}

// Reads the values of \a e, which must be BYTE, SHORT or LONG, into \a out; false if it has another type, more than
// \a maxCount values or leaves the data.
bool readValues(const Source &src, const Entry &e, std::vector<quint32> *out, std::size_t maxCount = kMaxValues) {
    const std::size_t unit = typeSize(e.type);
    if ((e.type != 1 && e.type != kTypeShort && e.type != kTypeLong) || e.count > maxCount ||
        !src.has(e.valueOffset, static_cast<quint64>(unit) * e.count))
        return false;
    out->resize(e.count);
    for (std::size_t i = 0; i < e.count; ++i) {
        const std::size_t pos = e.valueOffset + i * unit;
        (*out)[i] = e.type == 1 ? src.data[pos] : e.type == kTypeShort ? src.u16(pos) : src.u32(pos);
    }
    return true;
}

// The single value of the tag \a tag in \a dir, or \a fallback if it is not there; clears \a ok if it is malformed.
quint32 valueOf(const Source &src, const Directory &dir, quint16 tag, quint32 fallback, bool *ok) {
    const Entry *e = dir.find(tag);
    if (!e)
        return fallback;
    std::vector<quint32> v;
    if (!readValues(src, *e, &v, 1) || v.empty()) {
        *ok = false;
        return fallback;
    }
    return v[0];
}

// Unpacks PackBits data into \a expected bytes at \a out; false if it gives fewer.
bool unpackBits(const uchar *in, std::size_t n, uchar *out, std::size_t expected) {
    std::size_t i = 0;
    std::size_t o = 0;
    while (o < expected && i < n) {
        // The header byte is a signed count: 0..127 copies, -127..-1 repeats, -128 does nothing.
        const uchar header = in[i++];
        const int c = header < 128 ? static_cast<int>(header) : static_cast<int>(header) - 256;
        if (c >= 0) {
            const std::size_t len = static_cast<std::size_t>(c) + 1;
            if (len > n - i)
                return false;
            const std::size_t copy = std::min(len, expected - o);
            std::memcpy(out + o, in + i, copy);
            o += copy;
            i += len;
        } else if (c != -128) {
            if (i >= n)
                return false;
            const std::size_t len = std::min(static_cast<std::size_t>(1 - c), expected - o);
            std::memset(out + o, in[i++], len);
            o += len;
        }
    }
    return o == expected;
}

// Decodes TIFF LZW data (codes of 9 to 12 bits, most significant bit first, widened one code early) into
// \a expected bytes at \a out; false if it gives fewer or is malformed.
bool unpackLzw(const uchar *in, std::size_t n, uchar *out, std::size_t expected) {
    if (n >= 2 && in[0] == 0 && (in[1] & 1))
        return false; // the old, bit-reversed variant
    std::vector<quint16> prefix(4096);
    std::vector<uchar> suffix(4096);
    std::vector<uchar> first(4096);
    std::vector<quint16> length(4096);
    for (int c = 0; c < 256; ++c) {
        suffix[static_cast<std::size_t>(c)] = static_cast<uchar>(c);
        first[static_cast<std::size_t>(c)] = static_cast<uchar>(c);
        length[static_cast<std::size_t>(c)] = 1;
    }
    std::size_t i = 0;
    quint32 bits = 0;
    int bitCount = 0;
    int width = 9;
    int nextCode = kLzwFirst;
    int old = -1;
    std::size_t o = 0;

    // Reads the next code, or returns -1 at the end of the data.
    auto readCode = [&]() -> int {
        while (bitCount < width) {
            if (i >= n)
                return -1;
            bits = (bits << 8) | in[i++];
            bitCount += 8;
        }
        bitCount -= width;
        return static_cast<int>((bits >> bitCount) & ((1u << width) - 1));
    };
    // Writes the string of \a code, as much of it as fits.
    auto output = [&](int code) {
        const std::size_t len = length[static_cast<std::size_t>(code)];
        std::size_t pos = o + len;
        int c = code;
        for (std::size_t k = 0; k < len; ++k) {
            --pos;
            if (pos < expected)
                out[pos] = suffix[static_cast<std::size_t>(c)];
            c = prefix[static_cast<std::size_t>(c)];
        }
        o = std::min(o + len, expected);
    };
    // Adds the string of \a code followed by \a c to the table.
    auto add = [&](int code, uchar c) {
        if (nextCode >= 4096)
            return;
        const std::size_t e = static_cast<std::size_t>(nextCode);
        prefix[e] = static_cast<quint16>(code);
        suffix[e] = c;
        first[e] = first[static_cast<std::size_t>(code)];
        length[e] = static_cast<quint16>(length[static_cast<std::size_t>(code)] + 1);
        ++nextCode;
        if (nextCode + 1 >= (1 << width) && width < 12)
            ++width;
    };

    while (o < expected) {
        const int code = readCode();
        if (code < 0 || code == kLzwEnd)
            break;
        if (code == kLzwClear) {
            width = 9;
            nextCode = kLzwFirst;
            old = -1;
            continue;
        }
        if (old < 0) {
            if (code >= 256)
                return false;
            output(code);
        } else if (code < nextCode) {
            output(code);
            add(old, first[static_cast<std::size_t>(code)]);
        } else if (code == nextCode) {
            add(old, first[static_cast<std::size_t>(old)]);
            output(code);
        } else {
            return false;
        }
        old = code;
    }
    return o == expected;
}

#ifdef NT_HAVE_ZLIB
// Inflates zlib data into \a expected bytes at \a out; false if it gives fewer.
bool unpackDeflate(const uchar *in, std::size_t n, uchar *out, std::size_t expected) {
    if (expected > std::numeric_limits<uInt>::max())
        return false;
    z_stream zs;
    std::memset(&zs, 0, sizeof(zs));
    if (inflateInit(&zs) != Z_OK)
        return false;
    zs.next_in = const_cast<Bytef *>(in);
    zs.avail_in = static_cast<uInt>(std::min<std::size_t>(n, std::numeric_limits<uInt>::max()));
    zs.next_out = out;
    zs.avail_out = static_cast<uInt>(expected);
    for (;;) {
        const int rc = inflate(&zs, Z_NO_FLUSH);
        if (rc != Z_OK || zs.avail_out == 0)
            break;
    }
    const bool ok = zs.total_out == expected;
    inflateEnd(&zs);
    return ok;
}
#endif

// Undoes horizontal differencing on \a rows rows of \a rowBytes bytes, with \a stride samples per pixel of \a bps bits.
void undoPredictor(uchar *chunk, std::size_t rows, std::size_t rowBytes, std::size_t stride, quint32 bps,
                   bool bigEndian) {
    for (std::size_t r = 0; r < rows; ++r) {
        uchar *row = chunk + r * rowBytes;
        if (bps == 8) {
            for (std::size_t k = stride; k < rowBytes; ++k)
                row[k] = static_cast<uchar>(row[k] + row[k - stride]);
        } else {
            const std::size_t samples = rowBytes / 2;
            for (std::size_t k = stride; k < samples; ++k) {
                uchar *p = row + 2 * k;
                const uchar *q = row + 2 * (k - stride);
                const quint16 sum =
                    static_cast<quint16>((bigEndian ? be16(p) : le16(p)) + (bigEndian ? be16(q) : le16(q)));
                p[bigEndian ? 0 : 1] = static_cast<uchar>(sum >> 8);
                p[bigEndian ? 1 : 0] = static_cast<uchar>(sum);
            }
        }
    }
}

// The sample with index \a index in \a row, of \a bps bits.
quint32 sampleAt(const uchar *row, std::size_t index, quint32 bps, bool bigEndian) {
    switch (bps) {
    case 8:
        return row[index];
    case 16:
        return bigEndian ? be16(row + 2 * index) : le16(row + 2 * index);
    default: {
        const std::size_t bit = index * bps;
        return (static_cast<quint32>(row[bit >> 3]) >> (8 - bps - (bit & 7))) & ((1u << bps) - 1);
    }
    }
}

// The sample \a v of \a bps bits scaled to 8 bits.
int to8(quint32 v, quint32 bps) {
    if (bps == 8)
        return static_cast<int>(v);
    if (bps == 16)
        return static_cast<int>((v * 255 + 32767) / 65535);
    return static_cast<int>(v * 255 / ((1u << bps) - 1));
}

// The largest number of bytes that \a n bytes compressed with \a compression can expand to.
quint64 maxExpansion(quint64 n, quint32 compression) {
    switch (compression) {
    case kCompressionNone:
        return n;
    case kCompressionPackBits:
        return n * 64;
    default:
        return n * 1400; // LZW and Deflate expand at most about 1365 and 1032 times
    }
}

// Decodes the image that \a dir describes, or returns a null image.
QImage decodeImage(const Source &src, const Directory &dir) {
    bool ok = true;
    const quint32 width = valueOf(src, dir, kTagImageWidth, 0, &ok);
    const quint32 height = valueOf(src, dir, kTagImageLength, 0, &ok);
    const quint32 spp = valueOf(src, dir, kTagSamplesPerPixel, 1, &ok);
    const quint32 compression = valueOf(src, dir, kTagCompression, kCompressionNone, &ok);
    const quint32 photometric =
        valueOf(src, dir, kTagPhotometric, spp >= 3 ? kPhotometricRgb : kPhotometricMinIsBlack, &ok);
    const quint32 planar = valueOf(src, dir, kTagPlanarConfiguration, 1, &ok);
    const quint32 predictor = valueOf(src, dir, kTagPredictor, 1, &ok);
    const quint32 inkSet = valueOf(src, dir, kTagInkSet, 1, &ok);
    if (!ok || !sizeAllowed(width, height) || spp < 1 || spp > 8 || (planar != 1 && planar != 2))
        return QImage();

    // Every sample has the same number of bits and is an unsigned integer.
    quint32 bps = 1;
    std::vector<quint32> values;
    if (const Entry *e = dir.find(kTagBitsPerSample)) {
        if (!readValues(src, *e, &values, 16) || values.empty())
            return QImage();
        bps = values[0];
        for (quint32 v : values) {
            if (v != bps)
                return QImage();
        }
    }
    if (const Entry *e = dir.find(kTagSampleFormat)) {
        if (!readValues(src, *e, &values, 16))
            return QImage();
        for (quint32 v : values) {
            if (v != 1)
                return QImage();
        }
    }

    quint32 colorSamples = 0;
    switch (photometric) {
    case kPhotometricMinIsWhite:
    case kPhotometricMinIsBlack:
        colorSamples = 1;
        if (bps != 1 && bps != 2 && bps != 4 && bps != 8 && bps != 16)
            return QImage();
        break;
    case kPhotometricRgb:
        colorSamples = 3;
        if (bps != 8 && bps != 16)
            return QImage();
        break;
    case kPhotometricPalette:
        colorSamples = 1;
        if (bps != 1 && bps != 2 && bps != 4 && bps != 8)
            return QImage();
        break;
    case kPhotometricSeparated:
        colorSamples = 4;
        if ((bps != 8 && bps != 16) || inkSet != 1)
            return QImage();
        break;
    default:
        return QImage();
    }
    if (spp < colorSamples)
        return QImage();
    if (predictor != 1 && !(predictor == 2 && (bps == 8 || bps == 16)))
        return QImage();
    if (compression != kCompressionNone && compression != kCompressionPackBits && compression != kCompressionLzw &&
        compression != kCompressionDeflate && compression != kCompressionDeflateOld)
        return QImage();
#ifndef NT_HAVE_ZLIB
    if (compression == kCompressionDeflate || compression == kCompressionDeflateOld)
        return QImage();
#endif

    // An extra sample right after the colour is alpha if ExtraSamples says so.
    int alpha = 0; // 0: none, 1: associated (premultiplied), 2: unassociated
    if (spp > colorSamples) {
        if (const Entry *e = dir.find(kTagExtraSamples)) {
            if (!readValues(src, *e, &values, 16))
                return QImage();
            if (!values.empty() && (values[0] == 1 || values[0] == 2))
                alpha = static_cast<int>(values[0]);
        }
    }

    std::vector<QRgb> palette;
    if (photometric == kPhotometricPalette) {
        const std::size_t n = std::size_t{1} << bps;
        const Entry *e = dir.find(kTagColorMap);
        if (!e || !readValues(src, *e, &values, 3 * 256) || values.size() < 3 * n)
            return QImage();
        for (std::size_t k = 0; k < n; ++k)
            palette.push_back(qRgb(to8(values[k], 16), to8(values[n + k], 16), to8(values[2 * n + k], 16)));
    }

    // The samples are decoded into planes: one for chunky data, one per sample for planar data.
    const std::size_t planes = planar == 2 ? spp : 1;
    const std::size_t stride = planar == 2 ? 1 : spp; // samples per pixel within a plane
    const std::size_t w = width;
    const std::size_t h = height;
    const std::size_t planeRowBytes = (w * stride * bps + 7) / 8;

    const bool tiled = dir.find(kTagTileWidth) != nullptr;
    std::size_t chunkWidth = w;
    std::size_t chunkHeight = 0;
    std::size_t across = 1;
    std::size_t down = 0;
    std::vector<quint32> offsets;
    std::vector<quint32> counts;
    if (tiled) {
        chunkWidth = valueOf(src, dir, kTagTileWidth, 0, &ok);
        chunkHeight = valueOf(src, dir, kTagTileLength, 0, &ok);
        if (!ok || chunkWidth == 0 || chunkHeight == 0 ||
            !sizeAllowed(static_cast<qint64>(chunkWidth), static_cast<qint64>(chunkHeight)) ||
            (chunkWidth * stride * bps) % 8 != 0)
            return QImage();
        across = (w + chunkWidth - 1) / chunkWidth;
        down = (h + chunkHeight - 1) / chunkHeight;
        const Entry *eo = dir.find(kTagTileOffsets);
        const Entry *ec = dir.find(kTagTileByteCounts);
        if (!eo || !ec || !readValues(src, *eo, &offsets) || !readValues(src, *ec, &counts))
            return QImage();
    } else {
        chunkHeight = std::min<std::size_t>(valueOf(src, dir, kTagRowsPerStrip, 0xffffffffu, &ok), h);
        if (!ok || chunkHeight == 0)
            return QImage();
        down = (h + chunkHeight - 1) / chunkHeight;
        const Entry *eo = dir.find(kTagStripOffsets);
        if (!eo || !readValues(src, *eo, &offsets))
            return QImage();
        if (const Entry *ec = dir.find(kTagStripByteCounts)) {
            if (!readValues(src, *ec, &counts))
                return QImage();
        } else if (compression == kCompressionNone) {
            counts.assign(offsets.size(), static_cast<quint32>(std::min<std::size_t>(
                                              chunkHeight * planeRowBytes, std::numeric_limits<quint32>::max())));
        } else {
            return QImage();
        }
    }
    const std::size_t chunks = across * down * planes;
    if (offsets.size() < chunks || counts.size() < chunks)
        return QImage();

    // The data must be there, and be able to hold the image, before the buffers are allocated.
    const std::size_t chunkRowBytes = (chunkWidth * stride * bps + 7) / 8;
    quint64 available = 0;
    for (std::size_t k = 0; k < chunks; ++k) {
        if (!src.has(offsets[k], counts[k]))
            return QImage();
        available += maxExpansion(counts[k], compression);
    }
    const quint64 needed = static_cast<quint64>(planes) * h * planeRowBytes;
    if (available < needed)
        return QImage();

    std::vector<uchar> buffer(planes * h * planeRowBytes, 0);
    std::vector<uchar> chunk;
    for (std::size_t k = 0; k < chunks; ++k) {
        const std::size_t plane = k / (across * down);
        const std::size_t index = k % (across * down);
        const std::size_t tx = index % across;
        const std::size_t ty = index / across;
        const std::size_t top = ty * chunkHeight;
        const std::size_t rows = tiled ? chunkHeight : std::min(chunkHeight, h - top);
        const std::size_t expected = rows * chunkRowBytes;
        const uchar *in = src.data + offsets[k];
        const std::size_t n = counts[k];
        if (maxExpansion(n, compression) < expected)
            return QImage(); // a large tile with little data
        chunk.assign(expected, 0);
        bool decoded = false;
        switch (compression) {
        case kCompressionNone:
            decoded = n >= expected;
            if (decoded)
                std::memcpy(chunk.data(), in, expected);
            break;
        case kCompressionPackBits:
            decoded = unpackBits(in, n, chunk.data(), expected);
            break;
        case kCompressionLzw:
            decoded = unpackLzw(in, n, chunk.data(), expected);
            break;
#ifdef NT_HAVE_ZLIB
        case kCompressionDeflate:
        case kCompressionDeflateOld:
            decoded = unpackDeflate(in, n, chunk.data(), expected);
            break;
#endif
        default:
            break;
        }
        if (!decoded)
            return QImage();
        if (predictor == 2)
            undoPredictor(chunk.data(), rows, chunkRowBytes, stride, bps, src.bigEndian);

        const std::size_t left = tx * chunkWidth * stride * bps / 8;
        const std::size_t copy = std::min(chunkRowBytes, planeRowBytes - left);
        for (std::size_t r = 0; r < rows && top + r < h; ++r)
            std::memcpy(buffer.data() + (plane * h + top + r) * planeRowBytes + left, chunk.data() + r * chunkRowBytes,
                        copy);
    }

    QImage image(static_cast<int>(width), static_cast<int>(height),
                 alpha == 1   ? QImage::Format_ARGB32_Premultiplied
                 : alpha == 2 ? QImage::Format_ARGB32
                              : QImage::Format_RGB32);
    if (image.isNull())
        return QImage();
    int s[5] = {0, 0, 0, 0, 255};
    for (std::size_t y = 0; y < h; ++y) {
        QRgb *dst = reinterpret_cast<QRgb *>(image.scanLine(static_cast<int>(y)));
        for (std::size_t x = 0; x < w; ++x) {
            const std::size_t used = colorSamples + (alpha ? 1 : 0);
            quint32 raw = 0;
            for (std::size_t c = 0; c < used; ++c) {
                const std::size_t plane = planar == 2 ? c : 0;
                const uchar *row = buffer.data() + (plane * h + y) * planeRowBytes;
                raw = sampleAt(row, planar == 2 ? x : x * stride + c, bps, src.bigEndian);
                s[c] = to8(raw, bps);
                if (c == 0 && photometric == kPhotometricPalette)
                    s[0] = static_cast<int>(raw);
            }
            const int a = alpha ? s[colorSamples] : 255;
            int r = 0;
            int g = 0;
            int b = 0;
            switch (photometric) {
            case kPhotometricMinIsWhite:
                r = g = b = 255 - s[0];
                break;
            case kPhotometricMinIsBlack:
                r = g = b = s[0];
                break;
            case kPhotometricPalette: {
                const QRgb c = static_cast<std::size_t>(s[0]) < palette.size() ? palette[static_cast<std::size_t>(s[0])]
                                                                               : qRgb(0, 0, 0);
                r = qRed(c);
                g = qGreen(c);
                b = qBlue(c);
                break;
            }
            case kPhotometricRgb:
                r = s[0];
                g = s[1];
                b = s[2];
                break;
            default: // CMYK
                r = ((255 - s[0]) * (255 - s[3]) + 127) / 255;
                g = ((255 - s[1]) * (255 - s[3]) + 127) / 255;
                b = ((255 - s[2]) * (255 - s[3]) + 127) / 255;
                break;
            }
            if (alpha == 1) {
                r = std::min(r, a);
                g = std::min(g, a);
                b = std::min(b, a);
            }
            dst[x] = qRgba(r, g, b, a);
        }
    }
    return image;
}

// Reads the header of \a data into \a src and returns the offset of the first directory, or 0 if it is not TIFF.
quint32 openTiff(const uchar *data, std::size_t size, Source *src) {
    if (!probeTiff(data, size))
        return 0;
    src->data = data;
    src->size = size;
    src->bigEndian = data[0] == 'M';
    return src->u32(4);
}

void putLe16(QByteArray *out, quint32 v) {
    const char bytes[2] = {static_cast<char>(v), static_cast<char>(v >> 8)};
    out->append(bytes, 2);
}

void putLe32(QByteArray *out, quint32 v) {
    putLe16(out, v & 0xffff);
    putLe16(out, v >> 16);
}

// Writes TIFF LZW codes: 9 to 12 bits, most significant bit first, widened one code early.
class LzwEncoder {
public:
    // Appends the LZW encoding of the \a n bytes at \a in, from a clear code to an end code, to \a out.
    void encode(const uchar *in, std::size_t n, QByteArray *out) {
        m_out = out;
        m_bits = 0;
        m_bitCount = 0;
        reset();
        put(kLzwClear);
        m_sinceClear = 0;
        if (n > 0) {
            int w = in[0];
            for (std::size_t k = 1; k < n; ++k) {
                const uchar c = in[k];
                const quint32 key = (static_cast<quint32>(w) << 8) | c;
                const int found = lookup(key);
                if (found >= 0) {
                    w = found;
                    continue;
                }
                put(w);
                insert(key, m_nextCode++);
                if (m_nextCode >= (1 << m_width) && m_width < 12)
                    ++m_width;
                if (m_nextCode >= 4093) {
                    put(kLzwClear);
                    reset();
                }
                w = c;
            }
            // Unless it is the first code after a clear, the decoder adds an entry when it reads the last code, and
            // may widen the end code.
            const bool decoderAdds = m_sinceClear > 0;
            put(w);
            if (decoderAdds && m_nextCode + 1 >= (1 << m_width) && m_width < 12)
                ++m_width;
        }
        put(kLzwEnd);
        if (m_bitCount > 0)
            m_out->append(static_cast<char>((m_bits << (8 - m_bitCount)) & 0xff));
    }

private:
    static constexpr std::size_t kHashSize = 8192;

    // Empties the table.
    void reset() {
        m_sinceClear = 0;
        m_keys.assign(kHashSize, 0xffffffffu);
        m_codes.assign(kHashSize, 0);
        m_nextCode = kLzwFirst;
        m_width = 9;
    }
    // The slot for \a key: where it is, or the empty one where it goes.
    std::size_t slot(quint32 key) const {
        std::size_t h = (key * 2654435761u) & (kHashSize - 1);
        while (m_keys[h] != 0xffffffffu && m_keys[h] != key)
            h = (h + 1) & (kHashSize - 1);
        return h;
    }
    // The code of the string \a key (a code and a byte), or -1.
    int lookup(quint32 key) const {
        const std::size_t h = slot(key);
        return m_keys[h] == key ? m_codes[h] : -1;
    }
    // Gives the string \a key the code \a code.
    void insert(quint32 key, int code) {
        const std::size_t h = slot(key);
        m_keys[h] = key;
        m_codes[h] = static_cast<quint16>(code);
    }
    // Writes \a code in the current width.
    void put(int code) {
        ++m_sinceClear;
        m_bits = (m_bits << m_width) | static_cast<quint32>(code);
        m_bitCount += m_width;
        while (m_bitCount >= 8) {
            m_bitCount -= 8;
            m_out->append(static_cast<char>((m_bits >> m_bitCount) & 0xff));
        }
    }

    QByteArray *m_out = nullptr;
    quint32 m_bits = 0;
    int m_bitCount = 0;
    int m_width = 9;
    int m_nextCode = kLzwFirst;
    int m_sinceClear = 0; // codes written since the table was emptied
    std::vector<quint32> m_keys;
    std::vector<quint16> m_codes;
};

// One entry of the directory that writeTiff() writes; \a value is the value or the offset of the values.
struct OutEntry {
    quint16 tag;
    quint16 type;
    quint32 count;
    quint32 value;
};

} // namespace

bool probeTiff(const uchar *data, std::size_t size) {
    return size >= 8 && ((data[0] == 'I' && data[1] == 'I' && data[2] == 42 && data[3] == 0) ||
                         (data[0] == 'M' && data[1] == 'M' && data[2] == 0 && data[3] == 42));
}

QImage readTiff(const uchar *data, std::size_t size) {
    Source src;
    const quint32 offset = openTiff(data, size, &src);
    Directory dir;
    if (offset == 0 || !readDirectory(src, offset, &dir))
        return QImage();
    return decodeImage(src, dir);
}

bool readTiffFrames(const uchar *data, std::size_t size, QList<Frame> *frames, int *loopCount) {
    frames->clear();
    if (loopCount)
        *loopCount = 0;
    Source src;
    quint32 offset = openTiff(data, size, &src);
    std::vector<quint32> seen;
    Directory dir;
    while (offset != 0 && seen.size() < kMaxPages) {
        if (std::find(seen.begin(), seen.end(), offset) != seen.end())
            break; // the directories loop
        seen.push_back(offset);
        if (!readDirectory(src, offset, &dir))
            break;
        QImage image = decodeImage(src, dir);
        if (image.isNull())
            break;
        Frame frame;
        frame.image = image;
        frames->append(frame);
        offset = dir.next;
    }
    return !frames->isEmpty();
}

bool writeTiff(const QImage &image, QByteArray *out, int quality) {
    (void)quality;
    if (image.isNull())
        return false;
    const bool alpha = image.hasAlphaChannel();
    const std::size_t channels = alpha ? 4 : 3;
    const std::size_t width = static_cast<std::size_t>(image.width());
    const std::size_t height = static_cast<std::size_t>(image.height());
    const std::size_t rowBytes = width * channels;
    const std::size_t rowsPerStrip = std::max<std::size_t>(1, 65536 / rowBytes);
    const std::size_t strips = (height + rowsPerStrip - 1) / rowsPerStrip;

    out->clear();
    out->append("II", 2);
    putLe16(out, 42);
    putLe32(out, 0); // the directory offset, set at the end

    std::vector<quint32> offsets;
    std::vector<quint32> counts;
    std::vector<uchar> raw;
    LzwEncoder encoder;
    for (std::size_t strip = 0; strip < strips; ++strip) {
        const std::size_t top = strip * rowsPerStrip;
        const std::size_t rows = std::min(rowsPerStrip, height - top);
        raw.resize(rows * rowBytes);
        for (std::size_t r = 0; r < rows; ++r) {
            const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(static_cast<int>(top + r)));
            uchar *dst = raw.data() + r * rowBytes;
            for (std::size_t x = 0; x < width; ++x) {
                QRgb px = line[x];
                if (image.format() == QImage::Format_ARGB32_Premultiplied)
                    px = qUnpremultiply(px);
                dst[x * channels] = static_cast<uchar>(qRed(px));
                dst[x * channels + 1] = static_cast<uchar>(qGreen(px));
                dst[x * channels + 2] = static_cast<uchar>(qBlue(px));
                if (alpha)
                    dst[x * channels + 3] = static_cast<uchar>(qAlpha(px));
            }
        }
        const std::size_t start = static_cast<std::size_t>(out->size());
        if (start > std::numeric_limits<quint32>::max())
            return false;
        encoder.encode(raw.data(), raw.size(), out);
        offsets.push_back(static_cast<quint32>(start));
        counts.push_back(static_cast<quint32>(static_cast<std::size_t>(out->size()) - start));
        if (out->size() & 1)
            out->append('\0'); // values and directories start on a word boundary
    }

    // The values that do not fit in their entries come before the directory.
    auto here = [out] { return static_cast<quint32>(out->size()); };
    const quint32 bitsAt = here();
    for (std::size_t c = 0; c < channels; ++c)
        putLe16(out, 8);
    quint32 offsetsAt = offsets[0];
    quint32 countsAt = counts[0];
    if (strips > 1) {
        offsetsAt = here();
        for (quint32 v : offsets)
            putLe32(out, v);
        countsAt = here();
        for (quint32 v : counts)
            putLe32(out, v);
    }
    const quint32 resolutionAt = here();
    putLe32(out, 72);
    putLe32(out, 1);
    if (static_cast<quint64>(out->size()) + 2 + 14 * 12 + 4 > std::numeric_limits<quint32>::max())
        return false;

    const quint32 n = static_cast<quint32>(strips);
    const std::vector<OutEntry> entries = {
        {kTagImageWidth, kTypeLong, 1, static_cast<quint32>(width)},
        {kTagImageLength, kTypeLong, 1, static_cast<quint32>(height)},
        {kTagBitsPerSample, kTypeShort, static_cast<quint32>(channels), bitsAt},
        {kTagCompression, kTypeShort, 1, kCompressionLzw},
        {kTagPhotometric, kTypeShort, 1, kPhotometricRgb},
        {kTagStripOffsets, kTypeLong, n, offsetsAt},
        {kTagSamplesPerPixel, kTypeShort, 1, static_cast<quint32>(channels)},
        {kTagRowsPerStrip, kTypeLong, 1, static_cast<quint32>(rowsPerStrip)},
        {kTagStripByteCounts, kTypeLong, n, countsAt},
        {kTagXResolution, kTypeRational, 1, resolutionAt},
        {kTagYResolution, kTypeRational, 1, resolutionAt},
        {kTagPlanarConfiguration, kTypeShort, 1, 1},
        {kTagResolutionUnit, kTypeShort, 1, 2},
        {kTagExtraSamples, kTypeShort, 1, 2},
    };
    const quint32 directoryAt = here();
    const std::size_t used = alpha ? entries.size() : entries.size() - 1;
    putLe16(out, static_cast<quint32>(used));
    for (std::size_t k = 0; k < used; ++k) {
        const OutEntry &e = entries[k];
        putLe16(out, e.tag);
        putLe16(out, e.type);
        putLe32(out, e.count);
        if (e.type == kTypeShort && e.count == 1) {
            putLe16(out, e.value);
            putLe16(out, 0);
        } else {
            putLe32(out, e.value);
        }
    }
    putLe32(out, 0); // no next directory
    uchar *header = reinterpret_cast<uchar *>(out->data());
    for (int k = 0; k < 4; ++k)
        header[4 + k] = static_cast<uchar>(directoryAt >> (8 * k));
    return true;
}

} // namespace NtImageCodecs
