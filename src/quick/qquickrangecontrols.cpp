// MIT License - see LICENSE
#include "qquickcontrol_p.h"

#include <QtGui/qevent.h>

#include <algorithm>
#include <cmath>

namespace {

constexpr int repeatDelay = 300;
constexpr int repeatInterval = 100;

QColor dimmed(QColor color, bool enabled) {
    if (!enabled)
        color.setAlphaF(color.alphaF() * 0.5);
    return color;
}

qreal rangePosition(qreal from, qreal to, qreal value) {
    if (qFuzzyCompare(from, to))
        return 0;
    return std::clamp<qreal>((value - from) / (to - from), 0, 1);
}

qreal boundValue(qreal from, qreal to, qreal value) {
    return std::clamp(value, std::min(from, to), std::max(from, to));
}

} // namespace

QQuickSlider::QQuickSlider(QQuickItem *parent) : QQuickControl(parent) {
    setAcceptedMouseButtons(Qt::LeftButton);
    setFocusPolicy(Qt::StrongFocus);
    setPadding(6);
    setDefaultBackground(makeVisual(
        [this](QPainter *painter, const QSizeF &size) {
            painter->setRenderHint(QPainter::Antialiasing);
            constexpr qreal groove = 4;
            const qreal handleW = m_handle ? m_handle->width() : 0;
            const qreal handleH = m_handle ? m_handle->height() : 0;
            QRectF track;
            QRectF filled;
            if (isHorizontal()) {
                const qreal y = topPadding() + (availableHeight() - groove) / 2;
                const qreal start = leftPadding() + handleW / 2;
                const qreal length = std::max<qreal>(0, availableWidth() - handleW);
                track = QRectF(start, y, length, groove);
                filled = QRectF(start, y, length * visualPosition(), groove);
            } else {
                const qreal x = leftPadding() + (availableWidth() - groove) / 2;
                const qreal start = topPadding() + handleH / 2;
                const qreal length = std::max<qreal>(0, availableHeight() - handleH);
                track = QRectF(x, start, groove, length);
                filled = QRectF(x, start + length * visualPosition(), groove, length * (1 - visualPosition()));
            }
            Q_UNUSED(size)
            painter->setPen(Qt::NoPen);
            painter->setBrush(dimmed(QQuickControlColors::mid(), isEnabled()));
            painter->drawRoundedRect(track, groove / 2, groove / 2);
            painter->setBrush(dimmed(QQuickControlColors::accent(), isEnabled()));
            painter->drawRoundedRect(filled, groove / 2, groove / 2);
        },
        200, 20));
    QQuickControlVisual *knob = makeVisual(
        [this](QPainter *painter, const QSizeF &size) {
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(QPen(hasVisualFocus() ? QQuickControlColors::accent()
                                                  : dimmed(QQuickControlColors::border(), isEnabled()),
                                 hasVisualFocus() ? 2 : 1));
            painter->setBrush(m_pressed ? QQuickControlColors::buttonDown() : QQuickControlColors::base());
            painter->drawEllipse(QRectF(QPointF(), size).adjusted(1, 1, -1, -1));
        },
        20, 20);
    m_handle = knob;
    m_ownHandle = true;
    layoutHandle();
}

void QQuickSlider::setFrom(qreal from) {
    if (qFuzzyCompare(m_from, from))
        return;
    const qreal oldPos = position();
    const qreal oldVisual = visualPosition();
    m_from = from;
    emit fromChanged();
    if (isComponentComplete())
        setValue(m_value);
    positionChange(oldPos, oldVisual);
}

void QQuickSlider::setTo(qreal to) {
    if (qFuzzyCompare(m_to, to))
        return;
    const qreal oldPos = position();
    const qreal oldVisual = visualPosition();
    m_to = to;
    emit toChanged();
    if (isComponentComplete())
        setValue(m_value);
    positionChange(oldPos, oldVisual);
}

