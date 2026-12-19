// MIT License - see LICENSE
//
// Nt Virtual Keyboard on Zephyr, checked on an emulated board: a tap on a field shows the keys at the bottom of the
// RAM display of src/ram_display.c, the window gets shorter above them, taps on the keys through Zephyr's input
// subsystem type into the field, and the hide key gives the window its place back. Prints
// "Nt GUI on Zephyr: PASS" when every check passes. Built in place of src/main.cpp with keyboard.conf.
#include "qvirtualkeyboardpanel_p.h"
#include "qvirtualkeyboardplatforminputcontext_p.h"
#include "qwindow_p.h"
#include "ram_display.h"

#include <QtCore/QElapsedTimer>
#include <QtGui/QGuiApplication>
#include <QtGui/QInputMethod>
#include <QtGui/QScreen>
#include <QtVirtualKeyboard/QVirtualKeyboardInputContext>
#include <QtWidgets/QApplication>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>
#include <QtWidgets/QWidget>

#include <zephyr/input/input.h>
#include <zephyr/kernel.h>

#include <cstdio>
#include <cstdlib>
#include <functional>

namespace {

int g_failures = 0;

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

using QtVirtualKeyboardPrivate::KeyKind;
using QtVirtualKeyboardPrivate::Panel;
using QtVirtualKeyboardPrivate::PlatformInputContext;

void settleFor(int ms) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms) {
        QCoreApplication::processEvents();
        k_msleep(2);
    }
}

// Runs the event loop until `done` is true, or two seconds have passed; returns `done`.
bool settle(const std::function<bool()> &done) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 2000) {
        QCoreApplication::processEvents();
        if (done())
            return true;
        k_msleep(2);
    }
    return done();
}

struct Rgb {
    int r, g, b;
};

Rgb pixel(int x, int y) {
    const unsigned p = nt_ram_display_pixel(x, y);
    return Rgb{static_cast<int>((p >> 11) & 0x1fU) * 255 / 31, static_cast<int>((p >> 5) & 0x3fU) * 255 / 63,
               static_cast<int>(p & 0x1fU) * 255 / 31};
}

bool near(const Rgb &a, const Rgb &b, int tolerance = 12) {
    return std::abs(a.r - b.r) <= tolerance && std::abs(a.g - b.g) <= tolerance && std::abs(a.b - b.b) <= tolerance;
}

// A tap at a point of the screen (at 200 percent, two pixels of the display to one of the screen).
void tap(const QPointF &screenPoint) {
    const QPoint at = (screenPoint * 2).toPoint();
    input_report_abs(nullptr, INPUT_ABS_X, at.x(), false, K_FOREVER);
    input_report_abs(nullptr, INPUT_ABS_Y, at.y(), false, K_FOREVER);
    input_report_key(nullptr, INPUT_BTN_TOUCH, 1, true, K_FOREVER);
    settleFor(30);
    input_report_key(nullptr, INPUT_BTN_TOUCH, 0, true, K_FOREVER);
    settleFor(30);
}

void tapWidget(const QWidget *w) { tap(QPointF(w->mapToGlobal(w->rect().center()))); }

void tapKey(const Panel *panel, const QRectF &key) {
    CHECK(key.isValid());
    tap(key.center() + QPointF(panel->geometry().topLeft()));
}

} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    CHECK(QGuiApplication::platformName() == QLatin1String("zephyr"));
    const QRect screen(0, 0, 320, 240);
    CHECK(QGuiApplication::primaryScreen()->geometry() == screen);

    // Nt Virtual Keyboard is the input method without QT_IM_MODULE.
    auto *platform = static_cast<PlatformInputContext *>(QtPrivate::GuiAccess::inputContext());
    CHECK(platform != nullptr && QVirtualKeyboardInputContext::instance() != nullptr);
    if (!platform) {
        std::printf("Nt GUI on Zephyr: FAIL (no keyboard)\n");
        return 0;
    }

    // A window of blue with a button at the top and a field at the bottom; the button has the focus.
    QWidget window;
    QPalette blue = window.palette();
    blue.setColor(QPalette::Window, QColor(0, 0, 255));
    window.setPalette(blue);
    window.setAutoFillBackground(true);
    auto *layout = new QVBoxLayout(&window);
    auto *button = new QPushButton(QStringLiteral("Press"));
    auto *field = new QLineEdit;
    layout->addWidget(button);
    layout->addStretch();
    layout->addWidget(field);
    window.show();
    settle([] { return near(pixel(2, 470), Rgb{0, 0, 255}); });
    CHECK(window.geometry() == screen);
    CHECK(!QGuiApplication::inputMethod()->isVisible());

    // A tap on the field shows the keys at the bottom of the display, and the window is shorter above them.
    tapWidget(field);
    CHECK(settle([&] { return field->hasFocus() && platform->panel() && platform->panel()->isVisible(); }));
    Panel *panel = platform->panel();
    if (!panel) {
        std::printf("Nt GUI on Zephyr: FAIL (%d failures)\n", g_failures + 1);
        return 0;
    }
    const QRect keys = panel->geometry();
    CHECK(keys.width() == 320 && keys.bottom() == 239 && keys.height() >= 4 * 28);
    CHECK(settle([&] { return window.geometry().bottom() < keys.top(); }));
    CHECK(window.geometry().top() == 0);
    CHECK(field->mapToGlobal(QPoint(0, field->height())).y() <= keys.top());
    settle([] { return near(pixel(1, 478), Rgb{0x20, 0x21, 0x24}); });
    CHECK(near(pixel(1, 478), Rgb{0x20, 0x21, 0x24}));
    CHECK(QGuiApplication::focusWindow() == window.windowHandle());

    // Taps on the keys type into the field, with a capital at the start.
    tapKey(panel, panel->keyRect(QStringLiteral("h")));
    tapKey(panel, panel->keyRect(QStringLiteral("i")));
    tapKey(panel, panel->keyRect(KeyKind::Space));
    tapKey(panel, panel->keyRect(KeyKind::Backspace));
    CHECK(settle([&] { return field->text() == QLatin1String("Hi"); }));

    // The digits page, and back.
    tapKey(panel, panel->keyRect(KeyKind::Symbols));
    tapKey(panel, panel->keyRect(QStringLiteral("7")));
    tapKey(panel, panel->keyRect(KeyKind::Letters));
    CHECK(settle([&] { return field->text() == QLatin1String("Hi7"); }));
    CHECK(panel->keyRect(QStringLiteral("q")).isValid());

    // The hide key hides the keys and gives the window the whole screen again.
    tapKey(panel, panel->keyRect(KeyKind::Hide));
    CHECK(settle([&] { return !panel->isVisible() && window.geometry() == screen; }));
    CHECK(settle([] { return near(pixel(2, 470), Rgb{0, 0, 255}); }));
    CHECK(field->hasFocus());

    // A tap on the button, which takes no text, leaves them hidden; a tap on the field shows them again.
    tapWidget(field);
    CHECK(settle([&] { return panel->isVisible(); }));
    tapWidget(button);
    CHECK(settle([&] { return !panel->isVisible() && window.geometry() == screen; }));

    const nt_ram_display_stats stats = nt_ram_display_take_stats();
    CHECK(stats.errors == 0);
    std::printf("Nt GUI on Zephyr: %s (%d failures)\n", g_failures == 0 ? "PASS" : "FAIL", g_failures);
    return 0;
}
