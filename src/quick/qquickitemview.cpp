// MIT License - see LICENSE
#include "qquickitemview_p.h"

#include "qqmlengine_p.h"

#include <QtCore/qabstractitemmodel.h>
#include <QtCore/qdebug.h>
#include <QtCore/qline.h>
#include <QtCore/qvariantanimation.h>
#include <QtGui/qevent.h>
#include <QtQml/qqml.h>
#include <QtQml/qqmlengine.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

// The names of the properties an object declares with "required property": a view sets those of them that its
// model has from the model, as Qt does.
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

} // namespace

// QQuickItemViewAttached

QQuickItemViewAttached::QQuickItemViewAttached(QObject *parent) : QObject(parent) {}

void QQuickItemViewAttached::setView(QQuickItem *view) {
    if (m_view == view)
        return;
    m_view = view;
    emit viewChanged();
}

void QQuickItemViewAttached::setIsCurrentItem(bool current) {
    if (m_isCurrentItem == current)
        return;
    m_isCurrentItem = current;
    emit isCurrentItemChanged();
}

void QQuickItemViewAttached::setDelayRemove(bool delay) {
    if (m_delayRemove == delay)
        return;
    m_delayRemove = delay;
    emit delayRemoveChanged();
}

// QQuickItemView

QQuickItemView::QQuickItemView(QQuickItem *parent) : QQuickFlickable(parent) {
    setFlag(ItemIsFocusScope, true);
    setActiveFocusOnTab(false);
}

QQuickItemView::~QQuickItemView() {
    for (const QMetaObject::Connection &c : std::as_const(m_modelConnections))
        disconnect(c);
    flushDisposed();
    const QList<FxItem *> items = m_items.values();
    m_items.clear();
    for (FxItem *fx : items) {
        delete fx->item.data();
        delete fx;
    }
    delete m_headerItem.data();
    delete m_footerItem.data();
    delete m_highlightItem.data();
}

void QQuickItemView::setModel(const QVariant &model) {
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
    if (m_objectModel)
        m_wrapperConnections << connect(m_objectModel, &QQmlObjectModel::childrenChanged, this, [this] { onReset(); });
    if (m_delegateModel)
        m_wrapperConnections << connect(m_delegateModel, &QQmlDelegateModel::modelChanged, this, [this] {
            connectItemModel();
            onReset();
        }) << connect(m_delegateModel, &QQmlDelegateModel::rootIndexChanged, this, [this] {
            connectItemModel();
            onReset();
        }) << connect(m_delegateModel, &QQmlDelegateModel::delegateChanged, this, [this] { onReset(); });
    connectItemModel();
    emit modelChanged();
    if (!isComponentComplete())
        return;
    releaseAllItems();
    refreshCount();
    const int oldIndex = m_currentIndex;
    if (m_count == 0)
        m_currentIndex = -1;
    else if (!m_currentIndexSet || m_currentIndex < 0)
        m_currentIndex = 0;
    else
        m_currentIndex = std::min(m_currentIndex, m_count - 1);
    if (oldIndex != m_currentIndex)
        emit currentIndexChanged();
    modelWasReset();
    layout();
    setViewStart(minExtent());
    layout();
    updateHighlight(true);
}

void QQuickItemView::connectItemModel() {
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
        m_modelConnections << connect(im, &QAbstractItemModel::rowsInserted, this,
                                      [this](const QModelIndex &parent, int first, int last) {
                                          if (m_adaptor.isRoot(parent))
                                              onRowsInserted(first, last);
                                      })
                           << connect(im, &QAbstractItemModel::rowsRemoved, this,
                                      [this](const QModelIndex &parent, int first, int last) {
                                          if (m_adaptor.isRoot(parent))
                                              onRowsRemoved(first, last);
                                      })
                           << connect(im, &QAbstractItemModel::rowsMoved, this, [this] { onReset(); })
                           << connect(im, &QAbstractItemModel::modelReset, this, [this] { onReset(); })
                           << connect(im, &QAbstractItemModel::layoutChanged, this, [this] { onReset(); })
                           << connect(im, &QAbstractItemModel::dataChanged, this,
                                      [this](const QModelIndex &topLeft, const QModelIndex &bottomRight) {
                                          if (m_adaptor.isRoot(topLeft.parent()))
                                              onDataChanged(topLeft.row(), bottomRight.row());
                                      });
    }
}

QQmlComponent *QQuickItemView::effectiveDelegate() const {
    if (m_delegateModel)
        return m_delegateModel->delegate();
    return m_delegate;
}

bool QQuickItemView::hasDelegate() const { return m_objectModel || effectiveDelegate(); }

void QQuickItemView::setDelegate(QQmlComponent *delegate) {
    if (m_delegate == delegate)
        return;
    m_delegate = delegate;
    emit delegateChanged();
    if (!isComponentComplete())
        return;
    releaseAllItems();
    modelWasReset();
    layout();
}

