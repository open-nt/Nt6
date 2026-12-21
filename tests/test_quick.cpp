// MIT License - see LICENSE
//
// Tests for Nt Quick on the offscreen platform: items and their geometry, anchors, the QtQuick types, positioners,
// Repeater and Loader, states, animations, input to MouseArea and Keys, and what the software renderer draws.
#include <QtCore/qcoreapplication.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qtimer.h>
#include <QtCore/qtemporarydir.h>
#include <QtCore/qfile.h>
#include <QtGui/qevent.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qimage.h>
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

static QObject *make(QQmlEngine &engine, const char *qml) {
    QQmlComponent component(&engine);
    component.setData(QByteArray(qml), QUrl(QStringLiteral("file:///test.qml")));
    QObject *o = component.create();
    if (!o)
        std::printf("  %s\n", component.errorString().toUtf8().constData());
    return o;
}

static QVariant prop(QObject *o, const char *name) { return o ? o->property(name) : QVariant(); }

static QQuickItem *child(QObject *root, const char *name) {
    return root ? root->findChild<QQuickItem *>(QString::fromLatin1(name)) : nullptr;
}

static void wait(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

static void testItems() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick 2.15
Item {
    width: 200; height: 100
    Rectangle { objectName: "r"; anchors.fill: parent; anchors.margins: 10; color: "red"; radius: 4 }
    Rectangle { objectName: "s"; width: 20; height: 20; anchors.right: parent.right; anchors.bottom: parent.bottom
                color: Qt.rgba(0, 1, 0, 1) }
    Text { objectName: "t"; text: "Hello"; font.pixelSize: 20; color: Qt.darker("white", 2) }
}
)"));
    CHECK(root != nullptr);
    QQuickItem *r = child(root.get(), "r");
    CHECK(r != nullptr);
    if (r) {
        CHECK(r->x() == 10 && r->y() == 10 && r->width() == 180 && r->height() == 80);
        CHECK(prop(r, "color").value<QColor>() == QColor(255, 0, 0));
    }
    QQuickItem *s = child(root.get(), "s");
    if (s) {
        CHECK(s->x() == 180 && s->y() == 80);
        CHECK(prop(s, "color").value<QColor>() == QColor(0, 255, 0));
    }
    QQuickItem *t = child(root.get(), "t");
    CHECK(t != nullptr);
    if (t) {
        CHECK(prop(t, "font").value<QFont>().pixelSize() == 20);
        CHECK(t->implicitWidth() > 0 && t->implicitHeight() > 0);
        CHECK(prop(t, "color").value<QColor>() == QColor(127, 127, 127));
    }
}

static void testQtObject() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick 2.15
Item {
    property int align: Qt.AlignHCenter
    property int key: Qt.Key_Return
    property bool same: Qt.colorEqual("red", "#ff0000")
    property string name: Qt.lighter("#404040", 2).toString()
}
)"));
    CHECK(root != nullptr);
    CHECK(prop(root.get(), "align").toInt() == Qt::AlignHCenter);
    CHECK(prop(root.get(), "key").toInt() == Qt::Key_Return);
    CHECK(prop(root.get(), "same").toBool());
    CHECK(!prop(root.get(), "name").toString().isEmpty());
}

// The children that a component is written with go to the default property of its base type, and those of its users
// to the default property it declares.
static void testDefaultPropertyOfComponent() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick
Item {
    component Holder: Item {
        default property alias content: inner.data
        Item { id: inner; objectName: "inner" }
        Item { objectName: "beside" }
    }
    component Keeper: Item {
        default property list<QtObject> things
        Item { objectName: "own" }
    }
    Holder { objectName: "holder"; Item { objectName: "given" } }
    Keeper { objectName: "keeper"; property int kept: things.length; Item { objectName: "kept" } }
}
)"));
    CHECK(root != nullptr);
    QQuickItem *holder = child(root.get(), "holder");
    QQuickItem *inner = child(root.get(), "inner");
    QQuickItem *given = child(root.get(), "given");
    CHECK(holder && holder->childItems().size() == 2);
    CHECK(inner && inner->parentItem() == holder);
    CHECK(given && given->parentItem() == inner);
    QQuickItem *keeper = child(root.get(), "keeper");
    CHECK(keeper && keeper->childItems().size() == 1);
    CHECK(prop(keeper, "kept").toInt() == 1);
}

static void testPositioners() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick 2.15
Item {
    Column {
        objectName: "col"; spacing: 5
        Rectangle { objectName: "a"; width: 30; height: 10 }
        Rectangle { objectName: "b"; width: 50; height: 20 }
    }
    Row {
        objectName: "row"; y: 100; spacing: 2
        Repeater { model: 3; Rectangle { objectName: "cell" + index; width: 10; height: 10 } }
    }
}
)"));
    CHECK(root != nullptr);
    QQuickItem *b = child(root.get(), "b");
    QQuickItem *col = child(root.get(), "col");
    if (b && col) {
        CHECK(b->y() == 15);
        CHECK(col->implicitWidth() == 50 && col->implicitHeight() == 35);
    } else {
        CHECK(false);
    }
    QQuickItem *row = child(root.get(), "row");
    CHECK(row != nullptr);
    if (!row)
        return;
    CHECK(row->implicitWidth() == 34);
    // The Repeater's items are visual children of the row, after the Repeater itself.
    QQuickItem *cell2 = nullptr;
    for (QQuickItem *item : row->childItems())
        if (item->objectName() == QLatin1String("cell2"))
            cell2 = item;
    CHECK(cell2 != nullptr);
    if (cell2)
        CHECK(cell2->x() == 24);
}

