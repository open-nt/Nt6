// MIT License - see LICENSE
#include "qquickcontrol_p.h"

#include <QtGui/qevent.h>
#include <QtGui/qpainterpath.h>

#include <algorithm>
#include <cmath>

namespace {

constexpr int holdDelay = 800;
constexpr int repeatDelay = 300;
constexpr int repeatInterval = 100;
constexpr int indicatorTypes = QQuickItemChangeListener::ImplicitWidth | QQuickItemChangeListener::ImplicitHeight;

using QQuickControlPaint::dimmed;

} // namespace

QColor QQuickControlPaint::dimmed(QColor color, bool enabled) {
    if (!enabled)
        color.setAlphaF(color.alphaF() * 0.5);
    return color;
}

void QQuickControlPaint::checkIndicator(QPainter *painter, const QSizeF &size, Qt::CheckState state, bool down,
                                        bool focus, bool enabled) {
    painter->setRenderHint(QPainter::Antialiasing);
    const QRectF rect = QRectF(QPointF(), size).adjusted(0.5, 0.5, -0.5, -0.5);
    painter->setPen(
        QPen(focus ? QQuickControlColors::accent() : dimmed(QQuickControlColors::border(), enabled), focus ? 2 : 1));
    painter->setBrush(down ? QQuickControlColors::buttonDown() : QQuickControlColors::base());
    painter->drawRoundedRect(rect, 2, 2);
    const QColor mark = dimmed(QQuickControlColors::accent(), enabled);
    if (state == Qt::Checked) {
        QPainterPath path;
        path.moveTo(size.width() * 0.22, size.height() * 0.52);
        path.lineTo(size.width() * 0.42, size.height() * 0.72);
        path.lineTo(size.width() * 0.78, size.height() * 0.30);
        painter->setPen(QPen(mark, 2.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter->setBrush(Qt::NoBrush);
        painter->drawPath(path);
    } else if (state == Qt::PartiallyChecked) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(mark);
        painter->drawRect(QRectF(size.width() * 0.25, size.height() * 0.42, size.width() * 0.5, size.height() * 0.16));
    }
}

void QQuickControlPaint::radioIndicator(QPainter *painter, const QSizeF &size, bool checked, bool down, bool focus,
                                        bool enabled) {
    painter->setRenderHint(QPainter::Antialiasing);
    const QRectF rect = QRectF(QPointF(), size).adjusted(0.5, 0.5, -0.5, -0.5);
    painter->setPen(
        QPen(focus ? QQuickControlColors::accent() : dimmed(QQuickControlColors::border(), enabled), focus ? 2 : 1));
    painter->setBrush(down ? QQuickControlColors::buttonDown() : QQuickControlColors::base());
    painter->drawEllipse(rect);
    if (checked) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(dimmed(QQuickControlColors::accent(), enabled));
        const qreal inset = size.width() * 0.27;
        painter->drawEllipse(rect.adjusted(inset, inset, -inset, -inset));
    }
}

void QQuickControlPaint::switchIndicator(QPainter *painter, const QSizeF &size, qreal position, bool down, bool focus,
                                         bool enabled) {
    painter->setRenderHint(QPainter::Antialiasing);
    const QRectF rect = QRectF(QPointF(), size).adjusted(0.5, 0.5, -0.5, -0.5);
    const qreal radius = rect.height() / 2;
    const QColor on = dimmed(QQuickControlColors::accent(), enabled);
    const QColor off = dimmed(QQuickControlColors::mid(), enabled);
    painter->setPen(focus ? QPen(QQuickControlColors::accent(), 2) : QPen(Qt::NoPen));
    painter->setBrush(position > 0.5 ? on : off);
    painter->drawRoundedRect(rect, radius, radius);
    const qreal knob = rect.height() - 4;
    const qreal x = rect.left() + 2 + (rect.width() - knob - 4) * position;
    painter->setPen(QPen(dimmed(QQuickControlColors::border(), enabled), 1));
    painter->setBrush(down ? QQuickControlColors::buttonDown() : QQuickControlColors::base());
    painter->drawEllipse(QRectF(x, rect.top() + 2, knob, knob));
}

QQuickAction::QQuickAction(QObject *parent) : QObject(parent) {}

QQuickAction::~QQuickAction() {
    if (auto *group = qobject_cast<QQuickActionGroup *>(m_group.data()))
        group->removeAction(this);
}

void QQuickAction::setText(const QString &text) {
    if (m_text == text)
        return;
    m_text = text;
    emit textChanged(text);
}

bool QQuickAction::isEnabled() const {
    auto *group = qobject_cast<QQuickActionGroup *>(m_group.data());
    if (group && !group->isEnabled())
        return false;
    return m_enabled != 0;
}

void QQuickAction::setEnabled(bool enabled) {
    const bool was = isEnabled();
    m_enabled = enabled ? 1 : 0;
    if (was != isEnabled())
        emit enabledChanged(isEnabled());
}

void QQuickAction::resetEnabled() {
    const bool was = isEnabled();
    m_enabled = -1;
    if (was != isEnabled())
        emit enabledChanged(isEnabled());
}

void QQuickAction::setCheckable(bool checkable) {
    if (m_checkable == checkable)
        return;
    m_checkable = checkable;
    emit checkableChanged(checkable);
}

