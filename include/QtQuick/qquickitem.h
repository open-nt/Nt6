// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qpoint.h>
#include <QtCore/qrect.h>
#include <QtCore/qsharedpointer.h>
#include <QtCore/qsize.h>
#include <QtGui/qcursor.h>
#include <QtGui/qevent.h>
#include <QtQml/qjsvalue.h>
#include <QtQml/qqmllist.h>
#include <QtQml/qqmlparserstatus.h>
#include <QtQuick/qquickitemgrabresult.h>

#include <memory>

class QQuickWindow;
class QQuickAnchors;
class QQuickItemLayer;
class QQuickAnchorLine;
class QQuickState;
class QQuickTransition;
class QQuickTransform;
class QMatrix4x4;
class QQuickItemPrivate;
class QSGNode;
class QSGTransformNode;

class QQuickItem : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(QQuickItem *parent READ parentItem WRITE setParentItem NOTIFY parentChanged)
    Q_PROPERTY(QQmlListProperty<QObject> data READ data)
    Q_PROPERTY(QQmlListProperty<QObject> resources READ resources)
    Q_PROPERTY(QQmlListProperty<QQuickItem> children READ children NOTIFY childrenChanged)
    Q_PROPERTY(qreal x READ x WRITE setX NOTIFY xChanged)
    Q_PROPERTY(qreal y READ y WRITE setY NOTIFY yChanged)
    Q_PROPERTY(qreal z READ z WRITE setZ NOTIFY zChanged)
    Q_PROPERTY(qreal width READ width WRITE setWidth RESET resetWidth NOTIFY widthChanged)
    Q_PROPERTY(qreal height READ height WRITE setHeight RESET resetHeight NOTIFY heightChanged)
    Q_PROPERTY(qreal implicitWidth READ implicitWidth WRITE setImplicitWidth NOTIFY implicitWidthChanged)
    Q_PROPERTY(qreal implicitHeight READ implicitHeight WRITE setImplicitHeight NOTIFY implicitHeightChanged)
    Q_PROPERTY(qreal opacity READ opacity WRITE setOpacity NOTIFY opacityChanged)
    Q_PROPERTY(bool enabled READ isEnabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool visible READ isVisible WRITE setVisible NOTIFY visibleChanged)
    Q_PROPERTY(bool clip READ clip WRITE setClip NOTIFY clipChanged)
    Q_PROPERTY(QQmlListProperty<QQuickState> states READ states)
    Q_PROPERTY(QQmlListProperty<QQuickTransition> transitions READ transitions)
    Q_PROPERTY(QQmlListProperty<QQuickTransform> transform READ transform)
    Q_PROPERTY(QString state READ state WRITE setState NOTIFY stateChanged)
    Q_PROPERTY(QRectF childrenRect READ childrenRect NOTIFY childrenRectChanged)
    Q_PROPERTY(QQuickAnchors *anchors READ anchors CONSTANT)
    Q_PROPERTY(QQuickItemLayer *layer READ layer CONSTANT)
    Q_PROPERTY(QQuickAnchorLine left READ left CONSTANT)
    Q_PROPERTY(QQuickAnchorLine right READ right CONSTANT)
    Q_PROPERTY(QQuickAnchorLine horizontalCenter READ horizontalCenter CONSTANT)
    Q_PROPERTY(QQuickAnchorLine top READ top CONSTANT)
    Q_PROPERTY(QQuickAnchorLine bottom READ bottom CONSTANT)
    Q_PROPERTY(QQuickAnchorLine verticalCenter READ verticalCenter CONSTANT)
    Q_PROPERTY(QQuickAnchorLine baseline READ baseline CONSTANT)
    Q_PROPERTY(qreal baselineOffset READ baselineOffset WRITE setBaselineOffset NOTIFY baselineOffsetChanged)
    Q_PROPERTY(bool focus READ hasFocus WRITE setFocus NOTIFY focusChanged)
    Q_PROPERTY(bool activeFocus READ hasActiveFocus NOTIFY activeFocusChanged)
    Q_PROPERTY(bool activeFocusOnTab READ activeFocusOnTab WRITE setActiveFocusOnTab NOTIFY activeFocusOnTabChanged)
    Q_PROPERTY(qreal rotation READ rotation WRITE setRotation NOTIFY rotationChanged)
    Q_PROPERTY(qreal scale READ scale WRITE setScale NOTIFY scaleChanged)
    Q_PROPERTY(
        TransformOrigin transformOrigin READ transformOrigin WRITE setTransformOrigin NOTIFY transformOriginChanged)
    Q_PROPERTY(QPointF transformOriginPoint READ transformOriginPoint)
    Q_PROPERTY(bool smooth READ smooth WRITE setSmooth NOTIFY smoothChanged)
    Q_PROPERTY(
        bool antialiasing READ antialiasing WRITE setAntialiasing RESET resetAntialiasing NOTIFY antialiasingChanged)
    Q_CLASSINFO("DefaultProperty", "data")

