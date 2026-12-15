// MIT License - see LICENSE
//
// Tests for Nt Icon Packs: the packs that are compiled in, their names and glyphs, and drawing. A build without FreeType
// cannot load a font, so the drawing is checked only where the fonts are there.
#include <QtGui/QtGui>
#include <QtIconPacks/QtIconPacks>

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

void testPacks() {
    const QStringList packs = QIconPacks::packs();
    for (const char *id : {"lucide", "material-design", "phosphor", "phosphor-bold", "phosphor-light", "phosphor-thin",
                           "phosphor-fill", "tabler", "tabler-filled", "codicons", "eva-icons", "simple-line-icons",
                           "bootstrap-icons"})
        CHECK(packs.contains(QLatin1String(id)));
    CHECK(QIconPacks::license(QStringLiteral("lucide")) == QStringLiteral("ISC"));
    CHECK(QIconPacks::license(QStringLiteral("tabler")) == QStringLiteral("MIT"));
    CHECK(QIconPacks::license(QStringLiteral("material-design")).startsWith(QLatin1String("Apache")));
    CHECK(QIconPacks::title(QStringLiteral("phosphor-bold")) == QStringLiteral("Phosphor Bold"));
    CHECK(!QIconPacks::version(QStringLiteral("lucide")).isEmpty());
    CHECK(QIconPacks::title(QStringLiteral("no-such-pack")).isEmpty());
    CHECK(QIconPacks::names(QStringLiteral("no-such-pack")).isEmpty());
    CHECK(QIconPacks::names(QStringLiteral("lucide")).size() > 2000);
    CHECK(QIconPacks::names(QStringLiteral("material-design")).size() > 7000);
    CHECK(QIconPacks::names(QStringLiteral("phosphor")).size() > 1400);
    CHECK(QIconPacks::names(QStringLiteral("tabler")).size() > 5000);
    CHECK(QIconPacks::names(QStringLiteral("codicons")).size() > 700);
    CHECK(QIconPacks::names(QStringLiteral("bootstrap-icons")).size() > 1900);
    CHECK(QIconPacks::names(QStringLiteral("eva-icons")).size() > 450);
    CHECK(QIconPacks::names(QStringLiteral("simple-line-icons")).size() > 150);
    CHECK(QIconPacks::hasIcon(QStringLiteral("lucide"), QStringLiteral("house")));
    CHECK(QIconPacks::hasIcon(QStringLiteral("bootstrap-icons"), QStringLiteral("house")));
    CHECK(QIconPacks::hasIcon(QStringLiteral("eva-icons"), QStringLiteral("home-outline")));
    CHECK(QIconPacks::hasIcon(QStringLiteral("simple-line-icons"), QStringLiteral("user")));
    CHECK(QIconPacks::hasIcon(QStringLiteral("phosphor-fill"), QStringLiteral("heart")));
    CHECK(QIconPacks::hasIcon(QStringLiteral("material-design"), QStringLiteral("home")));
    CHECK(QIconPacks::hasIcon(QStringLiteral("codicons"), QStringLiteral("add")));
    CHECK(!QIconPacks::hasIcon(QStringLiteral("lucide"), QStringLiteral("no-such-icon")));
    CHECK(!QIconPacks::hasIcon(QStringLiteral("no-such-pack"), QStringLiteral("house")));
    CHECK(QIconPacks::glyph(QStringLiteral("codicons"), QStringLiteral("add")) == QString(QChar(0xEA60)));
    CHECK(QIconPacks::glyph(QStringLiteral("lucide"), QStringLiteral("no-such-icon")).isEmpty());
    // Code points above the Basic Multilingual Plane are one character of two code units.
    CHECK(QIconPacks::glyph(QStringLiteral("material-design"), QStringLiteral("home")).size() == 2);
    CHECK(QIconPacks::icon(QStringLiteral("lucide"), QStringLiteral("no-such-icon")).isNull());
    CHECK(QIconPacks::pixmap(QStringLiteral("lucide"), QStringLiteral("house"), 0).isNull());
}

void testDrawing() {
    if (QIconPacks::fontFamily(QStringLiteral("lucide")).isEmpty()) {
        std::printf("SKIP drawing: the icon fonts cannot be loaded here (no FreeType?)\n");
        return;
    }
    // One icon of every pack draws, in the color asked for.
    const struct {
        const char *pack;
        const char *icon;
    } samples[] = {{"lucide", "house"},        {"material-design", "home"}, {"phosphor", "house"},
                   {"phosphor-bold", "house"}, {"phosphor-light", "house"}, {"phosphor-thin", "house"},
                   {"phosphor-fill", "house"}, {"tabler", "home"},          {"tabler-filled", "home"},
                   {"codicons", "home"},      {"eva-icons", "home"},
                   {"simple-line-icons", "user"}, {"bootstrap-icons", "house"}};
    int ink[13] = {};
    int n = 0;
    for (const auto &sample : samples) {
        const QImage image = QIconPacks::pixmap(QLatin1String(sample.pack), QLatin1String(sample.icon), 48,
                                                QColor(20, 40, 60)).toImage();
        ink[n] = painted(image);
        if (ink[n] < 80) {
            std::printf("FAIL cannot draw %s in %s\n", sample.icon, sample.pack);
            ++g_failures;
        }
        ++n;
    }
    // Tabler's two fonts share a family name: the filled home comes from the filled font, with more ink than the outline.
    CHECK(ink[8] > ink[7] * 6 / 5);
    // The weights of Phosphor: bold has more ink than regular, and regular more than thin.
    CHECK(ink[3] > ink[2]);
    CHECK(ink[2] > ink[5]);
    CHECK(ink[6] > ink[2]);
    const QImage image = QIconPacks::pixmap(QStringLiteral("phosphor-fill"), QStringLiteral("heart"), 48,
                                            QColor(20, 40, 60)).toImage();
    bool colored = false;
    for (int y = 0; y < image.height() && !colored; ++y)
        for (int x = 0; x < image.width(); ++x) {
            const QColor pixel = image.pixelColor(x, y);
            if (pixel.alpha() == 255 && pixel.red() == 20 && pixel.green() == 40 && pixel.blue() == 60) {
                colored = true;
                break;
            }
        }
    CHECK(colored);
    const QPixmap doubled = QIconPacks::pixmap(QStringLiteral("lucide"), QStringLiteral("house"), 16, QColor(), 2.0);
    CHECK(doubled.width() == 32 && qFuzzyCompare(doubled.devicePixelRatio(), 2.0));
    const QIcon icon = QIconPacks::icon(QStringLiteral("tabler"), QStringLiteral("home"), Qt::black);
    CHECK(!icon.isNull());
    CHECK(!icon.pixmap(QSize(24, 24), QIcon::Disabled).isNull());
}

} // namespace

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    testPacks();
    testDrawing();
    if (g_failures == 0)
        std::printf("test_iconpacks: all passed\n");
    return g_failures == 0 ? 0 : 1;
}
