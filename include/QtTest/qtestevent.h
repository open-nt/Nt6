// MIT License - see LICENSE
#pragma once

// QTestEventList: a list of key presses, mouse actions and delays that can be played on a widget more than once,
// for instance as the data of a data-driven test. Needs Nt Widgets, like the QWidget overloads of QTest.

#include <QtTest/qtest_widgets.h>

#include <QtCore/qlist.h>
#include <QtCore/qpoint.h>
#include <QtCore/qstring.h>

/*!
    \class QTestEvent
    \inmodule QtTest
    \brief The QTestEvent class is the base of the events in a QTestEventList.

    \differences
    None.
    \enddifferences

    \sa QTestEventList
*/
class QTestEvent {
public:
    /*!
        Plays the event on \a w.
    */
    virtual void simulate(QWidget *w) = 0;
    /*!
        Returns a copy of the event, which the caller owns.
    */
    virtual QTestEvent *clone() const = 0;
    /*!
        Destroys the event.
    */
    virtual ~QTestEvent() = default;

protected:
    /*!
        Constructs an event; only subclasses do.
    */
    QTestEvent() = default;
    /*!
        Copies \a other; clone() uses it.
    */
    QTestEvent(const QTestEvent &other) = default;
    /*!
        Assigns \a other to this event and returns a reference to it.
    */
    QTestEvent &operator=(const QTestEvent &other) = default;
};

/*!
    \class QTestKeyEvent
    \inmodule QtTest
    \brief The QTestKeyEvent class is a key action in a QTestEventList.

    \sa QTestEventList::addKeyEvent()
*/
class QTestKeyEvent : public QTestEvent {
public:
    /*!
        Constructs an event that does \a action for \a key with \a modifiers
        held, after \a delay milliseconds.
    */
    QTestKeyEvent(QTest::KeyAction action, Qt::Key key, Qt::KeyboardModifiers modifiers, int delay)
        : m_action(action), m_key(key), m_modifiers(modifiers), m_delay(delay) {}
    /*!
        \overload
        Constructs an event that does \a action for the key that types
        \a ascii, with \a modifiers held, after \a delay milliseconds.
    */
    QTestKeyEvent(QTest::KeyAction action, char ascii, Qt::KeyboardModifiers modifiers, int delay)
        : m_action(action), m_ascii(ascii), m_modifiers(modifiers), m_delay(delay) {}
    /*!
        \reimp
    */
    QTestEvent *clone() const override { return new QTestKeyEvent(*this); }
    /*!
        \reimp
    */
    void simulate(QWidget *w) override {
        if (m_ascii == 0)
            QTest::keyEvent(m_action, w, m_key, m_modifiers, m_delay);
        else
            QTest::keyEvent(m_action, w, m_ascii, m_modifiers, m_delay);
    }

private:
    QTest::KeyAction m_action;
    Qt::Key m_key = Qt::Key_unknown;
    char m_ascii = 0;
    Qt::KeyboardModifiers m_modifiers;
    int m_delay;
};

/*!
    \class QTestKeyClicksEvent
    \inmodule QtTest
    \brief The QTestKeyClicksEvent class types a string in a QTestEventList.

    \sa QTestEventList::addKeyClicks()
*/
class QTestKeyClicksEvent : public QTestEvent {
public:
    /*!
        Constructs an event that types \a keys with \a modifiers held, waiting
        \a delay milliseconds before each key.
    */
    QTestKeyClicksEvent(const QString &keys, Qt::KeyboardModifiers modifiers, int delay)
        : m_keys(keys), m_modifiers(modifiers), m_delay(delay) {}
    /*!
        \reimp
    */
    QTestEvent *clone() const override { return new QTestKeyClicksEvent(*this); }
    /*!
        \reimp
    */
    void simulate(QWidget *w) override { QTest::keyClicks(w, m_keys, m_modifiers, m_delay); }

private:
    QString m_keys;
    Qt::KeyboardModifiers m_modifiers;
    int m_delay;
};

