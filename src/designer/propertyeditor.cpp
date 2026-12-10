// MIT License - see LICENSE
#include "propertyeditor_p.h"

#include "formwindow_p.h"
#include "propertysheet_p.h"

#include <QtCore/qtimer.h>
#include <QtGui/qpalette.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qcombobox.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qformlayout.h>
#include <QtWidgets/qgridlayout.h>
#include <QtWidgets/qheaderview.h>
#include <QtWidgets/qlineedit.h>
#include <QtWidgets/qmenu.h>
#include <QtWidgets/qsizepolicy.h>
#include <QtWidgets/qstyleditemdelegate.h>
#include <QtWidgets/qtreewidget.h>
#include <QtWidgets/qboxlayout.h>

namespace QtDesignerPrivate {

namespace {

enum Roles {
    PropertyRole = Qt::UserRole,      // the name of the property the row belongs to
    KindRole = Qt::UserRole + 1,      // Kind
    ComponentRole = Qt::UserRole + 2, // which part of a composite value a child row is
    ValueRole = Qt::UserRole + 3,     // the number of an enumeration row
    KeysRole = Qt::UserRole + 4,      // the keys of an enumeration row
    ValuesRole = Qt::UserRole + 5     // their values
};

enum Kind { Group, Plain, Bool, Enum, Flags, FlagBit, Size, Point, Rect, Policy, PolicyPart, Part, ReadOnly };

const char *const policyNames[] = {"Fixed",     "Minimum", "Maximum", "Preferred", "MinimumExpanding",
                                   "Expanding", "Ignored"};
const int policyValues[] = {QSizePolicy::Fixed,     QSizePolicy::Minimum,          QSizePolicy::Maximum,
                            QSizePolicy::Preferred, QSizePolicy::MinimumExpanding, QSizePolicy::Expanding,
                            QSizePolicy::Ignored};

QString policyText(int v) {
    for (size_t i = 0; i < std::size(policyValues); ++i)
        if (policyValues[i] == v)
            return QString::fromLatin1(policyNames[i]);
    return QString::number(v);
}

// An enumeration row picks from a list.
class PropertyDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &option,
                          const QModelIndex &index) const override {
        if (index.data(KindRole).toInt() == Enum || index.data(KindRole).toInt() == PolicyPart) {
            auto *box = new QComboBox(parent);
            const QStringList keys = index.data(KeysRole).toStringList();
            const QList<QVariant> values = index.data(ValuesRole).toList();
            for (int i = 0; i < keys.size(); ++i)
                box->addItem(keys.at(i), values.at(i));
            return box;
        }
        return QStyledItemDelegate::createEditor(parent, option, index);
    }
    void setEditorData(QWidget *editor, const QModelIndex &index) const override {
        if (auto *box = qobject_cast<QComboBox *>(editor)) {
            box->setCurrentIndex(box->findData(index.data(ValueRole)));
            return;
        }
        QStyledItemDelegate::setEditorData(editor, index);
    }
    void setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const override {
        if (auto *box = qobject_cast<QComboBox *>(editor)) {
            model->setData(index, box->currentData(), ValueRole);
            return;
        }
        QStyledItemDelegate::setModelData(editor, model, index);
    }
};

QList<QVariant> variantList(const QList<int> &values) {
    QList<QVariant> out;
    for (int v : values)
        out << v;
    return out;
}

} // namespace

PropertyEditor::PropertyEditor(QWidget *parent)
    : QWidget(parent), m_filter(new QLineEdit(this)), m_tree(new QTreeWidget(this)) {
    m_filter->setPlaceholderText(tr("Filter"));
    m_filter->setClearButtonEnabled(true);
    m_tree->setColumnCount(2);
    m_tree->setHeaderLabels({tr("Property"), tr("Value")});
    m_tree->setAlternatingRowColors(true);
    m_tree->setItemDelegate(new PropertyDelegate(m_tree));
    m_tree->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed |
                            QAbstractItemView::SelectedClicked | QAbstractItemView::CurrentChanged);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tree->header()->setStretchLastSection(true);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Interactive);
    m_tree->setColumnWidth(0, 150);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_filter);
    layout->addWidget(m_tree);
    connect(m_tree, &QTreeWidget::itemChanged, this, &PropertyEditor::itemChanged);
    connect(m_tree, &QWidget::customContextMenuRequested, this, &PropertyEditor::contextMenu);
    connect(m_filter, &QLineEdit::textChanged, this, &PropertyEditor::applyFilter);
}

