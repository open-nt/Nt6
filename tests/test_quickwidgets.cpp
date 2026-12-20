// MIT License - see LICENSE
//
// Tests for Nt Quick Widgets on the offscreen platform: a QQuickWidget loads a document, sizes itself or its
// root item, paints the scene, and passes clicks and keys on to it.
#include <QtCore/qcoreapplication.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qfile.h>
#include <QtCore/qtemporarydir.h>
#include <QtCore/qtimer.h>
#include <QtGui/qevent.h>
#include <QtQml/qqmlcontext.h>
#include <QtQml/qqmlengine.h>
#include <QtQuick/qquickitem.h>
#include <QtQuickWidgets/qquickwidget.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qboxlayout.h>

#include <cstdio>
#include <cstdlib>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

static void wait(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

static void click(QWidget *widget, QPointF pos) {
    QMouseEvent press(QEvent::MouseButtonPress, pos, widget->mapToGlobal(pos.toPoint()), Qt::LeftButton, Qt::LeftButton,
                      Qt::NoModifier);
    QCoreApplication::sendEvent(widget, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, pos, widget->mapToGlobal(pos.toPoint()), Qt::LeftButton,
                        Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(widget, &release);
}

static QUrl writeDocument(const QTemporaryDir &dir, const char *name, const char *qml) {
    const QString path = dir.filePath(QString::fromLatin1(name));
    QFile file(path);
    if (file.open(QIODevice::WriteOnly))
        file.write(qml);
    return QUrl::fromLocalFile(path);
}

static void testLoadPaintAndInput(const QTemporaryDir &dir) {
    const QUrl url = writeDocument(dir, "panel.qml", R"(
import QtQuick
Rectangle {
    width: 120; height: 80
    color: "#ff0000"
    property int clicks: 0
    property int keys: 0
    property string greeting: message
    focus: true
    Keys.onPressed: (event) => { keys++; if (event.key === Qt.Key_B) color = "#0000ff" }
    MouseArea { anchors.fill: parent; onClicked: parent.clicks++ }
}
)");
    QQuickWidget widget;
    widget.rootContext()->setContextProperty(QStringLiteral("message"), QStringLiteral("hello"));
    QObject::connect(&widget, &QQuickWidget::statusChanged, &widget, [](QQuickWidget::Status) {});
    widget.setSource(url);
    CHECK(widget.status() == QQuickWidget::Ready);
    CHECK(widget.errors().isEmpty());
    QQuickItem *root = widget.rootObject();
    CHECK(root != nullptr);
    if (!root)
        return;
    CHECK(root->property("greeting").toString() == QStringLiteral("hello"));
    CHECK(widget.source() == url);
    CHECK(widget.engine() != nullptr);
    CHECK(widget.quickWindow() != nullptr);
    CHECK(widget.initialSize() == QSize(120, 80));
    CHECK(widget.sizeHint() == QSize(120, 80));

    // SizeViewToRootObject, the default: the widget takes the root item's size.
    CHECK(widget.resizeMode() == QQuickWidget::SizeViewToRootObject);
    widget.show();
    wait(20);
    CHECK(widget.size() == QSize(120, 80));

    // The scene is painted into the widget.
    const QImage frame = widget.grabFramebuffer();
    CHECK(frame.size() == QSize(120, 80) * frame.devicePixelRatio());
    CHECK(frame.pixelColor(10, 10) == QColor(255, 0, 0));
    const QImage painted = widget.grab().toImage();
    CHECK(!painted.isNull() && painted.pixelColor(painted.width() / 2, painted.height() / 2) == QColor(255, 0, 0));

    // Clicks and keys reach the scene.
    click(&widget, QPointF(60, 40));
    CHECK(root->property("clicks").toInt() == 1);
    widget.setFocus();
    wait(10);
    QKeyEvent press(QEvent::KeyPress, Qt::Key_B, Qt::NoModifier, QStringLiteral("b"));
    QCoreApplication::sendEvent(&widget, &press);
    QKeyEvent release(QEvent::KeyRelease, Qt::Key_B, Qt::NoModifier, QStringLiteral("b"));
    QCoreApplication::sendEvent(&widget, &release);
    CHECK(root->property("keys").toInt() == 1);
    const QImage blue = widget.grab().toImage();
    CHECK(!blue.isNull() && blue.pixelColor(blue.width() / 2, blue.height() / 2) == QColor(0, 0, 255));

    // SizeRootObjectToView: the root item follows the widget.
    widget.setResizeMode(QQuickWidget::SizeRootObjectToView);
    widget.resize(200, 100);
    wait(10);
    CHECK(qFuzzyCompare(root->width(), 200.0));
    CHECK(qFuzzyCompare(root->height(), 100.0));
}

static void testInLayoutAndErrors(const QTemporaryDir &dir) {
    const QUrl url = writeDocument(dir, "fill.qml", R"(
import QtQuick
Rectangle { color: "#00ff00" }
)");
    QWidget window;
    auto *layout = new QVBoxLayout(&window);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *widget = new QQuickWidget;
    widget->setResizeMode(QQuickWidget::SizeRootObjectToView);
    widget->setClearColor(Qt::black);
    widget->setSource(url);
    layout->addWidget(widget);
    window.resize(160, 90);
    window.show();
    wait(20);
    QQuickItem *root = widget->rootObject();
    CHECK(root && qFuzzyCompare(root->width(), static_cast<qreal>(widget->width())));
    const QImage image = widget->grab().toImage();
    CHECK(!image.isNull() && image.pixelColor(image.width() / 2, image.height() / 2) == QColor(0, 255, 0));

    // A document that does not load.
    QQuickWidget broken;
    QList<QQuickWidget::Status> statuses;
    QObject::connect(&broken, &QQuickWidget::statusChanged, &broken,
                     [&statuses](QQuickWidget::Status status) { statuses.append(status); });
    broken.setSource(writeDocument(dir, "broken.qml", "import QtQuick\nRectangle { width: }\n"));
    CHECK(broken.status() == QQuickWidget::Error);
    CHECK(!broken.errors().isEmpty());
    CHECK(broken.rootObject() == nullptr);
    CHECK(statuses.contains(QQuickWidget::Error));
}

int main(int argc, char **argv) {
    ::setenv("QT_QPA_PLATFORM", "offscreen", 1);
    QApplication app(argc, argv);
    QTemporaryDir dir;
    CHECK(dir.isValid());
    testLoadPaintAndInput(dir);
    testInLayoutAndErrors(dir);
    if (g_failures) {
        std::printf("%d failure(s)\n", g_failures);
        return EXIT_FAILURE;
    }
    std::printf("all Nt Quick Widgets tests passed\n");
    return EXIT_SUCCESS;
}
