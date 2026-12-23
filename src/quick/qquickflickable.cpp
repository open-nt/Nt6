// MIT License - see LICENSE
#include "qquickflickable_p.h"

#include <QtGui/qevent.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qstylehints.h>
#include <QtQml/qqmllist.h>
#include <QtQuick/qquickwindow.h>

#include <algorithm>
#include <cmath>

namespace {

// How long the content takes to come back after it went past its bounds.
constexpr qreal kReboundMs = 300.0;
// A drag that ends slower than this, in pixels a second, does not flick.
constexpr qreal kMinimumFlickVelocity = 50.0;
// Only the movement of the last moments before the release decides the speed of a flick.
constexpr qint64 kVelocityWindowMs = 100;

qreal sign(qreal v) { return v < 0 ? -1.0 : 1.0; }

bool fuzzyLessOrEqual(qreal a, qreal b) { return a <= b + 0.0001; }

} // namespace

// Drives flicks and rebounds from the animation timer.
class QQuickFlickableTicker : public QAbstractAnimation {
public:
    explicit QQuickFlickableTicker(QQuickFlickable *flickable) : QAbstractAnimation(flickable), m_view(flickable) {}
    int duration() const override { return -1; }

protected:
    void updateCurrentTime(int) override { m_view->tick(m_view->m_clock.elapsed()); }

private:
    QQuickFlickable *m_view;
};

// QQuickFlickableVisibleArea

QQuickFlickableVisibleArea::QQuickFlickableVisibleArea(QQuickFlickable *parent)
    : QObject(parent), m_flickable(parent) {}

void QQuickFlickableVisibleArea::update() {
    const qreal contentW =
        m_flickable->effectiveContentWidth() + m_flickable->leftMargin() + m_flickable->rightMargin();
    const qreal contentH =
        m_flickable->effectiveContentHeight() + m_flickable->topMargin() + m_flickable->bottomMargin();
    const qreal xPos = contentW > 0 ? (m_flickable->contentX() - m_flickable->minXExtent()) / contentW : 0;
    const qreal yPos = contentH > 0 ? (m_flickable->contentY() - m_flickable->minYExtent()) / contentH : 0;
    const qreal wRatio = contentW > 0 ? std::min<qreal>(1.0, m_flickable->width() / contentW) : 1;
    const qreal hRatio = contentH > 0 ? std::min<qreal>(1.0, m_flickable->height() / contentH) : 1;
    if (!qFuzzyCompare(1 + xPos, 1 + m_xPosition)) {
        m_xPosition = xPos;
        emit xPositionChanged(xPos);
    }
    if (!qFuzzyCompare(1 + yPos, 1 + m_yPosition)) {
        m_yPosition = yPos;
        emit yPositionChanged(yPos);
    }
    if (!qFuzzyCompare(1 + wRatio, 1 + m_widthRatio)) {
        m_widthRatio = wRatio;
        emit widthRatioChanged(wRatio);
    }
    if (!qFuzzyCompare(1 + hRatio, 1 + m_heightRatio)) {
        m_heightRatio = hRatio;
        emit heightRatioChanged(hRatio);
    }
}

// QQuickFlickable

QQuickFlickable::QQuickFlickable(QQuickItem *parent) : QQuickItem(parent) {
    m_contentItem = new QQuickItem(this);
    m_contentItem->setObjectName(QStringLiteral("contentItem"));
    m_visibleArea = new QQuickFlickableVisibleArea(this);
    m_clock.start();
    setAcceptedMouseButtons(Qt::LeftButton);
    setFiltersChildMouseEvents(true);
}

QQuickFlickable::~QQuickFlickable() = default;

void QQuickFlickable::componentComplete() {
    QQuickItem::componentComplete();
    updateContentItemGeometry();
    updateAtBounds();
    m_visibleArea->update();
    viewportMoved();
}

qreal QQuickFlickable::effectiveContentWidth() const { return m_contentWidth >= 0 ? m_contentWidth : width(); }

qreal QQuickFlickable::effectiveContentHeight() const { return m_contentHeight >= 0 ? m_contentHeight : height(); }

qreal QQuickFlickable::minXExtent() const { return m_originX - m_leftMargin; }

qreal QQuickFlickable::maxXExtent() const {
    return std::max(minXExtent(), m_originX + effectiveContentWidth() + m_rightMargin - width());
}

