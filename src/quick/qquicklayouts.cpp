// MIT License - see LICENSE
#include "qquicklayouts_p.h"

#include <QtQml/qqml.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <utility>

namespace {
constexpr qreal infinity = std::numeric_limits<qreal>::infinity();

qreal clampSize(qreal value, qreal minimum, qreal maximum) { return std::max(minimum, std::min(value, maximum)); }
} // namespace

// ---- QQuickLayoutAttached ----

QQuickLayoutAttached::QQuickLayoutAttached(QObject *object)
    : QObject(object), m_maximumWidth(infinity), m_maximumHeight(infinity) {}

void QQuickLayoutAttached::invalidate() {
    auto *item = qobject_cast<QQuickItem *>(parent());
    if (!item)
        return;
    if (auto *layout = qobject_cast<QQuickLayout *>(item->parentItem()))
        layout->invalidate();
}

#define NT_LAYOUT_SETTER(Type, Name, member, signal)                                                                   \
    void QQuickLayoutAttached::Name(Type value) {                                                                      \
        if (member == value)                                                                                           \
            return;                                                                                                    \
        member = value;                                                                                                \
        emit signal();                                                                                                 \
        invalidate();                                                                                                  \
    }

NT_LAYOUT_SETTER(qreal, setMinimumWidth, m_minimumWidth, minimumWidthChanged)
NT_LAYOUT_SETTER(qreal, setMinimumHeight, m_minimumHeight, minimumHeightChanged)
NT_LAYOUT_SETTER(qreal, setPreferredWidth, m_preferredWidth, preferredWidthChanged)
NT_LAYOUT_SETTER(qreal, setPreferredHeight, m_preferredHeight, preferredHeightChanged)
NT_LAYOUT_SETTER(qreal, setMaximumWidth, m_maximumWidth, maximumWidthChanged)
NT_LAYOUT_SETTER(qreal, setMaximumHeight, m_maximumHeight, maximumHeightChanged)
NT_LAYOUT_SETTER(int, setRow, m_row, rowChanged)
NT_LAYOUT_SETTER(int, setColumn, m_column, columnChanged)
NT_LAYOUT_SETTER(Qt::Alignment, setAlignment, m_alignment, alignmentChanged)
NT_LAYOUT_SETTER(int, setHorizontalStretchFactor, m_horizontalStretch, horizontalStretchFactorChanged)
NT_LAYOUT_SETTER(int, setVerticalStretchFactor, m_verticalStretch, verticalStretchFactorChanged)
#undef NT_LAYOUT_SETTER

void QQuickLayoutAttached::setRowSpan(int span) {
    span = std::max(span, 1);
    if (m_rowSpan == span)
        return;
    m_rowSpan = span;
    emit rowSpanChanged();
    invalidate();
}

void QQuickLayoutAttached::setColumnSpan(int span) {
    span = std::max(span, 1);
    if (m_columnSpan == span)
        return;
    m_columnSpan = span;
    emit columnSpanChanged();
    invalidate();
}

// A layout inside a layout fills its cell unless it says otherwise.
bool QQuickLayoutAttached::fillWidth() const {
    return m_fillWidthSet ? m_fillWidth : qobject_cast<QQuickLayout *>(parent()) != nullptr;
}

void QQuickLayoutAttached::setFillWidth(bool fill) {
    m_fillWidthSet = true;
    if (m_fillWidth == fill)
        return;
    m_fillWidth = fill;
    emit fillWidthChanged();
    invalidate();
}

bool QQuickLayoutAttached::fillHeight() const {
    return m_fillHeightSet ? m_fillHeight : qobject_cast<QQuickLayout *>(parent()) != nullptr;
}

void QQuickLayoutAttached::setFillHeight(bool fill) {
    m_fillHeightSet = true;
    if (m_fillHeight == fill)
        return;
    m_fillHeight = fill;
    emit fillHeightChanged();
    invalidate();
}

