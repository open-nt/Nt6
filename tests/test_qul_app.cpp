// MIT License - see LICENSE
//
// End to end test of Nt Quick Ultralite: qul_add_target() compiles tests/qul/app/AppScreen.qml with ntqmltocpp, and
// this program runs the result on the headless platform, touches it and checks its properties and its pixels.
#include "AppScreen.h"
#include "counter.h"

#include <platform/headless.h>
#include <qul/application.h>
#include <qul/qul.h>

#include <cstdio>
#include <cstring>

namespace Headless = Qul::Platform::Headless;

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

int main(int argc, char **argv) {
    Headless::setScreen(320, 240);
    Qul::initHardware();
    Qul::initPlatform();
    static Qul::Application app;
    static AppScreen screen;
    app.setRootItem(&screen);
    Headless::processEvents();

    // The first frame: the background, the steel blue box with its white border.
    CHECK(Headless::pixel(5, 5) == 0xff202830u);
    CHECK(Headless::pixel(30, 40) == 0xff4682b4u);
    CHECK(Headless::pixel(119, 50) == 0xffffffffu);
    // The Column laid the repeater's three bars out one under another: 12 high, 4 apart.
    CHECK(Headless::pixel(152, 22) != 0xff202830u);
    CHECK(Headless::pixel(152, 34) == 0xff202830u);
    CHECK(Headless::pixel(152, 38) != 0xff202830u);
    CHECK(Headless::pixel(152, 54) != 0xff202830u);
    CHECK(Headless::pixel(195, 22) == 0xff202830u); // The first bar is 40 wide.
    CHECK(Headless::pixel(195, 54) != 0xff202830u); // The third, 80.
    // The Column is as large as its three bars and the gaps between them.
    CHECK(screen.bars.width.value() == 80.0);
    CHECK(screen.bars.height.value() == 44.0);
    CHECK(screen.label.value() == "Count: 0");

    // A press turns the box orange; the click bumps the counter and calls the C++ singleton.
    Headless::touch(30, 40, true);
    CHECK(Headless::pixel(30, 40) == 0xffffa500u);
    Headless::touch(30, 40, false);
    CHECK(Headless::pixel(30, 40) == 0xff4682b4u);
    CHECK(screen.counter.value() == 1);
    CHECK(screen.label.value() == "Count: 1");
    CHECK(Counter::instance().value.value() == 5);
    CHECK(screen.fromCpp.value() == 5);
    CHECK(screen.tenTotal.value() == 0);

    // A second click takes the singleton to ten, whose signal QML handles with Connections.
    Headless::touch(30, 40, true);
    Headless::touch(30, 40, false);
    CHECK(Counter::instance().value.value() == 10);
    CHECK(screen.tenTotal.value() == 10);
    CHECK(screen.counter.value() == 2);

    // The timer brings the counter to 3; the state "big" grows the box; bumped() moves it, with its Behavior.
    Headless::advance(1600);
    CHECK(screen.counter.value() == 3);
    CHECK(screen.state.value() == "big");
    CHECK(screen.box.height.value() == 80.0);
    CHECK(screen.box.x.value() == 40.0);
    CHECK(Headless::pixel(60, 90) == 0xff4682b4u);
    // The infinite NumberAnimation on the bar's width is somewhere between its ends.
    CHECK(screen.bar.width.value() > 10.0 && screen.bar.width.value() < 300.0);
    CHECK(Headless::pixel(5, 205) == 0xffff0000u);

    // The model in C++: a bar for each item, and another when the model grows.
    CHECK(Headless::pixel(25, 155) == 0xff00ff00u);
    CHECK(Headless::pixel(35, 155) == 0xff202830u);
    CHECK(Headless::pixel(35, 165) == 0xff00ff00u);
    CHECK(Headless::pixel(35, 175) == 0xff202830u);
    screen.scores.scores.push_back({30});
    screen.scores.modelReset();
    Headless::advance(20);
    CHECK(Headless::pixel(45, 175) == 0xff00ff00u);

    if (argc > 1)
        Headless::writePpm(argv[1]);
    if (g_failures == 0)
        std::printf("PASS\n");
    return g_failures == 0 ? 0 : 1;
}
