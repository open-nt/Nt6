// MIT License - see LICENSE
#pragma once

#include "qqmlmodels_p.h"
#include "qquickpath_p.h"

#include <QtCore/qelapsedtimer.h>
#include <QtCore/qhash.h>
#include <QtCore/qpointer.h>
#include <QtCore/qtimer.h>
#include <QtCore/qvariant.h>
#include <QtQuick/qquickitem.h>

class QQuickPathView;

// PathView.view, PathView.isCurrentItem, PathView.onPath and the values of the path's PathAttributes, on each
// delegate of a PathView.
class QQuickPathViewAttached : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQuickPathView *view READ view CONSTANT)
    Q_PROPERTY(bool isCurrentItem READ isCurrentItem NOTIFY currentItemChanged)
    Q_PROPERTY(bool onPath READ isOnPath NOTIFY pathChanged)

public:
    explicit QQuickPathViewAttached(QObject *parent);
    ~QQuickPathViewAttached() override;

    QQuickPathView *view() const { return m_view; }
    void setView(QQuickPathView *view) { m_view = view; }
    bool isCurrentItem() const { return m_isCurrent; }
    void setIsCurrentItem(bool current);
    bool isOnPath() const { return m_onPath; }
    void setOnPath(bool onPath);

    // The value of the attribute `name` at the delegate's place, which QML reads as PathView.<name>.
    QVariant value(const QString &name) const { return m_values.value(name); }
    void setValue(const QString &name, qreal value);

signals:
    void currentItemChanged() { emitSignal(&QQuickPathViewAttached::currentItemChanged); }
    void pathChanged() { emitSignal(&QQuickPathViewAttached::pathChanged); }

private:
    QPointer<QQuickPathView> m_view;
    QHash<QString, QVariant> m_values;
    bool m_isCurrent = false;
    bool m_onPath = false;
};

// PathView: shows the entries of a model through a delegate, placed along a path, and moves them along it when
// dragged, flicked or when the current index changes.
class QQuickPathView : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QVariant model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(QQuickPath *path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(QQmlComponent *delegate READ delegate WRITE setDelegate NOTIFY delegateChanged)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged)
    Q_PROPERTY(QQuickItem *currentItem READ currentItem NOTIFY currentItemChanged)
    Q_PROPERTY(qreal offset READ offset WRITE setOffset NOTIFY offsetChanged)
    Q_PROPERTY(QQmlComponent *highlight READ highlight WRITE setHighlight NOTIFY highlightChanged)
    Q_PROPERTY(QQuickItem *highlightItem READ highlightItem NOTIFY highlightItemChanged)
    Q_PROPERTY(qreal preferredHighlightBegin READ preferredHighlightBegin WRITE setPreferredHighlightBegin NOTIFY
                   preferredHighlightBeginChanged)
    Q_PROPERTY(qreal preferredHighlightEnd READ preferredHighlightEnd WRITE setPreferredHighlightEnd NOTIFY
                   preferredHighlightEndChanged)
    Q_PROPERTY(HighlightRangeMode highlightRangeMode READ highlightRangeMode WRITE setHighlightRangeMode NOTIFY
                   highlightRangeModeChanged)
    Q_PROPERTY(int highlightMoveDuration READ highlightMoveDuration WRITE setHighlightMoveDuration NOTIFY
                   highlightMoveDurationChanged)
    Q_PROPERTY(qreal dragMargin READ dragMargin WRITE setDragMargin NOTIFY dragMarginChanged)
    Q_PROPERTY(qreal maximumFlickVelocity READ maximumFlickVelocity WRITE setMaximumFlickVelocity NOTIFY
                   maximumFlickVelocityChanged)
    Q_PROPERTY(
        qreal flickDeceleration READ flickDeceleration WRITE setFlickDeceleration NOTIFY flickDecelerationChanged)
    Q_PROPERTY(bool interactive READ isInteractive WRITE setInteractive NOTIFY interactiveChanged)
    Q_PROPERTY(bool moving READ isMoving NOTIFY movingChanged)
    Q_PROPERTY(bool flicking READ isFlicking NOTIFY flickingChanged)
    Q_PROPERTY(bool dragging READ isDragging NOTIFY draggingChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int pathItemCount READ pathItemCount WRITE setPathItemCount RESET resetPathItemCount NOTIFY
                   pathItemCountChanged)
    Q_PROPERTY(SnapMode snapMode READ snapMode WRITE setSnapMode NOTIFY snapModeChanged)
    Q_PROPERTY(MovementDirection movementDirection READ movementDirection WRITE setMovementDirection NOTIFY
                   movementDirectionChanged)
    Q_PROPERTY(int cacheItemCount READ cacheItemCount WRITE setCacheItemCount NOTIFY cacheItemCountChanged)