qreal QQuickFlickable::minYExtent() const { return m_originY - m_topMargin; }

qreal QQuickFlickable::maxYExtent() const {
    return std::max(minYExtent(), m_originY + effectiveContentHeight() + m_bottomMargin - height());
}

bool QQuickFlickable::canFlickHorizontally() const {
    switch (m_direction) {
    case HorizontalFlick:
    case HorizontalAndVerticalFlick:
        return true;
    case VerticalFlick:
        return false;
    case AutoFlickIfNeeded:
        return effectiveContentWidth() + m_leftMargin + m_rightMargin > width();
    case AutoFlickDirection:
        break;
    }
    return !qFuzzyCompare(effectiveContentWidth() + 1, width() + 1);
}

bool QQuickFlickable::canFlickVertically() const {
    switch (m_direction) {
    case VerticalFlick:
    case HorizontalAndVerticalFlick:
        return true;
    case HorizontalFlick:
        return false;
    case AutoFlickIfNeeded:
        return effectiveContentHeight() + m_topMargin + m_bottomMargin > height();
    case AutoFlickDirection:
        break;
    }
    // Auto flicks vertically unless the content is as high as the view; with nothing to go by, vertically.
    return !qFuzzyCompare(effectiveContentHeight() + 1, height() + 1) || !canFlickHorizontally();
}

void QQuickFlickable::setContentWidth(qreal width) {
    if (qFuzzyCompare(m_contentWidth + 1, width + 1))
        return;
    m_contentWidth = width;
    updateContentItemGeometry();
    emit contentWidthChanged();
    updateAtBounds();
    m_visibleArea->update();
}

void QQuickFlickable::setContentHeight(qreal height) {
    if (qFuzzyCompare(m_contentHeight + 1, height + 1))
        return;
    m_contentHeight = height;
    updateContentItemGeometry();
    emit contentHeightChanged();
    updateAtBounds();
    m_visibleArea->update();
}

void QQuickFlickable::setContentX(qreal x) { applyPosition(true, x); }

void QQuickFlickable::setContentY(qreal y) { applyPosition(false, y); }

void QQuickFlickable::applyPosition(bool horizontal, qreal pos) {
    Axis &axis = horizontal ? m_x : m_y;
    if (qFuzzyCompare(axis.pos + 1, pos + 1))
        return;
    axis.pos = pos;
    updateContentItemGeometry();
    if (horizontal)
        emit contentXChanged();
    else
        emit contentYChanged();
    updateAtBounds();
    m_visibleArea->update();
    if (!m_inViewportMoved && isComponentComplete()) {
        m_inViewportMoved = true;
        viewportMoved();
        m_inViewportMoved = false;
    }
}

void QQuickFlickable::shiftContent(qreal dx, qreal dy) {
    m_x.pressContent += dx;
    m_y.pressContent += dy;
    m_x.reboundFrom += dx;
    m_x.reboundTo += dx;
    m_y.reboundFrom += dy;
    m_y.reboundTo += dy;
    const bool inside = m_inViewportMoved;
    m_inViewportMoved = true; // the caller is already laying out
    if (dx != 0)
        applyPosition(true, m_x.pos + dx);
    if (dy != 0)
        applyPosition(false, m_y.pos + dy);
    m_inViewportMoved = inside;
}

void QQuickFlickable::setOrigin(qreal x, qreal y) {
    const bool xChanged = !qFuzzyCompare(m_originX + 1, x + 1);
    const bool yChanged = !qFuzzyCompare(m_originY + 1, y + 1);
    m_originX = x;
    m_originY = y;
    if (xChanged)
        emit originXChanged();
    if (yChanged)
        emit originYChanged();
    if (xChanged || yChanged) {
        updateAtBounds();
        m_visibleArea->update();
    }
}

void QQuickFlickable::updateContentItemGeometry() {
    m_contentItem->setPosition(QPointF(-m_x.pos, -m_y.pos));
    m_contentItem->setSize(QSizeF(effectiveContentWidth(), effectiveContentHeight()));
}

void QQuickFlickable::setTopMargin(qreal margin) {
    if (qFuzzyCompare(m_topMargin + 1, margin + 1))
        return;
    m_topMargin = margin;
    emit topMarginChanged();
    updateAtBounds();
    m_visibleArea->update();
}

