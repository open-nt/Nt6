// MIT License - see LICENSE
#include "qquickpathview_p.h"

#include "qjsruntime_p.h"
#include "qqmlengine_p.h"
#include "qquickpath_p.h"

#include <QtCore/qabstractitemmodel.h>
#include <QtCore/qdebug.h>
#include <QtCore/qeasingcurve.h>
#include <QtCore/qline.h>
#include <QtGui/qevent.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qstylehints.h>
#include <QtQml/qqml.h>
#include <QtQml/qqmlcontext.h>
#include <QtQml/qqmlengine.h>
#include <QtQuick/qquickwindow.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

/*
    PathView places the delegates of its model along its path. pathItemCount places (all the entries if it is not
    set) are spread evenly along the path, or as its PathPercent elements say; offset moves every item along by
    that many places, wrapping round after count. With a highlight range, the place of the current item is
    preferredHighlightBegin of the way along; StrictlyEnforceRange keeps the current item there, so that dragging
    the view changes the current index, and a new current index moves the items. A delegate is centred on its point
    of the path, and reads the values of the path's PathAttribute elements there as PathView.<name>, interpolated
    between the places they are given.
*/

namespace {

constexpr qreal kMinimumFlickVelocity = 50.0;
constexpr qint64 kVelocityWindowMs = 100;
// A flick slows down by this many pixels per second, each second, for each unit of flickDeceleration.
constexpr qreal kDecelerationScale = 10.0;

qreal interpolate(const QList<QPointF> &points, qreal x) {
    if (points.isEmpty())
        return x;
    if (x <= points.constFirst().x())
        return points.constFirst().y();
    for (qsizetype i = 1; i < points.size(); ++i) {
        const QPointF a = points.at(i - 1);
        const QPointF b = points.at(i);
        if (x <= b.x()) {
            const qreal span = b.x() - a.x();
            return span <= 0 ? b.y() : a.y() + (b.y() - a.y()) * (x - a.x()) / span;
        }
    }
    return points.constLast().y();
}

} // namespace

// ---- The attached object ----

QQuickPathViewAttached::QQuickPathViewAttached(QObject *parent) : QObject(parent) {}

QQuickPathViewAttached::~QQuickPathViewAttached() = default;

void QQuickPathViewAttached::setIsCurrentItem(bool current) {
    if (m_isCurrent == current)
        return;
    m_isCurrent = current;
    emit currentItemChanged();
}

void QQuickPathViewAttached::setOnPath(bool onPath) {
    if (m_onPath == onPath)
        return;
    m_onPath = onPath;
    emit pathChanged();
}

void QQuickPathViewAttached::setValue(const QString &name, qreal value) {
    const auto it = m_values.constFind(name);
    if (it != m_values.cend() && it.value().toReal() == value)
        return;
    const bool declared = it != m_values.cend();
    m_values.insert(name, value);
    // QML reads the value as a property of this object that the engine knows: declared as QML declares properties.
    QtQmlPrivate::EngineData *data = QtQmlPrivate::EngineData::of(m_view ? qmlEngine(m_view.data()) : nullptr);
    if (!data)
        return;
    if (!declared) {
        QtQmlPrivate::DeclaredProperty property;
        property.name = name;
        property.type = QStringLiteral("real");
        property.value = QtJSPrivate::Value::number(value);
        data->declareProperty(this, property);
        data->mirror(this, name, property.value);
    } else {
        data->setDeclared(this, name, QtJSPrivate::Value::number(value), true);
    }
}

// ---- PathView ----

QQuickPathView::QQuickPathView(QQuickItem *parent) : QQuickItem(parent) {
    setFlag(ItemIsFocusScope);
    setAcceptedMouseButtons(Qt::LeftButton);
    setFiltersChildMouseEvents(true);
    m_timer.setInterval(16);
    connect(&m_timer, &QTimer::timeout, this, &QQuickPathView::animationTick);
    m_clock.start();
}

QQuickPathView::~QQuickPathView() {
    m_timer.stop();
    for (const QMetaObject::Connection &c : std::as_const(m_modelConnections))
        disconnect(c);
    for (const QMetaObject::Connection &c : std::as_const(m_wrapperConnections))
        disconnect(c);
    const QList<int> keys = m_items.keys();
    for (int k : keys) {
        const Delegate entry = m_items.take(k);
        if (!entry.item)
            continue;
        disconnect(entry.item, nullptr, this, nullptr);
        if (entry.owned) {
            QtQmlPrivate::endObjects(entry.item.data());
            delete entry.item.data();
        } else
            entry.item->setParentItem(nullptr);
    }
    for (const QPointer<QQuickItem> &item : std::as_const(m_disposed))
        delete item.data();
    delete m_highlightItem.data();
}

QQuickPathViewAttached *QQuickPathView::qmlAttachedProperties(QObject *object) {
    return new QQuickPathViewAttached(object);
}

QQuickPathViewAttached *QQuickPathView::attachedFor(QQuickItem *item) const {
    return qobject_cast<QQuickPathViewAttached *>(qmlAttachedPropertiesObject<QQuickPathView>(item, true));
}

// The model

