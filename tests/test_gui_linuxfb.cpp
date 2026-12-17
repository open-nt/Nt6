// MIT License - see LICENSE
//
// The linuxfb platform end to end, on a plain file in place of /dev/fb0 and with pipes in place of the evdev
// devices: windows painted with QPainter must land in the file, composed in their order, and the mouse, keys and
// touches written to the pipes must reach the windows under them. The parts that need no screen (the keymap, the
// device options, the pixel formats and the KMS configuration) are checked on their own first.
#include <QtGui>

#include "platforms/evdev/qevdevinput_p.h"
#include "platforms/evdev/qevdevkeymap_p.h"
#include "platforms/kms/qkmsdevice_p.h"
#include "platforms/linuxfb/qlinuxfbintegration_p.h"
#include "qpa/qplatformintegration_p.h"
#include "qwindow_p.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>

#include <fcntl.h>
#include <linux/input.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

namespace {

using QtEvdevPrivate::KeyboardState;

void testKeymap() {
    CHECK(QtEvdevPrivate::keyInfo(KEY_A).key == Qt::Key_A);
    CHECK(QtEvdevPrivate::keyInfo(KEY_ENTER).key == Qt::Key_Return);
    CHECK(QtEvdevPrivate::keyInfo(KEY_VOLUMEUP).key == Qt::Key_VolumeUp);
    CHECK(QtEvdevPrivate::keyInfo(0x2ff).key == 0);

    KeyboardState k;
    KeyboardState::Result r = k.key(KEY_A, true);
    CHECK(r.key == Qt::Key_A && r.text == QStringLiteral("a") && r.modifiers == Qt::NoModifier);
    r = k.key(KEY_A, false);
    CHECK(r.text.isEmpty()); // a release types nothing

    r = k.key(KEY_LEFTSHIFT, true);
    CHECK(r.key == Qt::Key_Shift && r.modifiers == Qt::NoModifier); // the press lacks its own modifier, as in Qt
    r = k.key(KEY_1, true);
    CHECK(r.key == Qt::Key_Exclam && r.text == QStringLiteral("!") && r.modifiers == Qt::ShiftModifier);
    r = k.key(KEY_LEFTSHIFT, false);
    CHECK(r.modifiers == Qt::ShiftModifier); // the release still has it
    CHECK(k.modifiers() == Qt::NoModifier);

    k.key(KEY_CAPSLOCK, true);
    k.key(KEY_CAPSLOCK, false);
    CHECK(k.capsLock());
    CHECK(k.key(KEY_B, true).text == QStringLiteral("B"));
    CHECK(k.key(KEY_2, true).text == QStringLiteral("2")); // Caps Lock leaves the digits
    k.key(KEY_CAPSLOCK, true);
    k.key(KEY_CAPSLOCK, false);

    k.key(KEY_LEFTCTRL, true);
    r = k.key(KEY_C, true);
    CHECK(r.key == Qt::Key_C && r.modifiers == Qt::ControlModifier && r.text == QString(QChar(3)));
    k.key(KEY_LEFTCTRL, false);

    // The keypad: digits with Num Lock, the moves without, and KeypadModifier either way.
    r = k.key(KEY_KP7, true);
    CHECK(r.key == Qt::Key_Home && (r.modifiers & Qt::KeypadModifier));
    k.key(KEY_NUMLOCK, true);
    k.key(KEY_NUMLOCK, false);
    r = k.key(KEY_KP7, true);
    CHECK(r.key == Qt::Key_7 && r.text == QStringLiteral("7") && (r.modifiers & Qt::KeypadModifier));

    KeyboardState w;
    w.setWaylandModifiers(1 | 4, 0, 0);
    CHECK(w.modifiers() == (Qt::ShiftModifier | Qt::ControlModifier));
    w.setWaylandModifiers(0, 0, 2);
    CHECK(w.capsLock() && w.key(KEY_Q, true).text == QStringLiteral("Q"));
}

void testDeviceOptions() {
    const QtEvdevPrivate::DeviceOptions o =
        QtEvdevPrivate::parseDeviceOptions(QStringLiteral("/dev/input/event2:rotate=90:invertx:grab=1"));
    CHECK(o.devices == QStringList{QStringLiteral("/dev/input/event2")});
    CHECK(o.rotate == 90 && o.invertX && !o.invertY && o.grab);
    CHECK(QtEvdevPrivate::parseDeviceOptions(QStringLiteral("rotate=45")).rotate == 0);

    QtEvdevPrivate::DeviceOptions t;
    CHECK(QtEvdevPrivate::transformTouch(QPointF(0.25, 0.5), t) == QPointF(0.25, 0.5));
    t.rotate = 90;
    CHECK(QtEvdevPrivate::transformTouch(QPointF(0.0, 0.0), t) == QPointF(1.0, 0.0));
    t.rotate = 180;
    CHECK(QtEvdevPrivate::transformTouch(QPointF(0.25, 0.5), t) == QPointF(0.75, 0.5));
    t.rotate = 0;
    t.invertY = true;
    CHECK(QtEvdevPrivate::transformTouch(QPointF(0.25, 0.25), t) == QPointF(0.25, 0.75));
}

void testConvert() {
    QImage frame(4, 2, QImage::Format_ARGB32_Premultiplied);
    frame.fill(qRgb(255, 0, 0));
    frame.setPixel(1, 0, qRgb(0, 255, 0));
    frame.setPixel(2, 0, qRgb(0, 0, 255));

    // RGB565, as most small panels have it.
    QFbPixelLayout rgb565{16, {11, 5}, {5, 6}, {0, 5}, {0, 0}};
    unsigned char pixels[4 * 2 * 2] = {};
    qFbConvert(frame, frame.rect(), pixels, 8, rgb565);
    const auto at16 = [&pixels](int x, int y) {
        return static_cast<unsigned>(pixels[y * 8 + x * 2] | (pixels[y * 8 + x * 2 + 1] << 8));
    };
    CHECK(at16(0, 0) == 0xf800u);
    CHECK(at16(1, 0) == 0x07e0u);
    CHECK(at16(2, 0) == 0x001fu);
    CHECK(at16(3, 1) == 0xf800u);

    // BGR with alpha (ABGR8888 in memory): the channels move, and the alpha bits are set.
    QFbPixelLayout abgr{32, {0, 8}, {8, 8}, {16, 8}, {24, 8}};
    unsigned char out[4 * 2 * 4] = {};
    qFbConvert(frame, QRect(0, 0, 3, 1), out, 16, abgr);
    CHECK(out[0] == 255 && out[1] == 0 && out[2] == 0 && out[3] == 255);
    CHECK(out[8] == 0 && out[9] == 0 && out[10] == 255 && out[11] == 255);
    CHECK(out[16] == 0); // outside the rectangle: untouched
}

void testKmsConfig() {
    CHECK(QtKmsPrivate::connectorName(11, 1) == QStringLiteral("HDMI1"));
    CHECK(QtKmsPrivate::connectorName(15, 2) == QStringLiteral("Virtual2"));
    QtKmsPrivate::OutputConfig m = QtKmsPrivate::parseMode(QStringLiteral("1280x720@50"));
    CHECK(m.mode == QtKmsPrivate::OutputConfig::Size && m.size == QSize(1280, 720) && m.refresh == 50);
    CHECK(QtKmsPrivate::parseMode(QStringLiteral("off")).mode == QtKmsPrivate::OutputConfig::Off);
    CHECK(QtKmsPrivate::parseMode(QString()).mode == QtKmsPrivate::OutputConfig::Preferred);
    const QtKmsPrivate::Config c = QtKmsPrivate::parseConfig(
        "{ \"device\": \"/dev/dri/card1\", \"outputs\": [ { \"name\": \"HDMI1\", \"mode\": \"800x480\", "
        "\"physicalWidth\": 154, \"physicalHeight\": 86 }, { \"name\": \"VGA1\", \"mode\": \"off\" } ] }");
    CHECK(c.device == QStringLiteral("/dev/dri/card1"));
    CHECK(c.outputs.size() == 2);
    if (c.outputs.size() == 2) {
        CHECK(c.outputs[0].name == QStringLiteral("HDMI1") && c.outputs[0].size == QSize(800, 480));
        CHECK(c.outputs[0].physicalSize == QSizeF(154, 86));
        CHECK(c.outputs[1].mode == QtKmsPrivate::OutputConfig::Off);
    }
    CHECK(QtKmsPrivate::parseConfig("not json").outputs.empty());
}

// A window that fills itself with one color and records what reaches it.
class Window : public QRasterWindow {
public:
    explicit Window(QColor color) : m_color(color) {}