void QQuickAction::setChecked(bool checked) {
    if (m_checked == checked)
        return;
    m_checked = checked;
    if (auto *group = qobject_cast<QQuickActionGroup *>(m_group.data()))
        group->actionToggled(this);
    emit checkedChanged(checked);
}

void QQuickAction::setShortcut(const QVariant &shortcut) {
    if (m_shortcut == shortcut)
        return;
    m_shortcut = shortcut;
    emit shortcutChanged(shortcut);
}

void QQuickAction::setActionGroup(QObject *group) {
    if (m_group == group)
        return;
    const bool was = isEnabled();
    m_group = group;
    if (was != isEnabled())
        emit enabledChanged(isEnabled());
}

void QQuickAction::toggle(QObject *source) {
    if (!isEnabled())
        return;
    auto *group = qobject_cast<QQuickActionGroup *>(m_group.data());
    if (m_checked && group && group->isExclusive())
        return;
    if (!m_checkable)
        return;
    setChecked(!m_checked);
    emit toggled(source);
}

void QQuickAction::trigger(QObject *source) {
    if (!isEnabled())
        return;
    toggle(source);
    emit triggered(source);
    if (auto *group = qobject_cast<QQuickActionGroup *>(m_group.data()))
        emit group->triggered(this);
}

QQuickActionGroupAttached::QQuickActionGroupAttached(QObject *parent) : QObject(parent) {}

void QQuickActionGroupAttached::setGroup(QQuickActionGroup *group) {
    if (m_group == group)
        return;
    auto *action = qobject_cast<QQuickAction *>(parent());
    if (m_group && action)
        m_group->removeAction(action);
    m_group = group;
    if (group && action)
        group->addAction(action);
    emit groupChanged();
}

QQuickActionGroup::QQuickActionGroup(QObject *parent) : QObject(parent) {}

QQuickActionGroup::~QQuickActionGroup() {
    const QList<QQuickAction *> actions = m_actions;
    m_actions.clear();
    for (QQuickAction *action : actions)
        if (action->actionGroup() == this)
            action->setActionGroup(nullptr);
}

QQuickActionGroupAttached *QQuickActionGroup::qmlAttachedProperties(QObject *object) {
    return new QQuickActionGroupAttached(object);
}

void QQuickActionGroup::setCheckedAction(QQuickAction *action) {
    if (m_checkedAction == action)
        return;
    if (action) {
        action->setChecked(true);
        return;
    }
    QQuickAction *old = m_checkedAction;
    m_checkedAction = nullptr;
    if (old)
        old->setChecked(false);
    emit checkedActionChanged();
}

void QQuickActionGroup::setExclusive(bool exclusive) {
    if (m_exclusive == exclusive)
        return;
    m_exclusive = exclusive;
    emit exclusiveChanged();
}

void QQuickActionGroup::setEnabled(bool enabled) {
    if (m_enabled == enabled)
        return;
    QList<bool> before;
    for (QQuickAction *action : std::as_const(m_actions))
        before.append(action->isEnabled());
    m_enabled = enabled;
    for (qsizetype i = 0; i < m_actions.size(); ++i)
        if (before.at(i) != m_actions.at(i)->isEnabled())
            emit m_actions.at(i)->enabledChanged(m_actions.at(i)->isEnabled());
    emit enabledChanged();
}

void QQuickActionGroup::addAction(QQuickAction *action) {
    if (!action || m_actions.contains(action))
        return;
    m_actions.append(action);
    action->setActionGroup(this);
    if (m_exclusive && !action->isCheckable())
        action->setCheckable(true);
    if (action->isChecked())
        actionToggled(action);
    emit actionsChanged();
}

void QQuickActionGroup::removeAction(QQuickAction *action) {
    if (!m_actions.removeOne(action))
        return;
    if (action->actionGroup() == this)
        action->setActionGroup(nullptr);
    if (m_checkedAction == action) {
        m_checkedAction = nullptr;
        emit checkedActionChanged();
    }
    emit actionsChanged();
}

void QQuickActionGroup::actionToggled(QQuickAction *action) {
    if (action->isChecked()) {
        if (m_exclusive) {
            const QList<QQuickAction *> actions = m_actions;
            for (QQuickAction *other : actions)
                if (other != action)
                    other->setChecked(false);
        }
        if (m_checkedAction != action) {
            m_checkedAction = action;
            emit checkedActionChanged();
        }
    } else if (m_checkedAction == action) {
        m_checkedAction = nullptr;
        emit checkedActionChanged();
    }
}

QQmlListProperty<QQuickAction> QQuickActionGroup::actions() {
    return QQmlListProperty<QQuickAction>(this, nullptr, actionsAppend, actionsCount, actionsAt, actionsClear);
}

void QQuickActionGroup::actionsAppend(QQmlListProperty<QQuickAction> *prop, QQuickAction *action) {
    static_cast<QQuickActionGroup *>(prop->object)->addAction(action);
}

qsizetype QQuickActionGroup::actionsCount(QQmlListProperty<QQuickAction> *prop) {
    return static_cast<QQuickActionGroup *>(prop->object)->m_actions.size();
}

QQuickAction *QQuickActionGroup::actionsAt(QQmlListProperty<QQuickAction> *prop, qsizetype index) {
    return static_cast<QQuickActionGroup *>(prop->object)->m_actions.value(index);
}

