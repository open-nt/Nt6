// MIT License - see LICENSE
#pragma once

#include <QtCore/qabstractanimation.h>
#include <QtCore/qelapsedtimer.h>
#include <QtCore/qlist.h>
#include <QtCore/qpointer.h>
#include <QtQml/qqmllist.h>
#include <QtQuick/qquickitem.h>

class QQuickFlickable;

// Flickable.visibleArea: the part of the content that the view shows, as fractions of the content's size.
class QQuickFlickableVisibleArea : public QObject {
    Q_OBJECT
    Q_PROPERTY(qreal xPosition READ xPosition NOTIFY xPositionChanged)
    Q_PROPERTY(qreal yPosition READ yPosition NOTIFY yPositionChanged)
    Q_PROPERTY(qreal widthRatio READ widthRatio NOTIFY widthRatioChanged)
    Q_PROPERTY(qreal heightRatio READ heightRatio NOTIFY heightRatioChanged)

public:
    explicit QQuickFlickableVisibleArea(QQuickFlickable *parent);

    qreal xPosition() const { return m_xPosition; }
    qreal yPosition() const { return m_yPosition; }
    qreal widthRatio() const { return m_widthRatio; }
    qreal heightRatio() const { return m_heightRatio; }

    void update();

signals:
    void xPositionChanged(qreal xPosition) { emitSignal(&QQuickFlickableVisibleArea::xPositionChanged, xPosition); }
    void yPositionChanged(qreal yPosition) { emitSignal(&QQuickFlickableVisibleArea::yPositionChanged, yPosition); }
    void widthRatioChanged(qreal widthRatio) { emitSignal(&QQuickFlickableVisibleArea::widthRatioChanged, widthRatio); }
    void heightRatioChanged(qreal heightRatio) {
        emitSignal(&QQuickFlickableVisibleArea::heightRatioChanged, heightRatio);
    }

private:
    QQuickFlickable *m_flickable;
    qreal m_xPosition = 0;
    qreal m_yPosition = 0;
    qreal m_widthRatio = 0;
    qreal m_heightRatio = 0;
};

// Flickable: a surface larger than the item, moved by dragging, flicking and the wheel. Its children go into
// contentItem, which it moves by contentX and contentY.
class QQuickFlickable : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(qreal contentWidth READ contentWidth WRITE setContentWidth NOTIFY contentWidthChanged)
    Q_PROPERTY(qreal contentHeight READ contentHeight WRITE setContentHeight NOTIFY contentHeightChanged)
    Q_PROPERTY(qreal contentX READ contentX WRITE setContentX NOTIFY contentXChanged)
    Q_PROPERTY(qreal contentY READ contentY WRITE setContentY NOTIFY contentYChanged)
    Q_PROPERTY(QQuickItem *contentItem READ contentItem CONSTANT)
    Q_PROPERTY(qreal topMargin READ topMargin WRITE setTopMargin NOTIFY topMarginChanged)
    Q_PROPERTY(qreal bottomMargin READ bottomMargin WRITE setBottomMargin NOTIFY bottomMarginChanged)
    Q_PROPERTY(qreal leftMargin READ leftMargin WRITE setLeftMargin NOTIFY leftMarginChanged)
    Q_PROPERTY(qreal rightMargin READ rightMargin WRITE setRightMargin NOTIFY rightMarginChanged)
    Q_PROPERTY(qreal originX READ originX NOTIFY originXChanged)
    Q_PROPERTY(qreal originY READ originY NOTIFY originYChanged)
    Q_PROPERTY(qreal horizontalVelocity READ horizontalVelocity NOTIFY horizontalVelocityChanged)
    Q_PROPERTY(qreal verticalVelocity READ verticalVelocity NOTIFY verticalVelocityChanged)
    Q_PROPERTY(BoundsBehavior boundsBehavior READ boundsBehavior WRITE setBoundsBehavior NOTIFY boundsBehaviorChanged)
    Q_PROPERTY(qreal maximumFlickVelocity READ maximumFlickVelocity WRITE setMaximumFlickVelocity NOTIFY
                   maximumFlickVelocityChanged)
    Q_PROPERTY(
        qreal flickDeceleration READ flickDeceleration WRITE setFlickDeceleration NOTIFY flickDecelerationChanged)
    Q_PROPERTY(bool moving READ isMoving NOTIFY movingChanged)
    Q_PROPERTY(bool movingHorizontally READ isMovingHorizontally NOTIFY movingHorizontallyChanged)
    Q_PROPERTY(bool movingVertically READ isMovingVertically NOTIFY movingVerticallyChanged)
    Q_PROPERTY(bool flicking READ isFlicking NOTIFY flickingChanged)
    Q_PROPERTY(bool flickingHorizontally READ isFlickingHorizontally NOTIFY flickingHorizontallyChanged)
    Q_PROPERTY(bool flickingVertically READ isFlickingVertically NOTIFY flickingVerticallyChanged)
    Q_PROPERTY(bool dragging READ isDragging NOTIFY draggingChanged)
    Q_PROPERTY(bool draggingHorizontally READ isDraggingHorizontally NOTIFY draggingHorizontallyChanged)
    Q_PROPERTY(bool draggingVertically READ isDraggingVertically NOTIFY draggingVerticallyChanged)
    Q_PROPERTY(FlickableDirection flickableDirection READ flickableDirection WRITE setFlickableDirection NOTIFY
                   flickableDirectionChanged)
    Q_PROPERTY(bool interactive READ isInteractive WRITE setInteractive NOTIFY interactiveChanged)
    Q_PROPERTY(bool atXBeginning READ isAtXBeginning NOTIFY atXBeginningChanged)
    Q_PROPERTY(bool atXEnd READ isAtXEnd NOTIFY atXEndChanged)
    Q_PROPERTY(bool atYBeginning READ isAtYBeginning NOTIFY atYBeginningChanged)
    Q_PROPERTY(bool atYEnd READ isAtYEnd NOTIFY atYEndChanged)
    Q_PROPERTY(QQuickFlickableVisibleArea *visibleArea READ visibleArea CONSTANT)
    Q_PROPERTY(QQmlListProperty<QObject> flickableData READ flickableData)
    Q_PROPERTY(QQmlListProperty<QQuickItem> flickableChildren READ flickableChildren)
    Q_CLASSINFO("DefaultProperty", "flickableData")

