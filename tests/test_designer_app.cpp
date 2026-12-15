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

    // A form whose file is changed by another program is offered a reload; its own save changes nothing.
    {
        QTemporaryDir dir2;
        const QString wpath = dir2.filePath(QStringLiteral("watched.ui"));
        CHECK(widgetForm->saveAs(wpath));
        FormWindow *watched = window.openFile(wpath);
        CHECK(watched);
        int asked = 0;
        window.setReloadPrompt([&](const QString &, bool) {
            ++asked;
            return true;
        });
        CHECK(!window.reloadIfChanged(wpath) && asked == 0); // the file holds what the form holds
        QString edited = watched->contents();
        edited.replace(QLatin1String("<class>"), QLatin1String("<author>Ada</author><class>"));
        QFile out(wpath);
        CHECK(out.open(QIODevice::WriteOnly) && out.write(edited.toUtf8()) > 0);
        out.close();
        CHECK(window.reloadIfChanged(wpath) && asked == 1);
        CHECK(watched->formSettings().author == QLatin1String("Ada") && !watched->isDirty());
        window.setReloadPrompt([](const QString &, bool) { return false; });
        CHECK(out.open(QIODevice::WriteOnly) && out.write(widgetForm->contents().toUtf8()) > 0);
        out.close();
        CHECK(!window.reloadIfChanged(wpath) && watched->formSettings().author == QLatin1String("Ada"));
        watched->setDirty(false);
    }

    for (FormWindow *f : window.forms())
        f->setDirty(false);
    CHECK(window.closeAllForms());
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    CHECK(window.forms().isEmpty());

    // Backups: a form with unsaved changes is written, a saved or closed one is not, and what is left comes back.
    {
        QTemporaryDir backups;
        DesignerMainWindow crashing;
        crashing.setBackupDirectory(backups.path());
        FormWindow *unsaved = crashing.newForm(templates.first().contents);
        FormWindow *clean = crashing.newForm(templates.last().contents);
        clean->setDirty(false);
        crashing.writeBackups();
        CHECK(QDir(backups.path()).entryList({QStringLiteral("*.ui")}).size() == 1);
        // Another program's backup, as a crash leaves it (a process id that does not exist).
        QDir(backups.path()).mkpath(QStringLiteral("."));
        QFile left(QDir(backups.path()).filePath(QStringLiteral("999999999-1.ui")));
        CHECK(left.open(QIODevice::WriteOnly) && left.write(templates.last().contents.toUtf8()) > 0);
        left.close();
        QFile note(QDir(backups.path()).filePath(QStringLiteral("999999999-1.txt")));
        CHECK(note.open(QIODevice::WriteOnly) && note.write("/tmp/original.ui") > 0);
        note.close();
        DesignerMainWindow recovered;
        recovered.setBackupDirectory(backups.path());
        CHECK(recovered.restoreBackups() == 1); // ours belongs to the running program, only the left one comes back
        CHECK(recovered.forms().size() == 1 && recovered.forms().first()->isDirty() &&
              recovered.forms().first()->fileName() == QLatin1String("/tmp/original.ui"));
        CHECK(!QFile::exists(left.fileName()) && QDir(backups.path()).entryList({QStringLiteral("*.ui")}).size() == 1);
        unsaved->setDirty(false);
        crashing.writeBackups(); // saved: the backup goes
        CHECK(QDir(backups.path()).entryList({QStringLiteral("*.ui")}).isEmpty());
        for (FormWindow *f : recovered.forms())
            f->setDirty(false);
        recovered.closeAllForms();
        for (FormWindow *f : crashing.forms())
            f->setDirty(false);
        crashing.closeAllForms();
    }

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

    // Settings > Additional Fonts: the files are loaded, listed with their families, kept for the next run and
    // removed again. Without a font engine (a build without FreeType) no file loads, and nothing is listed.
    {
        QAction *fonts = nullptr;
        for (QMenu *menu : second.menuBar()->findChildren<QMenu *>())
            if (menu->title() == QLatin1String("&Settings"))
                for (QAction *a : menu->actions())
                    if (a->text() == QLatin1String("Additional Fonts..."))
                        fonts = a;
        CHECK(fonts != nullptr);
        CHECK(!second.addAdditionalFont(QStringLiteral("/nonexistent/font.ttf")));
        CHECK(second.additionalFontFiles().isEmpty());
        const int probe = QFontDatabase::addApplicationFont(QStringLiteral(NT_FONT_FILE));
        const bool engine = probe >= 0;
        if (engine)
            QFontDatabase::removeApplicationFont(probe);
        const QString file = QFileInfo(QStringLiteral(NT_FONT_FILE)).absoluteFilePath();
        CHECK(second.addAdditionalFont(file) == engine);
        if (engine) {
            CHECK(second.additionalFontFiles() == QStringList{file});
            CHECK(!second.additionalFontFamilies(file).isEmpty());
            CHECK(!second.addAdditionalFont(file)); // listed already
            DesignerMainWindow third;
            CHECK(third.additionalFontFiles() == QStringList{file});
            third.removeAllAdditionalFonts();
            CHECK(third.additionalFontFiles().isEmpty());
            second.removeAdditionalFont(file);
            CHECK(second.additionalFontFiles().isEmpty());
            DesignerMainWindow fourth;
            CHECK(fourth.additionalFontFiles().isEmpty());
        }
    }

    std::printf(g_failures ? "%d failure(s)\n" : "all designer app tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
