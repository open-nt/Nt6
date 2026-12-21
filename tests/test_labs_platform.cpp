// MIT License - see LICENSE
//
// Tests for Qt.labs.platform on the offscreen platform: the menu model and the QMenu that shows it, menu item
// groups, the menu bar, the system tray icon, the dialogs answered through the widgets that show them, and
// StandardPaths.
#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qstandardpaths.h>
#include <QtCore/qtemporarydir.h>
#include <QtGui/qaction.h>
#include <QtQml/QtQml>
#include <QtQuick/qquickitem.h>
#include <QtQuick/qquickwindow.h>
#include <QtWidgets/qabstractbutton.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qcolordialog.h>
#include <QtWidgets/qfiledialog.h>
#include <QtWidgets/qmenu.h>
#include <QtWidgets/qmessagebox.h>
#include <QtWidgets/qsystemtrayicon.h>

#include "qquicklabsplatform_p.h"

#include <cstdio>
#include <memory>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

static QString g_dir;

// A QML document, made in its own engine, whose root object stays alive while the scene does.
struct Scene {
    QQmlEngine engine;
    std::unique_ptr<QObject> root;

    explicit Scene(const char *body) {
        QQmlComponent component(&engine);
        const QByteArray source = QByteArray("import QtQuick\nimport Qt.labs.platform\n") + body + "\n";
        component.setData(source, QUrl::fromLocalFile(g_dir + QStringLiteral("/scene.qml")));
        root.reset(component.create());
        if (!root)
            std::printf("  %s\n", component.errorString().toUtf8().constData());
    }

    template <typename T> T *find(const char *name) const {
        return root ? root->findChild<T *>(QString::fromLatin1(name)) : nullptr;
    }

    // Evaluates the JavaScript expression `expr` with the ids of the document in scope.
    QVariant eval(const char *expr) {
        if (!root)
            return {};
        QQmlComponent component(&engine);
        const QByteArray source = QByteArray("import QtQuick\nimport Qt.labs.platform\nQtObject {\n"
                                             "property var result\nComponent.onCompleted: result = (") +
                                  expr + ")\n}\n";
        component.setData(source, QUrl::fromLocalFile(g_dir + QStringLiteral("/eval.qml")));
        std::unique_ptr<QObject> object(component.create(qmlContext(root.get())));
        if (!object) {
            std::printf("  %s\n", component.errorString().toUtf8().constData());
            return {};
        }
        return object->property("result");
    }
};

