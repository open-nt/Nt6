// MIT License - see LICENSE
#pragma once

#include "qquickcontrol_p.h"
#include "qquickflickable_p.h"

class QQuickScrollBar;
class QQuickScrollIndicator;

// The common part of ScrollBar and ScrollIndicator: a size and a position along one axis.
class QQuickScrollIndicator : public QQuickControl {
    Q_OBJECT
    Q_PROPERTY(qreal size READ size WRITE setSize NOTIFY sizeChanged)
    Q_PROPERTY(qreal position READ position WRITE setPosition NOTIFY positionChanged)
    Q_PROPERTY(bool active READ isActive WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(Qt::Orientation orientation READ orientation WRITE setOrientation NOTIFY orientationChanged)
    Q_PROPERTY(bool horizontal READ isHorizontal NOTIFY orientationChanged)
    Q_PROPERTY(bool vertical READ isVertical NOTIFY orientationChanged)
    Q_PROPERTY(qreal minimumSize READ minimumSize WRITE setMinimumSize NOTIFY minimumSizeChanged)
    Q_PROPERTY(qreal visualSize READ visualSize NOTIFY visualSizeChanged)
    Q_PROPERTY(qreal visualPosition READ visualPosition NOTIFY visualPositionChanged)

public:
    explicit QQuickScrollIndicator(QQuickItem *parent = nullptr);

    static QObject *qmlAttachedProperties(QObject *object);

    // The item's own position and size stay reachable beside the bar's.
    using QQuickItem::setPosition;
    using QQuickItem::setSize;
    qreal size() const { return m_size; }
    void setSize(qreal size);
    qreal position() const { return m_position; }
    void setPosition(qreal position);
    virtual bool isActive() const { return m_active; }
    void setActive(bool active);
    Qt::Orientation orientation() const { return m_orientation; }
    void setOrientation(Qt::Orientation orientation);
    bool isHorizontal() const { return m_orientation == Qt::Horizontal; }
    bool isVertical() const { return m_orientation == Qt::Vertical; }
    qreal minimumSize() const { return m_minimumSize; }
    void setMinimumSize(qreal size);
    qreal visualSize() const;
    qreal visualPosition() const;

signals:
    void sizeChanged() { emitSignal(&QQuickScrollIndicator::sizeChanged); }
    void positionChanged() { emitSignal(&QQuickScrollIndicator::positionChanged); }
    void activeChanged() { emitSignal(&QQuickScrollIndicator::activeChanged); }
    void orientationChanged() { emitSignal(&QQuickScrollIndicator::orientationChanged); }
    void minimumSizeChanged() { emitSignal(&QQuickScrollIndicator::minimumSizeChanged); }
    void visualSizeChanged() { emitSignal(&QQuickScrollIndicator::visualSizeChanged); }
    void visualPositionChanged() { emitSignal(&QQuickScrollIndicator::visualPositionChanged); }

protected:
    // Whether the built-in handle shows.
    virtual bool handleShown() const;
    // The thickness of the built-in handle.
    virtual qreal handleThickness() const { return 2; }
    QRectF contentRect() const override;
    QSizeF implicitControlSize() const override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void stateChange();
    // The position along the axis of \a point, as a fraction of the track.
    qreal fractionAt(const QPointF &point) const;

    bool m_active = false;

private:
    qreal m_size = 0;
    qreal m_position = 0;
    qreal m_minimumSize = 0;
    Qt::Orientation m_orientation = Qt::Vertical;
};

// ScrollBar: a scroll indicator that can be dragged.
class QQuickScrollBar : public QQuickScrollIndicator {
    Q_OBJECT
    Q_PROPERTY(qreal stepSize READ stepSize WRITE setStepSize NOTIFY stepSizeChanged)
    Q_PROPERTY(bool pressed READ isPressed WRITE setPressed NOTIFY pressedChanged)
    Q_PROPERTY(
        bool interactive READ isInteractive WRITE setInteractive RESET resetInteractive NOTIFY interactiveChanged)
    Q_PROPERTY(SnapMode snapMode READ snapMode WRITE setSnapMode NOTIFY snapModeChanged)
    Q_PROPERTY(Policy policy READ policy WRITE setPolicy NOTIFY policyChanged)

public:
    enum SnapMode { NoSnap, SnapAlways, SnapOnRelease };
    Q_ENUM(SnapMode)
    enum Policy {
        AsNeeded = Qt::ScrollBarAsNeeded,
        AlwaysOff = Qt::ScrollBarAlwaysOff,
        AlwaysOn = Qt::ScrollBarAlwaysOn
    };
    Q_ENUM(Policy)

    explicit QQuickScrollBar(QQuickItem *parent = nullptr);

    static QObject *qmlAttachedProperties(QObject *object);

    bool isActive() const override;
    qreal stepSize() const { return m_stepSize; }
    void setStepSize(qreal step);
    bool isPressed() const { return m_pressed; }
    void setPressed(bool pressed);
    bool isInteractive() const { return m_interactive; }
    void setInteractive(bool interactive);
    void resetInteractive();
    SnapMode snapMode() const { return m_snapMode; }
    void setSnapMode(SnapMode mode);
    Policy policy() const { return m_policy; }
    void setPolicy(Policy policy);

