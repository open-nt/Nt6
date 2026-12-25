// MIT License - see LICENSE
//
// Tests for the Fluent style ("windows11"): its tokens (colors and their contrast, the palette, sizes) and the
// controls it draws, on the offscreen platform. The pictures are of controls without text, so that they do not
// depend on fonts.
#include <QtCore/QtCore>
#include <QtGui/QtGui>
#include <QtTest/QtTest>
#include <QtWidgets/QtWidgets>

#include "platforms/offscreen/qoffscreenintegration_p.h"
#include "qfluentstyle_p.h"
#include "qitemviewstyle_p.h"
#include "qwindow_p.h"

#include <cstdio>
#include <cstdlib>
#include <utility>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

using namespace QtPrivate;

// How many times longer the waits for a motion to end are: a sanitizer slows everything down several times over.
#if defined(__SANITIZE_ADDRESS__)
static constexpr int timeScale = 3;
#else
static constexpr int timeScale = 1;
#endif

static void wait(int milliseconds) {
    QElapsedTimer clock;
    clock.start();
    while (clock.elapsed() < milliseconds)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
}

static void settle() {
    for (int i = 0; i < 8; ++i)
        QCoreApplication::processEvents();
}

// Whether two colors are the same to within what rounding the translucent ones over a surface can change.
static bool near(const QColor &a, const QColor &b, int tolerance = 3) {
    return std::abs(a.red() - b.red()) <= tolerance && std::abs(a.green() - b.green()) <= tolerance &&
           std::abs(a.blue() - b.blue()) <= tolerance;
}

// Accents that Windows offers, from its palette of choices (blue, orange, red, pink, purple, teal, green, grey) and
// the extremes that a user can still pick with a custom color.
static const QRgb accents[] = {0x0078D4, 0xF7630C, 0xE81123, 0xE3008C, 0x881798, 0x00B7C3,
                               0x10893E, 0x767676, 0xFFB900, 0x000000, 0xFFFFFF};

static void testContrast() {
    CHECK(std::abs(fluentContrast(Qt::black, Qt::white) - 21) < 0.01);
    CHECK(std::abs(fluentContrast(Qt::white, Qt::white) - 1) < 0.01);
    CHECK(fluentOver(QColor(0, 0, 0, 0), QColor(10, 20, 30)) == QColor(10, 20, 30));
    CHECK(fluentOver(QColor(0, 0, 0, 255), QColor(10, 20, 30)) == QColor(0, 0, 0));
    CHECK(fluentOver(QColor(255, 255, 255, 51), QColor(0, 0, 0)) == QColor(51, 51, 51));
}

// Text on the accent, the accent as text, and the text, for every accent in both themes.
static void testAccents() {
    for (const QRgb rgb : accents) {
        for (const bool dark : {false, true}) {
            const int before = g_failures;
            const FluentColors c = fluentColors(dark, QColor::fromRgb(0xFF000000U | rgb));
            const QColor surface = fluentOver(c.card, c.window);
            CHECK(fluentContrast(c.onAccent, c.accent) >= 4.5);
            CHECK(fluentContrast(c.accentText, surface) >= 4.5);
            CHECK(fluentContrast(fluentOver(c.text, surface), surface) >= 4.5);
            CHECK(fluentContrast(fluentOver(c.secondaryText, surface), surface) >= 4.5);
            CHECK(fluentContrast(fluentOver(c.critical, surface), surface) >= 3.0);
            if (g_failures != before)
                std::printf("  (accent %06x, %s)\n", static_cast<unsigned>(rgb), dark ? "dark" : "light");
        }
    }
}

static void testColors() {
    const FluentColors light = fluentColors(false, QColor());
    const FluentColors dark = fluentColors(true, QColor());
    // Without an accent, that of a new installation: its darker shade fills in the light theme, a lighter one in the
    // dark theme.
    CHECK(near(light.accent, QColor(0x00, 0x5F, 0xB8), 16));
    CHECK(near(dark.accent, QColor(0x4C, 0xC2, 0xFF), 24));
    CHECK(light.accent.lightness() < QColor(0x00, 0x78, 0xD4).lightness());
    CHECK(dark.accent.lightness() > QColor(0x00, 0x78, 0xD4).lightness());
    CHECK(light.window == QColor(0xF3, 0xF3, 0xF3));
    CHECK(dark.window == QColor(0x20, 0x20, 0x20));
    CHECK(light.onAccent == QColor(255, 255, 255));
    CHECK(dark.onAccent == QColor(0, 0, 0));
    // The pointer and a press fade the accent: 90% and 80%.
    CHECK(std::abs(light.accentHover.alphaF() - 0.9) < 0.01);
    CHECK(std::abs(light.accentPressed.alphaF() - 0.8) < 0.01);
    CHECK(light.accentHover.rgb() == light.accent.rgb());
    // The accent that the user chose gives its hue.
    const FluentColors red = fluentColors(false, QColor(0xE8, 0x11, 0x23));
    CHECK(red.accent.red() > red.accent.blue() + 60);
}

static void testPalette() {
    const FluentColors c = fluentColors(false, QColor());
    const QPalette palette = fluentPalette(c);
    CHECK(palette.color(QPalette::Highlight) == c.accent);
    CHECK(palette.color(QPalette::HighlightedText) == c.onAccent);
    CHECK(palette.color(QPalette::Window) == c.window);
    CHECK(palette.color(QPalette::Base) == QColor(255, 255, 255));
    CHECK(palette.color(QPalette::Disabled, QPalette::Text) != palette.color(QPalette::Active, QPalette::Text));
    const QPalette night = fluentPalette(fluentColors(true, QColor()));
    CHECK(night.color(QPalette::Window).lightness() < 60);
    CHECK(night.color(QPalette::WindowText).lightness() > 200);
}

