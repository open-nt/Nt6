// MIT License - see LICENSE
//
// Overview page about Nt Linguist for the NDoc documentation. This file holds only a documentation comment and is not
// part of the library.

/*!
    \page nt-linguist.html
    \title Using Nt Linguist
    \ingroup tools
    \brief Translating an application: marking its texts, keeping TS files up to date with ntlupdate, and loading the
    translations with QTranslator.

    Nt Linguist is the translation tool chain of Qt Linguist, for Nt. An application marks the texts that users see,
    \c ntlupdate collects them into a TS file per language, translators fill in the TS files, \c ntlrelease compiles
    each into a \c .qm file, and the application loads the \c .qm file of the user's language with \c QTranslator.
    The tools take the same command lines and write the same files as Qt's \c lupdate, \c lrelease and \c lconvert, so
    a project that already has TS files keeps them, and Qt's Linguist (or any tool that reads XLIFF or PO files) can
    edit them.

    \list
    \li \c ntlupdate finds the texts in C++ sources, Qt Widgets Designer forms (\c .ui), QML files and JavaScript
        (\c .js, \c .mjs, \c .qs) and updates TS files.
    \li \c ntlrelease compiles TS files into \c .qm files.
    \li \c ntlconvert converts and filters translation files: TS, XLIFF 1.2, GNU gettext PO and POT, phrase books
        (\c .qph) and \c .qm files.
    \li \c QTranslator (Nt Core) loads a \c .qm file, and \c tr() and \c QCoreApplication::translate() look the texts
        up in it.
    \endlist

    \image ntlinguist-light.png ntlinguist on a light desktop: a German TS file open, with the contexts on the left, the texts of MainWindow, the translation of the current text and a guess below it

    The picture shows \l{ntlinguist}, the window in which translators fill in the TS files.

    The tools are the \b{Nt Linguist} entry of the installer, which is selected by default, and the
    \c nt6-linguist package of the Linux distributions (\c{sudo apt install nt6-linguist} or
    \c{sudo dnf install nt6-linguist}; see \l{install.html}{Installing Nt}). Without them, \c find_package() finds
    no \c LinguistTools and \c qt_add_translations() is not there.

    \section1 Marking the texts

    In a class with \c Q_OBJECT, \c tr() marks a text and translates it; the class name is its context. Elsewhere,
    \c QCoreApplication::translate() takes the context first. A text that is built before the translator is loaded is
    marked with \c QT_TR_NOOP() or \c QT_TRANSLATE_NOOP() and translated where it is used.

    \code
    MainWindow::MainWindow() {
        setWindowTitle(tr("Editor"));
        //: The File menu; keep it short
        fileMenu = menuBar()->addMenu(tr("&File"));
        openAction = new QAction(tr("Open", "verb, opens a file"), this);
        statusBar()->showMessage(tr("%n file(s) open", nullptr, count));
    }

    static const char *const kColours[] = {QT_TRANSLATE_NOOP("Colours", "Red"), QT_TRANSLATE_NOOP("Colours", "Green")};
    QString colourName(int i) { return QCoreApplication::translate("Colours", kColours[i]); }
    \endcode

    \list
    \li The second argument of \c tr() is a disambiguation: the same text with two meanings ("Open" as a verb and as
        an adjective) gets two translations.
    \li A \c //: comment before the text is shown to the translator.
    \li With a number, \c %n is replaced by it, and the translator writes a form for each plural form of the language
        (one in Japanese, two in German, three in Polish).
    \li Texts can also be found by an id instead of their context: \c qtTrId("editor.title") with a \c //% comment
        that gives the source text.
    \endlist

    In QML and JavaScript, \c qsTr() marks a text and translates it; the file name without its last suffix is the
    context (\c Main for \c Main.qml, \c Form.ui for \c Form.ui.qml). \c qsTranslate() takes the context first and
    \c qsTrId() an id; \c QT_TR_NOOP(), \c QT_TRANSLATE_NOOP() and \c QT_TRID_NOOP() mark a text to translate later.
    The \c //: and \c //% comments are the same as in C++.

    \code
    Button {
        //: Saves the document
        text: qsTr("Save")
        ToolTip.text: qsTr("%n change(s) not saved", "", changes)
    }
    \endcode

    Do not build a text from pieces: \c{tr("Saved %1 of %2").arg(done).arg(total)} lets a translator put the numbers
    where the language needs them, \c{tr("Saved ") + QString::number(done)} does not.

    \section1 With CMake

    The CMake commands of Qt's LinguistTools are there under the same names. In the project's \c CMakeLists.txt:

    \code
    cmake_minimum_required(VERSION 3.19)
    project(editor LANGUAGES CXX)
    find_package(Nt6 REQUIRED COMPONENTS Core Widgets LinguistTools)
    qt_standard_project_setup(I18N_TRANSLATED_LANGUAGES de fr pl)

    add_executable(editor main.cpp mainwindow.cpp mainwindow.ui)
    target_link_libraries(editor PRIVATE Nt6::Widgets)

    qt_add_translations(TARGETS editor)
    \endcode

    The first configure writes an empty TS file for each language next to \c CMakeLists.txt: \c editor_de.ts,
    \c editor_fr.ts and \c editor_pl.ts, and \c editor_en.ts for the plural forms of the source language. Then:

    \code
    cmake --build build --target update_translations   # runs ntlupdate on the sources of every target
    # ... the translators fill in editor_de.ts, editor_fr.ts and editor_pl.ts ...
    cmake --build build                                # runs ntlrelease, and embeds the .qm files
    \endcode

    Run \c update_translations again whenever the texts change: new texts are added, texts that are gone are marked
    obsolete, and the translations of texts that moved or changed a little are kept. Commit the TS files with the
    sources; the \c .qm files are made by the build.

    \c qt_add_translations() embeds the \c .qm files in the target as resources under \c :/i18n (\c RESOURCE_PREFIX
    changes it). With \c QM_FILES_OUTPUT_VARIABLE it gives their file names instead, to install them next to the
    program. A target with the property \c QT_EXCLUDE_FROM_TRANSLATION is left out, and so are the sources that match
    \c QT_EXCLUDE_SOURCES_FROM_TRANSLATION. \c qt_add_lupdate() and \c qt_add_lrelease() do the two halves on their own,
    and \c qt_add_translation() and \c qt_create_translation() of Qt 5 work too. The \c nt_ names (\c nt_add_translations()
    and the others) are the same commands.

    \section1 Loading the translation

    \code
    int main(int argc, char *argv[]) {
        QApplication app(argc, argv);
        QTranslator translator;
        // :/i18n/editor_de.qm for a German user, editor_de_AT.qm first for an Austrian one.
        if (translator.load(QLocale(), QStringLiteral("editor"), QStringLiteral("_"), QStringLiteral(":/i18n")))
            QCoreApplication::installTranslator(&translator);
        MainWindow window;
        window.show();
        return app.exec();
    }
    \endcode

    The \c linguist/ directory of the \l{Nt Examples}{examples} is such a project: \c notes, a window with a form,
    translated into German and French in \c notes_de.ts and \c notes_fr.ts, with the English plural forms in
    \c notes_en.ts. Its Language menu installs another translator while it runs, and the window retranslates its
    texts in \c changeEvent():

    \code
    void NoteWindow::changeEvent(QEvent *event) {
        if (event->type() == QEvent::LanguageChange)
            retranslate();   // setWindowTitle(tr("Notes")), and the other texts
        QMainWindow::changeEvent(event);
    }
    \endcode

    \c QTranslator::load() with a locale tries the names of the user's languages in turn, from the most to the least
    specific. Install the translator before the widgets are made; a widget that must follow a change of language
    retranslates its texts when it receives \c QEvent::LanguageChange (\c retranslateUi() does it for a form).

    \section1 Without CMake

    \code
    ntlupdate main.cpp mainwindow.cpp mainwindow.ui -ts editor_de.ts editor_fr.ts
    ntlupdate src -ts editor_de.ts                  # every source file below src
    ntlrelease editor_de.ts editor_fr.ts            # editor_de.qm, editor_fr.qm
    \endcode

    \c ntlupdate names the language of a new TS file after its name (\c editor_de.ts is German); \c -target-language
    sets it. \c -no-obsolete drops the texts that are gone, \c -locations none leaves out the line numbers that make
    every change of a source file a change of the TS files. \c ntlrelease \c -compress makes smaller files, and
    \c -nounfinished leaves out the translations that a translator has not marked as finished. \c -help lists the
    options of each tool.

    A project that marks its texts with its own function or macro names tells \c ntlupdate with
    \c{-tr-function-alias}: \c{-tr-function-alias tr+=trLater,qsTr+=i18n} reads \c trLater() as \c tr() and
    \c i18n() as \c qsTr(), besides the usual names; with \c = instead of \c +=, the alias becomes the only name.
    \c{ntlupdate -help} lists the functions.

    \section1 Working with translators

    A translator who uses another tool gets the TS file in its format with \c ntlconvert, and the result back:

    \code
    ntlconvert -i editor_de.ts -o editor_de.po          # for Poedit or a gettext tool
    ntlconvert -i editor_de.ts -o editor_de.xlf         # for a translation service (XLIFF 1.2)
    ntlconvert -i editor_de.ts -i editor_de.po -o editor_de.ts   # takes the translations back
    \endcode

    Given several files, \c ntlconvert merges them: a text of a later file replaces the same text of an earlier one.
    The format comes from the file name, or from \c -if and \c -of. Its filters make files for a purpose:
    \c -no-obsolete, \c -no-finished, \c -no-untranslated, \c -drop-translations (a template to start a new
    language from), \c -sort-contexts and \c -sort-messages.

    \section1 Differences from Qt Linguist

    \list
    \li The Linguist window, \c ntlinguist, is being written: it opens several TS files at once, edits and finishes
        translations, checks them, offers phrases from phrase books and guesses as Qt's Linguist does, and saves
        them as it does, finds, translates by search, batch translates, counts statistics, prints and shows the
        source file or the form of a message and highlights its editors as it does, but it has no QML preview, NCR
        mode, length variants or zoom yet. It is installed with Nt
        Linguist (\c nt6-linguist, and an option of its own in the installer). Until it has them, use Qt's Linguist
        for those, or \c ntlconvert for another tool.
    \li The language lists of the translation file and phrase book settings in \c ntlinguist are the languages and
        territories Nt's QLocale knows, about sixty; Qt's Linguist lists all those of the Unicode CLDR. A file in
        another language keeps it, shown by its code.
    \li The guesses of \c ntlinguist (Phrases and guesses, \c Ctrl+1 to \c Ctrl+9) rank the translated source texts
        by the share of letter pairs they have in common with the message's; Qt's Linguist ranks them by a measure
        of its own, so the two can list a guess in another place, or one that the other leaves out.
    \li On a QML or JavaScript file with a syntax error, \c ntlupdate prints the first error only; \c lupdate may
        print several, and its message can name another token. Neither reads anything from such a file.
    \li Nt has no translations of Qt's own texts, so \c MERGE_QT_TRANSLATIONS merges nothing and says so.
    \li \c ntlconvert writes the extra elements of an XLIFF file sorted by name; \c lconvert writes them in an order
        that changes from run to run.
    \endlist

    \sa {The Nt Resource System}, {Using Nt Designer}
*/
