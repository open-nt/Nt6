// MIT License - see LICENSE
#include "qquickscrollbar_p.h"

#include <QtGui/qevent.h>
#include <QtQml/qqml.h>

#include <algorithm>
#include <cmath>

namespace {

constexpr qreal defaultStep = 0.1;
constexpr qreal handleLength = 100;
constexpr int sizeTypes = QQuickItemChangeListener::ImplicitWidth | QQuickItemChangeListener::ImplicitHeight |
                          QQuickItemChangeListener::Destroyed;

} // namespace

QQuickScrollIndicator::QQuickScrollIndicator(QQuickItem *parent) : QQuickControl(parent) {
    setPadding(2);
    QQuickControlVisual *handle = makeVisual(
        [this](QPainter *painter, const QSizeF &size) {
            if (!handleShown())
                return;
            painter->setRenderHint(QPainter::Antialiasing);
            QColor color = QQuickControlColors::windowText();
            color.setAlphaF(isActive() ? 0.6 : 0.35);
            painter->setPen(Qt::NoPen);
            painter->setBrush(color);
            const qreal radius = std::min(size.width(), size.height()) / 2;
            painter->drawRoundedRect(QRectF(QPointF(), size), radius, radius);
        },
        2, 2);
    setDefaultContentItem(handle);
    stateChange();
}

QObject *QQuickScrollIndicator::qmlAttachedProperties(QObject *object) {
    return new QQuickScrollAttached(object, false);
}

void QQuickScrollIndicator::setSize(qreal size) {
    size = std::clamp<qreal>(size, 0, 1);
    if (qFuzzyCompare(1 + m_size, 1 + size))
        return;
    const qreal oldVisualSize = visualSize();
    const qreal oldVisualPosition = visualPosition();
    m_size = size;
    emit sizeChanged();
    if (!qFuzzyCompare(1 + oldVisualSize, 1 + visualSize()))
        emit visualSizeChanged();
    if (!qFuzzyCompare(1 + oldVisualPosition, 1 + visualPosition()))
        emit visualPositionChanged();
    stateChange();
}

void QQuickScrollIndicator::setPosition(qreal position) {
    if (qFuzzyCompare(1 + m_position, 1 + position))
        return;
    const qreal oldVisualPosition = visualPosition();
    m_position = position;
    emit positionChanged();
    if (!qFuzzyCompare(1 + oldVisualPosition, 1 + visualPosition()))
        emit visualPositionChanged();
    stateChange();
}

void QQuickScrollIndicator::setActive(bool active) {
    if (m_active == active)
        return;
    const bool was = isActive();
    m_active = active;
    if (was != isActive())
        emit activeChanged();
    stateChange();
}

void QQuickScrollIndicator::setOrientation(Qt::Orientation orientation) {
    if (m_orientation == orientation)
        return;
    m_orientation = orientation;
    emit orientationChanged();
    updateImplicitSize();
    stateChange();
}

void QQuickScrollIndicator::setMinimumSize(qreal size) {
    size = std::clamp<qreal>(size, 0, 1);
    if (qFuzzyCompare(1 + m_minimumSize, 1 + size))
        return;
    const qreal oldVisualSize = visualSize();
    const qreal oldVisualPosition = visualPosition();
    m_minimumSize = size;
    emit minimumSizeChanged();
    if (!qFuzzyCompare(1 + oldVisualSize, 1 + visualSize()))
        emit visualSizeChanged();
    if (!qFuzzyCompare(1 + oldVisualPosition, 1 + visualPosition()))
        emit visualPositionChanged();
    stateChange();
}

qreal QQuickScrollIndicator::visualSize() const { return std::clamp<qreal>(std::max(m_size, m_minimumSize), 0, 1); }

qreal QQuickScrollIndicator::visualPosition() const {
    const qreal size = visualSize();
    qreal position = m_position;
    // A handle drawn larger than its size takes the room from the track, so the position is scaled to stay inside.
    if (m_size < size && m_size < 1)
        position = m_position * (1 - size) / (1 - m_size);
    return std::clamp<qreal>(position, 0, std::max<qreal>(0, 1 - size));
}