void PropertyEditor::setFormWindow(FormWindow *form) {
    if (m_form)
        disconnect(m_form, nullptr, this, nullptr);
    m_form = form;
    if (form) {
        connect(form, &FormWindow::selectionChanged, this, &PropertyEditor::rebuild);
        connect(form, &FormWindow::propertyChanged, this, [this](QObject *object, const QString &name) {
            if (m_form && object == m_form->currentWidget())
                updateItem(name);
        });
        connect(form, &QObject::destroyed, this, [this] {
            m_tree->clear();
            m_items.clear();
        });
    }
    rebuild();
}

void PropertyEditor::fill(QTreeWidgetItem *item, const QVariant &value, const QMetaProperty &meta, bool editable) {
    item->takeChildren();
    qDeleteAll(item->takeChildren());
    item->setData(1, Qt::CheckStateRole, QVariant());
    Qt::ItemFlags flags = Qt::ItemIsEnabled | Qt::ItemIsSelectable;
    const int type = meta.metaType().id();
    auto child = [&](const QString &label, Kind kind, int component) {
        auto *c = new QTreeWidgetItem(item);
        c->setText(0, label);
        c->setData(0, PropertyRole, item->data(0, PropertyRole));
        c->setData(0, KindRole, kind);
        c->setData(0, ComponentRole, component);
        c->setFlags(editable ? flags | Qt::ItemIsEditable : Qt::ItemIsEnabled);
        return c;
    };
    if (!editable) {
        item->setData(0, KindRole, ReadOnly);
        item->setText(1, value.canConvert<QString>() && !value.toString().isEmpty()
                             ? value.toString()
                             : QStringLiteral("[%1]").arg(QString::fromLatin1(meta.typeName())));
        item->setFlags(Qt::ItemIsEnabled);
        item->setForeground(1, QApplication::palette().color(QPalette::Disabled, QPalette::Text));
        return;
    }
    if (meta.isFlagType()) {
        item->setData(0, KindRole, Flags);
        const QMetaEnum e = meta.enumerator();
        item->setText(1, QStringLiteral("[%1]").arg(QString::fromLatin1(e.valueToKeys(value.toInt()))));
        item->setFlags(flags);
        for (int i = 0; i < e.keyCount(); ++i) {
            const int v = e.value(i);
            if (v == 0 || (v & (v - 1)) != 0)
                continue; // only the keys of one bit are rows
            QTreeWidgetItem *c = child(QString::fromLatin1(e.key(i)), FlagBit, v);
            c->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable | Qt::ItemIsSelectable);
            c->setCheckState(1, (value.toInt() & v) == v ? Qt::Checked : Qt::Unchecked);
        }
    } else if (meta.isEnumType()) {
        item->setData(0, KindRole, Enum);
        const QMetaEnum e = meta.enumerator();
        QStringList keys;
        QList<int> values;
        for (int i = 0; i < e.keyCount(); ++i) {
            keys << QString::fromLatin1(e.key(i));
            values << e.value(i);
        }
        item->setData(0, KeysRole, keys);
        item->setData(0, ValuesRole, variantList(values));
        item->setData(0, ValueRole, value.toInt());
        item->setText(1, QString::fromLatin1(e.valueToKey(value.toInt())));
        item->setFlags(flags | Qt::ItemIsEditable);
    } else if (type == QMetaType::Bool) {
        item->setData(0, KindRole, Bool);
        item->setText(1, QString());
        item->setFlags(flags | Qt::ItemIsUserCheckable);
        item->setCheckState(1, value.toBool() ? Qt::Checked : Qt::Unchecked);
    } else if (type == QMetaType::QSize) {
        item->setData(0, KindRole, Size);
        const QSize s = value.toSize();
        item->setText(1, QStringLiteral("[(%1 x %2)]").arg(s.width()).arg(s.height()));
        item->setFlags(flags);
        child(tr("Width"), Part, 0)->setData(1, Qt::EditRole, s.width());
        child(tr("Height"), Part, 1)->setData(1, Qt::EditRole, s.height());
    } else if (type == QMetaType::QPoint) {
        item->setData(0, KindRole, Point);
        const QPoint p = value.toPoint();
        item->setText(1, QStringLiteral("[(%1, %2)]").arg(p.x()).arg(p.y()));
        item->setFlags(flags);
        child(QStringLiteral("X"), Part, 0)->setData(1, Qt::EditRole, p.x());
        child(QStringLiteral("Y"), Part, 1)->setData(1, Qt::EditRole, p.y());
    } else if (type == QMetaType::QRect) {
        item->setData(0, KindRole, Rect);
        const QRect r = value.toRect();
        item->setText(1, QStringLiteral("[(%1, %2), %3 x %4]").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()));
        item->setFlags(flags);
        child(QStringLiteral("X"), Part, 0)->setData(1, Qt::EditRole, r.x());
        child(QStringLiteral("Y"), Part, 1)->setData(1, Qt::EditRole, r.y());
        child(tr("Width"), Part, 2)->setData(1, Qt::EditRole, r.width());
        child(tr("Height"), Part, 3)->setData(1, Qt::EditRole, r.height());
    } else if (type == qMetaTypeId<QSizePolicy>()) {
        item->setData(0, KindRole, Policy);
        const auto sp = value.value<QSizePolicy>();
        item->setText(1, QStringLiteral("[%1, %2, %3, %4]")
                             .arg(policyText(sp.horizontalPolicy()), policyText(sp.verticalPolicy()))
                             .arg(sp.horizontalStretch())
                             .arg(sp.verticalStretch()));
        item->setFlags(flags);
        QStringList keys;
        QList<int> values;
        for (size_t i = 0; i < std::size(policyNames); ++i) {
            keys << QString::fromLatin1(policyNames[i]);
            values << policyValues[i];
        }
        for (int part = 0; part < 2; ++part) {
            QTreeWidgetItem *c = child(part == 0 ? tr("Horizontal Policy") : tr("Vertical Policy"), PolicyPart, part);
            const int v = part == 0 ? sp.horizontalPolicy() : sp.verticalPolicy();
            c->setData(0, KeysRole, keys);
            c->setData(0, ValuesRole, variantList(values));
            c->setData(0, ValueRole, v);
            c->setText(1, policyText(v));
            c->setFlags(flags | Qt::ItemIsEditable);
        }
        child(tr("Horizontal Stretch"), Part, 2)->setData(1, Qt::EditRole, sp.horizontalStretch());
        child(tr("Vertical Stretch"), Part, 3)->setData(1, Qt::EditRole, sp.verticalStretch());
    } else if (type == QMetaType::QStringList) {
        item->setData(0, KindRole, ReadOnly);
        item->setText(1, value.toStringList().join(QStringLiteral(", ")));
        item->setFlags(Qt::ItemIsEnabled);
    } else if (type == QMetaType::QColor) {
        item->setData(0, KindRole, ReadOnly);
        item->setText(1, value.value<QColor>().name());
        item->setFlags(Qt::ItemIsEnabled);
    } else {
        item->setData(0, KindRole, Plain);
        item->setData(1, Qt::EditRole, value);
        item->setFlags(flags | Qt::ItemIsEditable);
    }
}

