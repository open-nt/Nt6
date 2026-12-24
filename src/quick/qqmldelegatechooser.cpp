// MIT License - see LICENSE
#include "qqmldelegatechooser_p.h"

#include "qqmlengine_p.h"

#include <QtCore/qdebug.h>
#include <QtCore/qmetatype.h>
#include <QtCore/qnumeric.h>
#include <QtQml/qqml.h>

namespace {

bool isNumber(const QVariant &v) {
    switch (v.metaType().id()) {
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::LongLong:
    case QMetaType::ULongLong:
    case QMetaType::Double:
    case QMetaType::Float:
    case QMetaType::Long:
    case QMetaType::ULong:
    case QMetaType::Short:
    case QMetaType::UShort:
    case QMetaType::Char:
    case QMetaType::SChar:
    case QMetaType::UChar:
        return true;
    default:
        return false;
    }
}

// A role value equals a choice's roleValue as JavaScript's == would have them: numbers by value, the rest as text.
bool sameValue(const QVariant &a, const QVariant &b) {
    if (!a.isValid() || !b.isValid())
        return false;
    if (isNumber(a) && isNumber(b))
        return qFuzzyCompare(1 + a.toDouble(), 1 + b.toDouble());
    if (a.metaType().id() == QMetaType::Bool && b.metaType().id() == QMetaType::Bool)
        return a.toBool() == b.toBool();
    return a.toString() == b.toString();
}

// The value of `role` for an entry: a context property of the delegate, or a role of its model object.
QVariant roleOf(const QVariantMap &entry, const QString &role) {
    if (role.isEmpty())
        return QVariant();
    const auto it = entry.constFind(role);
    if (it != entry.cend())
        return it.value();
    const QVariantMap model = entry.value(QStringLiteral("model")).toMap();
    const auto m = model.constFind(role);
    if (m != model.cend())
        return m.value();
    // A model of objects: the property of the entry's object.
    if (QObject *object = entry.value(QStringLiteral("modelData")).value<QObject *>())
        return object->property(role.toUtf8().constData());
    return QVariant();
}

} // namespace

/*
    QQmlAbstractDelegateComponent is the base of DelegateChooser. It derives from QQmlComponent, so that it can be
    given to any property that takes a delegate; views ask it for the component of each entry through
    QtQuickPrivate::resolveDelegate().
*/
QQmlAbstractDelegateComponent::QQmlAbstractDelegateComponent(QObject *parent) : QQmlComponent(parent) {}

QQmlAbstractDelegateComponent::~QQmlAbstractDelegateComponent() = default;

QObject *QQmlAbstractDelegateComponent::create(QQmlContext *context) {
    Q_UNUSED(context)
    qWarning() << metaObject()->className() << ": a delegate chooser is used as the delegate of a view, not made";
    return nullptr;
}

QObject *QQmlAbstractDelegateComponent::beginCreate(QQmlContext *context) { return create(context); }

void QQmlAbstractDelegateComponent::completeCreate() {}

QQmlDelegateChoice::QQmlDelegateChoice(QObject *parent) : QObject(parent) {}

QQmlDelegateChoice::~QQmlDelegateChoice() = default;

void QQmlDelegateChoice::setRoleValue(const QVariant &value) {
    if (m_roleValue == value)
        return;
    m_roleValue = value;
    emit roleValueChanged();
    emit changed();
}

void QQmlDelegateChoice::setRow(int row) {
    if (m_row == row)
        return;
    m_row = row;
    emit rowChanged();
    emit changed();
}

void QQmlDelegateChoice::setIndex(int index) {
    if (m_index == index)
        return;
    m_index = index;
    emit indexChanged();
    emit changed();
}

void QQmlDelegateChoice::setColumn(int column) {
    if (m_column == column)
        return;
    m_column = column;
    emit columnChanged();
    emit changed();
}

void QQmlDelegateChoice::setDelegate(QQmlComponent *delegate) {
    if (m_delegate == delegate)
        return;
    m_delegate = delegate;
    emit delegateChanged();
    emit changed();
}

bool QQmlDelegateChoice::matches(const QVariant &value, int index, int row, int column) const {
    if (m_roleValue.isValid() && !sameValue(value, m_roleValue))
        return false;
    if (m_index >= 0 && m_index != index)
        return false;
    if (m_row >= 0 && m_row != row)
        return false;
    if (m_column >= 0 && m_column != column)
        return false;
    return true;
}

