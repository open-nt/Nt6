// MIT License - see LICENSE
//
// Tests for the NtAdwaita style: its tokens (colors and their contrast, the palette, densities and type), and the
// controls it draws, their sizes and their motion, on the offscreen platform.
#include <QtCore/QtCore>
#include <QtGui/QtGui>
#include <QtWidgets/QtWidgets>

#include "platforms/offscreen/qoffscreenintegration_p.h"
#include "qntadwaitastyle_p.h"
#include "qwidget_p.h"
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

// How many times longer the timed tests may take: a sanitizer slows everything down several times over.
#if defined(__SANITIZE_ADDRESS__)
static constexpr int slowdown = 8;
#else
static constexpr int slowdown = 1;
#endif

// GNOME's accents.
static const std::pair<const char *, QRgb> gnomeAccents[] = {
    {"blue", 0x3584e4}, {"teal", 0x2190a4}, {"green", 0x3a944a},  {"yellow", 0xc88800}, {"orange", 0xed5b00},
    {"red", 0xe62d42},  {"pink", 0xd56199}, {"purple", 0x9141ac}, {"slate", 0x6f8396},
};

static void testContrast() {
    CHECK(std::abs(ntAdwaitaContrast(Qt::black, Qt::white) - 21) < 0.01);
    CHECK(std::abs(ntAdwaitaContrast(Qt::white, Qt::white) - 1) < 0.01);
    // The orange of the plan's table.
    CHECK(std::abs(ntAdwaitaContrast(QColor::fromRgb(0xed5b00), Qt::white) - 3.44) < 0.01);
    CHECK(ntAdwaitaOver(QColor(0, 0, 0, 0), QColor(10, 20, 30)) == QColor(10, 20, 30));
    CHECK(ntAdwaitaOver(QColor(0, 0, 0, 255), QColor(10, 20, 30)) == QColor(0, 0, 0));
    CHECK(ntAdwaitaOver(QColor(255, 255, 255, 51), QColor(0, 0, 0)) == QColor(51, 51, 51));
}

// Every pair of text and background, for each of GNOME's accents, a light and a dark desktop, with and without high
// contrast.
static void testAccents() {
    for (const auto &[name, rgb] : gnomeAccents) {
        for (int variant = 0; variant < 4; ++variant) {
            const bool dark = (variant & 1) != 0, high = (variant & 2) != 0;
            const int before = g_failures;
            const QColor wanted = QColor::fromRgb(0xFF000000U | rgb);
            const NtAdwaitaColors c = ntAdwaitaColors(dark, high, wanted);
            const double textRatio = high ? 7.0 : 4.5;
            CHECK(ntAdwaitaContrast(c.accent, c.window) >= (high ? 4.5 : 3.0));
            CHECK(ntAdwaitaContrast(c.onAccent, c.accentFill) >= textRatio);
            for (const QColor &surface : {c.window, c.card, c.sidebar, c.popover}) {
                CHECK(ntAdwaitaContrast(c.accentText, surface) >= textRatio);
                CHECK(ntAdwaitaContrast(c.text, surface) >= textRatio);
                CHECK(ntAdwaitaContrast(c.secondaryText, surface) >= 4.5);
            }
            for (const QColor &surface : {c.window, c.card, c.sidebar}) {
                const QColor selected = ntAdwaitaOver(c.selection, surface);
                CHECK(ntAdwaitaContrast(c.accentText, selected) >= textRatio);
                CHECK(ntAdwaitaContrast(c.text, selected) >= 4.5);
            }
            CHECK(ntAdwaitaContrast(c.destructive, ntAdwaitaOver(c.control, c.window)) >= 4.5);
            CHECK(ntAdwaitaContrast(c.text, ntAdwaitaOver(c.control, c.window)) >= 4.5);
            CHECK(ntAdwaitaContrast(c.tooltipText, c.tooltip) >= 4.5);
            // The hue stays: shading must not turn one accent into another.
            for (const QColor &shade : {c.accent, c.accentFill, c.accentText}) {
                const int apart = std::abs(shade.hslHue() - wanted.hslHue());
                CHECK(std::min(apart, 360 - apart) <= 15);
            }
            if (g_failures != before)
                std::printf("  accent %s, dark %d, high contrast %d\n", name, dark, high);
        }
    }
}

static void testColors() {
    const NtAdwaitaColors light = ntAdwaitaColors(false, false, QColor());
    const NtAdwaitaColors dark = ntAdwaitaColors(true, false, QColor());
    CHECK(light.window == QColor(0xFA, 0xFA, 0xFB) && dark.window == QColor(0x23, 0x23, 0x27));
    CHECK(light.control == QColor(0, 0, 0, 15) && dark.control == QColor(255, 255, 255, 20));
    CHECK(light.borderWidth == 0 && light.border.alpha() == 0);
    // An accent that passes is left as it is.
    CHECK(light.accent == ntAdwaitaDefaultAccent() && light.accentFill == ntAdwaitaDefaultAccent());
    CHECK(ntAdwaitaColors(false, false, QColor(0x91, 0x41, 0xac)).accentFill == QColor(0x91, 0x41, 0xac));
    // Orange does not carry white text, so it is darkened behind text only.
    const NtAdwaitaColors orange = ntAdwaitaColors(false, false, QColor(0xed, 0x5b, 0x00));
    CHECK(orange.accent == QColor(0xed, 0x5b, 0x00) && orange.accentFill != orange.accent);
    CHECK(ntAdwaitaContrast(orange.onAccent, orange.accentFill) < 4.9); // no further than it has to

    const NtAdwaitaColors high = ntAdwaitaColors(false, true, QColor());
    CHECK(high.borderWidth == 2 && high.border == high.text && high.secondaryText == high.text);
    for (const QColor &color :
         {high.border, high.hairline, high.control, high.controlHover, high.field, high.selection})
        CHECK(color.alpha() == 255);
}

