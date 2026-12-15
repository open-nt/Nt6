// MIT License - see LICENSE
#include <QtWidgets/qformlayout.h>

#include "qlayoutcalc_p.h"
#include "qlayoutmemo_p.h"

#include <QtCore/qdebug.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qwidget.h>

#include <algorithm>

using QtPrivate::calculate;
using QtPrivate::Cell;

namespace {

QSize hintOf(const QLayoutItem *item) { return item && !item->isEmpty() ? item->sizeHint() : QSize(0, 0); }
QSize minimumOf(const QLayoutItem *item) { return item && !item->isEmpty() ? item->minimumSize() : QSize(0, 0); }

bool absent(const QLayoutItem *item) { return !item || item->isEmpty(); }

// How far a label may grow in a row that is taller than it: a label that is next to a large field keeps close to the
// top of the row, as in Qt, where it gets about 1.76 times its height at most.
int labelHeightLimit(const QLayoutItem *label, int hintHeight) {
    return label->widget() ? std::max(hintHeight, hintHeight * 30 / 17 - 1) : QLAYOUTSIZE_MAX;
}

} // namespace

/*!
    \class QFormLayout
    \brief The QFormLayout class lays out a form of labels and fields.

    A form has rows, and a row has a label and the field that it names: a line edit, a spin box, a combo box or
    any other widget or layout. The labels are in a column on the left, and the fields in a column to the right of
    them, so the fields line up. A row with only one widget, such as a button or a group box, takes the width of
    the form.

    \code
    QFormLayout *form = new QFormLayout(window);
    form->addRow("Name:", new QLineEdit);
    form->addRow("Age:", new QSpinBox);
    form->addRow(new QLabel("Notes:"), notes);
    form->addRow(okButton);
    \endcode

    In a narrow window a form can put each label above its field: see setRowWrapPolicy(). The fields grow to fill the
    form by default, as in the Fusion style of Qt, and setFieldGrowthPolicy() changes that.

    A form with labels in the left column, fields that fill the right column, a field that is taller than its label,
    and a button on a row of its own.

    \image widgets/qformlayout.png QFormLayout in the light color scheme

    \differences
    A new label for a field layout has no buddy. There is no \c takeRow(), no \c removeRow() for a widget or a layout, and no \c setSpacing()
    that is different from QLayout::setSpacing(). The form alignment only places the form when it is smaller than the space it has. The defaults
    are those of the Fusion style: the labels are on the left, and the fields grow.
    \enddifferences

    \sa QGridLayout, QBoxLayout, QLayout
*/

/*!
    \enum QFormLayout::FieldGrowthPolicy

    This enum says how the fields of a form take the room that is left.

    \value FieldsStayAtSizeHint The fields keep their size hint.
    \value ExpandingFieldsGrow The fields whose size policy is expanding grow, and the others keep their size hint.
    \value AllNonFixedFieldsGrow Every field that is not fixed in width grows to fill the column.
*/

/*!
    \enum QFormLayout::RowWrapPolicy

    This enum says when a label is put above its field instead of before it.

    \value DontWrapRows Labels are always before their field.
    \value WrapLongRows A label goes above its field when the form is too narrow for both side by side.
    \value WrapAllRows Labels are always above their field.
*/

/*!
    \enum QFormLayout::ItemRole

    This enum says what an item is in its row.

    \value LabelRole The label of the row.
    \value FieldRole The field of the row.
    \value SpanningRole The only item of a row, which takes the width of the form.
*/

/*!
    Constructs a form layout for \a parent, with no rows.
*/
QFormLayout::QFormLayout(QWidget *parent) : QLayout(parent) {}

/*!
    Destroys the layout. The widgets that are in it stay.
*/
QFormLayout::~QFormLayout() {
    // A layout that is deleted leaves the layout it is in.
    if (auto *parentLayout = dynamic_cast<QLayout *>(parent()))
        parentLayout->removeItem(this);
    for (Row &row : m_rows) {
        if (row.labelOwned)
            delete row.label;
        if (row.fieldOwned)
            delete row.field;
    }
}

QWidget *QFormLayout::newLabel(const QString &text) {
    auto *label = new QLabel(text);
    addChildWidget(label);
    return label;
}

int QFormLayout::insertEmptyRow(int row) {
    row = std::clamp(row, 0, rowCount());
    m_rows.insert(m_rows.begin() + row, Row());
    return row;
}

// Puts `item` in the slot of the role; the slot must be free.
void QFormLayout::setItem(int row, ItemRole role, QLayoutItem *item, bool owned) {
    Row &r = m_rows[static_cast<std::size_t>(row)];
    if (role == LabelRole) {
        r.label = item;
        r.labelOwned = owned;
    } else {
        r.field = item;
        r.fieldOwned = owned;
        r.spanning = role == SpanningRole;
    }
    invalidate();
}

/*!
    Adds a row with \a label before \a field. The form takes over both widgets.

    \sa insertRow()
*/
void QFormLayout::addRow(QWidget *label, QWidget *field) { insertRow(rowCount(), label, field); }

