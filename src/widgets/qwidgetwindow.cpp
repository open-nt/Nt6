// MIT License - see LICENSE
#include "qwidgetwindow_p.h"

#include "qtooltip_p.h"
#include "qwidget_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtGui/qaction.h>
#include <QtGui/qevent.h>
#include <QtWidgets/qabstractscrollarea.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qtooltip.h>
#include <QtWidgets/qwidget.h>

#include <algorithm>
#include <utility>

using QtPrivate::WidgetAccess;

namespace {

// The key and the modifiers of a key event as a key sequence has them. Shift is left out for the keys that are not
// letters, digits or named keys, since the Shift that makes a + from a = is not asked for in a shortcut.
int shortcutCode(int key, Qt::KeyboardModifiers modifiers) {
    int code = key;
    if (modifiers & Qt::ShiftModifier)
        code |= Qt::SHIFT;
    if (modifiers & Qt::ControlModifier)
        code |= Qt::CTRL;
    if (modifiers & Qt::AltModifier)
        code |= Qt::ALT;
    if (modifiers & Qt::MetaModifier)
        code |= Qt::META;
    return code;
}

int normalizedShortcut(int code) {
    const int key = code & 0x01ffffff;
    const bool symbol = key > Qt::Key_Space && key < 0x7f && !(key >= '0' && key <= '9') && !(key >= 'A' && key <= 'Z');
    return symbol ? code & ~static_cast<int>(Qt::SHIFT) : code;
}

// Whether the shortcut of `action`, which was added to `owner`, works while `focus` has the focus. With
// `applicationOnly`, only shortcuts of the whole application do: the search is in another window.
bool inContext(const QAction *action, const QWidget *owner, const QWidget *focus, bool applicationOnly) {
    switch (action->shortcutContext()) {
    case Qt::ApplicationShortcut:
        return true;
    case Qt::WindowShortcut:
        return !applicationOnly;
    case Qt::WidgetShortcut:
        return !applicationOnly && focus == owner;
    case Qt::WidgetWithChildrenShortcut:
        if (applicationOnly)
            return false;
        for (const QWidget *w = focus; w; w = w->parentWidget()) {
            if (w == owner)
                return true;
            if (w->isWindow())
                break;
        }
        return false;
    }
    return false;
}

// Finds the enabled action with the shortcut among the actions of `w`, of the menus of those, and of the children,
// whose shortcut works while `focus` has the focus.
QAction *findShortcut(QWidget *w, int code, std::vector<const QWidget *> &seen, bool checkHidden, const QWidget *focus,
                      bool applicationOnly) {
    if (std::find(seen.begin(), seen.end(), w) != seen.end())
        return nullptr;
    seen.push_back(w);
    if (checkHidden && (w->isHidden() || !w->isEnabled()))
        return nullptr;
    for (QAction *action : w->actions()) {
        bool keyMatches = false;
        if (action->isEnabled())
            for (const QKeySequence &key : action->shortcuts())
                keyMatches = keyMatches || normalizedShortcut(key[0]) == code;
        if (keyMatches && inContext(action, w, focus, applicationOnly))
            return action;
        if (QWidget *menu = action->menu<QWidget *>())
            if (QAction *found = findShortcut(menu, code, seen, false, focus, applicationOnly))
                return found;
    }
    for (QObject *child : w->children())
        if (auto *widget = dynamic_cast<QWidget *>(child))
            if (!widget->isWindow())
                if (QAction *found = findShortcut(widget, code, seen, true, focus, applicationOnly))
                    return found;
    return nullptr;
}

} // namespace

QWidgetWindow::QWidgetWindow(QWidget *widget) : m_widget(widget) {
    // Whoever changed the state, the application or the user with the title bar, the widget is told.
    QObject::connect(this, &QWindow::windowStateChanged, this, [this] {
        const Qt::WindowStates before = std::exchange(m_states, windowStates());
        if (!m_widget || before == m_states)
            return;
        QWindowStateChangeEvent change(before);
        QCoreApplication::sendEvent(m_widget, &change);
    });
}

QWidgetWindow::~QWidgetWindow() = default;