bool QQuickScrollIndicator::handleShown() const { return isActive() && m_size < 1; }

QRectF QQuickScrollIndicator::contentRect() const {
    const QRectF track = QQuickControl::contentRect();
    const qreal thickness = contentItem() && contentItem() != m_visuals.value(0).data()
                                ? (isVertical() ? contentItem()->implicitWidth() : contentItem()->implicitHeight())
                                : handleThickness();
    if (isVertical()) {
        const qreal w = thickness > 0 ? std::min(thickness, track.width()) : track.width();
        return QRectF(track.right() - w, track.top() + track.height() * visualPosition(), w,
                      track.height() * visualSize());
    }
    const qreal h = thickness > 0 ? std::min(thickness, track.height()) : track.height();
    return QRectF(track.left() + track.width() * visualPosition(), track.bottom() - h, track.width() * visualSize(), h);
}

QSizeF QQuickScrollIndicator::implicitControlSize() const {
    const qreal thickness = contentItem() && contentItem() != m_visuals.value(0).data()
                                ? (isVertical() ? contentItem()->implicitWidth() : contentItem()->implicitHeight())
                                : handleThickness();
    const qreal across = thickness + (isVertical() ? leftPadding() + rightPadding() : topPadding() + bottomPadding());
    const qreal along = handleLength + (isVertical() ? topPadding() + bottomPadding() : leftPadding() + rightPadding());
    const QSizeF size = isVertical() ? QSizeF(across, along) : QSizeF(along, across);
    return QSizeF(std::max(implicitBackgroundWidth(), size.width()),
                  std::max(implicitBackgroundHeight(), size.height()));
}

void QQuickScrollIndicator::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickControl::geometryChange(newGeometry, oldGeometry);
    layoutParts();
}

void QQuickScrollIndicator::stateChange() {
    layoutParts();
    updateVisuals();
}

qreal QQuickScrollIndicator::fractionAt(const QPointF &point) const {
    if (isVertical()) {
        const qreal length = availableHeight();
        return length > 0 ? (point.y() - topPadding()) / length : 0;
    }
    const qreal length = availableWidth();
    return length > 0 ? (point.x() - leftPadding()) / length : 0;
}

QQuickScrollBar::QQuickScrollBar(QQuickItem *parent) : QQuickScrollIndicator(parent) {
    setAcceptedMouseButtons(Qt::LeftButton);
    setAcceptHoverEvents(true);
    updateImplicitSize();
}

QObject *QQuickScrollBar::qmlAttachedProperties(QObject *object) { return new QQuickScrollAttached(object, true); }

bool QQuickScrollBar::isActive() const { return m_active || m_pressed || (m_interactive && isHovered()); }

void QQuickScrollBar::setStepSize(qreal step) {
    if (qFuzzyCompare(1 + m_stepSize, 1 + step))
        return;
    m_stepSize = step;
    emit stepSizeChanged();
}

void QQuickScrollBar::setPressed(bool pressed) {
    if (m_pressed == pressed)
        return;
    const bool was = isActive();
    m_pressed = pressed;
    emit pressedChanged();
    if (was != isActive())
        emit activeChanged();
    stateChange();
}

void QQuickScrollBar::setInteractive(bool interactive) {
    m_explicitInteractive = true;
    if (m_interactive == interactive)
        return;
    m_interactive = interactive;
    setAcceptedMouseButtons(interactive ? Qt::LeftButton : Qt::NoButton);
    if (!interactive)
        setPressed(false);
    emit interactiveChanged();
    updateImplicitSize();
    stateChange();
}

void QQuickScrollBar::resetInteractive() {
    setInteractive(true);
    m_explicitInteractive = false;
}

void QQuickScrollBar::setSnapMode(SnapMode mode) {
    if (m_snapMode == mode)
        return;
    m_snapMode = mode;
    emit snapModeChanged();
}

void QQuickScrollBar::setPolicy(Policy policy) {
    if (m_policy == policy)
        return;
    m_policy = policy;
    emit policyChanged();
    stateChange();
}

