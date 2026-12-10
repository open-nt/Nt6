// MIT License - see LICENSE
//
// ntdesigner: a form editor for Qt Widgets Designer forms (.ui files).
#include "formwindow_p.h"
#include "mainwindow.h"

#include <QtCore/qcommandlineparser.h>
#include <QtGui/qpixmap.h>
#include <QtCore/qsettings.h>
#include <QtWidgets/qapplication.h>

#include <cstdio>

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("ntdesigner"));
    QApplication::setOrganizationName(QStringLiteral("Nt"));
    QApplication::setApplicationVersion(QStringLiteral(NT_VERSION_STRING));
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("A form editor for Qt Widgets Designer forms"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("files"), QStringLiteral("Forms (.ui files) to open."),
                                 QStringLiteral("[files...]"));
    QCommandLineOption grab(QStringLiteral("grab"), QStringLiteral("Save a picture of the window to <file> and exit."),
                            QStringLiteral("file"));
    parser.addOption(grab);
    QCommandLineOption select(QStringLiteral("select"), QStringLiteral("Select the widget <name> in the first form."),
                              QStringLiteral("name"));
    parser.addOption(select);
    parser.process(app);

    DesignerMainWindow window;
    window.show();
    const QStringList files = parser.positionalArguments();
    for (const QString &f : files)
        window.openFile(f);
    if (parser.isSet(select))
        if (auto *form = window.currentForm())
            form->setSelection({form->widgetNamed(parser.value(select))});
    if (parser.isSet(grab)) {
        for (int i = 0; i < 5; ++i)
            QCoreApplication::processEvents();
        return window.grab().save(parser.value(grab)) ? 0 : 1;
    }
    if (files.isEmpty() && QSettings(QStringLiteral("Nt"), QStringLiteral("ntdesigner"))
                               .value(QStringLiteral("showNewFormDialog"), true)
                               .toBool())
        window.showNewFormDialog();
    return app.exec();
}