    Q_INVOKABLE void increase();
    Q_INVOKABLE void decrease();

signals:
    void stepSizeChanged() { emitSignal(&QQuickScrollBar::stepSizeChanged); }
    void pressedChanged() { emitSignal(&QQuickScrollBar::pressedChanged); }
    void interactiveChanged() { emitSignal(&QQuickScrollBar::interactiveChanged); }
    void snapModeChanged() { emitSignal(&QQuickScrollBar::snapModeChanged); }
    void policyChanged() { emitSignal(&QQuickScrollBar::policyChanged); }
    void moved() { emitSignal(&QQuickScrollBar::moved); }

protected:
    bool handleShown() const override;
    qreal handleThickness() const override { return m_interactive ? 6 : 2; }
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;
    void hoverEnterEvent(QHoverEvent *event) override;
    void hoverLeaveEvent(QHoverEvent *event) override;

private:
    qreal snapped(qreal position) const;
    void moveTo(qreal position);

    qreal m_stepSize = 0;
    bool m_pressed = false;
    bool m_interactive = true;
    bool m_explicitInteractive = false;
    SnapMode m_snapMode = NoSnap;
    Policy m_policy = AsNeeded;
    qreal m_offset = 0;
};

// The ScrollBar and ScrollIndicator attached objects: tie a bar to the Flickable they are attached to, or to the
// Flickable of a ScrollView.
class QQuickScrollAttached : public QObject, public QQuickItemChangeListener {
    Q_OBJECT
    Q_PROPERTY(QQuickScrollIndicator *horizontal READ horizontal WRITE setHorizontal NOTIFY horizontalChanged)
    Q_PROPERTY(QQuickScrollIndicator *vertical READ vertical WRITE setVertical NOTIFY verticalChanged)

public:
    // \a bars is true for ScrollBar, false for ScrollIndicator.
    QQuickScrollAttached(QObject *parent, bool bars);
    ~QQuickScrollAttached() override;

    QQuickScrollIndicator *horizontal() const { return m_horizontal; }
    void setHorizontal(QQuickScrollIndicator *bar);
    QQuickScrollIndicator *vertical() const { return m_vertical; }
    void setVertical(QQuickScrollIndicator *bar);

    // Follows \a flickable; null leaves the bars unattached.
    void setFlickable(QQuickFlickable *flickable);
    QQuickFlickable *flickable() const { return m_flickable; }
    // Places the bars that sit on the flickable along its edges.
    void layout();

signals:
    void horizontalChanged() { emitSignal(&QQuickScrollAttached::horizontalChanged); }
    void verticalChanged() { emitSignal(&QQuickScrollAttached::verticalChanged); }

protected:
    void itemGeometryChanged(QQuickItem *item, const QRectF &oldGeometry) override;
    void itemImplicitWidthChanged(QQuickItem *item) override;
    void itemImplicitHeightChanged(QQuickItem *item) override;
    void itemDestroyed(QQuickItem *item) override;

private:
    void setBar(QQuickScrollIndicator *&slot, QQuickScrollIndicator *bar, Qt::Orientation orientation);
    void connectBar(QQuickScrollIndicator *bar);
    void syncFromFlickable();
    void barMoved(QQuickScrollIndicator *bar);

    bool m_bars;
    // Cleared by itemDestroyed(): a QPointer would cast the flickable while it is half destroyed.
    QQuickFlickable *m_flickable = nullptr;
    // The bars, cleared by itemDestroyed() for the same reason.
    QQuickScrollIndicator *m_horizontal = nullptr;
    QQuickScrollIndicator *m_vertical = nullptr;
    QList<QMetaObject::Connection> m_flickableConnections;
    bool m_syncing = false;
};

// ScrollView: a pane whose content scrolls, with scroll bars.
class QQuickScrollView : public QQuickPane {
    Q_OBJECT
    Q_PROPERTY(qreal effectiveScrollBarWidth READ effectiveScrollBarWidth NOTIFY effectiveScrollBarWidthChanged)
    Q_PROPERTY(qreal effectiveScrollBarHeight READ effectiveScrollBarHeight NOTIFY effectiveScrollBarHeightChanged)
    Q_PROPERTY(QQmlListProperty<QObject> contentData READ scrollContentData)
    Q_CLASSINFO("DefaultProperty", "contentData")

public:
    explicit QQuickScrollView(QQuickItem *parent = nullptr);
    ~QQuickScrollView() override;

    qreal effectiveScrollBarWidth() const;
    qreal effectiveScrollBarHeight() const;
    QQmlListProperty<QObject> scrollContentData();

    QQuickFlickable *flickable() const { return m_flickable; }
    void layoutBars();

signals:
    void effectiveScrollBarWidthChanged() { emitSignal(&QQuickScrollView::effectiveScrollBarWidthChanged); }
    void effectiveScrollBarHeightChanged() { emitSignal(&QQuickScrollView::effectiveScrollBarHeightChanged); }

protected:
    QQuickItem *contentContainer() const override;
    void contentItemChange(QQuickItem *newItem, QQuickItem *oldItem) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void componentComplete() override;

private:
    static void dataAppend(QQmlListProperty<QObject> *prop, QObject *object);
    static qsizetype dataCount(QQmlListProperty<QObject> *prop);
    static QObject *dataAt(QQmlListProperty<QObject> *prop, qsizetype index);
    void useFlickable(QQuickFlickable *flickable, bool internal);
    void syncContentSize();

    QPointer<QQuickFlickable> m_flickable;
    bool m_internalFlickable = false;
    QQuickScrollAttached *m_bars = nullptr;
};