bool QQuickScrollBar::handleShown() const {
    if (m_policy == AlwaysOff)
        return false;
    if (m_policy == AlwaysOn)
        return true;
    return isActive() && size() < 1;
}

qreal QQuickScrollBar::snapped(qreal position) const {
    if (m_stepSize <= 0)
        return position;
    return std::round(position / m_stepSize) * m_stepSize;
}

void QQuickScrollBar::moveTo(qreal position) {
    position = std::clamp<qreal>(position, 0, std::max<qreal>(0, 1 - size()));
    if (qFuzzyCompare(1 + position, 1 + this->position()))
        return;
    setPosition(position);
    emit moved();
}

void QQuickScrollBar::increase() {
    const bool was = m_active;
    setActive(true);
    moveTo(position() + (m_stepSize > 0 ? m_stepSize : defaultStep));
    setActive(was);
}

void QQuickScrollBar::decrease() {
    const bool was = m_active;
    setActive(true);
    moveTo(position() - (m_stepSize > 0 ? m_stepSize : defaultStep));
    setActive(was);
}

void QQuickScrollBar::mousePressEvent(QMouseEvent *event) {
    QQuickControl::mousePressEvent(event);
    if (!m_interactive || size() >= 1) {
        event->ignore();
        return;
    }
    const qreal at = fractionAt(event->position());
    const qreal start = visualPosition();
    const qreal length = visualSize();
    if (at >= start && at <= start + length) {
        m_offset = at - start;
    } else {
        // A press on the track brings the middle of the handle to the press, and the drag goes on from there.
        m_offset = length / 2;
        moveTo(at - m_offset);
    }
    // A drag on the bar moves the bar, not the Flickable it sits on.
    setKeepMouseGrab(true);
    setPressed(true);
    event->accept();
}

void QQuickScrollBar::mouseMoveEvent(QMouseEvent *event) {
    if (!m_pressed) {
        event->ignore();
        return;
    }
    qreal position = fractionAt(event->position()) - m_offset;
    if (m_snapMode == SnapAlways)
        position = snapped(position);
    moveTo(position);
    event->accept();
}

void QQuickScrollBar::mouseReleaseEvent(QMouseEvent *event) {
    if (!m_pressed) {
        event->ignore();
        return;
    }
    if (m_snapMode != NoSnap)
        moveTo(snapped(position()));
    setKeepMouseGrab(false);
    setPressed(false);
    event->accept();
}

void QQuickScrollBar::mouseUngrabEvent() {
    setKeepMouseGrab(false);
    setPressed(false);
}

void QQuickScrollBar::hoverEnterEvent(QHoverEvent *event) {
    const bool was = isActive();
    QQuickScrollIndicator::hoverEnterEvent(event);
    if (was != isActive())
        emit activeChanged();
    stateChange();
}

void QQuickScrollBar::hoverLeaveEvent(QHoverEvent *event) {
    const bool was = isActive();
    QQuickScrollIndicator::hoverLeaveEvent(event);
    if (was != isActive())
        emit activeChanged();
    stateChange();
}

QQuickScrollAttached::QQuickScrollAttached(QObject *parent, bool bars) : QObject(parent), m_bars(bars) {
    if (auto *view = qobject_cast<QQuickScrollView *>(parent))
        setFlickable(view->flickable());
    else
        setFlickable(qobject_cast<QQuickFlickable *>(parent));
}

QQuickScrollAttached::~QQuickScrollAttached() {
    setFlickable(nullptr);
    for (QQuickScrollIndicator *bar : {m_horizontal, m_vertical})
        if (bar)
            QQuickItemPrivate::get(bar)->removeChangeListener(this, sizeTypes);
}

void QQuickScrollAttached::setHorizontal(QQuickScrollIndicator *bar) {
    if (m_horizontal == bar)
        return;
    setBar(m_horizontal, bar, Qt::Horizontal);
    emit horizontalChanged();
}

void QQuickScrollAttached::setVertical(QQuickScrollIndicator *bar) {
    if (m_vertical == bar)
        return;
    setBar(m_vertical, bar, Qt::Vertical);
    emit verticalChanged();
}

