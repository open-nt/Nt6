// MIT License - see LICENSE
//
// Tests for the image providers of Nt Quick (QQuickImageProvider, QQuickAsyncImageProvider, texture factories),
// QQuickItem::grabToImage() from C++ and from QML, and QQuickStyle, on the offscreen platform.
#include <QtCore/qcoreapplication.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qfile.h>
#include <QtCore/qtemporarydir.h>
#include <QtCore/qthread.h>
#include <QtCore/qtimer.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qimage.h>
#include <QtQml/QtQml>
#include <QtQuick/QQuickImageProvider>
#include <QtQuick/QQuickItemGrabResult>
#include <QtQuick/qquickitem.h>
#include <QtQuick/qsgtexture.h>
#include <QtQuickControls2/QQuickStyle>

#include "qquickimage_p.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

static QObject *make(QQmlEngine &engine, const char *qml) {
    QQmlComponent component(&engine);
    component.setData(QByteArray(qml), QUrl(QStringLiteral("file:///test.qml")));
    QObject *o = component.create();
    if (!o)
        std::printf("  %s\n", component.errorString().toUtf8().constData());
    return o;
}

static QVariant prop(QObject *o, const char *name) { return o ? o->property(name) : QVariant(); }

static QQuickItem *child(QObject *root, const char *name) {
    return root ? root->findChild<QQuickItem *>(QString::fromLatin1(name)) : nullptr;
}

// The Image status values: Null, Ready, Loading, Error.
enum { Null, Ready, Loading, Error };

static QImage imageOf(QObject *item) {
    auto *image = qobject_cast<QQuickImage *>(item);
    return image ? image->image() : QImage();
}

static int status(QObject *image) { return prop(image, "status").toInt(); }

// Runs the event loop until `done` returns true or `ms` milliseconds have passed; returns `done()`.
static bool waitFor(const std::function<bool()> &done, int ms = 3000) {
    QEventLoop loop;
    QTimer timer;
    timer.setInterval(5);
    QObject::connect(&timer, &QTimer::timeout, &loop, [&] {
        if (done())
            loop.quit();
    });
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    timer.start();
    if (!done())
        loop.exec();
    return done();
}

static void spin() {
    QEventLoop loop;
    QTimer::singleShot(20, &loop, &QEventLoop::quit);
    loop.exec();
}

// Paints images of the colour that the id names: 100 by 50 unless a size is requested.
class ColorProvider : public QQuickImageProvider {
public:
    explicit ColorProvider(Flags flags = Flags()) : QQuickImageProvider(Image, flags) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override {
        ++requests;
        lastId = id;
        lastRequested = requestedSize;
        if (QThread::currentThread() != QCoreApplication::instance()->thread())
            ++threaded;
        if (size)
            *size = QSize(100, 50);
        if (!QColor(id).isValid())
            return QImage();
        QImage image(requestedSize.isValid() ? requestedSize : QSize(100, 50), QImage::Format_ARGB32);
        image.fill(QColor(id));
        return image;
    }
    std::atomic<int> requests{0};
    std::atomic<int> threaded{0};
    QString lastId;
    QSize lastRequested;
};

class TextureProvider : public QQuickImageProvider {
public:
    TextureProvider() : QQuickImageProvider(Texture) {}
    QQuickTextureFactory *requestTexture(const QString &id, QSize *size, const QSize &requestedSize) override {
        (void)requestedSize;
        QImage image(20, 10, QImage::Format_ARGB32);
        image.fill(QColor(id));
        if (size)
            *size = image.size();
        return QQuickTextureFactory::textureFactoryForImage(image);
    }
};

class PixmapProvider : public QQuickImageProvider {
public:
    PixmapProvider() : QQuickImageProvider(Pixmap) {}
    QPixmap requestPixmap(const QString &id, QSize *size, const QSize &requestedSize) override {
        (void)requestedSize;
        QImage image(8, 4, QImage::Format_ARGB32);
        image.fill(QColor(id));
        if (size)
            *size = image.size();
        return QPixmap::fromImage(image);
    }
};

