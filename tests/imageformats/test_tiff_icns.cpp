// MIT License - see LICENSE
//
// Tests of the TIFF and ICNS readers and writers.
#include "check.h"
#include "fixtures_tiff_icns.h"
#include "qimagecodecs_p.h"

#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace NtImageCodecs;

namespace {

// Reads the TIFF fixture \a data.
template <std::size_t N> QImage readTiffFixture(const unsigned char (&data)[N]) { return readTiff(data, N); }

// True if \a image is 4x3 and its pixels are \a expected, row by row, each channel within \a tolerance.
bool hasPixels(const QImage &image, const unsigned int *expected, int tolerance = 0) {
    if (image.width() != 4 || image.height() != 3)
        return false;
    for (int y = 0; y < 3; ++y) {
        for (int x = 0; x < 4; ++x) {
            const QRgb got = image.pixel(x, y);
            const QRgb want = expected[y * 4 + x];
            for (int shift = 0; shift < 32; shift += 8) {
                const int a = static_cast<int>((got >> shift) & 0xff);
                const int b = static_cast<int>((want >> shift) & 0xff);
                if (std::abs(a - b) > tolerance) {
                    std::printf("  pixel %d,%d is %08x, expected %08x\n", x, y, got, want);
                    return false;
                }
            }
        }
    }
    return true;
}

// True if \a a and \a b have the same size and pixels.
bool samePixels(const QImage &a, const QImage &b) {
    if (a.size() != b.size())
        return false;
    for (int y = 0; y < a.height(); ++y) {
        for (int x = 0; x < a.width(); ++x) {
            if (a.pixel(x, y) != b.pixel(x, y))
                return false;
        }
    }
    return true;
}

// A test image of \a width x \a height whose pixels vary in a way that gives LZW long and short strings.
QImage patternImage(int width, int height, bool alpha) {
    QImage image(width, height, alpha ? QImage::Format_ARGB32 : QImage::Format_RGB32);
    unsigned seed = 12345;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            seed = seed * 1103515245u + 12345u;
            const int noise = static_cast<int>((seed >> 16) & 0xff);
            const int r = (x * 7) & 0xff;
            const int g = (y * 3) & 0xff;
            const int b = (x / 8 + y / 8) % 2 ? 200 : noise;
            image.setPixel(x, y, qRgba(r, g, b, alpha ? (x + y) & 0xff : 255));
        }
    }
    return image;
}

void appendBe32(std::vector<uchar> *out, quint32 v) {
    for (int shift = 24; shift >= 0; shift -= 8)
        out->push_back(static_cast<uchar>(v >> shift));
}

// Appends an ICNS entry of \a type with \a data to \a file.
void appendEntry(std::vector<uchar> *file, const char *type, const std::vector<uchar> &data) {
    file->insert(file->end(), type, type + 4);
    appendBe32(file, static_cast<quint32>(data.size() + 8));
    file->insert(file->end(), data.begin(), data.end());
}

// Appends \a count bytes of \a value to \a out in the icon run-length encoding: a run of 3 to 130 bytes is
// 0x80 + (length - 3) and the byte; 1 or 2 bytes are a literal, 0x00 + (length - 1) and the bytes.
void appendRun(std::vector<uchar> *out, int count, uchar value) {
    while (count > 0) {
        const int n = count > 130 ? 130 : count;
        if (n >= 3) {
            out->push_back(static_cast<uchar>(0x80 + n - 3));
            out->push_back(value);
        } else {
            out->push_back(static_cast<uchar>(n - 1));
            for (int k = 0; k < n; ++k)
                out->push_back(value);
        }
        count -= n;
    }
}

#ifdef NT_HAVE_ZLIB
// The types of the entries of the ICNS file \a data, concatenated.
std::string entryTypes(const QByteArray &data) {
    std::string types;
    std::size_t pos = 8;
    const uchar *p = reinterpret_cast<const uchar *>(data.constData());
    while (pos + 8 <= static_cast<std::size_t>(data.size())) {
        types.append(reinterpret_cast<const char *>(p + pos), 4);
        pos += be32(p + pos + 4);
    }
    return types;
}
#endif

} // namespace