public:
    enum HighlightRangeMode { NoHighlightRange, ApplyRange, StrictlyEnforceRange };
    Q_ENUM(HighlightRangeMode)
    enum SnapMode { NoSnap, SnapToItem, SnapOneItem };
    Q_ENUM(SnapMode)
    enum MovementDirection { Shortest, Negative, Positive };
    Q_ENUM(MovementDirection)
    enum PositionMode { Beginning, Center, End, Visible, Contain, SnapPosition };
    Q_ENUM(PositionMode)

    explicit QQuickPathView(QQuickItem *parent = nullptr);
    ~QQuickPathView() override;

    QVariant model() const { return m_model; }
    void setModel(const QVariant &model);
    QQuickPath *path() const { return m_path; }
    void setPath(QQuickPath *path);
    QQmlComponent *delegate() const { return m_delegate; }
    void setDelegate(QQmlComponent *delegate);
    int currentIndex() const { return m_currentIndex; }
    void setCurrentIndex(int index);
    QQuickItem *currentItem() const;
    qreal offset() const { return m_offset; }
    void setOffset(qreal offset);
    QQmlComponent *highlight() const { return m_highlight; }
    void setHighlight(QQmlComponent *highlight);
    QQuickItem *highlightItem() const { return m_highlightItem; }
    qreal preferredHighlightBegin() const { return m_highlightBegin; }
    void setPreferredHighlightBegin(qreal begin);
    qreal preferredHighlightEnd() const { return m_highlightEnd; }
    void setPreferredHighlightEnd(qreal end);
    HighlightRangeMode highlightRangeMode() const { return m_rangeMode; }
    void setHighlightRangeMode(HighlightRangeMode mode);
    int highlightMoveDuration() const { return m_highlightMoveDuration; }
    void setHighlightMoveDuration(int duration);
    qreal dragMargin() const { return m_dragMargin; }
    void setDragMargin(qreal margin);
    qreal maximumFlickVelocity() const { return m_maximumFlickVelocity; }
    void setMaximumFlickVelocity(qreal velocity);
    qreal flickDeceleration() const { return m_flickDeceleration; }
    void setFlickDeceleration(qreal deceleration);
    bool isInteractive() const { return m_interactive; }
    void setInteractive(bool interactive);
    bool isMoving() const { return m_moving; }
    bool isFlicking() const { return m_flicking; }
    bool isDragging() const { return m_dragging; }
    int count() const { return m_count; }
    int pathItemCount() const { return m_pathItemCount; }
    void setPathItemCount(int count);
    void resetPathItemCount();
    SnapMode snapMode() const { return m_snapMode; }
    void setSnapMode(SnapMode mode);
    MovementDirection movementDirection() const { return m_movementDirection; }
    void setMovementDirection(MovementDirection direction);
    int cacheItemCount() const { return m_cacheItemCount; }
    void setCacheItemCount(int count);

    Q_INVOKABLE void incrementCurrentIndex();
    Q_INVOKABLE void decrementCurrentIndex();
    Q_INVOKABLE void positionViewAtIndex(int index, int mode);
    Q_INVOKABLE int indexAt(qreal x, qreal y) const;
    Q_INVOKABLE QQuickItem *itemAt(qreal x, qreal y) const;
    Q_INVOKABLE QQuickItem *itemAtIndex(int index) const;

    static QQuickPathViewAttached *qmlAttachedProperties(QObject *object);

