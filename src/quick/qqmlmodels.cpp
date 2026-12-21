// MIT License - see LICENSE
#include "qqmlmodels_p.h"

#include "qqmlengine_p.h"

#include <QtCore/qdebug.h>
#include <QtQml/qqml.h>

#include <algorithm>
#include <utility>

namespace QtQuickPrivate {

bool ModelAdaptor::setModel(const QVariant &model) {
    QVariant value = model;
    if (value.metaType().id() == QMetaType::QVariant)
        value = *static_cast<const QVariant *>(value.constData());
    if (m_model == value && m_model.metaType() == value.metaType())
        return false;
    m_model = value;
    m_itemModel = nullptr;
    if (value.metaType().flags() & QMetaType::PointerToQObject)
        m_itemModel = qobject_cast<QAbstractItemModel *>(value.value<QObject *>());
    return true;
}

QModelIndex ModelAdaptor::rootIndex() const {
    // A root of another model, or one that was removed, is the top level.
    return m_itemModel && m_root.isValid() && m_root.model() == m_itemModel ? QModelIndex(m_root) : QModelIndex();
}

bool ModelAdaptor::setRootIndex(const QModelIndex &root) {
    if (QModelIndex(m_root) == root)
        return false;
    m_root = root;
    return true;
}

int ModelAdaptor::count() const {
    if (m_itemModel)
        return m_itemModel->rowCount(rootIndex());
    switch (m_model.metaType().id()) {
    case QMetaType::UnknownType:
        return 0;
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::LongLong:
    case QMetaType::Double:
    case QMetaType::Float:
        return std::max(0, m_model.toInt());
    case QMetaType::QVariantList:
        return static_cast<int>(m_model.toList().size());
    case QMetaType::QStringList:
        return static_cast<int>(m_model.toStringList().size());
    default:
        break;
    }
    if (m_model.metaType().flags() & QMetaType::PointerToQObject)
        return m_model.value<QObject *>() ? 1 : 0;
    return 0;
}

QVariantMap ModelAdaptor::entry(int index) const {
    QVariantMap props;
    props.insert(QStringLiteral("index"), index);
    QVariantMap model;
    model.insert(QStringLiteral("index"), index);
    const auto add = [&](const QString &name, const QVariant &value) {
        props.insert(name, value);
        model.insert(name, value);
    };
    if (m_itemModel) {
        const QModelIndex mi = m_itemModel->index(index, 0, rootIndex());
        const QHash<int, QByteArray> roles = m_itemModel->roleNames();
        for (auto it = roles.cbegin(); it != roles.cend(); ++it)
            add(QString::fromUtf8(it.value()), m_itemModel->data(mi, it.key()));
        add(QStringLiteral("hasModelChildren"), m_itemModel->hasChildren(mi));
        if (roles.size() == 1)
            props.insert(QStringLiteral("modelData"), m_itemModel->data(mi, roles.cbegin().key()));
    } else if (m_model.metaType().id() == QMetaType::QVariantList) {
        const QVariant data = m_model.toList().value(index);
        add(QStringLiteral("modelData"), data);
        if (data.metaType().id() == QMetaType::QVariantMap) {
            const QVariantMap map = data.toMap();
            for (auto it = map.cbegin(); it != map.cend(); ++it)
                add(it.key(), it.value());
        }
    } else if (m_model.metaType().id() == QMetaType::QStringList) {
        add(QStringLiteral("modelData"), m_model.toStringList().value(index));
    } else if (m_model.metaType().flags() & QMetaType::PointerToQObject) {
        add(QStringLiteral("modelData"), m_model);
    } else {
        add(QStringLiteral("modelData"), index);
    }
    props.insert(QStringLiteral("model"), model);
    return props;
}

QStringList requiredProperties(QObject *object) {
    QStringList names;
    QtQmlPrivate::EngineData *data = QtQmlPrivate::EngineData::of(object);
    QtQmlPrivate::ObjectData *od = data ? data->objects.value(object) : nullptr;
    if (!od)
        return names;
    for (const QtQmlPrivate::DeclaredProperty &p : od->properties)
        if (p.required)
            names.append(p.name);
    return names;
}

void setRequiredProperties(QQmlComponent *delegate, QObject *object, const QVariantMap &entry) {
    if (!delegate || !object)
        return;
    QVariantMap values;
    for (const QString &name : requiredProperties(object))
        if (entry.contains(name))
            values.insert(name, entry.value(name));
    if (!values.isEmpty())
        delegate->setInitialProperties(object, values);
}

} // namespace QtQuickPrivate

