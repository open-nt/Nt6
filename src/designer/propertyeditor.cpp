// MIT License - see LICENSE
#include "propertyeditor_p.h"

#include "formwindow_p.h"
#include "propertysheet_p.h"
#include "uilocale_p.h"
#include "resourcebrowser_p.h"

#include <QtCore/qmetaobject.h>
#include <QtCore/qtimer.h>
#include <QtGui/qevent.h>
#include <QtGui/qcolor.h>
#include <QtGui/qcursor.h>
#include <QtGui/qfont.h>
#include <QtGui/qicon.h>
#include <QtGui/qkeysequence.h>
#include <QtGui/qpixmap.h>
#include <QtGui/qpalette.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpen.h>
#include <QtGui/qpolygon.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qcolordialog.h>
#include <QtWidgets/qcombobox.h>
#include <QtWidgets/qdialogbuttonbox.h>
#include <QtWidgets/qfiledialog.h>
#include <QtWidgets/qfontdialog.h>
#include <QtWidgets/qinputdialog.h>
#include <QtWidgets/qkeysequenceedit.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qformlayout.h>
#include <QtWidgets/qgridlayout.h>
#include <QtWidgets/qheaderview.h>
#include <QtWidgets/qlineedit.h>
#include <QtWidgets/qmenu.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qsizepolicy.h>
#include <QtWidgets/qstyleditemdelegate.h>
#include <QtWidgets/qplaintextedit.h>
#include <QtWidgets/qtabwidget.h>
#include <QtWidgets/qtablewidget.h>
#include <QtWidgets/qtextedit.h>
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

enum Kind { Group, Plain, Bool, Enum, Flags, FlagBit, Size, Point, Rect, Policy, PolicyPart, Part, ReadOnly, Dialog };

// Strings that are mostly more than one line: a style sheet, a tool tip, the rich text of a label.
bool isLongText(const QMetaProperty &p) {
    const QByteArray n = p.name();
    return n == "styleSheet" || n == "toolTip" || n == "whatsThis" || n == "statusTip" || n == "accessibleDescription";
}

// A dialog for rich text: a tool bar of formatting tools over the text, and a tab with the HTML itself. Returns false
// if it is cancelled.
bool editRichText(QWidget *parent, const QString &title, QString *text) {
    QDialog dialog(parent);
    dialog.setWindowTitle(title);
    auto *tabs = new QTabWidget(&dialog);
    auto *page = new QWidget(tabs);
    auto *rich = new QTextEdit(page);
    auto *source = new QPlainTextEdit(tabs);
    if (Qt::mightBeRichText(*text))
        rich->setHtml(*text);
    else
        rich->setPlainText(*text);
    auto *tools = new QHBoxLayout;
    auto tool = [&](const QString &label, bool checkable, auto apply) {
        auto *b = new QPushButton(label, page);
        b->setCheckable(checkable);
        b->setAutoDefault(false);
        QObject::connect(b, &QPushButton::clicked, rich, [rich, b, apply] { apply(rich, b->isChecked()); });
        tools->addWidget(b);
        return b;
    };
    tool(QObject::tr("Bold"), true, [](QTextEdit *e, bool on) {
        e->setFontWeight(on ? 700 : 400);
    })->setToolTip(QObject::tr("Bold"));
    tool(QObject::tr("Italic"), true, [](QTextEdit *e, bool on) { e->setFontItalic(on); });
    tool(QObject::tr("Underline"), true, [](QTextEdit *e, bool on) { e->setFontUnderline(on); });
    tool(QObject::tr("Color..."), false, [parent](QTextEdit *e, bool) {
        const QColor c = QColorDialog::getColor(Qt::black, parent);
        if (c.isValid())
            e->setTextColor(c);
    });
    tool(QObject::tr("Left"), false, [](QTextEdit *e, bool) { e->setAlignment(Qt::AlignLeft); });
    tool(QObject::tr("Center"), false, [](QTextEdit *e, bool) { e->setAlignment(Qt::AlignHCenter); });
    tool(QObject::tr("Right"), false, [](QTextEdit *e, bool) { e->setAlignment(Qt::AlignRight); });
    tools->addStretch();
    auto *pageLayout = new QVBoxLayout(page);
    pageLayout->addLayout(tools);
    pageLayout->addWidget(rich);
    tabs->addTab(page, QObject::tr("Rich Text"));
    tabs->addTab(source, QObject::tr("Source"));
    // Each tab starts from the other one's text.
    QObject::connect(tabs, &QTabWidget::currentChanged, &dialog, [=](int i) {
        if (i == 1)
            source->setPlainText(rich->toHtml());
        else
            rich->setHtml(source->toPlainText());
    });
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    auto *layout = new QVBoxLayout(&dialog);
    layout->addWidget(tabs);
    layout->addWidget(buttons);
    dialog.resize(520, 360);
    if (dialog.exec() != QDialog::Accepted)
        return false;
    *text = tabs->currentIndex() == 1 ? source->toPlainText() : rich->toHtml();
    return true;
}

