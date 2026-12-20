// MIT License - see LICENSE
//
// Tests for QtQuick.Dialogs on the offscreen platform: MessageDialog, ColorDialog, FontDialog, FileDialog and
// FolderDialog, opened in a window and answered with clicks and keys on their user interfaces.
#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qfile.h>
#include <QtCore/qtemporarydir.h>
#include <QtCore/qtimer.h>
#include <QtGui/qevent.h>
#include <QtGui/qfontdatabase.h>
#include <QtGui/qguiapplication.h>
#include <QtQml/QtQml>
#include <QtQuick/qquickitem.h>
#include <QtQuick/qquickview.h>
#include <QtQuick/qquickwindow.h>

#include <cstdio>
#include <cstdlib>
#include <memory>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

static QVariant prop(QObject *o, const char *name) { return o ? o->property(name) : QVariant(); }

static QObject *child(QObject *root, const char *name) {
    return root ? root->findChild<QObject *>(QString::fromLatin1(name)) : nullptr;
}

static void wait(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

static void click(QWindow *window, QPointF pos) {
    QMouseEvent press(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(window, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(window, &release);
}

static void key(QWindow *window, int code) {
    QKeyEvent press(QEvent::KeyPress, code, Qt::NoModifier);
    QCoreApplication::sendEvent(window, &press);
    QKeyEvent release(QEvent::KeyRelease, code, Qt::NoModifier);
    QCoreApplication::sendEvent(window, &release);
}

static QPointF centre(QQuickItem *item) { return item->mapToScene(QPointF(item->width() / 2, item->height() / 2)); }

// The user interface the dialog shows while it is open.
static QObject *impl(QObject *dialog) {
    return dialog ? dialog->findChild<QObject *>(QString(), Qt::FindDirectChildrenOnly) : nullptr;
}

// The item named \a name in the window's items, which hold the open dialog's user interface.
static QQuickItem *findItem(QQuickItem *item, const QString &name, const char *property = "objectName") {
    if (!item)
        return nullptr;
    if (item->property(property).toString() == name)
        return item;
    const auto children = item->childItems();
    for (QQuickItem *c : children) {
        if (QQuickItem *found = findItem(c, name, property))
            return found;
    }
    return nullptr;
}

static QQuickWindow *g_window = nullptr;

static QQuickItem *uiItem(QObject *, const char *name) {
    return g_window ? findItem(g_window->contentItem(), QString::fromLatin1(name)) : nullptr;
}

// The button of the open dialog that reads \a text.
static QQuickItem *button(const char *text) {
    if (!g_window)
        return nullptr;
    QQuickItem *found = findItem(g_window->contentItem(), QString::fromLatin1(text), "text");
    return found && found->metaObject()->indexOfProperty("checkable") >= 0 ? found : nullptr;
}

struct Window {
    QQuickView view;
    QQmlEngine *engine = nullptr;
    std::unique_ptr<QQuickItem> root;

    explicit Window(const QByteArray &qml) {
        view.resize(640, 480);
        engine = view.engine();
        QQmlComponent component(engine);
        component.setData(qml, QUrl(QStringLiteral("file:///dialogs.qml")));
        root.reset(qobject_cast<QQuickItem *>(component.create()));
        if (!root) {
            std::printf("  %s\n", component.errorString().toUtf8().constData());
            return;
        }
        root->setParentItem(view.contentItem());
        g_window = &view;
        view.show();
        wait(20);
    }
};

static void testMessageDialog() {
    Window w(R"(
import QtQuick
import QtQuick.Dialogs
Item {
    width: 640; height: 480
    property int accepts: 0
    property int rejects: 0
    property int lastButton: -1
    property int lastRole: -2
    MessageDialog {
        objectName: "message"
        title: "Unsaved changes"
        text: "The document has been modified."
        informativeText: "Do you want to save your changes?"
        buttons: MessageDialog.Save | MessageDialog.Discard | MessageDialog.Cancel
        onAccepted: accepts++
        onRejected: rejects++
        onButtonClicked: (button, role) => { lastButton = button; lastRole = role }
    }
}
)");
    CHECK(w.root != nullptr);
    QObject *dialog = child(w.root.get(), "message");
    CHECK(dialog != nullptr);
    if (!dialog)
        return;
    CHECK(!prop(dialog, "visible").toBool());
    CHECK(QMetaObject::invokeMethod(dialog, "open"));
    wait(10);
    CHECK(prop(dialog, "visible").toBool());
    QObject *ui = impl(dialog);
    CHECK(ui != nullptr);
    CHECK(prop(ui, "visible").toBool());
    CHECK(prop(ui, "title").toString() == QStringLiteral("Unsaved changes"));
    QQuickItem *text = uiItem(dialog, "text");
    CHECK(text && text->property("text").toString() == QStringLiteral("The document has been modified."));

    // Clicking Save accepts.
    QQuickItem *box = uiItem(dialog, "buttonBox");
    CHECK(box != nullptr);
    QQuickItem *save = button("Save");
    CHECK(save != nullptr);
    if (save) {
        click(&w.view, centre(save));
        wait(10);
    }
    CHECK(prop(w.root.get(), "accepts").toInt() == 1);
    CHECK(prop(w.root.get(), "lastButton").toInt() == 0x00000800);
    CHECK(prop(w.root.get(), "lastRole").toInt() == 0); // AcceptRole
    CHECK(!prop(dialog, "visible").toBool());
    CHECK(!prop(ui, "visible").toBool());
    CHECK(prop(dialog, "result").toInt() == 1);

    // Escape rejects.
    QMetaObject::invokeMethod(dialog, "open");
    wait(10);
    CHECK(prop(dialog, "visible").toBool());
    key(&w.view, Qt::Key_Escape);
    wait(10);
    CHECK(prop(w.root.get(), "rejects").toInt() == 1);
    CHECK(!prop(dialog, "visible").toBool());
    CHECK(prop(dialog, "result").toInt() == 0);

    // visible: true opens it, and close() closes it without an answer.
    dialog->setProperty("visible", true);
    wait(10);
    CHECK(prop(ui, "visible").toBool());
    QMetaObject::invokeMethod(dialog, "close");
    CHECK(!prop(ui, "visible").toBool());
    CHECK(prop(w.root.get(), "accepts").toInt() == 1);
    CHECK(prop(w.root.get(), "rejects").toInt() == 1);
}

static void testColorDialog() {
    Window w(R"(
import QtQuick
import QtQuick.Dialogs
Item {
    width: 640; height: 480
    property color chosen: "black"
    ColorDialog {
        objectName: "color"
        selectedColor: "#ff0000"
        onAccepted: chosen = selectedColor
    }
}
)");
    QObject *dialog = child(w.root.get(), "color");
    CHECK(dialog != nullptr);
    if (!dialog)
        return;
    QMetaObject::invokeMethod(dialog, "open");
    wait(10);
    QQuickItem *hex = uiItem(dialog, "hex");
    CHECK(hex && hex->property("text").toString() == QStringLiteral("#ff0000"));
    QQuickItem *value = uiItem(dialog, "value");
    CHECK(value && qAbs(value->property("value").toReal() - 1.0) < 0.01);
    // Halving the value darkens the colour; Cancel keeps the selected one.
    if (value)
        value->setProperty("value", 0.5);
    CHECK(qvariant_cast<QColor>(prop(dialog, "ntCurrent")).value() == 128);
    CHECK(hex && hex->property("text").toString() == QStringLiteral("#800000"));
    QMetaObject::invokeMethod(dialog, "reject");
    CHECK(qvariant_cast<QColor>(prop(dialog, "selectedColor")) == QColor(255, 0, 0));

    // Text sets the colour, and OK selects it.
    QMetaObject::invokeMethod(dialog, "open");
    wait(10);
    CHECK(value && qAbs(value->property("value").toReal() - 1.0) < 0.01);
    bool ok = false;
    QMetaObject::invokeMethod(dialog, "ntSetText", Q_RETURN_ARG(bool, ok), Q_ARG(QString, QStringLiteral("#00ff00")));
    CHECK(ok);
    QMetaObject::invokeMethod(dialog, "ntSetText", Q_RETURN_ARG(bool, ok), Q_ARG(QString, QStringLiteral("nonsense")));
    CHECK(!ok);
    QQuickItem *okButton = button("OK");
    CHECK(okButton != nullptr);
    if (okButton) {
        click(&w.view, centre(okButton));
        wait(10);
    }
    CHECK(qvariant_cast<QColor>(prop(dialog, "selectedColor")) == QColor(0, 255, 0));
    CHECK(qvariant_cast<QColor>(prop(w.root.get(), "chosen")) == QColor(0, 255, 0));
    CHECK(!prop(dialog, "visible").toBool());
}

static void testFontDialog() {
    Window w(R"(
import QtQuick
import QtQuick.Dialogs
Item {
    width: 640; height: 480
    FontDialog { objectName: "font"; selectedFont: Qt.font({ family: "Sans", pointSize: 14 }) }
}
)");
    QObject *dialog = child(w.root.get(), "font");
    CHECK(dialog != nullptr);
    if (!dialog)
        return;
    // The container of check.sh has no fonts, so the list of families can be empty there.
    if (!QFontDatabase::families().isEmpty())
        CHECK(!prop(dialog, "ntFamilies").toStringList().isEmpty());
    else
        std::puts("SKIP: no fonts for the families of FontDialog");
    QMetaObject::invokeMethod(dialog, "open");
    wait(10);
    QQuickItem *size = uiItem(dialog, "size");
    CHECK(size && size->property("value").toInt() == 14);
    QQuickItem *bold = uiItem(dialog, "bold");
    CHECK(bold != nullptr);
    if (bold) {
        click(&w.view, centre(bold));
        wait(10);
    }
    CHECK(qvariant_cast<QFont>(prop(dialog, "currentFont")).bold());
    CHECK(!qvariant_cast<QFont>(prop(dialog, "selectedFont")).bold());
    if (size)
        size->setProperty("value", 20);
    QMetaObject::invokeMethod(dialog, "accept");
    const QFont chosen = qvariant_cast<QFont>(prop(dialog, "selectedFont"));
    CHECK(chosen.bold());
    CHECK(chosen.pointSize() == 20);
}

static void testFileDialogs() {
    QTemporaryDir dir;
    CHECK(dir.isValid());
    for (const char *name : {"a.txt", "b.png", "c.txt"}) {
        QFile file(dir.filePath(QString::fromLatin1(name)));
        CHECK(file.open(QIODevice::WriteOnly));
    }
    CHECK(QDir(dir.path()).mkdir(QStringLiteral("sub")));
    const QByteArray folder = QUrl::fromLocalFile(dir.path()).toString().toUtf8();

    const QByteArray qml = R"QML(
import QtQuick
import QtQuick.Dialogs
Item {
    width: 640; height: 480
    property int accepts: 0
    FileDialog {
        objectName: "file"
        currentFolder: "@FOLDER@"
        nameFilters: ["Text files (*.txt)", "All files (*)"]
        onAccepted: accepts++
    }
    FolderDialog { objectName: "folder"; currentFolder: "@FOLDER@" }
}
)QML";
    Window w(QByteArray(qml).replace("@FOLDER@", folder));
    QObject *dialog = child(w.root.get(), "file");
    CHECK(dialog != nullptr);
    if (!dialog)
        return;
    QMetaObject::invokeMethod(dialog, "open");
    wait(20);
    QObject *ui = impl(dialog);
    // The folder first, then the text files only.
    const QVariantList entries = prop(ui, "entries").toList();
    CHECK(entries.size() == 3);
    if (entries.size() == 3) {
        CHECK(entries[0].toMap().value(QStringLiteral("name")).toString() == QStringLiteral("sub"));
        CHECK(entries[0].toMap().value(QStringLiteral("folder")).toBool());
        CHECK(entries[1].toMap().value(QStringLiteral("name")).toString() == QStringLiteral("a.txt"));
    }
    // Clicking a file chooses it; Open accepts it.
    QQuickItem *list = uiItem(dialog, "entries");
    QQuickItem *a = findItem(list, QStringLiteral("a.txt"), "text");
    CHECK(a != nullptr);
    if (a) {
        click(&w.view, centre(a));
        wait(10);
    }
    QQuickItem *name = uiItem(dialog, "name");
    CHECK(name && name->property("text").toString() == QStringLiteral("a.txt"));
    QQuickItem *open = uiItem(dialog, "accept");
    CHECK(open && open->property("text").toString() == QStringLiteral("Open"));
    if (open) {
        click(&w.view, centre(open));
        wait(10);
    }
    CHECK(prop(w.root.get(), "accepts").toInt() == 1);
    CHECK(prop(dialog, "selectedFile").toUrl() == QUrl::fromLocalFile(dir.filePath(QStringLiteral("a.txt"))));
    CHECK(!prop(dialog, "visible").toBool());

    // Several files.
    dialog->setProperty("fileMode", 1);
    QMetaObject::invokeMethod(dialog, "open");
    wait(10);
    const QStringList two{QStringLiteral("a.txt"), QStringLiteral("c.txt")};
    QMetaObject::invokeMethod(dialog, "ntSetCurrentNames", Q_ARG(QStringList, two));
    QMetaObject::invokeMethod(dialog, "accept");
    const QVariant files = prop(dialog, "selectedFiles");
    CHECK(files.value<QList<QUrl>>().size() == 2);

    // Saving adds the default suffix; with nothing named the dialog stays open.
    dialog->setProperty("fileMode", 2);
    dialog->setProperty("defaultSuffix", QStringLiteral(".txt"));
    QMetaObject::invokeMethod(dialog, "open");
    wait(10);
    QMetaObject::invokeMethod(dialog, "ntSetCurrentNames", Q_ARG(QStringList, QStringList()));
    QMetaObject::invokeMethod(dialog, "accept");
    CHECK(prop(dialog, "visible").toBool());
    QMetaObject::invokeMethod(dialog, "ntSetCurrentNames", Q_ARG(QStringList, QStringList{QStringLiteral("report")}));
    QMetaObject::invokeMethod(dialog, "accept");
    CHECK(prop(dialog, "selectedFile").toUrl() == QUrl::fromLocalFile(dir.filePath(QStringLiteral("report.txt"))));
    CHECK(prop(w.root.get(), "accepts").toInt() == 3);

    // FolderDialog: go into "sub" and choose it.
    QObject *folderDialog = child(w.root.get(), "folder");
    CHECK(folderDialog != nullptr);
    if (!folderDialog)
        return;
    QMetaObject::invokeMethod(folderDialog, "open");
    wait(20);
    CHECK(prop(impl(folderDialog), "entries").toList().size() == 1);
    QQuickItem *sub = findItem(uiItem(folderDialog, "entries"), QStringLiteral("sub/"), "text");
    CHECK(sub != nullptr);
    if (sub) {
        click(&w.view, centre(sub));
        wait(10);
    }
    const QUrl subUrl = QUrl::fromLocalFile(dir.filePath(QStringLiteral("sub")));
    CHECK(prop(folderDialog, "currentFolder").toUrl() == subUrl);
    QQuickItem *choose = uiItem(folderDialog, "accept");
    if (choose) {
        click(&w.view, centre(choose));
        wait(10);
    }
    CHECK(prop(folderDialog, "selectedFolder").toUrl() == subUrl);
    CHECK(!prop(folderDialog, "visible").toBool());
}

int main(int argc, char **argv) {
    ::setenv("QT_QPA_PLATFORM", "offscreen", 1);
    QGuiApplication app(argc, argv);
    testMessageDialog();
    testColorDialog();
    testFontDialog();
    testFileDialogs();
    if (g_failures) {
        std::printf("%d failure(s)\n", g_failures);
        return EXIT_FAILURE;
    }
    std::printf("all Quick Dialogs tests passed\n");
    return EXIT_SUCCESS;
}