public:
    enum Flag {
        ItemClipsChildrenToShape = 0x01,
        ItemAcceptsInputMethod = 0x02,
        ItemIsFocusScope = 0x04,
        ItemHasContents = 0x08,
        ItemAcceptsDrops = 0x10,
        ItemIsViewport = 0x20,
        ItemObservesViewport = 0x40
    };
    Q_DECLARE_FLAGS(Flags, Flag)

    enum ItemChange {
        ItemChildAddedChange,
        ItemChildRemovedChange,
        ItemSceneChange,
        ItemVisibleHasChanged,
        ItemParentHasChanged,
        ItemOpacityHasChanged,
        ItemActiveFocusHasChanged,
        ItemRotationHasChanged,
        ItemAntialiasingHasChanged,
        ItemDevicePixelRatioHasChanged,
        ItemEnabledHasChanged,
        ItemScaleHasChanged,
        ItemTransformHasChanged
    };

    struct ItemChangeData {
        ItemChangeData(QQuickItem *v) : item(v) {}
        ItemChangeData(QQuickWindow *v) : window(v) {}
        ItemChangeData(qreal v) : realValue(v) {}
        ItemChangeData(bool v) : boolValue(v) {}

        QQuickItem *item = nullptr;
        QQuickWindow *window = nullptr;
        qreal realValue = 0;
        bool boolValue = false;
    };

    enum TransformOrigin { TopLeft, Top, TopRight, Left, Center, Right, BottomLeft, Bottom, BottomRight };
    Q_ENUM(TransformOrigin)

    struct UpdatePaintNodeData {
        QSGTransformNode *transformNode = nullptr;
    };

    explicit QQuickItem(QQuickItem *parent = nullptr);
    ~QQuickItem() override;

    QQuickWindow *window() const;
    QQuickItem *parentItem() const;
    void setParentItem(QQuickItem *parent);
    void stackBefore(const QQuickItem *sibling);
    void stackAfter(const QQuickItem *sibling);

    QRectF childrenRect();
    QList<QQuickItem *> childItems() const;

    bool clip() const;
    void setClip(bool clip);

    QString state() const;
    void setState(const QString &state);

    qreal baselineOffset() const;
    void setBaselineOffset(qreal offset);

    qreal x() const;
    qreal y() const;
    QPointF position() const;
    void setX(qreal x);
    void setY(qreal y);
    void setPosition(const QPointF &position);

    qreal z() const;
    void setZ(qreal z);

    qreal width() const;
    void setWidth(qreal width);
    void resetWidth();
    void setImplicitWidth(qreal width);
    qreal implicitWidth() const;

    qreal height() const;
    void setHeight(qreal height);
    void resetHeight();
    void setImplicitHeight(qreal height);
    qreal implicitHeight() const;

    QSizeF size() const;
    void setSize(const QSizeF &size);

    TransformOrigin transformOrigin() const;
    void setTransformOrigin(TransformOrigin origin);
    QPointF transformOriginPoint() const;
    void setTransformOriginPoint(const QPointF &point);

    qreal rotation() const;
    void setRotation(qreal angle);
    qreal scale() const;
    void setScale(qreal scale);

    qreal opacity() const;
    void setOpacity(qreal opacity);

    bool isVisible() const;
    void setVisible(bool visible);
    bool isEnabled() const;
    void setEnabled(bool enabled);

    bool smooth() const;
    void setSmooth(bool smooth);

    bool activeFocusOnTab() const;
    void setActiveFocusOnTab(bool activeFocusOnTab);

    bool antialiasing() const;
    void setAntialiasing(bool antialiasing);
    void resetAntialiasing();

    Flags flags() const;
    void setFlag(Flag flag, bool enabled = true);
    void setFlags(Flags flags);

    virtual QRectF boundingRect() const;
    virtual QRectF clipRect() const;

    bool hasActiveFocus() const;
    bool hasFocus() const;
    void setFocus(bool focus);
    void setFocus(bool focus, Qt::FocusReason reason);
    bool isFocusScope() const;
    QQuickItem *scopedFocusItem() const;

    bool isAncestorOf(const QQuickItem *child) const;

    Qt::MouseButtons acceptedMouseButtons() const;
    void setAcceptedMouseButtons(Qt::MouseButtons buttons);
    bool acceptHoverEvents() const;
    void setAcceptHoverEvents(bool enabled);
    bool acceptTouchEvents() const;
    void setAcceptTouchEvents(bool accept);

    QCursor cursor() const;
    void setCursor(const QCursor &cursor);
    void unsetCursor();

    bool isUnderMouse() const;
    void grabMouse();
    void ungrabMouse();
    bool keepMouseGrab() const;
    void setKeepMouseGrab(bool keep);
    bool filtersChildMouseEvents() const;
    void setFiltersChildMouseEvents(bool filter);
    bool keepTouchGrab() const;
    void setKeepTouchGrab(bool keep);

    Q_INVOKABLE virtual bool contains(const QPointF &point) const;

    QPointF mapToItem(const QQuickItem *item, const QPointF &point) const;
    QPointF mapToScene(const QPointF &point) const;
    QPointF mapToGlobal(const QPointF &point) const;
    QRectF mapRectToItem(const QQuickItem *item, const QRectF &rect) const;
    QRectF mapRectToScene(const QRectF &rect) const;
    QPointF mapFromItem(const QQuickItem *item, const QPointF &point) const;
    QPointF mapFromScene(const QPointF &point) const;
    QPointF mapFromGlobal(const QPointF &point) const;
    QRectF mapRectFromItem(const QQuickItem *item, const QRectF &rect) const;
    QRectF mapRectFromScene(const QRectF &rect) const;

    Q_INVOKABLE QPointF mapToItem(const QQuickItem *item, qreal x, qreal y);
    Q_INVOKABLE QPointF mapFromItem(const QQuickItem *item, qreal x, qreal y) const;
    Q_INVOKABLE QPointF mapToGlobal(qreal x, qreal y) const;
    Q_INVOKABLE QPointF mapFromGlobal(qreal x, qreal y) const;
    Q_INVOKABLE void forceActiveFocus();
    Q_INVOKABLE QQuickItem *nextItemInFocusChain(bool forward = true);
    Q_INVOKABLE QQuickItem *childAt(qreal x, qreal y) const;

    QSharedPointer<QQuickItemGrabResult> grabToImage(const QSize &targetSize = QSize());
    Q_INVOKABLE bool grabToImage(const QJSValue &callback, const QSize &targetSize = QSize());

    void forceActiveFocus(Qt::FocusReason reason);
    void polish();
    void ensurePolished();

    virtual QVariant inputMethodQuery(Qt::InputMethodQuery query) const;

    QQmlListProperty<QObject> data();
    QQmlListProperty<QObject> resources();
    QQmlListProperty<QQuickItem> children();
    QQmlListProperty<QQuickState> states();
    QQmlListProperty<QQuickTransition> transitions();
    QQmlListProperty<QQuickTransform> transform();

    QQuickAnchors *anchors() const;
    QQuickItemLayer *layer() const;
    QQuickAnchorLine left() const;
    QQuickAnchorLine right() const;
    QQuickAnchorLine horizontalCenter() const;
    QQuickAnchorLine top() const;
    QQuickAnchorLine bottom() const;
    QQuickAnchorLine verticalCenter() const;
    QQuickAnchorLine baseline() const;

