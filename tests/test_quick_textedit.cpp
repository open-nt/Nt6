// MIT License - see LICENSE
//
// Tests for TextEdit in Nt Quick on the offscreen platform: plain, rich and Markdown text, the cursor and the
// selection, keys, the mouse, undo, the methods of TextEdit, what the renderer draws, and TextDocument with its
// QTextDocument, source and save().
#include <QtCore/qcoreapplication.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qfile.h>
#include <QtCore/qtemporarydir.h>
#include <QtCore/qtimer.h>
#include <QtGui/qclipboard.h>
#include <QtGui/qevent.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qimage.h>
#include <QtGui/qtextcursor.h>
#include <QtGui/qtextdocument.h>
#include <QtGui/qtextlist.h>
#include <QtQml/QtQml>
#include <QtQuick/qquickitem.h>
#include <QtQuick/qquicktextdocument.h>
#include <QtQuick/qquickview.h>
#include <QtQuick/qquickwindow.h>
#include <QtTest/qsignalspy.h>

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

namespace {

QObject *make(QQmlEngine &engine, const char *qml) {
    QQmlComponent component(&engine);
    component.setData(QByteArray(qml), QUrl(QStringLiteral("file:///test.qml")));
    QObject *o = component.create();
    if (!o)
        std::printf("  %s\n", component.errorString().toUtf8().constData());
    return o;
}

QVariant prop(QObject *o, const char *name) { return o ? o->property(name) : QVariant(); }

// A rectangle that QML returns: a QRectF, or an object with x, y, width and height.
QRectF rectOf(const QVariant &value) {
    if (value.metaType() == QMetaType::fromType<QRectF>())
        return value.toRectF();
    const QVariantMap map = value.toMap();
    return QRectF(map.value("x").toDouble(), map.value("y").toDouble(), map.value("width").toDouble(),
                  map.value("height").toDouble());
}

QQuickItem *child(QObject *root, const char *name) {
    return root ? root->findChild<QQuickItem *>(QString::fromLatin1(name)) : nullptr;
}

QVariant call(QObject *o, const char *method, QVariantList args = {}) {
    QVariant result;
    if (!o)
        return result;
    // Through QML, as an application calls them.
    QQmlEngine *engine = qmlEngine(o);
    if (!engine)
        return result;
    QJSValue fn = engine->newQObject(o).property(QString::fromLatin1(method));
    QJSValueList list;
    for (const QVariant &a : args)
        list << engine->toScriptValue(a);
    result = fn.callWithInstance(engine->newQObject(o), list).toVariant();
    return result;
}

void key(QWindow *window, int k, Qt::KeyboardModifiers modifiers = Qt::NoModifier, const QString &text = QString()) {
    QKeyEvent press(QEvent::KeyPress, k, modifiers, text);
    QCoreApplication::sendEvent(window, &press);
    QKeyEvent release(QEvent::KeyRelease, k, modifiers, text);
    QCoreApplication::sendEvent(window, &release);
}

void type(QWindow *window, const QString &text) {
    for (const QChar c : text)
        key(window, c.unicode() == ' ' ? int(Qt::Key_Space) : int(c.toUpper().unicode()), Qt::NoModifier, QString(c));
}

void testPlainAndRich() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick 2.15
Item {
    TextEdit { objectName: "plain"; text: "one\ntwo\nthree" }
    TextEdit { objectName: "rich"; textFormat: TextEdit.RichText; text: "<p>Hello <b>bold</b></p>" }
    TextEdit { objectName: "auto"; text: "<i>looks like html</i>" }
    TextEdit { objectName: "md"; textFormat: TextEdit.MarkdownText; text: "# Title\n\n- a\n- b" }
    TextEdit { objectName: "wrapped"; width: 60; wrapMode: TextEdit.Wrap
               text: "a rather long line of text that wraps in a narrow editor" }
}
)"));
    CHECK(root != nullptr);
    QQuickItem *plain = child(root.get(), "plain");
    CHECK(plain != nullptr);
    if (plain) {
        CHECK(prop(plain, "text").toString() == QString("one\ntwo\nthree"));
        CHECK(prop(plain, "lineCount").toInt() == 3);
        CHECK(prop(plain, "length").toInt() == 13);
        CHECK(plain->implicitWidth() > 0 && plain->implicitHeight() > 0);
        CHECK(prop(plain, "contentHeight").toDouble() > 0);
        CHECK(call(plain, "getText", {4, 7}).toString() == QString("two"));
        CHECK(call(plain, "getText", {0, 7}).toString() == QString("one\ntwo"));
    }
    QQuickItem *rich = child(root.get(), "rich");
    if (rich) {
        CHECK(prop(rich, "text").toString().contains("font-weight"));
        auto *doc = prop(rich, "textDocument").value<QQuickTextDocument *>();
        CHECK(doc != nullptr);
        if (doc) {
            CHECK(doc->textDocument() != nullptr);
            CHECK(doc->textDocument()->toPlainText() == QString("Hello bold"));
        }
        CHECK(call(rich, "getFormattedText", {6, 10}).toString().contains("bold"));
    }
    QQuickItem *autoText = child(root.get(), "auto");
    if (autoText)
        CHECK(prop(autoText, "text").toString().contains("<"));
    QQuickItem *md = child(root.get(), "md");
    if (md) {
        auto *doc = prop(md, "textDocument").value<QQuickTextDocument *>();
        CHECK(doc && doc->textDocument()->toPlainText().startsWith("Title"));
        CHECK(doc && doc->textDocument()->findBlockByNumber(1).textList() != nullptr);
        CHECK(prop(md, "text").toString().contains("# Title"));
    }
    QQuickItem *wrapped = child(root.get(), "wrapped");
    if (wrapped)
        CHECK(prop(wrapped, "lineCount").toInt() > 1);
}

