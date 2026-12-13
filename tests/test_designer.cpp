// MIT License - see LICENSE
//
// Tests for the form window of Nt Designer: loading and saving a form, inserting, moving, resizing, deleting and
// pasting widgets, changing properties, the undo stack, the keys and the mouse on the overlay and a drop from the
// widget box. The widgets are on the offscreen platform.
#include <QtCore/qtemporarydir.h>
#include <QtCore/QtCore>
#include <QtGui/QtGui>
#include <QtTest/QtTest>
#include <QtWidgets/QtWidgets>

#include "../src/gui/qpa/qwindowsysteminterface_p.h"
#include "formwindow_p.h"
#include "uibuilder_p.h"
#include "objectinspector_p.h"
#include "propertyeditor_p.h"
#include "propertysheet_p.h"
#include "actioneditor_p.h"
#include "pluginmanager_p.h"
#include <QtDesigner/extension.h>
#include <QtDesigner/qdesignerformeditorinterface.h>
#include "qrcfile_p.h"
#include "resourcebrowser_p.h"
#include "signalsloteditor_p.h"
#include "widgetbox_p.h"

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

static const char *kBlank = R"(<?xml version="1.0" encoding="UTF-8"?>
<ui version="4.0">
 <class>Form</class>
 <widget class="QWidget" name="Form">
  <property name="geometry">
   <rect>
    <x>0</x>
    <y>0</y>
    <width>400</width>
    <height>300</height>
   </rect>
  </property>
  <property name="windowTitle">
   <string>Form</string>
  </property>
 </widget>
 <resources/>
 <connections/>
</ui>
)";

static QByteArray readFile(const QString &name) {
    QFile f(QStringLiteral(NT_UI_DIR "/") + name);
    CHECK(f.open(QIODevice::ReadOnly));
    return f.readAll();
}

static void load(FormWindow &form, const QByteArray &bytes) {
    QBuffer buffer;
    buffer.setData(bytes);
    buffer.open(QIODevice::ReadOnly);
    QString error;
    CHECK(form.setContents(&buffer, &error));
    if (!error.isEmpty())
        std::printf("error: %s\n", qPrintable(error));
}

static QWidget *overlayOf(FormWindow &form) {
    // The overlay is the last child widget of the form window.
    const auto kids = form.findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly);
    return kids.last();
}

static void testLoadAndSave() {
    FormWindow form;
    load(form, readFile(QStringLiteral("dialog.ui")));
    CHECK(form.mainContainer() && form.mainContainer()->objectName() == QLatin1String("SettingsDialog"));
    CHECK(form.widgetNamed(QStringLiteral("nameEdit")));
    CHECK(form.formParent(form.widgetNamed(QStringLiteral("nameEdit"))) == form.mainContainer());
    CHECK(form.nodeOf(form.widgetNamed(QStringLiteral("nameEdit"))));
    CHECK(!form.isDirty());
    // An untouched form is written as it was read.
    CHECK(form.contents().toUtf8() == readFile(QStringLiteral("dialog.ui")));
    CHECK(form.mainContainer()->size() == QSize(420, 300));

    // The widgets of a form with a layout cannot take a drop, and are not moved by hand.
    CHECK(!form.acceptsChildren(form.mainContainer()));
    CHECK(form.isLaidOut(form.widgetNamed(QStringLiteral("nameEdit"))));

    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("saved.ui"));
    QString error;
    CHECK(form.saveAs(path, &error));
    QFile saved(path);
    CHECK(saved.open(QIODevice::ReadOnly) && saved.readAll() == readFile(QStringLiteral("dialog.ui")));
    CHECK(form.fileName() == path);

    QWidget *preview = form.createPreview();
    CHECK(preview && preview->findChild<QLineEdit *>(QStringLiteral("nameEdit")));
    delete preview;

    // A main window loads as well, and is written as it was read.
    FormWindow window;
    load(window, readFile(QStringLiteral("mainwindow.ui")));
    CHECK(window.mainContainer() && window.mainContainer()->inherits("QMainWindow"));
    CHECK(window.contents().toUtf8() == readFile(QStringLiteral("mainwindow.ui")));
    CHECK(window.widgetNamed(QStringLiteral("promoted")));

    FormWindow bad;
    QBuffer broken;
    broken.setData("<ui><oops></ui>");
    broken.open(QIODevice::ReadOnly);
    QString message;
    CHECK(!bad.setContents(&broken, &message) && !message.isEmpty());
}

static void testInsertMoveResizeDelete() {
    FormWindow form;
    load(form, kBlank);
    CHECK(form.acceptsChildren(form.mainContainer()));
    QWidget *button = form.insertWidget(QStringLiteral("QPushButton"), form.mainContainer(), QPoint(23, 38));
    CHECK(button && button->objectName() == QLatin1String("pushButton"));
    CHECK(button->parentWidget() == form.mainContainer());
    CHECK(button->pos() == QPoint(20, 40)); // on the grid
    CHECK(qobject_cast<QPushButton *>(button)->text() == QLatin1String("PushButton"));
    CHECK(form.selectedWidgets() == QList<QWidget *>{button});
    CHECK(form.isDirty());
    CHECK(form.contents().contains(QLatin1String("<widget class=\"QPushButton\" name=\"pushButton\">")));

    QWidget *second = form.insertWidget(QStringLiteral("QPushButton"), form.mainContainer(), QPoint(100, 100));
    CHECK(second && second->objectName() == QLatin1String("pushButton_2"));

    // Moving and resizing, with the keys.
    form.setSelection({button});
    const QPoint p0 = button->pos();
    form.moveSelection(QPoint(10, 0));
    CHECK(button->pos() == p0 + QPoint(10, 0));
    form.moveSelection(QPoint(10, 0)); // merges with the last
    CHECK(button->pos() == p0 + QPoint(20, 0));
    form.commandHistory()->undo();
    CHECK(button->pos() == p0);
    form.commandHistory()->redo();
    CHECK(button->pos() == p0 + QPoint(20, 0));
    const QSize s0 = button->size();
    form.resizeSelection(QSize(10, 20), false);
    CHECK(button->size() == s0 + QSize(10, 20));
    CHECK(form.contents().contains(QStringLiteral("<width>%1</width>").arg(s0.width() + 10)));
    form.commandHistory()->undo();
    CHECK(button->size() == s0);

    // Undo of an insertion removes the widget, redo makes it again.
    const int count = int(form.formWidgets().size());
    form.commandHistory()->undo(); // the move
    form.commandHistory()->undo(); // the second button
    CHECK(form.widgetNamed(QStringLiteral("pushButton_2")) == nullptr);
    CHECK(int(form.formWidgets().size()) == count - 1);
    form.commandHistory()->redo();
    CHECK(form.widgetNamed(QStringLiteral("pushButton_2")) != nullptr);

    // Deleting and getting it back.
    form.setSelection({form.widgetNamed(QStringLiteral("pushButton"))});
    form.deleteSelection();
    CHECK(form.widgetNamed(QStringLiteral("pushButton")) == nullptr);
    CHECK(!form.contents().contains(QLatin1String("name=\"pushButton\"")));
    form.commandHistory()->undo();
    CHECK(form.widgetNamed(QStringLiteral("pushButton")) != nullptr);
    CHECK(form.selectedWidgets().size() == 1);

    // Back to the saved state: not dirty.
    form.setDirty(false);
    CHECK(!form.isDirty());
    form.moveSelection(QPoint(10, 10), false);
    CHECK(form.isDirty());
    form.commandHistory()->undo();
    CHECK(!form.isDirty());
}

static void testProperties() {
    FormWindow form;
    load(form, kBlank);
    QWidget *edit = form.insertWidget(QStringLiteral("QLineEdit"), form.mainContainer(), QPoint(10, 10));
    CHECK(edit);
    CHECK(!form.isPropertyChanged(edit, QStringLiteral("text")));
    form.setPropertyValue({edit}, QStringLiteral("text"), QStringLiteral("hello"));
    CHECK(qobject_cast<QLineEdit *>(edit)->text() == QLatin1String("hello"));
    CHECK(form.isPropertyChanged(edit, QStringLiteral("text")));
    CHECK(form.contents().contains(QLatin1String("<string>hello</string>")));
    form.setPropertyValue({edit}, QStringLiteral("text"), QStringLiteral("hello world"));
    form.setPropertyValue({edit}, QStringLiteral("enabled"), false);
    CHECK(!edit->isEnabled());
    CHECK(form.contents().contains(QLatin1String("<bool>false</bool>")));
    // The same property twice merges into one step; undo goes to the text before.
    form.commandHistory()->undo();
    CHECK(edit->isEnabled());
    form.commandHistory()->undo();
    CHECK(qobject_cast<QLineEdit *>(edit)->text().isEmpty());
    form.commandHistory()->redo();
    form.setPropertyValue({edit}, QStringLiteral("echoMode"), int(QLineEdit::Password));
    CHECK(qobject_cast<QLineEdit *>(edit)->echoMode() == QLineEdit::Password);
    CHECK(form.contents().contains(QLatin1String("<enum>QLineEdit::EchoMode::Password</enum>")));
    form.resetProperty({edit}, QStringLiteral("echoMode"));
    CHECK(qobject_cast<QLineEdit *>(edit)->echoMode() == QLineEdit::Normal);
    CHECK(!form.isPropertyChanged(edit, QStringLiteral("echoMode")));
    // A value equal to the default is not written.
    form.setPropertyValue({edit}, QStringLiteral("readOnly"), false);
    CHECK(!form.isPropertyChanged(edit, QStringLiteral("readOnly")));

    // A rename follows into the tab order and the connections.
    form.setPropertyValue({edit}, QStringLiteral("objectName"), QStringLiteral("nameEdit"));
    CHECK(edit->objectName() == QLatin1String("nameEdit"));
    CHECK(form.widgetNamed(QStringLiteral("lineEdit")) == nullptr);
    form.commandHistory()->undo();
    CHECK(edit->objectName() == QLatin1String("lineEdit"));
    // A name that is in use is refused.
    QWidget *other = form.insertWidget(QStringLiteral("QLabel"), form.mainContainer(), QPoint(10, 100));
    form.setPropertyValue({other}, QStringLiteral("objectName"), QStringLiteral("lineEdit"));
    CHECK(other->objectName() == QLatin1String("label"));

    // The property list: designable, writable, base classes first.
    const auto list = propertiesOf(edit);
    CHECK(!list.isEmpty() && list.first().name == QLatin1String("objectName"));
    bool sawText = false;
    for (const auto &p : list)
        if (p.name == QLatin1String("text") && p.group == QLatin1String("QLineEdit") && p.editable)
            sawText = true;
    CHECK(sawText);
    CHECK(defaultValue(QStringLiteral("QLineEdit"), QStringLiteral("text")).toString().isEmpty());
}

static void testClipboardAndOrder() {
    FormWindow form;
    load(form, kBlank);
    QWidget *a = form.insertWidget(QStringLiteral("QPushButton"), form.mainContainer(), QPoint(10, 10));
    QWidget *b = form.insertWidget(QStringLiteral("QCheckBox"), form.mainContainer(), QPoint(100, 10));
    form.setSelection({a, b});
    form.copy();
    form.paste();
    CHECK(form.formWidgets().size() == 5);
    CHECK(form.widgetNamed(QStringLiteral("pushButton_2")) && form.widgetNamed(QStringLiteral("checkBox_2")));
    CHECK(form.widgetNamed(QStringLiteral("pushButton_2"))->pos() == a->pos() + QPoint(10, 10));
    CHECK(form.selectedWidgets().size() == 2);
    form.commandHistory()->undo(); // the whole paste
    CHECK(form.formWidgets().size() == 3);
    form.setSelection({a});
    form.cut();
    CHECK(form.widgetNamed(QStringLiteral("pushButton")) == nullptr);
    form.paste();
    CHECK(form.widgetNamed(QStringLiteral("pushButton")) != nullptr);

    // Raise and lower change the order of the file.
    QWidget *x = form.widgetNamed(QStringLiteral("checkBox"));
    form.setSelection({x});
    form.raiseSelection();
    CHECK(form.contents().indexOf(QLatin1String("name=\"checkBox\"")) >
          form.contents().indexOf(QLatin1String("name=\"pushButton\"")));
    form.commandHistory()->undo();
    CHECK(form.contents().indexOf(QLatin1String("name=\"checkBox\"")) <
          form.contents().indexOf(QLatin1String("name=\"pushButton\"")));
    form.lowerSelection();
    CHECK(form.contents().indexOf(QLatin1String("name=\"checkBox\"")) <
          form.contents().indexOf(QLatin1String("name=\"pushButton\"")));
}