/*!
    \overload

    Adds a row with \a label before the layout \a field.
*/
void QFormLayout::addRow(QWidget *label, QLayout *field) { insertRow(rowCount(), label, field); }

/*!
    \overload

    Adds a row with a new label that has \a labelText before \a field.
*/
void QFormLayout::addRow(const QString &labelText, QWidget *field) { insertRow(rowCount(), labelText, field); }

/*!
    \overload

    Adds a row with a new label that has \a labelText before the layout \a field.
*/
void QFormLayout::addRow(const QString &labelText, QLayout *field) { insertRow(rowCount(), labelText, field); }

/*!
    \overload

    Adds a row with only \a widget, as wide as the form.
*/
void QFormLayout::addRow(QWidget *widget) { insertRow(rowCount(), widget); }

/*!
    \overload

    Adds a row with only \a layout, as wide as the form.
*/
void QFormLayout::addRow(QLayout *layout) { insertRow(rowCount(), layout); }

/*!
    Inserts a row at \a row, with \a label before \a field; rows from \a row on move down. \a row is brought into the
    range 0 to rowCount().

    \sa addRow(), removeRow()
*/
void QFormLayout::insertRow(int row, QWidget *label, QWidget *field) {
    row = insertEmptyRow(row);
    setWidget(row, LabelRole, label);
    setWidget(row, FieldRole, field);
}

/*!
    \overload

    Inserts a row at \a row, with \a label before the layout \a field.
*/
void QFormLayout::insertRow(int row, QWidget *label, QLayout *field) {
    row = insertEmptyRow(row);
    setWidget(row, LabelRole, label);
    setLayout(row, FieldRole, field);
}

/*!
    \overload

    Inserts a row at \a row, with a new label that has \a labelText before \a field. The label is the buddy of \a field.
*/
void QFormLayout::insertRow(int row, const QString &labelText, QWidget *field) {
    QWidget *label = labelText.isEmpty() ? nullptr : newLabel(labelText);
    // As in Qt: the new label is the buddy of the field, so that a mnemonic of the text works.
    if (auto *l = qobject_cast<QLabel *>(label))
        l->setBuddy(field);
    insertRow(row, label, field);
}

/*!
    \overload

    Inserts a row at \a row, with a new label that has \a labelText before the layout \a field.
*/
void QFormLayout::insertRow(int row, const QString &labelText, QLayout *field) {
    insertRow(row, labelText.isEmpty() ? nullptr : newLabel(labelText), field);
}

/*!
    \overload

    Inserts a row at \a row with only \a widget, as wide as the form.
*/
void QFormLayout::insertRow(int row, QWidget *widget) {
    row = insertEmptyRow(row);
    setWidget(row, SpanningRole, widget);
}

/*!
    \overload

    Inserts a row at \a row with only \a layout, as wide as the form.
*/
void QFormLayout::insertRow(int row, QLayout *layout) {
    row = insertEmptyRow(row);
    setLayout(row, SpanningRole, layout);
}

/*!
    Removes the row \a row, and deletes the widgets and layouts in it. Does nothing if there is no such row.

    \sa insertRow()
*/
void QFormLayout::removeRow(int row) {
    if (row < 0 || row >= rowCount())
        return;
    const Row r = m_rows[static_cast<std::size_t>(row)];
    m_rows.erase(m_rows.begin() + row);
    invalidate();
    for (QLayoutItem *item : {r.label, r.field}) {
        if (!item)
            continue;
        QWidget *widget = item->widget();
        QLayout *inner = item->layout();
        if (item == r.label ? r.labelOwned : r.fieldOwned)
            delete item;
        delete widget;
        delete inner;
    }
}

namespace {

// Shows or hides the widget of `item`, or the widgets of its layout.
void showItem(QLayoutItem *item, bool on) {
    if (!item)
        return;
    if (QWidget *widget = item->widget())
        widget->setVisible(on);
    if (QLayout *layout = item->layout())
        for (int i = 0; i < layout->count(); ++i)
            showItem(layout->itemAt(i), on);
}

} // namespace

int QFormLayout::rowOf(QWidget *widget) const {
    int row = -1;
    ItemRole role = LabelRole;
    getWidgetPosition(widget, &row, &role);
    return row;
}

int QFormLayout::rowOf(QLayout *layout) const {
    int row = -1;
    ItemRole role = LabelRole;
    getLayoutPosition(layout, &row, &role);
    return row;
}

/*!
    \overload
    \since 6.0

    Removes the row that holds \a widget, and deletes its widgets and layouts.
*/
void QFormLayout::removeRow(QWidget *widget) { removeRow(rowOf(widget)); }

/*!
    \overload
    \since 6.0

    Removes the row that holds \a layout, and deletes its widgets and layouts.
*/
void QFormLayout::removeRow(QLayout *layout) { removeRow(rowOf(layout)); }