void QQuickItemView::setCurrentIndex(int index) {
    if (isComponentComplete() && (index < -1 || index >= m_count))
        return;
    m_currentIndexSet = true;
    if (index == m_currentIndex)
        return;
    m_currentIndex = index;
    emit currentIndexChanged();
    if (!isComponentComplete())
        return;
    if (index >= 0 && m_highlightFollows && !isDragging() && !isFlicking())
        positionViewAtIndex(index, Contain);
    updateCurrent();
    updateHighlight(false);
}

void QQuickItemView::setWrapEnabled(bool wrap) {
    if (m_wrap == wrap)
        return;
    m_wrap = wrap;
    emit keyNavigationWrapsChanged();
}

void QQuickItemView::setKeyNavigationEnabled(bool enabled) {
    const bool old = isKeyNavigationEnabled();
    m_keyNavigationSet = true;
    m_keyNavigation = enabled;
    if (old != enabled)
        emit keyNavigationEnabledChanged();
}

void QQuickItemView::setCacheBuffer(int buffer) {
    buffer = std::max(0, buffer);
    if (m_cacheBuffer == buffer)
        return;
    m_cacheBuffer = buffer;
    emit cacheBufferChanged();
    requestLayout();
}

void QQuickItemView::setHeader(QQmlComponent *header) {
    if (m_header == header)
        return;
    m_header = header;
    emit headerChanged();
    if (isComponentComplete())
        recreateHeader();
}

void QQuickItemView::setFooter(QQmlComponent *footer) {
    if (m_footer == footer)
        return;
    m_footer = footer;
    emit footerChanged();
    if (isComponentComplete())
        recreateFooter();
}

void QQuickItemView::setHighlight(QQmlComponent *highlight) {
    if (m_highlight == highlight)
        return;
    m_highlight = highlight;
    emit highlightChanged();
    if (isComponentComplete())
        recreateHighlight();
}

void QQuickItemView::setHighlightFollowsCurrentItem(bool follows) {
    if (m_highlightFollows == follows)
        return;
    m_highlightFollows = follows;
    emit highlightFollowsCurrentItemChanged();
    updateHighlight(true);
}

void QQuickItemView::setHighlightMoveDuration(int duration) {
    if (m_highlightMoveDuration == duration)
        return;
    m_highlightMoveDuration = duration;
    emit highlightMoveDurationChanged();
}

void QQuickItemView::setHighlightMoveVelocity(qreal velocity) {
    if (qFuzzyCompare(m_highlightMoveVelocity + 1, velocity + 1))
        return;
    m_highlightMoveVelocity = velocity;
    emit highlightMoveVelocityChanged();
}

void QQuickItemView::componentComplete() {
    QQuickFlickable::componentComplete();
    recreateHeader();
    recreateFooter();
    recreateHighlight();
    refreshCount();
    if (m_currentIndex >= m_count)
        m_currentIndex = m_count - 1;
    if (m_currentIndex < 0 && !m_currentIndexSet && m_count > 0) {
        m_currentIndex = 0;
        emit currentIndexChanged();
    }
    modelWasReset();
    layout();
    setViewStart(minExtent());
    layout();
    if (m_currentIndex > 0 && m_highlightFollows)
        positionViewAtIndex(m_currentIndex, Contain);
    updateCurrent();
    updateHighlight(true);
}

void QQuickItemView::viewportMoved() { requestLayout(); }

void QQuickItemView::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickFlickable::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size())
        requestLayout();
}

void QQuickItemView::disposeItem(QQuickItem *item) {
    if (!item)
        return;
    // Deleted at the next layout: the item may be the one whose signal made the view lay out now.
    disconnect(item, nullptr, this, nullptr);
    item->setVisible(false);
    item->setParentItem(nullptr);
    m_disposed.append(item);
}

void QQuickItemView::flushDisposed() {
    // Later, from the event loop: a delegate can be disposed of while it handles an event, as when a click on it
    // changes the model, and deleting it now would pull it out from under its own handler.
    const QList<QPointer<QQuickItem>> items = std::exchange(m_disposed, {});
    for (const QPointer<QQuickItem> &item : items) {
        if (item)
            item->deleteLater();
    }
}

void QQuickItemView::requestLayout() {
    if (!isComponentComplete())
        return;
    if (m_inLayout) {
        m_layoutAgain = true;
        return;
    }
    layout();
}

void QQuickItemView::forceLayout() { requestLayout(); }

qreal QQuickItemView::majorSize(const QQuickItem *item) const {
    if (!item)
        return 0;
    return scrollsVertically() ? item->height() : item->width();
}

void QQuickItemView::setMajorPos(QQuickItem *item, qreal pos) const {
    if (!item)
        return;
    if (scrollsVertically())
        item->setY(pos);
    else
        item->setX(pos);
}

void QQuickItemView::setViewStart(qreal pos) {
    if (scrollsVertically())
        setContentY(pos);
    else
        setContentX(pos);
}

void QQuickItemView::setContentMajor(qreal origin, qreal size) {
    if (scrollsVertically()) {
        setOrigin(originX(), origin);
        setContentHeight(size);
    } else {
        setOrigin(origin, originY());
        setContentWidth(size);
    }
}