// A table of the colour roles in the three groups; a double click on a cell chooses its colour.
QPalette editPalette(QWidget *parent, QPalette palette) {
    const QPalette original = palette;
    static const char *const roleNames[] = {
        "WindowText", "Button",      "Light",         "Midlight", "Dark",        "Mid",         "Text",
        "BrightText", "ButtonText",  "Base",          "Window",   "Shadow",      "Highlight",   "HighlightedText",
        "Link",       "LinkVisited", "AlternateBase", "NoRole",   "ToolTipBase", "ToolTipText", "PlaceholderText"};
    const QPalette::ColorGroup groups[] = {QPalette::Active, QPalette::Inactive, QPalette::Disabled};
    QDialog dialog(parent);
    dialog.setWindowTitle(QObject::tr("Edit Palette"));
    auto *table = new QTableWidget(QPalette::NColorRoles - 1, 3, &dialog);
    table->setHorizontalHeaderLabels({QObject::tr("Active"), QObject::tr("Inactive"), QObject::tr("Disabled")});
    QList<int> roles;
    for (int r = 0; r < QPalette::NColorRoles; ++r)
        if (r != QPalette::NoRole && r < int(sizeof roleNames / sizeof *roleNames))
            roles << r;
    table->setRowCount(int(roles.size()));
    for (int row = 0; row < roles.size(); ++row) {
        table->setVerticalHeaderItem(row, new QTableWidgetItem(QString::fromLatin1(roleNames[roles.at(row)])));
        for (int col = 0; col < 3; ++col) {
            auto *item = new QTableWidgetItem;
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            item->setBackground(palette.brush(groups[col], static_cast<QPalette::ColorRole>(roles.at(row))));
            table->setItem(row, col, item);
        }
    }
    QObject::connect(table, &QTableWidget::cellDoubleClicked, &dialog, [&](int row, int col) {
        const auto role = static_cast<QPalette::ColorRole>(roles.at(row));
        const QColor c = QColorDialog::getColor(palette.color(groups[col], role), &dialog, QString(),
                                                QColorDialog::ShowAlphaChannel);
        if (!c.isValid())
            return;
        palette.setColor(groups[col], role, c);
        table->item(row, col)->setBackground(QBrush(c));
    });
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    auto *box = new QVBoxLayout(&dialog);
    box->addWidget(table);
    box->addWidget(buttons);
    dialog.resize(420, 520);
    return dialog.exec() == QDialog::Accepted ? palette : original;
}

QString dialogText(const QVariant &value, int type) {
    switch (type) {
    case QMetaType::QStringList:
        return value.toStringList().join(QStringLiteral(", "));
    case QMetaType::QColor: {
        const QColor c = value.value<QColor>();
        return c.isValid() ? QStringLiteral("[%1, %2, %3]").arg(c.red()).arg(c.green()).arg(c.blue()) : QString();
    }
    case QMetaType::QFont: {
        const QFont f = value.value<QFont>();
        QString t = f.family();
        if (f.pointSize() > 0)
            t += QStringLiteral(", ") + QString::number(f.pointSize());
        return QStringLiteral("[%1]").arg(t);
    }
    case QMetaType::QCursor: {
        const QMetaEnum e = Qt::staticMetaObject.enumerator(Qt::staticMetaObject.indexOfEnumerator("CursorShape"));
        return QString::fromLatin1(e.valueToKey(value.value<QCursor>().shape()));
    }
    case QMetaType::QKeySequence:
        return value.value<QKeySequence>().toString();
    case QMetaType::QLocale: {
        const QLocale locale = value.toLocale();
        return QtUiPrivate::localeLanguageName(locale.language()) + QLatin1String(", ") +
               QtUiPrivate::localeTerritoryName(locale.territory());
    }
    case QMetaType::QPixmap:
        return value.value<QPixmap>().isNull() ? QString() : QStringLiteral("[Pixmap]");
    case QMetaType::QPalette:
        return QStringLiteral("[Palette]");
    default:
        return value.value<QIcon>().isNull() ? QString() : QStringLiteral("[Icon]");
    }
}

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