// A response that is finished by the test, with a picture or an error.
class ManualResponse : public QQuickImageResponse {
public:
    QQuickTextureFactory *textureFactory() const override {
        return QQuickTextureFactory::textureFactoryForImage(m_image);
    }
    QString errorString() const override { return m_error; }
    void cancel() override {
        cancelled = true;
        QTimer::singleShot(0, this, [this] { emit finished(); });
    }
    void succeed(const QColor &color) {
        m_image = QImage(30, 15, QImage::Format_ARGB32);
        m_image.fill(color);
        emit finished();
    }
    void fail(const QString &error) {
        m_error = error;
        emit finished();
    }
    bool cancelled = false;

private:
    QImage m_image;
    QString m_error;
};

class ManualProvider : public QQuickAsyncImageProvider {
public:
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override {
        (void)requestedSize;
        lastId = id;
        auto *response = new ManualResponse;
        responses.append(response);
        return response;
    }
    QList<QPointer<ManualResponse>> responses;
    QString lastId;
};

static void testImageProvider() {
    QQmlEngine engine;
    auto *colors = new ColorProvider;
    engine.addImageProvider(QStringLiteral("Colors"), colors);
    CHECK(engine.imageProvider(QStringLiteral("colors")) == colors);
    CHECK(engine.imageProvider(QStringLiteral("COLORS")) == colors);
    CHECK(engine.imageProvider(QStringLiteral("other")) == nullptr);
    CHECK(colors->imageType() == QQmlImageProviderBase::Image);
    CHECK(!colors->flags().testFlag(QQmlImageProviderBase::ForceAsynchronousImageLoading));

    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick 2.15
Item {
    Image { objectName: "plain"; source: "image://colors/red" }
    Image { objectName: "sized"; source: "image://COLORS/blue"; sourceSize: Qt.size(20, 10) }
    Image { objectName: "missing"; source: "image://nothing/red" }
    Image { objectName: "failed"; source: "image://colors/not-a-colour" }
}
)"));
    CHECK(root != nullptr);
    QQuickItem *plain = child(root.get(), "plain");
    CHECK(plain && status(plain) == Ready);
    if (plain) {
        CHECK(plain->implicitWidth() == 100 && plain->implicitHeight() == 50);
        CHECK(prop(plain, "sourceSize").toSize() == QSize(100, 50));
        CHECK(QColor(imageOf(plain).pixel(5, 5)) == QColor(Qt::red));
    }
    QQuickItem *sized = child(root.get(), "sized");
    CHECK(sized && status(sized) == Ready);
    if (sized) {
        CHECK(sized->implicitWidth() == 20 && sized->implicitHeight() == 10);
        CHECK(QColor(imageOf(sized).pixel(1, 1)) == QColor(Qt::blue));
    }
    CHECK(colors->lastRequested == QSize(20, 10) || colors->lastId == QStringLiteral("not-a-colour"));
    CHECK(status(child(root.get(), "missing")) == Error);
    CHECK(status(child(root.get(), "failed")) == Error);
    CHECK(colors->threaded == 0);

    // The id is everything after the provider's slash, also with more slashes.
    if (plain) {
        plain->setProperty("source", QUrl(QStringLiteral("image://colors/dir/green")));
        CHECK(colors->lastId == QStringLiteral("dir/green"));
        CHECK(status(plain) == Error);
        plain->setProperty("source", QUrl(QStringLiteral("image://colors/green")));
        CHECK(status(plain) == Ready);
        CHECK(QColor(imageOf(plain).pixel(5, 5)) == QColor(QStringLiteral("green")));
    }

    // A removed provider is deleted, and its images can no longer be loaded.
    QPointer<ColorProvider> guard(colors);
    engine.removeImageProvider(QStringLiteral("COLORS"));
    CHECK(guard.isNull());
    CHECK(engine.imageProvider(QStringLiteral("colors")) == nullptr);
    if (plain) {
        plain->setProperty("source", QUrl(QStringLiteral("image://colors/red")));
        CHECK(status(plain) == Error);
    }

    // Texture and pixmap providers.
    engine.addImageProvider(QStringLiteral("textures"), new TextureProvider);
    engine.addImageProvider(QStringLiteral("pixmaps"), new PixmapProvider);
    if (plain) {
        plain->setProperty("source", QUrl(QStringLiteral("image://textures/yellow")));
        CHECK(status(plain) == Ready);
        CHECK(plain->implicitWidth() == 20 && plain->implicitHeight() == 10);
        CHECK(QColor(imageOf(plain).pixel(2, 2)) == QColor(Qt::yellow));
        plain->setProperty("source", QUrl(QStringLiteral("image://pixmaps/magenta")));
        CHECK(status(plain) == Ready);
        CHECK(plain->implicitWidth() == 8 && plain->implicitHeight() == 4);
    }

    // The texture factory of an image.
    QImage cyan(6, 3, QImage::Format_ARGB32);
    cyan.fill(Qt::cyan);
    std::unique_ptr<QQuickTextureFactory> factory(QQuickTextureFactory::textureFactoryForImage(cyan));
    CHECK(factory != nullptr);
    if (factory) {
        CHECK(factory->textureSize() == QSize(6, 3));
        CHECK(factory->textureByteCount() == 6 * 3 * 4);
        CHECK(factory->image() == cyan);
        std::unique_ptr<QSGTexture> texture(factory->createTexture(nullptr));
        CHECK(texture != nullptr);
    }
    CHECK(QQuickTextureFactory::textureFactoryForImage(QImage()) == nullptr);
}

