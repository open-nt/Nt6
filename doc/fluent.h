// MIT License - see LICENSE
//
// Overview page about the Fluent style of Nt Widgets for the NDoc documentation. This file holds only a
// documentation comment and is not part of the library.

/*!
    \page nt-fluent.html
    \title Fluent (windows11)
    \brief How the Fluent style draws the widgets of Nt Widgets, widget by widget: the look of Windows 11.

    Fluent is Nt's style for Windows 11. It is the default on the \c windows platform, and it has the key
    \c windows11, which is the one Qt 6.7 and later has for its own style of Windows 11, so a program that asks for
    that name gets this one from Nt. \c Fluent is a second name for it. Its colors, shapes and sizes follow the Fluent
    Design System: rounded controls of 32 pixels with a faint edge that is darker at the bottom, an accent for what
    is primary or on, light and dark themes, and an underline of the accent for the text field that has the focus.

    The style is at its first stage; the last section says what is missing. This page goes through the widgets one by
    one, each with a picture in the light and in the dark scheme. It uses only the API that Nt shares with Qt, except
    for three dynamic properties, so the same code builds against Qt 6. The \l{Fusion} page does the same for the style
    of Linux, \l{NtAdwaita} for the one of GNOME and \l{Material 3 Expressive} for the one of Android.

    \section1 Using the Style

    On Windows a program needs no code for it. Anywhere else, and to ask for it by name:

    \code
    QApplication app(argc, argv);
    QApplication::setStyle(QStringLiteral("windows11"));
    \endcode

    A user chooses it without a change to the program, with the \c{-style} option or the \c QT_STYLE_OVERRIDE
    environment variable:

    \badcode
    myprogram -style windows11
    QT_STYLE_OVERRIDE=windows11 myprogram
    \endcode

    The class of the style is private; the name is all that a program needs.

    \section1 Colors, Font and Settings

    The light and dark themes follow the color scheme of Windows, which Nt reads from the registry and tracks as it
    changes; QStyleHints::setColorScheme() overrides it for a program. The accent is the color that the user chose in
    Settings. It is not used as it is: the style takes the darker shade that WinUI uses for fills in the light theme
    and a lighter one in the dark theme, and moves it as far as text on it has a contrast of 4.5 to 1, so that every
    accent, a yellow or a white included, gives a button that can be read. With no accent chosen it is the blue of a
    new installation. A program that sets its own highlight color in the palette gets that as the accent.

    The font is the interface font that the platform reports, Segoe UI at 9 points on Windows. The colors have the
    names that WinUI gives them (\c ControlFillColorDefault, \c TextFillColorSecondary and so on) in the source, and
    only their numbers come from Microsoft's documentation.

    \image windows11/window-light.png An application window in the light theme
    \image windows11/window-dark.png The same window in the dark theme

    \section1 High Contrast Themes

    While Windows has a high contrast theme on (Settings, Accessibility, Contrast themes), the style uses the colors of
    the theme, which the platform reads as the eight system colors (\c COLOR_WINDOW, \c COLOR_WINDOWTEXT,
    \c COLOR_GRAYTEXT, \c COLOR_HOTLIGHT, \c COLOR_HIGHLIGHT, \c COLOR_HIGHLIGHTTEXT, \c COLOR_BTNFACE and
    \c COLOR_BTNTEXT), and nothing else. Nothing is translucent, the edge of a control is 2 pixels wide in the
    text color of the control, what is disabled is drawn in the gray of the theme, the highlight is the fill of what is
    primary, on or selected and the hot light of what the pointer is over, with the highlighted text on them, and the
    mark of keyboard focus is the hot light. A theme that the user changes takes effect while the program runs. There
    is no color for an error in these themes, so a field in error looks as any other.

    The tests check every pair of a color and what it is drawn on for four themes (the classic black and white ones and two
    made up) at 7 to 1, and 3 to 1 for what is disabled. The pictures on this page are not in high contrast, as
    \c render_styles cannot ask for a theme.

    \section1 Type

    The ramp of WinUI is there for labels: caption, body, body strong, subtitle, title, title large and display, of 12,
    14, 14, 20, 28, 40 and 68 pixels, semibold from body strong up. A QLabel asks for a role with the property
    \c fluentText, set before it is shown (names in any case):

    \code
    auto *heading = new QLabel(QStringLiteral("Network"));
    heading->setProperty("fluentText", "title");
    \endcode

    The sizes are not absolute: they keep WinUI's proportions to the body text of the application, which is the font of
    the desktop (Segoe UI at 9 points is 12 pixels, so a title is 24), and the user's "Text size" setting of Windows (100
    to 225 percent) multiplies them. A label without the property, and the rest of the interface, keep the font of the
    desktop. A label that has the property in another style is an ordinary one.

    \image windows11/type-light.png The type ramp in the light theme
    \image windows11/type-dark.png The same in the dark theme

    \section1 Motion

    The fills of buttons fade to those of the pointer and of a press, the check mark of a check box is drawn as a
    stroke, the dot of a radio button grows, the knob of a switch glides and grows under the pointer, the dot in the
    thumb of a slider grows, a scroll bar widens, and a progress bar fills smoothly to a new value or, with none, shows
    two pieces that chase each other. A menu or a tool tip fades in, and the line under the selected tab of the top
    navigation slides to the next tab. Each takes the time that WinUI gives it, 83, 167 or 333 milliseconds. The movement
    is a critically damped spring and not a timed curve, so it does not pass its mark, and when something is turned
    round on the way (the pointer leaves a button that was still lighting up) it goes on from the speed that it had.

    With "Animation effects" off in Windows (Settings, Accessibility, Visual effects) nothing is animated: everything is
    at its end state at once. When a program asks for less motion, what slides, grows or draws itself is there at once and
    only the fades of fills and of menus remain.

    \section1 Dynamic Properties

    Three properties that the Material 3 and NtAdwaita styles read are read by this one too, so that one program can
    have the look of each platform:

    \list
    \li A QCheckBox with \c materialSwitch set to \c true is a toggle switch.
    \li A QPushButton with \c materialButton \c "filled", and the default button of a dialog, is an accent button;
        \c "text" makes it a subtle button without a frame. \c ntDestructive, or the destructive role in a
        QDialogButtonBox, makes its text the critical color.
    \li A QLineEdit with \c materialError set to \c true has a critical line under it instead of the accent.
    \endlist

    The fourth, \c fluentText of a QLabel, is the type ramp above, and is only read by this style.

    A QListWidget or QListView with \c materialList set to \c navigationDrawer is a navigation pane, in the manner of
    WinUI's NavigationView: rows of 40 pixels on the color of the window, with the selection pill. The properties of
    cards and search fields are ignored, so those widgets are ordinary ones.

    \section1 Buttons

    A QPushButton is a rounded rectangle of the control fill with a faint edge that is darker at the bottom, so that
    it stands up a little. The pointer lightens it and a press darkens it. The default button, and one with
    \c materialButton \c "filled", is the accent with text in white or, in the dark theme, black. A flat button has no
    fill until the pointer comes. A QToolButton looks the same, with an arrow for its menu.

    \image windows11/buttons-light.png Default, ordinary, flat, disabled, menu and destructive buttons, tool buttons and a dialog's buttons
    \image windows11/buttons-dark.png The same buttons in the dark theme

    \section1 Check Boxes, Radio Buttons and Switches

    A check box is a square of 20 pixels with a corner radius of 4 and a strong edge; when it is on it is filled with
    the accent and has a check mark. A radio button is a circle whose dot grows when the pointer is over it and
    shrinks while it is pressed. A switch is a track of 40 by 20 with a round knob that grows under the pointer.

    \image windows11/toggles-light.png Check boxes, radio buttons and switches, on, off, partly checked and disabled
    \image windows11/toggles-dark.png The same in the dark theme

    \section1 Text Fields, Combo Boxes and Spin Boxes

    A QLineEdit is 32 pixels high with a light edge along its top and sides and a strong one at the bottom. While it
    has the focus its fill is brighter and its bottom edge is the accent, twice as thick. A QComboBox is a button with
    a chevron, and a QSpinBox is a field with a small button for less and one for more at its right end, which have
    no frame until the pointer comes.

    \image windows11/fields-light.png Text fields, combo boxes, a spin box and a date field
    \image windows11/fields-dark.png The same in the dark theme

    \section1 Sliders, Progress Bars and Scroll Bars

    A QSlider is a thin track with a round thumb that has a dot of the accent in it, which grows under the pointer.
    A QProgressBar is a thin track filled with the accent, with its percentage beside it; one that has no value has
    two pieces that chase each other along the track (dashes, where nothing may move; the picture is one frame of it).
    A QScrollBar has no buttons and is a thin handle of 2 pixels at the edge that
    widens to 6 under the pointer.

    \image windows11/ranges-light.png Sliders, progress bars, a scroll bar, a dial and a vertical progress bar
    \image windows11/ranges-dark.png The same in the dark theme

    \section1 Tabs

    The tabs of a QTabWidget lie above a page that is a card with rounded corners. The selected tab is part of the
    page, and the one under the pointer has a subtle fill.

    \image windows11/tabs-light.png A tab widget with closable tabs
    \image windows11/tabs-dark.png The same in the dark theme

    \section1 Group Boxes and Frames

    A QGroupBox is its title above a rounded card of 8 pixels with a faint edge, and a QFrame with a box or panel
    shape has that edge too.

    \image windows11/containers-light.png A group box, a checkable group box and a frame
    \image windows11/containers-dark.png The same in the dark theme

    \section1 Lists, Trees and Tables

    The items of a view are on the base color. The selected row of a list has a subtle rounded fill and a pill of the
    accent, 3 by 16 pixels, at its start, as in WinUI's ListView, and its text starts 12 pixels in; the selection of a
    table or a tree is the subtle fill alone. The text keeps its color. A header is flat, with a hairline under it and
    short ones between its sections. Text that is selected in a field is still the accent with white text. The current row
    of a list, a table or a tree, and a calendar, have no outline around them until the keyboard is used; then they have
    the mark of keyboard focus of the style.

    \image windows11/lists-light.png Two lists, one with a selected row
    \image windows11/lists-dark.png The same in the dark theme
    \image windows11/tables-light.png A tree and a table with their headers
    \image windows11/tables-dark.png The same in the dark theme

    \section1 Menus and Tool Tips

    A QMenu is a popover of 8 pixels' radius with rows of 32 pixels; the row that the pointer or the keys are on has
    a subtle fill with rounded corners. A QToolTip is a small box in the popover color with a faint edge.

    Both have WinUI's in-app Acrylic where they lie inside a window, as menus and tool tips of Nt do: what is behind them is
    blurred, covered by the popover color to 85 percent, and given a little noise, so that a menu over a colored button
    shows a hint of it. Nt takes a picture of the window as the popup shows, without the popup, and keeps it until the popup
    hides; a window that changes behind an open menu is not followed. It is the plain popover color where the user has
    Windows' "Transparency effects" off, in a high contrast theme, and for a popup that is a window of its own.

    \image windows11/menus-light.png A menu bar and an open menu
    \image windows11/menus-dark.png The same in the dark theme
    \image windows11/tooltips-light.png A tool tip under a button
    \image windows11/tooltips-dark.png The same in the dark theme

    \section1 Navigation and Bars

    Qt Widgets has no NavigationView, CommandBar or InfoBar, so the style gives their look to the classes that come
    nearest, which ask for it with dynamic properties:

    \list
    \li A QListWidget or QListView with \c materialList \c navigationDrawer is the pane of a NavigationView: rows of
        40 pixels on the color of the window, and the selection pill of the lists.
    \li A horizontal QTabBar with \c materialTabBar \c navigationBar is the top navigation: text, a subtle fill under
        the pointer, and a line of the accent, 3 pixels thick, under the selected tab.
    \li A QToolBar with \c materialToolBar \c appBar is a command bar: its buttons have their text beside the icon
        and no handle, and, as every button of a tool bar, no fill until the pointer comes.
    \li A QFrame with \c fluentInfoBar set to \c informational, \c success, \c warning or \c error is an InfoBar: a
        card of 4 pixels' radius tinted by its severity, with the icon of that severity at its start. The style makes
        room for the icon in the left margin of the frame (48 pixels), so put the text in a layout inside it.
    \endlist

    \code
    auto *bar = new QFrame;
    bar->setProperty("fluentInfoBar", "success");
    auto *inside = new QHBoxLayout(bar);
    inside->addWidget(new QLabel(QStringLiteral("The settings were saved.")));
    \endcode

    \image windows11/bars-light.png Top navigation, a command bar, four info bars and a navigation pane
    \image windows11/bars-dark.png The same in the dark theme

    In a high contrast theme an InfoBar is the color of the window with the edge of the theme, and its icon is the text
    color.

    \section1 Calendar

    A QCalendarWidget draws its days as discs, as WinUI's CalendarView does: the selected date is a disc of the accent with
    its number in white (black in the dark theme), today, when it is in the month and not selected, is ringed in the
    accent, and a day of another month or outside the range is in the color of disabled text. The names of the days are in the
    regular weight. The picture shows a month
    in the past so that it does not change with the date.

    \image windows11/calendar-light.png A calendar with a date selected
    \image windows11/calendar-dark.png The same in the dark theme

    \section1 Dialogs

    A dialog is a content dialog of WinUI: its body is a little lighter than the window, and the part behind a
    QDialogButtonBox is a footer, from edge to edge, in the color of the window with a hairline above it. The buttons are
    in the order of Windows, with the one that accepts first, each at least 110 pixels wide, and the default one is the accent
    button. A dialog whose
    buttons are not in a QDialogButtonBox (a QProgressDialog) has the body and no footer.

    \image windows11/message-box-light.png A message box with Save, Discard and Cancel
    \image windows11/message-box-dark.png The same in the dark theme
    \image windows11/input-dialog-light.png An input dialog
    \image windows11/progress-dialog-light.png A progress dialog
    \image windows11/wizard-light.png A page of a wizard
    \image windows11/wizard-dark.png The same in the dark theme

    \section1 What Is Missing

    \list
    \li Mica, the material of the window, which DWM gives from the wallpaper: the window has its solid color. (Menus and
        tool tips have the Acrylic of the window, below.)
    \li Motion that slides a menu as it opens, and the selection pill of a list, which jumps from row to row where WinUI
        slides it: a list paints its rows one at a time, each inside its own rectangle, which cannot draw the pill across
        two of them.
    \li The title bar in the style of the application (the title bar is the one of Windows).
    \li The font: Segoe UI Variable, which WinUI uses; the program has Segoe UI.
    \li The calendar's month header, which is the one of the calendar for every style, and the dimming of the window
        behind a modal dialog (the window of a dialog is the window of the system, so it would need the platform to put a
        layer over the window below).
    \li The compact and the header form of the navigation pane, an InfoBar with a close button or an action, and the drag
        and the overflow button of tabs: they need behavior that Qt's classes do not have, which a style cannot add.
    \li Windows 10, where the style looks the same.
    \endlist

    The style has been checked on Linux, on the offscreen platform, where the pictures on this page are drawn, and
    through the Windows platform under Wine; it has not been run on Windows itself, and the pictures have been
    compared with the Windows 11 controls by eye only.

    \section1 The Pictures

    The pictures on this page come from the real widgets. The \c render_styles program of the examples repository
    (\c widgets/render_styles.cpp) builds each of them in the light and the dark scheme on the offscreen platform, with
    the fonts that every machine of the project has, and paints it with QWidget::grab(). Run it again after changing
    how the style draws, and commit the result:

    \badcode
    render_styles doc/images windows11
    \endcode

    The text in them is Noto Sans, not Segoe UI, which may not be shipped.

    \sa Fusion, NtAdwaita, {Material 3 Expressive}, {Nt on Windows}, QStyleFactory, QApplication::setStyle()
*/
