// MIT License - see LICENSE
//
// Tests for the main window of ntlinguist: opening TS files, the context and string views, the editor, Done and
// Next, and saving. The window is on the offscreen platform. What is saved was compared with what Qt Linguist saves
// after the same steps: it changes only the two translations that were finished.
#include "batchtranslationdialog.h"
#include "datamodel.h"
#include "finddialog.h"
#include "formpreviewview.h"
#include "mainwindow.h"
#include "messageeditor.h"
#include "phrasebook.h"
#include "phrasebookbox.h"
#include "printout.h"
#include "sourcecodeview.h"
#include "statisticsdialog.h"
#include "translationsettingsdialog.h"
#include "validator.h"

#include <QtCore/QtCore>
#include <QtGui/QtGui>
#include <QtPrintSupport/qprinter.h>
#include <QtWidgets/QtWidgets>

#include <cmath>
#include <cstdio>
#include <functional>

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

// The phrases of `qph` (the body of a phrase book) as one book.
static PhraseIndex phraseIndex(const QString &dir, const char *qph, PhraseBook *book) {
    const QString file = writeFile(dir + QStringLiteral("/index.qph"),
                                   QByteArray("<!DOCTYPE QPH>\n<QPH language=\"de\">\n") + qph + "</QPH>\n");
    CHECK(book->load(file, nullptr));
    return PhraseIndex({book});
}

static QString rows(const QList<Phrase> &phrases) {
    QStringList out;
    for (const Phrase &p : phrases)
        out.append(p.source + QLatin1Char('=') + p.target);
    return out.join(QLatin1String("; "));
}

// Phrase matching and the Phrase matches warning, with the cases recorded from Qt Linguist 6.10.
static void testPhraseBooks() {
    QTemporaryDir dir;
    CHECK(phraseWords(QStringLiteral("Open &File...")) ==
          QStringList({QStringLiteral("open"), QStringLiteral("file")}));
    CHECK(phraseWords(QStringLiteral("Dru&cken, e-Mail %1")) ==
          QStringList({QStringLiteral("drucken"), QStringLiteral("e"), QStringLiteral("mail"), QStringLiteral("1")}));
    PhraseBook book;
    PhraseIndex index = phraseIndex(dir.path(),
                                    "<phrase><source>open</source><target>öffnen</target><definition>verb</definition>"
                                    "</phrase>\n"
                                    "<phrase><source>File</source><target>Datei</target></phrase>\n"
                                    "<phrase><source>Open file</source><target>Datei öffnen</target></phrase>\n"
                                    "<phrase><source>Save...</source><target>Speichern...</target></phrase>\n"
                                    "<phrase><source>&amp;Print</source><target>&amp;Drucken</target></phrase>\n"
                                    "<phrase><source>files</source><target>Dateien</target></phrase>\n"
                                    "<phrase><source>the</source><target>der</target></phrase>\n"
                                    "<phrase><source>a</source><target>ein</target></phrase>\n"
                                    "<phrase><source>set</source><target>setzen</target></phrase>\n"
                                    "<phrase><source>save</source><target>sichern</target></phrase>\n"
                                    "<phrase><source>Save</source><target>speichern</target></phrase>\n"
                                    "<phrase><source>e-mail</source><target>E-Mail</target></phrase>\n",
                                    &book);
    CHECK(book.phrases().size() == 12 && book.phrases().at(0).definition == QStringLiteral("verb"));
    const auto matches = [&](const char *source) { return rows(index.matches(QString::fromUtf8(source))); };
    // By words in the order of the source text; at one word, the phrase added last first; a phrase each time a word
    // it starts with comes.
    CHECK(matches("Open file") == QStringLiteral("Open file=Datei öffnen; open=öffnen; File=Datei"));
    CHECK(matches("Open File...") == matches("Open file"));
    CHECK(matches("Open-file") == matches("Open file"));
    CHECK(matches("openfile").isEmpty());
    CHECK(matches("Profile settings").isEmpty());
    CHECK(matches("Save") == QStringLiteral("Save=speichern; save=sichern; Save...=Speichern..."));
    CHECK(matches("&Print") == QStringLiteral("&Print=&Drucken"));
    CHECK(matches("Print") == QStringLiteral("&Print=&Drucken"));
    CHECK(matches("Open the files") == QStringLiteral("open=öffnen; the=der; files=Dateien"));
    CHECK(matches("file open") == QStringLiteral("File=Datei; open=öffnen"));
    CHECK(matches("Set up") == QStringLiteral("set=setzen"));
    CHECK(matches("Reset").isEmpty());
    CHECK(matches("a") == QStringLiteral("a=ein"));
    CHECK(matches("Send e-mail") == QStringLiteral("e-mail=E-Mail"));
    CHECK(matches("Open file and open") ==
          QStringLiteral("Open file=Datei öffnen; open=öffnen; File=Datei; Open file=Datei öffnen; open=öffnen"));

    // The warning: only for a phrase that is the whole source text, whose translation is missing.
    PhraseBook book2;
    index = phraseIndex(dir.path(),
                        "<phrase><source>alpha</source><target>A1</target></phrase>\n"
                        "<phrase><source>Bravo</source><target>B1</target></phrase>\n"
                        "<phrase><source>charlie delta</source><target>CD</target></phrase>\n"
                        "<phrase><source>save</source><target>sichern</target></phrase>\n"
                        "<phrase><source>Save</source><target>speichern</target></phrase>\n"
                        "<phrase><source>&amp;Print</source><target>&amp;Drucken</target></phrase>\n"
                        "<phrase><source>go now</source><target>jetzt los</target></phrase>\n"
                        "<phrase><source>Stop.</source><target>Halt</target></phrase>\n"
                        "<phrase><source>beta %1</source><target>B1</target></phrase>\n",
                        &book2);
    const auto warn = [&](const char *source, const char *translation) {
        return index.warning(QString::fromUtf8(source), {QString::fromUtf8(translation)});
    };
    const QString ignored = QStringLiteral("A phrase book suggestion for '%1' was ignored.");
    CHECK(warn("alpha", "x") == ignored.arg(QStringLiteral("alpha")));
    CHECK(warn("Alpha.", "x.") == ignored.arg(QStringLiteral("alpha")));
    CHECK(warn("ALPHA", "x") == ignored.arg(QStringLiteral("alpha")));
    CHECK(warn("alpha", "a1").isEmpty());
    CHECK(warn("go alpha", "x").isEmpty());
    CHECK(warn("alpha Bravo", "x").isEmpty());
    CHECK(warn("alpha alpha", "x").isEmpty());
    CHECK(warn("bravo", "x") == ignored.arg(QStringLiteral("bravo")));
    CHECK(warn("Charlie delta", "x") == ignored.arg(QStringLiteral("charlie")));
    CHECK(warn("go charlie delta", "x").isEmpty());
    CHECK(warn("save", "speichern").isEmpty());
    CHECK(warn("Save", "sichern").isEmpty());
    CHECK(warn("SAVE", "x") == ignored.arg(QStringLiteral("save")));
    CHECK(warn("&Print", "Dru&cken").isEmpty());
    CHECK(warn("Print", "Drucken").isEmpty());
    CHECK(warn("PRINT", "Druck") == ignored.arg(QStringLiteral("print")));
    CHECK(warn("Go now", "Jetzt los").isEmpty());
    CHECK(warn("Go, now", "x") == ignored.arg(QStringLiteral("go")));
    CHECK(warn("go  now", "jetzt  los").isEmpty());
    CHECK(warn("Stop", "x") == ignored.arg(QStringLiteral("stop")));
    CHECK(warn("Stop.", "Halt.").isEmpty());
    CHECK(warn("beta %1", "x") == ignored.arg(QStringLiteral("beta")));

    // Saved as Qt Linguist saves it: the source language first, the locale names as lupdate makes them.
    const QString file = writeFile(dir.filePath(QStringLiteral("book4.qph")),
                                   "<!DOCTYPE QPH>\n<QPH language=\"de_AT\" sourcelanguage=\"en\">\n<phrase><source>"
                                   "alpha</source><target>A1</target><definition>d &amp; e</definition></phrase>\n"
                                   "</QPH>\n");
    PhraseBook saved;
    CHECK(saved.load(file, nullptr));
    CHECK(saved.language() == QStringLiteral("de_AT") && saved.sourceLanguage() == QStringLiteral("en_US"));
    CHECK(!saved.isModified());
    saved.append({QStringLiteral("&Print"), QStringLiteral("Dru&cken"), QString()});
    CHECK(saved.isModified());
    CHECK(saved.save(QString(), nullptr) && !saved.isModified());
    CHECK(readFile(file) == QByteArray("<!DOCTYPE QPH>\n<QPH sourcelanguage=\"en_US\" language=\"de_AT\">\n"
                                       "<phrase>\n    <source>alpha</source>\n    <target>A1</target>\n"
                                       "    <definition>d &amp; e</definition>\n</phrase>\n"
                                       "<phrase>\n    <source>&amp;Print</source>\n    <target>Dru&amp;cken</target>\n"
                                       "</phrase>\n</QPH>\n"));
    PhraseBook empty;
    CHECK(empty.save(dir.filePath(QStringLiteral("new.qph")), nullptr));
    CHECK(readFile(dir.filePath(QStringLiteral("new.qph"))) == QByteArray("<!DOCTYPE QPH>\n<QPH>\n</QPH>\n"));

    // The settings dialog: "de" shows as German in Germany, POSIX for none; what is not changed is given back as it is.
    TranslationSettingsDialog settings;
    settings.setSettings(QStringLiteral("app_de"), QStringLiteral("de"), QString());
    CHECK(settings.windowTitle() == QStringLiteral("Settings for 'app_de' - Nt Linguist"));
    auto *tgtLanguage = settings.findChild<QComboBox *>(QStringLiteral("tgtCbLanguageList"));
    auto *tgtTerritory = settings.findChild<QComboBox *>(QStringLiteral("tgtCbCountryList"));
    auto *srcLanguage = settings.findChild<QComboBox *>(QStringLiteral("srcCbLanguageList"));
    CHECK(tgtLanguage && tgtTerritory && srcLanguage);
    if (tgtLanguage && tgtTerritory && srcLanguage) {
        CHECK(tgtLanguage->currentText() == QStringLiteral("German (Deutsch)"));
        CHECK(tgtTerritory->currentText() == QStringLiteral("Germany (Deutschland)"));
        CHECK(tgtTerritory->itemText(0) == QStringLiteral("Any Territory"));
        CHECK(srcLanguage->currentText() == QStringLiteral("POSIX") &&
              srcLanguage->itemText(0) == srcLanguage->currentText());
        CHECK(srcLanguage->findText(QStringLiteral("English")) > 0);
        CHECK(settings.language() == QStringLiteral("de") && settings.sourceLanguage().isEmpty());
        const int austria = tgtTerritory->findText(QStringLiteral("Austria (Österreich)"));
        CHECK(austria > 0);
        tgtTerritory->setCurrentIndex(austria);
        CHECK(settings.language() == QStringLiteral("de_AT"));
        tgtTerritory->setCurrentIndex(0);
        CHECK(settings.language() == QStringLiteral("de"));
        srcLanguage->setCurrentIndex(srcLanguage->findText(QStringLiteral("English")));
        CHECK(settings.sourceLanguage() == QStringLiteral("en"));
        // A language Nt does not know stays as its code.
        settings.setSettings(QStringLiteral("x"), QStringLiteral("am_ET"), QString());
        CHECK(tgtLanguage->currentText() == QStringLiteral("am") &&
              tgtTerritory->currentText() == QStringLiteral("ET"));
        CHECK(settings.language() == QStringLiteral("am_ET"));
    }
}