QObject *QWidgetWindow::focusObject() const {
    if (!m_widget)
        return QPaintDeviceWindow::focusObject();
    QWidget *focus = m_widget->focusWidget();
    return focus ? focus : m_widget;
}

void QWidgetWindow::forget(QWidget *widget) {
    if (m_grab == widget)
        m_grab = nullptr;
    if (m_under == widget)
        m_under = nullptr;
    if (m_popup == widget)
        m_popup = nullptr;
}

void QWidgetWindow::paintEvent(QPaintEvent *event) {
    if (m_widget)
        WidgetAccess::paintTree(m_widget, event->region());
}

void QWidgetWindow::resizeEvent(QResizeEvent *event) {
    QPaintDeviceWindow::resizeEvent(event);
    if (!m_widget)
        return;
    QWidget::Data &d = WidgetAccess::data(m_widget);
    d.geometry = geometry();
    d.geometrySet = true;
    d.pendingResize = false; // this event supersedes one held back while the widget was hidden
    QResizeEvent resize(event->size(), event->oldSize());
    QCoreApplication::sendEvent(m_widget, &resize);
    WidgetAccess::inputAreaChanged(m_widget);
}

void QWidgetWindow::moveEvent(QMoveEvent *event) {
    if (!m_widget)
        return;
    QWidget::Data &d = WidgetAccess::data(m_widget);
    d.geometry = geometry();
    d.geometrySet = true;
    d.pendingMove = false;
    QMoveEvent move(event->pos(), event->oldPos());
    QCoreApplication::sendEvent(m_widget, &move);
}

void QWidgetWindow::showEvent(QShowEvent *event) {
    (void)event;
    if (!m_widget)
        return;
    // The android platform routes a touch beside a window that is not modal to the window below it.
    setProperty("_nt_modal", m_widget->isModal());
    if (m_widget->isModal())
        WidgetAccess::modalShown(m_widget);
}

void QWidgetWindow::hideEvent(QHideEvent *event) {
    (void)event;
    if (m_widget)
        WidgetAccess::modalHidden(m_widget);
    cancelToolTip();
    m_grab = nullptr;
    m_popup = nullptr;
    if (m_under) {
        QEvent leave(QEvent::Leave);
        for (QWidget *w = m_under; w; w = WidgetAccess::up(w)) {
            WidgetAccess::setUnderMouse(w, false);
            QCoreApplication::sendEvent(w, &leave);
        }
        m_under = nullptr;
    }
    if (m_widget)
        WidgetAccess::sendHideEvents(m_widget);
}

void QWidgetWindow::closeEvent(QCloseEvent *event) {
    if (!m_widget)
        return;
    // A window that a modal window blocks cannot be closed.
    if (WidgetAccess::blockedByModal(m_widget)) {
        event->ignore();
        return;
    }
    // A popup that is open, as a menu, is closed instead, and the window stays: Android's Back key asks the window
    // on top to close, and a popup is part of its window in Nt.
    if (m_popup && m_popup->isVisible()) {
        QWidget *popup = m_popup;
        m_popup = nullptr;
        popup->hide();
        event->ignore();
        return;
    }
    QCloseEvent close;
    QCoreApplication::sendEvent(m_widget, &close);
    event->setAccepted(close.isAccepted());
    if (close.isAccepted() && m_widget && m_widget->testAttribute(Qt::WA_DeleteOnClose))
        m_widget->deleteLater();
}

void QWidgetWindow::updateCursor() {
    QCursor cursor;
    for (QWidget *w = m_under; w; w = WidgetAccess::up(w)) {
        if (WidgetAccess::data(w).cursorSet) {
            cursor = WidgetAccess::data(w).cursor;
            break;
        }
    }
    if (cursor != this->cursor())
        setCursor(cursor);
}

void QWidgetWindow::focusInEvent(QFocusEvent *event) {
    (void)event;
    if (m_widget)
        WidgetAccess::windowActivated(m_widget, true);
}

void QWidgetWindow::focusOutEvent(QFocusEvent *event) {
    (void)event;
    if (m_widget)
        WidgetAccess::windowActivated(m_widget, false);
}

