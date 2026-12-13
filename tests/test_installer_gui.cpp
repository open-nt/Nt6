// MIT License - see LICENSE
//
// Nt Installer GUI: the wizard walks through an installation made by ntbinarycreator (the folder, the components, the
// license, the installation) and then, as the maintenance tool, removes a component and the rest. Runs on the
// offscreen platform. With NT_INSTALLER_SHOTS set to a directory, a picture of each page is saved there.
//
// The tools are named by NT_NTBINARYCREATOR and NT_NTINSTALLERBASE.
#include <QtCore>
#include <QtInstaller>
#include <QtInstallerGui>
#include <QtWidgets>

#include <cstdio>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

using namespace QInstaller;

namespace {

bool writeFile(const QString &path, const QByteArray &data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(data) == data.size();
}

QByteArray packageXml(const QByteArray &displayName, const QByteArray &more) {
    return "<Package>\n<DisplayName>" + displayName + "</DisplayName>\n<Description>The " + displayName +
           " of the product, described in a sentence that is long enough to "
           "wrap.</Description>\n<Version>1.0.0</Version>\n"
           "<ReleaseDate>2026-12-10</ReleaseDate>\n" +
           more + "</Package>\n";
}

void spin(int msecs) {
    QEventLoop loop;
    QTimer::singleShot(msecs, &loop, [&] { loop.quit(); });
    loop.exec();
}

void shot(QWidget *widget, const QString &name) {
    spin(50);
    const QString dir = qEnvironmentVariable("NT_INSTALLER_SHOTS");
    if (!dir.isEmpty()) {
        QDir().mkpath(dir);
        widget->grab().save(dir + QLatin1Char('/') + name + QStringLiteral(".png"));
    }
}

QTreeWidgetItem *itemNamed(QTreeWidget *tree, const QString &text) {
    QList<QTreeWidgetItem *> pending;
    for (int i = 0; i < tree->topLevelItemCount(); ++i)
        pending.append(tree->topLevelItem(i));
    while (!pending.isEmpty()) {
        QTreeWidgetItem *item = pending.takeFirst();
        if (item->text(0) == text)
            return item;
        for (int i = 0; i < item->childCount(); ++i)
            pending.append(item->child(i));
    }
    return nullptr;
}

} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    const QString creator = qEnvironmentVariable("NT_NTBINARYCREATOR");
    const QString base = qEnvironmentVariable("NT_NTINSTALLERBASE");
    const QTemporaryDir temporary;
    if (creator.isEmpty() || base.isEmpty() || !temporary.isValid()) {
        std::printf("FAIL NT_NTBINARYCREATOR and NT_NTINSTALLERBASE are not set\n");
        return 1;
    }
    const QString root = QDir(temporary.path()).canonicalPath();

    // a product with two optional parts, one of them with a license of its own
    const QString project = root + QStringLiteral("/project");
    writeFile(project + QStringLiteral("/config/config.xml"),
              "<Installer>\n<Name>Nt Product</Name>\n<Version>1.0.0</Version>\n<Title>Nt Product Setup</Title>\n"
              "<Publisher>Vendor</Publisher>\n<Logo>logo.png</Logo>\n<TargetDir>@HomeDir@/nt-product-gui-test</"
              "TargetDir>\n</Installer>\n");
    // the logo, at the top right of every page: a plain square, or the picture NT_INSTALLER_LOGO names
    const QString logo = qEnvironmentVariable("NT_INSTALLER_LOGO");
    QImage square(64, 64, QImage::Format_ARGB32);
    square.fill(QColor(0xFF, 0x40, 0x20));
    CHECK(logo.isEmpty() ? square.save(project + QStringLiteral("/config/logo.png"))
                         : QFile::copy(logo, project + QStringLiteral("/config/logo.png")));
    const QString packages = project + QStringLiteral("/packages");
    writeFile(packages + QStringLiteral("/com.vendor.product/meta/package.xml"),
              packageXml("Product", "<Default>true</Default>\n<Licenses><License name=\"Product License\" "
                                    "file=\"license.txt\"/></Licenses>\n"));
    writeFile(packages + QStringLiteral("/com.vendor.product/meta/license.txt"),
              "Permission is hereby granted\nto test.\n\nConditions:\n- one\n- two\n    indented\n");
    writeFile(packages + QStringLiteral("/com.vendor.product/data/bin/app"), "#!/bin/sh\n");
    // the picture of the product (Nt's own): its parts show it too, the tools have none
    QImage productIcon(32, 32, QImage::Format_ARGB32);
    productIcon.fill(QColor(0x20, 0xC0, 0x40));
    CHECK(productIcon.save(packages + QStringLiteral("/com.vendor.product/meta/icon.png")));
    writeFile(packages + QStringLiteral("/com.vendor.product.docs/meta/package.xml"),
              packageXml("Documentation", "<Default>true</Default>\n"));
    writeFile(packages + QStringLiteral("/com.vendor.product.docs/data/doc/index.html"), "<html/>\n");
    writeFile(packages + QStringLiteral("/com.vendor.product.examples/meta/package.xml"), packageXml("Examples", ""));
    writeFile(packages + QStringLiteral("/com.vendor.product.examples/data/examples/hello.cpp"), "int main() {}\n");
    writeFile(packages + QStringLiteral("/com.vendor.tools/meta/package.xml"),
              packageXml("Tools", "<Default>true</Default>\n"));
    writeFile(packages + QStringLiteral("/com.vendor.tools/data/tools/tool"), "#!/bin/sh\n");
    writeFile(packages + QStringLiteral("/com.vendor.hidden/meta/package.xml"),
              packageXml("Hidden", "<Virtual>true</Virtual>\n"));
    const QString installer = root + QStringLiteral("/installer.run");
    CHECK(QProcess::execute(creator, {QStringLiteral("-c"), project + QStringLiteral("/config/config.xml"),
                                      QStringLiteral("-p"), packages, QStringLiteral("-t"), base, installer}) == 0);

    const QString target = root + QStringLiteral("/installed/product");
    {
        PackageManagerCore core;
        CHECK(core.load(installer));
        PackageManagerGui gui(&core);
        CHECK(gui.packageManagerCore() == &core);
        CHECK(gui.windowTitle() == QLatin1String("Nt Product Setup"));
        CHECK(!PackageManagerGui::defaultStyleSheet().isEmpty());
        gui.show();
        spin(50);

        // the introduction
        CHECK(gui.currentId() == PackageManagerCore::Introduction);
        CHECK(gui.currentPageWidget() == gui.pageById(PackageManagerCore::Introduction));
        CHECK(gui.pageById(PackageManagerCore::StartMenuSelection) == nullptr);
        CHECK(gui.isButtonEnabled(QWizard::NextButton));
        shot(&gui, QStringLiteral("1-introduction"));
        if (logo.isEmpty()) { // at its own size, 64 pixels, 20 from the right, its middle at 34
            const QImage picture = gui.grab().toImage();
            CHECK(picture.pixelColor(picture.width() - 42, 34) == QColor(0xFF, 0x40, 0x20));
            CHECK(picture.pixelColor(picture.width() - 10, 34) != QColor(0xFF, 0x40, 0x20));
        }
        gui.clickButton(QWizard::NextButton);

        // the folder: what cannot be used keeps the wizard here
        CHECK(gui.currentId() == PackageManagerCore::TargetDirectory);
        auto *edit = gui.currentPageWidget()->findChild<QLineEdit *>(QStringLiteral("TargetDirectoryLineEdit"));
        auto *warning = gui.currentPageWidget()->findChild<QLabel *>(QStringLiteral("WarningLabel"));
        CHECK(edit && warning);
        CHECK(edit->text() == QDir::homePath() + QStringLiteral("/nt-product-gui-test"));
        edit->setText(QStringLiteral("relative/path"));
        CHECK(!gui.isButtonEnabled(QWizard::NextButton) && warning->text().contains(QStringLiteral("relative")));
        edit->setText(QString());
        CHECK(!gui.isButtonEnabled(QWizard::NextButton) && warning->text().contains(QStringLiteral("empty")));
        edit->setText(installer);
        CHECK(!gui.isButtonEnabled(QWizard::NextButton));
        gui.clickButton(QWizard::NextButton);
        CHECK(gui.currentId() == PackageManagerCore::TargetDirectory);
        edit->setText(target);
        CHECK(gui.isButtonEnabled(QWizard::NextButton) && warning->text().isEmpty());
        shot(&gui, QStringLiteral("2-target-directory"));
        gui.clickButton(QWizard::NextButton);
        CHECK(core.targetDir() == target);

        // the components
        CHECK(gui.currentId() == PackageManagerCore::ComponentSelection);
        auto *tree = gui.currentPageWidget()->findChild<QTreeWidget *>(QStringLiteral("ComponentsTreeView"));
        CHECK(tree != nullptr);
        QTreeWidgetItem *product = itemNamed(tree, QStringLiteral("Product"));
        QTreeWidgetItem *docs = itemNamed(tree, QStringLiteral("Documentation"));
        QTreeWidgetItem *examples = itemNamed(tree, QStringLiteral("Examples"));
        CHECK(product && docs && examples && itemNamed(tree, QStringLiteral("Hidden")) == nullptr);
        CHECK(docs->parent() == product && product->childCount() == 2);
        CHECK(product->checkState(0) == Qt::PartiallyChecked); // one of its two parts
        CHECK(docs->checkState(0) == Qt::Checked && examples->checkState(0) == Qt::Unchecked);
        auto *description = gui.currentPageWidget()->findChild<QLabel *>(QStringLiteral("ComponentDescriptionLabel"));
        tree->setCurrentItem(examples);
        CHECK(description->text().startsWith(QStringLiteral("The Examples")));
        auto *icon = gui.currentPageWidget()->findChild<QLabel *>(QStringLiteral("ComponentIconLabel"));
        CHECK(icon != nullptr && icon->isVisible()); // the product's, inherited
        CHECK(!product->icon(0).isNull() && !docs->icon(0).isNull());
        QTreeWidgetItem *tools = itemNamed(tree, QStringLiteral("Tools"));
        CHECK(tools != nullptr && tools->icon(0).isNull());
        tree->setCurrentItem(tools);
        CHECK(!icon->isVisible());
        tree->setCurrentItem(examples);
        shot(&gui, QStringLiteral("3-components"));
        examples->setCheckState(0, Qt::Checked);
        CHECK(product->checkState(0) == Qt::Checked);
        product->setCheckState(0, Qt::Unchecked);
        CHECK(docs->checkState(0) == Qt::Unchecked && examples->checkState(0) == Qt::Unchecked);
        CHECK(gui.isButtonEnabled(QWizard::NextButton));
        tools = itemNamed(tree, QStringLiteral("Tools"));
        CHECK(tools != nullptr && tools->checkState(0) == Qt::Checked);
        tools->setCheckState(0, Qt::Unchecked);
        CHECK(!gui.isButtonEnabled(QWizard::NextButton)); // nothing to install
        gui.currentPageWidget()->findChild<QPushButton *>(QStringLiteral("SelectAllComponentsButton"))->click();
        CHECK(examples->checkState(0) == Qt::Checked && product->checkState(0) == Qt::Checked);
        gui.currentPageWidget()->findChild<QPushButton *>(QStringLiteral("DeselectAllComponentsButton"))->click();
        CHECK(product->checkState(0) == Qt::Unchecked);
        gui.currentPageWidget()->findChild<QPushButton *>(QStringLiteral("ResetComponentsButton"))->click();
        CHECK(docs->checkState(0) == Qt::Checked && examples->checkState(0) == Qt::Unchecked);
        CHECK(gui.currentPageWidget()
                  ->findChild<QLabel *>(QStringLiteral("ComponentSizeLabel"))
                  ->text()
                  .contains(QStringLiteral("bytes")));
        gui.clickButton(QWizard::NextButton);
        CHECK(core.componentByName(QStringLiteral("com.vendor.product.docs"))->isSelected());
        CHECK(!core.componentByName(QStringLiteral("com.vendor.product.examples"))->isSelected());

        // the license has to be accepted
        CHECK(gui.currentId() == PackageManagerCore::LicenseCheck);
        auto *text = gui.currentPageWidget()->findChild<QPlainTextEdit *>(QStringLiteral("LicenseTextBrowser"));
        auto *accept = gui.currentPageWidget()->findChild<QCheckBox *>(QStringLiteral("AcceptLicenseCheckBox"));
        // lines broken at a fixed column are joined; paragraphs, list items and indented lines are kept
        CHECK(text->toPlainText() ==
              QLatin1String("Permission is hereby granted to test.\n\nConditions:\n- one\n- two\n    indented"));
        CHECK(!accept->isChecked() && !gui.isButtonEnabled(QWizard::NextButton));
        accept->setChecked(true);
        CHECK(gui.isButtonEnabled(QWizard::NextButton));
        shot(&gui, QStringLiteral("4-license"));
        gui.clickButton(QWizard::NextButton);

        // the summary, then the installation, which goes on to the last page by itself
        CHECK(gui.currentId() == PackageManagerCore::ReadyForInstallation);
        CHECK(gui.currentPageWidget()->findChild<QLabel *>(QStringLiteral("MessageLabel"))->text().contains(target));
        CHECK(
            gui.currentPageWidget()->findChild<QPlainTextEdit *>(QStringLiteral("TaskDetailsBrowser"))->toPlainText() ==
            QLatin1String("Components to install:\nProduct\nDocumentation\nTools"));
        CHECK(gui.button(QWizard::CommitButton)->text() == QLatin1String("&Install"));
        shot(&gui, QStringLiteral("5-ready"));
        gui.clickButton(QWizard::CommitButton);
        CHECK(gui.currentId() == PackageManagerCore::PerformInstallation);
        for (int i = 0; i < 200 && gui.currentId() != PackageManagerCore::InstallationFinished; ++i)
            spin(25);
        CHECK(gui.currentId() == PackageManagerCore::InstallationFinished);
        CHECK(core.status() == PackageManagerCore::Success);
        CHECK(QFileInfo::exists(target + QStringLiteral("/bin/app")) &&
              QFileInfo::exists(target + QStringLiteral("/doc/index.html")));
        CHECK(!QFileInfo::exists(target + QStringLiteral("/examples")));
        CHECK(QFileInfo::exists(target + QStringLiteral("/maintenancetool")));
        auto *performed = gui.pageById(PackageManagerCore::PerformInstallation);
        CHECK(performed->findChild<QProgressBar *>(QStringLiteral("ProgressBar"))->value() == 100);
        CHECK(performed->findChild<QPlainTextEdit *>(QStringLiteral("DetailsBrowser"))
                  ->toPlainText()
                  .contains(QStringLiteral("Extracting")));
        CHECK(gui.currentPageWidget()
                  ->findChild<QLabel *>(QStringLiteral("MessageLabel"))
                  ->text()
                  .contains(QStringLiteral("Click Finish")));
        CHECK(!gui.currentPageWidget()->findChild<QCheckBox *>(QStringLiteral("RunItCheckBox"))->isVisible());
        shot(&gui, QStringLiteral("7-finished"));
        gui.setCurrentId(PackageManagerCore::PerformInstallation);
        shot(&gui, QStringLiteral("6-installing"));
        gui.setCurrentId(PackageManagerCore::InstallationFinished);
        gui.clickButton(QWizard::FinishButton);
        CHECK(gui.result() == QDialog::Accepted);
    }

    // the maintenance tool: one component goes, the rest stays
    {
        PackageManagerCore core;
        CHECK(core.load(target + QStringLiteral("/maintenancetool")));
        PackageManagerGui gui(&core);
        CHECK(gui.windowTitle() == QLatin1String("Maintain Nt Product"));
        gui.show();
        spin(50);
        CHECK(gui.pageById(PackageManagerCore::TargetDirectory) == nullptr);
        auto *some = gui.currentPageWidget()->findChild<QRadioButton *>(QStringLiteral("PackageManagerRadioButton"));
        auto *everything = gui.currentPageWidget()->findChild<QRadioButton *>(QStringLiteral("UninstallerRadioButton"));
        CHECK(some && everything && everything->isChecked());
        some->setChecked(true);
        shot(&gui, QStringLiteral("8-maintenance"));
        gui.clickButton(QWizard::NextButton);
        CHECK(core.isPackageManager());
        CHECK(gui.currentId() == PackageManagerCore::ComponentSelection);
        auto *tree = gui.currentPageWidget()->findChild<QTreeWidget *>(QStringLiteral("ComponentsTreeView"));
        QTreeWidgetItem *docs = itemNamed(tree, QStringLiteral("Documentation"));
        QTreeWidgetItem *examples = itemNamed(tree, QStringLiteral("Examples"));
        CHECK(docs->checkState(0) == Qt::Checked && examples->checkState(0) == Qt::Unchecked);
        CHECK((examples->flags() & Qt::ItemIsEnabled) == 0); // nothing to add it from
        CHECK(!gui.isButtonEnabled(QWizard::NextButton));    // nothing changed yet
        QTreeWidgetItem *tools = itemNamed(tree, QStringLiteral("Tools"));
        tools->setCheckState(0, Qt::Unchecked);
        CHECK(gui.isButtonEnabled(QWizard::NextButton));
        gui.clickButton(QWizard::NextButton);
        CHECK(gui.currentId() == PackageManagerCore::ReadyForInstallation);
        CHECK(
            gui.currentPageWidget()->findChild<QPlainTextEdit *>(QStringLiteral("TaskDetailsBrowser"))->toPlainText() ==
            QLatin1String("Components to remove:\nTools"));
        gui.clickButton(QWizard::CommitButton);
        for (int i = 0; i < 200 && gui.currentId() != PackageManagerCore::InstallationFinished; ++i)
            spin(25);
        CHECK(core.status() == PackageManagerCore::Success);
        CHECK(!QFileInfo::exists(target + QStringLiteral("/tools")) &&
              QFileInfo::exists(target + QStringLiteral("/doc/index.html")) &&
              QFileInfo::exists(target + QStringLiteral("/bin/app")));
        gui.clickButton(QWizard::FinishButton);
    }
    // and then everything
    {
        PackageManagerCore core;
        CHECK(core.load(target + QStringLiteral("/maintenancetool")));
        PackageManagerGui gui(&core);
        gui.show();
        spin(50);
        gui.clickButton(QWizard::NextButton);
        CHECK(core.isUninstaller());
        CHECK(gui.currentId() == PackageManagerCore::ReadyForInstallation); // the components are passed over
        CHECK(gui.button(QWizard::CommitButton)->text() == QLatin1String("U&ninstall"));
        gui.clickButton(QWizard::CommitButton);
        for (int i = 0; i < 200 && gui.currentId() != PackageManagerCore::InstallationFinished; ++i)
            spin(25);
        CHECK(core.status() == PackageManagerCore::Success);
        CHECK(!QFileInfo::exists(root + QStringLiteral("/installed")));
        gui.clickButton(QWizard::FinishButton);
    }

    if (g_failures == 0)
        std::printf("installer gui tests: PASS\n");
    else
        std::printf("installer gui tests: %d FAILED\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