static void testPalette() {
    const NtAdwaitaColors c = ntAdwaitaColors(true, false, QColor(0xed, 0x5b, 0x00));
    const QPalette palette = ntAdwaitaPalette(c);
    CHECK(palette.color(QPalette::Active, QPalette::Window) == c.window);
    CHECK(palette.color(QPalette::Active, QPalette::Highlight) == c.accentFill);
    CHECK(palette.color(QPalette::Active, QPalette::Link) == c.accentText);
    CHECK(palette.color(QPalette::Active, QPalette::Button).alpha() == 255);
    CHECK(palette.color(QPalette::Disabled, QPalette::ButtonText) == c.disabledText);
    CHECK(palette.color(QPalette::Inactive, QPalette::Text) == c.text);
    // The stripes of alternating rows stay faint, on a dark desktop too.
    for (const bool dark : {false, true}) {
        const NtAdwaitaColors colors = ntAdwaitaColors(dark, false, QColor());
        const double stripe =
            ntAdwaitaContrast(ntAdwaitaPalette(colors).color(QPalette::Active, QPalette::AlternateBase), colors.card);
        CHECK(stripe > 1.02 && stripe < 1.15);
    }
}

static void testMetricsAndType() {
    CHECK(ntAdwaitaMetrics(NtAdwaitaDensity::Compact).controlHeight == 28);
    CHECK(ntAdwaitaMetrics(NtAdwaitaDensity::Default).rowHeight == 54);
    const NtAdwaitaMetrics touch = ntAdwaitaMetrics(NtAdwaitaDensity::Touch);
    CHECK(touch.controlHeight == 44 && touch.rowHeight == 64 && touch.controlRadius == 10);

    CHECK(ntAdwaitaDensityFromName("Touch") == NtAdwaitaDensity::Touch);
    CHECK(ntAdwaitaDensityFromName("huge", NtAdwaitaDensity::Compact) == NtAdwaitaDensity::Compact);
    qunsetenv("NT_STYLE_DENSITY");
    CHECK(ntAdwaitaDensity(qApp) == NtAdwaitaDensity::Default);
    qputenv("NT_STYLE_DENSITY", "touch");
    CHECK(ntAdwaitaDensity(qApp) == NtAdwaitaDensity::Touch && ntAdwaitaDensity(nullptr) == NtAdwaitaDensity::Touch);
    qApp->setProperty("ntDensity", "compact"); // what the application says wins
    CHECK(ntAdwaitaDensity(qApp) == NtAdwaitaDensity::Compact);
    qunsetenv("NT_STYLE_DENSITY");

    QFont base("Sans Serif");
    base.setPointSizeF(14);
    CHECK(ntAdwaitaFont(base, NtAdwaitaTextRole::Title).pointSizeF() == 26);
    CHECK(ntAdwaitaFont(base, NtAdwaitaTextRole::Title).weight() == QFont::Bold);
    CHECK(ntAdwaitaFont(base, NtAdwaitaTextRole::Heading).pointSizeF() == 18);
    CHECK(ntAdwaitaFont(base, NtAdwaitaTextRole::Body).pointSizeF() == 14);
    CHECK(ntAdwaitaFont(base, NtAdwaitaTextRole::Caption).pointSizeF() == 12);
    CHECK(ntAdwaitaFont(base, NtAdwaitaTextRole::Caption).family() == base.family());
    base.setPixelSize(28);
    CHECK(ntAdwaitaFont(base, NtAdwaitaTextRole::Caption).pixelSize() == 24);
}

static void settle() {
    for (int i = 0; i < 5; ++i)
        QCoreApplication::processEvents();
}

// Waits while the events of the application run, which moves the animations along.
static void wait(int milliseconds) {
    QElapsedTimer clock;
    clock.start();
    while (clock.elapsed() < milliseconds)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
}

static bool near(const QColor &a, const QColor &b) {
    return std::abs(a.red() - b.red()) <= 3 && std::abs(a.green() - b.green()) <= 3 &&
           std::abs(a.blue() - b.blue()) <= 3;
}

static void click(QWidget *widget, const QPoint &at) {
    for (const QEvent::Type type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
        const Qt::MouseButtons down =
            type == QEvent::MouseButtonPress ? Qt::MouseButtons(Qt::LeftButton) : Qt::MouseButtons();
        QMouseEvent event(type, QPointF(at), QPointF(widget->mapToGlobal(at)), Qt::LeftButton, down, Qt::NoModifier);
        QCoreApplication::sendEvent(widget, &event);
    }
}

// What this program prints when it is run with "style-probe": the styles that a new application has.
static void printStyles() {
    const auto name = [](const QStyle *style) { return style ? style->name() : QString(); };
    const QString first = name(QApplication::style());
    QProxyStyle proxy;
    const QString wrapped = name(proxy.baseStyle());
    QApplication::setStyle("Material3"); // what the program says afterwards wins
    const QString set = name(QApplication::style());
    QApplication::setStyle(static_cast<QStyle *>(nullptr)); // and the default again
    const QString again = name(QApplication::style());
    std::printf("%s,%s,%s,%s\n", qPrintable(first), qPrintable(wrapped), qPrintable(set), qPrintable(again));
}