namespace {

// Sends the event that make() builds to `target` and then to its ancestors until a widget accepts it,
// with the position `startPos` translated for each of them. A disabled widget swallows the event.
template <typename Make> bool propagate(QWidget *target, const QPointF &startPos, Make make) {
    QPointF pos = startPos;
    for (QWidget *w = target; w; w = WidgetAccess::up(w)) {
        if (!w->isEnabled())
            return true;
        auto event = make(pos);
        event.accept();
        QCoreApplication::sendEvent(w, &event);
        if (event.isAccepted())
            return true;
        if (w->testAttribute(Qt::WA_NoMousePropagation))
            return false;
        pos += QPointF(w->geometry().topLeft());
    }
    return false;
}

// Asks the widget with the focus, then its parents, whether one of them wants `event` as a key press rather than
// have it activate a shortcut: a widget that does accepts the QEvent::ShortcutOverride event.
bool shortcutOverridden(QWidget *focus, const QKeyEvent *event) {
    for (QWidget *w = focus; w; w = WidgetAccess::up(w)) {
        if (!w->isEnabled())
            return false;
        QKeyEvent ask(QEvent::ShortcutOverride, event->key(), event->modifiers(), event->text(), event->isAutoRepeat(),
                      static_cast<ushort>(event->count()));
        ask.ignore();
        QCoreApplication::sendEvent(w, &ask);
        if (ask.isAccepted())
            return true;
    }
    return false;
}

} // namespace

void QWidgetWindow::updateUnderMouse(QWidget *target, const QPointF &local, const QPointF &global) {
    if (target == m_under)
        return;
    QWidget *old = m_under;
    m_under = target;
    // Leave the widgets that the mouse is no longer over, bottom up, then enter the new ones, top down.
    std::vector<QWidget *> newChain;
    for (QWidget *w = target; w; w = WidgetAccess::up(w))
        newChain.push_back(w);
    for (QWidget *w = old; w; w = WidgetAccess::up(w)) {
        if (std::find(newChain.begin(), newChain.end(), w) != newChain.end())
            break;
        WidgetAccess::setUnderMouse(w, false);
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(w, &leave);
    }
    std::vector<QWidget *> oldChain;
    for (QWidget *w = old; w; w = WidgetAccess::up(w))
        oldChain.push_back(w);
    for (auto it = newChain.rbegin(); it != newChain.rend(); ++it) {
        QWidget *w = *it;
        if (std::find(oldChain.begin(), oldChain.end(), w) != oldChain.end())
            continue;
        WidgetAccess::setUnderMouse(w, true);
        const QPoint offset = w->mapTo(m_widget, QPoint(0, 0));
        QEnterEvent enter(local - QPointF(offset), global);
        QCoreApplication::sendEvent(w, &enter);
    }
    updateCursor();
}

void QWidgetWindow::deliverMouse(QMouseEvent *event, QWidget *target) {
    if (!target)
        return;
    const QPointF local = event->position() - QPointF(target->mapTo(m_widget, QPoint(0, 0)));
    const bool handled = propagate(target, local, [&](const QPointF &pos) {
        return QMouseEvent(event->type(), pos, event->globalPosition(), event->button(), event->buttons(),
                           event->modifiers());
    });
    event->setAccepted(handled);
}

QWidget *QWidgetWindow::explicitGrab() const {
    QWidget *grabber = QWidget::mouseGrabber();
    return grabber && grabber->window() == m_widget ? grabber : nullptr;
}

