// MIT License - see LICENSE
#include "signalsloteditor_p.h"

#include "widgetbox_p.h"

#include <QtCore/qmetaobject.h>
#include <QtGui/qaction.h>
#include <QtGui/qundostack.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qcheckbox.h>
#include <QtWidgets/qcombobox.h>
#include <QtWidgets/qdialog.h>
#include <QtWidgets/qdialogbuttonbox.h>
#include <QtWidgets/qformlayout.h>
#include <QtWidgets/qheaderview.h>
#include <QtWidgets/qmenu.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qtablewidget.h>
#include <QtWidgets/qtoolbutton.h>

#include <tuple>

namespace QtDesignerPrivate {

SignalSlotEditor::SignalSlotEditor(QWidget *parent) : QWidget(parent) {
    m_table = new QTableWidget(0, 4, this);
    m_table->setHorizontalHeaderLabels({tr("Sender"), tr("Signal"), tr("Receiver"), tr("Slot")});
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    // As in Qt Designer: a plus and a minus. A double click changes a connection, a context menu has the rest.
    m_addButton = new QToolButton(this);
    m_removeButton = new QToolButton(this);
    const std::tuple<QToolButton *, const char *, QString> icons[] = {{m_addButton, "Action_Plus", tr("Add")},
                                                                      {m_removeButton, "Action_Minus", tr("Delete")}};
    for (const auto &[button, icon, toolTip] : icons) {
        button->setIcon(QtDesignerPrivate::drawnDesignerIcon(QLatin1String(icon)));
        button->setIconSize(QSize(24, 24));
        button->setToolTip(toolTip);
        button->setAutoRaise(true);
    }
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(m_addButton);
    buttons->addWidget(m_removeButton);
    buttons->addStretch();
    auto *layout = new QVBoxLayout(this);
    // The buttons get room around and between them.
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(6);
    buttons->setSpacing(6);
    layout->addLayout(buttons);
    layout->addWidget(m_table);
    connect(m_addButton, &QToolButton::clicked, this, &SignalSlotEditor::add);
    connect(m_removeButton, &QToolButton::clicked, this, &SignalSlotEditor::remove);
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_table, &QTableWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        QMenu menu(this);
        QAction *change = menu.addAction(tr("Change..."));
        change->setEnabled(m_table->currentRow() >= 0);
        QAction *editSlots = menu.addAction(tr("Slots..."));
        editSlots->setEnabled(m_form != nullptr);
        QAction *chosen = menu.exec(m_table->viewport()->mapToGlobal(pos));
        if (chosen == change)
            this->change();
        else if (chosen == editSlots && m_form)
            m_form->editDeclared();
    });
    connect(m_table, &QTableWidget::itemSelectionChanged, this, &SignalSlotEditor::updateButtons);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this] { change(); });
    updateButtons();
}

void SignalSlotEditor::setFormWindow(FormWindow *form) {
    if (m_form)
        disconnect(m_form, nullptr, this, nullptr);
    m_form = form;
    if (form) {
        connect(form, &FormWindow::structureChanged, this, &SignalSlotEditor::rebuild);
        connect(form, &QObject::destroyed, this, [this] { m_table->setRowCount(0); });
    }
    rebuild();
}

void SignalSlotEditor::rebuild() {
    const int current = m_table->currentRow();
    m_table->setRowCount(0);
    if (m_form) {
        const QList<Connection> list = m_form->connections();
        m_table->setRowCount(int(list.size()));
        for (int i = 0; i < list.size(); ++i) {
            const Connection &c = list.at(i);
            const QString texts[] = {c.sender, c.signal, c.receiver, c.slot};
            for (int col = 0; col < 4; ++col)
                m_table->setItem(i, col, new QTableWidgetItem(texts[col]));
        }
        if (current >= 0 && current < list.size())
            m_table->selectRow(current);
    }
    updateButtons();
}

void SignalSlotEditor::updateButtons() {
    m_addButton->setEnabled(m_form != nullptr);
    const bool any = m_form && m_table->currentRow() >= 0;
    m_removeButton->setEnabled(any);
}

bool SignalSlotEditor::editConnection(QWidget *parent, FormWindow *form, Connection *connection) {
    QDialog dialog(parent);
    dialog.setWindowTitle(tr("Configure Connection"));
    auto *sender = new QComboBox(&dialog);
    auto *signal = new QComboBox(&dialog);
    auto *receiver = new QComboBox(&dialog);
    auto *slot = new QComboBox(&dialog);
    auto *inherited = new QCheckBox(tr("Show signals and slots inherited from QWidget"), &dialog);
    QStringList names;
    for (const QWidget *w : form->formWidgets())
        names << w->objectName();
    sender->addItems(names);
    receiver->addItems(names);
    auto fill = [&] {
        const QString s = signal->currentText(), t = slot->currentText();
        signal->clear();
        slot->clear();
        signal->addItems(form->signalChoices(form->widgetNamed(sender->currentText()), inherited->isChecked()));
        slot->addItems(form->slotChoices(form->widgetNamed(receiver->currentText()), inherited->isChecked()));
        if (int i = int(signal->findText(s)); i >= 0)
            signal->setCurrentIndex(i);
        if (int i = int(slot->findText(t)); i >= 0)
            slot->setCurrentIndex(i);
    };
    sender->setCurrentIndex(qMax(0, int(sender->findText(connection->sender))));
    receiver->setCurrentIndex(qMax(0, int(receiver->findText(connection->receiver))));
    fill();
    if (int i = int(signal->findText(connection->signal)); i >= 0)
        signal->setCurrentIndex(i);
    if (int i = int(slot->findText(connection->slot)); i >= 0)
        slot->setCurrentIndex(i);
    connect(sender, &QComboBox::currentTextChanged, &dialog, fill);
    connect(receiver, &QComboBox::currentTextChanged, &dialog, fill);
    connect(inherited, &QCheckBox::toggled, &dialog, fill);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    auto *layout = new QFormLayout(&dialog);
    layout->addRow(tr("Sender:"), sender);
    layout->addRow(tr("Signal:"), signal);
    layout->addRow(tr("Receiver:"), receiver);
    layout->addRow(tr("Slot:"), slot);
    layout->addRow(inherited);
    layout->addRow(buttons);
    if (dialog.exec() != QDialog::Accepted)
        return false;
    *connection = {sender->currentText(), signal->currentText(), receiver->currentText(), slot->currentText()};
    return true;
}

void SignalSlotEditor::add() {
    if (!m_form)
        return;
    Connection c;
    if (editConnection(this, m_form, &c))
        m_form->addConnection(c);
}

void SignalSlotEditor::change() {
    const int row = m_table->currentRow();
    if (!m_form || row < 0 || row >= m_form->connections().size())
        return;
    Connection c = m_form->connections().at(row);
    const Connection before = c;
    if (!editConnection(this, m_form, &c) || c == before)
        return;
    m_form->commandHistory()->beginMacro(tr("Change Connection"));
    m_form->removeConnection(row);
    m_form->addConnection(c);
    m_form->commandHistory()->endMacro();
}

void SignalSlotEditor::remove() {
    const int row = m_table->currentRow();
    if (m_form && row >= 0)
        m_form->removeConnection(row);
}

} // namespace QtDesignerPrivate

#include "moc_signalsloteditor_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
