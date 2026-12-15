// MIT License - see LICENSE
//
// Overview page about the Material 3 Expressive style of Nt Widgets for the NDoc documentation. This file holds only
// a documentation comment and is not part of the library.

/*!
    \page nt-material3.html
    \title Material 3 Expressive
    \ingroup styles
    \brief How QMaterialStyle draws the widgets of Nt Widgets in the look of Material 3 Expressive, widget by widget.

    QMaterialStyle draws the widgets of Nt Widgets in the look of Google's Material 3 Expressive design: the color
    scheme, the shapes, the sizes and the motion. It is meant for Android first, where it is the natural look of an
    application, but it works on every platform. The style is Nt only: Qt has no such style. The rest of the
    program is plain Qt API, so the same sources still build and run with Qt, in Qt's default style.

    This page goes through the widgets one by one, each with a picture and the code that makes it. QMaterialStyle
    lists every property, with its sizes and its behavior.

    \section1 Using the Style

    Make QMaterialStyle the style of the application before the widgets are made, by name or as an object:

    \code
    QApplication app(argc, argv);
    QApplication::setStyle(QStringLiteral("Material3"));
    \endcode

    The whole color scheme is made from one seed color. Without one, the style takes the color of the system's
    theme where there is one (Android 12 and later, see QMaterialStyle::systemSeedColor()), and a violet otherwise.
    The scheme is light or dark as the system says, unless QMaterialStyle::setColorScheme() says otherwise:

    \code
    auto *style = new QMaterialStyle(QColor(0x00, 0x6c, 0x4c)); // a green seed
    style->setColorScheme(Qt::ColorScheme::Dark);
    QApplication::setStyle(style);
    \endcode

    The same widgets with three seed colors, in the light and in the dark scheme:

    \image material3/scheme-violet-light.png Widgets in the light scheme made from a violet seed
    \image material3/scheme-violet-dark.png The same widgets in the dark scheme made from a violet seed
    \image material3/scheme-green-light.png The widgets in the light scheme made from a green seed
    \image material3/scheme-green-dark.png The widgets in the dark scheme made from a green seed
    \image material3/scheme-orange-light.png The widgets in the light scheme made from an orange seed
    \image material3/scheme-orange-dark.png The widgets in the dark scheme made from an orange seed

    Sizes are in logical pixels, which on Android are Material's dp. Buttons are 40 high and text fields 56, and
    whatever is pressed with a finger is at least 48 across. Things that move, such as a switch's handle, a sheet
    or a snackbar, move on Material's springs and fades; QMaterialStyle::setMotionEnabled(false) makes them jump
    straight to where they end.

    \section2 Dynamic Properties

    Most of Material's choices fit the API that Qt already has. A default button is a filled button, a flat button is
    a text button, a QToolButton with a menu in the \c MenuButtonPopup mode is a split button, and a QCalendarWidget
    is the date picker. For a choice that the classes of Qt have no function for, the style reads a dynamic property
    of the widget. All of them start with \c material:

    \code
    button->setProperty("materialButton", "tonal");
    \endcode

    Qt ignores a dynamic property that nothing reads, so a program that sets them builds with Qt unchanged. The
    style watches the properties: one that is set or changed while the widget is shown takes effect at once.

    \section2 Icons

    The icons in the code below come from QMaterialSymbols, Google's Material Symbols. They are licensed under
    Apache 2.0, so they are kept out of the MIT libraries in a package of their own, \c nt6-material-symbols (the
    \c NtMaterialSymbols CMake component). Any QIcon will do instead. The style tints an icon that has a single color
    to the color that Material gives it in that place, so plain black shapes come out in the colors of the scheme.
    The pictures on this page draw their icons with QPainter.

    \section1 Buttons

    A QPushButton is one of the five buttons of Material: filled, tonal, outlined, elevated or text. Without the
    \c materialButton property, the default button is filled, a flat button is a text button, and any other is tonal.
    An icon goes before the text.

    \image material3/buttons.png Filled, tonal, outlined, elevated and text buttons, a tonal button with an icon and a disabled button

    \code
    auto *save = new QPushButton("Filled");
    save->setProperty("materialButton", "filled");    // or "tonal", "outlined", "elevated", "text"
    auto *edit = new QPushButton(QMaterialSymbols::icon("edit"), "Edit");
    edit->setProperty("materialButton", "tonal");
    \endcode

    \section2 Sizes and Shapes

    Material 3 Expressive has five sizes of button, from 32 to 136 high, each with its own text, icon, padding and
    corners. \c materialButtonSize chooses one; without it a button is small (40 high).

    \image material3/button-sizes.png Filled buttons with an icon in the extra small, small, medium, large and extra large sizes

    \code
    auto *play = new QPushButton(QMaterialSymbols::icon("star"), "L");
    play->setProperty("materialButton", "filled");
    play->setProperty("materialButtonSize", "large"); // "extraSmall", "small", "medium", "large", "extraLarge"
    \endcode

    A button is round at rest. A checkable one changes shape while it is checked: a round button gets square corners,
    and a button with \c materialButtonShape \c "square" turns into a pill.

    \image material3/button-shapes.png Round and square tonal buttons of the medium size, unchecked and checked

    \code
    auto *bold = new QPushButton("Square");
    bold->setProperty("materialButtonShape", "square");
    bold->setCheckable(true);
    \endcode

    \section2 Floating Action Buttons

    \c materialButton \c "fab" makes a QPushButton a floating action button: 56 square, or an extended FAB that is
    wider when it has a text. Without an icon and a text it shows a plus. A layout stretches a FAB like any button,
    so add it with an alignment.

    \image material3/fab.png A floating action button with its plus, one with an icon, and an extended one with a text

    \code
    auto *compose = new QPushButton(QMaterialSymbols::icon("edit"), "Compose");
    compose->setProperty("materialButton", "fab");
    layout->addWidget(compose, 0, Qt::AlignRight | Qt::AlignBottom);
    \endcode

    A menu given to the FAB with QPushButton::setMenu() opens as Material's FAB menu: a pill for each action, stacked
    above the button, which itself turns into the button that closes the menu.

    \image material3/fab-menu.png A FAB menu with three actions open above its button, which shows a cross

    \code
    auto *create = new QPushButton;
    create->setProperty("materialButton", "fab");
    auto *menu = new QMenu(create);
    menu->addAction(QMaterialSymbols::icon("description"), "Note");
    menu->addAction(QMaterialSymbols::icon("person"), "Contact");
    menu->addAction(QMaterialSymbols::icon("calendar_today"), "Event");
    create->setMenu(menu);
    \endcode

    \section2 Icon Buttons

    \c materialIconButton makes a QToolButton or a QPushButton a button that is only its icon: \c "standard",
    \c "filled", \c "tonal" or \c "outlined". It has the five sizes of \c materialButtonSize and the shapes of
    \c materialButtonShape. A checkable one shows when it is checked. \c materialIconButtonWidth \c "narrow" or
    \c "wide" makes the shape narrower or wider than it is high.

    \image material3/icon-buttons.png Standard, filled, tonal and outlined icon buttons; the same checked; and narrow, default and wide filled ones

    \code
    auto *favorite = new QToolButton;
    favorite->setIcon(QMaterialSymbols::icon("favorite"));
    favorite->setProperty("materialIconButton", "tonal"); // "standard", "filled", "tonal", "outlined"
    favorite->setCheckable(true);
    favorite->setToolTip("Favorite");
    \endcode

    \section2 Connected Button Groups

    \c materialButtonGroup \c "connected" on a widget makes the buttons inside it a connected button group, which
    takes the place of the segmented buttons of earlier Material. The ends of the row are round, the corners between
    the buttons small, and the checked button is a pill. For a choice of one, make the buttons checkable and
    auto-exclusive.

    \image material3/button-group.png A connected button group of Day, Week, Month and Year, with Week checked

    \code
    auto *group = new QWidget;
    group->setProperty("materialButtonGroup", "connected");
    auto *row = new QHBoxLayout(group);
    row->setContentsMargins(0, 0, 0, 0);
    for (const QString &name : {"Day", "Week", "Month", "Year"}) {
        auto *period = new QPushButton(name);
        period->setCheckable(true);
        period->setAutoExclusive(true);
        row->addWidget(period);
    }
    \endcode

    \section2 Split Buttons

    A QToolButton with a menu, in the \c MenuButtonPopup mode, is a split button. Its action and the part that opens
    the menu are two shapes, and the chevron of the second turns over while the menu is open. This is Qt's own API.

    \image material3/split-button.png A filled split button, Send, with its menu of Send later and Save draft open

    \code
    auto *send = new QToolButton;
    send->setText("Send");
    send->setProperty("materialButton", "filled");
    auto *others = new QMenu(send);
    others->addAction("Send later");
    others->addAction("Save draft");
    send->setMenu(others);
    send->setPopupMode(QToolButton::MenuButtonPopup);
    \endcode

    \section1 Chips

    \c materialChip makes a QPushButton a chip, 32 high with small corners and an outline:

    \list
    \li An \e assist chip (\c "assist") starts an action, such as sharing.
    \li A \e filter chip (\c "filter") is made checkable. When checked, it is filled and a check mark replaces its icon.
    \li An \e input chip (\c "input") stands for something that was entered, and has a cross. A click is clicked(),
        on which the program takes the chip away. \c materialChipAvatar shows its icon as a round picture.
    \li A \e suggestion chip (\c "suggestion") offers a reply or a choice.
    \endlist

    \c materialChipElevated makes a chip elevated: no outline, and a shadow under it.

    \image material3/chips.png Assist chips, one elevated; filter chips, Unread checked; input chips, one with an avatar; and suggestion chips

    \code
    auto *share = new QPushButton(QMaterialSymbols::icon("share"), "Share");
    share->setProperty("materialChip", "assist");
    auto *unread = new QPushButton("Unread");
    unread->setProperty("materialChip", "filter");     // made checkable by the style
    auto *hazel = new QPushButton(avatarOfHazel, "Hazel");
    hazel->setProperty("materialChip", "input");
    hazel->setProperty("materialChipAvatar", true);
    QObject::connect(hazel, &QPushButton::clicked, hazel, &QObject::deleteLater);
    \endcode

    \section1 Cards and Dividers

    \c materialCard of a QFrame draws it as a card with corners of 12: \c "filled", \c "elevated" or \c "outlined".
    Its layout and children are the contents. A QPushButton with the same property is a card that can be clicked,
    with the hover and press layers of a button. Its layout holds the contents too. Under this style a QFrame whose
    shape is \c HLine or \c VLine is a divider: a quiet line, 1 wide.

    \image material3/cards.png Filled, elevated and outlined cards, a divider, and an elevated card that is a button

    \code
    auto *card = new QFrame;
    card->setProperty("materialCard", "elevated"); // "filled", "elevated", "outlined"
    auto *contents = new QVBoxLayout(card);
    contents->setContentsMargins(16, 12, 16, 12);
    contents->addWidget(new QLabel("Elevated"));

    auto *divider = new QFrame;
    divider->setFrameShape(QFrame::HLine);

    auto *open = new QPushButton("An elevated card that can be clicked");
    open->setProperty("materialCard", "elevated");
    \endcode

    \section1 Text Fields

    A framed QLineEdit is an outlined text field, 56 high. \c materialTextField \c "filled" makes it a filled one, with
    a line at the bottom. More properties fill in the rest of Material's text field:

    \list
    \li \c materialLabel rests where the text goes while the field is empty and does not have the focus, and floats
        up into the border otherwise. The placeholder text shows once the label is up.
    \li \c materialSupportingText is a line of help under the field.
    \li \c materialError, when it is not empty, turns the field red and takes the place of the supporting text.
    \li Actions added with QLineEdit::addAction() are the leading and trailing icons.
    \li \c materialPrefix and \c materialSuffix are shown before and after the text once the label has floated.
    \li \c materialCounter counts the characters against maxLength() under the field.
    \endlist

    \image material3/text-fields.png Outlined and filled text fields: empty with a label, with supporting text and the focus, with an error, with icons, with a prefix and suffix, with a counter, and disabled

    \code
    auto *name = new QLineEdit;
    name->setProperty("materialLabel", "User name");
    name->setProperty("materialSupportingText", "Letters and digits only");

    auto *weight = new QLineEdit;
    weight->setProperty("materialTextField", "filled");
    weight->setProperty("materialLabel", "Weight");
    QObject::connect(weight, &QLineEdit::textChanged, [weight](const QString &text) {
        bool number = false;
        text.toDouble(&number);
        weight->setProperty("materialError", number || text.isEmpty() ? QString() : "Enter a number");
    });

    auto *price = new QLineEdit;
    price->setProperty("materialLabel", "Price");
    price->setProperty("materialPrefix", "$");
    price->setProperty("materialSuffix", "per year");

    auto *person = new QLineEdit;
    person->addAction(QMaterialSymbols::icon("person"), QLineEdit::LeadingPosition);
    \endcode

    Give a field an empty \c materialError from the start, so that the room for the line under it is kept, if an
    error should not move what is below. The text cursor is in the accent color and 2 wide, red while there is an error.

    \section2 Search Bars

    \c materialTextField \c "search" makes a QLineEdit a search bar: a pill, 56 high, with a magnifier before the
    text. The placeholder text says what is searched. A clear button (QLineEdit::setClearButtonEnabled()) is a cross,
    and a trailing action with \c materialAvatar is a round picture, such as the user's.

    \image material3/search-bar.png A search bar with a placeholder and an avatar, and one with text and a clear button

    \code
    auto *search = new QLineEdit;
    search->setProperty("materialTextField", "search");
    search->setPlaceholderText("Search notes");
    search->setClearButtonEnabled(true);
    QAction *me = search->addAction(myPicture, QLineEdit::TrailingPosition);
    me->setProperty("materialAvatar", true);
    search->setCompleter(new QCompleter(recentSearches, search));
    \endcode

    Given a QCompleter, the bar opens Material's search view: docked under the bar on a wide window, or covering the
    whole window, with an arrow back, on a compact one (narrower than 600). \c materialSearchView chooses one or the
    other.

    \section2 Fields of Several Lines

    A QTextEdit or QPlainTextEdit with its usual frame is an outlined field. With \c materialTextField,
    \c materialLabel, \c materialSupportingText or \c materialError, it is a text field of several lines. It is
    drawn as a QLineEdit's is, and with \c materialTextField it grows with its text. \c materialCounter counts its
    characters, against \c materialMaxLength if it has one.

    \image material3/text-edits.png A plain text editor with an outlined frame, and a filled field of two lines with a label and a counter

    \code
    auto *note = new QPlainTextEdit;
    note->setProperty("materialTextField", "filled");
    note->setProperty("materialLabel", "Delivery note");
    note->setProperty("materialCounter", true);
    note->setProperty("materialMaxLength", 200);
    \endcode

    \section2 Spin Boxes and Date Edits

    A spin box, and so a date or time edit, is an outlined field of 56. It has a button that steps down and one that
    steps up, each 48 wide. A date edit with a calendar pop-up has one button instead, for the calendar, which opens
    as the docked date picker. They take \c materialLabel as a text field does. No other property is needed.

    \image material3/spin-boxes.png A spin box labelled Quantity with its minus and plus buttons, and a date edit labelled Due date

    \code
    auto *quantity = new QSpinBox;
    quantity->setProperty("materialLabel", "Quantity");
    auto *due = new QDateEdit(QDate::currentDate());
    due->setCalendarPopup(true);
    due->setProperty("materialLabel", "Due date");
    \endcode

    \section2 Combo Boxes

    A QComboBox is an outlined field whose list opens as a menu under it, with rows 48 high and the current item
    marked. It needs no property.

    \image material3/combo-box.png A combo box with its list of nuts open, Pecan the current one

    \section1 Check Boxes, Radio Buttons and Switches

    QCheckBox and QRadioButton are Material's check box and radio button, with a target of 48 for a finger. A check
    box with \c materialSwitch is a switch, whose handle grows when it is on.

    \image material3/selection.png Check boxes unchecked, checked, partly checked and disabled; radio buttons, one with the focus; and switches on, off and disabled

    \code
    auto *wifi = new QCheckBox("Wi-Fi");
    wifi->setProperty("materialSwitch", true);
    \endcode

    \section1 Sliders

    A QSlider is Material's slider: a track split by a narrow handle, with a stop at its end. A press moves the handle
    to where the slider was pressed, and the slider follows the drag from there. \c materialSliderSize chooses one of
    the five sizes of Material 3 Expressive, with tracks 16 to 96 thick. On the three largest,
    \c materialSliderIcon puts an icon inside the track. Tick marks make the stops that Material's discrete
    sliders have, and \c materialSlider \c "centered" makes the active track run from the middle.

    \image material3/sliders.png Sliders in the five sizes, the three largest with a volume icon, a slider with ticks, a centered slider and a disabled one

    \code
    auto *volume = new QSlider(Qt::Horizontal);
    volume->setProperty("materialSliderSize", "medium");
    volume->setProperty("materialSliderIcon", QMaterialSymbols::icon("volume_up"));

    auto *balance = new QSlider(Qt::Horizontal);
    balance->setRange(-50, 50);
    balance->setProperty("materialSlider", "centered");
    \endcode

    \c materialSliderValue shows the value indicator over the handle while the handle is dragged or the keys change
    it. A slider with tick marks shows it without the property. It is drawn over what is above the slider, so give the
    slider room in its layout if nothing else is there, or set \c materialSliderValueRoom.

    \image material3/slider-value.png A slider with the value indicator, 43, over its handle

    \code
    slider->setProperty("materialSliderValue", true);
    \endcode

    \section1 Progress Indicators

    A QProgressBar is Material's linear progress indicator, and a busy one (a range of 0 to 0) runs along it.
    \c materialProgress chooses the other indicators:

    \list
    \li \c "wavy": the part that is done is a wave, which travels while motion is enabled.
    \li \c "circular" and \c "circularWavy": a ring of 40, or a wavy ring of 48.
    \li \c "loading": a busy bar as Material 3 Expressive's loading indicator, a shape that turns and changes.
        \c "containedLoading" puts it in a round container.
    \endlist

    \image material3/progress.png A linear and a wavy progress bar at 60, a circular and a wavy circular one at 65, and the loading indicator alone and contained

    \code
    auto *download = new QProgressBar;
    download->setProperty("materialProgress", "wavy");
    download->setTextVisible(false);

    auto *loading = new QProgressBar;
    loading->setProperty("materialProgress", "loading");
    loading->setRange(0, 0);
    \endcode

    \section1 Tabs

    A QTabBar has Material's primary tabs: the current tab's label in the accent color, over an indicator as wide as
    its label. \c materialTabBar \c "secondary" makes them secondary tabs, for what is inside a page. Their indicator
    is as wide as the tab, and the label keeps its color.

    \image material3/tabs.png Primary tabs and secondary tabs, Trips the current one in both

    \code
    tabs->tabBar()->setProperty("materialTabBar", "secondary");
    \endcode

    \section1 Navigation

    \section2 Navigation Bar

    \c materialTabBar \c "navigationBar" makes a horizontal QTabBar a navigation bar, 64 high. Its tabs share the
    width, each an icon over its label, with a pill behind the current one. With a QTabWidget whose tabs are at the
    south, it is the navigation of an application and its pages. \c materialBadges gives the destinations their
    badges: a dot for \c true, a count for a number.

    \image material3/navigation-bar.png A navigation bar of four destinations, Inbox current with a badge of 12 and Starred with a dot

    \code
    auto *pages = new QTabWidget;
    pages->setTabPosition(QTabWidget::South);
    pages->tabBar()->setProperty("materialTabBar", "navigationBar");
    pages->addTab(homePage, QMaterialSymbols::icon("home"), "Home");
    pages->addTab(inboxPage, QMaterialSymbols::icon("mail"), "Inbox");
    pages->addTab(starredPage, QMaterialSymbols::icon("star"), "Starred");
    pages->addTab(settingsPage, QMaterialSymbols::icon("settings"), "Settings");
    pages->tabBar()->setProperty("materialBadges", QVariantList{false, 12, true, false});
    \endcode

    The same \c materialBadge on a single icon button, or on a button of a toolbar, puts a badge on its icon.

    \section2 Navigation Rail

    On a wider screen the destinations go into a rail at the side. \c materialTabBar \c "navigationRail" makes a
    vertical QTabBar a navigation rail, 96 across, the destinations one under another. The corner widget of the
    QTabWidget at the side of the rail goes at the top of the rail, for a menu button and a FAB.

    \image material3/navigation-rail.png A navigation rail with a menu button and a FAB at its top, Inbox current

    \code
    pages->setTabPosition(QTabWidget::West);
    pages->tabBar()->setProperty("materialTabBar", "navigationRail");
    pages->setCornerWidget(menuAndFab, Qt::TopLeftCorner);
    \endcode

    \c "navigationRailExpanded" is the expanded rail, each destination a row with its label beside its icon. A count
    badge goes at the end of the row. \c "navigationRailModal" is the expanded rail over the pages, with a scrim,
    which a menu button of the collapsed rail opens.

    \image material3/navigation-rail-expanded.png An expanded navigation rail with Inbox current and its count at the end of the row

    \section2 Navigation Drawer

    A navigation drawer is a modal sheet from the left edge (see \l{Sheets}) that holds a QListWidget with
    \c materialList \c "navigationDrawer". The current destination is marked with a pill.

    \image material3/sheet-drawer.png A navigation drawer over a dimmed window, Inbox current

    \code
    QDialog drawer(window);
    drawer.setProperty("materialSheet", "drawer");
    auto *rows = new QVBoxLayout(&drawer);
    auto *list = new QListWidget;
    list->setProperty("materialList", "navigationDrawer");
    list->addItem(new QListWidgetItem(QMaterialSymbols::icon("mail"), "Inbox"));
    rows->addWidget(list);
    QObject::connect(list, &QListWidget::itemClicked, &drawer, &QDialog::accept);
    drawer.exec();
    \endcode

    \section1 App Bars and Toolbars

    \section2 Top App Bars

    \c materialToolBar \c "appBar" makes a QToolBar a top app bar, 64 high, with its window title as the heading.
    The actions before the first separator go before the title, such as one that goes back, and the others after it.
    \c materialSubtitle adds a line under the title, and \c materialTitleAlignment \c "center" centres them.
    \c "appBarMedium" and \c "appBarLarge" are the flexible app bars, with a big title on a line of its own. They
    collapse to the small bar as the content under them scrolls, and expand again at the top.
    \c materialScrollBehavior chooses whether the bar stays, collapses or scrolls away.

    \image material3/app-bars.png A small top app bar, one with a centred title and subtitle, a medium flexible and a large flexible app bar

    \code
    auto *bar = new QToolBar;
    bar->setProperty("materialToolBar", "appBarMedium"); // "appBar", "appBarMedium", "appBarLarge"
    bar->setWindowTitle("Inbox");
    bar->setProperty("materialSubtitle", "24 unread");
    bar->addAction(QMaterialSymbols::icon("arrow_back"), "Back");
    bar->addSeparator(); // the title goes here
    bar->addAction(QMaterialSymbols::icon("search"), "Search");
    bar->addAction(QMaterialSymbols::icon("more_vert"), "More");
    mainWindow->addToolBar(bar);
    \endcode

    The bar's color changes to the surface container color while the content under it is scrolled. That content is a
    QAbstractScrollArea, or a vertical QScrollBar, of the same window.

    \section2 Floating and Docked Toolbars

    \c materialToolBar \c "floating" makes a QToolBar a floating toolbar: a pill of 64 with a shadow, which goes over
    the content. Its checked buttons have a container. \c "floatingVibrant" is the same in the primary container color.
    \c "docked" is a bar across the bottom of the window, its buttons spread out along it. A FAB in it goes at its end.

    \image material3/toolbars.png A floating toolbar with Bold checked, a vibrant one, and a docked toolbar with a FAB at the bottom of the window

    \code
    auto *format = new QToolBar;
    format->setProperty("materialToolBar", "floating");
    format->addAction(QMaterialSymbols::icon("format_bold"), "Bold")->setCheckable(true);
    format->addAction(QMaterialSymbols::icon("format_italic"), "Italic")->setCheckable(true);
    layout->addWidget(format, 0, Qt::AlignHCenter);

    auto *docked = new QToolBar;
    docked->setProperty("materialToolBar", "docked");
    docked->addAction(QMaterialSymbols::icon("home"), "Home");
    auto *add = new QPushButton;
    add->setProperty("materialButton", "fab");
    docked->addWidget(add);
    mainWindow->addToolBar(Qt::BottomToolBarArea, docked);
    \endcode

    \section1 Menus

    A QMenu is Material's menu, on a container with corners of 16 and rows 48 high. A checked action is marked with a
    check and the tertiary container color. A line break in the text of an action puts supporting text under it.
    \c materialTrailingIcon of an action draws an icon at the end of its row. \c materialMenu \c "grouped" turns the
    separators into gaps that part the menu into groups. \c materialMenu \c "vertical" opens each submenu in the place
    of the menu, under a row that goes back.

    \image material3/menus.png A menu with icons, a shortcut, a trailing icon and a checked row, and a grouped menu whose last row has supporting text

    \code
    auto *menu = new QMenu;
    menu->setProperty("materialMenu", "grouped");
    menu->addAction("Cut");
    menu->addAction("Copy");
    menu->addAction("Paste");
    menu->addSeparator(); // a gap between two groups
    menu->addAction("Select all");
    menu->addSeparator();
    menu->addAction("Share\nSend a copy to someone");
    QAction *open = menu->addAction("Open");
    open->setProperty("materialTrailingIcon", QMaterialSymbols::icon("chevron_right"));
    \endcode

    \section1 Tooltips

    A tooltip is Material's plain tooltip: a small dark container with one line of text. A widget with
    \c materialToolTip \c "rich" has a rich tooltip instead, with the first line of its text as the subhead and the
    rest as supporting text. A tooltip whose text is rich text is rich without the property.

    \image material3/tooltips.png A plain tooltip under a Save button
    \image material3/tooltip-rich.png A rich tooltip with the subhead Starred notes and two lines of supporting text

    \code
    save->setToolTip("Saves the note");

    star->setProperty("materialToolTip", "rich");
    star->setToolTip("Starred notes\nStarred notes stay at the top of the list, whatever their date.");
    \endcode

    \section1 Snackbars

    \c materialStatusBar \c "snackbar" makes the status bar of a QMainWindow a snackbar. It floats over the content
    from showMessage() until the message is cleared or times out, and takes no room. Its permanent widgets are its
    actions. \c materialCloseButton adds a cross that clears the message. A snackbar goes above a navigation bar, a
    docked toolbar and a FAB at the bottom of the window.

    \image material3/snackbar.png A snackbar, Note archived, with an Undo action and a close button, at the bottom of a window

    \code
    auto *snackbar = new QStatusBar;
    snackbar->setProperty("materialStatusBar", "snackbar");
    snackbar->setProperty("materialCloseButton", true);
    auto *undo = new QPushButton("Undo");
    snackbar->addPermanentWidget(undo);
    mainWindow->setStatusBar(snackbar);
    snackbar->showMessage("Note archived", 4000);
    \endcode

    \section1 Lists

    The text of an item of a QListView or QListWidget makes it a list item of one, two or three lines. A line break
    puts supporting text under the headline, and a second line break makes a row of three lines. A tab in the
    headline puts what follows it at the end of the row. An item with a check state shows a check box at the end.
    \c materialListAvatars draws the icons as round pictures, and \c materialListTrailingIcon draws the same icon at
    the end of every row. \c materialList \c "segmented" makes each row a container of its own, as Material 3
    Expressive's lists are.

    \image material3/lists.png A list with avatars of one, two and three lines, trailing text and chevrons, and a checked row; and a segmented list of settings with the second row selected

    \code
    auto *messages = new QListWidget;
    messages->setProperty("materialListAvatars", true);
    messages->setProperty("materialListTrailingIcon", QMaterialSymbols::icon("chevron_right"));
    messages->addItem(new QListWidgetItem(ali, "Ali Connors"));
    messages->addItem(new QListWidgetItem(sandra, "Brunch this weekend?\nSandra Adams: I'll be in your neighborhood"));
    messages->addItem(new QListWidgetItem(jennifer, "Summer BBQ\t15 min\nTo: Alex, Scott\nWish I could come"));

    auto *settings = new QListWidget;
    settings->setProperty("materialList", "segmented");
    settings->addItem(new QListWidgetItem(QMaterialSymbols::icon("wifi"), "Wi-Fi\nHome network"));
    \endcode

    Qt draws the same text with its line breaks, on as many lines, and the tab as a space.

    \section1 Date and Time Pickers

    \section2 Date Pickers

    A QCalendarWidget is Material's date picker. \c materialDatePicker \c "modal" is the picker for a dialog, with a
    headline of the chosen date and a pencil that switches to typing the date. \c "docked" has the month and the year
    each between arrows, and a menu of months or years in place of the days. A QDateEdit with a calendar pop-up
    opens the docked picker under the field.

    \image material3/date-pickers.png A modal date picker with the headline Tue, Nov 17, and a docked date picker of the same month

    \code
    auto *calendar = new QCalendarWidget;
    calendar->setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader); // Material's picker has no week numbers
    calendar->setProperty("materialDatePicker", "modal");
    \endcode

    \section2 Time Pickers

    \c materialTimeInput \c true draws a QTimeEdit as Material's time input: a large box for the hour and for the
    minute, and a choice of AM or PM when the format has one. \c "dial" draws it as the time picker, with a dial of
    the hours and then of the minutes, and a button that switches to the time input. In a QDialog with a
    QDialogButtonBox, that button goes on the row of Cancel and OK. \c materialTimeLayout \c "horizontal" puts the dial
    beside the boxes.

    \image material3/time-pickers.png The time input at 7:45 AM, and the time picker with its dial of the hours

    \code
    auto *time = new QTimeEdit(QTime(7, 45));
    time->setDisplayFormat("h:mm AP");
    time->setProperty("materialTimeInput", "dial");
    \endcode

    \section1 Sheets

    \c materialSheet of a QDialog makes it a sheet. A \c "bottom" sheet lies against the bottom of its parent's
    window, as high as its contents and no wider than 640, with a drag handle at its top. A \c "drawer" lies against
    the left edge and is as high as the window. Both slide in from their edge. A drag towards the edge, Back, or a press
    beside the sheet dismisses it. \c "standardBottom" is a sheet that is not modal and rests collapsed, showing only
    its top, until it is dragged up. \c materialSheetHalf opens a tall bottom sheet half way.

    \image material3/sheet-bottom.png A bottom sheet with a drag handle and a segmented list of three nuts over a dimmed window

    \code
    QDialog sheet(window);
    sheet.setProperty("materialSheet", "bottom");
    auto *rows = new QVBoxLayout(&sheet);
    rows->setContentsMargins(16, 0, 16, 16);
    auto *nuts = new QListWidget;
    nuts->setProperty("materialList", "segmented");
    nuts->addItems({"Acorn\nThe nut of the oak", "Hazelnut\nThe nut of the hazel"});
    rows->addWidget(nuts);
    sheet.exec();
    \endcode

    On Android the window behind a modal sheet or dialog is dimmed, and the dimming fades in and out with it. The
    pictures on this page dim it in the same way.

    \section1 Dialogs

    A QDialog, and so a QMessageBox, has the corners of 28 and the colors of Material's dialog on Android. Where
    windows have no title bar, as on Android, the window title is the headline inside it. The buttons of a
    QDialogButtonBox are text buttons, in the order of Android, with what confirms last.

    \image material3/dialog.png A message box, Discard draft?, with Discard and Cancel over a dimmed window

    \code
    QMessageBox box(window);
    box.setText("Discard draft?");
    box.setInformativeText("The note has changes that are not saved.");
    box.setStandardButtons(QMessageBox::Discard | QMessageBox::Cancel);
    box.exec();
    \endcode

    \section1 Group Boxes

    A QGroupBox is a section: its title in the accent color over an outlined card, or over a line if it is flat. The
    check box of a checkable one is a Material check box. It needs no property.

    \image material3/group-boxes.png A group box of two check boxes, and a flat checkable group box with a switch

    \section1 The Pictures

    The pictures on this page come from the real widgets. The \c render_material program of the examples repository
    (\c widgets/render_material.cpp) builds each of them in the light scheme of a violet seed on the offscreen
    platform, and paints it with QWidget::render(). Run it again after changing how the style draws, and commit the
    result:

    \badcode
    render_material doc/images
    \endcode

    \sa QMaterialStyle, {Using Nt Widgets}, {Nt on Android}
*/
