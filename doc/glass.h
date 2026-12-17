// MIT License - see LICENSE
//
// Overview page about the Liquid Glass styles of Nt Widgets, iOS and macOS, for the NDoc documentation. This file holds
// only a documentation comment and is not part of the library.

/*!
    \page nt-glass.html
    \title Liquid Glass styles
    \ingroup styles
    \brief How the iOS and macOS styles draw the widgets of Nt Widgets in glass, in the manner of iOS 26 and macOS 26.

    Nt has two styles in the manner of Apple's current design, which Apple calls Liquid Glass: \c iOS, for the iPhone
    and the iPad, and \c macOS, for the Mac. Controls that float over the content are made of glass that blurs, bends
    and tints what lies under them; text and marks on the glass turn dark or light with what shows through. Both are
    drawn by Nt itself, with no help from the system, so they look the same on every platform Nt runs on, Linux
    included, and the pictures on this page were made on Linux.

    The keys are the names that Qt has: \c macOS is the key of Qt's style for the Mac, and \c iOS is the name of Qt
    Quick Controls' style for iOS (Qt Widgets draws in Fusion there). Qt's styles are drawn by the system and exist only
    on that system; Nt's are a different implementation, drawn from Apple's Human Interface Guidelines and Nt's own
    measurements. They are not Apple's, and use none of Apple's code, artwork or fonts. \c Glass is a second name for
    \c iOS.

    \section1 Using the Styles

    \badcode
    myprogram -style iOS
    QT_STYLE_OVERRIDE=macOS myprogram
    \endcode

    \code
    QApplication app(argc, argv);
    QApplication::setStyle(QStringLiteral("macOS"));
    \endcode

    They are the default styles on the platforms \c cocoa and \c ios. Nt has the \c cocoa platform on macOS
    (\l{Nt on macOS}), so a program there is drawn in \c macOS without asking; it has no \c ios platform yet, so
    elsewhere a program asks for a style by name.

    The styles follow the color scheme (QStyleHints::colorScheme()) and the accent color of the desktop, which takes
    the place of the system blue. They set the application's font to the system font at the size of body text, 17
    pixels on iOS and 13 on macOS: SF Pro where it is installed, else Inter where that is, else the font the
    application had. Nt ships neither. The font the application had comes back when another style is set.

    \section1 The Glass

    The glass is drawn on the CPU from the pixels already painted under the control: they are blurred, bent at the
    rim as a lens bends them (the red and blue a little apart), made more saturated, tinted and lit at the edge that
    faces the light, with a soft shadow under the shape. Menus and tool tips are a frosted glass that is blurred more.
    While a finger or the mouse holds the thumb of a switch or a slider, the thumb becomes a clear lens that grows
    over the track, and springs back when let go.

    Where there is nothing to read under the control (a painter that is turned, or a device that is not an image),
    the glass is an opaque frosted fill of its tint. That is the material falling back, not a second look: there is
    no flat variant of the styles.

    \section1 The Widgets

    Each picture shows the light and the dark scheme, over a backdrop of strong colors so that the glass shows.

    \section2 Buttons

    Push buttons and tool buttons are capsules of glass. The default button, a button with the dynamic property
    \c materialButton set to \c filled, and a checked tool button are prominent: glass tinted with the accent, with
    white text. \c materialButton \c text makes a plain button, text in the accent with no glass; \c ntDestructive,
    or the destructive role in a QDialogButtonBox, makes the text red.

    \image glass/ios-buttons-light.png iOS buttons in the light scheme
    \image glass/ios-buttons-dark.png iOS buttons in the dark scheme
    \image glass/macos-buttons-light.png macOS buttons in the light scheme
    \image glass/macos-buttons-dark.png macOS buttons in the dark scheme

    \section2 Check Boxes, Switches and Radio Buttons

    On iOS a QCheckBox is a switch, green when it is on, as UIKit has no check box; a tristate one stays a box, a
    circle with a check. On macOS a check box is a rounded square that the accent fills, and a QCheckBox with the
    dynamic property \c materialSwitch is a switch in the accent.

    \image glass/ios-toggles-light.png iOS switches and radio buttons
    \image glass/ios-toggles-dark.png iOS switches and radio buttons, dark
    \image glass/macos-toggles-light.png macOS check boxes, radio buttons and a switch
    \image glass/macos-toggles-dark.png macOS check boxes, radio buttons and a switch, dark

    \section2 Fields, Combo Boxes and Spin Boxes

    Text fields are rounded and opaque, as text needs. A line edit with the dynamic property \c materialTextField set
    to \c search is a search field: a capsule of glass with a magnifier. A combo box is a capsule of glass with two
    chevrons. A spin box is a field with a stepper of glass: up and down beside it on macOS, \c{−} and \c{+} after it
    on iOS.

    \image glass/ios-fields-light.png iOS fields
    \image glass/ios-fields-dark.png iOS fields, dark
    \image glass/macos-fields-light.png macOS fields
    \image glass/macos-fields-dark.png macOS fields, dark

    \section2 Sliders and Progress Bars

    \image glass/ios-ranges-light.png iOS sliders and a progress bar
    \image glass/macos-ranges-dark.png macOS sliders and a progress bar, dark

    \section2 Tabs

    A QTabBar is a segmented control: a capsule track with the selected segment in glass on it. The pane of a
    QTabWidget is a card.

    \image glass/ios-tabs-light.png iOS tabs
    \image glass/macos-tabs-dark.png macOS tabs, dark

    \section2 Menus

    \image glass/macos-menu-light.png A macOS menu: the current item in the accent
    \image glass/ios-menu-dark.png An iOS menu, dark

    \section2 Forms

    A QGroupBox is an inset grouped section on iOS, with its title above it in capitals, and a box of a light fill on
    macOS. Both styles ask for the macOS order of the buttons of a QDialogButtonBox, with the button that confirms
    last.

    \image glass/ios-form-light.png An iOS form
    \image glass/macos-form-dark.png A macOS form, dark

    \section2 Toolbars and the Tab Bar

    The buttons of a QToolBar that sit side by side share one capsule of glass, and a separator splits them into two;
    a button is a light fill under the pointer and in the accent when it is on. A button's icon of one color is drawn
    in the color that the glass asks for, as SF Symbols are, so that it stays legible over any content. On iOS, a
    QTabBar with the RoundedSouth shape is the tab bar of an app: one capsule of glass along the bottom, each tab its
    icon over a small label, and the selected tab in the accent.

    \image glass/ios-tabbar-light.png The tab bar of an iOS app
    \image glass/macos-bars-light.png A macOS toolbar: two groups of glass and a search field

    \section2 Item Views

    A row of a QTreeView is selected as one rounded shape across the row on macOS. The sections of a QHeaderView are
    plain, with a small chevron for the column that the view is sorted by.

    \image glass/macos-views-light.png A macOS tree and table
    \image glass/ios-views-dark.png An iOS tree and table, dark

    \section2 Other Widgets

    A QDial is a ring with the value in the accent and a thumb of glass. A QCalendarWidget circles the selected day
    and gives today's number in the accent. A QMdiSubWindow is a window of macOS 26: rounded, with the traffic
    lights at the start of its title bar, gray while it is not the active window, and its title in the middle. The
    buttons of a QDockWidget are symbols, and a QSizeGrip draws nothing, as windows on macOS and iOS are resized from
    their edges.

    \image glass/macos-more-light.png A dial, date and key sequence fields, a command link, document tabs and a tool box
    \image glass/ios-calendar-light.png An iOS calendar
    \image glass/macos-windows-light.png macOS windows in a QMdiArea, and a dock
    \image glass/ios-windows-dark.png The same on iOS, dark

    \section1 Sizes

    The sizes are those of Apple's guidelines where the guidelines give them, and Nt's measurements where they do not.
    On iOS every control is at least 44 pixels high, the smallest target the guidelines allow for a finger; on macOS
    a push button is 24 pixels high and at least 70 wide, and a check box is 14 pixels.

    \section1 What Is Missing

    \list
    \li The glass is drawn on the CPU; there is no GPU path yet. Under a widget that updates often, such as a video,
        each frame of the glass costs a blur.
    \li Sheets and the sidebar of a window are not made of glass yet; scroll bars are overlay scrollers, without
        glass. Each section of a tool bar's glass is drawn on its own, so two groups never merge.
    \li A QTableView selects cell by cell, as Nt's table does in every style, and not a whole row.
    \li Glass shapes do not merge into one another when they come close, as Apple's do.
    \li The settings for less transparency and more contrast are not followed yet.
    \li The colors of the glass, its blur and its tint, and many sizes are Nt's estimates, to be checked against a
        device.
    \endlist

    \sa {Fusion}, {NtAdwaita}, {Fluent (windows11)}, {Material 3 Expressive}, QStyleFactory
*/