void testTiff() {
    CHECK(probeTiff(kTiffRgbNone, sizeof(kTiffRgbNone)));
    CHECK(probeTiff(kTiffRgbaZipBigEndian, sizeof(kTiffRgbaZipBigEndian)));
    CHECK(!probeTiff(kIcnsPng, sizeof(kIcnsPng)));
    CHECK(!probeTiff(kTiffRgbNone, 4));

    // Strips, every supported compression but Deflate, both byte orders, the predictor and every photometric.
    QImage image = readTiffFixture(kTiffRgbNone);
    CHECK(image.format() == QImage::Format_RGB32);
    CHECK(hasPixels(image, kTiffRgbNonePixels));
    CHECK(hasPixels(readTiffFixture(kTiffRgbLzwPredictor), kTiffRgbLzwPredictorPixels));
    CHECK(hasPixels(readTiffFixture(kTiffRgb16LzwPredictorBigEndian), kTiffRgb16LzwPredictorBigEndianPixels));
    // ImageMagick scales 16-bit samples to 8 bits by truncating, this reader by rounding.
    CHECK(hasPixels(readTiffFixture(kTiffGray16PackBits), kTiffGray16PackBitsPixels, 1));
    CHECK(hasPixels(readTiffFixture(kTiffGray2), kTiffGray2Pixels));
    CHECK(hasPixels(readTiffFixture(kTiffMonoMinIsWhite), kTiffMonoMinIsWhitePixels));
    CHECK(hasPixels(readTiffFixture(kTiffPalette4), kTiffPalette4Pixels));
    CHECK(hasPixels(readTiffFixture(kTiffPlanarPackBits), kTiffPlanarPackBitsPixels));
    // ImageMagick converts CMYK to RGB with its own rounding.
    CHECK(hasPixels(readTiffFixture(kTiffCmyk), kTiffCmykPixels, 1));

    // Associated alpha gives a premultiplied image with the values as stored. ImageMagick decodes them to straight
    // colours, so premultiplying its pixels again gives the stored values within rounding.
    image = readTiffFixture(kTiffRgbaAssociatedLzw);
    CHECK(image.format() == QImage::Format_ARGB32_Premultiplied);
    CHECK(image.width() == 4 && image.height() == 3);
    if (image.width() == 4 && image.height() == 3) {
        unsigned int premultiplied[12];
        for (int i = 0; i < 12; ++i)
            premultiplied[i] = qPremultiply(kTiffRgbaAssociatedLzwPixels[i]);
        QImage stored(4, 3, QImage::Format_ARGB32); // the premultiplied values, read as they are
        for (int y = 0; y < 3; ++y)
            std::memcpy(stored.scanLine(y), image.constScanLine(y), 16);
        CHECK(hasPixels(stored, premultiplied, 1));
    }

    // Tiles: 20x20 in four 16x16 tiles, LZW with the predictor.
    image = readTiffFixture(kTiffTiledLzw);
    CHECK(image.width() == 20 && image.height() == 20);
    if (image.width() == 20) {
        for (const auto &p : kTiffTiledLzwPixels)
            CHECK(image.pixel(static_cast<int>(p[0]), static_cast<int>(p[1])) == p[2]);
    }

    // Pages.
    QList<Frame> frames;
    int loopCount = -1;
    CHECK(readTiffFrames(kTiffTwoPages, sizeof(kTiffTwoPages), &frames, &loopCount));
    CHECK(frames.size() == 2 && loopCount == 0);
    if (frames.size() == 2) {
        CHECK(hasPixels(frames[0].image, kTiffTwoPagesPixels));
        CHECK(hasPixels(frames[1].image, kTiffTwoPagesSecondPixels));
        CHECK(frames[0].delay == 0 && frames[1].delay == 0);
    }
    CHECK(hasPixels(readTiffFixture(kTiffTwoPages), kTiffTwoPagesPixels));

    // A directory whose next directory is itself is read once.
    std::vector<uchar> loop(kTiffRgbNone, kTiffRgbNone + sizeof(kTiffRgbNone));
    const std::size_t ifd = le32(loop.data() + 4);
    const std::size_t next = ifd + 2 + 12 * std::size_t{le16(loop.data() + ifd)};
    for (int k = 0; k < 4; ++k)
        loop[next + static_cast<std::size_t>(k)] = static_cast<uchar>(ifd >> (8 * k));
    CHECK(readTiffFrames(loop.data(), loop.size(), &frames, &loopCount));
    CHECK(frames.size() == 1);

    // Truncated and damaged files give null images.
    CHECK(readTiff(kTiffRgbNone, sizeof(kTiffRgbNone) / 2).isNull());
    CHECK(readTiff(kTiffRgbLzwPredictor, 8).isNull());
    CHECK(readTiff(kTiffTwoPages, 7).isNull());
    CHECK(!readTiffFrames(kTiffRgbNone, 20, &frames, &loopCount));
    std::vector<uchar> damaged(kTiffRgbNone, kTiffRgbNone + sizeof(kTiffRgbNone));
    damaged[ifd + 2 + 8] = 0xff; // the image width becomes huge
    damaged[ifd + 2 + 9] = 0xff;
    CHECK(readTiff(damaged.data(), damaged.size()).isNull());
    for (std::size_t cut = 0; cut < sizeof(kTiffPlanarPackBits); ++cut) {
        // Every prefix must be read safely; those that end before the directory must give nothing.
        const QImage part = readTiff(kTiffPlanarPackBits, cut);
        if (cut < le32(kTiffPlanarPackBits + 4))
            CHECK(part.isNull());
    }

#ifdef NT_HAVE_ZLIB
    image = readTiffFixture(kTiffRgbaZipBigEndian);
    CHECK(image.format() == QImage::Format_ARGB32);
    CHECK(hasPixels(image, kTiffRgbaZipBigEndianPixels));
    std::vector<uchar> cut(kTiffRgbaZipBigEndian, kTiffRgbaZipBigEndian + sizeof(kTiffRgbaZipBigEndian));
    std::memset(cut.data() + 8, 0, 20); // the compressed strip is broken
    CHECK(readTiff(cut.data(), cut.size()).isNull());
#endif

    // Writing: RGB, alpha, premultiplied alpha, and images of several strips that fill the LZW table.
    QByteArray out;
    const QImage small = readTiffFixture(kTiffRgbNone);
    CHECK(writeTiff(small, &out, -1));
    const uchar *written = reinterpret_cast<const uchar *>(out.constData());
    const std::size_t writtenSize = static_cast<std::size_t>(out.size());
    CHECK(probeTiff(written, writtenSize) && written[0] == 'I');
    image = readTiff(written, writtenSize);
    CHECK(image.format() == QImage::Format_RGB32);
    CHECK(samePixels(image, small));

    const QImage withAlpha = patternImage(37, 23, true);
    CHECK(writeTiff(withAlpha, &out, -1));
    image = readTiff(reinterpret_cast<const uchar *>(out.constData()), static_cast<std::size_t>(out.size()));
    CHECK(image.format() == QImage::Format_ARGB32);
    CHECK(samePixels(image, withAlpha));

    CHECK(writeTiff(withAlpha.convertToFormat(QImage::Format_ARGB32_Premultiplied), &out, -1));
    image = readTiff(reinterpret_cast<const uchar *>(out.constData()), static_cast<std::size_t>(out.size()));
    CHECK(image.format() == QImage::Format_ARGB32);
    CHECK(image.size() == withAlpha.size());
    for (const QPoint &p : {QPoint(36, 22), QPoint(10, 5), QPoint(0, 0)}) {
        // The alphas survive; the colours within the rounding of premultiplying them.
        const QRgb got = image.pixel(p);
        const QRgb want = withAlpha.pixel(p);
        CHECK(qAlpha(got) == qAlpha(want));
        if (qAlpha(want) != 0)
            CHECK(std::abs(qRed(got) - qRed(want)) <= 255 / qAlpha(want) + 1 &&
                  std::abs(qBlue(got) - qBlue(want)) <= 255 / qAlpha(want) + 1);
    }

    for (const QSize &size : {QSize(300, 200), QSize(1, 1), QSize(5000, 3)}) {
        const QImage big = patternImage(size.width(), size.height(), false);
        CHECK(writeTiff(big, &out, -1));
        frames.clear();
        CHECK(readTiffFrames(reinterpret_cast<const uchar *>(out.constData()), static_cast<std::size_t>(out.size()),
                             &frames, &loopCount));
        CHECK(frames.size() == 1 && samePixels(frames.value(0).image, big));
    }
    CHECK(!writeTiff(QImage(), &out, -1));
}

