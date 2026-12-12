// MIT License - see LICENSE
#include "actioneditor_p.h"

#include "formwindow_p.h"
#include "widgetbox_p.h"

#include <QtCore/qmimedata.h>
#include <QtGui/qaction.h>
#include <QtGui/qdrag.h>
#include <QtGui/qevent.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qcheckbox.h>
#include <QtWidgets/qdialog.h>
#include <QtWidgets/qdialogbuttonbox.h>
#include <QtWidgets/qfiledialog.h>
#include <QtWidgets/qformlayout.h>
#include <QtWidgets/qheaderview.h>
#include <QtWidgets/qinputdialog.h>
#include <QtWidgets/qkeysequenceedit.h>
#include <QtWidgets/qlineedit.h>
#include <QtWidgets/qmenu.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qtablewidget.h>
#include <QtWidgets/qtoolbar.h>

namespace QtDesignerPrivate {

ActionEditor::ActionEditor(QWidget *parent) : QWidget(parent), m_table(new QTableWidget(0, 4, this)) {
    m_table->setHorizontalHeaderLabels({tr("Name"), tr("Text"), tr("Shortcut"), tr("Used In")});
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->verticalHeader()->hide();
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_addButton = new QPushButton(tr("New..."), this);
    m_changeButton = new QPushButton(tr("Edit..."), this);
    m_removeButton = new QPushButton(tr("Delete"), this);
    m_useButton = new QPushButton(tr("Add to..."), this);
    m_addButton->setIcon(QtDesignerPrivate::drawnDesignerIcon(QStringLiteral("Action_New")));
    m_addButton->setIconSize(QSize(20, 20));
    m_changeButton->setIcon(QtDesignerPrivate::drawnDesignerIcon(QStringLiteral("Action_Edit")));
    m_changeButton->setIconSize(QSize(20, 20));
    m_removeButton->setIcon(QtDesignerPrivate::drawnDesignerIcon(QStringLiteral("Action_Delete")));
    m_removeButton->setIconSize(QSize(20, 20));
    m_useButton->setIcon(QtDesignerPrivate::drawnDesignerIcon(QStringLiteral("Action_AddTo")));
    m_useButton->setIconSize(QSize(20, 20));
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(m_addButton);
    buttons->addWidget(m_changeButton);
    buttons->addWidget(m_removeButton);
    buttons->addWidget(m_useButton);
    buttons->addStretch();
    auto *layout = new QVBoxLayout(this);
    // The buttons get room around and between them.
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(6);
    buttons->setSpacing(8);
    layout->addLayout(buttons);
    layout->addWidget(m_table);
    m_table->viewport()->installEventFilter(this); // a drag of a row onto a menu or a tool bar of the form
    connect(m_addButton, &QPushButton::clicked, this, &ActionEditor::add);
    connect(m_changeButton, &QPushButton::clicked, this, &ActionEditor::change);
    connect(m_removeButton, &QPushButton::clicked, this, &ActionEditor::remove);
    connect(m_useButton, &QPushButton::clicked, this, &ActionEditor::addToWidget);
    connect(m_table, &QTableWidget::itemSelectionChanged, this, &ActionEditor::updateButtons);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this] { change(); });
    updateButtons();
}

