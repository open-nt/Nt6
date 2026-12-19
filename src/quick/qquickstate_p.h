// MIT License - see LICENSE
#pragma once

#include <QtCore/qabstractanimation.h>
#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qset.h>
#include <QtCore/qvariant.h>
#include <QtQml/qqmllist.h>
#include <QtQml/qqmlparserstatus.h>
#include <QtQml/qqmlproperty.h>
#include <QtQuick/qquickitem.h>

#include "qqmlengine_p.h"

#include <functional>

class QQuickStateGroup;
class QQuickTransition;
class QQuickAbstractAnimation;

// One change a state makes: a property to a value, or a binding, and back.
struct QQuickStateAction {
    QQmlProperty property;
    QVariant fromValue;
    QVariant toValue;
    QtQmlPrivate::Binding *fromBinding = nullptr; // the binding the state took away, to restore
    QtQmlPrivate::Binding *toBinding = nullptr;   // the binding the state sets
    bool restore = true;
    std::function<void()> apply; // for changes other than property values (scripts, parents)
    std::function<void()> revert;
};

// A change in a State: PropertyChanges, StateChangeScript.
class QQuickStateOperation : public QObject {
    Q_OBJECT
public:
    explicit QQuickStateOperation(QObject *parent = nullptr);
    ~QQuickStateOperation() override;
    virtual QList<QQuickStateAction> actions() = 0;
};

class QQuickState : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(bool when READ when WRITE setWhen NOTIFY whenChanged)
    Q_PROPERTY(QString extend READ extends WRITE setExtends NOTIFY extendChanged)
    Q_PROPERTY(QQmlListProperty<QQuickStateOperation> changes READ changes)
    Q_CLASSINFO("DefaultProperty", "changes")

public:
    explicit QQuickState(QObject *parent = nullptr);
    ~QQuickState() override;

    QString name() const { return m_name; }
    void setName(const QString &name);
    bool when() const { return m_when; }
    void setWhen(bool when);
    bool isWhenKnown() const { return m_whenSet; }
    QString extends() const { return m_extends; }
    void setExtends(const QString &name);
    QQmlListProperty<QQuickStateOperation> changes();
    const QList<QQuickStateOperation *> &operations() const { return m_changes; }

    QQuickStateGroup *stateGroup() const { return m_group; }
    void setStateGroup(QQuickStateGroup *group) { m_group = group; }

signals:
    void nameChanged() { emitSignal(&QQuickState::nameChanged); }
    void whenChanged() { emitSignal(&QQuickState::whenChanged); }
    void extendChanged() { emitSignal(&QQuickState::extendChanged); }
    void completed() { emitSignal(&QQuickState::completed); }

private:
    QString m_name;
    QString m_extends;
    bool m_when = false;
    bool m_whenSet = false;
    QList<QQuickStateOperation *> m_changes;
    QQuickStateGroup *m_group = nullptr;
};

class QQuickStateGroup : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(QString state READ state WRITE setState NOTIFY stateChanged)
    Q_PROPERTY(QQmlListProperty<QQuickState> states READ statesProperty DESIGNABLE false)
    Q_PROPERTY(QQmlListProperty<QQuickTransition> transitions READ transitionsProperty DESIGNABLE false)

public:
    explicit QQuickStateGroup(QObject *parent = nullptr);
    ~QQuickStateGroup() override;

    QString state() const { return m_current; }
    void setState(const QString &state);
    QQmlListProperty<QQuickState> statesProperty();
    QQmlListProperty<QQuickTransition> transitionsProperty();
    QQuickState *findState(const QString &name) const;
    const QList<QQuickState *> &states() const { return m_states; }

    void classBegin() override;
    void componentComplete() override;

    // Picks the state whose `when` holds, after one changed.
    void updateAutoState();

signals:
    void stateChanged(const QString &state) { emitSignal(&QQuickStateGroup::stateChanged, state); }

private:
    static void appendState(QQmlListProperty<QQuickState> *list, QQuickState *state);
    static qsizetype countStates(QQmlListProperty<QQuickState> *list);
    static QQuickState *stateAt(QQmlListProperty<QQuickState> *list, qsizetype index);
    static void clearStates(QQmlListProperty<QQuickState> *list);

    void goToState(const QString &name);
    QList<QQuickStateAction> actionsOf(const QString &name, QSet<QString> *seen);
    QQuickTransition *findTransition(const QString &from, const QString &to) const;
    void revert(const QQuickStateAction &action);

    QList<QQuickState *> m_states;
    QList<QQuickTransition *> m_transitions;
    QString m_current;
    QString m_pending;
    bool m_pendingSet = false;
    bool m_complete = true;
    bool m_explicit = false;
    QList<QQuickStateAction> m_applied;
    QPointer<QQuickTransition> m_running;
};

class QQuickTransition : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString from READ fromState WRITE setFromState NOTIFY fromChanged)
    Q_PROPERTY(QString to READ toState WRITE setToState NOTIFY toChanged)
    Q_PROPERTY(bool reversible READ reversible WRITE setReversible NOTIFY reversibleChanged)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(QQmlListProperty<QQuickAbstractAnimation> animations READ animations)
    Q_CLASSINFO("DefaultProperty", "animations")