public:
    enum FlickableDirection {
        AutoFlickDirection = 0x0,
        HorizontalFlick = 0x1,
        VerticalFlick = 0x2,
        HorizontalAndVerticalFlick = 0x3,
        AutoFlickIfNeeded = 0xc
    };
    Q_ENUM(FlickableDirection)
    enum BoundsBehavior {
        StopAtBounds = 0x0,
        DragOverBounds = 0x1,
        OvershootBounds = 0x2,
        DragAndOvershootBounds = DragOverBounds | OvershootBounds
    };
    Q_ENUM(BoundsBehavior)

    explicit QQuickFlickable(QQuickItem *parent = nullptr);
    ~QQuickFlickable() override;

    QQuickItem *contentItem() const { return m_contentItem; }
    qreal contentWidth() const { return m_contentWidth; }
    void setContentWidth(qreal width);
    qreal contentHeight() const { return m_contentHeight; }
    void setContentHeight(qreal height);
    qreal contentX() const { return m_x.pos; }
    void setContentX(qreal x);
    qreal contentY() const { return m_y.pos; }
    void setContentY(qreal y);
    qreal topMargin() const { return m_topMargin; }
    void setTopMargin(qreal margin);
    qreal bottomMargin() const { return m_bottomMargin; }
    void setBottomMargin(qreal margin);
    qreal leftMargin() const { return m_leftMargin; }
    void setLeftMargin(qreal margin);
    qreal rightMargin() const { return m_rightMargin; }
    void setRightMargin(qreal margin);
    qreal originX() const { return m_originX; }
    qreal originY() const { return m_originY; }
    qreal horizontalVelocity() const { return m_x.velocity; }
    qreal verticalVelocity() const { return m_y.velocity; }
    BoundsBehavior boundsBehavior() const { return m_boundsBehavior; }
    void setBoundsBehavior(BoundsBehavior behavior);
    qreal maximumFlickVelocity() const { return m_maximumFlickVelocity; }
    void setMaximumFlickVelocity(qreal velocity);
    qreal flickDeceleration() const { return m_flickDeceleration; }
    void setFlickDeceleration(qreal deceleration);
    bool isMoving() const { return isMovingHorizontally() || isMovingVertically(); }
    bool isMovingHorizontally() const { return m_movingHorizontally; }
    bool isMovingVertically() const { return m_movingVertically; }
    bool isFlicking() const { return isFlickingHorizontally() || isFlickingVertically(); }
    bool isFlickingHorizontally() const { return m_flickingHorizontally; }
    bool isFlickingVertically() const { return m_flickingVertically; }
    bool isDragging() const { return isDraggingHorizontally() || isDraggingVertically(); }
    bool isDraggingHorizontally() const { return m_draggingHorizontally; }
    bool isDraggingVertically() const { return m_draggingVertically; }
    FlickableDirection flickableDirection() const { return m_direction; }
    void setFlickableDirection(FlickableDirection direction);
    bool isInteractive() const { return m_interactive; }
    void setInteractive(bool interactive);
    bool isAtXBeginning() const;
    bool isAtXEnd() const;
    bool isAtYBeginning() const;
    bool isAtYEnd() const;
    QQuickFlickableVisibleArea *visibleArea() const { return m_visibleArea; }
    QQmlListProperty<QObject> flickableData();
    QQmlListProperty<QQuickItem> flickableChildren();

    // The content's size for the bounds: contentWidth and contentHeight, or the view's size when they are -1.
    qreal effectiveContentWidth() const;
    qreal effectiveContentHeight() const;
    // The smallest and largest contentX and contentY that the content rests at.
    qreal minXExtent() const;
    qreal maxXExtent() const;
    qreal minYExtent() const;
    qreal maxYExtent() const;

    Q_INVOKABLE void resizeContent(qreal width, qreal height, QPointF center);
    Q_INVOKABLE void returnToBounds();
    Q_INVOKABLE void flick(qreal xVelocity, qreal yVelocity);
    Q_INVOKABLE void cancelFlick();