static void testFactory() {
    CHECK(QStyleFactory::keys().contains("windows11"));
    QStyle *style = QStyleFactory::create("windows11");
    CHECK(style && style->name() == "windows11");
    delete style;
    // The same style under another name, in any case.
    style = QStyleFactory::create("Fluent");
    CHECK(style && style->name() == "windows11");
    delete style;
    style = QStyleFactory::create("WINDOWS11");
    CHECK(style != nullptr);
    delete style;
}

static void testSizes() {
    const FluentMetrics m = fluentMetrics();
    CHECK(m.controlHeight == 32);
    CHECK(m.controlRadius == 4 && m.overlayRadius == 8);
    QPushButton button("OK");
    QCheckBox box("Check");
    QRadioButton radio("Radio");
    QLineEdit field;
    QComboBox combo;
    combo.addItem("One");
    QSpinBox spin;
    CHECK(button.sizeHint().height() == 32);
    CHECK(field.sizeHint().height() == 32);
    CHECK(combo.sizeHint().height() == 32);
    CHECK(spin.sizeHint().height() == 32);
    CHECK(button.sizeHint().width() >= 2 * 11 + button.fontMetrics().horizontalAdvance("OK"));
    QStyle *style = QApplication::style();
    CHECK(style->pixelMetric(QStyle::PM_IndicatorWidth) == 20);
    CHECK(style->pixelMetric(QStyle::PM_ExclusiveIndicatorHeight) == 20);
    CHECK(style->pixelMetric(QStyle::PM_ScrollBarExtent) == 12);
    CHECK(style->pixelMetric(QStyle::PM_SliderLength) == 20);
    CHECK(style->styleHint(QStyle::SH_DialogButtonLayout) == QDialogButtonBox::WinLayout);
    QCheckBox toggle;
    toggle.setProperty("materialSwitch", true);
    CHECK(toggle.sizeHint().width() >= 40 && toggle.sizeHint().height() >= 20);
}

static void testDrawing() {
    const FluentColors c = fluentColors(false, QColor());
    QWidget window;
    window.resize(300, 300);
    auto *accent = new QPushButton(&window);
    accent->setDefault(true);
    accent->setGeometry(10, 10, 100, 32);
    auto *plain = new QPushButton(&window);
    plain->setAutoDefault(false);
    plain->setGeometry(120, 10, 100, 32);
    auto *check = new QCheckBox(&window);
    check->setChecked(true);
    check->setGeometry(10, 60, 20, 20);
    auto *empty = new QCheckBox(&window);
    empty->setGeometry(40, 60, 20, 20);
    auto *toggle = new QCheckBox(&window);
    toggle->setProperty("materialSwitch", true);
    toggle->setChecked(true);
    toggle->setGeometry(70, 60, 40, 20);
    auto *line = new QLineEdit(&window);
    line->setGeometry(10, 100, 150, 32);
    auto *wrong = new QLineEdit(&window);
    wrong->setProperty("materialError", true);
    wrong->setGeometry(10, 140, 150, 32);
    auto *bar = new QProgressBar(&window);
    bar->setTextVisible(false);
    bar->setValue(50);
    bar->setGeometry(10, 190, 200, 12);
    window.show();
    line->setFocus();
    settle();
    const QImage picture = window.grab().toImage();
    // An accent button, a plain one, and the round corner of both.
    CHECK(near(picture.pixelColor(20, 26), c.accent));
    CHECK(near(picture.pixelColor(130, 26), fluentOver(c.control, c.window)));
    CHECK(near(picture.pixelColor(10, 10), c.window));
    // A checked box in the accent, above its mark; an empty one has the window's color inside and a stroke around.
    CHECK(near(picture.pixelColor(12, 62), c.accent));
    CHECK(!near(picture.pixelColor(40, 70), c.accent));
    // A switch that is on: the track in the accent, the knob in white at the far end.
    CHECK(near(picture.pixelColor(75, 70), c.accent));
    CHECK(near(picture.pixelColor(100, 70), c.onAccent));
    // A field has its own fill, and a thicker line of the accent at its bottom while it has the focus.
    CHECK(near(picture.pixelColor(90, 116), fluentOver(c.fieldFocus, c.window)));
    CHECK(near(picture.pixelColor(90, 131), c.accent));
    CHECK(!near(picture.pixelColor(90, 116), c.accent));
    // One in error has the line in the critical color.
    CHECK(near(picture.pixelColor(90, 171), c.critical));
    // A progress bar: the part that is done in the accent, the rest on the strong stroke, over the window.
    CHECK(near(picture.pixelColor(50, 196), c.accent));
    CHECK(near(picture.pixelColor(180, 196), fluentOver(c.strongStroke, c.window)));
}

// The controls follow the pointer and a press, and a disabled one fades.
static void testStates() {
    const FluentColors c = fluentColors(false, QColor());
    QWidget window;
    window.resize(260, 60);
    auto *accent = new QPushButton(&window);
    accent->setDefault(true);
    accent->setGeometry(10, 10, 100, 32);
    auto *off = new QPushButton(&window);
    off->setDefault(true);
    off->setEnabled(false);
    off->setGeometry(130, 10, 100, 32);
    window.show();
    settle();
    CHECK(near(window.grab().toImage().pixelColor(20, 26), c.accent));
    // Disabled: the accent fill of a disabled control, not the accent.
    CHECK(!near(window.grab().toImage().pixelColor(140, 26), c.accent));
    CHECK(near(window.grab().toImage().pixelColor(140, 26), fluentOver(c.accentDisabled, c.window)));
    // Pressed: the accent at 80% over the window.
    QTest::mousePress(accent, Qt::LeftButton);
    settle();
    CHECK(near(window.grab().toImage().pixelColor(20, 26), fluentOver(c.accentPressed, c.window)));
    QTest::mouseRelease(accent, Qt::LeftButton);
}

