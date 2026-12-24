// MIT License - see LICENSE
// SwipeDelegate of QtQuick.Controls: an item delegate dragged aside to reveal items behind it.
#include "qquickswipedelegate_p.h"

#include "qqmlengine_p.h"
#include "qquickanchors_p.h"
#include "qquickitem_p.h"

#include <QtCore/qdebug.h>
#include <QtGui/qevent.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qstylehints.h>
#include <QtQml/qqml.h>
#include <QtQml/qqmlcomponent.h>
#include <QtQml/qqmlcontext.h>

#include <algorithm>
#include <cmath>

namespace {

using QQuickControlPaint::dimmed;

int dragThreshold() { return QGuiApplication::styleHints() ? QGuiApplication::styleHints()->startDragDistance() : 10; }

bool horizontallyAnchored(QQuickItem *item) {
    QQuickAnchors *anchors = QQuickItemPrivate::get(item)->anchors;
    return anchors && anchors->isHorizontallyAnchored();
}

bool verticallyAnchored(QQuickItem *item) {
    QQuickAnchors *anchors = QQuickItemPrivate::get(item)->anchors;
    return anchors && anchors->isVerticallyAnchored();
}

} // namespace

// QQuickSwipe

QQuickSwipe::QQuickSwipe(QQuickSwipeDelegate *control) : QObject(control), m_control(control) {}

QQuickSwipe::~QQuickSwipe() = default;

void QQuickSwipe::setEnabled(bool enabled) {
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    emit enabledChanged();
}

void QQuickSwipe::setLeft(QQmlComponent *left) {
    if (m_left == left)
        return;
    if (left && m_behind)
        qWarning() << "SwipeDelegate: swipe.left cannot be set together with swipe.behind";
    m_left = left;
    replaceItem(&m_leftItem, nullptr);
    emit leftChanged();
    emit leftItemChanged();
    if (!left && m_position > 0)
        close();
}

void QQuickSwipe::setBehind(QQmlComponent *behind) {
    if (m_behind == behind)
        return;
    if (behind && (m_left || m_right))
        qWarning() << "SwipeDelegate: swipe.behind cannot be set together with swipe.left or swipe.right";
    m_behind = behind;
    replaceItem(&m_behindItem, nullptr);
    emit behindChanged();
    emit behindItemChanged();
    if (!behind && !qFuzzyIsNull(m_position))
        close();
}

void QQuickSwipe::setRight(QQmlComponent *right) {
    if (m_right == right)
        return;
    if (right && m_behind)
        qWarning() << "SwipeDelegate: swipe.right cannot be set together with swipe.behind";
    m_right = right;
    replaceItem(&m_rightItem, nullptr);
    emit rightChanged();
    emit rightItemChanged();
    if (!right && m_position < 0)
        close();
}

void QQuickSwipe::setTransition(QQuickTransition *transition) {
    if (m_transition == transition)
        return;
    m_transition = transition;
    emit transitionChanged();
}

qreal QQuickSwipe::minimumPosition() const { return m_right || m_behind ? -1 : 0; }

qreal QQuickSwipe::maximumPosition() const { return m_left || m_behind ? 1 : 0; }

void QQuickSwipe::replaceItem(QPointer<QQuickItem> *item, QQmlComponent *component) {
    if (*item) {
        QtQmlPrivate::endObjects(item->data());
        (*item)->setParentItem(nullptr);
        delete item->data();
        *item = nullptr;
    }
    if (component)
        *item = createItem(component);
}

QQuickItem *QQuickSwipe::createItem(QQmlComponent *component) {
    // The item is made in the context the component was declared in, the delegate's own in a view.
    QQmlContext *outer = component->creationContext() ? component->creationContext() : qmlContext(m_control);
    if (!outer)
        return nullptr;
    auto *context = new QQmlContext(outer);
    QObject *object = component->beginCreate(context);
    auto *item = qobject_cast<QQuickItem *>(object);
    if (!item) {
        if (object)
            qWarning() << "SwipeDelegate: a swipe component must make an Item";
        else
            qWarning().noquote() << component->errorString();
        delete object;
        delete context;
        return nullptr;
    }
    context->setParent(item);
    // Behind the background, which moves aside to show it.
    item->setParentItem(m_control);
    if (qFuzzyIsNull(item->z()))
        item->setZ(-2);
    qmlAttachedPropertiesObject<QQuickSwipeDelegate>(item, true);
    component->completeCreate();
    return item;
}

void QQuickSwipe::layoutItems() {
    const qreal w = m_control->width();
    const qreal h = m_control->height();
    for (QQuickItem *item : {m_leftItem.data(), m_behindItem.data(), m_rightItem.data()}) {
        if (!item)
            continue;
        QQuickItemPrivate *d = QQuickItemPrivate::get(item);
        if (!verticallyAnchored(item) && !d->heightValidFlag)
            item->setHeight(h);
        if (item == m_behindItem && !horizontallyAnchored(item) && !d->widthValidFlag)
            item->setWidth(w);
        if (item == m_rightItem && !horizontallyAnchored(item))
            item->setX(w - item->width());
    }
}

