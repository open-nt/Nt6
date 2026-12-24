// MIT License - see LICENSE
#include "qaccessiblewidgets_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtGui/qwindow.h>
#include <QtWidgets/qaccessiblewidget.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qwidget.h>

/*!
    \class QAccessibleWidget
    \brief The QAccessibleWidget class implements QAccessibleInterface for widgets, and is the base class of the
    interfaces of custom widgets.

    \since 4.0

    It gives the widget's place in the tree (its parent widget and child widgets), its geometry, its name (the
    accessible name, else the window title of a window, else the text of a QLabel whose buddy it is), its
    description (the accessible description, else the tool tip), its help (What's This) and its states, and the
    SetFocus action for widgets that take the focus.

    Nt Widgets gives the standard widgets interfaces of their own (buttons, labels, line edits, sliders, item views,
    menus and more). A custom widget gets a QAccessibleWidget with the role QAccessible::Client, or a subclass made by a
    factory installed with QAccessible::installFactory():

    \code
    class GaugeInterface : public QAccessibleWidget, public QAccessibleValueInterface {
    public:
        explicit GaugeInterface(Gauge *gauge) : QAccessibleWidget(gauge, QAccessible::Indicator) {}
        void *interface_cast(QAccessible::InterfaceType type) override {
            if (type == QAccessible::ValueInterface)
                return static_cast<QAccessibleValueInterface *>(this);
            return QAccessibleWidget::interface_cast(type);
        }
        // currentValue(), maximumValue() and the rest from the gauge.
    };
    \endcode

    \differences
    The signals of addControllingSignal() are kept, but do not yet produce QAccessible::Controller relations.
    \enddifferences

    \sa QAccessible, QAccessibleObject
*/

/*!
    Constructs the interface of \a widget with \a role. A non-empty \a name replaces the name the widget gives.
*/
QAccessibleWidget::QAccessibleWidget(QWidget *widget, QAccessible::Role role, const QString &name)
    : QAccessibleObject(widget), m_role(role), m_name(name) {}

/*!
    Destroys the interface.
*/
QAccessibleWidget::~QAccessibleWidget() = default;

/*!
    Returns the widget.
*/
QWidget *QAccessibleWidget::widget() const { return static_cast<QWidget *>(object()); }

/*!
    Returns the parent object of the widget.
*/
QObject *QAccessibleWidget::parentObject() const {
    QWidget *w = widget();
    return w ? w->parentWidget() : nullptr;
}

/*!
    Records that the widget controls other objects through \a signal, given with \c SIGNAL().
*/
void QAccessibleWidget::addControllingSignal(const QString &signal) {
    if (!m_controllingSignals.contains(signal))
        m_controllingSignals.append(signal);
}

/*!
    \overload
    Records that the widget controls other objects through \a signal, given with \c SIGNAL().
*/
void QAccessibleWidget::addControllingSignal(const char *signal) { addControllingSignal(QString::fromLatin1(signal)); }

/*!
    \reimp
*/
bool QAccessibleWidget::isValid() const { return QAccessibleObject::isValid(); }

/*!
    \reimp
    Returns the window that shows the widget.
*/
QWindow *QAccessibleWidget::window() const {
    QWidget *w = widget();
    return w ? w->window()->windowHandle() : nullptr;
}

/*!
    \reimp
    The children are the child widgets that are not windows.
*/
int QAccessibleWidget::childCount() const {
    return static_cast<int>(QtPrivate::accessibleChildWidgets(widget()).size());
}

/*!
    \reimp
*/
int QAccessibleWidget::indexOfChild(const QAccessibleInterface *child) const {
    if (!child)
        return -1;
    QWidget *w = qobject_cast<QWidget *>(child->object());
    return w ? static_cast<int>(QtPrivate::accessibleChildWidgets(widget()).indexOf(w)) : -1;
}

/*!
    \reimp
    Gives the QAccessible::Label relation to the labels whose buddy the widget is.
*/
QList<std::pair<QAccessibleInterface *, QAccessible::Relation>>
QAccessibleWidget::relations(QAccessible::Relation match) const {
    QList<std::pair<QAccessibleInterface *, QAccessible::Relation>> list;
    QWidget *w = widget();
    if (!w || !(match & QAccessible::Label))
        return list;
    for (QLabel *label : w->window()->findChildren<QLabel *>(QString()))
        if (label->buddy() == w)
            if (QAccessibleInterface *iface = QAccessible::queryAccessibleInterface(label))
                list.append({iface, QAccessible::Label});
    return list;
}