void QQuickItemView::shiftItemsBy(qreal delta) {
    for (FxItem *fx : std::as_const(m_items)) {
        fx->pos += delta;
        setMajorPos(fx->item, fx->pos);
    }
    if (m_highlightItem) {
        const QPointF offset = scrollsVertically() ? QPointF(0, delta) : QPointF(delta, 0);
        m_highlightItem->setPosition(m_highlightItem->position() + offset);
        m_highlightFrom += offset;
        m_highlightTo += offset;
    }
    shiftContent(scrollsVertically() ? 0 : delta, scrollsVertically() ? delta : 0);
}

int QQuickItemView::modelCount() const { return m_objectModel ? m_objectModel->count() : m_adaptor.count(); }

QVariantMap QQuickItemView::entry(int index) const { return m_adaptor.entry(index); }

void QQuickItemView::setEntry(FxItem *fx) {
    if (!fx || !fx->item || !fx->context)
        return;
    const QVariantMap props = entry(fx->index);
    for (auto it = props.cbegin(); it != props.cend(); ++it)
        fx->context->setContextProperty(it.key(), it.value());
    const QStringList required = requiredProperties(fx->item);
    QQmlComponent *delegate = effectiveDelegate();
    if (required.isEmpty() || !delegate)
        return;
    QVariantMap values;
    for (const QString &name : required)
        if (props.contains(name))
            values.insert(name, props.value(name));
    if (!values.isEmpty())
        delegate->setInitialProperties(fx->item, values);
}

void QQuickItemView::refreshCount() {
    const int n = modelCount();
    if (n == m_count)
        return;
    m_count = n;
    emit countChanged();
}

QQuickItemView::FxItem *QQuickItemView::itemFor(int index, bool create) {
    if (FxItem *fx = m_items.value(index)) {
        if (fx->item)
            return fx;
        delete m_items.take(index);
    }
    if (!create || index < 0 || index >= m_count)
        return nullptr;
    if (m_objectModel) {
        // The model's own item, shown as it is.
        auto *item = qobject_cast<QQuickItem *>(m_objectModel->get(index));
        if (!item)
            return nullptr;
        if (QQuickItemViewAttached *attached = attachedFor(item)) {
            attached->setView(this);
            attached->setIsCurrentItem(index == m_currentIndex);
        }
        item->setZ(1);
        item->setParentItem(contentItem());
        item->setVisible(true);
        auto *fx = new FxItem;
        fx->item = item;
        fx->index = index;
        fx->owned = false;
        m_items.insert(index, fx);
        watchSize(item);
        return fx;
    }
    QQmlComponent *delegate = effectiveDelegate();
    if (!delegate)
        return nullptr;
    QQmlContext *outer = delegate->creationContext() ? delegate->creationContext() : qmlContext(this);
    if (!outer)
        return nullptr;
    auto *context = new QQmlContext(outer);
    const QVariantMap props = entry(index);
    for (auto it = props.cbegin(); it != props.cend(); ++it)
        context->setContextProperty(it.key(), it.value());
    QObject *object = delegate->beginCreate(context);
    auto *item = qobject_cast<QQuickItem *>(object);
    if (!item) {
        if (object)
            qWarning() << metaObject()->className() << ": the delegate must make an Item";
        else
            qWarning().noquote() << delegate->errorString();
        delete object;
        delete context;
        return nullptr;
    }
    context->setParent(item);
    const QStringList required = requiredProperties(item);
    if (!required.isEmpty()) {
        QVariantMap values;
        for (const QString &name : required)
            if (props.contains(name))
                values.insert(name, props.value(name));
        if (!values.isEmpty())
            delegate->setInitialProperties(item, values);
    }
    if (QQuickItemViewAttached *attached = attachedFor(item)) {
        attached->setView(this);
        attached->setIsCurrentItem(index == m_currentIndex);
    }
    // Above the highlight, which is at z 0.
    item->setZ(1);
    item->setParentItem(contentItem());
    delegate->completeCreate();
    auto *fx = new FxItem;
    fx->item = item;
    fx->context = context;
    fx->index = index;
    m_items.insert(index, fx);
    watchSize(item);
    return fx;
}

void QQuickItemView::watchSize(QQuickItem *item) {
    connect(item, &QQuickItem::widthChanged, this, [this] { requestLayout(); });
    connect(item, &QQuickItem::heightChanged, this, [this] { requestLayout(); });
}

void QQuickItemView::releaseItem(int index) {
    FxItem *fx = m_items.take(index);
    if (!fx)
        return;
    if (!fx->owned) {
        // An ObjectModel's item goes back to the model, out of the scene.
        if (fx->item) {
            disconnect(fx->item, nullptr, this, nullptr);
            fx->item->setParentItem(nullptr);
        }
        delete fx;
        return;
    }
    disposeItem(fx->item);
    delete fx;
}

void QQuickItemView::releaseAllItems(bool keepCurrent) {
    const QList<int> keys = m_items.keys();
    for (int k : keys)
        if (!keepCurrent || k != m_currentIndex)
            releaseItem(k);
}