void QQuickSwipe::updateVisibility() {
    if (m_leftItem)
        m_leftItem->setVisible(m_position > 0);
    if (m_rightItem)
        m_rightItem->setVisible(m_position < 0);
    if (m_behindItem)
        m_behindItem->setVisible(!qFuzzyIsNull(m_position));
}

void QQuickSwipe::setPosition(qreal position) {
    position = std::clamp(position, minimumPosition(), maximumPosition());
    if (qFuzzyCompare(1 + m_position, 1 + position))
        return;
    m_position = position;
    // The items are made when a swipe first reveals them.
    if (position > 0 && m_left && !m_leftItem) {
        m_leftItem = createItem(m_left);
        emit leftItemChanged();
    }
    if (position < 0 && m_right && !m_rightItem) {
        m_rightItem = createItem(m_right);
        emit rightItemChanged();
    }
    if (!qFuzzyIsNull(position) && m_behind && !m_behindItem) {
        m_behindItem = createItem(m_behind);
        emit behindItemChanged();
    }
    layoutItems();
    updateVisibility();
    m_control->applyOffset();
    emit positionChanged();
}

void QQuickSwipe::setComplete(bool complete) {
    if (m_complete == complete)
        return;
    m_complete = complete;
    emit completeChanged();
    if (complete)
        emit completed();
}

void QQuickSwipe::close() {
    const bool wasOpen = m_complete || !qFuzzyIsNull(m_position);
    setComplete(false);
    setPosition(0);
    if (wasOpen)
        emit closed();
}

void QQuickSwipe::open(int side) {
    if (side == QQuickSwipeDelegate::Left && !m_left && !m_behind) {
        qWarning() << "SwipeDelegate: open(SwipeDelegate.Left) needs swipe.left or swipe.behind";
        return;
    }
    if (side == QQuickSwipeDelegate::Right && !m_right && !m_behind) {
        qWarning() << "SwipeDelegate: open(SwipeDelegate.Right) needs swipe.right or swipe.behind";
        return;
    }
    if (side != QQuickSwipeDelegate::Left && side != QQuickSwipeDelegate::Right)
        return;
    setPosition(side);
    setComplete(true);
    emit opened();
}

QQuickItem *QQuickSwipe::revealedItemAt(const QPointF &pos) const {
    if (qFuzzyIsNull(m_position))
        return nullptr;
    // The part of the delegate that the moved background no longer covers.
    const qreal shift = m_position * m_control->width();
    const bool uncovered = shift > 0 ? pos.x() < shift : pos.x() >= m_control->width() + shift;
    if (!uncovered)
        return nullptr;
    for (QQuickItem *item : {m_leftItem.data(), m_rightItem.data(), m_behindItem.data()})
        if (item && item->isVisible() && item->contains(item->mapFromItem(m_control, pos)))
            return item;
    return nullptr;
}

// QQuickSwipeDelegateAttached

QQuickSwipeDelegateAttached::QQuickSwipeDelegateAttached(QObject *parent) : QObject(parent) {}

void QQuickSwipeDelegateAttached::setPressed(bool pressed) {
    if (m_pressed == pressed)
        return;
    m_pressed = pressed;
    emit pressedChanged();
}

// QQuickSwipeDelegate

QQuickSwipeDelegate::QQuickSwipeDelegate(QQuickItem *parent)
    : QQuickItemDelegate(parent), m_swipe(new QQuickSwipe(this)) {
    // Unlike an ItemDelegate, the background is opaque: it covers the items behind it until it moves aside.
    setDefaultBackground(makeVisual(
        [this](QPainter *painter, const QSizeF &size) {
            QColor fill = QQuickControlColors::base();
            if (isHighlighted())
                fill = QQuickControlColors::accent();
            else if (isDown())
                fill = QQuickControlColors::buttonDown();
            else if (isHovered())
                fill = QQuickControlColors::buttonHovered();
            painter->fillRect(QRectF(QPointF(), size), dimmed(fill, isEnabled()));
            if (hasVisualFocus()) {
                painter->setPen(QPen(QQuickControlColors::accent(), 2));
                painter->setBrush(Qt::NoBrush);
                painter->drawRect(QRectF(QPointF(), size).adjusted(1, 1, -1, -1));
            }
        },
        100, 40));
    connect(this, &QQuickControl::backgroundChanged, this, [this] { applyOffset(); });
}

QQuickSwipeDelegate::~QQuickSwipeDelegate() {
    // The revealed items' bindings end before the items lose their parent.
    for (QQuickItem *item : {m_swipe->leftItem(), m_swipe->behindItem(), m_swipe->rightItem()})
        if (item)
            QtQmlPrivate::endObjects(item);
}

