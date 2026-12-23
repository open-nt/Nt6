// MIT License - see LICENSE
//
// The Nt GUI classes and functions added to follow Qt 6 more deeply: input devices and pointer events, the events
// that were missing, QColor's HSV and CMYK, QRgba64 and QColorConstants, QBitmap and masks, QPixmapCache, the new
// QImage functions, QStaticText, QPainterStateGuard and the new QPainter functions. Runs on the offscreen platform.
#include <QtTest>

#include <QtCore/qfile.h>
#include <QtCore/qtemporarydir.h>
#include <QtGui/qbitmap.h>
#include <QtGui/qcolor.h>
#include <QtGui/qevent.h>
#include <QtGui/qfontinfo.h>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qimage.h>
#include <QtGui/qinputdevice.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpainterstateguard.h>
#include <QtGui/qpixmap.h>
#include <QtGui/qpixmapcache.h>
#include <QtGui/qpointingdevice.h>
#include <QtGui/qrgba64.h>
#include <QtGui/qstatictext.h>
#include <QtGui/qtransform.h>

#include "qinputdevice_p.h"

class TestGuiDepth : public QObject {
    Q_OBJECT
private slots:
    void primaryDevices();
    void registeredDevices();
    void mouseEventIsASinglePointEvent();
    void mouseEventStatesAndSequence();
    void hoverWheelEnterEvents();
    void touchEventPointsAndGrabs();
    void tabletAndNativeGestureEvents();
    void otherEvents();
    void applicationStateChangeEvent();
    void colorHsvAndCmyk();
    void colorRgba64AndConstants();
    void imageMirrorSwapInvert();
    void imageTransformed();
    void imageMasks();
    void imageMetadata();
    void imageMonoFormats();
    void bitmapAndPixmapMask();
    void pixmapCache();
    void staticText();
    void painterStateGuard();
    void painterBackgroundAndClip();
    void painterTiledPixmapAndSourceOverloads();
};

void TestGuiDepth::primaryDevices() {
    const QPointingDevice *pointer = QPointingDevice::primaryPointingDevice();
    QVERIFY(pointer);
    QCOMPARE(pointer->type(), QInputDevice::DeviceType::Mouse);
    QCOMPARE(pointer->pointerType(), QPointingDevice::PointerType::Generic);
    QCOMPARE(pointer->maximumPoints(), 1);
    QVERIFY(pointer->hasCapability(QInputDevice::Capability::Position));
    QCOMPARE(QPointingDevice::primaryPointingDevice(), pointer);

    const QInputDevice *keyboard = QInputDevice::primaryKeyboard();
    QVERIFY(keyboard);
    QCOMPARE(keyboard->type(), QInputDevice::DeviceType::Keyboard);
    QVERIFY(QInputDevice::devices().contains(keyboard));
    QVERIFY(QInputDevice::devices().contains(pointer));
    QVERIFY(!pointer->availableVirtualGeometry().isEmpty()); // the offscreen screen
}

void TestGuiDepth::registeredDevices() {
    {
        QPointingDevice pen(QStringLiteral("pen"), 42, QInputDevice::DeviceType::Stylus,
                            QPointingDevice::PointerType::Pen,
                            QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 2,
                            QStringLiteral("seat1"), QPointingDeviceUniqueId::fromNumericId(7));
        QVERIFY(!QInputDevice::devices().contains(&pen)); // constructing does not register
        QInputDevicePrivate::registerDevice(&pen);
        QVERIFY(QInputDevice::devices().contains(&pen));
        QVERIFY(QInputDevice::seatNames().contains(QStringLiteral("seat1")));
        QCOMPARE(QPointingDevice::primaryPointingDevice(QStringLiteral("seat1")), &pen);
        QCOMPARE(pen.uniqueId().numericId(), qint64(7));
        QVERIFY(pen.uniqueId().isValid());
        QVERIFY(!QPointingDeviceUniqueId().isValid());
    }
    // Destroying a device unregisters it.
    for (const QInputDevice *device : QInputDevice::devices())
        QVERIFY(device->systemId() != 42);
}

void TestGuiDepth::mouseEventIsASinglePointEvent() {
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(10, 20), QPointF(5, 6), QPointF(110, 220), Qt::LeftButton,
                      Qt::LeftButton, Qt::ShiftModifier);
    QSinglePointEvent *single = &press;
    QPointerEvent *pointer = single;
    QCOMPARE(single->position(), QPointF(10, 20));
    QCOMPARE(single->scenePosition(), QPointF(5, 6));
    QCOMPARE(single->globalPosition(), QPointF(110, 220));
    QCOMPARE(press.localPos(), QPointF(10, 20));
    QCOMPARE(press.windowPos(), QPointF(5, 6));
    QCOMPARE(press.screenPos(), QPointF(110, 220));
    QCOMPARE(press.globalX(), 110);
    QCOMPARE(press.globalY(), 220);
    QCOMPARE(pointer->pointCount(), qsizetype(1));
    QCOMPARE(pointer->pointingDevice(), QPointingDevice::primaryPointingDevice());
    QCOMPARE(press.device(), QPointingDevice::primaryPointingDevice());
    QCOMPARE(press.deviceType(), QInputDevice::DeviceType::Mouse);
    QCOMPARE(press.pointerType(), QPointingDevice::PointerType::Generic);
    QCOMPARE(press.source(), Qt::MouseEventNotSynthesized);
    QCOMPARE(press.modifiers(), Qt::ShiftModifier);

    // The constructor Nt had before keeps working, and the scene position is the local one.
    QMouseEvent old(QEvent::MouseMove, QPointF(3, 4), QPointF(30, 40), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QCOMPARE(old.scenePosition(), QPointF(3, 4));
    QCOMPARE(old.globalPos(), QPoint(30, 40));

    std::unique_ptr<QMouseEvent> copy(press.clone());
    QCOMPARE(copy->position(), QPointF(10, 20));
    QCOMPARE(copy->button(), Qt::LeftButton);

    QKeyEvent key(QEvent::KeyPress, Qt::Key_A, Qt::NoModifier);
    QCOMPARE(key.device(), QInputDevice::primaryKeyboard());
}