QQuickItem *QQuickItemView::createExtra(QQmlComponent *component) {
    if (!component)
        return nullptr;
    QQmlContext *outer = component->creationContext() ? component->creationContext() : qmlContext(this);
    if (!outer)
        return nullptr;
    auto *context = new QQmlContext(outer, this);
    QObject *object = component->beginCreate(context);
    auto *item = qobject_cast<QQuickItem *>(object);
    if (!item) {
        delete object;
        delete context;
        return nullptr;
    }
    context->setParent(item);
    item->setParentItem(contentItem());
    component->completeCreate();
    return item;
}

void QQuickItemView::recreateHeader() {
    if (m_headerItem)
        disposeItem(m_headerItem);
    m_headerItem = createExtra(m_header);
    if (m_headerItem)
        watchSize(m_headerItem);
    emit headerItemChanged();
    requestLayout();
}

void QQuickItemView::recreateFooter() {
    if (m_footerItem)
        disposeItem(m_footerItem);
    m_footerItem = createExtra(m_footer);
    if (m_footerItem)
        watchSize(m_footerItem);
    emit footerItemChanged();
    requestLayout();
}

void QQuickItemView::recreateHighlight() {
    if (m_highlightAnimation)
        m_highlightAnimation->stop();
    if (m_highlightItem)
        disposeItem(m_highlightItem);
    m_highlightItem = createExtra(m_highlight);
    if (m_highlightItem)
        m_highlightItem->setZ(0);
    emit highlightItemChanged();
    updateHighlight(true);
}

void QQuickItemView::updateCurrent() {
    for (FxItem *fx : std::as_const(m_items))
        if (fx->item)
            if (QQuickItemViewAttached *attached = attachedFor(fx->item))
                attached->setIsCurrentItem(fx->index == m_currentIndex);
    FxItem *current = m_currentIndex >= 0 ? m_items.value(m_currentIndex) : nullptr;
    QQuickItem *item = current ? current->item.data() : nullptr;
    if (item != m_currentItem.data()) {
        m_currentItem = item;
        emit currentItemChanged();
    }
}

void QQuickItemView::updateHighlight(bool immediate) {
    if (!m_highlightItem || !m_highlightFollows || !m_currentItem)
        return;
    const QRectF rect = highlightRect();
    if (rect.isNull())
        return;
    m_highlightItem->setSize(rect.size());
    const QPointF target = rect.topLeft();
    const QPointF now = m_highlightItem->position();
    if (m_highlightAnimation && m_highlightAnimation->state() == QAbstractAnimation::Running && target == m_highlightTo)
        return;
    const qreal distance = QLineF(now, target).length();
    int duration = m_highlightMoveDuration;
    if (duration < 0)
        duration = m_highlightMoveVelocity > 0 ? static_cast<int>(distance / m_highlightMoveVelocity * 1000.0) : 0;
    if (immediate || duration <= 0 || distance < 0.5) {
        if (m_highlightAnimation)
            m_highlightAnimation->stop();
        m_highlightTo = target;
        m_highlightItem->setPosition(target);
        return;
    }
    if (!m_highlightAnimation) {
        m_highlightAnimation = new QVariantAnimation(this);
        m_highlightAnimation->setStartValue(0.0);
        m_highlightAnimation->setEndValue(1.0);
        connect(m_highlightAnimation, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
            if (!m_highlightItem)
                return;
            const qreal t = value.toReal();
            m_highlightItem->setPosition(m_highlightFrom + (m_highlightTo - m_highlightFrom) * t);
        });
    }
    m_highlightAnimation->stop();
    m_highlightFrom = now;
    m_highlightTo = target;
    m_highlightAnimation->setDuration(duration);
    m_highlightAnimation->setEasingCurve(QEasingCurve(QEasingCurve::InOutQuad));
    m_highlightAnimation->start();
}

void QQuickItemView::moveCurrentBy(int delta, bool wrap) {
    if (m_count == 0)
        return;
    int index = m_currentIndex < 0 ? 0 : m_currentIndex + delta;
    if (index < 0)
        index = wrap ? m_count - 1 : m_currentIndex;
    else if (index >= m_count)
        index = wrap ? 0 : m_currentIndex;
    setCurrentIndex(index);
}

void QQuickItemView::rowsInserted(int, int, int) {}
void QQuickItemView::rowsRemoved(int, int) {}
void QQuickItemView::modelWasReset() {}

void QQuickItemView::onRowsInserted(int first, int last) {
    const int n = last - first + 1;
    if (n <= 0)
        return;
    const int oldCount = m_count;
    QMap<int, FxItem *> shifted;
    for (FxItem *fx : std::as_const(m_items)) {
        if (fx->index >= first)
            fx->index += n;
        shifted.insert(fx->index, fx);
    }
    m_items = shifted;
    refreshCount();
    if (!isComponentComplete())
        return;
    if (m_currentIndex >= first) {
        m_currentIndex += n;
        emit currentIndexChanged();
    } else if (m_currentIndex < 0 && !m_currentIndexSet && m_count > 0) {
        m_currentIndex = 0;
        emit currentIndexChanged();
    }
    rowsInserted(first, n, oldCount);
    for (FxItem *fx : std::as_const(m_items))
        if (fx->index >= first)
            setEntry(fx);
    layout();
    updateHighlight(false);
}

