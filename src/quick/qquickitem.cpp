// MIT License - see LICENSE
#include "qquickitem_p.h"

#include "qqmlengine_p.h"
#include "qquickanchors_p.h"
#include "qquickitemlayer_p.h"
#include "qquickpointerhandler_p.h"
#include "qquickstate_p.h"
#include "qquickwindow_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdebug.h>
#include <QtCore/qpointer.h>
#include <QtGui/qmatrix4x4.h>
#include <QtQuick/qquickwindow.h>
#include <QtQuick/qsgnode.h>

#include <algorithm>
#include <cmath>

/*!
    \module NtQuick
    \title Nt Quick
    \brief Classes that show QML scenes: items, windows and the scene graph.
    \cmaketarget Nt::Quick

    Nt Quick draws a tree of QQuickItem objects in a QQuickWindow. Each frame the window asks every item
    for the scene graph nodes that draw it, then paints the nodes with OpenGL ES when the platform has it,
    or into the window's backing store in software. The QML types of the \c QtQuick module, such as
    \c Item, \c Rectangle, \c Text and \c MouseArea, are made of these classes.

    \sa {Nt Quick}
*/

QQuickItemKeyFilter::~QQuickItemKeyFilter() = default;

QQuickItemChangeListener::~QQuickItemChangeListener() = default;
void QQuickItemChangeListener::itemGeometryChanged(QQuickItem *, const QRectF &) {}
void QQuickItemChangeListener::itemSiblingOrderChanged(QQuickItem *) {}
void QQuickItemChangeListener::itemVisibilityChanged(QQuickItem *) {}
void QQuickItemChangeListener::itemOpacityChanged(QQuickItem *) {}
void QQuickItemChangeListener::itemDestroyed(QQuickItem *) {}
void QQuickItemChangeListener::itemParentChanged(QQuickItem *, QQuickItem *) {}
void QQuickItemChangeListener::itemChildAdded(QQuickItem *, QQuickItem *) {}
void QQuickItemChangeListener::itemChildRemoved(QQuickItem *, QQuickItem *) {}
void QQuickItemChangeListener::itemRotationChanged(QQuickItem *) {}
void QQuickItemChangeListener::itemImplicitWidthChanged(QQuickItem *) {}
void QQuickItemChangeListener::itemImplicitHeightChanged(QQuickItem *) {}
void QQuickItemChangeListener::itemEnabledChanged(QQuickItem *) {}

QQuickItemPrivate::QQuickItemPrivate(QQuickItem *item) : q(item) {}

QQuickItemPrivate::~QQuickItemPrivate() = default;

void QQuickItemPrivate::addChangeListener(QQuickItemChangeListener *listener, int types) {
    for (Listener &l : listeners) {
        if (l.listener == listener) {
            l.types |= types;
            return;
        }
    }
    listeners.append({listener, types});
}

void QQuickItemPrivate::removeChangeListener(QQuickItemChangeListener *listener, int types) {
    for (qsizetype i = 0; i < listeners.size(); ++i) {
        if (listeners[i].listener != listener)
            continue;
        listeners[i].types &= ~types;
        if (types == -1 || listeners[i].types == 0)
            listeners.removeAt(i);
        return;
    }
}

void QQuickItemPrivate::addChild(QQuickItem *child) {
    childItems.append(child);
    notifyItemChange(QQuickItem::ItemChildAddedChange, QQuickItem::ItemChangeData(child));
    notify(QQuickItemChangeListener::Children, [&](QQuickItemChangeListener *l) { l->itemChildAdded(q, child); });
    updateChildrenRect();
    dirty(false);
    emit q->childrenChanged();
}

void QQuickItemPrivate::removeChild(QQuickItem *child) {
    // An item is in the list once. Children usually go first to last or last to first (a parent being destroyed),
    // so look at the last one before searching from the front; destroying many children then stays linear.
    if (!childItems.isEmpty() && childItems.at(childItems.size() - 1) == child) {
        childItems.removeAt(childItems.size() - 1);
    } else {
        const qsizetype index = childItems.indexOf(child);
        if (index >= 0)
            childItems.removeAt(index);
    }
    notifyItemChange(QQuickItem::ItemChildRemovedChange, QQuickItem::ItemChangeData(child));
    notify(QQuickItemChangeListener::Children, [&](QQuickItemChangeListener *l) { l->itemChildRemoved(q, child); });
    if (!inDestructor) {
        updateChildrenRect();
        dirty(false);
        emit q->childrenChanged();
    }
}

void QQuickItemPrivate::notifyItemChange(QQuickItem::ItemChange change, const QQuickItem::ItemChangeData &value) {
    if (constructing)
        q->QQuickItem::itemChange(change, value);
    else
        q->itemChange(change, value);
}

void QQuickItemPrivate::refWindow(QQuickWindow *w) {
    if (window == w)
        return;
    if (window)
        derefWindow();
    window = w;
    for (QQuickItem *child : childItems)
        get(child)->refWindow(w);
    dirtyContents = true;
    if (polishScheduled)
        QQuickWindowPrivate::get(w)->itemsToPolish.append(q);
    dirty(false);
    notifyItemChange(QQuickItem::ItemSceneChange, QQuickItem::ItemChangeData(w));
    emit q->windowChanged(w);
}

void QQuickItemPrivate::derefWindow() {
    if (!window)
        return;
    for (QQuickItem *child : childItems)
        get(child)->derefWindow();
    QQuickWindow *old = window;
    QQuickWindowPrivate::get(old)->itemRemoved(q);
    releaseNodes();
    window = nullptr;
    q->releaseResources();
    QQuickWindowPrivate::get(old)->scheduleUpdate();
    if (!inDestructor) {
        notifyItemChange(QQuickItem::ItemSceneChange, QQuickItem::ItemChangeData(static_cast<QQuickWindow *>(nullptr)));
        emit q->windowChanged(nullptr);
    }
}

QPointF QQuickItemPrivate::computeTransformOrigin() const {
    if (customOrigin)
        return originPoint;
    switch (origin) {
    case QQuickItem::TopLeft:
        return {0, 0};
    case QQuickItem::Top:
        return {width / 2, 0};
    case QQuickItem::TopRight:
        return {width, 0};
    case QQuickItem::Left:
        return {0, height / 2};
    case QQuickItem::Center:
        return {width / 2, height / 2};
    case QQuickItem::Right:
        return {width, height / 2};
    case QQuickItem::BottomLeft:
        return {0, height};
    case QQuickItem::Bottom:
        return {width / 2, height};
    case QQuickItem::BottomRight:
        return {width, height};
    }
    return {};
}

QTransform QQuickItemPrivate::itemToParentTransform() const {
    QTransform t;
    t.translate(x, y);
    // QTransform's operations act on points before what is already there: the list goes in from its end, so that its
    // first transform acts first, after the item's own scale and rotation, added below.
    for (qsizetype i = transforms.size() - 1; i >= 0; --i) {
        QMatrix4x4 m;
        transforms.at(i)->applyTo(&m);
        t = m.toTransform() * t;
    }
    if (!qFuzzyCompare(scale, 1.0) || !qFuzzyIsNull(rotation)) {
        const QPointF o = computeTransformOrigin();
        t.translate(o.x(), o.y());
        t.rotate(rotation);
        t.scale(scale, scale);
        t.translate(-o.x(), -o.y());
    }
    if (!flipTransform.isIdentity())
        t = flipTransform * t;
    return t;
}

QTransform QQuickItemPrivate::itemToWindowTransform() const {
    QTransform t = itemToParentTransform();
    for (QQuickItem *p = parentItem; p; p = get(p)->parentItem)
        t = t * get(p)->itemToParentTransform();
    return t;
}

QList<QQuickItem *> QQuickItemPrivate::paintOrderChildItems() const {
    QList<QQuickItem *> items = childItems;
    std::stable_sort(items.begin(), items.end(),
                     [](const QQuickItem *a, const QQuickItem *b) { return get(a)->z < get(b)->z; });
    return items;
}

bool QQuickItemPrivate::calcEffectiveVisible() const {
    return explicitVisible && (!parentItem || get(parentItem)->effectiveVisible);
}

bool QQuickItemPrivate::calcEffectiveEnable() const {
    return explicitEnable && (!parentItem || get(parentItem)->effectiveEnable);
}

