// MIT License - see LICENSE
//
// Tests for the vector drawing of Nt GUI: QTransform, QPainterPath and its set operations, QPainterPathStroker,
// QPolygon, gradients, pens with caps, joins and dashes, and QPainter drawing them with floating-point
// coordinates, transformations, antialiasing and clip paths, checked through pixels. The SVG generator writes paths
// too.
#include <QtCore/qbuffer.h>
#include <QtGui/QtGui>
#include <QtGui/qguiapplication.h>
#include <QtSvg/QSvgGenerator>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

static bool near(qreal a, qreal b, qreal tolerance = 1e-9) { return std::fabs(a - b) <= tolerance; }

static bool nearPoint(const QPointF &a, const QPointF &b, qreal tolerance = 1e-6) {
    const bool ok = near(a.x(), b.x(), tolerance) && near(a.y(), b.y(), tolerance);
    if (!ok)
        std::printf("  point is (%g, %g), expected (%g, %g)\n", a.x(), a.y(), b.x(), b.y());
    return ok;
}

static bool isColor(QRgb p, int r, int g, int b, int tolerance = 3) {
    return std::abs(qRed(p) - r) <= tolerance && std::abs(qGreen(p) - g) <= tolerance &&
           std::abs(qBlue(p) - b) <= tolerance;
}

static bool color(QRgb p, int r, int g, int b, int tolerance = 3) {
    const bool ok = isColor(p, r, g, b, tolerance);
    if (!ok)
        std::printf("  pixel is %d,%d,%d, expected %d,%d,%d\n", qRed(p), qGreen(p), qBlue(p), r, g, b);
    return ok;
}

static bool white(QRgb p) { return isColor(p, 255, 255, 255, 0); }