// A selected row of a list: a subtle fill with the pill of the accent at its start; in a table the fill alone; a list
// that is marked as a navigation pane has rows of 40.
static void testSelections() {
    const FluentColors c = fluentColors(false, QColor());
    QListWidget list;
    list.addItems({"One", "Two", "Three"});
    list.resize(200, 160);
    list.show();
    list.setCurrentRow(1);
    list.setFocus();
    settle();
    const QRect row = list.visualItemRect(list.item(1));
    const QPoint origin = list.viewport()->pos();
    QImage picture = list.grab().toImage();
    const QColor base = QApplication::palette().color(QPalette::Base);
    CHECK(near(picture.pixelColor(origin.x() + 5, origin.y() + row.center().y()), c.accent)); // the pill
    CHECK(near(picture.pixelColor(origin.x() + row.right() - 8, origin.y() + row.center().y()),
               fluentOver(c.subtleHover, base)));
    // The row above is not selected.
    const QRect above = list.visualItemRect(list.item(0));
    CHECK(near(picture.pixelColor(origin.x() + above.right() - 8, origin.y() + above.center().y()), base));
    CHECK(!near(picture.pixelColor(origin.x() + 5, origin.y() + above.center().y()), c.accent));
    // The list has the focus, but nobody has used the keyboard: no outline around the current row, as there was in the
    // highlight color. After a key it has the mark of focus that the style draws.
    CHECK(near(picture.pixelColor(origin.x() + row.left(), origin.y() + row.center().y()), base));
    QTest::keyClick(&list, Qt::Key_Down);
    QTest::keyClick(&list, Qt::Key_Up);
    settle();
    picture = list.grab().toImage();
    CHECK(!near(picture.pixelColor(origin.x() + row.left() + 2, origin.y() + row.center().y()), base));

    QListWidget pane;
    pane.setProperty("materialList", "navigationDrawer");
    pane.addItems({"Overview", "Network"});
    pane.resize(200, 160);
    pane.show();
    pane.setCurrentRow(0);
    settle();
    CHECK(pane.visualItemRect(pane.item(0)).height() == 40);
    picture = pane.grab().toImage();
    const QRect first = pane.visualItemRect(pane.item(0));
    CHECK(near(picture.pixelColor(pane.viewport()->x() + 5, pane.viewport()->y() + first.center().y()), c.accent));
    // The pane has the color of the window behind its rows.
    CHECK(near(picture.pixelColor(pane.viewport()->x() + 100, pane.viewport()->y() + pane.viewport()->height() - 4),
               c.window));

    QTableWidget table(3, 3);
    for (int r = 0; r < 3; ++r)
        for (int col = 0; col < 3; ++col)
            table.setItem(r, col, new QTableWidgetItem(QString::number(r * 3 + col)));
    table.resize(300, 160);
    table.show();
    table.setCurrentCell(1, 1);
    settle();
    const QRect cell = table.visualItemRect(table.item(1, 1));
    picture = table.grab().toImage();
    const QPoint inside = table.viewport()->pos() + QPoint(cell.right() - 6, cell.center().y());
    CHECK(near(picture.pixelColor(inside), fluentOver(c.subtleHover, base)));
    CHECK(!near(picture.pixelColor(table.viewport()->pos() + QPoint(cell.left() + 2, cell.center().y())), c.accent));
}

// The four themes of the tests: the classic black and white ones of Windows, and two made up (yellow on black, white on
// navy), which are the kind of choice that a user of high contrast makes.
static QHighContrastColors theme(QRgb window, QRgb text, QRgb gray, QRgb hot, QRgb highlight, QRgb highlightedText,
                                 QRgb face, QRgb buttonText) {
    const auto color = [](QRgb rgb) { return QColor::fromRgb(0xFF000000U | rgb); };
    QHighContrastColors t;
    t.window = color(window);
    t.text = color(text);
    t.disabledText = color(gray);
    t.hotlight = color(hot);
    t.highlight = color(highlight);
    t.highlightedText = color(highlightedText);
    t.buttonFace = color(face);
    t.buttonText = color(buttonText);
    return t;
}

static const QHighContrastColors highContrastThemes[] = {
    theme(0x000000, 0xFFFFFF, 0x3FF23F, 0xFFFF00, 0x1AEBFF, 0x000000, 0x000000, 0xFFFFFF), // black
    theme(0xFFFFFF, 0x000000, 0x600000, 0x00009F, 0x37006E, 0xFFFFFF, 0xFFFFFF, 0x000000), // white
    theme(0x000000, 0xFFFF00, 0x00FF00, 0x00FFFF, 0xFFFF00, 0x000000, 0x000000, 0xFFFF00), // yellow on black
    theme(0x000080, 0xFFFFFF, 0xC0C0C0, 0xFFFF00, 0xFFFFFF, 0x000080, 0x000080, 0xFFFFFF), // white on navy
};