bool ActionEditor::eventFilter(QObject *watched, QEvent *event) {
    if (watched != m_table->viewport())
        return QWidget::eventFilter(watched, event);
    if (event->type() == QEvent::MouseButtonPress) {
        m_press = static_cast<QMouseEvent *>(event)->position().toPoint();
    } else if (event->type() == QEvent::MouseMove) {
        auto *e = static_cast<QMouseEvent *>(event);
        if ((e->buttons() & Qt::LeftButton) &&
            (e->position().toPoint() - m_press).manhattanLength() >= QApplication::startDragDistance()) {
            const QString name = currentName();
            if (!name.isEmpty()) {
                auto *mime = new QMimeData;
                mime->setData(QLatin1String(ActionMimeType), name.toUtf8());
                auto *drag = new QDrag(this);
                drag->setMimeData(mime);
                drag->exec(Qt::CopyAction);
                return true;
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void ActionEditor::setFormWindow(FormWindow *form) {
    if (m_form)
        disconnect(m_form, nullptr, this, nullptr);
    m_form = form;
    if (form) {
        connect(form, &FormWindow::structureChanged, this, &ActionEditor::rebuild);
        connect(form, &QObject::destroyed, this, [this] { m_table->setRowCount(0); });
    }
    rebuild();
}

void ActionEditor::rebuild() {
    const QString current = currentName();
    m_table->setRowCount(0);
    if (m_form) {
        const QStringList names = m_form->actionNames();
        m_table->setRowCount(int(names.size()));
        for (int i = 0; i < names.size(); ++i) {
            const ActionInfo a = m_form->actionInfo(names.at(i));
            const QString texts[] = {a.name, a.text, a.shortcut, m_form->actionUsers(a.name).join(QLatin1String(", "))};
            for (int col = 0; col < 4; ++col)
                m_table->setItem(i, col, new QTableWidgetItem(texts[col]));
            if (a.name == current)
                m_table->selectRow(i);
        }
    }
    updateButtons();
}

QString ActionEditor::currentName() const {
    const int row = m_table->currentRow();
    return row >= 0 && m_table->item(row, 0) ? m_table->item(row, 0)->text() : QString();
}

void ActionEditor::updateButtons() {
    const bool any = m_form && !currentName().isEmpty();
    m_addButton->setEnabled(m_form != nullptr);
    m_changeButton->setEnabled(any);
    m_removeButton->setEnabled(any);
    m_useButton->setEnabled(any);
}

bool ActionEditor::editAction(QWidget *parent, ActionInfo *info) {
    QDialog dialog(parent);
    dialog.setWindowTitle(tr("Edit Action"));
    auto *name = new QLineEdit(info->name, &dialog);
    auto *text = new QLineEdit(info->text, &dialog);
    auto *tip = new QLineEdit(info->toolTip, &dialog);
    auto *shortcut = new QKeySequenceEdit(QKeySequence(info->shortcut), &dialog);
    auto *icon = new QLineEdit(info->icon, &dialog);
    auto *browse = new QPushButton(tr("..."), &dialog);
    auto *checkable = new QCheckBox(tr("Checkable"), &dialog);
    checkable->setChecked(info->checkable);
    connect(browse, &QPushButton::clicked, &dialog, [&dialog, icon] {
        const QString f = QFileDialog::getOpenFileName(&dialog, tr("Choose an Icon"), icon->text(),
                                                       tr("Images (*.png *.svg *.jpg *.bmp *.xpm);;All files (*)"));
        if (!f.isEmpty())
            icon->setText(f);
    });
    auto *iconRow = new QHBoxLayout;
    iconRow->addWidget(icon);
    iconRow->addWidget(browse);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    auto *layout = new QFormLayout(&dialog);
    layout->addRow(tr("Name:"), name);
    layout->addRow(tr("Text:"), text);
    layout->addRow(tr("Tool tip:"), tip);
    layout->addRow(tr("Shortcut:"), shortcut);
    layout->addRow(tr("Icon:"), iconRow);
    layout->addRow(checkable);
    layout->addRow(buttons);
    if (dialog.exec() != QDialog::Accepted)
        return false;
    info->name = name->text().trimmed();
    info->text = text->text();
    info->toolTip = tip->text();
    info->shortcut = shortcut->keySequence().toString();
    info->icon = icon->text().trimmed();
    info->checkable = checkable->isChecked();
    return true;
}

void ActionEditor::add() {
    ActionInfo info;
    info.text = tr("New Action");
    if (m_form && editAction(this, &info))
        m_form->addAction(info);
}

void ActionEditor::change() {
    const QString name = currentName();
    if (!m_form || name.isEmpty())
        return;
    ActionInfo info = m_form->actionInfo(name);
    if (editAction(this, &info))
        m_form->changeAction(name, info);
}

void ActionEditor::remove() {
    const QString name = currentName();
    if (m_form && !name.isEmpty())
        m_form->removeAction(name);
}

void ActionEditor::addToWidget() {
    const QString name = currentName();
    if (!m_form || name.isEmpty())
        return;
    QStringList targets;
    for (const QWidget *w : m_form->formWidgets())
        if ((qobject_cast<const QMenu *>(w) || qobject_cast<const QToolBar *>(w)) &&
            !m_form->actionUsers(name).contains(w->objectName()))
            targets << w->objectName();
    if (targets.isEmpty())
        return;
    bool ok = false;
    const QString target =
        QInputDialog::getItem(this, tr("Add Action"), tr("Menu or tool bar:"), targets, 0, false, &ok);
    if (ok)
        m_form->addActionTo(name, target);
}

} // namespace QtDesignerPrivate

#include "moc_actioneditor_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