static QImage paint(int w, int h, const std::function<void(QPainter &)> &draw) {
    QImage image(w, h, QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    draw(painter);
    return image;
}

static void testTransform() {
    QTransform t;
    CHECK(t.isIdentity() && t.type() == QTransform::TxNone);
    t.translate(50, 50);
    t.rotate(90);
    CHECK(t.type() == QTransform::TxRotate);
    CHECK(nearPoint(t.map(QPointF(10, 0)), QPointF(50, 60)));
    CHECK(nearPoint(t.inverted().map(QPointF(50, 60)), QPointF(10, 0)));
    QTransform s = QTransform::fromScale(2, 3);
    CHECK(s.type() == QTransform::TxScale && nearPoint(s.map(QPointF(1, 1)), QPointF(2, 3)));
    CHECK(QTransform::fromTranslate(4, 5).type() == QTransform::TxTranslate);
    // Applied in order: scale, then translate.
    const QTransform st = s * QTransform::fromTranslate(10, 0);
    CHECK(nearPoint(st.map(QPointF(1, 1)), QPointF(12, 3)));
    CHECK(st.mapRect(QRectF(0, 0, 1, 1)) == QRectF(10, 0, 2, 3));
    QTransform r;
    r.rotate(45);
    CHECK(near(r.determinant(), 1.0, 1e-12) && r.isInvertible());
    const QRectF rotated = r.mapRect(QRectF(-1, -1, 2, 2));
    CHECK(near(rotated.width(), 2 * std::sqrt(2.0), 1e-9));
    QTransform sh;
    sh.shear(1, 0);
    CHECK(sh.type() == QTransform::TxShear && nearPoint(sh.map(QPointF(0, 1)), QPointF(1, 1)));
    bool ok = true;
    QTransform(0, 0, 0, 0, 0, 0).inverted(&ok);
    CHECK(!ok);
    QTransform p;
    p.rotate(30, Qt::YAxis);
    CHECK(!p.isAffine() && p.type() == QTransform::TxProject);
    CHECK(nearPoint(QPointF(1, 2) * QTransform::fromTranslate(1, 1), QPointF(2, 3)));
}

// type() and the is...() functions compare with a tolerance (1e-12), as Qt does.
static void testTransformFuzzy() {
    QTransform t;
    t.translate(100.3, 50.7);
    t.rotate(-70);
    t.translate(20, 10);
    t.translate(-5, -5);
    t.rotate(70);
    CHECK(t.type() <= QTransform::TxTranslate && !t.isScaling() && !t.isRotating() && t.isTranslating());
    QTransform r;
    r.rotate(33);
    r.rotate(-33);
    CHECK(r.isIdentity() && r.type() == QTransform::TxNone && r.isAffine());
    QTransform tiny;
    tiny.scale(1.0 + 1e-14, 1.0 - 1e-14);
    CHECK(tiny.type() == QTransform::TxNone);
    QTransform scaled;
    scaled.scale(1.000001, 1.0);
    CHECK(scaled.type() == QTransform::TxScale);
    QTransform rotated;
    rotated.rotate(0.001);
    CHECK(rotated.type() == QTransform::TxRotate);
    QTransform proj(1, 0, 1e-14, 0, 1, 1e-14, 0, 0, 1);
    CHECK(proj.isAffine());
    QTransform real(1, 0, 0.01, 0, 1, 0, 0, 0, 1);
    CHECK(!real.isAffine() && real.type() == QTransform::TxProject);
}

// Text drawn under a transform that is a translation up to rounding looks the same as under the translation alone.
static void testTextUnderRoundTripRotation() {
    QImage a(100, 40, QImage::Format_ARGB32_Premultiplied), b = a;
    a.fill(0);
    b.fill(0);
    {
        QPainter p(&a);
        p.setPen(Qt::white);
        p.translate(10.3, 5.7);
        p.drawText(QRectF(0, 0, 80, 30), Qt::AlignCenter, QStringLiteral("30"));
    }
    {
        QPainter p(&b);
        p.setPen(Qt::white);
        p.translate(10.3, 5.7);
        p.rotate(-70);
        p.rotate(70);
        p.drawText(QRectF(0, 0, 80, 30), Qt::AlignCenter, QStringLiteral("30"));
    }
    int differing = 0;
    for (int y = 0; y < a.height(); ++y)
        for (int x = 0; x < a.width(); ++x)
            differing += a.pixel(x, y) != b.pixel(x, y);
    CHECK(differing == 0);
}

// A text rectangle that differs by rounding error draws the same text (as in Qt), for the rectangle and point forms.
static void testTextRectangleRounding() {
    auto draw = [](qreal delta) {
        QImage image(200, 100, QImage::Format_ARGB32_Premultiplied);
        image.fill(0);
        QPainter p(&image);
        p.setPen(Qt::white);
        p.drawText(QRectF(60 + delta, 50 + delta, 40, 20), Qt::AlignLeft | Qt::AlignTop, QStringLiteral("30"));
        p.drawText(QRectF(60 + delta, 10 + delta, 40, 20), Qt::AlignCenter, QStringLiteral("30"));
        p.drawText(QPointF(120 + delta, 70 + delta), QStringLiteral("30"));
        return image;
    };
    const QImage exact = draw(0);
    CHECK(draw(-1e-12) == exact);
    CHECK(draw(1e-12) == exact);
    // A translation by a fraction and a rectangle moved by it draw the same text.
    for (const int flags :
         {int(Qt::AlignLeft | Qt::AlignTop), int(Qt::AlignCenter), int(Qt::AlignRight | Qt::AlignBottom)}) {
        for (const qreal d : {0.1, 0.25, 0.4, 0.5, 0.6, 0.75, 0.9}) {
            QImage viaTranslate(200, 100, QImage::Format_ARGB32_Premultiplied), viaRect = viaTranslate;
            viaTranslate.fill(0);
            viaRect.fill(0);
            QFont font(QStringLiteral("Sans Serif"), 11);
            font.setBold(true);
            {
                QPainter p(&viaTranslate);
                p.setPen(Qt::white);
                p.setFont(font);
                p.translate(d, d);
                p.drawText(QRectF(60, 50, 40.3, 20.4), flags, QStringLiteral("30"));
            }
            {
                QPainter p(&viaRect);
                p.setPen(Qt::white);
                p.setFont(font);
                p.drawText(QRectF(60 + d, 50 + d, 40.3, 20.4), flags, QStringLiteral("30"));
            }
            CHECK(viaTranslate == viaRect);
        }
    }
}

static void testPaths() {
    QPainterPath rect;
    rect.addRect(10, 10, 20, 10);
    CHECK(rect.boundingRect() == QRectF(10, 10, 20, 10));
    CHECK(rect.contains(QPointF(15, 15)) && !rect.contains(QPointF(5, 5)));
    CHECK(near(rect.length(), 60.0, 1e-9));
    CHECK(nearPoint(rect.pointAtPercent(0.5), QPointF(30, 20)));
    CHECK(!rect.isEmpty() && QPainterPath().isEmpty());

    QPainterPath curve;
    curve.moveTo(0, 0);
    curve.cubicTo(0, 100, 100, 100, 100, 0);
    CHECK(curve.elementCount() == 4 && curve.elementAt(1).isCurveTo());
    CHECK(curve.controlPointRect() == QRectF(0, 0, 100, 100));
    CHECK(near(curve.boundingRect().height(), 75.0, 0.5)); // the curve reaches 3/4 of its control points
    CHECK(nearPoint(curve.currentPosition(), QPointF(100, 0)));

    QPainterPath arc;
    arc.arcMoveTo(QRectF(0, 0, 100, 100), 0);
    arc.arcTo(QRectF(0, 0, 100, 100), 0, 90);
    CHECK(nearPoint(arc.elementAt(0), QPointF(100, 50)));
    CHECK(nearPoint(arc.currentPosition(), QPointF(50, 0), 1e-9));
    CHECK(near(arc.length(), 3.14159265 * 50 / 2, 0.2));

    QPainterPath circle;
    circle.addEllipse(QPointF(50, 50), 40, 40);
    CHECK(circle.contains(QPointF(50, 50)) && !circle.contains(QPointF(12, 12)));
    CHECK(circle.boundingRect().adjusted(-0.5, -0.5, 0.5, 0.5).contains(QRectF(10, 10, 80, 80)));
    CHECK(circle.contains(QRectF(40, 40, 20, 20)) && !circle.contains(QRectF(5, 5, 20, 20)));
    CHECK(circle.intersects(QRectF(0, 45, 15, 10)) && !circle.intersects(QRectF(0, 0, 10, 10)));

    // Two overlapping squares: the overlap is outside with the odd-even rule, inside with the winding rule.
    QPainterPath two;
    two.addRect(0, 0, 20, 20);
    two.addRect(10, 10, 20, 20);
    CHECK(!two.contains(QPointF(15, 15)));
    two.setFillRule(Qt::WindingFill);
    CHECK(two.contains(QPointF(15, 15)));

    QPainterPath rounded;
    rounded.addRoundedRect(QRectF(0, 0, 40, 20), 50, 50, Qt::RelativeSize);
    CHECK(!rounded.contains(QPointF(1, 1)) && rounded.contains(QPointF(20, 10)));
    QPainterPath moved = rect.translated(5, 5);
    CHECK(moved.boundingRect() == QRectF(15, 15, 20, 10));
    QPainterPath added = rect;
    added.addPath(moved);
    CHECK(added.elementCount() == rect.elementCount() + moved.elementCount());
    CHECK(QTransform::fromScale(2, 2).map(rect).boundingRect() == QRectF(20, 20, 40, 20));
    const QList<QPolygonF> polys = circle.toSubpathPolygons();
    CHECK(polys.size() == 1 && polys.first().size() > 16);

    QPolygonF tri({QPointF(0, 0), QPointF(10, 0), QPointF(0, 10)});
    CHECK(tri.containsPoint(QPointF(2, 2), Qt::OddEvenFill) && !tri.containsPoint(QPointF(8, 8), Qt::OddEvenFill));
    CHECK(tri.boundingRect() == QRectF(0, 0, 10, 10) && !tri.isClosed());
    CHECK(QPolygonF(QRectF(0, 0, 2, 2)).isClosed());
    QPolygon ip(QRect(0, 0, 5, 5));
    CHECK(ip.size() == 4 && ip.boundingRect() == QRect(0, 0, 5, 5));
    CHECK(ip.translated(1, 1).point(0) == QPoint(1, 1));
}

static void testPensAndBrushes() {
    QPen pen;
    CHECK(pen.capStyle() == Qt::SquareCap && pen.joinStyle() == Qt::BevelJoin && pen.isSolid());
    pen.setStyle(Qt::DashLine);
    CHECK(pen.dashPattern() == QList<qreal>({4, 2}));
    pen.setDashPattern({1, 3, 5, 7});
    CHECK(pen.style() == Qt::CustomDashLine && pen.dashPattern().size() == 4);
    CHECK(QPen(Qt::red, 0).isCosmetic());

    QLinearGradient g(0, 0, 100, 0);
    g.setColorAt(1.0, Qt::blue);
    g.setColorAt(0.0, Qt::red);
    g.setColorAt(0.5, Qt::green);
    CHECK(g.stops().size() == 3 && g.stops().first().second == QColor(Qt::red));
    g.setColorAt(0.5, Qt::yellow);
    CHECK(g.stops().size() == 3 && g.stops().at(1).second == QColor(Qt::yellow));
    const QBrush b(g);
    CHECK(b.style() == Qt::LinearGradientPattern && b.gradient() && b.gradient()->type() == QGradient::LinearGradient);
    CHECK(QBrush(QRadialGradient(0, 0, 5)).style() == Qt::RadialGradientPattern);
    CHECK(QBrush(QConicalGradient(0, 0, 0)).style() == Qt::ConicalGradientPattern);
    CHECK(QBrush(Qt::red).isOpaque() && !QBrush(QColor(0, 0, 0, 100)).isOpaque());
}

static void testPainting() {
    // An antialiased circle: solid inside, blended at the edge.
    const QImage circle = paint(100, 100, [](QPainter &p) {
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 255));
        p.drawEllipse(QPointF(50, 50), 30.3, 30.3);
    });
    CHECK(color(circle.pixel(50, 50), 0, 0, 255) && white(circle.pixel(5, 5)));
    int partial = 0;
    for (int x = 0; x < 100; ++x) {
        const QRgb px = circle.pixel(x, 50);
        if (!white(px) && !isColor(px, 0, 0, 255, 0))
            ++partial;
    }
    CHECK(partial >= 2);

    // The same circle aliased: every pixel is either background or the brush.
    const QImage aliased = paint(100, 100, [](QPainter &p) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 255));
        p.drawEllipse(QPointF(50, 50), 30.3, 30.3);
    });
    bool twoColors = true;
    for (int y = 0; y < 100; ++y)
        for (int x = 0; x < 100; ++x)
            twoColors = twoColors && (white(aliased.pixel(x, y)) || isColor(aliased.pixel(x, y), 0, 0, 255, 0));
    CHECK(twoColors);

    // A rotated square.
    const QImage rotated = paint(100, 100, [](QPainter &p) {
        p.translate(50, 50);
        p.rotate(45);
        p.fillRect(QRectF(-10, -10, 20, 20), QColor(255, 0, 0));
    });
    CHECK(color(rotated.pixel(50, 50), 255, 0, 0));
    CHECK(color(rotated.pixel(50, 37), 255, 0, 0)); // a corner points up: 14 pixels above the center
    CHECK(white(rotated.pixel(39, 39)));            // where the corner of an unrotated square would be
    // Integer drawing goes through the transformation as well.
    const QImage rotatedInt = paint(100, 100, [](QPainter &p) {
        p.translate(50, 50);
        p.rotate(45);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 0, 0));
        p.drawRect(-10, -10, 20, 20);
    });
    CHECK(color(rotatedInt.pixel(50, 37), 255, 0, 0) && white(rotatedInt.pixel(39, 39)));

    // Scaling.
    const QImage scaled = paint(60, 60, [](QPainter &p) {
        p.scale(2, 2);
        p.fillRect(QRectF(5, 5, 10, 10), QColor(0, 128, 0));
    });
    CHECK(color(scaled.pixel(11, 11), 0, 128, 0) && color(scaled.pixel(28, 28), 0, 128, 0));
    CHECK(white(scaled.pixel(9, 9)) && white(scaled.pixel(31, 31)));

    // Gradients.
    QLinearGradient linear(0, 0, 100, 0);
    linear.setColorAt(0, QColor(255, 0, 0));
    linear.setColorAt(1, QColor(0, 0, 255));
    const QImage lin = paint(100, 20, [&](QPainter &p) { p.fillRect(QRectF(0, 0, 100, 20), linear); });
    CHECK(color(lin.pixel(0, 10), 255, 0, 0, 6) && color(lin.pixel(99, 10), 0, 0, 255, 6));
    CHECK(color(lin.pixel(50, 10), 127, 0, 127, 8));
    // The integer fillRect takes the gradient too.
    const QImage linInt = paint(100, 20, [&](QPainter &p) { p.fillRect(0, 0, 100, 20, QBrush(linear)); });
    CHECK(color(linInt.pixel(50, 10), 127, 0, 127, 8));
    QRadialGradient radial(QPointF(50, 50), 50);
    radial.setColorAt(0, Qt::white);
    radial.setColorAt(1, Qt::black);
    const QImage rad = paint(100, 100, [&](QPainter &p) { p.fillRect(QRectF(0, 0, 100, 100), radial); });
    CHECK(qRed(rad.pixel(50, 50)) > 240 && qRed(rad.pixel(97, 50)) < 20 && qRed(rad.pixel(0, 0)) < 5);
    QConicalGradient conical(QPointF(50, 50), 0);
    conical.setColorAt(0, QColor(0, 0, 0));
    conical.setColorAt(1, QColor(255, 255, 255));
    const QImage con = paint(100, 100, [&](QPainter &p) { p.fillRect(QRectF(0, 0, 100, 100), conical); });
    // Counterclockwise from 3 o'clock: a quarter at 12 o'clock, three quarters at 6 o'clock.
    CHECK(near(qRed(con.pixel(50, 10)), 64, 12) && near(qRed(con.pixel(50, 90)), 191, 12));
    // A gradient moves with the transformation.
    const QImage moved = paint(100, 20, [&](QPainter &p) {
        p.translate(50, 0);
        p.fillRect(QRectF(-50, 0, 100, 20), linear);
    });
    CHECK(color(moved.pixel(50, 10), 255, 0, 0, 6));

    // An arc with a thick pen and round caps: the cap reaches past the end of the arc.
    const QImage arc = paint(120, 120, [](QPainter &p) {
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor(0, 0, 0), 10, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(QRectF(10, 10, 100, 100), 0, 90 * 16);
    });
    CHECK(color(arc.pixel(110, 60), 0, 0, 0, 10));                // the start, at 3 o'clock
    CHECK(color(arc.pixel(60, 10), 0, 0, 0, 10));                 // the end, at 12 o'clock
    CHECK(color(arc.pixel(56, 10), 0, 0, 0, 30));                 // the round cap past the end
    CHECK(white(arc.pixel(60, 110)) && white(arc.pixel(10, 60))); // the rest of the circle
    CHECK(white(arc.pixel(60, 60)));                              // the brush is not used
    const QImage flat = paint(120, 120, [](QPainter &p) {
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor(0, 0, 0), 10, Qt::SolidLine, Qt::FlatCap));
        p.drawArc(QRectF(10, 10, 100, 100), 0, 90 * 16);
    });
    CHECK(qRed(flat.pixel(55, 10)) > 200); // no cap

    // Dashes leave gaps along the line.
    const QImage dashed = paint(100, 10, [](QPainter &p) {
        p.setPen(QPen(QBrush(QColor(0, 0, 0)), 2, Qt::DashLine, Qt::FlatCap));
        p.drawLine(QPointF(0, 5), QPointF(100, 5));
    });
    int gaps = 0, dashes = 0;
    for (int x = 0; x < 100; ++x)
        (white(dashed.pixel(x, 5)) ? gaps : dashes)++;
    CHECK(gaps > 20 && dashes > 40);

    // A star: the middle is outside with the odd-even rule, inside with the winding rule.
    QPolygonF star;
    for (int i = 0; i < 5; ++i) {
        const qreal a = -3.14159265 / 2 + i * 4 * 3.14159265 / 5;
        star << QPointF(50 + 40 * std::cos(a), 50 + 40 * std::sin(a));
    }
    const QImage oddEven = paint(100, 100, [&](QPainter &p) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(200, 0, 0));
        p.drawPolygon(star, Qt::OddEvenFill);
    });
    const QImage windingFill = paint(100, 100, [&](QPainter &p) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(200, 0, 0));
        p.drawPolygon(star, Qt::WindingFill);
    });
    CHECK(white(oddEven.pixel(50, 52)) && color(windingFill.pixel(50, 52), 200, 0, 0));
    CHECK(color(oddEven.pixel(50, 15), 200, 0, 0)); // a point of the star

    // A Bezier petal, rotated around a center: a flower.
    QPainterPath petal;
    petal.moveTo(0, 0);
    petal.cubicTo(10, -15, 30, -15, 40, 0);
    petal.cubicTo(30, 15, 10, 15, 0, 0);
    const QImage flower = paint(100, 100, [&](QPainter &p) {
        p.setRenderHint(QPainter::Antialiasing);
        p.translate(50, 50);
        for (int i = 0; i < 6; ++i) {
            p.fillPath(petal, QColor(220, 60, 120));
            p.rotate(60);
        }
    });
    CHECK(color(flower.pixel(75, 50), 220, 60, 120) && color(flower.pixel(25, 50), 220, 60, 120));
    CHECK(white(flower.pixel(50, 5)) && white(flower.pixel(95, 95)));

    // Composition, opacity and clipping work for paths too.
    const QImage source = paint(20, 20, [](QPainter &p) {
        p.fillRect(QRectF(0, 0, 20, 20), QColor(255, 0, 0));
        p.setOpacity(0.5);
        p.fillRect(QRectF(0, 0, 10, 20), QColor(0, 0, 255));
        p.setOpacity(1.0);
        p.setCompositionMode(QPainter::CompositionMode_Clear);
        p.fillRect(QRectF(10, 0, 10, 10), QColor(0, 255, 0));
    });
    CHECK(color(source.pixel(5, 5), 127, 0, 127, 3) && color(source.pixel(15, 15), 255, 0, 0));
    CHECK(color(source.pixel(15, 5), 0, 0, 0)); // cleared, on an image without alpha
    const QImage clipped = paint(40, 40, [](QPainter &p) {
        p.setClipRect(QRect(0, 0, 20, 40));
        p.fillRect(QRectF(0, 0, 40, 40), QColor(0, 0, 0));
    });
    CHECK(color(clipped.pixel(10, 10), 0, 0, 0) && white(clipped.pixel(30, 10)));

    // Polylines, points and rounded rectangles with real coordinates.
    const QImage misc = paint(60, 60, [](QPainter &p) {
        p.setPen(QPen(QColor(0, 0, 0), 4, Qt::SolidLine, Qt::RoundCap));
        p.drawPoint(QPointF(10.5, 10.5));
        const QPointF line[3] = {QPointF(20, 50), QPointF(30, 40), QPointF(40, 50)};
        p.drawPolyline(line, 3);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 160, 0));
        p.drawRoundedRect(QRectF(30, 5, 25, 20), 8, 8);
    });
    CHECK(color(misc.pixel(10, 10), 0, 0, 0) && white(misc.pixel(14, 14)));
    CHECK(color(misc.pixel(30, 40), 0, 0, 0, 40));
    CHECK(color(misc.pixel(42, 15), 0, 160, 0) && white(misc.pixel(30, 5)));

    // Integer drawing under a translation by whole pixels is unchanged: an outline one pixel wide.
    const QImage exact = paint(20, 20, [](QPainter &p) {
        p.translate(2, 2);
        p.setPen(QColor(0, 0, 0));
        p.drawRect(0, 0, 10, 10);
    });
    CHECK(color(exact.pixel(2, 2), 0, 0, 0, 0) && color(exact.pixel(12, 12), 0, 0, 0, 0) && white(exact.pixel(3, 3)) &&
          white(exact.pixel(13, 13)));
    // The painter keeps the transformation through save() and restore().
    QImage scratch(10, 10, QImage::Format_RGB32);
    QPainter p(&scratch);
    p.save();
    p.rotate(30);
    CHECK(p.transform().isRotating());
    p.restore();
    CHECK(p.transform().isIdentity());
    p.translate(QPointF(1.5, 2));
    CHECK(p.translation() == QPoint(2, 2) && near(p.deviceTransform().dx(), 1.5));
}