/*!
    \class QFormLayout::TakeRowResult
    \inmodule NtWidgets
    \since 6.0
    \brief The QFormLayout::TakeRowResult struct holds the items of a row that takeRow() took out.

    \differences
    None.
    \enddifferences
*/

/*!
    \variable QFormLayout::TakeRowResult::labelItem
    \brief The label of the row, or \c nullptr.
*/

/*!
    \variable QFormLayout::TakeRowResult::fieldItem
    \brief The field of the row, or the item that spans it; \c nullptr if there was none.
*/

/*!
    \since 6.0

    Removes the row \a row without deleting anything, and returns its items, which the caller owns. The widgets
    keep their parent. Both items are \c nullptr if there is no such row.

    \code
    const QFormLayout::TakeRowResult row = form->takeRow(0);
    delete row.labelItem;
    delete row.fieldItem;
    \endcode
*/
QFormLayout::TakeRowResult QFormLayout::takeRow(int row) {
    if (row < 0 || row >= rowCount())
        return {nullptr, nullptr};
    const Row r = m_rows[static_cast<std::size_t>(row)];
    m_rows.erase(m_rows.begin() + row);
    invalidate();
    return {r.label, r.field};
}

/*!
    \overload
    \since 6.0

    Removes the row that holds \a widget without deleting anything, and returns its items.
*/
QFormLayout::TakeRowResult QFormLayout::takeRow(QWidget *widget) { return takeRow(rowOf(widget)); }

/*!
    \overload
    \since 6.0

    Removes the row that holds \a layout without deleting anything, and returns its items.
*/
QFormLayout::TakeRowResult QFormLayout::takeRow(QLayout *layout) { return takeRow(rowOf(layout)); }

/*!
    \since 6.0

    Shows the row \a row if \a on is \c true, or hides it: its widgets are shown or hidden, and a hidden row takes no
    room.
*/
void QFormLayout::setRowVisible(int row, bool on) {
    if (row < 0 || row >= rowCount())
        return;
    Row &r = m_rows[static_cast<std::size_t>(row)];
    r.visible = on;
    showItem(r.label, on);
    showItem(r.field, on);
    invalidate();
}

/*!
    \overload
    \since 6.0

    Shows or hides, as \a on says, the row that holds \a widget.
*/
void QFormLayout::setRowVisible(QWidget *widget, bool on) { setRowVisible(rowOf(widget), on); }

/*!
    \overload
    \since 6.0

    Shows or hides, as \a on says, the row that holds \a layout.
*/
void QFormLayout::setRowVisible(QLayout *layout, bool on) { setRowVisible(rowOf(layout), on); }

/*!
    \since 6.0

    Returns \c true unless setRowVisible() hid the row \a row; \c false for a row that does not exist.
*/
bool QFormLayout::isRowVisible(int row) const {
    return row >= 0 && row < rowCount() && m_rows[static_cast<std::size_t>(row)].visible;
}

/*!
    \overload
    \since 6.0

    Returns whether the row that holds \a widget is visible.
*/
bool QFormLayout::isRowVisible(QWidget *widget) const { return isRowVisible(rowOf(widget)); }

/*!
    \overload
    \since 6.0

    Returns whether the row that holds \a layout is visible.
*/
bool QFormLayout::isRowVisible(QLayout *layout) const { return isRowVisible(rowOf(layout)); }

/*!
    Puts \a widget in the row \a row with the given \a role. The row may be rowCount(), which adds a row. Nothing
    happens if the row is out of range or the role is taken in it.

    \sa setLayout(), itemAt()
*/
void QFormLayout::setWidget(int row, ItemRole role, QWidget *widget) {
    if (!widget)
        return;
    if (row < 0 || row > rowCount()) {
        qWarning("QFormLayout::setWidget: row %d is out of range", row);
        return;
    }
    if (row == rowCount())
        insertEmptyRow(row);
    const Row &r = m_rows[static_cast<std::size_t>(row)];
    if ((role == LabelRole && r.label) || (role != LabelRole && r.field) || (role == SpanningRole && r.label)) {
        qWarning("QFormLayout::setWidget: the row already has an item for that role");
        return;
    }
    addChildWidget(widget);
    setItem(row, role, new QWidgetItem(widget), true);
}

/*!
    Puts \a layout in the row \a row with the given \a role; see setWidget(). The layout becomes a child of this one.

    \sa setWidget()
*/
void QFormLayout::setLayout(int row, ItemRole role, QLayout *layout) {
    if (!layout)
        return;
    if (row < 0 || row > rowCount()) {
        qWarning("QFormLayout::setLayout: row %d is out of range", row);
        return;
    }
    if (layout->parent() && layout->parent() != this) {
        qWarning("QFormLayout::setLayout: the layout already has a parent");
        return;
    }
    if (row == rowCount())
        insertEmptyRow(row);
    const Row &r = m_rows[static_cast<std::size_t>(row)];
    if ((role == LabelRole && r.label) || (role != LabelRole && r.field) || (role == SpanningRole && r.label)) {
        qWarning("QFormLayout::setLayout: the row already has an item for that role");
        return;
    }
    layout->QObject::setParent(this);
    layout->reparentChildWidgets();
    setItem(row, role, layout, false);
}

