// MIT License - see LICENSE
#include "objectinspector_p.h"

#include "formwindow_p.h"
#include "widgetbox_p.h"

#include <QtCore/qset.h>
#include <QtGui/qcolor.h>
#include <QtWidgets/qlineedit.h>
#include <functional>
#include <QtWidgets/qtreewidget.h>
#include <QtWidgets/qboxlayout.h>

using namespace QtUiPrivate;

namespace QtDesignerPrivate {

namespace {
constexpr int NameRole = Qt::UserRole;
constexpr int LayoutRole = Qt::UserRole + 1;
} // namespace

ObjectInspector::ObjectInspector(QWidget *parent)
    : QWidget(parent), m_filter(new QLineEdit(this)), m_tree(new QTreeWidget(this)) {
    m_filter->setPlaceholderText(tr("Filter"));
    m_filter->setClearButtonEnabled(true);
    m_tree->setColumnCount(2);
    m_tree->setHeaderLabels({tr("Object"), tr("Class")});
    m_tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_tree->setRootIsDecorated(true);
    m_tree->setUniformRowHeights(true);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_filter);
    layout->addWidget(m_tree);
    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, &ObjectInspector::itemSelectionChanged);
    connect(m_filter, &QLineEdit::textChanged, this, [this](const QString &text) {
        QTreeWidgetItemIterator it(m_tree);
        while (*it) {
            (*it)->setHidden(!text.isEmpty() && !(*it)->text(0).contains(text, Qt::CaseInsensitive) &&
                             !(*it)->text(1).contains(text, Qt::CaseInsensitive));
            ++it;
        }
    });
}

void ObjectInspector::setFormWindow(FormWindow *form) {
    if (m_form)
        disconnect(m_form, nullptr, this, nullptr);
    m_form = form;
    if (form) {
        connect(form, &FormWindow::structureChanged, this, &ObjectInspector::rebuild);
        connect(form, &FormWindow::selectionChanged, this, &ObjectInspector::syncSelection);
        connect(form, &QObject::destroyed, this, [this] { m_tree->clear(); });
    }
    rebuild();
}

int ObjectInspector::objectCount() const {
    int n = 0;
    QTreeWidgetItemIterator it(m_tree);
    while (*it) {
        ++n;
        ++it;
    }
    return n;
}

void ObjectInspector::rebuild() {
    const bool was = m_updating;
    m_updating = true;
    m_tree->clear();
    if (m_form && m_form->mainContainer()) {
        std::function<void(const DomNode &, QTreeWidgetItem *)> walk = [&](const DomNode &n, QTreeWidgetItem *parent) {
            QTreeWidgetItem *here = parent;
            if (n.tag == QLatin1String("widget")) {
                here = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_tree);
                here->setText(0, n.attribute(QStringLiteral("name")));
                here->setText(1, n.attribute(QStringLiteral("class")));
                here->setData(0, NameRole, n.attribute(QStringLiteral("name")));
                here->setExpanded(true);
                // A container that holds widgets without a layout: they stay where they are when it is resized.
                static const QSet<QString> containers{QStringLiteral("QWidget"), QStringLiteral("QFrame"),
                                                      QStringLiteral("QGroupBox"), QStringLiteral("QDialog")};
                if (containers.contains(n.attribute(QStringLiteral("class"))) &&
                    n.child(QStringLiteral("layout")) == nullptr &&
                    !n.childrenNamed(QStringLiteral("widget")).isEmpty()) {
                    // As in Qt Designer: a small icon beside the name.
                    here->setIcon(0, QtDesignerPrivate::drawnDesignerIcon(QStringLiteral("Status_NoLayout")));
                    here->setToolTip(0, tr("This container has no layout"));
                    here->setToolTip(1, tr("This container has no layout"));
                }
            } else if (n.tag == QLatin1String("layout") || n.tag == QLatin1String("spacer")) {
                here = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_tree);
                here->setText(0, n.attribute(QStringLiteral("name")));
                here->setText(1, n.tag == QLatin1String("spacer") ? QStringLiteral("Spacer")
                                                                  : n.attribute(QStringLiteral("class")));
                // Selecting a layout selects the widget that has it.
                QTreeWidgetItem *owner = parent;
                while (owner && owner->data(0, LayoutRole).toBool())
                    owner = owner->parent();
                here->setData(0, NameRole, owner ? owner->data(0, NameRole) : QVariant());
                here->setData(0, LayoutRole, true);
            }
            for (const auto &c : n.children)
                walk(*c, here);
        };
        if (const DomNode *top = m_form->rootNode()->child(QStringLiteral("widget")))
            walk(*top, nullptr);
    }
    m_tree->expandAll();
    m_tree->resizeColumnToContents(0);
    m_updating = was;
    syncSelection();
}

void ObjectInspector::syncSelection() {
    if (m_updating)
        return;
    m_updating = true;
    m_tree->clearSelection();
    if (m_form)
        for (QWidget *w : m_form->selectedWidgets()) {
            QTreeWidgetItemIterator it(m_tree);
            while (*it) {
                if (!(*it)->data(0, LayoutRole).toBool() && (*it)->data(0, NameRole).toString() == w->objectName()) {
                    (*it)->setSelected(true);
                    break;
                }
                ++it;
            }
        }
    m_updating = false;
}

void ObjectInspector::itemSelectionChanged() {
    if (m_updating || !m_form)
        return;
    m_updating = true;
    QList<QWidget *> picked;
    for (QTreeWidgetItem *item : m_tree->selectedItems())
        if (QWidget *w = m_form->widgetNamed(item->data(0, NameRole).toString()))
            picked << w;
    m_form->setSelection(picked);
    m_updating = false;
}

} // namespace QtDesignerPrivate

#include "moc_objectinspector_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