static void testMenuModel() {
    Scene s(R"qml(
QtObject {
    property var log: []
    property MenuBar menuBar: MenuBar {
        id: bar
        objectName: "bar"
        Menu {
            id: fileMenu
            objectName: "file"
            title: "&File"
            MenuItem { objectName: "open"; text: "Open"; shortcut: "Ctrl+O"; onTriggered: log.push("open") }
            MenuSeparator { objectName: "sep" }
            Menu {
                id: recent
                objectName: "recent"
                title: "Recent"
                MenuItem { text: "a.txt" }
            }
            MenuItem { objectName: "quit"; text: "Quit"; role: MenuItem.QuitRole }
        }
        Menu { objectName: "edit"; title: "Edit"; type: Menu.EditMenu }
    }
})qml");
    CHECK(s.root);
    auto *bar = s.find<QQuickLabsPlatformMenuBar>("bar");
    auto *file = s.find<QQuickLabsPlatformMenu>("file");
    auto *recent = s.find<QQuickLabsPlatformMenu>("recent");
    auto *edit = s.find<QQuickLabsPlatformMenu>("edit");
    CHECK(bar && file && recent && edit);
    if (!bar || !file || !recent || !edit)
        return;
    CHECK(bar->menuList().size() == 2);
    CHECK(file->menuBar() == bar);
    CHECK(edit->type() == QQuickLabsPlatformMenu::EditMenu);
    CHECK(bar->window() == nullptr);

    const QList<QQuickLabsPlatformMenuItem *> items = file->itemList();
    CHECK(items.size() == 4);
    CHECK(items.value(1) && items.value(1)->isSeparator());
    CHECK(items.value(2) == recent->menuItem());
    CHECK(recent->menuItem()->subMenu() == recent);
    CHECK(recent->menuItem()->text() == QStringLiteral("Recent"));
    CHECK(recent->parentMenu() == file);
    CHECK(items.value(0)->menu() == file);
    CHECK(items.value(3)->role() == QQuickLabsPlatformMenuItem::QuitRole);
    CHECK(s.eval("bar.menus.length").toInt() == 2);
    CHECK(s.eval("fileMenu.items.length").toInt() == 4);
    CHECK(s.eval("fileMenu.items[3].text").toString() == QStringLiteral("Quit"));
    CHECK(s.eval("recent.parentMenu === fileMenu").toBool());

    // The menu that shows it.
    QMenu *menu = file->widget();
    CHECK(menu);
    if (!menu)
        return;
    CHECK(menu->title() == QStringLiteral("&File"));
    const QList<QAction *> actions = menu->actions();
    CHECK(actions.size() == 4);
    if (actions.size() == 4) {
        CHECK(actions[0]->text() == QStringLiteral("Open"));
        CHECK(actions[0]->shortcut() == QKeySequence(QStringLiteral("Ctrl+O")));
        CHECK(actions[1]->isSeparator());
        CHECK(QMenu::menuInAction(actions[2]) == recent->widget());
        CHECK(actions[3]->menuRole() == QAction::QuitRole);
        actions[0]->trigger();
        CHECK(s.eval("log.join(',')").toString() == QStringLiteral("open"));
    }

    // Items added, inserted and removed from JavaScript follow in the menu.
    s.eval("fileMenu.insertItem(1, Qt.createQmlObject('import Qt.labs.platform; MenuItem { text: \"Save\" }', "
           "fileMenu))");
    CHECK(file->itemList().size() == 5);
    CHECK(menu->actions().size() == 5);
    CHECK(menu->actions().value(1) && menu->actions().value(1)->text() == QStringLiteral("Save"));
    s.eval("fileMenu.removeMenu(recent)");
    CHECK(file->itemList().size() == 4);
    CHECK(menu->actions().size() == 4);
    CHECK(recent->parentMenu() == nullptr);
    s.eval("fileMenu.clear()");
    CHECK(file->itemList().isEmpty());
    CHECK(menu->actions().isEmpty());

    // State follows into the action.
    auto *item = new QQuickLabsPlatformMenuItem(file);
    item->setText(QStringLiteral("Bold"));
    file->addItem(item);
    item->setCheckable(true);
    item->setEnabled(false);
    CHECK(item->action()->isCheckable());
    CHECK(!item->action()->isEnabled());
    item->setVisible(false);
    CHECK(!item->action()->isVisible());
    file->setEnabled(false);
    CHECK(!menu->isEnabled());
    file->setMinimumWidth(240);
    CHECK(menu->minimumWidth() == 240);
}