void QQuickItemView::onRowsRemoved(int first, int last) {
    const int n = last - first + 1;
    if (n <= 0)
        return;
    for (int i = first; i <= last; ++i)
        releaseItem(i);
    QMap<int, FxItem *> shifted;
    for (FxItem *fx : std::as_const(m_items)) {
        if (fx->index > last)
            fx->index -= n;
        shifted.insert(fx->index, fx);
    }
    m_items = shifted;
    refreshCount();
    if (!isComponentComplete())
        return;
    const int oldIndex = m_currentIndex;
    if (m_count == 0)
        m_currentIndex = -1;
    else if (m_currentIndex > last)
        m_currentIndex -= n;
    else if (m_currentIndex >= first)
        m_currentIndex = std::min(first, m_count - 1);
    rowsRemoved(first, n);
    for (FxItem *fx : std::as_const(m_items))
        if (fx->index >= first)
            setEntry(fx);
    layout();
    if (!isMoving())
        setViewStart(std::clamp(viewStart(), minExtent(), maxExtent()));
    if (oldIndex != m_currentIndex)
        emit currentIndexChanged();
    updateCurrent();
    updateHighlight(false);
}

void QQuickItemView::onReset() {
    releaseAllItems();
    refreshCount();
    if (!isComponentComplete())
        return;
    const int oldIndex = m_currentIndex;
    if (m_count == 0)
        m_currentIndex = -1;
    else if (m_currentIndex >= m_count)
        m_currentIndex = m_count - 1;
    else if (m_currentIndex < 0 && !m_currentIndexSet)
        m_currentIndex = 0;
    modelWasReset();
    layout();
    if (!isMoving())
        setViewStart(std::clamp(viewStart(), minExtent(), maxExtent()));
    if (oldIndex != m_currentIndex)
        emit currentIndexChanged();
    updateCurrent();
    updateHighlight(true);
}

void QQuickItemView::onDataChanged(int first, int last) {
    for (FxItem *fx : std::as_const(m_items))
        if (fx->index >= first && fx->index <= last)
            setEntry(fx);
}

void QQuickItemView::positionViewAtIndex(int index, int mode) {
    if (!isComponentComplete() || index < 0 || index >= m_count)
        return;
    cancelFlick();
    layout();
    // The size of the content is known better once the item is there, so the position is worked out again.
    for (int pass = 0; pass < 3; ++pass) {
        const QRectF r = ensureItemRect(index);
        if (!r.isValid() && r.isNull())
            return;
        const qreal s = scrollsVertically() ? r.top() : r.left();
        const qreal e = scrollsVertically() ? r.bottom() : r.right();
        const qreal vs = viewStart();
        const qreal vz = viewSize();
        qreal target = vs;
        switch (mode) {
        case Center:
            target = (s + e) / 2 - vz / 2;
            break;
        case End:
            target = e - vz;
            break;
        case Visible:
            if (e <= vs || s >= vs + vz)
                target = s < vs ? s : e - vz;
            break;
        case Contain:
            if (e - s > vz || s < vs)
                target = s;
            else if (e > vs + vz)
                target = e - vz;
            break;
        case Beginning:
        case SnapPosition:
        default:
            target = s;
            break;
        }
        target = std::clamp(target, minExtent(), maxExtent());
        if (qFuzzyCompare(target + 1, vs + 1))
            break;
        setViewStart(target);
        layout();
    }
    updateCurrent();
    updateHighlight(false);
}

void QQuickItemView::positionViewAtBeginning() {
    if (!isComponentComplete() || m_count == 0)
        return;
    positionViewAtIndex(0, Beginning);
    setViewStart(minExtent());
    layout();
}

void QQuickItemView::positionViewAtEnd() {
    if (!isComponentComplete() || m_count == 0)
        return;
    positionViewAtIndex(m_count - 1, End);
    setViewStart(maxExtent());
    layout();
}

int QQuickItemView::indexAt(qreal x, qreal y) const {
    for (const FxItem *fx : std::as_const(m_items)) {
        const QQuickItem *item = fx->item;
        if (item && item->isVisible() && QRectF(item->position(), item->size()).contains(QPointF(x, y)))
            return fx->index;
    }
    return -1;
}

QQuickItem *QQuickItemView::itemAt(qreal x, qreal y) const {
    const int index = indexAt(x, y);
    return index >= 0 ? itemAtIndex(index) : nullptr;
}

QQuickItem *QQuickItemView::itemAtIndex(int index) const {
    const FxItem *fx = m_items.value(index);
    return fx ? fx->item.data() : nullptr;
}

// QQuickListView

QQuickListView::QQuickListView(QQuickItem *parent) : QQuickItemView(parent) { setFlickableDirection(VerticalFlick); }

QQuickListView::~QQuickListView() = default;

QQuickItemViewAttached *QQuickListView::qmlAttachedProperties(QObject *object) {
    return new QQuickItemViewAttached(object);
}

QQuickItemViewAttached *QQuickListView::attachedFor(QObject *object) const {
    return qobject_cast<QQuickItemViewAttached *>(qmlAttachedPropertiesObject<QQuickListView>(object, true));
}