void QWidgetWindow::mousePressEvent(QMouseEvent *event) {
    if (!m_widget)
        return;
    if (WidgetAccess::blockedByModal(m_widget)) {
        event->ignore();
        return;
    }
    cancelToolTip();
    m_pressedAt = event->pos();
    if (m_popup && !m_grab) {
        // A press outside the popup closes it, and does nothing else.
        bool inside = false;
        for (QWidget *w = WidgetAccess::widgetAt(m_widget, event->pos()); w; w = WidgetAccess::up(w)) {
            // A submenu is part of the popup of its menu, and the widget that opened the popup gets the press.
            for (QWidget *p = w; p && !inside; p = WidgetAccess::data(p).popupParent.data())
                inside = p == m_popup;
            inside = inside || w == WidgetAccess::data(m_popup.data()).popupAnchor.data();
        }
        if (!inside) {
            QWidget *popup = m_popup;
            m_popup = nullptr;
            popup->hide();
            event->accept();
            return;
        }
    }
    // A grab with no other button held is left from a press whose release went elsewhere, as to a drag.
    if (m_grab && (event->buttons() & ~event->button()) == Qt::NoButton)
        m_grab = nullptr;
    QWidget *target = explicitGrab() ? explicitGrab()
                      : m_grab        ? m_grab.data()
                                      : WidgetAccess::widgetAt(m_widget, event->pos());
    if (!m_grab) {
        m_grab = target;
        updateUnderMouse(target, event->position(), event->globalPosition());
        if (target->isEnabled() && (target->focusPolicy() & Qt::ClickFocus))
            target->setFocus();
    }
    deliverMouse(event, target);
    // The right button asks for a context menu, after the widget has had the press.
    if (event->button() == Qt::RightButton && target && !m_popup) {
        const QPointF local = event->position() - QPointF(target->mapTo(m_widget, QPoint(0, 0)));
        propagate(target, local, [&](const QPointF &pos) {
            return QContextMenuEvent(QContextMenuEvent::Mouse, pos.toPoint(), event->globalPosition().toPoint(),
                                     event->modifiers());
        });
    }
}

void QWidgetWindow::mouseDoubleClickEvent(QMouseEvent *event) {
    if (!m_widget)
        return;
    if (WidgetAccess::blockedByModal(m_widget)) {
        event->ignore();
        return;
    }
    QWidget *target = explicitGrab() ? explicitGrab()
                      : m_grab        ? m_grab.data()
                                      : WidgetAccess::widgetAt(m_widget, event->pos());
    if (!m_grab)
        m_grab = target;
    deliverMouse(event, target);
}

void QWidgetWindow::mouseReleaseEvent(QMouseEvent *event) {
    if (!m_widget)
        return;
    if (WidgetAccess::blockedByModal(m_widget)) {
        event->ignore();
        return;
    }
    QWidget *target = explicitGrab() ? explicitGrab()
                      : m_grab        ? m_grab.data()
                                      : WidgetAccess::widgetAt(m_widget, event->pos());
    // A press that stayed where it was, not one that dragged or scrolled.
    const bool tap = event->button() == Qt::LeftButton &&
                     (event->pos() - m_pressedAt).manhattanLength() < QApplication::startDragDistance();
    const QPointer<QWidget> released(target);
    deliverMouse(event, target);
    if (tap && released)
        WidgetAccess::tappedInput(released);
    if (event->buttons() == Qt::NoButton) {
        m_grab = nullptr;
        // The mouse may have moved to another widget while the button was down.
        QWidget *under = WidgetAccess::widgetAt(m_widget, event->pos());
        updateUnderMouse(under, event->position(), event->globalPosition());
    }
}

void QWidgetWindow::mouseMoveEvent(QMouseEvent *event) {
    if (!m_widget)
        return;
    if (WidgetAccess::blockedByModal(m_widget)) {
        cancelToolTip();
        updateUnderMouse(nullptr, QPointF(), QPointF());
        event->ignore();
        return;
    }
    if (QWidget *grabber = explicitGrab()) {
        // grabMouse(): the grabber gets every move, with a button held or not.
        cancelToolTip();
        deliverMouse(event, grabber);
        return;
    }
    if (m_grab && event->buttons() != Qt::NoButton) {
        cancelToolTip();
        deliverMouse(event, m_grab);
        return;
    }
    QWidget *under = WidgetAccess::widgetAt(m_widget, event->pos());
    updateUnderMouse(under, event->position(), event->globalPosition());
    toolTipMoved(under, event->pos(), event->globalPos());
    if (under->hasMouseTracking())
        deliverMouse(event, under);
}

void QWidgetWindow::wheelEvent(QWheelEvent *event) {
    if (!m_widget)
        return;
    if (WidgetAccess::blockedByModal(m_widget)) {
        event->ignore();
        return;
    }
    cancelToolTip();
    QWidget *target = WidgetAccess::widgetAt(m_widget, event->position().toPoint());
    const QPointF local = event->position() - QPointF(target->mapTo(m_widget, QPoint(0, 0)));
    const bool handled = propagate(target, local, [&](const QPointF &pos) {
        return QWheelEvent(pos, event->globalPosition(), event->pixelDelta(), event->angleDelta(), event->buttons(),
                           event->modifiers());
    });
    event->setAccepted(handled);
}