void QQuickItemPrivate::setEffectiveVisibleRecur(bool visible) {
    if (visible == effectiveVisible)
        return;
    effectiveVisible = visible;
    // Shown or hidden, the window draws again; dirty() would ask nothing for an item just hidden.
    if (window)
        QQuickWindowPrivate::get(window)->scheduleUpdate();
    if (!visible && window)
        QQuickWindowPrivate::get(window)->itemRemoved(q, false);
    for (QQuickItem *child : childItems)
        get(child)->setEffectiveVisibleRecur(visible && get(child)->explicitVisible);
    notifyItemChange(QQuickItem::ItemVisibleHasChanged, QQuickItem::ItemChangeData(visible));
    notify(QQuickItemChangeListener::Visibility, [&](QQuickItemChangeListener *l) { l->itemVisibilityChanged(q); });
    emit q->visibleChanged();
}

void QQuickItemPrivate::setEffectiveEnableRecur(bool enabled) {
    if (enabled == effectiveEnable)
        return;
    effectiveEnable = enabled;
    for (QQuickItem *child : childItems)
        get(child)->setEffectiveEnableRecur(enabled && get(child)->explicitEnable);
    notifyItemChange(QQuickItem::ItemEnabledHasChanged, QQuickItem::ItemChangeData(enabled));
    notify(QQuickItemChangeListener::Enabled, [&](QQuickItemChangeListener *l) { l->itemEnabledChanged(q); });
    emit q->enabledChanged();
}

QSGNode *QQuickItemPrivate::ensurePaintNode(QSGTransformNode *transformNode) {
    if (!flags.testFlag(QQuickItem::ItemHasContents)) {
        delete paintNode;
        paintNode = nullptr;
        return nullptr;
    }
    if (dirtyContents || !paintNode) {
        QQuickItem::UpdatePaintNodeData data;
        data.transformNode = transformNode;
        // As in Qt, the item owns the node it is given: when it returns another one, or none, it has deleted the
        // old one itself (or kept it), so it is not deleted here.
        paintNode = q->updatePaintNode(paintNode, &data);
        dirtyContents = false;
    }
    return paintNode;
}

void QQuickItemPrivate::dirty(bool contents) {
    if (contents)
        dirtyContents = true;
    // A hidden item (or one in a hidden subtree: a page not shown) asks for no frame: nothing of it is drawn, and its
    // contents are made again when it is shown, which asks for a frame itself. Without this a hidden page that keeps
    // changing, as live gauges do, has the window redraw continuously.
    if (window && effectiveVisible)
        QQuickWindowPrivate::get(window)->scheduleUpdate();
}

void QQuickItemPrivate::setGeometry(const QRectF &geometry) {
    const QRectF old(x, y, width, height);
    if (geometry == old)
        return;
    const bool resized = !qFuzzyCompare(geometry.width(), width) || !qFuzzyCompare(geometry.height(), height);
    x = geometry.x();
    y = geometry.y();
    width = geometry.width();
    height = geometry.height();
    dirty(resized && (flags & QQuickItem::ItemHasContents));
    q->geometryChange(geometry, old);
}

void QQuickItemPrivate::implicitWidthChanged() {
    notify(QQuickItemChangeListener::ImplicitWidth,
           [&](QQuickItemChangeListener *l) { l->itemImplicitWidthChanged(q); });
    emit q->implicitWidthChanged();
}

void QQuickItemPrivate::implicitHeightChanged() {
    notify(QQuickItemChangeListener::ImplicitHeight,
           [&](QQuickItemChangeListener *l) { l->itemImplicitHeightChanged(q); });
    emit q->implicitHeightChanged();
}

void QQuickItemPrivate::updateChildrenRect() {
    QRectF rect;
    bool first = true;
    for (QQuickItem *child : childItems) {
        const QQuickItemPrivate *c = get(child);
        const QRectF r(c->x, c->y, c->width, c->height);
        if (first) {
            rect = r;
            first = false;
        } else {
            rect.setLeft(std::min(rect.left(), r.left()));
            rect.setTop(std::min(rect.top(), r.top()));
            rect.setRight(std::max(rect.right(), r.right()));
            rect.setBottom(std::max(rect.bottom(), r.bottom()));
        }
    }
    if (rect != childrenRectCache) {
        childrenRectCache = rect;
        emit q->childrenRectChanged(rect);
    }
}

QQuickStateGroup *QQuickItemPrivate::stateGroup() {
    if (!states) {
        states = new QQuickStateGroup(q);
        if (!componentComplete)
            states->classBegin();
        QObject::connect(states, &QQuickStateGroup::stateChanged, q,
                         [item = q](const QString &state) { emit item->stateChanged(state); });
    }
    return states;
}

QQuickItem *QQuickItemPrivate::focusScopeOf(const QQuickItem *item) {
    QQuickItem *p = get(item)->parentItem;
    while (p && !p->isFocusScope() && get(p)->parentItem)
        p = get(p)->parentItem;
    return p;
}

QQuickItem *QQuickItemPrivate::focusItemIn(const QQuickItem *scope) {
    for (QQuickItem *child : get(scope)->childItems) {
        if (get(child)->focus)
            return child;
        if (!child->isFocusScope())
            if (QQuickItem *found = focusItemIn(child))
                return found;
    }
    return nullptr;
}

void QQuickItemPrivate::setFocusFlag(bool f) {
    if (focus == f)
        return;
    focus = f;
    emit q->focusChanged(f);
}

void QQuickItemPrivate::releaseNodes() {
    for (QSGNode *node :
         {static_cast<QSGNode *>(itemNode), static_cast<QSGNode *>(opacityNode), static_cast<QSGNode *>(clipNode)})
        if (node)
            node->removeAllChildNodes();
    delete paintNode;
    paintNode = nullptr;
    delete layerNode;
    layerNode = nullptr;
    delete clipNode;
    clipNode = nullptr;
    delete opacityNode;
    opacityNode = nullptr;
    delete itemNode;
    itemNode = nullptr;
    dirtyContents = true;
}

void QQuickItemPrivate::children_append(QQmlListProperty<QQuickItem> *prop, QQuickItem *item) {
    if (item)
        item->setParentItem(static_cast<QQuickItem *>(prop->object));
}

qsizetype QQuickItemPrivate::children_count(QQmlListProperty<QQuickItem> *prop) {
    return get(static_cast<QQuickItem *>(prop->object))->childItems.size();
}

QQuickItem *QQuickItemPrivate::children_at(QQmlListProperty<QQuickItem> *prop, qsizetype index) {
    const auto &list = get(static_cast<QQuickItem *>(prop->object))->childItems;
    return index >= 0 && index < list.size() ? list.at(index) : nullptr;
}

void QQuickItemPrivate::children_clear(QQmlListProperty<QQuickItem> *prop) {
    const auto list = get(static_cast<QQuickItem *>(prop->object))->childItems;
    for (QQuickItem *item : list)
        item->setParentItem(nullptr);
}

void QQuickItemPrivate::data_append(QQmlListProperty<QObject> *prop, QObject *object) {
    if (!object)
        return;
    auto *item = static_cast<QQuickItem *>(prop->object);
    if (auto *child = qobject_cast<QQuickItem *>(object)) {
        child->setParentItem(item);
        return;
    }
    if (auto *handler = qobject_cast<QQuickPointerHandler *>(object))
        QtQuickPrivate::attachPointerHandler(handler, item);
    QQmlListProperty<QObject> resources = item->resources();
    resources_append(&resources, object);
}

qsizetype QQuickItemPrivate::data_count(QQmlListProperty<QObject> *prop) {
    const QQuickItemPrivate *d = get(static_cast<QQuickItem *>(prop->object));
    return d->resources.size() + d->childItems.size();
}

QObject *QQuickItemPrivate::data_at(QQmlListProperty<QObject> *prop, qsizetype index) {
    const QQuickItemPrivate *d = get(static_cast<QQuickItem *>(prop->object));
    if (index < 0)
        return nullptr;
    if (index < d->resources.size())
        return d->resources.at(index);
    index -= d->resources.size();
    return index < d->childItems.size() ? d->childItems.at(index) : nullptr;
}

void QQuickItemPrivate::data_clear(QQmlListProperty<QObject> *prop) {
    QQmlListProperty<QObject> resources(prop->object, prop->data, resources_append, resources_count, resources_at,
                                        resources_clear);
    resources_clear(&resources);
    QQmlListProperty<QQuickItem> children(prop->object, prop->data, children_append, children_count, children_at,
                                          children_clear);
    children_clear(&children);
}

void QQuickItemPrivate::resources_append(QQmlListProperty<QObject> *prop, QObject *object) {
    auto *item = static_cast<QQuickItem *>(prop->object);
    QQuickItemPrivate *d = get(item);
    if (!object || d->resources.contains(object))
        return;
    d->resources.append(object);
    if (!object->parent())
        object->setParent(item);
    QObject::connect(object, &QObject::destroyed, item, [d, object]() { d->resources.removeAll(object); });
}

