// MIT License - see LICENSE
//
// Page about the ntuic tool for the NDoc documentation. This file holds only a documentation comment and is not part
// of the library.

/*!
    \page ntuic.html
    \title ntuic
    \ingroup tools
    \brief The user interface compiler of Nt, a replacement for Qt's uic.

    \c ntuic reads a Qt Widgets Designer form (a \c .ui file, version 4.0) and writes a C++ header with the class
    \c{Ui::<Class>}, whose \c setupUi() builds the form on a widget and whose \c retranslateUi() sets its texts
    again after the language changes. It reads the form with the same code as QUiLoader, so a form behaves the same
    compiled and loaded at run time. Forms are made with \l{Using Nt Designer}{ntdesigner} or with Qt's Designer.

    \section1 With CMake

    \c nt_enable_autouic() runs \c ntuic through CMake's \c AUTOUIC: a source that includes \c{"ui_<name>.h"}
    gets it made from \c{<name>.ui}, found next to the source or in \c AUTOUIC_SEARCH_PATHS.

    \code
    find_package(Nt6 6 REQUIRED)

    add_executable(app main.cpp dialog.cpp dialog.h dialog.ui)
    target_link_libraries(app PRIVATE Nt6::Widgets)
    nt_enable_automoc(app)
    nt_enable_autouic(app)
    \endcode

    \code
    #include "ui_dialog.h"

    Dialog::Dialog(QWidget *parent) : QDialog(parent) {
        ui.setupUi(this);
    }
    \endcode

    \c{nt_wrap_ui(<var> <form.ui>...)} runs it on the forms named and writes \c{ui_<name>.h} in the binary
    directory, as \c qt_wrap_ui() does.

    \section1 Command Line

    \badcode
    ntuic [options] <file.ui>
    \endcode

    \table
    \header \li Option \li Meaning
    \row \li \c{-o}, \c{--output <file>} \li Write the header to the file (default: standard output)
    \row \li \c{-tr}, \c{--tr <function>} \li The function for translated strings (default:
         \c{QCoreApplication::translate})
    \row \li \c{--include <header>} \li Add an \c{#include} to the header
    \row \li \c{--postfix <text>} \li Append the text to the class name
    \row \li \c --no-autoconnection \li Do not call \c{QMetaObject::connectSlotsByName()}
    \row \li \c{-g}, \c{--generator <name>} \li Only \c cpp is supported
    \row \li \c{-v}, \c --version; \c{-h}, \c --help \li Print the version or the help
    \endtable

    \section1 Differences from uic

    Only C++ is generated; there is no Python generator. Only forms in the 4.0 format, the one Designer has written
    since Qt 4, are read.

    \sa {Nt Tools}, {Using Nt Designer}, {Using Nt Widgets}
*/
