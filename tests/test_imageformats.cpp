// MIT License - see LICENSE
//
// Tests for the image file formats of Nt GUI: each codec (in tests/imageformats/), WebP, and QImage, QImageReader and
// QImageWriter choosing the format by signature, by name and by file suffix, and reading files of several images.
#include "check.h"
#include "fixtures_reader.h"
#include "qimagecodecs_p.h"

#include <QtCore/qbuffer.h>
#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qfile.h>
#include <QtCore/qtimer.h>
#include <QtGui/qimage.h>
#include <QtGui/qimagereader.h>
#include <QtGui/qimagewriter.h>
#include <QtGui/qmovie.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qlabel.h>

#include <algorithm>
#include <cstdlib>
#include <functional>

namespace {

QByteArray bytesOf(const unsigned char *data, std::size_t size) {
    return QByteArray(reinterpret_cast<const char *>(data), static_cast<qsizetype>(size));
}

// A 5x4 image with a gradient, an opaque or a transparent one.
QImage sample(bool alpha) {
    QImage image(5, 4, alpha ? QImage::Format_ARGB32 : QImage::Format_RGB32);
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x)
            image.setPixel(x, y, qRgba(x * 60, y * 80, 200 - x * 30, alpha ? 255 - x * 50 : 255));
    }
    return image;
}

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

bool waitFor(const std::function<bool()> &cond, int timeoutMs = 5000) {
    if (cond())
        return true;
    QEventLoop loop;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, [&] {
        if (cond())
            loop.quit();
    });
    poll.start(2);
    QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
    loop.exec();
    return cond();
}

[[maybe_unused]] bool near(QRgb a, QRgb b, int tolerance) {
    return std::abs(qRed(a) - qRed(b)) <= tolerance && std::abs(qGreen(a) - qGreen(b)) <= tolerance &&
           std::abs(qBlue(a) - qBlue(b)) <= tolerance && std::abs(qAlpha(a) - qAlpha(b)) <= tolerance;
}

} // namespace

static void testWebp() {
#ifdef NT_HAVE_WEBP
    if (!NtImageCodecs::canReadWebp()) {
        std::printf("SKIP WebP: libwebp cannot be loaded\n");
        return;
    }
    const QImage lossless = QImage::fromData(bytesOf(kWebpLossless, sizeof(kWebpLossless)));
    CHECK(lossless.size() == QSize(4, 3) && lossless.format() == QImage::Format_ARGB32);
    CHECK(lossless.pixel(0, 0) == 0xffff0000u && lossless.pixel(1, 0) == 0xff00ff00u);
    CHECK(lossless.pixel(2, 1) == qRgba(0, 0, 255, 128));

    const QImage lossy = QImage::fromData(bytesOf(kWebpLossy, sizeof(kWebpLossy)));
    CHECK(lossy.size() == QSize(8, 8));
    CHECK(near(lossy.pixel(7, 7), 0xff3366ccu, 8) && near(lossy.pixel(1, 1), qRgba(255, 0, 0, 128), 8));

    // Lossless at quality 100 keeps every pixel; lossy keeps them close.
    for (const bool alpha : {false, true}) {
        QByteArray bytes;
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::WriteOnly);
        CHECK(sample(alpha).save(&buffer, "webp", 100));
        const QImage back = QImage::fromData(bytes);
        CHECK(samePixels(back, sample(alpha)));
        CHECK(back.format() == (alpha ? QImage::Format_ARGB32 : QImage::Format_RGB32));
    }
    QImage big(32, 32, QImage::Format_RGB32);
    big.fill(0xff808040u);
    QByteArray lossyBytes;
    CHECK(NtImageCodecs::encode(big, "webp", 80, &lossyBytes));
    CHECK(near(QImage::fromData(lossyBytes).pixel(16, 16), 0xff808040u, 6));

    // An animation: two frames, with their delays and loop count.
    QByteArray anim = bytesOf(kWebpAnimated, sizeof(kWebpAnimated));
    QBuffer buffer(&anim);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    CHECK(reader.format() == "webp");
    CHECK(reader.imageCount() == 2 && reader.supportsAnimation() && reader.loopCount() == 3);
    const QImage first = reader.read();
    CHECK(first.pixel(0, 0) == 0xffff0000u && reader.nextImageDelay() == 100);
    const QImage second = reader.read();
    CHECK(second.pixel(2, 1) == 0xff0000ffu && reader.nextImageDelay() == 250 && reader.currentImageNumber() == 1);
    CHECK(reader.read().isNull());
    CHECK(QImage::fromData(anim).pixel(0, 0) == 0xffff0000u); // QImage takes the first frame
#else
    CHECK(QImage::fromData(bytesOf(kWebpLossless, sizeof(kWebpLossless))).isNull());
    CHECK(!QImageReader::supportedImageFormats().contains("webp"));
#endif
}

