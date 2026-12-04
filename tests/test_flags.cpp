// MIT License - see LICENSE
//
// Nt Flags is tested by sampling the drawn flags in the middle of their fields, stripes and
// emblems, by looking flags up every way the API allows, and by comparing the SVG images of the
// guide with what QCountryFlag writes now (NT_UPDATE_DOC_IMAGES=1 rewrites them).
#include <QtCore>
#include <QtCore/qxmlstream.h>
#include <QtFlags>
#include <QtGui/qpainter.h>

#include <cstdio>
#include <utility>
#include <vector>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

namespace {

// The colour at (fx, fy), given as fractions of the width and height of an image \a height pixels
// high; fine details such as the border of a star need more pixels.
QRgb sample(const char *code, double fx, double fy, int height = 200) {
    const QImage image = QCountryFlag(code).toImage(height);
    return image.pixel(int(fx * image.width()), int(fy * image.height())) | 0xff000000;
}

// The share of the pixels in \a area (fractions of the flag) that differ from the colour of the
// field at the hoist on the same row, which is how much of it an emblem covers.
double emblemShare(const char *code, const QRectF &area) {
    const QImage image = QCountryFlag(code).toImage(200);
    int differing = 0, total = 0;
    for (int y = int(area.top() * image.height()); y < int(area.bottom() * image.height()); ++y) {
        const QRgb field = image.pixel(2, y);
        for (int x = int(area.left() * image.width()); x < int(area.right() * image.width()); ++x) {
            ++total;
            differing += image.pixel(x, y) != field;
        }
    }
    return total ? double(differing) / total : 0;
}

void testLookup() {
    CHECK(QCountryFlag().isNull());
    CHECK(QCountryFlag("XX").isNull());
    CHECK(QCountryFlag("").isNull());
    CHECK(QCountryFlag("FRAN").isNull());
    CHECK(QCountryFlag(QLocale::AnyTerritory).isNull());
    CHECK(QCountryFlag(QLocale::World).isNull());

    const QCountryFlag fr("fr");
    CHECK(!fr.isNull());
    CHECK(fr.isoCode() == QStringLiteral("FR"));
    CHECK(fr.isoCode3() == QStringLiteral("FRA"));
    CHECK(fr.name() == QStringLiteral("France"));
    CHECK(fr.territory() == QLocale::France);
    CHECK(fr == QCountryFlag("FRA"));
    CHECK(fr == QCountryFlag(QLocale::France));
    CHECK(fr != QCountryFlag("DE"));
    CHECK(QCountryFlag(QStringView(u"jpn")).isoCode() == QStringLiteral("JP"));

    // Territories that fly the flag of the country they belong to.
    const QCountryFlag gp("gp");
    CHECK(!gp.isNull());
    CHECK(gp.isoCode() == QStringLiteral("GP"));
    CHECK(gp.isoCode3() == QStringLiteral("GLP"));
    CHECK(gp.name() == QStringLiteral("Guadeloupe"));
    CHECK(gp.flagIsoCode() == QStringLiteral("FR"));
    CHECK(gp.variant().isEmpty());
    CHECK(gp == QCountryFlag("GLP"));
    CHECK(gp != QCountryFlag("FR"));
    CHECK(gp.proportions() == QSize(3, 2));
    CHECK(gp.toImage(40) == QCountryFlag("FR").toImage(40));
    CHECK(QCountryFlag("FR").flagIsoCode() == QStringLiteral("FR"));
    CHECK(QCountryFlag("RE").name() == QStringLiteral("R\u00e9union"));
    CHECK(QCountryFlag("SJ").flagIsoCode() == QStringLiteral("NO"));
    CHECK(QCountryFlag("BV").flagIsoCode() == QStringLiteral("NO"));
    CHECK(QCountryFlag("UM").flagIsoCode() == QStringLiteral("US"));
    CHECK(QCountryFlag("HM").flagIsoCode() == QStringLiteral("AU"));
    CHECK(QCountryFlag("BQ").flagIsoCode() == QStringLiteral("NL"));
    CHECK(QCountryFlag().flagIsoCode().isEmpty());
    CHECK(QCountryFlag("GP", u"aboriginal").isNull());
    CHECK(QCountryFlag::variants(u"CX").isEmpty());
    CHECK(QCountryFlag("AQ").isNull());
    CHECK(QCountryFlag("AF").isNull()); // which flag is Afghanistan's is disputed; see the guide
    CHECK(QCountryFlag("EH").isNull());
    CHECK(!QCountryFlag("OM").isNull());

    // Subdivisions, by ISO 3166-2 code.
    const QCountryFlag scotland("gb-sct");
    CHECK(!scotland.isNull());
    CHECK(scotland.isoCode() == QStringLiteral("GB-SCT"));
    CHECK(scotland.isoCode3().isEmpty());
    CHECK(scotland.flagIsoCode() == QStringLiteral("GB-SCT"));
    CHECK(scotland.name() == QStringLiteral("Scotland"));
    CHECK(scotland.territory() == QLocale::UnitedKingdom);
    CHECK(scotland.variant().isEmpty());
    CHECK(scotland.proportions() == QSize(5, 3));
    CHECK(scotland != QCountryFlag("GB"));
    CHECK(QCountryFlag("GB-ENG").name() == QStringLiteral("England"));
    CHECK(QCountryFlag("GB-WLS").name() == QStringLiteral("Wales"));
    CHECK(QCountryFlag("GB-NIR").isNull()); // no official flag of its own since 1972
    CHECK(QCountryFlag::subdivisions(u"GB") ==
          (QStringList{QStringLiteral("GB-ENG"), QStringLiteral("GB-SCT"), QStringLiteral("GB-WLS")}));
    CHECK(QCountryFlag::subdivisions(u"gbr").size() == 3);
    CHECK(QCountryFlag::subdivisions(u"FR").isEmpty());
    CHECK(!QCountryFlag::availableIsoCodes().contains(QStringLiteral("GB-ENG")));
    CHECK(sample("GB-ENG", 0.5, 0.5) != 0xffffffff); // the cross
    CHECK(sample("GB-ENG", 0.1, 0.1) == 0xffffffff);
    CHECK(sample("GB-SCT", 0.5, 0.5) == 0xffffffff);
    CHECK(sample("GB-SCT", 0.5, 0.1) != 0xffffffff);

    // Variants: other official flags of a country.
    const QCountryFlag aboriginal("AU", u"aboriginal");
    CHECK(!aboriginal.isNull());
    CHECK(aboriginal.isoCode() == QStringLiteral("AU"));
    CHECK(aboriginal.isoCode3() == QStringLiteral("AUS"));
    CHECK(aboriginal.variant() == QStringLiteral("aboriginal"));
    CHECK(aboriginal.name() == QStringLiteral("Australian Aboriginal Flag"));
    CHECK(aboriginal.territory() == QLocale::Australia);
    CHECK(aboriginal.proportions() == QSize(3, 2));
    CHECK(aboriginal != QCountryFlag("AU"));
    CHECK(aboriginal == QCountryFlag("aus", u"Aboriginal"));
    CHECK(QCountryFlag("AU").variant().isEmpty());
    CHECK(QCountryFlag().variant().isEmpty());
    CHECK(QCountryFlag("AU", u"nonesuch").isNull());
    CHECK(QCountryFlag("NZ", u"aboriginal").isNull());
    CHECK(QCountryFlag::variants(u"AU") == QStringList{QStringLiteral("aboriginal")});
    CHECK(QCountryFlag::variants(u"FR").isEmpty());
    CHECK(QCountryFlag::variants(u"XX").isEmpty());
    CHECK(!QCountryFlag::availableIsoCodes().contains(QStringLiteral("aboriginal")));

    const QStringList codes = QCountryFlag::availableIsoCodes();
    CHECK(codes.size() >= 246);
    QStringList sorted = codes;
    sorted.sort();
    CHECK(sorted == codes);
    for (const QString &code : codes) {
        const QCountryFlag flag(code);
        CHECK(!flag.isNull());
        CHECK(flag.isoCode() == code);
        if (!flag.isoCode3().isEmpty()) // EU is reserved in ISO 3166-1 alpha-2 only
            CHECK(QCountryFlag(flag.isoCode3()) == flag);
        CHECK(!flag.name().isEmpty());
        CHECK(!flag.proportions().isEmpty());
        CHECK(!flag.toImage(20).isNull());
    }
}

void testProportions() {
    CHECK(QCountryFlag("FR").proportions() == QSize(3, 2));
    CHECK(QCountryFlag("DK").proportions() == QSize(37, 28));
    CHECK(QCountryFlag("NO").proportions() == QSize(11, 8));
    CHECK(QCountryFlag("JP").proportions() == QSize(3, 2));
    CHECK(QCountryFlag("CH").proportions() == QSize(1, 1));
    CHECK(QCountryFlag("BE").proportions() == QSize(15, 13));
    CHECK(QCountryFlag("DE").imageSize(30) == QSize(50, 30));
    CHECK(QCountryFlag("DE").imageSize(0).isEmpty());
    CHECK(QCountryFlag().imageSize(30).isEmpty());
    CHECK(QCountryFlag().toImage(30).isNull());
    CHECK(QCountryFlag().toSvg().isEmpty());
}

void testColors() {
    // Tricolours.
    CHECK(sample("FR", 0.15, 0.5) == 0xff000091);
    CHECK(sample("FR", 0.5, 0.5) == 0xffffffff);
    CHECK(sample("FR", 0.85, 0.5) == 0xffe1000f);
    CHECK(sample("DE", 0.5, 0.15) == 0xff000000);
    CHECK(sample("DE", 0.5, 0.5) == 0xffdd0000);
    CHECK(sample("DE", 0.5, 0.85) == 0xffffce00);
    // Unequal stripes: Colombia's yellow takes half the height, Latvia's white a fifth.
    CHECK(sample("CO", 0.5, 0.45) == 0xfffcd116);
    CHECK(sample("CO", 0.5, 0.6) == 0xff003893);
    CHECK(sample("LV", 0.5, 0.35) == 0xff9e3039);
    CHECK(sample("LV", 0.5, 0.5) == 0xffffffff);
    CHECK(sample("TH", 0.5, 0.5) == 0xff2d2a4a);
    CHECK(sample("TH", 0.5, 0.25) == 0xffffffff);
    // Nordic crosses: the vertical arm sits towards the hoist.
    CHECK(sample("DK", 14.0 / 37, 0.1) == 0xffffffff);
    CHECK(sample("DK", 0.5, 0.1) == 0xffc8102e);
    CHECK(sample("SE", 6.0 / 16, 0.5) == 0xfffecc02);
    CHECK(sample("NO", 8.0 / 22, 0.5) == 0xff00205b);
    CHECK(sample("NO", 6.5 / 22, 0.1) == 0xffffffff);
    CHECK(sample("IS", 9.0 / 25, 0.1) == 0xffdc1e35);
    CHECK(sample("FI", 0.8, 0.5) == 0xff002f6c);
    // Triangle, square cross and disc.
    CHECK(sample("CZ", 0.1, 0.5) == 0xff11457e);
    CHECK(sample("CZ", 0.8, 0.25) == 0xffffffff);
    CHECK(sample("CZ", 0.8, 0.75) == 0xffd7141a);
    CHECK(sample("CH", 0.5, 0.5) == 0xffffffff);
    CHECK(sample("CH", 0.5, 0.1) == 0xffda291c);
    CHECK(sample("CH", 0.25, 0.25) == 0xffda291c);
    CHECK(sample("JP", 0.5, 0.5) == 0xffbc002d);
    CHECK(sample("JP", 0.1, 0.1) == 0xffffffff);
    // Bands at the hoist over stripes, and fimbriated stripes.
    CHECK(sample("AE", 0.1, 0.9) == 0xffff0000);
    CHECK(sample("AE", 0.6, 0.9) == 0xff000000);
    CHECK(sample("BJ", 0.3, 0.75) == 0xff008751);
    CHECK(sample("BJ", 0.5, 0.75) == 0xffe8112d);
    CHECK(sample("MG", 0.2, 0.25) == 0xffffffff);
    CHECK(sample("MG", 0.5, 0.25) == 0xfffc3d32);
    CHECK(sample("PS", 0.05, 0.5) == 0xffce1126);
    CHECK(sample("PS", 0.5, 0.5) == 0xffffffff);
    CHECK(sample("BW", 0.5, 0.5) == 0xff000000);
    CHECK(sample("BW", 0.5, 0.39) == 0xffffffff);
    CHECK(sample("GM", 0.5, 0.5) == 0xff0c1c8c);
    CHECK(sample("FO", 8.0 / 22, 0.1) == 0xffef303e);
    CHECK(sample("FO", 6.5 / 22, 0.1) == 0xff0065bd);
    CHECK(sample("AX", 9.5 / 26, 0.1) == 0xffda0e15);
    CHECK(sample("AX", 8.5 / 26, 0.1) == 0xffffd300);
    CHECK(sample("MU", 0.5, 0.6) == 0xffffd500);
    CHECK(sample("MC", 0.5, 0.75) == 0xffffffff);
    CHECK(QCountryFlag("AX").name() == QStringLiteral("\u00c5land Islands"));
    // Stars and crescents.
    CHECK(sample("VN", 0.5, 0.5) == 0xffffff00);
    CHECK(sample("VN", 0.5, 0.1) == 0xffda251d);
    CHECK(sample("CN", 5.0 / 30, 5.0 / 20) == 0xffffff00);
    CHECK(sample("CN", 10.0 / 30, 2.0 / 20) == 0xffffff00);
    CHECK(sample("CN", 0.6, 0.6) == 0xffee1c25);
    CHECK(sample("CL", 5.0 / 30, 5.0 / 20) == 0xffffffff);
    CHECK(sample("CL", 1.0 / 30, 1.0 / 20) == 0xff0039a6);
    CHECK(sample("CU", 0.144, 0.5) == 0xffffffff);
    CHECK(sample("CU", 0.05, 0.1) == 0xffcc0d0d);
    CHECK(sample("CU", 0.9, 0.1) == 0xff002590);
    CHECK(sample("GH", 0.5, 0.5) == 0xff000000);
    CHECK(sample("GH", 0.1, 0.5) == 0xfffcd20f);
    CHECK(sample("US", 0.9, 0.03) == 0xffb22234);
    CHECK(sample("US", 6.3 / 190, 5.4 / 100) == 0xffffffff);
    CHECK(sample("US", 9.45 / 190, 5.4 / 100) == 0xff3c3b6e);
    CHECK(sample("US", 0.9, 0.96) == 0xffb22234);
    // Turkey: white crescent left of centre, red inside it, white star beyond.
    CHECK(sample("TR", 22.0 / 120, 0.5) == 0xffffffff);
    CHECK(sample("TR", 45.0 / 120, 0.5) == 0xffe30a17);
    CHECK(sample("TR", 65.67 / 120, 0.5) == 0xffffffff);
    CHECK(sample("TR", 0.9, 0.5) == 0xffe30a17);
    // Tunisia: red star and crescent in a white disc.
    CHECK(sample("TN", 16.0 / 30, 0.5) == 0xffe70013);
    CHECK(sample("TN", 11.6 / 30, 0.5) == 0xffe70013);
    CHECK(sample("TN", 10.5 / 30, 0.5) == 0xffffffff);
    CHECK(sample("PA", 7.5 / 30, 5.0 / 20) == 0xff072357);
    CHECK(sample("PA", 22.5 / 30, 15.0 / 20) == 0xffda121a);
    CHECK(sample("PA", 0.75, 0.25) == 0xffda121a);
    CHECK(sample("GW", 1.0 / 6, 0.5) == 0xff000000);
    // The Union Flag: the red saltire lies on the anticlockwise side of each diagonal, so in the
    // upper hoist the broad white is above it.
    CHECK(sample("GB", 0.5, 0.5) == 0xffc8102e);
    CHECK(sample("GB", 9.55 / 60, 5.89 / 30) == 0xffc8102e);
    CHECK(sample("GB", 10.89 / 60, 3.21 / 30) == 0xffffffff);
    CHECK(sample("GB", 15.0 / 60, 2.0 / 30) == 0xff012169);
    CHECK(sample("GB", 29.0 / 60, 0.05) == 0xffc8102e);
    CHECK(sample("GB", 26.0 / 60, 0.05) == 0xffffffff);
    // In a canton, clipped to it.
    CHECK(sample("AU", 0.25, 0.25) == 0xffc8102e);
    CHECK(sample("AU", 0.25, 0.75) == 0xffffffff);
    CHECK(sample("AU", 0.55, 0.05) == 0xff012169);
    CHECK(sample("AU", 0.9, 0.9) == 0xff012169);
    CHECK(sample("AU", 0.75, 100.0 / 120) == 0xffffffff);
    CHECK(sample("NZ", 0.75, 96.0 / 120) == 0xffc8102e);
    CHECK(sample("NZ", 0.75, 87.5 / 120, 1200) == 0xffffffff);
    CHECK(sample("NZ", 0.75, 0.6) == 0xff012169);
    // The European Union: twelve upright stars on a circle H/3 in radius.
    CHECK(QCountryFlag("EU").name() == QStringLiteral("European Union"));
    CHECK(QCountryFlag("EU").isoCode3().isEmpty());
    CHECK(sample("EU", 0.5, 1.0 / 6, 1200) == 0xffffcc00);
    CHECK(sample("EU", 0.5 + 2.0 / 9, 0.5, 1200) == 0xffffcc00);
    CHECK(sample("EU", 0.5, 0.5) == 0xff003399);
    // Flags drawn from the public-domain SVG files of third_party/flag-emblems: the fields, and
    // something other than the field where the emblem is.
    CHECK(sample("MX", 0.1, 0.5) == 0xff006847);
    CHECK(sample("MX", 0.9, 0.5) == 0xffce1126);
    CHECK(sample("MX", 0.5, 0.1) == 0xffffffff);
    CHECK(sample("MX", 0.5, 0.45) != 0xffffffff);
    CHECK(sample("CA", 0.1, 0.5) == 0xffff0000);
    CHECK(sample("CA", 0.3, 0.1) == 0xffffffff);
    CHECK(sample("CA", 0.5, 0.45) == 0xffff0000);
    CHECK(sample("IN", 0.5, 0.5) != 0xffffffff);
    CHECK(sample("IN", 0.2, 0.5) == 0xffffffff);
    CHECK(sample("AR", 0.2, 0.5) == 0xffffffff);
    CHECK(sample("AR", 0.5, 0.5) != 0xffffffff);
    CHECK(sample("ES", 0.8, 0.5) == sample("ES", 0.8, 0.4));
    CHECK(sample("ES", 0.8, 0.5) != sample("ES", 0.8, 0.1));
    CHECK(sample("ES", 1.0 / 3, 0.5) != sample("ES", 0.8, 0.5));
    CHECK(sample("PT", 0.2, 0.5) != sample("PT", 0.8, 0.5));
    CHECK(sample("PT", 0.4, 0.5) != sample("PT", 0.8, 0.5));
    CHECK(emblemShare("HR", QRectF(0.45, 0.25, 0.1, 0.5)) > 0.3);
    CHECK(sample("SK", 0.8, 0.5) != sample("SK", 255.0 / 900, 0.5));
    CHECK(sample("SI", 0.8, 0.5) != sample("SI", 0.25, 0.3));
    CHECK(emblemShare("EG", QRectF(0.45, 0.38, 0.1, 0.24)) > 0.2);
    // Every file in third_party/flag-emblems is the flag of exactly one country, which returns it
    // from toSvg() as published, with only its root element's size changed.
    const auto body = [](const QByteArray &svg) { return svg.mid(svg.indexOf('>', svg.indexOf("<svg"))); };
    QHash<QByteArray, QString> drawnBy;
    QStringList everyCode = QCountryFlag::availableIsoCodes();
    everyCode += QCountryFlag::subdivisions(u"GB");
    for (const QString &code : std::as_const(everyCode)) {
        const QCountryFlag flag(code);
        if (flag.flagIsoCode() != code)
            continue;
        const QByteArray svg = flag.toSvg(100);
        if (!svg.contains("preserveAspectRatio=\"none\""))
            continue; // constructed from shapes; only a file from third_party is resized this way
        CHECK(svg.contains(" width=\"" + QByteArray::number(flag.imageSize(100).width()) + "\" height=\"100\""));
        CHECK(svg.contains("viewBox="));
        drawnBy.insert(body(svg), code);
    }
    const QDir emblems(QStringLiteral(NT_SOURCE_DIR "/third_party/flag-emblems/svg"));
    const QStringList files = emblems.entryList({QStringLiteral("*.svg")}, QDir::Files);
    CHECK(files.size() >= 173);
    CHECK(drawnBy.size() == files.size());
    for (const QString &name : files) {
        QFile file(emblems.filePath(name));
        CHECK(file.open(QIODevice::ReadOnly));
        const bool drawn = drawnBy.contains(body(file.readAll()));
        if (!drawn)
            std::printf("  %s is not drawn unchanged by any flag\n", qPrintable(name));
        CHECK(drawn);
    }

    // The Australian Aboriginal Flag: black over red, a yellow disc half the height across.
    const auto aboriginalAt = [](double fx, double fy) {
        const QImage image = QCountryFlag("AU", u"aboriginal").toImage(200);
        return image.pixel(int(fx * image.width()), int(fy * image.height())) | 0xff000000;
    };
    CHECK(aboriginalAt(0.1, 0.1) == 0xff000000);
    CHECK(aboriginalAt(0.1, 0.9) == 0xffcc0000);
    CHECK(aboriginalAt(0.5, 0.5) == 0xffffff00);
    CHECK(aboriginalAt(0.5, 0.27) == 0xffffff00);
    CHECK(aboriginalAt(0.5, 0.22) == 0xff000000);
    CHECK(aboriginalAt(0.68, 0.5) == 0xffcc0000);
}

void testPaint() {
    // paint() stretches to the target and leaves the rest alone.
    QImage image(100, 50, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::green);
    QPainter painter(&image);
    QCountryFlag("IT").paint(&painter, QRectF(50, 0, 50, 50));
    painter.end();
    CHECK(image.pixel(25, 25) == QColor(Qt::green).rgb());
    CHECK(image.pixel(55, 25) == 0xff009246);
    CHECK(image.pixel(95, 25) == 0xffce2b37);

    const QByteArray svg = QCountryFlag("JP").toSvg(100);
    CHECK(svg.contains("width=\"150\" height=\"100\" viewBox=\"0 0 30 20\""));
    CHECK(svg.contains("<circle cx=\"15\" cy=\"10\" r=\"6\" fill=\"#bc002d\"/>"));
    CHECK(QCountryFlag("CZ").toSvg().contains(
        "<polygon points=\"0,0 1.5,1 0,2\" fill-rule=\"evenodd\" fill=\"#11457e\"/>"));
}

// Flags a program supplies: drawn from its SVG, found like any other, never replacing a built-in one.
void testRegisteredFlags() {
    const QByteArray stripes = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"300\" height=\"200\">"
                               "<rect width=\"300\" height=\"100\" fill=\"#00ff00\"/>"
                               "<rect y=\"100\" width=\"300\" height=\"100\" fill=\"#0000ff\"/></svg>";
    CHECK(QCountryFlag("AU", u"test-pattern").isNull());
    CHECK(QCountryFlag::registerFlag(u"au", u"test-pattern", stripes, QStringLiteral("Test Pattern")));
    const QCountryFlag pattern("AU", u"test-pattern");
    CHECK(!pattern.isNull());
    CHECK(pattern == QCountryFlag("AUS", u"test-pattern"));
    CHECK(pattern.isoCode() == QStringLiteral("AU"));
    CHECK(pattern.isoCode3() == QStringLiteral("AUS"));
    CHECK(pattern.variant() == QStringLiteral("test-pattern"));
    CHECK(pattern.name() == QStringLiteral("Test Pattern"));
    CHECK(pattern.territory() == QLocale::Australia);
    CHECK(pattern.proportions() == QSize(3, 2));
    CHECK(QCountryFlag::variants(u"AU").contains(QStringLiteral("test-pattern")));
    CHECK(QCountryFlag::variants(u"AU").contains(QStringLiteral("aboriginal")));
    const QImage image = pattern.toImage(60);
    CHECK(image.size() == QSize(90, 60));
    CHECK((image.pixel(45, 10) | 0xff000000) == 0xff00ff00);
    CHECK((image.pixel(45, 50) | 0xff000000) == 0xff0000ff);
    const QByteArray svg = pattern.toSvg(60);
    CHECK(svg.contains("width=\"90\" height=\"60\" viewBox=\"0 0 300 200\""));

    // Registering again replaces the artwork, also for flags that already refer to it.
    const QByteArray red = "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 20 10\">"
                           "<rect width=\"20\" height=\"10\" fill=\"#ff0000\"/></svg>";
    CHECK(QCountryFlag::registerFlag(u"AU", u"test-pattern", red));
    CHECK(pattern.proportions() == QSize(2, 1));
    CHECK((pattern.toImage(20).pixel(5, 5) | 0xff000000) == 0xffff0000);
    CHECK(pattern.name() == QStringLiteral("Australia")); // no name given this time
    CHECK(QCountryFlag::variants(u"AU").count(QStringLiteral("test-pattern")) == 1);

    // A code Nt Flags lacks: a user-assigned one, and a subdivision.
    CHECK(QCountryFlag("XA").isNull());
    CHECK(QCountryFlag::registerFlag(u"XA", {}, red, QStringLiteral("Example")));
    CHECK(QCountryFlag("xa").name() == QStringLiteral("Example"));
    CHECK(QCountryFlag("XA").isoCode3().isEmpty());
    CHECK(QCountryFlag("XA").territory() == QLocale::AnyTerritory);
    CHECK(QCountryFlag::availableIsoCodes().contains(QStringLiteral("XA")));
    CHECK(QCountryFlag::registerFlag(u"GB-ZZZ", {}, red, QStringLiteral("Example Shire")));
    CHECK(QCountryFlag::subdivisions(u"GB").contains(QStringLiteral("GB-ZZZ")));
    CHECK(QCountryFlag("GB-ZZZ").territory() == QLocale::UnitedKingdom);

    // Rejected: built-in flags, bad codes and variants, documents that are not SVG.
    CHECK(!QCountryFlag::registerFlag(u"FR", {}, red));
    CHECK(!QCountryFlag::registerFlag(u"GP", {}, red));
    CHECK(!QCountryFlag::registerFlag(u"AU", u"aboriginal", red));
    CHECK(!QCountryFlag::registerFlag(u"GB-SCT", {}, red));
    CHECK(!QCountryFlag::registerFlag(u"A", {}, red));
    CHECK(!QCountryFlag::registerFlag(u"A1", {}, red));
    CHECK(!QCountryFlag::registerFlag(u"XAB", {}, red));
    CHECK(!QCountryFlag::registerFlag(u"XA-", {}, red));
    CHECK(!QCountryFlag::registerFlag(u"XA", u"Upper Case", red));
    CHECK(!QCountryFlag::registerFlag(u"XB", {}, QByteArray("not svg")));
    CHECK(!QCountryFlag::registerFlag(u"XB", {}, QByteArray()));
    CHECK(QCountryFlag("FR").toImage(20).pixel(1, 10) != 0xffff0000);
    CHECK(QCountryFlag("XB").isNull());

    // Registration from several threads at once.
    std::vector<QThread *> threads;
    for (int t = 0; t < 4; ++t) {
        threads.push_back(QThread::create([t, &red] {
            for (int i = 0; i < 20; ++i)
                QCountryFlag::registerFlag(u"XC", QStringLiteral("t%1-%2").arg(t).arg(i % 5), red);
        }));
        threads.back()->start();
    }
    for (QThread *thread : threads) {
        thread->wait();
        delete thread;
    }
    int found = 0;
    for (int t = 0; t < 4; ++t) {
        for (int i = 0; i < 5; ++i)
            found += !QCountryFlag("XC", QStringLiteral("t%1-%2").arg(t).arg(i)).isNull();
    }
    CHECK(found == 20);
}

// The images of the Nt Flags guide are this test's output; NT_UPDATE_DOC_IMAGES=1 rewrites them.
void testDocumentationImages() {
    const bool update = qEnvironmentVariableIsSet("NT_UPDATE_DOC_IMAGES");
    std::vector<QCountryFlag> flags;
    for (const QString &code : QCountryFlag::availableIsoCodes()) {
        if (QCountryFlag(code).flagIsoCode() != code)
            continue; // a territory with the flag of its country, which has the image
        flags.emplace_back(code);
        for (const QString &variant : QCountryFlag::variants(code))
            flags.emplace_back(code, variant);
        for (const QString &subdivision : QCountryFlag::subdivisions(code))
            flags.emplace_back(subdivision);
    }
    for (const QCountryFlag &flag : flags) {
        const QByteArray svg = flag.toSvg(40);
        // Well-formed XML, which browsers insist on (Nt SVG is more forgiving).
        QXmlStreamReader xml(svg);
        while (!xml.atEnd())
            xml.readNext();
        if (xml.hasError())
            std::printf("  %s: %s\n", qPrintable(flag.isoCode()), qPrintable(xml.errorString()));
        CHECK(!xml.hasError());
        QString name = flag.isoCode().toLower();
        if (!flag.variant().isEmpty())
            name += QLatin1Char('-') + flag.variant();
        QFile file(QStringLiteral(NT_SOURCE_DIR "/doc/images/flags/%1.svg").arg(name));
        if (update) {
            CHECK(file.open(QIODevice::WriteOnly));
            file.write(svg);
            continue;
        }
        CHECK(file.open(QIODevice::ReadOnly));
        const bool current = file.readAll() == svg;
        if (!current)
            std::printf("  doc/images/flags/%s.svg is out of date; run with NT_UPDATE_DOC_IMAGES=1\n",
                        qPrintable(name));
        CHECK(current);
    }
}

} // namespace

int main() {
    testLookup();
    testProportions();
    testColors();
    testPaint();
    testDocumentationImages();
    testRegisteredFlags();
    if (g_failures == 0)
        std::printf("All flags tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