// -style and QT_STYLE_OVERRIDE, each in an application of its own.
static void testUserStyle() {
    const auto run = [](const QStringList &arguments, const char *variable, const char *before = nullptr,
                        const char *platform = "offscreen", const char *desktop = nullptr) {
        QProcess process;
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.remove("QT_STYLE_OVERRIDE");
        environment.remove("XDG_CURRENT_DESKTOP");
        if (variable)
            environment.insert("QT_STYLE_OVERRIDE", variable);
        if (desktop)
            environment.insert("XDG_CURRENT_DESKTOP", desktop);
        environment.insert("QT_QPA_PLATFORM", platform);
        if (before)
            environment.insert("NT_TEST_STYLE_BEFORE", before);
        process.setProcessEnvironment(environment);
        process.start(QCoreApplication::applicationFilePath(), QStringList{"style-probe"} + arguments);
        process.waitForFinished(60000);
        return QString::fromUtf8(process.readAllStandardOutput()).trimmed();
    };
    const QString fusion = "Fusion,Fusion,Material3,Fusion";
    const QString adwaita = "NtAdwaita,NtAdwaita,Material3,NtAdwaita";
    CHECK(run({}, nullptr) == fusion);
    CHECK(run({"-style", "NtAdwaita"}, nullptr) == adwaita);
    CHECK(run({"-style=ntadwaita"}, nullptr) == adwaita);
    CHECK(run({"--style", "NtAdwaita"}, nullptr) == adwaita);
    CHECK(run({}, "NtAdwaita") == adwaita);
    CHECK(run({"-style", "Fusion"}, "NtAdwaita") == fusion); // the option wins
    CHECK(run({"-style", "nothing"}, nullptr) == fusion);
    CHECK(run({}, "nothing") == fusion);
    CHECK(run({"--", "-style", "NtAdwaita"}, nullptr) == fusion); // arguments of the program after "--"
    CHECK(run({"-style"}, nullptr) == fusion);                    // no name follows
    // A style that the program set before it made the application gives way to the user's, and only to that.
    CHECK(run({}, nullptr, "Material3").startsWith("Material3,"));
    CHECK(run({"-style", "NtAdwaita"}, nullptr, "Material3") == adwaita);

    // The default on GNOME is NtAdwaita, where the platform shows the windows of a desktop. The offscreen platform has
    // none, so it never has it.
    CHECK(run({}, nullptr, nullptr, "offscreen", "ubuntu:GNOME") == fusion);
    if (qEnvironmentVariableIsSet("DISPLAY")) {
        CHECK(run({}, nullptr, nullptr, "xcb", "GNOME") == adwaita);
        CHECK(run({}, nullptr, nullptr, "xcb", "ubuntu:GNOME") == adwaita);
        CHECK(run({}, nullptr, nullptr, "xcb", "X-Cinnamon:GNOME-Flashback") == fusion);
        CHECK(run({}, nullptr, nullptr, "xcb", "KDE") == fusion);
        CHECK(run({}, nullptr, nullptr, "xcb", nullptr) == fusion);
        CHECK(run({"-style", "Fusion"}, nullptr, nullptr, "xcb", "GNOME") == fusion);
        CHECK(run({}, "Fusion", nullptr, "xcb", "GNOME") == fusion);
        CHECK(run({}, "Material3", nullptr, "xcb", "GNOME") == "Material3,Material3,Material3,Material3");
        // What the program sets itself wins over the default, and the default is back after setStyle(nullptr).
        CHECK(run({}, nullptr, "Material3", "xcb", "GNOME").startsWith("Material3,"));
    }
}

static void testDesktopNames() {
    CHECK(desktopIsGnome("GNOME") && desktopIsGnome("ubuntu:GNOME") && desktopIsGnome("gnome") &&
          desktopIsGnome("GNOME-Classic:GNOME"));
    CHECK(!desktopIsGnome("") && !desktopIsGnome("KDE") && !desktopIsGnome("X-Cinnamon") &&
          !desktopIsGnome("GNOME-Flashback") && !desktopIsGnome("XFCE:GNOMEISH"));
}

static void testFactory() {
    CHECK(QStyleFactory::keys().contains("NtAdwaita"));
    std::unique_ptr<QStyle> style(QStyleFactory::create("ntadwaita"));
    CHECK(style && style->name() == "NtAdwaita" && dynamic_cast<QNtAdwaitaStyle *>(style.get()));
    CHECK(QApplication::setStyle("NtAdwaita") != nullptr);
    CHECK(QApplication::palette().color(QPalette::Window) == QColor(0xFA, 0xFA, 0xFB));
    QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Dark);
    CHECK(QApplication::palette().color(QPalette::Window) == QColor(0x23, 0x23, 0x27));
    QGuiApplication::styleHints()->unsetColorScheme();
}

static void testSizes() {
    qApp->setProperty("ntDensity", QVariant());
    for (const auto &[density, height] :
         {std::pair<const char *, int>{"compact", 28}, {"default", 34}, {"touch", 44}}) {
        qApp->setProperty("ntDensity", density);
        QPushButton button("Apply");
        QLineEdit line;
        QComboBox combo;
        combo.addItem("One");
        QSpinBox spin;
        CHECK(button.sizeHint().height() == height);
        CHECK(line.sizeHint().height() == height);
        CHECK(combo.sizeHint().height() == height);
        CHECK(spin.sizeHint().height() == height);
    }
    qApp->setProperty("ntDensity", QVariant());

    QCheckBox box;
    QCheckBox toggle;
    toggle.setProperty("materialSwitch", true);
    CHECK(box.sizeHint().width() == 18 && toggle.sizeHint().width() == 44 && toggle.sizeHint().height() >= 26);
}

