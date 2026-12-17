// MIT License - see LICENSE
//
// Nt GUI on Zephyr, checked on an emulated board: widgets on the RAM display of src/ram_display.c, at 200 percent,
// touched, typed on and clicked through Zephyr's input subsystem, and a dialog over them. Prints
// "Nt GUI on Zephyr: PASS" when every check passes.
#include "ram_display.h"

#include <QtCore/QElapsedTimer>
#include <QtGui/QGuiApplication>
#include <QtGui/QScreen>
#include <QtWidgets/QApplication>
#include <QtWidgets/QDialog>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>
#include <QtWidgets/QWidget>

#include <zephyr/input/input.h>
#include <zephyr/kernel.h>

#include <cstdio>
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

// Runs the event loop until `done` is true, or two seconds have passed; returns `done`.
bool settle(const std::function<bool()> &done = [] { return false; }, int ms = 300) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < (done ? 2000 : ms)) {
        QCoreApplication::processEvents();
        if (done && done())
            return true;
        k_msleep(2);
    }
    return done && done();
}

void settleFor(int ms) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms) {
        QCoreApplication::processEvents();
        k_msleep(2);
    }
}

struct Rgb {
    int r, g, b;
};

// The pixel of the display at x, y (in its pixels), as 8-bit components.
Rgb pixel(int x, int y) {
    const unsigned p = nt_ram_display_pixel(x, y);
    return Rgb{static_cast<int>((p >> 11) & 0x1fU) * 255 / 31, static_cast<int>((p >> 5) & 0x3fU) * 255 / 63,
               static_cast<int>(p & 0x1fU) * 255 / 31};
}

bool near(const Rgb &a, const Rgb &b, int tolerance = 12) {
    return std::abs(a.r - b.r) <= tolerance && std::abs(a.g - b.g) <= tolerance && std::abs(a.b - b.b) <= tolerance;
}

// The point of the display (in its pixels) at the centre of a widget.
QPoint displayPoint(const QWidget *w) {
    const QPoint global = w->mapToGlobal(w->rect().center());
    return global * 2;
}

void touch(const QPoint &at, bool down) {
    if (down) {
        input_report_abs(nullptr, INPUT_ABS_X, at.x(), false, K_FOREVER);
        input_report_abs(nullptr, INPUT_ABS_Y, at.y(), false, K_FOREVER);
    }
    input_report_key(nullptr, INPUT_BTN_TOUCH, down ? 1 : 0, true, K_FOREVER);
}

void tap(const QPoint &at) {
    touch(at, true);
    settleFor(30);
    touch(at, false);
    settleFor(30);
}

void key(int code, bool down) { input_report_key(nullptr, static_cast<uint16_t>(code), down ? 1 : 0, true, K_FOREVER); }