void QQuickLayoutAttached::setMargins(qreal margins) {
    if (m_margins == margins)
        return;
    m_margins = margins;
    emit marginsChanged();
    if (!m_leftSet)
        emit leftMarginChanged();
    if (!m_topSet)
        emit topMarginChanged();
    if (!m_rightSet)
        emit rightMarginChanged();
    if (!m_bottomSet)
        emit bottomMarginChanged();
    invalidate();
}

#define NT_LAYOUT_MARGIN(Name, Reset, member, set, signal)                                                             \
    void QQuickLayoutAttached::Name(qreal margin) {                                                                    \
        const bool changed = !set || member != margin;                                                                 \
        member = margin;                                                                                               \
        set = true;                                                                                                    \
        if (changed) {                                                                                                 \
            emit signal();                                                                                             \
            invalidate();                                                                                              \
        }                                                                                                              \
    }                                                                                                                  \
    void QQuickLayoutAttached::Reset() {                                                                               \
        if (!set)                                                                                                      \
            return;                                                                                                    \
        set = false;                                                                                                   \
        emit signal();                                                                                                 \
        invalidate();                                                                                                  \
    }

NT_LAYOUT_MARGIN(setLeftMargin, resetLeftMargin, m_left, m_leftSet, leftMarginChanged)
NT_LAYOUT_MARGIN(setTopMargin, resetTopMargin, m_top, m_topSet, topMarginChanged)
NT_LAYOUT_MARGIN(setRightMargin, resetRightMargin, m_right, m_rightSet, rightMarginChanged)
NT_LAYOUT_MARGIN(setBottomMargin, resetBottomMargin, m_bottom, m_bottomSet, bottomMarginChanged)
#undef NT_LAYOUT_MARGIN

// ---- QQuickLayout ----

QQuickLayout::QQuickLayout(QQuickItem *parent) : QQuickItem(parent) {}

QQuickLayout::~QQuickLayout() {
    for (QQuickItem *child : childItems())
        QQuickItemPrivate::get(child)->removeChangeListener(this);
}

QQuickLayoutAttached *QQuickLayout::qmlAttachedProperties(QObject *object) { return new QQuickLayoutAttached(object); }

QQuickLayout::Hints QQuickLayout::hints(QQuickItem *item, Qt::Orientation orientation) {
    const bool horizontal = orientation == Qt::Horizontal;
    auto *attached = qobject_cast<QQuickLayoutAttached *>(qmlAttachedPropertiesObject<QQuickLayout>(item, false));
    Hints h;
    const qreal implicit = horizontal ? item->implicitWidth() : item->implicitHeight();
    h.preferred = implicit;
    h.maximum = infinity;
    h.fill = qobject_cast<QQuickLayout *>(item) != nullptr;
    if (attached) {
        const qreal preferred = horizontal ? attached->preferredWidth() : attached->preferredHeight();
        if (preferred >= 0)
            h.preferred = preferred;
        h.minimum = horizontal ? attached->minimumWidth() : attached->minimumHeight();
        h.maximum = horizontal ? attached->maximumWidth() : attached->maximumHeight();
        h.fill = horizontal ? attached->fillWidth() : attached->fillHeight();
        h.stretch = horizontal ? attached->horizontalStretchFactor() : attached->verticalStretchFactor();
        h.marginBefore = horizontal ? attached->leftMargin() : attached->topMargin();
        h.marginAfter = horizontal ? attached->rightMargin() : attached->bottomMargin();
    }
    h.maximum = std::max(h.maximum, h.minimum);
    h.preferred = clampSize(h.preferred, h.minimum, h.maximum);
    // An item that does not fill keeps its preferred size.
    if (!h.fill) {
        h.minimum = h.preferred;
        h.maximum = h.preferred;
    }
    return h;
}

