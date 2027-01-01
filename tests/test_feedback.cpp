// MIT License - see LICENSE
//
// Nt Feedback against a fake backend: the actuators, enabling them, theme effects, and the states of a
// QFeedbackHapticsEffect (its end, pause and resume, stop, one effect at a time on an actuator, errors).
#include <QtCore>
#include <QtFeedback>

#include "qfeedback_p.h"

#include <cstdio>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

namespace {

using namespace QtFeedbackPrivate;

void spinEvents(int msecs) {
    QEventLoop loop;
    QTimer::singleShot(msecs, [&] { loop.quit(); });
    loop.exec();
}

struct Call {
    int actuator;
    int msecs;
    double intensity;
    int period;
};

struct Fake {
    int actuatorCount = 1;
    bool fail = false;
    bool period = true;
    QList<Call> vibrations;
    QList<int> cancels;
    QList<int> themeEffects;
};
Fake g_fake;

class FakeBackend final : public Backend {
public:
    QList<ActuatorInfo> actuators() override {
        QList<ActuatorInfo> list;
        for (int i = 0; i < g_fake.actuatorCount; ++i)
            list.append(ActuatorInfo{i + 7, QStringLiteral("Fake %1").arg(i), true, g_fake.period});
        return list;
    }
    bool vibrate(int actuator, int msecs, double intensity, int period) override {
        if (g_fake.fail)
            return false;
        g_fake.vibrations.append(Call{actuator, msecs, intensity, period});
        return true;
    }
    void cancel(int actuator) override { g_fake.cancels.append(actuator); }
    bool supportsThemeEffect(int effect) override { return effect != QFeedbackEffect::Move; }
    bool playThemeEffect(int effect) override {
        if (!supportsThemeEffect(effect))
            return false;
        g_fake.themeEffects.append(effect);
        return true;
    }
};

void install(int actuatorCount = 1, bool period = true) {
    g_fake = Fake();
    g_fake.actuatorCount = actuatorCount;
    g_fake.period = period;
    setBackend(std::make_unique<FakeBackend>());
}

void testNoActuators() {
    setBackend(nullptr); // the platform's: none on the machines that run the tests
    CHECK(QFeedbackActuator::actuators().isEmpty());
    const QFeedbackActuator actuator;
    CHECK(!actuator.isValid());
    CHECK(actuator.id() == -1);
    CHECK(actuator.name().isEmpty());
    CHECK(actuator.state() == QFeedbackActuator::Unknown);
    CHECK(!actuator.isEnabled());
    CHECK(!QFeedbackEffect::supportsThemeEffect(QFeedbackEffect::Press));
    CHECK(!QFeedbackEffect::playThemeEffect(QFeedbackEffect::Press));

    QFeedbackHapticsEffect effect;
    int errors = 0;
    QObject::connect(&effect, &QFeedbackEffect::error, [&](QFeedbackEffect::ErrorType type) {
        CHECK(type == QFeedbackEffect::UnknownError);
        ++errors;
    });
    effect.start();
    CHECK(errors == 1);
    CHECK(effect.state() == QFeedbackEffect::Stopped);
}

void testActuators() {
    install(2);
    const QList<QFeedbackActuator *> list = QFeedbackActuator::actuators();
    CHECK(list.size() == 2);
    CHECK(QFeedbackActuator::actuators() == list);
    CHECK(list.at(0)->id() == 7 && list.at(1)->id() == 8);
    CHECK(list.at(1)->name() == QStringLiteral("Fake 1"));
    CHECK(list.at(0)->isValid() && list.at(0)->state() == QFeedbackActuator::Ready);
    CHECK(!list.at(0)->isCapabilitySupported(QFeedbackActuator::Envelope));
    CHECK(list.at(0)->isCapabilitySupported(QFeedbackActuator::Period));

    QFeedbackActuator first;
    CHECK(first == *list.at(0));
    CHECK(!(first == *list.at(1)));

    // Disabling holds for every object of the actuator, and only for it.
    int changes = 0;
    QObject::connect(list.at(0), &QFeedbackActuator::enabledChanged, [&] { ++changes; });
    CHECK(first.isEnabled());
    first.setEnabled(false);
    first.setEnabled(false);
    CHECK(changes == 1);
    CHECK(!list.at(0)->isEnabled() && list.at(1)->isEnabled());

    QFeedbackHapticsEffect effect;
    int errors = 0;
    QObject::connect(&effect, &QFeedbackEffect::error, [&] { ++errors; });
    effect.start();
    CHECK(errors == 1 && g_fake.vibrations.isEmpty());
    effect.setActuator(list.at(1));
    CHECK(effect.actuator() == list.at(1));
    effect.start();
    CHECK(errors == 1 && g_fake.vibrations.size() == 1 && g_fake.vibrations.at(0).actuator == 8);
    effect.stop();

    first.setEnabled(true);
    CHECK(changes == 2 && list.at(0)->isEnabled());
}

void testThemeEffects() {
    install();
    CHECK(QFeedbackEffect::supportsThemeEffect(QFeedbackEffect::Press));
    CHECK(!QFeedbackEffect::supportsThemeEffect(QFeedbackEffect::Move));
    CHECK(!QFeedbackEffect::supportsThemeEffect(QFeedbackEffect::Undefined));
    CHECK(!QFeedbackEffect::supportsThemeEffect(QFeedbackEffect::NumberOfEffects));
    CHECK(!QFeedbackEffect::supportsThemeEffect(QFeedbackEffect::UserEffect));
    CHECK(QFeedbackEffect::playThemeEffect(QFeedbackEffect::PressStrong));
    CHECK(!QFeedbackEffect::playThemeEffect(QFeedbackEffect::Move));
    CHECK(!QFeedbackEffect::playThemeEffect(QFeedbackEffect::UserEffect));
    CHECK(g_fake.themeEffects == QList<int>{QFeedbackEffect::PressStrong});
}

void testEffectRunsToItsEnd() {
    install();
    QFeedbackHapticsEffect effect;
    CHECK(effect.duration() == 250);
    CHECK(effect.intensity() == 1.0);
    CHECK(effect.actuator() && effect.actuator()->id() == 7);
    effect.setIntensity(3.0);
    CHECK(effect.intensity() == 1.0);
    effect.setIntensity(0.5);
    effect.setDuration(40);

    QList<QFeedbackEffect::State> states;
    QObject::connect(&effect, &QFeedbackEffect::stateChanged, [&] { states.append(effect.state()); });
    effect.start();
    effect.start(); // running already
    CHECK(effect.state() == QFeedbackEffect::Running);
    CHECK(g_fake.vibrations.size() == 1);
    CHECK(g_fake.vibrations.at(0).msecs == 40 && g_fake.vibrations.at(0).intensity == 0.5);
    spinEvents(150);
    CHECK(effect.state() == QFeedbackEffect::Stopped);
    CHECK((states == QList<QFeedbackEffect::State>{QFeedbackEffect::Running, QFeedbackEffect::Stopped}));
    CHECK(g_fake.cancels.isEmpty()); // it ended by itself

    // A duration of nothing plays nothing.
    effect.setDuration(0);
    effect.start();
    CHECK(effect.state() == QFeedbackEffect::Stopped && g_fake.vibrations.size() == 1);
}

void testPauseAndStop() {
    install();
    QFeedbackHapticsEffect effect;
    effect.setDuration(400);
    effect.pause(); // not running
    CHECK(effect.state() == QFeedbackEffect::Stopped);
    effect.start();
    spinEvents(100);
    effect.pause();
    CHECK(effect.state() == QFeedbackEffect::Paused);
    CHECK(g_fake.cancels.size() == 1);
    spinEvents(400); // paused: the end does not come
    CHECK(effect.state() == QFeedbackEffect::Paused);
    effect.start();
    CHECK(effect.state() == QFeedbackEffect::Running);
    CHECK(g_fake.vibrations.size() == 2);
    const int rest = g_fake.vibrations.at(1).msecs;
    CHECK(rest > 0 && rest <= 300);
    effect.stop();
    CHECK(effect.state() == QFeedbackEffect::Stopped);
    CHECK(g_fake.cancels.size() == 2);
    effect.start(); // from the beginning
    CHECK(g_fake.vibrations.at(2).msecs == 400);
    effect.stop();

    // Infinite: until stop(), and a pause keeps it infinite.
    effect.setDuration(QFeedbackEffect::Infinite);
    effect.start();
    CHECK(g_fake.vibrations.last().msecs == -1);
    spinEvents(50);
    CHECK(effect.state() == QFeedbackEffect::Running);
    effect.pause();
    CHECK(effect.state() == QFeedbackEffect::Paused);
    effect.start();
    CHECK(g_fake.vibrations.last().msecs == -1);
    effect.stop();
    CHECK(effect.state() == QFeedbackEffect::Stopped);
}

void testOneEffectPerActuator() {
    install();
    QFeedbackHapticsEffect first;
    first.setDuration(500);
    first.start();
    {
        QFeedbackHapticsEffect second;
        second.setDuration(500);
        second.start();
        CHECK(first.state() == QFeedbackEffect::Stopped);
        CHECK(second.state() == QFeedbackEffect::Running);
        CHECK(g_fake.cancels.size() == 1);
    }
    CHECK(g_fake.cancels.size() == 2); // destroyed while running
    first.start();
    CHECK(first.state() == QFeedbackEffect::Running);

    // The system refuses: an error, and the state stays.
    QFeedbackHapticsEffect refused;
    int errors = 0;
    QObject::connect(&refused, &QFeedbackEffect::error, [&] { ++errors; });
    g_fake.fail = true;
    refused.start();
    CHECK(errors == 1 && refused.state() == QFeedbackEffect::Stopped);
    g_fake.fail = false;
    first.stop();
}

void testPeriod() {
    install();
    QFeedbackHapticsEffect effect;
    CHECK(effect.period() == -1);
    effect.setDuration(60);
    effect.start();
    CHECK(g_fake.vibrations.last().period == 0); // no period: one vibration
    effect.stop();
    g_fake.cancels.clear();

    // Pulses go on until they are cancelled, so the end of the effect cancels them.
    effect.setPeriod(20);
    CHECK(effect.period() == 20);
    effect.start();
    CHECK(g_fake.vibrations.last().period == 20 && g_fake.vibrations.last().msecs == 60);
    spinEvents(200);
    CHECK(effect.state() == QFeedbackEffect::Stopped);
    CHECK(g_fake.cancels.size() == 1);

    // An actuator that cannot pulse vibrates without a break.
    install(1, false);
    CHECK(!QFeedbackActuator().isCapabilitySupported(QFeedbackActuator::Period));
    QFeedbackHapticsEffect plain;
    plain.setPeriod(20);
    plain.setDuration(40);
    plain.start();
    CHECK(g_fake.vibrations.last().period == 0);
    spinEvents(150);
    CHECK(plain.state() == QFeedbackEffect::Stopped && g_fake.cancels.isEmpty());
}

} // namespace

int main(int argc, char **argv) {
    const QCoreApplication app(argc, argv);
    testNoActuators();
    testActuators();
    testThemeEffects();
    testEffectRunsToItsEnd();
    testPauseAndStop();
    testOneEffectPerActuator();
    testPeriod();
    setBackend(nullptr);
    if (g_failures == 0)
        std::printf("All feedback tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
