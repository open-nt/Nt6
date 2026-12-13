// MIT License - see LICENSE
//
// Page about the ntlinguist tool for the NDoc documentation. This file holds only a documentation comment and is not
// part of the library.

/*!
    \page ntlinguist.html
    \title ntlinguist
    \ingroup tools
    \brief The Linguist window of Nt: translating TS files, as with Qt's Linguist.

    \c ntlinguist is Nt's counterpart of Qt's Linguist, the window in which a translator fills in the TS files that
    \c ntlupdate writes. It reads and writes the same TS files as Qt's Linguist, so a translator can use either one.
    It is installed with Nt Linguist (\c nt6-linguist, and an option of its own in the installer); the rest of the
    tool chain is described in \l{Using Nt Linguist}.

    \image ntlinguist-light.png ntlinguist on a light desktop: a German TS file open, with the contexts on the left, the texts of MainWindow, the translation of the current text and a guess below it

    \badcode
    ntlinguist editor_de.ts editor_fr.ts
    \endcode

    \section1 The window

    \list
    \li \b{Context} lists the contexts of the open files (usually one per class), with how many of their texts are
        finished. A mark shows a context with a text that is not finished, or one that fails a check.
    \li \b{Strings} lists the source texts of the current context, each with its state: finished, unfinished, or
        finished but failing a check.
    \li The editor in the middle shows the source text, its comment, and a translation and translator comment for
        each open file.
    \li \b{Phrases and guesses} offers translations of similar texts already translated in the file;
        \c Ctrl+1 to \c Ctrl+9 take one.
    \li \b{Warnings} lists the checks that the current translation fails.
    \endlist

    \section1 Checks

    The \b{Validation} menu turns each check on or off. A translation is checked for the same accelerators (\c &) as
    its source text, the same surrounding whitespace, the same ending punctuation, and the same place markers
    (\c %1, \c %2 and so on).

    \section1 Keys

    \table
    \header \li Key \li Does
    \row \li \c Ctrl+Return \li Marks the translation finished and moves to the next unfinished text
    \row \li \c Alt+Return \li Marks the translation finished
    \row \li \c Ctrl+J and \c Ctrl+K \li Move to the next and the previous unfinished text
    \row \li \c Ctrl+Shift+J and \c Ctrl+Shift+K \li Move to the next and the previous text
    \row \li \c Ctrl+B \li Copies the source text into the translation
    \row \li \c Ctrl+1 to \c Ctrl+9 \li Take a guess
    \row \li \c Ctrl+S \li Saves all open files
    \endtable

    \b{File}, \b{Release} writes the \c .qm file of the current TS file, as \c ntlrelease does.

    \section1 Command Line

    \badcode
    ntlinguist [options] [files...]
    \endcode

    \table
    \header \li Option \li Meaning
    \row \li \c{files} \li TS files to open.
    \row \li \c{--grab <file>} \li Saves a picture of the window to \e file and exits.
    \row \li \c{-h}, \c{--help} \li Lists the options.
    \row \li \c{-v}, \c{--version} \li Prints the version.
    \endtable

    \section1 Differences from Qt Linguist

    A QML document shows in the source view, as in Qt Linguist with QML preview off: Nt has no Qt Quick to draw it
    with. The editors highlight accelerators, place markers, tags and entities and show white space as Qt Linguist
    does, with a field for each length variant, but have no NCR mode or zoom yet. Printouts use the interface font. Its
    guesses are ranked differently; see \l{Using Nt Linguist}.
*/
