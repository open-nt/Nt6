// MIT License - see LICENSE
//
// Tests for the QtMultimedia QML module on the offscreen platform, against fake backends: VideoOutput drawing the
// frames of its sink with each fill mode, orientation and mirroring; a Camera in a CaptureSession shown in a
// VideoOutput, with ImageCapture's preview in an Image; MediaPlayer with autoPlay; MediaDevices read from a script.
// The test links Nt Multimedia and Nt Quick only: the QML module comes with them.
#include <QtCore/qdir.h>
#include <QtCore/qelapsedtimer.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qtemporarydir.h>
#include <QtCore/qtimer.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qimage.h>
#include <QtMultimedia/qmediaplayer.h>
#include <QtMultimedia/qvideoframe.h>
#include <QtMultimedia/qvideosink.h>
#include <QtQml/qqmlcomponent.h>
#include <QtQml/qqmlengine.h>
#include <QtQuick/qquickitem.h>
#include <QtQuick/qquickview.h>

#include "qaudiobackend_p.h"
#include "qvideobackend_p.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <thread>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

using namespace QtMultimediaPrivate;

namespace {

void spinEvents(int msecs) {
    QEventLoop loop;
    QTimer::singleShot(msecs, &loop, &QEventLoop::quit);
    loop.exec();
}

template <typename F> bool waitFor(F cond, int timeoutMs = 5000) {
    QElapsedTimer timer;
    timer.start();
    while (!cond() && timer.elapsed() < timeoutMs)
        spinEvents(5);
    return cond();
}

bool near(QColor c, int r, int g, int b, int tolerance = 12) {
    const bool ok = std::abs(c.red() - r) <= tolerance && std::abs(c.green() - g) <= tolerance &&
                    std::abs(c.blue() - b) <= tolerance;
    if (!ok)
        std::printf("  pixel is %d,%d,%d, expected %d,%d,%d\n", c.red(), c.green(), c.blue(), r, g, b);
    return ok;
}

// A camera that streams red YUYV frames from a thread of its own.
class FakeCamera : public CameraStream {
public:
    FakeCamera(const QCameraFormat &format, VideoBackend::FrameHandler frames)
        : m_format(format.resolution(), format.pixelFormat()) {
        m_thread = std::thread([this, frames = std::move(frames)] {
            QVideoFrame frame(m_format);
            frame.map(QVideoFrame::WriteOnly);
            for (int y = 0; y < m_format.frameHeight(); ++y) {
                for (int x = 0; x < m_format.frameWidth(); x += 2) {
                    uchar *p = frame.bits(0) + y * frame.bytesPerLine(0) + x * 2;
                    p[0] = 81, p[1] = 90, p[2] = 81, p[3] = 240; // red in BT.601 video range
                }
            }
            frame.unmap();
            while (!m_stop.load()) {
                frames(frame);
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
        });
    }
    ~FakeCamera() override {
        m_stop.store(true);
        m_thread.join();
    }
    FakeCamera(const FakeCamera &) = delete;
    FakeCamera &operator=(const FakeCamera &) = delete;

private:
    QVideoFrameFormat m_format;
    std::atomic<bool> m_stop{false};
    std::thread m_thread;
};

class FakeVideoBackend : public VideoBackend {
public:
    QList<QCameraDevice> videoInputs() override {
        QCameraDevicePrivate info;
        info.id = "fake-cam";
        info.description = QStringLiteral("Fake camera");
        info.isDefault = true;
        info.position = QCameraDevice::BackFace;
        info.videoFormats = {makeCameraFormat(QVideoFrameFormat::Format_YUYV, QSize(64, 48), 5, 30)};
        info.photoResolutions = {QSize(64, 48)};
        return {makeCameraDevice(info)};
    }
    std::unique_ptr<CameraStream> open(const QCameraDevice &, const QCameraFormat &format, FrameHandler frames,
                                       ErrorHandler, QString *) override {
        return std::make_unique<FakeCamera>(format, std::move(frames));
    }
};

// Speakers that take what is played, in real time.
class FakePcm : public AudioPcm {
public:
    qint64 write(const char *, qint64 bytes) override {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        return bytes;
    }
    qint64 read(char *data, qint64 bytes) override {
        std::memset(data, 0, std::size_t(bytes));
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        return bytes;
    }
};

class FakeAudioBackend : public AudioBackend {
public:
    QList<QAudioDevice> devices(QAudioDevice::Mode mode) override {
        QAudioDevicePrivate info;
        info.mode = mode;
        info.isDefault = true;
        info.preferredFormat.setSampleRate(8000);
        info.preferredFormat.setChannelCount(2);
        info.preferredFormat.setSampleFormat(QAudioFormat::Int16);
        info.id = mode == QAudioDevice::Output ? "fake-out" : "fake-in";
        info.description = mode == QAudioDevice::Output ? QStringLiteral("Fake speakers") : QStringLiteral("Fake mic");
        return {makeAudioDevice(info)};
    }
    std::unique_ptr<AudioPcm> open(const QByteArray &, QAudioDevice::Mode, const QAudioFormat &, qint64,
                                   QString *) override {
        return std::make_unique<FakePcm>();
    }
};

void put16(QByteArray &b, quint16 v) { b.append(char(v & 0xff)).append(char(v >> 8)); }
void put32(QByteArray &b, quint32 v) {
    put16(b, quint16(v & 0xffff));
    put16(b, quint16(v >> 16));
}

// Two seconds of silence as a 16-bit stereo WAV file at 8 kHz.
QByteArray silenceWav() {
    const QByteArray samples(8000 * 4 * 2, '\0');
    QByteArray b("RIFF");
    put32(b, quint32(36 + samples.size()));
    b.append("WAVEfmt ");
    put32(b, 16);
    put16(b, 1);
    put16(b, 2);
    put32(b, 8000);
    put32(b, 8000 * 4);
    put16(b, 4);
    put16(b, 16);
    b.append("data");
    put32(b, quint32(samples.size()));
    b.append(samples);
    return b;
}

QObject *child(QObject *root, const char *name) {
    return root ? root->findChild<QObject *>(QString::fromLatin1(name)) : nullptr;
}

// A view of 200 x 100 on a white background with the scene `body` in it.
struct Scene {
    QQuickView view;
    QQuickItem *root = nullptr;

