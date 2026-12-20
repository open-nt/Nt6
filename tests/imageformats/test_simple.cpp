// MIT License - see LICENSE
//
// Tests of the PNM, XBM, XPM, WBMP and TGA codecs, against files written by ImageMagick (fixtures_simple.h).
#include "check.h"
#include "fixtures_simple.h"
#include "qimagecodecs_p.h"

#include <cstring>

using namespace NtImageCodecs;

namespace {

const QRgb kBlack = 0xff000000;
const QRgb kWhite = 0xffffffff;

// The 4x2 source image of the color fixtures, row by row.
const QRgb kColors[8] = {0xffff0000, 0xff00ff00, 0xff0000ff, 0xffffffff,
                         0xff000000, 0xff808080, 0xffffff00, 0xff00ffff};

// The 10x3 source bitmap of the bitmap fixtures; '1' is black.
const char *const kBitmap[3] = {"1010011100", "0110000001", "1111100000"};

const uchar *bytes(const char *text) { return reinterpret_cast<const uchar *>(text); }

// True if \a image is the 10x3 bitmap.
bool isBitmap(const QImage &image) {
    if (image.isNull() || image.width() != 10 || image.height() != 3)
        return false;
    for (int y = 0; y < 3; ++y) {
        for (int x = 0; x < 10; ++x) {
            if ((image.pixel(x, y) | 0xff000000) != (kBitmap[y][x] == '1' ? kBlack : kWhite))
                return false;
        }
    }
    return true;
}

// The 10x3 bitmap as an RGB32 image.
QImage bitmapImage() {
    QImage image(10, 3, QImage::Format_RGB32);
    for (int y = 0; y < 3; ++y) {
        for (int x = 0; x < 10; ++x)
            image.setPixel(x, y, kBitmap[y][x] == '1' ? kBlack : kWhite);
    }
    return image;
}

// True if \a image is 4x2 and has the colors \a expected.
bool hasPixels(const QImage &image, const QRgb *expected) {
    if (image.isNull() || image.width() != 4 || image.height() != 2)
        return false;
    for (int i = 0; i < 8; ++i) {
        if (image.pixel(i % 4, i / 4) != expected[i]) {
            std::printf("  pixel %d: %08x, expected %08x\n", i, image.pixel(i % 4, i / 4), expected[i]);
            return false;
        }
    }
    return true;
}

// The 4x2 gray image with the gray levels \a levels.
void grays(const int *levels, QRgb *out) {
    for (int i = 0; i < 8; ++i)
        out[i] = qRgb(levels[i], levels[i], levels[i]);
}

// True if every truncation of \a data (to any of its first \a size - 1 bytes) reads as a null image with \a read.
bool truncationsAreNull(QImage (*read)(const uchar *, std::size_t), const uchar *data, std::size_t size) {
    for (std::size_t n = 0; n < size; ++n) {
        if (!read(data, n).isNull()) {
            std::printf("  truncated to %zu bytes still reads\n", n);
            return false;
        }
    }
    return true;
}

// A 5x3 image with many colors and, if \a alpha, transparent pixels.
QImage colorful(bool alpha) {
    QImage image(5, 3, alpha ? QImage::Format_ARGB32 : QImage::Format_RGB32);
    for (int y = 0; y < 3; ++y) {
        for (int x = 0; x < 5; ++x)
            image.setPixel(x, y, qRgba(x * 60, y * 120, 255 - x * 50, alpha && x == y ? 0 : 255));
    }
    return image;
}

} // namespace

