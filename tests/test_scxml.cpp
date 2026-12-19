// MIT License - see LICENSE
#include "statemachine_classes.h"

#include <QtCore>
#include <QtScxml>

#include <cstdio>
#include <memory>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

namespace {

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

std::unique_ptr<QScxmlStateMachine> load(const char *document) {
    QByteArray bytes(document);
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::ReadOnly);
    std::unique_ptr<QScxmlStateMachine> machine(QScxmlStateMachine::fromData(&buffer, QStringLiteral("test.scxml")));
    for (const QScxmlError &error : machine->parseErrors())
        std::printf("  parse error: %s\n", qPrintable(error.toString()));
    return machine;
}

void testTrafficLight() {
    auto machine = load(R"xml(<?xml version="1.0"?>
<scxml xmlns="http://www.w3.org/2005/07/scxml" version="1.0" name="light" initial="red">
    <state id="red"><transition event="next" target="green"/></state>
    <state id="green"><transition event="next" target="yellow"/></state>
    <state id="yellow">
        <transition event="next" target="red"/>
        <transition event="off" target="done"/>
    </state>
    <final id="done"/>
</scxml>)xml");
    CHECK(machine->parseErrors().isEmpty());
    CHECK(machine->name() == QStringLiteral("light"));
    CHECK(!machine->sessionId().isEmpty());
    CHECK(!machine->isInvoked());
    CHECK(qobject_cast<QScxmlNullDataModel *>(machine->dataModel()));
    CHECK((machine->stateNames() == QStringList{QStringLiteral("red"), QStringLiteral("green"),
                                                QStringLiteral("yellow"), QStringLiteral("done")}));
    QList<bool> red;
    machine->connectToState(QStringLiteral("red"), [&red](bool active) { red.append(active); });
    Lamp lamp;
    int stable = 0, finished = 0;
    QObject::connect(machine.get(), &QScxmlStateMachine::reachedStableState, [&] { ++stable; });
    QObject::connect(machine.get(), &QScxmlStateMachine::finished, [&] { ++finished; });
    QList<bool> running;
    QObject::connect(machine.get(), &QScxmlStateMachine::runningChanged, [&](bool r) { running.append(r); });

    machine->start();
    CHECK(waitFor([&] { return machine->isRunning(); }));
    CHECK(machine->isInitialized());
    CHECK(machine->isActive(QStringLiteral("red")));
    CHECK(machine->activeStateNames() == QStringList{QStringLiteral("red")});
    CHECK(stable >= 1);
    machine->submitEvent(QStringLiteral("next"));
    CHECK(waitFor([&] { return machine->isActive(QStringLiteral("green")); }));
    CHECK((red == QList<bool>{true, false}));
    machine->submitEvent(QStringLiteral("next"));
    machine->submitEvent(QStringLiteral("off"));
    CHECK(waitFor([&] { return finished == 1; }));
    CHECK(!machine->isRunning());
    CHECK((running == QList<bool>{true, false}));
}

void testParseErrors() {
    auto unknownTarget = load(R"xml(<scxml xmlns="http://www.w3.org/2005/07/scxml" version="1.0">
    <state id="a"><transition event="e" target="nowhere"/></state>
</scxml>)xml");
    CHECK(!unknownTarget->parseErrors().isEmpty());
    unknownTarget->start();
    spin();
    CHECK(!unknownTarget->isRunning());

    auto broken = load("<scxml xmlns=\"http://www.w3.org/2005/07/scxml\"><state id=\"a\"></scxml>");
    CHECK(!broken->parseErrors().isEmpty());

    auto invoke = load(R"xml(<scxml xmlns="http://www.w3.org/2005/07/scxml" version="1.0">
    <state id="a"><invoke type="scxml" src="other.scxml"/></state>
</scxml>)xml");
    CHECK(!invoke->parseErrors().isEmpty());
    CHECK(invoke->parseErrors().first().isValid());
    CHECK(invoke->parseErrors().first().toString().contains(QStringLiteral("test.scxml")));

    std::unique_ptr<QScxmlStateMachine> missing(QScxmlStateMachine::fromFile(QStringLiteral("/no/such/file.scxml")));
    CHECK(missing->parseErrors().size() == 1);

    QScxmlError error(QStringLiteral("f.scxml"), 3, 7, QStringLiteral("bad"));
    CHECK(error.line() == 3 && error.column() == 7);
    CHECK(error.toString() == QStringLiteral("f.scxml:3:7: error: bad"));
    CHECK(!QScxmlError().isValid());
}

