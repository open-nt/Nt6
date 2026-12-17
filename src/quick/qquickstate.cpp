// MIT License - see LICENSE
#include "qquickstate_p.h"

#include "qquickanimation_p.h"

#include <QtCore/qdebug.h>
#include <QtCore/qparallelanimationgroup.h>
#include <QtQml/qqmlcontext.h>
#include <QtQml/qqmlengine.h>
#include <QtQuick/qquickitem.h>

using QtQmlPrivate::Binding;
using QtQmlPrivate::EngineData;

namespace {

// The object that the id `name` names, in the context of `object` or a context around it.
QObject *objectForId(const QObject *object, const QString &name) {
    for (QQmlContext *c = QQmlEngine::contextForObject(object); c; c = c->parentContext())
        if (QObject *o = c->objectForName(name))
            return o;
    return nullptr;
}

bool sameProperty(const QQuickStateAction &a, const QQuickStateAction &b) {
    return a.property.isProperty() && b.property.isProperty() && a.property.object() == b.property.object() &&
           a.property.name() == b.property.name();
}

// "*" or a list of names: "a, b".
bool matchesState(const QString &pattern, const QString &name) {
    if (pattern.trimmed() == QLatin1String("*"))
        return true;
    for (const QString &p : pattern.split(u','))
        if (p.trimmed() == name)
            return true;
    return false;
}

} // namespace

QQuickStateOperation::QQuickStateOperation(QObject *parent) : QObject(parent) {}
QQuickStateOperation::~QQuickStateOperation() = default;

// QQuickState

QQuickState::QQuickState(QObject *parent) : QObject(parent) {}
QQuickState::~QQuickState() = default;

void QQuickState::setName(const QString &name) {
    if (name == m_name)
        return;
    m_name = name;
    emit nameChanged();
}

void QQuickState::setWhen(bool when) {
    const bool changed = when != m_when || !m_whenSet;
    m_when = when;
    m_whenSet = true;
    if (!changed)
        return;
    emit whenChanged();
    if (m_group)
        m_group->updateAutoState();
}

void QQuickState::setExtends(const QString &name) {
    if (name == m_extends)
        return;
    m_extends = name;
    emit extendChanged();
}

QQmlListProperty<QQuickStateOperation> QQuickState::changes() {
    return QQmlListProperty<QQuickStateOperation>(this, &m_changes);
}

// QQuickStateGroup

QQuickStateGroup::QQuickStateGroup(QObject *parent) : QObject(parent) {}

QQuickStateGroup::~QQuickStateGroup() {
    for (const QQuickStateAction &a : std::as_const(m_applied))
        if (EngineData *data = a.property.object() ? EngineData::of(a.property.object()) : nullptr)
            data->deleteBinding(a.fromBinding);
}

void QQuickStateGroup::appendState(QQmlListProperty<QQuickState> *list, QQuickState *state) {
    auto *group = static_cast<QQuickStateGroup *>(list->data);
    if (!state)
        return;
    state->setStateGroup(group);
    group->m_states.append(state);
}

qsizetype QQuickStateGroup::countStates(QQmlListProperty<QQuickState> *list) {
    return static_cast<QQuickStateGroup *>(list->data)->m_states.size();
}

QQuickState *QQuickStateGroup::stateAt(QQmlListProperty<QQuickState> *list, qsizetype index) {
    return static_cast<QQuickStateGroup *>(list->data)->m_states.value(index);
}

void QQuickStateGroup::clearStates(QQmlListProperty<QQuickState> *list) {
    auto *group = static_cast<QQuickStateGroup *>(list->data);
    for (QQuickState *s : std::as_const(group->m_states))
        if (s)
            s->setStateGroup(nullptr);
    group->m_states.clear();
}

QQmlListProperty<QQuickState> QQuickStateGroup::statesProperty() {
    // The list belongs to the item that has the states, so that the states become its children.
    return QQmlListProperty<QQuickState>(parent() ? parent() : this, this, appendState, countStates, stateAt,
                                         clearStates);
}

QQmlListProperty<QQuickTransition> QQuickStateGroup::transitionsProperty() {
    return QQmlListProperty<QQuickTransition>(parent() ? parent() : this, &m_transitions);
}