void testPnm() {
    CHECK(probePbm(bytes(kPbmPlain), sizeof(kPbmPlain) - 1));
    CHECK(probePbm(kPbmRaw, sizeof(kPbmRaw)));
    CHECK(!probePbm(kPgmRaw, sizeof(kPgmRaw)));
    CHECK(probePgm(bytes(kPgmPlain), sizeof(kPgmPlain) - 1));
    CHECK(probePgm(kPgm16, sizeof(kPgm16)));
    CHECK(!probePgm(kPpmRaw, sizeof(kPpmRaw)));
    CHECK(probePpm(bytes(kPpmPlain), sizeof(kPpmPlain) - 1));
    CHECK(probePpm(kPpmRaw, sizeof(kPpmRaw)));
    CHECK(!probePpm(bytes("P7\n"), 3));
    CHECK(!probePpm(bytes("P6x"), 3));

    CHECK(isBitmap(readPnm(bytes(kPbmPlain), sizeof(kPbmPlain) - 1)));
    CHECK(isBitmap(readPnm(kPbmRaw, sizeof(kPbmRaw))));
    // Plain PBM needs no white space between pixels, and comments may stand anywhere in the header.
    const char packed[] = "P1 # a comment\n10 # width\n 3\n1010011100011000000111111\n00000";
    CHECK(isBitmap(readPnm(bytes(packed), sizeof(packed) - 1)));

    const int plainGrays[8] = {54, 182, 18, 255, 0, 128, 237, 201};
    QRgb expected[8];
    grays(plainGrays, expected);
    CHECK(hasPixels(readPnm(bytes(kPgmPlain), sizeof(kPgmPlain) - 1), expected));
    CHECK(hasPixels(readPnm(kPgm16, sizeof(kPgm16)), expected));
    const int rawGrays[8] = {3 * 17, 10 * 17, 1 * 17, 255, 0, 7 * 17, 13 * 17, 11 * 17}; // maxval 15
    grays(rawGrays, expected);
    CHECK(hasPixels(readPnm(kPgmRaw, sizeof(kPgmRaw)), expected));

    const QImage plain = readPnm(bytes(kPpmPlain), sizeof(kPpmPlain) - 1);
    CHECK(hasPixels(plain, kColors));
    CHECK(plain.format() == QImage::Format_RGB32);
    QRgb rawColors[8];
    std::memcpy(rawColors, kColors, sizeof(rawColors));
    rawColors[5] = qRgb(119, 119, 119); // 7 of 15
    CHECK(hasPixels(readPnm(kPpmRaw, sizeof(kPpmRaw)), rawColors));

    CHECK(truncationsAreNull(readPnm, kPbmRaw, sizeof(kPbmRaw)));
    CHECK(truncationsAreNull(readPnm, kPgmRaw, sizeof(kPgmRaw)));
    CHECK(truncationsAreNull(readPnm, kPgm16, sizeof(kPgm16)));
    CHECK(truncationsAreNull(readPnm, kPpmRaw, sizeof(kPpmRaw)));
    CHECK(truncationsAreNull(readPnm, bytes(kPbmPlain), sizeof(kPbmPlain) - 2));
    CHECK(truncationsAreNull(readPnm, bytes(kPpmPlain), sizeof(kPpmPlain) - 4)); // "25" would be a sample
    CHECK(readPnm(bytes("P6\n0 1\n255\n"), 11).isNull());
    CHECK(readPnm(bytes("P6\n1 1\n0\nabc"), 12).isNull());
    CHECK(readPnm(bytes("P6\n1 1\n65536\nabcdef"), 18).isNull());
    CHECK(readPnm(bytes("P5\n99999 99999\n255\n"), 19).isNull());

    // Round trips.
    QByteArray out;
    CHECK(writePbm(bitmapImage(), &out, -1));
    CHECK(out.startsWith("P4\n10 3\n"));
    CHECK(isBitmap(readPnm(bytes(out.constData()), static_cast<std::size_t>(out.size()))));
    CHECK(writePgm(readPnm(bytes(kPgmPlain), sizeof(kPgmPlain) - 1), &out, -1));
    CHECK(out.startsWith("P5\n4 2\n255\n"));
    grays(plainGrays, expected);
    CHECK(hasPixels(readPnm(bytes(out.constData()), static_cast<std::size_t>(out.size())), expected));
    const QImage source = colorful(false);
    CHECK(writePpm(source, &out, -1));
    CHECK(out.startsWith("P6\n5 3\n255\n"));
    CHECK(readPnm(bytes(out.constData()), static_cast<std::size_t>(out.size())) == source);
    CHECK(!writePpm(QImage(), &out, -1));
}