void QQuickActionGroup::actionsClear(QQmlListProperty<QQuickAction> *prop) {
    auto *group = static_cast<QQuickActionGroup *>(prop->object);
    const QList<QQuickAction *> actions = group->m_actions;
    for (QQuickAction *action : actions)
        group->removeAction(action);
}

QQuickButtonGroupAttached::QQuickButtonGroupAttached(QObject *parent) : QObject(parent) {}

void QQuickButtonGroupAttached::setGroup(QQuickButtonGroup *group) {
    if (m_group == group)
        return;
    m_group = group;
    if (auto *button = qobject_cast<QQuickAbstractButton *>(parent()))
        button->setGroup(group);
    emit groupChanged();
}

QQuickButtonGroup::QQuickButtonGroup(QObject *parent) : QObject(parent) {}

QQuickButtonGroup::~QQuickButtonGroup() {
    const QList<QQuickAbstractButton *> buttons = m_buttons;
    m_buttons.clear();
    for (QQuickAbstractButton *button : buttons)
        if (button->group() == this)
            button->setGroup(nullptr);
}

QQuickButtonGroupAttached *QQuickButtonGroup::qmlAttachedProperties(QObject *object) {
    return new QQuickButtonGroupAttached(object);
}

void QQuickButtonGroup::setCheckedButton(QQuickAbstractButton *button) {
    if (m_checkedButton == button)
        return;
    if (button) {
        button->setChecked(true);
        return;
    }
    QQuickAbstractButton *old = m_checkedButton;
    m_checkedButton = nullptr;
    if (old)
        old->setChecked(false);
    emit checkedButtonChanged();
}

void QQuickButtonGroup::setExclusive(bool exclusive) {
    if (m_exclusive == exclusive)
        return;
    m_exclusive = exclusive;
    emit exclusiveChanged();
}

void QQuickButtonGroup::addButton(QQuickAbstractButton *button) {
    if (!button || m_buttons.contains(button))
        return;
    m_buttons.append(button);
    if (button->group() != this)
        button->setGroup(this);
    if (button->isChecked())
        buttonToggled(button);
    emit buttonsChanged();
}

void QQuickButtonGroup::removeButton(QQuickAbstractButton *button) {
    if (!m_buttons.removeOne(button))
        return;
    if (button->group() == this)
        button->setGroup(nullptr);
    if (m_checkedButton == button) {
        m_checkedButton = nullptr;
        emit checkedButtonChanged();
    }
    emit buttonsChanged();
}

void QQuickButtonGroup::buttonToggled(QQuickAbstractButton *button) {
    if (button->isChecked()) {
        if (m_exclusive) {
            const QList<QQuickAbstractButton *> buttons = m_buttons;
            for (QQuickAbstractButton *other : buttons)
                if (other != button)
                    other->setChecked(false);
        }
        if (m_checkedButton != button) {
            m_checkedButton = button;
            emit checkedButtonChanged();
        }
    } else if (m_checkedButton == button) {
        m_checkedButton = nullptr;
        emit checkedButtonChanged();
    }
}

QQmlListProperty<QQuickAbstractButton> QQuickButtonGroup::buttons() {
    return QQmlListProperty<QQuickAbstractButton>(this, nullptr, buttonsAppend, buttonsCount, buttonsAt, buttonsClear);
}

void QQuickButtonGroup::buttonsAppend(QQmlListProperty<QQuickAbstractButton> *prop, QQuickAbstractButton *button) {
    auto *group = static_cast<QQuickButtonGroup *>(prop->object);
    if (auto *checked = qobject_cast<QQuickAbstractButton *>(static_cast<QObject *>(button)))
        group->addButton(checked);
}

qsizetype QQuickButtonGroup::buttonsCount(QQmlListProperty<QQuickAbstractButton> *prop) {
    return static_cast<QQuickButtonGroup *>(prop->object)->m_buttons.size();
}

QQuickAbstractButton *QQuickButtonGroup::buttonsAt(QQmlListProperty<QQuickAbstractButton> *prop, qsizetype index) {
    return static_cast<QQuickButtonGroup *>(prop->object)->m_buttons.value(index);
}

void QQuickButtonGroup::buttonsClear(QQmlListProperty<QQuickAbstractButton> *prop) {
    auto *group = static_cast<QQuickButtonGroup *>(prop->object);
    const QList<QQuickAbstractButton *> buttons = group->m_buttons;
    for (QQuickAbstractButton *button : buttons)
        group->removeButton(button);
}

QQuickAbstractButton::QQuickAbstractButton(QQuickItem *parent) : QQuickControl(parent) {
    setAcceptedMouseButtons(Qt::LeftButton);
    setFocusPolicy(Qt::StrongFocus);
    m_holdTimer.setSingleShot(true);
    m_holdTimer.setInterval(holdDelay);
    connect(&m_holdTimer, &QTimer::timeout, this, [this] {
        if (!m_pressed)
            return;
        m_wasHeld = true;
        emit pressAndHold();
    });
    connect(&m_repeatTimer, &QTimer::timeout, this, [this] {
        if (!m_pressed)
            return;
        m_repeatTimer.setInterval(repeatInterval);
        emit clicked();
    });
}

