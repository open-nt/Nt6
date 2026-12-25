// MIT License - see LICENSE
//
// Overview page about Nt Quick for the NDoc documentation. This file holds only a
// documentation comment and is not part of the library.

/*!
    \page nt-quick.html
    \title Using Nt Quick
    \ingroup guides
    \brief How to show QML user interfaces with Nt Quick: items, the scene graph, the QtQuick types and input.

    Nt Quick draws user interfaces written in QML. Items (QQuickItem) form a visual tree inside a
    QQuickWindow; each item gives the scene graph the nodes that draw it, and the window renders them on the GPU
    with QRhi where the platform has OpenGL (Android, eglfs, Wayland and X11) and in software elsewhere, such as on
    linuxfb or when OpenGL cannot start. The \c QtQuick module gives QML its visual types.

    \code
    find_package(Nt6 REQUIRED)
    add_executable(app main.cpp)
    target_link_libraries(app PRIVATE Nt::Quick)
    \endcode

    \section1 Showing a Document

    QQuickView loads a document whose root object is an item and shows it:

    \code
    #include <QtGui/QGuiApplication>
    #include <QtQuick/QQuickView>

    int main(int argc, char **argv) {
        QGuiApplication app(argc, argv);
        QQuickView view;
        view.setResizeMode(QQuickView::SizeRootObjectToView);
        view.setSource(QUrl::fromLocalFile("main.qml"));
        view.show();
        return app.exec();
    }
    \endcode

    A document whose root is a \c Window, from \c{import QtQuick.Window}, shows itself through
    QQmlApplicationEngine instead:

    \code
    import QtQuick
    import QtQuick.Window

    Window {
        width: 320; height: 200; visible: true
        title: "Counter"
        property int count: 0
        Rectangle {
            anchors.centerIn: parent
            width: 160; height: 48; radius: 8
            color: area.pressed ? Qt.darker("steelblue") : "steelblue"
            Text { anchors.centerIn: parent; text: "Pressed " + count + " times"; color: "white" }
            MouseArea { id: area; anchors.fill: parent; onClicked: count++ }
        }
    }
    \endcode

    \image quick/window.png The window of the document above

    \section1 The QtQuick Types

    \table
    \header \li Types \li Notes
    \row \li \c Item, \c Rectangle, \c Gradient, \c GradientStop, \c Text, \c TextInput, \c Image
         \li geometry, implicit sizes, z, opacity, clip, rotation and scale, anchors, states and
             transitions; rounded rectangles with borders and gradients; plain text with
             wrapping, eliding, styles and \c lineCount; single-line editing with validators, echo modes
             and selection; images from files, resources and image providers, with fill modes, mirroring and
             \c sourceSize
    \row \li \c TextEdit, \c TextDocument
         \li text of many lines to edit, plain, rich (HTML) or Markdown, in a QTextDocument: the cursor and the
             selection with the keys and the mouse, undo and redo, the clipboard, links (\c linkActivated,
             \c hoveredLink, \c linkAt()), \c wrapMode, the alignments and paddings, \c lineCount and the
             content size, \c positionAt(), \c positionToRectangle(), \c getText(), \c getFormattedText(),
             \c insert(), \c remove() and \c append(); \c textDocument gives C++ the QTextDocument, which a
             QTextCursor edits with formats, lists and tables and a QSyntaxHighlighter colors, and loads and saves
             a file with \c source and \c save()
    \row \li \c BorderImage, \c AnimatedImage
         \li an image cut into nine parts by \c border (\c left, \c top, \c right, \c bottom), whose corners keep
             their size while the edges and the middle fill the item as \c horizontalTileMode and
             \c verticalTileMode say (\c Stretch, \c Repeat or \c Round), with \c status, \c progress,
             \c sourceSize and \c mirror; the frames of an animated GIF or WebP file, each for the time the file
             gives it, with \c playing, \c paused, \c currentFrame, \c frameCount, \c speed and \c frameChanged
    \row \li \c Rotation, \c Scale, \c Translate (in \c Item.transform), \c Flipable
         \li transforms applied in order after the item's own \c scale and \c rotation, a rotation about the x or
             y axis seen in perspective (\c axis, \c origin, \c angle, \c distanceToPlane); an item with a
             \c front and a \c back, whose \c side is the one its transform turns towards the viewer, the back
             mirrored so that it reads the right way round
    \row \li \c Shortcut, \c StandardKey
         \li a key sequence (\c{"Ctrl+S"}, a \c StandardKey or a list in \c sequences) that emits
             \c activated in its window, or in every window with \c Qt.ApplicationShortcut; \c enabled,
             \c autoRepeat, \c nativeText, \c portableText and \c activatedAmbiguously
    \row \li \c MouseArea, \c Keys, \c KeyNavigation, \c FocusScope
         \li clicks, double clicks, press and hold, hover, wheel and dragging with \c drag; key handling with
             \c Keys.onPressed and the key-specific handlers, \c forwardTo and arrow-key navigation
    \row \li \c TapHandler, \c DragHandler, \c HoverHandler, \c WheelHandler, \c PinchHandler,
             \c PointHandler, \c PointerDevice, \c EventPoint
         \li pointer handlers declared inside an item: taps, double taps and long presses with
             \c gesturePolicy and \c exclusiveSignals; dragging a target past \c dragThreshold, with the
             \c xAxis and \c yAxis bounds and \c snapMode; hover with \c cursorShape and \c blocking; the
             wheel turned into \c rotation and a \c property of the target; two-finger scaling, rotation and
             moving with the axes' bounds; \c acceptedDevices, \c acceptedButtons, \c acceptedModifiers,
             \c margin and \c grabPermissions. A handler watches the press without taking it, or takes it
             from an item such as a MouseArea, which is canceled unless it keeps its grab
    \row \li \c Column, \c Row, \c Grid, \c Flow, \c Repeater, \c Loader
         \li positioners with spacing and padding; delegates made from numbers, arrays, string lists,
             QAbstractItemModel and objects; components loaded on demand
    \row \li \c State, \c PropertyChanges, \c StateChangeScript, \c ParentChange, \c AnchorChanges,
             \c Transition
         \li states of items and of \c StateGroup, with animated transitions
    \row \li \c NumberAnimation, \c ColorAnimation, \c PropertyAnimation, \c PauseAnimation,
             \c SequentialAnimation, \c ParallelAnimation, \c ScriptAction, \c PropertyAction, \c Behavior,
             \c Easing
         \li animations as values sources (\c{NumberAnimation on x}), in transitions and on their own
    \row \li \c RotationAnimation, \c SmoothedAnimation, \c SpringAnimation, \c FrameAnimation
         \li angles that go round \c Clockwise, \c Counterclockwise or the \c Shortest way, animating
             \c rotation and \c angle in a transition that names no property; movement towards a target at up to
             \c velocity units a second that eases in and out (\c maximumEasingTime, \c reversingMode), and a
             damped spring (\c spring, \c damping, \c mass, \c epsilon, \c modulus, \c velocity), both of which
             keep their speed when a \c Behavior gives them a new target; a callback for each frame with
             \c currentFrame, \c frameTime, \c smoothFrameTime and \c elapsedTime
    \row \li \c FontMetrics, \c TextMetrics, \c FontLoader, \c SystemPalette
         \li the metrics of a font and the size and elided form of a text; fonts loaded from files and
             resources; the colors of the application palette for a color group
    \row \li \c Flickable
         \li a surface larger than the item, moved by dragging, flicking and the wheel: \c contentWidth,
             \c contentHeight, \c contentX, \c contentY, the margins, \c boundsBehavior (it can be dragged
             and flicked past its bounds and comes back), \c flickableDirection, \c interactive, \c moving,
             \c flicking, \c dragging and their signals, \c atYBeginning and the other ends, \c visibleArea,
             \c flick(), \c cancelFlick() and \c returnToBounds(); a drag that starts on a \c MouseArea is taken
             over and is not a click; the speed of a flick comes from the mouse events' timestamps
             (QInputEvent::timestamp()) when they have them, as in Qt
    \row \li \c ListView, \c GridView
         \li views of a model that make delegates only for the entries in or near view (\c cacheBuffer), so a
             list of thousands of entries costs only what it shows; vertical and horizontal lists with
             \c spacing and delegates of any height, grids of \c cellWidth by \c cellHeight that flow left to
             right or top to bottom; \c currentIndex and \c currentItem, \c highlight that follows it, key
             navigation with \c keyNavigationWraps, \c header and \c footer, \c positionViewAtIndex(),
             \c positionViewAtBeginning(), \c positionViewAtEnd(), \c indexAt(), \c itemAtIndex(); the
             attached \c ListView.view, \c ListView.isCurrentItem, \c GridView.view and
             \c GridView.isCurrentItem
    \row \li \c PathView
         \li a model's delegates along a \c Path, spread evenly or as its \c PathPercent elements say, each reading
             the values of the path's \c PathAttribute elements at its place as \c{PathView.<name>}; \c offset,
             \c currentIndex and \c currentItem, \c incrementCurrentIndex() and \c decrementCurrentIndex(),
             \c movementDirection, \c pathItemCount and \c cacheItemCount, \c highlight and \c highlightItem,
             \c preferredHighlightBegin, \c highlightRangeMode and \c highlightMoveDuration; dragging along the path
             (from a delegate, or within \c dragMargin of the path) and flicking, with \c snapMode,
             \c flickDeceleration, \c maximumFlickVelocity, \c interactive, \c moving, \c flicking, \c dragging
             and their signals; \c positionViewAtIndex(), \c indexAt(), \c itemAt(), \c itemAtIndex() and the
             attached \c PathView.view, \c PathView.isCurrentItem and \c PathView.onPath
    \row \li \c TableView, \c TreeView
         \li the cells of a model in rows and columns, made only for the cells in view and one row and column
             around them, and put in a pool to be used again (\c reuseItems, \c TableView.pooled,
             \c TableView.reused); \c rowSpacing, \c columnSpacing, \c columnWidthProvider and
             \c rowHeightProvider (a size of 0 hides the column or row), \c setColumnWidth(), \c setRowHeight(),
             \c explicitColumnWidth(), \c implicitColumnWidth() and the rest, \c forceLayout(); \c syncView and
             \c syncDirection; \c leftColumn, \c rightColumn, \c topRow and \c bottomRow;
             \c positionViewAtCell(), \c positionViewAtRow(), \c positionViewAtColumn() and
             \c positionViewAtIndex(); \c itemAtCell(), \c itemAtIndex(), \c cellAtPosition(),
             \c cellAtIndex(), \c index(), \c modelIndex(), \c isRowLoaded(); a \c selectionModel with
             \c selectionBehavior and \c selectionMode, set by clicks (with Shift and Control) and the arrow,
             Page, Home and End keys, and \c currentRow and \c currentColumn; \c resizableColumns and
             \c resizableRows; \c editTriggers, \c edit(), \c closeEditor() and the attached
             \c TableView.editDelegate and \c TableView.commit. Delegates see \c row, \c column, \c index,
             \c model, the roles and, as required properties, \c current, \c selected and \c editing. The model
             can be a QAbstractItemModel, or a number, an array, a string list or a \c ListModel as one column.
             A \c TreeView shows a tree model as the rows that are expanded: \c expand(), \c collapse(),
             \c toggleExpanded(), \c expandRecursively(), \c collapseRecursively(), \c expandToIndex(),
             \c isExpanded(), \c depth(), \c hasChildren(), \c hasSiblings(), \c rootIndex, the
             \c expanded and \c collapsed signals, Left, Right and Space, and a double click that toggles a
             row; its delegates also get \c treeView, \c isTreeNode, \c expanded, \c hasChildren and
             \c depth
    \row \li \c ListModel, \c ListElement (also from \c QtQml.Models)
         \li a list model written in QML, or filled from scripts with \c append(), \c insert(), \c set(),
             \c setProperty(), \c remove(), \c move(), \c clear() and \c get(); views update the entries
             that change
    \row \li \c DelegateChooser, \c DelegateChoice (\c Qt.labs.models, also from \c QtQml.Models)
         \li the delegate of a \c ListView, \c GridView or \c Repeater chosen for each entry: the first choice whose
             \c roleValue equals the entry's value of the chooser's \c role, and whose \c index, \c row and
             \c column match where they are set, makes the entry's item; a choice that sets none of them is the
             fallback, and an entry with no choice has no item
    \row \li \c ObjectModel, \c DelegateModel, \c Instantiator (also from \c QtQml.Models)
         \li a list of items that a view, a \c Repeater or an \c Instantiator shows as they are, with no
             delegate, each knowing its place in \c ObjectModel.index, and \c append(), \c insert(),
             \c move(), \c remove(), \c clear() and \c get(); a model and its delegate given to a view as
             one object, with \c count; objects made from a delegate for each entry of a model, without a
             visual parent, with \c active, \c count, \c object, \c objectAt(), \c objectAdded and
             \c objectRemoved
    \row \li \c AnimatedSprite, \c SpriteSequence, \c Sprite
         \li animations from sprite sheets: frames of \c frameWidth by \c frameHeight from \c frameX and \c frameY,
             wrapping to the next row, at \c frameRate or every \c frameDuration, with \c reverse, \c loops,
             \c finishBehavior, \c paused, \c currentFrame, \c advance() and \c interpolate (a blend into the next
             frame); a \c SpriteSequence moves between its sprites by the weights of their \c to maps, takes the
             shortest way to \c goalSprite, and \c jumpTo() a sprite at once
    \row \li \c Window (\c QtQuick.Window)
         \li a top-level window declared in QML, with \c onClosing
    \row \li \c IntValidator, \c DoubleValidator, \c RegularExpressionValidator
         \li validators of \c TextInput
    \endtable

    \image quick/types.png A rectangle with a gradient, rotated and translucent items, wrapped text, and a grid filled by a Repeater

    The \c Qt object gains \c Qt.rgba(), \c Qt.hsla(), \c Qt.hsva(), \c Qt.lighter(), \c Qt.darker(),
    \c Qt.alpha(), \c Qt.tint(), \c Qt.colorEqual() and \c Qt.font(); colors read in scripts have their
    \c r, \c g, \c b and \c a, and fonts their fields. Every engine also has the enumerations of the
    \c Qt namespace, such as \c Qt.AlignHCenter and \c Qt.Key_Return.

    \c SmoothedAnimation and \c SpringAnimation move along Nt's own curves: their speeds and settling follow the
    properties, but frame by frame the values differ from Qt's. \c FontMetrics has no bearings (they are 0), and
    its \c tightBoundingRect() and \c TextMetrics.tightBoundingRect are the ordinary bounding rectangles; the
    line positions and \c lineWidth are worked out from the size of the font. \c FontLoader loads local files
    and resources, not URLs on the network. \c SystemPalette does not notice a later change of the application
    palette.

    \section1 Lists

    A \c ListView shows the entries of a model through a delegate. Delegates see the entry's \c index, its
    roles by name, \c modelData and \c model; a delegate that declares \c{required property} names gets
    them set instead. The model can be a number, an array, a string list, a \c ListModel or a
    QAbstractItemModel from C++:

    \code
    import QtQuick

    ListView {
        width: 320; height: 240
        clip: true
        focus: true
        model: ListModel {
            ListElement { name: "Coolant temperature"; level: "Warning" }
            ListElement { name: "Hydraulic pressure"; level: "Caution" }
        }
        highlight: Rectangle { color: "lightsteelblue" }
        delegate: Text {
            required property string name
            required property string level
            width: ListView.view.width; height: 32
            text: level + ": " + name
            font.bold: ListView.isCurrentItem
        }
    }
    \endcode

    \image quick/lists.png A list with its highlight on the current row

    Entries added to or removed from the model appear and go at once; rows inserted above the part in view
    do not move what is shown, except at the top, where new entries show. Setting \c currentIndex scrolls
    the view so that the current item is visible while the highlight follows it. Rows that have not been
    made yet are counted at the average size of those that have, so \c contentHeight is an estimate while
    delegates differ in size.

    \section1 Tables and Trees

    A \c TableView shows the rows and columns of a table model; a \c HorizontalHeaderView with the table as its
    \c syncView shows the model's header data above it, scrolls with it and resizes its columns. With an
    \c ItemSelectionModel, clicks and the arrow keys select cells and move the current one:

    \code
    import QtQuick
    import QtQuick.Controls
    import QtQml.Models

    Item {
        width: 400; height: 240
        HorizontalHeaderView {
            id: header
            syncView: table
            anchors.left: table.left
        }
        TableView {
            id: table
            anchors.fill: parent
            anchors.topMargin: header.height
            clip: true
            columnSpacing: 1; rowSpacing: 1
            model: sensorModel // a QAbstractTableModel from C++
            selectionModel: ItemSelectionModel {}
            delegate: TableViewDelegate {}
        }
    }
    \endcode

    A \c TreeView shows a tree model, such as a QStandardItemModel, as the rows that are expanded, and a
    \c TreeViewDelegate draws each with its indentation and an indicator that expands and collapses it:

    \code
    TreeView {
        anchors.fill: parent
        model: systemsModel
        selectionModel: ItemSelectionModel {}
        delegate: TreeViewDelegate {}
        Component.onCompleted: expandRecursively(-1, 1)
    }
    \endcode

    Column widths and row heights come from \c columnWidthProvider and \c rowHeightProvider when they are set,
    then from \c setColumnWidth() and \c setRowHeight(), then from the largest implicit size of the delegates
    loaded in the column or row. Rows and columns not loaded yet are counted at the average size of those that
    are, so \c contentWidth and \c contentHeight are estimates while the sizes differ. A change of the model's
    rows or columns, or of what a tree has expanded, lays the cells out again; delegates go back to a pool and
    are used again for the cells that come into view. Writing back through \c{model.display} in a delegate is
    not supported: call \c setData() on the model, with \c{TableView.view.index(row, column)}, from
    \c TableView.onCommit of the edit delegate.

    \section1 Layouts

    \c{import QtQuick.Layouts} gives \c RowLayout, \c ColumnLayout, \c GridLayout and \c StackLayout. A
    layout sizes and places its visible children from their implicit sizes and the \c Layout attached
    properties, and takes the sum of their sizes as its own implicit size:

    \code
    import QtQuick
    import QtQuick.Layouts

    RowLayout {
        anchors.fill: parent
        spacing: 8
        Text { text: "Name" }
        TextInput { Layout.fillWidth: true }
        Rectangle { Layout.preferredWidth: 24; Layout.preferredHeight: 24; Layout.alignment: Qt.AlignTop }
    }
    \endcode

    Below, a \c RowLayout above a \c GridLayout, each cell named after the property that sizes it:

    \image quick/layouts.png Cells of a RowLayout and a GridLayout with implicit, filling, preferred, spanning and stretched sizes

    \table
    \header \li Attached property \li Meaning
    \row \li \c Layout.minimumWidth, \c minimumHeight, \c preferredWidth, \c preferredHeight,
             \c maximumWidth, \c maximumHeight
         \li the sizes the layout keeps the item within; a preferred size of -1 uses the implicit size, and a layout
             inside a layout takes the limits that it does not set from its items
    \row \li \c Layout.fillWidth, \c Layout.fillHeight
         \li the item grows to share the room that is left; layouts inside a layout do so without being told
    \row \li \c Layout.alignment
         \li where an item that does not fill its cell sits in it: at the left and centered vertically unless set,
             and mirrored when \c layoutDirection is \c Qt.RightToLeft
    \row \li \c Layout.margins, \c leftMargin, \c topMargin, \c rightMargin, \c bottomMargin
         \li room kept around the item inside its cell
    \row \li \c Layout.row, \c column, \c rowSpan, \c columnSpan
         \li the cells of an item in a \c GridLayout
    \row \li \c Layout.horizontalStretchFactor, \c verticalStretchFactor
         \li how filling items share the room that is left. Without factors they grow in proportion to their
             preferred sizes; with them, only the items that have a factor grow, until they reach their maximum sizes
    \endtable

    A layout inside a layout grows only as far as its items can. A \c RowLayout of buttons in a \c ColumnLayout
    keeps the height of the buttons, and leaves the rest to an item that sets \c Layout.fillHeight. If no item can
    take the room that is left, the cells take it, and the items keep their sizes and are aligned in their cells.

    Sizes follow Qt Quick Layouts to the pixel in most layouts. They can differ by some pixels where stretch factors
    differ among three or more cells, and the implicit size of a layout with \c uniformCellSizes is always that of
    its largest cell times their number.

    A \c StackLayout shows only the child at \c currentIndex, sized to the layout. Layouts lay out at once
    while they are outside a window, and before the next frame inside one.

    \section1 Controls

    \c{import QtQuick.Controls}, or \c{QtQuick.Controls.Basic}, gives the controls. They draw in one light
    look of their own; a control's \c background, \c contentItem and \c indicator can be replaced with
    items of your own.

    \code
    import QtQuick
    import QtQuick.Controls
    import QtQuick.Layouts

    ApplicationWindow {
        width: 360; height: 240; visible: true
        header: ToolBar { Label { text: "Settings"; anchors.centerIn: parent } }
        ColumnLayout {
            anchors.fill: parent; anchors.margins: 12
            Switch { id: wifi; text: "Wi-Fi" }
            Slider { Layout.fillWidth: true; enabled: wifi.checked }
            ComboBox { model: ["Low", "Medium", "High"] }
            Button { text: "Apply"; onClicked: confirm.open() }
        }
        Dialog { id: confirm; title: "Apply?"; standardButtons: Dialog.Ok | Dialog.Cancel; modal: true }
    }
    \endcode

    \image quick/controls.png The settings of the document above: a tool bar, a switch, a slider, a combo box and a button

    \table
    \header \li Types \li Notes
    \row \li \c Button, \c ToolButton, \c RoundButton, \c CheckBox, \c RadioButton, \c Switch,
             \c ButtonGroup
         \li \c clicked, \c pressed, \c checked and \c toggled; tristate check boxes; exclusive groups,
             also through \c ButtonGroup.group
    \row \li \c Slider, \c ProgressBar, \c BusyIndicator, \c SpinBox, \c TextField
         \li value ranges with steps; spin boxes with up and down buttons; text entry with placeholder text
    \row \li \c ComboBox
         \li models of numbers, string lists and arrays of objects, with \c textRole and \c valueRole
    \row \li \c Label, \c Pane, \c Frame, \c GroupBox, \c ToolBar, \c Page, \c TabBar, \c TabButton
         \li containers with padding; a page's header and footer; tabs
    \row \li \c Popup, \c Dialog
         \li shown above the window's items, with \c closePolicy, \c modal and \c dim, and centered in their parent
             or in \c Overlay.overlay with \c anchors.centerIn; dialogs with a title and standard buttons,
             \c accepted and \c rejected
    \row \li \c StackView
         \li \c push(), \c pop(), \c replace() and \c clear() of items, components and URLs, without
             animated transitions
    \row \li \c ApplicationWindow
         \li a window with a menu bar, a header and a footer around its content
    \row \li \c Menu, \c MenuItem, \c MenuSeparator, \c MenuBar, \c MenuBarItem
         \li menus of items, actions and cascading sub-menus, moved through with the arrow keys and opened at a
             point with \c popup(); a menu bar whose titles open their menus
    \row \li \c Action, \c ActionGroup
         \li commands with text, \c enabled and \c checked that buttons (\c action) and menus share; exclusive
             groups, also through \c ActionGroup.group
    \row \li \c ScrollBar, \c ScrollIndicator, \c ScrollView
         \li \c{ScrollBar.vertical} and \c{ScrollBar.horizontal} on any Flickable: the bar follows the content and
             a drag on it moves the content; a scroll view scrolls its child, or the \c ListView it holds, with
             bars of its own
    \row \li \c ItemDelegate, \c CheckDelegate, \c RadioDelegate, \c SwitchDelegate
         \li rows for views, highlighted or not, with their indicator at the right-hand end
    \row \li \c SwipeDelegate
         \li a row dragged aside to reveal the items of \c{swipe.left}, \c{swipe.right} or \c{swipe.behind}, made
             when first revealed; past half way it opens (\c{swipe.complete}, \c completed and \c opened), otherwise
             it falls back; \c{swipe.position}, \c{swipe.enabled}, \c{swipe.open()} and \c{swipe.close()} (with
             \c closed), and \c{SwipeDelegate.pressed} and \c{SwipeDelegate.clicked} on the revealed items
    \row \li \c TextArea
         \li plain text in several lines: Enter starts a new line, the arrow keys, Home, End, Page Up and Page Down
             move by character, word and line, Shift selects; \c wrapMode, \c lineCount, \c length, selections by
             the mouse and the keyboard, \c undo(), \c redo(), \c insert(), \c remove(), \c append(),
             \c getText(), \c selectWord(), the clipboard, \c placeholderText and \c background; in a
             \c ScrollView, or a Flickable through \c{TextArea.flickable}, it takes the width of the view, grows
             with its text and scrolls to keep the cursor in view
    \row \li \c MonthGrid, \c DayOfWeekRow, \c WeekNumberColumn, \c CalendarModel, \c Calendar
         \li the six weeks of a month from the first day of the week of \c locale, with \c pressed, \c released,
             \c clicked and \c pressAndHold giving the date, and \c title; the names of the days; ISO 8601 week
             numbers; the months between \c from and \c to, with \c monthAt(), \c yearAt() and \c indexOf(), for
             a ListView of months. Delegates see \c{model.date}, \c day, \c today, \c weekNumber, \c month and
             \c year, or \c day, \c longName, \c shortName and \c narrowName, or \c weekNumber; months count
             from 0 (\c{Calendar.January}), and \c{Qt.locale("de_DE")} gives a locale
    \row \li \c HorizontalHeaderView, \c VerticalHeaderView, \c HorizontalHeaderViewDelegate,
             \c VerticalHeaderViewDelegate
         \li headers of a \c TableView that follow its \c syncView in one direction and show the header data of
             its model, or a model of their own (an array runs along a horizontal header), with \c textRole;
             dragging the edge of a section resizes the sync view's column or row
    \row \li \c TableViewDelegate, \c TreeViewDelegate
         \li cells that show the display role of their model, highlighted when selected and framed when
             current; tree cells indented by \c depth times \c indentation after \c leftMargin, with an
             indicator, shown for rows with children, that a click expands and collapses
    \row \li \c RangeSlider, \c Dial, \c Tumbler, \c DelayButton, \c ToolSeparator
         \li a range with two handles that keep their order (\c first and \c second); a knob turned round, or
             dragged in a line, between \c startAngle and \c endAngle; a wheel of the entries of a number or a
             list; a button held down for \c delay milliseconds before it acts
    \row \li \c ToolTip, \c Drawer
         \li \c{ToolTip.text} and \c{ToolTip.visible} on any item, sharing one tool tip, with \c delay and
             \c timeout; a modal panel from an edge of the window that a drag from that edge pulls open
    \row \li \c Container, \c SwipeView, \c PageIndicator, \c DialogButtonBox, \c SplitView
         \li items with one current, also made by a \c Repeater; pages changed by a swipe, with
             \c{SwipeView.index} and \c{SwipeView.isCurrentItem}; dots for pages; standard buttons and buttons of
             your own with \c{DialogButtonBox.buttonRole}; items side by side with handles between them that
             resize them, sized by \c{SplitView.preferredWidth}, the minimum and maximum, and \c fillWidth
    \endtable

    \image quick/controls-buttons.png Buttons, check boxes, radio buttons, switches and a delay button, in their states
    \image quick/controls-ranges.png Sliders, a progress bar, a spin box, text fields, a combo box, a dial and a tumbler
    \image quick/containers.png A tab bar over a swipe view with its page indicator, a group box and a split view

    Menus, a list of delegates with a scroll bar, and a drawer:

    \code
    import QtQuick
    import QtQuick.Controls

    Item {
        width: 400; height: 300
        MenuBar {
            width: parent.width
            Menu {
                title: "File"
                Action { text: "Open"; onTriggered: drawer.open() }
                Menu { title: "Recent"; MenuItem { text: "route.gpx" } }
            }
        }
        ListView {
            y: 40; width: parent.width; height: parent.height - 40
            model: 50
            delegate: ItemDelegate { text: "Waypoint " + index; width: ListView.view.width }
            ScrollBar.vertical: ScrollBar {}
        }
        Drawer { id: drawer; width: 160 }
    }
    \endcode

    \image quick/menus.png The menu bar with the File menu open above the list
    \image quick/drawer.png A drawer open over the list, which is dimmed

    \section1 Shapes and Canvas

    \c{import QtQuick.Shapes} gives \c Shape, which draws vector paths: lines, arcs and curves filled with
    colours or gradients and stroked with pens. Each \c ShapePath is one path with its own fill and stroke,
    built from the path elements of \c QtQuick:

    \code
    import QtQuick
    import QtQuick.Shapes

    Shape {
        width: 200; height: 200
        antialiasing: true
        ShapePath {
            strokeColor: "#ff6b3d"; strokeWidth: 8; capStyle: ShapePath.RoundCap
            fillColor: "transparent"
            PathAngleArc { centerX: 100; centerY: 100; radiusX: 80; radiusY: 80; startAngle: 135; sweepAngle: 200 }
        }
        ShapePath {
            fillGradient: LinearGradient {
                x1: 60; y1: 0; x2: 140; y2: 0
                GradientStop { position: 0; color: "steelblue" }
                GradientStop { position: 1; color: "navy" }
            }
            PathSvg { path: "M 100 40 L 140 160 L 100 130 L 60 160 Z" }
        }
    }
    \endcode

    \table
    \header \li Types \li Notes
    \row \li \c Shape
         \li \c ShapePath children, \c boundingRect, \c containsMode (\c FillContains tests the fill),
             \c fillMode with \c horizontalAlignment and \c verticalAlignment to fit the paths to the item,
             \c status
    \row \li \c ShapePath
         \li \c fillColor, \c fillGradient, \c fillRule, \c strokeColor, \c strokeWidth (negative for no
             stroke), \c strokeStyle with \c dashPattern and \c dashOffset, \c capStyle, \c joinStyle,
             \c miterLimit, \c scale
    \row \li \c LinearGradient, \c RadialGradient, \c ConicalGradient
         \li gradients in the coordinates of the shape, with \c GradientStop children and \c spread
    \row \li \c Path, \c PathMove, \c PathLine, \c PathQuad, \c PathCubic, \c PathArc, \c PathAngleArc,
             \c PathCurve, \c PathSvg, \c PathPolyline, \c PathMultiline, \c PathRectangle, \c PathText,
             \c PathAttribute, \c PathPercent (\c QtQuick)
         \li absolute and relative coordinates; elliptical arcs with \c direction, \c useLargeArc and
             \c xAxisRotation; Catmull-Rom splines through \c PathCurve points; SVG path data with every
             command; rounded and bevelled rectangles; text outlines; \c Path.pointAtPercent()
    \endtable

    \c Canvas draws with the HTML canvas API from scripts, typically in its \c onPaint handler. What it draws
    stays until it is cleared, so a scale or a background can be painted once and left; \c requestPaint()
    paints again:

    \code
    Canvas {
        width: 200; height: 200
        onPaint: {
            var ctx = getContext("2d")
            ctx.translate(width / 2, height / 2)
            ctx.strokeStyle = "white"
            for (var i = 0; i < 12; ++i) {
                ctx.rotate(Math.PI / 6)
                ctx.beginPath(); ctx.moveTo(70, 0); ctx.lineTo(90, 0); ctx.stroke()
            }
        }
    }
    \endcode

    The context has the state stack (\c save(), \c restore(), \c reset()), transformations, paths with
    \c arc(), \c arcTo(), \c bezierCurveTo(), \c quadraticCurveTo(), \c rect(), \c roundedRect(),
    \c ellipse() and \c text(), \c fill(), \c stroke(), \c clip() and \c isPointInPath(), rectangles,
    \c fillText(), \c strokeText() and \c measureText() with \c font, \c textAlign and \c textBaseline,
    linear, radial and conical gradients, image patterns, line dashes, \c globalAlpha,
    \c globalCompositeOperation, shadows with blur, \c drawImage() from URLs, \c Image items and other
    canvases, and \c getImageData(), \c putImageData() and \c createImageData(). The canvas has
    \c loadImage(), \c toDataURL(), \c save() and \c requestAnimationFrame().

    Differences from Qt: shapes are drawn with QPainter whatever \c preferredRendererType asks, and \c rendererType is
    \c Shape.SoftwareRenderer; they are smooth when the item's \c antialiasing is set or the curve renderer is
    asked for. \c asynchronous, \c pathHints and \c fillItem are accepted and ignored. A radial gradient's
    focal radius is drawn by moving the stops out to it. A canvas draws into an image whatever its
    \c renderTarget and \c renderStrategy; \c loadImage() reads files and resources at once; image data is an
    object with \c width, \c height and a \c data array; a pattern of a colour and a brush style fills with the
    plain colour; composite operations apply where the shape is drawn, as with QPainter.

    \section1 Dialogs

    \c{import QtQuick.Dialogs} gives the standard dialogs. Each is a plain object, declared anywhere in a window's
    items; \c open() shows it above the window as a modal Dialog of the controls, and \c accepted or \c rejected
    tells what the user chose. \c parentWindow names another window to open in.

    \code
    import QtQuick
    import QtQuick.Controls
    import QtQuick.Dialogs

    ApplicationWindow {
        width: 640; height: 480; visible: true
        Button { text: "Open..."; onClicked: openDialog.open() }
        FileDialog {
            id: openDialog
            title: "Open a route"
            nameFilters: ["Routes (*.gpx *.kml)", "All files (*)"]
            onAccepted: console.log("chose", selectedFile)
        }
        MessageDialog {
            id: unsaved
            text: "The route has been modified."
            informativeText: "Do you want to save your changes?"
            buttons: MessageDialog.Save | MessageDialog.Discard | MessageDialog.Cancel
            onButtonClicked: (button, role) => console.log(button, role)
        }
    }
    \endcode

    \table
    \header \li Type \li Notes
    \row \li \c MessageDialog
         \li \c text, \c informativeText, \c detailedText and \c buttons, the standard buttons; \c buttonClicked
             with the button and its role. Buttons of the accept and yes roles accept, those of the reject and no
             roles reject, and help, apply and reset leave the dialog open
    \row \li \c ColorDialog
         \li \c selectedColor, chosen with hue, saturation and value sliders or typed as text; with
             \c{ColorDialog.ShowAlphaChannel} in \c options, also the alpha
    \row \li \c FontDialog
         \li \c selectedFont, from the families of QFontDatabase, a size and bold and italic; \c currentFont
             while the dialog is open
    \row \li \c FileDialog
         \li \c fileMode \c OpenFile, \c OpenFiles or \c SaveFile; \c currentFolder, \c nameFilters,
             \c defaultSuffix, \c acceptLabel and \c rejectLabel; \c selectedFile and \c selectedFiles
    \row \li \c FolderDialog
         \li \c currentFolder and \c selectedFolder
    \endtable

    \image quick/dialog-message.png A MessageDialog with Save, Discard and Cancel
    \image quick/dialog-file.png A FileDialog that lists routes
    \image quick/dialog-color.png A ColorDialog with hue, saturation and value sliders
    \image quick/dialog-font.png A FontDialog with its list of families and a sample

    The dialogs are drawn with the controls, in the window: there are no native dialogs, and \c flags and
    \c modality other than modal or not have no effect. A file dialog lists local folders only, without
    previews, sidebars or the \c selectedNameFilter object.

    \section1 Timelines

    \c{import QtQuick.Timeline} (also \c{QtQuick.Timeline 1.0}; \c Qt6::QuickTimeline links Nt Quick) animates
    by frame numbers. A \c Timeline holds \c KeyframeGroup objects, each the \c Keyframe values of one property of
    one target; setting \c currentFrame writes the value at that frame to every property, interpolated between
    the keyframes around it with the \c easing of the later one. Before the first keyframe the property moves
    from its own value at \c startFrame; after the last it keeps the last value. A \c TimelineAnimation in
    \c animations runs \c currentFrame from \c startFrame to \c endFrame, or from \c from to \c to, and back again
    with \c pingPong:

    \code
    import QtQuick
    import QtQuick.Timeline

    Rectangle {
        id: badge
        width: 80; height: 80; color: "steelblue"

        Timeline {
            startFrame: 0; endFrame: 1000; enabled: true
            animations: TimelineAnimation { duration: 1500; running: true; loops: Animation.Infinite; pingPong: true }
            KeyframeGroup {
                target: badge; property: "x"
                Keyframe { frame: 500; value: 200; easing.type: Easing.OutQuad }
                Keyframe { frame: 1000; value: 0 }
            }
            KeyframeGroup {
                target: badge; property: "color"
                Keyframe { frame: 1000; value: "orange" }
            }
        }
    }
    \endcode

    An item moved and coloured by two keyframe groups, drawn at five values of \c currentFrame:

    \image quick/timeline.png A square that moves to the right and turns from blue to orange between frames 0 and 1000

    Numbers, colors, points, sizes and rectangles are interpolated; other values change at the keyframe. Setting
    \c enabled to \c false gives the properties back the values they had before the timeline changed them.
    There is no \c keyframeSource (keyframes read from a file) and no \c KeyframeGroup.resetDefaultValue().

    \section1 Effects and layers

    \c{import QtQuick.Effects} (\c Qt6::QuickEffects links Nt Quick) gives \c MultiEffect and
    \c RectangularShadow. A \c MultiEffect draws its \c source item, usually hidden, with any of: brightness,
    contrast, saturation and colorization; a blur (\c blurEnabled, \c blur, \c blurMax, \c blurMultiplier); a
    shadow (\c shadowEnabled, its blur, opacity, color, offsets and scale); and a mask, the alpha of
    \c maskSource, cut at \c maskThresholdMin and \c maskThresholdMax with soft edges by their spreads, or
    inverted. With \c autoPaddingEnabled (the default) a blur or shadow may spread \c blurMax past the item on
    every side, which \c itemRect reports; \c paddingRect sets the padding instead:

    \code
    import QtQuick
    import QtQuick.Effects

    Item {
        Image { id: logo; source: "logo.png"; visible: false }
        MultiEffect {
            source: logo
            anchors.fill: logo
            shadowEnabled: true; shadowBlur: 0.6; shadowVerticalOffset: 4
            saturation: -0.3
        }
        RectangularShadow {
            anchors.fill: card
            radius: card.radius; blur: 16; offset.y: 4; color: "#60000000"
        }
        Rectangle { id: card; x: 120; width: 100; height: 60; radius: 8 }
    }
    \endcode

    \image quick/effects.png An item as it is, and with a shadow, a blur, colorization, no saturation and a round mask

    \c RectangularShadow draws the blurred shadow of a rounded rectangle the size of the item, grown by
    \c spread and moved by \c offset, a \c vector2d (\c{Qt.vector2d()}, \c{"x,y"}, or \c{offset.x} and
    \c{offset.y}).

    \c{layer.enabled: true} paints an item with its children as one image, so that its \c opacity fades the
    whole group; \c{layer.effect} draws that image through an effect, which gets the item in the property that
    \c{layer.samplerName} names, \c source by default:

    \code
    Rectangle {
        width: 80; height: 80; radius: 12; color: "#43a047"
        layer.enabled: true
        layer.effect: MultiEffect { shadowEnabled: true; shadowBlur: 0.6; shadowVerticalOffset: 6 }
    }
    \endcode

    The effects are computed on the CPU, with QPainter and a blur close to a Gaussian whose width follows what Qt
    draws for the same settings; a result is kept while the source and the settings stay the same. A layer is an
    image painted when the item is, so its texture settings (\c format, \c mipmap, \c samples,
    \c textureSize, \c wrapMode, \c textureMirroring) change nothing. There are no \c ShaderEffect,
    \c ShaderEffectSource or custom shaders: \c fragmentShader and \c vertexShader are empty, and the
    \c material of \c RectangularShadow is not used.

    \section1 Particles

    \c{import QtQuick.Particles} (\c Qt6::QuickParticles links Nt Quick) gives particle systems. A
    \c ParticleSystem runs its parts on a frame clock: emitters make particles, affectors change them as they
    move, and painters draw them. Emitters, affectors and painters inside the system join it by themselves; others
    name it in \c system:

    \code
    import QtQuick
    import QtQuick.Particles

    Rectangle {
        width: 360; height: 480; color: "black"
        ParticleSystem {
            anchors.fill: parent
            ImageParticle {
                anchors.fill: parent
                source: "qrc:///particleresources/glowdot.png"
                color: "#ff9030"; colorVariation: 0.2
            }
            Emitter {
                x: 160; y: 440; width: 40; height: 10
                emitRate: 160; lifeSpan: 1600; size: 28; endSize: 6
                velocity: AngleDirection { angle: 270; angleVariation: 15; magnitude: 120 }
            }
            Turbulence { anchors.fill: parent; strength: 40 }
        }
    }
    \endcode

    \image quick/particles.png The flame that the document above draws
    \image quick/particles-stars.png Stars thrown in every direction that fall under a Gravity affector

    \table
    \header \li Types \li Notes
    \row \li \c ParticleSystem, \c ParticleGroup
         \li \c running, \c paused, \c empty, \c start(), \c stop(), \c pause(), \c resume(), \c restart(),
             \c reset(); groups with a \c duration after which their particles move on to another group by the
             weights of \c to; emitters, affectors and painters inside a group follow it
    \row \li \c Emitter, \c TrailEmitter
         \li \c emitRate, \c lifeSpan, \c maximumEmitted, \c startTime (particles from before the start),
             \c size, \c endSize and their variations, \c velocity, \c acceleration, \c velocityFromMovement,
             \c shape, \c group, \c enabled, \c burst(), \c pulse() and \c onEmitParticles; a \c TrailEmitter
             emits from the particles of the group in \c follow, at \c emitRatePerParticle, within
             \c emitWidth by \c emitHeight, with \c onEmitFollowParticles
    \row \li \c PointDirection, \c AngleDirection, \c TargetDirection, \c CumulativeDirection
         \li random velocities and accelerations; the target of \c TargetDirection is in the emitter's
             coordinates, or the centre of \c targetItem
    \row \li \c EllipseShape, \c LineShape, \c MaskShape
         \li where an emitter emits and what an affector covers, filling its item by default
    \row \li \c ImageParticle, \c ItemParticle
         \li images with \c color and the variations of each channel, \c alpha, \c rotation,
             \c rotationVelocity, \c autoRotation, \c xVector and \c yVector, \c colorTable, \c sizeTable and
             \c opacityTable, \c sprites and \c entryEffect (\c Fade, \c Scale or \c None); items made from a
             \c delegate for each particle, faded in and out with \c fade, with \c take(), \c give(),
             \c freeze() and \c unfreeze()
    \row \li \c Affector, \c Age, \c Attractor, \c Friction, \c Gravity, \c Turbulence, \c Wander,
             \c GroupGoal, \c SpriteGoal
         \li affect the particles of their \c groups (all if none) inside their item or \c shape, optionally
             only \c once and only \c whenCollidingWith other groups, with \c onAffected; a plain \c Affector
             hands the particles to \c onAffectParticles, where scripts change them
    \endtable

    The images \c{qrc:///particleresources/fuzzydot.png}, \c glowdot.png, \c star.png and \c noise.png, which
    Qt ships, are drawn by Nt in their likeness. As in Qt, a particle's colour multiplies its image and its
    \c alpha only decides how much of what is behind shows through; \c Fade brings a particle in over the first
    tenth of its life and out over the last quarter.

    The simulation runs on the CPU and the painters draw with QPainter, so a few thousand particles is the
    practical limit. There is no \c CustomParticle (it needs shaders), \c spritesInterpolate does not blend the
    frames of an \c ImageParticle, and \c Turbulence draws its flow from the noise of its own, so the paths differ
    from Qt's though the strength is about the same.

    \section1 Graphs

    \c{import QtGraphs} (\c Qt6::Graphs links Nt Quick) gives the 2D graphs of Qt Graphs: a \c GraphsView with
    its axes, its series and a \c GraphsTheme. Series declared in the view join it; points, bar sets and slices
    declared in a series join the series:

    \code
    import QtQuick
    import QtGraphs

    GraphsView {
        width: 400; height: 300
        theme: GraphsTheme { colorScheme: GraphsTheme.ColorScheme.Dark; theme: GraphsTheme.Theme.BlueSeries }
        axisX: ValueAxis { max: 4; titleText: "Time (s)" }
        axisY: ValueAxis { max: 8; subTickCount: 1 }
        LineSeries {
            XYPoint { x: 0; y: 1 } XYPoint { x: 1; y: 3 } XYPoint { x: 2; y: 2 } XYPoint { x: 4; y: 7 }
        }
        ScatterSeries { id: samples; selectable: true }
        Component.onCompleted: samples.append([Qt.point(1, 5), Qt.point(3, 4)])
    }
    \endcode

    \image graphs/first.png The graph of the document above: a line and two points in the dark scheme

    \table
    \header \li Types \li Notes
    \row \li \c GraphsView
         \li \c axisX, \c axisY, \c theme, the margins, \c plotArea, \c orientation (\c Qt.Horizontal turns bars
             on their side, with the values along the top and the categories down the right), \c clipPlotArea,
             \c panStyle (\c Drag), \c zoomStyle (\c Center, with the wheel), \c zoomAreaEnabled with
             \c zoomAreaDelegate, \c addSeries(), \c insertSeries(), \c removeSeries() and \c hasSeries()
    \row \li \c GraphsTheme, \c GraphsLine
         \li \c colorScheme (\c Automatic follows the desktop), \c theme (\c QtGreen, \c QtGreenNeon,
             \c MixSeries, \c OrangeSeries, \c YellowSeries, \c BlueSeries, \c PurpleSeries, \c GreySeries,
             \c UserDefined), the colours and visibility of the background, the plot area, the grid and the
             labels, \c seriesColors, \c borderColors, \c borderWidth, the fonts, and \c grid, \c axisX and
             \c axisY with their main and sub colours and widths
    \row \li \c ValueAxis, \c BarCategoryAxis, \c DateTimeAxis
         \li \c min, \c max, \c tickInterval (automatic: a round tenth of the range), \c tickAnchor,
             \c subTickCount, \c labelFormat (one printf-style conversion), \c labelDecimals, \c pan, \c zoom;
             the categories of a \c BarCategoryAxis with \c append(), \c insert(), \c remove(), \c replace()
             and \c clear(); dates in UTC with \c labelFormat, and \c tickInterval as the number of parts;
             with the properties of \c AbstractAxis: \c visible, \c lineVisible, \c labelsVisible,
             \c labelsAngle, \c labelDelegate, \c gridVisible, \c subGridVisible, \c color, \c subColor, the
             title, \c alignment and \c textElideMode
    \row \li \c LineSeries, \c SplineSeries, \c ScatterSeries, \c XYPoint
         \li \c color, \c width, \c capStyle, \c selectedColor, \c pointDelegate (with \c pointColor,
             \c pointSelected, \c pointValueX, \c pointValueY, \c pointIndex and the others), \c draggable, the
             selection of points, and \c append(), \c insert(), \c replace(), \c remove(), \c removeMultiple(),
             \c take(), \c find(), \c at() and \c clear() with points, numbers or lists of points
    \row \li \c AreaSeries
         \li the area between \c upperSeries and \c lowerSeries, or down to the bottom of the plot, with
             \c color, \c borderColor, \c borderWidth and their selected forms
    \row \li \c BarSeries, \c BarSet
         \li \c barsType (\c Groups, \c Stacked, \c StackedPercent), \c barWidth, \c seriesColors,
             \c borderColors, the labels (\c labelsVisible, \c labelsFormat with \c @value, \c labelsPosition,
             \c labelsMargin, \c labelsAngle, \c labelsPrecision), \c barDelegate; sets with \c values (numbers,
             or points whose \c x is the index), their colours and the selection of bars
    \row \li \c PieSeries, \c PieSlice
         \li \c pieSize, \c holeSize, \c horizontalPosition, \c verticalPosition, \c startAngle, \c endAngle,
             \c angleSpanVisibleLimit with \c angleSpanLabelVisibility; slices with \c exploded,
             \c explodeDistanceFactor, labels outside on an arm or inside (horizontal, tangential or normal)
    \row \li \c XYModelMapper, \c BarModelMapper, \c PieModelMapper
         \li fill a series from the rows or columns of a model, and follow its changes
    \endtable

    All series have \c name, \c visible, \c opacity, \c valuesMultiplier, \c zValue, their own \c axisX and
    \c axisY, \c hoverable and \c hovered, \c selectable (a click selects a point, a bar or an area, or explodes
    a slice) and \c legendData, and emit \c pressed, \c released, \c clicked and \c doubleClicked. The colours,
    the layout (a band of 60 for the vertical axis and 40 for the horizontal one, ticks of 15, bars with rounded
    corners) and the fonts (the application's) are those that Qt Graphs draws, measured from it.

    \section2 Lines and Points

    A \c LineSeries joins its points with straight lines and a \c SplineSeries with a smooth curve; a
    \c ScatterSeries draws the points, here also with a \c pointDelegate that turns them.

    \image graphs/line-light.png Two line series over a day, in the light scheme
    \image graphs/line-dark.png The same in the dark scheme
    \image graphs/spline-light.png A spline series with its points, in the light scheme
    \image graphs/spline-dark.png The same in the dark scheme
    \image graphs/scatter-light.png Two scatter series, one with squares and one with diamonds, in the light scheme
    \image graphs/scatter-dark.png The same in the dark scheme

    \section2 Areas

    An \c AreaSeries fills the band between two line series, which need not be visible themselves.

    \image graphs/area-light.png An area between two lines, in the light scheme
    \image graphs/area-dark.png The same in the dark scheme

    \section2 Bars

    A \c BarSeries sets the bars of its \c BarSet objects side by side, on top of each other or as parts of a
    hundred by \c barsType, and \c{orientation: Qt.Horizontal} of the view turns them on their side.

    \image graphs/bars-light.png Bars in groups, in the light scheme
    \image graphs/bars-dark.png The same in the dark scheme
    \image graphs/bars-stacked-light.png Stacked bars with labels, in the light scheme
    \image graphs/bars-stacked-dark.png The same in the dark scheme
    \image graphs/bars-percent-light.png Bars stacked to a hundred percent, in the light scheme
    \image graphs/bars-percent-dark.png The same in the dark scheme
    \image graphs/bars-horizontal-light.png Horizontal bars, in the light scheme
    \image graphs/bars-horizontal-dark.png The same in the dark scheme

    \section2 Pies

    A \c PieSeries with \c labelVisible slices, one of them \c exploded, and one with a \c holeSize.

    \image graphs/pie-light.png A pie with labels on arms and a slice pulled out, in the light scheme
    \image graphs/pie-dark.png The same in the dark scheme
    \image graphs/donut-light.png A donut with a text in its middle, in the light scheme
    \image graphs/donut-dark.png The same in the dark scheme

    \section2 Dates

    A \c DateTimeAxis labels its ticks by \c labelFormat, here \c{"d MMM"}.

    \image graphs/dates-light.png A line over four months, in the light scheme
    \image graphs/dates-dark.png The same in the dark scheme

    \section2 Themes

    The series colours of each \c GraphsTheme.theme:

    \image graphs/themes-light.png Five bars in each of the eight themes, in the light scheme
    \image graphs/themes-dark.png The same in the dark scheme

    \section2 Differences from Qt Graphs

    The C++ classes of Qt Graphs are not part of Nt: their names (QLineSeries, QBarSet...) are those of Nt
    Charts, whose widgets draw charts in C++. There is no 3D (\c Bars3D, \c Scatter3D, \c Surface3D), no
    \c LogValueAxis, \c CustomSeries, \c GraphTransition or animations of points, no shadows (\c shadowVisible
    is kept but not drawn), and the \c ColorStyle gradients of the theme are not drawn, as in 2D in Qt.

    \section1 Labs Platform

    \c{import Qt.labs.platform}, of Nt Labs Platform (\c Nt::LabsPlatform, also \c Qt6::LabsPlatform), gives
    QML the menus, system tray icon and dialogs of the desktop. Qt shows those of the platform where it has
    them and those of Qt Widgets where it does not; Nt always shows those of Nt Widgets (QMenu,
    QSystemTrayIcon, QFileDialog, QColorDialog, QFontDialog and QMessageBox), so they take the widget style.
    The application makes a QApplication, as Qt asks for this module:

    \code
    import QtQuick
    import Qt.labs.platform

    Item {
        SystemTrayIcon {
            visible: true
            icon.name: "mail-unread"
            tooltip: "Mail"
            menu: Menu {
                MenuItem { text: "Check now"; shortcut: "Ctrl+R"; onTriggered: mail.check() }
                MenuSeparator {}
                MenuItem { text: "Quit"; onTriggered: Qt.quit() }
            }
            onActivated: (reason) => { if (reason === SystemTrayIcon.Trigger) window.show() }
        }
        FileDialog {
            id: open
            nameFilters: ["Text files (*.txt *.md)", "All files (*)"]
            onAccepted: editor.load(file)
        }
    }
    \endcode

    \table
    \header \li Types \li Notes
    \row \li \c Menu, \c MenuItem, \c MenuSeparator
         \li \c title, \c items, submenus (a \c Menu in a \c Menu), \c enabled, \c visible, \c font, \c icon
             (\c name from the icon theme, \c source, \c mask), \c minimumWidth, \c addItem(),
             \c insertItem(), \c removeItem(), \c addMenu(), \c insertMenu(), \c removeMenu(), \c clear(),
             \c open() at the mouse or at the top left corner of an item, \c close(), \c aboutToShow and
             \c aboutToHide; items with \c text, \c shortcut (a key sequence or a standard key), \c checkable,
             \c checked, \c toggle(), \c role, \c group, \c triggered and \c hovered
    \row \li \c MenuItemGroup
         \li \c items, \c exclusive, \c checkedItem, \c enabled and \c visible (which apply to the items),
             \c addItem(), \c removeItem(), \c clear(), \c triggered(item) and \c hovered(item)
    \row \li \c MenuBar
         \li \c menus, \c window and the methods; kept, but not shown (see below)
    \row \li \c SystemTrayIcon
         \li \c visible, \c icon, \c tooltip, \c menu, \c available, \c supportsMessages, \c geometry,
             \c show(), \c hide(), \c showMessage(), \c activated(reason) and \c messageClicked, through the
             StatusNotifierItem of QSystemTrayIcon
    \row \li \c FileDialog, \c FolderDialog, \c ColorDialog, \c FontDialog, \c MessageDialog
         \li the \c Dialog base (\c title, \c visible, \c modality, \c parentWindow, \c result, \c open(),
             \c close(), \c accept(), \c reject(), \c done(), \c accepted and \c rejected); \c file, \c files,
             \c currentFile, \c folder, \c fileMode, \c nameFilters, \c selectedNameFilter (\c index, \c name,
             \c extensions), \c defaultSuffix, the labels and \c options of the file dialogs; \c color and
             \c currentColor; \c font and \c currentFont; \c text, \c informativeText, \c detailedText,
             \c buttons, \c clicked(button) and a signal for each button (\c okClicked, \c yesClicked...).
             A message button of the accept or yes role accepts (\c result \c Accepted), one of the reject or
             no role rejects (\c Rejected), and the others only close, with the button as the \c result
    \row \li \c StandardPaths
         \li the singleton, with \c writableLocation(), \c standardLocations(), \c locate(), \c locateAll(),
             \c findExecutable(), \c displayName() and \c setTestModeEnabled(), giving URLs
    \endtable

    A dialog opens without blocking. Without a QApplication the types keep their state but show nothing. A
    \c MenuBar is shown nowhere: Qt shows it only where the platform has a menu bar of its own (macOS, or a
    desktop with a global menu bar over D-Bus), and Nt has neither. \c Menu.type \c EditMenu does not add cut,
    copy and paste. The dialogs and \c StandardPaths of this module are deprecated in Qt; QtQuick.Dialogs and
    QtCore have their successors.

    \section1 Quick in Widgets

    QQuickWidget, of Nt Quick Widgets (\c Nt::QuickWidgets, also \c Qt6::QuickWidgets), shows a document among
    widgets: in a layout, a splitter or a dock, with the widget's size, focus and events:

    \code
    #include <QtQuickWidgets/QQuickWidget>

    auto *gauge = new QQuickWidget(QUrl(QStringLiteral("qrc:/Gauge.qml")));
    gauge->setResizeMode(QQuickWidget::SizeRootObjectToView);
    layout->addWidget(gauge);
    \endcode

    The scene is drawn in software into an image that the widget paints each time the scene changes.

    \section1 Items in C++

    Subclass QQuickPaintedItem to draw an item with QPainter, or QQuickItem to give the scene graph nodes
    of your own in updatePaintNode(): QSGSimpleRectNode, QSGSimpleTextureNode and QSGGeometryNode with the
    flat, vertex-color and texture materials. Register the type with qmlRegisterType() to use it in
    documents. QQuickWindow::grabWindow() renders the window into an image, also offscreen, which suits
    tests.

    QQuickItem::grabToImage() paints one item and its children into a QQuickItemGrabResult when control returns
    to the event loop; from QML, \c{item.grabToImage(function(result) { ... }, Qt.size(64, 64))} hands the
    result to a function. Its \c url, of the form \c{itemgrabber:#1}, is the source of an Image for as long as
    the result lives.

    \section1 Image providers

    An Image whose source is \c{image://<provider>/<id>} asks the provider added to the engine under that name
    with QQmlEngine::addImageProvider() for the picture of \c{<id>}. A QQuickImageProvider returns a QImage, a
    QPixmap or a QQuickTextureFactory at once, on a thread of the global QThreadPool when the Image sets
    \c asynchronous or the provider has QQmlImageProviderBase::ForceAsynchronousImageLoading. A
    QQuickAsyncImageProvider returns a QQuickImageResponse that finishes later, while the Image shows the
    \c Loading status:

    \code
    class ColorProvider : public QQuickImageProvider {
    public:
        ColorProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}
        QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override {
            QImage image(requestedSize.isValid() ? requestedSize : QSize(32, 32), QImage::Format_ARGB32);
            image.fill(QColor(id));
            if (size)
                *size = QSize(32, 32);
            return image;
        }
    };

    engine.addImageProvider(QStringLiteral("colors"), new ColorProvider);
    \endcode

    \code
    Image { source: "image://colors/orange"; sourceSize: Qt.size(16, 16) }
    \endcode

    QQuickStyle names the style of the controls, from QQuickStyle::setStyle(), the \c{-style} argument or
    \c QT_QUICK_CONTROLS_STYLE; Nt draws every style in the built-in Basic look.

    \section1 Rendering

    Where the platform has OpenGL (Android, eglfs, Wayland and X11), the window draws on the GPU with QRhi and its
    OpenGLES2 backend, on OpenGL ES 3.0 or OpenGL 3.3, presenting through a QRhiSwapChain (QQuickWindow::rhi() and
    QQuickWindow::swapChain() give them). The renderer walks the node tree each frame in paint order:

    \list
    \li Rectangles, images and geometry with the flat, vertex-color and texture materials become triangles in
        one vertex buffer, drawn with one pipeline; nodes that follow each other with the same texture and clip
        are one draw call.
    \li Clips that are rectangles of the window are scissor rectangles.
    \li What items paint with QPainter, such as \c Text, \c Rectangle with a radius, border or gradient, and
        \c Image, is rasterized into a texture that is kept while the item does not change and is drawn with the
        same scale and rotation: fading such an item, or moving or scrolling it by whole pixels, draws the
        texture again without painting it. A plain \c Rectangle is a solid quad.
    \li Painted items that do not say where they paint (shapes, canvases, effects, particles), clips that are not
        rectangles of the window and geometry drawn as lines or points are painted with QPainter into pictures of
        the window that are drawn between the other nodes, in their order.
    \endlist

    Elsewhere, and when OpenGL cannot start, the renderer draws with QPainter into the window's backing store. Set
    \c QT_QUICK_BACKEND to \c software, or call QQuickWindow::setGraphicsApi() with
    QSGRendererInterface::Software, to draw in software, as on a board with no GPU; set \c QSG_RHI_BACKEND to
    \c opengl to draw on the GPU on another platform, such as \c offscreen. On Zephyr and on linuxfb, Nt Quick
    draws in software.

    \section1 Examples

    The \l{https://github.com/open-nt/nt6-examples/tree/main/quick}{quick} folder of the examples repository has
    \c quick_gallery, a window of controls, \c quick_graphs, live graphs, and \c quick_effects, particles, a
    timeline and effects. The pictures on this page are drawn by \c render_quick, also there, from one QML document
    each: \c{render_quick doc/images} in a checkout of Nt draws them again.

    \section1 Not Yet Supported

    The \c Shear and \c Matrix4x4 transforms; shortcuts of more than one key (\c{"Ctrl+K, Ctrl+C"}), as Nt key
    sequences have one key; \c .sci files for \c BorderImage, which repeats its tiles from the left and the top;
    a \c PathView flick slows down by ten times \c flickDeceleration pixels per second each second, and its
    \c preferredHighlightEnd and \c ApplyRange are read as \c preferredHighlightBegin and
    \c StrictlyEnforceRange when the current index changes, without keeping the range while dragging; the groups and
    \c Package delegates of \c DelegateModel and objects made asynchronously by
    \c Instantiator; the \c section, \c snapMode,
    \c highlightRangeMode and \c add, \c remove and \c displaced transitions of the views, delegate reuse in
    \c ListView and \c GridView, moving rows and columns of \c TableView (\c moveColumn(), \c movableColumns),
    \c animate (positioning is immediate), \c delegateModelAccess, the built-in editor of \c TableViewDelegate,
    nested lists in \c ListElement, writing back through \c{model.role} in a delegate and objects from
    \c ListModel.get() that write back; styles of Qt Quick Controls other than its built-in look, native dialogs of QtQuick.Dialogs; the \c transition of \c SwipeDelegate (a swipe settles at once);
    rich text, tab characters, an input method's text being composed and \c tabStopDistance in \c TextArea; the
    \c source models of the calendar controls, which can be read but not replaced; DelegateChooser in an
    \c Instantiator, and views making their items again when a choice changes, delegates of \c Menu and \c Tumbler (a tumbler shows the text of its entries), the \c handle and
    \c saveState() of \c SplitView, \c contentModel of \c Container, animated openings of drawers, swipe views and
    tool tips, and action shortcuts bound to keys; \c LayoutMirroring; the \c textFormat \c StyledText of \c TextEdit, which reads as \c RichText, and its \c renderType; shader effects (\c ShaderEffect, \c ShaderEffectSource, \c CustomParticle); the WebGL
    contexts of \c Canvas; \c PinchArea, \c MultiPointTouchArea and the native gestures of touchpads; the threaded
    render loop and Vulkan, Metal or Direct3D; \c Image loading from the network; transitions animating
    the positioners' \c add, \c move and \c populate. The renderer does not batch geometry: it draws
    node by node.
*/