void QQuickPathView::setModel(const QVariant &model) {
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
        m_wrapperConnections << connect(m_objectModel, &QQmlObjectModel::childrenChanged, this,
                                        [this] { modelReset(); });
    if (m_delegateModel)
        m_wrapperConnections << connect(m_delegateModel, &QQmlDelegateModel::modelChanged, this, [this] {
            connectItemModel();
            modelReset();
        }) << connect(m_delegateModel, &QQmlDelegateModel::delegateChanged, this, [this] { modelReset(); });
    connectItemModel();
    emit modelChanged();
    if (isComponentComplete())
        modelReset();
}

void QQuickPathView::connectItemModel() {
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
    QAbstractItemModel *im = m_adaptor.itemModel();
    if (!im)
        return;
    m_modelConnections << connect(im, &QAbstractItemModel::rowsInserted, this,
                                  [this](const QModelIndex &parent, int first, int last) {
                                      if (m_adaptor.isRoot(parent))
                                          rowsInserted(first, last);
                                  })
                       << connect(im, &QAbstractItemModel::rowsRemoved, this,
                                  [this](const QModelIndex &parent, int first, int last) {
                                      if (m_adaptor.isRoot(parent))
                                          rowsRemoved(first, last);
                                  })
                       << connect(im, &QAbstractItemModel::rowsMoved, this, [this] { modelReset(); })
                       << connect(im, &QAbstractItemModel::modelReset, this, [this] { modelReset(); })
                       << connect(im, &QAbstractItemModel::layoutChanged, this, [this] { modelReset(); })
                       << connect(im, &QAbstractItemModel::dataChanged, this,
                                  [this](const QModelIndex &topLeft, const QModelIndex &bottomRight) {
                                      if (m_adaptor.isRoot(topLeft.parent()))
                                          dataChanged(topLeft.row(), bottomRight.row());
                                  });
}

QQmlComponent *QQuickPathView::effectiveDelegate() const {
    return m_delegateModel ? m_delegateModel->delegate() : m_delegate.data();
}

int QQuickPathView::modelCount() const { return m_objectModel ? m_objectModel->count() : m_adaptor.count(); }

void QQuickPathView::modelReset() {
    if (!isComponentComplete())
        return;
    stopAnimation();
    releaseAll();
    const int oldCount = m_count;
    const int oldIndex = m_currentIndex;
    m_count = modelCount();
    if (m_count == 0)
        m_currentIndex = -1;
    else if (m_currentIndex < 0 || m_currentIndex >= m_count)
        m_currentIndex = m_currentIndexSet ? std::clamp(m_currentIndex, 0, m_count - 1) : 0;
    if (m_count != oldCount)
        emit countChanged();
    if (m_rangeMode != NoHighlightRange && m_currentIndex >= 0)
        setOffsetInternal(offsetForIndex(m_currentIndex));
    else
        setOffsetInternal(m_offset);
    if (oldIndex != m_currentIndex)
        emit currentIndexChanged();
    layout();
    updateCurrent(-2);
}

void QQuickPathView::rowsInserted(int first, int last) {
    const int n = last - first + 1;
    if (n <= 0 || !isComponentComplete())
        return;
    releaseAll();
    const int oldIndex = m_currentIndex;
    m_count = modelCount();
    if (m_currentIndex >= first)
        m_currentIndex += n;
    else if (m_currentIndex < 0)
        m_currentIndex = 0;
    emit countChanged();
    if (m_rangeMode != NoHighlightRange)
        setOffsetInternal(offsetForIndex(m_currentIndex));
    if (oldIndex != m_currentIndex)
        emit currentIndexChanged();
    layout();
    updateCurrent(-2);
}

void QQuickPathView::rowsRemoved(int first, int last) {
    const int n = last - first + 1;
    if (n <= 0 || !isComponentComplete())
        return;
    releaseAll();
    const int oldIndex = m_currentIndex;
    m_count = modelCount();
    if (m_count == 0)
        m_currentIndex = -1;
    else if (m_currentIndex > last)
        m_currentIndex -= n;
    else if (m_currentIndex >= first)
        m_currentIndex = std::min(first, m_count - 1);
    emit countChanged();
    if (m_rangeMode != NoHighlightRange && m_currentIndex >= 0)
        setOffsetInternal(offsetForIndex(m_currentIndex));
    else
        setOffsetInternal(m_offset);
    if (oldIndex != m_currentIndex)
        emit currentIndexChanged();
    layout();
    updateCurrent(-2);
}

void QQuickPathView::dataChanged(int first, int last) {
    if (m_objectModel)
        return;
    for (auto it = m_items.cbegin(); it != m_items.cend(); ++it) {
        if (it.key() < first || it.key() > last || !it.value().item)
            continue;
        QQuickItem *item = it.value().item;
        const QVariantMap props = m_adaptor.entry(it.key());
        if (QQmlContext *context = qmlContext(item); context && context->parentContext())
            for (auto p = props.cbegin(); p != props.cend(); ++p)
                context->parentContext()->setContextProperty(p.key(), p.value());
        QtQuickPrivate::setRequiredProperties(effectiveDelegate(), item, props);
    }
}

void QQuickPathView::setDelegate(QQmlComponent *delegate) {
    if (m_delegate == delegate)
        return;
    m_delegate = delegate;
    emit delegateChanged();
    if (isComponentComplete()) {
        releaseAll();
        layout();
        updateCurrent(-2);
    }
}

// The delegates