void testMethods() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick 2.15
TextEdit { text: "Hello world" }
)"));
    QObject *edit = root.get();
    CHECK(edit != nullptr);
    if (!edit)
        return;
    QSignalSpy cursorSpy(edit, SIGNAL(cursorPositionChanged()));
    edit->setProperty("cursorPosition", 5);
    CHECK(prop(edit, "cursorPosition").toInt() == 5);
    CHECK(cursorSpy.count() == 1);
    call(edit, "selectWord");
    CHECK(prop(edit, "selectedText").toString() == QString("Hello"));
    CHECK(prop(edit, "selectionStart").toInt() == 0);
    CHECK(prop(edit, "selectionEnd").toInt() == 5);
    call(edit, "select", {6, 11});
    CHECK(prop(edit, "selectedText").toString() == QString("world"));
    call(edit, "deselect");
    CHECK(prop(edit, "selectedText").toString().isEmpty());
    call(edit, "insert", {5, QString(",")});
    CHECK(prop(edit, "text").toString() == QString("Hello, world"));
    call(edit, "remove", {5, 6});
    CHECK(prop(edit, "text").toString() == QString("Hello world"));
    call(edit, "append", {QString("Second line")});
    CHECK(prop(edit, "lineCount").toInt() == 2);
    CHECK(prop(edit, "canUndo").toBool());
    call(edit, "undo");
    CHECK(prop(edit, "text").toString() == QString("Hello world"));
    CHECK(prop(edit, "canRedo").toBool());
    call(edit, "redo");
    CHECK(prop(edit, "lineCount").toInt() == 2);
    call(edit, "selectAll");
    CHECK(prop(edit, "selectedText").toString() == QString("Hello world\nSecond line"));
    call(edit, "moveCursorSelection", {2, QVariant(0)});
    CHECK(prop(edit, "selectionStart").toInt() == 0);
    CHECK(prop(edit, "selectionEnd").toInt() == 2);
    const QRectF rect = rectOf(call(edit, "positionToRectangle", {6}));
    CHECK(rect.x() > 0);
    CHECK(call(edit, "positionAt", {rect.x() + 1, rect.center().y()}).toInt() == 6);
    const QRectF second = rectOf(call(edit, "positionToRectangle", {13}));
    CHECK(second.y() > rect.y());
    call(edit, "clear");
    CHECK(prop(edit, "text").toString().isEmpty());
    CHECK(prop(edit, "length").toInt() == 0);
}