// Find and Search And Translate, replaying sessions recorded from Qt Linguist 6.10 on the same file.
static void testFind(const QString &dir) {
    const char ts[] = R"(<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="de">
<context>
    <name>Main</name>
    <message>
        <location filename="main.cpp" line="1"/>
        <source>Open file</source>
        <translation>Öffne</translation>
    </message>
    <message>
        <location filename="main.cpp" line="2"/>
        <source>Quit now</source>
        <translation>Jetzt</translation>
    </message>
    <message>
        <location filename="main.cpp" line="3"/>
        <source>Quit now </source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="4"/>
        <source>file open</source>
        <translation>x</translation>
    </message>
    <message>
        <location filename="main.cpp" line="5"/>
        <source>OPEN</source>
        <translation>x</translation>
    </message>
    <message>
        <location filename="main.cpp" line="6"/>
        <source>Send e-mail</source>
        <translation>Senden</translation>
    </message>
    <message>
        <location filename="main.cpp" line="7"/>
        <source>Quit now  </source>
        <translation>beenden jetzt</translation>
    </message>
    <message>
        <location filename="main.cpp" line="8"/>
        <source>Print</source>
        <translation>Dru&amp;cken</translation>
    </message>
    <message>
        <location filename="main.cpp" line="9"/>
        <source>&amp;Print</source>
        <translation>Drucken</translation>
    </message>
    <message>
        <location filename="main.cpp" line="10"/>
        <source>Save the file</source>
        <translation>Datei speichern</translation>
    </message>
    <message>
        <location filename="main.cpp" line="11"/>
        <source>Save it</source>
        <translation>Sichern</translation>
    </message>
    <message>
        <location filename="main.cpp" line="12"/>
        <source>Open file and open</source>
        <translation>Datei öffnen und</translation>
    </message>
    <message>
        <location filename="main.cpp" line="13"/>
        <source>Quit now   </source>
        <translation type="unfinished">Beenden</translation>
    </message>
</context>
</TS>
)";
    const QString file = writeFile(dir + QStringLiteral("/find_de.ts"), QByteArray(ts));
    MainWindow window;
    CHECK(window.openFiles({file}));
    window.setCurrentMessage(0, 0);
    CHECK(window.action(QStringLiteral("actionFind"))->isEnabled());
    CHECK(!window.action(QStringLiteral("actionFindNext"))->isEnabled());
    FindDialog *dialog = window.findDialog();
    auto *findNext = dialog->findChild<QPushButton *>(QStringLiteral("findNxt"));
    CHECK(findNext && !findNext->isEnabled());
    // Clicks the OK of the next message box and records its text.
    QString boxText;
    const auto answerNext = [&boxText](QMessageBox::StandardButton button) {
        QTimer::singleShot(0, [&boxText, button] {
            auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            boxText = box ? box->text() : QString();
            if (box && box->button(button))
                box->button(button)->click();
        });
    };
    // The messages one Find Next after another stops at, from the first message, and whether the last wrapped.
    const auto walk = [&](const QString &text, int steps, const std::function<void()> &options = {}) {
        window.setCurrentMessage(0, 0);
        window.statusBar()->clearMessage();
        dialog->findWhat()->setText(text);
        for (QCheckBox *c : dialog->findChildren<QCheckBox *>())
            c->setChecked(c->objectName() == QStringLiteral("comments") ||
                          c->objectName() == QStringLiteral("sourceText") ||
                          c->objectName() == QStringLiteral("translations") ||
                          c->objectName() == QStringLiteral("ignoreAccelerators"));
        dialog->findChild<QComboBox *>(QStringLiteral("statusFilter"))->setCurrentIndex(0);
        if (options)
            options();
        dialog->find();
        QList<int> stops;
        if (findNext)
            findNext->click();
        stops.append(window.currentMessage());
        for (int i = 1; i < steps; ++i) {
            window.action(QStringLiteral("actionFindNext"))->trigger();
            stops.append(window.currentMessage());
        }
        return stops;
    };
    CHECK(walk(QStringLiteral("open"), 4) == QList<int>({3, 4, 11, 0}));
    CHECK(window.statusBar()->currentMessage() == QStringLiteral("Search wrapped."));
    CHECK(!dialog->isVisible()); // a found text closes the dialog
    CHECK(window.action(QStringLiteral("actionFindNext"))->isEnabled());
    CHECK(walk(QStringLiteral("drucken"), 3) == QList<int>({7, 8, 7}));
    CHECK(walk(QStringLiteral("drucken"), 2, [&] {
              dialog->findChild<QCheckBox *>(QStringLiteral("ignoreAccelerators"))->setChecked(false);
          }) == QList<int>({8, 8}));
    CHECK(walk(QStringLiteral("OPEN"), 2, [&] {
              dialog->findChild<QCheckBox *>(QStringLiteral("matchCase"))->setChecked(true);
          }) == QList<int>({4, 4}));
    CHECK(walk(QStringLiteral("o.en$"), 3, [&] {
              dialog->findChild<QCheckBox *>(QStringLiteral("useRegExp"))->setChecked(true);
          }) == QList<int>({3, 4, 11}));
    CHECK(walk(QStringLiteral("open"), 3, [&] {
              dialog->findChild<QComboBox *>(QStringLiteral("statusFilter"))->setCurrentIndex(1);
          }) == QList<int>({3, 4, 11}));
    // Find Previous goes the other way.
    window.setCurrentMessage(0, 4);
    window.action(QStringLiteral("actionFindPrev"))->trigger();
    CHECK(window.currentMessage() == 3);
    // Nothing found: a message, and the dialog stays.
    answerNext(QMessageBox::Ok);
    CHECK(walk(QStringLiteral("zzz"), 1) == QList<int>({0}));
    CHECK(boxText == QStringLiteral("Cannot find the string 'zzz'."));
    CHECK(dialog->isVisible());
    answerNext(QMessageBox::Ok);
    walk(QStringLiteral("open"), 1,
         [&] { dialog->findChild<QCheckBox *>(QStringLiteral("sourceText"))->setChecked(false); });
    CHECK(boxText == QStringLiteral("Cannot find the string 'open'."));
    answerNext(QMessageBox::Ok);
    walk(QStringLiteral("open"), 1,
         [&] { dialog->findChild<QComboBox *>(QStringLiteral("statusFilter"))->setCurrentIndex(2); });
    CHECK(boxText == QStringLiteral("Cannot find the string 'open'."));
    dialog->hide();

    // Search And Translate: whole source texts, case ignored; Translate makes the translation unfinished unless asked.
    window.action(QStringLiteral("actionSearchAndTranslate"))->trigger();
    TranslateDialog *translate = window.translateDialog();
    CHECK(translate->isVisible() &&
          translate->windowTitle() == QStringLiteral("Search And Translate in 'find_de' - Nt Linguist"));
    translate->findWhat()->setText(QStringLiteral("open file"));
    translate->translateTo()->setText(QStringLiteral("NEU"));
    window.setCurrentMessage(0, 4);
    CHECK(window.translateFindNext() && window.currentMessage() == 0);
    answerNext(QMessageBox::No);
    window.translateCurrent();
    CHECK(boxText == QStringLiteral("No more occurrences of 'open file'. Start over?"));
    CHECK(window.dataModel()->message(0, 0, 0)->translations.value(0) == QStringLiteral("NEU"));
    CHECK(window.dataModel()->state(0, 0, 0) == State::Unfinished);
    // Translate All: "quit now" is only "Quit now", not "Quit now " and the others.
    translate->findWhat()->setText(QStringLiteral("quit now"));
    translate->findChild<QCheckBox *>(QStringLiteral("ckMarkFinished"))->setChecked(true);
    answerNext(QMessageBox::Ok);
    translate->findChild<QPushButton *>(QStringLiteral("translateAll"))->click();
    CHECK(boxText == QStringLiteral("Translated 1 entry(s)"));
    CHECK(window.dataModel()->message(0, 1, 0)->translations.value(0) == QStringLiteral("NEU") &&
          window.dataModel()->state(0, 1, 0) == State::Finished);
    CHECK(window.dataModel()->message(0, 2, 0)->translations.value(0).isEmpty());
    translate->hide();
    window.dataModel()->model(0)->setModified(false);
}