public slots:
    void update();

signals:
    /*!
        This signal is emitted when childrenRect changes to \a rect.
    */
    void childrenRectChanged(const QRectF &rect) { emitSignal(&QQuickItem::childrenRectChanged, rect); }
    /*!
        This signal is emitted when baselineOffset changes to \a offset.
    */
    void baselineOffsetChanged(qreal offset) { emitSignal(&QQuickItem::baselineOffsetChanged, offset); }
    /*!
        This signal is emitted when the item changes to the state \a state.
    */
    void stateChanged(const QString &state) { emitSignal(&QQuickItem::stateChanged, state); }
    /*!
        This signal is emitted when the focus property changes to \a focus.
    */
    void focusChanged(bool focus) { emitSignal(&QQuickItem::focusChanged, focus); }
    /*!
        This signal is emitted when the item gains or loses active focus; \a focus is the new value.
    */
    void activeFocusChanged(bool focus) { emitSignal(&QQuickItem::activeFocusChanged, focus); }
    /*!
        This signal is emitted when activeFocusOnTab changes to \a focus.
    */
    void activeFocusOnTabChanged(bool focus) { emitSignal(&QQuickItem::activeFocusOnTabChanged, focus); }
    /*!
        This signal is emitted when the visual parent changes to \a parent.
    */
    void parentChanged(QQuickItem *parent) { emitSignal(&QQuickItem::parentChanged, parent); }
    /*!
        This signal is emitted when the transform origin changes to \a origin.
    */
    void transformOriginChanged(QQuickItem::TransformOrigin origin) {
        emitSignal(&QQuickItem::transformOriginChanged, origin);
    }
    /*!
        This signal is emitted when smooth changes to \a smooth.
    */
    void smoothChanged(bool smooth) { emitSignal(&QQuickItem::smoothChanged, smooth); }
    /*!
        This signal is emitted when antialiasing changes to \a antialiasing.
    */
    void antialiasingChanged(bool antialiasing) { emitSignal(&QQuickItem::antialiasingChanged, antialiasing); }
    /*!
        This signal is emitted when clip changes to \a clip.
    */
    void clipChanged(bool clip) { emitSignal(&QQuickItem::clipChanged, clip); }
    /*!
        This signal is emitted when the item moves into the window \a window, which is null when it leaves its
        window.
    */
    void windowChanged(QQuickWindow *window) { emitSignal(&QQuickItem::windowChanged, window); }
    /*!
        This signal is emitted when the visual children change.
    */
    void childrenChanged() { emitSignal(&QQuickItem::childrenChanged); }
    /*!
        This signal is emitted when the opacity changes.
    */
    void opacityChanged() { emitSignal(&QQuickItem::opacityChanged); }
    /*!
        This signal is emitted when the item is enabled or disabled, by itself or by an ancestor.
    */
    void enabledChanged() { emitSignal(&QQuickItem::enabledChanged); }
    /*!
        This signal is emitted when the item shows or hides, by itself or by an ancestor.
    */
    void visibleChanged() { emitSignal(&QQuickItem::visibleChanged); }
    /*!
        This signal is emitted when the rotation changes.
    */
    void rotationChanged() { emitSignal(&QQuickItem::rotationChanged); }
    /*!
        This signal is emitted when the scale changes.
    */
    void scaleChanged() { emitSignal(&QQuickItem::scaleChanged); }
    /*!
        This signal is emitted when x changes.
    */
    void xChanged() { emitSignal(&QQuickItem::xChanged); }
    /*!
        This signal is emitted when y changes.
    */
    void yChanged() { emitSignal(&QQuickItem::yChanged); }
    /*!
        This signal is emitted when the width changes.
    */
    void widthChanged() { emitSignal(&QQuickItem::widthChanged); }
    /*!
        This signal is emitted when the height changes.
    */
    void heightChanged() { emitSignal(&QQuickItem::heightChanged); }
    /*!
        This signal is emitted when z changes.
    */
    void zChanged() { emitSignal(&QQuickItem::zChanged); }
    /*!
        This signal is emitted when the implicit width changes.
    */
    void implicitWidthChanged() { emitSignal(&QQuickItem::implicitWidthChanged); }
    /*!
        This signal is emitted when the implicit height changes.
    */
    void implicitHeightChanged() { emitSignal(&QQuickItem::implicitHeightChanged); }