qsizetype QQuickItemPrivate::resources_count(QQmlListProperty<QObject> *prop) {
    return get(static_cast<QQuickItem *>(prop->object))->resources.size();
}

QObject *QQuickItemPrivate::resources_at(QQmlListProperty<QObject> *prop, qsizetype index) {
    const auto &list = get(static_cast<QQuickItem *>(prop->object))->resources;
    return index >= 0 && index < list.size() ? list.at(index) : nullptr;
}

void QQuickItemPrivate::resources_clear(QQmlListProperty<QObject> *prop) {
    get(static_cast<QQuickItem *>(prop->object))->resources.clear();
}

/*!
    \class QQuickItem
    \inmodule NtQuick
    \since Nt 6.4
    \brief The QQuickItem class is the most basic of all visual items of Nt Quick.

    Every visual QML type inherits QQuickItem. An item has a position and a size in its parent item, may be
    rotated, scaled and made transparent, and holds child items, which it draws over itself. An item shows
    in a QQuickWindow once it is a descendant of the window's contentItem().

    An item that draws something sets the ItemHasContents flag and returns scene graph nodes from
    updatePaintNode(). It calls update() when its look changes; the window then calls updatePaintNode()
    in its next frame.

    \code
    class Square : public QQuickItem {
        Q_OBJECT
    public:
        Square() { setFlag(ItemHasContents); }
    protected:
        QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override {
            auto *node = static_cast<QSGSimpleRectNode *>(old);
            if (!node)
                node = new QSGSimpleRectNode(boundingRect(), Qt::red);
            node->setRect(boundingRect());
            return node;
        }
    };
    \endcode

    Items get mouse, touch and hover events when they say they accept them, and key events when they have
    active focus.

    \differences
    The scene graph is built and painted on the GUI thread. A layer (\c{layer.enabled}) is an image painted
    with QPainter when the item is, not a texture: \c{layer.effect} works with items such as \c MultiEffect that
    take the layered item as their source, and the texture settings (\c format, \c mipmap, \c samples,
    \c textureSize, \c wrapMode, \c textureMirroring) are kept but change nothing. layer() is public, where Qt
    keeps it private. Items have no \c containmentMask, and drag and drop of items is not supported.
    \enddifferences

    \sa QQuickWindow, QQuickPaintedItem
*/

/*!
    \enum QQuickItem::Flag

    What an item is and does.

    \value ItemClipsChildrenToShape The item clips its children to its shape.
    \value ItemAcceptsInputMethod The item takes text from input methods.
    \value ItemIsFocusScope The item is a focus scope.
    \value ItemHasContents The item draws something, and has updatePaintNode() called.
    \value ItemAcceptsDrops The item takes drops; not used by Nt.
    \value ItemIsViewport The item is a viewport for its children.
    \value ItemObservesViewport The item clips what it draws to the viewport above it.
*/

/*!
    \enum QQuickItem::ItemChange

    The change that itemChange() is told of.

    \value ItemChildAddedChange A child item was added; the data holds it.
    \value ItemChildRemovedChange A child item was removed; the data holds it.
    \value ItemSceneChange The item moved to another window, or out of one; the data holds the window.
    \value ItemVisibleHasChanged The item became visible or invisible.
    \value ItemParentHasChanged The parent item changed.
    \value ItemOpacityHasChanged The opacity changed.
    \value ItemActiveFocusHasChanged The item gained or lost active focus.
    \value ItemRotationHasChanged The rotation changed.
    \value ItemAntialiasingHasChanged The antialiasing changed.
    \value ItemDevicePixelRatioHasChanged The device pixel ratio of the window changed.
    \value ItemEnabledHasChanged The item became enabled or disabled.
    \value ItemScaleHasChanged The scale changed.
    \value ItemTransformHasChanged The transform changed.
*/

/*!
    \class QQuickItem::ItemChangeData
    \inmodule NtQuick
    \brief The ItemChangeData struct holds the data of a change that itemChange() is told of.
*/

/*!
    \fn QQuickItem::ItemChangeData::ItemChangeData(QQuickItem *v)
    Constructs the data of a change of the item \a v.
*/

/*!
    \fn QQuickItem::ItemChangeData::ItemChangeData(QQuickWindow *v)
    Constructs the data of a change of the window \a v.
*/

/*!
    \fn QQuickItem::ItemChangeData::ItemChangeData(qreal v)
    Constructs the data of a change of the number \a v.
*/

/*!
    \fn QQuickItem::ItemChangeData::ItemChangeData(bool v)
    Constructs the data of a change of the flag \a v.
*/

/*!
    \variable QQuickItem::ItemChangeData::item
    The item, for ItemChildAddedChange, ItemChildRemovedChange and ItemParentHasChanged.
*/

/*!
    \variable QQuickItem::ItemChangeData::window
    The window, for ItemSceneChange.
*/

/*!
    \variable QQuickItem::ItemChangeData::realValue
    The value, for ItemOpacityHasChanged, ItemRotationHasChanged and ItemScaleHasChanged.
*/

/*!
    \variable QQuickItem::ItemChangeData::boolValue
    The value, for ItemVisibleHasChanged, ItemActiveFocusHasChanged, ItemAntialiasingHasChanged and
    ItemEnabledHasChanged.
*/

/*!
    \enum QQuickItem::TransformOrigin

    The point that the item is rotated and scaled around.

    \value TopLeft The top left corner.
    \value Top The middle of the top edge.
    \value TopRight The top right corner.
    \value Left The middle of the left edge.
    \value Center The center; the default.
    \value Right The middle of the right edge.
    \value BottomLeft The bottom left corner.
    \value Bottom The middle of the bottom edge.
    \value BottomRight The bottom right corner.
*/

/*!
    \class QQuickItem::UpdatePaintNodeData
    \inmodule NtQuick
    \brief The UpdatePaintNodeData struct is passed to updatePaintNode().
*/

/*!
    \variable QQuickItem::UpdatePaintNodeData::transformNode
    The node that places the item in its window.
*/

/*!
    Constructs an item in \a parent.
*/
QQuickItem::QQuickItem(QQuickItem *parent) : QObject(parent), d(std::make_unique<QQuickItemPrivate>(this)) {
    if (parent) {
        d->constructing = true;
        setParentItem(parent);
        d->constructing = false;
    }
}

namespace QtQuickPrivate {
namespace {
int g_treeEnds = 0; // Items are only destroyed in the GUI thread.
}

TreeEnd::TreeEnd(QObject *root) {
    if (g_treeEnds++ == 0)
        QtQmlPrivate::endObjects(root);
}

TreeEnd::~TreeEnd() { --g_treeEnds; }
} // namespace QtQuickPrivate

/*!
    Destroys the item. Child items owned by the item are destroyed, and other child items are taken out of
    it.
*/
QQuickItem::~QQuickItem() {
    const QtQuickPrivate::TreeEnd end(this);
    d->inDestructor = true;
    d->notify(QQuickItemChangeListener::Destroyed, [this](QQuickItemChangeListener *l) { l->itemDestroyed(this); });
    d->keyHandler = nullptr;
    for (QQuickTransform *transform : std::as_const(d->transforms))
        transform->m_items.removeAll(this);
    d->transforms.clear();
    delete d->anchors;
    d->anchors = nullptr;
    delete d->layer;
    d->layer = nullptr;
    delete d->states;
    d->states = nullptr;
    QList<QPointer<QObject>> owned;
    for (QObject *child : QObject::children())
        owned.append(child);
    for (const QPointer<QObject> &child : owned)
        delete child.data();
    const QList<QQuickItem *> children = d->childItems;
    for (QQuickItem *child : children)
        child->setParentItem(nullptr);
    if (d->parentItem) {
        QQuickItemPrivate::get(d->parentItem)->removeChild(this);
        d->parentItem = nullptr;
    }
    QQuickWindow *oldWindow = d->window;
    d->derefWindow();
    d->releaseNodes();
    if (oldWindow)
        QQuickWindowPrivate::get(oldWindow)->updateActiveFocus(Qt::OtherFocusReason);
}

/*!
    Returns the window the item is in, or \c nullptr.
*/
QQuickWindow *QQuickItem::window() const { return d->window; }

/*!
    Returns the parent item, or \c nullptr.
*/
QQuickItem *QQuickItem::parentItem() const { return d->parentItem; }

