// MIT License - see LICENSE
#pragma once

// The property editor: a two column tree of the properties of the current widget, grouped by the class that declares
// them, with the changed ones in bold. A change goes to the form window as an undo command.

#include <QtCore/qpointer.h>
#include <QtWidgets/qwidget.h>

class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;

namespace QtDesignerPrivate {

class FormWindow;

class PropertyEditor : public QWidget {
    Q_OBJECT
public:
    explicit PropertyEditor(QWidget *parent = nullptr);
    void setFormWindow(FormWindow *form);
    // The tree and the row of a property, for tests.
    QTreeWidget *tree() const { return m_tree; }
    QTreeWidgetItem *itemFor(const QString &property) const { return m_items.value(property); }
    // Sets a property of the current widgets as an edit of the value cell would, for tests.
    void editValue(const QString &property, const QVariant &value);

private:
    void rebuild();
    void updateItem(const QString &property);
    void fill(QTreeWidgetItem *item, const QVariant &value, const QMetaProperty &meta, bool editable);
    void itemChanged(QTreeWidgetItem *item, int column);
    void openDialog(QTreeWidgetItem *item, int column);
    void contextMenu(const QPoint &pos);
    void applyFilter(const QString &text);

    QLineEdit *m_filter;
    QTreeWidget *m_tree;
    QPointer<FormWindow> m_form;
    QHash<QString, QTreeWidgetItem *> m_items;
    bool m_updating = false;
};

} // namespace QtDesignerPrivate