static void testMouseAndKeys() {
    FormWindow form;
    load(form, kBlank);
    form.resize(form.sizeHint());
    form.show();
    QWidget *overlay = overlayOf(form);
    QWidget *button = form.insertWidget(QStringLiteral("QPushButton"), form.mainContainer(), QPoint(40, 40));
    form.clearSelection();
    const QPoint inside = button->geometry().center();
    QTest::mouseClick(overlay, Qt::LeftButton, Qt::NoModifier, inside);
    CHECK(form.selectedWidgets() == QList<QWidget *>{button});

    // Drag by 33, 17: the position goes to the grid.
    const QPoint p0 = button->pos();
    QTest::mousePress(overlay, Qt::LeftButton, Qt::NoModifier, inside);
    QTest::mouseMove(overlay, inside + QPoint(15, 8));
    QTest::mouseMove(overlay, inside + QPoint(33, 17));
    QTest::mouseRelease(overlay, Qt::LeftButton, Qt::NoModifier, inside + QPoint(33, 17));
    CHECK(button->pos() == QPoint(p0.x() + 30, p0.y() + 20));
    form.commandHistory()->undo();
    CHECK(button->pos() == p0);

    // Resize with the handle at the bottom right.
    const QSize s0 = button->size();
    const QPoint corner = form.formRect(button).bottomRight();
    QTest::mousePress(overlay, Qt::LeftButton, Qt::NoModifier, corner);
    QTest::mouseMove(overlay, corner + QPoint(12, 6));
    QTest::mouseMove(overlay, corner + QPoint(31, 19));
    QTest::mouseRelease(overlay, Qt::LeftButton, Qt::NoModifier, corner + QPoint(31, 19));
    CHECK(button->size().width() > s0.width() && button->size().height() > s0.height());
    CHECK(button->geometry().right() % 10 == 9 || (button->geometry().right() + 1) % 10 == 0);

    // The keys: an arrow moves by the grid, Ctrl by one pixel, Shift resizes, Delete deletes.
    form.setSelection({button});
    const QPoint q0 = button->pos();
    QTest::keyClick(overlay, Qt::Key_Right);
    CHECK(button->pos() == q0 + QPoint(10, 0));
    QTest::keyClick(overlay, Qt::Key_Down, Qt::ControlModifier);
    CHECK(button->pos() == q0 + QPoint(10, 1));
    const QSize s1 = button->size();
    QTest::keyClick(overlay, Qt::Key_Right, Qt::ShiftModifier);
    CHECK(button->size() == s1 + QSize(10, 0));
    QTest::keyClick(overlay, Qt::Key_Delete);
    CHECK(form.widgetNamed(QStringLiteral("pushButton")) == nullptr);

    // A rubber band picks up the widgets inside it.
    QWidget *c1 = form.insertWidget(QStringLiteral("QCheckBox"), form.mainContainer(), QPoint(200, 200));
    QWidget *c2 = form.insertWidget(QStringLiteral("QCheckBox"), form.mainContainer(), QPoint(200, 240));
    form.clearSelection();
    QTest::mousePress(overlay, Qt::LeftButton, Qt::NoModifier, QPoint(190, 190));
    QTest::mouseMove(overlay, QPoint(250, 230));
    QTest::mouseMove(overlay, QPoint(300, 280));
    QTest::mouseRelease(overlay, Qt::LeftButton, Qt::NoModifier, QPoint(300, 280));
    CHECK(form.selectedWidgets().contains(c1) && form.selectedWidgets().contains(c2));
}

