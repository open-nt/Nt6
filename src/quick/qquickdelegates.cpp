// MIT License - see LICENSE
#include "qquickdelegates_p.h"

#include <QtGui/qevent.h>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qpainterpath.h>

#include <algorithm>
#include <cmath>

namespace {

using QQuickControlPaint::dimmed;

constexpr int tickInterval = 16;
constexpr qreal dialSize = 100;
constexpr qreal pi = 3.14159265358979323846;

qreal rangePosition(qreal from, qreal to, qreal value) {
    if (qFuzzyCompare(from, to))
        return 0;
    return std::clamp<qreal>((value - from) / (to - from), 0, 1);
}

qreal boundValue(qreal from, qreal to, qreal value) {
    return std::clamp(value, std::min(from, to), std::max(from, to));
}

qreal snapTo(qreal from, qreal to, qreal step, qreal value) {
    if (step <= 0)
        return value;
    return boundValue(from, to, from + std::round((value - from) / step) * step);
}

void paintKnob(QPainter *painter, const QSizeF &size, bool down, bool focus, bool enabled) {
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(
        QPen(focus ? QQuickControlColors::accent() : dimmed(QQuickControlColors::border(), enabled), focus ? 2 : 1));
    painter->setBrush(down ? QQuickControlColors::buttonDown() : QQuickControlColors::base());
    painter->drawEllipse(QRectF(QPointF(), size).adjusted(1, 1, -1, -1));
}

} // namespace

QQuickItemDelegate::QQuickItemDelegate(QQuickItem *parent) : QQuickAbstractButton(parent) {
    setPadding(12);
    setTopPadding(8);
    setBottomPadding(8);
    setSpacing(12);
    setFocusPolicy(Qt::StrongFocus);
    setDefaultBackground(makeVisual(
        [this](QPainter *painter, const QSizeF &size) {
            QColor fill;
            if (m_highlighted)
                fill = QQuickControlColors::accent();
            else if (isDown())
                fill = QQuickControlColors::buttonDown();
            else if (isHovered())
                fill = QQuickControlColors::buttonHovered();
            if (fill.isValid())
                painter->fillRect(QRectF(QPointF(), size), dimmed(fill, isEnabled()));
            if (hasVisualFocus()) {
                painter->setPen(QPen(QQuickControlColors::accent(), 2));
                painter->setBrush(Qt::NoBrush);
                painter->drawRect(QRectF(QPointF(), size).adjusted(1, 1, -1, -1));
            }
        },
        100, 40));
    useDefaultLabel(Qt::AlignLeft | Qt::AlignVCenter);
}

void QQuickItemDelegate::setHighlighted(bool highlighted) {
    if (m_highlighted == highlighted)
        return;
    m_highlighted = highlighted;
    emit highlightedChanged();
    updateVisuals();
}

void QQuickItemDelegate::buttonChange() { updateVisuals(); }

QColor QQuickItemDelegate::defaultLabelColor() const {
    if (!isEnabled())
        return QQuickControlColors::disabledText();
    return m_highlighted ? QQuickControlColors::accentText() : QQuickControlColors::buttonText();
}

QRectF QQuickItemDelegate::contentRect() const {
    // The button's own rectangle makes room for an indicator on the left; a delegate keeps it on the right.
    QRectF rect = QQuickControl::contentRect(); // NOLINT(bugprone-parent-virtual-call)
    if (m_indicator && m_indicator->isVisible())
        rect.setRight(std::max(rect.left(), rect.right() - m_indicator->width() - spacing()));
    return rect;
}

void QQuickItemDelegate::layoutIndicator() {
    if (!m_indicator)
        return;
    if (!QQuickItemPrivate::get(m_indicator)->widthValidFlag || m_ownIndicator)
        m_indicator->setWidth(m_indicator->implicitWidth());
    if (!QQuickItemPrivate::get(m_indicator)->heightValidFlag || m_ownIndicator)
        m_indicator->setHeight(m_indicator->implicitHeight());
    m_indicator->setPosition(QPointF(width() - rightPadding() - m_indicator->width(),
                                     topPadding() + (availableHeight() - m_indicator->height()) / 2));
}

QQuickCheckDelegate::QQuickCheckDelegate(QQuickItem *parent) : QQuickItemDelegate(parent) {
    setCheckable(true);
    setIndicator(makeVisual(
        [this](QPainter *painter, const QSizeF &size) {
            QQuickControlPaint::checkIndicator(painter, size, m_checkState, isDown(), false, isEnabled());
        },
        20, 20));
    m_ownIndicator = true;
}

void QQuickCheckDelegate::setTristate(bool tristate) {
    if (m_tristate == tristate)
        return;
    m_tristate = tristate;
    emit tristateChanged();
}

void QQuickCheckDelegate::setCheckState(Qt::CheckState state) {
    if (state == Qt::PartiallyChecked && !m_tristate)
        setTristate(true);
    if (m_checkState == state)
        return;
    m_checkState = state;
    m_syncing = true;
    setChecked(state != Qt::Unchecked);
    m_syncing = false;
    emit checkStateChanged();
    updateVisuals();
}

void QQuickCheckDelegate::nextCheckState() {
    if (!m_tristate) {
        QQuickItemDelegate::nextCheckState();
        return;
    }
    setCheckState(static_cast<Qt::CheckState>((static_cast<int>(m_checkState) + 1) % 3));
    emit toggled();
}

void QQuickCheckDelegate::buttonChange() {
    if (!m_syncing) {
        const Qt::CheckState state = isChecked() ? Qt::Checked : Qt::Unchecked;
        if (state != m_checkState && !(isChecked() && m_checkState == Qt::PartiallyChecked)) {
            m_checkState = state;
            emit checkStateChanged();
        }
    }
    QQuickItemDelegate::buttonChange();
}