// No color of a high contrast theme is translucent (but the fill that is not drawn), and every pair of a color and what
// it is drawn on has 7 to 1, and 3 to 1 for what is disabled.
static void testHighContrastTokens() {
    for (const QHighContrastColors &t : highContrastThemes) {
        const int before = g_failures;
        CHECK(t.isValid());
        const FluentColors c = fluentHighContrastColors(t);
        CHECK(c.highContrast && c.borderWidth == 2);
        for (const QColor &color : {c.window,
                                    c.card,
                                    c.popover,
                                    c.text,
                                    c.secondaryText,
                                    c.tertiaryText,
                                    c.disabledText,
                                    c.control,
                                    c.controlHover,
                                    c.controlPressed,
                                    c.controlDisabled,
                                    c.controlStroke,
                                    c.controlStrokeBottom,
                                    c.strongStroke,
                                    c.field,
                                    c.fieldHover,
                                    c.fieldFocus,
                                    c.subtleHover,
                                    c.subtlePressed,
                                    c.divider,
                                    c.accent,
                                    c.accentHover,
                                    c.accentPressed,
                                    c.accentDisabled,
                                    c.onAccent,
                                    c.onAccentDisabled,
                                    c.accentText,
                                    c.focusOuter,
                                    c.focusInner,
                                    c.critical,
                                    c.onHover,
                                    c.border})
            CHECK(color.alpha() == 255);
        CHECK(c.subtle.alpha() == 0);
        CHECK(fluentContrast(c.text, c.window) >= 7);
        CHECK(fluentContrast(c.text, c.card) >= 7);
        CHECK(fluentContrast(c.text, c.control) >= 7);
        CHECK(fluentContrast(c.border, c.window) >= 7);
        CHECK(fluentContrast(c.onHover, c.controlHover) >= 7);
        CHECK(fluentContrast(c.onHover, c.subtleHover) >= 7);
        CHECK(fluentContrast(c.onAccent, c.accent) >= 7);
        CHECK(fluentContrast(c.onAccent, c.accentHover) >= 7);
        CHECK(fluentContrast(c.accentText, c.window) >= 7);
        CHECK(fluentContrast(c.focusOuter, c.window) >= 7);
        CHECK(fluentContrast(c.disabledText, c.window) >= 3);
        CHECK(fluentContrast(c.onAccentDisabled, c.accentDisabled) >= 3);
        // The palette is the theme's.
        const QPalette palette = fluentPalette(c);
        CHECK(palette.color(QPalette::Window) == t.window);
        CHECK(palette.color(QPalette::Base) == t.window);
        CHECK(palette.color(QPalette::Text) == t.text);
        CHECK(palette.color(QPalette::Highlight) == t.highlight);
        CHECK(palette.color(QPalette::HighlightedText) == t.highlightedText);
        CHECK(palette.color(QPalette::Disabled, QPalette::Text) == t.disabledText);
        if (g_failures != before)
            std::printf("  (theme with window %06x and text %06x)\n", t.window.rgb() & 0xFFFFFFU,
                        t.text.rgb() & 0xFFFFFFU);
    }
}

// The controls in a theme: edges of 2 pixels in the text color, the theme's fills, gray for what is disabled.
static void testHighContrastDrawing() {
    auto *platform = dynamic_cast<QOffscreenIntegration *>(QtPrivate::GuiAccess::integration());
    CHECK(platform != nullptr);
    if (!platform)
        return;
    for (const QHighContrastColors &t : highContrastThemes) {
        platform->desktop.highContrast = true;
        platform->desktop.highContrastColors = t;
        QApplication::setStyle("windows11"); // a new style reads the theme
        settle();
        CHECK(QApplication::palette().color(QPalette::Window) == t.window);
        QWidget window;
        window.resize(260, 160);
        auto *accent = new QPushButton(&window);
        accent->setDefault(true);
        accent->setGeometry(10, 10, 100, 32);
        auto *plain = new QPushButton(&window);
        plain->setAutoDefault(false);
        plain->setGeometry(120, 10, 100, 32);
        auto *off = new QPushButton(&window);
        off->setAutoDefault(false);
        off->setEnabled(false);
        off->setGeometry(10, 60, 100, 32);
        auto *line = new QLineEdit(&window);
        line->setGeometry(120, 60, 100, 32);
        window.show();
        settle();
        const QImage picture = window.grab().toImage();
        const int before = g_failures;
        CHECK(picture.pixelColor(20, 26) == t.highlight);  // the accent button
        CHECK(picture.pixelColor(10, 26) == t.buttonText); // its edge, 2 pixels wide
        CHECK(picture.pixelColor(11, 26) == t.buttonText);
        CHECK(picture.pixelColor(130, 26) == t.buttonFace); // an ordinary one
        CHECK(picture.pixelColor(121, 26) == t.buttonText);
        CHECK(picture.pixelColor(20, 76) == t.window);       // a disabled one has the surface...
        CHECK(picture.pixelColor(11, 76) == t.disabledText); // ... and the gray edge
        CHECK(picture.pixelColor(130, 76) == t.window);      // a field
        CHECK(picture.pixelColor(121, 76) == t.buttonText);
        // Nothing translucent was drawn: apart from the antialiased corners, every pixel has a color of the theme.
        const QSet<QRgb> allowed{t.window.rgb(),     t.text.rgb(),      t.disabledText.rgb(),
                                 t.hotlight.rgb(),   t.highlight.rgb(), t.highlightedText.rgb(),
                                 t.buttonFace.rgb(), t.buttonText.rgb()};
        int other = 0;
        for (int y = 0; y < picture.height(); ++y)
            for (int x = 0; x < picture.width(); ++x)
                other += allowed.contains(picture.pixelColor(x, y).rgb()) ? 0 : 1;
        CHECK(other < picture.width() * picture.height() / 200); // under half a percent
        if (g_failures != before)
            std::printf("  (theme with window %06x)\n", t.window.rgb() & 0xFFFFFFU);
    }
    platform->desktop = {};
    platform->desktop.animations = false; // the pixel tests look at where things end
    QApplication::setStyle("windows11");
    settle();
}

