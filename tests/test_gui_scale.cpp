// MIT License - see LICENSE
//
// Tests of drawing on a screen with a device pixel ratio of 2, on the offscreen platform: the
// painter scales its coordinates, and windows and widgets keep their size in window coordinates
// while their pixels double.
#include <QtCore>
#include <QtGui/qguiapplication.h>
#include <QtGui/qimage.h>
#include <QtGui/qpainter.h>
#include <QtGui/qrasterwindow.h>
#include <QtGui/qscreen.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qwidget.h>

#include "platforms/offscreen/qoffscreenintegration_p.h"

#include <cstdio>
#include <functional>
#include <cstdlib>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

namespace {

const QRgb kRed = 0xffff0000u;
const QRgb kWhite = 0xffffffffu;

QImage scaledImage(int w, int h) {
    QImage image(w * 2, h * 2, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(2.0);
    image.fill(Qt::white);
    return image;
}

int inkCount(const QImage &image) {
    int n = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            if (image.pixel(x, y) != kWhite)
                ++n;
    return n;
}

class RedWindow : public QRasterWindow {
public:
    int paints = 0;

protected:
    void paintEvent(QPaintEvent *) override {
        ++paints;
        QPainter p(this);
        p.fillRect(0, 0, width(), height(), Qt::white);
        p.fillRect(10, 5, 10, 10, Qt::red);
    }
};

void testScreen() {
    QScreen *screen = QGuiApplication::primaryScreen();
    CHECK(screen->devicePixelRatio() == 2.0);

    RedWindow w;
    w.resize(40, 30);
    w.show();
    CHECK(w.devicePixelRatio() == 2.0);
    CHECK(w.size() == QSize(40, 30));
}

void testImage() {
    QImage image(10, 6, QImage::Format_ARGB32_Premultiplied);
    CHECK(image.devicePixelRatio() == 1.0);
    image.setDevicePixelRatio(0.5); // below 1 is ignored
    CHECK(image.devicePixelRatio() == 1.0);
    image.setDevicePixelRatio(2.0);
    CHECK(image.devicePixelRatio() == 2.0 && image.width() == 10 && image.height() == 6);
    QImage shared = image;
    shared.setDevicePixelRatio(3.0); // detaches; the first image keeps its ratio
    CHECK(image.devicePixelRatio() == 2.0 && shared.devicePixelRatio() == 3.0);
    CHECK(image.copy(1, 1, 4, 4).devicePixelRatio() == 2.0);
    CHECK(image.convertToFormat(QImage::Format_ARGB32).devicePixelRatio() == 2.0);
}

void testPrimitives() {
    // Rectangles
    QImage image = scaledImage(10, 10);
    {
        QPainter p(&image);
        p.fillRect(1, 2, 3, 2, Qt::red);
    }
    CHECK(image.pixel(2, 4) == kRed && image.pixel(7, 7) == kRed);
    CHECK(image.pixel(1, 4) == kWhite && image.pixel(8, 4) == kWhite);
    CHECK(image.pixel(2, 3) == kWhite && image.pixel(2, 8) == kWhite);
    CHECK(inkCount(image) == 6 * 4);

    // The outline of a rectangle is centred on its edges, two device pixels wide; the bevel join cuts the pixel at
    // the outer corner on the left, whose centre lies on its edge, and keeps the one on the right, as in Qt.
    image.fill(Qt::white);
    {
        QPainter p(&image);
        p.setPen(Qt::red);
        p.setBrush(Qt::NoBrush);
        p.drawRect(1, 1, 5, 4);
    }
    CHECK(image.pixel(1, 2) == kRed && image.pixel(12, 2) == kRed && image.pixel(1, 9) == kRed);
    CHECK(image.pixel(12, 10) == kRed && image.pixel(12, 1) == kRed && image.pixel(2, 1) == kRed);
    CHECK(image.pixel(1, 1) == kWhite && image.pixel(1, 10) == kWhite && image.pixel(0, 2) == kWhite &&
          image.pixel(13, 2) == kWhite);
    CHECK(image.pixel(6, 6) == kWhite);
    CHECK(inkCount(image) == 12 * 10 - 8 * 6 - 2);

    // Lines, points and the pen width
    image.fill(Qt::white);
    {
        QPainter p(&image);
        p.setPen(Qt::red);
        p.drawLine(0, 3, 4, 3);
        p.drawPoint(7, 7);
    }
    // A pen of one unit is two device pixels wide, centred on the line, as in Qt; the cap adds half the width at
    // each end.
    CHECK(image.pixel(0, 5) == kRed && image.pixel(8, 6) == kRed && image.pixel(9, 5) == kWhite &&
          image.pixel(0, 4) == kWhite && image.pixel(0, 7) == kWhite);
    CHECK(image.pixel(13, 13) == kRed && image.pixel(14, 14) == kRed && image.pixel(12, 13) == kWhite &&
          image.pixel(15, 14) == kWhite);
    CHECK(inkCount(image) == 9 * 2 + 4);

    // Translation and clipping work in the painter's coordinates
    image.fill(Qt::white);
    {
        QPainter p(&image);
        p.translate(2, 1);
        p.setClipRect(QRect(0, 0, 2, 2));
        p.fillRect(0, 0, 9, 9, Qt::red);
        CHECK(p.translation() == QPoint(2, 1));
        CHECK(p.clipRegion().boundingRect() == QRect(0, 0, 2, 2));
    }
    CHECK(image.pixel(4, 2) == kRed && image.pixel(7, 5) == kRed);
    CHECK(image.pixel(3, 2) == kWhite && image.pixel(8, 5) == kWhite && image.pixel(4, 6) == kWhite);
    CHECK(inkCount(image) == 16);

    // An ellipse fills its rectangle
    image.fill(Qt::white);
    {
        QPainter p(&image);
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::red);
        p.drawEllipse(2, 2, 6, 6);
    }
    CHECK(image.pixel(10, 10) == kRed && image.pixel(4, 4) == kWhite && image.pixel(4, 10) == kRed);
    CHECK(image.pixel(3, 10) == kWhite && image.pixel(10, 3) == kWhite);
}

// The height of the ink in the column x of the device pixels.
int inkHeight(const QImage &image, int x) {
    int n = 0;
    for (int y = 0; y < image.height(); ++y)
        n += image.pixel(x, y) != kWhite ? 1 : 0;
    return n;
}

void testPathPens() {
    // A wide pen on a path is as wide as the painter's coordinates say, which is twice as many device pixels; it
    // used to be scaled by the ratio twice.
    for (const bool antialias : {false, true}) {
        QImage image = scaledImage(20, 20);
        {
            QPainter p(&image);
            p.setRenderHint(QPainter::Antialiasing, antialias);
            QPen pen(Qt::red, 4.0);
            pen.setCapStyle(Qt::FlatCap);
            p.setPen(pen);
            QPainterPath path;
            path.moveTo(2, 10);
            path.lineTo(18, 10);
            p.drawPath(path);
        }
        const int height = inkHeight(image, 20);
        std::printf("4-unit pen at ratio 2%s: %d device pixels\n", antialias ? ", antialiased" : "", height);
        CHECK(antialias ? height >= 8 && height <= 9 : height == 8);
    }
    // A diagonal line, which takes the path route, gets the same width as a straight one.
    {
        QImage image = scaledImage(20, 20);
        {
            QPainter p(&image);
            p.setPen(QPen(Qt::red, 3.0, Qt::SolidLine, Qt::FlatCap));
            p.drawLine(QLineF(2, 2, 18, 18));
        }
        // Across a 45 degree line of 6 device pixels, a column holds about 6 * sqrt(2) of them.
        const int height = inkHeight(image, 20);
        CHECK(height >= 7 && height <= 10);
    }
    // A cosmetic pen keeps its width in device-independent pixels too: 1 becomes 2 device pixels.
    {
        QImage image = scaledImage(20, 20);
        {
            QPainter p(&image);
            QPen pen(Qt::red, 1.0);
            pen.setCosmetic(true);
            pen.setCapStyle(Qt::FlatCap);
            p.setPen(pen);
            p.scale(2, 2); // ignored by a cosmetic pen
            QPainterPath path;
            path.moveTo(1, 5);
            path.lineTo(9, 5);
            p.drawPath(path);
        }
        CHECK(inkHeight(image, 20) == 2);
    }
}

void testImages() {
    QImage source(2, 2, QImage::Format_ARGB32_Premultiplied);
    source.fill(Qt::red);
    QImage target = scaledImage(10, 10);
    {
        QPainter p(&target);
        p.drawImage(1, 1, source); // 2 by 2 units: 4 by 4 pixels
    }
    CHECK(target.pixel(2, 2) == kRed && target.pixel(5, 5) == kRed && target.pixel(6, 6) == kWhite);
    CHECK(inkCount(target) == 16);

    // An image with the ratio of the target is drawn at its own size
    QImage sharp(4, 4, QImage::Format_ARGB32_Premultiplied);
    sharp.setDevicePixelRatio(2.0);
    sharp.fill(Qt::red);
    target.fill(Qt::white);
    {
        QPainter p(&target);
        p.drawImage(QPoint(0, 0), sharp);
    }
    CHECK(inkCount(target) == 16 && target.pixel(3, 3) == kRed && target.pixel(4, 4) == kWhite);
}

void testText() {
    if (!QFontMetrics(QFont("sans-serif", 10)).inFont(QChar('A'))) {
        std::puts("SKIP: no fonts for the text tests");
        return;
    }
    QFont font("sans-serif", 10);
    QImage one(60, 30, QImage::Format_ARGB32_Premultiplied);
    one.fill(Qt::white);
    QImage two = scaledImage(60, 30);
    QRect bound1, bound2;
    {
        QPainter p(&one);
        p.setFont(font);
        p.drawText(QRect(0, 0, 60, 30), Qt::AlignCenter, "Wg", &bound1);
    }
    {
        QPainter p(&two);
        p.setFont(font);
        p.drawText(QRect(0, 0, 60, 30), Qt::AlignCenter, "Wg", &bound2);
        CHECK(p.boundingRect(QRect(0, 0, 60, 30), Qt::AlignCenter, "Wg") == bound2);
    }
    // The same text covers about the same area of the window, with up to four times as many pixels (a hinted font
    // may cover fewer at the smaller size, or more)
    CHECK(std::abs(bound1.width() - bound2.width()) <= 2 && std::abs(bound1.height() - bound2.height()) <= 2);
    CHECK(inkCount(two) > 2 * inkCount(one));
    CHECK(QRect(0, 0, 60, 30).contains(bound2));
}

// Text as wide as QFontMetrics measures it stays on one line when it is wrapped and painted at a device pixel ratio
// of 2, although the hinted widths at twice the size are not exactly twice the others: a word-wrapped label sized by
// its metrics (the question of a QMessageBox) would otherwise break its text onto a line it has no room for.
void testWrappedText() {
    if (!QFontMetrics(QFont("sans-serif", 10)).inFont(QChar('A'))) {
        std::puts("SKIP: no fonts for the text tests");
        return;
    }
    const QString texts[] = {
        QStringLiteral("Do you want to cancel the installer application?"),
        QStringLiteral("The quick brown fox jumps over the lazy dog."),
        QStringLiteral("Please read the following license agreement."),
        QStringLiteral("Select the components to install."),
        QStringLiteral("Installing components, please wait."),
    };
    QImage two = scaledImage(600, 100);
    for (int size = 8; size <= 14; ++size) {
        const QFont font("sans-serif", size);
        const QFontMetrics metrics(font);
        QPainter p(&two);
        p.setFont(font);
        for (const QString &text : texts) {
            const int width = metrics.horizontalAdvance(text);
            const QRect one = metrics.boundingRect(QRect(0, 0, width, 100), Qt::TextWordWrap, text);
            const QRect painted = p.boundingRect(QRect(0, 0, width, 100), Qt::TextWordWrap, text);
            CHECK(one.height() == metrics.height());
            CHECK(painted.height() < 2 * metrics.height());
        }
    }
}

void testWindow() {
    RedWindow w;
    w.resize(40, 30);
    w.show();
    QCoreApplication::sendPostedEvents(&w);
    CHECK(w.paints >= 1);
    const QImage image = QOffscreenBackingStore::imageOf(&w);
    CHECK(image.size() == QSize(80, 60) && image.devicePixelRatio() == 2.0);
    CHECK(image.pixel(20, 10) == kRed && image.pixel(39, 29) == kRed);
    CHECK(image.pixel(19, 10) == kWhite && image.pixel(40, 10) == kWhite && image.pixel(20, 30) == kWhite);
}

void testWidgets() {
    QWidget top;
    QPushButton button("OK", &top);
    button.setGeometry(4, 4, 60, 24);
    top.resize(100, 40);
    const QSize hint = button.sizeHint();
    CHECK(hint.width() > 0 && hint.width() < 100 && hint.height() > 10 && hint.height() < 40);
    top.show();
    for (int i = 0; i < 3; ++i) {
        QCoreApplication::sendPostedEvents(&top);
        QCoreApplication::sendPostedEvents(top.windowHandle());
    }
    CHECK(top.size() == QSize(100, 40) && button.geometry() == QRect(4, 4, 60, 24));
    CHECK(top.devicePixelRatio() == 2.0 && button.devicePixelRatio() == 2.0);
    const QImage image = QOffscreenBackingStore::imageOf(top.windowHandle());
    CHECK(image.size() == QSize(200, 80));
    // The button is drawn into the doubled rectangle; the background around it is the window colour
    CHECK(image.pixel(8, 8) != image.pixel(2, 2));
    CHECK(image.pixel(2, 2) == image.pixel(190, 70));
    // A click at the window coordinates of the button reaches it
    int clicks = 0;
    QObject::connect(&button, &QAbstractButton::clicked, [&] { ++clicks; });
    button.click();
    CHECK(clicks == 1);
}

// The device pixels a pen covers, as Qt covers them, at device pixel ratios of 1, 1.5 and 2: the outline of the stroke
// takes the pixels whose centres it holds, and a pen of one device pixel or less walks along the line.
void testAliasedPens() {
    struct Ink {
        int left = 1 << 20, top = 1 << 20, right = -1, bottom = -1, count = 0;
    };
    const auto draw = [](qreal ratio, const std::function<void(QPainter &)> &paint) {
        QImage image(qCeil(24 * ratio), qCeil(24 * ratio), QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(ratio);
        image.fill(Qt::white);
        {
            QPainter p(&image);
            paint(p);
        }
        Ink ink;
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                if (image.pixel(x, y) == kWhite)
                    continue;
                ink.left = std::min(ink.left, x);
                ink.top = std::min(ink.top, y);
                ink.right = std::max(ink.right, x);
                ink.bottom = std::max(ink.bottom, y);
                ++ink.count;
            }
        }
        return ink;
    };
    const auto line = [](int width) {
        return [width](QPainter &p) {
            p.setPen(QPen(Qt::red, width));
            p.drawLine(2, 3, 12, 3);
        };
    };
    // A pen of two pixels lies across the line, one pixel each side.
    Ink ink = draw(1.0, line(2));
    CHECK(ink.left == 1 && ink.right == 12 && ink.top == 2 && ink.bottom == 3);
    // A cosmetic pen is one device pixel wide, whatever the ratio.
    ink = draw(2.0, line(0));
    CHECK(ink.left == 4 && ink.right == 24 && ink.top == 6 && ink.bottom == 6);
    ink = draw(2.0, line(1));
    CHECK(ink.left == 3 && ink.right == 24 && ink.top == 5 && ink.bottom == 6);
    ink = draw(1.5, line(1));
    CHECK(ink.left == 2 && ink.right == 18 && ink.top == 4 && ink.bottom == 4);
    ink = draw(1.5, line(2));
    CHECK(ink.left == 2 && ink.right == 19 && ink.top == 3 && ink.bottom == 5);
    // A flat cap ends where the line does.
    ink = draw(1.0, [](QPainter &p) {
        p.setPen(QPen(Qt::red, 1, Qt::SolidLine, Qt::FlatCap));
        p.drawLine(3, 5, 15, 5);
    });
    CHECK(ink.left == 3 && ink.right == 14 && ink.count == 12);
    // Points, cosmetic and not.
    ink = draw(2.0, [](QPainter &p) {
        p.setPen(QPen(Qt::red, 0));
        p.drawPoint(5, 5);
    });
    CHECK(ink.left == 10 && ink.top == 10 && ink.count == 1);
    ink = draw(1.0, [](QPainter &p) {
        p.setPen(QPen(Qt::red, 2));
        p.drawPoint(QPointF(5, 5));
    });
    CHECK(ink.left == 4 && ink.top == 4 && ink.right == 5 && ink.bottom == 5);
    // A slanted cosmetic line has one pixel in each column, in both directions.
    ink = draw(1.0, [](QPainter &p) {
        p.setPen(Qt::red);
        p.drawLine(19, 0, 10, 9);
        p.drawLine(3, 11, 15, 5);
    });
    CHECK(ink.count == 10 + 13 - 2); // they share two pixels
    QImage image(20, 20, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    {
        QPainter p(&image);
        p.setPen(Qt::red);
        p.drawLine(3, 5, 15, 11);
    }
    CHECK(image.pixel(3, 5) == kRed && image.pixel(4, 5) == kRed && image.pixel(5, 6) == kRed &&
          image.pixel(15, 11) == kRed && image.pixel(14, 11) == kWhite);
    // A rectangle outlined with a pen of three pixels keeps one outer corner of four, as Qt's bevel join does.
    ink = draw(1.0, [](QPainter &p) {
        p.setPen(QPen(Qt::red, 3));
        p.drawRect(3, 4, 10, 6);
    });
    CHECK(ink.left == 2 && ink.top == 3 && ink.right == 14 && ink.bottom == 11 && ink.count == 91);
}

} // namespace

int main(int argc, char **argv) {
    ::setenv("QT_QPA_PLATFORM", "offscreen", 1);
    ::setenv("QT_SCALE_FACTOR", "2", 1);
    QApplication app(argc, argv);
    testScreen();
    testImage();
    testPrimitives();
    testPathPens();
    testAliasedPens();
    testImages();
    testText();
    testWrappedText();
    testWindow();
    testWidgets();
    if (g_failures == 0)
        std::puts("all scale tests passed");
    return g_failures == 0 ? 0 : 1;
}