QQuickPathView::Delegate *QQuickPathView::delegateFor(int index, bool create) {
    auto it = m_items.find(index);
    if (it != m_items.end()) {
        if (it->item)
            return &it.value();
        m_items.erase(it);
    }
    if (!create || index < 0 || index >= m_count)
        return nullptr;
    QQuickItem *item = nullptr;
    bool owned = true;
    if (m_objectModel) {
        item = qobject_cast<QQuickItem *>(m_objectModel->get(index));
        if (!item)
            return nullptr;
        owned = false;
        if (QQuickPathViewAttached *attached = attachedFor(item)) {
            attached->setView(this);
            attached->setIsCurrentItem(index == m_currentIndex);
        }
        item->setParentItem(this);
        item->setZ(1);
    } else {
        QQmlComponent *delegate = effectiveDelegate();
        if (!delegate)
            return nullptr;
        QQmlContext *outer = delegate->creationContext() ? delegate->creationContext() : qmlContext(this);
        if (!outer)
            return nullptr;
        auto *context = new QQmlContext(outer);
        const QVariantMap props = m_adaptor.entry(index);
        for (auto p = props.cbegin(); p != props.cend(); ++p)
            context->setContextProperty(p.key(), p.value());
        QObject *object = delegate->beginCreate(context);
        item = qobject_cast<QQuickItem *>(object);
        if (!item) {
            if (object)
                qWarning() << "PathView: the delegate must make an Item";
            else
                qWarning().noquote() << delegate->errorString();
            delete object;
            delete context;
            return nullptr;
        }
        context->setParent(item);
        QtQuickPrivate::setRequiredProperties(delegate, item, props);
        if (QQuickPathViewAttached *attached = attachedFor(item)) {
            attached->setView(this);
            attached->setIsCurrentItem(index == m_currentIndex);
            // The attributes are there before the delegate's bindings read them.
            for (const QString &name : std::as_const(m_attributeNames))
                attached->setValue(name, attributeValue(name, fractionToPercent(itemFraction(index))));
        }
        // Above the highlight, which is at z 0.
        item->setZ(1);
        item->setParentItem(this);
        delegate->completeCreate();
    }
    connect(item, &QQuickItem::widthChanged, this, &QQuickPathView::requestLayout);
    connect(item, &QQuickItem::heightChanged, this, &QQuickPathView::requestLayout);
    Delegate entry;
    entry.item = item;
    entry.owned = owned;
    return &m_items.insert(index, entry).value();
}

void QQuickPathView::releaseItem(int index) {
    if (!m_items.contains(index))
        return;
    // Taken out, not referred to: the entry is used after it leaves the map.
    const Delegate entry = m_items.take(index);
    QQuickItem *item = entry.item;
    if (!item)
        return;
    disconnect(item, nullptr, this, nullptr);
    if (!entry.owned) {
        // An ObjectModel's item goes back to the model, out of the scene.
        item->setParentItem(nullptr);
        return;
    }
    // Deleted later: the item may be the one whose event or signal made the view release it.
    QtQmlPrivate::endObjects(item);
    item->setVisible(false);
    item->setParentItem(nullptr);
    m_disposed.append(item);
    if (m_disposed.size() == 1)
        QTimer::singleShot(0, this, &QQuickPathView::flushDisposed);
}

void QQuickPathView::releaseAll() {
    const QList<int> keys = m_items.keys();
    for (int k : keys)
        releaseItem(k);
}

void QQuickPathView::flushDisposed() {
    const QList<QPointer<QQuickItem>> items = std::exchange(m_disposed, {});
    for (const QPointer<QQuickItem> &item : items)
        if (item)
            item->deleteLater();
}

void QQuickPathView::createHighlight() {
    if (m_highlightItem) {
        m_highlightItem->deleteLater();
        m_highlightItem = nullptr;
    }
    if (m_highlight && isComponentComplete()) {
        QQmlContext *outer = m_highlight->creationContext() ? m_highlight->creationContext() : qmlContext(this);
        if (outer) {
            auto *context = new QQmlContext(outer, this);
            QObject *object = m_highlight->beginCreate(context);
            auto *item = qobject_cast<QQuickItem *>(object);
            if (item) {
                context->setParent(item);
                if (QQuickPathViewAttached *attached = attachedFor(item))
                    attached->setView(this);
                item->setParentItem(this);
                m_highlight->completeCreate();
                m_highlightItem = item;
            } else {
                delete object;
                delete context;
            }
        }
    }
    emit highlightItemChanged();
}

// The path

void QQuickPathView::setPath(QQuickPath *path) {
    if (m_path == path)
        return;
    if (m_path)
        disconnect(m_path, nullptr, this, nullptr);
    m_path = path;
    if (path)
        connect(path, &QQuickPath::changed, this, [this] {
            updatePathData();
            layout();
        });
    updatePathData();
    emit pathChanged();
    layout();
}

