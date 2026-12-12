// MIT License - see LICENSE
//
// ntdesigner: a form editor for Qt Widgets Designer forms (.ui files).
#include "formwindow_p.h"
#include "mainwindow.h"

#include <QtCore/qcommandlineparser.h>
#include <QtCore/qtimer.h>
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
    QCommandLineOption grabDialog(QStringLiteral("grab-new-form"),
                                  QStringLiteral("Show the New Form dialog, save a picture of it to <file> and exit."),
                                  QStringLiteral("file"));
    parser.addOption(grabDialog);
    QCommandLineOption select(QStringLiteral("select"), QStringLiteral("Select the widget <name> in the first form."),
                              QStringLiteral("name"));
    parser.addOption(select);
    // QApplication reads -style itself; the parser must not take it for an unknown option.
    QStringList arguments = QCoreApplication::arguments();
    for (qsizetype i = 1; i < arguments.size(); ++i) {
        const QString a = arguments.at(i);
        const QString bare = a.startsWith(QLatin1String("--")) ? a.mid(1) : a;
        if (bare == QLatin1String("-style") && i + 1 < arguments.size())
            arguments.remove(i, 2);
        else if (bare.startsWith(QLatin1String("-style=")))
            arguments.removeAt(i);
        else
            continue;
        --i;
    }
    parser.process(arguments);

    DesignerMainWindow window;
    window.show();
    const QStringList files = parser.positionalArguments();
    if (!parser.isSet(grab) && !parser.isSet(grabDialog))
        window.restoreBackups(); // after a crash: the forms that had unsaved changes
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
    if (parser.isSet(grabDialog)) {
        const QString target = parser.value(grabDialog);
        QTimer::singleShot(800, &app, [target] {
            if (QWidget *dialog = QApplication::activeModalWidget()) {
                dialog->grab().save(target);
                dialog->close();
            }
        });
        window.showNewFormDialog();
        return 0;
    }
    if (files.isEmpty() && QSettings(QStringLiteral("Nt"), QStringLiteral("ntdesigner"))
                               .value(QStringLiteral("showNewFormDialog"), true)
                               .toBool())
        window.showNewFormDialog();
    return app.exec();
}