void QQuickSlider::setValue(qreal value) {
    if (isComponentComplete())
        value = boundValue(m_from, m_to, value);
    if (qFuzzyCompare(m_value, value))
        return;
    const qreal oldPos = position();
    const qreal oldVisual = visualPosition();
    m_value = value;
    emit valueChanged();
    positionChange(oldPos, oldVisual);
}

void QQuickSlider::positionChange(qreal oldPosition, qreal oldVisual) {
    if (!qFuzzyCompare(oldPosition, position()))
        emit positionChanged();
    if (!qFuzzyCompare(oldVisual, visualPosition()))
        emit visualPositionChanged();
    layoutHandle();
    updateVisuals();
}

qreal QQuickSlider::position() const { return rangePosition(m_from, m_to, m_value); }

qreal QQuickSlider::visualPosition() const { return isVertical() ? 1 - position() : position(); }

void QQuickSlider::setStepSize(qreal step) {
    if (qFuzzyCompare(m_stepSize, step))
        return;
    m_stepSize = step;
    emit stepSizeChanged();
}

void QQuickSlider::setSnapMode(SnapMode mode) {
    if (m_snapMode == mode)
        return;
    m_snapMode = mode;
    emit snapModeChanged();
}

void QQuickSlider::setOrientation(Qt::Orientation orientation) {
    if (m_orientation == orientation)
        return;
    m_orientation = orientation;
    if (QQuickItem *bg = background(); bg && m_ownHandle)
        setItemImplicitSize(bg, orientation == Qt::Horizontal ? 200 : 20, orientation == Qt::Horizontal ? 20 : 200);
    emit orientationChanged();
    emit visualPositionChanged();
    layoutHandle();
    updateImplicitSize();
    updateVisuals();
}

void QQuickSlider::setLive(bool live) {
    if (m_live == live)
        return;
    m_live = live;
    emit liveChanged();
}

void QQuickSlider::setHandle(QQuickItem *handle) {
    if (m_handle == handle)
        return;
    if (m_ownHandle)
        delete m_handle.data();
    m_handle = handle;
    m_ownHandle = false;
    if (handle)
        handle->setParentItem(this);
    layoutHandle();
    updateImplicitSize();
    emit handleChanged();
}

qreal QQuickSlider::valueAt(qreal position) const { return m_from + (m_to - m_from) * position; }

qreal QQuickSlider::snapped(qreal value) const {
    if (m_stepSize <= 0)
        return value;
    const qreal steps = std::round((value - m_from) / m_stepSize);
    return boundValue(m_from, m_to, m_from + steps * m_stepSize);
}

void QQuickSlider::increase() {
    const qreal step = m_stepSize > 0 ? m_stepSize : (m_to - m_from) / 10;
    setValue(m_value + (m_to >= m_from ? step : -step));
}

void QQuickSlider::decrease() {
    const qreal step = m_stepSize > 0 ? m_stepSize : (m_to - m_from) / 10;
    setValue(m_value - (m_to >= m_from ? step : -step));
}

void QQuickSlider::layoutHandle() {
    if (!m_handle)
        return;
    if (m_ownHandle || !QQuickItemPrivate::get(m_handle)->widthValidFlag)
        m_handle->setWidth(m_handle->implicitWidth());
    if (m_ownHandle || !QQuickItemPrivate::get(m_handle)->heightValidFlag)
        m_handle->setHeight(m_handle->implicitHeight());
    if (isHorizontal())
        m_handle->setPosition(QPointF(leftPadding() + visualPosition() * (availableWidth() - m_handle->width()),
                                      topPadding() + (availableHeight() - m_handle->height()) / 2));
    else
        m_handle->setPosition(QPointF(leftPadding() + (availableWidth() - m_handle->width()) / 2,
                                      topPadding() + visualPosition() * (availableHeight() - m_handle->height())));
}