static void testSvgPaths() {
    QBuffer buffer;
    QSvgGenerator generator;
    generator.setOutputDevice(&buffer);
    generator.setSize(QSize(100, 100));
    {
        QPainter p(&generator);
        QPainterPath path;
        path.moveTo(10, 10);
        path.cubicTo(20, 0, 40, 0, 50, 10);
        p.setPen(QPen(QColor(0, 0, 255), 3, Qt::DashLine, Qt::RoundCap, Qt::RoundJoin));
        QLinearGradient g(0, 0, 100, 0);
        g.setColorAt(0, Qt::red);
        g.setColorAt(1, Qt::blue);
        p.setBrush(g);
        p.translate(5, 5);
        p.drawPath(path);
    }
    const QByteArray svg = buffer.data();
    CHECK(svg.contains("<path d=\"M10 10C20 0 40 0 50 10\""));
    CHECK(svg.contains("<linearGradient id=\"gradient1\"") && svg.contains("fill=\"url(#gradient1)\""));
    CHECK(svg.contains("stroke-linecap=\"round\"") && svg.contains("stroke-dasharray=\"12,6\""));
    CHECK(svg.contains("transform=\"matrix(1 0 0 1 5 5)\""));
}

// The area of a path whose subpaths neither cross nor overlap, holes wound the other way.
static qreal areaOf(const QPainterPath &path) {
    qreal area = 0.0;
    for (const QPolygonF &poly : path.toFillPolygons())
        for (qsizetype i = 0; i + 1 < poly.size(); ++i)
            area += poly.at(i).x() * poly.at(i + 1).y() - poly.at(i + 1).x() * poly.at(i).y();
    return std::fabs(area) / 2.0;
}