/*!
    Makes \a parent the parent item, which draws the item over itself, or takes the item out of its parent
    when \a parent is \c nullptr. The QObject parent does not change.
*/
void QQuickItem::setParentItem(QQuickItem *parent) {
    if (parent == d->parentItem)
        return;
    for (QQuickItem *p = parent; p; p = QQuickItemPrivate::get(p)->parentItem) {
        if (p == this) {
            qWarning("QQuickItem::setParentItem: the parent is a child of the item");
            return;
        }
    }
    QQuickWindow *oldWindow = d->window;
    if (d->parentItem)
        QQuickItemPrivate::get(d->parentItem)->removeChild(this);
    d->parentItem = parent;
    if (parent)
        QQuickItemPrivate::get(parent)->addChild(this);

    QQuickWindow *newWindow = parent ? QQuickItemPrivate::get(parent)->window : nullptr;
    if (newWindow != d->window) {
        if (d->window)
            d->derefWindow();
        if (newWindow)
            d->refWindow(newWindow);
    }

    // An item that brings focus into a scope that already has a focus item loses its focus.
    if (parent) {
        QQuickItem *focused = d->focus ? this : (isFocusScope() ? nullptr : QQuickItemPrivate::focusItemIn(this));
        if (focused) {
            QQuickItem *scope = QQuickItemPrivate::focusScopeOf(this);
            QQuickItem *current = scope ? QQuickItemPrivate::focusItemIn(scope) : nullptr;
            if (current && current != focused)
                QQuickItemPrivate::get(current)->setFocusFlag(false);
            // The first found is the one keeping focus: search again and drop all others.
            QQuickItem *keep = scope ? QQuickItemPrivate::focusItemIn(scope) : focused;
            if (keep != focused)
                QQuickItemPrivate::get(focused)->setFocusFlag(false);
        }
    }

    d->setEffectiveVisibleRecur(d->calcEffectiveVisible());
    d->setEffectiveEnableRecur(d->calcEffectiveEnable());
    d->dirty(false);
    d->notifyItemChange(ItemParentHasChanged, ItemChangeData(parent));
    d->notify(QQuickItemChangeListener::Parent,
              [&](QQuickItemChangeListener *l) { l->itemParentChanged(this, parent); });
    emit parentChanged(parent);
    if (oldWindow && oldWindow != d->window)
        QQuickWindowPrivate::get(oldWindow)->updateActiveFocus(Qt::OtherFocusReason);
    if (d->window)
        QQuickWindowPrivate::get(d->window)->updateActiveFocus(Qt::OtherFocusReason);
}

static void moveSibling(QQuickItem *item, const QQuickItem *sibling, bool before) {
    QQuickItem *parent = item->parentItem();
    if (!parent || !sibling || sibling == item || sibling->parentItem() != parent)
        return;
    QQuickItemPrivate *pd = QQuickItemPrivate::get(parent);
    pd->childItems.removeAll(item);
    qsizetype index = pd->childItems.indexOf(const_cast<QQuickItem *>(sibling));
    pd->childItems.insert(before ? index : index + 1, item);
    pd->notify(QQuickItemChangeListener::SiblingOrder,
               [&](QQuickItemChangeListener *l) { l->itemSiblingOrderChanged(item); });
    pd->dirty(false);
    emit parent->childrenChanged();
}

/*!
    Moves the item to just before \a sibling among the children of its parent, so it is drawn under it.
*/
void QQuickItem::stackBefore(const QQuickItem *sibling) { moveSibling(this, sibling, true); }

/*!
    Moves the item to just after \a sibling among the children of its parent, so it is drawn over it.
*/
void QQuickItem::stackAfter(const QQuickItem *sibling) { moveSibling(this, sibling, false); }

/*!
    Returns the rectangle that holds all child items, in the coordinates of the item.
*/
QRectF QQuickItem::childrenRect() {
    d->updateChildrenRect();
    return d->childrenRectCache;
}

/*!
    Returns the child items, in the order they were added.
*/
QList<QQuickItem *> QQuickItem::childItems() const { return d->childItems; }

/*!
    Returns \c true if the item clips what it and its children draw to its bounds.
*/
bool QQuickItem::clip() const { return d->clip; }

/*!
    Makes the item clip what it and its children draw to its bounds when \a clip is \c true.
*/
void QQuickItem::setClip(bool clip) {
    if (d->clip == clip)
        return;
    d->clip = clip;
    setFlag(ItemClipsChildrenToShape, clip);
    d->dirty(false);
    emit clipChanged(clip);
}

/*!
    Returns the name of the current state, or an empty string for the base state.
*/
QString QQuickItem::state() const { return d->states ? d->states->state() : QString(); }

/*!
    Changes to the state named \a state; an empty name is the base state.
*/
void QQuickItem::setState(const QString &state) { d->stateGroup()->setState(state); }

/*!
    Returns the position of the baseline of the item's text, from its top.
*/
qreal QQuickItem::baselineOffset() const { return d->baselineOffset; }

/*!
    Sets the position of the baseline to \a offset.
*/
void QQuickItem::setBaselineOffset(qreal offset) {
    if (qFuzzyCompare(offset, d->baselineOffset))
        return;
    d->baselineOffset = offset;
    d->notify(QQuickItemChangeListener::Geometry,
              [&](QQuickItemChangeListener *l) { l->itemGeometryChanged(this, QRectF(x(), y(), width(), height())); });
    emit baselineOffsetChanged(offset);
}

/*!
    Returns the x coordinate of the item in its parent.
*/
qreal QQuickItem::x() const { return d->x; }

/*!
    Returns the y coordinate of the item in its parent.
*/
qreal QQuickItem::y() const { return d->y; }

/*!
    Returns the position of the item in its parent.
*/
QPointF QQuickItem::position() const { return {d->x, d->y}; }

/*!
    Sets the x coordinate to \a x.
*/
void QQuickItem::setX(qreal x) {
    if (std::isnan(x))
        return;
    d->setGeometry(QRectF(x, d->y, d->width, d->height));
}

/*!
    Sets the y coordinate to \a y.
*/
void QQuickItem::setY(qreal y) {
    if (std::isnan(y))
        return;
    d->setGeometry(QRectF(d->x, y, d->width, d->height));
}

/*!
    Moves the item to \a position.
*/
void QQuickItem::setPosition(const QPointF &position) {
    d->setGeometry(QRectF(position.x(), position.y(), d->width, d->height));
}

/*!
    Returns the stacking order: items with a higher z are drawn over their siblings.
*/
qreal QQuickItem::z() const { return d->z; }

/*!
    Sets the stacking order to \a z.
*/
void QQuickItem::setZ(qreal z) {
    if (qFuzzyCompare(z, d->z))
        return;
    d->z = z;
    d->dirty(false);
    if (d->parentItem)
        QQuickItemPrivate::get(d->parentItem)
            ->notify(QQuickItemChangeListener::SiblingOrder,
                     [&](QQuickItemChangeListener *l) { l->itemSiblingOrderChanged(this); });
    emit zChanged();
}

/*!
    Returns the width.
*/
qreal QQuickItem::width() const { return d->width; }

/*!
    Sets the width to \a width; it no longer follows implicitWidth().
*/
void QQuickItem::setWidth(qreal width) {
    if (std::isnan(width))
        return;
    d->widthValidFlag = true;
    d->setGeometry(QRectF(d->x, d->y, width, d->height));
}

/*!
    Makes the width follow implicitWidth() again.
*/
void QQuickItem::resetWidth() {
    d->widthValidFlag = false;
    d->setGeometry(QRectF(d->x, d->y, d->implicitWidth, d->height));
}

/*!
    Sets the implicit width, the width the item prefers, to \a width.
*/
void QQuickItem::setImplicitWidth(qreal width) {
    if (qFuzzyCompare(width, d->implicitWidth) && !(qFuzzyIsNull(width) != qFuzzyIsNull(d->implicitWidth)))
        return;
    d->implicitWidth = width;
    if (!d->widthValidFlag)
        d->setGeometry(QRectF(d->x, d->y, width, d->height));
    d->implicitWidthChanged();
}

/*!
    Returns the width the item prefers. The width follows it until setWidth() is called.
*/
qreal QQuickItem::implicitWidth() const { return d->implicitWidth; }

/*!
    Returns the height.
*/
qreal QQuickItem::height() const { return d->height; }

/*!
    Sets the height to \a height; it no longer follows implicitHeight().
*/
void QQuickItem::setHeight(qreal height) {
    if (std::isnan(height))
        return;
    d->heightValidFlag = true;
    d->setGeometry(QRectF(d->x, d->y, d->width, height));
}

