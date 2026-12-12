// MIT License - see LICENSE
//
// Tests for the main window of ntlinguist: opening TS files, the context and string views, the editor, Done and
// Next, and saving. The window is on the offscreen platform. What is saved was compared with what Qt Linguist saves
// after the same steps: it changes only the two translations that were finished.
#include "datamodel.h"
#include "mainwindow.h"
#include "messageeditor.h"
#include "validator.h"

#include <QtCore/QtCore>
#include <QtGui/QtGui>
#include <QtWidgets/QtWidgets>

#include <cstdio>

using namespace NtLinguistApp;

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

namespace {

const char kGerman[] = R"(<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="de_DE">
<context>
    <name>Editor</name>
    <message>
        <location filename="main.cpp" line="5"/>
        <source>&amp;Open file</source>
        <translation>Datei öffnen</translation>
    </message>
    <message>
        <location filename="main.cpp" line="6"/>
        <source>Save changes?</source>
        <translation type="unfinished">Änderungen speichern</translation>
    </message>
    <message numerus="yes">
        <location filename="main.cpp" line="7"/>
        <source>%n file(s) open</source>
        <translation>
            <numerusform>%n Datei offen</numerusform>
            <numerusform>%n Dateien offen</numerusform>
        </translation>
    </message>
    <message>
        <location filename="main.cpp" line="9"/>
        <source> Ready </source>
        <extracomment>Shown in the status bar</extracomment>
        <translatorcomment>Keep it short</translatorcomment>
        <translation>Bereit</translation>
    </message>
    <message>
        <location filename="main.cpp" line="10"/>
        <source>Copy %1 to %2</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="11"/>
        <source>Close</source>
        <comment>verb</comment>
        <translation type="unfinished">Schließen</translation>
    </message>
    <message>
        <source>Old text</source>
        <translation type="obsolete">Alter Text</translation>
    </message>
    <message>
        <source>Gone text</source>
        <translation type="vanished">Weg</translation>
    </message>
</context>
<context>
    <name>Other</name>
    <message>
        <location filename="main.cpp" line="5"/>
        <source>Open file</source>
        <translation>Datei öffnen</translation>
    </message>
</context>
<context>
    <name></name>
    <message id="app.title">
        <location filename="main.cpp" line="5"/>
        <source>Editor</source>
        <translation type="unfinished"></translation>
    </message>
</context>
</TS>
)";

QString writeFile(const QString &path, const QByteArray &contents) {
    QFile f(path);
    if (f.open(QIODevice::WriteOnly))
        f.write(contents);
    return path;
}

QByteArray readFile(const QString &path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

QByteArray utf8(const char *s) { return QByteArray(s); }

const QString kAccelMissing = QStringLiteral("Accelerator possibly missing in translation.");
const QString kAccelSuperfluous = QStringLiteral("Accelerator possibly superfluous in translation.");
const QString kMarkers = QStringLiteral("Translation does not refer to the same place markers as in the source text.");
const QString kNumerus = QStringLiteral("Translation does not contain the necessary %n/%Ln place marker.");
const QString kPunctuation = QStringLiteral("Translation does not end with the same punctuation as the source text.");
const QString kWhitespace =
    QStringLiteral("Translation does not have same leading and trailing whitespace as the source text.");

// The warnings for `source` translated as `translations` (several for a plural message) into German.
QStringList check(const QString &source, const QStringList &translations, bool plural = false,
                  Message::Type type = Message::Type::Finished, const Checks &checks = Checks()) {
    Message m;
    m.sourceText = source;
    m.translations = translations;
    m.plural = plural;
    m.type = type;
    return validate(m, checks, singleNumberForms(QStringLiteral("de_DE")));
}

QStringList check(const QString &source, const QString &translation) { return check(source, QStringList{translation}); }

} // namespace