QQuickRadioDelegate::QQuickRadioDelegate(QQuickItem *parent) : QQuickItemDelegate(parent) {
    setCheckable(true);
    setAutoExclusive(true);
    setIndicator(makeVisual(
        [this](QPainter *painter, const QSizeF &size) {
            QQuickControlPaint::radioIndicator(painter, size, isChecked(), isDown(), false, isEnabled());
        },
        20, 20));
    m_ownIndicator = true;
}

QQuickSwitchDelegate::QQuickSwitchDelegate(QQuickItem *parent) : QQuickItemDelegate(parent) {
    setCheckable(true);
    setIndicator(makeVisual(
        [this](QPainter *painter, const QSizeF &size) {
            QQuickControlPaint::switchIndicator(painter, size, m_position, isDown(), false, isEnabled());
        },
        44, 24));
    m_ownIndicator = true;
}

void QQuickSwitchDelegate::setPosition(qreal position) {
    position = std::clamp<qreal>(position, 0, 1);
    if (qFuzzyCompare(1 + m_position, 1 + position))
        return;
    m_position = position;
    emit positionChanged();
    emit visualPositionChanged();
    updateVisuals();
}

void QQuickSwitchDelegate::buttonChange() {
    setPosition(isChecked() ? 1 : 0);
    QQuickItemDelegate::buttonChange();
}

QQuickDelayButton::QQuickDelayButton(QQuickItem *parent) : QQuickButton(parent) {
    setCheckable(true);
    m_timer.setInterval(tickInterval);
    connect(&m_timer, &QTimer::timeout, this, [this] { tick(); });
}

void QQuickDelayButton::setDelay(int delay) {
    delay = std::max(0, delay);
    if (m_delay == delay)
        return;
    m_delay = delay;
    emit delayChanged();
}

void QQuickDelayButton::setProgress(qreal progress) {
    progress = std::clamp<qreal>(progress, 0, 1);
    if (qFuzzyCompare(1 + m_progress, 1 + progress))
        return;
    m_progress = progress;
    emit progressChanged();
    updateVisuals();
    if (qFuzzyCompare(m_progress, 1) && !isChecked()) {
        m_activatedInPress = isDown();
        setChecked(true);
        emit activated();
    }
}

void QQuickDelayButton::tick() {
    if (!isDown()) {
        m_timer.stop();
        return;
    }
    setProgress(m_delay > 0 ? m_progress + qreal(tickInterval) / m_delay : 1);
    if (qFuzzyCompare(m_progress, 1))
        m_timer.stop();
}

void QQuickDelayButton::buttonChange() {
    const bool down = isDown();
    if (down != m_wasDown) {
        m_wasDown = down;
        if (down && !isChecked()) {
            if (m_delay == 0)
                setProgress(1);
            else
                m_timer.start();
        } else if (!down) {
            m_timer.stop();
            if (!isChecked())
                setProgress(0);
        }
    }
    QQuickButton::buttonChange();
}

void QQuickDelayButton::nextCheckState() {
    // Only holding the button checks it; a later click on a checked button unchecks it.
    if (m_activatedInPress) {
        m_activatedInPress = false;
        return;
    }
    if (isChecked()) {
        setChecked(false);
        setProgress(0);
        emit toggled();
    }
}

void QQuickDelayButton::paintBackground(QPainter *painter, const QSizeF &size) {
    QQuickButton::paintBackground(painter, size);
    if (m_progress <= 0)
        return;
    QColor fill = QQuickControlColors::accent();
    fill.setAlphaF(0.45);
    painter->setPen(Qt::NoPen);
    painter->setBrush(dimmed(fill, isEnabled()));
    const QRectF rect = QRectF(QPointF(), size).adjusted(1, 1, -1, -1);
    painter->drawRoundedRect(QRectF(rect.topLeft(), QSizeF(rect.width() * m_progress, rect.height())), m_radius,
                             m_radius);
}

QQuickToolSeparator::QQuickToolSeparator(QQuickItem *parent) : QQuickControl(parent) {
    setPadding(2);
    setDefaultContentItem(makeVisual([](QPainter *painter, const QSizeF &size) {
        painter->fillRect(QRectF(QPointF(), size), QQuickControlColors::mid());
    }));
    sizeLine();
}

void QQuickToolSeparator::sizeLine() {
    if (isVertical()) {
        setTopPadding(8);
        setBottomPadding(8);
        setLeftPadding(2);
        setRightPadding(2);
    } else {
        setLeftPadding(8);
        setRightPadding(8);
        setTopPadding(2);
        setBottomPadding(2);
    }
    if (QQuickItem *line = contentItem(); line && line == m_visuals.value(0).data())
        setItemImplicitSize(line, isVertical() ? 1 : 30, isVertical() ? 24 : 1);
    updateImplicitSize();
}

void QQuickToolSeparator::setOrientation(Qt::Orientation orientation) {
    if (m_orientation == orientation)
        return;
    m_orientation = orientation;
    sizeLine();
    emit orientationChanged();
}

QQuickMenuSeparator::QQuickMenuSeparator(QQuickItem *parent) : QQuickControl(parent) {
    setPadding(2);
    setTopPadding(4);
    setBottomPadding(4);
    setDefaultContentItem(
        makeVisual([](QPainter *painter,
                      const QSizeF &size) { painter->fillRect(QRectF(QPointF(), size), QQuickControlColors::mid()); },
                   188, 1));
}

QQuickRangeSliderNode::QQuickRangeSliderNode(qreal value, QQuickRangeSlider *slider)
    : QObject(slider), m_slider(slider), m_value(value) {}