static void testGroups() {
    Scene s(R"qml(
QtObject {
    property var log: []
    property Menu menu: Menu {
        id: view
        objectName: "view"
        MenuItemGroup { id: zoom; objectName: "zoom"; items: view.items; onTriggered: (item) => log.push(item.text) }
        MenuItem { objectName: "small"; text: "Small"; checkable: true }
        MenuItem { objectName: "medium"; text: "Medium"; checkable: true; checked: true }
        MenuItem { objectName: "large"; text: "Large"; checkable: true }
    }
})qml");
    auto *group = s.find<QQuickLabsPlatformMenuItemGroup>("zoom");
    auto *small = s.find<QQuickLabsPlatformMenuItem>("small");
    auto *medium = s.find<QQuickLabsPlatformMenuItem>("medium");
    auto *large = s.find<QQuickLabsPlatformMenuItem>("large");
    auto *view = s.find<QQuickLabsPlatformMenu>("view");
    CHECK(group && small && medium && large && view);
    if (!group || !small || !medium || !large || !view)
        return;
    // The binding to view.items is evaluated before the items are added, so the group gets them added here.
    for (QQuickLabsPlatformMenuItem *item : view->itemList())
        group->addItem(item);
    CHECK(group->itemList().size() == 3);
    CHECK(small->group() == group);
    CHECK(group->checkedItem() == medium);

    large->setChecked(true);
    CHECK(group->checkedItem() == large);
    CHECK(!medium->isChecked());

    // A click through the menu checks the item and leaves the others unchecked.
    QMenu *menu = view->widget();
    CHECK(menu && menu->actions().size() == 3);
    small->action()->trigger();
    CHECK(small->isChecked());
    CHECK(!large->isChecked());
    CHECK(group->checkedItem() == small);
    CHECK(s.eval("log.join(',')").toString() == QStringLiteral("Small"));
    // Clicking the checked item of an exclusive group keeps it checked.
    small->action()->trigger();
    CHECK(small->isChecked());
    CHECK(small->action()->isChecked());

    // A group that is not exclusive lets several be checked.
    group->setExclusive(false);
    medium->setChecked(true);
    CHECK(small->isChecked() && medium->isChecked());

    // A disabled group disables its items, but an item enabled again stays disabled while the group is.
    group->setEnabled(false);
    CHECK(!small->action()->isEnabled());
    CHECK(small->isEnabled());
    group->setEnabled(true);
    CHECK(small->action()->isEnabled());
    group->setVisible(false);
    CHECK(!large->action()->isVisible());

    group->removeItem(large);
    CHECK(large->group() == nullptr);
    CHECK(large->action()->isVisible());
    group->clear();
    CHECK(group->itemList().isEmpty());

    // toggle() flips an item without a group.
    const bool before = large->isChecked();
    large->toggle();
    CHECK(large->isChecked() != before);
}

static void testTrayIcon() {
    Scene s(R"qml(
QtObject {
    property SystemTrayIcon tray: SystemTrayIcon {
        objectName: "tray"
        tooltip: "Nt"
        icon.name: "document-open"
        menu: Menu { objectName: "trayMenu"; MenuItem { text: "Quit" } }
    }
})qml");
    auto *tray = s.find<QQuickLabsPlatformSystemTrayIcon>("tray");
    auto *menu = s.find<QQuickLabsPlatformMenu>("trayMenu");
    CHECK(tray && menu);
    if (!tray || !menu)
        return;
    CHECK(!tray->isVisible());
    CHECK(tray->widget() == nullptr);
    CHECK(menu->systemTrayIcon() == tray);
    CHECK(tray->icon()->name() == QStringLiteral("document-open"));
    CHECK(s.eval("tray.available === false || tray.available === true").toBool());
    CHECK(s.eval("SystemTrayIcon.DoubleClick").toInt() == 2);

    int activations = 0;
    int lastReason = -1;
    QObject::connect(tray, &QQuickLabsPlatformSystemTrayIcon::activated, [&](int reason) {
        ++activations;
        lastReason = reason;
    });
    tray->show();
    CHECK(tray->isVisible());
    QSystemTrayIcon *widget = tray->widget();
    CHECK(widget);
    if (widget) {
        CHECK(widget->toolTip() == QStringLiteral("Nt"));
        CHECK(widget->contextMenu() == menu->widget());
        CHECK(widget->isVisible());
        emit widget->activated(QSystemTrayIcon::Trigger);
        CHECK(activations == 1 && lastReason == QQuickLabsPlatformSystemTrayIcon::Trigger);
    }
    tray->setTooltip(QStringLiteral("Nt 6"));
    CHECK(!widget || widget->toolTip() == QStringLiteral("Nt 6"));
    tray->hide();
    CHECK(!widget || !widget->isVisible());
}