void type(int code) {
    key(code, true);
    key(code, false);
}

} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    CHECK(QGuiApplication::platformName() == QLatin1String("zephyr"));
    QScreen *screen = QGuiApplication::primaryScreen();
    CHECK(screen && screen->geometry() == QRect(0, 0, 320, 240));
    CHECK(screen && screen->devicePixelRatio() == 2.0);

    // A window of blue, with a button and a field; it fills the screen.
    QWidget window;
    QPalette blue = window.palette();
    blue.setColor(QPalette::Window, QColor(0, 0, 255));
    window.setPalette(blue);
    window.setAutoFillBackground(true);
    auto *layout = new QVBoxLayout(&window);
    auto *button = new QPushButton(QStringLiteral("Press"));
    auto *field = new QLineEdit;
    layout->addWidget(button);
    layout->addWidget(field);
    layout->addStretch();
    int clicks = 0;
    QObject::connect(button, &QPushButton::clicked, [&clicks] { ++clicks; });
    window.show();
    settle([&] { return near(pixel(2, 470), Rgb{0, 0, 255}); });
    CHECK(window.geometry() == QRect(0, 0, 320, 240));
    CHECK(near(pixel(2, 470), Rgb{0, 0, 255}));
    CHECK(near(pixel(637, 2), Rgb{0, 0, 255}));
    nt_ram_display_stats stats = nt_ram_display_take_stats();
    CHECK(stats.errors == 0);

    // Only what changed is written again: the button.
    settleFor(100);
    nt_ram_display_take_stats();
    button->update();
    settleFor(100);
    stats = nt_ram_display_take_stats();
    CHECK(stats.writes > 0);
    CHECK(stats.pixels > 0 && stats.pixels < 640U * 480U / 2);

    // A tap on the button clicks it.
    tap(displayPoint(button));
    CHECK(settle([&] { return clicks == 1; }));

    // A tap on the field gives it the focus, and the keys type into it, with Shift.
    tap(displayPoint(field));
    CHECK(settle([&] { return field->hasFocus(); }));
    type(INPUT_KEY_A);
    key(INPUT_KEY_LEFTSHIFT, true);
    type(INPUT_KEY_B);
    key(INPUT_KEY_LEFTSHIFT, false);
    type(INPUT_KEY_1);
    CHECK(settle([&] { return field->text() == QLatin1String("aB1"); }));
    type(INPUT_KEY_BACKSPACE);
    CHECK(settle([&] { return field->text() == QLatin1String("aB"); }));

    // A mouse: the pointer starts in the middle of the screen and moves by what the device reports.
    const QPoint target = button->mapToGlobal(button->rect().center());
    const QPoint from(160, 120);
    input_report_rel(nullptr, INPUT_REL_X, (target.x() - from.x()) * 2, false, K_FOREVER);
    input_report_rel(nullptr, INPUT_REL_Y, (target.y() - from.y()) * 2, true, K_FOREVER);
    input_report_key(nullptr, INPUT_BTN_LEFT, 1, true, K_FOREVER);
    input_report_key(nullptr, INPUT_BTN_LEFT, 0, true, K_FOREVER);
    CHECK(settle([&] { return clicks == 2; }));

    // A dialog keeps its size, centred, and what is below it is dimmed.
    QDialog dialog(&window);
    QPalette white = dialog.palette();
    white.setColor(QPalette::Window, QColor(255, 255, 255));
    dialog.setPalette(white);
    dialog.setAutoFillBackground(true);
    dialog.resize(200, 100);
    dialog.open(); // modal
    settle([&] { return pixel(2, 470).b < 200; });
    const QRect placed = dialog.geometry();
    CHECK(placed.width() == 272 && placed.height() == 100);
    CHECK(placed.center().x() >= 159 && placed.center().x() <= 160);
    CHECK(placed.center().y() >= 119 && placed.center().y() <= 120);
    CHECK(near(pixel(2, 470), Rgb{0, 0, 174}, 16));
    CHECK(near(pixel(320, 240), Rgb{255, 255, 255}));
    // A tap beside a modal dialog does not reach the window below.
    tap(displayPoint(button));
    settleFor(100);
    CHECK(clicks == 2);
    dialog.hide();
    settle([&] { return near(pixel(2, 470), Rgb{0, 0, 255}); });
    CHECK(near(pixel(2, 470), Rgb{0, 0, 255}));
    CHECK(near(pixel(320, 240), Rgb{0, 0, 255}) || !near(pixel(320, 240), Rgb{255, 255, 255}));
    tap(displayPoint(button));
    CHECK(settle([&] { return clicks == 3; }));

    // A dialog that is not modal lets a tap beside it through to the window below.
    QDialog tool(&window);
    tool.resize(200, 100);
    tool.show();
    settle([&] { return pixel(2, 470).b < 200; });
    CHECK(!tool.isModal());
    tap(displayPoint(button));
    CHECK(settle([&] { return clicks == 4; }));
    CHECK(tool.isVisible());
    tool.hide();
    settle([&] { return near(pixel(2, 470), Rgb{0, 0, 255}); });

    stats = nt_ram_display_take_stats();
    CHECK(stats.errors == 0);
    std::printf("Nt GUI on Zephyr: %s (%d failures)\n", g_failures == 0 ? "PASS" : "FAIL", g_failures);
    return 0;
}
