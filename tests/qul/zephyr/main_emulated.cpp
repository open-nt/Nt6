// MIT License - see LICENSE
//
// Nt Quick Ultralite on Zephyr, checked on an emulated board: the compiled main.qml draws on the RAM display of the
// Nt GUI test (tests/zephyr/gui/src/ram_display.c), is touched through the input subsystem, and the test reads back
// what the display got. Prints "Nt Quick Ultralite on Zephyr: PASS" when every check passes.
#include "main.h"
#include "ram_display.h"

#include <qul/application.h>
#include <qul/qul.h>

#include <zephyr/input/input.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include <cstdlib>

namespace {

int g_failures = 0;

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            printk("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                     \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

Qul::Application *g_app = nullptr;

// Runs the engine for `ms` milliseconds of the kernel's time; returns how many times it ran.
int run(int ms) {
    const int64_t end = k_uptime_get() + ms;
    int updates = 0;
    while (k_uptime_get() < end) {
        g_app->update();
        ++updates;
        k_msleep(5);
    }
    return updates;
}

// Whether the RGB565 pixel at x, y is the colour 0xRRGGBB, give or take a step of RGB565 in each channel; says
// which it is when it is not, unless `quiet`.
bool pixelIs(int x, int y, uint32_t rgb, bool quiet = false) {
    const uint16_t p = nt_ram_display_pixel(x, y);
    const int r = (p >> 11) & 0x1f;
    const int g = (p >> 5) & 0x3f;
    const int b = p & 0x1f;
    const bool ok = std::abs(r - int((rgb >> 19) & 0x1f)) <= 1 && std::abs(g - int((rgb >> 10) & 0x3f)) <= 1 &&
                    std::abs(b - int((rgb >> 3) & 0x1f)) <= 1;
    if (!ok && !quiet)
        printk("pixel %d,%d is %04x, not #%06x\n", x, y, p, rgb);
    return ok;
}

void touch(int x, int y, bool down) {
    if (down) {
        input_report_abs(nullptr, INPUT_ABS_X, x, false, K_FOREVER);
        input_report_abs(nullptr, INPUT_ABS_Y, y, false, K_FOREVER);
    }
    input_report_key(nullptr, INPUT_BTN_TOUCH, down ? 1 : 0, true, K_FOREVER);
    // The input thread, at the lowest priority, hands the report to the platform while this thread sleeps.
    k_msleep(1);
}

constexpr uint32_t background = 0x202830;
constexpr uint32_t steelblue = 0x4682b4;
constexpr uint32_t orange = 0xffa500;
// A point of the button (360 x 160, centred on the 720 x 1280 screen) away from its text and corners.
constexpr int buttonX = 200;
constexpr int buttonY = 640;

} // namespace

int main() {
    Qul::initHardware();
    Qul::initPlatform();
    static Qul::Application app;
    static struct ::main item;
    g_app = &app;
    app.setRootItem(&item);

    // The first frame.
    run(300);
    const nt_ram_display_stats first = nt_ram_display_take_stats();
    CHECK(first.writes > 0);
    CHECK(first.errors == 0);
    CHECK(pixelIs(10, 10, background));
    CHECK(pixelIs(buttonX, buttonY, steelblue));
    // The title, baked from Noto Sans by ntqmltocpp, covers some of the background above the button.
    int inked = 0;
    for (int y = 80; y < 150; ++y) {
        for (int x = 0; x < 720; x += 2) {
            if (!pixelIs(x, y, background, true))
                ++inked;
        }
    }
    printk("title pixels %d\n", inked);
    CHECK(inked > 200);
    // The repeater's first bar, and the timer.
    CHECK(pixelIs(70, 920, 0x00cc66));
    // The emulator's speed is not the kit's: the count is for comparing builds, not a measure of the RT1170.
    printk("updates in a second, with the bar animating: %d\n", run(1000));
    const int ticks = item.ticks.value();
    printk("ticks %d\n", ticks);
    CHECK(ticks >= 5 && ticks <= 16);

    // A press turns the button orange, and a click on it sets the ticks back to zero.
    touch(360, 640, true);
    run(100);
    CHECK(pixelIs(buttonX, buttonY, orange));
    touch(360, 640, false);
    run(50);
    printk("ticks after the click %d\n", item.ticks.value());
    CHECK(item.ticks.value() <= 1);
    CHECK(pixelIs(buttonX, buttonY, steelblue));
    const nt_ram_display_stats later = nt_ram_display_take_stats();
    CHECK(later.errors == 0);
    CHECK(later.writes > 0);

    printk("Nt Quick Ultralite on Zephyr: %s\n", g_failures == 0 ? "PASS" : "FAIL");
    return 0;
}
