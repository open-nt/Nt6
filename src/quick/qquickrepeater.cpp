// MIT License - see LICENSE
#include "qquickrepeater_p.h"

#include "qqmldelegatechooser_p.h"
#include "qqmlengine_p.h"

#include <QtCore/qabstractitemmodel.h>
#include <QtCore/qdebug.h>
#include <QtQml/qqml.h>
#include <QtQml/qqmlengine.h>

QQuickRepeater::QQuickRepeater(QQuickItem *parent) : QQuickItem(parent) {}

QQuickRepeater::~QQuickRepeater() { clear(); }

void QQuickRepeater::setModel(const QVariant &model) {
    QVariant value = model;
    if (value.metaType().id() == QMetaType::QVariant)
        value = *static_cast<const QVariant *>(value.constData());
    if (m_model == value && m_model.metaType() == value.metaType())
        return;
    for (const QMetaObject::Connection &c : std::as_const(m_wrapperConnections))
        disconnect(c);
    m_wrapperConnections.clear();
    m_model = value;
    QObject *object = (value.metaType().flags() & QMetaType::PointerToQObject) ? value.value<QObject *>() : nullptr;
    m_objectModel = qobject_cast<QQmlObjectModel *>(object);
    m_delegateModel = qobject_cast<QQmlDelegateModel *>(object);
    auto rebuild = [this] { regenerate(); };
    if (m_objectModel)
        m_wrapperConnections << connect(m_objectModel, &QQmlObjectModel::childrenChanged, this, rebuild);
    if (m_delegateModel)
        m_wrapperConnections << connect(m_delegateModel, &QQmlDelegateModel::modelChanged, this, [this] {
            connectItemModel();
            regenerate();
        }) << connect(m_delegateModel, &QQmlDelegateModel::rootIndexChanged, this, [this] {
            connectItemModel();
            regenerate();
        }) << connect(m_delegateModel, &QQmlDelegateModel::delegateChanged, this, rebuild);
    connectItemModel();
    emit modelChanged();
    regenerate();
}

void QQuickRepeater::connectItemModel() {
    for (const QMetaObject::Connection &c : std::as_const(m_modelConnections))
        disconnect(c);
    m_modelConnections.clear();
    if (m_objectModel)
        m_adaptor.setModel(QVariant());
    else if (m_delegateModel)
        m_adaptor.setModel(m_delegateModel->model());
    else
        m_adaptor.setModel(m_model);
    m_adaptor.setRootIndex(m_delegateModel ? m_delegateModel->rootModelIndex() : QModelIndex());
    if (QAbstractItemModel *im = m_adaptor.itemModel()) {
        auto rebuild = [this] { regenerate(); };
        m_modelConnections << connect(im, &QAbstractItemModel::rowsInserted, this, rebuild)
                           << connect(im, &QAbstractItemModel::rowsRemoved, this, rebuild)
                           << connect(im, &QAbstractItemModel::rowsMoved, this, rebuild)
                           << connect(im, &QAbstractItemModel::modelReset, this, rebuild)
                           << connect(im, &QAbstractItemModel::layoutChanged, this, rebuild)
                           << connect(im, &QAbstractItemModel::dataChanged, this,
                                      [this](const QModelIndex &topLeft, const QModelIndex &bottomRight) {
                                          if (m_adaptor.isRoot(topLeft.parent()))
                                              updateRows(topLeft.row(), bottomRight.row());
                                      });
    }
}

void QQuickRepeater::setDelegate(QQmlComponent *delegate) {
    if (m_delegate == delegate)
        return;
    m_delegate = delegate;
    emit delegateChanged();
    regenerate();
}

QQuickItem *QQuickRepeater::itemAt(int index) const {
    return index >= 0 && index < m_items.size() ? m_items.at(index).data() : nullptr;
}

void QQuickRepeater::componentComplete() {
    QQuickItem::componentComplete();
    regenerate();
}

void QQuickRepeater::itemChange(ItemChange change, const ItemChangeData &value) {
    QQuickItem::itemChange(change, value);
    if (change == ItemParentHasChanged && isComponentComplete()) {
        for (const QPointer<QQuickItem> &item : std::as_const(m_items))
            if (item)
                item->setParentItem(value.item);
    }
}

int QQuickRepeater::modelCount() const { return m_objectModel ? m_objectModel->count() : m_adaptor.count(); }

QVariantMap QQuickRepeater::entry(int index) const { return m_adaptor.entry(index); }