void QQuickPathView::updatePathData() {
    m_attributeNames.clear();
    m_attributes.clear();
    m_percents.clear();
    m_samples.clear();
    m_pathLength = 0;
    m_pathClosed = false;
    if (!m_path)
        return;
    const QPainterPath path = m_path->path();
    m_pathLength = path.length();
    m_pathClosed = m_path->isClosed();
    const QList<qreal> ends = m_path->elementPercents();
    const QList<QQuickPathElement *> &elements = m_path->elements();
    QList<QPointF> percents;
    for (qsizetype i = 0; i < elements.size() && i < ends.size(); ++i) {
        const qreal at = ends.at(i);
        if (auto *attribute = qobject_cast<QQuickPathAttribute *>(elements.at(i))) {
            const QString name = attribute->name();
            if (name.isEmpty())
                continue;
            if (!m_attributeNames.contains(name))
                m_attributeNames.append(name);
            QList<QPointF> &points = m_attributes[name];
            // A later attribute at the same place replaces the earlier one.
            if (!points.isEmpty() && qFuzzyCompare(points.constLast().x() + 1, at + 1))
                points.last().setY(attribute->value());
            else
                points.append(QPointF(at, attribute->value()));
        } else if (auto *percent = qobject_cast<QQuickPathPercent *>(elements.at(i))) {
            percents.append(QPointF(std::clamp<qreal>(percent->value(), 0, 1), at));
        }
    }
    for (QList<QPointF> &points : m_attributes) {
        // Not given at the start, an attribute starts with its first value; not given at the end, it ends with the
        // value it has at the start.
        if (points.constFirst().x() > 0)
            points.prepend(QPointF(0, points.constFirst().y()));
        if (points.constLast().x() < 1)
            points.append(QPointF(1, points.constFirst().y()));
    }
    m_percents.append(QPointF(0, 0));
    for (const QPointF &p : std::as_const(percents))
        if (p.x() >= m_percents.constLast().x() && p.y() >= m_percents.constLast().y())
            m_percents.append(p);
    m_percents.append(QPointF(1, 1));
    // Samples of the path every two pixels or so, for finding the place of the mouse on it.
    const int n = std::clamp(static_cast<int>(m_pathLength / 2), 32, 2000);
    m_samples.reserve(n + 1);
    for (int i = 0; i <= n; ++i) {
        const qreal t = qreal(i) / n;
        m_samples.append({path.pointAtPercent(t), t});
    }
}

int QQuickPathView::effectivePathItemCount() const {
    if (m_pathItemCount < 0 || m_pathItemCount > m_count)
        return m_count;
    return m_pathItemCount;
}

qreal QQuickPathView::highlightShift() const {
    return m_rangeMode == NoHighlightRange ? 0 : m_highlightBegin * effectivePathItemCount();
}

qreal QQuickPathView::itemFraction(int index) const {
    const int places = effectivePathItemCount();
    if (m_count <= 0 || places <= 0)
        return 2;
    qreal r = std::fmod(index + m_offset + highlightShift(), qreal(m_count));
    if (r < 0)
        r += m_count;
    if (r >= m_count - 1e-9)
        r = 0;
    return r / places;
}

qreal QQuickPathView::fractionToPercent(qreal fraction) const { return interpolate(m_percents, fraction); }

qreal QQuickPathView::percentToFraction(qreal percent) const {
    QList<QPointF> inverse;
    inverse.reserve(m_percents.size());
    for (const QPointF &p : m_percents)
        inverse.append(QPointF(p.y(), p.x()));
    return interpolate(inverse, percent);
}

qreal QQuickPathView::attributeValue(const QString &name, qreal percent) const {
    return interpolate(m_attributes.value(name), percent);
}

qreal QQuickPathView::nearestPercent(const QPointF &point, qreal *distance) const {
    qreal best = 0;
    qreal bestDistance = std::numeric_limits<qreal>::max();
    for (qsizetype i = 1; i < m_samples.size(); ++i) {
        const QPointF a = m_samples.at(i - 1).point;
        const QPointF b = m_samples.at(i).point;
        const QPointF ab = b - a;
        const qreal length2 = ab.x() * ab.x() + ab.y() * ab.y();
        qreal t = 0;
        if (length2 > 0)
            t = std::clamp(((point.x() - a.x()) * ab.x() + (point.y() - a.y()) * ab.y()) / length2, qreal(0), qreal(1));
        const QPointF nearest = a + ab * t;
        const qreal gap = std::hypot(point.x() - nearest.x(), point.y() - nearest.y());
        if (gap < bestDistance) {
            bestDistance = gap;
            best = m_samples.at(i - 1).percent + (m_samples.at(i).percent - m_samples.at(i - 1).percent) * t;
        }
    }
    if (distance)
        *distance = bestDistance;
    return best;
}

// Layout

void QQuickPathView::requestLayout() { layout(); }

