// MIT License - see LICENSE
//
// Overview page about the NtAdwaita style of Nt Widgets for the NDoc documentation. This file holds only a
// documentation comment and is not part of the library.

/*!
    \page nt-ntadwaita.html
    \title NtAdwaita
    \ingroup styles
    \brief How the NtAdwaita style draws the widgets of Nt Widgets on GNOME, widget by widget.

    NtAdwaita is Nt's style for the GNOME desktop: flat, rounded controls on quiet surfaces, with calm motion. It takes
    its colors, its font, its icon theme and its settings from the desktop, and it is the default style on GNOME. It is
    drawn in the manner of Adwaita, the design language of GNOME, from Nt's own measurements. It is Nt only: Qt has no
    such style, and it is not an official Adwaita theme. The rest of a program is plain Qt API, so the same sources
    still build and run with Qt, in Qt's default style.

    This page goes through the widgets one by one, each with a picture in the light and in the dark scheme, and the
    code that makes it. The \l{Fusion} page does the same for the style that every other desktop has, and the \l{Fluent (windows11)} page
    for the one of Windows 11.

    \section1 Using the Style

    On GNOME a program gets NtAdwaita without a line of code: it is the default style when the platform is \c xcb (X11,
    also through XWayland) and the \c XDG_CURRENT_DESKTOP environment variable lists \c GNOME, as it does in a GNOME
    session (\c ubuntu:GNOME is one). On every other desktop, and on the offscreen platform, the default is Fusion.

    A user can choose another style without rebuilding anything, with the \c{-style} option of the program or the
    \c QT_STYLE_OVERRIDE environment variable:

    \badcode
    myprogram -style Fusion
    QT_STYLE_OVERRIDE=NtAdwaita myprogram
    \endcode

    The option wins over the variable, and either replaces the default style and one that the program set before it
    made the application. A program chooses a style itself with QApplication::setStyle(), by its name, which
    QStyleFactory::keys() lists:

    \code
    QApplication app(argc, argv);
    QApplication::setStyle(QStringLiteral("NtAdwaita"));
    \endcode

    A call of QApplication::setStyle() after the application was made wins over the option and the variable. The class
    of the style is private; the name is all that a program needs.

    \section1 Colors, Font and Settings

    The style follows the settings of the desktop, which it reads from the desktop portal, and follows them as they
    change while the program runs:

    \list
    \li The \e{color scheme}, light or dark, as QStyleHints::colorScheme() says. QStyleHints::setColorScheme() overrides
        it for a program.
    \li The \e{accent color} that the user chose. Without one the style has its own blue.
    \li The \e{interface font}, which every widget uses, and the \e{icon theme} that QIcon::fromTheme() looks in.
    \li The settings for \e{more contrast} and for \e{reduced motion} and \e{animations}.
    \endlist

    A palette or a font that the program sets itself stays as the program set it.

    The whole scheme is made from a few colors: surfaces for the window, the side bar, cards and menus, text and
    secondary text, hairlines, and the accent. The accent is shaded so that text stays readable on any accent that
    the user chose: where text lies on the accent (the default button, a selection) it is made darker until white text
    has a contrast of 4.5 to 1, text in the accent color is darkened or lightened to 4.5 to 1 on the surfaces, and
    what has no text on it, such as a slider, keeps the color of the desktop. With the desktop's \e{more contrast}
    setting, the contrast is 7 to 1, lines are two pixels wide and fills are solid.

    \image ntadwaita/window-light.png An application window in the light scheme
    \image ntadwaita/window-dark.png The same window in the dark scheme

    \section2 Sizes

    Controls are 34 pixels high, with corners of 8 pixels; cards, groups and menus have corners of 12, and tool tips of
    4. A program can ask for compact controls (28 high) or large ones for a finger or a glove (44 high), with the
    \c ntDensity property of the application or the \c NT_STYLE_DENSITY environment variable. The property wins:

    \code
    QApplication app(argc, argv);
    app.setProperty("ntDensity", "touch");  // "compact", "default" or "touch"
    \endcode

    The taller controls can clip a program that gave its widgets a fixed size to suit Fusion's smaller ones: use layouts
    and size hints, and test with \c{-style Fusion} to see the difference.

    \section2 Motion

    Things that move, such as the thumb of a switch, a slider's handle and the value of a progress bar, move on
    critically damped springs of about 220 milliseconds: they come to rest without passing their mark. A program can
    ask for the livelier motion of the expressive scheme, where they overshoot a little:

    \code
    app.setProperty("ntMotion", "expressive");
    \endcode

    Everything jumps straight to its end when the desktop has animations off, and what would move or scale does not
    when the user asks for reduced motion. Menus and tool tips appear at once, and the selected tab does not slide.

    \section2 Dynamic Properties

    Most choices fit the API that Qt already has: a default button of a dialog is the suggested one, a flat button is a
    plain one, and the buttons of a QDialogButtonBox with the destructive role are red. For a choice that the classes
    of Qt have no function for, the style reads a dynamic property of the widget:

    \table
    \header
    \li Property
    \li Widget and values
    \row
    \li \c materialSwitch
    \li A QCheckBox: \c true draws it as a switch.
    \row
    \li \c materialButton
    \li A QPushButton: \c "filled" is the suggested button, \c "text" a plain one.
    \row
    \li \c ntDestructive
    \li A QPushButton: \c true marks it as destructive.
    \row
    \li \c materialError
    \li A QLineEdit: \c true draws it in error.
    \row
    \li \c materialTextField
    \li A QLineEdit: \c "search" puts a magnifier in front of its text.
    \row
    \li \c materialCard
    \li A QFrame: \c "outlined", \c "filled" or \c "elevated" draws it as a card.
    \row
    \li \c materialList
    \li A QListWidget or QListView: \c "navigationDrawer" draws it as a side bar.
    \row
    \li \c ntDensity, \c ntMotion
    \li The application: the size of the controls and the kind of motion.
    \endtable

    Qt ignores a dynamic property that nothing reads, so a program that sets them builds with Qt unchanged. The
    properties that start with \c material are the ones that QMaterialStyle reads too, so a program written for it
    looks right in both.

    \section1 Buttons

    A QPushButton is a rounded control that fills on the pointer and darkens when pressed. The default button of a
    dialog is the suggested one, in the accent color. A flat button has no fill until the pointer comes. A button can
    be destructive, and a checked one stays darker. A QToolButton has the same look, and a split button shows its arrow.

    \image ntadwaita/buttons-light.png Default, ordinary, flat, disabled, menu and destructive buttons, tool buttons and a dialog's buttons
    \image ntadwaita/buttons-dark.png The same buttons in the dark scheme

    \code
    auto *save = new QPushButton("Save");
    save->setDefault(true);                          // the suggested button
    auto *remove = new QPushButton("Delete");
    remove->setProperty("ntDestructive", true);
    \endcode

    \section1 Check Boxes, Radio Buttons and Switches

    A check box is a rounded square that fills with the accent, a radio button a circle with a dot. The mark draws
    itself in as the box is checked. A QCheckBox with the \c materialSwitch property is a switch, 44 by 26, whose
    thumb stretches while it is pressed.

    \image ntadwaita/toggles-light.png Check boxes, radio buttons and switches, off, on and disabled
    \image ntadwaita/toggles-dark.png The same in the dark scheme

    \code
    auto *wifi = new QCheckBox("Wi-Fi");
    wifi->setProperty("materialSwitch", true);
    wifi->setChecked(true);
    \endcode

    \section1 Text Fields, Combo Boxes and Spin Boxes

    A QLineEdit is a field of its own tone, with a ring of two pixels in the accent color while it has the focus
    and in red when it is in error. A search field has a magnifier in front of its text. A QComboBox is as high as a
    button with a chevron, and a QSpinBox has a button for minus at its start and one for plus at its end.

    \image ntadwaita/fields-light.png Text fields, a search field, a field in error, combo boxes, a spin box and a date field
    \image ntadwaita/fields-dark.png The same in the dark scheme

    \code
    auto *search = new QLineEdit;
    search->setProperty("materialTextField", "search");
    search->setPlaceholderText("Search");

    auto *name = new QLineEdit;
    name->setProperty("materialError", true);
    \endcode

    A spin box is wider than in Fusion, by the two buttons. The text in it stays where the program put it; set
    QAbstractSpinBox::setAlignment() to center it.

    \section1 Sliders, Progress Bars and Scroll Bars

    A QSlider is a thin track with a round handle that grows under the pointer. A QProgressBar is a thin bar with
    its text beside it; one for a task without an end (a range of 0 to 0) has a piece that goes to and fro, and
    dashes along its whole length when the desktop has animations off. A QScrollBar has no buttons: a thin handle at
    the edge that widens under the pointer.

    \image ntadwaita/ranges-light.png Sliders, progress bars, a scroll bar, a dial and a vertical progress bar
    \image ntadwaita/ranges-dark.png The same in the dark scheme

    \section1 Tabs

    The selected tab of a QTabBar or QTabWidget is a rounded segment on the surface, as in the view switcher of a
    GNOME application; the others are plain until the pointer comes. The page is a card.

    \image ntadwaita/tabs-light.png A tab widget with closable tabs
    \image ntadwaita/tabs-dark.png The same in the dark scheme

    \section1 Group Boxes, Cards and Lines

    A QGroupBox has its title above a card that holds its children, which a checkable one switches on and off. A
    QFrame with the \c materialCard property is a card by itself, with a surface and a hairline. A horizontal or
    vertical QFrame line is a hairline, which divides the rows of a card.

    \image ntadwaita/containers-light.png A group box, a checkable group box and a card with a line and a switch
    \image ntadwaita/containers-dark.png The same in the dark scheme

    \code
    auto *card = new QFrame;
    card->setProperty("materialCard", "outlined");
    auto *rows = new QVBoxLayout(card);
    rows->addWidget(new QLabel("Network"));
    auto *line = new QFrame;
    line->setFrameShape(QFrame::HLine);
    rows->addWidget(line);
    \endcode

    \section1 Lists and Side Bars

    A selected row of a list, a tree or a table is a tint of the accent, with the text it had before. A list with the
    \c materialList property \c "navigationDrawer" is a side bar: a surface of its own without a frame, rows as high as
    a control, and a rounded selection with its text in the accent color.

    \image ntadwaita/lists-light.png An ordinary list, and a search field over a side bar
    \image ntadwaita/lists-dark.png The same in the dark scheme

    \code
    auto *sidebar = new QListWidget;
    sidebar->setProperty("materialList", "navigationDrawer");
    sidebar->addItems({"Overview", "Network", "Storage"});
    sidebar->setCurrentRow(1);
    \endcode

    \section1 Trees, Tables and Headers

    A header is flat, on the surface of its view, with a line under it and short ones between its sections. Its text is
    secondary and a sort arrow is a chevron. The grid of a table is a hairline, every other row is slightly darker, and
    the arrow in front of a tree item is a chevron too. The rows keep the heights that Fusion has.

    \image ntadwaita/tables-light.png A tree and a table with their headers
    \image ntadwaita/tables-dark.png The same in the dark scheme

    \section1 Menus and Tool Tips

    A QMenu is a rounded card with the entries 32 high, a tint behind the one the pointer or the keys are on, and a
    chevron for a submenu; a shortcut is in secondary text. A QToolTip is a small rounded label, dark in the light scheme and light in the dark one.
    Menus and tool tips are drawn inside the window of the program, so they cannot reach outside it, and they cast
    no shadow.

    \image ntadwaita/menus-light.png A menu bar and an open menu
    \image ntadwaita/menus-dark.png The same in the dark scheme
    \image ntadwaita/tooltips-light.png A tool tip under a button
    \image ntadwaita/tooltips-dark.png The same in the dark scheme

    \section1 Dialogs

    The standard dialogs follow from the widgets in them: a QMessageBox has its default button suggested and a
    destructive one in red, and a QWizard has Next suggested.

    \image ntadwaita/message-box-light.png A message box with Save, Discard and Cancel
    \image ntadwaita/message-box-dark.png The same in the dark scheme
    \image ntadwaita/input-dialog-light.png An input dialog
    \image ntadwaita/progress-dialog-light.png A progress dialog
    \image ntadwaita/wizard-light.png A page of a wizard
    \image ntadwaita/wizard-dark.png The same in the dark scheme

    \section1 What the Style Does Not Do Yet

    \list
    \li Dials, the title bars of the windows of a QMdiArea and the calendar keep the shapes of Fusion, in the colors of
        NtAdwaita.
    \li The rows of lists, trees and tables do not light up under the pointer, since that needs the views to follow the
        mouse and send QAbstractItemView::entered() to programs that did not ask for it.
    \li The title bar of the window and its buttons are the window manager's: the title bar is not merged with the
        tool bar of the program.
    \li There is no shadow under menus, and no motion for menus, tool tips and the selected tab.
    \endlist

    \section1 The Pictures

    The pictures on this page come from the real widgets. The \c render_styles program of the examples repository
    (\c widgets/render_styles.cpp) builds each of them in the light and the dark scheme on the offscreen platform, with
    the default blue accent, and paints it with QWidget::grab(). Run it again after changing how the style draws, and
    commit the result:

    \badcode
    render_styles doc/images NtAdwaita
    \endcode

    \sa Fusion, {Fluent (windows11)}, {Material 3 Expressive}, {Using Nt Widgets}, QStyleFactory, QApplication::setStyle()
*/
