// MIT License - see LICENSE
//
// Page about the ntpaths tool for the NDoc documentation. This file holds only a documentation comment and is not
// part of the library.

/*!
    \page ntpaths.html
    \title ntpaths
    \ingroup tools
    \brief Where an Nt installation keeps its files, for scripts, build systems and editors.

    \c ntpaths is Nt's replacement for Qt's \c qtpaths. It prints the directories of the Nt installation it belongs
    to, and answers questions about QStandardPaths. It is installed with the other tools (\c nt6-tools).

    \section1 Properties of the Installation

    \c{--query} prints the properties under the names that \c qtpaths and \c{qmake -query} use, one
    \c{NAME:value} line each. Two properties of Nt's own come last: \c NT_VERSION, the full version (with a
    pre-release suffix such as \c{-rc.1}), and \c NT_INSTALL_CMAKE, the folder of the CMake package.

    \badcode
    $ ntpaths --query
    QT_SYSROOT:
    QT_INSTALL_PREFIX:/usr
    QT_INSTALL_ARCHDATA:/usr/lib/nt6
    QT_INSTALL_DATA:/usr/share/nt6
    ...
    QT_VERSION:6.2.1
    NT_VERSION:6.2.1
    NT_INSTALL_CMAKE:/usr/lib/cmake/Nt6
    \endcode

    Name properties after \c{--query} to print only those. One property prints only its value, so a script can
    write \c{$(ntpaths --query QT_INSTALL_PREFIX)}. An unknown property prints \c{**Unknown**} and exits with
    101. \c{--query-format json} prints a JSON object instead.

    \section1 Describing the Installation

    \c{--describe} prints in one JSON object what an editor or another tool needs to work with the installation:
    the version, the build, the platform and processor, the directories, the modules whose CMake files are
    installed, and the Nt tools that are present with their paths. The Nt extensions for VS Code read it to find
    installations and make CMake kits.

    \badcode
    $ ntpaths --describe
    {
        "arch": "x86_64",
        "build": "Nt 6.2.1 (gcc, release build)",
        "debug": false,
        "modules": ["Core", "Gui", "Network", "Widgets", ...],
        "paths": {
            "bin": "/usr/bin",
            "cmake": "/usr/lib/cmake/Nt6",
            "data": "/usr/share/nt6",
            "doc": "/usr/share/doc/nt6",
            "examples": "/usr/share/nt6/examples",
            "include": "/usr/include/nt6",
            "lib": "/usr/lib",
            "libexec": "/usr/libexec",
            "plugins": "/usr/lib/nt6/plugins",
            "prefix": "/usr",
            "qml": "/usr/lib/nt6/qml",
            "translations": "/usr/share/nt6/translations"
        },
        "platform": "linux",
        "relocated": false,
        "shared": false,
        "tools": {"ndoc": "/usr/bin/ndoc", "ntmoc": "/usr/bin/ntmoc", ...},
        "version": "6.2.1"
    }
    \endcode

    Fields may be added in later versions; none will be removed or change its meaning within Nt 6.

    \section1 Installations That Were Moved

    The directories are those of the prefix Nt was built for. When \c ntpaths runs from the \c bin folder of
    another prefix, and that prefix holds the CMake package of Nt (\c{lib/cmake/Nt6/Nt6Config.cmake}), it reports
    the directories under that prefix instead, and \c{--describe} says \c{"relocated": true}. This is the case for
    an installation unpacked from an archive or made by the Nt installer in a folder the user chose.

    \section1 Standard Paths

    The other options are those of \c qtpaths, and print what QStandardPaths returns for the application name
    \c{<APPNAME>}: \c{--types} lists the location types, \c{--paths}, \c{--writable-path} and \c{--display} take a
    type, \c{--locate-file}, \c{--locate-files}, \c{--locate-dir} and \c{--locate-dirs} take a type and a name,
    \c{--find-exe} takes a program name, and \c{--testmode} switches on QStandardPaths' test mode first. Several
    paths are separated with \c{:}. An unknown type, or a file that is not found, exits with 1.

    \section1 Differences from qtpaths

    There is no \c{--qtconf}, because Nt reads no \c qt.conf, and no \c QMAKE_SPEC, \c QMAKE_XSPEC or
    \c QMAKE_VERSION, because Nt has no qmake. The \c{/get}, \c{/raw} and \c{/src} forms of the properties are
    not provided. \c ntpaths is built only for the machine it runs on, so \c QT_HOST_* name the directories of the
    installation itself; a cross build (Android, WebAssembly, Windows from Linux, Zephyr) installs no \c ntpaths.
    \c{--describe} is Nt's own.

    \sa {Installing Nt}, QLibraryInfo, QStandardPaths
*/