QList<qreal> QQuickLayout::distribute(const QList<Hints> &items, qreal available, qreal spacing) {
    QList<qreal> sizes;
    if (items.isEmpty())
        return sizes;
    qreal space = available - spacing * static_cast<qreal>(items.size() - 1);
    qreal total = 0;
    for (const Hints &h : items) {
        sizes.append(h.preferred);
        total += h.preferred;
        space -= h.marginBefore + h.marginAfter;
    }
    if (space > total) {
        // Grow the items that fill, by their stretch factors, up to their maximum sizes.
        qreal extra = space - total;
        for (int round = 0; round < 32 && extra > 1e-9; ++round) {
            qreal weights = 0;
            for (qsizetype i = 0; i < items.size(); ++i)
                if (items[i].fill && sizes[i] < items[i].maximum)
                    weights += items[i].stretch >= 0 ? items[i].stretch : 1;
            if (weights <= 0)
                break;
            qreal used = 0;
            for (qsizetype i = 0; i < items.size(); ++i) {
                if (!items[i].fill || sizes[i] >= items[i].maximum)
                    continue;
                const qreal weight = items[i].stretch >= 0 ? items[i].stretch : 1;
                const qreal grown = std::min(sizes[i] + extra * weight / weights, items[i].maximum);
                used += grown - sizes[i];
                sizes[i] = grown;
            }
            extra -= used;
        }
    } else if (space < total) {
        // Shrink the items toward their minimum sizes, each by what it can give.
        qreal deficit = total - space;
        for (int round = 0; round < 32 && deficit > 1e-9; ++round) {
            qreal give = 0;
            for (qsizetype i = 0; i < items.size(); ++i)
                give += sizes[i] - items[i].minimum;
            if (give <= 1e-9)
                break;
            const qreal fraction = std::min(1.0, deficit / give);
            qreal taken = 0;
            for (qsizetype i = 0; i < items.size(); ++i) {
                const qreal cut = (sizes[i] - items[i].minimum) * fraction;
                sizes[i] -= cut;
                taken += cut;
            }
            deficit -= taken;
        }
    }
    return sizes;
}

void QQuickLayout::place(QQuickItem *item, const QRectF &cell, Qt::Alignment defaultAlignment) {
    auto *attached = qobject_cast<QQuickLayoutAttached *>(qmlAttachedPropertiesObject<QQuickLayout>(item, false));
    Qt::Alignment alignment = attached ? attached->alignment() : Qt::Alignment();
    if (!(alignment & Qt::AlignHorizontal_Mask))
        alignment |= defaultAlignment & Qt::AlignHorizontal_Mask;
    if (!(alignment & Qt::AlignVertical_Mask))
        alignment |= defaultAlignment & Qt::AlignVertical_Mask;
    const Hints hh = hints(item, Qt::Horizontal);
    const Hints vh = hints(item, Qt::Vertical);
    const QRectF inner = cell.adjusted(hh.marginBefore, vh.marginBefore, -hh.marginAfter, -vh.marginAfter);
    const qreal width = hh.fill ? clampSize(inner.width(), hh.minimum, hh.maximum)
                                : std::min(hh.preferred, std::max(inner.width(), hh.minimum));
    const qreal height = vh.fill ? clampSize(inner.height(), vh.minimum, vh.maximum)
                                 : std::min(vh.preferred, std::max(inner.height(), vh.minimum));
    qreal x = inner.x();
    if (alignment & Qt::AlignRight)
        x = inner.right() - width;
    else if (alignment & Qt::AlignHCenter)
        x = inner.x() + (inner.width() - width) / 2;
    qreal y = inner.y();
    if (alignment & Qt::AlignBottom)
        y = inner.bottom() - height;
    else if (alignment & Qt::AlignVCenter)
        y = inner.y() + (inner.height() - height) / 2;
    item->setPosition(QPointF(std::round(x), std::round(y)));
    item->setSize(QSizeF(width, height));
}

QList<QQuickItem *> QQuickLayout::layoutItems() const {
    QList<QQuickItem *> items;
    for (QQuickItem *child : childItems())
        if (includes(child))
            items.append(child);
    return items;
}

void QQuickLayout::invalidate() {
    if (!isComponentComplete() || m_inLayout)
        return;
    if (window())
        polish();
    else
        rearrange();
}

void QQuickLayout::rearrange() {
    if (m_inLayout)
        return;
    m_inLayout = true;
    const QList<QQuickItem *> items = layoutItems();
    const QRectF before(0, 0, width(), height());
    const QSizeF implicit = arrange(items, before);
    setImplicitSize(implicit.width(), implicit.height());
    // Taking its implicit size may have resized the layout: place the items again in the new size.
    if (QSizeF(width(), height()) != before.size())
        arrange(items, QRectF(0, 0, width(), height()));
    m_inLayout = false;
}