QQuickState *QQuickStateGroup::findState(const QString &name) const {
    for (QQuickState *s : m_states)
        if (s && s->name() == name)
            return s;
    return nullptr;
}

void QQuickStateGroup::classBegin() { m_complete = false; }

void QQuickStateGroup::componentComplete() {
    m_complete = true;
    if (m_pendingSet) {
        m_pendingSet = false;
        m_explicit = !m_pending.isEmpty();
        goToState(m_pending);
        return;
    }
    updateAutoState();
}

void QQuickStateGroup::setState(const QString &state) {
    if (!m_complete) {
        m_pending = state;
        m_pendingSet = true;
        return;
    }
    m_explicit = !state.isEmpty();
    goToState(state);
}

void QQuickStateGroup::updateAutoState() {
    if (!m_complete)
        return;
    for (QQuickState *s : std::as_const(m_states)) {
        if (s && s->isWhenKnown() && s->when()) {
            m_explicit = false;
            goToState(s->name());
            return;
        }
    }
    // No `when` holds: leave a state that one chose, but not one set explicitly.
    QQuickState *current = findState(m_current);
    if (!m_explicit && current && current->isWhenKnown())
        goToState(QString());
}

QList<QQuickStateAction> QQuickStateGroup::actionsOf(const QString &name, QSet<QString> *seen) {
    QQuickState *state = findState(name);
    if (!state || seen->contains(name))
        return {};
    seen->insert(name);
    QList<QQuickStateAction> actions;
    if (!state->extends().isEmpty())
        actions = actionsOf(state->extends(), seen);
    for (QQuickStateOperation *op : state->operations()) {
        if (!op)
            continue;
        for (const QQuickStateAction &a : op->actions()) {
            bool replaced = false;
            for (QQuickStateAction &existing : actions) {
                if (sameProperty(existing, a)) {
                    if (EngineData *data = EngineData::of(a.property.object()))
                        data->deleteBinding(existing.toBinding);
                    existing = a;
                    replaced = true;
                    break;
                }
            }
            if (!replaced)
                actions.append(a);
        }
    }
    return actions;
}

QQuickTransition *QQuickStateGroup::findTransition(const QString &from, const QString &to) const {
    QQuickTransition *wildcard = nullptr;
    for (QQuickTransition *t : m_transitions) {
        if (!t || !t->enabled())
            continue;
        const bool forward = matchesState(t->fromState(), from) && matchesState(t->toState(), to);
        const bool backward = t->reversible() && matchesState(t->fromState(), to) && matchesState(t->toState(), from);
        if (!forward && !backward)
            continue;
        // A transition that names its states wins over one that matches every state.
        if (t->fromState().trimmed() != QLatin1String("*") || t->toState().trimmed() != QLatin1String("*"))
            return t;
        if (!wildcard)
            wildcard = t;
    }
    return wildcard;
}

void QQuickStateGroup::revert(const QQuickStateAction &a) {
    if (a.revert) {
        a.revert();
        return;
    }
    QObject *object = a.property.object();
    if (!object)
        return;
    EngineData *data = EngineData::of(object);
    if (data)
        data->removeBinding(object, a.property.name());
    if (!a.restore) {
        if (data)
            data->deleteBinding(a.fromBinding);
        return;
    }
    if (a.fromBinding && data)
        data->restoreBinding(object, a.property.name(), a.fromBinding);
    else
        a.property.write(a.fromValue);
}