QSizeF QQuickSlider::implicitControlSize() const {
    const qreal handleW = m_handle ? m_handle->implicitWidth() : 0;
    const qreal handleH = m_handle ? m_handle->implicitHeight() : 0;
    return QSizeF(std::max(implicitBackgroundWidth(), handleW + leftPadding() + rightPadding()),
                  std::max(implicitBackgroundHeight(), handleH + topPadding() + bottomPadding()));
}

void QQuickSlider::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickControl::geometryChange(newGeometry, oldGeometry);
    layoutHandle();
}

qreal QQuickSlider::positionAt(const QPointF &point) const {
    if (isHorizontal()) {
        const qreal handleW = m_handle ? m_handle->width() : 0;
        const qreal length = availableWidth() - handleW;
        if (length <= 0)
            return 0;
        return std::clamp<qreal>((point.x() - leftPadding() - handleW / 2) / length, 0, 1);
    }
    const qreal handleH = m_handle ? m_handle->height() : 0;
    const qreal length = availableHeight() - handleH;
    if (length <= 0)
        return 0;
    return 1 - std::clamp<qreal>((point.y() - topPadding() - handleH / 2) / length, 0, 1);
}

void QQuickSlider::moveTo(qreal value) {
    if (m_snapMode == SnapAlways)
        value = snapped(value);
    m_pending = value;
    if (!m_live)
        return;
    const qreal old = m_value;
    setValue(value);
    if (!qFuzzyCompare(old, m_value))
        emit moved();
}

void QQuickSlider::mousePressEvent(QMouseEvent *event) {
    QQuickControl::mousePressEvent(event);
    m_pressed = true;
    m_pressValue = m_value;
    emit pressedChanged();
    moveTo(valueAt(positionAt(event->position())));
    updateVisuals();
}

void QQuickSlider::mouseMoveEvent(QMouseEvent *event) {
    if (!m_pressed) {
        event->ignore();
        return;
    }
    moveTo(valueAt(positionAt(event->position())));
    event->accept();
}

void QQuickSlider::mouseReleaseEvent(QMouseEvent *event) {
    if (!m_pressed) {
        event->ignore();
        return;
    }
    qreal value = valueAt(positionAt(event->position()));
    if (m_snapMode != NoSnap)
        value = snapped(value);
    const qreal old = m_value;
    setValue(value);
    if (!qFuzzyCompare(old, m_value) && (!m_live || m_snapMode == SnapOnRelease))
        emit moved();
    m_pressed = false;
    emit pressedChanged();
    updateVisuals();
    event->accept();
}

void QQuickSlider::mouseUngrabEvent() {
    if (!m_pressed)
        return;
    m_pressed = false;
    emit pressedChanged();
    updateVisuals();
}

void QQuickSlider::keyPressEvent(QKeyEvent *event) {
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
    if (!qFuzzyCompare(old, m_value))
        emit moved();
    event->accept();
}

void QQuickSlider::wheelEvent(QWheelEvent *event) {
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
    if (!qFuzzyCompare(old, m_value))
        emit moved();
    event->accept();
}

QQuickProgressBar::QQuickProgressBar(QQuickItem *parent) : QQuickControl(parent) {
    setDefaultBackground(makeVisual(
        [this](QPainter *painter, const QSizeF &size) {
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(Qt::NoPen);
            painter->setBrush(dimmed(QQuickControlColors::mid(), isEnabled()));
            painter->drawRoundedRect(QRectF(QPointF(), size), 3, 3);
        },
        200, 6));
    setDefaultContentItem(makeVisual(
        [this](QPainter *painter, const QSizeF &size) {
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(Qt::NoPen);
            painter->setBrush(dimmed(QQuickControlColors::accent(), isEnabled()));
            if (m_indeterminate) {
                const qreal block = size.width() / 4;
                const qreal x = (size.width() + block) * m_phase - block;
                painter->setClipRect(QRectF(QPointF(), size));
                painter->drawRoundedRect(QRectF(x, 0, block, size.height()), 3, 3);
            } else {
                painter->drawRoundedRect(QRectF(0, 0, size.width() * visualPosition(), size.height()), 3, 3);
            }
        },
        200, 6));
    m_timer.setInterval(40);
    connect(&m_timer, &QTimer::timeout, this, [this] { tick(); });
}

