// MIT License - see LICENSE
#pragma once

// The form window of the editor. The form is kept as the tree of the .ui file (the model: what is saved is that tree)
// and as the widgets that the form builder makes from it (the view). Every change is an undo command that changes
// both. An overlay widget on top of the form takes the mouse and keyboard, so that the widgets of the form are
// selected, moved and resized instead of used.

#include "qdesignerformwindowinterface.h"
#include "ui_dom_p.h"

#include <QtCore/qhash.h>
#include <QtCore/qset.h>
#include <QtCore/qvariant.h>

#include <functional>
#include <memory>

class QUndoStack;
class QExtensionManager;
class QLineEdit;
class QMenuBar;

namespace QtDesignerPrivate {

class FormOverlay;

// How the widgets that are selected are laid out.
enum class LayoutKind { Horizontal, Vertical, Grid, Form, SplitterHorizontal, SplitterVertical };

// Where a widget dropped into a layout goes.
struct DropSlot {
    enum Kind { None, Box, Grid, Form } kind = None;
    QString layout;                         // the name of the layout
    int index = 0;                          // a box layout: the place among the items; a form layout: the row
    int row = 0, column = 0;                // a grid layout: the cell
    bool newRow = false, newColumn = false; // a grid layout: a row or column is made before the cell
    QRect indicator;                        // what to draw, in the coordinates of the form window
    bool isValid() const { return kind != None; }
};

// The mime type of widgets of the form that are dragged inside it: their names, one to a line.
inline constexpr const char *MoveMimeType = "application/x-ntdesigner-move";

// The mime type of a widget that is dragged out of the widget box: the class name as text.
inline constexpr const char *WidgetMimeType = "application/x-ntdesigner-widget";

// The mime type of an action that is dragged out of the Action Editor: its name as text.
inline constexpr const char *ActionMimeType = "application/x-ntdesigner-action";

// A connection of the form: the signal of the sender is connected to the slot of the receiver (names of widgets and
// signatures such as "clicked()" and "setText(QString)").
struct Connection {
    QString sender, signal, receiver, slot;
    bool operator==(const Connection &o) const {
        return sender == o.sender && signal == o.signal && receiver == o.receiver && slot == o.slot;
    }
};

// An action of the form as the Action Editor shows it.
struct ActionInfo {
    QString name, text, toolTip, shortcut, icon; // icon: the path of the file
    bool checkable = false;
};

// The settings of the form that are not widgets: the elements of the form file that Form Settings edits.
struct FormSettings {
    QString author, comment, exportMacro, pixmapFunction;
    bool layoutDefault = false; // the layoutdefault element: margin and spacing for the layouts that do not set them
    int margin = 0, spacing = 0;
    bool layoutFunction = false; // the layoutfunction element: functions that give them
    QString marginFunction, spacingFunction;
    QStringList includes;            // the include hints: a header name for a local one, <name> for a global one
    bool idBasedTranslation = false; // the idbasedtr attribute: translations are looked up by id
    bool connectSlotsByName = true;  // the connectslotsbyname attribute: false leaves out the call

    friend bool operator==(const FormSettings &a, const FormSettings &b) {
        return a.author == b.author && a.comment == b.comment && a.exportMacro == b.exportMacro &&
               a.pixmapFunction == b.pixmapFunction && a.layoutDefault == b.layoutDefault && a.margin == b.margin &&
               a.spacing == b.spacing && a.layoutFunction == b.layoutFunction && a.marginFunction == b.marginFunction &&
               a.spacingFunction == b.spacingFunction && a.includes == b.includes &&
               a.idBasedTranslation == b.idBasedTranslation && a.connectSlotsByName == b.connectSlotsByName;
    }
};

// A class that the form promotes: a class of the program that extends one of the editor's, declared in `header`.
struct PromotedClass {
    QString className, base, header;
    bool global = false; // the header is included with angle brackets
    int users = 0;       // the widgets of the form that are of the class
};

// An item of a QTreeWidget as the item editor has it: a text for each column, and the items below it.
struct TreeItemData {
    QStringList texts;
    QList<TreeItemData> children;
};

// A cell of a QTableWidget that has an item.
struct TableCell {
    int row = 0, column = 0;
    QString text;
};

// What the mouse does on the form: edit the widgets, drag connections between them, drag buddy lines from labels, or
// click the widgets in the order of the tab key.
enum class EditMode { Widgets, SignalsSlots, Buddies, TabOrder };

class FormWindow : public QDesignerFormWindowInterface {
    Q_OBJECT
public:
    explicit FormWindow(QWidget *parent = nullptr);
    ~FormWindow() override;