void QQuickRangeSliderNode::setValue(qreal value) { setValueUnchecked(m_slider->bound(this, value)); }

void QQuickRangeSliderNode::setValueUnchecked(qreal value) {
    if (qFuzzyCompare(1 + m_value, 1 + value))
        return;
    const qreal oldPosition = position();
    const qreal oldVisual = visualPosition();
    m_value = value;
    emit valueChanged();
    if (!qFuzzyCompare(1 + oldPosition, 1 + position()))
        emit positionChanged();
    if (!qFuzzyCompare(1 + oldVisual, 1 + visualPosition()))
        emit visualPositionChanged();
    m_slider->nodeChange();
}

qreal QQuickRangeSliderNode::position() const { return m_slider->positionOf(m_value); }

qreal QQuickRangeSliderNode::visualPosition() const { return m_slider->isVertical() ? 1 - position() : position(); }

void QQuickRangeSliderNode::setHandle(QQuickItem *handle) {
    if (m_handle == handle)
        return;
    if (ownHandle)
        delete m_handle.data();
    ownHandle = false;
    m_handle = handle;
    if (handle)
        handle->setParentItem(m_slider);
    emit handleChanged();
    emit implicitHandleWidthChanged();
    emit implicitHandleHeightChanged();
    m_slider->nodeChange();
}

void QQuickRangeSliderNode::setPressed(bool pressed) {
    if (m_pressed == pressed)
        return;
    m_pressed = pressed;
    emit pressedChanged();
    m_slider->updateVisuals();
}

void QQuickRangeSliderNode::setHovered(bool hovered) {
    if (m_hovered == hovered)
        return;
    m_hovered = hovered;
    emit hoveredChanged();
}

void QQuickRangeSliderNode::increase() { setValue(m_value + m_slider->step()); }

void QQuickRangeSliderNode::decrease() { setValue(m_value - m_slider->step()); }

QQuickRangeSlider::QQuickRangeSlider(QQuickItem *parent) : QQuickControl(parent) {
    setAcceptedMouseButtons(Qt::LeftButton);
    setFocusPolicy(Qt::StrongFocus);
    setPadding(6);
    m_first = new QQuickRangeSliderNode(0, this);
    m_second = new QQuickRangeSliderNode(1, this);
    setDefaultBackground(makeVisual(
        [this](QPainter *painter, const QSizeF &) {
            painter->setRenderHint(QPainter::Antialiasing);
            constexpr qreal groove = 4;
            const QQuickItem *handle = m_first->handle();
            const qreal handleW = handle ? handle->width() : 0;
            const qreal handleH = handle ? handle->height() : 0;
            QRectF track;
            QRectF filled;
            const qreal a = m_first->visualPosition();
            const qreal b = m_second->visualPosition();
            if (isHorizontal()) {
                const qreal y = topPadding() + (availableHeight() - groove) / 2;
                const qreal start = leftPadding() + handleW / 2;
                const qreal length = std::max<qreal>(0, availableWidth() - handleW);
                track = QRectF(start, y, length, groove);
                filled = QRectF(start + length * std::min(a, b), y, length * std::abs(b - a), groove);
            } else {
                const qreal x = leftPadding() + (availableWidth() - groove) / 2;
                const qreal start = topPadding() + handleH / 2;
                const qreal length = std::max<qreal>(0, availableHeight() - handleH);
                track = QRectF(x, start, groove, length);
                filled = QRectF(x, start + length * std::min(a, b), groove, length * std::abs(b - a));
            }
            painter->setPen(Qt::NoPen);
            painter->setBrush(dimmed(QQuickControlColors::mid(), isEnabled()));
            painter->drawRoundedRect(track, groove / 2, groove / 2);
            painter->setBrush(dimmed(QQuickControlColors::accent(), isEnabled()));
            painter->drawRoundedRect(filled, groove / 2, groove / 2);
        },
        200, 20));
    makeKnob(&m_first);
    makeKnob(&m_second);
    layoutHandles();
}

QQuickControlVisual *QQuickRangeSlider::makeKnob(QQuickRangeSliderNode **node) {
    QQuickRangeSliderNode *owner = *node;
    QQuickControlVisual *knob = makeVisual(
        [this, owner](QPainter *painter, const QSizeF &size) {
            paintKnob(painter, size, owner->isPressed(), hasVisualFocus() && m_focusNode == owner, isEnabled());
        },
        20, 20);
    owner->setHandle(knob);
    owner->ownHandle = true;
    return knob;
}

qreal QQuickRangeSlider::positionOf(qreal value) const { return rangePosition(m_from, m_to, value); }

qreal QQuickRangeSlider::valueAt(qreal position) const { return m_from + (m_to - m_from) * position; }

qreal QQuickRangeSlider::snapped(qreal value) const { return snapTo(m_from, m_to, m_stepSize, value); }

qreal QQuickRangeSlider::step() const {
    const qreal step = m_stepSize > 0 ? m_stepSize : std::abs(m_to - m_from) / 10;
    return m_to >= m_from ? step : -step;
}

qreal QQuickRangeSlider::bound(const QQuickRangeSliderNode *node, qreal value) const {
    if (!isComponentComplete())
        return value;
    value = boundValue(m_from, m_to, value);
    const bool ascending = m_to >= m_from;
    if (node == m_first && m_second)
        value = ascending ? std::min(value, m_second->value()) : std::max(value, m_second->value());
    else if (node == m_second && m_first)
        value = ascending ? std::max(value, m_first->value()) : std::min(value, m_first->value());
    return value;
}

void QQuickRangeSlider::nodeChange() {
    layoutHandles();
    updateImplicitSize();
    updateVisuals();
}