namespace {

// Calls `reset` when the rows of `model` change and `changed` when their data does.
template <typename Reset, typename Changed>
QList<QMetaObject::Connection> watchItemModel(QObject *receiver, QAbstractItemModel *model, Reset reset,
                                              Changed changed) {
    QList<QMetaObject::Connection> connections;
    if (!model)
        return connections;
    connections << QObject::connect(model, &QAbstractItemModel::rowsInserted, receiver, reset)
                << QObject::connect(model, &QAbstractItemModel::rowsRemoved, receiver, reset)
                << QObject::connect(model, &QAbstractItemModel::rowsMoved, receiver, reset)
                << QObject::connect(model, &QAbstractItemModel::modelReset, receiver, reset)
                << QObject::connect(model, &QAbstractItemModel::layoutChanged, receiver, reset)
                << QObject::connect(model, &QAbstractItemModel::dataChanged, receiver,
                                    [changed](const QModelIndex &topLeft, const QModelIndex &bottomRight) {
                                        changed(topLeft.row(), bottomRight.row());
                                    });
    return connections;
}

void disconnectAll(QList<QMetaObject::Connection> &connections) {
    for (const QMetaObject::Connection &c : std::as_const(connections))
        QObject::disconnect(c);
    connections.clear();
}

} // namespace

/*
    \qmltype ObjectModel
    \inqmlmodule QtQml.Models
    \brief Defines a set of items to be used as a model.

    An ObjectModel holds the items a view shows, so that the view needs no delegate. Each item knows its place
    through the attached \c ObjectModel.index:

    \code
    ListView {
        anchors.fill: parent
        model: ObjectModel {
            Rectangle { height: 30; width: 80; color: "red" }
            Rectangle { height: 30; width: 80; color: "green" }
            Text { text: "item " + ObjectModel.index }
        }
    }
    \endcode

    \differences
    The items are given to the view as they are: one item can be in one view at a time.
    \enddifferences
*/

/*
    \internal
    Sets the attached index to \a index.
*/
void QQmlObjectModelAttached::setIndex(int index) {
    if (m_index == index)
        return;
    m_index = index;
    emit indexChanged();
}

QQmlObjectModel::QQmlObjectModel(QObject *parent) : QObject(parent) {}

QQmlObjectModel::~QQmlObjectModel() = default;

QQmlListProperty<QObject> QQmlObjectModel::children() {
    return QQmlListProperty<QObject>(this, nullptr, childAppend, childCount, childAt, childClear);
}

QQmlObjectModelAttached *QQmlObjectModel::qmlAttachedProperties(QObject *object) {
    return new QQmlObjectModelAttached(object);
}

QObject *QQmlObjectModel::get(int index) const { return m_objects.value(index).data(); }

void QQmlObjectModel::append(QObject *object) { insert(count(), object); }

void QQmlObjectModel::insert(int index, QObject *object) {
    if (!object || index < 0 || index > count()) {
        qWarning("ObjectModel: insert(): index out of range or no object");
        return;
    }
    const int oldCount = count();
    m_objects.insert(index, object);
    changed(oldCount);
}

void QQmlObjectModel::move(int from, int to, int n) {
    if (n <= 0 || from == to)
        return;
    if (from < 0 || to < 0 || from + n > count() || to + n > count()) {
        qWarning("ObjectModel: move(): index out of range");
        return;
    }
    const QList<QPointer<QObject>> moved = m_objects.mid(from, n);
    m_objects.remove(from, n);
    for (int i = 0; i < n; ++i)
        m_objects.insert(to + i, moved.at(i));
    changed(count());
}

void QQmlObjectModel::remove(int index, int n) {
    if (n <= 0)
        return;
    if (index < 0 || index + n > count()) {
        qWarning("ObjectModel: remove(): index out of range");
        return;
    }
    const int oldCount = count();
    for (int i = index; i < index + n; ++i)
        if (QObject *object = m_objects.at(i))
            if (auto *attached = qobject_cast<QQmlObjectModelAttached *>(
                    qmlAttachedPropertiesObject<QQmlObjectModel>(object, false)))
                attached->setIndex(-1);
    m_objects.remove(index, n);
    changed(oldCount);
}

void QQmlObjectModel::clear() {
    if (!m_objects.isEmpty())
        remove(0, count());
}

