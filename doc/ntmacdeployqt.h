// MIT License - see LICENSE
//
// Page about the ntmacdeployqt tool for the NDoc documentation. This file holds only a documentation comment and is
// not part of the library.

/*!
    \page ntmacdeployqt.html
    \title ntmacdeployqt
    \ingroup tools
    \brief Makes an app bundle ready to give away on macOS, and puts it in a .dmg disk image.

    \c ntmacdeployqt takes the place of Qt's \c macdeployqt, with the same options where they apply. It is built on
    macOS with Nt, and CMake names it \c Nt::macdeployqt.

    \code
    ntmacdeployqt Hello.app -dmg
    \endcode

    For the main program of the bundle, which \c Info.plist names, and for each program that \c{-executable}
    names, it:

    \list 1
    \li finds the libraries that the program uses, with \c otool, and those that they use in turn;
    \li copies each one that is not part of macOS (not under \c /usr/lib or \c /System) into
        \c{Contents/Frameworks}: a library as a file, a framework as its directory without its headers;
    \li gives each copy the install name \c{@rpath/...}, points the programs and the copies at it with
        \c install_name_tool, and adds \c{@executable_path/../Frameworks} to the search path of the program;
    \li signs the copies, the other programs and then the bundle, ad hoc or with the identity that
        \c{-codesign} names, and checks the signature with \c{codesign --verify --deep --strict}.
    \endlist

    The libraries of Nt are static and have nothing to copy; Nt has no plugins, so there is no \c PlugIns
    directory and no \c qt.conf.

    With \c{-dmg} it then makes \c{Hello.dmg} beside the bundle, with \c hdiutil: a compressed, read-only image
    whose volume has the name of the bundle and holds the bundle and a link to \c /Applications. It signs the image
    too when an identity is given.

    \section1 Options

    \table
    \header \li Option \li What it does
    \row \li \c{-verbose=<0-3>} \li 0 says nothing, 1 what is done (the default), 2 more, 3 every command.
    \row \li \c{-dmg} \li Makes the disk image.
    \row \li \c{-fs=<filesystem>} \li The file system of the image: \c HFS+ (the default) or \c APFS.
    \row \li \c{-executable=<path>} \li Another program in the bundle to deploy and sign; may be repeated.
    \row \li \c{-libpath=<path>} \li Another directory to look for libraries in; may be repeated.
    \row \li \c{-always-overwrite} \li Copies libraries even when the bundle has them already.
    \row \li \c{-codesign=<identity>} \li Signs with this identity of the keychain instead of ad hoc.
    \row \li \c{-hardened-runtime} \li Signs with the hardened runtime, which notarization needs.
    \row \li \c{-timestamp} \li Asks Apple's server for a secure timestamp when signing.
    \row \li \c{-sign-for-notarization=<identity>} \li The three above together.
    \row \li \c{-no-strip}, \c{-no-plugins}, \c{-use-debug-libs} \li Accepted, and do nothing.
    \row \li \c{-version} \li Prints the version.
    \endtable

    \section1 Differences from macdeployqt

    \list
    \li There are no plugins, QML imports or translations to copy, so \c{-qmldir}, \c{-qmlimport} and the
        options about plugins are not there.
    \li Libraries are not stripped.
    \li \c{-appstore-compliant} is not there.
    \endlist

    \l{Nt on macOS} has the whole process, with signing and notarization.
*/