void QQuickRangeSlider::setValues(qreal firstValue, qreal secondValue) {
    if (isComponentComplete()) {
        firstValue = boundValue(m_from, m_to, firstValue);
        secondValue = boundValue(m_from, m_to, secondValue);
        if ((m_to >= m_from) ? firstValue > secondValue : firstValue < secondValue)
            std::swap(firstValue, secondValue);
    }
    m_first->setValueUnchecked(firstValue);
    m_second->setValueUnchecked(secondValue);
}

void QQuickRangeSlider::setFrom(qreal from) {
    if (qFuzzyCompare(m_from, from))
        return;
    m_from = from;
    emit fromChanged();
    if (isComponentComplete())
        setValues(m_first->value(), m_second->value());
    emit m_first->positionChanged();
    emit m_second->positionChanged();
    nodeChange();
}

void QQuickRangeSlider::setTo(qreal to) {
    if (qFuzzyCompare(m_to, to))
        return;
    m_to = to;
    emit toChanged();
    if (isComponentComplete())
        setValues(m_first->value(), m_second->value());
    emit m_first->positionChanged();
    emit m_second->positionChanged();
    nodeChange();
}

void QQuickRangeSlider::setStepSize(qreal step) {
    if (qFuzzyCompare(1 + m_stepSize, 1 + step))
        return;
    m_stepSize = step;
    emit stepSizeChanged();
}

void QQuickRangeSlider::setSnapMode(SnapMode mode) {
    if (m_snapMode == mode)
        return;
    m_snapMode = mode;
    emit snapModeChanged();
}

void QQuickRangeSlider::setOrientation(Qt::Orientation orientation) {
    if (m_orientation == orientation)
        return;
    m_orientation = orientation;
    if (QQuickItem *bg = background(); bg && bg == m_visuals.value(0).data())
        setItemImplicitSize(bg, orientation == Qt::Horizontal ? 200 : 20, orientation == Qt::Horizontal ? 20 : 200);
    emit orientationChanged();
    emit m_first->visualPositionChanged();
    emit m_second->visualPositionChanged();
    nodeChange();
}

void QQuickRangeSlider::setLive(bool live) {
    if (m_live == live)
        return;
    m_live = live;
    emit liveChanged();
}

void QQuickRangeSlider::componentComplete() {
    QQuickControl::componentComplete();
    setValues(m_first->value(), m_second->value());
}

void QQuickRangeSlider::layoutHandles() {
    for (QQuickRangeSliderNode *node : {m_first, m_second}) {
        QQuickItem *handle = node ? node->handle() : nullptr;
        if (!handle)
            continue;
        if (node->ownHandle || !QQuickItemPrivate::get(handle)->widthValidFlag)
            handle->setWidth(handle->implicitWidth());
        if (node->ownHandle || !QQuickItemPrivate::get(handle)->heightValidFlag)
            handle->setHeight(handle->implicitHeight());
        const qreal p = node->visualPosition();
        if (isHorizontal())
            handle->setPosition(QPointF(leftPadding() + p * (availableWidth() - handle->width()),
                                        topPadding() + (availableHeight() - handle->height()) / 2));
        else
            handle->setPosition(QPointF(leftPadding() + (availableWidth() - handle->width()) / 2,
                                        topPadding() + p * (availableHeight() - handle->height())));
    }
}

QSizeF QQuickRangeSlider::implicitControlSize() const {
    qreal w = 0;
    qreal h = 0;
    for (QQuickRangeSliderNode *node : {m_first, m_second}) {
        if (node && node->handle()) {
            w = std::max(w, node->handle()->implicitWidth());
            h = std::max(h, node->handle()->implicitHeight());
        }
    }
    return QSizeF(std::max(implicitBackgroundWidth(), w + leftPadding() + rightPadding()),
                  std::max(implicitBackgroundHeight(), h + topPadding() + bottomPadding()));
}

void QQuickRangeSlider::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickControl::geometryChange(newGeometry, oldGeometry);
    layoutHandles();
}

qreal QQuickRangeSlider::positionAt(const QPointF &point) const {
    const QQuickItem *handle = m_first->handle();
    if (isHorizontal()) {
        const qreal handleW = handle ? handle->width() : 0;
        const qreal length = availableWidth() - handleW;
        return length > 0 ? std::clamp<qreal>((point.x() - leftPadding() - handleW / 2) / length, 0, 1) : 0;
    }
    const qreal handleH = handle ? handle->height() : 0;
    const qreal length = availableHeight() - handleH;
    return length > 0 ? 1 - std::clamp<qreal>((point.y() - topPadding() - handleH / 2) / length, 0, 1) : 0;
}

void QQuickRangeSlider::moveNode(QQuickRangeSliderNode *node, qreal value) {
    if (m_snapMode == SnapAlways)
        value = snapped(value);
    if (!m_live)
        return;
    const qreal old = node->value();
    node->setValue(value);
    if (!qFuzzyCompare(1 + old, 1 + node->value()))
        emit node->moved();
}

void QQuickRangeSlider::mousePressEvent(QMouseEvent *event) {
    QQuickControl::mousePressEvent(event);
    const QPointF pos = event->position();
    QQuickRangeSliderNode *picked = nullptr;
    // A press on a handle takes that handle; elsewhere the nearer handle jumps to the press.
    for (QQuickRangeSliderNode *node : {m_second, m_first}) {
        QQuickItem *handle = node->handle();
        if (handle && handle->contains(mapToItem(handle, pos))) {
            picked = node;
            break;
        }
    }
    const qreal value = valueAt(positionAt(pos));
    if (!picked) {
        const qreal d1 = std::abs(value - m_first->value());
        const qreal d2 = std::abs(value - m_second->value());
        picked = d2 < d1 || (qFuzzyCompare(1 + d1, 1 + d2) && value > m_second->value()) ? m_second : m_first;
        moveNode(picked, value);
        m_pressOffset = 0;
    } else {
        m_pressOffset = picked->value() - value;
    }
    m_pressedNode = picked;
    m_focusNode = picked;
    picked->setPressed(true);
    setKeepMouseGrab(true);
    event->accept();
}