    QString fileName() const override { return m_fileName; }
    QString contents() const override;
    bool setContents(QIODevice *device, QString *errorMessage = nullptr) override;
    bool setContents(const QString &contents) override;
    bool isDirty() const override;
    void setDirty(bool dirty) override;
    void setFileName(const QString &fileName) override;
    QWidget *mainContainer() const override { return m_main; }
    QUndoStack *commandHistory() const override { return m_stack; }
    QList<QWidget *> selectedWidgets() const override { return m_selection; }
    QSize sizeHint() const override;

    // Saves to fileName(); returns false and sets the error text if the file cannot be written.
    bool save(QString *errorMessage = nullptr);
    bool saveAs(const QString &fileName, QString *errorMessage = nullptr);

    // The model.
    QtUiPrivate::DomNode *rootNode() const { return m_ui.get(); }
    QtUiPrivate::DomNode *nodeOf(const QWidget *widget) const { return m_nodeOf.value(widget); }
    QWidget *widgetOf(const QtUiPrivate::DomNode *node) const { return m_widgetOf.value(node); }
    QWidget *widgetNamed(const QString &name) const;
    QtUiPrivate::DomPtr sharedNode(const QtUiPrivate::DomNode *node) const;
    // The widget that holds `widget` in the form (the parent in the tree of the form, not in the QObject tree).
    QWidget *formParent(const QWidget *widget) const;
    // All the widgets of the form, parents before children.
    QList<QWidget *> formWidgets() const;
    QSet<QString> usedNames() const;
    // Whether a layout places the widget, so that its geometry is not its own.
    bool isLaidOut(const QWidget *widget) const;
    // Whether a widget can be dropped into the widget: a plain container without a layout.
    bool acceptsChildren(const QWidget *widget) const;
    // Whether the widget is of a class that holds other widgets by itself (a plain container), with or without a
    // layout.
    bool isContainerWidget(const QWidget *widget) const;
    // The innermost widget of the form at `pos` (in the coordinates of the form window), or null.
    QWidget *widgetAt(const QPoint &pos) const;
    // The same widget's rectangle in the coordinates of the form window.
    QRect formRect(const QWidget *widget) const;
    bool isMainContainer(const QWidget *w) const { return w == m_main; }

    // The selection.
    void setSelection(const QList<QWidget *> &widgets);
    QWidget *currentWidget() const { return m_selection.isEmpty() ? nullptr : m_selection.last(); }
    bool isSelected(const QWidget *widget) const { return m_selection.contains(const_cast<QWidget *>(widget)); }
    void selectWidget(QWidget *widget, bool select = true) override;
    void clearSelection(bool update = true) override;
    void selectAll();

    // Editing. Each is one undo command (or a macro).
    QWidget *insertWidget(const QString &className, QWidget *parent, const QPoint &pos);
    void deleteSelection();
    void cut();
    void copy();
    void paste();
    void raiseSelection();
    void lowerSelection();
    // Moves or resizes by a distance, as the keys do; moves in steps of the grid when `snap` is set.
    void moveSelection(const QPoint &delta, bool merge = true);
    void resizeSelection(const QSize &delta, bool merge = true);
    void setGeometries(const QList<QWidget *> &widgets, const QList<QRect> &geometries, bool merge = false);
    void setPropertyValue(const QList<QWidget *> &widgets, const QString &name, const QVariant &value);
    void resetProperty(const QList<QWidget *> &widgets, const QString &name);
    // Whether the property is written for the object: the form has an element for it.
    bool isPropertyChanged(const QObject *object, const QString &name) const;
    // Dynamic properties of a widget, the ones that the form stores with stdset="0": their names, and adding (or
    // changing the value of) one and removing one. A value is a bool, int, double, string or color.
    QStringList dynamicPropertyNames(const QObject *object) const;
    bool addDynamicProperty(QWidget *widget, const QString &name, const QVariant &value);
    void removeDynamicProperty(QWidget *widget, const QString &name);
    // The translation settings of a string property as the form has them: whether the string is translated (not
    // marked notr) and its comment for the translator.
    bool isTranslatable(const QObject *object, const QString &name) const;
    QString translationComment(const QObject *object, const QString &name) const;
    // Changes them; the property must have a value in the form (a string that is still the default has none yet).
    void setTranslation(QWidget *widget, const QString &name, bool translatable, const QString &comment);
    // The other attributes of the string of a property that the translator tools read: `extracomment` (the comment
    // for the translator) and `id` (the translation id). Setting one is one undo step; an empty value removes it.
    QString translationAttribute(const QObject *object, const QString &name, const QString &attribute) const;
    void setTranslationAttribute(QWidget *widget, const QString &name, const QString &attribute, const QString &value);