void QQuickListView::setOrientation(Orientation orientation) {
    if (m_orientation == orientation)
        return;
    m_orientation = orientation;
    setFlickableDirection(orientation == Vertical ? VerticalFlick : HorizontalFlick);
    // The content no longer has a size along the old direction.
    if (orientation == Vertical) {
        setContentWidth(-1);
        setOrigin(0, originY());
        setContentX(0);
    } else {
        setContentHeight(-1);
        setOrigin(originX(), 0);
        setContentY(0);
    }
    emit orientationChanged();
    if (!isComponentComplete())
        return;
    releaseAllItems();
    m_anchorIndex = -1;
    layout();
    setViewStart(minExtent());
    layout();
}

void QQuickListView::setSpacing(qreal spacing) {
    if (qFuzzyCompare(m_spacing + 1, spacing + 1))
        return;
    m_spacing = spacing;
    emit spacingChanged();
    requestLayout();
}

qreal QQuickListView::averageSize() const { return m_sizeCount > 0 ? m_sizeSum / m_sizeCount : 20.0; }

void QQuickListView::incrementCurrentIndex() { moveCurrentBy(1, isWrapEnabled()); }

void QQuickListView::decrementCurrentIndex() { moveCurrentBy(-1, isWrapEnabled()); }

void QQuickListView::layout() {
    if (!isComponentComplete())
        return;
    if (m_inLayout) {
        m_layoutAgain = true;
        return;
    }
    flushDisposed();
    m_inLayout = true;
    for (int pass = 0; pass < 4; ++pass) {
        m_layoutAgain = false;
        layoutOnce();
        if (!m_layoutAgain)
            break;
    }
    m_inLayout = false;
    updateCurrent();
    updateHighlight(false);
}

void QQuickListView::layoutOnce() {
    const int n = count();
    const qreal h = headerSize();
    if (!hasDelegate() || n == 0) {
        releaseAllItems();
        m_anchorIndex = -1;
        m_firstIndex = m_lastIndex = -1;
        setMajorPos(headerItem(), -h);
        setMajorPos(footerItem(), 0);
        setContentMajor(-h, h + footerSize());
        return;
    }
    const qreal step = averageSize() + m_spacing;
    const qreal start = viewStart();
    const qreal size = viewSize();
    qreal from = start - cacheBuffer();
    qreal to = start + size + cacheBuffer();
    if (m_anchorIndex >= n) {
        m_anchorPos -= (m_anchorIndex - (n - 1)) * step;
        m_anchorIndex = n - 1;
    }
    if (m_anchorIndex < 0) {
        int index = step > 0 ? static_cast<int>(std::floor(std::max<qreal>(0, start) / step)) : 0;
        index = std::clamp(index, 0, n - 1);
        m_anchorIndex = index;
        m_anchorPos = index * step;
    } else if (m_anchorPos > to + size || m_anchorPos + step < from - size) {
        // The view jumped far from the items it has: start again from an estimate near where it is now.
        int index = m_anchorIndex + static_cast<int>(std::floor((start - m_anchorPos) / step));
        index = std::clamp(index, 0, n - 1);
        m_anchorPos += (index - m_anchorIndex) * step;
        m_anchorIndex = index;
        releaseAllItems(true);
    }

    QList<int> run;
    qreal pos = m_anchorPos;
    for (int index = m_anchorIndex; index < n; ++index) {
        if (index != m_anchorIndex && pos >= to)
            break;
        FxItem *fx = itemFor(index, true);
        if (!fx)
            break;
        fx->pos = pos;
        setMajorPos(fx->item, pos);
        run.append(index);
        pos += majorSize(fx->item) + m_spacing;
    }
    if (run.isEmpty()) {
        releaseAllItems();
        m_firstIndex = m_lastIndex = -1;
        setContentMajor(-h, h + footerSize());
        return;
    }
    pos = m_anchorPos;
    for (int index = m_anchorIndex - 1; index >= 0 && pos > from && pos - m_spacing - step <= to; --index) {
        FxItem *fx = itemFor(index, true);
        if (!fx)
            break;
        const qreal p = pos - m_spacing - majorSize(fx->item);
        fx->pos = p;
        setMajorPos(fx->item, p);
        run.prepend(index);
        pos = p;
    }
    const auto endOf = [this](int index) {
        const FxItem *fx = m_items.value(index);
        return fx->pos + majorSize(fx->item);
    };
    while (run.size() > 1 && endOf(run.first()) < from)
        run.removeFirst();
    while (run.size() > 1 && m_items.value(run.last())->pos >= to)
        run.removeLast();
    m_firstIndex = run.first();
    m_lastIndex = run.last();
    const QList<int> keys = m_items.keys();
    for (int k : keys)
        if ((k < m_firstIndex || k > m_lastIndex) && k != currentIndex())
            releaseItem(k);

    FxItem *first = m_items.value(m_firstIndex);
    if (m_firstIndex == 0 && !qFuzzyIsNull(first->pos)) {
        // The estimate was off: the first entry starts the content.
        shiftItemsBy(-first->pos);
    }
    m_anchorIndex = m_firstIndex;
    m_anchorPos = first->pos;

    m_sizeSum = 0;
    m_sizeCount = 0;
    for (int index = m_firstIndex; index <= m_lastIndex; ++index) {
        m_sizeSum += majorSize(m_items.value(index)->item);
        ++m_sizeCount;
    }
    const qreal step2 = averageSize() + m_spacing;
    const FxItem *last = m_items.value(m_lastIndex);
    const qreal itemsStart = m_firstIndex == 0 ? first->pos : first->pos - m_firstIndex * step2;
    const qreal itemsEnd = last->pos + majorSize(last->item) + (n - 1 - m_lastIndex) * step2;
    setMajorPos(headerItem(), itemsStart - h);
    setMajorPos(footerItem(), itemsEnd);
    setContentMajor(itemsStart - h, h + (itemsEnd - itemsStart) + footerSize());
}