// What the style draws, by the color at a few places.
static void testDrawing() {
    const NtAdwaitaColors c = ntAdwaitaColors(false, false, QColor());
    QWidget window;
    window.resize(300, 300);
    auto *suggested = new QPushButton(&window);
    suggested->setDefault(true);
    suggested->setGeometry(10, 10, 100, 34);
    auto *plain = new QPushButton(&window);
    plain->setAutoDefault(false);
    plain->setGeometry(120, 10, 100, 34);
    auto *check = new QCheckBox(&window);
    check->setChecked(true);
    check->setGeometry(10, 60, 24, 24);
    auto *toggle = new QCheckBox(&window);
    toggle->setProperty("materialSwitch", true);
    toggle->setChecked(true);
    toggle->setGeometry(40, 60, 44, 28);
    auto *line = new QLineEdit(&window);
    line->setGeometry(10, 100, 150, 34);
    auto *wrong = new QLineEdit(&window);
    wrong->setProperty("materialError", true);
    wrong->setGeometry(10, 140, 150, 34);
    window.show();
    settle();
    const QImage picture = window.grab().toImage();
    CHECK(near(picture.pixelColor(20, 27), c.accentFill));
    CHECK(near(picture.pixelColor(130, 27), ntAdwaitaOver(c.control, c.window)));
    CHECK(near(picture.pixelColor(10, 10), c.window));     // the corners are round
    CHECK(near(picture.pixelColor(14, 67), c.accentFill)); // the box, above the check mark
    CHECK(near(picture.pixelColor(46, 73), c.accent));     // the track of a switch that is on
    CHECK(near(picture.pixelColor(70, 73), c.onAccent));   // and its thumb, at the far end
    CHECK(near(picture.pixelColor(90, 117), ntAdwaitaOver(c.field, c.window)));
    CHECK(near(picture.pixelColor(90, 141), c.destructive)); // the ring of a field in error
    CHECK(!near(picture.pixelColor(90, 101), c.destructive));
}

// An editor without a frame, such as that of a cell, must hide what is under it.
static void testFramelessField() {
    QWidget window;
    window.resize(200, 60);
    QPalette dark = window.palette();
    dark.setColor(QPalette::Window, Qt::red);
    window.setPalette(dark);
    window.setAutoFillBackground(true);
    auto *line = new QLineEdit(&window);
    line->setFrame(false);
    line->setGeometry(10, 10, 150, 30);
    window.show();
    settle();
    CHECK(near(window.grab().toImage().pixelColor(100, 25), line->palette().color(QPalette::Base)));
}

// The - and + buttons are where the style draws them.
static void testSpinBox() {
    QSpinBox spin;
    spin.setValue(5);
    spin.resize(160, 34);
    spin.show();
    settle();
    click(&spin, QPoint(17, 17));
    CHECK(spin.value() == 4);
    click(&spin, QPoint(142, 17));
    click(&spin, QPoint(142, 17));
    CHECK(spin.value() == 6);
}

// Every widget asks the style for its palette again and again as it paints, so that must cost little with an accent that
// has to be shaded too, as most of GNOME's have.
static void testCost() {
    auto *platform = dynamic_cast<QOffscreenIntegration *>(QtPrivate::GuiAccess::integration());
    CHECK(platform != nullptr);
    if (!platform)
        return;
    for (const QRgb accent : {0xed5b00U, 0xc88800U}) {
        platform->desktop.accent = QColor::fromRgb(0xFF000000U | accent);
        QWidget widget;
        QElapsedTimer clock;
        clock.start();
        int dark = 0;
        for (int i = 0; i < 2000; ++i)
            dark += widget.palette().color(QPalette::Window).lightness() < 128 ? 1 : 0;
        const qint64 taken = clock.elapsed();
        std::printf("2000 palettes with accent %06x: %lld ms\n", static_cast<unsigned>(accent),
                    static_cast<long long>(taken));
        CHECK(dark == 0 && taken < 400 * slowdown); // generous, for a loaded machine
    }
    platform->desktop = {};
}

// Counts the paints of a widget.
class PaintCounter : public QProgressBar {
public:
    using QProgressBar::QProgressBar;
    int paints = 0;

protected:
    void paintEvent(QPaintEvent *event) override {
        ++paints;
        QProgressBar::paintEvent(event);
    }
};

static void testRanges() {
    const NtAdwaitaColors c = ntAdwaitaColors(false, false, QColor());
    QWidget window;
    window.resize(400, 300);
    auto *slider = new QSlider(Qt::Horizontal, &window);
    slider->setRange(0, 100);
    slider->setValue(50);
    slider->setGeometry(10, 10, 222, 22);
    auto *bar = new QProgressBar(&window);
    bar->setValue(50);
    bar->setGeometry(10, 50, 240, 20);
    window.show();
    settle();
    QImage picture = window.grab().toImage();
    CHECK(near(picture.pixelColor(60, 21), c.accent));    // before the thumb
    CHECK(near(picture.pixelColor(121, 21), c.onAccent)); // the thumb, in the middle
    CHECK(near(picture.pixelColor(190, 21), ntAdwaitaOver(c.controlHover, c.window)));
    CHECK(near(picture.pixelColor(30, 59), c.accent));
    CHECK(near(picture.pixelColor(180, 59), ntAdwaitaOver(c.control, c.window)));
    CHECK(near(picture.pixelColor(30, 52), c.window)); // a thin track

    // A press beyond the thumb moves it toward there.
    click(slider, QPoint(200, 11));
    CHECK(slider->value() > 50);
}

// A scroll bar has no buttons: its ends belong to the groove.
static void testScrollBar() {
    QScrollBar scroll(Qt::Vertical);
    scroll.setRange(0, 100);
    scroll.setPageStep(20);
    scroll.resize(14, 240);
    scroll.show();
    settle();
    CHECK(scroll.sizeHint().width() == 14);
    click(&scroll, QPoint(7, 236)); // below the handle: a page on
    CHECK(scroll.value() == 20);
    click(&scroll, QPoint(7, 236));
    CHECK(scroll.value() == 40);
    click(&scroll, QPoint(7, 3)); // above it: a page back
    CHECK(scroll.value() == 20);
}