    QSize grid() const { return m_grid; }
    void setGrid(const QSize &grid);
    bool snapToGrid() const { return m_snap; }
    void setSnapToGrid(bool snap);
    bool gridVisible() const { return m_gridVisible; }
    void setGridVisible(bool visible);

    // Structural edits: laying out, breaking layouts, dropping into layouts and moving between containers. Each is
    // one undo step that swaps the whole tree of the form.
    bool canLayOut() const;
    void layOut(LayoutKind kind);
    bool canBreakLayout() const;
    void breakLayout();
    void adjustSelectionSize();
    bool canSimplifyGrid() const;
    void simplifyGrid();
    // The layout of a container as the property editor shows it (margins, spacing, stretch), by the names of the
    // elements of the form: leftMargin, topMargin, rightMargin, bottomMargin, spacing, horizontalSpacing,
    // verticalSpacing, stretch, rowstretch and columnstretch.
    void setLayoutProperty(QWidget *container, const QString &name, const QVariant &value);
    void resetLayoutProperty(QWidget *container, const QString &name);
    bool isLayoutPropertyChanged(const QWidget *container, const QString &name) const;
    // Where a drop at `pos` (in the coordinates of `container`) goes in the layout of the container.
    DropSlot dropSlotAt(QWidget *container, const QPoint &pos) const;
    QWidget *insertIntoLayout(const QString &className, const DropSlot &slot);
    // Moves widgets of the form into the container: into its layout at the slot, or by the rectangles (in the
    // coordinates of the container) if it has none.
    void moveWidgets(const QList<QWidget *> &widgets, QWidget *target, const QList<QRect> &rects, const DropSlot &slot);
    // Classes of custom widget plugins that hold other widgets (their isContainer()).
    static void setPluginContainerClasses(const QSet<QString> &classes);
    // The extension manager that the task menus of the widgets come from (one editor per program).
    static void setExtensionManager(QExtensionManager *manager);
    static QExtensionManager *extensionManager();
    // The class names that the widget box makes layouts and spacers of.
    static bool isLayoutClass(const QString &className);
    static bool isSpacerClass(const QString &className);
    void replaceUi(const QtUiPrivate::DomPtr &ui, const QStringList &selectedNames);
    // Deletes widgets, those in layouts as well: one step that swaps the tree.
    void deleteInModel(const QList<QWidget *> &widgets);
    void raiseOverlay();
    // Pages of a QTabWidget, QStackedWidget or QToolBox. pagesOwner() is the widget itself if it has pages, or the
    // parent of a page, or null. A page is inserted before the page at `index` (the end for -1) and becomes the
    // current one; the new page is returned, or null.
    QWidget *pagesOwner(QWidget *widget) const;
    int pageIndex(QWidget *page) const;
    QWidget *insertPage(QWidget *owner, int index = -1);
    void removePage(QWidget *owner, int index);
    void movePage(QWidget *owner, int from, int to);
    // The classes that a widget can be changed into ("Morph into"): those of its kind that the editor can make. The
    // properties that the new class does not have are dropped.
    QStringList morphTargets(const QWidget *widget) const;
    void morph(QWidget *widget, const QString &className);
    // Signals and slots: the connections that the form lists, and adding, changing and removing one (each is one
    // undo step). A connection whose widget is deleted goes with it. signalsOf() and slotsOf() list the signatures of
    // a widget; the ones that only QObject and QWidget declare are left out unless `inherited`.
    QList<Connection> connections() const;
    bool addConnection(const Connection &connection);
    void removeConnection(int index);
    static QStringList signalsOf(const QObject *object, bool inherited = false);
    static QStringList slotsOf(const QObject *object, bool inherited = false);
    // The signals and slots that the form declares for itself (the `slots` element, for the form's own class), as
    // signatures, and replacing them: one undo step. signalChoices() and slotChoices() list what a connection can use
    // on a widget: its own, and for the form's main widget the declared ones too.
    QStringList declaredSignals() const;
    QStringList declaredSlots() const;
    void setDeclared(const QStringList &signalList, const QStringList &slotList);
    QStringList signalChoices(const QObject *object, bool inherited = false) const;
    QStringList slotChoices(const QObject *object, bool inherited = false) const;
    // Asks for the declared signals and slots in a dialog; sets them if accepted.
    void editDeclared();
    // Buddies: the widget that the label gives the focus to (its name), empty for none.
    QString buddyOf(const QWidget *label) const;
    bool setBuddy(QWidget *label, const QString &buddyName);
    // The tab order: the names of the widgets in the order of the tab key. Without tab stops in the form it is the
    // order of the widgets that take the focus. setTabOrder() lists them all in the form.
    QStringList tabOrder() const;
    void setTabOrder(const QStringList &names);
    // Asks for the tab order in a list that can be reordered; sets it if accepted.
    void editTabOrder();
    // The edit mode. In the connection mode a drag from a widget to another asks for the signal and slot (see
    // connectWidgets()); in the buddy mode a drag from a label to a widget makes it the buddy; in the tab order mode
    // a click on a widget makes it the next one in the order (the first click starts the order at 1).
    EditMode editMode() const { return m_mode; }
    void setEditMode(EditMode mode);
    // Asks for a connection from `sender` to `receiver` in a dialog; adds it if accepted. Returns whether it did.
    bool connectWidgets(QWidget *sender, QWidget *receiver);
    // In the tab order mode: puts the widget at the next place of the order. `restartTabOrder()` makes the next click
    // the first one again.
    void tabOrderClick(QWidget *widget);
    int nextTabOrderPlace() const { return m_tabNext; }
    // The parts of a QMainWindow as the form has them: its menu bar, status bar and tool bars, and the menus of the
    // menu bar with their actions. Each is one undo step. Names of new things are free names made from the title.
    bool isMainWindow(const QWidget *widget) const;
    bool hasMenuBar(const QWidget *mainWindow) const;
    bool hasStatusBar(const QWidget *mainWindow) const;
    void setMenuBar(QWidget *mainWindow, bool present);
    void setStatusBar(QWidget *mainWindow, bool present);
    QWidget *addToolBar(QWidget *mainWindow, const QString &area = QStringLiteral("TopToolBarArea"));
    // Adds a dock widget with an empty widget in it, in the area (the name of a Qt::DockWidgetArea, such as
    // LeftDockWidgetArea).
    QWidget *addDockWidget(QWidget *mainWindow, const QString &area = QStringLiteral("LeftDockWidgetArea"));
    QObject *addMenu(QWidget *mainWindow, const QString &title);
    // Adds an action with the text to the menu with the name (a separator for an empty text).
    void addMenuAction(QWidget *mainWindow, const QString &menuName, const QString &text);
    // Actions of the form (the `action` elements) and where they are used. Each change is one undo step. addAction()
    // makes a free name from the text if the name is empty, and returns the name (empty if it fails); changeAction()
    // changes the action with the name, renaming it (and what uses it) if info.name is another; removeAction() takes
    // the action out of the form and out of the menus and tool bars that hold it. addActionTo() puts the action at the
    // end of a menu or tool bar (by the name of the widget).
    QStringList actionNames() const;
    ActionInfo actionInfo(const QString &name) const;
    QString addAction(const ActionInfo &info);
    bool changeAction(const QString &name, const ActionInfo &info);
    void removeAction(const QString &name);
    bool addActionTo(const QString &action, const QString &widgetName);
    void removeActionFrom(const QString &action, const QString &widgetName);
    QStringList actionUsers(const QString &name) const;
    // The resource files that the form lists (the `resources` element), as the locations written in the form, and
    // adding and removing one: one undo step each. resolveResource() turns a resource name such as ":/icons/new.png"
    // into the path of the file in one of those collections (relative locations are looked up next to the form file),
    // or an empty string.
    // The author, comment, layout defaults, pixmap function, export macro and include hints of the form; setting
    // them is one undo step.
    FormSettings formSettings() const;
    void setFormSettings(const FormSettings &settings);
    QStringList resourceFiles() const;
    bool addResourceFile(const QString &location);
    void removeResourceFile(const QString &location);
    QString resourceFilePath(const QString &location) const;
    QString resolveResource(const QString &resourceName) const;
    // Promoted widgets: a widget of a class that the editor knows becomes a widget of a class of the program, which
    // extends it and is declared in `header`; the form lists it in its custom widgets. Demoting gives the base class
    // back. The base class of a promoted widget is promotedBase(), empty for a widget that is not promoted.
    bool promote(QWidget *widget, const QString &className, const QString &header);
    void demote(QWidget *widget);
    // The promoted classes of the form, with how many widgets use each; adding one that no widget uses (a base the
    // editor can make, a new name) and removing one that is not used: one undo step each.
    QList<PromotedClass> promotedClassList() const;
    bool addPromotedClass(const QString &base, const QString &className, const QString &header, bool global = false);
    bool removePromotedClass(const QString &className);
    QString promotedBase(const QWidget *widget) const;
    // The items of a QComboBox or QListWidget as the form has them (their texts), and setting them: one undo step.
    // Other things that an item holds (icons, flags) are kept for the items that stay at the same place.
    bool hasItems(const QWidget *widget) const;
    QStringList items(const QWidget *widget) const;
    void setItems(QWidget *widget, const QStringList &texts);
    // The column headers (and for a table the row headers) of a QTreeWidget or QTableWidget, as the form has them.
    // The items of a QTreeWidget and the cells of a QTableWidget (their texts), and setting them: one undo step. The
    // other properties of an item (icons, tool tips) are kept for the items that stay at the same place.
    QList<TreeItemData> treeItems(const QWidget *widget) const;
    void setTreeItems(QWidget *widget, const QList<TreeItemData> &items);
    QList<TableCell> tableCells(const QWidget *widget) const;
    void setTableCells(QWidget *widget, const QList<TableCell> &cells);
    bool hasHeaders(const QWidget *widget, bool rows) const;
    QStringList headers(const QWidget *widget, bool rows) const;
    void setHeaders(QWidget *widget, bool rows, const QStringList &texts);
    // Edits the text of a widget (its text, or title for a group box) in a line edit over it, as a double click does.
    // Returns false if the widget has no text to edit.
    bool editText(QWidget *widget);
    // In-place editing of a menu bar: the title of the menu at pos, or a new menu after the last ("Type Here").
    bool editMenuTitle(QMenuBar *bar, const QPoint &pos);
    QRect typeHereRect(QMenuBar *bar) const;
    // The line edit of editText(), or null, for tests.
    QLineEdit *textEditor() const;
    QWidget *insertLayoutWidget(const QString &className, QWidget *parent, const QPoint &pos);

