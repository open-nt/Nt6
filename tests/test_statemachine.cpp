// MIT License - see LICENSE
#include "statemachine_classes.h"

#include <QtCore>
#include <QtStateMachine>

#include <atomic>
#include <cstdio>
#include <memory>
#include <thread>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

namespace {

// Runs the event loop until `condition` holds or `ms` milliseconds have passed.
template <typename Condition> bool waitFor(Condition condition, int ms = 3000) {
    QElapsedTimer timer;
    timer.start();
    while (!condition()) {
        if (timer.elapsed() > ms)
            return false;
        QEventLoop loop;
        QTimer::singleShot(1, &loop, [&loop] { loop.quit(); });
        loop.exec();
    }
    return true;
}

void spin(int ms = 20) {
    QElapsedTimer timer;
    timer.start();
    waitFor([&] { return timer.elapsed() >= ms; }, ms + 1000);
}

// An event with a name, for transitions of our own.
class NamedEvent : public QEvent {
public:
    explicit NamedEvent(const QString &eventName) : QEvent(type()), name(eventName) {}
    static QEvent::Type type() {
        static const auto t = static_cast<QEvent::Type>(QEvent::registerEventType());
        return t;
    }
    QEvent *clone() const override { return new NamedEvent(*this); }
    QString name;
};

class NamedTransition : public QAbstractTransition {
public:
    explicit NamedTransition(const QString &name, QState *source = nullptr)
        : QAbstractTransition(source), m_name(name) {}
    int taken = 0;

protected:
    bool eventTest(QEvent *e) override {
        return e && e->type() == NamedEvent::type() && static_cast<NamedEvent *>(e)->name == m_name;
    }
    void onTransition(QEvent *) override { ++taken; }

private:
    QString m_name;
};

NamedTransition *addNamed(QState *from, const QString &name, QAbstractState *to) {
    auto *t = new NamedTransition(name);
    if (to)
        t->setTargetState(to);
    from->addTransition(t);
    return t;
}

// A state that writes its entries and exits into a log.
class LoggingState : public QState {
public:
    LoggingState(const QString &name, QStringList *log, QState *parent = nullptr, ChildMode mode = ExclusiveStates)
        : QState(mode, parent), m_log(log) {
        setObjectName(name);
    }

protected:
    void onEntry(QEvent *) override { m_log->append(QStringLiteral("enter ") + objectName()); }
    void onExit(QEvent *) override { m_log->append(QStringLiteral("exit ") + objectName()); }

private:
    QStringList *m_log;
};

bool inConfig(const QStateMachine &machine, QAbstractState *s) { return machine.configuration().contains(s); }

void testBasics() {
    QStateMachine machine;
    auto *s1 = new QState(&machine);
    auto *s2 = new QState(&machine);
    CHECK(s1->machine() == &machine);
    CHECK(s1->parentState() == &machine);
    CHECK(!machine.isRunning());
    machine.setInitialState(s1);
    CHECK(machine.initialState() == s1);

    int started = 0;
    int running = 0;
    QObject::connect(&machine, &QStateMachine::started, [&] { ++started; });
    QObject::connect(&machine, &QStateMachine::runningChanged, [&](bool r) { running += r ? 1 : -10; });
    int entered1 = 0, exited1 = 0;
    QList<bool> active1;
    QObject::connect(s1, &QAbstractState::entered, [&] { ++entered1; });
    QObject::connect(s1, &QAbstractState::exited, [&] { ++exited1; });
    QObject::connect(s1, &QAbstractState::activeChanged, [&](bool a) { active1.append(a); });

    auto *t = addNamed(s1, QStringLiteral("go"), s2);
    CHECK(t->sourceState() == s1);
    CHECK(t->targetState() == s2);
    CHECK(t->machine() == &machine);
    CHECK(s1->transitions().size() == 1);

    machine.start();
    CHECK(!machine.isRunning()); // starts from the event loop
    CHECK(waitFor([&] { return machine.isRunning(); }));
    CHECK(started == 1);
    CHECK(running == 1);
    CHECK(machine.configuration() == QSet<QAbstractState *>{s1});
    CHECK(s1->active());
    CHECK(entered1 == 1);

    int triggered = 0;
    QObject::connect(t, &QAbstractTransition::triggered, [&] { ++triggered; });
    machine.postEvent(new NamedEvent(QStringLiteral("nothing")));
    machine.postEvent(new NamedEvent(QStringLiteral("go")));
    CHECK(waitFor([&] { return inConfig(machine, s2); }));
    CHECK(!s1->active());
    CHECK(exited1 == 1);
    CHECK((active1 == QList<bool>{true, false}));
    CHECK(t->taken == 1);
    CHECK(triggered == 1);

    int stopped = 0;
    QObject::connect(&machine, &QStateMachine::stopped, [&] { ++stopped; });
    machine.stop();
    CHECK(waitFor([&] { return !machine.isRunning(); }));
    CHECK(stopped == 1);
    CHECK(running == 1 - 10);
    CHECK(inConfig(machine, s2)); // stopping leaves the states as they are

    // A restart enters the initial state again.
    machine.start();
    CHECK(waitFor([&] { return machine.isRunning(); }));
    CHECK(machine.configuration() == QSet<QAbstractState *>{s1});
    CHECK(started == 2);
}

void testNoInitialState() {
    QStateMachine machine;
    new QState(&machine);
    machine.start();
    spin();
    CHECK(!machine.isRunning());
    CHECK(machine.error() == QStateMachine::NoInitialStateError);
    CHECK(!machine.errorString().isEmpty());
    machine.clearError();
    CHECK(machine.error() == QStateMachine::NoError);

    QStateMachine parallel(QState::ParallelStates);
    new QState(&parallel);
    parallel.start();
    spin();
    CHECK(!parallel.isRunning());
    CHECK(parallel.error() == QStateMachine::StateMachineChildModeSetToParallelError);
}

void testFinalStates() {
    QStateMachine machine;
    QStringList log;
    auto *group = new LoggingState(QStringLiteral("group"), &log, &machine);
    auto *a = new LoggingState(QStringLiteral("a"), &log, group);
    auto *inner = new QFinalState(group);
    group->setInitialState(a);
    auto *done = new QFinalState(&machine);
    machine.setInitialState(group);
    addNamed(a, QStringLiteral("finish"), inner);
    group->addTransition(group, &QState::finished, done);

    int groupFinished = 0, machineFinished = 0, stopped = 0;
    QList<bool> runningLog;
    QObject::connect(group, &QState::finished, [&] { ++groupFinished; });
    QObject::connect(&machine, &QStateMachine::finished, [&] { ++machineFinished; });
    QObject::connect(&machine, &QStateMachine::stopped, [&] { ++stopped; });
    QObject::connect(&machine, &QStateMachine::runningChanged, [&](bool r) { runningLog.append(r); });

    machine.start();
    CHECK(waitFor([&] { return machine.isRunning(); }));
    CHECK((log == QStringList{QStringLiteral("enter group"), QStringLiteral("enter a")}));
    machine.postEvent(new NamedEvent(QStringLiteral("finish")));
    CHECK(waitFor([&] { return machineFinished == 1; }));
    CHECK(groupFinished == 1);
    CHECK(stopped == 0);
    CHECK(!machine.isRunning());
    CHECK((runningLog == QList<bool>{true, false}));
    CHECK(machine.configuration().isEmpty()); // the interpreter exits everything at the end
    CHECK((log == QStringList{QStringLiteral("enter group"), QStringLiteral("enter a"), QStringLiteral("exit a"),
                              QStringLiteral("exit group")}));
}

void testHierarchyAndOrder() {
    QStateMachine machine;
    QStringList log;
    auto *p = new LoggingState(QStringLiteral("p"), &log, &machine);
    auto *p1 = new LoggingState(QStringLiteral("p1"), &log, p);
    auto *p11 = new LoggingState(QStringLiteral("p11"), &log, p1);
    auto *p12 = new LoggingState(QStringLiteral("p12"), &log, p1);
    auto *q = new LoggingState(QStringLiteral("q"), &log, &machine);
    auto *q1 = new LoggingState(QStringLiteral("q1"), &log, q);
    machine.setInitialState(p);
    p->setInitialState(p1);
    p1->setInitialState(p11);
    q->setInitialState(q1);
    auto *toQ = addNamed(p11, QStringLiteral("x"), q);
    QStringList order;
    QObject::connect(toQ, &QAbstractTransition::triggered, [&] { log.append(QStringLiteral("transition")); });
    addNamed(q, QStringLiteral("y"), p12);
    // The outer state's transition for the same event loses to the inner one.
    auto *outer = addNamed(p, QStringLiteral("x"), q1);

    machine.start();
    CHECK(waitFor([&] { return machine.isRunning(); }));
    CHECK((machine.configuration() == QSet<QAbstractState *>{p, p1, p11}));
    CHECK((log == QStringList{QStringLiteral("enter p"), QStringLiteral("enter p1"), QStringLiteral("enter p11")}));
    log.clear();
    machine.postEvent(new NamedEvent(QStringLiteral("x")));
    CHECK(waitFor([&] { return inConfig(machine, q1); }));
    CHECK(outer->taken == 0);
    CHECK((log == QStringList{QStringLiteral("exit p11"), QStringLiteral("exit p1"), QStringLiteral("exit p"),
                              QStringLiteral("transition"), QStringLiteral("enter q"), QStringLiteral("enter q1")}));
    log.clear();
    machine.postEvent(new NamedEvent(QStringLiteral("y")));
    CHECK(waitFor([&] { return inConfig(machine, p12); }));
    CHECK((machine.configuration() == QSet<QAbstractState *>{p, p1, p12}));
    CHECK((log == QStringList{QStringLiteral("exit q1"), QStringLiteral("exit q"), QStringLiteral("enter p"),
                              QStringLiteral("enter p1"), QStringLiteral("enter p12")}));
}

void testInternalAndExternal() {
    QStateMachine machine;
    QStringList log;
    auto *s = new LoggingState(QStringLiteral("s"), &log, &machine);
    auto *a = new LoggingState(QStringLiteral("a"), &log, s);
    auto *b = new LoggingState(QStringLiteral("b"), &log, s);
    s->setInitialState(a);
    machine.setInitialState(s);
    auto *external = addNamed(s, QStringLiteral("ext"), b);
    auto *internal = addNamed(s, QStringLiteral("int"), a);
    internal->setTransitionType(QAbstractTransition::InternalTransition);
    CHECK(external->transitionType() == QAbstractTransition::ExternalTransition);
    auto *targetless = addNamed(s, QStringLiteral("none"), nullptr);
    machine.start();
    CHECK(waitFor([&] { return machine.isRunning(); }));
    log.clear();
    machine.postEvent(new NamedEvent(QStringLiteral("ext")));
    CHECK(waitFor([&] { return inConfig(machine, b); }));
    CHECK((log == QStringList{QStringLiteral("exit a"), QStringLiteral("exit s"), QStringLiteral("enter s"),
                              QStringLiteral("enter b")}));
    log.clear();
    machine.postEvent(new NamedEvent(QStringLiteral("int")));
    CHECK(waitFor([&] { return inConfig(machine, a); }));
    CHECK((log == QStringList{QStringLiteral("exit b"), QStringLiteral("enter a")}));
    log.clear();
    machine.postEvent(new NamedEvent(QStringLiteral("none")));
    CHECK(waitFor([&] { return targetless->taken == 1; }));
    CHECK(log.isEmpty());
    CHECK(inConfig(machine, a));
}

void testParallel() {
    QStateMachine machine;
    auto *par = new QState(QState::ParallelStates, &machine);
    auto *left = new QState(par);
    auto *l1 = new QState(left);
    auto *l2 = new QFinalState(left);
    left->setInitialState(l1);
    auto *right = new QState(par);
    auto *r1 = new QState(right);
    auto *r2 = new QFinalState(right);
    right->setInitialState(r1);
    auto *after = new QState(&machine);
    machine.setInitialState(par);
    addNamed(l1, QStringLiteral("e"), l2);
    addNamed(r1, QStringLiteral("e"), r2);
    par->addTransition(par, &QState::finished, after);
    int parFinished = 0, leftFinished = 0;
    QObject::connect(par, &QState::finished, [&] { ++parFinished; });
    QObject::connect(left, &QState::finished, [&] { ++leftFinished; });

    machine.start();
    CHECK(waitFor([&] { return machine.isRunning(); }));
    CHECK((machine.configuration() == QSet<QAbstractState *>{par, left, l1, right, r1}));
    // One event moves both regions in one step.
    machine.postEvent(new NamedEvent(QStringLiteral("e")));
    CHECK(waitFor([&] { return inConfig(machine, after); }));
    CHECK(leftFinished == 1);
    CHECK(parFinished == 1);
    CHECK((machine.configuration() == QSet<QAbstractState *>{after}));
}

void testEventlessAndPriorities() {
    QStateMachine machine;
    auto *s1 = new QState(&machine);
    auto *s2 = new QState(&machine);
    auto *s3 = new QState(&machine);
    machine.setInitialState(s1);
    s1->addTransition(s2); // eventless: taken at once
    addNamed(s2, QStringLiteral("low"), s1);
    addNamed(s2, QStringLiteral("high"), s3);
    machine.start();
    CHECK(waitFor([&] { return machine.isRunning(); }));
    CHECK((machine.configuration() == QSet<QAbstractState *>{s2}));
    // Both are queued before the machine runs; the high priority one is handled first.
    machine.postEvent(new NamedEvent(QStringLiteral("low")));
    machine.postEvent(new NamedEvent(QStringLiteral("high")), QStateMachine::HighPriority);
    CHECK(waitFor([&] { return inConfig(machine, s3); }));
    spin();
    CHECK(inConfig(machine, s3));
}

void testDelayedEvents() {
    QStateMachine machine;
    auto *s1 = new QState(&machine);
    auto *s2 = new QState(&machine);
    auto *s3 = new QState(&machine);
    machine.setInitialState(s1);
    addNamed(s1, QStringLiteral("later"), s2);
    addNamed(s1, QStringLiteral("cancelled"), s3);
    CHECK(machine.postDelayedEvent(new NamedEvent(QStringLiteral("later")), 10) == -1); // not running
    machine.start();
    CHECK(waitFor([&] { return machine.isRunning(); }));
    const int cancelled = machine.postDelayedEvent(new NamedEvent(QStringLiteral("cancelled")), 20);
    const int later = machine.postDelayedEvent(new NamedEvent(QStringLiteral("later")), std::chrono::milliseconds(60));
    CHECK(cancelled > 0 && later > 0 && cancelled != later);
    CHECK(machine.cancelDelayedEvent(cancelled));
    CHECK(!machine.cancelDelayedEvent(cancelled));
    CHECK(machine.postDelayedEvent(new NamedEvent(QStringLiteral("x")), -1) == -1);
    spin(30);
    CHECK(inConfig(machine, s1));
    CHECK(waitFor([&] { return inConfig(machine, s2); }));
    CHECK(!machine.cancelDelayedEvent(later));
}

void testSignalTransitions() {
    QStateMachine machine;
    Emitter emitter;
    auto *s1 = new QState(&machine);
    auto *s2 = new QState(&machine);
    auto *s3 = new QState(&machine);
    machine.setInitialState(s1);
    QSignalTransition *byPointer = s1->addTransition(&emitter, &Emitter::ping, s2);
    CHECK(byPointer);
    CHECK(byPointer->senderObject() == &emitter);
    CHECK(byPointer->signal() == QByteArray("ping()"));
    QSignalTransition *byName = s2->addTransition(&emitter, SIGNAL(ping()), s3);
    CHECK(byName && byName->signal() == QByteArray("2ping()"));
    CHECK(!s2->addTransition(&emitter, SIGNAL(nosuch()), s3));
    CHECK(!s2->addTransition(static_cast<Emitter *>(nullptr), &Emitter::ping, s3));

    machine.start();
    CHECK(waitFor([&] { return machine.isRunning(); }));
    emitter.pong(); // not watched
    CHECK(inConfig(machine, s1));
    // A signal of the machine's thread is handled inside the emission, one transition at a time.
    emitter.ping();
    CHECK(inConfig(machine, s2));
    emitter.ping();
    CHECK(inConfig(machine, s3));
}

class ArgumentTransition : public QSignalTransition {
public:
    ArgumentTransition(Emitter *e, QState *source) : QSignalTransition(e, &Emitter::valueChanged, source) {}
    QList<QVariant> arguments;
    int index = -2;

protected:
    bool eventTest(QEvent *e) override {
        if (!QSignalTransition::eventTest(e))
            return false;
        auto *se = static_cast<QStateMachine::SignalEvent *>(e);
        return se->arguments().value(0).toInt() > 10;
    }
    void onTransition(QEvent *e) override {
        auto *se = static_cast<QStateMachine::SignalEvent *>(e);
        arguments = se->arguments();
        index = se->signalIndex();
    }
};

void testSignalArguments() {
    QStateMachine machine;
    Emitter emitter;
    auto *s1 = new QState(&machine);
    auto *s2 = new QState(&machine);
    machine.setInitialState(s1);
    auto *t = new ArgumentTransition(&emitter, s1);
    t->setTargetState(s2);
    machine.start();
    CHECK(waitFor([&] { return machine.isRunning(); }));
    emitter.valueChanged(3, QStringLiteral("small"));
    CHECK(inConfig(machine, s1));
    emitter.valueChanged(42, QStringLiteral("big"));
    CHECK(inConfig(machine, s2));
    CHECK(t->arguments.size() == 2);
    CHECK(t->arguments.value(0).toInt() == 42);
    CHECK(t->arguments.value(1).toString() == QStringLiteral("big"));
    CHECK(t->index == emitter.metaObject()->indexOfSignal("valueChanged(int,QString)"));
}

void testPlainSignalAndThreads() {
    // A sender without a meta-object.
    QStateMachine machine;
    PlainEmitter plain;
    auto *s1 = new QState(&machine);
    auto *s2 = new QState(&machine);
    auto *s3 = new QState(&machine);
    machine.setInitialState(s1);
    QSignalTransition *t = s1->addTransition(&plain, &PlainEmitter::fired, s2);
    CHECK(t && t->signal().isEmpty());
    Emitter emitter;
    s2->addTransition(&emitter, &Emitter::ping, s3);
    machine.start();
    CHECK(waitFor([&] { return machine.isRunning(); }));
    plain.fire(1);
    CHECK(inConfig(machine, s2));

    // A signal emitted in another thread is handled in the machine's thread.
    std::thread worker([&emitter] { emitter.ping(); });
    worker.join();
    CHECK(waitFor([&] { return inConfig(machine, s3); }));

    // Events and delayed events posted from another thread.
    auto *s4 = new QState(&machine);
    auto *s5 = new QState(&machine);
    addNamed(s3, QStringLiteral("t"), s4);
    addNamed(s4, QStringLiteral("d"), s5);
    std::thread poster([&machine] {
        machine.postEvent(new NamedEvent(QStringLiteral("t")));
        machine.postDelayedEvent(new NamedEvent(QStringLiteral("d")), 5);
    });
    poster.join();
    CHECK(waitFor([&] { return inConfig(machine, s5); }));
}

void testOneEventForNestedSignalTransitions() {
    // The inner and the outer state watch the same signal: one emission takes only the inner transition.
    QStateMachine machine;
    Emitter emitter;
    auto *outer = new QState(&machine);
    auto *inner = new QState(outer);
    auto *next = new QState(outer);
    auto *away = new QState(&machine);
    outer->setInitialState(inner);
    machine.setInitialState(outer);
    inner->addTransition(&emitter, &Emitter::ping, next);
    outer->addTransition(&emitter, &Emitter::ping, away);
    machine.start();
    CHECK(waitFor([&] { return machine.isRunning(); }));
    emitter.ping();
    spin();
    CHECK(inConfig(machine, next));
    CHECK(!inConfig(machine, away));
    emitter.ping();
    CHECK(inConfig(machine, away));
}

void testEventTransitions() {
    QStateMachine machine;
    QObject target;
    auto *s1 = new QState(&machine);
    auto *s2 = new QState(&machine);
    machine.setInitialState(s1);
    const auto type = static_cast<QEvent::Type>(QEvent::registerEventType());
    auto *t = new QEventTransition(&target, type, s1);
    t->setTargetState(s2);
    CHECK(t->eventSource() == &target);
    CHECK(t->eventType() == type);
    machine.start();
    CHECK(waitFor([&] { return machine.isRunning(); }));
    QEvent other(QEvent::User);
    QCoreApplication::sendEvent(&target, &other);
    CHECK(inConfig(machine, s1));
    QEvent watched(type);
    QCoreApplication::sendEvent(&target, &watched);
    CHECK(inConfig(machine, s2));
}

void testHistory() {
    QStateMachine machine;
    auto *group = new QState(&machine);
    auto *a = new QState(group);
    auto *b = new QState(group);
    auto *b1 = new QState(b);
    auto *b2 = new QState(b);
    b->setInitialState(b1);
    group->setInitialState(a);
    auto *shallow = new QHistoryState(group);
    shallow->setDefaultState(a);
    auto *deep = new QHistoryState(QHistoryState::DeepHistory, group);
    deep->setDefaultState(a);
    CHECK(shallow->defaultState() == a);
    CHECK(shallow->defaultTransition() != nullptr);
    CHECK(deep->historyType() == QHistoryState::DeepHistory);
    auto *outside = new QState(&machine);
    machine.setInitialState(outside);
    addNamed(outside, QStringLiteral("shallow"), shallow);
    addNamed(outside, QStringLiteral("deep"), deep);
    addNamed(a, QStringLiteral("toB2"), b2);
    addNamed(group, QStringLiteral("leave"), outside);

    machine.start();
    CHECK(waitFor([&] { return machine.isRunning(); }));
    machine.postEvent(new NamedEvent(QStringLiteral("shallow"))); // no history yet: the default state
    CHECK(waitFor([&] { return inConfig(machine, a); }));
    machine.postEvent(new NamedEvent(QStringLiteral("toB2")));
    CHECK(waitFor([&] { return inConfig(machine, b2); }));
    machine.postEvent(new NamedEvent(QStringLiteral("leave")));
    CHECK(waitFor([&] { return inConfig(machine, outside); }));
    machine.postEvent(new NamedEvent(QStringLiteral("shallow"))); // b, entered with its initial state
    CHECK(waitFor([&] { return inConfig(machine, b); }));
    CHECK(inConfig(machine, b1));
    machine.postEvent(new NamedEvent(QStringLiteral("leave")));
    CHECK(waitFor([&] { return inConfig(machine, outside); }));
    machine.postEvent(new NamedEvent(QStringLiteral("deep"))); // records b1 now
    CHECK(waitFor([&] { return inConfig(machine, b1); }));

    // A history state without history and without a default state is an error, handled by the error state.
    QStateMachine broken;
    auto *g = new QState(&broken);
    auto *child = new QState(g);
    g->setInitialState(child);
    auto *h = new QHistoryState(g);
    auto *start = new QState(&broken);
    auto *errorState = new QState(&broken);
    broken.setErrorState(errorState);
    broken.setInitialState(start);
    addNamed(start, QStringLiteral("h"), h);
    broken.start();
    CHECK(waitFor([&] { return broken.isRunning(); }));
    broken.postEvent(new NamedEvent(QStringLiteral("h")));
    CHECK(waitFor([&] { return inConfig(broken, errorState); }));
    CHECK(broken.error() == QStateMachine::NoDefaultStateInHistoryStateError);
}

// The navigation of an application: pages with a sub-page, and an alarms and a threats page that open over any of
// them. The signals of an Emitter are the requests; the page asked for is the argument of valueChanged().
enum Request { ToHome = 1, ToSystem, ToPower, ToAlarms, ToThreats, ToBack };

class RequestTransition : public QSignalTransition {
public:
    RequestTransition(Emitter *e, Request request, QState *source, QAbstractState *target)
        : QSignalTransition(e, &Emitter::valueChanged, source), m_request(request) {
        setTargetState(target);
    }

protected:
    bool eventTest(QEvent *e) override {
        return QSignalTransition::eventTest(e) &&
               static_cast<QStateMachine::SignalEvent *>(e)->arguments().value(0).toInt() == m_request;
    }

private:
    Request m_request;
};

struct Navigation {
    QStringList log;
    Emitter emitter;
    QStateMachine machine;
    QState *operational = new QState(&machine);
    QState *pages = new QState(operational);
    LoggingState *home = new LoggingState(QStringLiteral("home"), &log, pages);
    QState *system = new QState(pages);
    LoggingState *overview = new LoggingState(QStringLiteral("overview"), &log, system);
    LoggingState *power = new LoggingState(QStringLiteral("power"), &log, system);
    LoggingState *alarms = new LoggingState(QStringLiteral("alarms"), &log, operational);
    LoggingState *threats = new LoggingState(QStringLiteral("threats"), &log, operational);
    QHistoryState *covered = new QHistoryState(QHistoryState::DeepHistory, pages);