QRectF QQuickListView::ensureItemRect(int index) {
    const auto rectOf = [](const FxItem *fx) {
        return fx && fx->item ? QRectF(fx->item->position(), fx->item->size()) : QRectF();
    };
    if (m_firstIndex >= 0 && index >= m_firstIndex && index <= m_lastIndex)
        return rectOf(m_items.value(index));
    const qreal step = averageSize() + m_spacing;
    qreal pos = index * step;
    if (m_firstIndex >= 0) {
        const FxItem *first = m_items.value(m_firstIndex);
        const FxItem *last = m_items.value(m_lastIndex);
        pos = index < m_firstIndex ? first->pos - (m_firstIndex - index) * step
                                   : last->pos + majorSize(last->item) + m_spacing + (index - m_lastIndex - 1) * step;
    }
    releaseAllItems(true);
    m_anchorIndex = index;
    m_anchorPos = pos;
    m_firstIndex = m_lastIndex = -1;
    // Lays out around the new anchor, not around the view, which moves there next.
    m_inLayout = true;
    setViewStart(pos);
    m_inLayout = false;
    layout();
    return rectOf(m_items.value(index));
}

QRectF QQuickListView::highlightRect() const {
    const FxItem *fx = currentIndex() >= 0 ? m_items.value(currentIndex()) : nullptr;
    if (!fx || !fx->item)
        return {};
    return QRectF(fx->item->position(), fx->item->size());
}

void QQuickListView::rowsInserted(int first, int count, int oldCount) {
    if (m_anchorIndex < 0 || oldCount == 0) {
        m_anchorIndex = -1;
        return;
    }
    if (first > m_anchorIndex)
        return;
    // At the top, new entries at the top show; elsewhere the entries in view stay where they are.
    if (first == 0 && m_anchorIndex == 0 && viewStart() <= minExtent() + 0.5)
        return;
    m_anchorIndex += count;
}

void QQuickListView::rowsRemoved(int first, int count) {
    if (m_anchorIndex < 0)
        return;
    if (first + count <= m_anchorIndex)
        m_anchorIndex -= count;
    else if (first <= m_anchorIndex)
        m_anchorIndex = first;
    if (m_anchorIndex >= this->count())
        m_anchorIndex = this->count() - 1;
}

void QQuickListView::modelWasReset() {
    m_anchorIndex = -1;
    m_firstIndex = m_lastIndex = -1;
}

void QQuickListView::keyPressEvent(QKeyEvent *event) {
    if (!isKeyNavigationEnabled() || count() == 0) {
        event->ignore();
        return;
    }
    const bool vertical = scrollsVertically();
    const int old = currentIndex();
    const int key = event->key();
    if ((vertical && key == Qt::Key_Up) || (!vertical && key == Qt::Key_Left))
        decrementCurrentIndex();
    else if ((vertical && key == Qt::Key_Down) || (!vertical && key == Qt::Key_Right))
        incrementCurrentIndex();
    else {
        event->ignore();
        return;
    }
    event->setAccepted(currentIndex() != old);
}

// QQuickGridView

QQuickGridView::QQuickGridView(QQuickItem *parent) : QQuickItemView(parent) { setFlickableDirection(VerticalFlick); }

QQuickGridView::~QQuickGridView() = default;

QQuickItemViewAttached *QQuickGridView::qmlAttachedProperties(QObject *object) {
    return new QQuickItemViewAttached(object);
}

QQuickItemViewAttached *QQuickGridView::attachedFor(QObject *object) const {
    return qobject_cast<QQuickItemViewAttached *>(qmlAttachedPropertiesObject<QQuickGridView>(object, true));
}

void QQuickGridView::setCellWidth(qreal width) {
    if (qFuzzyCompare(m_cellWidth + 1, width + 1))
        return;
    m_cellWidth = width;
    emit cellWidthChanged();
    requestLayout();
}

void QQuickGridView::setCellHeight(qreal height) {
    if (qFuzzyCompare(m_cellHeight + 1, height + 1))
        return;
    m_cellHeight = height;
    emit cellHeightChanged();
    requestLayout();
}