void QQuickFlickable::setBottomMargin(qreal margin) {
    if (qFuzzyCompare(m_bottomMargin + 1, margin + 1))
        return;
    m_bottomMargin = margin;
    emit bottomMarginChanged();
    updateAtBounds();
    m_visibleArea->update();
}

void QQuickFlickable::setLeftMargin(qreal margin) {
    if (qFuzzyCompare(m_leftMargin + 1, margin + 1))
        return;
    m_leftMargin = margin;
    emit leftMarginChanged();
    updateAtBounds();
    m_visibleArea->update();
}

void QQuickFlickable::setRightMargin(qreal margin) {
    if (qFuzzyCompare(m_rightMargin + 1, margin + 1))
        return;
    m_rightMargin = margin;
    emit rightMarginChanged();
    updateAtBounds();
    m_visibleArea->update();
}

void QQuickFlickable::setBoundsBehavior(BoundsBehavior behavior) {
    if (m_boundsBehavior == behavior)
        return;
    m_boundsBehavior = behavior;
    emit boundsBehaviorChanged();
}

void QQuickFlickable::setMaximumFlickVelocity(qreal velocity) {
    if (qFuzzyCompare(m_maximumFlickVelocity + 1, velocity + 1))
        return;
    m_maximumFlickVelocity = velocity;
    emit maximumFlickVelocityChanged();
}

void QQuickFlickable::setFlickDeceleration(qreal deceleration) {
    deceleration = std::max<qreal>(deceleration, 0.001);
    if (qFuzzyCompare(m_flickDeceleration + 1, deceleration + 1))
        return;
    m_flickDeceleration = deceleration;
    emit flickDecelerationChanged();
}

void QQuickFlickable::setFlickableDirection(FlickableDirection direction) {
    if (m_direction == direction)
        return;
    m_direction = direction;
    emit flickableDirectionChanged();
}

void QQuickFlickable::setInteractive(bool interactive) {
    if (m_interactive == interactive)
        return;
    m_interactive = interactive;
    if (!interactive) {
        endDrag(true);
        cancelFlick();
    }
    emit interactiveChanged();
}

bool QQuickFlickable::isAtXBeginning() const { return m_atXBeginning; }
bool QQuickFlickable::isAtXEnd() const { return m_atXEnd; }
bool QQuickFlickable::isAtYBeginning() const { return m_atYBeginning; }
bool QQuickFlickable::isAtYEnd() const { return m_atYEnd; }

void QQuickFlickable::updateAtBounds() {
    const bool xBegin = fuzzyLessOrEqual(m_x.pos, minXExtent());
    const bool xEnd = fuzzyLessOrEqual(maxXExtent(), m_x.pos);
    const bool yBegin = fuzzyLessOrEqual(m_y.pos, minYExtent());
    const bool yEnd = fuzzyLessOrEqual(maxYExtent(), m_y.pos);
    if (xBegin != m_atXBeginning) {
        m_atXBeginning = xBegin;
        emit atXBeginningChanged();
    }
    if (xEnd != m_atXEnd) {
        m_atXEnd = xEnd;
        emit atXEndChanged();
    }
    if (yBegin != m_atYBeginning) {
        m_atYBeginning = yBegin;
        emit atYBeginningChanged();
    }
    if (yEnd != m_atYEnd) {
        m_atYEnd = yEnd;
        emit atYEndChanged();
    }
}

void QQuickFlickable::updateMovingState() {
    const bool wasMoving = isMoving();
    const bool wasFlicking = isFlicking();
    const bool wasDragging = isDragging();
    const auto flicking = [](const Axis &a) { return a.phase == Axis::Flick; };
    const auto moving = [](const Axis &a) { return a.dragging || a.phase != Axis::Idle; };
    const bool dh = m_x.dragging;
    const bool dv = m_y.dragging;
    const bool fh = flicking(m_x);
    const bool fv = flicking(m_y);
    const bool mh = moving(m_x);
    const bool mv = moving(m_y);
    const bool dhChanged = dh != m_draggingHorizontally;
    const bool dvChanged = dv != m_draggingVertically;
    const bool fhChanged = fh != m_flickingHorizontally;
    const bool fvChanged = fv != m_flickingVertically;
    const bool mhChanged = mh != m_movingHorizontally;
    const bool mvChanged = mv != m_movingVertically;
    m_draggingHorizontally = dh;
    m_draggingVertically = dv;
    m_flickingHorizontally = fh;
    m_flickingVertically = fv;
    m_movingHorizontally = mh;
    m_movingVertically = mv;

    if (!wasMoving && isMoving())
        emit movementStarted();
    if (mhChanged)
        emit movingHorizontallyChanged();
    if (mvChanged)
        emit movingVerticallyChanged();
    if (wasMoving != isMoving())
        emit movingChanged();
    if (!wasDragging && isDragging())
        emit dragStarted();
    if (dhChanged)
        emit draggingHorizontallyChanged();
    if (dvChanged)
        emit draggingVerticallyChanged();
    if (wasDragging != isDragging())
        emit draggingChanged();
    if (wasDragging && !isDragging())
        emit dragEnded();
    if (!wasFlicking && isFlicking())
        emit flickStarted();
    if (fhChanged)
        emit flickingHorizontallyChanged();
    if (fvChanged)
        emit flickingVerticallyChanged();
    if (wasFlicking != isFlicking())
        emit flickingChanged();
    if (wasFlicking && !isFlicking())
        emit flickEnded();
    if (wasMoving && !isMoving())
        emit movementEnded();
}