void testXbm() {
    CHECK(probeXbm(bytes(kXbm), sizeof(kXbm) - 1));
    CHECK(!probeXbm(bytes(kXpm), sizeof(kXpm) - 1));
    CHECK(!probeXbm(bytes("#define x_height 3\n"), 19));
    CHECK(isBitmap(readXbm(bytes(kXbm), sizeof(kXbm) - 1)));
    // Comments first, "unsigned char", decimal values and no trailing comma.
    const char variant[] = "/* a bitmap */\n#define icon_width 10\n#define icon_height 3\n"
                           "static unsigned char icon_bits[] = { 229, 0, 6, 2, 0x1f, 0x00 };\n";
    CHECK(isBitmap(readXbm(bytes(variant), sizeof(variant) - 1)));
    // X10's 16-bit values.
    const char x10[] = "#define o_width 10\n#define o_height 3\nstatic short o_bits[] = {0x00e5, 0x0206, 0x001f};\n";
    CHECK(isBitmap(readXbm(bytes(x10), sizeof(x10) - 1)));
    CHECK(truncationsAreNull(readXbm, bytes(kXbm), sizeof(kXbm) - 3)); // up to the closing brace
    CHECK(readXbm(bytes("#define a_width 2\n#define a_height 0\nstatic char a_bits[] = {0};"), 63).isNull());

    QByteArray out;
    CHECK(writeXbm(bitmapImage(), &out, -1));
    CHECK(out.startsWith("#define image_width 10\n#define image_height 3\nstatic char image_bits[] = {\n"));
    CHECK(out.contains("0xe5, 0x00, 0x06, 0x02, 0x1f, 0x00 };"));
    CHECK(isBitmap(readXbm(bytes(out.constData()), static_cast<std::size_t>(out.size()))));
}

void testXpm() {
    CHECK(probeXpm(bytes(kXpm), sizeof(kXpm) - 1));
    CHECK(!probeXpm(bytes(kXbm), sizeof(kXbm) - 1));
    const QImage image = readXpm(bytes(kXpm), sizeof(kXpm) - 1);
    QRgb expected[8];
    std::memcpy(expected, kColors, sizeof(expected));
    expected[7] = 0;
    CHECK(hasPixels(image, expected));
    CHECK(image.format() == QImage::Format_ARGB32);
    CHECK(truncationsAreNull(readXpm, bytes(kXpm), sizeof(kXpm) - 5)); // up to the last row's closing quote

    // Two characters a pixel, long colors, the other keys and names with spaces; no transparency.
    const char other[] = "/* XPM */\nstatic char *x[] = {\n\"2 1 2 2\",\n"
                         "\"aa s fg m black c #FFFF00000000\",\n\"bb g light gray\",\n\"aabb\"};\n";
    const QImage two = readXpm(bytes(other), sizeof(other) - 1);
    CHECK(two.format() == QImage::Format_RGB32);
    CHECK(two.width() == 2 && two.pixel(0, 0) == 0xffff0000 && two.pixel(1, 0) == 0xffd3d3d3);
    // A pixel with no color is an error.
    const char missing[] = "/* XPM */\nstatic char *x[] = {\"2 1 1 1\", \"a c red\", \"ab\"};";
    CHECK(readXpm(bytes(missing), sizeof(missing) - 1).isNull());

    QByteArray out;
    const QImage source = colorful(true);
    CHECK(writeXpm(source, &out, -1));
    CHECK(out.startsWith("/* XPM */\n"));
    CHECK(out.contains(" c None\""));
    const QImage back = readXpm(bytes(out.constData()), static_cast<std::size_t>(out.size()));
    CHECK(back.format() == QImage::Format_ARGB32);
    bool same = back.width() == 5 && back.height() == 3;
    for (int y = 0; same && y < 3; ++y) {
        for (int x = 0; x < 5; ++x)
            same = same && back.pixel(x, y) == (x == y ? 0u : source.pixel(x, y));
    }
    CHECK(same);
    // Many colors need two characters a pixel.
    QImage wide(200, 1, QImage::Format_RGB32);
    for (int x = 0; x < 200; ++x)
        wide.setPixel(x, 0, qRgb(x, 0, 0));
    CHECK(writeXpm(wide, &out, -1));
    CHECK(out.contains("\"200 1 200 2\""));
    CHECK(readXpm(bytes(out.constData()), static_cast<std::size_t>(out.size())) == wide);
}