/*!
    \fn int QFormLayout::rowCount() const

    Returns the number of rows.
*/

/*!
    Returns the item in the row \a row with the given \a role, or \c nullptr if there is none.
*/
QLayoutItem *QFormLayout::itemAt(int row, ItemRole role) const {
    if (row < 0 || row >= rowCount())
        return nullptr;
    const Row &r = m_rows[static_cast<std::size_t>(row)];
    if (role == LabelRole)
        return r.label;
    if (role == FieldRole)
        return r.spanning ? nullptr : r.field;
    return r.spanning ? r.field : nullptr;
}

/*!
    Finds the row and the role of \a widget and stores them in \a row and \a role. They are -1 if the widget is not
    in the form.

    \sa getLayoutPosition()
*/
void QFormLayout::getWidgetPosition(QWidget *widget, int *row, ItemRole *role) const {
    for (int i = 0; i < rowCount(); ++i)
        for (ItemRole r : {LabelRole, FieldRole, SpanningRole}) {
            const QLayoutItem *item = itemAt(i, r);
            if (item && item->widget() == widget) {
                if (row)
                    *row = i;
                if (role)
                    *role = r;
                return;
            }
        }
    if (row)
        *row = -1;
    if (role)
        *role = LabelRole;
}

/*!
    Finds the row and the role of \a layout and stores them in \a row and \a role. They are -1 if the layout is not
    in the form.

    \sa getWidgetPosition()
*/
void QFormLayout::getLayoutPosition(QLayout *layout, int *row, ItemRole *role) const {
    for (int i = 0; i < rowCount(); ++i)
        for (ItemRole r : {LabelRole, FieldRole, SpanningRole}) {
            QLayoutItem *item = itemAt(i, r);
            if (item && item->layout() == layout) {
                if (row)
                    *row = i;
                if (role)
                    *role = r;
                return;
            }
        }
    if (row)
        *row = -1;
    if (role)
        *role = LabelRole;
}

/*!
    Returns the label of the row that has \a field, or \c nullptr if there is none.
*/
QWidget *QFormLayout::labelForField(QWidget *field) const {
    for (const Row &r : m_rows)
        if (!r.spanning && r.field && r.field->widget() == field && r.label)
            return r.label->widget();
    return nullptr;
}

/*!
    \overload

    Returns the label of the row that has the layout \a field, or \c nullptr if there is none.
*/
QWidget *QFormLayout::labelForField(QLayout *field) const {
    for (const Row &r : m_rows)
        if (!r.spanning && r.field && r.field->layout() == field && r.label)
            return r.label->widget();
    return nullptr;
}

/*!
    \fn QFormLayout::FieldGrowthPolicy QFormLayout::fieldGrowthPolicy() const

    Returns how the fields take the room that is left. The default is \c AllNonFixedFieldsGrow, as in the Fusion style.

    \sa setFieldGrowthPolicy()
*/

/*!
    Sets how the fields take the room that is left to \a policy.

    \sa fieldGrowthPolicy()
*/
void QFormLayout::setFieldGrowthPolicy(FieldGrowthPolicy policy) {
    m_growth = policy;
    invalidate();
}

/*!
    \fn QFormLayout::RowWrapPolicy QFormLayout::rowWrapPolicy() const

    Returns when a label is put above its field. The default is \c DontWrapRows.

    \sa setRowWrapPolicy()
*/

/*!
    Sets when a label is put above its field to \a policy.

    \sa rowWrapPolicy()
*/
void QFormLayout::setRowWrapPolicy(RowWrapPolicy policy) {
    m_wrap = policy;
    invalidate();
}

/*!
    \fn Qt::Alignment QFormLayout::labelAlignment() const

    Returns how the labels are placed in their column. The default is \c Qt::AlignLeft.

    \sa setLabelAlignment()
*/

/*!
    Sets how the labels are placed in their column to \a alignment, one of \c Qt::AlignLeft, \c Qt::AlignRight and
    \c Qt::AlignHCenter. A label that is above its field is always at the left.

    \sa labelAlignment()
*/
void QFormLayout::setLabelAlignment(Qt::Alignment alignment) {
    m_labelAlignment = alignment;
    invalidate();
}

/*!
    \fn Qt::Alignment QFormLayout::formAlignment() const

    Returns where the form is put when it is smaller than the space it has. The default is
    \c{Qt::AlignLeft | Qt::AlignTop}.

    \sa setFormAlignment()
*/

/*!
    Sets where the form is put when it does not fill the space it has to \a alignment.

    \sa formAlignment()
*/
void QFormLayout::setFormAlignment(Qt::Alignment alignment) {
    m_formAlignment = alignment;
    invalidate();
}

/*!
    \since 6.3

    Sets fieldGrowthPolicy() back to its default, QFormLayout::AllNonFixedFieldsGrow.
*/
void QFormLayout::resetFieldGrowthPolicy() { setFieldGrowthPolicy(AllNonFixedFieldsGrow); }