void QQuickFlickable::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() == oldGeometry.size())
        return;
    updateContentItemGeometry();
    updateAtBounds();
    m_visibleArea->update();
    if (isComponentComplete() && !m_inViewportMoved) {
        m_inViewportMoved = true;
        viewportMoved();
        m_inViewportMoved = false;
    }
}

void QQuickFlickable::itemChange(ItemChange change, const ItemChangeData &value) {
    QQuickItem::itemChange(change, value);
    if ((change == ItemVisibleHasChanged || change == ItemEnabledHasChanged) && !value.boolValue)
        endDrag(true);
}

void QQuickFlickable::viewportMoved() {}

QQmlListProperty<QObject> QQuickFlickable::flickableData() {
    return QQmlListProperty<QObject>(this, nullptr, dataAppend, dataCount, dataAt, dataClear);
}

void QQuickFlickable::dataAppend(QQmlListProperty<QObject> *prop, QObject *object) {
    auto *f = static_cast<QQuickFlickable *>(prop->object);
    if (!object)
        return;
    if (auto *item = qobject_cast<QQuickItem *>(object)) {
        item->setParentItem(f->m_contentItem);
        return;
    }
    QQmlListProperty<QObject> resources = f->resources();
    resources.append(&resources, object);
}

qsizetype QQuickFlickable::dataCount(QQmlListProperty<QObject> *prop) {
    return static_cast<QQuickFlickable *>(prop->object)->m_contentItem->childItems().size();
}

QObject *QQuickFlickable::dataAt(QQmlListProperty<QObject> *prop, qsizetype index) {
    return static_cast<QQuickFlickable *>(prop->object)->m_contentItem->childItems().value(index);
}

void QQuickFlickable::dataClear(QQmlListProperty<QObject> *prop) {
    const QList<QQuickItem *> children = static_cast<QQuickFlickable *>(prop->object)->m_contentItem->childItems();
    for (QQuickItem *child : children)
        child->setParentItem(nullptr);
}

QQmlListProperty<QQuickItem> QQuickFlickable::flickableChildren() {
    return QQmlListProperty<QQuickItem>(this, nullptr, nullptr, childrenCount, childrenAt, nullptr);
}

qsizetype QQuickFlickable::childrenCount(QQmlListProperty<QQuickItem> *prop) {
    return static_cast<QQuickFlickable *>(prop->object)->m_contentItem->childItems().size();
}

QQuickItem *QQuickFlickable::childrenAt(QQmlListProperty<QQuickItem> *prop, qsizetype index) {
    return static_cast<QQuickFlickable *>(prop->object)->m_contentItem->childItems().value(index);
}

// Dragging

// The time of an event, in milliseconds: its own timestamp when its sender gave one, else the flickable's clock.
// Measuring a drag's speed from the timestamps keeps it right when the events are handled late, and lets tests
// simulate a drag at a known speed.
qint64 QQuickFlickable::eventTime(const QInputEvent *event) const {
    const quint64 timestamp = event->timestamp();
    return timestamp != 0 ? static_cast<qint64>(timestamp) : m_clock.elapsed();
}

void QQuickFlickable::handlePress(const QMouseEvent *event) {
    m_pressed = true;
    const QPointF pos = event->position();
    const qint64 now = eventTime(event);
    m_x.pressPos = pos.x();
    m_y.pressPos = pos.y();
    m_x.samples = {{pos.x(), now}};
    m_y.samples = {{pos.y(), now}};
}

