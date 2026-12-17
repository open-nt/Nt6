// MIT License - see LICENSE
//
// Tests of the C++ API of Nt Quick Ultralite: properties and their bindings, signals, the event queue, list models and
// singletons, as a Qt for MCUs application uses them from its interface headers.
#include <platform/headless.h>
#include <qul/eventqueue.h>
#include <qul/model.h>
#include <qul/property.h>
#include <qul/qul.h>
#include <qul/signal.h>
#include <qul/singleton.h>

#include <cstdio>
#include <string>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

namespace {

struct Thermometer : Qul::Singleton<Thermometer> {
    Qul::Property<int> celsius{20};
    Qul::Signal<void(int celsius)> alarm;
};

struct Reading {
    int sensor;
    int value;
};

struct Readings : Qul::EventQueue<Reading, Qul::EventQueueOverrunPolicy_Discard, 2> {
    int sum = 0;
    int discarded = 0;
    void onEvent(const Reading &reading) override { sum += reading.sensor * 100 + reading.value; }
    void onEventDiscarded(const Reading &) override { ++discarded; }
};

struct Latest : Qul::EventQueue<int, Qul::EventQueueOverrunPolicy_OverwriteOldest, 3> {
    std::string delivered;
    std::string dropped;
    void onEvent(const int &value) override { delivered += std::to_string(value); }
    void onEventDiscarded(const int &value) override { dropped += std::to_string(value); }
};

struct Squares : Qul::StaticCountListModel<int, 4> {
    int data(int index) const override { return index * index; }
};

void testBindings() {
    Qul::Property<int> a(2);
    Qul::Property<int> b(3);
    Qul::Property<int> sum;
    int evaluations = 0;
    sum.setBinding([&] {
        ++evaluations;
        return a.value() + b.value();
    });
    Qul::Platform::Headless::processEvents();
    CHECK(sum.value() == 5);
    a.setValue(10);
    Qul::Platform::Headless::processEvents();
    CHECK(sum.value() == 13);
    // Setting a value removes the binding.
    sum.setValue(1);
    b.setValue(100);
    Qul::Platform::Headless::processEvents();
    CHECK(sum.value() == 1);
    CHECK(evaluations >= 2);

    Qul::Property<std::string> name(std::string("Nt"));
    Qul::Property<std::string> greeting;
    greeting.setBinding([&] { return "Hello " + name.value(); });
    Qul::Platform::Headless::processEvents();
    CHECK(greeting.value() == "Hello Nt");
    name.setValue("MCU");
    Qul::Platform::Headless::processEvents();
    CHECK(greeting.value() == "Hello MCU");
}

void testSignals() {
    Qul::Signal<void(int, int)> moved;
    int total = 0;
    auto *first = moved.connect([&](int x, int y) { total += x + y; });
    moved.connect([&](int x, int) { total += x * 10; });
    CHECK(moved.isConnected());
    moved(1, 2);
    CHECK(total == 13);
    moved.disconnect(first);
    moved(1, 2);
    CHECK(total == 23);
}

void testSingleton() {
    Thermometer &t = Thermometer::instance();
    CHECK(&t == &Thermometer::instance());
    CHECK(t.celsius.value() == 20);
    int alarmed = 0;
    t.alarm.connect([&](int c) { alarmed = c; });
    t.celsius.setValue(85);
    t.alarm(t.celsius.value());
    CHECK(alarmed == 85);
}

void testEventQueue() {
    Readings readings;
    readings.postEvent({1, 5});
    readings.postEventFromInterrupt({2, 7});
    // The queue holds two: a third is discarded, and the queue says it overran.
    readings.postEvent({3, 9});
    CHECK(readings.sum == 0);
    Qul::Private::EventQueueBase::processAll();
    CHECK(readings.sum == 105 + 207);
    CHECK(readings.discarded == 1);
    CHECK(readings.isOverrun());
    readings.clearOverrun();
    CHECK(!readings.isOverrun());
    readings.postEvent({4, 1});
    Qul::Platform::Headless::processEvents();
    CHECK(readings.sum == 105 + 207 + 401);

    // OverwriteOldest keeps the newest events, in order.
    Latest latest;
    for (int i = 1; i <= 5; ++i)
        latest.postEvent(i);
    Qul::Private::EventQueueBase::processAll();
    CHECK(latest.delivered == "345");
    CHECK(latest.dropped == "12");
    CHECK(latest.isOverrun());
}

void testModel() {
    Squares squares;
    CHECK(squares.count() == 4);
    CHECK(Squares::StaticCount == 4);
    CHECK(squares.get(3) == 9);
    int changed = -1;
    squares.dataChanged.connect([&](int index) { changed = index; });
    squares.dataChanged(2);
    CHECK(changed == 2);
}

} // namespace

int main() {
    Qul::Platform::Headless::setScreen(16, 16);
    Qul::initHardware();
    Qul::initPlatform();
    testBindings();
    testSignals();
    testSingleton();
    testEventQueue();
    testModel();
    if (g_failures == 0)
        std::printf("PASS\n");
    return g_failures == 0 ? 0 : 1;
}
