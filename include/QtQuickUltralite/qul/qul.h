// MIT License - see LICENSE
#pragma once

#include <qul/global.h>

/*!
    \module NtQuickUltralite
    \title Nt Quick Ultralite C++ Classes
    \brief The C++ API of Qt Quick Ultralite (Qt for MCUs), for QML applications on microcontrollers.
    \cmaketarget Nt::QuickUltralite

    Nt Quick Ultralite runs QML that \c ntqmltocpp compiled to C++, in plain C++17 with no Nt Core underneath.
    Qul::Application shows the compiled root item and updates it; Qul::Property, Qul::ListModel, Qul::Singleton
    and Qul::EventQueue connect C++ to QML; and a port to a board implements Qul::Platform::PlatformContext.
    The headless platform in Qul::Platform::Headless runs the engine without a display, for tests.
*/

/*!
    \namespace Qul
    \brief The Qul namespace holds the API of Nt Quick Ultralite that applications use.

    \differences
    Nt implements a subset of the Qt Quick Ultralite API, and draws everything with a software engine.
    \enddifferences
*/

namespace Qul {

/*!
    Sets up the board, such as its clocks, memories and display controller, by calling
    Platform::PlatformContext::initializeHardware(). Call it first.

    \sa initPlatform()
*/
void initHardware();
/*!
    Sets up Nt Quick Ultralite on the platform by calling Platform::PlatformContext::initializePlatform(). Call it
    after initHardware() and before making an Application.
*/
void initPlatform();

} // namespace Qul
