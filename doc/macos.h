// MIT License - see LICENSE
//
// Page about the macOS port for the NDoc documentation. This file holds only a documentation comment and is not part
// of the library.

/*!
    \page nt-macos.html
    \title Nt on macOS
    \ingroup platforms
    \brief Building Qt 6 Widgets applications for macOS, as app bundles in .dmg disk images.

    Nt GUI has a \c cocoa platform on macOS: AppKit windows that the raster paint engine draws into, on displays of
    any scale. Programs are app bundles, and \l{ntmacdeployqt} makes the bundle ready to give away and puts it in a
    \c .dmg disk image.

    The port is at its first stage. It is built and tested on Apple silicon by the \c macOS job of continuous
    integration (\c .github/workflows/macos.yml), which also makes a \c .dmg of a small application, mounts it and
    runs the application from it.

    \section1 What is built

    Nt Core, Network, GUI, Widgets, Concurrent, Xml, Svg, Svg Widgets and Test, and the tools \l{ntmoc}, \c ntrcc,
    \l{ntuic} and \l{ntmacdeployqt}. The other libraries are left out of the default build, and so are the tests of
    Nt (\c NT_BUILD_TESTS is off on macOS); \c tests/macos has the tests that run there.

    \section1 Building

    Install the Command Line Tools (\c{xcode-select --install}), CMake and Ninja, then:

    \code
    cmake -S Nt -B build-macos -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build build-macos
    \endcode

    FreeType, which draws the text, is built from source: CMake downloads it, or takes the directory that
    \c NT_FREETYPE_SOURCE_DIR names. libjpeg is used if \c pkg-config finds it (Homebrew's \c jpeg-turbo);
    \c{-DNT_USE_JPEG=OFF} builds without JPEG.

    \section1 An app bundle

    A program for the desktop of macOS is an app bundle: a directory \c{Name.app} with the program in
    \c{Contents/MacOS} and its \c Info.plist in \c Contents. CMake makes one from an executable with
    \c MACOSX_BUNDLE:

    \code
    add_subdirectory(Nt nt)
    add_executable(hello MACOSX_BUNDLE main.cpp)
    set_target_properties(hello PROPERTIES
        OUTPUT_NAME "Hello"
        MACOSX_BUNDLE_BUNDLE_NAME "Hello"
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.example.hello"
        MACOSX_BUNDLE_BUNDLE_VERSION "1.0"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "1.0")
    target_link_libraries(hello PRIVATE Qt6::Widgets)
    \endcode

    The libraries of Nt are static, so the program needs nothing of Nt beside it; a bundle may still link
    libraries of its own or of Homebrew, which \l{ntmacdeployqt} copies into it. An icon is an \c .icns file in
    \c{Contents/Resources} that \c MACOSX_BUNDLE_ICON_FILE names.

    A program started outside a bundle, from a terminal, also opens its windows; macOS then gives it a Dock icon
    and a menu with the name of the executable.

    \section1 Making a .dmg installer

    A \c .dmg is how most programs for macOS are given away: a disk image that the user opens, with the app and a
    link to \c /Applications to drag it onto. Three steps make one.

    \list 1
    \li Build the app bundle, as above.
    \li Run \l{ntmacdeployqt} on it with \c{-dmg}:
        \code
        build-macos/nt/ntmacdeployqt build-macos/Hello.app -dmg
        \endcode
        It copies the libraries that the program uses, other than those of macOS, into
        \c{Contents/Frameworks} and points the program at them, signs the bundle and writes
        \c{build-macos/Hello.dmg}: a compressed, read-only image with \c Hello.app and a link to
        \c /Applications.
    \li Check the image:
        \code
        hdiutil verify build-macos/Hello.dmg
        hdiutil attach build-macos/Hello.dmg -readonly -mountpoint /tmp/hello
        codesign --verify --deep --strict /tmp/hello/Hello.app
        otool -L /tmp/hello/Hello.app/Contents/MacOS/Hello
        hdiutil detach /tmp/hello
        \endcode
        \c otool should list only libraries under \c /usr/lib and \c /System, and ones that start with
        \c @rpath or \c @executable_path, which are in the bundle.
    \endlist

    CMake can make the image with every build, after the bundle:

    \code
    add_custom_command(TARGET hello POST_BUILD
        COMMAND $<TARGET_FILE:Nt::macdeployqt> $<TARGET_BUNDLE_DIR:hello> -dmg -always-overwrite
        COMMENT "Making Hello.dmg"
        VERBATIM)
    \endcode

    The \c macOS job of continuous integration does the same for its test application and keeps the \c .dmg as
    an artifact of the run.

    \section1 Signing and notarization

    Without more, \l{ntmacdeployqt} signs the bundle ad hoc. Such a bundle runs on the Mac that made it and in
    continuous integration, but on another Mac that downloaded it, Gatekeeper refuses to open it until the user
    allows it in System Settings, Privacy & Security.

    To give a program away, sign it with a Developer ID and have Apple notarize it. This needs a membership of the
    Apple Developer Program, a "Developer ID Application" certificate in the keychain and, for the notary service,
    an app-specific password or an App Store Connect API key. None of this is needed to build or test Nt.

    \list 1
    \li Sign the bundle, and the image, for notarization: with the Developer ID, the hardened runtime and a secure
        timestamp.
        \code
        ntmacdeployqt Hello.app -dmg -sign-for-notarization="Developer ID Application: Example Ltd (TEAMID1234)"
        \endcode
    \li Keep the credentials of the notary service in the keychain, once:
        \code
        xcrun notarytool store-credentials notary --apple-id you@example.com --team-id TEAMID1234
        \endcode
    \li Send the image to Apple and wait for the answer, then staple the ticket to the image so that it opens
        without a network connection:
        \code
        xcrun notarytool submit Hello.dmg --keychain-profile notary --wait
        xcrun stapler staple Hello.dmg
        spctl --assess --type open --context context:primary-signature -v Hello.dmg
        \endcode
    \endlist

    If the notary service refuses the image, \c{xcrun notarytool log <id> --keychain-profile notary} says why;
    the usual reason is a library in the bundle that was not signed with the hardened runtime. In continuous
    integration the certificate and the password are secrets of the repository, imported into a temporary keychain
    before these steps; the \c macOS job of Nt does not sign, as it has no certificate.

    \section1 The GUI

    The platform has top-level and child windows, window flags and states (minimized, maximized with the green
    button's zoom, and full screen in a Space of its own), mouse, trackpad and wheel input, the keyboard with
    Command as Qt::ControlModifier and Control as Qt::MetaModifier (as in Qt), cursor shapes, several displays with
    Retina scale factors, the light or dark appearance, the accent color, the Increase contrast, Reduce motion and
    Reduce transparency settings, and a clipboard for text. Coordinates are points, with the origin at the top left
    of the main display, and fonts are 72 points to the inch, as in Qt on macOS. The application menu has Hide,
    Hide Others, Show All and Quit; Quit, and quitting from the Dock, end the event loop of the application.

    Fonts are the files in \c /System/Library/Fonts, \c /Library/Fonts and the user's \c{~/Library/Fonts};
    \c sans-serif is Helvetica Neue, \c serif Times and \c monospace Menlo. The default style is Fusion.

    Not there yet:

    \list
    \li an input method interface: dead keys and input methods (Chinese, Japanese, the accent menu) do not compose
        text
    \li the menu bar of macOS for QMenuBar, which is drawn in the window as on other platforms
    \li OpenGL, Metal and Vulkan windows
    \li images and other formats than text on the clipboard, and drag and drop with other programs
    \li the file dialog of macOS (QFileDialog shows its own), and the window icon, which macOS does not show
    \li the icon in the menu bar: QSystemTrayIcon::isSystemTrayAvailable() returns \c false
    \li timers and posted events while the user drags a window's edge to resize it
    \li a bridge to VoiceOver: the accessibility API (see \l{Accessibility}) works, but no screen reader sees it
    \endlist

    \section1 Differences in Nt Core

    \list
    \li QFileSystemWatcher polls every path; there is no change notification.
    \li The directories of QStandardPaths are those of macOS: \c{~/Library/Application Support},
        \c{~/Library/Caches}, \c{~/Library/Preferences}, \c{~/Movies} and the others.
    \li QSysInfo::productType() is \c macos.
    \li Named time zones are read from \c /usr/share/zoneinfo, as on Linux.
    \endlist

    \section1 Testing

    \c tests/macos is a project of its own, with a test of Nt Core and Nt Network, one of the platform, which
    shows a window, clicks, types and uses the clipboard, and the \c{Nt Hello} app bundle. CMake builds them with
    Nt:

    \code
    cmake -S Nt/tests/macos -B build-macos -G Ninja
    cmake --build build-macos
    build-macos/nt_macos_core_tests
    build-macos/nt_macos_gui_tests
    build-macos/nt/ntmacdeployqt "build-macos/Nt Hello.app" -dmg
    \endcode

    \c check.sh does not run them.
*/