/*!
    \class QTestMouseEvent
    \inmodule QtTest
    \brief The QTestMouseEvent class is a mouse action in a QTestEventList.

    \sa QTestEventList::addMouseClick()
*/
class QTestMouseEvent : public QTestEvent {
public:
    /*!
        Constructs an event that does \a action with \a button at \a position
        (the center of the widget if null), with \a modifiers held, after
        \a delay milliseconds.
    */
    QTestMouseEvent(QTest::MouseAction action, Qt::MouseButton button, Qt::KeyboardModifiers modifiers, QPoint position,
                    int delay)
        : m_action(action), m_button(button), m_modifiers(modifiers), m_pos(position), m_delay(delay) {}
    /*!
        \reimp
    */
    QTestEvent *clone() const override { return new QTestMouseEvent(*this); }
    /*!
        \reimp
    */
    void simulate(QWidget *w) override { QTest::mouseEvent(m_action, w, m_button, m_modifiers, m_pos, m_delay); }

private:
    QTest::MouseAction m_action;
    Qt::MouseButton m_button;
    Qt::KeyboardModifiers m_modifiers;
    QPoint m_pos;
    int m_delay;
};

/*!
    \class QTestDelayEvent
    \inmodule QtTest
    \brief The QTestDelayEvent class is a pause in a QTestEventList.

    \sa QTestEventList::addDelay()
*/
class QTestDelayEvent : public QTestEvent {
public:
    /*!
        Constructs a pause of \a msecs milliseconds, during which events are
        processed.
    */
    explicit QTestDelayEvent(int msecs) : m_delay(msecs) {}
    /*!
        \reimp
    */
    QTestEvent *clone() const override { return new QTestDelayEvent(*this); }
    /*!
        \reimp
    */
    void simulate(QWidget *) override { QTest::qWait(m_delay); }

private:
    int m_delay;
};

/*!
    \class QTestEventList
    \inmodule QtTest
    \brief The QTestEventList class provides a list of GUI events.

    A QTestEventList holds key presses, typed strings, mouse actions and
    pauses, in order, and plays them on a widget with simulate(). As a value
    type it can be the data of a data-driven test.

    \code
    QTestEventList events;
    events.addKeyClicks("hello");
    events.addKeyClick(Qt::Key_Backspace);
    events.simulate(lineEdit);
    QCOMPARE(lineEdit->text(), QString("hell"));
    \endcode

    The list owns its events: copying it copies them, and clear() deletes
    them.

    \differences
    None.
    \enddifferences

    \sa QTest::keyClick(), QTest::mouseClick()
*/
class QTestEventList : public QList<QTestEvent *> {
public:
    /*!
        Constructs an empty list.
    */
    QTestEventList() = default;
    /*!
        Constructs a copy of \a other, with copies of its events.
    */
    QTestEventList(const QTestEventList &other) : QList<QTestEvent *>() {
        for (QTestEvent *e : other)
            append(e->clone());
    }
    /*!
        Replaces the events with copies of those of \a other.
    */
    QTestEventList &operator=(const QTestEventList &other) {
        if (this != &other) {
            QTestEventList copy(other);
            clear();
            swap(copy);
        }
        return *this;
    }
    /*!
        Destroys the list and its events.
    */
    ~QTestEventList() { clear(); }

    /*!
        Deletes the events and empties the list.
    */
    void clear() {
        for (QTestEvent *e : std::as_const(*this))
            delete e;
        QList<QTestEvent *>::clear();
    }

    /*!
        Adds a click of \a qtKey with \a modifiers held, after \a msecs milliseconds.
    */
    void addKeyClick(Qt::Key qtKey, Qt::KeyboardModifiers modifiers = Qt::NoModifier, int msecs = -1) {
        addKeyEvent(QTest::Click, qtKey, modifiers, msecs);
    }
    /*!
        Adds a press of \a qtKey with \a modifiers held, after \a msecs milliseconds.
    */
    void addKeyPress(Qt::Key qtKey, Qt::KeyboardModifiers modifiers = Qt::NoModifier, int msecs = -1) {
        addKeyEvent(QTest::Press, qtKey, modifiers, msecs);
    }
    /*!
        Adds a release of \a qtKey with \a modifiers held, after \a msecs milliseconds.
    */
    void addKeyRelease(Qt::Key qtKey, Qt::KeyboardModifiers modifiers = Qt::NoModifier, int msecs = -1) {
        addKeyEvent(QTest::Release, qtKey, modifiers, msecs);
    }
    /*!
        Adds \a action for \a qtKey with \a modifiers held, after \a msecs milliseconds.
    */
    void addKeyEvent(QTest::KeyAction action, Qt::Key qtKey, Qt::KeyboardModifiers modifiers = Qt::NoModifier,
                     int msecs = -1) {
        append(new QTestKeyEvent(action, qtKey, modifiers, msecs));
    }

