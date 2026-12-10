// MIT License - see LICENSE
//
// Tests for the main window of ntdesigner: new forms from the templates, opening and saving, the docks following the
// active form. The window is on the offscreen platform.
#include "formwindow_p.h"
#include "mainwindow.h"
#include "objectinspector_p.h"
#include "propertyeditor_p.h"
#include "templates.h"
#include "widgetbox_p.h"

#include <QtCore/QtCore>
#include <QtGui/QtGui>
#include <QtWidgets/QtWidgets>

#include <cstdio>

using namespace QtDesignerPrivate;

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("NtDesignerTest"));
    QApplication::setApplicationName(QStringLiteral("ntdesigner-test"));
    QTemporaryDir config;
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, config.path());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, config.path());

    DesignerMainWindow window;
    window.show();
    CHECK(window.forms().isEmpty());
    CHECK(!window.widgetBox()->classNames().isEmpty());

    // Every template is a form that builds, and the dialogs close with their buttons.
    const auto templates = formTemplates();
    CHECK(templates.size() >= 5);
    for (const FormTemplate &t : templates) {
        FormWindow *f = window.newForm(t.contents);
        CHECK(f && f->mainContainer());
        if (f) {
            CHECK(f->isDirty()); // new, not saved
            f->setDirty(false);
        }
    }
    CHECK(window.forms().size() == templates.size());
    FormWindow *dialog = window.forms().first();
    CHECK(dialog->mainContainer()->inherits("QDialog"));
    CHECK(dialog->widgetNamed(QStringLiteral("buttonBox")));
    CHECK(dialog->contents().contains(QLatin1String("<slot>accept()</slot>")));
    QWidget *preview = dialog->createPreview();
    CHECK(preview && preview->findChild<QDialogButtonBox *>());
    delete preview;

    // The docks follow the active form.
    FormWindow *widgetForm = window.forms().last();
    window.activateWindow();
    QCoreApplication::processEvents();
    CHECK(window.currentForm() == widgetForm);
    QWidget *label = widgetForm->insertWidget(QStringLiteral("QLabel"), widgetForm->mainContainer(), QPoint(10, 10));
    CHECK(label);
    CHECK(window.objectInspector()->objectCount() == 2);
    CHECK(window.propertyEditor()->itemFor(QStringLiteral("text")) != nullptr);

    // Save, then open the file again.
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("made.ui"));
    CHECK(widgetForm->saveAs(path));
    CHECK(!widgetForm->isDirty());
    // The saved form is open under that name: opening it again shows that window.
    CHECK(window.openFile(path) == widgetForm);
    // A copy elsewhere is a second form with the same widgets.
    const QString copy = dir.filePath(QStringLiteral("copy.ui"));
    CHECK(QFile::copy(path, copy));
    const qsizetype before = window.forms().size();
    FormWindow *again = window.openFile(copy);
    CHECK(again && again != widgetForm && window.forms().size() == before + 1);
    CHECK(again->widgetNamed(QStringLiteral("label")));
    CHECK(window.openFile(copy) == again);
    CHECK(again->contents() == widgetForm->contents());

    for (FormWindow *f : window.forms())
        f->setDirty(false);
    CHECK(window.closeAllForms());
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    CHECK(window.forms().isEmpty());

    // The grid and the window come back from the settings of the last run.
    QSettings saved(QStringLiteral("Nt"), QStringLiteral("ntdesigner"));
    saved.setValue(QStringLiteral("gridX"), 20);
    saved.setValue(QStringLiteral("gridY"), 16);
    saved.setValue(QStringLiteral("showGrid"), false);
    saved.sync();
    DesignerMainWindow second;
    second.show();
    FormWindow *gridded = second.newForm(templates.first().contents);
    CHECK(gridded && gridded->grid() == QSize(20, 16) && !gridded->gridVisible());
    gridded->setDirty(false);
    CHECK(second.close()); // saves the settings
    QSettings after(QStringLiteral("Nt"), QStringLiteral("ntdesigner"));
    CHECK(after.value(QStringLiteral("gridX")).toInt() == 20 &&
          !after.value(QStringLiteral("windowState")).toByteArray().isEmpty());

    std::printf(g_failures ? "%d failure(s)\n" : "all designer app tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