/*!
    \since 6.3

    Sets rowWrapPolicy() back to its default, QFormLayout::DontWrapRows.
*/
void QFormLayout::resetRowWrapPolicy() { setRowWrapPolicy(DontWrapRows); }

/*!
    \since 6.3

    Sets labelAlignment() back to its default, \c Qt::AlignLeft.
*/
void QFormLayout::resetLabelAlignment() { setLabelAlignment(Qt::AlignLeft); }

/*!
    \since 6.3

    Sets formAlignment() back to its default, \c{Qt::AlignLeft | Qt::AlignTop}.
*/
void QFormLayout::resetFormAlignment() { setFormAlignment(Qt::AlignLeft | Qt::AlignTop); }

/*!
    Returns the space between the label column and the field column: the one that setHorizontalSpacing() set, or
    else spacing().

    \sa setHorizontalSpacing()
*/
int QFormLayout::horizontalSpacing() const { return m_horizontalSpacing >= 0 ? m_horizontalSpacing : spacing(); }

/*!
    Sets the space between the label column and the field column to \a spacing.

    \sa horizontalSpacing()
*/
void QFormLayout::setHorizontalSpacing(int spacing) {
    m_horizontalSpacing = spacing;
    invalidate();
}

/*!
    Returns the space between the rows, and between a label and its field above it: the one that
    setVerticalSpacing() set, or else spacing().

    \sa setVerticalSpacing()
*/
int QFormLayout::verticalSpacing() const { return m_verticalSpacing >= 0 ? m_verticalSpacing : spacing(); }

/*!
    Sets the space between the rows to \a spacing.

    \sa verticalSpacing()
*/
void QFormLayout::setVerticalSpacing(int spacing) {
    m_verticalSpacing = spacing;
    invalidate();
}

/*!
    \reimp

    Adds \a item as a row of its own, as wide as the form.
*/
void QFormLayout::addItem(QLayoutItem *item) {
    if (!item)
        return;
    const int row = insertEmptyRow(rowCount());
    setItem(row, SpanningRole, item, item->layout() == nullptr);
}

/*!
    \reimp
*/
int QFormLayout::count() const {
    int n = 0;
    for (const Row &r : m_rows)
        n += (r.label ? 1 : 0) + (r.field ? 1 : 0);
    return n;
}

/*!
    \reimp
*/
QLayoutItem *QFormLayout::itemAt(int index) const {
    if (index < 0)
        return nullptr;
    for (const Row &r : m_rows)
        for (QLayoutItem *item : {r.label, r.field})
            if (item && index-- == 0)
                return item;
    return nullptr;
}

/*!
    \reimp
*/
QLayoutItem *QFormLayout::takeAt(int index) {
    if (index < 0)
        return nullptr;
    for (std::size_t i = 0; i < m_rows.size(); ++i) {
        Row &r = m_rows[i];
        if (r.label && index-- == 0) {
            QLayoutItem *item = r.label;
            r.label = nullptr;
            if (!r.field)
                m_rows.erase(m_rows.begin() + static_cast<std::ptrdiff_t>(i));
            return item;
        }
        if (r.field && index-- == 0) {
            QLayoutItem *item = r.field;
            r.field = nullptr;
            r.spanning = false;
            if (!r.label)
                m_rows.erase(m_rows.begin() + static_cast<std::ptrdiff_t>(i));
            return item;
        }
    }
    return nullptr;
}

// What the form needs of a row.
struct QFormLayout::Metrics {
    struct RowSizes {
        const Row *row;
        bool wrapped;
        QSize labelHint, labelMin, fieldHint, fieldMin;
        int hintHeight, minHeight, maxHeight;
        bool expands;
    };
    std::vector<RowSizes> rows;
    int labelHint = 0, labelMin = 0;     // the label column, over all the labels
    int fieldHint = 0, fieldMin = 0;     // the field column, likewise
    int wrappedHint = 0, wrappedMin = 0; // the widest of the wrapped and the spanning rows
};

// Whether the row has its label above its field in a form of the given width, whose label column is labelWidth wide.
bool QFormLayout::wraps(const Row &row, int width, int labelWidth) const {
    if (row.spanning || !row.label || absent(row.label) || absent(row.field))
        return false;
    if (m_wrap == WrapAllRows)
        return true;
    return m_wrap == WrapLongRows && labelWidth + horizontalSpacing() + minimumOf(row.field).width() > width;
}

