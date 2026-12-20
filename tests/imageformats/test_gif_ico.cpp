// MIT License - see LICENSE
//
// Tests of the GIF reader and the ICO/CUR reader and writer, against files written by ImageMagick.
#include "check.h"
#include "fixtures_gif_ico.h"
#include "qimagecodecs_p.h"

#include <cstddef>
#include <vector>

using namespace NtImageCodecs;

namespace {

// Returns the pixel at \a x, \a y of \a image.
QRgb pixelAt(const QImage &image, int x, int y) { return reinterpret_cast<const QRgb *>(image.constScanLine(y))[x]; }

// Feeds every prefix of \a data, and copies with single bytes changed, to the readers: they must not crash.
void tortureReaders(const unsigned char *data, std::size_t size) {
    QList<Frame> frames;
    int loopCount = 0;
    for (std::size_t n = 0; n < size; ++n) {
        (void)readGif(data, n);
        (void)readGifFrames(data, n, &frames, &loopCount);
        (void)readIco(data, n);
        (void)readIcoFrames(data, n, &frames, &loopCount);
    }
    std::vector<unsigned char> copy(data, data + size);
    for (std::size_t i = 0; i < size; ++i) {
        for (const unsigned char value :
             {static_cast<unsigned char>(0x00), static_cast<unsigned char>(0xff), static_cast<unsigned char>(0x7f)}) {
            const unsigned char old = copy[i];
            copy[i] = value;
            (void)readGifFrames(copy.data(), size, &frames, &loopCount);
            (void)readIcoFrames(copy.data(), size, &frames, &loopCount);
            copy[i] = old;
        }
    }
}

} // namespace

// Tests the GIF reader: compositing, disposal, transparency, delays, the loop count, interlacing and bad data.
void testGif() {
    CHECK(probeGif(kGifAnimated, sizeof(kGifAnimated)));
    CHECK(!probeGif(kIco4Bit, sizeof(kIco4Bit)));

    QList<Frame> frames;
    int loopCount = 0;
    CHECK(readGifFrames(kGifAnimated, sizeof(kGifAnimated), &frames, &loopCount));
    CHECK(loopCount == 2);
    CHECK(frames.size() == 4);
    if (frames.size() == 4) {
        for (const Frame &frame : frames) {
            CHECK(frame.image.width() == 4 && frame.image.height() == 4);
            CHECK(frame.image.format() == QImage::Format_ARGB32);
        }
        CHECK(frames[0].delay == 100 && frames[1].delay == 200 && frames[2].delay == 300 && frames[3].delay == 400);

        const QImage &f0 = frames[0].image;
        CHECK(qAlpha(pixelAt(f0, 0, 0)) == 0);
        CHECK(pixelAt(f0, 1, 0) == 0xffff0000u);
        CHECK(pixelAt(f0, 2, 2) == 0xffff0000u);
        CHECK(pixelAt(f0, 3, 3) == 0xff0000ffu);

        // A 2x2 green frame at (1, 1) over the first.
        const QImage &f1 = frames[1].image;
        CHECK(pixelAt(f1, 1, 1) == 0xff00ff00u && pixelAt(f1, 2, 2) == 0xff00ff00u);
        CHECK(pixelAt(f1, 0, 1) == 0xffff0000u && pixelAt(f1, 3, 3) == 0xff0000ffu);
        CHECK(qAlpha(pixelAt(f1, 0, 0)) == 0);

        // The green frame was disposed to the background (transparent); a yellow pixel at (3, 0).
        const QImage &f2 = frames[2].image;
        CHECK(qAlpha(pixelAt(f2, 1, 1)) == 0 && qAlpha(pixelAt(f2, 2, 2)) == 0);
        CHECK(pixelAt(f2, 3, 0) == 0xffffff00u);
        CHECK(pixelAt(f2, 0, 1) == 0xffff0000u);

        // The yellow pixel was disposed to the previous image; another at (0, 3).
        const QImage &f3 = frames[3].image;
        CHECK(pixelAt(f3, 3, 0) == 0xffff0000u);
        CHECK(pixelAt(f3, 0, 3) == 0xffffff00u);
        CHECK(qAlpha(pixelAt(f3, 1, 1)) == 0);
        CHECK(pixelAt(f3, 3, 3) == 0xff0000ffu);
    }

    const QImage first = readGif(kGifAnimated, sizeof(kGifAnimated));
    CHECK(first.width() == 4 && first.height() == 4);
    CHECK(!first.isNull() && pixelAt(first, 1, 0) == 0xffff0000u && qAlpha(pixelAt(first, 0, 0)) == 0);

    // Interlaced rows land in their places; no transparency gives Format_RGB32.
    const QRgb rows[10] = {0xffff0000u, 0xff00ff00u, 0xff0000ffu, 0xffffff00u, 0xff00ffffu,
                           0xffff00ffu, 0xff800000u, 0xff008000u, 0xff000080u, 0xffffffffu};
    const QImage interlaced = readGif(kGifInterlaced, sizeof(kGifInterlaced));
    CHECK(interlaced.width() == 3 && interlaced.height() == 10);
    CHECK(interlaced.format() == QImage::Format_RGB32);
    if (interlaced.width() == 3 && interlaced.height() == 10) {
        for (int y = 0; y < 10; ++y) {
            CHECK(pixelAt(interlaced, 0, y) == rows[y]);
            CHECK(pixelAt(interlaced, 1, y) == 0xff000000u);
            CHECK(pixelAt(interlaced, 2, y) == rows[y]);
        }
    }
    CHECK(readGifFrames(kGifInterlaced, sizeof(kGifInterlaced), &frames, &loopCount));
    CHECK(frames.size() == 1 && loopCount == 0 && frames[0].delay == 0);

    // Truncated and corrupt files.
    CHECK(readGif(kGifAnimated, 5).isNull());
    CHECK(readGif(kGifAnimated, 13).isNull());
    CHECK(readGif(kGifAnimated, 20).isNull()); // inside the global colour table
    CHECK(readGif(kGifAnimated, 40).isNull()); // before the first image
    CHECK(!readGifFrames(kGifAnimated, 40, &frames, &loopCount) && frames.isEmpty());
    const unsigned char notGif[] = {'G', 'I', 'F', '8', '8', 'a', 1, 0, 1, 0, 0, 0, 0};
    CHECK(readGif(notGif, sizeof(notGif)).isNull());
    // A huge logical screen is refused before anything is allocated.
    std::vector<unsigned char> huge(kGifInterlaced, kGifInterlaced + sizeof(kGifInterlaced));
    huge[6] = huge[7] = huge[8] = huge[9] = 0xff;
    CHECK(readGif(huge.data(), huge.size()).isNull());
    tortureReaders(kGifAnimated, sizeof(kGifAnimated));
    tortureReaders(kGifInterlaced, sizeof(kGifInterlaced));
}