/*!
    Makes the height follow implicitHeight() again.
*/
void QQuickItem::resetHeight() {
    d->heightValidFlag = false;
    d->setGeometry(QRectF(d->x, d->y, d->width, d->implicitHeight));
}

/*!
    Sets the implicit height, the height the item prefers, to \a height.
*/
void QQuickItem::setImplicitHeight(qreal height) {
    if (qFuzzyCompare(height, d->implicitHeight) && !(qFuzzyIsNull(height) != qFuzzyIsNull(d->implicitHeight)))
        return;
    d->implicitHeight = height;
    if (!d->heightValidFlag)
        d->setGeometry(QRectF(d->x, d->y, d->width, height));
    d->implicitHeightChanged();
}

/*!
    Returns the height the item prefers. The height follows it until setHeight() is called.
*/
qreal QQuickItem::implicitHeight() const { return d->implicitHeight; }

/*!
    Sets the implicit width and height to \a width and \a height.
*/
void QQuickItem::setImplicitSize(qreal width, qreal height) {
    setImplicitWidth(width);
    setImplicitHeight(height);
}

/*!
    Returns the size.
*/
QSizeF QQuickItem::size() const { return {d->width, d->height}; }

/*!
    Sets the width and height to those of \a size.
*/
void QQuickItem::setSize(const QSizeF &size) {
    d->widthValidFlag = true;
    d->heightValidFlag = true;
    d->setGeometry(QRectF(d->x, d->y, size.width(), size.height()));
}

/*!
    Returns \c true if the width was set, and does not follow implicitWidth().
*/
bool QQuickItem::widthValid() const { return d->widthValidFlag; }

/*!
    Returns \c true if the height was set, and does not follow implicitHeight().
*/
bool QQuickItem::heightValid() const { return d->heightValidFlag; }

/*!
    Returns the point the item is rotated and scaled around.
*/
QQuickItem::TransformOrigin QQuickItem::transformOrigin() const { return d->origin; }

/*!
    Rotates and scales the item around \a origin.
*/
void QQuickItem::setTransformOrigin(TransformOrigin origin) {
    if (origin == d->origin && !d->customOrigin)
        return;
    d->origin = origin;
    d->customOrigin = false;
    d->dirty(false);
    emit transformOriginChanged(origin);
}

/*!
    Returns the point the item is rotated and scaled around, in its coordinates.
*/
QPointF QQuickItem::transformOriginPoint() const { return d->computeTransformOrigin(); }

/*!
    Rotates and scales the item around \a point, in its coordinates.
*/
void QQuickItem::setTransformOriginPoint(const QPointF &point) {
    d->originPoint = point;
    d->customOrigin = true;
    d->dirty(false);
}

/*!
    Returns the rotation in degrees, clockwise.
*/
qreal QQuickItem::rotation() const { return d->rotation; }

/*!
    Rotates the item by \a angle degrees, clockwise.
*/
void QQuickItem::setRotation(qreal angle) {
    if (qFuzzyCompare(angle, d->rotation))
        return;
    d->rotation = angle;
    d->dirty(false);
    itemChange(ItemRotationHasChanged, ItemChangeData(angle));
    d->notify(QQuickItemChangeListener::Rotation, [&](QQuickItemChangeListener *l) { l->itemRotationChanged(this); });
    emit rotationChanged();
}

/*!
    Returns the scale.
*/
qreal QQuickItem::scale() const { return d->scale; }

/*!
    Scales the item by \a scale.
*/
void QQuickItem::setScale(qreal scale) {
    if (qFuzzyCompare(scale, d->scale))
        return;
    d->scale = scale;
    d->dirty(false);
    itemChange(ItemScaleHasChanged, ItemChangeData(scale));
    emit scaleChanged();
}

/*!
    Returns the opacity, from 0 (transparent) to 1 (opaque).
*/
qreal QQuickItem::opacity() const { return d->opacity; }

/*!
    Sets the opacity to \a opacity, which is kept between 0 and 1. Children are drawn with it too.
*/
void QQuickItem::setOpacity(qreal opacity) {
    opacity = std::clamp(opacity, 0.0, 1.0);
    if (qFuzzyCompare(opacity, d->opacity))
        return;
    d->opacity = opacity;
    d->dirty(false);
    itemChange(ItemOpacityHasChanged, ItemChangeData(opacity));
    d->notify(QQuickItemChangeListener::Opacity, [&](QQuickItemChangeListener *l) { l->itemOpacityChanged(this); });
    emit opacityChanged();
}

/*!
    Returns \c true if the item is visible: it and all its ancestors are.
*/
bool QQuickItem::isVisible() const { return d->effectiveVisible; }

/*!
    Shows the item when \a visible is \c true, and hides it with its children otherwise.
*/
void QQuickItem::setVisible(bool visible) {
    if (d->explicitVisible == visible)
        return;
    d->explicitVisible = visible;
    d->setEffectiveVisibleRecur(d->calcEffectiveVisible());
}

/*!
    Returns \c true if the item is enabled: it and all its ancestors are.
*/
bool QQuickItem::isEnabled() const { return d->effectiveEnable; }

/*!
    Enables the item when \a enabled is \c true. A disabled item and its children get no input events.
*/
void QQuickItem::setEnabled(bool enabled) {
    if (d->explicitEnable == enabled)
        return;
    d->explicitEnable = enabled;
    d->setEffectiveEnableRecur(d->calcEffectiveEnable());
}

/*!
    Returns \c true if the item is smoothed when it is scaled or transformed.
*/
bool QQuickItem::smooth() const { return d->smooth; }

/*!
    Smooths the item when it is scaled or transformed if \a smooth is \c true.
*/
void QQuickItem::setSmooth(bool smooth) {
    if (d->smooth == smooth)
        return;
    d->smooth = smooth;
    d->dirty(true);
    emit smoothChanged(smooth);
}

/*!
    Returns \c true if the item takes active focus when the user tabs to it.
*/
bool QQuickItem::activeFocusOnTab() const { return d->activeFocusOnTab; }

/*!
    Makes the item take active focus when the user tabs to it if \a activeFocusOnTab is \c true.
*/
void QQuickItem::setActiveFocusOnTab(bool activeFocusOnTab) {
    if (d->activeFocusOnTab == activeFocusOnTab)
        return;
    d->activeFocusOnTab = activeFocusOnTab;
    emit activeFocusOnTabChanged(activeFocusOnTab);
}

/*!
    Returns \c true if the item's edges are antialiased.
*/
bool QQuickItem::antialiasing() const { return d->antialiasing; }

/*!
    Antialiases the item's edges if \a antialiasing is \c true.
*/
void QQuickItem::setAntialiasing(bool antialiasing) {
    d->antialiasingValid = true;
    if (d->antialiasing == antialiasing)
        return;
    d->antialiasing = antialiasing;
    d->dirty(true);
    itemChange(ItemAntialiasingHasChanged, ItemChangeData(antialiasing));
    emit antialiasingChanged(antialiasing);
}

/*!
    Gives the item its default antialiasing again.
*/
void QQuickItem::resetAntialiasing() {
    setAntialiasing(false);
    d->antialiasingValid = false;
}

/*!
    Returns the flags of the item.
*/
QQuickItem::Flags QQuickItem::flags() const { return d->flags; }

/*!
    Sets \a flag when \a enabled is \c true, and clears it otherwise.
*/
void QQuickItem::setFlag(Flag flag, bool enabled) {
    const Flags old = d->flags;
    d->flags.setFlag(flag, enabled);
    if (old == d->flags)
        return;
    if (flag == ItemHasContents)
        d->dirty(true);
    if (flag == ItemClipsChildrenToShape && d->clip != enabled) {
        d->clip = enabled;
        d->dirty(false);
        emit clipChanged(enabled);
    }
}

/*!
    Sets the flags to \a flags.
*/
void QQuickItem::setFlags(Flags flags) {
    for (Flag f : {ItemClipsChildrenToShape, ItemAcceptsInputMethod, ItemIsFocusScope, ItemHasContents,
                   ItemAcceptsDrops, ItemIsViewport, ItemObservesViewport})
        setFlag(f, flags.testFlag(f));
}

/*!
    Returns the rectangle the item covers, in its coordinates: its size at the origin.
*/
QRectF QQuickItem::boundingRect() const { return {0, 0, d->width, d->height}; }

/*!
    Returns the rectangle that the item clips to when clip() is \c true, in its coordinates.
*/
QRectF QQuickItem::clipRect() const { return boundingRect(); }