signals:
    void modelChanged() { emitSignal(&QQuickPathView::modelChanged); }
    void pathChanged() { emitSignal(&QQuickPathView::pathChanged); }
    void delegateChanged() { emitSignal(&QQuickPathView::delegateChanged); }
    void currentIndexChanged() { emitSignal(&QQuickPathView::currentIndexChanged); }
    void currentItemChanged() { emitSignal(&QQuickPathView::currentItemChanged); }
    void offsetChanged() { emitSignal(&QQuickPathView::offsetChanged); }
    void highlightChanged() { emitSignal(&QQuickPathView::highlightChanged); }
    void highlightItemChanged() { emitSignal(&QQuickPathView::highlightItemChanged); }
    void preferredHighlightBeginChanged() { emitSignal(&QQuickPathView::preferredHighlightBeginChanged); }
    void preferredHighlightEndChanged() { emitSignal(&QQuickPathView::preferredHighlightEndChanged); }
    void highlightRangeModeChanged() { emitSignal(&QQuickPathView::highlightRangeModeChanged); }
    void highlightMoveDurationChanged() { emitSignal(&QQuickPathView::highlightMoveDurationChanged); }
    void dragMarginChanged() { emitSignal(&QQuickPathView::dragMarginChanged); }
    void maximumFlickVelocityChanged() { emitSignal(&QQuickPathView::maximumFlickVelocityChanged); }
    void flickDecelerationChanged() { emitSignal(&QQuickPathView::flickDecelerationChanged); }
    void interactiveChanged() { emitSignal(&QQuickPathView::interactiveChanged); }
    void movingChanged() { emitSignal(&QQuickPathView::movingChanged); }
    void flickingChanged() { emitSignal(&QQuickPathView::flickingChanged); }
    void draggingChanged() { emitSignal(&QQuickPathView::draggingChanged); }
    void countChanged() { emitSignal(&QQuickPathView::countChanged); }
    void pathItemCountChanged() { emitSignal(&QQuickPathView::pathItemCountChanged); }
    void snapModeChanged() { emitSignal(&QQuickPathView::snapModeChanged); }
    void movementDirectionChanged() { emitSignal(&QQuickPathView::movementDirectionChanged); }
    void cacheItemCountChanged() { emitSignal(&QQuickPathView::cacheItemCountChanged); }
    void movementStarted() { emitSignal(&QQuickPathView::movementStarted); }
    void movementEnded() { emitSignal(&QQuickPathView::movementEnded); }
    void flickStarted() { emitSignal(&QQuickPathView::flickStarted); }
    void flickEnded() { emitSignal(&QQuickPathView::flickEnded); }
    void dragStarted() { emitSignal(&QQuickPathView::dragStarted); }
    void dragEnded() { emitSignal(&QQuickPathView::dragEnded); }

protected:
    void componentComplete() override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;
    bool childMouseEventFilter(QQuickItem *item, QEvent *event) override;