void QQuickProgressBar::tick() {
    m_phase += 0.02;
    if (m_phase > 1)
        m_phase = 0;
    updateVisuals();
}

void QQuickProgressBar::setFrom(qreal from) {
    if (qFuzzyCompare(m_from, from))
        return;
    const qreal old = position();
    m_from = from;
    emit fromChanged();
    if (isComponentComplete())
        setValue(m_value);
    rangeChange(old);
}

void QQuickProgressBar::setTo(qreal to) {
    if (qFuzzyCompare(m_to, to))
        return;
    const qreal old = position();
    m_to = to;
    emit toChanged();
    if (isComponentComplete())
        setValue(m_value);
    rangeChange(old);
}

void QQuickProgressBar::setValue(qreal value) {
    if (isComponentComplete())
        value = boundValue(m_from, m_to, value);
    if (qFuzzyCompare(m_value, value))
        return;
    const qreal old = position();
    m_value = value;
    emit valueChanged();
    rangeChange(old);
}

void QQuickProgressBar::rangeChange(qreal oldPosition) {
    if (!qFuzzyCompare(oldPosition, position())) {
        emit positionChanged();
        emit visualPositionChanged();
    }
    updateVisuals();
}

qreal QQuickProgressBar::position() const { return rangePosition(m_from, m_to, m_value); }

qreal QQuickProgressBar::visualPosition() const { return position(); }

void QQuickProgressBar::setIndeterminate(bool indeterminate) {
    if (m_indeterminate == indeterminate)
        return;
    m_indeterminate = indeterminate;
    m_phase = 0;
    if (indeterminate)
        m_timer.start();
    else
        m_timer.stop();
    emit indeterminateChanged();
    updateVisuals();
}

QQuickBusyIndicator::QQuickBusyIndicator(QQuickItem *parent) : QQuickControl(parent) {
    setPadding(6);
    setDefaultContentItem(makeVisual(
        [this](QPainter *painter, const QSizeF &size) {
            if (!m_running)
                return;
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(Qt::NoPen);
            constexpr int dots = 8;
            const qreal side = std::min(size.width(), size.height());
            const qreal dot = side / 7;
            const qreal radius = side / 2 - dot / 2;
            const QPointF centre(size.width() / 2, size.height() / 2);
            for (int i = 0; i < dots; ++i) {
                const qreal angle = 2 * M_PI * i / dots;
                QColor color = QQuickControlColors::accent();
                color.setAlphaF(static_cast<float>(1.0 - 0.1 * ((i - m_step + dots) % dots)));
                painter->setBrush(color);
                const QPointF at = centre + QPointF(std::cos(angle) * radius, std::sin(angle) * radius);
                painter->drawEllipse(at, dot / 2, dot / 2);
            }
        },
        48, 48));
    m_timer.setInterval(100);
    connect(&m_timer, &QTimer::timeout, this, [this] {
        m_step = (m_step + 1) % 8;
        updateVisuals();
    });
    updateTimer();
}

void QQuickBusyIndicator::setRunning(bool running) {
    if (m_running == running)
        return;
    m_running = running;
    updateTimer();
    emit runningChanged();
    updateVisuals();
}

void QQuickBusyIndicator::updateTimer() {
    if (m_running && isVisible())
        m_timer.start();
    else
        m_timer.stop();
}

void QQuickBusyIndicator::itemChange(ItemChange change, const ItemChangeData &value) {
    QQuickControl::itemChange(change, value);
    if (change == ItemVisibleHasChanged)
        updateTimer();
}

QQuickSpinButton::QQuickSpinButton(QObject *parent) : QObject(parent) {}