void QQuickLayout::watch(QQuickItem *child, bool on) {
    QQuickItemPrivate *cd = QQuickItemPrivate::get(child);
    if (on)
        cd->addChangeListener(this, QQuickItemChangeListener::Geometry | QQuickItemChangeListener::Visibility |
                                        QQuickItemChangeListener::ImplicitWidth |
                                        QQuickItemChangeListener::ImplicitHeight |
                                        QQuickItemChangeListener::SiblingOrder | QQuickItemChangeListener::Destroyed);
    else
        cd->removeChangeListener(this);
}

void QQuickLayout::componentComplete() {
    QQuickItem::componentComplete();
    rearrange();
}

void QQuickLayout::itemChange(ItemChange change, const ItemChangeData &value) {
    if (change == ItemChildAddedChange && value.item) {
        watch(value.item, true);
        invalidate();
    } else if (change == ItemChildRemovedChange && value.item) {
        watch(value.item, false);
        invalidate();
    }
    QQuickItem::itemChange(change, value);
}

void QQuickLayout::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size())
        invalidate();
}

void QQuickLayout::updatePolish() { rearrange(); }

void QQuickLayout::itemGeometryChanged(QQuickItem *item, const QRectF &oldGeometry) {
    if (!m_inLayout && item->size() != oldGeometry.size())
        invalidate();
}
void QQuickLayout::itemVisibilityChanged(QQuickItem *) { invalidate(); }
void QQuickLayout::itemImplicitWidthChanged(QQuickItem *) { invalidate(); }
void QQuickLayout::itemImplicitHeightChanged(QQuickItem *) { invalidate(); }
void QQuickLayout::itemSiblingOrderChanged(QQuickItem *) { invalidate(); }
void QQuickLayout::itemDestroyed(QQuickItem *item) { QQuickItemPrivate::get(item)->removeChangeListener(this); }

// ---- RowLayout and ColumnLayout ----

QQuickLinearLayout::QQuickLinearLayout(Qt::Orientation orientation, QQuickItem *parent)
    : QQuickLayout(parent), m_orientation(orientation) {}

void QQuickLinearLayout::setSpacing(qreal spacing) {
    if (m_spacing == spacing)
        return;
    m_spacing = spacing;
    emit spacingChanged();
    invalidate();
}

void QQuickLinearLayout::setLayoutDirection(Qt::LayoutDirection direction) {
    if (m_direction == direction)
        return;
    m_direction = direction;
    emit layoutDirectionChanged();
    invalidate();
}

void QQuickLinearLayout::setUniformCellSizes(bool uniform) {
    if (m_uniform == uniform)
        return;
    m_uniform = uniform;
    emit uniformCellSizesChanged();
    invalidate();
}

QSizeF QQuickLinearLayout::arrange(const QList<QQuickItem *> &items, const QRectF &rect) {
    const bool horizontal = m_orientation == Qt::Horizontal;
    const Qt::Orientation cross = horizontal ? Qt::Vertical : Qt::Horizontal;
    QList<Hints> main;
    qreal implicitMain = 0;
    qreal implicitCross = 0;
    qreal largest = 0;
    for (QQuickItem *item : items) {
        Hints h = hints(item, m_orientation);
        const Hints c = hints(item, cross);
        largest = std::max(largest, h.preferred);
        implicitMain += h.preferred + h.marginBefore + h.marginAfter;
        implicitCross = std::max(implicitCross, c.preferred + c.marginBefore + c.marginAfter);
        main.append(h);
    }
    if (m_uniform) {
        // Every cell takes the size of the largest.
        implicitMain = 0;
        for (Hints &h : main) {
            h.preferred = h.minimum = largest;
            h.maximum = std::max(h.maximum, largest);
            implicitMain += largest + h.marginBefore + h.marginAfter;
        }
    }
    if (!items.isEmpty())
        implicitMain += m_spacing * static_cast<qreal>(items.size() - 1);

    const qreal length = horizontal ? rect.width() : rect.height();
    const QList<qreal> sizes = distribute(main, length, m_spacing);
    const bool mirrored = horizontal && m_direction == Qt::RightToLeft;
    qreal position = 0;
    for (qsizetype i = 0; i < items.size(); ++i) {
        const qreal cell = sizes[i] + main[i].marginBefore + main[i].marginAfter;
        QRectF r;
        if (horizontal) {
            const qreal x = mirrored ? rect.width() - position - cell : position;
            r = QRectF(rect.x() + x, rect.y(), cell, rect.height());
        } else {
            r = QRectF(rect.x(), rect.y() + position, rect.width(), cell);
        }
        place(items[i], r, Qt::AlignLeft | Qt::AlignVCenter);
        position += cell + m_spacing;
    }
    return horizontal ? QSizeF(implicitMain, implicitCross) : QSizeF(implicitCross, implicitMain);
}