void PropertyEditor::rebuild() {
    m_updating = true;
    m_tree->clear();
    m_items.clear();
    QWidget *w = m_form ? m_form->currentWidget() : nullptr;
    if (w) {
        QTreeWidgetItem *group = nullptr;
        QString groupName;
        const QPalette pal = QApplication::palette();
        for (const PropertyInfo &info : propertiesOf(w)) {
            if (info.group != groupName) {
                groupName = info.group;
                group = new QTreeWidgetItem(m_tree);
                group->setText(0, groupName);
                group->setData(0, KindRole, Group);
                group->setFirstColumnSpanned(true);
                group->setFlags(Qt::ItemIsEnabled);
                QFont f = group->font(0);
                f.setBold(true);
                group->setFont(0, f);
                group->setBackground(0, pal.color(QPalette::Mid).lighter(130));
                group->setBackground(1, pal.color(QPalette::Mid).lighter(130));
                group->setExpanded(true);
            }
            auto *item = new QTreeWidgetItem(group);
            item->setText(0, info.name);
            item->setData(0, PropertyRole, info.name);
            fill(item, info.meta.read(w), info.meta, info.editable);
            QFont f = item->font(0);
            f.setBold(m_form->isPropertyChanged(w, info.name));
            item->setFont(0, f);
            m_items.insert(info.name, item);
        }
        // The layout of a container: its margins, spacing and stretch.
        if (QLayout *layout = w->layout();
            layout && m_form->nodeOf(w) && m_form->nodeOf(w)->child(QStringLiteral("layout"))) {
            QTreeWidgetItem *layoutGroup = new QTreeWidgetItem(m_tree);
            layoutGroup->setText(0, tr("Layout"));
            layoutGroup->setData(0, KindRole, Group);
            layoutGroup->setFirstColumnSpanned(true);
            layoutGroup->setFlags(Qt::ItemIsEnabled);
            QFont gf = layoutGroup->font(0);
            gf.setBold(true);
            layoutGroup->setFont(0, gf);
            layoutGroup->setBackground(0, pal.color(QPalette::Mid).lighter(130));
            layoutGroup->setBackground(1, pal.color(QPalette::Mid).lighter(130));
            auto add = [&](const QString &label, const QString &key, const QVariant &value) {
                auto *item = new QTreeWidgetItem(layoutGroup);
                item->setText(0, label);
                item->setData(0, PropertyRole, QStringLiteral("layout:") + key);
                item->setData(0, KindRole, Plain);
                item->setData(1, Qt::EditRole, value);
                item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable);
                QFont f = item->font(0);
                f.setBold(m_form->isLayoutPropertyChanged(w, key));
                item->setFont(0, f);
            };
            const QMargins m = layout->contentsMargins();
            add(tr("layoutLeftMargin"), QStringLiteral("leftMargin"), m.left());
            add(tr("layoutTopMargin"), QStringLiteral("topMargin"), m.top());
            add(tr("layoutRightMargin"), QStringLiteral("rightMargin"), m.right());
            add(tr("layoutBottomMargin"), QStringLiteral("bottomMargin"), m.bottom());
            const QtUiPrivate::DomNode *layoutNode = m_form->nodeOf(w)->child(QStringLiteral("layout"));
            if (qobject_cast<QGridLayout *>(layout) || qobject_cast<QFormLayout *>(layout)) {
                add(tr("layoutHorizontalSpacing"), QStringLiteral("horizontalSpacing"), layout->spacing());
                add(tr("layoutVerticalSpacing"), QStringLiteral("verticalSpacing"), layout->spacing());
                if (qobject_cast<QGridLayout *>(layout)) {
                    add(tr("layoutRowStretch"), QStringLiteral("rowstretch"),
                        layoutNode->attribute(QStringLiteral("rowstretch")));
                    add(tr("layoutColumnStretch"), QStringLiteral("columnstretch"),
                        layoutNode->attribute(QStringLiteral("columnstretch")));
                }
            } else {
                add(tr("layoutSpacing"), QStringLiteral("spacing"), layout->spacing());
                add(tr("layoutStretch"), QStringLiteral("stretch"), layoutNode->attribute(QStringLiteral("stretch")));
            }
            layoutGroup->setExpanded(true);
        }
        // objectName is not a property of the file: it is the name of the widget, and always shown as changed.
        if (QTreeWidgetItem *name = m_items.value(QStringLiteral("objectName"))) {
            QFont f = name->font(0);
            f.setBold(true);
            name->setFont(0, f);
        }
    }
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i)
        m_tree->topLevelItem(i)->setExpanded(true);
    m_updating = false;
    applyFilter(m_filter->text());
}