void testWbmp() {
    CHECK(isBitmap(readWbmp(kWbmp, sizeof(kWbmp))));
    CHECK(truncationsAreNull(readWbmp, kWbmp, sizeof(kWbmp)));
    // Other types and extension headers are not read.
    const uchar type1[] = {0x01, 0x00, 0x01, 0x01, 0x80};
    CHECK(readWbmp(type1, sizeof(type1)).isNull());
    const uchar extended[] = {0x00, 0x80, 0x01, 0x01, 0x80};
    CHECK(readWbmp(extended, sizeof(extended)).isNull());
    // A multi-byte width: 200 is 0x81 0x48.
    QImage wide(200, 2, QImage::Format_RGB32);
    wide.fill(kWhite);
    wide.setPixel(199, 1, kBlack);
    QByteArray out;
    CHECK(writeWbmp(wide, &out, -1));
    CHECK(out.size() == 5 + 25 * 2 && static_cast<uchar>(out[2]) == 0x81 && out[3] == 0x48 && out[4] == 2);
    const QImage back = readWbmp(bytes(out.constData()), static_cast<std::size_t>(out.size()));
    CHECK(back == wide);
    CHECK(writeWbmp(bitmapImage(), &out, -1));
    CHECK(out == QByteArray(reinterpret_cast<const char *>(kWbmp), sizeof(kWbmp)));
}

void testTga() {
    CHECK(hasPixels(readTga(kTga24, sizeof(kTga24)), kColors));
    CHECK(readTga(kTga24, sizeof(kTga24)).format() == QImage::Format_RGB32);
    CHECK(hasPixels(readTga(kTga24Rle, sizeof(kTga24Rle)), kColors));
    CHECK(hasPixels(readTga(kTgaMapped, sizeof(kTgaMapped)), kColors));
    const QImage alpha = readTga(kTga32Rle, sizeof(kTga32Rle));
    QRgb expected[8];
    std::memcpy(expected, kColors, sizeof(expected));
    expected[7] = 0;
    CHECK(hasPixels(alpha, expected));
    CHECK(alpha.format() == QImage::Format_ARGB32);
    CHECK(truncationsAreNull(readTga, kTga24, sizeof(kTga24)));
    CHECK(truncationsAreNull(readTga, kTga24Rle, sizeof(kTga24Rle)));
    CHECK(truncationsAreNull(readTga, kTga32Rle, sizeof(kTga32Rle)));
    CHECK(truncationsAreNull(readTga, kTgaMapped, sizeof(kTgaMapped)));

    // Hand-made: 16-bit true color right-to-left, 8-bit gray, and a bad image type.
    const uchar rgb16[] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 1, 0, 16, 0x30, 0x00, 0x7c, 0x1f, 0x00};
    const QImage sixteen = readTga(rgb16, sizeof(rgb16));
    CHECK(sixteen.width() == 2 && sixteen.pixel(0, 0) == 0xff0000ff && sixteen.pixel(1, 0) == 0xffff0000);
    const uchar gray[] = {0, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 1, 0, 8, 0x20, 0x00, 0x80};
    const QImage g = readTga(gray, sizeof(gray));
    CHECK(g.width() == 2 && g.pixel(0, 0) == kBlack && g.pixel(1, 0) == 0xff808080);
    uchar bad[sizeof(gray)];
    std::memcpy(bad, gray, sizeof(gray));
    bad[2] = 4;
    CHECK(readTga(bad, sizeof(bad)).isNull());
    bad[2] = 3;
    bad[16] = 24; // gray must be 8 bits
    CHECK(readTga(bad, sizeof(bad)).isNull());
    // A run-length image far larger than its data could hold.
    const uchar huge[] = {0, 0, 10, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff, 0xff, 0xff, 24, 0, 0xff, 1, 2, 3};
    CHECK(readTga(huge, sizeof(huge)).isNull());
}