QQuickAbstractButton::~QQuickAbstractButton() {
    if (m_group)
        m_group->removeButton(this);
    if (m_indicator)
        QQuickItemPrivate::get(m_indicator)->removeChangeListener(this, -1);
}

void QQuickAbstractButton::setText(const QString &text) {
    if (m_text == text)
        return;
    m_text = text;
    if (m_defaultLabel)
        m_defaultLabel->setText(text);
    emit textChanged();
}

bool QQuickAbstractButton::isDown() const { return m_down < 0 ? m_pressed : m_down != 0; }

void QQuickAbstractButton::setDown(bool down) {
    const bool was = isDown();
    m_down = down ? 1 : 0;
    if (was != isDown()) {
        emit downChanged();
        buttonChange();
    }
}

void QQuickAbstractButton::resetDown() {
    const bool was = isDown();
    m_down = -1;
    if (was != isDown()) {
        emit downChanged();
        buttonChange();
    }
}

void QQuickAbstractButton::setChecked(bool checked) {
    if (checked && !m_checkable)
        setCheckable(true);
    if (m_checked == checked)
        return;
    m_checked = checked;
    if (m_group)
        m_group->buttonToggled(this);
    else if (checked && m_autoExclusive)
        uncheckExclusiveSiblings();
    emit checkedChanged();
    buttonChange();
}

void QQuickAbstractButton::setCheckable(bool checkable) {
    if (m_checkable == checkable)
        return;
    m_checkable = checkable;
    emit checkableChanged();
}

void QQuickAbstractButton::setAutoExclusive(bool exclusive) {
    if (m_autoExclusive == exclusive)
        return;
    m_autoExclusive = exclusive;
    emit autoExclusiveChanged();
}

void QQuickAbstractButton::setAutoRepeat(bool repeat) {
    if (m_autoRepeat == repeat)
        return;
    m_autoRepeat = repeat;
    emit autoRepeatChanged();
}

void QQuickAbstractButton::setDisplay(Display display) {
    if (m_display == display)
        return;
    m_display = display;
    emit displayChanged();
}

void QQuickAbstractButton::setIndicator(QQuickItem *indicator) {
    if (m_indicator == indicator)
        return;
    if (m_indicator) {
        QQuickItemPrivate::get(m_indicator)->removeChangeListener(this, indicatorTypes);
        if (m_ownIndicator)
            delete m_indicator.data();
    }
    m_indicator = indicator;
    m_ownIndicator = false;
    if (indicator) {
        indicator->setParentItem(this);
        QQuickItemPrivate::get(indicator)->addChangeListener(this, indicatorTypes);
    }
    layoutIndicator();
    layoutParts();
    updateImplicitSize();
    emit indicatorChanged();
}

void QQuickAbstractButton::setGroup(QQuickButtonGroup *group) {
    if (m_group == group)
        return;
    QQuickButtonGroup *old = m_group;
    m_group = group;
    if (old)
        old->removeButton(this);
    if (group)
        group->addButton(this);
}

void QQuickAbstractButton::uncheckExclusiveSiblings() {
    QQuickItem *parent = parentItem();
    if (!parent)
        return;
    const QList<QQuickItem *> siblings = parent->childItems();
    for (QQuickItem *sibling : siblings) {
        auto *button = qobject_cast<QQuickAbstractButton *>(sibling);
        if (button && button != this && button->autoExclusive() && !button->group())
            button->setChecked(false);
    }
}

void QQuickAbstractButton::toggle() { setChecked(!m_checked); }

void QQuickAbstractButton::nextCheckState() {
    if (!m_checkable)
        return;
    // A checkable action toggles itself when it is triggered, and the button follows it.
    if (m_action && m_action->isCheckable())
        return;
    const bool exclusive = m_autoExclusive || (m_group && m_group->isExclusive());
    if (m_checked && exclusive)
        return;
    toggle();
    emit toggled();
}

void QQuickAbstractButton::buttonChange() { updateVisuals(); }

void QQuickAbstractButton::click() {
    if (!isEnabled())
        return;
    emit pressed();
    emit released();
    nextCheckState();
    emit clicked();
    if (m_group)
        m_group->buttonClicked(this);
    clickDone();
}

void QQuickAbstractButton::clickDone() {
    if (m_action)
        m_action->trigger(this);
}

void QQuickAbstractButton::setAction(QQuickAction *action) {
    if (m_action == action)
        return;
    if (m_action)
        disconnect(m_action, nullptr, this, nullptr);
    m_action = action;
    if (action) {
        const auto sync = [this] {
            if (!m_action)
                return;
            setText(m_action->text());
            setEnabled(m_action->isEnabled());
            setCheckable(m_action->isCheckable());
            if (m_action->isCheckable())
                setChecked(m_action->isChecked());
        };
        connect(action, &QQuickAction::textChanged, this, sync);
        connect(action, &QQuickAction::enabledChanged, this, sync);
        connect(action, &QQuickAction::checkableChanged, this, sync);
        connect(action, &QQuickAction::checkedChanged, this, [this, sync] {
            sync();
            emit toggled();
        });
        connect(action, &QObject::destroyed, this, [this] { m_action = nullptr; });
        sync();
    }
    emit actionChanged();
}

void QQuickAbstractButton::animateClick() { click(); }

