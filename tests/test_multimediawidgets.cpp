// MIT License - see LICENSE
//
// QVideoWidget on the offscreen platform: frames drawn in each aspect ratio mode, checked through
// pixels, the capture session finding the widget's sink, and full screen.
#include <QtCore>
#include <QtGui/qscreen.h>
#include <QtMultimedia>
#include <QtMultimediaWidgets>
#include <QtWidgets>

#include <cstdio>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

namespace {

QRgb pixel(const QImage &image, int x, int y) { return reinterpret_cast<const QRgb *>(image.constScanLine(y))[x]; }

bool isColor(QRgb p, int r, int g, int b) {
    const bool ok = std::abs(qRed(p) - r) <= 2 && std::abs(qGreen(p) - g) <= 2 && std::abs(qBlue(p) - b) <= 2;
    if (!ok)
        std::printf("  pixel is %d,%d,%d, expected %d,%d,%d\n", qRed(p), qGreen(p), qBlue(p), r, g, b);
    return ok;
}

QImage render(QWidget &widget) {
    QImage image(widget.size(), QImage::Format_RGB32);
    image.fill(Qt::white);
    widget.render(&image);
    return image;
}

// A frame of size, red.
QVideoFrame redFrame(const QSize &size) {
    QImage image(size, QImage::Format_RGB32);
    image.fill(QColor(255, 0, 0));
    return QVideoFrame(image);
}

} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);

    QVideoWidget widget;
    CHECK(widget.videoSink());
    CHECK(widget.aspectRatioMode() == Qt::KeepAspectRatio);
    widget.resize(100, 50);
    widget.show();

    // Before a frame: black.
    QImage image = render(widget);
    CHECK(isColor(pixel(image, 50, 25), 0, 0, 0));

    // A square frame keeps its shape: black bars left and right.
    widget.videoSink()->setVideoFrame(redFrame(QSize(10, 10)));
    CHECK(widget.sizeHint() == QSize(10, 10));
    image = render(widget);
    CHECK(isColor(pixel(image, 50, 25), 255, 0, 0));
    CHECK(isColor(pixel(image, 10, 25), 0, 0, 0));
    CHECK(isColor(pixel(image, 90, 25), 0, 0, 0));
    CHECK(isColor(pixel(image, 30, 2), 255, 0, 0));

    QList<Qt::AspectRatioMode> modes;
    QObject::connect(&widget, &QVideoWidget::aspectRatioModeChanged, [&](Qt::AspectRatioMode m) { modes.append(m); });
    widget.setAspectRatioMode(Qt::IgnoreAspectRatio);
    image = render(widget);
    CHECK(isColor(pixel(image, 10, 25), 255, 0, 0));
    CHECK(isColor(pixel(image, 98, 48), 255, 0, 0));
    widget.setAspectRatioMode(Qt::KeepAspectRatioByExpanding);
    image = render(widget);
    CHECK(isColor(pixel(image, 2, 2), 255, 0, 0));
    widget.setAspectRatioMode(Qt::KeepAspectRatioByExpanding);
    CHECK(modes == (QList<Qt::AspectRatioMode>{Qt::IgnoreAspectRatio, Qt::KeepAspectRatioByExpanding}));

    // A new frame replaces the picture.
    QImage blue(QSize(4, 2), QImage::Format_RGB32);
    blue.fill(QColor(0, 0, 255));
    widget.videoSink()->setVideoFrame(QVideoFrame(blue));
    CHECK(widget.sizeHint() == QSize(4, 2));
    image = render(widget);
    CHECK(isColor(pixel(image, 50, 25), 0, 0, 255));

    // The session sends frames to the widget's sink.
    QMediaCaptureSession session;
    session.setVideoOutput(&widget);
    CHECK(session.videoOutput() == &widget);
    CHECK(session.videoSink() == widget.videoSink());
    QObject plain;
    session.setVideoOutput(&plain);
    CHECK(session.videoSink() == nullptr);

    // Full screen covers the screen, and goes back.
    QList<bool> full;
    QObject::connect(&widget, &QVideoWidget::fullScreenChanged, [&](bool f) { full.append(f); });
    const QRect normal = widget.geometry();
    widget.setFullScreen(true);
    CHECK(widget.isFullScreen());
    if (QScreen *screen = QGuiApplication::primaryScreen())
        CHECK(widget.geometry() == screen->geometry());
    widget.setFullScreen(false);
    CHECK(!widget.isFullScreen());
    CHECK(widget.geometry() == normal);
    CHECK(full == (QList<bool>{true, false}));

    // QGraphicsVideoItem draws frames inside its video area and reports their size.
    {
        QGraphicsScene scene(0, 0, 100, 50);
        auto *item = new QGraphicsVideoItem;
        CHECK(item->type() == QGraphicsVideoItem::Type);
        CHECK(item->videoSink() && item->videoSink()->parent() == item);
        CHECK(item->size() == QSizeF(320, 240) && item->nativeSize().isEmpty());
        item->setSize(QSizeF(100, 50));
        CHECK(item->boundingRect() == QRectF(0, 0, 100, 50));
        scene.addItem(item);
        QList<QSizeF> sizes;
        QObject::connect(item, &QGraphicsVideoItem::nativeSizeChanged, [&](const QSizeF &s) { sizes.append(s); });
        item->videoSink()->setVideoFrame(redFrame(QSize(20, 20)));
        CHECK(sizes == (QList<QSizeF>{QSizeF(20, 20)}));
        CHECK(item->nativeSize() == QSizeF(20, 20));

        auto draw = [&scene] {
            QImage out(100, 50, QImage::Format_RGB32);
            out.fill(Qt::white);
            QPainter painter(&out);
            scene.render(&painter, QRectF(0, 0, 100, 50), QRectF(0, 0, 100, 50));
            return out;
        };
        QImage out = draw(); // kept square and centred: x 25 to 75
        CHECK(isColor(pixel(out, 50, 25), 255, 0, 0));
        CHECK(isColor(pixel(out, 10, 25), 255, 255, 255));
        item->setAspectRatioMode(Qt::IgnoreAspectRatio);
        out = draw();
        CHECK(isColor(pixel(out, 10, 25), 255, 0, 0));

        QMediaCaptureSession videoSession;
        videoSession.setVideoOutput(item);
        CHECK(videoSession.videoSink() == item->videoSink());
    }

