// MIT License - see LICENSE
//
// ntlinguist: the translator's tool of Nt Linguist, a counterpart of Qt Linguist for TS files.
#include "mainwindow.h"

#include <QtCore/qcommandlineparser.h>
#include <QtWidgets/qapplication.h>

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("ntlinguist"));
    QApplication::setOrganizationName(QStringLiteral("open-nt"));
    QApplication::setApplicationDisplayName(QStringLiteral("Nt Linguist"));
    QApplication::setApplicationVersion(QStringLiteral(NT_VERSION_STRING));
    // The desktop entry, org.open_nt.ntlinguist.desktop, and its icon.
    QApplication::setDesktopFileName(QStringLiteral("org.open_nt.ntlinguist"));
    QApplication::setWindowIcon(NtLinguistApp::MainWindow::applicationIcon());
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Translate the TS files of a Qt or Nt application."));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("files"), QStringLiteral("TS files to open."),
                                 QStringLiteral("[files...]"));
    QCommandLineOption grab(QStringLiteral("grab"), QStringLiteral("Save a picture of the window to <file> and exit."),
                            QStringLiteral("file"));
    parser.addOption(grab);
    parser.process(app);

    NtLinguistApp::MainWindow window;
    window.show();
    window.openFiles(parser.positionalArguments());
    if (parser.isSet(grab)) {
        for (int i = 0; i < 5; ++i)
            QCoreApplication::processEvents();
        return window.grab().save(parser.value(grab)) ? 0 : 1;
    }
    return QApplication::exec();
}
