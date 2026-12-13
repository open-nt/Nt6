// MIT License - see LICENSE
#include <QtWidgets/qwhatsthis.h>

#include <QtCore/qcoreapplication.h>
#include <QtCore/qpointer.h>
#include <QtGui/qaction.h>
#include <QtGui/qevent.h>
#include <QtGui/qguiapplication.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qmenu.h>
#include <QtWidgets/qmenubar.h>
#include <QtWidgets/qtooltip.h>
#include <QtWidgets/qwidget.h>

namespace {

// While What's This mode is on: takes the next click and shows the help of the widget under it.
class WhatsThisFilter : public QObject {
public:
    bool eventFilter(QObject *watched, QEvent *event) override {
        if (event->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) {
            QWhatsThis::leaveWhatsThisMode();
            return true;
        }
        if (event->type() == QEvent::MouseButtonRelease && m_leaveOnRelease) {
            // The release of a click on a menu item, which would trigger the item.
            QWhatsThis::leaveWhatsThisMode();
            return true;
        }
        if (event->type() != QEvent::MouseButtonPress)
            return event->type() == QEvent::MouseButtonRelease || event->type() == QEvent::MouseButtonDblClick;
        if (m_leaveOnRelease)
            return true;
        auto *widget = qobject_cast<QWidget *>(watched);
        if (!widget)
            return false; // the window passes it to its widgets
        const auto *mouse = static_cast<QMouseEvent *>(event);
        if (qobject_cast<QMenuBar *>(widget))
            return false; // the menus open as usual, and a click on an item shows its help
        QString text;
        if (auto *menu = qobject_cast<QMenu *>(widget)) {
            QAction *action = menu->actionAt(mouse->position().toPoint());
            if (action && action->menu<QMenu *>())
                return false; // a submenu opens
            text = action ? action->whatsThis() : QString();
            // The menus close, and the mode lasts until the release, which must not trigger the item.
            while (QWidget *popup = QApplication::activePopupWidget())
                popup->close();
            m_leaveOnRelease = true;
        }
        for (QWidget *w = widget; w && text.isEmpty(); w = w->isWindow() ? nullptr : w->parentWidget())
            text = w->whatsThis();
        if (!m_leaveOnRelease)
            QWhatsThis::leaveWhatsThisMode();
        if (!text.isEmpty())
            QWhatsThis::showText(mouse->globalPosition().toPoint(), text, widget);
        return true;
    }

private:
    bool m_leaveOnRelease = false;
};

QPointer<WhatsThisFilter> &filter() {
    static QPointer<WhatsThisFilter> instance;
    return instance;
}

} // namespace

/*!
    \class QWhatsThis
    \inmodule NtWidgets
    \since 6.0
    \brief The QWhatsThis class shows the "What's This?" help of widgets.

    In What's This mode the cursor is a question mark, and a click on a widget shows its QWidget::whatsThis() text,
    or that of its nearest parent that has one. Menus open as usual, and a click on a menu item shows the item's
    QAction::whatsThis() instead of triggering it; tool buttons take the text of their default action. Escape leaves
    the mode. createAction() makes an action that turns it on, for a Help menu:

    \code
    helpMenu->addAction(QWhatsThis::createAction(this));
    portEdit->setWhatsThis("The UDP port that the radio listens on.");
    \endcode

    \differences
    The text is shown as a tool tip, so it goes away when the mouse moves. Shift+F1 turns the mode on only through
    the action of createAction().
    \enddifferences

    \sa QWidget::setWhatsThis()
*/

/*!
    Turns What's This mode on: the next click on a widget shows its help.
*/
void QWhatsThis::enterWhatsThisMode() {
    if (inWhatsThisMode() || !qApp)
        return;
    filter() = new WhatsThisFilter;
    filter()->setParent(qApp);
    qApp->installEventFilter(filter().data());
    QGuiApplication::setOverrideCursor(QCursor(Qt::WhatsThisCursor));
}

/*!
    Returns \c true while What's This mode is on.
*/
bool QWhatsThis::inWhatsThisMode() { return !filter().isNull(); }

/*!
    Turns What's This mode off.
*/
void QWhatsThis::leaveWhatsThisMode() {
    if (!inWhatsThisMode())
        return;
    filter()->deleteLater();
    if (qApp)
        qApp->removeEventFilter(filter().data());
    filter() = nullptr;
    QGuiApplication::restoreOverrideCursor();
}

/*!
    Shows \a text at \a pos on the screen, as the help of the widget \a w.
*/
void QWhatsThis::showText(const QPoint &pos, const QString &text, QWidget *w) { QToolTip::showText(pos, text, w); }

/*!
    Hides the help that showText() shows.
*/
void QWhatsThis::hideText() { QToolTip::hideText(); }

/*!
    Returns a new action, a child of \a parent, that turns What's This mode on when it is triggered.
*/
QAction *QWhatsThis::createAction(QObject *parent) {
    auto *action = new QAction(QStringLiteral("What's This?"), parent);
    action->setShortcut(QKeySequence(QKeyCombination(Qt::ShiftModifier, Qt::Key_F1)));
    QObject::connect(action, &QAction::triggered, action, [] { enterWhatsThisMode(); });
    return action;
}