static void testThreadedProvider() {
    QQmlEngine engine;
    auto *forced = new ColorProvider(QQmlImageProviderBase::ForceAsynchronousImageLoading);
    auto *plain = new ColorProvider;
    engine.addImageProvider(QStringLiteral("forced"), forced);
    engine.addImageProvider(QStringLiteral("plain"), plain);
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick 2.15
Item {
    Image { objectName: "forced"; source: "image://forced/red" }
    Image { objectName: "async"; asynchronous: true; source: "image://plain/blue" }
}
)"));
    CHECK(root != nullptr);
    QQuickItem *a = child(root.get(), "forced");
    QQuickItem *b = child(root.get(), "async");
    CHECK(a && b);
    if (!a || !b)
        return;
    CHECK(status(a) == Loading || status(a) == Ready);
    CHECK(waitFor([&] { return status(a) == Ready && status(b) == Ready; }));
    CHECK(QColor(imageOf(a).pixel(1, 1)) == QColor(Qt::red));
    CHECK(QColor(imageOf(b).pixel(1, 1)) == QColor(Qt::blue));
    CHECK(forced->threaded == 1);
    CHECK(plain->threaded == 1);
    CHECK(a->implicitWidth() == 100);

    // A source changed while a request runs: only the last one is shown.
    a->setProperty("source", QUrl(QStringLiteral("image://forced/green")));
    a->setProperty("source", QUrl(QStringLiteral("image://forced/yellow")));
    CHECK(waitFor([&] { return status(a) == Ready; }));
    spin();
    CHECK(QColor(imageOf(a).pixel(1, 1)) == QColor(Qt::yellow));

    // An item destroyed while its request runs.
    a->setProperty("source", QUrl(QStringLiteral("image://forced/black")));
    delete a;
    CHECK(waitFor([&] { return forced->requests == 4; }));
    spin();
    QThreadPool::globalInstance()->waitForDone();
    spin();
}

