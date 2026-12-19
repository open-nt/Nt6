// MIT License - see LICENSE
//
// Tests for what the zephyr platform does to pixels, touches and keys (qzephyrdisplay_p.h), which needs no Zephyr: the
// parts of the display that a write covers, the conversion to each pixel format of Zephyr's display API, how windows
// are composed, the fingers of a touch screen and the keys of a keyboard.
#include "platforms/zephyr/qzephyrdisplay_p.h"

#include <QtGui/qimage.h>

#include <cstdio>
#include <cstring>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

namespace {

using namespace QtZephyrPrivate;

DisplayLayout layoutOf(PixelFormat format, QSize size = QSize(64, 32)) {
    DisplayLayout layout;
    layout.size = size;
    layout.format = format;
    return layout;
}

void testAlignedRect() {
    DisplayLayout rgb = layoutOf(PixelFormat::Rgb565);
    CHECK(alignedRect(QRect(3, 5, 10, 4), rgb) == QRect(3, 5, 10, 4));
    CHECK(alignedRect(QRect(-10, -10, 20, 20), rgb) == QRect(0, 0, 10, 10));
    CHECK(alignedRect(QRect(100, 0, 5, 5), rgb).isEmpty());

    DisplayLayout mono = layoutOf(PixelFormat::Mono01);
    CHECK(alignedRect(QRect(3, 5, 10, 4), mono) == QRect(0, 5, 16, 4));
    mono.monoVtiled = true;
    CHECK(alignedRect(QRect(3, 5, 10, 4), mono) == QRect(3, 0, 10, 16));

    DisplayLayout l4 = layoutOf(PixelFormat::L4);
    CHECK(alignedRect(QRect(3, 0, 2, 1), l4) == QRect(2, 0, 4, 1));

    rgb.fullWidth = true;
    CHECK(alignedRect(QRect(3, 5, 10, 4), rgb) == QRect(0, 5, 64, 4));
}

void testSizes() {
    CHECK(bytesFor(10, 3, layoutOf(PixelFormat::Rgb565)) == 60);
    CHECK(bytesFor(10, 3, layoutOf(PixelFormat::Rgb888)) == 90);
    CHECK(bytesFor(10, 3, layoutOf(PixelFormat::Argb8888)) == 120);
    CHECK(bytesFor(10, 3, layoutOf(PixelFormat::L8)) == 30);
    CHECK(bytesFor(9, 3, layoutOf(PixelFormat::L4)) == 15);
    CHECK(bytesFor(10, 3, layoutOf(PixelFormat::Mono10)) == 6);
    DisplayLayout tiled = layoutOf(PixelFormat::Mono01);
    tiled.monoVtiled = true;
    CHECK(bytesFor(10, 9, tiled) == 20);

    CHECK(bandRows(100, 4000, layoutOf(PixelFormat::Rgb565)) == 10);
    CHECK(bandRows(100, 10, layoutOf(PixelFormat::Rgb565)) == 1);
    CHECK(bandRows(100, 4000, tiled) == 8);
    CHECK(bandRows(100, 100, tiled) == 8);
}

// Converts one row of pixels and returns its bytes.
std::vector<unsigned char> convert(std::vector<std::uint32_t> pixels, int width, int height,
                                   const DisplayLayout &layout) {
    const std::size_t bytes = convertInPlace(pixels.data(), width, height, layout);
    CHECK(bytes == bytesFor(width, height, layout));
    std::vector<unsigned char> out(bytes);
    std::memcpy(out.data(), pixels.data(), bytes);
    return out;
}

void testFormats() {
    const std::uint32_t color = 0xff102030U; // red 0x10, green 0x20, blue 0x30
    const std::vector<std::uint32_t> one{color};
    CHECK((convert(one, 1, 1, layoutOf(PixelFormat::Argb8888)) == std::vector<unsigned char>{0x30, 0x20, 0x10, 0xff}));
    CHECK((convert(one, 1, 1, layoutOf(PixelFormat::Xrgb8888)) == std::vector<unsigned char>{0x30, 0x20, 0x10, 0xff}));
    CHECK((convert(one, 1, 1, layoutOf(PixelFormat::Abgr8888)) == std::vector<unsigned char>{0x10, 0x20, 0x30, 0xff}));
    CHECK((convert(one, 1, 1, layoutOf(PixelFormat::Rgba8888)) == std::vector<unsigned char>{0xff, 0x30, 0x20, 0x10}));
    CHECK((convert(one, 1, 1, layoutOf(PixelFormat::Bgra8888)) == std::vector<unsigned char>{0xff, 0x10, 0x20, 0x30}));
    CHECK((convert(one, 1, 1, layoutOf(PixelFormat::Rgb888)) == std::vector<unsigned char>{0x30, 0x20, 0x10}));
    CHECK((convert(one, 1, 1, layoutOf(PixelFormat::Bgr888)) == std::vector<unsigned char>{0x10, 0x20, 0x30}));

    // Pure red, green and blue in RGB565, little and big endian.
    const std::vector<std::uint32_t> primaries{0xffff0000U, 0xff00ff00U, 0xff0000ffU};
    CHECK((convert(primaries, 3, 1, layoutOf(PixelFormat::Rgb565)) ==
           std::vector<unsigned char>{0x00, 0xf8, 0xe0, 0x07, 0x1f, 0x00}));
    CHECK((convert(primaries, 3, 1, layoutOf(PixelFormat::Rgb565X)) ==
           std::vector<unsigned char>{0xf8, 0x00, 0x07, 0xe0, 0x00, 0x1f}));

    const std::vector<std::uint32_t> grays{0xff000000U, 0xffffffffU, 0xff808080U};
    CHECK((convert(grays, 3, 1, layoutOf(PixelFormat::L8)) == std::vector<unsigned char>{0x00, 0xff, 0x80}));
    CHECK((convert(grays, 3, 1, layoutOf(PixelFormat::Al88)) ==
           std::vector<unsigned char>{0x00, 0xff, 0xff, 0xff, 0x80, 0xff}));
    // L4: the left pixel in the high nibble; an odd width ends in a half byte of zero.
    CHECK((convert(grays, 3, 1, layoutOf(PixelFormat::L4)) == std::vector<unsigned char>{0x0f, 0x80}));

    // Monochrome: white, black, white, white, black, black, black, white, then white.
    const std::vector<std::uint32_t> mono{0xffffffffU, 0xff000000U, 0xffffffffU, 0xffffffffU, 0xff000000U,
                                          0xff000000U, 0xff000000U, 0xffffffffU, 0xffffffffU};
    DisplayLayout m01 = layoutOf(PixelFormat::Mono01);
    CHECK((convert(mono, 9, 1, m01) == std::vector<unsigned char>{0x8d, 0x01}));
    m01.monoMsbFirst = true;
    CHECK((convert(mono, 9, 1, m01) == std::vector<unsigned char>{0xb1, 0x80}));
    DisplayLayout m10 = layoutOf(PixelFormat::Mono10);
    CHECK((convert(mono, 9, 1, m10) == std::vector<unsigned char>{0x72, 0x00}));

    // Vertical tiles: two columns of 9 rows, the first white on even rows, the second all black.
    DisplayLayout tiled = layoutOf(PixelFormat::Mono01);
    tiled.monoVtiled = true;
    std::vector<std::uint32_t> column(18);
    for (int y = 0; y < 9; ++y) {
        column[static_cast<std::size_t>(y) * 2] = y % 2 == 0 ? 0xffffffffU : 0xff000000U;
        column[static_cast<std::size_t>(y) * 2 + 1] = 0xff000000U;
    }
    CHECK((convert(column, 2, 9, tiled) == std::vector<unsigned char>{0x55, 0x00, 0x01, 0x00}));
}

void testCompose() {
    QImage base(4, 4, QImage::Format_ARGB32_Premultiplied);
    base.fill(0xff0000ffU);
    QImage over(2, 2, QImage::Format_ARGB32_Premultiplied);
    over.fill(0xffffffffU);
    QImage half(1, 1, QImage::Format_ARGB32_Premultiplied);
    half.fill(0x80800000U); // red at half alpha, premultiplied

    std::vector<std::uint32_t> out(16);
    compose({Layer{&base, QPoint(0, 0)}}, QRect(0, 0, 4, 4), out.data());
    CHECK(out[0] == 0xff0000ffU && out[15] == 0xff0000ffU);

    // Nothing at all is black.
    compose({}, QRect(0, 0, 4, 4), out.data());
    CHECK(out[5] == 0xff000000U);

    // A dialog over a scrim: what is below is dimmed, the dialog is not.
    Layer dialog{&over, QPoint(1, 1)};
    dialog.scrim = 128;
    compose({Layer{&base, QPoint(0, 0)}, dialog}, QRect(0, 0, 4, 4), out.data());
    CHECK(out[0] == 0xff00007fU);
    CHECK(out[5] == 0xffffffffU);

    // Only the part asked for, in rows of its width.
    std::vector<std::uint32_t> part(2);
    compose({Layer{&base, QPoint(0, 0)}, Layer{&over, QPoint(2, 2)}}, QRect(1, 2, 2, 1), part.data());
    CHECK(part[0] == 0xff0000ffU && part[1] == 0xffffffffU);

    // A premultiplied pixel over an opaque one.
    compose({Layer{&base, QPoint(0, 0)}, Layer{&half, QPoint(0, 0)}}, QRect(0, 0, 1, 1), out.data());
    CHECK(out[0] == 0xff80007fU);

    // Rounded corners: the corner pixel of a big image is mostly what is below, its middle is the image.
    QImage big(20, 20, QImage::Format_ARGB32_Premultiplied);
    big.fill(0xffffffffU);
    Layer rounded{&big, QPoint(0, 0)};
    rounded.radius = 8;
    std::vector<std::uint32_t> corner(400);
    compose({rounded}, QRect(0, 0, 20, 20), corner.data());
    CHECK(corner[0] == 0xff000000U);
    CHECK(corner[10 * 20 + 10] == 0xffffffffU);
    CHECK(corner[19 * 20 + 19] == 0xff000000U);
    rounded.squareBottom = true;
    compose({rounded}, QRect(0, 0, 20, 20), corner.data());
    CHECK(corner[0] == 0xff000000U);
    CHECK(corner[19 * 20 + 19] == 0xffffffffU);
}

void testTouch() {
    TouchTracker tracker;
    CHECK(tracker.sync().empty());

    // One finger, with no slots: down, moved, held, up.
    tracker.position(0, 10);
    tracker.position(1, 20);
    tracker.contact(true);
    std::vector<TouchPoint> points = tracker.sync();
    CHECK(points.size() == 1 && points[0].state == TouchState::Pressed && points[0].position == QPoint(10, 20));
    CHECK(tracker.anyDown());
    tracker.position(0, 15);
    points = tracker.sync();
    CHECK(points.size() == 1 && points[0].state == TouchState::Moved && points[0].position == QPoint(15, 20));
    CHECK(tracker.sync().empty());
    tracker.contact(false);
    points = tracker.sync();
    CHECK(points.size() == 1 && points[0].state == TouchState::Released);
    CHECK(!tracker.anyDown());

    // Two fingers in slots: the second comes down while the first stays.
    tracker.slot(0);
    tracker.position(0, 1);
    tracker.position(1, 1);
    tracker.contact(true);
    CHECK(tracker.sync().size() == 1);
    tracker.slot(1);
    tracker.position(0, 50);
    tracker.position(1, 60);
    tracker.contact(true);
    points = tracker.sync();
    CHECK(points.size() == 2);
    CHECK(points.size() == 2 && points[0].id == 0 && points[0].state == TouchState::Stationary);
    CHECK(points.size() == 2 && points[1].id == 1 && points[1].state == TouchState::Pressed &&
          points[1].position == QPoint(50, 60));
    tracker.slot(0);
    tracker.contact(false);
    points = tracker.sync();
    CHECK(points.size() == 2 && points[0].state == TouchState::Released && points[1].state == TouchState::Stationary);
    tracker.slot(1);
    tracker.contact(false);
    CHECK(tracker.sync().size() == 1);
    CHECK(!tracker.anyDown());

    // A slot past the last one is the last one.
    tracker.slot(99);
    tracker.contact(true);
    points = tracker.sync();
    CHECK(points.size() == 1 && points[0].id == TouchTracker::kMaxSlots - 1);
}

void testKeys() {
    QString text;
    CHECK(qtKeyForCode(30, false, &text) == Qt::Key_A && text == QLatin1String("a"));
    text.clear();
    CHECK(qtKeyForCode(44, true, &text) == Qt::Key_Z && text == QLatin1String("Z"));
    text.clear();
    CHECK(qtKeyForCode(2, false, &text) == Qt::Key_1 && text == QLatin1String("1"));
    text.clear();
    CHECK(qtKeyForCode(11, false, &text) == Qt::Key_0 && text == QLatin1String("0"));
    text.clear();
    CHECK(qtKeyForCode(3, true, &text) == Qt::Key_2 && text == QLatin1String("@"));
    text.clear();
    CHECK(qtKeyForCode(53, true, &text) == Qt::Key_Question && text == QLatin1String("?"));
    text.clear();
    CHECK(qtKeyForCode(57, false, &text) == Qt::Key_Space && text == QLatin1String(" "));
    text.clear();
    CHECK(qtKeyForCode(28, false, &text) == Qt::Key_Return);
    text.clear();
    CHECK(qtKeyForCode(14, false, &text) == Qt::Key_Backspace && text.isEmpty());
    CHECK(qtKeyForCode(42, false, &text) == Qt::Key_Shift);
    CHECK(qtKeyForCode(103, false, &text) == Qt::Key_Up);
    CHECK(qtKeyForCode(59, false, &text) == Qt::Key_F1);
    CHECK(qtKeyForCode(88, false, &text) == Qt::Key_F12);
    CHECK(qtKeyForCode(158, false, &text) == Qt::Key_Back);
    CHECK(qtKeyForCode(240, false, &text) == Qt::Key_unknown && text.isEmpty());
}

} // namespace

int main() {
    testAlignedRect();
    testSizes();
    testFormats();
    testCompose();
    testTouch();
    testKeys();
    if (g_failures == 0)
        std::printf("All Zephyr display tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