void QQuickStateGroup::goToState(const QString &name) {
    if (name == m_current)
        return;
    if (!name.isEmpty() && !findState(name)) {
        qWarning().noquote() << QStringLiteral("State: there is no state \"%1\"").arg(name);
        return;
    }
    // A transition that is still running finishes first.
    if (m_running)
        m_running->stop();

    QSet<QString> seen;
    QList<QQuickStateAction> actions = actionsOf(name, &seen);
    QList<QQuickStateAction> old = m_applied;
    QList<QQuickStateAction> changes; // what the transition sees: each property with its start and end
    QList<bool> carried(old.size(), false);

    // The values that the state starts from, and what it returns to when it is left.
    for (QQuickStateAction &a : actions) {
        if (!a.property.isProperty())
            continue;
        bool found = false;
        for (qsizetype i = 0; i < old.size(); ++i) {
            if (!carried.at(i) && sameProperty(old.at(i), a)) {
                carried[i] = true;
                found = true;
                // The state before this one changed it: keep what to restore.
                QVariant baseValue = old.at(i).fromValue;
                Binding *baseBinding = old.at(i).fromBinding;
                a.fromValue = baseValue;
                a.fromBinding = baseBinding;
                break;
            }
        }
        if (!found) {
            a.fromValue = a.property.read();
            if (EngineData *data = EngineData::of(a.property.object()))
                a.fromBinding = data->takeBinding(a.property.object(), a.property.name());
        }
    }

    // Start values, for the transition.
    QList<QQuickStateAction> reverted;
    for (qsizetype i = 0; i < old.size(); ++i)
        if (!carried.at(i))
            reverted.append(old.at(i));
    QList<QVariant> startOf;
    for (const QQuickStateAction &a : reverted)
        startOf.append(a.property.isProperty() ? a.property.read() : QVariant());
    QList<QVariant> startNew;
    for (const QQuickStateAction &a : actions)
        startNew.append(a.property.isProperty() ? a.property.read() : QVariant());

    // Leave the old state, then enter the new one.
    for (const QQuickStateAction &a : std::as_const(reverted))
        revert(a);
    for (const QQuickStateAction &a : std::as_const(actions)) {
        if (!a.property.isProperty())
            continue;
        QObject *object = a.property.object();
        EngineData *data = EngineData::of(object);
        if (data)
            data->removeBinding(object, a.property.name());
        if (a.toBinding && data)
            data->restoreBinding(object, a.property.name(), a.toBinding);
        else
            a.property.write(QtQuickPrivate::toPropertyType(a.property, a.toValue));
    }

    // The transition animates from the start values to where the changes took the properties.
    for (qsizetype i = 0; i < reverted.size(); ++i) {
        QQuickStateAction c = reverted.at(i);
        if (!c.property.isProperty())
            continue;
        c.fromValue = startOf.at(i);
        c.toValue = c.property.read();
        if (c.fromValue != c.toValue)
            changes.append(c);
    }
    for (qsizetype i = 0; i < actions.size(); ++i) {
        QQuickStateAction c = actions.at(i);
        if (c.property.isProperty()) {
            c.fromValue = startNew.at(i);
            c.toValue = c.property.read();
            if (c.fromValue == c.toValue)
                continue;
        }
        changes.append(c);
    }

    QQuickTransition *transition = findTransition(m_current, name);
    QAbstractAnimation *animation = nullptr;
    QSet<qsizetype> animated;
    if (transition) {
        animation = transition->prepare(changes, &animated);
        for (qsizetype i : std::as_const(animated))
            if (changes.at(i).property.isProperty())
                changes.at(i).property.write(changes.at(i).fromValue);
    }
    // Scripts and parent changes that the transition does not run happen now.
    for (qsizetype i = 0; i < changes.size(); ++i)
        if (!changes.at(i).property.isProperty() && changes.at(i).apply && !animated.contains(i))
            changes.at(i).apply();

    m_applied = actions;
    m_current = name;
    emit stateChanged(name);
    if (animation) {
        m_running = transition;
        transition->start(animation);
    }
}

// QQuickTransition

QQuickTransition::QQuickTransition(QObject *parent) : QObject(parent) {}
QQuickTransition::~QQuickTransition() { delete m_animation.data(); }

void QQuickTransition::setFromState(const QString &f) {
    if (f == m_from)
        return;
    m_from = f;
    emit fromChanged();
}

void QQuickTransition::setToState(const QString &t) {
    if (t == m_to)
        return;
    m_to = t;
    emit toChanged();
}

void QQuickTransition::setReversible(bool r) {
    if (r == m_reversible)
        return;
    m_reversible = r;
    emit reversibleChanged();
}

void QQuickTransition::setEnabled(bool enabled) {
    if (enabled == m_enabled)
        return;
    m_enabled = enabled;
    emit enabledChanged();
}

bool QQuickTransition::running() const { return m_animation && m_animation->state() == QAbstractAnimation::Running; }

