// MIT License - see LICENSE
#include "qaccessible_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtGui/qaccessibleobject.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qwindow.h>

/*!
    \class QAccessibleObject
    \brief The QAccessibleObject class is a base class for the interfaces of QObjects.

    \since 4.0

    It keeps a guarded pointer to the object, so that isValid() turns \c false when the object is destroyed, and
    implements childAt() by asking each child for its rect().

    \differences
    None.
    \enddifferences

    \sa QAccessibleWidget
*/

/*!
    Constructs the interface of \a object.
*/
QAccessibleObject::QAccessibleObject(QObject *object) : m_object(object) {}

/*!
    Destroys the interface. The cache does this when the object is destroyed.
*/
QAccessibleObject::~QAccessibleObject() = default;

/*!
    \reimp
    Returns \c true while the object exists.
*/
bool QAccessibleObject::isValid() const { return !m_object.isNull(); }

/*!
    \reimp
*/
QObject *QAccessibleObject::object() const { return m_object.data(); }

/*!
    \reimp
    Returns an empty rectangle; subclasses that know where their object is reimplement it.
*/
QRect QAccessibleObject::rect() const { return QRect(); }

/*!
    \reimp
    Does nothing: the texts of a plain QObject cannot be set.
*/
void QAccessibleObject::setText(QAccessible::Text t, const QString &text) {
    (void)t;
    (void)text;
}

/*!
    \reimp
    Returns the first valid child whose rect() holds the point (\a x, \a y).
*/
QAccessibleInterface *QAccessibleObject::childAt(int x, int y) const {
    for (int i = 0; i < childCount(); ++i) {
        QAccessibleInterface *c = child(i);
        if (c && c->isValid() && c->rect().contains(x, y))
            return c;
    }
    return nullptr;
}

/*!
    \class QAccessibleApplication
    \brief The QAccessibleApplication class is the interface of the application, the root of the tree.

    \since 4.0

    Its children are the visible top-level windows: the top-level widgets of a widget application and the Quick
    windows of a Quick application.

    \differences
    None.
    \enddifferences
*/

/*!
    Constructs the interface of the application object.
*/
QAccessibleApplication::QAccessibleApplication() : QAccessibleObject(QCoreApplication::instance()) {}

/*!
    \reimp
    Returns \c nullptr: the application has no window.
*/
QWindow *QAccessibleApplication::window() const { return nullptr; }

/*!
    \reimp
*/
int QAccessibleApplication::childCount() const {
    return static_cast<int>(QtPrivate::accessibleTopLevelObjects().size());
}

/*!
    \reimp
*/
int QAccessibleApplication::indexOfChild(const QAccessibleInterface *child) const {
    if (!child)
        return -1;
    return static_cast<int>(QtPrivate::accessibleTopLevelObjects().indexOf(child->object()));
}

/*!
    \reimp
    Returns the interface of the window that has the focus.
*/
QAccessibleInterface *QAccessibleApplication::focusChild() const {
    return QAccessible::queryAccessibleInterface(QtPrivate::accessibleRootOfWindow(QGuiApplication::focusWindow()));
}

/*!
    \reimp
    Returns \c nullptr: the application is the root.
*/
QAccessibleInterface *QAccessibleApplication::parent() const { return nullptr; }

/*!
    \reimp
*/
QAccessibleInterface *QAccessibleApplication::child(int index) const {
    const QList<QObject *> list = QtPrivate::accessibleTopLevelObjects();
    if (index < 0 || index >= list.size())
        return nullptr;
    return QAccessible::queryAccessibleInterface(list.at(index));
}

/*!
    \reimp
    The name is the application's name and the description its file path.
*/
QString QAccessibleApplication::text(QAccessible::Text t) const {
    switch (t) {
    case QAccessible::Name: {
        const QString display = QGuiApplication::applicationDisplayName();
        return display.isEmpty() ? QCoreApplication::applicationName() : display;
    }
    case QAccessible::Description:
        return QCoreApplication::applicationFilePath();
    default:
        return QString();
    }
}

/*!
    \reimp
*/
QAccessible::Role QAccessibleApplication::role() const { return QAccessible::Application; }

/*!
    \reimp
*/
QAccessible::State QAccessibleApplication::state() const { return QAccessible::State(); }