// Touch events go to the widget under the first finger, or the nearest ancestor that has Qt::WA_AcceptTouchEvents, and
// that widget gets the rest of the sequence if it accepts the TouchBegin event. If no widget does, the event is ignored
// and the window system interface sends the first finger as the mouse.
void QWidgetWindow::touchEvent(QTouchEvent *event) {
    const auto deliver = [&](QWidget *target) {
        QList<QEventPoint> points = event->points();
        const QPoint origin = target->mapTo(m_widget, QPoint(0, 0));
        for (QEventPoint &p : points) {
            p.setPosition(p.scenePosition() - QPointF(origin));
            p.setPressPosition(p.pressPosition() - QPointF(origin));
        }
        QTouchEvent copy(event->type(), event->modifiers(), points);
        QCoreApplication::sendEvent(target, &copy);
        return copy.isAccepted();
    };
    event->ignore();
    if (!m_widget || WidgetAccess::blockedByModal(m_widget))
        return;
    if (event->type() == QEvent::TouchBegin) {
        m_touchTarget = nullptr;
        if (event->pointCount() == 0)
            return;
        cancelToolTip();
        for (QWidget *w = WidgetAccess::widgetAt(m_widget, event->point(0).scenePosition().toPoint());
             w && !m_touchTarget; w = w->parentWidget()) {
            if (w->testAttribute(Qt::WA_AcceptTouchEvents) && deliver(w))
                m_touchTarget = w;
        }
        event->setAccepted(!m_touchTarget.isNull());
        return;
    }
    if (m_touchTarget) {
        deliver(m_touchTarget);
        event->accept();
    }
    if (event->type() == QEvent::TouchEnd || event->type() == QEvent::TouchCancel)
        m_touchTarget = nullptr;
}

void QWidgetWindow::keyPressEvent(QKeyEvent *event) {
    if (!m_widget)
        return;
    if (WidgetAccess::blockedByModal(m_widget)) {
        event->ignore();
        return;
    }
    cancelToolTip();
    if (!m_popup && !event->isAutoRepeat() && event->modifiers() == Qt::AltModifier && event->key() >= Qt::Key_A &&
        event->key() <= Qt::Key_Z && WidgetAccess::activateMnemonic(m_widget, event->key())) {
        event->accept();
        return;
    }
    // The shortcuts that widgets grabbed with QWidget::grabShortcut().
    if (!m_popup && ((event->modifiers() & ~Qt::ShiftModifier) != Qt::NoModifier || event->key() >= 0x01000000) &&
        WidgetAccess::activateGrabbedShortcut(
            m_widget, normalizedShortcut(shortcutCode(event->key(), event->modifiers())), event->isAutoRepeat(),
            normalizedShortcut, [&] { return shortcutOverridden(WidgetAccess::focusWidgetOf(m_widget), event); })) {
        event->accept();
        return;
    }
    if (!m_popup && !event->isAutoRepeat()) {
        std::vector<const QWidget *> seen;
        const int code = normalizedShortcut(shortcutCode(event->key(), event->modifiers()));
        if ((event->modifiers() & ~Qt::ShiftModifier) != Qt::NoModifier || event->key() >= 0x01000000) {
            const QWidget *focus = WidgetAccess::focusWidgetOf(m_widget);
            QAction *action = findShortcut(m_widget, code, seen, true, focus, false);
            // The shortcuts of the whole application work in the other windows too.
            for (QWidget *top : QApplication::topLevelWidgets()) {
                if (action)
                    break;
                if (top != m_widget && !top->isHidden())
                    action = findShortcut(top, code, seen, true, focus, true);
            }
            if (action && shortcutOverridden(WidgetAccess::focusWidgetOf(m_widget), event))
                action = nullptr;
            if (action) {
                action->trigger();
                event->accept();
                return;
            }
        }
    }
    QWidget *grabber = QWidget::keyboardGrabber();
    QWidget *target = grabber && grabber->window() == m_widget ? grabber : WidgetAccess::focusWidgetOf(m_widget);
    if (!target)
        target = m_widget;
    const bool handled = propagate(target, QPointF(), [&](const QPointF &) {
        return QKeyEvent(event->type(), event->key(), event->modifiers(), event->nativeScanCode(),
                         event->nativeVirtualKey(), event->nativeModifiers(), event->text(), event->isAutoRepeat(),
                         static_cast<ushort>(event->count()));
    });
    event->setAccepted(handled);
    // The Menu key, or Shift+F10, asks the widget with the focus for its context menu, at its middle.
    const bool menuKey =
        event->key() == Qt::Key_Menu || (event->key() == Qt::Key_F10 && event->modifiers() == Qt::ShiftModifier);
    if (menuKey && !event->isAutoRepeat() && !m_popup) {
        const QPoint at = target->rect().center();
        propagate(target, QPointF(at), [&](const QPointF &pos) {
            return QContextMenuEvent(QContextMenuEvent::Keyboard, pos.toPoint(), target->mapToGlobal(at),
                                     event->modifiers());
        });
    }
}