public:
    explicit QQuickTransition(QObject *parent = nullptr);
    ~QQuickTransition() override;

    QString fromState() const { return m_from; }
    void setFromState(const QString &f);
    QString toState() const { return m_to; }
    void setToState(const QString &t);
    bool reversible() const { return m_reversible; }
    void setReversible(bool r);
    bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    bool running() const;
    QQmlListProperty<QQuickAbstractAnimation> animations();

    // Makes the animation of the changes `actions`, with their start and end values; the changes it animates
    // are added to `animated`.
    QAbstractAnimation *prepare(const QList<QQuickStateAction> &actions, QSet<qsizetype> *animated);
    // Runs an animation that prepare() made; stop() takes it to its end.
    void start(QAbstractAnimation *animation);
    void stop();

signals:
    void fromChanged() { emitSignal(&QQuickTransition::fromChanged); }
    void toChanged() { emitSignal(&QQuickTransition::toChanged); }
    void reversibleChanged() { emitSignal(&QQuickTransition::reversibleChanged); }
    void enabledChanged() { emitSignal(&QQuickTransition::enabledChanged); }
    void runningChanged() { emitSignal(&QQuickTransition::runningChanged); }

private:
    QString m_from = QStringLiteral("*");
    QString m_to = QStringLiteral("*");
    bool m_reversible = false;
    bool m_enabled = true;
    QList<QQuickAbstractAnimation *> m_animations;
    QPointer<QAbstractAnimation> m_animation;
};

// PropertyChanges { target: item; prop: value } and, as in Qt 6, PropertyChanges { item.prop: value }.
class QQuickPropertyChanges : public QQuickStateOperation, public QtQmlPrivate::CustomBindings {
    Q_OBJECT
    Q_PROPERTY(QObject *target READ object WRITE setObject NOTIFY targetChanged)
    Q_PROPERTY(
        bool restoreEntryValues READ restoreEntryValues WRITE setRestoreEntryValues NOTIFY restoreEntryValuesChanged)
    Q_PROPERTY(bool explicit READ isExplicit WRITE setIsExplicit NOTIFY isExplicitChanged)

public:
    explicit QQuickPropertyChanges(QObject *parent = nullptr);
    ~QQuickPropertyChanges() override;

    QObject *object() const { return m_target; }
    void setObject(QObject *target);
    bool restoreEntryValues() const { return m_restore; }
    void setRestoreEntryValues(bool restore);
    bool isExplicit() const { return m_explicit; }
    void setIsExplicit(bool e);

    QList<QQuickStateAction> actions() override;
    void setCustomBinding(const QString &name, const QtJSPrivate::Value &constant, QtJSPrivate::Function *function,
                          const QString &location) override;

signals:
    void targetChanged() { emitSignal(&QQuickPropertyChanges::targetChanged); }
    void restoreEntryValuesChanged() { emitSignal(&QQuickPropertyChanges::restoreEntryValuesChanged); }
    void isExplicitChanged() { emitSignal(&QQuickPropertyChanges::isExplicitChanged); }

private:
    struct Entry {
        QString name;
        QtJSPrivate::Value constant;
        QtJSPrivate::Function *function = nullptr;
        QString location;
    };
    QPointer<QObject> m_target;
    bool m_restore = true;
    bool m_explicit = false;
    QList<Entry> m_entries;
};

class QQuickStateChangeScript : public QQuickStateOperation {
    Q_OBJECT
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)

public:
    explicit QQuickStateChangeScript(QObject *parent = nullptr);
    ~QQuickStateChangeScript() override;
    QString name() const { return m_name; }
    void setName(const QString &name);
    QList<QQuickStateAction> actions() override;

signals:
    void nameChanged() { emitSignal(&QQuickStateChangeScript::nameChanged); }
    void script() { emitSignal(&QQuickStateChangeScript::script); }

private:
    QString m_name;
};

class QQuickParentChange : public QQuickStateOperation {
    Q_OBJECT
    Q_PROPERTY(QQuickItem *target READ object WRITE setObject NOTIFY targetChanged)
    Q_PROPERTY(QQuickItem *parent READ parent WRITE setParent NOTIFY parentChanged)

public:
    explicit QQuickParentChange(QObject *parent = nullptr);
    ~QQuickParentChange() override;
    QQuickItem *object() const { return m_target; }
    void setObject(QQuickItem *target);
    QQuickItem *parent() const { return m_parent; }
    void setParent(QQuickItem *parent);
    QList<QQuickStateAction> actions() override;

signals:
    void targetChanged() { emitSignal(&QQuickParentChange::targetChanged); }
    void parentChanged() { emitSignal(&QQuickParentChange::parentChanged); }

private:
    QPointer<QQuickItem> m_target;
    QPointer<QQuickItem> m_parent;
};

class QQuickAnchorChanges : public QQuickStateOperation, public QtQmlPrivate::CustomBindings {
    Q_OBJECT
    Q_PROPERTY(QQuickItem *target READ object WRITE setObject NOTIFY targetChanged)

public:
    explicit QQuickAnchorChanges(QObject *parent = nullptr);
    ~QQuickAnchorChanges() override;
    QQuickItem *object() const { return m_target; }
    void setObject(QQuickItem *target);
    QList<QQuickStateAction> actions() override;
    void setCustomBinding(const QString &name, const QtJSPrivate::Value &constant, QtJSPrivate::Function *function,
                          const QString &location) override;

signals:
    void targetChanged() { emitSignal(&QQuickAnchorChanges::targetChanged); }

private:
    struct Entry {
        QString name;
        QtJSPrivate::Value constant;
        QtJSPrivate::Function *function = nullptr;
    };
    QPointer<QQuickItem> m_target;
    QList<Entry> m_entries;
};
