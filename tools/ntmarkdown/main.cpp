// MIT License - see LICENSE
//
// ntmarkdown: shows Markdown documents, each in a tab, with GitHub's tables and task lists, diagrams
// (Mermaid, Graphviz and Svgbob) and mathematics drawn in place. The files that were open are opened again at the
// next start.
#include "mainwindow.h"
#include "ntapplogo.h"

#include <QtCore/qcommandlineparser.h>
#include <QtWidgets/qapplication.h>

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("ntmarkdown"));
    QApplication::setOrganizationName(QStringLiteral("open-nt"));
    QApplication::setApplicationDisplayName(QStringLiteral("Markdown Viewer"));
    QApplication::setApplicationVersion(QStringLiteral(NT_VERSION_STRING));
    QApplication::setWindowIcon(NtTools::ntLogoIcon());
    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Show Markdown documents, with diagrams and mathematics, in tabs."));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("files"), QStringLiteral("Markdown files to open."),
                                 QStringLiteral("[files...]"));
    QCommandLineOption fresh(QStringLiteral("no-session"),
                             QStringLiteral("Neither open the files of the last session nor remember these."));
    parser.addOption(fresh);
    QCommandLineOption grab(QStringLiteral("grab"), QStringLiteral("Save a picture of the window to <file> and exit."),
                            QStringLiteral("file"));
    parser.addOption(grab);
    parser.process(app);

    const bool session = !parser.isSet(fresh) && !parser.isSet(grab);
    NtMarkdownApp::MainWindow::applySavedAppearance();
    NtMarkdownApp::MainWindow window;
    window.setRemembersSession(session);
    if (session)
        window.restoreSession();
    for (const QString &file : parser.positionalArguments())
        window.openFile(file);
    if (window.documentCount() == 0)
        window.openFile(QStringLiteral("qrc:/ntmarkdown/guide/guide.md"));
    window.show();
    if (parser.isSet(grab)) {
        for (int i = 0; i < 5; ++i)
            QCoreApplication::processEvents();
        return window.grab().save(parser.value(grab)) ? 0 : 1;
    }
    return QApplication::exec();
}
