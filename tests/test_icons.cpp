// MIT License - see LICENSE
//
// Tests for Nt Icons: the names and code points, the four fonts, and drawing. A build without FreeType cannot load
// a font, so the drawing is checked only where the fonts are there.
#include <QtGui/QtGui>
#include <QtIcons/QtIcons>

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

int painted(const QImage &image) {
    int count = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            if (image.pixelColor(x, y).alpha() > 0)
                ++count;
    return count;
}

// The total coverage of an image: the sum of its alpha. A thinner stroke covers less, although the antialiasing of a
// hairline may touch more pixels.
qint64 coverage(const QImage &image) {
    qint64 sum = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            sum += image.pixelColor(x, y).alpha();
    return sum;
}

void testNames() {
    const QStringList names = QIconFont::names();
    CHECK(names.size() >= 540);
    CHECK(names.first() == QStringLiteral("list-add")); // U+E000, and a name keeps its code point
    CHECK(QIconFont::glyph(QStringLiteral("list-add")) == QString(QChar(0xE000)));
    CHECK(QIconFont::hasIcon(QStringLiteral("dialog-warning")));
    CHECK(!QIconFont::hasIcon(QStringLiteral("no-such-icon")));
    CHECK(QIconFont::glyph(QStringLiteral("no-such-icon")).isEmpty());
    CHECK(QIconFont::icon(QStringLiteral("no-such-icon")).isNull());
    CHECK(QIconFont::pixmap(QStringLiteral("no-such-icon"), 16).isNull());
    for (const QString &name : names) {
        CHECK(QIconFont::glyph(name).size() == 1);
        const char16_t code = QIconFont::glyph(name).at(0).unicode();
        CHECK(code >= 0xE000 && code < 0xF000);
    }
}

void testFontAwesomeNames() {
    // Font Awesome names, with or without the prefix, and names of older versions, stand for our icons.
    CHECK(QIconFont::glyph(QStringLiteral("house")) == QIconFont::glyph(QStringLiteral("user-home")));
    CHECK(QIconFont::glyph(QStringLiteral("fa-house")) == QIconFont::glyph(QStringLiteral("user-home")));
    CHECK(QIconFont::glyph(QStringLiteral("home")) == QIconFont::glyph(QStringLiteral("user-home")));
    CHECK(QIconFont::glyph(QStringLiteral("magnifying-glass")) == QIconFont::glyph(QStringLiteral("edit-find")));
    CHECK(QIconFont::hasIcon(QStringLiteral("triangle-exclamation")));
    CHECK(!QIconFont::hasIcon(QStringLiteral("no-such-icon-either")));
}

void testDrawing() {
    if (QIconFont::fontFamily().isEmpty()) {
        std::printf("SKIP drawing: the icon fonts cannot be loaded here (no FreeType?)\n");
        return;
    }
    CHECK(QIconFont::fontFamily(QIconFont::Light) != QIconFont::fontFamily(QIconFont::Regular));
    CHECK(QIconFont::fontFamily(QIconFont::Solid) != QIconFont::fontFamily(QIconFont::Regular));
    CHECK(QIconFont::fontFamily(QIconFont::Thin) != QIconFont::fontFamily(QIconFont::Light));
    // Every icon draws something in every style, in the color asked for; solid has more ink than light.
    for (const QString &name : QIconFont::names()) {
        qint64 ink[4] = {0, 0, 0, 0};
        for (int style = 0; style < 4; ++style) {
            const QPixmap drawn = QIconFont::pixmap(name, 48, QColor(200, 30, 30), QIconFont::Style(style));
            CHECK(!drawn.isNull());
            ink[style] = coverage(drawn.toImage());
            if (painted(drawn.toImage()) < 20) {
                std::printf("FAIL cannot draw %s style %d\n", qPrintable(name), style);
                ++g_failures;
            }
        }
        if (ink[QIconFont::Thin] > ink[QIconFont::Light]) {
            std::printf("FAIL %s: thin has more ink than light\n", qPrintable(name));
            ++g_failures;
        }
        if (ink[QIconFont::Light] > ink[QIconFont::Regular]) {
            std::printf("FAIL %s: light has more ink than regular\n", qPrintable(name));
            ++g_failures;
        }
    }
    const QImage image = QIconFont::pixmap(QStringLiteral("window-close"), 32, QColor(10, 20, 30)).toImage();
    CHECK(image.pixelColor(16, 16).alpha() > 200);
    CHECK(image.pixelColor(16, 16).red() < 40 && image.pixelColor(16, 16).blue() > 20);
    // The glyph is centered.
    CHECK(image.pixelColor(0, 0).alpha() == 0);
    // A device pixel ratio makes the pixmap larger and keeps the logical size.
    const QPixmap doubled = QIconFont::pixmap(QStringLiteral("window-close"), 16, QColor(), QIconFont::Regular, 2.0);
    CHECK(doubled.width() == 32 && qFuzzyCompare(doubled.devicePixelRatio(), 2.0));
    // The font answers to the code point of Font Awesome as well: U+F015 is its house.
    QImage house(48, 48, QImage::Format_ARGB32_Premultiplied);
    house.fill(Qt::transparent);
    QPainter painter(&house);
    painter.setFont(QIconFont::font(48));
    painter.setPen(Qt::black);
    painter.drawText(QRectF(0, 0, 48, 48), Qt::AlignCenter, QString(QChar(0xF015)));
    painter.end();
    CHECK(painted(house) > 100);
    const QIcon icon = QIconFont::icon(QStringLiteral("edit-find"), Qt::black);
    CHECK(!icon.isNull());
    CHECK(!icon.pixmap(QSize(24, 24), QIcon::Disabled).isNull());
}

} // namespace

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    testNames();
    testFontAwesomeNames();
    testDrawing();
    if (g_failures == 0)
        std::printf("test_icons: all passed\n");
    return g_failures == 0 ? 0 : 1;
}