static void testDialogs() {
    QTemporaryDir dir;
    QFile file(dir.path() + QStringLiteral("/notes.txt"));
    CHECK(file.open(QIODevice::WriteOnly));
    file.write("x");
    file.close();

    Scene s(R"qml(
QtObject {
    property var log: []
    property FileDialog fileDialog: FileDialog {
        objectName: "file"
        title: "Open notes"
        nameFilters: ["Text files (*.txt *.md)", "All files (*)"]
        defaultSuffix: ".txt"
        onAccepted: log.push("accepted " + file.toString().split("/").pop())
        onRejected: log.push("rejected")
    }
    property MessageDialog message: MessageDialog {
        objectName: "message"
        text: "Save changes?"
        buttons: MessageDialog.Yes | MessageDialog.No | MessageDialog.Help
        onYesClicked: log.push("yes")
        onClicked: (button) => log.push("clicked " + button)
        onAccepted: log.push("accepted")
        onRejected: log.push("rejected")
    }
    property ColorDialog colorDialog: ColorDialog { objectName: "color"; color: "red" }
    property FolderDialog folderDialog: FolderDialog { objectName: "folder" }
})qml");
    auto *fileDialog = s.find<QQuickLabsPlatformFileDialog>("file");
    auto *message = s.find<QQuickLabsPlatformMessageDialog>("message");
    auto *color = s.find<QQuickLabsPlatformColorDialog>("color");
    auto *folder = s.find<QQuickLabsPlatformFolderDialog>("folder");
    CHECK(fileDialog && message && color && folder);
    if (!fileDialog || !message || !color || !folder)
        return;

    // FileDialog
    CHECK(fileDialog->defaultSuffix() == QStringLiteral("txt"));
    // As in Qt, no filter is chosen before the dialog opens.
    CHECK(fileDialog->selectedNameFilter()->index() == -1);
    CHECK(fileDialog->selectedNameFilter()->name().isEmpty());
    fileDialog->selectedNameFilter()->setIndex(0);
    CHECK(fileDialog->selectedNameFilter()->name() == QStringLiteral("Text files"));
    CHECK(fileDialog->selectedNameFilter()->extensions() == QStringList({QStringLiteral("txt"), QStringLiteral("md")}));
    CHECK(s.eval("fileDialog.selectedNameFilter.extensions.length").toInt() == 2);
    fileDialog->selectedNameFilter()->setIndex(1);
    CHECK(fileDialog->selectedNameFilter()->name() == QStringLiteral("All files"));
    CHECK(fileDialog->selectedNameFilter()->extensions().isEmpty());
    fileDialog->selectedNameFilter()->setIndex(0);
    fileDialog->setFolder(QUrl::fromLocalFile(dir.path()));
    s.eval("fileDialog.open()");
    CHECK(fileDialog->isVisible());
    auto *widget = qobject_cast<QFileDialog *>(fileDialog->widget());
    CHECK(widget && widget->isVisible());
    if (widget) {
        CHECK(widget->windowTitle() == QStringLiteral("Open notes"));
        CHECK(widget->fileMode() == QFileDialog::ExistingFile);
        widget->selectFile(file.fileName());
        widget->accept();
        CHECK(!fileDialog->isVisible());
        CHECK(fileDialog->file() == QUrl::fromLocalFile(file.fileName()));
        CHECK(fileDialog->files().size() == 1);
        CHECK(fileDialog->result() == QQuickLabsPlatformDialog::Accepted);
        CHECK(s.eval("log.pop()").toString() == QStringLiteral("accepted notes.txt"));
    }
    fileDialog->setFileMode(QQuickLabsPlatformFileDialog::SaveFile);
    fileDialog->open();
    CHECK(widget && widget->acceptMode() == QFileDialog::AcceptSave);
    fileDialog->close();
    CHECK(!fileDialog->isVisible());
    CHECK(widget && !widget->isVisible());
    CHECK(s.eval("log.length").toInt() == 0); // close() neither accepts nor rejects
    fileDialog->open();
    if (widget)
        widget->reject();
    CHECK(s.eval("log.pop()").toString() == QStringLiteral("rejected"));
    CHECK(fileDialog->result() == QQuickLabsPlatformDialog::Rejected);

    // MessageDialog
    message->open();
    auto *box = qobject_cast<QMessageBox *>(message->widget());
    CHECK(box && box->isVisible());
    if (box) {
        CHECK(box->text() == QStringLiteral("Save changes?"));
        QAbstractButton *yes = box->button(QMessageBox::Yes);
        CHECK(yes && box->button(QMessageBox::No) && box->button(QMessageBox::Help));
        if (yes)
            yes->click();
        CHECK(!message->isVisible());
        CHECK(message->result() == QQuickLabsPlatformDialog::Accepted);
        CHECK(s.eval("log.join(',')").toString() ==
              QStringLiteral("clicked %1,yes,accepted").arg(int(QQuickLabsPlatformMessageDialog::Yes)));
        s.eval("log.length = 0");
        message->open();
        if (QAbstractButton *no = box->button(QMessageBox::No))
            no->click();
        CHECK(s.eval("log.pop()").toString() == QStringLiteral("rejected"));
        CHECK(message->result() == QQuickLabsPlatformDialog::Rejected);
        // A button of neither role only closes, with the button as the result.
        s.eval("log.length = 0");
        message->open();
        if (QAbstractButton *help = box->button(QMessageBox::Help))
            help->click();
        CHECK(!message->isVisible());
        CHECK(message->result() == QQuickLabsPlatformMessageDialog::Help);
        CHECK(s.eval("log.join(',')").toString() ==
              QStringLiteral("clicked %1").arg(int(QQuickLabsPlatformMessageDialog::Help)));
    }

    // ColorDialog
    CHECK(color->currentColor() == QColor(Qt::red));
    color->open();
    auto *colorWidget = qobject_cast<QColorDialog *>(color->widget());
    CHECK(colorWidget && colorWidget->currentColor() == QColor(Qt::red));
    if (colorWidget) {
        colorWidget->setCurrentColor(QColor(Qt::blue));
        CHECK(color->currentColor() == QColor(Qt::blue));
        CHECK(color->color() == QColor(Qt::red));
        colorWidget->accept();
        CHECK(color->color() == QColor(Qt::blue));
    }

    // FolderDialog
    folder->setFolder(QUrl::fromLocalFile(dir.path()));
    folder->open();
    auto *folderWidget = qobject_cast<QFileDialog *>(folder->widget());
    CHECK(folderWidget && folderWidget->fileMode() == QFileDialog::Directory);
    if (folderWidget) {
        folderWidget->accept();
        CHECK(folder->folder().toLocalFile().startsWith(QDir(dir.path()).canonicalPath()) ||
              folder->folder().toLocalFile().startsWith(dir.path()));
    }

    // visible: true opens a dialog made with it.
    Scene shown(R"qml(MessageDialog { text: "Hi"; visible: true })qml");
    auto *hi = qobject_cast<QQuickLabsPlatformMessageDialog *>(shown.root.get());
    CHECK(hi && hi->isVisible() && hi->widget() && hi->widget()->isVisible());
}

static void testStandardPaths() {
    Scene s("QtObject {}");
    CHECK(s.eval("StandardPaths.writableLocation(StandardPaths.TempLocation)").toUrl() ==
          QUrl::fromLocalFile(QStandardPaths::writableLocation(QStandardPaths::TempLocation)));
    CHECK(s.eval("StandardPaths.standardLocations(StandardPaths.HomeLocation).length").toInt() >= 1);
    CHECK(s.eval("StandardPaths.findExecutable('sh').toString()").toString().endsWith(QStringLiteral("/sh")));
    CHECK(s.eval("StandardPaths.findExecutable('nt-no-such-program').toString()").toString().isEmpty());
}

int main(int argc, char **argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    // The tray icon must not reach the desktop's session bus.
    qputenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=/nonexistent/nt-labs-platform-test");
    QApplication app(argc, argv);
    QTemporaryDir dir;
    g_dir = dir.path();
    testMenuModel();
    testGroups();
    testTrayIcon();
    testDialogs();
    testStandardPaths();
    if (g_failures) {
        std::printf("%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("All Qt.labs.platform tests passed\n");
    return 0;
}
