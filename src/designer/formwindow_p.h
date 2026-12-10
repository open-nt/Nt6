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

#include <memory>

class QUndoStack;

namespace QtDesignerPrivate {

class FormOverlay;

// The mime type of a widget that is dragged out of the widget box: the class name as text.
inline constexpr const char *WidgetMimeType = "application/x-ntdesigner-widget";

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

    QSize grid() const { return m_grid; }
    void setGrid(const QSize &grid);
    bool snapToGrid() const { return m_snap; }
    void setSnapToGrid(bool snap);
    bool gridVisible() const { return m_gridVisible; }
    void setGridVisible(bool visible);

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
};

QString classNameOf(const QtUiPrivate::DomNode &widgetNode);

} // namespace QtDesignerPrivate