void QQuickPathView::layout() {
    if (!isComponentComplete())
        return;
    if (m_inLayout) {
        m_layoutPending = true;
        return;
    }
    m_inLayout = true;
    int rounds = 0;
    do {
        m_layoutPending = false;
        const bool canShow = m_path && m_count > 0 && (effectiveDelegate() || m_objectModel);
        const int places = effectivePathItemCount();
        const QPainterPath path = m_path ? m_path->path() : QPainterPath();
        QList<int> wanted;
        if (canShow) {
            for (int i = 0; i < m_count; ++i) {
                const qreal fraction = itemFraction(i);
                const bool onPath = fraction < 1 - 1e-9;
                // The next cacheItemCount entries past the end of the path are kept, off it.
                const bool cached = !onPath && fraction * places - places < m_cacheItemCount;
                if (!onPath && !cached)
                    continue;
                wanted.append(i);
                Delegate *entry = delegateFor(i, true);
                if (!entry || !entry->item)
                    continue;
                QQuickItem *item = entry->item;
                QQuickPathViewAttached *attached = attachedFor(item);
                if (!onPath) {
                    item->setVisible(false);
                    if (attached)
                        attached->setOnPath(false);
                    continue;
                }
                const qreal percent = fractionToPercent(fraction);
                const QPointF point = path.pointAtPercent(std::clamp<qreal>(percent, 0, 1));
                if (attached) {
                    for (const QString &name : std::as_const(m_attributeNames))
                        attached->setValue(name, attributeValue(name, percent));
                    attached->setOnPath(true);
                }
                item->setPosition(point - QPointF(item->width() / 2, item->height() / 2));
                item->setVisible(true);
            }
        }
        const QList<int> keys = m_items.keys();
        for (int k : keys)
            if (!wanted.contains(k))
                releaseItem(k);
        if (m_highlightItem) {
            Delegate *current = m_currentIndex >= 0 ? delegateFor(m_currentIndex, false) : nullptr;
            const bool shown = current && current->item && current->item->isVisible();
            m_highlightItem->setVisible(shown);
            if (shown) {
                QPointF centre =
                    current->item->position() + QPointF(current->item->width() / 2, current->item->height() / 2);
                if (m_rangeMode == StrictlyEnforceRange)
                    centre = path.pointAtPercent(std::clamp<qreal>(fractionToPercent(m_highlightBegin), 0, 1));
                m_highlightItem->setPosition(centre -
                                             QPointF(m_highlightItem->width() / 2, m_highlightItem->height() / 2));
            }
        }
    } while (m_layoutPending && ++rounds < 4);
    m_inLayout = false;
    QQuickItem *current =
        m_currentIndex >= 0 && m_items.contains(m_currentIndex) ? m_items.value(m_currentIndex).item.data() : nullptr;
    if (current != m_currentItem) {
        m_currentItem = current;
        emit currentItemChanged();
    }
}

void QQuickPathView::updateCurrent(int oldIndex) {
    for (auto it = m_items.cbegin(); it != m_items.cend(); ++it)
        if (it.value().item)
            if (QQuickPathViewAttached *attached = attachedFor(it.value().item))
                attached->setIsCurrentItem(it.key() == m_currentIndex);
    if (oldIndex != -2 && oldIndex != m_currentIndex)
        emit currentIndexChanged();
    layout();
}

QQuickItem *QQuickPathView::currentItem() const { return m_currentItem; }

qreal QQuickPathView::wrapOffset(qreal offset) const {
    if (m_count <= 0)
        return 0;
    qreal r = std::fmod(offset, qreal(m_count));
    if (r < 0)
        r += m_count;
    if (r >= m_count - 1e-9)
        r = 0;
    return r;
}

qreal QQuickPathView::offsetForIndex(int index) const { return wrapOffset(qreal(m_count - index)); }

void QQuickPathView::setOffsetInternal(qreal offset) {
    const qreal wrapped = wrapOffset(offset);
    if (wrapped != m_offset) {
        m_offset = wrapped;
        emit offsetChanged();
    }
    // Strictly in range, the current item is the one at the highlight, unless the view is on its way to a new one.
    if (m_rangeMode == StrictlyEnforceRange && m_motion != Motion::Highlight && m_count > 0) {
        const int index = static_cast<int>(((m_count - std::lround(m_offset)) % m_count + m_count) % m_count);
        if (index != m_currentIndex) {
            const int old = m_currentIndex;
            m_currentIndex = index;
            updateCurrent(old);
            return;
        }
    }
    layout();
}

void QQuickPathView::setOffset(qreal offset) {
    if (m_motion != Motion::None && !m_pressed)
        stopAnimation();
    setOffsetInternal(offset);
}

bool QQuickPathView::snaps() const { return m_snapMode != NoSnap || m_rangeMode == StrictlyEnforceRange; }

void QQuickPathView::animateOffsetTo(qreal target, int duration, Motion motion) {
    stopAnimation();
    if (duration <= 0 || std::abs(target - m_offset) < 1e-9) {
        m_motion = motion;
        setOffsetInternal(target);
        m_motion = Motion::None;
        if (motion == Motion::Flick || motion == Motion::Snap) {
            setFlicking(false);
            setMoving(false);
        }
        return;
    }
    m_animationFrom = m_offset;
    m_animationTo = target;
    m_animationDuration = duration;
    m_motion = motion;
    m_animationClock.start();
    m_timer.start();
}

void QQuickPathView::stopAnimation() {
    m_timer.stop();
    m_motion = Motion::None;
}

void QQuickPathView::animationTick() {
    const qreal t = std::min<qreal>(1, qreal(m_animationClock.elapsed()) / m_animationDuration);
    const QEasingCurve curve(m_motion == Motion::Flick ? QEasingCurve::OutQuad : QEasingCurve::InOutQuad);
    setOffsetInternal(m_animationFrom + (m_animationTo - m_animationFrom) * curve.valueForProgress(t));
    if (t >= 1)
        finishMotion();
}

void QQuickPathView::finishMotion() {
    const Motion motion = m_motion;
    m_timer.stop();
    m_motion = Motion::None;
    // Where the motion ends, the current index follows the offset again.
    setOffsetInternal(m_animationTo);
    if (motion == Motion::Flick)
        setFlicking(false);
    if (motion == Motion::Flick || motion == Motion::Snap)
        setMoving(false);
}

void QQuickPathView::setMoving(bool moving) {
    if (m_moving == moving)
        return;
    m_moving = moving;
    emit movingChanged();
    if (moving)
        emit movementStarted();
    else
        emit movementEnded();
}

