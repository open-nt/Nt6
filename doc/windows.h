// MIT License - see LICENSE
//
// Page about the Windows port for the NDoc documentation. This file holds only a
// documentation comment and is not part of the library.

/*!
    \page nt-windows.html
    \title Nt on Windows
    \ingroup platforms
    \brief Building Qt 6 Widgets applications for Windows 11.

    Nt GUI has a \c windows platform: Win32 windows that the raster paint engine draws into, aware of the DPI of
    each monitor.

    The port is at its first stage. It is cross built with MinGW-w64 from Linux and has been run on Windows 11 (build
    26100) and under Wine 10. There is no MSVC build, no package or installer, and no continuous integration for it.

    \section1 What is built

    Nt Core, GUI, Widgets, Svg, Svg Widgets, Xml, Concurrent, Test, Network and WebSockets. The other libraries
    are left out of the default build and of the installation. Of these ten, Core, Widgets, Network and WebSockets
    are covered by the tests in \c tests/windows; the other test suites of Nt have not been run on Windows.

    \section1 Building

    On Ubuntu or Debian, install \c g++-mingw-w64-x86-64-posix (the variant with POSIX threads), then:

    \code
    cmake -S Nt -B build-windows -DCMAKE_TOOLCHAIN_FILE=$PWD/Nt/cmake/nt-mingw-w64.toolchain.cmake
    cmake --build build-windows
    \endcode

    The toolchain file takes \c NT_MINGW_ROOT for a toolchain that is not under \c /usr. Programs are linked
    statically, so they need no DLLs beside them. FreeType, which draws the text, is built from source: CMake
    downloads it, or takes the directory that \c NT_FREETYPE_SOURCE_DIR names.

    An application adds Nt with \c add_subdirectory() and links \c Qt6::Widgets:

    \code
    add_subdirectory(Nt nt)
    add_executable(app WIN32 main.cpp)
    target_link_libraries(app PRIVATE Qt6::Widgets)
    \endcode

    Or install Nt to a directory of its own with \c{cmake --install build-windows --prefix <dir>}, and find it from the
    cross build of the application with \c{find_package(Nt6)}, with that directory in \c CMAKE_FIND_ROOT_PATH and
    \c NT_HOST_TOOLS_DIR naming the directory with an \c ntmoc and \c ntrcc for the build machine. The targets have
    their Qt names there too, such as \c Qt6::Widgets.

    \section1 The application manifest

    Every program that links Nt Core gets \c cmake/windows/nt.manifest. It makes UTF-8 the code page of the
    program, which the file functions of Nt Core rely on, and asks for per-monitor DPI awareness and long paths.
    A program with a manifest of its own has to keep these settings.

    \section1 The Style

    The default style on Windows is \l{Fluent (windows11)}, the look of Windows 11: rounded controls, the accent that
    the user chose, light and dark themes, and Segoe UI. \c{-style Fusion} gives the style of Linux.

    \section1 The GUI

    The platform has top-level and child windows, window flags and states, full screen, icons, mouse, wheel and
    keyboard input, cursor shapes, several monitors with their own scale factors, the light or dark color scheme
    with a matching title bar, and a clipboard for text, images, HTML and lists of files. Timers keep running while a
    window is moved or resized. Windows places a window that the application has not moved, and a dialog goes over the
    middle of its owner.

    The state of a window follows the user: minimizing, maximizing and restoring with the title bar change
    QWidget::windowState() and send QEvent::WindowStateChange. The minimum and maximum size of a window hold while the
    user resizes it, a window of a fixed size has no sizing border and no maximize button, and window flags that
    name the buttons of the title bar are followed. QWidget::setWindowOpacity() blends the window. A modal window
    disables the windows it blocks, so that a click on them does not bring them in front of it.
    QWidget::frameGeometry() includes the frame of Windows, and QWidget::pos() and QWidget::move() are those of the
    frame, so \c{move(0, 0)} puts the title bar at the top of the screen.

    QScreen::grabWindow() and QScreen::refreshRate() work, the double click interval and the cursor flash time are
    those of Windows, and QSystemTrayIcon shows an icon in the notification area, with its tool tip, menu and
    messages. JPEG images are read and written with the Windows Imaging Component and PNG images with a zlib that
    is built into Nt Core. QLocale::system() is the locale of the user, with the formats the user chose.
    Fonts are the files in \c{C:\Windows\Fonts} and in the user's own font folder; \c{sans-serif} is Segoe UI.

    Not there yet:

    \list
    \li OpenGL and Vulkan windows
    \li pen and touch input of their own (Windows sends touch as the mouse)
    \li an input method interface: text that an input method commits arrives, but there is no pre-edit text and
        the candidate window is not placed at the cursor
    \li drag and drop with other programs
    \li the file dialog of Windows (QFileDialog shows its own)
    \li a bridge to UI Automation: the accessibility API (see \l{Accessibility}) works, but no screen reader sees it
    \li Mica, Acrylic and motion in the Fluent style (see \l{Fluent (windows11)})
    \endlist

    Several monitors and changes of DPI have been written from the documentation of Windows and not tried.

    \section1 Differences in Nt Core

    \list
    \li QProcess, QSharedMemory, QSystemSemaphore and QStorageInfo are left out, and
        \c QT_NO_PROCESS and the matching macros are defined.
    \li QFileSystemWatcher polls every path every 200 ms; there is no change notification.
    \li QSocketNotifier watches a socket of Winsock, not a descriptor of the C runtime, and makes the socket
        non-blocking.
    \li QLibrary loads a DLL with \c LoadLibrary(); the load hints are ignored.
    \li QThread::terminate() is not supported.
    \li Named time zones are not read, as Windows has no zoneinfo database. Local time works from 1970.
    \li QFile::moveToTrash() moves the file to the Recycle Bin, and cannot say what its path there is.
    \li QFile::setPermissions() can only change the read-only attribute. QFileInfo::owner() and
        QFileInfo::group() are empty.
    \li QFile::link() needs developer mode or the right to make symbolic links, and QFile::readLink() returns
        the resolved target, not the one that was stored.
    \li QSettings writes INI files, not the registry.
    \li The desktop, documents, music, videos, pictures, downloads, public and templates directories of
        QStandardPaths are the known folders of Windows. The others are under \c{%LOCALAPPDATA%} or are the XDG
        ones below the home directory.
    \endlist

    \section1 Differences in Nt Network

    Nt Network is on Winsock. TCP, UDP, host names, the network interfaces and local sockets are there.

    \list
    \li There is no TLS: the cross build has no OpenSSL, so QSslSocket and \c https: are absent and
        \c QT_NO_SSL is defined.
    \li QLocalServer and QLocalSocket use a socket of the \c AF_UNIX family at a path, as on Linux, and not a
        named pipe as Qt does on Windows: a name without a directory is a file in QDir::tempPath(). The access
        options of QLocalServer do nothing.
    \li The name of a QNetworkInterface is the one Windows gives it, such as \c ethernet_32768, as in Qt. The
        loopback interface has no MTU.
    \li A socket descriptor is the \c SOCKET of Winsock.
    \endlist

    \section1 Testing

    \c tests/windows is a project of its own, with a test of Nt Core, one of Nt Network and Nt WebSockets on the
    loopback interface, and one of the platform, which clicks, types, resizes and uses the clipboard through the
    message queue of Windows. \c check.sh does not run it.
*/