void QQuickScrollAttached::setBar(QQuickScrollIndicator *&slot, QQuickScrollIndicator *bar,
                                  Qt::Orientation orientation) {
    if (slot) {
        QQuickItemPrivate::get(slot)->removeChangeListener(this, sizeTypes);
        disconnect(slot, nullptr, this, nullptr);
        // A ScrollView's built-in bar steps aside for the one that replaces it.
        if (qobject_cast<QQuickScrollView *>(parent()) && slot->parent() == parent())
            slot->setVisible(false);
    }
    slot = bar;
    if (!bar)
        return;
    bar->setOrientation(orientation);
    QQuickItemPrivate::get(bar)->addChangeListener(this, sizeTypes);
    auto *host = qobject_cast<QQuickItem *>(parent());
    if (host && !bar->parentItem())
        bar->setParentItem(host);
    connectBar(bar);
    syncFromFlickable();
    if (auto *view = qobject_cast<QQuickScrollView *>(parent()))
        view->layoutBars();
    else
        layout();
}

void QQuickScrollAttached::connectBar(QQuickScrollIndicator *bar) {
    connect(bar, &QQuickScrollIndicator::positionChanged, this, [this, bar] { barMoved(bar); });
    connect(bar, &QQuickScrollIndicator::visibleChanged, this, [this] {
        if (auto *view = qobject_cast<QQuickScrollView *>(parent()))
            view->layoutBars();
    });
}

void QQuickScrollAttached::setFlickable(QQuickFlickable *flickable) {
    if (m_flickable == flickable)
        return;
    for (const QMetaObject::Connection &connection : std::as_const(m_flickableConnections))
        disconnect(connection);
    m_flickableConnections.clear();
    constexpr int flickableTypes = QQuickItemChangeListener::Geometry | QQuickItemChangeListener::Destroyed;
    if (m_flickable)
        QQuickItemPrivate::get(m_flickable)->removeChangeListener(this, flickableTypes);
    m_flickable = flickable;
    if (!flickable)
        return;
    QQuickItemPrivate::get(flickable)->addChangeListener(this, flickableTypes);
    QQuickFlickableVisibleArea *area = flickable->visibleArea();
    const auto sync = [this] { syncFromFlickable(); };
    m_flickableConnections << connect(area, &QQuickFlickableVisibleArea::xPositionChanged, this, sync)
                           << connect(area, &QQuickFlickableVisibleArea::yPositionChanged, this, sync)
                           << connect(area, &QQuickFlickableVisibleArea::widthRatioChanged, this, sync)
                           << connect(area, &QQuickFlickableVisibleArea::heightRatioChanged, this, sync)
                           << connect(flickable, &QQuickFlickable::movingHorizontallyChanged, this, sync)
                           << connect(flickable, &QQuickFlickable::movingVerticallyChanged, this, sync);
    area->update();
    syncFromFlickable();
}

void QQuickScrollAttached::syncFromFlickable() {
    if (!m_flickable || m_syncing)
        return;
    m_syncing = true;
    QQuickFlickableVisibleArea *area = m_flickable->visibleArea();
    if (m_horizontal) {
        m_horizontal->setSize(area->widthRatio());
        m_horizontal->setPosition(area->xPosition());
        m_horizontal->setActive(m_flickable->isMovingHorizontally());
    }
    if (m_vertical) {
        m_vertical->setSize(area->heightRatio());
        m_vertical->setPosition(area->yPosition());
        m_vertical->setActive(m_flickable->isMovingVertically());
    }
    m_syncing = false;
}

void QQuickScrollAttached::barMoved(QQuickScrollIndicator *bar) {
    if (!bar || m_syncing || !m_flickable || !m_bars)
        return;
    m_syncing = true;
    if (bar == m_vertical) {
        const qreal content =
            m_flickable->effectiveContentHeight() + m_flickable->topMargin() + m_flickable->bottomMargin();
        m_flickable->setContentY(m_flickable->minYExtent() + bar->position() * content);
    } else if (bar == m_horizontal) {
        const qreal content =
            m_flickable->effectiveContentWidth() + m_flickable->leftMargin() + m_flickable->rightMargin();
        m_flickable->setContentX(m_flickable->minXExtent() + bar->position() * content);
    }
    m_syncing = false;
}