void testEcmaScript() {
    auto machine = load(R"xml(<scxml xmlns="http://www.w3.org/2005/07/scxml" version="1.0" datamodel="ecmascript">
    <datamodel>
        <data id="count" expr="0"/>
        <data id="limit" expr="3"/>
        <data id="items">[1, 2, 3, 4]</data>
        <data id="sum" expr="0"/>
        <data id="grade" expr="''"/>
        <data id="received"/>
    </datamodel>
    <script>var scripted = 'yes';</script>
    <state id="counting">
        <onentry>
            <foreach array="items" item="item" index="i"><assign location="sum" expr="sum + item"/></foreach>
            <log label="entered" expr="'sum=' + sum"/>
        </onentry>
        <transition event="tick" cond="count &lt; limit">
            <assign location="count" expr="count + 1"/>
        </transition>
        <transition event="tick" target="grading"/>
        <transition event="data"><assign location="received" expr="_event.data.value"/></transition>
    </state>
    <state id="grading">
        <onentry>
            <if cond="sum &gt; 100"><assign location="grade" expr="'big'"/>
            <elseif cond="sum &gt; 5"/><assign location="grade" expr="'medium'"/>
            <else/><assign location="grade" expr="'small'"/></if>
        </onentry>
        <transition cond="In('grading') &amp;&amp; grade == 'medium'" target="done"/>
    </state>
    <final id="done"/>
</scxml>)xml");
    CHECK(machine->parseErrors().isEmpty());
    CHECK(qobject_cast<QScxmlEcmaScriptDataModel *>(machine->dataModel()));
    machine->setInitialValues(QVariantMap{{QStringLiteral("limit"), 2}});
    CHECK(machine->initialValues().value(QStringLiteral("limit")).toInt() == 2);
    QStringList logs;
    QObject::connect(machine.get(), &QScxmlStateMachine::log,
                     [&](const QString &label, const QString &msg) { logs.append(label + QLatin1Char(':') + msg); });
    int finished = 0;
    QObject::connect(machine.get(), &QScxmlStateMachine::finished, [&] { ++finished; });
    machine->start();
    CHECK(waitFor([&] { return machine->isRunning(); }));
    QScxmlDataModel *model = machine->dataModel();
    CHECK(model->scxmlProperty(QStringLiteral("sum")).toInt() == 10);
    CHECK(model->scxmlProperty(QStringLiteral("scripted")).toString() == QStringLiteral("yes"));
    CHECK(model->hasScxmlProperty(QStringLiteral("count")));
    CHECK((logs == QStringList{QStringLiteral("entered:sum=10")}));
    machine->submitEvent(QStringLiteral("data"), QVariantMap{{QStringLiteral("value"), 42}});
    CHECK(waitFor([&] { return model->scxmlProperty(QStringLiteral("received")).toInt() == 42; }));
    CHECK(logs.size() == 1); // a transition without a target does not leave the state
    machine->submitEvent(QStringLiteral("tick"));
    machine->submitEvent(QStringLiteral("tick"));
    CHECK(waitFor([&] { return model->scxmlProperty(QStringLiteral("count")).toInt() == 2; }));
    CHECK(machine->isActive(QStringLiteral("counting")));
    machine->submitEvent(QStringLiteral("tick")); // count == limit: to grading, then eventlessly to done
    CHECK(waitFor([&] { return finished == 1; }));
    CHECK(model->scxmlProperty(QStringLiteral("grade")).toString() == QStringLiteral("medium"));
    CHECK(model->setScxmlProperty(QStringLiteral("count"), 7, QString()));
    CHECK(model->scxmlProperty(QStringLiteral("count")).toInt() == 7);
}