// Tests the ICO and CUR reader (8-bit, 4-bit and 32-bit DIBs, PNG entries, masks) and the ICO writer.
void testIco() {
    CHECK(probeIco(kIcoTwoEntries, sizeof(kIcoTwoEntries)));
    CHECK(!probeCur(kIcoTwoEntries, sizeof(kIcoTwoEntries)));
    CHECK(probeCur(kCur32Bit, sizeof(kCur32Bit)));
    CHECK(!probeIco(kCur32Bit, sizeof(kCur32Bit)));
    CHECK(!probeIco(kGifAnimated, sizeof(kGifAnimated)));

    // The best entry is the larger PNG one.
    const QImage best = readIco(kIcoTwoEntries, sizeof(kIcoTwoEntries));
    CHECK(best.width() == 32 && best.height() == 32 && best.format() == QImage::Format_ARGB32);
    if (best.width() == 32 && best.height() == 32) {
        CHECK(pixelAt(best, 0, 0) == qRgba(255, 0, 0, 128));
        CHECK(pixelAt(best, 7, 31) == qRgba(255, 0, 0, 128));
        CHECK(pixelAt(best, 8, 0) == 0xff0080ffu);
        CHECK(pixelAt(best, 31, 15) == 0xff0080ffu);
        CHECK(qAlpha(pixelAt(best, 16, 16)) == 0);
    }

    QList<Frame> frames;
    int loopCount = 1;
    CHECK(readIcoFrames(kIcoTwoEntries, sizeof(kIcoTwoEntries), &frames, &loopCount));
    CHECK(loopCount == 0 && frames.size() == 2);
    if (frames.size() == 2) {
        const QImage &small = frames[0].image;
        CHECK(small.width() == 16 && small.height() == 16 && frames[0].delay == 0);
        CHECK(frames[1].image.width() == 32);
        if (small.width() == 16 && small.height() == 16) {
            CHECK(pixelAt(small, 0, 0) == 0u && pixelAt(small, 3, 3) == 0u);
            CHECK(pixelAt(small, 5, 0) == qRgb(80, 0, 200));
            CHECK(pixelAt(small, 9, 1) == qRgb(144, 16, 200));
            CHECK(pixelAt(small, 15, 15) == qRgb(240, 240, 200));
            CHECK(pixelAt(small, 6, 0) == 0xffff0000u);
            CHECK(pixelAt(small, 9, 5) == 0xff0000ffu);
        }
    }

    const QImage four = readIco(kIco4Bit, sizeof(kIco4Bit));
    CHECK(four.width() == 16 && four.height() == 16);
    if (four.width() == 16 && four.height() == 16) {
        CHECK(qAlpha(pixelAt(four, 0, 0)) == 0 && qAlpha(pixelAt(four, 3, 3)) == 0);
        CHECK(pixelAt(four, 4, 0) == 0xffff0000u && pixelAt(four, 7, 7) == 0xffff0000u);
        CHECK(pixelAt(four, 12, 0) == 0xff00ff00u);
        CHECK(pixelAt(four, 0, 12) == 0xff0000ffu);
        CHECK(pixelAt(four, 12, 12) == 0xffffff00u);
    }

    const QImage cursor = readIco(kCur32Bit, sizeof(kCur32Bit));
    CHECK(cursor.width() == 8 && cursor.height() == 8);
    if (cursor.width() == 8 && cursor.height() == 8) {
        CHECK(pixelAt(cursor, 0, 0) == 0xff0a141eu && pixelAt(cursor, 5, 3) == 0xff0a141eu);
        CHECK(pixelAt(cursor, 0, 4) == qRgba(200, 100, 50, 64));
        CHECK(qAlpha(pixelAt(cursor, 6, 0)) == 0 && qAlpha(pixelAt(cursor, 7, 7)) == 0);
    }

    // Truncated and corrupt files.
    CHECK(readIco(kIcoTwoEntries, 4).isNull());
    CHECK(readIco(kIcoTwoEntries, 30).isNull()); // inside the directory
    CHECK(readIco(kIcoTwoEntries, 60).isNull()); // inside the first image's header
    CHECK(!readIcoFrames(kIcoTwoEntries, 30, &frames, &loopCount) && frames.isEmpty());
    std::vector<unsigned char> broken(kIco4Bit, kIco4Bit + sizeof(kIco4Bit));
    broken[6 + 12] = 0xff; // the image offset points far outside the file
    CHECK(readIco(broken.data(), broken.size()).isNull());
    tortureReaders(kIcoTwoEntries, sizeof(kIcoTwoEntries));
    tortureReaders(kIco4Bit, sizeof(kIco4Bit));
    tortureReaders(kCur32Bit, sizeof(kCur32Bit));

    // Writing and reading back.
    QImage image(20, 10, QImage::Format_ARGB32);
    for (int y = 0; y < 10; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < 20; ++x)
            line[x] = qRgba(x * 12, y * 25, 100, x < 3 ? 0 : (x * 13) % 256);
    }
    QByteArray ico;
    CHECK(writeIco(image, &ico, -1));
    CHECK(probeIco(reinterpret_cast<const uchar *>(ico.constData()), static_cast<std::size_t>(ico.size())));
    const QImage back = readIco(reinterpret_cast<const uchar *>(ico.constData()), static_cast<std::size_t>(ico.size()));
    CHECK(back.width() == 20 && back.height() == 10);
    if (back.width() == 20 && back.height() == 10) {
        bool same = true;
        for (int y = 0; y < 10; ++y) {
            for (int x = 0; x < 20; ++x)
                same = same && pixelAt(back, x, y) == pixelAt(image, x, y);
        }
        CHECK(same);
    }

    QImage opaque(256, 256, QImage::Format_RGB32);
    opaque.fill(0xff336699u);
    CHECK(writeIco(opaque, &ico, 100));
    CHECK(static_cast<uchar>(ico[6]) == 0 && static_cast<uchar>(ico[7]) == 0); // 256 is written as 0
    const QImage opaqueBack =
        readIco(reinterpret_cast<const uchar *>(ico.constData()), static_cast<std::size_t>(ico.size()));
    CHECK(opaqueBack.width() == 256 && opaqueBack.height() == 256);
    CHECK(!opaqueBack.isNull() && pixelAt(opaqueBack, 255, 0) == 0xff336699u &&
          pixelAt(opaqueBack, 0, 255) == 0xff336699u);

    CHECK(!writeIco(QImage(257, 16, QImage::Format_ARGB32), &ico, -1));
    CHECK(!writeIco(QImage(), &ico, -1));
}