void QQmlObjectModel::changed(int oldCount) {
    for (int i = 0; i < count(); ++i)
        if (QObject *object = m_objects.at(i))
            if (auto *attached =
                    qobject_cast<QQmlObjectModelAttached *>(qmlAttachedPropertiesObject<QQmlObjectModel>(object)))
                attached->setIndex(i);
    emit childrenChanged();
    if (oldCount != count())
        emit countChanged();
}

void QQmlObjectModel::childAppend(QQmlListProperty<QObject> *prop, QObject *object) {
    auto *model = static_cast<QQmlObjectModel *>(prop->object);
    if (!object)
        return;
    if (!object->parent())
        object->setParent(model);
    model->append(object);
}

qsizetype QQmlObjectModel::childCount(QQmlListProperty<QObject> *prop) {
    return static_cast<QQmlObjectModel *>(prop->object)->m_objects.size();
}

QObject *QQmlObjectModel::childAt(QQmlListProperty<QObject> *prop, qsizetype index) {
    return static_cast<QQmlObjectModel *>(prop->object)->m_objects.value(index).data();
}

void QQmlObjectModel::childClear(QQmlListProperty<QObject> *prop) {
    static_cast<QQmlObjectModel *>(prop->object)->clear();
}

/*
    \qmltype DelegateModel
    \inqmlmodule QtQml.Models
    \brief Encapsulates a model and delegate.

    A DelegateModel gives a view its model and the delegate that shows each entry in one object:

    \code
    DelegateModel {
        id: visualModel
        model: ListModel { ListElement { name: "Apple" } ListElement { name: "Orange" } }
        delegate: Text { text: name }
    }
    ListView { anchors.fill: parent; model: visualModel }
    \endcode

    \differences
    There are no groups (\c items, \c persistedItems, \c groups, \c filterOnGroup) and no \c Package
    delegates: the entries are the rows under \c rootIndex, in the model's order.
    \enddifferences
*/

QQmlDelegateModel::QQmlDelegateModel(QObject *parent) : QObject(parent) {}

QQmlDelegateModel::~QQmlDelegateModel() = default;

void QQmlDelegateModel::setModel(const QVariant &model) {
    if (!m_adaptor.setModel(model))
        return;
    disconnectAll(m_connections);
    m_connections = watchItemModel(this, m_adaptor.itemModel(), [this] { updateCount(); }, [](int, int) {});
    emit modelChanged();
    updateCount();
}

void QQmlDelegateModel::setRootIndex(const QVariant &root) {
    QModelIndex index;
    if (root.metaType() == QMetaType::fromType<QModelIndex>())
        index = root.value<QModelIndex>();
    else if (root.metaType() == QMetaType::fromType<QPersistentModelIndex>())
        index = root.value<QPersistentModelIndex>();
    if (!m_adaptor.setRootIndex(index))
        return;
    emit rootIndexChanged();
    updateCount();
}

QVariant QQmlDelegateModel::modelIndex(int index) const {
    QAbstractItemModel *model = m_adaptor.itemModel();
    return QVariant::fromValue(model ? model->index(index, 0, m_adaptor.rootIndex()) : QModelIndex());
}

QVariant QQmlDelegateModel::parentModelIndex() const { return QVariant::fromValue(m_adaptor.rootIndex().parent()); }

void QQmlDelegateModel::setDelegate(QQmlComponent *delegate) {
    if (m_delegate == delegate)
        return;
    m_delegate = delegate;
    emit delegateChanged();
}

void QQmlDelegateModel::updateCount() {
    const int n = m_adaptor.count();
    if (n == m_count)
        return;
    m_count = n;
    emit countChanged();
}

/*
    \qmltype Instantiator
    \inqmlmodule QtQml.Models
    \brief Dynamically creates objects.

    An Instantiator makes one object from its delegate for each entry of its model, as a Repeater does, but the
    objects need not be items and are not placed in a scene. They are made again when the model changes:

    \code
    Instantiator {
        model: ["alpha", "bravo"]
        delegate: QtObject { property string name: modelData }
        onObjectAdded: (index, object) => console.log(index, object.name)
    }
    \endcode

    \differences
    \c asynchronous is kept but objects are always made at once. A change to the model makes every object
    again rather than only those of the rows that changed.
    \enddifferences
*/

QQmlInstantiator::QQmlInstantiator(QObject *parent) : QObject(parent), m_model(1) { m_adaptor.setModel(m_model); }

QQmlInstantiator::~QQmlInstantiator() { clear(); }

void QQmlInstantiator::setActive(bool active) {
    if (m_active == active)
        return;
    m_active = active;
    emit activeChanged();
    regenerate();
}

