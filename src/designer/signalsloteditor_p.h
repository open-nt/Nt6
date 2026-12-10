// MIT License - see LICENSE
#pragma once

// The Signal/Slot Editor: the connections of the form as a table, with buttons to add, change and delete one.

#include "formwindow_p.h"

#include <QtCore/qpointer.h>
#include <QtWidgets/qwidget.h>

class QTableWidget;
class QPushButton;

namespace QtDesignerPrivate {

class SignalSlotEditor : public QWidget {
    Q_OBJECT
public:
    explicit SignalSlotEditor(QWidget *parent = nullptr);
    void setFormWindow(FormWindow *form);
    // The table, for tests.
    QTableWidget *table() const { return m_table; }
    // Asks for a connection of the form in a dialog; the connection is the initial one, and is set if accepted.
    static bool editConnection(QWidget *parent, FormWindow *form, Connection *connection);

private:
    void rebuild();
    void add();
    void change();
    void remove();
    void updateButtons();

    QTableWidget *m_table;
    QPushButton *m_addButton;
    QPushButton *m_changeButton;
    QPushButton *m_removeButton;
    QPushButton *m_slotsButton;
    QPointer<FormWindow> m_form;
};

} // namespace QtDesignerPrivate