void PropertyEditor::updateItem(const QString &property) {
    QWidget *w = m_form ? m_form->currentWidget() : nullptr;
    QTreeWidgetItem *item = m_items.value(property);
    if (!w || !item)
        return;
    const int index = w->metaObject()->indexOfProperty(property.toUtf8().constData());
    if (index < 0)
        return;
    const QMetaProperty meta = w->metaObject()->property(index);
    const bool was = m_updating;
    m_updating = true;
    const bool expanded = item->isExpanded();
    fill(item, meta.read(w), meta, isEditableType(meta));
    item->setExpanded(expanded);
    QFont f = item->font(0);
    f.setBold(property == QLatin1String("objectName") || m_form->isPropertyChanged(w, property));
    item->setFont(0, f);
    m_updating = was;
}

void PropertyEditor::editValue(const QString &property, const QVariant &value) {
    if (!m_form)
        return;
    QList<QWidget *> targets = m_form->selectedWidgets();
    if (property == QLatin1String("geometry") && m_form->currentWidget())
        targets = {m_form->currentWidget()};
    m_form->setPropertyValue(targets, property, value);
}

void PropertyEditor::itemChanged(QTreeWidgetItem *item, int column) {
    if (m_updating || !m_form || column != 1)
        return;
    QWidget *w = m_form->currentWidget();
    if (!w)
        return;
    const int kind = item->data(0, KindRole).toInt();
    const QString property = item->data(0, PropertyRole).toString();
    if (property.isEmpty())
        return;
    if (property.startsWith(QLatin1String("layout:"))) {
        // A change of the layout builds the form again, and with it this tree: after the signal is done.
        const QString name = property.mid(7);
        const QVariant value = item->data(1, Qt::EditRole);
        QPointer<FormWindow> form = m_form;
        QTimer::singleShot(0, this, [form, w = QPointer<QWidget>(w), name, value] {
            if (form && w)
                form->setLayoutProperty(w, name, value);
        });
        return;
    }
    switch (kind) {
    case Plain:
        editValue(property, item->data(1, Qt::EditRole));
        break;
    case Bool:
        editValue(property, item->checkState(1) == Qt::Checked);
        break;
    case Enum:
        editValue(property, item->data(0, ValueRole).toInt());
        break;
    case FlagBit: {
        int bits = 0;
        QTreeWidgetItem *parent = item->parent();
        for (int i = 0; i < parent->childCount(); ++i)
            if (parent->child(i)->checkState(1) == Qt::Checked)
                bits |= parent->child(i)->data(0, ComponentRole).toInt();
        editValue(property, bits);
        break;
    }
    case Part:
    case PolicyPart: {
        QTreeWidgetItem *parent = item->parent();
        const int parentKind = parent->data(0, KindRole).toInt();
        auto number = [&](int i) { return parent->child(i)->data(1, Qt::EditRole).toInt(); };
        if (parentKind == Size)
            editValue(property, QSize(number(0), number(1)));
        else if (parentKind == Point)
            editValue(property, QPoint(number(0), number(1)));
        else if (parentKind == Rect)
            editValue(property, QRect(number(0), number(1), number(2), number(3)));
        else if (parentKind == Policy) {
            QSizePolicy sp;
            sp.setHorizontalPolicy(static_cast<QSizePolicy::Policy>(parent->child(0)->data(0, ValueRole).toInt()));
            sp.setVerticalPolicy(static_cast<QSizePolicy::Policy>(parent->child(1)->data(0, ValueRole).toInt()));
            sp.setHorizontalStretch(number(2));
            sp.setVerticalStretch(number(3));
            editValue(property, QVariant::fromValue(sp));
        }
        break;
    }
    default:
        break;
    }
    // What the form made of it, or refused: show the value that the widget has now.
    updateItem(property);
}