QQmlDelegateChooser::QQmlDelegateChooser(QObject *parent) : QQmlAbstractDelegateComponent(parent) {}

QQmlDelegateChooser::~QQmlDelegateChooser() = default;

void QQmlDelegateChooser::setRole(const QString &role) {
    if (m_role == role)
        return;
    m_role = role;
    emit roleChanged();
    emit delegateChanged();
}

QQmlListProperty<QQmlDelegateChoice> QQmlDelegateChooser::choices() {
    return QQmlListProperty<QQmlDelegateChoice>(this, nullptr, choiceAppend, choiceCount, choiceAt, choiceClear);
}

void QQmlDelegateChooser::choiceAppend(QQmlListProperty<QQmlDelegateChoice> *prop, QQmlDelegateChoice *choice) {
    auto *chooser = static_cast<QQmlDelegateChooser *>(prop->object);
    if (!choice)
        return;
    if (!choice->parent())
        choice->setParent(chooser);
    chooser->m_choices.append(choice);
    connect(choice, &QQmlDelegateChoice::changed, chooser, &QQmlAbstractDelegateComponent::delegateChanged);
    emit chooser->delegateChanged();
}

qsizetype QQmlDelegateChooser::choiceCount(QQmlListProperty<QQmlDelegateChoice> *prop) {
    return static_cast<QQmlDelegateChooser *>(prop->object)->m_choices.size();
}

QQmlDelegateChoice *QQmlDelegateChooser::choiceAt(QQmlListProperty<QQmlDelegateChoice> *prop, qsizetype index) {
    return static_cast<QQmlDelegateChooser *>(prop->object)->m_choices.value(index);
}

void QQmlDelegateChooser::choiceClear(QQmlListProperty<QQmlDelegateChoice> *prop) {
    auto *chooser = static_cast<QQmlDelegateChooser *>(prop->object);
    for (const QPointer<QQmlDelegateChoice> &choice : std::as_const(chooser->m_choices))
        if (choice)
            disconnect(choice, nullptr, chooser, nullptr);
    chooser->m_choices.clear();
    emit chooser->delegateChanged();
}

QQmlComponent *QQmlDelegateChooser::delegate(const QVariantMap &entry, int row, int column) const {
    const QVariant value = roleOf(entry, m_role);
    const int index = entry.value(QStringLiteral("index"), row).toInt();
    for (const QPointer<QQmlDelegateChoice> &choice : m_choices)
        if (choice && choice->matches(value, index, row, column))
            return choice->delegate();
    return nullptr;
}

namespace QtQuickPrivate {

QQmlComponent *resolveDelegate(QObject *delegate, const QVariantMap &entry, int row, int column) {
    // A chooser may pick another chooser; a chain longer than this is a loop.
    for (int depth = 0; depth < 16 && delegate; ++depth) {
        auto *chooser = qobject_cast<QQmlAbstractDelegateComponent *>(delegate);
        if (!chooser)
            return qobject_cast<QQmlComponent *>(delegate);
        delegate = chooser->delegate(entry, row, column);
    }
    return nullptr;
}

} // namespace QtQuickPrivate

namespace {

// DelegateChooser is in Qt.labs.models, and in QtQml.Models from Qt 6.9. The views that call resolveDelegate() keep
// this file, and with it the installer, in a static link.
struct Installer {
    Installer() {
        QtQmlPrivate::addEngineInitializer([](QtQmlPrivate::EngineData *) {
            static const bool registered = [] {
                qmlRegisterModule("Qt.labs.models", 1, 0);
                qmlRegisterType<QQmlDelegateChooser>("Qt.labs.models", 1, 0, "DelegateChooser");
                qmlRegisterType<QQmlDelegateChoice>("Qt.labs.models", 1, 0, "DelegateChoice");
                qmlRegisterType<QQmlDelegateChooser>("QtQml.Models", 2, 15, "DelegateChooser");
                qmlRegisterType<QQmlDelegateChoice>("QtQml.Models", 2, 15, "DelegateChoice");
                return true;
            }();
            (void)registered;
        });
    }
};

const Installer installer;

} // namespace

#include "moc_qqmldelegatechooser_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