static void testStroker() {
    QPainterPathStroker stroker;
    CHECK(near(stroker.width(), 1.0) && stroker.capStyle() == Qt::SquareCap && stroker.joinStyle() == Qt::BevelJoin);
    CHECK(near(stroker.miterLimit(), 2.0) && near(stroker.curveThreshold(), 0.25) && stroker.dashPattern().isEmpty());
    stroker.setWidth(-3);
    CHECK(near(stroker.width(), 1.0));
    stroker.setDashPattern(Qt::DashLine);
    CHECK(stroker.dashPattern() == QList<qreal>({4, 2}));
    stroker.setDashPattern(Qt::SolidLine);
    CHECK(stroker.dashPattern().isEmpty());

    QPen pen(QColor(0, 0, 0), 10, Qt::DotLine, Qt::RoundCap, Qt::MiterJoin);
    pen.setMiterLimit(3);
    pen.setDashOffset(0.5);
    const QPainterPathStroker fromPen(pen);
    CHECK(near(fromPen.width(), 10) && fromPen.capStyle() == Qt::RoundCap && fromPen.joinStyle() == Qt::MiterJoin);
    CHECK(near(fromPen.miterLimit(), 3) && near(fromPen.dashOffset(), 0.5) &&
          fromPen.dashPattern() == QList<qreal>({1, 2}));

    QPainterPath line;
    line.moveTo(0, 0);
    line.lineTo(100, 0);
    stroker = QPainterPathStroker();
    stroker.setWidth(10);
    stroker.setCapStyle(Qt::FlatCap);
    const QPainterPath flat = stroker.createStroke(line);
    CHECK(flat.fillRule() == Qt::WindingFill);
    CHECK(flat.contains(QPointF(50, 4)) && !flat.contains(QPointF(50, 6)) && !flat.contains(QPointF(-2, 0)));
    CHECK(flat.boundingRect() == QRectF(0, -5, 100, 10));
    stroker.setCapStyle(Qt::SquareCap);
    CHECK(stroker.createStroke(line).contains(QPointF(-4, 4)));
    stroker.setCapStyle(Qt::RoundCap);
    const QPainterPath round = stroker.createStroke(line);
    CHECK(round.contains(QPointF(-4, 0)) && !round.contains(QPointF(-4, 4)));
    CHECK(QPainterPathStroker().createStroke(QPainterPath()).isEmpty());

    // Dashes are in units of the width: ten on, ten off.
    stroker.setCapStyle(Qt::FlatCap);
    stroker.setDashPattern({1, 1});
    const QPainterPath dashed = stroker.createStroke(line);
    CHECK(dashed.contains(QPointF(5, 0)) && !dashed.contains(QPointF(15, 0)) && dashed.contains(QPointF(25, 0)));
    stroker.setDashOffset(1);
    CHECK(stroker.createStroke(line).contains(QPointF(15, 0)));

    // A corner: the miter reaches the outer corner, the bevel cuts it off.
    QPainterPath corner;
    corner.moveTo(0, 0);
    corner.lineTo(50, 0);
    corner.lineTo(50, 50);
    stroker = QPainterPathStroker();
    stroker.setWidth(10);
    stroker.setJoinStyle(Qt::MiterJoin);
    CHECK(stroker.createStroke(corner).contains(QPointF(54, -4)));
    stroker.setJoinStyle(Qt::BevelJoin);
    CHECK(!stroker.createStroke(corner).contains(QPointF(54, -4)));

    // The stroke of a curve follows it, and merges into one outline.
    QPainterPath curve;
    curve.moveTo(0, 0);
    curve.cubicTo(30, -40, 70, 40, 100, 0);
    stroker = QPainterPathStroker(QPen(QColor(0, 0, 0), 4, Qt::SolidLine, Qt::FlatCap));
    const QPainterPath outline = stroker.createStroke(curve);
    CHECK(outline.contains(curve.pointAtPercent(0.3)) && !outline.contains(curve.pointAtPercent(0.3) + QPointF(0, 6)));
    const QPainterPath merged = outline.simplified();
    CHECK(merged.fillRule() == Qt::OddEvenFill && merged.toFillPolygons().size() == 1);
    CHECK(near(areaOf(merged), curve.length() * 4, curve.length() * 4 * 0.02));
}