// A value that is picked from a list: an enumeration, or a part of a size policy. The kind is kept in the first column.
bool isChoice(const QModelIndex &index) {
    const int kind = index.siblingAtColumn(0).data(KindRole).toInt();
    return kind == Enum || kind == PolicyPart;
}

// The step of the tree's indentation: the arrow of a class or a property sits in the first, names in the second.
constexpr int kStep = 14;

// An enumeration row picks from a list.
class PropertyDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    // The name of a class lines up with the names of its properties, which sit one step further in.
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        if (index.data(KindRole).toInt() == Group && index.column() == 0) {
            const QColor header = index.data(Qt::BackgroundRole).value<QBrush>().color();
            painter->fillRect(option.rect, header);
            QStyleOptionViewItem shifted = option;
            shifted.rect.adjust(kStep, 0, 0, 0);
            QStyledItemDelegate::paint(painter, shifted, index);
            return;
        }
        QStyledItemDelegate::paint(painter, option, index);
        // A value that is chosen from a list shows the arrow of a drop down.
        if (index.column() == 1 && isChoice(index) && (index.flags() & Qt::ItemIsEditable)) {
            QStyleOption arrow;
            arrow.initFrom(option.widget);
            const int size = qMin(option.rect.height(), 16);
            arrow.rect = QRect(option.rect.right() - size - 2, option.rect.top() + (option.rect.height() - size) / 2,
                               size, size);
            arrow.palette.setColor(QPalette::ButtonText, option.palette.color(QPalette::Text));
            option.widget->style()->drawPrimitive(QStyle::PE_IndicatorArrowDown, &arrow, painter, option.widget);
        }
    }
    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &option,
                          const QModelIndex &index) const override {
        // Only the value is edited; the name of a property is not, as in Qt Designer.
        if (index.column() != 1)
            return nullptr;
        if (isChoice(index)) {
            auto *box = new QComboBox(parent);
            // It covers the value of the cell: the text of the cell does not show through.
            box->setAutoFillBackground(true);
            box->setBackgroundRole(QPalette::Base);
            const QStringList keys = index.siblingAtColumn(0).data(KeysRole).toStringList();
            const QList<QVariant> values = index.siblingAtColumn(0).data(ValuesRole).toList();
            for (int i = 0; i < keys.size(); ++i)
                box->addItem(keys.at(i), values.at(i));
            // A choice is applied at once, and the list opens as soon as the value is clicked.
            auto *self = const_cast<PropertyDelegate *>(this);
            connect(box, &QComboBox::activated, self, [self, box] {
                emit self->commitData(box);
                emit self->closeEditor(box);
            });
            // After the click that started the edit is over, or its release closes the list again.
            QTimer::singleShot(80, box, [box] {
                if (box->isVisible() && !box->view()->isVisible())
                    box->showPopup();
            });
            return box;
        }
        QWidget *editor = QStyledItemDelegate::createEditor(parent, option, index);
        if (editor) {
            // The editor covers the value it replaces: no text of the cell shows through it.
            editor->setAutoFillBackground(true);
            editor->setBackgroundRole(QPalette::Base);
        }
        return editor;
    }
    void setEditorData(QWidget *editor, const QModelIndex &index) const override {
        if (auto *box = qobject_cast<QComboBox *>(editor)) {
            box->setCurrentIndex(box->findData(index.siblingAtColumn(0).data(ValueRole)));
            return;
        }
        QStyledItemDelegate::setEditorData(editor, index);
    }
    void setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const override {
        if (auto *box = qobject_cast<QComboBox *>(editor)) {
            // The number is kept in the first column, the text shown is the value column, whose change is the signal.
            model->setData(index.siblingAtColumn(0), box->currentData(), ValueRole);
            model->setData(index, box->currentText(), Qt::EditRole);
            return;
        }
        QStyledItemDelegate::setModelData(editor, model, index);
    }
};

