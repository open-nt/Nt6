// MIT License - see LICENSE
#pragma once

#include <QtGui/qcursor.h>
#include <QtGui/qtransform.h>
#include <QtQuick/qquickitem.h>

class QSGOpacityNode;
class QSGClipNode;
class QQuickStateGroup;
class QQuickItemLayer;
class QQuickPointerHandler;

namespace QtQuickPrivate {
// Held by the destructors of items, popups and windows: ends the QML objects in the tree of `root` before any of them
// is destroyed. The destructors that run inside it find that done.
class TreeEnd {
public:
    explicit TreeEnd(QObject *root);
    ~TreeEnd();
    TreeEnd(const TreeEnd &) = delete;
    TreeEnd &operator=(const TreeEnd &) = delete;
};
} // namespace QtQuickPrivate

// Sees the key events of an item before or after the item: Keys and KeyNavigation.
class QQuickItemKeyFilter {
public:
    virtual ~QQuickItemKeyFilter();
    // Called with post false before the item gets the event, and with post true after it ignored it.
    virtual void keyPressed(QKeyEvent *event, bool post) = 0;
    virtual void keyReleased(QKeyEvent *event, bool post) = 0;

    // Filters of one item form a chain: each passes an event it does not accept to the next.
    QQuickItemKeyFilter *next = nullptr;
};

// Told of changes of an item: the anchors and positioners of other items follow it this way.
class QQuickItemChangeListener {
public:
    enum ChangeType {
        Geometry = 0x01,
        SiblingOrder = 0x02,
        Visibility = 0x04,
        Opacity = 0x08,
        Destroyed = 0x10,
        Parent = 0x20,
        Children = 0x40,
        Rotation = 0x80,
        ImplicitWidth = 0x100,
        ImplicitHeight = 0x200,
        Enabled = 0x400
    };

    virtual ~QQuickItemChangeListener();
    virtual void itemGeometryChanged(QQuickItem *item, const QRectF &oldGeometry);
    virtual void itemSiblingOrderChanged(QQuickItem *item);
    virtual void itemVisibilityChanged(QQuickItem *item);
    virtual void itemOpacityChanged(QQuickItem *item);
    virtual void itemDestroyed(QQuickItem *item);
    virtual void itemParentChanged(QQuickItem *item, QQuickItem *parent);
    virtual void itemChildAdded(QQuickItem *item, QQuickItem *child);
    virtual void itemChildRemoved(QQuickItem *item, QQuickItem *child);
    virtual void itemRotationChanged(QQuickItem *item);
    virtual void itemImplicitWidthChanged(QQuickItem *item);
    virtual void itemImplicitHeightChanged(QQuickItem *item);
    virtual void itemEnabledChanged(QQuickItem *item);
};

class QQuickItemPrivate {
public:
    explicit QQuickItemPrivate(QQuickItem *item);
    ~QQuickItemPrivate();

    static QQuickItemPrivate *get(const QQuickItem *item) { return item->d.get(); }

    void addChangeListener(QQuickItemChangeListener *listener, int types);
    void removeChangeListener(QQuickItemChangeListener *listener, int types = -1);
    template <typename F> void notify(int type, F f) {
        const auto copy = listeners;
        for (const Listener &l : copy)
            if ((l.types & type) && listeners.contains(l))
                f(l.listener);
    }

    void addChild(QQuickItem *child);
    void removeChild(QQuickItem *child);
    void refWindow(QQuickWindow *window);
    // Tells the item of a change through itemChange(), or only QQuickItem's own while it is being constructed.
    void notifyItemChange(QQuickItem::ItemChange change, const QQuickItem::ItemChangeData &value);
    void derefWindow();

    // The transformation from the coordinates of the item to those of its parent, and to the window.
    QTransform itemToParentTransform() const;
    QTransform itemToWindowTransform() const;
    QPointF computeTransformOrigin() const;

    // The children sorted by z, stable: the order they are painted in.
    QList<QQuickItem *> paintOrderChildItems() const;

    bool isEffectivelyVisible() const { return effectiveVisible; }
    void setEffectiveVisibleRecur(bool visible);
    void setEffectiveEnableRecur(bool enabled);
    bool calcEffectiveVisible() const;
    bool calcEffectiveEnable() const;

    void dirty(bool contents = true);
    void setGeometry(const QRectF &geometry);
    void implicitWidthChanged();
    void implicitHeightChanged();
    void updateChildrenRect();

    QQuickStateGroup *stateGroup();

    // Focus: the nearest focus scope above an item, and the item with focus inside a scope.
    static QQuickItem *focusScopeOf(const QQuickItem *item);
    static QQuickItem *focusItemIn(const QQuickItem *scope);
    void setFocusFlag(bool focus);

