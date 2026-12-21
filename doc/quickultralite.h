// MIT License - see LICENSE
//
// Page about Nt Quick Ultralite for the NDoc documentation. This file holds only a documentation comment and is not
// part of the library.

/*!
    \page nt-quick-ultralite.html
    \title Nt Quick Ultralite
    \ingroup platforms
    \brief QML on microcontrollers, with the API of Qt for MCUs: QML compiled to C++, on Zephyr or on the host.

    Nt Quick Ultralite is the counterpart of Qt Quick Ultralite, the runtime of Qt for MCUs. The QML of an
    application is compiled ahead of time to C++ classes by \c ntqmltocpp, and those classes run on a small engine
    that needs only the C++17 library: no Nt Core, no threads and no JavaScript engine. Code that targets Qt for MCUs
    uses the same headers (\c{qul/application.h}, \c{qul/property.h} and the others), the same CMake function,
    \c qul_add_target(), and the same platform interface, Qul::Platform::PlatformContext.

    Two platforms come with Nt. The Zephyr platform draws on the display that the devicetree names as
    \c zephyr,display and reads touch from its \c zephyr,touch input device, or from every input device when the
    devicetree chooses none, as Nt GUI on Zephyr does. The headless platform draws into memory, for tests and for
    screenshots of an application on the host.

    Nt has two other ways to show a user interface on the same hardware. \l{Using Nt Quick}{Nt Quick} is the full Qt
    Quick, with the JavaScript engine of Nt Qml and Qt Quick Controls, for processors that run Linux. Nt GUI with Nt
    Widgets also runs on Zephyr (\c CONFIG_NT_GUI, see \l{Nt on Zephyr}), on the same display and touch screen as
    Nt Quick Ultralite, but it needs Nt Core and several megabytes of memory for a large panel. Nt Quick Ultralite is
    the one that fits in the internal memory of a microcontroller.

    \section1 A First Application

    \badcode
    // main.qml
    import QtQuick 2.15

    Rectangle {
        width: 480; height: 272
        color: "#202830"
        property int clicks: 0

        Text {
            anchors.centerIn: parent
            text: "Clicks: " + parent.clicks
            color: "white"
        }
        MouseArea {
            anchors.fill: parent
            onClicked: parent.clicks += 1
        }
    }
    \endcode

    \badcode
    # CMakeLists.txt of a Zephyr application
    cmake_minimum_required(VERSION 3.20.0)
    find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
    project(app)
    qul_add_target(app QML_FILES main.qml GENERATE_ENTRYPOINT)
    \endcode

    \badcode
    # prj.conf
    CONFIG_CPP=y
    CONFIG_STD_CPP17=y
    CONFIG_NT_QUL=y
    \endcode

    \c GENERATE_ENTRYPOINT writes the \c main() that starts the platform and runs the engine. Without it, the
    application writes its own, as Qt for MCUs applications do:

    \code
    #include "main.h"
    #include <qul/application.h>
    #include <qul/qul.h>

    int main()
    {
        Qul::initHardware();
        Qul::initPlatform();
        Qul::Application app;
        static struct ::main item;
        app.setRootItem(&item);
        app.exec();
        return 0;
    }
    \endcode

    \section1 Building

    \c ntqmltocpp reads QML with the parser of Nt Qml and bakes fonts and images with Nt GUI, so it runs on the
    host. A cross build, such as one for Zephyr, runs the one of a native build: build Nt for the host first, and
    name it with \c{-DNT_QMLTOCPP=<path to ntqmltocpp>} when the cross build does not find it. Nt is a Zephyr module
    (see \l{Nt on Zephyr}); with \c CONFIG_NT_QUL set and \c CONFIG_NT not set, the module builds only Nt Quick
    Ultralite, at about 230 KB of code for the test application on the i.MX RT1170.

    \table
    \header \li Kconfig option \li Meaning
    \row \li \c CONFIG_NT_QUL \li Builds Nt Quick Ultralite and its Zephyr platform.
    \row \li \c CONFIG_NT_QUL_FRAMEBUFFERS \li 2 draws into two full frame buffers and shows each in turn
         (the default on the i.MX RT10xx and RT11xx), 1 into one, and 0 draws in strips that are written to the
         display one by one, for displays that hold their own frame memory.
    \row \li \c CONFIG_NT_QUL_PARTIAL_BUFFER_PIXELS \li The number of pixels of a strip when
         \c CONFIG_NT_QUL_FRAMEBUFFERS is 0.
    \endtable

    On the MIMXRT1170-EVKB with the RK055HDMIPI4MA0 panel, set \c CONFIG_MCUX_ELCDIF_FB_NUM=0, so that the display
    driver keeps no frame buffers of its own beside the engine's, and \c CONFIG_MCUX_ELCDIF_START_ON_INIT=y, which is
    off without them: the panel takes its setup commands only while the eLCDIF runs, and the board hangs before
    \c main() otherwise:

    \badcode
    west build -b mimxrt1170_evk@B/mimxrt1176/cm7 --shield rk055hdmipi4ma0 tests/qul/zephyr -d build-qul
    \endcode

    The same test application runs on the emulated Cortex-M55 board of QEMU, where it draws on a display of the
    panel's size held in RAM, is touched through the input subsystem and checks what the display got, as the test of
    Nt GUI on Zephyr does:

    \badcode
    west build -b mps3/corstone300/an547 tests/qul/zephyr -d build-qul
    tests/zephyr/gui/run.sh build-qul 120 "Nt Quick Ultralite on Zephyr"
    \endcode

    \section2 Fonts

    Text is drawn from glyphs that \c ntqmltocpp bakes into the program, at the sizes that the QML gives. They come
    from the fonts that \c qul_add_target() names with \c FONT_FILES and from the project's \c FontFiles, and text
    that names no family takes the first of them, as in Qt for MCUs:

    \badcode
    qul_add_target(app QML_FILES main.qml FONT_FILES fonts/Inter-Regular.ttf GENERATE_ENTRYPOINT)
    \endcode

    Without fonts or \c DEFAULT_FONT_FAMILY, an application built in Nt's source tree, such as one for Zephyr with Nt
    as its module, is baked from the Noto Sans of \c third_party/noto-sans, which Nt GUI also embeds on Zephyr, so
    the program is the same on every build machine. An application built against an installed Nt takes the font of
    the build machine. Font files are read with FreeType: where the Nt that runs \c ntqmltocpp was built without it,
    text is baked from the font that Nt GUI draws without FreeType, and \c FONT_FILES cannot be used.

    \section1 QML

    \c ntqmltocpp compiles these types: Item, Rectangle, Text, StaticText, Image, ColorizedImage, MouseArea, Column,
    Row, Repeater, ListModel, Timer, Connections, State, PropertyChanges, Behavior, NumberAnimation, ColorAnimation,
    PropertyAnimation, PauseAnimation, SequentialAnimation and ParallelAnimation, and components of the
    application's own QML files. Properties are typed, and a function declares the types of its parameters and of
    what it returns, as in Qt for MCUs. A C++ header named with \c INTERFACE_FILES gives QML its singletons,
    models and signals:

    \code
    // counter.h
    #include <qul/property.h>
    #include <qul/signal.h>
    #include <qul/singleton.h>

    struct Counter : Qul::Singleton<Counter>
    {
        Qul::Property<int> value;
        Qul::Signal<void(int total)> reachedTen;
        void add(int step);
    };
    \endcode

    \badcode
    property int fromCpp: Counter.value
    Connections { target: Counter; function onReachedTen(total) { console.log(total) } }
    \endcode

    \differences
    Nt Quick Ultralite is a smaller subset of Qt Quick Ultralite. The engine draws in software and uses no
    accelerator of the chip yet, such as the VGLite and PXP of the i.MX RT1170. There is no Flickable, ListView,
    Loader, Shape or path, and no Qt Quick Controls or text input. Transitions are read and ignored with a warning.
    A rotated rectangle loses its rounded corners. Property aliases are allowed only on the root of a component,
    \c var and list properties, inline components and \c{a[b]} expressions are not supported, and an animation
    animates one property. The Zephyr platform has one layer per screen, and touch reports one point. The headless
    platform has no counterpart in Qt for MCUs.
    \enddifferences

    \sa {Nt on Zephyr}
*/