static void testPathSetOperations() {
    QPainterPath a, b;
    a.addRect(0, 0, 20, 20);
    b.addRect(10, 10, 20, 20);

    const QPainterPath both = a.united(b);
    CHECK(near(areaOf(both), 700, 1e-6) && both.fillRule() == Qt::OddEvenFill);
    CHECK(both.contains(QPointF(5, 5)) && both.contains(QPointF(15, 15)) && both.contains(QPointF(25, 25)));
    CHECK(!both.contains(QPointF(25, 5)) && !both.contains(QPointF(5, 25)));
    // One outline of eight corners, closed: nine points.
    CHECK(both.toFillPolygons().size() == 1 && both.elementCount() == 9);

    const QPainterPath common = a.intersected(b);
    CHECK(near(areaOf(common), 100, 1e-6) && common.boundingRect() == QRectF(10, 10, 10, 10));
    const QPainterPath rest = a.subtracted(b);
    CHECK(near(areaOf(rest), 300, 1e-6) && rest.contains(QPointF(5, 5)) && !rest.contains(QPointF(15, 15)));

    // The operators.
    CHECK((a | b) == both && (a + b) == both && (a & b) == common && (a - b) == rest);
    QPainterPath c = a;
    c |= b;
    CHECK(c == both);
    c = a;
    c &= b;
    CHECK(c == common);
    c = a;
    c -= b;
    CHECK(c == rest);
    c = a;
    c += b;
    CHECK(c == both);

    // Rectangles that share an edge make one rectangle.
    QPainterPath left, right;
    left.addRect(0, 0, 10, 10);
    right.addRect(10, 0, 10, 10);
    const QPainterPath wide = left.united(right);
    CHECK(wide.elementCount() == 5 && wide.boundingRect() == QRectF(0, 0, 20, 10) && near(areaOf(wide), 200, 1e-6));
    CHECK(left.intersected(right).isEmpty() && !left.intersects(right));
    CHECK(near(areaOf(left.subtracted(right)), 100, 1e-6));

    // A path minus itself is empty; with itself it is itself.
    CHECK(a.subtracted(a).isEmpty() && near(areaOf(a.intersected(a)), 400, 1e-6));
    CHECK(near(areaOf(a.united(a)), 400, 1e-6));

    // Apart: the union keeps both paths as they are, the difference keeps this one, the intersection is empty.
    QPainterPath far;
    far.addEllipse(100, 100, 10, 10);
    CHECK(a.subtracted(far) == a && a.intersected(far).isEmpty() && a.united(far) == a + far);
    CHECK(a.united(far).elementCount() == a.elementCount() + far.elementCount());
    CHECK(a.united(QPainterPath()) == a && QPainterPath().united(a) == a && QPainterPath().subtracted(a).isEmpty());

    // A ring of two circles, with a hole.
    QPainterPath outer, inner;
    outer.addEllipse(QPointF(50, 50), 40, 40);
    inner.addEllipse(QPointF(50, 50), 20, 20);
    const QPainterPath ring = outer - inner;
    CHECK(ring.contains(QPointF(50, 80)) && !ring.contains(QPointF(50, 50)) && !ring.contains(QPointF(0, 0)));
    CHECK(ring.toFillPolygons().size() == 2);
    const qreal pi = 3.14159265358979323846;
    CHECK(near(areaOf(ring), pi * (40 * 40 - 20 * 20), pi * (40 * 40 - 20 * 20) * 0.01));
    CHECK(outer.contains(inner) && !inner.contains(outer) && outer.intersects(inner));
    CHECK(!ring.contains(inner) && !ring.intersects(inner) && ring.intersects(outer));

    // Shapes that touch at a corner stay two loops.
    QPainterPath touch;
    touch.addRect(20, 20, 10, 10);
    const QPainterPath pair = a.united(touch);
    CHECK(pair.toFillPolygons().size() == 2 && near(areaOf(pair), 500, 1e-6));

    // simplified() follows the fill rule of the path.
    QPainterPath overlapping = a;
    overlapping.addRect(10, 10, 20, 20);
    const QPainterPath evenOdd = overlapping.simplified();
    CHECK(evenOdd.contains(QPointF(5, 5)) && !evenOdd.contains(QPointF(15, 15)) && near(areaOf(evenOdd), 600, 1e-6));
    overlapping.setFillRule(Qt::WindingFill);
    CHECK(near(areaOf(overlapping.simplified()), 700, 1e-6));
    // A star that crosses itself: with the winding rule its middle is inside.
    QPainterPath star;
    star.setFillRule(Qt::WindingFill);
    for (int i = 0; i < 5; ++i) {
        const qreal angle = (90 + i * 144) * pi / 180;
        const QPointF p(50 + 40 * std::cos(angle), 50 - 40 * std::sin(angle));
        if (i == 0)
            star.moveTo(p);
        else
            star.lineTo(p);
    }
    star.closeSubpath();
    const QPainterPath solid = star.simplified();
    CHECK(solid.contains(QPointF(50, 50)) && solid.toFillPolygons().size() == 1 && solid.elementCount() == 11);
    star.setFillRule(Qt::OddEvenFill);
    CHECK(!star.simplified().contains(QPointF(50, 50)) && star.simplified().toFillPolygons().size() == 5);

    // Shapes on a grid, whose edges go back over each other, meet at their vertices and end on other edges: what
    // each operation says is inside agrees with the two paths, point by point, at several scales.
    QPainterPath grid1, grid2;
    grid1.moveTo(100, 40);
    for (const QPointF &p : {QPointF(40, 90), QPointF(60, 30), QPointF(90, 20), QPointF(100, 40)})
        grid1.lineTo(p);
    grid1.moveTo(90, 20);
    for (const QPointF &p : {QPointF(100, 80), QPointF(70, 20), QPointF(70, 50), QPointF(40, 30), QPointF(80, 30),
                             QPointF(30, 20), QPointF(80, 60), QPointF(30, 60), QPointF(90, 20)})
        grid1.lineTo(p);
    grid2.moveTo(70, 40);
    for (const QPointF &p : {QPointF(70, 70), QPointF(50, 80), QPointF(20, 50), QPointF(90, 70), QPointF(70, 50),
                             QPointF(70, 90), QPointF(50, 60), QPointF(60, 90), QPointF(70, 40)})
        grid2.lineTo(p);
    grid2.moveTo(10, 60);
    for (const QPointF &p : {QPointF(90, 50), QPointF(80, 50), QPointF(30, 0), QPointF(60, 50), QPointF(40, 70),
                             QPointF(70, 30), QPointF(10, 60)})
        grid2.lineTo(p);
    grid2.setFillRule(Qt::WindingFill);
    for (const qreal scale : {1.0, 0.001, 0.37}) {
        const QTransform t = QTransform::fromScale(scale, scale);
        const QPainterPath p = t.map(grid1), q = t.map(grid2);
        const QPainterPath ops[4] = {p.united(q), p.intersected(q), p.subtracted(q), q.simplified()};
        int wrong = 0;
        for (int y = 0; y < 100; ++y)
            for (int x = 0; x < 100; ++x) {
                const QPointF at = QPointF(x + 0.37, y + 0.71) * scale;
                const bool inP = p.contains(at), inQ = q.contains(at);
                const bool expected[4] = {inP || inQ, inP && inQ, inP && !inQ, inQ};
                for (int k = 0; k < 4; ++k)
                    wrong += ops[k].contains(at) != expected[k] ? 1 : 0;
            }
        CHECK(wrong == 0);
    }

    // Polygons.
    const QPolygonF square(QRectF(0, 0, 20, 20)), shifted(QRectF(10, 10, 20, 20));
    const QPolygonF joined = square.united(shifted);
    CHECK(joined.isClosed() && joined.size() == 9 && joined.containsPoint(QPointF(25, 25), Qt::OddEvenFill));
    CHECK(square.intersected(shifted).boundingRect() == QRectF(10, 10, 10, 10));
    CHECK(!square.subtracted(shifted).containsPoint(QPointF(15, 15), Qt::OddEvenFill));
    CHECK(square.intersects(shifted) && !square.intersects(QPolygonF(QRectF(50, 50, 5, 5))));
    const QPolygon isquare(QRect(0, 0, 21, 21), true), ishifted(QRect(10, 10, 21, 21), true);
    CHECK(isquare.intersected(ishifted).boundingRect() == QRect(10, 10, 11, 11) && isquare.intersects(ishifted));
    CHECK(isquare.united(ishifted).size() == 9 && isquare.subtracted(ishifted).size() == 7);

    // Painted: the ring has its hole.
    const QImage painted = paint(100, 100, [&](QPainter &p) { p.fillPath(ring, QColor(0, 0, 200)); });
    CHECK(color(painted.pixel(50, 85), 0, 0, 200) && white(painted.pixel(50, 50)) && white(painted.pixel(2, 2)));
}

