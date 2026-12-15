// MIT License - see LICENSE
//
// The meta-objects of the widgets, layouts and actions as Qt Widgets Designer reads them: the properties a .ui file
// can set, their flags, and how enumerations and flags are spelled. The widgets are on the offscreen platform.
#include <QtCore/QtCore>
#include <QtGui/QtGui>
#include <QtWidgets/QtWidgets>

#include <cstdio>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

static QMetaProperty property(const QObject &o, const char *name) {
    return o.metaObject()->property(o.metaObject()->indexOfProperty(name));
}

static void testPropertiesExist() {
    QWidget w;
    for (const char *name : {"modal",
                             "windowModality",
                             "sizePolicy",
                             "palette",
                             "font",
                             "cursor",
                             "focusPolicy",
                             "acceptDrops",
                             "windowIcon",
                             "statusTip",
                             "whatsThis",
                             "accessibleName",
                             "accessibleDescription",
                             "layoutDirection",
                             "styleSheet",
                             "locale",
                             "inputMethodHints",
                             "sizeHint",
                             "minimumSizeHint",
                             "frameSize",
                             "normalGeometry"})
        CHECK(w.metaObject()->indexOfProperty(name) >= 0);
    CHECK(property(w, "cursor").isResettable());
    CHECK(property(w, "locale").isResettable());
    CHECK(!property(w, "pos").isDesignable());
    CHECK(!property(w, "pos").isStored());
    CHECK(QByteArray(property(w, "windowOpacity").typeName()) == "double");

    QLabel label;
    CHECK(label.metaObject()->indexOfProperty("alignment") >= 0);
    CHECK(QByteArray(property(label, "alignment").typeName()) == "QFlags<Qt::AlignmentFlag>");
    CHECK(QByteArray(property(label, "pixmap").typeName()) == "QPixmap");

    QDialogButtonBox box;
    CHECK(property(box, "standardButtons").isFlagType());

    QFormLayout form;
    for (const char *name : {"fieldGrowthPolicy", "rowWrapPolicy", "labelAlignment", "formAlignment",
                             "horizontalSpacing", "verticalSpacing", "contentsMargins", "sizeConstraint"})
        CHECK(form.metaObject()->indexOfProperty(name) >= 0);
    QGridLayout grid;
    CHECK(grid.metaObject()->indexOfProperty("contentsMargins") >= 0);
    CHECK(property(grid, "contentsMargins").isResettable());

    QAction action;
    for (const char *name : {"icon", "iconText", "whatsThis", "font", "shortcut", "autoRepeat", "menuRole",
                             "iconVisibleInMenu", "shortcutVisibleInContextMenu", "priority"})
        CHECK(action.metaObject()->indexOfProperty(name) >= 0);
    CHECK(action.priority() == QAction::NormalPriority);
    action.setEnabled(false);
    property(action, "enabled").reset(&action);
    CHECK(action.isEnabled());
    CHECK(property(action, "enabled").isFinal());
}

static void testEnumSpelling() {
    QLabel label;
    const QMetaEnum alignment = property(label, "alignment").enumerator();
    CHECK(alignment.isValid() && alignment.isFlag());
    CHECK(QByteArray(alignment.scope()) == "Qt");
    CHECK(alignment.valueToKeys(Qt::AlignCenter) == "AlignCenter");
    CHECK(alignment.valueToKeys(Qt::AlignLeft | Qt::AlignTop) == "AlignLeading|AlignTop");
    CHECK(alignment.keysToValue("AlignRight|AlignBottom") == int(Qt::AlignRight | Qt::AlignBottom));
    CHECK(Qt::AlignLeading == Qt::AlignLeft && Qt::AlignTrailing == Qt::AlignRight);

    QFrame frame;
    const QMetaEnum shape = property(frame, "frameShape").enumerator();
    CHECK(shape.keyToValue("WinPanel") == QFrame::WinPanel);
    CHECK(QFrame::WinPanel == 3);

    const QMetaEnum policy = property(frame, "contextMenuPolicy").enumerator();
    CHECK(QByteArray(policy.name()) == "ContextMenuPolicy" && QByteArray(policy.scope()) == "Qt");
    CHECK(QByteArray(policy.valueToKey(Qt::CustomContextMenu)) == "CustomContextMenu");

    QDockWidget dock;
    CHECK(property(dock, "allowedAreas").isFlagType());
    CHECK(QLayout::SetMinAndMaxSize == 5);
    CHECK(QCalendarWidget::NoHorizontalHeader == 0 && QCalendarWidget::SingleLetterDayNames == 1);
    CHECK(QHeaderView::Fixed == 2 && QHeaderView::ResizeToContents == 3);
    CHECK(Qt::Key_SysReq == 0x0100000a);
    CHECK(Qt::staticMetaObject.indexOfEnumerator("Orientation") >= 0);
}

static void testNewAccessors() {
    QMainWindow window;
    auto *dock = new QDockWidget(&window);
    window.addDockWidget(Qt::LeftDockWidgetArea, dock);
    CHECK(dock->dockLocation() == Qt::LeftDockWidgetArea);
    dock->setDockLocation(Qt::RightDockWidgetArea);
    CHECK(dock->dockLocation() == Qt::RightDockWidgetArea);
    QDockWidget loose;
    CHECK(loose.dockLocation() == Qt::NoDockWidgetArea);

    QTextBrowser browser;
    CHECK(browser.sourceType() == QTextDocument::UnknownResource);

    CHECK(QVariant(80.0).toString() == "80");
    CHECK(QVariant(0.5).toString() == "0.5");
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    testPropertiesExist();
    testEnumSpelling();
    testNewAccessors();
    if (g_failures) {
        std::printf("%d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("widget properties: all passed\n");
    return 0;
}