void testSendAndCancel() {
    auto machine = load(R"xml(<scxml xmlns="http://www.w3.org/2005/07/scxml" version="1.0" datamodel="ecmascript">
    <datamodel><data id="sendid"/><data id="order" expr="''"/></datamodel>
    <state id="waiting">
        <onentry>
            <send event="late" delay="40ms" idlocation="sendid"/>
            <send event="never" delay="20ms" id="cancelme"/>
            <cancel sendid="cancelme"/>
            <send event="ext"/>
            <send event="int" target="#_internal"/>
            <raise event="raised"/>
            <send event="notify" type="qt:signal"><param name="code" expr="7"/></send>
        </onentry>
        <transition event="raised"><assign location="order" expr="order + 'r'"/></transition>
        <transition event="int"><assign location="order" expr="order + 'i'"/></transition>
        <transition event="ext"><assign location="order" expr="order + 'e'"/></transition>
        <transition event="never" target="wrong"/>
        <transition event="late" target="arrived"/>
    </state>
    <state id="wrong"/>
    <state id="arrived">
        <onentry><send event="bye" type="qt:signal"><content expr="'see you'"/></send></onentry>
    </state>
</scxml>)xml");
    CHECK(machine->parseErrors().isEmpty());
    QList<int> codes;
    machine->connectToEvent(QStringLiteral("notify"), [&codes](const QScxmlEvent &event) {
        codes.append(event.data().toMap().value(QStringLiteral("code")).toInt());
    });
    QString bye;
    Lamp context;
    machine->connectToEvent(QStringLiteral("bye"), &context,
                            [&bye](const QScxmlEvent &event) { bye = event.data().toString(); });
    machine->start();
    CHECK(waitFor([&] { return machine->isRunning(); }));
    QScxmlDataModel *model = machine->dataModel();
    // The raised and the #_internal events go before the external one, in the order they were queued.
    CHECK(waitFor([&] { return model->scxmlProperty(QStringLiteral("order")).toString().size() == 3; }));
    CHECK(model->scxmlProperty(QStringLiteral("order")).toString() == QStringLiteral("ire"));
    CHECK(codes == QList<int>{7});
    CHECK(model->scxmlProperty(QStringLiteral("sendid")).toString().startsWith(QStringLiteral("send_")));
    CHECK(waitFor([&] { return machine->isActive(QStringLiteral("arrived")); }));
    CHECK(!machine->isActive(QStringLiteral("wrong")));
    CHECK(bye == QStringLiteral("see you"));
    CHECK(machine->isDispatchableTarget(QStringLiteral("#_internal")));
    CHECK(machine->isDispatchableTarget(QStringLiteral("#_scxml_") + machine->sessionId()));
    CHECK(!machine->isDispatchableTarget(QStringLiteral("#_parent")));
}

void testSubmitDelayed() {
    auto machine = load(R"xml(<scxml xmlns="http://www.w3.org/2005/07/scxml" version="1.0">
    <state id="a"><transition event="go" target="b"/><transition event="cancelled" target="c"/></state>
    <state id="b"/>
    <state id="c"/>
</scxml>)xml");
    machine->start();
    CHECK(waitFor([&] { return machine->isRunning(); }));
    auto *cancelled = new QScxmlEvent;
    cancelled->setName(QStringLiteral("cancelled"));
    cancelled->setDelay(20);
    cancelled->setSendId(QStringLiteral("c1"));
    machine->submitEvent(cancelled);
    machine->cancelDelayedEvent(QStringLiteral("c1"));
    auto *go = new QScxmlEvent;
    go->setName(QStringLiteral("go"));
    go->setDelay(40);
    machine->submitEvent(go);
    spin(25);
    CHECK(machine->isActive(QStringLiteral("a")));
    CHECK(waitFor([&] { return machine->isActive(QStringLiteral("b")); }));
}