QFormLayout::Metrics QFormLayout::measure(int width) const {
    Metrics m;
    int widest = 0;
    for (const Row &r : m_rows)
        if (!r.spanning)
            widest = std::max(widest, hintOf(r.label).width());
    const int vs = verticalSpacing();
    for (const Row &r : m_rows) {
        if (absent(r.label) && absent(r.field))
            continue;
        Metrics::RowSizes s{};
        s.row = &r;
        s.wrapped = wraps(r, width, widest);
        s.labelHint = hintOf(r.label);
        s.labelMin = minimumOf(r.label);
        s.fieldHint = hintOf(r.field);
        s.fieldMin = minimumOf(r.field);
        s.expands = r.field && !r.field->isEmpty() && (r.field->expandingDirections() & Qt::Vertical);
        const int fieldMax = r.field && !r.field->isEmpty() ? r.field->maximumSize().height() : 0;
        s.maxHeight = fieldMax;
        if (s.wrapped) {
            s.maxHeight = fieldMax >= QLAYOUTSIZE_MAX ? QLAYOUTSIZE_MAX : s.labelHint.height() + vs + fieldMax;
            s.hintHeight = s.labelHint.height() + vs + s.fieldHint.height();
            s.minHeight = s.labelMin.height() + vs + s.fieldMin.height();
            m.wrappedHint = std::max({m.wrappedHint, s.labelHint.width(), s.fieldHint.width()});
            m.wrappedMin = std::max({m.wrappedMin, s.labelMin.width(), s.fieldMin.width()});
        } else if (r.spanning) {
            s.hintHeight = s.fieldHint.height();
            s.minHeight = s.fieldMin.height();
            m.wrappedHint = std::max(m.wrappedHint, s.fieldHint.width());
            m.wrappedMin = std::max(m.wrappedMin, s.fieldMin.width());
        } else {
            s.hintHeight = std::max(s.labelHint.height(), s.fieldHint.height());
            s.minHeight = std::max(s.labelMin.height(), s.fieldMin.height());
            m.fieldHint = std::max(m.fieldHint, s.fieldHint.width());
            m.fieldMin = std::max(m.fieldMin, s.fieldMin.width());
        }
        // The label column is as wide as the widest label, also when its row is wrapped.
        if (!r.spanning) {
            m.labelHint = std::max(m.labelHint, s.labelHint.width());
            m.labelMin = std::max(m.labelMin, s.labelMin.width());
        }
        m.rows.push_back(s);
    }
    return m;
}

// The columns: the labels get what they ask for as long as the fields keep their minimum.
int QFormLayout::labelColumn(const Metrics &m, int width) const {
    const int hs = horizontalSpacing();
    if (width < m.labelHint + hs + m.fieldMin)
        return std::max(m.labelMin, width - hs - m.fieldMin);
    return m.labelHint;
}

// The width of a field that may have `available`.
int QFormLayout::fieldWidth(const QLayoutItem *item, bool spanning, int available) const {
    const QSize hint = item->sizeHint(), mn = item->minimumSize(), mx = item->maximumSize();
    const bool grows = spanning || m_growth == AllNonFixedFieldsGrow ||
                       (m_growth == ExpandingFieldsGrow && (item->expandingDirections() & Qt::Horizontal));
    const int wanted = grows ? available : std::min(hint.width(), available);
    return std::clamp(wanted, mn.width(), std::max(mn.width(), mx.width()));
}

// Gives the labels and fields whose height depends on their width the heights for the widths they get in a form that
// is `width` wide, and the rows the heights that follow.
void QFormLayout::fit(Metrics &m, int width) const {
    const int labelWidth = labelColumn(m, width);
    const int fieldAvailable = std::max(0, width - labelWidth - horizontalSpacing());
    const int vs = verticalSpacing();
    const auto set = [](const QLayoutItem *item, int itemWidth, QSize &hint, QSize &least) {
        least.setHeight(QtPrivate::heightAt(item, itemWidth, true));
        hint.setHeight(std::max(least.height(), QtPrivate::heightAt(item, itemWidth, false)));
    };
    for (auto &s : m.rows) {
        const Row &row = *s.row;
        bool changed = false;
        if (!row.spanning && !absent(row.label) && row.label->hasHeightForWidth()) {
            set(row.label, std::min(s.wrapped ? width : labelWidth, s.labelHint.width()), s.labelHint, s.labelMin);
            changed = true;
        }
        if (!absent(row.field) && row.field->hasHeightForWidth()) {
            const int room = s.wrapped || row.spanning ? width : fieldAvailable;
            set(row.field, fieldWidth(row.field, row.spanning, room), s.fieldHint, s.fieldMin);
            s.maxHeight = std::max(s.maxHeight, s.fieldHint.height());
            changed = true;
        }
        if (!changed)
            continue;
        if (s.wrapped) {
            s.hintHeight = s.labelHint.height() + vs + s.fieldHint.height();
            s.minHeight = s.labelMin.height() + vs + s.fieldMin.height();
            if (s.maxHeight < QLAYOUTSIZE_MAX)
                s.maxHeight = std::max(s.maxHeight, s.hintHeight);
        } else if (row.spanning) {
            s.hintHeight = s.fieldHint.height();
            s.minHeight = s.fieldMin.height();
        } else {
            s.hintHeight = std::max(s.labelHint.height(), s.fieldHint.height());
            s.minHeight = std::max(s.labelMin.height(), s.fieldMin.height());
        }
    }
}