QQmlListProperty<QQuickAbstractAnimation> QQuickTransition::animations() {
    return QQmlListProperty<QQuickAbstractAnimation>(
        this, &m_animations,
        [](QQmlListProperty<QQuickAbstractAnimation> *list, QQuickAbstractAnimation *a) {
            if (!a)
                return;
            a->setInGroup(true);
            static_cast<QList<QQuickAbstractAnimation *> *>(list->data)->append(a);
        },
        [](QQmlListProperty<QQuickAbstractAnimation> *list) {
            return static_cast<QList<QQuickAbstractAnimation *> *>(list->data)->size();
        },
        [](QQmlListProperty<QQuickAbstractAnimation> *list, qsizetype i) {
            return static_cast<QList<QQuickAbstractAnimation *> *>(list->data)->value(i);
        },
        [](QQmlListProperty<QQuickAbstractAnimation> *list) {
            static_cast<QList<QQuickAbstractAnimation *> *>(list->data)->clear();
        });
}

QAbstractAnimation *QQuickTransition::prepare(const QList<QQuickStateAction> &actions, QSet<qsizetype> *animated) {
    auto *group = new QParallelAnimationGroup;
    for (QQuickAbstractAnimation *a : std::as_const(m_animations))
        if (a)
            if (QAbstractAnimation *child = a->makeAnimation(&actions, animated))
                group->addAnimation(child);
    return group;
}

void QQuickTransition::start(QAbstractAnimation *animation) {
    stop();
    m_animation = animation;
    animation->setParent(this);
    connect(animation, &QAbstractAnimation::finished, this, [this] { emit runningChanged(); });
    animation->start(QAbstractAnimation::DeleteWhenStopped);
    emit runningChanged();
}

void QQuickTransition::stop() {
    if (!m_animation)
        return;
    QAbstractAnimation *animation = m_animation.data();
    m_animation = nullptr;
    const int total = animation->totalDuration();
    if (total >= 0)
        animation->setCurrentTime(total);
    animation->stop();
    delete animation;
    emit runningChanged();
}

// QQuickPropertyChanges

QQuickPropertyChanges::QQuickPropertyChanges(QObject *parent) : QQuickStateOperation(parent) {}
QQuickPropertyChanges::~QQuickPropertyChanges() = default;

void QQuickPropertyChanges::setObject(QObject *target) {
    if (target == m_target)
        return;
    m_target = target;
    emit targetChanged();
}

void QQuickPropertyChanges::setRestoreEntryValues(bool restore) {
    if (restore == m_restore)
        return;
    m_restore = restore;
    emit restoreEntryValuesChanged();
}

void QQuickPropertyChanges::setIsExplicit(bool e) {
    if (e == m_explicit)
        return;
    m_explicit = e;
    emit isExplicitChanged();
}

void QQuickPropertyChanges::setCustomBinding(const QString &name, const QtJSPrivate::Value &constant,
                                             QtJSPrivate::Function *function, const QString &location) {
    m_entries.append(Entry{name, constant, function, location});
}

QList<QQuickStateAction> QQuickPropertyChanges::actions() {
    QList<QQuickStateAction> out;
    EngineData *data = EngineData::of(this);
    if (!data)
        return out;
    for (const Entry &e : std::as_const(m_entries)) {
        QObject *target = m_target;
        QString name = e.name;
        // "item.width: 10" names the target by its id.
        if (!target) {
            const qsizetype dot = name.indexOf(u'.');
            if (dot <= 0)
                continue;
            target = objectForId(this, name.left(dot));
            name = name.mid(dot + 1);
        }
        if (!target)
            continue;
        QQuickStateAction a;
        a.property = QQmlProperty(target, name);
        if (!a.property.isProperty()) {
            data->warn(
                e.location,
                QStringLiteral("PropertyChanges: %1 has no property \"%2\"").arg(QtQmlPrivate::typeName(target), name));
            continue;
        }
        a.restore = m_restore;
        const QMetaType type = a.property.propertyMetaType();
        if (e.function && !m_explicit) {
            a.toBinding = data->newBinding(a.property.object(), a.property.name(), e.function,
                                           data->rt->wrapQObject(this), e.location);
        } else if (e.function) {
            try {
                a.toValue = data->rt->toVariant(
                    data->rt->call(QtJSPrivate::Value::object(e.function), data->rt->wrapQObject(this), {}), type);
            } catch (...) {
                data->warn(e.location, QStringLiteral("PropertyChanges: the value of \"%1\" failed").arg(name));
                continue;
            }
        } else {
            a.toValue = data->rt->toVariant(e.constant, type);
        }
        out.append(a);
    }
    return out;
}

