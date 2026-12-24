// MIT License - see LICENSE
#pragma once

#include "qquickdelegates_p.h"
#include "qquickstate_p.h"

class QQmlComponent;
class QQuickSwipeDelegate;
class QQuickTransition;

// The "swipe" group of a SwipeDelegate: how far it is swiped, and the items a swipe reveals.
class QQuickSwipe : public QObject {
    Q_OBJECT
    Q_PROPERTY(qreal position READ position NOTIFY positionChanged)
    Q_PROPERTY(bool complete READ isComplete NOTIFY completeChanged)
    Q_PROPERTY(bool enabled READ isEnabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(QQmlComponent *left READ left WRITE setLeft NOTIFY leftChanged)
    Q_PROPERTY(QQmlComponent *behind READ behind WRITE setBehind NOTIFY behindChanged)
    Q_PROPERTY(QQmlComponent *right READ right WRITE setRight NOTIFY rightChanged)
    Q_PROPERTY(QQuickItem *leftItem READ leftItem NOTIFY leftItemChanged)
    Q_PROPERTY(QQuickItem *behindItem READ behindItem NOTIFY behindItemChanged)
    Q_PROPERTY(QQuickItem *rightItem READ rightItem NOTIFY rightItemChanged)
    Q_PROPERTY(QQuickTransition *transition READ transition WRITE setTransition NOTIFY transitionChanged)

public:
    explicit QQuickSwipe(QQuickSwipeDelegate *control);
    ~QQuickSwipe() override;

    qreal position() const { return m_position; }
    bool isComplete() const { return m_complete; }
    bool isEnabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    QQmlComponent *left() const { return m_left; }
    void setLeft(QQmlComponent *left);
    QQmlComponent *behind() const { return m_behind; }
    void setBehind(QQmlComponent *behind);
    QQmlComponent *right() const { return m_right; }
    void setRight(QQmlComponent *right);
    QQuickItem *leftItem() const { return m_leftItem; }
    QQuickItem *behindItem() const { return m_behindItem; }
    QQuickItem *rightItem() const { return m_rightItem; }
    QQuickTransition *transition() const { return m_transition; }
    void setTransition(QQuickTransition *transition);

    Q_INVOKABLE void close();
    Q_INVOKABLE void open(int side);

    // The range of positions the components allow: 0 to 1 with a left (or behind) item, -1 to 0 with a right one.
    qreal minimumPosition() const;
    qreal maximumPosition() const;
    // Moves the swipe to `position`, during a drag or as it settles; makes the items it reveals.
    void setPosition(qreal position);
    void setComplete(bool complete);
    // The revealed item under `pos`, in the delegate's coordinates, or nullptr.
    QQuickItem *revealedItemAt(const QPointF &pos) const;
    // Places the revealed items after the delegate's size changed.
    void layoutItems();

signals:
    void positionChanged() { emitSignal(&QQuickSwipe::positionChanged); }
    void completeChanged() { emitSignal(&QQuickSwipe::completeChanged); }
    void enabledChanged() { emitSignal(&QQuickSwipe::enabledChanged); }
    void leftChanged() { emitSignal(&QQuickSwipe::leftChanged); }
    void behindChanged() { emitSignal(&QQuickSwipe::behindChanged); }
    void rightChanged() { emitSignal(&QQuickSwipe::rightChanged); }
    void leftItemChanged() { emitSignal(&QQuickSwipe::leftItemChanged); }
    void behindItemChanged() { emitSignal(&QQuickSwipe::behindItemChanged); }
    void rightItemChanged() { emitSignal(&QQuickSwipe::rightItemChanged); }
    void transitionChanged() { emitSignal(&QQuickSwipe::transitionChanged); }
    void completed() { emitSignal(&QQuickSwipe::completed); }
    void opened() { emitSignal(&QQuickSwipe::opened); }
    void closed() { emitSignal(&QQuickSwipe::closed); }

private:
    QQuickItem *createItem(QQmlComponent *component);
    void replaceItem(QPointer<QQuickItem> *item, QQmlComponent *component);
    void updateVisibility();

    QQuickSwipeDelegate *m_control;
    qreal m_position = 0;
    bool m_complete = false;
    bool m_enabled = true;
    QPointer<QQmlComponent> m_left;
    QPointer<QQmlComponent> m_behind;
    QPointer<QQmlComponent> m_right;
    QPointer<QQuickItem> m_leftItem;
    QPointer<QQuickItem> m_behindItem;
    QPointer<QQuickItem> m_rightItem;
    QPointer<QQuickTransition> m_transition;
};

// SwipeDelegate.pressed and SwipeDelegate.clicked, on the items a swipe reveals.
class QQuickSwipeDelegateAttached : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool pressed READ isPressed NOTIFY pressedChanged)

public:
    explicit QQuickSwipeDelegateAttached(QObject *parent = nullptr);

    bool isPressed() const { return m_pressed; }
    void setPressed(bool pressed);

signals:
    void pressedChanged() { emitSignal(&QQuickSwipeDelegateAttached::pressedChanged); }
    void clicked() { emitSignal(&QQuickSwipeDelegateAttached::clicked); }

private:
    bool m_pressed = false;
};

// SwipeDelegate: an item delegate that can be dragged aside to reveal items behind it.
class QQuickSwipeDelegate : public QQuickItemDelegate {
    Q_OBJECT
    Q_PROPERTY(QQuickSwipe *swipe READ swipe CONSTANT)

public:
    enum Side { Left = 1, Right = -1 };
    Q_ENUM(Side)

    explicit QQuickSwipeDelegate(QQuickItem *parent = nullptr);
    ~QQuickSwipeDelegate() override;

    QQuickSwipe *swipe() const { return m_swipe; }

    static QQuickSwipeDelegateAttached *qmlAttachedProperties(QObject *object);

    // Moves the background and the content by the swipe's position.
    void applyOffset();

protected:
    QRectF contentRect() const override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;

private:
    qreal offset() const;
    void pressRevealed(QQuickItem *item);

    QQuickSwipe *m_swipe;
    QPointer<QQuickItem> m_watchedBackground;
    QMetaObject::Connection m_backgroundConnection;
    QPointer<QQuickItem> m_pressedItem;
    QPointF m_pressPos;
    qreal m_startPosition = 0;
    bool m_dragTracking = false;
    bool m_swiping = false;
    bool m_applying = false;
};