// A 20 by 20 image of four colored quadrants: red at the top left, green at the top right, blue at the bottom left
// and black at the bottom right.
static QImage quadrants() {
    QImage image(20, 20, QImage::Format_ARGB32);
    for (int y = 0; y < 20; ++y) {
        for (int x = 0; x < 20; ++x) {
            const QRgb c =
                y < 10 ? (x < 10 ? qRgb(255, 0, 0) : qRgb(0, 255, 0)) : (x < 10 ? qRgb(0, 0, 255) : qRgb(0, 0, 0));
            image.setPixel(x, y, c);
        }
    }
    return image;
}

static void testTransformedImages() {
    const QImage source = quadrants();
    // Rotated by 90 degrees about the center of the image: red moves to the top right, green to the bottom right.
    for (const bool smooth : {false, true}) {
        const QImage out = paint(40, 40, [&](QPainter &p) {
            p.setRenderHint(QPainter::SmoothPixmapTransform, smooth);
            p.translate(20, 20);
            p.rotate(90);
            p.drawImage(QPointF(-10, -10), source);
        });
        CHECK(color(out.pixel(25, 15), 255, 0, 0)); // red
        CHECK(color(out.pixel(25, 25), 0, 255, 0)); // green
        CHECK(color(out.pixel(15, 15), 0, 0, 255)); // blue
        CHECK(color(out.pixel(15, 25), 0, 0, 0));   // black
        CHECK(white(out.pixel(5, 20)) && white(out.pixel(35, 20)) && white(out.pixel(20, 5)));
    }
    // Rotated by 45 degrees, the image is a diamond: the corners of its bounding box stay white.
    {
        const QImage out = paint(60, 60, [&](QPainter &p) {
            p.translate(30, 30);
            p.rotate(45);
            p.drawImage(QRectF(-10, -10, 20, 20), source);
        });
        CHECK(white(out.pixel(17, 17)) && white(out.pixel(42, 17)) && white(out.pixel(17, 42)) &&
              white(out.pixel(42, 42)));
        CHECK(color(out.pixel(30, 22), 255, 0, 0)); // the top corner of the diamond was the top left
        CHECK(color(out.pixel(38, 30), 0, 255, 0));
        CHECK(color(out.pixel(22, 30), 0, 0, 255));
        CHECK(color(out.pixel(30, 38), 0, 0, 0));
    }
    // With antialiasing, the edges of a rotated image are partly covered.
    {
        const QImage out = paint(60, 60, [&](QPainter &p) {
            p.setRenderHint(QPainter::Antialiasing);
            p.translate(30, 30);
            p.rotate(30);
            p.drawImage(QRectF(-10, -10, 20, 20), source);
        });
        int partial = 0;
        for (int y = 0; y < 60; ++y) {
            for (int x = 0; x < 60; ++x) {
                const QRgb c = out.pixel(x, y);
                if (qRed(c) > 30 && qRed(c) < 225 && qGreen(c) > 30 && qGreen(c) < 225 && qBlue(c) > 30 &&
                    qBlue(c) < 225)
                    ++partial;
            }
        }
        CHECK(partial > 10);
    }
    // Mirrored by a negative scale: red moves to the top right.
    {
        const QImage out = paint(20, 20, [&](QPainter &p) {
            p.translate(20, 0);
            p.scale(-1, 1);
            p.drawImage(QPointF(0, 0), source);
        });
        CHECK(color(out.pixel(15, 5), 255, 0, 0) && color(out.pixel(5, 5), 0, 255, 0));
        CHECK(color(out.pixel(15, 15), 0, 0, 255) && color(out.pixel(5, 15), 0, 0, 0));
    }
    // A source rectangle and opacity apply under rotation too: only the green quadrant, at half opacity.
    {
        const QImage out = paint(40, 40, [&](QPainter &p) {
            p.setOpacity(0.5);
            p.translate(20, 20);
            p.rotate(180);
            p.drawImage(QRectF(-10, -10, 20, 20), source, QRectF(10, 0, 10, 10));
        });
        CHECK(color(out.pixel(20, 20), 127, 255, 127, 4));
        CHECK(white(out.pixel(5, 5)));
    }
    // Every pixel of a turned and scaled image is the nearest one of the source: the pixels inside the image,
    // which are drawn without a test for each, as the ones on its edge. With a clip path too, which blends them.
    for (const bool clipPath : {false, true}) {
        QTransform t;
        t.translate(40, 40);
        t.rotate(30);
        t.scale(2.5, 1.5);
        const QImage out = paint(80, 80, [&](QPainter &p) {
            if (clipPath) {
                QPainterPath all;
                all.addRect(QRectF(0, 0, 80, 80));
                p.setClipPath(all);
            }
            p.setTransform(t);
            p.drawImage(QPointF(-10, -10), source);
        });
        const QTransform back = t.inverted();
        int wrong = 0;
        for (int y = 0; y < 80; ++y) {
            for (int x = 0; x < 80; ++x) {
                const QPointF at = back.map(QPointF(x + 0.5, y + 0.5)) + QPointF(10, 10);
                const bool in = at.x() >= 0 && at.x() < 20 && at.y() >= 0 && at.y() < 20;
                const QRgb expected = in ? source.pixel(static_cast<int>(at.x()), static_cast<int>(at.y())) : 0xffffffffu;
                wrong += (out.pixel(x, y) | 0xff000000u) == (expected | 0xff000000u) ? 0 : 1;
            }
        }
        CHECK(wrong == 0);
    }
}