    Navigation() {
        machine.setInitialState(operational);
        operational->setInitialState(pages);
        pages->setInitialState(home);
        system->setInitialState(overview);
        covered->setDefaultState(home);
        add(ToHome, operational, home);
        add(ToSystem, operational, system);
        add(ToPower, overview, power);
        add(ToBack, power, overview);
        add(ToAlarms, pages, alarms);
        add(ToThreats, pages, threats);
        add(ToThreats, alarms, threats);
        add(ToAlarms, threats, alarms);
        add(ToBack, alarms, covered);
        add(ToBack, threats, covered);
        machine.start();
        CHECK(waitFor([this] { return machine.isRunning(); }));
        log.clear();
    }
    void add(Request request, QState *source, QAbstractState *target) {
        new RequestTransition(&emitter, request, source, target);
    }
    // Makes a request and returns what it did before the signal returned; the event loop does not run.
    QStringList request(Request request) {
        log.clear();
        emitter.valueChanged(request, QString());
        return log;
    }
};

QStringList steps(const char *text) { return QString::fromLatin1(text).split(QStringLiteral(", ")); }

void testSignalTransitionsFinishInTheEmission() {
    Navigation nav;
    CHECK(nav.request(ToSystem) == steps("exit home, enter overview"));
    CHECK(nav.request(ToPower) == steps("exit overview, enter power"));
    CHECK(inConfig(nav.machine, nav.power));
    // Nothing is left for the event loop.
    nav.log.clear();
    spin();
    CHECK(nav.log.isEmpty());
    // A request that the active state has no transition for does nothing.
    CHECK(nav.request(ToPower).isEmpty());
}

void testReenterActiveState() {
    Navigation nav;
    CHECK(nav.request(ToHome) == steps("exit home, enter home"));
    nav.request(ToSystem);
    nav.request(ToPower);
    // From a sub-page, the request for its group enters the first page of the group.
    CHECK(nav.request(ToSystem) == steps("exit power, enter overview"));
}

void testDeepHistoryAcrossSiblings() {
    Navigation nav;
    nav.request(ToSystem);
    nav.request(ToPower);
    CHECK(nav.request(ToAlarms) == steps("exit power, enter alarms"));
    // Going from one sibling to the other leaves the history of the pages as it was.
    CHECK(nav.request(ToThreats) == steps("exit alarms, enter threats"));
    CHECK(nav.request(ToAlarms) == steps("exit threats, enter alarms"));
    CHECK(nav.request(ToBack) == steps("exit alarms, enter power"));
    // A transition with a target of its own does not use the history, and the next one records it again.
    nav.request(ToAlarms);
    CHECK(nav.request(ToHome) == steps("exit alarms, enter home"));
    nav.request(ToAlarms);
    CHECK(nav.request(ToBack) == steps("exit alarms, enter home"));
}

void testSignalDuringTransition() {
    // A request made while a state is entered or left waits until the transition is complete, and is still
    // handled before the first signal returns.
    Navigation nav;
    bool whole = false;
    QObject::connect(nav.overview, &QState::entered, &nav.emitter, [&] {
        nav.emitter.valueChanged(ToPower, QString());
        whole = inConfig(nav.machine, nav.overview) && !inConfig(nav.machine, nav.power);
        nav.log.append(QStringLiteral("requested"));
    });
    CHECK(nav.request(ToSystem) == steps("exit home, enter overview, requested, exit overview, enter power"));
    CHECK(whole);

    Navigation leaving;
    QObject::connect(leaving.home, &QState::exited, &leaving.emitter, [&] {
        leaving.emitter.valueChanged(ToAlarms, QString());
        leaving.log.append(QStringLiteral("requested"));
    });
    CHECK(leaving.request(ToSystem) == steps("exit home, requested, enter overview, exit overview, enter alarms"));
}

void testSenderDeletedOnExit() {
    // A page deletes its button when it is left, and the button is what asked to leave it.
    QStateMachine machine;
    auto *page = new QState(&machine);
    auto *next = new QState(&machine);
    machine.setInitialState(page);
    QPointer<Emitter> button = new Emitter;
    QPointer<Emitter> other = new Emitter; // watched by the page too, but not the sender
    page->addTransition(button.data(), &Emitter::ping, next);
    page->addTransition(other.data(), &Emitter::ping, next);
    QObject::connect(page, &QState::exited, &machine, [&] {
        delete button.data();
        delete other.data();
    });
    int back = 0;
    Emitter emitter;
    next->addTransition(&emitter, &Emitter::ping, page);
    QObject::connect(page, &QState::entered, &machine, [&] { ++back; });
    machine.start();
    CHECK(waitFor([&] { return machine.isRunning(); }));
    button->ping();
    CHECK(!button && !other);
    CHECK(inConfig(machine, next));
    // The page can be entered again although the senders of its transitions are gone.
    emitter.ping();
    CHECK(inConfig(machine, page));
    CHECK(back == 2);
}

void testSignalBeforeStart() {
    // start() takes effect in the event loop; a signal emitted before that is not kept.
    QStateMachine machine;
    Emitter emitter;
    auto *s1 = new QState(&machine);
    auto *s2 = new QState(&machine);
    machine.setInitialState(s1);
    s1->addTransition(&emitter, &Emitter::ping, s2);
    machine.start();
    CHECK(!machine.isRunning());
    emitter.ping();
    CHECK(waitFor([&] { return machine.isRunning(); }));
    spin();
    CHECK(inConfig(machine, s1));
}

void testErrorWithoutErrorState() {
    QStateMachine machine;
    auto *s1 = new QState(&machine);
    auto *compound = new QState(&machine);
    new QState(compound); // a child, but no initial state
    machine.setInitialState(s1);
    addNamed(s1, QStringLiteral("go"), compound);
    int stopped = 0;
    QObject::connect(&machine, &QStateMachine::stopped, [&] { ++stopped; });
    machine.start();
    CHECK(waitFor([&] { return machine.isRunning(); }));
    machine.postEvent(new NamedEvent(QStringLiteral("go")));
    CHECK(waitFor([&] { return !machine.isRunning(); }));
    CHECK(machine.error() == QStateMachine::NoInitialStateError);
    CHECK(stopped == 1);
}

void testProperties() {
    QStateMachine machine;
    Lamp lamp;
    lamp.setBrightness(5);
    auto *off = new QState(&machine);
    auto *on = new QState(&machine);
    auto *blank = new QState(&machine);
    machine.setInitialState(off);
    on->assignProperty(&lamp, "brightness", 100);
    on->assignProperty(&lamp, "colour", QStringLiteral("white"));
    on->assignProperty(&lamp, "brightness", 80); // replaces the first value
    addNamed(off, QStringLiteral("on"), on);
    addNamed(on, QStringLiteral("blank"), blank);
    int assigned = 0;
    QObject::connect(on, &QState::propertiesAssigned, [&] { ++assigned; });
    machine.start();
    CHECK(waitFor([&] { return machine.isRunning(); }));
    machine.postEvent(new NamedEvent(QStringLiteral("on")));
    CHECK(waitFor([&] { return inConfig(machine, on); }));
    CHECK(lamp.brightness() == 80);
    CHECK(lamp.colour() == QStringLiteral("white"));
    CHECK(assigned == 1);
    machine.postEvent(new NamedEvent(QStringLiteral("blank")));
    CHECK(waitFor([&] { return inConfig(machine, blank); }));
    CHECK(lamp.brightness() == 80); // DontRestoreProperties by default

    // With RestoreProperties the old values come back when no state sets them any more.
    QStateMachine restoring;
    CHECK(restoring.globalRestorePolicy() == QState::DontRestoreProperties);
    restoring.setGlobalRestorePolicy(QState::RestoreProperties);
    Lamp other;
    other.setBrightness(7);
    auto *r1 = new QState(&restoring);
    auto *r2 = new QState(&restoring);
    auto *r3 = new QState(&restoring);
    r1->assignProperty(&other, "brightness", 50);
    r2->assignProperty(&other, "brightness", 60);
    restoring.setInitialState(r1);
    addNamed(r1, QStringLiteral("next"), r2);
    addNamed(r2, QStringLiteral("next"), r3);
    restoring.start();
    CHECK(waitFor([&] { return restoring.isRunning(); }));
    CHECK(other.brightness() == 50);
    restoring.postEvent(new NamedEvent(QStringLiteral("next")));
    CHECK(waitFor([&] { return inConfig(restoring, r2); }));
    CHECK(other.brightness() == 60);
    restoring.postEvent(new NamedEvent(QStringLiteral("next")));
    CHECK(waitFor([&] { return inConfig(restoring, r3); }));
    CHECK(other.brightness() == 7); // the value before any state set it
}

void testAnimations() {
    QStateMachine machine;
    Lamp lamp;
    auto *dark = new QState(&machine);
    auto *bright = new QState(&machine);
    machine.setInitialState(dark);
    dark->assignProperty(&lamp, "brightness", 0);
    bright->assignProperty(&lamp, "brightness", 100);
    auto *t = addNamed(dark, QStringLiteral("up"), bright);
    auto *animation = new QPropertyAnimation(&lamp, "brightness", &machine);
    animation->setDuration(80);
    t->addAnimation(animation);
    CHECK(t->animations() == QList<QAbstractAnimation *>{animation});
    int assigned = 0;
    QObject::connect(bright, &QState::propertiesAssigned, [&] { ++assigned; });
    machine.start();
    CHECK(waitFor([&] { return machine.isRunning(); }));
    machine.postEvent(new NamedEvent(QStringLiteral("up")));
    CHECK(waitFor([&] { return inConfig(machine, bright); }));
    CHECK(assigned == 0);
    CHECK(lamp.brightness() < 100);
    CHECK(animation->state() == QAbstractAnimation::Running);
    CHECK(waitFor([&] { return assigned == 1; }));
    CHECK(lamp.brightness() == 100);
    CHECK(!animation->endValue().isValid()); // the end value is reset afterwards

    // A default animation; leaving the state early sets the property to its target.
    QStateMachine second;
    Lamp lamp2;
    auto *a = new QState(&second);
    auto *b = new QState(&second);
    auto *c = new QState(&second);
    second.setInitialState(a);
    b->assignProperty(&lamp2, "brightness", 40);
    addNamed(a, QStringLiteral("b"), b);
    addNamed(b, QStringLiteral("c"), c);
    auto *slow = new QPropertyAnimation(&lamp2, "brightness", &second);
    slow->setDuration(5000);
    second.addDefaultAnimation(slow);
    CHECK(second.defaultAnimations().size() == 1);
    second.start();
    CHECK(waitFor([&] { return second.isRunning(); }));
    second.postEvent(new NamedEvent(QStringLiteral("b")));
    CHECK(waitFor([&] { return inConfig(second, b); }));
    CHECK(slow->state() == QAbstractAnimation::Running);
    second.postEvent(new NamedEvent(QStringLiteral("c")));
    CHECK(waitFor([&] { return inConfig(second, c); }));
    CHECK(slow->state() == QAbstractAnimation::Stopped);
    CHECK(lamp2.brightness() == 40);
    second.removeDefaultAnimation(slow);
    CHECK(second.defaultAnimations().isEmpty());

    // Not animated: set at once.
    second.setAnimated(false);
    CHECK(!second.isAnimated());
}

void testNestedMachine() {
    QStateMachine outer;
    auto *s1 = new QState(&outer);
    auto *inner = new QStateMachine;
    outer.addState(inner);
    CHECK(inner->machine() == &outer);
    auto *i1 = new QState(inner);
    inner->setInitialState(i1);
    outer.setInitialState(s1);
    addNamed(s1, QStringLiteral("in"), inner);
    outer.start();
    CHECK(waitFor([&] { return outer.isRunning(); }));
    outer.postEvent(new NamedEvent(QStringLiteral("in")));
    CHECK(waitFor([&] { return inner->isRunning(); }));
    CHECK(inner->configuration() == QSet<QAbstractState *>{i1});
    CHECK(outer.configuration() == QSet<QAbstractState *>{inner});
}

void testSettersAndRemoval() {
    QStateMachine machine;
    auto *s1 = new QState(&machine);
    auto *s2 = new QState(&machine);
    auto *s3 = new QState(&machine);
    QStateMachine elsewhere;
    auto *foreign = new QState(&elsewhere);
    auto *t = new NamedTransition(QStringLiteral("x"));
    t->setTargetState(foreign);
    s1->addTransition(t); // different machine: refused and deleted
    CHECK(s1->transitions().isEmpty());

    int changed = 0;
    auto *t2 = new NamedTransition(QStringLiteral("x"), s1);
    QObject::connect(t2, &QAbstractTransition::targetStatesChanged, [&] { ++changed; });
    t2->setTargetStates({s2, s3});
    CHECK(t2->targetStates() == (QList<QAbstractState *>{s2, s3}));
    CHECK(changed == 1);
    t2->setTargetStates({s2, s3});
    CHECK(changed == 1);
    s1->removeTransition(t2);
    CHECK(s1->transitions().isEmpty());
    CHECK(t2->sourceState() == nullptr);
    delete t2;

    auto *par = new QState(QState::ParallelStates, &machine);
    auto *child = new QState(par);
    par->setInitialState(child); // ignored for parallel states
    CHECK(par->initialState() == nullptr);
    CHECK(par->childMode() == QState::ParallelStates);
    s1->setInitialState(s2); // not a child: ignored
    CHECK(s1->initialState() == nullptr);
    machine.setErrorState(s3);
    CHECK(machine.errorState() == s3);
    machine.removeState(s3);
    CHECK(s3->parent() == nullptr);
    delete s3;
    machine.setRunning(true);
    CHECK(waitFor([&] { return !machine.isRunning() && machine.error() == QStateMachine::NoInitialStateError; }));
}

class CountingMachine : public QStateMachine {
public:
    int select = 0, microsteps = 0;

protected:
    void beginSelectTransitions(QEvent *) override { ++select; }
    void beginMicrostep(QEvent *) override { ++microsteps; }
};

void testHooks() {
    CountingMachine machine;
    auto *s1 = new QState(&machine);
    auto *s2 = new QState(&machine);
    machine.setInitialState(s1);
    addNamed(s1, QStringLiteral("go"), s2);
    machine.start();
    CHECK(waitFor([&] { return machine.isRunning(); }));
    CHECK(machine.microsteps == 1); // the initial step
    machine.postEvent(new NamedEvent(QStringLiteral("go")));
    CHECK(waitFor([&] { return inConfig(machine, s2); }));
    CHECK(machine.microsteps == 2);
    CHECK(machine.select >= 2);
}

void testWrappedAndSignalEventClone() {
    QObject object;
    QStateMachine::WrappedEvent wrapped(&object, new QEvent(QEvent::User));
    std::unique_ptr<QEvent> copy(wrapped.clone());
    auto *w = static_cast<QStateMachine::WrappedEvent *>(copy.get());
    CHECK(w->type() == QEvent::StateMachineWrapped);
    CHECK(w->object() == &object);
    CHECK(w->event() && w->event() != wrapped.event() && w->event()->type() == QEvent::User);
    QStateMachine::SignalEvent signal(&object, 3, {QVariant(1)});
    std::unique_ptr<QEvent> copy2(signal.clone());
    auto *s = static_cast<QStateMachine::SignalEvent *>(copy2.get());
    CHECK(s->type() == QEvent::StateMachineSignal);
    CHECK(s->sender() == &object && s->signalIndex() == 3 && s->arguments().value(0).toInt() == 1);
}

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    testBasics();
    testNoInitialState();
    testFinalStates();
    testHierarchyAndOrder();
    testInternalAndExternal();
    testParallel();
    testEventlessAndPriorities();
    testDelayedEvents();
    testSignalTransitions();
    testSignalArguments();
    testPlainSignalAndThreads();
    testOneEventForNestedSignalTransitions();
    testEventTransitions();
    testHistory();
    testSignalTransitionsFinishInTheEmission();
    testReenterActiveState();
    testDeepHistoryAcrossSiblings();
    testSignalDuringTransition();
    testSenderDeletedOnExit();
    testSignalBeforeStart();
    testErrorWithoutErrorState();
    testProperties();
    testAnimations();
    testNestedMachine();
    testSettersAndRemoval();
    testHooks();
    testWrappedAndSignalEventClone();
    if (g_failures) {
        std::printf("%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("All state machine tests passed\n");
    return 0;
}