/*!
    \reimp

    Returns \c true if the height of any label or field of the form depends on its width.
*/
bool QFormLayout::hasHeightForWidth() const {
    const QtPrivate::LayoutMemo::Scope pass;
    return std::any_of(m_rows.begin(), m_rows.end(), [](const Row &r) {
        return (!absent(r.label) && r.label->hasHeightForWidth()) || (!absent(r.field) && r.field->hasHeightForWidth());
    });
}

int QFormLayout::heightAtWidth(int w, bool minimum) const {
    const QtPrivate::LayoutMemo::Scope pass;
    if (!hasHeightForWidth())
        return -1;
    const QMargins margins = contentsMargins();
    const int inner = std::max(0, w - margins.left() - margins.right());
    Metrics m = measure(inner);
    fit(m, inner);
    int height = std::max(0, static_cast<int>(m.rows.size()) - 1) * verticalSpacing();
    for (const auto &s : m.rows)
        height += minimum ? s.minHeight : s.hintHeight;
    return height + margins.top() + margins.bottom();
}

/*!
    \reimp

    Returns the height that the form would like to have if it is \a w wide, or -1 if nothing in it has a height that
    depends on its width.
*/
int QFormLayout::heightForWidth(int w) const { return heightAtWidth(w, false); }

/*!
    \reimp

    Returns the least height of the form if it is \a w wide, or -1 if nothing in it has a height that depends on its
    width.
*/
int QFormLayout::minimumHeightForWidth(int w) const { return heightAtWidth(w, true); }

// The size the form needs: for the hint, as the rows are laid out when there is room; for the minimum, as they are
// when there is none, which wraps the rows that the policy lets wrap.
QSize QFormLayout::total(bool minimum) const {
    const QtPrivate::LayoutMemo::Scope pass;
    const int hs = horizontalSpacing(), vs = verticalSpacing();
    // A width of 0 is too narrow for any row, so it makes WrapLongRows wrap them all.
    const Metrics m = measure(minimum ? 0 : QLAYOUTSIZE_MAX);
    int width = m.wrappedHint, height = 0;
    if (minimum)
        width = m.wrappedMin;
    bool twoColumns = false;
    for (const auto &s : m.rows)
        twoColumns = twoColumns || (!s.wrapped && !s.row->spanning);
    if (twoColumns) {
        const int columns = minimum ? m.labelMin + hs + m.fieldMin : m.labelHint + hs + m.fieldHint;
        width = std::max(width, columns);
    }
    for (const auto &s : m.rows)
        height += minimum ? s.minHeight : s.hintHeight;
    height += std::max(0, static_cast<int>(m.rows.size()) - 1) * vs;
    const QMargins margins = contentsMargins();
    return QSize(width + margins.left() + margins.right(), height + margins.top() + margins.bottom());
}

/*!
    \reimp
*/
QSize QFormLayout::sizeHint() const { return total(false); }

/*!
    \reimp
*/
QSize QFormLayout::minimumSize() const { return total(true); }

/*!
    \reimp
*/
Qt::Orientations QFormLayout::expandingDirections() const {
    const QtPrivate::LayoutMemo::Scope pass;
    Qt::Orientations directions;
    for (const Row &r : m_rows)
        for (const QLayoutItem *item : {r.label, r.field})
            if (item && !item->isEmpty())
                directions |= item->expandingDirections();
    return directions;
}