    // QQmlListProperty functions of children, data and resources.
    static void children_append(QQmlListProperty<QQuickItem> *prop, QQuickItem *item);
    static qsizetype children_count(QQmlListProperty<QQuickItem> *prop);
    static QQuickItem *children_at(QQmlListProperty<QQuickItem> *prop, qsizetype index);
    static void children_clear(QQmlListProperty<QQuickItem> *prop);
    static void data_append(QQmlListProperty<QObject> *prop, QObject *object);
    static qsizetype data_count(QQmlListProperty<QObject> *prop);
    static QObject *data_at(QQmlListProperty<QObject> *prop, qsizetype index);
    static void data_clear(QQmlListProperty<QObject> *prop);
    static void resources_append(QQmlListProperty<QObject> *prop, QObject *object);
    static qsizetype resources_count(QQmlListProperty<QObject> *prop);
    static QObject *resources_at(QQmlListProperty<QObject> *prop, qsizetype index);
    static void resources_clear(QQmlListProperty<QObject> *prop);
    static void transform_append(QQmlListProperty<QQuickTransform> *prop, QQuickTransform *transform);
    static qsizetype transform_count(QQmlListProperty<QQuickTransform> *prop);
    static QQuickTransform *transform_at(QQmlListProperty<QQuickTransform> *prop, qsizetype index);
    static void transform_clear(QQmlListProperty<QQuickTransform> *prop);
    // Called by a transform of the item when it changes.
    void transformChanged();

    // Scene graph nodes; the scene graph is rebuilt from these each frame.
    void releaseNodes();
    // Brings the paint node of an item with contents up to date through updatePaintNode() and returns it; null for
    // an item that draws nothing. `transformNode` is passed on in UpdatePaintNodeData.
    QSGNode *ensurePaintNode(QSGTransformNode *transformNode);

    struct Listener {
        QQuickItemChangeListener *listener;
        int types;
        bool operator==(const Listener &o) const { return listener == o.listener; }
    };

    QQuickItem *q;
    QQuickWindow *window = nullptr;
    QQuickItem *parentItem = nullptr;
    QList<QQuickItem *> childItems;
    QList<QObject *> resources;
    QList<Listener> listeners;

    qreal x = 0;
    qreal y = 0;
    qreal z = 0;
    qreal width = 0;
    qreal height = 0;
    qreal implicitWidth = 0;
    qreal implicitHeight = 0;
    qreal opacity = 1;
    qreal rotation = 0;
    qreal scale = 1;
    qreal baselineOffset = 0;
    QQuickItem::TransformOrigin origin = QQuickItem::Center;
    QPointF originPoint;
    bool customOrigin = false;
    bool widthValidFlag = false;
    bool heightValidFlag = false;
    bool explicitVisible = true;
    bool effectiveVisible = true;
    bool explicitEnable = true;
    bool effectiveEnable = true;
    bool clip = false;
    bool smooth = true;
    bool antialiasing = false;
    bool antialiasingValid = false;
    bool focus = false;
    bool activeFocus = false;
    bool activeFocusOnTab = false;
    bool componentComplete = true;
    bool hoverEnabled = false;
    bool acceptTouch = false;
    bool keepMouse = false;
    bool keepTouch = false;
    bool filtersChildMouse = false;
    bool hasCursor = false;
    bool hovered = false;
    bool inDestructor = false;
    // True while the item's constructor runs, when only QQuickItem's own itemChange() can be told of changes.
    bool constructing = false;
    bool polishScheduled = false;
    bool dirtyContents = true;
    Qt::MouseButtons acceptedButtons = Qt::NoButton;
    QQuickItem::Flags flags;
    QRectF childrenRectCache;
    QCursor cursor;
    mutable QQuickAnchors *anchors = nullptr;
    QQuickStateGroup *states = nullptr;
    QQuickItemKeyFilter *keyHandler = nullptr;
    // The pointer handlers declared in the item, in the order they were declared.
    QList<QQuickPointerHandler *> pointerHandlers;
    // Item.transform, applied in order after the item's own scale and rotation, and before its position.
    QList<QQuickTransform *> transforms;
    // A transformation applied before everything else, which Flipable gives its back so that it reads the right way
    // round when the flipable turns over; identity for other items.
    QTransform flipTransform;

    QSGTransformNode *itemNode = nullptr;
    QSGOpacityNode *opacityNode = nullptr;
    QSGClipNode *clipNode = nullptr;
    QSGNode *paintNode = nullptr;
    // Item.layer, made when QML first uses it, and the node that paints a layer without an effect.
    mutable QQuickItemLayer *layer = nullptr;
    QSGNode *layerNode = nullptr;
};

// The anchors of an item: what its edges and centers follow.
class QQuickAnchorLine {
public:
    enum AnchorLine {
        Invalid = 0x0,
        Left = 0x01,
        Right = 0x02,
        Top = 0x04,
        Bottom = 0x08,
        HCenter = 0x10,
        VCenter = 0x20,
        Baseline = 0x40,
        Horizontal_Mask = Left | Right | HCenter,
        Vertical_Mask = Top | Bottom | VCenter | Baseline
    };

    QQuickAnchorLine() = default;
    QQuickAnchorLine(QQuickItem *i, AnchorLine l) : item(i), anchorLine(l) {}
    bool operator==(const QQuickAnchorLine &o) const { return item == o.item && anchorLine == o.anchorLine; }
    bool operator!=(const QQuickAnchorLine &o) const { return !(*this == o); }

    QQuickItem *item = nullptr;
    AnchorLine anchorLine = Invalid;
};

Q_DECLARE_METATYPE(QQuickAnchorLine)