static void testPixmapCacheKey() {
    CHECK(QPixmap().cacheKey() == 0);
    QPixmap a(8, 8);
    a.fill(Qt::red);
    const qint64 filled = a.cacheKey();
    CHECK(filled != 0);
    QPixmap b = a;
    CHECK(b.cacheKey() == filled); // copies share the key
    b.fill(Qt::blue);
    CHECK(b.cacheKey() != filled && a.cacheKey() == filled); // writing to a copy gives it its own key
    CHECK(QPixmap::fromImage(a.toImage()).cacheKey() == filled);
}

static void testPixmapCalls() {
    const QPixmap source = QPixmap::fromImage(quadrants()); // red, green / blue, black; 10 px each
    CHECK(QPixmap::defaultDepth() == 32 && source.hasAlpha() == source.hasAlphaChannel());

    // detach(): a copy shares the pixels until detached; the pixels stay the same.
    QPixmap copy = source;
    CHECK(!copy.isDetached());
    copy.detach();
    CHECK(copy.isDetached() && copy.toImage().pixel(15, 5) == source.toImage().pixel(15, 5));

    // transformed(): 90 degrees clockwise puts red top right, green bottom right, blue top left.
    QTransform quarter;
    quarter.rotate(90);
    const QImage turned = source.transformed(quarter).toImage();
    CHECK(turned.size() == QSize(20, 20));
    CHECK(color(turned.pixel(15, 5), 255, 0, 0) && color(turned.pixel(15, 15), 0, 255, 0));
    CHECK(color(turned.pixel(5, 5), 0, 0, 255) && color(turned.pixel(5, 15), 0, 0, 0));
    // The translation of the matrix is ignored, and the result holds the whole image.
    const QTransform moved = QTransform::fromTranslate(100, 50) * QTransform::fromScale(2, 1);
    CHECK(source.transformed(moved).size() == QSize(40, 20));
    CHECK(QPixmap::trueMatrix(moved, 20, 20).mapRect(QRect(0, 0, 20, 20)) == QRect(0, 0, 40, 20));
    CHECK(QPixmap().transformed(quarter).isNull());

    // scroll(): the right half moves over the left half; the right half is what was exposed.
    QPixmap scrolled = source;
    QRegion exposed;
    scrolled.scroll(-10, 0, scrolled.rect(), &exposed);
    const QImage after = scrolled.toImage();
    CHECK(color(after.pixel(5, 5), 0, 255, 0) && color(after.pixel(5, 15), 0, 0, 0));
    CHECK(color(after.pixel(15, 5), 0, 255, 0)); // not moved onto: kept
    CHECK(exposed.boundingRect() == QRect(10, 0, 10, 20));
    CHECK(color(source.toImage().pixel(5, 5), 255, 0, 0)); // the pixmap it was copied from is untouched

    // convertFromImage(), fromImage(QImage &&), fromImageReader()
    QPixmap converted;
    CHECK(converted.convertFromImage(quadrants()) && converted.size() == QSize(20, 20));
    CHECK(!converted.convertFromImage(QImage()) && converted.isNull());
    QImage own(4, 4, QImage::Format_ARGB32_Premultiplied);
    own.fill(Qt::red);
    const qint64 key = own.cacheKey();
    CHECK(QPixmap::fromImage(std::move(own)).cacheKey() == key); // taken, not copied
    CHECK(QPixmap::fromImageReader(nullptr).isNull());
}

static void testImageCacheKey() {
    QImage a(8, 8, QImage::Format_ARGB32_Premultiplied);
    CHECK(QImage().cacheKey() == 0 && a.cacheKey() != 0);
    a.fill(Qt::red);
    const qint64 filled = a.cacheKey();
    QImage b = a;
    CHECK(b.cacheKey() == filled); // copies share the key
    (void)b.constBits();
    (void)b.constScanLine(0);
    CHECK(b.cacheKey() == filled && a.cacheKey() == filled); // reading does not change it
    b.setPixel(0, 0, qRgb(0, 0, 255));
    CHECK(b.cacheKey() != filled && a.cacheKey() == filled); // writing to a copy gives it its own key
    const qint64 written = b.cacheKey();
    b.fill(Qt::green);
    CHECK(b.cacheKey() != written);
    const qint64 green = b.cacheKey();
    {
        QPainter p(&b);
        p.fillRect(0, 0, 2, 2, Qt::black);
    }
    CHECK(b.cacheKey() != green); // painting changes it
    QImage c(8, 8, QImage::Format_ARGB32_Premultiplied);
    CHECK(c.cacheKey() != a.cacheKey() && c.cacheKey() != b.cacheKey());
}

