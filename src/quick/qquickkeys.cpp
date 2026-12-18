// MIT License - see LICENSE
#include "qquickkeys_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtQml/qqml.h>

void QQuickKeyEvent::reset(const QKeyEvent *event) {
    m_key = event->key();
    m_text = event->text();
    m_modifiers = static_cast<int>(event->modifiers().toInt());
    m_autoRepeat = event->isAutoRepeat();
    m_count = event->count();
    m_scanCode = event->nativeScanCode();
    m_accepted = false;
}

QQuickKeyFilterAttached::QQuickKeyFilterAttached(QObject *parent)
    : QObject(parent), m_item(qobject_cast<QQuickItem *>(parent)) {
    if (m_item) {
        QQuickItemPrivate *d = QQuickItemPrivate::get(m_item);
        next = d->keyHandler;
        d->keyHandler = this;
    }
}

QQuickKeyFilterAttached::~QQuickKeyFilterAttached() {
    if (!m_item)
        return;
    QQuickItemPrivate *d = QQuickItemPrivate::get(m_item);
    if (d->inDestructor)
        return;
    for (QQuickItemKeyFilter **link = &d->keyHandler; *link; link = &(*link)->next) {
        if (*link == this) {
            *link = next;
            break;
        }
    }
}

void QQuickKeyFilterAttached::passOn(QKeyEvent *event, bool press, bool post) {
    if (event->isAccepted() || !next)
        return;
    if (press)
        next->keyPressed(event, post);
    else
        next->keyReleased(event, post);
}

QQuickKeysAttached::QQuickKeysAttached(QObject *parent) : QQuickKeyFilterAttached(parent) {}

QQuickKeysAttached::~QQuickKeysAttached() = default;

QQuickKeysAttached *QQuickKeysAttached::qmlAttachedProperties(QObject *object) {
    return new QQuickKeysAttached(object);
}

void QQuickKeysAttached::setEnabled(bool enabled) {
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    emit enabledChanged();
}

void QQuickKeysAttached::setPriority(Priority priority) {
    if (m_priority == priority)
        return;
    m_priority = priority;
    emit priorityChanged();
}

QQmlListProperty<QQuickItem> QQuickKeysAttached::forwardTo() {
    return QQmlListProperty<QQuickItem>(this, &m_forwardTo);
}

namespace {

using KeySignal = void (QQuickKeysAttached::*)(QQuickKeyEvent *);

KeySignal signalForKey(int key) {
    switch (key) {
    case Qt::Key_0:
        return &QQuickKeysAttached::digit0Pressed;
    case Qt::Key_1:
        return &QQuickKeysAttached::digit1Pressed;
    case Qt::Key_2:
        return &QQuickKeysAttached::digit2Pressed;
    case Qt::Key_3:
        return &QQuickKeysAttached::digit3Pressed;
    case Qt::Key_4:
        return &QQuickKeysAttached::digit4Pressed;
    case Qt::Key_5:
        return &QQuickKeysAttached::digit5Pressed;
    case Qt::Key_6:
        return &QQuickKeysAttached::digit6Pressed;
    case Qt::Key_7:
        return &QQuickKeysAttached::digit7Pressed;
    case Qt::Key_8:
        return &QQuickKeysAttached::digit8Pressed;
    case Qt::Key_9:
        return &QQuickKeysAttached::digit9Pressed;
    case Qt::Key_Left:
        return &QQuickKeysAttached::leftPressed;
    case Qt::Key_Right:
        return &QQuickKeysAttached::rightPressed;
    case Qt::Key_Up:
        return &QQuickKeysAttached::upPressed;
    case Qt::Key_Down:
        return &QQuickKeysAttached::downPressed;
    case Qt::Key_Tab:
        return &QQuickKeysAttached::tabPressed;
    case Qt::Key_Backtab:
        return &QQuickKeysAttached::backtabPressed;
    case Qt::Key_Asterisk:
        return &QQuickKeysAttached::asteriskPressed;
    case Qt::Key_NumberSign:
        return &QQuickKeysAttached::numberSignPressed;
    case Qt::Key_Escape:
        return &QQuickKeysAttached::escapePressed;
    case Qt::Key_Return:
        return &QQuickKeysAttached::returnPressed;
    case Qt::Key_Enter:
        return &QQuickKeysAttached::enterPressed;
    case Qt::Key_Delete:
        return &QQuickKeysAttached::deletePressed;
    case Qt::Key_Space:
        return &QQuickKeysAttached::spacePressed;
    case Qt::Key_Back:
        return &QQuickKeysAttached::backPressed;
    case Qt::Key_Menu:
        return &QQuickKeysAttached::menuPressed;
    case Qt::Key_VolumeUp:
        return &QQuickKeysAttached::volumeUpPressed;
    case Qt::Key_VolumeDown:
        return &QQuickKeysAttached::volumeDownPressed;
    default:
        return nullptr;
    }
}

} // namespace