/*!
    \reimp
    Returns the widget if it has the focus, or the child widget that holds the focus widget.
*/
QAccessibleInterface *QAccessibleWidget::focusChild() const {
    QWidget *w = widget();
    if (!w)
        return nullptr;
    QWidget *focus = QApplication::focusWidget();
    if (!focus)
        return nullptr;
    if (focus == w)
        return QAccessible::queryAccessibleInterface(w);
    for (QWidget *c : QtPrivate::accessibleChildWidgets(w))
        if (c == focus || c->isAncestorOf(focus))
            return QAccessible::queryAccessibleInterface(c);
    return nullptr;
}

/*!
    \reimp
    Returns the geometry of the widget on the screen.
*/
QRect QAccessibleWidget::rect() const {
    QWidget *w = widget();
    if (!w)
        return QRect();
    return QRect(w->mapToGlobal(QPoint(0, 0)), w->size());
}

/*!
    \reimp
    Returns the interface of the parent widget, or that of the application for a window.
*/
QAccessibleInterface *QAccessibleWidget::parent() const {
    QWidget *w = widget();
    if (!w)
        return nullptr;
    if (w->isWindow() || !w->parentWidget())
        return QAccessible::queryAccessibleInterface(QCoreApplication::instance());
    return QAccessible::queryAccessibleInterface(parentObject());
}

/*!
    \reimp
*/
QAccessibleInterface *QAccessibleWidget::child(int index) const {
    const QList<QWidget *> children = QtPrivate::accessibleChildWidgets(widget());
    if (index < 0 || index >= children.size())
        return nullptr;
    return QAccessible::queryAccessibleInterface(children.at(index));
}

/*!
    \reimp
*/
QString QAccessibleWidget::text(QAccessible::Text t) const {
    QWidget *w = widget();
    if (!w)
        return QString();
    switch (t) {
    case QAccessible::Name: {
        if (!m_name.isEmpty())
            return m_name;
        QString name = w->accessibleName();
        if (name.isEmpty() && w->isWindow())
            name = w->windowTitle().remove(QStringLiteral("[*]"));
        if (name.isEmpty())
            name = QtPrivate::accessibleStripAmp(QtPrivate::accessibleBuddyText(w));
        return name;
    }
    case QAccessible::Description: {
        const QString description = w->accessibleDescription();
        return description.isEmpty() ? w->toolTip() : description;
    }
    case QAccessible::Help:
        return w->whatsThis();
    case QAccessible::Accelerator:
        return QtPrivate::accessibleMnemonic(QtPrivate::accessibleBuddyText(w));
    case QAccessible::Identifier: {
        const QString id = w->accessibleIdentifier();
        return id.isEmpty() ? w->objectName() : id;
    }
    default:
        return QString();
    }
}

/*!
    \reimp
*/
QAccessible::Role QAccessibleWidget::role() const { return m_role; }

/*!
    \reimp
*/
QAccessible::State QAccessibleWidget::state() const {
    QAccessible::State s;
    QWidget *w = widget();
    if (!w) {
        s.invalid = true;
        return s;
    }
    s.disabled = !w->isEnabled();
    s.focusable = w->focusPolicy() != Qt::NoFocus;
    s.focused = w->hasFocus();
    s.invisible = !w->isVisible();
    if (w->isWindow()) {
        s.active = w->isActiveWindow();
        s.modal = w->isModal();
        s.movable = true;
        s.sizeable = w->minimumSize() != w->maximumSize();
    }
    return s;
}

/*!
    \reimp
    Returns the colour of the widget's text.
*/
QColor QAccessibleWidget::foregroundColor() const {
    QWidget *w = widget();
    return w ? w->palette().color(QPalette::WindowText) : QColor();
}

/*!
    \reimp
    Returns the colour of the widget's background.
*/
QColor QAccessibleWidget::backgroundColor() const {
    QWidget *w = widget();
    return w ? w->palette().color(w->backgroundRole()) : QColor();
}

/*!
    \reimp
    Gives the action interface.
*/
void *QAccessibleWidget::interface_cast(QAccessible::InterfaceType type) {
    if (type == QAccessible::ActionInterface)
        return static_cast<QAccessibleActionInterface *>(this);
    return nullptr;
}

/*!
    \reimp
    Returns SetFocus for a widget that takes the focus.
*/
QStringList QAccessibleWidget::actionNames() const {
    QWidget *w = widget();
    if (w && w->isEnabled() && w->focusPolicy() != Qt::NoFocus)
        return {QAccessibleActionInterface::setFocusAction()};
    return {};
}

/*!
    \reimp
    Does the action \a actionName: SetFocus gives the widget the focus.
*/
void QAccessibleWidget::doAction(const QString &actionName) {
    QWidget *w = widget();
    if (!w || !w->isEnabled())
        return;
    if (actionName == QAccessibleActionInterface::setFocusAction()) {
        if (w->isWindow())
            w->activateWindow();
        w->setFocus();
    }
}

/*!
    \reimp
    Returns no key bindings.
*/
QStringList QAccessibleWidget::keyBindingsForAction(const QString &actionName) const {
    (void)actionName;
    return {};
}