// The type ramp: the sizes of WinUI in proportion to the body text, semibold above it, scaled by the text size of the
// user, and a label that asks for a role gets it.
static void testTypeRamp() {
    QFont base("Sans Serif");
    base.setPixelSize(14); // WinUI's own body text: the ramp is then its sizes in pixels
    const struct {
        FluentTextRole role;
        int pixels;
        bool strong;
    } ramp[] = {{FluentTextRole::Caption, 12, false},   {FluentTextRole::Body, 14, false},
                {FluentTextRole::BodyStrong, 14, true}, {FluentTextRole::Subtitle, 20, true},
                {FluentTextRole::Title, 28, true},      {FluentTextRole::TitleLarge, 40, true},
                {FluentTextRole::Display, 68, true}};
    for (const auto &r : ramp) {
        const QFont f = fluentFont(base, r.role);
        CHECK(f.pixelSize() == r.pixels);
        CHECK((f.weight() == QFont::DemiBold) == r.strong);
        CHECK(f.family() == base.family());
        CHECK(fluentFont(base, r.role, 1.5).pixelSize() == qRound(r.pixels * 1.5));
    }
    // The body text of the desktop is smaller (Segoe UI 9 is 12 pixels): the ramp keeps its proportions to it.
    QFont desktop("Sans Serif");
    desktop.setPixelSize(12);
    CHECK(fluentFont(desktop, FluentTextRole::Body).pixelSize() == 12);
    CHECK(fluentFont(desktop, FluentTextRole::Title).pixelSize() == 24);
    CHECK(fluentFont(desktop, FluentTextRole::Display).pixelSize() == qRound(12 * 68 / 14.0));
    QFont points("Sans Serif");
    points.setPointSizeF(10);
    CHECK(std::abs(fluentFont(points, FluentTextRole::Subtitle).pointSizeF() - 10 * 20 / 14.0) < 0.01);
    // Text that is not strong keeps the weight that it has.
    QFont bold = base;
    bold.setWeight(QFont::Bold);
    CHECK(fluentFont(bold, FluentTextRole::Caption).weight() == QFont::Bold);
    // The names, in any case.
    bool ok = false;
    CHECK(fluentTextRoleFromName("TitleLarge", &ok) == FluentTextRole::TitleLarge && ok);
    CHECK(fluentTextRoleFromName(" bodyStrong ", &ok) == FluentTextRole::BodyStrong && ok);
    fluentTextRoleFromName("huge", &ok);
    CHECK(!ok);

    auto *platform = dynamic_cast<QOffscreenIntegration *>(QtPrivate::GuiAccess::integration());
    CHECK(platform != nullptr);
    if (!platform)
        return;
    platform->desktop.textScale = 1.25;
    QApplication::setStyle("windows11"); // a new style reads the scale
    settle();
    QLabel title("Title");
    title.setProperty("fluentText", "title");
    QLabel plain("Plain");
    QLabel unknown("Unknown");
    unknown.setProperty("fluentText", "gigantic");
    title.show();
    plain.show();
    unknown.show();
    settle();
    const QFont app = QApplication::font();
    CHECK(title.font() == fluentFont(app, FluentTextRole::Title, 1.25));
    CHECK(title.font().weight() == QFont::DemiBold);
    CHECK(plain.font() == app);
    CHECK(unknown.font() == app);
    // Another style takes the font away again.
    QApplication::setStyle("Fusion");
    settle();
    CHECK(title.font() == app);
    platform->desktop = {};
    platform->desktop.animations = false; // the pixel tests look at where things end
    QApplication::setStyle("windows11");
    settle();
}

// What moves: the knob of a switch, the fills of a button and a check box, a busy progress bar; and that none of it does
// when the desktop has its animation effects off.
static void testMotion() {
    auto *platform = dynamic_cast<QOffscreenIntegration *>(QtPrivate::GuiAccess::integration());
    CHECK(platform != nullptr);
    if (!platform)
        return;
    const FluentColors c = fluentColors(false, QColor());
    platform->desktop.animations = true;
    QtPrivate::motionSlowdown = 8; // so that a loaded machine does not miss the way there
    QApplication::setStyle("windows11");
    settle();
    auto *style = dynamic_cast<QFluentStyle *>(QApplication::style());
    CHECK(style != nullptr);
    if (!style)
        return;

    // The knob goes from off to on without passing its mark: critically damped, as WinUI's easing.
    QCheckBox toggle;
    CHECK(style->switchPosition(&toggle, false) == 0);
    CHECK(style->switchPosition(&toggle, true) < 0.5); // sets off
    wait(400);                                         // 50 ms of the spring
    const double part = style->switchPosition(&toggle, true);
    CHECK(part > 0.02 && part < 0.98);
    double highest = part;
    for (int i = 0; i < 40; ++i) {
        wait(80);
        highest = std::max(highest, style->switchPosition(&toggle, true));
    }
    CHECK(std::abs(style->switchPosition(&toggle, true) - 1) < 0.01);
    CHECK(highest <= 1.001);
    // And back; a turn on the way keeps the speed it had.
    style->switchPosition(&toggle, false);
    wait(200);
    const double back = style->switchPosition(&toggle, false);
    CHECK(back > 0.02 && back < 0.98);

    // A press fades the fill of an accent button to its pressed color, in a few frames and not at once.
    QWidget window;
    window.resize(140, 60);
    auto *accent = new QPushButton(&window);
    accent->setDefault(true);
    accent->setGeometry(10, 10, 100, 32);
    window.show();
    settle();
    CHECK(near(window.grab().toImage().pixelColor(20, 26), c.accent));
    QTest::mousePress(accent, Qt::LeftButton);
    wait(200);
    const QColor middle = window.grab().toImage().pixelColor(20, 26);
    CHECK(!near(middle, c.accent) && !near(middle, fluentOver(c.accentPressed, c.window)));
    wait(2500 * timeScale);
    CHECK(near(window.grab().toImage().pixelColor(20, 26), fluentOver(c.accentPressed, c.window)));
    QTest::mouseRelease(accent, Qt::LeftButton);

    // A check box fills with the accent as it is checked.
    QWidget boxes;
    boxes.resize(60, 40);
    auto *check = new QCheckBox(&boxes);
    check->setGeometry(10, 10, 20, 20);
    boxes.show();
    settle();
    check->setChecked(true);
    wait(150);
    const QColor filling = boxes.grab().toImage().pixelColor(12, 12);
    CHECK(!near(filling, c.accent));
    wait(2500 * timeScale);
    CHECK(near(boxes.grab().toImage().pixelColor(12, 12), c.accent));

    // A busy progress bar moves: two pictures a little apart differ. Without motion they do not.
    QProgressBar busy;
    busy.setRange(0, 0);
    busy.setTextVisible(false);
    busy.resize(200, 12);
    busy.show();
    settle();
    const QImage first = busy.grab().toImage();
    wait(500);
    CHECK(busy.grab().toImage() != first);
    platform->desktop.animations = false;
    const QImage still = busy.grab().toImage();
    wait(300);
    CHECK(busy.grab().toImage() == still);

    // No animation effects: everything is where it ends at once. So it is for what moves, when less motion is asked for.
    CHECK(style->switchPosition(&toggle, true) == 1 && style->switchPosition(&toggle, false) == 0);
    platform->desktop.animations = true;
    platform->desktop.reducedMotion = true;
    CHECK(style->switchPosition(&toggle, true) == 1);
    platform->desktop = {};
    platform->desktop.animations = false;
    QtPrivate::motionSlowdown = 1;
    QApplication::setStyle("windows11");
    settle();
}