static void testDrop() {
    FormWindow form;
    load(form, kBlank);
    form.resize(form.sizeHint());
    form.show();
    QWidget *overlay = overlayOf(form);
    QMimeData mime;
    mime.setData(QLatin1String(WidgetMimeType), "QGroupBox");
    QDragEnterEvent enter(QPoint(60, 60), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(overlay, &enter);
    CHECK(enter.isAccepted());
    QDropEvent drop(QPointF(63, 61), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(overlay, &drop);
    QWidget *box = form.widgetNamed(QStringLiteral("groupBox"));
    CHECK(box && box->pos() == QPoint(60, 60));
    CHECK(form.acceptsChildren(box));
    // A drop into the group box lands in it.
    QDropEvent inner(QPointF(box->geometry().center()), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    mime.setData(QLatin1String(WidgetMimeType), "QLabel");
    QCoreApplication::sendEvent(overlay, &inner);
    QWidget *label = form.widgetNamed(QStringLiteral("label"));
    CHECK(label && label->parentWidget() == box && form.formParent(label) == box);
}

static void testPanels() {
    FormWindow form;
    load(form, kBlank);
    form.resize(form.sizeHint());
    form.show();
    ObjectInspector inspector;
    inspector.setFormWindow(&form);
    PropertyEditor editor;
    editor.setFormWindow(&form);
    CHECK(inspector.objectCount() == 1);
    CHECK(editor.itemFor(QStringLiteral("objectName")) == nullptr); // nothing is selected

    QWidget *button = form.insertWidget(QStringLiteral("QPushButton"), form.mainContainer(), QPoint(20, 20));
    CHECK(inspector.objectCount() == 2);
    // The new widget is selected: the editor lists it, the changed ones in bold.
    QTreeWidgetItem *name = editor.itemFor(QStringLiteral("objectName"));
    CHECK(name && name->text(1) == QLatin1String("pushButton"));
    QTreeWidgetItem *text = editor.itemFor(QStringLiteral("text"));
    CHECK(text && text->text(1) == QLatin1String("PushButton") && text->font(0).bold());
    // Only the value column is edited: the name of a property has no editor.
    if (text) {
        QTreeWidget *tree = editor.tree();
        const QModelIndex nameIndex = tree->indexFromItem(text, 0);
        QStyleOptionViewItem option;
        QWidget *nameEditor = tree->itemDelegate()->createEditor(tree->viewport(), option, nameIndex);
        CHECK(nameEditor == nullptr);
        delete nameEditor;
        QWidget *valueEditor =
            tree->itemDelegate()->createEditor(tree->viewport(), option, tree->indexFromItem(text, 1));
        CHECK(valueEditor != nullptr);
        delete valueEditor;
    }
    CHECK(editor.itemFor(QStringLiteral("checkable")) && !editor.itemFor(QStringLiteral("checkable"))->font(0).bold());
    CHECK(editor.itemFor(QStringLiteral("geometry")) && editor.itemFor(QStringLiteral("geometry"))->childCount() == 4);
    CHECK(editor.itemFor(QStringLiteral("sizePolicy")) &&
          editor.itemFor(QStringLiteral("sizePolicy"))->childCount() == 4);
    CHECK(editor.itemFor(QStringLiteral("alignment")) == nullptr);

    // An edit of the cell goes through the undo stack.
    editor.tree()->setCurrentItem(text);
    text->setData(1, Qt::EditRole, QStringLiteral("Go"));
    CHECK(qobject_cast<QPushButton *>(button)->text() == QLatin1String("Go"));
    form.commandHistory()->undo();
    CHECK(qobject_cast<QPushButton *>(button)->text() == QLatin1String("PushButton"));
    CHECK(editor.itemFor(QStringLiteral("text"))->text(1) == QLatin1String("PushButton"));

    // A check box, a part of a size and a flag.
    QTreeWidgetItem *checkable = editor.itemFor(QStringLiteral("checkable"));
    checkable->setCheckState(1, Qt::Checked);
    CHECK(qobject_cast<QPushButton *>(button)->isCheckable());
    CHECK(editor.itemFor(QStringLiteral("checkable"))->font(0).bold());
    QTreeWidgetItem *geometry = editor.itemFor(QStringLiteral("geometry"));
    CHECK(geometry->child(2)->background(0).style() != Qt::NoBrush); // the parts carry the section colour
    geometry->child(2)->setData(1, Qt::EditRole, 200); // the width
    CHECK(button->width() == 200);
    CHECK(form.contents().contains(QLatin1String("<width>200</width>")));
    form.commandHistory()->undo();
    CHECK(button->width() != 200);

    // A value picked from a list is edited in a drop down, made by the delegate for the value cell.
    QTreeWidgetItem *focus = editor.itemFor(QStringLiteral("focusPolicy"));
    CHECK(focus);
    if (focus) {
        const QModelIndex cell = editor.tree()->indexFromItem(focus, 1);
        QAbstractItemDelegate *delegate = editor.tree()->itemDelegate();
        QStyleOptionViewItem option;
        QWidget *box = delegate->createEditor(editor.tree()->viewport(), option, cell);
        auto *combo = qobject_cast<QComboBox *>(box);
        CHECK(combo && combo->count() > 2);
        if (combo) {
            delegate->setEditorData(combo, cell);
            const int wanted = combo->findText(QStringLiteral("StrongFocus"));
            combo->setCurrentIndex(wanted);
            delegate->setModelData(combo, editor.tree()->model(), cell);
            CHECK(button->focusPolicy() == Qt::StrongFocus);
        }
        delete box;

        // Clicking the value opens the list by itself.
        editor.show();
        QTreeWidgetItem *again = editor.itemFor(QStringLiteral("focusPolicy"));
        editor.tree()->scrollToItem(again);
        editor.tree()->editItem(again, 1);
        QTest::qWait(250);
        auto *open = editor.tree()->viewport()->findChild<QComboBox *>();
        CHECK(open);
        if (open)
            CHECK(open->isPopupVisible());
    }

    // Drag moves update the geometry row.
    form.moveSelection(QPoint(10, 10), false);
    CHECK(editor.itemFor(QStringLiteral("geometry"))->text(1).startsWith(QStringLiteral("[(30, 30)")));

    // Selecting in the inspector selects in the form.
    QTreeWidget *tree = inspector.findChild<QTreeWidget *>();
    CHECK(tree);
    tree->setCurrentItem(tree->topLevelItem(0));
    CHECK(form.selectedWidgets() == QList<QWidget *>{form.mainContainer()});
    CHECK(editor.itemFor(QStringLiteral("objectName"))->text(1) == QLatin1String("Form"));

    // A rename shows in the inspector.
    form.setPropertyValue({button}, QStringLiteral("objectName"), QStringLiteral("okButton"));
    bool found = false;
    QTreeWidgetItemIterator it(tree);
    while (*it) {
        found = found || (*it)->text(0) == QLatin1String("okButton");
        ++it;
    }
    CHECK(found);

    WidgetBox box;
    const QStringList classes = box.classNames();
    CHECK(classes.contains(QStringLiteral("QPushButton")) && classes.contains(QStringLiteral("QGroupBox")));
    // The box offers only what the form builder can make.
    for (const QString &c : classes) {
        if (c.startsWith(QLatin1Char('@')) || QtUiPrivate::UiBuilder::layoutClasses().contains(c))
            continue;
        CHECK(QtUiPrivate::UiBuilder::widgetClasses().contains(c));
    }
}

static QWidget *addAt(FormWindow &form, const char *cls, int x, int y) {
    return form.insertWidget(QString::fromLatin1(cls), form.mainContainer(), QPoint(x, y));
}

static void testLayouts() {
    // Several widgets: a layout widget with a horizontal layout, ordered by position.
    {
        FormWindow form;
        load(form, kBlank);
        form.resize(form.sizeHint());
        form.show();
        QWidget *c = addAt(form, "QPushButton", 200, 20);
        QWidget *a = addAt(form, "QPushButton", 20, 20);
        QWidget *b = addAt(form, "QPushButton", 110, 20);
        form.setSelection({a, b, c});
        CHECK(form.canLayOut());
        form.layOut(LayoutKind::Horizontal);
        QWidget *wrapper = form.widgetNamed(QStringLiteral("layoutWidget"));
        CHECK(wrapper && wrapper->layout() && qobject_cast<QHBoxLayout *>(wrapper->layout()));
        a = form.widgetNamed(QStringLiteral("pushButton_2"));
        CHECK(a && a->parentWidget() == wrapper && form.isLaidOut(a));
        auto *box = qobject_cast<QBoxLayout *>(wrapper->layout());
        CHECK(box && box->count() == 3 && box->itemAt(0)->widget() == a);
        CHECK(box->itemAt(2)->widget() == form.widgetNamed(QStringLiteral("pushButton")));
        const QString xml = form.contents();
        CHECK(xml.contains(QLatin1String("<layout class=\"QHBoxLayout\" name=\"horizontalLayout\">")));
        CHECK(xml.contains(QLatin1String("<widget class=\"QWidget\" name=\"layoutWidget\">")));
        CHECK(form.selectedWidgets() == QList<QWidget *>{wrapper});
        // The widgets in a layout have no geometry of their own, and are not moved by hand.
        const QPoint where = a->pos();
        form.setSelection({a});
        form.moveSelection(QPoint(10, 10));
        CHECK(a->pos() == where);
        // Break it: the widgets are back, where they were laid out.
        form.setSelection({wrapper});
        CHECK(form.canBreakLayout());
        form.breakLayout();
        CHECK(form.widgetNamed(QStringLiteral("layoutWidget")) == nullptr);
        a = form.widgetNamed(QStringLiteral("pushButton_2"));
        CHECK(a && a->parentWidget() == form.mainContainer() && !form.isLaidOut(a));
        CHECK(form.contents().contains(QStringLiteral("<x>") + QString::number(a->x()) + QStringLiteral("</x>")));
        // Everything undoes.
        form.commandHistory()->undo();
        CHECK(form.widgetNamed(QStringLiteral("layoutWidget")) != nullptr);
        form.commandHistory()->undo();
        CHECK(form.widgetNamed(QStringLiteral("layoutWidget")) == nullptr);
        CHECK(form.widgetNamed(QStringLiteral("pushButton_2"))->pos() == QPoint(20, 20));
        CHECK(!form.contents().contains(QLatin1String("QHBoxLayout")));
        form.commandHistory()->redo();
        CHECK(form.widgetNamed(QStringLiteral("layoutWidget")) != nullptr);
    }
    // The container itself: its widgets are laid out in it.
    {
        FormWindow form;
        load(form, kBlank);
        form.resize(form.sizeHint());
        form.show();
        addAt(form, "QLabel", 20, 20);
        addAt(form, "QLineEdit", 140, 20);
        addAt(form, "QLabel", 20, 140);
        addAt(form, "QLineEdit", 140, 140);
        form.setSelection({form.mainContainer()});
        CHECK(form.canLayOut());
        form.layOut(LayoutKind::Grid);
        auto *grid = qobject_cast<QGridLayout *>(form.mainContainer()->layout());
        CHECK(grid && grid->rowCount() == 2 && grid->columnCount() == 2);
        CHECK(grid->itemAtPosition(1, 1) &&
              grid->itemAtPosition(1, 1)->widget() == form.widgetNamed(QStringLiteral("lineEdit_2")));
        CHECK(form.contents().contains(QLatin1String("<layout class=\"QGridLayout\" name=\"gridLayout\">")));
        CHECK(form.contents().contains(QLatin1String("<item row=\"1\" column=\"1\">")));
        // The inspector lists the layout, and the property editor the layout's own properties.
        ObjectInspector inspector;
        inspector.setFormWindow(&form);
        PropertyEditor editor;
        editor.setFormWindow(&form);
        form.setSelection({form.mainContainer()});
        CHECK(inspector.objectCount() == 1 + 1 + 4);
        CHECK(editor.itemFor(QStringLiteral("layout:leftMargin")) ==
              nullptr); // that is the key of the row, not a property
        bool layoutGroup = false;
        for (int i = 0; i < editor.tree()->topLevelItemCount(); ++i)
            layoutGroup = layoutGroup || editor.tree()->topLevelItem(i)->text(0) == QLatin1String("Layout");
        CHECK(layoutGroup);
        // A margin changes the layout, and is written.
        form.setLayoutProperty(form.mainContainer(), QStringLiteral("leftMargin"), 17);
        CHECK(form.mainContainer()->layout()->contentsMargins().left() == 17);
        CHECK(form.isLayoutPropertyChanged(form.mainContainer(), QStringLiteral("leftMargin")));
        CHECK(form.contents().contains(QLatin1String("<property name=\"leftMargin\">")));
        form.resetLayoutProperty(form.mainContainer(), QStringLiteral("leftMargin"));
        CHECK(!form.isLayoutPropertyChanged(form.mainContainer(), QStringLiteral("leftMargin")));
        form.setLayoutProperty(form.mainContainer(), QStringLiteral("rowstretch"), QStringLiteral("1,2"));
        CHECK(form.contents().contains(QLatin1String("rowstretch=\"1,2\"")));
        form.commandHistory()->undo();
        // Delete a widget of the layout, and get it back.
        form.setSelection({form.widgetNamed(QStringLiteral("label_2"))});
        form.deleteSelection();
        CHECK(form.widgetNamed(QStringLiteral("label_2")) == nullptr &&
              qobject_cast<QGridLayout *>(form.mainContainer()->layout()));
        form.commandHistory()->undo();
        CHECK(form.widgetNamed(QStringLiteral("label_2")) != nullptr);
        // Simplify: a grid with an empty column and row loses them.
        form.setSelection({form.widgetNamed(QStringLiteral("label_2"))});
        form.deleteSelection();
        form.setSelection({form.widgetNamed(QStringLiteral("lineEdit_2"))});
        form.deleteSelection();
        form.setSelection({form.mainContainer()});
        CHECK(form.canSimplifyGrid());
        form.simplifyGrid();
        auto *simple = qobject_cast<QGridLayout *>(form.mainContainer()->layout());
        CHECK(simple && simple->rowCount() == 1 && simple->columnCount() == 2);
    }
    // A form layout and splitters.
    {
        FormWindow form;
        load(form, kBlank);
        form.resize(form.sizeHint());
        form.show();
        addAt(form, "QLabel", 20, 20);
        addAt(form, "QLineEdit", 140, 20);
        addAt(form, "QLabel", 20, 140);
        addAt(form, "QLineEdit", 140, 140);
        form.setSelection({form.mainContainer()});
        form.layOut(LayoutKind::Form);
        auto *fl = qobject_cast<QFormLayout *>(form.mainContainer()->layout());
        CHECK(fl && fl->rowCount() == 2);
        form.commandHistory()->undo();
        form.setSelection(
            {form.widgetNamed(QStringLiteral("lineEdit")), form.widgetNamed(QStringLiteral("lineEdit_2"))});
        CHECK(form.canLayOut());
        form.layOut(LayoutKind::SplitterVertical);
        auto *splitter = qobject_cast<QSplitter *>(form.widgetNamed(QStringLiteral("splitter")));
        CHECK(splitter && splitter->orientation() == Qt::Vertical && splitter->count() == 2);
        CHECK(form.contents().contains(QLatin1String("<widget class=\"QSplitter\" name=\"splitter\">")));
        form.breakLayout();
        CHECK(form.widgetNamed(QStringLiteral("splitter")) == nullptr);
        CHECK(form.widgetNamed(QStringLiteral("lineEdit"))->parentWidget() == form.mainContainer());
    }
    // Dropping into a layout, and moving into and out of one.
    {
        FormWindow form;
        load(form, kBlank);
        form.resize(form.sizeHint());
        form.show();
        addAt(form, "QPushButton", 20, 20);
        addAt(form, "QPushButton", 20, 70);
        form.setSelection({form.mainContainer()});
        form.layOut(LayoutKind::Vertical);
        form.mainContainer()->layout()->activate();
        QWidget *main = form.mainContainer();
        const QRect first = form.widgetNamed(QStringLiteral("pushButton"))->geometry();
        // Above the first button: index 0; below the last: index 2.
        DropSlot top = form.dropSlotAt(main, QPoint(first.center().x(), first.top() + 1));
        CHECK(top.kind == DropSlot::Box && top.index == 0 && top.indicator.isValid());
        DropSlot bottom = form.dropSlotAt(main, QPoint(first.center().x(), main->height() - 2));
        CHECK(bottom.kind == DropSlot::Box && bottom.index == 2);
        QWidget *label = form.insertIntoLayout(QStringLiteral("QLabel"), top);
        CHECK(label && label &&
              qobject_cast<QBoxLayout *>(form.mainContainer()->layout())->itemAt(0)->widget() == label);
        CHECK(form.isLaidOut(label) && form.contents().contains(QLatin1String("TextLabel")));
        form.insertIntoLayout(QStringLiteral("@VerticalSpacer"), bottom);
        CHECK(form.contents().contains(QLatin1String("<spacer name=\"verticalSpacer\">")));
        CHECK(qobject_cast<QBoxLayout *>(form.mainContainer()->layout())->count() == 4);
        form.insertIntoLayout(QStringLiteral("QHBoxLayout"), form.dropSlotAt(form.mainContainer(), QPoint(10, 10)));
        CHECK(form.contents().contains(QLatin1String("name=\"horizontalLayout\"")));
        // The drop on a widget of a layout, by the mouse.
        QWidget *overlay = overlayOf(form);
        QMimeData mime;
        mime.setData(QLatin1String(WidgetMimeType), "QCheckBox");
        form.mainContainer()->layout()->activate();
        QDragMoveEvent move(QPoint(40, form.mainContainer()->height() - 4), Qt::CopyAction, &mime, Qt::LeftButton,
                            Qt::NoModifier);
        QCoreApplication::sendEvent(overlay, &move);
        CHECK(move.isAccepted());
        QDropEvent drop(QPointF(40, form.mainContainer()->height() - 4), Qt::CopyAction, &mime, Qt::LeftButton,
                        Qt::NoModifier);
        QCoreApplication::sendEvent(overlay, &drop);
        QWidget *box = form.widgetNamed(QStringLiteral("checkBox"));
        CHECK(box && form.isLaidOut(box));
        // Move a laid out widget into an absolute container and back into the layout.
        form.setSelection({form.mainContainer()});
        form.breakLayout();
        CHECK(!form.mainContainer()->layout());
    }
    // A layout dropped on a container with no layout makes a layout widget.
    {
        FormWindow form;
        load(form, kBlank);
        QWidget *w = form.insertWidget(QStringLiteral("QVBoxLayout"), form.mainContainer(), QPoint(30, 30));
        CHECK(w && w->objectName() == QLatin1String("layoutWidget") && qobject_cast<QVBoxLayout *>(w->layout()));
        CHECK(form.contents().contains(QLatin1String("<layout class=\"QVBoxLayout\" name=\"verticalLayout\">")));
        // A spacer is only for layouts.
        CHECK(form.insertWidget(QStringLiteral("@HorizontalSpacer"), form.mainContainer(), QPoint(30, 30)) == nullptr);
        // Dropping into that layout adds to it.
        form.show();
        w->layout()->activate();
        const DropSlot slot = form.dropSlotAt(w, QPoint(10, 10));
        CHECK(slot.kind == DropSlot::Box && slot.index == 0);
        QWidget *button = form.insertIntoLayout(QStringLiteral("QPushButton"), slot);
        w = form.widgetNamed(QStringLiteral("layoutWidget"));
        CHECK(button && w && button->parentWidget() == w);
        // Moving widgets between containers.
        QWidget *loose = addAt(form, "QCheckBox", 200, 200);
        w->layout()->activate();
        form.moveWidgets({loose}, w, {}, form.dropSlotAt(w, QPoint(10, 40)));
        w = form.widgetNamed(QStringLiteral("layoutWidget"));
        loose = form.widgetNamed(QStringLiteral("checkBox"));
        CHECK(loose && loose->parentWidget() == w && form.isLaidOut(loose));
        form.moveWidgets({loose}, form.mainContainer(), {QRect(150, 150, 80, 24)}, DropSlot());
        loose = form.widgetNamed(QStringLiteral("checkBox"));
        CHECK(loose && loose->parentWidget() == form.mainContainer() && loose->geometry() == QRect(150, 150, 80, 24));
        form.commandHistory()->undo();
        CHECK(form.widgetNamed(QStringLiteral("checkBox"))->parentWidget() ==
              form.widgetNamed(QStringLiteral("layoutWidget")));
    }
    // Adjust size.
    {
        FormWindow form;
        load(form, kBlank);
        QWidget *b = addAt(form, "QPushButton", 20, 20);
        form.setPropertyValue({b}, QStringLiteral("text"), QStringLiteral("A rather long caption indeed"));
        b = form.widgetNamed(QStringLiteral("pushButton"));
        form.setSelection({b});
        form.adjustSelectionSize();
        b = form.widgetNamed(QStringLiteral("pushButton"));
        CHECK(b->width() >= b->sizeHint().width());
    }
}

static void testRichProperties() {
    FormWindow form;
    load(form, kBlank);
    form.resize(form.sizeHint());
    form.show();
    QWidget *b = addAt(form, "QPushButton", 20, 20);
    const QString xmlBefore = form.contents();
    QFont f(QStringLiteral("Sans Serif"), 14);
    f.setBold(true);
    f.setItalic(true);
    form.setPropertyValue({b}, QStringLiteral("font"), QVariant::fromValue(f));
    b = form.widgetNamed(QStringLiteral("pushButton"));
    CHECK(b->font().pointSize() == 14 && b->font().bold());
    QString xml = form.contents();
    CHECK(xml.contains(QLatin1String("<family>Sans Serif</family>")) &&
          xml.contains(QLatin1String("<pointsize>14</pointsize>")));
    CHECK(xml.contains(QLatin1String("<bold>true</bold>")) && xml.contains(QLatin1String("<italic>true</italic>")));
    form.setPropertyValue({b}, QStringLiteral("cursor"), QVariant::fromValue(QCursor(Qt::PointingHandCursor)));
    CHECK(form.contents().contains(QLatin1String("<cursorShape>Qt::PointingHandCursor</cursorShape>")));
    CHECK(b->cursor().shape() == Qt::PointingHandCursor);
    form.setPropertyValue({b}, QStringLiteral("shortcut"), QVariant::fromValue(QKeySequence(QStringLiteral("Ctrl+S"))));
    CHECK(form.contents().contains(QLatin1String("<string>Ctrl+S</string>")));
    CHECK(b->property("shortcut").value<QKeySequence>() == QKeySequence(QStringLiteral("Ctrl+S")));
    // An icon is written as a path.
    const QString png = QDir::tempPath() + QStringLiteral("/nt_designer_icon.png");
    QImage img(16, 16, QImage::Format_ARGB32);
    img.fill(Qt::red);
    CHECK(img.save(png));
    form.setPropertyValue({b}, QStringLiteral("icon"), png);
    CHECK(form.contents().contains(QLatin1String("<normaloff>") + png + QLatin1String("</normaloff>")));
    CHECK(!form.widgetNamed(QStringLiteral("pushButton"))->property("icon").value<QIcon>().isNull());
    // It reads back from the saved text, and everything undoes.
    FormWindow second;
    second.setContents(form.contents());
    QWidget *b2 = second.widgetNamed(QStringLiteral("pushButton"));
    CHECK(b2 && b2->font().pointSize() == 14 && b2->cursor().shape() == Qt::PointingHandCursor);
    CHECK(b2 && b2->property("shortcut").value<QKeySequence>() == QKeySequence(QStringLiteral("Ctrl+S")));
    for (int i = 0; i < 4; ++i)
        form.commandHistory()->undo();
    CHECK(form.contents() == xmlBefore);
    QFile::remove(png);
    // A palette is written whole and read back.
    {
        QPalette pal = form.widgetNamed(QStringLiteral("pushButton"))->palette();
        pal.setColor(QPalette::Active, QPalette::Button, QColor(10, 20, 30));
        form.setPropertyValue({form.widgetNamed(QStringLiteral("pushButton"))}, QStringLiteral("palette"),
                              QVariant::fromValue(pal));
        CHECK(form.contents().contains(QLatin1String("<colorrole role=\"Button\">")));
        CHECK(form.widgetNamed(QStringLiteral("pushButton"))->palette().color(QPalette::Active, QPalette::Button) ==
              QColor(10, 20, 30));
        FormWindow third;
        third.setContents(form.contents());
        QWidget *b3 = third.widgetNamed(QStringLiteral("pushButton"));
        CHECK(b3 && b3->palette().color(QPalette::Active, QPalette::Button) == QColor(10, 20, 30));
        form.commandHistory()->undo();
    }
    // Dynamic properties.
    {
        QWidget *d = form.widgetNamed(QStringLiteral("pushButton"));
        CHECK(!form.addDynamicProperty(d, QStringLiteral("text"), 1)); // a real property
        CHECK(form.addDynamicProperty(d, QStringLiteral("uid"), 42));
        CHECK(form.dynamicPropertyNames(d) == QStringList{QStringLiteral("uid")});
        CHECK(d->property("uid").toInt() == 42);
        CHECK(form.contents().contains(QLatin1String("<property name=\"uid\" stdset=\"0\">")));
        form.setPropertyValue({d}, QStringLiteral("uid"), 7);
        CHECK(d->property("uid").toInt() == 7);
        PropertyEditor dyn;
        dyn.setFormWindow(&form);
        form.setSelection({form.widgetNamed(QStringLiteral("pushButton"))});
        CHECK(dyn.itemFor(QStringLiteral("uid")) != nullptr);
        FormWindow fourth;
        fourth.setContents(form.contents());
        CHECK(fourth.widgetNamed(QStringLiteral("pushButton"))->property("uid").toInt() == 7);
        form.removeDynamicProperty(d, QStringLiteral("uid"));
        CHECK(form.dynamicPropertyNames(d).isEmpty() && !d->property("uid").isValid());
        form.commandHistory()->undo();
        CHECK(d->property("uid").toInt() == 7);
        form.commandHistory()->undo();
        form.commandHistory()->undo();
        CHECK(form.dynamicPropertyNames(d).isEmpty() && !d->property("uid").isValid());
    }
    // The editor: dialog rows for these types.
    PropertyEditor editor;
    editor.setFormWindow(&form);
    form.setSelection({form.widgetNamed(QStringLiteral("pushButton"))});
    QTreeWidgetItem *item = editor.itemFor(QStringLiteral("font"));
    CHECK(item && item->text(1).startsWith(QLatin1Char('[')));
    item = editor.itemFor(QStringLiteral("cursor"));
    CHECK(item && item->text(1) == QLatin1String("Arrow"));
    CHECK(editor.itemFor(QStringLiteral("styleSheet")) &&
          editor.itemFor(QStringLiteral("styleSheet"))->flags() & Qt::ItemIsEnabled);
    CHECK(editor.itemFor(QStringLiteral("icon")) != nullptr && editor.itemFor(QStringLiteral("shortcut")) != nullptr);
    // In-place editing of the text of a button.
    form.setSelection({form.widgetNamed(QStringLiteral("pushButton"))});
    CHECK(form.editText(form.widgetNamed(QStringLiteral("pushButton"))));
    QLineEdit *inplace = form.textEditor();
    CHECK(inplace && inplace->text() == QLatin1String("PushButton"));
    inplace->setText(QStringLiteral("Send"));
    inplace->editingFinished();
    CHECK(form.widgetNamed(QStringLiteral("pushButton"))->property("text").toString() == QLatin1String("Send"));
    CHECK(form.contents().contains(QLatin1String("<string>Send</string>")));
    // The translation settings of the text.
    QWidget *sb = form.widgetNamed(QStringLiteral("pushButton"));
    CHECK(form.isTranslatable(sb, QStringLiteral("text")));
    form.setTranslation(sb, QStringLiteral("text"), false, QStringLiteral("Imperative"));
    CHECK(!form.isTranslatable(sb, QStringLiteral("text")) &&
          form.translationComment(sb, QStringLiteral("text")) == QLatin1String("Imperative"));
    CHECK(form.contents().contains(QLatin1String("<string notr=\"true\" comment=\"Imperative\">Send</string>")));
    form.commandHistory()->undo();
    CHECK(form.isTranslatable(sb, QStringLiteral("text")) &&
          form.translationComment(sb, QStringLiteral("text")).isEmpty());
    // The comment for the translator and the translation id are attributes of the string too.
    sb = form.widgetNamed(QStringLiteral("pushButton"));
    form.setTranslationAttribute(sb, QStringLiteral("text"), QStringLiteral("extracomment"), QStringLiteral("Verb"));
    form.setTranslationAttribute(sb, QStringLiteral("text"), QStringLiteral("id"), QStringLiteral("send_id"));
    CHECK(form.translationAttribute(sb, QStringLiteral("text"), QStringLiteral("id")) == QLatin1String("send_id"));
    CHECK(form.contents().contains(QLatin1String("extracomment=\"Verb\"")) &&
          form.contents().contains(QLatin1String("id=\"send_id\"")));
    form.setTranslationAttribute(sb, QStringLiteral("text"), QStringLiteral("id"), QString());
    CHECK(!form.contents().contains(QLatin1String("id=\"send_id\"")));
    form.commandHistory()->undo();
    form.commandHistory()->undo();
    form.commandHistory()->undo();
    CHECK(!form.contents().contains(QLatin1String("extracomment")));
    // Escape gives it up.
    CHECK(form.editText(form.widgetNamed(QStringLiteral("pushButton"))));
    form.textEditor()->setText(QStringLiteral("Nope"));
    QTest::keyClick(form.textEditor(), Qt::Key_Escape);
    CHECK(form.widgetNamed(QStringLiteral("pushButton"))->property("text").toString() == QLatin1String("Send"));
    // Widgets without text refuse.
    CHECK(!form.editText(form.mainContainer()));
    // A list of strings and a color.
    FormWindow lists;
    load(lists, kBlank);
    QWidget *combo = lists.insertWidget(QStringLiteral("QLabel"), lists.mainContainer(), QPoint(10, 10));
    lists.setPropertyValue({combo}, QStringLiteral("styleSheet"), QStringLiteral("color: red"));
    CHECK(lists.contents().contains(QLatin1String("color: red")));
}

static void testPages() {
    for (const char *cls : {"QTabWidget", "QStackedWidget", "QToolBox"}) {
        FormWindow form;
        load(form, kBlank);
        form.resize(form.sizeHint());
        form.show();
        QWidget *owner = addAt(form, cls, 20, 20);
        const QString ownerName = owner->objectName();
        auto count = [&] {
            QWidget *o = form.widgetNamed(ownerName);
            if (auto *t = qobject_cast<QTabWidget *>(o))
                return t->count();
            if (auto *s = qobject_cast<QStackedWidget *>(o))
                return s->count();
            return qobject_cast<QToolBox *>(o)->count();
        };
        const int initial = count();
        QWidget *first = form.insertPage(owner);
        CHECK(first && count() == initial + 1);
        QWidget *second = form.insertPage(form.widgetNamed(ownerName), 0);
        CHECK(second && count() == initial + 2 && form.pageIndex(second) == 0);
        const QString secondName = second ? second->objectName() : QString();
        CHECK(form.pagesOwner(second) == form.widgetNamed(ownerName));
        CHECK(form.contents().contains(QLatin1String(QByteArray(cls) == "QStackedWidget" ? "name=\"page" : "name=\"")));
        if (QByteArray(cls) == "QTabWidget")
            CHECK(form.contents().contains(QLatin1String("<attribute name=\"title\">")));
        if (QByteArray(cls) == "QToolBox")
            CHECK(form.contents().contains(QLatin1String("<attribute name=\"label\">")));
        // A widget dropped on a page goes in the page.
        QWidget *page = form.widgetNamed(secondName);
        QWidget *inside = form.insertWidget(QStringLiteral("QPushButton"), page, QPoint(8, 8));
        CHECK(inside && form.formParent(inside) == form.widgetNamed(secondName));
        // Move the page, then delete it.
        form.movePage(form.widgetNamed(ownerName), 0, 1);
        CHECK(form.pageIndex(form.widgetNamed(secondName)) == 1);
        form.removePage(form.widgetNamed(ownerName), 1);
        CHECK(count() == initial + 1 && form.widgetNamed(QStringLiteral("pushButton")) == nullptr);
        form.commandHistory()->undo();
        CHECK(count() == initial + 2 && form.widgetNamed(QStringLiteral("pushButton")) != nullptr);
        // Everything undoes.
        for (int i = 0; i < 4; ++i)
            form.commandHistory()->undo();
        CHECK(count() == initial);
    }
}

static void testItems() {
    FormWindow form;
    load(form, kBlank);
    form.resize(form.sizeHint());
    form.show();
    QWidget *combo = addAt(form, "QComboBox", 20, 20);
    CHECK(form.hasItems(combo) && form.items(combo).isEmpty());
    form.setItems(combo, {QStringLiteral("One"), QStringLiteral("Two"), QStringLiteral("Three")});
    combo = form.widgetNamed(QStringLiteral("comboBox"));
    CHECK(qobject_cast<QComboBox *>(combo)->count() == 3 &&
          qobject_cast<QComboBox *>(combo)->itemText(1) == QLatin1String("Two"));
    CHECK(form.contents().contains(QLatin1String("<string>Three</string>")));
    form.setItems(combo, {QStringLiteral("One"), QStringLiteral("Zwei")});
    CHECK(qobject_cast<QComboBox *>(form.widgetNamed(QStringLiteral("comboBox")))->count() == 2);
    form.commandHistory()->undo();
    CHECK(form.items(form.widgetNamed(QStringLiteral("comboBox"))).size() == 3);
    QWidget *list = addAt(form, "QListWidget", 20, 100);
    form.setItems(list, {QStringLiteral("a"), QStringLiteral("b")});
    CHECK(qobject_cast<QListWidget *>(form.widgetNamed(QStringLiteral("listWidget")))->count() == 2);
    CHECK(!form.hasItems(form.mainContainer()));
    // Column and row headers.
    QWidget *tree = addAt(form, "QTreeWidget", 20, 200);
    CHECK(form.hasHeaders(tree, false) && !form.hasHeaders(tree, true));
    form.setHeaders(tree, false, {QStringLiteral("Name"), QStringLiteral("Size")});
    tree = form.widgetNamed(QStringLiteral("treeWidget"));
    CHECK(qobject_cast<QTreeWidget *>(tree)->columnCount() == 2 &&
          qobject_cast<QTreeWidget *>(tree)->headerItem()->text(1) == QLatin1String("Size"));
    QWidget *table = addAt(form, "QTableWidget", 200, 200);
    CHECK(form.hasHeaders(table, true) && form.hasHeaders(table, false));
    form.setHeaders(table, false, {QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")});
    form.setHeaders(form.widgetNamed(QStringLiteral("tableWidget")), true, {QStringLiteral("1"), QStringLiteral("2")});
    table = form.widgetNamed(QStringLiteral("tableWidget"));
    CHECK(qobject_cast<QTableWidget *>(table)->columnCount() == 3 &&
          qobject_cast<QTableWidget *>(table)->rowCount() == 2);
    CHECK(qobject_cast<QTableWidget *>(table)->horizontalHeaderItem(2)->text() == QLatin1String("C"));
    CHECK(form.headers(table, true) == QStringList({QStringLiteral("1"), QStringLiteral("2")}));
    form.commandHistory()->undo();
    CHECK(form.headers(form.widgetNamed(QStringLiteral("tableWidget")), true).isEmpty());
    // Morph a button into a check box: the text stays, and what only buttons of the kind have goes.
    QWidget *push = addAt(form, "QPushButton", 200, 20);
    form.setPropertyValue({push}, QStringLiteral("text"), QStringLiteral("Go"));
    push = form.widgetNamed(QStringLiteral("pushButton"));
    CHECK(form.morphTargets(push).contains(QStringLiteral("QCheckBox")) &&
          !form.morphTargets(push).contains(QStringLiteral("QPushButton")));
    CHECK(form.morphTargets(form.mainContainer()).isEmpty());
    form.morph(push, QStringLiteral("QCheckBox"));
    QWidget *check = form.widgetNamed(QStringLiteral("pushButton"));
    CHECK(qobject_cast<QCheckBox *>(check) && check->property("text").toString() == QLatin1String("Go"));
    CHECK(form.contents().contains(QLatin1String("<widget class=\"QCheckBox\" name=\"pushButton\">")));
    form.commandHistory()->undo();
    CHECK(qobject_cast<QPushButton *>(form.widgetNamed(QStringLiteral("pushButton"))));
    // Promote a button to the class of a program, and demote it again.
    QWidget *pb = form.widgetNamed(QStringLiteral("pushButton"));
    CHECK(form.promotedBase(pb).isEmpty());
    CHECK(!form.promote(pb, QStringLiteral("QCheckBox"), QStringLiteral("x.h"))); // a known class
    CHECK(!form.promote(pb, QStringLiteral("My Button"), QStringLiteral("x.h")));
    CHECK(form.promote(pb, QStringLiteral("FancyButton"), QStringLiteral("fancybutton.h")));
    pb = form.widgetNamed(QStringLiteral("pushButton"));
    CHECK(form.promotedBase(pb) == QLatin1String("QPushButton") && qobject_cast<QPushButton *>(pb));
    CHECK(form.contents().contains(QLatin1String("<extends>QPushButton</extends>")) &&
          form.contents().contains(QLatin1String("<header>fancybutton.h</header>")));
    CHECK(form.contents().contains(QLatin1String("<widget class=\"FancyButton\" name=\"pushButton\">")));
    form.demote(pb);
    CHECK(form.promotedBase(form.widgetNamed(QStringLiteral("pushButton"))).isEmpty() &&
          !form.contents().contains(QLatin1String("customwidget")));
    form.commandHistory()->undo();
    CHECK(form.contents().contains(QLatin1String("<customwidget>")));
    form.commandHistory()->undo();
    CHECK(!form.contents().contains(QLatin1String("FancyButton")));
    FormWindow again;
    again.setContents(form.contents());
    CHECK(qobject_cast<QComboBox *>(again.widgetNamed(QStringLiteral("comboBox")))->itemText(2) ==
          QLatin1String("Three"));
}

static void testMainWindow() {
    FormWindow form;
    CHECK(form.setContents(QString::fromUtf8(R"(<?xml version="1.0" encoding="UTF-8"?>
<ui version="4.0"><class>MainWindow</class>
 <widget class="QMainWindow" name="MainWindow">
  <property name="geometry"><rect><x>0</x><y>0</y><width>500</width><height>400</height></rect></property>
  <widget class="QWidget" name="centralwidget"/>
 </widget><resources/><connections/></ui>)")));
    form.resize(form.sizeHint());
    form.show();
    QWidget *mw = form.mainContainer();
    CHECK(form.isMainWindow(mw) && !form.hasMenuBar(mw) && !form.hasStatusBar(mw));
    form.setMenuBar(mw, true);
    mw = form.mainContainer();
    CHECK(form.hasMenuBar(mw) && qobject_cast<QMainWindow *>(mw)->menuBar() != nullptr);
    CHECK(form.addMenu(mw, QStringLiteral("File")) != nullptr);
    mw = form.mainContainer();
    CHECK(form.contents().contains(QLatin1String("name=\"menuFile\"")) &&
          form.contents().contains(QLatin1String("<addaction name=\"menuFile\"/>")));
    form.addMenuAction(mw, QStringLiteral("menuFile"), QStringLiteral("Save As"));
    form.addMenuAction(form.mainContainer(), QStringLiteral("menuFile"), QString());
    CHECK(form.contents().contains(QLatin1String("<action name=\"actionSaveAs\">")) &&
          form.contents().contains(QLatin1String("<addaction name=\"separator\"/>")));
    auto *menu = form.mainContainer()->findChild<QMenu *>(QStringLiteral("menuFile"));
    CHECK(menu && menu->actions().size() == 2 && menu->actions().first()->text() == QLatin1String("Save As"));
    // "Type Here": a new menu after the last one, and a rename by editing the title.
    {
        auto *bar = qobject_cast<QMainWindow *>(form.mainContainer())->menuBar();
        QCoreApplication::processEvents();
        CHECK(form.editMenuTitle(bar, form.typeHereRect(bar).center()) && form.textEditor());
        form.textEditor()->setText(QStringLiteral("Edit"));
        emit form.textEditor()->editingFinished();
        CHECK(form.mainContainer()->findChild<QMenu *>(QStringLiteral("menuEdit")));
        bar = qobject_cast<QMainWindow *>(form.mainContainer())->menuBar();
        QCoreApplication::processEvents();
        CHECK(form.editMenuTitle(bar, bar->actionGeometry(bar->actions().first()).center()));
        form.textEditor()->setText(QStringLiteral("&File"));
        emit form.textEditor()->editingFinished();
        CHECK(form.contents().contains(QLatin1String("<string>&amp;File</string>")));
    }
    CHECK(form.addToolBar(form.mainContainer()) != nullptr);
    QWidget *dock = form.addDockWidget(form.mainContainer(), QStringLiteral("RightDockWidgetArea"));
    CHECK(qobject_cast<QDockWidget *>(dock) &&
          qobject_cast<QMainWindow *>(form.mainContainer())->dockWidgetArea(qobject_cast<QDockWidget *>(dock)) ==
              Qt::RightDockWidgetArea);
    CHECK(qobject_cast<QDockWidget *>(dock)->widget() != nullptr);
    form.setStatusBar(form.mainContainer(), true);
    CHECK(form.hasStatusBar(form.mainContainer()) && qobject_cast<QMainWindow *>(form.mainContainer())->statusBar());
    // It reads back.
    FormWindow again;
    again.setContents(form.contents());
    CHECK(again.hasMenuBar(again.mainContainer()) &&
          again.mainContainer()->findChild<QMenu *>(QStringLiteral("menuFile")));
    // Undo to the start; removing the menu bar takes the menus along.
    form.setMenuBar(form.mainContainer(), false);
    CHECK(!form.hasMenuBar(form.mainContainer()) && !form.contents().contains(QLatin1String("menuFile")));
    form.commandHistory()->undo();
    CHECK(form.hasMenuBar(form.mainContainer()) && form.contents().contains(QLatin1String("menuFile")));
    while (form.commandHistory()->canUndo())
        form.commandHistory()->undo();
    CHECK(!form.hasMenuBar(form.mainContainer()) && !form.hasStatusBar(form.mainContainer()));
}

static void testConnections() {
    FormWindow form;
    load(form, kBlank);
    form.resize(form.sizeHint());
    form.show();
    addAt(form, "QPushButton", 20, 20);
    addAt(form, "QLineEdit", 20, 70);
    addAt(form, "QLabel", 20, 120);
    // The signals and slots of a widget.
    const QStringList sigs = FormWindow::signalsOf(form.widgetNamed(QStringLiteral("pushButton")));
    CHECK(sigs.contains(QStringLiteral("clicked(bool)")) && sigs.contains(QStringLiteral("toggled(bool)")));
    CHECK(!sigs.contains(QStringLiteral("destroyed(QObject*)")));
    CHECK(FormWindow::signalsOf(form.widgetNamed(QStringLiteral("pushButton")), true)
              .contains(QStringLiteral("destroyed(QObject*)")));
    const QStringList slts = FormWindow::slotsOf(form.widgetNamed(QStringLiteral("lineEdit")));
    CHECK(slts.contains(QStringLiteral("clear()")) && slts.contains(QStringLiteral("setText(QString)")));
    // Connections.
    const Connection c{QStringLiteral("pushButton"), QStringLiteral("clicked()"), QStringLiteral("lineEdit"),
                       QStringLiteral("clear()")};
    CHECK(form.connections().isEmpty());
    CHECK(form.addConnection(c) && form.connections() == QList<Connection>{c});
    CHECK(!form.addConnection(c)); // twice
    CHECK(!form.addConnection(
        {QStringLiteral("nope"), QStringLiteral("clicked()"), QStringLiteral("lineEdit"), QStringLiteral("clear()")}));
    CHECK(form.contents().contains(QLatin1String("<sender>pushButton</sender>")) &&
          form.contents().contains(QLatin1String("<slot>clear()</slot>")));
    FormWindow again;
    again.setContents(form.contents());
    CHECK(again.connections() == QList<Connection>{c});
    form.removeConnection(0);
    CHECK(form.connections().isEmpty());
    form.commandHistory()->undo();
    CHECK(form.connections().size() == 1);
    // Deleting the widget takes the connection.
    form.setSelection({form.widgetNamed(QStringLiteral("lineEdit"))});
    form.deleteSelection();
    CHECK(form.connections().isEmpty());
    form.commandHistory()->undo();
    CHECK(form.connections().size() == 1);
    // The Signal/Slot Editor lists them and follows the form.
    // The plus and the minus of the editor are drawn icons.
    CHECK(!drawnDesignerIcon(QStringLiteral("Action_Plus")).isNull());
    CHECK(!drawnDesignerIcon(QStringLiteral("Action_Minus")).isNull());
    SignalSlotEditor editor;
    editor.setFormWindow(&form);
    CHECK(editor.table()->rowCount() == 1 && editor.table()->item(0, 1)->text() == QLatin1String("clicked()"));
    form.removeConnection(0);
    CHECK(editor.table()->rowCount() == 0);
    form.commandHistory()->undo();
    CHECK(editor.table()->rowCount() == 1);
    // Signals and slots that the form declares: the main widget offers them, and they are saved.
    CHECK(form.declaredSlots().isEmpty());
    form.setDeclared({QStringLiteral("changed(int)")}, {QStringLiteral("refresh()"), QStringLiteral("setMode(int)")});
    CHECK(form.slotChoices(form.mainContainer()).contains(QStringLiteral("setMode(int)")));
    CHECK(form.signalChoices(form.mainContainer()).contains(QStringLiteral("changed(int)")));
    CHECK(!form.slotChoices(form.widgetNamed(QStringLiteral("lineEdit"))).contains(QStringLiteral("refresh()")));
    CHECK(form.contents().contains(QLatin1String("<slot>refresh()</slot>")));
    CHECK(form.addConnection({QStringLiteral("pushButton"), QStringLiteral("clicked()"),
                              form.mainContainer()->objectName(), QStringLiteral("refresh()")}));
    FormWindow declared;
    declared.setContents(form.contents());
    CHECK(declared.declaredSlots() == form.declaredSlots() && declared.declaredSignals() == form.declaredSignals());
    form.commandHistory()->undo();
    form.setDeclared({}, {});
    CHECK(!form.contents().contains(QLatin1String("<slots>")));
    form.commandHistory()->undo();
    CHECK(form.declaredSlots().size() == 2);
    form.commandHistory()->undo();
    CHECK(form.declaredSlots().isEmpty());
    // A buddy.
    CHECK(form.buddyOf(form.widgetNamed(QStringLiteral("label"))).isEmpty());
    CHECK(form.setBuddy(form.widgetNamed(QStringLiteral("label")), QStringLiteral("lineEdit")));
    CHECK(form.buddyOf(form.widgetNamed(QStringLiteral("label"))) == QLatin1String("lineEdit"));
    CHECK(form.contents().contains(QLatin1String("<cstring>lineEdit</cstring>")));
    CHECK(!form.setBuddy(form.widgetNamed(QStringLiteral("pushButton")), QStringLiteral("lineEdit"))); // not a label
    CHECK(form.setBuddy(form.widgetNamed(QStringLiteral("label")), QString()));
    CHECK(form.buddyOf(form.widgetNamed(QStringLiteral("label"))).isEmpty());
    // The tab order.
    const QStringList order = form.tabOrder();
    CHECK(order.contains(QStringLiteral("pushButton")) && order.contains(QStringLiteral("lineEdit")));
    form.setTabOrder({QStringLiteral("lineEdit"), QStringLiteral("pushButton")});
    CHECK(form.tabOrder() == QStringList({QStringLiteral("lineEdit"), QStringLiteral("pushButton")}));
    CHECK(form.contents().contains(QLatin1String("<tabstop>lineEdit</tabstop>")));
    form.setTabOrder({QStringLiteral("nope")});
    CHECK(form.tabOrder().size() == 2);
    form.commandHistory()->undo();
    CHECK(!form.contents().contains(QLatin1String("<tabstops>")));
}

static void testActions() {
    FormWindow form;
    CHECK(form.setContents(QString::fromUtf8(R"(<?xml version="1.0" encoding="UTF-8"?>
<ui version="4.0"><class>MainWindow</class>
 <widget class="QMainWindow" name="MainWindow">
  <property name="geometry"><rect><x>0</x><y>0</y><width>500</width><height>400</height></rect></property>
  <widget class="QWidget" name="centralwidget"/>
 </widget><resources/><connections/></ui>)")));
    form.resize(form.sizeHint());
    form.show();
    form.setMenuBar(form.mainContainer(), true);
    form.addMenu(form.mainContainer(), QStringLiteral("File"));
    form.addToolBar(form.mainContainer());
    CHECK(form.actionNames().isEmpty());
    ActionInfo info;
    info.text = QStringLiteral("Open File");
    info.shortcut = QStringLiteral("Ctrl+O");
    info.toolTip = QStringLiteral("Opens a file");
    info.checkable = true;
    const QString name = form.addAction(info);
    CHECK(name == QLatin1String("actionOpenFile") && form.actionNames() == QStringList{name});
    const ActionInfo back = form.actionInfo(name);
    CHECK(back.text == info.text && back.shortcut == info.shortcut && back.toolTip == info.toolTip && back.checkable);
    auto *live = form.mainContainer()->findChild<QAction *>(name);
    CHECK(live && live->isCheckable() && live->shortcut() == QKeySequence(QStringLiteral("Ctrl+O")));
    CHECK(form.addActionTo(name, QStringLiteral("menuFile")) && form.addActionTo(name, QStringLiteral("toolBar")));
    CHECK(!form.addActionTo(name, QStringLiteral("menuFile")) && !form.addActionTo(name, QStringLiteral("MainWindow")));
    CHECK(form.actionUsers(name) == QStringList({QStringLiteral("menuFile"), QStringLiteral("toolBar")}));
    // Renaming follows into the menus; the settings change.
    ActionInfo changed = back;
    changed.name = QStringLiteral("actionOpen");
    changed.text = QStringLiteral("Open");
    changed.checkable = false;
    CHECK(form.changeAction(name, changed));
    CHECK(form.actionNames() == QStringList{QStringLiteral("actionOpen")});
    CHECK(form.actionUsers(QStringLiteral("actionOpen")).size() == 2 && !form.actionInfo(changed.name).checkable);
    CHECK(!form.changeAction(QStringLiteral("actionOpen"), ActionInfo{QStringLiteral("menuFile"), {}, {}, {}, {}}));
    form.removeActionFrom(changed.name, QStringLiteral("toolBar"));
    CHECK(form.actionUsers(changed.name) == QStringList{QStringLiteral("menuFile")});
    // Dragged from the editor onto the tool bar of the form it is added there; on a label it is not.
    {
        QWidget *overlay = overlayOf(form);
        QMimeData mime;
        mime.setData(QLatin1String(ActionMimeType), changed.name.toUtf8());
        const QPoint onBar = form.formRect(form.widgetNamed(QStringLiteral("toolBar"))).center();
        QDragEnterEvent enter(onBar, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(overlay, &enter);
        CHECK(enter.isAccepted());
        QDragMoveEvent move(onBar, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(overlay, &move);
        CHECK(move.isAccepted());
        QDropEvent drop(QPointF(onBar), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(overlay, &drop);
        CHECK(form.actionUsers(changed.name).contains(QStringLiteral("toolBar")));
        const QPoint off(form.mainContainer()->width() / 2, form.mainContainer()->height() - 4);
        QDragMoveEvent away(off, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        away.setAccepted(true);
        QCoreApplication::sendEvent(overlay, &away);
        CHECK(!away.isAccepted());
        form.removeActionFrom(changed.name, QStringLiteral("toolBar"));
    }
    // The editor lists it.
    ActionEditor editor;
    editor.setFormWindow(&form);
    CHECK(editor.table()->rowCount() == 1 && editor.table()->item(0, 2)->text() == QLatin1String("Open"));
    form.removeAction(changed.name);
    CHECK(form.actionNames().isEmpty() && editor.table()->rowCount() == 0);
    CHECK(!form.contents().contains(QLatin1String("actionOpen")));
    form.commandHistory()->undo();
    CHECK(form.actionUsers(changed.name) == QStringList{QStringLiteral("menuFile")} && editor.table()->rowCount() == 1);
    FormWindow again;
    again.setContents(form.contents());
    CHECK(again.actionInfo(QStringLiteral("actionOpen")).shortcut == QLatin1String("Ctrl+O"));
}

static void testResources() {
    QTemporaryDir dir;
    CHECK(dir.isValid());
    QrcFile qrc;
    qrc.entries = {{QStringLiteral("/"), QStringLiteral("a.png"), QString()},
                   {QStringLiteral("/icons"), QStringLiteral("sub/b & c.png"), QStringLiteral("b.png")}};
    const QString qrcPath = dir.filePath(QStringLiteral("res.qrc"));
    CHECK(qrc.save(qrcPath));
    QrcFile back;
    CHECK(QrcFile::load(qrcPath, &back) && back.entries.size() == 2);
    CHECK(back.entries.at(1).file == QLatin1String("sub/b & c.png") &&
          back.entries.at(1).alias == QLatin1String("b.png"));
    CHECK(back.entries.at(0).resourcePath() == QLatin1String(":/a.png") &&
          back.entries.at(1).resourcePath() == QLatin1String(":/icons/b.png"));
    QrcFile bad;
    QString error;
    CHECK(!QrcFile::fromText(QStringLiteral("<html/>"), &bad, &error) && !error.isEmpty());
    // The form lists collections; names are resolved to files.
    FormWindow form;
    load(form, kBlank);
    form.setFileName(dir.filePath(QStringLiteral("form.ui")));
    CHECK(form.resourceFiles().isEmpty());
    CHECK(form.addResourceFile(QStringLiteral("res.qrc")) && !form.addResourceFile(QStringLiteral("res.qrc")));
    CHECK(form.resourceFiles() == QStringList{QStringLiteral("res.qrc")});
    CHECK(form.contents().contains(QLatin1String("<include location=\"res.qrc\"/>")));
    CHECK(form.resolveResource(QStringLiteral(":/icons/b.png")) == dir.filePath(QStringLiteral("sub/b & c.png")));
    CHECK(form.resolveResource(QStringLiteral(":/nope.png")).isEmpty());
    ResourceBrowser browser;
    browser.setFormWindow(&form);
    CHECK(browser.tree()->topLevelItemCount() == 1 && browser.tree()->topLevelItem(0)->childCount() == 2);
    CHECK(browser.tree()->topLevelItem(0)->child(1)->child(0)->text(0) == QLatin1String(":/icons/b.png"));
    form.removeResourceFile(QStringLiteral("res.qrc"));
    CHECK(form.resourceFiles().isEmpty() && browser.tree()->topLevelItemCount() == 0);
    form.commandHistory()->undo();
    CHECK(form.resourceFiles().size() == 1);
    FormWindow again;
    again.setContents(form.contents());
    CHECK(again.resourceFiles() == form.resourceFiles());
}

#ifdef NT_TEST_DESIGNER_PLUGIN_DIR
static void testPlugins() {
    QDesignerFormEditorInterface core;
    PluginManager plugins(&core);
    int signalled = 0;
    QObject::connect(&plugins, &PluginManager::pluginsChanged, [&] { ++signalled; });
    CHECK(plugins.load({QStringLiteral("/nonexistent")}) == 0 && signalled == 0);
    CHECK(plugins.load({QStringLiteral(NT_TEST_DESIGNER_PLUGIN_DIR)}) == 2 && signalled == 1);
    CHECK(plugins.errors().isEmpty());
    CHECK(plugins.plugins().size() == 2 && plugins.plugins().first().group == QLatin1String("Test Widgets"));
    CHECK(plugins.isContainerClass(QStringLiteral("TestPanel")) &&
          !plugins.isContainerClass(QStringLiteral("TestGauge")));
    const QList<WidgetBoxCategory> categories = plugins.categories();
    CHECK(categories.size() == 1 && categories.first().entries.size() == 2 &&
          categories.first().entries.first().toolTip == QLatin1String("A gauge"));
    WidgetBox box;
    QList<WidgetBoxCategory> all = defaultWidgetBox();
    all += categories;
    box.setCategories(all);
    CHECK(box.classNames().contains(QStringLiteral("TestGauge")));
    // The same plugin again is refused: the class is known.
    CHECK(plugins.load({QStringLiteral(NT_TEST_DESIGNER_PLUGIN_DIR)}) == 0 && !plugins.errors().isEmpty());
    // Built-in widgets are added like plugin ones, unless the class is known.
    {
        struct Known : QDesignerCustomWidgetInterface {
            QString name() const override { return QStringLiteral("TestPanel"); }
            QString group() const override { return QString(); }
            QString toolTip() const override { return QString(); }
            QString whatsThis() const override { return QString(); }
            QString includeFile() const override { return QString(); }
            QIcon icon() const override { return QIcon(); }
            bool isContainer() const override { return false; }
            QWidget *createWidget(QWidget *parent) override { return new QWidget(parent); }
        } known;
        const int errorsBefore = int(plugins.errors().size());
        CHECK(plugins.addBuiltIn({&known}) == 0 && plugins.errors().size() == errorsBefore);
        CHECK(plugins.plugins().size() == 2);
    }
    // Forms use the widgets: a gauge, a panel that takes other widgets, a property that the class declares.
    FormWindow form;
    load(form, kBlank);
    form.resize(form.sizeHint());
    form.show();
    QWidget *gauge = addAt(form, "TestGauge", 20, 20);
    CHECK(gauge && gauge->property("level").toInt() == 9 && gauge->size() == QSize(150, 40)); // from its domXml()
    form.setPropertyValue({gauge}, QStringLiteral("level"), 3);
    QWidget *panel = addAt(form, "TestPanel", 20, 80);
    CHECK(panel && form.isContainerWidget(panel) && form.acceptsChildren(panel));
    CHECK(!form.isContainerWidget(form.widgetNamed(QStringLiteral("testGauge"))));
    QWidget *inner =
        form.insertWidget(QStringLiteral("QPushButton"), form.widgetNamed(QStringLiteral("testPanel")), QPoint(5, 5));
    CHECK(inner && form.formParent(inner) == form.widgetNamed(QStringLiteral("testPanel")));
    FormWindow again;
    CHECK(again.setContents(form.contents()));
    QWidget *g2 = again.widgetNamed(QStringLiteral("testGauge"));
    CHECK(g2 && g2->property("level").toInt() == 3 && again.widgetNamed(QStringLiteral("testPanel")));
}
#endif

static void testWidgetBoxIcons() {
    for (const WidgetBoxCategory &c : defaultWidgetBox())
        for (const WidgetBoxEntry &e : c.entries) {
            CHECK(!e.icon.isNull());
            CHECK(!e.icon.pixmap(16, 16).isNull());
            // Each class of the box has an icon drawn for it (assets/designer-icons), not the stand-in of the font.
            QString file = e.className;
            if (file.startsWith(QLatin1Char('@')))
                file.remove(0, 1);
            CHECK(QFile::exists(QStringLiteral(":/nt/designer-icons/") + file + QStringLiteral(".svg")));
        }
    CHECK(!widgetBoxIcon(QStringLiteral("NoSuchClass")).isNull()); // the placeholder
}

static QPoint centerOf(FormWindow &form, const char *name) {
    return form.formRect(form.widgetNamed(QString::fromLatin1(name))).center();
}

namespace {
class TaskExtension : public QObject, public QDesignerTaskMenuExtension {
public:
    explicit TaskExtension(QObject *parent)
        : QObject(parent), m_action(new QAction(QStringLiteral("Edit gizmo"), this)) {
        connect(m_action, &QAction::triggered, this, [] { ++s_triggered; });
    }
    static inline int s_triggered = 0;
    QList<QAction *> taskActions() const override { return {m_action}; }
    QAction *preferredEditAction() const override { return m_action; }

private:
    QAction *m_action;
};

class TaskFactory : public QExtensionFactory {
public:
    using QExtensionFactory::QExtensionFactory;

protected:
    QObject *createExtension(QObject *object, const QString &iid, QObject *parent) const override {
        if (iid == QLatin1String(QDesignerTaskMenuExtension_iid) && object->inherits("QPushButton"))
            return new TaskExtension(parent);
        return nullptr;
    }
};
} // namespace

static void testExtensions() {
    QDesignerFormEditorInterface core;
    auto *manager = new QExtensionManager(&core);
    core.setExtensionManager(manager);
    CHECK(core.extensionManager() == manager && FormWindow::extensionManager() == manager);
    QPushButton button;
    QLabel label;
    CHECK(!qt_extension<QDesignerTaskMenuExtension>(manager, &button)); // no factory yet
    auto *factory = new TaskFactory(manager);
    manager->registerExtensions(factory, QStringLiteral(QDesignerTaskMenuExtension_iid));
    auto *task = qt_extension<QDesignerTaskMenuExtension>(manager, &button);
    CHECK(task && task->taskActions().size() == 1 && task->preferredEditAction() == task->taskActions().first());
    CHECK(task->taskActions().first()->text() == QLatin1String("Edit gizmo"));
    CHECK(!qt_extension<QDesignerTaskMenuExtension>(manager, &label)); // the factory has none for a label
    // A double click on a widget runs the preferred edit action.
    {
        FormWindow form;
        load(form, kBlank);
        form.resize(form.sizeHint());
        form.show();
        QWidget *w = addAt(form, "QPushButton", 20, 20);
        QCoreApplication::processEvents();
        const int before = TaskExtension::s_triggered;
        QTest::mouseDClick(overlayOf(form), Qt::LeftButton, Qt::NoModifier, form.formRect(w).center());
        CHECK(TaskExtension::s_triggered == before + 1);
    }
    manager->unregisterExtensions(factory, QStringLiteral(QDesignerTaskMenuExtension_iid));
    CHECK(!qt_extension<QDesignerTaskMenuExtension>(manager, &button));
}

static void testFormSettings() {
    FormWindow form;
    load(form, readFile(QStringLiteral("dialog.ui")));
    const QString before = form.contents();
    FormSettings s = form.formSettings();
    s.author = QStringLiteral("Ada");
    s.comment = QStringLiteral("A form");
    s.layoutDefault = true;
    s.margin = 6;
    s.spacing = 4;
    s.pixmapFunction = QStringLiteral("qPixmap");
    s.includes = {QStringLiteral("mine.h"), QStringLiteral("<QtCore/qglobal.h>")};
    s.idBasedTranslation = true;
    s.connectSlotsByName = false;
    form.setFormSettings(s);
    const QString text = form.contents();
    CHECK(text.contains(QLatin1String("idbasedtr=\"true\"")) &&
          text.contains(QLatin1String("connectslotsbyname=\"false\"")));
    CHECK(text.contains(QLatin1String("<author>Ada</author>")));
    CHECK(text.indexOf(QLatin1String("<author>")) < text.indexOf(QLatin1String("<class>")));
    CHECK(text.indexOf(QLatin1String("<layoutdefault")) > text.indexOf(QLatin1String("</widget>")));
    CHECK(text.contains(QLatin1String("<include location=\"global\">QtCore/qglobal.h</include>")));
    FormWindow again;
    CHECK(again.setContents(text));
    CHECK(again.formSettings() == s);
    form.commandHistory()->undo();
    CHECK(form.contents() == before);
}

static void testPromotedClasses() {
    FormWindow form;
    load(form, kBlank);
    form.resize(form.sizeHint());
    form.show();
    // By name: adding a promoted class builds the form's widgets again, so a pointer to one would dangle.
    const QString button = addAt(form, "QPushButton", 20, 20)->objectName();
    CHECK(form.promotedClassList().isEmpty());
    CHECK(
        form.addPromotedClass(QStringLiteral("QPushButton"), QStringLiteral("FancyButton"), QStringLiteral("fancy.h")));
    CHECK(form.addPromotedClass(QStringLiteral("QLabel"), QStringLiteral("GlassLabel"), QStringLiteral("glass/label.h"),
                                true));
    CHECK(
        !form.addPromotedClass(QStringLiteral("QLabel"), QStringLiteral("GlassLabel"), QStringLiteral("x.h"))); // twice
    CHECK(!form.addPromotedClass(QStringLiteral("QLabel"), QStringLiteral("QPushButton"),
                                 QStringLiteral("x.h"))); // known
    CHECK(!form.addPromotedClass(QStringLiteral("NoSuchBase"), QStringLiteral("Other"), QStringLiteral("x.h")));
    QList<PromotedClass> list = form.promotedClassList();
    CHECK(list.size() == 2 && list.at(1).global && list.at(1).header == QLatin1String("glass/label.h") &&
          list.at(0).users == 0);
    CHECK(form.contents().contains(QLatin1String("<header location=\"global\">glass/label.h</header>")));
    CHECK(
        form.promote(form.widgetNamed(button), QStringLiteral("FancyButton"), QStringLiteral("fancy.h")));
    CHECK(form.promotedClassList().at(0).users == 1);
    CHECK(!form.removePromotedClass(QStringLiteral("FancyButton"))); // a widget uses it
    CHECK(form.removePromotedClass(QStringLiteral("GlassLabel")) && form.promotedClassList().size() == 1);
    form.commandHistory()->undo();
    CHECK(form.promotedClassList().size() == 2);
}

static void testTreeAndTableItems() {
    FormWindow form;
    load(form, kBlank);
    form.resize(form.sizeHint());
    form.show();
    QWidget *tree = addAt(form, "QTreeWidget", 10, 10);
    QWidget *table = addAt(form, "QTableWidget", 10, 150);
    CHECK(tree && table);
    const QString treeName = tree->objectName(), tableName = table->objectName();
    form.setHeaders(form.widgetNamed(treeName), false, {QStringLiteral("Name"), QStringLiteral("Size")});
    TreeItemData root;
    root.texts = {QStringLiteral("src"), QStringLiteral("4k")};
    TreeItemData leaf;
    leaf.texts = {QStringLiteral("main.cpp"), QStringLiteral("1k")};
    root.children << leaf;
    TreeItemData second;
    second.texts = {QStringLiteral("README")};
    form.setTreeItems(form.widgetNamed(treeName), {root, second});
    const QList<TreeItemData> back = form.treeItems(form.widgetNamed(treeName));
    CHECK(back.size() == 2 && back.at(0).children.size() == 1 &&
          back.at(0).children.at(0).texts.value(1) == QLatin1String("1k"));
    CHECK(back.at(1).texts == QStringList({QStringLiteral("README"), QString()}));
    auto *live = qobject_cast<QTreeWidget *>(form.widgetNamed(treeName));
    CHECK(live && live->topLevelItemCount() == 2 &&
          live->topLevelItem(0)->child(0)->text(0) == QLatin1String("main.cpp"));
    form.setHeaders(form.widgetNamed(tableName), false, {QStringLiteral("A"), QStringLiteral("B")});
    form.setHeaders(form.widgetNamed(tableName), true, {QStringLiteral("1"), QStringLiteral("2")});
    form.setTableCells(form.widgetNamed(tableName), {{0, 1, QStringLiteral("x")}, {1, 0, QStringLiteral("y")}});
    auto *grid = qobject_cast<QTableWidget *>(form.widgetNamed(tableName));
    CHECK(grid && grid->item(0, 1) && grid->item(0, 1)->text() == QLatin1String("x") &&
          grid->item(1, 0)->text() == QLatin1String("y") && !grid->item(0, 0));
    form.setTableCells(form.widgetNamed(tableName), {{1, 0, QStringLiteral("z")}});
    CHECK(form.tableCells(form.widgetNamed(tableName)).size() == 1 &&
          form.tableCells(form.widgetNamed(tableName)).first().text == QLatin1String("z"));
    FormWindow again;
    CHECK(again.setContents(form.contents()));
    CHECK(again.treeItems(again.widgetNamed(treeName)).size() == 2 &&
          again.tableCells(again.widgetNamed(tableName)).size() == 1);
    form.commandHistory()->undo();
    CHECK(form.tableCells(form.widgetNamed(tableName)).size() == 2);
}

static void testWizardPages() {
    FormWindow form;
    CHECK(form.setContents(QString::fromUtf8(R"(<?xml version="1.0" encoding="UTF-8"?>
<ui version="4.0"><class>Form</class>
 <widget class="QWizard" name="Form">
  <property name="geometry"><rect><x>0</x><y>0</y><width>500</width><height>400</height></rect></property>
  <widget class="QWizardPage" name="wizardPage1"><property name="title"><string>One</string></property></widget>
  <widget class="QWizardPage" name="wizardPage2"><property name="title"><string>Two</string></property></widget>
 </widget><resources/><connections/></ui>)")));
    form.resize(form.sizeHint());
    form.show();
    auto *wizard = qobject_cast<QWizard *>(form.mainContainer());
    CHECK(wizard && wizard->pageIds().size() == 2 && wizard->page(0)->title() == QLatin1String("One"));
    QWidget *one = form.widgetNamed(QStringLiteral("wizardPage1"));
    CHECK(one && form.pagesOwner(one) == form.mainContainer() && form.pageIndex(one) == 0 &&
          form.isContainerWidget(one));
    QWidget *added = form.insertPage(form.mainContainer(), 1);
    CHECK(added && qobject_cast<QWizardPage *>(added) && form.pageIndex(added) == 1);
    wizard = qobject_cast<QWizard *>(form.mainContainer());
    CHECK(wizard->pageIds().size() == 3 && wizard->currentId() == 1);
    form.removePage(form.mainContainer(), 1);
    wizard = qobject_cast<QWizard *>(form.mainContainer());
    CHECK(wizard->pageIds().size() == 2 && wizard->page(1)->title() == QLatin1String("Two"));
    FormWindow again;
    CHECK(again.setContents(form.contents()) && qobject_cast<QWizard *>(again.mainContainer())->pageIds().size() == 2);
}

namespace {
// A widget of a program with pages that its container extension manages: it keeps them in a list.
class Book : public QFrame {
public:
    using QFrame::QFrame;
    QList<QWidget *> pages;
    int current = 0;
};

class BookExtension : public QObject, public QDesignerContainerExtension {
public:
    BookExtension(Book *book, QObject *parent) : QObject(parent), m_book(book) {}
    int count() const override { return int(m_book->pages.size()); }
    QWidget *widget(int i) const override { return m_book->pages.value(i); }
    int currentIndex() const override { return m_book->current; }
    void setCurrentIndex(int i) override { m_book->current = i; }
    void addWidget(QWidget *page) override { m_book->pages.append(page); }
    void insertWidget(int i, QWidget *page) override { m_book->pages.insert(i, page); }
    void remove(int i) override { m_book->pages.removeAt(i); }

private:
    Book *m_book;
};

class BookFactory : public QExtensionFactory {
public:
    using QExtensionFactory::QExtensionFactory;

protected:
    QObject *createExtension(QObject *object, const QString &iid, QObject *parent) const override {
        auto *book = dynamic_cast<Book *>(object);
        if (book && iid == QLatin1String(QDesignerContainerExtension_iid))
            return new BookExtension(book, parent);
        return nullptr;
    }
};
} // namespace

namespace {
// Hides the property "flat" and puts "checkable" in a group of its own.
class FlatHidingSheet : public QObject, public QDesignerPropertySheetExtension {
public:
    using QObject::QObject;
    int count() const override { return 2; }
    int indexOf(const QString &name) const override {
        return name == QLatin1String("flat") ? 0 : name == QLatin1String("checkable") ? 1 : -1;
    }
    QString propertyName(int i) const override { return i == 0 ? QStringLiteral("flat") : QStringLiteral("checkable"); }
    QString propertyGroup(int i) const override { return i == 1 ? QStringLiteral("Mine") : QString(); }
    void setPropertyGroup(int, const QString &) override {}
    bool hasReset(int) const override { return false; }
    bool reset(int) override { return false; }
    bool isVisible(int i) const override { return i != 0; }
    void setVisible(int, bool) override {}
    bool isAttribute(int) const override { return false; }
    void setAttribute(int, bool) override {}
    QVariant property(int) const override { return QVariant(); }
    void setProperty(int, const QVariant &) override {}
    bool isChanged(int) const override { return false; }
    void setChanged(int, bool) override {}
};

class SheetFactory : public QExtensionFactory {
public:
    using QExtensionFactory::QExtensionFactory;

protected:
    QObject *createExtension(QObject *object, const QString &iid, QObject *parent) const override {
        if (iid == QLatin1String(QDesignerPropertySheetExtension_iid) && object->inherits("QPushButton"))
            return new FlatHidingSheet(parent);
        return nullptr;
    }
};
} // namespace

static void testPropertySheetExtension() {
    QDesignerFormEditorInterface core;
    auto *manager = new QExtensionManager(&core);
    core.setExtensionManager(manager);
    QPushButton button;
    auto names = [](const QList<PropertyInfo> &list) {
        QStringList n;
        for (const PropertyInfo &p : list)
            n << p.name;
        return n;
    };
    CHECK(names(propertiesOf(&button)).contains(QStringLiteral("flat")));
    manager->registerExtensions(new SheetFactory(manager), QStringLiteral(QDesignerPropertySheetExtension_iid));
    const QList<PropertyInfo> props = propertiesOf(&button);
    CHECK(!names(props).contains(QStringLiteral("flat")) && names(props).contains(QStringLiteral("objectName")));
    for (const PropertyInfo &p : props)
        if (p.name == QLatin1String("checkable"))
            CHECK(p.group == QLatin1String("Mine"));
    QLabel label;
    CHECK(names(propertiesOf(&label)).contains(QStringLiteral("text"))); // other classes are left alone
}

static void testContainerExtension() {
    QDesignerFormEditorInterface core;
    auto *manager = new QExtensionManager(&core);
    core.setExtensionManager(manager);
    manager->registerExtensions(new BookFactory(manager), QStringLiteral(QDesignerContainerExtension_iid));
    QtUiPrivate::UiBuilder::registerWidgetClass(QStringLiteral("Book"), [](QWidget *p) { return new Book(p); });
    FormWindow form;
    CHECK(form.setContents(QString::fromUtf8(R"(<?xml version="1.0" encoding="UTF-8"?>
<ui version="4.0"><class>Form</class>
 <widget class="QWidget" name="Form">
  <property name="geometry"><rect><x>0</x><y>0</y><width>400</width><height>300</height></rect></property>
  <widget class="Book" name="book">
   <property name="geometry"><rect><x>0</x><y>0</y><width>300</width><height>200</height></rect></property>
   <widget class="QWidget" name="chapter1"/>
  </widget>
 </widget><resources/><connections/></ui>)")));
    form.resize(form.sizeHint());
    form.show();
    auto *book = dynamic_cast<Book *>(form.widgetNamed(QStringLiteral("book")));
    CHECK(book && book->pages.size() == 1);
    QWidget *chapter = form.widgetNamed(QStringLiteral("chapter1"));
    CHECK(form.pagesOwner(chapter) == book && form.pageIndex(chapter) == 0);
    QWidget *added = form.insertPage(book, -1);
    book = dynamic_cast<Book *>(form.widgetNamed(QStringLiteral("book")));
    CHECK(added && book->pages.size() == 2 && form.pageIndex(added) == 1);
    CHECK(!form.contents().contains(QLatin1String("currentIndex")));
    form.removePage(book, 0);
    book = dynamic_cast<Book *>(form.widgetNamed(QStringLiteral("book")));
    CHECK(book->pages.size() == 1);
    core.setExtensionManager(nullptr);
    QtUiPrivate::UiBuilder::unregisterWidgetClass(QStringLiteral("Book"));
}

static void testMdiPages() {
    FormWindow form;
    CHECK(form.setContents(QString::fromUtf8(R"(<?xml version="1.0" encoding="UTF-8"?>
<ui version="4.0"><class>Form</class>
 <widget class="QWidget" name="Form">
  <property name="geometry"><rect><x>0</x><y>0</y><width>500</width><height>400</height></rect></property>
  <widget class="QMdiArea" name="mdiArea">
   <property name="geometry"><rect><x>0</x><y>0</y><width>400</width><height>300</height></rect></property>
   <widget class="QWidget" name="sub1"><property name="windowTitle"><string>A</string></property></widget>
  </widget>
 </widget><resources/><connections/></ui>)")));
    form.resize(form.sizeHint());
    form.show();
    QWidget *area = form.widgetNamed(QStringLiteral("mdiArea"));
    QWidget *sub1 = form.widgetNamed(QStringLiteral("sub1"));
    CHECK(area && sub1 && form.pagesOwner(sub1) == area && form.pageIndex(sub1) == 0);
    QWidget *added = form.insertPage(area, -1);
    CHECK(added && form.pageIndex(added) == 1);
    CHECK(qobject_cast<QMdiArea *>(form.widgetNamed(QStringLiteral("mdiArea")))->subWindowList().size() == 2);
    CHECK(!form.contents().contains(QLatin1String("currentIndex")));
    form.removePage(form.widgetNamed(QStringLiteral("mdiArea")), 0);
    CHECK(qobject_cast<QMdiArea *>(form.widgetNamed(QStringLiteral("mdiArea")))->subWindowList().size() == 1);
}

static void testLocaleProperty() {
    FormWindow form;
    load(form, kBlank);
    form.resize(form.sizeHint());
    form.show();
    QWidget *button = addAt(form, "QPushButton", 20, 20);
    form.setPropertyValue({button}, QStringLiteral("locale"),
                          QVariant::fromValue(QLocale(QLocale::German, QLocale::Austria)));
    CHECK(form.contents().contains(QLatin1String("<locale language=\"German\" country=\"Austria\"/>")));
    QWidget *live = form.widgetNamed(button->objectName());
    CHECK(live->locale().language() == QLocale::German && live->locale().territory() == QLocale::Austria);
    FormWindow again;
    CHECK(again.setContents(form.contents()));
    CHECK(again.widgetNamed(button->objectName())->locale().territory() == QLocale::Austria);
    form.setPropertyValue({live}, QStringLiteral("locale"),
                          QVariant::fromValue(QLocale(QLocale::French, QLocale::Canada)));
    CHECK(form.contents().contains(QLatin1String("country=\"Canada\"")));
}

static void testDragOut() {
    // A widget in a layout is dragged out with a QDrag; the mouse events of the window run it to its end.
    FormWindow form;
    load(form, readFile(QStringLiteral("dialog.ui")));
    form.resize(form.sizeHint());
    form.show();
    QCoreApplication::processEvents();
    QWidget *overlay = overlayOf(form);
    const QPoint from = centerOf(form, "nameEdit");
    const QPoint to = from + QPoint(0, 40);
    QWindow *win = form.window()->windowHandle();
    CHECK(win != nullptr);
    bool watchdog = false;
    QTimer guard;
    guard.setSingleShot(true);
    QObject::connect(&guard, &QTimer::timeout, [&] {
        watchdog = true;
        QDrag::cancel();
    });
    QTimer::singleShot(100, [&] {
        const QPointF g = form.mapTo(form.window(), to);
        QWindowSystemInterface::handleMouseEvent(win, g, g, Qt::LeftButton, Qt::NoButton, QEvent::MouseMove,
                                                 Qt::NoModifier);
        QWindowSystemInterface::handleMouseEvent(win, g, g, Qt::NoButton, Qt::LeftButton, QEvent::MouseButtonRelease,
                                                 Qt::NoModifier);
    });
    guard.start(3000);
    QTest::mousePress(overlay, Qt::LeftButton, Qt::NoModifier, from);
    QTest::mouseMove(overlay, from + QPoint(15, 15));
    CHECK(!watchdog);
    CHECK(form.widgetNamed(QStringLiteral("nameEdit")) != nullptr);
    form.grab();
}

static void testModes() {
    FormWindow form;
    load(form, kBlank);
    form.resize(form.sizeHint());
    form.show();
    addAt(form, "QPushButton", 20, 20);
    addAt(form, "QLineEdit", 20, 70);
    addAt(form, "QLabel", 20, 120);
    QWidget *overlay = overlayOf(form);
    CHECK(form.editMode() == EditMode::Widgets);
    int changes = 0;
    QObject::connect(&form, &FormWindow::editModeChanged, [&](EditMode) { ++changes; });
    // The tab order: the clicks number the widgets.
    form.setTabOrder({QStringLiteral("pushButton"), QStringLiteral("lineEdit")});
    form.clearSelection();
    form.setEditMode(EditMode::TabOrder);
    CHECK(changes == 1 && form.nextTabOrderPlace() == 0);
    QTest::mouseClick(overlay, Qt::LeftButton, Qt::NoModifier, centerOf(form, "lineEdit"));
    CHECK(form.tabOrder().first() == QLatin1String("lineEdit") && form.nextTabOrderPlace() == 1);
    QTest::mouseClick(overlay, Qt::LeftButton, Qt::NoModifier, centerOf(form, "pushButton"));
    CHECK(form.tabOrder() == QStringList({QStringLiteral("lineEdit"), QStringLiteral("pushButton")}) &&
          form.nextTabOrderPlace() == 2);
    CHECK(form.selectedWidgets().isEmpty()); // clicks do not select in this mode
    // Buddies: a drag from a label to a widget; a drag from another widget does nothing.
    form.setEditMode(EditMode::Buddies);
    const QPoint from = centerOf(form, "pushButton"), to = centerOf(form, "lineEdit");
    QTest::mousePress(overlay, Qt::LeftButton, Qt::NoModifier, from);
    QTest::mouseMove(overlay, to);
    QTest::mouseRelease(overlay, Qt::LeftButton, Qt::NoModifier, to);
    CHECK(form.buddyOf(form.widgetNamed(QStringLiteral("label"))).isEmpty());
    const QPoint label = centerOf(form, "label");
    QTest::mousePress(overlay, Qt::LeftButton, Qt::NoModifier, label);
    QTest::mouseMove(overlay, to);
    QTest::mouseRelease(overlay, Qt::LeftButton, Qt::NoModifier, to);
    CHECK(form.buddyOf(form.widgetNamed(QStringLiteral("label"))) == QLatin1String("lineEdit"));
    // The overlay paints the lines and numbers without trouble.
    form.grab();
    form.setEditMode(EditMode::SignalsSlots);
    form.grab();
    // Escape leaves the mode; the widgets can be selected again.
    QTest::keyClick(overlay, Qt::Key_Escape);
    CHECK(form.editMode() == EditMode::Widgets);
    QTest::mouseClick(overlay, Qt::LeftButton, Qt::NoModifier, centerOf(form, "lineEdit"));
    CHECK(form.selectedWidgets().size() == 1);
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    testLoadAndSave();
    testInsertMoveResizeDelete();
    testProperties();
    testClipboardAndOrder();
    testMouseAndKeys();
    testDrop();
    testPanels();
    testLayouts();
    testRichProperties();
    testPages();
    testItems();
    testMainWindow();
    testConnections();
    testLocaleProperty();
    testWizardPages();
    testMdiPages();
    testContainerExtension();
    testPropertySheetExtension();
    testTreeAndTableItems();
    testPromotedClasses();
    testFormSettings();
    testExtensions();
    testDragOut();
    testModes();
    testActions();
    testResources();
    testWidgetBoxIcons();
#ifdef NT_TEST_DESIGNER_PLUGIN_DIR
    testPlugins();
#endif
    std::printf(g_failures ? "%d failure(s)\n" : "all designer tests passed\n", g_failures);
    return g_failures ? 1 : 0;
}