void QQuickScrollAttached::layout() {
    auto *host = qobject_cast<QQuickItem *>(parent());
    if (!host || qobject_cast<QQuickScrollView *>(host))
        return;
    if (m_vertical && m_vertical->parentItem() == host) {
        const qreal w = m_vertical->implicitWidth();
        m_vertical->setPosition(QPointF(host->width() - w, 0));
        m_vertical->setSize(QSizeF(w, host->height()));
    }
    if (m_horizontal && m_horizontal->parentItem() == host) {
        const qreal h = m_horizontal->implicitHeight();
        m_horizontal->setPosition(QPointF(0, host->height() - h));
        m_horizontal->setSize(QSizeF(host->width(), h));
    }
}

void QQuickScrollAttached::itemGeometryChanged(QQuickItem *item, const QRectF &oldGeometry) {
    Q_UNUSED(oldGeometry)
    if (item == parent())
        layout();
}

void QQuickScrollAttached::itemImplicitWidthChanged(QQuickItem *item) {
    Q_UNUSED(item)
    if (auto *view = qobject_cast<QQuickScrollView *>(parent()))
        view->layoutBars();
    else
        layout();
}

void QQuickScrollAttached::itemImplicitHeightChanged(QQuickItem *item) { itemImplicitWidthChanged(item); }

void QQuickScrollAttached::itemDestroyed(QQuickItem *item) {
    if (item == m_flickable) {
        m_flickableConnections.clear();
        m_flickable = nullptr;
    }
    if (item == m_horizontal)
        m_horizontal = nullptr;
    if (item == m_vertical)
        m_vertical = nullptr;
}

QQuickScrollView::QQuickScrollView(QQuickItem *parent) : QQuickPane(parent) {
    setPadding(0);
    setDefaultBackground(nullptr);
    setFocusPolicy(Qt::NoFocus);
    setClip(true);
    auto *flickable = new QQuickFlickable(this);
    useFlickable(flickable, true);
    m_bars = qobject_cast<QQuickScrollAttached *>(qmlAttachedPropertiesObject<QQuickScrollBar>(this, true));
    if (m_bars) {
        auto *vertical = new QQuickScrollBar(this);
        auto *horizontal = new QQuickScrollBar(this);
        m_bars->setVertical(vertical);
        m_bars->setHorizontal(horizontal);
    }
}

QQuickScrollView::~QQuickScrollView() {
    // The pane stops watching its content item; the children of a built-in flickable are watched here.
    if (m_flickable && m_internalFlickable)
        watchContainer(m_flickable->contentItem(), false);
}

QQuickItem *QQuickScrollView::contentContainer() const {
    if (m_flickable && m_internalFlickable)
        return m_flickable->contentItem();
    return contentItem() ? contentItem() : const_cast<QQuickScrollView *>(this);
}

void QQuickScrollView::contentItemChange(QQuickItem *newItem, QQuickItem *oldItem) {
    // The base class would move the old item's children into the new one, which is wrong for flickables: here the
    // children are their insides, so only the watching moves.
    auto *oldFlickable = qobject_cast<QQuickFlickable *>(oldItem);
    watchContainer(oldFlickable && m_internalFlickable ? oldFlickable->contentItem() : oldItem, false);
    if (auto *flickable = qobject_cast<QQuickFlickable *>(newItem)) {
        if (flickable != m_flickable)
            useFlickable(flickable, false);
        watchContainer(m_internalFlickable ? flickable->contentItem() : flickable, true);
    } else {
        watchContainer(newItem, true);
    }
    pickWatchedChild();
}