void PropertyEditor::contextMenu(const QPoint &pos) {
    QTreeWidgetItem *item = m_tree->itemAt(pos);
    if (!item || !m_form || !m_form->currentWidget())
        return;
    const QString property = item->data(0, PropertyRole).toString();
    if (property.isEmpty())
        return;
    QMenu menu;
    QAction *reset = menu.addAction(tr("Reset"));
    reset->setEnabled(m_form->isPropertyChanged(m_form->currentWidget(), property));
    if (property.startsWith(QLatin1String("layout:"))) {
        reset->setEnabled(m_form->isLayoutPropertyChanged(m_form->currentWidget(), property.mid(7)));
        if (menu.exec(m_tree->viewport()->mapToGlobal(pos)) == reset)
            m_form->resetLayoutProperty(m_form->currentWidget(), property.mid(7));
        return;
    }
    if (menu.exec(m_tree->viewport()->mapToGlobal(pos)) == reset)
        m_form->resetProperty(m_form->selectedWidgets(), property);
}

void PropertyEditor::applyFilter(const QString &text) {
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *group = m_tree->topLevelItem(i);
        bool any = false;
        for (int j = 0; j < group->childCount(); ++j) {
            const bool match = text.isEmpty() || group->child(j)->text(0).contains(text, Qt::CaseInsensitive);
            group->child(j)->setHidden(!match);
            any = any || match;
        }
        group->setHidden(!any);
    }
}

} // namespace QtDesignerPrivate

#include "moc_propertyeditor_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
