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

    Flickable, ListView, GridView, PathView and the models of QtQml.Models; Qt Quick Layouts and Qt Quick
    Controls (to follow); TextEdit and rich text; shader effects, layers, particles, shapes and
    \c Canvas; multi-point touch handlers (\c TapHandler, \c DragHandler, \c PinchArea); the threaded
    render loop and Vulkan, Metal or Direct3D; \c Image loading from the network; transitions animating
    the positioners' \c add, \c move and \c populate. The renderer does not batch geometry: it draws
    node by node.
*/
