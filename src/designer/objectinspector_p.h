// MIT License - see LICENSE
#pragma once

// The object inspector: the widgets of the form as a tree, with their classes, in step with the selection.

#include <QtCore/qpointer.h>
#include <QtWidgets/qwidget.h>

class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;

namespace QtDesignerPrivate {

class FormWindow;

class ObjectInspector : public QWidget {
    Q_OBJECT
public:
    explicit ObjectInspector(QWidget *parent = nullptr);
    void setFormWindow(FormWindow *form);
    // The number of objects listed, for tests.
    int objectCount() const;

private:
    void rebuild();
    void syncSelection();
    void itemSelectionChanged();
    QLineEdit *m_filter;
    QTreeWidget *m_tree;
    QPointer<FormWindow> m_form;
    bool m_updating = false;
};

} // namespace QtDesignerPrivate