void QQuickRangeSlider::mouseMoveEvent(QMouseEvent *event) {
    if (!m_pressedNode) {
        event->ignore();
        return;
    }
    moveNode(m_pressedNode, valueAt(positionAt(event->position())) + m_pressOffset);
    event->accept();
}

void QQuickRangeSlider::mouseReleaseEvent(QMouseEvent *event) {
    if (!m_pressedNode) {
        event->ignore();
        return;
    }
    QQuickRangeSliderNode *node = m_pressedNode;
    qreal value = valueAt(positionAt(event->position())) + m_pressOffset;
    if (m_snapMode != NoSnap)
        value = snapped(value);
    const qreal old = node->value();
    node->setValue(value);
    if (!qFuzzyCompare(1 + old, 1 + node->value()) && (!m_live || m_snapMode == SnapOnRelease))
        emit node->moved();
    m_pressedNode = nullptr;
    node->setPressed(false);
    setKeepMouseGrab(false);
    event->accept();
}

void QQuickRangeSlider::mouseUngrabEvent() {
    if (m_pressedNode)
        m_pressedNode->setPressed(false);
    m_pressedNode = nullptr;
    setKeepMouseGrab(false);
}

void QQuickRangeSlider::focusInEvent(QFocusEvent *event) {
    if (!m_focusNode)
        m_focusNode = m_first;
    QQuickControl::focusInEvent(event);
}

void QQuickRangeSlider::keyPressEvent(QKeyEvent *event) {
    QQuickRangeSliderNode *node = m_focusNode ? m_focusNode : m_first;
    const qreal old = node->value();
    switch (event->key()) {
    case Qt::Key_Left:
    case Qt::Key_Down:
        node->decrease();
        break;
    case Qt::Key_Right:
    case Qt::Key_Up:
        node->increase();
        break;
    case Qt::Key_Tab:
        if (node == m_first) {
            m_focusNode = m_second;
            updateVisuals();
            event->accept();
            return;
        }
        QQuickControl::keyPressEvent(event);
        return;
    case Qt::Key_Backtab:
        if (node == m_second) {
            m_focusNode = m_first;
            updateVisuals();
            event->accept();
            return;
        }
        QQuickControl::keyPressEvent(event);
        return;
    default:
        QQuickControl::keyPressEvent(event);
        return;
    }
    if (!qFuzzyCompare(1 + old, 1 + node->value()))
        emit node->moved();
    event->accept();
}

QQuickDial::QQuickDial(QQuickItem *parent) : QQuickControl(parent) {
    setAcceptedMouseButtons(Qt::LeftButton);
    setFocusPolicy(Qt::StrongFocus);
    setDefaultBackground(makeVisual(
        [this](QPainter *painter, const QSizeF &size) {
            painter->setRenderHint(QPainter::Antialiasing);
            const qreal side = std::min(size.width(), size.height());
            const QRectF circle((size.width() - side) / 2 + 2, (size.height() - side) / 2 + 2, side - 4, side - 4);
            painter->setPen(QPen(hasVisualFocus() ? QQuickControlColors::accent()
                                                  : dimmed(QQuickControlColors::border(), isEnabled()),
                                 hasVisualFocus() ? 2 : 1));
            painter->setBrush(QQuickControlColors::base());
            painter->drawEllipse(circle);
            // The arc from the start angle to the value, in the accent colour. Angles here count clockwise from
            // twelve o'clock, as Qt's do; QPainter counts counter-clockwise from three o'clock in sixteenths.
            const QRectF arc = circle.adjusted(5, 5, -5, -5);
            painter->setPen(QPen(dimmed(QQuickControlColors::accent(), isEnabled()), 3, Qt::SolidLine, Qt::RoundCap));
            const auto start = static_cast<int>(std::lround((90 - m_startAngle) * 16));
            const auto span = static_cast<int>(std::lround(-(angle() - m_startAngle) * 16));
            painter->drawArc(arc, start, span);
        },
        dialSize, dialSize));
    QQuickControlVisual *knob = makeVisual(
        [this](QPainter *painter, const QSizeF &size) {
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(Qt::NoPen);
            painter->setBrush(m_pressed ? QQuickControlColors::accent().darker(120)
                                        : dimmed(QQuickControlColors::accent(), isEnabled()));
            painter->drawEllipse(QRectF(QPointF(), size));
        },
        12, 12);
    m_handle = knob;
    m_ownHandle = true;
    layoutHandle();
}

void QQuickDial::setFrom(qreal from) {
    if (qFuzzyCompare(m_from, from))
        return;
    const qreal oldPosition = position();
    const qreal oldAngle = angle();
    m_from = from;
    emit fromChanged();
    if (isComponentComplete())
        setValue(m_value);
    valueChange(oldPosition, oldAngle);
}

void QQuickDial::setTo(qreal to) {
    if (qFuzzyCompare(m_to, to))
        return;
    const qreal oldPosition = position();
    const qreal oldAngle = angle();
    m_to = to;
    emit toChanged();
    if (isComponentComplete())
        setValue(m_value);
    valueChange(oldPosition, oldAngle);
}