static void testMenuAndTabs() {
    // A menu is shown in a window of the application.
    QWidget window;
    window.resize(500, 400);
    window.show();
    settle();
    QMenu menu(&window);
    QAction *first = menu.addAction("&Open");
    first->setShortcut(QKeySequence("Ctrl+O"));
    menu.addSeparator();
    QAction *second = menu.addAction("Checked");
    second->setCheckable(true);
    second->setChecked(true);
    QMenu *more = menu.addMenu("More");
    more->addAction("Inside");
    more->addAction("Second");
    more->addAction("Third");
    QAction *last = menu.addAction("Last");
    int triggered = 0;
    QObject::connect(first, &QAction::triggered, [&] { ++triggered; });
    menu.popup(window.mapToGlobal(QPoint(20, 20)));
    settle();
    CHECK(menu.isVisible() && menu.size() == menu.sizeHint());
    CHECK(menu.width() >= 160 && menu.width() < 400);
    CHECK(menu.height() == 4 * 32 + 9 + 2 * 5);
    const NtAdwaitaColors c = ntAdwaitaColors(false, false, QColor());
    const QImage shown = window.grab().toImage();
    const QRect place = menu.geometry();
    CHECK(near(shown.pixelColor(place.right() - 3, place.center().y() + 3), c.popover));
    CHECK(near(shown.pixelColor(place.left(), place.top()), c.window)); // a round corner
    // The entries stand in from the edge of the menu by more than the submenu overlaps it: the submenu stays open
    // while the pointer crosses that margin on its way there, and over the separator.
    const auto hover = [&](const QPoint &at) {
        QMouseEvent move(QEvent::MouseMove, QPointF(at), QPointF(menu.mapToGlobal(at)), Qt::NoButton, Qt::NoButton,
                         Qt::NoModifier);
        QCoreApplication::sendEvent(&menu, &move);
    };
    QAction *moreAction = more->menuAction();
    const QRect moreRect = menu.actionGeometry(moreAction);
    CHECK(moreRect.right() < menu.width() - 3);
    {
        QMouseEvent press(QEvent::MouseButtonPress, QPointF(moreRect.center()),
                          QPointF(menu.mapToGlobal(moreRect.center())), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(&menu, &press);
    }
    CHECK(more->isVisible());
    for (int x = moreRect.right() - 1; x < menu.width() - 2; ++x)
        hover(QPoint(x, moreRect.center().y()));
    CHECK(more->isVisible() && menu.activeAction() == moreAction);
    hover(QPoint(moreRect.center().x(), menu.actionGeometry(second).top() - 5)); // the separator
    CHECK(more->isVisible());
    // Across another entry towards the submenu, it stays open, as in Qt; moving away, or resting there, closes it.
    const auto pressMore = [&] {
        QMouseEvent press(QEvent::MouseButtonPress, QPointF(moreRect.center()),
                          QPointF(menu.mapToGlobal(moreRect.center())), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(&menu, &press);
    };
    const QRect lastRect = menu.actionGeometry(last);
    const QPoint from(moreRect.left() + 4, moreRect.bottom() - 1);
    const QPoint across(moreRect.left() + 34, lastRect.top() + 2);
    pressMore();
    CHECK(more->isVisible());
    hover(from);
    hover(across);
    CHECK(more->isVisible() && menu.activeAction() == moreAction);
    hover(across + QPoint(20, 1));
    CHECK(more->isVisible() && menu.activeAction() == moreAction);
    hover(across + QPoint(8, 1)); // back, away from it
    CHECK(!more->isVisible() && menu.activeAction() == last);
    pressMore();
    hover(from);
    hover(across);
    CHECK(more->isVisible());
    wait(1200); // it rests on the other entry
    CHECK(!more->isVisible() && menu.activeAction() == last);
    // Straight down to another entry closes it at once.
    pressMore();
    hover(moreRect.center());
    hover(lastRect.center());
    CHECK(!more->isVisible());
    hover(menu.actionGeometry(first).center());
    click(&menu, menu.actionGeometry(first).center());
    CHECK(triggered == 1);

    QTabBar tabs;
    tabs.addTab("One");
    tabs.addTab("Two");
    tabs.resize(tabs.sizeHint());
    tabs.show();
    settle();
    CHECK(tabs.height() == 38);
    click(&tabs, tabs.tabRect(1).center());
    CHECK(tabs.currentIndex() == 1);
    const QImage picture = tabs.grab().toImage();
    const QRect chosen = tabs.tabRect(1);
    CHECK(!near(picture.pixelColor(chosen.left() + 8, chosen.center().y()),
                picture.pixelColor(tabs.tabRect(0).left() + 8, chosen.center().y())));
}

// The bar of a task without an end keeps moving while it shows, and only then.
static void testBusyBar() {
    auto *platform = dynamic_cast<QOffscreenIntegration *>(QtPrivate::GuiAccess::integration());
    CHECK(platform != nullptr);
    if (!platform)
        return;
    PaintCounter bar;
    bar.setRange(0, 0);
    bar.resize(200, 20);
    bar.show();
    settle();
    bar.paints = 0;
    wait(300);
    CHECK(bar.paints > 3);
    bar.hide();
    wait(100);
    bar.paints = 0;
    wait(200);
    CHECK(bar.paints == 0);
    platform->desktop.animations = false;
    bar.show();
    wait(100);
    bar.paints = 0;
    wait(300);
    CHECK(bar.paints == 0);
    platform->desktop = {};
}

// Drawing a window full of controls must stay quick, with an accent that has to be shaded, too.
static void testDrawingCost() {
    auto *platform = dynamic_cast<QOffscreenIntegration *>(QtPrivate::GuiAccess::integration());
    CHECK(platform != nullptr);
    if (!platform)
        return;
    platform->desktop.accent = QColor(0xed, 0x5b, 0x00);
    QWidget window;
    auto *layout = new QGridLayout(&window);
    for (int i = 0; i < 20; ++i) {
        layout->addWidget(new QPushButton("Button"), i, 0);
        layout->addWidget(new QCheckBox("Check"), i, 1);
        layout->addWidget(new QSlider(Qt::Horizontal), i, 2);
        layout->addWidget(new QSpinBox, i, 3);
    }
    auto *dense = new QSlider(Qt::Horizontal); // a mark for each of a million values would take for ever
    dense->setRange(0, 1000000);
    dense->setTickInterval(1);
    dense->setTickPosition(QSlider::TicksBothSides);
    layout->addWidget(dense, 20, 0, 1, 4);
    window.resize(800, 800);
    window.show();
    settle();
    QElapsedTimer clock;
    clock.start();
    for (int i = 0; i < 10; ++i)
        window.grab();
    const qint64 taken = clock.elapsed();
    std::printf("10 pictures of 80 controls: %lld ms\n", static_cast<long long>(taken));
    CHECK(taken < 4000 * slowdown); // generous, for a loaded machine
    platform->desktop = {};
}

static void testContainers() {
    const NtAdwaitaColors c = ntAdwaitaColors(false, false, QColor());
    const QColor line = ntAdwaitaOver(c.hairline, c.window);
    QWidget window;
    window.resize(500, 300);
    auto *card = new QFrame(&window);
    card->setProperty("materialCard", "outlined");
    card->setGeometry(10, 10, 150, 80);
    auto *divider = new QFrame(&window);
    divider->setFrameShape(QFrame::HLine);
    divider->setGeometry(10, 100, 150, 9);
    auto *box = new QGroupBox("Title", &window);
    box->setGeometry(180, 10, 150, 100);
    auto *list = new QListWidget(&window);
    list->addItems({"One", "Two"});
    list->setCurrentRow(0);
    list->setGeometry(10, 130, 150, 100);
    auto *sidebar = new QListWidget(&window);
    sidebar->setProperty("materialList", "navigationDrawer");
    sidebar->addItems({"One", "Two"});
    sidebar->setCurrentRow(0);
    sidebar->setGeometry(180, 130, 150, 100);
    window.show();
    settle();
    const QImage picture = window.grab().toImage();
    CHECK(near(picture.pixelColor(80, 50), c.card));
    CHECK(near(picture.pixelColor(10, 10), c.window)); // a round corner
    CHECK(near(picture.pixelColor(80, 104), line));
    CHECK(near(picture.pixelColor(80, 101), c.window)); // the line is thin
    CHECK(near(picture.pixelColor(255, 70), c.card));   // the card of the group box
    CHECK(near(picture.pixelColor(320, 14), c.window)); // and its title above it
    const QColor tinted = ntAdwaitaOver(c.selection, c.card);
    const QRect first = list->visualItemRect(list->item(0));
    const QPoint inList = list->viewport()->mapTo(&window, QPoint(first.right() - 4, first.center().y()));
    CHECK(near(picture.pixelColor(inList), tinted));
    const QRect row = sidebar->visualItemRect(sidebar->item(0));
    const QPoint edge = sidebar->viewport()->mapTo(&window, QPoint(row.left() + 1, row.center().y()));
    CHECK(near(picture.pixelColor(edge), c.sidebar)); // the row of a sidebar keeps off the edges
    CHECK(near(picture.pixelColor(edge + QPoint(row.width() - 12, 0)), ntAdwaitaOver(c.selection, c.sidebar)));

    // A checkable group box is switched by a click on its title.
    box->setCheckable(true);
    box->setChecked(true);
    settle();
    click(box, QPoint(9, 9));
    CHECK(!box->isChecked());
}

// A sidebar has a surface of its own without a box, and rows as high as a control, whether it is a list widget or a
// view of a model.
static void testSidebar() {
    const NtAdwaitaColors c = ntAdwaitaColors(false, false, QColor());
    QStringListModel model(QStringList{"One", "Two", "Three"});
    for (const auto &[density, height] :
         {std::pair<const char *, int>{"compact", 28}, {"default", 34}, {"touch", 44}}) {
        qApp->setProperty("ntDensity", density);
        QListWidget widget;
        widget.setProperty("materialList", "navigationDrawer");
        widget.addItems(model.stringList());
        QListView view;
        view.setProperty("materialList", "navigationDrawer");
        view.setModel(&model);
        // How each of the two is asked about its rows: a QListWidget of Nt has no model behind it.
        const auto check = [&, height = height](QAbstractItemView *list, const std::function<QRect(int)> &rowRect,
                                                const std::function<void(int)> &choose,
                                                const std::function<int()> &chosenRow) {
            list->resize(180, 220);
            choose(1);
            list->show();
            settle();
            const QRect first = rowRect(0);
            const QRect second = rowRect(1);
            CHECK(first.height() == height + 2 && second.top() - first.top() == height + 2);
            const QImage picture = list->grab().toImage();
            CHECK(near(picture.pixelColor(90, 200), c.sidebar));
            CHECK(near(picture.pixelColor(0, 200), c.sidebar)); // no line at the left
            CHECK(near(picture.pixelColor(179, 200), ntAdwaitaOver(c.hairline, c.sidebar)));
            const QPoint tinted = list->viewport()->mapTo(list, QPoint(second.right() - 12, second.center().y()));
            CHECK(near(picture.pixelColor(tinted), ntAdwaitaOver(c.selection, c.sidebar)));
            // A click lands on the row that is drawn there.
            click(list->viewport(), rowRect(2).center());
            CHECK(chosenRow() == 2);
        };
        check(
            &widget, [&](int row) { return widget.visualItemRect(widget.item(row)); },
            [&](int row) { widget.setCurrentRow(row); }, [&] { return widget.currentRow(); });
        check(
            &view, [&](int row) { return view.visualRect(model.index(row, 0)); },
            [&](int row) { view.setCurrentIndex(model.index(row, 0)); }, [&] { return view.currentIndex().row(); });
    }
    qApp->setProperty("ntDensity", QVariant());
    // An ordinary list keeps its close rows and its box.
    QListWidget ordinary;
    ordinary.addItems(model.stringList());
    ordinary.resize(180, 220);
    ordinary.show();
    settle();
    CHECK(ordinary.visualItemRect(ordinary.item(0)).height() < 28);
    CHECK(near(ordinary.grab().toImage().pixelColor(90, 200), c.card));
}

// Selections of trees and tables are a tint with the ordinary text, and their headers are flat.
static void testItemViews() {
    const NtAdwaitaColors c = ntAdwaitaColors(false, false, QColor());
    const QColor tinted = ntAdwaitaOver(c.selection, c.card);

    QTreeWidget tree;
    tree.setHeaderLabels({"Name", "Kind"});
    auto *top = new QTreeWidgetItem(&tree, QStringList{"Fruit", "Group"});
    new QTreeWidgetItem(top, QStringList{"First", "Item"});
    tree.setSelectionBehavior(QAbstractItemView::SelectRows);
    tree.resize(300, 150);
    tree.show();
    tree.setCurrentItem(top);
    settle();
    const QRect row = tree.visualItemRect(top);
    const QImage picture = tree.grab().toImage();
    // The row is tinted from its left edge, under the arrow too, and no more than once.
    const QPoint start = tree.viewport()->mapTo(&tree, QPoint(2, row.top() + 3));
    const QPoint end = tree.viewport()->mapTo(&tree, QPoint(250, row.top() + 3));
    CHECK(near(picture.pixelColor(start), tinted));
    CHECK(near(picture.pixelColor(end), tinted));
    const QWidget *header = tree.header();
    const QPoint head = header->mapTo(&tree, QPoint(header->width() - 20, 3));
    CHECK(near(picture.pixelColor(head), c.card));
    CHECK(near(picture.pixelColor(head.x(), header->mapTo(&tree, QPoint(0, header->height() - 1)).y()),
               ntAdwaitaOver(c.hairline, c.card)));

    QStandardItemModel model(2, 2);
    for (int r = 0; r < 2; ++r)
        for (int col = 0; col < 2; ++col)
            model.setItem(r, col, new QStandardItem("x"));
    QTableView view;
    view.setModel(&model);
    view.resize(300, 150);
    view.show();
    view.setCurrentIndex(model.index(1, 1));
    settle();
    const QRect cell = view.visualRect(model.index(1, 1));
    CHECK(near(view.grab().toImage().pixelColor(view.viewport()->mapTo(&view, cell.topLeft() + QPoint(4, 4))), tinted));

    QTableWidget table(2, 2);
    for (int r = 0; r < 2; ++r)
        for (int col = 0; col < 2; ++col)
            table.setItem(r, col, new QTableWidgetItem("x"));
    table.resize(300, 150);
    table.show();
    table.setCurrentCell(1, 1);
    settle();
    const QRect chosen = table.visualItemRect(table.item(1, 1));
    CHECK(near(table.grab().toImage().pixelColor(table.viewport()->mapTo(&table, chosen.topLeft() + QPoint(4, 4))),
               tinted));
    // The lines of the grid are hairlines.
    const QRect other = table.visualItemRect(table.item(0, 0));
    CHECK(near(
        table.grab().toImage().pixelColor(table.viewport()->mapTo(&table, QPoint(other.left() + 20, other.bottom()))),
        ntAdwaitaOver(c.hairline, c.card)));
    // A click on a section of a header still reaches it.
    int clicked = -1;
    QObject::connect(table.horizontalHeader(), &QHeaderView::sectionClicked, [&](int section) { clicked = section; });
    const QHeaderView *columns = table.horizontalHeader();
    click(table.horizontalHeader(),
          QPoint(columns->sectionViewportPosition(1) + columns->sectionSize(1) / 2, columns->height() / 2));
    CHECK(clicked == 1);
}

// A raised or sunken frame has one hairline all round, where the two shades of a bevel would leave edges that cannot be
// seen; a plain one keeps its own. A scroll bar, which has no buttons, asks for no room for long ones.
static void testBevelsAndScrollBarSize() {
    const NtAdwaitaColors c = ntAdwaitaColors(false, false, QColor());
    const QColor line = ntAdwaitaOver(c.hairline, c.window);
    for (const auto shape : {QFrame::Panel, QFrame::Box}) {
        for (const auto shadow : {QFrame::Raised, QFrame::Sunken}) {
            QWidget window;
            window.resize(120, 80);
            auto *frame = new QFrame(&window);
            frame->setFrameShape(shape);
            frame->setFrameShadow(shadow);
            frame->setGeometry(10, 10, 100, 60);
            window.show();
            settle();
            const QImage picture = window.grab().toImage();
            for (const QPoint &edge : {QPoint(60, 10), QPoint(60, 69), QPoint(10, 40), QPoint(109, 40)})
                CHECK(near(picture.pixelColor(edge), line));
            CHECK(near(picture.pixelColor(60, 40), c.window));
        }
    }
    QFrame plain;
    plain.setFrameStyle(static_cast<int>(QFrame::Box) | static_cast<int>(QFrame::Plain));
    plain.resize(60, 40);
    plain.show();
    settle();
    CHECK(near(plain.grab().toImage().pixelColor(30, 0), c.text));

    QScrollBar bar(Qt::Vertical);
    CHECK(bar.sizeHint() == QSize(14, 2 * 14 + 26));
    CHECK(bar.minimumSizeHint().height() <= 54);
}

// A search field has a magnifier in front of its text.
static void testSearchField() {
    const NtAdwaitaColors c = ntAdwaitaColors(false, false, QColor());
    QWidget window;
    window.resize(200, 100);
    // The first widget to take the focus shows a text cursor: a button does, so that the fields do not.
    auto *first = new QPushButton(&window);
    first->setGeometry(190, 0, 10, 10);
    auto *plain = new QLineEdit(&window);
    plain->setGeometry(10, 10, 170, 34);
    auto *search = new QLineEdit(&window);
    search->setProperty("materialTextField", "search");
    search->setGeometry(10, 54, 170, 34);
    window.show();
    settle();
    CHECK(search->sizeHint().width() == plain->sizeHint().width() + 22);
    const QImage picture = window.grab().toImage();
    // The magnifier is dark on the field, in the part in front of the text, and only in the search field.
    const QColor field = ntAdwaitaOver(c.field, c.window);
    const auto inked = [&](const QRect &area) {
        for (int y = area.top(); y <= area.bottom(); ++y)
            for (int x = area.left(); x <= area.right(); ++x)
                if (ntAdwaitaContrast(picture.pixelColor(x, y), field) > 1.8)
                    return true;
        return false;
    };
    CHECK(inked(QRect(20, 54 + 6, 18, 22)));
    CHECK(!inked(QRect(20, 10 + 6, 18, 22)));

    // The text starts after it: a click just inside the start of the text puts the cursor before the first letter.
    search->setText("abc");
    plain->setText("abc");
    settle();
    CHECK(search->textMargins().left() == 0);
    click(search, QPoint(10 + 22 + 2, 17));
    CHECK(search->cursorPosition() == 0);
    // And the same click in a field without a magnifier is among the letters.
    click(plain, QPoint(10 + 22 + 2, 17));
    CHECK(plain->cursorPosition() >= 1);
}

// With animations off, the bar of a busy task is dashes from end to end, which do not read as progress.
static void testRestingBusyBar() {
    auto *platform = dynamic_cast<QOffscreenIntegration *>(QtPrivate::GuiAccess::integration());
    CHECK(platform != nullptr);
    if (!platform)
        return;
    platform->desktop.animations = false;
    const NtAdwaitaColors c = ntAdwaitaColors(false, false, QColor());
    QProgressBar bar;
    bar.setRange(0, 0);
    bar.resize(200, 20);
    bar.show();
    settle();
    const QImage picture = bar.grab().toImage();
    for (const int x : {5, 105, 185})
        CHECK(near(picture.pixelColor(x, 9), c.accent));
    CHECK(!near(picture.pixelColor(15, 9), c.accent));
    platform->desktop = {};
}

static void testMotion() {
    auto *platform = dynamic_cast<QOffscreenIntegration *>(QtPrivate::GuiAccess::integration());
    auto *style = dynamic_cast<QNtAdwaitaStyle *>(QApplication::style());
    CHECK(platform && style);
    if (!platform || !style)
        return;
    QtPrivate::motionSlowdown = 8; // so that a loaded machine does not miss the way there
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
    CHECK(highest <= 1.001); // calm: it does not pass its mark

    // Expressive motion does.
    qApp->setProperty("ntMotion", "expressive");
    style->switchPosition(&toggle, false);
    double lowest = 1;
    for (int i = 0; i < 60; ++i) {
        wait(40);
        lowest = std::min(lowest, style->switchPosition(&toggle, false));
    }
    CHECK(lowest < -0.02);
    qApp->setProperty("ntMotion", QVariant());

    platform->desktop.animations = false;
    CHECK(style->switchPosition(&toggle, true) == 1 && style->switchPosition(&toggle, false) == 0);
    platform->desktop.animations = true;
    platform->desktop.reducedMotion = true;
    CHECK(style->switchPosition(&toggle, true) == 1);
    platform->desktop = {};
    QtPrivate::motionSlowdown = 1;
}

int main(int argc, char *argv[]) {
    const bool probe = argc > 1 && QByteArray(argv[1]) == "style-probe";
    if (const QByteArray before = qgetenv("NT_TEST_STYLE_BEFORE"); probe && !before.isEmpty())
        QApplication::setStyle(QString::fromUtf8(before));
    QApplication app(argc, argv);
    if (probe) {
        printStyles();
        return 0;
    }
    testContrast();
    testAccents();
    testColors();
    testPalette();
    testMetricsAndType();
    testFactory();
    testDesktopNames();
    testUserStyle();
    testSizes();
    testDrawing();
    testFramelessField();
    testSpinBox();
    testCost();
    testRanges();
    testScrollBar();
    testMenuAndTabs();
    testBusyBar();
    testDrawingCost();
    testContainers();
    testSidebar();
    testSearchField();
    testItemViews();
    testBevelsAndScrollBarSize();
    testRestingBusyBar();
    testMotion();
    std::printf(g_failures ? "FAILED\n" : "all NtAdwaita tests passed\n");
    return g_failures ? 1 : 0;
}