// The InfoBar of WinUI as a QFrame, the top navigation as a QTabBar, and the command bar as a QToolBar.
static void testBars() {
    const FluentColors c = fluentColors(false, QColor());
    const struct {
        const char *kind;
        QRgb light, lightIcon, dark;
    } bars[] = {{"informational", 0xF6F6F6, 0x005FB8, 0x2F2F2F},
                {"success", 0xDFF6DD, 0x0F7B0F, 0x393D1B},
                {"warning", 0xFFF4CE, 0x9D5D00, 0x433519},
                {"error", 0xFDE7E9, 0xC42B1C, 0x442726}};
    const auto rgb = [](QRgb value) { return QColor::fromRgb(0xFF000000U | value); };
    for (const auto &bar : bars) {
        QFrame frame;
        frame.setProperty("fluentInfoBar", bar.kind);
        frame.resize(320, 48);
        frame.show();
        settle();
        const int before = g_failures;
        CHECK(frame.contentsMargins().left() >= 48); // room for the icon
        const QImage picture = frame.grab().toImage();
        CHECK(near(picture.pixelColor(300, 24), rgb(bar.light)));    // the tint
        CHECK(near(picture.pixelColor(24, 18), rgb(bar.lightIcon))); // the icon, above its mark
        if (g_failures != before)
            std::printf("  (info bar %s)\n", bar.kind);
    }
    // In the dark theme the tint is another.
    QApplication::styleHints()->setColorScheme(Qt::ColorScheme::Dark);
    settle();
    for (const auto &bar : bars) {
        QFrame frame;
        frame.setProperty("fluentInfoBar", bar.kind);
        frame.resize(320, 48);
        frame.show();
        settle();
        CHECK(near(frame.grab().toImage().pixelColor(300, 24), rgb(bar.dark)));
    }
    QApplication::styleHints()->setColorScheme(Qt::ColorScheme::Light);
    settle();
    // A frame without the property is an ordinary one.
    QFrame plain;
    plain.resize(320, 48);
    plain.show();
    settle();
    CHECK(plain.contentsMargins().left() == 0);

    // The top navigation: the selected tab has a line of the accent under it, the other has none.
    QTabBar tabs;
    tabs.addTab("Home");
    tabs.addTab("Settings");
    tabs.setProperty("materialTabBar", "navigationBar");
    tabs.resize(300, 40);
    tabs.show();
    settle();
    QImage picture = tabs.grab().toImage();
    const QRect first = tabs.tabRect(0), second = tabs.tabRect(1);
    CHECK(near(picture.pixelColor(first.center().x(), first.bottom() - 4), c.accent));
    CHECK(!near(picture.pixelColor(second.center().x(), second.bottom() - 4), c.accent));
    tabs.setCurrentIndex(1);
    settle();
    picture = tabs.grab().toImage();
    CHECK(near(picture.pixelColor(second.center().x(), second.bottom() - 4), c.accent));
    CHECK(!near(picture.pixelColor(first.center().x(), first.bottom() - 4), c.accent));

    // The command bar: the text of a button is beside its icon, and a button has no fill until the pointer comes, as
    // every button of a tool bar; a tool button elsewhere has one.
    QToolBar bar;
    bar.setProperty("materialToolBar", "appBar");
    QAction *save = bar.addAction("Save");
    bar.resize(240, 44);
    bar.show();
    settle();
    CHECK(bar.toolButtonStyle() == Qt::ToolButtonTextBesideIcon);
    QWidget *saveButton = bar.widgetForAction(save);
    CHECK(saveButton != nullptr);
    if (saveButton) {
        picture = bar.grab().toImage();
        const QRect rect = saveButton->geometry();
        CHECK(near(picture.pixelColor(rect.left() + 3, rect.center().y()),
                   picture.pixelColor(bar.width() - 3, rect.center().y())));
    }
    QToolButton lone;
    lone.setText("Lone");
    lone.resize(80, 32);
    lone.show();
    settle();
    CHECK(near(lone.grab().toImage().pixelColor(3, 16),
               fluentOver(c.control, QApplication::palette().color(QPalette::Window))));
}

// A content dialog: the body is lighter than the window, the footer under the buttons is the window's color with a hairline
// above it, from edge to edge.
static void testDialog() {
    const FluentColors c = fluentColors(false, QColor());
    const QColor window = QApplication::palette().color(QPalette::Window);
    QDialog dialog;
    auto *column = new QVBoxLayout(&dialog);
    column->addWidget(new QLabel("Delete the file?"));
    column->addStretch();
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    column->addWidget(buttons);
    dialog.resize(320, 180);
    dialog.show();
    settle();
    const QImage picture = dialog.grab().toImage();
    const QColor body = fluentOver(c.card, c.window);
    CHECK(near(picture.pixelColor(300, 20), body)); // beside the text, above the footer
    // The footer begins in the margin that the style gives the button box, below everything over the box.
    const int top = buttons->mapTo(&dialog, QPoint(0, 0)).y() + buttons->contentsMargins().top() - 14;
    CHECK(top > buttons->geometry().top());
    CHECK(top > 20 && top < dialog.height());
    CHECK(near(picture.pixelColor(3, top + 6), window)); // the footer, to the edge
    CHECK(near(picture.pixelColor(dialog.width() - 3, dialog.height() - 3), window));
    CHECK(near(picture.pixelColor(3, top), fluentOver(c.divider, c.window))); // the hairline
    CHECK(near(picture.pixelColor(3, top - 4), body));
    // The buttons of the footer have a width in common at least.
    for (QAbstractButton *button : buttons->buttons())
        CHECK(button->width() >= 110);
    // Another style leaves the window color.
    QApplication::setStyle("Fusion");
    settle();
    CHECK(near(dialog.grab().toImage().pixelColor(300, 20), QApplication::palette().color(QPalette::Window)));
    QApplication::setStyle("windows11");
    settle();
}