// A tree whose rows are tinted all the way to the left edge: the area of the branch arrows too, as in Qt Designer.
class PropertyTree : public QTreeWidget {
public:
    using QTreeWidget::QTreeWidget;

protected:
    // The arrow of a property that opens is drawn in the first column, one step left of where the tree has its slot:
    // a click there opens it.
    void mousePressEvent(QMouseEvent *event) override {
        const QModelIndex index = indexAt(event->pos());
        if (event->button() == Qt::LeftButton && index.isValid() && index.parent().isValid() &&
            model()->hasChildren(index) && event->pos().x() < indentation()) {
            setExpanded(index, !isExpanded(index));
            event->accept();
            return;
        }
        QTreeWidget::mousePressEvent(event);
    }
    // As in Qt Designer: a dark line under every row, across the whole width, and one between name and value.
    void drawRow(QPainter *painter, const QStyleOptionViewItem &options, const QModelIndex &index) const override {
        // The last pixel row of a row belongs to the row's colour, so that none of the base shows under a section.
        // It is painted first: the outline of the current row is drawn over it.
        painter->fillRect(0, options.rect.bottom(), viewport()->width(), 1,
                          index.siblingAtColumn(0).data(Qt::BackgroundRole).value<QBrush>());
        QTreeWidget::drawRow(painter, options, index);
        const bool dark = palette().color(QPalette::Window).lightness() < 128;
        painter->save();
        painter->setPen(QColor(0, 0, 0, dark ? 170 : 90));
        const int bottom = options.rect.bottom() - 1;
        painter->drawLine(0, bottom, viewport()->width(), bottom);
        if (index.data(KindRole).toInt() != Group) {
            const int x = columnViewportPosition(1);
            painter->drawLine(x, options.rect.top(), x, bottom);
        }
        painter->restore();
    }
    void drawBranches(QPainter *painter, const QRect &rect, const QModelIndex &index) const override {
        const QVariant tint = index.siblingAtColumn(0).data(Qt::BackgroundRole);
        if (tint.isValid())
            painter->fillRect(rect, tint.value<QBrush>());
        // The arrow of a property that opens (geometry, sizePolicy) sits in the column of the class arrows, as in
        // Qt Designer, and the names of properties line up with the names of the classes.
        QRect arrow = rect;
        if (index.parent().isValid())
            arrow.setRight(rect.left() + indentation() - 1);
        QTreeWidget::drawBranches(painter, arrow, index);
    }
};

// A small picture of a cursor shape, as Qt Designer shows beside the name of the cursor.
QIcon cursorIcon(Qt::CursorShape shape) {
    QPixmap pix(32, 32);
    pix.setDevicePixelRatio(2.0);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(Qt::black, 1));
    p.setBrush(Qt::white);
    switch (shape) {
    case Qt::CrossCursor:
        p.drawLine(8, 1, 8, 15);
        p.drawLine(1, 8, 15, 8);
        break;
    case Qt::IBeamCursor:
        p.drawLine(8, 2, 8, 14);
        p.drawLine(5, 2, 11, 2);
        p.drawLine(5, 14, 11, 14);
        break;
    case Qt::SizeHorCursor:
    case Qt::SizeVerCursor: {
        if (shape == Qt::SizeVerCursor)
            p.translate(16, 0), p.rotate(90);
        p.drawPolygon(QPolygonF({QPointF(1, 8), QPointF(5, 4), QPointF(5, 7), QPointF(11, 7), QPointF(11, 4),
                                 QPointF(15, 8), QPointF(11, 12), QPointF(11, 9), QPointF(5, 9), QPointF(5, 12)}));
        break;
    }
    default:
        p.drawPolygon(QPolygonF({QPointF(3, 1), QPointF(3, 13), QPointF(6, 10), QPointF(8.5, 15), QPointF(10.5, 14),
                                 QPointF(8, 9), QPointF(12, 9)}));
        break;
    }
    p.end();
    return QIcon(pix);
}

