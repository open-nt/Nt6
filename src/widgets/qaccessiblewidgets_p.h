// MIT License - see LICENSE
#pragma once

// The interfaces of Nt Widgets' standard widgets for assistive technologies, and the helpers they share.

#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtGui/qaccessible.h>

class QObject;
class QWidget;

namespace QtPrivate {

// Registers the factory of the standard widgets and the root of widget windows with QAccessible; QApplication
// calls it.
void registerWidgetAccessibility();

// The child widgets of `widget` in the tree: those that are not windows, in the order of children().
QList<QWidget *> accessibleChildWidgets(const QWidget *widget);

// The text of the label whose buddy `widget` is, if any.
QString accessibleBuddyText(const QWidget *widget);
// `text` without the '&' of mnemonics, and "&&" as "&".
QString accessibleStripAmp(const QString &text);
// The shortcut of the mnemonic in `text`, such as "Alt+F", or an empty string.
QString accessibleMnemonic(const QString &text);

// Tells assistive technologies that `widget` got the focus, or the item of it that has the focus (the current item
// of a view, the active action of a menu).
void notifyAccessibleFocus(QWidget *widget);

// Tells how the text of `object` changed from `oldText` to `newText`, as one insert, remove or update event.
void notifyAccessibleTextChange(QObject *object, const QString &oldText, const QString &newText);

} // namespace QtPrivate