void testParallelHistoryAndDoneData() {
    auto machine = load(R"xml(<scxml xmlns="http://www.w3.org/2005/07/scxml" version="1.0" datamodel="ecmascript">
    <datamodel><data id="result"/><data id="doneCount" expr="0"/></datamodel>
    <state id="work" initial="both">
        <history id="hist" type="deep"><transition target="both"/></history>
        <parallel id="both">
            <state id="left">
                <state id="l1"><transition event="l" target="l2"/></state>
                <state id="l2"><transition event="l" target="lf"/></state>
                <final id="lf"><donedata><param name="side" expr="'left'"/></donedata></final>
                <transition event="done.state.left"><assign location="result" expr="_event.data.side"/></transition>
            </state>
            <state id="right">
                <state id="r1"><transition event="r" target="rf"/></state>
                <final id="rf"/>
            </state>
            <transition event="done.state.both" target="finished"/>
        </parallel>
        <transition event="pause" target="paused"/>
    </state>
    <state id="paused"><transition event="resume" target="hist"/></state>
    <state id="finished"/>
</scxml>)xml");
    CHECK(machine->parseErrors().isEmpty());
    machine->start();
    CHECK(waitFor([&] { return machine->isRunning(); }));
    CHECK((machine->activeStateNames() == QStringList{QStringLiteral("l1"), QStringLiteral("r1")}));
    CHECK((machine->activeStateNames(false) == QStringList{QStringLiteral("work"), QStringLiteral("both"),
                                                           QStringLiteral("left"), QStringLiteral("l1"),
                                                           QStringLiteral("right"), QStringLiteral("r1")}));
    machine->submitEvent(QStringLiteral("l"));
    CHECK(waitFor([&] { return machine->isActive(QStringLiteral("l2")); }));
    machine->submitEvent(QStringLiteral("pause"));
    CHECK(waitFor([&] { return machine->isActive(QStringLiteral("paused")); }));
    machine->submitEvent(QStringLiteral("resume")); // deep history: l2 and r1 again
    CHECK(waitFor([&] { return machine->isActive(QStringLiteral("l2")); }));
    CHECK(machine->isActive(QStringLiteral("r1")));
    machine->submitEvent(QStringLiteral("l"));
    CHECK(waitFor([&] {
        return machine->dataModel()->scxmlProperty(QStringLiteral("result")).toString() == QStringLiteral("left");
    }));
    CHECK(machine->isActive(QStringLiteral("work")));
    machine->submitEvent(QStringLiteral("r"));
    CHECK(waitFor([&] { return machine->isActive(QStringLiteral("finished")); }));
}

void testErrorsAndInitial() {
    auto machine =
        load(R"xml(<scxml xmlns="http://www.w3.org/2005/07/scxml" version="1.0" datamodel="ecmascript" initial="deep">
    <state id="outer">
        <state id="first"/>
        <state id="deep">
            <onentry><assign location="undeclared" expr="1"/><raise event="notreached"/></onentry>
            <transition event="error.execution" target="recovered"/>
            <transition event="notreached" target="wrong"/>
        </state>
    </state>
    <state id="recovered">
        <initial><transition target="r2"><raise event="fromInitial"/></transition></initial>
        <state id="r1"/>
        <state id="r2"><transition event="fromInitial" target="r1"/></state>
    </state>
    <state id="wrong"/>
</scxml>)xml");
    CHECK(machine->parseErrors().isEmpty());
    // The initial state is a grandchild; the made-up state that leads there is not listed.
    CHECK(!machine->stateNames().contains(QString()));
    machine->start();
    CHECK(waitFor([&] { return machine->isActive(QStringLiteral("r1")); }));
    CHECK(!machine->isActive(QStringLiteral("wrong")));
}

void testNullDataModel() {
    auto machine = load(R"xml(<scxml xmlns="http://www.w3.org/2005/07/scxml" version="1.0">
    <parallel id="p">
        <state id="a"><state id="a1"><transition event="go" target="a2"/></state><state id="a2"/></state>
        <state id="b"><state id="b1"><transition cond="In('a2')" target="b2"/></state><state id="b2"/></state>
    </parallel>
</scxml>)xml");
    CHECK(machine->parseErrors().isEmpty());
    QScxmlNullDataModel model;
    bool ok = true;
    CHECK(!model.evaluateToBool(QStringLiteral("1 + 1"), &ok) && !ok);
    machine->start();
    CHECK(waitFor([&] { return machine->isRunning(); }));
    CHECK(machine->isActive(QStringLiteral("b1")));
    machine->submitEvent(QStringLiteral("go"));
    CHECK(waitFor([&] { return machine->isActive(QStringLiteral("b2")); }));

    auto noData = load(R"xml(<scxml xmlns="http://www.w3.org/2005/07/scxml" version="1.0">
    <datamodel><data id="x" expr="1"/></datamodel><state id="s"/>
</scxml>)xml");
    CHECK(!noData->parseErrors().isEmpty());
}