void QQuickPathView::setFlicking(bool flicking) {
    if (m_flicking == flicking)
        return;
    m_flicking = flicking;
    emit flickingChanged();
    if (flicking)
        emit flickStarted();
    else
        emit flickEnded();
}

void QQuickPathView::setDragging(bool dragging) {
    if (m_dragging == dragging)
        return;
    m_dragging = dragging;
    emit draggingChanged();
    if (dragging)
        emit dragStarted();
    else
        emit dragEnded();
}

// The current index

void QQuickPathView::setCurrentIndex(int index) {
    m_currentIndexSet = true;
    if (!isComponentComplete() || m_count == 0) {
        if (m_currentIndex != index) {
            m_currentIndex = index;
            emit currentIndexChanged();
        }
        return;
    }
    if (index < 0 || index >= m_count || index == m_currentIndex)
        return;
    const int old = m_currentIndex;
    m_currentIndex = index;
    if (m_rangeMode != NoHighlightRange) {
        // The way round the path that movementDirection asks for.
        qreal delta = wrapOffset(offsetForIndex(index) - m_offset);
        const bool backwards =
            m_movementDirection == Shortest ? delta > m_count / 2.0 : m_movementDirection == Positive && delta > 0;
        if (backwards)
            delta -= m_count;
        m_motion = Motion::Highlight;
        updateCurrent(old);
        animateOffsetTo(m_offset + delta, m_highlightMoveDuration, Motion::Highlight);
        return;
    }
    updateCurrent(old);
}

void QQuickPathView::incrementCurrentIndex() {
    if (m_count <= 0)
        return;
    const qreal from = m_motion == Motion::Highlight ? m_animationTo : std::round(m_offset);
    const int old = m_currentIndex;
    m_currentIndex = (std::max(0, m_currentIndex) + 1) % m_count;
    m_currentIndexSet = true;
    if (m_rangeMode != NoHighlightRange) {
        m_motion = Motion::Highlight;
        updateCurrent(old);
        animateOffsetTo(from - 1, m_highlightMoveDuration, Motion::Highlight);
        return;
    }
    updateCurrent(old);
}

void QQuickPathView::decrementCurrentIndex() {
    if (m_count <= 0)
        return;
    const qreal from = m_motion == Motion::Highlight ? m_animationTo : std::round(m_offset);
    const int old = m_currentIndex;
    m_currentIndex = (std::max(0, m_currentIndex) + m_count - 1) % m_count;
    m_currentIndexSet = true;
    if (m_rangeMode != NoHighlightRange) {
        m_motion = Motion::Highlight;
        updateCurrent(old);
        animateOffsetTo(from + 1, m_highlightMoveDuration, Motion::Highlight);
        return;
    }
    updateCurrent(old);
}

void QQuickPathView::positionViewAtIndex(int index, int mode) {
    if (index < 0 || index >= m_count)
        return;
    stopAnimation();
    const int places = effectivePathItemCount();
    if (places <= 0)
        return;
    qreal at = 0; // where the item goes, in places from the start of the path
    switch (mode) {
    case Beginning:
        at = 0;
        break;
    case Center:
        at = places / 2.0;
        break;
    case End:
        at = m_pathClosed ? 0 : places - 1;
        break;
    case Visible:
    case Contain: {
        if (itemFraction(index) < 1)
            return;
        // Off the path: to whichever end is nearer.
        const qreal r = itemFraction(index) * places;
        at = r - places < m_count - r ? places - 1 : 0;
        break;
    }
    case SnapPosition:
        at = m_highlightBegin * places;
        break;
    default:
        return;
    }
    setOffsetInternal(at - index - highlightShift());
}

// Properties

void QQuickPathView::setHighlight(QQmlComponent *highlight) {
    if (m_highlight == highlight)
        return;
    m_highlight = highlight;
    emit highlightChanged();
    if (isComponentComplete()) {
        createHighlight();
        layout();
    }
}

void QQuickPathView::setPreferredHighlightBegin(qreal begin) {
    if (qFuzzyCompare(m_highlightBegin + 1, begin + 1))
        return;
    m_highlightBegin = begin;
    emit preferredHighlightBeginChanged();
    layout();
}

void QQuickPathView::setPreferredHighlightEnd(qreal end) {
    if (qFuzzyCompare(m_highlightEnd + 1, end + 1))
        return;
    m_highlightEnd = end;
    emit preferredHighlightEndChanged();
}

void QQuickPathView::setHighlightRangeMode(HighlightRangeMode mode) {
    if (m_rangeMode == mode)
        return;
    m_rangeMode = mode;
    emit highlightRangeModeChanged();
    if (isComponentComplete() && mode != NoHighlightRange && m_currentIndex >= 0)
        setOffsetInternal(offsetForIndex(m_currentIndex));
    else
        layout();
}

void QQuickPathView::setHighlightMoveDuration(int duration) {
    if (m_highlightMoveDuration == duration)
        return;
    m_highlightMoveDuration = duration;
    emit highlightMoveDurationChanged();
}

void QQuickPathView::setDragMargin(qreal margin) {
    if (qFuzzyCompare(m_dragMargin + 1, margin + 1))
        return;
    m_dragMargin = margin;
    emit dragMarginChanged();
}