void testIcns() {
    // A file made by hand from the format's description, with legacy entries:
    //   "is32": a 16x16 RGB image, each channel run-length encoded in turn (R 0x10; G 0x01 0x02 then 0x20; B 0x30)
    //   "s8mk": its 8-bit mask, 256 bytes 0, 1, ..., 255
    //   "ic04": a 16x16 ARGB image: "ARGB", then A 0x80, R 0xff, G 0x00, B 0x40, each run-length encoded
    //   "it32": a 128x128 RGB image with no mask: four zero bytes, then R 0x11, G 0x22, B 0x33
    //   "TOC ", "icnV": types the reader skips
    std::vector<uchar> rgb;
    appendRun(&rgb, 256, 0x10);
    rgb.push_back(0x01); // a literal of two bytes
    rgb.push_back(0x01);
    rgb.push_back(0x02);
    appendRun(&rgb, 254, 0x20);
    appendRun(&rgb, 256, 0x30);
    std::vector<uchar> mask;
    for (int k = 0; k < 256; ++k)
        mask.push_back(static_cast<uchar>(k));
    std::vector<uchar> argb = {'A', 'R', 'G', 'B'};
    appendRun(&argb, 256, 0x80);
    appendRun(&argb, 256, 0xff);
    appendRun(&argb, 256, 0x00);
    appendRun(&argb, 256, 0x40);
    std::vector<uchar> big = {0, 0, 0, 0};
    appendRun(&big, 128 * 128, 0x11);
    appendRun(&big, 128 * 128, 0x22);
    appendRun(&big, 128 * 128, 0x33);
    std::vector<uchar> body;
    appendEntry(&body, "TOC ", {'i', 's', '3', '2', 0, 0, 0, 8});
    appendEntry(&body, "is32", rgb);
    appendEntry(&body, "icnV", {0x42, 0x00, 0x00, 0x00});
    appendEntry(&body, "s8mk", mask);
    appendEntry(&body, "ic04", argb);
    appendEntry(&body, "it32", big);
    std::vector<uchar> file = {'i', 'c', 'n', 's'};
    appendBe32(&file, static_cast<quint32>(body.size() + 8));
    file.insert(file.end(), body.begin(), body.end());

    CHECK(probeIcns(file.data(), file.size()));
    CHECK(!probeIcns(kTiffRgbNone, sizeof(kTiffRgbNone)));
    QList<Frame> frames;
    int loopCount = -1;
    CHECK(readIcnsFrames(file.data(), file.size(), &frames, &loopCount));
    CHECK(frames.size() == 3 && loopCount == 0);
    if (frames.size() == 3) {
        const QImage &is32 = frames[0].image;
        CHECK(is32.width() == 16 && is32.height() == 16 && is32.format() == QImage::Format_ARGB32);
        CHECK(is32.pixel(0, 0) == qRgba(0x10, 0x01, 0x30, 0));
        CHECK(is32.pixel(1, 0) == qRgba(0x10, 0x02, 0x30, 1));
        CHECK(is32.pixel(5, 3) == qRgba(0x10, 0x20, 0x30, 3 * 16 + 5));
        CHECK(is32.pixel(15, 15) == qRgba(0x10, 0x20, 0x30, 255));
        const QImage &ic04 = frames[1].image;
        CHECK(ic04.width() == 16 && ic04.pixel(7, 9) == qRgba(0xff, 0x00, 0x40, 0x80));
        const QImage &it32 = frames[2].image;
        CHECK(it32.width() == 128 && it32.height() == 128 && it32.format() == QImage::Format_RGB32);
        CHECK(it32.pixel(127, 127) == qRgb(0x11, 0x22, 0x33));
    }
    const QImage largest = readIcns(file.data(), file.size());
    CHECK(largest.width() == 128 && largest.pixel(64, 0) == qRgb(0x11, 0x22, 0x33));

    // Truncated and damaged files give null images.
    CHECK(readIcns(file.data(), 8 + 16 + 8 + 5).isNull()); // inside the first image
    CHECK(readIcns(file.data(), 7).isNull());
    std::vector<uchar> damaged = file;
    damaged[8 + 16 + 8 + rgb.size() - 2] = 0xfc; // the last run of is32 becomes one byte too long
    frames.clear();
    readIcnsFrames(damaged.data(), damaged.size(), &frames, &loopCount);
    CHECK(frames.size() == 2);
    for (std::size_t cut = 0; cut < file.size(); cut += 7)
        readIcns(file.data(), cut); // must not read out of bounds

#ifdef NT_HAVE_ZLIB
    // PNG entries, from Pillow: the table of contents is skipped.
    CHECK(probeIcns(kIcnsPng, sizeof(kIcnsPng)));
    CHECK(readIcnsFrames(kIcnsPng, sizeof(kIcnsPng), &frames, &loopCount));
    CHECK(frames.size() == 2);
    if (frames.size() == 2) {
        CHECK(frames[0].image.width() == 32 && frames[0].image.pixel(31, 31) == qRgba(255, 128, 0, 200));
        CHECK(frames[1].image.width() == 64 && frames[1].image.pixel(0, 63) == qRgba(255, 127, 0, 200));
    }
    QImage image = readIcns(kIcnsPng, sizeof(kIcnsPng));
    CHECK(image.width() == 64 && image.height() == 64);
    CHECK(readIcns(kIcnsPng, 8 + 72 + 50).isNull());

    // Writing: PNG entries at the standard sizes up to the image's.
    QByteArray out;
    QImage square(64, 64, QImage::Format_RGB32);
    square.fill(qRgb(10, 200, 30));
    CHECK(writeIcns(square, &out, -1));
    CHECK(entryTypes(out) == "icp4icp5icp6");
    const uchar *written = reinterpret_cast<const uchar *>(out.constData());
    CHECK(probeIcns(written, static_cast<std::size_t>(out.size())));
    CHECK(be32(written + 4) == static_cast<quint32>(out.size()));
    CHECK(readIcnsFrames(written, static_cast<std::size_t>(out.size()), &frames, &loopCount));
    CHECK(frames.size() == 3);
    if (frames.size() == 3) {
        CHECK(frames[0].image.width() == 16 && frames[1].image.width() == 32 && frames[2].image.width() == 64);
        CHECK(frames[0].image.pixel(8, 8) == qRgb(10, 200, 30));
        CHECK(frames[2].image.pixel(63, 0) == qRgb(10, 200, 30));
    }

    // A wide image is centred in a transparent square.
    QImage wide(40, 20, QImage::Format_ARGB32);
    wide.fill(qRgba(255, 0, 0, 255));
    CHECK(writeIcns(wide, &out, -1));
    CHECK(entryTypes(out) == "icp4icp5");
    image = readIcns(reinterpret_cast<const uchar *>(out.constData()), static_cast<std::size_t>(out.size()));
    CHECK(image.width() == 32 && image.height() == 32);
    CHECK(qAlpha(image.pixel(16, 0)) == 0);
    CHECK(image.pixel(16, 16) == qRgba(255, 0, 0, 255));

    // An image smaller than 16 still gets the 16x16 entry; a larger one everything up to its size.
    CHECK(writeIcns(QImage(8, 8, QImage::Format_RGB32), &out, -1));
    CHECK(entryTypes(out) == "icp4");
    CHECK(writeIcns(patternImage(300, 260, true), &out, -1));
    CHECK(entryTypes(out) == "icp4icp5icp6ic07ic08");
    CHECK(!writeIcns(QImage(), &out, -1));
#endif
}