void testKeysAndMouse() {
    QQuickView view;
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    view.resize(240, 120);
    QQmlComponent component(view.engine());
    component.setData(QByteArray(R"(
import QtQuick 2.15
Rectangle {
    color: "white"
    property alias edit: edit
    property string clicked
    TextEdit {
        id: edit
        objectName: "edit"
        anchors.fill: parent
        font.pixelSize: 16
        textFormat: TextEdit.RichText
        text: "<p>start <a href=\"https://open-nt.org\">link</a></p>"
        onLinkActivated: (link) => parent.clicked = link
    }
}
)"),
                      QUrl(QStringLiteral("file:///edit.qml")));
    auto *root = qobject_cast<QQuickItem *>(component.create());
    CHECK(root != nullptr);
    if (!root) {
        std::printf("  %s\n", component.errorString().toUtf8().constData());
        return;
    }
    root->setParentItem(view.contentItem());
    root->setSize(QSizeF(240, 120));
    view.show();
    QQuickItem *edit = child(root, "edit");
    CHECK(edit != nullptr);
    if (!edit)
        return;
    edit->forceActiveFocus();
    CHECK(edit->hasActiveFocus());
    CHECK(prop(edit, "cursorVisible").toBool());
    key(&view, Qt::Key_End, Qt::ControlModifier);
    type(&view, " more");
    auto *doc = prop(edit, "textDocument").value<QQuickTextDocument *>()->textDocument();
    CHECK(doc->toPlainText() == QString("start link more"));
    key(&view, Qt::Key_Return);
    type(&view, "next");
    CHECK(doc->blockCount() == 2);
    CHECK(prop(edit, "lineCount").toInt() == 2);
    key(&view, Qt::Key_Backspace);
    CHECK(doc->toPlainText().endsWith("nex"));
    key(&view, Qt::Key_Left, Qt::ShiftModifier);
    key(&view, Qt::Key_Left, Qt::ShiftModifier);
    CHECK(prop(edit, "selectedText").toString() == QString("ex"));
    key(&view, Qt::Key_Up);
    CHECK(prop(edit, "cursorPosition").toInt() < doc->findBlockByNumber(1).position());
    key(&view, Qt::Key_Home);
    CHECK(prop(edit, "cursorPosition").toInt() == 0);
    for (int i = 0; i < 3; ++i)
        key(&view, Qt::Key_Z, Qt::ControlModifier);
    CHECK(doc->blockCount() == 1);
    key(&view, Qt::Key_A, Qt::ControlModifier);
    CHECK(prop(edit, "selectionEnd").toInt() == prop(edit, "length").toInt());
    if (QClipboard *clipboard = QGuiApplication::clipboard()) {
        key(&view, Qt::Key_C, Qt::ControlModifier);
        CHECK(clipboard->text() == QString("start link more"));
    }

    // What is drawn: text, then a selection in its color.
    const QImage plainImage = view.grabWindow();
    CHECK(!plainImage.isNull());
    int selected = 0;
    for (int y = 0; y < plainImage.height(); ++y)
        for (int x = 0; x < plainImage.width(); ++x)
            if (plainImage.pixelColor(x, y) == QColor(0, 0, 128))
                ++selected;
    CHECK(selected > 20);

    // A click on the link activates it; a press and a drag selects.
    const QRectF linkRect = rectOf(call(edit, "positionToRectangle", {8}));
    const QPointF onLink(linkRect.x() + 2, linkRect.center().y());
    CHECK(call(edit, "linkAt", {onLink.x(), onLink.y()}).toString() == QString("https://open-nt.org"));
    QMouseEvent press(QEvent::MouseButtonPress, onLink, onLink, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&view, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, onLink, onLink, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&view, &release);
    CHECK(prop(root, "clicked").toString() == QString("https://open-nt.org"));
    const QPointF from(2, linkRect.center().y());
    QMouseEvent down(QEvent::MouseButtonPress, from, from, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&view, &down);
    QMouseEvent drag(QEvent::MouseMove, onLink, onLink, Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&view, &drag);
    QMouseEvent up(QEvent::MouseButtonRelease, onLink, onLink, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&view, &up);
    CHECK(prop(edit, "selectedText").toString().startsWith("start"));

    // Read only: keys move but do not edit.
    edit->setProperty("readOnly", true);
    type(&view, "x");
    CHECK(!doc->toPlainText().contains('x'));
    delete root;
}