void QQuickScrollView::useFlickable(QQuickFlickable *flickable, bool internal) {
    if (m_flickable && m_flickable != flickable)
        disconnect(m_flickable, nullptr, this, nullptr);
    m_flickable = flickable;
    m_internalFlickable = internal;
    if (internal) {
        connect(this, &QQuickPane::contentWidthChanged, flickable, [this] { syncContentSize(); });
        connect(this, &QQuickPane::contentHeightChanged, flickable, [this] { syncContentSize(); });
    }
    // An outside flickable comes through setContentItem(), which is already under way.
    if (internal && contentItem() != flickable)
        setDefaultContentItem(flickable);
    connect(flickable, &QQuickFlickable::contentWidthChanged, this, [this] { layoutBars(); });
    connect(flickable, &QQuickFlickable::contentHeightChanged, this, [this] { layoutBars(); });
    if (m_bars)
        m_bars->setFlickable(flickable);
    syncContentSize();
    layoutBars();
}

void QQuickScrollView::syncContentSize() {
    if (!m_flickable || !m_internalFlickable)
        return;
    m_flickable->setContentWidth(contentWidth());
    m_flickable->setContentHeight(contentHeight());
}

qreal QQuickScrollView::effectiveScrollBarWidth() const {
    QQuickScrollIndicator *bar = m_bars ? m_bars->vertical() : nullptr;
    return bar && bar->isVisible() && bar->size() < 1 ? bar->width() : 0;
}

qreal QQuickScrollView::effectiveScrollBarHeight() const {
    QQuickScrollIndicator *bar = m_bars ? m_bars->horizontal() : nullptr;
    return bar && bar->isVisible() && bar->size() < 1 ? bar->height() : 0;
}

void QQuickScrollView::layoutBars() {
    if (!m_bars)
        return;
    QQuickScrollIndicator *vertical = m_bars->vertical();
    QQuickScrollIndicator *horizontal = m_bars->horizontal();
    if (vertical && vertical->parentItem() == this) {
        const qreal w = vertical->implicitWidth();
        vertical->setPosition(QPointF(width() - rightPadding() - w, topPadding()));
        vertical->setSize(QSizeF(w, availableHeight()));
        vertical->setZ(1);
    }
    if (horizontal && horizontal->parentItem() == this) {
        const qreal h = horizontal->implicitHeight();
        horizontal->setPosition(QPointF(leftPadding(), height() - bottomPadding() - h));
        horizontal->setSize(QSizeF(availableWidth(), h));
        horizontal->setZ(1);
    }
    emit effectiveScrollBarWidthChanged();
    emit effectiveScrollBarHeightChanged();
}

void QQuickScrollView::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickPane::geometryChange(newGeometry, oldGeometry);
    layoutBars();
}

void QQuickScrollView::componentComplete() {
    QQuickPane::componentComplete();
    syncContentSize();
    layoutBars();
}

QQmlListProperty<QObject> QQuickScrollView::scrollContentData() {
    return QQmlListProperty<QObject>(this, nullptr, dataAppend, dataCount, dataAt, nullptr);
}

void QQuickScrollView::dataAppend(QQmlListProperty<QObject> *prop, QObject *object) {
    auto *view = static_cast<QQuickScrollView *>(prop->object);
    if (!object)
        return;
    if (auto *flickable = qobject_cast<QQuickFlickable *>(object)) {
        // A Flickable given as content, such as a ListView, scrolls itself in place of the built-in one.
        if (view->m_internalFlickable && view->m_flickable &&
            view->m_flickable->contentItem()->childItems().isEmpty()) {
            view->setContentItem(flickable);
            return;
        }
    }
    if (auto *item = qobject_cast<QQuickItem *>(object)) {
        item->setParentItem(view->contentContainer());
        return;
    }
    QQmlListProperty<QObject> resources = view->resources();
    resources.append(&resources, object);
}

qsizetype QQuickScrollView::dataCount(QQmlListProperty<QObject> *prop) {
    return static_cast<QQuickScrollView *>(prop->object)->contentContainer()->childItems().size();
}

QObject *QQuickScrollView::dataAt(QQmlListProperty<QObject> *prop, qsizetype index) {
    return static_cast<QQuickScrollView *>(prop->object)->contentContainer()->childItems().value(index);
}

#include "moc_qquickscrollbar_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