    int paints = 0;
    QList<QPointF> presses;
    QList<QPointF> moves;
    QList<QString> texts;
    QList<int> keys;
    QList<QList<QPointF>> touches; // the positions of the points of each touch event
    QList<QEvent::Type> touchTypes;
    int wheels = 0;

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(QRect(QPoint(0, 0), size()), m_color);
        ++paints;
    }
    void mousePressEvent(QMouseEvent *e) override { presses.append(e->position()); }
    void mouseMoveEvent(QMouseEvent *e) override { moves.append(e->position()); }
    void wheelEvent(QWheelEvent *e) override { wheels += e->angleDelta().y(); }
    void keyPressEvent(QKeyEvent *e) override {
        keys.append(e->key());
        texts.append(e->text());
    }
    void touchEvent(QTouchEvent *e) override {
        QList<QPointF> points;
        for (const QEventPoint &p : e->points())
            points.append(p.position());
        touches.append(points);
        touchTypes.append(e->type());
        e->accept();
    }

private:
    QColor m_color;
};

bool waitFor(const std::function<bool()> &condition) {
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < 3000) {
        QCoreApplication::processEvents();
        usleep(1000);
    }
    QCoreApplication::processEvents();
    return condition();
}

void send(int fd, std::uint16_t type, std::uint16_t code, std::int32_t value) {
    input_event e{};
    e.type = type;
    e.code = code;
    e.value = value;
    const ssize_t written = write(fd, &e, sizeof(e));
    CHECK(written == static_cast<ssize_t>(sizeof(e)));
}

