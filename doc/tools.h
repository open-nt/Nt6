// MIT License - see LICENSE
//
// Overview page about the Nt tools for the NDoc documentation. This file holds only a documentation comment and is
// not part of the library.

/*!
    \page tools.html
    \title Nt Tools
    \ingroup tools
    \brief The programs that come with Nt: code generators that replace moc, rcc and uic, the Linguist and
    installer tool chains, the form editor, and tools for testing without the hardware.

    Nt's tools are named after the Qt tools they replace, with \c nt in front: \c ntmoc for \c moc, \c ntrcc for
    \c rcc, \c ntuic for \c uic. Their command lines follow the subset that CMake's \c AUTOMOC, \c AUTORCC and
    \c AUTOUIC use, so build scripts written for Qt work with few changes. The tools without a Qt counterpart
    (\c ndoc, \c ntgltfview, \c ntdisplayemu, \c ntcast) are Nt's own.

    \section1 Code Generators

    These run while a program is built, usually from CMake. Each is also a CMake target of the \c Nt6 package.

    \table
    \header \li Tool \li Replaces \li Does \li More
    \row \li \c ntmoc \li \c moc \li Writes the meta-objects of \c Q_OBJECT and \c Q_GADGET classes, and the bodies of signals \li \l{ntmoc}
    \row \li \c ntrcc \li \c rcc \li Compiles \c .qrc files into C++ source or a binary \c .rcc file \li \l{The Nt Resource System}
    \row \li \c ntuic \li \c uic \li Compiles a Qt Widgets Designer form (\c .ui) into a \c ui_<name>.h header \li \l{ntuic}
    \row \li \c ntprotobufgen \li \c qtprotobufgen \li Writes C++ classes for the messages of \c .proto files, without \c protoc \li \l{Using Nt Protobuf}
    \row \li \c ntsb \li \c qsb \li Compiles GLSL to the \c .nsb shader files that QShader reads \li \l{ntsb}
    \endtable

    \section1 Translation

    The Linguist tool chain, with the command lines of Qt's \c lupdate, \c lrelease and \c lconvert. See
    \l{Using Nt Linguist}.

    \table
    \header \li Tool \li Replaces \li Does
    \row \li \c ntlupdate \li \c lupdate \li Finds the translatable texts of C++ sources and forms, and merges
         them into TS files
    \row \li \c ntlrelease \li \c lrelease \li Turns TS files into the \c .qm files that QTranslator loads
    \row \li \c ntlconvert \li \c lconvert \li Converts and merges TS, PO, POT, XLIFF, QPH and QM files
    \endtable

    \section1 Applications

    \table
    \header \li Tool \li Replaces \li Does \li More
    \row \li \c ntdesigner \li Qt Widgets Designer \li A form editor for \c .ui files \li \l{Using Nt Designer}
    \row \li \c ntlinguist \li Qt Linguist \li The window in which translators fill in TS files \li \l{Using the Nt Linguist Window}{\c ntlinguist}
    \row \li \c ntbinarycreator \li \c binarycreator \li Makes an installer from a configuration and package directories \li \l{Using Nt Installer}
    \row \li \c ntarchivegen \li \c archivegen \li Packs files into an archive that an installer reads \li \l{Using Nt Installer}
    \row \li \c ntinstallerbase \li \c installerbase \li The program every installer and maintenance tool is \li \l{Using Nt Installer}
    \endtable

    \section1 Documentation and Information

    \table
    \header \li Tool \li Replaces \li Does \li More
    \row \li \c ndoc \li QDoc \li Generates this reference from comments in the code \li \l{ndoc}
    \row \li \c ntpaths \li \c qtpaths \li Prints where the installation keeps its files \li \l{ntpaths}
    \endtable

    \section1 Testing and Viewing

    \table
    \header \li Tool \li Does \li More
    \row \li \c ntdisplayemu \li A bench of emulated displays, switches and LEDs for Nt GPIO programs \li \l{ntdisplayemu}
    \row \li \c ntgltfview \li Shows a glTF 2.0 scene with hardware ray tracing \li \l{Using Nt glTF Viewer}{\c ntgltfview}
    \row \li \c ntcast \li Finds Cast devices, shows a test card on them and plays media \li \l{Using Nt Cast}
    \endtable

    \section1 Finding the Tools

    The packages install the tools in \c{/usr/bin} (\c ntmoc, \c ntrcc, \c ntuic, \c ntsb, \c ntpaths and \c ndoc are
    in \c nt6-tools). \c{ntpaths --describe} lists the tools of an installation with their paths, which is how
    editors find them. A cross build (Android, Windows, WebAssembly, Zephyr) installs no tools of its own: it runs
    those of the build machine, from \c NT_HOST_TOOLS_DIR.

    From CMake, \c{find_package(Nt6)} provides the code generators as targets and these functions:

    \table
    \header \li Function \li Runs
    \row \li \c{nt_enable_automoc(target...)} \li \c ntmoc through CMake's \c AUTOMOC
    \row \li \c{nt_wrap_cpp(var header...)} \li \c ntmoc on the headers named, as \c qt_wrap_cpp() does
    \row \li \c{nt_enable_autorcc(target...)} \li \c ntrcc through CMake's \c AUTORCC
    \row \li \c{nt_add_resources(var file.qrc...)} \li \c ntrcc on the files named, as \c qt_add_resources() does
    \row \li \c{nt_enable_autouic(target...)} \li \c ntuic through CMake's \c AUTOUIC
    \row \li \c{nt_wrap_ui(var form.ui...)} \li \c ntuic on the forms named, as \c qt_wrap_ui() does
    \row \li \c{nt_add_docs(target CONFIG file)} \li \c ndoc on a configuration file
    \endtable

    \sa {Installing Nt}, {Nt Examples}
*/
