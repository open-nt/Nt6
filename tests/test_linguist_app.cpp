// MIT License - see LICENSE
//
// Tests for the main window of ntlinguist: opening TS files, the context and string views, the editor, Done and
// Next, and saving. The window is on the offscreen platform. What is saved was compared with what Qt Linguist saves
// after the same steps: it changes only the two translations that were finished.
#include "datamodel.h"
#include "mainwindow.h"
#include "messageeditor.h"
#include "phrasebook.h"
#include "phrasebookbox.h"
#include "translationsettingsdialog.h"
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
    CHECK(phraseWords(QStringLiteral("Open &File...")) == QStringList({QStringLiteral("open"), QStringLiteral("file")}));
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
        CHECK(srcLanguage->currentText() == QStringLiteral("POSIX") && srcLanguage->itemText(0) == srcLanguage->currentText());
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
        CHECK(tgtLanguage->currentText() == QStringLiteral("am") && tgtTerritory->currentText() == QStringLiteral("ET"));
        CHECK(settings.language() == QStringLiteral("am_ET"));
    }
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

    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    else
        std::printf("all linguist app tests passed\n");
    return g_failures ? 1 : 0;
}