void QQuickAbstractButton::setPressed(bool pressed, const QPointF &pos) {
    const bool wasDown = isDown();
    if (pos != m_pressPos) {
        const QPointF old = m_pressPos;
        m_pressPos = pos;
        if (!qFuzzyCompare(old.x(), pos.x()))
            emit pressXChanged();
        if (!qFuzzyCompare(old.y(), pos.y()))
            emit pressYChanged();
    }
    if (m_pressed == pressed)
        return;
    m_pressed = pressed;
    emit pressedChanged();
    if (wasDown != isDown())
        emit downChanged();
    buttonChange();
}

void QQuickAbstractButton::finishPress(bool inside) {
    m_tracking = false;
    m_holdTimer.stop();
    m_repeatTimer.stop();
    const bool wasHeld = m_wasHeld;
    setPressed(false, m_pressPos);
    if (!inside) {
        emit canceled();
        return;
    }
    emit released();
    if (wasHeld && isSignalConnected(QMetaMethod::fromSignal(&QQuickAbstractButton::pressAndHold)))
        return;
    nextCheckState();
    if (!m_autoRepeat)
        emit clicked();
    if (m_group)
        m_group->buttonClicked(this);
    if (!m_autoRepeat)
        clickDone();
}

void QQuickAbstractButton::mousePressEvent(QMouseEvent *event) {
    QQuickControl::mousePressEvent(event);
    m_wasHeld = false;
    m_tracking = true;
    setPressed(true, event->position());
    m_holdTimer.start();
    if (m_autoRepeat) {
        m_repeatTimer.setInterval(repeatDelay);
        m_repeatTimer.start();
    }
    emit pressed();
    event->accept();
}

void QQuickAbstractButton::mouseMoveEvent(QMouseEvent *event) {
    if (!m_tracking) {
        event->ignore();
        return;
    }
    const bool inside = contains(event->position());
    if (inside != m_pressed)
        setPressed(inside, event->position());
    if (!inside)
        m_holdTimer.stop();
    event->accept();
}

void QQuickAbstractButton::mouseReleaseEvent(QMouseEvent *event) {
    if (!m_tracking) {
        event->ignore();
        return;
    }
    const bool inside = m_pressed && contains(event->position());
    m_pressPos = event->position();
    finishPress(inside);
    event->accept();
}

void QQuickAbstractButton::mouseDoubleClickEvent(QMouseEvent *event) {
    emit doubleClicked();
    if (!m_pressed) {
        mousePressEvent(event);
        return;
    }
    event->accept();
}

void QQuickAbstractButton::mouseUngrabEvent() {
    if (m_pressed)
        finishPress(false);
}

void QQuickAbstractButton::keyPressEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Space && !event->isAutoRepeat()) {
        m_keyPressed = true;
        m_tracking = true;
        m_wasHeld = false;
        setPressed(true, QPointF(width() / 2, height() / 2));
        emit pressed();
        event->accept();
        return;
    }
    QQuickControl::keyPressEvent(event);
}

void QQuickAbstractButton::keyReleaseEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Space && m_keyPressed && !event->isAutoRepeat()) {
        m_keyPressed = false;
        finishPress(m_pressed);
        event->accept();
        return;
    }
    QQuickControl::keyReleaseEvent(event);
}

void QQuickAbstractButton::useDefaultLabel(Qt::Alignment alignment) {
    QQuickText *label = makeLabel(m_text);
    label->setHAlign((alignment & Qt::AlignHCenter) != 0 ? QQuickText::AlignHCenter
                     : (alignment & Qt::AlignRight) != 0 ? QQuickText::AlignRight
                                                         : QQuickText::AlignLeft);
    label->setVAlign(QQuickText::AlignVCenter);
    setDefaultContentItem(label);
}

// Whether the indicator takes room. Its own visibility counts, not that of its parents: a button of a dialog that is not
// open yet has the size it will be shown with.
bool QQuickAbstractButton::indicatorShown() const {
    return m_indicator && QQuickItemPrivate::get(m_indicator)->explicitVisible;
}

QRectF QQuickAbstractButton::contentRect() const {
    QRectF rect = QQuickControl::contentRect();
    if (indicatorShown()) {
        const qreal offset = m_indicator->width() + spacing();
        rect.setLeft(std::min(rect.right(), rect.left() + offset));
    }
    return rect;
}

QSizeF QQuickAbstractButton::implicitControlSize() const {
    if (!indicatorShown())
        return QQuickControl::implicitControlSize();
    const qreal indicatorW = m_indicator->implicitWidth();
    const qreal content = implicitContentWidth() > 0 ? implicitContentWidth() + spacing() : 0;
    return QSizeF(
        std::max(implicitBackgroundWidth(), indicatorW + content + leftPadding() + rightPadding()),
        std::max(implicitBackgroundHeight(),
                 std::max(implicitContentHeight(), m_indicator->implicitHeight()) + topPadding() + bottomPadding()));
}

void QQuickAbstractButton::layoutIndicator() {
    if (!m_indicator)
        return;
    if (!QQuickItemPrivate::get(m_indicator)->widthValidFlag || m_ownIndicator)
        m_indicator->setWidth(m_indicator->implicitWidth());
    if (!QQuickItemPrivate::get(m_indicator)->heightValidFlag || m_ownIndicator)
        m_indicator->setHeight(m_indicator->implicitHeight());
    m_indicator->setPosition(QPointF(leftPadding(), topPadding() + (availableHeight() - m_indicator->height()) / 2));
}