void QQuickSpinButton::setPressed(bool pressed) {
    if (m_pressed == pressed)
        return;
    m_pressed = pressed;
    emit pressedChanged();
}

void QQuickSpinButton::setHovered(bool hovered) {
    if (m_hovered == hovered)
        return;
    m_hovered = hovered;
    emit hoveredChanged();
}

void QQuickSpinButton::setIndicator(QQuickItem *indicator) {
    if (m_indicator == indicator)
        return;
    if (ownIndicator)
        delete m_indicator.data();
    ownIndicator = false;
    m_indicator = indicator;
    if (auto *box = qobject_cast<QQuickSpinBox *>(parent()); box && indicator)
        indicator->setParentItem(box);
    emit indicatorChanged();
}

QQuickSpinBox::QQuickSpinBox(QQuickItem *parent)
    : QQuickControl(parent), m_up(new QQuickSpinButton(this)), m_down(new QQuickSpinButton(this)) {
    setAcceptedMouseButtons(Qt::LeftButton);
    setFocusPolicy(Qt::StrongFocus);
    setPadding(6);
    setDefaultBackground(makeVisual(
        [this](QPainter *painter, const QSizeF &size) {
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(QPen(hasActiveFocus() || hasVisualFocus()
                                     ? QQuickControlColors::accent()
                                     : dimmed(QQuickControlColors::border(), isEnabled()),
                                 1));
            painter->setBrush(QQuickControlColors::base());
            painter->drawRect(QRectF(QPointF(), size).adjusted(0.5, 0.5, -0.5, -0.5));
        },
        140, 40));
    auto arrow = [this](QQuickSpinButton *button, bool up) {
        return [this, button, up](QPainter *painter, const QSizeF &size) {
            painter->setRenderHint(QPainter::Antialiasing);
            const bool canStep = m_wrap || (up ? m_value < std::max(m_from, m_to) : m_value > std::min(m_from, m_to));
            const bool enabled = isEnabled() && canStep;
            painter->fillRect(QRectF(QPointF(), size),
                              button->isPressed() ? QQuickControlColors::buttonDown() : QQuickControlColors::button());
            painter->setPen(QPen(dimmed(QQuickControlColors::buttonText(), enabled), 2, Qt::SolidLine, Qt::RoundCap));
            const QPointF c(size.width() / 2, size.height() / 2);
            const qreal arm = std::min(size.width(), size.height()) / 6;
            painter->drawLine(c - QPointF(arm, 0), c + QPointF(arm, 0));
            if (up)
                painter->drawLine(c - QPointF(0, arm), c + QPointF(0, arm));
        };
    };
    m_up->setIndicator(makeVisual(arrow(m_up, true), 40, 40));
    m_up->ownIndicator = true;
    m_down->setIndicator(makeVisual(arrow(m_down, false), 40, 40));
    m_down->ownIndicator = true;
    connect(m_up, &QQuickSpinButton::indicatorChanged, this, [this] { layoutIndicators(); });
    connect(m_down, &QQuickSpinButton::indicatorChanged, this, [this] { layoutIndicators(); });

    auto *input = new QQuickTextInput(this);
    input->setHAlign(QQuickText::AlignHCenter);
    input->setVAlign(QQuickText::AlignVCenter);
    input->setColor(QQuickControlColors::windowText());
    input->setFont(font());
    input->setReadOnly(true);
    input->setText(displayText());
    m_input = input;
    setDefaultContentItem(input);
    connect(input, &QQuickTextInput::accepted, this, [this] { commitText(); });

    m_repeatTimer.setInterval(repeatDelay);
    connect(&m_repeatTimer, &QTimer::timeout, this, [this] {
        m_repeatTimer.setInterval(repeatInterval);
        step(m_repeatStep);
    });
    layoutIndicators();
}

QString QQuickSpinBox::displayText() const { return QString::number(m_value); }

int QQuickSpinBox::bounded(int value) const {
    return std::clamp(value, std::min(m_from, m_to), std::max(m_from, m_to));
}