static void testReaderSequence() {
    QByteArray gif = bytesOf(kGifSequence, sizeof(kGifSequence));
    QBuffer buffer(&gif);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    CHECK(reader.canRead() && reader.format() == "gif");
    CHECK(reader.imageCount() == 3 && reader.supportsAnimation() && reader.loopCount() == -1);
    CHECK(reader.currentImageNumber() == 0 && reader.nextImageDelay() == 70);
    CHECK(reader.size() == QSize(3, 2));
    CHECK(reader.read().pixel(0, 0) == 0xffff0000u && reader.nextImageDelay() == 70);
    CHECK(reader.read().pixel(1, 1) == 0xff00ff00u && reader.nextImageDelay() == 120);
    CHECK(reader.currentImageNumber() == 1);
    CHECK(reader.read().pixel(2, 0) == 0xff0000ffu && reader.currentImageNumber() == 2);
    CHECK(reader.read().isNull() && reader.errorString() == "No more images");
    CHECK(reader.jumpToImage(1) && reader.read().pixel(0, 0) == 0xff00ff00u);
    CHECK(!reader.jumpToImage(3) && !reader.jumpToNextImage());
    CHECK(reader.jumpToImage(0) && reader.jumpToNextImage() && reader.read().pixel(0, 0) == 0xff00ff00u);

    // A file of one image gives it to every read().
    QByteArray png;
    CHECK(NtImageCodecs::encode(sample(false), "bmp", -1, &png));
    QBuffer single(&png);
    single.open(QIODevice::ReadOnly);
    QImageReader one(&single);
    CHECK(one.imageCount() == 1 && !one.supportsAnimation() && one.loopCount() == 0 && one.nextImageDelay() == 0);
    CHECK(!one.read().isNull() && !one.read().isNull());
    CHECK(!one.jumpToNextImage());
}

static void testFormatChoice() {
    const QList<QByteArray> readable = QImageReader::supportedImageFormats();
    for (const char *name : {"bmp", "cur", "gif", "icns", "ico", "pbm", "pgm", "ppm", "tga", "tif", "tiff", "wbmp",
                             "xbm", "xpm"})
        CHECK(readable.contains(name));
    CHECK(std::is_sorted(readable.begin(), readable.end()));
    const QList<QByteArray> writable = QImageWriter::supportedImageFormats();
    for (const char *name : {"bmp", "ico", "pbm", "pgm", "ppm", "tiff", "wbmp", "xbm", "xpm"})
        CHECK(writable.contains(name));
    CHECK(!writable.contains("gif") && !writable.contains("tga") && !writable.contains("cur"));
    CHECK(QImageReader::supportedMimeTypes().contains("image/gif"));
    CHECK(QImageWriter::supportedMimeTypes().contains("image/tiff"));
#ifdef NT_HAVE_ZLIB
    CHECK(writable.contains("png") && writable.contains("icns"));
#endif

    // Every writable format writes a file that reads back at the same size, found by its signature or, for WBMP,
    // by the name given.
    const QDir dir(QDir::tempPath());
    for (const QByteArray &name : writable) {
        if (name == "jpg" || name == "jpeg" || name == "webp" || name == "icns")
            continue; // lossy, or resized to the icon sizes; tested on their own
        const QString path = dir.filePath(QStringLiteral("nt_imageformats_test.") + QString::fromLatin1(name));
        CHECK(sample(true).save(path));
        QImage back;
        const bool loaded = back.load(path);
        if (!loaded || back.size() != QSize(5, 4))
            std::printf("  (format %s)\n", name.constData());
        CHECK(loaded && back.size() == QSize(5, 4));
        QImageReader reader(path);
        CHECK(reader.format() == (name == "tif" ? QByteArray("tiff")
                                  : name == "dib" ? QByteArray("bmp")
                                  : name == "pnm" ? QByteArray("ppm")
                                                  : name));
        QFile::remove(path);
    }
    // TIFF keeps the alpha channel exactly; PPM drops it.
    QByteArray tiff;
    CHECK(NtImageCodecs::encode(sample(true), "tiff", -1, &tiff) && samePixels(QImage::fromData(tiff), sample(true)));
    QByteArray ppm;
    CHECK(NtImageCodecs::encode(sample(false), "ppm", -1, &ppm) && samePixels(QImage::fromData(ppm), sample(false)));

    // WBMP has no signature: it is read only when the name or the suffix asks for it.
    QImage mono(8, 2, QImage::Format_RGB32);
    mono.fill(0xffffffffu);
    mono.setPixel(3, 1, 0xff000000u);
    QByteArray wbmp;
    CHECK(NtImageCodecs::encode(mono, "wbmp", -1, &wbmp));
    CHECK(QImage::fromData(wbmp).isNull());
    const QImage fromName = QImage::fromData(wbmp, "WBMP");
    CHECK(fromName.size() == QSize(8, 2) && fromName.pixel(3, 1) == 0xff000000u && fromName.pixel(0, 0) == 0xffffffffu);
    QBuffer wbmpBuffer(&wbmp);
    wbmpBuffer.open(QIODevice::ReadOnly);
    QImageReader wbmpReader(&wbmpBuffer, "wbmp");
    CHECK(wbmpReader.read().size() == QSize(8, 2) && wbmpReader.format() == "wbmp");

    // An unknown name writes nothing; data in no format reads nothing.
    QImageWriter writer(dir.filePath(QStringLiteral("nt_imageformats_test.nope")));
    CHECK(!writer.write(sample(false)) && writer.error() == QImageWriter::UnsupportedFormatError);
    QByteArray junk("not an image at all");
    QBuffer junkBuffer(&junk);
    junkBuffer.open(QIODevice::ReadOnly);
    QImageReader junkReader(&junkBuffer);
    CHECK(junkReader.read().isNull() && junkReader.error() == QImageReader::UnsupportedFormatError);
    CHECK(QImageReader::imageFormat(&junkBuffer).isEmpty());
}

