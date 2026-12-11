// MIT License - see LICENSE
#pragma once

// The Action Editor: the actions of the form as a table, with buttons to make, change and delete one, and to put one
// in a menu or tool bar.

#include "formwindow_p.h"

#include <QtCore/qpointer.h>
#include <QtWidgets/qwidget.h>

class QTableWidget;
class QPushButton;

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

    QTableWidget *m_table;
    QPushButton *m_addButton;
    QPushButton *m_changeButton;
    QPushButton *m_removeButton;
    QPushButton *m_useButton;
    QPointer<FormWindow> m_form;
    QPoint m_press;
};

} // namespace QtDesignerPrivate