QList<QVariant> variantList(const QList<int> &values) {
    QList<QVariant> out;
    for (int v : values)
        out << v;
    return out;
}

} // namespace

PropertyEditor::PropertyEditor(QWidget *parent)
    : QWidget(parent), m_filter(new QLineEdit(this)), m_tree(new PropertyTree(this)) {
    m_filter->setPlaceholderText(tr("Filter"));
    m_filter->setClearButtonEnabled(true);
    m_tree->setIndentation(kStep);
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
    // The object being edited, as in Qt Designer: "name : Class".
    auto *title = new QLabel(this);
    title->setObjectName(QStringLiteral("propertyTitle"));
    title->setContentsMargins(6, 3, 6, 3);
    layout->addWidget(title);
    layout->addWidget(m_tree);
    connect(m_tree, &QTreeWidget::itemChanged, this, &PropertyEditor::itemChanged);
    connect(m_tree, &QTreeWidget::itemActivated, this, &PropertyEditor::openDialog);
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, &PropertyEditor::openDialog);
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
    } else if (type == QMetaType::QString && isLongText(meta)) {
        item->setData(0, KindRole, Dialog);
        item->setText(1, value.toString().split(QLatin1Char('\n')).value(0));
        item->setFlags(flags);
    } else if (type == QMetaType::QStringList || type == QMetaType::QColor || type == QMetaType::QFont ||
               type == QMetaType::QCursor || type == QMetaType::QKeySequence || type == QMetaType::QLocale ||
               type == QMetaType::QPixmap || type == QMetaType::QIcon || type == QMetaType::QPalette) {
        // These are edited in a dialog: double click the value, or press Enter.
        item->setData(0, KindRole, Dialog);
        item->setText(1, dialogText(value, type));
        item->setFlags(flags);
        if (type == QMetaType::QColor) {
            QPixmap swatch(12, 12);
            swatch.fill(value.value<QColor>());
            item->setData(1, Qt::DecorationRole, QVariant::fromValue(QIcon(swatch)));
        } else if (type == QMetaType::QCursor) {
            const Qt::CursorShape shape = value.value<QCursor>().shape();
            QString name = dialogText(value, type);
            name.remove(QStringLiteral("Cursor"));
            item->setText(1, name);
            item->setData(1, Qt::DecorationRole, QVariant::fromValue(cursorIcon(shape)));
        } else {
            item->setData(1, Qt::DecorationRole, QVariant());
        }
    } else {
        item->setData(0, KindRole, Plain);
        item->setData(1, Qt::EditRole, value);
        item->setFlags(flags | Qt::ItemIsEditable);
    }
    // The parts of a property that opens (font, geometry) carry the colour of its section, in a slightly darker shade.
    const QBrush base = item->background(0);
    if (base.style() != Qt::NoBrush) {
        const QColor part = base.color().darker(110);
        for (int i = 0; i < item->childCount(); ++i) {
            item->child(i)->setBackground(0, part);
            item->child(i)->setBackground(1, part);
        }
    }
}