static void testAsyncProvider() {
    QQmlEngine engine;
    auto *provider = new ManualProvider;
    engine.addImageProvider(QStringLiteral("manual"), provider);
    CHECK(provider->imageType() == QQmlImageProviderBase::ImageResponse);
    CHECK(provider->flags().testFlag(QQmlImageProviderBase::ForceAsynchronousImageLoading));
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick 2.15
Image {
    property int changes: 0
    source: "image://manual/first"
    onStatusChanged: changes++
}
)"));
    CHECK(root != nullptr);
    if (!root)
        return;
    CHECK(status(root.get()) == Loading);
    CHECK(prop(root.get(), "progress").toReal() == 0.0);
    CHECK(provider->lastId == QStringLiteral("first"));
    CHECK(provider->responses.size() == 1);
    QPointer<ManualResponse> first = provider->responses.value(0);
    if (first)
        first->succeed(Qt::red);
    CHECK(status(root.get()) == Ready);
    CHECK(prop(root.get(), "progress").toReal() == 1.0);
    auto *item = qobject_cast<QQuickItem *>(root.get());
    CHECK(item && item->implicitWidth() == 30 && item->implicitHeight() == 15);
    CHECK(QColor(imageOf(root.get()).pixel(1, 1)) == QColor(Qt::red));
    spin();
    CHECK(first.isNull()); // deleted after finished()

    // An error.
    root->setProperty("source", QUrl(QStringLiteral("image://manual/second")));
    CHECK(status(root.get()) == Loading);
    QPointer<ManualResponse> second = provider->responses.value(1);
    if (second)
        second->fail(QStringLiteral("no such picture"));
    CHECK(status(root.get()) == Error);
    spin();
    CHECK(second.isNull());

    // A source changed while a response is pending cancels it.
    root->setProperty("source", QUrl(QStringLiteral("image://manual/third")));
    QPointer<ManualResponse> third = provider->responses.value(2);
    root->setProperty("source", QUrl(QStringLiteral("image://manual/fourth")));
    QPointer<ManualResponse> fourth = provider->responses.value(3);
    CHECK(third && third->cancelled);
    CHECK(fourth && !fourth->cancelled);
    CHECK(status(root.get()) == Loading);
    spin();
    CHECK(third.isNull()); // deleted after the finished() that follows cancel()
    CHECK(status(root.get()) == Loading);
    if (fourth)
        fourth->succeed(Qt::blue);
    CHECK(status(root.get()) == Ready);
    CHECK(QColor(imageOf(root.get()).pixel(1, 1)) == QColor(Qt::blue));
    CHECK(prop(root.get(), "changes").toInt() >= 4);

    // An item destroyed while its response is pending cancels it.
    root->setProperty("source", QUrl(QStringLiteral("image://manual/fifth")));
    QPointer<ManualResponse> fifth = provider->responses.value(4);
    root.reset();
    CHECK(fifth && fifth->cancelled);
    spin();
    CHECK(fifth.isNull());
}

static void testGrabFromCpp() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick 2.15
Item {
    width: 60; height: 40
    Rectangle { objectName: "red"; width: 40; height: 20; color: "red"
                Rectangle { x: 20; width: 20; height: 20; color: "blue" } }
    Image { objectName: "shown" }
}
)"));
    CHECK(root != nullptr);
    QQuickItem *red = child(root.get(), "red");
    CHECK(red != nullptr);
    if (!red)
        return;
    QSharedPointer<QQuickItemGrabResult> result = red->grabToImage();
    CHECK(!result.isNull());
    if (result.isNull())
        return;
    bool ready = false;
    QObject::connect(result.data(), &QQuickItemGrabResult::ready, [&ready] { ready = true; });
    CHECK(result->image().isNull()); // not before the event loop runs
    CHECK(waitFor([&] { return ready; }));
    const QImage image = result->image();
    CHECK(image.size() == QSize(40, 20));
    CHECK(QColor(image.pixel(5, 10)) == QColor(Qt::red));
    CHECK(QColor(image.pixel(35, 10)) == QColor(Qt::blue));
    CHECK(prop(result.data(), "image").value<QImage>().size() == QSize(40, 20));
    CHECK(result->url().scheme() == QStringLiteral("itemgrabber"));

    // At a target size.
    QSharedPointer<QQuickItemGrabResult> small = red->grabToImage(QSize(20, 10));
    bool smallReady = false;
    if (small) {
        QObject::connect(small.data(), &QQuickItemGrabResult::ready, [&smallReady] { smallReady = true; });
        CHECK(waitFor([&] { return smallReady; }));
        CHECK(small->image().size() == QSize(20, 10));
        CHECK(QColor(small->image().pixel(2, 5)) == QColor(Qt::red));
        CHECK(QColor(small->image().pixel(17, 5)) == QColor(Qt::blue));
        CHECK(small->url() != result->url());
    }

    // Saved to a file.
    QTemporaryDir dir;
    const QString path = dir.path() + QStringLiteral("/grab.png");
    CHECK(result->saveToFile(path));
    QImage saved;
    CHECK(saved.load(path));
    CHECK(saved.size() == QSize(40, 20));
    CHECK(QColor(saved.pixel(5, 10)) == QColor(Qt::red));
    const QString urlPath = dir.path() + QStringLiteral("/grab-url.png");
    CHECK(result->saveToFile(QUrl::fromLocalFile(urlPath)));
    CHECK(QFile::exists(urlPath));
    CHECK(!result->saveToFile(QUrl(QStringLiteral("http://example.com/grab.png"))));

    // Shown by an Image while the result lives.
    QQuickItem *shown = child(root.get(), "shown");
    if (shown) {
        shown->setProperty("source", result->url());
        CHECK(status(shown) == Ready);
        CHECK(shown->implicitWidth() == 40 && shown->implicitHeight() == 20);
        CHECK(QColor(imageOf(shown).pixel(5, 10)) == QColor(Qt::red));
        const QUrl url = result->url();
        result.reset();
        shown->setProperty("source", QUrl());
        shown->setProperty("source", url);
        CHECK(status(shown) == Error);
    }

    // An item without a size cannot be grabbed.
    QQuickItem empty;
    CHECK(empty.grabToImage().isNull());

    // An item in no window, made in C++.
    QQuickItem *orphan = red;
    orphan->setParentItem(nullptr);
    QSharedPointer<QQuickItemGrabResult> lone = orphan->grabToImage();
    bool loneReady = false;
    if (lone) {
        QObject::connect(lone.data(), &QQuickItemGrabResult::ready, [&loneReady] { loneReady = true; });
        CHECK(waitFor([&] { return loneReady; }));
        CHECK(QColor(lone->image().pixel(5, 5)) == QColor(Qt::red));
    }
    orphan->setParentItem(qobject_cast<QQuickItem *>(root.get()));
}

