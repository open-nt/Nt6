// MIT License - see LICENSE
#include "qimagecodecs_p.h"

#include <algorithm>
#include <cstring>
#include <vector>

// GIF (87a and 89a), read as the GIF89a specification describes it. There is no writer, as in Qt.
namespace NtImageCodecs {

namespace {

constexpr unsigned kMaxCodes = 4096; // LZW codes are at most 12 bits
constexpr unsigned kNoCode = 0xffff;

// Where the parser is in the file.
struct Cursor {
    const uchar *data;
    std::size_t size;
    std::size_t pos;

    // True if at least \a n bytes are left.
    bool has(std::size_t n) const { return pos <= size && size - pos >= n; }
};

// Skips a sequence of data sub-blocks up to and including its terminator. Returns false if the data ends first.
bool skipSubBlocks(Cursor &c) {
    while (c.has(1)) {
        const std::size_t length = c.data[c.pos++];
        if (length == 0)
            return true;
        if (!c.has(length)) {
            c.pos = c.size;
            return false;
        }
        c.pos += length;
    }
    return false;
}

// Reads a colour table of \a count RGB triplets into \a table. Returns false if the data ends first.
bool readColorTable(Cursor &c, std::size_t count, std::vector<QRgb> *table) {
    if (!c.has(count * 3))
        return false;
    table->clear();
    table->reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const uchar *e = c.data + c.pos + i * 3;
        table->push_back(qRgb(e[0], e[1], e[2]));
    }
    c.pos += count * 3;
    return true;
}

// Decodes the LZW-compressed sub-blocks at the cursor into at most \a count colour indices in \a out, and leaves the
// cursor after the sub-blocks' terminator. Returns the number of indices written; corrupt or truncated data stops
// the decoding early.
std::size_t decodeLzw(Cursor &c, unsigned minCodeSize, uchar *out, std::size_t count) {
    const unsigned clearCode = 1u << minCodeSize;
    const unsigned endCode = clearCode + 1;
    std::vector<quint16> prefix(kMaxCodes, 0);
    std::vector<uchar> suffix(kMaxCodes, 0);
    std::vector<uchar> stack(kMaxCodes + 1, 0);

    unsigned codeSize = minCodeSize + 1;
    unsigned next = clearCode + 2;
    unsigned previous = kNoCode;
    uchar first = 0;
    quint32 bits = 0;
    unsigned bitCount = 0;
    std::size_t blockLeft = 0;
    bool terminated = false; // the zero-length sub-block was read
    std::size_t written = 0;

    while (written < count) {
        bool exhausted = false;
        while (bitCount < codeSize) {
            if (blockLeft == 0) {
                if (!c.has(1)) {
                    exhausted = true;
                    break;
                }
                blockLeft = c.data[c.pos++];
                if (blockLeft == 0) {
                    terminated = true;
                    exhausted = true;
                    break;
                }
            }
            if (!c.has(1)) {
                exhausted = true;
                break;
            }
            bits |= static_cast<quint32>(c.data[c.pos++]) << bitCount;
            bitCount += 8;
            --blockLeft;
        }
        if (exhausted)
            break;

        const unsigned code = bits & ((1u << codeSize) - 1);
        bits >>= codeSize;
        bitCount -= codeSize;

        if (code == clearCode) {
            codeSize = minCodeSize + 1;
            next = clearCode + 2;
            previous = kNoCode;
            continue;
        }
        if (code == endCode)
            break;
        if (previous == kNoCode) {
            if (code >= clearCode)
                break; // corrupt: the first code after a clear must be a literal
            out[written++] = static_cast<uchar>(code);
            first = static_cast<uchar>(code);
            previous = code;
            continue;
        }

        std::size_t depth = 0;
        unsigned walk = code;
        if (code == next) {
            stack[depth++] = first;
            walk = previous;
        } else if (code > next) {
            break; // corrupt: a code that is not in the table yet
        }
        while (walk >= clearCode && depth < kMaxCodes) {
            stack[depth++] = suffix[walk];
            walk = prefix[walk];
        }
        first = static_cast<uchar>(walk);
        stack[depth++] = first;

        if (next < kMaxCodes) {
            prefix[next] = static_cast<quint16>(previous);
            suffix[next] = first;
            ++next;
            if (next == (1u << codeSize) && codeSize < 12)
                ++codeSize;
        }
        while (depth > 0 && written < count)
            out[written++] = stack[--depth];
        previous = code;
    }

    // Leave the cursor after the image data, whatever was left unread.
    if (!terminated) {
        c.pos += std::min(blockLeft, c.size - std::min(c.pos, c.size));
        skipSubBlocks(c);
    }
    return written;
}

// The row of the image that the \a index th row of an interlaced image's data is, for an image \a height rows high.
int interlacedRow(int index, int height) {
    // The four passes: every 8th row from 0, every 8th from 4, every 4th from 2, every 2nd from 1.
    static const int starts[4] = {0, 4, 2, 1};
    static const int steps[4] = {8, 8, 4, 2};
    for (int pass = 0; pass < 4; ++pass) {
        const int rows = height > starts[pass] ? (height - starts[pass] + steps[pass] - 1) / steps[pass] : 0;
        if (index < rows)
            return starts[pass] + index * steps[pass];
        index -= rows;
    }
    return -1;
}

// Decodes the frames of the GIF file \a data (all of them, or only the first if \a firstOnly), each composited onto
// the logical screen, into \a frames, and its loop count into \a loopCount. Returns false if no frame could be read.
bool decodeGif(const uchar *data, std::size_t size, bool firstOnly, QList<Frame> *frames, int *loopCount) {
    frames->clear();
    *loopCount = 0;
    if (!probeGif(data, size) || size < 13)
        return false;

    Cursor c{data, size, 6};
    qint64 screenWidth = le16(data + 6);
    qint64 screenHeight = le16(data + 8);
    const uchar screenFlags = data[10];
    c.pos = 13;
    std::vector<QRgb> globalTable;
    if ((screenFlags & 0x80) != 0 && !readColorTable(c, std::size_t(2) << (screenFlags & 7), &globalTable))
        return false;

    // The Graphic Control Extension that applies to the next image.
    unsigned disposal = 0;
    int delay = 0;
    int transparentIndex = -1;

    std::vector<QRgb> canvas;
    std::vector<QRgb> saved; // the canvas before a frame with disposal 3 ("restore to previous")
    std::vector<uchar> indices;
    std::vector<QRgb> localTable;
    bool anyTransparent = false;
    std::size_t pixelsSoFar = 0;

    while (c.has(1)) {
        const uchar introducer = c.data[c.pos++];
        if (introducer == 0x3b) // trailer
            break;
        if (introducer == 0x21) { // extension
            if (!c.has(1))
                break;
            const uchar label = c.data[c.pos++];
            if (label == 0xf9 && c.has(6) && c.data[c.pos] >= 4) {
                const uchar *b = c.data + c.pos + 1;
                disposal = (b[0] >> 2) & 7;
                delay = static_cast<int>(le16(b + 1)) * 10;
                transparentIndex = (b[0] & 1) != 0 ? b[3] : -1;
            } else if (label == 0xff && c.has(12) && c.data[c.pos] == 11 &&
                       (std::memcmp(c.data + c.pos + 1, "NETSCAPE2.0", 11) == 0 ||
                        std::memcmp(c.data + c.pos + 1, "ANIMEXTS1.0", 11) == 0)) {
                Cursor sub{c.data, c.size, c.pos + 12};
                if (sub.has(4) && sub.data[sub.pos] >= 3 && sub.data[sub.pos + 1] == 1) {
                    const int count = le16(sub.data + sub.pos + 2);
                    *loopCount = count == 0 ? -1 : count;
                }
            }
            if (!skipSubBlocks(c))
                break;
            continue;
        }
        if (introducer != 0x2c || !c.has(9)) // anything else: corrupt, keep what was read
            break;

        const uchar *d = c.data + c.pos;
        const qint64 left = le16(d);
        const qint64 top = le16(d + 2);
        const qint64 width = le16(d + 4);
        const qint64 height = le16(d + 6);
        const uchar flags = d[8];
        c.pos += 9;
        const std::vector<QRgb> *table = &globalTable;
        if ((flags & 0x80) != 0) {
            if (!readColorTable(c, std::size_t(2) << (flags & 7), &localTable))
                break;
            table = &localTable;
        }
        if (!c.has(1))
            break;
        const unsigned minCodeSize = c.data[c.pos++];
        if (minCodeSize < 1 || minCodeSize > 8 || !sizeAllowed(width, height))
            break;

        if (canvas.empty()) {
            // A file whose logical screen is empty takes the size of its first image.
            if (screenWidth == 0 || screenHeight == 0) {
                screenWidth = left + width;
                screenHeight = top + height;
            }
            if (!sizeAllowed(screenWidth, screenHeight))
                return false;
            canvas.assign(static_cast<std::size_t>(screenWidth) * static_cast<std::size_t>(screenHeight), 0);
        }
        // Keep the decoded frames within twice the memory of the largest single image.
        pixelsSoFar += canvas.size();
        if (pixelsSoFar > 2 * kMaxPixels)
            break;

        const std::size_t count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
        indices.assign(count, 0);
        const std::size_t decoded = decodeLzw(c, minCodeSize, indices.data(), count);

        if (disposal == 3)
            saved = canvas;
        const bool interlaced = (flags & 0x40) != 0;
        const int w = static_cast<int>(width);
        const int h = static_cast<int>(height);
        const std::size_t sw = static_cast<std::size_t>(screenWidth);
        for (int row = 0; row < h; ++row) {
            const std::size_t rowStart = static_cast<std::size_t>(row) * static_cast<std::size_t>(w);
            if (rowStart >= decoded)
                break;
            const int y = interlaced ? interlacedRow(row, h) : row;
            const qint64 screenY = top + y;
            if (y < 0 || screenY >= screenHeight)
                continue;
            QRgb *dst = canvas.data() + static_cast<std::size_t>(screenY) * sw;
            const std::size_t end = std::min(decoded - rowStart, static_cast<std::size_t>(w));
            for (std::size_t x = 0; x < end; ++x) {
                const qint64 screenX = left + static_cast<qint64>(x);
                if (screenX >= screenWidth)
                    break;
                const int index = indices[rowStart + x];
                if (index == transparentIndex)
                    continue;
                dst[screenX] = static_cast<std::size_t>(index) < table->size()
                                   ? (*table)[static_cast<std::size_t>(index)]
                                   : qRgb(0, 0, 0);
            }
        }

        QImage image(static_cast<int>(screenWidth), static_cast<int>(screenHeight), QImage::Format_ARGB32);
        if (image.isNull())
            return false;
        for (int y = 0; y < image.height(); ++y) {
            const QRgb *src = canvas.data() + static_cast<std::size_t>(y) * sw;
            std::memcpy(image.scanLine(y), src, sw * sizeof(QRgb));
            if (!anyTransparent)
                anyTransparent = std::any_of(src, src + sw, [](QRgb p) { return qAlpha(p) != 255; });
        }
        frames->append(Frame{image, delay});

        // Dispose of the frame as its Graphic Control Extension asks, before the next one.
        if (disposal == 2) {
            // "Restore to background": the frame's area becomes transparent, as browsers do it.
            const qint64 x0 = std::min(left, screenWidth);
            const qint64 x1 = std::min(left + width, screenWidth);
            const qint64 y1 = std::min(top + height, screenHeight);
            for (qint64 y = top; y < y1; ++y) {
                QRgb *line = canvas.data() + static_cast<std::size_t>(y) * sw;
                std::fill(line + x0, line + x1, 0);
            }
        } else if (disposal == 3 && !saved.empty()) {
            canvas.swap(saved);
        }
        disposal = 0;
        delay = 0;
        transparentIndex = -1;
        if (firstOnly)
            break;
    }

    if (frames->isEmpty())
        return false;
    if (!anyTransparent) {
        for (Frame &frame : *frames)
            frame.image = frame.image.convertToFormat(QImage::Format_RGB32);
    }
    return true;
}

} // namespace

// Returns true if \a data starts with a GIF signature, "GIF87a" or "GIF89a".
bool probeGif(const uchar *data, std::size_t size) {
    return size >= 6 && (std::memcmp(data, "GIF87a", 6) == 0 || std::memcmp(data, "GIF89a", 6) == 0);
}

// Returns the first image of the GIF file \a data, composited onto its logical screen, or a null image.
QImage readGif(const uchar *data, std::size_t size) {
    QList<Frame> frames;
    int loopCount = 0;
    if (!decodeGif(data, size, true, &frames, &loopCount))
        return QImage();
    return frames.first().image;
}

// Reads every frame of the GIF file \a data, each composited onto the logical screen, into \a frames and the number
// of times the animation loops (-1 forever, 0 once) into \a loopCount. Returns false if no frame could be read.
bool readGifFrames(const uchar *data, std::size_t size, QList<Frame> *frames, int *loopCount) {
    return decodeGif(data, size, false, frames, loopCount);
}

} // namespace NtImageCodecs