void testTextDocument() {
    QTemporaryDir dir;
    const QString html = dir.path() + QStringLiteral("/notes.html");
    {
        QFile file(html);
        CHECK(file.open(QIODevice::WriteOnly));
        file.write("<p>From a <b>file</b></p>");
    }
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick 2.15
TextEdit { textFormat: TextEdit.RichText }
)"));
    QObject *edit = root.get();
    CHECK(edit != nullptr);
    if (!edit)
        return;
    auto *doc = prop(edit, "textDocument").value<QQuickTextDocument *>();
    CHECK(doc != nullptr);
    if (!doc)
        return;
    QSignalSpy statusSpy(doc, &QQuickTextDocument::statusChanged);
    doc->setSource(QUrl::fromLocalFile(html));
    CHECK(doc->status() == QQuickTextDocument::Status::Loaded);
    CHECK(statusSpy.count() >= 1);
    CHECK(doc->textDocument()->toPlainText() == QString("From a file"));
    CHECK(!doc->isModified());

    // A QTextCursor on the document edits what the editor shows.
    QTextCursor cursor(doc->textDocument());
    cursor.movePosition(QTextCursor::End);
    cursor.insertText(" and more");
    CHECK(prop(edit, "text").toString().contains("and more"));
    CHECK(doc->isModified());

    const QString md = dir.path() + QStringLiteral("/notes.md");
    doc->saveAs(QUrl::fromLocalFile(md));
    CHECK(doc->status() == QQuickTextDocument::Status::Saved);
    CHECK(!doc->isModified());
    CHECK(doc->source() == QUrl::fromLocalFile(md));
    QFile saved(md);
    CHECK(saved.open(QIODevice::ReadOnly));
    const QString written = QString::fromUtf8(saved.readAll());
    CHECK(written.contains("**file**"));
    CHECK(written.contains("and more"));

    doc->setSource(QUrl::fromLocalFile(dir.path() + QStringLiteral("/missing.txt")));
    CHECK(doc->status() == QQuickTextDocument::Status::ReadError);
    CHECK(!doc->errorString().isEmpty());
    doc->setSource(QUrl(QStringLiteral("https://example.com/remote.txt")));
    CHECK(doc->status() == QQuickTextDocument::Status::NonLocalFileError);

    // Another document for the editor.
    QTextDocument other;
    other.setPlainText("other text");
    doc->setTextDocument(&other);
    CHECK(doc->textDocument() == &other);
    CHECK(prop(edit, "text").toString().contains("other text"));
    doc->setTextDocument(nullptr);
    CHECK(doc->textDocument() != &other);
}

} // namespace

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    testPlainAndRich();
    testMethods();
    testKeysAndMouse();
    testTextDocument();
    if (g_failures == 0)
        std::printf("all TextEdit tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