void QQuickPathView::setMaximumFlickVelocity(qreal velocity) {
    if (qFuzzyCompare(m_maximumFlickVelocity + 1, velocity + 1))
        return;
    m_maximumFlickVelocity = velocity;
    emit maximumFlickVelocityChanged();
}

void QQuickPathView::setFlickDeceleration(qreal deceleration) {
    if (qFuzzyCompare(m_flickDeceleration + 1, deceleration + 1))
        return;
    m_flickDeceleration = deceleration;
    emit flickDecelerationChanged();
}

void QQuickPathView::setInteractive(bool interactive) {
    if (m_interactive == interactive)
        return;
    m_interactive = interactive;
    if (!interactive && m_pressed)
        endDrag();
    emit interactiveChanged();
}

void QQuickPathView::setPathItemCount(int count) {
    if (m_pathItemCount == count)
        return;
    m_pathItemCount = count;
    emit pathItemCountChanged();
    layout();
}

void QQuickPathView::resetPathItemCount() { setPathItemCount(-1); }

void QQuickPathView::setSnapMode(SnapMode mode) {
    if (m_snapMode == mode)
        return;
    m_snapMode = mode;
    emit snapModeChanged();
}

void QQuickPathView::setMovementDirection(MovementDirection direction) {
    if (m_movementDirection == direction)
        return;
    m_movementDirection = direction;
    emit movementDirectionChanged();
}

void QQuickPathView::setCacheItemCount(int count) {
    if (m_cacheItemCount == count)
        return;
    m_cacheItemCount = std::max(0, count);
    emit cacheItemCountChanged();
    layout();
}

void QQuickPathView::componentComplete() {
    QQuickItem::componentComplete();
    connectItemModel();
    updatePathData();
    m_count = modelCount();
    if (m_count > 0) {
        const bool fromIndex = m_currentIndexSet || m_offset == 0;
        if (m_currentIndex < 0 || m_currentIndex >= m_count)
            m_currentIndex = m_currentIndexSet ? std::clamp(m_currentIndex, 0, m_count - 1) : 0;
        if (m_rangeMode != NoHighlightRange && fromIndex)
            m_offset = offsetForIndex(m_currentIndex);
        else
            setOffsetInternal(m_offset);
    } else {
        m_currentIndex = -1;
    }
    if (m_count > 0)
        emit countChanged();
    createHighlight();
    layout();
    updateCurrent(-2);
    emit currentIndexChanged();
}

// Views of the items

QQuickItem *QQuickPathView::itemAtIndex(int index) const {
    const auto it = m_items.constFind(index);
    return it == m_items.cend() ? nullptr : it.value().item.data();
}

QQuickItem *QQuickPathView::itemAt(qreal x, qreal y) const {
    QQuickItem *found = nullptr;
    for (auto it = m_items.cbegin(); it != m_items.cend(); ++it) {
        QQuickItem *item = it.value().item;
        if (!item || !item->isVisible())
            continue;
        if (item->contains(item->mapFromItem(this, QPointF(x, y))) && (!found || item->z() >= found->z()))
            found = item;
    }
    return found;
}

int QQuickPathView::indexAt(qreal x, qreal y) const {
    QQuickItem *item = itemAt(x, y);
    if (!item)
        return -1;
    for (auto it = m_items.cbegin(); it != m_items.cend(); ++it)
        if (it.value().item == item)
            return it.key();
    return -1;
}

// Dragging

qint64 QQuickPathView::eventTime(const QInputEvent *event) const {
    const quint64 timestamp = event->timestamp();
    return timestamp != 0 ? static_cast<qint64>(timestamp) : m_clock.elapsed();
}

bool QQuickPathView::acceptsPressAt(const QPointF &pos) const {
    if (!m_interactive || !m_path || m_count == 0)
        return false;
    if (itemAt(pos.x(), pos.y()))
        return true;
    qreal distance = 0;
    nearestPercent(pos, &distance);
    return m_dragMargin > 0 && distance <= m_dragMargin;
}

void QQuickPathView::handlePress(const QMouseEvent *event) {
    const bool wasMoving = m_motion == Motion::Flick || m_motion == Motion::Snap;
    if (m_motion != Motion::None)
        stopAnimation();
    if (wasMoving) {
        setFlicking(false);
        setMoving(false);
    }
    m_pressed = true;
    m_pressPos = event->position();
    m_pressFraction = percentToFraction(nearestPercent(m_pressPos, nullptr));
    m_pressOffset = m_offset;
    m_dragOffset = m_offset;
    m_offsetSamples = {{m_offset, eventTime(event)}};
}

bool QQuickPathView::handleMove(const QMouseEvent *event) {
    if (!m_pressed || !m_interactive)
        return m_dragging;
    const QPointF pos = event->position();
    const int places = effectivePathItemCount();
    if (!m_dragging) {
        const int threshold = QGuiApplication::styleHints() ? QGuiApplication::styleHints()->startDragDistance() : 10;
        if (QLineF(pos, m_pressPos).length() < threshold)
            return false;
        // The drag starts here: the items follow from where the finger is now.
        m_pressFraction = percentToFraction(nearestPercent(pos, nullptr));
        setDragging(true);
        setMoving(true);
        setKeepMouseGrab(true);
    }
    const qreal fraction = percentToFraction(nearestPercent(pos, nullptr));
    qreal delta = fraction - m_pressFraction;
    if (m_pathClosed) {
        if (delta > 0.5)
            delta -= 1;
        else if (delta < -0.5)
            delta += 1;
    }
    m_pressFraction = fraction;
    m_dragOffset += delta * places;
    setOffsetInternal(m_dragOffset);
    const qint64 now = eventTime(event);
    m_offsetSamples.append({m_dragOffset, now});
    while (m_offsetSamples.size() > 2 && now - m_offsetSamples.constFirst().time > 2 * kVelocityWindowMs)
        m_offsetSamples.removeFirst();
    return true;
}