// A calendar's days: a disc of the accent for the selected date, a ring for today, nothing for the others, and text in the
// disabled color for a day that is not in the month.
class CalendarProbe : public QCalendarWidget {
public:
    using QCalendarWidget::paintCell;
};

static void testCalendar() {
    const FluentColors c = fluentColors(false, QColor());
    const QColor window = QApplication::palette().color(QPalette::Window);
    CalendarProbe calendar;
    const QDate today = QDate::currentDate();
    const QDate other =
        today.day() == 15 ? QDate(today.year(), today.month(), 16) : QDate(today.year(), today.month(), 15);
    calendar.setSelectedDate(other);
    calendar.setCurrentPage(today.year(), today.month());
    const auto cell = [&](const QDate &date) {
        QImage image(40, 32, QImage::Format_ARGB32_Premultiplied);
        image.fill(window);
        QPainter painter(&image);
        calendar.paintCell(&painter, QRect(0, 0, 40, 32), date);
        painter.end();
        return image;
    };
    // The disc has a diameter of 26 around (20, 16): (9, 16) is inside it and clear of the number.
    const QImage selected = cell(other);
    CHECK(near(selected.pixelColor(9, 16), c.accent));
    CHECK(near(selected.pixelColor(1, 1), window));
    const QImage now = cell(today);
    CHECK(near(now.pixelColor(8, 16), c.accent)); // the ring, 2 pixels wide
    CHECK(near(now.pixelColor(12, 16), window));  // and the inside of it is empty
    // A day that is neither: nothing but its number, and in another month in the color of disabled text.
    const QDate plainDay = QDate(today.year(), today.month(), today.day() <= 20 ? 25 : 5);
    if (plainDay != other && plainDay != today)
        CHECK(near(cell(plainDay).pixelColor(9, 16), window));
    const QDate nextMonth = today.addMonths(1);
    const QImage faded = cell(nextMonth);
    CHECK(near(faded.pixelColor(9, 16), window));
    // The names of the days are in the regular weight, as in WinUI.
    const auto *hooks = dynamic_cast<const QItemViewStyleHooks *>(QApplication::style());
    CHECK(hooks != nullptr && !hooks->calendarDayNamesBold());
    // In another style the calendar draws as it always did: a filled cell, not a disc.
    QApplication::setStyle("Fusion");
    settle();
    CalendarProbe plain;
    plain.setSelectedDate(other);
    QImage fusion(40, 32, QImage::Format_ARGB32_Premultiplied);
    fusion.fill(Qt::white);
    QPainter painter(&fusion);
    plain.paintCell(&painter, QRect(0, 0, 40, 32), other);
    painter.end();
    CHECK(near(fusion.pixelColor(2, 2), QApplication::palette().color(QPalette::Highlight))); // the corner is filled
    QApplication::setStyle("windows11");
    settle();
}

// The in-app Acrylic of a menu and a tool tip: what is behind the popup, blurred and tinted, and the solid color where the user has
// turned transparency off.
static void testAcrylic() {
    auto *platform = dynamic_cast<QOffscreenIntegration *>(QtPrivate::GuiAccess::integration());
    CHECK(platform != nullptr);
    if (!platform)
        return;
    const FluentColors c = fluentColors(false, QColor());
    // The helper alone: a black and white picture, blurred across the edge, tinted to 85 percent, the same twice.
    QImage halves(60, 12, QImage::Format_ARGB32_Premultiplied);
    halves.fill(Qt::black);
    QPainter(&halves).fillRect(30, 0, 30, 12, Qt::white);
    const QImage soft = fluentAcrylic(halves, QColor(0xFC, 0xFC, 0xFC), 0.85, 4);
    CHECK(soft.size() == halves.size());
    CHECK(soft == fluentAcrylic(halves, QColor(0xFC, 0xFC, 0xFC), 0.85, 4));
    CHECK(std::abs(soft.pixelColor(2, 6).red() - 214) <= 6);  // far from the edge: black, 15 percent of it
    CHECK(std::abs(soft.pixelColor(57, 6).red() - 252) <= 6); // and white
    const int edge = soft.pixelColor(30, 6).red();
    CHECK(edge > 225 && edge < 242); // across the edge it is between

    QWidget window;
    window.resize(360, 240);
    const auto fill = [&window](int x, const QColor &color) {
        auto *part = new QWidget(&window);
        part->setGeometry(x, 0, 180, 240);
        part->setAutoFillBackground(true);
        QPalette palette;
        palette.setColor(QPalette::Window, color);
        part->setPalette(palette);
    };
    fill(0, Qt::black);
    fill(180, Qt::white);
    window.show();
    settle();
    QMenu menu(&window);
    menu.addAction("One");
    menu.addAction("Two");
    menu.popup(window.mapToGlobal(QPoint(100, 30)));
    settle();
    QImage picture = menu.grab().toImage();
    const int right = menu.width() - 12;
    // A pixel of the panel above the first row: the left half of the menu is over black, the right half over white, and the
    // blur makes the change between them gradual.
    const QColor left = picture.pixelColor(12, 2), far = picture.pixelColor(right, 2);
    CHECK(std::abs(left.red() - 214) <= 6);
    CHECK(std::abs(far.red() - 252) <= 6);
    const QColor middle = picture.pixelColor(80, 2); // under the edge between black and white
    CHECK(middle.red() > left.red() + 6 && middle.red() < far.red() - 2);
    menu.hide();

    // A tool tip lies over the black half.
    QToolTip::showText(window.mapToGlobal(QPoint(20, 100)), "A tip", &window);
    settle();
    QWidget *tip = nullptr;
    for (QWidget *child : window.findChildren<QWidget *>())
        if (child->property("_nt_materialRichToolTip").isValid() && child->isVisible())
            tip = child;
    CHECK(tip != nullptr);
    if (tip) {
        const QImage tipPicture = tip->grab().toImage();
        CHECK(std::abs(tipPicture.pixelColor(3, tip->height() / 2).red() - 214) <= 6);
    }
    QToolTip::hideText();

    // Without the user's transparency effects: the solid color of the popover, exactly.
    platform->desktop.transparency = false;
    menu.popup(window.mapToGlobal(QPoint(100, 30)));
    settle();
    CHECK(near(menu.grab().toImage().pixelColor(12, 2), c.popover));
    menu.hide();
    platform->desktop = {};
    platform->desktop.animations = false;
}

