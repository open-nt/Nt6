// MIT License - see LICENSE
#pragma once

#include "qquickitem_p.h"

#include <QtCore/qpointer.h>
#include <QtGui/qevent.h>
#include <QtQml/qqmllist.h>
#include <QtQuick/qquickitem.h>

// The "event" of the signals of Keys.
class QQuickKeyEvent : public QObject {
    Q_OBJECT
    Q_PROPERTY(int key READ key CONSTANT)
    Q_PROPERTY(QString text READ text CONSTANT)
    Q_PROPERTY(int modifiers READ modifiers CONSTANT)
    Q_PROPERTY(bool isAutoRepeat READ isAutoRepeat CONSTANT)
    Q_PROPERTY(int count READ count CONSTANT)
    Q_PROPERTY(quint32 nativeScanCode READ nativeScanCode CONSTANT)
    Q_PROPERTY(bool accepted READ isAccepted WRITE setAccepted)

public:
    QQuickKeyEvent() = default;
    void reset(const QKeyEvent *event);

    int key() const { return m_key; }
    QString text() const { return m_text; }
    int modifiers() const { return m_modifiers; }
    bool isAutoRepeat() const { return m_autoRepeat; }
    int count() const { return m_count; }
    quint32 nativeScanCode() const { return m_scanCode; }
    bool isAccepted() const { return m_accepted; }
    void setAccepted(bool accepted) { m_accepted = accepted; }

private:
    QString m_text;
    int m_key = 0;
    int m_modifiers = 0;
    int m_count = 1;
    quint32 m_scanCode = 0;
    bool m_autoRepeat = false;
    bool m_accepted = false;
};

// A key filter that adds itself to the chain of an item and leaves it when it goes.
class QQuickKeyFilterAttached : public QObject, public QQuickItemKeyFilter {
    Q_OBJECT
public:
    enum Priority { BeforeItem, AfterItem };
    Q_ENUM(Priority)

    explicit QQuickKeyFilterAttached(QObject *parent);
    ~QQuickKeyFilterAttached() override;

protected:
    QQuickItem *item() const { return m_item; }
    void passOn(QKeyEvent *event, bool press, bool post);

private:
    QPointer<QQuickItem> m_item;
};

// Keys: the attached handlers of the keys that an item gets.
class QQuickKeysAttached : public QQuickKeyFilterAttached {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(QQmlListProperty<QQuickItem> forwardTo READ forwardTo)
    Q_PROPERTY(Priority priority READ priority WRITE setPriority NOTIFY priorityChanged)

public:
    explicit QQuickKeysAttached(QObject *parent);
    ~QQuickKeysAttached() override;

    static QQuickKeysAttached *qmlAttachedProperties(QObject *object);

    bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    Priority priority() const { return m_priority; }
    void setPriority(Priority priority);
    QQmlListProperty<QQuickItem> forwardTo();

    void keyPressed(QKeyEvent *event, bool post) override;
    void keyReleased(QKeyEvent *event, bool post) override;

signals:
    void enabledChanged() { emitSignal(&QQuickKeysAttached::enabledChanged); }
    void priorityChanged() { emitSignal(&QQuickKeysAttached::priorityChanged); }
    void pressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::pressed, event); }
    void released(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::released, event); }
    void digit0Pressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::digit0Pressed, event); }
    void digit1Pressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::digit1Pressed, event); }
    void digit2Pressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::digit2Pressed, event); }
    void digit3Pressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::digit3Pressed, event); }
    void digit4Pressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::digit4Pressed, event); }
    void digit5Pressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::digit5Pressed, event); }
    void digit6Pressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::digit6Pressed, event); }
    void digit7Pressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::digit7Pressed, event); }
    void digit8Pressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::digit8Pressed, event); }
    void digit9Pressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::digit9Pressed, event); }
    void leftPressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::leftPressed, event); }
    void rightPressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::rightPressed, event); }
    void upPressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::upPressed, event); }
    void downPressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::downPressed, event); }
    void tabPressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::tabPressed, event); }
    void backtabPressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::backtabPressed, event); }
    void asteriskPressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::asteriskPressed, event); }
    void numberSignPressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::numberSignPressed, event); }
    void escapePressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::escapePressed, event); }
    void returnPressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::returnPressed, event); }
    void enterPressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::enterPressed, event); }
    void deletePressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::deletePressed, event); }
    void spacePressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::spacePressed, event); }
    void backPressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::backPressed, event); }
    void menuPressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::menuPressed, event); }
    void volumeUpPressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::volumeUpPressed, event); }
    void volumeDownPressed(QQuickKeyEvent *event) { emitSignal(&QQuickKeysAttached::volumeDownPressed, event); }

