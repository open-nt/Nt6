// MIT License - see LICENSE
//
// Tests for Nt Brand Icons: the logos compiled into the package, their titles, colors and glyphs, and drawing.
#include <QtBrandIcons/QtBrandIcons>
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
    const QStringList names = QBrandIcons::names();
    CHECK(names.size() >= 130);
    // Social networks, operating systems and the distributions that people ask for.
    for (const char *slug : {"github", "mastodon", "x", "reddit", "linux", "apple", "android", "freebsd", "debian",
                             "ubuntu", "fedora", "archlinux", "linuxmint", "opensuse", "alpinelinux", "nixos", "gentoo",
                             "popos", "redhat", "kalilinux", "raspberrypi"})
        CHECK(QBrandIcons::hasBrand(QLatin1String(slug)));
    CHECK(!QBrandIcons::hasBrand(QStringLiteral("no-such-brand")));
    CHECK(!QBrandIcons::hasBrand(QStringLiteral("../debian")));
    CHECK(QBrandIcons::title(QStringLiteral("archlinux")) == QStringLiteral("Arch Linux"));
    CHECK(QBrandIcons::brandColor(QStringLiteral("debian")).isValid());
    CHECK(!QBrandIcons::brandColor(QStringLiteral("no-such-brand")).isValid());
    CHECK(QBrandIcons::svg(QStringLiteral("debian")).startsWith("<svg "));
    CHECK(QBrandIcons::svg(QStringLiteral("no-such-brand")).isEmpty());
    for (const QString &name : names) {
        CHECK(QBrandIcons::glyph(name).size() == 1);
        CHECK(!QBrandIcons::title(name).isEmpty());
    }
}

void testFontAwesomeNames() {
    CHECK(QBrandIcons::hasBrand(QStringLiteral("x-twitter")));
    CHECK(QBrandIcons::hasBrand(QStringLiteral("fa-github")));
    CHECK(QBrandIcons::hasBrand(QStringLiteral("weixin")));
    CHECK(QBrandIcons::svg(QStringLiteral("x-twitter")) == QBrandIcons::svg(QStringLiteral("x")));
    CHECK(QBrandIcons::glyph(QStringLiteral("x-twitter")) == QBrandIcons::glyph(QStringLiteral("x")));
    CHECK(!QBrandIcons::icon(QStringLiteral("fa-debian")).isNull());
}

void testDrawing() {
    // From the SVG, so that it needs no font. Every logo draws, in the color asked for.
    for (const QString &name : QBrandIcons::names()) {
        const QPixmap drawn = QBrandIcons::pixmap(name, 32, QColor(30, 60, 90));
        if (drawn.isNull() || painted(drawn.toImage()) < 30) {
            std::printf("FAIL cannot draw %s\n", qPrintable(name));
            ++g_failures;
        }
    }
    const QImage image = QBrandIcons::pixmap(QStringLiteral("github"), 48, QColor(30, 60, 90)).toImage();
    bool colored = false;
    for (int y = 0; y < image.height() && !colored; ++y)
        for (int x = 0; x < image.width(); ++x) {
            const QColor pixel = image.pixelColor(x, y);
            if (pixel.alpha() == 255 && pixel.red() == 30 && pixel.green() == 60 && pixel.blue() == 90) {
                colored = true;
                break;
            }
        }
    CHECK(colored);
    CHECK(QBrandIcons::pixmap(QStringLiteral("github"), 0).isNull());
    const QPixmap doubled = QBrandIcons::pixmap(QStringLiteral("github"), 16, QColor(), 2.0);
    CHECK(doubled.width() == 32 && qFuzzyCompare(doubled.devicePixelRatio(), 2.0));
    CHECK(!QBrandIcons::icon(QStringLiteral("debian")).isNull());
    CHECK(!QBrandIcons::icon(QStringLiteral("debian"), QBrandIcons::brandColor(QStringLiteral("debian"))).isNull());
    CHECK(QBrandIcons::icon(QStringLiteral("no-such-brand")).isNull());
}

void testFont() {
    if (QBrandIcons::fontFamily().isEmpty()) {
        std::printf("SKIP font: the brand font cannot be loaded here (no FreeType?)\n");
        return;
    }
    QImage image(48, 48, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setFont(QBrandIcons::font(48));
    painter.setPen(Qt::black);
    painter.drawText(QRectF(0, 0, 48, 48), Qt::AlignCenter, QBrandIcons::glyph(QStringLiteral("debian")));
    painter.end();
    CHECK(painted(image) > 100);
}

} // namespace

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    testNames();
    testFontAwesomeNames();
    testDrawing();
    testFont();
    if (g_failures == 0)
        std::printf("test_brandicons: all passed\n");
    return g_failures == 0 ? 0 : 1;
}