protected:
    bool event(QEvent *event) override;

    bool isComponentComplete() const;
    virtual void itemChange(ItemChange change, const ItemChangeData &value);
    virtual void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry);

    void setImplicitSize(qreal width, qreal height);
    bool widthValid() const;
    bool heightValid() const;

    void classBegin() override;
    void componentComplete() override;

    virtual void keyPressEvent(QKeyEvent *event);
    virtual void keyReleaseEvent(QKeyEvent *event);
    virtual void inputMethodEvent(QInputMethodEvent *event);
    virtual void focusInEvent(QFocusEvent *event);
    virtual void focusOutEvent(QFocusEvent *event);
    virtual void mousePressEvent(QMouseEvent *event);
    virtual void mouseMoveEvent(QMouseEvent *event);
    virtual void mouseReleaseEvent(QMouseEvent *event);
    virtual void mouseDoubleClickEvent(QMouseEvent *event);
    virtual void mouseUngrabEvent();
    virtual void touchUngrabEvent();
    virtual void wheelEvent(QWheelEvent *event);
    virtual void touchEvent(QTouchEvent *event);
    virtual void hoverEnterEvent(QHoverEvent *event);
    virtual void hoverMoveEvent(QHoverEvent *event);
    virtual void hoverLeaveEvent(QHoverEvent *event);
    virtual bool childMouseEventFilter(QQuickItem *item, QEvent *event);

    virtual QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data);
    virtual void releaseResources();
    virtual void updatePolish();

private:
    friend class QQuickItemPrivate;
    friend class QQuickWindow;
    friend class QQuickWindowPrivate;
    std::unique_ptr<QQuickItemPrivate> d;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QQuickItem::Flags)

class QQuickTransform : public QObject {
    Q_OBJECT

public:
    explicit QQuickTransform(QObject *parent = nullptr);
    ~QQuickTransform() override;

    void appendToItem(QQuickItem *item);
    void prependToItem(QQuickItem *item);

    virtual void applyTo(QMatrix4x4 *matrix) const = 0;

protected slots:
    void update();

private:
    friend class QQuickItem;
    friend class QQuickItemPrivate;
    QList<QQuickItem *> m_items;
};