    // The form window as a window of its own, for the preview: the form built again from the saved text.
    QWidget *createPreview(QWidget *parent = nullptr) const;

    // Used by the undo commands.
    QWidget *attach(QtUiPrivate::DomNode *parentNode, int index, const QtUiPrivate::DomPtr &subtree);
    void detach(QtUiPrivate::DomNode *node);
    void applyGeometry(QWidget *widget, const QRect &rect);
    void applyProperty(QWidget *widget, const QString &name, const QVariant &value, const QtUiPrivate::DomPtr &element);
    void renameWidget(QWidget *widget, const QString &name);
    void noteStructureChanged();
    void notePropertyChanged(QObject *object, const QString &name);

signals:
    void editModeChanged(EditMode mode);
    // Widgets were added, removed, renamed or moved in the tree.
    void structureChanged();
    void propertyChanged(QObject *object, const QString &name);
    void windowModifiedChanged();

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    friend class FormOverlay;
    void rebuild();
    void registerWidgets(const QHash<const QtUiPrivate::DomNode *, QWidget *> &made);
    void forgetSubtree(const QtUiPrivate::DomNode &node);
    void rebuildWidgets(const QStringList &selectedNames);
    bool resolveLayoutTarget(LayoutKind kind, QWidget **container, QList<QWidget *> *group) const;
    // Runs `transform` on a copy of the tree; if it returns true (and fills in what to select), the copy replaces
    // the tree, as one undo step.
    void pushModelEdit(const QString &text,
                       const std::function<bool(QtUiPrivate::DomNode &top, QStringList &selection)> &transform);
    QHash<QString, QString> promotedClasses() const;
    void fitToMain();
    void updateModified();
    QList<QWidget *> topLevelSelection() const;

    QString m_fileName;
    QtUiPrivate::DomPtr m_ui;
    QWidget *m_main = nullptr;
    FormOverlay *m_overlay = nullptr;
    QUndoStack *m_stack = nullptr;
    QHash<const QWidget *, QtUiPrivate::DomNode *> m_nodeOf;
    QHash<const QtUiPrivate::DomNode *, QWidget *> m_widgetOf;
    QList<QWidget *> m_selection;
    QSize m_grid{10, 10};
    bool m_snap = true;
    bool m_gridVisible = true;
    EditMode m_mode = EditMode::Widgets;
    int m_tabNext = 0; // the place that the next click of the tab order mode sets
};

QString classNameOf(const QtUiPrivate::DomNode &widgetNode);

} // namespace QtDesignerPrivate