void QQuickGridView::setFlow(Flow flow) {
    if (m_flow == flow)
        return;
    m_flow = flow;
    setFlickableDirection(flow == FlowLeftToRight ? VerticalFlick : HorizontalFlick);
    if (flow == FlowLeftToRight) {
        setContentWidth(-1);
        setOrigin(0, originY());
        setContentX(0);
    } else {
        setContentHeight(-1);
        setOrigin(originX(), 0);
        setContentY(0);
    }
    emit flowChanged();
    if (!isComponentComplete())
        return;
    layout();
    setViewStart(minExtent());
    layout();
}

int QQuickGridView::cellsPerLine() const {
    const qreal across = scrollsVertically() ? width() : height();
    const qreal cell = scrollsVertically() ? m_cellWidth : m_cellHeight;
    if (cell <= 0 || across <= 0)
        return 1;
    return std::max(1, static_cast<int>(std::floor(across / cell)));
}

QRectF QQuickGridView::cellRect(int index) const {
    const int per = cellsPerLine();
    const int line = index / per;
    const int at = index % per;
    if (scrollsVertically())
        return QRectF(at * m_cellWidth, line * m_cellHeight, m_cellWidth, m_cellHeight);
    return QRectF(line * m_cellWidth, at * m_cellHeight, m_cellWidth, m_cellHeight);
}

void QQuickGridView::layout() {
    if (!isComponentComplete())
        return;
    if (m_inLayout) {
        m_layoutAgain = true;
        return;
    }
    flushDisposed();
    m_inLayout = true;
    for (int pass = 0; pass < 4; ++pass) {
        m_layoutAgain = false;
        const int n = count();
        const qreal h = headerSize();
        const qreal line = lineSize();
        if (!hasDelegate() || n == 0 || line <= 0) {
            releaseAllItems();
            setMajorPos(headerItem(), -h);
            setMajorPos(footerItem(), 0);
            setContentMajor(-h, h + footerSize());
            if (!m_layoutAgain)
                break;
            continue;
        }
        const int per = cellsPerLine();
        const int lines = (n + per - 1) / per;
        const qreal from = viewStart() - cacheBuffer();
        const qreal to = viewStart() + viewSize() + cacheBuffer();
        const int firstLine = std::clamp(static_cast<int>(std::floor(from / line)), 0, lines - 1);
        const int lastLine = std::clamp(static_cast<int>(std::ceil(to / line)) - 1, 0, lines - 1);
        const int firstIndex = firstLine * per;
        const int lastIndex = std::min(n - 1, (lastLine + 1) * per - 1);
        const QList<int> keys = m_items.keys();
        for (int k : keys)
            if ((k < firstIndex || k > lastIndex) && k != currentIndex())
                releaseItem(k);
        for (int index = firstIndex; index <= lastIndex; ++index) {
            FxItem *fx = itemFor(index, true);
            if (!fx)
                break;
            const QRectF r = cellRect(index);
            fx->item->setPosition(r.topLeft());
            fx->pos = scrollsVertically() ? r.top() : r.left();
        }
        if (FxItem *current = m_items.value(currentIndex()); current && current->item)
            current->item->setPosition(cellRect(currentIndex()).topLeft());
        setMajorPos(headerItem(), -h);
        setMajorPos(footerItem(), lines * line);
        setContentMajor(-h, h + lines * line + footerSize());
        if (!m_layoutAgain)
            break;
    }
    m_inLayout = false;
    updateCurrent();
    updateHighlight(false);
}

QRectF QQuickGridView::ensureItemRect(int index) {
    FxItem *fx = itemFor(index, true);
    if (!fx)
        return {};
    const QRectF r = cellRect(index);
    fx->item->setPosition(r.topLeft());
    return r;
}

QRectF QQuickGridView::highlightRect() const {
    if (currentIndex() < 0)
        return {};
    return cellRect(currentIndex());
}

void QQuickGridView::moveCurrentIndexUp() { moveCurrentBy(scrollsVertically() ? -cellsPerLine() : -1, false); }

void QQuickGridView::moveCurrentIndexDown() {
    if (scrollsVertically() && currentIndex() + cellsPerLine() >= count())
        return;
    moveCurrentBy(scrollsVertically() ? cellsPerLine() : 1, false);
}

void QQuickGridView::moveCurrentIndexLeft() {
    moveCurrentBy(scrollsVertically() ? -1 : -cellsPerLine(), scrollsVertically() && isWrapEnabled());
}

void QQuickGridView::moveCurrentIndexRight() {
    if (!scrollsVertically() && currentIndex() + cellsPerLine() >= count())
        return;
    moveCurrentBy(scrollsVertically() ? 1 : cellsPerLine(), scrollsVertically() && isWrapEnabled());
}

void QQuickGridView::keyPressEvent(QKeyEvent *event) {
    if (!isKeyNavigationEnabled() || count() == 0) {
        event->ignore();
        return;
    }
    const int old = currentIndex();
    switch (event->key()) {
    case Qt::Key_Up:
        moveCurrentIndexUp();
        break;
    case Qt::Key_Down:
        moveCurrentIndexDown();
        break;
    case Qt::Key_Left:
        moveCurrentIndexLeft();
        break;
    case Qt::Key_Right:
        moveCurrentIndexRight();
        break;
    default:
        event->ignore();
        return;
    }
    event->setAccepted(currentIndex() != old);
}

#include "moc_qquickitemview_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
