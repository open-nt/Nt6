// MIT License - see LICENSE
//
// Tests for the window of ntmarkdown: a tab for each document, the outline of the current one, zoom, and the files of
// the session opened again by a new window. The settings are kept in a temporary directory.
#include "mainwindow.h"

#include <QtCore>
#include <QtGui/qstylehints.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qplaintextedit.h>
#include <QtWidgets/qstyle.h>
#include <QtWidgets/qtextbrowser.h>
#include <QtWidgets/qtreewidget.h>

#include <cstdio>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

namespace {

QString write(const QTemporaryDir &dir, const QString &name, const QString &text) {
    const QString path = dir.filePath(name);
    QFile file(path);
    if (file.open(QIODevice::WriteOnly))
        file.write(text.toUtf8());
    return path;
}

} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QTemporaryDir settings;
    QTemporaryDir files;
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, settings.path());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    QCoreApplication::setOrganizationName(QStringLiteral("nt-tests"));
    QCoreApplication::setApplicationName(QStringLiteral("ntmarkdown-tests"));

    const QString first =
        write(files, QStringLiteral("first.md"),
              QStringLiteral("# One\n\n## Two\n\ntext\n\n### Three\n\n# Four\n\n```mermaid\ngraph TD\nA-->B\n```\n"));
    const QString second =
        write(files, QStringLiteral("second.md"), QStringLiteral("# Second\n\nSee [first](first.md).\n"));

    {
        NtMarkdownApp::MainWindow window;
        CHECK(window.documentCount() == 0);
        CHECK(window.openFile(first));
        CHECK(window.openFile(second));
        CHECK(window.documentCount() == 2);
        // A file that is open already is shown, not opened again.
        CHECK(window.openFile(first));
        CHECK(window.documentCount() == 2);
        CHECK(window.currentView()->source() == QUrl::fromLocalFile(first));
        CHECK(!window.openFile(files.filePath(QStringLiteral("missing.md"))));
        CHECK(window.documentCount() == 2);
        // The outline: One with Two under it and Three under that, and Four.
        QTreeWidget *outline = window.outline();
        CHECK(outline->topLevelItemCount() == 2);
        CHECK(outline->topLevelItem(0)->text(0) == QStringLiteral("One"));
        CHECK(outline->topLevelItem(0)->childCount() == 1);
        CHECK(outline->topLevelItem(0)->child(0)->child(0)->text(0) == QStringLiteral("Three"));
        CHECK(outline->topLevelItem(1)->text(0) == QStringLiteral("Four"));
        // Zoom makes the document taller.
        QTextBrowser *view = window.currentView();
        view->document()->setTextWidth(600);
        const qreal before = view->document()->size().height();
        window.zoom(3);
        view->document()->setTextWidth(600);
        CHECK(view->document()->size().height() > before);
        window.saveSession();
    }
    {
        // A new window opens the files of the session, with the same one current.
        NtMarkdownApp::MainWindow window;
        CHECK(window.restoreSession());
        CHECK(window.documents() == QStringList({first, second}));
        CHECK(window.currentView()->source() == QUrl::fromLocalFile(first));
        window.setRemembersSession(false);
        window.close();
    }
    {
        // The guide opens, and is not remembered.
        NtMarkdownApp::MainWindow window;
        CHECK(window.openFile(QStringLiteral("qrc:/ntmarkdown/guide/guide.md")));
        CHECK(window.currentView()->toPlainText().contains(QStringLiteral("Markdown Viewer")));
        window.saveSession();
        CHECK(QSettings().value(QStringLiteral("session/files")).toStringList().isEmpty());
    }
    {
        // The source can be edited: the drawn document shows the edits, and Save writes them.
        const QString path = files.filePath(QStringLiteral("edit.md"));
        QFile out(path);
        CHECK(out.open(QIODevice::WriteOnly));
        out.write("# Before\n\nText.\n");
        out.close();
        NtMarkdownApp::MainWindow window;
        window.setRemembersSession(false);
        CHECK(window.openFile(path));
        CHECK(!window.isEditing());
        window.setEditing(true);
        CHECK(window.isEditing());
        QPlainTextEdit *editor = window.currentEditor();
        CHECK(editor->toPlainText() == QStringLiteral("# Before\n\nText.\n"));
        CHECK(!window.isModified(0));
        editor->setPlainText(QStringLiteral("# After\n\n- [x] edited\n"));
        editor->document()->setModified(true);
        CHECK(window.isModified(0));
        window.setEditing(false);
        CHECK(!window.isEditing());
        CHECK(window.currentView()->toPlainText().contains(QStringLiteral("After")));
        CHECK(window.outline()->topLevelItem(0)->text(0) == QStringLiteral("After"));
        // Not saved yet: the file is as it was, and zooming keeps the edits.
        QFile in(path);
        CHECK(in.open(QIODevice::ReadOnly) && in.readAll().startsWith("# Before"));
        in.close();
        window.zoom(1);
        CHECK(window.currentView()->toPlainText().contains(QStringLiteral("After")));
        CHECK(window.save());
        CHECK(!window.isModified(0));
        CHECK(in.open(QIODevice::ReadOnly) && in.readAll() == "# After\n\n- [x] edited\n");
        in.close();
        // The guide can be read as source but not changed.
        CHECK(window.openFile(QStringLiteral("qrc:/ntmarkdown/guide/guide.md")));
        window.setEditing(true);
        CHECK(window.currentEditor()->isReadOnly());
        CHECK(window.currentEditor()->toPlainText().contains(QStringLiteral("mermaid")));
    }
    {
        // The theme and light or dark are remembered, and come back for the next start.
        NtMarkdownApp::MainWindow window;
        window.setTheme(QStringLiteral("Fusion"));
        CHECK(QApplication::style()->name().compare(QStringLiteral("Fusion"), Qt::CaseInsensitive) == 0);
        window.setColorScheme(Qt::ColorScheme::Dark);
        CHECK(QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark);
        CHECK(QApplication::palette().color(QPalette::Base).lightness() < 128);
        window.setTheme(QStringLiteral("NoSuchStyle")); // ignored
        CHECK(QSettings().value(QStringLiteral("view/theme")).toString() == QStringLiteral("Fusion"));
        CHECK(QSettings().value(QStringLiteral("view/scheme")).toString() == QStringLiteral("dark"));
        window.setColorScheme(Qt::ColorScheme::Light);
        CHECK(QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Light);
        QApplication::setStyle(QStringLiteral("NtAdwaita"));
        QGuiApplication::styleHints()->unsetColorScheme();
        NtMarkdownApp::MainWindow::applySavedAppearance();
        CHECK(QApplication::style()->name().compare(QStringLiteral("Fusion"), Qt::CaseInsensitive) == 0);
        CHECK(QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Light);
        window.setColorScheme(Qt::ColorScheme::Unknown);
        CHECK(QSettings().value(QStringLiteral("view/scheme")).toString() == QStringLiteral("system"));
    }
    if (g_failures == 0)
        std::printf("all markdown viewer tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