// QQuickStateChangeScript

QQuickStateChangeScript::QQuickStateChangeScript(QObject *parent) : QQuickStateOperation(parent) {}
QQuickStateChangeScript::~QQuickStateChangeScript() = default;

void QQuickStateChangeScript::setName(const QString &name) {
    if (name == m_name)
        return;
    m_name = name;
    emit nameChanged();
}

QList<QQuickStateAction> QQuickStateChangeScript::actions() {
    QQuickStateAction a;
    a.toValue = m_name;
    QPointer<QQuickStateChangeScript> self(this);
    a.apply = [self] {
        if (self)
            emit self->script();
    };
    a.revert = [] {};
    return {a};
}

// QQuickParentChange

QQuickParentChange::QQuickParentChange(QObject *parent) : QQuickStateOperation(parent) {}
QQuickParentChange::~QQuickParentChange() = default;

void QQuickParentChange::setObject(QQuickItem *target) {
    if (target == m_target)
        return;
    m_target = target;
    emit targetChanged();
}

void QQuickParentChange::setParent(QQuickItem *parent) {
    if (parent == m_parent)
        return;
    m_parent = parent;
    emit parentChanged();
}

QList<QQuickStateAction> QQuickParentChange::actions() {
    if (!m_target || !m_parent)
        return {};
    QQuickStateAction a;
    QPointer<QQuickItem> target = m_target;
    QPointer<QQuickItem> to = m_parent;
    auto from = std::make_shared<QPointer<QQuickItem>>();
    a.apply = [target, to, from] {
        if (!target || !to)
            return;
        *from = target->parentItem();
        // The item keeps its place in the scene.
        const QPointF scenePos = target->mapToScene(QPointF());
        target->setParentItem(to);
        const QPointF local = to->mapFromScene(scenePos);
        target->setPosition(local);
    };
    a.revert = [target, from] {
        if (!target || !*from)
            return;
        const QPointF scenePos = target->mapToScene(QPointF());
        target->setParentItem(*from);
        target->setPosition((*from)->mapFromScene(scenePos));
    };
    return {a};
}

// QQuickAnchorChanges

QQuickAnchorChanges::QQuickAnchorChanges(QObject *parent) : QQuickStateOperation(parent) {}
QQuickAnchorChanges::~QQuickAnchorChanges() = default;

void QQuickAnchorChanges::setObject(QQuickItem *target) {
    if (target == m_target)
        return;
    m_target = target;
    emit targetChanged();
}

void QQuickAnchorChanges::setCustomBinding(const QString &name, const QtJSPrivate::Value &constant,
                                           QtJSPrivate::Function *function, const QString &) {
    m_entries.append(Entry{name, constant, function});
}

QList<QQuickStateAction> QQuickAnchorChanges::actions() {
    EngineData *data = EngineData::of(this);
    if (!m_target || !data)
        return {};
    // The anchors to set ("anchors.left: parent.left"); undefined resets one.
    QList<QPair<QQmlProperty, QVariant>> lines;
    for (const Entry &e : std::as_const(m_entries)) {
        QString name = e.name;
        if (!name.startsWith(QLatin1String("anchors.")))
            continue;
        const QQmlProperty p(m_target, name);
        if (!p.isProperty())
            continue;
        QtJSPrivate::Value v = e.constant;
        if (e.function) {
            try {
                v = data->rt->call(QtJSPrivate::Value::object(e.function), data->rt->wrapQObject(this), {});
            } catch (...) {
                continue;
            }
        }
        lines.append({p, v.isUndefined() ? QVariant() : data->rt->toVariant(v, p.propertyMetaType())});
    }
    QQuickStateAction a;
    auto before = std::make_shared<QList<QVariant>>();
    a.apply = [lines, before] {
        before->clear();
        for (const auto &l : lines) {
            before->append(l.first.read());
            if (l.second.isValid())
                l.first.write(l.second);
            else
                l.first.reset();
        }
    };
    a.revert = [lines, before] {
        for (qsizetype i = 0; i < lines.size() && i < before->size(); ++i)
            lines.at(i).first.write(before->at(i));
    };
    return {a};
}

#include "moc_qquickstate_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
