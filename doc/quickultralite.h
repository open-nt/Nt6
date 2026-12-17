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
    \c zephyr,display and reads touch from its \c zephyr,touch input device. The headless platform draws into memory,
    for tests and for screenshots of an application on the host.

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
    driver keeps no frame buffers of its own beside the engine's:

    \badcode
    west build -b mimxrt1170_evk@B/mimxrt1176/cm7 tests/qul/zephyr -- -DSHIELD=rk055hdmipi4ma0
    \endcode

    The same test application runs in emulation on \c native_sim, on a dummy display:

    \badcode
    west build -b native_sim/native/64 tests/qul/zephyr && ./build/zephyr/zephyr.exe
    \endcode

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