void QQuickRepeater::clear() {
    const QList<QPointer<QQuickItem>> items = m_items;
    const QList<QPointer<QQmlContext>> contexts = m_contexts;
    m_items.clear();
    m_contexts.clear();
    for (qsizetype i = items.size() - 1; i >= 0; --i) {
        QQuickItem *item = items.at(i);
        if (!item)
            continue;
        emit itemRemoved(static_cast<int>(i), item);
        if (m_ownsItems)
            QtQmlPrivate::endObjects(item);
        item->setParentItem(nullptr);
        if (m_ownsItems)
            delete item;
    }
    for (const QPointer<QQmlContext> &c : contexts)
        delete c.data();
}

void QQuickRepeater::regenerate() {
    if (!isComponentComplete())
        return;
    const int oldCount = count();
    clear();
    QQuickItem *parent = parentItem();
    QQuickItem *previous = this;
    m_ownsItems = !m_objectModel;
    if (m_objectModel) {
        // The model's own items, placed as they are.
        const int n = parent ? m_objectModel->count() : 0;
        for (int i = 0; i < n; ++i) {
            auto *item = qobject_cast<QQuickItem *>(m_objectModel->get(i));
            if (!item)
                continue;
            item->setParentItem(parent);
            item->stackAfter(previous);
            previous = item;
            m_items.append(item);
            m_contexts.append(nullptr);
            emit itemAdded(i, item);
        }
        if (count() != oldCount)
            emit countChanged();
        return;
    }
    QQmlComponent *chosen = m_delegateModel ? m_delegateModel->delegate() : m_delegate.data();
    const int n = chosen && parent ? modelCount() : 0;
    for (int i = 0; i < n; ++i) {
        const QVariantMap props = entry(i);
        // A DelegateChooser picks the delegate of each entry; an entry it has none for has no item.
        QQmlComponent *delegate = QtQuickPrivate::resolveDelegate(chosen, props, i, 0);
        if (!delegate) {
            m_items.append(nullptr);
            m_contexts.append(nullptr);
            continue;
        }
        QQmlContext *outer = delegate->creationContext() ? delegate->creationContext() : qmlContext(this);
        if (!outer)
            break;
        auto *context = new QQmlContext(outer);
        for (auto it = props.cbegin(); it != props.cend(); ++it)
            context->setContextProperty(it.key(), it.value());
        QObject *object = delegate->beginCreate(context);
        auto *item = qobject_cast<QQuickItem *>(object);
        if (!item) {
            if (object)
                qWarning() << "Repeater: the delegate must make an Item";
            delete object;
            delete context;
            continue;
        }
        context->setParent(item);
        QtQuickPrivate::setRequiredProperties(delegate, item, props);
        item->setParentItem(parent);
        item->stackAfter(previous);
        previous = item;
        m_items.append(item);
        m_contexts.append(context);
        delegate->completeCreate();
        emit itemAdded(i, item);
    }
    if (count() != oldCount)
        emit countChanged();
}

void QQuickRepeater::updateRows(int first, int last) {
    for (int i = std::max(0, first); i <= last && i < m_contexts.size(); ++i) {
        QQmlContext *context = m_contexts.at(i);
        if (!context)
            continue;
        const QVariantMap props = entry(i);
        for (auto it = props.cbegin(); it != props.cend(); ++it)
            context->setContextProperty(it.key(), it.value());
        QQmlComponent *delegate = m_delegateModel ? m_delegateModel->delegate() : m_delegate.data();
        QtQuickPrivate::setRequiredProperties(QtQuickPrivate::resolveDelegate(delegate, props, i, 0), m_items.value(i),
                                              props);
    }
}

QQuickLoader::QQuickLoader(QQuickItem *parent) : QQuickItem(parent) {}

QQuickLoader::~QQuickLoader() { unload(); }

void QQuickLoader::setActive(bool active) {
    if (m_active == active)
        return;
    m_active = active;
    if (active)
        load();
    else
        unload();
    emit activeChanged();
}

void QQuickLoader::setSourceUrl(const QUrl &url) { setSource(url, QVariantMap()); }

void QQuickLoader::setSource(const QUrl &source, const QVariantMap &properties) {
    m_initialProperties = properties;
    if (m_source == source && m_item)
        return;
    const bool hadComponent = m_component && m_component != m_ownComponent;
    unload();
    m_source = source;
    if (hadComponent) {
        m_component = nullptr;
        emit sourceComponentChanged();
    }
    emit sourceChanged();
    load();
}