// Batch Translation, replaying runs recorded from Qt Linguist 6.10 with the same file and phrase books.
static void testBatchTranslation(const QString &dir) {
    const QString ts =
        writeFile(dir + QStringLiteral("/batch_de.ts"), QByteArray(R"(<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="de_DE">
<context>
    <name>Main</name>
    <message>
        <location filename="main.cpp" line="1"/>
        <source>Open file</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="2"/>
        <source>open file</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="3"/>
        <source>OPEN FILE</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="4"/>
        <source>Open file </source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="5"/>
        <source>&amp;Print</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="6"/>
        <source>Print</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="7"/>
        <source>Save</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="8"/>
        <source>save</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="9"/>
        <source>Stop</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="10"/>
        <source>Stop.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="11"/>
        <source>Quit</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="12"/>
        <source>now</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="13"/>
        <source>go now</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="14"/>
        <source>alpha</source>
        <translation>x</translation>
    </message>
    <message>
        <location filename="main.cpp" line="15"/>
        <source>Quit now</source>
        <translation type="unfinished">alt</translation>
    </message>
    <message>
        <location filename="main.cpp" line="16"/>
        <source>e-mail</source>
        <translation type="unfinished"></translation>
    </message>
</context>
</TS>
)"));
    const QString a = writeFile(dir + QStringLiteral("/a.qph"), QByteArray(R"(<!DOCTYPE QPH>
<QPH language="de">
<phrase><source>alpha</source><target>A1</target></phrase>
<phrase><source>save</source><target>sichern</target></phrase>
<phrase><source>Save</source><target>speichern</target></phrase>
<phrase><source>&amp;Print</source><target>&amp;Drucken</target></phrase>
<phrase><source>go now</source><target>jetzt los</target></phrase>
<phrase><source>Stop.</source><target>Halt</target></phrase>
<phrase><source>Quit</source><target>Ende</target></phrase>
<phrase><source>Quit</source><target>Schluss</target></phrase>
</QPH>
)"));
    const QString b = writeFile(dir + QStringLiteral("/b.qph"), QByteArray(R"(<!DOCTYPE QPH>
<QPH language="de">
<phrase><source>open</source><target>öffnen</target><definition>verb</definition></phrase>
<phrase><source>File</source><target>Datei</target></phrase>
<phrase><source>Open file</source><target>Datei öffnen</target></phrase>
<phrase><source>&amp;Print</source><target>&amp;Drucken</target></phrase>
<phrase><source>Quit</source><target>Beenden</target></phrase>
<phrase><source>save</source><target>sichern</target></phrase>
<phrase><source>Save</source><target>speichern</target></phrase>
<phrase><source>e-mail</source><target>E-Mail</target></phrase>
<phrase><source>now</source><target>jetzt</target></phrase>
</QPH>
)"));
    // The translation and whether it is finished, for each message after a run with the given options.
    const auto run = [&](bool markFinished, bool retranslate, bool translateFinished, bool bFirst, int *count) {
        MainWindow window;
        CHECK(window.openFiles({ts}));
        CHECK(window.openPhraseBook(a) && window.openPhraseBook(b));
        window.action(QStringLiteral("actionBatchTranslation"))->trigger();
        BatchTranslationDialog *dialog = window.batchTranslationDialog();
        CHECK(dialog->isVisible() &&
              dialog->windowTitle() == QStringLiteral("Batch Translation of 'batch_de' - Nt Linguist"));
        CHECK(dialog->phraseBookList()->model()->rowCount() == 2 &&
              dialog->phraseBookList()->model()->index(0, 0).data().toString() == QStringLiteral("a.qph") &&
              dialog->phraseBookList()->model()->index(0, 0).data(Qt::CheckStateRole).toInt() == Qt::Checked);
        dialog->findChild<QCheckBox *>(QStringLiteral("ckMarkFinished"))->setChecked(markFinished);
        dialog->findChild<QCheckBox *>(QStringLiteral("ckTranslateTranslated"))->setChecked(retranslate);
        dialog->findChild<QCheckBox *>(QStringLiteral("ckTranslateFinished"))->setChecked(translateFinished);
        if (bFirst) {
            dialog->phraseBookList()->setCurrentIndex(dialog->phraseBookList()->model()->index(1, 0));
            dialog->findChild<QPushButton *>(QStringLiteral("moveUpButton"))->click();
            CHECK(dialog->phraseBookList()->model()->index(0, 0).data().toString() == QStringLiteral("b.qph"));
        }
        QString boxText;
        QTimer::singleShot(0, [&boxText] {
            auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            CHECK(box && box->windowTitle() == QStringLiteral("Linguist batch translator"));
            boxText = box ? box->text() : QString();
            if (box)
                box->button(QMessageBox::Ok)->click();
        });
        dialog->findChild<QPushButton *>(QStringLiteral("runButton"))->click();
        CHECK(dialog->isVisible()); // it stays open
        *count = boxText.section(QLatin1Char(' '), 2, 2).toInt();
        CHECK(boxText == QStringLiteral("Batch translated %1 entries").arg(*count));
        QStringList out;
        for (int i = 0; i < int(window.dataModel()->contexts().at(0).messages.size()); ++i) {
            const Message *m = window.dataModel()->message(0, i, 0);
            out.append((m->type == Message::Type::Finished ? QStringLiteral("F:") : QStringLiteral("U:")) +
                       m->translations.value(0));
        }
        window.dataModel()->model(0)->setModified(false);
        for (PhraseBook *book : window.phraseBooks())
            CHECK(!book->isModified());
        return out.join(QLatin1Char('|'));
    };
    int count = 0;
    // Exact source texts only: "open file", "Print" and "Stop" stay; "Save" and "save" each get their own.
    CHECK(run(true, false, false, false, &count) ==
          QStringLiteral("F:Datei öffnen|U:|U:|U:|F:&Drucken|U:|F:speichern|F:sichern|U:|F:Halt|F:Ende|F:jetzt|"
                         "F:jetzt los|F:x|U:alt|F:E-Mail"));
    CHECK(count == 9);
    // The order of the books decides: b.qph first gives "Quit" its "Beenden".
    CHECK(run(true, false, false, true, &count).contains(QStringLiteral("|F:Beenden|")));
    // Finished and translated entries too: "alpha" gets "A1"; unfinished if not to be marked finished.
    CHECK(run(true, true, true, false, &count).contains(QStringLiteral("|F:A1|")) && count == 10);
    CHECK(run(false, true, true, false, &count) ==
          QStringLiteral("U:Datei öffnen|U:|U:|U:|U:&Drucken|U:|U:speichern|U:sichern|U:|U:Halt|U:Ende|U:jetzt|"
                         "U:jetzt los|U:A1|U:alt|U:E-Mail"));
}

// Statistics, with the figures Qt Linguist 6.10 shows for the same files.
static void testStatistics(const QString &dir) {
    const QString ts =
        writeFile(dir + QStringLiteral("/stats_de.ts"), QByteArray(R"(<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="de_DE">
<context>
    <name>Main</name>
    <message>
        <location filename="main.cpp" line="1"/>
        <source>Open file</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="2"/>
        <source>open file</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="3"/>
        <source>OPEN FILE</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="4"/>
        <source>Open file </source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="5"/>
        <source>&amp;Print</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="6"/>
        <source>Print</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="7"/>
        <source>Save</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="8"/>
        <source>save</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="9"/>
        <source>Stop</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="10"/>
        <source>Stop.</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="11"/>
        <source>Quit</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="12"/>
        <source>now</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="13"/>
        <source>go now</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="main.cpp" line="14"/>
        <source>alpha</source>
        <translation>x</translation>
    </message>
    <message>
        <location filename="main.cpp" line="15"/>
        <source>Quit now</source>
        <translation type="unfinished">alt</translation>
    </message>
    <message>
        <location filename="main.cpp" line="16"/>
        <source>e-mail</source>
        <translation type="unfinished"></translation>
    </message>
</context>
</TS>
)"));
    MainWindow window;
    CHECK(window.openFiles({ts}));
    window.action(QStringLiteral("actionStatistics"))->trigger();
    StatisticsDialog *d = window.statisticsDialog();
    CHECK(d->isVisible() && d->windowTitle() == QStringLiteral("Statistics"));
    const QStringList names = {"charsSourceTextbox",          "charsSpacesSourceTextbox",
                               "wordsSourceTextbox",          "charsFinishedTextbox",
                               "charsSpacesFinishedTextbox",  "wordsFinishedTextbox",
                               "charsUnfinishedTextbox",      "charsSpacesUnfinishedTextbox",
                               "wordsUnfinishedTextbox",      "totalMessagesTextbox",
                               "totalFinishedTextbox",        "finishedWithoutWarningsTextbox",
                               "finishedWithWarningsTextbox", "unfinishedNoObsTextbox",
                               "unfinishedNoWarningsTextbox", "unfinishedWithWarningsTextbox",
                               "totalWithObsoleteTextbox"};
    const auto figures = [&] {
        QStringList out;
        for (const QString &n : names)
            out.append(d->figure(n));
        return out.join(QLatin1Char(' '));
    };
    CHECK(figures() == QStringLiteral("90 97 23 1 1 1 3 3 1 16 1 1 0 15 15 0 16"));
    // It follows the file: "alpha" (finished "x") gets a translation that warns.
    window.dataModel()->setTranslation(0, 13, 0, 0, QStringLiteral("x."));
    window.dataModel()->setFinished(0, 13, 0, true);
    CHECK(d->figure(QStringLiteral("charsFinishedTextbox")) == QStringLiteral("2") &&
          d->figure(QStringLiteral("finishedWithWarningsTextbox")) == QStringLiteral("1"));
    window.dataModel()->model(0)->setModified(false);
    d->hide();

    // How words and characters are counted, text by text (source words, characters, with spaces).
    const std::pair<const char *, const char *> cases[] = {
        {"e-mail", "2 6 6"},
        {"it&apos;s", "2 4 4"},
        {"a,b", "2 3 3"},
        {"%1 files", "2 7 8"},
        {"...", "0 3 3"},
        {"x  y", "2 2 4"},
        {"Ünïcödé wörd", "2 11 12"},
        {"a_b", "1 3 3"},
        {"3.5 kg", "3 5 6"},
        {"&amp;Open", "1 5 5"},
        {"日本語 テキスト", "2 7 8"},
        {"tab&#9;x", "2 4 5"},
        {"a/b", "2 3 3"},
        {"-", "0 1 1"},
        {"Open file ", "2 8 10"},
        {"a&amp;b", "2 3 3"},
        {"%n file(s)", "3 9 10"},
        {"&lt;b&gt;bold&lt;/b&gt;", "3 11 11"},
    };
    for (const auto &[text, expected] : cases) {
        const QString file =
            writeFile(dir + QStringLiteral("/words_de.ts"),
                      QByteArray("<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<!DOCTYPE TS>\n<TS "
                                 "version=\"2.1\" language=\"de_DE\">\n<context>\n<name>M</name>\n"
                                 "<message>\n<source>") +
                          text + "</source>\n<translation>" + text + "</translation>\n</message>\n</context>\n</TS>\n");
        MultiDataModel data;
        QString error;
        CHECK(data.open(file, false, &error));
        if (!error.isEmpty())
            std::printf("  %s\n", qPrintable(error));
        const MultiDataModel::Statistics s = data.statistics();
        const QString got =
            QStringLiteral("%1 %2 %3").arg(s.sourceWords).arg(s.sourceChars).arg(s.sourceCharsWithSpaces);
        if (got != QLatin1String(expected))
            std::printf("  words of '%s': %s, expected %s\n", text, qPrintable(got), expected);
        CHECK(got == QLatin1String(expected));
        CHECK(s.finishedWords == s.sourceWords && s.finishedChars == s.sourceChars);
    }
}

// Printing: the layout is checked against what Qt Linguist 6.10 prints on A4 (731 x 1096 units inside its margins),
// read from its PDF; the window prints a file and a phrase book to PDF.
static void testPrint(const QString &dir) {
    // Every character 7 units wide, so that nothing wraps unless meant to.
    const PrintLayout::Advance advance = [](PrintLayout::Font, const QString &text) { return int(text.size()) * 7; };
    using Font = PrintLayout::Font;
    const auto textAt = [](const PrintLayout::Page &page, const QString &text) {
        for (const PrintLayout::Text &t : page.texts)
            if (t.text == text)
                return t;
        return PrintLayout::Text{};
    };
    const auto rules = [](const PrintLayout::Page &page, bool thick) {
        QList<int> out;
        for (const PrintLayout::Rule &r : page.rules)
            if (r.thick == thick)
                out.append(r.y);
        return out;
    };
    {
        PrintLayout layout(731, 1096, advance);
        layout.setHeader(QStringLiteral("app_de.ts"), QStringLiteral("Sun Dec 13 11:20:17 2026"));
        layout.addContext(QStringLiteral("Main"));
        layout.addMessage(QStringLiteral("Open"), QString(), {QStringLiteral("Öffnen")}, QStringLiteral("finished"));
        layout.addMessage(QStringLiteral("Open "), QStringLiteral("adjective"), {QStringLiteral("Offen")},
                          QStringLiteral("unfinished"));
        layout.addMessage(QStringLiteral("Save"), QString(), {QStringLiteral("Speichern")}, QStringLiteral("finished"));
        layout.addMessage(QStringLiteral("%n file(s)"), QString(),
                          {QStringLiteral("%n Datei"), QStringLiteral("%n Dateien")}, QStringLiteral("finished"));
        layout.addMessage(QStringLiteral("%n item(s)"), QString(), {QStringLiteral("%n Element"), QString()},
                          QStringLiteral("unfinished"));
        layout.addMessage(QStringLiteral("Old text"), QString(), {QStringLiteral("Alter Text")},
                          QStringLiteral("obsolete"));
        layout.addMessage(QStringLiteral("Line one\nLine two"), QString(), {QStringLiteral("Zeile eins\nZeile zwei")},
                          QStringLiteral("finished"));
        layout.addMessage(QStringLiteral("Last"), QString(), {QString()}, QStringLiteral("unfinished"));
        layout.addContext(QStringLiteral("Second::Ctx"));
        layout.addMessage(QStringLiteral("Item 0"), QString(), {QString()}, QStringLiteral("unfinished"));
        layout.addMessage(QStringLiteral("Item 1"), QString(), {QStringLiteral("Eintrag 1")},
                          QStringLiteral("finished"));
        CHECK(layout.pages().size() == 1);
        const PrintLayout::Page &page = layout.pages().first();
        // The header: the name and the page number at the top, the date under them, a rule.
        CHECK(textAt(page, QStringLiteral("app_de.ts")).rect.topLeft() == QPoint(0, 0));
        const PrintLayout::Text number = textAt(page, QStringLiteral("1"));
        CHECK(number.alignRight && number.rect.right() + 1 == 731 && number.rect.top() == 0);
        const PrintLayout::Text date = textAt(page, QStringLiteral("Sun Dec 13 11:20:17 2026"));
        CHECK(date.font == Font::Small && date.rect.top() == 15);
        const PrintLayout::Text context = textAt(page, QStringLiteral("Context: Main"));
        CHECK(context.font == Font::Bold && context.rect.topLeft() == QPoint(0, 48));
        // The rows: the source at 0, the translation at 321, the state right aligned at 729.
        const PrintLayout::Text open = textAt(page, QStringLiteral("Open"));
        const PrintLayout::Text offnen = textAt(page, QStringLiteral("Öffnen"));
        const PrintLayout::Text finished = textAt(page, QStringLiteral("finished"));
        CHECK(open.rect.topLeft() == QPoint(0, 78) && offnen.rect.topLeft() == QPoint(321, 78));
        CHECK(finished.alignRight && finished.rect.right() + 1 == 729 && finished.rect.top() == 78);
        const PrintLayout::Text adjective = textAt(page, QStringLiteral("adjective"));
        CHECK(adjective.font == Font::Italic && adjective.rect.topLeft() == QPoint(29, 118));
        CHECK(textAt(page, QStringLiteral("%n Dateien")).rect.topLeft() == QPoint(321, 175));
        CHECK(textAt(page, QStringLiteral("Old text")).rect.top() == 232);
        CHECK(textAt(page, QStringLiteral("Line two")).rect.top() == 268);
        CHECK(textAt(page, QStringLiteral("Last")).rect.top() == 289);
        CHECK(textAt(page, QStringLiteral("Context: Second::Ctx")).rect.top() == 328);
        CHECK(textAt(page, QStringLiteral("Item 0")).rect.top() == 358);
        CHECK(textAt(page, QStringLiteral("Item 1")).rect.top() == 379);
        CHECK(rules(page, true) == (QList<int>{34, 74, 324, 354}));
        CHECK(rules(page, false) == (QList<int>{97, 137, 158, 194, 230, 251, 287, 377}));
    }
    // Where a page ends: a lead message of k + 1 lines, then one-line (and three-line) messages; the top of the last
    // row on the first page, as Qt Linguist breaks them.
    const auto lastTop = [&](int lead, int lines) {
        PrintLayout layout(731, 1096, advance);
        layout.addContext(QStringLiteral("C"));
        QStringList leadLines;
        for (int i = 0; i <= lead; ++i)
            leadLines.append(QStringLiteral("Lead %1").arg(i));
        layout.addMessage(leadLines.join(QLatin1Char('\n')), QString(), {QStringLiteral("x")},
                          QStringLiteral("finished"));
        for (int i = 0; i < 80; ++i)
            layout.addMessage(QStringLiteral("Row %1").arg(i) + QString(QStringLiteral("\na")).repeated(lines - 1),
                              QString(), {QStringLiteral("y")}, QStringLiteral("finished"));
        int top = -1;
        for (const PrintLayout::Text &t : layout.pages().first().texts)
            if (t.text == QLatin1String("y"))
                top = t.rect.top();
        const bool nextAtTop =
            layout.pages().size() > 1 && textAt(layout.pages().at(1), QStringLiteral("y")).rect.top() == 48;
        return nextAtTop ? top : -1;
    };
    const int oneLine[] = {1023, 1017, 1011, 1005, 1020, 1014, 1008};
    for (int k = 0; k < 7; ++k)
        CHECK(lastTop(k, 1) == oneLine[k]);
    const int threeLines[] = {981, 945, 960, 975, 990, 954, 969, 984, 948, 963};
    for (int k = 1; k <= 10; ++k)
        CHECK(lastTop(k, 3) == threeLines[k - 1]);
    {
        // A phrase book: three columns, no rules between the rows.
        PrintLayout layout(731, 1096, advance);
        layout.addPhrase(QStringLiteral("alpha"), QStringLiteral("A1"), QStringLiteral("first letter"));
        layout.addPhrase(QStringLiteral("Save"), QStringLiteral("speichern"), QString());
        layout.addPhrase(QStringLiteral("&Print"), QStringLiteral("&Drucken"), QStringLiteral("menu"));
        layout.addPhrase(QStringLiteral("a\nb\nc"), QStringLiteral("t"), QString());
        layout.addPhrase(QStringLiteral("Line one\nLine two"), QStringLiteral("Z"), QString());
        const PrintLayout::Page &page = layout.pages().first();
        CHECK(textAt(page, QStringLiteral("alpha")).rect.topLeft() == QPoint(0, 48));
        CHECK(textAt(page, QStringLiteral("A1")).rect.topLeft() == QPoint(240, 48));
        const PrintLayout::Text definition = textAt(page, QStringLiteral("first letter"));
        CHECK(definition.font == Font::Italic && definition.rect.topLeft() == QPoint(480, 48));
        CHECK(textAt(page, QStringLiteral("Save")).rect.top() == 67 &&
              textAt(page, QStringLiteral("menu")).rect.top() == 86);
        CHECK(textAt(page, QStringLiteral("Line one")).rect.top() == 154);
        CHECK(rules(page, false).isEmpty() && rules(page, true) == QList<int>{34});
    }
    {
        // Words wrap at the column's width; a word wider than it is broken.
        PrintLayout layout(731, 1096, advance);
        CHECK(layout.wrap(Font::Normal, QStringLiteral("aaa bbb ccc"), 7 * 7) ==
              (QStringList{QStringLiteral("aaa bbb"), QStringLiteral("ccc")}));
        CHECK(layout.wrap(Font::Normal, QStringLiteral("abcdefghij"), 7 * 4) ==
              (QStringList{QStringLiteral("abcd"), QStringLiteral("efgh"), QStringLiteral("ij")}));
        CHECK(layout.wrap(Font::Normal, QStringLiteral("a\n\nb"), 70) ==
              (QStringList{QStringLiteral("a"), QString(), QStringLiteral("b")}));
    }

    // The window: File > Print is on once a file is open; it and the phrase book print to PDF.
    MainWindow window;
    CHECK(!window.action(QStringLiteral("actionPrint"))->isEnabled());
    QString rows;
    for (int i = 0; i < 70; ++i)
        rows +=
            QStringLiteral("<message><source>Row %1</source><translation>Zeile %1</translation></message>\n").arg(i);
    const QString ts = writeFile(dir + QStringLiteral("/print_de.ts"),
                                 QByteArray("<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<!DOCTYPE TS>\n<TS "
                                            "version=\"2.1\" language=\"de_DE\">\n<context>\n<name>M</name>\n") +
                                     rows.toUtf8() + "</context>\n</TS>\n");
    CHECK(window.openFiles({ts}));
    CHECK(window.action(QStringLiteral("actionPrint"))->isEnabled());
    const auto pdfPages = [](const QString &file) {
        QFile f(file);
        if (!f.open(QIODevice::ReadOnly))
            return -1;
        const QByteArray pdf = f.readAll();
        if (!pdf.startsWith("%PDF"))
            return -1;
        return int(pdf.count("/Type /Page") - pdf.count("/Type /Pages"));
    };
    QPrinter printer;
    printer.setOutputFormat(QPrinter::PdfFormat);
    printer.setOutputFileName(dir + QStringLiteral("/print.pdf"));
    CHECK(window.printMessages(&printer));
    CHECK(printer.docName() == QStringLiteral("print_de.ts"));
    CHECK(pdfPages(dir + QStringLiteral("/print.pdf")) == 2);

    const QString qph = writeFile(dir + QStringLiteral("/print.qph"),
                                  QByteArray("<!DOCTYPE QPH>\n<QPH language=\"de\">\n<phrase><source>alpha</source>"
                                             "<target>A1</target><definition>first</definition></phrase>\n</QPH>\n"));
    PhraseBook *book = window.openPhraseBook(qph);
    CHECK(book);
    if (book) {
        QMenu *menu = nullptr;
        for (QMenu *m : window.findChildren<QMenu *>())
            if (m->title() == QLatin1String("&Print Phrase Book"))
                menu = m;
        CHECK(menu && menu->actions().size() == 1 && menu->actions().first()->isEnabled());
        QPrinter bookPrinter;
        bookPrinter.setOutputFormat(QPrinter::PdfFormat);
        bookPrinter.setOutputFileName(dir + QStringLiteral("/book.pdf"));
        CHECK(window.printPhraseBook(book, &bookPrinter));
        CHECK(bookPrinter.docName() == qph);
        CHECK(pdfPages(dir + QStringLiteral("/book.pdf")) == 1);
        window.closePhraseBook(book);
    }
    window.dataModel()->model(0)->setModified(false);
}

// The Sources and Forms dock's source view, as Qt Linguist 6.10 shows it: the file of the first location, from the TS
// file's folder, the line highlighted across the view and centred; notes when there is no file.
static void testSourceView(const QString &dir) {
    QDir(dir).mkpath(QStringLiteral("sv/src"));
    QString code;
    for (int i = 1; i <= 60; ++i)
        code += i == 30 ? QStringLiteral("    tr(\"Open file\"); // line 30\n") : QStringLiteral("// line %1\n").arg(i);
    writeFile(dir + QStringLiteral("/sv/src/main.cpp"), code.toUtf8());
    const auto message = [](const char *source, const char *location) {
        return QByteArray("<message>") + location + "<source>" + source +
               "</source><translation type=\"unfinished\"></translation></message>\n";
    };
    const QString ts = writeFile(
        dir + QStringLiteral("/sv/app_de.ts"),
        QByteArray("<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<!DOCTYPE TS>\n<TS version=\"2.1\" "
                   "language=\"de_DE\">\n<context>\n<name>Main</name>\n") +
            message("Open file", "<location filename=\"src/main.cpp\" line=\"30\"/>") +
            message("Save", "<location filename=\"src/main.cpp\" line=\"45\"/><location filename=\"src/other.cpp\" "
                            "line=\"3\"/>") +
            message("Gone", "<location filename=\"src/missing.cpp\" line=\"3\"/>") +
            message("Past", "<location filename=\"src/main.cpp\" line=\"100\"/>") +
            message("Top", "<location filename=\"src/main.cpp\" line=\"2\"/>") + message("Nowhere", "") +
            "</context>\n</TS>\n");
    MainWindow window;
    window.resize(770, 770);
    window.show();
    CHECK(window.openFiles({ts}));
    SourceCodeView *view = window.sourceView();
    const QString main = QDir::cleanPath(dir + QStringLiteral("/sv/src/main.cpp"));
    window.setCurrentMessage(0, 0);
    QApplication::processEvents();
    CHECK(view->fileName() == main && view->toolTip() == main);
    CHECK(view->highlightedLine() == 30 && view->toPlainText() == code);
    CHECK(view->isReadOnly() && view->extraSelections().size() == 1);
    if (!view->extraSelections().isEmpty()) {
        const QTextCharFormat format = view->extraSelections().first().format;
        CHECK(format.boolProperty(QTextFormat::FullWidthSelection));
        QColor highlight = view->palette().color(QPalette::Highlight);
        highlight.setAlpha(64);
        CHECK(format.background().color() == highlight);
    }
    // Line 30 is in the middle of the view.
    const int middle = view->viewport()->height() / 2;
    CHECK(std::abs(view->cursorRect().center().y() - middle) <= view->fontMetrics().lineSpacing());
    window.setCurrentMessage(0, 1);
    CHECK(view->highlightedLine() == 45);
    window.setCurrentMessage(0, 2);
    const QString missing = QDir::cleanPath(dir + QStringLiteral("/sv/src/missing.cpp"));
    CHECK(view->toPlainText() == QStringLiteral("File %1 not available").arg(missing));
    CHECK(view->font().italic() && view->extraSelections().isEmpty() && view->highlightedLine() == 0);
    // A line past the end highlights the first; a line near the top stays at the top.
    window.setCurrentMessage(0, 3);
    CHECK(view->highlightedLine() == 1 && !view->font().italic() && view->verticalScrollBar()->value() == 0);
    window.setCurrentMessage(0, 4);
    CHECK(view->highlightedLine() == 2 && view->verticalScrollBar()->value() == 0);
    window.setCurrentMessage(0, 5);
    CHECK(view->toPlainText() == QStringLiteral("Source code not available") && view->toolTip().isEmpty());

    // A QML document shows in the source view, as Qt Linguist shows it with QML preview off: Nt has no Qt Quick.
    QAction *qmlPreview = window.action(QStringLiteral("actionQmlPreview"));
    CHECK(qmlPreview->isCheckable() && !qmlPreview->isChecked() && !qmlPreview->isEnabled());
    const QByteArray qml("import QtQuick\n\nRectangle {\n    Text { text: qsTr(\"Hello\") }\n    Button { text: "
                         "qsTr(\"Press me\") }\n}\n");
    writeFile(dir + QStringLiteral("/sv/Main.qml"), qml);
    const QString qmlTs =
        writeFile(dir + QStringLiteral("/sv/qml_fr.ts"),
                  QByteArray("<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<!DOCTYPE TS>\n<TS version=\"2.1\" "
                             "language=\"fr_FR\">\n<context>\n<name>Main</name>\n") +
                      message("Press me", "<location filename=\"Main.qml\" line=\"5\"/>") + "</context>\n</TS>\n");
    MainWindow qmlWindow;
    qmlWindow.show();
    CHECK(qmlWindow.openFiles({qmlTs}));
    qmlWindow.setCurrentMessage(0, 0);
    CHECK(qmlWindow.sourceView()->isVisible() && !qmlWindow.formView()->isVisible());
    CHECK(qmlWindow.sourceView()->toPlainText() == QString::fromUtf8(qml));
    CHECK(qmlWindow.sourceView()->highlightedLine() == 5);
}

// The editors' highlighting and visualized white space, as Qt Linguist 6.10 shows them: the character after an
// accelerator '&' underlined, place markers dark green (of "%L1" the '%' only), tags dark magenta with italic attribute
// names and dark green values, entities red; '·', '→' and '¶' for spaces, tabs and the ends of lines.
static void testHighlighting(const QString &dir) {
    const QString ts = writeFile(
        dir + QStringLiteral("/hl_de.ts"),
        QByteArray("<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<!DOCTYPE TS>\n<TS version=\"2.1\" "
                   "language=\"de_DE\">\n<context>\n<name>Main</name>\n<message><source>&amp;Open %1 "
                   "&lt;b&gt;file&lt;/b&gt; &amp;amp; %n now\ttab\nnext line</source><translation "
                   "type=\"unfinished\"></translation></message>\n<message><source>&lt;a href=\"x\"&gt;Link&lt;/a&gt; "
                   "%L1 %2 &amp;&amp; &amp;x &amp;nbsp;</source><translation type=\"unfinished\"></translation>"
                   "</message>\n</context>\n</TS>\n"));
    MainWindow window;
    window.resize(1000, 700);
    window.show();
    CHECK(window.openFiles({ts}));
    window.setCurrentMessage(0, 0);
    QApplication::processEvents();
    FormatTextEdit *source = window.messageEditor()->sourceEditor();
    // The ranges of a block, as "start:length:kind" with kind u(nderline), g(reen), m(agenta), r(ed) or i(talic).
    const auto ranges = [source](int block) {
        QStringList out;
        for (const QTextLayout::FormatRange &r : source->document()->findBlockByNumber(block).layout()->formats()) {
            const QColor c = r.format.foreground().color();
            const QString kind = r.format.fontUnderline()       ? QStringLiteral("u")
                                 : r.format.fontItalic()        ? QStringLiteral("i")
                                 : c == QColor(Qt::darkGreen)   ? QStringLiteral("g")
                                 : c == QColor(Qt::darkMagenta) ? QStringLiteral("m")
                                 : c == QColor(Qt::red)         ? QStringLiteral("r")
                                                                : QStringLiteral("?");
            out.append(QStringLiteral("%1:%2:%3").arg(r.start).arg(r.length).arg(kind));
        }
        return out.join(QLatin1Char(' '));
    };
    // "&Open %1 <b>file</b> &amp; %n now\ttab"
    CHECK(ranges(0) == QStringLiteral("1:1:u 6:2:g 9:3:m 16:4:m 21:5:r 27:2:g"));
    window.setCurrentMessage(0, 1);
    QApplication::processEvents();
    // "<a href=\"x\">Link</a> %L1 %2 && &x &nbsp;"
    CHECK(ranges(0) == QStringLiteral("0:2:m 3:4:i 8:3:g 11:1:m 16:4:m 21:1:g 25:2:g 32:1:u 34:6:r"));
    // White space is shown at first; View > Visualize whitespace turns it off for every field.
    QAction *visualize = window.action(QStringLiteral("actionVisualizeWhitespace"));
    const auto shown = [source] {
        return source->document()->defaultTextOption().flags().testFlag(QTextOption::ShowTabsAndSpaces);
    };
    CHECK(visualize->isEnabled() && visualize->isChecked() && shown());
    visualize->setChecked(false);
    CHECK(!shown());
    visualize->setChecked(true);
    CHECK(shown());
    // Pictures to compare with Qt Linguist's.
    if (qEnvironmentVariableIsSet("NT_LINGUIST_TEST_GRABS")) {
        window.messageEditor()->grab().save(qEnvironmentVariable("NT_LINGUIST_TEST_GRABS") +
                                            QStringLiteral("/highlighting-2.png"));
        window.setCurrentMessage(0, 0);
        QApplication::processEvents();
        window.messageEditor()->grab().save(qEnvironmentVariable("NT_LINGUIST_TEST_GRABS") +
                                            QStringLiteral("/highlighting-1.png"));
    }
}

// Length variants, as Qt Linguist 6.10 shows them: a field for each variant of a translation, also with View > Length
// Variants off; with it on, a "+" before, between and after the fields (inserting an empty variant there, with the
// focus) and a "-" beside each (removing it; the only one is emptied), the fields indented by 30 pixels on each side.
// Saving writes the fields as <lengthvariant>s.
static void testLengthVariants(const QString &dir) {
    const QString ts = writeFile(
        dir + QStringLiteral("/lv_de.ts"),
        QByteArray("<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<!DOCTYPE TS>\n<TS version=\"2.1\" "
                   "language=\"de_DE\">\n<context>\n    <name>Main</name>\n    <message>\n        <source>Open"
                   "</source>\n        <translation type=\"unfinished\">Öffnen</translation>\n    </message>\n"
                   "    <message>\n        <source>Plain</source>\n        <translation type=\"unfinished\" "
                   "variants=\"yes\">\n            <lengthvariant>Eins</lengthvariant>\n            "
                   "<lengthvariant>Zwei</lengthvariant>\n            <lengthvariant>Drei</lengthvariant>\n"
                   "        </translation>\n    </message>\n</context>\n</TS>\n"));
    MainWindow window;
    window.resize(900, 1100);
    window.show();
    CHECK(window.openFiles({ts}));
    MessageEditor *editor = window.messageEditor();
    FormMultiWidget *form = editor->translationForm(0, 0);
    CHECK(form);
    if (!form)
        return;
    const auto texts = [form] { return form->variants().join(QLatin1Char('|')); };
    // The visible "+" (at the left) and "-" (at the right) buttons, from the top.
    const auto buttons = [form](bool plus) {
        QList<QToolButton *> found;
        for (QToolButton *b : form->findChildren<QToolButton *>())
            if (b->isVisible() && (b->x() == 0) == plus)
                found.append(b);
        std::sort(found.begin(), found.end(), [](QToolButton *a, QToolButton *b) { return a->y() < b->y(); });
        return found;
    };
    window.setCurrentMessage(0, 1);
    QApplication::processEvents();
    QAction *lengthVariants = window.action(QStringLiteral("actionLengthVariants"));
    CHECK(lengthVariants->isEnabled() && lengthVariants->isCheckable() && !lengthVariants->isChecked());
    CHECK(texts() == QStringLiteral("Eins|Zwei|Drei") && buttons(true).isEmpty() && buttons(false).isEmpty());
    CHECK(form->editors().first()->x() == 0 && form->editors().first()->width() == form->width());

    lengthVariants->setChecked(true);
    QApplication::processEvents();
    CHECK(buttons(true).size() == 4 && buttons(false).size() == 3);
    const QList<FormatTextEdit *> fields = form->editors();
    CHECK(fields.first()->x() == 30 && fields.first()->width() == form->width() - 60);
    CHECK(fields.at(1)->y() == fields.at(0)->geometry().bottom() + 1 + 6);
    if (buttons(true).size() == 4 && buttons(false).size() == 3) {
        // Each "+" is centred on the gap above its field; each "-" beside its field.
        CHECK(buttons(true).at(1)->geometry().center().y() == fields.at(1)->y() - 3 - 1);
        CHECK(std::abs(buttons(false).at(2)->geometry().center().y() - fields.at(2)->geometry().center().y()) <= 1);
        CHECK(buttons(false).first()->x() == form->width() - 24);
        // "+" between Zwei and Drei.
        buttons(true).at(2)->click();
        CHECK(texts() == QStringLiteral("Eins|Zwei||Drei"));
        QApplication::processEvents();
        CHECK(form->height() == form->sizeHint().height() &&
              form->editors().last()->geometry().bottom() < form->height()); // the block grows with it
        CHECK(form->editors().at(2)->hasFocus() || !window.isActiveWindow());
        CHECK(window.dataModel()->message(0, 1, 0)->translations.value(0) ==
              QStringList({QStringLiteral("Eins"), QStringLiteral("Zwei"), QString(), QStringLiteral("Drei")})
                  .join(QChar(0x9c)));
        form->editors().at(2)->insertPlainText(QStringLiteral("Neu"));
        CHECK(
            window.dataModel()->message(0, 1, 0)->translations.value(0) ==
            QStringList({QStringLiteral("Eins"), QStringLiteral("Zwei"), QStringLiteral("Neu"), QStringLiteral("Drei")})
                .join(QChar(0x9c)));
        // The "-" of the field with the focus has Alt+Delete.
        emit form->editors().at(2)->focused();
        CHECK(buttons(false).at(2)->shortcut() == QKeySequence(Qt::ALT | Qt::Key_Delete));
        CHECK(buttons(false).at(2)->toolTip() == QStringLiteral("Alt+Delete") &&
              buttons(false).at(0)->toolTip().isEmpty());
        // "-" of Eins.
        buttons(false).first()->click();
        CHECK(texts() == QStringLiteral("Zwei|Neu|Drei") && buttons(true).size() == 4);
    }
    CHECK(window.save());
    CHECK(
        readFile(ts).contains("variants=\"yes\">\n            <lengthvariant>Zwei</lengthvariant>\n            "
                              "<lengthvariant>Neu</lengthvariant>\n            <lengthvariant>Drei</lengthvariant>\n"));

    // One field: "-" empties it; "+" before it makes two.
    window.setCurrentMessage(0, 0);
    QApplication::processEvents();
    CHECK(texts() == QStringLiteral("Öffnen") && buttons(true).size() == 2 && buttons(false).size() == 1);
    if (buttons(false).size() == 1) {
        buttons(false).first()->click();
        CHECK(texts().isEmpty() && form->editors().size() == 1);
        buttons(true).first()->click();
        CHECK(form->editors().size() == 2 &&
              window.dataModel()->message(0, 0, 0)->translations.value(0) == QString(QChar(0x9c)));
    }
    // Off again: the fields stay, the buttons go.
    lengthVariants->setChecked(false);
    CHECK(form->editors().size() == 2 && buttons(true).isEmpty() && form->editors().first()->x() == 0);
    if (qEnvironmentVariableIsSet("NT_LINGUIST_TEST_GRABS")) {
        window.setCurrentMessage(0, 1);
        lengthVariants->setChecked(true);
        QApplication::processEvents();
        editor->grab().save(qEnvironmentVariable("NT_LINGUIST_TEST_GRABS") + QStringLiteral("/length-variants.png"));
    }
}

// NCR mode and zoom, as Qt Linguist 6.10 has them. NCR mode shows the characters of the translation fields that are not
// printable (QChar::isPrint()), other than tab and line feed, as "&#x<hex>;", each UTF-16 unit on its own; what is typed
// is kept with its references decoded, in NCR mode or not; out of NCR mode the references of a translation show as their
// characters; another message is shown out of NCR mode. Zoom makes the text fields int(base x 1.2^n) points, from 7 to 32.
static void testNcrAndZoom(const QString &dir) {
    CHECK(MessageEditor::toNcr(QStringLiteral("a\tb\nc\u00add\u00a0e")) == QStringLiteral("a\tb\nc&#xad;d\u00a0e"));
    CHECK(MessageEditor::toNcr(QString::fromUcs4(U"\U0001F600")) == QStringLiteral("&#xd83d;&#xde00;"));
    CHECK(MessageEditor::fromNcr(QStringLiteral("&#65;&#X42;&#x43;&amp;&#0;&#xd83d;&#xde00;")) ==
          QStringLiteral("ABC&amp;&#0;") + QString::fromUcs4(U"\U0001F600"));
    const QString ts = writeFile(
        dir + QStringLiteral("/ncr_de.ts"),
        QByteArray("<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<!DOCTYPE TS>\n<TS version=\"2.1\" "
                   "language=\"de_DE\">\n<context>\n    <name>Main</name>\n    <message>\n        <source>Open "
                   "café&#xad;</source>\n        <translation type=\"unfinished\">Öffne&#xad;ü&#x1f600; "
                   "x&amp;#x41;y</translation>\n    </message>\n    <message>\n        <source>Two</source>\n"
                   "        <translation type=\"unfinished\"></translation>\n    </message>\n</context>\n</TS>\n"));
    MainWindow window;
    window.resize(900, 900);
    window.show();
    CHECK(window.openFiles({ts}));
    MessageEditor *editor = window.messageEditor();
    FormMultiWidget *form = editor->translationForm(0, 0);
    // One file: its box in the editor is not tinted.
    CHECK(form && !form->parentWidget()->autoFillBackground());
    CHECK(form);
    if (!form)
        return;
    const QString emoji = QString::fromUcs4(U"\U0001F600");
    window.setCurrentMessage(0, 0);
    QApplication::processEvents();
    CHECK(!editor->ncrMode());
    CHECK(form->variants().value(0) == QStringLiteral("Öffne\u00adü") + emoji + QStringLiteral(" xAy"));
    editor->setNcrMode(true);
    CHECK(form->variants().value(0) == QStringLiteral("Öffne&#xad;ü&#xd83d;&#xde00; x&#x41;y"));
    CHECK(editor->sourceEditor()->toPlainText() == QStringLiteral("Open café\u00ad")); // the source as it is
    FormatTextEdit *field = form->editors().first();
    QTextCursor cursor = field->textCursor();
    cursor.setPosition(int(field->toPlainText().size()));
    field->setTextCursor(cursor);
    field->insertPlainText(QStringLiteral("&#xe4;"));
    CHECK(window.dataModel()->message(0, 0, 0)->translations.value(0) ==
          QStringLiteral("Öffne\u00adü") + emoji + QStringLiteral(" xAyä"));
    editor->setNcrMode(false);
    CHECK(form->variants().value(0) == QStringLiteral("Öffne\u00adü") + emoji + QStringLiteral(" xAyä"));
    editor->setNcrMode(true);
    window.setCurrentMessage(0, 1);
    CHECK(!editor->ncrMode());

    // Zoom: the text fields, not the labels.
    const int base = editor->zoomedPointSize();
    const int label = form->label()->font().pointSize();
    QAction *in = window.action(QStringLiteral("actionIncreaseZoom"));
    QAction *out = window.action(QStringLiteral("actionDecreaseZoom"));
    QAction *reset = window.action(QStringLiteral("actionResetZoomToDefault"));
    CHECK(in->isEnabled() && out->isEnabled() && reset->isEnabled());
    QList<int> sizes;
    for (int i = 0; i < 12; ++i) {
        in->trigger();
        sizes.append(editor->zoomedPointSize());
    }
    // Steps up until the next would pass 32 points, and down until the next would fall under 7.
    const auto at = [base](int n) { return int(base * std::pow(1.2, n)); };
    int up = 0;
    while (at(up + 1) <= 32)
        ++up;
    int down = 0;
    while (at(down - 1) >= 7)
        --down;
    QList<int> expected;
    for (int n = 1; n <= 12; ++n)
        expected.append(at(std::min(n, up)));
    CHECK(sizes == expected);
    CHECK(form->editors().first()->font().pointSize() == sizes.last());
    CHECK(editor->sourceEditor()->font().pointSize() == sizes.last() && form->label()->font().pointSize() == label);
    for (int i = 0; i < 30; ++i)
        out->trigger();
    CHECK(editor->zoomedPointSize() == at(down));
    reset->trigger();
    CHECK(editor->zoomedPointSize() == base && form->editors().first()->font().pointSize() == base);
}

// The form preview, as Qt Linguist 6.10 shows it: the form of a .ui location with its texts translated ("#" and the
// source where there is no translation, whatever the state), the widgets with the current text highlighted, matched
// by the text rather than by the line.
static void testFormPreview(const QString &dir) {
    QDir(dir).mkpath(QStringLiteral("fp"));
    writeFile(dir + QStringLiteral("/fp/dialog.ui"), QByteArray(R"(<?xml version="1.0" encoding="UTF-8"?>
<ui version="4.0">
 <class>Dialog</class>
 <widget class="QDialog" name="Dialog">
  <property name="geometry">
   <rect><x>0</x><y>0</y><width>300</width><height>200</height></rect>
  </property>
  <property name="windowTitle">
   <string>Settings</string>
  </property>
  <layout class="QVBoxLayout" name="verticalLayout">
   <item>
    <widget class="QLabel" name="label">
     <property name="text">
      <string>Name:</string>
     </property>
    </widget>
   </item>
   <item>
    <widget class="QLineEdit" name="lineEdit">
     <property name="toolTip">
      <string>Your name</string>
     </property>
    </widget>
   </item>
   <item>
    <widget class="QCheckBox" name="checkBox">
     <property name="text">
      <string>Remember me</string>
     </property>
    </widget>
   </item>
   <item>
    <widget class="QPushButton" name="pushButton2">
     <property name="text">
      <string>OK</string>
     </property>
    </widget>
   </item>
   <item>
    <widget class="QPushButton" name="pushButton">
     <property name="text">
      <string>OK</string>
     </property>
    </widget>
   </item>
  </layout>
 </widget>
 <resources/>
 <connections/>
</ui>
)"));
    const QString ts =
        writeFile(dir + QStringLiteral("/fp/app_de.ts"), QByteArray(R"(<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="de_DE">
<context>
    <name>Dialog</name>
    <message>
        <location filename="dialog.ui" line="9"/>
        <source>Settings</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="dialog.ui" line="15"/>
        <source>Name:</source>
        <translation>Name (fertig):</translation>
    </message>
    <message>
        <location filename="dialog.ui" line="22"/>
        <source>Your name</source>
        <translation type="unfinished">Ihr Name</translation>
    </message>
    <message>
        <location filename="dialog.ui" line="29"/>
        <source>Remember me</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <location filename="dialog.ui" line="36"/>
        <source>OK</source>
        <translation type="obsolete">Gut</translation>
    </message>
    <message>
        <location filename="missing.ui" line="3"/>
        <source>Elsewhere</source>
        <translation type="unfinished"></translation>
    </message>
</context>
</TS>
)"));
    MainWindow window;
    window.resize(770, 770);
    window.show();
    CHECK(window.openFiles({ts}));
    FormPreviewView *view = window.formView();
    const auto names = [view] {
        QStringList out;
        for (QWidget *w : view->highlightedWidgets())
            out.append(w->objectName());
        out.sort();
        return out;
    };
    const auto child = [view](const char *name) {
        return view->form() ? view->form()->findChild<QWidget *>(QString::fromLatin1(name)) : nullptr;
    };
    window.setCurrentMessage(0, 1);
    QApplication::processEvents();
    CHECK(view->isVisible() && !window.sourceView()->isVisible());
    CHECK(view->toolTip() == QDir::cleanPath(dir + QStringLiteral("/fp/dialog.ui")));
    CHECK(view->form() && view->form()->windowTitle() == QStringLiteral("#Settings"));
    auto *label = qobject_cast<QLabel *>(child("label"));
    auto *check = qobject_cast<QCheckBox *>(child("checkBox"));
    CHECK(label && label->text() == QStringLiteral("Name (fertig):"));
    CHECK(child("lineEdit") && child("lineEdit")->toolTip() == QStringLiteral("Ihr Name"));
    CHECK(check && check->text() == QStringLiteral("#Remember me"));
    CHECK(qobject_cast<QPushButton *>(child("pushButton"))->text() == QStringLiteral("Gut"));
    CHECK(names() == QStringList{QStringLiteral("label")});
    if (label) {
        // In the dark colour of the palette, the text in the light one.
        CHECK(label->autoFillBackground());
        CHECK(label->palette().color(QPalette::Window) == view->palette().color(QPalette::Dark));
        CHECK(label->palette().color(QPalette::WindowText) == view->palette().color(QPalette::Light));
    }
    // The window title highlights the form; a tool tip its widget; both buttons "OK", though one location names one.
    window.setCurrentMessage(0, 0);
    CHECK(names() == QStringList{QStringLiteral("Dialog")});
    window.setCurrentMessage(0, 2);
    CHECK(names() == QStringList{QStringLiteral("lineEdit")});
    if (label)
        CHECK(!label->autoFillBackground());
    window.setCurrentMessage(0, 4);
    CHECK(names() == (QStringList{QStringLiteral("pushButton"), QStringLiteral("pushButton2")}));
    // A new translation shows at once.
    window.setCurrentMessage(0, 3);
    window.dataModel()->setTranslation(0, 3, 0, 0, QStringLiteral("Merken"));
    QApplication::processEvents();
    check = qobject_cast<QCheckBox *>(child("checkBox"));
    CHECK(check && check->text() == QStringLiteral("Merken"));
    CHECK(names() == QStringList{QStringLiteral("checkBox")});
    // A form that cannot be read: the source view says so.
    window.setCurrentMessage(0, 5);
    CHECK(window.sourceView()->isVisible() && !view->isVisible());
    CHECK(window.sourceView()->toPlainText().startsWith(QStringLiteral("File ")));
    window.dataModel()->model(0)->setModified(false);
}

static void testHelp() {
    MainWindow window;
    window.show();
    // What's This? texts on the actions, their tool buttons and the panels, as in Qt Linguist.
    QAction *open = window.action(QStringLiteral("actionOpen"));
    CHECK(open->whatsThis() == QStringLiteral("Open a Qt translation source file (TS file) for editing"));
    bool button = false;
    for (QToolButton *b : window.findChildren<QToolButton *>())
        if (b->defaultAction() == open)
            button = b->whatsThis() == open->whatsThis();
    CHECK(button);
    CHECK(window.messageEditor()->whatsThis().startsWith(QStringLiteral("This whole panel")));
    CHECK(window.action(QStringLiteral("actionVisualizeWhitespace"))->toolTip() ==
          QStringLiteral("Toggles visualize whitespace in editors"));
    QAction *whatsThis = window.action(QStringLiteral("actionWhatsThis"));
    CHECK(whatsThis->isEnabled() && whatsThis->shortcut() == QKeySequence(QStringLiteral("Shift+F1")));
    whatsThis->trigger();
    CHECK(QWhatsThis::inWhatsThisMode());
    QWhatsThis::leaveWhatsThisMode();
    // The application icon (assets/linguist-icons/ntlinguist.svg) is the window's.
    CHECK(!MainWindow::applicationIcon().isNull() && !window.windowIcon().isNull());
    CHECK(MainWindow::applicationIcon().pixmap(QSize(48, 48)).width() == 48);
    // Help > Manual opens the page in the browser; it is not triggered here.
    QAction *manual = window.action(QStringLiteral("actionManual"));
    CHECK(manual->isEnabled() && manual->shortcut() == QKeySequence(QStringLiteral("F1")));
}

static void testSettings(const QString &dir, const QString &de, const QString &pl) {
    const QString group = QStringLiteral("%1.%2/").arg(QT_VERSION_MAJOR).arg(QT_VERSION_MINOR);
    const auto setting = [&group](const char *key) { return QSettings().value(group + QString::fromLatin1(key)); };
    const QString bookFile = writeFile(dir + QStringLiteral("/settings.qph"),
                                       "<!DOCTYPE QPH>\n<QPH language=\"de\">\n"
                                       "<phrase><source>file</source><target>Datei</target></phrase>\n</QPH>\n");
    QSettings().clear();
    qreal size = 0;
    {
        MainWindow window;
        window.show();
        // The defaults.
        CHECK(window.action(QStringLiteral("actionAccelerators"))->isChecked());
        CHECK(window.action(QStringLiteral("actionVisualizeWhitespace"))->isChecked());
        CHECK(!window.action(QStringLiteral("actionLengthVariants"))->isChecked());
        CHECK(window.messageEditor()->fontSize() > 0);
        // Files opened together are one entry of the recent files, named after what they share.
        CHECK(window.openFiles({de, pl}));
        // Two files: each has a tinted box.
        window.setCurrentMessage(0, 0);
        CHECK(window.messageEditor()->translationForm(1, 0) &&
              window.messageEditor()->translationForm(1, 0)->parentWidget()->autoFillBackground());
        QMenu *recent = nullptr;
        for (QAction *a : window.menuBar()->actions())
            if (a->menu<QMenu *>())
                for (QAction *b : a->menu<QMenu *>()->actions())
                    if (b->menu<QMenu *>() && b->text() == QStringLiteral("Recently Opened &Files"))
                        recent = b->menu<QMenu *>();
        CHECK(recent && recent->actions().size() == 1);
        if (recent && recent->actions().size() == 1) {
            QAction *entry = recent->actions().constFirst();
            CHECK(entry->text() == QStringLiteral("app_{de,pl}.ts"));
            CHECK(entry->menu<QMenu *>() && entry->menu<QMenu *>()->actions().size() == 3 &&
                  entry->menu<QMenu *>()->actions().value(0)->text() == QStringLiteral("All") &&
                  entry->menu<QMenu *>()->actions().value(2)->text() == QStringLiteral("app_pl.ts"));
        }
        CHECK(window.openPhraseBook(bookFile));
        window.action(QStringLiteral("actionAccelerators"))->setChecked(false);
        window.action(QStringLiteral("actionPhraseMatches"))->setChecked(false);
        window.action(QStringLiteral("actionVisualizeWhitespace"))->setChecked(false);
        window.action(QStringLiteral("actionLengthVariants"))->setChecked(true);
        window.action(QStringLiteral("actionShowMoreGuesses"))->trigger();
        window.action(QStringLiteral("actionShowMoreGuesses"))->trigger();
        size = window.messageEditor()->fontSize();
        window.action(QStringLiteral("actionIncreaseZoom"))->trigger();
        window.action(QStringLiteral("actionIncreaseZoom"))->trigger();
        CHECK(std::abs(window.messageEditor()->fontSize() - size * 1.44) < 0.001);
        CHECK(window.close());
    }
    // Saved under Linguist's keys, in the version's group.
    CHECK(setting("Validators/Accelerator").toBool() == false);
    CHECK(setting("Validators/PhraseMatch").toBool() == false);
    CHECK(setting("Validators/EndingPunctuation").toBool() == true);
    CHECK(setting("Options/VisualizeWhitespace").toBool() == false);
    CHECK(setting("Options/LengthVariants").toBool() == true);
    CHECK(setting("Options/NumberOfGuesses").toInt() == 15);
    CHECK(std::abs(setting("Options/EditorFontsize").toDouble() - size * 1.44) < 0.001);
    CHECK(!setting("Geometry/WindowGeometry").toByteArray().isEmpty());
    CHECK(!setting("MainWindowState").toByteArray().isEmpty());
    CHECK(!setting("PhraseViewHeader").toByteArray().isEmpty());
    CHECK(setting("RecentlyOpenedFiles").toList().value(0).toStringList() == (QStringList{de, pl}));
    CHECK(setting("OpenedPhraseBooks/size").toInt() == 1);
    CHECK(setting("OpenedPhraseBooks/1/FileName").toString() == bookFile);
    {
        // A new window starts as the last one was left.
        MainWindow window;
        window.show();
        CHECK(!window.action(QStringLiteral("actionAccelerators"))->isChecked());
        CHECK(!window.action(QStringLiteral("actionPhraseMatches"))->isChecked());
        CHECK(!window.action(QStringLiteral("actionVisualizeWhitespace"))->isChecked());
        CHECK(window.action(QStringLiteral("actionLengthVariants"))->isChecked());
        CHECK(std::abs(window.messageEditor()->fontSize() - setting("Options/EditorFontsize").toDouble()) < 0.001);
        CHECK(window.messageEditor()->zoomedPointSize() == static_cast<int>(window.messageEditor()->fontSize()));
        CHECK(window.phraseBooks().size() == 1 && window.phraseBooks().value(0)->fileName() == bookFile);
        window.messageEditor()->resetZoom(); // the action needs an open file
        CHECK(window.close());
    }
    CHECK(setting("Options/NumberOfGuesses").toInt() == 15);
    CHECK(std::abs(setting("Options/EditorFontsize").toDouble() - size) < 0.001);
    QSettings().clear();
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    testValidator();
    testPhraseBooks();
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
        // Show fewer goes no lower than the 5 guesses of the start, as in Linguist.
        const int guessRows = phrases->rowCount();
        window.action(QStringLiteral("actionShowFewerGuesses"))->trigger();
        CHECK(phrases->rowCount() == guessRows);
        window.action(QStringLiteral("actionShowMoreGuesses"))->trigger();
        window.action(QStringLiteral("actionResetGuessesToDefault"))->trigger();
        CHECK(phrases->rowCount() >= 2);
        window.action(QStringLiteral("actionDisplayGuesses"))->setChecked(false);
        CHECK(phrases->rowCount() == 0);
        window.action(QStringLiteral("actionDisplayGuesses"))->setChecked(true);
        // " Ready " is shown simplified.
        window.setCurrentMessage(0, 3);
        CHECK(phrases->rowCount() == 1 && phrases->index(0, 0).data().toString() == QStringLiteral("Ready"));
        window.setCurrentMessage(0, 0);

        // A phrase book: its phrases come before the guesses, and Phrase matches warns about the one ignored.
        const QString bookFile = writeFile(dir.filePath(QStringLiteral("terms.qph")),
                                           "<!DOCTYPE QPH>\n<QPH language=\"de\">\n"
                                           "<phrase><source>open file</source><target>Datei öffnen</target></phrase>\n"
                                           "<phrase><source>close</source><target>Zumachen</target>"
                                           "<definition>verb</definition></phrase>\n"
                                           "<phrase><source>file</source><target>Datei</target></phrase>\n</QPH>\n");
        CHECK(!window.action(QStringLiteral("actionAddToPhraseBook"))->isEnabled());
        PhraseBook *book = window.openPhraseBook(bookFile);
        CHECK(book && window.phraseBooks().size() == 1);
        CHECK(window.openPhraseBook(bookFile) == book && window.phraseBooks().size() == 1);
        CHECK(window.statusBar()->currentMessage() == QStringLiteral("3 phrase(s) loaded."));
        CHECK(window.action(QStringLiteral("actionAddToPhraseBook"))->isEnabled());
        CHECK(phrases->rowCount() >= 3);
        CHECK(phrases->index(0, 0).data().toString() == QStringLiteral("open file") &&
              phrases->index(0, 2).data().toString().isEmpty());
        CHECK(phrases->index(1, 0).data().toString() == QStringLiteral("file"));
        CHECK(phrases->index(2, 2).data().toString() == QStringLiteral("Guess from 'Editor' (Ctrl+1)"));
        window.setCurrentMessage(0, 5);
        CHECK(phrases->rowCount() >= 1 && phrases->index(0, 1).data().toString() == QStringLiteral("Zumachen") &&
              phrases->index(0, 2).data().toString() == QStringLiteral("verb"));
        const QString closeIgnored = QStringLiteral("A phrase book suggestion for 'close' was ignored.");
        CHECK(window.warningsView()->count() >= 1 &&
              window.warningsView()->item(window.warningsView()->count() - 1)->text() == closeIgnored);
        CHECK(window.dataModel()->hasWarnings(0, 5, 0));
        window.action(QStringLiteral("actionPhraseMatches"))->setChecked(false);
        CHECK(!window.dataModel()->hasWarnings(0, 5, 0));
        window.action(QStringLiteral("actionPhraseMatches"))->setChecked(true);
        CHECK(window.dataModel()->hasWarnings(0, 5, 0));
        // Phrases in the menus.
        const auto phraseMenu = [&](const QString &title) -> QMenu * {
            for (QMenu *m : window.findChildren<QMenu *>())
                if (m->title() == title)
                    return m;
            return nullptr;
        };
        QMenu *closeMenu = phraseMenu(QStringLiteral("&Close Phrase Book"));
        CHECK(closeMenu && closeMenu->actions().size() == 1 &&
              closeMenu->actions().constFirst()->text() == QStringLiteral("terms.qph"));
        // Add to Phrase Book with one book asks only to confirm; the translation of the message goes in.
        QTimer::singleShot(0, [] {
            auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            CHECK(box && box->text() == QStringLiteral("Adding entry to phrasebook terms.qph"));
            if (box)
                box->button(QMessageBox::Ok)->click();
        });
        window.action(QStringLiteral("actionAddToPhraseBook"))->trigger();
        CHECK(book->phrases().size() == 4 && book->isModified());
        CHECK(book->phrases().constLast() == (Phrase{QStringLiteral("Close"), QStringLiteral("Schließen"), QString()}));
        CHECK(!window.dataModel()->hasWarnings(0, 5, 0)); // "Schließen" is a suggestion now
        CHECK(phrases->index(0, 0).data().toString() == QStringLiteral("Close"));
        // Double-clicking a phrase puts its translation in.
        window.usePhraseRow(1);
        CHECK(window.dataModel()->message(0, 5, 0)->translations.value(0) == QStringLiteral("Zumachen"));
        window.usePhraseRow(0);
        CHECK(window.dataModel()->message(0, 5, 0)->translations.value(0) == QStringLiteral("Schließen"));
        {
            // The Edit Phrase Book window, sorted by source phrase.
            PhraseBookBox box(book, &window);
            CHECK(box.windowTitle() == QStringLiteral("terms.qph[*] - Nt Linguist") && box.isWindowModified());
            QAbstractItemModel *list = box.phraseList()->model();
            CHECK(list->rowCount() == 4 && list->index(0, 0).data().toString() == QStringLiteral("close") &&
                  list->index(1, 0).data().toString() == QStringLiteral("Close") &&
                  list->index(3, 0).data().toString() == QStringLiteral("open file"));
            auto *source = box.findChild<QLineEdit *>(QStringLiteral("sourceLed"));
            auto *remove = box.findChild<QPushButton *>(QStringLiteral("removeBut"));
            CHECK(source && remove && !source->isEnabled() && !remove->isEnabled());
            box.newPhrase();
            CHECK(book->phrases().size() == 5 && list->index(0, 0).data().toString() == QStringLiteral("(New Entry)"));
            CHECK(source && source->isEnabled() && source->text() == QStringLiteral("(New Entry)"));
            if (source) {
                source->selectAll();
                for (const QChar c : QStringLiteral("door")) {
                    QKeyEvent press(QEvent::KeyPress, 0, Qt::NoModifier, QString(c));
                    QApplication::sendEvent(source, &press);
                }
            }
            CHECK(book->phrases().constLast().source == QStringLiteral("door"));
            CHECK(list->index(1, 0).data().toString() == QStringLiteral("Close") &&
                  list->index(2, 0).data().toString() == QStringLiteral("door"));
            box.removePhrase();
            CHECK(book->phrases().size() == 4 && list->rowCount() == 4);
        }
        // Closing a modified book asks whether to save it; No closes it as it is.
        QTimer::singleShot(0, [] {
            auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            CHECK(box && box->text() == QStringLiteral("Do you want to save phrase book 'terms.qph'?"));
            if (box)
                box->button(QMessageBox::No)->click();
        });
        CHECK(window.closePhraseBook(book));
        CHECK(window.phraseBooks().isEmpty() && !window.action(QStringLiteral("actionAddToPhraseBook"))->isEnabled());
        CHECK(!window.dataModel()->hasWarnings(0, 5, 0));
        CHECK(readFile(bookFile).contains("Zumachen") && !readFile(bookFile).contains("Schließen"));
        window.dataModel()->setTranslation(0, 5, 0, 0, QStringLiteral("Schließen"));
        window.dataModel()->setFinished(0, 5, 0, false);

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

    testFind(dir.path());
    testBatchTranslation(dir.path());
    testStatistics(dir.path());
    testPrint(dir.path());
    testSourceView(dir.path());
    testFormPreview(dir.path());
    testHighlighting(dir.path());
    testLengthVariants(dir.path());
    testNcrAndZoom(dir.path());
    testHelp();
    testSettings(dir.path(), de, pl);

    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    else
        std::printf("all linguist app tests passed\n");
    return g_failures ? 1 : 0;
}