void QQuickDial::setValue(qreal value) {
    if (isComponentComplete())
        value = boundValue(m_from, m_to, value);
    if (qFuzzyCompare(1 + m_value, 1 + value))
        return;
    const qreal oldPosition = position();
    const qreal oldAngle = angle();
    m_value = value;
    emit valueChanged();
    valueChange(oldPosition, oldAngle);
}

void QQuickDial::valueChange(qreal oldPosition, qreal oldAngle) {
    if (!qFuzzyCompare(1 + oldPosition, 1 + position()))
        emit positionChanged();
    if (!qFuzzyCompare(1 + oldAngle, 1 + angle()))
        emit angleChanged();
    layoutHandle();
    updateVisuals();
}

qreal QQuickDial::position() const { return rangePosition(m_from, m_to, m_value); }

qreal QQuickDial::angle() const { return m_startAngle + position() * (m_endAngle - m_startAngle); }

void QQuickDial::setStartAngle(qreal angle) {
    if (qFuzzyCompare(1 + m_startAngle, 1 + angle))
        return;
    const qreal oldAngle = this->angle();
    m_startAngle = angle;
    emit startAngleChanged();
    valueChange(position(), oldAngle);
}

void QQuickDial::setEndAngle(qreal angle) {
    if (qFuzzyCompare(1 + m_endAngle, 1 + angle))
        return;
    const qreal oldAngle = this->angle();
    m_endAngle = angle;
    emit endAngleChanged();
    valueChange(position(), oldAngle);
}

void QQuickDial::setStepSize(qreal step) {
    if (qFuzzyCompare(1 + m_stepSize, 1 + step))
        return;
    m_stepSize = step;
    emit stepSizeChanged();
}

void QQuickDial::setSnapMode(SnapMode mode) {
    if (m_snapMode == mode)
        return;
    m_snapMode = mode;
    emit snapModeChanged();
}

void QQuickDial::setInputMode(InputMode mode) {
    if (m_inputMode == mode)
        return;
    m_inputMode = mode;
    emit inputModeChanged();
}

void QQuickDial::setWrap(bool wrap) {
    if (m_wrap == wrap)
        return;
    m_wrap = wrap;
    emit wrapChanged();
}

void QQuickDial::setLive(bool live) {
    if (m_live == live)
        return;
    m_live = live;
    emit liveChanged();
}

void QQuickDial::setHandle(QQuickItem *handle) {
    if (m_handle == handle)
        return;
    if (m_ownHandle)
        delete m_handle.data();
    m_handle = handle;
    m_ownHandle = false;
    if (handle)
        handle->setParentItem(this);
    layoutHandle();
    emit handleChanged();
}

void QQuickDial::setPressed(bool pressed) {
    if (m_pressed == pressed)
        return;
    m_pressed = pressed;
    emit pressedChanged();
    updateVisuals();
}

qreal QQuickDial::snapped(qreal value) const { return snapTo(m_from, m_to, m_stepSize, value); }

void QQuickDial::increase() {
    const qreal step = m_stepSize > 0 ? m_stepSize : (m_to - m_from) / 10;
    setValue(m_value + step);
}

void QQuickDial::decrease() {
    const qreal step = m_stepSize > 0 ? m_stepSize : (m_to - m_from) / 10;
    setValue(m_value - step);
}

void QQuickDial::layoutHandle() {
    if (!m_handle)
        return;
    if (m_ownHandle || !QQuickItemPrivate::get(m_handle)->widthValidFlag)
        m_handle->setWidth(m_handle->implicitWidth());
    if (m_ownHandle || !QQuickItemPrivate::get(m_handle)->heightValidFlag)
        m_handle->setHeight(m_handle->implicitHeight());
    const qreal side = std::min(width(), height());
    const qreal radius = side / 2 - 2 - 5 - std::max(m_handle->width(), m_handle->height()) / 2 - 4;
    const qreal radians = angle() * pi / 180;
    const QPointF centre(width() / 2, height() / 2);
    m_handle->setPosition(QPointF(centre.x() + radius * std::sin(radians) - m_handle->width() / 2,
                                  centre.y() - radius * std::cos(radians) - m_handle->height() / 2));
}

QSizeF QQuickDial::implicitControlSize() const {
    return QSizeF(std::max(implicitBackgroundWidth(), leftPadding() + rightPadding()),
                  std::max(implicitBackgroundHeight(), topPadding() + bottomPadding()));
}

void QQuickDial::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickControl::geometryChange(newGeometry, oldGeometry);
    layoutHandle();
}

void QQuickDial::componentComplete() {
    QQuickControl::componentComplete();
    setValue(m_value);
    layoutHandle();
}

qreal QQuickDial::positionAt(const QPointF &point) const {
    if (m_inputMode == Horizontal || m_inputMode == Vertical) {
        // The linear modes move the whole range over the width (or height) of the dial.
        const qreal extent = m_inputMode == Horizontal ? width() : height();
        if (extent <= 0)
            return m_pressPosition;
        const qreal delta = m_inputMode == Horizontal ? point.x() - m_pressPoint.x() : m_pressPoint.y() - point.y();
        return std::clamp<qreal>(m_pressPosition + delta / extent, 0, 1);
    }
    const qreal dx = point.x() - width() / 2;
    const qreal dy = height() / 2 - point.y();
    // Clockwise from twelve o'clock, in degrees from -180 to 180.
    const qreal degrees = std::atan2(dx, dy) * 180 / pi;
    const qreal span = m_endAngle - m_startAngle;
    if (qFuzzyIsNull(span))
        return 0;
    qreal position = (degrees - m_startAngle) / span;
    if (position < 0 || position > 1) {
        // Outside the arc: the nearer end, unless the dial wraps.
        if (m_wrap)
            position -= std::floor(position);
        else
            position = std::abs(position - 1) < std::abs(position) ? 1 : 0;
    }
    return std::clamp<qreal>(position, 0, 1);
}