/*!
    \reimp
*/
void QFormLayout::setGeometry(const QRect &rect) {
    const QtPrivate::LayoutMemo::Scope pass;
    QLayout::setGeometry(rect);
    const QRect r = rect.marginsRemoved(contentsMargins());
    const int hs = horizontalSpacing(), vs = verticalSpacing();
    Metrics m = measure(r.width());
    if (m.rows.empty())
        return;

    const int labelWidth = labelColumn(m, r.width());
    fit(m, r.width());
    const int fieldAvailable = std::max(0, r.width() - labelWidth - hs);

    std::vector<Cell> cells;
    for (const auto &s : m.rows) {
        Cell c{};
        c.item = nullptr;
        c.stretch = 0;
        c.min = s.minHeight;
        c.hint = std::max(s.hintHeight, s.minHeight);
        // A row grows only as far as its field can.
        c.max = s.expands ? std::max(c.hint, s.maxHeight) : c.hint;
        c.expansive = s.expands;
        c.empty = false;
        cells.push_back(c);
    }
    calculate(cells, r.height(), vs);

    // The widest a field goes, to place the form when it does not fill the space.
    int usedWidth = 0;
    int usedHeight = std::max(0, static_cast<int>(cells.size()) - 1) * vs;
    for (const Cell &c : cells)
        usedHeight += c.size;

    struct Placed {
        QLayoutItem *item;
        QRect rect;
    };
    std::vector<Placed> placed;
    int y = 0;
    for (std::size_t i = 0; i < m.rows.size(); ++i) {
        const auto &s = m.rows[i];
        const Row &row = *s.row;
        const int height = cells[i].size;
        if (s.wrapped) {
            const int labelHeight = s.labelHint.height();
            const int labelW = std::min(r.width(), s.labelHint.width());
            placed.push_back({row.label, QRect(0, y, labelW, labelHeight)});
            const int fieldHeight = std::max(0, height - labelHeight - vs);
            const int w = fieldWidth(row.field, false, r.width());
            const int h = std::min(fieldHeight, std::max(s.fieldMin.height(), row.field->maximumSize().height()));
            placed.push_back({row.field, QRect(0, y + labelHeight + vs, w, h)});
            usedWidth = std::max({usedWidth, labelW, w});
        } else if (row.spanning) {
            const int w = fieldWidth(row.field, true, r.width());
            const int h = std::min(height, std::max(s.fieldMin.height(), row.field->maximumSize().height()));
            placed.push_back({row.field, QRect(0, y, w, h)});
            usedWidth = std::max(usedWidth, w);
        } else {
            if (!absent(row.label)) {
                const QSize mx = row.label->maximumSize();
                const int w = std::min(labelWidth, std::max(s.labelMin.width(), s.labelHint.width()));
                int x = 0;
                if (m_labelAlignment & Qt::AlignRight)
                    x = labelWidth - w;
                else if (m_labelAlignment & Qt::AlignHCenter)
                    x = (labelWidth - w) / 2;
                const int h = std::min({height, mx.height(), labelHeightLimit(row.label, s.labelHint.height())});
                placed.push_back({row.label, QRect(x, y, w, std::max(h, std::min(height, s.labelMin.height())))});
            }
            if (!absent(row.field)) {
                const int w = fieldWidth(row.field, false, fieldAvailable);
                const int h = std::min(height, std::max(s.fieldMin.height(), row.field->maximumSize().height()));
                placed.push_back({row.field, QRect(labelWidth + hs, y, w, h)});
                usedWidth = std::max(usedWidth, labelWidth + hs + w);
            } else {
                usedWidth = std::max(usedWidth, labelWidth);
            }
        }
        y += height + vs;
    }

    int offsetX = 0, offsetY = 0;
    if (m_formAlignment & Qt::AlignRight)
        offsetX = std::max(0, r.width() - usedWidth);
    else if (m_formAlignment & Qt::AlignHCenter)
        offsetX = std::max(0, (r.width() - usedWidth) / 2);
    if (m_formAlignment & Qt::AlignBottom)
        offsetY = std::max(0, r.height() - usedHeight);
    else if (m_formAlignment & Qt::AlignVCenter)
        offsetY = std::max(0, (r.height() - usedHeight) / 2);
    for (const Placed &p : placed)
        p.item->setGeometry(p.rect.translated(r.left() + offsetX, r.top() + offsetY));
}

/*!
    \since 6.0

    Puts \a item at \a row in the role \a role; the layout takes ownership of it. Rows are added up to \a row; a
    row that has an item in that role already is left alone.
*/
void QFormLayout::setItem(int row, ItemRole role, QLayoutItem *item) {
    if (row < 0 || !item)
        return;
    while (row >= rowCount())
        insertEmptyRow(rowCount());
    const Row &r = m_rows[static_cast<std::size_t>(row)];
    if (role == LabelRole ? r.label != nullptr : r.field != nullptr) {
        qWarning("QFormLayout::setItem: row %d has an item in that role already", row);
        return;
    }
    if (QWidget *w = item->widget())
        addChildWidget(w);
    setItem(row, role, item, true);
}

/*!
    \since 6.0

    Puts in \a rowPtr and \a rolePtr the row and role of the item at \a index, or -1 for a row there is not.
*/
void QFormLayout::getItemPosition(int index, int *rowPtr, ItemRole *rolePtr) const {
    int row = -1;
    ItemRole role = LabelRole;
    int i = 0;
    for (std::size_t r = 0; r < m_rows.size() && row < 0; ++r) {
        const Row &entry = m_rows[r];
        if (entry.label && i++ == index) {
            row = static_cast<int>(r);
            role = LabelRole;
        } else if (entry.field && i++ == index) {
            row = static_cast<int>(r);
            role = entry.spanning ? SpanningRole : FieldRole;
        }
    }
    if (rowPtr)
        *rowPtr = row;
    if (rolePtr)
        *rolePtr = role;
}

QLayoutItem *QFormLayout::replaceAt(int index, QLayoutItem *item) {
    int i = 0;
    for (Row &r : m_rows) {
        for (QLayoutItem **slot : {&r.label, &r.field}) {
            if (*slot && i++ == index) {
                QLayoutItem *old = *slot;
                *slot = item;
                if (slot == &r.label)
                    r.labelOwned = true;
                else
                    r.fieldOwned = true;
                return old;
            }
        }
    }
    return nullptr;
}

// Writes the rows of the layout to the debug output.
void QFormLayout::dump() const {
    for (std::size_t r = 0; r < m_rows.size(); ++r)
        qDebug() << "row" << r << "label" << static_cast<const void *>(m_rows[r].label) << "field"
                 << static_cast<const void *>(m_rows[r].field);
}

#include "moc_qformlayout.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
