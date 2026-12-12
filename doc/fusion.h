// MIT License - see LICENSE
//
// Overview page about the Fusion style of Nt Widgets for the NDoc documentation. This file holds only a
// documentation comment and is not part of the library.

/*!
    \page nt-fusion.html
    \title Fusion
    \ingroup styles
    \brief How the Fusion style draws the widgets of Nt Widgets, widget by widget.

    Fusion is the style that Qt Widgets has on Linux, and Nt follows it: the same flat, lightly shaded controls with
    squared corners, the same sizes and margins, and light and dark palettes. A Qt application built against Nt and
    drawn with Fusion looks like the same application built against Qt on the same desktop. Fusion is the default
    style on every desktop but GNOME, where the default is \l{NtAdwaita}.

    This page goes through the widgets one by one, each with a picture in the light and in the dark scheme. It uses
    only the API that Nt shares with Qt, so the same code builds against Qt 6. The \l{NtAdwaita} page does the same
    for the style of GNOME, \l{Fluent (windows11)} for the one of Windows 11 and \l{Material 3 Expressive} for the one of
    Android.

    \section1 Using the Style

    Fusion is the default style, so a program needs no code for it, except on GNOME, where a user or a program asks
    for it by name. The name is \c Fusion, and QStyleFactory::keys() lists it with the other styles:

    \code
    QApplication app(argc, argv);
    QApplication::setStyle(QStringLiteral("Fusion"));
    \endcode

    A user chooses it without a change to the program, with the \c{-style} option or the \c QT_STYLE_OVERRIDE
    environment variable:

    \badcode
    myprogram -style Fusion
    QT_STYLE_OVERRIDE=Fusion myprogram
    \endcode

    The option wins over the variable, and either replaces the default style and one that the program set before it
    made the application. A call of QApplication::setStyle() after the application was made wins over both. A
    QProxyStyle without a base takes the default style as its base, so a program that changes a few details of the
    look keeps Fusion as the rest of it.

    The class of the style is private; the name is all that a program needs.

    \section1 Colors, Font and Settings

    The palette is Fusion's own and follows the color scheme of the desktop, which Nt reads from the desktop portal:
    light surfaces with dark text, or neutral dark grays with white text. QStyleHints::setColorScheme() overrides the
    scheme for a program, and QApplication::setPalette() replaces the palette. The color that the user chose as the
    accent of the desktop is the highlight color of selections, of the focus and of the checked controls. The font of
    the interface is the desktop's.

    \image fusion/window-light.png An application window in the light scheme
    \image fusion/window-dark.png The same window in the dark scheme

    Fusion has no dynamic properties: the properties that the \l{NtAdwaita}, \l{Fluent (windows11)} and \l{Material 3 Expressive} styles read
    are ignored, so a check box with \c materialSwitch is an ordinary check box.

    \section1 Buttons

    A QPushButton has a thin outline, a slight shading from top to bottom and a lighter one under the pointer. The
    default button of a dialog has the outline of the accent color, a flat button has no frame until the pointer
    comes, and a checked one is darker. A QToolButton looks the same, with an arrow for its menu.

    \image fusion/buttons-light.png Default, ordinary, flat, disabled and menu buttons, tool buttons and a dialog's buttons
    \image fusion/buttons-dark.png The same buttons in the dark scheme

    \section1 Check Boxes and Radio Buttons

    A check box is a small square with a check mark and a radio button a circle with a dot, both on the color of the
    base of the palette, in the outline color.

    \image fusion/toggles-light.png Check boxes and radio buttons, checked, unchecked, partly checked and disabled
    \image fusion/toggles-dark.png The same in the dark scheme

    \section1 Text Fields, Combo Boxes and Spin Boxes

    A QLineEdit is a box on the base color with a one pixel outline, in the accent color while it has the focus. A
    QComboBox is shaded as a button, with an arrow. A QSpinBox has a pair of small arrow buttons at its right end.

    \image fusion/fields-light.png Text fields, combo boxes, a spin box and a date field
    \image fusion/fields-dark.png The same in the dark scheme

    \section1 Sliders, Progress Bars and Scroll Bars

    A QSlider is a groove with a shaded handle, filled with the accent from its start to the handle. A QProgressBar
    is a box filled with the accent, with its percentage in the middle. A QScrollBar has an arrow button at each end
    and a shaded handle between them.

    \image fusion/ranges-light.png Sliders, progress bars, a scroll bar, a dial and a vertical progress bar
    \image fusion/ranges-dark.png The same in the dark scheme

    \section1 Tabs

    A QTabWidget has its tabs above a page that is a little lighter than the window; the selected tab is open at the
    bottom, where it runs into the page.

    \image fusion/tabs-light.png A tab widget with closable tabs
    \image fusion/tabs-dark.png The same in the dark scheme

    \section1 Group Boxes and Frames

    A QGroupBox has a thin frame with its title on the top edge, and a QFrame draws its shape and shadow with the
    colors of the palette.

    \image fusion/containers-light.png A group box, a checkable group box and a frame
    \image fusion/containers-dark.png The same in the dark scheme

    \section1 Lists, Trees and Tables

    The items of a view are on the base color. A selection is a solid fill with the accent and white text, every
    other row can be a little darker, and a header is shaded as a button. The arrow in front of a tree item is a small
    triangle.

    \image fusion/lists-light.png Two lists, one with a selected row
    \image fusion/lists-dark.png The same in the dark scheme
    \image fusion/tables-light.png A tree and a table with their headers
    \image fusion/tables-dark.png The same in the dark scheme

    \section1 Menus and Tool Tips

    A QMenu is a framed panel with a fill for the entry that the pointer or the keys are on, and a QToolTip is a
    small box in the tool tip colors of the palette, a pale yellow in the light scheme.

    \image fusion/menus-light.png A menu bar and an open menu
    \image fusion/menus-dark.png The same in the dark scheme
    \image fusion/tooltips-light.png A tool tip under a button
    \image fusion/tooltips-dark.png The same in the dark scheme

    \section1 Dialogs

    \image fusion/message-box-light.png A message box with Save, Discard and Cancel
    \image fusion/message-box-dark.png The same in the dark scheme
    \image fusion/input-dialog-light.png An input dialog
    \image fusion/progress-dialog-light.png A progress dialog
    \image fusion/wizard-light.png A page of a wizard
    \image fusion/wizard-dark.png The same in the dark scheme

    \section1 Comparing with Qt

    Run a program against Nt and against Qt with the same font and \c{QT_STYLE_OVERRIDE=Fusion} to compare. The sizes of
    buttons and check boxes, the margins and spacing, and how a layout shares out space follow Qt's Fusion style, so the
    widgets of the two sit at the same coordinates. What remains different is small: Qt snaps text to whole pixel
    sizes, which makes it a little narrower (about 2 percent), the buttons are shaded differently and the check box
    does not have the same check mark. \l{Using Nt Widgets} has more on comparing. A difference in how Fusion looks
    that this does not explain is a bug.

    \section1 The Pictures

    The pictures on this page come from the real widgets. The \c render_styles program of the examples repository
    (\c widgets/render_styles.cpp) builds each of them in the light and the dark scheme on the offscreen platform, and
    paints it with QWidget::grab(). Run it again after changing how the style draws, and commit the result:

    \badcode
    render_styles doc/images Fusion
    \endcode

    \sa NtAdwaita, {Fluent (windows11)}, {Material 3 Expressive}, {Using Nt Widgets}, QStyleFactory, QApplication::setStyle()
*/