// The cases recorded from Qt Linguist 6.10, with the warnings it gave.
static void testValidator() {
    const QStringList none;
    CHECK(check(QStringLiteral("&Open"), QStringLiteral("Öffnen")) == QStringList{kAccelMissing});
    CHECK(check(QStringLiteral("Open"), QStringLiteral("Ö&ffnen")) == QStringList{kAccelSuperfluous});
    CHECK(check(QStringLiteral("A && B"), QStringLiteral("A und B")) == none);
    CHECK(check(QStringLiteral("A && B"), QStringLiteral("A && B")) == none);
    CHECK(check(QStringLiteral("&Open"), QStringLiteral("Ö&ffnen")) == none);
    CHECK(check(QStringLiteral("Open&"), QStringLiteral("Öffnen")) == none);
    CHECK(check(QStringLiteral("&Open &Now"), QStringLiteral("&Öffnen")) == none);

    CHECK(check(QStringLiteral("Done."), QStringLiteral("Fertig")) == QStringList{kPunctuation});
    CHECK(check(QStringLiteral("Done."), QStringLiteral("Fertig!")) == QStringList{kPunctuation});
    CHECK(check(QStringLiteral("Done"), QStringLiteral("Fertig.")) == QStringList{kPunctuation});
    CHECK(check(QStringLiteral("Wait:"), QStringLiteral("Warte")) == QStringList{kPunctuation});
    CHECK(check(QStringLiteral("Wait;"), QStringLiteral("Warte")) == none);
    CHECK(check(QStringLiteral("Wait,"), QStringLiteral("Warte")) == none);
    CHECK(check(QStringLiteral("Really?"), QStringLiteral("Wirklich?")) == none);
    CHECK(check(QStringLiteral("Stop!"), QStringLiteral("Halt")) == QStringList{kPunctuation});
    CHECK(check(QStringLiteral("More..."), QStringLiteral("Mehr")) == QStringList{kPunctuation});
    CHECK(check(QStringLiteral("More..."), QStringLiteral("Mehr.")) == QStringList{kPunctuation});
    CHECK(check(QStringLiteral("More…"), QStringLiteral("Mehr")) == QStringList{kPunctuation});
    CHECK(check(QStringLiteral("Go)"), QStringLiteral("Los")) == none);
    CHECK(check(QStringLiteral("Done."), QStringLiteral("完了。")) == none);
    CHECK(check(QStringLiteral("Done"), QStringLiteral("完了。")) == QStringList{kPunctuation});
    CHECK(check(QStringLiteral("Go!"), QStringLiteral("Los！")) == none);
    CHECK(check(QStringLiteral("Why?"), QStringLiteral("Warum？")) == none);
    CHECK(check(QStringLiteral("To:"), QStringLiteral("An：")) == none);
    CHECK(check(QStringLiteral("Why?"), QStringLiteral("Warum!")) == none);

    CHECK(check(QStringLiteral("Hello"), QStringLiteral("Hallo ")) == QStringList{kWhitespace});
    CHECK(check(QStringLiteral(" Lead"), QStringLiteral("Lead")) == QStringList{kWhitespace});
    CHECK(check(QStringLiteral("Lead"), QStringLiteral(" Lead")) == QStringList{kWhitespace});
    CHECK(check(QStringLiteral("Trail "), QStringLiteral("Trail")) == QStringList{kWhitespace});
    CHECK(check(QStringLiteral("  Two"), QStringLiteral(" Two")) == QStringList{kWhitespace});
    CHECK(check(QStringLiteral("Tab\t"), QStringLiteral("Tab ")) == QStringList{kWhitespace});
    CHECK(check(QStringLiteral("Line\n"), QStringLiteral("Line")) == QStringList{kWhitespace});
    CHECK(check(QStringLiteral("A\u00a0"), QStringLiteral("A")) == QStringList{kWhitespace});

    CHECK(check(QStringLiteral("%1 of %2"), QStringLiteral("%2 von %1")) == none);
    CHECK(check(QStringLiteral("%1 of %2"), QStringLiteral("%1 von %1")) == QStringList{kMarkers});
    CHECK(check(QStringLiteral("%1"), QStringLiteral("%1 %2")) == QStringList{kMarkers});
    CHECK(check(QStringLiteral("%1"), QStringLiteral("%1 %1")) == QStringList{kMarkers});
    CHECK(check(QStringLiteral("%1 %1"), QStringLiteral("%1")) == QStringList{kMarkers});
    CHECK(check(QStringLiteral("%L1 files"), QStringLiteral("%1 Dateien")) == QStringList{kMarkers});
    CHECK(check(QStringLiteral("%1%"), QStringLiteral("%1 %")) == none);
    CHECK(check(QStringLiteral("100%"), QStringLiteral("100 %")) == none);
    CHECK(check(QStringLiteral("%10 x"), QStringLiteral("%1 x")) == QStringList{kMarkers});
    CHECK(check(QStringLiteral("%1 x"), QStringLiteral("%01 x")) == none);
    CHECK(check(QStringLiteral("%1%2"), QStringLiteral("%2%1")) == none);
    CHECK(check(QStringLiteral("Hi %n"), QStringLiteral("Hallo")) == none);

    // All four, in Qt Linguist's order.
    CHECK(check(QStringLiteral(" &Save %1?"), QStringLiteral("Speichern")) ==
          (QStringList{kAccelMissing, kMarkers, kPunctuation, kWhitespace}));
    // Unfinished translations are checked, empty, obsolete and vanished ones are not.
    CHECK(check(QStringLiteral("Save"), {QStringLiteral("Sichern.")}, false, Message::Type::Unfinished) ==
          QStringList{kPunctuation});
    CHECK(check(QStringLiteral("Draft."), {QString()}, false, Message::Type::Unfinished) == none);
    CHECK(check(QStringLiteral("&Save"), {QStringLiteral("Spei&chern")}, false, Message::Type::Vanished) == none);
    CHECK(check(QStringLiteral("Draft."), {QStringLiteral("Entwurf")}, false, Message::Type::Obsolete) == none);

    // Plural forms: each is checked; the German singular, taken by n == 1 alone, may leave out %n.
    const QString files = QStringLiteral("%n file(s)");
    CHECK(check(files, {QStringLiteral("%n Datei"), QStringLiteral("%n Dateien")}, true) == none);
    CHECK(check(files, {QStringLiteral("Eine Datei"), QStringLiteral("%n Dateien")}, true) == none);
    CHECK(check(files, {QStringLiteral("%n Datei"), QString()}, true) == none);
    CHECK(check(files, {QStringLiteral("%n Datei"), QStringLiteral("Dateien")}, true) == QStringList{kNumerus});
    CHECK(check(QStringLiteral("%Ln file(s)"), {QStringLiteral("%Ln Datei"), QStringLiteral("%n Dateien")}, true) ==
          none);
    CHECK(check(QStringLiteral("%n file(s)."), {QStringLiteral("%n Datei"), QStringLiteral("%n Dateien.")}, true) ==
          QStringList{kPunctuation});

    // A check that is off gives no warning.
    Checks off;
    off.accelerators = false;
    CHECK(check(QStringLiteral("&Open"), {QStringLiteral("Öffnen")}, false, Message::Type::Finished, off) == none);

    // The forms a single count takes: the singular of German and Polish; Japanese has one form for every count.
    CHECK(singleNumberForms(QStringLiteral("de_DE")) == (QList<bool>{true, false}));
    CHECK(singleNumberForms(QStringLiteral("pl_PL")) == (QList<bool>{true, false, false}));
    CHECK(singleNumberForms(QStringLiteral("ja_JP")) == QList<bool>{false});

    // Likeness: equal when only case and whitespace differ; nothing in common gives 0.
    CHECK(similarity(QStringLiteral(" Ready "), QStringLiteral("ready")) == 1.0);
    CHECK(similarity(QStringLiteral("Open file"), QStringLiteral("Save changes?")) < kGuessThreshold);
    CHECK(similarity(QStringLiteral("&Open file"), QStringLiteral("Open file")) > 0.8);
    CHECK(similarity(QStringLiteral("&Open file"), QStringLiteral("Open a file")) >= kGuessThreshold);
    CHECK(similarity(QStringLiteral("abc"), QStringLiteral("xyz")) == 0.0);
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    testValidator();
    QApplication::setOrganizationName(QStringLiteral("NtLinguistTest"));
    QApplication::setApplicationName(QStringLiteral("ntlinguist-test"));
    QTemporaryDir config;
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, config.path());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, config.path());
    QTemporaryDir dir;
    QDir::setCurrent(dir.path()); // the title names the files relative to the current directory
    const QByteArray german = utf8(kGerman);
    QByteArray polish = german;
    polish.replace("de_DE", "pl_PL");
    const QString de = writeFile(dir.filePath(QStringLiteral("app_de.ts")), german);
    const QString pl = writeFile(dir.filePath(QStringLiteral("app_pl.ts")), polish);

    {
        MainWindow window;
        window.resize(1100, 800);
        window.show();
        CHECK(window.windowTitle() == QStringLiteral("Nt Linguist[*]"));
        CHECK(window.action(QStringLiteral("actionSave")) && !window.action(QStringLiteral("actionSave"))->isEnabled());
        // The drawn tool bar icons (assets/linguist-icons), at the tool bar's size; the About boxes.
        for (const char *name :
             {"actionOpen", "actionSaveAll", "actionDone", "actionAccelerators", "actionPlaceMarkerMatches"})
            CHECK(window.action(QString::fromLatin1(name))->icon().pixmap(QSize(24, 24)).width() == 24);
        CHECK(window.action(QStringLiteral("actionAboutQt"))->text() == QStringLiteral("About Nt"));
        // Both About boxes show the Nt logo and the version.
        for (const char *name : {"actionAboutQt", "actionAbout"}) {
            bool logo = false;
            QString text;
            QTimer::singleShot(0, [&] {
                if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                    logo = !box->iconPixmap().isNull();
                    text = box->text();
                    box->accept();
                }
            });
            window.action(QString::fromLatin1(name))->trigger();
            CHECK(logo);
            CHECK(text.contains(QString::fromLatin1(qVersion())) || text.contains(QApplication::applicationVersion()));
        }
        CHECK(window.openFiles({de}));
        CHECK(window.dataModel()->modelCount() == 1);
        CHECK(window.windowTitle() == QStringLiteral("app_de.ts[*] - Nt Linguist"));
        CHECK(window.dataModel()->model(0)->languageName() == QStringLiteral("Deutsch (Deutschland)"));
        CHECK(window.dataModel()->model(0)->formNames().size() == 2);

        // The contexts: Editor, Other and the unnamed one, with the finished and all of their messages.
        QAbstractItemModel *contexts = window.contextView()->model();
        CHECK(contexts->rowCount() == 3);
        CHECK(contexts->headerData(1, Qt::Horizontal).toString() == QStringLiteral("Context"));
        CHECK(contexts->headerData(2, Qt::Horizontal).toString() == QStringLiteral("Items"));
        CHECK(contexts->index(0, 1).data().toString() == QStringLiteral("Editor"));
        CHECK(contexts->index(0, 2).data().toString() == QStringLiteral("3/6"));
        CHECK(contexts->index(2, 1).data().toString() == QStringLiteral("<unnamed context>"));

        // The strings of the first context, which is current, with their source text in a visible column.
        QTreeView *strings = window.messageView();
        CHECK(window.currentContext() == 0);
        CHECK(window.currentMessage() == 0);
        CHECK(strings->model()->rowCount() == 8);
        CHECK(strings->model()->headerData(1, Qt::Horizontal).toString() == QStringLiteral("Source text"));
        CHECK(strings->model()->index(0, 1).data().toString() == QStringLiteral("&Open file"));
        CHECK(strings->model()->index(3, 1).data().toString() == QStringLiteral("Ready"));
        CHECK(!strings->isColumnHidden(1));
        CHECK(strings->columnWidth(1) > 100);
        CHECK(strings->isColumnHidden(2));
        CHECK(window.messageEditor()->message() == 0);

        // The warnings of the current message, "&Open file" -> "Datei öffnen", in the Warnings dock and the status
        // bar, and its icon; none once the check is off.
        QListWidget *warnings = window.warningsView();
        CHECK(warnings->count() == 1 && warnings->item(0)->text() == kAccelMissing);
        CHECK(window.statusBar()->currentMessage() == kAccelMissing);
        CHECK(window.dataModel()->hasWarnings(0, 0, 0) && window.dataModel()->contextHasWarnings(0, 0));
        CHECK(window.dataModel()->warnings(0, 3, 0) == QStringList{kWhitespace});
        CHECK(window.dataModel()->warnings(0, 4, 0).isEmpty());
        CHECK(contexts->index(0, 0).data(Qt::ToolTipRole).toString() ==
              QStringLiteral("Completion status for Deutsch (Deutschland)"));
        CHECK(contexts->index(0, 2).data(Qt::ToolTipRole).toString() ==
              QStringLiteral("3 unfinished message(s) left."));
        window.action(QStringLiteral("actionAccelerators"))->setChecked(false);
        CHECK(warnings->count() == 0 && window.statusBar()->currentMessage().isEmpty());
        CHECK(!window.dataModel()->hasWarnings(0, 0, 0));
        window.action(QStringLiteral("actionAccelerators"))->setChecked(true);
        CHECK(warnings->count() == 1);

        // The guesses: the message itself, then the likest translated source texts of every context; none of the
        // unfinished ones ("Save changes?").
        QAbstractItemModel *phrases = window.phraseView()->model();
        CHECK(phrases->headerData(2, Qt::Horizontal).toString() == QStringLiteral("Definition"));
        CHECK(phrases->rowCount() >= 2);
        CHECK(phrases->index(0, 0).data().toString() == QStringLiteral("&Open file") &&
              phrases->index(0, 1).data().toString() == QStringLiteral("Datei öffnen") &&
              phrases->index(0, 2).data().toString() == QStringLiteral("Guess from 'Editor' (Ctrl+1)"));
        CHECK(phrases->index(1, 0).data().toString() == QStringLiteral("Open file") &&
              phrases->index(1, 2).data().toString() == QStringLiteral("Guess from 'Other' (Ctrl+2)"));
        for (int r = 0; r < phrases->rowCount(); ++r)
            CHECK(phrases->index(r, 0).data().toString() != QStringLiteral("Save changes?"));
        window.action(QStringLiteral("actionShowFewerGuesses"))->trigger();
        window.action(QStringLiteral("actionShowFewerGuesses"))->trigger();
        window.action(QStringLiteral("actionShowFewerGuesses"))->trigger();
        window.action(QStringLiteral("actionShowFewerGuesses"))->trigger();
        CHECK(phrases->rowCount() == 1);
        window.action(QStringLiteral("actionResetGuessesToDefault"))->trigger();
        CHECK(phrases->rowCount() >= 2);
        window.action(QStringLiteral("actionDisplayGuesses"))->setChecked(false);
        CHECK(phrases->rowCount() == 0);
        window.action(QStringLiteral("actionDisplayGuesses"))->setChecked(true);
        // " Ready " is shown simplified.
        window.setCurrentMessage(0, 3);
        CHECK(phrases->rowCount() == 1 && phrases->index(0, 0).data().toString() == QStringLiteral("Ready"));
        window.setCurrentMessage(0, 0);

        // Done and Next finishes "Save changes?" and moves to the next unfinished message, "Copy %1 to %2".
        window.setCurrentMessage(0, 1);
        CHECK(window.messageEditor()->message() == 1);
        window.action(QStringLiteral("actionDoneAndNext"))->trigger();
        CHECK(window.dataModel()->state(0, 1, 0) == State::Finished);
        CHECK(window.currentMessage() == 4);
        CHECK(window.messageEditor()->message() == 4);
        CHECK(contexts->index(0, 2).data().toString() == QStringLiteral("4/6"));
        CHECK(window.isWindowModified());

        // Typing a translation and Done finish it.
        window.messageEditor()->focusTranslation(0);
        FormatTextEdit *editor = window.messageEditor()->currentEditor();
        CHECK(editor);
        if (editor)
            editor->insertPlainText(QStringLiteral("Kopiere %1 nach %2"));
        CHECK(window.dataModel()->message(0, 4, 0)->translations.value(0) == QStringLiteral("Kopiere %1 nach %2"));
        CHECK(window.dataModel()->state(0, 4, 0) == State::Unfinished);
        window.action(QStringLiteral("actionDone"))->trigger();
        CHECK(window.dataModel()->state(0, 4, 0) == State::Finished);

        // Saving writes what Qt Linguist writes: only the two translations changed.
        CHECK(window.save());
        CHECK(!window.isWindowModified());
        QByteArray expected = german;
        expected.replace(R"(<translation type="unfinished">Änderungen speichern</translation>)",
                         R"(<translation>Änderungen speichern</translation>)");
        expected.replace(R"(<source>Copy %1 to %2</source>
        <translation type="unfinished"></translation>)",
                         R"(<source>Copy %1 to %2</source>
        <translation>Kopiere %1 nach %2</translation>)");
        CHECK(expected != german);
        CHECK(readFile(de) == expected);

        // Editing a finished translation makes it unfinished again.
        window.setCurrentMessage(0, 0);
        window.messageEditor()->focusTranslation(0);
        if (FormatTextEdit *e = window.messageEditor()->currentEditor())
            e->insertPlainText(QStringLiteral("!"));
        CHECK(window.dataModel()->state(0, 0, 0) == State::Unfinished);
        CHECK(window.isWindowModified());
        window.dataModel()->model(0)->setModified(false); // no prompt on close
    }

    {
        // Two languages: a title from the common parts of the names, a column per language.
        MainWindow window;
        window.show();
        CHECK(window.openFiles({de, pl}));
        CHECK(window.windowTitle() == QStringLiteral("app_{de,pl}.ts[*] - Nt Linguist"));
        CHECK(window.contextView()->model()->columnCount() == 4);
        CHECK(window.messageView()->model()->headerData(2, Qt::Horizontal).toString() == QStringLiteral("Source text"));
        CHECK(window.messageView()->model()->index(0, 2).data().toString() == QStringLiteral("&Open file"));
        CHECK(!window.messageView()->isColumnHidden(2));
        CHECK(window.messageView()->columnWidth(2) > 100);
        CHECK(window.dataModel()->model(1)->languageName() == QStringLiteral("polski"));
        CHECK(window.dataModel()->model(1)->formNames().size() == 3);
        // With two languages, each warning names its language.
        window.setCurrentMessage(0, 3);
        CHECK(window.warningsView()->count() == 2);
        CHECK(window.warningsView()->count() == 2 &&
              window.warningsView()->item(0)->text() == QStringLiteral("Deutsch (Deutschland): ") + kWhitespace &&
              window.warningsView()->item(1)->text() == QStringLiteral("polski: ") + kWhitespace);
        CHECK(window.statusBar()->currentMessage() == QStringLiteral("Deutsch (Deutschland): ") + kWhitespace);
        // Ctrl+2 puts the second guess, "&Open file" of Editor, in the translation of "Open file" of Other.
        window.setCurrentMessage(1, 0);
        CHECK(window.phraseView()->model()->index(1, 0).data().toString() == QStringLiteral("&Open file"));
        window.messageEditor()->focusTranslation(0);
        if (FormatTextEdit *e = window.messageEditor()->currentEditor())
            e->clear();
        CHECK(window.dataModel()->message(1, 0, 0)->translations.value(0).isEmpty());
        window.action(QStringLiteral("actionGuess2"))->trigger();
        CHECK(window.dataModel()->message(1, 0, 0)->translations.value(0) == QStringLiteral("Datei öffnen"));
        window.dataModel()->model(0)->setModified(false); // no prompt on close
        window.action(QStringLiteral("actionCloseAll"))->trigger();
        CHECK(window.dataModel()->modelCount() == 0);
        CHECK(window.windowTitle() == QStringLiteral("Nt Linguist[*]"));
    }

    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    else
        std::printf("all linguist app tests passed\n");
    return g_failures ? 1 : 0;
}