void QWidgetWindow::keyReleaseEvent(QKeyEvent *event) {
    if (!m_widget)
        return;
    if (WidgetAccess::blockedByModal(m_widget)) {
        event->ignore();
        return;
    }
    QWidget *grabber = QWidget::keyboardGrabber();
    QWidget *target = grabber && grabber->window() == m_widget ? grabber : WidgetAccess::focusWidgetOf(m_widget);
    if (!target)
        target = m_widget;
    const bool handled = propagate(target, QPointF(), [&](const QPointF &) {
        return QKeyEvent(event->type(), event->key(), event->modifiers(), event->nativeScanCode(),
                         event->nativeVirtualKey(), event->nativeModifiers(), event->text(), event->isAutoRepeat(),
                         static_cast<ushort>(event->count()));
    });
    event->setAccepted(handled);
}

namespace {

// The widget at `pos` of `root` that takes drops: one that accepts them, or the viewport of a scroll area that does.
QWidget *dropTargetAt(QWidget *root, const QPoint &pos) {
    for (QWidget *w = WidgetAccess::widgetAt(root, pos); w; w = WidgetAccess::up(w)) {
        if (!w->isEnabled())
            continue;
        if (w->acceptDrops())
            return w;
        auto *area = qobject_cast<QAbstractScrollArea *>(w->parentWidget());
        if (area && area->viewport() == w && area->acceptDrops() && area->isEnabled())
            return w;
    }
    return nullptr;
}

} // namespace

// A drag of this program is over the window: the widget under it that takes drops gets the enter, move, leave and
// drop events, in its own coordinates.
void QWidgetWindow::handleDrag(QEvent *event) {
    if (event->type() == QEvent::DragLeave || !m_widget || WidgetAccess::blockedByModal(m_widget)) {
        if (m_dropTarget) {
            QDragLeaveEvent leave;
            QCoreApplication::sendEvent(m_dropTarget.data(), &leave);
        }
        m_dropTarget = nullptr;
        m_dropAccepted = false;
        event->ignore();
        return;
    }
    auto *e = static_cast<QDropEvent *>(event);
    const QPoint pos = e->position().toPoint();
    QWidget *target = dropTargetAt(m_widget, pos);
    const QPoint local = target ? pos - target->mapTo(m_widget, QPoint(0, 0)) : QPoint();
    const auto copy = [&](QDropEvent &out) {
        out.setSource(e->source());
        out.setProposedAction(e->proposedAction());
        out.setDropAction(e->dropAction());
    };
    if (event->type() == QEvent::Drop) {
        if (!target || target != m_dropTarget || !m_dropAccepted) {
            e->ignore();
        } else {
            QDropEvent drop(QPointF(local), e->possibleActions(), e->mimeData(), e->buttons(), e->modifiers());
            copy(drop);
            QCoreApplication::sendEvent(target, &drop);
            e->setDropAction(drop.dropAction());
            e->setAccepted(drop.isAccepted());
        }
        m_dropTarget = nullptr;
        m_dropAccepted = false;
        return;
    }
    if (target != m_dropTarget) {
        if (m_dropTarget) {
            QDragLeaveEvent leave;
            QCoreApplication::sendEvent(m_dropTarget.data(), &leave);
        }
        m_dropTarget = target;
        m_dropAccepted = false;
        if (target) {
            QDragEnterEvent enter(local, e->possibleActions(), e->mimeData(), e->buttons(), e->modifiers());
            copy(enter);
            QCoreApplication::sendEvent(target, &enter);
            m_dropAccepted = enter.isAccepted();
            e->setDropAction(enter.dropAction());
            // Qt sends a move right after an accepted enter, so the widget can refuse the spot.
            if (m_dropAccepted) {
                QDragMoveEvent move(local, e->possibleActions(), e->mimeData(), e->buttons(), e->modifiers());
                copy(move);
                move.setDropAction(enter.dropAction());
                move.accept();
                QCoreApplication::sendEvent(target, &move);
                m_dropAccepted = move.isAccepted();
                e->setDropAction(move.dropAction());
            }
        }
    } else if (target && m_dropAccepted) {
        QDragMoveEvent move(local, e->possibleActions(), e->mimeData(), e->buttons(), e->modifiers());
        copy(move);
        move.accept();
        QCoreApplication::sendEvent(target, &move);
        m_dropAccepted = move.isAccepted();
        e->setDropAction(move.dropAction());
    }
    // The window keeps the drag while any widget in it might take it, so that moves keep coming.
    e->setAccepted(target != nullptr && m_dropAccepted);
}