// ---- GridLayout ----

QQuickGridLayout::QQuickGridLayout(QQuickItem *parent) : QQuickLayout(parent) {}

#define NT_GRID_SETTER(Type, Name, member, signal)                                                                     \
    void QQuickGridLayout::Name(Type value) {                                                                          \
        if (member == value)                                                                                           \
            return;                                                                                                    \
        member = value;                                                                                                \
        emit signal();                                                                                                 \
        invalidate();                                                                                                  \
    }

NT_GRID_SETTER(qreal, setColumnSpacing, m_columnSpacing, columnSpacingChanged)
NT_GRID_SETTER(qreal, setRowSpacing, m_rowSpacing, rowSpacingChanged)
NT_GRID_SETTER(int, setColumns, m_columns, columnsChanged)
NT_GRID_SETTER(int, setRows, m_rows, rowsChanged)
NT_GRID_SETTER(Flow, setFlow, m_flow, flowChanged)
NT_GRID_SETTER(Qt::LayoutDirection, setLayoutDirection, m_direction, layoutDirectionChanged)
NT_GRID_SETTER(bool, setUniformCellWidths, m_uniformWidths, uniformCellWidthsChanged)
NT_GRID_SETTER(bool, setUniformCellHeights, m_uniformHeights, uniformCellHeightsChanged)
#undef NT_GRID_SETTER

namespace {

struct Cell {
    QQuickItem *item = nullptr;
    int row = 0;
    int column = 0;
    int rowSpan = 1;
    int columnSpan = 1;
};

// The sizes of the columns or rows of a grid: each takes the largest of its items, and spanning items widen
// the last of their tracks.
QList<QQuickLayout::Hints> trackHints(const QList<Cell> &cells, int count, Qt::Orientation orientation, qreal spacing,
                                      bool uniform) {
    const bool horizontal = orientation == Qt::Horizontal;
    QList<QQuickLayout::Hints> tracks(count);
    QList<bool> fixedMaximum(count, false);
    for (QQuickLayout::Hints &t : tracks)
        t.maximum = 0;
    for (const Cell &cell : cells) {
        const int span = horizontal ? cell.columnSpan : cell.rowSpan;
        if (span != 1)
            continue;
        const int index = horizontal ? cell.column : cell.row;
        const QQuickLayout::Hints h = QQuickLayout::hints(cell.item, orientation);
        const qreal margins = h.marginBefore + h.marginAfter;
        QQuickLayout::Hints &t = tracks[index];
        t.minimum = std::max(t.minimum, h.minimum + margins);
        t.preferred = std::max(t.preferred, h.preferred + margins);
        t.maximum = std::max(t.maximum, h.maximum + margins);
        t.fill = t.fill || h.fill;
        t.stretch = std::max(t.stretch, h.stretch);
        fixedMaximum[index] = true;
    }
    for (const Cell &cell : cells) {
        const int span = horizontal ? cell.columnSpan : cell.rowSpan;
        if (span == 1)
            continue;
        const int first = horizontal ? cell.column : cell.row;
        const int last = std::min(first + span, count) - 1;
        const QQuickLayout::Hints h = QQuickLayout::hints(cell.item, orientation);
        qreal have = spacing * static_cast<qreal>(last - first);
        bool fill = false;
        for (int i = first; i <= last; ++i) {
            have += tracks[i].preferred;
            fill = fill || tracks[i].fill;
        }
        const qreal need = h.preferred + h.marginBefore + h.marginAfter;
        if (need > have)
            tracks[last].preferred += need - have;
        if (h.fill && !fill) {
            tracks[last].fill = true;
            tracks[last].maximum = infinity;
        }
    }
    qreal largest = 0;
    for (qsizetype i = 0; i < tracks.size(); ++i) {
        QQuickLayout::Hints &t = tracks[i];
        if (!fixedMaximum[i])
            t.maximum = t.fill ? infinity : t.preferred;
        t.maximum = std::max(t.maximum, t.preferred);
        t.minimum = std::min(t.minimum, t.preferred);
        largest = std::max(largest, t.preferred);
    }
    if (uniform)
        for (QQuickLayout::Hints &t : tracks) {
            t.preferred = t.minimum = largest;
            t.maximum = std::max(t.maximum, largest);
        }
    return tracks;
}

} // namespace