qreal QQuickFlickable::dragTo(const Axis &axis, qreal delta, qreal min, qreal max) const {
    const qreal raw = axis.pressContent + delta;
    if (!(m_boundsBehavior & DragOverBounds))
        return std::clamp(raw, min, max);
    // Past the bounds the content follows the finger at half its speed.
    if (raw < min)
        return min - (min - raw) / 2;
    if (raw > max)
        return max + (raw - max) / 2;
    return raw;
}

bool QQuickFlickable::handleMove(const QMouseEvent *event) {
    if (!m_pressed || !m_interactive)
        return isDragging();
    const QPointF pos = event->position();
    const qint64 now = eventTime(event);
    const int threshold = QGuiApplication::styleHints() ? QGuiApplication::styleHints()->startDragDistance() : 10;
    const auto track = [&](Axis &axis, bool horizontal, qreal p, bool allowed) {
        axis.samples.append({p, now});
        while (axis.samples.size() > 2 && now - axis.samples.first().time > 2 * kVelocityWindowMs)
            axis.samples.removeFirst();
        if (!allowed)
            return;
        if (!axis.dragging) {
            if (std::abs(p - axis.pressPos) < threshold)
                return;
            axis.dragging = true;
            axis.phase = Axis::Idle;
            axis.pressPos = p;
            axis.pressContent = axis.pos;
        }
        const qreal min = horizontal ? minXExtent() : minYExtent();
        const qreal max = horizontal ? maxXExtent() : maxYExtent();
        applyPosition(horizontal, dragTo(axis, -(p - axis.pressPos), min, max));
    };
    track(m_x, true, pos.x(), canFlickHorizontally());
    track(m_y, false, pos.y(), canFlickVertically());
    if (isDragging())
        setKeepMouseGrab(true);
    updateMovingState();
    return isDragging();
}

qreal QQuickFlickable::releaseVelocity(const Axis &axis, qint64 now) const {
    if (axis.samples.size() < 2 || now - axis.samples.last().time > kVelocityWindowMs)
        return 0;
    const Axis::Sample last = axis.samples.last();
    Axis::Sample first = last;
    for (const Axis::Sample &s : axis.samples)
        if (last.time - s.time <= kVelocityWindowMs) {
            first = s;
            break;
        }
    const qint64 dt = last.time - first.time;
    if (dt <= 0)
        return 0;
    // The content moves against the finger.
    const qreal v = -(last.pos - first.pos) * 1000.0 / static_cast<qreal>(dt);
    return std::clamp(v, -m_maximumFlickVelocity, m_maximumFlickVelocity);
}

void QQuickFlickable::handleRelease(const QMouseEvent *event) {
    handleMove(event);
    m_pressed = false;
    const qint64 now = eventTime(event);
    const auto finish = [&](Axis &axis, bool horizontal) {
        if (!axis.dragging)
            return;
        axis.dragging = false;
        const qreal min = horizontal ? minXExtent() : minYExtent();
        const qreal max = horizontal ? maxXExtent() : maxYExtent();
        const qreal v = releaseVelocity(axis, now);
        qWarning("PROFILE release v=%.0f samples=%d", v, int(axis.samples.size())); // PROFILE
        if (axis.pos < min || axis.pos > max)
            startRebound(axis, min, max);
        else if (std::abs(v) >= kMinimumFlickVelocity)
            startFlick(axis, v);
    };
    finish(m_x, true);
    finish(m_y, false);
    setKeepMouseGrab(false);
    updateMovingState();
}

void QQuickFlickable::endDrag(bool cancelled) {
    m_pressed = false;
    if (!isDragging())
        return;
    m_x.dragging = false;
    m_y.dragging = false;
    if (cancelled)
        returnToBounds();
    setKeepMouseGrab(false);
    updateMovingState();
}

void QQuickFlickable::mousePressEvent(QMouseEvent *event) {
    if (!m_interactive || event->button() != Qt::LeftButton) {
        event->ignore();
        return;
    }
    cancelFlick();
    handlePress(event);
    event->accept();
}

void QQuickFlickable::mouseMoveEvent(QMouseEvent *event) {
    if (!m_pressed) {
        event->ignore();
        return;
    }
    handleMove(event);
    event->accept();
}