bool QWidgetWindow::event(QEvent *event) {
    switch (event->type()) {
    case QEvent::DragEnter:
    case QEvent::DragMove:
    case QEvent::DragLeave:
    case QEvent::Drop:
        handleDrag(event);
        return true;
    default:
        break;
    }
    if (event->type() == QEvent::ShortcutOverride && m_widget) {
        // A QShortcut is about to take the key: the widget with the focus may want it instead.
        event->setAccepted(!WidgetAccess::blockedByModal(m_widget) &&
                           shortcutOverridden(WidgetAccess::focusWidgetOf(m_widget), static_cast<QKeyEvent *>(event)));
        return true;
    }
    if (event->type() == QEvent::Enter && m_widget) {
        auto *e = static_cast<QEnterEvent *>(event);
        QWidget *under = WidgetAccess::widgetAt(m_widget, e->pos());
        updateUnderMouse(under, e->position(), e->globalPosition());
        return true;
    }
    if (event->type() == QEvent::Leave && m_widget) {
        cancelToolTip();
        updateUnderMouse(nullptr, QPointF(), QPointF());
        return true;
    }
    return QPaintDeviceWindow::event(event);
}

// The mouse is at `pos` in the window, over `under`: a tool tip that is shown stays while the mouse is on its widget,
// and otherwise the mouse has to rest before the next one is asked for.
void QWidgetWindow::toolTipMoved(QWidget *under, const QPoint &pos, const QPoint &globalPos) {
    const QPoint inWidget = pos - WidgetAccess::windowOffset(under);
    if (QtPrivate::toolTipFollowsMouse(under, inWidget))
        return;
    if (m_tipTimer)
        killTimer(m_tipTimer);
    m_tipWidget = under;
    m_tipPos = pos;
    m_tipGlobalPos = globalPos;
    m_tipTimer = startTimer(QtPrivate::toolTipDelay());
}

void QWidgetWindow::cancelToolTip() {
    if (m_tipTimer) {
        killTimer(m_tipTimer);
        m_tipTimer = 0;
    }
    QToolTip::hideText();
}

void QWidgetWindow::timerEvent(QTimerEvent *event) {
    if (event->timerId() != m_tipTimer) {
        QPaintDeviceWindow::timerEvent(event);
        return;
    }
    killTimer(m_tipTimer);
    m_tipTimer = 0;
    // Ask the widget under the mouse, and its parents in turn, until one has a tool tip.
    QPoint pos = m_tipPos - WidgetAccess::windowOffset(m_tipWidget);
    for (QWidget *w = m_tipWidget; w; w = WidgetAccess::up(w)) {
        QHelpEvent help(QEvent::ToolTip, pos, m_tipGlobalPos);
        help.accept();
        QCoreApplication::sendEvent(w, &help);
        if (help.isAccepted())
            return;
        pos += w->geometry().topLeft();
    }
}