void QQuickSpinBox::setFrom(int from) {
    if (m_from == from)
        return;
    m_from = from;
    emit fromChanged();
    if (isComponentComplete())
        setValue(m_value);
    updateVisuals();
}

void QQuickSpinBox::setTo(int to) {
    if (m_to == to)
        return;
    m_to = to;
    emit toChanged();
    if (isComponentComplete())
        setValue(m_value);
    updateVisuals();
}

void QQuickSpinBox::setValue(int value) {
    if (isComponentComplete())
        value = bounded(value);
    if (m_value == value)
        return;
    m_value = value;
    if (m_input)
        m_input->setText(displayText());
    emit valueChanged();
    emit displayTextChanged();
    updateVisuals();
}

void QQuickSpinBox::setStepSize(int step) {
    if (m_stepSize == step)
        return;
    m_stepSize = step;
    emit stepSizeChanged();
}

void QQuickSpinBox::setEditable(bool editable) {
    if (m_editable == editable)
        return;
    m_editable = editable;
    if (m_input)
        m_input->setReadOnly(!editable);
    emit editableChanged();
}

void QQuickSpinBox::setWrap(bool wrap) {
    if (m_wrap == wrap)
        return;
    m_wrap = wrap;
    emit wrapChanged();
    updateVisuals();
}

void QQuickSpinBox::step(int steps) {
    const int low = std::min(m_from, m_to);
    const int high = std::max(m_from, m_to);
    int next = m_value + steps * m_stepSize * (m_to >= m_from ? 1 : -1);
    if (m_wrap) {
        if (next > high)
            next = low;
        else if (next < low)
            next = high;
    }
    const int old = m_value;
    setValue(bounded(next));
    if (old != m_value)
        emit valueModified();
}

void QQuickSpinBox::increase() { setValue(bounded(m_value + m_stepSize)); }

void QQuickSpinBox::decrease() { setValue(bounded(m_value - m_stepSize)); }

void QQuickSpinBox::commitText() {
    if (!m_input)
        return;
    bool ok = false;
    const int value = m_input->text().trimmed().toInt(&ok);
    const int old = m_value;
    if (ok)
        setValue(bounded(value));
    m_input->setText(displayText());
    if (old != m_value)
        emit valueModified();
}

QRectF QQuickSpinBox::downRect() const {
    const qreal w = m_down->indicator() ? m_down->indicator()->width() : 0;
    return QRectF(0, 0, w, height());
}

QRectF QQuickSpinBox::upRect() const {
    const qreal w = m_up->indicator() ? m_up->indicator()->width() : 0;
    return QRectF(width() - w, 0, w, height());
}

QRectF QQuickSpinBox::contentRect() const {
    const qreal down = m_down->indicator() ? m_down->indicator()->width() : 0;
    const qreal up = m_up->indicator() ? m_up->indicator()->width() : 0;
    QRectF rect = QQuickControl::contentRect();
    rect.setLeft(rect.left() + down);
    rect.setRight(std::max(rect.left(), rect.right() - up));
    return rect;
}

QSizeF QQuickSpinBox::implicitControlSize() const {
    const qreal down = m_down->indicator() ? m_down->indicator()->implicitWidth() : 0;
    const qreal up = m_up->indicator() ? m_up->indicator()->implicitWidth() : 0;
    QSizeF size = QQuickControl::implicitControlSize();
    size.setWidth(std::max(size.width(), implicitContentWidth() + leftPadding() + rightPadding() + down + up));
    return size;
}

void QQuickSpinBox::layoutIndicators() {
    if (QQuickItem *down = m_down->indicator()) {
        down->setSize(QSizeF(down->implicitWidth(), height() > 0 ? height() : down->implicitHeight()));
        down->setPosition(QPointF(0, 0));
    }
    if (QQuickItem *up = m_up->indicator()) {
        up->setSize(QSizeF(up->implicitWidth(), height() > 0 ? height() : up->implicitHeight()));
        up->setPosition(QPointF(width() - up->width(), 0));
    }
    layoutParts();
    updateImplicitSize();
}

