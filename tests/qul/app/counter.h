// MIT License - see LICENSE
#pragma once

#include <qul/model.h>
#include <qul/property.h>
#include <qul/signal.h>
#include <qul/singleton.h>

#include <vector>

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

// A model in C++, which the QML of the test creates and shows with a Repeater.
struct Score {
    int points = 0;
};
inline bool operator==(const Score &a, const Score &b) { return a.points == b.points; }

struct Scores : Qul::ListModel<Score> {
    std::vector<Score> scores = {{10}, {20}};
    int count() const override { return int(scores.size()); }
    Score data(int index) const override { return scores[size_t(index)]; }
};