void QQuickAbstractButton::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickControl::geometryChange(newGeometry, oldGeometry);
    layoutIndicator();
}

void QQuickAbstractButton::itemImplicitWidthChanged(QQuickItem *item) {
    QQuickControl::itemImplicitWidthChanged(item);
    if (item == m_indicator) {
        layoutIndicator();
        layoutParts();
    }
}

void QQuickAbstractButton::itemImplicitHeightChanged(QQuickItem *item) {
    QQuickControl::itemImplicitHeightChanged(item);
    if (item == m_indicator) {
        layoutIndicator();
        layoutParts();
    }
}

QQuickButton::QQuickButton(QQuickItem *parent) : QQuickAbstractButton(parent) {
    setPadding(6);
    setLeftPadding(10);
    setRightPadding(10);
    setSpacing(6);
    setDefaultBackground(
        makeVisual([this](QPainter *painter, const QSizeF &size) { paintBackground(painter, size); }, 96, 36));
    useDefaultLabel(Qt::AlignCenter);
    updateVisuals();
}

void QQuickButton::setFlat(bool flat) {
    if (m_flat == flat)
        return;
    m_flat = flat;
    emit flatChanged();
    updateVisuals();
}

void QQuickButton::setHighlighted(bool highlighted) {
    if (m_highlighted == highlighted)
        return;
    m_highlighted = highlighted;
    emit highlightedChanged();
    updateVisuals();
}

void QQuickButton::buttonChange() { updateVisuals(); }

QColor QQuickButton::defaultLabelColor() const {
    if (!isEnabled())
        return QQuickControlColors::disabledText();
    if (m_highlighted && !m_flat)
        return QQuickControlColors::accentText();
    if (m_highlighted)
        return QQuickControlColors::accent();
    return QQuickControlColors::buttonText();
}

void QQuickButton::paintBackground(QPainter *painter, const QSizeF &size) {
    painter->setRenderHint(QPainter::Antialiasing);
    QColor fill;
    if (m_highlighted && !m_flat) {
        fill = QQuickControlColors::accent();
        if (isDown())
            fill = fill.darker(120);
        else if (isHovered())
            fill = fill.lighter(110);
    } else if (isDown()) {
        fill = QQuickControlColors::buttonDown();
    } else if (isChecked()) {
        fill = QQuickControlColors::buttonChecked();
    } else if (m_flat) {
        fill = isHovered() ? QQuickControlColors::buttonHovered() : QColor(Qt::transparent);
    } else {
        fill = isHovered() ? QQuickControlColors::buttonHovered() : QQuickControlColors::button();
    }
    fill = dimmed(fill, isEnabled());
    const QRectF rect = QRectF(QPointF(), size).adjusted(0.5, 0.5, -0.5, -0.5);
    painter->setBrush(fill);
    if (hasVisualFocus())
        painter->setPen(QPen(QQuickControlColors::accent(), 2));
    else if (m_flat || (m_highlighted && !m_flat))
        painter->setPen(Qt::NoPen);
    else
        painter->setPen(QPen(dimmed(QQuickControlColors::border(), isEnabled()), 1));
    painter->drawRoundedRect(rect, m_radius, m_radius);
}

QQuickToolButton::QQuickToolButton(QQuickItem *parent) : QQuickButton(parent) {
    setFlat(true);
    setPadding(6);
    if (auto *visual = qobject_cast<QQuickItem *>(background()))
        setItemImplicitSize(visual, 36, 36);
}

QQuickRoundButton::QQuickRoundButton(QQuickItem *parent) : QQuickButton(parent) {
    setPadding(6);
    if (QQuickItem *visual = background())
        setItemImplicitSize(visual, 44, 44);
}

qreal QQuickRoundButton::radius() const {
    return m_explicitRadius >= 0 ? m_explicitRadius : std::min(width(), height()) / 2;
}

void QQuickRoundButton::setRadius(qreal radius) {
    m_explicitRadius = radius;
    emit radiusChanged();
    updateVisuals();
}

void QQuickRoundButton::resetRadius() { setRadius(-1); }

void QQuickRoundButton::paintBackground(QPainter *painter, const QSizeF &size) {
    m_radius = std::min(radius(), std::min(size.width(), size.height()) / 2);
    QQuickButton::paintBackground(painter, size);
}

QQuickCheckBox::QQuickCheckBox(QQuickItem *parent) : QQuickAbstractButton(parent) {
    setCheckable(true);
    setPadding(6);
    setSpacing(6);
    QQuickControlVisual *box = makeVisual(
        [this](QPainter *painter, const QSizeF &size) {
            QQuickControlPaint::checkIndicator(painter, size, m_checkState, isDown(), hasVisualFocus(), isEnabled());
        },
        20, 20);
    setIndicator(box);
    m_ownIndicator = true;
    useDefaultLabel(Qt::AlignLeft | Qt::AlignVCenter);
}

void QQuickCheckBox::setTristate(bool tristate) {
    if (m_tristate == tristate)
        return;
    m_tristate = tristate;
    emit tristateChanged();
}

