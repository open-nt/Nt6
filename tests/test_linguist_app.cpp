// MIT License - see LICENSE
//
// Tests for the main window of ntlinguist: opening TS files, the context and string views, the editor, Done and
// Next, and saving. The window is on the offscreen platform. What is saved was compared with what Qt Linguist saves
// after the same steps: it changes only the two translations that were finished.
#include "datamodel.h"
#include "mainwindow.h"
#include "messageeditor.h"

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

} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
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