void QQuickSpinBox::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickControl::geometryChange(newGeometry, oldGeometry);
    layoutIndicators();
}

void QQuickSpinBox::mousePressEvent(QMouseEvent *event) {
    QQuickControl::mousePressEvent(event);
    QQuickSpinButton *button = nullptr;
    if (upRect().contains(event->position())) {
        button = m_up;
        m_repeatStep = 1;
    } else if (downRect().contains(event->position())) {
        button = m_down;
        m_repeatStep = -1;
    }
    if (!button) {
        event->ignore();
        return;
    }
    button->setPressed(true);
    step(m_repeatStep);
    m_repeatTimer.setInterval(repeatDelay);
    m_repeatTimer.start();
    updateVisuals();
    event->accept();
}

void QQuickSpinBox::mouseReleaseEvent(QMouseEvent *event) {
    m_repeatTimer.stop();
    m_up->setPressed(false);
    m_down->setPressed(false);
    updateVisuals();
    event->accept();
}

void QQuickSpinBox::mouseUngrabEvent() {
    m_repeatTimer.stop();
    m_up->setPressed(false);
    m_down->setPressed(false);
    updateVisuals();
}

void QQuickSpinBox::keyPressEvent(QKeyEvent *event) {
    switch (event->key()) {
    case Qt::Key_Up:
        step(1);
        break;
    case Qt::Key_Down:
        step(-1);
        break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        commitText();
        break;
    default:
        QQuickControl::keyPressEvent(event);
        return;
    }
    event->accept();
}

void QQuickSpinBox::wheelEvent(QWheelEvent *event) {
    const int delta = event->angleDelta().y();
    if (delta == 0) {
        event->ignore();
        return;
    }
    step(delta > 0 ? 1 : -1);
    event->accept();
}

void QQuickSpinBox::focusOutEvent(QFocusEvent *event) {
    QQuickControl::focusOutEvent(event);
    if (m_editable)
        commitText();
    updateVisuals();
}

QQuickTextField::QQuickTextField(QQuickItem *parent) : QQuickTextInput(parent) {
    setPadding(8);
    setVAlign(QQuickText::AlignVCenter);
    setColor(QQuickControlColors::windowText());
    setSelectionColor(QQuickControlColors::accent());
    setSelectedTextColor(QQuickControlColors::accentText());
    setAcceptHoverEvents(true);
    m_placeholderColor = QQuickControlColors::placeholderText();
    auto *visual = new QQuickControlVisual(
        this,
        [this](QPainter *painter, const QSizeF &size) {
            painter->setRenderHint(QPainter::Antialiasing);
            const bool focused = hasActiveFocus();
            painter->setPen(
                QPen(focused ? QQuickControlColors::accent() : dimmed(QQuickControlColors::border(), isEnabled()),
                     focused ? 2 : 1));
            painter->setBrush(isEnabled() ? QQuickControlColors::base() : QQuickControlColors::window());
            painter->drawRect(QRectF(QPointF(), size).adjusted(1, 1, -1, -1));
        },
        200, 40);
    setBackground(visual);
    m_ownBackground = true;
    auto *placeholder = new QQuickText(this);
    placeholder->setColor(m_placeholderColor);
    placeholder->setVAlign(QQuickText::AlignVCenter);
    placeholder->setElideMode(QQuickText::ElideRight);
    placeholder->setFont(font());
    m_placeholderItem = placeholder;
    connect(this, &QQuickTextInput::textChanged, this, [this] { updatePlaceholder(); });
    connect(this, &QQuickTextInput::fontChanged, this, [this] {
        if (m_placeholderItem)
            m_placeholderItem->setFont(font());
    });
    connect(this, &QQuickItem::activeFocusChanged, this, [this] {
        if (m_background)
            m_background->update();
    });
    connect(this, &QQuickItem::implicitWidthChanged, this, [this] { updateImplicitSize(); });
    connect(this, &QQuickItem::implicitHeightChanged, this, [this] { updateImplicitSize(); });
    updatePlaceholder();
    updateImplicitSize();
}