#ifdef NT_HAVE_FFMPEG
    // A player shows its video on the item, and the item can go first while it plays.
    {
        QTemporaryDir dir;
        const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
        const QString clip = dir.filePath(QStringLiteral("clip.mkv"));
        if (ffmpeg.isEmpty() ||
            QProcess::execute(ffmpeg, {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-f"),
                                       QStringLiteral("lavfi"), QStringLiteral("-i"),
                                       QStringLiteral("testsrc=size=160x120:rate=25:duration=1"),
                                       QStringLiteral("-c:v"), QStringLiteral("mpeg4"), clip}) != 0) {
            std::printf("SKIP player on a video item: the ffmpeg program is not there to make a test clip\n");
        } else {
            QGraphicsScene scene;
            auto *item = new QGraphicsVideoItem;
            scene.addItem(item);
            QMediaPlayer player;
            player.setVideoOutput(item);
            CHECK(player.videoSink() == item->videoSink());
            player.setSource(QUrl::fromLocalFile(clip));
            CHECK(player.hasVideo() && !player.hasAudio());
            player.play();
            QElapsedTimer timer;
            timer.start();
            while (item->nativeSize().isEmpty() && timer.elapsed() < 3000)
                QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
            CHECK(item->nativeSize() == QSizeF(160, 120));
            delete item;
            timer.restart();
            while (timer.elapsed() < 100)
                QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
            CHECK(player.isPlaying());
            CHECK(player.videoSink() == nullptr);
        }
    }
#endif

    if (g_failures) {
        std::printf("%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("all multimedia widgets tests passed\n");
    return 0;
}
