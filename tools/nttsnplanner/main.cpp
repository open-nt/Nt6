// MIT License - see LICENSE
//
// nttsnplanner: plans the time-sensitive networking of an interface. It draws the gate schedule, sizes it from the
// streams, checks the plan, and opens and saves the JSON that QTsnConfiguration reads on the device.
#include "mainwindow.h"
#include "ntapplogo.h"

#include <QtCore/qcommandlineparser.h>
#include <QtWidgets/qapplication.h>

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("nttsnplanner"));
    QApplication::setOrganizationName(QStringLiteral("open-nt"));
    QApplication::setApplicationDisplayName(QStringLiteral("TSN Planner"));
    QApplication::setApplicationVersion(QStringLiteral(NT_VERSION_STRING));
    QApplication::setWindowIcon(NtTools::ntLogoIcon());
    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Plan the gate schedule and streams of a TSN interface, as JSON for QTsnConfiguration."));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("file"), QStringLiteral("A TSN configuration to open."),
                                 QStringLiteral("[file]"));
    QCommandLineOption grab(QStringLiteral("grab"), QStringLiteral("Save a picture of the window to <file> and exit."),
                            QStringLiteral("file"));
    parser.addOption(grab);
    parser.process(app);

    NtTsnPlannerApp::MainWindow window;
    window.show();
    if (!parser.positionalArguments().isEmpty())
        window.openFile(parser.positionalArguments().constFirst());
    if (parser.isSet(grab)) {
        for (int i = 0; i < 5; ++i)
            QCoreApplication::processEvents();
        return window.grab().save(parser.value(grab)) ? 0 : 1;
    }
    return QApplication::exec();
}