void QQmlInstantiator::setAsync(bool async) {
    if (m_async == async)
        return;
    m_async = async;
    emit asynchronousChanged();
}

void QQmlInstantiator::setModel(const QVariant &model) {
    QVariant value = model;
    if (value.metaType().id() == QMetaType::QVariant)
        value = *static_cast<const QVariant *>(value.constData());
    if (m_model == value && m_model.metaType() == value.metaType())
        return;
    m_model = value;
    disconnectAll(m_connections);
    QObject *object = (value.metaType().flags() & QMetaType::PointerToQObject) ? value.value<QObject *>() : nullptr;
    if (auto *delegateModel = qobject_cast<QQmlDelegateModel *>(object)) {
        // The delegate model's model and delegate, followed as they change.
        m_adaptor.setModel(delegateModel->model());
        m_adaptor.setRootIndex(delegateModel->rootModelIndex());
        m_connections << connect(delegateModel, &QQmlDelegateModel::modelChanged, this, [this, delegateModel] {
            m_adaptor.setModel(delegateModel->model());
            m_adaptor.setRootIndex(delegateModel->rootModelIndex());
            regenerate();
        }) << connect(delegateModel, &QQmlDelegateModel::rootIndexChanged, this, [this, delegateModel] {
            m_adaptor.setRootIndex(delegateModel->rootModelIndex());
            regenerate();
        }) << connect(delegateModel, &QQmlDelegateModel::delegateChanged, this, [this] { regenerate(); });
    } else {
        m_adaptor.setModel(value);
    }
    m_connections += watchItemModel(
        this, m_adaptor.itemModel(), [this] { regenerate(); },
        [this](int first, int last) { updateRows(first, last); });
    emit modelChanged();
    regenerate();
}

void QQmlInstantiator::setDelegate(QQmlComponent *delegate) {
    if (m_delegate == delegate)
        return;
    m_delegate = delegate;
    emit delegateChanged();
    regenerate();
}

QObject *QQmlInstantiator::objectAt(int index) const { return m_objects.value(index).data(); }

void QQmlInstantiator::componentComplete() {
    m_complete = true;
    regenerate();
}

void QQmlInstantiator::clear() {
    const QList<QPointer<QObject>> objects = std::exchange(m_objects, {});
    const QList<QPointer<QQmlContext>> contexts = std::exchange(m_contexts, {});
    for (qsizetype i = objects.size() - 1; i >= 0; --i) {
        QObject *object = objects.at(i);
        if (!object)
            continue;
        emit objectRemoved(static_cast<int>(i), object);
        delete object;
    }
    for (const QPointer<QQmlContext> &c : contexts)
        delete c.data();
}

void QQmlInstantiator::regenerate() {
    if (!m_complete)
        return;
    const int oldCount = count();
    QObject *oldFirst = object();
    clear();
    QQmlComponent *delegate = m_delegate;
    QObject *model = (m_model.metaType().flags() & QMetaType::PointerToQObject) ? m_model.value<QObject *>() : nullptr;
    if (auto *delegateModel = qobject_cast<QQmlDelegateModel *>(model))
        delegate = delegateModel->delegate();
    const int n = m_active && delegate ? m_adaptor.count() : 0;
    for (int i = 0; i < n; ++i) {
        QQmlContext *outer = delegate->creationContext() ? delegate->creationContext() : qmlContext(this);
        if (!outer)
            break;
        auto *context = new QQmlContext(outer);
        const QVariantMap props = m_adaptor.entry(i);
        for (auto it = props.cbegin(); it != props.cend(); ++it)
            context->setContextProperty(it.key(), it.value());
        QObject *object = delegate->beginCreate(context);
        if (!object) {
            qWarning().noquote() << delegate->errorString();
            delete context;
            continue;
        }
        context->setParent(object);
        object->setParent(this);
        delegate->completeCreate();
        m_objects.append(object);
        m_contexts.append(context);
        emit objectAdded(i, object);
    }
    if (count() != oldCount)
        emit countChanged();
    if (object() != oldFirst)
        emit objectChanged();
}

void QQmlInstantiator::updateRows(int first, int last) {
    for (int i = std::max(0, first); i <= last && i < m_contexts.size(); ++i) {
        QQmlContext *context = m_contexts.at(i);
        if (!context)
            continue;
        const QVariantMap props = m_adaptor.entry(i);
        for (auto it = props.cbegin(); it != props.cend(); ++it)
            context->setContextProperty(it.key(), it.value());
    }
}

#include "moc_qqmlmodels_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