static void testMovie() {
    QByteArray gif = bytesOf(kGifSequence, sizeof(kGifSequence));
    QBuffer buffer(&gif);
    buffer.open(QIODevice::ReadOnly);
    QMovie movie(&buffer);
    CHECK(movie.isValid() && movie.frameCount() == 3 && movie.loopCount() == -1 && movie.format() == "gif");
    CHECK(movie.state() == QMovie::NotRunning && movie.currentFrameNumber() == -1 && movie.frameRect().isEmpty());
    CHECK(QMovie::supportedFormats().contains("gif"));

    QList<int> frames;
    QList<QMovie::MovieState> states;
    QSize resized;
    int startedCount = 0;
    QObject::connect(&movie, &QMovie::frameChanged, [&](int n) { frames.append(n); });
    QObject::connect(&movie, &QMovie::stateChanged, [&](QMovie::MovieState s) { states.append(s); });
    QObject::connect(&movie, &QMovie::resized, [&](const QSize &size) { resized = size; });
    QObject::connect(&movie, &QMovie::started, [&] { ++startedCount; });
    movie.setSpeed(400); // 70 and 120 ms frames in a quarter of the time
    movie.start();
    CHECK(startedCount == 1 && movie.state() == QMovie::Running && resized == QSize(3, 2));
    CHECK(movie.currentImage().pixel(0, 0) == 0xffff0000u && movie.nextFrameDelay() == 70 * 100 / 400);
    // It loops forever: the first frame comes round again.
    CHECK(waitFor([&] { return frames.size() >= 5; }));
    CHECK(frames.mid(0, 5) == (QList<int>{0, 1, 2, 0, 1}));
    movie.setPaused(true);
    CHECK(movie.state() == QMovie::Paused);
    const qsizetype seen = frames.size();
    waitFor([] { return false; }, 120);
    CHECK(frames.size() == seen);
    movie.stop();
    CHECK(movie.state() == QMovie::NotRunning && states.contains(QMovie::Paused));
    CHECK(movie.jumpToFrame(2) && movie.currentPixmap().toImage().pixel(0, 0) == 0xff0000ffu);
    CHECK(!movie.jumpToFrame(3) && !movie.jumpToNextFrame());
    CHECK(movie.jumpToFrame(0) && movie.jumpToNextFrame() && movie.currentFrameNumber() == 1);

    // A still image plays its one frame and finishes.
    QByteArray bmp;
    CHECK(NtImageCodecs::encode(sample(false), "bmp", -1, &bmp));
    QBuffer still(&bmp);
    still.open(QIODevice::ReadOnly);
    QMovie one(&still);
    bool finished = false;
    QObject::connect(&one, &QMovie::finished, [&] { finished = true; });
    one.start();
    CHECK(one.frameCount() == 1 && waitFor([&] { return finished; }) && one.state() == QMovie::NotRunning);
    CHECK(one.currentImage().size() == QSize(5, 4));

    // A file that is no image is an error.
    QMovie missing(QStringLiteral("/nonexistent/nt-movie.gif"));
    bool failed = false;
    QObject::connect(&missing, &QMovie::error, [&](QImageReader::ImageReaderError e) {
        failed = e == QImageReader::FileNotFoundError;
    });
    missing.start();
    CHECK(!missing.isValid() && failed && missing.state() == QMovie::NotRunning);

    // A label shows the frames of its movie.
    QBuffer again(&gif);
    again.open(QIODevice::ReadOnly);
    QMovie shown(&again);
    QLabel label;
    label.setText(QStringLiteral("before"));
    label.setMovie(&shown);
    CHECK(label.movie() == &shown && label.text().isEmpty());
    CHECK(label.pixmap().size() == QSize(3, 2) && label.sizeHint().width() >= 3);
    shown.jumpToFrame(1);
    CHECK(label.pixmap().toImage().pixel(0, 0) == 0xff00ff00u);
    label.setText(QStringLiteral("after"));
    CHECK(label.movie() == nullptr);
    shown.jumpToFrame(2);
    CHECK(label.pixmap().isNull());
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    testGif();
    testIco();
    testPnm();
    testXbm();
    testXpm();
    testWbmp();
    testTga();
    testTiff();
    testIcns();
    testWebp();
    testReaderSequence();
    testFormatChoice();
    testMovie();
    if (g_imageFormatFailures == 0)
        std::printf("All image format tests passed\n");
    return g_imageFormatFailures == 0 ? 0 : 1;
}