QQuickSwipeDelegateAttached *QQuickSwipeDelegate::qmlAttachedProperties(QObject *object) {
    return new QQuickSwipeDelegateAttached(object);
}

qreal QQuickSwipeDelegate::offset() const { return m_swipe->position() * width(); }

QRectF QQuickSwipeDelegate::contentRect() const { return QQuickItemDelegate::contentRect().translated(offset(), 0); }

void QQuickSwipeDelegate::applyOffset() {
    if (m_applying)
        return;
    m_applying = true;
    QQuickItem *bg = background();
    if (bg != m_watchedBackground) {
        if (m_watchedBackground)
            disconnect(m_backgroundConnection);
        m_watchedBackground = bg;
        // A layout of the control puts the background back at 0: it follows the swipe again.
        if (bg)
            m_backgroundConnection = connect(bg, &QQuickItem::xChanged, this, [this] { applyOffset(); });
    }
    layoutParts();
    if (bg && !qFuzzyCompare(1 + bg->x(), 1 + offset()))
        bg->setX(offset());
    m_applying = false;
}

void QQuickSwipeDelegate::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickItemDelegate::geometryChange(newGeometry, oldGeometry);
    m_swipe->layoutItems();
    applyOffset();
}

void QQuickSwipeDelegate::pressRevealed(QQuickItem *item) {
    if (m_pressedItem == item)
        return;
    if (m_pressedItem)
        if (auto *attached = qobject_cast<QQuickSwipeDelegateAttached *>(
                qmlAttachedPropertiesObject<QQuickSwipeDelegate>(m_pressedItem, false)))
            attached->setPressed(false);
    m_pressedItem = item;
    if (item)
        if (auto *attached = qobject_cast<QQuickSwipeDelegateAttached *>(
                qmlAttachedPropertiesObject<QQuickSwipeDelegate>(item, true)))
            attached->setPressed(true);
}

void QQuickSwipeDelegate::mousePressEvent(QMouseEvent *event) {
    m_pressPos = event->position();
    m_startPosition = m_swipe->position();
    m_dragTracking = true;
    m_swiping = false;
    if (QQuickItem *item = m_swipe->revealedItemAt(event->position())) {
        // A press on a revealed item is that item's, not the delegate's.
        pressRevealed(item);
        event->accept();
        return;
    }
    QQuickItemDelegate::mousePressEvent(event);
}

void QQuickSwipeDelegate::mouseMoveEvent(QMouseEvent *event) {
    const bool canSwipe = m_swipe->isEnabled() && (m_swipe->left() || m_swipe->right() || m_swipe->behind());
    if (m_dragTracking && canSwipe && width() > 0) {
        const qreal dx = event->position().x() - m_pressPos.x();
        if (!m_swiping && std::abs(dx) > dragThreshold()) {
            m_swiping = true;
            // A swipe is not a click: the press ends without one.
            if (isPressed())
                finishPress(false);
            pressRevealed(nullptr);
            m_swipe->setComplete(false);
            // A Flickable around, such as a ListView, leaves the drag to the swipe.
            grabMouse();
            setKeepMouseGrab(true);
        }
        if (m_swiping) {
            m_swipe->setPosition(m_startPosition + dx / width());
            event->accept();
            return;
        }
    }
    if (m_pressedItem) {
        event->accept();
        return;
    }
    QQuickItemDelegate::mouseMoveEvent(event);
}

void QQuickSwipeDelegate::mouseReleaseEvent(QMouseEvent *event) {
    m_dragTracking = false;
    if (m_swiping) {
        m_swiping = false;
        setKeepMouseGrab(false);
        // Past half way the swipe opens; otherwise it closes again.
        const qreal position = m_swipe->position();
        if (position > 0.5) {
            m_swipe->setPosition(1);
            m_swipe->setComplete(true);
            emit m_swipe->opened();
        } else if (position < -0.5) {
            m_swipe->setPosition(-1);
            m_swipe->setComplete(true);
            emit m_swipe->opened();
        } else {
            m_swipe->close();
        }
        event->accept();
        return;
    }
    if (QQuickItem *item = m_pressedItem) {
        pressRevealed(nullptr);
        if (item->contains(item->mapFromItem(this, event->position())))
            if (auto *attached = qobject_cast<QQuickSwipeDelegateAttached *>(
                    qmlAttachedPropertiesObject<QQuickSwipeDelegate>(item, false)))
                emit attached->clicked();
        event->accept();
        return;
    }
    QQuickItemDelegate::mouseReleaseEvent(event);
}

void QQuickSwipeDelegate::mouseUngrabEvent() {
    m_dragTracking = false;
    pressRevealed(nullptr);
    if (m_swiping) {
        m_swiping = false;
        setKeepMouseGrab(false);
        if (!m_swipe->isComplete())
            m_swipe->close();
    }
    QQuickItemDelegate::mouseUngrabEvent();
}

#include "moc_qquickswipedelegate_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