static void testLoader() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick 2.15
Item {
    width: 100; height: 50
    property bool on: true
    Loader { objectName: "loader"; anchors.fill: parent; active: on
             sourceComponent: Rectangle { objectName: "inner"; color: "blue" } }
}
)"));
    CHECK(root != nullptr);
    QQuickItem *loader = child(root.get(), "loader");
    CHECK(loader != nullptr);
    if (!loader)
        return;
    auto *item = prop(loader, "item").value<QQuickItem *>();
    CHECK(item != nullptr);
    if (item)
        CHECK(item->width() == 100 && item->height() == 50);
    root->setProperty("on", false);
    CHECK(prop(loader, "item").value<QQuickItem *>() == nullptr);
}

static void testStates() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick 2.15
Rectangle {
    width: 10; color: "red"
    states: State { name: "big"; PropertyChanges { target: root2; width: 40 } }
    id: root2
}
)"));
    CHECK(root != nullptr);
    if (!root)
        return;
    root->setProperty("state", QStringLiteral("big"));
    CHECK(prop(root.get(), "width").toDouble() == 40);
    root->setProperty("state", QString());
    CHECK(prop(root.get(), "width").toDouble() == 10);
}

static void testAnimation() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick 2.15
Item {
    width: 0
    NumberAnimation on width { to: 100; duration: 50; easing.type: Easing.InOutQuad }
}
)"));
    CHECK(root != nullptr);
    wait(200);
    CHECK(prop(root.get(), "width").toDouble() == 100);
}

static void testView() {
    QQuickView view;
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    view.resize(64, 32);
    QQmlComponent component(view.engine());
    component.setData(QByteArray(R"(
import QtQuick 2.15
Rectangle {
    color: "blue"
    property int clicks: 0
    property int keys: 0
    focus: true
    Keys.onPressed: (event) => { if (event.key === Qt.Key_A) { keys++; event.accepted = true } }
    MouseArea { anchors.fill: parent; onClicked: parent.clicks++ }
    Rectangle { x: 32; width: 32; height: 32; color: "#ff0000" }
}
)"),
                      QUrl(QStringLiteral("file:///view.qml")));
    auto *item = qobject_cast<QQuickItem *>(component.create());
    CHECK(item != nullptr);
    if (!item) {
        std::printf("  %s\n", component.errorString().toUtf8().constData());
        return;
    }
    item->setParentItem(view.contentItem());
    item->setSize(QSizeF(64, 32));
    view.show();
    const QImage image = view.grabWindow();
    CHECK(!image.isNull());
    if (!image.isNull()) {
        CHECK(image.pixelColor(10, 10) == QColor(0, 0, 255));
        CHECK(image.pixelColor(50, 10) == QColor(255, 0, 0));
    }

    QMouseEvent press(QEvent::MouseButtonPress, QPointF(5, 5), QPointF(5, 5), Qt::LeftButton, Qt::LeftButton,
                      Qt::NoModifier);
    QCoreApplication::sendEvent(&view, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, QPointF(5, 5), QPointF(5, 5), Qt::LeftButton, Qt::NoButton,
                        Qt::NoModifier);
    QCoreApplication::sendEvent(&view, &release);
    CHECK(prop(item, "clicks").toInt() == 1);

    item->forceActiveFocus();
    QKeyEvent key(QEvent::KeyPress, Qt::Key_A, Qt::NoModifier, QStringLiteral("a"));
    QCoreApplication::sendEvent(&view, &key);
    CHECK(prop(item, "keys").toInt() == 1);
    delete item;
}

// A view that follows the root item, or the other way round, starts at the size of the item.
static void testViewInitialSize() {
    QTemporaryDir dir;
    QFile file(dir.path() + QStringLiteral("/sized.qml"));
    CHECK(file.open(QIODevice::WriteOnly));
    file.write("import QtQuick\nItem { width: 90; height: 70 }\n");
    file.close();
    for (const QQuickView::ResizeMode mode : {QQuickView::SizeViewToRootObject, QQuickView::SizeRootObjectToView}) {
        QQuickView view;
        view.setResizeMode(mode);
        view.setSource(QUrl::fromLocalFile(file.fileName()));
        CHECK(view.size() == QSize(90, 70));
        view.show();
        CHECK(view.size() == QSize(90, 70));
    }
    QQuickView view;
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    view.resize(120, 100);
    view.setSource(QUrl::fromLocalFile(file.fileName()));
    CHECK(view.size() == QSize(120, 100));
    CHECK(view.rootObject() && view.rootObject()->width() == 120);
}

int main(int argc, char **argv) {
    ::setenv("QT_QPA_PLATFORM", "offscreen", 1);
    QGuiApplication app(argc, argv);
    testItems();
    testQtObject();
    testDefaultPropertyOfComponent();
    testPositioners();
    testLoader();
    testStates();
    testAnimation();
    testView();
    testViewInitialSize();
    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    else
        std::printf("all Nt Quick tests passed\n");
    return g_failures ? 1 : 0;
}