static void testGrabFromQml() {
    QQmlEngine engine;
    QTemporaryDir dir;
    const QString path = dir.path() + QStringLiteral("/qml.png");
    engine.rootContext()->setContextProperty(QStringLiteral("savePath"), path);
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick 2.15
Item {
    id: root
    width: 100; height: 100
    property string grabbedUrl
    property bool saved: false
    property bool accepted: false
    property bool refused: true
    Rectangle { id: source; width: 50; height: 50; color: "red" }
    Image { id: shown; objectName: "shown" }
    Component.onCompleted: {
        accepted = source.grabToImage(function(result) {
            grabbedUrl = result.url
            shown.source = result.url
            saved = result.saveToFile(savePath)
        }, Qt.size(25, 25))
        refused = source.grabToImage(42)
    }
}
)"));
    CHECK(root != nullptr);
    if (!root)
        return;
    CHECK(prop(root.get(), "accepted").toBool());
    CHECK(!prop(root.get(), "refused").toBool());
    CHECK(waitFor([&] { return !prop(root.get(), "grabbedUrl").toString().isEmpty(); }));
    CHECK(prop(root.get(), "grabbedUrl").toString().startsWith(QStringLiteral("itemgrabber:")));
    CHECK(prop(root.get(), "saved").toBool());
    CHECK(QFile::exists(path));
    QQuickItem *shown = child(root.get(), "shown");
    CHECK(shown && status(shown) == Ready);
    if (shown) {
        CHECK(imageOf(shown).size() == QSize(25, 25));
        CHECK(QColor(imageOf(shown).pixel(3, 3)) == QColor(Qt::red));
    }
}

static void testStyle() {
    ::setenv("QT_QUICK_CONTROLS_STYLE", "Material", 1);
    ::setenv("QT_QUICK_CONTROLS_FALLBACK_STYLE", "Fusion", 1);
    CHECK(QQuickStyle::name() == QStringLiteral("Material"));
    ::setenv("QT_QUICK_CONTROLS_STYLE", "Universal", 1);
    CHECK(QQuickStyle::name() == QStringLiteral("Material")); // read on first use only
    QQuickStyle::setStyle(QStringLiteral("Imagine"));
    CHECK(QQuickStyle::name() == QStringLiteral("Imagine"));
    QQuickStyle::setFallbackStyle(QStringLiteral("Basic"));
    QQuickStyle::setStyle(QString());
    CHECK(QQuickStyle::name() == QStringLiteral("Basic"));
    QQuickStyle::setStyle(QStringLiteral("Basic"));
    CHECK(QQuickStyle::name() == QStringLiteral("Basic"));
    ::unsetenv("QT_QUICK_CONTROLS_STYLE");
    ::unsetenv("QT_QUICK_CONTROLS_FALLBACK_STYLE");
}

int main(int argc, char **argv) {
    ::setenv("QT_QPA_PLATFORM", "offscreen", 1);
    QGuiApplication app(argc, argv);
    testImageProvider();
    testThreadedProvider();
    testAsyncProvider();
    testGrabFromCpp();
    testGrabFromQml();
    testStyle();
    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    else
        std::printf("all Nt Quick image tests passed\n");
    return g_failures ? 1 : 0;
}