/*!
    Returns \c true if the item has active focus: it gets key events, or contains the item that does.
*/
bool QQuickItem::hasActiveFocus() const { return d->activeFocus; }

/*!
    Returns \c true if the item has focus in its focus scope.
*/
bool QQuickItem::hasFocus() const { return d->focus; }

/*!
    Gives the item focus in its focus scope if \a focus is \c true, and takes it away otherwise.
*/
void QQuickItem::setFocus(bool focus) { setFocus(focus, Qt::OtherFocusReason); }

/*!
    Gives the item focus in its focus scope if \a focus is \c true, and takes it away otherwise, for
    \a reason. The item that had focus in the scope loses it.
*/
void QQuickItem::setFocus(bool focus, Qt::FocusReason reason) {
    if (d->focus == focus)
        return;
    if (focus) {
        if (QQuickItem *scope = QQuickItemPrivate::focusScopeOf(this))
            if (QQuickItem *old = QQuickItemPrivate::focusItemIn(scope); old && old != this)
                QQuickItemPrivate::get(old)->setFocusFlag(false);
    }
    d->setFocusFlag(focus);
    if (d->window)
        QQuickWindowPrivate::get(d->window)->updateActiveFocus(reason);
}

/*!
    Returns \c true if the item is a focus scope: it keeps track of which item inside it has focus.
*/
bool QQuickItem::isFocusScope() const { return d->flags.testFlag(ItemIsFocusScope); }

/*!
    Returns the item that has focus inside this focus scope, or \c nullptr.
*/
QQuickItem *QQuickItem::scopedFocusItem() const {
    return isFocusScope() ? QQuickItemPrivate::focusItemIn(this) : nullptr;
}

/*!
    Returns \c true if \a child is a descendant of the item.
*/
bool QQuickItem::isAncestorOf(const QQuickItem *child) const {
    for (QQuickItem *p = child ? child->parentItem() : nullptr; p; p = p->parentItem())
        if (p == this)
            return true;
    return false;
}

/*!
    Returns the mouse buttons the item takes presses of.
*/
Qt::MouseButtons QQuickItem::acceptedMouseButtons() const { return d->acceptedButtons; }

/*!
    Makes the item take presses of \a buttons.
*/
void QQuickItem::setAcceptedMouseButtons(Qt::MouseButtons buttons) { d->acceptedButtons = buttons; }

/*!
    Returns \c true if the item gets hover events.
*/
bool QQuickItem::acceptHoverEvents() const { return d->hoverEnabled; }

/*!
    Gives the item hover events if \a enabled is \c true.
*/
void QQuickItem::setAcceptHoverEvents(bool enabled) { d->hoverEnabled = enabled; }

/*!
    Returns \c true if the item gets touch events.
*/
bool QQuickItem::acceptTouchEvents() const { return d->acceptTouch; }

/*!
    Gives the item touch events if \a accept is \c true. Otherwise it gets mouse events made from touches.
*/
void QQuickItem::setAcceptTouchEvents(bool accept) { d->acceptTouch = accept; }

/*!
    Returns the mouse cursor shown over the item.
*/
QCursor QQuickItem::cursor() const { return d->cursor; }

/*!
    Shows \a cursor when the mouse is over the item.
*/
void QQuickItem::setCursor(const QCursor &cursor) {
    d->cursor = cursor;
    d->hasCursor = true;
}

/*!
    Shows the cursor of the items under the item again.
*/
void QQuickItem::unsetCursor() {
    d->cursor = QCursor();
    d->hasCursor = false;
}

/*!
    Returns \c true if the mouse is over the item.
*/
bool QQuickItem::isUnderMouse() const {
    if (!d->window)
        return false;
    return contains(mapFromScene(QQuickWindowPrivate::get(d->window)->lastMousePos));
}

/*!
    Makes the item get all mouse events until it calls ungrabMouse().
*/
void QQuickItem::grabMouse() {
    if (d->window)
        QQuickWindowPrivate::get(d->window)->setMouseGrabber(this);
}

/*!
    Stops the item getting all mouse events.
*/
void QQuickItem::ungrabMouse() {
    if (d->window && QQuickWindowPrivate::get(d->window)->mouseGrabber == this)
        QQuickWindowPrivate::get(d->window)->setMouseGrabber(nullptr);
}

/*!
    Returns \c true if the item keeps the mouse grab when an ancestor filtering its events wants to take it.
*/
bool QQuickItem::keepMouseGrab() const { return d->keepMouse; }

/*!
    Keeps the mouse grab from ancestors that filter events if \a keep is \c true.
*/
void QQuickItem::setKeepMouseGrab(bool keep) { d->keepMouse = keep; }

/*!
    Returns \c true if childMouseEventFilter() sees the mouse events of the item's children.
*/
bool QQuickItem::filtersChildMouseEvents() const { return d->filtersChildMouse; }

/*!
    Has childMouseEventFilter() see the mouse events of the item's children if \a filter is \c true.
*/
void QQuickItem::setFiltersChildMouseEvents(bool filter) { d->filtersChildMouse = filter; }

/*!
    Returns \c true if the item keeps the touch grab from ancestors that filter events.
*/
bool QQuickItem::keepTouchGrab() const { return d->keepTouch; }

/*!
    Keeps the touch grab from ancestors that filter events if \a keep is \c true.
*/
void QQuickItem::setKeepTouchGrab(bool keep) { d->keepTouch = keep; }

/*!
    Returns \c true if \a point, in the item's coordinates, is inside the item.
*/
bool QQuickItem::contains(const QPointF &point) const {
    return point.x() >= 0 && point.y() >= 0 && point.x() < d->width && point.y() < d->height;
}

/*!
    Maps \a point from the item's coordinates to those of \a item, or of the window when \a item is
    \c nullptr.
*/
QPointF QQuickItem::mapToItem(const QQuickItem *item, const QPointF &point) const {
    const QPointF scene = mapToScene(point);
    return item ? item->mapFromScene(scene) : scene;
}

/*!
    Maps \a point from the item's coordinates to those of the window.
*/
QPointF QQuickItem::mapToScene(const QPointF &point) const { return d->itemToWindowTransform().map(point); }

/*!
    Maps \a point from the item's coordinates to those of the screen.
*/
QPointF QQuickItem::mapToGlobal(const QPointF &point) const {
    const QPointF scene = mapToScene(point);
    return d->window ? scene + QPointF(d->window->mapToGlobal(QPoint(0, 0))) : scene;
}

/*!
    Maps \a rect from the item's coordinates to those of \a item, or of the window when \a item is
    \c nullptr.
*/
QRectF QQuickItem::mapRectToItem(const QQuickItem *item, const QRectF &rect) const {
    QTransform t = d->itemToWindowTransform();
    if (item)
        t = t * item->d->itemToWindowTransform().inverted();
    return t.mapRect(rect);
}

/*!
    Maps \a rect from the item's coordinates to those of the window.
*/
QRectF QQuickItem::mapRectToScene(const QRectF &rect) const { return d->itemToWindowTransform().mapRect(rect); }

/*!
    Maps \a point from the coordinates of \a item, or of the window when \a item is \c nullptr, to the
    item's.
*/
QPointF QQuickItem::mapFromItem(const QQuickItem *item, const QPointF &point) const {
    return mapFromScene(item ? item->mapToScene(point) : point);
}

/*!
    Maps \a point from the window's coordinates to the item's.
*/
QPointF QQuickItem::mapFromScene(const QPointF &point) const {
    return d->itemToWindowTransform().inverted().map(point);
}

/*!
    Maps \a point from the screen's coordinates to the item's.
*/
QPointF QQuickItem::mapFromGlobal(const QPointF &point) const {
    return mapFromScene(d->window ? point - QPointF(d->window->mapToGlobal(QPoint(0, 0))) : point);
}

/*!
    Maps \a rect from the coordinates of \a item, or of the window when \a item is \c nullptr, to the
    item's.
*/
QRectF QQuickItem::mapRectFromItem(const QQuickItem *item, const QRectF &rect) const {
    QTransform t = item ? item->d->itemToWindowTransform() : QTransform();
    t = t * d->itemToWindowTransform().inverted();
    return t.mapRect(rect);
}

/*!
    Maps \a rect from the window's coordinates to the item's.
*/
QRectF QQuickItem::mapRectFromScene(const QRectF &rect) const {
    return d->itemToWindowTransform().inverted().mapRect(rect);
}