void QQuickFlickable::mouseReleaseEvent(QMouseEvent *event) {
    if (!m_pressed) {
        event->ignore();
        return;
    }
    handleRelease(event);
    event->accept();
}

void QQuickFlickable::mouseUngrabEvent() { endDrag(true); }

bool QQuickFlickable::childMouseEventFilter(QQuickItem *item, QEvent *event) {
    Q_UNUSED(item)
    if (!m_interactive || !isVisible() || !isEnabled())
        return false;
    switch (event->type()) {
    case QEvent::MouseButtonPress: {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() != Qt::LeftButton)
            return false;
        // A press while the content moves stops it, and is not a click on what was under the finger.
        const bool wasMoving = m_x.phase != Axis::Idle || m_y.phase != Axis::Idle;
        cancelFlick();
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
        if (grabber && grabber != this && grabber->keepMouseGrab() && !isDragging())
            return false;
        if (handleMove(static_cast<QMouseEvent *>(event))) {
            if (grabber != this)
                grabMouse();
            return true;
        }
        return false;
    }
    case QEvent::MouseButtonRelease:
        if (isDragging()) {
            handleRelease(static_cast<QMouseEvent *>(event));
            return true;
        }
        m_pressed = false;
        return false;
    default:
        return false;
    }
}

void QQuickFlickable::wheelEvent(QWheelEvent *event) {
    if (!m_interactive) {
        event->ignore();
        return;
    }
    const QPoint pixels = event->pixelDelta();
    const QPoint angle = event->angleDelta();
    // One notch of a wheel moves three lines of 20 pixels.
    const auto delta = [&](int p, int a) { return p != 0 ? qreal(p) : qreal(a) / 120.0 * 60.0; };
    qreal dy = delta(pixels.y(), angle.y());
    qreal dx = delta(pixels.x(), angle.x());
    if (!canFlickVertically() && dx == 0) {
        dx = dy;
        dy = 0;
    }
    bool moved = false;
    cancelFlick();
    if (canFlickVertically() && dy != 0) {
        const qreal y = std::clamp(m_y.pos - dy, minYExtent(), maxYExtent());
        moved = !qFuzzyCompare(y + 1, m_y.pos + 1);
        applyPosition(false, y);
    }
    if (canFlickHorizontally() && dx != 0) {
        const qreal x = std::clamp(m_x.pos - dx, minXExtent(), maxXExtent());
        moved = moved || !qFuzzyCompare(x + 1, m_x.pos + 1);
        applyPosition(true, x);
    }
    event->setAccepted(moved);
}

// Flicks

void QQuickFlickable::ensureTicker() {
    if (!m_ticker)
        m_ticker = new QQuickFlickableTicker(this);
    if (m_ticker->state() != QAbstractAnimation::Running) {
        m_lastTick = m_clock.elapsed();
        m_ticker->start();
    }
}

void QQuickFlickable::startFlick(Axis &axis, qreal velocity) {
    velocity = std::clamp(velocity, -m_maximumFlickVelocity, m_maximumFlickVelocity);
    if (std::abs(velocity) < 1)
        return;
    axis.velocity = velocity;
    axis.phase = Axis::Flick;
    ensureTicker();
}

void QQuickFlickable::startRebound(Axis &axis, qreal min, qreal max) {
    const qreal target = std::clamp(axis.pos, min, max);
    axis.velocity = 0;
    if (qFuzzyCompare(target + 1, axis.pos + 1)) {
        axis.phase = Axis::Idle;
        return;
    }
    axis.phase = Axis::Rebound;
    axis.reboundFrom = axis.pos;
    axis.reboundTo = target;
    axis.reboundStart = static_cast<qreal>(m_clock.elapsed());
    ensureTicker();
}

void QQuickFlickable::flick(qreal xVelocity, qreal yVelocity) {
    // A positive velocity moves the content towards its beginning, as a finger moving right or down does.
    if (canFlickHorizontally() && xVelocity != 0)
        startFlick(m_x, -xVelocity);
    if (canFlickVertically() && yVelocity != 0)
        startFlick(m_y, -yVelocity);
    updateMovingState();
}

void QQuickFlickable::cancelFlick() {
    const qreal hv = m_x.velocity;
    const qreal vv = m_y.velocity;
    for (Axis *axis : {&m_x, &m_y}) {
        axis->phase = Axis::Idle;
        axis->velocity = 0;
    }
    if (m_ticker)
        m_ticker->stop();
    if (hv != 0)
        emit horizontalVelocityChanged();
    if (vv != 0)
        emit verticalVelocityChanged();
    updateMovingState();
}