    /*!
        \overload
        Adds a click of the key that types \a ascii.
    */
    void addKeyClick(char ascii, Qt::KeyboardModifiers modifiers = Qt::NoModifier, int msecs = -1) {
        addKeyEvent(QTest::Click, ascii, modifiers, msecs);
    }
    /*!
        \overload
        Adds a press of the key that types \a ascii.
    */
    void addKeyPress(char ascii, Qt::KeyboardModifiers modifiers = Qt::NoModifier, int msecs = -1) {
        addKeyEvent(QTest::Press, ascii, modifiers, msecs);
    }
    /*!
        \overload
        Adds a release of the key that types \a ascii.
    */
    void addKeyRelease(char ascii, Qt::KeyboardModifiers modifiers = Qt::NoModifier, int msecs = -1) {
        addKeyEvent(QTest::Release, ascii, modifiers, msecs);
    }
    /*!
        \overload
        Adds \a action for the key that types \a ascii.
    */
    void addKeyEvent(QTest::KeyAction action, char ascii, Qt::KeyboardModifiers modifiers = Qt::NoModifier,
                     int msecs = -1) {
        append(new QTestKeyEvent(action, ascii, modifiers, msecs));
    }

    /*!
        Adds typing \a keys with \a modifiers held, \a msecs milliseconds before each key.
    */
    void addKeyClicks(const QString &keys, Qt::KeyboardModifiers modifiers = Qt::NoModifier, int msecs = -1) {
        append(new QTestKeyClicksEvent(keys, modifiers, msecs));
    }

    /*!
        Adds a pause of \a msecs milliseconds.
    */
    void addDelay(int msecs) { append(new QTestDelayEvent(msecs)); }

    /*!
        Adds a press of \a button at \a pos with \a stateKey held, after \a delay milliseconds.
    */
    void addMousePress(Qt::MouseButton button, Qt::KeyboardModifiers stateKey = Qt::NoModifier, QPoint pos = QPoint(),
                       int delay = -1) {
        append(new QTestMouseEvent(QTest::MousePress, button, stateKey, pos, delay));
    }
    /*!
        Adds a release of \a button at \a pos with \a stateKey held, after \a delay milliseconds.
    */
    void addMouseRelease(Qt::MouseButton button, Qt::KeyboardModifiers stateKey = Qt::NoModifier, QPoint pos = QPoint(),
                         int delay = -1) {
        append(new QTestMouseEvent(QTest::MouseRelease, button, stateKey, pos, delay));
    }
    /*!
        Adds a click of \a button at \a pos with \a stateKey held, after \a delay milliseconds.
    */
    void addMouseClick(Qt::MouseButton button, Qt::KeyboardModifiers stateKey = Qt::NoModifier, QPoint pos = QPoint(),
                       int delay = -1) {
        append(new QTestMouseEvent(QTest::MouseClick, button, stateKey, pos, delay));
    }
    /*!
        Adds a double click of \a button at \a pos with \a stateKey held, after \a delay milliseconds.
    */
    void addMouseDClick(Qt::MouseButton button, Qt::KeyboardModifiers stateKey = Qt::NoModifier, QPoint pos = QPoint(),
                        int delay = -1) {
        append(new QTestMouseEvent(QTest::MouseDClick, button, stateKey, pos, delay));
    }
    /*!
        Adds a move of the mouse to \a pos, after \a delay milliseconds.
    */
    void addMouseMove(QPoint pos = QPoint(), int delay = -1) {
        append(new QTestMouseEvent(QTest::MouseMove, Qt::NoButton, Qt::KeyboardModifiers(), pos, delay));
    }

    /*!
        Plays the events on \a w, in order.
    */
    void simulate(QWidget *w) {
        for (QTestEvent *e : std::as_const(*this))
            e->simulate(w);
    }
};

Q_DECLARE_METATYPE(QTestEventList)