QSizeF QQuickGridLayout::arrange(const QList<QQuickItem *> &items, const QRectF &rect) {
    // Find each item's cell: the one it names, or the next free one in the flow.
    const bool byRows = m_flow == LeftToRight;
    const int limit = byRows ? m_columns : m_rows;
    std::set<std::pair<int, int>> taken;
    QList<Cell> cells;
    int cursorRow = 0;
    int cursorColumn = 0;
    const auto advance = [&]() {
        if (byRows) {
            if (limit > 0 && ++cursorColumn >= limit) {
                cursorColumn = 0;
                ++cursorRow;
            } else if (limit <= 0) {
                ++cursorColumn;
            }
        } else {
            if (limit > 0 && ++cursorRow >= limit) {
                cursorRow = 0;
                ++cursorColumn;
            } else if (limit <= 0) {
                ++cursorRow;
            }
        }
    };
    const auto fits = [&](int row, int column, int rowSpan, int columnSpan) {
        for (int r = row; r < row + rowSpan; ++r)
            for (int c = column; c < column + columnSpan; ++c)
                if (taken.count({r, c}))
                    return false;
        return true;
    };
    for (QQuickItem *item : items) {
        auto *attached = qobject_cast<QQuickLayoutAttached *>(qmlAttachedPropertiesObject<QQuickLayout>(item, false));
        Cell cell;
        cell.item = item;
        cell.rowSpan = attached ? attached->rowSpan() : 1;
        cell.columnSpan = attached ? attached->columnSpan() : 1;
        if (byRows && limit > 0)
            cell.columnSpan = std::min(cell.columnSpan, limit);
        if (!byRows && limit > 0)
            cell.rowSpan = std::min(cell.rowSpan, limit);
        if (attached && attached->row() >= 0 && attached->column() >= 0) {
            cell.row = attached->row();
            cell.column = attached->column();
        } else {
            if (attached && byRows && attached->row() >= 0 && attached->row() > cursorRow) {
                cursorRow = attached->row();
                cursorColumn = 0;
            }
            if (attached && attached->column() >= 0) {
                if (byRows) {
                    if (attached->column() < cursorColumn)
                        ++cursorRow;
                    cursorColumn = attached->column();
                }
            }
            for (int guard = 0; guard < 100000; ++guard) {
                const bool overflows =
                    limit > 0 && (byRows ? cursorColumn + cell.columnSpan > limit : cursorRow + cell.rowSpan > limit);
                if (!overflows && fits(cursorRow, cursorColumn, cell.rowSpan, cell.columnSpan))
                    break;
                advance();
            }
            cell.row = cursorRow;
            cell.column = cursorColumn;
        }
        for (int r = cell.row; r < cell.row + cell.rowSpan; ++r)
            for (int c = cell.column; c < cell.column + cell.columnSpan; ++c)
                taken.insert({r, c});
        cells.append(cell);
    }
    int rowCount = 0;
    int columnCount = 0;
    for (const Cell &cell : cells) {
        rowCount = std::max(rowCount, cell.row + cell.rowSpan);
        columnCount = std::max(columnCount, cell.column + cell.columnSpan);
    }
    const QList<Hints> columns = trackHints(cells, columnCount, Qt::Horizontal, m_columnSpacing, m_uniformWidths);
    const QList<Hints> rows = trackHints(cells, rowCount, Qt::Vertical, m_rowSpacing, m_uniformHeights);
    QSizeF implicit;
    for (const Hints &h : columns)
        implicit.rwidth() += h.preferred;
    for (const Hints &h : rows)
        implicit.rheight() += h.preferred;
    if (columnCount > 0)
        implicit.rwidth() += m_columnSpacing * (columnCount - 1);
    if (rowCount > 0)
        implicit.rheight() += m_rowSpacing * (rowCount - 1);

    const QList<qreal> widths = distribute(columns, rect.width(), m_columnSpacing);
    const QList<qreal> heights = distribute(rows, rect.height(), m_rowSpacing);
    QList<qreal> xs;
    qreal x = 0;
    for (qreal w : widths) {
        xs.append(x);
        x += w + m_columnSpacing;
    }
    QList<qreal> ys;
    qreal y = 0;
    for (qreal h : heights) {
        ys.append(y);
        y += h + m_rowSpacing;
    }
    for (const Cell &cell : cells) {
        const int lastColumn = cell.column + cell.columnSpan - 1;
        const int lastRow = cell.row + cell.rowSpan - 1;
        qreal left = xs[cell.column];
        const qreal width = xs[lastColumn] + widths[lastColumn] - left;
        const qreal top = ys[cell.row];
        const qreal height = ys[lastRow] + heights[lastRow] - top;
        if (m_direction == Qt::RightToLeft)
            left = rect.width() - left - width;
        place(cell.item, QRectF(rect.x() + left, rect.y() + top, width, height), Qt::AlignLeft | Qt::AlignVCenter);
    }
    return implicit;
}