void QQuickDial::moveTo(qreal value) {
    if (m_snapMode == SnapAlways)
        value = snapped(value);
    if (!m_live)
        return;
    const qreal old = m_value;
    setValue(value);
    if (!qFuzzyCompare(1 + old, 1 + m_value))
        emit moved();
}

void QQuickDial::mousePressEvent(QMouseEvent *event) {
    QQuickControl::mousePressEvent(event);
    m_pressPoint = event->position();
    m_pressPosition = position();
    setPressed(true);
    setKeepMouseGrab(true);
    if (m_inputMode == Circular) {
        const qreal p = positionAt(event->position());
        m_lastPosition = p;
        moveTo(valueAt(p));
    }
    event->accept();
}

void QQuickDial::mouseMoveEvent(QMouseEvent *event) {
    if (!m_pressed) {
        event->ignore();
        return;
    }
    qreal p = positionAt(event->position());
    // Without wrap, the value does not jump across the gap between the ends.
    if (m_inputMode == Circular && !m_wrap && std::abs(p - m_lastPosition) > 0.5)
        p = m_lastPosition;
    m_lastPosition = p;
    moveTo(valueAt(p));
    event->accept();
}

void QQuickDial::mouseReleaseEvent(QMouseEvent *event) {
    if (!m_pressed) {
        event->ignore();
        return;
    }
    if (m_snapMode != NoSnap) {
        const qreal old = m_value;
        setValue(snapped(m_value));
        if (!qFuzzyCompare(1 + old, 1 + m_value))
            emit moved();
    }
    setPressed(false);
    setKeepMouseGrab(false);
    event->accept();
}

void QQuickDial::mouseUngrabEvent() {
    setPressed(false);
    setKeepMouseGrab(false);
}

void QQuickDial::keyPressEvent(QKeyEvent *event) {
    const qreal old = m_value;
    switch (event->key()) {
    case Qt::Key_Left:
    case Qt::Key_Down:
        decrease();
        break;
    case Qt::Key_Right:
    case Qt::Key_Up:
        increase();
        break;
    case Qt::Key_Home:
        setValue(m_from);
        break;
    case Qt::Key_End:
        setValue(m_to);
        break;
    default:
        QQuickControl::keyPressEvent(event);
        return;
    }
    if (!qFuzzyCompare(1 + old, 1 + m_value))
        emit moved();
    event->accept();
}

void QQuickDial::wheelEvent(QWheelEvent *event) {
    const int delta = event->angleDelta().y() != 0 ? event->angleDelta().y() : event->angleDelta().x();
    if (delta == 0) {
        event->ignore();
        return;
    }
    const qreal old = m_value;
    if (delta > 0)
        increase();
    else
        decrease();
    if (!qFuzzyCompare(1 + old, 1 + m_value))
        emit moved();
    event->accept();
}

QQuickTumbler::QQuickTumbler(QQuickItem *parent) : QQuickControl(parent) {
    setAcceptedMouseButtons(Qt::LeftButton);
    setFocusPolicy(Qt::StrongFocus);
    setDefaultContentItem(makeVisual([this](QPainter *painter, const QSizeF &size) {
        if (m_entries.isEmpty())
            return;
        painter->setFont(font());
        const qreal row = size.height() / std::max(1, m_visibleItemCount);
        const qreal middle = size.height() / 2 - row / 2;
        const int whole = static_cast<int>(std::floor(m_offset));
        const qreal fraction = m_offset - whole;
        const int around = m_visibleItemCount / 2 + 1;
        for (int i = -around; i <= around; ++i) {
            int index = whole + i;
            if (wrap())
                index = normalized(index);
            else if (index < 0 || index >= count())
                continue;
            const qreal y = middle + (i - fraction) * row;
            // Entries fade towards the edges of the wheel.
            const qreal distance = std::abs(y - middle) / std::max<qreal>(1, size.height() / 2);
            QColor color = QQuickControlColors::windowText();
            color.setAlphaF(std::clamp<qreal>(1 - distance * 0.7, 0.15, 1) * (isEnabled() ? 1 : 0.5));
            painter->setPen(color);
            painter->drawText(QRectF(0, y, size.width(), row), Qt::AlignCenter, textAt(index));
        }
    }));
}

qreal QQuickTumbler::rowHeight() const { return QFontMetricsF(font()).height() + 16; }

QSizeF QQuickTumbler::implicitControlSize() const {
    qreal widest = 0;
    const QFontMetricsF metrics(font());
    for (int i = 0; i < count(); ++i)
        widest = std::max(widest, metrics.horizontalAdvance(textAt(i)));
    return QSizeF(std::max<qreal>(60, widest + 24) + leftPadding() + rightPadding(),
                  rowHeight() * m_visibleItemCount + topPadding() + bottomPadding());
}

void QQuickTumbler::fontChange() {
    QQuickControl::fontChange();
    updateImplicitSize();
    updateVisuals();
}

void QQuickTumbler::setModel(const QVariant &model) {
    if (m_model == model)
        return;
    m_model = model;
    emit modelChanged();
    rebuild();
}

void QQuickTumbler::rebuild() {
    const int oldCount = count();
    m_entries.clear();
    if (m_model.typeId() == QMetaType::QStringList) {
        for (const QString &text : m_model.toStringList())
            m_entries.append(text);
    } else if (m_model.canConvert<QVariantList>() && m_model.typeId() != QMetaType::QString) {
        m_entries = m_model.toList();
    } else if (m_model.typeId() == QMetaType::Int || m_model.typeId() == QMetaType::Double ||
               m_model.typeId() == QMetaType::LongLong) {
        const int n = std::max(0, m_model.toInt());
        for (int i = 0; i < n; ++i)
            m_entries.append(i);
    }
    if (oldCount != count()) {
        emit countChanged();
        if (m_wrap < 0)
            emit wrapChanged();
    }
    updateImplicitSize();
    if (isComponentComplete()) {
        if (m_currentIndex >= count() || (m_currentIndex < 0 && count() > 0))
            setCurrentIndex(count() > 0 ? 0 : -1);
        else
            updateVisuals();
    }
}

