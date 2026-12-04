// MIT License - see LICENSE
//
// Tests for Nt Font Awesome: the names, aliases and code points, and drawing in the three styles. A build without
// FreeType cannot load the fonts, so the drawing is checked only where they are there.
#include <QtFontAwesome/QtFontAwesome>
#include <QtGui/QtGui>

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

void testNames() {
    CHECK(QFontAwesome::names(QFontAwesome::Solid).size() >= 1300);
    CHECK(QFontAwesome::names(QFontAwesome::Regular).size() >= 150);
    CHECK(QFontAwesome::names(QFontAwesome::Brands).size() >= 500);
    CHECK(QFontAwesome::hasIcon(QStringLiteral("house")));
    CHECK(QFontAwesome::hasIcon(QStringLiteral("fa-house")));
    CHECK(QFontAwesome::hasIcon(QStringLiteral("House")));
    CHECK(QFontAwesome::hasIcon(QStringLiteral("house"), QFontAwesome::Regular));
    CHECK(!QFontAwesome::hasIcon(QStringLiteral("github")));
    CHECK(QFontAwesome::hasIcon(QStringLiteral("github"), QFontAwesome::Brands));
    CHECK(!QFontAwesome::hasIcon(QStringLiteral("no-such-icon")));
    CHECK(!QFontAwesome::hasIcon(QString()));
    // Names of older versions stand for the new ones, and the code points are Font Awesome's.
    CHECK(QFontAwesome::glyph(QStringLiteral("home")) == QFontAwesome::glyph(QStringLiteral("house")));
    CHECK(QFontAwesome::glyph(QStringLiteral("house")) == QString(QChar(0xF015)));
    CHECK(QFontAwesome::glyph(QStringLiteral("github"), QFontAwesome::Brands) == QString(QChar(0xF09B)));
    CHECK(QFontAwesome::glyph(QStringLiteral("github")).isEmpty());
    CHECK(QFontAwesome::title(QStringLiteral("house")) == QStringLiteral("House"));
    CHECK(QFontAwesome::icon(QStringLiteral("no-such-icon")).isNull());
    CHECK(QFontAwesome::pixmap(QStringLiteral("no-such-icon"), 16).isNull());
}

void testDrawing() {
    if (QFontAwesome::fontFamily(QFontAwesome::Solid).isEmpty() || QFontAwesome::fontFamily(QFontAwesome::Brands).isEmpty()) {
        std::printf("SKIP drawing: the Font Awesome fonts cannot be loaded here (no FreeType?)\n");
        return;
    }
    const QImage solid = QFontAwesome::pixmap(QStringLiteral("house"), 48, QColor(20, 40, 60)).toImage();
    const QImage regular =
        QFontAwesome::pixmap(QStringLiteral("house"), 48, QColor(20, 40, 60), QFontAwesome::Regular).toImage();
    CHECK(painted(solid) > 200);
    CHECK(painted(regular) > 100);
    // The solid house is filled, the regular one is an outline: it has less ink, and the two are told apart by weight.
    CHECK(painted(solid) > painted(regular) * 12 / 10);
    const QImage logo = QFontAwesome::pixmap(QStringLiteral("github"), 48, Qt::black, QFontAwesome::Brands).toImage();
    CHECK(painted(logo) > 400);
    // A fully painted pixel has the color that was asked for.
    bool colored = false;
    for (int y = 0; y < solid.height() && !colored; ++y)
        for (int x = 0; x < solid.width(); ++x) {
            const QColor pixel = solid.pixelColor(x, y);
            if (pixel.alpha() == 255 && pixel.red() == 20 && pixel.green() == 40 && pixel.blue() == 60) {
                colored = true;
                break;
            }
        }
    CHECK(colored);
    const QPixmap doubled = QFontAwesome::pixmap(QStringLiteral("house"), 16, QColor(), QFontAwesome::Solid, 2.0);
    CHECK(doubled.width() == 32 && qFuzzyCompare(doubled.devicePixelRatio(), 2.0));
    const QIcon icon = QFontAwesome::icon(QStringLiteral("magnifying-glass"), Qt::black);
    CHECK(!icon.isNull());
    CHECK(!icon.pixmap(QSize(24, 24), QIcon::Disabled).isNull());
}

} // namespace

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    testNames();
    testDrawing();
    if (g_failures == 0)
        std::printf("test_fontawesome: all passed\n");
    return g_failures == 0 ? 0 : 1;
}