void QQuickLoader::setSourceComponent(QQmlComponent *component) {
    if (m_component == component && (component || !m_ownComponent))
        return;
    unload();
    const bool hadSource = !m_source.isEmpty();
    m_source = QUrl();
    m_component = component;
    if (hadSource)
        emit sourceChanged();
    emit sourceComponentChanged();
    load();
}

void QQuickLoader::setAsynchronous(bool asynchronous) {
    if (m_async == asynchronous)
        return;
    m_async = asynchronous;
    emit asynchronousChanged();
}

void QQuickLoader::componentComplete() {
    QQuickItem::componentComplete();
    load();
}

void QQuickLoader::setStatus(Status status) {
    if (m_status == status)
        return;
    const qreal oldProgress = progress();
    m_status = status;
    emit statusChanged();
    if (!qFuzzyCompare(oldProgress + 1, progress() + 1))
        emit progressChanged();
}

void QQuickLoader::unload() {
    for (const QMetaObject::Connection &c : std::as_const(m_itemConnections))
        disconnect(c);
    m_itemConnections.clear();
    const bool hadItem = !m_item.isNull();
    if (QObject *object = m_item) {
        QtQmlPrivate::endObjects(object);
        m_item = nullptr;
        if (auto *item = qobject_cast<QQuickItem *>(object))
            item->setParentItem(nullptr);
        delete object;
    }
    delete m_context.data();
    m_context = nullptr;
    if (m_ownComponent) {
        if (m_component == m_ownComponent)
            m_component = nullptr;
        delete m_ownComponent.data();
        m_ownComponent = nullptr;
    }
    if (hadItem)
        emit itemChanged();
    if (!m_updatingSize && isComponentComplete() && !widthValid() && !heightValid())
        setImplicitSize(0, 0);
    setStatus(Null);
}

void QQuickLoader::load() {
    if (!isComponentComplete() || !m_active || m_item)
        return;
    QQmlComponent *component = m_component;
    if (!component && !m_source.isEmpty()) {
        QQmlEngine *engine = qmlEngine(this);
        if (!engine) {
            setStatus(Error);
            return;
        }
        m_ownComponent = new QQmlComponent(engine, m_source, this);
        component = m_ownComponent;
    }
    if (!component) {
        setStatus(Null);
        return;
    }
    if (component->isError()) {
        qWarning().noquote() << "Loader:" << component->errorString();
        setStatus(Error);
        return;
    }
    QQmlContext *outer = component->creationContext() ? component->creationContext() : qmlContext(this);
    if (!outer && qmlEngine(this))
        outer = qmlEngine(this)->rootContext();
    if (!outer) {
        setStatus(Error);
        return;
    }
    m_context = new QQmlContext(outer, this);
    QObject *object = component->beginCreate(m_context);
    if (!object) {
        qWarning().noquote() << "Loader:" << component->errorString();
        delete m_context.data();
        m_context = nullptr;
        setStatus(Error);
        return;
    }
    if (!m_initialProperties.isEmpty())
        component->setInitialProperties(object, m_initialProperties);
    m_item = object;
    if (auto *item = qobject_cast<QQuickItem *>(object)) {
        item->setParentItem(this);
        auto sizeChanged = [this] { updateSize(); };
        m_itemConnections << connect(item, &QQuickItem::widthChanged, this, sizeChanged)
                          << connect(item, &QQuickItem::heightChanged, this, sizeChanged)
                          << connect(item, &QQuickItem::implicitWidthChanged, this, sizeChanged)
                          << connect(item, &QQuickItem::implicitHeightChanged, this, sizeChanged);
    } else {
        object->setParent(this);
    }
    component->completeCreate();
    updateSize();
    setStatus(Ready);
    emit itemChanged();
    emit loaded();
}

void QQuickLoader::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size())
        updateSize();
}

void QQuickLoader::updateSize() {
    auto *item = qobject_cast<QQuickItem *>(m_item.data());
    if (!item || m_updatingSize)
        return;
    m_updatingSize = true;
    // A loader with a size gives it to its item; one without takes the size of its item.
    if (widthValid())
        item->setWidth(width());
    if (heightValid())
        item->setHeight(height());
    setImplicitSize(item->width(), item->height());
    m_updatingSize = false;
}

#include "moc_qquickrepeater_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