/*!
    Maps the point (\a x, \a y) from the item's coordinates to those of \a item.
*/
QPointF QQuickItem::mapToItem(const QQuickItem *item, qreal x, qreal y) { return mapToItem(item, QPointF(x, y)); }

/*!
    Maps the point (\a x, \a y) from the coordinates of \a item to the item's.
*/
QPointF QQuickItem::mapFromItem(const QQuickItem *item, qreal x, qreal y) const {
    return mapFromItem(item, QPointF(x, y));
}

/*!
    Maps the point (\a x, \a y) from the item's coordinates to those of the screen.
*/
QPointF QQuickItem::mapToGlobal(qreal x, qreal y) const { return mapToGlobal(QPointF(x, y)); }

/*!
    Maps the point (\a x, \a y) from the screen's coordinates to the item's.
*/
QPointF QQuickItem::mapFromGlobal(qreal x, qreal y) const { return mapFromGlobal(QPointF(x, y)); }

/*!
    Gives the item active focus: focus in its scope, and in every focus scope above it.
*/
void QQuickItem::forceActiveFocus() { forceActiveFocus(Qt::OtherFocusReason); }

/*!
    Gives the item active focus for \a reason: focus in its scope, and in every focus scope above it.
*/
void QQuickItem::forceActiveFocus(Qt::FocusReason reason) {
    setFocus(true, reason);
    for (QQuickItem *p = parentItem(); p; p = p->parentItem())
        if (p->isFocusScope())
            p->setFocus(true, reason);
}

static void collectTabItems(QQuickItem *item, QList<QQuickItem *> *out) {
    if (!item->isVisible() || !item->isEnabled())
        return;
    if (item->activeFocusOnTab())
        out->append(item);
    for (QQuickItem *child : item->childItems())
        collectTabItems(child, out);
}

/*!
    Returns the item that takes active focus after this one when the user tabs forward, or before it when
    \a forward is \c false.
*/
QQuickItem *QQuickItem::nextItemInFocusChain(bool forward) {
    if (!d->window)
        return nullptr;
    QList<QQuickItem *> items;
    collectTabItems(d->window->contentItem(), &items);
    if (items.isEmpty())
        return nullptr;
    qsizetype index = items.indexOf(this);
    if (index < 0)
        return forward ? items.first() : items.last();
    index = forward ? (index + 1) % items.size() : (index + items.size() - 1) % items.size();
    return items.at(index);
}

/*!
    Returns the topmost visible child item at the point (\a x, \a y) in the item's coordinates, or
    \c nullptr.
*/
QQuickItem *QQuickItem::childAt(qreal x, qreal y) const {
    const QList<QQuickItem *> items = d->paintOrderChildItems();
    for (auto it = items.crbegin(); it != items.crend(); ++it) {
        QQuickItem *child = *it;
        if (child->isVisible() && child->contains(mapToItem(child, QPointF(x, y))))
            return child;
    }
    return nullptr;
}

/*!
    Asks for updatePolish() to be called before the next frame.
*/
void QQuickItem::polish() {
    if (d->polishScheduled)
        return;
    d->polishScheduled = true;
    if (d->window) {
        QQuickWindowPrivate::get(d->window)->itemsToPolish.append(this);
        QQuickWindowPrivate::get(d->window)->scheduleUpdate();
    }
}

/*!
    Calls updatePolish() now if polish() asked for it.
*/
void QQuickItem::ensurePolished() {
    if (!d->polishScheduled)
        return;
    d->polishScheduled = false;
    updatePolish();
}

/*!
    Returns what input methods ask for with \a query. The base class answers Qt::ImEnabled.
*/
QVariant QQuickItem::inputMethodQuery(Qt::InputMethodQuery query) const {
    if (query == Qt::ImEnabled)
        return QVariant(d->flags.testFlag(ItemAcceptsInputMethod));
    return {};
}

/*!
    Returns the list of child items and other objects of the item, the default property of QML items.
*/
QQmlListProperty<QObject> QQuickItem::data() {
    return QQmlListProperty<QObject>(this, nullptr, QQuickItemPrivate::data_append, QQuickItemPrivate::data_count,
                                     QQuickItemPrivate::data_at, QQuickItemPrivate::data_clear);
}

/*!
    Returns the list of objects, other than child items, that the item holds.
*/
QQmlListProperty<QObject> QQuickItem::resources() {
    return QQmlListProperty<QObject>(this, nullptr, QQuickItemPrivate::resources_append,
                                     QQuickItemPrivate::resources_count, QQuickItemPrivate::resources_at,
                                     QQuickItemPrivate::resources_clear);
}

/*!
    Returns the list of child items.
*/
QQmlListProperty<QQuickItem> QQuickItem::children() {
    return QQmlListProperty<QQuickItem>(this, nullptr, QQuickItemPrivate::children_append,
                                        QQuickItemPrivate::children_count, QQuickItemPrivate::children_at,
                                        QQuickItemPrivate::children_clear);
}

/*!
    Returns the list of states of the item.
*/
QQmlListProperty<QQuickState> QQuickItem::states() { return d->stateGroup()->statesProperty(); }

/*!
    Returns the list of transitions between the states of the item.
*/
QQmlListProperty<QQuickTransition> QQuickItem::transitions() { return d->stateGroup()->transitionsProperty(); }

/*!
    Returns the list of transformations of the item, such as a Rotation or a Scale in QML. They are applied in order,
    after the item's own scale() and rotation() and before its position.

    \since Nt 6.5
    \sa QQuickTransform
*/
QQmlListProperty<QQuickTransform> QQuickItem::transform() {
    return QQmlListProperty<QQuickTransform>(this, nullptr, &QQuickItemPrivate::transform_append,
                                             &QQuickItemPrivate::transform_count, &QQuickItemPrivate::transform_at,
                                             &QQuickItemPrivate::transform_clear);
}

void QQuickItemPrivate::transform_append(QQmlListProperty<QQuickTransform> *prop, QQuickTransform *transform) {
    // The list holds what QML gives it: only transforms count.
    auto *t = qobject_cast<QQuickTransform *>(static_cast<QObject *>(transform));
    if (t)
        t->appendToItem(static_cast<QQuickItem *>(prop->object));
}

qsizetype QQuickItemPrivate::transform_count(QQmlListProperty<QQuickTransform> *prop) {
    return get(static_cast<QQuickItem *>(prop->object))->transforms.size();
}

QQuickTransform *QQuickItemPrivate::transform_at(QQmlListProperty<QQuickTransform> *prop, qsizetype index) {
    return get(static_cast<QQuickItem *>(prop->object))->transforms.value(index);
}

void QQuickItemPrivate::transform_clear(QQmlListProperty<QQuickTransform> *prop) {
    auto *item = static_cast<QQuickItem *>(prop->object);
    QQuickItemPrivate *d = get(item);
    for (QQuickTransform *t : std::as_const(d->transforms))
        t->m_items.removeAll(item);
    d->transforms.clear();
    d->transformChanged();
}

void QQuickItemPrivate::transformChanged() {
    dirty(false);
    notifyItemChange(QQuickItem::ItemTransformHasChanged, QQuickItem::ItemChangeData(q));
}

/*!
    Returns the anchors of the item, which place it against its parent and siblings.
*/
QQuickAnchors *QQuickItem::anchors() const {
    if (!d->anchors)
        d->anchors = new QQuickAnchors(const_cast<QQuickItem *>(this), const_cast<QQuickItem *>(this));
    return d->anchors;
}

/*!
    Returns the layer of the item: the settings of the \c layer grouped property of QML, made the first time
    they are asked for. With \c{layer.enabled}, the item is painted with its children as one image, and through
    \c{layer.effect} if one is set.

    \sa {Using Nt Quick}
*/
QQuickItemLayer *QQuickItem::layer() const {
    if (!d->layer)
        d->layer = new QQuickItemLayer(const_cast<QQuickItem *>(this));
    return d->layer;
}

/*!
    Returns the left edge, for anchors.
*/
QQuickAnchorLine QQuickItem::left() const {
    return QQuickAnchorLine(const_cast<QQuickItem *>(this), QQuickAnchorLine::Left);
}

/*!
    Returns the right edge, for anchors.
*/
QQuickAnchorLine QQuickItem::right() const {
    return QQuickAnchorLine(const_cast<QQuickItem *>(this), QQuickAnchorLine::Right);
}

/*!
    Returns the horizontal center line, for anchors.
*/
QQuickAnchorLine QQuickItem::horizontalCenter() const {
    return QQuickAnchorLine(const_cast<QQuickItem *>(this), QQuickAnchorLine::HCenter);
}