void QQuickCheckBox::setCheckState(Qt::CheckState state) {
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

void QQuickCheckBox::nextCheckState() {
    if (!m_tristate) {
        QQuickAbstractButton::nextCheckState();
        return;
    }
    setCheckState(static_cast<Qt::CheckState>((static_cast<int>(m_checkState) + 1) % 3));
    emit toggled();
}

void QQuickCheckBox::buttonChange() {
    if (!m_syncing) {
        const Qt::CheckState state = isChecked() ? Qt::Checked : Qt::Unchecked;
        if (state != m_checkState && !(isChecked() && m_checkState == Qt::PartiallyChecked)) {
            m_checkState = state;
            emit checkStateChanged();
        }
    }
    QQuickAbstractButton::buttonChange();
}

QQuickRadioButton::QQuickRadioButton(QQuickItem *parent) : QQuickAbstractButton(parent) {
    setCheckable(true);
    setAutoExclusive(true);
    setPadding(6);
    setSpacing(6);
    QQuickControlVisual *dot = makeVisual(
        [this](QPainter *painter, const QSizeF &size) {
            QQuickControlPaint::radioIndicator(painter, size, isChecked(), isDown(), hasVisualFocus(), isEnabled());
        },
        20, 20);
    setIndicator(dot);
    m_ownIndicator = true;
    useDefaultLabel(Qt::AlignLeft | Qt::AlignVCenter);
}

QQuickSwitch::QQuickSwitch(QQuickItem *parent) : QQuickAbstractButton(parent) {
    setCheckable(true);
    setPadding(6);
    setSpacing(6);
    QQuickControlVisual *track = makeVisual(
        [this](QPainter *painter, const QSizeF &size) {
            QQuickControlPaint::switchIndicator(painter, size, visualPosition(), isDown(), hasVisualFocus(),
                                                isEnabled());
        },
        44, 24);
    setIndicator(track);
    m_ownIndicator = true;
    useDefaultLabel(Qt::AlignLeft | Qt::AlignVCenter);
}

void QQuickSwitch::setPosition(qreal position) {
    position = std::clamp<qreal>(position, 0, 1);
    if (qFuzzyCompare(m_position, position))
        return;
    m_position = position;
    emit positionChanged();
    emit visualPositionChanged();
    updateVisuals();
}

qreal QQuickSwitch::visualPosition() const { return m_position; }

void QQuickSwitch::buttonChange() {
    setPosition(isChecked() ? 1 : 0);
    QQuickAbstractButton::buttonChange();
}

QQuickTabButton::QQuickTabButton(QQuickItem *parent) : QQuickAbstractButton(parent) {
    setCheckable(true);
    setAutoExclusive(true);
    setPadding(6);
    setFocusPolicy(Qt::TabFocus);
    setDefaultBackground(makeVisual(
        [this](QPainter *painter, const QSizeF &size) {
            QColor fill = isChecked()   ? QQuickControlColors::window()
                          : isDown()    ? QQuickControlColors::buttonDown()
                          : isHovered() ? QQuickControlColors::buttonHovered()
                                        : QQuickControlColors::button();
            painter->fillRect(QRectF(QPointF(), size), dimmed(fill, isEnabled()));
            if (isChecked())
                painter->fillRect(QRectF(0, size.height() - 2, size.width(), 2),
                                  dimmed(QQuickControlColors::accent(), isEnabled()));
            if (hasVisualFocus()) {
                painter->setPen(QPen(QQuickControlColors::accent(), 2));
                painter->setBrush(Qt::NoBrush);
                painter->drawRect(QRectF(QPointF(), size).adjusted(1, 1, -1, -1));
            }
        },
        0, 40));
    useDefaultLabel(Qt::AlignCenter);
}

void QQuickTabButton::buttonChange() { updateVisuals(); }

QQuickTabBar::QQuickTabBar(QQuickItem *parent) : QQuickControl(parent) {
    setSpacing(1);
    setFocusPolicy(Qt::TabFocus);
    setDefaultBackground(
        makeVisual([](QPainter *painter,
                      const QSizeF &size) { painter->fillRect(QRectF(QPointF(), size), QQuickControlColors::mid()); },
                   0, 40));
}

QQuickTabBar::~QQuickTabBar() {
    for (QQuickItem *item : std::as_const(m_items))
        QQuickItemPrivate::get(item)->removeChangeListener(this, -1);
}

int QQuickTabBar::count() const { return static_cast<int>(m_items.size()); }

QQuickItem *QQuickTabBar::itemAt(int index) const { return m_items.value(index); }

QQuickItem *QQuickTabBar::currentItem() const { return itemAt(m_currentIndex); }

void QQuickTabBar::setCurrentIndex(int index) {
    if (m_currentIndex == index)
        return;
    m_currentIndex = index;
    updateChecked();
    emit currentIndexChanged();
    emit currentItemChanged();
}

void QQuickTabBar::incrementCurrentIndex() {
    if (m_currentIndex < count() - 1)
        setCurrentIndex(m_currentIndex + 1);
}

void QQuickTabBar::decrementCurrentIndex() {
    if (m_currentIndex > 0)
        setCurrentIndex(m_currentIndex - 1);
}

void QQuickTabBar::setPosition(Position position) {
    if (m_position == position)
        return;
    m_position = position;
    emit positionChanged();
}

void QQuickTabBar::updateChecked() {
    for (qsizetype i = 0; i < m_items.size(); ++i)
        if (auto *button = qobject_cast<QQuickAbstractButton *>(m_items.at(i)))
            button->setChecked(i == m_currentIndex);
}

void QQuickTabBar::buttonClicked(QQuickItem *item) {
    const auto index = m_items.indexOf(item);
    if (index >= 0)
        setCurrentIndex(static_cast<int>(index));
    updateChecked();
}

void QQuickTabBar::itemDestroyed(QQuickItem *item) {
    QQuickControl::itemDestroyed(item);
    if (!m_items.removeOne(item))
        return;
    emit countChanged();
    emit contentChildrenChanged();
    if (m_currentIndex >= count())
        setCurrentIndex(count() - 1);
    layoutTabs();
    updateImplicitSize();
}

void QQuickTabBar::addItem(QQuickItem *item) {
    if (!item || m_items.contains(item))
        return;
    item->setParentItem(this);
    m_items.append(item);
    QQuickItemPrivate::get(item)->addChangeListener(this, indicatorTypes | QQuickItemChangeListener::Destroyed);
    if (auto *button = qobject_cast<QQuickAbstractButton *>(item)) {
        button->setAutoExclusive(false);
        connect(button, &QQuickAbstractButton::clicked, this, [this, item] { buttonClicked(item); });
    }
    emit countChanged();
    emit contentChildrenChanged();
    if (m_currentIndex < 0)
        setCurrentIndex(0);
    else
        updateChecked();
    layoutTabs();
    updateImplicitSize();
}

void QQuickTabBar::removeItem(QQuickItem *item) {
    const auto index = m_items.indexOf(item);
    if (index < 0)
        return;
    m_items.removeAt(index);
    QQuickItemPrivate::get(item)->removeChangeListener(this, -1);
    disconnect(item, nullptr, this, nullptr);
    item->setParentItem(nullptr);
    emit countChanged();
    emit contentChildrenChanged();
    if (m_currentIndex >= count())
        setCurrentIndex(count() - 1);
    else
        updateChecked();
    layoutTabs();
    updateImplicitSize();
}

void QQuickTabBar::layoutTabs() {
    if (m_items.isEmpty())
        return;
    const qreal gaps = spacing() * static_cast<qreal>(m_items.size() - 1);
    const qreal each = (availableWidth() - gaps) / static_cast<qreal>(m_items.size());
    qreal x = leftPadding();
    for (QQuickItem *item : std::as_const(m_items)) {
        item->setPosition(QPointF(x, topPadding()));
        item->setSize(QSizeF(std::max<qreal>(0, each), availableHeight()));
        x += each + spacing();
    }
}

QSizeF QQuickTabBar::implicitControlSize() const {
    qreal widest = 0;
    qreal tallest = 0;
    for (QQuickItem *item : m_items) {
        widest = std::max(widest, item->implicitWidth());
        tallest = std::max(tallest, item->implicitHeight());
    }
    const auto n = static_cast<qreal>(m_items.size());
    const qreal content = n > 0 ? widest * n + spacing() * (n - 1) : 0;
    return QSizeF(std::max(implicitBackgroundWidth(), content + leftPadding() + rightPadding()),
                  std::max(implicitBackgroundHeight(), tallest + topPadding() + bottomPadding()));
}

void QQuickTabBar::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickControl::geometryChange(newGeometry, oldGeometry);
    layoutTabs();
}

