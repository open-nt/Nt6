// MIT License - see LICENSE
#pragma once

// The parts of accessibility that the modules and the platform bridges share, and that are not API.

#include <QtCore/qlist.h>
#include <QtGui/qaccessible.h>

class QWindow;

namespace QtPrivate {

// Factories of the modules (Nt Widgets, Nt Quick), asked after the factories installed with
// QAccessible::installFactory(), for each class of an object from the most derived one up.
void registerBuiltinAccessibleFactory(QAccessible::InterfaceFactory factory);

// Gives the object whose interface stands for a window in the tree: the widget of a widget window, a Quick window
// itself. Each module registers one; the first that returns an object wins.
using AccessibleWindowRoot = QObject *(*)(QWindow *window);
void registerAccessibleWindowRoot(AccessibleWindowRoot hook);
QObject *accessibleRootOfWindow(QWindow *window);

// The visible top-level windows' root objects, which are the children of the application's interface.
QList<QObject *> accessibleTopLevelObjects();

// The interface that the cache already holds for an object, without making one. For objects that are being destroyed.
QAccessibleInterface *existingAccessibleInterface(QObject *object);

// What a platform bridge (AT-SPI on Linux) gets from QAccessible.
class QPlatformAccessibility {
public:
    virtual ~QPlatformAccessibility();
    virtual void notifyAccessibilityUpdate(QAccessibleEvent *event) = 0;
    virtual void setRootObject(QObject *object) { (void)object; }
};

// Starts the platform bridge, if the platform has one; QGuiApplication calls it once it is set up.
void initializePlatformAccessibility();
QPlatformAccessibility *platformAccessibility();

#ifdef NT_HAVE_ATSPI
// The AT-SPI bridge (qaccessiblebridge_atspi.cpp); nullptr when no assistive technology may be listening.
QPlatformAccessibility *createAtSpiBridge();
#endif

// Sends a QAccessibleEvent of type for object, if accessibility is active; for the modules' notifications.
void notifyAccessible(QObject *object, QAccessible::Event type);

} // namespace QtPrivate