void QQuickFlickable::returnToBounds() {
    if (!m_x.dragging)
        startRebound(m_x, minXExtent(), maxXExtent());
    if (!m_y.dragging)
        startRebound(m_y, minYExtent(), maxYExtent());
    updateMovingState();
}

void QQuickFlickable::resizeContent(qreal width, qreal height, QPointF center) {
    const qreal oldWidth = effectiveContentWidth();
    const qreal oldHeight = effectiveContentHeight();
    if (oldWidth > 0 && !qFuzzyCompare(width + 1, oldWidth + 1)) {
        const qreal x = (m_x.pos + center.x()) * width / oldWidth - center.x();
        setContentWidth(width);
        setContentX(x);
    }
    if (oldHeight > 0 && !qFuzzyCompare(height + 1, oldHeight + 1)) {
        const qreal y = (m_y.pos + center.y()) * height / oldHeight - center.y();
        setContentHeight(height);
        setContentY(y);
    }
}

void QQuickFlickable::tick(qint64 ms) {
    const qreal dt = std::min<qreal>(static_cast<qreal>(ms - m_lastTick) / 1000.0, 0.05);
    m_lastTick = ms;
    const qreal hv = m_x.velocity;
    const qreal vv = m_y.velocity;
    const bool h = tickAxis(m_x, true, dt, ms);
    const bool v = tickAxis(m_y, false, dt, ms);
    if (!h && !v && m_ticker)
        m_ticker->stop();
    if (!qFuzzyCompare(hv + 1, m_x.velocity + 1))
        emit horizontalVelocityChanged();
    if (!qFuzzyCompare(vv + 1, m_y.velocity + 1))
        emit verticalVelocityChanged();
    updateMovingState();
}

bool QQuickFlickable::tickAxis(Axis &axis, bool horizontal, qreal dt, qint64 now) {
    if (axis.dragging || axis.phase == Axis::Idle)
        return false;
    const qreal min = horizontal ? minXExtent() : minYExtent();
    const qreal max = horizontal ? maxXExtent() : maxYExtent();
    if (axis.phase == Axis::Rebound) {
        const qreal t = (static_cast<qreal>(now) - axis.reboundStart) / kReboundMs;
        if (t >= 1) {
            axis.phase = Axis::Idle;
            applyPosition(horizontal, axis.reboundTo);
            return false;
        }
        const qreal eased = 1 - std::pow(1 - t, 3);
        applyPosition(horizontal, axis.reboundFrom + (axis.reboundTo - axis.reboundFrom) * eased);
        return true;
    }
    const qreal pos = axis.pos;
    const qreal v = axis.velocity;
    const bool outside = pos < min || pos > max;
    qreal nv = v;
    qreal npos = pos;
    if (!outside) {
        nv = v - sign(v) * m_flickDeceleration * dt;
        if (sign(nv) != sign(v) || std::abs(nv) < 1)
            nv = 0;
        npos = pos + (v + nv) / 2 * dt;
        if (npos < min || npos > max) {
            if (!(m_boundsBehavior & OvershootBounds)) {
                npos = std::clamp(npos, min, max);
                nv = 0;
            }
        }
    } else {
        // Past the bounds the content slows down hard, then comes back.
        const bool outward = (pos < min && v < 0) || (pos > max && v > 0);
        const qreal limit = (horizontal ? width() : height()) / 4;
        const qreal beyond = pos < min ? min - pos : pos - max;
        if (!outward || beyond >= limit) {
            startRebound(axis, min, max);
            return axis.phase != Axis::Idle;
        }
        nv = (v - sign(v) * m_flickDeceleration * 8 * dt) * std::exp(-12 * dt);
        if (sign(nv) != sign(v) || std::abs(nv) < 20) {
            startRebound(axis, min, max);
            return axis.phase != Axis::Idle;
        }
        npos = pos + nv * dt;
    }
    axis.velocity = nv;
    applyPosition(horizontal, npos);
    if (nv == 0) {
        if (axis.pos < min || axis.pos > max)
            startRebound(axis, min, max);
        else
            axis.phase = Axis::Idle;
    }
    return axis.phase != Axis::Idle;
}

#include "moc_qquickflickable_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
