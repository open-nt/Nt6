// MIT License - see LICENSE
#pragma once

#include <qul/property.h>
#include <qul/signal.h>
#include <qul/singleton.h>

// A C++ singleton that the QML of the test reads, writes and listens to, as a Qt for MCUs application's interface
// header does.
struct Counter : Qul::Singleton<Counter> {
    Qul::Property<int> value;
    Qul::Signal<void(int total)> reachedTen;

    void add(int step) {
        value.setValue(value.value() + step);
        if (value.value() >= 10)
            reachedTen(value.value());
    }
};