private:
    QQuickKeyEvent m_event;
    QList<QQuickItem *> m_forwardTo;
    Priority m_priority = BeforeItem;
    bool m_enabled = true;
    bool m_inForward = false;
};

// KeyNavigation: the items that the arrow and tab keys move the focus to.
class QQuickKeyNavigationAttached : public QQuickKeyFilterAttached {
    Q_OBJECT
    Q_PROPERTY(QQuickItem *left READ left WRITE setLeft NOTIFY leftChanged)
    Q_PROPERTY(QQuickItem *right READ right WRITE setRight NOTIFY rightChanged)
    Q_PROPERTY(QQuickItem *up READ up WRITE setUp NOTIFY upChanged)
    Q_PROPERTY(QQuickItem *down READ down WRITE setDown NOTIFY downChanged)
    Q_PROPERTY(QQuickItem *tab READ tab WRITE setTab NOTIFY tabChanged)
    Q_PROPERTY(QQuickItem *backtab READ backtab WRITE setBacktab NOTIFY backtabChanged)
    Q_PROPERTY(Priority priority READ priority WRITE setPriority NOTIFY priorityChanged)

public:
    explicit QQuickKeyNavigationAttached(QObject *parent);
    ~QQuickKeyNavigationAttached() override;

    static QQuickKeyNavigationAttached *qmlAttachedProperties(QObject *object);

    QQuickItem *left() const { return m_left; }
    void setLeft(QQuickItem *item);
    QQuickItem *right() const { return m_right; }
    void setRight(QQuickItem *item);
    QQuickItem *up() const { return m_up; }
    void setUp(QQuickItem *item);
    QQuickItem *down() const { return m_down; }
    void setDown(QQuickItem *item);
    QQuickItem *tab() const { return m_tab; }
    void setTab(QQuickItem *item);
    QQuickItem *backtab() const { return m_backtab; }
    void setBacktab(QQuickItem *item);
    Priority priority() const { return m_priority; }
    void setPriority(Priority priority);

    void keyPressed(QKeyEvent *event, bool post) override;
    void keyReleased(QKeyEvent *event, bool post) override;

signals:
    void leftChanged() { emitSignal(&QQuickKeyNavigationAttached::leftChanged); }
    void rightChanged() { emitSignal(&QQuickKeyNavigationAttached::rightChanged); }
    void upChanged() { emitSignal(&QQuickKeyNavigationAttached::upChanged); }
    void downChanged() { emitSignal(&QQuickKeyNavigationAttached::downChanged); }
    void tabChanged() { emitSignal(&QQuickKeyNavigationAttached::tabChanged); }
    void backtabChanged() { emitSignal(&QQuickKeyNavigationAttached::backtabChanged); }
    void priorityChanged() { emitSignal(&QQuickKeyNavigationAttached::priorityChanged); }

private:
    QQuickItem *targetFor(int key) const;

    QPointer<QQuickItem> m_left;
    QPointer<QQuickItem> m_right;
    QPointer<QQuickItem> m_up;
    QPointer<QQuickItem> m_down;
    QPointer<QQuickItem> m_tab;
    QPointer<QQuickItem> m_backtab;
    Priority m_priority = BeforeItem;
};

// FocusScope: an item that keeps the focus of the items inside it apart from the rest of the scene.
class QQuickFocusScope : public QQuickItem {
    Q_OBJECT
public:
    explicit QQuickFocusScope(QQuickItem *parent = nullptr);
    ~QQuickFocusScope() override;
};