void testLateBinding() {
    auto machine =
        load(R"xml(<scxml xmlns="http://www.w3.org/2005/07/scxml" version="1.0" datamodel="ecmascript" binding="late">
    <datamodel><data id="early" expr="1"/></datamodel>
    <state id="a"><transition event="go" target="b"/></state>
    <state id="b"><datamodel><data id="late" expr="early + 1"/></datamodel></state>
</scxml>)xml");
    machine->start();
    CHECK(waitFor([&] { return machine->isRunning(); }));
    QScxmlDataModel *model = machine->dataModel();
    CHECK(model->scxmlProperty(QStringLiteral("early")).toInt() == 1);
    CHECK(!model->hasScxmlProperty(QStringLiteral("late")));
    machine->submitEvent(QStringLiteral("go"));
    CHECK(waitFor([&] { return model->hasScxmlProperty(QStringLiteral("late")); }));
    CHECK(model->scxmlProperty(QStringLiteral("late")).toInt() == 2);
}

void testEvent() {
    QScxmlEvent event;
    CHECK(event.eventType() == QScxmlEvent::ExternalEvent);
    CHECK(event.scxmlType() == QStringLiteral("external"));
    event.setName(QStringLiteral("error.execution"));
    event.setEventType(QScxmlEvent::PlatformEvent);
    event.setErrorMessage(QStringLiteral("oops"));
    CHECK(event.isErrorEvent());
    CHECK(event.errorMessage() == QStringLiteral("oops"));
    CHECK(event.scxmlType() == QStringLiteral("platform"));
    event.setEventType(QScxmlEvent::InternalEvent);
    CHECK(event.scxmlType() == QStringLiteral("internal"));
    CHECK(!event.isErrorEvent());
    event.setOrigin(QStringLiteral("o"));
    event.setOriginType(QStringLiteral("t"));
    event.setInvokeId(QStringLiteral("i"));
    event.setDelay(5);
    QScxmlEvent copy = event;
    CHECK(copy.origin() == QStringLiteral("o") && copy.originType() == QStringLiteral("t"));
    CHECK(copy.invokeId() == QStringLiteral("i") && copy.delay() == 5);
    copy.clear();
    CHECK(copy.name().isEmpty() && copy.delay() == 0);
}

void testDescriptors() {
    auto machine = load(R"xml(<scxml xmlns="http://www.w3.org/2005/07/scxml" version="1.0">
    <state id="s0"><transition event="door.*" target="s1"/></state>
    <state id="s1"><transition event="alarm. bell" target="s2"/></state>
    <state id="s2"><transition event="*" target="s3"/></state>
    <state id="s3"/>
</scxml>)xml");
    Lamp lamp;
    machine->connectToState(QStringLiteral("s3"), &lamp, SLOT(setOn(bool)));
    machine->start();
    CHECK(waitFor([&] { return machine->isRunning(); }));
    machine->submitEvent(QStringLiteral("doorway")); // not door
    machine->submitEvent(QStringLiteral("door.open"));
    CHECK(waitFor([&] { return machine->isActive(QStringLiteral("s1")); }));
    machine->submitEvent(QStringLiteral("alarming"));
    machine->submitEvent(QStringLiteral("bell"));
    CHECK(waitFor([&] { return machine->isActive(QStringLiteral("s2")); }));
    machine->submitEvent(QStringLiteral("anything.at.all"));
    CHECK(waitFor([&] { return machine->isActive(QStringLiteral("s3")); }));
    CHECK(lamp.isOn());
}

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    testTrafficLight();
    testParseErrors();
    testEcmaScript();
    testSendAndCancel();
    testSubmitDelayed();
    testParallelHistoryAndDoneData();
    testErrorsAndInitial();
    testNullDataModel();
    testLateBinding();
    testEvent();
    testDescriptors();
    if (g_failures) {
        std::printf("%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("All SCXML tests passed\n");
    return 0;
}