void TestGuiDepth::mouseEventStatesAndSequence() {
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(1, 1), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QVERIFY(press.isBeginEvent());
    QVERIFY(!press.isEndEvent());
    QCOMPARE(press.points().first().state(), QEventPoint::Pressed);

    QMouseEvent move(QEvent::MouseMove, QPointF(2, 2), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QVERIFY(move.isUpdateEvent());
    QCOMPARE(move.points().first().state(), QEventPoint::Updated);

    QMouseEvent release(QEvent::MouseButtonRelease, QPointF(3, 3), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QVERIFY(release.isEndEvent());
    QCOMPARE(release.points().first().state(), QEventPoint::Released);

    release.setAccepted(false);
    QVERIFY(!release.allPointsAccepted());
    release.setAccepted(true);
    QVERIFY(release.allPointsAccepted());
    QVERIFY(release.isAccepted());

    release.setTimestamp(1234);
    QCOMPARE(release.timestamp(), quint64(1234));
    QCOMPARE(release.points().first().timestamp(), ulong(1234));
}

void TestGuiDepth::hoverWheelEnterEvents() {
    QHoverEvent hover(QEvent::HoverMove, QPointF(4, 5), QPointF(40, 50), QPointF(3, 3));
    QCOMPARE(hover.position(), QPointF(4, 5));
    QCOMPARE(hover.globalPosition(), QPointF(40, 50));
    QCOMPARE(hover.oldPosF(), QPointF(3, 3));
    QVERIFY(hover.isUpdateEvent());

    QWheelEvent wheel(QPointF(1, 2), QPointF(10, 20), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier,
                      Qt::ScrollBegin, false);
    QVERIFY(wheel.isBeginEvent());
    QCOMPARE(wheel.position(), QPointF(1, 2));
    QCOMPARE(wheel.angleDelta(), QPoint(0, 120));
    QSinglePointEvent *single = &wheel;
    QCOMPARE(single->globalPosition(), QPointF(10, 20));

    QEnterEvent enter(QPointF(7, 8), QPointF(17, 18), QPointF(70, 80));
    QCOMPARE(enter.position(), QPointF(7, 8));
    QCOMPARE(enter.scenePosition(), QPointF(17, 18));
    QCOMPARE(enter.globalPos(), QPoint(70, 80));
    QEnterEvent oldEnter(QPointF(1, 1), QPointF(2, 2));
    QCOMPARE(oldEnter.type(), QEvent::Enter);
    QCOMPARE(oldEnter.globalPosition(), QPointF(2, 2));
}

void TestGuiDepth::touchEventPointsAndGrabs() {
    QList<QEventPoint> points;
    points.append(QEventPoint(1, QEventPoint::Pressed, QPointF(10, 10), QPointF(110, 110)));
    points.append(QEventPoint(2, QEventPoint::Stationary, QPointF(20, 20), QPointF(120, 120)));
    QTouchEvent touch(QEvent::TouchBegin, QPointingDevice::primaryPointingDevice(), Qt::NoModifier, points);
    QVERIFY(touch.isBeginEvent());
    QCOMPARE(touch.pointCount(), qsizetype(2));
    QCOMPARE(touch.touchPoints().size(), qsizetype(2));
    QCOMPARE(touch.touchPointStates(), Qt::TouchPointStates(Qt::TouchPointPressed | Qt::TouchPointStationary));
    QVERIFY(touch.pointById(2));
    QCOMPARE(touch.pointById(2)->scenePosition(), QPointF(20, 20));
    QVERIFY(!touch.pointById(3));
    QCOMPARE(touch.point(0).device(), QPointingDevice::primaryPointingDevice());

    QObject grabber;
    QObject watcher;
    int grabs = 0;
    QObject::connect(
        QPointingDevice::primaryPointingDevice(), &QPointingDevice::grabChanged,
        [&grabs](QObject *, QPointingDevice::GrabTransition, const QPointerEvent *, const QEventPoint &) { ++grabs; });
    QVERIFY(!touch.allPointsGrabbed());
    touch.setExclusiveGrabber(touch.point(0), &grabber);
    touch.setExclusiveGrabber(touch.point(1), &grabber);
    QCOMPARE(touch.exclusiveGrabber(touch.point(0)), &grabber);
    QVERIFY(touch.allPointsGrabbed());
    QVERIFY(touch.addPassiveGrabber(touch.point(0), &watcher));
    QVERIFY(!touch.addPassiveGrabber(touch.point(0), &watcher));
    QCOMPARE(touch.passiveGrabbers(touch.point(0)).size(), qsizetype(1));
    QVERIFY(touch.removePassiveGrabber(touch.point(0), &watcher));
    QVERIFY(!touch.removePassiveGrabber(touch.point(0), &watcher));
    QCOMPARE(grabs, 4);

    // The constructor with modifiers and no device keeps working.
    QTouchEvent end(QEvent::TouchEnd, Qt::NoModifier, points);
    QVERIFY(end.isEndEvent());
    QCOMPARE(end.pointingDevice(), QPointingDevice::primaryPointingDevice());
    QTouchEvent bare(QEvent::TouchCancel);
    QVERIFY(bare.isEndEvent());
}

void TestGuiDepth::tabletAndNativeGestureEvents() {
    QPointingDevice pen(QStringLiteral("pen"), 99, QInputDevice::DeviceType::Stylus, QPointingDevice::PointerType::Pen,
                        QInputDevice::Capability::Pressure, 1, 1);
    QTabletEvent tablet(QEvent::TabletPress, &pen, QPointF(5, 6), QPointF(50, 60), 0.5, 10.0F, -20.0F, 0.25F, 45.0,
                        3.0F, Qt::NoModifier, Qt::LeftButton, Qt::LeftButton);
    QCOMPARE(tablet.pressure(), 0.5);
    QCOMPARE(tablet.xTilt(), 10.0);
    QCOMPARE(tablet.yTilt(), -20.0);
    QCOMPARE(tablet.tangentialPressure(), 0.25);
    QCOMPARE(tablet.rotation(), 45.0);
    QCOMPARE(tablet.z(), 3.0);
    QCOMPARE(tablet.pointingDevice(), &pen);
    QCOMPARE(tablet.pointerType(), QPointingDevice::PointerType::Pen);
    QVERIFY(tablet.isBeginEvent());

    QNativeGestureEvent zoom(Qt::ZoomNativeGesture, &pen, 2, QPointF(1, 1), QPointF(2, 2), QPointF(3, 3), 0.1,
                             QPointF(4, 5));
    QCOMPARE(zoom.type(), QEvent::NativeGesture);
    QCOMPARE(zoom.gestureType(), Qt::ZoomNativeGesture);
    QCOMPARE(zoom.fingerCount(), 2);
    QCOMPARE(zoom.value(), 0.1);
    QCOMPARE(zoom.delta(), QPointF(4, 5));
    QCOMPARE(zoom.windowPos(), QPointF(2, 2));
}

void TestGuiDepth::otherEvents() {
    QWindowStateChangeEvent state(Qt::WindowMaximized, true);
    QCOMPARE(state.type(), QEvent::WindowStateChange);
    QCOMPARE(state.oldState(), Qt::WindowStates(Qt::WindowMaximized));
    QVERIFY(state.isOverride());

    QStatusTipEvent tip(QStringLiteral("Ready"));
    QCOMPARE(tip.type(), QEvent::StatusTip);
    QCOMPARE(tip.tip(), QStringLiteral("Ready"));

    QWhatsThisClickedEvent clicked(QStringLiteral("#help"));
    QCOMPARE(clicked.href(), QStringLiteral("#help"));

    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("a.txt"));
    QFile out(path);
    QVERIFY(out.open(QIODevice::WriteOnly));
    out.write("hello");
    out.close();
    QFileOpenEvent open(path);
    QCOMPARE(open.type(), QEvent::FileOpen);
    QCOMPARE(open.url(), QUrl::fromLocalFile(path));
    QFile in;
    QVERIFY(open.openFile(in, QIODevice::ReadOnly));
    QCOMPARE(in.readAll(), QByteArray("hello"));
    QFileOpenEvent remote(QUrl(QStringLiteral("https://example.com/x")));
    QVERIFY(remote.file().isEmpty());

    QIconDragEvent drag;
    QVERIFY(!drag.isAccepted());
    QToolBarChangeEvent toolBar(true);
    QVERIFY(toolBar.toggle());
    QPlatformSurfaceEvent surface(QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed);
    QCOMPARE(surface.surfaceEventType(), QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed);

    QScrollPrepareEvent prepare(QPointF(1, 2));
    QVERIFY(!prepare.isAccepted());
    prepare.setViewportSize(QSizeF(100, 50));
    prepare.setContentPosRange(QRectF(0, 0, 400, 0));
    prepare.setContentPos(QPointF(10, 0));
    QCOMPARE(prepare.startPos(), QPointF(1, 2));
    QCOMPARE(prepare.viewportSize(), QSizeF(100, 50));
    QCOMPARE(prepare.contentPosRange(), QRectF(0, 0, 400, 0));
    QCOMPARE(prepare.contentPos(), QPointF(10, 0));
    QScrollEvent scroll(QPointF(20, 0), QPointF(0, 5), QScrollEvent::ScrollUpdated);
    QCOMPARE(scroll.contentPos(), QPointF(20, 0));
    QCOMPARE(scroll.overshootDistance(), QPointF(0, 5));
    QCOMPARE(scroll.scrollState(), QScrollEvent::ScrollUpdated);

    QChildWindowEvent child(QEvent::ChildWindowAdded, nullptr);
    QCOMPARE(child.type(), QEvent::ChildWindowAdded);
    QVERIFY(!child.child());
    std::unique_ptr<QEvent> copy(tip.clone());
    QCOMPARE(static_cast<QStatusTipEvent *>(copy.get())->tip(), QStringLiteral("Ready"));
}

void TestGuiDepth::applicationStateChangeEvent() {
    QApplicationStateChangeEvent event(Qt::ApplicationInactive);
    QCOMPARE(event.type(), QEvent::ApplicationStateChange);
    QCOMPARE(event.applicationState(), Qt::ApplicationInactive);
}

void TestGuiDepth::colorHsvAndCmyk() {
    QColor c;
    c.setHsv(120, 255, 255);
    QCOMPARE(c, QColor(0, 255, 0));
    int h = 0, s = 0, v = 0, a = 0;
    c.getHsv(&h, &s, &v, &a);
    QCOMPARE(h, 120);
    QCOMPARE(s, 255);
    QCOMPARE(v, 255);
    QCOMPARE(a, 255);
    QCOMPARE(c.hsvHue(), 120);
    QVERIFY(qAbs(c.hueF() - 1.0F / 3.0F) < 1e-3F);
    QCOMPARE(c.saturationF(), 1.0F);
    QCOMPARE(c.valueF(), 1.0F);
    QCOMPARE(QColor(128, 128, 128).hueF(), -1.0F);

    const QColor fromF = QColor::fromHsvF(0.5F, 1.0F, 1.0F);
    QCOMPARE(fromF, QColor(0, 255, 255));
    float hf = 0, sf = 0, vf = 0;
    fromF.getHsvF(&hf, &sf, &vf);
    QVERIFY(qAbs(hf - 0.5F) < 1e-3F);

    const QColor red(255, 0, 0);
    QCOMPARE(red.cyan(), 0);
    QCOMPARE(red.magenta(), 255);
    QCOMPARE(red.yellow(), 255);
    QCOMPARE(red.black(), 0);
    QCOMPARE(QColor(Qt::black).black(), 255);
    QCOMPARE(QColor::fromCmyk(0, 255, 255, 0), red);
    QCOMPARE(QColor::fromCmykF(0, 0, 0, 0.5F), QColor(128, 128, 128));
    int cc = 0, mm = 0, yy = 0, kk = 0;
    QColor(0, 128, 255).getCmyk(&cc, &mm, &yy, &kk);
    QCOMPARE(cc, 255);
    QCOMPARE(mm, 127);
    QCOMPARE(yy, 0);
    QCOMPARE(kk, 0);
    QColor set;
    set.setCmykF(1.0F, 0, 0, 0, 0.5F);
    QCOMPARE(set.rgba(), qRgba(0, 255, 255, 128));
    QCOMPARE(set.toCmyk(), set);
    QCOMPARE(set.convertTo(QColor::Hsv), set);

    float r = 0, g = 0, b = 0, al = 0;
    QColor rgbf;
    rgbf.setRgbF(1.0F, 0.5F, 0.0F, 1.0F);
    rgbf.getRgbF(&r, &g, &b, &al);
    QCOMPARE(r, 1.0F);
    QVERIFY(qAbs(g - 0.5F) < 0.01F);
    QCOMPARE(b, 0.0F);
}

void TestGuiDepth::colorRgba64AndConstants() {
    const QRgba64 c = qRgba64(0xffff, 0x8000, 0, 0xffff);
    QCOMPARE(c.red(), quint16(0xffff));
    QCOMPARE(c.green8(), quint8(0x80));
    QCOMPARE(c.toArgb32(), 0xffff8000u);
    QVERIFY(c.isOpaque());
    QCOMPARE(QRgba64::fromArgb32(0x80ff0000u).alpha8(), quint8(0x80));
    const QRgba64 half = QRgba64::fromRgba64(0xffff, 0xffff, 0xffff, 0x8000);
    QCOMPARE(half.premultiplied().red(), quint16(0x8000));
    QCOMPARE(half.premultiplied().unpremultiplied().red(), quint16(0xffff));
    QCOMPARE(QRgba64::fromRgba(255, 0, 0, 255).toRgb16(), ushort(0xf800));
    QCOMPARE(qRed(c), 0xffffu);

    QColor color(255, 128, 0, 64);
    QCOMPARE(color.rgba64(), QRgba64::fromRgba(255, 128, 0, 64));
    QCOMPARE(QColor::fromRgba64(color.rgba64()), color);
    QCOMPARE(QColor(color.rgba64()), color);
    QCOMPARE(QColor::fromRgba64(0xffff, 0, 0), QColor(Qt::red));

    QCOMPARE(QColorConstants::Red, QColor(Qt::red));
    QCOMPARE(QColorConstants::Transparent.alpha(), 0);
    QCOMPARE(QColorConstants::Svg::steelblue, QColor(QStringLiteral("steelblue")));
    QCOMPARE(QColorConstants::Svg::aliceblue.rgb(), qRgb(0xf0, 0xf8, 0xff));
    QVERIFY(QColor::colorNames().contains(QStringLiteral("rebeccapurple")) ||
            QColor::colorNames().contains(QStringLiteral("yellowgreen")));
    QVERIFY(QColor::isValidColorName(QStringLiteral("#123")));
    QVERIFY(!QColor::isValidColorName(QStringLiteral("notacolor")));
}

void TestGuiDepth::imageMirrorSwapInvert() {
    QImage image(2, 2, QImage::Format_ARGB32);
    image.setPixel(0, 0, qRgba(255, 0, 0, 255));
    image.setPixel(1, 0, qRgba(0, 255, 0, 255));
    image.setPixel(0, 1, qRgba(0, 0, 255, 255));
    image.setPixel(1, 1, qRgba(10, 20, 30, 128));

    const QImage vertical = image.mirrored();
    QCOMPARE(vertical.pixel(0, 0), qRgba(0, 0, 255, 255));
    const QImage horizontal = image.mirrored(true, false);
    QCOMPARE(horizontal.pixel(0, 0), qRgba(0, 255, 0, 255));
    const QImage both = image.flipped(Qt::Horizontal | Qt::Vertical);
    QCOMPARE(both.pixel(0, 0), qRgba(10, 20, 30, 128));
    QCOMPARE(image.pixel(0, 0), qRgba(255, 0, 0, 255)); // the original is untouched

    QCOMPARE(image.rgbSwapped().pixel(0, 0), qRgba(0, 0, 255, 255));
    QImage inverted = image;
    inverted.invertPixels();
    QCOMPARE(inverted.pixel(0, 0), qRgba(0, 255, 255, 255));
    QCOMPARE(qAlpha(inverted.pixel(1, 1)), 128);
    inverted = image;
    inverted.invertPixels(QImage::InvertRgba);
    QCOMPARE(qAlpha(inverted.pixel(1, 1)), 127);

    QImage gray(3, 1, QImage::Format_Grayscale8);
    gray.fill(10u);
    gray.invertPixels();
    QCOMPARE(qGray(gray.pixel(0, 0)), 245);
    QCOMPARE(gray.bitPlaneCount(), 8);
    QCOMPARE(image.bitPlaneCount(), 32);
    QCOMPARE(QImage(1, 1, QImage::Format_RGB32).bitPlaneCount(), 24);

    QImage converted = image;
    converted.convertTo(QImage::Format_RGB32);
    QCOMPARE(converted.format(), QImage::Format_RGB32);
    QVERIFY(converted.reinterpretAsFormat(QImage::Format_ARGB32));
    QCOMPARE(converted.format(), QImage::Format_ARGB32);
    QVERIFY(!converted.reinterpretAsFormat(QImage::Format_Grayscale8));
    QCOMPARE(image.convertedTo(QImage::Format_RGBA8888).pixel(1, 0), qRgba(0, 255, 0, 255));
}

void TestGuiDepth::imageTransformed() {
    QImage image(4, 2, QImage::Format_RGB32);
    image.fill(Qt::white);
    image.setPixel(0, 0, qRgb(255, 0, 0));
    const QImage turned = image.transformed(QTransform().rotate(90));
    QCOMPARE(turned.size(), QSize(2, 4));
    QCOMPARE(turned.format(), QImage::Format_RGB32);
    QCOMPARE(turned.pixel(1, 0), qRgb(255, 0, 0));
    const QImage tilted = image.transformed(QTransform().rotate(30), Qt::SmoothTransformation);
    QCOMPARE(tilted.format(), QImage::Format_ARGB32_Premultiplied);
    QVERIFY(tilted.height() > 2);
    QCOMPARE(QImage::trueMatrix(QTransform().rotate(90), 4, 2).map(QPointF(0, 0)), QPointF(2, 0));
}

void TestGuiDepth::imageMasks() {
    QImage image(3, 3, QImage::Format_ARGB32);
    image.fill(qRgba(0, 0, 255, 255));
    image.setPixel(1, 1, qRgba(255, 0, 0, 255));
    image.setPixel(2, 2, qRgba(0, 0, 0, 0));

    const QImage in = image.createMaskFromColor(qRgba(255, 0, 0, 255));
    QCOMPARE(in.pixel(1, 1), qRgb(0, 0, 0));
    QCOMPARE(in.pixel(0, 0), qRgb(255, 255, 255));
    const QImage out = image.createMaskFromColor(qRgba(255, 0, 0, 255), Qt::MaskOutColor);
    QCOMPARE(out.pixel(1, 1), qRgb(255, 255, 255));

    const QImage alpha = image.createAlphaMask();
    QCOMPARE(alpha.pixel(0, 0), qRgb(0, 0, 0));
    QCOMPARE(alpha.pixel(2, 2), qRgb(255, 255, 255));
    QVERIFY(QImage(2, 2, QImage::Format_RGB32).createAlphaMask().isNull());

    QImage framed(5, 5, QImage::Format_RGB32);
    framed.fill(Qt::white);
    framed.setPixel(2, 2, qRgb(0, 0, 0));
    const QImage heuristic = framed.createHeuristicMask();
    QCOMPARE(heuristic.pixel(0, 0), qRgb(255, 255, 255));
    QCOMPARE(heuristic.pixel(2, 2), qRgb(0, 0, 0));
}

void TestGuiDepth::imageMetadata() {
    QImage image(2, 2, QImage::Format_ARGB32);
    image.setText(QStringLiteral("Author"), QStringLiteral("Nt"));
    image.setText(QStringLiteral("Title"), QStringLiteral("Test"));
    QCOMPARE(image.text(QStringLiteral("Author")), QStringLiteral("Nt"));
    QCOMPARE(image.textKeys(), QStringList({QStringLiteral("Author"), QStringLiteral("Title")}));
    QVERIFY(image.text().contains(QStringLiteral("Title: Test")));
    QCOMPARE(image.dotsPerMeterX(), 3780);
    image.setDotsPerMeterX(5000);
    image.setDotsPerMeterY(6000);
    image.setOffset(QPoint(3, 4));
    const QImage copy = image.copy();
    QCOMPARE(copy.text(QStringLiteral("Author")), QStringLiteral("Nt"));
    QCOMPARE(copy.dotsPerMeterX(), 5000);
    QCOMPARE(copy.dotsPerMeterY(), 6000);
    QCOMPARE(copy.offset(), QPoint(3, 4));
    QImage shared = image;
    shared.setText(QStringLiteral("Author"), QStringLiteral("Other"));
    QCOMPARE(image.text(QStringLiteral("Author")), QStringLiteral("Nt")); // detached
    image.setDevicePixelRatio(2.0);
    QCOMPARE(image.deviceIndependentSize(), QSizeF(1, 1));
}

void TestGuiDepth::imageMonoFormats() {
    // Two lines of 10 pixels: 0b1000'0000 0b01... in MSB order.
    const uchar msb[] = {0x80, 0x40, 0, 0, 0x01, 0x00, 0, 0};
    const QImage mono(msb, 10, 2, QImage::Format_Mono);
    QCOMPARE(mono.format(), QImage::Format_RGB32);
    QCOMPARE(mono.pixel(0, 0), qRgb(0, 0, 0));
    QCOMPARE(mono.pixel(1, 0), qRgb(255, 255, 255));
    QCOMPARE(mono.pixel(9, 0), qRgb(0, 0, 0));
    QCOMPARE(mono.pixel(7, 1), qRgb(0, 0, 0));
    const QImage lsb(msb, 10, 2, QImage::Format_MonoLSB);
    QCOMPARE(lsb.pixel(7, 0), qRgb(0, 0, 0));
    QCOMPARE(lsb.pixel(0, 1), qRgb(0, 0, 0));

    const QImage blank(4, 4, QImage::Format_Mono);
    QCOMPARE(blank.pixel(0, 0), qRgb(255, 255, 255));
    QImage colored(2, 1, QImage::Format_ARGB32);
    colored.setPixel(0, 0, qRgba(20, 20, 20, 255));
    colored.setPixel(1, 0, qRgba(20, 20, 20, 10));
    const QImage bits = colored.convertToFormat(QImage::Format_Mono);
    QCOMPARE(bits.pixel(0, 0), qRgb(0, 0, 0));
    QCOMPARE(bits.pixel(1, 0), qRgb(255, 255, 255));
}

void TestGuiDepth::bitmapAndPixmapMask() {
    // A bitmap's pixels have the values of Qt::color0 and Qt::color1, so painting with them sets the bits.
    const QRgb zero = QColor(Qt::color0).rgb();
    const QRgb one = QColor(Qt::color1).rgb();
    QBitmap bitmap(4, 4);
    QCOMPARE(bitmap.toImage().pixel(0, 0), zero);
    {
        QPainter painter(&bitmap);
        painter.fillRect(QRect(0, 0, 2, 4), Qt::color1);
    }
    QCOMPARE(bitmap.toImage().pixel(0, 0), one);
    QCOMPARE(bitmap.toImage().pixel(3, 0), zero);

    QPixmap pixmap(4, 4);
    pixmap.fill(Qt::red);
    QVERIFY(pixmap.mask().isNull()); // opaque
    pixmap.setMask(bitmap);
    QCOMPARE(qAlpha(pixmap.toImage().pixel(0, 0)), 255);
    QCOMPARE(qAlpha(pixmap.toImage().pixel(3, 0)), 0);
    const QBitmap mask = pixmap.mask();
    QVERIFY(!mask.isNull());
    QCOMPARE(mask.toImage().pixel(0, 0), one);
    QCOMPARE(mask.toImage().pixel(3, 0), zero);
    pixmap.setMask(QBitmap());
    QCOMPARE(qAlpha(pixmap.toImage().pixel(3, 0)), 255);

    const uchar xbm[] = {0x01, 0x00}; // first pixel of the first line set, least significant bit first
    const QBitmap fromData = QBitmap::fromData(QSize(8, 2), xbm);
    QCOMPARE(fromData.toImage().pixel(0, 0), one);
    QCOMPARE(fromData.toImage().pixel(1, 0), zero);
    QCOMPARE(QBitmap::fromData(QSize(8, 1), xbm, QImage::Format_Mono).toImage().pixel(7, 0), one);
    QCOMPARE(QBitmap::fromPixmap(fromData).toImage().pixel(0, 0), one); // a bitmap is copied as it is

    QImage dark(2, 1, QImage::Format_RGB32);
    dark.setPixel(0, 0, qRgb(10, 10, 10));
    dark.setPixel(1, 0, qRgb(240, 240, 240));
    const QBitmap fromImage = QBitmap::fromImage(dark);
    QCOMPARE(fromImage.toImage().pixel(0, 0), one);
    QCOMPARE(fromImage.toImage().pixel(1, 0), zero);

    QPixmap two(2, 1);
    two.fill(Qt::blue);
    QPainter painter(&two);
    painter.fillRect(QRect(1, 0, 1, 1), Qt::green);
    painter.end();
    const QBitmap blue = two.createMaskFromColor(Qt::blue);
    QCOMPARE(blue.toImage().pixel(0, 0), one);
    QCOMPARE(blue.toImage().pixel(1, 0), zero);

    QBitmap cleared = fromData;
    cleared.clear();
    QCOMPARE(cleared.toImage().pixel(0, 0), zero);
    const QBitmap turned = fromData.transformed(QTransform().rotate(90));
    QCOMPARE(turned.size(), QSize(2, 8));
    QCOMPARE(turned.toImage().pixel(1, 0), one);
}

void TestGuiDepth::pixmapCache() {
    QPixmapCache::clear();
    QPixmap a(10, 10);
    a.fill(Qt::red);
    QVERIFY(QPixmapCache::insert(QStringLiteral("a"), a));
    QPixmap found;
    QVERIFY(QPixmapCache::find(QStringLiteral("a"), &found));
    QCOMPARE(found.toImage(), a.toImage());
    QVERIFY(!QPixmapCache::find(QStringLiteral("missing"), &found));

    const QPixmapCache::Key key = QPixmapCache::insert(a);
    QVERIFY(key.isValid());
    QPixmap b(5, 5);
    b.fill(Qt::blue);
    QVERIFY(QPixmapCache::replace(key, b));
    QVERIFY(QPixmapCache::find(key, &found));
    QCOMPARE(found.size(), QSize(5, 5));
    QPixmapCache::remove(key);
    QVERIFY(!key.isValid());
    QVERIFY(!QPixmapCache::find(key, &found));

    // A small limit drops the pixmaps used least recently.
    const int limit = QPixmapCache::cacheLimit();
    QCOMPARE(limit, 10240);
    QPixmapCache::setCacheLimit(1000);
    QPixmap big(300, 300); // about 351 KB
    big.fill(Qt::green);
    QVERIFY(QPixmapCache::insert(QStringLiteral("b1"), big));
    QVERIFY(QPixmapCache::insert(QStringLiteral("b2"), big));
    QVERIFY(QPixmapCache::find(QStringLiteral("b1"), &found)); // b1 is now the most recent
    QVERIFY(QPixmapCache::insert(QStringLiteral("b3"), big));
    QVERIFY(!QPixmapCache::find(QStringLiteral("b2"), &found));
    QVERIFY(QPixmapCache::find(QStringLiteral("b1"), &found));
    QPixmap huge(1000, 1000);
    huge.fill(Qt::black);
    QVERIFY(!QPixmapCache::insert(QStringLiteral("huge"), huge));
    QPixmapCache::setCacheLimit(limit);
    QPixmapCache::remove(QStringLiteral("b1"));
    QVERIFY(!QPixmapCache::find(QStringLiteral("b1"), &found));
    QPixmapCache::clear();
    QVERIFY(!QPixmapCache::find(QStringLiteral("a"), &found));
}

void TestGuiDepth::staticText() {
    QStaticText text(QStringLiteral("Speed 120"));
    QCOMPARE(text.textFormat(), Qt::AutoText);
    QCOMPARE(text.textWidth(), -1.0);
    QFont font;
    font.setPixelSize(16);
    text.prepare(QTransform(), font);
    const QSizeF size = text.size();
    QVERIFY(size.width() > 0);
    QVERIFY(size.height() > 0);

    QStaticText wrapped = text;
    wrapped.setText(QStringLiteral("a fairly long line of text that wraps"));
    wrapped.setTextWidth(60);
    wrapped.prepare(QTransform(), font);
    QCOMPARE(wrapped.size().width(), 60.0);
    QVERIFY(wrapped.size().height() > size.height());
    QCOMPARE(text.text(), QStringLiteral("Speed 120")); // copies detach
    QVERIFY(text != wrapped);
    QStaticText same(QStringLiteral("Speed 120"));
    QVERIFY(same == text);

    QImage image(200, 60, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.setFont(font);
    painter.setPen(Qt::black);
    painter.drawStaticText(QPointF(5, 5), text);
    QStaticText rich(QStringLiteral("<b>Bold</b>"));
    rich.setTextFormat(Qt::RichText);
    painter.drawStaticText(5, 30, rich);
    painter.end();
    int dark = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            if (qGray(image.pixel(x, y)) < 128)
                ++dark;
    QVERIFY(rich.size().width() > 0);
    // Without a font (a bare container, as check.sh runs in) text has metrics but draws nothing.
    if (QFontMetrics(font).inFont(QLatin1Char('S')))
        QVERIFY(dark > 20);
}

void TestGuiDepth::painterStateGuard() {
    QImage image(10, 10, QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&image);
    painter.setPen(Qt::red);
    {
        QPainterStateGuard guard(&painter);
        painter.setPen(Qt::blue);
        guard.save();
        painter.setPen(Qt::green);
        guard.restore();
        QCOMPARE(painter.pen().color(), QColor(Qt::blue));
        guard.save();
        painter.setPen(Qt::yellow);
    }
    QCOMPARE(painter.pen().color(), QColor(Qt::red));
    QPainterStateGuard none(&painter, QPainterStateGuard::InitialState::NoSave);
    none.restore(); // nothing saved: nothing happens
    QCOMPARE(painter.pen().color(), QColor(Qt::red));
}

void TestGuiDepth::painterBackgroundAndClip() {
    QImage image(10, 10, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::red);
    QPainter painter(&image);
    QCOMPARE(painter.background().color(), QColor(Qt::white));
    QCOMPARE(painter.backgroundMode(), Qt::TransparentMode);
    painter.eraseRect(QRect(0, 0, 2, 2));
    QCOMPARE(image.pixel(0, 0), 0u); // no background set: transparent
    painter.setBackground(Qt::blue);
    painter.setBackgroundMode(Qt::OpaqueMode);
    painter.eraseRect(QRect(5, 5, 2, 2));
    QCOMPARE(image.pixel(5, 5), qRgb(0, 0, 255));
    QCOMPARE(painter.backgroundMode(), Qt::OpaqueMode);

    painter.setBrushOrigin(3, 4);
    QCOMPARE(painter.brushOrigin(), QPoint(3, 4));
    painter.setLayoutDirection(Qt::RightToLeft);
    QCOMPARE(painter.layoutDirection(), Qt::RightToLeft);
    QVERIFY(!painter.testRenderHint(QPainter::Antialiasing));
    painter.setRenderHint(QPainter::Antialiasing);
    QVERIFY(painter.testRenderHint(QPainter::Antialiasing));

    painter.setClipRect(QRect(0, 0, 8, 8));
    painter.setClipRect(QRect(4, 4, 8, 8), Qt::IntersectClip);
    QCOMPARE(painter.clipBoundingRect(), QRectF(4, 4, 4, 4));
    QCOMPARE(painter.clipPath().boundingRect(), QRectF(4, 4, 4, 4));
    painter.setClipRegion(QRegion(0, 0, 5, 5), Qt::IntersectClip);
    QCOMPARE(painter.clipRegion().boundingRect(), QRect(4, 4, 1, 1));
    painter.setClipRegion(QRegion(), Qt::NoClip);
    QVERIFY(!painter.hasClipping());
    QVERIFY(painter.clipPath().isEmpty());
    QCOMPARE(painter.fontInfo().family(), QFontInfo(painter.font()).family());
    QVERIFY(painter.boundingRect(QRectF(0, 0, 100, 100), Qt::AlignLeft, QStringLiteral("Hi")).width() > 0);
    painter.beginNativePainting();
    painter.endNativePainting();
}

void TestGuiDepth::painterTiledPixmapAndSourceOverloads() {
    QPixmap tile(2, 2);
    tile.fill(Qt::white);
    {
        QPainter p(&tile);
        p.fillRect(QRect(0, 0, 1, 1), Qt::black);
    }
    QImage image(6, 4, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::red);
    QPainter painter(&image);
    painter.drawTiledPixmap(QRect(0, 0, 6, 4), tile);
    QCOMPARE(image.pixel(0, 0), qRgb(0, 0, 0));
    QCOMPARE(image.pixel(2, 2), qRgb(0, 0, 0));
    QCOMPARE(image.pixel(1, 0), qRgb(255, 255, 255));
    image.fill(Qt::red);
    painter.drawTiledPixmap(QRect(0, 0, 6, 4), tile, QPoint(1, 1));
    QCOMPARE(image.pixel(1, 1), qRgb(0, 0, 0));
    QCOMPARE(image.pixel(0, 0), qRgb(255, 255, 255));

    image.fill(Qt::red);
    QImage source(4, 4, QImage::Format_ARGB32_Premultiplied);
    source.fill(Qt::green);
    source.setPixel(2, 2, qRgb(0, 0, 255));
    painter.drawImage(0, 0, source, 2, 2, 1, 1);
    QCOMPARE(image.pixel(0, 0), qRgb(0, 0, 255));
    QCOMPARE(image.pixel(1, 0), qRgb(255, 0, 0));
    painter.drawImage(QPointF(3, 0), source, QRectF(2, 2, 2, 2));
    QCOMPARE(image.pixel(3, 0), qRgb(0, 0, 255));
    QCOMPARE(image.pixel(4, 1), qRgb(0, 255, 0));
    painter.drawPixmap(0, 2, QPixmap::fromImage(source), 2, 2, 1, 1);
    QCOMPARE(image.pixel(0, 2), qRgb(0, 0, 255));
}

QTEST_MAIN(TestGuiDepth)
#include "test_gui_depth.moc"