void PropertyEditor::rebuild() {
    m_updating = true;
    m_tree->clear();
    m_items.clear();
    QWidget *w = m_form ? m_form->currentWidget() : nullptr;
    if (auto *title = findChild<QLabel *>(QStringLiteral("propertyTitle")))
        title->setText(
            w ? QStringLiteral("%1 : %2").arg(w->objectName(), QString::fromLatin1(w->metaObject()->className()))
              : QString());
    if (w) {
        QTreeWidgetItem *group = nullptr;
        QString groupName;
        const QPalette pal = QApplication::palette();
        const bool dark = pal.color(QPalette::Window).lightness() < 128;
        // The colours of Qt Designer's property editor: each class section, from QObject down the inheritance chain,
        // has its own, with a darker shade for odd rows (brown, olive, green, cyan, purple, pink, and round again).
        auto rowColour = [dark](int section, bool odd) {
            static const char *const darkRows[6][2] = {{"#6b5a47", "#5e4f3e"}, {"#6b6b47", "#5e5e3e"},
                                                       {"#476b4f", "#3e5e45"}, {"#476b6b", "#3e5e5e"},
                                                       {"#685573", "#5e4c69"}, {"#77566f", "#6a4c63"}};
            static const char *const lightRows[6][2] = {{"#efe3d2", "#e3d6c2"}, {"#e9e9cb", "#dcdcbb"},
                                                        {"#d6e9d9", "#c9ddcc"}, {"#d4e9e9", "#c6dddd"},
                                                        {"#e3d6e9", "#d6c8dd"}, {"#e9d6e1", "#ddc8d3"}};
            return QColor(QLatin1String((dark ? darkRows : lightRows)[section % 6][odd ? 1 : 0]));
        };
        int groupIndex = -1;
        for (const PropertyInfo &info : propertiesOf(w)) {
            if (info.group != groupName) {
                ++groupIndex;
                groupName = info.group;
                group = new QTreeWidgetItem(m_tree);
                group->setText(0, groupName);
                group->setData(0, KindRole, Group);
                group->setFirstColumnSpanned(true);
                group->setFlags(Qt::ItemIsEnabled);
                QFont f = group->font(0);
                f.setBold(true);
                group->setFont(0, f);
                // As in Qt Designer: the class header is plain and dark, its rows carry the colour.
                const QColor headerColour =
                    dark ? pal.color(QPalette::Base).darker(170) : pal.color(QPalette::Mid).lighter(125);
                group->setBackground(0, headerColour);
                group->setBackground(1, headerColour);
                group->setExpanded(true);
            }
            auto *item = new QTreeWidgetItem(group);
            item->setText(0, info.name);
            item->setData(0, PropertyRole, info.name);
            // Odd and even rows differ a little, as Qt Designer's do.
            const QColor rowTint = rowColour(groupIndex, group->childCount() % 2 == 0);
            item->setBackground(0, rowTint);
            item->setBackground(1, rowTint);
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
        // The dynamic properties that the form gives the widget.
        if (const QStringList dynamic = m_form->dynamicPropertyNames(w); !dynamic.isEmpty()) {
            auto *dynGroup = new QTreeWidgetItem(m_tree);
            dynGroup->setText(0, tr("Dynamic Properties"));
            dynGroup->setData(0, KindRole, Group);
            dynGroup->setFirstColumnSpanned(true);
            dynGroup->setFlags(Qt::ItemIsEnabled);
            QFont gf = dynGroup->font(0);
            gf.setBold(true);
            dynGroup->setFont(0, gf);
            dynGroup->setBackground(0, pal.color(QPalette::Mid).lighter(130));
            dynGroup->setBackground(1, pal.color(QPalette::Mid).lighter(130));
            for (const QString &name : dynamic) {
                const QVariant value = w->property(name.toUtf8().constData());
                auto *item = new QTreeWidgetItem(dynGroup);
                item->setText(0, name);
                item->setData(0, PropertyRole, name);
                item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable);
                if (value.metaType().id() == QMetaType::Bool) {
                    item->setData(0, KindRole, Bool);
                    item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
                    item->setCheckState(1, value.toBool() ? Qt::Checked : Qt::Unchecked);
                } else {
                    item->setData(0, KindRole, Plain);
                    item->setData(1, Qt::EditRole, value);
                }
                QFont f = item->font(0);
                f.setBold(true);
                item->setFont(0, f);
                m_items.insert(name, item);
            }
            dynGroup->setExpanded(true);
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

void PropertyEditor::openDialog(QTreeWidgetItem *item, int column) {
    if (column != 1 || !m_form || item->data(0, KindRole).toInt() != Dialog)
        return;
    QWidget *w = m_form->currentWidget();
    const QString property = item->data(0, PropertyRole).toString();
    if (!w || property.isEmpty())
        return;
    const int index = w->metaObject()->indexOfProperty(property.toUtf8().constData());
    if (index < 0)
        return;
    const QMetaProperty meta = w->metaObject()->property(index);
    const QVariant current = meta.read(w);
    const int type = meta.metaType().id();
    QVariant result;
    if (type == QMetaType::QColor) {
        const QColor c =
            QColorDialog::getColor(current.value<QColor>(), this, tr("Select a Color"), QColorDialog::ShowAlphaChannel);
        if (c.isValid())
            result = QVariant::fromValue(c);
    } else if (type == QMetaType::QFont) {
        bool ok = false;
        const QFont f = QFontDialog::getFont(&ok, current.value<QFont>(), this);
        if (ok)
            result = QVariant::fromValue(f);
    } else if (type == QMetaType::QPalette) {
        const QPalette edited = editPalette(this, current.value<QPalette>());
        if (edited != current.value<QPalette>())
            result = QVariant::fromValue(edited);
    } else if (type == QMetaType::QString &&
               (property == QLatin1String("toolTip") || property == QLatin1String("whatsThis") ||
                property == QLatin1String("statusTip"))) {
        QString text = current.toString();
        if (editRichText(this, tr("Edit %1").arg(property), &text))
            result = text;
    } else if (type == QMetaType::QString) {
        bool ok = false;
        const QString text =
            QInputDialog::getMultiLineText(this, tr("Edit %1").arg(property), tr("Text:"), current.toString(), &ok);
        if (ok)
            result = text;
    } else if (type == QMetaType::QStringList) {
        bool ok = false;
        const QString text = QInputDialog::getMultiLineText(this, tr("Edit List"), tr("One entry on each line:"),
                                                            current.toStringList().join(QLatin1Char('\n')), &ok);
        if (ok) {
            QStringList list = text.split(QLatin1Char('\n'));
            if (list.size() == 1 && list.first().isEmpty())
                list.clear();
            result = list;
        }
    } else if (type == QMetaType::QCursor) {
        const QMetaEnum e = Qt::staticMetaObject.enumerator(Qt::staticMetaObject.indexOfEnumerator("CursorShape"));
        QStringList keys;
        for (int i = 0; i < e.keyCount(); ++i)
            keys << QString::fromLatin1(e.key(i));
        bool ok = false;
        const QString key = QInputDialog::getItem(
            this, tr("Select a Cursor"), tr("Cursor:"), keys,
            int(keys.indexOf(QString::fromLatin1(e.valueToKey(current.value<QCursor>().shape())))), false, &ok);
        if (ok)
            result =
                QVariant::fromValue(QCursor(static_cast<Qt::CursorShape>(e.keyToValue(key.toLatin1().constData()))));
    } else if (type == QMetaType::QKeySequence) {
        QDialog dialog(this);
        dialog.setWindowTitle(tr("Edit Shortcut"));
        auto *edit = new QKeySequenceEdit(current.value<QKeySequence>(), &dialog);
        auto *buttons =
            new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Reset, &dialog);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        connect(buttons->button(QDialogButtonBox::Reset), &QAbstractButton::clicked, edit, &QKeySequenceEdit::clear);
        auto *box = new QVBoxLayout(&dialog);
        box->addWidget(edit);
        box->addWidget(buttons);
        if (dialog.exec() == QDialog::Accepted)
            result = QVariant::fromValue(edit->keySequence());
    } else if (type == QMetaType::QLocale) {
        QDialog dialog(this);
        dialog.setWindowTitle(tr("Edit Locale"));
        const QLocale locale = current.toLocale();
        auto *language = new QComboBox(&dialog);
        for (QLocale::Language l : QtUiPrivate::localeLanguages())
            language->addItem(QtUiPrivate::localeLanguageName(l), int(l));
        language->setCurrentIndex(language->findData(int(locale.language())));
        auto *territory = new QComboBox(&dialog);
        for (QLocale::Territory t : QtUiPrivate::localeTerritories())
            territory->addItem(QtUiPrivate::localeTerritoryName(t), int(t));
        territory->setCurrentIndex(territory->findData(int(locale.territory())));
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        auto *form = new QFormLayout(&dialog);
        form->addRow(tr("&Language:"), language);
        form->addRow(tr("&Territory:"), territory);
        form->addRow(buttons);
        if (dialog.exec() == QDialog::Accepted)
            result = QVariant::fromValue(QLocale(static_cast<QLocale::Language>(language->currentData().toInt()),
                                                 static_cast<QLocale::Territory>(territory->currentData().toInt())));
    } else if (type == QMetaType::QPixmap || type == QMetaType::QIcon) {
        const QString path = ResourceBrowser::chooseImage(this, m_form);
        if (!path.isEmpty())
            result = path;
    }
    if (result.isValid())
        editValue(property, result);
    updateItem(property);
}

void PropertyEditor::contextMenu(const QPoint &pos) {
    QTreeWidgetItem *item = m_tree->itemAt(pos);
    if (!m_form || !m_form->currentWidget())
        return;
    const QString property = item ? item->data(0, PropertyRole).toString() : QString();
    QWidget *current = m_form->currentWidget();
    const bool isDynamic = !property.isEmpty() && m_form->dynamicPropertyNames(current).contains(property);
    if (property.isEmpty() || isDynamic) {
        // Not a property of the class: only dynamic properties can be added, or removed.
        QMenu dyn;
        QAction *add = dyn.addAction(tr("Add Dynamic Property..."));
        QAction *remove = isDynamic ? dyn.addAction(tr("Remove Dynamic Property")) : nullptr;
        QAction *chosen = dyn.exec(m_tree->viewport()->mapToGlobal(pos));
        if (chosen == remove && remove) {
            m_form->removeDynamicProperty(current, property);
        } else if (chosen == add) {
            bool ok = false;
            const QString name = QInputDialog::getText(this, tr("Add Dynamic Property"), tr("Property name:"),
                                                       QLineEdit::Normal, QString(), &ok);
            if (!ok || name.isEmpty())
                return;
            const QString type =
                QInputDialog::getItem(this, tr("Add Dynamic Property"), tr("Type:"),
                                      {tr("String"), tr("Integer"), tr("Bool"), tr("Double")}, 0, false, &ok);
            if (!ok)
                return;
            QVariant value = QString();
            if (type == tr("Integer"))
                value = 0;
            else if (type == tr("Bool"))
                value = false;
            else if (type == tr("Double"))
                value = 0.0;
            m_form->addDynamicProperty(current, name, value);
        }
        return;
    }
    QMenu menu;
    QAction *reset = menu.addAction(tr("Reset"));
    reset->setEnabled(m_form->isPropertyChanged(m_form->currentWidget(), property));
    if (property.startsWith(QLatin1String("layout:"))) {
        reset->setEnabled(m_form->isLayoutPropertyChanged(m_form->currentWidget(), property.mid(7)));
        if (menu.exec(m_tree->viewport()->mapToGlobal(pos)) == reset)
            m_form->resetLayoutProperty(m_form->currentWidget(), property.mid(7));
        return;
    }
    QAction *translatable = nullptr;
    QAction *comment = nullptr, *extraComment = nullptr, *translationId = nullptr;
    QWidget *w = m_form->currentWidget();
    const int mi = w->metaObject()->indexOfProperty(property.toUtf8().constData());
    if (mi >= 0 && w->metaObject()->property(mi).metaType().id() == QMetaType::QString &&
        m_form->isPropertyChanged(w, property)) {
        menu.addSeparator();
        translatable = menu.addAction(tr("Translatable"));
        translatable->setCheckable(true);
        translatable->setChecked(m_form->isTranslatable(w, property));
        comment = menu.addAction(tr("Disambiguation..."));
        extraComment = menu.addAction(tr("Comment for the Translator..."));
        translationId = menu.addAction(tr("Translation ID..."));
    }
    QAction *chosen = menu.exec(m_tree->viewport()->mapToGlobal(pos));
    if (!chosen)
        return;
    if (chosen == reset) {
        m_form->resetProperty(m_form->selectedWidgets(), property);
    } else if (chosen == translatable) {
        m_form->setTranslation(w, property, translatable->isChecked(), m_form->translationComment(w, property));
    } else if (chosen == comment) {
        bool ok = false;
        const QString text = QInputDialog::getText(this, tr("Disambiguation"), tr("Disambiguation:"), QLineEdit::Normal,
                                                   m_form->translationComment(w, property), &ok);
        if (ok)
            m_form->setTranslation(w, property, m_form->isTranslatable(w, property), text);
    } else if (chosen == extraComment || chosen == translationId) {
        const QString attribute = chosen == extraComment ? QStringLiteral("extracomment") : QStringLiteral("id");
        bool ok = false;
        const QString text =
            QInputDialog::getText(this, chosen->text().remove(QLatin1String("...")), tr("Value:"), QLineEdit::Normal,
                                  m_form->translationAttribute(w, property, attribute), &ok);
        if (ok)
            m_form->setTranslationAttribute(w, property, attribute, text);
    }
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
