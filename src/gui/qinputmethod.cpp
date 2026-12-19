// MIT License - see LICENSE
#include <QtGui/qinputmethod.h>

#include <QtCore/qcoreapplication.h>
#include <QtGui/qevent.h>
#include <QtGui/qguiapplication.h>

#include "qpa/qplatforminputcontext_p.h"
#include "qpa/qplatformintegration_p.h"
#include "qwindow_p.h"

#include <QtCore/qpointer.h>

/*!
    \class QInputMethod
    \inmodule NtGui
    \since 6.0
    \brief The QInputMethod class is the input method of the platform, such as an on-screen keyboard.

    QGuiApplication::inputMethod() returns it. show() and hide() ask for the input panel, and update() tells the
    input method that the text of the object with the focus changed:

    \code
    QGuiApplication::inputMethod()->hide(); // done typing
    \endcode

    The input method is the one that the environment variable \c QT_IM_MODULE names, such as \c qtvirtualkeyboard
    for the virtual keyboard of Nt Virtual Keyboard; without one, only the android platform has an input panel.

    \differences
    The input method is made the first time that it is needed, as the focus first moves, not as the application
    starts. A module of Nt that has one, such as Nt Virtual Keyboard, is found when the application links it; other
    input methods are plugins with the IID of QPlatformInputContextPlugin. Without an input method show() and hide()
    only set isVisible() and emit visibleChanged(), the keyboard rectangle is empty and the locale is that of QLocale().
    keyboardRectangle() is in the coordinates of the screen: Nt has no transform of the input item.
    \enddifferences
*/

/*!
    \enum QInputMethod::Action

    What invokeAction() does.

    \value Click A click on the text being composed.
    \value ContextMenu A context menu on it.
*/

QInputMethod::QInputMethod(QObject *parent) : QObject(parent) {}

/*!
    \since 5.0

    Returns where the cursor of the object with the focus is drawn, in its own coordinates (Qt::ImCursorRectangle).
*/
QRectF QInputMethod::cursorRectangle() const { return queryFocusObject(Qt::ImCursorRectangle, QVariant()).toRectF(); }

/*!
    Returns the rectangle of the input panel on the screen; empty if there is none or it is hidden.
*/
QRectF QInputMethod::keyboardRectangle() const {
    const QPlatformInputContext *context = QtPrivate::GuiAccess::inputContext();
    return context ? context->keyboardRect() : QRectF();
}

/*!
    \fn QRectF QInputMethod::inputItemRectangle() const

    Returns the rectangle of the item that takes the input.
*/

/*!
    \fn void QInputMethod::setInputItemRectangle(const QRectF &rect)

    Sets the rectangle of the item that takes the input to \a rect.
*/

/*!
    Returns \c true if the input panel shows: as the input method says, or else as show() asked.
*/
bool QInputMethod::isVisible() const {
    const QPlatformInputContext *context = QtPrivate::GuiAccess::inputContext();
    return context ? context->isInputPanelVisible() : m_visible;
}

/*!
    Asks for the input panel if \a visible is \c true, or for it to go away. visibleChanged() is emitted when the
    panel shows or goes away.
*/
void QInputMethod::setVisible(bool visible) {
    const bool changed = visible != m_visible;
    // A request to show goes to the platform every time: the user can have put the panel away, as with the Back key
    // of Android, without Nt hearing of it.
    if (!changed && !visible)
        return;
    m_visible = visible;
    if (QPlatformIntegration *integration = QtPrivate::GuiAccess::integration())
        integration->setInputPanelVisible(visible);
    // An input method tells for itself when its panel shows.
    if (changed && !QtPrivate::GuiAccess::inputContext())
        emit visibleChanged();
}

/*!
    Returns \c true while the input panel moves in or out.
*/
bool QInputMethod::isAnimating() const {
    const QPlatformInputContext *context = QtPrivate::GuiAccess::inputContext();
    return context && context->isAnimating();
}

/*!
    Returns the language that the input method types in; QLocale() without an input method.
*/
QLocale QInputMethod::locale() const {
    const QPlatformInputContext *context = QtPrivate::GuiAccess::inputContext();
    return context ? context->locale() : QLocale();
}

/*!
    Returns the direction of the text that the input method types, such as Qt::RightToLeft for Arabic.
*/
Qt::LayoutDirection QInputMethod::inputDirection() const {
    const QPlatformInputContext *context = QtPrivate::GuiAccess::inputContext();
    return context ? context->inputDirection() : QLocale().textDirection();
}

/*!
    \since 5.3

    Sends a QInputMethodQueryEvent for \a query to QGuiApplication::focusObject() and returns the answer; an invalid
    QVariant if no object has the focus. \a argument is for the queries that take one, which Nt does not answer.
*/
QVariant QInputMethod::queryFocusObject(Qt::InputMethodQuery query, const QVariant &argument) {
    (void)argument;
    QObject *focus = QGuiApplication::focusObject();
    if (!focus)
        return QVariant();
    QInputMethodQueryEvent event(query);
    QCoreApplication::sendEvent(focus, &event);
    return event.value(query);
}

/*!
    \fn void QInputMethod::show()

    Asks for the input panel.
*/

/*!
    \fn void QInputMethod::hide()

    Asks for the input panel to go away.
*/

/*!
    Tells the input method that \a queries of the object with the focus changed, such as the cursor position after
    the user moved it. Emits cursorRectangleChanged() if \a queries has Qt::ImCursorRectangle.
*/
void QInputMethod::update(Qt::InputMethodQueries queries) {
    if (QPlatformInputContext *context = QtPrivate::GuiAccess::inputContext())
        context->update(queries);
    if (queries & Qt::ImCursorRectangle)
        emit cursorRectangleChanged();
}

/*!
    Drops the text being composed, as when the user moves the cursor with the mouse.
*/
void QInputMethod::reset() {
    if (QPlatformInputContext *context = QtPrivate::GuiAccess::inputContext())
        context->reset();
}

/*!
    Commits the text being composed, as when the focus leaves the field.
*/
void QInputMethod::commit() {
    if (QPlatformInputContext *context = QtPrivate::GuiAccess::inputContext())
        context->commit();
}

/*!
    Passes the action \a a at \a cursorPosition in the text being composed to the input method.
*/
void QInputMethod::invokeAction(QInputMethod::Action a, int cursorPosition) {
    if (QPlatformInputContext *context = QtPrivate::GuiAccess::inputContext())
        context->invokeAction(a, cursorPosition);
}

/*!
    \since 6.0

    Returns the input method of the platform, which the application owns.
*/
QInputMethod *QGuiApplication::inputMethod() {
    static QPointer<QInputMethod> method; // a child of the application, made again for a new one
    if (!method)
        method = new QInputMethod(qGuiApp);
    return method.data();
}

#include "moc_qinputmethod.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