    explicit Scene(const QByteArray &body) {
        view.setResizeMode(QQuickView::SizeRootObjectToView);
        view.resize(200, 100);
        QQmlComponent component(view.engine());
        const QByteArray source =
            "import QtQuick\nimport QtMultimedia\nRectangle {\nwidth: 200; height: 100; color: \"white\"\n" + body +
            "\n}\n";
        component.setData(source, QUrl(QStringLiteral("file:///multimedia.qml")));
        root = qobject_cast<QQuickItem *>(component.create());
        if (!root) {
            std::printf("  %s\n", component.errorString().toUtf8().constData());
            return;
        }
        root->setParentItem(view.contentItem());
        root->setSize(QSizeF(200, 100));
        view.show();
    }
    ~Scene() { delete root; }
    Scene(const Scene &) = delete;
    Scene &operator=(const Scene &) = delete;
    QImage grab() { return view.grabWindow(); }
};

// A frame of `size`: red on the left half and blue on the right.
QVideoFrame halves(QSize size) {
    QImage image(size, QImage::Format_ARGB32);
    image.fill(Qt::red);
    for (int y = 0; y < size.height(); ++y)
        for (int x = size.width() / 2; x < size.width(); ++x)
            image.setPixelColor(x, y, Qt::blue);
    return QVideoFrame(image);
}

void testVideoOutput() {
    Scene scene(R"(VideoOutput { objectName: "out"; anchors.fill: parent })");
    QObject *out = child(scene.root, "out");
    CHECK(out);
    if (!out)
        return;
    auto *sink = out->property("videoSink").value<QVideoSink *>();
    CHECK(sink);
    if (!sink)
        return;
    // The sink is a direct child: a QMediaPlayer or QMediaCaptureSession whose output is the item finds it.
    CHECK(out->findChild<QVideoSink *>(QString(), Qt::FindDirectChildrenOnly) == sink);
    CHECK(out->property("fillMode").toInt() == 1);          // PreserveAspectFit
    CHECK(out->property("endOfStreamPolicy").toInt() == 0); // ClearOutput
    CHECK(near(scene.grab().pixelColor(100, 50), 255, 255, 255));

    // A square frame fits in the middle; the bands on either side stay white.
    sink->setVideoFrame(halves(QSize(20, 20)));
    CHECK(out->property("sourceRect").toRectF() == QRectF(0, 0, 20, 20));
    CHECK(out->property("contentRect").toRectF() == QRectF(50, 0, 100, 100));
    auto *item = qobject_cast<QQuickItem *>(out);
    CHECK(item && item->implicitWidth() == 20 && item->implicitHeight() == 20);
    QImage image = scene.grab();
    CHECK(near(image.pixelColor(60, 50), 255, 0, 0));
    CHECK(near(image.pixelColor(140, 50), 0, 0, 255));
    CHECK(near(image.pixelColor(20, 50), 255, 255, 255));
    CHECK(near(image.pixelColor(180, 50), 255, 255, 255));

    // Stretch fills the item.
    out->setProperty("fillMode", 0);
    CHECK(out->property("contentRect").toRectF() == QRectF(0, 0, 200, 100));
    image = scene.grab();
    CHECK(near(image.pixelColor(10, 50), 255, 0, 0));
    CHECK(near(image.pixelColor(190, 50), 0, 0, 255));

    // Crop covers the item and cuts the rest.
    out->setProperty("fillMode", 2);
    CHECK(out->property("contentRect").toRectF() == QRectF(0, -50, 200, 200));
    image = scene.grab();
    CHECK(near(image.pixelColor(10, 10), 255, 0, 0));
    CHECK(near(image.pixelColor(190, 90), 0, 0, 255));

    // Mirrored swaps the halves.
    out->setProperty("fillMode", 1);
    out->setProperty("mirrored", true);
    image = scene.grab();
    CHECK(near(image.pixelColor(60, 50), 0, 0, 255));
    CHECK(near(image.pixelColor(140, 50), 255, 0, 0));
    out->setProperty("mirrored", false);

    // A quarter turn clockwise puts the left half on top, and turns the content rectangle.
    sink->setVideoFrame(halves(QSize(40, 20)));
    out->setProperty("orientation", 90);
    CHECK(out->property("orientation").toInt() == 90);
    CHECK(out->property("contentRect").toRectF() == QRectF(75, 0, 50, 100));
    CHECK(item && item->implicitWidth() == 20 && item->implicitHeight() == 40);
    image = scene.grab();
    CHECK(near(image.pixelColor(100, 20), 255, 0, 0));
    CHECK(near(image.pixelColor(100, 80), 0, 0, 255));
    out->setProperty("orientation", 45); // not a quarter turn: ignored
    CHECK(out->property("orientation").toInt() == 90);
    out->setProperty("orientation", 0);

    // An empty frame ends the stream: the output clears, unless it keeps the last frame.
    out->setProperty("endOfStreamPolicy", 1);
    sink->setVideoFrame(QVideoFrame());
    CHECK(near(scene.grab().pixelColor(60, 50), 255, 0, 0));
    out->setProperty("endOfStreamPolicy", 0);
    sink->setVideoFrame(QVideoFrame());
    CHECK(near(scene.grab().pixelColor(60, 50), 255, 255, 255));
    sink->setVideoFrame(halves(QSize(20, 20)));
    CHECK(near(scene.grab().pixelColor(60, 50), 255, 0, 0));
    QMetaObject::invokeMethod(out, "clearOutput");
    CHECK(near(scene.grab().pixelColor(60, 50), 255, 255, 255));
}

void testCamera(const QTemporaryDir &dir) {
    Scene scene(R"(
    MediaDevices { id: devices }
    property int cameras: devices.videoInputs.length
    property string cameraName: devices.defaultVideoInput.description
    property int formats: devices.defaultVideoInput.videoFormats.length
    property int formatWidth: devices.defaultVideoInput.videoFormats[0].resolution.width
    CaptureSession {
        camera: Camera { objectName: "camera"; cameraDevice: devices.defaultVideoInput; active: true }
        imageCapture: ImageCapture { id: cap; objectName: "capture" }
        videoOutput: out
    }
    VideoOutput { id: out; objectName: "out"; x: 0; y: 0; width: 100; height: 100; fillMode: VideoOutput.Stretch }
    Image { objectName: "preview"; x: 100; y: 0; width: 100; height: 100; source: cap.preview }
)");
    CHECK(scene.root);
    if (!scene.root)
        return;
    CHECK(scene.root->property("cameras").toInt() == 1);
    CHECK(scene.root->property("cameraName").toString() == QLatin1String("Fake camera"));
    CHECK(scene.root->property("formats").toInt() == 1);
    CHECK(scene.root->property("formatWidth").toInt() == 64);
    QObject *camera = child(scene.root, "camera");
    QObject *capture = child(scene.root, "capture");
    QObject *out = child(scene.root, "out");
    QObject *preview = child(scene.root, "preview");
    CHECK(camera && capture && out && preview);
    if (!camera || !capture || !out || !preview)
        return;
    CHECK(camera->property("active").toBool());
    // The device went from a script back to C++ unchanged.
    CHECK(camera->property("cameraDevice").value<QCameraDevice>().id() == "fake-cam");
    CHECK(waitFor([&] { return near(scene.grab().pixelColor(50, 50), 255, 0, 0, 40); }));
    CHECK(out->property("sourceRect").toRectF() == QRectF(0, 0, 64, 48));

    // A capture's preview is a data URL that the Image shows.
    CHECK(waitFor([&] { return capture->property("readyForCapture").toBool(); }));
    QMetaObject::invokeMethod(capture, "capture");
    CHECK(waitFor([&] { return !capture->property("preview").toString().isEmpty(); }));
    CHECK(capture->property("preview").toString().startsWith(QLatin1String("data:image/png;base64,")));
    CHECK(waitFor([&] { return preview->property("status").toInt() == 1; })); // Image.Ready
    CHECK(near(scene.grab().pixelColor(150, 50), 255, 0, 0, 40));
    // An Image whose source goes empty drops its picture.
    preview->setProperty("source", QUrl());
    CHECK(preview->property("status").toInt() == 0); // Image.Null
    CHECK(near(scene.grab().pixelColor(150, 50), 255, 255, 255));

    const QString path = dir.filePath(QStringLiteral("shot.png"));
    bool saved = false;
    QMetaObject::invokeMethod(capture, "saveToFile", Q_RETURN_ARG(bool, saved), Q_ARG(QUrl, QUrl::fromLocalFile(path)));
    CHECK(saved);
    CHECK(QImage(path).size() == QSize(64, 48));
    camera->setProperty("active", false);
}

void testPlayer(const QTemporaryDir &dir) {
    const QString path = dir.filePath(QStringLiteral("silence.wav"));
    {
        QFile file(path);
        CHECK(file.open(QIODevice::WriteOnly));
        file.write(silenceWav());
    }
    Scene scene("MediaDevices { id: devices }\n"
                "property string speakers: devices.defaultAudioOutput.description\n"
                "property int outputs: devices.audioOutputs.length\n"
                "MediaPlayer { objectName: \"player\"; autoPlay: true; source: \"" +
                QUrl::fromLocalFile(path).toString().toUtf8() +
                "\"\n"
                "    audioOutput: AudioOutput { objectName: \"audio\"; volume: 0.25 }\n"
                "    videoOutput: out }\n"
                "VideoOutput { id: out; objectName: \"out\"; anchors.fill: parent }\n"
                "SoundEffect { objectName: \"effect\"; volume: 0.5 }\n");
    CHECK(scene.root);
    if (!scene.root)
        return;
    CHECK(scene.root->property("speakers").toString() == QLatin1String("Fake speakers"));
    CHECK(scene.root->property("outputs").toInt() == 1);
    auto *player = qobject_cast<QMediaPlayer *>(child(scene.root, "player"));
    QObject *out = child(scene.root, "out");
    QObject *audio = child(scene.root, "audio");
    CHECK(player && out && audio && child(scene.root, "effect"));
    if (!player || !out || !audio)
        return;
    CHECK(player->property("autoPlay").toBool());
    CHECK(qFuzzyCompare(audio->property("volume").toDouble(), 0.25));
    CHECK(player->videoSink() == out->property("videoSink").value<QVideoSink *>());
    // autoPlay started it once every property was set.
    CHECK(waitFor([&] { return player->playbackState() == QMediaPlayer::PlayingState; }));

    // Stopping sends the output an empty frame, which clears it.
    out->property("videoSink").value<QVideoSink *>()->setVideoFrame(halves(QSize(20, 20)));
    CHECK(near(scene.grab().pixelColor(60, 50), 255, 0, 0));
    player->stop();
    CHECK(!player->videoSink()->videoFrame().isValid());
    CHECK(near(scene.grab().pixelColor(60, 50), 255, 255, 255));
}

} // namespace

int main(int argc, char **argv) {
    ::setenv("QT_QPA_PLATFORM", "offscreen", 1);
    QGuiApplication app(argc, argv);
    setVideoBackend(std::make_unique<FakeVideoBackend>());
    setAudioBackend(std::make_unique<FakeAudioBackend>());
    QTemporaryDir dir;
    testVideoOutput();
    testCamera(dir);
    testPlayer(dir);
    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    else
        std::printf("all Nt Multimedia Quick tests passed\n");
    return g_failures ? 1 : 0;
}