// Clip paths: exact shapes, aliased or antialiased, through every kind of drawing; intersected with each other and with
// rectangles, under transformations, saved and restored, and turned off and on.
static void testClipPaths() {
    QPainterPath circle;
    circle.addEllipse(QRectF(0, 0, 40, 40));
    const auto black = [](QRgb p) { return isColor(p, 0, 0, 0, 0); };

    // 1. A circle: the middle is painted, the corners of its bounding rectangle are not.
    const QImage aliased = paint(40, 40, [&](QPainter &p) {
        p.setClipPath(circle);
        p.fillRect(QRect(0, 0, 40, 40), Qt::black);
    });
    CHECK(black(aliased.pixel(20, 20)) && black(aliased.pixel(2, 20)) && black(aliased.pixel(20, 37)));
    CHECK(white(aliased.pixel(1, 1)) && white(aliased.pixel(38, 1)) && white(aliased.pixel(38, 38)));
    // Aliased, each pixel is in or out.
    bool twoTone = true;
    for (int y = 0; y < 40; ++y)
        for (int x = 0; x < 40; ++x)
            twoTone = twoTone && (black(aliased.pixel(x, y)) || white(aliased.pixel(x, y)));
    CHECK(twoTone);
    // The region is the bounding rectangle.
    {
        QImage image(40, 40, QImage::Format_RGB32);
        QPainter p(&image);
        p.setClipPath(circle);
        CHECK(p.clipRegion() == QRegion(0, 0, 40, 40));
    }

    // 2. Antialiased, the edge is in between.
    const QImage smooth = paint(40, 40, [&](QPainter &p) {
        p.setRenderHint(QPainter::Antialiasing);
        p.setClipPath(circle);
        p.fillRect(QRect(0, 0, 40, 40), Qt::black);
    });
    int between = 0;
    for (int y = 0; y < 40; ++y)
        for (int x = 0; x < 40; ++x)
            between += !black(smooth.pixel(x, y)) && !white(smooth.pixel(x, y)) ? 1 : 0;
    CHECK(between > 20);
    CHECK(black(smooth.pixel(20, 20)) && white(smooth.pixel(1, 1)));

    // 3. Images, paths, lines and alpha masks are clipped as rectangles are.
    QImage red(40, 40, QImage::Format_RGB32);
    red.fill(QColor(255, 0, 0));
    const QImage images = paint(40, 40, [&](QPainter &p) {
        p.setClipPath(circle);
        p.drawImage(QPoint(0, 0), red);
    });
    CHECK(color(images.pixel(20, 20), 255, 0, 0) && white(images.pixel(1, 1)));
    const QImage scaledImage = paint(40, 40, [&](QPainter &p) {
        p.setClipPath(circle);
        p.drawImage(QRectF(0, 0, 40, 40), red, QRectF(0, 0, 20, 20));
        p.rotate(0.0001); // a transformed image
        p.drawImage(QPointF(0, 0), red);
    });
    CHECK(color(scaledImage.pixel(20, 20), 255, 0, 0) && white(scaledImage.pixel(1, 1)));
    const QImage paths = paint(40, 40, [&](QPainter &p) {
        p.setClipPath(circle);
        p.setPen(QPen(Qt::black, 3));
        p.drawLine(0, 1, 40, 1);   // all outside but the middle
        p.setBrush(Qt::black);
        p.drawEllipse(QRectF(-10, 25, 60, 30)); // a path through the clip
    });
    CHECK(black(paths.pixel(20, 1)) && white(paths.pixel(2, 1)) && black(paths.pixel(20, 36)) &&
          white(paths.pixel(1, 38)));

    // 4. Intersected: only what is inside both is painted.
    QPainterPath right;
    right.addRect(QRectF(20, 0, 20, 40));
    const QImage both = paint(40, 40, [&](QPainter &p) {
        p.setClipPath(circle);
        p.setClipPath(right, Qt::IntersectClip);
        p.fillRect(QRect(0, 0, 40, 40), Qt::black);
    });
    CHECK(black(both.pixel(30, 20)) && white(both.pixel(10, 20)) && white(both.pixel(38, 1)));
    // A rectangle intersected keeps the path.
    const QImage withRect = paint(40, 40, [&](QPainter &p) {
        p.setClipPath(circle);
        p.setClipRect(QRectF(0, 0, 40, 20), Qt::IntersectClip);
        p.fillRect(QRect(0, 0, 40, 40), Qt::black);
    });
    CHECK(black(withRect.pixel(20, 10)) && white(withRect.pixel(20, 30)) && white(withRect.pixel(1, 1)));
    // Replaced: a region or a new path takes the place of the old path.
    const QImage replaced = paint(40, 40, [&](QPainter &p) {
        p.setClipPath(circle);
        p.setClipRegion(QRegion(0, 0, 40, 40));
        p.fillRect(QRect(0, 0, 40, 40), Qt::black);
    });
    CHECK(black(replaced.pixel(1, 1)));
    const QImage replacedPath = paint(40, 40, [&](QPainter &p) {
        p.setClipPath(circle);
        p.setClipPath(right);
        p.fillRect(QRect(0, 0, 40, 40), Qt::black);
    });
    CHECK(black(replacedPath.pixel(38, 1)) && white(replacedPath.pixel(10, 20)));
    // An empty path clips everything.
    const QImage empty = paint(40, 40, [&](QPainter &p) {
        p.setClipPath(QPainterPath());
        p.fillRect(QRect(0, 0, 40, 40), Qt::black);
    });
    CHECK(white(empty.pixel(20, 20)));

    // 5. Saved and restored, and turned off and on again.
    const QImage restored = paint(40, 40, [&](QPainter &p) {
        p.save();
        p.setClipPath(right);
        p.restore();
        p.setClipPath(circle);
        p.save();
        p.setClipRegion(QRegion(0, 0, 40, 40));
        p.restore();
        p.fillRect(QRect(0, 0, 40, 40), Qt::black);
    });
    CHECK(black(restored.pixel(5, 20)) && white(restored.pixel(1, 1)));
    const QImage toggled = paint(40, 40, [&](QPainter &p) {
        p.setClipPath(circle);
        p.setClipping(false);
        p.fillRect(QRect(0, 0, 40, 2), Qt::black);
        p.setClipping(true);
        p.fillRect(QRect(0, 38, 40, 2), Qt::black);
    });
    CHECK(black(toggled.pixel(1, 1)) && white(toggled.pixel(1, 39)) && black(toggled.pixel(20, 39)));

    // 6. Under a transformation: the path and a rectangle follow it exactly, rather than their bounding rectangles.
    const QImage moved = paint(40, 40, [&](QPainter &p) {
        p.translate(20, 0);
        p.setClipPath(circle);
        p.resetTransform();
        p.fillRect(QRect(0, 0, 40, 40), Qt::black);
    });
    CHECK(black(moved.pixel(39, 20)) && white(moved.pixel(10, 20)) && white(moved.pixel(21, 1)));
    const QImage rotated = paint(40, 40, [&](QPainter &p) {
        p.translate(20, 20);
        p.rotate(45);
        p.setClipRect(QRectF(-10, -10, 20, 20));
        p.resetTransform();
        p.fillRect(QRect(0, 0, 40, 40), Qt::black);
    });
    // A diamond: its middle and its points, not the corners of the square around it.
    CHECK(black(rotated.pixel(20, 20)) && black(rotated.pixel(20, 7)) && black(rotated.pixel(7, 20)));
    CHECK(white(rotated.pixel(9, 9)) && white(rotated.pixel(30, 30)));

    // 7. On an image with a device pixel ratio of 2, in device pixels.
    {
        QImage image(80, 80, QImage::Format_RGB32);
        image.setDevicePixelRatio(2);
        image.fill(Qt::white);
        QPainter p(&image);
        p.setClipPath(circle);
        p.fillRect(QRect(0, 0, 40, 40), Qt::black);
        p.end();
        CHECK(black(image.pixel(40, 40)) && black(image.pixel(4, 40)) && white(image.pixel(3, 3)) &&
              white(image.pixel(76, 76)));
    }
}

// A clip path on a picture with a device pixel ratio of 2, as a phone's screen has: the painter scales by 2, and the
// path is in the same logical coordinates as what it clips, both for fills and for pictures drawn in.
static void testClipPathsAtRatio() {
    QImage image(400, 400, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(2);
    image.fill(Qt::white);
    QPixmap red(400, 400);
    red.setDevicePixelRatio(2);
    red.fill(Qt::red);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath top;
    top.addRoundedRect(QRectF(20, 20, 100, 50), 25, 25);
    p.save();
    p.setClipPath(top);
    p.fillRect(QRect(0, 0, 200, 200), Qt::blue);
    p.restore();
    QPainterPath bottom;
    bottom.addRoundedRect(QRectF(20, 100, 100, 50), 25, 25);
    p.save();
    p.setClipPath(bottom);
    p.drawPixmap(QRectF(20, 100, 100, 50), red, QRectF(40, 200, 200, 100));
    p.restore();
    p.end();
    const auto at = [&](int x, int y) { return image.pixelColor(x * 2, y * 2); }; // in logical coordinates
    CHECK(at(70, 45) == QColor(Qt::blue));
    CHECK(at(150, 45) == QColor(Qt::white) && at(70, 10) == QColor(Qt::white));
    CHECK(at(21, 21) == QColor(Qt::white)); // outside the rounded corner
    CHECK(at(70, 125) == QColor(Qt::red));
    CHECK(at(150, 125) == QColor(Qt::white) && at(70, 160) == QColor(Qt::white));
    CHECK(at(21, 101) == QColor(Qt::white));
}

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    testTransform();
    testTransformFuzzy();
    testTextUnderRoundTripRotation();
    testTextRectangleRounding();
    testPaths();
    testStroker();
    testPathSetOperations();
    testPensAndBrushes();
    testPainting();
    testClipPaths();
    testClipPathsAtRatio();
    testSvgPaths();
    testTransformedImages();
    testImageCacheKey();
    testPixmapCacheKey();
    testPixmapCalls();
    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    else
        std::printf("all painter tests passed\n");
    return g_failures ? 1 : 0;
}