QString QQuickTumbler::textAt(int index) const {
    const QVariant entry = m_entries.value(index);
    if (entry.typeId() == QMetaType::QVariantMap) {
        const QVariantMap map = entry.toMap();
        return map.value(QStringLiteral("text"), map.value(QStringLiteral("modelData"))).toString();
    }
    return entry.toString();
}

int QQuickTumbler::normalized(int index) const {
    const int n = count();
    if (n <= 0)
        return -1;
    return ((index % n) + n) % n;
}

void QQuickTumbler::setCurrentIndex(int index) {
    if (!isComponentComplete()) {
        m_pendingIndex = index;
        return;
    }
    index = count() > 0 ? std::clamp(index, 0, count() - 1) : -1;
    m_offset = index;
    updateVisuals();
    if (m_currentIndex == index)
        return;
    m_currentIndex = index;
    emit currentIndexChanged();
}

void QQuickTumbler::setVisibleItemCount(int count) {
    count = std::max(1, count);
    if (m_visibleItemCount == count)
        return;
    m_visibleItemCount = count;
    emit visibleItemCountChanged();
    updateImplicitSize();
    updateVisuals();
}

bool QQuickTumbler::wrap() const { return m_wrap < 0 ? count() >= m_visibleItemCount : m_wrap != 0; }

void QQuickTumbler::setWrap(bool wrap) {
    const bool was = this->wrap();
    m_wrap = wrap ? 1 : 0;
    if (was != this->wrap()) {
        emit wrapChanged();
        settle();
    }
}

void QQuickTumbler::resetWrap() {
    const bool was = wrap();
    m_wrap = -1;
    if (was != wrap()) {
        emit wrapChanged();
        settle();
    }
}

void QQuickTumbler::componentComplete() {
    QQuickControl::componentComplete();
    const int index = m_pendingIndex >= 0 ? m_pendingIndex : (count() > 0 ? 0 : -1);
    m_pendingIndex = -1;
    m_currentIndex = -2;
    setCurrentIndex(index);
}

void QQuickTumbler::setMoving(bool moving) {
    if (m_moving == moving)
        return;
    m_moving = moving;
    emit movingChanged();
}

void QQuickTumbler::settle() {
    if (count() <= 0)
        return;
    int index = static_cast<int>(std::lround(m_offset));
    index = wrap() ? normalized(index) : std::clamp(index, 0, count() - 1);
    setMoving(false);
    setCurrentIndex(index);
}

void QQuickTumbler::mousePressEvent(QMouseEvent *event) {
    QQuickControl::mousePressEvent(event);
    m_pressed = true;
    m_pressY = event->position().y();
    m_pressOffset = m_offset;
    setKeepMouseGrab(true);
    event->accept();
}

void QQuickTumbler::mouseMoveEvent(QMouseEvent *event) {
    if (!m_pressed || count() <= 0) {
        event->ignore();
        return;
    }
    const qreal row = availableHeight() / std::max(1, m_visibleItemCount);
    if (row <= 0)
        return;
    qreal offset = m_pressOffset - (event->position().y() - m_pressY) / row;
    if (!wrap())
        offset = std::clamp<qreal>(offset, 0, count() - 1);
    if (!qFuzzyCompare(1 + offset, 1 + m_offset)) {
        m_offset = offset;
        setMoving(true);
        updateVisuals();
    }
    event->accept();
}

void QQuickTumbler::mouseReleaseEvent(QMouseEvent *event) {
    if (!m_pressed) {
        event->ignore();
        return;
    }
    m_pressed = false;
    setKeepMouseGrab(false);
    if (!m_moving && count() > 0) {
        // A click above or below the middle turns the wheel to that entry.
        const qreal row = availableHeight() / std::max(1, m_visibleItemCount);
        if (row > 0) {
            const qreal fromMiddle = event->position().y() - topPadding() - availableHeight() / 2;
            m_offset += std::round(fromMiddle / row);
            if (!wrap())
                m_offset = std::clamp<qreal>(m_offset, 0, count() - 1);
        }
    }
    settle();
    event->accept();
}

void QQuickTumbler::mouseUngrabEvent() {
    m_pressed = false;
    setKeepMouseGrab(false);
    settle();
}

void QQuickTumbler::keyPressEvent(QKeyEvent *event) {
    if (count() <= 0) {
        QQuickControl::keyPressEvent(event);
        return;
    }
    int step = 0;
    if (event->key() == Qt::Key_Down)
        step = 1;
    else if (event->key() == Qt::Key_Up)
        step = -1;
    if (step == 0) {
        QQuickControl::keyPressEvent(event);
        return;
    }
    const int index = m_currentIndex + step;
    setCurrentIndex(wrap() ? normalized(index) : std::clamp(index, 0, count() - 1));
    event->accept();
}

void QQuickTumbler::wheelEvent(QWheelEvent *event) {
    const int delta = event->angleDelta().y();
    if (delta == 0 || count() <= 0) {
        event->ignore();
        return;
    }
    const int index = m_currentIndex + (delta > 0 ? -1 : 1);
    setCurrentIndex(wrap() ? normalized(index) : std::clamp(index, 0, count() - 1));
    event->accept();
}

#include "moc_qquickdelegates_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
