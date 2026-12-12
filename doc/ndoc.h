// MIT License - see LICENSE
//
// Page about the ndoc tool for the NDoc documentation. This file holds only a documentation comment and is not part
// of the library.

/*!
    \page ndoc.html
    \title ndoc
    \ingroup tools
    \brief The documentation generator of Nt, which writes this reference from comments in the code.

    \c ndoc generates Qt-style HTML reference documentation from comments written next to the code, the block
    comments that open with \c{/}\c{*!}.
    The comment syntax is a subset of QDoc's, so a comment reads as it would in Qt. It is one C++17 file with no
    dependencies and, like \c ntmoc, a text scanner rather than a C++ parser. Projects that use Nt can document
    their own classes with it; the examples of Nt do.

    \section1 Writing Comments

    Such a comment directly above a declaration or an out-of-class definition documents it. Here is the text
    of one, for a function \c{void Timer::setInterval(int msec)}:

    \badcode
    Sets the timeout interval to \a msec milliseconds.

    \sa interval()
    \endcode

    A free-standing page is a comment with \c{\page}, \c{\title} and \c{\brief} in a header that holds only
    comments, as Nt's \c doc/ folder does. \c{\ingroup} lists the page under one of the sections of the landing
    page that the configuration declares with \c page_group, as this one is listed under \e Tools.

    \section1 Configuration

    A configuration file names the project, the source folders and the modules:

    \badcode
    project = Example
    version = 1.0.0
    description = One line for the landing page.
    sources = ../include ../src ../doc
    images = ../doc/images
    page_group guides = Guides
    module ExampleCore = ../include/ExampleCore
    \endcode

    \section1 Running ndoc

    \badcode
    ndoc [-o outdir] [--doc-version version] [--set key=value]... [--strict] [--require-complete] doc/ndoc.conf
    \endcode

    \table
    \header \li Option \li Meaning
    \row \li \c{-o <dir>} \li The output folder, in place of \c output in the configuration
    \row \li \c{--doc-version <version>} \li The version shown on every page
    \row \li \c{--set <key>=<value>} \li Sets any key of the configuration; may be repeated
    \row \li \c --strict \li Exit with 1 on any warning other than a missing comment
    \row \li \c --require-complete \li Exit with 1 if any public class or member is not documented
    \endtable

    Every run writes \c coverage.txt to the output folder, with what is not documented. From CMake,
    \c{nt_add_docs(<target> CONFIG <file> [OUTPUT <dir>] [STRICT] [REQUIRE_COMPLETE])} adds a target that runs it.

    The generated site needs no server: the search box in the header of every page reads an index written beside
    the pages, also from \c{file://}. Press \c / to search.

    The full syntax, every configuration key and the limitations are in
    \l{https://github.com/open-nt/Nt6/blob/main/tools/ndoc/README.md}{tools/ndoc/README.md}.

    \sa {Nt Tools}
*/