void QQuickTabBar::itemImplicitWidthChanged(QQuickItem *item) {
    QQuickControl::itemImplicitWidthChanged(item);
    layoutTabs();
}

void QQuickTabBar::itemImplicitHeightChanged(QQuickItem *item) {
    QQuickControl::itemImplicitHeightChanged(item);
    layoutTabs();
}

QQmlListProperty<QObject> QQuickTabBar::contentData() {
    return QQmlListProperty<QObject>(this, nullptr, contentDataAppend, contentDataCount, contentDataAt, nullptr);
}

void QQuickTabBar::contentDataAppend(QQmlListProperty<QObject> *prop, QObject *object) {
    auto *bar = static_cast<QQuickTabBar *>(prop->object);
    if (auto *item = qobject_cast<QQuickItem *>(object)) {
        bar->addItem(item);
        return;
    }
    if (object) {
        QQmlListProperty<QObject> resources = bar->resources();
        resources.append(&resources, object);
    }
}

qsizetype QQuickTabBar::contentDataCount(QQmlListProperty<QObject> *prop) {
    return static_cast<QQuickTabBar *>(prop->object)->m_items.size();
}

QObject *QQuickTabBar::contentDataAt(QQmlListProperty<QObject> *prop, qsizetype index) {
    return static_cast<QQuickTabBar *>(prop->object)->m_items.value(index);
}

QQmlListProperty<QQuickItem> QQuickTabBar::contentChildren() {
    return QQmlListProperty<QQuickItem>(this, nullptr, nullptr, contentChildrenCount, contentChildrenAt, nullptr);
}

qsizetype QQuickTabBar::contentChildrenCount(QQmlListProperty<QQuickItem> *prop) {
    return static_cast<QQuickTabBar *>(prop->object)->m_items.size();
}

QQuickItem *QQuickTabBar::contentChildrenAt(QQmlListProperty<QQuickItem> *prop, qsizetype index) {
    return static_cast<QQuickTabBar *>(prop->object)->m_items.value(index);
}