signals:
    void contentWidthChanged() { emitSignal(&QQuickFlickable::contentWidthChanged); }
    void contentHeightChanged() { emitSignal(&QQuickFlickable::contentHeightChanged); }
    void contentXChanged() { emitSignal(&QQuickFlickable::contentXChanged); }
    void contentYChanged() { emitSignal(&QQuickFlickable::contentYChanged); }
    void topMarginChanged() { emitSignal(&QQuickFlickable::topMarginChanged); }
    void bottomMarginChanged() { emitSignal(&QQuickFlickable::bottomMarginChanged); }
    void leftMarginChanged() { emitSignal(&QQuickFlickable::leftMarginChanged); }
    void rightMarginChanged() { emitSignal(&QQuickFlickable::rightMarginChanged); }
    void originXChanged() { emitSignal(&QQuickFlickable::originXChanged); }
    void originYChanged() { emitSignal(&QQuickFlickable::originYChanged); }
    void horizontalVelocityChanged() { emitSignal(&QQuickFlickable::horizontalVelocityChanged); }
    void verticalVelocityChanged() { emitSignal(&QQuickFlickable::verticalVelocityChanged); }
    void boundsBehaviorChanged() { emitSignal(&QQuickFlickable::boundsBehaviorChanged); }
    void maximumFlickVelocityChanged() { emitSignal(&QQuickFlickable::maximumFlickVelocityChanged); }
    void flickDecelerationChanged() { emitSignal(&QQuickFlickable::flickDecelerationChanged); }
    void movingChanged() { emitSignal(&QQuickFlickable::movingChanged); }
    void movingHorizontallyChanged() { emitSignal(&QQuickFlickable::movingHorizontallyChanged); }
    void movingVerticallyChanged() { emitSignal(&QQuickFlickable::movingVerticallyChanged); }
    void flickingChanged() { emitSignal(&QQuickFlickable::flickingChanged); }
    void flickingHorizontallyChanged() { emitSignal(&QQuickFlickable::flickingHorizontallyChanged); }
    void flickingVerticallyChanged() { emitSignal(&QQuickFlickable::flickingVerticallyChanged); }
    void draggingChanged() { emitSignal(&QQuickFlickable::draggingChanged); }
    void draggingHorizontallyChanged() { emitSignal(&QQuickFlickable::draggingHorizontallyChanged); }
    void draggingVerticallyChanged() { emitSignal(&QQuickFlickable::draggingVerticallyChanged); }
    void flickableDirectionChanged() { emitSignal(&QQuickFlickable::flickableDirectionChanged); }
    void interactiveChanged() { emitSignal(&QQuickFlickable::interactiveChanged); }
    void atXBeginningChanged() { emitSignal(&QQuickFlickable::atXBeginningChanged); }
    void atXEndChanged() { emitSignal(&QQuickFlickable::atXEndChanged); }
    void atYBeginningChanged() { emitSignal(&QQuickFlickable::atYBeginningChanged); }
    void atYEndChanged() { emitSignal(&QQuickFlickable::atYEndChanged); }
    void movementStarted() { emitSignal(&QQuickFlickable::movementStarted); }
    void movementEnded() { emitSignal(&QQuickFlickable::movementEnded); }
    void flickStarted() { emitSignal(&QQuickFlickable::flickStarted); }
    void flickEnded() { emitSignal(&QQuickFlickable::flickEnded); }
    void dragStarted() { emitSignal(&QQuickFlickable::dragStarted); }
    void dragEnded() { emitSignal(&QQuickFlickable::dragEnded); }