QQuickTextField::~QQuickTextField() {
    if (m_background)
        QQuickItemPrivate::get(m_background)->removeChangeListener(this, -1);
}

void QQuickTextField::setPlaceholderText(const QString &text) {
    if (m_placeholder == text)
        return;
    m_placeholder = text;
    updatePlaceholder();
    emit placeholderTextChanged();
}

void QQuickTextField::setPlaceholderTextColor(const QColor &color) {
    if (m_placeholderColor == color)
        return;
    m_placeholderColor = color;
    if (m_placeholderItem)
        m_placeholderItem->setColor(color);
    emit placeholderTextColorChanged();
}

void QQuickTextField::setBackground(QQuickItem *background) {
    if (m_background == background)
        return;
    constexpr int types = QQuickItemChangeListener::ImplicitWidth | QQuickItemChangeListener::ImplicitHeight;
    if (m_background) {
        QQuickItemPrivate::get(m_background)->removeChangeListener(this, types);
        if (m_ownBackground)
            delete m_background.data();
    }
    m_background = background;
    m_ownBackground = false;
    if (background) {
        background->setParentItem(this);
        if (qFuzzyIsNull(background->z()))
            background->setZ(-1);
        QQuickItemPrivate::get(background)->addChangeListener(this, types);
    }
    layoutParts();
    updateImplicitSize();
    emit backgroundChanged();
}

void QQuickTextField::setHoverEnabled(bool enabled) {
    if (acceptHoverEvents() == enabled)
        return;
    setAcceptHoverEvents(enabled);
    emit hoverEnabledChanged();
}

void QQuickTextField::updatePlaceholder() {
    if (!m_placeholderItem)
        return;
    m_placeholderItem->setText(m_placeholder);
    m_placeholderItem->setVisible(!m_placeholder.isEmpty() && text().isEmpty() && preeditText().isEmpty());
}

void QQuickTextField::layoutParts() {
    if (m_background) {
        m_background->setPosition(QPointF());
        m_background->setSize(size());
    }
    if (m_placeholderItem) {
        m_placeholderItem->setPosition(QPointF(padding(), padding()));
        m_placeholderItem->setSize(
            QSizeF(std::max<qreal>(0, width() - 2 * padding()), std::max<qreal>(0, height() - 2 * padding())));
    }
}

void QQuickTextField::updateImplicitSize() {
    if (!m_background)
        return;
    const qreal w = std::max(implicitWidth(), m_background->implicitWidth());
    const qreal h = std::max(implicitHeight(), m_background->implicitHeight());
    if (!qFuzzyCompare(w, implicitWidth()) || !qFuzzyCompare(h, implicitHeight()))
        setImplicitSize(w, h);
}

void QQuickTextField::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickTextInput::geometryChange(newGeometry, oldGeometry);
    layoutParts();
}

void QQuickTextField::hoverEnterEvent(QHoverEvent *event) {
    if (!m_hovered) {
        m_hovered = true;
        emit hoveredChanged();
    }
    QQuickTextInput::hoverEnterEvent(event);
}

void QQuickTextField::hoverLeaveEvent(QHoverEvent *event) {
    if (m_hovered) {
        m_hovered = false;
        emit hoveredChanged();
    }
    QQuickTextInput::hoverLeaveEvent(event);
}

void QQuickTextField::itemImplicitWidthChanged(QQuickItem *item) {
    Q_UNUSED(item)
    updateImplicitSize();
}

void QQuickTextField::itemImplicitHeightChanged(QQuickItem *item) {
    Q_UNUSED(item)
    updateImplicitSize();
}
