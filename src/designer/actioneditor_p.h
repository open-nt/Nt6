// MIT License - see LICENSE
#pragma once

// The Action Editor: the actions of the form as a table, with buttons to make, change and delete one, and to put one
// in a menu or tool bar.

#include "formwindow_p.h"

#include <QtCore/qpointer.h>
#include <QtWidgets/qwidget.h>

class QTableWidget;
class QToolButton;
class QLineEdit;

namespace QtDesignerPrivate {

class ActionEditor : public QWidget {
    Q_OBJECT
public:
    explicit ActionEditor(QWidget *parent = nullptr);
    void setFormWindow(FormWindow *form);
    // The table, for tests.
    QTableWidget *table() const { return m_table; }
    // Asks for the settings of an action in a dialog; `info` is the initial one and is set if accepted.
    static bool editAction(QWidget *parent, ActionInfo *info);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void rebuild();
    void add();
    void change();
    void remove();
    void addToWidget();
    QString currentName() const;
    void updateButtons();
    void applyFilter();

    QTableWidget *m_table;
    QToolButton *m_addButton;
    QToolButton *m_changeButton;
    QToolButton *m_removeButton;
    QToolButton *m_useButton;
    QLineEdit *m_filter;
    QPointer<FormWindow> m_form;
    QPoint m_press;
};

} // namespace QtDesignerPrivate