protected:
    void componentComplete() override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;
    void wheelEvent(QWheelEvent *event) override;
    bool childMouseEventFilter(QQuickItem *item, QEvent *event) override;

    // Called after contentX or contentY changes, and after the view's size or the content's size changes;
    // views make and drop their delegates here.
    virtual void viewportMoved();
    // Sets where the content starts; views with a header start above 0.
    void setOrigin(qreal x, qreal y);
    // Moves the content and everything that tracks its position (a drag, a flick) by (dx, dy) without a visible
    // jump: for views that move all their items by the same amount.
    void shiftContent(qreal dx, qreal dy);
    bool canFlickHorizontally() const;
    bool canFlickVertically() const;

private:
    friend class QQuickFlickableTicker;

    struct Axis {
        enum Phase { Idle, Flick, Rebound };
        qreal pos = 0;
        qreal velocity = 0;
        Phase phase = Idle;
        qreal reboundFrom = 0;
        qreal reboundTo = 0;
        qreal reboundStart = 0; // ms on the ticker's clock
        qreal pressPos = 0;     // where the press was, in the item
        qreal pressContent = 0; // the content position when the drag started
        bool dragging = false;
        struct Sample {
            qreal pos;
            qint64 time;
        };
        QList<Sample> samples;
    };

    void applyPosition(bool horizontal, qreal pos);
    void updateContentItemGeometry();
    void updateAtBounds();
    void updateMovingState();
    qint64 eventTime(const QInputEvent *event) const;
    void handlePress(const QMouseEvent *event);
    bool handleMove(const QMouseEvent *event);
    void handleRelease(const QMouseEvent *event);
    void endDrag(bool cancelled);
    qreal dragTo(const Axis &axis, qreal delta, qreal min, qreal max) const;
    qreal releaseVelocity(const Axis &axis, qint64 now) const;
    void startFlick(Axis &axis, qreal velocity);
    void startRebound(Axis &axis, qreal min, qreal max);
    void ensureTicker();
    void tick(qint64 ms);
    bool tickAxis(Axis &axis, bool horizontal, qreal dt, qint64 now);

    static void dataAppend(QQmlListProperty<QObject> *prop, QObject *object);
    static qsizetype dataCount(QQmlListProperty<QObject> *prop);
    static QObject *dataAt(QQmlListProperty<QObject> *prop, qsizetype index);
    static void dataClear(QQmlListProperty<QObject> *prop);
    static qsizetype childrenCount(QQmlListProperty<QQuickItem> *prop);
    static QQuickItem *childrenAt(QQmlListProperty<QQuickItem> *prop, qsizetype index);

    QQuickItem *m_contentItem = nullptr;
    QQuickFlickableVisibleArea *m_visibleArea = nullptr;
    QAbstractAnimation *m_ticker = nullptr;
    QElapsedTimer m_clock;
    qint64 m_lastTick = 0;
    Axis m_x;
    Axis m_y;
    qreal m_contentWidth = -1;
    qreal m_contentHeight = -1;
    qreal m_topMargin = 0;
    qreal m_bottomMargin = 0;
    qreal m_leftMargin = 0;
    qreal m_rightMargin = 0;
    qreal m_originX = 0;
    qreal m_originY = 0;
    qreal m_maximumFlickVelocity = 2500;
    qreal m_flickDeceleration = 1500;
    BoundsBehavior m_boundsBehavior = DragAndOvershootBounds;
    FlickableDirection m_direction = AutoFlickDirection;
    bool m_interactive = true;
    bool m_pressed = false;
    bool m_movingHorizontally = false;
    bool m_movingVertically = false;
    bool m_flickingHorizontally = false;
    bool m_flickingVertically = false;
    bool m_draggingHorizontally = false;
    bool m_draggingVertically = false;
    bool m_atXBeginning = true;
    bool m_atXEnd = true;
    bool m_atYBeginning = true;
    bool m_atYEnd = true;
    bool m_inViewportMoved = false;
};
