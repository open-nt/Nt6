// MIT License - see LICENSE
//
// Page about accessibility for the NDoc documentation. This file holds only a documentation comment and is not part
// of the library.

/*!
    \page nt-accessibility.html
    \title Accessibility
    \ingroup guides
    \brief How Nt applications reach screen readers and other assistive technologies.

    Nt implements the accessibility API of Qt 6: every widget and Quick item that matters to a user has a
    QAccessibleInterface, which tells assistive technologies its role (button, check box, editable text), its name and
    description, its states (focused, checked, disabled), where it is on the screen, and further interfaces for text,
    values, actions, selections and tables. When something changes, the widget or item sends a QAccessibleEvent.

    \section1 Linux

    On Linux, the tree and the events reach assistive technologies such as Orca over AT-SPI2, the D-Bus protocol of
    the desktop. Nt GUI looks for the accessibility bus when the application starts, through \c org.a11y.Bus on the
    session bus, and registers its root with the registry once the desktop says that an assistive technology runs
    (\c org.a11y.Status). Nothing is sent before that, so applications that nobody listens to pay nothing.

    \table
    \header \li Environment variable \li Effect
    \row \li \c QT_LINUX_ACCESSIBILITY_ALWAYS_ON=1 \li Register with the accessibility bus even if the desktop does not
         say that an assistive technology runs.
    \row \li \c NO_AT_BRIDGE=1 \li Never register with the accessibility bus.
    \row \li \c AT_SPI_BUS_ADDRESS \li The address of the accessibility bus, in place of asking \c org.a11y.Bus.
    \endtable

    The application reports \c Qt as its toolkit, so that screen readers apply what they know about Qt applications.
    Windows, macOS, Android, the web and Zephyr have no bridge yet: the API works there, but no assistive technology
    hears it.

    \section1 Widgets

    The standard widgets need nothing more than a name where their text does not give one. A label names the field it
    is the buddy of:

    \code
    auto *label = new QLabel(tr("&Name:"));
    label->setBuddy(nameEdit);              // the line edit is read as "Name:"
    playButton->setAccessibleName(tr("Play")); // an icon-only button
    \endcode

    A custom widget gets a QAccessibleWidget with the role QAccessible::Client. Give it a better interface with a
    factory:

    \code
    QAccessibleInterface *factory(const QString &key, QObject *object) {
        if (key == QLatin1String("Gauge"))
            return new GaugeInterface(static_cast<Gauge *>(object));
        return nullptr;
    }
    QAccessible::installFactory(factory);
    \endcode

    \section1 Qt Quick

    Text, text fields and Qt Quick Controls are accessible as they are. Other items say what they are with the
    \c Accessible attached properties, and handle the actions that a screen reader triggers:

    \code
    Rectangle {
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Play")
        Accessible.onPressAction: player.play()
    }
    \endcode

    Items without a role are left out of the tree and their accessible children take their place; \c Accessible.ignored
    leaves out an item that has one. \c{Accessible.announce(message)} has a message read out.

    \section1 Testing

    QAccessible::installUpdateHandler() gives the events to a function of the test in place of the platform's bridge,
    and QAccessible::setActive() turns accessibility on without an assistive technology.

    \sa QAccessible, QAccessibleInterface, QAccessibleWidget
*/