/*!
    Returns the top edge, for anchors.
*/
QQuickAnchorLine QQuickItem::top() const {
    return QQuickAnchorLine(const_cast<QQuickItem *>(this), QQuickAnchorLine::Top);
}

/*!
    Returns the bottom edge, for anchors.
*/
QQuickAnchorLine QQuickItem::bottom() const {
    return QQuickAnchorLine(const_cast<QQuickItem *>(this), QQuickAnchorLine::Bottom);
}

/*!
    Returns the vertical center line, for anchors.
*/
QQuickAnchorLine QQuickItem::verticalCenter() const {
    return QQuickAnchorLine(const_cast<QQuickItem *>(this), QQuickAnchorLine::VCenter);
}

/*!
    Returns the text baseline, for anchors.
*/
QQuickAnchorLine QQuickItem::baseline() const {
    return QQuickAnchorLine(const_cast<QQuickItem *>(this), QQuickAnchorLine::Baseline);
}

/*!
    Asks the window to call updatePaintNode() in its next frame. Items that draw call it when their look
    changes.
*/
void QQuickItem::update() { d->dirty(true); }

/*!
    \reimp
*/
bool QQuickItem::event(QEvent *event) {
    switch (event->type()) {
    case QEvent::KeyPress:
        keyPressEvent(static_cast<QKeyEvent *>(event));
        return true;
    case QEvent::KeyRelease:
        keyReleaseEvent(static_cast<QKeyEvent *>(event));
        return true;
    case QEvent::InputMethod:
        inputMethodEvent(static_cast<QInputMethodEvent *>(event));
        return true;
    case QEvent::FocusIn:
        focusInEvent(static_cast<QFocusEvent *>(event));
        return true;
    case QEvent::FocusOut:
        focusOutEvent(static_cast<QFocusEvent *>(event));
        return true;
    case QEvent::MouseButtonPress:
        mousePressEvent(static_cast<QMouseEvent *>(event));
        return true;
    case QEvent::MouseButtonRelease:
        mouseReleaseEvent(static_cast<QMouseEvent *>(event));
        return true;
    case QEvent::MouseButtonDblClick:
        mouseDoubleClickEvent(static_cast<QMouseEvent *>(event));
        return true;
    case QEvent::MouseMove:
        mouseMoveEvent(static_cast<QMouseEvent *>(event));
        return true;
    case QEvent::UngrabMouse:
        mouseUngrabEvent();
        return true;
    case QEvent::Wheel:
        wheelEvent(static_cast<QWheelEvent *>(event));
        return true;
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
    case QEvent::TouchCancel:
        touchEvent(static_cast<QTouchEvent *>(event));
        return true;
    case QEvent::HoverEnter:
        hoverEnterEvent(static_cast<QHoverEvent *>(event));
        return true;
    case QEvent::HoverMove:
        hoverMoveEvent(static_cast<QHoverEvent *>(event));
        return true;
    case QEvent::HoverLeave:
        hoverLeaveEvent(static_cast<QHoverEvent *>(event));
        return true;
    default:
        return QObject::event(event);
    }
}

/*!
    Returns \c true once QML has set all the properties the item was declared with.
*/
bool QQuickItem::isComponentComplete() const { return d->componentComplete; }

/*!
    Called when \a change happens to the item, with \a value telling what changed to. The base class does
    nothing.
*/
void QQuickItem::itemChange(ItemChange change, const ItemChangeData &value) {
    (void)change;
    (void)value;
}

/*!
    Called when the geometry of the item changes from \a oldGeometry to \a newGeometry. The base class
    places anchored items and emits the change signals, so subclasses call it.
*/
void QQuickItem::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    if (d->anchors)
        d->anchors->update();
    d->notify(QQuickItemChangeListener::Geometry,
              [&](QQuickItemChangeListener *l) { l->itemGeometryChanged(this, oldGeometry); });
    if (!qFuzzyCompare(newGeometry.x(), oldGeometry.x()))
        emit xChanged();
    if (!qFuzzyCompare(newGeometry.y(), oldGeometry.y()))
        emit yChanged();
    if (!qFuzzyCompare(newGeometry.width(), oldGeometry.width()))
        emit widthChanged();
    if (!qFuzzyCompare(newGeometry.height(), oldGeometry.height()))
        emit heightChanged();
    if (d->parentItem)
        QQuickItemPrivate::get(d->parentItem)->updateChildrenRect();
}

/*!
    \reimp
*/
void QQuickItem::classBegin() {
    d->componentComplete = false;
    if (d->states)
        d->states->classBegin();
}

/*!
    \reimp
*/
void QQuickItem::componentComplete() {
    d->componentComplete = true;
    if (d->states)
        d->states->componentComplete();
    if (d->anchors)
        d->anchors->update();
}

/*!
    Handles the key press \a event. The base class ignores it, so it goes to the parent item.
*/
void QQuickItem::keyPressEvent(QKeyEvent *event) { event->ignore(); }

/*!
    Handles the key release \a event. The base class ignores it.
*/
void QQuickItem::keyReleaseEvent(QKeyEvent *event) { event->ignore(); }

/*!
    Handles the input method \a event. The base class ignores it.
*/
void QQuickItem::inputMethodEvent(QInputMethodEvent *event) { event->ignore(); }

/*!
    Called with \a event when the item gains active focus. The base class does nothing.
*/
void QQuickItem::focusInEvent(QFocusEvent *event) { (void)event; }

/*!
    Called with \a event when the item loses active focus. The base class does nothing.
*/
void QQuickItem::focusOutEvent(QFocusEvent *event) { (void)event; }

/*!
    Handles the mouse press \a event. Accepting it makes the item get the moves and the release. The base
    class ignores it.
*/
void QQuickItem::mousePressEvent(QMouseEvent *event) { event->ignore(); }

/*!
    Handles the mouse move \a event. The base class ignores it.
*/
void QQuickItem::mouseMoveEvent(QMouseEvent *event) { event->ignore(); }

/*!
    Handles the mouse release \a event. The base class ignores it.
*/
void QQuickItem::mouseReleaseEvent(QMouseEvent *event) { event->ignore(); }

/*!
    Handles the double click \a event. The base class ignores it.
*/
void QQuickItem::mouseDoubleClickEvent(QMouseEvent *event) { event->ignore(); }

/*!
    Called when the item loses the mouse grab. The base class does nothing.
*/
void QQuickItem::mouseUngrabEvent() {}

/*!
    Called when the item loses the touch grab. The base class does nothing.
*/
void QQuickItem::touchUngrabEvent() {}

/*!
    Handles the wheel \a event. The base class ignores it.
*/
void QQuickItem::wheelEvent(QWheelEvent *event) { event->ignore(); }

/*!
    Handles the touch \a event. The base class ignores it, and the item gets mouse events made from the
    touch.
*/
void QQuickItem::touchEvent(QTouchEvent *event) { event->ignore(); }

/*!
    Called with \a event when the mouse enters the item. The base class ignores it.
*/
void QQuickItem::hoverEnterEvent(QHoverEvent *event) { event->ignore(); }

/*!
    Called with \a event when the mouse moves over the item. The base class ignores it.
*/
void QQuickItem::hoverMoveEvent(QHoverEvent *event) { event->ignore(); }

/*!
    Called with \a event when the mouse leaves the item. The base class ignores it.
*/
void QQuickItem::hoverLeaveEvent(QHoverEvent *event) { event->ignore(); }

/*!
    Sees \a event, a mouse event for \a item, a descendant, before it does, when filtersChildMouseEvents()
    is \c true. Returns \c true to keep the event from \a item. The base class returns \c false.
*/
bool QQuickItem::childMouseEventFilter(QQuickItem *item, QEvent *event) {
    (void)item;
    (void)event;
    return false;
}

/*!
    Returns the scene graph node that draws the item, given \a oldNode, the node it returned last time, and
    \a data. Called in a frame when the item has ItemHasContents and update() was called. Return
    \a oldNode, updated, to keep it. An item that returns another node, or \c nullptr, deletes \a oldNode
    itself, as in Qt; the window does not. The base class returns \c nullptr.
*/
QSGNode *QQuickItem::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) {
    (void)oldNode;
    (void)data;
    return nullptr;
}

/*!
    Called when the item leaves its window, to free what it made for the window. The base class does
    nothing.
*/
void QQuickItem::releaseResources() {}

/*!
    Called before a frame when polish() asked for it: the place to lay out children. The base class does
    nothing.
*/
void QQuickItem::updatePolish() {}

#include "moc_qquickitem.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
