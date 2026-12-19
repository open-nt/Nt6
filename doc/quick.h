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
    QQuickWindow; each item gives the scene graph the nodes that draw it, and the window renders them with
    OpenGL ES where the platform has it (eglfs, Wayland and X11) and in software elsewhere, such as on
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

    \section1 The QtQuick Types

    \table
    \header \li Types \li Notes
    \row \li \c Item, \c Rectangle, \c Gradient, \c GradientStop, \c Text, \c TextInput, \c Image
         \li geometry, implicit sizes, z, opacity, clip, rotation and scale, anchors, states and
             transitions; rounded rectangles with borders and gradients; plain text with
             wrapping, eliding, styles and \c lineCount; single-line editing with validators, echo modes
             and selection; images from files and resources, with fill modes, mirroring and \c sourceSize
    \row \li \c MouseArea, \c Keys, \c KeyNavigation, \c FocusScope
         \li clicks, double clicks, press and hold, hover, wheel and dragging with \c drag; key handling with
             \c Keys.onPressed and the key-specific handlers, \c forwardTo and arrow-key navigation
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
    \row \li \c Window (\c QtQuick.Window)
         \li a top-level window declared in QML, with \c onClosing
    \row \li \c IntValidator, \c DoubleValidator, \c RegularExpressionValidator
         \li validators of \c TextInput
    \endtable

    The \c Qt object gains \c Qt.rgba(), \c Qt.hsla(), \c Qt.hsva(), \c Qt.lighter(), \c Qt.darker(),
    \c Qt.alpha(), \c Qt.tint(), \c Qt.colorEqual() and \c Qt.font(); colors read in scripts have their
    \c r, \c g, \c b and \c a, and fonts their fields. Every engine also has the enumerations of the
    \c Qt namespace, such as \c Qt.AlignHCenter and \c Qt.Key_Return.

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

    \table
    \header \li Attached property \li Meaning
    \row \li \c Layout.minimumWidth, \c minimumHeight, \c preferredWidth, \c preferredHeight,
             \c maximumWidth, \c maximumHeight
         \li the sizes the layout keeps the item within; a preferred size of -1 uses the implicit size
    \row \li \c Layout.fillWidth, \c Layout.fillHeight
         \li the item grows to share the room that is left, by its stretch factor
    \row \li \c Layout.alignment
         \li where an item that does not fill its cell sits in it
    \row \li \c Layout.margins, \c leftMargin, \c topMargin, \c rightMargin, \c bottomMargin
         \li room kept around the item inside its cell
    \row \li \c Layout.row, \c column, \c rowSpan, \c columnSpan
         \li the cells of an item in a \c GridLayout
    \row \li \c Layout.horizontalStretchFactor, \c verticalStretchFactor
         \li how filling items share the room that is left
    \endtable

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
         \li shown above the window's items, with \c closePolicy, \c modal and \c dim; dialogs with a title
             and standard buttons, \c accepted and \c rejected
    \row \li \c StackView
         \li \c push(), \c pop(), \c replace() and \c clear() of items, components and URLs, without
             animated transitions
    \row \li \c ApplicationWindow
         \li a window with a menu bar, a header and a footer around its content
    \endtable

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

    \section1 Items in C++

    Subclass QQuickPaintedItem to draw an item with QPainter, or QQuickItem to give the scene graph nodes
    of your own in updatePaintNode(): QSGSimpleRectNode, QSGSimpleTextureNode and QSGGeometryNode with the
    flat, vertex-color and texture materials. Register the type with qmlRegisterType() to use it in
    documents. QQuickWindow::grabWindow() renders the window into an image, also offscreen, which suits
    tests.

    \section1 Rendering

    The renderer walks the node tree each frame and draws with QPainter, onto an OpenGL paint device when
    the window has an OpenGL ES context and into the window's backing store otherwise. Set
    \c QT_QUICK_BACKEND to \c software, or call QQuickWindow::setGraphicsApi(), to draw in software. On
    Zephyr and on linuxfb, Nt Quick draws in software.

    \section1 Not Yet Supported

    Flickable, ListView, GridView, PathView and the models of QtQml.Models; styles of Qt Quick Controls other than its built-in look, and the controls \c Menu, \c Drawer,
    \c ToolTip, \c ScrollView, \c ScrollBar, \c SwipeView, \c Dial, \c RangeSlider, \c Tumbler, \c TextArea
    and \c SplitView; \c LayoutMirroring; TextEdit and rich text; shader effects, layers and particles; the WebGL
    contexts of \c Canvas; multi-point touch handlers (\c TapHandler, \c DragHandler, \c PinchArea); the threaded
    render loop and Vulkan, Metal or Direct3D; \c Image loading from the network; transitions animating
    the positioners' \c add, \c move and \c populate. The renderer does not batch geometry: it draws
    node by node.
*/