void QQuickPathView::handleRelease(const QMouseEvent *event) {
    if (m_dragging)
        handleMove(event);
    m_pressed = false;
    setKeepMouseGrab(false);
    if (!m_dragging)
        return;
    setDragging(false);
    const int places = effectivePathItemCount();
    const qint64 now = eventTime(event);
    // The speed of the last tenth of a second, in places per second and in pixels per second.
    qreal velocity = 0;
    if (m_offsetSamples.size() >= 2 && now - m_offsetSamples.constLast().time <= kVelocityWindowMs) {
        const OffsetSample last = m_offsetSamples.constLast();
        OffsetSample first = last;
        for (const OffsetSample &s : std::as_const(m_offsetSamples))
            if (last.time - s.time <= kVelocityWindowMs) {
                first = s;
                break;
            }
        if (last.time > first.time)
            velocity = (last.offset - first.offset) * 1000.0 / qreal(last.time - first.time);
    }
    const qreal pixelsPerPlace = places > 0 ? m_pathLength / places : 0;
    qreal pixelVelocity = std::clamp(velocity * pixelsPerPlace, -m_maximumFlickVelocity, m_maximumFlickVelocity);
    if (std::abs(pixelVelocity) >= kMinimumFlickVelocity && pixelsPerPlace > 0) {
        const qreal deceleration = std::max<qreal>(1, m_flickDeceleration * kDecelerationScale);
        const qreal distance = pixelVelocity * pixelVelocity / (2 * deceleration) / pixelsPerPlace;
        qreal target = m_dragOffset + (pixelVelocity > 0 ? distance : -distance);
        if (snaps()) {
            target = std::round(target);
            if (m_snapMode == SnapOneItem) {
                const qreal start = std::round(m_pressOffset);
                target = std::clamp(target, start - 1, start + 1);
                if (target == start && std::abs(m_dragOffset - start) > 1e-6)
                    target = start + (pixelVelocity > 0 ? 1 : -1);
            }
        }
        const qreal travelled = std::abs(target - m_dragOffset) * pixelsPerPlace;
        const int duration = static_cast<int>(std::lround(2000.0 * travelled / std::abs(pixelVelocity)));
        setFlicking(true);
        animateOffsetTo(target, std::max(1, duration), Motion::Flick);
        return;
    }
    if (snaps()) {
        qreal target = std::round(m_dragOffset);
        if (m_snapMode == SnapOneItem) {
            const qreal start = std::round(m_pressOffset);
            target = std::clamp(target, start - 1, start + 1);
        }
        animateOffsetTo(target, std::max(1, m_highlightMoveDuration), Motion::Snap);
        return;
    }
    setMoving(false);
}

void QQuickPathView::endDrag() {
    m_pressed = false;
    setKeepMouseGrab(false);
    if (!m_dragging)
        return;
    setDragging(false);
    if (snaps())
        animateOffsetTo(std::round(m_dragOffset), std::max(1, m_highlightMoveDuration), Motion::Snap);
    else
        setMoving(false);
}

void QQuickPathView::mousePressEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton || !acceptsPressAt(event->position())) {
        event->ignore();
        return;
    }
    handlePress(event);
    event->accept();
}

void QQuickPathView::mouseMoveEvent(QMouseEvent *event) {
    if (!m_pressed) {
        event->ignore();
        return;
    }
    handleMove(event);
    event->accept();
}

void QQuickPathView::mouseReleaseEvent(QMouseEvent *event) {
    if (!m_pressed) {
        event->ignore();
        return;
    }
    handleRelease(event);
    event->accept();
}

void QQuickPathView::mouseUngrabEvent() { endDrag(); }

bool QQuickPathView::childMouseEventFilter(QQuickItem *item, QEvent *event) {
    Q_UNUSED(item)
    if (!m_interactive || !isVisible() || !isEnabled())
        return false;
    switch (event->type()) {
    case QEvent::MouseButtonPress: {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() != Qt::LeftButton || !acceptsPressAt(mouse->position()))
            return false;
        // A press while the items move stops them, and is not a click on what was under the finger.
        const bool wasMoving = m_motion == Motion::Flick || m_motion == Motion::Snap;
        handlePress(mouse);
        if (wasMoving) {
            grabMouse();
            return true;
        }
        return false;
    }
    case QEvent::MouseMove: {
        if (!m_pressed)
            return false;
        QQuickItem *grabber = window() ? window()->mouseGrabberItem() : nullptr;
        if (grabber && grabber != this && grabber->keepMouseGrab() && !m_dragging)
            return false;
        if (handleMove(static_cast<QMouseEvent *>(event))) {
            if (grabber != this)
                grabMouse();
            return true;
        }
        return false;
    }
    case QEvent::MouseButtonRelease:
        if (m_dragging) {
            handleRelease(static_cast<QMouseEvent *>(event));
            return true;
        }
        m_pressed = false;
        return false;
    default:
        return false;
    }
}

#include "moc_qquickpathview_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
