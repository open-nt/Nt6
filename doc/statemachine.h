// MIT License - see LICENSE
//
// Overview page about Nt State Machine and Nt SCXML for the NDoc documentation. This file holds only a
// documentation comment and is not part of the library.

/*!
    \page nt-statemachine.html
    \title Using Nt State Machine and Nt SCXML
    \ingroup guides
    \brief Hierarchical state machines in C++, and SCXML documents read at run time.

    Nt State Machine is Qt's State Machine framework: QStateMachine runs a tree of QState, QFinalState and
    QHistoryState objects, moved by QSignalTransition, QEventTransition and transitions of your own. Nt SCXML
    reads W3C SCXML documents into such a tree and runs them with QScxmlStateMachine. Both are written in Nt; the
    machine follows the algorithm of the SCXML recommendation.

    \section1 Building

    \code
    find_package(Nt6 REQUIRED COMPONENTS StateMachine Scxml)   # or find_package(Qt6 COMPONENTS StateMachine Scxml)
    target_link_libraries(app PRIVATE Nt6::StateMachine Nt6::Scxml)
    \endcode

    Nt State Machine depends on Nt Core only. Nt SCXML adds Nt Qml, for the JavaScript of the \c ecmascript data
    model.

    \section1 A State Machine in C++

    \code
    QStateMachine machine;
    auto *stopped = new QState(&machine);
    auto *playing = new QState(&machine);
    auto *paused = new QState(&machine);
    stopped->addTransition(playButton, &QPushButton::clicked, playing);
    playing->addTransition(pauseButton, &QPushButton::clicked, paused);
    paused->addTransition(playButton, &QPushButton::clicked, playing);
    playing->assignProperty(statusLabel, "text", QStringLiteral("Playing"));
    paused->assignProperty(statusLabel, "text", QStringLiteral("Paused"));
    machine.setInitialState(stopped);
    machine.start();
    \endcode

    \list
    \li Child states: a QState with children enters its initialState(); with QState::ParallelStates all its
        children are active together. A QFinalState child makes its parent emit QState::finished().
    \li History: a QHistoryState returns to the children that were active when its parent was left.
    \li Events of your own: post them with QStateMachine::postEvent() or postDelayedEvent(), and give a
        subclass of QAbstractTransition an eventTest() for them.
    \li When a transition runs: a signal emitted in the thread of the machine moves it before the emission
        returns. A signal emitted while a transition is running waits until that transition is complete.
        Events from QStateMachine::postEvent(), and QStateMachine::start() itself, wait for the event loop; a
        signal emitted before the machine has started is not kept.
    \li Properties and animations: QState::assignProperty() sets properties on entry; a QPropertyAnimation
        added to the transition, or as a default animation, animates them.
    \li Errors: a missing initial state, or a history state without a default state, sends the machine to the
        errorState() of the state or an ancestor, or stops it.
    \endlist

    \section1 A State Machine in SCXML

    \code
    <scxml xmlns="http://www.w3.org/2005/07/scxml" version="1.0" datamodel="ecmascript" initial="red">
        <datamodel><data id="cycles" expr="0"/></datamodel>
        <state id="red"><transition event="timer" target="green"/></state>
        <state id="green"><transition event="timer" target="yellow"/></state>
        <state id="yellow">
            <onexit><assign location="cycles" expr="cycles + 1"/></onexit>
            <transition event="timer" target="red"/>
        </state>
    </scxml>
    \endcode

    \code
    QScxmlStateMachine *machine = QScxmlStateMachine::fromFile(QStringLiteral("trafficlight.scxml"));
    for (const QScxmlError &error : machine->parseErrors())
        qWarning("%s", qPrintable(error.toString()));
    machine->connectToState(QStringLiteral("red"), [](bool active) { qDebug() << "red" << active; });
    machine->start();
    machine->submitEvent(QStringLiteral("timer"));
    \endcode

    The document may use \c{<state>}, \c{<parallel>}, \c{<final>}, \c{<history>}, \c{<initial>},
    \c{<transition>}, \c{<onentry>}, \c{<onexit>}, \c{<datamodel>}, \c{<donedata>} and the executable content
    \c{<raise>}, \c{<send>}, \c{<log>}, \c{<assign>}, \c{<cancel>}, \c{<if>}, \c{<foreach>} and \c{<script>}.
    \c{<send type="qt:signal">} reaches the functions connected with QScxmlStateMachine::connectToEvent().

    \section1 What Is Not There

    \c QKeyEventTransition and \c QMouseEventTransition, the QML types of both modules, \c{<invoke>}, \c qscxmlc
    and the C++ data model. The classes list their other differences.

    \sa QStateMachine, QScxmlStateMachine
*/