private:
    struct Delegate {
        QPointer<QQuickItem> item;
        bool owned = true; // false for the items of an ObjectModel, which go back to it
    };
    // A point of the path, sampled for finding where on the path the mouse is.
    struct Sample {
        QPointF point;
        qreal percent;
    };
    // How the view moves when it animates its offset.
    enum class Motion { None, Highlight, Snap, Flick };

    // The model
    void connectItemModel();
    QQmlComponent *effectiveDelegate() const;
    int modelCount() const;
    void modelReset();
    void rowsInserted(int first, int last);
    void rowsRemoved(int first, int last);
    void dataChanged(int first, int last);

    // The delegates
    Delegate *delegateFor(int index, bool create);
    void releaseItem(int index);
    void releaseAll();
    void flushDisposed();
    QQuickPathViewAttached *attachedFor(QQuickItem *item) const;
    void createHighlight();

    // The path
    void updatePathData();
    int effectivePathItemCount() const;
    // Where item `index` is, from 0 to 1 of the places on the path (1 or more: not on the path).
    qreal itemFraction(int index) const;
    qreal fractionToPercent(qreal fraction) const;
    qreal percentToFraction(qreal percent) const;
    qreal attributeValue(const QString &name, qreal percent) const;
    // The percent of the path nearest `point`, and how far the path is from it.
    qreal nearestPercent(const QPointF &point, qreal *distance) const;
    qreal highlightShift() const;

    // Layout and movement
    void requestLayout();
    void layout();
    void updateCurrent(int oldIndex);
    // The offset at which `index` is at the highlight's place.
    qreal offsetForIndex(int index) const;
    qreal wrapOffset(qreal offset) const;
    void setOffsetInternal(qreal offset);
    void animateOffsetTo(qreal target, int duration, Motion motion);
    void stopAnimation();
    void animationTick();
    void finishMotion();
    bool snaps() const;
    void setMoving(bool moving);
    void setFlicking(bool flicking);
    void setDragging(bool dragging);

    // Dragging
    qint64 eventTime(const QInputEvent *event) const;
    bool acceptsPressAt(const QPointF &pos) const;
    void handlePress(const QMouseEvent *event);
    bool handleMove(const QMouseEvent *event);
    void handleRelease(const QMouseEvent *event);
    void endDrag();

    QVariant m_model;
    QtQuickPrivate::ModelAdaptor m_adaptor;
    QPointer<QQmlObjectModel> m_objectModel;
    QPointer<QQmlDelegateModel> m_delegateModel;
    QList<QMetaObject::Connection> m_modelConnections;
    QList<QMetaObject::Connection> m_wrapperConnections;
    QPointer<QQuickPath> m_path;
    QPointer<QQmlComponent> m_delegate;
    QPointer<QQmlComponent> m_highlight;
    QPointer<QQuickItem> m_highlightItem;
    QHash<int, Delegate> m_items;
    QList<QPointer<QQuickItem>> m_disposed;
    QPointer<QQuickItem> m_currentItem;

    // The path, as PathView reads it: its attributes, where its PathPercents put the items, and samples of it.
    QStringList m_attributeNames;
    QHash<QString, QList<QPointF>> m_attributes; // per name: (percent, value), by percent
    QList<QPointF> m_percents;                   // (item fraction, path percent), by fraction
    QList<Sample> m_samples;
    qreal m_pathLength = 0;
    bool m_pathClosed = false;

    int m_count = 0;
    int m_currentIndex = -1;
    int m_pathItemCount = -1;
    int m_cacheItemCount = 0;
    int m_highlightMoveDuration = 300;
    qreal m_offset = 0;
    qreal m_highlightBegin = 0;
    qreal m_highlightEnd = 0;
    qreal m_dragMargin = 0;
    qreal m_maximumFlickVelocity = 2500;
    qreal m_flickDeceleration = 100;
    HighlightRangeMode m_rangeMode = StrictlyEnforceRange;
    SnapMode m_snapMode = NoSnap;
    MovementDirection m_movementDirection = Shortest;
    bool m_interactive = true;
    bool m_moving = false;
    bool m_flicking = false;
    bool m_dragging = false;
    bool m_currentIndexSet = false;
    bool m_layoutPending = false;
    bool m_inLayout = false;

    // The animation of the offset.
    QTimer m_timer;
    QElapsedTimer m_animationClock;
    qreal m_animationFrom = 0;
    qreal m_animationTo = 0;
    int m_animationDuration = 0;
    Motion m_motion = Motion::None;

    // The mouse.
    struct OffsetSample {
        qreal offset; // unwrapped
        qint64 time;
    };
    QElapsedTimer m_clock;
    QList<OffsetSample> m_offsetSamples;
    QPointF m_pressPos;
    qreal m_pressFraction = 0;
    qreal m_pressOffset = 0;
    qreal m_dragOffset = 0; // the offset as the drag moved it, unwrapped
    bool m_pressed = false;
};