void QQuickKeysAttached::keyPressed(QKeyEvent *event, bool post) {
    if (!m_enabled || m_inForward || post != (m_priority == AfterItem)) {
        passOn(event, true, post);
        return;
    }
    // Items in forwardTo see the key first, as if they had the focus.
    if (!post && !m_forwardTo.isEmpty()) {
        m_inForward = true;
        const QList<QQuickItem *> targets = m_forwardTo;
        for (QQuickItem *target : targets) {
            if (!target || !target->isEnabled() || !target->isVisible())
                continue;
            QKeyEvent copy(event->type(), event->key(), event->modifiers(), event->text(), event->isAutoRepeat(),
                           static_cast<ushort>(event->count()));
            copy.setAccepted(false);
            QCoreApplication::sendEvent(target, &copy);
            if (copy.isAccepted()) {
                m_inForward = false;
                event->accept();
                return;
            }
        }
        m_inForward = false;
    }
    m_event.reset(event);
    if (const KeySignal signal = signalForKey(event->key());
        signal && isSignalConnected(QMetaMethod::fromSignal(signal))) {
        m_event.setAccepted(true);
        (this->*signal)(&m_event);
    }
    if (!m_event.isAccepted())
        emit pressed(&m_event);
    event->setAccepted(m_event.isAccepted());
    passOn(event, true, post);
}

void QQuickKeysAttached::keyReleased(QKeyEvent *event, bool post) {
    if (!m_enabled || m_inForward || post != (m_priority == AfterItem)) {
        passOn(event, false, post);
        return;
    }
    m_event.reset(event);
    emit released(&m_event);
    event->setAccepted(m_event.isAccepted());
    passOn(event, false, post);
}

QQuickKeyNavigationAttached::QQuickKeyNavigationAttached(QObject *parent) : QQuickKeyFilterAttached(parent) {}

QQuickKeyNavigationAttached::~QQuickKeyNavigationAttached() = default;

QQuickKeyNavigationAttached *QQuickKeyNavigationAttached::qmlAttachedProperties(QObject *object) {
    return new QQuickKeyNavigationAttached(object);
}

#define NT_KEYNAV_SETTER(Name, member, signal)                                                                         \
    void QQuickKeyNavigationAttached::Name(QQuickItem *item) {                                                         \
        if (member == item)                                                                                            \
            return;                                                                                                    \
        member = item;                                                                                                 \
        emit signal();                                                                                                 \
    }

NT_KEYNAV_SETTER(setLeft, m_left, leftChanged)
NT_KEYNAV_SETTER(setRight, m_right, rightChanged)
NT_KEYNAV_SETTER(setUp, m_up, upChanged)
NT_KEYNAV_SETTER(setDown, m_down, downChanged)
NT_KEYNAV_SETTER(setTab, m_tab, tabChanged)
NT_KEYNAV_SETTER(setBacktab, m_backtab, backtabChanged)

#undef NT_KEYNAV_SETTER

void QQuickKeyNavigationAttached::setPriority(Priority priority) {
    if (m_priority == priority)
        return;
    m_priority = priority;
    emit priorityChanged();
}

QQuickItem *QQuickKeyNavigationAttached::targetFor(int key) const {
    switch (key) {
    case Qt::Key_Left:
        return m_left;
    case Qt::Key_Right:
        return m_right;
    case Qt::Key_Up:
        return m_up;
    case Qt::Key_Down:
        return m_down;
    case Qt::Key_Tab:
        return m_tab;
    case Qt::Key_Backtab:
        return m_backtab;
    default:
        return nullptr;
    }
}

void QQuickKeyNavigationAttached::keyPressed(QKeyEvent *event, bool post) {
    if (post != (m_priority == AfterItem)) {
        passOn(event, true, post);
        return;
    }
    // A target that cannot take the focus passes the key on along its own navigation.
    QQuickItem *target = targetFor(event->key());
    for (int hops = 0; target && hops < 16 && (!target->isVisible() || !target->isEnabled()); ++hops) {
        auto *nav = qobject_cast<QQuickKeyNavigationAttached *>(
            qmlAttachedPropertiesObject<QQuickKeyNavigationAttached>(target, false));
        target = nav ? nav->targetFor(event->key()) : nullptr;
    }
    if (target) {
        target->forceActiveFocus(event->key() == Qt::Key_Backtab ? Qt::BacktabFocusReason
                                 : event->key() == Qt::Key_Tab   ? Qt::TabFocusReason
                                                                 : Qt::OtherFocusReason);
        event->accept();
        return;
    }
    passOn(event, true, post);
}

void QQuickKeyNavigationAttached::keyReleased(QKeyEvent *event, bool post) {
    if (post == (m_priority == AfterItem) && targetFor(event->key())) {
        event->accept();
        return;
    }
    passOn(event, false, post);
}

QQuickFocusScope::QQuickFocusScope(QQuickItem *parent) : QQuickItem(parent) { setFlag(ItemIsFocusScope); }

QQuickFocusScope::~QQuickFocusScope() = default;

#include "moc_qquickkeys_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