// Menus and tool tips fade in, and the line under the selected tab of the top navigation grows from its middle; with the
// animation effects of the desktop off, none of it.
static void testPopupAndTabMotion() {
    auto *platform = dynamic_cast<QOffscreenIntegration *>(QtPrivate::GuiAccess::integration());
    CHECK(platform != nullptr);
    if (!platform)
        return;
    const FluentColors c = fluentColors(false, QColor());
    platform->desktop.animations = true;
    QtPrivate::motionSlowdown = 8;
    QApplication::setStyle("windows11");
    settle();
    QWidget window;
    window.resize(300, 200);
    window.show();
    settle();
    QMenu menu(&window);
    menu.addAction("One");
    menu.popup(window.mapToGlobal(QPoint(40, 40)));
    auto *fade = qobject_cast<QGraphicsOpacityEffect *>(menu.graphicsEffect());
    CHECK(fade != nullptr);
    wait(300); // 40 ms of the spring
    fade = qobject_cast<QGraphicsOpacityEffect *>(menu.graphicsEffect());
    CHECK(fade != nullptr);
    if (fade)
        CHECK(fade->opacity() > 0.05 && fade->opacity() < 0.98);
    wait(3000 * timeScale);
    CHECK(menu.graphicsEffect() == nullptr); // done: no effect is left to cost a picture of the menu
    menu.hide();
    platform->desktop.animations = false;
    menu.popup(window.mapToGlobal(QPoint(40, 40)));
    CHECK(menu.graphicsEffect() == nullptr);
    menu.hide();
    platform->desktop.animations = true;

    QTabBar tabs;
    tabs.addTab("Home");
    tabs.addTab("Settings");
    tabs.setProperty("materialTabBar", "navigationBar");
    tabs.resize(300, 40);
    tabs.show();
    settle();
    const QRect first = tabs.tabRect(0), second = tabs.tabRect(1);
    const int y = first.bottom() - 4;
    tabs.setCurrentIndex(1);
    wait(150); // 19 ms of the spring: the line has set off from the first tab and is not yet at the second
    QImage picture = tabs.grab().toImage();
    CHECK(near(picture.pixelColor(first.left() + 45, y), c.accent));
    CHECK(!near(picture.pixelColor(second.left() + 14 + 2, y), c.accent));
    wait(3500 * timeScale);
    picture = tabs.grab().toImage();
    CHECK(near(picture.pixelColor(second.left() + 14 + 2, y), c.accent));
    CHECK(!near(picture.pixelColor(first.center().x(), y), c.accent));

    platform->desktop = {};
    platform->desktop.animations = false;
    QtPrivate::motionSlowdown = 1;
    QApplication::setStyle("windows11");
    settle();
}

static void testDark() {
    QApplication::styleHints()->setColorScheme(Qt::ColorScheme::Dark);
    settle();
    const FluentColors c = fluentColors(true, QColor());
    CHECK(QApplication::palette().color(QPalette::Window) == c.window);
    QWidget window;
    window.resize(140, 60);
    auto *accent = new QPushButton(&window);
    accent->setDefault(true);
    accent->setGeometry(10, 10, 100, 32);
    window.show();
    settle();
    CHECK(near(window.grab().toImage().pixelColor(20, 26), c.accent));
    QApplication::styleHints()->setColorScheme(Qt::ColorScheme::Light);
    settle();
}

// An accent that the desktop reports is the accent of the style, and a program's own highlight overrides it.
static void testDesktopAccent() {
    auto *platform = dynamic_cast<QOffscreenIntegration *>(QtPrivate::GuiAccess::integration());
    CHECK(platform != nullptr);
    if (!platform)
        return;
    platform->desktop.accent = QColor(0xE8, 0x11, 0x23);
    QApplication::setStyle("windows11"); // a new style reads it
    settle();
    const FluentColors c = fluentColors(false, QColor(0xE8, 0x11, 0x23));
    QWidget window;
    window.resize(140, 60);
    auto *accent = new QPushButton(&window);
    accent->setDefault(true);
    accent->setGeometry(10, 10, 100, 32);
    window.show();
    settle();
    CHECK(near(window.grab().toImage().pixelColor(20, 26), c.accent));
    platform->desktop = {};
    platform->desktop.animations = false; // the pixel tests look at where things end
    QApplication::setStyle("windows11");
    settle();
}

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    QApplication::setStyle("windows11");
    // The pixel tests look at where things end, so nothing moves until testMotion().
    if (auto *platform = dynamic_cast<QOffscreenIntegration *>(QtPrivate::GuiAccess::integration()))
        platform->desktop.animations = false;
    testContrast();
    testAccents();
    testColors();
    testPalette();
    testFactory();
    testSizes();
    testDrawing();
    testStates();
    testMotion();
    testPopupAndTabMotion();
    testBars();
    testDialog();
    testCalendar();
    testAcrylic();
    testSelections();
    testDark();
    testTypeRamp();
    testHighContrastTokens();
    testHighContrastDrawing();
    testDesktopAccent();
    if (g_failures) {
        std::printf("%d failed\n", g_failures);
        return 1;
    }
    std::printf("PASS\n");
    return 0;
}