// ---- StackLayout ----

QQuickStackLayout::QQuickStackLayout(QQuickItem *parent) : QQuickLayout(parent) {}

void QQuickStackLayout::setCurrentIndex(int index) {
    m_explicitIndex = true;
    if (m_currentIndex == index)
        return;
    m_currentIndex = index;
    updateVisibility();
    emit currentIndexChanged();
}

QQuickItem *QQuickStackLayout::itemAt(int index) const {
    const QList<QQuickItem *> items = childItems();
    return index >= 0 && index < items.size() ? items.at(index) : nullptr;
}

void QQuickStackLayout::itemChange(ItemChange change, const ItemChangeData &value) {
    QQuickLayout::itemChange(change, value);
    if (change != ItemChildAddedChange && change != ItemChildRemovedChange)
        return;
    const int count = static_cast<int>(childItems().size());
    if (count != m_count) {
        m_count = count;
        emit countChanged();
    }
    if (!m_explicitIndex && m_currentIndex < 0 && m_count > 0) {
        m_currentIndex = 0;
        emit currentIndexChanged();
    }
    updateVisibility();
}

void QQuickStackLayout::updateVisibility() {
    const QList<QQuickItem *> items = childItems();
    for (qsizetype i = 0; i < items.size(); ++i)
        items[i]->setVisible(i == m_currentIndex);
}

QSizeF QQuickStackLayout::arrange(const QList<QQuickItem *> &items, const QRectF &rect) {
    QSizeF implicit;
    for (QQuickItem *item : items) {
        const Hints h = hints(item, Qt::Horizontal);
        const Hints v = hints(item, Qt::Vertical);
        implicit = implicit.expandedTo(
            QSizeF(h.preferred + h.marginBefore + h.marginAfter, v.preferred + v.marginBefore + v.marginAfter));
        // Every page fills the stack, unless it limits its own size.
        const QRectF inner = rect.adjusted(h.marginBefore, v.marginBefore, -h.marginAfter, -v.marginAfter);
        item->setPosition(inner.topLeft());
        item->setSize(QSizeF(std::max(inner.width(), 0.0), std::max(inner.height(), 0.0)));
    }
    return implicit;
}

#include "moc_qquicklayouts_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