void sync(int fd) { send(fd, EV_SYN, SYN_REPORT, 0); }

constexpr int screenWidth = 320;
constexpr int screenHeight = 240;

// The pixel of the screen at (x, y), from the file: 32 bits, XRGB.
QRgb pixel(const QByteArray &file, int x, int y) {
    const std::size_t at = (static_cast<std::size_t>(y) * screenWidth + static_cast<std::size_t>(x)) * 4;
    if (at + 4 > static_cast<std::size_t>(file.size()))
        return 0;
    std::uint32_t value = 0;
    std::memcpy(&value, file.constData() + at, 4);
    return value | 0xff000000u;
}

QByteArray readFile(const QString &path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

} // namespace

int main(int argc, char **argv) {
    testKeymap();
    testDeviceOptions();
    testConvert();
    testKmsConfig();

    QTemporaryDir dir;
    CHECK(dir.isValid());
    const QString fb = dir.filePath(QStringLiteral("fb"));
    const QString keyboardPipe = dir.filePath(QStringLiteral("keyboard"));
    const QString mousePipe = dir.filePath(QStringLiteral("mouse"));
    const QString touchPipe = dir.filePath(QStringLiteral("touch"));
    {
        QFile file(fb); // empty: the platform sizes it to the screen
        CHECK(file.open(QIODevice::WriteOnly));
    }
    for (const QString &pipe : {keyboardPipe, mousePipe, touchPipe})
        CHECK(mkfifo(pipe.toLocal8Bit().constData(), 0600) == 0);
    // Opened for reading and writing, a pipe never blocks and stays open whoever reads it.
    const int keyboard = open(keyboardPipe.toLocal8Bit().constData(), O_RDWR);
    const int mouse = open(mousePipe.toLocal8Bit().constData(), O_RDWR);
    const int touch = open(touchPipe.toLocal8Bit().constData(), O_RDWR);
    CHECK(keyboard >= 0 && mouse >= 0 && touch >= 0);
    setenv("QT_QPA_EVDEV_KEYBOARD_PARAMETERS", keyboardPipe.toLocal8Bit().constData(), 1);
    setenv("QT_QPA_EVDEV_MOUSE_PARAMETERS", mousePipe.toLocal8Bit().constData(), 1);
    setenv("QT_QPA_EVDEV_TOUCHSCREEN_PARAMETERS", touchPipe.toLocal8Bit().constData(), 1);

    std::vector<char *> args(argv, argv + argc);
    char platform[] = "-platform";
    QByteArray spec = "linuxfb:fb=" + fb.toLocal8Bit() + ":size=320x240:mmsize=81x61";
    args.push_back(platform);
    args.push_back(spec.data());
    int n = static_cast<int>(args.size());
    args.push_back(nullptr);
    QGuiApplication app(n, args.data());
    CHECK(QGuiApplication::platformName() == QStringLiteral("linuxfb"));
    QScreen *screen = QGuiApplication::primaryScreen();
    CHECK(screen && screen->geometry() == QRect(0, 0, screenWidth, screenHeight));
    CHECK(screen && screen->physicalSize() == QSizeF(81, 61));
    CHECK(QFileInfo(fb).size() == screenWidth * screenHeight * 4);

    Window red(Qt::red);
    red.setGeometry(QRect(20, 20, 200, 150));
    red.show();
    Window blue(Qt::blue);
    blue.setGeometry(QRect(150, 100, 100, 80));
    blue.show();
    CHECK(waitFor([&] { return red.paints > 0 && blue.paints > 0; }));
    CHECK(red.geometry() == QRect(20, 20, 200, 150)); // linuxfb leaves the windows where they are
    QByteArray file;
    waitFor([&] {
        file = readFile(fb);
        return pixel(file, 200, 120) == qRgb(0, 0, 255);
    });
    CHECK(pixel(file, 5, 5) == qRgb(0, 0, 0));          // no window: black
    CHECK(pixel(file, 30, 30) == qRgb(255, 0, 0));      // the red window
    CHECK(pixel(file, 200, 120) == qRgb(0, 0, 255));    // the blue window, on top where they overlap
    CHECK(pixel(file, 160, 160) == qRgb(0, 0, 255));    // the blue window below the red one

    // The mouse: moves from the middle of the screen, then a press on the red window.
    const QPoint start = QCursor::pos();
    CHECK(start == screen->geometry().center());
    send(mouse, EV_REL, REL_X, 60 - start.x());
    send(mouse, EV_REL, REL_Y, 60 - start.y());
    sync(mouse);
    CHECK(waitFor([] { return QCursor::pos() == QPoint(60, 60); }));
    CHECK(!red.moves.isEmpty() && red.moves.last() == QPointF(40, 40));
    send(mouse, EV_KEY, BTN_LEFT, 1);
    sync(mouse);
    send(mouse, EV_KEY, BTN_LEFT, 0);
    sync(mouse);
    CHECK(waitFor([&] { return !red.presses.isEmpty(); }));
    CHECK(!red.presses.isEmpty() && red.presses.first() == QPointF(40, 40));
    // The press raised the red window over the blue one, and gave it the focus.
    CHECK(waitFor([&] { return pixel(readFile(fb), 200, 120) == qRgb(255, 0, 0); }));
    CHECK(QGuiApplication::focusWindow() == &red);
    // The cursor is drawn: its outline at the tip, its white fill just inside.
    file = readFile(fb);
    CHECK(pixel(file, 60, 60) == qRgb(0, 0, 0));
    CHECK(pixel(file, 61, 63) == qRgb(255, 255, 255));
    send(mouse, EV_REL, REL_WHEEL, 1);
    sync(mouse);
    CHECK(waitFor([&] { return red.wheels == 120; }));

    // The keyboard: Shift and A type a capital A into the window with the focus.
    send(keyboard, EV_KEY, KEY_LEFTSHIFT, 1);
    send(keyboard, EV_KEY, KEY_A, 1);
    send(keyboard, EV_KEY, KEY_A, 0);
    send(keyboard, EV_KEY, KEY_LEFTSHIFT, 0);
    sync(keyboard);
    CHECK(waitFor([&] { return red.keys.contains(Qt::Key_A); }));
    CHECK(red.texts.contains(QStringLiteral("A")));

    // Touch, multi-touch protocol B, on the part of the blue window that the red one leaves: a pipe has no range, so
    // it reports screen coordinates.
    send(touch, EV_ABS, ABS_MT_SLOT, 0);
    send(touch, EV_ABS, ABS_MT_TRACKING_ID, 7);
    send(touch, EV_ABS, ABS_MT_POSITION_X, 240);
    send(touch, EV_ABS, ABS_MT_POSITION_Y, 170);
    sync(touch);
    CHECK(waitFor([&] { return !blue.touches.isEmpty(); }));
    CHECK(!blue.touches.isEmpty() && blue.touches.first() == QList<QPointF>{QPointF(90, 70)});
    // A second finger, then both up: the sequence stays with the window of the first finger.
    send(touch, EV_ABS, ABS_MT_SLOT, 1);
    send(touch, EV_ABS, ABS_MT_TRACKING_ID, 8);
    send(touch, EV_ABS, ABS_MT_POSITION_X, 30);
    send(touch, EV_ABS, ABS_MT_POSITION_Y, 30);
    sync(touch);
    send(touch, EV_ABS, ABS_MT_SLOT, 0);
    send(touch, EV_ABS, ABS_MT_TRACKING_ID, -1);
    send(touch, EV_ABS, ABS_MT_SLOT, 1);
    send(touch, EV_ABS, ABS_MT_TRACKING_ID, -1);
    sync(touch);
    CHECK(waitFor([&] { return blue.touchTypes.contains(QEvent::TouchEnd); }));
    CHECK(blue.touches.size() >= 2 && blue.touches.at(1).size() == 2);
    CHECK(red.touches.isEmpty());

    // A window that goes away leaves black behind.
    blue.hide();
    CHECK(waitFor([&] { return pixel(readFile(fb), 240, 170) == qRgb(0, 0, 0); }));

    close(keyboard);
    close(mouse);
    close(touch);
    if (g_failures == 0)
        std::printf("linuxfb: all passed\n");
    return g_failures == 0 ? 0 : 1;
}
